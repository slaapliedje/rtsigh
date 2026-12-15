/* War Wind II's computer players as WARWIND2.EXE runs them (read from its code; docs/formats.md,
 * "The computer players"). Each player is given a routine when the map starts (0x422a80):
 * - kind 0: only its units' routine (0x498390); with attacks set also its outings.
 * - kind 1: the creatures' routine (0x4989b0), for player 0 in a campaign.
 * - kinds 3-7: a build plan on top (0x4983d0): one step of it a game step at most.
 * The game's own slips are kept unless Ai2.fix is set (marked FIX below); the tables come from the
 * player's WARWIND2.EXE (Sim.ai2t). Everything goes through the simulation's orders, and it is
 * deterministic: its chances come from its own counter (Ai2.rng). */
#include "ai.h"
#include <stdlib.h>
#include <string.h>

#define AT      (&s->ai2t)
#define GROUPED 0x01                   /* Ai.wave bits, a unit each: sent out in a group of two or three (0x4263c0) */
#define SLOTTED 0x02                   /* doing a step of the plan (rebuilt every game step) */
#define WAITING 0xf0                   /* found no tree: game steps before it looks again (0x40a590(unit, 10)) */

static const uint8_t centre[5] = { 0, 1, 11, 22, 32 }, hq[5] = { 0, 4, 14, 25, 35 };
static const uint8_t foodStep[5] = { 0, 13, 39, 64, 86 }, centreStep[5] = { 0, 14, 40, 65, 87 };
static const int8_t dx8[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, dy8[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };

static uint32_t rnd2(Ai2 *a, uint32_t n) { a->rng = a->rng * 1103515245u + 12345u; return ((a->rng >> 16) & 0x7fff) % n; }
static int cheb(int ax, int ay, int bx, int by) { int dx = abs(ax - bx), dy = abs(ay - by); return dx > dy ? dx : dy; }
static int isqrt(int n) { int r = 0; while ((r + 1) * (r + 1) <= n) r++; return r; }
static int apart(int ax, int ay, int bx, int by) { return isqrt((ax - bx) * (ax - bx) + (ay - by) * (ay - by)); }   /* 0x494940 */

/* The game's state 0 with no instruction: standing, nothing to do. */
static int idle2(const Unit *u)
{
	return u->state == UNIT_ALIVE && !u->recruit && !u->job && !u->site && !u->target && !u->targetB && !u->cast && !u->npath && u->nx < 0 && !u->making;
}
static int gathering(const Unit *u) { return u->state == UNIT_ALIVE && (u->job == JOB_MINE || u->job == JOB_HOME || u->job == JOB_BUTANIUM); }
static int worker(const Sim *s, const Unit *u) { int f = s->stats[u->type].from; return (f >= 86 && f <= 95) || u->type == 83; }
static int leaderType(int t) { return t == 12 || t == 13 || t == 31 || t == 32 || (t >= 49 && t <= 51) || (t >= 66 && t <= 69); }
static int isFighter(int t)                                /* 0x498140 */
{
	return t == 0 || t == 2 || t == 4 || t == 6 || t == 9 || t == 11 || (t >= 18 && t <= 24) || t == 26 || t == 28 || t == 30 || t == 33 || t == 34 ||
	       (t >= 37 && t <= 48) || (t >= 54 && t <= 65) || (t >= 72 && t <= 81) || t == 85;
}

/* 0x49a140: a unit the plan may take: standing or gathering, and on no step already. */
static int freeUnit(const Ai *ai, const Sim *s, int i)
{
	const Unit *u = &s->unit[i];
	return u->state == UNIT_ALIVE && !u->recruit && !(ai->wave[i] & SLOTTED) && !simExploring2(s, i) && (idle2(u) || gathering(u));
}

static int unitsOf(const Sim *s, int p, int t)             /* the player's count of a unit type (0x8ee1e4) */
{
	int i, n = 0;
	for (i = 0; i < s->nUnit; i++) n += s->unit[i].owner == p && s->unit[i].type == t && s->unit[i].state == UNIT_ALIVE && !s->unit[i].recruit;
	return n;
}
static int wild(const Sim *s, int t) { return unitsOf(s, 11, t); }   /* the townspeople of a type there are (player 11's count, 0x8f2d9a) */

static int buildingsOf(const Sim *s, int p, int b)         /* the player's count of a building type (0x8ee114): standing or going up (assumed) */
{
	const World *w = s->world; int i, n = 0;
	EACH_BUILDING(w, i) n += w->thing[i].owner == p && w->thing[i].type == b;
	return n;
}

static int matches(const Sim *s, int type, int b) { return type == b || (b >= 0 && b < SIM_BUILDING_TYPES && s->bstats[b].greater && type == s->bstats[b].greater); }   /* 0x491eb0 */

/* 0x4902b0: a finished building of type b (or the greater form of b), busy or not as asked. A
 * building is busy here while it researches (the engine keeps no other busy mark). */
static int has(const Sim *s, int p, int b, int busyToo)
{
	const World *w = s->world; int i;
	EACH_BUILDING(w, i) {
		const Thing *t = &w->thing[i];
		if (t->owner == p && matches(s, t->type, b) && simStanding2(s, i) && (busyToo || simResearching2(s, i) < 0)) return 1;
	}
	return 0;
}

static int firstBuilding(const Sim *s, int p, int b)       /* 0x495a10, 0x4958c0: the first of the player's buildings matching b; -1 none */
{
	const World *w = s->world; int i;
	EACH_BUILDING(w, i) if (w->thing[i].owner == p && matches(s, w->thing[i].type, b)) return i;
	return -1;
}

/* 0x49a6b0: the step that makes a unit type (kind 1) or a building type (kind 3); what it does not
 * know comes back as the type less 14, or the type (FIX: none). */
static int stepOf(const Ai *ai, const Sim *s, int t, int kind)
{
	int k;
	for (k = 0; k <= 102; k++) if (AT->type[k] == t && (kind == 3 ? AT->kind[k] == 3 : AT->kind[k] == 1 || AT->kind[k] == 2)) return k;
	if (ai->two.fix) return -1;
	return kind == 3 ? t : t - 14;
}
static int slotBusy(const Ai *ai, int p, int step) { return step >= 0 && step < AI2_STEPS && ai->two.slot[p][step]; }

/* 0x48f7b0: wants the step, for the steps it knows (not the buildings'). */
static void wantStep(Ai *ai, const Sim *s, int p, int step)
{
	if (step < 0 || step > 102 || (step >= 13 && step <= 22) || (step >= 39 && step <= 49) || (step >= 64 && step <= 73) || (step >= 86 && step <= 94)) return;
	ai->two.want[p] |= AT->bit[step];
}

static int skilled(const Ai *ai, const Sim *s, int p, int k, int level)   /* 0x425320(p, k, level, 1): a free unit with skill k at level or more */
{
	int i;
	for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == p && freeUnit(ai, s, i) && simSkill2(s, &s->unit[i], k) >= level) return 1;
	return 0;
}
static int freeOf(const Ai *ai, const Sim *s, int p, int t)   /* 0x425420(p, t, 1) */
{
	int i;
	for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == p && s->unit[i].type == t && freeUnit(ai, s, i)) return 1;
	return 0;
}

/* 0x490360: what a building still needs, as its bits (Sim.ai2t.needs): buildings the player has
 * none of (and, with slots, nobody is building), and Building or Construction skill no free unit
 * has. */
static const int8_t needBuilding[22] = { 31, 32, 37, 36, 33, -1, 29, 23, 21, 22, 27, 15, 17, 11, 10, 12, 5, 7, 1, 0, 2, 38 };
static const uint8_t needSkill[5][2] = { { 2, 1 }, { 2, 2 }, { 3, 1 }, { 3, 2 }, { 3, 3 } };
static uint32_t missing(const Ai *ai, const Sim *s, int p, int side, int b, int slots)
{
	uint32_t req, m = 0; int k;
	if (b < 0 || b >= 40) return 0;
	req = AT->needs[b];
	for (k = 0; k < 22; k++) {
		int x = k == 5 ? hq[side] : needBuilding[k];
		if ((req >> k & 1) && !has(s, p, x, 1) && (!slots || !slotBusy(ai, p, stepOf(ai, s, x, 3)))) m |= 1u << k;
	}
	for (k = 22; k < 27; k++) if ((req >> k & 1) && !skilled(ai, s, p, needSkill[k - 22][0], needSkill[k - 22][1])) m |= 1u << k;
	return m;
}

/* 0x426a10: the buildings a unit type needs that the player has none of, as the type's bits. */
static uint32_t unitMissing(const Sim *s, int p, int type)
{
	static const struct { uint32_t bit; int8_t a, b; } need[15] = {
		{ 0x1, 5, 6 }, { 0x2, 7, 8 }, { 0x4, 15, 16 }, { 0x8, 16, -1 }, { 0x10, 22, 23 }, { 0x20, 27, -1 }, { 0x40, 23, -1 }, { 0x80, 37, -1 },
		{ 0x100, 32, 33 }, { 0x200, 36, -1 }, { 0x400, 39, -1 }, { 0x800, 38, -1 }, { 0x40000, 26, -1 }, { 0x80000, 28, -1 }, { 0x100000, 18, -1 } };
	uint32_t req = AT->buildings[type], m = 0; int k;
	for (k = 0; k < 15; k++)
		if ((req & need[k].bit) && !buildingsOf(s, p, need[k].a) && (need[k].b < 0 || !buildingsOf(s, p, need[k].b))) m |= need[k].bit;
	return m;
}

/* 0x426c70: what stops the player making a unit type; 0 nothing. */
static uint32_t stops(const Sim *s, int p, int type)
{
	const UnitStats *st = &s->stats[type]; uint32_t m = 0;
	if (simForbidden2(s, type)) return 0x400000;
	if (s->resources[p] < st->price) m |= 0x20000000;
	if (s->butanium[p] < st->priceButanium) m |= 0x80000000u;
	if (!s->food ? simSuppliesMade2(s, p) - simSuppliesUsed2(s, p) <= 0 : s->supplies[p] < st->priceSupplies) m |= 0x40000000;
	m |= unitMissing(s, p, type);
	if (AT->research[type] & ~s->discovered[p]) m |= 0x800000;
	return m;
}

/* 0x4995f0: can the player come by a unit type: someone up its line of types it is made from, or
 * townspeople of the type it starts from. */
static int canGet(const Sim *s, int p, int type)
{
	int t = s->stats[type].from, n;
	for (n = 0; t && n < 8; n++) {
		if (t > 85) return wild(s, t) > 0;
		if (unitsOf(s, p, t) > 0) return 1;
		t = s->stats[t].from;
	}
	return 0;
}

static int haveProduct(const Sim *s, int p, int step)     /* 0x4996b0 */
{
	if (step > 102) return 0;
	return AT->kind[step] == 3 ? buildingsOf(s, p, AT->type[step]) > 0 : unitsOf(s, p, AT->type[step]) > 0;
}
static int basic(int step) { return step == 0 || step == 1 || step == 9 || step == 10 || step == 27 || step == 28 || step == 34 || step == 35 || step == 54 || step == 55 || step == 78 || step == 79; }

/* 0x499db0: 1, or 1 and the plan numbers (+1) of the steps that wait on this one. The game reads
 * those steps as 0-29 whatever the side (FIX: the side's own). */
static int waitOn(const Ai *ai, const Sim *s, int p, int side, int step)
{
	int i, n = 1, first = AT->first[side], row = side * 30 + step - first;
	if (basic(step) && !wild(s, s->stats[AT->type[step]].from)) return 1;
	if (haveProduct(s, p, step)) return 1;
	if (row < 0 || row >= 150) return 1;
	for (i = 0; i < 30; i++) {
		int k = ai->two.fix ? first + i : i;
		if (AT->dep[row][i] && k < AI2_STEPS) n += ai->two.target[p][k] + 1;
	}
	return n;
}

static long cost(const Sim *s, int step)                   /* 0x499ef0 */
{
	int t = AT->type[step];
	if (!AT->f0[step] || !AT->kind[step]) return 0;
	if (AT->kind[step] == 3) return t < SIM_BUILDING_TYPES ? s->bstats[t].price : 0;
	if (t == 14 || t == 15 || t == 16 || t == 17 || t == 33 || t == 34 || t == 35 || t == 36 || t == 52 || t == 53 || t == 70 || t == 71) return 1500;
	return s->stats[t].price;
}

/* 0x49b200: the unit step most wanted for its price. */
static int bestUnit(Ai *ai, const Sim *s, int p, int side)
{
	int k, best = -1; long bn = 0, bk = 0;
	for (k = AT->first[side]; k <= AT->last[side]; k++) {
		long n, c;
		if (!AT->f0[k] || AT->kind[k] != 1 || k == 4 || !canGet(s, p, AT->type[k])) continue;
		n = waitOn(ai, s, p, side, k) + ai->two.target[p][k];
		c = cost(s, k);
		if (best < 0) { best = k; bn = n; bk = c; continue; }
		{	/* n / c against bn / bk, 9999 for a price of 0; equal: the higher n */
			long l = c ? n * (bk ? bk : 1) : 9999 * (bk ? bk : 1), r = bk ? bn * (c ? c : 1) : 9999 * (c ? c : 1);
			if (!c && !bk) l = r = 0;
			if (l > r || (l == r && n > bn)) { best = k; bn = n; bk = c; }
		}
	}
	return best;
}

/* 0x49ae70: may the step start now. */
static int mayStart(const Ai *ai, Sim *s, int p, int side, int step)
{
	int t = AT->type[step];
	if (basic(step)) return wild(s, s->stats[t].from) > 0 && !stops(s, p, t);
	if ((step >= 13 && step <= 22) || (step >= 39 && step <= 49) || (step >= 64 && step <= 73) || (step >= 86 && step <= 94))
		return !missing(ai, s, p, side, t, 0) && t < SIM_BUILDING_TYPES && s->bstats[t].price <= s->resources[p];
	if (step >= 137 && step <= 144) {
		int i;
		if (!has(s, p, centre[side], 0)) return 0;
		for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == p && freeUnit(ai, s, i) && simSkill2(s, &s->unit[i], t) >= 0) return 1;
		return 0;
	}
	if ((step >= 2 && step <= 3) || (step >= 6 && step <= 8) || step == 11 || step == 12 || (step >= 29 && step <= 33) || step == 36 || step == 37 || step == 38 ||
	    (step >= 56 && step <= 62) || (step >= 80 && step <= 85)) {
		if (step == 38) return freeOf(ai, s, p, 40) && freeOf(ai, s, p, 42) && has(s, p, 13, 0);
		return freeOf(ai, s, p, s->stats[t].from) && AT->trainAt[t] >= 0 && has(s, p, AT->trainAt[t], 0);
	}
	if ((step >= 103 && step <= 136) || (step >= 145 && step <= 159)) return has(s, p, t, 0);
	if (step == 77) return !stops(s, p, 63);
	return 0;
}

/* 0x48d800: what a building's missing bits ask for. */
static void wantBuilding(const Ai *ai, const Sim *s, int side, uint32_t miss, uint32_t *w, uint32_t *sk)
{
	int k;
	for (k = 0; k < 22; k++)
		if (miss >> k & 1) { int st = stepOf(ai, s, k == 5 ? hq[side] : needBuilding[k], 3); if (st >= 0 && st < AI2_STEPS) *w |= AT->bit[st]; }
	if (miss & 0x400000) *sk |= 1;
	if (miss & 0x800000) *sk |= 2;
	if (miss & 0x1000000) *sk |= 8;
	if (miss & 0x2000000) *sk |= 0x10;
	if (miss & 0x4000000) *sk |= 0x20;
}

/* 0x48d960: what a unit type's missing buildings and research ask for. The game looks at the
 * Garage's step for the Sec. Office (FIX: the Sec. Office's). */
static void wantForUnit(const Ai *ai, const Sim *s, int p, uint32_t mb, uint32_t md, uint32_t *w, uint32_t *r)
{
	static const struct { uint32_t bit; int8_t b; uint32_t want; } need[12] = {
		{ 0x1, 5, 0x20 }, { 0x2, 7, 0x80 }, { 0x4, 15, 0x20 }, { 0x8, 16, 0x40 }, { 0x10, 22, 2 }, { 0x20, 27, 0x40 },
		{ 0x40, 23, 4 }, { 0x80, 37, 0x40 }, { 0x100, 32, 2 }, { 0x200, 33, 0x20 }, { 0x400, 39, 0x100 }, { 0x800, 38, 0x80 } };
	int k;
	for (k = 0; k < 12; k++) {
		int b = need[k].b == 33 && ai->two.fix ? 36 : need[k].b;
		if ((mb & need[k].bit) && !slotBusy(ai, p, stepOf(ai, s, b, 3))) *w |= need[k].want;
	}
	if (mb & 0x40000) *w |= 0x20;
	if (mb & 0x80000) *w |= 0x80;
	if (mb & 0x100000) *w |= 0x100;
	if (md & (0x1 | 0x8 | 0x100 | 0x2000)) *r |= 0x2000000;
	if (md & (0x2 | 0x10 | 0x200 | 0x4000)) *r |= 0x4000000;
	if (md & (0x4 | 0x20 | 0x400 | 0x8000)) *r |= 0x8000000;
	if (md & 0x40) *r |= 0x800000;
	if (md & (0x80 | 0x1000)) *r |= 0x1000000;
}

/* 0x48d120: research the player lacks whose level counter is still low; only "any" matters. */
static uint32_t researchWanted(const Sim *s, int p, uint32_t bits)
{
	int k, a = s->magic2[p][0], b = s->magic2[p][1]; uint32_t r = 0;
	for (k = 0; k < 6; k++) if ((bits >> k & 1) && b < k + 1) r |= 0x1000u << k;
	for (k = 0; k < 6; k++) if ((bits >> (6 + k) & 1) && a < k + 1) r |= 0x40000u << k;
	for (k = 0; k < 6; k++) if ((bits >> (12 + k) & 1) && a < k + 1) r |= 0x400u << k;
	for (k = 0; k < 4; k++) if ((bits >> (18 + k) & 1) && b < k + 1) r |= 0x10000u << k;
	if ((bits & 0xc00000) && a < 1) r |= 0x100;
	if ((bits & 0x3000000) && a < 2) r |= 0x200;
	for (k = 0; k < 4; k++) if ((bits >> (26 + k) & 1) && a < k + 3) r |= 0x400u << k;
	return r;
}

/* 0x48ff20: the wants brought up to date before a step is picked. */
static void plan(Ai *ai, const Sim *s, int p, int side)
{
	static const uint8_t workers[5][4] = { { 0 }, { 15, 14, 17, 16 }, { 36, 35 }, { 53, 52 }, { 71, 70 } };
	int k, n = 0, i;
	uint32_t miss;
	if ((k = bestUnit(ai, s, p, side)) >= 0) wantStep(ai, s, p, k);
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		n += u->owner == p && (worker(s, u) || u->type == 83) && freeUnit(ai, s, i);
	}
	if (n < 2 || !(ai->two.want[p] & AT->maskA[side]))
		for (k = 0; k < 4 && workers[side][k]; k++)
			if (canGet(s, p, workers[side][k])) { wantStep(ai, s, p, stepOf(ai, s, workers[side][k], 1)); break; }
	miss = ~s->discovered[p];
	{	static const uint32_t mask[5][2] = { { 0 }, { 0xfc0, 0x3f }, { 0x3f000, 0x3c0000 }, { 0x3fc00000, 0 }, { 0x3fc00000, 0 } };
		for (k = 0; k < 2; k++) if (miss & mask[side][k]) ai->two.wantR[p] |= researchWanted(s, p, miss & mask[side][k]); }
}

/* 0x48f4f0: the step to do now, -1 none. What it fails to start asks for what it needs; with
 * nothing to do and research wanted the game gives the player every discovery (FIX: not). */
static int pick(Ai *ai, Sim *s, int p, int side)
{
	Ai2 *a = &ai->two;
	uint32_t w = a->want[p], r = a->wantR[p], sk = a->wantS[p];
	int b, step;
	if (simSuppliesMade2(s, p) - simSuppliesUsed2(s, p) < 1 && !a->slot[p][foodStep[side]]) w |= 1;
	if (w & AT->maskA[side]) {
		int last = side == 2 ? 10 : side == 4 ? 8 : 9;
		for (b = 0; b <= last; b++) {
			if (!(w >> b & 1) || (step = AT->bitStep[side][b]) < 0 || a->slot[p][step]) continue;
			if (mayStart(ai, s, p, side, step)) { w &= ~(1u << b); a->want[p] = w; a->wantR[p] = r; a->wantS[p] = sk; return step; }
			{	uint32_t m = missing(ai, s, p, side, AT->type[step], 1);
				w = a->want[p]; r = a->wantR[p]; sk = a->wantS[p];
				wantBuilding(ai, s, side, m, &w, &sk);
				a->want[p] |= w; a->wantR[p] |= r; a->wantS[p] |= sk; }
		}
	}
	if (sk & 0x3f)
		for (b = 0; b < 6; b++) {
			if (!(sk >> b & 1) || (step = AT->bitStep[0][b]) <= 0 || a->slot[p][step]) continue;
			if (mayStart(ai, s, p, side, step)) { sk &= ~(1u << b); a->want[p] = w; a->wantR[p] = r; a->wantS[p] = sk; return step; }
			w = a->want[p]; r = a->wantR[p]; sk = a->wantS[p];
			if (!has(s, p, centre[side], 1) && !a->slot[p][centreStep[side]]) w |= 2;   /* 0x48d620 */
			a->want[p] |= w; a->wantR[p] |= r; a->wantS[p] |= sk;
		}
	if (w & AT->maskB[side]) {
		int lo = side == 2 ? 11 : side == 4 ? 9 : 10, hi = side == 3 ? 23 : side == 4 ? 24 : 26;
		for (b = lo; b <= hi; b++) {
			int t, f;
			if (!(w >> b & 1) || (step = AT->bitStep[side][b]) < 0 || a->slot[p][step]) continue;
			if (mayStart(ai, s, p, side, step)) { w &= ~(1u << b); a->want[p] = w; a->wantR[p] = r; a->wantS[p] = sk; return step; }
			t = AT->type[step]; f = s->stats[t].from;
			{	uint32_t mb = unitMissing(s, p, t), md = ~s->discovered[p] & AT->research[t];
				if (f && !freeOf(ai, s, p, f)) wantStep(ai, s, p, stepOf(ai, s, f, 1));
				w = a->want[p]; r = a->wantR[p]; sk = a->wantS[p];
				wantForUnit(ai, s, p, mb, md, &w, &r);
				a->want[p] |= w; a->wantR[p] |= r; a->wantS[p] |= sk; }
		}
	}
	if (r && !a->fix && s->discovered[p] != (1u << SIM_RESEARCH2) - 1) {   /* 0x48f440, 0x48ee00: the game sets every bit of the word; the engine keeps the 21 discoveries */
		s->discovered[p] = (1u << SIM_RESEARCH2) - 1; a->gifts[p]++;
	}
	a->want[p] = w; a->wantR[p] = r; a->wantS[p] = sk;
	return -1;
}

/* ---- the steps (0x495b20) ---- */

static int hireStep(Ai *ai, Sim *s, int p, int step)
{
	int n = s->stats[AT->type[step]].from, l = simLeader2(s, p), lx = 0, ly = 0, i, best = -1, bd = 99999;
	if (l >= 0) { lx = s->unit[l].sx; ly = s->unit[l].sy; }  /* no leader: the game measures from object 0 (taken as the corner) */
	for (i = 0; i < s->nUnit; i++) {
		const Unit *v = &s->unit[i]; int d;
		if (v->owner != 11 || v->type != n || v->state != UNIT_ALIVE || v->recruit) continue;
		if ((d = apart(lx, ly, v->sx, v->sy)) < bd) { bd = d; best = i; }
	}
	if (best < 0 || simHireDirectFor2(s, p, best, 1500)) return -1;   /* the step's slot is let go at once (0x42f830) */
	ai->two.hires[p]++;
	return 0;
}

static int trainStep(Ai *ai, Sim *s, int p, int step)
{
	const World *w = s->world;
	int t = AT->type[step], from = s->stats[t].from, b = AT->trainAt[t], k, i, best = -1, bd = 99999, rx, ry;
	if (b < 0 || (k = firstBuilding(s, p, b)) < 0 || !unitsOf(s, p, from)) return -1;
	rx = (ai->two.fix ? w->thing[k].x : w->thing[k].y) / WORLD_SQ + AT->door[b][0];   /* the game takes the building's y for both (FIX: x) */
	ry = w->thing[k].y / WORLD_SQ + AT->door[b][1];
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i]; int d;
		if (u->owner != p || u->type != from || !freeUnit(ai, s, i)) continue;
		if (!idle2(u) && !(u->job == JOB_MINE && !u->npath && u->nx < 0)) continue;   /* standing, or at work on a tree (assumed for the game's states 0xb and 0xf1) */
		if ((d = apart(rx, ry, u->sx, u->sy)) < bd) { bd = d; best = i; }
	}
	if (best < 0 || simOrderTrain(s, p, best, simTrainsInto2(s, from, t) == t ? t : t - 1)) return -1;   /* the engine names a training by the first of its pair */
	ai->two.slot[p][step] = (uint16_t)(best + 1); ai->wave[best] |= SLOTTED;
	ai->two.trains[p]++;
	return 0;
}

static int buildStep(Ai *ai, Sim *s, int p, int step)
{
	const World *w = s->world;
	int z = AT->type[step], f = z, level = step == 71 || step == 72 || step == 91 || step == 94 ? 2 : 1, i, b = -1, r;
	if (step == 18 || step == 21 || step == 44 || step == 47) f = z + 1;   /* room for the greater form */
	for (i = 0; i < s->nUnit && b < 0; i++) if (s->unit[i].owner == p && freeUnit(ai, s, i) && simSkill2(s, &s->unit[i], 2) >= level) b = i;
	if (b < 0 || z >= SIM_BUILDING_TYPES) return -1;
	for (r = 0; r <= 20; r++) {
		const Unit *u = &s->unit[b];
		int x0 = u->sx - r, x1 = u->sx + r, y0 = u->sy - r, y1 = u->sy + r, x, y, n, cx[4], cy[4], k;
		if (x0 < 0) x0 = 0;
		if (y0 < 0) y0 = 0;
		if (x1 > 127) x1 = 127;
		if (y1 > 127) y1 = 127;
		for (x = x0; x <= x1; x++)
			for (n = 0; n < 2; n++) {
				cx[0] = x; cy[0] = n ? y1 : y0;
				if (cx[0] - 1 >= 0 && cy[0] - 1 >= 0 && cx[0] - 1 + s->bstats[f].w <= w->gw && cy[0] - 1 + s->bstats[f].h <= w->gh && simCanPlace(s, f, cx[0] - 1, cy[0] - 1, b) && simPathLength(s, b, cx[0] - 1, cy[0] - 1) >= 0)
					goto found;
			}
		for (y = y0 + 1; y <= y1 - 1; y++)
			for (n = 0; n < 2; n++) {
				cx[0] = n ? x1 : x0; cy[0] = y;
				if (cx[0] - 1 >= 0 && cy[0] - 1 >= 0 && cx[0] - 1 + s->bstats[f].w <= w->gw && cy[0] - 1 + s->bstats[f].h <= w->gh && simCanPlace(s, f, cx[0] - 1, cy[0] - 1, b) && simPathLength(s, b, cx[0] - 1, cy[0] - 1) >= 0)
					goto found;
			}
		continue;
found:
		(void)k;
		if (simOrderBuild(s, p, b, z, cx[0] - 1, cy[0] - 1)) return -1;   /* placed where it was tried (the game's order names a square; how it puts the corner was not read); the place is one the builder can walk to, as the game's 0x440b50 asks (taken here as a way there) */
		ai->two.slot[p][step] = (uint16_t)(b + 1); ai->wave[b] |= SLOTTED;
		ai->two.builds[p]++;
		return 0;
	}
	return -1;
}

static int greaterStep(Ai *ai, Sim *s, int p, int step)
{
	int k = firstBuilding(s, p, AT->type[step] - 1);
	if (k < 0 || simOrderGreater2(s, p, k)) return -1;  /* its slot is let go at once, paid or not */
	ai->two.greaters[p]++;
	return 0;
}

static int extendStep(Ai *ai, Sim *s, int p, int step)
{
	int k = AT->type[step], level, i, u = -1;
	for (level = 5; level >= 0 && u < 0; level--)
		for (i = 0; i < s->nUnit && u < 0; i++) if (s->unit[i].owner == p && freeUnit(ai, s, i) && simSkill2(s, &s->unit[i], k) >= level) u = i;
	if (u < 0) return -1;
	{	int side = simSide2(s->unit[u].type);   /* the unit's side's town centre, not the player's (0x494390) */
		if (side < 1 || side > 4 || firstBuilding(s, p, centre[side]) < 0 || simOrderExtend2(s, p, u)) return -1; }   /* the engine sends it to the nearest town centre */
	ai->two.slot[p][step] = (uint16_t)(u + 1); ai->wave[u] |= SLOTTED;
	ai->two.extends[p]++;
	return 0;
}

static void doStep(Ai *ai, Sim *s, int p, int step)
{
	int t = AT->kind[step], r = -1;
	if (step <= 102 && basic(step)) r = hireStep(ai, s, p, step);
	else if (step <= 102 && t == 1 && ((step >= 2 && step <= 3) || (step >= 6 && step <= 8) || step == 11 || step == 12 || (step >= 29 && step <= 33) || step == 36 || step == 37 ||
	                                   (step >= 56 && step <= 62) || (step >= 80 && step <= 85))) r = trainStep(ai, s, p, step);
	else if (step == 17 || step == 19 || step == 22 || step == 43 || step == 45 || step == 48 || step == 68 || step == 89) r = greaterStep(ai, s, p, step);
	else if (step <= 102 && t == 3 && step != 15 && step != 20 && step != 42 && step != 46 && step != 49 && step != 67 && step != 69 && step != 90) r = buildStep(ai, s, p, step);
	else if (step == 137 || step == 138) {
		if (!extendStep(ai, s, p, step)) ai->two.wantS[p] &= ~AT->bit[step];
		return;
	}
	if (!r) ai->two.want[p] &= ~AT->bit[step];
}

/* ---- its units (0x406a10, 0x406060, 0x403b10) ---- */

/* ours: the nearest tree to (cx, cy) that unit i can walk up to, up to 64 squares out. Trees with
 * none of the worker's land next to them (across water or a cliff) are passed over, and a way is
 * tried to at most 8. On Border War the trees near a store were all across a cliff, the nearest
 * one a worker could reach 26 squares off, and the workers stood for the rest of the game. */
static int treeReach(Ai *ai, const Sim *s, int i, int cx, int cy, int *ox, int *oy)
{
	const Unit *u = &s->unit[i];
	int r, x, y, tries = 0, home;
	aiRegions(ai, s);
	home = aiRegionOf(ai, s, u->sx, u->sy);
	for (r = 0; r <= 64; r++)
		for (y = cy - r; y <= cy + r; y++)
			for (x = cx - r; x <= cx + r; x += (y == cy - r || y == cy + r || !r) ? 1 : 2 * r)
				if (simIsSource(s, x, y)) {
					int dx, dy, near = !home;
					for (dy = -1; dy <= 1 && !near; dy++) for (dx = -1; dx <= 1 && !near; dx++) near = aiRegionOf(ai, s, x + dx, y + dy) == home;
					if (!near) continue;
					if (simPathLength(s, i, x, y) >= 0) { *ox = x; *oy = y; return 1; }
					if (++tries >= 8) return 0;
				}
	return 0;
}

static int safeGather[9];
void ai2SafeGather(int p, int r) { if (p >= 0 && p < 9) safeGather[p] = r; }

static int enemyAt(const Sim *s, int p, int x, int y, int r)   /* ours: a fighter of an enemy player within r of (x, y) */
{
	int j;
	for (j = 0; j < s->nUnit; j++) {
		const Unit *v = &s->unit[j];
		if (v->state != UNIT_ALIVE || v->recruit || !v->owner || v->owner > 8 || v->owner == p || simAllied(s, p, v->owner)) continue;
		if ((s->stats[v->type].melee || s->stats[v->type].ranged) && cheb(x, y, v->sx, v->sy) <= r) return 1;
	}
	return 0;
}

static void gather(Ai *ai, Sim *s, int p, int i)
{
	const World *w = s->world; Unit *u = &s->unit[i];
	int k, best = -1, bd = 65000, x = u->sx, y = u->sy, tx, ty;
	if (ai->wave[i] & WAITING) { ai->wave[i] = (uint8_t)(ai->wave[i] - 0x10); return; }
	if (!idle2(u)) return;
	EACH_BUILDING(w, k) {                                   /* its nearest store (0x492200) */
		const Thing *t = &w->thing[k]; int d;
		if (t->owner != p || t->type >= SIM_BUILDING_TYPES || !s->bstats[t->type].store || !simStanding2(s, k)) continue;
		d = cheb(x - s->bstats[t->type].w / 2, y - s->bstats[t->type].h / 2, t->x / WORLD_SQ, t->y / WORLD_SQ);
		if (d < bd) { bd = d; best = k; }
	}
	if (u->loads) {
		if (best >= 0 && !simOrderReturn(s, p, i)) ai->two.gathers[p]++;
		else if (best >= 0) ai->wave[i] = (uint8_t)((ai->wave[i] & 0x0f) | 0xf0);   /* ours: no store it can walk to; asked again in a while, not every step */
		return;
	}
	if (best >= 0) { x = w->thing[best].x / WORLD_SQ + s->bstats[w->thing[best].type].w / 2; y = w->thing[best].y / WORLD_SQ + s->bstats[w->thing[best].type].h / 2; }
	/* ours: the nearest tree it can walk up to (the game's own search pattern, 0x409b70, is not
	 * followed; the one by the store may be across water: the bots found a worker sent to such a
	 * one again and again), by the store, else by the worker, else by a fellow at work; else it
	 * waits a while */
	if (!treeReach(ai, s, i, x, y, &tx, &ty) && !treeReach(ai, s, i, u->sx, u->sy, &tx, &ty)) {
		int j, near = -1, nd = 9999999;
		for (j = 0; j < s->nUnit; j++) {                     /* by its nearest fellow at work (0x4457c0; what 0x4456f0 asks of it is assumed) */
			const Unit *v = &s->unit[j]; int d;
			if (j == i || v->owner != p || !gathering(v)) continue;
			if ((d = apart(u->sx, u->sy, v->sx, v->sy)) < nd) { nd = d; near = j; }
		}
		if (near < 0 || !treeReach(ai, s, i, s->unit[near].sx, s->unit[near].sy, &tx, &ty)) { ai->wave[i] = (uint8_t)((ai->wave[i] & 0x0f) | 0xa0); return; }
	}
	if (safeGather[p] && enemyAt(s, p, tx, ty, safeGather[p])) { ai->wave[i] = (uint8_t)((ai->wave[i] & 0x0f) | 0xf0); return; }   /* a plan's choice: not into enemies */
	if (!simOrderMine(s, p, i, tx, ty)) ai->two.gathers[p]++;
}

static void units(Ai *ai, Sim *s, int p)
{
	int i;
	if (!ai->two.kind[p]) return;                            /* kind 0: its leaders and workers get no instruction, and the rest of 0x406a10 changes nothing here */
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (u->owner != p) continue;
		if (leaderType(u->type) && u->state == UNIT_ABOARD && u->aboard) {   /* 0x403b10: the leader gets out */
			int v = u->aboard - 1;
			if (s->unit[v].owner == p && !s->unit[v].job) simOrderUnload2(s, p, v, s->unit[v].sx, s->unit[v].sy);
		} else if (u->state == UNIT_ALIVE && worker(s, u) && !(ai->wave[i] & SLOTTED)) gather(ai, s, p, i);
	}
}

/* 0x413110: up to 8 squares from the leader the way it looks; none: it looks another way. */
static int outward(Ai *ai, Sim *s, int p, int *ox, int *oy)
{
	const World *w = s->world; int l = simLeader2(s, p), d = ai->two.dir[p] & 7, x, y, n = 0;
	if (l < 0) return 0;
	x = s->unit[l].sx + dx8[d]; y = s->unit[l].sy + dy8[d];
	while (n < 8 && x >= 0 && y >= 0 && x < w->gw && y < w->gh && !w->blocked[y * w->gw + x]) { n++; x += dx8[d]; y += dy8[d]; }
	if (!n) { ai->two.dir[p] = (uint8_t)rnd2(&ai->two, 8); return 0; }
	if (n < 8 || x < 0 || y < 0 || x >= w->gw || y >= w->gh || w->blocked[y * w->gw + x]) { x -= dx8[d]; y -= dy8[d]; }
	*ox = x; *oy = y;
	return 1;
}

static int towerHolder(const Sim *s, const Unit *u)        /* in a tower and holding its ground (0x47b340) */
{
	const World *w = s->world; int k;
	if (!u->in[2] || !(u->stance == STANCE2_DEFENSIVE || u->stance == STANCE2_EVASIVE)) return 0;
	EACH_BUILDING(w, k) {
		const Thing *t = &w->thing[k];
		if (t->x / WORLD_SQ == u->in[0] && t->y / WORLD_SQ == u->in[1]) return t->type == 4 || t->type == 14 || t->type == 25 || t->type == 35;
	}
	return 0;
}
static int ready(const Sim *s, int i)                      /* a fighter with nothing to do, or a wanderer standing (instruction 0 or 5, state 0) */
{
	const Unit *u = &s->unit[i];
	return isFighter(u->type) && u->state == UNIT_ALIVE && !u->recruit && !towerHolder(s, u) &&
	       (idle2(u) || (simExploring2(s, i) && !u->npath && u->nx < 0 && !u->target));
}

/* 0x4460d0: its vehicles wander; while it has more than three fighters standing, and (for a
 * player with a plan) fewer than half its units wandering, up to three of them near each other
 * are sent out from its leader (0x445b70). The game's two ways to go for an enemy it knows of are
 * never taken (the mode they ask for is never set). */
static void outings(Ai *ai, Sim *s, int p)
{
	int i, n = 0, wand = 0, all = 0, take[3], nt = 0, x, y;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (u->owner != p || (u->state != UNIT_ALIVE && u->state != UNIT_ABOARD)) continue;
		all++;
		if (simExploring2(s, i)) wand++;
		if (s->stats[u->type].cls == 2 && idle2(u) && !simExploring2(s, i) && !simRoam2(s, i, u->facing & 7)) { ai->two.explores[p]++; wand++; }
		n += ready(s, i);
	}
	if (n <= 3 || (ai->two.kind[p] && wand >= all / 2) || !outward(ai, s, p, &x, &y)) return;
	for (i = 0; i < s->nUnit && nt < 3; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != p || (ai->wave[i] & GROUPED) || !ready(s, i)) continue;
		if (nt && (abs(s->unit[take[nt - 1]].sx - u->sx) > 5 || abs(s->unit[take[nt - 1]].sy - u->sy) > 5)) continue;
		take[nt++] = i;
	}
	if (!nt) return;
	for (i = 0; i < nt; i++) {
		Unit *u = &s->unit[take[i]];
		int d = x == u->sx && y == u->sy ? u->facing & 7 : simDir8(x - u->sx, y - u->sy);
		if (nt > 1) ai->wave[take[i]] |= GROUPED;
		if (simPathLength(s, take[i], x, y) >= 0) simUnitMove(s, take[i], x, y);
		simRoam2(s, take[i], d);
	}
	ai->two.outings[p]++;
}

/* ---- the creatures (0x4989b0) ---- */

static void mill(Ai *ai, Sim *s, int i)                    /* 0x495040 with 0: now and then a square to one side */
{
	const World *w = s->world; const Unit *u = &s->unit[i]; int x, y, r;
	if (rnd2(&ai->two, 100) != 5) return;
	x = u->sx; y = u->sy;
	r = (int)rnd2(&ai->two, 3); x += r == 1 ? -1 : r == 2 ? 1 : 0;
	r = (int)rnd2(&ai->two, 3); y += r == 1 ? -1 : r == 2 ? 1 : 0;
	if (x > w->gw - 2) x = w->gw - 2;
	if (x < 2) x = 1;
	if (y > w->gh - 2) y = w->gh - 2;
	if (y < 2) y = 1;
	if (w->blocked[y * w->gw + x] || s->occ[y * w->gw + x] || simPathLength(s, i, x, y) < 0) return;
	simUnitMove(s, i, x, y);
}

static void creatures(Ai *ai, Sim *s)
{
	static const int8_t stance[12] = { STANCE2_REACTIVE, -1, STANCE2_REACTIVE, STANCE2_EVASIVE, STANCE2_AGGRESSIVE, STANCE2_REACTIVE, -1, -1, STANCE2_REACTIVE, STANCE2_AGGRESSIVE, -1, STANCE2_AGGRESSIVE };
	int i;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (u->owner || u->state != UNIT_ALIVE || u->type >= 12 || s->stats[u->type].cls != 1) continue;
		if (stance[u->type] >= 0 && !(ai->two.fix && u->stance == STANCE2_EVASIVE)) u->stance = (uint8_t)stance[u->type];   /* every step, so a pacified creature (evasive) does not stay so (FIX: it does) */
		if (!idle2(u) || simExploring2(s, i)) continue;
		switch (u->type) {
		case 1: case 11: simRoam2(s, i, u->facing & 7); break;   /* 0x495040 with 1: off the way it looks */
		case 0: case 2: case 3: case 4: case 9: case 10: mill(ai, s, i); break;   /* the Elder Bonca's grazing (0x445600, order 0xb) is not in: it mills */
		case 8: {	/* the nearest town centre of a player without a computer routine; the game gives every player one, so never in practice */
			const World *w = s->world; int k, best = -1, bd = 99999;
			EACH_BUILDING(w, k) {
				const Thing *t = &w->thing[k]; int d;
				if (t->owner < 1 || t->owner > 8 || ai->two.kind[t->owner] != 0xff || t->type != centre[simPlayerSide2(s, t->owner) & 7 ? simPlayerSide2(s, t->owner) : 0]) continue;
				if ((d = apart(u->sx, u->sy, t->x / WORLD_SQ, t->y / WORLD_SQ)) < bd) { bd = d; best = k; }
			}
			if (best >= 0) simUnitAttackBuilding(s, i, best);
			break; }
		}
	}
}

/* ---- set-up and the step ---- */

static const uint8_t byProduction[4] = { 4, 6, 5, 7 };   /* the map's production: the plan's kind */

void ai2TakeOver(Ai *ai, const Sim *s, int p)
{
	Ai2 *a = &ai->two; int side = simPlayerSide2(s, p), k;
	if (p < 1 || p > 8) return;
	a->kind[p] = byProduction[s->world->slotProduction[p] & 3];
	a->attacks[p] = 1;                                   /* as every computer player on a map played on its own */
	memset(a->slot[p], 0, sizeof a->slot[p]);
	memset(a->target[p], 0, sizeof a->target[p]);
	if (side >= 1 && side <= 4) for (k = AT->first[side]; k < AT->last[side]; k++) a->target[p][k] = s->world->plan2[side - 1 + 4 * a->kind[p]][k - AT->first[side]];
}

void ai2Setup(Ai *ai, const Sim *s, int human, int level, int fix)
{
	/* each campaign map's calls (0x422a80): players 2, 3 and 4; 0 not named, 1 kind 0, 2 kind 0
	 * with attacks, 3 kind 3, 4 the map's production with attacks */
	static const uint8_t mission[49][3] = { { 0 },
		{ 1 }, { 1 }, { 1, 1 }, { 1 }, { 1, 2 }, { 1 }, { 1, 1 }, { 1, 4, 4 }, { 4, 4 }, { 4 }, { 1, 1 }, { 2 }, { 1, 1 }, { 1, 1, 3 }, { 1, 1 }, { 1, 1 },
		{ 1, 1 }, { 1, 1, 3 }, { 1 }, { 1, 1 }, { 1, 1, 3 }, { 1, 1 }, { 2, 1 }, { 1 }, { 1 }, { 1, 0, 3 }, { 1, 1 }, { 1 }, { 4 }, { 1, 2 }, { 0, 1 }, { 1, 2 },
		{ 2, 0, 3 }, { 2 }, { 1 }, { 0 }, { 1 }, { 1 }, { 1, 1 }, { 4, 2, 3 }, { 2 }, { 1, 1 }, { 0 }, { 1 }, { 1, 1 }, { 4, 4 }, { 1, 4 }, { 1, 1 } };
	Ai2 *a = &ai->two; int p, side, k;
	memset(a, 0, sizeof *a);
	memset(a->kind, 0xff, sizeof a->kind);
	a->fix = (uint8_t)(fix != 0); a->rng = 0x5eed2u;
	for (p = 1; p <= 8; p++) {
		int any = 0, i;
		for (i = 0; i < s->nUnit && !any; i++) any = s->unit[i].owner == p && s->unit[i].state != UNIT_DEAD;
		for (i = 0; i < s->world->nThing && !any; i++) any = s->world->thing[i].owner == p && s->world->thing[i].kind == THING_BUILDING;
		if (!any) continue;                             /* only players the map has (the game: its record's +0x354) */
		if (p != human && !ai->on[p]) continue;
		a->kind[p] = p == human ? 0 : byProduction[s->world->slotProduction[p] & 3];
		a->attacks[p] = p != human && !level;           /* a map played on its own: every computer player goes out (0x4c6174) */
	}
	if (level >= 1 && level <= 48) {
		a->kind[0] = 1;
		for (k = 0; k < 3; k++) {
			int c = mission[level][k]; p = 2 + k;
			if (!c) continue;
			a->kind[p] = (uint8_t)(c == 1 || c == 2 ? 0 : c == 3 ? 3 : byProduction[s->world->slotProduction[p] & 3]);
			a->attacks[p] = (uint8_t)(c == 2 || c == 4);
		}
	}
	for (p = 1; p <= 8; p++) {                          /* the map's plan numbers for the side and kind (0x499140; the side's last step is not copied) */
		side = simPlayerSide2(s, p);
		if (a->kind[p] == 0xff || side < 1 || side > 4 || a->kind[p] > 8) continue;
		for (k = AT->first[side]; k < AT->last[side]; k++) a->target[p][k] = s->world->plan2[side - 1 + 4 * a->kind[p]][k - AT->first[side]];
	}
}

void ai2Step(Ai *ai, Sim *s)
{
	Ai2 *a = &ai->two; int p, i, k;
	uint32_t g = (uint32_t)((uint64_t)s->tick * 16 / SIM_HZ) + 1;
	if (g == a->steps) return;                           /* once a game step, 16 a second */
	a->steps = g;
	a->runs++;
	for (i = 0; i < s->nUnit && i < ai->capUnit; i++) {  /* the steps' units: let go when they stand again or are gone (0x404470) */
		ai->wave[i] &= (uint8_t)~SLOTTED;
		if (s->unit[i].state != UNIT_ALIVE && s->unit[i].state != UNIT_ABOARD) ai->wave[i] = 0;
	}
	for (p = 1; p <= 8; p++)
		for (k = 0; k < AI2_STEPS; k++) {
			int u = a->slot[p][k] - 1;
			if (u < 0) continue;
			if (u >= s->nUnit || s->unit[u].owner != p || s->unit[u].state != UNIT_ALIVE || idle2(&s->unit[u])) a->slot[p][k] = 0;
			else ai->wave[u] |= SLOTTED;
		}
	if (a->kind[0] == 1) creatures(ai, s);
	for (p = 1; p <= 8; p++) {
		int side = simPlayerSide2(s, p), step;
		if (a->kind[p] == 0xff || a->kind[p] == 1) continue;
		if (!ai->on[p]) continue;                        /* the person's own units are left to them */
		if (a->attacks[p]) outings(ai, s, p);
		if (a->fix && a->steps % 160 == (uint32_t)p) {             /* FIX: the game's player never lowers its control bridges (only a click does, docs/formats.md); on Border War sides 3 and 4 start with their workers across the water from their stores */
			const World *w = s->world;
			for (k = 0; k < w->nThing; k++)
				if (w->thing[k].kind == THING_BRIDGE && w->thing[k].type == WW2_CONTROL && w->thing[k].owner == p && !w->thing[k].frame) simToggleBridge2(s, p, k);
		}
		if (a->kind[p] >= 3 && a->kind[p] <= 7 && side >= 1 && side <= 4) {
			plan(ai, s, p, side);
			if ((step = pick(ai, s, p, side)) >= 0) doStep(ai, s, p, step);
		}
		units(ai, s, p);
	}
}
