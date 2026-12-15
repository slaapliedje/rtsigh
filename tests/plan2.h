/* The War Wind II campaign check's player for the human's side (tests/sweep2.c, SWEEP_PLAY): the
 * game's own computer player keeps the economy going, and this plays the map's goal record on top
 * of it, every two seconds. Its fighters go for any enemy near one of its units, the leader or the
 * convoy; the leader and the convoy hit back at what is at them but chase nothing, and when hurt
 * fall back towards its fighters, buildings or home. The leader and the units to bring travel as a
 * convoy after one lead, which waits for the rest and for its escort. The rest of the army keeps
 * together, leaves two by the leader, and goes for what has to go (units of a race or side, given
 * objects, the buildings of a side, the creatures) when it is at least as many as the enemies
 * there, or after twenty minutes. It frees the captives, finishes its own sites left without a
 * builder, puts up the buildings asked for and brings things to their place. It sees the whole map
 * (no fog). A stand-in for a person, to find which maps can be won and what happens when they are;
 * not part of the engine.
 * Looking into one map (all at the start unless said): PLAY_LEADER (the leader every two seconds),
 * PLAY_DEATHS (each unit of ours as it dies), PLAY_TRACE=1|2 (each minute), PLAY_RECORD (the goal
 * record's bytes, at the end), PLAY_TYPES=t (who has units of type t), PLAY_OWN (our units and what
 * they can do), PLAY_NEAR=x,y (what stands round a square), PLAY_BRIDGES, PLAY_REACH=unit (where it
 * can walk; PLAY_BOX=x0,y0,x1,y1 square by square), PLAY_ROCK=x0,y0,x1,y1 (rock, water, and land
 * joined to the leader side to side), PLAY_PATH=unit,x0,y0,x1,y1 (one walk's steps). */
#ifndef RTSIGH_PLAN2_H
#define RTSIGH_PLAN2_H
#include "../engine/sim.h"
#include "../engine/victory.h"
#include "../engine/ai.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

static int p2Dist(int ax, int ay, int bx, int by) { int dx = abs(ax - bx), dy = abs(ay - by); return dx > dy ? dx : dy; }
static int p2Idle(const Unit *u) { return !u->target && !u->targetB && !u->npath && u->nx < 0 && !u->job && !u->cast; }
static int p2Race(const Sim *s, int t) { unsigned f = s->stats[t].flags >> 16; return f & 0x80 ? 0 : f & 0x100 ? 2 : f & 0x200 ? 3 : f & 0x40 ? 1 : 4; }   /* as victory.c */
static int p2Side(int t) { static const uint8_t town[10] = { 3, 1, 1, 2, 2, 3, 1, 1, 2, 2 }; return t >= 86 && t < 96 ? town[t - 86] : simSide2(t); }

static int p2Builders(const Sim *s, int p)            /* p's units that may build */
{
	int i, n = 0;
	for (i = 0; i < s->nUnit; i++) n += s->unit[i].owner == p && simAlive(&s->unit[i]) && !s->unit[i].aboard && simSkill2(s, &s->unit[i], 2) >= 1;
	return n;
}
static int p2Fighter(const Sim *s, int p, int i, int leader)
{
	const Unit *u = &s->unit[i];
	return i != leader && u->owner == p && simAlive(u) && !u->recruit && !u->aboard && (s->stats[u->type].melee || s->stats[u->type].ranged) &&
	       !(u->site || (simSkill2(s, u, 2) >= 1 && p2Builders(s, p) <= 2));   /* a builder at work, or one of the last two, stays out of the army */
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

/* One of the record's buildings: a site of ours of the type going up gets idle builders (up to
 * three), one of player 10's gets a unit walking up to it, else one is put up near (x, y). */
static void p2Build(Sim *s, int p, int type, int x, int y, int leader)
{
	int i, j, r, dx, dy, at = 0, from = -1;
	for (i = 0; i < 45; i++) if (s->bstats[i].greater == type) from = i;
	if (from >= 0) {                                     /* a greater building (map 30's Base): the one it grows from, put up there, then made into it */
		for (j = 0; j < s->world->nThing; j++) {
			const Thing *t = &s->world->thing[j]; int m;
			if (t->kind != THING_BUILDING || t->type != from || t->owner != p || !simStanding2(s, j) || p2Dist(t->x / WORLD_SQ, t->y / WORLD_SQ, x, y) > 6) continue;
			m = simMayGreater2(s, p, j);
			if (m <= SIM_NEED_BUILDING && m > SIM_NEED_UNIT) {
				int need = SIM_NEED_BUILDING - m, k2, have = 0;
				for (k2 = 0; k2 < s->world->nThing; k2++) have += s->world->thing[k2].kind == THING_BUILDING && s->world->thing[k2].owner == p && s->world->thing[k2].type == need && s->bhp[k2] > 0;
				if (!have) p2Build(s, p, need, leader >= 0 ? s->unit[leader].sx : x, leader >= 0 ? s->unit[leader].sy : y, leader);
			} else if (!m) simOrderGreater2(s, p, j);
			return;
		}
		type = from;                                     /* not there yet: put that one up */
	}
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
			if (!p2Idle(u) && (u->loads || (u->job != JOB_MINE && u->job != JOB_HOME))) continue;   /* standing, or gathering with nothing in hand */
			d = p2Dist(u->sx, u->sy, t->x / WORLD_SQ - 1, t->y / WORLD_SQ - 1);
			if (best < 0 || d < bd) { best = i; bd = d; }
		}
		if (best >= 0) {
			const Unit *u = &s->unit[best]; int tx = t->x / WORLD_SQ - 1, ty = t->y / WORLD_SQ - 1;
			if ((u->sx != tx || u->sy != ty) && !(u->npath && u->path[0][0] == tx && u->path[0][1] == ty)) simUnitMove(s, best, tx, ty);   /* once: not again while it walks there */
		}
		at = 1;
	}
	if (at) return;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner == p && simAlive(u) && u->site && s->site[u->site - 1].type == type) return;   /* one going up */
	}
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i]; int m;
		if (u->owner != p || !simAlive(u) || u->recruit || u->aboard || i == leader || !(p2Idle(u) || (!u->loads && (u->job == JOB_MINE || u->job == JOB_HOME)))) continue;
		m = simMayBuild(s, i, type);
		if (m <= SIM_NEED_BUILDING && m > SIM_NEED_UNIT) {   /* a building it needs first (map 5's Temple wants a Lookout Tower): put up by the leader */
			int need = SIM_NEED_BUILDING - m, k2, have = 0;
			for (k2 = 0; k2 < s->world->nThing; k2++) have += s->world->thing[k2].kind == THING_BUILDING && s->world->thing[k2].owner == p && s->world->thing[k2].type == need && s->bhp[k2] > 0;
			if (!have && need != type) p2Build(s, p, need, leader >= 0 ? s->unit[leader].sx : u->sx, leader >= 0 ? s->unit[leader].sy : u->sy, leader);
			return;
		}
		if (s->resources[p] < s->bstats[type].price) return;   /* gathering first */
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

/* Units the map wants brought to its marker that are player p's already (bring kinds 1 and 2):
 * they travel with the leader as one convoy. */
static int p2Vip(const Sim *s, const Victory *v, int p, int i, int leader)
{
	const uint8_t *r = v->goal2; const Unit *u = &s->unit[i]; int k;
	if (i == leader) return r[166] || (v->hasAlt2 && v->alt2[166]);
	if (u->owner != p || !simAlive(u) || u->aboard) return 0;
	for (k = 0; k < 10; k++) { const uint8_t *e = r + 167 + 9 * k; if ((e[0] == 1 || e[0] == 2) && e[7] && e[1] == u->type) return 1; }
	return 0;
}

/* An enemy that is a danger to player p: a fighting unit of a hostile player, or a creature
 * after one of p's or within 3 of one (they go for what comes near). */
static int p2Enemy(const Sim *s, int p, const Unit *u)
{
	int i;
	if (!simAlive(u) || u->recruit || u->aboard || u->owner == p || u->owner > 8) return 0;
	if (!s->stats[u->type].melee && !s->stats[u->type].ranged) return 0;
	if (u->owner) {
		if (simAllied(s, p, u->owner)) return 0;
		for (i = 0; i < s->nUnit; i++) if (s->unit[i].sells && s->unit[i].owner == u->owner && simAlive(&s->unit[i])) break;
		if (i < s->nUnit) return u->target && s->unit[u->target - 1].owner == p;   /* a trader's side (map 26's Tha'Roon): left alone unless it is at us */
		return 1;
	}
	if (u->type >= 12) return 0;
	if (u->target && s->unit[u->target - 1].owner == p) return 1;
	for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == p && simAlive(&s->unit[i]) && p2Dist(u->sx, u->sy, s->unit[i].sx, s->unit[i].sy) <= 3) return 1;
	return 0;
}

/* The enemy nearest to (x, y) within r, -1 none. */
static int p2EnemyNear(const Sim *s, int p, int x, int y, int r)
{
	int i, best = -1, bd = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i]; int d;
		if (!p2Enemy(s, p, u)) continue;
		d = p2Dist(x, y, u->sx, u->sy);
		if (d <= r && (best < 0 || d < bd)) { best = i; bd = d; }
	}
	return best;
}

/* Out of danger, towards safety: the middle of p's other fighters within 25, else p's nearest
 * building, else home; nothing when there is no such place or it is no farther from the enemy. */
static void p2Retreat(Sim *s, int p, int i, int hx, int hy, int leader)
{
	Unit *u = &s->unit[i]; int j, n = 0, x = 0, y = 0, bd = 1 << 30, e = p2EnemyNear(s, p, u->sx, u->sy, 8);
	for (j = 0; j < s->nUnit; j++)
		if (j != i && p2Fighter(s, p, j, leader) && p2Dist(u->sx, u->sy, s->unit[j].sx, s->unit[j].sy) <= 25) { x += s->unit[j].sx; y += s->unit[j].sy; n++; }
	if (n) { x /= n; y /= n; }
	else {
		for (j = 0; j < s->world->nThing; j++) {
			const Thing *t = &s->world->thing[j]; int d;
			if (t->kind != THING_BUILDING || t->owner != p || s->bhp[j] <= 0) continue;
			d = p2Dist(u->sx, u->sy, t->x / WORLD_SQ, t->y / WORLD_SQ);
			if (d < bd) { bd = d; x = t->x / WORLD_SQ - 1; y = t->y / WORLD_SQ - 1; }
		}
		if (bd == 1 << 30) { x = hx; y = hy; }
	}
	if (x < 0 || p2Dist(u->sx, u->sy, x, y) < 3) return;
	if (e >= 0 && p2Dist(x, y, s->unit[e].sx, s->unit[e].sy) <= p2Dist(u->sx, u->sy, s->unit[e].sx, s->unit[e].sy)) return;   /* past the enemy: no use */
	simUnitMove(s, i, x, y);
}

/* What the map's record still wants of player p, on one line: for a map left open. */
static void p2Left(const Sim *s, const Victory *v, int p, const char *map)
{
	const uint8_t *r = v->goal2;
	int i, k, units = 0, blds = 0, held = 0, own[104] = { 0 }, built[45] = { 0 }, lead = simLeader2(s, p), mx, my;
	long need = (long)(r[0] | r[1] << 8 | r[2] << 16 | (uint32_t)r[3] << 24);
	printf("%-34s   left:", map);
	if (s->resources[p] < need) printf(" resources %ld/%ld", s->resources[p], need);
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (!simAlive(u) || u->type >= 104) continue;
		if (u->owner == p) own[u->type]++;
		units += p2WantUnit(s, v, p, u);
		held += r[261] != 255 && u->owner == 10;
	}
	for (i = 0; i < s->world->nThing; i++) {
		const Thing *t = &s->world->thing[i];
		blds += p2WantBuilding(s, v, p, i);
		if (t->kind == THING_BUILDING && t->owner == p && t->type < 45 && s->bhp[i] > 0 && simStanding2(s, i)) built[t->type]++;
		held += t->kind == THING_BUILDING && r[261] != 255 && t->owner == 10 && s->bhp[i] > 0;
	}
	if (units) printf(" %d enemy units", units);
	if (blds) printf(" %d enemy buildings", blds);
	if (held) printf(" %d captives", held);
	for (k = 0; k < 45; k++) if (built[k] < r[4 + k]) printf(" building %d %d/%d", k, built[k], r[4 + k]);
	for (k = 0; k < 104; k++) if (own[k] < r[56 + k]) printf(" unit %d %d/%d", k, own[k], r[56 + k]);
	if (r[166] && p2Mark(v, &mx, &my)) {
		if (lead < 0) printf(" leader gone");
		else printf(" leader at %d,%d, marker %d,%d (way %d)", s->unit[lead].sx, s->unit[lead].sy, mx, my, simPathLength(s, lead, mx, my));
	}
	for (k = 0; k < 10; k++) {
		const uint8_t *e = r + 167 + 9 * k;
		if (e[0] != 255) printf(" bring kind %d type %d x%d (reach %d%s)", e[0], e[1], e[6], e[8], e[7] ? "" : ", to an object");
	}
	printf("\n");
	if (getenv("PLAY_RECORD")) {                        /* the record's bytes that are set */
		printf("%-34s   record:", map);
		for (k = 0; k < VICTORY_GOAL2; k++) if (r[k] && r[k] != 255) printf(" %d=%d", k, r[k]);
		printf("\n");
	}
}


/* Gathering, when the map wants buildings the player cannot pay for: p's idle workers (hired
 * townspeople and Workbots, as the game's computer player has it) cut the nearest tree they can
 * walk to (round their nearest store, else round them) and bring the loads home; builders too
 * while there is nothing they can afford. The person's side gets no such orders from the game's
 * computer player (its kind 0). */
static int p2Worker(const Sim *s, const Unit *u) { int f = s->stats[u->type].from; return (f >= 86 && f <= 95) || u->type == 83 || simSkill2(s, u, 2) >= 1; }
static int p2TreeNear(const Sim *s, int unit, int cx, int cy, int *ox, int *oy)   /* the nearest tree round (cx, cy) the unit can walk up to: of the first eight found */
{
	int r, x, y, tries = 0;
	for (r = 0; r <= 80 && tries < 8; r++)
		for (y = cy - r; y <= cy + r && tries < 8; y++)
			for (x = cx - r; x <= cx + r && tries < 8; x += (y == cy - r || y == cy + r || !r) ? 1 : 2 * r) {
				if (x < 0 || y < 0 || x >= s->world->gw || y >= s->world->gh || !simIsSource(s, x, y)) continue;
				tries++;
				if (simPathLength(s, unit, x, y) >= 0) { *ox = x; *oy = y; return 1; }
			}
	return 0;
}
static void p2Gather(Sim *s, const Victory *v, int p, int leader)
{
	const World *w = s->world; const uint8_t *r = v->goal2; int i, k, need = 0, cheapest = 1 << 30;
	for (k = 0; k < 45; k++) if (r[4 + k]) {
		int n = 0;
		for (i = 0; i < w->nThing; i++) n += w->thing[i].kind == THING_BUILDING && w->thing[i].owner == p && w->thing[i].type == k && s->bhp[i] > 0;
		if (n < r[4 + k]) { need = 1; if (s->bstats[k].price < cheapest) cheapest = s->bstats[k].price; }
	}
	for (k = 0; k < 10; k++) if (r[167 + 9 * k] == 3) { int t = r[167 + 9 * k + 1]; need = 1; if (s->bstats[t].price < cheapest) cheapest = s->bstats[t].price; }
	if (!need) return;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i]; int j, best = -1, bd = 1 << 30, x, y, tx, ty;
		if (u->owner != p || u->state != UNIT_ALIVE || u->recruit || i == leader || u->site || !p2Worker(s, u)) continue;
		if (simSkill2(s, u, 2) >= 1 && s->resources[p] >= cheapest) continue;   /* a builder with something it can pay for: p2Build has it */
		if (!p2Idle(u)) continue;
		for (j = 0; j < w->nThing; j++) {                  /* its nearest store */
			const Thing *t = &w->thing[j]; int d;
			if (t->kind != THING_BUILDING || t->owner != p || t->type >= 45 || !s->bstats[t->type].store || !simStanding2(s, j)) continue;
			d = p2Dist(u->sx, u->sy, t->x / WORLD_SQ, t->y / WORLD_SQ);
			if (d < bd) { bd = d; best = j; }
		}
		if (best < 0) continue;                           /* nowhere to bring the loads */
		if (u->loads) { simOrderReturn(s, p, i); continue; }
		x = w->thing[best].x / WORLD_SQ + s->bstats[w->thing[best].type].w / 2; y = w->thing[best].y / WORLD_SQ + s->bstats[w->thing[best].type].h / 2;
		if (p2TreeNear(s, i, x, y, &tx, &ty) || p2TreeNear(s, i, u->sx, u->sy, &tx, &ty)) simOrderMine(s, p, i, tx, ty);
	}
}

/* A vehicle to bring that is not ours yet (map 26: player 2's Incinerator). One that is nobody's
 * gets a unit of ours in; on map 26 only a unit holding the keys may get in, so the keys lying
 * about are fetched, and bought from a trader who sells them when nobody has them (buying puts
 * the vehicle's riders out). */
static void p2GetVehicle(Sim *s, int p, int type, int leader)
{
	int i, j, k, veh = -1, keys = s->mission2 == 26, holder = -1;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->type != type || !simAlive(u)) continue;
		if (u->owner == p) return;                         /* ours already: the convoy has it */
		if (veh < 0 || !u->owner) veh = i;
	}
	if (veh < 0) return;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != p || !simAlive(u) || u->aboard) continue;
		for (j = 0; j < SIM_SLOTS; j++) if (u->item[j] && simItemKind2(s, u->item[j] - 1) == 22) holder = i;
		if (u->job == JOB_BOARD && u->aboard == veh + 1) return;   /* on its way in */
	}
	if (!s->unit[veh].owner && (!keys || holder >= 0)) {     /* in it goes, once nothing dangerous is near it (the army clears it first) */
		int best = holder;
		for (i = 0; i < s->nUnit; i++) {
			const Unit *e = &s->unit[i];
			if (!simAlive(e) || e->owner == p || e->aboard || (!s->stats[e->type].melee && !s->stats[e->type].ranged) || e->sells) continue;
			if ((e->owner ? p2Enemy(s, p, e) : e->type < 12) && p2Dist(e->sx, e->sy, s->unit[veh].sx, s->unit[veh].sy) <= 10) return;
		}
		if (best < 0) for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (u->owner != p || !simAlive(u) || u->recruit || u->aboard || i == leader || simIsVehicle(u->type) || !p2Idle(u)) continue;
			if (best < 0 || p2Dist(u->sx, u->sy, s->unit[veh].sx, s->unit[veh].sy) < p2Dist(s->unit[best].sx, s->unit[best].sy, s->unit[veh].sx, s->unit[veh].sy)) best = i;
		}
		if (best >= 0 && p2Idle(&s->unit[best])) simOrderBoard(s, p, best, veh);
		return;
	}
	if (!keys) return;
	for (i = 0; i < s->nUnit; i++) {                        /* a trader is not picked as a target: ours hold back (reactive) while the vehicle is still to get, as a person would set them */
		const Unit *t = &s->unit[i];
		if (!t->sells || !simAlive(t)) continue;
		for (j = 0; j < s->nUnit; j++) {
			Unit *u = &s->unit[j];
			if (u->owner == p && simAlive(u) && u->stance != STANCE2_REACTIVE && u->stance != STANCE2_EVASIVE) simUnitStance2(s, j, STANCE2_REACTIVE);
		}
	}
	if (holder >= 0) return;
	for (j = 0; j < s->world->nThing; j++) {                 /* the keys lying about: the nearest idle unit fetches them */
		const Thing *t = &s->world->thing[j]; int best = -1, bd = 0;
		if (t->kind != THING_FEATURE || t->hidden || simItemKind2(s, j) != 22) continue;
		for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == p && s->unit[i].job == JOB_TAKE && s->unit[i].takeT == j + 1) return;
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i]; int d;
			if (u->owner != p || !simAlive(u) || u->recruit || u->aboard || i == leader || simIsVehicle(u->type) || !p2Idle(u) || !simFreeSlots(s, u)) continue;
			d = p2Dist(u->sx, u->sy, t->x / WORLD_SQ, t->y / WORLD_SQ);
			if (best < 0 || d < bd) { best = i; bd = d; }
		}
		if (best >= 0) simOrderTake(s, p, best, j);
		return;
	}
	for (i = 0; i < s->nUnit; i++) {                        /* none: bought */
		uint8_t kk[SIM_SHOP2]; uint16_t pr[SIM_SHOP2]; int n = simShop2(s, i, kk, pr);
		for (k = 0; k < n; k++) if (kk[k] == 22 && s->resources[p] >= pr[k]) {
			int r = simOrderBuy2(s, p, i, 22);
			if (getenv("PLAY_TRACE")) printf("  %u s: the keys bought from unit %d: %d\n", s->tick / SIM_HZ, i, r);
			return;
		}
	}
}
/* p's sites going up with nobody at them (their builder dead or sent off): the nearest idle unit
 * that may build goes back to each. */
static void p2Finish(Sim *s, int p, int leader)
{
	int j, i;
	for (j = 0; j < SIM_MAXSITES; j++) {
		const Site *st = &s->site[j]; int best = -1, bd = 0, n = 0;
		if ((st->state != SITE_RISING && st->state != SITE_WAITING) || st->owner != p) continue;
		for (i = 0; i < s->nUnit; i++) n += s->unit[i].owner == p && simAlive(&s->unit[i]) && s->unit[i].site == j + 1;
		if (n) continue;
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i]; int d;
			if (u->owner != p || !simAlive(u) || u->recruit || u->aboard || i == leader || !p2Idle(u) || u->site) continue;
			d = p2Dist(u->sx, u->sy, st->sx, st->sy);
			if (d > 40 || (best >= 0 && d >= bd) || simSkill2(s, u, 2) < 1) continue;   /* who has the building skill (as simOrderResume) */
			best = i; bd = d;
		}
		if (best >= 0) simOrderResume(s, p, best, j);
	}
}

static void p2Step(Sim *s, const Victory *v, int p)
{
	const uint8_t *r = v->goal2;
	int i, j, k, leader = simLeader2(s, p), nf = 0, others = 0, lx = -1, ly = -1, mx, my, threat = -1, hunting, rescue = r[261] != 255;
	if (s->tick == 0 && getenv("PLAY_TYPES")) {                /* who has units of the types asked for, at the start */
		int want = atoi(getenv("PLAY_TYPES"));
		for (i = 0; i < s->nUnit; i++) if (s->unit[i].type == want) printf("  type %d: unit %d owner %d at %d,%d state %d\n", want, i, s->unit[i].owner, s->unit[i].sx, s->unit[i].sy, s->unit[i].state);
	}
	if (s->tick == 0 && getenv("PLAY_NEAR")) {                 /* what stands round square PLAY_NEAR=x,y */
		int x = atoi(getenv("PLAY_NEAR")), y = atoi(strchr(getenv("PLAY_NEAR"), ',') + 1);
		for (i = 0; i < s->world->nThing; i++) {
			const Thing *t = &s->world->thing[i];
			if (p2Dist(t->x / WORLD_SQ, t->y / WORLD_SQ, x, y) <= 6) printf("  thing %d kind %d type %d owner %d at %d,%d hidden %d hp %d\n", i, t->kind, t->type, t->owner, t->x / WORLD_SQ, t->y / WORLD_SQ, t->hidden, t->kind == THING_BUILDING ? s->bhp[i] : 0);
		}
		for (i = 0; i < s->nUnit; i++) if (p2Dist(s->unit[i].sx, s->unit[i].sy, x, y) <= 6) printf("  unit %d type %d owner %d at %d,%d\n", i, s->unit[i].type, s->unit[i].owner, s->unit[i].sx, s->unit[i].sy);
	}
	if (s->tick == 0 && getenv("PLAY_OWN")) {                  /* player p's units at the start: what can carry, fly or burrow */
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (u->owner != p || !simAlive(u)) continue;
			printf("  own unit %d type %d at %d,%d vehicle %d flies %d canfly %d burrow %d melee %d ranged %d hp %d\n", i, u->type, u->sx, u->sy, simIsVehicle(u->type), simFlies2(s, u->type), simCanFly2(s, i), simCanBurrow2(s, i), s->stats[u->type].melee, s->stats[u->type].ranged, u->hp);
		}
	}
	if (s->tick == 0 && getenv("PLAY_MAKES")) {               /* the machines each of p's units may make now, and why not */
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (u->owner != p || !simAlive(u)) continue;
			for (k = 0; k < 128; k++) if (simMakeKind2(s, k) >= 0) { int m = simMayMake2(s, i, k); if (m != -1) printf("  unit %d type %d makes type %d (kind %d): %d\n", i, u->type, k, simMakeKind2(s, k), m); }
			for (k = 0; k < 4; k++) printf("  unit %d type %d lays %d: %d\n", i, u->type, k, simLayRoom2(s, i, k, u->sx, u->sy));
		}
	}
	if (s->tick == 0 && getenv("PLAY_TRADERS"))                /* who sells, and what */
		for (i = 0; i < s->nUnit; i++) {
			uint8_t kk[SIM_SHOP2]; uint16_t pr[SIM_SHOP2]; int n = simShop2(s, i, kk, pr);
			if (n <= 0) continue;
			printf("  trader unit %d type %d owner %d at %d,%d:", i, s->unit[i].type, s->unit[i].owner, s->unit[i].sx, s->unit[i].sy);
			for (k = 0; k < n; k++) printf(" %d for %d", kk[k], pr[k]);
			printf("\n");
		}
	if (s->tick == 0 && getenv("PLAY_BRIDGES"))
		for (i = 0; i < s->world->nThing; i++) {
			const Thing *t = &s->world->thing[i];
			if (t->kind == THING_BRIDGE || t->kind == THING_WALL) printf("  thing %d kind %d type %d owner %d at %d,%d frame %d\n", i, t->kind, t->type, t->owner, t->x / WORLD_SQ, t->y / WORLD_SQ, t->frame);
		}
	if (s->tick == 0 && getenv("PLAY_PATH")) {                 /* PLAY_PATH=unit,x0,y0,x1,y1: the way from (x0,y0) to (x1,y1) for that unit */
		int who, x0, y0, x1, y1, ox, oy;
		sscanf(getenv("PLAY_PATH"), "%d,%d,%d,%d,%d", &who, &x0, &y0, &x1, &y1);
		ox = s->unit[who].sx; oy = s->unit[who].sy;
		s->unit[who].sx = (int16_t)x0; s->unit[who].sy = (int16_t)y0;
		printf("  path %d,%d -> %d,%d: %d\n", x0, y0, x1, y1, simPathLength(s, who, x1, y1));
		{ int q0 = y0 * s->world->gw + x0, q1 = y1 * s->world->gw + x1;
		  printf("  from: blocked %d ground %02x under %d occ %d; to: blocked %d ground %02x under %d occ %d; unit in %d,%d-%d,%d swims %d amphib %d\n", s->world->blocked[q0], s->world->ground[q0], s->world->under ? s->world->under[q0] : -1, s->occ[q0],
		         s->world->blocked[q1], s->world->ground[q1], s->world->under ? s->world->under[q1] : -1, s->occ[q1], s->unit[who].in[0], s->unit[who].in[1], s->unit[who].in[2], s->unit[who].in[3], s->unit[who].swims, s->unit[who].amphib); }
		s->unit[who].sx = (int16_t)ox; s->unit[who].sy = (int16_t)oy;
	}
	if (s->tick == 0 && getenv("PLAY_ROCK")) {                 /* PLAY_ROCK=x0,y0,x1,y1: # rock or blocked, ~ water, . open, joined by side steps from the leader's square: o */
		int x0, y0, x1, y1, x, y, gw = s->world->gw, gh = s->world->gh, h = 0, t = 0, L = simLeader2(s, p);
		static int q[65536]; static uint8_t seen[65536];
		sscanf(getenv("PLAY_ROCK"), "%d,%d,%d,%d", &x0, &y0, &x1, &y1);
		memset(seen, 0, sizeof seen);
		q[t++] = s->unit[L].sy * gw + s->unit[L].sx; seen[q[0]] = 1;
		while (h < t) {
			int c = q[h++], cx = c % gw, cy = c / gw, k;
			static const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
			for (k = 0; k < 4; k++) {
				int nx = cx + dx[k], ny = cy + dy[k], n = ny * gw + nx;
				if (nx < 0 || ny < 0 || nx >= gw || ny >= gh || seen[n] || s->world->blocked[n] || (s->world->ground[n] & GROUND_WATER)) continue;
				seen[n] = 1; q[t++] = n;
			}
		}
		for (y = y0; y < y1; y++) {
			for (x = x0; x < x1; x++) { int g = y * gw + x; putchar(s->world->ground[g] & GROUND_WATER ? '~' : s->world->blocked[g] ? '#' : seen[g] ? 'o' : '.'); }
			putchar('\n');
		}
	}
	if (s->tick == 0 && getenv("PLAY_REACH")) {                /* the squares unit PLAY_REACH can walk to, every other one: . yes, # no */
		int who = atoi(getenv("PLAY_REACH")), x, y, x0 = 0, y0 = 0, x1 = s->world->gw, y1 = s->world->gh, st = 2;
		if (getenv("PLAY_BOX")) { sscanf(getenv("PLAY_BOX"), "%d,%d,%d,%d", &x0, &y0, &x1, &y1); st = 1; }
		for (y = y0; y < y1; y += st) {
			for (x = x0; x < x1; x += st) {
				int g = y * s->world->gw + x, un = s->world->under ? s->world->under[g] : 0;
				putchar(p2Dist(x, y, s->unit[who].sx, s->unit[who].sy) <= 1 ? '@' : simPathLength(s, who, x, y) >= 0 ? '.' : s->world->ground[g] & GROUND_WATER ? 'w' : un & WORLD_UNDER_WATER ? '~' : un & WORLD_UNDER_BLOCKED ? '^' : s->world->blocked[g] ? 'B' : '#');
			}
			putchar('\n');
		}
	}
	if (getenv("PLAY_DEATHS")) {                               /* player p's units as they die, every step: where, and who hurt them last */
		static uint8_t was[65536]; static uint32_t at = 1;
		if (s->tick < at) memset(was, 0, sizeof was);
		at = s->tick;
		for (i = 0; i < s->nUnit && i < 65536; i++) {
			const Unit *u = &s->unit[i]; int alive = u->owner == p && simAlive(u);
			if (was[i] && !alive) {
				printf("  %u s: unit %d type %d died at %d,%d job %d", s->tick / SIM_HZ, i, u->type, u->sx, u->sy, u->job);
				if (u->hitBy) { const Unit *h = &s->unit[u->hitBy - 1]; printf(", hurt by unit %d type %d owner %d at %d,%d", u->hitBy - 1, h->type, h->owner, h->sx, h->sy); }
				printf(" (owner now %d, state %d)\n", u->owner, u->state);
			}
			was[i] = (uint8_t)alive;
		}
	}
	if (getenv("PLAY_AROUND") && s->tick % (2 * SIM_HZ) == 0 && s->tick <= (uint32_t)atoi(getenv("PLAY_AROUND")) * SIM_HZ) {   /* every unit within 12 of the leader, every two seconds until PLAY_AROUND seconds */
		int L = simLeader2(s, p);
		if (L >= 0) for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (simAlive(u) && p2Dist(u->sx, u->sy, s->unit[L].sx, s->unit[L].sy) <= 12) printf("  %u s: unit %d type %d owner %d at %d,%d hp %d target %d stance %d job %d\n", s->tick / SIM_HZ, i, u->type, u->owner, u->sx, u->sy, u->hp, u->target ? u->target - 1 : -1, u->stance, u->job);
		}
	}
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
	{
		/* where the leader started: home, to fall back to */
		static int homeX = -1, homeY = -1; static uint32_t homeAt = 1;
		static uint8_t busy[65536];
		int nVip = 0, vx = 0, vy = 0, vipThreat = -1, ax = 0, ay = 0, na = 0, anchor = -1, guards = 0, e, focus;
		if (s->tick < homeAt || homeX < 0) { homeX = lx; homeY = ly; }
		homeAt = s->tick;
		/* gathering: the computer helper sends no worker to a tree with an enemy fighter within
		 * 10 (ai2SafeGather), and one already on its way to such a tree comes home */
		ai2SafeGather(p, getenv("PLAY_ANY_TREE") ? 0 : 10);
		for (i = 0; i < s->nUnit && homeX >= 0 && !getenv("PLAY_ANY_TREE"); i++) {
			Unit *u = &s->unit[i];
			if (u->owner != p || !simAlive(u) || u->job != JOB_MINE || p2EnemyNear(s, p, u->srcx, u->srcy, 10) < 0) continue;
			simUnitMove(s, i, homeX, homeY);
		}
		memset(busy, 0, (size_t)s->nUnit);
		if (leader >= 0) threat = p2EnemyNear(s, p, lx, ly, 8);
		/* outnumbered: more than twice as many enemy fighters within 12 of the leader as ours
		 * there (and more than two): all of ours go together to open ground away from them */
		if (leader >= 0 && !getenv("PLAY_NO_FLEE")) {
			int foes = 0, own = 0, ex = 0, ey = 0;
			for (i = 0; i < s->nUnit; i++) {
				const Unit *u = &s->unit[i];
				if (p2Dist(u->sx, u->sy, lx, ly) > 12) continue;
				if (p2Enemy(s, p, u) && u->owner) { foes++; ex += u->sx; ey += u->sy; }
				else if (u->owner == p && simAlive(u) && !u->aboard) own++;
			}
			if (foes > 2 && foes > 2 * own) {
				static const int ddx[8] = { 1, 1, 0, -1, -1, -1, 0, 1 }, ddy[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, turn[5] = { 0, 1, -1, 2, -2 };
				int dx, dy, a, r, fx = -1, fy = -1, base = 0, bs = -(1 << 30);
				ex /= foes; ey /= foes; dx = lx - ex; dy = ly - ey;
				if (!dx && !dy) dx = 1;
				for (a = 0; a < 8; a++) if (ddx[a] * dx + ddy[a] * dy > bs) { bs = ddx[a] * dx + ddy[a] * dy; base = a; }   /* of the eight ways, the one most away from their middle */
				for (r = 14; r >= 6 && fx < 0; r -= 4)
					for (a = 0; a < 5 && fx < 0; a++) {
						int k = (base + turn[a] + 8) & 7, x = lx + ddx[k] * r, y = ly + ddy[k] * r, d = y * s->world->gw + x, n;
						if (x < 0 || y < 0 || x >= s->world->gw || y >= s->world->gh || s->world->blocked[d] || (s->world->ground[d] & GROUND_WATER)) continue;
						if (p2EnemyNear(s, p, x, y, 6) >= 0 || (n = simPathLength(s, leader, x, y)) < 0 || n > 3 * r) continue;
						fx = x; fy = y;
					}
				if (fx >= 0) {
					for (i = 0; i < s->nUnit; i++) {
						Unit *u = &s->unit[i];
						if (u->owner != p || !simAlive(u) || u->aboard || u->recruit) continue;
						busy[i] = 1;
						if (p2Dist(u->sx, u->sy, fx, fy) > 2) simUnitMove(s, i, fx, fy);
					}
					homeX = fx; homeY = fy;
					if (getenv("PLAY_TRACE")) printf("  %u s: %d enemies to %d of ours round the leader at %d,%d: all to %d,%d\n", s->tick / SIM_HZ, foes, own, lx, ly, fx, fy);
				}
			}
		}
		hunting = nf >= 6 || s->tick > 10u * 60 * SIM_HZ;
		/* the convoy: the leader on a map that wants it at the marker, and the units to bring */
		for (i = 0; i < s->nUnit; i++) {
			if (!p2Vip(s, v, p, i, leader)) continue;
			vx += s->unit[i].sx; vy += s->unit[i].sy; nVip++;
			if (vipThreat < 0) vipThreat = p2EnemyNear(s, p, s->unit[i].sx, s->unit[i].sy, 8);
		}
		if (nVip) { vx /= nVip; vy /= nVip; }
		/* defence: a fighter goes for the nearest enemy within 8 of itself, or within 8 of the
		 * leader or a convoy unit when it is within 16 of them; one already fighting a unit near
		 * by keeps to it. Focus: of the enemies within 8 of any fighter, the one nearest the
		 * fighters' middle is everybody's target when it is within 10 of them, so they fight
		 * together instead of each chasing its own. */
		{
			int fx = 0, fy = 0, fn = 0, bd = 1 << 30;
			for (i = 0; i < s->nUnit; i++) if (p2Fighter(s, p, i, leader) && !p2Vip(s, v, p, i, leader)) { fx += s->unit[i].sx; fy += s->unit[i].sy; fn++; }
			focus = -1;
			if (fn) {
				fx /= fn; fy /= fn;
				for (i = 0; i < s->nUnit; i++) {
					int t, d;
					if (!p2Fighter(s, p, i, leader) || p2Vip(s, v, p, i, leader) || (t = p2EnemyNear(s, p, s->unit[i].sx, s->unit[i].sy, 8)) < 0) continue;
					d = p2Dist(s->unit[t].sx, s->unit[t].sy, fx, fy);
					if (d < bd) { bd = d; focus = t; }
				}
			}
		}
		for (i = 0; i < s->nUnit; i++) {
			Unit *u = &s->unit[i]; int t;
			if (busy[i] || !p2Fighter(s, p, i, leader) || p2Vip(s, v, p, i, leader) || u->site || u->job == JOB_TAKE) continue;
			if (u->target && simAlive(&s->unit[u->target - 1]) && p2Dist(u->sx, u->sy, s->unit[u->target - 1].sx, s->unit[u->target - 1].sy) <= 10) { busy[i] = 1; continue; }
			t = p2EnemyNear(s, p, u->sx, u->sy, 8);
			if (t < 0 && threat >= 0 && p2Dist(u->sx, u->sy, lx, ly) <= 16) t = threat;
			if (t < 0 && vipThreat >= 0 && p2Dist(u->sx, u->sy, vx, vy) <= 16) t = vipThreat;
			if (t >= 0 && focus >= 0 && !getenv("PLAY_NO_FOCUS") && p2Dist(u->sx, u->sy, s->unit[focus].sx, s->unit[focus].sy) <= 10) t = focus;
			if (t >= 0) { simUnitAttack(s, i, t); busy[i] = 1; }
		}
		if (threat >= 0 && nf == 0)                           /* nobody to fight: the rest do */
			for (i = 0; i < s->nUnit; i++) {
				Unit *u = &s->unit[i];
				if (u->owner == p && simAlive(u) && !u->recruit && i != leader && !u->aboard && !busy[i] && p2Idle(u) && !p2Vip(s, v, p, i, leader) && (s->stats[u->type].melee || s->stats[u->type].ranged)) simUnitAttack(s, i, threat);
			}
		/* the leader and the convoy under threat: the hurt, and those that cannot fight, fall back
		 * from it; the others stand and fight */
		for (i = 0; i < s->nUnit; i++) {
			Unit *u = &s->unit[i]; int t;
			if ((i != leader && !p2Vip(s, v, p, i, leader)) || busy[i]) continue;
			if (!simAlive(u) || u->aboard || (t = p2EnemyNear(s, p, u->sx, u->sy, 5)) < 0) continue;
			busy[i] = 1;
			if (2 * u->hp < s->stats[u->type].hp || (!s->stats[u->type].melee && !s->stats[u->type].ranged)) { if (!u->npath) p2Retreat(s, p, i, homeX, homeY, leader); }
			else if (!u->target && (p2Dist(u->sx, u->sy, s->unit[t].sx, s->unit[t].sy) <= 2 || (simIsVehicle(u->type) && s->unit[t].hp < u->hp))) simUnitAttack(s, i, t);   /* hits back at what is at it, no chasing; an armed vehicle takes on a weaker one near (map 26's Incinerator and a Bonca that kept the convoy waiting) */
			else busy[i] = 0;
		}
		/* the convoy on its way: no enemy near any of it; it goes on while its escort keeps up
		 * (half the fighters, or four, within 7 of its middle), and waits for it otherwise */
		for (i = 0; i < s->nUnit; i++) {                  /* the leader or the convoy after something gone off: back to the way */
			Unit *u = &s->unit[i];
			if ((i == leader || p2Vip(s, v, p, i, leader)) && u->target && simAlive(u) && p2Dist(u->sx, u->sy, s->unit[u->target - 1].sx, s->unit[u->target - 1].sy) > 3) simUnitMove(s, i, u->sx, u->sy);
		}
		if (nVip && p2Mark(v, &mx, &my)) {
			/* one lead (the leader if it goes, else the first): it walks to the marker while no
			 * enemy is near the convoy, the others of the convoy are within 6 of it and its escort
			 * keeps up (half the fighters, or four, within 7); the rest follow it */
			int lead = -1, near = 0, want = nf < 8 ? (nf + 1) / 2 : 4, behind = 0, captive = 0;
			for (i = 0; i < s->nUnit && lead < 0; i++) if (p2Vip(s, v, p, i, leader) && !s->unit[i].aboard) lead = i;
			if (leader >= 0 && p2Vip(s, v, p, leader, leader) && !s->unit[leader].aboard) lead = leader;
			if (lead >= 0) {
				Unit *L = &s->unit[lead];
				for (i = 0; i < s->nUnit; i++) {
					if (i == lead) continue;
					if (p2Vip(s, v, p, i, leader) && !s->unit[i].aboard && p2Dist(s->unit[i].sx, s->unit[i].sy, mx, my) > 2) behind |= p2Dist(s->unit[i].sx, s->unit[i].sy, L->sx, L->sy) > 6;
					else if (p2Fighter(s, p, i, leader) && !p2Vip(s, v, p, i, leader)) near += p2Dist(s->unit[i].sx, s->unit[i].sy, L->sx, L->sy) <= 7;
				}
				for (j = 0; j < s->nUnit && rescue && lead == leader && others; j++) captive |= s->unit[j].owner == 10 && simAlive(&s->unit[j]);
				if (!busy[lead] && !captive) {
					int go = vipThreat < 0 && !behind && (near >= want || s->tick > 15u * 60 * SIM_HZ);
					if (getenv("PLAY_CONVOY") && s->tick % (60 * SIM_HZ) == 0) printf("  %u s: convoy lead %d at %d,%d threat %d behind %d near %d of %d go %d\n", s->tick / SIM_HZ, lead, L->sx, L->sy, vipThreat, behind, near, want, go);
					if (p2Dist(L->sx, L->sy, mx, my) <= 1) { if (L->npath) simUnitMove(s, lead, L->sx, L->sy); }   /* the records' reach (+8) of 2 is within one square */
					else if (!go) { if (L->npath) simUnitMove(s, lead, L->sx, L->sy); }   /* waits */
					else if (!L->npath) simUnitMove(s, lead, mx, my);
					busy[lead] = 1;
				}
				for (i = 0; i < s->nUnit; i++) {               /* the others of the convoy: after the lead, then to the marker beside it */
					Unit *u = &s->unit[i];
					if (i == lead || !p2Vip(s, v, p, i, leader) || busy[i] || u->aboard) continue;
					busy[i] = 1;
					if (p2Dist(u->sx, u->sy, mx, my) <= 1) { if (u->npath) simUnitMove(s, i, u->sx, u->sy); continue; }
					if (p2Dist(L->sx, L->sy, mx, my) <= 3) { if (!u->npath) simUnitMove(s, i, mx, my); continue; }
					if (p2Dist(u->sx, u->sy, L->sx, L->sy) > 2) simUnitMove(s, i, L->sx, L->sy);
				}
				vx = L->sx; vy = L->sy;                       /* the escort goes to the lead */
			}
		}
		/* the army: those not fighting, not on the convoy; two stay by the leader when it is home */
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (!p2Fighter(s, p, i, leader) || busy[i] || p2Vip(s, v, p, i, leader) || u->site || u->item[0] || u->item[1]) continue;
			if (nVip) {                                       /* escort: to the convoy's middle */
				if (p2Idle(u) && p2Dist(u->sx, u->sy, vx, vy) > 3) simUnitMove(s, i, vx, vy);
				busy[i] = 1; continue;
			}
			if (leader >= 0 && guards < 2 && hunting && p2Dist(u->sx, u->sy, lx, ly) <= 10) { guards++; busy[i] = 1; continue; }
			ax += u->sx; ay += u->sy; na++;
		}
		if (na) {
			int bd = 1 << 30;
			ax /= na; ay /= na;
			for (i = 0; i < s->nUnit; i++) {
				int d;
				if (!p2Fighter(s, p, i, leader) || busy[i] || p2Vip(s, v, p, i, leader) || s->unit[i].site || s->unit[i].item[0] || s->unit[i].item[1]) continue;
				d = p2Dist(s->unit[i].sx, s->unit[i].sy, ax, ay);
				if (d < bd) { bd = d; anchor = i; }
			}
		}
		for (i = 0; i < s->nUnit; i++) {
			Unit *u = &s->unit[i];
			if (!p2Fighter(s, p, i, leader) || busy[i] || p2Vip(s, v, p, i, leader) || !p2Idle(u) || u->item[0] || u->item[1]) continue;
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
			if (!hunting || anchor < 0) continue;
			/* together: one strays more than 6 from the army's anchor and is not near what it is after: back to it */
			if (i != anchor && p2Dist(u->sx, u->sy, s->unit[anchor].sx, s->unit[anchor].sy) > 6) {
				int t = p2Nearest(s, v, p, i, 1);
				if (t < 0 || p2Dist(u->sx, u->sy, s->unit[t].sx, s->unit[t].sy) > 4) { simUnitMove(s, i, s->unit[anchor].sx, s->unit[anchor].sy); continue; }
			}
			if ((e = p2Nearest(s, v, p, anchor, 1)) >= 0) {
				/* strong enough: the army at least as many as the enemies round it, or after twenty minutes */
				int foes = 0;
				for (j = 0; j < s->nUnit; j++) {
					const Unit *f = &s->unit[j];
					if (!simAlive(f) || f->recruit || f->owner == p || f->owner > 8 || (f->owner && simAllied(s, p, f->owner)) || (!f->owner && f->type >= 12)) continue;
					if ((s->stats[f->type].melee || s->stats[f->type].ranged) && p2Dist(f->sx, f->sy, s->unit[e].sx, s->unit[e].sy) <= 8) foes++;
				}
				if (na >= foes || s->tick > 20u * 60 * SIM_HZ) simUnitAttack(s, i, e);
				else if (p2Dist(u->sx, u->sy, homeX, homeY) > 8 && homeX >= 0) simUnitMove(s, i, homeX, homeY);
				continue;
			}
			if ((e = p2Nearest(s, v, p, anchor, 0)) >= 0) { simUnitAttackBuilding(s, i, e); continue; }
		}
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
		if (best >= 0 && bd > 1 && (getenv("PLAY_ANY_TREE") || p2EnemyNear(s, p, bx, by, 8) < 0)) simUnitMove(s, leader, bx, by);   /* not into the enemies round it */
	}
	/* vehicles of ours standing idle with units aboard let them out (maps 25 and 37 start with every
	 * builder inside one); not those carrying the leader or a unit to bring, nor on water */
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i]; int keep = 0, n = 0;
		if (u->owner != p || !simAlive(u) || !simIsVehicle(u->type)) continue;
		if (!p2Idle(u) && !(u->job == JOB_UNLOAD && !u->npath && u->nx < 0)) continue;   /* the game's computer player has a leader's boat unload where it floats, again every step: idle */
		if (p2Vip(s, v, p, i, leader)) continue;          /* the vehicle to bring (map 26's Incinerator): its crew stays in */
		for (k = 0; k < SIM_CARGO; k++) if (u->cargo[k]) { n++; keep |= u->cargo[k] - 1 == leader || p2Vip(s, v, p, u->cargo[k] - 1, leader); }
		if (!n) continue;
		if (getenv("PLAY_LAND") && s->tick % (30 * SIM_HZ) == 0) printf("  %u s: vehicle %d type %d at %d,%d with %d aboard, keep %d, water %d\n", s->tick / SIM_HZ, i, u->type, u->sx, u->sy, n, keep, !!(s->world->ground[u->sy * s->world->gw + u->sx] & GROUND_WATER));
		if (s->world->ground[u->sy * s->world->gw + u->sx] & GROUND_WATER) {   /* a boat at sea: to the nearest shore it can reach, everyone off, when the map wants buildings */
			const World *w = s->world; int want = 0, d, x, y, done = 0;
			for (k = 0; k < 45; k++) want |= r[4 + k];
			for (k = 0; k < 10; k++) want |= r[167 + 9 * k] == 3;
			if (!want) continue;
			for (d = 1; d < 48 && !done; d++)
				for (y = u->sy - d; y <= u->sy + d && !done; y++)
					for (x = u->sx - d; x <= u->sx + d && !done; x++) {
						int g, c, near = 0;
						if ((abs(x - u->sx) != d && abs(y - u->sy) != d) || x < 1 || y < 1 || x >= w->gw - 1 || y >= w->gh - 1) continue;
						g = y * w->gw + x;
						if (w->blocked[g] || (w->ground[g] & GROUND_WATER) || s->occ[g]) continue;
						for (c = 0; c < 4; c++) near |= w->ground[g + (c == 0 ? 1 : c == 1 ? -1 : c == 2 ? w->gw : -w->gw)] & GROUND_WATER;
						if (!near || simPathLength(s, i, x, y) < 0) continue;
						done = simOrderUnload2(s, p, i, x, y) == 0;
						if (getenv("PLAY_LAND")) printf("  %u s: boat %d at %d,%d lands at %d,%d: %d (way %d)\n", s->tick / SIM_HZ, i, u->sx, u->sy, x, y, done, simPathLength(s, i, x, y));
					}
			continue;
		}
		if (!keep) simOrderUnload2(s, p, i, u->sx, u->sy);
	}
	p2Finish(s, p, leader);
	p2Gather(s, v, p, leader);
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
				if (t->kind == THING_BUILDING && t->type < 45 && r[4 + t->type]) {
					int st = simSiteAt(s, t->owner, t->x / WORLD_SQ, t->y / WORLD_SQ);
					printf("    building %d type %d owner %d at %d,%d hp %d finished %d standing %d site %d", j, t->type, t->owner, t->x / WORLD_SQ, t->y / WORLD_SQ, s->bhp[j], simFinished(s, j), simStanding2(s, j), st);
					if (st >= 0) printf(" state %d builder %d", s->site[st].state, s->site[st].builder - 1);
					printf("\n");
				}
			}
			for (j = 0; j < s->nUnit && getenv("PLAY_TRACE")[0] == '2'; j++) {
				const Unit *u = &s->unit[j];
				if (u->owner == p && simAlive(u)) printf("    unit %d type %d at %d,%d job %d site %d target %d repairs %d builds %d\n", j, u->type, u->sx, u->sy, u->job, u->site, u->target, simRepairs2(s, j), simSkill2(s, u, 2));
				if (u->owner == p && simAlive(u) && u->target) { const Unit *e = &s->unit[u->target - 1]; printf("      its target: type %d owner %d at %d,%d hp %d state %d air %d aboard %d hidden %d stance %d\n", e->type, e->owner, e->sx, e->sy, e->hp, e->state, e->air, e->aboard, s->world->thing[e->thing].hidden, e->stance); printf("      way to it: %d\n", simPathLength(s, j, e->sx, e->sy)); }
			}
		}
	}
	/* things to bring to the marker */
	if (!p2Mark(v, &mx, &my)) return;
	for (k = 0; k < 10; k++) {
		const uint8_t *e = r + 167 + 9 * k; int kind = e[0], type = e[1], reachR = e[8] > 1 ? e[8] - 1 : 0;
		if (kind == 255 || !e[7]) continue;
		if (kind == 2) p2GetVehicle(s, p, type, leader);   /* one not ours yet: got in */
		if (kind == 1 || kind == 2) continue;             /* our units or vehicles of the type: the convoy, above */
		if (kind == 3 && p2EnemyNear(s, p, mx, my, 10) < 0) p2Build(s, p, type, mx, my, leader);   /* not into an enemy town (map 30's marker): once it is clear */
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
				if (!getenv("PLAY_ANY_TREE") && p2EnemyNear(s, p, t->x / WORLD_SQ, t->y / WORLD_SQ, 8) >= 0) continue;   /* guarded: the army clears it first */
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
