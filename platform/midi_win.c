/* MIDI out through the Windows multimedia calls (winmm): a device by its number or part of its
 * name, else the MIDI mapper (the system's choice, normally the built-in GS synth). */
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plat.h"

static HMIDIOUT h;
static char portName[96];

int platMidiOpen(const char *want)
{
	UINT n = midiOutGetNumDevs(), i, id = MIDI_MAPPER;
	MIDIOUTCAPSA caps;
	char *end;
	if (h) return 0;
	snprintf(portName, sizeof portName, "MIDI mapper");
	if (want && *want) {
		long k = strtol(want, &end, 10);
		id = (UINT)-2;
		if (!*end && k >= 0 && (UINT)k < n) id = (UINT)k;
		else for (i = 0; i < n; i++)
			if (midiOutGetDevCapsA(i, &caps, sizeof caps) == MMSYSERR_NOERROR && strstr(caps.szPname, want)) { id = i; break; }
		if (id == (UINT)-2) return -1;
		if (midiOutGetDevCapsA(id, &caps, sizeof caps) == MMSYSERR_NOERROR) snprintf(portName, sizeof portName, "%u %s", id, caps.szPname);
	}
	if (midiOutOpen(&h, id, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) { h = NULL; return -1; }
	return 0;
}

void platMidiSend(const uint8_t *msg, int len)
{
	if (!h || len <= 0) return;
	if (msg[0] != 0xF0 && len <= 3) {
		DWORD m = msg[0] | (len > 1 ? (DWORD)msg[1] << 8 : 0) | (len > 2 ? (DWORD)msg[2] << 16 : 0);
		midiOutShortMsg(h, m);
	} else {                                             /* system exclusive: sent whole, waited for */
		MIDIHDR hdr;
		int tries;
		memset(&hdr, 0, sizeof hdr);
		hdr.lpData = (LPSTR)msg; hdr.dwBufferLength = (DWORD)len;
		if (midiOutPrepareHeader(h, &hdr, sizeof hdr) != MMSYSERR_NOERROR) return;
		if (midiOutLongMsg(h, &hdr, sizeof hdr) == MMSYSERR_NOERROR)
			for (tries = 0; tries < 500 && !(hdr.dwFlags & MHDR_DONE); tries++) Sleep(1);
		midiOutUnprepareHeader(h, &hdr, sizeof hdr);
	}
}

void platMidiClose(void)
{
	if (h) { midiOutReset(h); midiOutClose(h); }
	h = NULL;
}

const char *platMidiName(void) { return h ? portName : ""; }
