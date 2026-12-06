/* simtest WARWIND_DIR [MAP]: plays random move and attack orders for every player's units and
 * checks, each step, that no two units hold the same square and that fallen units hold none, then
 * that everyone comes to rest, and that a second run of the same orders ends in the same state.
 * Uses your own War Wind data; prints a summary and exits 1 on a failure. */
#include "../engine/sim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rng = 12345;
static int rnd(int n) { rng = rng * 1103515245u + 12345u; return (int)((rng >> 8) % (uint32_t)n); }

static int check(const Sim *s, uint32_t tick)
{
	const World *w = s->world;
	int i;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		uint16_t me = (uint16_t)(i + 1);
		if (u->state != UNIT_ALIVE) {
			int k;
			for (k = 0; k < w->gw * w->gh; k++) if (s->occ[k] == me) { printf("tick %u: fallen unit %d still holds a square\n", tick, i); return 1; }
			continue;
		}
		if (!u->hp) { printf("tick %u: unit %d alive with no hit points\n", tick, i); return 1; }
		if (s->occ[u->sy * w->gw + u->sx] != me && s->tick > 0) {
			/* units placed on one square by the map share it until one walks away */
			int j, shared = 0;
			for (j = 0; j < s->nUnit; j++) if (j != i && s->unit[j].state == UNIT_ALIVE && s->unit[j].sx == u->sx && s->unit[j].sy == u->sy && !s->unit[j].npath) shared = 1;
			if (!shared || u->npath) { printf("tick %u: unit %d at %d,%d but the square is held by %d\n", tick, i, u->sx, u->sy, s->occ[u->sy * w->gw + u->sx]); return 1; }
		}
		if (u->nx >= 0 && s->occ[u->ny * w->gw + u->nx] != me) { printf("tick %u: unit %d steps into %d,%d held by %d\n", tick, i, u->nx, u->ny, s->occ[u->ny * w->gw + u->nx]); return 1; }
		if (u->swims ? !(w->ground[u->sy * w->gw + u->sx] & GROUND_WATER) : w->blocked[u->sy * w->gw + u->sx]) { printf("tick %u: unit %d stands on a blocked square\n", tick, i); return 1; }
	}
	return 0;
}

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
	for (moving = 0, i = 0; i < s.nUnit; i++) if (s.unit[i].npath && s.unit[i].state == UNIT_ALIVE) moving++;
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

int main(int argc, char **argv)
{
	const char *map;
	if (argc < 2) { fprintf(stderr, "usage: simtest WARWIND_DIR [MAP]\n"); return 2; }
	map = argc > 2 ? argv[2] : "NETWORK/LEVEL50.LVL";
	if (run(argv[1], map, 1) != run(argv[1], map, 0)) { printf("the same orders gave a different game the second time\n"); return 1; }
	printf("same orders, same game: yes\n");
	return 0;
}
