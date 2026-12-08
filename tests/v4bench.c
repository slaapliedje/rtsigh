/* v4bench WARWIND_DIR [MAP] [SECONDS] [ai]: plays a map with the same made-up orders on any machine
 * (with "ai": the computer players and, in a campaign mission, its script as well)
 * and prints, for every ten game seconds, a sum of the game's state and the time the steps took.
 * The sums must be the same on the PC and on a 68k machine (byte order, word sizes, alignment);
 * the times say how much of a real second a game second costs there. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../engine/sim.h"
#include "../engine/world.h"
#include "../engine/ai.h"
#include "../engine/scenario.h"
#include "../engine/ww1exe.h"

static uint32_t rng = 12345;
static int rnd(int n) { rng = rng * 1103515245u + 12345u; return (int)((rng >> 16) % (uint32_t)n); }

static uint32_t sum(const Sim *s)
{
	uint32_t h = 2166136261u; int i, k;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		uint32_t v[5] = { (uint32_t)u->x, (uint32_t)u->y, (uint32_t)u->hp, u->state, u->type };
		for (k = 0; k < 5; k++) h = (h ^ v[k]) * 16777619u;
	}
	for (k = 1; k <= 8; k++) h = (h ^ (uint32_t)s->resources[k]) * 16777619u;
	return h;
}

int main(int argc, char **argv)
{
	static World w; static Sim s; static Ai ai; static Scenario sc;
	char err[256], exe[1024];
	const char *map = argc > 2 ? argv[2] : "NETWORK/LEVEL50.LVL";
	int secs = argc > 3 ? atoi(argv[3]) : 60, t, i, p, slot = -1, withAi = argc > 4 && !strcmp(argv[4], "ai");
	clock_t c0, c1, all = 0;
	if (argc < 2) { printf("usage: v4bench WARWIND_DIR [MAP] [SECONDS]\n"); return 2; }
	c0 = clock();
	if (worldLoadWW1(&w, argv[1], map, err, sizeof err)) { printf("%s\n", err); return 2; }
	snprintf(exe, sizeof exe, "%s/WW.EXE", argv[1]);
	if (withAi && strncmp(map, "SCENARIO/", 9)) {         /* scenario maps: races as the game sets them */
		int f = scenarioFind(argv[1], map, &sc);
		worldRaceSwap(&w, exe, f ? sc.race : NULL);
		for (p = 1; p <= 8 && f; p++) if (!sc.type[p]) worldDropPlayer(&w, exe, p);
	}
	if (simInit(&s, &w, exe)) { printf("no tables from %s\n", exe); return 2; }
	if (withAi) {
		for (p = 1; p <= 8; p++) s.resources[p] = 4000;
		if (sscanf(map, "SCENARIO/LEVELS.DAT:%d", &slot) == 1) {
			long res[9], inf[9];
			if (!ww1ExeCampaignStart(exe, slot / 7, slot % 7, res, inf)) for (p = 1; p <= 8; p++) { s.resources[p] = res[p]; s.influence[p] = inf[p]; }
			s.mission = slot % 7; s.human = 1;
		} else if (scenarioFind(argv[1], map, &sc)) for (p = 1; p <= 8; p++) { s.resources[p] = sc.resources[p]; s.influence[p] = sc.influence[p]; s.ally[p] = (uint8_t)(sc.alliance[p] & ~(1u << (p - 1))); }
		if (aiInit(&ai, &s, -1, NULL, NULL, NULL)) { printf("the computer players would not start\n"); return 2; }
		if (slot >= 0) { simHeroMission(&s, exe, slot + 1); if (!simScriptStart(&s, exe, slot + 1)) for (p = 1; p <= 8; p++) if (s.scripted[p] == 1) ai.on[p] = 0; }
	}
	c1 = clock();
	printf("%s: %dx%d squares, %d units, loaded in %ld ms\n", map, w.gw, w.gh, s.nUnit, (long)((c1 - c0) * 1000 / CLOCKS_PER_SEC));
	fflush(stdout);
	c0 = clock();
	for (t = 0; t < SIM_HZ * secs && (!getenv("V4BENCH_STEPS") || t < atoi(getenv("V4BENCH_STEPS"))); t++) {   /* V4BENCH_STEPS=N: stop after N steps (to look at one step with a profiler) */
		if (withAi) aiStep(&ai, &s);
		if (!withAi && t % 90 == 0) {                   /* every 3 s a player orders a group somewhere near, or at the nearest other */
			int owner = 1 + rnd(8), cx = -1, cy = -1, n = 0;
			for (i = 0; i < s.nUnit; i++) {
				Unit *u = &s.unit[i];
				u->selected = u->owner == owner && u->state == UNIT_ALIVE && rnd(2);
				if (u->selected) { n++; if (cx < 0) { cx = u->sx; cy = u->sy; } }
			}
			if (n && rnd(3)) simOrderMove(&s, owner, cx - 12 + rnd(25), cy - 12 + rnd(25));
			else if (n) {
				int best = -1, bd = 0;
				for (i = 0; i < s.nUnit; i++) {
					const Unit *v = &s.unit[i];
					int d = abs(v->sx - cx) + abs(v->sy - cy);
					if (v->owner != owner && v->state == UNIT_ALIVE && (best < 0 || d < bd)) { best = i; bd = d; }
				}
				if (best >= 0) simOrderAttack(&s, owner, best);
			}
		}
		{	/* V4BENCH_SLOW=N: say which steps (with the computer players' part) took more than N microseconds */
			static long slow = -1; clock_t s0 = 0;
			if (slow < 0) slow = getenv("V4BENCH_SLOW") ? atol(getenv("V4BENCH_SLOW")) : 0;
			if (slow) s0 = clock();
			simStep(&s);
			if (slow && (long)((clock() - s0) * 1000000 / CLOCKS_PER_SEC) > slow) printf("slow step %d: %ld us\n", t, (long)((clock() - s0) * 1000000 / CLOCKS_PER_SEC));
		}
		if (getenv("V4BENCH_TRACE") && t < atoi(getenv("V4BENCH_TRACE"))) {   /* every step's sum, to find where two machines part */
			printf("t %d sum %08lx rng %08lx\n", t, (unsigned long)sum(&s), (unsigned long)s.rng);
			if (getenv("V4BENCH_AT") && t == atoi(getenv("V4BENCH_AT")))
				for (i = 0; i < s.nUnit; i++) { const Unit *u = &s.unit[i]; printf(" u%d type %d own %d at %ld,%ld hp %d st %d job %d tgt %d np %d\n", i, u->type, u->owner, (long)u->x, (long)u->y, u->hp, u->state, u->job, u->target, u->npath); }
		}
		if ((t + 1) % (SIM_HZ * 10) == 0) {
			c1 = clock(); all += c1 - c0;
			printf("%4d s: sum %08lx, %d units, %ld ms for 10 game seconds\n", (t + 1) / SIM_HZ, (unsigned long)sum(&s), s.nUnit, (long)((c1 - c0) * 1000 / CLOCKS_PER_SEC));
			fflush(stdout);
			c0 = clock();
		}
	}
	printf("in all %ld ms for %d game seconds\n", (long)(all * 1000 / CLOCKS_PER_SEC), secs);
	return 0;
}
