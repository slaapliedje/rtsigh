/* map2render MAP RES001 RES008 OUT.png [SHRINK]
 * Renders the terrain of a War Wind II level (32 x 32 cells of 96 x 96 pixels) to PNG.
 * MAP is a .LVL file or DATFILE:N (SCENARIO/LEVELS/LEVELS.DAT). Palette 0 comes from RES001,
 * the tile sets from RES008: entry 3 * climate + the cell's set. Objects are not drawn yet. */
#include "../src/res.h"
#include "../src/d3gr.h"
#include "../src/warmap2.h"
#include "png.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CELL 96

static const uint8_t *loadMap(const char *spec, uint32_t *size, Res *dat)
{
	const char *colon = strrchr(spec, ':');
	if (colon && colon[1] >= '0' && colon[1] <= '9') {
		char path[1024];
		snprintf(path, sizeof path, "%.*s", (int)(colon - spec), spec);
		if (resOpen(dat, path)) return NULL;
		return resEntry(dat, (uint32_t)atoi(colon + 1), size);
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
	Res r1, r8, dat; D3gr pg, sets[3]; Warmap2 m; uint32_t sz, msize;
	const uint8_t *e, *md; unsigned W = WARMAP2_W * CELL, H = WARMAP2_H * CELL, shrink = argc > 5 ? (unsigned)atoi(argv[5]) : 1;
	uint8_t *idx, *rgba; int x, y, i, err, missing = 0;
	if (argc < 5 || !shrink || W % shrink) { fprintf(stderr, "usage: map2render MAP RES001 RES008 OUT.png [SHRINK]\n"); return 1; }
	if (resOpen(&r1, argv[2]) || resOpen(&r8, argv[3])) { fprintf(stderr, "cannot open the archives\n"); return 1; }
	if (!(e = resEntry(&r1, 0, &sz)) || d3grParse(&pg, e, sz) || !pg.palette) { fprintf(stderr, "RES001 entry 0 is not a palette\n"); return 1; }
	if (!(md = loadMap(argv[1], &msize, &dat))) { fprintf(stderr, "cannot read map %s\n", argv[1]); return 1; }
	if ((err = warmap2Parse(&m, md, msize))) { fprintf(stderr, "not a War Wind II map (%d)\n", err); return 1; }
	for (i = 0; i < 3; i++)
		if (!(e = resEntry(&r8, 3 * m.climate + (unsigned)i, &sz)) || d3grParse(&sets[i], e, sz)) { fprintf(stderr, "RES008 lacks set %u\n", 3 * m.climate + i); return 1; }
	idx = calloc((size_t)W * H, 1);
	for (y = 0; y < WARMAP2_H; y++)
		for (x = 0; x < WARMAP2_W; x++) {
			unsigned frame, set, fy, fx; const D3grFrame *f;
			warmap2Cell(&m, x, y, &frame, &set);
			if (set > 2 || frame >= sets[set].count || !sets[set].frame[frame].pixels) { missing++; continue; }
			f = &sets[set].frame[frame];
			for (fy = 0; fy < f->h && f->y + fy < CELL; fy++)
				for (fx = 0; fx < f->w && f->x + fx < CELL; fx++)
					idx[((size_t)y * CELL + f->y + fy) * W + x * CELL + f->x + fx] = f->pixels[fy * f->w + fx];
		}
	if (missing) fprintf(stderr, "%d cells name a frame the sets lack\n", missing);
	W /= shrink; H /= shrink;
	rgba = malloc((size_t)W * H * 4);
	for (y = 0; y < (int)H; y++)
		for (x = 0; x < (int)W; x++) {
			unsigned sum[3] = { 0, 0, 0 }, a, b, k, n = shrink * shrink;
			for (b = 0; b < shrink; b++)
				for (a = 0; a < shrink; a++) {
					uint8_t c = idx[((size_t)y * shrink + b) * W * shrink + x * shrink + a];
					for (k = 0; k < 3; k++) sum[k] += pg.palette[c * 3 + k];
				}
			for (k = 0; k < 3; k++) rgba[((size_t)y * W + x) * 4 + k] = (uint8_t)(((sum[k] + n / 2) / n) << 2);
			rgba[((size_t)y * W + x) * 4 + 3] = 255;
		}
	err = pngWriteRGBA(argv[4], rgba, W, H);
	printf("%s: \"%s\", climate %u, game type %u, victory %u, %ux%u\n", argv[4], m.title, m.climate, m.gameType, m.victory, W, H);
	return err ? 1 : 0;
}
