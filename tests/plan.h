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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static const Unit *planConvoy;                      /* the unit a convoy takes somewhere */
static int planThreat(const Sim *s, const Victory *v, const Unit *u)   /* awake (not a script's passive unit standing still: Shama'Li 3's Obblinox village) and able to get to the convoy (not across the water from it) */
{
	(void)v;
	if ((u->sflags & SF_PASSIVE) && !u->target) return 0;
	return !planConvoy || simPathLength(s, (int)(u - s->unit), planConvoy->sx, planConvoy->sy) >= 0;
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

/* 1 + the unit fetching or bringing a wanted thing, for the computer player to leave alone
 * (Ai.keep), 0 none. */
static int planKeep;
static int planBusyBuilding(const Unit *u) { return u->site && !u->target && !u->targetB && !u->cast && (!u->job || u->job == JOB_TAKE); }

/* A creature within 3 squares of (x, y), the one with the most hit points, or -1. */
static int planGuard(const Sim *s, int x, int y)
{
	int i, best = -1;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != 0 || !simAlive(u) || u->type >= 12 || planDist(u->sx, u->sy, x, y) > 3) continue;
		if (best < 0 || u->hp > s->unit[best].hp) best = i;
	}
	return best;
}

/* Unit i cannot reach (x, y) (or a square next to it): the standing wall piece nearest (x, y)
 * that it can walk up to, for it to break, or -1. */
static int planWallIn(const Sim *s, int i, int x, int y)
{
	int j, dx, dy, best = -1, bd = 0;
	for (dy = -1; dy <= 1; dy++) for (dx = -1; dx <= 1; dx++) if (simPathLength(s, i, x + dx, y + dy) >= 0) return -1;
	for (j = 0; j < s->world->nThing; j++) {
		const Thing *t = &s->world->thing[j];
		int tx = t->x / WORLD_SQ, ty = t->y / WORLD_SQ, d = planDist(tx, ty, x, y), ok = 0;
		if (!simHostileBuilding(s, &s->unit[i], j) || t->kind != THING_WALL || d > 12 || (best >= 0 && d >= bd)) continue;
		for (dy = -1; dy <= 1 && !ok; dy++) for (dx = -1; dx <= 1 && !ok; dx++) ok = (dx || dy) && simPathLength(s, i, tx + dx, ty + dy) >= 0;
		if (ok) { best = j; bd = d; }
	}
	return best;
}

/* Unit i (of player p) breaks thing k. */
static void planBreak(Sim *s, int p, int i, int k)
{
	int j;
	uint8_t was[SIM_SPARE_UNITS * 8];
	int n = s->nUnit < (int)sizeof was ? s->nUnit : (int)sizeof was;
	for (j = 0; j < n; j++) { was[j] = s->unit[j].selected; s->unit[j].selected = j == i; }
	simOrderAttackBuilding(s, p, k);
	for (j = 0; j < n; j++) s->unit[j].selected = was[j];
}

/* Boat i: the square nearest (x, y), within 40, that it can get to and that has open land next
 * to it, in *bx, *by; 0 if none. */
static int planShore(const Sim *s, int i, int x, int y, int *bx, int *by)
{
	const World *w = s->world;
	int r, cx, cy, dx, dy, tries = 0;
	for (r = 0; r <= 40 && tries < 60; r++)
		for (cy = y - r; cy <= y + r; cy++)
			for (cx = x - r; cx <= x + r; cx++) {
				int land = 0;
				if (planDist(cx, cy, x, y) != r || cx < 0 || cy < 0 || cx >= w->gw || cy >= w->gh || !(w->ground[cy * w->gw + cx] & GROUND_WATER)) continue;
				for (dy = -1; dy <= 1 && !land; dy++) for (dx = -1; dx <= 1 && !land; dx++) {
					int nx = cx + dx, ny = cy + dy, q = ny * w->gw + nx;
					land = nx >= 0 && ny >= 0 && nx < w->gw && ny < w->gh && !(w->ground[q] & GROUND_WATER) && !w->blocked[q];
				}
				if (!land) continue;
				if (++tries > 60) return 0;
				if (simPathLength(s, i, cx, cy) >= 0) { *bx = cx; *by = cy; return 1; }
			}
	return 0;
}

/* Unit i cannot walk to (x, y): over the water by a Ferry, as a person would, to the Ferry's dock
 * it can walk to and on board when the Ferry comes in (its riders get out at the far dock). 1 if
 * it is on its way or aboard, 0 when no Ferry helps. */
static int planFerry(Sim *s, int p, int i, int x, int y)
{
	const World *w = s->world;
	Unit *u = &s->unit[i];
	int f, best = -1, bf = -1, bx = 0, by = 0;
	(void)x; (void)y;                                  /* any crossing will do: the far side is where it cannot walk to */
	if (u->state == UNIT_ABOARD) return s->unit[u->aboard - 1].ferry != 0;
	if (u->job == JOB_BOARD) return 1;
	for (f = 0; f < s->nUnit; f++) {
		const Unit *v = &s->unit[f];
		int d, nd = 0, dk[4][2], L[4], near = -1, far = 0;
		if (!v->ferry || v->state != UNIT_ALIVE || (v->owner && v->owner != p)) continue;
		for (d = 0; d < 8; d += 2) {                      /* its docks: pieces of class 5 type 5 straight out from it */
			int k, dx = d == 2 ? 1 : d == 6 ? -1 : 0, dy = d == 0 ? -1 : d == 4 ? 1 : 0;
			for (k = 1; k < w->gw; k++) {
				int qx = v->sx + dx * k, qy = v->sy + dy * k, j, dock = 0;
				if (qx < 0 || qy < 0 || qx >= w->gw || qy >= w->gh) break;
				for (j = 0; j < w->nThing && !dock; j++) dock = w->thing[j].kind == THING_WALL && w->thing[j].type == 5 && w->thing[j].x / WORLD_SQ == qx && w->thing[j].y / WORLD_SQ == qy;
				if (!dock) continue;
				dk[nd][0] = qx; dk[nd][1] = qy; L[nd] = simPathLength(s, i, qx, qy); nd++;
				break;
			}
		}
		for (d = 0; d < nd; d++) { if (L[d] >= 0 && (near < 0 || L[d] < L[near])) near = d; far += L[d] < 0; }
		if (near < 0 || !far) continue;                   /* a crossing: one dock it can walk to and one it cannot */
		if (best < 0 || L[near] < best) { best = L[near]; bf = f; bx = dk[near][0]; by = dk[near][1]; }
	}
	if (bf < 0 || s->resources[p] < FERRY_FARE) return 0;
	if (planDist(u->sx, u->sy, bx, by) > 2) { if (planIdle(u) || u->npath) simUnitMove(s, i, bx, by); }
	else simOrderBoard(s, p, i, bf);                     /* by the dock: on board as it comes in (from two squares: one that only stood there, on the ground the Ferry lies on, kept it from docking) */
	return 1;
}

/* Walled in by crystals (Shama'Li 6: the leader and a worker start inside a ring of them, the mark
 * outside; crystals cannot be walked on, as in the game): a Courthouse where there is room, then
 * the worker mines the crystal nearest the mark of those it can get beside, one after another,
 * until the leader has a way. 1 while it is at that (the worker is then its own, not the
 * computer helper's). */
static int planDigging;
static int planDigOut1(Sim *s, const Victory *v, int p, int leader);
static int planDigOut(Sim *s, const Victory *v, int p, int leader) { return planDigging = planDigOut1(s, v, p, leader); }
static int planDigOut1(Sim *s, const Victory *v, int p, int leader)
{
	const World *w = s->world;
	int i, k, wk = -1, court = 0, x, y, best = -1; long bd = 0;
	static uint32_t tried;
	if (leader < 0 || v->markX < 0 || simPathLength(s, leader, v->markX, v->markY) >= 0) return 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner == p && simAlive(u) && !u->recruit && !simIsVehicle(u->type) && (s->stats[u->type].group == 2 || s->stats[u->type].group == 3) && (wk < 0 || i + 1 == planKeep)) wk = i;
	}
	if (wk < 0) return 0;
	planKeep = wk + 1;
	for (k = 0; k < w->nThing; k++) court |= w->thing[k].kind == THING_BUILDING && w->thing[k].owner == p && w->thing[k].type < 24 && w->thing[k].type % 6 == 0;
	for (k = 0; k < SIM_MAXSITES; k++) court |= s->site[k].owner == p && s->site[k].state != 0 && s->site[k].type % 6 == 0;
	if (!court) {                                        /* the nearest place whose doorstep it can walk to (or it shuts itself in); the leader steps out of the way */
		int type = planRace(s->unit[wk].type) * 6, d, ddx, ddy;
		if (type < 0 || s->unit[wk].site || !simDoorOffset(type, &ddx, &ddy)) return 1;
		for (d = 2; d <= 14; d++)
			for (y = s->unit[wk].sy - d; y <= s->unit[wk].sy + d; y++)
				for (x = s->unit[wk].sx - d; x <= s->unit[wk].sx + d; x++)
					if ((abs(x - s->unit[wk].sx) == d || abs(y - s->unit[wk].sy) == d) && x >= 0 && y >= 0 && simCanPlace(s, type, x, y, wk) &&
					    simPathLength(s, wk, x + ddx, y + ddy + 2) >= 0 && simPathLength(s, wk, x, y) >= 0 && simPathLength(s, wk, x + 2 * ddx, y) >= 0 &&
					    simPathLength(s, wk, x, y + ddy) >= 0 && simPathLength(s, wk, x + 2 * ddx, y + ddy) >= 0 && simOrderBuild(s, p, wk, type, x, y) == 0) return 1;   /* and all of it on the worker's own ground */
		if (planIdle(&s->unit[leader])) {                /* none: the leader to the corner of its ground farthest down and right, and try again */
			int bx = -1, by = -1;
			for (y = s->unit[leader].sy - 12; y <= s->unit[leader].sy + 12; y++)
				for (x = s->unit[leader].sx - 12; x <= s->unit[leader].sx + 12; x++)
					if (x >= 0 && y >= 0 && x < w->gw && y < w->gh && (bx < 0 || x + y > bx + by) && simPathLength(s, leader, x, y) >= 0) { bx = x; by = y; }
			if (bx >= 0 && (bx != s->unit[leader].sx || by != s->unit[leader].sy)) simUnitMove(s, leader, bx, by);
		}
		return 1;
	}
	if (s->unit[wk].site) return 1;                      /* still building it */
	if (s->unit[wk].job == JOB_MINE || s->unit[wk].job == JOB_HOME) {   /* at it: on to the next when this crystal is gone */
		if (s->unit[wk].job == JOB_HOME || w->blocked[s->unit[wk].srcy * w->gw + s->unit[wk].srcx]) return 1;
	}
	if (tried && s->tick - tried < 4 * SIM_HZ) return 1;
	tried = s->tick ? s->tick : 1;
	{	/* the ground the worker can walk over from where it stands, then the crystal beside it nearest the mark */
		static uint8_t seen[256 * 256]; static int stack[256 * 256];
		int top = 0, n = w->gw * w->gh;
		if (n > 256 * 256) return 1;
		memset(seen, 0, (size_t)n);
		seen[s->unit[wk].sy * w->gw + s->unit[wk].sx] = 1; stack[top++] = s->unit[wk].sy * w->gw + s->unit[wk].sx;
		if (!seen[s->unit[leader].sy * w->gw + s->unit[leader].sx]) { seen[s->unit[leader].sy * w->gw + s->unit[leader].sx] = 1; stack[top++] = s->unit[leader].sy * w->gw + s->unit[leader].sx; }   /* and the leader, shut in with it (the worker may stand inside what it built) */
		while (top) {
			int q = stack[--top], qx = q % w->gw, qy = q / w->gw, dx, dy;
			for (dy = -1; dy <= 1; dy++)
				for (dx = -1; dx <= 1; dx++) {
					int nx = qx + dx, ny = qy + dy, c = ny * w->gw + nx;
					long ddx = nx - v->markX, ddy = ny - v->markY, d = ddx * ddx + ddy * ddy;
					if ((!dx && !dy) || nx < 0 || ny < 0 || nx >= w->gw || ny >= w->gh || seen[c]) continue;
					if ((w->ground[c] & GROUND_CRYSTAL) && w->blocked[c]) { if (s->left[c] > 0 && (best < 0 || d < bd)) { best = c; bd = d; } continue; }   /* a standing crystal; its debris can be walked over */
					if (dx && dy) continue;                       /* straight steps only: no squeezing between two corners */
					if ((w->blocked[c] || (w->ground[c] & (GROUND_FOREST | GROUND_WATER))) && !(s->unit[wk].in[2] && nx >= s->unit[wk].in[0] && ny >= s->unit[wk].in[1] && nx < s->unit[wk].in[2] && ny < s->unit[wk].in[3])) continue;   /* the building it stands in (the Courthouse it has just built) it can cross */
					seen[c] = 1; stack[top++] = c;
				}
		}
	}
	if (best >= 0) simOrderMine(s, p, wk, best % w->gw, best / w->gw);
	return 1;
}

static void planStep(Sim *s, const Victory *v, int p)
{
	const Goals *g = &v->goals;
	int i, j, leader = -1, nf = 0, lx = -1, ly = -1, cx, cy, hunt = 0, k, threat, others = 0;
	if (s->tick % (2 * SIM_HZ)) return;
	for (i = 0; i < s->nUnit; i++) {                    /* a creature that goes for one of ours or for a building of ours: the idle fighters near it are sent at it,
	                                                       as a person would; nobody takes on a creature unbidden (Tha'Roon 5: one at the Courthouse's door kept the workers out) */
		const Unit *c = &s->unit[i];
		if (c->owner || c->state != UNIT_ALIVE || s->stats[c->type].group != 11) continue;
		if (!(c->target && s->unit[c->target - 1].owner == p) && !(c->targetB && s->world->thing[c->targetB - 1].owner == p)) continue;
		for (j = 0; j < s->nUnit; j++) {
			const Unit *u = &s->unit[j];
			if (u->owner == p && u->state == UNIT_ALIVE && planFighter(s, u) && planIdle(u) && planDist(u->sx, u->sy, c->sx, c->sy) <= 15) simUnitAttack(s, j, i);
		}
	}
	if (getenv("PLAN_ITEMS") && s->tick % (60 * SIM_HZ) == 0 && g->gatherKind >= 0) {   /* where the wanted things are, each minute */
		printf("  %u s: want %d of kind %d type %d at %d,%d (r %d)\n", s->tick / SIM_HZ, g->gatherCount, g->gatherKind, g->gatherType, v->markX, v->markY, g->radius);
		for (j = 0; j < s->world->nThing; j++) {
			const Thing *t = &s->world->thing[j];
			if (t->kind == THING_FEATURE && s->item[j] == g->gatherType) printf("    lying: thing %d at %d,%d hidden %d\n", j, t->x / WORLD_SQ, t->y / WORLD_SQ, t->hidden);
		}
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (!simAlive(u)) continue;
			for (k = 0; k < 2; k++) if (u->item[k] && s->item[u->item[k] - 1] == g->gatherType) printf("    carried: unit %d type %d owner %d at %d,%d\n", i, u->type, u->owner, u->sx, u->sy);
			if ((g->gatherKind == 2 && u->type == g->gatherType) || (g->gatherKind == 3 && u->type == g->gatherType + SIM_VEHICLE)) printf("    unit %d type %d owner %d at %d,%d job %d path %d\n", i, u->type, u->owner, u->sx, u->sy, u->job, u->npath);
			if (u->owner == p) printf("    own %d type %d at %d,%d job %d path %d target %d free %d state %d aboard %d\n", i, u->type, u->sx, u->sy, u->job, u->npath, u->target, simFreeSlots(s, u), u->state, u->aboard);
		}
	}
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != p || !simAlive(u) || u->recruit) continue;
		if (!simIsVehicle(u->type) && s->stats[u->type].group == 1 && leader < 0) { leader = i; lx = u->sx; ly = u->sy; }
		if (planFighter(s, u)) nf++;
		others++;
	}
	for (i = 0; i < s->nUnit; i++) {                     /* our vehicles with riders: to the mark if they can get there, then everybody out */
		Unit *u = &s->unit[i];
		if (u->owner != p || !simAlive(u) || !simIsVehicle(u->type) || !simPassengers(u) || !planIdle(u) || u->ferry) continue;   /* a Ferry goes its own way */
		if (!g->reach && others <= 2 && simPassengers(u) == 1 && leader >= 0 && s->unit[leader].state == UNIT_ABOARD) continue;   /* only the leader aboard, with nowhere it must go: it stays safe */
		int bx, by, tx = v->markX, ty = v->markY;
		if (tx < 0 && leader >= 0) { tx = lx; ty = ly; }
		if (tx >= 0 && planDist(u->sx, u->sy, tx, ty) > 3 && simPathLength(s, i, tx, ty) >= 0) simUnitMove(s, i, tx, ty);
		else if (simOrderUnload(s, p, i) != 0 && tx >= 0 && planShore(s, i, tx, ty, &bx, &by) && (bx != u->sx || by != u->sy)) simUnitMove(s, i, bx, by);   /* no room here: to the shore nearest the mark */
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
	if (g->reach && leader >= 0 && v->markX >= 0) {   /* the escort is with it: four fighters within 8, or all there are (Shama'Li 7: the leader starts alone, the army across the enemy) */
		int with = 0;
		for (i = 0; i < s->nUnit; i++) with += s->unit[i].owner == p && planFighter(s, &s->unit[i]) && planDist(s->unit[i].sx, s->unit[i].sy, lx, ly) <= 8;
		if (others <= 1 || (threat < 0 && (with >= 4 || with >= nf || s->tick > 10u * 60 * SIM_HZ))) { if (planIdle(&s->unit[leader])) simUnitMove(s, leader, v->markX, v->markY); }
		else if (s->unit[leader].npath && threat < 0) simUnitMove(s, leader, lx, ly);   /* waits for them */
	}
	if (planDigOut(s, v, p, leader)) return;
	/* things to gather */
	if (planKeep && (planKeep > s->nUnit || !simAlive(&s->unit[planKeep - 1]) || s->unit[planKeep - 1].owner != p)) planKeep = 0;
	if (g->gatherKind >= 0 && planGatherAt(s, v, &cx, &cy)) {
		if (g->gatherKind == 5 || g->gatherKind == 6) {
			for (i = 0; i < s->nUnit; i++) {             /* carriers take it there */
				Unit *u = &s->unit[i];
				if (u->owner != p || !simAlive(u) || !planIdle(u)) continue;
				for (j = 0; j < 2; j++) if (u->item[j] && s->item[u->item[j] - 1] == g->gatherType) break;
				if (j < 2) planKeep = i + 1;
				if (j < 2 && planDist(u->sx, u->sy, cx, cy) > g->radius / 2) {
					int wall = planWallIn(s, i, cx, cy);
					if (wall >= 0) planBreak(s, p, i, wall); else simUnitMove(s, i, cx, cy);   /* walled in: through the nearest wall */
				}
			}
			for (j = 0; j < s->world->nThing; j++) {     /* items lying elsewhere: the nearest idle unit with room fetches each */
				const Thing *t = &s->world->thing[j];
				int best = -1, bd = 0, taken = 0;
				if (t->kind != THING_FEATURE || s->item[j] != g->gatherType || t->hidden) continue;
				if (planDist(t->x / WORLD_SQ, t->y / WORLD_SQ, cx, cy) <= g->radius) continue;
				{	/* a creature by it: the fighters kill it first, or the leader when there are none and it is clearly the stronger */
					int c = planGuard(s, t->x / WORLD_SQ, t->y / WORLD_SQ), sent = 0;
					if (c >= 0) {
						for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == p && planFighter(s, &s->unit[i]) && planIdle(&s->unit[i])) { simUnitAttack(s, i, c); sent++; }
						if (!sent && !nf && leader >= 0 && planIdle(&s->unit[leader]) && 2 * s->unit[leader].hp >= 3 * s->unit[c].hp) { simUnitAttack(s, leader, c); sent++; }
						if (sent || nf) continue;
					}
				}
				for (i = 0; i < s->nUnit && !taken; i++) if (s->unit[i].owner == p && s->unit[i].job == JOB_TAKE && s->unit[i].takeT == j + 1) { taken = 1; planKeep = i + 1; }
				if (taken) continue;
				for (i = 0; i < s->nUnit; i++) {
					const Unit *u = &s->unit[i];
					int d;
					if (u->owner != p || !simAlive(u) || u->recruit || i == leader || simIsVehicle(u->type) || !(planIdle(u) || planBusyBuilding(u)) || !simFreeSlots(s, u)) continue;
					d = planDist(u->sx, u->sy, t->x / WORLD_SQ, t->y / WORLD_SQ) + (planIdle(u) ? 0 : 1000);   /* an idle one first, else a builder */
					if (best < 0 || d < bd) { best = i; bd = d; }
				}
				if (best < 0 && others <= 1 && leader >= 0 && planIdle(&s->unit[leader]) && simFreeSlots(s, &s->unit[leader]) && planGuard(s, t->x / WORLD_SQ, t->y / WORLD_SQ) < 0) {   /* nobody else left: the leader goes, if it is not far */
					int L = simPathLength(s, leader, t->x / WORLD_SQ, t->y / WORLD_SQ);
					if (L >= 0 && L <= 60) best = leader;
				}
				if (best >= 0 && simOrderTake(s, p, best, j) == 0) planKeep = best + 1;
			}
		} else if (g->gatherKind == 2 || g->gatherKind == 3)   /* units (or vehicles) of the type to the place */
			for (i = 0; i < s->nUnit; i++) {
				Unit *u = &s->unit[i];
				int type = g->gatherType + (g->gatherKind == 3 ? SIM_VEHICLE : 0);
				if (u->type != type || !simAlive(u)) continue;
				if (!u->owner && u->type < 12) {          /* a creature to capture (Tha'Roon 4's Rubble Fiend): a caster who knows Command Voice walks up and casts it */
					int c = -1, bd = 0;
					for (j = 0; j < s->nUnit; j++) {
						const Unit *w = &s->unit[j];
						int d;
						if (w->owner != p || !simAlive(w) || w->recruit || !(simKnownSpells(s, j) >> SPELL_COMMAND_VOICE & 1)) continue;
						d = planDist(w->sx, w->sy, u->sx, u->sy);
						if (c < 0 || d < bd) { c = j; bd = d; }
					}
					if (getenv("PLAN_ITEMS") && s->tick % (60 * SIM_HZ) == 0) printf("  %u s: capture unit %d: caster %d (cast %d)\n", s->tick / SIM_HZ, i, c, c >= 0 ? s->unit[c].cast : -1);
					if (c >= 0 && bd <= 8) {                 /* there: the escort wears it down (the weaker, the likelier the spell: 100 - hp / 2 in 100), then stands off with some to spare */
						for (j = 0; j < s->nUnit; j++) {
							Unit *e = &s->unit[j];
							if (e->owner != p || j == c || !planFighter(s, e) || planDist(e->sx, e->sy, u->sx, u->sy) > 10) continue;
							if (u->hp > 65) { if (planIdle(e)) simUnitAttack(s, j, i); }
							else if (planDist(e->sx, e->sy, u->sx, u->sy) <= 6 && leader >= 0)   /* worn down: off out of its reach, homewards, while the caster casts */
								simUnitMove(s, j, u->sx + (lx > u->sx ? 8 : lx < u->sx ? -8 : 0), u->sy + (ly > u->sy ? 8 : ly < u->sy ? -8 : 0));
							else if (e->target == i + 1) simUnitMove(s, j, e->sx, e->sy);
						}
					}
					if (c >= 0 && !s->unit[c].cast) {
						int nesc = 0;
						for (j = 0; j < s->nUnit; j++) nesc += s->unit[j].owner == p && j != c && planFighter(s, &s->unit[j]) && planDist(s->unit[j].sx, s->unit[j].sy, u->sx, u->sy) <= 10;
						int r = bd <= 3 && (u->hp <= 65 || !nesc) && s->tick >= s->unit[c].stunUntil ? simOrderCast(s, p, c, SPELL_COMMAND_VOICE, i, -1, -1) : -1;
						if (s->unit[c].mana < s->spell[SPELL_COMMAND_VOICE].cost && bd <= 6 && leader >= 0)   /* not enough mana yet: it backs off too and comes again */
							simUnitMove(s, c, u->sx + (lx > u->sx ? 8 : lx < u->sx ? -8 : 0), u->sy + (ly > u->sy ? 8 : ly < u->sy ? -8 : 0));
						if (getenv("PLAN_ITEMS") && r != -1) printf("  %u s: unit %d (mana %d) casts Command Voice at unit %d (hp %d): %d\n", s->tick / SIM_HZ, c, s->unit[c].mana, i, u->hp, r);
						int bx = -1, by = -1, dx, dy;
						for (dy = -2; dy <= 2 && bx < 0 && r; dy++) for (dx = -2; dx <= 2 && bx < 0; dx++)   /* a square by it the caster can get to */
							if ((dx || dy) && simPathLength(s, c, u->sx + dx, u->sy + dy) >= 0) { bx = u->sx + dx; by = u->sy + dy; }
						if (bx < 0 && r) {                    /* too far to find a way from here: by a bridge of ours, the last piece laid, first */
							for (j = s->world->nThing - 1; j >= 0 && bx < 0; j--) {
								const Thing *t = &s->world->thing[j];
								if (t->kind == THING_BRIDGE && t->owner == p && !t->hidden && planDist(s->unit[c].sx, s->unit[c].sy, t->x / WORLD_SQ, t->y / WORLD_SQ) > 2) { bx = t->x / WORLD_SQ; by = t->y / WORLD_SQ; }
							}
						}
						if (r && bx >= 0 && bd > 3 && s->unit[c].mana >= s->spell[SPELL_COMMAND_VOICE].cost) {   /* once there is a way (a bridge laid first) and it has the mana, with the fighters along: it waits for them */
							int nf2 = 0, near = 0;
							for (j = 0; j < s->nUnit; j++) {
								Unit *e = &s->unit[j];
								if (e->owner != p || j == c || !planFighter(s, e)) continue;
								nf2++;
								if (planDist(e->sx, e->sy, s->unit[c].sx, s->unit[c].sy) <= 5) near++;
								else if (planIdle(e) || e->npath) simUnitMove(s, j, s->unit[c].sx, s->unit[c].sy);
							}
							if (2 * near >= nf2) { if (planIdle(&s->unit[c])) simUnitMove(s, c, bx, by); }
							else if (s->unit[c].npath) simUnitMove(s, c, s->unit[c].sx, s->unit[c].sy);
						}
						if (getenv("PLAN_ITEMS") && s->tick % (60 * SIM_HZ) == 0) printf("  %u s: caster %d at %d,%d, %d from unit %d at %d,%d; goes to %d,%d\n", s->tick / SIM_HZ, c, s->unit[c].sx, s->unit[c].sy, bd, i, u->sx, u->sy, bx, by);
						planKeep = c + 1;
					}
					continue;
				}
				if (u->owner == 9 || u->owner == 10) {   /* still to be won over: somebody walks up to it (one that must live, once there is an army) */
					int sent = 0;
					if (g->keyType == u->type && !g->keyWins && nf < 6 && s->tick < 10u * 60 * SIM_HZ && (leader < 0 || planDist(lx, ly, u->sx, u->sy) > 20)) continue;   /* one that must live: once there is an army, at once when it is near, else after ten minutes (Shama'Li 3: Adonna waits by a party of three that trains nobody) */
					int guard = g->keyType == u->type ? planFoe(s, p, u->sx, u->sy, 10, NULL, v) : -1, there = 0, all = 0;   /* one that must live: its captors near it go first (Shama'Li 4: the rebels kill the Druid the moment he is ours) */
					if (guard >= 0) {                        /* together: the fighters that can get to them wait till eight (or all there are) can */
						for (j = 0; j < s->nUnit; j++) {
							const Unit *e = &s->unit[j];
							if (e->owner != p || !planFighter(s, e)) continue;
							all++;
							if (e->state != UNIT_ABOARD && e->job != JOB_BOARD && simPathLength(s, j, s->unit[guard].sx, s->unit[guard].sy) >= 0) there++;
						}
					}
					for (j = 0; j < s->nUnit; j++) {
						Unit *e = &s->unit[j];
						if (e->owner != p || !planFighter(s, e) || !(planIdle(e) || e->state == UNIT_ABOARD || e->job == JOB_BOARD)) continue;
						if (guard >= 0 && e->state != UNIT_ABOARD && e->job != JOB_BOARD && simPathLength(s, j, s->unit[guard].sx, s->unit[guard].sy) >= 0) {
							if (planIdle(e) && there >= (all < 8 ? all : 8)) simUnitAttack(s, j, guard);
							sent++; continue;
						}
						if (e->state == UNIT_ABOARD || e->job == JOB_BOARD || simPathLength(s, j, u->sx, u->sy) < 0) {   /* cannot walk there: through a wall round it, else over the water first (Shama'Li 4: the Druid penned in across the sea) */
							int wall = e->state == UNIT_ABOARD || e->job == JOB_BOARD ? -1 : planWallIn(s, j, u->sx, u->sy);
							if (wall >= 0 && guard < 0) { if (planIdle(e)) planBreak(s, p, j, wall); sent++; continue; }
							if (wall >= 0) { if (planIdle(e) && planDist(e->sx, e->sy, u->sx, u->sy) > 14) simUnitMove(s, j, u->sx + (e->sx > u->sx ? 12 : -12), u->sy + (e->sy > u->sy ? 12 : -12)); sent++; continue; }   /* there, but its captors not all found yet: wait near */
							if (planFerry(s, p, j, u->sx, u->sy)) { sent++; continue; }
						}
						if (planIdle(e)) { simUnitMove(s, j, u->sx, u->sy); sent++; }
					}
					if (!sent && !nf && leader >= 0 && planIdle(&s->unit[leader])) simUnitMove(s, leader, u->sx, u->sy);
					continue;
				}
				if (u->owner != p) continue;
				planKeep = i + 1;
				if (planDist(u->sx, u->sy, cx, cy) <= g->radius / 2) continue;
				if ((u->state == UNIT_ABOARD || simPathLength(s, i, cx, cy) < 0) && planFerry(s, p, i, cx, cy)) continue;   /* over the water first */
				{	/* a convoy: it waits while an enemy is near or its escort is behind; the escort keeps up */
					int foe, lag = 0, esc = 0;
					planConvoy = u;
					foe = planFoe(s, p, u->sx, u->sy, s->stats[u->type].melee || s->stats[u->type].ranged ? 8 : 12, planThreat, v);   /* one that cannot fight stops further off */
					for (j = 0; j < s->nUnit; j++) {
						Unit *e = &s->unit[j];
						if (j == i || e->owner != p || !(planFighter(s, e) || (j == leader && !g->reach && nf < 3 && (s->stats[e->type].melee || s->stats[e->type].ranged)))) continue;   /* a small army: the leader escorts too */
						if (e->state == UNIT_ABOARD || simPathLength(s, j, u->sx, u->sy) < 0) continue;   /* across the water from it: no escort */
						esc++;
						if (foe >= 0) { if (planIdle(e)) simUnitAttack(s, j, foe); continue; }
						if (planDist(e->sx, e->sy, u->sx, u->sy) > 4) { lag++; if (!e->target) simUnitMove(s, j, u->sx, u->sy); }
					}
					if (foe >= 0 || (esc && 2 * lag > esc)) { if (u->npath) simUnitMove(s, i, u->sx, u->sy); continue; }
					if (planIdle(u) || planBusyBuilding(u) || u->npath) { u->site = 0; if (!u->npath) simUnitMove(s, i, cx, cy); }
				}
			}
	}
}

#endif
