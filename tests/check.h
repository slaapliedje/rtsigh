/* The rules every step of a game must keep, shared by simtest and sweep: no two units on one
 * square, fallen units hold none, nobody alive with no hit points or standing on a blocked
 * square. Prints the first broken rule and returns 1. */
#ifndef CHECK_H
#define CHECK_H
#include <stdio.h>
#include "../engine/sim.h"

static int check(const Sim *s, uint32_t tick)
{
	const World *w = s->world;
	int i;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		uint16_t me = (uint16_t)(i + 1);
		if (u->state == UNIT_WRECK) {                       /* War Wind's wreck: on its square, nobody's, lifeless, still */
			if (u->hp || u->owner || u->nx >= 0 || s->occ[u->sy * w->gw + u->sx] != me) { printf("tick %u: wreck %d has life %d, owner %d, a step %d or not its square (held by %d)\n", tick, i, u->hp, u->owner, u->nx >= 0, s->occ[u->sy * w->gw + u->sx]); return 1; }
			continue;
		}
		if (u->state != UNIT_ALIVE) {
			int k;
			for (k = 0; k < w->gw * w->gh; k++) if (s->occ[k] == me) { printf("tick %u: fallen unit %d still holds a square\n", tick, i); return 1; }
			continue;
		}
		if (!u->hp) { printf("tick %u: unit %d alive with no hit points\n", tick, i); return 1; }
		if (w->game != 2 && (u->type == 8 || u->type == 9)) continue;   /* War Wind's clouds hold no square */
		if (s->occ[u->sy * w->gw + u->sx] != me && s->tick > 0) {
			/* units placed on one square by the map share it until one walks away; a unit stepping
			 * claims the square it steps into first (below), so one on another's square was put
			 * there, and may already have a way to walk off it (War Wind II's corner steps let two
			 * creatures leave 3 Rivers Team's corner) */
			int h = s->occ[u->sy * w->gw + u->sx] - 1;      /* the holder: alive and on this square too */
			int shared = h >= 0 && h < s->nUnit && s->unit[h].state == UNIT_ALIVE && s->unit[h].sx == u->sx && s->unit[h].sy == u->sy;
			if (!shared) { printf("tick %u: unit %d at %d,%d but the square is held by %d\n", tick, i, u->sx, u->sy, s->occ[u->sy * w->gw + u->sx]); return 1; }
		}
		if (u->nx >= 0 && s->occ[u->ny * w->gw + u->nx] != me) { printf("tick %u: unit %d steps into %d,%d held by %d\n", tick, i, u->nx, u->ny, s->occ[u->ny * w->gw + u->nx]); return 1; }
		int inside = u->in[2] && u->sx >= u->in[0] && u->sy >= u->in[1] && u->sx < u->in[2] && u->sy < u->in[3];
		inside |= u->out[2] && u->sx >= u->out[0] && u->sy >= u->out[1] && u->sx < u->out[2] && u->sy < u->out[3];
		if (u->ferry) {                                     /* War Wind's Ferry: two squares by two, each water or free ground */
			int q, bad = u->sx + 1 >= w->gw || u->sy + 1 >= w->gh;
			for (q = 0; q < 4 && !bad; q++) { int k = (u->sy + (q >> 1)) * w->gw + u->sx + (q & 1); if (!(w->ground[k] & GROUND_WATER) && w->blocked[k]) bad = 1; }
			if (bad) { printf("tick %u: unit %d (a ferry) at %d,%d does not fit its four squares\n", tick, i, u->sx, u->sy); return 1; }
		} else if (simBig(u) && u->swims) {                        /* War Wind's Barge: two squares by two, at least two of them water and the others free ground */
			int q, water = 0, bad = u->sx + 1 >= w->gw || u->sy + 1 >= w->gh;
			for (q = 0; q < 4 && !bad; q++) { int k = (u->sy + (q >> 1)) * w->gw + u->sx + (q & 1); if (w->ground[k] & GROUND_WATER) water++; else if (w->blocked[k]) bad = 1; }
			if (bad || water < 2) { printf("tick %u: unit %d (a barge) at %d,%d does not lie on two squares of water and free ground\n", tick, i, u->sx, u->sy); return 1; }
		} else
		if (!inside && (u->swims ? !(w->ground[u->sy * w->gw + u->sx] & GROUND_WATER) : w->blocked[u->sy * w->gw + u->sx] && u->amphib != 2 && !(u->amphib && (w->ground[u->sy * w->gw + u->sx] & GROUND_WATER)))) { printf("tick %u: unit %d (type %d owner %d) stands on a blocked square %d,%d (in %d,%d-%d,%d entering %d job %d site %d npath %d nx %d)\n", tick, i, u->type, u->owner, u->sx, u->sy, u->in[0], u->in[1], u->in[2], u->in[3], u->entering, u->job, u->site, u->npath, u->nx); return 1; }
	}
	return 0;
}
#endif
