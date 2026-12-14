#include "pointer.h"
#include "../src/d3gr.h"
#include "../platform/plat.h"
#include <string.h>

static int shown = -2;                                  /* -2: nothing set yet */

void pointerForget(void) { shown = -2; }

void pointerShow(const Res *r, int entry)
{
	uint8_t px[64 * 64];
	const uint8_t *data;
	uint32_t size;
	D3gr g;
	int w, h, y;
	if (entry == shown) return;
	shown = entry;
	if (entry < 0 || !r || !r->data || (data = resEntry(r, (uint32_t)entry, &size)) == NULL || d3grParse(&g, data, size)) { platPointer(NULL, 0, 0, 0, 0); return; }
	if (!g.count || !g.frame[0].pixels) { d3grFree(&g); platPointer(NULL, 0, 0, 0, 0); return; }
	{
		const D3grFrame *f = &g.frame[0];
		int fx = f->x > 0 ? f->x : 0, fy = f->y > 0 ? f->y : 0;   /* the frame's place in the picture, from its top left */
		w = fx + f->w; h = fy + f->h;
		if (w > 64) w = 64;
		if (h > 64) h = 64;
		memset(px, 0, sizeof px);
		for (y = 0; y < f->h && fy + y < h; y++) {
			int n = f->w < w - fx ? f->w : w - fx;
			if (n > 0) memcpy(px + (fy + y) * w + fx, f->pixels + y * f->w, (size_t)n);
		}
		platPointer(px, w, h, f->hotx, f->hoty);
	}
	d3grFree(&g);
}
