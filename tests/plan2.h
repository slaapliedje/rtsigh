/* The War Wind II campaign check's player for the human's side (tests/sweep2.c, SWEEP_PLAY): the
 * game's own computer player keeps the economy going, and this plays the map's goal record on top
 * of it, every two seconds: it defends the leader, frees the captives, hunts what has to go (units
 * of a race or side, given objects, the buildings of a side, the creatures) once it has an army,
 * puts up the buildings asked for, takes the leader to the end marker, and brings the units,
 * buildings and things asked for to theirs. It sees the whole map (no fog). A stand-in for a
 * person, to find which maps can be won and what happens when they are; not part of the engine. */
#ifndef RTSIGH_PLAN2_H
#define RTSIGH_PLAN2_H
#include "../engine/sim.h"
#include "../engine/victory.h"
#include <stdlib.h>
#include <stdio.h>

static int p2Dist(int ax, int ay, int bx, int by) { int dx = abs(ax - bx), dy = abs(ay - by); return dx > dy ? dx : dy; }
static int p2Idle(const Unit *u) { return !u->target && !u->targetB && !u->npath && u->nx < 0 && !u->job && !u->cast; }
static int p2Race(const Sim *s, int t) { unsigned f = s->stats[t].flags >> 16; return f & 0x80 ? 0 : f & 0x100 ? 2 : f & 0x200 ? 3 : f & 0x40 ? 1 : 4; }   /* as victory.c */
static int p2Side(int t) { static const uint8_t town[10] = { 3, 1, 1, 2, 2, 3, 1, 1, 2, 2 }; return t >= 86 && t < 96 ? town[t - 86] : simSide2(t); }

static int p2Fighter(const Sim *s, int p, int i, int leader)
{
	const Unit *u = &s->unit[i];
	return i != leader && u->owner == p && simAlive(u) && !u->recruit && !u->aboard && (s->stats[u->type].melee || s->stats[u->type].ranged);
}

/* An enemy unit the record wants gone. */
static int p2WantUnit(const Sim *s, const Victory *v, int p, const Unit *u)
{
	const uint8_t *r = v->goal2; int k;
	if (!simAlive(u) || u->recruit || u->type >= 104 || u->owner == p || (u->owner >= 1 && u->owner <= 8 && simAllied(s, p, u->owner))) return 0;
	for (k = 0; k < 3; k++) if ((r[160 + 2 * k] == 1 || r[160 + 2 * k] == 2) && r[161 + 2 * k] == u->type && v->level2 != 46) return 1;
	if (r[260] && u->type < 12 && !u->owner) return 1;
	if (u->owner < 1 || u->owner > 8 || s->stats[u->type].cls != 1) return 0;
	for (k = 0; k < 4; k++) if (r[49 + k] == p2Race(s, u->type)) return 1;
	for (k = 0; k < 3; k++) if (r[53 + k] == p2Side(u->type)) return 1;
	return 0;
}

static int p2WantBuilding(const Sim *s, const Victory *v, int p, int i)
{
	const uint8_t *r = v->goal2; const Thing *t = &s->world->thing[i]; int k;
	if (t->kind != THING_BUILDING || t->type >= 45 || s->bhp[i] <= 0 || t->owner == p || (t->owner >= 1 && t->owner <= 8 && simAllied(s, p, t->owner))) return 0;
	for (k = 0; k < 3; k++) if (r[160 + 2 * k] == 3 && r[161 + 2 * k] == t->type) return 1;
	for (k = 0; k < 3; k++) if (r[257 + k] != 255 && t->owner == k + 2) return 1;
	return 0;
}

/* Where the record's end marker is: the four maps with places of their own, else the map's. */
static int p2Mark(const Victory *v, int *x, int *y)
{
	switch (v->level2) {
	case 5: *x = 2; *y = 51; return 1;
	case 42: *x = 121; *y = 21; return 1;
	case 44: *x = 109; *y = 5; return 1;
	case 48: *x = 99; *y = 101; return 1;
	}
	*x = v->markX; *y = v->markY;
	return *x >= 0;
}

/* The nearest wanted unit (units) or building that unit `from` has a way to: up to four of the
 * nearest are tried. */
static int p2Nearest(const Sim *s, const Victory *v, int p, int from, int units)
{
	int i, n = 0, tries, x = s->unit[from].sx, y = s->unit[from].sy;
	static int cand[4096], dist[4096];
	for (i = 0; units && i < s->nUnit && n < 4096; i++)
		if (p2WantUnit(s, v, p, &s->unit[i])) { cand[n] = i; dist[n++] = p2Dist(x, y, s->unit[i].sx, s->unit[i].sy); }
	for (i = 0; !units && i < s->world->nThing && n < 4096; i++)
		if (p2WantBuilding(s, v, p, i)) { cand[n] = i; dist[n++] = p2Dist(x, y, s->world->thing[i].x / WORLD_SQ, s->world->thing[i].y / WORLD_SQ); }
	for (tries = 0; tries < 4 && n; tries++) {
		int b = 0, k, tx, ty;
		for (k = 1; k < n; k++) if (dist[k] < dist[b]) b = k;
		if (units) { tx = s->unit[cand[b]].sx; ty = s->unit[cand[b]].sy; }
		else { tx = s->world->thing[cand[b]].x / WORLD_SQ - 1; ty = s->world->thing[cand[b]].y / WORLD_SQ - 1; }
		if (dist[b] <= 1 || simPathLength(s, from, tx, ty) >= 0) return cand[b];
		cand[b] = cand[n - 1]; dist[b] = dist[n - 1]; n--;
	}
	return -1;
}

/* An enemy within r of (x, y) that is after us or could be: any unit of a hostile player. */
static int p2Threat(const Sim *s, int p, int x, int y, int r)
{
	int i, best = -1, bd = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i]; int d;
		if (!simAlive(u) || u->recruit || u->owner == p || u->owner > 8 || (u->owner && simAllied(s, p, u->owner))) continue;
		if (!u->owner && !(u->target && s->unit[u->target - 1].owner == p)) continue;   /* creatures: only those after us */
		if (!s->stats[u->type].melee && !s->stats[u->type].ranged) continue;
		d = p2Dist(x, y, u->sx, u->sy);
		if (d <= r && (best < 0 || d < bd)) { best = i; bd = d; }
	}
	return best;
}

/* One of the record's buildings: a site of ours of the type going up gets idle builders (up to
 * three), one of player 10's gets a unit walking up to it, else one is put up near (x, y). */
static void p2Build(Sim *s, int p, int type, int x, int y, int leader)
{
	int i, j, r, dx, dy, at = 0;
	for (j = 0; j < SIM_MAXSITES; j++) {
		const Site *st = &s->site[j]; int n = 0;
		if ((st->state != SITE_RISING && st->state != SITE_WAITING) || st->owner != p || st->type != type) continue;
		for (i = 0; i < s->nUnit; i++) n += s->unit[i].owner == p && simAlive(&s->unit[i]) && s->unit[i].site == j + 1;
		for (i = 0; i < s->nUnit && n < 3; i++) {
			const Unit *u = &s->unit[i];
			if (u->owner != p || !simAlive(u) || u->recruit || u->aboard || i == leader || !p2Idle(u)) continue;
			if (simOrderResume(s, p, i, j) == 0) n++;
		}
		return;
	}
	for (j = 0; j < s->world->nThing; j++) {
		const Thing *t = &s->world->thing[j]; int best = -1, bd = 0;
		if (t->kind != THING_BUILDING || t->owner != 10 || t->type != type || s->bhp[j] <= 0) continue;
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i]; int d;
			if (u->owner != p || !simAlive(u) || u->recruit || u->aboard || i == leader) continue;
			d = p2Dist(u->sx, u->sy, t->x / WORLD_SQ - 1, t->y / WORLD_SQ - 1);
			if (best < 0 || d < bd) { best = i; bd = d; }
		}
		if (best >= 0 && p2Idle(&s->unit[best])) simUnitMove(s, best, t->x / WORLD_SQ - 1, t->y / WORLD_SQ - 1);
		at = 1;
	}
	if (at) return;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner == p && simAlive(u) && u->site && s->site[u->site - 1].type == type) return;   /* one going up */
	}
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != p || !simAlive(u) || u->recruit || u->aboard || i == leader || !p2Idle(u)) continue;
		for (r = 2; r < 14; r++)
			for (dy = -r; dy <= r; dy++)
				for (dx = -r; dx <= r; dx++) {
					if (abs(dx) != r && abs(dy) != r) continue;
					if (!simCanPlace(s, type, x + dx, y + dy, i)) continue;
					if (simOrderBuild(s, p, i, type, x + dx, y + dy) == 0) return;
					goto nextUnit;                      /* this one may not build it */
				}
	nextUnit:;
	}
}

static void p2Step(Sim *s, const Victory *v, int p)
{
	const uint8_t *r = v->goal2;
	int i, j, k, leader = simLeader2(s, p), nf = 0, others = 0, lx = -1, ly = -1, mx, my, threat = -1, hunting, rescue = r[261] != 255;
	int reach = r[166] || (v->hasAlt2 && v->alt2[166]);
	if (s->tick % (2 * SIM_HZ)) return;
	if (leader >= 0 && !simAlive(&s->unit[leader])) leader = -1;
	if (leader >= 0) { lx = s->unit[leader].sx; ly = s->unit[leader].sy; }
	if (getenv("PLAY_LEADER") && leader >= 0) {             /* the leader every two seconds, and who hurt it last */
		const Unit *L = &s->unit[leader];
		printf("  %u s: leader %d type %d at %d,%d hp %d target %d path %d", s->tick / SIM_HZ, leader, L->type, L->sx, L->sy, L->hp, L->target, L->npath);
		if (L->hitBy) { const Unit *h = &s->unit[L->hitBy - 1]; printf("; hurt by %d type %d owner %d at %d,%d stance %d", L->hitBy - 1, h->type, h->owner, h->sx, h->sy, h->stance); }
		printf("\n");
	}
	for (i = 0; i < s->nUnit; i++) {
		nf += p2Fighter(s, p, i, leader);
		others += i != leader && s->unit[i].owner == p && simAlive(&s->unit[i]);
	}
	if (leader >= 0) threat = p2Threat(s, p, lx, ly, 8);
	hunting = nf >= 6 || s->tick > 10u * 60 * SIM_HZ;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i]; int e;
		if (!p2Fighter(s, p, i, leader) || !p2Idle(u)) continue;
		if (threat >= 0) { simUnitAttack(s, i, threat); continue; }
		if (u->item[0] || u->item[1]) continue;           /* carrying: see below */
		if (rescue) {                                     /* walk up to the nearest captive */
			int best = -1, bd = 0, bx = 0, by = 0;
			for (j = 0; j < s->nUnit; j++) {
				const Unit *w = &s->unit[j]; int d;
				if (w->owner != 10 || !simAlive(w)) continue;
				d = p2Dist(u->sx, u->sy, w->sx, w->sy);
				if (best < 0 || d < bd) { best = j; bd = d; bx = w->sx; by = w->sy; }
			}
			for (j = 0; j < s->world->nThing; j++) {
				const Thing *t = &s->world->thing[j]; int d;
				if (t->kind != THING_BUILDING || t->owner != 10 || s->bhp[j] <= 0) continue;
				d = p2Dist(u->sx, u->sy, t->x / WORLD_SQ, t->y / WORLD_SQ);
				if (best < 0 || d < bd) { best = j; bd = d; bx = t->x / WORLD_SQ - 1; by = t->y / WORLD_SQ - 1; }
			}
			if (best >= 0 && bd > 1) { simUnitMove(s, i, bx, by); continue; }
		}
		if (reach && leader >= 0 && p2Dist(u->sx, u->sy, lx, ly) > 4) { simUnitMove(s, i, lx, ly); continue; }   /* escort first */
		if (hunting && (e = p2Nearest(s, v, p, i, 1)) >= 0) { simUnitAttack(s, i, e); continue; }
		if (hunting && (e = p2Nearest(s, v, p, i, 0)) >= 0) { simUnitAttackBuilding(s, i, e); continue; }
	}
	if (threat >= 0 && nf == 0)                           /* nobody to fight: the rest do */
		for (i = 0; i < s->nUnit; i++) {
			Unit *u = &s->unit[i];
			if (u->owner == p && simAlive(u) && !u->recruit && i != leader && p2Idle(u)) simUnitAttack(s, i, threat);
		}
	/* the leader to the marker: at once when it is on its own; else in hops of eight squares with
	 * its escort round it (four, or all it has), or after eight minutes */
	if (reach && leader >= 0 && p2Mark(v, &mx, &my) && p2Idle(&s->unit[leader]) && p2Dist(lx, ly, mx, my) > 1) {
		int near = 0, hx = mx, hy = my, d = p2Dist(lx, ly, mx, my);
		for (i = 0; i < s->nUnit; i++) near += p2Fighter(s, p, i, leader) && p2Dist(s->unit[i].sx, s->unit[i].sy, lx, ly) <= 6;
		if (others && d > 8) { hx = lx + (mx - lx) * 8 / d; hy = ly + (my - ly) * 8 / d; }
		int captive = 0;
		for (i = 0; i < s->nUnit && !captive; i++) captive = s->unit[i].owner == 10 && simAlive(&s->unit[i]);
		if (others == 0 && !captive) simUnitMove(s, leader, mx, my);
		else if (threat < 0 && (near >= (nf < 4 ? nf : 4) || s->tick > 8u * 60 * SIM_HZ)) simUnitMove(s, leader, hx, hy);
	}
	/* captives to free and nobody to fight (or nobody at all): the leader goes, first of all */
	if ((rescue || others == 0) && nf == 0 && leader >= 0 && threat < 0 && p2Idle(&s->unit[leader])) {
		int best = -1, bd = 0, bx = 0, by = 0;
		for (j = 0; j < s->nUnit; j++) {
			const Unit *w = &s->unit[j]; int d;
			if (w->owner != 10 || !simAlive(w)) continue;
			d = p2Dist(lx, ly, w->sx, w->sy);
			if (best < 0 || d < bd) { best = j; bd = d; bx = w->sx; by = w->sy; }
		}
		if (best >= 0 && bd > 1) simUnitMove(s, leader, bx, by);
	}
	/* buildings to have: near the leader (or the first building of ours) */
	{
		int bx = lx, by = ly, built[45] = { 0 }, going[45] = { 0 };
		for (j = 0; j < s->world->nThing; j++) {
			const Thing *t = &s->world->thing[j];
			if (t->kind != THING_BUILDING || t->owner != p || t->type >= 45 || s->bhp[j] <= 0) continue;
			if (simStanding2(s, j)) built[t->type]++; else going[t->type]++;
			if (bx < 0) { bx = t->x / WORLD_SQ; by = t->y / WORLD_SQ; }
		}
		for (k = 0; k < 45 && bx >= 0; k++) if (built[k] + going[k] < r[4 + k]) p2Build(s, p, k, bx, by, leader);
		if (getenv("PLAY_TRACE") && s->tick % (60 * SIM_HZ) == 0) {
			printf("  %u s: %d fighters, %d others, leader %d at %d,%d, resources %ld/%ld/%ld; built", s->tick / SIM_HZ, nf, others, leader, lx, ly, s->resources[p], s->supplies[p], s->butanium[p]);
			for (k = 0; k < 45; k++) if (built[k] || going[k] || r[4 + k]) printf(" %d:%d+%d/%d", k, built[k], going[k], r[4 + k]);
			printf("\n");
			for (j = 0; j < s->world->nThing && getenv("PLAY_TRACE")[0] == '2'; j++) {
				const Thing *t = &s->world->thing[j];
				if (t->kind == THING_BUILDING && t->type < 45 && r[4 + t->type]) printf("    building %d type %d owner %d at %d,%d hp %d finished %d standing %d\n", j, t->type, t->owner, t->x / WORLD_SQ, t->y / WORLD_SQ, s->bhp[j], simFinished(s, j), simStanding2(s, j));
			}
			for (j = 0; j < s->nUnit && getenv("PLAY_TRACE")[0] == '2'; j++) {
				const Unit *u = &s->unit[j];
				if (u->owner == p && simAlive(u)) printf("    unit %d type %d at %d,%d job %d site %d target %d repairs %d\n", j, u->type, u->sx, u->sy, u->job, u->site, u->target, simRepairs2(s, j));
				if (u->owner == p && simAlive(u) && u->target) { const Unit *e = &s->unit[u->target - 1]; printf("      its target: type %d owner %d at %d,%d hp %d state %d air %d aboard %d hidden %d stance %d\n", e->type, e->owner, e->sx, e->sy, e->hp, e->state, e->air, e->aboard, s->world->thing[e->thing].hidden, e->stance); printf("      way to it: %d\n", simPathLength(s, j, e->sx, e->sy)); }
			}
		}
	}
	/* things to bring to the marker */
	if (!p2Mark(v, &mx, &my)) return;
	for (k = 0; k < 10; k++) {
		const uint8_t *e = r + 167 + 9 * k; int kind = e[0], type = e[1], reachR = e[8] > 1 ? e[8] - 1 : 0;
		if (kind == 255 || !e[7]) continue;
		if (kind == 1 || kind == 2)                       /* our units or vehicles of the type, there */
			for (i = 0; i < s->nUnit; i++) {
				Unit *u = &s->unit[i];
				if (u->type == type && u->owner == p && simAlive(u) && !u->aboard && p2Idle(u) && p2Dist(u->sx, u->sy, mx, my) > reachR) simUnitMove(s, i, mx, my);
			}
		else if (kind == 3) p2Build(s, p, type, mx, my, leader);
		else {                                            /* a thing: those carrying one there, the nearest idle unit with room fetches the rest */
			for (i = 0; i < s->nUnit; i++) {
				Unit *u = &s->unit[i];
				if (u->owner != p || !simAlive(u) || !p2Idle(u)) continue;
				for (j = 0; j < SIM_SLOTS; j++) if (u->item[j] && simItemKind2(s, u->item[j] - 1) == type) break;
				if (j < SIM_SLOTS && p2Dist(u->sx, u->sy, mx, my) > reachR) simUnitMove(s, i, mx, my);
			}
			for (j = 0; j < s->world->nThing; j++) {
				const Thing *t = &s->world->thing[j];
				int best = -1, bd = 0, taken = 0;
				if (t->kind != THING_FEATURE || t->hidden || simItemKind2(s, j) != type) continue;
				if (p2Dist(t->x / WORLD_SQ, t->y / WORLD_SQ, mx, my) <= reachR) continue;
				for (i = 0; i < s->nUnit && !taken; i++) taken = s->unit[i].owner == p && s->unit[i].job == JOB_TAKE && s->unit[i].takeT == j + 1;
				if (taken) continue;
				for (i = 0; i < s->nUnit; i++) {
					const Unit *u = &s->unit[i]; int d;
					if (u->owner != p || !simAlive(u) || u->recruit || u->aboard || simIsVehicle(u->type) || !p2Idle(u) || !simFreeSlots(s, u)) continue;
					d = p2Dist(u->sx, u->sy, t->x / WORLD_SQ, t->y / WORLD_SQ);
					if (best < 0 || d < bd) { best = i; bd = d; }
				}
				if (best >= 0) simOrderTake(s, p, best, j);
			}
		}
	}
}

#endif
