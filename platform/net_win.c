/* TCP for network play on Windows (Winsock 2): the same as net_posix.c, non-blocking sockets with
 * Nagle off and a queue per connection for what the system would not take at once (platform/net.h).
 * Winsock is started at the first call. */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "net.h"

#define NET_MAX 16

static struct { SOCKET fd; int listening, connecting; unsigned char *out; int nout, cap; } conn[NET_MAX];
static char why[160];
static int ready;

static const char *errText(int e)
{
	static char t[120];
	switch (e) {
	case WSAECONNREFUSED: return "nobody is hosting there (connection refused)";
	case WSAETIMEDOUT: return "no answer (timed out)";
	case WSAEHOSTUNREACH: case WSAENETUNREACH: return "that address cannot be reached";
	case WSAECONNRESET: return "the connection was broken off";
	case WSAEADDRINUSE: return "the port is in use";
	case WSAHOST_NOT_FOUND: return "no such host";
	}
	snprintf(t, sizeof t, "network error %d", e);
	return t;
}

static void done(void) { WSACleanup(); }

static int init(void)
{
	int i;
	WSADATA w;
	if (ready) return ready > 0 ? 0 : -1;
	for (i = 0; i < NET_MAX; i++) conn[i].fd = INVALID_SOCKET;
	if (WSAStartup(MAKEWORD(2, 2), &w)) { ready = -1; snprintf(why, sizeof why, "Winsock could not be started"); return -1; }
	ready = 1;
	atexit(done);
	return 0;
}

static int slot(SOCKET fd, int listening, int connecting)
{
	int i;
	for (i = 0; i < NET_MAX; i++)
		if (conn[i].fd == INVALID_SOCKET) {
			conn[i].fd = fd; conn[i].listening = listening; conn[i].connecting = connecting; conn[i].nout = 0;
			return i;
		}
	closesocket(fd);
	snprintf(why, sizeof why, "too many connections");
	return -1;
}

static int valid(int c) { return c >= 0 && c < NET_MAX && conn[c].fd != INVALID_SOCKET; }

static void quick(SOCKET fd)                            /* non-blocking, and small messages go at once */
{
	u_long on = 1; BOOL one = TRUE;
	ioctlsocket(fd, FIONBIO, &on);
	setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
}

int netListen(int port)
{
	struct sockaddr_in a;
	SOCKET fd;
	BOOL one = TRUE; u_long on = 1;
	if (init()) return -1;
	if ((fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)) == INVALID_SOCKET) { snprintf(why, sizeof why, "socket: %s", errText(WSAGetLastError())); return -1; }
	setsockopt(fd, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&one, sizeof one);   /* Windows' SO_REUSEADDR would let two hosts share the port */
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); a.sin_addr.s_addr = htonl(INADDR_ANY);
	if (bind(fd, (struct sockaddr *)&a, sizeof a) == SOCKET_ERROR || listen(fd, 8) == SOCKET_ERROR) {
		snprintf(why, sizeof why, "port %d: %s", port, errText(WSAGetLastError())); closesocket(fd); return -1;
	}
	ioctlsocket(fd, FIONBIO, &on);
	return slot(fd, 1, 0);
}

int netAccept(int listener)
{
	SOCKET fd;
	if (!valid(listener) || !conn[listener].listening) return -1;
	if ((fd = accept(conn[listener].fd, NULL, NULL)) == INVALID_SOCKET) return -1;
	quick(fd);
	return slot(fd, 0, 0);
}

int netConnect(const char *host, int port)
{
	struct addrinfo hints, *res = NULL;
	char ps[16];
	SOCKET fd;
	int r;
	if (init()) return -1;
	memset(&hints, 0, sizeof hints);
	hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM; hints.ai_protocol = IPPROTO_TCP;
	snprintf(ps, sizeof ps, "%d", port);
	if ((r = getaddrinfo(host, ps, &hints, &res)) != 0 || !res) { snprintf(why, sizeof why, "%s: %s", host, errText(r)); return -1; }
	if ((fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol)) == INVALID_SOCKET) { snprintf(why, sizeof why, "socket: %s", errText(WSAGetLastError())); freeaddrinfo(res); return -1; }
	quick(fd);
	r = connect(fd, res->ai_addr, (int)res->ai_addrlen);
	freeaddrinfo(res);
	if (r == SOCKET_ERROR && WSAGetLastError() != WSAEWOULDBLOCK) { snprintf(why, sizeof why, "%s: %s", host, errText(WSAGetLastError())); closesocket(fd); return -1; }
	return slot(fd, 0, r == SOCKET_ERROR);
}

int netConnected(int c)
{
	int e = 0, n = sizeof e;
	fd_set w, x;
	struct timeval tv = { 0, 0 };
	if (!valid(c)) return -1;
	if (!conn[c].connecting) return 1;
	FD_ZERO(&w); FD_SET(conn[c].fd, &w);
	FD_ZERO(&x); FD_SET(conn[c].fd, &x);                /* Windows reports a failed connect as an exception, not as writable */
	if (select(0, NULL, &w, &x, &tv) <= 0) return 0;
	if (FD_ISSET(conn[c].fd, &x) || getsockopt(conn[c].fd, SOL_SOCKET, SO_ERROR, (char *)&e, &n) == SOCKET_ERROR || e) {
		if (!e) getsockopt(conn[c].fd, SOL_SOCKET, SO_ERROR, (char *)&e, &n);
		snprintf(why, sizeof why, "%s", errText(e ? e : WSAGetLastError()));
		return -1;
	}
	conn[c].connecting = 0;
	return 1;
}

static int flush(int c)
{
	while (conn[c].nout > 0 && !conn[c].connecting) {
		int k = send(conn[c].fd, (const char *)conn[c].out, conn[c].nout, 0);
		if (k == SOCKET_ERROR) {
			int e = WSAGetLastError();
			if (e == WSAEWOULDBLOCK || e == WSAEINTR) return 0;
			snprintf(why, sizeof why, "%s", errText(e));
			return -1;
		}
		memmove(conn[c].out, conn[c].out + k, (size_t)(conn[c].nout - k));
		conn[c].nout -= k;
	}
	return 0;
}

int netSend(int c, const void *data, int len)
{
	if (!valid(c) || conn[c].listening || len < 0) return -1;
	if (conn[c].nout + len > conn[c].cap) {
		int cap = (conn[c].nout + len) * 2 + 4096;
		unsigned char *p = realloc(conn[c].out, (size_t)cap);
		if (!p) { snprintf(why, sizeof why, "out of memory"); return -1; }
		conn[c].out = p; conn[c].cap = cap;
	}
	memcpy(conn[c].out + conn[c].nout, data, (size_t)len);
	conn[c].nout += len;
	if (netConnected(c) < 0) return -1;
	return flush(c);
}

int netRecv(int c, void *buf, int len)
{
	int k, s;
	if (!valid(c) || conn[c].listening) return -1;
	if ((s = netConnected(c)) <= 0) return s;
	if (flush(c) < 0) return -1;
	k = recv(conn[c].fd, (char *)buf, len, 0);
	if (k > 0) return k;
	if (k == 0) { snprintf(why, sizeof why, "the other side closed the connection"); return -1; }
	s = WSAGetLastError();
	if (s == WSAEWOULDBLOCK || s == WSAEINTR) return 0;
	snprintf(why, sizeof why, "%s", errText(s));
	return -1;
}

void netClose(int c)
{
	if (!valid(c)) return;
	if (!conn[c].listening && !conn[c].connecting) { int i; for (i = 0; i < 20 && conn[c].nout > 0 && flush(c) == 0; i++) Sleep(5); }   /* what is still queued, briefly */
	closesocket(conn[c].fd);
	conn[c].fd = INVALID_SOCKET; conn[c].nout = 0;
	free(conn[c].out); conn[c].out = NULL; conn[c].cap = 0;
}

const char *netError(void) { return why; }
