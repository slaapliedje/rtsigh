/* Drawing the fog (fog.h): apart from fog.c, so what only plays the game (tests, the V4's
 * timing program) needs no drawing code. */
#include <stdlib.h>
#include <string.h>
#include "fog.h"

/* Corner light: how many of the 4 x 4 squares round a corner are in sight, 0..16, so the edge
 * fades over about two squares. Only the corners under the view are worked out, when what is
 * in sight changed or the view moved to other squares: the whole map's were most of an update. */
static void lightFor(Fog *f, int x0, int y0, int x1, int y1)
{
	int x, y, i, j, cw = f->gw + 1;
	if (x1 > f->gw) x1 = f->gw;
	if (y1 > f->gh) y1 = f->gh;
	if (f->lightSeen == f->seen && x0 >= f->lx0 && y0 >= f->ly0 && x1 <= f->lx1 && y1 <= f->ly1) return;
	for (y = y0; y <= y1; y++) {
		int j0 = y - 2 < 0 ? 0 : y - 2, j1 = y + 2 > f->gh ? f->gh : y + 2;
		for (x = x0; x <= x1; x++) {
			int i0 = x - 2 < 0 ? 0 : x - 2, i1 = x + 2 > f->gw ? f->gw : x + 2, n = 0;
			for (j = j0; j < j1; j++) {
				const uint8_t *vis = f->visible + j * f->gw;
				for (i = i0; i < i1; i++) n += vis[i];
			}
			f->light[y * cw + x] = (uint8_t)n;
		}
	}
	f->lightSeen = f->seen; f->lx0 = x0; f->ly0 = y0; f->lx1 = x1; f->ly1 = y1;
}

/* The view's ground as it looks where nothing is in sight (light 0 at all four corners of a
 * square): the darkest shade, or every other pixel black. Made again when the ground was. */
static const uint8_t *darkGround(Fog *f, const View *v, const World *w, const Surface *s)
{
	int vw = v->screen.x1 - v->screen.x0, vh = v->screen.y1 - v->screen.y0, x, y;
	unsigned change;
	const uint8_t *g;
	if (v->screen.x0 < 0 || v->screen.y0 < 0 || v->screen.x1 > s->w || v->screen.y1 > s->h) return NULL;
	if (!(g = viewGround(v, w, &change))) return NULL;
	if (!f->dark || f->darkW != vw || f->darkH != vh) {
		uint8_t *px = realloc(f->dark, (size_t)vw * (size_t)vh);
		if (!px) return NULL;
		f->dark = px; f->darkW = vw; f->darkH = vh; f->darkStyle = -1;
	}
	if (f->darkChange != change || f->darkStyle != f->style || f->darkX != v->screen.x0 || f->darkY != v->screen.y0) {
		const uint8_t *sh = f->shade[FOG_SHADES - 1];
		Rect part[2];
		int n = 1, k, dx, dy;
		part[0] = (Rect){ 0, 0, vw, vh };
		/* the ground only moved, and this is as of the ground before: moved the same way, and the
		 * strips made (the classic fog's black pixels keep their places only over an even move) */
		if (f->darkStyle == f->style && f->darkX == v->screen.x0 && f->darkY == v->screen.y0 && change == f->darkChange + 1 &&
		    viewGroundMoved(&dx, &dy) && (f->style != FOG_CLASSIC || !((dx + dy) & 1))) {
			viewShift(f->dark, vw, vh, dx, dy);
			n = viewStrips(vw, vh, dx, dy, part);
		}
		for (k = 0; k < n; k++)
			for (y = part[k].y0; y < part[k].y1; y++) {
				const uint8_t *in = g + (size_t)y * vw;
				uint8_t *out = f->dark + (size_t)y * vw;
				if (f->style == FOG_CLASSIC) for (x = part[k].x0; x < part[k].x1; x++) out[x] = ((v->screen.x0 + x + v->screen.y0 + y) & 1) ? f->black : in[x];
				else for (x = part[k].x0; x < part[k].x1; x++) out[x] = sh[in[x]];
			}
		f->darkChange = change; f->darkStyle = f->style; f->darkX = v->screen.x0; f->darkY = v->screen.y0;
	}
	return f->dark;
}

void fogPrepare(Fog *f, View *v, const World *w, const Surface *s)
{
	int vw = v->screen.x1 - v->screen.x0, vh = v->screen.y1 - v->screen.y0;
	int sx0 = v->x / WORLD_SQ, sy0 = v->y / WORLD_SQ, sx1 = (v->x + vw - 1) / WORLD_SQ, sy1 = (v->y + vh - 1) / WORLD_SQ, qx, qy;
	const uint8_t *dark;
	v->dark = v->darkGround = v->shade = NULL;
	if (f->style == FOG_OFF || vw <= 0 || vh <= 0) return;
	lightFor(f, sx0, sy0, sx1 + 1, sy1 + 1);
	if (!f->darkSq || !(dark = darkGround(f, v, w, s))) return;
	for (qy = sy0; qy <= sy1 && qy < f->gh; qy++)
		for (qx = sx0; qx <= sx1 && qx < f->gw; qx++) {
			const uint8_t *L = f->light + qy * (f->gw + 1) + qx;
			f->darkSq[qy * f->gw + qx] = !(L[0] | L[1] | L[f->gw + 1] | L[f->gw + 2]) ? VIEW_SQ_DARK : 0;
		}
	v->dark = f->darkSq; v->darkW = f->gw; v->darkH = f->gh; v->darkGround = dark; v->black = f->black;
	v->shade = f->style == FOG_CLASSIC ? NULL : f->shade[FOG_SHADES - 1];
}

void fogDraw(Fog *f, const View *v, Surface *s)
{
	static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
	int vw = v->screen.x1 - v->screen.x0, vh = v->screen.y1 - v->screen.y0;
	int sx0 = v->x / WORLD_SQ, sy0 = v->y / WORLD_SQ, sx1 = (v->x + vw - 1) / WORLD_SQ, sy1 = (v->y + vh - 1) / WORLD_SQ, qx, qy;
	static uint8_t lightOf[16 * WORLD_SQ * WORLD_SQ + 1], kOf[17][16];   /* light x 576 -> light 0..16; light and dither -> shade (no division a pixel) */
	if (f->style == FOG_OFF) return;
	if (!lightOf[16 * WORLD_SQ * WORLD_SQ]) {
		int v, b;
		for (v = 0; v <= 16 * WORLD_SQ * WORLD_SQ; v++) lightOf[v] = (uint8_t)(v / (WORLD_SQ * WORLD_SQ));
		for (v = 0; v <= 16; v++)
			for (b = 0; b < 16; b++) {
				int k = ((16 - v) * (FOG_SHADES - 1) * 16 / 16 + b) / 16;
				kOf[v][b] = (uint8_t)(k > FOG_SHADES - 1 ? FOG_SHADES - 1 : k);
			}
	}
	lightFor(f, sx0, sy0, sx1 + 1, sy1 + 1);
	for (qy = sy0; qy <= sy1 && qy < f->gh; qy++) {
		for (qx = sx0; qx <= sx1 && qx < f->gw; qx++) {
			const uint8_t *L = f->light + qy * (f->gw + 1) + qx;
			if (v->dark && qx < v->darkW && qy < v->darkH && v->dark[qy * v->darkW + qx]) continue;   /* drawn as it is to look already, or not to be touched (view.h) */
			{
			int a = L[0], b = L[1], c = L[f->gw + 1], d = L[f->gw + 2];   /* corners: TL TR BL BR */
			int px0 = v->screen.x0 + qx * WORLD_SQ - v->x, py0 = v->screen.y0 + qy * WORLD_SQ - v->y, i, j;
			int ix0 = px0 < v->screen.x0 ? v->screen.x0 - px0 : 0, iy0 = py0 < v->screen.y0 ? v->screen.y0 - py0 : 0;
			int ix1 = px0 + WORLD_SQ > v->screen.x1 ? v->screen.x1 - px0 : WORLD_SQ;
			int iy1 = py0 + WORLD_SQ > v->screen.y1 ? v->screen.y1 - py0 : WORLD_SQ;
			if (a == 16 && b == 16 && c == 16 && d == 16) continue;       /* all in sight */
			for (j = iy0; j < iy1; j++) {
				uint8_t *row = s->px + (py0 + j) * s->pitch + px0;
				const uint8_t *bay = bayer[(py0 + j) & 3];
				int l = a * (WORLD_SQ - j) + c * j, r = b * (WORLD_SQ - j) + d * j;   /* x 24 */
				int val = l * WORLD_SQ + ix0 * (r - l), step = r - l;                 /* l (24 - i) + r i: the light x 576 */
				if (f->style == FOG_CLASSIC) {                    /* the original: every other pixel black */
					for (i = ix0; i < ix1; i++, val += step)
						if (lightOf[val] < 8 && ((px0 + i + py0 + j) & 1)) row[i] = f->black;
				} else {
					/* Shade 0..FOG_SHADES-1 from darkness, dithered between steps. The light takes few
					 * values along a row, so the four shade tables of a light value (one for each
					 * column of the dither) are looked up when it changes, and a pixel is one table
					 * read with no test: shade 0 is the colour itself. */
					const uint8_t *sh[4];
					int cur = -1;
					for (i = ix0; i < ix1; i++, val += step) {
						int lv = lightOf[val];
						if (lv != cur) {
							const uint8_t *k = kOf[cur = lv];
							sh[0] = f->shade[k[bay[0]]]; sh[1] = f->shade[k[bay[1]]]; sh[2] = f->shade[k[bay[2]]]; sh[3] = f->shade[k[bay[3]]];
						}
						row[i] = sh[(px0 + i) & 3][row[i]];
					}
				}
			}
			}
		}
	}
}
