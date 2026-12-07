#include "gfx.h"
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

void gfxFill(Surface *s, Rect r, uint8_t c)
{
	int y;
	r = clipTo(s, r);
	for (y = r.y0; y < r.y1; y++) memset(s->px + y * s->pitch + r.x0, c, (size_t)(r.x1 - r.x0 > 0 ? r.x1 - r.x0 : 0));
}

void gfxFillClip(Surface *s, Rect clip, Rect r, uint8_t c)
{
	if (r.x0 < clip.x0) r.x0 = clip.x0;
	if (r.y0 < clip.y0) r.y0 = clip.y0;
	if (r.x1 > clip.x1) r.x1 = clip.x1;
	if (r.y1 > clip.y1) r.y1 = clip.y1;
	if (r.x1 > r.x0 && r.y1 > r.y0) gfxFill(s, r, c);
}

void gfxBlit(Surface *s, Rect r, const D3grFrame *f, int x, int y, int opaque)
{
	int sx0 = 0, sy0 = 0, sx1, sy1, j;
	if (!f || !f->pixels) return;
	r = clipTo(s, r);
	sx1 = f->w; sy1 = f->h;
	if (x < r.x0) sx0 = r.x0 - x;
	if (y < r.y0) sy0 = r.y0 - y;
	if (x + sx1 > r.x1) sx1 = r.x1 - x;
	if (y + sy1 > r.y1) sy1 = r.y1 - y;
	if (sx0 >= sx1 || sy0 >= sy1) return;
	for (j = sy0; j < sy1; j++) {
		const uint8_t *src = f->pixels + j * f->w;
		uint8_t *dst = s->px + (y + j) * s->pitch + x;
		if (opaque) memcpy(dst + sx0, src + sx0, (size_t)(sx1 - sx0));
		else {
			int i;
			for (i = sx0; i < sx1; i++) if (src[i]) dst[i] = src[i];
		}
	}
}

void gfxRect(Surface *s, Rect clip, int x0, int y0, int x1, int y1, uint8_t c)
{
	int i;
	clip = clipTo(s, clip);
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
	int i, j;
	if (!f || !f->pixels) return;
	r = clipTo(s, r);
	for (j = 0; j < f->h; j++) {
		const uint8_t *src = f->pixels + j * f->w;
		int yy = y + j;
		if (yy < r.y0 || yy >= r.y1) continue;
		for (i = 0; i < f->w; i++) {
			int xx = x + f->w - 1 - i;
			if (xx >= r.x0 && xx < r.x1 && src[i]) s->px[yy * s->pitch + xx] = src[i];
		}
	}
}
