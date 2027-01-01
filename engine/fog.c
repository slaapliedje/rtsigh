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
	f->darkSq = calloc((size_t)f->gw * f->gh, 1);
	if (!f->visible || !f->explored || !f->light || !f->darkSq) return -1;
	for (k = 0; k < FOG_SHADES; k++)                   /* 100 % down to FOG_DARK % brightness */
		for (c = 0; c < 256; c++) {
			int pct = 100 - k * (100 - FOG_DARK) / (FOG_SHADES - 1);
			const uint8_t *p = w->palette + 3 * c;
			f->shade[k][c] = k ? nearest(w->palette, p[0] * pct / 100, p[1] * pct / 100, p[2] * pct / 100) : (uint8_t)c;
		}
	f->black = nearest(w->palette, 0, 0, 0);
	return 0;
}

void fogFree(Fog *f) { free(f->visible); free(f->explored); free(f->light); free(f->darkSq); free(f->dark.mem); memset(f, 0, sizeof *f); }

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
		int animal = !u->owner && u->type < 12 && s->stats[u->type].cls == 1 && simNature2(s, f->player);   /* War Wind II: Nature Seeing, through nobody's animals */
		if ((u->owner != f->player && !animal) || (u->state != UNIT_ALIVE && u->state != UNIT_FLYING)) continue;   /* the fallen see nothing */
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
	if (simWorldly2(s, f->player)) { memset(f->visible, 1, (size_t)f->gw * f->gh); memset(f->explored, 1, (size_t)f->gw * f->gh); }   /* War Wind II: Worldly Sight */
	f->seen++;                                           /* the corner lights are stale: fogDraw makes those it needs */
}
