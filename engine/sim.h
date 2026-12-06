/* The game simulation: units with stats, orders and movement on the 24-pixel square grid. Integer
 * arithmetic only, advanced in fixed steps (SIM_HZ a second), so the same orders give the same
 * game on every machine: needed for replays and network play. */
#ifndef SIM_H
#define SIM_H
#include <stdint.h>
#include "world.h"

#define SIM_HZ 30
#define SIM_MAXPATH 512

typedef struct {
	uint16_t hp;
	uint8_t group;                     /* 1-10 place in its race's block, 11 creature, 12 hero, 13 summoned */
	uint8_t speed, armour, melee, ranged, delay, range, sight, mana;
	uint16_t price;
	uint8_t known;                     /* 1 when read from the game's tables */
} UnitStats;

typedef struct {
	int thing;                         /* its entry in World.thing (for drawing) */
	uint8_t type, owner, selected;
	uint16_t hp;
	int32_t x, y;                      /* top-left of its square, map pixels << 8 */
	int16_t path[SIM_MAXPATH][2];      /* squares still to walk, last one first */
	int npath;
	int16_t sx, sy;                    /* the square it holds: stands on, or is stepping out of */
	int16_t nx, ny;                    /* the square it is stepping into and holds too; nx < 0 = none */
	uint8_t swims;                     /* starts in water (Foul Fess): water is its ground, land blocks it */
	uint8_t wait;                      /* steps spent waiting for a square another unit holds */
	uint8_t facing;                    /* 0 N, 1 NE ... 7 NW */
	uint8_t animates;                  /* its sprite set has the walk layout below */
	int32_t walked;                    /* map pixels << 8 walked, for the walk cycle */
	uint8_t state;                     /* UNIT_ALIVE, UNIT_DYING, UNIT_DEAD */
	uint16_t target;                   /* 1 + the unit it attacks, 0 = none */
	int16_t tgx, tgy;                  /* the target's square when the path to it was made */
	uint16_t cool;                     /* steps until it may strike again */
	uint8_t swing;                     /* steps into the attack it is making, 0 = none */
	uint8_t repath;                    /* steps until it may look for a way to its target again */
	uint16_t dead;                     /* steps since it fell */
	uint8_t dormant;                   /* 1: a creature lying low (weed bud, rock pile) until woken */
	uint8_t waking;                    /* steps into getting up, 0 = not */
} Unit;

enum { UNIT_ALIVE, UNIT_DYING, UNIT_DEAD };

/* A ranged attack in flight, and the sparks it leaves behind (seen in the game: the Shaman's bolt
 * is frame 0 of RES.001 set 269, its trail and the burst on the target frames 1-3). */
#define SIM_MAXSHOTS 128
#define SIM_MAXPUFFS 512
typedef struct {
	int32_t x, y;                      /* centre, map pixels << 8 */
	uint16_t from, to;                 /* 1 + shooter, 1 + target; to = 0: slot free */
	uint8_t age;                       /* steps in flight */
	uint16_t sprite;                   /* RES.001 entry of the bolt */
} Shot;
typedef struct {
	int16_t x, y;                      /* centre, map pixels */
	uint8_t age;                       /* steps since it was left; 0 = slot free */
	uint16_t sprite;
} Puff;

typedef struct {
	World *world;
	UnitStats stats[256];
	Unit *unit; int nUnit;
	uint16_t *occ;                     /* gw x gh: 1 + the unit holding the square, 0 = none */
	uint32_t tick;
	uint32_t rng;                      /* the game's own random numbers: same seed, same game */
	uint32_t waits, detours, stops;    /* counts, for tests */
	uint32_t hits, misses, deaths, shots;
	Shot shot[SIM_MAXSHOTS];
	Puff puff[SIM_MAXPUFFS];
} Sim;

#define SIM_PUFF_STEP 3                /* steps per spark frame (1, 2, 3), then it is gone */

/* Builds the units from the world's things and the passability grid. exe: the game's WW.EXE,
 * for the unit tables (may be NULL: then every unit gets placeholder stats). */
int  simInit(Sim *s, World *w, const char *exe);
void simFree(Sim *s);
void simStep(Sim *s);
/* Orders: move the selected units of player `owner` to square (sx, sy). */
void simOrderMove(Sim *s, int owner, int sx, int sy);
/* Orders: the selected units of player `owner` attack unit `target` (an index into unit[]). */
void simOrderAttack(Sim *s, int owner, int target);
/* Orders: the selected units of player `owner` stop (finishing the step under way). */
void simOrderStop(Sim *s, int owner);
int  simSpeedPerTick(const Sim *s, const Unit *u);   /* map pixels << 8 */
int  simHostile(const Sim *s, const Unit *a, const Unit *b);   /* may a attack b? */
int  simPuffFrame(const Puff *p);      /* frame of the spark set to draw */
#endif
