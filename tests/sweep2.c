#define _POSIX_C_SOURCE 200809L
/* sweep2 WARWIND2_DIR [MINUTES] [MAP...]: loads every War Wind II map (the 58 of
 * SCENARIO/LEVELS/LEVELS.DAT and those in DATA/NETWORK), or the maps named, and lets every side's
 * fighters go for the nearest enemy for MINUTES of game time (default 3): there is no computer
 * player in it, so this is only a fight everywhere at once (with SWEEP_AI set the computer
 * players of engine/ai2.c play every side instead, and the line counts what they did). Meanwhile each side's
 * workers cut the nearest trees and bring the loads home, whoever has the Persuasion skill hires
 * the townspeople near it, and every ten seconds each side tries one training and one building
 * (the first of its side's it may build and has none of, at the nearest place that takes it). Each step it checks
 * the rules in check.h, and that no side's resources fall below nothing or pass what its stores
 * hold. Each map runs in a process of its own, several at once; a crash or a hang (no
 * end after five real minutes) is reported and the sweep goes on. Prints one line a map and exits
 * 1 if any map failed. Uses your own War Wind II data. */
#include "../engine/hall.h"
#include "../engine/sim.h"
#include "../engine/ww2exe.h"
#include "../engine/ai.h"
#include "../engine/victory.h"
#include "../engine/save.h"
#include "../engine/fog.h"
#include "check.h"
#include "plan2.h"
#include "../engine/audit.h"
#include <dirent.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#define MAXMAPS 128
#define HANG_SECONDS 300
#define STUCK (60 * SIM_HZ)            /* a unit with a way to go that has not moved this long is counted */

static int cheb2(const Unit *a, const Unit *b)
{
	int dx = abs(a->sx - b->sx), dy = abs(a->sy - b->sy);
	return dx > dy ? dx : dy;
}

static const uint8_t trainings[] = { 18, 20, 22, 37, 39, 41, 54, 56, 72, 74, 76, 30, 47, 61, 62, 65, 48 };

static int isWorker(const Sim *s, const Unit *u) { int f = s->stats[u->type].from; return f >= 86 && f <= 95; }

/* The nearest tree to the unit within 24 squares: 1 and its square, or 0. */
static int nearTree(const Sim *s, const Unit *u, int *ox, int *oy)
{
	int r, x, y;
	for (r = 1; r <= 24; r++)
		for (y = u->sy - r; y <= u->sy + r; y++)
			for (x = u->sx - r; x <= u->sx + r; x++)
				if ((abs(x - u->sx) == r || abs(y - u->sy) == r) && simIsSource(s, x, y)) { *ox = x; *oy = y; return 1; }
	return 0;
}

/* The nearest butanium a Workbot works at (feature frames 252-254). */
static int nearButanium(const Sim *s, const Unit *u, int *ox, int *oy)
{
	const World *w = s->world; int x, y, bd = 1 << 20, found = 0;
	for (y = 0; y < w->gh; y++) for (x = 0; x < w->gw; x++) {
		int k, d;
		if (x < 0 || y < 0 || x >= w->gw || y >= w->gh || (k = w->plant[y * w->gw + x]) < 0 || w->thing[k].frame < 252 || w->thing[k].frame > 254) continue;
		d = abs(x - u->sx) > abs(y - u->sy) ? abs(x - u->sx) : abs(y - u->sy);
		if (d < bd) { bd = d; *ox = x; *oy = y; found = 1; }
	}
	return found;
}

/* Every thing to carry is in one place: lying on the map, or in one place of one unit. */
static int itemsWhole(const Sim *s, const char *map)
{
	const World *w = s->world; int i, j, k;
	for (i = 0; i < w->nThing; i++) {
		int held = 0;
		if (simItemKind2(s, i) < 0) continue;
		for (j = 0; j < s->nUnit; j++) for (k = 0; k < SIM_SLOTS; k++) held += s->unit[j].state != UNIT_DEAD && s->unit[j].item[k] == i + 1;
		if (held + (w->thing[i].kind == THING_FEATURE) != 1) { printf("%-34s item %d (kind %d) is held %d times and %s\n", map, i, simItemKind2(s, i), held, w->thing[i].kind == THING_FEATURE ? "lies on the map" : "does not lie on the map"); return 0; }
	}
	return 1;
}

/* SWEEP_ITEMS: a being of player 1's walks to the nearest thing it can reach, must have it in
 * hand when it gets there, puts it down again and must then have a free hand and the thing at
 * its feet or beside it. Returns 1 picked up and put down, 0 nothing to try, -1 wrong (printed). */
static int itemWalk(Sim *s, const char *map)
{
	World *w = s->world; int i, k, best = -1, who = -1, bd = 0, kind, t;
	s->human = 1;
	for (i = 0; i < s->nUnit && best < 0; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != 1 || u->state != UNIT_ALIVE || s->stats[u->type].cls != 1 || u->type < 12 || !s->stats[u->type].speed || simFreeSlots(s, u) < 1) continue;
		for (k = 0; k < w->nThing; k++) {
			int d;
			if (w->thing[k].kind != THING_FEATURE || simItemKind2(s, k) < 0 || simItemKind2(s, k) == ITEM2_SUPPLIES) continue;
			if (abs(w->thing[k].x / WORLD_SQ - u->sx) > 40 || abs(w->thing[k].y / WORLD_SQ - u->sy) > 40) continue;
			d = simPathLength(s, i, w->thing[k].x / WORLD_SQ, w->thing[k].y / WORLD_SQ);
			if (d > 0 && (best < 0 || d < bd)) { best = k; bd = d; who = i; }
		}
	}
	if (best < 0) return 0;
	kind = simItemKind2(s, best);
	simUnitMove(s, who, w->thing[best].x / WORLD_SQ, w->thing[best].y / WORLD_SQ);
	for (t = 0; t < 120 * SIM_HZ && s->unit[who].state == UNIT_ALIVE && w->thing[best].kind == THING_FEATURE; t++) { simStep(s); if (t % (4 * SIM_HZ) == 4 * SIM_HZ - 1 && !s->unit[who].npath && s->unit[who].nx < 0 && !s->unit[who].target) simUnitMove(s, who, w->thing[best].x / WORLD_SQ, w->thing[best].y / WORLD_SQ);   /* it stopped short (somebody stood there): told again */ if (check(s, s->tick) || !itemsWhole(s, map)) return -1; }
	if (s->unit[who].state != UNIT_ALIVE) return 0;         /* it fell on the way */
	for (k = 0; k < SIM_SLOTS && s->unit[who].item[k] != best + 1; k++) ;
	if (k == SIM_SLOTS && (s->unit[who].target || s->unit[who].targetB || (s->occ[(w->thing[best].y / WORLD_SQ) * w->gw + w->thing[best].x / WORLD_SQ] && s->occ[(w->thing[best].y / WORLD_SQ) * w->gw + w->thing[best].x / WORLD_SQ] != who + 1))) return 0;   /* it was drawn into a fight, or somebody stands on the thing */
	if (k == SIM_SLOTS && getenv("SWEEP_TRACE")) { int q = (w->thing[best].y / WORLD_SQ) * w->gw + w->thing[best].x / WORLD_SQ; printf("  square: blocked %d ground %x occ %d; unit job %d npath %d free %d loads %d carry %d items %d %d %d %d\n", w->blocked[q], w->ground[q], s->occ[q], s->unit[who].job, s->unit[who].npath, simFreeSlots(s, &s->unit[who]), s->unit[who].loads, s->stats[s->unit[who].type].carry, s->unit[who].item[0], s->unit[who].item[1], s->unit[who].item[2], s->unit[who].item[3]); }
	if (k == SIM_SLOTS) { printf("%-34s unit %d (type %d) at %d,%d did not take item %d (kind %d) at %d,%d, %d squares off\n", map, who, s->unit[who].type, s->unit[who].sx, s->unit[who].sy, best, kind, w->thing[best].x / WORLD_SQ, w->thing[best].y / WORLD_SQ, bd); return -1; }
	if (simOrderDrop(s, 1, who) || s->unit[who].item[k] || w->thing[best].kind != THING_FEATURE || abs(w->thing[best].x / WORLD_SQ - s->unit[who].sx) > 3 || abs(w->thing[best].y / WORLD_SQ - s->unit[who].sy) > 3 || simItemKind2(s, best) != kind) {
		printf("%-34s unit %d could not put item %d (kind %d) down again\n", map, who, best, kind); return -1;
	}
	return itemsWhole(s, map) ? 1 : -1;
}

/* SWEEP_USE: a being of player 1's is handed one thing after another (simGiveItem2) and uses it,
 * and what the rules say must follow: held things change its armour, eating and skills and
 * change them back when put down; a Medical Kit heals up to three times and not at full life; a
 * Teleport Device takes it to an open square for half its life and not farther than six; a bomb
 * goes off in the hands of a unit without the bomb skill, or is thrown, lies and goes off; a
 * Rage Potion gives 5 armour and the unit is dead 250 steps later. Every thing stays in one
 * place throughout. Returns the number of things tried, -1 wrong (printed). */
static int useSubject(const Sim *s, int skilled)
{
	int i;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != 1 || u->state != UNIT_ALIVE || s->stats[u->type].cls != 1 || u->type < 12 || !s->stats[u->type].speed || u->in[2] || simFreeSlots(s, u) < 1) continue;
		if (skilled >= 0 && (simSkill2(s, u, 1) >= 1) != skilled) continue;
		return i;
	}
	return -1;
}

/* SWEEP_SETS: the mines and alarms a map brings are live (a Trip Mine's square is marked, an
 * alarm has its life), and every alarm rings exactly when a unit the rule names is within 8.
 * Then, with a being of player 1's: its own Trip Mine does nothing under it; a Remote Mine goes
 * off for its owner alone, takes the mine next to it with it and hurts an alarm beside it by the
 * roll less 1, but not its owner's own; another owner's alarm near the being rings; another
 * owner's Trip Mine goes off under it for 60 less its armour (the being's own mine beside it,
 * set off by the first, does nothing to it). Last, the units of player 1's with the Construction for it lay one of each thing
 * by order: paid at the square, there after its time, and nobody without the skill may. */
#define SET_FAIL(...) do { printf("%-34s ", map); printf(__VA_ARGS__); printf("\n"); return -1; } while (0)
static int alarmWants(const Sim *s, const Thing *t)       /* the rule, said again here: is there a unit that makes this alarm ring */
{
	int j, x = t->x / WORLD_SQ, y = t->y / WORLD_SQ;
	for (j = 0; j < s->nUnit; j++) {
		const Unit *v = &s->unit[j];
		if (v->state != UNIT_ALIVE || v->owner == t->owner || abs(v->sx - x) > 8 || abs(v->sy - y) > 8) continue;
		if (s->stats[v->type].cls == 2 ? v->owner != 0 : v->owner < 5) return 1;
	}
	return 0;
}

static int openNear(Sim *s, int who, int dist, int far, int *ox, int *oy)   /* a square `dist` squares off the unit, a short walk away, where a mine may lie and nothing stands; far: at least that far from (ox, oy) as given */
{
	const World *w = s->world; const Unit *u = &s->unit[who];
	int x, y, ax = *ox, ay = *oy;
	for (y = u->sy - dist; y <= u->sy + dist; y++)
		for (x = u->sx - dist; x <= u->sx + dist; x++) {
			int d = abs(x - u->sx) > abs(y - u->sy) ? abs(x - u->sx) : abs(y - u->sy), k, len;
			if (d != dist || x < 1 || y < 1 || x >= w->gw - 1 || y >= w->gh - 1) continue;
			if (far && abs(x - ax) < far && abs(y - ay) < far) continue;
			k = y * w->gw + x;
			if (w->blocked[k] || s->occ[k] || (w->ground[k] & (GROUND_FOREST | GROUND_WATER | GROUND_CRYSTAL)) || simSetAt2(s, x, y) >= 0) continue;
			len = simPathLength(s, who, x, y);
			if (len < 1 || len > dist + 2) continue;
			*ox = x; *oy = y;
			return 1;
		}
	return 0;
}

static int setsCheck(Sim *s, const char *map, int cnt[8])
{
	World *w = s->world; Unit *u; int i, who, t, x, y, k, m, a2;
	s->human = 1;
	for (i = 0; i < w->nThing; i++) {
		const Thing *th = &w->thing[i];
		if (th->kind != THING_WALL || (th->type >= WW2_BARRICADE && th->type <= WW2_ROAD_YAVAUN)) continue;
		if (th->type < WW2_TRIP || th->type > WW2_ALARM) SET_FAIL("thing %d: a set object of type %d", i, th->type);
		if (th->type == WW2_TRIP) { cnt[0]++; if (!(w->ground[(th->y / WORLD_SQ) * w->gw + th->x / WORLD_SQ] & GROUND_MINE)) SET_FAIL("thing %d: a Trip Mine whose square is not marked", i); }
		if (th->type == WW2_ALARM) { cnt[1]++; if (s->bhp[i] != 50) SET_FAIL("thing %d: an alarm with %d life", i, s->bhp[i]); }
	}
	for (t = 0; t < 33; t++) simStep(s);
	for (i = 0; i < w->nThing; i++) {
		const Thing *th = &w->thing[i];
		if (th->kind == THING_WALL && th->type == WW2_ALARM && (th->frame == WW2_ALARM_RINGS) != alarmWants(s, th) && (s->tick & 15) == 0)
			SET_FAIL("thing %d: the alarm at %d,%d %s", i, th->x / WORLD_SQ, th->y / WORLD_SQ, th->frame == WW2_ALARM_RINGS ? "rings at nobody" : "is silent with a unit in reach");
	}
	if ((who = useSubject(s, -1)) < 0) return 0;
	u = &s->unit[who];
	/* laying by order comes first, while everybody is whole */
	{
		static const int need[4] = { 3, 2, 1, 2 };
		int what;
		for (what = LAY2_TRIP; what <= LAY2_BOMB; what++) {
			int b = -1, j, price, but = 0, r, tx = -1, ty = -1, began;
			long res0, but0;
			for (j = 0; j < s->nUnit && b < 0; j++) {
				const Unit *v = &s->unit[j];
				int c, nd = what == LAY2_BOMB ? (simSide2(v->type) == 1 ? 3 : 2) : need[what - LAY2_TRIP];
				if (v->owner != 1 || v->state != UNIT_ALIVE || s->stats[v->type].cls != 1 || !s->stats[v->type].speed || v->in[2]) continue;
				c = simSkill2(s, v, 3);
				if (c < nd) { if (simMayLay2(s, j, what) != SIM_CANNOT) SET_FAIL("unit %d (Construction %d) may lay thing %d", j, c, what); continue; }
				b = j;
			}
			if (b < 0) continue;
			price = simLayPrice2(s, what, &but);
			if (price < 1) SET_FAIL("thing %d has no price", what);
			s->resources[1] = 0;
			if (simMayLay2(s, b, what) != SIM_NEED_RESOURCES) SET_FAIL("unit %d may lay thing %d with nothing to pay", b, what);
			s->resources[1] = 5000; s->butanium[1] = but;
			if (simMayLay2(s, b, what)) SET_FAIL("unit %d may not lay thing %d (%d)", b, what, simMayLay2(s, b, what));
			if (!openNear(s, b, 2, 0, &tx, &ty)) continue;        /* nowhere near to put it */
			if (but) { s->butanium[1] = 0; if (simOrderLay2(s, 1, b, what, tx, ty) != SIM_NEED_BUTANIUM) SET_FAIL("unit %d: thing %d ordered without its butanium", b, what); s->butanium[1] = but; }
			if (simOrderLay2(s, 2, b, what, tx, ty) != SIM_CANNOT) SET_FAIL("unit %d took a laying order from another player", b);
			res0 = s->resources[1]; but0 = s->butanium[1];
			if ((r = simOrderLay2(s, 1, b, what, tx, ty))) SET_FAIL("unit %d: laying thing %d at %d,%d refused (%d)", b, what, tx, ty, r);
			began = -1;
			for (t = 0; t < 90 * SIM_HZ && s->unit[b].state == UNIT_ALIVE && s->unit[b].job == JOB_LAY; t++) {
				s->unit[b].hp = s->stats[s->unit[b].type].hp;       /* it is not to die at work in this test */
				simStep(s);
				if (began < 0 && s->resources[1] != res0) began = t;
			}
			if (s->unit[b].state != UNIT_ALIVE) continue;
			if (began < 0) { cnt[6]++; continue; }                  /* it could not get beside the square: nothing paid, nothing laid */
			if (res0 - s->resources[1] != price || but0 - s->butanium[1] != but) SET_FAIL("unit %d: thing %d cost %ld resources and %ld butanium, not %d and %d", b, what, res0 - s->resources[1], but0 - s->butanium[1], price, but);
			if (what == LAY2_BOMB) {
				int found = 0;
				for (i = 0; i < w->nThing; i++) found |= w->thing[i].kind == THING_FEATURE && w->thing[i].type == WORLD_WW2_ITEM && w->thing[i].x / WORLD_SQ == tx && w->thing[i].y / WORLD_SQ == ty && simItemKind2(s, i) == ITEM2_CHEMICAL;
				if (!found) SET_FAIL("unit %d: no Chemical Bomb lies at %d,%d after the order", b, tx, ty);
			} else {
				k = simSetAt2(s, tx, ty);
				if (k < 0 || w->thing[k].type != WW2_TRIP + (what - LAY2_TRIP) || w->thing[k].owner != 1) SET_FAIL("unit %d: thing %d is not at %d,%d after the order", b, what, tx, ty);
				if (what == LAY2_REMOTE && simDetonate2(s, 1, k)) SET_FAIL("the Remote Mine just laid did not go off");
			}
			if (t - began < 20) SET_FAIL("unit %d: thing %d took %d steps", b, what, t - began);
			cnt[2 + what - LAY2_TRIP]++;
			if (!itemsWhole(s, map)) return -1;
		}
	}
	if (u->state != UNIT_ALIVE) return 1;
	u->hp = s->stats[u->type].hp; u->stunUntil = 0;
	/* a Remote Mine: its owner's alone; it takes the mine beside it along, and hurts the alarm */
	x = y = -1;
	if (openNear(s, who, 4, 0, &x, &y)) {
		int r1 = simPlaceSet2(s, 1, WW2_REMOTE, x, y), r2 = simPlaceSet2(s, 1, WW2_REMOTE, x + 1, y), al = simPlaceSet2(s, 2, WW2_ALARM, x - 1, y), al1 = simPlaceSet2(s, 1, WW2_ALARM, x, y - 1);
		if (r1 < 0) SET_FAIL("no Remote Mine could be put at %d,%d", x, y);
		if (simPlaceSet2(s, 1, WW2_TRIP, x, y) >= 0) SET_FAIL("two mines on %d,%d", x, y);
		if (simDetonate2(s, 2, r1) != -1 || w->thing[r1].kind != THING_WALL) SET_FAIL("a Remote Mine went off for another player");
		if (simDetonate2(s, 1, r1) || w->thing[r1].kind != THING_GONE) SET_FAIL("a Remote Mine did not go off for its owner");
		if (r2 >= 0 && w->thing[r2].kind != THING_GONE) SET_FAIL("the mine beside it did not go off with it");
		if (al >= 0 && w->thing[al].kind == THING_WALL && (s->bhp[al] > 47 || s->bhp[al] < 50 - 2 * 12)) SET_FAIL("player 2's alarm beside it has %d life left", s->bhp[al]);
		if (al1 >= 0 && (w->thing[al1].kind != THING_WALL || s->bhp[al1] != 50)) SET_FAIL("player 1's mine hurt player 1's alarm (%d left)", s->bhp[al1]);
		if (simDetonate2(s, 1, r1) != -1) SET_FAIL("a mine went off twice");
	}
	if (u->state != UNIT_ALIVE) return 1;
	/* another owner's alarm near the being rings */
	x = y = -1;
	if (openNear(s, who, 3, 0, &x, &y) && (a2 = simPlaceSet2(s, 2, WW2_ALARM, x, y)) >= 0) {
		for (t = 0; t < 17; t++) simStep(s);
		if (u->state == UNIT_ALIVE && abs(u->sx - x) <= 8 && abs(u->sy - y) <= 8 && w->thing[a2].kind == THING_WALL && w->thing[a2].frame != WW2_ALARM_RINGS) SET_FAIL("player 2's alarm at %d,%d does not ring at unit %d", x, y, who);
	}
	if (u->state != UNIT_ALIVE) return 1;
	/* its own Trip Mine, walked onto; then another owner's beside that one */
	x = y = -1;
	if (!openNear(s, who, 1, 0, &x, &y)) return 1;
	if ((m = simPlaceSet2(s, 1, WW2_TRIP, x, y)) < 0) SET_FAIL("no Trip Mine could be put at %d,%d", x, y);
	{ int j; for (j = 0; j < s->nUnit; j++) s->unit[j].selected = j == who; }
	simOrderMove(s, 1, x, y);
	for (t = 0; t < 10 * SIM_HZ && u->state == UNIT_ALIVE && !(u->sx == x && u->sy == y && u->nx < 0); t++) simStep(s);
	if (u->state != UNIT_ALIVE || u->sx != x || u->sy != y) return 1;
	if (w->thing[m].kind != THING_WALL) SET_FAIL("unit %d's own Trip Mine went off under it", who);
	{
		int ex = x, ey = y, e, arm, want, hp0 = 0, mines0 = 0, mines1 = 0;
		if (!openNear(s, who, 1, 0, &ex, &ey)) return 1;
		if ((e = simPlaceSet2(s, 2, WW2_TRIP, ex, ey)) < 0) SET_FAIL("no Trip Mine could be put at %d,%d", ex, ey);
		u->hp = 400; u->stunUntil = 0;                      /* life enough to count what both mines take */
		arm = simArmour2(s, u) + (s->stats[u->type].kind == 3 ? 3 : 0);
		want = 60 - arm > 0 ? 60 - arm : 0;                 /* its own mine beside it goes off too and does nothing to it */
		simOrderMove(s, 1, ex, ey);
		for (t = 0; t < 10 * SIM_HZ && u->state == UNIT_ALIVE && w->thing[e].kind == THING_WALL; t++) {
			hp0 = u->hp; mines0 = 0;
			for (i = 0; i < w->nThing; i++) mines0 += w->thing[i].kind == THING_WALL && (w->thing[i].type == WW2_TRIP || w->thing[i].type == WW2_REMOTE);
			simStep(s);
		}
		for (i = 0; i < w->nThing; i++) mines1 += w->thing[i].kind == THING_WALL && (w->thing[i].type == WW2_TRIP || w->thing[i].type == WW2_REMOTE);
		if (w->thing[e].kind == THING_WALL) { cnt[7]++; return 1; }   /* it never got there */
		if (!(u->sx == ex && u->sy == ey) && u->state == UNIT_ALIVE) SET_FAIL("player 2's Trip Mine at %d,%d went off with unit %d at %d,%d", ex, ey, who, u->sx, u->sy);
		if (w->thing[m].kind == THING_WALL) SET_FAIL("the Trip Mine beside it did not go off with it");
		/* exactly the two mines' worth, but for a blow that lands in the same step (up to 25); a mine of the map's caught in the blast adds its own */
		if (u->state != UNIT_ALIVE || hp0 - u->hp < want || (mines0 - mines1 == 2 && hp0 - u->hp > want + 25)) SET_FAIL("unit %d (armour %d) lost %d on player 2's Trip Mine with its own beside it, %d wanted", who, arm, hp0 - u->hp, want);
		if (w->ground[ey * w->gw + ex] & GROUND_MINE) SET_FAIL("the square is still marked after the mine went off");
	}
	return itemsWhole(s, map) ? 2 : -1;
}

/* SWEEP_SPELLS: spells and inventions. On every map: the two tables agree (each kind's list
 * holds, level by level, spells of that level, 6, 6, 6, 4 and 8 of them), and every unit's list
 * is what its magic skill gives. Then, where a free 4 x 4 block of open land is near a being of
 * player 1's, the map's own units are held still and a caster of each kind is put there with a
 * friend, a foe, a nobody's unit and (where the types exist) a machine and a butanium burner, and
 * every spell the engine does is cast and its rule checked: the mana it takes, what it does,
 * when it comes to nothing (and then takes no mana), the two-spell limit, how it wears off. */
#define SP_FAIL(...) do { printf("%-34s ", map); printf(__VA_ARGS__); printf("\n"); return -1; } while (0)
#define SU(i) (&s->unit[i])
static void spSteps(Sim *s, int n) { while (n-- > 0) simStep(s); }
static int spCast(Sim *s, int c, int spell, int tx, int ty)   /* orders it and, for a spell on a place, lets the caster do it; the order's answer */
{
	int r = simOrderCast2(s, 1, c, spell, tx, ty), n = 0;
	if (r) return r;
	while (SU(c)->cast && n++ < 400) simStep(s);
	return SU(c)->cast ? -9 : 0;
}

static int spellsCheck(Sim *s, const char *map, int cnt[SIM_SPELLS2 + 4])
{
	static const int want[5] = { 6, 6, 6, 4, 8 }, casterType[5] = { 23, 21, 42, 39, 73 };
	static const int makes[][2] = { { SPELL2_POISON, ITEM2_POISON }, { SPELL2_RAGE, ITEM2_RAGE }, { SPELL2_OIL, ITEM2_OIL }, { SPELL2_RATIONS, ITEM2_RATIONS },
		{ SPELL2_DEFOLIANT, ITEM2_DEFOLIATE }, { SPELL2_CRYO, ITEM2_CRYO }, { SPELL2_TOOLS, ITEM2_TOOLS }, { SPELL2_CHEMICAL, ITEM2_CHEMICAL },
		{ SPELL2_MEDKIT, ITEM2_MEDKIT }, { SPELL2_ARMOUR, ITEM2_ARMOUR }, { SPELL2_TELEPORT, ITEM2_TELEPORT } };
	World *w = s->world;
	uint8_t list[SIM_SPELLS2];
	static int hpAll[4096];
	int row, l, j, k, i, n, n0 = s->nUnit, who, bx = -1, by = -1, C[5], F, E, W, M = -1, B = -1, X = -1, D = -1, type, mt = -1, bt = -1, xt = -1;
	s->human = 1;
	for (row = 0; row < 5; row++) {                          /* the two tables */
		for (k = s->spellFirst2[row], n = 0, l = 0; l < 6; l++)
			for (j = 0; j < s->spellN2[row][l]; j++, k++, n++) {
				if (k == SPELL2_FOG) k++;
				if (k >= SIM_SPELLS2 || s->spell2[k].level != l + 1) SP_FAIL("kind %d: its list has spell %d at level %d, the spell table says level %d", row, k, l + 1, k < SIM_SPELLS2 ? s->spell2[k].level : -1);
			}
		if (n != want[row]) SP_FAIL("kind %d has %d spells, wanted %d", row, n, want[row]);
	}
	for (i = 0; i < s->nUnit; i++) {                         /* every unit's list */
		const Unit *u = SU(i); const UnitStats *st = &s->stats[u->type];
		int lvl = simSpellLevel2(s, u), exp = 0;
		if (u->state != UNIT_ALIVE) continue;
		if ((lvl > 0) != (st->mana > 0 && st->skill[7] > 0)) SP_FAIL("unit %d (type %d): spell level %d with mana %d and magic skill %d", i, u->type, lvl, st->mana, st->skill[7]);
		for (l = 0; l < lvl; l++) exp += s->spellN2[st->side5][l];
		n = simSpells2(s, u, list);
		if (n != exp) SP_FAIL("unit %d (type %d, level %d): %d spells listed, wanted %d", i, u->type, lvl, n, exp);
		for (k = 0; k < n; k++) {
			int r = simMayCast2(s, i, list[k]);
			if (list[k] == SPELL2_FOG || s->spell2[list[k]].level > lvl) SP_FAIL("unit %d (type %d, level %d) is offered spell %d", i, u->type, lvl, list[k]);
			if (r != 0 && r != SIM_NEED_MANA && r != SIM_SPELL_NOT && r != SIM_CANNOT) SP_FAIL("unit %d: may it cast %d: %d", i, list[k], r);
			if ((r == SIM_SPELL_NOT) != !(SPELL2_DONE >> list[k] & 1) && u->stunUntil <= s->tick) SP_FAIL("unit %d: spell %d: answer %d", i, list[k], r);
		}
		for (k = 0; k < SIM_SPELLS2; k++) {
			for (j = 0; j < n && list[j] != k; j++) ;
			if (j == n && simMayCast2(s, i, k) != SIM_CANNOT) SP_FAIL("unit %d (type %d) may cast spell %d, which is not in its list", i, u->type, k);
		}
		cnt[SIM_SPELLS2] += lvl > 0;
		if (lvl > 0 && u->owner == 1 && getenv("SWEEP_SPELLS_WHO")) printf("%-34s   player 1's unit %d: type %d, level %d, mana %d, at %d,%d\n", map, i, u->type, lvl, u->mana, u->sx, u->sy);
	}
	{                                                     /* the spell levels a building researches */
		static const uint8_t rule[7][2] = { { 0, 6 }, { 0, 4 }, { 0, 6 }, { 1, 4 }, { 1, 6 }, { 0, 6 }, { 1, 4 } };
		long res[9], inf[9]; uint8_t keep[9][2]; int done = 0, c;
		memcpy(res, s->resources, sizeof res); memcpy(inf, s->influence, sizeof inf); memcpy(keep, s->magic2, sizeof keep);
		for (i = 1; i <= 8; i++) if (s->magic2[i][0] != 1 || s->magic2[i][1] != 1) SP_FAIL("player %d starts at spell levels %d and %d", i, s->magic2[i][0], s->magic2[i][1]);
		for (i = 0; i < w->nThing; i++) {
			const Thing *t = &w->thing[i]; int p = t->owner;
			if (t->kind != THING_BUILDING || p < 1 || p > 8 || t->type >= SIM_BUILDING_TYPES || s->bhp[i] != s->bstats[t->type].hp || simResearching2(s, i) >= 0) continue;
			s->resources[p] = s->influence[p] = 100000;
			if (p == 1 && (s->bstats[t->type].offers >> SIM_RESEARCH2) && getenv("SWEEP_SPELLS_WHO")) printf("%-34s   player 1's building %d: type %d at %d,%d researches spell levels\n", map, i, t->type, t->x / WORLD_SQ, t->y / WORLD_SQ);
			for (k = SIM_RESEARCH2; k < SIM_RESEARCH2_ALL; k++) {
				int which = rule[k - SIM_RESEARCH2][0], top = rule[k - SIM_RESEARCH2][1], offers = s->bstats[t->type].offers >> k & 1;
				for (c = 0; c <= 6; c++) {
					int lvl, r;
					s->magic2[p][which] = (uint8_t)c; s->magic2[p][!which] = 3;
					lvl = simSpellResearch2(s, p, k); r = simMayResearch2(s, p, i, k);
					if (lvl != (c > 0 && c < top ? c + 1 : 0) || r != (offers && lvl ? 0 : -1)) SP_FAIL("building %d (type %d) and research %d at spell level %d: next level %d, answer %d (it %s)", i, t->type, k, c, lvl, r, offers ? "offers it" : "does not offer it");
				}
				s->magic2[p][0] = keep[p][0]; s->magic2[p][1] = keep[p][1];
				if (offers && !done && simMayResearch2(s, p, i, k) == 0) {   /* one of them, by order */
					long r0 = s->resources[p]; uint32_t d0 = s->discovered[p]; uint8_t quick = s->quickWork; int n2 = 0;
					s->quickWork = 1;
					if (simOrderResearch2(s, p, i, k) || s->resources[p] >= r0 || simResearching2(s, i) != k || simMayResearch2(s, p, i, k) != SIM_CANNOT) SP_FAIL("building %d: research %d would not start", i, k);
					while (simResearching2(s, i) >= 0 && n2++ < 10) simStep(s);
					s->quickWork = quick;
					if (s->magic2[p][which] != keep[p][which] + 1 || s->magic2[p][!which] != keep[p][!which] || s->discovered[p] != d0) SP_FAIL("building %d: after research %d the spell levels are %d and %d, discoveries %x (were %x)", i, k, s->magic2[p][0], s->magic2[p][1], (unsigned)s->discovered[p], (unsigned)d0);
					s->magic2[p][which] = keep[p][which];
					done = 1; cnt[SIM_SPELLS2 + 1] += 100;
				}
			}
			s->resources[p] = res[p]; s->influence[p] = inf[p];
		}
	}
	for (who = 0; who < s->nUnit && bx < 0; who++) {         /* a free 4 x 4 block of open land near one of player 1's beings */
		const Unit *u = SU(who); int r, x, y;
		if (u->owner != 1 || u->state != UNIT_ALIVE || s->stats[u->type].cls != 1 || u->type < 12 || !s->stats[u->type].speed || u->in[2]) continue;
		if (s->stats[u->type].burns || (s->stats[u->type].flags & 0x40000) || s->stats[u->type].mana) continue;   /* the friend, the foe and the nobody's are of its type: one every spell takes */
		for (r = 2; r <= 14 && bx < 0; r++)
			for (y = u->sy - r; y <= u->sy + r && bx < 0; y++)
				for (x = u->sx - r; x <= u->sx + r && bx < 0; x++) {
					int ok = x >= 0 && y >= 0 && x + 4 <= w->gw && y + 4 <= w->gh, dx, dy;
					for (dy = 0; ok && dy < 4; dy++) for (dx = 0; ok && dx < 4; dx++) {
						int q = (y + dy) * w->gw + x + dx;
						ok = !w->blocked[q] && !s->occ[q] && !(w->ground[q] & (GROUND_FOREST | GROUND_WATER | GROUND_CRYSTAL | GROUND_MINE));
					}
					if (ok) { bx = x; by = y; }
				}
		if (bx >= 0) break;
	}
	if (bx < 0) return 0;
	type = SU(who)->type;
	for (k = 12; k < 104; k++) {
		const UnitStats *st = &s->stats[k];
		if (st->cls != 1 || !st->hp || st->mana) continue;
		if (mt < 0 && (st->flags & 0x40000)) mt = k;
		if (bt < 0 && st->burns && !(st->flags & 0x40000)) bt = k;
	}
	for (k = 12; k < 104 && xt < 0; k++) if ((s->stats[k].cls == 1 || s->stats[k].cls == 2) && s->stats[k].hp > 5 && (s->stats[k].flags & 0x200000)) xt = k;   /* one the Cerebral Stun passes over */
	for (i = 0; i < n0; i++) { SU(i)->stunUntil = 0xffffffffu; SU(i)->target = 0; SU(i)->targetB = 0; SU(i)->npath = 0; }   /* the map's own stand still */
	F = simAddUnit(s, type, 1, bx, by); E = simAddUnit(s, type, 2, bx + 1, by); W = simAddUnit(s, type, 0, bx + 2, by);
	if (mt >= 0) M = simAddUnit(s, mt, 2, bx + 3, by);
	for (row = 0; row < 4; row++) C[row] = simAddUnit(s, casterType[row], 1, bx + row, by + 1);
	C[4] = simAddUnit(s, casterType[4], 1, bx, by + 2);
	if (bt >= 0) B = simAddUnit(s, bt, 1, bx + 1, by + 2);
	if (xt >= 0) X = simAddUnit(s, xt, 2, bx + 2, by + 2);
	if (by + 4 < w->gh && !(w->ground[(by + 4) * w->gw + bx + 2] & (GROUND_FOREST | GROUND_WATER | GROUND_CRYSTAL | GROUND_MINE)))
		D = simAddUnit(s, type, 2, bx + 2, by + 4);          /* three squares under the Psionic: a square the area list names twice */
	if (F < 0 || E < 0 || W < 0 || C[0] < 0 || C[1] < 0 || C[2] < 0 || C[3] < 0 || C[4] < 0) return 0;
	for (i = n0; i < s->nUnit; i++) { simUnitStance2(s, i, STANCE2_REACTIVE); SU(i)->hp = (uint16_t)s->stats[SU(i)->type].hp; }
#define FULL(c) (SU(c)->mana = (uint8_t)s->stats[SU(c)->type].mana)
#define CALM() do { int q_; for (q_ = n0; q_ < s->nUnit; q_++) { SU(q_)->target = 0; SU(q_)->targetB = 0; SU(q_)->npath = 0; SU(q_)->stunUntil = 0; SU(q_)->fx2 &= (uint16_t)~FX2_STUN; if (SU(q_)->state == UNIT_ALIVE) SU(q_)->hp = (uint16_t)s->stats[SU(q_)->type].hp; } } while (0)
	/* lists by level, mana by the second */
	for (row = 0; row < 5; row++) {
		int base = simSpellLevel2(s, SU(C[row])), exp = 0;
		for (l = 0; l < base; l++) exp += s->spellN2[row][l];
		if (s->stats[casterType[row]].side5 != row || base < 1 || simSpells2(s, SU(C[row]), list) != exp) SP_FAIL("a new type %d: kind %d, level %d, %d spells (wanted kind %d, %d spells)", casterType[row], s->stats[casterType[row]].side5, base, simSpells2(s, SU(C[row]), list), row, exp);
		{                                                   /* extended training raises it only under the player's spell level and the table's top */
			int which = row == 0 || row == 3, g0, g1, top = s->skillMax[row][7];
			s->magic2[1][which] = 1; g0 = simExtendGains2(s, SU(C[row]));
			s->magic2[1][which] = 6; g1 = simExtendGains2(s, SU(C[row]));
			if (g1 != g0 + (base < top) || (base >= 1 && g0 != simExtendGains2(s, SU(C[row])) - (base < top))) SP_FAIL("kind %d caster at level %d: an extended training raises %d skills at spell level 1 and %d at 6 (top %d)", row, base, g0, g1, top);
			s->magic2[1][which] = 6; SU(C[row])->magic = (uint8_t)(top - base);
			if (simSpellLevel2(s, SU(C[row])) != top || simExtendGains2(s, SU(C[row])) != g0) SP_FAIL("kind %d caster at the top for its kind (%d) still gains from training", row, top);
			SU(C[row])->magic = 6;
			if (simExtendGains2(s, SU(C[row])) != g0) SP_FAIL("kind %d caster at its top still gains from training", row);
			s->magic2[1][which] = 1;
		}
		if (simSpellLevel2(s, SU(C[row])) != 6 || simSpells2(s, SU(C[row]), list) != want[row]) SP_FAIL("kind %d caster at level 6 lists %d spells", row, simSpells2(s, SU(C[row]), list));
		SU(C[row])->mana = 0;
		for (k = 0; k < want[row]; k++) {
			int r = simMayCast2(s, C[row], list[k]), exp2 = !(SPELL2_DONE >> list[k] & 1) ? SIM_SPELL_NOT : list[k] == SPELL2_ENCHANT ? SIM_CANNOT : SIM_NEED_MANA;
			if (r != exp2) SP_FAIL("kind %d caster without mana: spell %d answers %d, wanted %d", row, list[k], r, exp2);
		}
	}
	{
		int t0;
		spSteps(s, 1); t0 = SU(C[0])->mana; spSteps(s, 3 * SIM_HZ);
		if (SU(C[0])->mana != t0 + 3) SP_FAIL("mana after three seconds: %d, was %d", SU(C[0])->mana, t0);
		SU(C[0])->mana = (uint8_t)s->stats[casterType[0]].mana; spSteps(s, SIM_HZ + 1);
		if (SU(C[0])->mana != s->stats[casterType[0]].mana) SP_FAIL("mana went over the type's");
	}
	/* brews and inventions */
	for (k = 0; k < (int)(sizeof makes / sizeof makes[0]); k++) {
		int c = C[makes[k][0] < SPELL2_RATIONS ? 3 : 4], cost = s->spell2[makes[k][0]].mana, m0, got = 0;
		while (SU(c)->item[0] || SU(c)->item[1] || SU(c)->item[2] || SU(c)->item[3]) if (simOrderDrop(s, 1, c)) break;
		FULL(c); m0 = SU(c)->mana;
		if (simSpellCost2(s, SU(c), makes[k][0]) != cost || simOrderCast2(s, 1, c, makes[k][0], -1, -1)) SP_FAIL("spell %d: could not be cast (cost %d)", makes[k][0], cost);
		for (j = 0; j < SIM_SLOTS; j++) got += SU(c)->item[j] && simItemKind2(s, SU(c)->item[j] - 1) == makes[k][1];
		if (got != 1 || SU(c)->mana != m0 - cost) SP_FAIL("spell %d: %d things of kind %d in hand, mana %d (was %d, cost %d)", makes[k][0], got, makes[k][1], SU(c)->mana, m0, cost);
		while (simFreeSlots(s, SU(c)) > 0) if (simGiveItem2(s, c, ITEM2_CANISTER, 0) < 0) break;
		FULL(c);
		if (simMayCast2(s, c, makes[k][0]) != SIM_CANNOT || simOrderCast2(s, 1, c, makes[k][0], -1, -1) != SIM_CANNOT || SU(c)->mana != m0) SP_FAIL("spell %d was cast with full hands", makes[k][0]);
		cnt[makes[k][0]]++;
	}
	{                                                     /* Enchant */
		static const int in[3] = { ITEM2_SUPPLIES, ITEM2_RESOURCES, ITEM2_TANK }, out[3] = { ITEM2_RATIONS, ITEM2_TANK, ITEM2_DEFOLIATE };
		int c = C[3], held = 0, m0, slot[3];
		while (SU(c)->item[0] || SU(c)->item[1] || SU(c)->item[2] || SU(c)->item[3]) if (simOrderDrop(s, 1, c)) break;
		FULL(c); m0 = SU(c)->mana;
		if (simMayCast2(s, c, SPELL2_ENCHANT) != SIM_CANNOT) SP_FAIL("Enchant with empty hands");
		for (k = 0; k < 3 && simFreeSlots(s, SU(c)) > 0; k++) if ((slot[k] = simGiveItem2(s, c, in[k], 0)) >= 0) held++;
		if (!held || simSpellCost2(s, SU(c), SPELL2_ENCHANT) != 30 * held || simOrderCast2(s, 1, c, SPELL2_ENCHANT, -1, -1) || SU(c)->mana != m0 - 30 * held) SP_FAIL("Enchant with %d things: mana %d, was %d", held, SU(c)->mana, m0);
		for (k = 0; k < held; k++) if (simItemKind2(s, SU(c)->item[slot[k]] - 1) != out[k]) SP_FAIL("Enchant: kind %d became %d, wanted %d", in[k], simItemKind2(s, SU(c)->item[slot[k]] - 1), out[k]);
		while (SU(c)->item[0] || SU(c)->item[1] || SU(c)->item[2] || SU(c)->item[3]) if (simOrderDrop(s, 1, c)) break;
		cnt[SPELL2_ENCHANT]++;
	}
	if (!itemsWhole(s, map)) return -1;
	{                                                     /* Regrowth */
		int c = C[0], max = s->stats[type].hp, m0;
		FULL(c); m0 = SU(c)->mana; SU(F)->hp = 1;
		if (spCast(s, c, SPELL2_REGROWTH, bx, by) || SU(F)->hp != max || SU(c)->mana != m0 - 100) SP_FAIL("Regrowth on a unit: life %d of %d, mana %d (was %d)", SU(F)->hp, max, SU(c)->mana, m0);
		FULL(c); m0 = SU(c)->mana;
		if (spCast(s, c, SPELL2_REGROWTH, bx + 3, by + 3) || SU(c)->mana != m0) SP_FAIL("Regrowth on open ground took mana (%d, was %d)", SU(c)->mana, m0);
		for (i = 0; i < w->nThing; i++) {
			const Thing *t = &w->thing[i];
			if (t->kind != THING_BUILDING || t->type >= SIM_BUILDING_TYPES || s->bhp[i] != s->bstats[t->type].hp || s->bhp[i] < 2 || abs(t->x / WORLD_SQ - SU(c)->sx) > 8 || abs(t->y / WORLD_SQ - SU(c)->sy) > 8) continue;   /* one that is up (a rising one has less than its life) */
			FULL(c); s->bhp[i] = 1;
			if (spCast(s, c, SPELL2_REGROWTH, t->x / WORLD_SQ, t->y / WORLD_SQ) || s->bhp[i] != s->bstats[t->type].hp) SP_FAIL("Regrowth on building %d: life %d of %d", i, (int)s->bhp[i], s->bstats[t->type].hp);
			cnt[SIM_SPELLS2 + 1]++;
			break;
		}
		cnt[SPELL2_REGROWTH]++;
	}
	{                                                     /* Great Earth Spirit, Naga Rom's Touch, and no third spell */
		int c = C[1], max = s->stats[type].hp, m0, sp0, hp0;
		FULL(c); m0 = SU(c)->mana; sp0 = simSpeedPerTick(s, SU(F)); SU(F)->hp = (uint16_t)(max > 30 ? max - 30 : 1); hp0 = SU(F)->hp;
		if (spCast(s, c, SPELL2_SPIRIT, bx, by) || !(SU(F)->fx2 & FX2_SPIRIT) || SU(F)->hp != (hp0 + 20 < max ? hp0 + 20 : max) || SU(c)->mana != m0 - 15 || simSpeedPerTick(s, SU(F)) != (sp0 < 630 ? sp0 + 105 : sp0))   /* one level faster, up to the top (the game's 7) */
			SP_FAIL("Great Earth Spirit: bits %x, life %d (was %d of %d), mana %d (was %d), speed %d (was %d)", SU(F)->fx2, SU(F)->hp, hp0, max, SU(c)->mana, m0, simSpeedPerTick(s, SU(F)), sp0);
		if (SU(F)->fx2Until[FX2T_SPIRIT] != s->tick + 120u * SIM_HZ && SU(F)->fx2Until[FX2T_SPIRIT] + 1 != s->tick + 120u * SIM_HZ) SP_FAIL("Great Earth Spirit lasts %u steps", (unsigned)(SU(F)->fx2Until[FX2T_SPIRIT] - s->tick));
		if (B >= 0) { FULL(c); m0 = SU(c)->mana; if (spCast(s, c, SPELL2_SPIRIT, SU(B)->sx, SU(B)->sy) || SU(B)->fx2 || SU(c)->mana != m0) SP_FAIL("Great Earth Spirit on a butanium burner (type %d)", bt); cnt[SIM_SPELLS2 + 2]++; }
		FULL(c); m0 = SU(c)->mana; SU(F)->hp = 1;
		if (spCast(s, c, SPELL2_TOUCH, bx, by) || !(SU(F)->fx2 & FX2_TOUCH) || SU(c)->mana != m0 - 40) SP_FAIL("Naga Rom's Touch: bits %x, mana %d (was %d)", SU(F)->fx2, SU(c)->mana, m0);
		hp0 = SU(F)->hp; spSteps(s, 3 * SIM_HZ);
		if (SU(F)->hp != hp0 + 3 && max > 4) SP_FAIL("Naga Rom's Touch: life %d after three seconds, was %d", SU(F)->hp, hp0);
		FULL(C[2]); m0 = SU(C[2])->mana;
		if (spCast(s, C[2], SPELL2_DARK, bx, by) || (SU(F)->fx2 & FX2_DARK) || SU(C[2])->mana != m0) SP_FAIL("a third spell went onto a unit (bits %x)", SU(F)->fx2);
		if (M >= 0) {
			FULL(c); m0 = SU(c)->mana;
			if (spCast(s, c, SPELL2_TOUCH, SU(M)->sx, SU(M)->sy) || spCast(s, c, SPELL2_SOOTHE, SU(M)->sx, SU(M)->sy) || SU(M)->fx2 || SU(c)->mana != m0) SP_FAIL("a machine (type %d) took a spell: bits %x", mt, SU(M)->fx2);
			cnt[SIM_SPELLS2 + 3]++;
		}
		SU(F)->fx2Until[FX2T_SPIRIT] = SU(F)->fx2Until[FX2T_TOUCH] = s->tick + 1; spSteps(s, 3);
		if (SU(F)->fx2 || simSpeedPerTick(s, SU(F)) != sp0) SP_FAIL("the spells did not wear off (bits %x, speed %d, was %d)", SU(F)->fx2, simSpeedPerTick(s, SU(F)), sp0);
		hp0 = SU(F)->hp; spSteps(s, 2 * SIM_HZ);
		if (SU(F)->hp != hp0) SP_FAIL("life still comes back after Naga Rom's Touch wore off");
		cnt[SPELL2_SPIRIT]++; cnt[SPELL2_TOUCH]++;
	}
	{                                                     /* Soothing Voice */
		int c = C[1], m0, hostile = simHostile(s, SU(E), SU(F));
		CALM();
		if (hostile) { simUnitAttack(s, E, F); if (!SU(E)->target) SP_FAIL("the foe would not take a target before it was soothed"); SU(E)->target = 0; }
		FULL(c); m0 = SU(c)->mana;
		if (spCast(s, c, SPELL2_SOOTHE, bx + 1, by) || !(SU(E)->fx2 & FX2_SOOTHED) || SU(c)->mana != m0 - 25) SP_FAIL("Soothing Voice: bits %x, mana %d (was %d)", SU(E)->fx2, SU(c)->mana, m0);
		simUnitStance2(s, E, STANCE2_AGGRESSIVE); simUnitAttack(s, E, F); spSteps(s, 40);
		if (SU(E)->target || SU(F)->hp != s->stats[type].hp) SP_FAIL("a soothed unit fights (target %d, the friend's life %d)", SU(E)->target, SU(F)->hp);
		spSteps(s, 400);
		if (!(SU(E)->fx2 & FX2_SOOTHED)) SP_FAIL("Soothing Voice wore off");
		simUnitStance2(s, E, STANCE2_REACTIVE);
		cnt[SPELL2_SOOTHE]++;
	}
	{                                                     /* Ground Harvest */
		int c = C[1], m0, x, y, hx = -1, hy = -1; long lim = simButaniumLimit2(s, 1);
		for (y = SU(c)->sy - 8; y <= SU(c)->sy + 8 && hx < 0; y++) for (x = SU(c)->sx - 8; x <= SU(c)->sx + 8 && hx < 0; x++)
			if (x >= 0 && y >= 0 && x < w->gw && y < w->gh && (w->ground[y * w->gw + x] & GROUND_BUTANIUM)) { hx = x; hy = y; }
		FULL(c); m0 = SU(c)->mana; s->butanium[1] = 0;
		if (spCast(s, c, SPELL2_HARVEST, bx + 3, by + 3) || SU(c)->mana != m0 || s->butanium[1]) SP_FAIL("Ground Harvest on plain ground: mana %d (was %d), butanium %ld", SU(c)->mana, m0, s->butanium[1]);
		if (hx >= 0) {
			if (spCast(s, c, SPELL2_HARVEST, hx, hy) || SU(c)->mana != m0 - 70 || s->butanium[1] != (lim >= 5 ? 5 : 0)) SP_FAIL("Ground Harvest at %d,%d: mana %d (was %d), butanium %ld (limit %ld)", hx, hy, SU(c)->mana, m0, s->butanium[1], lim);
			if (lim >= 5) { FULL(c); s->butanium[1] = lim - 4; if (spCast(s, c, SPELL2_HARVEST, hx, hy) || s->butanium[1] != lim - 4) SP_FAIL("Ground Harvest filled the stock over its limit"); }
			cnt[SPELL2_HARVEST]++;
		}
	}
	{                                                     /* Wind Spirit */
		int c = C[1], m0, hp0, x0, y0;
		CALM(); FULL(c); m0 = SU(c)->mana; hp0 = SU(c)->hp; x0 = SU(c)->sx; y0 = SU(c)->sy;
		if (spCast(s, c, SPELL2_WIND, bx, by) || SU(c)->sx != x0 || SU(c)->sy != y0 || SU(c)->mana != m0 || SU(c)->hp != hp0) SP_FAIL("Wind Spirit onto a square somebody holds");
		if (spCast(s, c, SPELL2_WIND, bx + 3, by + 3) || SU(c)->sx != bx + 3 || SU(c)->sy != by + 3 || SU(c)->mana != m0 - 85 || SU(c)->hp != (hp0 / 2 > 0 ? hp0 / 2 : 1) || s->occ[(by + 3) * w->gw + bx + 3] != c + 1 || s->occ[y0 * w->gw + x0] == c + 1)
			SP_FAIL("Wind Spirit: at %d,%d (wanted %d,%d), life %d (was %d), mana %d (was %d)", SU(c)->sx, SU(c)->sy, bx + 3, by + 3, SU(c)->hp, hp0, SU(c)->mana, m0);
		cnt[SPELL2_WIND]++;
	}
	{                                                     /* Darkened Mind, Brain Blast */
		int c = C[2], m0, s0 = simSight(s, SU(E)), max = s->stats[type].hp;
		CALM(); FULL(c); m0 = SU(c)->mana;
		if (spCast(s, c, SPELL2_DARK, bx + 1, by) || !(SU(E)->fx2 & FX2_DARK) || simSight(s, SU(E)) != 1 || SU(c)->mana != m0 - 15) SP_FAIL("Darkened Mind: bits %x, sight %d (was %d), mana %d (was %d)", SU(E)->fx2, simSight(s, SU(E)), s0, SU(c)->mana, m0);
		SU(E)->fx2Until[FX2T_DARK] = s->tick + 1; spSteps(s, 3);
		if ((SU(E)->fx2 & FX2_DARK) || simSight(s, SU(E)) != s0) SP_FAIL("Darkened Mind did not wear off");
		FULL(c); m0 = SU(c)->mana; SU(c)->hp = 10;
		if (spCast(s, c, SPELL2_BLAST, bx + 1, by) || SU(E)->hp != max || SU(c)->mana != m0) SP_FAIL("Brain Blast from a caster with 10 life");
		SU(c)->hp = (uint16_t)s->stats[casterType[2]].hp;
		if (max > 20 && (spCast(s, c, SPELL2_BLAST, bx + 1, by) || SU(E)->hp != max - 20 || SU(c)->mana != m0 - 20 || SU(E)->target)) SP_FAIL("Brain Blast: life %d of %d, mana %d (was %d), the soothed foe's target %d", SU(E)->hp, max, SU(c)->mana, m0, SU(E)->target);
		if (spCast(s, c, SPELL2_BLAST, bx + 3, by + 2) || SU(c)->mana != m0 - (max > 20 ? 20 : 0)) SP_FAIL("Brain Blast at an empty square took mana");
		cnt[SPELL2_DARK]++; cnt[SPELL2_BLAST]++;
	}
	{                                                     /* Will The Weak */
		int c = C[2], m0, tries = 0;
		CALM();
		SU(c)->mana = 19;
		if (simMayCast2(s, c, SPELL2_WILL) != SIM_NEED_MANA) SP_FAIL("Will The Weak with 19 mana");
		SU(c)->mana = 60;
		if (simSpellCost2(s, SU(c), SPELL2_WILL) != 60) SP_FAIL("Will The Weak with 60 mana costs %d", simSpellCost2(s, SU(c), SPELL2_WILL));
		FULL(c); m0 = SU(c)->mana;
		if (spCast(s, c, SPELL2_WILL, SU(C[1])->sx, SU(C[1])->sy) || SU(c)->mana != m0) SP_FAIL("Will The Weak on the caster's own");
		while (SU(W)->owner != 1 && tries++ < 60) {
			FULL(c); m0 = SU(c)->mana;
			if (spCast(s, c, SPELL2_WILL, bx + 2, by) || SU(c)->mana != m0 - 90) SP_FAIL("Will The Weak: mana %d (was %d)", SU(c)->mana, m0);
		}
		if (SU(W)->owner != 1 || !(SU(W)->fx2 & FX2_WILLED) || w->thing[SU(W)->thing].owner != 1 || tries > 5) SP_FAIL("Will The Weak took after %d tries at 90 mana, nine in ten", tries);
		if (SU(W)->fx2Until[FX2T_WILLED] > s->tick + 300u * SIM_HZ / 16 || SU(W)->fx2Until[FX2T_WILLED] + 2 < s->tick + 300u * SIM_HZ / 16) SP_FAIL("Will The Weak lasts %u steps", (unsigned)(SU(W)->fx2Until[FX2T_WILLED] - s->tick));
		SU(W)->fx2Until[FX2T_WILLED] = s->tick + 1; spSteps(s, 3);
		if (SU(W)->owner != 0 || SU(W)->fx2) SP_FAIL("the willed unit is player %d's afterwards (bits %x)", SU(W)->owner, SU(W)->fx2);
		cnt[SPELL2_WILL]++;
	}
	{                                                     /* Anti-Magic Force */
		int c = C[2], m0;
		CALM(); FULL(c); m0 = SU(c)->mana;
		SU(F)->fx2 |= FX2_SPIRIT | FX2_DARK; SU(F)->fx2Until[FX2T_SPIRIT] = SU(F)->fx2Until[FX2T_DARK] = s->tick + 5000; SU(F)->mana = 7;
		SU(W)->rage = 1; SU(W)->diesAt = s->tick + 5000; FULL(C[0]);
		if (spCast(s, c, SPELL2_ANTIMAGIC, bx, by)) SP_FAIL("Anti-Magic Force could not be cast");
		if (SU(F)->fx2 || SU(E)->fx2 || SU(W)->rage || SU(W)->diesAt || SU(F)->mana != (type < 49 ? 0 : 7) || SU(C[0])->mana || SU(c)->mana) SP_FAIL("Anti-Magic Force: the friend's bits %x, the foe's %x, rage %d, mana %d, %d and %d", SU(F)->fx2, SU(E)->fx2, SU(W)->rage, SU(F)->mana, SU(C[0])->mana, SU(c)->mana);
		(void)m0;
		cnt[SPELL2_ANTIMAGIC]++;
	}
	{                                                     /* Cerebral Stun */
		int c = C[2], m0, q = 0, far = 0; uint32_t t0;
		CALM(); FULL(c); m0 = SU(c)->mana;
		if (s->nUnit > 4096) return 0;
		for (i = 0; i < s->nUnit; i++) hpAll[i] = SU(i)->hp;
		t0 = s->tick;
		if (simOrderCast2(s, 1, c, SPELL2_STUN, -1, -1) || SU(c)->mana != m0 - 60) SP_FAIL("Cerebral Stun: mana %d (was %d)", SU(c)->mana, m0);
		for (i = 0; i < s->nUnit; i++) {                     /* everybody on the map: 5 life from those in the area and from nobody else */
			const Unit *u = SU(i);
			int near = 0, hit;
			for (k = 0; k < SIM_AREA2; k++) if (SU(c)->sx + s->area2[k][0] == u->sx && SU(c)->sy + s->area2[k][1] == u->sy) near = 1;
			hit = i != c && near && !(s->stats[u->type].flags & 0x200000);
			if (u->state != UNIT_ALIVE) { if (!hit && hpAll[i] && u->state == UNIT_DYING) SP_FAIL("Cerebral Stun killed unit %d, which is not in its reach", i); continue; }
			if (u->hp != hpAll[i] - (hit ? 5 : 0)) SP_FAIL("Cerebral Stun: unit %d (type %d, %s): life %d (was %d)", i, u->type, hit ? "in reach" : "not in reach", u->hp, hpAll[i]);
			if (i >= n0 && ((u->stunUntil == t0 + 6u * SIM_HZ) != hit || !(u->fx2 & FX2_STUN) != !hit)) SP_FAIL("Cerebral Stun: unit %d (type %d, %s): held %d", i, u->type, hit ? "in reach" : "not in reach", u->stunUntil > t0);
			q += hit; far += hit && (abs(u->sx - SU(c)->sx) > 2 || abs(u->sy - SU(c)->sy) > 2);
		}
		if (!q || simMayCast2(s, C[0], SPELL2_REGROWTH) != SIM_CANNOT) SP_FAIL("Cerebral Stun stunned %d; a stunned caster may cast", q);
		spSteps(s, 6 * SIM_HZ + 2);
		for (i = n0; i < s->nUnit; i++) if (SU(i)->state == UNIT_ALIVE && (SU(i)->fx2 & FX2_STUN)) SP_FAIL("Cerebral Stun did not wear off unit %d", i);
		for (i = 0; i < n0; i++) { SU(i)->stunUntil = 0xffffffffu; SU(i)->fx2 &= (uint16_t)~FX2_STUN; }
		cnt[SIM_SPELLS2 + 3] += 100 * (X >= 0) + 10000 * (D >= 0) + 1000000 * (far > 0);
		cnt[SPELL2_STUN]++;
	}
	{                                                     /* a soothed caster casts nothing */
		CALM(); FULL(C[1]); FULL(C[3]);
		if (spCast(s, C[1], SPELL2_SOOTHE, SU(C[3])->sx, SU(C[3])->sy) || !(SU(C[3])->fx2 & FX2_SOOTHED) || simMayCast2(s, C[3], SPELL2_POISON) != SIM_CANNOT) SP_FAIL("a soothed caster may cast");
	}
	{                                                     /* the range: cast at one of the map's own some way off, the caster walks until it is within the spell's */
		int c = C[1], m0, d0, d1, r;
		CALM(); FULL(c); m0 = SU(c)->mana; d0 = abs(SU(c)->sx - SU(who)->sx) > abs(SU(c)->sy - SU(who)->sy) ? abs(SU(c)->sx - SU(who)->sx) : abs(SU(c)->sy - SU(who)->sy);
		if (d0 > s->spell2[SPELL2_SPIRIT].range && SU(who)->state == UNIT_ALIVE && !SU(who)->fx2 && !SU(who)->rage) {
			r = spCast(s, c, SPELL2_SPIRIT, SU(who)->sx, SU(who)->sy);
			d1 = abs(SU(c)->sx - SU(who)->sx) > abs(SU(c)->sy - SU(who)->sy) ? abs(SU(c)->sx - SU(who)->sx) : abs(SU(c)->sy - SU(who)->sy);
			if (r == 0 && (SU(who)->fx2 & FX2_SPIRIT)) {
				if (d1 > s->spell2[SPELL2_SPIRIT].range || SU(c)->mana > m0 - 15 + 14) SP_FAIL("Great Earth Spirit from %d squares off was cast from %d (its range %d), mana %d (was %d)", d0, d1, s->spell2[SPELL2_SPIRIT].range, SU(c)->mana, m0);
				cnt[SIM_SPELLS2 + 2] += 100;
			} else if (SU(c)->mana < m0) SP_FAIL("Great Earth Spirit from %d squares off: not cast, and mana %d (was %d)", d0, SU(c)->mana, m0);
		}
	}
	if (!itemsWhole(s, map)) return -1;
	return 1;
}

/* SWEEP_ORDERS: what single maps tell units to do, and the trader (sim.c, "what single maps tell
 * a player's units to do" and "the trader"). On every map: who has a route after the map's
 * set-up (player 2's units and vehicles on maps 24 and 28, nobody else anywhere) and that nobody
 * wanders; every trader's list for the map, a purchase without the means, each purchase with
 * them (the price, the thing lying by the trader, its hands empty), map 10's other way on, map
 * 19's object for nothing and the end of its trading, map 26's keys (the vehicle emptied and
 * nobody's, shut to a unit without the keys, open to one with them); a vehicle that is nobody's
 * elsewhere takes anybody. Maps 24 and 28: a unit on a route gives it up with one of the
 * person's beside it, one without an attack does not; then with nobody in the way they walk
 * the route square by square, leave at its end, and the mission is lost with the first to
 * leave (24) or with the goal's vehicle (28; nothing sets out before 3000 of the game's steps;
 * on map 24 they set out at once). On map 28 the first on foot to be given the route's last
 * square is handed a quest object: when it leaves, that is the event that loses a mission,
 * too (the test then takes the event back and goes on to the vehicle).
 * SWEEP_ORDERS=2 instead has them all killed (24) or the vehicle destroyed (28): won. Last,
 * player 2's leader is killed: on map 18 all its other units wander, elsewhere nobody does. */
#define TICKS2(n) ((n) * SIM_HZ / 16)   /* the game's own steps (sim.c) */
#define OR_FAIL(...) do { printf("%-34s ", map); printf(__VA_ARGS__); printf("\n"); return -1; } while (0)
static void orGone(Sim *s, int i)                         /* the test's own hand: off the map */
{
	Unit *u = SU(i); World *w = s->world; int j;
	if (u->state == UNIT_DEAD) return;
	if (s->occ[u->sy * w->gw + u->sx] == i + 1) s->occ[u->sy * w->gw + u->sx] = 0;
	if (u->nx >= 0 && s->occ[u->ny * w->gw + u->nx] == i + 1) s->occ[u->ny * w->gw + u->nx] = 0;
	for (j = 0; j < SIM_CARGO; j++) u->cargo[j] = 0;
	u->state = UNIT_DEAD; u->hp = 0; u->aboard = 0; u->selected = 0; u->npath = 0; u->nx = u->ny = -1; w->thing[u->thing].hidden = 1;
}
static int orBeside(Sim *s, int type, int owner, int x, int y)   /* a new unit on a free square next to x, y; -1 none */
{
	const World *w = s->world; int dx, dy, i;
	for (dy = -1; dy <= 1; dy++) for (dx = -1; dx <= 1; dx++) {
		int q;
		if ((!dx && !dy) || x + dx < 0 || y + dy < 0 || x + dx >= w->gw || y + dy >= w->gh) continue;
		q = (y + dy) * w->gw + x + dx;
		if (w->blocked[q] || s->occ[q] || (w->ground[q] & (GROUND_WATER | GROUND_FOREST))) continue;
		if ((i = simAddUnit(s, type, owner, x + dx, y + dy)) >= 0) return i;
	}
	return -1;
}
static int orLying(const Sim *s, int kind, int x, int y, int r)   /* things of a kind lying within r squares */
{
	const World *w = s->world; int cx, cy, n = 0, t;
	for (cy = y - r; cy <= y + r; cy++) for (cx = x - r; cx <= x + r; cx++)
		if (cx >= 0 && cy >= 0 && cx < w->gw && cy < w->gh && (t = simItemAt(s, cx, cy)) >= 0 && simItemKind2(s, t) == kind) n++;
	return n;
}
static int orHeld(const Sim *s, const Unit *u, int kind)   /* kind < 0: anything */
{
	int j, n = 0;
	for (j = 0; j < SIM_SLOTS; j++) if (u->item[j] && (kind < 0 || simItemKind2(s, u->item[j] - 1) == kind)) n++;
	return n;
}

static int ordersCheck(Sim *s, Victory *v, const char *map, int level, int mode, int cnt[12])
{
	World *w = s->world;
	uint8_t kd[SIM_SHOP2], k2[SIM_SHOP2]; uint16_t pr[SIM_SHOP2], p2[SIM_SHOP2];
	int i, j, k, n, own = -1, n0 = s->nUnit;
	for (k = 0; k < 2; k++) {                                /* the two routes */
		for (n = 0; n < WW2_ROUTE && s->route2[k][n][0] >= 0; n++) if (s->route2[k][n][0] >= 128 || s->route2[k][n][1] < 0 || s->route2[k][n][1] >= 128) OR_FAIL("route %d has square %d,%d", k, s->route2[k][n][0], s->route2[k][n][1]);
		if (n < 2 || n >= WW2_ROUTE) OR_FAIL("route %d has %d squares", k, n);
	}
	for (i = 0; i < s->nUnit; i++) {                         /* who is on a route */
		const Unit *u = SU(i);
		int want = (level == 24 || level == 28) && u->owner == 2 && u->state == UNIT_ALIVE && u->type >= 12 && (s->stats[u->type].cls == 1 || s->stats[u->type].cls == 2) ? (level == 24 ? 2 : 1) : 0;
		if (u->route != want || u->routeAt || u->roam) OR_FAIL("unit %d (type %d, player %d, state %d): route %d (wanted %d), at %d, wanders %d", i, u->type, u->owner, u->state, u->route, want, u->routeAt, u->roam);
		if (want && u->stance != STANCE2_AGGRESSIVE) OR_FAIL("unit %d on a route has stance %d", i, u->stance);
		cnt[0] += want != 0;
		if (own < 0 && u->owner == 1 && u->state == UNIT_ALIVE && s->stats[u->type].cls == 1 && u->type >= 12 && s->stats[u->type].speed && s->stats[u->type].carry > 0 && !u->sells) own = u->type;
	}
	for (i = 0; i < n0; i++) {                               /* the traders */
		Unit *t = SU(i); long res = s->resources[1]; int want = 0, x[SIM_SHOP2], held, V = -1, A = -1;
		n = simShop2(s, i, kd, pr);
		if (!t->sells || t->state != UNIT_ALIVE) {
			if (n || simOrderBuy2(s, 1, i, ITEM2_RATIONS) != -1) OR_FAIL("unit %d (type %d) is no trader and sells %d things", i, t->type, n);
			continue;
		}
		cnt[1]++;
		if (level != 19) { x[want++] = ITEM2_RATIONS; x[want++] = ITEM2_TOOLS; x[want++] = ITEM2_MEDKIT; x[want++] = ITEM2_ARMOUR; }
		if (level == 10) x[want++] = 21;
		if (level == 26 && t->must) x[want++] = 22;
		if (level == 19) x[want++] = 19;
		if (n != want) OR_FAIL("trader %d sells %d things, wanted %d", i, n, want);
		for (k = 0; k < n; k++) {
			int price = kd[k] == ITEM2_RATIONS ? 500 : kd[k] == ITEM2_TOOLS ? 1500 : kd[k] == ITEM2_MEDKIT ? 2000 : kd[k] == ITEM2_ARMOUR ? 2500 : kd[k] == 19 ? 0 : 3000;
			if (kd[k] != x[k] || pr[k] != price) OR_FAIL("trader %d: thing %d is kind %d for %d, wanted kind %d for %d", i, k, kd[k], pr[k], x[k], price);
		}
		if (level == 26) {                                   /* its vehicle, and one of player 1's beside that */
			for (j = 0; j < s->nUnit && V < 0; j++) if (SU(j)->owner == t->owner && SU(j)->state == UNIT_ALIVE && simIsVehicle(SU(j)->type)) V = j;
			if (V < 0 || !simPassengers(SU(V)) || !t->must || own < 0) OR_FAIL("map 26: trader %d (has to live %d), vehicle %d, a type of player 1's %d", i, t->must, V, own);
			if ((A = orBeside(s, own, 1, SU(V)->sx, SU(V)->sy)) < 0) OR_FAIL("map 26: no room beside the vehicle");
			if (simOrderBoard(s, 1, A, V) != -1) OR_FAIL("map 26: a unit of player 1's may get into player %d's vehicle", SU(V)->owner);
		}
		held = orHeld(s, t, -1);
		if (level == 19 && orHeld(s, t, 19) != 1) OR_FAIL("map 19: the trader holds %d of object 19", orHeld(s, t, 19));
		if (simOrderBuy2(s, 1, i, ITEM2_FOG) != -1 || simOrderBuy2(s, 0, i, kd[0]) != -1 || simOrderBuy2(s, 9, i, kd[0]) != -1) OR_FAIL("trader %d sells what it does not list, or to nobody", i);
		s->resources[1] = 0;
		for (k = 0; k < n; k++)                              /* without the means */
			if (pr[k] && (simOrderBuy2(s, 1, i, kd[k]) != SIM_NEED_RESOURCES || s->resources[1] || orHeld(s, t, -1) != held || !t->sells || s->ev2)) OR_FAIL("trader %d: thing %d bought with nothing", i, kd[k]);
		for (k = 0; k < n; k++) {                            /* each thing */
			int lay, ev = s->ev2, must = t->must, r, extra = 0;
			if (simFreeSlots(s, t) >= 2 && kd[k] != ITEM2_TANK && simGiveItem2(s, i, ITEM2_TANK, 1) >= 0) extra = 1;   /* something else in its hands: put down as well */
			lay = orLying(s, kd[k], t->sx, t->sy, 3) + orLying(s, ITEM2_TANK, t->sx, t->sy, 3);
			s->resources[1] = pr[k] + 7;
			if (level == 10 && victoryNext2(v, s, 0, NULL) != (kd[k] == 21 || !(s->ev2 & EV2_PHOTO) ? 11 : 12)) OR_FAIL("map 10 goes on to %d before object 21 is sold", victoryNext2(v, s, 0, NULL));
			r = simOrderBuy2(s, 1, i, kd[k]);
			if (r || s->resources[1] != 7) OR_FAIL("trader %d: buying thing %d answers %d and leaves %ld of %d", i, kd[k], r, s->resources[1], pr[k] + 7);
			if (orHeld(s, t, -1) || orLying(s, kd[k], t->sx, t->sy, 3) + orLying(s, ITEM2_TANK, t->sx, t->sy, 3) != lay + 1 + extra) OR_FAIL("trader %d: after thing %d it holds %d, and %d of the kind and of what else it held lie by it (were %d, and %d more held)", i, kd[k], orHeld(s, t, -1), orLying(s, kd[k], t->sx, t->sy, 3) + orLying(s, ITEM2_TANK, t->sx, t->sy, 3), lay, extra);
			cnt[2] += 100 * extra;
			if (s->ev2 != (ev | (level == 10 && kd[k] == 21 ? EV2_PHOTO : 0))) OR_FAIL("trader %d: thing %d makes the events %d (were %d)", i, kd[k], s->ev2, ev);
			if (t->must != (kd[k] > 18 ? 0 : must) || t->sells != (kd[k] != 19)) OR_FAIL("trader %d: after thing %d it has to live %d and sells %d", i, kd[k], t->must, t->sells);
			cnt[2]++;
		}
		if (cnt[2] < 100 && s->stats[t->type].carry > 2) OR_FAIL("trader %d never had a second thing in its hands", i);   /* map 26's has three hands, the others one, or two with one full */
		if (level == 10 && victoryNext2(v, s, 0, NULL) != 12) OR_FAIL("map 10 goes on to %d with object 21 sold", victoryNext2(v, s, 0, NULL));
		if (level == 19 && simShop2(s, i, k2, p2)) OR_FAIL("map 19: the trader still sells");
		if (level == 26) {                                   /* the keys are sold */
			const Unit *vv = SU(V); int riders = 0, m = 0;
			for (k = simShop2(s, i, k2, p2), j = 0; j < k; j++) if (k2[j] == 22) OR_FAIL("map 26: the keys are sold twice");
			for (j = 0; j < n0; j++) if (j != V && j != i && SU(j)->owner == t->owner && SU(j)->state == UNIT_ALIVE && abs(SU(j)->sx - vv->sx) <= 2 && abs(SU(j)->sy - vv->sy) <= 2) riders++;
			if (vv->owner || simPassengers(vv) || !riders || vv->state != UNIT_ALIVE) OR_FAIL("map 26: with the keys sold the vehicle is player %d's with %d aboard, %d of its player's beside it", vv->owner, simPassengers(vv), riders);
			if (simOrderBoard(s, 1, A, V) != -1) OR_FAIL("map 26: a unit without the keys gets into the vehicle");
			if (simGiveItem2(s, A, 22, 0) < 0 || simOrderBoard(s, 1, A, V)) OR_FAIL("map 26: a unit with the keys may not get in");
			while (SU(A)->state == UNIT_ALIVE && m++ < 60) simStep(s);
			if (SU(A)->state != UNIT_ABOARD || vv->owner != 1) OR_FAIL("map 26: the unit with the keys is in state %d and the vehicle player %d's", SU(A)->state, vv->owner);
			cnt[3]++;
		}
		if (t->sells) {                                      /* no hand free: nothing happens */
			while (simGiveItem2(s, i, ITEM2_SUPPLIES, 1) >= 0) ;
			s->resources[1] = 9000;
			if (!orHeld(s, t, -1) || simOrderBuy2(s, 1, i, kd[0]) != -1 || s->resources[1] != 9000) OR_FAIL("trader %d sells with its hands full", i);
		}
		s->resources[1] = res;
	}
	if ((level >= 1 && level <= 48) && cnt[1] != (level == 10 || level == 14 || level == 19 || level == 26)) OR_FAIL("level %d has %d traders", level, cnt[1]);
	if (level != 26 && own >= 0)                              /* a vehicle that is nobody's takes anybody */
		for (i = 0; i < n0; i++) {
			const Unit *vv = SU(i); int A;
			if (vv->owner || vv->state != UNIT_ALIVE || vv->hp <= 0 || !simIsVehicle(vv->type) || simPassengers(vv) || (A = orBeside(s, own, 1, vv->sx, vv->sy)) < 0) continue;
			if (simOrderBoard(s, 1, A, i)) OR_FAIL("nobody's vehicle %d (type %d) takes no unit of type %d", i, vv->type, own);
			orGone(s, A); cnt[4]++;
		}
	if (level == 24 || level == 28) {
		int n1 = level == 24 ? 1 : 0, last, lead = simLeader2(s, 1), truck = -1, gone = 0, steps = 0, far = 0, lost = 0, first = -1, carrier = -1, carried = 0;
		static uint8_t at0[4096];
		if (s->nUnit > 4000 || lead < 0) OR_FAIL("map %d: %d units, leader %d", level, s->nUnit, lead);
		for (last = 0; s->route2[n1][last + 1][0] >= 0; last++) ;
		if (mode != 2 && own >= 0) {                         /* one of the person's in sight ends a route; not for one without an attack */
			int R = -1, A, U = -1, ut = -1;
			for (k = 12; k < 104 && ut < 0; k++) if (s->stats[k].cls == 1 && s->stats[k].kind == 13 && s->stats[k].speed) ut = k;
			for (i = 0; i < n0 && R < 0; i++) {
				const Unit *u = SU(i); int seen = 0;
				if (!u->route || s->stats[u->type].cls != 1 || s->stats[u->type].kind == 13 || !(s->stats[u->type].melee || s->stats[u->type].ranged)) continue;
				for (j = 0; j < n0; j++) if (SU(j)->owner == 1 && simAlive(SU(j)) && abs(SU(j)->sx - u->sx) <= 12 && abs(SU(j)->sy - u->sy) <= 12) seen = 1;
				if (!seen) R = i;
			}
			if (R < 0 || (A = orBeside(s, own, 1, SU(R)->sx, SU(R)->sy)) < 0) OR_FAIL("map %d: no unit on a route to stand one of player 1's by", level);
			orGone(s, A);
			for (k = 3; k <= 8 && cnt[5] < 100; k++) {             /* first somebody else's it would take on: the route stays */
				int X = orBeside(s, own, k, SU(R)->sx, SU(R)->sy), m;
				if (X < 0) continue;
				if (simHostile(s, SU(R), SU(X))) {
					for (m = 0; m < 17; m++) simStep(s);
					if (!SU(R)->route || SU(R)->state != UNIT_ALIVE) OR_FAIL("map %d: unit %d gives its route up for player %d's unit beside it (state %d)", level, R, k, SU(R)->state);
					cnt[5] = 100;
				}
				orGone(s, X);
			}
			if (cnt[5] < 100) OR_FAIL("map %d: no other player's unit that unit %d would take on", level, R);
			if ((A = orBeside(s, own, 1, SU(R)->sx, SU(R)->sy)) < 0) OR_FAIL("map %d: no room beside unit %d", level, R);
			if (ut >= 0 && (U = orBeside(s, ut, 2, SU(A)->sx, SU(A)->sy)) >= 0) { SU(U)->route = (uint8_t)(n1 + 1); SU(U)->stance = STANCE2_AGGRESSIVE; }
			for (k = 0; k < 17; k++) simStep(s);
			if (SU(R)->route) OR_FAIL("map %d: unit %d keeps its route with one of the person's beside it", level, R);
			if (U >= 0 && SU(U)->state == UNIT_ALIVE && SU(U)->route != n1 + 1) OR_FAIL("map %d: a unit without an attack (type %d) gives its route up", level, ut);
			orGone(s, A); if (U >= 0) orGone(s, U);
			cnt[5] = 1 + (U >= 0);                               /* (a route given up needs the person's unit: the other player's did not do it) */
		}
		for (i = 0; i < s->nUnit; i++) {                     /* nobody in the way: only player 2's and the person's leader, hidden away as a recruit is */
			Unit *u = SU(i);
			if (u->owner != 2 && i != lead && u->state != UNIT_ABOARD) orGone(s, i);
			if (u->owner == 2 && simIsVehicle(u->type) && u->type == v->goal2[161] && truck < 0) truck = i;
			at0[i] = 0;
		}
		SU(lead)->recruit = 1;
		if (level == 28 && truck < 0) OR_FAIL("map 28 has no vehicle of the goal's type %d", v->goal2[161]);
		if (victoryStep(v, s, 1) != GAME_ON) OR_FAIL("map %d is over before anybody has moved", level);
		if (mode == 2) {                                     /* the other end: they are destroyed */
			for (k = 0; k < 4; k++)
				for (i = 0; i < s->nUnit; i++) if (SU(i)->owner == 2 && SU(i)->state == UNIT_ALIVE && (level == 24 || i == truck)) simHurtUnit(s, i, SU(i)->hp + 1);
			for (k = 0; k < (level == 28 ? TICKS2(3000) + 40 * SIM_HZ : 5 * SIM_HZ); k++) simStep(s);
			if (victoryStep(v, s, 1) != GAME_WON || (s->ev2 & EV2_LEFT)) OR_FAIL("map %d with %s destroyed: state %d, events %d", level, level == 24 ? "player 2's units" : "the vehicle", victoryStep(v, s, 1), s->ev2);
			for (i = 0; i < s->nUnit; i++) gone += SU(i)->route == ROUTE2_LEFT;
			cnt[6] = gone; cnt[8] = 2;
			return 0;
		}
		while (!lost && steps++ < 40 * 60 * SIM_HZ) {
			simStep(s);
			if (level == 28 && s->tick < (uint32_t)TICKS2(3000)) { for (i = 0; i < s->nUnit; i++) if (SU(i)->routeAt || SU(i)->route == ROUTE2_LEFT) OR_FAIL("map 28: unit %d has set out at step %u", i, (unsigned)s->tick); continue; }
			for (i = 0; i < s->nUnit; i++) {
				Unit *u = SU(i); int d;
				if (u->route == ROUTE2_LEFT && at0[i] != 255) {  /* it has left */
					if (u->state != UNIT_DEAD || !w->thing[u->thing].hidden || s->occ[u->sy * w->gw + u->sx] == i + 1) OR_FAIL("map %d: unit %d has left in state %d", level, i, u->state);
					if (!u->aboard && at0[i] != last + 1 && SU(i)->routeAt != 0) OR_FAIL("map %d: unit %d left after %d of the route's %d squares", level, i, at0[i], last + 1);
					at0[i] = 255; gone++;
					if (first < 0) first = i;
					if (i == carrier) {                          /* the quest object went with it: lost; the test takes that back */
						if (!(s->ev2 & EV2_MUST) || orHeld(s, u, -1) || victoryStep(v, s, 1) != GAME_LOST) OR_FAIL("map 28: unit %d left with a quest object: events %d, %d in its hands, state %d", i, s->ev2, orHeld(s, u, -1), victoryStep(v, s, 1));
						s->ev2 &= (uint16_t)~EV2_MUST; v->state = GAME_ON; carried = 1;
					}
					continue;
				}
				if (!u->route || u->route == ROUTE2_LEFT || u->state != UNIT_ALIVE || u->routeAt == at0[i]) continue;
				if (u->routeAt != at0[i] + 1) OR_FAIL("map %d: unit %d went from square %d of its route to %d", level, i, at0[i], u->routeAt);
				if (at0[i]) {                                /* given the next: it stands at the one before, or as near as it got */
					d = abs(u->sx - s->route2[n1][at0[i] - 1][0]) > abs(u->sy - s->route2[n1][at0[i] - 1][1]) ? abs(u->sx - s->route2[n1][at0[i] - 1][0]) : abs(u->sy - s->route2[n1][at0[i] - 1][1]);
					if (d > far) far = d;
					if (d > 3) OR_FAIL("map %d: unit %d was given square %d of its route %d squares from the one before", level, i, u->routeAt, d);
				}
				at0[i] = u->routeAt;
				if (u->npath) {                              /* it walks towards the square it was given, not somewhere else */
					int gx = s->route2[n1][u->routeAt - 1][0], gy = s->route2[n1][u->routeAt - 1][1];
					int d0 = abs(u->sx - gx) > abs(u->sy - gy) ? abs(u->sx - gx) : abs(u->sy - gy), d1 = abs(u->path[0][0] - gx) > abs(u->path[0][1] - gy) ? abs(u->path[0][0] - gx) : abs(u->path[0][1] - gy);
					if (d1 > d0 && d1 > 2) OR_FAIL("map %d: unit %d, given square %d of its route (%d,%d), walks to %d,%d", level, i, u->routeAt, gx, gy, u->path[0][0], u->path[0][1]);
				}
				if (level == 28 && carrier < 0 && u->routeAt == last + 1 && i != truck && u->state == UNIT_ALIVE && s->stats[u->type].cls == 1 && simGiveItem2(s, i, ITEM2_QUEST, 0) >= 0) carrier = i;
			}
			if (gone && level == 24 && !(s->ev2 & EV2_LEFT)) OR_FAIL("map 24: a unit has left and the event is not set");
			if (level == 24 && steps == 10 * SIM_HZ) { for (i = 0, k = 0; i < s->nUnit; i++) k += SU(i)->routeAt > 0; if (k * 2 < cnt[0]) OR_FAIL("map 24: %d of %d have set out after ten seconds", k, cnt[0]); }
			if (s->ev2 & EV2_MUST) OR_FAIL("map %d: the event of one that has to live is set", level);
			for (i = 0; gone && i < s->nUnit; i++) if (SU(i)->state == UNIT_ABOARD && SU(i)->aboard && SU(SU(i)->aboard - 1)->route == ROUTE2_LEFT) OR_FAIL("map %d: unit %d is still aboard vehicle %d, which has left", level, i, SU(i)->aboard - 1);
			if (!gone && (s->ev2 & EV2_LEFT)) OR_FAIL("map %d: the event is set and nobody has left", level);
			if (level == 28 && (s->ev2 & EV2_LEFT)) OR_FAIL("map 28 sets map 24's event");
			k = victoryStep(v, s, 1);
			lost = level == 24 ? gone > 0 : SU(truck)->route == ROUTE2_LEFT;
			if ((k == GAME_LOST) != lost || k == GAME_WON) OR_FAIL("map %d: state %d at step %d with %d gone%s", level, k, steps, gone, lost ? " and the mission's unit off the map" : "");
		}
		if (!lost) OR_FAIL("map %d: nobody reached the route's end in 40 minutes (%d gone)", level, gone);
		if (level == 28 && !carried) OR_FAIL("map 28: nobody on foot left before the vehicle (carrier %d)", carrier);
		cnt[6] = gone; cnt[7] = far; cnt[8] = 1; cnt[9] = steps / SIM_HZ;
	}
	{                                                        /* player 2's leader dies */
		int L = -1, roamers = 0, dirs = 0, moved = 0; static int16_t at[4096][2];
		for (i = 0; i < s->nUnit && L < 0; i++) if (SU(i)->owner == 2 && SU(i)->state == UNIT_ALIVE && simRank(SU(i)->type) == 1) L = i;
		if (L >= 0 && s->nUnit <= 4096) {
			simHurtUnit(s, L, SU(L)->hp + 1);
			for (i = 0; i < s->nUnit; i++) {
				const Unit *u = SU(i); int want = level == 18 && i != L && u->owner == 2 && simAlive(u) && u->type >= 12;
				if ((u->roam != 0) != want || u->roam > 8) OR_FAIL("player 2's leader dead: unit %d (player %d, type %d, state %d) wanders %d", i, u->owner, u->type, u->state, u->roam);
				if (u->roam) { roamers++; dirs |= 1 << (u->roam - 1); }
				at[i][0] = u->sx; at[i][1] = u->sy;
			}
			if (level == 18) {
				if (roamers < 4 || !(dirs & (dirs - 1))) OR_FAIL("map 18: %d units wander, directions %x", roamers, dirs);
				for (k = 0; k < 40 * SIM_HZ; k++) simStep(s);
				for (i = 0; i < s->nUnit; i++) if (SU(i)->roam && SU(i)->state == UNIT_ALIVE && (abs(SU(i)->sx - at[i][0]) >= 3 || abs(SU(i)->sy - at[i][1]) >= 3)) moved++;
				if (moved * 3 < roamers) OR_FAIL("map 18: of %d units told to wander %d have got anywhere in 40 seconds", roamers, moved);
			}
			cnt[10] = roamers; cnt[11] = moved;
		}
	}
	return 0;
}

/* SWEEP_MAKES: the machines a builder makes.
 * As the map starts, every being's answer for each of the 19 machines is worked out here again
 * from the unit table (its side, what the map forbids, the buildings its player has standing,
 * its Building and Construction, its player's research, the price) and has to be the engine's.
 * Then, for each side that has one, the being with the most of the two skills gets all its
 * extended training, its player every research, resources and butanium, and makes each machine
 * its side has: the order's price and nothing else is taken when the builder is beside the
 * place, the machine is there with 1 hit point, a being its maker's and a vehicle nobody's, on
 * the square asked (a boat on water of its block), and gains exactly 2 for each of the game's
 * steps from the 8th until it is whole, when the order is over. The first is left half made by
 * sending the builder away and stays as it was; the first vehicle for 2 x 2 squares is got into
 * and is then its rider's player's. A machine with speed 0, told to go, stays. A Techie turns
 * into a Bio-Droid after 100 of the game's steps for the unit table's price. An order with no
 * room is refused. Last the save round trip. */
static const struct { uint32_t bit; uint8_t a, b; } nb[] = {
	{ 0x1, 5, 6 }, { 0x2, 7, 8 }, { 0x4, 15, 16 }, { 0x8, 16, 16 }, { 0x10, 22, 23 }, { 0x20, 27, 27 }, { 0x40, 23, 23 },
	{ 0x80, 37, 37 }, { 0x100, 32, 33 }, { 0x200, 36, 36 }, { 0x400, 39, 39 }, { 0x800, 38, 38 },
	{ 0x40000, 26, 26 }, { 0x80000, 28, 28 }, { 0x100000, 18, 18 } };

static int standsFor(const Sim *s, int p, int a, int b)   /* a standing building of the player's of one of two types, -1 none */
{
	const World *w = s->world; int i;
	for (i = 0; i < w->nThing; i++) {
		const Thing *th = &w->thing[i];
		if (th->kind == THING_BUILDING && th->owner == p && ((int)th->type == a || (int)th->type == b) && !th->hidden && s->bhp[i] && simSiteAt(s, p, th->x / WORLD_SQ, th->y / WORLD_SQ) < 0) return i;
	}
	return -1;
}

static int mayWant(const Sim *s, int ui, int type)
{
	static const uint8_t lo[5] = { 0, 12, 31, 49, 66 }, hi[5] = { 0, 30, 48, 65, 85 };
	const Unit *u = &s->unit[ui]; const UnitStats *t = &s->stats[type];
	int side = simSide2(u->type), p = u->owner, b = simSkill2(s, u, 2), c = simSkill2(s, u, 3); unsigned k;
	if (u->state != UNIT_ALIVE || p < 1 || p > 8 || side < 1 || type < lo[side] || type > hi[side]) return SIM_CANNOT;
	if (simForbidden2(s, type)) return SIM_FORBIDDEN;
	for (k = 0; k < sizeof nb / sizeof *nb; k++)
		if ((t->trainer & nb[k].bit) && standsFor(s, p, nb[k].a, nb[k].b) < 0) return SIM_NEED_BUILDING;
	if (((t->trainer & 0x1000) && b < 2) || ((t->trainer & 0x2000) && b < 3) || ((t->trainer & 0x4000) && c < 1) || ((t->trainer & 0x8000) && c < 2) || ((t->trainer & 0x10000) && c < 3)) return SIM_CANNOT;
	if ((t->trainer & 0x20000) && u->type != 62) return SIM_CANNOT;
	if (t->special & ~s->discovered[p]) return SIM_FORBIDDEN;
	if (s->resources[p] < t->price) return SIM_NEED_RESOURCES;
	if (s->butanium[p] < t->priceButanium) return SIM_NEED_BUTANIUM;
	if (s->food && s->supplies[p] < t->priceSupplies) return SIM_NEED_SUPPLIES;
	return 0;
}

/* SWEEP_CMDS: Repair, Take resources, Buy influence and Hire in the bar (sim.c, "Repair, Take
 * resources and Buy influence"). First every answer the map gives as it starts is compared with
 * the rule written out again here: who is offered Repair, what each repairer may repair, who may
 * take resources, who may buy influence, whom player 1 may hire. Then, for each side that has a
 * building, a repairer of a player nobody plays is put beside it: a whole building is refused,
 * one 30 short is made whole for 30 resources with every 3 paid as it comes, with 4 resources
 * the work stops after one step, a ruin is the repairer's after the first step; a machine put
 * beside it is repaired the same way, a being is not, nor the repairer itself; a second repairer
 * walks up from some squares off. A unit goes into a store and takes resources out twice and
 * brings them back; every leader buys influence; player 1 hires whoever may join.
 * cnt: 0 answers compared, 1 buildings made whole, 2 machines made whole, 3 ruins taken, 4 parts
 * left out because something was hurt meanwhile, 5 takes, 6 leaders that bought, 7 hired in the
 * bar (and 100 for a machine hired), 8 walked up and repaired, 9 sides with no room beside a building, 10 hired by persuasion,
 * 11 stores gone into. */
static int cmSide(int t)
{
	return t < 12 ? 0 : t < 31 ? 1 : t < 49 ? 2 : t < 66 ? 3 : t < 86 ? 4 :
	       t == 87 || t == 88 || t == 92 || t == 93 ? 1 : t == 89 || t == 90 || t == 94 || t == 95 ? 2 : t == 86 || t == 91 ? 3 : 0;
}
static int cmBSide(int t) { return t < 10 ? 1 : t < 21 ? 2 : t < 31 ? 3 : t < 40 ? 4 : 0; }
static int cmBuilding(const Sim *s, int k) { const Thing *t = &s->world->thing[k]; return t->kind == THING_BUILDING && t->type < WW2_BUILDING_TYPES && !t->hidden; }
static int cmRising(const Sim *s, int k) { int j; for (j = 0; j < SIM_MAXSITES; j++) if (s->site[j].state != SITE_FREE && s->site[j].thing == k) return 1; return 0; }
static int cmOn(const Sim *s, int k, int x, int y)
{
	const Thing *t = &s->world->thing[k]; int x0 = t->x / WORLD_SQ, y0 = t->y / WORLD_SQ;
	return x >= x0 && y >= y0 && x < x0 + s->bstats[t->type].w && y < y0 + s->bstats[t->type].h;
}
static int cmDist(const Sim *s, const Unit *u, int k)       /* squares from the unit to the building's footprint */
{
	const Thing *t = &s->world->thing[k]; int x0 = t->x / WORLD_SQ, y0 = t->y / WORLD_SQ, x1 = x0 + s->bstats[t->type].w - 1, y1 = y0 + s->bstats[t->type].h - 1;
	int dx = u->sx < x0 ? x0 - u->sx : u->sx > x1 ? u->sx - x1 : 0, dy = u->sy < y0 ? y0 - u->sy : u->sy > y1 ? u->sy - y1 : 0;
	return dx > dy ? dx : dy;
}
static int cmWantAt(const Sim *s, int r, int x, int y, int *isU)   /* the game's rule: what unit r repairs on the square, -1 nothing */
{
	const World *w = s->world; const Unit *u = &s->unit[r]; int o = s->occ[y * w->gw + x], k;
	if (u->state != UNIT_ALIVE || (s->stats[u->type].skill[2] < 0 && s->stats[u->type].skill[3] < 0)) return -1;
	for (k = 0; k < w->nThing; k++) if (cmBuilding(s, k) && cmOn(s, k, x, y)) break;
	if (o) {                                                /* who stands there comes first, but for somebody inside a building who is not to be repaired */
		const Unit *v = &s->unit[o - 1];
		int mends = o - 1 != r && v->state == UNIT_ALIVE && (s->stats[v->type].flags & 0x40000) && v->hp < s->stats[v->type].hp &&
		            (cmSide(v->type) == cmSide(u->type) || (cmSide(u->type) == 4 && v->type == 103));
		*isU = 1;
		if (mends) return o - 1;
		if (k == w->nThing) return -1;
	}
	*isU = 0;
	if (k == w->nThing || s->bhp[k] >= s->bstats[w->thing[k].type].hp || cmRising(s, k)) return -1;
	return cmBSide(w->thing[k].type) == cmSide(u->type) ? k : -1;
}
static int cmRing(Sim *s, int k, int type, int owner, int far)   /* a new unit next to building k's footprint (far: that many squares off); -1 no room */
{
	const World *w = s->world; const Thing *t = &w->thing[k];
	int x0 = t->x / WORLD_SQ - far, y0 = t->y / WORLD_SQ - far, x1 = t->x / WORLD_SQ + s->bstats[t->type].w - 1 + far, y1 = t->y / WORLD_SQ + s->bstats[t->type].h - 1 + far, x, y, i;
	for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++) {
		int q;
		if ((x != x0 && x != x1 && y != y0 && y != y1) || x < 0 || y < 0 || x >= w->gw || y >= w->gh) continue;
		q = y * w->gw + x;
		if (w->blocked[q] || s->occ[q] || (w->ground[q] & (GROUND_WATER | GROUND_FOREST))) continue;
		if ((i = simAddUnit(s, type, owner, x, y)) >= 0) return i;
	}
	return -1;
}
/* One repair by unit r, of building k (or unit m when k < 0), watched step by step: every gain
 * is 3 (the last one what was missing) and is paid 3 in the same step by player q, only with
 * the repairer next to it, and the gains come as far apart as the type's time says. 0 it ran to its end, 1 something was hurt
 * meanwhile (left out), -1 failed. *gained: the life added. */
static int cmWatch(Sim *s, const char *map, int r, int k, int m, int q, int per, int secs, int full, int *gained)
{
	int T, lastGain = -1, hp0 = SU(r)->hp, walked = 0;
	*gained = 0;
	for (T = 0; T < secs * SIM_HZ && SU(r)->state == UNIT_ALIVE && SU(r)->job == JOB_REPAIR; T++) {
		int h0 = k >= 0 ? s->bhp[k] : SU(m)->hp, h1, dl, dr; long r0 = s->resources[q];
		simStep(s);
		h1 = k >= 0 ? s->bhp[k] : SU(m)->hp; dl = h1 - h0; dr = (int)(r0 - s->resources[q]);
		if (dl < 0 || SU(r)->hp < hp0 || SU(r)->state != UNIT_ALIVE || (k < 0 && SU(m)->state != UNIT_ALIVE)) return 1;
		if (SU(r)->npath || SU(r)->nx >= 0) walked = 1;
		if (dl != dr && !(dr == 3 && dl > 0 && h1 == full)) OR_FAIL("repair by unit %d: %d life for %d resources in one step", r, dl, dr);
		if (!dl) continue;
		if (dl != 3 && h1 != full) OR_FAIL("repair by unit %d: %d life in one step", r, dl);
		if (h1 > full) OR_FAIL("repair by unit %d: %d life of %d", r, h1, full);
		if (k >= 0 ? cmDist(s, SU(r), k) > 1 : abs(SU(r)->sx - SU(m)->sx) > 1 || abs(SU(r)->sy - SU(m)->sy) > 1) OR_FAIL("unit %d repairs from %d,%d what is not next to it", r, SU(r)->sx, SU(r)->sy);
		if (lastGain >= 0) {
			int gap = T - lastGain, want = per * SIM_HZ / 16;
			if (gap < want || gap > want + 2) OR_FAIL("repair by unit %d: %d steps between two gains, the type's time says %d of the game's (%d-%d here)", r, gap, per, want, want + 2);
		}
		lastGain = T; *gained += dl;
	}
	if (SU(r)->job == JOB_REPAIR) OR_FAIL("unit %d still repairs after %d s (gained %d%s)", r, secs, *gained, walked ? ", walked" : "");
	return 0;
}
static int cmdsCheck(Sim *s, const char *map, int cnt[12])
{
	World *w = s->world; int i, k, x, y, side, q = 0, p, ps, isU, isW, n0 = s->nUnit;
	s->human = 1;
	/* the answers as the map starts */
	if (strstr(map, "LEVELS.DAT:") && atoi(strrchr(map, ':') + 1) < 48) {   /* a campaign map: player 1 is of the campaign's side, if it has anything */
		int lv = atoi(strrchr(map, ':') + 1), has = 0;
		for (i = 0; i < n0; i++) has |= SU(i)->owner == 1 && cmSide(SU(i)->type) && SU(i)->type < 86;
		for (k = 0; k < w->nThing; k++) has |= cmBuilding(s, k) && w->thing[k].owner == 1 && cmBSide(w->thing[k].type);
		if (has && simPlayerSide2(s, 1) != lv / 12 + 1) OR_FAIL("player 1 is of side %d on a map of campaign %d", simPlayerSide2(s, 1), lv / 12 + 1);
		if (simPlayerSide2(s, 0) || simPlayerSide2(s, 9)) OR_FAIL("a player that is none has a side");
	}
	for (i = 0; i < n0; i++) {
		const Unit *u = SU(i); const UnitStats *st = &s->stats[u->type]; int want, got, inStore = -1;
		want = u->state == UNIT_ALIVE && (st->skill[2] >= 0 || st->skill[3] >= 0);
		if (simRepairs2(s, i) != want) OR_FAIL("unit %d (type %d): offered Repair %d, not %d", i, u->type, simRepairs2(s, i), want);
		if (want != (u->state == UNIT_ALIVE && (st->build >= 0 || st->construct >= 0))) OR_FAIL("type %d: skills %d, %d but builder's skills %d, %d", u->type, st->skill[2], st->skill[3], st->build, st->construct);
		want = u->state == UNIT_ALIVE && u->owner >= 1 && u->owner <= 8 && simLeader2(s, u->owner) == i;
		if (simCanBuyInfluence2(s, i) != want) OR_FAIL("unit %d (type %d, player %d): may buy influence %d, not %d", i, u->type, u->owner, simCanBuyInfluence2(s, i), want);
		for (k = 0; k < w->nThing && inStore < 0; k++) if (cmBuilding(s, k) && cmOn(s, k, u->sx, u->sy)) inStore = k;
		want = u->state == UNIT_ALIVE && !u->recruit && simFreeSlots(s, u) > 0 && inStore >= 0 && s->bstats[w->thing[inStore].type].store && s->bhp[inStore] && !cmRising(s, inStore) &&
		       w->thing[inStore].owner >= 1 && w->thing[inStore].owner <= 8 && s->resources[w->thing[inStore].owner] > 0;
		if (simCanTake2(s, i) != want) OR_FAIL("unit %d at %d,%d: may take resources %d, not %d", i, u->sx, u->sy, simCanTake2(s, i), want);
		ps = simPlayerSide2(s, 1);
		want = u->state == UNIT_ALIVE && u->type && (u->owner == 9 || (u->owner == 11 && (cmSide(u->type) == ps || (cmSide(u->type) == 3 && ps == 4))));
		if ((got = simCanHireDirect2(s, 1, i)) != want) OR_FAIL("unit %d (type %d, owner %d): player 1 (side %d) may hire it %d, not %d", i, u->type, u->owner, ps, got, want);
		if (simCanHireDirect2(s, 0, i) || simCanHireDirect2(s, 9, i)) OR_FAIL("unit %d may be hired by a player that is none", i);
		cnt[0] += 4;
	}
	{
		int rep[6], nr = 0;
		for (i = 0; i < n0 && nr < 6; i++) if (simRepairs2(s, i) && SU(i)->owner >= 1 && SU(i)->owner <= 8) rep[nr++] = i;
		for (i = 0; i < nr; i++) {
			for (k = 0; k < w->nThing; k++) {
				if (!cmBuilding(s, k)) continue;
				x = w->thing[k].x / WORLD_SQ; y = w->thing[k].y / WORLD_SQ;
				if (x < 0 || y < 0 || x >= w->gw || y >= w->gh) continue;
				if (simRepairAt2(s, rep[i], x, y, &isU) != cmWantAt(s, rep[i], x, y, &isW)) OR_FAIL("unit %d (type %d) at the building on %d,%d: repairs %d, the rule says %d", rep[i], SU(rep[i])->type, x, y, simRepairAt2(s, rep[i], x, y, &isU), cmWantAt(s, rep[i], x, y, &isW));
				cnt[0]++;
			}
			for (k = 0; k < n0; k++) {
				if (SU(k)->state != UNIT_ALIVE) continue;
				if (simRepairAt2(s, rep[i], SU(k)->sx, SU(k)->sy, &isU) != cmWantAt(s, rep[i], SU(k)->sx, SU(k)->sy, &isW)) OR_FAIL("unit %d (type %d) at unit %d (type %d): repairs %d, the rule says %d", rep[i], SU(rep[i])->type, k, SU(k)->type, simRepairAt2(s, rep[i], SU(k)->sx, SU(k)->sy, &isU), cmWantAt(s, rep[i], SU(k)->sx, SU(k)->sy, &isW));
				cnt[0]++;
			}
			if (simRepairAt2(s, rep[i], -1, 0, &isU) >= 0 || simRepairAt2(s, rep[i], 0, w->gh, &isU) >= 0) OR_FAIL("unit %d repairs off the map", rep[i]);
		}
	}
	if (getenv("SWEEP_CMDS_WHO")) {                         /* what player 1 has for these commands as the map starts */
		int nr = 0, nb = 0, ns = 0, nh = 0, r0 = -1, b0 = -1, h0 = -1;
		for (i = 0; i < n0; i++) { if (SU(i)->owner == 1 && simRepairs2(s, i)) { if (!nr++) r0 = i; } if (simCanHireDirect2(s, 1, i)) { if (!nh++) h0 = i; } }
		for (k = 0; k < w->nThing; k++) if (cmBuilding(s, k) && w->thing[k].owner == 1 && s->bhp[k]) { if (r0 >= 0 && cmBSide(w->thing[k].type) == cmSide(SU(r0)->type) && !nb++) b0 = k; if (s->bstats[w->thing[k].type].store) ns++; }
		printf("%-34s who: player 1 (side %d) has %d repairers (first %d, type %d, at %d,%d), %d buildings of its side (first type %d at %d,%d), %d stores, leader %d; %d to hire (first %d, type %d, at %d,%d)\n", map, simPlayerSide2(s, 1), nr, r0, r0 >= 0 ? SU(r0)->type : -1,
		       r0 >= 0 ? SU(r0)->sx : -1, r0 >= 0 ? SU(r0)->sy : -1, nb, b0 >= 0 ? (int)w->thing[b0].type : -1, b0 >= 0 ? w->thing[b0].x / WORLD_SQ : -1, b0 >= 0 ? w->thing[b0].y / WORLD_SQ : -1, ns, simLeader2(s, 1), nh, h0, h0 >= 0 ? SU(h0)->type : -1, h0 >= 0 ? SU(h0)->sx : -1, h0 >= 0 ? SU(h0)->sy : -1);
	}
	/* a player nobody plays pays for the repairs: nothing else touches what it has */
	for (p = 8; p >= 2 && !q; p--) {
		int used = 0;
		for (i = 0; i < s->nUnit && !used; i++) used = SU(i)->owner == p && SU(i)->state != UNIT_DEAD;
		for (k = 0; k < w->nThing && !used; k++) used = w->thing[k].owner == p && (w->thing[k].kind == THING_BUILDING || w->thing[k].kind == THING_WALL);
		if (!used) q = p;
	}
	for (side = 1; side <= 4 && q; side++) {
		int lo = side == 1 ? 12 : side == 2 ? 31 : side == 3 ? 49 : 66, hi = side == 1 ? 30 : side == 2 ? 48 : side == 3 ? 65 : 85;
		int bt = -1, nt = -1, mt = -1, ot = -1, b = -1, r, r2, m, o, full, per, owner, g, res, t;
		for (t = lo; t <= hi; t++) {
			const UnitStats *st = &s->stats[t];
			if (st->cls == 1 && st->speed && !(st->flags & 0x40000) && bt < 0 && (st->skill[2] >= 0 || st->skill[3] >= 0)) bt = t;
			if (st->cls == 1 && st->speed && !(st->flags & 0x40000) && nt < 0 && st->skill[2] < 0 && st->skill[3] < 0) nt = t;
			if ((st->flags & 0x40000) && mt < 0 && st->hp > 20 && !(st->move & (WW2_MOVE_FLY | WW2_MOVE_WATER))) mt = t;
		}
		for (t = 12; t <= 85 && ot < 0; t++) if ((t < lo || t > hi) && s->stats[t].cls == 1 && s->stats[t].speed && (s->stats[t].skill[2] >= 0 || s->stats[t].skill[3] >= 0)) ot = t;
		if (bt < 0) OR_FAIL("side %d has no type that repairs", side);
		for (k = 0; k < w->nThing && b < 0; k++) if (cmBuilding(s, k) && cmBSide(w->thing[k].type) == side && s->bhp[k] && !cmRising(s, k) && w->thing[k].owner >= 1 && w->thing[k].owner <= 8) b = k;
		if (b < 0) continue;
		if ((r = cmRing(s, b, bt, q, 1)) < 0) { cnt[9]++; continue; }
		x = w->thing[b].x / WORLD_SQ; y = w->thing[b].y / WORLD_SQ; full = s->bstats[w->thing[b].type].hp; per = s->bstats[w->thing[b].type].per; owner = w->thing[b].owner;
		if (per < 1) OR_FAIL("building type %d works every %d steps", w->thing[b].type, per);
		/* whole: nothing to repair */
		s->bhp[b] = (uint16_t)full; s->resources[q] = 1000;
		if (simRepairAt2(s, r, x, y, &isU) >= 0 || simOrderRepair2(s, q, r, x, y) != -1 || SU(r)->job) OR_FAIL("unit %d repairs the whole building %d", r, b);
		/* 30 short */
		s->bhp[b] = (uint16_t)(full - 30);
		if (simOrderRepair2(s, 1 + q % 8, r, x, y) != -1) OR_FAIL("unit %d of player %d took another player's order to repair", r, q);
		for (g = 0; g < SIM_MAXSITES && s->site[g].state != SITE_FREE; g++) ;
		if (g < SIM_MAXSITES) {                                  /* as if it were still going up: not to be repaired */
			int th = s->site[g].thing;
			s->site[g].state = SITE_RISING; s->site[g].thing = b;
			if (simRepairAt2(s, r, x, y, &isU) >= 0 || simOrderRepair2(s, q, r, x, y) != -1) OR_FAIL("unit %d repairs building %d while it goes up", r, b);
			s->site[g].state = SITE_FREE; s->site[g].thing = th;
		}
		if (ot >= 0 && (o = cmRing(s, b, ot, q, 1)) >= 0) {       /* a repairer of another side: not its building */
			if (simRepairAt2(s, o, x, y, &isU) >= 0 || simOrderRepair2(s, q, o, x, y) != -1) OR_FAIL("unit %d of type %d repairs a building of side %d", o, ot, side);
			orGone(s, o);
		}
		if (nt >= 0 && (o = cmRing(s, b, nt, q, 1)) >= 0) {       /* no builder's skill: not offered, not taken */
			if (simRepairs2(s, o) || simOrderRepair2(s, q, o, x, y) != -1) OR_FAIL("unit %d of type %d, with no builder's skill, repairs", o, nt);
			if ((SU(o)->hp = (uint16_t)(SU(o)->hp > 5 ? SU(o)->hp - 5 : 1)) && simRepairAt2(s, r, SU(o)->sx, SU(o)->sy, &isU) >= 0) OR_FAIL("unit %d repairs unit %d of type %d, which is no machine", r, o, nt);
			orGone(s, o);
		}
		if (simRepairAt2(s, r, SU(r)->sx, SU(r)->sy, &isU) >= 0) OR_FAIL("unit %d repairs itself", r);
		if (simOrderRepair2(s, q, r, x, y) || SU(r)->job != JOB_REPAIR) OR_FAIL("unit %d of type %d was not let repair building %d (type %d) 30 short", r, bt, b, w->thing[b].type);
		if ((g = cmWatch(s, map, r, b, -1, q, per, 30, full, &res)) < 0) return -1;
		if (g) { cnt[4]++; s->bhp[b] = (uint16_t)full; orGone(s, r); continue; }
		if (s->bhp[b] != full || res != 30 || s->resources[q] != 970) OR_FAIL("building %d 30 short: now %d of %d, %d gained, player %d has %ld of 1000", b, s->bhp[b], full, res, q, (long)s->resources[q]);
		if (w->thing[b].owner != owner) OR_FAIL("building %d changed hands (player %d to %d) by a repair", b, owner, w->thing[b].owner);
		cnt[1]++;
		/* 4 resources: one step and no more */
		s->bhp[b] = (uint16_t)(full - 30); s->resources[q] = 4;
		if (simOrderRepair2(s, q, r, x, y)) OR_FAIL("unit %d was not let repair building %d a second time", r, b);
		if ((g = cmWatch(s, map, r, b, -1, q, per, 30, full, &res)) < 0) return -1;
		if (!g && (s->bhp[b] != full - 27 || s->resources[q] != 1)) OR_FAIL("building %d with 4 resources to pay: now %d of %d, player %d has %ld", b, s->bhp[b], full, q, (long)s->resources[q]);
		if (g) cnt[4]++;
		/* a ruin: the repairer's with the first step */
		s->bhp[b] = 0; w->thing[b].owner = 0; s->resources[q] = 9;
		if (simRepairAt2(s, r, x, y, &isU) != b || isU || simOrderRepair2(s, q, r, x, y)) OR_FAIL("unit %d was not let repair the ruin %d", r, b);
		if ((g = cmWatch(s, map, r, b, -1, q, per, 30, full, &res)) < 0) return -1;
		if (!g && (s->bhp[b] != 9 || w->thing[b].owner != q || s->resources[q] != 0)) OR_FAIL("ruin %d with 9 resources: %d life, player %d's (the repairer's is %d), %ld left", b, s->bhp[b], w->thing[b].owner, q, (long)s->resources[q]);
		if (g) cnt[4]++; else cnt[3]++;
		w->thing[b].owner = (uint8_t)owner; s->bhp[b] = (uint16_t)full;
		/* a machine beside the repairer */
		if (mt >= 0 && (m = orBeside(s, mt, s->stats[mt].cls == 1 ? q : 0, SU(r)->sx, SU(r)->sy)) >= 0) {
			int mfull = s->stats[mt].hp, mx = SU(m)->sx, my = SU(m)->sy;
			SU(m)->stunUntil = s->tick + 40 * SIM_HZ;          /* it stays where it is */
			s->resources[q] = 1000;
			if (simRepairAt2(s, r, mx, my, &isU) >= 0) OR_FAIL("unit %d repairs the whole machine %d (type %d)", r, m, mt);
			SU(m)->hp = (uint16_t)(mfull - 13);
			if (simRepairAt2(s, r, mx, my, &isU) != m || !isU) OR_FAIL("unit %d of type %d: the machine %d of type %d 13 short is not to be repaired (%d)", r, bt, m, mt, simRepairAt2(s, r, mx, my, &isU));
			if (ot >= 0 && (o = orBeside(s, ot, q, mx, my)) >= 0) {
				if (simRepairAt2(s, o, mx, my, &isU) >= 0 && !(cmSide(ot) == 4 && mt == 103)) OR_FAIL("unit %d of type %d repairs a machine of side %d", o, ot, side);
				orGone(s, o);
			}
			if (simOrderRepair2(s, q, r, mx, my) || SU(r)->job != JOB_REPAIR) OR_FAIL("unit %d was not let repair machine %d", r, m);
			if ((g = cmWatch(s, map, r, -1, m, q, 8 / mfull > 1 ? 8 / mfull : 1, 30, mfull, &res)) < 0) return -1;
			if (!g && (SU(m)->hp != mfull || res != 13 || s->resources[q] != 985)) OR_FAIL("machine %d (type %d) 13 short: now %d of %d, %d gained, %ld of 1000 left (15 to pay)", m, mt, SU(m)->hp, mfull, res, (long)s->resources[q]);
			if (g) cnt[4]++; else cnt[2]++;
			orGone(s, m);
		}
		if (s->stats[103].hp > 13 && (m = orBeside(s, 103, s->stats[103].cls == 1 ? q : 0, SU(r)->sx, SU(r)->sy)) >= 0) {   /* type 103, of no side: only side 4 repairs it */
			SU(m)->hp = (uint16_t)(s->stats[103].hp - 13);
			if ((simRepairAt2(s, r, SU(m)->sx, SU(m)->sy, &isU) == m) != (side == 4)) OR_FAIL("unit %d of side %d and a machine of type 103: %d", r, side, simRepairAt2(s, r, SU(m)->sx, SU(m)->sy, &isU));
			orGone(s, m);
		}
		/* a second repairer walks up */
		if ((r2 = cmRing(s, b, bt, q, 4)) >= 0) {
			s->bhp[b] = (uint16_t)(full - 10); s->resources[q] = 1000;
			if (simOrderRepair2(s, q, r2, x + s->bstats[w->thing[b].type].w - 1, y + s->bstats[w->thing[b].type].h - 1)) OR_FAIL("unit %d was not let repair building %d from afar (by its far corner)", r2, b);
			/* 40 s and a second a square of its way: the sides it can stand on may lie in a pocket it
			 * walks a long way round to (map 9: through a corner step, War Wind II's walk) */
			int way = simPathLength(s, r2, x + s->bstats[w->thing[b].type].w - 1, y + s->bstats[w->thing[b].type].h - 1);
			if ((g = cmWatch(s, map, r2, b, -1, q, per, 40 + (way > 0 ? way : 0), full, &res)) < 0) return -1;
			if (!g && res && (s->bhp[b] != full || res != 10 || s->resources[q] != 988)) OR_FAIL("building %d 10 short, repairer walking up: now %d of %d, %d gained, %ld of 1000 left (12 to pay)", b, s->bhp[b], full, res, (long)s->resources[q]);
			if (g) cnt[4]++; else if (res) cnt[8]++;
			s->bhp[b] = (uint16_t)full;
			orGone(s, r2);
		}
		orGone(s, r);
	}
	/* Take resources: a new unit of a store's owner goes in */
	for (k = 0; k < w->nThing; k++) {
		int t, u, T, lim; long sum = 0, a;
		if (!cmBuilding(s, k) || !s->bstats[w->thing[k].type].store || !s->bhp[k] || cmRising(s, k) || w->thing[k].owner < 1 || w->thing[k].owner > 8) continue;
		p = w->thing[k].owner; side = cmBSide(w->thing[k].type);
		for (t = 12; t <= 85; t++) if (cmSide(t) == side && s->stats[t].cls == 1 && s->stats[t].speed && s->stats[t].carry >= 2 && !(s->stats[t].flags & 0x40000)) break;
		if (t > 85 || (u = cmRing(s, k, t, p, 1)) < 0) { if (getenv("SWEEP_CMDS_WHY")) printf("%-34s   store %d type %d: no unit type (%d) or no room\n", map, k, w->thing[k].type, t); continue; }
		if (simCanTake2(s, u) || simOrderTake2(s, p, u) != SIM_CANNOT) OR_FAIL("unit %d outside the store %d takes resources", u, k);
		if (!simUnitEnter(s, u, w->thing[k].x / WORLD_SQ, w->thing[k].y / WORLD_SQ)) OR_FAIL("unit %d of player %d is not let into its store %d (type %d)", u, p, k, w->thing[k].type);
		for (T = 0; T < 20 * SIM_HZ && SU(u)->state == UNIT_ALIVE && (!cmOn(s, k, SU(u)->sx, SU(u)->sy) || SU(u)->nx >= 0); T++) simStep(s);
		if (SU(u)->state != UNIT_ALIVE || !cmOn(s, k, SU(u)->sx, SU(u)->sy) || !s->bhp[k]) { if (getenv("SWEEP_CMDS_WHY")) printf("%-34s   store %d type %d at %d,%d: unit %d type %d ended at %d,%d state %d job %d\n", map, k, w->thing[k].type, w->thing[k].x / WORLD_SQ, w->thing[k].y / WORLD_SQ, u, t, SU(u)->sx, SU(u)->sy, SU(u)->state, SU(u)->job); orGone(s, u); continue; }
		cnt[11]++;
		s->resources[p] = 5000;
		if (!simCanTake2(s, u)) OR_FAIL("unit %d inside the store %d of player %d may not take resources", u, k, p);
		if (simOrderTake2(s, 1 + p % 8, u) != SIM_CANNOT) OR_FAIL("unit %d took resources by another player's order", u);
		if (simOrderTake2(s, p, u)) OR_FAIL("unit %d inside the store %d was not let take resources", u, k);
		a = 5000 - s->resources[p]; sum += a;
		if (a < 100 || a > 999 || orHeld(s, SU(u), ITEM2_RESOURCES) != 1 || s->itemAmt[SU(u)->item[0] - 1] != a) OR_FAIL("unit %d took %ld from 5000 and holds %d things of resources (the first worth %d)", u, a, orHeld(s, SU(u), ITEM2_RESOURCES), SU(u)->item[0] ? s->itemAmt[SU(u)->item[0] - 1] : -1);
		s->resources[p] = 50;
		if (simOrderTake2(s, p, u) || s->resources[p] != 0 || orHeld(s, SU(u), ITEM2_RESOURCES) != 2) OR_FAIL("unit %d with 50 in the store: %ld left, %d things held", u, (long)s->resources[p], orHeld(s, SU(u), ITEM2_RESOURCES));
		sum += 50;
		if (simCanTake2(s, u) || simOrderTake2(s, p, u) != SIM_CANNOT) OR_FAIL("unit %d takes resources from a player that has none", u);
		s->resources[p] = 5000;
		if (s->stats[t].carry == 2 && (simCanTake2(s, u) || simOrderTake2(s, p, u) != SIM_CANNOT || s->resources[p] != 5000)) OR_FAIL("unit %d with both hands full takes resources", u);
		cnt[5] += 2;
		/* and back into the store with them */
		s->resources[p] = 0; lim = simStoreLimit(s, p) >= sum;
		simOrderReturn(s, p, u);
		for (T = 0; T < 10 * SIM_HZ && SU(u)->state == UNIT_ALIVE && orHeld(s, SU(u), ITEM2_RESOURCES); T++) simStep(s);
		if (SU(u)->state == UNIT_ALIVE && lim && !orHeld(s, SU(u), ITEM2_RESOURCES) && s->resources[p] < sum) OR_FAIL("unit %d brought back %ld and player %d has %ld", u, sum, p, (long)s->resources[p]);
		orGone(s, u);
		break;
	}
	/* Buy influence: every leader */
	for (p = 1; p <= 8; p++) {
		int l = simLeader2(s, p); long r0 = s->resources[p]; int32_t i0 = s->influence[p];
		if (l < 0 || SU(l)->state != UNIT_ALIVE) continue;
		s->resources[p] = 2500; s->influence[p] = 3500;
		if (simOrderInfluence2(s, 1 + p % 8, l) != SIM_CANNOT) OR_FAIL("leader %d bought influence by another player's order", l);
		if (simOrderInfluence2(s, p, l) || s->resources[p] != 500 || s->influence[p] != 4500) OR_FAIL("leader %d of player %d with 2500 and 3500: %ld resources, %d influence", l, p, (long)s->resources[p], (int)s->influence[p]);
		if (simOrderInfluence2(s, p, l) != SIM_NEED_RESOURCES || s->resources[p] != 500 || s->influence[p] != 4500) OR_FAIL("leader %d bought influence with 500 resources", l);
		s->resources[p] = 5000;
		if (simOrderInfluence2(s, p, l) || s->resources[p] != 3000 || s->influence[p] != 5000) OR_FAIL("leader %d of player %d with 5000 and 4500: %ld resources, %d influence", l, p, (long)s->resources[p], (int)s->influence[p]);
		if (simOrderInfluence2(s, p, l) != SIM_CANNOT || s->resources[p] != 3000) OR_FAIL("leader %d bought influence at the limit", l);
		for (i = 0; i < s->nUnit; i++) if (i != l && SU(i)->owner == p && SU(i)->state == UNIT_ALIVE) break;
		s->influence[p] = 0;
		if (i < s->nUnit && simOrderInfluence2(s, p, i) != SIM_CANNOT) OR_FAIL("unit %d, not player %d's leader, bought influence", i, p);
		s->resources[p] = r0; s->influence[p] = i0;
		cnt[6]++;
	}
	/* Hire in the bar: player 1 takes whoever may join */
	ps = simPlayerSide2(s, 1);
	for (i = 0; i < n0 && ps; i++) {                            /* a machine that is nobody's costs its butanium too; a Bonca (type 0) is never hired */
		int h, z, but = s->stats[27].priceButanium, short_ = !s->food && simSuppliesMade2(s, 1) - simSuppliesUsed2(s, 1) < 2;
		if (SU(i)->owner != 1 || SU(i)->state != UNIT_ALIVE) continue;
		if ((z = orBeside(s, 0, 0, SU(i)->sx, SU(i)->sy)) >= 0) {
			SU(z)->owner = 9; w->thing[SU(z)->thing].owner = 9;    /* simAddUnit makes nobody's units as player 0's */
			s->resources[1] = 30000; s->butanium[1] = 99;
			if (simCanHireDirect2(s, 1, z) || simHireDirect2(s, 1, z) != SIM_CANNOT || SU(z)->owner != 9) OR_FAIL("a unit of type 0 that is nobody's was hired");
			orGone(s, z);
		}
		if (but < 1) OR_FAIL("type 27 costs %d butanium", but);
		if (!short_ && (h = orBeside(s, 27, 0, SU(i)->sx, SU(i)->sy)) >= 0) {
			SU(h)->owner = 9; w->thing[SU(h)->thing].owner = 9;
			s->resources[1] = 1500; s->influence[1] = 0; s->butanium[1] = but - 1;
			if (!simCanHireDirect2(s, 1, h) || simHireDirect2(s, 1, h) != SIM_NEED_BUTANIUM || SU(h)->owner != 9 || s->resources[1] != 1500) OR_FAIL("a machine of type 27 that is nobody's, with %d butanium of %d: %d", but - 1, but, simHireDirect2(s, 1, h));
			s->butanium[1] = but;
			if (simHireDirect2(s, 1, h) || SU(h)->owner != 1 || SU(h)->type != 27 || s->butanium[1] != 0 || s->resources[1] != 0) OR_FAIL("a machine of type 27 hired with %d butanium: player %d's, type %d, %ld butanium and %ld resources left", but, SU(h)->owner, SU(h)->type, (long)s->butanium[1], (long)s->resources[1]);
			orGone(s, h);
			cnt[7] += 100;
		}
		break;
	}
	for (i = 0; i < n0 && ps; i++) {
		static const uint8_t worker[10] = { 52, 16, 14, 33, 35, 53, 17, 15, 34, 36 };
		Unit *u = SU(i); int type = u->type, want = type, price, clan = s->clan[1], r, but = s->stats[type].priceButanium, x0 = u->sx, y0 = u->sy;
		if (!simCanHireDirect2(s, 1, i)) {
			if ((u->owner == 9 || u->owner == 11 || u->owner == 0 || u->owner == 2) && simHireDirect2(s, 1, i) != SIM_CANNOT) OR_FAIL("unit %d (type %d, owner %d) was hired though it may not be", i, type, u->owner);
			continue;
		}
		if (type >= 86 && type <= 95) want = (type == 86 || type == 91) && ps == 4 ? (type == 86 ? 70 : 71) : worker[type - 86];
		s->influence[1] = cnt[7] % 100 & 1 ? INFLUENCE_MAX : 4800; price = cnt[7] % 100 & 1 ? 1000 : 1500;
		if (simHireDirectPrice2(s, 1) != price) OR_FAIL("hiring in the bar costs %d with influence %d", simHireDirectPrice2(s, 1), (int)s->influence[1]);
		s->resources[1] = price - 1; s->butanium[1] = 99;
		if (!s->food && simSuppliesMade2(s, 1) - simSuppliesUsed2(s, 1) < 1) {
			s->resources[1] = 30000;
			if (simHireDirect2(s, 1, i) != SIM_NEED_SUPPLIES || u->owner == 1) OR_FAIL("unit %d was hired with no supplies to spare", i);
			continue;
		}
		if (simHireDirect2(s, 1, i) != SIM_NEED_RESOURCES || u->owner == 1 || s->resources[1] != price - 1) OR_FAIL("unit %d was hired for %d, one short of %d", i, price - 1, price);
		s->resources[1] = price;
		if (but) { s->butanium[1] = but - 1; if (simHireDirect2(s, 1, i) != SIM_NEED_BUTANIUM || u->owner == 1) OR_FAIL("unit %d was hired with %d butanium of %d", i, but - 1, but); s->butanium[1] = 99; }
		if ((r = simHireDirect2(s, 1, i))) OR_FAIL("unit %d (type %d, owner %d) was not hired for %d: %d", i, type, u->owner, price, r);
		u = SU(i);
		if (u->owner != 1 || w->thing[u->thing].owner != 1 || u->type != want || u->state != UNIT_ALIVE || u->sx != x0 || u->sy != y0) OR_FAIL("hired unit %d: player %d's, type %d (was %d, should be %d), state %d", i, u->owner, u->type, type, want, u->state);
		if (s->resources[1] != 0 || s->butanium[1] != 99 - but || s->influence[1] != INFLUENCE_MAX || s->clan[1] != clan + 1) OR_FAIL("after hiring unit %d: %ld resources, %ld butanium of %d, influence %d, %ld units counted (were %d)", i, (long)s->resources[1], (long)s->butanium[1], 99 - but, (int)s->influence[1], (long)s->clan[1], clan);
		if (simCanHireDirect2(s, 1, i) || simHireDirect2(s, 1, i) != SIM_CANNOT) OR_FAIL("unit %d can be hired twice", i);
		cnt[7]++;
		if (cnt[7] % 100 >= 4) break;
	}
	/* by persuasion: the same 500 influence when it joins */
	if (ps) {
		int lo = ps == 1 ? 12 : ps == 2 ? 31 : ps == 3 ? 49 : 66, hi = ps == 1 ? 30 : ps == 2 ? 48 : ps == 3 ? 65 : 85, t, h, T, tgt = -1;
		for (t = lo; t <= hi; t++) if (s->stats[t].cls == 1 && s->stats[t].speed && s->stats[t].skill[8] >= 1) break;
		for (i = 0; i < n0 && tgt < 0; i++) if (SU(i)->state == UNIT_ALIVE && (SU(i)->owner == 9 || SU(i)->owner == 11) && SU(i)->type) tgt = i;
		if (t <= hi && tgt >= 0 && (h = orBeside(s, t, 1, SU(tgt)->sx, SU(tgt)->sy)) >= 0) {
			int price;
			s->resources[1] = 30000; s->butanium[1] = 99; s->influence[1] = 1000;
			price = simHirePrice2(s, h);
			if (price > 0 && !simOrderHire2(s, 1, h, tgt)) {
				for (T = 0; T < 5 * SIM_HZ && SU(tgt)->owner != 1 && SU(h)->state == UNIT_ALIVE && SU(tgt)->state == UNIT_ALIVE; T++) {
					int32_t i0 = s->influence[1]; long r0 = s->resources[1];
					simStep(s);
					if (SU(tgt)->owner == 1) {
						if (s->influence[1] - i0 < 500 || s->influence[1] - i0 > 520) OR_FAIL("unit %d joined by persuasion: influence %d to %d", tgt, (int)i0, (int)s->influence[1]);
						if (r0 - s->resources[1] != price) OR_FAIL("unit %d joined by persuasion for %ld, the price was %d", tgt, r0 - s->resources[1], price);
						cnt[10]++;
					}
				}
			}
			orGone(s, h);
		}
	}
	return 0;
}
#define FL_FAIL(...) do { printf("%-34s ", map); printf(__VA_ARGS__); printf("\n"); return -1; } while (0)
static int flFree(const Sim *s, int x, int y)
{
	const World *w = s->world; int q;
	if (x < 0 || y < 0 || x >= w->gw || y >= w->gh) return 0;
	q = y * w->gw + x;
	return !w->blocked[q] && !s->occ[q] && !(w->ground[q] & (GROUND_WATER | GROUND_FOREST | GROUND_MINE | GROUND_CRYSTAL | GROUND_BUTANIUM | GROUND_OFFWALL));
}
/* SWEEP_BURROW: Burrow (sim.c, "Burrow"). On every map: only a player's Burrower is offered it.
 * Where a player is free and there is open ground: a Burrower with a rider goes under in
 * fifteen steps on its square, showing frames 22-26, is hidden and under anything while it
 * travels, is no target, takes no second order and lets nobody in or out, and comes up on the
 * square in the frames backwards; sent at water it comes up on the last land towards itself;
 * sent at its own square it comes up there; with the square taken meanwhile, beside it. */
static int buLook(const Sim *s, const char *map)
{
	const World *w = s->world; int i;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = SU(i); int b = simBurrowed2(s, i);
		if (u->state == UNIT_DEAD) continue;
		if ((u->under || u->dig) && (u->type != 26 || u->state != UNIT_ALIVE || !u->owner)) FL_FAIL("unit %d (type %d, state %d, owner %d) is in the ground", i, u->type, u->state, u->owner);
		if (u->under && u->dig) FL_FAIL("unit %d is under and still going under or coming up (%d)", i, u->dig);
		if (b != (u->dig > 0 || u->wish2 == 3 ? 1 : u->under ? 2 : u->dig < 0 ? 3 : 0)) FL_FAIL("unit %d: burrowed %d", i, b);
		if (u->type != 26 || u->state != UNIT_ALIVE) continue;
		if (w->thing[u->thing].hidden != (u->under != 0)) FL_FAIL("Burrower %d: under %d, hidden %d", i, u->under, w->thing[u->thing].hidden);
		if ((u->amphib == 2) != (u->under != 0)) FL_FAIL("Burrower %d: under %d, goes over anything %d", i, u->under, u->amphib);
		if (u->dig && (u->nx >= 0 || u->swing)) FL_FAIL("Burrower %d moves or strikes while it goes under or comes up", i);
		if ((u->under || u->dig) && (u->selected || u->swing)) FL_FAIL("Burrower %d in the ground is selected or strikes", i);
		if (u->dig) { int f = 22 + ((u->dig > 0 ? u->dig : -u->dig) - 1) / 3; if (w->thing[u->thing].frame != f || f < 22 || f > 26) FL_FAIL("Burrower %d (dig %d) shows frame %d, not %d", i, u->dig, w->thing[u->thing].frame, f); }
		else if (!u->under && w->thing[u->thing].frame >= 22 && w->thing[u->thing].frame <= 26) FL_FAIL("Burrower %d on the ground shows frame %d", i, w->thing[u->thing].frame);
		if (b && simCanBurrow2(s, i)) FL_FAIL("Burrower %d in the ground is offered Burrow", i);
		if (b && simCanUnload2(s, i)) FL_FAIL("Burrower %d in the ground is offered Unload", i);
	}
	for (i = 0; i < s->nUnit; i++) if (SU(i)->state == UNIT_ALIVE && SU(i)->target && (SU(SU(i)->target - 1)->under) && SU(i)->swing) FL_FAIL("unit %d strikes at a Burrower under the ground", i);
	return 0;
}
static int buStep(Sim *s, const char *map, int n) { while (n-- > 0) { simStep(s); if (buLook(s, map)) return -1; } return 0; }
/* One trip: ordered at (tx, ty), expected up on (ex, ey) (ex < 0: anywhere within `near` of tx, ty). 1 done, -1 failed. */
static int buP = -1;                                      /* one of the Burrower's player's that asks to get in */
static int buTrip(Sim *s, const char *map, int B, int R, int q, int tx, int ty, int ex, int ey, int near, int block, int foe)
{
	const World *w = s->world; int T, x0 = SU(B)->sx, y0 = SU(B)->sy, hp = SU(B)->hp, down = 0, up = 0, was, blk = -1;
	if (!simCanBurrow2(s, B) || simOrderBurrow2(s, q == 2 ? 3 : 2, B, tx, ty) != -1 || simOrderBurrow2(s, q, B, -1, ty) != -1 || simOrderBurrow2(s, q, B, tx, w->gh) != -1) FL_FAIL("the Burrower's Burrow: offered %d, or taken from another player or off the map", simCanBurrow2(s, B));
	if (simOrderBurrow2(s, q, B, tx, ty) != 0) FL_FAIL("Burrow at %d,%d is not taken", tx, ty);
	if (ex >= 0 && (SU(B)->digX != ex || SU(B)->digY != ey)) FL_FAIL("Burrow at %d,%d from %d,%d: bound for %d,%d, not %d,%d", tx, ty, x0, y0, SU(B)->digX, SU(B)->digY, ex, ey);
	if (simBurrowed2(s, B) != 1 || SU(B)->dig != 1) FL_FAIL("after the order: burrowed %d, dig %d", simBurrowed2(s, B), SU(B)->dig);
	for (T = 0; T < 60 && SU(B)->dig > 0; T++) {
		was = SU(B)->dig;
		if (simOrderBurrow2(s, q, B, tx, ty) != -1 || simOrderUnload2(s, q, B, x0, y0) != -1) FL_FAIL("a Burrower going under takes Burrow or Unload");
		if (buStep(s, map, 1)) return -1;
		if (SU(B)->sx != x0 || SU(B)->sy != y0) FL_FAIL("the Burrower leaves its square going under");
		if (SU(B)->dig && SU(B)->dig != was + 1) FL_FAIL("going under: %d after %d", SU(B)->dig, was);
		down++;
	}
	if (down != 15 || !SU(B)->under) FL_FAIL("going under took %d steps (15), under %d", down, SU(B)->under);
	if (block) { blk = simAddUnit(s, SU(R)->type, q, tx, ty); if (blk < 0) FL_FAIL("no room for the unit that takes the Burrower's square"); simUnitStance2(s, blk, STANCE2_EVASIVE); }
	for (T = 0; T < 60 * SIM_HZ && SU(B)->under; T++) {
		if (simOrderBurrow2(s, q, B, x0, y0) != -1 || simOrderUnload2(s, q, B, SU(B)->sx, SU(B)->sy) != -1 || (buP >= 0 && SU(buP)->state == UNIT_ALIVE && simOrderBoard(s, q, buP, B) == 0)) FL_FAIL("a Burrower under the ground takes Burrow or Unload, or lets somebody in");
		if (T % 7 == 3) SU(B)->selected = 1;                 /* the test's own hand: selected all the same; gone by the next step */
		if (foe >= 0 && T % 20 == 0) simUnitAttack(s, foe, B);   /* sent at it again and again: never a blow */
		if (buStep(s, map, 1)) return -1;
		if (foe >= 0 && SU(foe)->target == B + 1 && T % 20 > 2) FL_FAIL("unit %d keeps a Burrower under the ground as its target", foe);
		if (SU(B)->hp != hp) FL_FAIL("the Burrower under the ground lost life (%d of %d)", SU(B)->hp, hp);
		if (SU(R)->state != UNIT_ABOARD || SU(R)->aboard != B + 1) FL_FAIL("the rider is not in the Burrower any more");
	}
	if (SU(B)->under) FL_FAIL("the Burrower sent from %d,%d at %d,%d is still under after a minute, at %d,%d (bound for %d,%d)", x0, y0, tx, ty, SU(B)->sx, SU(B)->sy, SU(B)->digX, SU(B)->digY);
	x0 = SU(B)->sx; y0 = SU(B)->sy;
	if (ex >= 0 ? (x0 != ex || y0 != ey) : (abs(x0 - tx) > near || abs(y0 - ty) > near)) FL_FAIL("the Burrower comes up on %d,%d (sent at %d,%d, wanted %d,%d within %d)", x0, y0, tx, ty, ex, ey, near);
	if (w->ground[y0 * w->gw + x0] & (GROUND_WATER | GROUND_FOREST) || w->blocked[y0 * w->gw + x0] || s->occ[y0 * w->gw + x0] != B + 1) FL_FAIL("the Burrower comes up on %d,%d, where it cannot stand", x0, y0);
	if (SU(B)->dig != -15 || simBurrowed2(s, B) != 3) FL_FAIL("coming up starts at %d", SU(B)->dig);
	for (T = 0; T < 60 && SU(B)->dig < 0; T++) {
		was = SU(B)->dig;
		if (simOrderBurrow2(s, q, B, tx, ty) != -1 || simOrderUnload2(s, q, B, x0, y0) != -1) FL_FAIL("a Burrower coming up takes Burrow or Unload");
		if (buStep(s, map, 1)) return -1;
		if (SU(B)->sx != x0 || SU(B)->sy != y0 || SU(B)->dig != was + 1) FL_FAIL("coming up: %d after %d, at %d,%d", SU(B)->dig, was, SU(B)->sx, SU(B)->sy);
		up++;
	}
	if (up != 15 || simBurrowed2(s, B) || !simCanBurrow2(s, B) || !simCanUnload2(s, B) || SU(B)->hp != hp) FL_FAIL("coming up took %d steps (15); burrowed %d, offered Burrow %d, Unload %d", up, simBurrowed2(s, B), simCanBurrow2(s, B), simCanUnload2(s, B));
	if (SU(R)->state != UNIT_ABOARD || SU(R)->sx != x0 || SU(R)->sy != y0) FL_FAIL("the rider after the trip: state %d at %d,%d", SU(R)->state, SU(R)->sx, SU(R)->sy);
	if (blk >= 0) orGone(s, blk);
	return 1;
}
static int burrowCheck(Sim *s, const char *map, int cnt[12])
{
	World *w = s->world; int i, k, x, y, q = 0, p, t, T, n0 = s->nUnit, gx = -1, gy = -1, wx = -1, wy = -1, r, B, R, E, hand = -1, ex, ey;
	if (buLook(s, map)) return -1;
	for (i = 0; i < n0; i++) {
		const Unit *u = SU(i);
		if (u->state != UNIT_ALIVE) continue;
		if (simCanBurrow2(s, i) != (u->type == 26 && u->owner != 0)) FL_FAIL("unit %d (type %d, owner %d): offered Burrow %d", i, u->type, u->owner, simCanBurrow2(s, i));
		if (simOrderBurrow2(s, u->owner == 1 ? 2 : 1, i, u->sx, u->sy) != -1) FL_FAIL("unit %d takes another player's Burrow", i);
		if (u->type != 26 && simOrderBurrow2(s, u->owner, i, u->sx, u->sy) != -1) FL_FAIL("unit %d (type %d) takes Burrow", i, u->type);
		cnt[0] += 2; cnt[1] += u->type == 26;
	}
	for (p = 8; p >= 2 && !q; p--) {                        /* a player nobody plays */
		int used = 0;
		for (i = 0; i < s->nUnit && !used; i++) used = SU(i)->owner == p && SU(i)->state != UNIT_DEAD;
		for (k = 0; k < w->nThing && !used; k++) used = w->thing[k].owner == p && (w->thing[k].kind == THING_BUILDING || w->thing[k].kind == THING_WALL);
		if (!used) q = p;
	}
	if (!q) { cnt[2] = 1; return 0; }
	s->human = 1;
	for (y = 5; y < w->gh - 5 && gx < 0; y++) for (x = 6; x < w->gw - 6 && gx < 0; x++) {   /* open ground, eleven by nine, with nothing and nobody near */
		int ok = 1, dx, dy;
		for (dy = -4; dy <= 4 && ok; dy++) for (dx = -5; dx <= 5 && ok; dx++) ok = flFree(s, x + dx, y + dy) && simItemAt(s, x + dx, y + dy) < 0;
		for (i = 0; i < s->nUnit && ok; i++) {
			int m = SU(i)->owner == 1 ? 11 : 4;
			if (SU(i)->state != UNIT_DEAD && abs(SU(i)->sx - x) <= 5 + m && abs(SU(i)->sy - y) <= 4 + m) ok = 0;
		}
		if (ok) { gx = x; gy = y; }
	}
	if (gx < 0) { cnt[2] = 2; return 0; }
	for (t = 12; t <= 85 && hand < 0; t++) {
		const UnitStats *st = &s->stats[t];
		if (st->cls == 1 && st->speed && st->move == WW2_MOVE_NORMAL && !(st->flags & 0x40000) && st->kind == 9 && st->melee) hand = t;
	}
	if (hand < 0) FL_FAIL("no type that fights by hand");
	B = simAddUnit(s, 26, q, gx - 3, gy); R = simAddUnit(s, hand, q, gx - 3, gy + 1); E = simAddUnit(s, hand, 1, gx, gy + 3);
	if (B < 0 || R < 0 || E < 0) FL_FAIL("no room for the test's units");
	simUnitStance2(s, B, STANCE2_EVASIVE); simUnitStance2(s, E, STANCE2_REACTIVE);
	buP = simAddUnit(s, hand, q, gx + 4, gy + 3);
	if (buP < 0) FL_FAIL("no room for the test's units");
	simUnitStance2(s, buP, STANCE2_EVASIVE);
	if (simOrderBoard(s, q, R, B) != 0) FL_FAIL("the rider's order to get in is not taken");
	for (T = 0; T < 10 * SIM_HZ && SU(R)->state != UNIT_ABOARD; T++) if (buStep(s, map, 1)) return -1;
	if (SU(R)->state != UNIT_ABOARD) FL_FAIL("the rider does not get into the Burrower");
	if (buTrip(s, map, B, R, q, gx + 3, gy, gx + 3, gy, 0, 0, E) < 0) return -1;      /* six squares east, past a unit sent at it */
	cnt[3]++;
	if (buTrip(s, map, B, R, q, gx + 3, gy, gx + 3, gy, 0, 0, -1) < 0) return -1;     /* its own square: down and up again */
	cnt[4]++;
	if (buTrip(s, map, B, R, q, gx - 3, gy - 2, -1, -1, 2, 1, -1) < 0) return -1;     /* the square is taken while it is under: up beside it */
	cnt[5]++;
	for (r = 1; r <= 30 && wx < 0; r++)                     /* the nearest water with water all round it */
		for (y = gy - r; y <= gy + r && wx < 0; y++) for (x = gx - r; x <= gx + r && wx < 0; x++) {
			int ok = 1, dx, dy;
			if (abs(x - gx) != r && abs(y - gy) != r) continue;
			for (dy = -1; dy <= 1 && ok; dy++) for (dx = -1; dx <= 1 && ok; dx++)
				ok = x + dx >= 0 && y + dy >= 0 && x + dx < w->gw && y + dy < w->gh && (w->ground[(y + dy) * w->gw + x + dx] & GROUND_WATER) != 0;
			if (ok) { wx = x; wy = y; }
		}
	if (wx < 0) { cnt[7]++; return 0; }
	ex = wx; ey = wy;                                       /* said again here: back towards itself to the first square a walker's vehicle stands on */
	while ((ex != SU(B)->sx || ey != SU(B)->sy) && (w->blocked[ey * w->gw + ex] || (w->ground[ey * w->gw + ex] & (GROUND_WATER | GROUND_FOREST)))) { ex += (SU(B)->sx > ex) - (SU(B)->sx < ex); ey += (SU(B)->sy > ey) - (SU(B)->sy < ey); }
	if (s->occ[ey * w->gw + ex] && s->occ[ey * w->gw + ex] != B + 1) { cnt[7]++; return 0; }
	for (i = 0; i < s->nUnit; i++) if (SU(i)->state == UNIT_ALIVE && i != B && abs(SU(i)->sx - ex) <= 4 && abs(SU(i)->sy - ey) <= 4) { cnt[7]++; return 0; }   /* somebody there: not tried */
	x = SU(B)->sx; y = SU(B)->sy;
	if (buTrip(s, map, B, R, q, wx, wy, ex, ey, 0, 0, -1) < 0) return -1;             /* at water: up on the last land before it */
	cnt[6]++;
	if (abs(ex - x) > cnt[8]) cnt[8] = abs(ex - x) > abs(ey - y) ? abs(ex - x) : abs(ey - y);
	return 0;
}
/* SWEEP_ANIMALS: Pacify, Tame, Mount and getting off (sim.c, "Pacify, Tame and Mount"). On every
 * map: who is offered which, that every mounted Cavalier of the map has its Cavalier in it, and
 * up to two of them get off and on again. Where a player is free and there is open ground: whom a
 * creature picks and whom it leaves alone, a creature pacified, a Bonca tamed (and the tamer's
 * count), a Bonca mounted, ridden, got off and killed under its rider, and what a Bonca, an
 * Elder Bonca and an Ionic Brakus leave. Every step: each tamer's count is its living animals,
 * each mount has one Cavalier in it. */
#define AN_FAIL FL_FAIL
static int anLook(const Sim *s, const char *map)
{
	int i, j;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = SU(i); int n = 0;
		if (u->state == UNIT_DEAD) continue;
		for (j = 0; j < s->nUnit; j++) if (SU(j)->tamer == i + 1) { n++; if (!SU(j)->owner || (SU(j)->state != UNIT_ALIVE && SU(j)->state != UNIT_ABOARD)) AN_FAIL("unit %d (type %d, owner %d, state %d) counts as tamed by %d", j, SU(j)->type, SU(j)->owner, SU(j)->state, i); }
		if (n != u->tamed) AN_FAIL("unit %d (type %d) has tamed %d by its count, %d live that it tamed", i, u->type, u->tamed, n);
		if (u->tamed && u->tamed > simSkill2(s, u, 0) - 2) AN_FAIL("unit %d (type %d, Animal handling %d) has tamed %d", i, u->type, simSkill2(s, u, 0), u->tamed);
		if (u->state != UNIT_ALIVE) continue;
		if (u->type == WW2_MOUNT) {
			const Unit *r = u->cargo[0] ? SU(u->cargo[0] - 1) : NULL;
			if (simPassengers(u) != 1 || !r || r->type != 19 || r->state != UNIT_ABOARD || r->aboard != i + 1) AN_FAIL("mount %d: %d in it (type %d, state %d)", i, simPassengers(u), r ? r->type : -1, r ? r->state : -1);
			if (r->owner != u->owner) AN_FAIL("mount %d is player %d's, its rider player %d's", i, u->owner, r->owner);
		}
		else if (!simIsVehicle(u->type) && simPassengers(u)) AN_FAIL("unit %d (type %d) has somebody in it", i, u->type);
		if ((u->job == JOB_PACIFY || u->job == JOB_MOUNT) && !u->takeT) AN_FAIL("unit %d: job %d at nobody", i, u->job);
		if (u->tame && simSkill2(s, u, 0) < 3) AN_FAIL("unit %d (type %d, Animal handling %d) is taming", i, u->type, simSkill2(s, u, 0));
	}
	return 0;
}
static int anStep(Sim *s, const char *map, int n) { while (n-- > 0) { simStep(s); if (anLook(s, map)) return -1; } return 0; }
static int anNew(Sim *s, int type, int owner, int x, int y, int stance)
{
	int i = simAddUnit(s, type, owner, x, y);
	if (i >= 0 && stance >= 0) simUnitStance2(s, i, stance);
	return i;
}
static int anItems(const Sim *s, int kind, int x, int y, int lo, int hi)   /* things of a kind within 3 squares worth lo..hi */
{
	const World *w = s->world; int cx, cy, n = 0, t;
	for (cy = y - 3; cy <= y + 3; cy++) for (cx = x - 3; cx <= x + 3; cx++)
		if (cx >= 0 && cy >= 0 && cx < w->gw && cy < w->gh && (t = simItemAt(s, cx, cy)) >= 0 && simItemKind2(s, t) == kind && s->itemAmt[t] >= lo && s->itemAmt[t] <= hi) n++;
	return n;
}
static int animalsCheck(Sim *s, const char *map, int cnt[16])
{
	World *w = s->world; int i, j, k, x, y, q = 0, p, t, T, n0 = s->nUnit, gx = -1, gy = -1, done;
	int H1 = -1, H2 = -1, H3 = -1, N = -1, h, c, n, b, cv, hp0, hp1, agg = 0, want;
	if (anLook(s, map)) return -1;
	for (i = 0; i < n0; i++) {
		const Unit *u = SU(i); int sk, other = u->owner == 1 ? 2 : 1, tg = i ? 0 : 1;
		if (u->state != UNIT_ALIVE) continue;
		sk = simSkill2(s, u, 0);
		if (simCanPacify2(s, i) != (sk > 1)) AN_FAIL("unit %d (type %d, Animal handling %d): offered Pacify %d", i, u->type, sk, simCanPacify2(s, i));
		if (simCanTame2(s, i) != (sk > 2 && u->tamed < sk - 2)) AN_FAIL("unit %d (type %d, Animal handling %d, tamed %d): offered Tame %d", i, u->type, sk, u->tamed, simCanTame2(s, i));
		if (simCanMount2(s, i) != (u->type == 19)) AN_FAIL("unit %d (type %d): offered Mount %d", i, u->type, simCanMount2(s, i));
		if (u->type == WW2_MOUNT && !simCanUnload2(s, i)) AN_FAIL("mount %d is not offered Unload", i);
		if (u->type == WW2_MOUNT && u->wasOwner) AN_FAIL("mount %d of the map was player %d's Bonca", i, u->wasOwner);
		if (u->tamed || u->tamer || u->tame) AN_FAIL("unit %d starts with taming (%d %d %d)", i, u->tamed, u->tamer, u->tame);
		if (simPassengers(u)) {                             /* what carries a rider (a mounted Cavalier) gets into no vehicle (found by the bots: a mount went into a Burrower with its rider) */
			int v;
			for (v = 0; v < n0; v++) if (v != i && SU(v)->state == UNIT_ALIVE && simIsVehicle(SU(v)->type) && simOrderBoard(s, u->owner, i, v) != -1) AN_FAIL("unit %d (type %d, with a rider) takes Board into vehicle %d (type %d)", i, u->type, v, SU(v)->type);
		}
		if (tg < n0 && (simOrderPacify2(s, other, i, tg) != -1 || simOrderTame2(s, other, i, tg) != -1 || simOrderMount2(s, other, i, tg) != -1)) AN_FAIL("unit %d takes another player's order", i);
		if (simOrderPacify2(s, u->owner, i, i) != -1 || simOrderTame2(s, u->owner, i, i) != -1 || simOrderMount2(s, u->owner, i, i) != -1 || simOrderPacify2(s, u->owner, i, -1) != -1 || simOrderMount2(s, u->owner, i, s->nUnit) != -1) AN_FAIL("unit %d takes an order at itself or at nobody", i);
		cnt[0] += 5; cnt[1] += u->type == WW2_MOUNT;
	}
	for (i = 0, done = 0; i < n0 && done < 2; i++) {        /* the map's own mounts: off, and on again */
		Unit *u = SU(i); int r, o, hp;
		if (u->state != UNIT_ALIVE || u->type != WW2_MOUNT || !u->owner || u->nx >= 0) continue;
		r = u->cargo[0] - 1; o = u->owner; hp = u->hp; done++;
		if (simOrderUnload2(s, o, i, u->sx, u->sy) != 0) AN_FAIL("mount %d: its player's Unload is not taken", i);
		for (T = 0; T < 10 * SIM_HZ && SU(r)->state == UNIT_ABOARD && u->state == UNIT_ALIVE; T++) if (anStep(s, map, 1)) return -1;
		if (u->state != UNIT_ALIVE || SU(r)->state == UNIT_DYING || SU(r)->state == UNIT_DEAD) { cnt[2] += 100; continue; }   /* killed meanwhile */
		if (SU(r)->state == UNIT_ABOARD) { cnt[2] += 10000; continue; }   /* no room */
		want = (int)((long)hp * s->stats[0].hp / s->stats[WW2_MOUNT].hp); if (!want) want = 1;
		if (u->type != 0 || u->owner != 0 || simPassengers(u) || w->thing[u->thing].type != 0 || w->thing[u->thing].owner != 0) AN_FAIL("mount %d after its rider got off: type %d, player %d's, %d in it", i, u->type, u->owner, simPassengers(u));
		if (u->hp > want || u->hp < want - 40) AN_FAIL("mount %d had %d life, as a Bonca %d (%d by its share)", i, hp, u->hp, want);
		if (abs(SU(r)->sx - u->sx) > 1 || abs(SU(r)->sy - u->sy) > 1 || SU(r)->owner != o || w->thing[SU(r)->thing].hidden) AN_FAIL("rider %d got off at %d,%d, its Bonca is at %d,%d", r, SU(r)->sx, SU(r)->sy, u->sx, u->sy);
		if (simCanUnload2(s, i) || orHeld(s, u, -1)) AN_FAIL("Bonca %d is offered Unload or holds something", i);
		cnt[2]++;
		if (simOrderMount2(s, o, r, i) != 0) AN_FAIL("rider %d: Mount on its Bonca is not taken", r);
		for (T = 0; T < 20 * SIM_HZ && SU(r)->state == UNIT_ALIVE && u->state == UNIT_ALIVE && u->type == 0; T++) if (anStep(s, map, 1)) return -1;
		if (u->state == UNIT_ALIVE && u->type == WW2_MOUNT) {
			if (u->owner != o || SU(r)->state != UNIT_ABOARD || u->wasOwner) AN_FAIL("mount %d again: player %d's, rider state %d, was %d's", i, u->owner, SU(r)->state, u->wasOwner);
			cnt[3]++;
		}
	}
	for (t = 12; t <= 85; t++) {
		const UnitStats *st = &s->stats[t]; int sk = st->skill[0];
		if (st->cls != 1 || !st->speed || (st->move & WW2_MOVE_FLY) || (st->flags & 0x40000) || t == 19 || t == WW2_MOUNT) continue;
		if (sk == 1 && H1 < 0) H1 = t;
		if (sk == 2 && H2 < 0) H2 = t;
		if (sk == 3 && H3 < 0) H3 = t;
		if (sk < 1 && N < 0 && st->kind == 9 && st->melee && st->move == WW2_MOVE_NORMAL) N = t;
	}
	if (H1 < 0 || H2 < 0 || H3 < 0 || N < 0) AN_FAIL("no types for the test (%d %d %d %d)", H1, H2, H3, N);
	for (p = 8; p >= 2 && !q; p--) {                        /* a player nobody plays */
		int used = 0;
		for (i = 0; i < s->nUnit && !used; i++) used = SU(i)->owner == p && SU(i)->state != UNIT_DEAD;
		for (k = 0; k < w->nThing && !used; k++) used = w->thing[k].owner == p && (w->thing[k].kind == THING_BUILDING || w->thing[k].kind == THING_WALL);
		if (!used) q = p;
	}
	if (!q) { cnt[4] = 1; return 0; }
	s->human = q;                                           /* the test's player is the person: creatures pick only a person's units by themselves */
	for (y = 5; y < w->gh - 5 && gx < 0; y++) for (x = 6; x < w->gw - 6 && gx < 0; x++) {   /* open ground, eleven by nine, with nothing and nobody near */
		int ok = 1, dx, dy;
		for (dy = -4; dy <= 4 && ok; dy++) for (dx = -5; dx <= 5 && ok; dx++) ok = flFree(s, x + dx, y + dy) && simItemAt(s, x + dx, y + dy) < 0;
		for (i = 0; i < s->nUnit && ok; i++) {
			int m = SU(i)->owner ? 12 : 6;                    /* the players' units, who come for the person's, farther off than the creatures, who stand */
			if (SU(i)->state != UNIT_DEAD && abs(SU(i)->sx - x) <= 5 + m && abs(SU(i)->sy - y) <= 4 + m) ok = 0;
		}
		if (ok) { gx = x; gy = y; }
	}
	if (gx < 0) { cnt[4] = 2; return 0; }

	/* whom a creature picks: one without the skill beside it, then one with Animal handling 1 */
	c = anNew(s, 0, 0, gx + 2, gy, -1); n = anNew(s, N, q, gx + 3, gy, STANCE2_REACTIVE);
	if (c < 0 || n < 0) AN_FAIL("no room for the test's units");
	for (T = 0; T < 3 * SIM_HZ; T++) { if (anStep(s, map, 1)) return -1; if (SU(c)->target == n + 1) agg = 1; }
	orGone(s, n); orGone(s, c);
	if (anStep(s, map, 2)) return -1;
	c = anNew(s, 0, 0, gx + 2, gy, -1); h = anNew(s, H1, q, gx + 3, gy, STANCE2_REACTIVE);
	if (simCanPacify2(s, h) || simOrderPacify2(s, q, h, c) != -1 || simOrderTame2(s, q, h, c) != -1 || simOrderMount2(s, q, h, c) != -1) AN_FAIL("type %d (Animal handling 1) may pacify, tame or mount", H1);
	for (T = 0; T < 3 * SIM_HZ; T++) { if (anStep(s, map, 1)) return -1; if (SU(c)->target == h + 1) AN_FAIL("a Bonca picks a unit of type %d, which has Animal handling", H1); }
	if (!agg) AN_FAIL("a Bonca does not pick a unit of type %d beside it, which has no Animal handling", N);
	cnt[5] += agg;
	orGone(s, h); orGone(s, c);
	if (anStep(s, map, 2)) return -1;

	/* Pacify */
	c = anNew(s, 0, 0, gx + 2, gy, -1); h = anNew(s, H2, q, gx - 1, gy, STANCE2_REACTIVE);   /* three squares off: too far to do it from there */
	if (c < 0 || h < 0) AN_FAIL("no room for the test's units");
	for (j = 0; j < s->nUnit; j++)                          /* only at a being */
		if (SU(j)->state == UNIT_ALIVE && s->stats[SU(j)->type].cls != 1) { if (simOrderPacify2(s, q, h, j) != -1) AN_FAIL("Pacify at unit %d of type %d, which is no being, is taken", j, SU(j)->type); cnt[14]++; break; }
	b = anNew(s, 0, 0, gx + 2, gy + 3, -1);                 /* one that dies while the pacifier is on its way */
	if (b < 0 || simOrderPacify2(s, q, h, b) != 0) AN_FAIL("Pacify is not taken");
	if (anStep(s, map, 3)) return -1;
	simHurtUnit(s, b, 30000);
	if (anStep(s, map, SIM_HZ)) return -1;
	if (SU(h)->job) AN_FAIL("the pacifier goes on (job %d) after its creature died", SU(h)->job);
	simUnitMove(s, h, gx - 1, gy);
	for (T = 0; T < 10 * SIM_HZ && !(SU(h)->sx == gx - 1 && SU(h)->sy == gy && SU(h)->nx < 0 && !SU(h)->npath); T++) if (anStep(s, map, 1)) return -1;
	if (simCanTame2(s, h) || simOrderTame2(s, q, h, c) != -1) AN_FAIL("type %d (Animal handling 2) may tame", H2);
	if (SU(c)->stance == STANCE2_EVASIVE) AN_FAIL("a new Bonca is evasive");
	if (simOrderPacify2(s, q, h, c) != 0 || SU(h)->job != JOB_PACIFY) AN_FAIL("Pacify is not taken (type %d)", H2);
	for (T = 0; T < 30 * SIM_HZ && SU(c)->stance != STANCE2_EVASIVE; T++) {
		if (SU(h)->job != JOB_PACIFY) AN_FAIL("the pacifier gave up after %d steps (Bonca at %d,%d, it at %d,%d)", T, SU(c)->sx, SU(c)->sy, SU(h)->sx, SU(h)->sy);
		if (anStep(s, map, 1)) return -1;
	}
	if (SU(c)->stance != STANCE2_EVASIVE) AN_FAIL("a Bonca is not pacified in 30 seconds");
	if (abs(SU(h)->sx - SU(c)->sx) > 1 || abs(SU(h)->sy - SU(c)->sy) > 1 || SU(h)->nx >= 0) AN_FAIL("pacified from %d,%d, the Bonca at %d,%d", SU(h)->sx, SU(h)->sy, SU(c)->sx, SU(c)->sy);
	if (SU(h)->job || SU(c)->target || SU(c)->owner || SU(c)->type != 0) AN_FAIL("after Pacify: job %d, the Bonca's target %d, owner %d", SU(h)->job, SU(c)->target, SU(c)->owner);
	orGone(s, h);
	n = orBeside(s, N, q, SU(c)->sx, SU(c)->sy);
	if (n < 0) AN_FAIL("no room beside the pacified Bonca");
	simUnitStance2(s, n, STANCE2_REACTIVE);
	for (T = 0; T < 3 * SIM_HZ; T++) { if (anStep(s, map, 1)) return -1; if (SU(c)->target) AN_FAIL("a pacified Bonca picks a target"); }
	h = anNew(s, H2, q, gx - 3, gy + 2, STANCE2_REACTIVE);  /* at a being that is no creature: taken, and nothing comes of it */
	if (h < 0 || simOrderPacify2(s, q, h, n) != 0) AN_FAIL("Pacify at a being of type %d is not taken", N);
	for (T = 0; T < 30 * SIM_HZ && SU(h)->job == JOB_PACIFY; T++) if (anStep(s, map, 1)) return -1;
	if (SU(h)->job || SU(n)->stance != STANCE2_REACTIVE) AN_FAIL("Pacify at a unit of type %d: job %d, its stance %d", N, SU(h)->job, SU(n)->stance);
	cnt[6]++;
	orGone(s, h); orGone(s, n); orGone(s, c);
	if (anStep(s, map, 2)) return -1;

	/* Tame */
	h = anNew(s, H3, q, gx - 3, gy, STANCE2_REACTIVE); n = anNew(s, N, q, gx - 4, gy + 3, STANCE2_REACTIVE);
	if (h < 0 || n < 0) AN_FAIL("no room for the test's units");
	j = anNew(s, N, 1, gx + 4, gy - 3, STANCE2_REACTIVE);   /* another player's: not to be tamed */
	if (j < 0 || simOrderTame2(s, q, h, j) != -1) AN_FAIL("Tame at another player's unit is taken");
	orGone(s, j);
	if (!simCanTame2(s, h) || simOrderTame2(s, q, h, n) != -1) AN_FAIL("type %d (Animal handling 3) may not tame, or may tame a player's unit", H3);
	for (k = 0, done = 0; k < 8 && !done; k++) {
		b = anNew(s, 0, 0, gx + 2, gy, -1);
		if (b < 0) AN_FAIL("no room for a Bonca");
		if (simOrderTame2(s, q, h, b) != 0 || SU(h)->tame != b + 1 || SU(h)->target != b + 1) AN_FAIL("Tame is not taken");
		simUnitAttack(s, h, b);                              /* a plain attack after it is no taming */
		if (SU(h)->tame || SU(h)->target != b + 1) AN_FAIL("after Tame, Attack at the same Bonca still tames (%d)", SU(h)->tame);
		if (simOrderTame2(s, q, h, b) != 0) AN_FAIL("Tame is not taken again");
		for (T = 0; T < 120 * SIM_HZ && SU(h)->target == b + 1 && SU(b)->state == UNIT_ALIVE && SU(h)->state == UNIT_ALIVE; T++) {
			if (anStep(s, map, 1)) return -1;
			if (SU(b)->owner && SU(b)->state == UNIT_ALIVE && !(SU(b)->owner == q && SU(b)->tamer == h + 1)) AN_FAIL("the Bonca is player %d's, tamed by %d", SU(b)->owner, SU(b)->tamer - 1);
		}
		if (SU(h)->state != UNIT_ALIVE) AN_FAIL("the tamer died");
		if (SU(b)->state != UNIT_ALIVE) { cnt[8]++; if (SU(h)->tamed) AN_FAIL("the Bonca died and the tamer's count is %d", SU(h)->tamed); if (anStep(s, map, SIM_HZ)) return -1; continue; }
		if (SU(b)->owner != q) AN_FAIL("the tamer stopped (target %d) and the Bonca is player %d's", SU(h)->target, SU(b)->owner);
		if (SU(h)->tamed != 1 || SU(b)->tamer != h + 1 || SU(h)->tame || SU(h)->target || w->thing[SU(b)->thing].owner != q) AN_FAIL("tamed: count %d, tamer %d, still taming %d", SU(h)->tamed, SU(b)->tamer - 1, SU(h)->tame);
		if (simCanTame2(s, h) || simOrderTame2(s, q, h, c = anNew(s, 0, 0, gx + 2, gy + 3, -1)) != -1) AN_FAIL("a tamer with Animal handling 3 and one animal may tame another");
		orGone(s, c);
		for (T = 0; T < 3 * SIM_HZ; T++) { if (anStep(s, map, 1)) return -1; if (SU(b)->target == h + 1 || SU(h)->target == b + 1) AN_FAIL("tamer and tamed fight on"); }
		cv = orBeside(s, 19, q, SU(b)->sx, SU(b)->sy);       /* a Cavalier takes the tamed Bonca and gives it back: the player's all along, and still the tamer's */
		if (cv < 0 || simOrderMount2(s, q, cv, b) != 0) AN_FAIL("Mount on a tamed Bonca is not taken");
		for (T = 0; T < 20 * SIM_HZ && SU(cv)->state == UNIT_ALIVE; T++) if (anStep(s, map, 1)) return -1;
		if (SU(cv)->state != UNIT_ABOARD || SU(b)->type != WW2_MOUNT || SU(b)->owner != q || SU(b)->wasOwner != q || SU(b)->tamer != h + 1 || SU(h)->tamed != 1) AN_FAIL("the tamed Bonca mounted: rider state %d, type %d, player %d's, was %d's, tamer %d", SU(cv)->state, SU(b)->type, SU(b)->owner, SU(b)->wasOwner, SU(b)->tamer - 1);
		if (simOrderUnload2(s, q, b, SU(b)->sx, SU(b)->sy) != 0) AN_FAIL("Unload of the tamed mount is not taken");
		for (T = 0; T < 10 * SIM_HZ && SU(cv)->state == UNIT_ABOARD; T++) if (anStep(s, map, 1)) return -1;
		if (SU(cv)->state != UNIT_ALIVE || SU(b)->type != 0 || SU(b)->owner != q || w->thing[SU(b)->thing].owner != q || SU(b)->wasOwner || SU(b)->tamer != h + 1 || SU(h)->tamed != 1) AN_FAIL("the tamed Bonca after its rider got off: type %d, player %d's, tamer %d, count %d", SU(b)->type, SU(b)->owner, SU(b)->tamer - 1, SU(h)->tamed);
		orGone(s, cv);
		if (simOrderPacify2(s, q, h, b) != 0) AN_FAIL("Pacify at one's own animal is not taken");
		simOrderStop(s, q);
		simHurtUnit(s, b, 30000);
		if (anStep(s, map, 2)) return -1;
		if (SU(h)->tamed || !simCanTame2(s, h)) AN_FAIL("the tamed Bonca died and the tamer's count is %d", SU(h)->tamed);
		done = 1; cnt[7]++;
	}
	if (!done) AN_FAIL("no Bonca tamed in eight tries (%d died of the blows)", cnt[8]);
	orGone(s, h); orGone(s, n);
	if (anStep(s, map, SIM_HZ * 2)) return -1;

	/* Mount, ride, get off, mount again and lose the mount */
	for (y = gy - 4; y <= gy + 4; y++) for (x = gx - 5; x <= gx + 5; x++) if ((t = simItemAt(s, x, y)) >= 0 && simItemKind2(s, t) == ITEM2_TOOLS) AN_FAIL("Work Tools lie on the test's ground");
	cv = anNew(s, 19, q, gx - 3, gy, STANCE2_REACTIVE); n = anNew(s, N, q, gx - 4, gy + 3, STANCE2_REACTIVE); b = anNew(s, 0, 0, gx + 2, gy, -1);
	if (cv < 0 || n < 0 || b < 0) AN_FAIL("no room for the test's units");
	if (simGiveItem2(s, cv, ITEM2_TOOLS, 1) < 0) AN_FAIL("the Cavalier takes no Work Tools");
	simHurtUnit(s, b, 30);
	hp0 = SU(b)->hp;
	if (simOrderMount2(s, q, cv, n) != -1 || simOrderMount2(s, q, n, b) != -1) AN_FAIL("Mount on a unit of type %d, or by one, is taken", N);
	for (k = 0; k < 2; k++) {
		if (simOrderMount2(s, q, cv, b) != 0 || SU(cv)->job != JOB_MOUNT) AN_FAIL("Mount is not taken");
		for (T = 0; T < 30 * SIM_HZ && SU(cv)->state == UNIT_ALIVE; T++) {
			if (SU(cv)->job != JOB_MOUNT) AN_FAIL("the Cavalier gave up after %d steps", T);
			if (SU(b)->type != 0) AN_FAIL("the Bonca is of type %d before its rider is in it", SU(b)->type);
			x = SU(cv)->nx >= 0 ? SU(cv)->nx : SU(cv)->sx; y = SU(cv)->nx >= 0 ? SU(cv)->ny : SU(cv)->sy;   /* where it stands once this step is done */
			if (anStep(s, map, 1)) return -1;
		}
		if (SU(cv)->state != UNIT_ABOARD) AN_FAIL("no mount in 30 seconds");
		if (abs(x - SU(b)->sx) > 1 || abs(y - SU(b)->sy) > 1) AN_FAIL("mounted from %d,%d, the Bonca at %d,%d", x, y, SU(b)->sx, SU(b)->sy);
		want = (int)((long)hp0 * s->stats[WW2_MOUNT].hp / s->stats[0].hp); if (!want) want = 1;
		if (SU(b)->type != WW2_MOUNT || SU(b)->owner != q || SU(b)->wasOwner != 0 || SU(b)->hp != want || w->thing[SU(b)->thing].owner != q || w->thing[SU(b)->thing].type != WW2_MOUNT || !w->thing[SU(cv)->thing].hidden)
			AN_FAIL("mounted: type %d, player %d's, was %d's, life %d (want %d)", SU(b)->type, SU(b)->owner, SU(b)->wasOwner, SU(b)->hp, want);
		if (!k && (orHeld(s, SU(b), ITEM2_TOOLS) + orHeld(s, SU(cv), ITEM2_TOOLS) != 1 || orHeld(s, SU(b), ITEM2_TOOLS) != (s->stats[WW2_MOUNT].carry > 0))) AN_FAIL("the rider's Work Tools: %d on the mount, %d on the rider (the mount carries %d)", orHeld(s, SU(b), ITEM2_TOOLS), orHeld(s, SU(cv), ITEM2_TOOLS), s->stats[WW2_MOUNT].carry);
		if (!simCanUnload2(s, b) || simCanMount2(s, b) || simOrderUnload2(s, q == 2 ? 3 : 2, b, SU(b)->sx, SU(b)->sy) != -1) AN_FAIL("the mount's orders");
		cnt[10]++;
		if (k) { if (orHeld(s, SU(b), -1) || orHeld(s, SU(cv), -1) || anItems(s, ITEM2_TOOLS, gx, gy + 2, 0, 65535) != 1) AN_FAIL("mounted again: the Work Tools are not where they were put down"); break; }
		simUnitMove(s, b, gx, gy + 2);
		for (T = 0; T < 20 * SIM_HZ && !(SU(b)->sx == gx && SU(b)->sy == gy + 2 && SU(b)->nx < 0); T++) if (anStep(s, map, 1)) return -1;
		if (SU(b)->sx != gx || SU(b)->sy != gy + 2) AN_FAIL("the mount does not get to %d,%d (at %d,%d)", gx, gy + 2, SU(b)->sx, SU(b)->sy);
		simHurtUnit(s, b, 20);
		hp1 = SU(b)->hp;
		if (simOrderUnload2(s, q, b, gx, gy + 2) != 0) AN_FAIL("Unload of a mount is not taken");
		for (T = 0; T < 10 * SIM_HZ && SU(cv)->state == UNIT_ABOARD; T++) if (anStep(s, map, 1)) return -1;
		want = (int)((long)hp1 * s->stats[0].hp / s->stats[WW2_MOUNT].hp); if (!want) want = 1;
		if (SU(cv)->state != UNIT_ALIVE || abs(SU(cv)->sx - gx) > 1 || abs(SU(cv)->sy - (gy + 2)) > 1 || SU(cv)->facing != 3 || SU(cv)->owner != q || w->thing[SU(cv)->thing].hidden) AN_FAIL("the rider off: state %d at %d,%d facing %d", SU(cv)->state, SU(cv)->sx, SU(cv)->sy, SU(cv)->facing);
		if (SU(b)->type != 0 || SU(b)->owner != 0 || SU(b)->hp != want || simPassengers(SU(b)) || simCanUnload2(s, b) || orHeld(s, SU(b), -1) || w->thing[SU(b)->thing].owner != 0 || SU(b)->state != UNIT_ALIVE) AN_FAIL("the Bonca after: type %d, player %d's, life %d (want %d), holds %d", SU(b)->type, SU(b)->owner, SU(b)->hp, want, orHeld(s, SU(b), -1));
		if (orHeld(s, SU(cv), ITEM2_TOOLS) + anItems(s, ITEM2_TOOLS, gx, gy + 2, 0, 65535) != 1 || (s->stats[WW2_MOUNT].carry > 0 && orHeld(s, SU(cv), ITEM2_TOOLS))) AN_FAIL("the Work Tools after getting off: %d on the rider, %d on the ground", orHeld(s, SU(cv), ITEM2_TOOLS), anItems(s, ITEM2_TOOLS, gx, gy + 2, 0, 65535));
		cnt[11]++;
		hp0 = SU(b)->hp;
	}
	x = SU(b)->sx; y = SU(b)->sy;
	t = anItems(s, ITEM2_SUPPLIES, x, y, 0, 65535) + anItems(s, ITEM2_RESOURCES, x, y, 0, 65535);
	simHurtUnit(s, b, 30000);                               /* the mount is killed: its rider is on foot */
	if (anStep(s, map, 2)) return -1;
	if (SU(b)->state == UNIT_ALIVE || SU(cv)->state != UNIT_ALIVE || abs(SU(cv)->sx - x) > 2 || abs(SU(cv)->sy - y) > 2 || SU(cv)->aboard || w->thing[SU(cv)->thing].hidden) AN_FAIL("the mount killed: its state %d, the rider's %d at %d,%d (mount at %d,%d)", SU(b)->state, SU(cv)->state, SU(cv)->sx, SU(cv)->sy, x, y);
	if (anItems(s, ITEM2_SUPPLIES, x, y, 0, 65535) + anItems(s, ITEM2_RESOURCES, x, y, 0, 65535) != t) AN_FAIL("a killed mount leaves Supplies or Resources");
	cnt[12]++;
	orGone(s, cv); orGone(s, n);
	if (anStep(s, map, SIM_HZ * 2)) return -1;

	/* another player's Bonca: the rider's while it is ridden, and that player's again after */
	cv = anNew(s, 19, q, gx - 3, gy + 3, STANCE2_REACTIVE);
	b = cv >= 0 ? orBeside(s, 0, 1, gx - 3, gy + 3) : -1;
	if (cv < 0 || b < 0 || simOrderMount2(s, q, cv, b) != 0) AN_FAIL("Mount on another player's Bonca is not taken");
	for (T = 0; T < 20 * SIM_HZ && SU(cv)->state == UNIT_ALIVE && SU(b)->state == UNIT_ALIVE; T++) if (anStep(s, map, 1)) return -1;
	if (SU(cv)->state != UNIT_ABOARD || SU(b)->owner != q || SU(b)->wasOwner != 1 || w->thing[SU(b)->thing].owner != q) AN_FAIL("player 1's Bonca mounted: rider state %d, player %d's, was %d's", SU(cv)->state, SU(b)->owner, SU(b)->wasOwner);
	if (simOrderUnload2(s, q, b, SU(b)->sx, SU(b)->sy) != 0) AN_FAIL("Unload is not taken");
	for (T = 0; T < 10 * SIM_HZ && SU(cv)->state == UNIT_ABOARD; T++) if (anStep(s, map, 1)) return -1;
	if (SU(cv)->state != UNIT_ALIVE || SU(b)->type != 0 || SU(b)->owner != 1 || w->thing[SU(b)->thing].owner != 1 || SU(b)->wasOwner) AN_FAIL("player 1's Bonca after: type %d, player %d's", SU(b)->type, SU(b)->owner);
	cnt[15]++;
	orGone(s, cv); orGone(s, b);
	if (anStep(s, map, 2)) return -1;

	/* what they leave */
	for (k = 0; k < 3; k++) {
		static const uint8_t type[3] = { 0, 2, 10 };
		int kind = k == 2 ? ITEM2_RESOURCES : ITEM2_SUPPLIES, lo = k == 2 ? 600 : 400, hi = k == 2 ? 999 : 599, had, all;
		b = anNew(s, type[k], 0, gx - 2 + 2 * k, gy - 2, -1);
		if (b < 0) AN_FAIL("no room for a creature of type %d", type[k]);
		x = SU(b)->sx; y = SU(b)->sy;
		had = anItems(s, kind, x, y, lo, hi); all = anItems(s, kind, x, y, 0, 65535);
		simHurtUnit(s, b, 30000);
		if (anStep(s, map, 2)) return -1;
		want = k == 2 || s->food;
		if (anItems(s, kind, x, y, lo, hi) - had != want || anItems(s, kind, x, y, 0, 65535) - all != want) AN_FAIL("a dead creature of type %d (Use Food %d) leaves %d things of kind %d worth %d-%d, %d of any worth", type[k], s->food, anItems(s, kind, x, y, lo, hi) - had, kind, lo, hi, anItems(s, kind, x, y, 0, 65535) - all);
		cnt[13] += want;
	}
	return 0;
}

/* SWEEP_FLY: Fly, Land and Unload (sim.c, "Fly, Land and Unload"). As the map starts every unit
 * is in the air exactly when it is a flier the map has there, and is offered Fly, Land and Unload
 * by the rule. Through everything that follows each unit is watched every step: nothing that
 * does not fly is in the air, what is in the air goes over anything, nothing moves while it
 * takes off or lands, a flier that walks never strikes from the air and one that only flies
 * never from the ground, nobody's vehicle is down, and every vehicle and flier shows the picture
 * the game's two routines give its state. Then, with a player nobody plays, on open ground: a
 * Viper asked to go takes off first (five frames of three steps, on its square), stays up where
 * it gets to, is let go by every attacker whose kind of attack is above 7 and kept by the rest,
 * lands by order and nowhere over water; two riders get in and are put out by Unload in front
 * of it and on clockwise, which leaves it nobody's; one takes it again, nobody gets into it in
 * the air, and Unload far off sends it there first and brings it down; over a lake nobody gets
 * out. A Jump Troop walks until it is told to fly, stays up until it has something to attack
 * and comes down before it strikes, a unit or a building, from over a lake too once it has
 * gone closer, and is offered no resources over a store; a Bio-Droid stays up until its target
 * is in reach, lands where it is though told to go while it comes down, and is on the ground
 * once it is in a vehicle; a satellite never lands. The saved game is read back with a Viper
 * half way up. */
static int flLook(const Sim *s, const char *map, int i)   /* the picture, said again here (0x49bad0, 0x428670) */
{
	const Unit *u = &s->unit[i]; const Thing *t = &s->world->thing[u->thing];
	int n = t->set ? (int)t->set->count : 0, dir = u->facing > 4 ? 8 - u->facing : u->facing, f = t->frame, lo, hi;
	int k = u->lift > 0 ? (u->lift - 1) / 3 : u->lift < 0 ? (-u->lift - 1) / 3 : 0;
	if (!u->animates || !n || u->state != UNIT_ALIVE) return 0;
	if (f >= n) FL_FAIL("unit %d (type %d): frame %d of %d", i, u->type, f, n);
	if (simIsVehicle(u->type)) {
		if (u->type == 26) dir = 0;
		if (!u->owner && n > 21) lo = hi = 21;
		else if (u->lift && n >= 37) lo = hi = 32 + k;
		else if (u->swing) { lo = 10 + dir * 2; hi = lo + 1; }
		else if (u->air && n >= 32) { lo = 22 + dir * 2; hi = lo + 1; }
		else { if (simFlies2(s, u->type) && dir < 3) dir = 3; lo = dir * 2; hi = lo + (u->nx >= 0); }
		if (f < lo || f > hi) FL_FAIL("vehicle %d (type %d, owner %d, facing %d, in the air %d, lift %d, swing %d, %d frames): frame %d, not %d-%d", i, u->type, u->owner, u->facing, u->air, u->lift, u->swing, n, f, lo, hi);
		if (t->mirror != (u->facing > 4 && lo != 21 && !(u->lift && n >= 37))) FL_FAIL("vehicle %d (type %d) facing %d: mirrored %d", i, u->type, u->facing, t->mirror);
		return 0;
	}
	if (!simFlies2(s, u->type)) return 0;
	if (u->type == 84 || u->type == 85) {
		if (n < 50) return 0;
		if (u->lift) lo = hi = 45 + k; else if (!u->air) lo = hi = 44; else { lo = dir * 4; hi = lo + 1; }
	} else if (n < 59 || u->swing) return 0;
	else if (u->lift) lo = hi = 54 + k;
	else if (u->air) { lo = 44 + dir * 2; hi = lo + 1; }
	else { lo = 0; hi = 43; }
	if (f < lo || f > hi) FL_FAIL("flier %d (type %d, facing %d, in the air %d, lift %d): frame %d, not %d-%d", i, u->type, u->facing, u->air, u->lift, f, lo, hi);
	return 0;
}
static int flStep(Sim *s, const char *map, int n)         /* n steps, everybody watched */
{
	int T, i;
	for (T = 0; T < n; T++) {
		simStep(s);
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = SU(i); int fl = simFlies2(s, u->type), only = fl && s->stats[u->type].move == WW2_MOVE_FLY;
			if (u->state == UNIT_ABOARD && (u->air || u->lift)) FL_FAIL("unit %d (type %d) is in a vehicle and in the air", i, u->type);
			if (u->state != UNIT_ALIVE) continue;
			if ((u->air || u->lift) && !fl) FL_FAIL("unit %d (type %d) does not fly and is in the air (%d, lift %d)", i, u->type, u->air, u->lift);
			if (u->air && u->lift) FL_FAIL("unit %d (type %d) is up and still taking off or landing (%d)", i, u->type, u->lift);
			if (u->air && u->amphib != 2) FL_FAIL("unit %d (type %d) in the air does not go over anything (%d)", i, u->type, u->amphib);
			if (fl && !only && !u->air && (u->amphib == 2) != (u->lift > 0)) FL_FAIL("unit %d (type %d) walks, is down (taking off %d), and goes over anything %d (only while it takes off)", i, u->type, u->lift, u->amphib);
			if (u->lift && u->nx >= 0) FL_FAIL("unit %d (type %d) moves while it takes off or lands", i, u->type);
			if (u->lift > 15 || u->lift < -15) FL_FAIL("unit %d: lift %d", i, u->lift);
			if (u->swing && fl && !only && u->air) FL_FAIL("unit %d (type %d) walks, and strikes from the air", i, u->type);
			if (u->swing && only && !u->air && (u->owner || !simIsVehicle(u->type))) FL_FAIL("unit %d (type %d) only flies, and strikes from the ground", i, u->type);
			if (simIsVehicle(u->type) && !u->owner && (u->air || u->lift)) FL_FAIL("vehicle %d (type %d) is nobody's and in the air", i, u->type);
			if (u->target && SU(u->target - 1)->air && s->stats[u->type].kind > 7 && u->swing == 1) FL_FAIL("unit %d (type %d, attack of kind %d) starts a blow at what is in the air", i, u->type, s->stats[u->type].kind);
			if (flLook(s, map, i)) return -1;
		}
	}
	return 0;
}
static int flGo(Sim *s, const char *map, int u, int x, int y, int secs)   /* until u stands on x, y; 1 it got there, 0 not, -1 failed */
{
	int T;
	for (T = 0; T < secs * SIM_HZ; T++) {
		if (SU(u)->state != UNIT_ALIVE) return 0;
		if (SU(u)->sx == x && SU(u)->sy == y && SU(u)->nx < 0 && !SU(u)->lift) return 1;
		if (flStep(s, map, 1)) return -1;
	}
	return 0;
}
static int flyCheck(Sim *s, const char *map, int cnt[16])
{
	static const int8_t ddx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, ddy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
	World *w = s->world; int i, k, x, y, q = 0, p, t, T, n0 = s->nUnit, gx = -1, gy = -1, wx = -1, wy = -1, r;
	int V, R[2], J, E, F, B, W2, hand = -1, shooter = -1, up, down, hp;
	for (i = 0; i < n0; i++) {
		const Unit *u = SU(i); const UnitStats *st = &s->stats[u->type]; const Thing *th = &w->thing[u->thing];
		int fl = (st->move & WW2_MOVE_FLY) && u->type != 28 && u->type != 29, only = fl && st->move == WW2_MOVE_FLY;
		if (simFlies2(s, u->type) != fl) FL_FAIL("type %d (moves %d): flies %d", u->type, st->move, simFlies2(s, u->type));
		if (u->air != (fl && th->air)) FL_FAIL("unit %d (type %d): in the air %d, the map says %d", i, u->type, u->air, th->air);
		if (th->air && !(st->move & WW2_MOVE_FLY)) FL_FAIL("unit %d (type %d, moves %d): the map has it in the air", i, u->type, st->move);
		if (th->face < 1 || th->face > 8 || (u->state == UNIT_ALIVE && u->facing != th->face - 1)) FL_FAIL("unit %d (type %d): facing %d, the map's %d", i, u->type, u->facing, th->face - 1);
		if (th->face - 1 != (u->type == 59 ? 3 : 4)) FL_FAIL("unit %d (type %d): the map has it facing %d (every shipped map: 4, a Viper 3)", i, u->type, th->face - 1);
		if (u->state != UNIT_ALIVE) continue;
		if (simCanFly2(s, i) != (fl && !u->air)) FL_FAIL("unit %d (type %d, in the air %d): offered Fly %d", i, u->type, u->air, simCanFly2(s, i));
		if (simCanLand2(s, i) && (!u->air || u->type == 84 || u->type == 85)) FL_FAIL("unit %d (type %d, in the air %d): offered Land", i, u->type, u->air);
		if (simGrounded2(s, i) != (only && !u->air)) FL_FAIL("unit %d (type %d): grounded %d", i, u->type, simGrounded2(s, i));
		if (simCanUnload2(s, i) != ((simIsVehicle(u->type) || u->type == WW2_MOUNT) && simPassengers(u) > 0)) FL_FAIL("unit %d (type %d, %d aboard): offered Unload %d", i, u->type, simPassengers(u), simCanUnload2(s, i));
		if (simOrderFly2(s, u->owner == 1 ? 2 : 1, i) != -1 || simOrderLand2(s, u->owner == 1 ? 2 : 1, i) != -1 || simOrderUnload2(s, u->owner == 1 ? 2 : 1, i, u->sx, u->sy) != -1) FL_FAIL("unit %d takes another player's order", i);
		cnt[0] += 4; cnt[1] += fl; cnt[2] += u->air;
	}
	for (t = 0; t < 104; t++) {
		int mv = s->stats[t].move;
		if (simFlies2(s, t) != ((mv & WW2_MOVE_FLY) && t != 28 && t != 29)) FL_FAIL("type %d (moves %d): flies %d", t, mv, simFlies2(s, t));
	}
	{                                                       /* what the shipped maps have in the air, counted in the files themselves */
		static const uint8_t slot[10] = { 9, 16, 19, 20, 33, 35, 40, 44, 46, 47 }, n[10] = { 3, 1, 5, 3, 2, 3, 1, 1, 2, 2 };
		int want = 0, lv = strstr(map, "LEVELS.DAT:") ? atoi(strrchr(map, ':') + 1) : -1;
		for (k = 0; k < 10; k++) if (lv == slot[k]) want = n[k];
		if (cnt[2] != want) FL_FAIL("%d units in the air as the map starts, the file has %d", cnt[2], want);
	}
	if (flStep(s, map, 2)) return -1;
	for (p = 8; p >= 2 && !q; p--) {                        /* a player nobody plays */
		int used = 0;
		for (i = 0; i < s->nUnit && !used; i++) used = SU(i)->owner == p && SU(i)->state != UNIT_DEAD;
		for (k = 0; k < w->nThing && !used; k++) used = w->thing[k].owner == p && (w->thing[k].kind == THING_BUILDING || w->thing[k].kind == THING_WALL);
		if (!used) q = p;
	}
	if (!q) { cnt[3]++; return 0; }
	s->human = 1;
	for (y = 5; y < w->gh - 5 && gx < 0; y++) for (x = 6; x < w->gw - 6 && gx < 0; x++) {   /* open ground, eleven by nine, with nothing and nobody near */
		int ok = 1, dx, dy;
		for (dy = -4; dy <= 4 && ok; dy++) for (dx = -5; dx <= 5 && ok; dx++) ok = flFree(s, x + dx, y + dy) && simItemAt(s, x + dx, y + dy) < 0;
		for (i = 0; i < s->nUnit && ok; i++) {              /* player 1's (the person's, who fight on their own) farther off than the others, who stand */
			int m = SU(i)->owner == 1 ? 11 : 4;
			if (SU(i)->state != UNIT_DEAD && abs(SU(i)->sx - x) <= 5 + m && abs(SU(i)->sy - y) <= 4 + m) ok = 0;
		}
		if (ok) { gx = x; gy = y; }
	}
	if (gx < 0) { cnt[4]++; return 0; }
	for (r = 1; r <= 40 && wx < 0; r++)                     /* the nearest water with water all round it */
		for (y = gy - r; y <= gy + r && wx < 0; y++) for (x = gx - r; x <= gx + r && wx < 0; x++) {
			int ok = 1, dx, dy;
			if (abs(x - gx) != r && abs(y - gy) != r) continue;
			for (dy = -1; dy <= 1 && ok; dy++) for (dx = -1; dx <= 1 && ok; dx++)
				ok = x + dx >= 0 && y + dy >= 0 && x + dx < w->gw && y + dy < w->gh && (w->ground[(y + dy) * w->gw + x + dx] & GROUND_WATER) && !w->blocked[(y + dy) * w->gw + x + dx] && !s->occ[(y + dy) * w->gw + x + dx];
			for (k = 0; k < w->nThing && ok; k++) if (w->thing[k].kind != THING_GONE && abs(w->thing[k].x / WORLD_SQ - x) <= 1 && abs(w->thing[k].y / WORLD_SQ - y) <= 1) ok = 0;
			if (ok) { wx = x; wy = y; }
		}
	for (t = 12; t <= 85; t++) {
		const UnitStats *st = &s->stats[t];
		if (st->cls != 1 || !st->speed || st->move != WW2_MOVE_NORMAL || (st->flags & 0x40000)) continue;
		if (hand < 0 && st->kind == 9 && st->melee) hand = t;
		if (shooter < 0 && st->kind <= 7 && st->ranged && st->range >= 4) shooter = t;
	}
	if (hand < 0 || shooter < 0) FL_FAIL("no type that fights by hand (%d) or shoots (%d)", hand, shooter);
	s->human = 1;

	/* ---- one that only flies: a Viper */
	if ((V = simAddUnit(s, 59, q, gx, gy)) < 0) FL_FAIL("no Viper on %d,%d", gx, gy);
	SU(V)->stance = STANCE2_EVASIVE;
	if (!SU(V)->animates) FL_FAIL("a new Viper's picture stands still");
	if (SU(V)->air || !simGrounded2(s, V) || !simCanFly2(s, V) || simCanLand2(s, V) || simCanUnload2(s, V) || SU(V)->amphib != 2)
		FL_FAIL("a new Viper: in the air %d, grounded %d, Fly %d, Land %d, Unload %d", SU(V)->air, simGrounded2(s, V), simCanFly2(s, V), simCanLand2(s, V), simCanUnload2(s, V));
	if (simOrderLand2(s, q, V) != -1 || simOrderUnload2(s, q, V, gx + 1, gy) != -1) FL_FAIL("a Viper on the ground with nobody in it takes Land or Unload");
	simUnitMove(s, V, gx + 3, gy);
	for (T = 0, up = 0; T < 3 * SIM_HZ && !SU(V)->air; T++) {
		int was = SU(V)->lift;
		if (flStep(s, map, 1)) return -1;
		if (SU(V)->air) break;
		if (SU(V)->sx != gx || SU(V)->sy != gy || SU(V)->nx >= 0) FL_FAIL("the Viper leaves %d,%d on the ground", gx, gy);
		if (SU(V)->lift != was + 1) FL_FAIL("the Viper taking off: %d after %d", SU(V)->lift, was);
		if (SU(V)->facing != 3) FL_FAIL("the Viper taking off faces %d, not 3", SU(V)->facing);
		if (simCanFly2(s, V) || simCanLand2(s, V) || simOrderFly2(s, q, V) != -1 || simOrderLand2(s, q, V) != -1 || SU(V)->lift != was + 1) FL_FAIL("the Viper taking off is offered Fly or Land");
		up++;
	}
	if (!SU(V)->air || up != 15) FL_FAIL("the Viper asked to go: in the air %d after %d steps of taking off (15: five frames of three)", SU(V)->air, up);
	if ((r = flGo(s, map, V, gx + 3, gy, 10)) < 0) return -1;
	if (!r) FL_FAIL("the Viper does not get to %d,%d (at %d,%d)", gx + 3, gy, SU(V)->sx, SU(V)->sy);
	if (flStep(s, map, 2 * SIM_HZ)) return -1;
	if (!SU(V)->air || SU(V)->sx != gx + 3 || SU(V)->sy != gy || !simCanLand2(s, V) || simCanFly2(s, V) || simGrounded2(s, V)) FL_FAIL("the Viper where it went: in the air %d, Land %d, Fly %d", SU(V)->air, simCanLand2(s, V), simCanFly2(s, V));
	cnt[5]++;

	/* ---- who reaches it up there: the attacks of kinds 0-7 */
	(void)hand; (void)shooter; (void)F; hp = SU(V)->hp;
	for (k = 0; k <= 12; k++) {
		int ty = -1;
		for (t = 12; t <= 85 && ty < 0; t++) {
			const UnitStats *st = &s->stats[t];
			if (st->cls == 1 && st->speed && st->kind == k && (st->melee || st->ranged) && !(st->move & (WW2_MOVE_FLY | WW2_MOVE_WATER | WW2_MOVE_BURROW))) ty = t;
		}
		if (ty < 0) continue;
		if ((E = simAddUnit(s, ty, 0, gx + 3, gy + 3)) < 0) FL_FAIL("no room for an attacker");
		SU(E)->stance = STANCE2_EVASIVE;
		simUnitAttack(s, E, V);
		if (SU(E)->target != V + 1) { orGone(s, E); continue; }
		if (flStep(s, map, SIM_HZ / 2)) return -1;
		if ((SU(E)->target == V + 1) != (k <= 7)) FL_FAIL("type %d (attack of kind %d) sent at the Viper in the air: target %d", ty, k, SU(E)->target);
		if (k > 7 && (SU(V)->hp != hp || SU(E)->sx != gx + 3 || SU(E)->sy != gy + 3 || SU(E)->swing)) FL_FAIL("type %d (attack of kind %d) and the Viper in the air: it went for it", ty, k);
		cnt[6] += k <= 7 ? 1 : 100;
		orGone(s, E); SU(V)->hp = (uint16_t)hp; SU(V)->target = 0; SU(V)->swing = 0; SU(V)->npath = 0; SU(V)->cool = 0;
	}
	simUnitMove(s, V, gx + 3, gy);                          /* back, if a shot made it give way */
	if ((r = flGo(s, map, V, gx + 3, gy, 10)) < 0) return -1;
	if (!r || !SU(V)->air) FL_FAIL("the Viper after the attackers: at %d,%d, in the air %d", SU(V)->sx, SU(V)->sy, SU(V)->air);

	/* ---- Land */
	if (simOrderLand2(s, q, V)) FL_FAIL("the Viper over open ground may not land");
	if (SU(V)->air || SU(V)->lift != -15 || SU(V)->facing != 3) FL_FAIL("the Viper told to land: in the air %d, lift %d, facing %d", SU(V)->air, SU(V)->lift, SU(V)->facing);
	for (T = 0, down = 0; T < 3 * SIM_HZ && SU(V)->lift; T++) {
		int was = SU(V)->lift;
		if (flStep(s, map, 1)) return -1;
		if (SU(V)->lift != was + 1 || SU(V)->air || SU(V)->sx != gx + 3 || SU(V)->sy != gy) FL_FAIL("the Viper landing: lift %d after %d, in the air %d", SU(V)->lift, was, SU(V)->air);
		if (SU(V)->lift && (simCanFly2(s, V) || simCanLand2(s, V) || simOrderFly2(s, q, V) != -1 || simOrderLand2(s, q, V) != -1 || SU(V)->lift != was + 1)) FL_FAIL("the Viper landing is offered Fly or Land");
		down++;
	}
	if (down != 15 || !simCanFly2(s, V) || !simGrounded2(s, V) || simCanLand2(s, V)) FL_FAIL("the Viper landed in %d steps: Fly %d, Land %d", down, simCanFly2(s, V), simCanLand2(s, V));
	cnt[7]++;

	/* ---- over water it stays up */
	if (wx >= 0) {
		simUnitMove(s, V, wx, wy);
		for (T = 0, k = 0; T < 60 * SIM_HZ && !k; T++) {       /* told to land as it goes out over the water: it does not */
			const Unit *v = SU(V);
			if (v->air && v->nx >= 0 && (w->ground[v->ny * w->gw + v->nx] & GROUND_WATER) && simCanLand2(s, V)) k = 1;
			else if (v->sx == wx && v->sy == wy && v->nx < 0 && !v->lift) break;
			else if (flStep(s, map, 1)) return -1;
		}
		if (k) {
			x = SU(V)->nx; y = SU(V)->ny;
			if (simOrderLand2(s, q, V)) FL_FAIL("Land over the last square of land is refused");
			if (flStep(s, map, SIM_HZ)) return -1;
			if (!SU(V)->air || SU(V)->lift || SU(V)->sx != x || SU(V)->sy != y) FL_FAIL("the Viper told to land as it goes out over water at %d,%d: at %d,%d, in the air %d, lift %d", x, y, SU(V)->sx, SU(V)->sy, SU(V)->air, SU(V)->lift);
			cnt[9] += 100;
			simUnitMove(s, V, wx, wy);
		}
		if ((r = flGo(s, map, V, wx, wy, 60)) < 0) return -1;
		if (!r) cnt[9]++;
		else {
			if (!SU(V)->air || simCanLand2(s, V) || simOrderLand2(s, q, V) != -1) FL_FAIL("the Viper over water at %d,%d: in the air %d, Land %d", wx, wy, SU(V)->air, simCanLand2(s, V));
			if (flStep(s, map, SIM_HZ)) return -1;
			if (!SU(V)->air || SU(V)->lift) FL_FAIL("the Viper over water comes down");
			cnt[8]++;
		}
		simUnitMove(s, V, gx, gy);
		if ((r = flGo(s, map, V, gx, gy, 60)) < 0) return -1;
		if (!r) FL_FAIL("the Viper does not get back to %d,%d (at %d,%d)", gx, gy, SU(V)->sx, SU(V)->sy);
	} else {
		if (simOrderFly2(s, q, V)) FL_FAIL("the Viper on the ground may not fly");
		if (flStep(s, map, 16)) return -1;
		simUnitMove(s, V, gx, gy);
		if ((r = flGo(s, map, V, gx, gy, 20)) < 0) return -1;
		if (!r) FL_FAIL("the Viper does not get back to %d,%d", gx, gy);
	}
	if (simOrderLand2(s, q, V) || flStep(s, map, 16) || SU(V)->air || SU(V)->lift) FL_FAIL("the Viper back at %d,%d does not land", gx, gy);

	/* ---- riders in, and out by Unload */
	for (k = 0; k < 2; k++) {
		if ((R[k] = simAddUnit(s, hand, q, gx - 1 + 2 * k, gy + 1)) < 0) FL_FAIL("no room for a rider");
		SU(R[k])->stance = STANCE2_EVASIVE;
		if (simOrderBoard(s, q, R[k], V)) FL_FAIL("a unit of type %d may not get into its player's Viper", hand);
	}
	if (flStep(s, map, SIM_HZ)) return -1;
	if (SU(R[0])->state != UNIT_ABOARD || SU(R[1])->state != UNIT_ABOARD || simPassengers(SU(V)) != 2 || !simCanUnload2(s, V)) FL_FAIL("two riders next to the Viper: %d aboard, Unload %d", simPassengers(SU(V)), simCanUnload2(s, V));
	if (simOrderUnload2(s, q, V, gx + 1, gy) || simOrderUnload2(s, q, V, -1, 0) != -1 || simOrderUnload2(s, q, V, 0, w->gh) != -1) FL_FAIL("Unload next to the Viper is refused, or one off the map taken");
	if (flStep(s, map, 2)) return -1;
	if (SU(V)->facing != 2) FL_FAIL("the Viper told to unload to the east faces %d", SU(V)->facing);
	for (k = 0; k < 2; k++) {
		const Unit *u = SU(R[k]); int ex = gx + 1, ey = gy + k;
		if (u->state != UNIT_ALIVE || u->sx != ex || u->sy != ey || u->aboard || s->occ[ey * w->gw + ex] != R[k] + 1 || w->thing[u->thing].hidden || u->x != (ex * WORLD_SQ) << 8 || u->y != (ey * WORLD_SQ) << 8 || u->air || u->amphib)
			FL_FAIL("rider %d out of the Viper: state %d at %d,%d, not %d,%d (in front, then on clockwise)", k, u->state, u->sx, u->sy, ex, ey);
	}
	if (SU(V)->owner || w->thing[SU(V)->thing].owner || SU(V)->air || simPassengers(SU(V)) || simCanUnload2(s, V) || SU(V)->job != JOB_NONE || SU(V)->selected) FL_FAIL("the Viper emptied: owner %d, in the air %d, %d aboard", SU(V)->owner, SU(V)->air, simPassengers(SU(V)));
	if (simOrderFly2(s, q, V) != -1) FL_FAIL("nobody's Viper takes an order");
	simUnitMove(s, V, gx + 2, gy - 2);
	if (flStep(s, map, SIM_HZ)) return -1;
	if (SU(V)->sx != gx || SU(V)->sy != gy || SU(V)->air || SU(V)->lift) FL_FAIL("nobody's Viper goes somewhere");
	cnt[10]++;

	/* ---- taken again; not in the air; Unload far off */
	if (simOrderBoard(s, q, R[0], V) || flStep(s, map, 3 * SIM_HZ)) FL_FAIL("a unit may not get into nobody's Viper");
	if (SU(R[0])->state != UNIT_ABOARD || SU(V)->owner != q || w->thing[SU(V)->thing].owner != q) FL_FAIL("a unit into nobody's Viper: state %d, the Viper's owner %d", SU(R[0])->state, SU(V)->owner);
	if (simOrderBoard(s, q, R[1], V)) FL_FAIL("the second rider may not get into the Viper on the ground");
	if (simOrderFly2(s, q, V) || SU(V)->lift != 1) FL_FAIL("the Viper with a rider does not take off");
	if (simOrderBoard(s, q, R[1], V) != -1) FL_FAIL("a unit is let into the Viper as it takes off");
	if (flStep(s, map, 16) || !SU(V)->air) FL_FAIL("the Viper with a rider is not up");
	if (SU(R[1])->state != UNIT_ALIVE || SU(R[1])->job == JOB_BOARD || simPassengers(SU(V)) != 1) FL_FAIL("a unit told to get in as the Viper takes off: state %d, job %d", SU(R[1])->state, SU(R[1])->job);
	if (simOrderBoard(s, q, R[1], V) != -1) FL_FAIL("a unit is let into the Viper in the air");
	if (simOrderUnload2(s, q, V, gx - 3, gy - 2)) FL_FAIL("Unload far off is refused");
	for (T = 0; T < 15 * SIM_HZ && simPassengers(SU(V)); T++) {
		if (flStep(s, map, 1)) return -1;
		if (simPassengers(SU(V)) && (SU(V)->owner != q || !SU(V)->air)) FL_FAIL("the Viper on its way to unload: owner %d, in the air %d", SU(V)->owner, SU(V)->air);
		if (simPassengers(SU(V)) && (SU(R[0])->x != SU(V)->x || SU(R[0])->y != SU(V)->y)) FL_FAIL("the rider is not where the Viper is");
	}
	{
		const Unit *v = SU(V), *u = SU(R[0]); int ex = v->sx + ddx[v->facing & 7], ey = v->sy + ddy[v->facing & 7];
		if (simPassengers(v) || v->sx != gx - 3 || v->sy != gy - 2 || v->owner || v->air || v->lift) FL_FAIL("the Viper sent to unload at %d,%d: at %d,%d, %d aboard, owner %d, in the air %d", gx - 3, gy - 2, v->sx, v->sy, simPassengers(v), v->owner, v->air);
		if (u->state != UNIT_ALIVE || u->sx != ex || u->sy != ey) FL_FAIL("the rider out of the Viper facing %d: at %d,%d, not %d,%d", v->facing, u->sx, u->sy, ex, ey);
	}
	cnt[11]++;

	/* ---- over a lake nobody gets out */
	if (wx >= 0) {
		if (simOrderBoard(s, q, R[0], V) || flStep(s, map, 3 * SIM_HZ) || SU(R[0])->state != UNIT_ABOARD) FL_FAIL("the rider does not get in again");
		simUnitMove(s, V, wx, wy);
		if ((r = flGo(s, map, V, wx, wy, 60)) < 0) return -1;
		if (r) {
			if (simOrderUnload2(s, q, V, wx, wy)) FL_FAIL("Unload over water is refused");
			if (flStep(s, map, SIM_HZ)) return -1;
			if (simPassengers(SU(V)) != 1 || SU(V)->owner != q || !SU(V)->air || SU(R[0])->state != UNIT_ABOARD || SU(V)->job != JOB_NONE) FL_FAIL("Unload over a lake: %d aboard, owner %d, in the air %d", simPassengers(SU(V)), SU(V)->owner, SU(V)->air);
			cnt[12]++;
		}
	}
	orGone(s, R[0]); orGone(s, R[1]); orGone(s, V);

	/* ---- one that flies and walks: a Jump Troop */
	if ((J = simAddUnit(s, 47, q, gx - 4, gy + 3)) < 0) FL_FAIL("no Jump Troop");
	SU(J)->stance = STANCE2_EVASIVE;
	if (!SU(J)->animates) FL_FAIL("a new Jump Troop's picture stands still");
	if (SU(J)->air || SU(J)->amphib || simGrounded2(s, J) || !simCanFly2(s, J) || simCanLand2(s, J)) FL_FAIL("a new Jump Troop: in the air %d, over anything %d, Fly %d", SU(J)->air, SU(J)->amphib, simCanFly2(s, J));
	simUnitMove(s, J, gx - 2, gy + 3);
	for (T = 0; T < 6 * SIM_HZ && !(SU(J)->sx == gx - 2 && SU(J)->nx < 0); T++) { if (flStep(s, map, 1)) return -1; if (SU(J)->air || SU(J)->lift) FL_FAIL("the Jump Troop asked to go flies by itself"); }
	if (SU(J)->sx != gx - 2 || SU(J)->sy != gy + 3) FL_FAIL("the Jump Troop does not walk to %d,%d", gx - 2, gy + 3);
	simUnitMove(s, J, gx - 4, gy + 3);                      /* told to fly between two squares: from the next one */
	for (T = 0; T < SIM_HZ && SU(J)->nx < 0; T++) if (flStep(s, map, 1)) return -1;
	if (SU(J)->nx < 0) FL_FAIL("the Jump Troop does not set off");
	if (simOrderFly2(s, q, J) || SU(J)->lift || SU(J)->air) FL_FAIL("the Jump Troop told to fly between two squares: lift %d", SU(J)->lift);
	for (T = 0; T < 2 * SIM_HZ && !SU(J)->lift; T++) if (flStep(s, map, 1)) return -1;
	if (SU(J)->lift != 1 || SU(J)->nx >= 0 || SU(J)->facing != 1) FL_FAIL("the Jump Troop on its next square: lift %d, facing %d", SU(J)->lift, SU(J)->facing);
	if (flStep(s, map, 15) || !SU(J)->air) FL_FAIL("the Jump Troop is not up 15 steps later");
	simUnitMove(s, J, gx - 1, gy + 3);                      /* and to land between two squares: on the next one */
	for (T = 0; T < SIM_HZ && SU(J)->nx < 0; T++) if (flStep(s, map, 1)) return -1;
	x = SU(J)->nx; y = SU(J)->ny;
	if (x < 0 || simOrderLand2(s, q, J) || !SU(J)->air || SU(J)->lift) FL_FAIL("the Jump Troop told to land between two squares: in the air %d, lift %d", SU(J)->air, SU(J)->lift);
	for (T = 0; T < 2 * SIM_HZ && !SU(J)->lift; T++) if (flStep(s, map, 1)) return -1;
	if (SU(J)->lift != -15 || SU(J)->air || SU(J)->sx != x || SU(J)->sy != y || SU(J)->nx >= 0 || SU(J)->facing != 1) FL_FAIL("the Jump Troop on its next square %d,%d: at %d,%d, lift %d, facing %d", x, y, SU(J)->sx, SU(J)->sy, SU(J)->lift, SU(J)->facing);
	if (flStep(s, map, 15) || SU(J)->air || SU(J)->lift || SU(J)->amphib || SU(J)->npath) FL_FAIL("the Jump Troop is not down 15 steps after Land");
	simUnitMove(s, J, gx - 2, gy + 3);
	if ((r = flGo(s, map, J, gx - 2, gy + 3, 6)) < 0) return -1;
	if (!r || SU(J)->air) FL_FAIL("the Jump Troop does not walk back to %d,%d", gx - 2, gy + 3);
	if (simOrderFly2(s, q, J)) FL_FAIL("the Jump Troop may not fly");
	for (T = 0, up = 0; T < 3 * SIM_HZ && !SU(J)->air; T++) { if (flStep(s, map, 1)) return -1; up += SU(J)->lift > 0; }
	if (!SU(J)->air || up != 14 || SU(J)->amphib != 2 || !simCanLand2(s, J)) FL_FAIL("the Jump Troop told to fly: in the air %d after %d steps of taking off (14: the order starts it at once), Land %d", SU(J)->air, up, simCanLand2(s, J));
	simUnitMove(s, J, gx + 2, gy + 3);
	if ((r = flGo(s, map, J, gx + 2, gy + 3, 10)) < 0) return -1;
	if (!r || flStep(s, map, 2 * SIM_HZ) || !SU(J)->air) FL_FAIL("the Jump Troop in the air sent to %d,%d: there %d, in the air %d (it stays up until it is told to land)", gx + 2, gy + 3, r, SU(J)->air);
	if ((E = simAddUnit(s, hand, 0, gx + 5, gy - 4)) < 0) FL_FAIL("no room for the Jump Troop's target");
	SU(E)->stance = STANCE2_EVASIVE;
	simUnitAttack(s, J, E);
	if (SU(J)->target == E + 1) {
		if (s->stats[47].range < 6 && (flStep(s, map, 3) || !SU(J)->air)) FL_FAIL("the Jump Troop sent at a unit seven squares off comes down where it is");
		for (T = 0, up = 0; T < 20 * SIM_HZ && !up && SU(E)->state == UNIT_ALIVE; T++) { if (flStep(s, map, 1)) return -1; up = SU(J)->swing > 0; }
		if (!up || SU(J)->air) FL_FAIL("the Jump Troop sent at a unit: struck %d, in the air %d, target %d, at %d,%d", up, SU(J)->air, SU(J)->target, SU(J)->sx, SU(J)->sy);
		cnt[13]++;
	}
	orGone(s, E); SU(J)->target = 0; SU(J)->swing = 0; SU(J)->npath = 0; hp = SU(J)->hp;
	if (wx >= 0 && SU(J)->state == UNIT_ALIVE) {            /* over a lake with its target in reach on the shore: it goes closer, lands and strikes */
		int lx = -1, ly = -1;
		for (r = 2; r <= 6 && lx < 0; r++) for (y = wy - r; y <= wy + r && lx < 0; y++) for (x = wx - r; x <= wx + r && lx < 0; x++)
			if ((abs(x - wx) == r || abs(y - wy) == r) && flFree(s, x, y)) { lx = x; ly = y; }
		for (k = 0; k < 2 && lx >= 0 && SU(J)->state == UNIT_ALIVE && SU(J)->hp == hp; k++) {   /* k 1: told to fight hand to hand, so its reach is one square */
			if (!SU(J)->air && simOrderFly2(s, q, J)) break;
			simUnitMove(s, J, wx, wy);
			if ((r = flGo(s, map, J, wx, wy, 60)) < 0) return -1;
			if (r && SU(J)->air && SU(J)->hp == hp && (E = simAddUnit(s, hand, 0, lx, ly)) >= 0) {
				int was = 1;
				SU(E)->stance = STANCE2_EVASIVE;
				if (simCanLand2(s, J)) FL_FAIL("the Jump Troop over the lake is offered Land");
				simUnitAttack(s, J, E);
				if (k) SU(J)->close = 1;
				for (T = 0, up = 0; T < 30 * SIM_HZ && !up && SU(E)->state == UNIT_ALIVE && SU(J)->target == E + 1; T++) {
					if (flStep(s, map, 1)) return -1;
					up = SU(J)->swing > 0;
					if (was && !SU(J)->air && SU(J)->hp == hp && SU(E)->sx == lx && SU(E)->sy == ly) {
						int d = abs(SU(J)->sx - lx) > abs(SU(J)->sy - ly) ? abs(SU(J)->sx - lx) : abs(SU(J)->sy - ly);
						if (d > (k ? 1 : s->stats[47].range)) FL_FAIL("the Jump Troop comes down at %d,%d, %d squares from its target at %d,%d, out of its reach", SU(J)->sx, SU(J)->sy, d, lx, ly);
					}
					was = SU(J)->air;
				}
				if (SU(J)->hp == hp) {
					if (!up || SU(J)->air) FL_FAIL("the Jump Troop over a lake sent at a unit on the shore %d,%d (hand to hand %d): struck %d, in the air %d, at %d,%d", lx, ly, k, up, SU(J)->air, SU(J)->sx, SU(J)->sy);
					cnt[13] += 100;
				}
				orGone(s, E); SU(J)->target = 0; SU(J)->swing = 0; SU(J)->npath = 0; SU(J)->close = 0;
			}
		}
	}
	if (SU(J)->state == UNIT_ALIVE && SU(J)->hp == hp && simFreeSlots(s, SU(J)) > 0) {   /* over a store: no Take resources from the air */
		int best = -1, bd = 1 << 30;
		for (k = 0; k < w->nThing; k++) {
			const Thing *th = &w->thing[k]; int d;
			if (!cmBuilding(s, k) || !s->bstats[th->type].store || !s->bhp[k] || cmRising(s, k) || th->owner < 2 || th->owner > 8 || s->resources[th->owner] <= 0) continue;
			if (!cmOn(s, k, th->x / WORLD_SQ, th->y / WORLD_SQ) || s->occ[th->y / WORLD_SQ * w->gw + th->x / WORLD_SQ]) continue;
			d = abs(th->x / WORLD_SQ - SU(J)->sx) + abs(th->y / WORLD_SQ - SU(J)->sy);
			if (d < bd) { bd = d; best = k; }
		}
		if (best >= 0 && (SU(J)->air || (!simOrderFly2(s, q, J) && !flStep(s, map, 16) && SU(J)->air))) {
			x = w->thing[best].x / WORLD_SQ; y = w->thing[best].y / WORLD_SQ;
			simUnitMove(s, J, x, y);
			if ((r = flGo(s, map, J, x, y, 90)) < 0) return -1;
			if (r && SU(J)->hp == hp && SU(J)->air && s->bhp[best] && s->resources[w->thing[best].owner] > 0) {
				if (simCanTake2(s, J) || simOrderTake2(s, q, J) == 0) FL_FAIL("the Jump Troop in the air over the store at %d,%d is offered Take resources", x, y);
				cnt[13] += 10000;
			}
		}
	}
	if (SU(J)->state == UNIT_ALIVE && SU(J)->hp == hp) {    /* sent at a building: down before it strikes */
		int best = -1, bd = 1 << 30;
		for (k = 0; k < w->nThing; k++) {
			const Thing *th = &w->thing[k]; int d;
			if (!cmBuilding(s, k) || !s->bhp[k] || th->owner < 2 || th->owner > 8 || th->owner == q || !simHostileBuilding(s, SU(J), k)) continue;
			d = abs(th->x / WORLD_SQ - SU(J)->sx) + abs(th->y / WORLD_SQ - SU(J)->sy);
			if (d < bd) { bd = d; best = k; }
		}
		if (best >= 0 && (SU(J)->air || (!simOrderFly2(s, q, J) && !flStep(s, map, 16) && SU(J)->air))) {
			simUnitAttackBuilding(s, J, best);
			for (T = 0, up = 0; T < 90 * SIM_HZ && !up && SU(J)->state == UNIT_ALIVE && SU(J)->targetB == best + 1; T++) { if (flStep(s, map, 1)) return -1; up = SU(J)->swing > 0; }
			if (up && SU(J)->hp == hp) {
				if (SU(J)->air) FL_FAIL("the Jump Troop strikes a building from the air");
				cnt[13] += 1000000;
			}
		}
	}
	orGone(s, J);

	/* ---- a Bio-Droid flies and lands by order; a unit in the air is not offered Take resources */
	if ((B = simAddUnit(s, 64, q, gx - 4, gy - 3)) >= 0 && (W2 = simAddUnit(s, 59, q, gx - 3, gy - 4)) >= 0) {
		SU(B)->stance = SU(W2)->stance = STANCE2_EVASIVE;
		if (SU(B)->air || SU(B)->amphib || simGrounded2(s, B)) FL_FAIL("a new Bio-Droid: in the air %d, over anything %d", SU(B)->air, SU(B)->amphib);
		if (simOrderFly2(s, q, B) || flStep(s, map, 16) || !SU(B)->air) FL_FAIL("the Bio-Droid does not take off");
		if (simOrderRepair2(s, q, B, gx - 3, gy - 4) != -1 || simCanTake2(s, B) || simOrderFly2(s, q, B) != -1) FL_FAIL("the Bio-Droid in the air takes Repair, Take resources or Fly");
		if ((E = simAddUnit(s, hand, 0, gx + 3, gy + 3)) < 0) FL_FAIL("no room for the Bio-Droid's target");
		SU(E)->stance = STANCE2_EVASIVE;
		simUnitAttack(s, B, E);                             /* seven squares off, its reach four: it stays up until it is near */
		if (SU(B)->target == E + 1 && s->stats[64].range <= 5) {
			if (flStep(s, map, 3) || !SU(B)->air || SU(B)->lift) FL_FAIL("the Bio-Droid sent at a unit seven squares off comes down where it is");
			for (T = 0, up = 0; T < 20 * SIM_HZ && !up && SU(E)->state == UNIT_ALIVE; T++) {
				if (flStep(s, map, 1)) return -1;
				up = SU(B)->swing > 0;
				if (!SU(B)->air && !up && abs(SU(B)->sx - SU(E)->sx) > s->stats[64].range + 1 && abs(SU(B)->sy - SU(E)->sy) > s->stats[64].range + 1) FL_FAIL("the Bio-Droid lands out of reach of its target");
			}
			if (!up || SU(B)->air) FL_FAIL("the Bio-Droid sent at a unit: struck %d, in the air %d", up, SU(B)->air);
			cnt[14] += 10000;
		}
		orGone(s, E); SU(B)->target = 0; SU(B)->swing = 0; SU(B)->npath = 0;
		if (!SU(B)->air && (simOrderFly2(s, q, B) || flStep(s, map, 16) || !SU(B)->air)) FL_FAIL("the Bio-Droid does not take off again");
		x = SU(B)->sx; y = SU(B)->sy;
		if (simOrderLand2(s, q, B) || flStep(s, map, 5) || SU(B)->lift != -10) FL_FAIL("the Bio-Droid does not start to land (%d)", SU(B)->lift);
		simUnitMove(s, B, gx - 4, gy - 1);                  /* told to go while it lands: once it is down, on foot */
		if (flStep(s, map, 9) || SU(B)->sx != x || SU(B)->sy != y || SU(B)->lift != -1) FL_FAIL("the Bio-Droid told to go while it lands: at %d,%d, lift %d", SU(B)->sx, SU(B)->sy, SU(B)->lift);
		if ((r = flGo(s, map, B, gx - 4, gy - 1, 8)) < 0) return -1;
		if (!r || SU(B)->air || SU(B)->lift || SU(B)->amphib) FL_FAIL("the Bio-Droid does not walk on to %d,%d once it is down (at %d,%d, in the air %d)", gx - 4, gy - 1, SU(B)->sx, SU(B)->sy, SU(B)->air);
		cnt[14]++;
		if (simOrderFly2(s, q, B) || flStep(s, map, 16) || !SU(B)->air) FL_FAIL("the Bio-Droid does not take off a third time");
		if (simOrderBoard(s, q, B, W2)) FL_FAIL("the Bio-Droid in the air may not get into the Viper on the ground");
		for (T = 0; T < 8 * SIM_HZ && SU(B)->state != UNIT_ABOARD; T++) if (flStep(s, map, 1)) return -1;
		if (SU(B)->state != UNIT_ABOARD || SU(B)->air || SU(B)->lift || SU(B)->amphib) FL_FAIL("the Bio-Droid into the Viper from the air: state %d, in the air %d", SU(B)->state, SU(B)->air);
		if (flStep(s, map, 3)) return -1;
		if ((E = simAddUnit(s, hand, 0, gx, gy - 4)) < 0) FL_FAIL("no room for the second Viper's target");
		SU(E)->stance = STANCE2_EVASIVE;
		simUnitAttack(s, W2, E);                            /* on the ground and sent at a unit: up first */
		if (SU(W2)->target == E + 1) {
			for (T = 0, up = 0; T < 12 * SIM_HZ && !up && SU(E)->state == UNIT_ALIVE; T++) { if (flStep(s, map, 1)) return -1; up = SU(W2)->swing > 0; }
			if (!up || !SU(W2)->air) FL_FAIL("the Viper on the ground sent at a unit: struck %d, in the air %d", up, SU(W2)->air);
			cnt[15]++;
		}
		orGone(s, E); SU(W2)->target = 0; SU(W2)->swing = 0; SU(W2)->npath = 0;
		if (SU(W2)->air) { if (simOrderLand2(s, q, W2) || flStep(s, map, 16) || SU(W2)->air || SU(W2)->lift) FL_FAIL("the second Viper does not land"); }
		{                                                   /* a satellite goes up and never comes down */
			int Sa = simAddUnit(s, 84, q, gx + 4, gy + 3);
			if (Sa >= 0) {
				SU(Sa)->stance = STANCE2_EVASIVE;
				if (!simCanFly2(s, Sa) || simOrderFly2(s, q, Sa) || flStep(s, map, 16) || !SU(Sa)->air) FL_FAIL("the satellite does not take off");
				if (simCanLand2(s, Sa) || simOrderLand2(s, q, Sa) != -1) FL_FAIL("the satellite in the air is offered Land");
				cnt[14] += 100;
			}
		}
		if (simOrderFly2(s, q, W2) || flStep(s, map, 7)) FL_FAIL("the second Viper does not take off");   /* left half way up, for the saved game */
		if (SU(W2)->lift != 8) FL_FAIL("the second Viper seven steps into taking off: %d", SU(W2)->lift);
	}
	return 0;
}

static int makeKindWant(int type)
{
	static const uint8_t one[] = { 26, 27, 28, 29, 43, 45, 83, 85 }, block[] = { 44, 46, 58, 59, 78, 80, 81, 82 };
	unsigned i;
	for (i = 0; i < sizeof one; i++) if (one[i] == type) return MAKE2_ONE;
	for (i = 0; i < sizeof block; i++) if (block[i] == type) return MAKE2_BLOCK;
	return type == 79 ? MAKE2_SKIFF : type == 60 ? MAKE2_BOAT : type == 64 ? MAKE2_SELF : -1;
}

/* cnt: 0 answers yes, 1 short of something, 2 no; 3 builders tried, 4 machines made whole, 5 no
 * place or no way, 6 left half made, 7 got into, 8 Bio-Droids, 9 needs a building, 10 forbidden on
 * the map, 11 disturbed (the machine was hurt or the builder fell), 12 refused for no room, 13 a
 * skill the builder's type cannot have, 14 machines with speed 0 told to go.
 * made[type]: how many of each. */
static int makesCheck(Sim *s, const char *map, int cnt[16], int made[104])
{
	World *w = s->world; int i, t, side, n = 0, halfDone = 0;
	s->human = 1;
	for (t = 12; t < 104; t++) {
		int k = simMakeKind2(s, t);
		if (k != makeKindWant(t)) SET_FAIL("type %d is put down in way %d, not %d", t, k, makeKindWant(t));
		if (k < 0) continue;
		n++;
		if (simMakePrice2(s, t, NULL) < 100) SET_FAIL("type %d costs %d", t, simMakePrice2(s, t, NULL));
		for (i = 0; i < s->nUnit; i++) {
			int r, want;
			if (s->stats[s->unit[i].type].cls != 1 || s->unit[i].type < 12) continue;
			r = simMayMake2(s, i, t); want = mayWant(s, i, t);
			if (r != want) SET_FAIL("unit %d (type %d, player %d): may it make type %d: %d, not %d", i, s->unit[i].type, s->unit[i].owner, t, r, want);
			cnt[!r ? 0 : r == SIM_NEED_RESOURCES || r == SIM_NEED_BUTANIUM || r == SIM_NEED_SUPPLIES ? 1 : 2]++;
		}
	}
	if (n != 19) SET_FAIL("%d machine types, not 19", n);
	if (getenv("SWEEP_MAKES_WHO")) {                        /* which of player 1's beings may make what as the map starts, given the means */
		long r0 = s->resources[1], b0 = s->butanium[1];
		s->resources[1] = 30000; s->butanium[1] = 99;
		for (i = 0; i < s->nUnit; i++) {
			const Unit *q = &s->unit[i]; int any = 0;
			if (q->owner != 1 || q->state != UNIT_ALIVE || q->recruit) continue;
			for (t = 12; t < 104; t++) if (simMakeKind2(s, t) >= 0 && !simMayMake2(s, i, t)) { if (!any++) printf("%-34s who: unit %d type %d at %d,%d may make", map, i, q->type, q->sx, q->sy); printf(" %d", t); }
			if (any) printf("\n");
		}
		s->resources[1] = r0; s->butanium[1] = b0;
	}
	for (side = 1; side <= 4; side++) {
		int b = -1, best = -1, p, boarded = 0;
		Unit *u;
		for (i = 0; i < s->nUnit; i++) {
			const Unit *q = &s->unit[i]; int sc;
			if (q->state != UNIT_ALIVE || q->recruit || q->owner < 1 || q->owner > 8 || simSide2(q->type) != side || s->stats[q->type].cls != 1) continue;
			if (s->stats[q->type].skill[2] < 0 && s->stats[q->type].skill[3] < 0) continue;
			sc = 4 * (s->stats[q->type].skill[2] >= 0) + 4 * (s->stats[q->type].skill[3] >= 0) + (q->owner == 1);
			if (sc > best) { best = sc; b = i; }
		}
		if (b < 0) continue;
		u = &s->unit[b]; p = u->owner; cnt[3]++;
		u->trained = 9; s->discovered[p] = 0xffffffffu; s->food = 0;
		for (t = 12; t < 104; t++) {
			int kind = simMakeKind2(s, t), r, x, y, d, got = 0, vi = -1, try_ = 0, T, max = s->stats[t].hp, hurt = 0, last, butTick = 0, uhp;
			long r0, b0; int lent[4], lentType[4], nLent = 0;
			Unit *v;
			if (kind < 0 || kind == MAKE2_SELF || simSide2(t) != side) continue;
			if (u->state != UNIT_ALIVE) { cnt[11]++; break; }
			s->resources[p] = 30000; s->butanium[p] = 99; u->hp = s->stats[u->type].hp; u->stunUntil = 0;
			r = simMayMake2(s, b, t);
			if (r == SIM_NEED_BUILDING) {                    /* another building of the player's stands in for the one asked, while this one is made */
				unsigned k; int i;
				for (k = 0; k < sizeof nb / sizeof *nb; k++) {
					if (!(s->stats[t].trainer & nb[k].bit) || standsFor(s, p, nb[k].a, nb[k].b) >= 0) continue;
					for (i = 0; i < w->nThing && nLent < 4; i++) {
						unsigned j; int needed = 0;
						if (w->thing[i].kind != THING_BUILDING || w->thing[i].owner != p || standsFor(s, p, w->thing[i].type, w->thing[i].type) != i) continue;
						for (j = 0; j < sizeof nb / sizeof *nb; j++) needed |= (s->stats[t].trainer & nb[j].bit) && ((int)w->thing[i].type == nb[j].a || (int)w->thing[i].type == nb[j].b);
						if (needed) continue;
						lent[nLent] = i; lentType[nLent++] = (int)w->thing[i].type; w->thing[i].type = nb[k].a;
						break;
					}
				}
				r = simMayMake2(s, b, t);
				if (r != mayWant(s, b, t)) SET_FAIL("unit %d with a building lent: may it make type %d: %d, not %d", b, t, r, mayWant(s, b, t));
			}
			if (r == SIM_NEED_BUILDING) { cnt[9]++; goto next; }
			if (r == SIM_FORBIDDEN && simForbidden2(s, t)) { cnt[10]++; goto next; }
			if (r == SIM_CANNOT && mayWant(s, b, t) == SIM_CANNOT) { cnt[13]++; goto next; }   /* a skill its type cannot have */
			if (r) SET_FAIL("unit %d with all its training and research may not make type %d: %d", b, t, r);
			if (kind == MAKE2_ONE && simOrderMake2(s, p, b, t, u->sx, u->sy) != SIM_CANNOT) SET_FAIL("unit %d was let make type %d on its own square", b, t);
			if (kind == MAKE2_ONE) cnt[12]++;
			for (d = 2; d <= 14 && !got && try_ < 5; d++)
				for (y = u->sy - d; y <= u->sy + d && !got && try_ < 5; y++)
					for (x = u->sx - d; x <= u->sx + d && !got && try_ < 5; x++) {
						if ((abs(x - u->sx) != d && abs(y - u->sy) != d) || !simMakeRoom2(s, t, x, y)) continue;
						try_++;
						r0 = s->resources[p]; b0 = s->butanium[p];
						if ((r = simOrderMake2(s, p, b, t, x, y))) {
							if (u->state != UNIT_ALIVE || u->stunUntil > s->tick || u->owner != p || simMayMake2(s, b, t)) { hurt = 1; try_ = 5; continue; }   /* something befell the builder between two tries */
							SET_FAIL("unit %d: the order to make type %d at %d,%d, where there is room: %d", b, t, x, y, r);
						}
						if (s->resources[p] != r0 || s->butanium[p] != b0) SET_FAIL("unit %d: the order to make type %d took something at once (%ld -> %ld)", b, t, r0, (long)s->resources[p]);
						for (T = 0; T < 40 * SIM_HZ && u->state == UNIT_ALIVE && u->job == JOB_VEHICLE && !u->making; T++) {
							r0 = s->resources[p]; b0 = s->butanium[p]; butTick = s->tick % (1200 * SIM_HZ / 16) == 0;   /* machines burn butanium every 1200 of the game's steps */
							simStep(s);
							if (!u->making && (s->resources[p] < r0 || (s->butanium[p] != b0 && !butTick))) SET_FAIL("unit %d: type %d was paid before it stood by the place (%ld -> %ld, butanium %ld -> %ld, after %d steps)", b, t, r0, (long)s->resources[p], b0, (long)s->butanium[p], T);
						}
						if (u->state != UNIT_ALIVE || !u->making) continue;   /* no way there, or the place was taken: the next */
						got = 1; vi = u->making - 1;
					}
			if (!got) { cnt[hurt ? 11 : 5]++; goto next; }
			v = &s->unit[vi];
			if (r0 - s->resources[p] != simMakePrice2(s, t, &d) || (b0 - s->butanium[p] != d && !butTick)) SET_FAIL("unit %d: type %d took %ld and %ld butanium, not %d and %d", b, t, r0 - s->resources[p], b0 - s->butanium[p], simMakePrice2(s, t, NULL), d);
			if (v->type != t || v->state != UNIT_ALIVE || v->hp != 1) SET_FAIL("the new machine: type %d, state %d, %d hit points (asked: type %d)", v->type, v->state, v->hp, t);
			if (v->owner != (s->stats[t].cls == 1 ? p : 0) || w->thing[v->thing].owner != v->owner) SET_FAIL("the new type %d (class %d) is player %d's, its maker player %d's", t, s->stats[t].cls, v->owner, p);
			if (abs(v->sx - u->sx) > 1 || abs(v->sy - u->sy) > 1) SET_FAIL("unit %d at %d,%d works on a machine at %d,%d", b, u->sx, u->sy, v->sx, v->sy);
			if (kind == MAKE2_SKIFF || kind == MAKE2_BOAT ? !(w->ground[v->sy * w->gw + v->sx] & GROUND_WATER) : (w->ground[v->sy * w->gw + v->sx] & GROUND_WATER) != 0) SET_FAIL("type %d was put on %s at %d,%d", t, kind == MAKE2_SKIFF || kind == MAKE2_BOAT ? "land" : "water", v->sx, v->sy);
			if (s->stats[t].move & WW2_MOVE_FLY ? v->amphib != 2 : (s->stats[t].move & WW2_MOVE_WATER) && !(s->stats[t].move & 7) && !(s->stats[t].move & WW2_MOVE_HOVER) ? !v->swims : v->swims) SET_FAIL("type %d (moves %d) was made with swims %d, amphib %d", t, s->stats[t].move, v->swims, v->amphib);
			last = 1; uhp = u->hp;
			for (T = 0; T < 60 * SIM_HZ && u->state == UNIT_ALIVE && u->job == JOB_VEHICLE && u->making == vi + 1; T++) {
				int g, want;
				if (!halfDone && kind == MAKE2_ONE && v->hp >= max / 2 && v->hp < max - 8) {   /* called away: the machine stays as it is */
					int j, hp = v->hp;
					for (j = 0; j < s->nUnit; j++) s->unit[j].selected = j == b;
					simOrderMove(s, p, u->sx + (u->sx > v->sx ? 3 : -3), u->sy + (u->sy > v->sy ? 3 : -3));
					for (j = 0; j < 3 * SIM_HZ; j++) { simStep(s); if (v->hp < hp || u->hp < uhp) hurt = 1; }
					if (hurt || u->state != UNIT_ALIVE) break;
					if (u->job == JOB_VEHICLE) SET_FAIL("unit %d was sent away and still makes type %d", b, t);
					if (v->state != UNIT_ALIVE || v->hp != hp) SET_FAIL("the half-made type %d had %d hit points and has %d with its builder gone", t, hp, v->hp);
					halfDone = 1; cnt[6]++; made[t]++;
					break;
				}
				simStep(s);
				if (v->hp < last || u->hp < uhp) { hurt = 1; break; }   /* a fight came by: nothing to measure */
				last = v->hp;
				if (u->job != JOB_VEHICLE) break;
				g = u->jobt * 16 / SIM_HZ; want = g < 7 ? 1 : 1 + 2 * (g - 7); if (want > max) want = max;
				if (v->hp != want) SET_FAIL("type %d after %d of the builder's steps (%d of the game's): %d hit points, not %d", t, u->jobt, g, v->hp, want);
			}
			if (hurt || u->state != UNIT_ALIVE || v->state != UNIT_ALIVE) { cnt[11]++; goto next; }
			if (halfDone == 1) { halfDone = 2; goto next; }
			if (u->job == JOB_VEHICLE) SET_FAIL("unit %d still makes type %d after a minute (%d of %d)", b, t, v->hp, max);
			if (v->hp != max) SET_FAIL("the order is over and type %d has %d of %d hit points", t, v->hp, max);
			cnt[4]++; made[t]++;
			if (!s->stats[t].speed) {                         /* speed 0: told to go, it stays */
				int j, x0 = v->sx, y0 = v->sy;
				for (j = 0; j < 4; j++) simStep(s);              /* no longer held */
				for (j = 0; j < s->nUnit; j++) s->unit[j].selected = j == vi;
				simOrderMove(s, v->owner, x0 + 4, y0 + 1);
				for (T = 0; T < 3 * SIM_HZ; T++) { simStep(s); if (v->state != UNIT_ALIVE) break; if (v->sx != x0 || v->sy != y0 || v->nx >= 0) SET_FAIL("type %d, which has speed 0, left its square %d,%d", t, x0, y0); }
				v->selected = 0; cnt[14]++;
			}
			if (kind == MAKE2_BLOCK && s->stats[t].cls == 2 && !boarded && simOrderBoard(s, p, b, vi) == 0) {
				for (T = 0; T < 20 * SIM_HZ && u->state == UNIT_ALIVE; T++) simStep(s);
				if (u->state == UNIT_ABOARD) {
					if (v->owner != p) SET_FAIL("unit %d got into the new type %d and it is player %d's", b, t, v->owner);
					boarded = 1; cnt[7]++;
					simOrderUnload(s, p, vi);
					for (T = 0; T < 10 * SIM_HZ && u->state == UNIT_ABOARD; T++) simStep(s);
					if (u->state != UNIT_ALIVE) cnt[11]++;
				}
			}
		next:
			while (nLent) { nLent--; w->thing[lent[nLent]].type = (uint16_t)lentType[nLent]; }
		}
		if (side == 3)                                     /* a Techie into a Bio-Droid */
			for (i = 0; i < s->nUnit; i++) {
				Unit *q = &s->unit[i]; long r0; int T, r;
				if (q->state != UNIT_ALIVE || q->type != 62 || q->owner < 1 || q->owner > 8 || q->recruit || q->job != JOB_NONE) continue;
				p = q->owner; s->discovered[p] = 0xffffffffu; s->resources[p] = 30000; s->butanium[p] = 99;
				if (simForbidden2(s, 64)) { cnt[10]++; break; }
				if ((r = simMayMake2(s, i, 64))) SET_FAIL("the Techie %d may not turn into a Bio-Droid: %d", i, r);
				r0 = s->resources[p];
				if ((r = simOrderMake2(s, p, i, 64, -1, -1))) SET_FAIL("the Techie %d's order to turn into a Bio-Droid: %d", i, r);
				if (r0 - s->resources[p] != s->stats[64].price) SET_FAIL("the Bio-Droid took %ld, not %d", r0 - s->resources[p], s->stats[64].price);
				{ int hp = q->hp, hit = 0;
				  for (T = 0; T < 100 * SIM_HZ / 16 - 2 && q->state == UNIT_ALIVE && q->job == JOB_VEHICLE; T++) { simStep(s); hit |= q->hp < hp; }
				  if (q->state == UNIT_ALIVE && q->type != 62) SET_FAIL("the Techie %d is a type %d after %d steps, before its time", i, q->type, T);
				  if (q->state != UNIT_ALIVE || hit) { cnt[11]++; break; }
				  if (q->job != JOB_VEHICLE) SET_FAIL("the Techie %d left off turning into a Bio-Droid after %d steps", i, T); }
				for (T = 0; T < 6 && q->state == UNIT_ALIVE; T++) simStep(s);
				if (q->state != UNIT_ALIVE) { cnt[11]++; break; }
				if (q->type != 64 || q->job != JOB_NONE || q->amphib || q->air) SET_FAIL("the Techie %d after its time: type %d, job %d, amphib %d, in the air %d (a Bio-Droid walks until it is told to fly)", i, q->type, q->job, q->amphib, q->air);
				cnt[8]++; made[64]++;
				break;
			}
	}
	return 0;
}

/* SWEEP_LAST: Berserk, Explore and way points (sim.c, "Berserk and Explore"; simWayCheck). On
 * every map: who is offered Berserk and Explore, and nobody starts berserk or exploring. Where a
 * player is free and there is open ground: a Raging Spirit fights a unit, goes berserk, loses no
 * life for 250 steps while the other still strikes at it, strikes harder and sooner itself, and
 * dies when the time is up; a unit explores, keeps going leg after leg, and stops exploring at a
 * move order, at Stop and at way points; way points are refused as the game's rules have it,
 * walked in their order, and walked again as a patrol. */
static void lsSelect(Sim *s, int a, int b)                 /* only units a..b-1 are selected */
{
	int i;
	for (i = 0; i < s->nUnit; i++) SU(i)->selected = (uint8_t)(i >= a && i < b);
}
/* SWEEP_GAMEAI: War Wind II's computer players as the game runs them (ai2.c; docs/formats.md, "The
 * computer players"). The set-up by the game's table for a campaign map (each mission's calls
 * written out again here, from the notes), a map's plan numbers copied for each side and kind,
 * then three minutes of play with player 1 the person's, checked every second: the person's
 * units get nothing, a player without a plan makes nothing, one without outings sends none, a
 * step's unit is that player's and at work, the creatures keep their stances, discoveries stay
 * in the 21 bits and are given only with the slips kept (SWEEP_AIFIX: never). cnt: 0 maps with a
 * campaign table, 1 players with a plan, 2 plan numbers copied, 3 steps done, 4 outings,
 * 5 hires, 6 free discoveries, 7 creatures checked, 8 slots checked. */
static long *gameAiTotal;              /* over all maps (shared between the maps' processes): trainings, buildings, made greater */
static int gameAiCheck(Sim *s, Ai *ai, const char *map, int fix, int cnt[12])
{
	/* the game's set-up calls (0x422a80), as "player,kind,attacks"; K: the map's production for that player */
	static const char *const calls[49] = { "",
		"2,0,0", "2,0,0", "2,0,0 3,0,0", "2,0,0", "2,0,0 3,0,1", "2,0,0", "2,0,0 3,0,0", "2,0,0 3,K,1 4,K,1", "2,K,1 3,K,1", "2,K,1",
		"2,0,0 3,0,0", "2,0,1", "2,0,0 3,0,0", "2,0,0 3,0,0 4,3,0", "2,0,0 3,0,0", "2,0,0 3,0,0", "2,0,0 3,0,0", "2,0,0 3,0,0 4,3,0", "2,0,0",
		"2,0,0 3,0,0", "2,0,0 3,0,0 4,3,0", "2,0,0 3,0,0", "2,0,1 3,0,0", "2,0,0", "2,0,0", "2,0,0 4,3,0", "2,0,0 3,0,0", "2,0,0", "2,K,1",
		"2,0,0 3,0,1", "3,0,0", "2,0,0 3,0,1", "2,0,1 4,3,0", "2,0,1", "2,0,0", "", "2,0,0", "2,0,0", "2,0,0 3,0,0", "2,K,1 3,0,1 4,3,0",
		"2,0,1", "2,0,0 3,0,0", "", "2,0,0", "2,0,0 3,0,0", "2,K,1 3,K,1", "2,0,0 3,K,1", "2,0,0 3,0,0" };
	static const uint8_t prodKind[4] = { 4, 6, 5, 7 };
	static const int8_t stance[12] = { STANCE2_REACTIVE, -1, STANCE2_REACTIVE, STANCE2_EVASIVE, STANCE2_AGGRESSIVE, STANCE2_REACTIVE, -1, -1, STANCE2_REACTIVE, STANCE2_AGGRESSIVE, -1, STANCE2_AGGRESSIVE };
	const World *w = s->world;
	int lv = strstr(map, "LEVELS.DAT:") ? atoi(strrchr(map, ':') + 1) + 1 : 0, p, k, t, i, has[9] = { 0 };
	uint8_t kind[9], att[9];
	if (lv > WW2_LEVELS) lv = 0;
	for (i = 0; i < s->nUnit; i++) if (SU(i)->owner <= 8 && SU(i)->state != UNIT_DEAD) has[SU(i)->owner] = 1;
	for (i = 0; i < w->nThing; i++) if (w->thing[i].owner <= 8 && w->thing[i].kind == THING_BUILDING) has[w->thing[i].owner] = 1;
	if (aiInit(ai, s, 1, NULL, NULL, NULL)) FL_FAIL("no memory");
	for (p = 1; p <= 8; p++) ai->on[p] = p != 1;
	ai2Setup(ai, s, 1, lv, fix);
	/* what the game's table says */
	for (p = 1; p <= 8; p++) { kind[p] = has[p] ? (p == 1 ? 0 : prodKind[w->slotProduction[p] & 3]) : 0xff; att[p] = has[p] && p != 1 && !lv; }
	if (lv) {
		const char *c = calls[lv];
		cnt[0]++;
		while (*c) {
			int q = c[0] - '0', a = c[4] - '0';
			kind[q] = (uint8_t)(c[2] == 'K' ? prodKind[w->slotProduction[q] & 3] : c[2] - '0'); att[q] = (uint8_t)a;
			c += 5; while (*c == ' ') c++;
		}
		if (ai->two.kind[0] != 1) FL_FAIL("level %d: the creatures get kind %d", lv, ai->two.kind[0]);
	} else if (ai->two.kind[0] != 0xff) FL_FAIL("a map on its own gives the creatures kind %d", ai->two.kind[0]);
	for (p = 1; p <= 8; p++) {
		if (ai->two.kind[p] != kind[p] || (kind[p] != 0xff && ai->two.attacks[p] != att[p]))
			FL_FAIL("level %d player %d: kind %d attacks %d, the game's table %d %d", lv, p, ai->two.kind[p], ai->two.attacks[p], kind[p], att[p]);
		if (ai->two.kind[p] >= 3 && ai->two.kind[p] <= 7) {
			int side = simPlayerSide2(s, p), f = s->ai2t.first[side], l = s->ai2t.last[side];
			cnt[1]++;
			if (side < 1 || side > 4) { cnt[1]--; continue; }   /* named by the mission but not on the map, or with no side's units (maps 14 and 40: one unit of type 102): its plan never runs */
			for (k = 0; k < AI2_STEPS; k++) {
				int32_t want = k >= f && k < l ? w->plan2[side - 1 + 4 * ai->two.kind[p]][k - f] : 0;
				if (ai->two.target[p][k] != want) FL_FAIL("player %d step %d: plan number %d, the map's %d", p, k, ai->two.target[p][k], want);
				cnt[2] += want != 0;
			}
		} else for (k = 0; k < AI2_STEPS; k++) if (ai->two.target[p][k]) FL_FAIL("player %d without a plan has plan number %d at step %d", p, ai->two.target[p][k], k);
	}
	for (t = 0; t < 3 * 60 * SIM_HZ; t++) {
		long res[9]; int was[9][5];
		for (p = 1; p <= 8; p++) { const Ai2 *a = &ai->two; res[p] = s->resources[p]; was[p][0] = a->hires[p]; was[p][1] = a->trains[p]; was[p][2] = a->builds[p]; was[p][3] = a->greaters[p]; was[p][4] = a->extends[p]; }
		aiStep(ai, s);
		if (ai->two.runs != (uint32_t)((uint64_t)s->tick * 16 / SIM_HZ) + 1) FL_FAIL("at step %u the computer players ran %u times, not once a game step", (unsigned)s->tick, (unsigned)ai->two.runs);
		for (p = 1; p <= 8; p++) {
			const Ai2 *a = &ai->two;
			if (a->hires[p] == was[p][0] + 1 && a->trains[p] == was[p][1] && a->builds[p] == was[p][2] && a->greaters[p] == was[p][3] && a->extends[p] == was[p][4] && res[p] - s->resources[p] != 1500)
				FL_FAIL("player %d hired for %ld, not 1500", p, res[p] - s->resources[p]);
			if (a->builds[p] == was[p][2] + 1) {         /* the builder it took can walk to the place */
				for (k = 0; k < AI2_STEPS; k++) {
					int u = a->slot[p][k] - 1, st = u >= 0 ? SU(u)->site - 1 : -1;
					if (u < 0 || s->ai2t.kind[k] != 3 || st < 0) continue;
					if (simPathLength(s, u, s->site[st].sx, s->site[st].sy) < 0) FL_FAIL("player %d's builder %d cannot walk to its site at %d,%d", p, u, s->site[st].sx, s->site[st].sy);
				}
			}
		}
		simStep(s);
		for (p = 1; p <= 8; p++) {
			if (s->discovered[p] >> SIM_RESEARCH2) FL_FAIL("player %d has discoveries %08x", p, (unsigned)s->discovered[p]);
			if (fix && ai->two.gifts[p]) FL_FAIL("player %d was given its discoveries with the slips put right", p);
		}
		if (t % SIM_HZ) continue;
		for (p = 1; p <= 8; p++) {
			const Ai2 *a = &ai->two;
			int made = a->hires[p] + a->trains[p] + a->builds[p] + a->greaters[p] + a->extends[p];
			if ((p == 1 || a->kind[p] < 3 || a->kind[p] > 7) && (made || a->gifts[p])) FL_FAIL("player %d (kind %d) has a plan's doings: %d, %d gifts", p, a->kind[p], made, a->gifts[p]);
			if ((p == 1 || !a->attacks[p]) && a->outings[p]) FL_FAIL("player %d without outings sent %d", p, a->outings[p]);
			if ((p == 1 || !a->kind[p] || a->kind[p] == 0xff) && a->gathers[p]) FL_FAIL("player %d (kind %d) has its workers sent: %d", p, a->kind[p], a->gathers[p]);
			if ((p == 1 || !a->attacks[p]) && a->explores[p]) FL_FAIL("player %d without outings has %d vehicles wandering", p, a->explores[p]);
			for (k = 0; k < AI2_STEPS; k++) {
				int u = a->slot[p][k] - 1;
				if (u < 0) continue;
				cnt[8]++;
				if (u >= s->nUnit || SU(u)->owner != p) FL_FAIL("player %d step %d is held by unit %d of player %d", p, k, u, u < s->nUnit ? SU(u)->owner : -1);
			}
		}
		if (lv)
			for (i = 0; i < s->nUnit; i++) {
				const Unit *u = SU(i);
				if (u->owner || u->state != UNIT_ALIVE || u->type >= 12 || s->stats[u->type].cls != 1 || stance[u->type] < 0 || (fix && u->stance == STANCE2_EVASIVE)) continue;   /* with the slips put right a pacified (evasive) one keeps that */
				cnt[7]++;
				if (u->stance != stance[u->type]) FL_FAIL("creature %d (type %d) has stance %d, not %d", i, u->type, u->stance, stance[u->type]);
			}
	}
	for (p = 1; p <= 8; p++) {
		const Ai2 *a = &ai->two;
		cnt[3] += a->hires[p] + a->trains[p] + a->builds[p] + a->greaters[p] + a->extends[p]; cnt[4] += a->outings[p]; cnt[5] += a->hires[p]; cnt[6] += a->gifts[p];
		if (gameAiTotal) { __atomic_add_fetch(&gameAiTotal[0], a->trains[p], __ATOMIC_RELAXED); __atomic_add_fetch(&gameAiTotal[1], a->builds[p], __ATOMIC_RELAXED); __atomic_add_fetch(&gameAiTotal[2], a->greaters[p], __ATOMIC_RELAXED); }
	}
	return 0;
}

/* SWEEP_SPELLS2: the last seven spells and casters joining. Where a free 6 x 6 block of open land
 * is near a being of player 1's, the map's own units are held still and casters, a friend, a foe
 * and an animal of nobody's are put there; then Pathfinder, The Eye, Nature Seeing, Earth Form
 * (and Unmorph), Resurrection, Implore For Help and Worldly Sight are cast and each rule checked:
 * the mana taken and how a shared price is split, what the spell does, when it does nothing (and
 * takes nothing), how it wears off, and Earth Form's ends (Unmorph, a blow, a spell, its time). */
#define S2_FAIL(...) do { printf("%-34s ", map); printf(__VA_ARGS__); printf("\n"); return -1; } while (0)
static int s2bx, s2by;
static int s2Add(Sim *s, int type, int owner)            /* on a free square of the block */
{
	int x, y, k;
	for (y = s2by; y < s2by + 6; y++) for (x = s2bx; x < s2bx + 6; x++) {
		if (s->occ[y * s->world->gw + x]) continue;
		if ((k = simAddUnit(s, type, owner, x, y)) >= 0) { SU(k)->hp = (uint16_t)s->stats[type].hp; SU(k)->mana = (uint8_t)s->stats[type].mana; simUnitStance2(s, k, STANCE2_REACTIVE); }
		return k;
	}
	return -1;
}
#define S2M(v, e) ((v) < (e) || (v) > (e) + 1)        /* mana not as wanted: a point may come back in the step the spell is cast */
static int s2Joined(const Sim *s) { int i; for (i = 0; i < s->nUnit; i++) if (s->unit[i].join) return i; return -1; }
static int spells2Check(Sim *s, const char *map, int cnt[12])
{
	World *w = s->world; int i, k, who, n0 = s->nUnit, type = -1, an = -1, F, E, D[4], G[5], M[3], m0, t, r, x, y;
	s2bx = -1;
	for (who = 0; who < s->nUnit && s2bx < 0; who++) {     /* a free 6 x 6 block of open land near one of player 1's beings */
		const Unit *u = SU(who); int rr;
		if (u->owner != 1 || u->state != UNIT_ALIVE || s->stats[u->type].cls != 1 || u->type < 12 || !s->stats[u->type].speed || u->in[2] || s->stats[u->type].mana) continue;
		for (rr = 2; rr <= 14 && s2bx < 0; rr++)
			for (y = u->sy - rr; y <= u->sy + rr && s2bx < 0; y++)
				for (x = u->sx - rr; x <= u->sx + rr && s2bx < 0; x++) {
					int ok = x >= 0 && y >= 0 && x + 6 <= w->gw && y + 6 <= w->gh, dx, dy;
					for (dy = 0; ok && dy < 6; dy++) for (dx = 0; ok && dx < 6; dx++) {
						int q = (y + dy) * w->gw + x + dx;
						ok = !w->blocked[q] && !s->occ[q] && !(w->ground[q] & (GROUND_FOREST | GROUND_WATER | GROUND_CRYSTAL | GROUND_MINE));
					}
					if (ok) { s2bx = x; s2by = y; }
				}
		if (s2bx >= 0) type = u->type;
	}
	if (s2bx < 0) { cnt[0] = 1; return 0; }
	for (k = 0; k < 12 && an < 0; k++) if (s->stats[k].cls == 1 && s->stats[k].hp && s->stats[k].speed) an = k;
	for (i = 0; i < n0; i++) { SU(i)->stunUntil = 0xffffffffu; SU(i)->target = 0; SU(i)->targetB = 0; SU(i)->npath = 0; SU(i)->selected = 0; }
	for (i = 1; i <= 8; i++) { s->magic2[i][0] = 6; s->magic2[i][1] = 6; }
	F = s2Add(s, type, 1); E = s2Add(s, type, 2); if (an >= 0) s2Add(s, an, 0);
	for (k = 0; k < 4; k++) D[k] = s2Add(s, 23, 1);
	for (k = 0; k < 5; k++) G[k] = s2Add(s, 21, 1);
	for (k = 0; k < 3; k++) M[k] = s2Add(s, 42, 1);
	if (F < 0 || E < 0 || D[3] < 0 || G[4] < 0 || M[2] < 0) { cnt[0] = 2; return 0; }
	for (i = n0; i < s->nUnit; i++) SU(i)->magic = 6;
	for (k = 0; k < 4; k++) if (simSpellLevel2(s, SU(D[k])) != 6) S2_FAIL("a Druid at spell level %d", simSpellLevel2(s, SU(D[k])));
#define S2CALM() do { int q_; for (q_ = n0; q_ < s->nUnit; q_++) { SU(q_)->target = 0; SU(q_)->targetB = 0; SU(q_)->npath = 0; } } while (0)
#define S2FULL() do { int q_; for (q_ = n0; q_ < s->nUnit; q_++) SU(q_)->mana = (uint8_t)s->stats[SU(q_)->type].mana; } while (0)
	/* Pathfinder: on a being in range, for its time; nothing on open ground or on one with two spells */
	S2FULL(); m0 = SU(D[0])->mana;
	if ((r = spCast(s, D[0], SPELL2_PATHFINDER, SU(F)->sx, SU(F)->sy)) || !(SU(F)->fx2 & FX2_PATH) || S2M(SU(D[0])->mana, m0 - s->spell2[SPELL2_PATHFINDER].mana))
		S2_FAIL("Pathfinder on the friend: answer %d, its spells %#x, mana %d (was %d)", r, SU(F)->fx2, SU(D[0])->mana, m0);
	t = SU(F)->fx2Until[FX2T_PATH] - s->tick;
	if (t > (int)(s->spell2[SPELL2_PATHFINDER].time * SIM_HZ) || t < (int)(s->spell2[SPELL2_PATHFINDER].time * SIM_HZ) - 2) S2_FAIL("Pathfinder lasts %d steps", t);
	{                                                    /* under it the ground no longer changes the speed; without it, it does */
		int sq = SU(F)->sy * w->gw + SU(F)->sx, g0 = w->ground[sq], gv, sp0 = -1, same = 1, varies = 0, base;
		uint16_t fx = SU(F)->fx2;
		SU(F)->fx2 &= (uint16_t)~FX2_PATH; base = -1;
		for (gv = 0; gv < 256; gv++) { w->ground[sq] = (uint8_t)gv; if (base < 0) base = simSpeedPerTick(s, SU(F)); else if (simSpeedPerTick(s, SU(F)) != base) varies = 1; }
		SU(F)->fx2 = fx;
		for (gv = 0; gv < 256; gv++) { w->ground[sq] = (uint8_t)gv; if (sp0 < 0) sp0 = simSpeedPerTick(s, SU(F)); else if (simSpeedPerTick(s, SU(F)) != sp0) same = 0; }
		w->ground[sq] = (uint8_t)g0;
		if (varies && !same) S2_FAIL("Pathfinder: the ground still changes the speed under it");   /* (a kind the ground never changes shows nothing) */
	}
	SU(F)->fx2Until[FX2T_PATH] = s->tick + 1; spSteps(s, 2);
	if (SU(F)->fx2 & FX2_PATH) S2_FAIL("Pathfinder did not wear off");
	S2FULL(); m0 = SU(D[0])->mana;
	for (y = s2by; y < s2by + 6; y++) for (x = s2bx; x < s2bx + 6; x++) if (!s->occ[y * w->gw + x]) goto empty;
	empty:
	if (y < s2by + 6) { spCast(s, D[0], SPELL2_PATHFINDER, x, y); if (SU(D[0])->mana < m0) S2_FAIL("Pathfinder on open ground took mana"); }
	SU(F)->fx2 = FX2_SPIRIT | FX2_DARK; SU(F)->fx2Until[FX2T_SPIRIT] = SU(F)->fx2Until[FX2T_DARK] = s->tick + 10000; m0 = SU(D[0])->mana;
	spCast(s, D[0], SPELL2_PATHFINDER, SU(F)->sx, SU(F)->sy);
	if ((SU(F)->fx2 & FX2_PATH) || SU(D[0])->mana < m0) S2_FAIL("Pathfinder on one with two spells");
	SU(F)->fx2 = 0; memset(SU(F)->fx2Until, 0, sizeof SU(F)->fx2Until);
	cnt[1]++;
	/* The Eye: on the caster; another owner's mine within 6 is seen, one farther off is not; at its end every spell on the caster ends */
	{
		int near = -1, far = -1, dx;
		for (dx = 4; dx <= 6 && near < 0; dx++) if (SU(D[0])->sx + dx < w->gw) near = simPlaceSet2(s, 2, WW2_TRIP, SU(D[0])->sx + dx, SU(D[0])->sy);
		for (dx = 8; dx <= 12 && far < 0; dx++) if (SU(D[0])->sx + dx < w->gw) far = simPlaceSet2(s, 2, WW2_TRIP, SU(D[0])->sx + dx, SU(D[0])->sy);
		S2FULL(); m0 = SU(D[0])->mana; spSteps(s, 1);
		if (near >= 0 && simSeesMine2(s, 1, near)) S2_FAIL("another's mine seen without The Eye");
		if ((r = simOrderCast2(s, 1, D[0], SPELL2_EYE, -1, -1)) || !(SU(D[0])->fx2 & FX2_EYE) || SU(D[0])->mana != m0 - s->spell2[SPELL2_EYE].mana) S2_FAIL("The Eye: answer %d, spells %#x, mana %d", r, SU(D[0])->fx2, SU(D[0])->mana);
		SU(D[0])->fx2 |= FX2_SPIRIT; SU(D[0])->fx2Until[FX2T_SPIRIT] = s->tick + 10000;
		spSteps(s, 1);
		if (near >= 0 && !simSeesMine2(s, 1, near)) S2_FAIL("The Eye: the mine %d squares off unseen", abs(w->thing[near].x / WORLD_SQ - SU(D[0])->sx));
		if (far >= 0 && simSeesMine2(s, 1, far)) S2_FAIL("The Eye: the mine %d squares off seen", abs(w->thing[far].x / WORLD_SQ - SU(D[0])->sx));
		if (!simSeesMine2(s, 2, near >= 0 ? near : 0) && near >= 0) S2_FAIL("its owner does not see its mine");
		t = SU(D[0])->fx2Until[FX2T_EYE] - s->tick;
		if (t > (int)(s->spell2[SPELL2_EYE].time * SIM_HZ) || t < (int)(s->spell2[SPELL2_EYE].time * SIM_HZ) - 2) S2_FAIL("The Eye lasts %d steps", t);
		SU(D[0])->fx2Until[FX2T_EYE] = s->tick + 1; spSteps(s, 3);   /* the step's sight is found before its spells wear off */
		if (SU(D[0])->fx2) S2_FAIL("The Eye's end left spells %#x", SU(D[0])->fx2);
		if (near >= 0 && simSeesMine2(s, 1, near)) S2_FAIL("the mine still seen after The Eye");
		if (near >= 0) cnt[2]++;
	}
	/* Nature Seeing: for the caster's player, for its time */
	S2FULL(); m0 = SU(D[0])->mana;
	if (simNature2(s, 1) || (r = simOrderCast2(s, 1, D[0], SPELL2_NATURE, -1, -1)) || !simNature2(s, 1) || simNature2(s, 2) || SU(D[0])->mana != m0 - s->spell2[SPELL2_NATURE].mana)
		S2_FAIL("Nature Seeing: answer %d, mana %d", r, SU(D[0])->mana);
	spSteps(s, (int)s->spell2[SPELL2_NATURE].time * SIM_HZ - 2);
	if (!simNature2(s, 1)) S2_FAIL("Nature Seeing over early");
	spSteps(s, 3);
	if (simNature2(s, 1)) S2_FAIL("Nature Seeing did not end");
	/* Earth Form: hidden, does nothing, only Unmorph; ended by Unmorph, a blow, a spell on it, its time */
	for (k = 0; k < 4; k++) {
		int c = D[1], x0, y0, tl;
		S2CALM(); S2FULL(); m0 = SU(c)->mana;
		if ((r = simOrderCast2(s, 1, c, SPELL2_EARTHFORM, -1, -1)) || !(SU(c)->fx2 & FX2_EARTH) || S2M(SU(c)->mana, m0 - s->spell2[SPELL2_EARTHFORM].mana)) S2_FAIL("Earth Form: answer %d, spells %#x, mana %d", r, SU(c)->fx2, SU(c)->mana);
		tl = (int)(SU(c)->fx2Until[FX2T_EARTH] - s->tick);
		SU(c)->struck = 0;                                 /* no blow of its own lately to uncover it */
		if (simStealth(s, SU(c)) != 3 || !simCanUnmorph2(s, c) || simCanUnmorph2(s, D[2])) S2_FAIL("Earth Form: stealth %d, may turn back %d", simStealth(s, SU(c)), simCanUnmorph2(s, c));
		if (simMayCast2(s, c, SPELL2_PATHFINDER) != SIM_CANNOT) S2_FAIL("a tree may cast");
		x0 = SU(c)->sx; y0 = SU(c)->sy;
		lsSelect(s, c, c + 1); simOrderMove(s, 1, s2bx + 5, s2by + 5); SU(c)->selected = 0;
		SU(E)->stunUntil = 0;
		spSteps(s, 2 * SIM_HZ);
		if (SU(c)->sx != x0 || SU(c)->sy != y0 || SU(c)->target || SU(c)->npath || !(SU(c)->fx2 & FX2_EARTH)) S2_FAIL("a tree moved or took a target (%d,%d from %d,%d)", SU(c)->sx, SU(c)->sy, x0, y0);
		if (k == 0) { if (simOrderUnmorph2(s, 2, c) == 0 || simOrderUnmorph2(s, 1, c) || (SU(c)->fx2 & FX2_EARTH)) S2_FAIL("Unmorph"); }
		else if (k == 1) { int hp = SU(c)->hp; simHurtUnit(s, c, 1); if ((SU(c)->fx2 & FX2_EARTH) || SU(c)->hp != hp - 1) S2_FAIL("a blow did not end Earth Form"); }
		else if (k == 2) { if (spCast(s, D[0], SPELL2_PATHFINDER, SU(c)->sx, SU(c)->sy) || (SU(c)->fx2 & FX2_EARTH) || !(SU(c)->fx2 & FX2_PATH)) S2_FAIL("a spell on the tree: spells %#x", SU(c)->fx2); }
		else {
			if (tl > (int)(s->spell2[SPELL2_EARTHFORM].time * SIM_HZ) || tl < (int)(s->spell2[SPELL2_EARTHFORM].time * SIM_HZ) - 2) S2_FAIL("Earth Form lasts %d steps", tl);
			SU(c)->fx2Until[FX2T_EARTH] = s->tick + 1; spSteps(s, 2);
			if (SU(c)->fx2 & FX2_EARTH) S2_FAIL("Earth Form did not wear off");
		}
		if (simCanUnmorph2(s, c) || simStealth(s, SU(c)) == 3) S2_FAIL("after Earth Form: stealth %d", simStealth(s, SU(c)));
		SU(c)->fx2 = 0; SU(E)->stunUntil = 0xffffffffu;
	}
	cnt[3]++;
	/* Resurrection (300): one Druid alone has not the mana; three selected share it */
	S2CALM(); S2FULL();
	for (i = 0; i < s->nUnit; i++) SU(i)->selected = 0;
	if (simMayCast2(s, D[0], SPELL2_RESURRECT) != SIM_NEED_MANA) S2_FAIL("Resurrection by one Druid: %d", simMayCast2(s, D[0], SPELL2_RESURRECT));
	SU(D[0])->selected = SU(D[1])->selected = SU(D[2])->selected = 1;
	if (simGroupMana2(s, D[0], SPELL2_RESURRECT) != 300 || simMayCast2(s, D[0], SPELL2_RESURRECT)) S2_FAIL("three Druids: mana %d, answer %d", simGroupMana2(s, D[0], SPELL2_RESURRECT), simMayCast2(s, D[0], SPELL2_RESURRECT));
	SU(F)->selected = 1;                                   /* not a caster: no part in it */
	if (simGroupMana2(s, D[0], SPELL2_RESURRECT) != 300) S2_FAIL("a selected non-caster counted");
	SU(F)->selected = 0;
	SU(G[0])->selected = 1;                                /* a caster of another kind, who does not know it: no part either */
	if (simGroupMana2(s, D[0], SPELL2_RESURRECT) != 300) S2_FAIL("a selected Guru counted for a Druids' spell: %d", simGroupMana2(s, D[0], SPELL2_RESURRECT));
	SU(G[0])->selected = 0; SU(D[0])->selected = 0;        /* the caster itself not selected: alone */
	if (simGroupMana2(s, D[0], SPELL2_RESURRECT) != SU(D[0])->mana) S2_FAIL("an unselected caster joined by the selected: %d", simGroupMana2(s, D[0], SPELL2_RESURRECT));
	{                                                    /* and casting, it pays alone */
		int m1 = SU(D[1])->mana, m2 = SU(D[2])->mana, m0d = SU(D[0])->mana;
		r = simOrderCast2(s, 1, D[0], SPELL2_NATURE, -1, -1);
		if (r) S2_FAIL("Nature Seeing by an unselected Druid: answer %d", r);
		else if (SU(D[1])->mana != m1 || SU(D[2])->mana != m2 || SU(D[0])->mana != m0d - s->spell2[SPELL2_NATURE].mana || s2Joined(s) >= 0)
			S2_FAIL("an unselected caster's spell took the selected ones' mana: %d %d %d (were %d %d %d)", SU(D[0])->mana, SU(D[1])->mana, SU(D[2])->mana, m0d, m1, m2);
		S2FULL();
	}
	SU(D[0])->selected = 1;
	{
		int ex, ey, et, n1, nu;
		S2CALM(); SU(F)->stunUntil = 0xffffffffu;
		if ((E = s2Add(s, type, 2)) < 0) { cnt[0] = 2; return 0; }   /* a fresh foe to fall */
		ex = SU(E)->sx; ey = SU(E)->sy; et = SU(E)->type;
		SU(E)->stunUntil = 0; simHurtUnit(s, E, SU(E)->hp + 50);
		if (s->occ[ey * w->gw + ex]) { cnt[0] = 3; return 0; }
		if (SU(E)->state != UNIT_DYING) { cnt[0] = 3; return 0; }
		m0 = SU(D[0])->mana;
		k = simAddUnit(s, an >= 0 ? an : type, 0, ex, ey);   /* somebody on the body: nothing */
		if (k >= 0) {
			SU(k)->stunUntil = 0xffffffffu; n1 = s->nUnit;
			spCast(s, D[0], SPELL2_RESURRECT, ex, ey);
			if (s->nUnit != n1 || SU(D[0])->mana < m0 || s2Joined(s) >= 0) S2_FAIL("Resurrection where somebody stands: units %d (%d), mana %d, a chain at %d", s->nUnit, n1, SU(D[0])->mana, s2Joined(s));
			SU(k)->state = UNIT_DEAD; s->occ[ey * w->gw + ex] = 0; w->thing[SU(k)->thing].hidden = 1;
		}
		SU(D[0])->selected = SU(D[1])->selected = SU(D[2])->selected = 1;
		n1 = s->nUnit;
		if ((r = spCast(s, D[0], SPELL2_RESURRECT, ex, ey))) S2_FAIL("Resurrection: answer %d", r);
		nu = s->nUnit - 1;
		if (s->nUnit != n1 + 1 || SU(nu)->type != et || SU(nu)->owner != 1 || SU(nu)->sx != ex || SU(nu)->sy != ey || SU(nu)->hp != s->stats[et].hp || SU(nu)->mana != s->stats[et].mana || SU(E)->state != UNIT_DEAD)
			S2_FAIL("Resurrection: units %d (was %d), new type %d owner %d at %d,%d hp %d mana %d, body state %d", s->nUnit, n1, SU(nu)->type, SU(nu)->owner, SU(nu)->sx, SU(nu)->sy, SU(nu)->hp, SU(nu)->mana, SU(E)->state);
		if (S2M(SU(D[0])->mana, 0) || S2M(SU(D[1])->mana, 0) || S2M(SU(D[2])->mana, 0) || SU(D[3])->mana != s->stats[23].mana || s2Joined(s) >= 0) S2_FAIL("Resurrection's price: %d %d %d %d, chain at %d", SU(D[0])->mana, SU(D[1])->mana, SU(D[2])->mana, SU(D[3])->mana, s2Joined(s));
		simHurtUnit(s, nu, SU(nu)->hp + 50); spSteps(s, 1);
		/* four with 100, 100, 40, 100: a share of 75 each, what the third lacks taken from the fourth after it */
		S2FULL(); SU(D[2])->mana = 40;
		for (k = 0; k < 4; k++) SU(D[k])->selected = 1;
		if (SU(nu)->state == UNIT_DYING) {
			if ((r = spCast(s, D[0], SPELL2_RESURRECT, SU(nu)->sx, SU(nu)->sy))) S2_FAIL("Resurrection by four: answer %d", r);
			if (S2M(SU(D[0])->mana, 25) || S2M(SU(D[1])->mana, 25) || S2M(SU(D[2])->mana, 0) || S2M(SU(D[3])->mana, 0)) S2_FAIL("four sharing 300: %d %d %d %d", SU(D[0])->mana, SU(D[1])->mana, SU(D[2])->mana, SU(D[3])->mana);
			cnt[4]++;
		}
		for (i = 0; i < s->nUnit; i++) SU(i)->selected = 0;
		cnt[4]++;
	}
	/* Implore For Help (600): five Gurus; a new unit of the caster's player within 11 of it */
	S2CALM(); S2FULL();
	if (simMayCast2(s, G[0], SPELL2_IMPLORE) != SIM_NEED_MANA) S2_FAIL("Implore by one Guru: %d", simMayCast2(s, G[0], SPELL2_IMPLORE));
	for (k = 0; k < 5; k++) SU(G[k])->selected = 1;
	{
		int n1 = s->nUnit;
		if ((r = simOrderCast2(s, 1, G[0], SPELL2_IMPLORE, -1, -1)) && r != SIM_CANNOT) S2_FAIL("Implore: answer %d", r);
		if (!r) {
			const Unit *nu = SU(s->nUnit - 1);
			int tot = 0;
			for (k = 0; k < 5; k++) tot += SU(G[k])->mana;
			if (s->nUnit != n1 + 1 || nu->owner != 1 || (abs(nu->sx - SU(G[0])->sx) > 11 || abs(nu->sy - SU(G[0])->sy) > 11) || nu->hp != s->stats[nu->type].hp || !(s->stats[nu->type].cls == 1 || s->stats[nu->type].cls == 2) || (s->stats[nu->type].move & (WW2_MOVE_WATER | WW2_MOVE_BURROW)))
				S2_FAIL("Implore: units %d (%d), new type %d owner %d at %d,%d", s->nUnit, n1, nu->type, nu->owner, nu->sx, nu->sy);
			if (tot != 5 * s->stats[21].mana - 600 || s2Joined(s) >= 0) S2_FAIL("Implore's price: %d left", tot);
			cnt[5]++;
		} else if (s->nUnit != n1) S2_FAIL("Implore came to nothing but made a unit");
		for (i = 0; i < s->nUnit; i++) SU(i)->selected = 0;
	}
	/* Worldly Sight (350): three Ministers; the player sees every unit, stealthy too, for its time */
	S2CALM(); S2FULL();
	if (simMayCast2(s, M[0], SPELL2_WORLDLY) != SIM_NEED_MANA) S2_FAIL("Worldly Sight by one Minister");
	for (k = 0; k < 3; k++) SU(M[k])->selected = 1;
	if ((r = simOrderCast2(s, 1, M[0], SPELL2_WORLDLY, -1, -1)) || !simWorldly2(s, 1) || simWorldly2(s, 2)) S2_FAIL("Worldly Sight: answer %d", r);
	if (SU(M[0])->mana + SU(M[1])->mana + SU(M[2])->mana != 3 * s->stats[42].mana - 350) S2_FAIL("Worldly Sight's price");
	SU(D[1])->owner = 2; SU(D[1])->fx2 = FX2_EARTH; SU(D[1])->fx2Until[FX2T_EARTH] = s->tick + 100000; SU(D[1])->stunUntil = 0xffffffffu;   /* a stealthy one of another's */
	for (k = 0; k < 3; k++) SU(M[k])->owner = 3;         /* the Ministers find stealth 3: out of player 1's for the look */
	SU(D[1])->struck = 0; spSteps(s, 1);
	if (simSeenAs(s, 1, SU(D[1]))) S2_FAIL("Worldly Sight: the tree unseen");
	spSteps(s, (int)s->spell2[SPELL2_WORLDLY].time * SIM_HZ + 2);
	if (simWorldly2(s, 1)) S2_FAIL("Worldly Sight did not end");
	SU(D[1])->struck = 0;
	if (simSeenAs(s, 1, SU(D[1]))) cnt[7]++;                /* hidden again (unless another of player 1's finds it) */
	for (k = 0; k < 3; k++) SU(M[k])->owner = 1;
	SU(D[1])->owner = 1; SU(D[1])->fx2 = 0;
	for (i = 0; i < s->nUnit; i++) SU(i)->selected = 0;
	cnt[6]++;
	return 1;
}

static int lastCheck(Sim *s, const char *map, int cnt[12])
{
	World *w = s->world; int i, k, x, y, q = 0, p, t, T, n0 = s->nUnit, gx = -1, gy = -1, hand = -1, R, E, X = -1, first;
	for (i = 0; i < n0; i++) {
		const Unit *u = SU(i); const UnitStats *st = &s->stats[u->type];
		if (u->state == UNIT_DEAD) continue;
		if (u->berserk || simExploring2(s, i)) FL_FAIL("unit %d starts berserk (%d) or exploring (%d)", i, u->berserk, simExploring2(s, i));
		if (u->state != UNIT_ALIVE) continue;
		if (simCanBerserk2(s, i) != (u->type == 30 && u->owner != 0)) FL_FAIL("unit %d (type %d, owner %d): offered Berserk %d", i, u->type, u->owner, simCanBerserk2(s, i));
		if (simCanExplore2(s, i) != (u->owner != 0 && st->speed != 0 && !simGrounded2(s, i) && u->type != 28 && u->type != 29 && !simBurrowed2(s, i)))
			FL_FAIL("unit %d (type %d, owner %d): offered Explore %d", i, u->type, u->owner, simCanExplore2(s, i));
		if (simOrderBerserk2(s, u->owner == 1 ? 2 : 1, i) != -1 || simOrderExplore2(s, u->owner == 1 ? 2 : 1, i, 0) != -1) FL_FAIL("unit %d takes another player's Berserk or Explore", i);
		if (u->type != 30 && simOrderBerserk2(s, u->owner, i) != -1) FL_FAIL("unit %d (type %d) takes Berserk", i, u->type);
		if (simOrderExplore2(s, u->owner, i, 8) != -1 || simOrderExplore2(s, u->owner, i, -1) != -1) FL_FAIL("unit %d takes Explore in a ninth direction", i);
		cnt[0] += 4; cnt[1] += u->type == 30;
	}
	for (p = 8; p >= 2 && !q; p--) {                        /* a player nobody plays */
		int used = 0;
		for (i = 0; i < s->nUnit && !used; i++) used = SU(i)->owner == p && SU(i)->state != UNIT_DEAD;
		for (k = 0; k < w->nThing && !used; k++) used = w->thing[k].owner == p && (w->thing[k].kind == THING_BUILDING || w->thing[k].kind == THING_WALL);
		if (!used) q = p;
	}
	if (!q) { cnt[2] = 1; return 0; }
	s->human = q;
	for (y = 5; y < w->gh - 5 && gx < 0; y++) for (x = 6; x < w->gw - 6 && gx < 0; x++) {   /* open ground, eleven by nine, with nothing and nobody near */
		int ok = 1, dx, dy;
		for (dy = -4; dy <= 4 && ok; dy++) for (dx = -5; dx <= 5 && ok; dx++) ok = flFree(s, x + dx, y + dy) && simItemAt(s, x + dx, y + dy) < 0 && !(w->ground[(y + dy) * w->gw + x + dx] & GROUND_MINE);
		for (i = 0; i < s->nUnit && ok; i++)
			if (SU(i)->state != UNIT_DEAD && abs(SU(i)->sx - x) <= 5 + 12 && abs(SU(i)->sy - y) <= 4 + 12) ok = 0;
		if (ok) { gx = x; gy = y; }
	}
	if (gx < 0) { cnt[2] = 2; return 0; }
	for (t = 12; t <= 85 && hand < 0; t++) {
		const UnitStats *st = &s->stats[t];
		if (t != 30 && st->cls == 1 && st->speed && st->move == WW2_MOVE_NORMAL && !(st->flags & 0x40000) && st->kind == 9 && st->melee) hand = t;
	}
	if (hand < 0) FL_FAIL("no type that fights by hand");
	first = s->nUnit;

	/* ---- Berserk: a Raging Spirit and a unit of another free-standing owner that fights back */
	{
		int foe = q == 2 ? 3 : 2, hits0 = 0, sum0 = 0, hits1 = 0, sum1 = 0, cool0 = 0, cool1 = 0, took = 0, swings = 0, was, start;
		R = anNew(s, 30, q, gx - 1, gy, STANCE2_AGGRESSIVE); E = anNew(s, hand, foe, gx, gy, STANCE2_AGGRESSIVE);
		if (R < 0 || E < 0) FL_FAIL("no room for the Raging Spirit (%d) or its enemy (%d)", R, E);
		if (!simCanBerserk2(s, R) || simOrderBerserk2(s, foe, R) != -1 || SU(R)->berserk) FL_FAIL("a new Raging Spirit: offered Berserk %d, berserk %d, or it takes another player's order", simCanBerserk2(s, R), SU(R)->berserk);
		{ int N = anNew(s, 30, 0, gx + 3, gy - 3, STANCE2_EVASIVE);   /* one that is nobody's is not offered it */
		  if (N < 0 || simCanBerserk2(s, N) || simOrderBerserk2(s, 0, N) != -1) FL_FAIL("a Raging Spirit that is nobody's is offered Berserk");
		  orGone(s, N); }
		SU(E)->hp = 20000;
		for (T = 0; T < 60 * SIM_HZ && (hits0 < 6 || !took); T++) {   /* before: both strike, both are hurt */
			int eh = SU(E)->hp, rh = SU(R)->hp;
			if (!SU(R)->target) simUnitAttack(s, R, E);
			if (!SU(E)->target) simUnitAttack(s, E, R);
			simStep(s);
			if (SU(R)->state != UNIT_ALIVE || SU(E)->state != UNIT_ALIVE) FL_FAIL("the Raging Spirit or its enemy is gone before the test (%d, %d)", SU(R)->state, SU(E)->state);
			if (SU(E)->hp < eh) { hits0++; sum0 += eh - SU(E)->hp; }
			if (SU(R)->hp < rh) took++;
			if (SU(R)->cool > cool0) cool0 = SU(R)->cool;
			if (SU(R)->hp < 60) SU(R)->hp = 120;                /* the test's own hand: it lives to go berserk */
		}
		if (hits0 < 6 || !took || !cool0) FL_FAIL("before Berserk: the Spirit struck %d times (wait %d) and was hurt %d times in a minute", hits0, cool0, took);
		if (simOrderBerserk2(s, q, R) != 0) FL_FAIL("Berserk is not taken");
		start = (int)s->tick; was = SU(R)->hp;
		if (!SU(R)->berserk || SU(R)->target || simCanBerserk2(s, R) || simOrderBerserk2(s, q, R) != -1) FL_FAIL("after Berserk: berserk %d, target %d, offered again %d", SU(R)->berserk, SU(R)->target, simCanBerserk2(s, R));
		SU(R)->cool = 0;
		for (T = 0; T < 249; T++) {
			int eh = SU(E)->hp;
			if (!SU(R)->target) simUnitAttack(s, R, E);
			if (!SU(E)->target) simUnitAttack(s, E, R);
			simStep(s);
			if (SU(R)->state != UNIT_ALIVE) FL_FAIL("the berserk Spirit is gone after %d steps (250)", T + 1);
			if (SU(R)->hp != was) FL_FAIL("the berserk Spirit's life goes from %d to %d", was, SU(R)->hp);
			if (SU(E)->hp < eh) { hits1++; sum1 += eh - SU(E)->hp; }
			if (SU(E)->swing) swings++;
			if (SU(R)->cool > cool1) cool1 = SU(R)->cool;
		}
		if (!swings) FL_FAIL("nobody struck at the berserk Spirit");
		if (hits1 < 3) FL_FAIL("the berserk Spirit struck %d times in 249 steps", hits1);
		if (cool1 != cool0 * 3 / 4) FL_FAIL("the berserk Spirit waits %d between blows (%d before, so %d)", cool1, cool0, cool0 * 3 / 4);
		if (sum1 * hits0 * 2 < sum0 * hits1 * 3) FL_FAIL("the berserk Spirit's blows: %d in %d, before %d in %d (not half as much again)", sum1, hits1, sum0, hits0);
		for (T = 0; T < 3 && SU(R)->state == UNIT_ALIVE; T++) simStep(s);
		if (SU(R)->state == UNIT_ALIVE) FL_FAIL("the berserk Spirit lives on after its time (%d steps)", (int)s->tick - start);
		if ((int)s->tick - start < 250 || (int)s->tick - start > 251) FL_FAIL("the berserk Spirit dies after %d steps (250)", (int)s->tick - start);
		orGone(s, E);
		cnt[3]++;
	}

	/* ---- Explore */
	{
		int moved = 0, lx, ly, far = 0;
		X = anNew(s, hand, q, gx, gy, STANCE2_EVASIVE);
		if (X < 0) FL_FAIL("no room for the explorer");
		if (!simCanExplore2(s, X) || simExploring2(s, X)) FL_FAIL("a new unit: offered Explore %d, exploring %d", simCanExplore2(s, X), simExploring2(s, X));
		if (simOrderExplore2(s, q, X, 2) != 0 || simExploring2(s, X) != 3) FL_FAIL("Explore to the east: exploring %d", simExploring2(s, X));
		lx = SU(X)->sx; ly = SU(X)->sy;
		for (T = 0; T < 40 * SIM_HZ && moved < 12; T++) {
			simStep(s);
			if (SU(X)->state != UNIT_ALIVE) { cnt[6]++; goto ways; }   /* it met somebody: not this map */
			if (!simExploring2(s, X)) FL_FAIL("the explorer stops exploring by itself after %d squares", moved);
			if (SU(X)->sx != lx || SU(X)->sy != ly) { moved++; lx = SU(X)->sx; ly = SU(X)->sy; }
			if (SU(X)->sx - gx > far) far = SU(X)->sx - gx;
		}
		if (moved < 12) FL_FAIL("the explorer went %d squares in 40 seconds", moved);
		if (far < 4 && gx + 12 < w->gw) cnt[7]++;             /* the way east was shut: it turned */
		simUnitMove(s, X, gx, gy);
		if (simExploring2(s, X)) FL_FAIL("a move order leaves the unit exploring");
		for (T = 0; T < 60 * SIM_HZ && (SU(X)->npath || SU(X)->nx >= 0); T++) simStep(s);
		for (T = 0; T < 3 * SIM_HZ; T++) simStep(s);
		if (SU(X)->state != UNIT_ALIVE) { cnt[6]++; goto ways; }
		if (simExploring2(s, X) || abs(SU(X)->sx - gx) > 1 || abs(SU(X)->sy - gy) > 1) FL_FAIL("after the move order the unit is at %d,%d (sent to %d,%d), exploring %d", SU(X)->sx, SU(X)->sy, gx, gy, simExploring2(s, X));
		if (simOrderExplore2(s, q, X, 7) != 0 || simExploring2(s, X) != 8) FL_FAIL("Explore to the north-west: exploring %d", simExploring2(s, X));
		lsSelect(s, X, X + 1); simOrderStop(s, q); lsSelect(s, 0, 0);
		if (simExploring2(s, X)) FL_FAIL("Stop leaves the unit exploring");
		for (T = 0; T < 4 * SIM_HZ; T++) simStep(s);
		if (SU(X)->npath || SU(X)->nx >= 0) FL_FAIL("the stopped explorer walks on");
		cnt[4]++;
	}
ways:
	/* ---- way points */
	if (X >= 0 && SU(X)->state == UNIT_ALIVE) orGone(s, X);
	{
		int W, extra[16], n = 0, next, laps;
		int16_t pts[4][2];
		W = anNew(s, hand, q, gx - 4, gy - 3, STANCE2_EVASIVE);
		if (W < 0) FL_FAIL("no room for the unit with way points");
		lsSelect(s, 0, 0);
		if (simWayLimit(s, q) != 0 || simWayCheck(s, q) != SIM_WAY_TYPES) FL_FAIL("way points with nobody selected: limit %d, answer %d", simWayLimit(s, q), simWayCheck(s, q));
		lsSelect(s, W, W + 1);
		if (simWayLimit(s, q) != 4 || simWayCheck(s, q) != 0) FL_FAIL("way points for one unit: limit %d (4), answer %d", simWayLimit(s, q), simWayCheck(s, q));
		pts[0][0] = (int16_t)(gx + 4); pts[0][1] = (int16_t)(gy - 3); pts[1][0] = (int16_t)(gx + 4); pts[1][1] = (int16_t)(gy + 3);
		pts[2][0] = (int16_t)(gx - 4); pts[2][1] = (int16_t)(gy + 3); pts[3][0] = (int16_t)(gx - 2); pts[3][1] = (int16_t)gy;
		{ int16_t farp[2][2]; farp[0][0] = pts[0][0]; farp[0][1] = pts[0][1]; farp[1][0] = (int16_t)(pts[0][0] + (pts[0][0] + 51 < w->gw ? 51 : -51)); farp[1][1] = pts[0][1];
		  if (farp[1][0] >= 0 && farp[1][0] < w->gw && simOrderWay(s, q, (const int16_t (*)[2])farp, 2, 0) != SIM_WAY_FAR) FL_FAIL("a way point 51 squares on is taken"); }
		for (k = 0; k < 32 && n < 16; k++) {                   /* sixteen may, seventeen may not */
			int ex = gx - 5 + k % 8, ey = gy + 1 + k / 8;
			if (!flFree(s, ex, ey) || (extra[n] = anNew(s, hand, q, ex, ey, STANCE2_EVASIVE)) < 0) continue;   /* somebody of the map's has come by */
			n++;
			lsSelect(s, W, s->nUnit);
			for (i = 0; i < W; i++) SU(i)->selected = 0;
			if (simWayCheck(s, q) != (n < 16 ? 0 : SIM_WAY_MANY)) FL_FAIL("way points for %d units: answer %d", n + 1, simWayCheck(s, q));
		}
		if (n < 16) FL_FAIL("no room for the seventeen (%d)", n + 1);
		for (k = 0; k < n; k++) orGone(s, extra[k]);
		lsSelect(s, W, W + 1);
		simUnitMove(s, W, gx - 3, gy - 3); lsSelect(s, W, W + 1);
		if (simWayCheck(s, q) != SIM_WAY_MOVING || simOrderWay(s, q, (const int16_t (*)[2])pts, 4, 0) != SIM_WAY_MOVING) FL_FAIL("way points for a unit on its way: answer %d", simWayCheck(s, q));
		for (T = 0; T < 10 * SIM_HZ && (SU(W)->npath || SU(W)->nx >= 0); T++) simStep(s);
		if (simOrderExplore2(s, q, W, 0) != 0) FL_FAIL("Explore is refused before the way points");
		lsSelect(s, W, W + 1);
		if (SU(W)->npath || SU(W)->nx >= 0) { for (T = 0; T < 3 * SIM_HZ && SU(W)->nx >= 0; T++) simStep(s); lsSelect(s, W, W + 1); simOrderStop(s, q); for (T = 0; T < SIM_HZ; T++) simStep(s); simOrderExplore2(s, q, W, 0); }
		if (simOrderWay(s, q, (const int16_t (*)[2])pts, 4, 0) != 0) FL_FAIL("four way points are refused (%d)", simWayCheck(s, q));
		if (simExploring2(s, W) || SU(W)->wayN != 4) FL_FAIL("after four way points: exploring %d, way points %d", simExploring2(s, W), SU(W)->wayN);
		lsSelect(s, 0, 0);
		for (T = 0, next = 0; T < 120 * SIM_HZ && next < 4; T++) {
			simStep(s);
			if (SU(W)->state != UNIT_ALIVE) { cnt[6]++; return 0; }   /* the map's own troops came by: not this map */
			for (k = 0; k < 4; k++)
				if (SU(W)->nx < 0 && SU(W)->sx == pts[k][0] && SU(W)->sy == pts[k][1] && !SU(W)->npath) { if (k == next) next++; else if (k > next) FL_FAIL("way point %d is reached before way point %d", k + 1, next + 1); }
		}
		if (next < 4) FL_FAIL("only %d of four way points are reached in two minutes (at %d,%d)", next, SU(W)->sx, SU(W)->sy);
		for (T = 0; T < 2 * SIM_HZ; T++) simStep(s);
		if (SU(W)->state != UNIT_ALIVE) { cnt[6]++; return 0; }   /* the map's own troops came by */
		if (SU(W)->wayN || SU(W)->npath || SU(W)->nx >= 0 || SU(W)->sx != pts[3][0] || SU(W)->sy != pts[3][1]) FL_FAIL("after its last way point the unit is at %d,%d with %d way points left", SU(W)->sx, SU(W)->sy, SU(W)->wayN);
		lsSelect(s, W, W + 1);                                 /* a patrol: three points, the last its own square */
		{ int r = simOrderWay(s, q, (const int16_t (*)[2])pts, 3, 1); if (r || !SU(W)->wayLoop) FL_FAIL("a patrol is refused (%d; at %d,%d, next %d,%d, way %d, target %d, hp %d)", r, SU(W)->sx, SU(W)->sy, SU(W)->nx, SU(W)->ny, SU(W)->npath, SU(W)->target, SU(W)->hp); }
		lsSelect(s, 0, 0);
		for (T = 0, next = 0, laps = 0; T < 240 * SIM_HZ && laps < 2; T++) {
			simStep(s);
			if (SU(W)->state != UNIT_ALIVE) { cnt[6]++; return 0; }
			if (!SU(W)->wayN) FL_FAIL("the patrol ends by itself in lap %d", laps + 1);
			if (SU(W)->nx < 0 && !SU(W)->npath) {
				int ax = next == 2 ? pts[3][0] : pts[next][0], ay = next == 2 ? pts[3][1] : pts[next][1];
				if (SU(W)->sx == ax && SU(W)->sy == ay) { if (++next == 3) { next = 0; laps++; } }
			}
		}
		if (laps < 2) FL_FAIL("the patrol made %d laps in four minutes (next point %d, at %d,%d)", laps, next + 1, SU(W)->sx, SU(W)->sy);
		simUnitMove(s, W, gx, gy);
		if (SU(W)->wayN) FL_FAIL("a move order leaves the patrol's way points");
		cnt[5]++;
	}
	(void)first;
	return 0;
}
/* The game as it stands, saved and read back over the same map started afresh: every thing
 * where it was, of the same kind, type, owner, frame, drawing offsets and life, and the land
 * shut and marked the same. (Things made during play have offsets no fresh map gives them.) */
static int savedBack(const char *dir, const char *map, const char *exe, const World *w, const Sim *s)
{
	static World w2; static Sim s2; static Fog f, f2; static Ai a, a2; static Victory v, v2; static Hall hall;
	char path[64], err[256]; SaveInfo info; uint8_t *ghost; int i, bad = 0;
	size_t gsize = (size_t)s->capUnit * 16;
	snprintf(path, sizeof path, "out/sweep2-%ld.sav", (long)getpid());
	memset(&info, 0, sizeof info); info.stage = SAVE_PLAYING; info.slot = -1; info.carried = -1; snprintf(info.map, sizeof info.map, "%.63s", map);
	if (!(ghost = calloc(gsize, 1)) || fogInit(&f, w, 1, 0) || aiInit(&a, s, 1, NULL, NULL, NULL)) { printf("%-34s no memory for the save\n", map); return 1; }
	victoryInit(&v, s, 0, NULL);
	if (saveWrite(path, &info, &hall, w, s, &f, &a, &v, ghost, gsize)) { printf("%-34s could not be saved to %s\n", map, path); return 1; }
	if (worldLoad(&w2, dir, map, err, sizeof err) || simInit(&s2, &w2, exe) || fogInit(&f2, &w2, 1, 0) || aiInit(&a2, &s2, 1, NULL, NULL, NULL)) { remove(path); printf("%-34s would not start again\n", map); return 1; }
	victoryInit(&v2, &s2, 0, NULL);
	i = saveReadState(path, &w2, &s2, &f2, &a2, &v2, ghost, gsize);
	remove(path);
	if (i) { printf("%-34s its save could not be read back\n", map); return 1; }
	if (w->nThing != w2.nThing) { printf("%-34s %d things saved, %d read back\n", map, w->nThing, w2.nThing); return 1; }
	if (s->nUnit != s2.nUnit || memcmp(s->unit, s2.unit, (size_t)s->nUnit * sizeof *s->unit) || memcmp(s->magic2, s2.magic2, sizeof s->magic2) || s->ev2 != s2.ev2) { printf("%-34s the units or the spell levels read back from the save are not those saved\n", map); return 1; }
	for (i = 0; i < w->nThing; i++) {
		const Thing *p = &w->thing[i], *q = &w2.thing[i];
		if (p->x == q->x && p->y == q->y && p->kind == q->kind && p->type == q->type && p->frame == q->frame && p->ox == q->ox && p->oy == q->oy && p->owner == q->owner && s->bhp[i] == s2.bhp[i]) continue;
		if (!bad++) printf("%-34s thing %d read back from the save: kind %d/%d type %d/%d frame %d/%d offsets %d,%d/%d,%d life %d/%d\n", map, i, p->kind, q->kind, p->type, q->type, p->frame, q->frame, p->ox, p->oy, q->ox, q->oy, s->bhp[i], s2.bhp[i]);
	}
	if (memcmp(w->blocked, w2.blocked, (size_t)w->gw * w->gh) || memcmp(w->ground, w2.ground, (size_t)w->gw * w->gh)) { bad++; printf("%-34s the land read back from the save is not the land saved\n", map); }
	free(ghost);
	return bad != 0;
}

/* SWEEP_WALLS: walls, roads and bridges.
 * What the map brings: a barricade's square is shut and it has 75 life; a fence's is marked, open
 * and it has 50; every road piece's frame is one the game's road table knows and its square is
 * marked; a bridge's four squares are land (a control bridge's only while it is out), with 100
 * or 200 life; every wall piece shows the frame the game's table makes of its neighbours (all
 * 3557 on the maps do). Counted, not failed: road squares whose open neighbours lack a shoulder.
 * The speed numbers, said again here: each kind of mover on a road, in the open, in bush and in
 * trees against its own number.
 * Then pieces are put down by player 1 and 2 near a being of player 1's: a barricade shuts its
 * square and opens it again when mines have brought it down, its neighbour taking a new frame;
 * its owner's own mine does not touch it; a fence bites another owner's unit standing on it by
 * 2-7 less armour twice in 15 steps and its own owner's never; a road makes its shoulders, two
 * pieces on a square between two roads, and no blast hurts it; a control bridge is land, water
 * when drawn in, land again, its owner's alone to work, and mines bring a bridge down.
 * Last, by order: who has the Building for a thing may lay it and nobody else; a line of three
 * is paid three times and there after its time; a bridge where one fits in reach.
 * After all of it the game is saved and read back (savedBack). */
static int openRun(Sim *s, int who, int dist, int n, int *ox, int *oy)   /* n open squares in a row, the first `dist` off the unit, a road allowed on each */
{
	const World *w = s->world; const Unit *u = &s->unit[who];
	int x, y, i;
	for (y = u->sy - dist; y <= u->sy + dist; y++)
		for (x = u->sx - dist; x <= u->sx + dist; x++) {
			if (x < 2 || y < 2 || x + n + 1 >= w->gw || y + 2 >= w->gh || (abs(x - u->sx) < dist && abs(y - u->sy) < dist)) continue;
			for (i = 0; i < n; i++) {
				int k = y * w->gw + x + i;
				if (s->occ[k] || (w->ground[k] & (GROUND_ROCKROAD | GROUND_OFFWALL | GROUND_MINE)) || !simLayRoom2(s, who, LAY2_ROAD, x + i, y) || !simLayRoom2(s, who, LAY2_BARRICADE, x + i, y) ||
				    s->occ[k - w->gw] || s->occ[k + w->gw] || w->blocked[k - w->gw] || w->blocked[k + w->gw] || (w->ground[k - w->gw] | w->ground[k + w->gw]) & (GROUND_ROCKROAD | GROUND_OFFWALL | GROUND_FOREST | GROUND_CRYSTAL)) break;
			}
			if (i < n) continue;
			if (simPathLength(s, who, x, y + 1) < 1 || simPathLength(s, who, x, y + 1) > 3 * dist + 6) continue;
			*ox = x; *oy = y;
			return 1;
		}
	return 0;
}

static int piecesOn(const World *w, int x, int y, int type)
{
	int i, n = 0;
	for (i = 0; i < w->nThing; i++) n += w->thing[i].kind == THING_WALL && (int)w->thing[i].type == type && w->thing[i].x / WORLD_SQ == x && w->thing[i].y / WORLD_SQ == y;
	return n;
}

static int speedWant(const Sim *s, const Unit *u, int road, int ground)   /* ground: 0 open, 1 bush, 2 trees */
{
	static const int by[3][3] = { { 0, -1, -2 }, { -1, -2, 0 }, { -2, 0, 1 } }, onRoad[3] = { 1, 3, -3 };
	int mv = s->stats[u->type].move, k = mv == 1 ? 0 : mv == 2 ? 1 : mv == 4 ? 2 : -1, level = s->stats[u->type].speed;
	if (k >= 0) level += by[k][ground] + (road ? onRoad[k] : 0);
	if (level > 9) level = 9;
	if (level < 4) level = 4;
	return (level - 3) * 105;
}

static int wallsCheck(Sim *s, const char *map, int cnt[24])
{
	World *w = s->world; Unit *u; int i, who, t, x, y, k;
	s->human = 1;
	for (i = 0; i < w->nThing; i++) {
		const Thing *th = &w->thing[i];
		int tx = th->x / WORLD_SQ, ty = th->y / WORLD_SQ, sq = ty * w->gw + tx, f;
		if (th->kind == THING_BRIDGE) {
			int dx, dy, out = th->type == WW2_BRIDGE || th->frame;
			cnt[th->type == WW2_CONTROL ? 4 : 3]++;
			if (th->type != WW2_BRIDGE && th->type != WW2_CONTROL) SET_FAIL("thing %d: a bridge of type %d", i, th->type);
			if (s->bhp[i] != (th->type == WW2_CONTROL ? 200 : 100)) SET_FAIL("thing %d: a bridge with %d life", i, s->bhp[i]);
			for (dy = 0; dy < 2; dy++) for (dx = 0; dx < 2; dx++) {
				int q = (ty + dy) * w->gw + tx + dx;
				if (tx + dx >= w->gw || ty + dy >= w->gh) continue;
				if (out && (w->blocked[q] || (w->ground[q] & GROUND_WATER))) SET_FAIL("thing %d: the bridge's square %d,%d is not land", i, tx + dx, ty + dy);
				if (!out && simBridgeAt2(s, tx + dx, ty + dy) == i && (w->under[q] & WORLD_UNDER_WATER) && !(w->ground[q] & GROUND_WATER)) {
					int j, held = 0;
					for (j = 0; j < w->nThing; j++) held |= j != i && w->thing[j].kind == THING_BRIDGE && (w->thing[j].type == WW2_BRIDGE || w->thing[j].frame) && tx + dx >= w->thing[j].x / WORLD_SQ && ty + dy >= w->thing[j].y / WORLD_SQ && tx + dx < w->thing[j].x / WORLD_SQ + 2 && ty + dy < w->thing[j].y / WORLD_SQ + 2;
					if (!held) SET_FAIL("thing %d: the drawn-in control bridge's square %d,%d is land", i, tx + dx, ty + dy);
				}
			}
			continue;
		}
		if (th->kind != THING_WALL) continue;
		if (th->type == WW2_BARRICADE || th->type == WW2_FENCE) {
			cnt[th->type == WW2_FENCE]++;
			if (th->type == WW2_BARRICADE ? !w->blocked[sq] : !(w->ground[sq] & GROUND_OFFWALL)) SET_FAIL("thing %d: the wall piece's square %d,%d is not marked", i, tx, ty);
			if (s->bhp[i] != (th->type == WW2_BARRICADE ? 75 : 50)) SET_FAIL("thing %d: a wall piece with %d life", i, s->bhp[i]);
			f = simWallFrame2(s, tx, ty, th->type);
			if (th->frame != f && th->frame != f + 1) SET_FAIL("thing %d: the wall piece at %d,%d shows frame %d; its neighbours make %d", i, tx, ty, th->frame, f);
		}
		if (th->type == WW2_ROAD_HUMAN || th->type == WW2_ROAD_YAVAUN) {
			static const int dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 }, bit[4] = { 4, 8, 1, 2 };
			int d, b = simRoadBits2(s, tx, ty, th->type);
			cnt[2]++;
			if (!b) SET_FAIL("thing %d: a road piece at %d,%d with frame %d, which the game's table does not have", i, tx, ty, th->frame);
			if (!(w->ground[sq] & GROUND_ROCKROAD)) SET_FAIL("thing %d: the road piece's square %d,%d is not marked", i, tx, ty);
			if (b == 15) for (d = 0; d < 4; d++) {
				int nx = tx + dx[d], ny = ty + dy[d], q = ny * w->gw + nx;
				if (nx < 0 || ny < 0 || nx >= w->gw || ny >= w->gh || w->blocked[q] || (w->ground[q] & (GROUND_WATER | GROUND_FOREST | GROUND_CRYSTAL))) continue;
				if (!(simRoadBits2(s, nx, ny, th->type) & bit[d])) cnt[6]++;
			}
		}
	}
	for (i = 0; i < s->nUnit; i++) {                       /* the speed numbers */
		Unit v = s->unit[i];
		int road, ground, got;
		if (v.state != UNIT_ALIVE || v.owner < 1 || v.owner > 8 || !s->stats[v.type].speed || v.type < 12) continue;
		v.nx = -1; v.bio = 0; v.effect = 0;
		for (y = 0; y < w->gh; y += 3) for (x = (y / 3) % 3; x < w->gw; x += 3) {
			int q = y * w->gw + x, p = w->plant[q], pf = p >= 0 && w->thing[p].kind == THING_PLANT ? w->thing[p].frame : -1;
			road = (w->ground[q] & GROUND_ROCKROAD) != 0;
			ground = w->ground[q] & GROUND_FOREST ? 2 : (pf >= 9 && pf <= 59) || (pf >= 90 && pf <= 92) ? 1 : 0;
			v.sx = (int16_t)x; v.sy = (int16_t)y;
			got = simSpeedPerTick(s, &v);
			if (got != speedWant(s, &v, road, ground) && got != speedWant(s, &v, road, ground) - 105 && got != speedWant(s, &v, road, ground) - 210)   /* less for hunger, which this does not look into */
				SET_FAIL("unit %d (type %d, mover %d) at %d,%d (road %d, ground %d): speed %d, not %d", i, v.type, s->stats[v.type].move, x, y, road, ground, got, speedWant(s, &v, road, ground));
			cnt[7 + (road ? 0 : 1 + ground)]++;
		}
		break;                                              /* one unit a map: enough squares */
	}
	if ((who = useSubject(s, -1)) < 0) return 0;
	u = &s->unit[who];
	/* laying by order comes first, while everybody is whole */
	{
		static const int need[5] = { 1, 2, 3, 1, 2 };
		int what;
		for (what = LAY2_ROAD; what <= LAY2_CONTROL; what++) {
			int b = -1, j, price, but = 0, r, tx = -1, ty = -1, began, n = what <= LAY2_FENCE ? 3 : 1, type;
			long res0, but0;
			for (j = 0; j < s->nUnit && b < 0; j++) {
				const Unit *v = &s->unit[j];
				int c;
				if (v->owner != 1 || v->state != UNIT_ALIVE || s->stats[v->type].cls != 1 || !s->stats[v->type].speed || v->in[2]) continue;
				c = simSkill2(s, v, 2);
				if (c < need[what]) { if (simMayLay2(s, j, what) != SIM_CANNOT) SET_FAIL("unit %d (Building %d) may lay thing %d", j, c, what); continue; }
				b = j;
			}
			if (b < 0) continue;
			price = simLayPrice2(s, what, &but);
			if (price < 1) SET_FAIL("thing %d has no price", what);
			s->resources[1] = 0;
			if (simMayLay2(s, b, what) != SIM_NEED_RESOURCES) SET_FAIL("unit %d may lay thing %d with nothing to pay", b, what);
			s->resources[1] = 9000; s->butanium[1] = but;
			if (simMayLay2(s, b, what)) SET_FAIL("unit %d may not lay thing %d (%d)", b, what, simMayLay2(s, b, what));
			if (what <= LAY2_FENCE) { if (!openRun(s, b, 2, 3, &tx, &ty)) continue; }
			else {
				int bx, by, best = 1 << 30;
				for (by = s->unit[b].sy - 6; by <= s->unit[b].sy + 6; by++) for (bx = s->unit[b].sx - 6; bx <= s->unit[b].sx + 6; bx++) {
					int d = (bx - s->unit[b].sx) * (bx - s->unit[b].sx) + (by - s->unit[b].sy) * (by - s->unit[b].sy);
					if (d < best && d > 8 && simLayRoom2(s, b, what, bx, by)) { best = d; tx = bx; ty = by; }
				}
				if (tx < 0) continue;
			}
			if (but) { s->butanium[1] = 0; if (simOrderLay2(s, 1, b, what, tx, ty) != SIM_NEED_BUTANIUM) SET_FAIL("unit %d: thing %d ordered without its butanium", b, what); s->butanium[1] = but; }
			if (simOrderLay2(s, 2, b, what, tx, ty) != SIM_CANNOT) SET_FAIL("unit %d took a laying order from another player", b);
			res0 = s->resources[1]; but0 = s->butanium[1];
			if ((r = simOrderLayLine2(s, 1, b, what, tx, ty, tx + n - 1, ty))) SET_FAIL("unit %d: laying thing %d at %d,%d refused (%d)", b, what, tx, ty, r);
			began = -1;
			for (t = 0; t < 240 * SIM_HZ && s->unit[b].state == UNIT_ALIVE && s->unit[b].job == JOB_LAY; t++) {
				s->unit[b].hp = s->stats[s->unit[b].type].hp;       /* it is not to die at work in this test */
				simStep(s);
				if (began < 0 && s->resources[1] != res0) began = t;
			}
			if (s->unit[b].state != UNIT_ALIVE) continue;
			if (began < 0) { cnt[17]++; continue; }                 /* it could not get beside the square: nothing paid, nothing laid */
			type = what == LAY2_BARRICADE ? WW2_BARRICADE : what == LAY2_FENCE ? WW2_FENCE : simSide2(s->unit[b].type) <= 2 ? WW2_ROAD_YAVAUN : WW2_ROAD_HUMAN;
			if (what <= LAY2_FENCE) {
				int laid = 0;
				for (j = 0; j < n; j++) laid += what == LAY2_ROAD ? simRoadBits2(s, tx + j, ty, type) == 15 : simPieceAt2(s, tx + j, ty, type) >= 0 && w->thing[simPieceAt2(s, tx + j, ty, type)].owner == 1;
				if (!laid) SET_FAIL("unit %d: nothing of thing %d lies from %d,%d after the order", b, what, tx, ty);
				if (res0 - s->resources[1] != (long)price * laid && res0 - s->resources[1] != (long)price * (laid + 1)) SET_FAIL("unit %d: %d pieces of thing %d cost %ld, not %d each", b, laid, what, res0 - s->resources[1], price);
				if (laid == n) cnt[18]++;
				else if (what == LAY2_ROAD && !s->unit[b].target && simLayRoom2(s, b, what, tx + laid, ty)) SET_FAIL("unit %d: the road stopped after %d of %d pieces with room for the next at %d,%d", b, laid, n, tx + laid, ty);
			} else {
				k = simBridgeAt2(s, tx, ty);
				if (res0 - s->resources[1] != price || but0 - s->butanium[1] != but) SET_FAIL("unit %d: thing %d cost %ld resources and %ld butanium, not %d and %d", b, what, res0 - s->resources[1], but0 - s->butanium[1], price, but);
				if (k < 0) { cnt[17]++; continue; }                 /* somebody stepped onto it meanwhile */
				if (w->thing[k].owner != 1 || w->thing[k].type != (what == LAY2_BRIDGE ? WW2_BRIDGE : WW2_CONTROL) || (what == LAY2_CONTROL && !w->thing[k].frame)) SET_FAIL("unit %d: thing %d is not at %d,%d after the order", b, what, tx, ty);
			}
			if (t - began < 20) SET_FAIL("unit %d: thing %d took %d steps", b, what, t - began);
			cnt[11 + what]++;
		}
	}
	if (u->state != UNIT_ALIVE) return 1;
	u->hp = s->stats[u->type].hp; u->stunUntil = 0;
	x = y = -1;
	{ int d; for (d = 3; d <= 8 && !openRun(s, who, d, 5, &x, &y); d++) { } if (d > 8) { cnt[23] = 1; return 1; } }
	{	/* barricades: A at x, B at x + 1 */
		int a = simPlaceSet2(s, 2, WW2_BARRICADE, x, y), fa, b, m, n;
		if (a < 0) SET_FAIL("no barricade could be put at %d,%d", x, y);
		fa = w->thing[a].frame;
		if (!w->blocked[y * w->gw + x] || s->bhp[a] != 75) SET_FAIL("the new barricade at %d,%d: shut %d, life %d", x, y, w->blocked[y * w->gw + x], s->bhp[a]);
		if (simPlaceSet2(s, 2, WW2_BARRICADE, x, y) >= 0 || simPlaceSet2(s, 2, WW2_FENCE, x, y) >= 0) SET_FAIL("two wall pieces on %d,%d", x, y);
		if ((b = simPlaceSet2(s, 2, WW2_BARRICADE, x + 1, y)) < 0) SET_FAIL("no barricade could be put at %d,%d", x + 1, y);
		if (w->thing[a].frame == fa || w->thing[a].frame == w->thing[b].frame || w->thing[a].frame != simWallFrame2(s, x, y, WW2_BARRICADE) || w->thing[b].frame != simWallFrame2(s, x + 1, y, WW2_BARRICADE))
			SET_FAIL("two barricades side by side show frames %d and %d (alone: %d)", w->thing[a].frame, w->thing[b].frame, fa);
		if ((m = simPlaceSet2(s, 2, WW2_REMOTE, x, y + 1)) >= 0) {   /* its owner's mine */
			simDetonate2(s, 2, m);
			if (s->bhp[a] != 75 || s->bhp[b] != 75) SET_FAIL("player 2's mine hurt player 2's barricades (%d, %d)", s->bhp[a], s->bhp[b]);
		}
		for (n = 0; n < 40 && w->thing[a].kind == THING_WALL; n++) {   /* another's, until it is down */
			int was = s->bhp[a];
			if ((m = simPlaceSet2(s, 1, WW2_REMOTE, x, y + 1)) < 0) break;
			u->hp = 400;
			simDetonate2(s, 1, m);
			if (w->thing[a].kind == THING_WALL && s->bhp[a] > was) SET_FAIL("a blast mended the barricade");
		}
		if (n == 40) SET_FAIL("40 mines did not bring the barricade at %d,%d down (%d left)", x, y, s->bhp[a]);
		if (w->thing[a].kind == THING_WALL) { cnt[23] = 2; return 1; }   /* no room for the mine any more */
		if (w->blocked[y * w->gw + x]) SET_FAIL("the square %d,%d stays shut after its barricade fell", x, y);
		if (w->thing[b].kind == THING_WALL && w->thing[b].frame != fa) SET_FAIL("the barricade left alone shows frame %d, not %d", w->thing[b].frame, fa);
		cnt[19]++;
	}
	if (u->state != UNIT_ALIVE) return 1;
	{	/* a road at x + 3 and its shoulders; a second two squares on */
		int rx = x + 3, r1, r2, m, things;
		if (simPieceAt2(s, rx - 1, y, WW2_BARRICADE) >= 0 || !simLayRoom2(s, who, LAY2_ROAD, rx, y) || !simLayRoom2(s, who, LAY2_ROAD, rx + 2, y)) { cnt[23] = 3; return 1; }   /* x + 2 .. x + 4 were found open; the blasts may have changed that */
		if ((r1 = simPlaceSet2(s, 1, WW2_ROAD_HUMAN, rx, y)) < 0) SET_FAIL("no road could be put at %d,%d", rx, y);
		if (simRoadBits2(s, rx, y, WW2_ROAD_HUMAN) != 15 || !(w->ground[y * w->gw + rx] & GROUND_ROCKROAD)) SET_FAIL("the road at %d,%d is not a road", rx, y);
		if (simRoadBits2(s, rx, y - 1, WW2_ROAD_HUMAN) != 4 || simRoadBits2(s, rx, y + 1, WW2_ROAD_HUMAN) != 1 || simRoadBits2(s, rx - 1, y, WW2_ROAD_HUMAN) != 2 || simRoadBits2(s, rx + 1, y, WW2_ROAD_HUMAN) != 8)
			SET_FAIL("the road at %d,%d has shoulders %d %d %d %d", rx, y, simRoadBits2(s, rx, y - 1, WW2_ROAD_HUMAN), simRoadBits2(s, rx + 1, y, WW2_ROAD_HUMAN), simRoadBits2(s, rx, y + 1, WW2_ROAD_HUMAN), simRoadBits2(s, rx - 1, y, WW2_ROAD_HUMAN));
		if (simPlaceSet2(s, 1, WW2_ROAD_HUMAN, rx, y) >= 0) SET_FAIL("a road on a road at %d,%d", rx, y);
		if ((r2 = simPlaceSet2(s, 1, WW2_ROAD_HUMAN, rx + 2, y)) < 0) SET_FAIL("no road could be put at %d,%d", rx + 2, y);
		if (simRoadBits2(s, rx + 1, y, WW2_ROAD_HUMAN) != 10 || piecesOn(w, rx + 1, y, WW2_ROAD_HUMAN) != 2) SET_FAIL("the square between two roads has sides %d in %d pieces", simRoadBits2(s, rx + 1, y, WW2_ROAD_HUMAN), piecesOn(w, rx + 1, y, WW2_ROAD_HUMAN));
		if (simPlaceSet2(s, 1, WW2_ROAD_HUMAN, rx + 1, y) < 0 || simRoadBits2(s, rx + 1, y, WW2_ROAD_HUMAN) != 15 || piecesOn(w, rx + 1, y, WW2_ROAD_HUMAN) != 1) SET_FAIL("a road laid between two roads: sides %d in %d pieces", simRoadBits2(s, rx + 1, y, WW2_ROAD_HUMAN), piecesOn(w, rx + 1, y, WW2_ROAD_HUMAN));
		things = piecesOn(w, rx, y, WW2_ROAD_HUMAN) + piecesOn(w, rx, y + 1, WW2_ROAD_HUMAN);
		if ((m = simPlaceSet2(s, 2, WW2_REMOTE, rx, y + 1)) >= 0) {
			u->hp = 400; simDetonate2(s, 2, m);
			if (piecesOn(w, rx, y, WW2_ROAD_HUMAN) + piecesOn(w, rx, y + 1, WW2_ROAD_HUMAN) != things) SET_FAIL("a blast took a road piece at %d,%d", rx, y);
		}
		cnt[20]++;
	}
	if (u->state != UNIT_ALIVE) return 1;
	{	/* a fence under the being: another owner's bites, its own does not */
		int fx = -1, fy = -1, f, round;
		for (round = 0; round < 2 && openNear(s, who, 1, 0, &fx, &fy); round++) {
			int owner = round ? 1 : 2, arm, hp0, lo, hi;
			if ((f = simPlaceSet2(s, owner, WW2_FENCE, fx, fy)) < 0) break;
			if (w->blocked[fy * w->gw + fx] || !(w->ground[fy * w->gw + fx] & GROUND_OFFWALL) || s->bhp[f] != 50) SET_FAIL("the new fence at %d,%d: shut %d, life %d", fx, fy, w->blocked[fy * w->gw + fx], s->bhp[f]);
			{ int j; for (j = 0; j < s->nUnit; j++) s->unit[j].selected = j == who; }
			u->stance = 3;                                    /* it is to stand there whatever comes */
			simOrderMove(s, 1, fx, fy);
			for (t = 0; t < 10 * SIM_HZ && u->state == UNIT_ALIVE && !(u->sx == fx && u->sy == fy && u->nx < 0); t++) { u->hp = 400; simStep(s); }
			if (u->state != UNIT_ALIVE || u->sx != fx || u->sy != fy) break;
			while (s->tick % 15) { u->hp = 400; simStep(s); }
			u->hp = 400; u->hitBy = 0; hp0 = u->hp; arm = simArmour2(s, u);
			for (t = 0; t < 30; t++) simStep(s);
			if (u->state != UNIT_ALIVE || u->sx != fx || u->sy != fy || w->thing[f].kind != THING_WALL) break;
			if (u->hitBy) { cnt[17]++; break; }               /* somebody struck it meanwhile: nothing to be said */
			lo = 4 * (2 - arm > 0 ? 2 - arm : 0); hi = 4 * (7 - arm > 0 ? 7 - arm : 0);
			if (owner == 1 ? hp0 != u->hp : hp0 - u->hp < lo || hp0 - u->hp > hi) SET_FAIL("unit %d (armour %d) stood 30 steps on player %d's fence and lost %d", who, arm, owner, hp0 - u->hp);
			cnt[21]++;
			simOrderMove(s, 1, x + 2, y + 1);                  /* off it again */
			for (t = 0; t < 4 * SIM_HZ && u->state == UNIT_ALIVE && u->sx == fx && u->sy == fy; t++) { u->hp = 400; simStep(s); }
		}
	}
	/* bridges: anywhere on the map one fits over water */
	{
		int bx = -1, by = -1, c, b, m, n, dx, dy, wet = 0;
		for (y = 1; y < w->gh - 2 && bx < 0; y++)
			for (x = 1; x < w->gw - 2 && bx < 0; x++)
				if (simLayRoom2(s, who, LAY2_BRIDGE, x, y) && (w->ground[y * w->gw + x] & w->ground[y * w->gw + x + 1] & w->ground[(y + 1) * w->gw + x] & w->ground[(y + 1) * w->gw + x + 1] & GROUND_WATER)) { bx = x; by = y; }
		if (bx < 0) return 2;
		if ((c = simPlaceSet2(s, 1, WW2_CONTROL, bx, by)) < 0) SET_FAIL("no control bridge could be put at %d,%d", bx, by);
		if (!w->thing[c].frame || s->bhp[c] != 200) SET_FAIL("the new control bridge: frame %d, life %d", w->thing[c].frame, s->bhp[c]);
		if (simPlaceSet2(s, 1, WW2_BRIDGE, bx + 1, by) >= 0) SET_FAIL("a bridge on a bridge at %d,%d", bx + 1, by);
		for (n = 0; n < 3; n++) {
			wet = 0;
			for (dy = 0; dy < 2; dy++) for (dx = 0; dx < 2; dx++) wet += (w->ground[(by + dy) * w->gw + bx + dx] & GROUND_WATER) != 0;
			if (wet != (n == 1 ? 4 : 0)) SET_FAIL("the control bridge at %d,%d, worked %d times, has %d squares of water", bx, by, n, wet);
			if (simToggleBridge2(s, 2, c) != -1) SET_FAIL("player 2 worked player 1's control bridge");
			if (n < 2 && simToggleBridge2(s, 1, c)) SET_FAIL("player 1 could not work its control bridge");
		}
		if ((b = simPlaceSet2(s, 2, WW2_BRIDGE, bx + 2, by)) >= 0 || (b = simPlaceSet2(s, 2, WW2_BRIDGE, bx, by + 2)) >= 0 || (b = simPlaceSet2(s, 2, WW2_BRIDGE, bx - 2, by)) >= 0) {
			int qx = w->thing[b].x / WORLD_SQ, qy = w->thing[b].y / WORLD_SQ, wasWater = 0;
			if (simToggleBridge2(s, 1, b) != -1 || simToggleBridge2(s, 2, b) != -1) SET_FAIL("a plain bridge was worked like a control bridge");
			for (dy = 0; dy < 2; dy++) for (dx = 0; dx < 2; dx++) { wasWater += (w->under[(qy + dy) * w->gw + qx + dx] & WORLD_UNDER_WATER) != 0; if (w->ground[(qy + dy) * w->gw + qx + dx] & GROUND_WATER) SET_FAIL("the new bridge at %d,%d has water on it", qx, qy); }
			for (n = 0; n < 60 && w->thing[b].kind == THING_BRIDGE; n++) {
				if ((m = simPlaceSet2(s, 1, WW2_REMOTE, qx, qy)) < 0) break;
				simDetonate2(s, 1, m);
			}
			if (w->thing[b].kind == THING_BRIDGE) SET_FAIL("%d mines did not bring the bridge at %d,%d down (%d left)", n, qx, qy, s->bhp[b]);
			wet = 0;
			for (dy = 0; dy < 2; dy++) for (dx = 0; dx < 2; dx++) wet += (w->ground[(qy + dy) * w->gw + qx + dx] & GROUND_WATER) != 0;
			if (wet != wasWater) SET_FAIL("the fallen bridge at %d,%d left %d squares of water, %d before it", qx, qy, wet, wasWater);
			if (w->thing[c].kind != THING_BRIDGE) SET_FAIL("player 1's mines brought player 1's control bridge down");
			cnt[22]++;
		}
		cnt[16]++;
	}
	return 3;
}

#define USE_FAIL(...) do { printf("%-34s ", map); printf(__VA_ARGS__); printf("\n"); return -1; } while (0)
static int useCheck(Sim *s, const char *map, int tried[ITEM2_KINDS], int *thrown, int *nearNo)
{
	static const uint8_t bombs[5] = { ITEM2_POISON, ITEM2_CHEMICAL, ITEM2_OIL, ITEM2_CRYO, ITEM2_DEFOLIATE };
	World *w = s->world; Unit *u; int who, j, n = 0, a, k, t, b;
	s->human = 1;
	if ((who = useSubject(s, -1)) < 0) return 0;
	u = &s->unit[who];
	/* held: armour, rations, tools */
	a = simArmour2(s, u);
	if ((j = simGiveItem2(s, who, ITEM2_ARMOUR, 0)) < 0 || simArmour2(s, u) != a + 1) USE_FAIL("unit %d: Shield Armor in hand, armour %d -> %d", who, a, simArmour2(s, u));
	if (simItemUse2(s, who, j) || simOrderUse2(s, 1, who, j, u->sx, u->sy) != -1 || !u->item[j]) USE_FAIL("unit %d: Shield Armor was used", who);
	if (simOrderDrop(s, 1, who) || simArmour2(s, u) != a) USE_FAIL("unit %d: Shield Armor put down, armour %d, was %d", who, simArmour2(s, u), a);
	tried[ITEM2_ARMOUR]++; n++;
	a = simEats2(s, u);
	if (simGiveItem2(s, who, ITEM2_RATIONS, 0) < 0 || simEats2(s, u) != (a ? a - 1 : 0) || simOrderDrop(s, 1, who) || simEats2(s, u) != a) USE_FAIL("unit %d: Rations: eats %d, was %d", who, simEats2(s, u), a);
	tried[ITEM2_RATIONS]++; n++;
	{
		int c = simSkill2(s, u, 3), d = simSkill2(s, u, 4), bl = simSkill2(s, u, 2), g = simExtendGains2(s, u);
		if (simGiveItem2(s, who, ITEM2_TOOLS, 0) < 0 || simSkill2(s, u, 3) != (c < 0 ? c : c + 1) || simSkill2(s, u, 4) != (d < 0 ? d : d + 1) || simSkill2(s, u, 2) != bl || simExtendGains2(s, u) != g)
			USE_FAIL("unit %d: Work Tools: construction %d (was %d), destruction %d (was %d), building %d (was %d)", who, simSkill2(s, u, 3), c, simSkill2(s, u, 4), d, simSkill2(s, u, 2), bl);
		if (simOrderDrop(s, 1, who) || simSkill2(s, u, 3) != c || simSkill2(s, u, 4) != d) USE_FAIL("unit %d: Work Tools put down and the skills did not go back", who);
		tried[ITEM2_TOOLS]++; n++;
	}
	/* Medical Kit */
	{
		int max = s->stats[u->type].hp, use;
		if ((j = simGiveItem2(s, who, ITEM2_MEDKIT, 3)) < 0) USE_FAIL("unit %d: no hand for a Medical Kit", who);
		u->hp = (uint16_t)max;
		if (simItemUse2(s, who, j) != SIM_USE_NOW || simOrderUse2(s, 1, who, j, -1, -1) != -1 || !u->item[j]) USE_FAIL("unit %d: a Medical Kit was used at full life", who);
		for (use = 0; use < 3 && max > 1; use++) {
			u->hp = 1;
			if (!u->item[j] || simOrderUse2(s, 1, who, j, -1, -1) || u->hp > max || (u->hp < 12 && u->hp != max)) USE_FAIL("unit %d: Medical Kit, use %d: life %d of %d", who, use + 1, u->hp, max);
		}
		if (max > 1 && u->item[j]) USE_FAIL("unit %d: the Medical Kit is still there after three uses", who);
		if (max <= 1) simOrderDrop(s, 1, who);
		u->hp = (uint16_t)max;
		tried[ITEM2_MEDKIT]++; n++;
	}
	if (!itemsWhole(s, map)) return -1;
	/* Teleport Device */
	{
		int x0 = u->sx, y0 = u->sy, hp = u->hp, dx, dy, done = 0;
		if ((j = simGiveItem2(s, who, ITEM2_TELEPORT, 0)) < 0 || simItemUse2(s, who, j) != SIM_USE_TELEPORT) USE_FAIL("unit %d: no hand for a Teleport Device", who);
		if (simOrderUse2(s, 1, who, j, x0, y0) != -1 || (x0 + 7 < w->gw && simOrderUse2(s, 1, who, j, x0 + 7, y0) != -1) || (y0 + 5 < w->gh && x0 + 5 < w->gw && simOrderUse2(s, 1, who, j, x0 + 5, y0 + 5) != -1) || !u->item[j] || u->sx != x0 || u->sy != y0 || u->hp != hp)
			USE_FAIL("unit %d: the Teleport Device went too far or nowhere", who);
		for (dy = -6; dy <= 6 && !done; dy++)
			for (dx = -6; dx <= 6 && !done; dx++) {
				int x = x0 + dx, y = y0 + dy, q = y * w->gw + x, open;
				if (!(dx | dy) || dx * dx + dy * dy >= 49 || x < 0 || y < 0 || x >= w->gw || y >= w->gh) continue;
				open = !w->blocked[q] && !s->occ[q] && !(w->ground[q] & (GROUND_FOREST | GROUND_WATER | GROUND_CRYSTAL));
				if ((simOrderUse2(s, 1, who, j, x, y) == 0) != open) USE_FAIL("unit %d: Teleport Device to %d,%d: square open %d, and it %s", who, x, y, open, open ? "did not go" : "went");
				if (!open) continue;
				if (u->sx != x || u->sy != y || u->item[j] || u->hp != (hp / 2 > 0 ? hp / 2 : 1) || s->occ[q] != who + 1 || s->occ[y0 * w->gw + x0] == who + 1 || u->npath || u->nx >= 0)
					USE_FAIL("unit %d: after the Teleport Device it is at %d,%d (wanted %d,%d) with life %d of %d", who, u->sx, u->sy, x, y, u->hp, hp);
				done = 1;
			}
		if (!done) simOrderDrop(s, 1, who);
		else { tried[ITEM2_TELEPORT]++; n++; }
		u->hp = (uint16_t)s->stats[u->type].hp;
	}
	if (!itemsWhole(s, map)) return -1;
	/* the bombs: in unskilled hands, then thrown by somebody with the skill */
	for (b = 0; b < 5; b++) {
		int kind = bombs[b], hp, x, y, plants = 0, thing;
		if ((who = useSubject(s, 0)) < 0) break;
		u = &s->unit[who]; u->hp = s->stats[u->type].hp; u->stunUntil = 0; hp = u->hp; x = u->sx; y = u->sy;
		if ((j = simGiveItem2(s, who, kind, 0)) < 0 || simItemUse2(s, who, j) != SIM_USE_BOMB) USE_FAIL("unit %d: no hand for bomb %d", who, kind);
		thing = u->item[j] - 1;
		if (simOrderUse2(s, 1, who, j, x + (x + 3 < w->gw ? 3 : -3), y) != SIM_USE_HERE || u->item[j] || simItemKind2(s, thing) >= 0) USE_FAIL("unit %d without the bomb skill: bomb %d did not go off in its hands", who, kind);
		if (u->hp > hp || (u->state == UNIT_ALIVE && hp - u->hp > 100)) USE_FAIL("unit %d: bomb %d in its hands, life %d -> %d", who, kind, hp, u->hp);
		if (kind == ITEM2_CHEMICAL && u->state == UNIT_ALIVE && hp - u->hp < 11 - simArmour2(s, u)) USE_FAIL("unit %d: the Chemical Bomb in its hands took %d", who, hp - u->hp);
		if (kind == ITEM2_POISON && !s->stats[u->type].eats && u->hp != hp) USE_FAIL("unit %d does not eat, and its own Poison Potion took %d", who, hp - u->hp);
		if (kind == ITEM2_CRYO && u->state == UNIT_ALIVE && u->stunUntil <= s->tick && s->stats[u->type].react) USE_FAIL("unit %d: the Cryo Bomb in its hands did not freeze it", who);
		if (kind == ITEM2_DEFOLIATE) {
			int px, py;
			for (py = y - 2; py <= y + 2; py++) for (px = x - 2; px <= x + 2; px++) if (px >= 0 && py >= 0 && px < w->gw && py < w->gh) plants += (w->ground[py * w->gw + px] & GROUND_FOREST) || (w->plant[py * w->gw + px] >= 0 && !w->thing[w->plant[py * w->gw + px]].hidden);
			if (plants) USE_FAIL("unit %d: after the Defoliate Bomb %d plants stand within two squares", who, plants);
		}
		u->stunUntil = 0;
		tried[kind]++; n++;
		if (!itemsWhole(s, map)) return -1;
	}
	for (b = 0; b < 5; b++) {
		int kind = bombs[b], x, y, thing, fuse = -1, f;
		if ((who = useSubject(s, 1)) < 0) break;
		u = &s->unit[who]; u->hp = s->stats[u->type].hp; u->stunUntil = 0; x = u->sx; y = u->sy;   /* thawed, if the last bomb froze it */
		for (k = 0; k < 8; k++) {                           /* at a square three off that is a short walk away; at its feet if there is none */
			static const int8_t ox[8] = { 3, -3, 0, 0, 3, 3, -3, -3 }, oy[8] = { 0, 0, 3, -3, 3, -3, 3, -3 };
			int px = u->sx + ox[k], py = u->sy + oy[k], len;
			if (px < 0 || py < 0 || px >= w->gw || py >= w->gh || (len = simPathLength(s, who, px, py)) < 1 || len > 6) continue;
			x = px; y = py; break;
		}
		if ((j = simGiveItem2(s, who, kind, 0)) < 0) USE_FAIL("unit %d: no hand for bomb %d", who, kind);
		thing = u->item[j] - 1;
		if (simOrderUse2(s, 1, who, j, x, y) != 0 || u->job != JOB_USE) USE_FAIL("unit %d with the bomb skill: bomb %d was not thrown", who, kind);
		for (t = 0; t < 400 && simItemKind2(s, thing) >= 0; t++) {
			simStep(s);
			for (f = 0; f < SIM_FUSES; f++) if (s->fuse2[f].thing == thing + 1) { if (fuse < 0) fuse = t; if (s->fuse2[f].x != x || s->fuse2[f].y != y || w->thing[thing].kind != THING_FEATURE || simItemAt(s, x, y) == thing) USE_FAIL("unit %d: thrown bomb %d does not lie at %d,%d out of reach", who, kind, x, y);
				if (fuse == t && (abs(u->sx - x) > (s->stats[u->type].range ? s->stats[u->type].range : 1) || abs(u->sy - y) > (s->stats[u->type].range ? s->stats[u->type].range : 1))) USE_FAIL("unit %d threw bomb %d from %d,%d at %d,%d, farther than its reach", who, kind, u->sx, u->sy, x, y); }
			if (!itemsWhole(s, map)) return -1;
		}
		if (simItemKind2(s, thing) >= 0) {                 /* it fell before it threw, or holds the thing still */
			if (s->unit[who].state != UNIT_ALIVE) continue;
			if (s->unit[who].job == JOB_USE) USE_FAIL("unit %d (type %d): bomb %d neither thrown nor given up in 400 steps: at %d,%d for %d,%d, npath %d nx %d tries %d stun %d target %d way %d", who, u->type, kind, u->sx, u->sy, x, y, u->npath, u->nx, u->tries, u->stunUntil > s->tick, u->target, simPathLength(s, who, x, y));
			if (simOrderDrop(s, 1, who)) USE_FAIL("unit %d could not put bomb %d down", who, kind);   /* no way near the square: it keeps the thing */
			(*nearNo)++;
			continue;
		}
		for (f = 0; f < SIM_FUSES; f++) if (s->fuse2[f].thing == thing + 1) USE_FAIL("unit %d: bomb %d is gone and its fuse is not", who, kind);
		if (fuse >= 0 && (t - fuse < 50 || t - fuse > 50 + 5 * 255 + 9)) USE_FAIL("unit %d: bomb %d lay %d steps", who, kind, t - fuse);
		(*thrown)++; tried[kind]++; n++;
	}
	/* Rage Potion, last: the unit dies of it */
	if ((who = useSubject(s, -1)) >= 0) {
		u = &s->unit[who]; a = simArmour2(s, u);
		if ((j = simGiveItem2(s, who, ITEM2_RAGE, 0)) < 0 || simItemUse2(s, who, j) != SIM_USE_NOW || simOrderUse2(s, 1, who, j, -1, -1) || u->item[j] || !u->rage || simArmour2(s, u) != a + 5 || u->diesAt != s->tick + 250)
			USE_FAIL("unit %d: Rage Potion: armour %d (was %d), rage %d", who, simArmour2(s, u), a, u->rage);
		for (k = 0; k < 249; k++) simStep(s);
		t = u->state == UNIT_ALIVE;
		for (k = 0; k < 4; k++) simStep(s);
		if (u->state == UNIT_ALIVE) USE_FAIL("unit %d lives %d steps after its Rage Potion", who, 253);
		(void)t;
		tried[ITEM2_RAGE]++; n++;
	}
	return itemsWhole(s, map) ? n : -1;
}

/* What the map lets nobody make (World.forbid2). Each byte of the four arrays is one unit or
 * building type's and no type has two; with the map's own bytes a forbidden unit type is trained
 * by no player, a forbidden building is in no list of the person's (the others' as before), and
 * everything else answers as it does with nothing forbidden. Leaves the simulation as it was. */
static int allowCheck(Sim *s, World *w, const char *map)
{
	static const uint8_t len[4] = { 27, 27, 24, 25 };
	static int16_t base[4096][40];
	uint8_t keep[4][27]; int human = s->human, side, k, i, T, p, nb = 0, nu = 0, asked = 0, cut = 0, cutU = 0, cutT = 0;
	memcpy(keep, w->forbid2, sizeof keep);
	for (side = 0; side < 4; side++)
		for (k = 0; k < len[side]; k++) {
			int hit = 0;
			memset(w->forbid2, 0, sizeof w->forbid2); w->forbid2[side][k] = 1;
			for (T = 0; T < 104; T++) hit += simForbidden2(s, T);
			for (T = 0; T < 40; T++) hit += simBuildingForbidden2(s, T);
			if (hit != 1) { printf("%-34s byte %d of side %d's array forbids %d types\n", map, k, side + 1, hit); return 1; }
		}
	for (k = 0; k < 16; k++)
		if (!(s->stats[s->researchUnit2[k]].special >> k & 1) && !(k == 11 && s->researchUnit2[11] == s->researchUnit2[10])) {   /* the game's table names research 10's type for 11 as well */
			printf("%-34s research %d is not what unit type %d needs\n", map, k, s->researchUnit2[k]); return 1;
		}
	memset(w->forbid2, 0, sizeof w->forbid2);
	s->human = 1;
	for (i = 0; i < s->nUnit && i < 4096; i++) for (T = 0; T < 40; T++) base[i][T] = (int16_t)simMayBuild(s, i, T);
	memcpy(w->forbid2, keep, sizeof keep);
	for (T = 0; T < 40; T++) nb += simBuildingForbidden2(s, T);
	for (T = 12; T < 104; T++) nu += simForbidden2(s, T);
	for (i = 0; i < s->nUnit && i < 4096; i++) {
		const Unit *u = &s->unit[i];
		if (u->state != UNIT_ALIVE) continue;
		for (T = 0; T < 40; T++) {
			int r = simMayBuild(s, i, T), want = u->owner == 1 && simBuildingForbidden2(s, T) ? -1 : base[i][T];
			asked++;
			if (r != want) { printf("%-34s unit %d of player %d and building type %d: %d, not %d\n", map, i, u->owner, T, r, want); return 1; }
			if (u->owner == 1 && r == -1 && (base[i][T] == 0 || base[i][T] == SIM_NEED_RESOURCES || base[i][T] == SIM_NEED_BUTANIUM || base[i][T] == SIM_NEED_SUPPLIES)) { if (!cut) { cutU = u->type; cutT = T; } cut++; }
		}
	}
	for (p = 1; p <= 8; p++)
		for (T = 12; T < 104; T++) {
			int r = simMayTrain2(s, p, T), r0;
			memset(w->forbid2, 0, sizeof w->forbid2); r0 = simMayTrain2(s, p, T); memcpy(w->forbid2, keep, sizeof keep);
			if (r != (simForbidden2(s, T) ? SIM_FORBIDDEN : r0)) { printf("%-34s player %d and unit type %d: %d (%d with nothing forbidden)\n", map, p, T, r, r0); return 1; }
		}
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i]; int r, r0, to;
		if (t->kind != THING_BUILDING || t->owner < 1 || t->owner > 8 || t->type >= 40) continue;
		for (k = 0; k < SIM_RESEARCH2; k++) {
			r = simMayResearch2(s, t->owner, i, k);
			memset(w->forbid2, 0, sizeof w->forbid2); r0 = simMayResearch2(s, t->owner, i, k); memcpy(w->forbid2, keep, sizeof keep);
			if (r != (t->owner == 1 && k < 16 && simForbidden2(s, s->researchUnit2[k]) ? -1 : r0)) { printf("%-34s building %d of player %d and research %d: %d (%d)\n", map, i, t->owner, k, r, r0); return 1; }
		}
		r = simMayGreater2(s, t->owner, i); to = s->bstats[t->type].greater;
		memset(w->forbid2, 0, sizeof w->forbid2); r0 = simMayGreater2(s, t->owner, i); memcpy(w->forbid2, keep, sizeof keep);
		if (r != (t->owner == 1 && r0 != -1 && (simBuildingForbidden2(s, t->type) || simBuildingForbidden2(s, to)) ? -1 : r0)) { printf("%-34s building %d of player %d made greater: %d (%d)\n", map, i, t->owner, r, r0); return 1; }
	}
	s->human = human;
	if (getenv("SWEEP_ALLOW")) printf("%-34s forbids %2d of 40 building types and %2d of 67 unit types; %d answers checked; %d entries gone from player 1's build lists (first: type %d from a unit of type %d)\n", map, nb, nu, asked, cut, cutT, cutU);
	return 0;
}


/* SWEEP_FORCE (with SWEEP_GOALS): a campaign map's winning state put in place, to show its goals
 * can be met at all: enemies of the races and sides to wipe and the objects to destroy gone, the
 * sides' buildings razed, creatures gone if they must be, those waiting rescued, the resources set,
 * and the leader and the things to bring walked there. Buildings to build and units to own are left. */
static void force2Place(const Sim *s, const Victory *v, const uint8_t *e, int *cx, int *cy)
{
	const World *w = s->world; int i, cls = e[2] | e[3] << 8, type = e[4] | e[5] << 8;
	*cx = v->markX; *cy = v->markY;
	if (e[7]) return;
	*cx = *cy = -1;
	for (i = 0; i < w->nThing && *cx < 0 && cls == 3; i++) { const Thing *t = &w->thing[i]; if (t->kind == THING_BUILDING && t->type == type && s->bhp[i] > 0) { *cx = t->x / WORLD_SQ + s->bstats[t->type].w / 2; *cy = t->y / WORLD_SQ + s->bstats[t->type].h / 2; } }
	for (i = 0; i < s->nUnit && *cx < 0 && (cls == 1 || cls == 2); i++) if (simAlive(&s->unit[i]) && s->unit[i].type == type) { *cx = s->unit[i].sx; *cy = s->unit[i].sy; }
}
static int force2Brought(const uint8_t *r, int type)    /* a unit type that is to be brought somewhere */
{
	int k;
	for (k = 0; k < 10; k++) { const uint8_t *e = r + 167 + 9 * k; if ((e[0] == 1 || e[0] == 2) && e[1] == type) return 1; }
	return 0;
}

/* The forced test builds what a goal counts, by order: player 1's first free unit that may build
 * the type (or the building it lacks first), on the nearest place round (cx, cy) it can reach.
 * The price is given (what play would have gathered; the stock checks are told, SWEEP_FORCE). */
static int force2Have(const Sim *s, int type)          /* player 1's of that building type: standing or going up */
{
	const World *w = s->world; int i, n = 0;
	for (i = 0; i < w->nThing; i++) n += w->thing[i].kind == THING_BUILDING && w->thing[i].type == type && w->thing[i].owner == 1 && s->bhp[i] > 0;
	for (i = 0; i < SIM_MAXSITES; i++) n += s->site[i].state != SITE_FREE && s->site[i].owner == 1 && s->site[i].type == type && s->site[i].thing < 0;
	return n;
}
static void force2Base(const Sim *s, int *cx, int *cy);
static int force2Trainer(Sim *s, int level, uint32_t t)   /* nobody with that Building skill: one trained into a type that has it, in a building of player 1's that trains it */
{
	const World *w = s->world; int i, j, k, r;
	for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == 1 && s->unit[i].job == JOB_TRAIN) return 0;   /* one on its way already */
	for (k = 0; k < w->nThing; k++) {
		const Thing *th = &w->thing[k];
		if (th->kind != THING_BUILDING || th->type >= 45 || th->owner != 1 || !simStanding2(s, k)) continue;
		for (j = 0; j < 3; j++) {
			int to = s->bstats[th->type].trains[j]; Unit tmp;
			if (!to) continue;
			memset(&tmp, 0, sizeof tmp); tmp.type = (uint8_t)to;
			if (simSkill2(s, &tmp, 2) < level) continue;
			for (i = 0; i < s->nUnit; i++) {
				Unit *u = &s->unit[i];
				if (u->owner != 1 || u->state != UNIT_ALIVE || u->job || !simTrainsInto2(s, u->type, to)) continue;
				s->resources[1] += 20000;
				r = simOrderTrain(s, 1, i, to);
				printf("  %u s: unit %d type %d trained into type %d (Building %d) at building type %d: %d\n", t / SIM_HZ, i, u->type, to, simSkill2(s, &tmp, 2), th->type, r);
				if (!r) return 1;
			}
		}
	}
	return 0;
}
static int force2Build(Sim *s, int type, int cx, int cy, int depth, uint32_t t)   /* 1 an order given */
{
	int i, r, d, x, y, from = -1;
	const World *w = s->world;
	if (depth > 4) return 0;
	for (i = 0; i < 45; i++) if (s->bstats[i].greater == type) from = i;   /* a greater one: made from a standing building of another type */
	if (from >= 0) {
		int best = -1, bd = 1 << 30;
		for (i = 0; i < w->nThing; i++) {
			const Thing *th = &w->thing[i]; int dd;
			if (th->kind != THING_BUILDING || th->type != from || th->owner != 1 || !simStanding2(s, i)) continue;
			dd = abs(th->x / WORLD_SQ - cx) + abs(th->y / WORLD_SQ - cy);
			if (dd < bd) { bd = dd; best = i; }
		}
		if (best >= 0 && bd <= 6) {
			if (simMayGreater2(s, 1, best) == SIM_NEED_RESOURCES) s->resources[1] += 20000;
			r = simMayGreater2(s, 1, best);
			if (r <= SIM_NEED_BUILDING && r > SIM_NEED_UNIT) { int need = SIM_NEED_BUILDING - r; int bx, by; force2Base(s, &bx, &by); return force2Have(s, need) ? 0 : force2Build(s, need, bx, by, depth + 1, t); }   /* the building the greater one needs first */
			r = simOrderGreater2(s, 1, best);
			printf("  %u s: building %d (type %d) made into type %d: %d\n", t / SIM_HZ, best, from, type, r);
			return !r;
		}
		if (!force2Have(s, from)) return force2Build(s, from, cx, cy, depth + 1, t);
		return 0;
	}
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (u->owner != 1 || u->state != UNIT_ALIVE || u->job || u->site || u->npath) continue;
		r = simMayBuild(s, i, type);
		if (r == SIM_NEED_RESOURCES) { s->resources[1] += 20000; r = simMayBuild(s, i, type); }
		if (r <= SIM_NEED_BUILDING && r > SIM_NEED_UNIT) { int need = SIM_NEED_BUILDING - r; if (force2Have(s, need)) return 0; return force2Build(s, need, cx, cy, depth + 1, t); }   /* the building it needs first, if not going up already */
		if (r) continue;
		for (d = 0; d < 40; d++)                          /* rings round the place, nearest first */
			for (y = cy - d; y <= cy + d; y++)
				for (x = cx - d; x <= cx + d; x++) {
					if (abs(x - cx) != d && abs(y - cy) != d) continue;
					if (!simCanPlace(s, type, x, y, i) || simPathLength(s, i, x, y) < 0) continue;
					r = simOrderBuild(s, 1, i, type, x, y);
					printf("  %u s: unit %d type %d builds type %d at %d,%d: %d\n", t / SIM_HZ, i, u->type, type, x, y, r);
					if (!r) return 1;
				}
		if (t % (60 * SIM_HZ) == 0) printf("  %u s: unit %d type %d may build type %d but finds no place it can reach round %d,%d\n", t / SIM_HZ, i, u->type, type, cx, cy);
	}
	{                                                     /* nobody with the skill: train one */
		int need = 0;
		for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == 1 && s->unit[i].state == UNIT_ALIVE) { r = simMayBuild(s, i, type); if (r < SIM_NEED_BUILDER && r > SIM_NEED_BUILDER - 4 && SIM_NEED_BUILDER - r > need) need = SIM_NEED_BUILDER - r; }
		if (need && force2Trainer(s, need, t)) return 1;
		if (need) for (i = 0; i < s->nUnit; i++) {      /* or one hired: the nearest townsperson whose hired type has the skill */
			Unit *u = &s->unit[i]; int j, best = -1, bd = 1 << 30;
			if (u->owner != 1 || u->state != UNIT_ALIVE || u->job == JOB_HIRE || simHirePrice2(s, i) < 0) continue;
			for (j = 0; j < s->nUnit; j++) {
				const Unit *q = &s->unit[j]; Unit tmp; int dd;
				if (q->state != UNIT_ALIVE || (q->owner != 9 && q->owner != 11) || q->type < 12) continue;
				memset(&tmp, 0, sizeof tmp); tmp.type = (uint8_t)simHiredType2(s, i, q->type);
				if (simSkill2(s, &tmp, 2) < need) continue;
				dd = abs(q->sx - u->sx) + abs(q->sy - u->sy);
				if (dd < bd) { bd = dd; best = j; }
			}
			if (best < 0) continue;
			s->resources[1] += 20000; s->supplies[1] += 200;
			r = simOrderHire2(s, 1, i, best);
			printf("  %u s: unit %d type %d hires unit %d type %d (%d away): %d\n", t / SIM_HZ, i, u->type, best, s->unit[best].type, bd, r);
			if (!r) return 1;
		}
	}
	if (t % (60 * SIM_HZ) == 0) {
		printf("  %u s: nobody of player 1 builds type %d:", t / SIM_HZ, type);
		for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == 1 && s->unit[i].state == UNIT_ALIVE) printf(" %d(t%d j%d s%d)=%d", i, s->unit[i].type, s->unit[i].job, s->unit[i].site, simMayBuild(s, i, type));
		putchar('\n');
	}
	return 0;
}
static void force2Base(const Sim *s, int *cx, int *cy)  /* where player 1 builds: by its leader, else its first unit */
{
	int i = simLeader2(s, 1);
	if (i < 0) for (i = 0; i < s->nUnit && !(s->unit[i].owner == 1 && s->unit[i].state == UNIT_ALIVE); i++) ;
	*cx = i < s->nUnit ? s->unit[i].sx : 64; *cy = i < s->nUnit ? s->unit[i].sy : 64;
}
static int force2Spare(const Sim *s, const Unit *u)  /* one whose death loses the map: must live, holds a quest object, or carries such a one */
{
	int j, c;
	if (u->must) return 1;
	for (j = 0; j < SIM_SLOTS; j++) if (u->item[j] && s->item[u->item[j] - 1] - 1 >= ITEM2_QUEST) return 1;
	for (c = 0; c < SIM_CARGO; c++) if (u->cargo[c] && force2Spare(s, &s->unit[u->cargo[c] - 1])) return 1;
	return 0;
}
static void force2Step(Sim *s, const Victory *v, uint32_t t, int level)
{
	const uint8_t *r = v->goal2; const World *w = s->world; int i, k, p;
	if (t >= SIM_HZ && t % (5 * SIM_HZ) == SIM_HZ) {      /* at 1 s and every 5 s after: who is trained or arrives later goes too */
		long res = (long)(r[0] | r[1] << 8 | r[2] << 16 | (uint32_t)r[3] << 24);
		if (s->resources[1] < res) s->resources[1] = res;
		for (i = 0; i < s->nUnit; i++) {
			Unit *u = &s->unit[i]; int kill = 0;
			if (!simAlive(u) || force2Brought(r, u->type) || u->owner == 1) continue;
			if (u->owner == 10 && r[261] != 255) { simGiveUnit(s, i, 1); continue; }
			for (k = 0; k < 3; k++) if ((r[160 + 2 * k] == 1 || r[160 + 2 * k] == 2) && r[161 + 2 * k] == u->type) { if (level == 46) { simGiveUnit(s, i, 1); kill = 0; break; } kill = 1; }   /* map 46: the Elder Mates captured */
			if (u->type < 12) kill = 1;                 /* creatures: a player fights them off, whether the goal asks or not */
			if (u->owner >= 2 && u->owner <= 8 && (!simAllied(s, 1, u->owner) || (level == 23 && u->owner <= 3)) && s->stats[u->type].cls == 1) kill = 1;   /* map 23's second part comes when players 2 and 3 are gone */
			if (level == 9 && u->owner == 2 && u->type == 31) {   /* map 9: its Prime Minister pacified, out of his vehicle first */
				if (u->state == UNIT_ABOARD && u->aboard) simHurtUnit(s, u->aboard - 1, 30000);
				else u->fx2 |= FX2_SOOTHED;
				continue;
			}
			if (kill && force2Spare(s, u)) kill = 0;
			if (kill && u->state == UNIT_ABOARD && u->aboard) { if (!force2Spare(s, &s->unit[u->aboard - 1])) simHurtUnit(s, u->aboard - 1, 30000); }   /* a rider: its vehicle is destroyed, as a player would (it gets out or goes down with it) */
			else if (kill) simHurtUnit(s, i, 30000);
		}
		for (i = 0; i < w->nThing; i++)                    /* barricades not one's own knocked down, as a player would (map 19's bridge is shut in by them) */
			if (w->thing[i].kind == THING_WALL && w->thing[i].type == WW2_BARRICADE && s->bhp[i] && w->thing[i].owner != 1 && !simAllied(s, 1, w->thing[i].owner)) simHurtBuilding(s, i, 30000);
		for (i = 0; i < w->nThing; i++) {                  /* enemy mines found and cleared, as a careful player would (map 11 is a minefield) */
			Thing *th = &s->world->thing[i];
			if ((th->type != WW2_TRIP && th->type != WW2_REMOTE) || th->kind == THING_GONE || th->owner == 1) continue;
			th->kind = THING_GONE; th->hidden = 1;
			s->world->ground[(th->y / WORLD_SQ) * w->gw + th->x / WORLD_SQ] &= (uint8_t)~GROUND_MINE;
		}
		for (i = 0; i < w->nThing; i++) {
			const Thing *th = &w->thing[i]; int raze = 0;
			if (th->kind != THING_BUILDING || th->type >= 45 || s->bhp[i] <= 0) continue;
			for (k = 0; k < 3; k++) if (r[160 + 2 * k] == 3 && r[161 + 2 * k] == th->type) raze = 1;
			if (r[261] != 255 && th->owner == 10) raze = 1;
			if (level == 15 && th->type == 0) raze = 1;
			for (k = 0; k < 3; k++) { p = k + 2; if (r[257 + k] != 255 && v->side2[p] && th->owner == p && (r[257] == v->side2[p] || r[258] == v->side2[p] || r[259] == v->side2[p])) raze = 1; }
			if (raze) simHurtBuilding(s, i, 30000);
		}
	}
	if (t < 2 * SIM_HZ || t % (5 * SIM_HZ)) return;
	{                                                     /* buildings to own, and buildings to bring (put up at the place) */
		int bx, by;
		force2Base(s, &bx, &by);
		for (k = 0; k < 45; k++) if (r[4 + k] && force2Have(s, k) < r[4 + k] && force2Build(s, k, bx, by, 0, t)) break;
		for (k = 0; k < 10; k++) {
			const uint8_t *e = r + 167 + 9 * k; int cx, cy;
			if (e[0] != 3) continue;
			force2Place(s, v, e, &cx, &cy);
			if (cx < 0 || force2Have(s, e[1]) >= e[6]) continue;
			for (i = 0; i < w->nThing; i++) {                /* others' buildings at the place razed, as a player would (map 30's marker is in player 2's town) */
				const Thing *th = &w->thing[i]; const BuildingStats *bs;
				if (th->kind != THING_BUILDING || th->type >= 45 || s->bhp[i] <= 0 || th->owner == 1 || simAllied(s, 1, th->owner)) continue;
				bs = &s->bstats[th->type];
				if (th->x / WORLD_SQ <= cx + 6 && th->x / WORLD_SQ + bs->w >= cx - 6 && th->y / WORLD_SQ <= cy + 6 && th->y / WORLD_SQ + bs->h >= cy - 6) simHurtBuilding(s, i, 30000);
			}
			force2Build(s, e[1], cx, cy, 0, t);
		}
	}
	if (getenv("SWEEP_LAY")) {                           /* "x,y x,y ...": bridge pieces, one at a time, by player 1's first worker that may lay one */
		static int next = 0; const char *q = getenv("SWEEP_LAY"); int n, x, y, who = -1;
		for (i = 0; i < s->nUnit && who < 0; i++) if (s->unit[i].owner == 1 && s->unit[i].state == UNIT_ALIVE && simMayLay2(s, i, LAY2_BRIDGE) == 0) who = i;
		for (n = 0; q && n < next; n++) { q = strchr(q, ' '); if (q) q++; }
		if (who < 0 && q && *q && s->resources[1] < s->laid2[LAY2_BRIDGE].ask) {   /* what gathering would have brought: the price of the pieces (the sweep's stock check is told, SWEEP_LAY) */
			s->resources[1] = s->laid2[LAY2_BRIDGE].ask * 4;
			for (i = 0; i < s->nUnit && who < 0; i++) if (s->unit[i].owner == 1 && s->unit[i].state == UNIT_ALIVE && simMayLay2(s, i, LAY2_BRIDGE) == 0) who = i;
		}
		if (who >= 0 && q && *q && !s->unit[who].job && !s->unit[who].npath && sscanf(q, "%d,%d", &x, &y) == 2) {
			printf("  %u s: unit %d type %d at %d,%d lays a bridge at %d,%d: %d\n", t / SIM_HZ, who, s->unit[who].type, s->unit[who].sx, s->unit[who].sy, x, y, simOrderLay2(s, 1, who, LAY2_BRIDGE, x, y));
			next++;
		}
		if (who < 0 && t == 5 * SIM_HZ) {
			printf("  lay: player 1 has nobody who may lay a bridge (resources %ld, a bridge asks %ld)\n", (long)s->resources[1], (long)s->laid2[LAY2_BRIDGE].ask);
			for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == 1 && s->unit[i].state == UNIT_ALIVE && simSkill2(s, &s->unit[i], 2) > 0) printf("  lay: unit %d type %d Building %d: %d\n", i, s->unit[i].type, simSkill2(s, &s->unit[i], 2), simMayLay2(s, i, LAY2_BRIDGE));
		}
	}
	if (v->hasAlt2 && getenv("SWEEP_FORCE_ALT")) r = v->alt2;   /* the map's other way to win */
	if (r[166]) {                                         /* the leader to the end marker, or the level's own place */
		int lead = simLeader2(s, 1), x = v->markX, y = v->markY;
		if (level == 5) { x = 2; y = 51; } else if (level == 42) { x = 121; y = 21; } else if (level == 44) { x = 109; y = 5; } else if (level == 48) { x = 99; y = 101; }
		if (lead >= 0 && s->unit[lead].state == UNIT_ALIVE && x >= 0 && (abs(s->unit[lead].sx - x) > 1 || abs(s->unit[lead].sy - y) > 1)) {
			simUnitMove(s, lead, x, y);
			if (getenv("SWEEP_TRACE")) printf("  %u s: leader %d type %d at %d,%d to %d,%d: way %d\n", t / SIM_HZ, lead, s->unit[lead].type, s->unit[lead].sx, s->unit[lead].sy, x, y, simPathLength(s, lead, x, y));
		}
		else if (getenv("SWEEP_TRACE") && t % (60 * SIM_HZ) == 0) printf("  %u s: leader %d state %d at %d,%d\n", t / SIM_HZ, lead, lead >= 0 ? s->unit[lead].state : -1, lead >= 0 ? s->unit[lead].sx : -1, lead >= 0 ? s->unit[lead].sy : -1);
	}
	for (k = 0; k < 10; k++) {                            /* things to bring */
		const uint8_t *e = r + 167 + 9 * k; int cx, cy, n = 0;
		if (e[0] == 255) continue;
		force2Place(s, v, e, &cx, &cy);
		if (cx < 0) continue;
		for (i = 0; i < s->nUnit && (e[0] == 1 || e[0] == 2); i++) {
			Unit *u = &s->unit[i];
			if (u->state != UNIT_ALIVE || u->type != e[1] || n >= e[6]) continue;
			n++;
			if (u->owner != 1) simGiveUnit(s, i, 1);
			if (abs(u->sx - cx) > 1 || abs(u->sy - cy) > 1) {
				simUnitMove(s, i, cx, cy);
				if (getenv("SWEEP_TRACE")) printf("  %u s: unit %d type %d owner %d state %d at %d,%d to %d,%d: way %d\n", t / SIM_HZ, i, u->type, u->owner, u->state, u->sx, u->sy, cx, cy, simPathLength(s, i, cx, cy));
			}
		}
		for (i = 0; i < w->nThing && (e[0] == 6 || e[0] == 7); i++) {
			Thing *th = &s->world->thing[i]; int j;
			if (simItemKind2(s, i) != e[1]) continue;
			if (th->kind == THING_FEATURE && !th->hidden) { th->x = cx * WORLD_SQ; th->y = cy * WORLD_SQ; continue; }
			for (j = 0; j < s->nUnit; j++) {
				Unit *u = &s->unit[j]; int q, has = 0;
				for (q = 0; q < SIM_SLOTS; q++) has |= u->item[q] == i + 1;
				if (!has || !simAlive(u)) continue;
				if (u->owner != 1) simGiveUnit(s, j, 1);
				if (abs(u->sx - cx) > 1 || abs(u->sy - cy) > 1) simUnitMove(s, j, cx, cy);
			}
		}
	}
}

static int sweepMap(const char *dir, const char *map, int minutes)
{
	static World w; static Sim s; static Ai ai; static Victory v; int useAi = getenv("SWEEP_AI") != NULL || getenv("SWEEP_PLAY") != NULL, level = 0, play = getenv("SWEEP_PLAY") != NULL;
	static Audit aud; int audit = getenv("SWEEP_AUDIT") != NULL;   /* the rules the bots check as they play (audit.h), every step */
	static uint8_t waiting[SIM_MAXSITES];
	static int sx[4096], sy[4096]; static uint32_t moved[4096]; static uint8_t owner0[4096], type0[4096];
	long most[9], cut = 0, wasB[9], wasS[9], wasR[9], wasLim[9] = { 0 }, limB[9] = { 0 }, limS[9] = { 0 }, gotB = 0; int hired = 0, trained = 0, ordered = 0, built = 0, greater = 0, p, researched = 0, extended = 0, bots = 0, atWork = 0, dry = 0, hungry = 0;
	char err[256], exe[1024];
	int i, j, start = 0, left = 0, stuck = 0;
	uint32_t t, steps = (uint32_t)minutes * 60 * SIM_HZ;
	if (worldLoad(&w, dir, map, err, sizeof err)) { printf("%-34s cannot load: %s\n", map, err); return 1; }
	if (w.game != 2) { printf("%-34s not a War Wind II folder\n", map); return 1; }
	if (ww2ExeFind(dir, exe, sizeof exe)) { printf("%-34s no WARWIND2.EXE\n", map); return 1; }
	if (simInit(&s, &w, exe)) { printf("%-34s simulation would not start\n", map); return 1; }
	if (allowCheck(&s, &w, map)) return 1;
	if (getenv("SWEEP_SEED")) s.rng += (uint32_t)atoi(getenv("SWEEP_SEED")) * 2654435761u;
	if (getenv("SWEEP_FOOD")) s.food = 1;                   /* the game's "Use Food": supplies as a stock */
	if (getenv("SWEEP_QUICK")) s.quickWork = 1;            /* the bots' "set quick 1": building, training and research done at once, for everyone */
	if (useAi && aiInit(&ai, &s, -1, NULL, NULL, NULL)) { printf("%-34s out of memory\n", map); return 1; }
	if (useAi) {                                            /* the game's own set-up: a campaign map's players as its mission has them */
		int lv = strstr(map, "LEVELS.DAT:") ? atoi(strrchr(map, ':') + 1) + 1 : 0, human = getenv("SWEEP_HUMAN") ? 1 : -1;   /* SWEEP_HUMAN: player 1 is the person's, idle, as in the game */
		if (human > 0) ai.on[1] = 0;
		ai2Setup(&ai, &s, human, lv >= 1 && lv <= WW2_LEVELS ? lv : 0, getenv("SWEEP_AIFIX") != NULL);
		for (p = 1; p <= 8; p++) if (ai.two.kind[p] == 0xff) ai.on[p] = 0;
	}
	if (s.capUnit > 4096) { printf("%-34s too many units for the sweep\n", map); return 1; }
	if ((getenv("SWEEP_GOALS") || getenv("SWEEP_PLAY")) && strstr(map, "LEVELS.DAT:") && atoi(strrchr(map, ':') + 1) < WW2_LEVELS) {   /* a campaign map: its goals, with player 1 the person's */
		static unsigned char goal[WW2_LEVELS][WW2_GOAL_SIZE], alt[4][WW2_GOAL_SIZE]; int lv[4][12], a;
		level = atoi(strrchr(map, ':') + 1) + 1; a = level == 5 ? 0 : level == 10 ? 1 : level == 42 ? 2 : level == 44 ? 3 : -1;
		if (ww2ExeCampaign(exe, lv, goal, alt)) { printf("%-34s no campaign tables in WARWIND2.EXE\n", map); return 1; }
		if (lv[(level - 1) / 12][(level - 1) % 12] != level) { printf("%-34s the campaigns are not in the file's order\n", map); return 1; }
		s.human = 1;
		simLeaderStart2(&s, 1, (level - 1) / 12 + 1, 0);
		victoryCampaign2(&v, &s, level, w.markX, w.markY, goal[level - 1], a >= 0 ? alt[a] : NULL);
		simMission2(&s, level);
		{                                                   /* what units have to say: words there, and only map 40's type 102 counts as talked to */
			int k, said = 0;
			for (k = 0; k < s.nUnit; k++) {
				const Unit *u = &s.unit[k];
				if (!u->note) continue;
				if (u->note > w.nNote || !w.note[u->note - 1][0] || strlen(w.note[u->note - 1]) > WORLD_NOTE_LEN) { printf("%-34s unit %d has note %d of %d\n", map, k, u->note, w.nNote); return 1; }
				simNoteRead2(&s, k); said++;
				if (((s.ev2 & EV2_READ) != 0) != (level == 40 && u->type == 102)) { printf("%-34s talking to unit %d (type %d) gives events %d\n", map, k, u->type, s.ev2); return 1; }
				s.ev2 = 0;
			}
			if (said) printf("%-34s level %2d: %d unit(s) have something to say\n", map, level, said);
		}
		if (!v.leader[1]) { printf("%-34s level %d: player 1 has no leader\n", map, level); return 1; }
		if (victoryStep(&v, &s, 1) != GAME_ON) { printf("%-34s level %d is %s before anything moves\n", map, level, v.state == GAME_WON ? "won" : "lost"); return 1; }
	}
	if (getenv("SWEEP_BLDS"))                          /* every building at the start: type, owner, place */
		for (i = 0; i < w.nThing; i++) if (w.thing[i].kind == THING_BUILDING) printf("building %d type %d owner %d at %d,%d\n", i, w.thing[i].type, w.thing[i].owner, w.thing[i].x / WORLD_SQ, w.thing[i].y / WORLD_SQ);
	if (getenv("SWEEP_REACH")) {                        /* the squares unit N can reach, by the sim's own path length, 1 char per 3 x 3 */
		int u = atoi(getenv("SWEEP_REACH")), x, y;
		for (y = 1; y < w.gh; y += 3) {
			for (x = 1; x < w.gw; x += 3) {
				int k = y * w.gw + x, c = (w.ground[k] & GROUND_WATER) ? '~' : w.blocked[k] ? '#' : simPathLength(&s, u, x, y) >= 0 ? '+' : '.';
				if (abs(x - s.unit[u].sx) <= 1 && abs(y - s.unit[u].sy) <= 1) c = '@';
				if (v.markX >= 0 && abs(x - v.markX) <= 1 && abs(y - v.markY) <= 1) c = 'M';
				putchar(c);
			}
			putchar('\n');
		}
		if (getenv("SWEEP_REACH_BOX")) { int x0, y0, x1, y1; if (sscanf(getenv("SWEEP_REACH_BOX"), "%d,%d,%d,%d", &x0, &y0, &x1, &y1) == 4) for (y = y0; y <= y1; y++) { printf("%3d ", y); for (x = x0; x <= x1; x++) { int k = y * w.gw + x; putchar(x == v.markX && y == v.markY ? 'M' : (w.ground[k] & GROUND_WATER) ? '~' : w.blocked[k] ? '#' : simPathLength(&s, u, x, y) >= 0 ? '+' : '.'); } putchar('\n'); } }
		for (i = 0; i < s.nUnit; i++) if ((s.unit[i].owner == 1 || s.unit[i].type == 25) && simAlive(&s.unit[i])) printf("player %d: unit %d type %d state %d at %d,%d move %02x swims %d amphib %d cargo room %d\n", s.unit[i].owner, i, s.unit[i].type, s.unit[i].state, s.unit[i].sx, s.unit[i].sy, s.stats[s.unit[i].type].move, s.unit[i].swims, s.unit[i].amphib, simIsVehicle(s.unit[i].type));
	}
	for (i = 0; i < s.capUnit; i++) { sx[i] = sy[i] = -1; moved[i] = 0; }
	for (i = 0; i < s.nUnit; i++) { start += simAlive(&s.unit[i]); owner0[i] = s.unit[i].owner; type0[i] = s.unit[i].type; }
	for (p = 1; p <= 8; p++) most[p] = s.resources[p] > simStoreLimit(&s, p) ? s.resources[p] : simStoreLimit(&s, p);
	if (getenv("SWEEP_TRACE")) for (p = 1; p <= 8; p++) if (simSuppliesUsed2(&s, p) || simButaniumUsed2(&s, p) || simSuppliesLimit2(&s, p))
		printf("%-34s   player %d starts with %ld butanium (%d made, %d used, stores hold %d), %ld supplies (%d made, %d used), %ld influence\n", map, p, s.butanium[p], simButaniumMade2(&s, p), simButaniumUsed2(&s, p), simButaniumLimit2(&s, p), s.supplies[p], simSuppliesMade2(&s, p), simSuppliesUsed2(&s, p), s.influence[p]);
	if (check(&s, 0)) { printf("%-34s broken at the start (above)\n", map); return 1; }
	if (getenv("SWEEP_STANCES")) {                          /* every unit given one stance, nobody ordered about, a minute: what the stance allows and no more */
		int st = atoi(getenv("SWEEP_STANCES")) & 3, n = 0, took = 0, moved = 0, t2;
		static int16_t at[65536][2]; static uint8_t had[65536], rode[65536]; int riders = 0;
		memset(had, 0, sizeof had);
		for (i = 0; i < s.nUnit; i++) { simUnitStance2(&s, i, st); at[i][0] = s.unit[i].sx; at[i][1] = s.unit[i].sy; rode[i] = 0; n += s.unit[i].type >= 12 && s.unit[i].state == UNIT_ALIVE; }
		for (t2 = 0; t2 < 60 * SIM_HZ; t2++) {
			simStep(&s);
			if (check(&s, s.tick)) return 1;
			for (i = 0; i < s.nUnit; i++) {
				const Unit *u = &s.unit[i];
				if (u->state == UNIT_ABOARD) { rode[i] = 1; at[i][0] = u->sx; at[i][1] = u->sy; }   /* a rider is where its vehicle is */
				if (u->type < 12 || u->state != UNIT_ALIVE) continue;
				if (u->stance != st) { printf("%-34s unit %d (type %d) has stance %d, not %d\n", map, i, u->type, u->stance, st); return 1; }
				if (u->target && !had[i]) { had[i] = 1; took++; }
				if ((st == STANCE2_REACTIVE || st == STANCE2_EVASIVE) && u->target && !s.hits) {
					printf("%-34s stance %d: unit %d (type %d, player %d) at %d,%d took a target before anybody was hit\n", map, st, i, u->type, u->owner, u->sx, u->sy); return 1;
				}
				if (st == STANCE2_EVASIVE && u->target && !u->hitBy) {
					printf("%-34s evasive: unit %d (type %d, player %d) at %d,%d has a target and was never hit\n", map, i, u->type, u->owner, u->sx, u->sy); return 1;
				}
				if (st == STANCE2_DEFENSIVE && rode[i] && (u->sx != at[i][0] || u->sy != at[i][1])) {   /* put down beside its lost vehicle (0x44f000): that is where it stays */
					if (abs(u->sx - at[i][0]) > 2 || abs(u->sy - at[i][1]) > 2) { printf("%-34s defensive: the rider %d is %d,%d, its vehicle was lost at %d,%d\n", map, i, u->sx, u->sy, at[i][0], at[i][1]); return 1; }
					at[i][0] = u->sx; at[i][1] = u->sy; rode[i] = 0; riders++;
				}
				if (st == STANCE2_DEFENSIVE && (u->sx != at[i][0] || u->sy != at[i][1])) {
					printf("%-34s defensive: unit %d (type %d, player %d) left %d,%d for %d,%d\n", map, i, u->type, u->owner, at[i][0], at[i][1], u->sx, u->sy); return 1;
				}
			}
		}
		for (i = 0; i < s.nUnit; i++) moved += s.unit[i].type >= 12 && s.unit[i].state == UNIT_ALIVE && (s.unit[i].sx != at[i][0] || s.unit[i].sy != at[i][1]);
		printf("%-34s stance %d: %3d units, %3d took a target, %3d moved, %4d hits, %d riders put down\n", map, st, n, took, moved, (int)s.hits, riders);
		return 0;
	}
	if (getenv("SWEEP_ITEMS")) {                            /* the things to carry: counted, whole, and one picked up and put down */
		int lying = 0, held = 0, r, quest = 0;
		for (i = 0; i < w.nThing; i++) if (simItemKind2(&s, i) >= 0) { lying += w.thing[i].kind == THING_FEATURE; held += w.thing[i].kind != THING_FEATURE; quest += simItemKind2(&s, i) >= ITEM2_QUEST; }
		if (!itemsWhole(&s, map)) return 1;
		if ((r = itemWalk(&s, map)) < 0) return 1;
		printf("%-34s %3d things lie on the map, %d are carried, %d are a mission's own; %s\n", map, lying, held, quest, r ? "one was picked up and put down" : "none in reach of player 1");
		return 0;
	}
	if (getenv("SWEEP_SETS")) {                             /* mines and alarms */
		int cnt[8] = { 0 }, r = setsCheck(&s, map, cnt);
		if (r < 0) return 1;
		printf("%-34s on the map: %d trip mines, %d alarms; %s; laid by order: %d trip, %d remote, %d alarm, %d bomb\n", map, cnt[0], cnt[1], r == 2 ? "mines and an alarm tried, a Trip Mine walked onto" : r ? "mines and an alarm tried" : "no being of player 1's to try them", cnt[2], cnt[3], cnt[4], cnt[5]);
		if (getenv("SWEEP_SETS_WHY") && r == 1) printf("%-34s   stopped early: no way to lay %d, never reached the mine %d\n", map, cnt[6], cnt[7]);
		return 0;
	}
	if (getenv("SWEEP_SPELLS")) {                           /* spells and inventions */
		int cnt[SIM_SPELLS2 + 4] = { 0 }, k, r = spellsCheck(&s, map, cnt);
		if (r < 0) return 1;
		printf("%-34s %3d casters; %s", map, cnt[SIM_SPELLS2], r ? "cast:" : "no room to cast");
		for (k = 0; r && k < SIM_SPELLS2; k++) if (cnt[k]) printf(" %d", k);
		if (r) printf("; building %d, burner %d, machine %d", cnt[SIM_SPELLS2 + 1] % 100, cnt[SIM_SPELLS2 + 2] % 100, cnt[SIM_SPELLS2 + 3] % 100);
		if (r) printf("; stun: passed-over %d, twice-named %d, far %d", cnt[SIM_SPELLS2 + 3] / 100 % 100, cnt[SIM_SPELLS2 + 3] / 10000 % 100, cnt[SIM_SPELLS2 + 3] / 1000000);
		printf("; walked to cast %d; researched %d\n", cnt[SIM_SPELLS2 + 2] / 100, cnt[SIM_SPELLS2 + 1] / 100);
		if (savedBack(dir, map, exe, &w, &s)) return 1;
		if (strstr(map, "LEVELS.DAT:") && atoi(strrchr(map, ':') + 1) == 8) {   /* map 9: won only once player 2's Prime Minister has been under a Soothing Voice */
			static unsigned char goal[WW2_LEVELS][WW2_GOAL_SIZE], alt[4][WW2_GOAL_SIZE]; int lv[4][12], pm = -1, st[4], rode = 0;
			if (ww2ExeCampaign(exe, lv, goal, alt)) { printf("%-34s no campaign tables in WARWIND2.EXE\n", map); return 1; }
			s.human = 1; simLeaderStart2(&s, 1, 1, 0);
			victoryCampaign2(&v, &s, 9, w.markX, w.markY, goal[8], NULL);
			simMission2(&s, 9);
			for (i = 0; i < s.nUnit; i++) { s.unit[i].stunUntil = 0; s.unit[i].fx2 = 0; if (s.unit[i].type == 31 && s.unit[i].owner == 2 && simAlive(&s.unit[i]) && pm < 0) pm = i; }
			if (pm < 0) { printf("%-34s map 9 has no Prime Minister of player 2's\n", map); return 1; }
			if (s.unit[pm].state == UNIT_ABOARD) {              /* he rides: with the vehicle lost on land he stands by the wreck, unhurt (0x44f000) */
				int vi = s.unit[pm].aboard - 1, hp = s.unit[pm].hp, vx = s.unit[vi].sx, vy = s.unit[vi].sy;
				const Unit *q;
				if (s.unit[pm].fx2 || s.occ[vy * w.gw + vx] != vi + 1) { printf("%-34s map 9: the Prime Minister's vehicle %d is not on its square\n", map, vi); return 1; }
				simHurtUnit(&s, vi, s.unit[vi].hp + 1);
				q = &s.unit[pm];
				if (s.unit[vi].state == UNIT_ALIVE || q->state != UNIT_ALIVE || q->aboard || q->hp != hp || abs(q->sx - vx) > 2 || abs(q->sy - vy) > 2 || s.occ[q->sy * w.gw + q->sx] != pm + 1 || w.thing[q->thing].hidden)
					{ printf("%-34s map 9: with his vehicle lost the Prime Minister is in state %d at %d,%d (the wreck %d,%d) with life %d of %d\n", map, q->state, q->sx, q->sy, vx, vy, q->hp, hp); return 1; }
				simStep(&s);
				if (s.occ[q->sy * w.gw + q->sx] != pm + 1) { printf("%-34s map 9: the Prime Minister's square is not his a step later\n", map); return 1; }
				rode = 1;
			}
			for (i = 0; i < s.nUnit; i++) {
				Unit *u = &s.unit[i];
				if (i != pm && u->owner != 1 && u->state != UNIT_DEAD) { u->state = UNIT_DEAD; u->hp = 0; w.thing[u->thing].hidden = 1; }   /* the test's own hand: nobody else is left */
			}
			simStep(&s); st[0] = victoryStep(&v, &s, 1);
			s.unit[pm].fx2 |= FX2_SOOTHED; simStep(&s); st[1] = (s.ev2 & EV2_PACIFIED) != 0;
			s.unit[pm].fx2 = 0; simStep(&s); st[2] = (s.ev2 & EV2_PACIFIED) != 0;
			st[3] = victoryStep(&v, &s, 1);
			printf("%-34s map 9: the Prime Minister %s; %s with everybody else gone; pacified %d, and %d after the spell is off; then %s\n", map, rode ? "got off his lost vehicle" : "was on foot", st[0] == GAME_ON ? "open" : st[0] == GAME_WON ? "WON" : "lost", st[1], st[2], st[3] == GAME_ON ? "open" : st[3] == GAME_WON ? "WON" : "lost");
			if (st[0] != GAME_ON || !st[1] || !st[2] || st[3] != GAME_WON) return 1;
		}
		return 0;
	}
	if (getenv("SWEEP_ORDERS")) {                           /* what single maps tell units to do, and the trader */
		static unsigned char goal[WW2_LEVELS][WW2_GOAL_SIZE], alt[4][WW2_GOAL_SIZE]; int lv[4][12], cnt[12] = { 0 }, mode = atoi(getenv("SWEEP_ORDERS"));
		if (strstr(map, "LEVELS.DAT:") && atoi(strrchr(map, ':') + 1) < WW2_LEVELS) level = atoi(strrchr(map, ':') + 1) + 1;
		if (mode == 2 && level != 24 && level != 28) { printf("%-34s not one of the two maps\n", map); return 0; }
		s.human = 1;
		if (level) {
			int a = level == 5 ? 0 : level == 10 ? 1 : level == 42 ? 2 : level == 44 ? 3 : -1;
			if (ww2ExeCampaign(exe, lv, goal, alt)) { printf("%-34s no campaign tables in WARWIND2.EXE\n", map); return 1; }
			simLeaderStart2(&s, 1, (level - 1) / 12 + 1, 0);
			victoryCampaign2(&v, &s, level, w.markX, w.markY, goal[level - 1], a >= 0 ? alt[a] : NULL);
		}
		simMission2(&s, level);
		if (ordersCheck(&s, &v, map, level, mode, cnt) < 0) return 1;
		printf("%-34s level %2d: %2d on a route, %d trader(s), %d bought, keys %d, nobody's vehicles %d", map, level, cnt[0], cnt[1], cnt[2] % 100, cnt[3], cnt[4]);
		if (cnt[8] == 1) printf("; stopped by sight %d; %d left, lost after %d s, given the next from up to %d squares off", cnt[5], cnt[6], cnt[9], cnt[7]);
		if (cnt[8] == 2) printf("; destroyed: won, %d left afterwards", cnt[6]);
		if (cnt[10]) printf("; %d wander, %d got somewhere", cnt[10], cnt[11]);
		printf("\n");
		if (savedBack(dir, map, exe, &w, &s)) return 1;
		return 0;
	}
	if (getenv("SWEEP_GAMEAI")) {                           /* the computer players as the game runs them */
		int cnt[12] = { 0 };
		if (gameAiCheck(&s, &ai, map, getenv("SWEEP_AIFIX") != NULL, cnt) < 0) return 1;
		if (savedBack(dir, map, exe, &w, &s)) return 1;
		printf("%-34s answers 0; campaign table %d, players with a plan %d (%d plan numbers), steps %d, hires %d, outings %d, free discoveries %d; checked %d slots, %d creatures\n",
		       map, cnt[0], cnt[1], cnt[2], cnt[3], cnt[5], cnt[4], cnt[6], cnt[8], cnt[7]);
		return 0;
	}
	if (getenv("SWEEP_LAST")) {                             /* Berserk, Explore, way points */
		int cnt[12] = { 0 };
		if (lastCheck(&s, map, cnt) < 0) return 1;
		if (savedBack(dir, map, exe, &w, &s)) return 1;
		printf("%-34s answers %d, Raging Spirits on the map %d;%s%s Berserk %d, Explore %d (turned %d), way points %d; a test unit lost %d\n",
		       map, cnt[0], cnt[1], cnt[2] == 1 ? " no free player;" : "", cnt[2] == 2 ? " no open ground;" : "", cnt[3], cnt[4], cnt[7], cnt[5], cnt[6]);
		return 0;
	}
	if (getenv("SWEEP_SPELLS2")) {                          /* the last seven spells, casters joining */
		int cnt[12] = { 0 };
		if (spells2Check(&s, map, cnt) < 0) return 1;
		if (savedBack(dir, map, exe, &w, &s)) return 1;
		printf("%-34s%s%s%s Pathfinder %d, The Eye %d (a mine near %d), Earth Form %d, Resurrection %d, Implore %d, Worldly Sight %d (a hidden one shown %d)\n", map,
		       cnt[0] == 1 ? " no open ground;" : "", cnt[0] == 2 ? " no room for the casters;" : "", cnt[0] == 3 ? " no body;" : "", cnt[1], cnt[1], cnt[2], cnt[3], cnt[4], cnt[5], cnt[6], cnt[7]);
		return 0;
	}
	if (getenv("SWEEP_BURROW")) {                           /* Burrow */
		int cnt[12] = { 0 };
		if (burrowCheck(&s, map, cnt) < 0) return 1;
		if (savedBack(dir, map, exe, &w, &s)) return 1;
		printf("%-34s answers %d, Burrowers on the map %d;%s%s trips: across %d, on the spot %d, square taken %d, at water %d (not tried %d, farthest %d)\n",
		       map, cnt[0], cnt[1], cnt[2] == 1 ? " no free player;" : "", cnt[2] == 2 ? " no open ground;" : "", cnt[3], cnt[4], cnt[5], cnt[6], cnt[7], cnt[8]);
		return 0;
	}
	if (getenv("SWEEP_ANIMALS")) {                          /* Pacify, Tame, Mount */
		int cnt[16] = { 0 };
		if (animalsCheck(&s, map, cnt) < 0) return 1;
		if (savedBack(dir, map, exe, &w, &s)) return 1;
		printf("%-34s answers %d, mounts on the map %d: off %d (killed %d, no room %d), on again %d;%s%s a Bonca picked the unskilled %d, pacified %d, tamed %d (Boncas killed first %d, never %d), mounted %d, got off %d, mount killed %d, another player's Bonca ridden %d, leavings %d, no-being refused %d\n",
		       map, cnt[0], cnt[1], cnt[2] % 100, cnt[2] / 100 % 100, cnt[2] / 10000, cnt[3], cnt[4] == 1 ? " no free player;" : "", cnt[4] == 2 ? " no open ground;" : "", cnt[5], cnt[6], cnt[7], cnt[8], cnt[9], cnt[10], cnt[11], cnt[12], cnt[15], cnt[13], cnt[14]);
		return 0;
	}
	if (getenv("SWEEP_FLY")) {                              /* Fly, Land, Unload */
		int cnt[16] = { 0 };
		if (flyCheck(&s, map, cnt) < 0) return 1;
		if (savedBack(dir, map, exe, &w, &s)) return 1;
		printf("%-34s answers %d, fliers %d, in the air %d;%s%s took off %d, attackers kept %d let go %d, landed %d, over water %d (not reached %d, Land at the shore %d), unloaded %d, far off %d, no room %d, Jump Troop %d (lake %d, store %d, building %d), Bio-Droid %d (from afar %d), satellite %d, up to attack %d\n",
		       map, cnt[0], cnt[1], cnt[2], cnt[3] ? " no free player;" : "", cnt[4] ? " no open ground;" : "", cnt[5], cnt[6] % 100, cnt[6] / 100, cnt[7], cnt[8], cnt[9] % 100, cnt[9] / 100, cnt[10], cnt[11], cnt[12], cnt[13] % 100, cnt[13] / 100 % 100, cnt[13] / 10000 % 100, cnt[13] / 1000000, cnt[14] % 100, cnt[14] / 10000, cnt[14] / 100 % 100, cnt[15]);
		return 0;
	}
	if (getenv("SWEEP_CMDS")) {                             /* Repair, Take resources, Buy influence, Hire */
		int cnt[12] = { 0 };
		if (cmdsCheck(&s, map, cnt) < 0) return 1;
		if (savedBack(dir, map, exe, &w, &s)) return 1;
		printf("%-34s answers %d; repaired: buildings %d, machines %d, ruins %d, walked up %d, no room %d, hurt meanwhile %d; stores gone into %d, takes %d; leaders bought %d; hired %d, a machine %d, by persuasion %d\n",
		       map, cnt[0], cnt[1], cnt[2], cnt[3], cnt[8], cnt[9], cnt[4], cnt[11], cnt[5], cnt[6], cnt[7] % 100, cnt[7] / 100, cnt[10]);
		return 0;
	}
	if (getenv("SWEEP_MAKES")) {                            /* the machines a builder makes */
		int cnt[16] = { 0 }, made[104] = { 0 }, k;
		if (makesCheck(&s, map, cnt, made) < 0) return 1;
		if (savedBack(dir, map, exe, &w, &s)) return 1;
		printf("%-34s answers %d yes, %d short, %d no; builders %d: made whole %d, half %d, no place %d, needs a building %d, forbidden %d, not its skill %d, disturbed %d; got into %d, Bio-Droids %d, refused %d, stayed put %d; types:",
		       map, cnt[0], cnt[1], cnt[2] , cnt[3], cnt[4], cnt[6], cnt[5], cnt[9], cnt[10], cnt[13], cnt[11], cnt[7], cnt[8], cnt[12], cnt[14]);
		for (k = 0; k < 104; k++) if (made[k]) printf(" %d", k);
		printf("\n");
		return 0;
	}
	if (getenv("SWEEP_WALLS")) {                            /* walls, roads and bridges */
		int cnt[24] = { 0 }, r = wallsCheck(&s, map, cnt);
		if (r < 0) return 1;
		if (savedBack(dir, map, exe, &w, &s)) return 1;
		printf("%-34s on the map: %d barricades, %d fences, %d road pieces, %d bridges, %d control bridges, all in their frames; missing shoulders %d; speeds asked %d/%d/%d/%d; %s; barricade %d, road %d, fence %d, bridge down %d, control bridge %d; laid by order: road %d, barricade %d, fence %d, bridge %d, control %d (lines whole %d, no way %d)\n",
		       map, cnt[0], cnt[1], cnt[2], cnt[3], cnt[4], cnt[6], cnt[7], cnt[8], cnt[9], cnt[10],
		       r == 3 ? "pieces and bridges tried" : r == 2 ? "pieces tried, no water for a bridge" : !r ? "no being of player 1's" : cnt[23] == 1 ? "stopped: no open run near" : cnt[23] == 2 ? "stopped: no room for the mine" : cnt[23] == 3 ? "stopped: the run is not open any more" : "stopped: the being fell",
		       cnt[19], cnt[20], cnt[21], cnt[22], cnt[16], cnt[11], cnt[12], cnt[13], cnt[14], cnt[15], cnt[18], cnt[17]);
		return 0;
	}
	if (getenv("SWEEP_USE")) {                              /* using what is carried */
		int tried[ITEM2_KINDS] = { 0 }, thrown = 0, nearNo = 0, k, n = useCheck(&s, map, tried, &thrown, &nearNo);
		if (n < 0) return 1;
		printf("%-34s %2d uses:", map, n);
		for (k = 0; k < ITEM2_KINDS; k++) if (tried[k]) printf(" %d:%d", k, tried[k]);
		printf(" thrown %d no-way %d\n", thrown, nearNo);
		return 0;
	}
	if (getenv("SWEEP_BUTANIUM")) {                         /* how much butanium ground, how much of it blocked, and how many places take a Butanium Synth */
		int n = 0, bl = 0, places = 0, x, y;
		for (i = 0; i < w.gw * w.gh; i++) if (w.ground[i] & GROUND_BUTANIUM) { n++; bl += w.blocked[i]; }
		for (y = 0; y < w.gh; y++) for (x = 0; x < w.gw; x++) places += simCanPlace(&s, 19, x, y, -1);
		printf("%-34s butanium ground %d squares (%d blocked), %d places for a Butanium Synth\n", map, n, bl, places);
	}
	for (i = 0; i < 40; i++) {                              /* every building type has its picture on this terrain */
		const D3gr *set = worldSet(&w, 0, (unsigned)(w.buildingArt + i));
		if (!w.buildingArt || !set || set->count < 3) { printf("%-34s no picture for building type %d (entry %d)\n", map, i, w.buildingArt + i); return 1; }
	}
	for (t = 0; t < steps; t++) {
		if (useAi) aiStep(&ai, &s);
		if (level && v.state == GAME_ON && t % SIM_HZ == 0) victoryStep(&v, &s, 1);
		if (getenv("SWEEP_FORCE") && level) { if (v.state != GAME_ON) break; force2Step(&s, &v, t, level); }
		if (play && level) {                                /* SWEEP_PLAY: the goal player on the human's side, until the map ends */
			if (v.state != GAME_ON) break;
			if (t == 0 && useAi) for (int k = 0; k < 10; k++) if (v.goal2[167 + 9 * k] == 3) ai.on[1] = 0;   /* a building to put up at a place: the goal player keeps the money for it (the computer player spent map 5's on its own plan) */
			p2Step(&s, &v, 1);
		}
		if (!useAi && !getenv("SWEEP_FORCE") && t % SIM_HZ == 0)
			for (i = 0; i < s.nUnit; i++) {
				const Unit *u = &s.unit[i]; int best = -1, bd = 0;
				int x, y;
				if (u->state != UNIT_ALIVE || !u->owner || u->owner > 8 || u->target) continue;
				if (u->type == 83) {                                /* a Workbot: to the nearest butanium */
					if (!u->job && !u->npath && nearButanium(&s, u, &x, &y)) {
						int r = simOrderButanium2(&s, u->owner, i, x, y);
						if (getenv("SWEEP_TRACE")) printf("%-34s   %.0f s: Workbot %d of player %d at %d,%d sent to butanium at %d,%d: %d (way %d)\n", map, t / (double)SIM_HZ, i, u->owner, u->sx, u->sy, x, y, r, simPathLength(&s, i, x, y));
					}
					continue;
				}
				if (isWorker(&s, u)) {                              /* workers: the trees, then home */
					if (u->site) continue;                          /* it is building */
					if (!u->job && !u->npath && simFreeSlots(&s, u) > 0 && nearTree(&s, u, &x, &y)) simOrderMine(&s, u->owner, i, x, y);
					else if (!u->job && !u->npath && u->loads) simOrderReturn(&s, u->owner, i);
					continue;
				}
				if (!u->job && simHirePrice2(&s, i) >= 0) {         /* whoever can: the nearest townsperson within 12 squares */
					for (j = 0; j < s.nUnit; j++)
						if (s.unit[j].state == UNIT_ALIVE && (s.unit[j].owner == 9 || s.unit[j].owner == 11) && s.unit[j].type >= 12 && cheb2(u, &s.unit[j]) <= 12 && (best < 0 || cheb2(u, &s.unit[j]) < bd)) { best = j; bd = cheb2(u, &s.unit[j]); }
					if (best >= 0 && !simOrderHire2(&s, u->owner, i, best)) continue;
					best = -1;
				}
				if (level) continue;                               /* a mission with its goals: nobody is sent to fight, so that it shows what the map does by itself */
				if (u->job || !(s.stats[u->type].melee || s.stats[u->type].ranged)) continue;
				for (j = 0; j < s.nUnit; j++) {
					int d;
					if (!s.unit[j].owner || !simHostile(&s, u, &s.unit[j])) continue;
					d = cheb2(u, &s.unit[j]);
					if (best < 0 || d < bd) { best = j; bd = d; }
				}
				if (best >= 0) simUnitAttack(&s, i, best);
			}
		if (!useAi && t % (10 * SIM_HZ) == 5 * SIM_HZ)                    /* one training a side: the first unit and command that go through */
			for (p = 1; p <= 8; p++) {
				int done = 0; unsigned k;
				for (i = 0; i < s.nUnit && !done; i++) {
					if (s.unit[i].state != UNIT_ALIVE || s.unit[i].owner != p || s.unit[i].job || s.unit[i].target || s.unit[i].loads) continue;
					for (k = 0; k < sizeof trainings && !done; k++)
						if (simTrainsInto2(&s, s.unit[i].type, trainings[k])) done = !simOrderTrain(&s, p, i, trainings[k]);
				}
			}
		if (!useAi && t % (10 * SIM_HZ) == 2 * SIM_HZ)                    /* one building a side */
			for (p = 1; p <= 8; p++) {
				int done = 0, type;
				for (i = 0; i < s.nUnit && !done; i++) {
					const Unit *u = &s.unit[i];
					if (u->state != UNIT_ALIVE || u->owner != p || u->site || u->target || s.stats[u->type].build < 1) continue;
					for (type = 0; type < 40 && !done; type++) {
						int k, have = 0, r, x, y;
						if (simMayBuild(&s, i, type)) continue;
						for (k = 0; k < w.nThing; k++) have += w.thing[k].kind == THING_BUILDING && w.thing[k].owner == p && w.thing[k].type == type;
						for (k = 0; k < SIM_MAXSITES; k++) have += s.site[k].state == SITE_WAITING && s.site[k].owner == p && s.site[k].type == type;
						if (have) continue;
						for (r = 2; r <= 14 && !done; r++)
							for (y = u->sy - r; y <= u->sy + r && !done; y++)
								for (x = u->sx - r; x <= u->sx + r && !done; x++) {
									if (abs(x - u->sx) != r && abs(y - u->sy) != r) continue;
									if (!simCanPlace(&s, type, x, y, i) || simPathLength(&s, i, x + (s.bstats[type].w > 1), y + (s.bstats[type].h > 1)) < 0) continue;
									done = !simOrderBuild(&s, p, i, type, x, y);
									if (done) { ordered++; if (getenv("SWEEP_TRACE")) printf("%-34s   %.0f s: player %d unit %d (type %d) builds type %d at %d,%d\n", map, t / (double)SIM_HZ, p, i, u->type, type, x, y); }
								}
					}
				}
			}
		if (!useAi && t % (10 * SIM_HZ) == 7 * SIM_HZ)                    /* and one building made into the greater one */
			for (p = 1; p <= 8; p++)
				for (i = 0; i < w.nThing; i++)
					if (w.thing[i].kind == THING_BUILDING && w.thing[i].owner == p && !simOrderGreater2(&s, p, i)) {
						greater++;
						if (getenv("SWEEP_TRACE")) printf("%-34s   %.0f s: player %d makes a building into type %d\n", map, t / (double)SIM_HZ, p, w.thing[i].type);
						break;
					}
		if (!useAi && t % (10 * SIM_HZ) == 8 * SIM_HZ)                    /* one research a side, in the first building that may do one */
			for (p = 1; p <= 8; p++) {
				int bit, done = 0;
				for (i = 0; i < w.nThing && !done; i++)
					if (w.thing[i].kind == THING_BUILDING && w.thing[i].owner == p)
						for (bit = 0; bit < SIM_RESEARCH2 && !done; bit++)
							if (!simOrderResearch2(&s, p, i, bit)) {
								done = 1; researched++;
								if (getenv("SWEEP_TRACE")) printf("%-34s   %.0f s: player %d researches %d in building type %d\n", map, t / (double)SIM_HZ, p, bit, w.thing[i].type);
							}
			}
		if (!useAi && t % (10 * SIM_HZ) == 9 * SIM_HZ)                    /* and one extended training: a builder first, then anyone it would teach */
			for (p = 1; p <= 8; p++) {
				int pass, done = 0;
				for (pass = 0; pass < 2 && !done; pass++)
					for (i = 0; i < s.nUnit && !done; i++) {
						const Unit *u = &s.unit[i];
						if (u->state != UNIT_ALIVE || u->owner != p || u->job || u->site || u->target || u->npath || !simExtendGains2(&s, u)) continue;
						if (!pass && s.stats[u->type].skill[2] < 0) continue;
						if (!simOrderExtend2(&s, p, i)) { done = 1; if (getenv("SWEEP_TRACE")) printf("%-34s   %.0f s: player %d sends unit %d (type %d, building skill %d) for extended training\n", map, t / (double)SIM_HZ, p, i, u->type, simSkill2(&s, u, 2)); }
					}
			}
		for (p = 1; p <= 8; p++) { wasB[p] = s.butanium[p]; wasS[p] = s.supplies[p]; wasR[p] = s.resources[p]; }
		for (i = 0; i < SIM_MAXSITES; i++) waiting[i] = s.site[i].state == SITE_WAITING;
		if (s.tick % (1200 * SIM_HZ / 16) == 0 || s.tick % (720 * SIM_HZ / 16) == 0) for (p = 1; p <= 8; p++) { limB[p] = simButaniumLimit2(&s, p); limS[p] = simSuppliesLimit2(&s, p); }
		simStep(&s);
		if (getenv("SWEEP_WATCH") && t % (SIM_HZ / 2) == 0 && (int)t >= (getenv("SWEEP_WATCH_FROM") ? atoi(getenv("SWEEP_WATCH_FROM")) : 0))   /* units "a,b,...", twice a second */
		for (const char *wp = getenv("SWEEP_WATCH"); wp; wp = strchr(wp, ',') ? strchr(wp, ',') + 1 : NULL) {
			const Unit *u = &s.unit[atoi(wp)];
			printf("%-34s   unit %d type %d owner %d (its player's resources %ld of %ld) loads %d in %d,%d-%d,%d", map, atoi(wp), u->type, u->owner, (long)s.resources[u->owner], (long)simStoreLimit(&s, u->owner), u->loads, u->in[0], u->in[1], u->in[2], u->in[3]);
			if (u->in[2]) { int qx, qy, best = -1; for (qy = u->in[1] - 1; qy <= u->in[3]; qy++) for (qx = u->in[0] - 1; qx <= u->in[2]; qx++) { int L = simPathLength(&s, atoi(wp), qx, qy); if (L >= 0 && (best < 0 || L < best)) best = L; } printf(" [way to the store's ring %d]", best); }
			printf(" %5.1f s: unit at %d,%d px %d,%d path %d next %d,%d nx %d,%d state %d stance %d job %d target %d facing %d stun %d\n", t / (double)SIM_HZ, u->sx, u->sy, u->x >> 8, u->y >> 8, u->npath,
			       u->npath ? u->path[u->npath - 1][0] : -1, u->npath ? u->path[u->npath - 1][1] : -1, u->nx, u->ny, u->state, u->stance, u->job, u->target, u->facing, (int)(u->stunUntil > s.tick));
		}
		if (audit) { const char *bad = auditStep(&aud, &s); if (bad) { printf("%-34s at %u: %s\n", map, s.tick, bad); auditFree(&aud); return 1; } }
		for (p = 1; p <= 8; p++) {                              /* neither stock below nothing, and neither grows past what the stores hold */
			if (s.butanium[p] < 0 || s.supplies[p] < 0 || s.influence[p] < 0 || s.influence[p] > 5000 || (!(p == 1 && getenv("SWEEP_FORCE")) && ((s.butanium[p] > wasB[p] && s.butanium[p] > limB[p]) || (s.supplies[p] > wasS[p] && s.supplies[p] > limS[p]) || (!s.food && (s.supplies[p] != wasS[p] || s.hungry[p]))))) {
				printf("%-34s player %d has %ld butanium (was %ld, stores hold %ld), %ld supplies (was %ld, hold %ld), %ld influence after %.1f s\n", map, p, s.butanium[p], wasB[p], limB[p], s.supplies[p], wasS[p], limS[p], s.influence[p], (t + 1) / (double)SIM_HZ);
				return 1;
			}
			if (s.butanium[p] > wasB[p]) gotB += s.butanium[p] - wasB[p];
		}
		for (i = 0; i < SIM_MAXSITES; i++)                      /* a site given up (its builder has no way there) pays its price back, whatever the stores hold */
			if (waiting[i] && s.site[i].state == SITE_FREE && s.site[i].owner >= 1 && s.site[i].owner <= 8 && s.resources[s.site[i].owner] > most[s.site[i].owner]) most[s.site[i].owner] = s.resources[s.site[i].owner];
		for (p = 1; p <= 8; p++) {
			long lim = simStoreLimit(&s, p);
			if (lim < wasLim[p] && wasR[p] > most[p]) most[p] = wasR[p];   /* a store fell: what it held then it keeps (what the game does with it is not known) */
			wasLim[p] = lim;
			if (s.resources[p] < 0 || (s.resources[p] > (most[p] > lim ? most[p] : lim) && !(p == 1 && (getenv("SWEEP_LAY") || getenv("SWEEP_FORCE"))))) { printf("%-34s player %d has %ld resources after %.1f s (stores hold %ld; it had %ld a step before, and since the start never less than %ld)\n", map, p, (long)s.resources[p], (t + 1) / (double)SIM_HZ, lim, wasR[p], most[p]); return 1; }
			if (s.resources[p] < most[p]) most[p] = s.resources[p] > lim ? s.resources[p] : lim;   /* above the limit only what it started with, and only downwards */
		}
		if (check(&s, t + 1)) { printf("%-34s broken after %.1f s (above)\n", map, (t + 1) / (double)SIM_HZ); return 1; }
		for (i = 0; i < s.nUnit; i++) {
			const Unit *u = &s.unit[i];
			if (u->state != UNIT_ALIVE || !u->npath || u->sx != sx[i] || u->sy != sy[i]) { sx[i] = u->sx; sy[i] = u->sy; moved[i] = t; }
			else if (t - moved[i] == STUCK) {
				stuck++;
				if (getenv("SWEEP_TRACE")) printf("%-34s   unit %d type %d owner %d stands at %d,%d with a way to go since %.0f s\n", map, i, u->type, u->owner, u->sx, u->sy, moved[i] / (double)SIM_HZ);
			}
		}
	}
	for (i = 0; i < s.nUnit; i++) {
		left += simAlive(&s.unit[i]);
		if ((owner0[i] == 9 || owner0[i] == 11) && s.unit[i].owner >= 1 && s.unit[i].owner <= 8) hired++;
		else if (s.unit[i].type != type0[i]) trained++;
	}
	for (p = 1; p <= 8; p++) {
		uint32_t d = s.discovered[p];
		cut += s.gathered[p]; built += (int)s.built[p]; dry += s.dry[p]; hungry += s.hungry[p];
		if (d >> SIM_RESEARCH2) { printf("%-34s player %d has research %08x\n", map, p, (unsigned)d); return 1; }
	}
	researched = 0;
	for (p = 1; p <= 8; p++) { uint32_t d = s.discovered[p]; for (; d; d &= d - 1) researched++; }
	if (level) {
		int own = 0, held = 0;
		for (i = 0; i < s.nUnit; i++) { own += s.unit[i].owner == 1 && simAlive(&s.unit[i]); held += s.unit[i].owner == 10 && simAlive(&s.unit[i]); }
		printf("%-34s level %2d: %s", map, level, v.state == GAME_ON ? "open" : v.state == GAME_WON ? "WON" : "lost");
		if (v.state != GAME_ON) printf(" after %u s", (unsigned)(v.endTick / SIM_HZ));
		printf("%s; end marker %d,%d; player 1 has %d units, %d wait to be rescued\n", v.playable2 ? "" : " (cannot be won yet)", w.markX, w.markY, own, held);
		if (v.state == GAME_LOST && getenv("SWEEP_FORCE")) for (i = 0; i < w.nThing; i++) if (w.thing[i].type == WW2_TRIP || w.thing[i].type == WW2_REMOTE) printf("%-34s   mine: thing %d type %d kind %d owner %d at %d,%d\n", map, i, w.thing[i].type, w.thing[i].kind, w.thing[i].owner, w.thing[i].x / WORLD_SQ, w.thing[i].y / WORLD_SQ);
		if (v.state == GAME_LOST && getenv("SWEEP_FORCE")) for (i = 0; i < s.nUnit; i++) if (s.unit[i].must) printf("%-34s   must live: unit %d type %d owner %d state %d at %d,%d hp %d\n", map, i, s.unit[i].type, s.unit[i].owner, s.unit[i].state, s.unit[i].sx, s.unit[i].sy, s.unit[i].hp);
		if (v.state == GAME_LOST && getenv("SWEEP_FORCE")) printf("%-34s level %2d: lost with %d units, the leader %s, events %d\n", map, level, own, simLeader2(&s, 1) >= 0 ? "alive" : "gone", s.ev2);
		if (getenv("SWEEP_ITEM")) for (i = 0; i < w.nThing; i++) if (simItemKind2(&s, i) == atoi(getenv("SWEEP_ITEM"))) {
			int j, q, by = -1;
			for (j = 0; j < s.nUnit && by < 0; j++) for (q = 0; q < SIM_SLOTS; q++) if (s.unit[j].item[q] == i + 1) by = j;
			printf("%-34s   item %d kind %d thing-kind %d hidden %d at %d,%d held by %d", map, i, simItemKind2(&s, i), w.thing[i].kind, w.thing[i].hidden, w.thing[i].x / WORLD_SQ, w.thing[i].y / WORLD_SQ, by);
			if (by >= 0) printf(" (type %d owner %d state %d at %d,%d)", s.unit[by].type, s.unit[by].owner, s.unit[by].state, s.unit[by].sx, s.unit[by].sy);
			putchar('\n');
		}
		if (getenv("SWEEP_BOX")) { int x0, y0, x1, y1; if (sscanf(getenv("SWEEP_BOX"), "%d,%d,%d,%d", &x0, &y0, &x1, &y1) == 4) for (i = 0; i < w.nThing; i++) { const Thing *th = &w.thing[i]; int x = th->x / WORLD_SQ, y = th->y / WORLD_SQ; if (th->kind != THING_GONE && th->kind != THING_FEATURE && x >= x0 && x <= x1 && y >= y0 && y <= y1) printf("%-34s   thing %d kind %d type %d owner %d at %d,%d hp %d\n", map, i, th->kind, th->type, th->owner, x, y, s.bhp[i]); } }
		if (getenv("SWEEP_LAY")) {
			for (i = 0; i < w.nThing; i++) if (w.thing[i].kind == THING_BRIDGE) printf("%-34s   bridge: thing %d type %d kind %d frame %d owner %d at %d,%d hp %d\n", map, i, w.thing[i].type, w.thing[i].kind, w.thing[i].frame, w.thing[i].owner, w.thing[i].x / WORLD_SQ, w.thing[i].y / WORLD_SQ, s.bhp[i]);
			for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == 1 && simAlive(&s.unit[i]) && simMayLay2(&s, i, LAY2_BRIDGE) == 0) { printf("%-34s   layer: unit %d at %d,%d job %d path %d\n", map, i, s.unit[i].sx, s.unit[i].sy, s.unit[i].job, s.unit[i].npath); break; }
		}
		if (v.state == GAME_ON && getenv("SWEEP_FORCE")) for (int k = 0; k < 2; k++) {
			const uint8_t *r = k ? v.alt2 : v.goal2; int e;
			if (k && !v.hasAlt2) break;
			printf("%-34s   %s: leader %d;", map, k ? "other way" : "goal", r[166]);
			for (e = 0; e < 10; e++) if (r[167 + 9 * e] != 255) printf(" bring kind %d type %d x%d to %s (class %d type %d) within %d;", r[167 + 9 * e], r[168 + 9 * e], r[173 + 9 * e], r[174 + 9 * e] ? "the marker" : "an object", r[169 + 9 * e] | r[170 + 9 * e] << 8, r[171 + 9 * e] | r[172 + 9 * e] << 8, r[175 + 9 * e]);
			putchar('\n');
		}
		if (v.state == GAME_ON && getenv("SWEEP_FORCE")) {
			const char *why = victoryUnmet(), *at = strstr(why, ": unit ");
			printf("%-34s level %2d: unmet: %s\n", map, level, why);
			if (at) { const Unit *u = &s.unit[atoi(at + 7)]; printf("%-34s   that unit: state %d aboard %d allied %d hp %d\n", map, u->state, u->aboard, simAllied(&s, 1, u->owner), u->hp); }
		}
		if (play) {                                         /* where a win leads, by either answer to the map's question; why it was lost */
			int ask = 0, n0 = v.state == GAME_WON ? victoryNext2(&v, &s, 0, &ask) : 0;
			if (v.state == GAME_LOST) printf("%-34s level %2d: lost with %d units, the leader %s, events %s%s\n", map, level, own, simLeader2(&s, 1) >= 0 ? "alive" : "gone",
			                                 s.ev2 & EV2_MUST ? "must-live-died " : "", s.ev2 & EV2_LEFT ? "one-got-away" : "");
			if (v.state != GAME_WON) p2Left(&s, &v, 1, map);
			if (v.state == GAME_WON && n0 < 0) printf("%-34s level %2d: next map %d or %d (question %d)\n", map, level, victoryNext2(&v, &s, 1, NULL), victoryNext2(&v, &s, 2, NULL), ask);
			else if (v.state == GAME_WON) printf("%-34s level %2d: next map %d%s\n", map, level, n0, v.end2 ? " (the second way)" : "");
			return 0;
		}
		if (level == 23 && v.state == GAME_ON) {            /* its two parts: with players 2 and 3 taken off the map the person's Obblinox change sides */
			int turn = 0, left = 0, k;
			if (s.phase2) { printf("%-34s level 23 is in its second part by itself\n", map); return 1; }
			for (i = 0; i < s.nUnit; i++) {
				Unit *u = &s.unit[i];
				if (u->owner == 1 && simAlive(u) && (u->type == 35 || u->type == 36 || u->type == 39 || u->type == 40)) turn++;
				if ((u->owner == 2 || u->owner == 3) && u->state != UNIT_DEAD) { u->state = UNIT_DEAD; u->hp = 0; w.thing[u->thing].hidden = 1; }   /* the test's own hand */
			}
			for (k = 0; k < 2 * SIM_HZ; k++) { simStep(&s); if (k % SIM_HZ == 0) victoryStep(&v, &s, 1); }
			for (i = 0; i < s.nUnit; i++) {
				const Unit *u = &s.unit[i];
				if (u->owner == 1 && simAlive(u) && (u->type == 35 || u->type == 36 || u->type == 39 || u->type == 40)) left++;
				if (u->owner == 2 && u->state != UNIT_DEAD) turn--;      /* alive or just now dying: they are fought at once */
			}
			printf("%-34s level 23: second part %d; %d Obblinox of the person's left, %d more or fewer of player 2's than went over; game %s\n", map, s.phase2, left, -turn, v.state == GAME_ON ? "on" : v.state == GAME_WON ? "won" : "lost");
			if (!s.phase2 || left || turn || v.state != GAME_ON) return 1;
		}
		if (v.state == GAME_ON) {                           /* one that has to live: with it dead the mission is lost */
			int must = 0;
			for (i = 0; i < s.nUnit; i++) must += s.unit[i].must && simAlive(&s.unit[i]);
			if (must) {
				s.ev2 |= EV2_MUST;
				if (victoryStep(&v, &s, 1) != GAME_LOST) { printf("%-34s level %d is not lost with one that has to live dead\n", map, level); return 1; }
				printf("%-34s level %2d: %d unit(s) have to live\n", map, level, must);
			}
		}
	}
	for (i = 0; i < s.nUnit; i++) {
		const Unit *u = &s.unit[i]; int k;
		extended += u->trained;
		for (k = 0; k < 10; k++)
			if (u->state == UNIT_ALIVE && u->trained && simSkill2(&s, u, k) > s.stats[u->type].skill[k] && simSkill2(&s, u, k) > s.skillMax[s.stats[u->type].side5][k]) { printf("%-34s unit %d (type %d) has skill %d at %d\n", map, i, u->type, k, simSkill2(&s, u, k)); return 1; }
	}
	for (i = 0; i < s.nUnit; i++) if (s.unit[i].state == UNIT_ALIVE && s.unit[i].type == 83 && s.unit[i].owner >= 1 && s.unit[i].owner <= 8) { bots++; atWork += s.unit[i].job == JOB_BUTANIUM && s.unit[i].jobt; }
	if (useAi) {
		int n = 0, b = 0, h = 0, tr = 0, r = 0, g = 0, e = 0, wv = 0;
		if (getenv("SWEEP_TRACE")) for (p = 1; p <= 8; p++) {   /* each player's buildings: type at square */
			if (!ai.on[p]) continue;
			printf("%-34s   player %d (side %d):", map, p, ai.race[p] + 1);
			for (i = 0; i < w.nThing; i++) if (w.thing[i].kind == THING_BUILDING && w.thing[i].owner == p) printf(" %d@%d,%d", w.thing[i].type, w.thing[i].x / WORLD_SQ, w.thing[i].y / WORLD_SQ);
			printf("; kind %d attacks %d: %d builds, %d hires, %d trainings, %d outings\n", ai.two.kind[p], ai.two.attacks[p], ai.two.builds[p], ai.two.hires[p], ai.two.trains[p], ai.two.outings[p]);
		}
		for (p = 1; p <= 8; p++) { n += ai.on[p]; b += ai.two.builds[p]; h += ai.two.hires[p]; tr += ai.two.trains[p]; r += ai.two.gifts[p]; g += ai.two.greaters[p]; e += ai.two.extends[p]; wv += ai.two.outings[p]; }
		printf("%-34s %-22.22s %d computer players: %2d buildings ordered, %2d hires (%d hired), %2d trainings (%d trained), %d free discoveries, %d made greater, %d extended trainings, %2d outings; %6ld cut, %4u hits, %3u fell, %d of %d units left; %d stood a minute\n",
		       map, w.title, n, b, h, hired, tr, trained, r, g, e, wv, cut, (unsigned)s.hits, (unsigned)s.deaths, left, start, stuck);
		return 0;
	}
	printf("%-34s %-22.22s %4d units, %4d after %d min; %5u hits %5u misses %4u fell; %6ld cut, %2d hired, %2d trained, %d of %d built, %d made greater, %d researched, %d extended; butanium +%ld, %d of %d Workbots at work, %d dry %d hungry; %d stood a minute\n", map, w.title, start, left, minutes, (unsigned)s.hits, (unsigned)s.misses, (unsigned)s.deaths, cut, hired, trained, built, ordered, greater, researched, extended, gotB, atWork, bots, dry, hungry, stuck);
	return 0;
}

static int byName(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

/* The campaigns' order (victoryNext2): whatever happened on a map and whatever is answered, the
 * map that follows is a later one of the same campaign, or the campaign is over; every question
 * is one of the game's seven. Prints what can be reached from each campaign's first map. */
static int orderCheck(void)
{
	static Victory v; static Sim s;
	int c, L, bad = 0;
	for (c = 0; c < 4; c++) {
		uint8_t seen[49] = { 0 }; int n = 0;
		seen[c * 12 + 1] = 1;
		for (L = c * 12 + 1; L <= c * 12 + 12; L++) {
			int e, end, pick;
			if (!seen[L]) continue;
			n++;
			for (e = 0; e < 32; e++) for (end = 0; end < 2; end++) for (pick = 0; pick < 3; pick++) {
				int ask = -1, to;
				memset(&v, 0, sizeof v); v.level2 = L; v.end2 = (uint8_t)end; s.ev2 = (uint16_t)e;
				to = victoryNext2(&v, &s, pick, &ask);
				if (to == -1 && !pick && ask >= 0 && ask <= 18 && ask % 3 == 0) continue;
				if (to == 0 || (to > L && to <= c * 12 + 12)) { if (to) seen[to] = 1; continue; }
				printf("order: after level %d (events %d, ending %d, answer %d) comes %d (question %d)\n", L, e, end, pick, to, ask); bad = 1;
			}
		}
		printf("order: campaign %d reaches %d of its 12 maps; not:", c + 1, n);
		for (L = c * 12 + 1; L <= c * 12 + 12; L++) if (!seen[L]) printf(" %d", L);
		printf("\n");
	}
	return bad;
}

/* SWEEP_CARRY: each campaign's twelve maps one after the other, as if each were won at once: the
 * leader (another of the side's wherever the map lets one be picked) trains and takes a thing,
 * as many units as there is room for are kept and all of them chosen. On the next map the leader
 * must have what its type had, the chosen units must stand on the map's hero places with their
 * trainings, as many as the map takes and no more, and every thing must be in one place. */
static int carryCheck(const char *dir)
{
	static World w; static Sim s; static Hall h;
	char exe[1024], err[256], map[64]; int c, k, bad = 0;
	if (ww2ExeFind(dir, exe, sizeof exe)) { printf("carry: no WARWIND2.EXE\n"); return 1; }
	for (c = 0; c < 4 && !bad; c++) {
		int nl, first = simLeaderFirst2(c + 1, &nl), picked = 0, kept = 0, brought = 0, given = 0, asked = 0;
		hallInit2(&h);
		for (k = 0; k < 12 && !bad; k++) {
			SimHero in[HALL_SLOTS]; uint8_t slot[HALL_SLOTS];
			int L = c * 12 + k + 1, i, j, l, places = 0, limit, base = 0, now = 0, n, came, may = 0, used;
			Unit *u;
			snprintf(map, sizeof map, "SCENARIO/LEVELS/LEVELS.DAT:%d", L - 1);
			if (worldLoad(&w, dir, map, err, sizeof err) || simInit(&s, &w, exe)) { printf("carry: level %d does not load\n", L); return 1; }
			s.human = 1;
			for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner >= 90) { printf("carry: level %d: unit %d is still a hero place\n", L, i); bad = 1; }
			while (places < SIM_HERO_PLACES && s.heroX[places] >= 0) places++;
			if (w.bring2 > places && L != 42) { printf("carry: level %d takes %d units and has %d places\n", L, w.bring2, places); bad = 1; }   /* map 42 says seven and has five */
			limit = w.bring2 < places ? w.bring2 : places;
			hallLeaders2(&h, &s, 1, c + 1);
			if (h.nLead > 1) { h.leadType = h.leadChoice[(k + c) % h.nLead]; asked++; }   /* another one now and then */
			if ((l = simLeaderStart2(&s, 1, c + 1, h.leadType)) < 0) { printf("carry: level %d has no leader\n", L); return 1; }
			simLeadersBack2(&s, 1, c + 1, h.lead, h.leadHas);
			u = &s.unit[l];
			if (h.nLead > 1 && u->type != h.leadType) { printf("carry: level %d: leader of type %d, picked %d\n", L, u->type, h.leadType); bad = 1; }
			if (h.nLead > 1 && (simLeaderPick2(&s, 1, c + 1, h.leadChoice[0], h.lead, h.leadHas) || u->type != h.leadChoice[0]
			                    || simLeaderPick2(&s, 1, c + 1, h.leadType, h.lead, h.leadHas) || u->type != h.leadType)) { printf("carry: level %d: the leader cannot be changed\n", L); bad = 1; }
			if (u->type < first || u->type >= first + nl) { printf("carry: level %d: its leader is of type %d\n", L, u->type); bad = 1; }
			else if (h.leadHas[u->type - first]) {            /* what this one had when it last saw a map won */
				const SimHero *was = &h.lead[u->type - first]; int room = s.stats[u->type].carry > SIM_SLOTS ? SIM_SLOTS : s.stats[u->type].carry;
				if (u->trained != was->trained) { printf("carry: level %d: leader type %d has %d trainings, had %d\n", L, u->type, u->trained, was->trained); bad = 1; }
				for (j = 0; j < room; j++)
					if ((u->item[j] ? s.item[u->item[j] - 1] : 0) != was->item[j]) { printf("carry: level %d: leader type %d carries %d in place %d, had %d\n", L, u->type, u->item[j] ? s.item[u->item[j] - 1] : 0, j, was->item[j]); bad = 1; }
				given++;
			}
			for (i = 0; i < s.nUnit; i++) base += s.unit[i].owner == 1 && simAlive(&s.unit[i]);
			for (i = 0, n = 0; i < HALL_SLOTS; i++) if (h.used[i] && h.chosen[i] && ++n > limit) h.chosen[i] = 0;   /* as the screen does: no more than the map takes */
			n = hallChosen(&h, in, slot);
			came = simPlaceHeroes(&s, 1, in, slot, n);
			for (i = 0; i < s.nUnit; i++) now += s.unit[i].owner == 1 && simAlive(&s.unit[i]);
			if (came != n || now != base + n) { printf("carry: level %d: %d chosen, %d came, units %d to %d\n", L, n, came, base, now); bad = 1; }
			for (i = 0; i < came; i++) {                    /* the i-th of them is the i-th new unit, at its place or within three squares of it */
				const Unit *v = &s.unit[s.nUnit - came + i];
				if (v->type != in[i].type || v->trained != in[i].trained || v->owner != 1 || abs(v->sx - s.heroX[i]) > 3 || abs(v->sy - s.heroY[i]) > 3)
					{ printf("carry: level %d: kept unit %d (type %d) came as type %d at %d,%d, place %d,%d\n", L, i, in[i].type, v->type, v->sx, v->sy, s.heroX[i], s.heroY[i]); bad = 1; }
			}
			if (!itemsWhole(&s, map)) bad = 1;
			brought += came;
			/* the map is "played": the leader trains once more and takes a thing that lies about; one unit that may be kept trains */
			u = &s.unit[l];
			u->trained = (uint8_t)(u->trained < 3 ? u->trained + 1 : 3);
			for (i = 0; i < w.nThing && simFreeSlots(&s, u) > 0; i++)
				if (w.thing[i].type == WORLD_WW2_ITEM && w.thing[i].kind == THING_FEATURE && s.item[i]) {
					for (j = 0; j < SIM_SLOTS && u->item[j]; j++) ;
					if (j < SIM_SLOTS) { u->item[j] = (uint16_t)(i + 1); w.thing[i].kind = THING_GONE; }
					break;
				}
			for (i = 0; i < s.nUnit; i++) if (simHallMay(&s, 1, i)) { if (!may) s.unit[i].trained = 1; may++; }
			used = hallCount(&h);
			hallAfterWin2(&h, &s, 1, c + 1);
			if (h.ncand != (may < HALL_CANDIDATES ? may : HALL_CANDIDATES) || hallCount(&h) != used - n) { printf("carry: level %d: %d units may be kept, %d listed; %d places used, were %d with %d chosen\n", L, may, h.ncand, hallCount(&h), used, n); bad = 1; }
			if (!h.leadHas[u->type - first] || h.lead[u->type - first].trained != u->trained || h.leadType != u->type) { printf("carry: level %d: the leader (type %d) is not stored as it is\n", L, u->type); bad = 1; }
			for (i = 0; i < h.ncand; i++) for (j = 0; j < SIM_SLOTS; j++)
				if (h.cand[i].item[j] && h.cand[i].item[j] - 1 >= ITEM2_QUEST && h.cand[i].item[j] - 1 <= 28) { printf("carry: level %d: a unit keeps a mission's own thing (kind %d)\n", L, h.cand[i].item[j] - 1); bad = 1; }
			if (may && h.cand[0].trained != 1) { printf("carry: level %d: the first unit's training is not listed\n", L); bad = 1; }
			while (hallCount(&h) < HALL_SLOTS && h.ncand > 0) { h.sel = -1; if (hallAdd(&h)) break; kept++; }
			for (i = 0; i < HALL_SLOTS; i++) if (h.used[i] && !h.chosen[i]) hallChoose(&h, i, HALL_SLOTS);
			picked += h.nLead > 1;
			simFree(&s); worldFree(&w);
		}
		printf("carry: campaign %d: the leader was picked on %d maps and got its things back on %d; %d units kept, %d brought along\n", c + 1, asked, given, kept, brought);
		(void)picked;
	}
	return bad;
}

int main(int argc, char **argv)
{
	static char names[MAXMAPS][64];
	int n = 0, i, minutes = 3, running = 0, next = 0, failed = 0, jobs = (int)sysconf(_SC_NPROCESSORS_ONLN);
	pid_t pid[MAXMAPS]; time_t started[MAXMAPS];
	if (argc < 2) { fprintf(stderr, "usage: sweep2 WARWIND2_DIR [MINUTES] [MAP...]\n"); return 2; }
	if (getenv("SWEEP_CARRY")) { int bad = carryCheck(argv[1]); printf("sweep2 carry: %s\n", bad ? "FAILED" : "48 maps, 0 failed"); return bad; }
	if (argc > 2) minutes = atoi(argv[2]) > 0 ? atoi(argv[2]) : 3;
	if (argc > 3) for (i = 3; i < argc && n < MAXMAPS; i++) snprintf(names[n++], sizeof names[0], "%s", argv[i]);
	else {
		static const char *sub[] = { "DATA/NETWORK", "Data/NETWORK", "data/network" };
		char path[1100]; DIR *d = NULL; struct dirent *e; int first, k;
		for (i = 0; i < 58; i++) snprintf(names[n++], sizeof names[0], "SCENARIO/LEVELS/LEVELS.DAT:%d", i);
		for (k = 0; k < 3 && !d; k++) { snprintf(path, sizeof path, "%s/%s", argv[1], sub[k]); d = opendir(path); }
		first = n;
		while (d && (e = readdir(d)) && n < MAXMAPS)
			if (strstr(e->d_name, ".LVL") || strstr(e->d_name, ".lvl")) snprintf(names[n++], sizeof names[0], "NETWORK/%.48s", e->d_name);
		if (d) closedir(d);
		qsort(names[first], (size_t)(n - first), sizeof names[0], byName);
	}
	if (jobs < 1) jobs = 1;
	if (getenv("SWEEP_GOALS") && orderCheck()) failed++;
	if (getenv("SWEEP_GAMEAI")) {
		void *m = mmap(NULL, 3 * sizeof(long), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
		if (m != MAP_FAILED) { gameAiTotal = m; memset(m, 0, 3 * sizeof(long)); }
	}
	setvbuf(stdout, NULL, _IOLBF, 0);
	for (i = 0; i < n; i++) pid[i] = 0;
	while (next < n || running) {
		while (running < jobs && next < n) {
			fflush(stdout);
			if ((pid[next] = fork()) == 0) _exit(sweepMap(argv[1], names[next], minutes));
			started[next] = time(NULL); running++; next++;
		}
		{
			int st; pid_t r = waitpid(-1, &st, WNOHANG);
			if (r > 0) {
				for (i = 0; i < next && pid[i] != r; i++) ;
				running--;
				if (i < next) {
					pid[i] = 0;
					if (WIFSIGNALED(st)) { printf("%-34s CRASHED (signal %d)\n", names[i], WTERMSIG(st)); failed++; }
					else if (WEXITSTATUS(st)) failed++;
				}
				continue;
			}
			for (i = 0; i < next; i++)
				if (pid[i] > 0 && time(NULL) - started[i] > HANG_SECONDS) { printf("%-34s HUNG (no end after %d s)\n", names[i], HANG_SECONDS); kill(pid[i], SIGKILL); }
			{ struct timespec ts = { 0, 50000000L }; nanosleep(&ts, NULL); }
		}
	}
	if (gameAiTotal && n >= 80 && (gameAiTotal[0] < 10 || gameAiTotal[1] < 50 || gameAiTotal[2] < 1)) {   /* all the maps: the plans train, build and make greater */
		printf("all maps: the computer players ordered %ld trainings, %ld buildings, %ld greater (fewer than 10, 50, 1)\n", gameAiTotal[0], gameAiTotal[1], gameAiTotal[2]); failed++;
	}
	printf("sweep2: %d maps, %d failed\n", n, failed);
	return failed ? 1 : 0;
}
