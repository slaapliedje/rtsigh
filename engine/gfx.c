#include "gfx.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

int gfxInit(Surface *s, int w, int h)
{
	s->w = w; s->h = h; s->pitch = w;
	s->px = calloc((size_t)w * h, 1);
	return s->px ? 0 : -1;
}

void gfxFree(Surface *s) { free(s->px); s->px = NULL; }

static Rect clipTo(const Surface *s, Rect r)
{
	if (r.x0 < 0) r.x0 = 0;
	if (r.y0 < 0) r.y0 = 0;
	if (r.x1 > s->w) r.x1 = s->w;
	if (r.y1 > s->h) r.y1 = s->h;
	return r;
}

/* Summing (gfx.h): while on, the drawing calls draw nothing and fold what they were asked for into
 * two sums, and note whether any of it would have touched the hole. */
static struct { int on, holed; uint32_t a, b; Rect hole; } sum;

static void sumAdd(uint32_t v) { sum.a = (sum.a ^ v) * 0x01000193u; sum.b = (sum.b + v) * 0x85EBCA77u ^ sum.b >> 15; }
static void sumRect(Rect r)                              /* r: what would be drawn on, cut to the surface */
{
	sumAdd((uint32_t)r.x0); sumAdd((uint32_t)r.y0); sumAdd((uint32_t)r.x1); sumAdd((uint32_t)r.y1);
	if (r.x0 < r.x1 && r.y0 < r.y1 && r.x0 < sum.hole.x1 && r.x1 > sum.hole.x0 && r.y0 < sum.hole.y1 && r.y1 > sum.hole.y0) sum.holed = 1;
}
static void sumPicture(int op, const Surface *s, Rect r, const D3grFrame *f, int x, int y, int how)
{
	Rect at = { x, y, x + f->w, y + f->h };
	r = clipTo(s, r);
	if (at.x0 < r.x0) at.x0 = r.x0;
	if (at.y0 < r.y0) at.y0 = r.y0;
	if (at.x1 > r.x1) at.x1 = r.x1;
	if (at.y1 > r.y1) at.y1 = r.y1;
	sumAdd((uint32_t)op); sumAdd((uint32_t)(uintptr_t)f); sumAdd((uint32_t)((uint64_t)(uintptr_t)f >> 32));
	sumAdd((uint32_t)x); sumAdd((uint32_t)y); sumAdd((uint32_t)how);
	sumRect(at);
}

void gfxSumBegin(Rect hole) { sum.on = 1; sum.holed = 0; sum.a = 0x811C9DC5u; sum.b = 0x7F4A7C15u; sum.hole = hole; }
int gfxSumEnd(uint32_t out[2]) { sum.on = 0; out[0] = sum.a; out[1] = sum.b; return !sum.holed; }

void gfxFill(Surface *s, Rect r, uint8_t c)
{
	int y;
	r = clipTo(s, r);
	if (sum.on) { sumAdd(1); sumAdd(c); sumRect(r); return; }
	for (y = r.y0; y < r.y1; y++) memset(s->px + y * s->pitch + r.x0, c, (size_t)(r.x1 - r.x0 > 0 ? r.x1 - r.x0 : 0));
}

void gfxFillClip(Surface *s, Rect clip, Rect r, uint8_t c)
{
	if (r.x0 < clip.x0) r.x0 = clip.x0;
	if (r.y0 < clip.y0) r.y0 = clip.y0;
	if (r.x1 > clip.x1) r.x1 = clip.x1;
	if (r.y1 > clip.y1) r.y1 = clip.y1;
	if (sum.on) { sumAdd(2); sumAdd(c); sumRect(clipTo(s, r)); return; }
	if (r.x1 > r.x0 && r.y1 > r.y0) gfxFill(s, r, c);
}

/* Where a frame's rows have colour: h offsets, then for each row a count and that many pairs
 * (first column, the column after the last), 16 bits each. Made at a frame's first drawing and
 * kept with it: a picture of a tree is mostly nothing, and looking at every pixel of its box
 * every time is what drawing costs on a slow machine. NULL without memory. */
const uint32_t *gfxRuns(const D3grFrame *f)
{
	uint32_t *r = NULL, n = 0;
	uint16_t *d = NULL;
	int i, j, pass;
	if (f->runs) return f->runs;
	for (pass = 0; pass < 2; pass++) {
		if (pass) {
			if (!(r = malloc(4u * f->h + 2u * n))) return NULL;
			d = (uint16_t *)(r + f->h); n = 0;
		}
		for (j = 0; j < f->h; j++) {
			const uint8_t *src = f->pixels + j * f->w;
			uint32_t at = n++;                              /* the row's count */
			if (pass) { r[j] = at; d[at] = 0; }
			for (i = 0; i < f->w; ) {
				int a;
				while (i < f->w && !src[i]) i++;
				if (i == f->w) break;
				a = i;
				while (i < f->w && src[i]) i++;
				if (pass) { d[n] = (uint16_t)a; d[n + 1] = (uint16_t)i; d[at]++; }
				n += 2;
			}
		}
	}
	((D3grFrame *)f)->runs = r;                             /* a cache on the frame: the picture itself is not changed */
	return r;
}

void gfxBlit(Surface *s, Rect r, const D3grFrame *f, int x, int y, int opaque)
{
	int sx0 = 0, sy0 = 0, sx1, sy1, j;
	const uint32_t *runs = NULL;
	if (!f || !f->pixels) return;
	if (sum.on) { sumPicture(3, s, r, f, x, y, opaque); return; }
	r = clipTo(s, r);
	sx1 = f->w; sy1 = f->h;
	if (x < r.x0) sx0 = r.x0 - x;
	if (y < r.y0) sy0 = r.y0 - y;
	if (x + sx1 > r.x1) sx1 = r.x1 - x;
	if (y + sy1 > r.y1) sy1 = r.y1 - y;
	if (sx0 >= sx1 || sy0 >= sy1) return;
	if (!opaque) runs = gfxRuns(f);
	for (j = sy0; j < sy1; j++) {
		const uint8_t *src = f->pixels + j * f->w;
		uint8_t *dst = s->px + (y + j) * s->pitch + x;
		if (opaque) memcpy(dst + sx0, src + sx0, (size_t)(sx1 - sx0));
		else if (runs) {
			const uint16_t *p = (const uint16_t *)(runs + f->h) + runs[j];
			int n = *p++;
			for (; n; n--, p += 2) {
				int a = p[0], b = p[1];
				if (a < sx0) a = sx0;
				if (b > sx1) b = sx1;
				if (b - a >= 16) memcpy(dst + a, src + a, (size_t)(b - a));
				else for (; a < b; a++) dst[a] = src[a];
			}
		} else {
			int i;
			for (i = sx0; i < sx1; i++) if (src[i]) dst[i] = src[i];
		}
	}
}

void gfxRect(Surface *s, Rect clip, int x0, int y0, int x1, int y1, uint8_t c)
{
	int i;
	clip = clipTo(s, clip);
	if (sum.on) {
		Rect at = { x0 < clip.x0 ? clip.x0 : x0, y0 < clip.y0 ? clip.y0 : y0, x1 + 1 > clip.x1 ? clip.x1 : x1 + 1, y1 + 1 > clip.y1 ? clip.y1 : y1 + 1 };
		sumAdd(4); sumAdd(c); sumAdd((uint32_t)x0); sumAdd((uint32_t)y0); sumAdd((uint32_t)x1); sumAdd((uint32_t)y1); sumRect(at);
		return;
	}
	for (i = x0; i <= x1; i++) {
		if (i < clip.x0 || i >= clip.x1) continue;
		if (y0 >= clip.y0 && y0 < clip.y1) s->px[y0 * s->pitch + i] = c;
		if (y1 >= clip.y0 && y1 < clip.y1) s->px[y1 * s->pitch + i] = c;
	}
	for (i = y0; i <= y1; i++) {
		if (i < clip.y0 || i >= clip.y1) continue;
		if (x0 >= clip.x0 && x0 < clip.x1) s->px[i * s->pitch + x0] = c;
		if (x1 >= clip.x0 && x1 < clip.x1) s->px[i * s->pitch + x1] = c;
	}
}

void gfxBlitFaint(Surface *s, Rect r, const D3grFrame *f, int x, int y, int mirror)
{
	int i, j;
	if (!f || !f->pixels) return;
	if (sum.on) { sumPicture(5, s, r, f, x, y, mirror); return; }
	r = clipTo(s, r);
	for (j = 0; j < f->h; j++) {
		const uint8_t *src = f->pixels + j * f->w;
		int yy = y + j;
		if (yy < r.y0 || yy >= r.y1) continue;
		for (i = 0; i < f->w; i++) {
			int xx = mirror ? x + f->w - 1 - i : x + i;
			if (((xx + yy) & 1) && xx >= r.x0 && xx < r.x1 && src[i]) s->px[yy * s->pitch + xx] = src[i];
		}
	}
}

void gfxBlitMirror(Surface *s, Rect r, const D3grFrame *f, int x, int y)
{
	int i, j, i0, i1;
	const uint32_t *runs;
	if (!f || !f->pixels) return;
	if (sum.on) { sumPicture(6, s, r, f, x, y, 0); return; }
	r = clipTo(s, r);
	i0 = x + f->w - r.x1; i1 = x + f->w - r.x0;            /* the frame's columns that land inside r: column i goes to x + w - 1 - i */
	if (i0 < 0) i0 = 0;
	if (i1 > f->w) i1 = f->w;
	if (i0 >= i1) return;
	runs = gfxRuns(f);
	for (j = 0; j < f->h; j++) {
		const uint8_t *src = f->pixels + j * f->w;
		int yy = y + j;
		uint8_t *dst;
		if (yy < r.y0 || yy >= r.y1) continue;
		dst = s->px + yy * s->pitch + x + f->w - 1;        /* column 0's place; column i is i to the left */
		if (runs) {
			const uint16_t *p = (const uint16_t *)(runs + f->h) + runs[j];
			int n = *p++;
			for (; n; n--, p += 2) {
				int a = p[0], b = p[1];
				if (a < i0) a = i0;
				if (b > i1) b = i1;
				for (; a < b; a++) dst[-a] = src[a];
			}
		} else
			for (i = i0; i < i1; i++) if (src[i]) dst[-i] = src[i];
	}
}
