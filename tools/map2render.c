/* map2render MAP RES001 RES008 OUT.png [SHRINK]
 * Renders the terrain of a War Wind II level (32 x 32 cells of 96 x 96 pixels) to PNG.
 * MAP is a .LVL file or DATFILE:N (SCENARIO/LEVELS/LEVELS.DAT). Palette 0 comes from RES001,
 * the tile sets from RES008: entry 3 * climate + the cell's set.
 * Objects name their own sprite (archive, entry, frame); archive n is RES.00n next to RES001.
 * They stand at square x * 24, y * 24 and are drawn in depth order (y, then x). Markers (class
 * 7) are not drawn: the game shows nothing for them. */
#include "../src/res.h"
#include "../src/d3gr.h"
#include "../src/warmap2.h"
#include "png.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CELL 96
#define SQ 24
/* A sprite standing at square (x, y) is drawn at (x * 24 + frame.x - ANCHOR_X, y * 24 + frame.y -
 * ANCHOR_Y), the same anchor as War Wind 1. Ground features (class 6: walls, pipes, dirt) are
 * 24-pixel tiles drawn with no anchor. Both checked in-game on Badlands; env WW2_ANCHOR="x,y"
 * overrides the anchor and WW2_CLASS=n draws one class only, for fitting. */
#define ANCHOR_X 147
#define ANCHOR_Y 88
#define FEATURE_X 4                      /* square features (plants, rocks, creeks): measured on Badlands */
#define FEATURE_Y 9
static int anchorX = ANCHOR_X, anchorY = ANCHOR_Y, onlyClass = -1;     /* frame x,y of a sprite standing at its square (env WW2_ANCHOR="x,y") */

static void blitAt(uint8_t *img, int W, int H, const D3grFrame *f, int px, int py, int ax, int ay)
{
	int x, y, X0 = px + f->x - ax, Y0 = py + f->y - ay;
	if (!f->pixels) return;
	for (y = 0; y < f->h; y++) {
		if (Y0 + y < 0 || Y0 + y >= H) continue;
		for (x = 0; x < f->w; x++) {
			uint8_t c = f->pixels[y * f->w + x];
			if (c && X0 + x >= 0 && X0 + x < W) img[(size_t)(Y0 + y) * W + X0 + x] = c;
		}
	}
}

static int byDepth(const void *a, const void *b)
{
	const Warmap2Object *p = a, *q = b;
	if (p->y != q->y) return p->y < q->y ? -1 : 1;
	return p->x < q->x ? -1 : p->x > q->x;
}

/* Draw every object; archives are opened on demand from the folder of RES001. */
static int drawObjects(uint8_t *img, int W, int H, const Warmap2 *m, const char *res001)
{
	static Res arc[10]; static int opened[10];
	Warmap2Object *o = NULL; uint32_t pos = 0; size_t n = 0, cap = 0, i; int missing = 0;
	Warmap2Object one;
	while (warmap2NextObject(m, &pos, &one)) {
		if (n == cap) o = realloc(o, (cap = cap ? 2 * cap : 256) * sizeof *o);
		o[n++] = one;
	}
	/* Square features (plants, rocks, creek pieces) join the depth sort as class 255. */
	for (pos = 0; pos < WARMAP2_GW * WARMAP2_GH; pos++) {
		unsigned f = warmap2SquareFeature(m, (int)(pos % WARMAP2_GW), (int)(pos / WARMAP2_GW));
		if (f == WARMAP2_NOFEATURE) continue;
		if (n == cap) o = realloc(o, (cap = cap ? 2 * cap : 256) * sizeof *o);
		memset(&o[n], 0, sizeof *o);
		o[n].cls = 255; o[n].frame = f; o[n].archive = 8; o[n].entry = WARMAP2_FEATURES + m->climate;
		o[n].x = pos % WARMAP2_GW; o[n].y = pos / WARMAP2_GW; n++;
	}
	qsort(o, n, sizeof *o, byDepth);
	for (i = 0; i < n; i++) {
		uint32_t sz; const uint8_t *e; D3gr g; unsigned a = o[i].archive;
		if (o[i].cls == 7 || (onlyClass >= 0 && (int)o[i].cls != onlyClass)) continue;
		if (a > 9) { missing++; continue; }
		if (!opened[a]) {
			char path[1024]; size_t l = strlen(res001);
			snprintf(path, sizeof path, "%.*s%u", (int)(l - 1), res001, a);
			opened[a] = resOpen(&arc[a], path) ? -1 : 1;
		}
		if (opened[a] < 0 || !(e = resEntry(&arc[a], o[i].entry, &sz)) || sz < 4 || memcmp(e, "D3GR", 4) ||
		    d3grParse(&g, e, sz) || !g.count) {
			missing++;
			if (getenv("WW2_DEBUG")) fprintf(stderr, "cls %u type %u at %u,%u: no sprite %u:%u\n", o[i].cls, o[i].type, o[i].x, o[i].y, a, o[i].entry);
			continue;
		}
		if (o[i].frame >= g.count) {
			missing++;
			if (getenv("WW2_DEBUG")) fprintf(stderr, "cls %u type %u at %u,%u: frame %u of %u in %u:%u\n", o[i].cls, o[i].type, o[i].x, o[i].y, o[i].frame, g.count, a, o[i].entry);
			d3grFree(&g);
			continue;
		}
		blitAt(img, W, H, &g.frame[o[i].frame], (int)o[i].x * SQ, (int)o[i].y * SQ,
		       o[i].cls == 255 ? FEATURE_X : o[i].cls == 6 ? 0 : anchorX,
		       o[i].cls == 255 ? FEATURE_Y : o[i].cls == 6 ? 0 : anchorY);
		/* Buildings: frames 0-2 are the base (ruined, damaged, whole), 3-4 the roof drawn over it
		 * (ruined, whole). The map names the base frame; the game adds the roof. */
		if (o[i].cls == 3 && o[i].frame == 2 && g.count > 4 && g.frame[4].pixels)
			blitAt(img, W, H, &g.frame[4], (int)o[i].x * SQ, (int)o[i].y * SQ, anchorX, anchorY);
		d3grFree(&g);
	}
	free(o);
	return missing;
}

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
	if (getenv("WW2_CLASS")) onlyClass = atoi(getenv("WW2_CLASS"));
	if (getenv("WW2_ANCHOR")) sscanf(getenv("WW2_ANCHOR"), "%d,%d", &anchorX, &anchorY);
	if (getenv("WW2_NOOBJ") == NULL && (missing = drawObjects(idx, (int)W, (int)H, &m, argv[2])))
		fprintf(stderr, "%d objects name a sprite that is not there\n", missing);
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
