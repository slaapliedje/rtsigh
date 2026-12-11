/* No network on this machine yet (platform/net.h): every call fails, saying so. */
#include "net.h"

int  netListen(int port) { (void)port; return -1; }
int  netAccept(int listener) { (void)listener; return -1; }
int  netConnect(const char *host, int port) { (void)host; (void)port; return -1; }
int  netConnected(int c) { (void)c; return -1; }
int  netSend(int c, const void *data, int len) { (void)c; (void)data; (void)len; return -1; }
int  netRecv(int c, void *buf, int len) { (void)c; (void)buf; (void)len; return -1; }
void netClose(int c) { (void)c; }
const char *netError(void) { return "no network play in this build yet"; }
