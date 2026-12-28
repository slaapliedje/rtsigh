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
	int noResearch;            /* our computer player leaves research to the plan */
	int keep;                  /* 1 + a unit our computer player leaves alone, 0 none */
	int laid;                  /* the mission's bridges are all down (mpBridges) */
	int layer;                 /* 1 + the unit laying them, for our computer player to leave alone; 0 none */
	int16_t site[4][2]; uint8_t sited[4];                /* the place chosen for a building of each type, kept once chosen */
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
static void e1All(Sim *s, int p, int e)                 /* everyone, the leader and the Artisan too, as selected and sent in the original */
{
	int i;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (u->owner != p || !simAlive(u) || u->recruit || simIsVehicle(u->type)) continue;
		if (u->target && simAlive(&s->unit[u->target - 1])) continue;
		simUnitAttack(s, i, e);
	}
}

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
		e1All(s, p, e);
		return 1;
	case 2: {                                           /* and whoever comes, fought where they stand by everyone: that won twelve rolls of the
	                                                       dice in twelve. With the leader and the Artisan standing by, and the army going out
	                                                       after them, five in eight were lost. After a minute, those that stayed away */
		int ob = 0, f = m->leader >= 0 ? planFoe(s, p, s->unit[m->leader].sx, s->unit[m->leader].sy, 12, mpActive, NULL) : -1;
		for (i = 0; i < s->nUnit; i++) ob += s->unit[i].owner == 3 && simAlive(&s->unit[i]);
		if (!ob) { m->allIn = 0; return 1; }
		if (f >= 0) e1All(s, p, f);
		else if (s->tick - m->since > 60u * SIM_HZ && mpHunt(s, m, p, v, mpObblinox)) { m->allIn = 0; return 1; }
		return 0;
	}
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

/* The site for type nearest x,y that needs the fewest trees cut (none cut once a tree stands
 * that cannot be: rock, water, a building). */
static void mpSiteNear(const Sim *s, int type, int *x, int *y, int maxY)
{
	const World *wd = s->world; const BuildingStats *b = &s->bstats[type]; int cx, cy, xx, yy, best = 1 << 30, bx = *x, by = *y;
	for (cy = *y - 8; cy <= *y + 8; cy++)
		for (cx = *x - 8; cx <= *x + 8; cx++) {
			int n = 0, bad = cx < 0 || cy < 1 || cx + b->w > wd->gw || cy + b->h >= wd->gh || cy > maxY;
			for (yy = cy - 1; !bad && yy <= cy + b->h; yy++)
				for (xx = cx; xx < cx + b->w; xx++) {
					int k = yy * wd->gw + xx, pl = wd->plant[k];
					if (wd->ground[k] & GROUND_FOREST) n++;
					else if (wd->blocked[k] || (wd->ground[k] & GROUND_WATER) || (pl >= 0 && wd->thing[pl].kind == THING_PLANT && !wd->thing[pl].hidden && wd->thing[pl].frame < 10)) bad = 1;
				}
			if (!bad) { int d = (n > 2 ? n * 100 : n) + 2 * (abs(cx - *x) + abs(cy - *y)); if (d < best) { best = d; bx = cx; by = cy; } }   /* up to two trees (a worker's carry) cost little: nearness first */
		}
	*x = bx; *y = by;
}

/* Build type at x,y, first cutting what stands on the site and on the row above and below it
 * (a person's building wants those bare: WW.EXE 0x44c434). 1 once the order is given. */
static int mpBuildCleared(Sim *s, int p, int w, int type, int x, int y)
{
	const World *wd = s->world; const BuildingStats *b = &s->bstats[type]; int xx, yy, trees = 0;
	if (simCanPlace(s, type, x, y, w)) { simOrderBuild(s, p, w, type, x, y); return 1; }
	for (yy = y - 1; yy <= y + b->h; yy++)
		for (xx = x; xx < x + b->w; xx++)
			if (yy >= 0 && yy < wd->gh && (wd->ground[yy * wd->gw + xx] & GROUND_FOREST)) {
				int i, m = -1, taken = 0;                        /* one worker a tree (a tree is a worker's whole carry, and with no
				                                                    Courthouse a full worker cuts nothing): one with both hands free */
				for (i = 0; i < s->nUnit; i++) {
					const Unit *u = &s->unit[i];
					if (u->owner != p || !simAlive(u) || s->stats[u->type].group != 2) continue;
					if (u->job == JOB_MINE && u->srcx == xx && u->srcy == yy) taken = 1;
					else if (simFreeSlots(s, u) > 0 && (m < 0 || (!u->loads && s->unit[m].loads) || (i == w && !u->loads == !s->unit[m].loads)) && !(u->job == JOB_MINE && u->srcx >= x && u->srcx < x + b->w && u->srcy >= y - 1 && u->srcy <= y + b->h)) m = i;   /* not one already on another of the site's trees */
				}
				if (!taken && m >= 0) simOrderMine(s, p, m, xx, yy);
				trees++; continue;
			}
	if (trees) return 0;
	{ int i;                                            /* cleared: the other units step off the site and its two rows */
	  for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (i != w && u->owner == p && simAlive(u) && u->sx >= x && u->sx < x + b->w && u->sy >= y - 1 && u->sy <= y + b->h && u->nx < 0 && !u->npath)
			simUnitMove(s, i, x + b->w + 1, y + (i & 1));
	  } }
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
		int i, done = 0, have = 0, w = -1;
		/* the Courthouse by hand, where the Inn's place stays free beside it: left to our computer
		 * player it went up outside the valley (34,53) in one game of three, and more often once the
		 * path finder's ways were the shortest; the plan then never got its Inn */
		for (i = 0; i < SIM_MAXSITES; i++) have |= s->site[i].owner == p && s->site[i].type == 0;
		for (i = 0; i < s->world->nThing; i++) have |= s->world->thing[i].owner == p && s->world->thing[i].type == 0;
		for (i = 0; i < s->nUnit; i++)
			if (s->unit[i].owner == p && simAlive(&s->unit[i]) && s->stats[s->unit[i].type].group == 2 && (w < 0 || !s->unit[i].job)) w = i;
		if (!have && w >= 0) { if (!m->sited[0]) { int cx = 51, cy = 25; mpSiteNear(s, 0, &cx, &cy, 999); m->site[0][0] = (int16_t)cx; m->site[0][1] = (int16_t)cy; m->sited[0] = 1; } mpBuildCleared(s, p, w, 0, m->site[0][0], m->site[0][1]); }
		m->order[0] = 0; m->nOrder = 1; m->noEconomy = !have; m->allIn = 0;
		mpLeaderHome(s, m, 54, 20);
		for (i = 0; i < s->world->nThing; i++) done |= s->world->thing[i].owner == p && s->world->thing[i].type == 0 && simComplete(s, i);
		return done && s->resources[p] >= 1750;             /* the Inn at once: by six minutes a hunter comes for the workers */
	}
	case 2: {                                           /* the Inn, by hand, at the one place left in the valley */
		int i, w = -1;
		for (i = 0; i < SIM_MAXSITES; i++) if (s->site[i].owner == p && s->site[i].type == 1) return 1;
		for (i = 0; i < s->nUnit; i++)
			if (s->unit[i].owner == p && simAlive(&s->unit[i]) && s->stats[s->unit[i].type].group == 2 && (w < 0 || !s->unit[i].job)) w = i;
		if (w >= 0 && simCanPlace(s, 1, 49, 29, w)) simOrderBuild(s, p, w, 1, 49, 29);
		else if (w >= 0) {                                  /* since rocks cannot be stood on (0.2.2) one at 50,30 is in that place: below the
		                                                       Courthouse instead, a row clear of its door, once the tree at 54,31 is cut (the
		                                                       original's own computer clears a site the same way, 0x4974cc) */
			{ if (!m->sited[1]) { int cx = 51, cy = 30; mpSiteNear(s, 1, &cx, &cy, 30); m->site[1][0] = (int16_t)cx; m->site[1][1] = (int16_t)cy; m->sited[1] = 1; } mpBuildCleared(s, p, w, 1, m->site[1][0], m->site[1][1]); }   /* no further south: a creature there kills the builders */
		}
		return 0;
	}
	case 3: {                                           /* two homes once the Inn stands; hire fighters; all but the workers fight */
		static const int order[] = { 0, 1, 2, 2 };
		int i, inn = 0;
		for (i = 0; i < s->world->nThing; i++) inn |= s->world->thing[i].owner == p && s->world->thing[i].type == 1 && simComplete(s, i);
		(void)order;
		m->order[0] = 0; m->order[1] = 1; m->nOrder = 2;     /* homes by hand, beside the Courthouse, so nobody works far off */
		if (inn) {
			static const int8_t at[2][2] = { { 51, 21 }, { 52, 14 } };
			int k, w = -1, have = 0;
			for (k = 0; k < SIM_MAXSITES; k++) have += s->site[k].owner == p && s->site[k].type == 2;
			for (k = 0; k < s->world->nThing; k++) have += s->world->thing[k].owner == p && s->world->thing[k].type == 2;
			for (k = 0; k < s->nUnit; k++)
				if (s->unit[k].owner == p && simAlive(&s->unit[k]) && s->stats[s->unit[k].type].group == 2 && !s->unit[k].job) w = k;
			if (have < 2 && w >= 0 && s->resources[p] >= 650) { if (!m->sited[2 + have]) { int cx = at[have][0], cy = at[have][1]; mpSiteNear(s, 2, &cx, &cy, 999); m->site[2 + have][0] = (int16_t)cx; m->site[2 + have][1] = (int16_t)cy; m->sited[2 + have] = 1; } mpBuildCleared(s, p, w, 2, m->site[2 + have][0], m->site[2 + have][1]); }
		}
		m->hireRank = 4; m->allIn = 0;
		mpLeaderHome(s, m, 54, 20);
		if (!mpDefend(s, m, p, 18)) mpMove(s, p, 54, 20);   /* the Rovers stay with the leader and fight there, together; 18 squares reaches the Inn, where the raid goes for its builder */
		if (m->leader >= 0)                                 /* the raid goes for the Inn's builder (it starts as the second building
		                                                       rises and is there in a minute and a half): the leader meets it */
			for (i = 0; i < s->nUnit; i++)
				if ((i == 8 || i == 13) && simAlive(&s->unit[i]) && planDist(s->unit[i].sx, s->unit[i].sy, 49, 29) <= 12) {
					Unit *l = &s->unit[m->leader];
					if (!(l->target && simAlive(&s->unit[l->target - 1]))) simUnitAttack(s, m->leader, i);
					break;
				}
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

/* Build `type` with worker w at the legal place nearest (x, y) within r. 1 when ordered. */
static int mpBuildNear(Sim *s, int p, int w, int type, int x, int y, int r)
{
	int d, cx, cy;
	for (d = 0; d <= r; d++)
		for (cy = y - d; cy <= y + d; cy++)
			for (cx = x - d; cx <= x + d; cx++)
				if ((abs(cx - x) == d || abs(cy - y) == d) && cx >= 0 && cy >= 0 && simCanPlace(s, type, cx, cy, w))
					return simOrderBuild(s, p, w, type, cx, cy) == 0;
	return 0;
}

/* ---- Shama'Li 2 (slot 22): destroy the Obblinox, with a leader, a worker and 3000. Nothing
 * grows near the start: the crystals are 160 squares east (150-174, 110-120), with resources
 * lying beside them. Walk there, put the Courthouse down by them, and build from there. ---- */
static int mpShamali2(Sim *s, MPlan *m, const Victory *v, int p)
{
	enum { HX = 156, HY = 104 };
	int i, w = -1;
	(void)v;
	for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == p && simAlive(&s->unit[i]) && s->stats[s->unit[i].type].group == 2) { w = i; break; }
	switch (m->step) {
	case 0:
		m->noEconomy = 1; m->allIn = 1;
		mpLeaderHome(s, m, HX, HY);
		if (w >= 0 && planIdle(&s->unit[w]) && planDist(s->unit[w].sx, s->unit[w].sy, HX, HY) > 2) simUnitMove(s, w, HX, HY);
		return w >= 0 && planDist(s->unit[w].sx, s->unit[w].sy, HX, HY) <= 3;
	case 1: {
		int k;
		for (k = 0; k < SIM_MAXSITES; k++) if (s->site[k].owner == p && s->site[k].type % 6 == 0) return 1;
		for (k = 0; k < s->world->nThing; k++) if (s->world->thing[k].owner == p && s->world->thing[k].kind == THING_BUILDING) return 1;
		if (w >= 0 && planIdle(&s->unit[w])) mpBuildNear(s, p, w, 18, 158, 106, 12);
		return 0;
	}
	case 2:                                             /* build up to twenty fighters */
		m->noEconomy = 0; m->allIn = 0; m->keepWorkers = 6;
		mpLeaderHome(s, m, HX, HY);
		mpDefend(s, m, p, 14);
		return m->n >= 20;
	case 3: {                                           /* influence for the research: kill creatures on our side */
		static int e = -1;
		static uint8_t tried[512];
		m->maxUnits = 1; m->noResearch = 1;             /* stop hiring and researching: the plan researches */
		mpLeaderHome(s, m, HX, HY);
		if (s->influence[p] >= RESEARCH_INFLUENCE || (s->discovered[p] >> 4 & 1)) return 1;
		if (mpDefend(s, m, p, 14)) return 0;
		if (e >= 0 && !simAlive(&s->unit[e])) e = -1;
		if (e < 0 && m->leader >= 0) {
			int ed = 0;
			for (i = 0; i < s->nUnit && i < 512; i++) {
				const Unit *c = &s->unit[i];
				int d = planDist(c->sx, c->sy, HX, HY);
				if (!simAlive(c) || c->owner || simIsVehicle(c->type) || tried[i]) continue;
				if (e < 0 || d < ed) { e = i; ed = d; }
			}
			if (e >= 0) { tried[e] = 1; if (simPathLength(s, m->leader, s->unit[e].sx, s->unit[e].sy) < 0) e = -1; }   /* not on our land: the next */
		}
		if (e >= 0) mpFocus(s, p, e);
		return 0;
	}
	case 4: {                                           /* a Designer researches in the Guild House until the barge is found */
		int k, tech = -1, r = -1, w2 = -1;
		mpLeaderHome(s, m, HX, HY);
		mpDefend(s, m, p, 14);
		if (s->discovered[p] >> 4 & 1) return 1;
		for (k = 0; k < s->world->nThing; k++)
			if (s->world->thing[k].owner == p && s->world->thing[k].kind == THING_BUILDING && s->world->thing[k].type == 22 && simComplete(s, k)) tech = k;
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (u->owner != p || !simAlive(u)) continue;
			if (u->type == 44) r = i;
			if (u->type == 43 && !u->recruit && u->state == UNIT_ALIVE && u->job != JOB_TRAIN && u->job != JOB_HOME && !u->site) w2 = i;
		}
		if (tech < 0) { m->order[0] = 0; m->order[1] = 4; m->nOrder = 2; return 0; }
		if (r < 0) { if (w2 >= 0) { int t = simOrderTrain(s, p, w2, TRAIN_ADVWORKER); if (t && m->verbose && s->tick % (60 * SIM_HZ) == 0) printf("  s2 train Designer: %d\n", t); } return 0; }
		m->keep = r + 1;                                /* not a miner */
		if (s->unit[r].job == JOB_MINE || s->unit[r].job == JOB_HOME) { s->unit[r].job = JOB_NONE; simUnitMove(s, r, s->unit[r].sx, s->unit[r].sy); }
		if (s->unit[r].job) return 0;
		if (s->influence[p] < RESEARCH_INFLUENCE) { m->step = 3; m->since = s->tick; return 0; }   /* more creatures first */
		if (simResearchRole(s, r) >= 0) {
			int res = simOrderResearch(s, p, r);
			if (m->verbose && res && s->tick % (60 * SIM_HZ) == 0) printf("  s2 research: %d (resources %ld influence %ld open %x)\n", res, s->resources[p], s->influence[p], simResearchOpen(s, r));
		} else if (planIdle(&s->unit[r])) simUnitEnter(s, r, s->world->thing[tech].x / WORLD_SQ + 1, s->world->thing[tech].y / WORLD_SQ + 1);
		return 0;
	}
	case 5: {                                           /* a Designer, then three barges at our shore */
		int d = -1, w2 = -1, nb = 0;
		mpLeaderHome(s, m, HX, HY);
		mpDefend(s, m, p, 14);
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (!u->owner && u->madeBy == p && u->type == SIM_VEHICLE + 1) nb++;   /* a new barge is nobody's; a wreck being made counts too */
			if (u->owner != p || !simAlive(u)) continue;
			if (u->type == 44) d = i;
			if (u->type == 43 && !u->recruit && u->state == UNIT_ALIVE && u->job != JOB_TRAIN && u->job != JOB_HOME && !u->site) w2 = i;
			nb += u->type == SIM_VEHICLE + 1;
		}
		if (nb >= 3) return 1;
		if (d < 0) { if (w2 >= 0 && s->resources[p] >= 400) simOrderTrain(s, p, w2, TRAIN_ADVWORKER); return 0; }
		if (s->unit[d].job == JOB_VEHICLE || (s->unit[d].job == JOB_REPAIR && s->unit[d].takeT)) return 0;   /* making one, or mending the one it made */
		{
			int x, y, dd, done = 0;
			for (dd = 0; dd <= 6 && !done; dd++)
				for (y = 121 - dd; y <= 121 + dd && !done; y++)
					for (x = 154 - dd; x <= 154 + dd && !done; x++)
						if (simCanPlaceVehicle(s, 1, x, y)) {
							int r = simOrderVehicle(s, p, d, 1, x, y);
							if (m->verbose && r && s->tick % (120 * SIM_HZ) == 0) printf("  s2 barge at %d,%d: %d\n", x, y, r);
							done = 1;
						}
		}
		return 0;
	}
	case 6: {                                           /* across: four a trip, from 154,121 down the east sea to 157,170 */
		int left = 0, k;
		mpLeaderHome(s, m, HX, HY);
		{                                               /* those landed hold together at the landing, fighting what comes near */
			int e = -1, ed = 0;
			for (i = 0; i < s->nUnit; i++) {
				const Unit *o = &s->unit[i];
				int d = planDist(o->sx, o->sy, 154, 170);
				if (!simAlive(o) || o->owner == p || !o->owner || o->owner > 8 || d > 12) continue;
				if (e < 0 || d < ed) { e = i; ed = d; }
			}
			for (i = 0; i < s->nUnit; i++) {
				Unit *u = &s->unit[i];
				if (u->owner != p || u->state != UNIT_ALIVE || !mpUnit(s, u) || u->sy < 140 || u->job) continue;
				if (e >= 0) { if (!u->target || !simAlive(&s->unit[u->target - 1])) simUnitAttack(s, i, e); }
				else if (planIdle(u) && planDist(u->sx, u->sy, 153, 170) > 3) simUnitMove(s, i, 153, 170);
			}
		}
		for (i = 0; i < s->nUnit; i++) {
			Unit *b = &s->unit[i];
			int cargo = 0;
			if ((b->owner != p && !(!b->owner && b->madeBy == p)) || !simAlive(b) || b->type != SIM_VEHICLE + 1) continue;
			for (k = 0; k < SIM_CARGO; k++) cargo += !!b->cargo[k];
			if (b->npath || b->nx >= 0) continue;
			if (b->sy >= 160) {                          /* at their land: everyone off, back */
				if (cargo) simOrderUnload(s, p, i);
				else simUnitMove(s, i, 154, 121);
			} else {                                     /* at our shore: fill up, then go */
				int boarding = 0, j;
				for (j = 0; j < s->nUnit; j++) boarding += s->unit[j].owner == p && s->unit[j].job == JOB_BOARD && s->unit[j].aboard == i + 1;
				if (cargo + boarding < SIM_CARGO)
					for (j = 0; j < s->nUnit && cargo + boarding < SIM_CARGO; j++) {
						Unit *u = &s->unit[j];
						if (u->owner != p || u->state != UNIT_ALIVE || !mpUnit(s, u) || j == m->leader || u->sy > 123 || u->job) continue;
						if (simOrderBoard(s, p, j, i) == 0) boarding++;
					}
				if (cargo && (cargo == SIM_CARGO || !boarding)) {   /* full: go once every barge here is full too, together */
					int j2, k2, ready = 1;
					for (j2 = 0; j2 < s->nUnit; j2++) {
						const Unit *o = &s->unit[j2];
						int c2 = 0, b2 = 0;
						if ((o->owner != p && !(!o->owner && o->madeBy == p)) || !simAlive(o) || o->type != SIM_VEHICLE + 1 || o->sy >= 160 || o->npath) continue;
						for (k2 = 0; k2 < SIM_CARGO; k2++) c2 += !!o->cargo[k2];
						for (k2 = 0; k2 < s->nUnit; k2++) b2 += s->unit[k2].owner == p && s->unit[k2].job == JOB_BOARD && s->unit[k2].aboard == j2 + 1;
						if (b2 || (c2 < SIM_CARGO && boarding)) ready = 0;
					}
					if (ready) for (j2 = 0; j2 < s->nUnit; j2++) {
						const Unit *o = &s->unit[j2];
						int c2 = 0;
						if ((o->owner != p && !(!o->owner && o->madeBy == p)) || !simAlive(o) || o->type != SIM_VEHICLE + 1 || o->sy >= 160 || o->npath) continue;
						for (k2 = 0; k2 < SIM_CARGO; k2++) c2 += !!o->cargo[k2];
						if (c2) simUnitMove(s, j2, 157, 168 + 2 * (j2 % 3));
					}
				}
			}
		}
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			left += u->owner == p && simAlive(u) && u->state == UNIT_ALIVE && mpUnit(s, u) && i != m->leader && u->sy <= 123;
			left += u->owner == p && u->state == UNIT_ABOARD;
		}
		{                                               /* stragglers that will not come: go without them */
			static uint32_t quiet;
			int busy = 0;
			for (i = 0; i < s->nUnit; i++) {
				const Unit *u = &s->unit[i];
				if (u->owner != p) continue;
				busy |= u->job == JOB_BOARD || u->state == UNIT_ABOARD || (u->type == SIM_VEHICLE + 1 && simAlive(u) && (u->npath || u->nx >= 0));
			}
			if (busy || !quiet) quiet = s->tick;
			if (s->tick - quiet > 30u * SIM_HZ) return 1;
		}
		return !left;
	}
	case 7:                                             /* on the island: get them */
		m->maxUnits = 0;
		mpLeaderHome(s, m, HX, HY);
		return mpHunt(s, m, p, v, mpRace);
	}
	return 0;
}

/* ---- Eaggra 2 (slot 15): bring 10 weapon crates from the Obblinox depot at Ghumb (143,119) to the
 * mark at 8,7. Twenty-five Veterans and six Bikers guard the town in one squad; the clan's Jynni
 * Creeper, a mercenary, is Invisible (stealth 4) and nobody there can find it. Land everyone; the
 * Jynni carries the crates one at a time; the rest wait at the mark. ---- */
static int e2Weapons(const Sim *s, const Unit *u)      /* crates it carries */
{
	int k, n = 0;
	for (k = 0; k < 2; k++) n += u->item[k] && s->item[u->item[k] - 1] == ITEM_WEAPONS;
	return n;
}

static int e2Crate(const Sim *s, int x, int y, int r, int nearX, int nearY)   /* the crate lying within r of (x, y) nearest (nearX, nearY), or -1 */
{
	int k, best = -1, bd = 0;
	for (k = 0; k < s->world->nThing; k++) {
		const Thing *t = &s->world->thing[k];
		int tx = t->x / WORLD_SQ, ty = t->y / WORLD_SQ, d;
		if (t->kind != THING_FEATURE || s->item[k] != ITEM_WEAPONS || (r >= 0 && planDist(tx, ty, x, y) > r)) continue;
		d = planDist(tx, ty, nearX, nearY);
		if (best < 0 || d < bd) { best = k; bd = d; }
	}
	return best;
}

static int e2Busy(const Unit *u) { return u->job || u->npath || u->nx >= 0; }
static int e2Cargo(const Unit *v) { int k, n = 0; for (k = 0; k < SIM_CARGO; k++) n += !!v->cargo[k]; return n; }

static int mpEaggra2(Sim *s, MPlan *m, const Victory *v, int p)
{
	enum { MX = 8, MY = 7, LX = 119, LY = 114, BX = 116, BY = 114 };   /* the mark; the landing; the barges' water beside it */
	int i, jy = -1, nb = 0, barge[2] = { -1, -1 };
	(void)v;
	m->noEconomy = 1; m->allIn = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (!u->owner && u->type == SIM_VEHICLE + 1 && u->state == UNIT_ALIVE && nb < 2) { barge[nb++] = i; continue; }   /* emptied by Unload, a barge is nobody's */
		if (u->owner != p || !simAlive(u)) continue;
		if (u->type == 55) jy = i;
		if (simIsVehicle(u->type) && nb < 2) barge[nb++] = i;
	}
	if (!nb && m->step >= 3) return 0;
	switch (m->step) {
	case 0:                                             /* both barges, everyone aboard, to the landing */
		for (i = 0; i < nb; i++) if (!e2Busy(&s->unit[barge[i]]) && planDist(s->unit[barge[i]].sx, s->unit[barge[i]].sy, BX, BY + 2 * i) > 1) simUnitMove(s, barge[i], BX, BY + 2 * i);
		for (i = 0; i < nb; i++) if (planDist(s->unit[barge[i]].sx, s->unit[barge[i]].sy, BX, BY + 2 * i) > 2) return 0;
		for (i = 0; i < nb; i++) simOrderUnload(s, p, barge[i]);
		return 1;
	case 1: {                                           /* the Jynni brings every crate from the depot to the landing */
		Unit *j;
		int k, left;
		if (jy < 0) return 0;
		j = &s->unit[jy];
		for (left = 0, k = 0; k < s->world->nThing; k++) {
			const Thing *t = &s->world->thing[k];
			left += t->kind == THING_FEATURE && s->item[k] == ITEM_WEAPONS && planDist(t->x / WORLD_SQ, t->y / WORLD_SQ, LX, LY) > 4;
		}
		for (i = 0; i < s->nUnit; i++) {                /* the others take what it has brought at once: a unit picks up what it steps on, and the
		                                                   Jynni going back over its own crates carried the same one to and fro for the hour */
			Unit *u = &s->unit[i];
			int c;
			if (i == jy || u->owner != p || u->state != UNIT_ALIVE || simIsVehicle(u->type) || e2Busy(u) || simFreeSlots(s, u) <= 0) continue;
			if ((c = e2Crate(s, LX, LY, 5, u->sx, u->sy)) >= 0) simOrderTake(s, p, i, c);
		}
		if (e2Busy(j)) return 0;
		if (e2Weapons(s, j)) {
			if (!left) return 1;                        /* the last one it keeps */
			if (planDist(j->sx, j->sy, LX, LY) > 2) simUnitMove(s, jy, LX, LY);
			else simOrderDrop(s, p, jy);
			return 0;
		}
		if (!left) return 1;
		for (k = 0, i = -1; k < s->world->nThing; k++) {
			const Thing *t = &s->world->thing[k];
			if (t->kind == THING_FEATURE && s->item[k] == ITEM_WEAPONS && planDist(t->x / WORLD_SQ, t->y / WORLD_SQ, LX, LY) > 4) { i = k; break; }
		}
		if (i >= 0) simOrderTake(s, p, jy, i);
		return 0;
	}
	case 2: {                                           /* everyone picks up crates at the landing until none are left */
		int any = 0;
		for (i = 0; i < nb; i++) if (e2Cargo(&s->unit[barge[i]])) { simOrderUnload(s, p, barge[i]); if (e2Cargo(&s->unit[barge[i]]) && !e2Busy(&s->unit[barge[i]])) simUnitMove(s, barge[i], BX + 1, BY - 1); any = 1; }
		for (i = 0; i < s->nUnit; i++) {
			Unit *u = &s->unit[i];
			int c;
			if (u->owner != p || !simAlive(u) || simIsVehicle(u->type) || u->state != UNIT_ALIVE) continue;
			if (e2Busy(u)) { any = 1; continue; }
			if (simFreeSlots(s, u) <= 0) continue;
			if ((c = e2Crate(s, LX, LY, 5, u->sx, u->sy)) >= 0) { simOrderTake(s, p, i, c); any = 1; }
		}
		return !any && e2Crate(s, LX, LY, 5, LX, LY) < 0;
	}
	case 3:                                             /* aboard and home */
		for (i = 0; i < s->nUnit; i++) {
			Unit *u = &s->unit[i];
			if (u->owner != p || u->state != UNIT_ALIVE || simIsVehicle(u->type) || e2Busy(u)) continue;
			simOrderBoard(s, p, i, barge[i % nb]);
		}
		for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == p && s->unit[i].state == UNIT_ALIVE && !simIsVehicle(s->unit[i].type)) return 0;
		return 1;
	case 4:
		for (i = 0; i < nb; i++) if (!e2Busy(&s->unit[barge[i]]) && planDist(s->unit[barge[i]].sx, s->unit[barge[i]].sy, 2, 4 + 6 * i) > 1) simUnitMove(s, barge[i], 2, 4 + 6 * i);
		for (i = 0; i < nb; i++) if (planDist(s->unit[barge[i]].sx, s->unit[barge[i]].sy, 2, 4 + 6 * i) > 2) return 0;
		for (i = 0; i < nb; i++) simOrderUnload(s, p, barge[i]);
		return 1;
	case 5:                                             /* everyone, workers too, onto the mark (carried crates count there) */
		for (i = 0; i < nb; i++) if (e2Cargo(&s->unit[barge[i]])) { simOrderUnload(s, p, barge[i]); if (e2Cargo(&s->unit[barge[i]]) && !e2Busy(&s->unit[barge[i]])) simUnitMove(s, barge[i], 3, 6 + 2 * i); }
		for (i = 0; i < s->nUnit; i++) {
			Unit *u = &s->unit[i];
			if (u->owner == p && u->state == UNIT_ALIVE && !simIsVehicle(u->type) && !e2Busy(u) && planDist(u->sx, u->sy, MX, MY) > 1) simUnitMove(s, i, MX, MY);
		}
		return 0;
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
	case 15: return mpEaggra2;
	case 22: return mpShamali2;
	case 14: return getenv("PLAN_EXPERIMENT") ? mpEaggra1Test : mpEaggra1;
	}
	return NULL;
}

/* Bridges a mission needs before the general goal player can do the rest: where each run of
 * pieces starts, in order (a run is laid from the land side into the water and stops after five
 * pieces, so a wide crossing takes more than one). Found with sweep's SWEEP_REACH and SWEEP_LAY. */
static const char *mpBridges(int slot)
{
	switch (slot) {
	case 3: return "89,62";              /* Tha'Roon 4: from the south shore north to the end of the map's own bridge (89,56), three pieces */
	case 23: return "131,178";           /* Shama'Li 3: to Adonna */
	case 24: return "91,18 101,18";      /* Shama'Li 4: over the strait east of the mark */
	}
	return NULL;
}

/* Units a player would bring from the Hall of Heroes for a mission the goal player needs them for
 * ("type[:spells],..." as SWEEP_HEROES), when the test names none: they come with what they knew. */
static const char *mpHeroes(int slot)
{
	switch (slot) {
	case 3: return "13,21:255";          /* Tha'Roon 4: a Servant for the bridge, a Psionic who knows Command Voice for the Rubble Fiend */
	}
	return NULL;
}

/* Lays the next run of bridge pieces in q, as a person would: a worker that may lay them is
 * taken off what it does once the side can pay, and the next run waits for the one before. 1 when
 * every run is down. */
static int mpLay(Sim *s, MPlan *m, int p, const char *q, int verbose)
{
	int x, y, j;
	m->layer = 0;
	for (j = 0; j < s->nUnit; j++) if (s->unit[j].owner == p && simAlive(&s->unit[j]) && s->unit[j].job == JOB_LAY) { m->layer = j + 1; return 0; }   /* a run under way */
	while (q && sscanf(q, "%d,%d", &x, &y) == 2) {
		int done = 0, best = -1;
		for (j = 0; j < s->world->nThing; j++) if (s->world->thing[j].kind == THING_BRIDGE && s->world->thing[j].x / WORLD_SQ == x && s->world->thing[j].y / WORLD_SQ == y) done = 1;
		if (done) { q = strchr(q, ' '); if (q) q++; continue; }
		for (j = 0; j < s->nUnit; j++) {                 /* the worker nearest the start that may lay one now */
			const Unit *u = &s->unit[j];
			if (u->owner != p || !simAlive(u) || u->recruit || u->target || simMayLay(s, j, PIECE_BRIDGE)) continue;
			if (best < 0 || planDist(u->sx, u->sy, x, y) < planDist(s->unit[best].sx, s->unit[best].sy, x, y)) best = j;
		}
		if (verbose && s->tick % (60 * SIM_HZ) == 0)
			for (j = 0; j < s->nUnit; j++) if (s->unit[j].owner == p && simAlive(&s->unit[j]) && !s->unit[j].recruit) printf("  %4u s: lay? unit %d type %d: %d (resources %ld)\n", s->tick / SIM_HZ, j, s->unit[j].type, simMayLay(s, j, PIECE_BRIDGE), (long)s->resources[p]);
		if (best >= 0) {
			int r = simOrderLay(s, p, best, PIECE_BRIDGE, x, y);
			if (verbose) printf("  %4u s: unit %d lays a bridge from %d,%d: %d (resources %ld, a piece %d, at %d,%d)\n", s->tick / SIM_HZ, best, x, y, r, (long)s->resources[p], simPiecePrice(s, PIECE_BRIDGE, planRace(s->unit[best].type)), s->unit[best].sx, s->unit[best].sy);
			if (!r) m->layer = best + 1;
		}
		return 0;
	}
	return 1;
}

/* Runs the slot's plan each second; 0 if it has none (the general goal player plays). */
static int mpStep(Sim *s, MPlan *m, const Victory *v, int slot, int p)
{
	MissionPlan f = mpFor(slot);
	if (!f && mpBridges(slot)) {                         /* the bridges first; the general goal player meanwhile */
		if (s->tick % SIM_HZ == 0 && !m->laid) m->laid = mpLay(s, m, p, mpBridges(slot), m->verbose);
		if (m->laid) m->layer = 0;
		return 0;
	}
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
