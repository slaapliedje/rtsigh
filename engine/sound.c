#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sound.h"
#include "../platform/plat.h"

/* A WAV's 16-bit mono PCM (8-bit is widened), read byte by byte so it works on any machine. */
static int decode(const uint8_t *p, uint32_t n, SoundClip *c)
{
	uint32_t at = 12;
	int bits = 16, ch = 1, rate = 11025;
	if (n < 12 || memcmp(p, "RIFF", 4) || memcmp(p + 8, "WAVE", 4)) return -1;
	while (at + 8 <= n) {
		uint32_t sz = le32(p + at + 4), i;
		if (!memcmp(p + at, "fmt ", 4) && sz >= 16) { ch = le16(p + at + 10); rate = (int)le32(p + at + 12); bits = le16(p + at + 22); }
		else if (!memcmp(p + at, "data", 4)) {
			uint32_t bytes = sz < n - at - 8 ? sz : n - at - 8, step = (uint32_t)(bits / 8 * ch);
			if (!step) return -1;
			c->len = (int)(bytes / step); c->rate = rate;
			if (!(c->pcm = malloc((size_t)c->len * 2 + 2))) return -1;
			for (i = 0; i < (uint32_t)c->len; i++) {
				const uint8_t *q = p + at + 8 + i * step;
				c->pcm[i] = bits == 8 ? (int16_t)((q[0] - 128) << 8) : (int16_t)le16(q);
			}
			return 0;
		}
		at += 8 + sz + (sz & 1);
	}
	return -1;
}

static void fill(void *ctx, int16_t *out, int frames)
{
	Sound *s = ctx;
	int i, k;
	for (i = 0; i < frames; i++) {
		int32_t acc = 0;
		for (k = 0; k < SOUND_VOICES; k++) {
			if (!s->voice[k].c) continue;
			acc += s->voice[k].c->pcm[s->voice[k].pos >> 16] * s->voice[k].gain >> 8;
			s->voice[k].pos += s->voice[k].step;
			if ((int)(s->voice[k].pos >> 16) >= s->voice[k].c->len) s->voice[k].c = NULL;
		}
		if (s->music.pcm) {
			acc += s->music.pcm[s->mpos >> 16] * s->musicGain >> 8;
			s->mpos += s->mstep;
			if ((int)(s->mpos >> 16) >= s->music.len) s->mpos = 0;   /* tracks loop */
		}
		if (s->mv) {
			if ((int)(s->mvPos >> 16) < s->mvLen) acc += s->mv[s->mvPos >> 16] * (s->fxGain > s->musicGain ? s->fxGain : s->musicGain) >> 8;
			s->mvPos += s->mvStep;
		}
		out[i] = (int16_t)(acc > 32767 ? 32767 : acc < -32768 ? -32768 : acc);
	}
}

/* The original's volumes are DirectSound attenuations: slider 0-64 gives 20 x v - 1280
 * hundredths of a decibel (0 at full, -12.8 dB at the bottom); we take it as a gain. */
static int gainOf(int v)                 /* 256 x 10^((20 v - 1280) / 2000), rounded: as a table, so no maths library is needed */
{
	static const uint16_t gain[65] = {
		59, 60, 61, 63, 64, 66, 67, 69, 71, 72, 74, 76, 77, 79, 81, 83,
		85, 87, 89, 91, 93, 95, 97, 100, 102, 104, 107, 109, 112, 114, 117, 120,
		123, 125, 128, 131, 134, 137, 141, 144, 147, 151, 154, 158, 162, 165, 169, 173,
		177, 181, 185, 190, 194, 199, 203, 208, 213, 218, 223, 228, 233, 239, 244, 250,
		256
	};
	return gain[v < 0 ? 0 : v > 64 ? 64 : v];
}

static uint32_t now(const Sound *s) { return s->quiet ? s->clock : platMillis(); }

int soundOpenQuiet(Sound *s, const char *dir)
{
	char path[1024];
	memset(s, 0, sizeof *s);
	s->track = -1; s->quiet = 1; s->clock = 1;
	snprintf(path, sizeof path, "%s/Data/RES.002", dir);
	if (resOpen(&s->fx, path)) memset(&s->fx, 0, sizeof s->fx);
	return 0;
}

void soundTick(Sound *s, uint32_t ms) { s->clock += ms; }

int soundOpen(Sound *s, const char *dir)
{
	char path[1024];
	memset(s, 0, sizeof *s);
	s->track = -1;
	snprintf(path, sizeof path, "%s/Data/RES.002", dir);
	if (resOpen(&s->fx, path)) memset(&s->fx, 0, sizeof s->fx);
	snprintf(s->musicPath, sizeof s->musicPath, "%s/Data/RES.003", dir);
	soundVolume(s, 64, 64);
	s->on = !platAudioOpen(SOUND_RATE, fill, s);
	return 0;
}

void soundClose(Sound *s)
{
	int i;
	if (s->on) platAudioClose();
	for (i = 0; i < SOUND_CACHE; i++) free(s->clip[i].pcm);
	free(s->music.pcm);
	if (s->fx.data) resClose(&s->fx);
	memset(s, 0, sizeof *s);
}

void soundVolume(Sound *s, int fx, int music)
{
	if (s->quiet) return;
	platAudioLock(1);
	s->fxGain = gainOf(fx); s->musicGain = gainOf(music);
	platAudioLock(0);
}

void soundPlay(Sound *s, int id)
{
	SoundClip *c;
	int k, best = 0;
	uint32_t n; const uint8_t *p;
	if (getenv("RTSIGH_SOUNDLOG")) fprintf(stderr, "effect %d\n", id);
	if (id < 0 || id >= SOUND_CACHE || !s->fx.data || (uint32_t)id >= s->fx.count) return;
	c = &s->clip[id];
	if (!c->pcm && (!(p = resEntry(&s->fx, (uint32_t)id, &n)) || decode(p, n, c))) return;
	if (s->quiet && s->nheard < (int)(sizeof s->heard / sizeof s->heard[0])) s->heard[s->nheard++] = (uint16_t)id;
	s->until[id] = now(s) + (uint32_t)((uint64_t)c->len * 1000 / (c->rate ? (uint32_t)c->rate : 11025u)) + 1;
	if (!s->on) return;
	platAudioLock(1);
	for (k = 0; k < SOUND_VOICES; k++) {               /* a free voice, else the one furthest along */
		if (!s->voice[k].c) { best = k; break; }
		if (s->voice[k].pos > s->voice[best].pos) best = k;
	}
	s->voice[best].c = c; s->voice[best].pos = 0; s->voice[best].gain = s->fxGain;
	s->voice[best].step = (uint32_t)(((uint64_t)c->rate << 16) / SOUND_RATE);
	platAudioLock(0);
}

int soundPlaying(Sound *s, int id)
{
	return id >= 0 && id < SOUND_CACHE && s->until[id] && (int32_t)(s->until[id] - now(s)) > 0;
}

void soundStop(Sound *s, int id)
{
	int k;
	if (id < 0 || id >= SOUND_CACHE) return;
	s->until[id] = 0;
	if (!s->on) return;
	platAudioLock(1);
	for (k = 0; k < SOUND_VOICES; k++) if (s->voice[k].c == &s->clip[id]) s->voice[k].c = NULL;
	platAudioLock(0);
}

void soundMovie(Sound *s, const int16_t *pcm, int len, int rate)
{
	if (!s->on) return;
	platAudioLock(1);
	s->mv = pcm; s->mvLen = pcm ? len : 0; s->mvPos = 0;
	s->mvStep = rate > 0 ? (uint32_t)(((uint64_t)rate << 16) / SOUND_RATE) : 1u << 16;
	platAudioLock(0);
}

long soundMovieAt(Sound *s)
{
	long at;
	if (!s->on || !s->mv) return -1;
	platAudioLock(1); at = (long)(s->mvPos >> 16); platAudioLock(0);
	return at;
}

void soundMusic(Sound *s, int track)
{
	SoundClip c = { 0, 0, 0 }, old;
	FILE *f;
	uint8_t head[8], *buf = NULL;
	if (!s->on || track == s->track) return;
	if (getenv("RTSIGH_SOUNDLOG")) fprintf(stderr, "music %d -> %d\n", s->track, track);
	if (track >= 0 && (f = fopen(s->musicPath, "rb"))) {   /* just the one entry: the archive is large */
		uint8_t cnt[4];
		if (fread(cnt, 4, 1, f) == 1 && (uint32_t)track < le32(cnt) && !fseek(f, 4 + 4 * track, SEEK_SET) && fread(head, 8, 1, f) == 1) {
			uint32_t a = le32(head), b = le32(head + 4);
			if (b > a && (buf = malloc(b - a)) && !fseek(f, (long)a, SEEK_SET) && fread(buf, b - a, 1, f) == 1) decode(buf, b - a, &c);
			free(buf);
		}
		fclose(f);
	}
	platAudioLock(1);
	old = s->music; s->music = c; s->mpos = 0; s->track = track;
	s->mstep = c.rate ? (uint32_t)(((uint64_t)c.rate << 16) / SOUND_RATE) : 0;
	platAudioLock(0);
	free(old.pcm);
}
