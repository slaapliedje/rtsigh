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
		int inside = u->in[2] && u->sx >= u->in[0] && u->sy >= u->in[1] && u->sx < u->in[2] && u->sy < u->in[3];
		inside |= u->out[2] && u->sx >= u->out[0] && u->sy >= u->out[1] && u->sx < u->out[2] && u->sy < u->out[3];
		if (!inside && (u->swims ? !(w->ground[u->sy * w->gw + u->sx] & GROUND_WATER) : w->blocked[u->sy * w->gw + u->sx] && u->amphib != 2 && !(u->amphib && (w->ground[u->sy * w->gw + u->sx] & GROUND_WATER)))) { printf("tick %u: unit %d (type %d owner %d) stands on a blocked square %d,%d (in %d,%d-%d,%d entering %d job %d site %d npath %d nx %d)\n", tick, i, u->type, u->owner, u->sx, u->sy, u->in[0], u->in[1], u->in[2], u->in[3], u->entering, u->job, u->site, u->npath, u->nx); return 1; }
	}
	return 0;
}
#endif
