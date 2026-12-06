#include "victory.h"
#include <stdlib.h>
#include <string.h>

static int units(const Sim *s, int p, int leaderOnly)
{
	int i, n = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != p || u->state != UNIT_ALIVE || u->recruit || s->stats[u->type].group == 11) continue;
		if (!leaderOnly || simRank(u->type) == 1) n++;
	}
	return n;
}

void victoryInit(Victory *v, const Sim *s, int rule, const int *alliances)
{
	int p;
	memset(v, 0, sizeof *v);
	v->rule = rule;
	for (p = 1; p <= 8; p++) {
		v->present[p] = units(s, p, 0) > 0;
		v->leader[p] = units(s, p, 1) > 0;
		v->side[p] = (uint16_t)((alliances ? alliances[p] : 0) | 1u << (p - 1));
	}
}

/* The 28 missions, race by race (Tha'Roon, Obblinox, Eaggra, Shama'Li), from their objectives. */
enum { TH = 1, OB = 2, EA = 4, SH = 8 };
#define B(ch, inn, home, war, tech, arc) .build = { ch, inn, home, war, tech, arc }
#define OK .playable = 1
static const Goals missions[28] = {
	/* Tha'Roon */
	{ OK, .destroyRaces = EA },                         /* slay all Eaggra (escapes cost prestige: not modelled) */
	{ OK, B(1, 1, 5, 0, 1, 0) },                        /* 5 Manors, Citadel, Grande Parlour, Laboratory */
	{ OK, .destroyRaces = SH },                         /* defeat all Shama'Li warriors */
	{ .leaderRaces = OB },                              /* the Obblinox leader, and capture the Rubble Fiend */
	{ OK, .destroyRaces = OB },                         /* defeat all Obblinox */
	{ .reach = 1 },                                     /* plant the bomb, escape to the location */
	{ OK, .destroyRaces = EA | SH },                    /* destroy all Eaggra and Shama'Li */
	/* Obblinox */
	{ OK, B(1, 1, 7, 1, 0, 0), .trainRank = 7, .trainCount = 2 },   /* 7 Dormitories, Stronghold, Mead Hall, Military Base; 2 Veterans */
	{ OK, .destroyRaces = EA },                         /* stop the Eaggra escaping south: destroy them all */
	{ OK, .destroyRaces = OB },                         /* all rebel Obblinox */
	{ .destroyRaces = SH },                             /* Shama'Li and creatures; fetch the document, lose at most 3 */
	{ .reach = 1 },                                     /* deliver supplies, assassinate the High Elder, escape */
	{ OK, .destroyRaces = EA },                         /* defeat all Eaggra */
	{ OK, .destroyRaces = TH },                         /* destroy all Tha'Roon */
	/* Eaggra */
	{ OK, .destroyRaces = OB | TH, B(1, 0, 5, 0, 1, 0) },   /* defeat Obblinox and Tha'Roon; 5 Greenhouses, Plant, Plantation */
	{ .reach = 1 },                                     /* capture 10 weapon crates and bring them back */
	{ OK, .collect = 10000 },                           /* collect 10,000R */
	{ .destroyRaces = OB },                             /* defeat the Obblinox and free the enslaved Eaggra */
	{ .reach = 1 },                                     /* the monument truck to the location */
	{ OK, .leaderRaces = OB },                          /* the three Obblinox leaders */
	{ OK, .destroyRaces = TH },                         /* destroy all Tha'Roon */
	/* Shama'Li */
	{ OK, .destroyRaces = TH },                         /* intercept and destroy the Tha'Roon */
	{ OK, .destroyRaces = OB },                         /* destroy all Obblinox */
	{ .reach = 1 },                                     /* escort Adonna to the location */
	{ .reach = 1 },                                     /* escort the Druid to the Sanctuary */
	{ OK, .reach = 1 },                                 /* find and enter the Dawning Place */
	{ 0 },                                              /* find the Tablets of Unification */
	{ .reach = 1 },                                     /* nine Gurus round the Place of the Dawn of Life */
};

static int raceOfType(int type) { return type >= 12 && type < 52 ? (type - 12) / 10 : -1; }

int victoryCampaign(Victory *v, const Sim *s, int slot, int markX, int markY)
{
	victoryInit(v, s, VICTORY_LEADERS, NULL);
	if (slot < 0 || slot >= 28) return -1;
	v->campaign = 1; v->goals = missions[slot];
	v->markX = markX; v->markY = markY;
	return 0;
}

static int goalsMet(const Victory *v, const Sim *s, int human)
{
	const Goals *g = &v->goals;
	int i, role, n[6] = { 0 }, rank = 0, reached = 0;
	if (!g->playable) return 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int r = raceOfType(u->type);
		if (u->state != UNIT_ALIVE || u->recruit || r < 0) continue;
		if (u->owner == human) {
			if (g->trainRank && simRank(u->type) == g->trainRank) rank++;
			if (g->reach && v->markX >= 0 && abs(u->sx - v->markX) <= 1 && abs(u->sy - v->markY) <= 1) reached = 1;
			continue;
		}
		if (g->destroyRaces >> r & 1) return 0;
		if ((g->leaderRaces >> r & 1) && simRank(u->type) == 1) return 0;
	}
	for (i = 0; i < s->world->nThing; i++) {
		const Thing *t = &s->world->thing[i];
		if (t->owner == human && t->kind == THING_BUILDING && t->type < 24 && simFinished(s, i)) n[t->type % 6]++;
	}
	for (role = 0; role < 6; role++) if (n[role] < g->build[role]) return 0;
	if (rank < g->trainCount) return 0;
	if (s->gathered[human] < g->collect) return 0;
	if (g->reach && !reached) return 0;
	return 1;
}

void victoryWin(Victory *v, const Sim *s)
{
	if (v->state == GAME_ON) { v->state = GAME_WON; v->endTick = s->tick; }
}

int victoryStep(Victory *v, const Sim *s, int human)
{
	int p, left = 0;
	if (v->state != GAME_ON) return v->state;
	if (v->campaign) {
		int leaders = 0, units = 0, i;
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (u->owner != human || u->state != UNIT_ALIVE || u->recruit || s->stats[u->type].group == 11) continue;
			units++; leaders += simRank(u->type) == 1;
		}
		if (!units || (v->leader[human] && !leaders)) v->state = GAME_LOST;
		else if (goalsMet(v, s, human)) v->state = GAME_WON;
		if (v->state != GAME_ON) v->endTick = s->tick;
		return v->state;
	}
	for (p = 1; p <= 8; p++) {
		if (!v->present[p] || v->out[p]) continue;
		if (!units(s, p, 0)) v->out[p] = 1;
		else if (v->rule == VICTORY_LEADERS && v->leader[p] && !units(s, p, 1)) v->out[p] = 1;
	}
	if (v->out[human] || !units(s, human, 0)) v->state = GAME_LOST;
	else if (v->rule == VICTORY_LEADERS || v->rule == VICTORY_ALLUNITS) {
		for (p = 1; p <= 8; p++)
			if (v->present[p] && !v->out[p] && !(v->side[human] >> (p - 1) & 1)) left++;
		if (!left) v->state = GAME_WON;
	}
	if (v->state != GAME_ON) v->endTick = s->tick;
	return v->state;
}
