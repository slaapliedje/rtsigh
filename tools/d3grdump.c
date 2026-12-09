/* d3grdump RES PALRES PALENTRY OUTDIR [ENTRY...]
 * Writes each D3GR entry of RES as a PNG sheet (frames in a grid) to OUTDIR/NNNN.png and prints a
 * summary line per entry. Entries that carry their own palette use it; the rest use the palette
 * at PALENTRY of PALRES. Colour 0 is written transparent except in full pictures (it is the transparent colour).
 * Colours are the 6-bit palette values times 4, as the game shows them (63 -> 252).
 * OUTDIR "-" prints the summary only. With no ENTRY list, every D3GR entry is dumped.
 * With D3GR_LIST set in the environment, each frame's place and size is printed too. */
#include "../src/res.h"
#include "../src/d3gr.h"
#include "png.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int dumpEntry(const Res *r, uint32_t i, const uint8_t *defpal, const char *outdir)
{
	uint32_t size, k, cols, rows, cw = 1, ch = 1, W, H;
	const uint8_t *e = resEntry(r, i, &size), *pal;
	uint8_t *img;
	D3gr g;
	int err, opaque;
	char path[1024];
	if (!e || size < 4 || memcmp(e, "D3GR", 4)) return 0;
	if ((err = d3grParse(&g, e, size))) { printf("%4u D3GR parse error %d\n", i, err); return 1; }
	printf("%4u v%u kind %02x%s frames %4u width %3u%s", i, g.version, g.kind, g.font ? " font" : "",
	       g.count, g.width, g.palette ? " +palette" : "");
	for (k = 0; k < g.count; k++) {
		if (g.frame[k].w > cw) cw = g.frame[k].w;
		if (g.frame[k].h > ch) ch = g.frame[k].h;
	}
	if (g.count) printf(" max %ux%u first x,y %d,%d", cw, ch, g.frame[0].x, g.frame[0].y);
	if (g.kind & D3GR_HOTSPOT && g.count) printf(" hotspot %u,%u", g.frame[0].hotx, g.frame[0].hoty);
	printf("\n");
	if (getenv("D3GR_LIST")) for (k = 0; k < g.count; k++) printf("      frame %3u: at %4d,%4d  %3u x %3u\n", k, g.frame[k].x, g.frame[k].y, g.frame[k].w, g.frame[k].h);
	if (!strcmp(outdir, "-") || !g.count) { d3grFree(&g); return 0; }
	pal = g.palette ? g.palette : defpal;
	opaque = (g.kind & D3GR_PALETTE) != 0;              /* full pictures */
	cw += 2; ch += 2;
	cols = 1;
	while (cols * cols < g.count) cols++;
	if (cols * cw > 4096) cols = 4096 / cw ? 4096 / cw : 1;
	rows = (g.count + cols - 1) / cols;
	W = cols * cw; H = rows * ch;
	img = calloc((size_t)W * H, 4);
	for (k = 0; k < g.count; k++) {
		const D3grFrame *f = &g.frame[k];
		uint32_t ox = (k % cols) * cw + 1, oy = (k / cols) * ch + 1, x, y;
		for (y = 0; y < f->h; y++)
			for (x = 0; x < f->w; x++) {
				uint8_t c = f->pixels[y * f->w + x], *p = img + ((size_t)(oy + y) * W + ox + x) * 4;
				if (!c && !opaque) continue;
				p[0] = (uint8_t)(pal[c * 3] << 2);
				p[1] = (uint8_t)(pal[c * 3 + 1] << 2);
				p[2] = (uint8_t)(pal[c * 3 + 2] << 2);
				p[3] = 255;
			}
	}
	snprintf(path, sizeof path, "%s/%04u.png", outdir, i);
	err = pngWriteRGBA(path, img, W, H);
	free(img); d3grFree(&g);
	return err ? 1 : 0;
}

int main(int argc, char **argv)
{
	Res r, pr; D3gr pg; uint32_t i, psize; const uint8_t *pe; int bad = 0;
	if (argc < 5) { fprintf(stderr, "usage: d3grdump RES PALRES PALENTRY OUTDIR [ENTRY...]\n"); return 1; }
	if (resOpen(&r, argv[1]) || resOpen(&pr, argv[2])) { fprintf(stderr, "cannot open archives\n"); return 1; }
	pe = resEntry(&pr, (uint32_t)atoi(argv[3]), &psize);
	if (!pe || d3grParse(&pg, pe, psize) || !pg.palette) { fprintf(stderr, "entry %s is not a palette\n", argv[3]); return 1; }
	if (argc > 5) for (i = 5; i < (uint32_t)argc; i++) bad += dumpEntry(&r, (uint32_t)atoi(argv[i]), pg.palette, argv[4]);
	else for (i = 0; i < r.count; i++) bad += dumpEntry(&r, i, pg.palette, argv[4]);
	return bad ? 2 : 0;
}
