/* maprender MAP RES001 OUT.png [SHRINK]
 * Renders the terrain of a War Wind level to PNG (96 x 96 cells of 48 x 48 pixels).
 * MAP is a .LVL file, or DATFILE:N for map N of a level archive such as SCENARIO/LEVELS.DAT.
 * RES001 is the game's sprite archive: palette 0 and the terrain sets come from it. The base
 * sets are the first run of 4-frame 48x48 sets, the transition sets the 64-frame run after it.
 * SHRINK (1, 2, 4...) averages SHRINK x SHRINK pixels into one. */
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
	Res r, dat; D3gr pg; Warmap m; uint32_t psize, msize; const uint8_t *pe, *md, *pal;
	unsigned W = WARMAP_W * CELL, H = WARMAP_H * CELL, shrink = argc > 4 ? (unsigned)atoi(argv[4]) : 1;
	uint8_t *idx, *rgba; int x, y, err, missing = 0;
	if (argc < 4 || !shrink || W % shrink) { fprintf(stderr, "usage: maprender MAP RES001 OUT.png [SHRINK]\n"); return 1; }
	memset(&dat, 0, sizeof dat);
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
				rgba[((size_t)y * W + x) * 4 + k] = (uint8_t)(v6 << 2 | v6 >> 4);
			}
			rgba[((size_t)y * W + x) * 4 + 3] = 255;
		}
	err = pngWriteRGBA(argv[3], rgba, W, H);
	printf("%s: base sets %d, transition sets %d, %ux%u\n", argv[3], nBase, nEdge, W, H);
	return err ? 1 : 0;
}
