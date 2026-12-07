/* Hand-written plans for single campaign missions (tests/sweep.c), played with the same orders a
 * person gives: the army moves together, attacks one target at a time (all on the nearest one),
 * waits to regroup, and leaves the leader back. One step at a time; a step returns 1 when done.
 * Missions without a plan here get the general goal player (tests/plan.h). Not part of the engine. */
#ifndef RTSIGH_PLANS_H
#define RTSIGH_PLANS_H
#include "plan.h"
#include <stdio.h>
#include <string.h>

typedef struct {
	int step;                  /* the step under way */
	uint32_t since;            /* when it started */
	int leader;                /* the leader's unit, -1 none */
	int ax, ay, n;             /* the army: its middle and size */
	int verbose;
	int noEconomy;             /* our computer player leaves the human's side alone (no building or spending) */
	int allIn;                 /* workers fight too */
	int order[16], nOrder;     /* our computer player's build order for the human's side (roles), 0 its own */
	int holdAt, holdFighters;  /* no building past the holdAt-th until it has holdFighters fighters */
	int keepWorkers;           /* workers kept before training the rest (0: its own) */
	int maxUnits;              /* hire no more past this many units (0: no limit) */
	int hireRank;              /* hire only recruits of this rank or higher (0: any) */
} MPlan;

static int mpAllIn;
static int mpUnit(const Sim *s, const Unit *u)
{
	return planFighter(s, u) || (mpAllIn && simAlive(u) && !u->recruit && !simIsVehicle(u->type) && s->stats[u->type].group == 2);
}

static void mpArmy(const Sim *s, MPlan *m, int p)
{
	int i, sx = 0, sy = 0;
	m->leader = -1; m->n = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != p || !simAlive(u) || u->recruit) continue;
		if (!simIsVehicle(u->type) && s->stats[u->type].group == 1) { if (m->leader < 0) m->leader = i; continue; }
		if (!mpUnit(s, u)) continue;
		sx += u->sx; sy += u->sy; m->n++;
	}
	m->ax = m->n ? sx / m->n : -1; m->ay = m->n ? sy / m->n : -1;
}

/* Every fighter of the army on target e (those already fighting someone else keep at it). */
static void mpFocus(Sim *s, int p, int e)
{
	int i;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (u->owner != p || !mpUnit(s, u)) continue;
		if (u->target && simAlive(&s->unit[u->target - 1])) continue;
		simUnitAttack(s, i, e);
	}
}

static void mpMove(Sim *s, int p, int x, int y)
{
	int i;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (u->owner == p && mpUnit(s, u) && planIdle(u) && planDist(u->sx, u->sy, x, y) > 2) simUnitMove(s, i, x, y);
	}
}

/* Defend: anything hostile within r of the leader or the army is attacked by all. 1 if there was. */
static int mpActive(const Sim *s, const Victory *v, const Unit *u) { (void)v; return !(u->sflags & SF_PASSIVE) || (u->target && s->unit[u->target - 1].owner != u->owner); }

static int mpDefend(Sim *s, MPlan *m, int p, int r)
{
	int e = -1;                                         /* units standing passive are left alone */
	if (m->leader >= 0) e = planFoe(s, p, s->unit[m->leader].sx, s->unit[m->leader].sy, r, mpActive, NULL);
	if (e < 0 && m->n) e = planFoe(s, p, m->ax, m->ay, r, mpActive, NULL);
	if (e < 0) return 0;
	mpFocus(s, p, e);
	return 1;
}

/* The army fights its way to the nearest target that `want` accepts, regrouping when strung out.
 * 1 when none is left. */
static int mpHunt(Sim *s, MPlan *m, int p, const Victory *v, int (*want)(const Sim *, const Victory *, const Unit *))
{
	int i, e, far = 0;
	if (mpDefend(s, m, p, 6)) return 0;
	e = planFoe(s, p, m->ax, m->ay, -1, want, v);
	if (e < 0) return 1;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner == p && mpUnit(s, u) && planDist(u->sx, u->sy, m->ax, m->ay) > 6) far++;
	}
	if (far * 3 > m->n) { mpMove(s, p, m->ax, m->ay); return 0; }   /* regroup */
	if (planDist(m->ax, m->ay, s->unit[e].sx, s->unit[e].sy) > 8) {  /* walk up as one */
		int dx = s->unit[e].sx - m->ax, dy = s->unit[e].sy - m->ay, d = planDist(0, 0, dx, dy);
		mpMove(s, p, m->ax + dx * 6 / d, m->ay + dy * 6 / d);
		return 0;
	}
	mpFocus(s, p, e);
	return 0;
}

/* The army walks up to unit `want` of sides 9-10 to win it over. 1 when it is ours or gone. */
static int mpWinOver(Sim *s, MPlan *m, int p, int unit)
{
	const Unit *w = &s->unit[unit];
	if (!simAlive(w) || w->owner == p) return 1;
	if (mpDefend(s, m, p, 6)) return 0;
	mpMove(s, p, w->sx, w->sy);
	return 0;
}

/* The army gathers within r of (x, y), quietly. 1 when four in five are there (or after 2 minutes). */
static inline int mpGather(Sim *s, MPlan *m, int p, int x, int y, int r)
{
	int i, in = 0;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (u->owner != p || !mpUnit(s, u)) continue;
		if (planDist(u->sx, u->sy, x, y) <= r) in++;
		else if (planIdle(u)) simUnitMove(s, i, x, y);
	}
	return in * 5 >= m->n * 4 || s->tick - m->since > 120u * SIM_HZ;
}

/* Keeps the leader at its start, or walks it back there. */
static void mpLeaderHome(Sim *s, MPlan *m, int hx, int hy)
{
	Unit *l;
	if (m->leader < 0) return;
	l = &s->unit[m->leader];
	if (planIdle(l) && planDist(l->sx, l->sy, hx, hy) > 2) simUnitMove(s, m->leader, hx, hy);
}

static int mpRace(const Sim *s, const Victory *v, const Unit *u) { (void)s; (void)v; return planRace(u->type) >= 0 && planHuntable(s, v, u); }

static int mpObblinox(const Sim *s, const Victory *v, const Unit *u) { (void)s; (void)v; return planRace(u->type) == 1; }
static inline int mpTharoonRace(const Sim *s, const Victory *v, const Unit *u) { (void)s; (void)v; return planRace(u->type) == 0; }
static int mpLoner(const Sim *s, const Victory *v, const Unit *u) { return !u->squad && mpRace(s, v, u); }

/* ---- Tha'Roon 1 (slot 0): wipe out the Shama'Li. No money; a leader and 8 units against about
 * 28, two groups hunting from the start, a squad of 14 at their village. ---- */
static int mpTharoon1(Sim *s, MPlan *m, const Victory *v, int p)
{
	static int hx = -1, hy;
	if (hx < 0 && m->leader >= 0) { hx = s->unit[m->leader].sx; hy = s->unit[m->leader].sy; }
	mpLeaderHome(s, m, hx, hy);
	switch (m->step) {
	case 0: mpDefend(s, m, p, 10); return s->tick - m->since > 90u * SIM_HZ;   /* the hunters come to us */
	case 1: return mpWinOver(s, m, p, 20);                                  /* the neutral at 49,87 */
	case 2: return mpWinOver(s, m, p, 24);                                  /* and the one at 5,110 */
	case 3: return mpHunt(s, m, p, v, mpLoner);                             /* those outside the village squad first */
	case 4: return mpHunt(s, m, p, v, mpRace);
	}
	return 0;
}

/* ---- Eaggra 1 (slot 14): six Obblinox stand passive among the Eaggra until the human spends or
 * hurts one; six neutral Eaggra about. Win the neutrals over, kill the Obblinox with everyone,
 * then build up. ---- */
static int mpEaggra1(Sim *s, MPlan *m, const Victory *v, int p)
{
	static int e = -1;
	int i;
	switch (m->step) {
	case 0: m->noEconomy = 1; m->allIn = 1; return s->tick - m->since > 10u * SIM_HZ;   /* the two neutrals by the leader join */
	case 1:                                             /* everyone on the Obblinox nearest the leader */
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (u->owner == 3 && simAlive(u) && m->leader >= 0 && (e < 0 || planDist(u->sx, u->sy, s->unit[m->leader].sx, s->unit[m->leader].sy) < planDist(s->unit[e].sx, s->unit[e].sy, s->unit[m->leader].sx, s->unit[m->leader].sy))) e = i;
		}
		mpFocus(s, p, e);
		return 1;
	case 2: if (mpHunt(s, m, p, v, mpObblinox)) { m->allIn = 0; return 1; } return 0;   /* and whoever comes */
	case 3: return mpWinOver(s, m, p, 16) && mpWinOver(s, m, p, 37);   /* the mission trains no fighters: the neutral Weeds are the army */
	case 4: {                                           /* build; the third building sends the Tha'Roon pairs: everyone fights them at home */
		static const int order[] = { 0, 4, 2, 2, 2, 2, 2 };   /* the mission forbids the Inn, war college and arcanery */
		memcpy(m->order, order, sizeof order); m->nOrder = 7;
		m->noEconomy = 0; m->allIn = 1;
		if (!mpDefend(s, m, p, 12)) planStep(s, v, p);
		return 0;
	}
	}
	return 0;
}

/* ---- Tha'Roon 2 (slot 1): build a Courthouse, an Inn, five homes and a technical facility. The
 * start is a pocket in the forest with no room for a Courthouse within 34 squares; everyone walks
 * to the valley 50 squares east (clear of the Shama'Li further on) and builds there. ---- */
static int mpTharoon2(Sim *s, MPlan *m, const Victory *v, int p)
{
	switch (m->step) {
	case 0: m->noEconomy = 1; m->allIn = 1;
		mpMove(s, p, 54, 20); mpLeaderHome(s, m, 54, 20);
		return m->leader >= 0 && planDist(s->unit[m->leader].sx, s->unit[m->leader].sy, 54, 20) <= 3;
	case 1: {                                           /* the Courthouse (deliveries need it), then mine for the Inn, two
	                                                       homes and two Rovers: the second building sends a Scout and an
	                                                       invisible Ranger from 173,8 */
		int i, done = 0;
		m->order[0] = 0; m->nOrder = 1; m->noEconomy = 0; m->allIn = 0;
		mpLeaderHome(s, m, 54, 20);
		for (i = 0; i < s->world->nThing; i++) done |= s->world->thing[i].owner == p && s->world->thing[i].type == 0 && simFinished(s, i);
		return done && s->resources[p] >= 1750 + 2 * 650 + 2 * 850;
	}
	case 2: {                                           /* the Inn, by hand, at the one place left in the valley */
		int i, w = -1;
		for (i = 0; i < SIM_MAXSITES; i++) if (s->site[i].owner == p && s->site[i].type == 1) return 1;
		for (i = 0; i < s->nUnit; i++)
			if (s->unit[i].owner == p && simAlive(&s->unit[i]) && s->stats[s->unit[i].type].group == 2 && (w < 0 || !s->unit[i].job)) w = i;
		if (w >= 0) simOrderBuild(s, p, w, 1, 49, 29);
		return 0;
	}
	case 3: {                                           /* two homes once the Inn stands; hire fighters; all but the workers fight */
		static const int order[] = { 0, 1, 2, 2 };
		int i, inn = 0;
		for (i = 0; i < s->world->nThing; i++) inn |= s->world->thing[i].owner == p && s->world->thing[i].type == 1 && simFinished(s, i);
		(void)order;
		m->order[0] = 0; m->order[1] = 1; m->nOrder = 2;     /* homes by hand, beside the Courthouse, so nobody works far off */
		if (inn) {
			static const int8_t at[2][2] = { { 51, 21 }, { 52, 14 } };
			int k, w = -1, have = 0;
			for (k = 0; k < SIM_MAXSITES; k++) have += s->site[k].owner == p && s->site[k].type == 2;
			for (k = 0; k < s->world->nThing; k++) have += s->world->thing[k].owner == p && s->world->thing[k].type == 2;
			for (k = 0; k < s->nUnit; k++)
				if (s->unit[k].owner == p && simAlive(&s->unit[k]) && s->stats[s->unit[k].type].group == 2 && !s->unit[k].job) w = k;
			if (have < 2 && w >= 0 && s->resources[p] >= 650) simOrderBuild(s, p, w, 2, at[have][0], at[have][1]);
		}
		m->hireRank = 4; m->allIn = 0;
		mpLeaderHome(s, m, 54, 20);
		if (!mpDefend(s, m, p, 12)) mpMove(s, p, 54, 20);   /* the Rovers stay with the leader and fight there, together */
		if (!inn) return 0;
		for (i = 0; i < s->nUnit; i++) if ((i == 8 || i == 13) && simAlive(&s->unit[i])) return 0;   /* the Scout and the Ranger */
		return 1;
	}
	case 4: {
		static const int order[] = { 0, 1, 2, 2, 2, 2, 2, 4 };   /* the human's 7th unit sends the squad from 42,98 too */
		memcpy(m->order, order, sizeof order); m->nOrder = 8;
		m->noEconomy = 0; m->allIn = 1; m->hireRank = 0;
		mpLeaderHome(s, m, 54, 20);
		if (!mpDefend(s, m, p, 10)) planStep(s, v, p);
		return 0;
	}
	}
	return 0;
}

/* ---- Obblinox 2 (slot 8): wipe out the Eaggra, with eleven fighters strung across the middle and
 * no economy. Eight groups of Scrubs walk from the top edge to the bottom on countdowns, across
 * the line; the army waits by the base at 90-125,142-165 (a Grenadier among them). Gather in the
 * middle, catch the Scrubs as they pass, then go at the base together. ---- */
static int mpObblinox2(Sim *s, MPlan *m, const Victory *v, int p)
{
	m->noEconomy = 1; m->allIn = 0;
	switch (m->step) {
	case 0: mpMove(s, p, 60, 100); mpLeaderHome(s, m, 60, 100);   /* together */
		if (mpDefend(s, m, p, 14)) return 0;
		return s->tick - m->since > 900u * SIM_HZ;
	case 1: {                                           /* draw them out: a Biker goes near the nearest, comes back, all fight at home */
		static int lure = -1;
		static uint32_t at;
		int i, e, hx = 60, hy = 100;
		mpLeaderHome(s, m, hx, hy);
		if (lure < 0 || !simAlive(&s->unit[lure]))
			for (at = 0, lure = -1, i = 0; i < s->nUnit; i++) if (s->unit[i].owner == p && simAlive(&s->unit[i]) && s->unit[i].type == 25) { lure = i; break; }
		for (i = 0; lure >= 0 && i < s->nUnit; i++)       /* whatever chases the Biker: everyone on it */
			if (simAlive(&s->unit[i]) && s->unit[i].owner != p && s->unit[i].target == lure + 1 && planDist(s->unit[i].sx, s->unit[i].sy, hx, hy) <= 30) {
				mpFocus(s, p, i);
				if (planDist(s->unit[lure].sx, s->unit[lure].sy, hx, hy) > 2) simUnitMove(s, lure, hx, hy);
				return 0;
			}
		if ((e = planFoe(s, p, hx, hy, 20, mpActive, NULL)) >= 0) {     /* something followed: everyone on it */
			mpFocus(s, p, e);
			return 0;
		}
		e = planFoe(s, p, hx, hy, -1, mpRace, v);
		if (e < 0) return 1;
		{                                               /* a target with few about it: the army goes */
			int near = 0;
			for (i = 0; i < s->nUnit; i++) {
				const Unit *o = &s->unit[i];
				near += i != e && simAlive(o) && o->owner == s->unit[e].owner && !o->recruit && planDist(o->sx, o->sy, s->unit[e].sx, s->unit[e].sy) <= 16;
			}
			if (lure < 0 || near <= 1) return mpHunt(s, m, p, v, mpRace);
		}
		if (lure >= 0 && planIdle(&s->unit[lure]) && planDist(s->unit[lure].sx, s->unit[lure].sy, hx, hy) <= 3) simUnitMove(s, lure, hx + 6, hy + 6);
		for (i = 0; i < s->nUnit; i++) {                 /* the rest wait at home */
			Unit *u = &s->unit[i];
			if (u->owner == p && i != lure && mpUnit(s, u) && planIdle(u) && planDist(u->sx, u->sy, hx, hy) > 3) simUnitMove(s, i, hx, hy);
		}
		{
			Unit *l = &s->unit[lure];
			const Unit *t = &s->unit[e];
			int d = planDist(l->sx, l->sy, t->sx, t->sy);
			int chased = 0;
			for (i = 0; i < s->nUnit; i++) chased |= simAlive(&s->unit[i]) && s->unit[i].target == lure + 1;
			if (l->hitBy || chased || (at && s->tick - at > 4u * SIM_HZ)) {   /* hit, or waited there long enough: back home */
				at = 0;
				l->hitBy = 0;
				if (planDist(l->sx, l->sy, hx + 6, hy + 6) > 1) simUnitMove(s, lure, hx + 6, hy + 6);   /* its own spot, clear of the others */
			} else if (!at && d > 6 && planIdle(l)) {      /* set off towards it */
				simUnitMove(s, lure, t->sx, t->sy);
			} else if (!at && d <= 6) { simUnitMove(s, lure, l->sx, l->sy); at = s->tick; }   /* close enough: stop and be seen */
		}
		return 0;
	}
	}
	return 0;
}

/* ---- Obblinox 1 (slot 7): a Courthouse, an Inn, seven homes and two rank-7 units. A Shama'Li
 * squad of five sets off at once (the script's "the human has 5 units"); meet it with everyone,
 * then build in the goal's order with a Military Base for the Veterans. ---- */
static int mpSquadOf(const Sim *s, const Victory *v, const Unit *u) { (void)s; (void)v; return u->owner == 4 && u->squad; }
static int mpObblinox1(Sim *s, MPlan *m, const Victory *v, int p)
{
	switch (m->step) {
	case 0: m->noEconomy = 1; m->allIn = 1;            /* the squad, when it comes */
		if (planFoe(s, p, m->ax, m->ay, -1, mpSquadOf, v) < 0) return 1;
		mpDefend(s, m, p, 12);
		return s->tick - m->since > 240u * SIM_HZ;
	case 1: {                                           /* then the neighbourhood: Shama'Li within 25 squares, creatures next to the leader */
		int i, e = -1, lx = m->leader >= 0 ? s->unit[m->leader].sx : m->ax, ly = m->leader >= 0 ? s->unit[m->leader].sy : m->ay;
		for (i = 0; i < s->nUnit && e < 0; i++) {
			const Unit *u = &s->unit[i];
			if (!simAlive(u) || u->recruit) continue;
			if ((u->owner == 4 && planDist(u->sx, u->sy, lx, ly) <= 25) || (u->owner == 0 && planDist(u->sx, u->sy, lx, ly) <= 5 && s->stats[u->type].melee)) e = i;
		}
		if (e < 0) return 1;
		if (!mpDefend(s, m, p, 6)) mpFocus(s, p, e);
		return 0;
	}
	case 2: {
		static const int order[] = { 0, 1, 2, 3, 2, 2, 2, 2, 2, 2 };
		memcpy(m->order, order, sizeof order); m->nOrder = 10; m->keepWorkers = 4;
		m->noEconomy = 0; m->allIn = 1;
		if (!mpDefend(s, m, p, 12)) planStep(s, v, p);
		return 0;
	}
	}
	return 0;
}

/* The experiment done in the original (docs/observing.md): wait, then everyone attacks the
 * Obblinox nearest the leader, and fights whoever comes. */
static int mpEaggra1Test(Sim *s, MPlan *m, const Victory *v, int p)
{
	static int e = -1;
	int i;
	m->noEconomy = 1; m->allIn = 1;
	switch (m->step) {
	case 0: return s->tick - m->since > 10u * SIM_HZ;
	case 1:
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (u->owner == 3 && simAlive(u) && m->leader >= 0 && (e < 0 || planDist(u->sx, u->sy, s->unit[m->leader].sx, s->unit[m->leader].sy) < planDist(s->unit[e].sx, s->unit[e].sy, s->unit[m->leader].sx, s->unit[m->leader].sy))) e = i;
		}
		for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == p && simAlive(&s->unit[i]) && !s->unit[i].recruit) simUnitAttack(s, i, e);
		return 1;
	case 2: mpDefend(s, m, p, 12);
		if (s->tick - m->since == 90u * SIM_HZ) {
			int mine = 0, ob = 0;
			for (i = 0; i < s->nUnit; i++) { mine += s->unit[i].owner == p && simAlive(&s->unit[i]); ob += s->unit[i].owner == 3 && simAlive(&s->unit[i]); }
			printf("  experiment: 90 s after the attack, player 1 has %d units, the Obblinox %d\n", mine, ob);
		}
		return 0;
	}
	(void)v;
	return 0;
}

typedef int (*MissionPlan)(Sim *, MPlan *, const Victory *, int);

static MissionPlan mpFor(int slot)
{
	switch (slot) {
	case 0: return mpTharoon1;
	case 1: return mpTharoon2;
	case 7: return mpObblinox1;
	case 8: return mpObblinox2;
	case 14: return getenv("PLAN_EXPERIMENT") ? mpEaggra1Test : mpEaggra1;
	}
	return NULL;
}

/* Runs the slot's plan each second; 0 if it has none. */
static int mpStep(Sim *s, MPlan *m, const Victory *v, int slot, int p)
{
	MissionPlan f = mpFor(slot);
	if (!f) return 0;
	if (s->tick % SIM_HZ) return 1;
	mpAllIn = m->allIn;
	mpArmy(s, m, p);
	if (f(s, m, v, p)) {
		if (m->verbose) printf("  %4u s: step %d done (army %d)\n", s->tick / SIM_HZ, m->step, m->n);
		m->step++; m->since = s->tick;
	}
	return 1;
}

#endif
