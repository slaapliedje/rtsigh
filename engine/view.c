#include <stdlib.h>
#include <string.h>
#include "view.h"

#define MARGIN 256                     /* how far a sprite may reach out of its square, pixels */

void viewScroll(View *v, const World *w, int dx, int dy)
{
	int vw = v->screen.x1 - v->screen.x0, vh = v->screen.y1 - v->screen.y0;
	v->x += dx; v->y += dy;
	if (v->x > w->pw - vw) v->x = w->pw - vw;
	if (v->y > w->ph - vh) v->y = w->ph - vh;
	if (v->x < 0) v->x = 0;
	if (v->y < 0) v->y = 0;
}

/* The ground: every terrain cell's base picture and the edge over it. */
static void drawGround(const View *v, const World *w, Surface *s)
{
	int vw = v->screen.x1 - v->screen.x0, vh = v->screen.y1 - v->screen.y0;
	int cx0 = v->x / WORLD_TILE, cy0 = v->y / WORLD_TILE;
	int cx1 = (v->x + vw - 1) / WORLD_TILE, cy1 = (v->y + vh - 1) / WORLD_TILE, cx, cy;
	int ox = v->screen.x0 - v->x, oy = v->screen.y0 - v->y;   /* map -> screen */
	for (cy = cy0; cy <= cy1 && cy < w->ch; cy++)
		for (cx = cx0; cx <= cx1 && cx < w->cw; cx++) {
			const WorldCell *c = &w->cell[cy * w->cw + cx];
			int sx = ox + cx * WORLD_TILE, sy = oy + cy * WORLD_TILE;
			if (c->base) gfxBlit(s, v->screen, c->base, sx + c->base->x, sy + c->base->y, 1);
			else gfxFillClip(s, v->screen, (Rect){ sx, sy, sx + WORLD_TILE, sy + WORLD_TILE }, 0);
			if (c->edge) {
				/* transition frames are cropped inside the cell: clip them to it */
				Rect cr = { sx, sy, sx + WORLD_TILE, sy + WORLD_TILE };
				if (cr.x0 < v->screen.x0) cr.x0 = v->screen.x0;
				if (cr.y0 < v->screen.y0) cr.y0 = v->screen.y0;
				if (cr.x1 > v->screen.x1) cr.x1 = v->screen.x1;
				if (cr.y1 > v->screen.y1) cr.y1 = v->screen.y1;
				gfxBlit(s, cr, c->edge, sx + c->edge->x, sy + c->edge->y, 0);
			}
		}
}

/* The ground does not change while the view stands still, and putting it together from its
 * cells is most of a picture's work on a slow machine: it is kept, and copied row by row. */
static struct { uint8_t *px; int w, h, x, y; unsigned made, change; const void *cell; } ground;

const uint8_t *viewGround(const View *v, const World *w, unsigned *change)
{
	int vw = v->screen.x1 - v->screen.x0, vh = v->screen.y1 - v->screen.y0;
	if (vw <= 0 || vh <= 0) return NULL;
	if (!ground.px || ground.w != vw || ground.h != vh) {
		uint8_t *px = realloc(ground.px, (size_t)vw * (size_t)vh);
		if (!px) return NULL;
		ground.px = px; ground.w = vw; ground.h = vh; ground.cell = NULL;
	}
	if (ground.cell != w->cell || ground.made != w->made || ground.x != v->x || ground.y != v->y) {
		Surface g = { vw, vh, vw, ground.px };
		View at = { v->x, v->y, { 0, 0, vw, vh }, NULL, 0, 0, NULL, NULL, 0 };
		drawGround(&at, w, &g);
		ground.cell = w->cell; ground.made = w->made; ground.x = v->x; ground.y = v->y; ground.change++;
	}
	if (change) *change = ground.change;
	return ground.px;
}

void viewBlit(const View *v, Surface *s, const D3grFrame *f, int x, int y, int mirror, int faint)
{
	int cx0 = v->screen.x0 < 0 ? 0 : v->screen.x0, cy0 = v->screen.y0 < 0 ? 0 : v->screen.y0;
	int cx1 = v->screen.x1 > s->w ? s->w : v->screen.x1, cy1 = v->screen.y1 > s->h ? s->h : v->screen.y1;
	int ox = v->screen.x0 - v->x, oy = v->screen.y0 - v->y, j, any = 0;
	const uint32_t *runs;
	if (!f || !f->pixels) return;
	if (v->dark) {                                      /* does it lie on a square out of sight? */
		int x0 = x < cx0 ? cx0 : x, y0 = y < cy0 ? cy0 : y, x1 = x + f->w > cx1 ? cx1 : x + f->w, y1 = y + f->h > cy1 ? cy1 : y + f->h, qx, qy;
		if (x0 >= x1 || y0 >= y1) return;
		x0 = (x0 - ox) / WORLD_SQ; x1 = (x1 - 1 - ox) / WORLD_SQ; y0 = (y0 - oy) / WORLD_SQ; y1 = (y1 - 1 - oy) / WORLD_SQ;
		if (x0 < 0 || y0 < 0 || x1 >= v->darkW || y1 >= v->darkH) return;   /* beside the map: never */
		for (qy = y0; qy <= y1 && !any; qy++)
			for (qx = x0; qx <= x1; qx++) if (v->dark[qy * v->darkW + qx]) { any = 1; break; }
	}
	if (!any) {
		if (faint) gfxBlitFaint(s, v->screen, f, x, y, mirror);
		else if (mirror) gfxBlitMirror(s, v->screen, f, x, y);
		else gfxBlit(s, v->screen, f, x, y, 0);
		return;
	}
	runs = gfxRuns(f);
	for (j = 0; j < f->h; j++) {                        /* run by run, each cut at the squares' edges */
		const uint8_t *src = f->pixels + j * f->w, *dk;
		uint16_t whole[2];
		const uint16_t *p = whole;
		int yy = y + j, n = 1;
		uint8_t *dst;
		if (yy < cy0 || yy >= cy1) continue;
		dst = s->px + (size_t)yy * s->pitch;
		dk = v->dark + ((yy - oy) / WORLD_SQ) * v->darkW;
		whole[0] = 0; whole[1] = f->w;
		if (runs) { p = (const uint16_t *)(runs + f->h) + runs[j]; n = *p++; }
		for (; n; n--, p += 2) {
			int a = p[0], b = p[1], xa, xb, si, step = mirror ? -1 : 1, q, left;
			if (mirror) { xa = x + f->w - b; xb = x + f->w - a; si = b - 1; }   /* column i goes to x + w - 1 - i */
			else { xa = x + a; xb = x + b; si = a; }
			if (xa < cx0) { si += step * (cx0 - xa); xa = cx0; }
			if (xb > cx1) xb = cx1;
			if (xa >= xb) continue;
			q = (xa - ox) / WORLD_SQ; left = WORLD_SQ - (xa - ox) % WORLD_SQ;
			while (xa < xb) {
				int e = xa + left > xb ? xb : xa + left, d = dk[q];
				for (; xa < e; xa++, si += step) {
					uint8_t c = src[si];
					if (!c || (faint && !((xa + yy) & 1))) continue;
					if (d) c = v->shade ? v->shade[c] : ((xa + yy) & 1) ? v->black : c;
					dst[xa] = c;
				}
				q++; left = WORLD_SQ;
			}
		}
	}
}

void viewDraw(const View *v, const World *w, Surface *s)
{
	int vw = v->screen.x1 - v->screen.x0, vh = v->screen.y1 - v->screen.y0, i;
	int ox = v->screen.x0 - v->x, oy = v->screen.y0 - v->y;   /* map -> screen */
	const uint8_t *g = v->screen.x0 >= 0 && v->screen.y0 >= 0 && v->screen.x1 <= s->w && v->screen.y1 <= s->h ? viewGround(v, w, NULL) : NULL;
	if (g) for (i = 0; i < vh; i++) memcpy(s->px + (size_t)(v->screen.y0 + i) * s->pitch + v->screen.x0, g + (size_t)i * vw, (size_t)vw);
	else drawGround(v, w, s);
	if (g && v->dark && v->darkGround) {                /* the squares out of sight: from the ground as it looks there, a run of them at a time */
		int sx0 = v->x / WORLD_SQ, sy0 = v->y / WORLD_SQ, sx1 = (v->x + vw - 1) / WORLD_SQ, sy1 = (v->y + vh - 1) / WORLD_SQ, qx, qy;
		for (qy = sy0; qy <= sy1 && qy < v->darkH; qy++) {
			int py0 = oy + qy * WORLD_SQ, y0 = py0 < v->screen.y0 ? v->screen.y0 : py0, y1 = py0 + WORLD_SQ > v->screen.y1 ? v->screen.y1 : py0 + WORLD_SQ, run0 = 0, run1 = 0, y;
			for (qx = sx0; qx <= sx1 + 1; qx++) {
				if (qx <= sx1 && qx < v->darkW && v->dark[qy * v->darkW + qx]) {
					int px0 = ox + qx * WORLD_SQ, a = px0 < v->screen.x0 ? v->screen.x0 : px0, b = px0 + WORLD_SQ > v->screen.x1 ? v->screen.x1 : px0 + WORLD_SQ;
					if (run1 == run0) run0 = a;
					run1 = b;
					continue;
				}
				if (run1 > run0)
					for (y = y0; y < y1; y++)
						memcpy(s->px + (size_t)y * s->pitch + run0, v->darkGround + (size_t)(y - v->screen.y0) * vw + (run0 - v->screen.x0), (size_t)(run1 - run0));
				run0 = run1 = 0;
			}
		}
	}
	for (i = 0; i < w->nThing; i++) {              /* sorted back to front */
		const Thing *t = &w->thing[w->order[i]];
		const D3grFrame *f;
		if (t->hidden || t->unseen || t->kind == THING_GONE) continue;
		if (t->y < v->y - MARGIN || t->y > v->y + vh + MARGIN || t->x < v->x - MARGIN || t->x > v->x + vw + MARGIN) continue;
		f = &t->set->frame[t->frame];
		viewBlit(v, s, f, t->mirror ? ox + t->x + WORLD_MIRROR_X - (f->x - WORLD_ANCHOR_X + f->w) : ox + t->x + f->x - WORLD_ANCHOR_X, oy + t->y + f->y - WORLD_ANCHOR_Y, t->mirror, t->faint);
	}
}

Rect viewThingRect(const View *v, const World *w, int i)
{
	const Thing *t = &w->thing[i];
	const D3grFrame *f = &t->set->frame[t->frame];
	int x = v->screen.x0 - v->x + t->x + f->x - WORLD_ANCHOR_X, y = v->screen.y0 - v->y + t->y + f->y - WORLD_ANCHOR_Y;
	if (t->mirror) x = v->screen.x0 - v->x + t->x + WORLD_MIRROR_X - (f->x - WORLD_ANCHOR_X + f->w);
	return (Rect){ x, y, x + f->w, y + f->h };
}

int viewThingHit(const View *v, const World *w, int k, int x, int y)
{
	const Thing *t = &w->thing[k];
	const D3grFrame *f = &t->set->frame[t->frame];
	Rect r = viewThingRect(v, w, k);
	if (t->hidden || x < r.x0 || y < r.y0 || x >= r.x1 || y >= r.y1) return 0;
	return f->pixels && f->pixels[(y - r.y0) * f->w + (t->mirror ? f->w - 1 - (x - r.x0) : x - r.x0)] != 0;
}

int viewThingAt(const View *v, const World *w, int x, int y, int kind)
{
	int i, near = -1, nd = 1 << 30;
	for (i = w->nThing - 1; i >= 0; i--) {             /* front to back */
		int k = w->order[i];
		const Thing *t = &w->thing[k];
		const D3grFrame *f;
		Rect r;
		if (t->kind != kind || t->hidden) continue;
		r = viewThingRect(v, w, k);
		if (x < r.x0 || y < r.y0 || x >= r.x1 || y >= r.y1) continue;
		f = &t->set->frame[t->frame];
		if (f->pixels && f->pixels[(y - r.y0) * f->w + (t->mirror ? f->w - 1 - (x - r.x0) : x - r.x0)]) return k;
		if (kind == THING_UNIT) {                       /* a gap or a dark spot of its picture: still the unit, if no other's picture is there (ours; the bots' clicks missed thin and dark units) */
			int cx = (r.x0 + r.x1) / 2, cy = (r.y0 + r.y1) / 2, d = (x - cx) * (x - cx) + (y - cy) * (y - cy);
			if (d < nd) { nd = d; near = k; }
		}
	}
	return near;
}
