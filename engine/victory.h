/* Winning and losing a scenario, by its victory rule (docs/formats.md: Victory in [General]) and
 * its alliances. A player is out when its leader is dead (rule 0, Destroy leaders; a player that
 * starts without a leader is out when all its units are), or when all its units are (rule 1,
 * Destroy all units). The human wins when every player not on its side that was in the game is
 * out, and loses when it is out, or, whatever the rule, when it has no units left. Not yet: rule
 * 2 (hunt items), 3 and 4 (exiting the map), the time limit of Rabbit games. Campaign maps have
 * no scenario file; Destroy all units stands in for their objectives until those are read. */
#ifndef VICTORY_H
#define VICTORY_H
#include <stdint.h>
#include "sim.h"

enum { VICTORY_LEADERS, VICTORY_ALLUNITS, VICTORY_HUNT, VICTORY_EXIT1, VICTORY_EXITANY };
enum { GAME_ON, GAME_WON, GAME_LOST };
#define VICTORY_GOAL2 263                /* a War Wind II goal record (WW2_GOAL_SIZE) */

/* A campaign mission's goals: the game's own objective record (WW.EXE, ww1ExeObjectives;
 * docs/formats.md "Campaign objectives"). All goals that are set must hold at once. */
typedef struct {
	int found;                         /* 0: no record (no WW.EXE table): the mission can only be lost */
	int playable;                      /* 0: a goal the engine can't check yet (items, vehicles) */
	int id;                            /* the game's mission number: LEVELS.DAT slot + 1 */
	long resources;                    /* at least this much in the courthouse */
	uint8_t build[6];                  /* finished buildings by role: Courthouse ... Arcanery */
	int race[3];                       /* every enemy unit of the race destroyed, -1 none */
	uint8_t rank[10];                  /* this many own units of each rank 1-10 */
	int killClass[3], killType[3];     /* these objects gone, whoever owns them; class -1 none */
	int reach;                         /* the leader within 2 squares of the designated location */
	int gatherKind, gatherType;        /* gatherCount objects of the kind (2 unit, 3 vehicle, 5/6 item) ... */
	int refClass, refType, useMark;    /* ... near an object of this class and type, or the location ... */
	int gatherCount, radius;           /* ... within `radius` squares; kind -1 none */
	int lossLimit;                     /* lost if more units than this are lost, -1 none */
	int edgeRace;                      /* units of this race must not escape over the map's edge, -1 none */
	int slaves;                        /* every enslaved unit (owner 9 or 10) freed */
	int keyType, keyWins;              /* a unit type whose death ends the mission (lost, or won if keyWins), -1 none */
	int keyPresent;                    /* how many of it there were at the start */
} Goals;

typedef struct {
	int rule;
	int campaign; Goals goals;         /* a campaign mission: its goals instead of the rule (2: War Wind II's, below) */
	int level2;                        /* War Wind II: the map, 1-48 (LEVELS.DAT slot + 1) */
	uint8_t goal2[VICTORY_GOAL2], alt2[VICTORY_GOAL2];   /* its record (ww2ExeCampaign) and the second way to win it */
	uint8_t found2, hasAlt2, playable2;                  /* playable2 0: a goal the engine cannot check yet */
	uint8_t end2;                      /* how it was won: 1 by the second record (maps 5, 42), or at map 44's first place */
	uint8_t side2[9];                  /* each player's side at the start, 1-4: its leader's (0 none) */
	int markX, markY;                  /* the designated location, -1 none */
	uint16_t side[9];                  /* bit p-1 set: player p is on this one's side (its own bit too) */
	uint8_t present[9];                /* had units at the start */
	uint8_t leader[9];                 /* had a leader at the start */
	uint8_t out[9];
	int state;                         /* GAME_ON, GAME_WON, GAME_LOST */
	uint32_t endTick;                  /* when it ended */
} Victory;

/* alliances: the scenario's [Alliances] masks (NULL or 0: on its own side only). */
void victoryInit(Victory *v, const Sim *s, int rule, const int *alliances);
/* A campaign mission: slot 0-27 of LEVELS.DAT (race x 7 + mission); record: its 42-byte
 * objective record, or NULL. The human loses when its leader dies or it has no units. markX,
 * markY: the designated location (block 8). */
void victoryCampaign(Victory *v, const Sim *s, int slot, int markX, int markY, const uint8_t *record);
/* A War Wind II campaign mission (WARWIND2.EXE 0x402260, 0x4012c0): level 1-48, its goal record
 * and, for the levels that have one, the second record (or NULL). The record, 263 bytes:
 *   +0    u32 resources to have
 *   +4    45 bytes: finished buildings to own, by type
 *   +49   4 bytes: races no enemy unit may be left of (0 Eaggra, 1 Shama'Li, 2 Tha'Roon, 3 Obblinox, 4 the rest; 255 none)
 *   +53   3 bytes: sides no enemy unit may be left of (1-4; 255 none)
 *   +56   104 bytes: own units to have, by type
 *   +160  3 x (class, type): no such object may be left, whoever owns it (class 255 none)
 *   +166  1: the leader within 2 squares of the end marker
 *   +167  10 x 9 bytes, things to bring: kind (1 unit, 2 vehicle, 3 building, 6 and 7 a thing carried; 255 none),
 *         type, i16 class and i16 type of an object to bring them to, how many, 1 = to the end marker instead, reach in squares
 *   +257  3 bytes: sides whose players (2-4) may have no building left (255 none)
 *   +260  1: no creature may be left      +261  not 255: nothing of player 10's may be left (all rescued)
 *   +262  the map's own number on maps 5, 42 and 44, whose two ways to win lead to different maps
 * The human loses when its leader dies, or a unit that has to live (Unit.must). */
void victoryCampaign2(Victory *v, const Sim *s, int level, int markX, int markY, const uint8_t *goal, const uint8_t *alt);
/* For tests and bots: which goal the last check found unmet ("" when all held). */
const char *victoryUnmet(void);
/* Once a second or so; returns the state. */
/* War Wind II: the map that follows a won one (WARWIND2.EXE 0x45fec0, 0x4657a0, 0x45f013): 1-48,
 * or 0 when the campaign is over. Some maps end in a question with two answers: with choice 0
 * the result is -1 and *ask the number of the question (RES.000 string 1728 + *ask, its answers
 * the two strings after it); call again with choice 1 or 2. */
int  victoryNext2(const Victory *v, const Sim *s, int choice, int *ask);
void victoryWin(Victory *v, const Sim *s);   /* ends the game won (the original's campaign cheat) */
int  victoryStep(Victory *v, const Sim *s, int human);
#endif
