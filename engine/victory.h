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
	int campaign; Goals goals;         /* a campaign mission: its goals instead of the rule */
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
/* Once a second or so; returns the state. */
void victoryWin(Victory *v, const Sim *s);   /* ends the game won (the original's campaign cheat) */
int  victoryStep(Victory *v, const Sim *s, int human);
#endif
