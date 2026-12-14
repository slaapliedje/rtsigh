#include "movie.h"
#include <stdlib.h>
#include <string.h>

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint32_t be24(const uint8_t *p) { return (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2]; }
static uint32_t be16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static uint8_t clip(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

/* ---- the AVI file ---- */

typedef struct {
	Movie *m;
	int video, audio;                  /* stream numbers, -1 none */
	int streams, bits, channels;
	int nframe, capFrame;
	uint8_t *snd; uint32_t sndLen, sndCap;
	int bad;
} Scan;

static int readAt(FILE *f, long at, uint8_t *buf, uint32_t n) { return fseek(f, at, SEEK_SET) || fread(buf, 1, n, f) != n; }

/* One list of chunks, from `at` to `end` in the file. */
static void scanList(Scan *sc, long at, long end, int depth)
{
	uint8_t h[12], d[64];
	Movie *m = sc->m;
	int type = -1;                         /* of the stream header being read: 0 video, 1 sound */
	while (at + 8 <= end && !sc->bad) {
		uint32_t size;
		if (readAt(m->f, at, h, 8)) break;
		size = le32(h + 4);
		if (size > (uint32_t)(end - at - 8)) size = (uint32_t)(end - at - 8);
		if (!memcmp(h, "LIST", 4) || !memcmp(h, "RIFF", 4)) {
			if (size >= 4 && depth < 4 && !readAt(m->f, at + 8, h + 8, 4)) {
				if (!memcmp(h + 8, "strl", 4)) sc->streams++;
				scanList(sc, at + 12, at + 8 + (long)size, depth + 1);
			}
		} else if (!memcmp(h, "avih", 4) && size >= 40 && !readAt(m->f, at + 8, d, 40)) {
			m->usPerFrame = (int)le32(d); m->w = (int)le32(d + 32); m->h = (int)le32(d + 36);
		} else if (!memcmp(h, "strh", 4) && size >= 8 && !readAt(m->f, at + 8, d, 8)) {
			type = !memcmp(d, "vids", 4) ? 0 : !memcmp(d, "auds", 4) ? 1 : -1;
			if (type == 0 && sc->video < 0) { if (memcmp(d + 4, "cvid", 4) && memcmp(d + 4, "CVID", 4)) sc->bad = 1; sc->video = sc->streams - 1; }
			else if (type == 1 && sc->audio < 0) sc->audio = sc->streams - 1;
			else type = -1;
		} else if (!memcmp(h, "strf", 4) && type == 0 && size >= 20 && !readAt(m->f, at + 8, d, 20)) {
			m->w = (int)le32(d + 4); m->h = (int)le32(d + 8);
			if (memcmp(d + 16, "cvid", 4) && memcmp(d + 16, "CVID", 4)) sc->bad = 1;
		} else if (!memcmp(h, "strf", 4) && type == 1 && size >= 16 && !readAt(m->f, at + 8, d, 16)) {
			if (le16(d) != 1) sc->audio = -1;                    /* plain PCM only */
			sc->channels = (int)le16(d + 2); m->pcmRate = (int)le32(d + 4); sc->bits = (int)le16(d + 14);
		} else if (h[0] >= '0' && h[0] <= '9' && h[1] >= '0' && h[1] <= '9') {
			int stream = (h[0] - '0') * 10 + h[1] - '0';
			if (stream == sc->video && (h[2] == 'd')) {
				if (sc->nframe == sc->capFrame) {
					int cap = sc->capFrame ? sc->capFrame * 2 : 512;
					uint32_t *o = realloc(m->off, (size_t)cap * sizeof *o), *l = o ? realloc(m->len, (size_t)cap * sizeof *l) : NULL;
					if (o) m->off = o;
					if (l) m->len = l;
					if (!o || !l) { sc->bad = 1; break; }
					sc->capFrame = cap;
				}
				m->off[sc->nframe] = (uint32_t)(at + 8); m->len[sc->nframe] = size; sc->nframe++;
			} else if (stream == sc->audio && h[2] == 'w' && size) {
				if (sc->sndLen + size > sc->sndCap) {
					uint32_t cap = (sc->sndLen + size) * 2;
					uint8_t *p = realloc(sc->snd, cap);
					if (!p) { sc->bad = 1; break; }
					sc->snd = p; sc->sndCap = cap;
				}
				if (!readAt(m->f, at + 8, sc->snd + sc->sndLen, size)) sc->sndLen += size;
			}
		}
		at += 8 + (long)size + (long)(size & 1);
	}
}

int movieOpen(Movie *m, const char *path)
{
	Scan sc;
	long end;
	memset(m, 0, sizeof *m);
	memset(&sc, 0, sizeof sc);
	sc.m = m; sc.video = sc.audio = -1;
	if (!(m->f = fopen(path, "rb"))) return -1;
	fseek(m->f, 0, SEEK_END); end = ftell(m->f);
	scanList(&sc, 0, end, 0);
	m->frames = sc.nframe;
	if (sc.bad || sc.video < 0 || !sc.nframe || m->w <= 0 || m->h <= 0 || m->w > 1024 || m->h > 1024 || m->usPerFrame <= 0) { free(sc.snd); movieClose(m); return -1; }
	m->rgb = calloc((size_t)m->w * (size_t)m->h, 3);
	m->v4 = calloc(MOVIE_STRIPS, sizeof *m->v4); m->v1 = calloc(MOVIE_STRIPS, sizeof *m->v1);
	if (!m->rgb || !m->v4 || !m->v1) { free(sc.snd); movieClose(m); return -1; }
	if (sc.audio >= 0 && sc.sndLen && sc.channels >= 1 && sc.channels <= 2 && (sc.bits == 8 || sc.bits == 16) && m->pcmRate > 0) {
		int step = sc.channels * sc.bits / 8, n = (int)(sc.sndLen / (uint32_t)step), i, c;
		if ((m->pcm = malloc((size_t)n * sizeof *m->pcm))) {
			for (i = 0; i < n; i++) {
				int v = 0;
				for (c = 0; c < sc.channels; c++) {
					const uint8_t *p = sc.snd + (size_t)i * (size_t)step + (size_t)c * (size_t)(sc.bits / 8);
					v += sc.bits == 16 ? (int16_t)le16(p) : ((int)p[0] - 128) * 256;
				}
				m->pcm[i] = (int16_t)(v / sc.channels);
			}
			m->pcmLen = n;
		}
	}
	free(sc.snd);
	return 0;
}

void movieClose(Movie *m)
{
	if (m->f) fclose(m->f);
	free(m->off); free(m->len); free(m->buf); free(m->rgb); free(m->v4); free(m->v1); free(m->pcm);
	memset(m, 0, sizeof *m);
}

/* ---- Cinepak ----
 * A picture: 10 bytes (flags, 24-bit length, width, height, strip count), then strips. A strip:
 * 12 bytes (id, 24-bit length, top, left, bottom, right; in practice only bottom counts, as the
 * strip's height below the one before), then chunks of id and 24-bit length:
 *   0x20 / 0x22  the strip's detailed (V4) / smooth (V1) codebook whole: entries of four
 *                brightnesses and two colour differences (0x24 / 0x26: brightness alone);
 *   0x21 / 0x23  (0x25 / 0x27) the same in part: a bit a entry, 32 at a time, 1 = given;
 *   0x30         every 4 x 4 block: a bit, 1 = four V4 entries (one a quarter), 0 = one V1 entry
 *                (one brightness a quarter);
 *   0x31         the same after a bit that says whether the block changes at all;
 *   0x32         every block one V1 entry.
 * Without flag bit 0 a strip starts from the codebooks of the strip above it. */

static void codebook(uint8_t (*cb)[12], int id, const uint8_t *p, const uint8_t *end)
{
	int n = (id & 4) ? 4 : 6, i, k;
	uint32_t flag = 0, mask = 0;
	for (i = 0; i < 256; i++) {
		if ((id & 1) && !(mask >>= 1)) {
			if (end - p < 4) break;
			flag = be32(p); p += 4; mask = 0x80000000u;
		}
		if (!(id & 1) || (flag & mask)) {
			int u = 0, v = 0;
			if (end - p < n) break;
			if (n == 6) { u = (int8_t)p[4]; v = (int8_t)p[5]; }
			for (k = 0; k < 4; k++) {
				cb[i][k * 3] = clip(p[k] + v * 2);
				cb[i][k * 3 + 1] = clip(p[k] - u / 2 - v);
				cb[i][k * 3 + 2] = clip(p[k] + u * 2);
			}
			p += n;
		}
	}
}

static int vectors(Movie *m, int strip, int id, int y1, int y2, const uint8_t *p, const uint8_t *end)
{
	uint32_t flag = 0, mask = 0;
	int x, y, q, k;
	for (y = y1; y < y2; y += 4)
		for (x = 0; x < m->w; x += 4) {
			int in = y + 4 <= m->h && x + 4 <= m->w;
			uint8_t *at = m->rgb + ((size_t)y * (size_t)m->w + (size_t)x) * 3;
			if ((id & 1) && !(mask >>= 1)) {
				if (end - p < 4) return -1;
				flag = be32(p); p += 4; mask = 0x80000000u;
			}
			if ((id & 1) && !(flag & mask)) continue;        /* as it was */
			if (!(id & 2) && !(mask >>= 1)) {
				if (end - p < 4) return -1;
				flag = be32(p); p += 4; mask = 0x80000000u;
			}
			if ((id & 2) || !(flag & mask)) {                /* V1: a pixel of the entry for each quarter */
				const uint8_t *e;
				if (end - p < 1) return -1;
				e = m->v1[strip][*p++];
				if (in) for (q = 0; q < 4; q++)
					for (k = 0; k < 4; k++) memcpy(at + ((size_t)((q >> 1) * 2 + (k >> 1)) * (size_t)m->w + (size_t)((q & 1) * 2 + (k & 1))) * 3, e + q * 3, 3);
			} else {                                         /* V4: an entry for each quarter */
				if (end - p < 4) return -1;
				if (in) for (q = 0; q < 4; q++) {
					const uint8_t *e = m->v4[strip][p[q]];
					for (k = 0; k < 4; k++) memcpy(at + ((size_t)((q >> 1) * 2 + (k >> 1)) * (size_t)m->w + (size_t)((q & 1) * 2 + (k & 1))) * 3, e + k * 3, 3);
				}
				p += 4;
			}
		}
	return 0;
}

static int picture(Movie *m, const uint8_t *d, uint32_t size)
{
	const uint8_t *p = d + 10, *end = d + size;
	int flags, strips, i, y0 = 0;
	if (size < 10) return size ? -1 : 0;                         /* an empty chunk: the picture stays */
	flags = d[0]; strips = (int)be16(d + 8);
	if (strips > MOVIE_STRIPS) return -1;
	for (i = 0; i < strips; i++) {
		const uint8_t *se;
		int y2;
		uint32_t len;
		if (end - p < 12) return -1;
		y2 = y0 + (int)be16(p + 8);
		len = be24(p + 1);
		if (len < 12) return -1;
		len -= 12; p += 12;
		if (len > (uint32_t)(end - p)) len = (uint32_t)(end - p);
		se = p + len;
		if (i > 0 && !(flags & 1)) { memcpy(m->v4[i], m->v4[i - 1], sizeof m->v4[i]); memcpy(m->v1[i], m->v1[i - 1], sizeof m->v1[i]); }
		while (se - p >= 4) {
			int id = p[0];
			uint32_t cl = be24(p + 1);
			const uint8_t *ce;
			if (cl < 4) return -1;
			cl -= 4; p += 4;
			if (cl > (uint32_t)(se - p)) cl = (uint32_t)(se - p);
			ce = p + cl;
			if ((id & 0xf8) == 0x20) codebook((id & 2) ? m->v1[i] : m->v4[i], id, p, ce);
			else if (id >= 0x30 && id <= 0x32) { if (vectors(m, i, id, y0, y2, p, ce)) return -1; p = ce; break; }
			p = ce;
		}
		p = se; y0 = y2;
	}
	return 0;
}

int movieSeek(Movie *m, int frame)
{
	if (frame >= m->frames) frame = m->frames - 1;
	while (m->at <= frame) {
		uint32_t n = m->len[m->at];
		if (n > m->bufCap) {
			uint8_t *b = realloc(m->buf, n);
			if (!b) return -1;
			m->buf = b; m->bufCap = n;
		}
		if (n && readAt(m->f, (long)m->off[m->at], m->buf, n)) return -1;
		m->at++;
		if (picture(m, m->buf, n)) return -1;
	}
	return 0;
}

/* Each screen pixel takes the film pixel under it through an ordered dither: the 4 x 4 threshold
 * of its place chooses a table that gives each of red, green and blue its step of the colour cube,
 * already multiplied by 36, 6 or 1. Where each screen column reads from is worked out once a call:
 * no division a pixel (20 cycles each on the 68080), four pixels at a time with their tables fixed. */
void movieBlit(const Movie *m, Surface *out, int x0, int y0, int scale, const uint8_t cube[216])
{
	static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
	static uint8_t lr[16][256], lg[16][256], lb[16][256];
	static int ready;
	static uint32_t from[4096];                          /* screen column - xa: the byte of its film pixel in a row */
	int x, y, xa, xb, ya, yb, sy, sub;
	if (!ready) {
		int t, v;
		for (t = 0; t < 16; t++)
			for (v = 0; v < 256; v++) {
				int l = (v * 5 * 16 + t * 255 + 127) / (255 * 16);
				lr[t][v] = (uint8_t)(l * 36); lg[t][v] = (uint8_t)(l * 6); lb[t][v] = (uint8_t)l;
			}
		ready = 1;
	}
	if (scale < 1) scale = 1;
	xa = x0 < 0 ? -x0 : 0; xb = m->w * scale; if (x0 + xb > out->w) xb = out->w - x0;   /* the columns and rows on the screen */
	ya = y0 < 0 ? -y0 : 0; yb = m->h * scale; if (y0 + yb > out->h) yb = out->h - y0;
	if (xa >= xb || ya >= yb || xb - xa > 4096) return;
	for (x = xa; x < xb; x++) from[x - xa] = (uint32_t)(x / scale) * 3;
	sy = ya / scale; sub = ya % scale;
	for (y = ya; y < yb; y++) {
		const uint8_t *src = m->rgb + (size_t)sy * (size_t)m->w * 3;
		const uint8_t *b = bayer[y & 3];
		uint8_t *dst = out->px + (size_t)(y0 + y) * (size_t)out->pitch + x0;
		const uint32_t *f = from;
		x = xa;
		while (x < xb && (x & 3)) {                     /* up to the first column of a four */
			const uint8_t *px = src + *f++; int t = b[x & 3];
			dst[x++] = cube[lr[t][px[0]] + lg[t][px[1]] + lb[t][px[2]]];
		}
		{
			const uint8_t *r0 = lr[b[0]], *g0 = lg[b[0]], *b0 = lb[b[0]], *r1 = lr[b[1]], *g1 = lg[b[1]], *b1 = lb[b[1]];
			const uint8_t *r2 = lr[b[2]], *g2 = lg[b[2]], *b2 = lb[b[2]], *r3 = lr[b[3]], *g3 = lg[b[3]], *b3 = lb[b[3]];
			for (; x + 4 <= xb; x += 4, f += 4) {
				const uint8_t *p0 = src + f[0], *p1 = src + f[1], *p2 = src + f[2], *p3 = src + f[3];
				dst[x] = cube[r0[p0[0]] + g0[p0[1]] + b0[p0[2]]];
				dst[x + 1] = cube[r1[p1[0]] + g1[p1[1]] + b1[p1[2]]];
				dst[x + 2] = cube[r2[p2[0]] + g2[p2[1]] + b2[p2[2]]];
				dst[x + 3] = cube[r3[p3[0]] + g3[p3[1]] + b3[p3[2]]];
			}
		}
		while (x < xb) {
			const uint8_t *px = src + *f++; int t = b[x & 3];
			dst[x++] = cube[lr[t][px[0]] + lg[t][px[1]] + lb[t][px[2]]];
		}
		if (++sub == scale) { sub = 0; sy++; }
	}
}
