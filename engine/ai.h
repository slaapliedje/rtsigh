/* The computer players. Our own design (the original's is not known): each one gathers, builds
 * its town in a fixed order by the same rules as a human player, hires, trains, researches,
 * defends its buildings and, if its stance is Active or Aggressive, sends waves at the nearest
 * enemy. It repairs its damaged buildings first, buys bio-upgrades in WW.EXE's order
 * (Resilience, Stealth, Vision, Speed, Strength; 0x499838), and its mages learn spells, heal the
 * hurt and blast enemies near them (not with Fiery Bolt where its own would burn). It orders its units only through the simulation's single-unit orders, so the human's
 * selection is never touched, and it is deterministic: the same game gives the same orders. */
#ifndef AI_H
#define AI_H
#include <stddef.h>
#include <stdint.h>
#include "sim.h"

#define AI_FERRIES 3
/* War Wind II's computer players as WARWIND2.EXE runs them (ai2.c; docs/formats.md, "The computer
 * players"). kind: 0 its units only (with attacks, also its outings), 1 the creatures' routine
 * (player 0 in a campaign), 3-7 the build plan as well; 0xff no routine. */
#define AI2_STEPS 160
typedef struct {
	uint8_t kind[12], attacks[12];
	uint32_t want[9], wantR[9], wantS[9];   /* the plan's three sets of wanted bits (W, R, S in the docs) */
	uint16_t slot[9][AI2_STEPS];       /* 1 + the unit doing a step, 0 none */
	int32_t target[9][AI2_STEPS];      /* the map's plan numbers for the step */
	uint8_t dir[9];                    /* where its outings go from its leader, 0-7 */
	uint8_t fix;                       /* the game's slips put right (the option) */
	uint32_t steps, runs;              /* 1 + the game step it last ran for (16 a second, 0 never); how many times it has run */
	uint32_t rng;
	int hires[9], trains[9], builds[9], greaters[9], extends[9], outings[9], gifts[9], gathers[9], explores[9];
} Ai2;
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
	Ai2 two;                           /* War Wind II's (ai2.c) */
	/* counts for tests and reports */
	int builds[9], hires[9], trains[9], researches[9], waves[9], upgrades[9], repairs[9], casts[9], learns[9];
} Ai;

/* Which players the computer runs: type[] from the scenario (2 computer, 3 either), or NULL for
 * every player but `human` that has units. production and stance may be NULL (balanced,
 * active). */
int  aiInit(Ai *ai, const Sim *s, int human, const int *type, const int *production, const int *stance);
void aiFree(Ai *ai);
/* A person's player becomes the computer's in the middle of a game (ours; network play, when its
 * machine leaves): as aiInit and ai2Setup would have set it up for a computer slot on a map played
 * on its own, balanced and active. */
void aiTakeOver(Ai *ai, const Sim *s, int p);
void ai2TakeOver(Ai *ai, const Sim *s, int p);
void aiRegions(Ai *ai, const Sim *s);                /* the land in pieces one can walk between (again every 30 s) */
int aiRegionOf(const Ai *ai, const Sim *s, int x, int y);   /* that square's piece; 0 blocked or not known */   /* War Wind II's part; aiTakeOver calls it */
void aiStep(Ai *ai, Sim *s);           /* call once per simulation step, before simStep */
/* War Wind's own computer player as WW.EXE has it (ai1.c; docs/computer-ww1.md), for the players
 * it is set on; aiStep runs it in place of ours. Not finished: see ai1.c. Its state goes in saves as a chunk of its own (ai1State*). */
void ai1Set(int p, int on);
int  ai1On(int p);
int  ai1Load(const char *exe);        /* its tables from WW.EXE (simInit calls it): 0 read */
int  ai1War(int p);                   /* at war (it knows where a person is and has more than 12 units) */
int  ai1Scouts(int p);                /* scouting parties sent, fighters sent at a person, for tests */
int  ai1Marches(int p);
int  ai1Knows(int p, int q);
int  ai1Casts(int p);                 /* spells its casters have cast, for tests */
int ai1LastCast(int p);
int  ai1Machines(int p);              /* war machines it ordered */
int  ai1Cries(int p);                 /* leader's commands given, times its leader backed off, for tests */
int  ai1Backs(int p);
int  ai1Lays(int p, int mine);        /* offensive walls (0) and land mines (1) it had laid */
int  ai1Holds(const Sim *s, const Unit *u);   /* a unit of a side with an even Stance that takes no target by itself (unit flag 0x100, WW.EXE 0x477261) */
size_t ai1StateSize(int nUnit);       /* its state for a save: bytes (0: no player is run by it), written, read back (0 read) */
void ai1StateWrite(void *buf, int nUnit);
int  ai1StateRead(const void *buf, size_t n, int nUnit);
void ai1Step(Ai *ai, Sim *s, int p);
/* The goal players' choice (tests/plan2.h; ours, kept out of Ai so saves are unchanged): War
 * Wind II's computer helper sends none of player p's workers to a tree with an enemy fighter
 * within r squares; 0 (the default, games never set it) any tree. */
void ai2SafeGather(int p, int r);
void ai2Step(Ai *ai, Sim *s);          /* War Wind II's players (ai2.c); aiStep calls it */
/* War Wind II: give each player its routine as the game does when a map starts (0x422a80):
 * level 1-48 a campaign mission, 0 a map played on its own; fix 1 puts the game's slips right. */
void ai2Setup(Ai *ai, const Sim *s, int human, int level, int fix);
#endif
