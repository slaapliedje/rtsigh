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

#define WORLD_NOTES 16
#define WORLD_NOTE_LEN 80
typedef struct { const D3grFrame *base, *edge; } WorldCell;

enum { GROUND_FOREST = 1, GROUND_ROCKROAD = 2, GROUND_PAVED = 4, GROUND_WATER = 8, GROUND_CRYSTAL = 16, GROUND_OFFWALL = 32, GROUND_MINE = 64, GROUND_BUTANIUM = 128 };   /* MINE: an armed land mine */

enum { THING_PLANT, THING_UNIT, THING_BUILDING, THING_VEHICLE, THING_BRIDGE, THING_WALL, THING_FEATURE, THING_GONE };   /* GONE: destroyed, not drawn */

typedef struct {
	int32_t x, y;                      /* top-left of the thing's square, in map pixels */
	const D3gr *set;                   /* its sprite set */
	uint16_t frame;
	uint8_t kind, type, owner;         /* owner: 0 nobody, 1 the player, 2-8 others */
	uint8_t mirror;                    /* draw the frame flipped left-right */
	uint8_t hidden;                    /* not drawn and not clickable (out of the player's sight) */
	uint8_t faint;                     /* drawn see-through (a Hidden unit the player has not found) */
	uint8_t corner;                    /* War Wind: 1-4, its stealth level shown as four coloured corners under it (view.h); 0 none */
	uint8_t unseen;                    /* not drawn, for the player's eyes only (an enemy's land mine); the simulation never reads it */
	uint8_t stance;                    /* War Wind II: a unit's stance as the map has it (sim.h, STANCE2_); read once, at the start */
	uint8_t must;                      /* War Wind II: the mission is lost when this unit dies */
	uint8_t sells;                     /* War Wind II: a trader (the 16-bit number at +486 of its record) */
	uint8_t note;                      /* War Wind II: 1 + its place in World.note (what it has to say), 0 none */
	uint8_t air;                       /* War Wind II: the map has it in the air (flag 0x200000 at +90); read once, at the start */
	uint8_t face;                      /* War Wind II: 1 + the way it faces on the map (+238: 0 north, on clockwise to 7), 0 not given */
	uint8_t met;                       /* War Wind: the player has had this building of another side in sight (until then it is not drawn: one put up on ground explored earlier); for the player's eyes only, not saved */
	uint8_t roofed;                    /* War Wind: drawn with its roof on whatever its frame (the player cannot see inside); for the player's eyes only */
	int16_t ox, oy;                    /* drawn this far right and down of where a sprite of its square is (War Wind II's ground pieces and plants) */
} Thing;

typedef struct {
	int cw, ch;                        /* size in cells */
	int gw, gh;                        /* size in squares */
	uint8_t *blocked;                  /* gw x gh: 1 where no unit may stand (water, buildings, walls) */
	uint8_t *ground;                   /* gw x gh: GROUND_* flags for speed */
	uint8_t *under;                    /* War Wind II, gw x gh: the land itself before bridges and walls (WORLD_UNDER_*); NULL in War Wind */
	uint16_t pieceEntry2;              /* War Wind II: the editor archive's entry with this map's walls and roads (6 + climate) */
	int32_t *plant;                    /* gw x gh: the plant thing on the square, -1 none */
	int pw, ph;                        /* size in pixels */
	WorldCell *cell;
	Thing *thing;                      /* fixed order: indexes into it stay valid */
	int nThing, capThing;              /* things made during play are added at the end */
	int *order;                        /* thing indexes back to front (worldSortDepth) */
	unsigned made;                     /* another number for every map loaded: what was kept about the last one is stale */
	int *building; int nBuilding;      /* the things made as buildings, by rising index (one may be gone since: look at its kind) */
	uint8_t palette[768];              /* 8-bit RGB */
	Res res[2];                        /* the game's RES.001, the editor's RES.005 */
	D3gr *set[2];                      /* parsed on first use, one per archive entry */
	uint8_t *parsed[2];
	uint8_t *mapFile;                  /* when the map came from a file of its own */
	Res mapArchive;                    /* when it came from a level archive */
	char title[64];
	int game;                          /* 1 War Wind, 2 War Wind II */
	long startResources[9];            /* War Wind II: what player 1-8 starts with, as the map's header has it */
	long startButanium[9], startInfluence[9], startSupplies[9];
	uint8_t slotStance[9], slotProduction[9], slotType[9];   /* War Wind II: the header's three bytes a player (warmap2.h); slotType all 0 on most campaign maps */
	int32_t plan2[36][30];             /* War Wind II: the map's build plan targets (warmap2.h), all 0 on most maps */
	uint16_t buildingArt;              /* War Wind II: the RES.001 entry of building type 0's picture on this terrain; + the type */
	char note[WORLD_NOTES][WORLD_NOTE_LEN + 1]; int nNote;   /* War Wind II: what units of the map have to say (Thing.note) */
	int32_t *carrier;                  /* War Wind II: for each thing, the thing (a vehicle or mount) the unit starts aboard, or the unit that starts with the item, -1 none; NULL in War Wind */
	D3grFrame *cut; int nCut;          /* War Wind II: its 96-pixel terrain pictures cut into the engine's cells */
	/* War Wind II: what this map lets nobody of a side make (the four arrays at its end; formats.md,
	 * "What a map lets a side make"): forbid2[side - 1][place] not 0. Which place is which unit or
	 * building type is in sim.c (simForbidden2, simBuildingForbidden2). */
	uint8_t forbid2[4][27];
	int markX, markY;                  /* the mission's designated location (block 8; War Wind II: the end marker), squares; -1 none */
	int startX, startY;                /* War Wind II: the start marker, where a mission's leader stands; -1 none */
	int bring2;                        /* War Wind II: how many kept units the map takes on its hero places, 0-8 */
	/* War Wind: a vehicle's hatch is lit in its owner's colour. For each vehicle set, the hatch's
	 * pixels in each picture (hole[frame]: a count, then that many offsets; NULL none) and the
	 * pictures repainted for owners 2-8, made when first drawn (own[frame][owner - 2]). */
	struct { const D3gr *set; uint16_t **hole; D3grFrame **own; } hatch[5]; int nHatch;
	uint8_t ownerCol[9];               /* War Wind: player 1-8's colour in the palette (RES.001 173's eight pictures), 0 not known */
	const D3gr *baseOf[8];             /* War Wind: the map's eight base terrain sets (block 0), NULL where it names none (the editor's pictures) */
} World;

/* dir: the War Wind folder (with Data/ and Editor/Data/). map: a path under Data/ such as
 * NETWORK/LEVEL50.LVL, or an archive and entry such as SCENARIO/LEVELS.DAT:0. 0 on success,
 * else err holds a message. */
int  worldLoadWW1(World *w, const char *dir, const char *map, char *err, int errlen);
/* The same from a War Wind II folder (DATA/ and WARWIND2.EXE): map is NETWORK/BADLANDS.LVL or
 * SCENARIO/LEVELS/LEVELS.DAT:12. Units and buildings keep the map's type numbers. */
int  worldLoadWW2(World *w, const char *dir, const char *map, char *err, int errlen);
int  worldIsWW2(const char *dir);      /* the folder is War Wind II's */
/* Whichever game the folder is. */
int  worldLoad(World *w, const char *dir, const char *map, char *err, int errlen);
/* The same from a map in memory (the editor's, as it is being changed); name is its title. */
int  worldLoadBytes(World *w, const char *dir, const char *name, const uint8_t *data, uint32_t size, char *err, int errlen);
typedef struct { const uint8_t *data; uint32_t size; } WorldGiven;
extern WorldGiven worldGiven;          /* set only while worldLoadBytes runs */
/* War Wind II things of kind THING_FEATURE, by type: a building's roof, a ground piece (wall,
 * pipe, dirt), and what is not understood yet (map classes 4 and 5). */
enum { WORLD_WW2_ROOF = 201, WORLD_WW2_GROUND = 202, WORLD_WW2_OTHER = 203, WORLD_WW2_ITEM = 204 };   /* ITEM: a thing to carry, its frame the kind (sim.h, ITEM2_); THING_GONE while carried */
/* War Wind II's walls and roads (map class 6): THING_WALL of these types, a frame of the map's
 * ground set (pieceEntry2) by its neighbours. A barricade's square is blocked; a fence's has
 * GROUND_OFFWALL, a road's (and its shoulders') GROUND_ROCKROAD. Bridges (map classes 4 and 5)
 * are THING_BRIDGE of type 4 or 5 over 2 x 2 squares; a control bridge's frame says whether it
 * is out (1) or drawn in (0). */
enum { WW2_BARRICADE = 29, WW2_FENCE = 30, WW2_ROAD_HUMAN = 31, WW2_ROAD_YAVAUN = 32, WW2_BRIDGE = 4, WW2_CONTROL = 5 };
enum { WORLD_UNDER_WATER = 1, WORLD_UNDER_BLOCKED = 2, WORLD_UNDER_BRIDGE = 4 };   /* BRIDGE: the ground lets a bridge piece lie here (0x47cbe0) */
enum { WW2_TRIP = 16, WW2_REMOTE = 17, WW2_ALARM = 18, WW2_ALARM_RINGS = 29 };   /* War Wind II's set objects (map class 6): THING_WALL of these types, drawn from RES.001 entry 846 with the type as the frame; a ringing alarm shows frame 29 */
#define WW2_WALL 29                    /* War Wind II's ground piece (map class 6) that nothing walks through: the defensive wall; 30 is the offensive wall, 31 and 32 the two roads */
#define WW2_TREES 9                    /* feature frames 0-8 are the trees a load is cut from (WARWIND2.EXE 0x408c90) */
#define WW2_STUMP 25                   /* and 25-27 the stumps they leave */
#define WW2_BUTANIUM0 252              /* square features 252-255: butanium in the ground */
#define WW2_BUTANIUM1 255
#define WW2_MOUNT 24                    /* War Wind II's unit type for a mount with its rider (the rider is a unit of its own on the same square) */
#define WORLD_WW2_UNITSETS 7           /* RES.001: unit type t is entry 7 + t */
void worldFree(World *w);
/* A map named by its full path (a map of the player's own, kept outside the game's folders):
 * "/...", "\\..." or "C:\..." / "C:/...". Anything else is under the game's data folder. */
static inline int worldMapIsPath(const char *m)
{
	return m[0] == '/' || m[0] == '\\' || (((m[0] | 32) >= 'a' && (m[0] | 32) <= 'z') && m[1] == ':' && (m[2] == '/' || m[2] == '\\'));
}
const D3gr *worldSet(World *w, int archive, unsigned entry);   /* archive 0 game, 1 editor */
/* Scenario games only (WW.EXE, as a map loads in a network game): each unit and building of
 * players 1-8 becomes its owner's race's own. A unit's type becomes race x 10 + 11 + its group
 * (the unit table's byte +0) for the ranks, 67 + race for group 13 (Jump Troop, Colossus,
 * Grenadier, Elemental: one per race); groups 11 and 12 stay. A building becomes race x 6 + its
 * role. race[p] is 0-3 as the scenario file sets it; any other value takes the race of p's leader
 * on the map, and a player without one is left alone. Returns 0, -1 if WW.EXE's tables can't be read. */
int worldRaceSwap(World *w, const char *exe, const int race[9]);
/* A closed slot: the player's units, buildings and vehicles are not on the map (WW.EXE, seen).
 * Before simInit. */
void worldDropPlayer(World *w, const char *exe, int player);
void worldHatch(World *w, const D3gr *set, int frame, const uint16_t *off, int n);   /* these pixels of the picture are its hatch */
const D3grFrame *worldOwnFrame(const World *w, const Thing *t, int frame);            /* the picture to draw for this thing: its owner's, where it has a hatch */
const D3gr *worldItemSet(World *w);   /* War Wind: the pictures of items lying on the ground */
void worldSortDepth(World *w);         /* re-sorts order after things moved; cheap when few did */
/* A thing made during play (a building going up): its index, or -1 when there is no room. x, y in
 * squares. */
int  worldAddThing(World *w, int x, int y, int kind, unsigned type, unsigned owner, const D3gr *set, unsigned frame);
/* The sprite set unit type `type` is drawn with (from WW.EXE's unit table, as measured). */
const D3gr *worldUnitSet(World *w, unsigned type);
#define WORLD_SPARE 512                /* room for things made during play */
/* Each thing made as a building, in the order of their indexes: for the many searches that
 * would otherwise walk every plant on the map. i is the thing's index; the body tests what it needs. */
#define EACH_BUILDING(w, i) for (int i##_n = 0; i##_n < (w)->nBuilding && ((i) = (w)->building[i##_n], 1); i##_n++)
void worldIndexBuildings(World *w);    /* after things were sorted or their kinds rewritten (a saved game) */
#endif
