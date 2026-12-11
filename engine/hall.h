/* The Hall of Heroes between campaign missions (WW.EXE's rules, docs/formats.md): eight slots
 * that keep units from mission to mission. After a won mission, those brought from the Hall come
 * back to their slots if they lived (as they are now) and leave them if they fell; the player may
 * add any other surviving unit the Hall takes, then choose up to the next mission's number of them
 * (a table in WW.EXE by race and mission), who come in on the map's hero places. */
#ifndef HALL_H
#define HALL_H
#include <stdint.h>
#include "sim.h"

#define HALL_SLOTS 8
#define HALL_CANDIDATES 256

typedef struct Hall {
	SimHero hero[HALL_SLOTS];
	uint8_t used[HALL_SLOTS], chosen[HALL_SLOTS];
	int sel;                           /* the slot picked for the next +, -1 none */
	int told;                          /* choosing: clicked once (the instructions go away) */
	/* the units of the mission just won that may go in, and which one is shown */
	SimHero cand[HALL_CANDIDATES];
	uint8_t candHp[HALL_CANDIDATES];   /* health in 0-104, the panel's bar */
	int ncand, cur;
	int limit[4][8];                   /* heroes allowed into each mission, by race (WW.EXE 0x4b74d0) */
	/* War Wind II (WARWIND2.EXE 0x45afe0, 0x45a600): what each of the side's leaders had when the
	 * last map was won, who may lead the map now loaded, and the one who does */
	SimHero lead[4]; uint8_t leadHas[4];
	uint8_t leadChoice[4], nLead, leadType;   /* leadType 0: the side's first */
} Hall;

void hallInit(Hall *h, const char *exe);            /* empty; reads the limits (0 if the table is missing) */
void hallAfterWin(Hall *h, const Sim *s, int owner);
int  hallAdd(Hall *h);                              /* the shown unit into the picked slot or the first free one; 0 done */
void hallNext(Hall *h, int step);                   /* show the next (+1) or previous (-1) unit */
int  hallChoose(Hall *h, int slot, int limit);      /* toggles a slot for the next mission; 0 done, -1 at the limit or empty */
int  hallChosen(const Hall *h, SimHero *out, uint8_t *slot);   /* the chosen heroes in slot order */
int  hallCount(const Hall *h);                      /* slots in use */

/* War Wind II keeps units the same way (WARWIND2.EXE 0x459170, 0x45b470, 0x459900), with these
 * differences: a unit taken along leaves its slot for good, and if it lives is one of the next
 * win's units like any other; the number a map takes is a byte of the map (World.bring2); and the
 * side's leaders are kept apart, each with its trainings and things, one of them leading a map. */
void hallInit2(Hall *h);                            /* empty: a campaign's first map */
void hallAfterWin2(Hall *h, const Sim *s, int owner, int side);
void hallLeaders2(Hall *h, const Sim *s, int owner, int side);   /* who may lead the map just loaded (before its leader is made) */
/* The screen between maps: the unit shown into a Hall slot (one there is lost), a slot's unit into
 * one of the next map's places (chosen = place + 1), and a place's back into a slot (its own, an
 * empty one, or one whose unit is out in another place: they change slots). 0 done, -1 not. */
int  hallPut2(Hall *h, int slot);
int  hallToPlace2(Hall *h, int slot, int place, int places);
int  hallFromPlace2(Hall *h, int place, int slot);
int  hallPlaceOf2(const Hall *h, int place);        /* the slot whose unit is in the place, -1 none */
#endif
