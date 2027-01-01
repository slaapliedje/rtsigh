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

/* The ground: every terrain cell's base picture and the edge over it, inside `in` (a part of the
 * view's place on the surface). */
static void drawGround(const View *v, const World *w, Surface *s, Rect in)
{
	int ox = v->screen.x0 - v->x, oy = v->screen.y0 - v->y;   /* map -> screen */
	int cx0, cy0, cx1, cy1, cx, cy;
	if (in.x0 >= in.x1 || in.y0 >= in.y1) return;
	cx0 = (in.x0 - ox) / WORLD_TILE; cy0 = (in.y0 - oy) / WORLD_TILE; cx1 = (in.x1 - 1 - ox) / WORLD_TILE; cy1 = (in.y1 - 1 - oy) / WORLD_TILE;
	for (cy = cy0; cy <= cy1 && cy < w->ch; cy++)
		for (cx = cx0; cx <= cx1 && cx < w->cw; cx++) {
			const WorldCell *c = &w->cell[cy * w->cw + cx];
			int sx = ox + cx * WORLD_TILE, sy = oy + cy * WORLD_TILE;
			if (c->base) gfxBlit(s, in, c->base, sx + c->base->x, sy + c->base->y, 1);
			else gfxFillClip(s, in, (Rect){ sx, sy, sx + WORLD_TILE, sy + WORLD_TILE }, 0);
			if (c->edge) {
				/* transition frames are cropped inside the cell: clip them to it */
				Rect cr = { sx, sy, sx + WORLD_TILE, sy + WORLD_TILE };
				if (cr.x0 < in.x0) cr.x0 = in.x0;
				if (cr.y0 < in.y0) cr.y0 = in.y0;
				if (cr.x1 > in.x1) cr.x1 = in.x1;
				if (cr.y1 > in.y1) cr.y1 = in.y1;
				gfxBlit(s, cr, c->edge, sx + c->edge->x, sy + c->edge->y, 0);
			}
		}
}

/* The ground does not change while the view stands still, and putting it together from its
 * cells is most of a picture's work on a slow machine: it is kept, and copied row by row. When
 * the view moves by less than its size the kept ground moves with it, and only the strips that
 * came into view are put together. */
static struct { Kept k; int w, h, x, y; unsigned made, change; const void *cell; int moved, dx, dy; } ground;

int viewGroundMoved(int *dx, int *dy)
{
	*dx = ground.dx; *dy = ground.dy;
	return ground.moved;
}

/* A kept picture of w x h pixels moved by (dx, dy), as the view over it moved: what was at
 * (x + dx, y + dy) is now at (x, y). The strips that came into view hold nonsense. */
void viewShift(Kept *k, int w, int h, int dx, int dy)
{
	long by = (long)dy * w + dx, n = (long)w * h;
	long at = (long)(k->px - k->mem) + by;
	if ((size_t)n != k->n || !by) return;
	if (at < 0 || at > n) {                            /* no room left on that side: back to the middle */
		uint8_t *to = k->mem + n / 2;
		if (by > 0) memmove(to, k->px + by, (size_t)(n - by));
		else memmove(to - by, k->px, (size_t)(n + by));
		at = n / 2;
	}
	k->px = k->mem + at;
}

int keptSize(Kept *k, int w, int h)
{
	size_t n = (size_t)w * (size_t)h;
	uint8_t *mem = realloc(k->mem, n * 2);
	if (!mem) return 0;
	k->mem = mem; k->n = n; k->px = mem + n / 2;
	return 1;
}

/* The (at most two) strips that came into a w x h view that moved by (dx, dy). */
int viewStrips(int w, int h, int dx, int dy, Rect out[2])
{
	int n = 0;
	if (dx > 0) out[n++] = (Rect){ w - dx, 0, w, h };
	if (dx < 0) out[n++] = (Rect){ 0, 0, -dx, h };
	if (dy > 0) out[n++] = (Rect){ 0, h - dy, w, h };
	if (dy < 0) out[n++] = (Rect){ 0, 0, w, -dy };
	return n;
}

const uint8_t *viewGround(const View *v, const World *w, unsigned *change)
{
	int vw = v->screen.x1 - v->screen.x0, vh = v->screen.y1 - v->screen.y0;
	if (vw <= 0 || vh <= 0) return NULL;
	if (!ground.k.px || ground.w != vw || ground.h != vh) {
		ground.cell = NULL;
		if (!keptSize(&ground.k, vw, vh)) return NULL;
		ground.w = vw; ground.h = vh;
	}
	if (ground.cell != w->cell || ground.made != w->made || ground.x != v->x || ground.y != v->y) {
		Surface g = { vw, vh, vw, ground.k.px };
		View at = { v->x, v->y, { 0, 0, vw, vh }, NULL, 0, 0, NULL, NULL, 0 };
		int dx = v->x - ground.x, dy = v->y - ground.y;
		if (ground.cell == w->cell && ground.made == w->made && dx > -vw && dx < vw && dy > -vh && dy < vh) {
			Rect strip[2];
			int i, n = viewStrips(vw, vh, dx, dy, strip);
			viewShift(&ground.k, vw, vh, dx, dy);
			g.px = ground.k.px;
			for (i = 0; i < n; i++) drawGround(&at, w, &g, strip[i]);
			ground.moved = 1; ground.dx = dx; ground.dy = dy;
		} else {
			drawGround(&at, w, &g, at.screen);
			ground.moved = 0;
		}
		ground.cell = w->cell; ground.made = w->made; ground.x = v->x; ground.y = v->y; ground.change++;
	}
	if (change) *change = ground.change;
	return ground.k.px;
}

/* Which square a column or a row of the view lies on, without a division for every sprite row:
 * tables for the view as it stands, made again when it moves. A division is 20 cycles on the
 * 68080 and there were a few for every row of every picture. */
#define SQ_MAX 2048
static struct { int x, y, vw, vh, darkW, ok; int16_t col[SQ_MAX]; uint8_t left[SQ_MAX]; int32_t row[SQ_MAX]; } sq;

static void squares(const View *v)
{
	int vw = v->screen.x1 - v->screen.x0, vh = v->screen.y1 - v->screen.y0, i, q, r;
	if (sq.ok && sq.x == v->x && sq.y == v->y && sq.vw == vw && sq.vh == vh && sq.darkW == v->darkW) return;
	for (i = 0, q = v->x / WORLD_SQ, r = v->x % WORLD_SQ; i < vw && i < SQ_MAX; i++) {
		sq.col[i] = (int16_t)q; sq.left[i] = (uint8_t)(WORLD_SQ - r);
		if (++r == WORLD_SQ) { r = 0; q++; }
	}
	for (i = 0, q = v->y / WORLD_SQ, r = v->y % WORLD_SQ; i < vh && i < SQ_MAX; i++) {
		sq.row[i] = q * v->darkW;
		if (++r == WORLD_SQ) { r = 0; q++; }
	}
	sq.x = v->x; sq.y = v->y; sq.vw = vw; sq.vh = vh; sq.darkW = v->darkW; sq.ok = 1;
}
#define COL_SQ(C)   ((C) < SQ_MAX ? sq.col[C] : (v->x + (C)) / WORLD_SQ)              /* C, R: from the view's left and top */
#define COL_LEFT(C) ((C) < SQ_MAX ? sq.left[C] : WORLD_SQ - (v->x + (C)) % WORLD_SQ)
#define ROW_OFF(R)  ((R) < SQ_MAX ? sq.row[R] : (v->y + (R)) / WORLD_SQ * v->darkW)

void viewBlit(const View *v, Surface *s, const D3grFrame *f, int x, int y, int mirror, int faint)
{
	int cx0 = v->screen.x0 < 0 ? 0 : v->screen.x0, cy0 = v->screen.y0 < 0 ? 0 : v->screen.y0;
	int cx1 = v->screen.x1 > s->w ? s->w : v->screen.x1, cy1 = v->screen.y1 > s->h ? s->h : v->screen.y1;
	int j, any = 0;
	const uint32_t *runs;
	if (!f || !f->pixels) return;
	if (v->dark) {                                      /* does it lie on a square out of sight? */
		int x0 = x < cx0 ? cx0 : x, y0 = y < cy0 ? cy0 : y, x1 = x + f->w > cx1 ? cx1 : x + f->w, y1 = y + f->h > cy1 ? cy1 : y + f->h, qx, o, o1;
		if (x0 >= x1 || y0 >= y1) return;
		squares(v);
		x0 = COL_SQ(x0 - v->screen.x0); x1 = COL_SQ(x1 - 1 - v->screen.x0); o = ROW_OFF(y0 - v->screen.y0); o1 = ROW_OFF(y1 - 1 - v->screen.y0);
		if (x1 >= v->darkW || o1 >= v->darkW * v->darkH) return;   /* beside the map: never */
		for (j = 1; o <= o1; o += v->darkW)
			for (qx = x0; qx <= x1; qx++) { any |= v->dark[o + qx]; j &= v->dark[o + qx] >> 1; }
		if (j) return;                                  /* only on squares to be kept */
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
		dk = v->dark + ROW_OFF(yy - v->screen.y0);
		whole[0] = 0; whole[1] = f->w;
		if (runs) { p = (const uint16_t *)(runs + f->h) + runs[j]; n = *p++; }
		for (; n; n--, p += 2) {
			int a = p[0], b = p[1], xa, xb, si, step = mirror ? -1 : 1, q, left;
			if (mirror) { xa = x + f->w - b; xb = x + f->w - a; si = b - 1; }   /* column i goes to x + w - 1 - i */
			else { xa = x + a; xb = x + b; si = a; }
			if (xa < cx0) { si += step * (cx0 - xa); xa = cx0; }
			if (xb > cx1) xb = cx1;
			if (xa >= xb) continue;
			q = COL_SQ(xa - v->screen.x0); left = COL_LEFT(xa - v->screen.x0);
			while (xa < xb) {
				int e = xa + left > xb ? xb : xa + left, d = dk[q];
				if (d & VIEW_SQ_KEEP) { si += step * (e - xa); xa = e; }
				else if (runs && !faint) {                  /* every pixel of the run has colour */
					d &= VIEW_SQ_DARK;
					if (!d) for (; xa < e; xa++, si += step) dst[xa] = src[si];
					else if (v->shade) { const uint8_t *sh = v->shade; for (; xa < e; xa++, si += step) dst[xa] = sh[src[si]]; }
					else for (; xa < e; xa++, si += step) dst[xa] = ((xa + yy) & 1) ? v->black : src[si];
				} else
					for (; xa < e; xa++, si += step) {
						uint8_t c = src[si];
						if (!c || (faint && !((xa + yy) & 1))) continue;
						if (d & VIEW_SQ_DARK) c = v->shade ? v->shade[c] : ((xa + yy) & 1) ? v->black : c;
						dst[xa] = c;
					}
				q++; left = WORLD_SQ;
			}
		}
	}
}

void viewDrawGround(const View *v, const World *w, Surface *s)
{
	int vw = v->screen.x1 - v->screen.x0, vh = v->screen.y1 - v->screen.y0, i;
	int ox = v->screen.x0 - v->x, oy = v->screen.y0 - v->y;   /* map -> screen */
	const uint8_t *g = v->screen.x0 >= 0 && v->screen.y0 >= 0 && v->screen.x1 <= s->w && v->screen.y1 <= s->h ? viewGround(v, w, NULL) : NULL;
	if (!g) { drawGround(v, w, s, (Rect){ v->screen.x0 < 0 ? 0 : v->screen.x0, v->screen.y0 < 0 ? 0 : v->screen.y0, v->screen.x1 > s->w ? s->w : v->screen.x1, v->screen.y1 > s->h ? s->h : v->screen.y1 }); return; }
	if (!v->dark) {
		for (i = 0; i < vh; i++) memcpy(s->px + (size_t)(v->screen.y0 + i) * s->pitch + v->screen.x0, g + (size_t)i * vw, (size_t)vw);
		return;
	}
	{	/* a run of squares of one kind at a time: kept (nothing), out of sight (the ground as it looks there), or in sight */
		int sx0 = v->x / WORLD_SQ, sy0 = v->y / WORLD_SQ, sx1 = (v->x + vw - 1) / WORLD_SQ, sy1 = (v->y + vh - 1) / WORLD_SQ, qx, qy;
		for (qy = sy0; qy <= sy1; qy++) {
			int py0 = oy + qy * WORLD_SQ, y0 = py0 < v->screen.y0 ? v->screen.y0 : py0, y1 = py0 + WORLD_SQ > v->screen.y1 ? v->screen.y1 : py0 + WORLD_SQ, run0 = 0, run1 = 0, kind = 0, y;
			for (qx = sx0; qx <= sx1 + 1; qx++) {
				int k = 0;                                  /* 0 nothing, 1 in sight, 2 out of sight */
				if (qx <= sx1) {
					int fl = qx < v->darkW && qy < v->darkH ? v->dark[qy * v->darkW + qx] : 0;
					k = (fl & VIEW_SQ_KEEP) ? 0 : (fl & VIEW_SQ_DARK) && v->darkGround ? 2 : 1;
				}
				if (k != kind) {
					const uint8_t *from = kind == 2 ? v->darkGround : g;
					if (kind && run1 > run0)
						for (y = y0; y < y1; y++)
							memcpy(s->px + (size_t)y * s->pitch + run0, from + (size_t)(y - v->screen.y0) * vw + (run0 - v->screen.x0), (size_t)(run1 - run0));
					kind = k; run0 = run1 = 0;
				}
				if (k) {
					int px0 = ox + qx * WORLD_SQ, a = px0 < v->screen.x0 ? v->screen.x0 : px0, b = px0 + WORLD_SQ > v->screen.x1 ? v->screen.x1 : px0 + WORLD_SQ;
					if (run1 == run0) run0 = a;
					run1 = b;
				}
			}
		}
	}
}

/* Stealth corners (seen in WW.EXE on one's own units, under the unit's picture): a triangle of 6
 * a side at each corner of a box of 30 round the middle of the square, 4 higher. */
static uint8_t cornerPix[4][4][36];
static D3grFrame cornerFr[4][4];

void viewCornerColours(const uint8_t col[4][4])
{
	int l, k, i, j;
	for (l = 0; l < 4; l++)
		for (k = 0; k < 4; k++) {
			int fx = k & 1, fy = k >> 1;
			for (j = 0; j < 6; j++)
				for (i = 0; i < 6; i++) {
					int c = i + j > 5 ? -1 : i + j == 5 ? 3 : i + j == 4 ? 2 : (i == 0 || j == 0) ? 0 : 1;
					cornerPix[l][k][(fy ? 5 - j : j) * 6 + (fx ? 5 - i : i)] = c < 0 ? 0 : col[l][c];
				}
			cornerFr[l][k].w = 6; cornerFr[l][k].h = 6; cornerFr[l][k].pixels = cornerPix[l][k];
		}
}

const D3grFrame *viewCorner(int level, int k, int *dx, int *dy)
{
	if (level < 1 || level > 4 || !cornerFr[level - 1][k].pixels) return NULL;
	*dx = WORLD_SQ / 2 + (k & 1 ? 9 : -15); *dy = WORLD_SQ / 2 - 4 + (k >> 1 ? 9 : -15);
	return &cornerFr[level - 1][k];
}

void viewDraw(const View *v, const World *w, Surface *s)
{
	int vw = v->screen.x1 - v->screen.x0, vh = v->screen.y1 - v->screen.y0, i;
	int ox = v->screen.x0 - v->x, oy = v->screen.y0 - v->y;   /* map -> screen */
	viewDrawGround(v, w, s);
	for (i = 0; i < w->nThing; i++) {              /* sorted back to front */
		const Thing *t = &w->thing[w->order[i]];
		const D3grFrame *f; int fr;
		if (t->hidden || t->unseen || t->kind == THING_GONE) continue;
		if (t->y < v->y - MARGIN || t->y > v->y + vh + MARGIN || t->x < v->x - MARGIN || t->x > v->x + vw + MARGIN) continue;
		if (t->corner) {
			int k, dx, dy;
			for (k = 0; k < 4; k++) if ((f = viewCorner(t->corner, k, &dx, &dy)) != NULL) viewBlit(v, s, f, ox + t->x + t->ox + dx, oy + t->y + t->oy + dy, 0, 0);
		}
		fr = t->frame; if (t->roofed && !(fr & 1) && t->set->count > fr + 1) fr++;
		if (w->game == 1 && t->kind == THING_BUILDING && t->type < 24 && (fr & 1) && t->set->count > fr) {
			/* War Wind: the roofed picture (1, damaged 3) is the roof alone; it goes over the open one (0, 2) */
			f = &t->set->frame[fr - 1];
			viewBlit(v, s, f, ox + t->x + t->ox + f->x - WORLD_ANCHOR_X, oy + t->y + t->oy + f->y - WORLD_ANCHOR_Y, 0, t->faint);
		}
		f = w->nHatch ? worldOwnFrame(w, t, fr) : &t->set->frame[fr];
		viewBlit(v, s, f, t->mirror ? ox + t->x + WORLD_MIRROR_X - (f->x - WORLD_ANCHOR_X + f->w) : ox + t->x + t->ox + f->x - WORLD_ANCHOR_X, oy + t->y + t->oy + f->y - WORLD_ANCHOR_Y, t->mirror, t->faint);
	}
}

Rect viewThingRect(const View *v, const World *w, int i)
{
	const Thing *t = &w->thing[i];
	const D3grFrame *f = &t->set->frame[t->frame];
	int x = v->screen.x0 - v->x + t->x + t->ox + f->x - WORLD_ANCHOR_X, y = v->screen.y0 - v->y + t->y + t->oy + f->y - WORLD_ANCHOR_Y;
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
		if (t->kind != kind || t->hidden || t->unseen) continue;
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
