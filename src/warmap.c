#include "warmap.h"
#include "res.h"
#include <string.h>

int warmapParse(Warmap *m, const uint8_t *d, uint32_t size)
{
	uint32_t pos = 10, i;
	memset(m, 0, sizeof *m);
	if (size < 10 || memcmp(d, "WARMAP", 6)) return -1;
	if (le32(d + 6) != 1) return -2;
	for (i = 0; i < WARMAP_BLOCKS; i++) {
		WarmapBlock *b = &m->block[i];
		if (pos + 8 > size) return -3;
		b->size = le32(d + pos); b->count = le32(d + pos + 4);
		if (b->size && b->count > (size - pos - 8) / b->size) return -3;
		b->data = d + pos + 8;
		pos += 8 + b->size * b->count;
	}
	if (m->block[0].size * m->block[0].count < 8 || m->block[1].size * m->block[1].count < 8) return -4;
	if (m->block[2].size != 2 || m->block[2].count != WARMAP_W * WARMAP_H) return -4;
	m->baseSet = m->block[0].data;
	m->edgeSet = m->block[1].data;
	m->tiles   = m->block[2].data;
	return 0;
}
