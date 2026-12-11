/* TCP for network play (ours): the little the engine needs, without blocking. Connections are
 * small numbers (0 up), -1 for none or an error. The engine frames its own messages (engine/net.c). */
#ifndef PLAT_NET_H
#define PLAT_NET_H

int  netListen(int port);                         /* a socket taking connections on that port, all addresses */
int  netAccept(int listener);                     /* a new connection, or -1 when none is waiting */
int  netConnect(const char *host, int port);      /* starts connecting; the connection, or -1 */
int  netConnected(int c);                         /* 1 connected, 0 still trying, -1 failed */
int  netSend(int c, const void *data, int len);   /* queues it all; -1 when the connection is gone */
int  netRecv(int c, void *buf, int len);          /* bytes read (0: nothing yet), -1 when the connection is gone */
void netClose(int c);
const char *netError(void);                       /* why the last call failed, for the screen */

#endif
