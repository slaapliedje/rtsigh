/* War Wind II's data tables inside WARWIND2.EXE (docs/formats.md, "War Wind II's tables"): plain
 * data, found by searching the program's data for the prices and hit points its help gives.
 * Only the GOG build's layout is known. */
#ifndef WW2EXE_H
#define WW2EXE_H
#include <stddef.h>
#include <stdint.h>

#define WW2_UNIT_TYPES     104             /* the maps' unit and vehicle types: RES.000 name 247 + type */
#define WW2_BUILDING_TYPES 45              /* RES.000 name 613 + type */
#define WW2_SKILLS 12

/* How a unit moves, bits of Ww2Unit.move. */
enum { WW2_MOVE_NORMAL = 1, WW2_MOVE_ROADSTER = 2, WW2_MOVE_OFFROAD = 4, WW2_MOVE_WATER = 8, WW2_MOVE_BURROW = 16,
       WW2_MOVE_HOVER = 32, WW2_MOVE_JUMP = 64, WW2_MOVE_FLY = 128 };

typedef struct {
	int cls;                               /* 1 a being, 2 a vehicle */
	int hp;
	int move;                              /* WW2_MOVE_ bits */
	int speed;                             /* 1 crawl, 3 slow, 4 medium/slow, 5 medium, 6 medium/fast, 7 fast (the help's words) */
	int closeMin, closeMax, closeShots;    /* damage at range 1 */
	int farMin, farMax, farShots;          /* and beyond it */
	int fireDelay;                         /* 14 rapid, 21 average, 32 slow, 47 very slow, 71 for what does not attack */
	int reaction;                          /* 1 fast, 2 slow (0 and 3 also occur) */
	int aim;                               /* -15 inaccurate, 0, 200 never misses */
	int range, rangeMin;
	int stealth, sight, armour, mana;
	int price, supplies, butanium;         /* resources; supplies and butanium to make it */
	int eats, burns;                       /* supplies and butanium it uses while it lives (+112, +116) */
	int from;                              /* the unit type it is trained or hired from, 0 none */
	unsigned special;                      /* one bit a type that has to be researched first, 0 none */
	unsigned trainer;                      /* bits: the buildings a player needs one of to make it (sim.c, needs2) */
	int carry;
	int stance;                        /* the stance a new unit starts with (16 bits at +180): 0 aggressive, 1 defensive, 2 reactive, 3 evasive */
	int attack;                            /* the kind of attack: 9 hand-to-hand, 0 ballistic, 2 shotgun, 3 and 12 lob, 4 and 7 missile, 8 flame, 10 freeze, 11 laser, 13 none */
	int size;                              /* squares a side: 1 or 2 */
	unsigned flags;                        /* 0x20000 a humanoid (10 % harder to hit), 0x40000 a machine, 0x10000000 a creature; the rest not understood */
	int skill[WW2_SKILLS];                 /* -1 none: 0 animal handling, 1 bomb planting, 2 building, 3 construction, 4 destruction, 5 detection, 7 magic, 8 persuasion, 9 stealth */
} Ww2Unit;

typedef struct {
	int need[2];                           /* building types it is an upgrade of or needs, 0 none (as the table has them) */
	int kind;                              /* 0 a building units go into, 1 and 2 others (no door) */
	int hp;
	int doorX, doorY;                      /* the door's square inside the footprint (kind 0) */
	int w, h;                              /* footprint, squares */
	int price, supplies, butanium;         /* resources; supplies (asked for when the game is played with them) and butanium */
	int time;                              /* the game's steps its table of times gives it (720 to 1920; 0x4c609c) */
	unsigned research;                     /* bits: research the player needs for it (0x4cb920; not used yet) */
	int upgrade;                           /* the building type it is made into (House of Justice: Sanctuary), 0 none */
	int trains[3];                         /* unit types it trains, 0 none */
	int store;                             /* 1: loads are brought here (the town centres, the Silo and the Warehouse) */
	unsigned offers;                       /* bits: the research done here (+74; bit k is the game's research 0x68 + k, 21-27 spell levels) */
} Ww2Building;

#define WW2_TILE_FRAMES 39                 /* the most a terrain set has */
#define WW2_FEATURES    370
/* What the ground of a square is (WARWIND2.EXE 0x47c6e0): tile[set][frame * 16 + (y & 3) * 4 +
 * (x & 3)] for the 96-pixel terrain picture it lies in, 0 nothing passes, 1 land, 2 water; and
 * where that is not 0, a plant or rock on the square (a feature frame under 370) with
 * feature[frame] 0 blocks it. Returns as the others. */
int ww2ExeGround(const char *exe, unsigned char tile[3][WW2_TILE_FRAMES * 16], unsigned char feature[WW2_FEATURES]);

/* dir/WARWIND2.EXE, however the folder spells it: 0 and the path, or -1. */
int ww2ExeFind(const char *dir, char *path, size_t n);
/* Both return 0, -1 if the file cannot be read, -2 if the records do not look right (another build). */
int ww2ExeUnits(const char *exe, Ww2Unit out[WW2_UNIT_TYPES]);
int ww2ExeBuildings(const char *exe, Ww2Building out[WW2_BUILDING_TYPES]);
/* The RES.001 entry of building type 0's picture for each terrain set (0x4c5f78); a type's is that + the type. */
int ww2ExeBuildingArt(const char *exe, unsigned art[4]);
/* The highest each of the ten skills goes by extended training (0x4c6378), for the game's five kinds of unit (sim.c, side5). */
int ww2ExeSkillMax(const char *exe, signed char max[5][WW2_SKILLS]);
/* The spells and inventions (0x4c9658, 31 records of 36 bytes, in the order of RES.000 strings
 * 12-42): level 1-6; self 1 done where the caster stands, 0 on a place it must come within range
 * of; the mana, the range in squares and the time in seconds (Will The Weak's in the game's
 * steps). spellN[kind][level - 1] and spellFirst[kind] (0x4c6378, words 12-18 of the five rows of
 * ww2ExeSkillMax): how many spells each level adds for that kind of unit, and the kind's first.
 * area (0x4b72a0): the 73 squares round a place that the area spells reach, as offsets. */
#define WW2_SPELLS 31
#define WW2_SPELL_AREA 73
typedef struct { int level, self, mana, range, time; } Ww2Spell;
/* The two routes single maps send a player's units along (0x4b7070: 14 squares each as pairs of
 * 16-bit numbers, -1 past the last; the first is map 28's, the second map 24's). */
#define WW2_ROUTE 14
int ww2ExeRoutes(const char *exe, short route[2][WW2_ROUTE][2]);
int ww2ExeSpells(const char *exe, Ww2Spell out[WW2_SPELLS], unsigned char spellN[5][6], unsigned char spellFirst[5], signed char area[WW2_SPELL_AREA][2]);
/* The unit type each of the first sixteen researches is for (0x4c6570): where a map forbids the
 * type, the research is not offered either. */
int ww2ExeResearchUnit(const char *exe, unsigned char type[16]);
/* What a builder's list offers, in the list's order (0x4c6920): 11 for the first side, then 12, 13
 * and 16; a building type, or from 45 up 45 + a unit type (a vehicle or machine). The list's place is
 * also the picture's frame in RES.001 entry 690 and RES.000 string 130 + place. */
#define WW2_BUILD_LIST 52
#define WW2_LIST_UNITS 45                  /* a list number from here up is this plus a unit type (the first 45 are the building types) */
enum { WW2_TECHIE = 62, WW2_BIODROID = 64, WW2_SKIFF = 79, WW2_STINGRAY = 60 };
/* What a builder lays on the ground, by its place in the list (0x4c69f0): 0 road, 1 barricade,
 * 2 electric fence, 3 bridge, 4 control bridge, 5 trip mine, 6 remote mine, 7 security alarm,
 * 8 chemical bomb. ask: the resources the list wants the player to have (0x4c3d08); price,
 * butanium and time (the game's steps, from its table of times): what the order takes, from the
 * record the order's code names (0x42fc60: the trip mine's is the bomb's, 0x4c4400). */
#define WW2_LAID 9
/* The frame of a wall piece by its neighbours (0x4c4500: 32 numbers by the bits 1 south, 2 east,
 * 4 itself, 8 west, 16 north; added to 256 for a barricade, 274 for a fence) and of a road piece
 * by the sides a road lies on (0x4c4580: 16 numbers by the bits 1 north, 2 east, 4 south, 8 west
 * of it, 15 the road itself; a Human road's frames, a Yavaunian road's are 21 less). */
int ww2ExePieces(const char *exe, int wall[32], int road[16]);
typedef struct { int ask, price, butanium, time; } Ww2Laid;
int ww2ExeLaid(const char *exe, Ww2Laid out[WW2_LAID]);
int ww2ExeBuildList(const char *exe, int list[WW2_BUILD_LIST]);
/* What the order to make a machine pays (0x431340: records of 20 bytes by unit type at 0x4c3ce8,
 * resources, supplies, butanium), for the 19 unit types in the build list (the list's number less
 * 45); price 0 for every other type. Not always the unit table's price: the list asks by that one. */
typedef struct { int price, supplies, butanium; } Ww2Make;
int ww2ExeMakes(const char *exe, Ww2Make out[WW2_UNIT_TYPES]);
/* The campaigns (0x4c617c, 0x4b3eb0, 0x4b3a90): level[c][m] is the map of campaign c's mission m,
 * 1-48 (LEVELS.DAT slot + 1); goal[level - 1] is that map's record of what wins it, and alt[0..3]
 * a second record for levels 5, 10, 42 and 44, which are also won that way (victory.h reads them). */
#define WW2_LEVELS    48
#define WW2_GOAL_SIZE 263
int ww2ExeCampaign(const char *exe, int level[4][12], unsigned char goal[WW2_LEVELS][WW2_GOAL_SIZE], unsigned char alt[4][WW2_GOAL_SIZE]);
/* The computer players' tables (docs/formats.md, "The computer players"): the 160 steps of the
 * build plan (0x4cc7a0: f0, kind 1 unit / 2 machine / 3 building / 0 other, type, wanted bit),
 * which wanted bit means which step for each side (0x4c9b20 + 0x80 * (side - 1); 0x4c9d20 for the
 * extended trainings), the two masks of building bits and unit bits (0x4ca59c, 0x4ca5ac), each
 * side's first and last step (0x4cf08c, 0x4cf09c), what a building needs before it is wanted
 * (0x4cb920), the table of steps that wait on a step (0x4cdefc, 30 x 30 a side), the building a
 * unit type is trained in (0x4cbd70), the research and buildings a unit type needs (unit table +0x18,
 * +0x1c) and the square a trainee walks to, from a building's corner (building table +8, +0xa). */
#define WW2_AI_STEPS 160
typedef struct {
	uint8_t f0[WW2_AI_STEPS], kind[WW2_AI_STEPS], type[WW2_AI_STEPS];
	uint32_t bit[WW2_AI_STEPS];
	int16_t bitStep[5][32];            /* [0] the extended trainings' bits, [side] that side's */
	uint32_t maskA[5], maskB[5];
	uint8_t first[5], last[5];
	uint32_t needs[40];                /* a building's wants: bits (docs) */
	uint8_t dep[150][30];              /* row side * 30 + step - first: column i = step first + i waits on it */
	int8_t trainAt[WW2_UNIT_TYPES];    /* -1 none */
	uint32_t research[WW2_UNIT_TYPES], buildings[WW2_UNIT_TYPES];
	int16_t door[40][2];
} Ww2AiTables;
int ww2ExeAi(const char *exe, Ww2AiTables *t);
#endif
