#include "minimap.h"
#include <stdlib.h>
#include <string.h>

static uint8_t nearest(const uint8_t *pal, int r, int g, int b)
{
	int i, best = 0; long bd = -1;
	for (i = 1; i < 256; i++) {
		long dr = pal[3 * i] - r, dg = pal[3 * i + 1] - g, db = pal[3 * i + 2] - b, d = dr * dr + dg * dg + db * db;
		if (bd < 0 || d < bd) { bd = d; best = i; }
	}
	return (uint8_t)best;
}

int minimapInit(Minimap *m, const World *w, Rect area)
{
	int i;
	memset(m, 0, sizeof *m);
	m->area = area;
	if (!(m->cell = malloc((size_t)w->cw * w->ch))) return -1;
	for (i = 0; i < w->cw * w->ch; i++) {
		const D3grFrame *f = w->cell[i].base;
		long r = 0, g = 0, b = 0, n = 0; int p;
		if (f && f->pixels)
			for (p = 0; p < f->w * f->h; p++) {
				const uint8_t *c = w->palette + 3 * f->pixels[p];
				r += c[0]; g += c[1]; b += c[2]; n++;
			}
		m->cell[i] = n ? nearest(w->palette, (int)(r / n), (int)(g / n), (int)(b / n)) : 0;
	}
	m->frame = nearest(w->palette, 252, 252, 252);
	m->own = nearest(w->palette, 0, 252, 0);
	m->other = nearest(w->palette, 252, 0, 0);
	m->wild = nearest(w->palette, 252, 220, 0);
	return 0;
}

void minimapFree(Minimap *m) { free(m->cell); m->cell = NULL; }

#define MM_COLS 512

void minimapDraw(const Minimap *m, const World *w, const Sim *s, const Fog *f, const View *v, Surface *out)
{
	int aw = m->area.x1 - m->area.x0, ah = m->area.y1 - m->area.y0, x, y, i;
	static uint16_t cxOf[MM_COLS], qxOf[MM_COLS];        /* each column's terrain cell and square: no division a pixel */
	/* the map under the dots changes only when what is in sight does (fogUpdate): kept till then */
	static struct { uint8_t *px; int w, h, style; unsigned seen, made; const uint8_t *cell; } kept;
	if (!kept.px || kept.w != aw || kept.h != ah) {
		uint8_t *px = aw > 0 && ah > 0 ? realloc(kept.px, (size_t)aw * (size_t)ah) : NULL;
		if (px) { kept.px = px; kept.w = aw; kept.h = ah; kept.cell = NULL; }
	}
	if (kept.px && kept.w == aw && kept.h == ah && kept.cell == m->cell && kept.made == w->made && kept.seen == f->seen && kept.style == f->style)
		for (y = 0; y < ah; y++) memcpy(out->px + (m->area.y0 + y) * out->pitch + m->area.x0, kept.px + (size_t)y * aw, (size_t)aw);
	else {
	for (x = 0; x < aw && x < MM_COLS; x++) { cxOf[x] = (uint16_t)(x * w->cw / aw); qxOf[x] = (uint16_t)(x * w->gw / aw); }
	for (y = 0; y < ah; y++) {
		int cy = y * w->ch / ah, qy = y * w->gh / ah;       /* terrain cell, and a square in it */
		const uint8_t *cell = m->cell + cy * w->cw, *seen = f->explored + qy * w->gw, *sight = f->visible + qy * w->gw;
		uint8_t *o = out->px + (m->area.y0 + y) * out->pitch + m->area.x0;
		int off = f->style == FOG_OFF;
		for (x = 0; x < aw; x++) {
			int cx = x < MM_COLS ? cxOf[x] : x * w->cw / aw, qx = x < MM_COLS ? qxOf[x] : x * w->gw / aw;
			uint8_t c;
			if (off) c = cell[cx];
			else if (seen[qx]) { c = cell[cx]; if (!sight[qx]) c = f->shade[2][c]; }
			else c = f->black;
			o[x] = c;
		}
		if (kept.px && kept.w == aw && kept.h == ah) memcpy(kept.px + (size_t)y * aw, o, (size_t)aw);
	}
	if (kept.px && kept.w == aw && kept.h == ah) { kept.cell = m->cell; kept.made = w->made; kept.seen = f->seen; kept.style = f->style; }
	}
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int px, py;
		uint8_t c;
		if (u->owner != f->player && !fogSees(f, u->sx, u->sy)) continue;
		if (simIsDrone(u->type)) continue;                   /* drones: not on the minimap (WW.EXE 0x4214c0) */
		{ int l = simSeenAs(s, f->player, u); if (l == 1 || l >= 3) continue; }   /* Masked, Hidden, Invisible: off the minimap (help) */
		c = u->owner == f->player ? m->own : u->owner ? m->other : m->wild;
		px = m->area.x0 + (u->x >> 8) * aw / w->pw; py = m->area.y0 + (u->y >> 8) * ah / w->ph;
		gfxFill(out, (Rect){ px, py, px + 2, py + 2 }, c);
	}
	{
		int vw = v->screen.x1 - v->screen.x0, vh = v->screen.y1 - v->screen.y0;
		int x0 = m->area.x0 + v->x * aw / w->pw, y0 = m->area.y0 + v->y * ah / w->ph;
		int x1 = m->area.x0 + (v->x + vw) * aw / w->pw - 1, y1 = m->area.y0 + (v->y + vh) * ah / w->ph - 1;
		gfxRect(out, m->area, x0, y0, x1, y1, m->frame);
	}
}

int minimapToMap(const Minimap *m, const World *w, int x, int y, int *mx, int *my)
{
	int aw = m->area.x1 - m->area.x0, ah = m->area.y1 - m->area.y0;
	if (x < m->area.x0 || y < m->area.y0 || x >= m->area.x1 || y >= m->area.y1) return 0;
	*mx = (x - m->area.x0) * w->pw / aw + w->pw / aw / 2;
	*my = (y - m->area.y0) * w->ph / ah + w->ph / ah / 2;
	return 1;
}
