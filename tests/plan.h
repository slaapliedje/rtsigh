/* The campaign check's player for the human's side (tests/sweep.c): our computer player keeps the
 * economy going (building, training, research), and this plays the mission's goals on top of it,
 * every two seconds: it defends the leader and the buildings, hunts the races or units to be
 * destroyed once it has an army, takes the leader to the mark with an escort, carries the items
 * to where they are wanted, walks units to where they are wanted, and walks up to slaves. A
 * stand-in for a human, to see which missions can be won; not part of the engine. */
#ifndef RTSIGH_PLAN_H
#define RTSIGH_PLAN_H
#include "../engine/sim.h"
#include "../engine/victory.h"
#include <stdlib.h>

static int planFighter(const Sim *s, const Unit *u)
{
	int g = s->stats[u->type].group;
	return simAlive(u) && !u->recruit && !simIsVehicle(u->type) && g >= 3 && g <= 10 && (s->stats[u->type].melee || s->stats[u->type].ranged);
}
static int planIdle(const Unit *u) { return !u->target && !u->targetB && !u->npath && u->nx < 0 && !u->job && !u->cast; }
static int planDist(int ax, int ay, int bx, int by) { int dx = abs(ax - bx), dy = abs(ay - by); return dx > dy ? dx : dy; }
static int planRace(int type) { return type >= 12 && type < 52 ? (type - 12) / 10 : type >= 52 && type < 72 ? -1 : -1; }

/* The nearest unit to (x, y) hostile to player p that `want` accepts, within r (r < 0 anywhere). */
static int planFoe(const Sim *s, int p, int x, int y, int r, int (*want)(const Sim *, const Victory *, const Unit *), const Victory *v)
{
	int i, best = -1, bd = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int d;
		if (!simAlive(u) || u->recruit || u->owner == p || u->owner > 8 || simAllied(s, p, u->owner) || simSeenAs(s, p, u) >= 4) continue;
		if (u->owner == 0 && !(u->target && s->unit[u->target - 1].owner == p)) continue;   /* creatures: only those after us */
		if (want && !want(s, v, u)) continue;
		d = planDist(x, y, u->sx, u->sy);
		if ((r < 0 || d <= r) && (best < 0 || d < bd)) { best = i; bd = d; }
	}
	return best;
}

static int planHuntable(const Sim *s, const Victory *v, const Unit *u)
{
	const Goals *g = &v->goals; int k, r = planRace(u->type);
	for (k = 0; k < 3; k++) if (g->race[k] >= 0 && r == g->race[k]) return 1;
	for (k = 0; k < 3; k++) if (g->killClass[k] == 2 && u->type == g->killType[k]) return 1;
	if (g->keyWins && u->type == g->keyType) return 1;
	(void)s;
	return 0;
}

/* Where gathered things go: the mark or the middle of the reference building. */
static int planGatherAt(const Sim *s, const Victory *v, int *cx, int *cy)
{
	const Goals *g = &v->goals; int j;
	*cx = v->markX; *cy = v->markY;
	for (j = 0; !g->useMark && j < s->world->nThing; j++) {
		const Thing *t = &s->world->thing[j];
		if (t->kind == THING_BUILDING && t->type == g->refType) { *cx = t->x / WORLD_SQ + s->bstats[t->type & 31].w / 2; *cy = t->y / WORLD_SQ + s->bstats[t->type & 31].h / 2; break; }
	}
	return *cx >= 0;
}

static void planStep(Sim *s, const Victory *v, int p)
{
	const Goals *g = &v->goals;
	int i, j, leader = -1, nf = 0, lx = -1, ly = -1, cx, cy, hunt = 0, k, threat, others = 0;
	if (s->tick % (2 * SIM_HZ)) return;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != p || !simAlive(u) || u->recruit) continue;
		if (!simIsVehicle(u->type) && s->stats[u->type].group == 1 && leader < 0) { leader = i; lx = u->sx; ly = u->sy; }
		if (planFighter(s, u)) nf++;
		others++;
	}
	for (k = 0; k < 3; k++) hunt |= g->race[k] >= 0 || g->killClass[k] == 2;
	hunt |= g->keyWins;
	/* defence: an enemy near the leader */
	threat = leader >= 0 ? planFoe(s, p, lx, ly, 8, NULL, v) : -1;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		int e;
		if (u->owner != p || !planFighter(s, u) || !planIdle(u)) continue;
		if (threat >= 0) { simUnitAttack(s, i, threat); continue; }
		if (u->item[0] || u->item[1]) continue;          /* carrying: see below */
		if (g->slaves) {                                 /* walk up to the nearest slave */
			int best = -1, bd = 0;
			for (j = 0; j < s->nUnit; j++) {
				const Unit *w = &s->unit[j];
				int d;
				if ((w->owner != 9 && w->owner != 10) || !simAlive(w)) continue;
				d = planDist(u->sx, u->sy, w->sx, w->sy);
				if (best < 0 || d < bd) { best = j; bd = d; }
			}
			if (best >= 0) { simUnitMove(s, i, s->unit[best].sx, s->unit[best].sy); continue; }
		}
		if (hunt && (nf >= 6 || s->tick > 15u * 60 * SIM_HZ) && (e = planFoe(s, p, u->sx, u->sy, -1, planHuntable, v)) >= 0) { simUnitAttack(s, i, e); continue; }
		if (g->reach && leader >= 0 && planDist(u->sx, u->sy, lx, ly) > 3) { simUnitMove(s, i, lx, ly); continue; }   /* escort */
	}
	if (threat >= 0 && leader >= 0 && nf == 0)           /* nobody to fight: the workers do */
		for (i = 0; i < s->nUnit; i++) {
			Unit *u = &s->unit[i];
			if (u->owner == p && simAlive(u) && !u->recruit && i != leader && !simIsVehicle(u->type) && planIdle(u) &&
			    (s->stats[u->type].melee || s->stats[u->type].ranged)) simUnitAttack(s, i, threat);
		}
	/* the leader to the mark: at once when it is on its own, else once it has an escort (or after ten minutes) */
	if (g->reach && leader >= 0 && v->markX >= 0 && planIdle(&s->unit[leader]) && (others <= 1 || (threat < 0 && (nf >= 4 || s->tick > 10u * 60 * SIM_HZ))))
		simUnitMove(s, leader, v->markX, v->markY);
	/* things to gather */
	if (g->gatherKind >= 0 && planGatherAt(s, v, &cx, &cy)) {
		if (g->gatherKind == 5 || g->gatherKind == 6) {
			for (i = 0; i < s->nUnit; i++) {             /* carriers take it there */
				Unit *u = &s->unit[i];
				if (u->owner != p || !simAlive(u) || !planIdle(u)) continue;
				for (j = 0; j < 2; j++) if (u->item[j] && s->item[u->item[j] - 1] == g->gatherType) break;
				if (j < 2 && planDist(u->sx, u->sy, cx, cy) > g->radius / 2) simUnitMove(s, i, cx, cy);
			}
			for (j = 0; j < s->world->nThing; j++) {     /* items lying elsewhere: the nearest idle unit with room fetches each */
				const Thing *t = &s->world->thing[j];
				int best = -1, bd = 0, taken = 0;
				if (t->kind != THING_FEATURE || s->item[j] != g->gatherType || t->hidden) continue;
				if (planDist(t->x / WORLD_SQ, t->y / WORLD_SQ, cx, cy) <= g->radius) continue;
				for (i = 0; i < s->nUnit && !taken; i++) taken = s->unit[i].owner == p && s->unit[i].job == JOB_TAKE && s->unit[i].takeT == j + 1;
				if (taken) continue;
				for (i = 0; i < s->nUnit; i++) {
					const Unit *u = &s->unit[i];
					int d;
					if (u->owner != p || !simAlive(u) || u->recruit || i == leader || simIsVehicle(u->type) || !planIdle(u) || !simFreeSlots(s, u)) continue;
					d = planDist(u->sx, u->sy, t->x / WORLD_SQ, t->y / WORLD_SQ);
					if (best < 0 || d < bd) { best = i; bd = d; }
				}
				if (best >= 0) simOrderTake(s, p, best, j);
			}
		} else if (g->gatherKind == 2 || g->gatherKind == 3)   /* units (or vehicles) of the type to the place */
			for (i = 0; i < s->nUnit; i++) {
				Unit *u = &s->unit[i];
				int type = g->gatherType + (g->gatherKind == 3 ? SIM_VEHICLE : 0);
				if (u->type == type && u->owner == p && simAlive(u) && planIdle(u) && planDist(u->sx, u->sy, cx, cy) > g->radius / 2)
					simUnitMove(s, i, cx, cy);
			}
	}
}

#endif
