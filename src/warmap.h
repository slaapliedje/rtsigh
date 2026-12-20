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

/* Block 4: placed objects, 32-byte records (2048 slots, all-zero = free). */
typedef struct {
	uint8_t  type;                 /* +0 subtype within the class */
	uint8_t  cls;                  /* +1 class: 1 building, 2 unit, 3 vehicle, 4 bridge, 5/6 features */
	uint16_t serial;               /* +2 */
	uint16_t x, y;                 /* +4, +6 in half cells (24 pixels) */
	uint16_t frame;                /* +8 */
	uint16_t entry, archive;       /* +10 sprite entry, +12 0x8000 | archive number (1 game, 5 editor) */
	uint8_t  player;               /* +24 */
} WarmapObject;

#define WARMAP_OBJECTS 4
int  warmapObject(const Warmap *m, unsigned i, WarmapObject *o);   /* 1 if slot i is used */

/* Block 3: 192 x 192 u16, one per 24-pixel square ("half cell"). Bits 15-11 = what the square
 * is, bits 10-0 = the block-4 object standing on it (0 = none). Checked in-game on campaign map 0. */
#define WARMAP_GRID 3
#define WARMAP_GW 192
#define WARMAP_GH 192
#define WARMAP_SQTYPE(v)  ((v) >> 11)
#define WARMAP_SQOBJ(v)   ((v) & 0x7ff)
#define WARMAP_PLANTS 27               /* types 0-26: plant drawn with that frame of the plant set */
#define WARMAP_SHORE 29                /* the band along water */
#define WARMAP_WATER 30
#define WARMAP_OPEN 31                 /* plain ground; 28 is a ridge, not walked over (WW.EXE 0x425568) */
static inline uint16_t warmapSquare(const Warmap *m, int x, int y)
{
	const uint8_t *p = m->block[WARMAP_GRID].data + 2 * (y * WARMAP_GW + x);
	return (uint16_t)(p[0] | p[1] << 8);
}

int warmapParse(Warmap *m, const uint8_t *data, uint32_t size);   /* 0 on success */
static inline uint16_t warmapCell(const Warmap *m, int x, int y)
{
	const uint8_t *p = m->tiles + 2 * (y * WARMAP_W + x);
	return (uint16_t)(p[0] | p[1] << 8);
}
#endif
