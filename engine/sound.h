/* Sound effects (RES.002, mono WAVs at 11 kHz) and music (RES.003, mono WAVs at 22 kHz, read one
 * track at a time), mixed in software to one 22 kHz mono stream for the platform. The numbers are
 * WW.EXE's: an effect is its RES.002 entry, a track its RES.003 entry (the original's "Music
 * Selection"; MIDI comes later). Volumes are the original's 0-64. */
#ifndef SOUND_H
#define SOUND_H
#include <stdint.h>
#include "../src/res.h"

#define SOUND_RATE 22050
#define SOUND_VOICES 12
#define SOUND_CACHE 512

typedef struct { int16_t *pcm; int len, rate; } SoundClip;

typedef struct {
	Res fx;                            /* RES.002 */
	char musicPath[1024];              /* RES.003 */
	SoundClip clip[SOUND_CACHE];       /* effects decoded on first use */
	struct { const SoundClip *c; uint64_t pos; uint32_t step; int gain; } voice[SOUND_VOICES];
	SoundClip music; uint64_t mpos; uint32_t mstep; int track;
	int fxGain, musicGain;             /* 0-256 */
	const int16_t *mv; int mvLen; uint64_t mvPos; uint32_t mvStep;   /* a cinematic's sound: once through, then silence while its clock runs on */
	uint32_t until[SOUND_CACHE];       /* when each effect last started ends (platMillis); 0 not playing */
	int on;                            /* the platform plays it */
	/* with no device at all (the bot): time is the caller's (soundTick) and what was asked for is kept to report */
	int quiet; uint32_t clock;
	uint16_t heard[24]; int nheard;
} Sound;

int  soundOpen(Sound *s, const char *dir);      /* 0 on success (even with no audio device) */
int  soundOpenQuiet(Sound *s, const char *dir); /* no device is opened: effects are only kept in heard[] */
void soundTick(Sound *s, uint32_t ms);          /* a quiet one's clock */
void soundClose(Sound *s);
void soundPlay(Sound *s, int id);               /* an effect; ignored when its number is not there */
int  soundPlaying(Sound *s, int id);            /* started and not yet at its end (by the clock, so with no device too) */
void soundStop(Sound *s, int id);
void soundMusic(Sound *s, int track);           /* -1 stops; the same track again keeps playing */
void soundVolume(Sound *s, int fx, int music);  /* 0-64 each, the original's sliders */
/* A cinematic's sound (the samples stay the caller's; NULL stops it), at the louder of the two
 * volumes. soundMovieAt(): how many of its samples have gone to the platform, the cinematic's
 * clock; -1 when no sound device runs. */
void soundMovie(Sound *s, const int16_t *pcm, int len, int rate);
long soundMovieAt(Sound *s);
#endif
