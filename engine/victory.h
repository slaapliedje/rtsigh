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

/* A campaign mission's goals, our own reading of its objective text (RES.000; the game keeps
 * the checks in its code, docs/formats.md). All set goals must be met. */
typedef struct {
	int playable;                      /* 0: a goal the engine can't check yet (carrying, capturing, ...) */
	uint8_t destroyRaces;              /* bit per race: every enemy unit of the race destroyed */
	uint8_t leaderRaces;               /* bit per race: every enemy leader of the race destroyed */
	uint8_t build[6];                  /* finished buildings by role: Courthouse ... Arcanery */
	uint8_t trainRank, trainCount;     /* this many units of the rank in play */
	long collect;                      /* resources brought in */
	int reach;                         /* any own unit at the map's designated location (block 8) */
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
/* A campaign mission: slot 0-27 of LEVELS.DAT (race x 7 + mission). The human loses when its
 * leader dies (the briefings' hint) or it has no units. 0 if the slot's goals are known, also
 * when not all of them can be checked yet (goals.playable = 0). markX, markY: block 8. */
int  victoryCampaign(Victory *v, const Sim *s, int slot, int markX, int markY);
/* Once a second or so; returns the state. */
void victoryWin(Victory *v, const Sim *s);   /* ends the game won (the original's campaign cheat) */
int  victoryStep(Victory *v, const Sim *s, int human);
#endif
