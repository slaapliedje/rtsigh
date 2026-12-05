#include "warmap2.h"
#include "res.h"
#include <string.h>

int warmap2Is(const uint8_t *d, uint32_t size)
{
	return size > WARMAP2_CELLS + 8 && !memcmp(d, "WARMAP", 6) && le32(d + 6) == 1 &&
	       le32(d + WARMAP2_CELLS) == 8 && le32(d + WARMAP2_CELLS + 4) == WARMAP2_W * WARMAP2_H;
}

int warmap2Parse(Warmap2 *m, const uint8_t *d, uint32_t size)
{
	uint32_t p = WARMAP2_CELLS + 8 + 8 * WARMAP2_W * WARMAP2_H;
	memset(m, 0, sizeof *m);
	if (!warmap2Is(d, size)) return -1;
	if (p + 8 + 6u * WARMAP2_GW * WARMAP2_GH > size || le32(d + p) != 6 || le32(d + p + 4) != WARMAP2_GW * WARMAP2_GH)
		return -2;
	memcpy(m->title, d + WARMAP2_TITLE, 64);
	memcpy(m->desc, d + WARMAP2_DESC, 256);
	m->gameType = le32(d + WARMAP2_GAMETYPE);
	m->victory = le32(d + WARMAP2_VICTORY);
	m->climate = d[WARMAP2_CLIMATE];
	m->cells = d + WARMAP2_CELLS + 8;
	m->squares = d + p + 8;
	return 0;
}
