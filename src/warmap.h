/* War Wind level maps (WARMAP, version 1): nine blocks of fixed-size records. See docs/formats.md. */
#ifndef WARMAP_INCLUDED
#define WARMAP_INCLUDED
#include <stdint.h>

#define WARMAP_W 96
#define WARMAP_H 96
#define WARMAP_BLOCKS 9

typedef struct {
	uint32_t size, count;          /* record size and number of records */
	const uint8_t *data;
} WarmapBlock;

typedef struct {
	WarmapBlock block[WARMAP_BLOCKS];
	const uint8_t *baseSet;        /* block 0: 8 base terrain set numbers */
	const uint8_t *edgeSet;        /* block 1: 8 transition set numbers */
	const uint8_t *tiles;          /* block 2: 96 x 96 u16 cells, little-endian */
} Warmap;

/* One map cell: base tile and an optional transition tile drawn over it. */
#define WARMAP_EDGE(v)  ((v) >> 12)          /* index into edgeSet, 15 = none */
#define WARMAP_EDGEFRAME(v) (((v) >> 6) & 63) /* frame in that transition set */
#define WARMAP_BASE(v)  ((v) & 63)           /* baseSet[b >> 2], frame b & 3 */
#define WARMAP_NOEDGE 15

int warmapParse(Warmap *m, const uint8_t *data, uint32_t size);   /* 0 on success */
static inline uint16_t warmapCell(const Warmap *m, int x, int y)
{
	const uint8_t *p = m->tiles + 2 * (y * WARMAP_W + x);
	return (uint16_t)(p[0] | p[1] << 8);
}
#endif
