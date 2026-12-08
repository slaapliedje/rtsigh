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

void viewDraw(const View *v, const World *w, Surface *s)
{
	int vw = v->screen.x1 - v->screen.x0, vh = v->screen.y1 - v->screen.y0;
	int cx0 = v->x / WORLD_TILE, cy0 = v->y / WORLD_TILE;
	int cx1 = (v->x + vw - 1) / WORLD_TILE, cy1 = (v->y + vh - 1) / WORLD_TILE, cx, cy, i;
	int ox = v->screen.x0 - v->x, oy = v->screen.y0 - v->y;   /* map -> screen */
	for (cy = cy0; cy <= cy1 && cy < w->ch; cy++)
		for (cx = cx0; cx <= cx1 && cx < w->cw; cx++) {
			const WorldCell *c = &w->cell[cy * w->cw + cx];
			int sx = ox + cx * WORLD_TILE, sy = oy + cy * WORLD_TILE;
			if (c->base) gfxBlit(s, v->screen, c->base, sx + c->base->x, sy + c->base->y, 1);
			else gfxFill(s, (Rect){ sx, sy, sx + WORLD_TILE, sy + WORLD_TILE }, 0);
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
	for (i = 0; i < w->nThing; i++) {              /* sorted back to front */
		const Thing *t = &w->thing[w->order[i]];
		const D3grFrame *f;
		if (t->hidden || t->unseen || t->kind == THING_GONE) continue;
		if (t->y < v->y - MARGIN || t->y > v->y + vh + MARGIN || t->x < v->x - MARGIN || t->x > v->x + vw + MARGIN) continue;
		f = &t->set->frame[t->frame];
		if (t->faint) gfxBlitFaint(s, v->screen, f, t->mirror ? ox + t->x + WORLD_MIRROR_X - (f->x - WORLD_ANCHOR_X + f->w) : ox + t->x + f->x - WORLD_ANCHOR_X, oy + t->y + f->y - WORLD_ANCHOR_Y, t->mirror);
		else if (t->mirror) gfxBlitMirror(s, v->screen, f, ox + t->x + WORLD_MIRROR_X - (f->x - WORLD_ANCHOR_X + f->w), oy + t->y + f->y - WORLD_ANCHOR_Y);
		else gfxBlit(s, v->screen, f, ox + t->x + f->x - WORLD_ANCHOR_X, oy + t->y + f->y - WORLD_ANCHOR_Y, 0);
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
