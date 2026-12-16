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
#define WARMAP2_RECSIZE  1762           /* a player's record in the block of 12 after the build plan (players 1-12) */
#define WARMAP2_REC_RESOURCES 0x2f2     /* fields of such a record: the game's player record at 0x8ee0de + 0x6e2 x player */
#define WARMAP2_REC_SUPPLIES  0x30a     /* the supplies in stock */
#define WARMAP2_REC_BUTANIUM  0x31e     /* the butanium in stock */
#define WARMAP2_REC_INFLUENCE 0x326

typedef struct {
	char title[65], desc[257];
	uint32_t gameType, victory;
	uint32_t resources[8];         /* what each player slot starts with: from its record (below) where the map has the records, else the header's +0x1a2 */
	uint32_t butanium[8], influence[8], supplies[8];   /* the same; the header's are +0x182, +0x1c2, +0x1e2 (WARWIND2.EXE 0x47e720 reads and writes them, but the game never uses them) */
	const uint8_t *records;        /* the players' records, 12 x WARMAP2_RECSIZE: what the game starts each player with; NULL none */
	uint8_t stance[8], production[8], type[8];   /* +0x15a, +0x16a, +0x17a (each after a block header of 8 bytes): a player slot's stance (0 defensive, 1 reactive, 2 evasive, 3 aggressive: what its units start with, 0x427630), production and type (0 closed, 1 human, 2 computer, 3 either) */
	unsigned climate;
	const uint8_t *cells;          /* 1024 x 8 bytes */
	const uint8_t *squares;        /* 16384 x 6 bytes */
	const uint8_t *objects;        /* object list: u32 1, then (u32 size 644, data, u32 number) for each, then u32 0 */
	uint32_t objectsEnd;           /* bytes in the object list */
	int endX, endY;                /* the end marker, squares: 380 bytes before the file's end a block (4, 1) of two i16 (WARWIND2.EXE 0x47f180; 200 = none); -1 none */
	int startX, startY;            /* the start marker: the same 151 bytes before the end (0x47f470) */
	int bring;                     /* how many units of earlier maps may come to this one, 0-8: one byte 368 before the end, less 90 (0x4595c0) */
	const uint8_t *plan;           /* the build plan's targets (WARWIND2.EXE 0x47e720 reads it into 0x4cd1a0): a block (4, 1080) just after the object list, 36 x 30 int32, block j for side j % 4 + 1 and computer kind j / 4; NULL none */
	uint8_t forbid[4][27];         /* the last four blocks (0x47e620), a side each, of 27, 27, 24 and 25 bytes: not 0 = this map lets nobody make that thing (world.h has which byte is what) */
} Warmap2;

/* where a map's player records are (12 x WARMAP2_RECSIZE, players 1-12), or NULL */
uint8_t *warmap2Records(const uint8_t *d, uint32_t size);

/* One placed object: a 644-byte record. Offsets are u16 unless noted. */
typedef struct {
	unsigned slot;                 /* its number, the u32 after its data: the squares it stands on name it */
	unsigned type;                 /* +4 subtype */
	unsigned cls;                  /* +8 1 unit, 2 vehicle, 3 building, 4, 6 ground feature, 7 marker */
	unsigned frame;                /* +12 */
	unsigned owner;                /* +78 byte: player 1-8, 11 neutral (villages, creatures), 0 none */
	unsigned x, y;                 /* +82, +84 in squares (24 pixels) */
	unsigned entry, archive;       /* +86 sprite entry, +88 0x8000 | archive number */
	unsigned hp;                   /* +206 */
	const uint8_t *rec;
} Warmap2Object;
#define WARMAP2_OBJSIZE 644
/* Iterate: pass *pos = 0 first; returns 1 and fills o while there are objects. */
int warmap2NextObject(const Warmap2 *m, uint32_t *pos, Warmap2Object *o);

/* Cell: u16 frame, u16 set (0-2, plus 3 * climate = RES.008 entry), u16 0, u16 15. */
static inline void warmap2Cell(const Warmap2 *m, int x, int y, unsigned *frame, unsigned *set)
{
	const uint8_t *p = m->cells + 8 * (y * WARMAP2_W + x);
	*frame = (unsigned)(p[0] | p[1] << 8);
	*set = (unsigned)(p[2] | p[3] << 8);
}

/* Square: u16 object slot standing on it (0 = none), u16 feature frame (a plant, rock or creek
 * piece in RES.008 entry 6 + climate; WARMAP2_NOFEATURE = none), u16 0. */
#define WARMAP2_NOFEATURE 370
static inline unsigned warmap2SquareFeature(const Warmap2 *m, int x, int y)
{
	const uint8_t *p = m->squares + 6 * (y * WARMAP2_GW + x);
	return (unsigned)(p[2] | p[3] << 8);
}
#define WARMAP2_FEATURES 6             /* RES.008 entry of the dirt feature set; + climate */

int warmap2Is(const uint8_t *data, uint32_t size);                 /* 1 if a WW2 layout */
int warmap2Parse(Warmap2 *m, const uint8_t *data, uint32_t size);  /* 0 on success */
#endif
