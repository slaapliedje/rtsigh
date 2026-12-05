/* maprender MAP RES001 OUT.png [SHRINK [EDITORRES005]]
 * Renders a War Wind level to PNG (96 x 96 cells of 48 x 48 pixels): terrain, and with the map
 * editor's RES.005 also the placed objects.
 * MAP is a .LVL file, or DATFILE:N for map N of a level archive such as SCENARIO/LEVELS.DAT.
 * RES001 is the game's sprite archive: palette 0 and the terrain sets come from it. The base
 * sets are the first run of 4-frame 48x48 sets, the transition sets the 64-frame run after it.
 * SHRINK (1, 2, 4...) averages SHRINK x SHRINK pixels into one.
 * Objects: units whose game sprite set has been measured in-game use it (unitSet); other units and
 * buildings use the sprite their record names (archive 1 = RES001, archive 5 = the editor's
 * RES.005); vehicles, bridges and features use the editor's sprite for their class, because their
 * game-archive references point at unrelated entries (see docs/formats.md).
 * Plants come from the block-3 grid and the game's plant set (PLANTSET). */
#include "../src/res.h"
#include "../src/d3gr.h"
#include "../src/warmap.h"
#include "png.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CELL 48
#define MAXSETS 64

static D3gr baseSet[MAXSETS], edgeSet[MAXSETS];
static int nBase, nEdge;

static int isTileSet(const D3gr *g, unsigned frames)
{
	return g->count == frames && (g->kind & D3GR_TILE) && g->frame[0].w == CELL && g->frame[0].h == CELL;
}

static void findSets(const Res *r)
{
	uint32_t i, sz;
	for (i = 0; i < r->count && nEdge < MAXSETS; i++) {
		const uint8_t *e = resEntry(r, i, &sz);
		D3gr g;
		if (sz < 4 || memcmp(e, "D3GR", 4) || d3grParse(&g, e, sz)) continue;
		if (!nEdge && nBase < MAXSETS && isTileSet(&g, 4)) { baseSet[nBase++] = g; continue; }
		if (nBase && g.count == 64 && (g.kind & D3GR_TILE)) { edgeSet[nEdge++] = g; continue; }
		d3grFree(&g);
		if (nEdge) break;                     /* the run of transition sets has ended */
	}
}

/* Draw frame f into the cell at px; colour 0 is transparent unless opaque. */
static void blit(uint8_t *img, unsigned stride, const D3grFrame *f, int opaque)
{
	int x, y;
	if (!f->pixels) return;
	for (y = 0; y < f->h && f->y + y < CELL; y++)
		for (x = 0; x < f->w && f->x + x < CELL; x++) {
			uint8_t c = f->pixels[y * f->w + x];
			if (c || opaque) img[(f->y + y) * stride + f->x + x] = c;
		}
}

#define ANCHOR_X 147                       /* frame x,y of a sprite standing at its map position */
#define ANCHOR_Y 88

/* Draw frame f with its offsets at map pixel (px, py), clipped, colour 0 transparent. */
static void blitAt(uint8_t *img, int W, int H, const D3grFrame *f, int px, int py)
{
	int x, y, X0 = px + f->x - ANCHOR_X, Y0 = py + f->y - ANCHOR_Y;
	if (!f->pixels) return;
	for (y = 0; y < f->h; y++) {
		if (Y0 + y < 0 || Y0 + y >= H) continue;
		for (x = 0; x < f->w; x++) {
			uint8_t c = f->pixels[y * f->w + x];
			if (c && X0 + x >= 0 && X0 + x < W) img[(Y0 + y) * W + X0 + x] = c;
		}
	}
}

static int drawEntry(uint8_t *img, int W, int H, const Res *r, unsigned entry, unsigned frame, int px, int py)
{
	uint32_t sz; const uint8_t *e = resEntry(r, entry, &sz); D3gr g;
	if (!e || sz < 4 || memcmp(e, "D3GR", 4) || d3grParse(&g, e, sz) || !g.count) return 0;
	blitAt(img, W, H, &g.frame[frame < g.count ? frame : 0], px, py);
	d3grFree(&g);
	return 1;
}

/* Unit subtype -> game sprite set, as measured in the running game (mission 1 of each campaign).
 * Subtypes come in blocks of ten per race (Tha'Roon 12, Obblinox 22, Eaggra 32, Shama'Li 42) and
 * each race has six sets (40, 46, 52, 58); the full rule is not known yet, so only measured pairs. */
static const struct { uint8_t type, entry; } unitSet[] = {
	{ 12, 40 }, { 15, 42 }, { 16, 43 }, { 18, 44 },                 /* Tha'Roon */
	{ 22, 46 }, { 23, 47 }, { 25, 48 }, { 27, 49 }, { 28, 50 },     /* Obblinox */
	{ 32, 52 }, { 33, 53 },                                         /* Eaggra */
	{ 42, 58 }, { 43, 59 }, { 46, 61 },                             /* Shama'Li */
	{ 57, 69 },
};
#define BUILDINGSETS 112                   /* building subtype t -> RES.001 entry 112 + t (measured: 18, 20) */
static int unitEntry(unsigned type)
{
	unsigned i;
	for (i = 0; i < sizeof unitSet / sizeof *unitSet; i++) if (unitSet[i].type == type) return unitSet[i].entry;
	return -1;
}

/* One of three plant sets, 178-180. 178 matched all four first missions (179 shares some frames
 * with it; 180 differs). What 179 and 180 are for is open. */
#define PLANTSET 178

typedef struct { WarmapObject o; unsigned slot; } Obj;
static int byDepth(const void *a, const void *b)
{
	const WarmapObject *p = &((const Obj *)a)->o, *q = &((const Obj *)b)->o;
	if (p->y != q->y) return p->y - q->y;
	return p->x - q->x;
}

/* Returns the number of objects that could not be drawn. */
static int drawObjects(uint8_t *img, int W, int H, const Warmap *m, const Res *game, const Res *editor)
{
	Obj *list = malloc((m->block[WARMAP_OBJECTS].count + WARMAP_GW * WARMAP_GH) * sizeof *list);
	unsigned n = 0, i; int skipped = 0, x, y;
	for (i = 0; i < m->block[WARMAP_OBJECTS].count; i++)
		if (warmapObject(m, i, &list[n].o)) list[n++].slot = i;
	for (y = 0; y < WARMAP_GH; y++)                         /* plants: class 255 here, frame = type */
		for (x = 0; x < WARMAP_GW; x++) {
			unsigned t = WARMAP_SQTYPE(warmapSquare(m, x, y));
			if (t >= WARMAP_PLANTS) continue;
			memset(&list[n].o, 0, sizeof list[n].o);
			list[n].o.cls = 255; list[n].o.frame = (uint16_t)t; list[n].o.x = (uint16_t)x; list[n].o.y = (uint16_t)y;
			list[n++].slot = ~0u;
		}
	qsort(list, n, sizeof *list, byDepth);
	for (i = 0; i < n; i++) {
		const WarmapObject *o = &list[i].o;
		int px = o->x * 24, py = o->y * 24, ok = 0;
		switch (o->cls) {
		case 0: ok = 1; break;      /* invisible in the game: markers (sub 3 fills areas), not drawn */
		case 1: case 2:
			if (o->cls == 2 && o->type == 254) { ok = 1; break; }   /* start position marker */
			if (o->cls == 1 && o->type < 24) { ok = drawEntry(img, W, H, game, BUILDINGSETS + o->type, 1, px, py); break; }   /* frame 1 = finished */
			if (o->cls == 2 && unitEntry(o->type) >= 0) { ok = drawEntry(img, W, H, game, (unsigned)unitEntry(o->type), 0, px, py); break; }
			ok = drawEntry(img, W, H, o->archive == 5 ? editor : game, o->entry, o->frame, px, py); break;
		case 3: ok = drawEntry(img, W, H, editor, 167 + o->type, o->frame, px, py); break;
		case 4: ok = drawEntry(img, W, H, editor, 214, o->frame, px, py); break;
		case 5:                     /* walls and roads: subtypes 3, 4 measured in-game (RES.001 264, 265) */
			if (o->type == 3 || o->type == 4) ok = drawEntry(img, W, H, game, 261u + o->type, o->frame, px, py);
			else ok = drawEntry(img, W, H, editor, 208 + o->type, o->frame, px, py);
			break;
		case 6: ok = drawEntry(img, W, H, editor, 207, o->frame, px, py); break;
		case 255: ok = drawEntry(img, W, H, game, PLANTSET, o->frame, px, py); break;
		}
		skipped += !ok;
	}
	free(list);
	return skipped;
}

static uint8_t *loadMap(const char *spec, uint32_t *size, Res *dat)
{
	const char *colon = strrchr(spec, ':');
	if (colon && colon[1] >= '0' && colon[1] <= '9') {
		char path[1024]; const uint8_t *e;
		snprintf(path, sizeof path, "%.*s", (int)(colon - spec), spec);
		if (resOpen(dat, path) || !(e = resEntry(dat, (uint32_t)atoi(colon + 1), size))) return NULL;
		return (uint8_t *)e;
	} else {
		FILE *f = fopen(spec, "rb"); uint8_t *d;
		if (!f) return NULL;
		fseek(f, 0, SEEK_END); *size = (uint32_t)ftell(f); fseek(f, 0, SEEK_SET);
		d = malloc(*size);
		if (d && fread(d, 1, *size, f) != *size) { free(d); d = NULL; }
		fclose(f);
		return d;
	}
}

int main(int argc, char **argv)
{
	Res r, dat, ed; D3gr pg; Warmap m; uint32_t psize, msize; const uint8_t *pe, *md, *pal;
	unsigned W = WARMAP_W * CELL, H = WARMAP_H * CELL, shrink = argc > 4 ? (unsigned)atoi(argv[4]) : 1;
	uint8_t *idx, *rgba; int x, y, err, missing = 0;
	if (argc < 4 || !shrink || W % shrink) { fprintf(stderr, "usage: maprender MAP RES001 OUT.png [SHRINK [EDITORRES005]]\n"); return 1; }
	memset(&dat, 0, sizeof dat);
	if (argc > 5 && resOpen(&ed, argv[5])) { fprintf(stderr, "cannot open %s\n", argv[5]); return 1; }
	if (resOpen(&r, argv[2])) { fprintf(stderr, "cannot open %s\n", argv[2]); return 1; }
	pe = resEntry(&r, 0, &psize);
	if (!pe || d3grParse(&pg, pe, psize) || !pg.palette) { fprintf(stderr, "entry 0 is not a palette\n"); return 1; }
	pal = pg.palette;
	findSets(&r);
	if (!nBase || !nEdge) { fprintf(stderr, "no terrain sets found\n"); return 1; }
	if (!(md = loadMap(argv[1], &msize, &dat))) { fprintf(stderr, "cannot read map %s\n", argv[1]); return 1; }
	if ((err = warmapParse(&m, md, msize))) { fprintf(stderr, "not a WARMAP (%d)\n", err); return 1; }
	idx = calloc((size_t)W * H, 1);
	for (y = 0; y < WARMAP_H; y++)
		for (x = 0; x < WARMAP_W; x++) {
			uint16_t v = warmapCell(&m, x, y);
			unsigned b = WARMAP_BASE(v), bs = m.baseSet[(b >> 2) & 7], e = WARMAP_EDGE(v);
			uint8_t *cell = idx + (size_t)y * CELL * W + x * CELL;
			if (bs < (unsigned)nBase) blit(cell, W, &baseSet[bs].frame[b & 3], 1); else missing++;
			if (e != WARMAP_NOEDGE) {
				unsigned es = m.edgeSet[e & 7];
				if (es < (unsigned)nEdge) blit(cell, W, &edgeSet[es].frame[WARMAP_EDGEFRAME(v)], 0); else missing++;
			}
		}
	if (argc > 5) {
		int skipped = drawObjects(idx, (int)W, (int)H, &m, &r, &ed);
		if (skipped) fprintf(stderr, "%d objects not drawn\n", skipped);
	}
	if (missing) fprintf(stderr, "%d cells use a tile set this archive lacks\n", missing);
	W /= shrink; H /= shrink;
	rgba = malloc((size_t)W * H * 4);
	for (y = 0; y < (int)H; y++)
		for (x = 0; x < (int)W; x++) {
			unsigned sum[3] = { 0, 0, 0 }, i, j, k, n = shrink * shrink;
			for (j = 0; j < shrink; j++)
				for (i = 0; i < shrink; i++) {
					uint8_t c = idx[((size_t)y * shrink + j) * W * shrink + x * shrink + i];
					for (k = 0; k < 3; k++) sum[k] += pal[c * 3 + k];
				}
			for (k = 0; k < 3; k++) {
				unsigned v6 = (sum[k] + n / 2) / n;
				rgba[((size_t)y * W + x) * 4 + k] = (uint8_t)(v6 << 2);
			}
			rgba[((size_t)y * W + x) * 4 + 3] = 255;
		}
	err = pngWriteRGBA(argv[3], rgba, W, H);
	printf("%s: base sets %d, transition sets %d, %ux%u\n", argv[3], nBase, nEdge, W, H);
	return err ? 1 : 0;
}
