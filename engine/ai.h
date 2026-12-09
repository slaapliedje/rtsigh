/* The computer players. Our own design (the original's is not known): each one gathers, builds
 * its town in a fixed order by the same rules as a human player, hires, trains, researches,
 * defends its buildings and, if its stance is Active or Aggressive, sends waves at the nearest
 * enemy. It repairs its damaged buildings first, buys bio-upgrades in WW.EXE's order
 * (Resilience, Stealth, Vision, Speed, Strength; 0x499838), and its mages learn spells, heal the
 * hurt and blast enemies near them (not with Fiery Bolt where its own would burn). It orders its units only through the simulation's single-unit orders, so the human's
 * selection is never touched, and it is deterministic: the same game gives the same orders. */
#ifndef AI_H
#define AI_H
#include <stdint.h>
#include "sim.h"

#define AI_FERRIES 3
typedef struct {
	int on[9];                         /* players run by the computer */
	int race[9];
	int production[9];                 /* scenario: 0 balanced, 1 warriors, 2 stealth, 3 magic */
	int stance[9];                     /* scenario: 0 passive, 1 defensive, 2 active, 3 aggressive */
	uint32_t lastWave[9];
	int trained[9];                    /* trainings ordered, for balanced production */
	int researcher[9];                 /* 1 + the unit sent in to research, 0 none */
	uint8_t barren[9];                 /* per player: bit per role where the last unit found nothing to research */
	uint32_t barrenTick[9];
	int order[9][16], nOrder[9];       /* a build order of roles for a player instead of ours (tests' mission plans), nOrder 0 none */
	int holdAt[9], holdFighters[9];
	int hireRank[9];                   /* hire only recruits of this rank or higher (0: any; a plan's choice) */
	int maxUnits[9];                   /* hire no more once it has this many units (0: no limit; a plan's choice) */
	int noResearch[9];                 /* a plan does the research itself */
	int keep[9];                       /* 1 + a unit it leaves alone (a plan's), 0 none */
	int keepWorkers[9];                /* workers it keeps before training the rest into fighters (0: ours, 6) */    /* start no building past the holdAt-th while it has fewer than holdFighters fighters (0 off) */
	int upgrader[9];                   /* 1 + the unit sent into the technical facility for bio-upgrades, 0 none */
	uint8_t *wave;                     /* per unit: 1 = out attacking */
	uint16_t *region;                  /* per square: the piece of land it belongs to (1 up), 0 not walkable; worked out again now and then */
	uint32_t regionTick;               /* when; 0 never */
	struct { int unit, state, hx, hy; } ferry[9][AI_FERRIES];   /* its barges: 1 + the unit, FERRY_ state, the water square at its own shore */
	int landX[9], landY[9]; uint32_t landTick[9];   /* where its barges land: a water square at the enemy's land */
	int needAdv[9];                    /* it wants an advanced worker (to make a barge or drone) */
	int ferried[9], drones[9];         /* units landed, drones sent, for tests and reports */
	int capUnit;
	/* counts for tests and reports */
	int builds[9], hires[9], trains[9], researches[9], waves[9], upgrades[9], repairs[9], casts[9], learns[9];
} Ai;

/* Which players the computer runs: type[] from the scenario (2 computer, 3 either), or NULL for
 * every player but `human` that has units. production and stance may be NULL (balanced,
 * active). */
int  aiInit(Ai *ai, const Sim *s, int human, const int *type, const int *production, const int *stance);
void aiFree(Ai *ai);
void aiStep(Ai *ai, Sim *s);           /* call once per simulation step, before simStep */
void ai2Step(Ai *ai, Sim *s);          /* War Wind II's players (ai2.c); aiStep calls it */
#endif
