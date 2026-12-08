#include "fog.h"
#include <stdlib.h>
#include <string.h>

static uint8_t nearest(const uint8_t *pal, int r, int g, int b)
{
	int i, best = 0; long bd = -1;
	for (i = 1; i < 256; i++) {                        /* colour 0 is transparent in sprites: skip */
		long dr = pal[3 * i] - r, dg = pal[3 * i + 1] - g, db = pal[3 * i + 2] - b, d = dr * dr + dg * dg + db * db;
		if (bd < 0 || d < bd) { bd = d; best = i; }
	}
	return (uint8_t)best;
}

int fogInit(Fog *f, const World *w, int player, int style)
{
	int k, c;
	memset(f, 0, sizeof *f);
	f->player = player; f->style = style; f->gw = w->gw; f->gh = w->gh;
	f->visible = calloc((size_t)f->gw * f->gh, 1);
	f->explored = calloc((size_t)f->gw * f->gh, 1);
	f->light = calloc((size_t)(f->gw + 1) * (f->gh + 1), 1);
	if (!f->visible || !f->explored || !f->light) return -1;
	for (k = 0; k < FOG_SHADES; k++)                   /* 100 % down to FOG_DARK % brightness */
		for (c = 0; c < 256; c++) {
			int pct = 100 - k * (100 - FOG_DARK) / (FOG_SHADES - 1);
			const uint8_t *p = w->palette + 3 * c;
			f->shade[k][c] = k ? nearest(w->palette, p[0] * pct / 100, p[1] * pct / 100, p[2] * pct / 100) : (uint8_t)c;
		}
	f->black = nearest(w->palette, 0, 0, 0);
	return 0;
}

void fogFree(Fog *f) { free(f->visible); free(f->explored); free(f->light); memset(f, 0, sizeof *f); }

int fogSees(const Fog *f, int sx, int sy)
{
	if (f->style == FOG_OFF) return 1;
	return sx >= 0 && sy >= 0 && sx < f->gw && sy < f->gh && f->visible[sy * f->gw + sx];
}

void fogUpdate(Fog *f, const Sim *s)
{
	int i, x, y;
	memset(f->visible, 0, (size_t)f->gw * f->gh);
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		/* Sight: a circle of about the unit's sight value in squares (measured roughly on the
		 * original's screen: Initiate 4, Cavalier 5). Provisional. */
		int r = simSight(s, u), cx = (u->x >> 8) + WORLD_SQ / 2, cy = (u->y >> 8) + WORLD_SQ / 2;
		int rp = r * WORLD_SQ + WORLD_SQ / 2, x0, x1, y0, y1;
		if (u->owner != f->player || (u->state != UNIT_ALIVE && u->state != UNIT_FLYING)) continue;   /* the fallen see nothing */
		if (r < 1) r = 1;
		x0 = (cx - rp) / WORLD_SQ; x1 = (cx + rp) / WORLD_SQ; y0 = (cy - rp) / WORLD_SQ; y1 = (cy + rp) / WORLD_SQ;
		for (y = y0 < 0 ? 0 : y0; y <= y1 && y < f->gh; y++)
			for (x = x0 < 0 ? 0 : x0; x <= x1 && x < f->gw; x++) {
				long dx = x * WORLD_SQ + WORLD_SQ / 2 - cx, dy = y * WORLD_SQ + WORLD_SQ / 2 - cy;
				if (dx * dx + dy * dy <= (long)rp * rp) { f->visible[y * f->gw + x] = 1; f->explored[y * f->gw + x] = 1; }
			}
	}
	for (i = 0; i < SIM_MAXEYES; i++) {                  /* Clairvoyance and Seer */
		const Eye *e = &s->eye[i];
		if (e->owner != f->player) continue;
		for (y = e->y0; y <= e->y1 && y < f->gh; y++)
			for (x = e->x0; x <= e->x1 && x < f->gw; x++) { f->visible[y * f->gw + x] = 1; f->explored[y * f->gw + x] = 1; }
	}
	/* corner light: how many of the 4 x 4 squares round a corner are in sight, 0..16, so the
	 * edge fades over about two squares */
	{	/* as two sums of four, along the rows and then down the columns, in place of sixteen looks a corner */
		int cw = f->gw + 1;
		uint8_t *rows = malloc((size_t)cw * (size_t)(f->gh > 0 ? f->gh : 1));
		if (!rows) return;
		for (y = 0; y < f->gh; y++) {
			const uint8_t *vis = f->visible + y * f->gw;
			for (x = 0; x <= f->gw; x++) {
				int n = 0, k;
				for (k = x - 2; k < x + 2; k++) if (k >= 0 && k < f->gw) n += vis[k];
				rows[y * cw + x] = (uint8_t)n;
			}
		}
		for (y = 0; y <= f->gh; y++)
			for (x = 0; x <= f->gw; x++) {
				int n = 0, k;
				for (k = y - 2; k < y + 2; k++) if (k >= 0 && k < f->gh) n += rows[k * cw + x];
				f->light[y * cw + x] = (uint8_t)n;
			}
		free(rows);
	}
}

void fogDraw(const Fog *f, const View *v, Surface *s)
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
	for (qy = sy0; qy <= sy1 && qy < f->gh; qy++)
		for (qx = sx0; qx <= sx1 && qx < f->gw; qx++) {
			const uint8_t *L = f->light + qy * (f->gw + 1) + qx;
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
				} else if (!step && kOf[lightOf[val]][0] == FOG_SHADES - 1) {   /* a row all in the dark: one table */
					const uint8_t *sh = f->shade[FOG_SHADES - 1];
					for (i = ix0; i < ix1; i++) row[i] = sh[row[i]];
				} else
					for (i = ix0; i < ix1; i++, val += step) {    /* shade 0..FOG_SHADES-1 from darkness, dithered between steps */
						int k = kOf[lightOf[val]][bay[(px0 + i) & 3]];
						if (k) row[i] = f->shade[k][row[i]];
					}
			}
		}
}
