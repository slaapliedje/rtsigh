#define _POSIX_C_SOURCE 200809L
/* sweep WARWIND_DIR [MINUTES] [MAP...]: loads every War Wind 1 campaign mission (LEVELS.DAT slots
 * 0-27) and every scenario map in Data/NETWORK, or the maps named, and lets the computer play every
 * side, the player's too, for MINUTES of game time (default 10). Each step it checks the rules in
 * check.h, that nobody's resources go below zero, and that no unit with somewhere to go stays on
 * one square for a minute. Each map runs in a process of its own, several at once, so a crash or a
 * hang (no progress for five real minutes) is reported and the sweep goes on. Prints one line a
 * map and exits 1 if any map failed. Uses your own War Wind data. */
#include "../engine/sim.h"
#include "../engine/ai.h"
#include "../engine/scenario.h"
#include "../engine/ww1exe.h"
#include "../engine/victory.h"
#include "plans.h"
#include "check.h"
#include <dirent.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define STUCK (60 * SIM_HZ)            /* a unit with a path that has not moved this long is stuck */
#define MAXMAPS 128
#define HANG_SECONDS 300

static void startReport(const Sim *s, const char *map);

/* A campaign mission's goals in a few words. */
static void goalText(const Goals *g, char *out, size_t n)
{
	size_t l = 0; int k;
#define ADD(...) do { if (l < n) l += (size_t)snprintf(out + l, n - l, __VA_ARGS__); } while (0)
	out[0] = 0;
	if (!g->found) { ADD("no record"); return; }
	if (g->resources) ADD("%ld in hand; ", g->resources);
	for (k = 0; k < 6; k++) if (g->build[k]) ADD("build role %d x%d; ", k, g->build[k]);
	for (k = 0; k < 3; k++) if (g->race[k] >= 0) ADD("wipe race %d; ", g->race[k]);
	for (k = 0; k < 10; k++) if (g->rank[k]) ADD("rank %d x%d; ", k + 1, g->rank[k]);
	for (k = 0; k < 3; k++) if (g->killClass[k] >= 0) ADD("kill class %d type %d; ", g->killClass[k], g->killType[k]);
	if (g->reach) ADD("leader to the mark; ");
	if (g->gatherKind >= 0) ADD("gather %d of kind %d type %d near %s %d (r %d); ", g->gatherCount, g->gatherKind, g->gatherType, g->useMark ? "mark" : "class", g->useMark ? 0 : g->refType, g->radius);
	if (g->slaves) ADD("free the slaves; ");
	if (g->keyType >= 0) ADD("unit %d %s; ", g->keyType, g->keyWins ? "killed wins" : "must live");
	if (g->lossLimit >= 0) ADD("lose at most %d; ", g->lossLimit);
	if (g->edgeRace >= 0) ADD("race %d may not escape; ", g->edgeRace);
	if (!g->playable) ADD("[NOT CHECKABLE]");
#undef ADD
}


/* SWEEP_FORCE: the mission's winning state put in place, to show the goals can be met at all.
 * At the start: whether each goal's targets are on the map. Then every enemy goes (but the
 * goal's own units), the resources are set, the slaves freed, and the leader and what is to be
 * gathered walk to their place; the mission must then be won. Buildings and ranks are left. */
static int forceIsGoalUnit(const Goals *g, const Unit *u)
{
	if (g->keyType >= 0 && u->type == g->keyType && !g->keyWins) return 1;
	if ((g->gatherKind == 2 || g->gatherKind == 3) && u->type == g->gatherType + (g->gatherKind == 3 ? SIM_VEHICLE : 0)) return 1;
	return 0;
}
static void forcePlace(const Sim *s, const Victory *v, int *cx, int *cy)
{
	const Goals *g = &v->goals; int j;
	*cx = v->markX; *cy = v->markY;
	for (j = 0; !g->useMark && j < s->world->nThing; j++) {
		const Thing *t = &s->world->thing[j];
		if (t->kind == THING_BUILDING && t->type == g->refType) { *cx = t->x / WORLD_SQ + s->bstats[t->type & 31].w / 2; *cy = t->y / WORLD_SQ + s->bstats[t->type & 31].h / 2; break; }
	}
}
static void forceReport(const Sim *s, const Victory *v, const char *map)
{
	const Goals *g = &v->goals; int i, k, n; char out[400] = ""; size_t o = 0;
#define ADD(...) (o += (size_t)snprintf(out + o, sizeof out - o, __VA_ARGS__))
	for (k = 0; k < 3; k++) if (g->race[k] >= 0) {
		for (i = n = 0; i < s->nUnit; i++) { const Unit *u = &s->unit[i]; n += simAlive(u) && !u->recruit && u->owner >= 2 && u->owner <= 8 && u->type >= 12 && u->type < 52 && (u->type - 12) / 10 == g->race[k]; }
		ADD(" race %d: %d enemies;", g->race[k], n);
	}
	for (k = 0; k < 3; k++) if (g->killClass[k] == 2) { for (i = n = 0; i < s->nUnit; i++) n += simAlive(&s->unit[i]) && s->unit[i].type == g->killType[k]; ADD(" kill type %d: %d there;", g->killType[k], n); }
	if (g->slaves) { for (i = n = 0; i < s->nUnit; i++) n += simAlive(&s->unit[i]) && (s->unit[i].owner == 9 || s->unit[i].owner == 10); ADD(" slaves %d;", n); }
	if (g->gatherKind == 2 || g->gatherKind == 3) { for (i = n = 0; i < s->nUnit; i++) n += simAlive(&s->unit[i]) && forceIsGoalUnit(g, &s->unit[i]) && s->unit[i].type != g->keyType; ADD(" units to gather %d of %d;", n, g->gatherCount); }
	if (g->gatherKind >= 5) { for (i = n = 0; i < s->world->nThing; i++) n += s->item[i] == g->gatherType; ADD(" items to gather %d of %d;", n, g->gatherCount); }
	if (g->gatherKind >= 2) { int cx, cy; forcePlace(s, v, &cx, &cy); ADD(" place %d,%d;", cx, cy); }
	if (g->reach) ADD(" mark %d,%d;", v->markX, v->markY);
	if (g->keyType >= 0) { for (i = n = 0; i < s->nUnit; i++) n += simAlive(&s->unit[i]) && s->unit[i].type == g->keyType; ADD(" key type %d: %d there;", g->keyType, n); }
#undef ADD
	printf("%-26s   force, at the start:%s\n", map, out);
}
/* The water square a boat at (x, y) can reach nearest (tx, ty), by a search over open water. */
static int forceShore(const Sim *s, int x, int y, int tx, int ty, int *ox, int *oy)
{
	const World *w = s->world; int n = w->gw * w->gh, head = 0, tail = 0, best = -1, bd = 1 << 30, k;
	int *q = malloc(sizeof *q * (size_t)n); uint8_t *seen = calloc((size_t)n, 1);
	if (!q || !seen) { free(q); free(seen); return 0; }
	q[tail++] = y * w->gw + x; seen[y * w->gw + x] = 1;
	while (head < tail) {
		int c = q[head++], cx = c % w->gw, cy = c / w->gw, d = abs(cx - tx) > abs(cy - ty) ? abs(cx - tx) : abs(cy - ty), dx, dy;
		if (d < bd) { bd = d; best = c; }
		for (dy = -1; dy <= 1; dy++) for (dx = -1; dx <= 1; dx++) {
			int nx = cx + dx, ny = cy + dy;
			if (nx < 0 || ny < 0 || nx >= w->gw || ny >= w->gh) continue;
			k = ny * w->gw + nx;
			if (seen[k] || !(w->ground[k] & GROUND_WATER)) continue;
			seen[k] = 1; q[tail++] = k;
		}
	}
	free(q); free(seen);
	if (best < 0) return 0;
	*ox = best % w->gw; *oy = best / w->gw; return 1;
}
static void forceStep(Sim *s, const Victory *v, uint32_t t)
{
	const Goals *g = &v->goals; int i, j, cx, cy;
	if (t == SIM_HZ) {
		if (g->resources > s->resources[1]) s->resources[1] = g->resources;
		for (i = 0; i < s->nUnit; i++) {
			Unit *u = &s->unit[i];
			if (!simAlive(u) || u->recruit) continue;
			if (g->slaves && (u->owner == 9 || u->owner == 10)) { simGiveUnit(s, i, 1); continue; }
			if (((u->owner >= 2 && u->owner <= 8) || (!u->owner && s->stats[u->type].group == 11)) && !forceIsGoalUnit(g, u) && !(g->keyType >= 0 && u->type == g->keyType && !g->keyWins)) simHurtUnit(s, i, 30000);
			else if (g->keyWins && u->type == g->keyType) simHurtUnit(s, i, 30000);
			else for (j = 0; j < 3; j++) if (g->killClass[j] == 2 && u->type == g->killType[j]) simHurtUnit(s, i, 30000);
		}
	}
	if (t < 2 * SIM_HZ || t % (5 * SIM_HZ)) return;
	forcePlace(s, v, &cx, &cy);
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (!simAlive(u) || u->recruit) continue;
		if (g->reach && u->owner == 1 && simRank(u->type) == 1 && v->markX >= 0 && (abs(u->sx - v->markX) > 1 || abs(u->sy - v->markY) > 1)) simUnitMove(s, i, v->markX, v->markY);
		if (cx >= 0 && g->gatherKind >= 2 && g->gatherKind <= 3 && forceIsGoalUnit(g, u) && (abs(u->sx - cx) > 1 || abs(u->sy - cy) > 1)) { if (u->owner != 1) simGiveUnit(s, (int)(u - s->unit), 1); simUnitMove(s, i, cx, cy); }
	}
	for (i = 0; g->reach && v->markX >= 0 && i < s->nUnit; i++) {   /* the leader aboard: its boat to the shore nearest the mark, then off */
		Unit *b = &s->unit[i]; int k, has = 0, bx, by;
		if (b->owner != 1 || !simAlive(b) || !simIsVehicle(b->type)) continue;
		for (k = 0; k < SIM_CARGO; k++) if (b->cargo[k] && simRank(s->unit[b->cargo[k] - 1].type) == 1) has = 1;
		if (getenv("SWEEP_TRACE") && t % (60 * SIM_HZ) == 0) printf("  %u s: vehicle %d at %d,%d has the leader %d, path %d, nx %d\n", t / SIM_HZ, i, b->sx, b->sy, has, b->npath, b->nx);
		if (!has || b->npath || b->nx >= 0) continue;
		if (!forceShore(s, b->sx, b->sy, v->markX, v->markY, &bx, &by)) { if (getenv("SWEEP_TRACE")) printf("  boat %d at %d,%d: no water to go to\n", i, b->sx, b->sy); continue; }
		if (getenv("SWEEP_TRACE")) printf("  %u s: boat %d at %d,%d to %d,%d (has %d)\n", t / SIM_HZ, i, b->sx, b->sy, bx, by, has);
		if (abs(b->sx - bx) > 1 || abs(b->sy - by) > 1) simUnitMove(s, i, bx, by);
		else simOrderUnload(s, 1, i);
	}
	for (i = 0; cx >= 0 && g->gatherKind >= 5 && i < s->world->nThing; i++) {   /* items: lying ones put at the place, carried ones walk there */
		Thing *th = &s->world->thing[i];
		if (s->item[i] != g->gatherType) continue;
		if (th->kind == THING_FEATURE && !th->hidden) { th->x = cx * WORLD_SQ; th->y = cy * WORLD_SQ; continue; }
		for (j = 0; j < s->nUnit; j++) { Unit *u = &s->unit[j]; if (simAlive(u) && (u->item[0] == i + 1 || u->item[1] == i + 1) && (abs(u->sx - cx) > 1 || abs(u->sy - cy) > 1)) { if (u->owner != 1) simGiveUnit(s, (int)(u - s->unit), 1); simUnitMove(s, j, cx, cy); } }
	}
}

static int sweepMap(const char *dir, const char *map, int minutes)
{
	static World w; static Sim s; static Ai ai;
	char err[256], exe[1024];
	Scenario sc;
	int p, i, slot = -1, sx[SIM_SPARE_UNITS * 4], sy[SIM_SPARE_UNITS * 4];
	uint32_t moved[SIM_SPARE_UNITS * 4], t, steps = (uint32_t)minutes * 60 * SIM_HZ;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { printf("%-26s cannot load: %s\n", map, err); return 1; }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (strncmp(map, "SCENARIO/", 9)) { Scenario sc; int f = scenarioFind(dir, map, &sc), q; worldRaceSwap(&w, exe, f ? sc.race : NULL); for (q = 1; q <= 8 && f; q++) if (!sc.type[q]) worldDropPlayer(&w, exe, q); }   /* scenario maps: races as the game sets them */
	if (simInit(&s, &w, exe)) { printf("%-26s simulation would not start\n", map); return 1; }
	for (p = 1; p <= 8; p++) s.resources[p] = 4000;
	if (sscanf(map, "SCENARIO/LEVELS.DAT:%d", &slot) == 1) {
		long res[9], inf[9];
		if (!ww1ExeCampaignStart(exe, slot / 7, slot % 7, res, inf)) for (p = 1; p <= 8; p++) { s.resources[p] = res[p]; s.influence[p] = inf[p]; }
	} else if (scenarioFind(dir, map, &sc)) for (p = 1; p <= 8; p++) { s.resources[p] = sc.resources[p]; s.influence[p] = sc.influence[p]; s.ally[p] = (uint8_t)(sc.alliance[p] & ~(1u << (p - 1))); }
	static Victory v; static MPlan mp; int campaign = slot >= 0; char goal[400] = "";
	if (campaign) {                                   /* its goals, checked for player 1 (whom the computer plays too) */
		static uint8_t rec[WW1_OBJECTIVES * WW1_OBJECTIVE_SIZE];
		int ok = !ww1ExeObjectives(exe, rec);
		s.mission = slot % 7; s.human = 1;
		victoryCampaign(&v, &s, slot, w.markX, w.markY, ok ? rec + (slot / 7 * 10 + slot % 7) * WW1_OBJECTIVE_SIZE : NULL);
		goalText(&v.goals, goal, sizeof goal);
		if (getenv("SWEEP_FORCE")) forceReport(&s, &v, map);
	}
	if (aiInit(&ai, &s, -1, NULL, NULL, NULL)) { printf("%-26s computer players would not start\n", map); return 1; }
	if (campaign) simHeroMission(&s, exe, slot + 1);
	if (getenv("SWEEP_DISC")) s.discovered[1] |= (uint32_t)strtoul(getenv("SWEEP_DISC"), NULL, 0);   /* research player 1 has done: the bits (e.g. 0x40, the Shama'Li bridge) */
	if (campaign && (getenv("SWEEP_HEROES") || (mpHeroes(slot) && !getenv("SWEEP_FORCE")))) {   /* "type[:spells],...": units brought from the Hall onto the map's hero places, with the spells they know (the race's learn bits, 255 all); else what the goal player's plan wants */
		static SimHero h[8]; static uint8_t hs[8]; int lim[4][8], n = 0; const char *q = getenv("SWEEP_HEROES") ? getenv("SWEEP_HEROES") : mpHeroes(slot);
		while (n < 8 && q && *q) {
			const char *c = strchr(q, ':'), *e = strchr(q, ',');
			memset(&h[n], 0, sizeof h[n]); h[n].type = (uint8_t)atoi(q);
			if (c && (!e || c < e)) h[n].spells = (uint8_t)atoi(c + 1);
			hs[n] = (uint8_t)n; n++; q = e; if (q) q++;
		}
		printf("%-26s   heroes: the mission takes %d; %d placed\n", map, ww1ExeHeroLimits(exe, lim) ? -1 : lim[slot / 7][slot % 7], simPlaceHeroes(&s, 1, h, hs, n));
	}
	if (campaign && !getenv("SWEEP_NO_SCRIPT") && !simScriptStart(&s, exe, slot + 1))   /* the computer sides as WW.EXE's mission script runs them */
		for (p = 1; p <= 8; p++) if (s.scripted[p] == 1) ai.on[p] = 0;
	if (getenv("SWEEP_SEED")) s.rng += (uint32_t)atoi(getenv("SWEEP_SEED")) * 2654435761u;   /* another run of the dice: a plan that wins by luck shows */
	memset(&mp, 0, sizeof mp); mp.verbose = getenv("SWEEP_TRACE") != NULL;
	if (getenv("SWEEP_MAP")) {                          /* the ground, a character per 2x2 squares: . open, # forest/water/blocked, letters units by owner */
		int x, y, n = atoi(getenv("SWEEP_MAP")) > 0 ? atoi(getenv("SWEEP_MAP")) : w.gw, x0 = getenv("SWEEP_MAP_X") ? atoi(getenv("SWEEP_MAP_X")) : 0, y0 = getenv("SWEEP_MAP_Y") ? atoi(getenv("SWEEP_MAP_Y")) : 0, st = getenv("SWEEP_MAP_X") ? 1 : 2;
		for (y = y0; y < y0 + n && y < w.gh; y += st) {
			for (x = x0; x < x0 + n && x < w.gw; x += st) {
				int k = y * w.gw + x, j, c = (w.ground[k] & GROUND_CRYSTAL) ? '*' : (w.ground[k] & GROUND_FOREST) ? '#' : (w.ground[k] & GROUND_WATER) ? '~' : (w.blocked[k] || (w.ground[k] & GROUND_FOREST)) ? '#' : '.';
				for (j = 0; j < s.nUnit; j++) if (simAlive(&s.unit[j]) && s.unit[j].sx / st == x / st && s.unit[j].sy / st == y / st) c = s.unit[j].owner ? '0' + s.unit[j].owner % 10 : 'c';
				putchar(c);
			}
			putchar('\n');
		}
	}
	if (getenv("SWEEP_REACH")) {                        /* the squares unit N can walk to, by the sim's own path length, 1 char per 3 x 3 */
		int u = atoi(getenv("SWEEP_REACH")), x, y;
		for (y = 1; y < w.gh; y += 3) {
			for (x = 1; x < w.gw; x += 3) {
				int k = y * w.gw + x, c = (w.ground[k] & GROUND_WATER) && w.blocked[k] ? '~' : w.blocked[k] ? '#' : simPathLength(&s, u, x, y) >= 0 ? '+' : '.';
				if (abs(x - s.unit[u].sx) <= 1 && abs(y - s.unit[u].sy) <= 1) c = '@';
				if (v.markX >= 0 && abs(x - v.markX) <= 1 && abs(y - v.markY) <= 1) c = 'M';
				putchar(c);
			}
			putchar('\n');
		}
	}
	if (getenv("SWEEP_REACH") && getenv("SWEEP_REACH_BOX")) {   /* the same, square by square, in a box "x0,y0,x1,y1" */
		int u = atoi(getenv("SWEEP_REACH")), x0, y0, x1, y1, x, y;
		if (sscanf(getenv("SWEEP_REACH_BOX"), "%d,%d,%d,%d", &x0, &y0, &x1, &y1) == 4)
			for (y = y0; y <= y1 && y < w.gh; y++) {
				printf("%3d ", y);
				for (x = x0; x <= x1 && x < w.gw; x++) { int k = y * w.gw + x; putchar(x == v.markX && y == v.markY ? 'M' : (w.ground[k] & GROUND_WATER) ? '~' : w.blocked[k] ? '#' : simPathLength(&s, u, x, y) >= 0 ? '+' : '.'); }
				putchar('\n');
			}
	}
	if (getenv("SWEEP_DUMP")) {                         /* what each side starts with */
		if (getenv("SWEEP_PATH")) { int u = atoi(getenv("SWEEP_PATH")), tx, ty; const char *q = getenv("SWEEP_TO"); while (q && sscanf(q, "%d,%d", &tx, &ty) == 2) { printf("path unit %d to %d,%d: %d\n", u, tx, ty, simPathLength(&s, u, tx, ty)); q = strchr(q, ' '); if (q) q++; } }
		for (i = 0; i < w.nThing; i++) if (w.thing[i].kind == THING_FEATURE && s.item[i]) printf("item %d kind %d at %d,%d\n", i, s.item[i], w.thing[i].x / WORLD_SQ, w.thing[i].y / WORLD_SQ);
		for (i = 0; i < s.nUnit; i++) {
			const Unit *u = &s.unit[i];
			if (simAlive(u)) printf("unit %3d owner %2d type %2d group %2d hp %3d at %3d,%3d flags %d squad %d%s\n", i, u->owner, u->type, s.stats[u->type].group, u->hp, u->sx, u->sy, u->sflags, u->squad, u->recruit ? " recruit" : "");
		}
		for (i = 0; i < w.nThing; i++) if (w.thing[i].kind == THING_BRIDGE) printf("bridge %3d at %3d,%3d frame %d\n", i, w.thing[i].x / WORLD_SQ, w.thing[i].y / WORLD_SQ, w.thing[i].frame);
		for (i = 0; i < w.nThing; i++) if (w.thing[i].kind == THING_WALL && w.thing[i].type == 5) printf("piece 5 %3d at %3d,%3d frame %d owner %d\n", i, w.thing[i].x / WORLD_SQ, w.thing[i].y / WORLD_SQ, w.thing[i].frame, w.thing[i].owner);
		for (i = 0; i < s.nUnit; i++) if (s.unit[i].type == SIM_VEHICLE + 3 && simAlive(&s.unit[i])) printf("ferry unit %d at %d,%d owner %d\n", i, s.unit[i].sx, s.unit[i].sy, s.unit[i].owner);
		for (i = 0; i < w.nThing; i++) if (w.thing[i].kind == THING_BUILDING) printf("building %3d owner %2d type %2d at %3d,%3d\n", i, w.thing[i].owner, w.thing[i].type, w.thing[i].x / WORLD_SQ, w.thing[i].y / WORLD_SQ);
		for (p = 1; p <= 8; p++) printf("player %d resources %ld ai %d scripted %d\n", p, (long)s.resources[p], ai.on[p], s.scripted[p]);
	}
	if (s.capUnit > (int)(sizeof moved / sizeof *moved)) { printf("%-26s too many units for the sweep\n", map); return 1; }
	for (i = 0; i < s.capUnit; i++) { sx[i] = -1; sy[i] = -1; moved[i] = 0; }
	if (check(&s, 0)) { printf("%-26s broken at the start (above); every unit on a blocked square:\n", map); startReport(&s, map); return 1; }
	for (t = 0; t < steps; t++) {
		if (campaign && mpFor(slot)) {
			ai.on[1] = !mp.noEconomy;
			memcpy(ai.order[1], mp.order, sizeof mp.order); ai.nOrder[1] = mp.nOrder;
			ai.holdAt[1] = mp.holdAt; ai.holdFighters[1] = mp.holdFighters; ai.keepWorkers[1] = mp.keepWorkers; ai.maxUnits[1] = mp.maxUnits; ai.noResearch[1] = mp.noResearch; ai.keep[1] = mp.keep; ai.hireRank[1] = mp.hireRank;
		}
		if (getenv("SWEEP_FIGHT")) {                    /* a fight to compare with the game: no computer players; player 1's units but the leader attack unit N */
			int f = atoi(getenv("SWEEP_FIGHT")), k, alive1 = 0;
			for (k = 1; k <= 8; k++) ai.on[k] = 0;
			for (i = 0; i < s.nUnit; i++) {
				Unit *u = &s.unit[i];
				if (u->owner != 1 || u->state != UNIT_ALIVE || simRank(u->type) == 1) continue;
				alive1++;
				if (simAlive(&s.unit[f]) && !u->target) simUnitAttack(&s, i, f);
			}
			if (t % (SIM_HZ / 2) == 0 && (simAlive(&s.unit[f]) || t % SIM_HZ == 0) && t < 120 * SIM_HZ) {
				printf("fight %5.1f s: target hp %d;", t / (double)SIM_HZ, simAlive(&s.unit[f]) ? s.unit[f].hp : 0);
				for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == 1 && simRank(s.unit[i].type) != 1 && s.unit[i].type) printf(" %d:%d@%d,%d", i, simAlive(&s.unit[i]) ? s.unit[i].hp : 0, s.unit[i].sx, s.unit[i].sy);
				printf("\n");
			}
			if (!simAlive(&s.unit[f]) || !alive1) { printf("fight over at %.1f s: target %s, %d of ours standing\n", t / (double)SIM_HZ, simAlive(&s.unit[f]) ? "alive" : "dead", alive1); break; }
		}
		if (campaign && !mpFor(slot)) ai.keep[1] = mp.layer ? mp.layer : planKeep;   /* the bridge layer (tests/plans.h), else the general goal player's fetcher */
		{	static int on1 = -1;                           /* while a bridge is laid our computer player spends nothing for the side: the pieces are paid for as they go down */
			if (t == 0) on1 = ai.on[1];
			if (campaign && !mpFor(slot) && on1 > 0) ai.on[1] = mp.layer || planDigging ? 0 : on1;   /* nor while the goal player digs its leader out (it has the one worker) */
		}
		if (campaign && getenv("SWEEP_FORCE")) { for (p = 1; p <= 8; p++) ai.on[p] = 0; forceStep(&s, &v, t); }
		if (campaign && getenv("SWEEP_GURUS") && t == 2 * SIM_HZ) {   /* Shama'Li 7: nine Gurus (type 51) of player 1 put round the place, as if trained (the goal player's work) */
			int x, y, n = 0;
			for (i = 0; i < s.nUnit; i++) n += simAlive(&s.unit[i]) && s.unit[i].type == 51 && s.unit[i].sx >= 62 && s.unit[i].sx <= 70 && s.unit[i].sy >= 29 && s.unit[i].sy <= 37;
			for (y = 29; y <= 37 && n < 9; y++) for (x = 62; x <= 70 && n < 9; x++) n += simAddUnit(&s, 51, 1, x, y) >= 0;
			printf("%-34s   Gurus round the place: %d\n", map, n);
		}
		if (getenv("SWEEP_LAY") && t % (10 * SIM_HZ) == SIM_HZ) {   /* "x,y x,y": player 1's first free unit that may lays a bridge piece at each */
			const char *q = getenv("SWEEP_LAY"); int x, y, j;
			while (q && sscanf(q, "%d,%d", &x, &y) == 2) {
				int done = 0;
				for (j = 0; j < w.nThing; j++) if (w.thing[j].kind == THING_BRIDGE && w.thing[j].x / WORLD_SQ == x && w.thing[j].y / WORLD_SQ == y) done = 1;
				for (j = 0; !done && j < s.nUnit; j++) { const Unit *u = &s.unit[j]; int r;
					if (u->owner != 1 || !simAlive(u) || u->recruit || u->job) continue;
					r = simMayLay(&s, j, PIECE_BRIDGE);
					if (r == SIM_NEED_RESOURCES && s.resources[1] < 2000) { s.resources[1] = 2000; r = simMayLay(&s, j, PIECE_BRIDGE); }   /* what gathering would have brought: the forced test pays */
					if (t < 2 * SIM_HZ) printf("  lay: unit %d type %d may lay a bridge: %d\n", j, u->type, r);
					if (r) continue;
					r = simOrderLay(&s, 1, j, PIECE_BRIDGE, x, y); printf("  %u s: unit %d lays a bridge at %d,%d: %d\n", t / SIM_HZ, j, x, y, r); break; }
				if (!done) break;                            /* one at a time, in order */
				q = strchr(q, ' '); if (q) q++;
			}
		}
		if (getenv("SWEEP_REACH_AT") && t == (uint32_t)atoi(getenv("SWEEP_REACH_AT")) * SIM_HZ) {   /* the reach map of SWEEP_REACH's unit again, later on */
			int u = atoi(getenv("SWEEP_REACH") ? getenv("SWEEP_REACH") : "0"), x, y;
			printf("  reach at %u s of unit %d at %d,%d:\n", t / SIM_HZ, u, s.unit[u].sx, s.unit[u].sy);
			for (y = 1; y < w.gh; y += 3) {
				for (x = 1; x < w.gw; x += 3) {
					int k = y * w.gw + x, c = (w.ground[k] & GROUND_WATER) && w.blocked[k] ? '~' : w.blocked[k] ? '#' : simPathLength(&s, u, x, y) >= 0 ? '+' : '.';
					if (abs(x - s.unit[u].sx) <= 1 && abs(y - s.unit[u].sy) <= 1) c = '@';
					putchar(c);
				}
				putchar('\n');
			}
		}
		if (getenv("SWEEP_JOINED") && t == (uint32_t)(getenv("SWEEP_REACH_AT") ? atoi(getenv("SWEEP_REACH_AT")) : 0) * SIM_HZ) {   /* "x,y x,y ...": which squares the first one's land (every open square, no search limit) joins */
			static uint8_t seen[1 << 18]; static int st[1 << 18]; int top = 0, x0, y0, x, y; const char *q = getenv("SWEEP_JOINED");
			memset(seen, 0, sizeof seen);
			if (sscanf(q, "%d,%d", &x0, &y0) == 2 && w.gw * w.gh <= (1 << 18)) {
				seen[y0 * w.gw + x0] = 1; st[top++] = y0 * w.gw + x0;
				while (top) { int k = st[--top], cx = k % w.gw, cy = k / w.gw, dx, dy;
					for (dy = -1; dy <= 1; dy++) for (dx = -1; dx <= 1; dx++) { int nx = cx + dx, ny = cy + dy, j = ny * w.gw + nx;
						if (nx < 0 || ny < 0 || nx >= w.gw || ny >= w.gh || seen[j] || w.blocked[j]) continue;
						seen[j] = 1; st[top++] = j; } }
				{ int n = 0, k; for (k = 0; k < w.gw * w.gh; k++) n += seen[k]; printf("  joined at %u s: %d squares join %d,%d (blocked there: %d)\n", t / SIM_HZ, n, x0, y0, w.blocked[y0 * w.gw + x0]); }
				while ((q = strchr(q, ' '))) { q++; if (sscanf(q, "%d,%d", &x, &y) == 2) { int dx, dy, near = 0;
					for (dy = -3; dy <= 3; dy++) for (dx = -3; dx <= 3; dx++) if (x + dx >= 0 && y + dy >= 0 && x + dx < w.gw && y + dy < w.gh) near |= seen[(y + dy) * w.gw + x + dx];
					printf("  joined at %u s: %d,%d to %d,%d: %s\n", t / SIM_HZ, x0, y0, x, y, near ? "yes" : "no"); } }
			}
		}
		if (getenv("SWEEP_SPELLS") && t % (300 * SIM_HZ) == 0)   /* player 1's casters: the spells each knows and may learn, its mana; what is discovered */
			for (i = 0; i < s.nUnit; i++) { const Unit *u = &s.unit[i];
				if (u->owner == 1 && simAlive(u) && !u->recruit && (simKnownSpells(&s, i) || simLearnable(&s, i) || s.stats[u->type].mana))
					printf("  %u s: unit %d type %d knows %x may learn %x mana %d; discovered %x influence %ld resources %ld\n", t / SIM_HZ, i, u->type, (unsigned)simKnownSpells(&s, i), (unsigned)simLearnable(&s, i), u->mana, (unsigned)s.discovered[1], (long)s.influence[1], (long)s.resources[1]); }
		aiStep(&ai, &s);
		if (getenv("SWEEP_FERRY") && t % (2 * SIM_HZ) == 0)   /* where each Ferry is */
			for (i = 0; i < s.nUnit; i++) if (s.unit[i].ferry && simAlive(&s.unit[i])) printf("  %u s: ferry %d at %d,%d way %d wait %d riders %d owner %d\n", t / SIM_HZ, i, s.unit[i].sx, s.unit[i].sy, s.unit[i].ferry - 1, s.unit[i].ferryWait, simPassengers(&s.unit[i]), s.unit[i].owner);
		if (campaign && !getenv("SWEEP_NO_PLAN") && !getenv("SWEEP_FORCE") && !mpStep(&s, &mp, &v, slot, 1)) planStep(&s, &v, 1);   /* the human's side plays the goals */
		simStep(&s);
		if (getenv("SWEEP_TRACE")) {                   /* each fallen unit of player 1: who stood nearest */
			static uint8_t was[4096];
			for (i = 0; i < s.nUnit && i < 4096; i++) {
				const Unit *u = &s.unit[i]; int k, best = -1; long bd = 0;
				int alive = simAlive(u);
				if (t == 0) { was[i] = (uint8_t)alive; continue; }
				if (u->owner != 1 || !was[i] || alive) { was[i] = (uint8_t)alive; continue; }
				was[i] = 0;
				for (k = 0; k < s.nUnit; k++) {
					const Unit *o = &s.unit[k]; long d;
					if (!simAlive(o) || o->owner == 1) continue;
					d = (long)(o->sx - u->sx) * (o->sx - u->sx) + (long)(o->sy - u->sy) * (o->sy - u->sy);
					if (best < 0 || d < bd) { best = k; bd = d; }
				}
				printf("  %u s: player 1 lost unit %d type %d (rank %d) at %d,%d; nearest other: %d type %d owner %d at %d,%d\n", t / SIM_HZ, i, u->type, simRank(u->type), u->sx, u->sy,
				       best, best >= 0 ? s.unit[best].type : -1, best >= 0 ? s.unit[best].owner : -1, best >= 0 ? s.unit[best].sx : -1, best >= 0 ? s.unit[best].sy : -1);
				if (u->hitBy) { const Unit *h = &s.unit[u->hitBy - 1]; printf("      last hurt by unit %d type %d owner %d at %d,%d%s\n", u->hitBy - 1, h->type, h->owner, h->sx, h->sy, simAlive(h) ? "" : " (dead)"); }
			}
		}
		if (getenv("SWEEP_RECRUITS") && s.tick % (60 * SIM_HZ) == 0) { int j; printf("  recruits %u s:", s.tick / SIM_HZ); for (j = 0; j < s.nUnit; j++) if (s.unit[j].recruit && simAlive(&s.unit[j])) printf(" %d(type %d owner %d)", j, s.unit[j].type, s.unit[j].owner); printf("\n"); }
		if (getenv("SWEEP_WATCH") && s.tick % ((getenv("SWEEP_WATCH_EVERY") ? atoi(getenv("SWEEP_WATCH_EVERY")) : 15 * SIM_HZ)) == 0) { const Unit *u = &s.unit[atoi(getenv("SWEEP_WATCH"))]; printf("  watch %u s: at %d,%d job %d site %d target %d path %d goal %d,%d owner %d state %d hp %d spells %x recruit %d\n", s.tick / SIM_HZ, u->sx, u->sy, u->job, u->site, u->target, u->npath, u->npath ? u->path[0][0] : -1, u->npath ? u->path[0][1] : -1, u->owner, u->state, u->hp, u->spells, u->recruit); if (u->site) { const Site *st = &s.site[u->site - 1]; printf("        site %d: state %d type %d at %d,%d owner %d\n", u->site - 1, st->state, st->type, st->sx, st->sy, st->owner); } }
		if (getenv("SWEEP_CENSUS") && s.tick % (60 * SIM_HZ) == 0) {   /* player 1 each minute: resources, units by type, buildings by type */
			int n[96] = { 0 }, b[32] = { 0 }, k;
			for (k = 0; k < s.nUnit; k++) if (s.unit[k].owner == 1 && simAlive(&s.unit[k]) && s.unit[k].type < 96) n[s.unit[k].type]++;
			for (k = 0; k < w.nThing; k++) if (w.thing[k].kind == THING_BUILDING && w.thing[k].owner == 1 && !w.thing[k].hidden && w.thing[k].type < 32) b[w.thing[k].type]++;
			printf("  census %u s: res %ld units", t / SIM_HZ, (long)s.resources[1]);
			for (k = 0; k < 96; k++) if (n[k]) printf(" %d:%d", k, n[k]);
			printf(" | buildings");
			for (k = 0; k < 32; k++) if (b[k]) printf(" %d:%d", k, b[k]);
			printf("\n");
		}
		if (check(&s, s.tick)) { printf("%-26s broken after %u s (above)\n", map, t / SIM_HZ); return 1; }
		if (campaign && s.tick % SIM_HZ == 0 && victoryStep(&v, &s, 1) != GAME_ON) break;
		for (p = 1; p <= 8; p++) if (s.resources[p] < 0) { printf("%-26s player %d has %ld resources after %u s\n", map, p, (long)s.resources[p], t / SIM_HZ); return 1; }
		for (i = 0; i < s.nUnit; i++) {
			const Unit *u = &s.unit[i];
			if (u->state != UNIT_ALIVE || !u->npath || u->sx != sx[i] || u->sy != sy[i]) { sx[i] = u->sx; sy[i] = u->sy; moved[i] = s.tick; continue; }
			if (s.tick - moved[i] > STUCK) {
				printf("%-26s unit %d (type %d, owner %d) stuck at %d,%d for %d s with a path of %d (job %d) after %u s\n",
				       map, i, u->type, u->owner, u->sx, u->sy, STUCK / SIM_HZ, u->npath, u->job, t / SIM_HZ);
				{ int q; printf("    in %d,%d-%d,%d entering %d next %d,%d path end %d,%d first step %d,%d\n", u->in[0], u->in[1], u->in[2], u->in[3], u->entering, u->nx, u->ny, u->path[0][0], u->path[0][1], u->path[u->npath - 1][0], u->path[u->npath - 1][1]);
				  for (q = 0; q < s.nUnit; q++) { const Unit *o = &s.unit[q]; if (o->state == UNIT_ALIVE && abs(o->sx - u->sx) <= 4 && abs(o->sy - u->sy) <= 4) printf("    unit %d type %d owner %d at %d,%d npath %d job %d recruit %d in %d,%d next %d,%d\n", q, o->type, o->owner, o->sx, o->sy, o->npath, o->job, o->recruit, o->in[0], o->in[1], o->npath ? o->path[o->npath - 1][0] : -1, o->npath ? o->path[o->npath - 1][1] : -1); } }
				return 1;
			}
		}
	}
	{
		int units = 0, fallen = 0, buildings = 0;
		for (i = 0; i < s.nUnit; i++) { units += s.unit[i].state == UNIT_ALIVE; fallen += s.unit[i].state == UNIT_DEAD; }
		for (i = 0; i < w.nThing; i++) buildings += w.thing[i].kind == THING_BUILDING && simComplete(&s, i);
		printf("%-26s ok: %d min, %d units up, %d fallen, %d buildings, %d hits\n", map, minutes, units, fallen, buildings, (int)s.hits);
		if (getenv("SWEEP_END_DUMP")) {                    /* what player 1 has at the end, and what its workers may train */
			for (i = 0; i < w.nThing; i++) if (w.thing[i].kind == THING_BRIDGE) printf("  end: bridge %d at %d,%d frame %d owner %d\n", i, w.thing[i].x / WORLD_SQ, w.thing[i].y / WORLD_SQ, w.thing[i].frame, w.thing[i].owner);
			for (i = 0; i < s.nUnit; i++) if (simIsVehicle(s.unit[i].type) && s.unit[i].state != UNIT_DEAD) printf("  end: vehicle %d type %d owner %d at %d,%d facing %d\n", i, s.unit[i].type, s.unit[i].owner, s.unit[i].sx, s.unit[i].sy, s.unit[i].facing);
			for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner > 1 && s.unit[i].owner < 9 && simAlive(&s.unit[i])) printf("  end: foe %d owner %d type %d hp %d at %d,%d target %d\n", i, s.unit[i].owner, s.unit[i].type, s.unit[i].hp, s.unit[i].sx, s.unit[i].sy, s.unit[i].target);
			for (i = 0; i < w.nThing; i++) if (w.thing[i].kind == THING_BUILDING && w.thing[i].owner == 1) printf("  end: building type %d at %d,%d finished %d\n", w.thing[i].type, w.thing[i].x / WORLD_SQ, w.thing[i].y / WORLD_SQ, simComplete(&s, i));
			for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner == 1 && simAlive(&s.unit[i])) {
				int kinds[4], n = simTrainKinds(&s, i, kinds), k, r = simOrderTrain(&s, 1, i, TRAIN_WARRIOR);
				printf("  end: unit %d type %d job %d site %d: %d kinds", i, s.unit[i].type, s.unit[i].job, s.unit[i].site, n);
				for (k = 0; k < n; k++) printf(" %d", kinds[k]);
				printf("; train warrior gives %d\n", r);
				if (s.stats[s.unit[i].type].group == 2) { int role; printf("  end: may build:"); for (role = 0; role < 6; role++) printf(" %d=%d", role, simMayBuild(&s, i, 12 + role)); printf("\n"); }
			}
		}
		if (campaign && v.state == GAME_ON) {             /* how far it got */
			int nf = 0, left = 0, fx = -1, fy = -1, own = 0, ld = -1;
			for (i = 0; i < s.nUnit; i++) {
				const Unit *u = &s.unit[i];
				if (!simAlive(u) || u->recruit) continue;
				if (u->owner == 1) { own++; nf += planFighter(&s, u); if (!simIsVehicle(u->type) && s.stats[u->type].group == 1) ld = i; }
				else if (u->owner >= 1 && u->owner <= 8 && planHuntable(&s, &v, u)) { if (!left++) { fx = u->sx; fy = u->sy; } }
			}
			printf("%-26s   open: player 1 has %d units (%d fighters), %ld resources, leader at %d,%d (mark %d,%d); %d targets left (one at %d,%d)\n", map, own, nf, (long)s.resources[1],
			       ld >= 0 ? s.unit[ld].sx : -1, ld >= 0 ? s.unit[ld].sy : -1, v.markX, v.markY, left, fx, fy);
		}
		if (campaign && v.state == GAME_LOST) {           /* why */
			int mine = 0, leaders = 0, key = 0, edge = 0;
			for (i = 0; i < s.nUnit; i++) {
				const Unit *u = &s.unit[i];
				if (!simAlive(u)) continue;
				if (u->owner == 1 && !u->recruit && s.stats[u->type].group != 11) { mine++; leaders += simRank(u->type) == 1; }
				if (u->type == v.goals.keyType) key++;
				if (v.goals.edgeRace >= 0 && (u->sx == 0 || u->sy == 0 || u->sx == w.gw - 1 || u->sy == w.gh - 1) && u->type >= 12 && u->type < 52 && (u->type - 12) / 10 == v.goals.edgeRace) edge++;
			}
			printf("%-26s   lost: player 1 has %d units, %d leaders (had one: %d), lost %ld (limit %d), key units %d (of %d), escapes %d\n",
			       map, mine, leaders, v.leader[1], (long)s.lost[1], v.goals.lossLimit, key, v.goals.keyPresent, edge);
		}
		if (campaign && v.state == GAME_ON && getenv("SWEEP_FORCE")) printf("%-26s   unmet: %s\n", map, victoryUnmet());
		if (campaign) printf("%-26s   mission %d.%d: %s after %u s | %s\n", map, slot / 7 + 1, slot % 7 + 1, v.state == GAME_WON ? "WON" : v.state == GAME_LOST ? "lost" : "open", t / SIM_HZ, goal);
	}
	aiFree(&ai); simFree(&s); worldFree(&w);
	return 0;
}

/* Why square (x, y) is blocked: water, crystal pods, a wall, a building (its type) or none known. */
static void whyBlocked(const Sim *s, int x, int y, char *out, size_t n)
{
	const World *w = s->world;
	uint8_t g = w->ground[y * w->gw + x];
	int i;
	snprintf(out, n, "%s%s", g & GROUND_WATER ? "water " : "", g & GROUND_CRYSTAL ? "crystal " : "");
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		int bx = t->x / WORLD_SQ, by = t->y / WORLD_SQ, bw = 1, bh = 1;
		if (t->kind == THING_GONE) continue;
		if (t->kind == THING_BUILDING) { bw = s->bstats[t->type].w; bh = s->bstats[t->type].h; }
		if (x < bx || y < by || x >= bx + bw || y >= by + bh) continue;
		if (t->kind == THING_BUILDING || t->kind == THING_WALL || t->kind == THING_BRIDGE) {
			size_t l = strlen(out);
			snprintf(out + l, n - l, "%s type %d (owner %d, at %d,%d, %dx%d) ", t->kind == THING_BUILDING ? "building" : t->kind == THING_WALL ? "wall" : "bridge", t->type, t->owner, bx, by, bw, bh);
		}
	}
	if (!*out) snprintf(out, n, "nothing known");
}

static void startReport(const Sim *s, const char *map)
{
	const World *w = s->world;
	int i;
	char why[400];
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int inside = u->in[2] && u->sx >= u->in[0] && u->sy >= u->in[1] && u->sx < u->in[2] && u->sy < u->in[3];
		if (u->state != UNIT_ALIVE || inside || (u->swims ? (w->ground[u->sy * w->gw + u->sx] & GROUND_WATER) : !w->blocked[u->sy * w->gw + u->sx] || (u->amphib && (w->ground[u->sy * w->gw + u->sx] & GROUND_WATER)))) continue;
		whyBlocked(s, u->sx, u->sy, why, sizeof why);
		printf("%-26s   unit %d type %d owner %d at %d,%d%s: %s\n", map, i, u->type, u->owner, u->sx, u->sy, u->swims ? " (swims)" : "", why);
	}
}

static int byName(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

int main(int argc, char **argv)
{
	static char names[MAXMAPS][64];
	int n = 0, i, minutes = 10, running = 0, next = 0, failed = 0, jobs = (int)sysconf(_SC_NPROCESSORS_ONLN);
	pid_t pid[MAXMAPS]; time_t started[MAXMAPS];
	if (argc < 2) { fprintf(stderr, "usage: sweep WARWIND_DIR [MINUTES] [MAP...]\n"); return 2; }
	if (argc > 2) minutes = atoi(argv[2]) > 0 ? atoi(argv[2]) : 10;
	if (argc > 3) for (i = 3; i < argc && n < MAXMAPS; i++) snprintf(names[n++], sizeof names[0], "%s", argv[i]);
	else {
		char path[1100]; DIR *d; struct dirent *e;
		for (i = 0; i < 28; i++) snprintf(names[n++], sizeof names[0], "SCENARIO/LEVELS.DAT:%d", i);
		snprintf(path, sizeof path, "%s/Data/NETWORK", argv[1]);
		if ((d = opendir(path))) {
			int first = n;
			while ((e = readdir(d)) && n < MAXMAPS)
				if (!strncmp(e->d_name, "LEVEL", 5) && strstr(e->d_name, ".LVL")) snprintf(names[n++], sizeof names[0], "NETWORK/%.48s", e->d_name);
			closedir(d);
			qsort(names[first], (size_t)(n - first), sizeof names[0], byName);
		}
	}
	if (jobs < 1) jobs = 1;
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
					if (WIFSIGNALED(st)) { printf("%-26s CRASHED (signal %d)\n", names[i], WTERMSIG(st)); failed++; }
					else if (WEXITSTATUS(st)) failed++;
				}
				continue;
			}
			for (i = 0; i < next; i++)
				if (pid[i] > 0 && time(NULL) - started[i] > HANG_SECONDS) { printf("%-26s HUNG (no end after %d s)\n", names[i], HANG_SECONDS); kill(pid[i], SIGKILL); }
			{ struct timespec ts = { 0, 50000000L }; nanosleep(&ts, NULL); }
		}
	}
	printf("sweep: %d maps, %d failed\n", n, failed);
	return failed ? 1 : 0;
}
