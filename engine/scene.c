#include <stdlib.h>
#include <string.h>
#include "scene.h"

#define MARGIN 256                     /* as view.c: how far a thing's picture may reach from its square */

typedef struct { const D3grFrame *f; int x, y; uint8_t mirror, faint; } Pic;

static struct {
	uint8_t *px; int vw, vh;           /* the kept picture, the view's size */
	uint32_t *sig, *was;               /* two sums a map square: this frame's list, and the kept picture's */
	uint8_t *flag;                     /* a byte a map square: VIEW_SQ_DARK, VIEW_SQ_KEEP (the view's `dark` while drawing) */
	int gw, gh;
	Pic *pic; int npic, cap, lost;      /* lost: a picture could not be listed (no memory): this frame's picture is not one to keep */
	int valid, x, y, sx, sy, style;    /* is the kept picture of this world; the view's place when it was made */
	unsigned made; const void *cell;
} sc;

void sceneFree(void)
{
	free(sc.px); free(sc.sig); free(sc.was); free(sc.flag); free(sc.pic);
	memset(&sc, 0, sizeof sc);
}

int sceneBegin(View *v, const World *w, Fog *f, const Surface *s)
{
	int vw = v->screen.x1 - v->screen.x0, vh = v->screen.y1 - v->screen.y0;
	int sx0 = v->x / WORLD_SQ, sy0 = v->y / WORLD_SQ, sx1 = (v->x + vw - 1) / WORLD_SQ, sy1 = (v->y + vh - 1) / WORLD_SQ, qx, qy;
	if (vw <= 0 || vh <= 0 || v->screen.x0 < 0 || v->screen.y0 < 0 || v->screen.x1 > s->w || v->screen.y1 > s->h) return 0;
	if (!sc.px || sc.vw != vw || sc.vh != vh) {
		uint8_t *px = realloc(sc.px, (size_t)vw * (size_t)vh);
		if (!px) return 0;
		sc.px = px; sc.vw = vw; sc.vh = vh; sc.valid = 0;
	}
	if (!sc.sig || sc.gw != w->gw || sc.gh != w->gh) {
		size_t n = (size_t)w->gw * (size_t)w->gh;
		free(sc.sig); free(sc.was); free(sc.flag);
		sc.sig = malloc(n * 2 * sizeof *sc.sig); sc.was = malloc(n * 2 * sizeof *sc.was); sc.flag = malloc(n);
		sc.gw = w->gw; sc.gh = w->gh; sc.valid = 0;
		if (!sc.sig || !sc.was || !sc.flag) { free(sc.sig); free(sc.was); free(sc.flag); sc.sig = sc.was = NULL; sc.flag = NULL; return 0; }
	}
	if (sc.made != w->made || sc.cell != w->cell || sc.style != f->style || sc.sx != v->screen.x0 || sc.sy != v->screen.y0) sc.valid = 0;
	fogPrepare(f, v, w, s);
	/* every square of the view starts its sums from its light: the four corners decide whether it
	 * is in sight, out of sight or on the soft edge, and how the edge is shaded */
	for (qy = sy0; qy <= sy1 && qy < sc.gh; qy++)
		for (qx = sx0; qx <= sx1 && qx < sc.gw; qx++) {
			int q = qy * sc.gw + qx;
			uint32_t l = 0;
			if (f->style != FOG_OFF) {
				const uint8_t *L = f->light + qy * (f->gw + 1) + qx;
				l = (uint32_t)L[0] | (uint32_t)L[1] << 8 | (uint32_t)L[f->gw + 1] << 16 | (uint32_t)L[f->gw + 2] << 24;
			}
			sc.sig[2 * q] = (0x811C9DC5u ^ l) * 0x01000193u; sc.sig[2 * q + 1] = l * 0x9E3779B1u + 0x7F4A7C15u;
			sc.flag[q] = v->dark ? v->dark[q] & VIEW_SQ_DARK : 0;
		}
	sc.npic = 0; sc.lost = 0;
	return 1;
}

void sceneAdd(const View *v, const D3grFrame *fr, int x, int y, int mirror, int faint)
{
	int x0 = x < v->screen.x0 ? v->screen.x0 : x, y0 = y < v->screen.y0 ? v->screen.y0 : y;
	int x1, y1, qx, qy;
	uint32_t k1, k2, mx, my;
	if (!fr || !fr->pixels) return;
	x1 = x + fr->w > v->screen.x1 ? v->screen.x1 : x + fr->w; y1 = y + fr->h > v->screen.y1 ? v->screen.y1 : y + fr->h;
	if (x0 >= x1 || y0 >= y1) return;
	if (sc.npic == sc.cap) {
		int cap = sc.cap ? sc.cap * 2 : 512;
		Pic *p = realloc(sc.pic, (size_t)cap * sizeof *p);
		if (!p) { sc.lost = 1; return; }
		sc.pic = p; sc.cap = cap;
	}
	sc.pic[sc.npic++] = (Pic){ fr, x, y, (uint8_t)(mirror != 0), (uint8_t)(faint != 0) };
	/* what the picture is and where on the map: the same while it and the view's squares stand */
	mx = (uint32_t)(x - v->screen.x0 + v->x); my = (uint32_t)(y - v->screen.y0 + v->y);
	k1 = (uint32_t)(uintptr_t)fr ^ (uint32_t)((uint64_t)(uintptr_t)fr >> 32) ^ mx * 0x9E3779B1u ^ my * 0x85EBCA6Bu ^ (uint32_t)(mirror ? 1 : 0) ^ (uint32_t)(faint ? 2 : 0);
	k2 = (uint32_t)(uintptr_t)fr * 3u + mx * 668265263u + my * 2246822519u + (uint32_t)(mirror ? 5 : 0) + (uint32_t)(faint ? 11 : 0);
	x0 = (x0 - v->screen.x0 + v->x) / WORLD_SQ; x1 = (x1 - 1 - v->screen.x0 + v->x) / WORLD_SQ;
	y0 = (y0 - v->screen.y0 + v->y) / WORLD_SQ; y1 = (y1 - 1 - v->screen.y0 + v->y) / WORLD_SQ;
	if (x1 >= sc.gw) x1 = sc.gw - 1;
	if (y1 >= sc.gh) y1 = sc.gh - 1;
	for (qy = y0; qy <= y1; qy++)
		for (qx = x0; qx <= x1; qx++) {
			uint32_t *g = sc.sig + 2 * (qy * sc.gw + qx);
			g[0] = (g[0] ^ k1) * 0x01000193u; g[1] = (g[1] + k2) * 0x85EBCA77u ^ g[1] >> 15;
		}
}

void sceneThings(const View *v, const World *w)
{
	int vw = v->screen.x1 - v->screen.x0, vh = v->screen.y1 - v->screen.y0, i;
	int ox = v->screen.x0 - v->x, oy = v->screen.y0 - v->y;   /* map -> screen */
	for (i = 0; i < w->nThing; i++) {                  /* sorted back to front */
		const Thing *t = &w->thing[w->order[i]];
		const D3grFrame *f; int fr;
		if (t->hidden || t->unseen || t->kind == THING_GONE) continue;
		if (t->y < v->y - MARGIN || t->y > v->y + vh + MARGIN || t->x < v->x - MARGIN || t->x > v->x + vw + MARGIN) continue;
		if (t->corner) {
			int k, dx, dy;
			for (k = 0; k < 4; k++) if ((f = viewCorner(t->corner, k, &dx, &dy)) != NULL) sceneAdd(v, f, ox + t->x + t->ox + dx, oy + t->y + t->oy + dy, 0, 0);
		}
		fr = t->frame; if (t->roofed && !(fr & 1) && t->set->count > fr + 1) fr++;
		if (w->game == 1 && t->kind == THING_BUILDING && t->type < 24 && (fr & 1) && t->set->count > fr) {
			/* War Wind: the roofed picture (1, damaged 3) is the roof alone; it goes over the open one (0, 2) */
			f = &t->set->frame[fr - 1];
			sceneAdd(v, f, ox + t->x + t->ox + f->x - WORLD_ANCHOR_X, oy + t->y + t->oy + f->y - WORLD_ANCHOR_Y, 0, t->faint);
		}
		f = w->nHatch ? worldOwnFrame(w, t, fr) : &t->set->frame[fr];
		sceneAdd(v, f, t->mirror ? ox + t->x + WORLD_MIRROR_X - (f->x - WORLD_ANCHOR_X + f->w) : ox + t->x + t->ox + f->x - WORLD_ANCHOR_X, oy + t->y + t->oy + f->y - WORLD_ANCHOR_Y, t->mirror, t->faint);
	}
}

void sceneEnd(View *v, const World *w, Fog *f, Surface *s)
{
	int vw = sc.vw, vh = sc.vh, i, n = 0, qx, qy;
	int sx0 = v->x / WORLD_SQ, sy0 = v->y / WORLD_SQ, sx1 = (v->x + vw - 1) / WORLD_SQ, sy1 = (v->y + vh - 1) / WORLD_SQ;
	Rect strip[2];
	Surface kept;
	/* the kept picture seen as a surface laid out like s, so that everything is drawn at its
	 * screen position (the classic fog's and the faint pictures' every-other-pixel go by that) */
	kept.w = s->w; kept.h = s->h; kept.pitch = vw; kept.px = sc.px - ((size_t)v->screen.y0 * vw + v->screen.x0);
	if (sc.valid && (sc.x != v->x || sc.y != v->y)) {       /* the view moved: the picture with it, the strips that came in drawn */
		int dx = v->x - sc.x, dy = v->y - sc.y;
		if (dx > -vw && dx < vw && dy > -vh && dy < vh && (f->style != FOG_CLASSIC || !((dx + dy) & 1))) {
			viewShift(sc.px, vw, vh, dx, dy);
			n = viewStrips(vw, vh, dx, dy, strip);
		} else sc.valid = 0;
	}
	for (qy = sy0; qy <= sy1 && qy < sc.gh; qy++)
		for (qx = sx0; qx <= sx1 && qx < sc.gw; qx++) {
			int q = qy * sc.gw + qx, keep = sc.valid && sc.sig[2 * q] == sc.was[2 * q] && sc.sig[2 * q + 1] == sc.was[2 * q + 1];
			int x0 = qx * WORLD_SQ - v->x, y0 = qy * WORLD_SQ - v->y;   /* the square in the view */
			for (i = 0; i < n && keep; i++)
				if (x0 < strip[i].x1 && x0 + WORLD_SQ > strip[i].x0 && y0 < strip[i].y1 && y0 + WORLD_SQ > strip[i].y0) keep = 0;
			if (keep) sc.flag[q] |= VIEW_SQ_KEEP;
			sc.was[2 * q] = sc.sig[2 * q]; sc.was[2 * q + 1] = sc.sig[2 * q + 1];
		}
	v->dark = sc.flag; v->darkW = sc.gw; v->darkH = sc.gh;  /* the dark ground and the shade stay as fogPrepare set them */
	viewDrawGround(v, w, &kept);
	for (i = 0; i < sc.npic; i++) viewBlit(v, &kept, sc.pic[i].f, sc.pic[i].x, sc.pic[i].y, sc.pic[i].mirror, sc.pic[i].faint);
	fogDraw(f, v, &kept);
	v->dark = v->darkGround = v->shade = NULL;
	sc.valid = !sc.lost; sc.x = v->x; sc.y = v->y; sc.sx = v->screen.x0; sc.sy = v->screen.y0; sc.made = w->made; sc.cell = w->cell; sc.style = f->style;
	for (i = 0; i < vh; i++) memcpy(s->px + (size_t)(v->screen.y0 + i) * s->pitch + v->screen.x0, sc.px + (size_t)i * vw, (size_t)vw);
}
