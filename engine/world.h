/* The world the engine runs: terrain and the things on it, in the engine's own terms. For now it
 * is filled straight from the original War Wind files (world_ww1.c); the importer of milestone 3
 * will later write these in the engine's own formats instead. */
#ifndef WORLD_H
#define WORLD_H
#include <stdint.h>
#include "../src/res.h"
#include "../src/d3gr.h"

#define WORLD_TILE 48                  /* terrain cell, pixels */
#define WORLD_SQ   24                  /* square: the grid units stand on, pixels */
#define WORLD_ANCHOR_X 147             /* a sprite frame's x, y offsets are relative to this */
#define WORLD_ANCHOR_Y 88              /* point at the top-left of its square (measured in-game) */
#define WORLD_MIRROR_X 31              /* mirrored frame: x = square + 31 - (frame.x - 147 + w); measured, 30 seen once */

typedef struct { const D3grFrame *base, *edge; } WorldCell;

enum { GROUND_FOREST = 1, GROUND_ROCKROAD = 2, GROUND_PAVED = 4, GROUND_WATER = 8, GROUND_CRYSTAL = 16, GROUND_OFFWALL = 32 };

enum { THING_PLANT, THING_UNIT, THING_BUILDING, THING_VEHICLE, THING_BRIDGE, THING_WALL, THING_FEATURE, THING_GONE };   /* GONE: destroyed, not drawn */

typedef struct {
	int32_t x, y;                      /* top-left of the thing's square, in map pixels */
	const D3gr *set;                   /* its sprite set */
	uint16_t frame;
	uint8_t kind, type, owner;         /* owner: 0 nobody, 1 the player, 2-8 others */
	uint8_t mirror;                    /* draw the frame flipped left-right */
	uint8_t hidden;                    /* not drawn and not clickable (out of the player's sight) */
	uint8_t faint;                     /* drawn see-through (a Hidden unit the player has not found) */
} Thing;

typedef struct {
	int cw, ch;                        /* size in cells */
	int gw, gh;                        /* size in squares */
	uint8_t *blocked;                  /* gw x gh: 1 where no unit may stand (water, buildings, walls) */
	uint8_t *ground;                   /* gw x gh: GROUND_* flags for speed */
	int32_t *plant;                    /* gw x gh: the plant thing on the square, -1 none */
	int pw, ph;                        /* size in pixels */
	WorldCell *cell;
	Thing *thing;                      /* fixed order: indexes into it stay valid */
	int nThing, capThing;              /* things made during play are added at the end */
	int *order;                        /* thing indexes back to front (worldSortDepth) */
	uint8_t palette[768];              /* 8-bit RGB */
	Res res[2];                        /* the game's RES.001, the editor's RES.005 */
	D3gr *set[2];                      /* parsed on first use, one per archive entry */
	uint8_t *parsed[2];
	uint8_t *mapFile;                  /* when the map came from a file of its own */
	Res mapArchive;                    /* when it came from a level archive */
	char title[64];
	int markX, markY;                  /* the mission's designated location (block 8), squares; -1 none */
} World;

/* dir: the War Wind folder (with Data/ and Editor/Data/). map: a path under Data/ such as
 * NETWORK/LEVEL50.LVL, or an archive and entry such as SCENARIO/LEVELS.DAT:0. 0 on success,
 * else err holds a message. */
int  worldLoadWW1(World *w, const char *dir, const char *map, char *err, int errlen);
void worldFree(World *w);
const D3gr *worldSet(World *w, int archive, unsigned entry);   /* archive 0 game, 1 editor */
void worldSortDepth(World *w);         /* re-sorts order after things moved; cheap when few did */
/* A thing made during play (a building going up): its index, or -1 when there is no room. x, y in
 * squares. */
int  worldAddThing(World *w, int x, int y, int kind, unsigned type, unsigned owner, const D3gr *set, unsigned frame);
/* The sprite set unit type `type` is drawn with (from WW.EXE's unit table, as measured). */
const D3gr *worldUnitSet(World *w, unsigned type);
#define WORLD_SPARE 512                /* room for things made during play */
#endif
