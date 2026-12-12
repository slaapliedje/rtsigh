/* A level map as bytes to change and save: the editor's side of warmap.h (War Wind) and
 * warmap2.h (War Wind II). The map keeps every byte of the file it came from; an edit changes
 * only the bytes it is about, so whatever is not understood yet (most of a War Wind II object's
 * 644 bytes, War Wind's per-unit records) stays as the game wrote it. A map saved with no change
 * is the same file, byte for byte (tests/leveltest.c checks all 149 maps of both games).
 *
 * New objects are copies of an object of the same kind from some map (a template): its record,
 * its side record (War Wind) and the squares it covers, moved to the new place. That is ours: a
 * new object is then as complete as the ones the games' own editors wrote. */
#ifndef LEVEL_INCLUDED
#define LEVEL_INCLUDED
#include <stdint.h>

typedef struct {
	uint8_t *data;
	uint32_t size, cap;
	int game;                          /* 1 War Wind, 2 War Wind II */
	int gw, gh;                        /* squares */
	int cw, ch;                        /* cells */
	/* War Wind: where each of the nine blocks' records start, their size and count */
	uint32_t blk[9], bsize[9], bcount[9];
	/* War Wind II: the cells, the squares, and the object list (the u32 before the first size) */
	uint32_t cells, squares, list;
} Level;

#define LEVEL_FOOT 64                  /* squares an object may cover */
typedef struct {
	int game, cls, type;               /* class as the file has it (War Wind: +1; War Wind II: +8) */
	uint8_t rec[644]; uint32_t recSize;
	uint8_t side[40]; uint32_t sideSize; int sideBlock;   /* War Wind: the record in block 5, 6 or 7 naming it; sideBlock 0 none */
	int8_t foot[LEVEL_FOOT][2]; int nFoot;   /* the squares it covers, from its x, y */
} LevelTemplate;

int  levelOpen(Level *l, const uint8_t *data, uint32_t size);   /* copies; 0, -1 not a map */
void levelFree(Level *l);
int  levelSave(const Level *l, const char *path);              /* 0, -1 */

/* Cells. War Wind: the u16 (warmap.h: transition, frame, base tile). War Wind II: frame and set,
 * the set as the file has it (0-2). */
unsigned levelCell(const Level *l, int x, int y);
void     levelSetCell(Level *l, int x, int y, unsigned v);
void     levelCell2(const Level *l, int x, int y, unsigned *frame, unsigned *set);
void     levelSetCell2(Level *l, int x, int y, unsigned frame, unsigned set);

/* Squares. What the ground is: War Wind the type in bits 15-11 (plants 0-26, shore 29, water 30,
 * open 31); War Wind II the feature frame (WARMAP2_NOFEATURE none). And the object on it: War
 * Wind its slot, War Wind II its number, 0 none. */
unsigned levelGround(const Level *l, int x, int y);
void     levelSetGround(Level *l, int x, int y, unsigned v);
unsigned levelSquareObject(const Level *l, int x, int y);

/* Objects, named by id: War Wind the slot in block 4 (1-2047), War Wind II the object's number.
 * levelNextObject walks them: pass *pos = 0 first; it returns the next id, 0 at the end. */
unsigned levelNextObject(const Level *l, uint32_t *pos);
uint8_t *levelObject(const Level *l, unsigned id);             /* its record, NULL none */
int      levelObjectXY(const Level *l, unsigned id, int *x, int *y, int *cls, int *type);
/* id as a template: 0, -1 none */
int      levelTemplate(const Level *l, unsigned id, LevelTemplate *t);
/* A copy of t standing at x, y (its top-left square), for owner as the file stores it. Squares
 * already holding an object are left to it. Returns the new id, 0 when the map has no room (War
 * Wind: 2047 objects; 255 units, 50 buildings, 100 vehicles) or t is of the other game. */
unsigned levelAddObject(Level *l, const LevelTemplate *t, int x, int y, unsigned owner);
/* Takes it off the map: its record, its side record, the squares naming it, and (War Wind II)
 * other objects' references to it (a vehicle's passengers, a mount's rider, a townsperson's
 * building). 0, -1 no such object. */
int      levelRemoveObject(Level *l, unsigned id);
#endif
