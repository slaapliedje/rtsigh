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
	if (m->block[WARMAP_GRID].size != 2 || m->block[WARMAP_GRID].count != WARMAP_GW * WARMAP_GH) return -4;
	m->baseSet = m->block[0].data;
	m->edgeSet = m->block[1].data;
	m->tiles   = m->block[2].data;
	return 0;
}

int warmapObject(const Warmap *m, unsigned i, WarmapObject *o)
{
	const WarmapBlock *b = &m->block[WARMAP_OBJECTS];
	const uint8_t *r;
	unsigned k;
	if (b->size < 25 || i >= b->count) return 0;
	r = b->data + i * b->size;
	for (k = 0; k < b->size && !r[k]; k++) ;
	if (k == b->size) return 0;
	o->type = r[0]; o->cls = r[1]; o->serial = le16(r + 2);
	o->x = le16(r + 4); o->y = le16(r + 6); o->frame = le16(r + 8);
	o->entry = le16(r + 10); o->archive = le16(r + 12) & 0x7fff;
	o->player = r[24];
	if (o->player >= 5 && o->player <= 12) o->player = o->player <= 8 ? o->player + 4 : o->player - 4;
	/* As WW.EXE loads a map (its table at 0x4b48c8): the file's owners 9-12 are players 5-8, and its
	 * 5-8 are sides 9-12, which are not players (no economy, no start, not counted for victory). */
	return 1;
}
