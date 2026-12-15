/* MIDI out through CoreMIDI (macOS): our own client and output port, sent to one destination,
 * each message at once. macOS has no General MIDI synth as a CoreMIDI destination: this reaches
 * a hardware port, a software synth's input or the IAC bus. */
#define Rect MacRect                      /* MacTypes.h has a Rect of its own: ours (gfx.h) is the one in plat.h */
#define Point MacPoint
#include <CoreMIDI/CoreMIDI.h>
#include <CoreFoundation/CoreFoundation.h>
#undef Rect
#undef Point
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plat.h"

static MIDIClientRef client;
static MIDIPortRef out;
static MIDIEndpointRef dest;
static char portName[96];

static void nameOf(MIDIEndpointRef e, char *buf, int size)
{
	CFStringRef s = NULL;
	buf[0] = 0;
	if (MIDIObjectGetStringProperty(e, kMIDIPropertyDisplayName, &s) == noErr && s) {
		CFStringGetCString(s, buf, size, kCFStringEncodingUTF8);
		CFRelease(s);
	}
}

/* The destination: its number, a name containing want, or the first that is not the IAC bus
 * (the IAC bus only when nothing else is there). */
static int find(const char *want)
{
	ItemCount n = MIDIGetNumberOfDestinations(), i;
	char name[96], *end;
	long k;
	int iac = -1;
	if (want && *want) {
		k = strtol(want, &end, 10);
		if (!*end && k >= 0 && (ItemCount)k < n) { dest = MIDIGetDestination((ItemCount)k); nameOf(dest, portName, sizeof portName); return 0; }
	}
	for (i = 0; i < n; i++) {
		MIDIEndpointRef e = MIDIGetDestination(i);
		nameOf(e, name, sizeof name);
		if (want && *want) { if (!strstr(name, want)) continue; }
		else if (strstr(name, "IAC")) { if (iac < 0) iac = (int)i; continue; }
		dest = e; snprintf(portName, sizeof portName, "%d %s", (int)i, name);
		return 0;
	}
	if (!(want && *want) && iac >= 0) {
		dest = MIDIGetDestination((ItemCount)iac); nameOf(dest, name, sizeof name);
		snprintf(portName, sizeof portName, "%d %s", iac, name);
		return 0;
	}
	return -1;
}

int platMidiOpen(const char *want)
{
	if (client) return 0;
	if (MIDIClientCreate(CFSTR("RTSigh"), NULL, NULL, &client) != noErr) { client = 0; return -1; }
	if (MIDIOutputPortCreate(client, CFSTR("music"), &out) != noErr || find(want)) { platMidiClose(); return -1; }
	return 0;
}

void platMidiSend(const uint8_t *msg, int len)
{
	Byte buf[sizeof(MIDIPacketList) + 1024];
	MIDIPacketList *pl = (MIDIPacketList *)buf;
	MIDIPacket *p;
	if (!client || !dest || len <= 0 || len > 1024) return;
	p = MIDIPacketListInit(pl);
	p = MIDIPacketListAdd(pl, sizeof buf, p, 0, (ByteCount)len, msg);
	if (p) MIDISend(out, dest, pl);
}

void platMidiClose(void)
{
	if (out) MIDIPortDispose(out);
	if (client) MIDIClientDispose(client);
	out = 0; client = 0; dest = 0;
}

const char *platMidiName(void) { return client ? portName : ""; }
