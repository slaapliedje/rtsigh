/* No MIDI out on this platform (yet). */
#include "plat.h"
int  platMidiOpen(const char *port) { (void)port; return -1; }
void platMidiSend(const uint8_t *msg, int len) { (void)msg; (void)len; }
void platMidiClose(void) {}
const char *platMidiName(void) { return ""; }
