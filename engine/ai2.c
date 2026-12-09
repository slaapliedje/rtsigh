/* War Wind II's computer players. Our own design, like War Wind's (ai.c; the game's is not read):
 * each one cuts trees and brings the loads home, sends its Workbots to butanium, hires the
 * townspeople near it, builds its side's town (the town centre, farms as its units need them,
 * the buildings that train, then the rest), sends a builder to extended training when a building
 * asks for more skill than it has, trains whoever it can spare into fighters, researches and makes
 * its buildings greater when it has the means, defends its town and sends waves at the nearest
 * enemy it can walk to. Everything goes through the simulation's orders for one unit, by the same
 * rules as a human player, and it is deterministic. Not there: machines and vehicles, crossing
 * water, spells, repair. */
#include "ai.h"
#include <stdlib.h>
#include <string.h>

#define THINK        SIM_HZ
#define KEEP_WORKERS 5                 /* workers it keeps cutting; the rest are trained */
#define DEFEND       12
#define CHASE        30
#define WAVE_GAP     (60 * SIM_HZ)
#define HIRE_REACH   16                /* squares a hirer walks for a townsperson */
#define HIRE_FROM_HOME 30              /* and how far from home it may be */
#define RESERVE      1000
#define FARMS        8                 /* no more than this many */
#define ARMY         6                 /* fighters it wants before the town grows further or anything is researched */
#define TREES        24                /* squares a worker looks for a tree */
#define PATH_TRIES   6                 /* places for a building it asks the way to in one think */
/* Ai's fields under the names they have here (the struct is saved whole: no new ones) */
#define extendTick barrenTick          /* when it last sent a builder to extended training */
#define botTick    landTick            /* when it last looked for butanium for its Workbots */
#define needSkill  needAdv             /* a building it wants asks for more Building skill */

static const uint8_t centre[4] = { 1, 11, 22, 32 }, farm[4] = { 0, 10, 21, 31 };
static const uint8_t first[5] = { 0, 10, 21, 31, 40 };  /* a side's building types: first[side - 1] .. first[side] - 1 */

static int idle(const Unit *u)
{
	return u->state == UNIT_ALIVE && !u->recruit && !u->job && !u->site && !u->target && !u->targetB && !u->cast && !u->npath && u->nx < 0;
}
static int worker(const Sim *s, const Unit *u) { int f = s->stats[u->type].from; return f >= 86 && f <= 95; }
static int leader(int t) { return t == 12 || t == 13 || t == 31 || t == 32 || (t >= 49 && t <= 51) || (t >= 66 && t <= 69); }
static int fighter(const Sim *s, const Unit *u)
{
	const UnitStats *st = &s->stats[u->type];
	return u->state == UNIT_ALIVE && !worker(s, u) && !leader(u->type) && u->type != 83 && st->speed && (st->melee || st->ranged) && simSide2(u->type);
}
static int cheb(int ax, int ay, int bx, int by) { int dx = abs(ax - bx), dy = abs(ay - by); return dx > dy ? dx : dy; }

/* How many of a building type the player has, standing, going up or waiting for its builder. */
static int count(const Sim *s, int p, int type)
{
	const World *w = s->world; int i, n = 0;
	EACH_BUILDING(w, i) n += w->thing[i].owner == p && w->thing[i].type == type;
	for (i = 0; i < SIM_MAXSITES; i++) n += s->site[i].state == SITE_WAITING && s->site[i].owner == p && s->site[i].type == type;
	return n;
}

static int building(const Sim *s, int p)               /* a site of its own not done */
{
	int i;
	for (i = 0; i < SIM_MAXSITES; i++)
		if (s->site[i].owner == p && (s->site[i].state == SITE_WAITING || s->site[i].state == SITE_RISING)) return 1;
	return 0;
}

/* Its home: the middle of its town centre, else of any building of its own, else its leader or
 * first unit; 0 if it has nothing. */
static int home(const Sim *s, int p, int *hx, int *hy)
{
	const World *w = s->world; int i, any = -1, c = -1;
	EACH_BUILDING(w, i) {
		const Thing *t = &w->thing[i];
		if (t->owner != p || t->type >= SIM_BUILDING_TYPES) continue;
		if (any < 0) any = i;
		if (c < 0 && simFinished(s, i) && (t->type == 1 || t->type == 2 || t->type == 11 || t->type == 12 || t->type == 22 || t->type == 23 || t->type == 32 || t->type == 33)) c = i;
	}
	if (c < 0) c = any;
	if (c >= 0) {
		const Thing *t = &w->thing[c];
		*hx = t->x / WORLD_SQ + s->bstats[t->type].w / 2; *hy = t->y / WORLD_SQ + s->bstats[t->type].h / 2;
		return 2;
	}
	for (i = 0, any = -1; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != p || u->state != UNIT_ALIVE) continue;
		if (any < 0 || (leader(u->type) && !leader(s->unit[any].type))) any = i;
	}
	if (any < 0) return 0;
	*hx = s->unit[any].sx; *hy = s->unit[any].sy;
	return 1;
}

/* Its best free builder: the highest Building skill, then the nearest to home; -1 none. */
static int builder(const Sim *s, int p, int hx, int hy)
{
	int i, best = -1, bs = 0, bd = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int sk, d;
		if (u->owner != p || u->state != UNIT_ALIVE || u->recruit || u->site || u->target || u->job == JOB_TRAIN || (sk = simSkill2(s, u, 2)) < 1) continue;
		d = cheb(u->sx, u->sy, hx, hy);
		if (best < 0 || sk > bs || (sk == bs && d < bd)) { best = i; bs = sk; bd = d; }
	}
	return best;
}

/* A place for the building near home the builder can walk to: 1 and its corner. The Butanium
 * Synth and the Refinery go on butanium, which may be far off. */
static int spot(const Sim *s, int type, int b, int hx, int hy, int *ox, int *oy)
{
	const World *w = s->world; const BuildingStats *st = &s->bstats[type];
	int r, x, y, tries = 0, reach = type == 19 || type == 30 ? 48 : 18;
	for (r = 2; r <= reach; r++)
		for (y = hy - r; y <= hy + r; y++)
			for (x = hx - r; x <= hx + r; x += (y == hy - r || y == hy + r) ? 1 : 2 * r) {
				if (x < 0 || y < 0 || x + st->w > w->gw || y + st->h > w->gh || !simCanPlace(s, type, x, y, b)) continue;
				if (simPathLength(s, b, x + (st->w > 1), y + (st->h > 1)) >= 0) { *ox = x; *oy = y; return 1; }
				if (++tries >= PATH_TRIES) return 0;
			}
	return 0;
}

/* One building at a time: the town centre, a farm, more farms as its units need them, the
 * buildings that train, the rest; with armyFirst only as far as the farms. Returns what it keeps
 * back for the one it wants and cannot pay yet. */
static long build(Ai *ai, Sim *s, int p, int side, int hx, int hy, int *theBuilder, int armyFirst)
{
	int b = builder(s, p, hx, hy), pass, type, x, y, r;
	int lo = first[side - 1], hi = first[side], c = centre[side - 1], f = farm[side - 1];
	*theBuilder = b;
	if (b < 0 || building(s, p)) return 0;
	for (pass = 0; pass < (armyFirst ? 3 : 5); pass++)
		for (type = lo; type < hi; type++) {
			const BuildingStats *st = &s->bstats[type];
			int have = count(s, p, type);
			if (type == c ? pass != 0 || have || count(s, p, c + 1) :
			    type == f ? !((pass == 1 && !have) || (pass == 2 && have < FARMS && simSuppliesUsed2(s, p) + 1 >= simSuppliesMade2(s, p))) :
			    st->trains[0] ? pass != 3 || have :
			    pass != 4 || have) continue;
			r = simMayBuild(s, b, type);
			if (r == SIM_NEED_RESOURCES) return st->price;
			if (r <= SIM_NEED_BUILDER && r > SIM_NEED_BUILDER - 4) { ai->needSkill[p] = 1; continue; }
			if (r || !spot(s, type, b, hx, hy, &x, &y)) continue;
			if (!simOrderBuild(s, p, b, type, x, y)) { ai->builds[p]++; return 0; }
		}
	return 0;
}

/* A builder to extended training when a building asked for more skill; not more than one a
 * half minute. */
static void extend(Ai *ai, Sim *s, int p, int b, long reserve)
{
	if (!ai->needSkill[p] || b < 0) return;
	if (s->tick - ai->extendTick[p] < 30 * SIM_HZ && ai->extendTick[p]) return;
	if (s->resources[p] < 500 + reserve || !idle(&s->unit[b]) || !simExtendGains2(s, &s->unit[b])) return;
	if (!simOrderExtend2(s, p, b)) { ai->extendTick[p] = s->tick ? s->tick : 1; ai->needSkill[p] = 0; ai->learns[p]++; }
}

static int nearTree(const Sim *s, const Unit *u, int *ox, int *oy)
{
	int r, x, y;
	for (r = 1; r <= TREES; r++)
		for (y = u->sy - r; y <= u->sy + r; y++)
			for (x = u->sx - r; x <= u->sx + r; x += (y == u->sy - r || y == u->sy + r) ? 1 : 2 * r)
				if (simIsSource(s, x, y)) { *ox = x; *oy = y; return 1; }
	return 0;
}

static void gather(Ai *ai, Sim *s, int p)
{
	const World *w = s->world; int i, x, y, bots = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != p || !idle(u)) continue;
		if (u->type == 83) { bots++; continue; }
		if (!worker(s, u)) continue;
		if (simFreeSlots(s, u) > 0 && nearTree(s, u, &x, &y)) simOrderMine(s, p, i, x, y);
		else if (u->loads) simOrderReturn(s, p, i);
	}
	if (!bots || (ai->botTick[p] && s->tick - ai->botTick[p] < 10 * SIM_HZ)) return;   /* its idle Workbots: each to the butanium nearest it */
	ai->botTick[p] = s->tick ? s->tick : 1;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int bx = -1, by = -1, bd = 0, k, d;
		if (u->owner != p || u->type != 83 || !idle(u)) continue;
		for (y = 0; y < w->gh; y++) for (x = 0; x < w->gw; x++) {
			if ((k = w->plant[y * w->gw + x]) < 0 || w->thing[k].frame < 252 || w->thing[k].frame > 254) continue;
			d = cheb(x, y, u->sx, u->sy);
			if (bx < 0 || d < bd) { bx = x; by = y; bd = d; }
		}
		if (bx >= 0) simOrderButanium2(s, p, i, bx, by);
	}
}

/* Whoever can hire goes for the nearest townsperson it can walk to, not too far from home; one
 * order a think. */
static void hire(Ai *ai, Sim *s, int p, long reserve, int hx, int hy)
{
	int i, j, k, workers = 0;
	if (!s->food && simSuppliesMade2(s, p) - simSuppliesUsed2(s, p) < 1) return;   /* nobody is hired while the count is full */
	for (i = 0; i < s->nUnit; i++) workers += s->unit[i].owner == p && s->unit[i].state == UNIT_ALIVE && worker(s, &s->unit[i]);
	if (workers < KEEP_WORKERS) reserve = 0;               /* hands first: a building can wait for them */
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int not[PATH_TRIES], nnot = 0, price;
		if (u->owner != p || !idle(u) || worker(s, u) || (price = simHirePrice2(s, i)) < 0 || s->resources[p] < price + reserve) continue;
		while (nnot < PATH_TRIES) {
			int best = -1, bd = 0;
			for (j = 0; j < s->nUnit; j++) {
				const Unit *v = &s->unit[j];
				int d;
				if (v->state != UNIT_ALIVE || (v->owner != 9 && v->owner != 11) || v->type < 12 || (d = cheb(u->sx, u->sy, v->sx, v->sy)) > HIRE_REACH ||
				    cheb(hx, hy, v->sx, v->sy) > HIRE_FROM_HOME) continue;
				for (k = 0; k < nnot && not[k] != j; k++) ;
				if (k == nnot && (best < 0 || d < bd)) { best = j; bd = d; }
			}
			if (best < 0) break;
			if (bd > 1 && simPathLength(s, i, s->unit[best].sx, s->unit[best].sy) < 0) { not[nnot++] = best; continue; }
			if (!simOrderHire2(s, p, i, best)) { ai->hires[p]++; return; }
			break;
		}
	}
}

/* One training a think: a unit into what its buildings teach, the trainings taken in turn. Its
 * workers are always at the trees, so they are taken from their work, those without a load
 * first, but only while it has more than it keeps, and never its builder. With `ask` nothing is
 * ordered: 1 if there is someone it would train were the price no matter. */
static int train(Ai *ai, Sim *s, int p, long reserve, int theBuilder, int ask)
{
	int i, to, workers = 0, pass;
	for (i = 0; i < s->nUnit; i++) workers += s->unit[i].owner == p && s->unit[i].state == UNIT_ALIVE && worker(s, &s->unit[i]);
	for (pass = 0; pass < 2; pass++)
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			int opt[8], n = 0, w = worker(s, u);
			if (u->owner != p || u->state != UNIT_ALIVE || u->recruit || u->site || u->target || i == theBuilder || leader(u->type)) continue;
			if (w ? workers <= KEEP_WORKERS || (u->job && u->job != JOB_MINE && u->job != JOB_HOME) || (!pass && u->loads) : pass || !idle(u)) continue;
			for (to = 12; to < 86 && n < 8; to++)
				if (simTrainsInto2(s, u->type, to) && !simMayTrain2(s, p, to) && (ask || s->resources[p] >= (long)s->stats[to].price + reserve)) opt[n++] = to;
			if (!n) continue;
			if (ask) return 1;
			if (!simOrderTrain(s, p, i, opt[ai->trained[p] % n])) { ai->trained[p]++; ai->trains[p]++; return 1; }
		}
	return 0;
}

/* With 5000 to spare: a research, else a building made greater. */
static void improve(Ai *ai, Sim *s, int p, long reserve)
{
	const World *w = s->world; int i, bit;
	if (s->resources[p] < 5000 + reserve + RESERVE) return;
	if (s->influence[p] >= 5000)
		EACH_BUILDING(w, i) {
			if (w->thing[i].owner != p) continue;
			for (bit = 0; bit < SIM_RESEARCH2; bit++)
				if (!simMayResearch2(s, p, i, bit) && !simOrderResearch2(s, p, i, bit)) { ai->researches[p]++; return; }
		}
	EACH_BUILDING(w, i)
		if (w->thing[i].owner == p && !simMayGreater2(s, p, i) && !simOrderGreater2(s, p, i)) { ai->upgrades[p]++; return; }
}

/* The nearest unit of an enemy within reach squares of (x, y); creatures and townspeople only
 * when they are after its units. -1 none. */
static int enemyNear(const Sim *s, int p, int x, int y, int reach, int creatures)
{
	int i, best = -1, bd = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *v = &s->unit[i];
		int d;
		if (v->state != UNIT_ALIVE || v->owner == p || v->recruit || simSeenAs(s, p, v) == 4) continue;
		if (v->owner >= 1 && v->owner <= 8 ? simAllied(s, p, v->owner) : !creatures || !v->target || s->unit[v->target - 1].owner != p) continue;
		d = cheb(v->sx, v->sy, x, y);
		if (d <= reach && (best < 0 || d < bd)) { best = i; bd = d; }
	}
	return best;
}

static int buildingNear(const Sim *s, int p, int x, int y, int reach)
{
	const World *w = s->world; int i, best = -1, bd = 0;
	EACH_BUILDING(w, i) {
		const Thing *t = &w->thing[i];
		int d;
		if (t->owner < 1 || t->owner > 8 || t->owner == p || simAllied(s, p, t->owner) || t->type >= SIM_BUILDING_TYPES) continue;
		d = cheb(t->x / WORLD_SQ, t->y / WORLD_SQ, x, y);
		if (d <= reach && (best < 0 || d < bd)) { best = i; bd = d; }
	}
	return best;
}

static const int waveSize[4] = { 6, 6, 6, 4 };         /* by the map's stance for the player; 3 is Aggressive */
static const int firstWave[4] = { 300, 300, 300, 120 };  /* seconds before its first wave: time to build, for it and for whoever it goes at */

static void fight(Ai *ai, Sim *s, int p, int hx, int hy, int more)
{
	const World *w = s->world; int i, n = 0, one = -1, target;
	if ((target = enemyNear(s, p, hx, hy, DEFEND, 1)) >= 0)
		for (i = 0; i < s->nUnit; i++)
			if (s->unit[i].owner == p && fighter(s, &s->unit[i]) && idle(&s->unit[i])) simUnitAttack(s, i, target);
	for (i = 0; i < s->nUnit; i++) {                       /* a wave goes on to what is near it, then home */
		const Unit *u = &s->unit[i];
		if (!ai->wave[i] || u->owner != p) continue;
		if (u->state != UNIT_ALIVE) { ai->wave[i] = 0; continue; }
		if (!idle(u)) continue;
		if ((target = enemyNear(s, p, u->sx, u->sy, CHASE, 0)) >= 0) simUnitAttack(s, i, target);
		else if ((target = buildingNear(s, p, u->sx, u->sy, CHASE)) >= 0) simUnitAttackBuilding(s, i, target);
		else { ai->wave[i] = 0; simUnitMove(s, i, hx, hy); }
	}
	if (s->tick < (uint32_t)firstWave[ai->stance[p] & 3] * SIM_HZ || (s->tick - ai->lastWave[p] < WAVE_GAP && ai->lastWave[p])) return;
	for (i = 0; i < s->nUnit; i++)
		if (s->unit[i].owner == p && fighter(s, &s->unit[i]) && idle(&s->unit[i]) && !ai->wave[i]) { n++; if (one < 0) one = i; }
	if (n < waveSize[ai->stance[p] & 3] && (more || n < 2 || s->tick - ai->lastWave[p] < 3 * WAVE_GAP)) return;   /* a full wave; or, with nobody left to train, whoever there is, less often */
	{	/* the nearest enemy unit or building one of them can walk to */
		int bestU = -1, bestB = -1, bd = 0, tries = 0, d;
		for (;;) {
			int cu = -1, cb = -1, cd = 0;
			for (i = 0; i < s->nUnit; i++) {
				const Unit *v = &s->unit[i];
				if (v->state != UNIT_ALIVE || v->owner < 1 || v->owner > 8 || v->owner == p || simAllied(s, p, v->owner) || simSeenAs(s, p, v) == 4) continue;
				d = cheb(v->sx, v->sy, hx, hy);
				if (d > bd && (cu < 0 || d < cd)) { cu = i; cd = d; }
			}
			EACH_BUILDING(w, i) {
				const Thing *t = &w->thing[i];
				if (t->owner < 1 || t->owner > 8 || t->owner == p || simAllied(s, p, t->owner) || t->type >= SIM_BUILDING_TYPES) continue;
				d = cheb(t->x / WORLD_SQ, t->y / WORLD_SQ, hx, hy);
				if (d > bd && ((cu < 0 && cb < 0) || d < cd)) { cu = -1; cb = i; cd = d; }
			}
			if (cu < 0 && cb < 0) break;
			bd = cd;                                           /* the next one out, if this cannot be reached */
			if (cu >= 0 ? simPathLength(s, one, s->unit[cu].sx, s->unit[cu].sy) >= 0
			            : simPathLength(s, one, w->thing[cb].x / WORLD_SQ + (s->bstats[w->thing[cb].type].w > 1), w->thing[cb].y / WORLD_SQ + (s->bstats[w->thing[cb].type].h > 1)) >= 0) { bestU = cu; bestB = cb; break; }
			if (++tries >= PATH_TRIES) break;
		}
		ai->lastWave[p] = s->tick ? s->tick : 1;               /* found or not: look again after the gap */
		if (bestU < 0 && bestB < 0) return;
		for (i = 0; i < s->nUnit; i++)
			if (s->unit[i].owner == p && fighter(s, &s->unit[i]) && idle(&s->unit[i]) && !ai->wave[i]) {
				if (bestU >= 0) simUnitAttack(s, i, bestU); else simUnitAttackBuilding(s, i, bestB);
				ai->wave[i] = 1;
			}
		ai->waves[p]++;
	}
}

void ai2Step(Ai *ai, Sim *s)
{
	int p;
	for (p = 1; p <= 8; p++) {
		int hx, hy, b = -1, side = ai->race[p] + 1, i, fighters, armyFirst, more;
		long reserve;
		if (!ai->on[p] || (s->tick + (uint32_t)p * 3) % THINK || side < 1 || side > 4) continue;
		if (!home(s, p, &hx, &hy)) continue;
		for (i = 0, fighters = 0; i < s->nUnit; i++) fighters += s->unit[i].owner == p && fighter(s, &s->unit[i]);
		b = builder(s, p, hx, hy);
		more = train(ai, s, p, 0, b, 1);
		armyFirst = fighters < ARMY && more;               /* fighters before more of the town */
		reserve = build(ai, s, p, side, hx, hy, &b, armyFirst);
		if (reserve && reserve < RESERVE) reserve = RESERVE;
		extend(ai, s, p, b, reserve);
		gather(ai, s, p);
		hire(ai, s, p, reserve, hx, hy);
		train(ai, s, p, armyFirst ? 0 : reserve, b, 0);
		if (!armyFirst) improve(ai, s, p, reserve);
		fight(ai, s, p, hx, hy, more);
	}
}
