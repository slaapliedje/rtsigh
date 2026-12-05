/* War Wind II level maps. Also "WARMAP" version 1, but a different layout: a title and a
 * description, the scenario settings, then blocks (u32 record size, u32 count, data) starting at
 * an odd offset. See docs/formats.md. */
#ifndef WARMAP2_INCLUDED
#define WARMAP2_INCLUDED
#include <stdint.h>

#define WARMAP2_W 32                   /* cells of 96 x 96 pixels */
#define WARMAP2_H 32
#define WARMAP2_GW 128                 /* squares of 24 x 24 pixels */
#define WARMAP2_GH 128
#define WARMAP2_TITLE 0x0a             /* 64 bytes, NUL-padded */
#define WARMAP2_DESC  0x4a             /* 256 bytes */
#define WARMAP2_GAMETYPE 0x14a         /* u32 */
#define WARMAP2_VICTORY  0x14e         /* u32 */
#define WARMAP2_CLIMATE  0x202         /* u8: 0 = RES.008 sets 0-2, 1 = sets 3-5 */
#define WARMAP2_CELLS    0x203         /* block header of the 32 x 32 cell grid */

typedef struct {
	char title[65], desc[257];
	uint32_t gameType, victory;
	unsigned climate;
	const uint8_t *cells;          /* 1024 x 8 bytes */
	const uint8_t *squares;        /* 16384 x 6 bytes */
} Warmap2;

/* Cell: u16 frame, u16 set (0-2, plus 3 * climate = RES.008 entry), u16 0, u16 15. */
static inline void warmap2Cell(const Warmap2 *m, int x, int y, unsigned *frame, unsigned *set)
{
	const uint8_t *p = m->cells + 8 * (y * WARMAP2_W + x);
	*frame = (unsigned)(p[0] | p[1] << 8);
	*set = (unsigned)(p[2] | p[3] << 8);
}

int warmap2Is(const uint8_t *data, uint32_t size);                 /* 1 if a WW2 layout */
int warmap2Parse(Warmap2 *m, const uint8_t *data, uint32_t size);  /* 0 on success */
#endif
