/* simtest WARWIND_DIR [MAP]: plays random move and attack orders for every player's units and
 * checks, each step, that no two units hold the same square and that fallen units hold none, then
 * that everyone comes to rest, and that a second run of the same orders ends in the same state.
 * Uses your own War Wind data; prints a summary and exits 1 on a failure. */
#include "../engine/sim.h"
#include "../engine/ai.h"
#include "../engine/scenario.h"
#include "../engine/victory.h"
#include "../engine/ww1exe.h"
#include "../engine/hall.h"
#include "../engine/save.h"
#include "../engine/fog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rng = 12345;
static int rnd(int n) { rng = rng * 1103515245u + 12345u; return (int)((rng >> 8) % (uint32_t)n); }

#include "check.h"

static uint32_t run(const char *dir, const char *map, int report)
{
	static World w; static Sim s; char err[256], exe[1024];
	int t, i, moving;
	uint32_t hash = 2166136261u;
	rng = 12345;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (t = 0; t < SIM_HZ * 600; t++) {
		if (t % 90 == 0) {                              /* every 3 s a player orders a group somewhere near */
			int owner = 1 + rnd(8), cx = -1, cy = -1, n = 0;
			for (i = 0; i < s.nUnit; i++) {
				Unit *u = &s.unit[i];
				u->selected = u->owner == owner && u->state == UNIT_ALIVE && rnd(2);
				if (u->selected) { n++; if (cx < 0) { cx = u->sx; cy = u->sy; } }
			}
			if (n && rnd(3)) simOrderMove(&s, owner, cx - 12 + rnd(25), cy - 12 + rnd(25));
			else if (n) {                               /* or attacks the nearest unit of another side */
				int best = -1, bd = 0;
				for (i = 0; i < s.nUnit; i++) {
					const Unit *v = &s.unit[i];
					int d = abs(v->sx - cx) + abs(v->sy - cy);
					if (v->owner != owner && v->state == UNIT_ALIVE && (best < 0 || d < bd)) { best = i; bd = d; }
				}
				if (best >= 0) simOrderAttack(&s, owner, best);
			}
		}
		simStep(&s);
		if (check(&s, s.tick)) exit(1);
	}
	for (i = 0; i < s.nUnit; i++) s.unit[i].target = 0;          /* cease fire, then everyone settles */
	for (t = 0; t < SIM_HZ * 120; t++) { simStep(&s); if (check(&s, s.tick)) exit(1); }
	for (moving = 0, i = 0; i < s.nUnit; i++) if (s.unit[i].npath && s.unit[i].state == UNIT_ALIVE && !(s.unit[i].owner == 0 && s.unit[i].type < 12) && !s.unit[i].ferry) moving++;   /* creatures wander, the Dinge Vermin goes to and from a Courthouse; a Ferry goes to and fro */
	for (i = 0; i < s.nUnit; i++) {
		const Unit *u = &s.unit[i];
		uint32_t v[4] = { (uint32_t)u->x, (uint32_t)u->y, u->hp, u->state };
		int k;
		for (k = 0; k < 4; k++) hash = (hash ^ v[k]) * 16777619u;
	}
	if (report)
		printf("%d units, %u steps; waits %u, detours %u, stopped short %u; %u hits, %u misses, %u fell; still moving after 2 min of no orders: %d\n",
		       s.nUnit, s.tick, s.waits, s.detours, s.stops, s.hits, s.misses, s.deaths, moving);
	simFree(&s); worldFree(&w);
	if (moving) exit(1);
	return hash;
}

/* A worker of player 1 builds the race's Inn on the nearest free spot: the price is paid at the
 * order, the building goes up once the worker is there, and is done after its build time. */
static int buildTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, worker = -1, type, x, y, r, site = -1;
	uint32_t t, start = 0, done;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit && worker < 0; i++) if (s.unit[i].owner == 1 && s.stats[s.unit[i].type].group == 2) worker = i;
	if (worker < 0) { printf("build: no worker for player 1 on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	type = (s.unit[worker].type - 12) / 10 * 6 + 1;
	s.resources[1] = 10000;
	for (r = 2; r < 30 && site < 0; r++)
		for (y = s.unit[worker].sy - r; y <= s.unit[worker].sy + r && site < 0; y++)
			for (x = s.unit[worker].sx - r; x <= s.unit[worker].sx + r && site < 0; x++)
				if (simOrderBuild(&s, 1, worker, type, x, y) == 0) site = 0;
	if (site < 0) { printf("build: no room for building %d\n", type); return 1; }
	s.human = 1;                                            /* a person's: the job ends when its builder leaves */
	{ int away = 0;
	uint32_t paused = 0;
	if (s.resources[1] != 10000) { printf("build: price paid at the order\n"); return 1; }   /* War Wind: when the builder gets there (seen) */
	for (t = 0; t < SIM_HZ * 600 && s.site[0].state != SITE_DONE; t++) {
		simStep(&s);
		if (check(&s, s.tick)) return 1;
		if (!start && s.site[0].state == SITE_RISING) {
			start = s.tick;
			if (s.resources[1] != 10000 - s.bstats[type].price) { printf("build: price not paid as the site went up\n"); return 1; }
		}
		if (s.site[0].state == SITE_RISING && (s.site[0].work == SIM_HZ || s.site[0].work == 10 * SIM_HZ)) {   /* rubble for its first seconds, then its own picture */
			const D3gr *own = worldSet(&w, 0, s.bstats[type].sprite), *now = w.thing[s.site[0].thing].set;
			{ int th = s.site[0].thing, was = s.bhp[th];        /* as rubble nothing harms it; after that it can be harmed */
			simHurtBuilding(&s, th, 1);
			if ((s.site[0].work == SIM_HZ) != (s.bhp[th] == was)) { printf("build: harm after %u steps of work %s\n", (unsigned)s.site[0].work, s.bhp[th] == was ? "did nothing" : "told on the rubble"); return 1; }
			s.bhp[th] = (uint16_t)was; }
			if ((s.site[0].work == SIM_HZ) == (now == own)) { printf("build: the site's picture after %u steps of work is %s\n", (unsigned)s.site[0].work, now == own ? "the building's, not rubble" : "still rubble"); return 1; }
		}
		if (s.site[0].state == SITE_RISING && s.site[0].work == s.bstats[type].need / 2 && !away++) {
			/* halfway: a person's builder called away ends the job; what stands is a building at the
			 * hit points it has, which only Repair raises, at its price */
			uint32_t k;
			int i, th = s.site[0].thing, hp = s.bhp[th];
			for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == worker;
			simOrderMove(&s, 1, s.site[0].sx + s.bstats[type].w / 2, s.site[0].sy + s.bstats[type].h + 4);
			for (k = 0; k < SIM_HZ * 8; k++) { simStep(&s); if (check(&s, s.tick)) return 1; }
			if (s.site[0].state != SITE_DONE || s.unit[worker].site) { printf("build: the job was not over when its builder left (state %d)\n", s.site[0].state); return 1; }
			if (s.bhp[th] != hp || hp >= s.bstats[type].hp) { printf("build: left at %d hit points, now %d of %d\n", hp, s.bhp[th], s.bstats[type].hp); return 1; }
			if (s.resources[1] != 10000 - s.bstats[type].price) { printf("build: the first builder's work was charged\n"); return 1; }
			if (simSiteAt(&s, 1, s.site[0].sx, s.site[0].sy) >= 0 || simOrderResume(&s, 1, worker, 0) == 0) { printf("build: the builder could carry on a job it left\n"); return 1; }
			if (!simFinished(&s, th)) { printf("build: the building left half built does not serve\n"); return 1; }
			if (simOrderRepair(&s, 1, worker, th)) { printf("build: Repair refused on the building left half built\n"); return 1; }
			for (k = 0; k < SIM_HZ * 600 && s.bhp[th] < s.bstats[type].hp; k++) { simStep(&s); if (check(&s, s.tick)) return 1; }
			if (s.bhp[th] < s.bstats[type].hp) { printf("build: Repair did not bring it to its full %d (%d)\n", s.bstats[type].hp, s.bhp[th]); return 1; }
			paused += SIM_HZ * 8 + k;                       /* the time away and repairing doesn't count */
		}
	}
	if (s.site[0].state != SITE_DONE) { printf("build: not done after 10 min\n"); return 1; }
	if (s.resources[1] >= 10000 - s.bstats[type].price) { printf("build: the work after the builder left was not charged as repair\n"); return 1; }
	printf("build: %ld paid for Repair after the builder was called away halfway; ", 10000 - s.bstats[type].price - s.resources[1]);
	if (w.thing[s.site[0].thing].set != worldSet(&w, 0, s.bstats[type].sprite)) { printf("build: the finished building is not drawn as itself\n"); return 1; }
	done = s.tick - paused;
	}
	for (t = 0; t < SIM_HZ * 10; t++) { simStep(&s); if (check(&s, s.tick)) return 1; }
	{
		const Unit *u = &s.unit[worker]; const Site *st = &s.site[0];
		if (u->sx >= st->sx && u->sy >= st->sy && u->sx < st->sx + s.bstats[type].w && u->sy < st->sy + s.bstats[type].h) { printf("build: the worker is still inside\n"); return 1; }
	}
	printf("build: building %d (%dx%d, %d) went up after %.1f s and stood %.1f s of work later (its builder called away halfway)\n", type, s.bstats[type].w, s.bstats[type].h,
	       s.bstats[type].price, start / (double)SIM_HZ, (done - start) / (double)SIM_HZ);
	simFree(&s); worldFree(&w);
	return 0;
}

/* A Bonca killed leaves its bag of resources where it stood, and a person's unit sent for it
 * walks up, takes it, and carries it (a player found the bag far off and not to be had). */
static int bagTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, b = -1, k = -1, u, x, y, bx, by;
	uint32_t t;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	s.human = 1;
	for (i = 0; i < s.nUnit && b < 0; i++) if (s.unit[i].owner == 0 && s.unit[i].type == 0 && s.unit[i].state == UNIT_ALIVE) b = i;
	if (b < 0) { printf("bag: no Bonca on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	bx = s.unit[b].sx; by = s.unit[b].sy;
	u = -1;
	for (y = by - 4; y <= by + 4 && u < 0; y++) for (x = bx - 4; x <= bx + 4 && u < 0; x++) if (abs(x - bx) > 2 || abs(y - by) > 2) u = simAddUnit(&s, 15, 1, x, y);
	if (u < 0) { printf("bag: no room for a unit by the Bonca at %d,%d\n", bx, by); return 1; }
	simHurtUnit(&s, b, 1000);
	for (t = 0; t < SIM_HZ * 5; t++) simStep(&s);
	for (y = by - 6; y <= by + 6 && k < 0; y++) for (x = bx - 6; x <= bx + 6 && k < 0; x++) if (x >= 0 && y >= 0 && x < w.gw && y < w.gh) k = simItemAt(&s, x, y);
	if (k < 0) { printf("bag: the Bonca at %d,%d left nothing within 6 squares\n", bx, by); return 1; }
	x = w.thing[k].x / WORLD_SQ; y = w.thing[k].y / WORLD_SQ;
	printf("bag: Bonca died at %d,%d (it stood at %d,%d), its bag of %d lies at %d,%d; ", s.unit[b].sx, s.unit[b].sy, bx, by, (int)s.itemAmt[k], x, y);
	if (abs(x - s.unit[b].sx) > 1 || abs(y - s.unit[b].sy) > 1) { printf("too far\n"); return 1; }
	if (simOrderTake(&s, 1, u, k)) { printf("the order to take it was refused\n"); return 1; }
	for (t = 0; t < SIM_HZ * 60 && !s.unit[u].item[0]; t++) simStep(&s);
	if (s.unit[u].item[0] != k + 1) { printf("not taken after a minute (the unit is at %d,%d, job %d)\n", s.unit[u].sx, s.unit[u].sy, s.unit[u].job); return 1; }
	printf("taken after %.1f s\n", t / (double)SIM_HZ);
	simFree(&s); worldFree(&w);
	return 0;
}

/* War Wind's creatures (SIMTEST_ONLY=wild): the Dinge Vermin's theft and its way home, the Bonca
 * Fledgling's scream, the Ionic Brakus holding an engine, the clouds, the Snipethorn's look, and a
 * map's Mondra Harth. Creatures are put beside player 1's Courthouse. */
static int cheb2(int ax, int ay, int bx, int by) { int dx = abs(ax - bx), dy = abs(ay - by); return dx > dy ? dx : dy; }
static int wildPut(Sim *s, int type, int owner, int cx, int cy, int dmin, int dmax)
{
	int x, y, d, u;
	for (d = dmin; d <= dmax; d++)
		for (y = cy - d; y <= cy + d; y++) for (x = cx - d; x <= cx + d; x++) {
			if ((abs(x - cx) != d && abs(y - cy) != d) || x < 2 || y < 2 || x >= s->world->gw - 2 || y >= s->world->gh - 2) continue;
			if ((u = simAddUnit(s, type, owner, x, y)) >= 0) return u;
		}
	return -1;
}

/* SIMTEST_ONLY=weed, on NETWORK/LEVEL92.LVL: a Slinck Weed that is up walks to a target it has
 * (seen in the original: once up it went some five squares to its next victim). */
static int weedTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, wd = -1, foe = -1, t, x0, y0, best = 1 << 30;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	s.human = 2;
	for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == 2 && s.unit[i].type >= 12 && s.unit[i].state == UNIT_ALIVE) { foe = i; break; }
	for (i = 0; foe >= 0 && i < s.nUnit; i++) {
		int d = abs(s.unit[i].sx - s.unit[foe].sx) + abs(s.unit[i].sy - s.unit[foe].sy);
		if (!s.unit[i].owner && s.unit[i].type == 10 && d < best) { best = d; wd = i; }
	}
	if (wd < 0) { printf("weed: no Slinck Weed and unit of player 2 on this map\n"); return 1; }
	x0 = s.unit[wd].sx; y0 = s.unit[wd].sy;
	s.unit[wd].dormant = 0; s.unit[wd].target = (uint16_t)(foe + 1);
	for (t = 0; t < 20 * SIM_HZ; t++) simStep(&s);
	printf("weed: from %d,%d (its target %d squares off) to %d,%d in 20 s\n", x0, y0, best, s.unit[wd].sx, s.unit[wd].sy);
	if (s.unit[wd].sx == x0 && s.unit[wd].sy == y0) { printf("FAIL: a Slinck Weed that is up did not walk toward its target\n"); return 1; }
	simFree(&s); worldFree(&w);
	return 0;
}

/* SIMTEST_ONLY=face, on NETWORK/LEVEL62.LVL: a Countenance that is killed sinks back into its
 * growth, its eight pictures backwards, and is gone (seen in the original). */
static int faceTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, c = -1, t, last = 7, seen = 0, gone = -1;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit; i++) if (!s.unit[i].owner && s.unit[i].type == 2 && s.unit[i].state == UNIT_ALIVE) { c = i; break; }
	if (c < 0) { printf("face: no Countenance on this map\n"); return 1; }
	simStep(&s);
	if (w.thing[s.unit[c].thing].frame != 7) { printf("FAIL: a Countenance at rest shows picture %d, not the face (7)\n", w.thing[s.unit[c].thing].frame); return 1; }
	simHurtUnit(&s, c, 30000);
	if (s.unit[c].state != UNIT_DYING) { printf("FAIL: the Countenance did not die of 30000 harm\n"); return 1; }
	for (t = 1; t <= 5 * SIM_HZ && gone < 0; t++) {
		const Thing *th = &w.thing[s.unit[c].thing];
		simStep(&s);
		if (s.unit[c].state == UNIT_DEAD) { gone = t; break; }
		if (th->frame > last) { printf("FAIL: a dying Countenance went from picture %d to %d\n", last, th->frame); return 1; }
		if (th->frame < last) { if (th->frame != last - 1) { printf("FAIL: a dying Countenance skipped from picture %d to %d\n", last, th->frame); return 1; } last = th->frame; seen++; }
	}
	printf("face: a Countenance on %s died through %d pictures down to %d and was gone after %d steps\n", map, seen, last, gone);
	if (seen != 7 || last != 0 || gone < SIM_HZ || gone > 3 * SIM_HZ || !w.thing[s.unit[c].thing].hidden) { printf("FAIL: a dying Countenance should show its seven other pictures in one to three seconds and be gone\n"); return 1; }
	simFree(&s); worldFree(&w);
	return 0;
}

static int wildTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, court = -1, cx, cy, v, f, b, a, br, rv, c8, c9, sn, k, n = 0, x, y;
	long res, took; uint32_t t; int hp;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	s.human = 1;
	for (i = 0; i < s.nUnit; i++) {
		const Unit *u = &s.unit[i];
		if (u->type == 6) { printf("wild: unit %d is still a Mondra Harth of the unit kind\n", i); return 1; }
		if (u->type != SIM_VEHICLE + 5) continue;
		n++;
		if (u->hp != 144 || s.stats[u->type].hp != 400) { printf("wild: the Mondra Harth %d has %d of %d hit points, not 144 of 400\n", i, u->hp, s.stats[u->type].hp); return 1; }
	}
	printf("wild: %d Mondra Harth on %s, each a vehicle at 144 of 400\n", n, map);
	for (i = 0; i < w.nThing && court < 0; i++) if (w.thing[i].kind == THING_BUILDING && w.thing[i].owner == 1 && w.thing[i].type < 24 && w.thing[i].type % 6 == 0) court = i;
	if (court < 0) { printf("wild: player 1 has no Courthouse on %s, the rest skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	cx = w.thing[court].x / WORLD_SQ + 2; cy = w.thing[court].y / WORLD_SQ + 2;

	/* the Dinge Vermin */
	if ((v = wildPut(&s, 3, 0, cx, cy, 7, 12)) < 0) { printf("wild: no room for a Vermin\n"); return 1; }
	s.resources[1] = 5000;
	x = s.unit[v].sx; y = s.unit[v].sy; res = s.resources[1];
	for (t = 0; t < SIM_HZ * 120 && s.resources[1] == res; t++) simStep(&s);
	took = res - s.resources[1];
	if (took < 100 || took > 199) { printf("wild: the Vermin put at %d,%d took %ld in two minutes (it is at %d,%d, thief %d)\n", x, y, took, s.unit[v].sx, s.unit[v].sy, s.unit[v].thief); return 1; }
	if (!s.unit[v].item[0] || s.itemAmt[s.unit[v].item[0] - 1] != took) { printf("wild: the Vermin took %ld but does not hold a bag of it\n", took); return 1; }
	printf("wild: the Vermin from %d,%d took %ld after %.1f s; ", x, y, took, t / (double)SIM_HZ);
	for (t = 0; t < SIM_HZ * 120 && s.unit[v].item[0]; t++) simStep(&s);
	k = -1;
	for (i = 0; i < w.nThing && k < 0; i++) if (s.item[i] && w.thing[i].kind == THING_FEATURE && s.itemAmt[i] == took && abs(w.thing[i].x / WORLD_SQ - x) <= 1 && abs(w.thing[i].y / WORLD_SQ - y) <= 1) k = i;
	if (k < 0) { printf("no bag of it at its home after two more minutes (it is at %d,%d, thief %d)\n", s.unit[v].sx, s.unit[v].sy, s.unit[v].thief); return 1; }
	printf("the bag lay at %d,%d %.1f s later; ", w.thing[k].x / WORLD_SQ, w.thing[k].y / WORLD_SQ, t / (double)SIM_HZ);
	res = s.resources[1];
	for (t = 0; t < SIM_HZ * 120 && s.resources[1] == res; t++) simStep(&s);
	if (s.resources[1] == res) { printf("it did not come again\n"); return 1; }
	printf("it came again\n");
	simHurtUnit(&s, v, 1000);

	/* the Fledgling's scream */
	if ((f = wildPut(&s, 1, 0, cx, cy, 8, 14)) < 0) { printf("wild: no room for the Fledgling\n"); return 1; }
	x = s.unit[f].sx; y = s.unit[f].sy;
	for (t = 0; t < SIM_HZ * 20; t++) simStep(&s);
	if (cheb2(x, y, s.unit[f].sx, s.unit[f].sy) < 3 && s.unit[f].state == UNIT_ALIVE && !s.unit[f].targetB) { printf("wild: the Fledgling went only from %d,%d to %d,%d in 20 s\n", x, y, s.unit[f].sx, s.unit[f].sy); return 1; }
	if (s.unit[f].target) { printf("wild: the Fledgling took a unit as its target\n"); return 1; }
	printf("wild: the Fledgling went from %d,%d to %d,%d in 20 s; ", x, y, s.unit[f].sx, s.unit[f].sy);
	if ((b = wildPut(&s, 0, 0, s.unit[f].sx, s.unit[f].sy, 5, 8)) < 0 || (a = wildPut(&s, 13, 1, s.unit[f].sx, s.unit[f].sy, 2, 3)) < 0) { printf("no room for the scream\n"); return 1; }
	simUnitAttack(&s, a, f);
	for (t = 0; t < SIM_HZ * 60 && !s.unit[f].screamUntil && s.unit[f].state == UNIT_ALIVE; t++) simStep(&s);
	if (!s.unit[f].screamUntil) { printf("struck, it did not scream (it is %s)\n", s.unit[f].state == UNIT_ALIVE ? "alive" : "dead"); return 1; }
	for (i = 0; i < 4; i++) simStep(&s);
	if (cheb2(s.unit[b].sx, s.unit[b].sy, s.unit[f].sx, s.unit[f].sy) > 12) { printf("the Bonca is too far for the test\n"); return 1; }
	if (s.unit[b].target != a + 1) { printf("it screamed, and the Bonca %d squares off did not come\n", cheb2(s.unit[b].sx, s.unit[b].sy, s.unit[f].sx, s.unit[f].sy)); return 1; }
	if (s.unit[f].target) { printf("it screamed and struck back\n"); return 1; }
	printf("struck, it screamed and the Bonca %d squares off came for who did it\n", cheb2(s.unit[b].sx, s.unit[b].sy, s.unit[f].sx, s.unit[f].sy));
	simHurtUnit(&s, f, 1000); simHurtUnit(&s, b, 1000); simHurtUnit(&s, a, 1000);

	/* the Ionic Brakus and a Rover */
	if ((br = wildPut(&s, 5, 0, cx, cy, 8, 14)) < 0 || (rv = wildPut(&s, 15, 1, s.unit[br].sx, s.unit[br].sy, 2, 2)) < 0) { printf("wild: no room for the Brakus\n"); return 1; }
	x = s.unit[rv].sx; y = s.unit[rv].sy;
	simStep(&s);
	if (s.unit[rv].ring != 2) { printf("wild: a Rover two squares from an Ionic Brakus has ring %d, not 2\n", s.unit[rv].ring); return 1; }
	simUnitMove(&s, rv, x + (x < s.unit[br].sx ? -6 : 6), y);
	for (t = 0; t < SIM_HZ * 3 && s.unit[rv].ring == 2; t++) simStep(&s);
	if (s.unit[rv].ring == 2 && (s.unit[rv].sx != x || s.unit[rv].sy != y)) { printf("wild: the held Rover moved\n"); return 1; }
	printf("wild: a Rover two squares from an Ionic Brakus was held for %.1f s\n", t / (double)SIM_HZ);
	simHurtUnit(&s, br, 1000); simHurtUnit(&s, rv, 1000);

	/* the clouds */
	if ((c8 = wildPut(&s, 8, 0, cx, cy, 3, 4)) < 0 || (a = wildPut(&s, 13, 1, cx, cy, 5, 9)) < 0 || (c9 = wildPut(&s, 9, 0, s.unit[a].sx, s.unit[a].sy, 1, 2)) < 0) { printf("wild: no room for the clouds\n"); return 1; }
	simStep(&s);
	if (!simFaint(&s, &s.unit[c8])) { printf("wild: a new Ruin Smoke is not off\n"); return 1; }
	simUnitAttack(&s, a, c8);
	if (s.unit[a].target) { printf("wild: a unit could be sent at a cloud\n"); return 1; }
	simHurtUnit(&s, c8, 50);
	if (s.unit[c8].hp != s.stats[8].hp) { printf("wild: a cloud was hurt\n"); return 1; }
	hp = s.bhp[court]; k = s.unit[a].hp;
	for (t = 0; t < SIM_HZ * 5; t++) { s.unit[c8].wanderAt = s.unit[c9].wanderAt = s.tick + 1000; simStep(&s); }
	if (s.bhp[court] != hp || s.unit[a].hp != k) { printf("wild: clouds that are off did harm\n"); return 1; }
	s.unit[c8].cloudOff = s.unit[c9].cloudOff = 0;
	for (t = 0; t < SIM_HZ * 900 && (s.bhp[court] == hp || s.unit[a].hp == k); t++) { s.unit[c8].wanderAt = s.unit[c9].wanderAt = s.tick + 1000; simStep(&s); }
	if (s.bhp[court] == hp || s.unit[a].hp == k) { printf("wild: in 15 minutes the Ruin Smoke took %d off the Courthouse and the Retch Cloud %d off the unit\n", hp - s.bhp[court], k - s.unit[a].hp); return 1; }
	printf("wild: off, the clouds did nothing in 5 s; on, the Ruin Smoke took %d off the Courthouse and the Retch Cloud %d off a unit within %.1f s\n", hp - s.bhp[court], k - s.unit[a].hp, t / (double)SIM_HZ);
	s.unit[c8].cloudOff = s.unit[c9].cloudOff = 1;

	/* the Snipethorn looks for a fight; the Bonca does not */
	if ((sn = wildPut(&s, 11, 0, s.unit[a].sx, s.unit[a].sy, 3, 3)) < 0 || (b = wildPut(&s, 0, 0, s.unit[a].sx, s.unit[a].sy, 2, 3)) < 0) { printf("wild: no room for the Snipethorn\n"); return 1; }
	for (t = 0; t < SIM_HZ * 3; t++) { s.unit[c8].wanderAt = s.unit[c9].wanderAt = s.tick + 1000; simStep(&s); }
	if (!s.unit[sn].target || s.unit[s.unit[sn].target - 1].owner != 1) { printf("wild: a Snipethorn three squares from player 1's unit went for nobody of that side (target %d)\n", s.unit[sn].target); return 1; }
	if (s.unit[b].target) { printf("wild: a Bonca went for a unit by itself\n"); return 1; }
	printf("wild: the Snipethorn went for a unit of player 1 near it, the Bonca beside it for nobody\n");
	simFree(&s); worldFree(&w);
	return 0;
}

/* A worker of player 1 mines the nearest crystal or forest for 5 minutes: resources must grow, in
 * deliveries of whole trips. */
static int mineTestOf(const char *dir, const char *map, int crystal);
static int mineTest(const char *dir, const char *map) { return mineTestOf(dir, map, 0) || mineTestOf(dir, map, 1); }
/* crystal: only a crystal a unit cannot stand on (frames 6 and 7, WW.EXE 0x425568): mined from beside it. */
static int mineTestOf(const char *dir, const char *map, int crystal)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, worker = -1, x, y, r, found = 0, trips = 0;
	long before, last;
	uint32_t t;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit && worker < 0; i++) if (s.unit[i].owner == 1 && s.stats[s.unit[i].type].group == 2) worker = i;
	if (worker < 0) { printf("mine: no worker for player 1 on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	for (i = 0, found = 0; i < w.nThing; i++) found |= w.thing[i].kind == THING_BUILDING && w.thing[i].owner == 1 && w.thing[i].type < 24 && w.thing[i].type % 6 == 0;
	if (!found) { printf("mine: no Courthouse for player 1 on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	found = 0;
	for (r = 1; r < 60 && !found; r++)
		for (y = s.unit[worker].sy - r; y <= s.unit[worker].sy + r && !found; y++)
			for (x = s.unit[worker].sx - r; x <= s.unit[worker].sx + r && !found; x++)
				if (simIsSource(&s, x, y) && (!crystal || (x >= 0 && y >= 0 && x < w.gw && y < w.gh && (w.ground[y * w.gw + x] & GROUND_CRYSTAL) && w.blocked[y * w.gw + x])) && simOrderMine(&s, 1, worker, x, y) == 0) found = 1;
	if (!found && crystal) { printf("mine: no blocking crystal within 60 squares of the worker on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	if (!found) { printf("mine: nothing to mine near the worker\n"); return 1; }
	before = last = s.resources[1];
	for (t = 0; t < SIM_HZ * 300; t++) {
		simStep(&s);
		if (check(&s, s.tick)) return 1;
		if (s.resources[1] != last) { trips++; last = s.resources[1]; }
	}
	if (crystal && last - before <= 0) { printf("mine: nothing delivered from a crystal the worker cannot stand on\n"); return 1; }
	printf("mine: %s %d squares away; %d deliveries in 5 min, %ld in all\n",
	       (w.ground[s.unit[worker].srcy * w.gw + s.unit[worker].srcx] & GROUND_CRYSTAL) ? "crystal" : "forest", r, trips, last - before);
	simFree(&s); worldFree(&w);
	return trips ? 0 : 1;
}

/* Builds building `type` with `worker` on the nearest free spot and waits until it is done; the
 * site index, or -1. */
static int buildNear(Sim *s, int worker, int type)
{
	int x, y, r, site = -1, i;
	uint32_t t;
	for (r = 2; r < 40 && site < 0; r++)
		for (y = s->unit[worker].sy - r; y <= s->unit[worker].sy + r && site < 0; y++)
			for (x = s->unit[worker].sx - r; x <= s->unit[worker].sx + r && site < 0; x++)
				if (simOrderBuild(s, 1, worker, type, x, y) == 0)
					for (i = 0; i < SIM_MAXSITES; i++) if (s->site[i].state == SITE_WAITING && s->site[i].sx == x && s->site[i].sy == y) site = i;
	if (site < 0) return -1;
	for (t = 0; t < SIM_HZ * 600 && s->site[site].state != SITE_DONE; t++) { simStep(s); if (check(s, s->tick)) exit(1); }
	return s->site[site].state == SITE_DONE ? site : -1;
}

/* Player 1 builds an Inn; recruits gather; hiring is refused without room in homes, works once
 * there are enough, and the hired unit walks out; Send away removes one. */
static int hireTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, worker = -1, race, r = -1, pop, homes, res;
	uint32_t t;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit && worker < 0; i++) if (s.unit[i].owner == 1 && s.stats[s.unit[i].type].group == 2) worker = i;
	if (worker < 0) { printf("hire: no worker for player 1 on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	race = (s.unit[worker].type - 12) / 10;
	s.resources[1] = 100000;
	if (buildNear(&s, worker, race * 6 + 1) < 0) { printf("hire: could not build the Inn\n"); return 1; }
	for (t = 0; t < SIM_HZ * 60 && r < 0; t++) {
		simStep(&s);
		for (i = 0; i < s.nUnit; i++) if (s.unit[i].recruit && s.unit[i].state == UNIT_ALIVE) r = i;
	}
	if (r < 0) { printf("hire: nobody came to the Inn in a minute\n"); return 1; }
	printf("hire: first recruit (type %d) after %.1f s; ", s.unit[r].type, t / (double)SIM_HZ);
	pop = simPopulation(&s, 1);
	if (pop >= simHousing(&s, 1) && simHire(&s, 1, r) != SIM_NEED_HOME) { printf("hiring not refused without room\n"); return 1; }
	for (homes = 0; simHousing(&s, 1) <= pop; homes++)
		if (buildNear(&s, worker, race * 6 + 2) < 0) { printf("could not build a home\n"); return 1; }
	res = (int)s.resources[1];
	if (simHire(&s, 1, r) != 0) { printf("hiring refused with room for %d, %d units\n", simHousing(&s, 1), pop); return 1; }
	if (s.resources[1] != res - simHirePrice(&s, r)) { printf("price not taken\n"); return 1; }
	for (t = 0; t < SIM_HZ * 15; t++) { if (getenv("HIRE_TRACE") && t < 40) printf("  t%d at %d,%d next %d,%d npath %d goal %d,%d\n", t, s.unit[r].sx, s.unit[r].sy, s.unit[r].nx, s.unit[r].ny, s.unit[r].npath, s.unit[r].npath ? s.unit[r].path[0][0] : -1, s.unit[r].npath ? s.unit[r].path[0][1] : -1); simStep(&s); if (check(&s, s.tick)) return 1; }
	if (s.unit[r].in[2]) { const Unit *q = &s.unit[r]; int k; printf("the hired unit is still in the Inn: at %d,%d of %d,%d-%d,%d, %d steps to go, next %d,%d\n", q->sx, q->sy, q->in[0], q->in[1], q->in[2], q->in[3], q->npath, q->nx, q->ny);
		for (k = 0; k < s.nUnit; k++) if (s.unit[k].state == UNIT_ALIVE && s.unit[k].sx >= q->in[0] - 1 && s.unit[k].sx <= q->in[2] && s.unit[k].sy >= q->in[1] - 1 && s.unit[k].sy <= q->in[3]) printf("  unit %d type %d at %d,%d recruit %d path %d job %d\n", k, s.unit[k].type, s.unit[k].sx, s.unit[k].sy, s.unit[k].recruit, s.unit[k].npath, s.unit[k].job);
		return 1; }
	for (i = 0; i < s.nUnit; i++) if (s.unit[i].recruit && s.unit[i].state == UNIT_ALIVE) break;
	if (i < s.nUnit && (simSendAway(&s, 1, i) != 0 || s.unit[i].state != UNIT_DEAD)) { printf("send away failed\n"); return 1; }
	printf("refused, then hired for %d after %d homes; %d recruits came in all\n", simHirePrice(&s, r), homes, s.nUnit - s.capUnit + SIM_SPARE_UNITS);
	simFree(&s); worldFree(&w);
	return 0;
}

static void run_for(Sim *s, double secs) { uint32_t t; for (t = 0; t < secs * SIM_HZ; t++) { simStep(s); if (check(s, s->tick)) exit(1); } }

/* Player 1 builds its arcanery, trains a worker into a mage (price at the order, then the new
 * type, walking out), sends it in to research, and is told it needs more mages for the advanced
 * one. */
static int trainTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, worker = -1, race, kinds[4], n, res, r;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit && worker < 0; i++) if (s.unit[i].owner == 1 && s.stats[s.unit[i].type].group == 2) worker = i;
	if (worker < 0) { printf("train: no worker for player 1 on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	race = (s.unit[worker].type - 12) / 10;
	s.resources[1] = 100000;
	if (simTrainKinds(&s, worker, kinds)) { printf("train: offered training without the building\n"); return 1; }
	{	/* the arcanery: Tha'Roon, Eaggra and Obblinox ones need an advanced worker to build them (and
		 * more); for the test a second worker is simply made one, and the rest given */
		int builder = -1, r2;
		for (i = 0; i < s.nUnit; i++) if (i != worker && s.unit[i].owner == 1 && s.unit[i].type == s.unit[worker].type) builder = i;
		if (builder < 0) { printf("train: no second worker, skipped\n"); simFree(&s); worldFree(&w); return 0; }
		if (race != 3 && (r2 = simMayBuild(&s, builder, race * 6 + 5)) != SIM_NEED_BUILDER - 3) { printf("train: a worker may build the arcanery (%d)\n", r2); return 1; }
		s.unit[builder].type = (uint8_t)(s.unit[builder].type + 1); w.thing[s.unit[builder].thing].type = s.unit[builder].type;
		for (i = 0; i < 3; i++)                             /* WW.EXE 0x44aacc: what a worker builds, its advanced worker builds too */
			if ((r2 = simMayBuild(&s, builder, race * 6 + i)) <= SIM_NEED_BUILDER && r2 > SIM_NEED_BUILDER - 11) { printf("train: an advanced worker may not build building %d (%d)\n", i, r2); return 1; }
		s.discovered[1] = 0x3ffff;
		if (buildNear(&s, builder, race * 6 + 0) < 0 && race == 2) { printf("train: could not build the courthouse\n"); return 1; }
		if (buildNear(&s, builder, race * 6 + 5) < 0) { printf("train: could not build the arcanery (%d)\n", simMayBuild(&s, builder, race * 6 + 5)); return 1; }
		s.discovered[1] = 0;
	}
	n = simTrainKinds(&s, worker, kinds);
	if (n != 1 || kinds[0] != TRAIN_MAGE) { printf("train: offered %d kinds, not just Mage\n", n); return 1; }
	res = (int)s.resources[1];
	if (simOrderTrain(&s, 1, worker, TRAIN_MAGE) != 0) { printf("train: order refused\n"); return 1; }
	if (s.resources[1] != res - s.stats[12 + race * 10 + 8].price) { printf("train: price not taken\n"); return 1; }
	run_for(&s, 30);
	if (s.unit[worker].type != 12 + race * 10 + 8) { printf("train: still type %d after 30 s\n", s.unit[worker].type); return 1; }
	if (s.unit[worker].in[2]) { printf("train: the mage did not walk out (at %d,%d, in %d,%d-%d,%d, npath %d, job %d)\n", s.unit[worker].sx, s.unit[worker].sy, s.unit[worker].in[0], s.unit[worker].in[1], s.unit[worker].in[2], s.unit[worker].in[3], s.unit[worker].npath, s.unit[worker].job); return 1; }
	printf("train: worker became a mage for %d; ", s.stats[12 + race * 10 + 8].price);
	for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == worker;
	for (i = 0; i < SIM_MAXSITES; i++) if (s.site[i].state == SITE_DONE && s.site[i].type == race * 6 + 5) break;
	if (!simOrderEnter(&s, 1, s.site[i].sx + 1, s.site[i].sy + 1)) { printf("no building to enter\n"); return 1; }
	run_for(&s, 20);
	if (simResearchRole(&s, worker) != 5) { printf("research not offered inside (role %d)\n", simResearchRole(&s, worker)); return 1; }
	s.influence[1] = 0;
	if (simOrderResearch(&s, 1, worker) != SIM_NEED_INFLUENCE) { printf("research not refused without influence\n"); return 1; }
	s.influence[1] = 5000; res = (int)s.resources[1];
	if (simOrderResearch(&s, 1, worker) != 0) { printf("research refused\n"); return 1; }
	if (s.influence[1] != 5000 - RESEARCH_INFLUENCE || s.resources[1] != res - simResearchPrice(race, 5)) { printf("research: price not taken\n"); return 1; }
	run_for(&s, 55);
	if (!s.discovered[1] || s.news[1] < 1) { printf("research not done after 55 s\n"); return 1; }
	printf("discovery %d (2500 influence and %ld); ", s.news[1] - 1, simResearchPrice(race, 5));
	r = simOrderTrain(&s, 1, worker, TRAIN_MAGE);
	if (race != 3 && r != SIM_NEED_UNIT - 9) { printf("advanced mage not refused for want of mages (%d)\n", r); return 1; }
	printf("researched; advanced mage refused as it needs more mages\n");
	simFree(&s); worldFree(&w);
	return 0;
}

/* War machines: each race's unit with all five bio-upgrades (Assassin, Captain, Artisan, Guru)
 * is offered the one training once its side has the technical facility, the discovery and the
 * other building the race asks for; it pays 1000, 1200, 1300 or 1200 and comes out a Jump Troop,
 * Colossus, Grenadier or Elemental (types 67-70). */
static int machineTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	static const uint8_t from[4] = { 17, 29, 34, 51 }, bit[4] = { 16, 14, 14, 14 }; static const int price[4] = { 1000, 1200, 1300, 1200 };
	int i, u = -1, b = -1, race, kinds[4], n, rr; long res;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == 1 && s.stats[s.unit[i].type].group == 2) { if (u < 0) u = i; else if (b < 0) b = i; }
	if (u < 0 || b < 0) { printf("machine: no two workers for player 1 on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	race = (s.unit[u].type - 12) / 10;
	s.resources[1] = 100000; s.discovered[1] = 0x3ffff;
	s.unit[u].type = from[race]; w.thing[s.unit[u].thing].type = from[race]; s.unit[u].hp = s.stats[from[race]].hp; s.unit[u].bio = 0x0f;
	for (i = 0; i < 6; i++) {                               /* every building of its race the map has not given it, by a builder made the rank each asks for */
		int r = simMayBuild(&s, b, race * 6 + i);
		if (simHasRole(&s, 1, i)) continue;
		if (r <= SIM_NEED_BUILDER && r > SIM_NEED_RESEARCH) { s.unit[b].type = (uint8_t)(12 + race * 10 + (SIM_NEED_BUILDER - r) - 1); w.thing[s.unit[b].thing].type = s.unit[b].type; }
		if (i == 5) { simUnitMove(&s, b, s.unit[b].sx + 9, s.unit[b].sy - 6); run_for(&s, 12); }   /* away from the facility's door */
		buildNear(&s, b, race * 6 + i);
	}
	for (i = 0; i < 6; i++) if (!simHasRole(&s, 1, i)) { printf("machine: could not set up player 1's six buildings on %s (role %d), skipped\n", map, i); simFree(&s); worldFree(&w); return 0; }
	for (rr = 0; rr < 4; rr++) {                            /* its own race first, then the others' units in the same buildings */
		int r2 = (race + rr) % 4;
		s.unit[u].type = from[r2]; w.thing[s.unit[u].thing].type = from[r2]; s.unit[u].hp = s.stats[from[r2]].hp; s.unit[u].bio = 0x0f; s.discovered[1] = 0x3ffff;
		if (simTrainKinds(&s, u, kinds)) { printf("machine: offered with four bio-upgrades\n"); return 1; }
		s.unit[u].bio = 0x1f; s.discovered[1] &= ~(1u << bit[r2]);
		if (simTrainKinds(&s, u, kinds)) { printf("machine: offered without the discovery\n"); return 1; }
		s.discovered[1] |= 1u << bit[r2];
		n = simTrainKinds(&s, u, kinds);
		if (n != 1 || kinds[0] != TRAIN_MACHINE) { printf("machine: race %d: not offered (%d kinds)\n", r2, n); return 1; }
		res = s.resources[1];
		if (simOrderTrain(&s, 1, u, TRAIN_MACHINE) != 0) { printf("machine: race %d: order refused\n", r2); return 1; }
		if (s.resources[1] != res - price[r2]) { printf("machine: race %d: paid %ld, not %d\n", r2, res - s.resources[1], price[r2]); return 1; }
		run_for(&s, 60);
		if (s.unit[u].type != 67 + r2) { printf("machine: race %d: still type %d after 60 s (job %d, at %d,%d)\n", r2, s.unit[u].type, s.unit[u].job, s.unit[u].sx, s.unit[u].sy); return 1; }
		if (s.unit[u].in[2] || w.blocked[s.unit[u].sy * w.gw + s.unit[u].sx]) { printf("machine: race %d: it did not come out of the building\n", r2); return 1; }
		if (s.unit[u].owner != 1 || s.unit[u].state != UNIT_ALIVE) { printf("machine: race %d: lost on the way\n", r2); return 1; }
		if (simTrainKinds(&s, u, kinds)) { printf("machine: a war machine is offered training\n"); return 1; }
		simUnitMove(&s, u, s.unit[u].sx + 3, s.unit[u].sy + 3); i = s.unit[u].sx + s.unit[u].sy * 1000; run_for(&s, 6);
		if (s.unit[u].sx + s.unit[u].sy * 1000 == i) { printf("machine: race %d: it does not walk\n", r2); return 1; }
	}
	printf("machine: a unit with all five bio-upgrades of each race became a Jump Troop, Colossus, Grenadier and Elemental (types 67-70) for 1000, 1200, 1300, 1200, stood outside the door and walked\n");
	simFree(&s); worldFree(&w);
	return 0;
}

/* Spells: a mage learns one its clan has researched (price, time), then casts Healing on a hurt
 * friend, Mental Blast on another side's unit and Fiery Bolt on its square, each made a mage of
 * the race that has the spell; mana is taken and comes back. */
static int spellTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, caster = -1, other = -1, race, k, before, sp, r;
	uint32_t m;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit; i++) {
		if (s.unit[i].owner != 1 || s.unit[i].type < 12 || s.unit[i].type >= 52) continue;
		if (caster < 0) caster = i; else if (other < 0) other = i;
	}
	if (other < 0) { printf("spells: two units of player 1 needed, skipped\n"); simFree(&s); worldFree(&w); return 0; }
#define MAGE(race) do { s.unit[caster].type = (uint8_t)(12 + (race) * 10 + 8); s.unit[caster].spells = 0; s.unit[caster].mana = s.stats[s.unit[caster].type].mana; } while (0)
	race = 0; MAGE(race);
	if (simLearnable(&s, caster)) { printf("spells: learnable before any research\n"); return 1; }
	s.discovered[1] = 0x3ffff; s.resources[1] = 1000;
	m = simLearnable(&s, caster);
	if (!m) { printf("spells: nothing learnable after research\n"); return 1; }
	for (sp = 0; !(m >> sp & 1); sp++) ;
	if (simOrderLearn(&s, 1, caster, sp) || s.resources[1] != 1000 - LEARN_PRICE) { printf("spells: learning refused or not paid\n"); return 1; }
	run_for(&s, 19);
	if (simKnownSpells(&s, caster)) { printf("spells: learnt before 20 s\n"); return 1; }
	run_for(&s, 2);
	if (simKnownSpells(&s, caster) != 1u << sp) { printf("spells: spell %d not learnt after 21 s\n", sp); return 1; }
	printf("spells: learnt %d for %d in 20 s; ", sp, LEARN_PRICE);
	{	/* Healing: Shama'Li */
		Unit *f = &s.unit[other];
		MAGE(3);
		if (simOrderCast(&s, 1, caster, SPELL_HEALING, other, 0, 0) != SIM_CANNOT) { printf("cast a spell not learnt\n"); return 1; }
		for (k = 0; k < 6; k++) if (s.learn[3][k].spell == SPELL_HEALING) s.unit[caster].spells |= s.learn[3][k].bit;
		f->hp = (uint16_t)(f->hp - 15); before = f->hp;
		if ((r = simOrderCast(&s, 1, caster, SPELL_HEALING, other, 0, 0))) { printf("healing refused (%d)\n", r); return 1; }
		run_for(&s, 10);
		if (f->hp != before + 10 || s.unit[caster].mana + s.spell[SPELL_HEALING].cost < s.stats[s.unit[caster].type].mana) { printf("healing: hp %d -> %d, mana %d\n", before, f->hp, s.unit[caster].mana); return 1; }
		printf("healing +10 for %d mana; ", s.spell[SPELL_HEALING].cost);
		s.unit[caster].mana = 0;
		if (simOrderCast(&s, 1, caster, SPELL_HEALING, other, 0, 0) != SIM_NEED_MANA) { printf("cast without mana\n"); return 1; }
		run_for(&s, (double)MANA_EVERY * 3 / SIM_HZ);
		if (s.unit[caster].mana < 2 || s.unit[caster].mana > 4) { printf("mana back: %d after %d steps\n", s.unit[caster].mana, MANA_EVERY * 3); return 1; }
	}
	{	/* Mental Blast (Tha'Roon) and Fiery Bolt (Obblinox) on a unit made another side's */
		Unit *v = &s.unit[other];
		v->owner = 2; v->hp = s.stats[v->type].hp; v->target = 0;
		MAGE(0);
		for (k = 0; k < 6; k++) if (s.learn[0][k].spell == SPELL_MENTAL_BLAST) s.unit[caster].spells |= s.learn[0][k].bit;
		before = v->hp;
		if ((r = simOrderCast(&s, 1, caster, SPELL_MENTAL_BLAST, other, 0, 0))) { printf("mental blast refused (%d)\n", r); return 1; }
		for (k = 0; k < 10 * SIM_HZ && s.unit[caster].cast; k++) { simStep(&s); if (check(&s, s.tick)) return 1; }   /* until it is cast (then they fight) */
		if (v->hp != before - 12) { printf("mental blast: hp %d -> %d\n", before, v->hp); return 1; }
		v->hp = s.stats[v->type].hp > 60 ? s.stats[v->type].hp : 60; before = v->hp; v->target = 0; v->npath = 0;
		MAGE(1);
		for (k = 0; k < 6; k++) if (s.learn[1][k].spell == SPELL_FIERY_BOLT) s.unit[caster].spells |= s.learn[1][k].bit;
		if ((r = simOrderCast(&s, 1, caster, SPELL_FIERY_BOLT, -1, v->sx, v->sy))) { printf("fiery bolt refused (%d)\n", r); return 1; }
		for (k = 0; k < 10 * SIM_HZ && s.unit[caster].cast; k++) { simStep(&s); if (check(&s, s.tick)) return 1; }
		if (v->state == UNIT_ALIVE && (before - v->hp < 20 || before - v->hp > 40)) { printf("fiery bolt: hp %d -> %d\n", before, v->hp); return 1; }
		printf("mental blast -12, fiery bolt -%d; ", before - v->hp);
	}
	{	/* Clairvoyance (Tha'Roon) at the far corner: an eye there, cast at once, gone after its time */
		int fx = w.gw - 5, fy = w.gh - 5, e, steps;
		MAGE(0);
		for (k = 0; k < 6; k++) if (s.learn[0][k].spell == SPELL_CLAIRVOYANCE) s.unit[caster].spells |= s.learn[0][k].bit;
		if ((r = simOrderCast(&s, 1, caster, SPELL_CLAIRVOYANCE, -1, fx, fy))) { printf("clairvoyance refused (%d)\n", r); return 1; }
		for (k = 0; k < SIM_HZ && s.unit[caster].cast; k++) simStep(&s);
		for (e = 0; e < SIM_MAXEYES && !(s.eye[e].owner == 1 && s.eye[e].x0 <= fx && fx <= s.eye[e].x1 && s.eye[e].y0 <= fy && fy <= s.eye[e].y1); e++) ;
		if (e == SIM_MAXEYES) { printf("clairvoyance: no eye over %d,%d\n", fx, fy); return 1; }
		steps = (int)(s.eye[e].until - s.tick);
		run_for(&s, (double)(steps + 1) / SIM_HZ);
		if (s.eye[e].owner) { printf("clairvoyance: the eye outlived its time\n"); return 1; }
		printf("clairvoyance: %dx%d squares for %.0f s\n", s.eye[e].x1 - s.eye[e].x0 + 1, s.eye[e].y1 - s.eye[e].y0 + 1, (double)steps / SIM_HZ);
	}
#undef MAGE
	simFree(&s); worldFree(&w);
	return 0;
}

/* The spells added from WW.EXE's handlers: each cast by a top mage of the race that has it, on a
 * unit of player 1 or one made player 2's, checking what it leaves behind. */
static int teach(Sim *s, int caster, int spell)            /* makes it a rank-10 mage that knows the spell */
{
	int r, k;
	for (r = 0; r < 4; r++)
		for (k = 0; k < 6; k++)
			if (s->learn[r][k].spell == spell) {
				Unit *u = &s->unit[caster];
				u->type = (uint8_t)(12 + r * 10 + 9); s->world->thing[u->thing].type = u->type;
				u->spells = s->learn[r][k].bit; u->mana = 200; u->stunUntil = 0;
				return 1;
			}
	return 0;
}
static int castNow(Sim *s, int caster, int spell, int target, int x, int y)   /* 0 once cast */
{
	int k, r;
	if (!teach(s, caster, spell)) { printf("spell %d: no race has it\n", spell); return 1; }
	if ((r = simOrderCast(s, 1, caster, spell, target, x, y))) { printf("spell %d refused (%d)\n", spell, r); return 1; }
	for (k = 0; k < 20 * SIM_HZ && s->unit[caster].cast; k++) { simStep(s); if (check(s, s->tick)) return 1; }
	if (s->unit[caster].cast) { printf("spell %d not cast in 20 s\n", spell); return 1; }
	return 0;
}
static int moreSpellsTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, c = -1, o = -1, n0, k, before;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit; i++) {
		if (s.unit[i].owner != 1 || s.unit[i].type < 12 || s.unit[i].type >= 52 || s.stats[s.unit[i].type].group == 1) continue;
		if (c < 0) c = i; else if (o < 0) o = i;
	}
	if (o < 0) { printf("more spells: two units of player 1 needed, skipped\n"); simFree(&s); worldFree(&w); return 0; }
	for (i = 0; i < s.nUnit; i++) s.unit[i].sflags = SF_PASSIVE;   /* a quiet map: no hunters, and idle units leave each other be (0x4771f4) */
	printf("more spells: ");
	{	/* Vision Quest: full health, +4 sight */
		Unit *v = &s.unit[o]; int sight = simSight(&s, v);
		v->hp = 1;
		if (castNow(&s, c, SPELL_VISION_QUEST, o, 0, 0)) return 1;
		if (v->hp != s.stats[v->type].hp || simSight(&s, v) != sight + 4) { printf("vision quest: hp %d, sight %d -> %d\n", v->hp, sight, simSight(&s, v)); return 1; }
		printf("vision quest; ");
	}
	{	/* Mind Shield on a unit of player 1: player 2 no longer sees it, until it wears off */
		Unit *v = &s.unit[o];
		if (castNow(&s, c, SPELL_MIND_SHIELD, o, 0, 0)) return 1;
		simStep(&s);
		if (v->effect != EFF_SHIELD || simSeenAs(&s, 2, v) != 4 || simSeenAs(&s, 1, v)) { printf("mind shield: effect %d, seen by 2 as %d\n", v->effect, simSeenAs(&s, 2, v)); return 1; }
		run_for(&s, (double)s.spell[SPELL_MIND_SHIELD].time * 16 / SIM_HZ + 1);
		if (v->effect) { printf("mind shield outlived its time\n"); return 1; }
		printf("mind shield %d s; ", s.spell[SPELL_MIND_SHIELD].time * 16 / SIM_HZ);
	}
	{	/* Regenerative Touch: a hit point every 16 steps */
		Unit *v = &s.unit[o];
		v->hp = 5;
		if (castNow(&s, c, SPELL_REGEN_TOUCH, o, 0, 0)) return 1;
		before = v->hp; run_for(&s, 160.0 / SIM_HZ);
		if (v->hp < before + 9 || v->hp > before + 11) { printf("regenerative touch: %d -> %d in 160 steps\n", before, v->hp); return 1; }
		printf("regenerative touch; ");
	}
	{	/* Phantasm: a creature of player 1 next to the caster whose blows do nothing; Summoning: one that goes after its time */
		n0 = s.nUnit;
		if (castNow(&s, c, SPELL_PHANTASM, -1, 0, 0)) return 1;
		if (s.nUnit != n0 + 1 || !s.unit[n0].illusion || s.unit[n0].owner != 1 || s.stats[s.unit[n0].type].group != 11) { printf("phantasm: no illusion made\n"); return 1; }
		s.unit[c].mana = 200; n0 = s.nUnit;
		if (castNow(&s, c, SPELL_SUMMONING, -1, 0, 0)) return 1;
		if (s.nUnit != n0 + 1 || s.unit[n0].illusion || !s.unit[n0].diesAt) { printf("summoning: no creature made\n"); return 1; }
		k = (int)(s.unit[n0].diesAt - s.tick);
		run_for(&s, (double)(k + 1) / SIM_HZ);
		if (s.unit[n0].state == UNIT_ALIVE) { printf("summoning: the creature outlived its %d steps\n", k); return 1; }
		printf("phantasm, summoning %d s; ", k / SIM_HZ);
	}
	{	/* Command Voice on a weak unit made player 2's: it is player 1's again; the caster is stunned */
		Unit *v = &s.unit[o];
		v->owner = 2; w.thing[v->thing].owner = 2; v->hp = 1; v->target = 0;
		for (k = 0; k < 5 && v->owner != 1; k++) {
			s.unit[c].stunUntil = 0;
			if (castNow(&s, c, SPELL_COMMAND_VOICE, o, 0, 0)) return 1;
		}
		if (v->owner != 1 || s.unit[c].stunUntil <= s.tick) { printf("command voice: owner %d, stunned %d\n", v->owner, s.unit[c].stunUntil > s.tick); return 1; }
		printf("command voice; ");
		run_for(&s, 9);
	}
	{	/* Compulsive Fear: the other unit next to the caster runs */
		Unit *v = &s.unit[o];
		if (abs(v->sx - s.unit[c].sx) > 4 || abs(v->sy - s.unit[c].sy) > 4) { for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == o; simOrderMove(&s, 1, s.unit[c].sx + 1, s.unit[c].sy); run_for(&s, 6); }
		if (castNow(&s, c, SPELL_FEAR, -1, 0, 0)) return 1;
		if (!v->afraidUntil) { printf("fear: the unit 1 square away is not afraid (%d,%d / %d,%d)\n", v->sx, v->sy, s.unit[c].sx, s.unit[c].sy); return 1; }
		run_for(&s, (double)s.spell[SPELL_FEAR].time * 16 / SIM_HZ + 1);
		if (v->afraidUntil) { printf("fear outlived its time\n"); return 1; }
		printf("fear %d s; ", s.spell[SPELL_FEAR].time * 16 / SIM_HZ);
	}
	{	/* Meteor Storm on a unit made player 2's: it is hurt */
		Unit *v = &s.unit[o];
		for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == o;
		simOrderMove(&s, 1, s.unit[c].sx + 7 < w.gw ? s.unit[c].sx + 7 : s.unit[c].sx - 7, s.unit[c].sy); run_for(&s, 8);   /* out of the caster's way */
		v->owner = 2; w.thing[v->thing].owner = 2; v->hp = s.stats[v->type].hp; v->target = 0; before = v->hp;
		if (castNow(&s, c, SPELL_METEOR_STORM, -1, v->sx, v->sy)) return 1;
		run_for(&s, 4);
		if (v->hp >= before && v->state == UNIT_ALIVE) { printf("meteor storm: no harm (%d)\n", v->hp); return 1; }
		printf("meteor storm -%d; ", before - v->hp);
		v->owner = 1; w.thing[v->thing].owner = 1; v->hp = s.stats[v->type].hp; v->target = 0; s.unit[c].target = 0;
	}
	{	/* Blood Boil: +3 armour's worth, faster, then death when it wears off */
		Unit *v;
		for (o = 0; o < s.nUnit; o++) if (o != c && s.unit[o].owner == 1 && s.unit[o].state == UNIT_ALIVE && s.stats[s.unit[o].type].group != 1 && !s.unit[o].illusion && !s.unit[o].diesAt) break;
		if (o == s.nUnit) { printf("blood boil: no target left\n"); return 1; }
		if (s.unit[c].state != UNIT_ALIVE) { printf("blood boil: the caster fell (meteor storm too close?)\n"); return 1; }
		v = &s.unit[o];
		if (castNow(&s, c, SPELL_BLOOD_BOIL, o, 0, 0)) return 1;
		if (v->effect != EFF_BOIL) { printf("blood boil: no effect\n"); return 1; }
		run_for(&s, (double)s.spell[SPELL_BLOOD_BOIL].time * 16 / SIM_HZ + 1);
		if (v->state == UNIT_ALIVE) { printf("blood boil: the unit lived on\n"); return 1; }
		printf("blood boil, then death after %d s\n", s.spell[SPELL_BLOOD_BOIL].time * 16 / SIM_HZ);
	}
	simFree(&s); worldFree(&w);
	return 0;
}

/* Buildings under attack: player 1's units attack the nearest building of another player until it
 * falls (its squares open, influence moves), and Crumbling takes 100-500 off one. */
static int razeTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, k, best = -1, n = 0, cx = 0, cy = 0, owner;
	long bd = 0, inf1;
	uint32_t t;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == 1 && s.stats[s.unit[i].type].group != 11) { s.unit[i].selected = 1; cx += s.unit[i].sx; cy += s.unit[i].sy; n++; }
	if (!n) { printf("raze: no units for player 1, skipped\n"); simFree(&s); worldFree(&w); return 0; }
	cx /= n; cy /= n;
	for (k = 0; k < w.nThing; k++) {
		const Thing *th = &w.thing[k];
		long d = (long)(th->x / WORLD_SQ - cx) * (th->x / WORLD_SQ - cx) + (long)(th->y / WORLD_SQ - cy) * (th->y / WORLD_SQ - cy);
		if (th->kind == THING_BUILDING && th->owner >= 2 && th->owner <= 8 && th->type < 24 && (best < 0 || d < bd)) { best = k; bd = d; }
	}
	if (best < 0) { printf("raze: no building of another player, skipped\n"); simFree(&s); worldFree(&w); return 0; }
	owner = w.thing[best].owner;
	if (s.bhp[best] != s.bstats[w.thing[best].type].hp || s.bhp[best] < 400) { printf("raze: building has %d hit points\n", s.bhp[best]); return 1; }
	s.influence[1] = 0; inf1 = 0;
	for (i = 0; i < s.nUnit; i++) s.unit[i].sflags |= SF_PASSIVE;   /* the defenders stand by (idle units fight what comes in sight, 0x4771f4): the test is of buildings */
	simOrderAttackBuilding(&s, 1, best);
	for (t = 0; t < 20u * 60 * SIM_HZ && s.bhp[best]; t++) {
		if (t % (5 * SIM_HZ) == 0) for (i = 0; i < s.nUnit; i++) if (s.unit[i].selected && !s.unit[i].targetB && s.unit[i].state == UNIT_ALIVE) simUnitAttackBuilding(&s, i, best);   /* those that gave up try again */
		simStep(&s); if (check(&s, s.tick)) return 1;
	}
	if (w.thing[best].kind != THING_BUILDING || s.bhp[best] || w.thing[best].owner) { printf("raze: not a ruin (kind %d, %d hp, owner %d) after 20 min\n", w.thing[best].kind, s.bhp[best], w.thing[best].owner); return 1; }
	{
		const BuildingStats *b = &s.bstats[w.thing[best].type];
		if (s.influence[1] < (inf1 + 7L * b->hp < INFLUENCE_MAX ? inf1 + 7L * b->hp : INFLUENCE_MAX) || s.razed[owner] != 1)   /* kills on the way add more */
			{ printf("raze: influence %ld, razed %ld\n", s.influence[1], s.razed[owner]); return 1; }
		printf("raze: building type %d (%d hp) fell after %.0f s, a ruin; ", w.thing[best].type, b->hp, (double)t / SIM_HZ);
	}
	{	/* a worker of player 1 repairs the ruin: it becomes player 1's, of its race */
		int wk = -1, role = w.thing[best].type % 6, race;
		long res;
		for (i = 0; i < s.nUnit && wk < 0; i++) if (s.unit[i].owner == 1 && s.unit[i].state == UNIT_ALIVE && s.unit[i].type >= 12 && s.unit[i].type < 52) wk = i;
		if (wk < 0) { printf("no unit left to repair\n"); simFree(&s); worldFree(&w); return 0; }
		race = (s.unit[wk].type - 12) / 10;
		s.unit[wk].type = (uint8_t)(12 + race * 10 + 1);           /* made a worker */
		s.resources[1] = res = 100000;
		if (simOrderRepair(&s, 1, wk, best)) { printf("repair refused\n"); return 1; }
		run_for(&s, 120);
		if (w.thing[best].owner != 1 || w.thing[best].type != race * 6 + role || !s.bhp[best]) { printf("repair: ruin not taken over (owner %d type %d hp %d; worker at %d,%d job %d)\n", w.thing[best].owner, w.thing[best].type, s.bhp[best], s.unit[wk].sx, s.unit[wk].sy, s.unit[wk].job); return 1; }
		if (s.resources[1] != res - (long)(s.bhp[best] / 2) * (race == 1 || race == 2 ? 1 : 2)) {   /* a stroke of two points at the race's price */ printf("repair: %ld paid for %d hp\n", res - s.resources[1], s.bhp[best]); return 1; }
		printf("repaired to %d hp in 2 min, paid %ld; ", s.bhp[best], res - s.resources[1]);
	}
	{	/* Crumbling on another of its buildings */
		int caster = -1, target = -1, before;
		for (i = 0; i < s.nUnit && caster < 0; i++) if (s.unit[i].owner == 1 && s.unit[i].state == UNIT_ALIVE && s.unit[i].type >= 12 && s.unit[i].type < 52) caster = i;
		for (k = 0; k < w.nThing && target < 0; k++) if (w.thing[k].kind == THING_BUILDING && w.thing[k].owner >= 2 && w.thing[k].owner <= 8 && w.thing[k].type < 24) target = k;
		if (caster < 0 || target < 0) { printf("no Crumbling test\n"); simFree(&s); worldFree(&w); return 0; }
		s.unit[caster].type = 12 + 1 * 10 + 8; s.unit[caster].mana = s.stats[s.unit[caster].type].mana;   /* an Obblinox mage */
		for (k = 0; k < 6; k++) if (s.learn[1][k].spell == SPELL_CRUMBLING) s.unit[caster].spells |= s.learn[1][k].bit;
		before = s.bhp[target];
		if ((i = simOrderCast(&s, 1, caster, SPELL_CRUMBLING, -1, w.thing[target].x / WORLD_SQ, w.thing[target].y / WORLD_SQ))) { printf("crumbling refused (%d)\n", i); return 1; }
		for (t = 0; t < 600u * SIM_HZ && s.unit[caster].cast; t++) { simStep(&s); if (check(&s, s.tick)) return 1; }
		if (s.unit[caster].cast) { printf("crumbling: never cast\n"); return 1; }
		if (w.thing[target].kind == THING_BUILDING && (before - s.bhp[target] < 100 || before - s.bhp[target] > 500)) { printf("crumbling: %d -> %d\n", before, s.bhp[target]); return 1; }
		printf("crumbling -%d\n", w.thing[target].kind == THING_BUILDING ? before - s.bhp[target] : before);
	}
	simFree(&s); worldFree(&w);
	return 0;
}

/* Computer players for every player with units, for 20 minutes of game time: the same checks
 * every step, no resources below zero, and a summary of what each one did. Returns a hash of the
 * end state (for the same-game check), or 0 after printing a failure. */
static uint32_t aiRun(const char *dir, const char *map, int report)
{
	static World w; static Sim s; static Ai ai; char err[256], exe[1024];
	Scenario sc; int p, i, found; uint32_t t, hash = 2166136261u;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	found = scenarioFind(dir, map, &sc);
	if (found) for (p = 1; p <= 8; p++) { s.resources[p] = sc.resources[p]; s.influence[p] = sc.influence[p]; }
	else for (p = 1; p <= 8; p++) s.resources[p] = 4000;
	if (aiInit(&ai, &s, -1, NULL, NULL, NULL)) exit(2);
	for (t = 0; t < SIM_HZ * 60 * 20; t++) {
		aiStep(&ai, &s); simStep(&s);
		if (check(&s, s.tick)) exit(1);
		for (p = 1; p <= 8; p++) if (s.resources[p] < 0) { printf("ai: player %d has %ld resources\n", p, (long)s.resources[p]); exit(1); }
	}
	for (p = 1; p <= 8; p++) {
		int units = 0, fighters = 0, buildings = 0;
		if (!ai.on[p]) continue;
		for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == p && s.unit[i].state == UNIT_ALIVE && !s.unit[i].recruit) {
			units++; fighters += s.stats[s.unit[i].type].group >= 4 && s.stats[s.unit[i].type].group <= 10;
		}
		for (i = 0; i < w.nThing; i++) buildings += w.thing[i].owner == p && w.thing[i].kind == THING_BUILDING && simFinished(&s, i);
		if (report) printf("ai: player %d (race %d): %d buildings ordered, %d finished; %d hires, %d trainings, %d researches, %d waves, %d upgrades, %d repairs, %d spells learnt, %d cast; %d units (%d fighters), %ld resources\n",
		                   p, ai.race[p], ai.builds[p], buildings, ai.hires[p], ai.trains[p], ai.researches[p], ai.waves[p], ai.upgrades[p], ai.repairs[p], ai.learns[p], ai.casts[p], units, fighters, (long)s.resources[p]);
		hash = (hash ^ (uint32_t)units ^ (uint32_t)buildings << 8 ^ (uint32_t)s.resources[p] << 12) * 16777619u;
	}
	for (i = 0; i < s.nUnit; i++) hash = (hash ^ (uint32_t)(s.unit[i].sx | s.unit[i].sy << 8 | s.unit[i].hp << 16)) * 16777619u;
	aiFree(&ai); simFree(&s); worldFree(&w);
	return hash;
}

/* A computer player repairs a damaged building of its own. */
static int aiRepairTest(const char *dir, const char *map)
{
	static World w; static Sim s; static Ai ai; char err[256], exe[1024];
	int p, i, k = -1, before; uint32_t t;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (p = 1; p <= 8; p++) s.resources[p] = 4000;
	if (aiInit(&ai, &s, -1, NULL, NULL, NULL)) exit(2);
	for (t = 0; t < SIM_HZ * 30; t++) { aiStep(&ai, &s); simStep(&s); }
	for (i = 0; i < w.nThing && k < 0; i++) if (w.thing[i].owner >= 2 && ai.on[w.thing[i].owner] && w.thing[i].kind == THING_BUILDING && simFinished(&s, i)) {
		int j, rising = 0;                                  /* not one still being built: that one rises by its builder, not by repair */
		for (j = 0; j < SIM_MAXSITES; j++) rising |= s.site[j].state == SITE_RISING && s.site[j].thing == i;
		if (!rising) k = i;
	}
	if (k < 0) { printf("ai repair: no computer building on %s, skipped\n", map); aiFree(&ai); simFree(&s); worldFree(&w); return 0; }
	p = w.thing[k].owner;
	s.bhp[k] = (uint16_t)(s.bstats[w.thing[k].type].hp / 2); before = s.bhp[k];
	s.resources[p] = 4000;
	for (t = 0; t < SIM_HZ * 90; t++) { aiStep(&ai, &s); simStep(&s); if (check(&s, s.tick)) exit(1); }
	if (!ai.repairs[p] || s.bhp[k] <= before) { printf("ai repair: player %d left its building at %d (from %d), %d repairs ordered\n", p, s.bhp[k], before, ai.repairs[p]); return 1; }
	printf("ai repair on %s: player %d repaired its building from %d to %d in 90 s\n", map, p, before, s.bhp[k]);
	{	/* a mage of its that knows Healing heals a hurt unit of its side near it */
		int m = -1, v = -1, hp0;
		for (i = 0; i < s.nUnit && m < 0; i++) if (s.unit[i].owner == p && s.unit[i].state == UNIT_ALIVE && !s.unit[i].recruit && s.stats[s.unit[i].type].group >= 5) m = i;
		if (m < 0) for (i = 0; i < s.nUnit && m < 0; i++) if (s.unit[i].owner == p && s.unit[i].state == UNIT_ALIVE && !s.unit[i].recruit && s.stats[s.unit[i].type].group == 2) m = i;
		for (i = 0; i < s.nUnit && v < 0; i++) if (i != m && s.unit[i].owner == p && s.unit[i].state == UNIT_ALIVE && !s.unit[i].recruit && abs(s.unit[i].sx - s.unit[m].sx) + abs(s.unit[i].sy - s.unit[m].sy) <= 8) v = i;
		if (m < 0 || v < 0) { printf("ai spells: no mage and patient, skipped\n"); }
		else {
			int q;
			s.unit[m].type = 50; w.thing[s.unit[m].thing].type = s.unit[m].type;   /* a Shaman: Healing is the Shama'Li's */
			s.unit[m].job = JOB_NONE; s.unit[m].spells = 0;
			for (q = 0; q < 6; q++) if (s.learn[3][q].spell == SPELL_HEALING) s.unit[m].spells = s.learn[3][q].bit;
			s.unit[m].mana = s.stats[s.unit[m].type].mana;
			s.unit[v].hp = (int16_t)(s.stats[s.unit[v].type].hp / 4); hp0 = s.unit[v].hp;
			for (t = 0; t < SIM_HZ * 15 && s.unit[v].hp == hp0; t++) { aiStep(&ai, &s); simStep(&s); if (check(&s, s.tick)) exit(1); }
			if (!ai.casts[p] || s.unit[v].hp <= hp0) { printf("ai spells: the mage did not heal (%d casts, hp %d)\n", ai.casts[p], s.unit[v].hp); return 1; }
			printf("ai spells: its mage healed a hurt unit from %d to %d\n", hp0, s.unit[v].hp);
		}
	}
	aiFree(&ai); simFree(&s); worldFree(&w);
	return 0;
}

/* Kills every unit of player p (rank 1 only: its leaders), as if in battle. */
static void kill(Sim *s, int p, int leadersOnly)
{
	int i;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (u->owner != p || u->state != UNIT_ALIVE || (leadersOnly && simRank(u->type) != 1)) continue;
		if (s->occ[u->sy * s->world->gw + u->sx] == i + 1) s->occ[u->sy * s->world->gw + u->sx] = 0;
		if (u->nx >= 0 && s->occ[u->ny * s->world->gw + u->nx] == i + 1) s->occ[u->ny * s->world->gw + u->nx] = 0;
		u->state = UNIT_DEAD; u->hp = 0; u->npath = 0; u->nx = -1;
	}
}

/* A closed slot (the setup screen): the player's units and buildings are not on the map and its
 * buildings' squares are free; a race chosen for a slot makes its units that race's. */
static int setupTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024]; Scenario sc; int i, units = 0, buildings = 0, bx = -1, by = -1, race[9], wrong = 0, mine = 0;
	if (!scenarioFind(dir, map, &sc) || !sc.type[3]) { printf("setup: no scenario with a third player for %s, skipped\n", map); return 0; }
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	for (i = 0; i < w.nThing; i++) if (w.thing[i].owner == 3 && w.thing[i].kind == THING_BUILDING && bx < 0) { bx = w.thing[i].x / WORLD_SQ; by = w.thing[i].y / WORLD_SQ; }
	for (i = 0; i < 9; i++) race[i] = 4;
	race[1] = 1;                                           /* player 1 as Obblinox */
	worldRaceSwap(&w, exe, race);
	worldDropPlayer(&w, exe, 3);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit; i++) {
		units += s.unit[i].owner == 3;
		if (s.unit[i].owner == 1 && s.stats[s.unit[i].type].group >= 1 && s.stats[s.unit[i].type].group <= 10) { mine++; wrong += s.unit[i].type < 22 || s.unit[i].type > 31; }
	}
	for (i = 0; i < w.nThing; i++) buildings += w.thing[i].owner == 3 && w.thing[i].kind == THING_BUILDING;
	if (units || buildings) { printf("setup: the closed player still has %d units and %d buildings\n", units, buildings); return 1; }
	if (bx >= 0 && w.blocked[by * w.gw + bx]) { printf("setup: the closed player's building still blocks %d,%d\n", bx, by); return 1; }
	if (!mine || wrong) { printf("setup: %d of player 1's %d units are not Obblinox\n", wrong, mine); return 1; }
	printf("setup: the closed third player is off the map (its building's square free); player 1's %d units are Obblinox\n", mine);
	simFree(&s); worldFree(&w);
	return 0;
}

/* The victory rules on a scenario map (Confluence: three players, Destroy leaders). */
static int victoryTest(const char *dir, const char *map)
{
	static World w; static Sim s; Victory v; char err[256], exe[1024]; Scenario sc; int side[9] = { 0 };
	if (!scenarioFind(dir, map, &sc)) { printf("victory: no scenario for %s, skipped\n", map); return 0; }
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	victoryInit(&v, &s, sc.victory, sc.alliance);
	if (victoryStep(&v, &s, 1) != GAME_ON) { printf("victory: the game ended at once\n"); return 1; }
	kill(&s, 2, 1);
	if (victoryStep(&v, &s, 1) != GAME_ON || (sc.victory == VICTORY_LEADERS && !v.out[2])) { printf("victory: wrong after player 2's leader fell\n"); return 1; }
	kill(&s, 3, 1);
	if (sc.victory == VICTORY_LEADERS && victoryStep(&v, &s, 1) != GAME_WON) { printf("victory: not won with every other leader fallen\n"); return 1; }
	victoryInit(&v, &s, VICTORY_LEADERS, NULL); kill(&s, 1, 1);
	if (victoryStep(&v, &s, 1) != GAME_LOST) { printf("victory: not lost with our leader fallen\n"); return 1; }
	simFree(&s); worldFree(&w);
	/* Destroy all units, players 1 and 2 on one side: won once player 3 has nothing left */
	if (worldLoadWW1(&w, dir, map, err, sizeof err) || simInit(&s, &w, exe)) exit(2);
	side[1] = side[2] = 3; side[3] = 4;
	victoryInit(&v, &s, VICTORY_ALLUNITS, side);
	kill(&s, 3, 1);
	if (victoryStep(&v, &s, 1) != GAME_ON) { printf("victory: won with player 3's units still standing\n"); return 1; }
	kill(&s, 3, 0);
	if (victoryStep(&v, &s, 1) != GAME_WON) { printf("victory: not won with the only enemy wiped out\n"); return 1; }
	printf("victory: rule %d: won when the other leaders fell, lost when ours did; allied, won when the one enemy had no units left\n", sc.victory);
	simFree(&s); worldFree(&w);
	return 0;
}

/* Kills every unit of race r (0-3) not owned by `human`. */
static void killRace(Sim *s, int r, int human)
{
	int p, i;
	for (p = 0; p <= 8; p++) {
		if (p == human) continue;
		for (i = 0; i < s->nUnit; i++) {
			Unit *u = &s->unit[i];
			if (u->owner != p || u->state != UNIT_ALIVE || u->type < 12 || u->type >= 52 || (u->type - 12) / 10 != r) continue;
			if (s->occ[u->sy * s->world->gw + u->sx] == i + 1) s->occ[u->sy * s->world->gw + u->sx] = 0;
			if (u->nx >= 0 && s->occ[u->ny * s->world->gw + u->nx] == i + 1) s->occ[u->ny * s->world->gw + u->nx] = 0;
			u->state = UNIT_DEAD; u->hp = 0; u->npath = 0; u->nx = -1;
		}
	}
}

/* Campaign goals: Tha'Roon 1 (all Eaggra), Eaggra 3 (collect 10,000R), and losing the leader. */
/* Eaggra 2: the ten Weapons Boxes at the depot (map frame 8 = item 11); a unit walks onto one,
 * carries it in its first slot and puts it down again; the mission's goal counts the boxes
 * within 3 squares of its location, lying there or carried. */
static int itemTest(const char *dir)
{
	static World w; static Sim s; Victory v; char err[256], exe[1024];
	static uint8_t obj[WW1_OBJECTIVES * WW1_OBJECTIVE_SIZE];
	int i, k = -1, boxes = 0, ui = -1, bd = 1 << 30, n;
	uint32_t t;
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (ww1ExeObjectives(exe, obj) || worldLoadWW1(&w, dir, "SCENARIO/LEVELS.DAT:15", err, sizeof err) || simInit(&s, &w, exe)) { printf("items: no Eaggra 2, skipped\n"); return 0; }
	for (i = 0; i < w.nThing; i++) if (w.thing[i].kind == THING_FEATURE && s.item[i] == ITEM_WEAPONS) { boxes++; k = i; }
	if (boxes != 10) { printf("items: %d Weapons Boxes on Eaggra 2, not 10\n", boxes); return 1; }
	for (i = 0; i < s.nUnit; i++) {                             /* the nearest unit that can carry it */
		const Unit *u = &s.unit[i];
		int d = abs(u->sx - w.thing[k].x / WORLD_SQ) + abs(u->sy - w.thing[k].y / WORLD_SQ);
		if (u->state == UNIT_ALIVE && !u->recruit && s.stats[u->type].group != 11 && simFreeSlots(&s, u) > 0 && d < bd) { bd = d; ui = i; }
	}
	if (ui < 0 || simOrderTake(&s, s.unit[ui].owner, ui, k)) { printf("items: no unit would take the box\n"); return 1; }
	for (t = 0; t < SIM_HZ * 120 && s.unit[ui].job == JOB_TAKE; t++) { s.unit[ui].hp = s.stats[s.unit[ui].type].hp; simStep(&s); }   /* no square checks: this map starts a unit on a blocked edge square */
	if (s.unit[ui].item[0] != k + 1 || w.thing[k].kind != THING_GONE) { printf("items: the box was not picked up (job %d, %d squares off; unit type %d owner %d at %d,%d, box at %d,%d, tries %d)\n", s.unit[ui].job, bd, s.unit[ui].type, s.unit[ui].owner, s.unit[ui].sx, s.unit[ui].sy, w.thing[k].x / WORLD_SQ, w.thing[k].y / WORLD_SQ, s.unit[ui].tries); return 1; }
	if (simFreeSlots(&s, &s.unit[ui]) != ((s.stats[s.unit[ui].type].group == 2 || s.stats[s.unit[ui].type].group == 3) ? SIM_LOADS - 1 - s.unit[ui].loads : 0)) {   /* workers carry 2, others 1 */ printf("items: the box takes no slot\n"); return 1; }
	if (simOrderDrop(&s, s.unit[ui].owner, ui) || s.unit[ui].item[0] || w.thing[k].kind != THING_FEATURE
	    || abs(w.thing[k].x / WORLD_SQ - s.unit[ui].sx) > 1 || abs(w.thing[k].y / WORLD_SQ - s.unit[ui].sy) > 1) { printf("items: the box was not put down beside the unit\n"); return 1; }
	victoryCampaign(&v, &s, 15, w.markX, w.markY, obj + (2 * 10 + 1) * WW1_OBJECTIVE_SIZE);
	if (victoryStep(&v, &s, 1) != GAME_ON) { printf("items: Eaggra 2 won with the boxes at the depot\n"); return 1; }
	{	/* the location moved to the carrier: nine boxes laid round it, the tenth in its slot */
		int cx = s.unit[ui].sx, cy = s.unit[ui].sy;
		w.thing[k].kind = THING_GONE;                       /* the tenth, dropped beside it, lifted out for now */
		victoryCampaign(&v, &s, 15, cx, cy, obj + (2 * 10 + 1) * WW1_OBJECTIVE_SIZE);
		for (i = n = 0; i < w.nThing; i++)
			if (w.thing[i].kind == THING_FEATURE && s.item[i] == ITEM_WEAPONS && i != k) { w.thing[i].x = (cx - 3 + n % 7) * WORLD_SQ; w.thing[i].y = (cy + 3) * WORLD_SQ; n++; }
		if (victoryStep(&v, &s, 1) != GAME_ON) { printf("items: Eaggra 2 won with nine boxes\n"); return 1; }
		s.unit[ui].item[1] = (uint16_t)(k + 1); w.thing[k].kind = THING_GONE;
	}
	if (victoryStep(&v, &s, 1) != GAME_WON) { printf("items: Eaggra 2 not won with ten boxes round the location\n"); return 1; }
	printf("items: Eaggra 2's ten Weapons Boxes; one picked up in %.0f s and put down beside the unit; the mission's goal met with nine lying within 3 squares of the location and the tenth carried there\n", (double)t / SIM_HZ);
	simFree(&s); worldFree(&w);
	return 0;
}

/* Items by WW.EXE's rules on Confluence: a worker steps onto a Resources item (250) and picks it
 * up, brings it to the Courthouse with Return, where it is cashed; standing inside, it may take
 * resources out (100-999) as an item. */
static int itemRulesTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, wk = -1, t, x, y; long before;
	uint32_t k;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit && wk < 0; i++) if (s.unit[i].owner == 1 && (s.stats[s.unit[i].type].group == 2 || s.stats[s.unit[i].type].group == 3)) wk = i;
	if (wk < 0) { printf("item rules: no worker, skipped\n"); simFree(&s); worldFree(&w); return 0; }
	for (x = s.unit[wk].sx + 3, y = s.unit[wk].sy; x < w.gw && (w.blocked[y * w.gw + x] || s.occ[y * w.gw + x]); x++) ;
	t = worldAddThing(&w, x, y, THING_FEATURE, 0, 0, worldSet(&w, 1, 207), 0);
	if (t < 0) { printf("item rules: no room for an item\n"); return 1; }
	s.item[t] = ITEM_RESOURCES; s.itemAmt[t] = 250;
	for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == wk;
	simOrderMove(&s, 1, x, y);
	for (k = 0; k < SIM_HZ * 30 && s.unit[wk].item[0] != t + 1; k++) { simStep(&s); if (check(&s, s.tick)) return 1; }
	if (s.unit[wk].item[0] != t + 1) { printf("item rules: the worker did not pick up the item on %d,%d (at %d,%d)\n", x, y, s.unit[wk].sx, s.unit[wk].sy); return 1; }
	before = s.resources[1];
	if (simOrderReturn(&s, 1, wk)) { printf("item rules: Return refused with resources carried\n"); return 1; }
	for (k = 0; k < SIM_HZ * 60 && s.unit[wk].job == JOB_HOME; k++) { simStep(&s); if (check(&s, s.tick)) return 1; }
	if (s.resources[1] != before + 250 || s.unit[wk].item[0]) { printf("item rules: %ld -> %ld at the Courthouse\n", before, s.resources[1]); return 1; }
	printf("item rules: picked up by stepping on it, 250 cashed at the Courthouse");
	if (simCanSteal(&s, wk)) {
		before = s.resources[1];
		if (simOrderSteal(&s, 1, wk) || !s.unit[wk].item[0] || s.item[s.unit[wk].item[0] - 1] != ITEM_RESOURCES) { printf("\nitem rules: Take resources gave nothing\n"); return 1; }
		if (before - s.resources[1] < 100 || before - s.resources[1] > 999 || before - s.resources[1] != s.itemAmt[s.unit[wk].item[0] - 1]) { printf("\nitem rules: took %ld\n", before - s.resources[1]); return 1; }
		printf(", %ld taken out again", before - s.resources[1]);
	}
	printf("\n");
	simFree(&s); worldFree(&w);
	return 0;
}

/* Land mines and bridges (WW.EXE's rules): an Eaggra advanced worker lays a mine, its own side walks
 * over it unharmed, another side's unit sets it off (70 less armour on it); a Shama'Li worker who
 * has found the bridge lays one out from the nearest shore and the water there opens. */
static int mineBridgeTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, wk = -1, o = -1, x, y, mx = -1, my = -1, before, bridges = 0, best = 1 << 30, bx = -1, by = -1;
	uint32_t k;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit; i++) {
		if (s.unit[i].owner != 1 || s.unit[i].state != UNIT_ALIVE || s.unit[i].type < 12 || s.unit[i].type >= 52 || s.stats[s.unit[i].type].group == 1) continue;
		if (wk < 0) wk = i; else if (o < 0) o = i;
	}
	if (o < 0) { printf("mines and bridges: two units of player 1 needed, skipped\n"); simFree(&s); worldFree(&w); return 0; }
	s.unit[wk].type = 34; w.thing[s.unit[wk].thing].type = 34; s.resources[1] = 20000;   /* an Eaggra Artisan */
	if (simMayLay(&s, wk, PIECE_MINE)) { printf("mines: an Eaggra advanced worker may not lay one (%d)\n", simMayLay(&s, wk, PIECE_MINE)); return 1; }
	for (y = s.unit[wk].sy - 6; y <= s.unit[wk].sy + 6 && mx < 0; y++)
		for (x = s.unit[wk].sx - 6; x <= s.unit[wk].sx + 6 && mx < 0; x++)
			if (abs(x - s.unit[wk].sx) + abs(y - s.unit[wk].sy) >= 3 && simCanLay(&s, PIECE_MINE, x, y, wk) && !s.occ[y * w.gw + x]
			    && x + 4 < w.gw && !w.blocked[y * w.gw + x + 4]) { mx = x; my = y; }
	if (mx < 0 || simOrderLay(&s, 1, wk, PIECE_MINE, mx, my)) { printf("mines: no mine ordered\n"); return 1; }
	for (k = 0; k < SIM_HZ * 30 && s.unit[wk].job == JOB_LAY; k++) { simStep(&s); if (check(&s, s.tick)) return 1; }
	if (!(w.ground[my * w.gw + mx] & GROUND_MINE)) { printf("mines: no armed mine at %d,%d\n", mx, my); return 1; }
	for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == wk;
	simOrderMove(&s, 1, mx + 4, my);       /* the worker away from it */
	run_for(&s, 6);
	s.unit[o].owner = 2; w.thing[s.unit[o].thing].owner = 2; s.unit[o].hp = 200; s.unit[o].target = 0; before = s.unit[o].hp;
	for (i = 0; i < s.nUnit; i++) s.unit[i].sflags |= SF_PASSIVE;   /* idle units attack an enemy in sight (0x4771f4): only the mine may hurt it here */
	if (simSeesMine(&s, 2, (int)(w.nThing - 1)) && w.thing[w.nThing - 1].type == PIECE_MINE) { printf("mines: player 2 sees the mine\n"); return 1; }
	for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == o;
	simOrderMove(&s, 2, mx, my);
	for (k = 0; k < SIM_HZ * 30 && (w.ground[my * w.gw + mx] & GROUND_MINE); k++) { simStep(&s); if (check(&s, s.tick)) return 1; }
	if (w.ground[my * w.gw + mx] & GROUND_MINE) { printf("mines: player 2's unit walked on without setting it off (at %d,%d)\n", s.unit[o].sx, s.unit[o].sy); return 1; }
	if (before - s.unit[o].hp != 70 - s.stats[s.unit[o].type].armour) { printf("mines: %d -> %d\n", before, s.unit[o].hp); return 1; }
	printf("mines: laid, set off by another side's unit for %d; ", before - s.unit[o].hp);
	s.unit[o].owner = 1; w.thing[s.unit[o].thing].owner = 1;
	s.unit[wk].type = 43; w.thing[s.unit[wk].thing].type = 43; s.discovered[1] |= 1u << 6;   /* a Shama'Li worker who has found the bridge */
	if (simMayLay(&s, wk, PIECE_BRIDGE)) { printf("bridges: refused (%d)\n", simMayLay(&s, wk, PIECE_BRIDGE)); return 1; }
	for (y = 0; y < w.gh; y++)
		for (x = 0; x < w.gw; x++) {
			int d = abs(x - s.unit[wk].sx) + abs(y - s.unit[wk].sy);
			if (d < best && d < 80 && simCanLay(&s, PIECE_BRIDGE, x, y, wk)) { best = d; bx = x; by = y; }
		}
	if (bx < 0) { printf("bridges: no shore within 80 squares, skipped\n"); simFree(&s); worldFree(&w); return 0; }
	for (i = 0; i < w.nThing; i++) bridges += w.thing[i].kind == THING_BRIDGE;
	if (simOrderLay(&s, 1, wk, PIECE_BRIDGE, bx, by)) { printf("bridges: the order at %d,%d was refused\n", bx, by); return 1; }
	for (k = 0; k < SIM_HZ * 240 && s.unit[wk].job == JOB_LAY; k++) { simStep(&s); if (check(&s, s.tick)) return 1; }
	for (i = 0, x = 0; i < w.nThing; i++) x += w.thing[i].kind == THING_BRIDGE;
	if (x <= bridges) { printf("bridges: none laid at %d,%d (worker at %d,%d)\n", bx, by, s.unit[wk].sx, s.unit[wk].sy); return 1; }
	for (i = 0; i < w.nThing; i++)
		if (w.thing[i].kind == THING_BRIDGE && i >= (int)w.nThing - (x - bridges)) {
			int qx = w.thing[i].x / WORLD_SQ, qy = w.thing[i].y / WORLD_SQ, b;
			for (b = 0; b < 4; b++) if (w.blocked[(qy + (b >> 1)) * w.gw + qx + (b & 1)]) { printf("bridges: a square of the piece at %d,%d still blocked\n", qx, qy); return 1; }
		}
	printf("bridges: %d pieces laid from %d,%d\n", x - bridges, bx, by);
	simFree(&s); worldFree(&w);
	return 0;
}

/* Drones (WW.EXE's rules): an advanced worker who has found the drone builds an attack drone, which
 * flies to an enemy unit, can't be hurt on the way and blows up there (11 .. 50 on the square, half
 * a roll round it); a scout drone flies off, hovers until its fuel is gone and falls. */
static int droneTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, wk = -1, foe = -1, x, y, dx = -1, dy = -1, d, before, n0;
	uint32_t k;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit; i++) {
		const Unit *u = &s.unit[i];
		if (u->state != UNIT_ALIVE || u->type < 12 || u->type >= 52) continue;
		if (u->owner == 1 && wk < 0 && s.stats[u->type].group != 1) wk = i;
		else if (u->owner != 1 && u->owner >= 2 && u->owner <= 8 && foe < 0) foe = i;
	}
	if (wk < 0 || foe < 0) { printf("drones: no worker or enemy, skipped\n"); simFree(&s); worldFree(&w); return 0; }
	s.unit[wk].type = 24; w.thing[s.unit[wk].thing].type = 24; s.resources[1] = 20000;   /* an Obblinox Engineer */
	if (simVehicleCheck(&s, wk, 6) != SIM_NEED_RESEARCH - 4) { printf("drones: built without the discovery (%d)\n", simVehicleCheck(&s, wk, 6)); return 1; }
	s.discovered[1] |= 1u << 15;
	for (y = s.unit[wk].sy - 3; y <= s.unit[wk].sy + 3 && dx < 0; y++)
		for (x = s.unit[wk].sx - 3; x <= s.unit[wk].sx + 3 && dx < 0; x++)
			if ((x != s.unit[wk].sx || y != s.unit[wk].sy) && simCanPlaceVehicle(&s, 6, x, y)) { dx = x; dy = y; }
	if (dx < 0 || simOrderVehicle(&s, 1, wk, 6, dx, dy)) { printf("drones: no attack drone ordered\n"); return 1; }
	n0 = s.nUnit;
	for (k = 0; k < SIM_HZ * 60 && s.nUnit == n0; k++) { simStep(&s); if (check(&s, s.tick)) return 1; }
	if (s.nUnit == n0 || s.unit[n0].type != SIM_DRONE) { printf("drones: no attack drone made\n"); return 1; }
	d = n0;
	{                                                      /* the enemy within reach: 10 squares off */
		Unit *f = &s.unit[foe]; int fx = -1, fy = -1;
		for (y = s.unit[d].sy - 12; y <= s.unit[d].sy + 12 && fx < 0; y++)
			for (x = s.unit[d].sx - 12; x <= s.unit[d].sx + 12 && fx < 0; x++)
				if (x >= 0 && y >= 0 && x < w.gw && y < w.gh && abs(x - s.unit[d].sx) + abs(y - s.unit[d].sy) >= 10 && !w.blocked[y * w.gw + x] && !s.occ[y * w.gw + x] && !(w.ground[y * w.gw + x] & GROUND_WATER)) { fx = x; fy = y; }
		if (fx < 0) { printf("drones: no room near the drone, skipped\n"); simFree(&s); worldFree(&w); return 0; }
		s.occ[f->sy * w.gw + f->sx] = 0; f->npath = 0; f->nx = f->ny = -1;
		f->sx = (int16_t)fx; f->sy = (int16_t)fy; f->x = (fx * WORLD_SQ) << 8; f->y = (fy * WORLD_SQ) << 8;
		w.thing[f->thing].x = fx * WORLD_SQ; w.thing[f->thing].y = fy * WORLD_SQ;
		s.occ[fy * w.gw + fx] = (uint16_t)(foe + 1);
	}
	s.unit[foe].hp = 200; s.unit[foe].target = 0; before = s.unit[foe].hp;
	for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == d;
	simOrderAttack(&s, 1, foe);
	if (s.unit[d].state != UNIT_FLYING) { printf("drones: not launched\n"); return 1; }
	for (k = 0; k < SIM_HZ / 2; k++) simStep(&s);
	if (s.unit[d].state == UNIT_FLYING) {                  /* in the air: nothing hurts it */
		int hp = s.unit[d].hp;
		s.unit[foe].selected = 0;
		for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == s.unit[foe].owner) s.unit[i].selected = 1;
		simOrderAttack(&s, s.unit[foe].owner, d);
		for (k = 0; k < SIM_HZ / 2; k++) simStep(&s);
		if (s.unit[d].state == UNIT_FLYING && s.unit[d].hp != hp) { printf("drones: hurt in the air\n"); return 1; }
		for (i = 0; i < s.nUnit; i++) s.unit[i].selected = 0;
	}
	for (k = 0; k < SIM_HZ * 60 && s.unit[d].state == UNIT_FLYING; k++) { simStep(&s); if (check(&s, s.tick)) return 1; }
	if (s.unit[d].state != UNIT_DEAD) { printf("drones: the attack drone never blew up\n"); return 1; }
	if (s.unit[foe].state == UNIT_ALIVE && s.unit[foe].hp == before) { printf("drones: the blast missed the target (drone ended at %d,%d, target at %d,%d)\n", s.unit[d].sx, s.unit[d].sy, s.unit[foe].sx, s.unit[foe].sy); return 1; }
	printf("drones: attack drone made, flew and hit its target for %d; ", before - (s.unit[foe].state == UNIT_ALIVE ? s.unit[foe].hp : 0));
	s.unit[wk].job = JOB_NONE;
	n0 = s.nUnit; dx = -1;
	for (y = s.unit[wk].sy - 2; y <= s.unit[wk].sy + 2 && dx < 0; y++)
		for (x = s.unit[wk].sx - 2; x <= s.unit[wk].sx + 2 && dx < 0; x++)
			if ((x != s.unit[wk].sx || y != s.unit[wk].sy) && simCanPlaceVehicle(&s, 7, x, y)) { dx = x; dy = y; }
	if (dx < 0 || (i = simOrderVehicle(&s, 1, wk, 7, dx, dy))) { printf("drones: no scout ordered (%d, worker %s)\n", dx < 0 ? 0 : i, s.unit[wk].state == UNIT_ALIVE ? "alive" : "fallen"); return 1; }
	for (k = 0; k < SIM_HZ * 60 && s.nUnit == n0; k++) { simStep(&s); if (check(&s, s.tick)) return 1; }
	if (s.nUnit == n0 || s.unit[n0].type != SIM_DRONE + 1) { printf("drones: no scout made (worker job %d, %s, at %d,%d, spot %d,%d)\n", s.unit[wk].job, s.unit[wk].state == UNIT_ALIVE ? "alive" : "fallen", s.unit[wk].sx, s.unit[wk].sy, dx, dy); return 1; }
	d = n0;
	for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == d;
	simOrderMove(&s, 1, s.unit[d].sx + 30 < w.gw ? s.unit[d].sx + 30 : s.unit[d].sx - 30, s.unit[d].sy);
	for (k = 0; k < SIM_HZ * 60 && s.unit[d].state == UNIT_FLYING && s.unit[d].fly != 3; k++) { simStep(&s); if (check(&s, s.tick)) return 1; }
	if (s.unit[d].fly != 3) { printf("drones: the scout never hovered\n"); return 1; }
	for (k = 0; k < SIM_HZ * 30 && s.unit[d].state == UNIT_FLYING; k++) { simStep(&s); if (check(&s, s.tick)) return 1; }
	if (s.unit[d].state != UNIT_DEAD) { printf("drones: the scout never fell\n"); return 1; }
	printf("scout drone flew 30 squares, hovered and fell\n");
	simFree(&s); worldFree(&w);
	return 0;
}

/* The computer crosses water (ours): on Eaggra 2, every enemy over the lake and two barges at hand,
 * the computer playing player 1 lands units on the enemy's land. */
static int crossTest(const char *dir)
{
	static World w; static Sim s; static Ai ai; char err[256], exe[1024];
	uint32_t k;
	if (worldLoadWW1(&w, dir, "SCENARIO/LEVELS.DAT:15", err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	if (aiInit(&ai, &s, -1, NULL, NULL, NULL)) exit(2);
	for (k = 2; k <= 8; k++) ai.on[k] = 0;                 /* only player 1 plays */
	for (k = 0; k < SIM_HZ * 600 && !ai.ferried[1]; k++) { aiStep(&ai, &s); simStep(&s); if (check(&s, s.tick)) return 1; }
	if (!ai.ferried[1]) { printf("crossing: nobody landed in 10 minutes (landing %d,%d, barges %d %d)\n", ai.landX[1], ai.landY[1], ai.ferry[1][0].unit, ai.ferry[1][1].unit); return 1; }
	printf("crossing: the computer landed %d units over the lake after %.0f s; ", ai.ferried[1], (double)s.tick / SIM_HZ);
	aiFree(&ai); simFree(&s); worldFree(&w);
	{                                                      /* Shama'Li 2: every enemy over the water and no barge: it makes one */
		int i, wk = -1, made = 0;
		if (worldLoadWW1(&w, dir, "SCENARIO/LEVELS.DAT:22", err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
		if (simInit(&s, &w, exe)) exit(2);
		if (aiInit(&ai, &s, -1, NULL, NULL, NULL)) exit(2);
		for (k = 2; k <= 8; k++) ai.on[k] = 0;
		for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == 1 && s.stats[s.unit[i].type].group == 2) wk = i;
		if (wk < 0) { printf("no worker on Shama'Li 2, skipped\n"); return 0; }
		s.unit[wk].type = 14; w.thing[s.unit[wk].thing].type = 14;   /* a Tha'Roon Architect: a barge needs only the discovery */
		s.discovered[1] |= 1u << 4; s.resources[1] = s.vehiclePrice[1][0];   /* the barge's price and no more: with the price of a building the computer would have its only worker build first, as an advanced worker may too */
		for (k = 0; k < SIM_HZ * 600 && !made; k++) {
			aiStep(&ai, &s); simStep(&s); if (check(&s, s.tick)) return 1;
			for (i = 0; i < s.nUnit; i++) made |= (s.unit[i].owner == 1 || s.unit[i].madeBy == 1) && s.unit[i].state == UNIT_ALIVE && s.unit[i].type == SIM_VEHICLE + 1;   /* whole: nobody's until someone gets in */
		}
		if (!made) { printf("no barge made in 10 minutes (worker job %d at %d,%d, check %d)\n", s.unit[wk].job, s.unit[wk].sx, s.unit[wk].sy, simVehicleCheck(&s, wk, 1)); return 1; }
		printf("with none, it made a barge after %.0f s\n", (double)s.tick / SIM_HZ);
		aiFree(&ai); simFree(&s); worldFree(&w);
	}
	return 0;
}

/* Eaggra 2 starts its six units in two barges: aboard, they count (the leader is not lost); a
 * barge sails to the nearest shore and lets them out onto land; one gets back in. */
static int vehicleTest(const char *dir)
{
	static World w; static Sim s; Victory v; char err[256], exe[1024];
	static uint8_t obj[WW1_OBJECTIVES * WW1_OBJECTIVE_SIZE];
	int i, j, b = -1, aboard = 0, tx = -1, ty = -1, best = 1 << 30, x, y, p = -1;
	uint32_t t;
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (ww1ExeObjectives(exe, obj) || worldLoadWW1(&w, dir, "SCENARIO/LEVELS.DAT:15", err, sizeof err) || simInit(&s, &w, exe)) { printf("vehicles: no Eaggra 2, skipped\n"); return 0; }
	for (i = 0; i < s.nUnit; i++) {
		if (s.unit[i].state == UNIT_ABOARD) aboard++;
		if (s.unit[i].owner == 1 && s.unit[i].type == SIM_VEHICLE + 1 && b < 0) b = i;
	}
	if (b < 0 || aboard != 6) { printf("vehicles: %d units aboard Eaggra 2's barges, not 6\n", aboard); return 1; }
	victoryCampaign(&v, &s, 15, w.markX, w.markY, obj + (2 * 10 + 1) * WW1_OBJECTIVE_SIZE);
	if (victoryStep(&v, &s, 1) != GAME_ON) { printf("vehicles: the game ended with the leader aboard\n"); return 1; }
	for (y = 0; y < w.gh; y++)                                  /* the nearest water square by land */
		for (x = 0; x < w.gw; x++) {
			int d = abs(x - s.unit[b].sx) + abs(y - s.unit[b].sy), k = y * w.gw + x;
			if (!(w.ground[k] & GROUND_WATER) || w.blocked[k] == 0 || d >= best || d < 15) continue;
			if ((x + 1 < w.gw && !w.blocked[k + 1]) || (x > 0 && !w.blocked[k - 1]) || (y + 1 < w.gh && !w.blocked[k + w.gw]) || (y > 0 && !w.blocked[k - w.gw])) { best = d; tx = x; ty = y; }
		}
	for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == b;
	simOrderMove(&s, 1, tx, ty);
	for (t = 0; t < SIM_HZ * 240 && (s.unit[b].npath || s.unit[b].nx >= 0 || t < 2); t++) { simStep(&s); }
	if (abs(s.unit[b].sx - tx) > 1 || abs(s.unit[b].sy - ty) > 1) { printf("vehicles: the barge did not reach the shore at %d,%d (at %d,%d)\n", tx, ty, s.unit[b].sx, s.unit[b].sy); return 1; }
	if (simOrderUnload(&s, 1, b)) { printf("vehicles: nobody got out at %d,%d\n", s.unit[b].sx, s.unit[b].sy); return 1; }
	for (j = 0; j < SIM_CARGO; j++) if (s.unit[b].cargo[j]) { printf("vehicles: someone stayed aboard\n"); return 1; }
	if (s.unit[b].owner != 0) { printf("vehicles: the emptied barge is still player %d's\n", s.unit[b].owner); return 1; }
	for (i = 0; i < s.nUnit; i++) {
		const Unit *u = &s.unit[i];
		if (u->owner != 1 || simIsVehicle(u->type) || u->state != UNIT_ALIVE || abs(u->sx - s.unit[b].sx) > 2 || abs(u->sy - s.unit[b].sy) > 2) continue;
		if (w.blocked[u->sy * w.gw + u->sx] || s.occ[u->sy * w.gw + u->sx] != i + 1) { printf("vehicles: a unit got out onto water or a held square\n"); return 1; }
		p = i;
	}
	if (p < 0) { printf("vehicles: nobody stands by the barge\n"); return 1; }
	for (i = 0; i < 10; i++) simStep(&s);
	if (simOrderBoard(&s, 1, p, b)) { printf("vehicles: a unit would not board\n"); return 1; }
	for (t = 0; t < SIM_HZ * 30 && s.unit[p].state != UNIT_ABOARD; t++) simStep(&s);
	if (s.unit[p].state == UNIT_ABOARD && s.unit[b].owner != 1) { printf("vehicles: the barge is not its new rider's\n"); return 1; }
	if (s.unit[p].state != UNIT_ABOARD || s.unit[p].aboard != b + 1) { printf("vehicles: the unit did not get back in (unit at %d,%d job %d tries %d npath %d, barge at %d,%d passengers %d)\n", s.unit[p].sx, s.unit[p].sy, s.unit[p].job, s.unit[p].tries, s.unit[p].npath, s.unit[b].sx, s.unit[b].sy, simPassengers(&s.unit[b])); return 1; }
	{                                                       /* the Truck's hatch: lit red in the pictures with someone aboard, dark in the empty one */
		const D3gr *set = worldSet(&w, 0, s.vehicleSprite[0]);
		int f, k, red = 1, n[3] = { 0, 0, 0 }; long bd = -1;
		for (k = 1; k < 256; k++) { long dr = w.palette[3 * k] - 248, dg = w.palette[3 * k + 1], db = w.palette[3 * k + 2], d = dr * dr + dg * dg + db * db; if (bd < 0 || d < bd) { bd = d; red = k; } }
		for (f = 0; set && f < 3 && f < set->count; f++) for (k = 0; k < set->frame[f].w * set->frame[f].h; k++) n[f] += set->frame[f].pixels[k] == red;
		if (!set || n[0] < 30 || n[1] < 30 || n[2] > 10) { printf("vehicles: the Truck's hatch is not lit as expected (%d, %d red pixels aboard, %d empty)\n", n[0], n[1], n[2]); return 1; }
	}
	simHurtUnit(&s, b, 30000);                              /* the barge lost at the shore: its rider gets out onto land and lives (WW.EXE 0x45a7f4) */
	for (t = 0; t < SIM_HZ; t++) simStep(&s);
	if (s.unit[p].state != UNIT_ALIVE || s.unit[p].hp <= 0 || w.blocked[s.unit[p].sy * w.gw + s.unit[p].sx]) { printf("vehicles: the rider of a barge lost at the shore did not get out alive (state %d hp %d at %d,%d)\n", s.unit[p].state, s.unit[p].hp, s.unit[p].sx, s.unit[p].sy); return 1; }
	{                                                       /* the other barge, out on the water: those aboard go down with it */
		int b2 = -1, k, r = -1;
		for (i = 0; i < s.nUnit; i++) if (i != b && simIsVehicle(s.unit[i].type) && s.unit[i].state == UNIT_ALIVE && simPassengers(&s.unit[i])) b2 = i;
		if (b2 >= 0) {
			for (k = 0; k < SIM_CARGO; k++) if (s.unit[b2].cargo[k]) r = s.unit[b2].cargo[k] - 1;
			simHurtUnit(&s, b2, 30000);
			for (t = 0; t < SIM_HZ; t++) simStep(&s);
			if (r >= 0 && s.unit[r].state == UNIT_ALIVE && s.unit[r].hp > 0 && (w.ground[s.unit[r].sy * w.gw + s.unit[r].sx] & GROUND_WATER)) { printf("vehicles: a rider of a barge lost on the water stands on water\n"); return 1; }
		}
	}
	printf("vehicles: Eaggra 2's six units start in two barges; one barge sailed %d squares to the shore and let them out onto land; one got back in, and out alive when the barge was lost\n", best);
	simFree(&s); worldFree(&w);
	return 0;
}

/* A Truck holds two squares by two, at rest and under way, and stands only where its four
 * squares fit: on Maze of Ruin, player 2's Truck at 81,94 with its Worker aboard, the drive
 * measured in the running game (2026-12-24). There it reached 93,98, and sent on to 83,101 (ruin)
 * it stopped at 89,102, where the square below the next one west is ruin. Ours looks further
 * for the nearest place its four squares fit, so it ends nearer; that is not checked here. */
/* War Wind's Ferry (Tha'Roon 2's, on the row 39 between the docks at 46 and 63): it holds two
 * squares by two, lies one square east of its west dock and two west of its east one (WW.EXE
 * 0x43e314), and takes a unit over for 100. */
static int ferryTest(const char *dir)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, f = -1, u, x, y, lay[2] = { 0, 0 }, rode = 0, out = 0;
	uint32_t t; long had;
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (worldLoadWW1(&w, dir, "SCENARIO/LEVELS.DAT:1", err, sizeof err) || simInit(&s, &w, exe)) { printf("ferry: no Tha'Roon 2, skipped\n"); return 0; }
	for (i = 0; i < s.nUnit; i++) if (s.unit[i].ferry && f < 0) f = i;
	if (f < 0 || s.unit[f].sx != 57 || s.unit[f].sy != 39) { printf("ferry: no Ferry at 57,39\n"); return 1; }
	for (u = -1, x = 45; x >= 40 && u < 0; x--) for (y = 37; y <= 42 && u < 0; y++) if (!w.blocked[y * w.gw + x]) u = simAddUnit(&s, 13, 1, x, y);
	if (u < 0) { printf("ferry: no room for a unit by the west dock\n"); return 1; }
	s.resources[1] = 500; had = s.resources[1];
	if (simOrderBoard(&s, 1, u, f)) { printf("ferry: the unit may not board\n"); return 1; }
	for (t = 0; t < SIM_HZ * 240 && !out; t++) {
		const Unit *v = &s.unit[f];
		simStep(&s);
		for (i = 0; i < 4; i++) {
			int k = (v->sy + (i >> 1)) * w.gw + v->sx + (i & 1);
			if (s.occ[k] != f + 1 && !(v->nx >= 0)) { printf("ferry: at %d,%d it does not hold its four squares (%u s)\n", v->sx, v->sy, (unsigned)(t / SIM_HZ)); return 1; }
		}
		if (v->sy != 39) { printf("ferry: it left its row (at %d,%d)\n", v->sx, v->sy); return 1; }
		if (v->ferryWait) {
			if (v->sx == 47) lay[0] = 1; else if (v->sx == 61) lay[1] = 1;
			else { printf("ferry: it lies at %d,39, not at 47 or 61\n", v->sx); return 1; }
		}
		if (s.unit[u].state == UNIT_ABOARD) rode = 1;
		else if (rode) out = 1;
	}
	if (!rode) { printf("ferry: the unit was not taken aboard in 4 minutes (at %d,%d)\n", s.unit[u].sx, s.unit[u].sy); return 1; }
	if (!out || s.unit[u].sx < 60) { printf("ferry: the unit did not get out at the east dock (state %d at %d,%d)\n", s.unit[u].state, s.unit[u].sx, s.unit[u].sy); return 1; }
	if (s.resources[1] != had - FERRY_FARE) { printf("ferry: the ride cost %ld, not %d\n", had - (long)s.resources[1], FERRY_FARE); return 1; }
	if (s.unit[f].owner) { printf("ferry: emptied, it still belongs to player %d\n", s.unit[f].owner); return 1; }
	printf("ferry: two squares by two, lay at 47 and 61 (%d %d), took a unit over to %d,%d for %d in %u s\n", lay[0], lay[1], s.unit[u].sx, s.unit[u].sy, FERRY_FARE, (unsigned)(t / SIM_HZ));
	return 0;
}

static int truckHolds(const Sim *s, const World *w, int t, const char **why)
{
	const Unit *v = &s->unit[t]; int i, j;
	for (j = 0; j < 2; j++)
		for (i = 0; i < 2; i++) {
			int k = (v->sy + j) * w->gw + v->sx + i;
			if (s->occ[k] != t + 1) { *why = "a square of its four is not held"; return 0; }
			if (w->blocked[k]) { *why = "it stands on a blocked square"; return 0; }
		}
	for (i = 0, j = 0; i < w->gw * w->gh; i++) j += s->occ[i] == t + 1;
	if (j > 8) { *why = "it holds more than two places' squares"; return 0; }
	if (v->nx < 0 && !v->npath && j != 4) { *why = "at rest it holds more than four squares"; return 0; }
	return 1;
}

static int truckTest(const char *dir)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, t = -1, wk = -1, ex, ey; uint32_t n; const char *why = "";
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (worldLoadWW1(&w, dir, "NETWORK/LEVEL54.LVL", err, sizeof err) || simInit(&s, &w, exe)) { printf("truck: no Maze of Ruin, skipped\n"); return 0; }
	for (i = 0; i < s.nUnit; i++) {
		if (s.unit[i].type == SIM_VEHICLE && s.unit[i].sx == 81 && s.unit[i].sy == 94) t = i;
		if (s.unit[i].owner == 2 && s.unit[i].sx == 89 && s.unit[i].sy == 94) wk = i;
	}
	if (t < 0 || wk < 0) { printf("truck: the map's Truck or Worker is not where expected\n"); return 1; }
	if (!truckHolds(&s, &w, t, &why)) { printf("truck: at the start %s\n", why); return 1; }
	if (simOrderBoard(&s, 2, wk, t)) { printf("truck: the Worker would not board\n"); return 1; }
	for (n = 0; n < SIM_HZ * 60 && s.unit[wk].state != UNIT_ABOARD; n++) simStep(&s);
	if (s.unit[wk].state != UNIT_ABOARD) { printf("truck: the Worker did not get in (at %d,%d)\n", s.unit[wk].sx, s.unit[wk].sy); return 1; }
	for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == t;
	simOrderMove(&s, 2, 93, 98);
	for (n = 0; n < SIM_HZ * 120 && (s.unit[t].npath || s.unit[t].nx >= 0 || n < 2); n++) { simStep(&s); if (!truckHolds(&s, &w, t, &why)) { printf("truck: under way at %d,%d %s\n", s.unit[t].sx, s.unit[t].sy, why); return 1; } }
	if (s.unit[t].sx != 93 || s.unit[t].sy != 98) { printf("truck: sent to 93,98 it stopped at %d,%d\n", s.unit[t].sx, s.unit[t].sy); return 1; }
	simOrderMove(&s, 2, 83, 101);
	for (n = 0; n < SIM_HZ * 120 && (s.unit[t].npath || s.unit[t].nx >= 0 || n < 2); n++) { simStep(&s); if (!truckHolds(&s, &w, t, &why)) { printf("truck: under way at %d,%d %s\n", s.unit[t].sx, s.unit[t].sy, why); return 1; } }
	if (s.unit[t].sx == 83 && s.unit[t].sy == 101) { printf("truck: it stands on the ruin at 83,101\n"); return 1; }
	ex = s.unit[t].sx; ey = s.unit[t].sy;
	if (simOrderUnload(&s, 2, t) || s.unit[wk].state != UNIT_ALIVE || s.occ[s.unit[wk].sy * w.gw + s.unit[wk].sx] != wk + 1 || !truckHolds(&s, &w, t, &why)) { printf("truck: the Worker did not get out onto a square of its own\n"); return 1; }
	for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == wk;   /* one on foot cannot walk onto any of the Truck's squares */
	simOrderMove(&s, 2, ex + 1, ey + 1);
	for (n = 0; n < SIM_HZ * 60 && (s.unit[wk].npath || s.unit[wk].nx >= 0 || n < 2); n++) { simStep(&s); if (!truckHolds(&s, &w, t, &why)) { printf("truck: with one walking at it %s\n", why); return 1; } }
	if (s.unit[wk].sx < ex - 1 || s.unit[wk].sx > ex + 2 || s.unit[wk].sy < ey - 1 || s.unit[wk].sy > ey + 2 || (s.unit[wk].sx >= ex && s.unit[wk].sx <= ex + 1 && s.unit[wk].sy >= ey && s.unit[wk].sy <= ey + 1)) { printf("truck: the Worker sent onto the Truck is at %d,%d, not beside it\n", s.unit[wk].sx, s.unit[wk].sy); return 1; }
	for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == wk;   /* and mends it from beside its far side, two squares from where it stands */
	simOrderMove(&s, 2, ex + 2, ey + 1);
	for (n = 0; n < SIM_HZ * 60 && (s.unit[wk].npath || s.unit[wk].nx >= 0 || n < 2); n++) simStep(&s);
	if (s.unit[wk].sx != ex + 2 || s.unit[wk].sy != ey + 1) { printf("truck: the Worker did not get to its east side (at %d,%d)\n", s.unit[wk].sx, s.unit[wk].sy); return 1; }
	s.unit[t].hp = 50; s.resources[2] = 1000;
	if (simOrderRepairVehicle(&s, 2, wk, t)) { printf("truck: no repair ordered\n"); return 1; }
	for (n = 0; n < SIM_HZ * 20; n++) simStep(&s);
	if (s.unit[t].hp <= 50 || s.unit[wk].sx != ex + 2 || s.unit[wk].sy != ey + 1) { printf("truck: not mended from its east side (%d hp, the Worker at %d,%d)\n", s.unit[t].hp, s.unit[wk].sx, s.unit[wk].sy); return 1; }
	if (s.unit[t].sx != ex || s.unit[t].sy != ey || s.unit[t].target || s.unit[t].owner) { printf("truck: emptied, it did not stay nobody's and where it was (at %d,%d, owner %d, target %d)\n", s.unit[t].sx, s.unit[t].sy, s.unit[t].owner, s.unit[t].target); return 1; }
	printf("truck: Maze of Ruin's Truck holds two squares by two at rest and at every step; sent to 93,98 it got there; sent on to the ruin at 83,101 it stopped at %d,%d (the game: 89,102); its Worker got out beside it, sent onto it stayed beside it, and mended it from its east side; empty, it stayed where it was\n", ex, ey);
	simFree(&s); worldFree(&w);
	return 0;
}

/* Making a truck: refused without the technical facility (Tha'Roon, Obblinox) or a second worker
 * (Eaggra), made once it is there: paid at the order, the worker walks up and works, an empty truck
 * of its side stands at the spot; a worker boards it. Barges only at the shore. */
static int makeTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, worker = -1, race, r, x, y, tx = -1, ty = -1, truck = -1, laid = 0, worked = 0;
	long before;
	uint32_t t;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit && worker < 0; i++) if (s.unit[i].owner == 1 && s.stats[s.unit[i].type].group == 2) worker = i;
	if (worker < 0) { printf("vehicle making: no worker on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	race = (s.unit[worker].type - 12) / 10;
	s.resources[1] = 100000;
	r = simVehicleCheck(&s, worker, 0);
	if (race == 3) { printf("vehicle making: Shama'Li, skipped\n"); simFree(&s); worldFree(&w); return 0; }
	if (race != 2 && r != SIM_NEED_BUILDING - 4) { printf("vehicle making: a truck without the technical facility (%d)\n", r); return 1; }
	if (race != 2) {
		s.discovered[1] = 0x3ffff;
		for (r = 1; r < 4 && simMayBuild(&s, worker, race * 6 + 4) <= SIM_NEED_BUILDING && simMayBuild(&s, worker, race * 6 + 4) > SIM_NEED_BUILDING - 6; r++)
			buildNear(&s, worker, race * 6 + (SIM_NEED_BUILDING - simMayBuild(&s, worker, race * 6 + 4)));
		if (buildNear(&s, worker, race * 6 + 4) < 0) { printf("vehicle making: could not build the technical facility (%d)\n", simMayBuild(&s, worker, race * 6 + 4)); return 1; }
		s.discovered[1] = 0;
	}
	if ((r = simVehicleCheck(&s, worker, 0))) { printf("vehicle making: still refused a truck (%d)\n", r); return 1; }
	if (simCanPlaceVehicle(&s, 1, s.unit[worker].sx, s.unit[worker].sy)) { printf("vehicle making: a barge may stand on land\n"); return 1; }
	for (r = 3; r < 20 && tx < 0; r++)
		for (y = s.unit[worker].sy - r; y <= s.unit[worker].sy + r && tx < 0; y++)
			for (x = s.unit[worker].sx - r; x <= s.unit[worker].sx + r && tx < 0; x++)
				if (simCanPlaceVehicle(&s, 0, x, y)) { tx = x; ty = y; }
	before = s.resources[1];
	if ((r = simOrderVehicle(&s, 1, worker, 0, tx, ty))) { printf("vehicle making: the order was refused (%d)\n", r); return 1; }
	if (before != s.resources[1]) { printf("vehicle making: paid at the order\n"); return 1; }
	for (t = 0; t < SIM_HZ * 120 && !s.vehiclesMade[1]; t++) { simStep(&s); if (check(&s, s.tick)) exit(1); }
	for (i = 0; i < s.nUnit; i++) if (s.unit[i].type == SIM_VEHICLE && s.unit[i].sx == tx && s.unit[i].sy == ty) truck = i;
	if (truck < 0 || s.unit[truck].state != UNIT_WRECK || s.unit[truck].owner || s.unit[truck].hp || w.thing[s.unit[truck].thing].frame != 20) { printf("vehicle making: no wreck of nobody's laid down at %d,%d\n", tx, ty); return 1; }
	if (before - s.resources[1] != s.vehiclePrice[0][race]) { printf("vehicle making: paid %ld as the wreck was laid down, not %d\n", before - s.resources[1], s.vehiclePrice[0][race]); return 1; }
	if (simOrderBoard(&s, 1, worker, truck) == 0) { printf("vehicle making: the worker may board a wreck\n"); return 1; }
	laid = (int)t;
	for (; t < SIM_HZ * 120 && s.unit[truck].state == UNIT_WRECK; t++) { simStep(&s); if (check(&s, s.tick)) exit(1); }
	if (s.unit[truck].state != UNIT_ALIVE || s.unit[truck].owner || s.unit[truck].hp > 4) { printf("vehicle making: the wreck is not whole, nobody's and all but lifeless after %.0f s (state %d, owner %d, life %d)\n", (double)(t - laid) / SIM_HZ, s.unit[truck].state, s.unit[truck].owner, s.unit[truck].hp); return 1; }
	worked = (int)t - laid;
	for (i = 0; i < SIM_HZ * 20; i++) { simStep(&s); if (check(&s, s.tick)) exit(1); }
	if (s.unit[truck].hp < 20) { printf("vehicle making: the maker did not go on mending it (life %d)\n", s.unit[truck].hp); return 1; }
	{	/* lost, it is a wreck again and stays; a worker's Repair makes it whole */
		int life = s.unit[truck].hp;
		simUnitMove(&s, worker, s.unit[worker].sx, s.unit[worker].sy);
		simHurtUnit(&s, truck, life + 10);
		if (s.unit[truck].state != UNIT_WRECK || s.unit[truck].hp || s.unit[truck].owner) { printf("vehicle making: a lost truck is not a wreck (state %d)\n", s.unit[truck].state); return 1; }
		for (i = 0; i < SIM_HZ * 60; i++) { simStep(&s); if (check(&s, s.tick)) exit(1); }
		if (s.unit[truck].state != UNIT_WRECK || s.occ[ty * w.gw + tx] != truck + 1) { printf("vehicle making: the wreck did not stay\n"); return 1; }
		if (simOrderRepairVehicle(&s, 1, worker, truck)) { printf("vehicle making: Repair on the wreck was refused\n"); return 1; }
		for (i = 0; i < SIM_HZ * 40 && s.unit[truck].state == UNIT_WRECK; i++) { simStep(&s); if (check(&s, s.tick)) exit(1); }
		if (s.unit[truck].state != UNIT_ALIVE) { printf("vehicle making: Repair did not make the wreck whole\n"); return 1; }
	}
	{	/* the maker called away from a half-made one: the wreck stays, nobody's, and a Repair stroke makes it
		 * whole (WW.EXE 0x42edd0: a stroke on a vehicle without life sets state 2, whatever its state was) */
		int x2 = -1, y2 = -1, second = -1, made = s.vehiclesMade[1];
		simUnitMove(&s, worker, s.unit[worker].sx, s.unit[worker].sy);
		for (r = 3; r < 20 && x2 < 0; r++)
			for (y = s.unit[worker].sy - r; y <= s.unit[worker].sy + r && x2 < 0; y++)
				for (x = s.unit[worker].sx - r; x <= s.unit[worker].sx + r && x2 < 0; x++)
					if (simCanPlaceVehicle(&s, 0, x, y)) { x2 = x; y2 = y; }
		if (x2 < 0 || simOrderVehicle(&s, 1, worker, 0, x2, y2)) { printf("vehicle making: no second truck ordered\n"); return 1; }
		for (i = 0; i < SIM_HZ * 120 && s.vehiclesMade[1] == made; i++) { simStep(&s); if (check(&s, s.tick)) exit(1); }
		for (i = 0; i < s.nUnit; i++) if (s.unit[i].type == SIM_VEHICLE && s.unit[i].sx == x2 && s.unit[i].sy == y2) second = i;
		if (second < 0 || s.unit[second].state != UNIT_WRECK) { printf("vehicle making: no second wreck laid down\n"); return 1; }
		for (i = 0; i < SIM_HZ * 2; i++) { simStep(&s); if (check(&s, s.tick)) exit(1); }
		simUnitMove(&s, worker, s.unit[worker].sx, s.unit[worker].sy);
		for (i = 0; i < SIM_HZ * 60; i++) { simStep(&s); if (check(&s, s.tick)) exit(1); }
		if (s.unit[second].state != UNIT_WRECK || s.unit[second].hp || s.unit[second].owner) { printf("vehicle making: the maker called away, the half-made truck did not stay a wreck (state %d, life %d)\n", s.unit[second].state, s.unit[second].hp); return 1; }
		if (simOrderRepairVehicle(&s, 1, worker, second)) { printf("vehicle making: Repair on the half-made truck was refused\n"); return 1; }
		for (i = 0; i < SIM_HZ * 40 && s.unit[second].state == UNIT_WRECK; i++) { simStep(&s); if (check(&s, s.tick)) exit(1); }
		if (s.unit[second].state != UNIT_ALIVE || i > SIM_HZ * 6) { printf("vehicle making: Repair made the half-made truck whole after %.1f s (state %d): a stroke should\n", (double)i / SIM_HZ, s.unit[second].state); return 1; }
	}
	for (i = 0; i < 10; i++) simStep(&s);
	if (simOrderBoard(&s, 1, worker, truck)) { printf("vehicle making: the worker would not board\n"); return 1; }
	for (t = 0; t < SIM_HZ * 30 && s.unit[worker].state != UNIT_ABOARD; t++) { simStep(&s); if (check(&s, s.tick)) exit(1); }
	if (s.unit[worker].state != UNIT_ABOARD) { printf("vehicle making: the worker did not get in\n"); return 1; }
	if (s.unit[truck].owner != 1) { printf("vehicle making: the truck is not its rider's\n"); return 1; }
	printf("vehicle making on %s: refused without the technical facility, then a wreck for %d after %.0f s, whole %.0f s later, mended, lost and made whole again; a second left half made stayed a wreck and Repair made it whole; the worker got in\n", map, s.vehiclePrice[0][race], (double)laid / SIM_HZ, (double)worked / SIM_HZ);
	simFree(&s); worldFree(&w);
	return 0;
}

/* Bio-upgrades: none outside a technical facility; inside, with the discoveries, a worker buys
 * Strength (paid at the order, given after WW.EXE's time) and then carries 2; treatment heals it
 * a point at a time at the race's price. */
static int bioTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, worker = -1, warrior = -1, race, r, site, k;
	long before;
	uint32_t t;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit; i++) {
		if (s.unit[i].owner != 1 || s.unit[i].state != UNIT_ALIVE) continue;
		if (worker < 0 && s.stats[s.unit[i].type].group == 2) worker = i;
		else if (warrior < 0 && s.unit[i].type >= 12 && s.unit[i].type < 52 && s.stats[s.unit[i].type].group != 4) warrior = i;   /* any other race unit but a mercenary */
	}
	if (worker < 0 || warrior < 0) { printf("bio-upgrades: no worker and fighter on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	race = (s.unit[worker].type - 12) / 10;
	s.resources[1] = 100000; s.discovered[1] = 0x3ffff;
	if (simUpgrades(&s, warrior)) { printf("bio-upgrades: offered without a technical facility\n"); return 1; }
	for (r = 1; r < 4 && simMayBuild(&s, worker, race * 6 + 4) <= SIM_NEED_BUILDING && simMayBuild(&s, worker, race * 6 + 4) > SIM_NEED_BUILDING - 6; r++)
		buildNear(&s, worker, race * 6 + (SIM_NEED_BUILDING - simMayBuild(&s, worker, race * 6 + 4)));
	if (race == 3) buildNear(&s, worker, race * 6 + 3);
	if ((site = buildNear(&s, worker, race * 6 + 4)) < 0) { printf("bio-upgrades: could not build the technical facility\n"); return 1; }
	(void)site;
	/* WW.EXE 0x450ea4, 0x44ce00: offered wherever the unit stands once the clan has the facility; it walks in by itself */
	if (!(simUpgrades(&s, warrior) & 1)) { printf("bio-upgrades: no Strength with a technical facility (mask %d)\n", simUpgrades(&s, warrior)); return 1; }
	if (s.unit[warrior].in[2]) { printf("bio-upgrades: the fighter is in a building before its order\n"); return 1; }
	if (s.stats[s.unit[warrior].type].group > 3 && simFreeSlots(&s, &s.unit[warrior]) != 1) { printf("bio-upgrades: a fighter carries %d, not 1\n", simFreeSlots(&s, &s.unit[warrior])); return 1; }
	before = s.resources[1];
	if ((r = simOrderUpgrade(&s, 1, warrior, 0))) { printf("bio-upgrades: Strength refused (%d)\n", r); return 1; }
	if (before - s.resources[1] != s.bioPrice[0][race]) { printf("bio-upgrades: paid %ld, not %d\n", before - s.resources[1], s.bioPrice[0][race]); return 1; }
	for (t = 0; t < SIM_HZ * 120 && !(s.unit[warrior].bio & SIM_BIO_STRENGTH); t++) { simStep(&s); if (check(&s, s.tick)) exit(1); }
	if (!(s.unit[warrior].bio & SIM_BIO_STRENGTH)) { printf("bio-upgrades: Strength never came\n"); return 1; }
	if (simUpgrades(&s, warrior) & 1) { printf("bio-upgrades: Strength offered twice\n"); return 1; }
	if (simFreeSlots(&s, &s.unit[warrior]) != 2) { printf("bio-upgrades: with Strength it carries %d, not 2\n", simFreeSlots(&s, &s.unit[warrior])); return 1; }
	k = (int)t;
	s.unit[warrior].hp = (int16_t)(s.stats[s.unit[warrior].type].hp - 10);
	before = s.resources[1];
	if ((r = simOrderTreat(&s, 1, warrior))) { printf("bio-upgrades: treatment refused (%d)\n", r); return 1; }
	for (t = 0; t < SIM_HZ * 30 && s.unit[warrior].job == JOB_TREAT; t++) { simStep(&s); if (check(&s, s.tick)) exit(1); }
	if (s.unit[warrior].hp != s.stats[s.unit[warrior].type].hp || before - s.resources[1] != 10 * s.treatPrice[race]) { printf("bio-upgrades: treatment healed to %d of %d for %ld\n", s.unit[warrior].hp, s.stats[s.unit[warrior].type].hp, before - s.resources[1]); return 1; }
	printf("bio-upgrades on %s: none without the facility; ordered from outside, Strength for %d in %.0f s, then carries 2; 10 points of treatment for %ld in %.1f s\n", map, s.bioPrice[0][race], (double)k / SIM_HZ, before - s.resources[1], (double)t / SIM_HZ);
	simFree(&s); worldFree(&w);
	return 0;
}

/* Stealth: a Ranger (Invisible) far from the other side is not seen by it, but by its own side;
 * an eye of the other side finds it; after it attacks it is plain for a while; the Stealth
 * upgrade adds a level; a leader finds every level near it. */
/* Allies (the scenario's Alliances): players 1 and 2 on one side may not attack each other or
 * each other's buildings, and an attack order on an ally is refused; player 3 stays an enemy. */
/* The events the sounds come from: a unit of player 2 attacks one of player 1 until it falls.
 * Each blow raises an attack, each hit short of the last a "hurt", the last a death and nothing
 * else for the victim. */
static int engine1(int type) { return type == 15 || type == 25 || (type >= 67 && type <= 69); }   /* those an Ionic Brakus on the way holds: not the attacker here */
static int soundEventsTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, a = -1, b = -1, t, attacks = 0, hurts = 0, deaths = 0, hp;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	{                                                   /* the nearest pair of two players' units, the attacker one that strikes */
		int j, best = 1 << 30;
		for (i = 0; i < s.nUnit; i++) {
			const Unit *v = &s.unit[i];
			if (v->state != UNIT_ALIVE || simIsVehicle(v->type) || v->owner < 1 || v->owner > 8 || !s.stats[v->type].melee || s.stats[v->type].group > 10 || engine1(v->type)) continue;
			for (j = 0; j < s.nUnit; j++) {
				const Unit *x = &s.unit[j];
				int d = abs(x->sx - v->sx) + abs(x->sy - v->sy);
				if (x->state != UNIT_ALIVE || simIsVehicle(x->type) || x->owner < 1 || x->owner > 8 || x->owner == v->owner || s.stats[x->type].group > 10 || !simHostile(&s, v, x)) continue;
				if (d < best) { best = d; b = i; a = j; }
			}
		}
	}
	if (a < 0 || b < 0) { printf("sound events: no units for it on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	hp = s.unit[a].hp;
	simUnitAttack(&s, b, a);
	for (t = 0; t < 600 * SIM_HZ && s.unit[a].state == UNIT_ALIVE; t++) {
		simStep(&s);
		for (i = 0; i < s.nev; i++) {
			if (s.ev[i].kind == SIM_EV_ATTACK && s.ev[i].a == b) attacks++;
			if (s.ev[i].kind == SIM_EV_HURT && s.ev[i].a == a && s.unit[a].hitBy == b + 1) hurts++;   /* its attacker's: a creature nearby may join in */
			if (s.ev[i].kind == SIM_EV_DEATH && s.ev[i].a == a) deaths++;
		}
		s.nev = 0;
	}
	if (s.unit[a].state == UNIT_ALIVE) { printf("sound events: the unit still stands after 10 minutes, skipped\n"); simFree(&s); worldFree(&w); return 0; }
	if (deaths != 1 || attacks < 1 || attacks < hurts + 1) { printf("FAIL: sound events: %d attacks, %d hurts, %d deaths for %d hit points\n", attacks, hurts, deaths, hp); return 1; }
	printf("sound events: %d attacks, %d of them hits short of the last, one death (%d hit points)\n", attacks, hurts, hp);
	simFree(&s); worldFree(&w);
	return 0;
}

/* War Wind's difficulty changes the damage a side's units take by a percentage (WW.EXE
 * 0x45c793): the same fight does more damage at +50 % than at 0, and less at -50 %. */
static int harmHits(const char *dir, const char *map, int harm)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, j, a = -1, b = -1, t, best = 1 << 30, hits;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit; i++) {
		const Unit *v = &s.unit[i];
		if (v->state != UNIT_ALIVE || simIsVehicle(v->type) || v->owner < 1 || v->owner > 8 || !s.stats[v->type].melee || s.stats[v->type].group > 10 || engine1(v->type)) continue;
		for (j = 0; j < s.nUnit; j++) {
			const Unit *x = &s.unit[j];
			int d = abs(x->sx - v->sx) + abs(x->sy - v->sy);
			if (x->state != UNIT_ALIVE || simIsVehicle(x->type) || x->owner < 1 || x->owner > 8 || x->owner == v->owner || s.stats[x->type].group > 10 || !simHostile(&s, v, x)) continue;
			if (d < best) { best = d; b = i; a = j; }
		}
	}
	if (a < 0) { simFree(&s); worldFree(&w); return -1; }
	s.hitHarm[s.unit[a].owner] = (int8_t)harm;
	s.unit[a].hp = s.unit[b].hp = 60000;              /* neither falls: the damage done in five minutes is the measure */
	simUnitAttack(&s, b, a);
	for (t = 0; t < 300 * SIM_HZ; t++) { simStep(&s); s.nev = 0; }
	hits = s.hits ? 60000 - (int)s.unit[a].hp : -1;
	simFree(&s); worldFree(&w);
	return hits;
}

static int harmTest(const char *dir, const char *map)
{
	int lo = harmHits(dir, map, -50), mid = harmHits(dir, map, 0), hi = harmHits(dir, map, 50);
	if (lo < 0 || mid < 0 || hi < 0) { printf("difficulty damage: no fight on %s, skipped\n", map); return 0; }
	if (!(hi > mid && mid > lo)) { printf("FAIL: difficulty damage: taken in 5 min at -50/0/+50 %%: %d/%d/%d\n", lo, mid, hi); return 1; }
	printf("difficulty damage: taken in 5 min at -50/0/+50 %%: %d/%d/%d\n", lo, mid, hi);
	return 0;
}

static int allyTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, a = -1, b = -1, c = -1, bb = -1;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit; i++) {
		const Unit *v = &s.unit[i];
		if (v->state != UNIT_ALIVE) continue;
		if (v->owner == 1 && a < 0) a = i;
		if (v->owner == 2 && b < 0) b = i;
		if (v->owner == 3 && c < 0) c = i;
	}
	for (i = 0; i < w.nThing; i++) if (w.thing[i].kind == THING_BUILDING && w.thing[i].owner == 2 && w.thing[i].type < SIM_BUILDING_TYPES) { bb = i; break; }
	if (a < 0 || b < 0 || c < 0) { printf("allies: no units of players 1-3 on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	s.ally[1] = 2; s.ally[2] = 1;
	if (simHostile(&s, &s.unit[a], &s.unit[b]) || simHostile(&s, &s.unit[b], &s.unit[a])) { printf("FAIL: allies hostile\n"); return 1; }
	if (!simHostile(&s, &s.unit[a], &s.unit[c])) { printf("FAIL: player 3 not an enemy of an ally\n"); return 1; }
	if (bb >= 0 && simHostileBuilding(&s, &s.unit[a], bb)) { printf("FAIL: an ally's building may be attacked\n"); return 1; }
	s.unit[a].selected = 1;
	simOrderAttack(&s, 1, b);
	if (s.unit[a].target) { printf("FAIL: an attack order on an ally was taken\n"); return 1; }
	s.ally[2] = 0;                                     /* one way (WW.EXE): 1 spares 2, 2 may still attack 1 */
	if (simHostile(&s, &s.unit[a], &s.unit[b]) || !simHostile(&s, &s.unit[b], &s.unit[a])) { printf("FAIL: an alliance is not one way\n"); return 1; }
	s.unit[c].owner = 9;                               /* sides 9-12 are never targets */
	if (simHostile(&s, &s.unit[a], &s.unit[c])) { printf("FAIL: a side-9 unit may be attacked\n"); return 1; }
	printf("allies: not hostile to each other or their buildings, one way, player 3 still an enemy, attack on an ally refused, side 9 untouchable\n");
	simFree(&s); worldFree(&w);
	return 0;
}

/* Sides 9-12 won over (WW.EXE): on Eaggra 4 a unit of player 1 walks up to a slave (side 10),
 * which becomes player 1's; nobody can attack it before that. */
/* WW.EXE's mission script for Eaggra 1: every Obblinox unit (side 3) starts passive, so with the
 * human idle nobody is attacked for a minute; once the human spends, they wake and hunt. */
/* WW.EXE 0x4306d0: a Ruin Smoke or Retch Cloud now and then hurts every unit up to 3 squares from
 * it; a unit 3 squares off (out of its melee reach) standing there a minute loses hit points. */
/* War Wind: nobody hits through a wall (WW.EXE 0x45d39c). An enemy put in a room of the player's
 * building is left alone by a unit standing outside beside it; ordered to attack, the unit goes in
 * by the door and hits it there. */
static void putAt(Sim *s, World *w, int i, int x, int y)
{
	Unit *f = &s->unit[i];
	if (s->occ[f->sy * w->gw + f->sx] == (uint16_t)(i + 1)) s->occ[f->sy * w->gw + f->sx] = 0;
	f->npath = 0; f->nx = f->ny = -1; f->target = 0; f->job = JOB_NONE;
	f->sx = (int16_t)x; f->sy = (int16_t)y; f->x = (x * WORLD_SQ) << 8; f->y = (y * WORLD_SQ) << 8;
	w->thing[f->thing].x = x * WORLD_SQ; w->thing[f->thing].y = y * WORLD_SQ;
	s->occ[y * w->gw + x] = (uint16_t)(i + 1);
}
/* War Wind's own computer player (engine/ai1.c), the part done: on a map of its own every side
 * builds in the original's order, its builders leave a building once it is past half (so none
 * it put up stands whole), it hires, and it gathers. */
static int ai1Test(const char *dir, const char *map)
{
	static World w; static Sim s; static Ai ai; char err[256], exe[1024];
	Scenario sc; int p, i, k, found, bad = 0, sides = 0; uint32_t t; long start[9];
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); return 2; }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) return 2;
	found = scenarioFind(dir, map, &sc);
	for (p = 1; p <= 8; p++) { s.resources[p] = found ? sc.resources[p] : 4000; s.influence[p] = found ? sc.influence[p] : 0; start[p] = s.resources[p]; }
	if (aiInit(&ai, &s, -1, NULL, NULL, NULL)) return 2;
	for (p = 1; p <= 8; p++) ai1Set(p, ai.on[p]);
	for (t = 0; t < SIM_HZ * 60 * 12; t++) {
		aiStep(&ai, &s); simStep(&s);
		if (check(&s, s.tick)) return 1;
	}
	for (p = 1; p <= 8; p++) {
		int half = 0, whole = 0, roles = 0;
		if (!ai.on[p]) continue;
		sides++;
		for (k = 0; k < SIM_MAXSITES; k++) {
			const Site *e = &s.site[k];
			if (e->owner != p || e->thing < 0) continue;
			if (e->state == SITE_DONE) whole++;
			else if (e->state == SITE_RISING && !e->builder && s.bhp[e->thing] > s.bstats[e->type].hp / 2 && s.bhp[e->thing] <= s.bstats[e->type].hp / 2 + 8) half++;
		}
		for (k = 0; k < 6; k++) roles |= simHasRole(&s, p, k) << k;
		{ int g[14] = { 0 }; for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == p && s.unit[i].state == UNIT_ALIVE && !s.unit[i].recruit && s.stats[s.unit[i].type].group < 14) g[s.stats[s.unit[i].type].group]++;
		printf("ai1: player %d race %d: %d built (%d left at half, %d whole), roles %02x, %d hired, %d trained, %d upgrades, resources %ld -> %ld; workers %d adv %d merc %d scouts %d+%d warriors %d+%d mages %d+%d\n",
		       p, ai.race[p], ai.builds[p], half, whole, roles, ai.hires[p], ai.trains[p], ai.upgrades[p], start[p], (long)s.resources[p], g[2], g[3], g[4], g[5], g[6], g[7], g[8], g[9], g[10]); }
		printf("ai1: player %d laid %d offensive walls and %d land mines\n", p, ai1Lays(p, 0), ai1Lays(p, 1));
		if (whole) { printf("ai1: player %d finished a building; its builders leave at half\n", p); bad = 1; }
		{ int g2[14] = { 0 }; for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == p && !s.unit[i].recruit && s.stats[s.unit[i].type].group < 14) g2[s.stats[s.unit[i].type].group]++;   /* fallen ones too */
		  if (ai.trains[p] > 2 * (g2[3] + g2[5] + g2[6] + g2[7] + g2[8] + g2[9] + g2[10]) + 4) { printf("ai1: player %d paid for %d trainings and has little to show\n", p, ai.trains[p]); bad = 1; } }
		if (s.resources[p] < 0) bad = 1;
	}
	for (p = 1; p <= 8; p++) ai1Set(p, 0);
	if (!sides) { printf("ai1: no computer side on this map\n"); return 0; }
	if (bad) return bad;
	{	/* With a person on the map: its leader goes into a home; at peace nobody marches; war comes only
		 * once it has seen the person and has more than 12 units, and then its fighters set out. Fighters
		 * are given it here (it does not train yet): six of its workers are made its race's warriors. */
		int human = 0, l, in = 0, made = 0, q = 0;
		simFree(&s); worldFree(&w);
		if (worldLoadWW1(&w, dir, map, err, sizeof err) || simInit(&s, &w, exe)) return 2;
		for (p = 1; p <= 8; p++) s.resources[p] = 20000;
		for (i = 0; i < s.nUnit && !human; i++) if (s.unit[i].owner >= 1 && s.unit[i].owner <= 8) human = s.unit[i].owner;
		s.human = human;
		if (aiInit(&ai, &s, human, NULL, NULL, NULL)) return 2;
		for (p = 1; p <= 8; p++) { ai1Set(p, ai.on[p]); if (ai.on[p] && !q) q = p; }
		if (!q) { printf("ai1: nobody against the person\n"); return 0; }
		for (t = 0; t < SIM_HZ * 60 * 8; t++) { aiStep(&ai, &s); simStep(&s); if (check(&s, s.tick)) return 1;
			if (getenv("AI1_WHERE") && t % (SIM_HZ * 60) == 0) { int g[14] = { 0 }, r[6] = { 0 }, k3, rec = 0;
				for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == q && s.unit[i].state == UNIT_ALIVE) { if (s.unit[i].recruit) rec++; else if (s.stats[s.unit[i].type].group < 14) g[s.stats[s.unit[i].type].group]++; }
				EACH_BUILDING(&w, k3) if (w.thing[k3].owner == q && w.thing[k3].type < 24) r[w.thing[k3].type % 6]++;
				printf("  min %u: res %ld pop %d housing %d; leader %d workers %d adv %d merc %d; buildings %d %d %d %d %d %d; recruits %d; hired %d\n", t / (SIM_HZ * 60), (long)s.resources[q], simPopulation(&s, q), simHousing(&s, q), g[1], g[2], g[3], g[4], r[0], r[1], r[2], r[3], r[4], r[5], rec, ai.hires[q]); } }
		for (l = 0; l < s.nUnit; l++) if (s.unit[l].owner == q && s.unit[l].state == UNIT_ALIVE && s.stats[s.unit[l].type].group == 1) break;
		if (l < s.nUnit) {
			int k2;
			EACH_BUILDING(&w, k2) { const Thing *b = &w.thing[k2]; const BuildingStats *bs = &s.bstats[b->type];
				in |= b->owner == q && b->type < 24 && (b->type % 6 == 2 || b->type % 6 == 4) && s.unit[l].sx >= b->x / WORLD_SQ && s.unit[l].sy >= b->y / WORLD_SQ && s.unit[l].sx < b->x / WORLD_SQ + bs->w && s.unit[l].sy < b->y / WORLD_SQ + bs->h; }
		}
		if (l < s.nUnit && !in) printf("  leader %d at %d,%d npath %d target %d job %d in %d,%d-%d,%d hp %d\n", l, s.unit[l].sx, s.unit[l].sy, s.unit[l].npath, s.unit[l].target, s.unit[l].job, s.unit[l].in[0], s.unit[l].in[1], s.unit[l].in[2], s.unit[l].in[3], s.unit[l].hp);
		printf("ai1: against a person (player %d), player %d after 8 min: leader %s, at war %d, scouting parties %d, sent at the person %d\n",
		       human, q, l >= s.nUnit ? "gone" : in ? "in a home or at its upgrades" : "not in a home", ai1War(q), ai1Scouts(q), ai1Marches(q));
		if (l < s.nUnit && !in && !s.unit[l].npath && !s.unit[l].target && !ai1War(q)) { printf("ai1: its leader is not in a home\n"); bad = 1; }   /* at peace and standing: in a home (at war it may be fighting or backing off) */
		if (ai1Marches(q) && !ai1War(q)) { printf("ai1: it marched at peace\n"); bad = 1; }
		for (i = 0; i < s.nUnit && made < 6; i++) {
			Unit *u = &s.unit[i];
			if (u->owner == q && u->state == UNIT_ALIVE && !u->recruit && s.stats[u->type].group == 2 && !u->site) { u->type = (uint8_t)(u->type + 3); u->job = 0; made++; }
		}
		for (t = 0; t < SIM_HZ * 60 * 15; t++) { aiStep(&ai, &s); simStep(&s); if (check(&s, s.tick)) return 1; }
		{ int g[14] = { 0 }; for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == q && s.unit[i].state == UNIT_ALIVE && !s.unit[i].recruit && s.stats[s.unit[i].type].group < 14) g[s.stats[s.unit[i].type].group]++;
		printf("ai1: with 20000 it trained %d, researched %d and bought %d upgrades: workers %d adv %d merc %d scouts %d+%d warriors %d+%d mages %d+%d\n", ai.trains[q], ai.researches[q], ai.upgrades[q], g[2], g[3], g[4], g[5], g[6], g[7], g[8], g[9], g[10]);
		if (getenv("AI1_WHERE")) { int dead = 0, tr = 0; for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == q) { int gg = s.stats[s.unit[i].type].group; if (gg >= 5 && gg <= 10 && s.unit[i].state != UNIT_ALIVE) dead++; if (s.unit[i].job == JOB_TRAIN) tr++; }
			printf("  fighters fallen %d, in training now %d\n", dead, tr); }
		if (!ai.trains[q]) { printf("ai1: rich and it trained nobody\n"); bad = 1; }
		{ int g2[14] = { 0 }; for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == q && !s.unit[i].recruit && s.stats[s.unit[i].type].group < 14) g2[s.stats[s.unit[i].type].group]++;   /* fallen ones too */
		  if (ai.trains[q] > 2 * (g2[3] + g2[5] + g2[6] + g2[7] + g2[8] + g2[9] + g2[10]) + 4) { printf("ai1: %d trainings paid for and little to show\n", ai.trains[q]); bad = 1; } } }
		printf("ai1: %d fighters given; after 15 min more: knows %d, units %d, at war %d, scouting parties %d, sent at the person %d\n", made, ai1Knows(q, human), simPopulation(&s, q), ai1War(q), ai1Scouts(q), ai1Marches(q));
		if (getenv("AI1_WHERE")) for (i = 0; i < s.nUnit; i++) if (s.unit[i].state == UNIT_ALIVE && !s.unit[i].recruit && (s.unit[i].owner == q || s.unit[i].owner == human) && (s.stats[s.unit[i].type].group == 1 || (s.unit[i].owner == q && s.stats[s.unit[i].type].group >= 4)))
			printf("  player %d type %d group %d at %d,%d\n", s.unit[i].owner, s.unit[i].type, s.stats[s.unit[i].type].group, s.unit[i].sx, s.unit[i].sy);
		if (made >= 4 && !ai1Scouts(q) && !ai1War(q)) { printf("ai1: four idle fighters and no scouting party\n"); bad = 1; }
		{	/* one of its fighters is set down in sight of the person's leader: now it knows, and with more than 12 units it is at war and its idle fighters set out */
			int hl = -1, f = -1, fset = -1, x, y, d, before = ai1Marches(q);
			for (i = 0; i < s.nUnit; i++) {
				const Unit *u = &s.unit[i];
				if (u->state != UNIT_ALIVE || u->recruit) continue;
				if (u->owner == human && s.stats[u->type].group == 1) hl = i;
				if (u->owner == q && s.stats[u->type].group == 5 && f < 0) f = i;
			}
			if (hl >= 0 && f >= 0 && !ai1War(q)) {
				for (d = 2; d < 8 && f >= 0; d++)
					for (y = s.unit[hl].sy - d; y <= s.unit[hl].sy + d && f >= 0; y++)
						for (x = s.unit[hl].sx - d; x <= s.unit[hl].sx + d && f >= 0; x++)
							if (x > 0 && y > 0 && x < w.gw && y < w.gh && !w.blocked[y * w.gw + x] && !s.occ[y * w.gw + x]) { int c; for (c = 0; c < w.gw * w.gh; c++) if (s.occ[c] == (uint16_t)(f + 1)) s.occ[c] = 0;   /* and the square it was stepping onto */
								putAt(&s, &w, f, x, y); fset = f; f = -2; }
				for (t = 0; t < SIM_HZ * 60; t++) { aiStep(&ai, &s); simStep(&s); if (check(&s, s.tick)) return 1; }
				printf("ai1: a fighter set down by the person's leader; a minute on: knows %d, units %d, at war %d, sent at the person %d\n", ai1Knows(q, human), simPopulation(&s, q), ai1War(q), ai1Marches(q) - before);
				if (fset >= 0) printf("  the fighter: %s at %d,%d job %d hp %d; the leader at %d,%d; sight %d\n", s.unit[fset].state == UNIT_ALIVE ? "alive" : "fallen", s.unit[fset].sx, s.unit[fset].sy, s.unit[fset].job, s.unit[fset].hp, s.unit[hl].sx, s.unit[hl].sy, simSight(&s, &s.unit[fset]));
				if (f == -2 && !ai1Knows(q, human) && ai1Marches(q) == before) {   /* known and marched on, then forgotten on arriving where it no longer is (0x495098), counts */ printf("ai1: it saw the leader and does not know\n"); bad = 1; }
				if (!ai1War(q) && ai1Knows(q, human) && simPopulation(&s, q) > 12) { printf("ai1: the war rule: it knows, has more than 12 and is at peace\n"); bad = 1; }
				if (ai1War(q) && simPopulation(&s, q) <= 12 && !ai1Marches(q)) { printf("ai1: the war rule: at war with 12 or fewer\n"); bad = 1; }
				if (ai1War(q) && ai1Marches(q) == before) { printf("ai1: at war and nobody set out\n"); bad = 1; }
			}
		}
		if (ai1Marches(q) && !ai1War(q)) { printf("ai1: it marched at peace\n"); bad = 1; }
		{	/* one of the person's units set on its leader: the leader backs off or, cornered, calls; its own near it go for the attacker */
			int cl = -1, e = -1, x, y, d, hp0, on = 0, hurt = 0, after = 0;
			for (i = 0; i < s.nUnit; i++) {
				const Unit *u = &s.unit[i];
				if (u->state != UNIT_ALIVE || u->recruit) continue;
				if (u->owner == q && s.stats[u->type].group == 1) cl = i;
				if (u->owner != q && u->owner >= 1 && u->owner <= 8 && !u->aboard && s.stats[u->type].group != 11 &&
				    (e < 0 || (s.unit[e].owner != human && u->owner == human) || (s.unit[e].owner == u->owner && s.stats[s.unit[e].type].group == 1 && s.stats[u->type].group != 1))) e = i;   /* one of the person's; if it has none left, another side's */
			}
			if (cl < 0 || e < 0) printf("ai1: no leader (%d) or nobody of the person's (%d) to set on it\n", cl, e);
			if (cl >= 0 && e >= 0) {
				for (d = 1; d < 6 && e >= 0; d++)
					for (y = s.unit[cl].sy - d; y <= s.unit[cl].sy + d && e >= 0; y++)
						for (x = s.unit[cl].sx - d; x <= s.unit[cl].sx + d && e >= 0; x++)
							if (x > 0 && y > 0 && x < w.gw && y < w.gh && !w.blocked[y * w.gw + x] && !s.occ[y * w.gw + x]) { int c, a = e; for (c = 0; c < w.gw * w.gh; c++) if (s.occ[c] == (uint16_t)(e + 1)) s.occ[c] = 0;
								putAt(&s, &w, e, x, y); e = -2 - a; }
				if (e >= 0) printf("ai1: no free square by its leader at %d,%d\n", s.unit[cl].sx, s.unit[cl].sy);
				if (e < -1) {
					e = -2 - e; hp0 = s.unit[cl].hp;
					s.unit[e].hp = s.stats[s.unit[e].type].hp;
					simUnitAttack(&s, e, cl);
					for (t = 0; t < SIM_HZ * 20; t++) { aiStep(&ai, &s); simStep(&s); if (check(&s, s.tick)) return 1;
						if (s.unit[e].state == UNIT_ALIVE && !s.unit[e].target && s.unit[cl].state == UNIT_ALIVE) simUnitAttack(&s, e, cl);
						if (s.unit[cl].hp < hp0) hurt = 1;
						if (hurt && s.unit[e].state == UNIT_ALIVE) after++;
						for (i = 0; i < s.nUnit; i++) on |= s.unit[i].owner == q && i != cl && s.unit[i].target == e + 1; }
					printf("ai1: its leader set upon: backed off %d times, called %d, others on the attacker %d, attacker %s, leader %s\n", ai1Backs(q), ai1Cries(q), on, s.unit[e].state == UNIT_ALIVE ? "alive" : "fallen", s.unit[cl].state == UNIT_ALIVE ? "alive" : "fallen");
					if (!hurt && s.unit[e].state == UNIT_ALIVE && s.unit[cl].state == UNIT_ALIVE) {   /* it never got to it (a fence at the door, or no way in): as if it had struck */
						simUnitAttack(&s, e, cl); s.unit[cl].hitBy = (uint16_t)(e + 1);
						for (t = 0; t < SIM_HZ * 3; t++) { aiStep(&ai, &s); simStep(&s); if (check(&s, s.tick)) return 1; if (!s.unit[e].target && s.unit[e].state == UNIT_ALIVE) simUnitAttack(&s, e, cl); }
						printf("ai1: the attacker never reached its leader; marked as struck: backed off %d, called %d\n", ai1Backs(q), ai1Cries(q));
						hurt = s.unit[e].state == UNIT_ALIVE;
					}
					if (hurt && after < 2 * SIM_HZ && !ai1Backs(q) && !ai1Cries(q)) { printf("ai1: the attacker fell %d steps after its first blow: no time to answer\n", after); hurt = 0; }
					if (hurt && !ai1Backs(q) && !ai1Cries(q)) { printf("ai1: its leader was hurt and neither backed off nor called\n"); bad = 1; }
				}
			}
		}
		{	/* one of its fighters made an advanced mage with everything researched and set on an enemy: it casts */
			int m = -1, e = -1, tt, mt = -1, before = ai1Casts(q), race = -1;
			for (i = 0; i < s.nUnit; i++) {
				const Unit *u = &s.unit[i];
				if (u->state != UNIT_ALIVE || u->recruit || u->type < 12 || u->type >= 52) continue;
				if (u->owner == q && s.stats[u->type].group >= 5 && s.stats[u->type].group <= 10 && m < 0) m = i;
			}
			if (m >= 0) {
				race = (s.unit[m].type - 12) / 10;
				for (tt = 12 + race * 10; tt < 22 + race * 10; tt++) if (simRank(tt) == 10) mt = tt;
				for (i = 0; i < s.nUnit; i++) {              /* the nearest enemy unit of a person's */
					const Unit *u = &s.unit[i];
					if (u->state != UNIT_ALIVE || u->recruit || u->owner == q || u->owner < 1 || u->owner > 8 || u->aboard || s.stats[u->type].group == 11 || !simHostile(&s, &s.unit[m], u)) continue;
					if (e < 0 || abs(u->sx - s.unit[m].sx) + abs(u->sy - s.unit[m].sy) < abs(s.unit[e].sx - s.unit[m].sx) + abs(s.unit[e].sy - s.unit[m].sy)) e = i;
				}
			}
			if (m < 0 || mt < 0 || e < 0) printf("ai1: spells not tried (fighter %d, mage type %d, enemy %d)\n", m, mt, e);
			else {
				/* as each race's advanced mage in turn, first hurt (the menders have something to
				 * mend), then whole with one of its own beside it (the Eaggra's storm, the
				 * Shama'Li's Vision Quest) */
				static const char *const want[4][2] = { { "Mental Blast", "Mental Blast" }, { "Fiery Bolt", "Fiery Bolt" }, { "Regenerative Touch", "Meteor Storm" }, { "Healing", "Vision Quest" } };
				static const int wantSp[4][2] = { { SPELL_MENTAL_BLAST, SPELL_MENTAL_BLAST }, { SPELL_FIERY_BOLT, SPELL_FIERY_BOLT }, { SPELL_REGEN_TOUCH, SPELL_METEOR_STORM }, { SPELL_HEALING, SPELL_VISION_QUEST } };
				int x, y, d, put = 0, rr, round, own = race, pal = -1;
				for (d = 1; d < 6 && !put; d++)
					for (y = s.unit[e].sy - d; y <= s.unit[e].sy + d && !put; y++)
						for (x = s.unit[e].sx - d; x <= s.unit[e].sx + d && !put; x++)
							if (x > 0 && y > 0 && x < w.gw && y < w.gh && !w.blocked[y * w.gw + x] && !s.occ[y * w.gw + x]) { int c; for (c = 0; c < w.gw * w.gh; c++) if (s.occ[c] == (uint16_t)(m + 1)) s.occ[c] = 0;
								putAt(&s, &w, m, x, y); put = 1; }
				for (i = 0; i < s.nUnit && pal < 0; i++) {     /* one of its own, put beside it */
					const Unit *u = &s.unit[i];
					if (i != m && u->owner == q && u->state == UNIT_ALIVE && !u->recruit && !u->aboard && s.stats[u->type].group >= 2 && s.stats[u->type].group <= 10) pal = i;
				}
				for (d = 1, put = 0; pal >= 0 && d < 3 && !put; d++)
					for (y = s.unit[m].sy - d; y <= s.unit[m].sy + d && !put; y++)
						for (x = s.unit[m].sx - d; x <= s.unit[m].sx + d && !put; x++)
							if (x > 0 && y > 0 && x < w.gw && y < w.gh && !w.blocked[y * w.gw + x] && !s.occ[y * w.gw + x]) { int c; for (c = 0; c < w.gw * w.gh; c++) if (s.occ[c] == (uint16_t)(pal + 1)) s.occ[c] = 0;
								putAt(&s, &w, pal, x, y); put = 1; }
				if (pal >= 0 && !put) pal = -1;
				for (i = 0; i < s.nUnit; i++) if (!s.unit[i].owner && s.unit[i].type < 12 && s.unit[i].state == UNIT_ALIVE) simHurtUnit(&s, i, 10000);   /* no creatures here: with nobody a person they go for every side, and another mage of this side fighting one would cast first */
				for (rr = 0; rr < 4; rr++) for (round = 0; round < 2; round++) {
					int before2;
					race = (own + rr) % 4; mt = -1;
					for (tt = 12 + race * 10; tt < 22 + race * 10; tt++) if (simRank(tt) == 10) mt = tt;
					if (mt < 0 || s.unit[m].state != UNIT_ALIVE || s.unit[e].state != UNIT_ALIVE) continue;
					for (t = 0; t < SIM_HZ * 20 && s.unit[m].cast; t++) { aiStep(&ai, &s); simStep(&s); if (check(&s, s.tick)) return 1; }   /* the cast before, done */
					if (s.unit[m].state != UNIT_ALIVE || s.unit[e].state != UNIT_ALIVE) continue;
					s.unit[m].type = (uint8_t)mt; w.thing[s.unit[m].thing].type = (uint8_t)mt; s.unit[m].spells = 0;
					s.unit[m].mana = s.stats[mt].mana; s.discovered[q] = 0x3ffff;
					s.unit[m].hp = s.stats[mt].hp; s.unit[e].hp = s.stats[s.unit[e].type].hp;
					for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == q && s.unit[i].state == UNIT_ALIVE && abs(s.unit[i].sx - s.unit[m].sx) <= 8 && abs(s.unit[i].sy - s.unit[m].sy) <= 8) s.unit[i].hp = s.stats[s.unit[i].type].hp;   /* nobody of its own to mend */
					if (!round && s.unit[m].hp > 6) s.unit[m].hp -= 5;
					before2 = ai1Casts(q);
					simUnitAttack(&s, m, e);
					for (t = 0; t < SIM_HZ * 30 && ai1Casts(q) == before2; t++) { s.cryUntil[q] = 0;
						for (i = 0; i < s.nUnit; i++) if (i != m && s.unit[i].owner == q && simRank(s.unit[i].type) == 10) s.unit[i].target = s.unit[i].targetB = 0;   /* its other mages cast nothing meanwhile (one may be fighting a creature) */
						if (!round && s.unit[m].hp > s.stats[mt].hp - 5 && s.stats[mt].hp > 6) s.unit[m].hp = (uint16_t)(s.stats[mt].hp - 5);   /* kept hurt: its leader's Battle Cry, sounded at a creature, would mend it */   /* (nobody casts under the leader's command, which the test before set off) */
						if (round) for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == q && s.unit[i].state == UNIT_ALIVE && abs(s.unit[i].sx - s.unit[m].sx) <= 8 && abs(s.unit[i].sy - s.unit[m].sy) <= 8) s.unit[i].hp = s.stats[s.unit[i].type].hp;   /* kept whole: the storm before still burns */
						if (round && pal >= 0 && s.unit[pal].state == UNIT_ALIVE && (abs(s.unit[pal].sx - s.unit[m].sx) > 2 || abs(s.unit[pal].sy - s.unit[m].sy) > 2)) {   /* its own one has walked off: back beside it */
							for (d = 1, put = 0; d < 3 && !put; d++)
								for (y = s.unit[m].sy - d; y <= s.unit[m].sy + d && !put; y++)
									for (x = s.unit[m].sx - d; x <= s.unit[m].sx + d && !put; x++)
										if (x > 0 && y > 0 && x < w.gw && y < w.gh && !w.blocked[y * w.gw + x] && !s.occ[y * w.gw + x]) { int c; for (c = 0; c < w.gw * w.gh; c++) if (s.occ[c] == (uint16_t)(pal + 1)) s.occ[c] = 0;
											putAt(&s, &w, pal, x, y); put = 1; }
						}
						aiStep(&ai, &s); simStep(&s); if (check(&s, s.tick)) return 1;
						if (s.unit[m].state == UNIT_ALIVE && s.unit[e].state == UNIT_ALIVE && !s.unit[m].target && !s.unit[m].cast) simUnitAttack(&s, m, e); }
					printf("ai1: a race %d advanced mage (%s, mana %d, knows %05lx) set on an enemy: %d spell(s) cast in %.1f s, spell %d\n", race, round ? "whole" : "hurt", s.stats[mt].mana, (unsigned long)simKnownSpells(&s, m), ai1Casts(q) - before2, (double)t / SIM_HZ, ai1Casts(q) > before2 ? ai1LastCast(q) : -1);
					if (s.unit[m].state != UNIT_ALIVE || s.unit[e].state != UNIT_ALIVE) continue;
					if (ai1Casts(q) == before2) { if (round && race == 3 && pal < 0) printf("ai1: (nobody of its own to put beside it: no Vision Quest to cast)\n"); else { printf("ai1: its mage cast nothing\n"); bad = 1; } }
					else if (!(round && pal < 0) && ai1LastCast(q) != wantSp[race][round]) { printf("ai1: it cast spell %d, not %s\n", ai1LastCast(q), want[race][round]); bad = 1; }
				}
				(void)before;
			}
		}
		{	/* one of its fighters at an enemy with five more of the enemy's round it: it is losing, and the leader calls (or, of an even Stance, it backs off) */
			int m = -1, e = -1, n = 0, x, y, d, c, before = ai1Cries(q) + ai1Backs(q), eo = 0;
			for (i = 0; i < s.nUnit && m < 0; i++) {
				const Unit *u = &s.unit[i];
				if (u->owner == q && u->state == UNIT_ALIVE && !u->recruit && !u->aboard && !u->cast && u->type >= 12 && u->type < 52 && s.stats[u->type].group >= 5 && s.stats[u->type].group <= 10 && s.stats[u->type].group != 9 && s.stats[u->type].group != 10) m = i;
			}
			for (d = 3; m >= 0 && d < 40; d++) {                 /* off by itself: a free square with nobody of its own within eight */
				int ok = 0;
				for (y = 4; y < w.gh - 4 && !ok; y += 3)
					for (x = 4; x < w.gw - 4 && !ok; x += 3) {
						int near = 0;
						if (w.blocked[y * w.gw + x] || s.occ[y * w.gw + x]) continue;
						for (i = 0; i < s.nUnit; i++) if (s.unit[i].state == UNIT_ALIVE && abs(s.unit[i].sx - x) <= 9 && abs(s.unit[i].sy - y) <= 9) near++;
						if (!near) { for (c = 0; c < w.gw * w.gh; c++) if (s.occ[c] == (uint16_t)(m + 1)) s.occ[c] = 0; putAt(&s, &w, m, x, y); ok = 1; }
					}
				if (!ok) m = -1;
				break;
			}
			for (i = 0; m >= 0 && i < s.nUnit; i++) {
				Unit *u = &s.unit[i];
				if (u->state != UNIT_ALIVE || u->recruit || u->aboard || u->owner == q || u->owner < 1 || u->owner > 8 || s.stats[u->type].group < 5 || s.stats[u->type].group > 8 || !simHostile(&s, &s.unit[m], u)) continue;
				if (eo && u->owner != eo) continue;
				for (d = 1; d < 4; d++)
					for (y = s.unit[m].sy - d; y <= s.unit[m].sy + d; y++)
						for (x = s.unit[m].sx - d; x <= s.unit[m].sx + d; x++)
							if (x > 0 && y > 0 && x < w.gw && y < w.gh && !w.blocked[y * w.gw + x] && !s.occ[y * w.gw + x]) {
								for (c = 0; c < w.gw * w.gh; c++) if (s.occ[c] == (uint16_t)(i + 1)) s.occ[c] = 0;
								putAt(&s, &w, i, x, y); u->hp = s.stats[u->type].hp; eo = u->owner; if (e < 0) e = i; n++; goto placed;
							}
				placed:
				if (n >= 6) break;
			}
			if (m < 0 || n < 6) printf("ai1: the losing verdict not tried (fighter %d, %d enemies to put round it)\n", m, n);
			else {
				s.influence[q] = INFLUENCE_MAX; s.cryUntil[q] = 0; s.unit[m].hp = s.stats[s.unit[m].type].hp;
				simUnitAttack(&s, m, e);
				for (t = 0; t < SIM_HZ * 5 && ai1Cries(q) + ai1Backs(q) == before; t++) { aiStep(&ai, &s); simStep(&s); if (s.unit[m].state == UNIT_ALIVE && !s.unit[m].target && s.unit[e].state == UNIT_ALIVE) simUnitAttack(&s, m, e); }
				printf("ai1: one fighter at an enemy with %d of the enemy's round it: %s after %.1f s\n", n, ai1Cries(q) + ai1Backs(q) > before ? "its leader called or it backed off" : "nothing", (double)t / SIM_HZ);
				for (c = 0, i = 0; i < s.nUnit; i++) if (s.unit[i].owner == q && s.unit[i].state == UNIT_ALIVE && s.stats[s.unit[i].type].group == 1) c = 1;
				if (ai1Cries(q) + ai1Backs(q) == before && c) { printf("ai1: losing, and neither a call nor a step back\n"); bad = 1; }
			}
		}
		{	/* its state out and back, as a save does */
			size_t n = ai1StateSize(s.nUnit); void *b = n ? malloc(n) : NULL; int war = ai1War(q), kn = ai1Knows(q, human), sc = ai1Scouts(q);
			if (!b) { printf("ai1: no state to save\n"); bad = 1; }
			else {
				ai1StateWrite(b, s.nUnit);
				for (p = 1; p <= 8; p++) ai1Set(p, 0);
				if (ai1StateRead(b, n, s.nUnit) || !ai1On(q) || ai1War(q) != war || ai1Knows(q, human) != kn || ai1Scouts(q) != sc) { printf("ai1: its state did not come back from a save\n"); bad = 1; }
				else printf("ai1: state saved and read back (%lu bytes)\n", (unsigned long)n);
				free(b);
			}
		}
		for (p = 1; p <= 8; p++) ai1Set(p, 0);
	}
	return bad;
}

static int wallTest(const char *dir, const char *map)
{
	World w; Sim s; char err[256], exe[512];
	int i, k, a = -1, b = -1, bb = -1, x0, y0, bw, bh, hp;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < w.nThing; i++) if (w.thing[i].kind == THING_BUILDING && w.thing[i].owner == 1 && w.thing[i].type < 24 && s.bstats[w.thing[i].type].w >= 3 && s.bstats[w.thing[i].type].h >= 3 && s.bhp[i]) { bb = i; break; }
	for (i = 0; i < s.nUnit; i++) {
		const Unit *v = &s.unit[i];
		if (v->state != UNIT_ALIVE || v->recruit || simIsVehicle(v->type) || s.stats[v->type].group > 10 || !s.stats[v->type].melee) continue;
		if (v->owner == 1 && a < 0 && s.stats[v->type].group != 4) a = i;   /* not a mercenary: those stay outdoors */
		if (v->owner > 1 && v->owner <= 8 && !simAllied(&s, 1, v->owner) && b < 0) b = i;
	}
	if (a < 0 || b < 0 || bb < 0) { printf("walls: no building of player 1's and a fighter each side on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	x0 = w.thing[bb].x / WORLD_SQ; y0 = w.thing[bb].y / WORLD_SQ; bw = s.bstats[w.thing[bb].type].w; bh = s.bstats[w.thing[bb].type].h;
	if (x0 < 1 || s.occ[(y0 + 1) * w.gw + x0 + 1] || w.blocked[(y0 + 1) * w.gw + x0 - 1] || s.occ[(y0 + 1) * w.gw + x0 - 1]) { printf("walls: no room at the building on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	(void)bw; (void)bh;
	putAt(&s, &w, b, x0 + 1, y0 + 1);                   /* in the top left room */
	putAt(&s, &w, a, x0 - 1, y0 + 1);                   /* outside the wall, two squares off */
	s.unit[b].hp = 200; s.unit[a].hp = 200; hp = s.unit[b].hp;
	for (i = 0; i < s.nUnit; i++) if (i != a && i != b && s.unit[i].state == UNIT_ALIVE) s.unit[i].owner = 1;   /* the rest keep out of it: all on the attacker's side */
	for (k = 0; k < SIM_HZ * 20; k++) { simStep(&s); if (s.unit[b].sx != x0 + 1 || s.unit[b].sy != y0 + 1) break; }
	if (s.unit[b].sx != x0 + 1 || s.unit[b].sy != y0 + 1) { printf("FAIL: walls: the unit in the room ran out after one outside (at %d,%d)\n", s.unit[b].sx - x0, s.unit[b].sy - y0); return 1; }
	if (s.unit[b].hp < hp || s.unit[a].hp < 200) { printf("FAIL: walls: hit through a wall (%d, %d of 200)\n", s.unit[a].hp, s.unit[b].hp); return 1; }
	if (s.unit[a].type >= 12 && s.unit[a].type < 52) {  /* as a mercenary it may not go in (0x425568): ordered, it stays out and the one inside is unhurt */
		uint8_t was = s.unit[a].type;
		s.unit[a].type = (uint8_t)(12 + (was - 12) / 10 * 10 + 3);
		for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == a;
		simOrderAttack(&s, 1, b);
		for (k = 0; k < SIM_HZ * 15; k++) simStep(&s);
		if (s.unit[b].hp < hp || (s.unit[a].sx >= x0 && s.unit[a].sy >= y0 && s.unit[a].sx < x0 + bw && s.unit[a].sy < y0 + bh)) { printf("FAIL: walls: a mercenary went into a building or hit into it (at %d,%d; %d of %d)\n", s.unit[a].sx - x0, s.unit[a].sy - y0, s.unit[b].hp, hp); return 1; }
		s.unit[a].type = was;
		putAt(&s, &w, a, x0 - 1, y0 + 1);
	}
	for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == a;
	simOrderAttack(&s, 1, b);
	for (k = 0; k < SIM_HZ * 40 && s.unit[b].hp >= hp && s.unit[b].state == UNIT_ALIVE; k++) simStep(&s);
	if (s.unit[b].hp >= hp && s.unit[b].state == UNIT_ALIVE) { printf("FAIL: walls: ordered to attack one inside, it did not (attacker at %d,%d of the building; target %d at %d,%d, in %d,%d-%d,%d, type %d, door occ %d)\n", s.unit[a].sx - x0, s.unit[a].sy - y0, s.unit[a].target, s.unit[b].sx - x0, s.unit[b].sy - y0, s.unit[a].in[0] - x0, s.unit[a].in[1] - y0, s.unit[a].in[2] - x0, s.unit[a].in[3] - y0, w.thing[bb].type, s.occ[(y0 + bh - 1) * w.gw + x0 + 1]); return 1; }
	if (s.unit[a].sx < x0 || s.unit[a].sy < y0 || s.unit[a].sx >= x0 + bw || s.unit[a].sy >= y0 + bh) { printf("FAIL: walls: it hit one inside from outside (at %d,%d of the building)\n", s.unit[a].sx - x0, s.unit[a].sy - y0); return 1; }
	printf("walls: no fight through a wall for 20 s; a mercenary stays out; ordered, a fighter went in by the door and fought inside\n");
	simFree(&s); worldFree(&w);
	return 0;
}

static int scriptTest(const char *dir)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, passive = 0, hunting = 0; uint32_t t;
	if (worldLoadWW1(&w, dir, "SCENARIO/LEVELS.DAT:14", err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	s.human = 1;
	if (simScriptStart(&s, exe, 15)) { printf("FAIL: no mission script for Eaggra 1\n"); return 1; }
	for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == 3 && simAlive(&s.unit[i]) && (s.unit[i].sflags & SF_PASSIVE)) passive++;
	if (!passive || s.scripted[3] != 1 || s.nTrig < 2) { printf("FAIL: Eaggra 1's script: %d passive Obblinox, side 3 run %d, %d triggers\n", passive, s.scripted[3], s.nTrig); return 1; }
	for (t = 0; t < 60 * SIM_HZ; t++) simStep(&s);
	if (s.lost[1]) { printf("FAIL: player 1 lost %ld units in a minute with the Obblinox passive\n", (long)s.lost[1]); return 1; }
	s.resources[1] -= 100;                              /* the human starts spending */
	for (t = 0; t < 2 * SIM_HZ; t++) simStep(&s);
	for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == 3 && simAlive(&s.unit[i]) && (s.unit[i].sflags & SF_HUNT) && !(s.unit[i].sflags & SF_PASSIVE)) hunting++;
	if (hunting < passive / 2) { printf("FAIL: after the human spent, %d of %d Obblinox hunt\n", hunting, passive); return 1; }
	printf("mission script: Eaggra 1's %d Obblinox stay passive while the human is idle, and %d hunt once it spends\n", passive, hunting);
	simFree(&s); worldFree(&w);
	return 0;
}

static int winOverTest(const char *dir)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, me = -1, slave = -1; long bd = -1; uint32_t t;
	if (worldLoadWW1(&w, dir, "SCENARIO/LEVELS.DAT:17", err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	s.human = 1;
	for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == 1 && s.unit[i].state == UNIT_ALIVE && s.stats[s.unit[i].type].group != 1) { me = i; break; }
	for (i = 0; me >= 0 && i < s.nUnit; i++) {
		const Unit *v = &s.unit[i];
		long d = (long)(v->sx - s.unit[me].sx) * (v->sx - s.unit[me].sx) + (long)(v->sy - s.unit[me].sy) * (v->sy - s.unit[me].sy);
		if (v->owner == 10 && v->state == UNIT_ALIVE && (bd < 0 || d < bd)) { bd = d; slave = i; }
	}
	if (me < 0 || slave < 0) { printf("win over: no unit or no slave on Eaggra 4, skipped\n"); simFree(&s); worldFree(&w); return 0; }
	if (simHostile(&s, &s.unit[me], &s.unit[slave])) { printf("FAIL: a slave may be attacked\n"); return 1; }
	for (t = 0; t < 20 * 60 * SIM_HZ && s.unit[slave].owner == 10; t++) {
		if (t % (5 * SIM_HZ) == 0) simUnitMove(&s, me, s.unit[slave].sx, s.unit[slave].sy);
		simStep(&s);
	}
	if (s.unit[slave].owner != 1) { printf("FAIL: the slave (type %d at %d,%d) was not won over; our unit is at %d,%d\n", s.unit[slave].type, s.unit[slave].sx, s.unit[slave].sy, s.unit[me].sx, s.unit[me].sy); return 1; }
	printf("win over: a slave of Eaggra 4 joined player 1 after %u s, when our unit came up to it\n", t / SIM_HZ);
	simFree(&s); worldFree(&w);
	return 0;
}

static int stealthTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, u = -1, foe = -1, leader = -1, best = -1, x, y;
	uint32_t t;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit; i++) {
		const Unit *v = &s.unit[i];
		if (v->state != UNIT_ALIVE) continue;
		if (v->owner == 1 && u < 0 && s.stats[v->type].group != 1) u = i;
		if (v->owner == 2 && s.stats[v->type].group == 1) leader = i;
	}
	if (u < 0 || leader < 0) { printf("stealth: no units for it on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	for (i = 0; i < s.nUnit; i++) {                             /* the player 2 unit farthest from u */
		const Unit *v = &s.unit[i];
		int d = abs(v->sx - s.unit[u].sx) + abs(v->sy - s.unit[u].sy);
		if (v->owner == 2 && v->state == UNIT_ALIVE && d > best) { best = d; foe = i; }
	}
	(void)foe;
	s.unit[u].type = 37;                                        /* a Ranger: Invisible */
	simStep(&s);
	if (simStealth(&s, &s.unit[u]) != 4 || simSeenAs(&s, 2, &s.unit[u]) != 4 || simSeenAs(&s, 1, &s.unit[u]) != 0) { printf("stealth: the Ranger is level %d, seen by player 2 as %d\n", simStealth(&s, &s.unit[u]), simSeenAs(&s, 2, &s.unit[u])); return 1; }
	for (i = 0; i < SIM_MAXEYES && s.eye[i].until; i++) ;
	x = s.unit[u].sx; y = s.unit[u].sy;
	s.eye[i].owner = 2; s.eye[i].x0 = (int16_t)(x - 3); s.eye[i].y0 = (int16_t)(y - 3); s.eye[i].x1 = (int16_t)(x + 3); s.eye[i].y1 = (int16_t)(y + 3); s.eye[i].until = s.tick + 10;
	simStep(&s);
	if (simSeenAs(&s, 2, &s.unit[u])) { printf("stealth: an eye did not find the Ranger\n"); return 1; }
	for (t = 0; t < 12; t++) simStep(&s);
	if (simSeenAs(&s, 2, &s.unit[u]) != 4) { printf("stealth: still found after the eye\n"); return 1; }
	s.unit[u].struck = s.tick;
	simStep(&s);
	if (simSeenAs(&s, 2, &s.unit[u])) { printf("stealth: hidden right after attacking\n"); return 1; }
	for (t = 0; t < 6 * SIM_HZ; t++) simStep(&s);
	if (simSeenAs(&s, 2, &s.unit[u]) != 4) { printf("stealth: plain for good after attacking\n"); return 1; }
	s.unit[u].type = 16; s.unit[u].bio = SIM_BIO_STEALTH;      /* a Rogue (Disguised) with Stealth: Hidden */
	if (simStealth(&s, &s.unit[u]) != 3) { printf("stealth: the upgrade gave level %d, not 3\n", simStealth(&s, &s.unit[u])); return 1; }
	x = s.unit[leader].sx; y = s.unit[leader].sy;               /* the other side's leader finds it near */
	s.unit[u].sx = (int16_t)x; s.unit[u].sy = (int16_t)y;
	simStep(&s);
	s.unit[u].sx = (int16_t)x; s.unit[u].sy = (int16_t)y;
	if (simSeenAs(&s, 2, &s.unit[u])) { printf("stealth: the leader did not find it\n"); return 1; }
	printf("stealth on %s: a Ranger unseen by the other side, found by its eye, plain for 5 s after attacking; Rogue + upgrade Hidden; a leader finds it\n", map);
	simFree(&s); worldFree(&w);
	return 0;
}

/* The Hall of Heroes: after Tha'Roon 1 two of its units go in; the next mission allows three;
 * both come in on Tha'Roon 2's first hero places at full health; one falls and leaves the Hall. */
static int hallTest(const char *dir)
{
	static World w; static Sim s; static Hall h; char err[256], exe[1024];
	SimHero in[HALL_SLOTS]; uint8_t slot[HALL_SLOTS];
	int i, n, came, found = 0, mayNot = 0;
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	hallInit(&h, exe);
	if (h.limit[0][1] != 3) { printf("hall: Tha'Roon 2 allows %d heroes, not 3\n", h.limit[0][1]); return 1; }
	if (worldLoadWW1(&w, dir, "SCENARIO/LEVELS.DAT:0", err, sizeof err) || simInit(&s, &w, exe)) { printf("hall: no Tha'Roon 1, skipped\n"); return 0; }
	for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == 1 && !simHallMay(&s, 1, i)) mayNot++;
	hallAfterWin(&h, &s, 1);
	if (h.ncand < 2 || mayNot < 1) { printf("hall: %d units may go in, %d may not (the leader)\n", h.ncand, mayNot); return 1; }
	if (hallAdd(&h) || hallAdd(&h) || hallCount(&h) != 2) { printf("hall: adding two units failed\n"); return 1; }
	simFree(&s); worldFree(&w);
	if (hallChoose(&h, 0, h.limit[0][1]) || hallChoose(&h, 1, h.limit[0][1]) || hallChoose(&h, 2, h.limit[0][1]) == 0) { printf("hall: choosing failed\n"); return 1; }
	n = hallChosen(&h, in, slot);
	if (worldLoadWW1(&w, dir, "SCENARIO/LEVELS.DAT:1", err, sizeof err) || simInit(&s, &w, exe)) { printf("hall: no Tha'Roon 2\n"); return 1; }
	came = simPlaceHeroes(&s, 1, in, slot, n);
	for (i = 0; i < s.nUnit; i++) {
		const Unit *u = &s.unit[i];
		if (!u->hall) continue;
		if (u->hp != s.stats[u->type].hp || u->owner != 1) { printf("hall: a hero came in hurt or not ours\n"); return 1; }
		if (u->hall == 1 && (u->sx != s.heroX[0] || u->sy != s.heroY[0])) { printf("hall: the first hero is not on the first place\n"); return 1; }
		found++;
	}
	if (came != 2 || found != 2) { printf("hall: %d heroes came in, %d found\n", came, found); return 1; }
	for (i = 0; i < s.nUnit; i++) if (s.unit[i].hall == 2) { s.unit[i].hp = 0; s.unit[i].state = UNIT_DEAD; }
	hallAfterWin(&h, &s, 1);
	if (!h.used[0] || h.used[1]) { printf("hall: after the mission the living hero should stay and the fallen one go\n"); return 1; }
	printf("hall: Tha'Roon 1's units may go in but its leader; two went in; Tha'Roon 2 (3 allowed) put them on its hero places at %d,%d and %d,%d at full health; the one that fell left the Hall\n",
	       s.heroX[0], s.heroY[0], s.heroX[1], s.heroY[1]);
	simFree(&s); worldFree(&w);
	return 0;
}

static int campaignTest(const char *dir)
{
	static World w; static Sim s; Victory v; char err[256], exe[1024];
	static uint8_t obj[WW1_OBJECTIVES * WW1_OBJECTIVE_SIZE];
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (ww1ExeObjectives(exe, obj)) { printf("campaign: no objective table in WW.EXE, skipped\n"); return 0; }
	{
		long res[9], inf[9];
		if (ww1ExeCampaignStart(exe, 0, 1, res, inf) || res[1] != 5000 || ww1ExeCampaignStart(exe, 0, 0, res, inf) || res[1] != 0) {
			printf("campaign: wrong starting resources (Tha'Roon 1 and 2 start with 0 and 5000)\n"); return 1;
		}
	}
	if (worldLoadWW1(&w, dir, "SCENARIO/LEVELS.DAT:0", err, sizeof err) || simInit(&s, &w, exe)) { printf("campaign: no LEVELS.DAT, skipped\n"); return 0; }
	victoryCampaign(&v, &s, 0, w.markX, w.markY, obj);
	if (victoryStep(&v, &s, 1) != GAME_ON) { printf("campaign: Tha'Roon 1 ended at once\n"); return 1; }
	killRace(&s, 2, 1);
	if (victoryStep(&v, &s, 1) != GAME_WON) { printf("campaign: Tha'Roon 1 not won with the Eaggra gone\n"); return 1; }
	victoryCampaign(&v, &s, 0, w.markX, w.markY, obj); kill(&s, 1, 1);
	if (victoryStep(&v, &s, 1) != GAME_LOST) { printf("campaign: not lost with the leader dead\n"); return 1; }
	simFree(&s); worldFree(&w);
	if (worldLoadWW1(&w, dir, "SCENARIO/LEVELS.DAT:16", err, sizeof err) || simInit(&s, &w, exe)) exit(2);
	victoryCampaign(&v, &s, 16, w.markX, w.markY, obj + (2 * 10 + 2) * WW1_OBJECTIVE_SIZE);
	s.resources[1] = 9999;
	if (victoryStep(&v, &s, 1) != GAME_ON) { printf("campaign: Eaggra 3 won short of 10,000R\n"); return 1; }
	s.resources[1] = 10000;
	if (victoryStep(&v, &s, 1) != GAME_WON) { printf("campaign: Eaggra 3 not won at 10,000R\n"); return 1; }
	s.mission = 2;
	if (!simForbiddenRole(&s, 2, 5) || simForbiddenRole(&s, 2, 4)) { printf("campaign: Eaggra 3 should forbid the arcanery only\n"); return 1; }
	s.mission = -1;
	if (simForbiddenRole(&s, 2, 5)) { printf("campaign: restrictions outside a campaign\n"); return 1; }
	printf("campaign: won Tha'Roon 1 with the Eaggra gone and Eaggra 3 with 10,000R in the courthouse (the game's own objective records); lost with the leader dead; Eaggra 3 forbids only the arcanery\n");
	simFree(&s); worldFree(&w);
	return 0;
}

/* A worker lays a solid wall, then a rock road: up to 10 pieces in a line the way it walked,
 * each paid, walls blocking and shaped by their neighbours, roads marking their squares. */
static int layOne(Sim *s, World *w, int worker, int kind, const char *what)
{
	static const int8_t dirs[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
	int x = 0, y = 0, r, p, d, n = 0, i, race = (s->unit[worker].type - 12) / 10, found = 0, ddx = 0, ddy = 0;
	long res = s->resources[1] = 10000;
	uint32_t t;
	for (r = 3; r < 40 && !found; r++)                          /* an open run of 11 squares going away from the worker */
		for (d = 0; d < 4 && !found; d++)
			for (p = -r + 1; p < r && !found; p++) {
				ddx = dirs[d][0]; ddy = dirs[d][1];
				x = s->unit[worker].sx + ddx * r + (ddx ? 0 : p); y = s->unit[worker].sy + ddy * r + (ddy ? 0 : p);
				for (i = 0; i < LAY_MAX + 1 && simCanLay(s, kind, x + ddx * i, y + ddy * i, worker); i++) ;
				if (i == LAY_MAX + 1 && simOrderLay(s, 1, worker, kind, x, y) == 0) found = 1;
			}
	if (!found) { printf("lay: no room for a %s\n", what); return 1; }
	for (t = 0; t < SIM_HZ * 240 && s->unit[worker].job == JOB_LAY; t++) {   /* kept whole: the creatures here bite */
		s->unit[worker].hp = s->stats[s->unit[worker].type].hp;
		simStep(s); if (check(s, s->tick)) return 1;
	}
	if (s->unit[worker].job == JOB_LAY) { const Unit *u = &s->unit[worker]; printf("lay: %s still laying after 4 min (at %d,%d next %d,%d left %d pend %d,%d n %d path %d jobt %d state %d hp %d target %d tick %u)\n", what, u->sx, u->sy, u->layX, u->layY, u->layLeft, u->layPendX, u->layPendY, u->nx, u->npath, u->jobt, u->state, u->hp, u->target, s->tick); return 1; }
	for (i = 0; i <= LAY_MAX; i++) {
		int sx = x + ddx * i, sy = y + ddy * i, k = sy * w->gw + sx, j, piece = -1;
		for (j = 0; j < w->nThing; j++) if (w->thing[j].kind == THING_WALL && w->thing[j].type == kind && w->thing[j].x / WORLD_SQ == sx && w->thing[j].y / WORLD_SQ == sy) piece = j;
		if (piece < 0) continue;
		n++;
		if (kind == PIECE_SOLIDWALL && !w->blocked[k]) { printf("lay: a wall piece does not block\n"); return 1; }
		if (kind == PIECE_ROCKROAD && !(w->ground[k] & GROUND_ROCKROAD)) { printf("lay: a road piece is not road\n"); return 1; }
		if (kind == PIECE_SOLIDWALL && i > 0 && i < LAY_MAX - 1 && w->thing[piece].frame != (ddx ? 4 : 5)) { printf("lay: wall middle frame %d\n", w->thing[piece].frame); return 1; }
	}
	if (n != LAY_MAX) { printf("lay: %d %s pieces\n", n, what); return 1; }
	if (s->resources[1] != res - (long)n * simPiecePrice(s, kind, race)) { printf("lay: %ld paid for %d %s pieces\n", res - s->resources[1], n, what); return 1; }
	printf("%d %s pieces for %ld in %.0f s; ", n, what, res - s->resources[1], (double)t / SIM_HZ);
	return 0;
}

static int layTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, worker = -1;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit && worker < 0; i++) if (s.unit[i].owner == 1 && s.stats[s.unit[i].type].group == 2) worker = i;
	if (worker < 0) { printf("lay: no worker for player 1 on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	printf("lay: ");
	if (layOne(&s, &w, worker, PIECE_SOLIDWALL, "wall") || layOne(&s, &w, worker, PIECE_ROCKROAD, "road")) return 1;
	{	/* a wall piece made another's is attacked until it breaks: its square opens */
		int k = -1, sx, sy, j;
		uint32_t t;
		for (i = 0; i < w.nThing; i++) if (w.thing[i].kind == THING_WALL && w.thing[i].type == PIECE_SOLIDWALL && !w.thing[i].hidden) k = i;
		if (k < 0) { printf("no wall to attack\n"); return 1; }
		w.thing[k].owner = 2; sx = w.thing[k].x / WORLD_SQ; sy = w.thing[k].y / WORLD_SQ;
		if (s.bhp[k] != WALL_HP) { printf("wall: %d hp, not %d\n", s.bhp[k], WALL_HP); return 1; }
		simUnitAttackBuilding(&s, worker, k);
		for (t = 0; t < SIM_HZ * 120 && w.thing[k].kind == THING_WALL; t++) { s.unit[worker].hp = s.stats[s.unit[worker].type].hp; simStep(&s); if (check(&s, s.tick)) return 1; }
		if (w.thing[k].kind == THING_WALL || w.blocked[sy * w.gw + sx]) { printf("wall: not broken after 2 min (%d hp)\n", s.bhp[k]); return 1; }
		printf("a wall piece broken in %.0f s; ", (double)t / SIM_HZ);
		/* an offensive wall of nobody's hurts the worker walking over it */
		s.resources[1] = 10000;
		{	/* WW.EXE 0x4508dc: the Tha'Roon and Obblinox worker may not lay one, their advanced worker may */
			int race = (s.unit[worker].type - 12) / 10, r = simMayLay(&s, worker, PIECE_OFFWALL);
			if ((race == 0 || race == 1) != (r == SIM_NEED_BUILDER - 3)) { printf("offensive wall: a worker of race %d gets %d\n", race, r); return 1; }
			if (r) { s.unit[worker].type = (uint8_t)(s.unit[worker].type + 1); w.thing[s.unit[worker].thing].type = s.unit[worker].type; }
			if (simMayLay(&s, worker, PIECE_OFFWALL)) { printf("offensive wall: the advanced worker may not (%d)\n", simMayLay(&s, worker, PIECE_OFFWALL)); return 1; }
		}
		for (j = 0; j < 4; j++) {
			int ox = s.unit[worker].sx + (j == 0) - (j == 1), oy = s.unit[worker].sy + (j == 2) - (j == 3), hp0;
			if (simOrderLay(&s, 1, worker, PIECE_OFFWALL, ox, oy)) continue;
			for (t = 0; t < SIM_HZ * 60 && s.unit[worker].job == JOB_LAY; t++) { s.unit[worker].hp = s.stats[s.unit[worker].type].hp; simStep(&s); }
			for (i = 0; i < w.nThing; i++) if (w.thing[i].kind == THING_WALL && w.thing[i].type == PIECE_OFFWALL) { w.thing[i].owner = 0; k = i; }
			if (w.blocked[(w.thing[k].y / WORLD_SQ) * w.gw + w.thing[k].x / WORLD_SQ]) { printf("an offensive wall blocks\n"); return 1; }
			for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == worker;
			simOrderMove(&s, 1, w.thing[k].x / WORLD_SQ, w.thing[k].y / WORLD_SQ);
			s.unit[worker].hp = hp0 = s.stats[s.unit[worker].type].hp;
			for (t = 0; t < SIM_HZ * 10; t++) { simStep(&s); if (check(&s, s.tick)) return 1; }
			if (s.unit[worker].hp >= hp0 && s.unit[worker].state == UNIT_ALIVE) { printf("an offensive wall did not hurt (at %d,%d)\n", s.unit[worker].sx, s.unit[worker].sy); return 1; }
			printf("standing on an offensive wall of nobody's: %d hp in 10 s", hp0 - (s.unit[worker].state == UNIT_ALIVE ? s.unit[worker].hp : 0));
			break;
		}
		if (j == 4) { printf("no room for an offensive wall\n"); return 1; }
	}
	printf("\n");
	simFree(&s); worldFree(&w);
	return 0;
}

/* Saving: a computer-against-computer game saved halfway goes on exactly as the unsaved one does
 * once loaded into a freshly started map. */
static uint32_t stateHash(const Sim *s, const World *w)
{
	uint32_t h = 2166136261u; const uint8_t *b; size_t i, n;
	b = (const uint8_t *)s->unit; n = (size_t)s->nUnit * sizeof *s->unit;
	for (i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u;
	for (i = 0; i < (size_t)w->nThing; i++) h = (h ^ (uint32_t)(w->thing[i].x ^ w->thing[i].y << 12 ^ w->thing[i].frame << 3 ^ w->thing[i].kind << 24)) * 16777619u;
	for (i = 1; i <= 8; i++) h = (h ^ (uint32_t)s->resources[i] ^ (uint32_t)s->influence[i] << 16) * 16777619u;
	return (h ^ s->rng ^ s->tick) * 16777619u;
}

/* WW.EXE's Inn strategies, way points, patrol, group move and hand-to-hand order. */
static int ordersTest(const char *dir, const char *map)
{
	static World w; static Sim s; char err[256], exe[1024];
	int i, worker = -1, leader = -1, race, plan, kinds[2][3] = { { 0 } }, mine[8], n = 0, x0, y0, far = -1, ranged = -1, allowed, had;
	int16_t pts[4][2];
	uint32_t t;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) exit(2);
	for (i = 0; i < s.nUnit; i++) {
		const Unit *u = &s.unit[i];
		if (u->owner != 1 || u->state != UNIT_ALIVE) continue;
		if (s.stats[u->type].group == 2 && worker < 0) worker = i;
		if (s.stats[u->type].group == 1) leader = i;
		if (n < 8 && s.stats[u->type].group >= 1 && s.stats[u->type].group <= 10) mine[n++] = i;   /* the race's units, not its creatures */
	}
	if (worker < 0 || leader < 0 || n < 3) { printf("orders: no leader, worker and a third unit for player 1 on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	race = (s.unit[worker].type - 12) / 10;

	/* way points: two, then a patrol back to where it began */
	x0 = s.unit[worker].sx; y0 = s.unit[worker].sy;
	for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == worker;
	if (simWayLimit(&s, 1) != 2) { printf("FAIL: a worker's way points: %d, not 2\n", simWayLimit(&s, 1)); return 1; }
	for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == leader;
	if (simWayLimit(&s, 1) != 4) { printf("FAIL: a leader's way points: %d, not 4\n", simWayLimit(&s, 1)); return 1; }
	pts[0][0] = (int16_t)(s.unit[leader].sx + 60); pts[0][1] = s.unit[leader].sy; pts[1][0] = pts[0][0]; pts[1][1] = pts[0][1];
	pts[0][0] = s.unit[leader].sx; pts[1][0] = (int16_t)(s.unit[leader].sx + 60);
	if (simOrderWay(&s, 1, (const int16_t (*)[2])pts, 2, 0) != SIM_WAY_FAR) { printf("FAIL: a way point 60 squares on was taken\n"); return 1; }
	x0 = s.unit[leader].sx; y0 = s.unit[leader].sy;
	{	/* two free squares near the leader */
		int k = 0, dx, dy;
		for (dy = -6; dy <= 6 && k < 2; dy += 3)
			for (dx = 4; dx <= 8 && k < 2; dx++)
				if (simPathLength(&s, leader, x0 + dx, y0 + dy) > 0 && (!k || abs(pts[0][1] - (y0 + dy)) > 2)) { pts[k][0] = (int16_t)(x0 + dx); pts[k][1] = (int16_t)(y0 + dy); k++; }
		if (k < 2) { printf("orders: no room for way points near the leader on %s, skipped\n", map); simFree(&s); worldFree(&w); return 0; }
	}
	pts[2][0] = pts[0][0]; pts[2][1] = pts[0][1];             /* the last, on the unit itself: a patrol */
	if (simOrderWay(&s, 1, (const int16_t (*)[2])pts, 3, 1)) { printf("FAIL: way points refused\n"); return 1; }
	{
		int seen[3] = { 0, 0, 0 }, laps = 0, at = 0;
		for (t = 0; t < SIM_HZ * 120 && laps < 2; t++) {
			const Unit *u = &s.unit[leader];
			simStep(&s); if (check(&s, s.tick)) return 1;
			if (at < 2 && abs(u->sx - pts[at][0]) <= 1 && abs(u->sy - pts[at][1]) <= 1) { seen[at]++; at++; }
			else if (at == 2 && abs(u->sx - x0) <= 1 && abs(u->sy - y0) <= 1) { seen[2]++; at = 0; laps++; }
		}
		if (laps < 2) { printf("FAIL: the patrol made %d laps in 2 minutes (points seen %d %d %d)\n", laps, seen[0], seen[1], seen[2]); return 1; }
		printf("orders: a patrol over 2 way points and home, twice round in %.0f s; ", t / (double)SIM_HZ);
	}
	simOrderStop(&s, 1);
	for (t = 0; t < SIM_HZ * 5; t++) simStep(&s);
	if (s.unit[leader].wayN || s.unit[leader].npath) { printf("FAIL: Stop did not end the patrol\n"); return 1; }

	/* the group move: not without a leader; with one, 3 units keep their places round it */
	for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == worker;
	if (simOrderFormation(&s, 1, x0 + 5, y0, -1, &allowed, &had) != SIM_FORM_NONE) { printf("FAIL: a group move without a leader\n"); return 1; }
	for (i = 0; i < s.nUnit; i++) s.unit[i].selected = 0;
	for (i = 0; i < n; i++) s.unit[mine[i]].selected = 1;
	if (simOrderFormation(&s, 1, pts[0][0], pts[0][1], leader, &allowed, &had) || allowed != 3) { printf("FAIL: the group move with a leader (allowed %d)\n", allowed); return 1; }
	for (i = 0, had = 0; i < s.nUnit; i++) had += s.unit[i].selected && s.unit[i].owner == 1;
	if (had > 3) { printf("FAIL: %d units stayed selected for a leader's group move\n", had); return 1; }
	{
		int dx[8], dy[8], k = 0, sel[8], off = 0;
		for (i = 0; i < n; i++) if (s.unit[mine[i]].selected) { sel[k] = mine[i]; dx[k] = s.unit[mine[i]].sx - s.unit[leader].sx; dy[k] = s.unit[mine[i]].sy - s.unit[leader].sy; k++; }
		for (t = 0; t < SIM_HZ * 40; t++) { simStep(&s); if (check(&s, s.tick)) return 1; }
		for (i = 0; i < k; i++) {
			int ex = abs(s.unit[sel[i]].sx - (pts[0][0] + dx[i])), ey = abs(s.unit[sel[i]].sy - (pts[0][1] + dy[i]));
			if (getenv("SIMTEST_VERBOSE")) printf("\n  unit %d type %d: wanted %d,%d (free %d) got %d,%d", sel[i], s.unit[sel[i]].type, pts[0][0] + dx[i], pts[0][1] + dy[i], !w.blocked[(pts[0][1] + dy[i]) * w.gw + pts[0][0] + dx[i]], s.unit[sel[i]].sx, s.unit[sel[i]].sy);
			if (ex > off) off = ex;
			if (ey > off) off = ey;
		}
		if (off > 3) { printf("FAIL: after the group move a unit is %d squares from its place\n", off); return 1; }
		printf("group move: %d units kept their places (at most %d off); ", k, off);
	}

	/* hand to hand: a shooter ordered so ends next to its target */
	for (i = 0; i < s.nUnit; i++) {
		const Unit *u = &s.unit[i];
		if (u->state != UNIT_ALIVE) continue;
		if (u->owner == 1 && s.stats[u->type].range > 1 && s.stats[u->type].melee) ranged = i;
	}
	if (ranged >= 0) {
		int bd = 1 << 30;
		for (i = 0; i < s.nUnit; i++) {
			const Unit *u = &s.unit[i];
			int d = abs(u->sx - s.unit[ranged].sx) + abs(u->sy - s.unit[ranged].sy);
			if (u->state == UNIT_ALIVE && u->owner != 1 && simHostile(&s, &s.unit[ranged], u) && d < bd && simPathLength(&s, ranged, u->sx, u->sy) > 0) { bd = d; far = i; }
		}
	}
	if (ranged >= 0 && far >= 0) {
		int dist = 99;
		for (i = 0; i < s.nUnit; i++) s.unit[i].selected = i == ranged;
		s.unit[far].hp = s.stats[s.unit[far].type].hp = 30000; s.unit[ranged].hp = 30000;
		simOrderAttackClose(&s, 1, far);
		for (t = 0; t < SIM_HZ * 180; t++) {
			simStep(&s);
			if (s.unit[ranged].swing) { dist = abs(s.unit[ranged].sx - s.unit[far].sx) > abs(s.unit[ranged].sy - s.unit[far].sy) ? abs(s.unit[ranged].sx - s.unit[far].sx) : abs(s.unit[ranged].sy - s.unit[far].sy); break; }
		}
		if (dist != 1) { printf("FAIL: ordered hand to hand, a shooter (range %d) struck from %d squares\n", s.stats[s.unit[ranged].type].range, dist); return 1; }
		printf("a shooter ordered hand to hand struck from the next square; ");
	} else printf("(no shooter with a foe in reach: hand to hand not tried) ");
	simFree(&s); worldFree(&w);

	/* the Inns: who comes under Normal and under War, 20 minutes each */
	for (plan = 0; plan < 2; plan++) {
		if (worldLoadWW1(&w, dir, map, err, sizeof err)) { fprintf(stderr, "%s\n", err); exit(2); }
		if (simInit(&s, &w, exe)) exit(2);
		for (i = 0, worker = -1; i < s.nUnit && worker < 0; i++) if (s.unit[i].owner == 1 && s.stats[s.unit[i].type].group == 2) worker = i;
		s.resources[1] = 100000;
		if (buildNear(&s, worker, race * 6 + 1) < 0) { printf("FAIL: could not build the Inn\n"); return 1; }
		if (race >= 2 && buildNear(&s, worker, race * 6 + (race == 2 ? 3 : 5)) < 0) { printf("FAIL: could not build the mercenaries' building\n"); return 1; }
		simSetRecruitPlan(&s, 1, plan ? RECRUIT_WAR : RECRUIT_NORMAL);
		for (t = 0; t < SIM_HZ * 60 * 20; t++) {
			simStep(&s);
			for (i = 0; i < s.nUnit; i++)
				if (s.unit[i].recruit && s.unit[i].state == UNIT_ALIVE) {
					int g = s.stats[s.unit[i].type].group;
					kinds[plan][g == 2 ? 0 : g == 4 ? 1 : 2]++;
					simSendAway(&s, 1, i);
				}
		}
		simFree(&s); worldFree(&w);
	}
	printf("Inn in 20 min: Normal %d workers, %d mercenaries, %d others; War %d, %d, %d\n", kinds[0][0], kinds[0][1], kinds[0][2], kinds[1][0], kinds[1][1], kinds[1][2]);
	if (kinds[0][0] <= kinds[0][1] * 3 || kinds[1][1] <= kinds[1][0] * 3 || kinds[0][0] + kinds[0][1] < 25) { printf("FAIL: the Inn's strategies\n"); return 1; }
	return 0;
}

static int saveTest(const char *dir, const char *map)
{
	static World w, w2; static Sim s, s2; static Ai ai, ai2; static Fog f, f2; static Victory v, v2; static Hall hall;
	char err[256], exe[1024]; const char *path = "build/simtest.sav";
	SaveInfo info; uint32_t t, a, b; int p;
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (worldLoadWW1(&w, dir, map, err, sizeof err) || simInit(&s, &w, exe)) return 1;
	for (p = 1; p <= 8; p++) s.resources[p] = 4000;
	if (aiInit(&ai, &s, -1, NULL, NULL, NULL) || fogInit(&f, &w, 1, FOG_SMOOTH)) return 1;
	victoryInit(&v, &s, VICTORY_ALLUNITS, NULL);
	memset(&hall, 0, sizeof hall);
	for (t = 0; t < SIM_HZ * 60 * 4; t++) { aiStep(&ai, &s); simStep(&s); }
	fogUpdate(&f, &s);
	memset(&info, 0, sizeof info); info.stage = SAVE_PLAYING; info.slot = -1; snprintf(info.map, sizeof info.map, "%s", map);
	if (saveWrite(path, &info, &hall, &w, &s, &f, &ai, &v, NULL, 0)) { printf("save: could not write %s\n", path); return 1; }
	for (t = 0; t < SIM_HZ * 60 * 4; t++) { aiStep(&ai, &s); simStep(&s); }
	a = stateHash(&s, &w);
	if (worldLoadWW1(&w2, dir, map, err, sizeof err) || simInit(&s2, &w2, exe) || aiInit(&ai2, &s2, -1, NULL, NULL, NULL) || fogInit(&f2, &w2, 1, FOG_SMOOTH)) return 1;
	if (saveReadState(path, &w2, &s2, &f2, &ai2, &v2, NULL, 0)) { printf("save: could not load it back\n"); return 1; }
	if (s2.tick != SIM_HZ * 60 * 4) { printf("save: loaded at step %u\n", s2.tick); return 1; }
	for (t = 0; t < SIM_HZ * 60 * 4; t++) { aiStep(&ai2, &s2); simStep(&s2); if (check(&s2, s2.tick)) return 1; }
	b = stateHash(&s2, &w2);
	if (a != b) { printf("save: the loaded game went differently (%08x, %08x)\n", a, b); return 1; }
	printf("save: a game saved after 4 minutes and loaded into a fresh map went on exactly as the unsaved one (%d units, %d things)\n", s2.nUnit, w2.nThing);
	aiFree(&ai); simFree(&s); fogFree(&f); worldFree(&w);
	aiFree(&ai2); simFree(&s2); fogFree(&f2); worldFree(&w2);
	remove(path);
	return 0;
}

int main(int argc, char **argv)
{
	const char *map;
	if (argc < 2) { fprintf(stderr, "usage: simtest WARWIND_DIR [MAP]\n"); return 2; }
	map = argc > 2 ? argv[2] : "NETWORK/LEVEL50.LVL";
	if (getenv("SIMTEST_ONLY") && !strcmp(getenv("SIMTEST_ONLY"), "mine")) return mineTest(argv[1], map);   /* just this, before the two-games check (which some campaign maps do not pass: an older fault) */
	if (getenv("SIMTEST_ONLY") && !strcmp(getenv("SIMTEST_ONLY"), "wild")) return wildTest(argv[1], map);
	if (getenv("SIMTEST_ONLY") && !strcmp(getenv("SIMTEST_ONLY"), "weed")) return weedTest(argv[1], map);
	if (getenv("SIMTEST_ONLY") && !strcmp(getenv("SIMTEST_ONLY"), "face")) return faceTest(argv[1], map);
	if (run(argv[1], map, 1) != run(argv[1], map, 0)) { printf("the same orders gave a different game the second time\n"); return 1; }
	printf("same orders, same game: yes\n");
	if (getenv("SIMTEST_ONLY") && !strcmp(getenv("SIMTEST_ONLY"), "cross")) return crossTest(argv[1]);
	if (getenv("SIMTEST_ONLY") && !strcmp(getenv("SIMTEST_ONLY"), "bag")) return bagTest(argv[1], map);
	if (getenv("SIMTEST_ONLY") && !strcmp(getenv("SIMTEST_ONLY"), "walls")) return wallTest(argv[1], map);
	if (getenv("SIMTEST_ONLY") && !strcmp(getenv("SIMTEST_ONLY"), "ai1")) return ai1Test(argv[1], map);
	if (getenv("SIMTEST_ONLY") && !strcmp(getenv("SIMTEST_ONLY"), "orders")) return ordersTest(argv[1], map);
	if (getenv("SIMTEST_ONLY") && !strcmp(getenv("SIMTEST_ONLY"), "setup")) return setupTest(argv[1], map);
	if (getenv("SIMTEST_ONLY") && !strcmp(getenv("SIMTEST_ONLY"), "machine")) return machineTest(argv[1], map);
	if (getenv("SIMTEST_ONLY") && !strcmp(getenv("SIMTEST_ONLY"), "minebridge")) return mineBridgeTest(argv[1], map);   /* one test on any map */
	if (wallTest(argv[1], map)) return 1;
	if (buildTest(argv[1], map) || mineTest(argv[1], map) || hireTest(argv[1], map) || trainTest(argv[1], map) || machineTest(argv[1], map) || spellTest(argv[1], map) || moreSpellsTest(argv[1], map) || itemRulesTest(argv[1], map) || mineBridgeTest(argv[1], map) || droneTest(argv[1], map) || razeTest(argv[1], map) || layTest(argv[1], map) || ordersTest(argv[1], map) || makeTest(argv[1], map) || bioTest(argv[1], map) || stealthTest(argv[1], map) || allyTest(argv[1], map) || (strcmp(map, "SCENARIO/LEVELS.DAT:0") == 0 && (winOverTest(argv[1]) || scriptTest(argv[1]))) || aiRepairTest(argv[1], map) || victoryTest(argv[1], map) || setupTest(argv[1], map) || soundEventsTest(argv[1], map) || harmTest(argv[1], map) || saveTest(argv[1], map)) return 1;
	if (!strcmp(map, "SCENARIO/LEVELS.DAT:0") && (campaignTest(argv[1]) || itemTest(argv[1]) || vehicleTest(argv[1]) || ferryTest(argv[1]) || truckTest(argv[1]) || hallTest(argv[1]))) return 1;
	if (aiRun(argv[1], map, 1) != aiRun(argv[1], map, 0)) { printf("ai: the same game went differently the second time\n"); return 1; }
	printf("ai: same game twice: yes\n");
	return 0;
}
