/* MIDI out through the ALSA sequencer (Linux): our own client and port, connected to the chosen
 * port, each message sent at once. */
#include <alloca.h>                              /* ALSA's _alloca macros use it; Ubuntu's headers do not include it */
#include <alsa/asoundlib.h>
#include <stdio.h>
#include <string.h>
#include "plat.h"

static snd_seq_t *seq;
static int myPort = -1;
static snd_midi_event_t *enc;
static char portName[96];

/* The destination: "client:port", a name containing port, or the first hardware output that is
 * not the system's or Midi Through. 0 and the address, or -1. */
static int find(const char *want, int *client, int *port)
{
	snd_seq_client_info_t *ci; snd_seq_port_info_t *pi;
	int c, p;
	if (want && *want && sscanf(want, "%d:%d", &c, &p) == 2) { *client = c; *port = p; snprintf(portName, sizeof portName, "%d:%d", c, p); return 0; }
	snd_seq_client_info_alloca(&ci); snd_seq_port_info_alloca(&pi);
	snd_seq_client_info_set_client(ci, -1);
	while (snd_seq_query_next_client(seq, ci) >= 0) {
		c = snd_seq_client_info_get_client(ci);
		if (c == 0 || c == snd_seq_client_id(seq)) continue;
		snd_seq_port_info_set_client(pi, c); snd_seq_port_info_set_port(pi, -1);
		while (snd_seq_query_next_port(seq, pi) >= 0) {
			unsigned cap = snd_seq_port_info_get_capability(pi), type = snd_seq_port_info_get_type(pi);
			const char *name = snd_seq_port_info_get_name(pi);
			if ((cap & (SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE)) != (SND_SEQ_PORT_CAP_WRITE | SND_SEQ_PORT_CAP_SUBS_WRITE)) continue;
			if (want && *want) { if (!strstr(name, want) && !strstr(snd_seq_client_info_get_name(ci), want)) continue; }
			else if (!(type & (SND_SEQ_PORT_TYPE_HARDWARE | SND_SEQ_PORT_TYPE_SYNTHESIZER | SND_SEQ_PORT_TYPE_SYNTH)) || strstr(name, "Through")) continue;
			*client = c; *port = snd_seq_port_info_get_port(pi);
			snprintf(portName, sizeof portName, "%d:%d %s", c, *port, name);
			return 0;
		}
	}
	return -1;
}

int platMidiOpen(const char *want)
{
	int c, p;
	if (seq) return 0;
	if (snd_seq_open(&seq, "default", SND_SEQ_OPEN_OUTPUT, 0) < 0) { seq = NULL; return -1; }
	snd_seq_set_client_name(seq, "RTSigh");
	myPort = snd_seq_create_simple_port(seq, "music", SND_SEQ_PORT_CAP_READ | SND_SEQ_PORT_CAP_SUBS_READ, SND_SEQ_PORT_TYPE_MIDI_GENERIC | SND_SEQ_PORT_TYPE_APPLICATION);
	if (myPort < 0 || find(want, &c, &p) || snd_seq_connect_to(seq, myPort, c, p) < 0 || snd_midi_event_new(16, &enc) < 0) { platMidiClose(); return -1; }
	snd_midi_event_no_status(enc, 1);
	return 0;
}

void platMidiSend(const uint8_t *msg, int len)
{
	snd_seq_event_t ev;
	if (!seq) return;
	snd_seq_ev_clear(&ev);
	snd_midi_event_reset_encode(enc);
	if (snd_midi_event_encode(enc, msg, len, &ev) < len || ev.type == SND_SEQ_EVENT_NONE) return;
	snd_seq_ev_set_source(&ev, myPort); snd_seq_ev_set_subs(&ev); snd_seq_ev_set_direct(&ev);
	snd_seq_event_output_direct(seq, &ev);
}

void platMidiClose(void)
{
	if (enc) snd_midi_event_free(enc);
	enc = NULL;
	if (seq) snd_seq_close(seq);
	seq = NULL; myPort = -1;
}

const char *platMidiName(void) { return seq ? portName : ""; }
