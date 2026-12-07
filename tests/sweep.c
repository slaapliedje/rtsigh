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

static int sweepMap(const char *dir, const char *map, int minutes)
{
	static World w; static Sim s; static Ai ai;
	char err[256], exe[1024];
	Scenario sc;
	int p, i, slot = -1, sx[SIM_SPARE_UNITS * 4], sy[SIM_SPARE_UNITS * 4];
	uint32_t moved[SIM_SPARE_UNITS * 4], t, steps = (uint32_t)minutes * 60 * SIM_HZ;
	if (worldLoadWW1(&w, dir, map, err, sizeof err)) { printf("%-26s cannot load: %s\n", map, err); return 1; }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&s, &w, exe)) { printf("%-26s simulation would not start\n", map); return 1; }
	for (p = 1; p <= 8; p++) s.resources[p] = 4000;
	if (sscanf(map, "SCENARIO/LEVELS.DAT:%d", &slot) == 1) {
		long res[9], inf[9];
		if (!ww1ExeCampaignStart(exe, slot / 7, slot % 7, res, inf)) for (p = 1; p <= 8; p++) { s.resources[p] = res[p]; s.influence[p] = inf[p]; }
	} else if (scenarioFind(dir, map, &sc)) for (p = 1; p <= 8; p++) { s.resources[p] = sc.resources[p]; s.influence[p] = sc.influence[p]; s.ally[p] = (uint8_t)(sc.alliance[p] & ~(1u << (p - 1))); }
	if (aiInit(&ai, &s, -1, NULL, NULL, NULL)) { printf("%-26s computer players would not start\n", map); return 1; }
	if (s.capUnit > (int)(sizeof moved / sizeof *moved)) { printf("%-26s too many units for the sweep\n", map); return 1; }
	for (i = 0; i < s.capUnit; i++) { sx[i] = -1; sy[i] = -1; moved[i] = 0; }
	if (check(&s, 0)) { printf("%-26s broken at the start (above); every unit on a blocked square:\n", map); startReport(&s, map); return 1; }
	for (t = 0; t < steps; t++) {
		aiStep(&ai, &s); simStep(&s);
		if (check(&s, s.tick)) { printf("%-26s broken after %u s (above)\n", map, t / SIM_HZ); return 1; }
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
