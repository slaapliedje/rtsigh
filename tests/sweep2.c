#define _POSIX_C_SOURCE 200809L
/* sweep2 WARWIND2_DIR [MINUTES] [MAP...]: loads every War Wind II map (the 58 of
 * SCENARIO/LEVELS/LEVELS.DAT and those in DATA/NETWORK), or the maps named, and lets every side's
 * fighters go for the nearest enemy for MINUTES of game time (default 3): there are no computer
 * players for War Wind II yet, so this is only a fight everywhere at once. Each step it checks the
 * rules in check.h. Each map runs in a process of its own, several at once; a crash or a hang (no
 * end after five real minutes) is reported and the sweep goes on. Prints one line a map and exits
 * 1 if any map failed. Uses your own War Wind II data. */
#include "../engine/sim.h"
#include "../engine/ww2exe.h"
#include "check.h"
#include <dirent.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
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

static int sweepMap(const char *dir, const char *map, int minutes)
{
	static World w; static Sim s;
	static int sx[4096], sy[4096]; static uint32_t moved[4096];
	char err[256], exe[1024];
	int i, j, start = 0, left = 0, stuck = 0;
	uint32_t t, steps = (uint32_t)minutes * 60 * SIM_HZ;
	if (worldLoad(&w, dir, map, err, sizeof err)) { printf("%-34s cannot load: %s\n", map, err); return 1; }
	if (w.game != 2) { printf("%-34s not a War Wind II folder\n", map); return 1; }
	if (ww2ExeFind(dir, exe, sizeof exe)) { printf("%-34s no WARWIND2.EXE\n", map); return 1; }
	if (simInit(&s, &w, exe)) { printf("%-34s simulation would not start\n", map); return 1; }
	if (getenv("SWEEP_SEED")) s.rng += (uint32_t)atoi(getenv("SWEEP_SEED")) * 2654435761u;
	if (s.capUnit > 4096) { printf("%-34s too many units for the sweep\n", map); return 1; }
	for (i = 0; i < s.capUnit; i++) { sx[i] = sy[i] = -1; moved[i] = 0; }
	for (i = 0; i < s.nUnit; i++) start += simAlive(&s.unit[i]);
	if (check(&s, 0)) { printf("%-34s broken at the start (above)\n", map); return 1; }
	for (t = 0; t < steps; t++) {
		if (t % SIM_HZ == 0)
			for (i = 0; i < s.nUnit; i++) {
				const Unit *u = &s.unit[i]; int best = -1, bd = 0;
				if (u->state != UNIT_ALIVE || !u->owner || u->owner > 8 || u->target || !(s.stats[u->type].melee || s.stats[u->type].ranged)) continue;
				for (j = 0; j < s.nUnit; j++) {
					int d;
					if (!s.unit[j].owner || !simHostile(&s, u, &s.unit[j])) continue;
					d = cheb2(u, &s.unit[j]);
					if (best < 0 || d < bd) { best = j; bd = d; }
				}
				if (best >= 0) simUnitAttack(&s, i, best);
			}
		simStep(&s);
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
	for (i = 0; i < s.nUnit; i++) left += simAlive(&s.unit[i]);
	printf("%-34s %-22.22s %4d units, %4d after %d min; %5u hits %5u misses %4u fell; %d stood a minute\n", map, w.title, start, left, minutes, (unsigned)s.hits, (unsigned)s.misses, (unsigned)s.deaths, stuck);
	return 0;
}

static int byName(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

int main(int argc, char **argv)
{
	static char names[MAXMAPS][64];
	int n = 0, i, minutes = 3, running = 0, next = 0, failed = 0, jobs = (int)sysconf(_SC_NPROCESSORS_ONLN);
	pid_t pid[MAXMAPS]; time_t started[MAXMAPS];
	if (argc < 2) { fprintf(stderr, "usage: sweep2 WARWIND2_DIR [MINUTES] [MAP...]\n"); return 2; }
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
	printf("sweep2: %d maps, %d failed\n", n, failed);
	return failed ? 1 : 0;
}
