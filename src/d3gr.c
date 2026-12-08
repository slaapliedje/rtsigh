#include "d3gr.h"
#include "res.h"
#include <stdlib.h>
#include <string.h>

int d3grParse(D3gr *g, const uint8_t *d, uint32_t size)
{
	uint32_t fstart, pal, hot, i;
	memset(g, 0, sizeof *g);
	if (size < 28 || memcmp(d, "D3GR", 4)) return -1;
	g->version = d[4] & 0x0f;
	g->font    = d[4] & D3GR_FONT;
	g->kind    = d[5];
	fstart     = le32(d + 8);
	pal        = le32(d + 12);
	hot        = le32(d + 16);
	g->count   = le16(d + 24);
	g->width   = le16(d + 26);
	if (pal) {
		if (pal + 4 + 768 > size) return -2;
		g->palette = d + pal + 4;
	}
	if (28 + 4u * g->count > size) return -3;
	if (g->kind & D3GR_HOTSPOT && hot + 2u * g->count > size) return -3;
	if (!g->count) return 0;
	g->frame = calloc(g->count, sizeof *g->frame);
	if (!g->frame) return -4;
	for (i = 0; i < g->count; i++) {
		D3grFrame *f = &g->frame[i];
		uint32_t o = fstart + le32(d + 28 + 4 * i), fsize;
		if (o + 16 > size) { d3grFree(g); return -5; }
		fsize = le32(d + o);
		f->x = (int16_t)le16(d + o + 8);
		f->y = (int16_t)le16(d + o + 10);
		f->h = le16(d + o + 12);
		f->w = le16(d + o + 14);
		if (fsize != 16u + (uint32_t)f->w * f->h || o + fsize > size) { d3grFree(g); return -6; }
		f->pixels = f->w && f->h ? d + o + 16 : NULL;
		if (g->kind & D3GR_HOTSPOT) { f->hotx = d[hot + 2 * i]; f->hoty = d[hot + 2 * i + 1]; }
	}
	return 0;
}

void d3grFree(D3gr *g)
{
	uint32_t i;
	if (g->frame) for (i = 0; i < g->count; i++) free(g->frame[i].runs);
	free(g->frame); g->frame = NULL; g->count = 0;
}
