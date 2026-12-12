/* TCP for network play on AmigaOS (the V4: CoffinOS, ApolloOS), through bsdsocket.library: the
 * same non-blocking sockets as platform/net_posix.c, with the library opened at the first call
 * and closed at exit. Without a TCP/IP stack running, every call fails and says so. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/bsdsocket.h>
#include <sys/ioctl.h>
#include <sys/filio.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "net.h"

#ifndef EWOULDBLOCK
#define EWOULDBLOCK 35
#endif
#ifndef EINPROGRESS
#define EINPROGRESS 36
#endif
#ifndef EINTR
#define EINTR 4
#endif

#define NET_MAX 16

struct Library *SocketBase;
static struct { long fd; int used, listening, connecting; unsigned char *out; int nout, cap; } conn[NET_MAX];
static char why[160];
static int ready;

static void shut(void)
{
	int i;
	for (i = 0; i < NET_MAX; i++) if (conn[i].used) netClose(i);
	if (SocketBase) { CloseLibrary(SocketBase); SocketBase = NULL; }
}

static int init(void)
{
	if (SocketBase) return 0;
	if (!ready) { ready = 1; atexit(shut); }
	if (!(SocketBase = OpenLibrary((CONST_STRPTR)"bsdsocket.library", 4))) {
		snprintf(why, sizeof why, "no TCP/IP stack running (bsdsocket.library)");
		return -1;
	}
	return 0;
}

static const char *errText(long e)
{
	switch (e) {
	case 61: return "connection refused";
	case 60: return "timed out";
	case 65: return "no route to host";
	case 51: return "network is unreachable";
	case 54: return "connection reset";
	case 32: return "broken pipe";
	case 48: return "address already in use";
	case 57: return "not connected";
	}
	return "network error";
}

static void fail(const char *what) { long e = Errno(); snprintf(why, sizeof why, "%s: %s (%ld)", what, errText(e), e); }

static int slot(long fd, int listening, int connecting)
{
	int i;
	for (i = 0; i < NET_MAX; i++)
		if (!conn[i].used) {
			conn[i].used = 1; conn[i].fd = fd; conn[i].listening = listening; conn[i].connecting = connecting; conn[i].nout = 0;
			return i;
		}
	CloseSocket(fd);
	snprintf(why, sizeof why, "too many connections");
	return -1;
}

static int valid(int c) { return c >= 0 && c < NET_MAX && conn[c].used; }

static void quick(long fd)                              /* non-blocking, and small messages go at once */
{
	long one = 1; int yes = 1;
	IoctlSocket(fd, FIONBIO, (char *)&one);
	setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof yes);
}

int netListen(int port)
{
	struct sockaddr_in a;
	long fd, one = 1; int yes = 1;
	if (init()) return -1;
	if ((fd = socket(AF_INET, SOCK_STREAM, 0)) < 0) { fail("socket"); return -1; }
	setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
	memset(&a, 0, sizeof a);
	a.sin_len = sizeof a; a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); a.sin_addr.s_addr = htonl(INADDR_ANY);
	if (bind(fd, (struct sockaddr *)&a, sizeof a) < 0 || listen(fd, 8) < 0) {
		char what[32]; snprintf(what, sizeof what, "port %d", port); fail(what); CloseSocket(fd); return -1;
	}
	IoctlSocket(fd, FIONBIO, (char *)&one);
	return slot(fd, 1, 0);
}

int netAccept(int listener)
{
	long fd;
	if (!valid(listener) || !conn[listener].listening) return -1;
	if ((fd = accept(conn[listener].fd, NULL, NULL)) < 0) return -1;
	quick(fd);
	return slot(fd, 0, 0);
}

int netConnect(const char *host, int port)
{
	struct sockaddr_in a;
	long fd, r;
	if (init()) return -1;
	memset(&a, 0, sizeof a);
	a.sin_len = sizeof a; a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port);
	if ((a.sin_addr.s_addr = inet_addr((STRPTR)host)) == (in_addr_t)-1) {   /* a name: asks the resolver (this blocks) */
		struct hostent *h = gethostbyname((STRPTR)host);
		if (!h || h->h_addrtype != AF_INET || !h->h_addr_list[0]) { snprintf(why, sizeof why, "%s: no such host", host); return -1; }
		memcpy(&a.sin_addr, h->h_addr_list[0], sizeof a.sin_addr);
	}
	if ((fd = socket(AF_INET, SOCK_STREAM, 0)) < 0) { fail("socket"); return -1; }
	quick(fd);
	r = connect(fd, (struct sockaddr *)&a, sizeof a);
	if (r < 0 && Errno() != EINPROGRESS) { fail(host); CloseSocket(fd); return -1; }
	return slot(fd, 0, r < 0);
}

int netConnected(int c)
{
	long e = 0; socklen_t n = sizeof e;
	fd_set w;
	struct timeval tv;
	if (!valid(c)) return -1;
	if (!conn[c].connecting) return 1;
	FD_ZERO(&w); FD_SET(conn[c].fd, &w);
	tv.tv_sec = 0; tv.tv_usec = 0;
	if (WaitSelect(conn[c].fd + 1, NULL, &w, NULL, &tv, NULL) <= 0) return 0;
	if (getsockopt(conn[c].fd, SOL_SOCKET, SO_ERROR, &e, &n) < 0 || e) { snprintf(why, sizeof why, "%s (%ld)", errText(e ? e : Errno()), e ? e : Errno()); return -1; }
	conn[c].connecting = 0;
	return 1;
}

static int flush(int c)
{
	while (conn[c].nout > 0 && !conn[c].connecting) {
		long k = send(conn[c].fd, conn[c].out, conn[c].nout, 0);
		if (k < 0) {
			long e = Errno();
			if (e == EWOULDBLOCK || e == EINTR) return 0;
			snprintf(why, sizeof why, "%s (%ld)", errText(e), e);
			return -1;
		}
		memmove(conn[c].out, conn[c].out + k, (size_t)(conn[c].nout - k));
		conn[c].nout -= (int)k;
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
	long k, e;
	int s;
	if (!valid(c) || conn[c].listening) return -1;
	if ((s = netConnected(c)) <= 0) return s;
	if (flush(c) < 0) return -1;
	k = recv(conn[c].fd, buf, len, 0);
	if (k > 0) return (int)k;
	if (k == 0) { snprintf(why, sizeof why, "the other side closed the connection"); return -1; }
	e = Errno();
	if (e == EWOULDBLOCK || e == EINTR) return 0;
	snprintf(why, sizeof why, "%s (%ld)", errText(e), e);
	return -1;
}

void netClose(int c)
{
	int i;
	if (!valid(c)) return;
	if (!conn[c].listening && !conn[c].connecting) for (i = 0; i < 5 && conn[c].nout > 0 && flush(c) == 0; i++) Delay(1);   /* what is still queued, briefly */
	CloseSocket(conn[c].fd);
	conn[c].used = 0; conn[c].fd = -1; conn[c].nout = 0;
	free(conn[c].out); conn[c].out = NULL; conn[c].cap = 0;
}

const char *netError(void) { return why; }
