#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "midi.h"
#include "../platform/plat.h"

typedef struct { uint64_t tick; int track, order; MidiEvent e; uint32_t tempo; int isTempo; } Raw;

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static int vlq(const uint8_t *p, uint32_t n, uint32_t *at, uint32_t *v)
{
	int k;
	*v = 0;
	for (k = 0; k < 4 && *at < n; k++) { uint8_t b = p[(*at)++]; *v = *v << 7 | (b & 0x7f); if (!(b & 0x80)) return 0; }
	return -1;
}

static int byTime(const void *a, const void *b)
{
	const Raw *x = a, *y = b;
	if (x->tick != y->tick) return x->tick < y->tick ? -1 : 1;
	if (x->isTempo != y->isTempo) return y->isTempo - x->isTempo;   /* a tempo change first */
	return x->order - y->order;
}

/* The file's channel messages in time order with their times in microseconds; 0 on success. */
static int load(Midi *m, const uint8_t *d, uint32_t n)
{
	uint32_t at = 14, div, ntr, t, i;
	Raw *raw = NULL; int nraw = 0, cap = 0, order = 0;
	uint64_t lastTick = 0; double us = 0; uint32_t tempo = 500000;
	if (n < 14 || memcmp(d, "MThd", 4)) return -1;
	ntr = (uint32_t)(d[10] << 8 | d[11]); div = (uint32_t)(d[12] << 8 | d[13]);
	if (div & 0x8000 || !div) return -1;             /* SMPTE timing: not in War Wind's files */
	at = 8 + be32(d + 4);
	for (t = 0; t < ntr && at + 8 <= n; t++) {
		uint32_t len = be32(d + at + 4), p = at + 8, end = p + len, dt; uint64_t tick = 0; uint8_t run = 0;
		if (memcmp(d + at, "MTrk", 4) || end > n) break;
		while (p < end) {
			uint8_t st; Raw r;
			if (vlq(d, end, &p, &dt) || p >= end) break;
			tick += dt;
			st = d[p];
			if (st & 0x80) { p++; if (st < 0xf0) run = st; } else st = run;
			memset(&r, 0, sizeof r); r.tick = tick; r.track = (int)t; r.order = order++;
			if (st == 0xff || st == 0xf0 || st == 0xf7) {
				uint8_t type = st == 0xff && p < end ? d[p++] : 0; uint32_t l;
				if (vlq(d, end, &p, &l)) break;
				if (st == 0xff && type == 0x51 && l == 3 && p + 3 <= end) { r.isTempo = 1; r.tempo = (uint32_t)(d[p] << 16 | d[p + 1] << 8 | d[p + 2]); }
				p += l;
				if (st == 0xff && type == 0x2f) break;
				if (!r.isTempo) continue;
			} else {
				int k = (st & 0xf0) == 0xc0 || (st & 0xf0) == 0xd0 ? 1 : 2;
				if (!(st & 0x80) || p + (uint32_t)k > end) break;
				r.e.len = (uint8_t)(1 + k); r.e.b[0] = st; r.e.b[1] = d[p]; r.e.b[2] = k > 1 ? d[p + 1] : 0;
				p += (uint32_t)k;
			}
			if (nraw == cap) { Raw *q = realloc(raw, (size_t)(cap = cap ? cap * 2 : 1024) * sizeof *raw); if (!q) { free(raw); return -1; } raw = q; }
			raw[nraw++] = r;
		}
		at = end;
	}
	qsort(raw, (size_t)nraw, sizeof *raw, byTime);
	if (!(m->ev = malloc((size_t)(nraw ? nraw : 1) * sizeof *m->ev))) { free(raw); return -1; }
	for (i = 0, m->nev = 0; i < (uint32_t)nraw; i++) {
		us += (double)(raw[i].tick - lastTick) * tempo / div; lastTick = raw[i].tick;
		if (raw[i].isTempo) { tempo = raw[i].tempo ? raw[i].tempo : 500000; continue; }
		m->ev[m->nev] = raw[i].e; m->ev[m->nev].us = (uint32_t)us; m->nev++;
	}
	free(raw);
	return 0;
}

static void send(Midi *m, const MidiEvent *e)
{
	uint8_t b[3]; memcpy(b, e->b, 3);
	if ((b[0] & 0xf0) == 0xb0 && b[1] == 7) {           /* channel volume: the song's, scaled by ours */
		m->chVol[b[0] & 15] = b[2];
		b[2] = (uint8_t)(b[2] * m->gain / 128);
	}
	platMidiSend(b, e->len);
}

static void silence(Midi *m)
{
	int c;
	(void)m;
	for (c = 0; c < 16; c++) {
		uint8_t off[3] = { (uint8_t)(0xb0 | c), 123, 0 }, sus[3] = { (uint8_t)(0xb0 | c), 64, 0 };
		platMidiSend(sus, 3); platMidiSend(off, 3);
	}
}

static void tick(void *ctx, uint32_t now)
{
	Midi *m = ctx;
	if (!m->playing || !m->nev) return;
	while (m->at < m->nev && now - m->start >= m->ev[m->at].us / 1000) send(m, &m->ev[m->at++]);
	if (m->at >= m->nev) { silence(m); m->at = 0; m->start = now + 500; }   /* loop, after a breath (ours) */
}

int midiOpen(Midi *m, const char *port)
{
	memset(m, 0, sizeof *m);
	m->gain = 128;
	if (platMidiOpen(port)) return -1;
	m->open = 1;
	platTimerStart(tick, m);
	return 0;
}

void midiClose(Midi *m)
{
	if (!m->open) return;
	midiStop(m);
	platTimerStop();
	platMidiClose();
	free(m->ev);
	memset(m, 0, sizeof *m);
}

void midiStop(Midi *m)
{
	if (!m->open) return;
	platTimerLock(1);
	if (m->playing) silence(m);
	m->playing = 0;
	free(m->ev); m->ev = NULL; m->nev = 0;
	platTimerLock(0);
}

int midiPlay(Midi *m, const char *path)
{
	FILE *f; long n; uint8_t *d; Midi tmp; int c;
	midiStop(m);
	if (!m->open || !(f = fopen(path, "rb"))) return -1;
	fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
	if (n <= 0 || !(d = malloc((size_t)n)) || fread(d, (size_t)n, 1, f) != 1) { fclose(f); return -1; }
	fclose(f);
	memset(&tmp, 0, sizeof tmp);
	c = load(&tmp, d, (uint32_t)n);
	free(d);
	if (c) return -1;
	platTimerLock(1);
	m->ev = tmp.ev; m->nev = tmp.nev; m->at = 0; m->start = platMillis(); m->playing = 1;
	for (c = 0; c < 16; c++) {                          /* GM defaults before the song sets its own */
		uint8_t v[3] = { (uint8_t)(0xb0 | c), 7, (uint8_t)(100 * m->gain / 128) };
		m->chVol[c] = 100; platMidiSend(v, 3);
	}
	platTimerLock(0);
	return 0;
}

void midiVolume(Midi *m, int v)
{
	int c;
	if (!m->open) return;
	platTimerLock(1);
	m->gain = v <= 0 ? 0 : v >= 64 ? 128 : v * 2;
	for (c = 0; c < 16 && m->playing; c++) {
		uint8_t b[3] = { (uint8_t)(0xb0 | c), 7, (uint8_t)(m->chVol[c] * m->gain / 128) };
		platMidiSend(b, 3);
	}
	platTimerLock(0);
}
