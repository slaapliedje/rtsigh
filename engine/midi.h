/* A Standard MIDI File player: the file's tracks merged into one list of timed messages (tempo
 * changes folded in), sent out through the platform's MIDI port by a timer thread, looping like
 * the original's music. The music volume scales each channel's volume controller. */
#ifndef MIDI_H
#define MIDI_H
#include <stdint.h>

typedef struct { uint32_t us; uint8_t len, b[3]; } MidiEvent;

typedef struct {
	MidiEvent *ev; int nev;
	int at;                            /* next event */
	uint32_t start;                    /* platform ms when the song (re)started */
	uint8_t chVol[16];                 /* the song's own channel volumes */
	int gain;                          /* 0-128 */
	int playing, open;
} Midi;

int  midiOpen(Midi *m, const char *port);     /* 0 when a MIDI port was found */
void midiClose(Midi *m);
int  midiPlay(Midi *m, const char *path);     /* 0 started; -1 no such file (nothing plays) */
void midiStop(Midi *m);
void midiVolume(Midi *m, int v);              /* 0-64, the original's slider */
#endif
