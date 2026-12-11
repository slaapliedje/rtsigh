/* TCP for network play on POSIX systems (Linux, macOS): non-blocking sockets, Nagle off, and a
 * queue per connection for what the system would not take at once (platform/net.h). */
#define _POSIX_C_SOURCE 200112L
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <sys/types.h>
#include <unistd.h>
#include "net.h"

#define NET_MAX 16

static struct { int fd, listening, connecting; unsigned char *out; int nout, cap; } conn[NET_MAX];
static char why[160];
static int ready;

static void init(void)
{
	int i;
	if (ready) return;
	ready = 1;
	signal(SIGPIPE, SIG_IGN);                           /* a peer gone shows as an error, not the end of the program */
	for (i = 0; i < NET_MAX; i++) conn[i].fd = -1;
}

static int slot(int fd, int listening, int connecting)
{
	int i;
	for (i = 0; i < NET_MAX; i++)
		if (conn[i].fd < 0) {
			conn[i].fd = fd; conn[i].listening = listening; conn[i].connecting = connecting; conn[i].nout = 0;
			return i;
		}
	close(fd);
	snprintf(why, sizeof why, "too many connections");
	return -1;
}

static int valid(int c) { return c >= 0 && c < NET_MAX && conn[c].fd >= 0; }

static void quick(int fd)                               /* non-blocking, and small messages go at once */
{
	int one = 1;
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
	setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
}

int netListen(int port)
{
	struct sockaddr_in a;
	int fd, one = 1;
	init();
	if ((fd = socket(AF_INET, SOCK_STREAM, 0)) < 0) { snprintf(why, sizeof why, "socket: %s", strerror(errno)); return -1; }
	setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); a.sin_addr.s_addr = htonl(INADDR_ANY);
	if (bind(fd, (struct sockaddr *)&a, sizeof a) < 0 || listen(fd, 8) < 0) {
		snprintf(why, sizeof why, "port %d: %s", port, strerror(errno)); close(fd); return -1;
	}
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
	return slot(fd, 1, 0);
}

int netAccept(int listener)
{
	int fd;
	if (!valid(listener) || !conn[listener].listening) return -1;
	if ((fd = accept(conn[listener].fd, NULL, NULL)) < 0) return -1;
	quick(fd);
	return slot(fd, 0, 0);
}

int netConnect(const char *host, int port)
{
	struct addrinfo hints, *res = NULL;
	char ps[16];
	int fd, r;
	init();
	memset(&hints, 0, sizeof hints);
	hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
	snprintf(ps, sizeof ps, "%d", port);
	if ((r = getaddrinfo(host, ps, &hints, &res)) != 0 || !res) { snprintf(why, sizeof why, "%s: %s", host, gai_strerror(r)); return -1; }
	if ((fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol)) < 0) { snprintf(why, sizeof why, "socket: %s", strerror(errno)); freeaddrinfo(res); return -1; }
	quick(fd);
	r = connect(fd, res->ai_addr, res->ai_addrlen);
	freeaddrinfo(res);
	if (r < 0 && errno != EINPROGRESS) { snprintf(why, sizeof why, "%s: %s", host, strerror(errno)); close(fd); return -1; }
	return slot(fd, 0, r < 0);
}

int netConnected(int c)
{
	int e = 0;
	socklen_t n = sizeof e;
	fd_set w;
	struct timeval tv = { 0, 0 };
	if (!valid(c)) return -1;
	if (!conn[c].connecting) return 1;
	FD_ZERO(&w); FD_SET(conn[c].fd, &w);
	if (select(conn[c].fd + 1, NULL, &w, NULL, &tv) <= 0) return 0;
	if (getsockopt(conn[c].fd, SOL_SOCKET, SO_ERROR, &e, &n) < 0 || e) { snprintf(why, sizeof why, "%s", strerror(e ? e : errno)); return -1; }
	conn[c].connecting = 0;
	return 1;
}

static int flush(int c)
{
	while (conn[c].nout > 0 && !conn[c].connecting) {
		ssize_t k = send(conn[c].fd, conn[c].out, (size_t)conn[c].nout, 0);
		if (k < 0) {
			if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return 0;
			snprintf(why, sizeof why, "%s", strerror(errno));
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
	ssize_t k;
	int s;
	if (!valid(c) || conn[c].listening) return -1;
	if ((s = netConnected(c)) <= 0) return s;
	if (flush(c) < 0) return -1;
	k = recv(conn[c].fd, buf, (size_t)len, 0);
	if (k > 0) return (int)k;
	if (k == 0) { snprintf(why, sizeof why, "the other side closed the connection"); return -1; }
	if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return 0;
	snprintf(why, sizeof why, "%s", strerror(errno));
	return -1;
}

void netClose(int c)
{
	if (!valid(c)) return;
	if (!conn[c].listening && !conn[c].connecting) { int i; for (i = 0; i < 20 && conn[c].nout > 0 && flush(c) == 0; i++) { struct timespec ts = { 0, 5000000 }; nanosleep(&ts, NULL); } }   /* what is still queued, briefly */
	close(conn[c].fd);
	conn[c].fd = -1; conn[c].nout = 0;
	free(conn[c].out); conn[c].out = NULL; conn[c].cap = 0;
}

const char *netError(void) { return why; }
