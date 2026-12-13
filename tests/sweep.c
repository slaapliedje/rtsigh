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
	}
	if (aiInit(&ai, &s, -1, NULL, NULL, NULL)) { printf("%-26s computer players would not start\n", map); return 1; }
	if (campaign) simHeroMission(&s, exe, slot + 1);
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
	if (getenv("SWEEP_DUMP")) {                         /* what each side starts with */
		if (getenv("SWEEP_PATH")) { int u = atoi(getenv("SWEEP_PATH")), tx, ty; const char *q = getenv("SWEEP_TO"); while (q && sscanf(q, "%d,%d", &tx, &ty) == 2) { printf("path unit %d to %d,%d: %d\n", u, tx, ty, simPathLength(&s, u, tx, ty)); q = strchr(q, ' '); if (q) q++; } }
		for (i = 0; i < w.nThing; i++) if (w.thing[i].kind == THING_FEATURE && s.item[i]) printf("item %d kind %d at %d,%d\n", i, s.item[i], w.thing[i].x / WORLD_SQ, w.thing[i].y / WORLD_SQ);
		for (i = 0; i < s.nUnit; i++) {
			const Unit *u = &s.unit[i];
			if (simAlive(u)) printf("unit %3d owner %2d type %2d group %2d hp %3d at %3d,%3d flags %d squad %d%s\n", i, u->owner, u->type, s.stats[u->type].group, u->hp, u->sx, u->sy, u->sflags, u->squad, u->recruit ? " recruit" : "");
		}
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
		if (campaign && !mpFor(slot)) ai.keep[1] = planKeep;   /* the general goal player's fetcher */
		aiStep(&ai, &s);
		if (campaign && !getenv("SWEEP_NO_PLAN") && !mpStep(&s, &mp, &v, slot, 1)) planStep(&s, &v, 1);   /* the human's side plays the goals */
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
		if (getenv("SWEEP_WATCH") && s.tick % ((getenv("SWEEP_WATCH_EVERY") ? atoi(getenv("SWEEP_WATCH_EVERY")) : 15 * SIM_HZ)) == 0) { const Unit *u = &s.unit[atoi(getenv("SWEEP_WATCH"))]; printf("  watch %u s: at %d,%d job %d site %d target %d path %d goal %d,%d\n", s.tick / SIM_HZ, u->sx, u->sy, u->job, u->site, u->target, u->npath, u->npath ? u->path[0][0] : -1, u->npath ? u->path[0][1] : -1); if (u->site) { const Site *st = &s.site[u->site - 1]; printf("        site %d: state %d type %d at %d,%d owner %d\n", u->site - 1, st->state, st->type, st->sx, st->sy, st->owner); } }
		if (check(&s, s.tick)) { printf("%-26s broken after %u s (above)\n", map, t / SIM_HZ); return 1; }
		if (campaign && s.tick % SIM_HZ == 0 && victoryStep(&v, &s, 1) != GAME_ON) break;
		for (p = 1; p <= 8; p++) if (s.resources[p] < 0) { printf("%-26s player %d has %ld resources after %u s\n", map, p, (long)s.resources[p], t / SIM_HZ); return 1; }
		for (i = 0; i < s.nUnit; i++) {
			const Unit *u = &s.unit[i];
			if (u->state != UNIT_ALIVE || !u->npath || u->sx != sx[i] || u->sy != sy[i]) { sx[i] = u->sx; sy[i] = u->sy; moved[i] = s.tick; continue; }
			if (s.tick - moved[i] > STUCK) {
				printf("%-26s unit %d (type %d, owner %d) stuck at %d,%d for %d s with a path of %d (job %d) after %u s\n",
				       map, i, u->type, u->owner, u->sx, u->sy, STUCK / SIM_HZ, u->npath, u->job, t / SIM_HZ);
				return 1;
			}
		}
	}
	{
		int units = 0, fallen = 0, buildings = 0;
		for (i = 0; i < s.nUnit; i++) { units += s.unit[i].state == UNIT_ALIVE; fallen += s.unit[i].state == UNIT_DEAD; }
		for (i = 0; i < w.nThing; i++) buildings += w.thing[i].kind == THING_BUILDING && simFinished(&s, i);
		printf("%-26s ok: %d min, %d units up, %d fallen, %d buildings, %d hits\n", map, minutes, units, fallen, buildings, (int)s.hits);
		if (getenv("SWEEP_END_DUMP")) {                    /* what player 1 has at the end, and what its workers may train */
			for (i = 0; i < s.nUnit; i++) if (s.unit[i].owner > 1 && s.unit[i].owner < 9 && simAlive(&s.unit[i])) printf("  end: foe %d owner %d type %d hp %d at %d,%d target %d\n", i, s.unit[i].owner, s.unit[i].type, s.unit[i].hp, s.unit[i].sx, s.unit[i].sy, s.unit[i].target);
			for (i = 0; i < w.nThing; i++) if (w.thing[i].kind == THING_BUILDING && w.thing[i].owner == 1) printf("  end: building type %d at %d,%d finished %d\n", w.thing[i].type, w.thing[i].x / WORLD_SQ, w.thing[i].y / WORLD_SQ, simFinished(&s, i));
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
