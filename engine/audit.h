/* Rules a game must keep at every step, checked from outside the simulation (the bots run it
 * inside the real program; tests may too). auditStep() looks the whole state over and returns the
 * first broken rule in words, or NULL. It also watches for units that want to walk and have not
 * left their square for a long time ("stuck"); those are reported once each. Reads only. */
#ifndef AUDIT_H
#define AUDIT_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sim.h"

#define AUDIT_STUCK (45 * SIM_HZ)      /* a path and no step for this long: stuck (ours) */

typedef struct {
	int cap;
	int16_t *sx, *sy;                  /* per unit: where it last was */
	uint32_t *since;                   /* and since which step */
	uint8_t *told;                     /* bit 0: already reported stuck there; bits 1-2: 1 seen, 2 seen first on a blocked square and still there */
	char msg[512];
} Audit;

static void auditFree(Audit *a) { free(a->sx); free(a->sy); free(a->since); free(a->told); memset(a, 0, sizeof *a); }

static const char *auditStep(Audit *a, const Sim *s)
{
	const World *w = s->world;
	int i, k, p;
	if (a->cap < s->capUnit) {                          /* more units than before: more room, all starting now */
		int n = s->capUnit;
		int16_t *x = realloc(a->sx, (size_t)n * sizeof *x), *y; uint32_t *t; uint8_t *d;
		if (!x) return NULL;
		a->sx = x;
		if (!(y = realloc(a->sy, (size_t)n * sizeof *y))) return NULL;
		a->sy = y;
		if (!(t = realloc(a->since, (size_t)n * sizeof *t))) return NULL;
		a->since = t;
		if (!(d = realloc(a->told, (size_t)n))) return NULL;
		a->told = d;
		for (i = a->cap; i < n; i++) { a->sx[i] = a->sy[i] = -1; a->since[i] = s->tick; a->told[i] = 0; }
		a->cap = n;
	}
#define AUDIT_FAIL(...) do { snprintf(a->msg, sizeof a->msg, __VA_ARGS__); return a->msg; } while (0)
	if (s->nUnit > s->capUnit) AUDIT_FAIL("%d units in room for %d", s->nUnit, s->capUnit);
	for (p = 0; p < 9; p++) {
		if (s->resources[p] < 0) AUDIT_FAIL("player %d has %ld resources", p, s->resources[p]);
		if (s->influence[p] < 0 || s->influence[p] > INFLUENCE_MAX) AUDIT_FAIL("player %d has %ld influence", p, s->influence[p]);
	}
	for (k = 0; k < w->gw * w->gh; k++) {               /* every held square is held by a unit that is there */
		const Unit *u;
		if (!s->occ[k]) continue;
		if (s->occ[k] > s->nUnit) AUDIT_FAIL("square %d,%d is held by unit %d of %d", k % w->gw, k / w->gw, s->occ[k] - 1, s->nUnit);
		u = &s->unit[s->occ[k] - 1];
		if (u->state != UNIT_ALIVE && u->state != UNIT_WRECK) AUDIT_FAIL("square %d,%d is held by unit %d (type %d), which is not on the map (state %d)", k % w->gw, k / w->gw, s->occ[k] - 1, u->type, u->state);
		{
			int x = k % w->gw, y = k / w->gw, e = simBig(u);    /* a Truck or Cruiser: two squares by two from where it stands and from where it steps to */
			if ((x >= u->sx && x <= u->sx + e && y >= u->sy && y <= u->sy + e) || (u->nx >= 0 && x >= u->nx && x <= u->nx + e && y >= u->ny && y <= u->ny + e)) continue;
		}
		AUDIT_FAIL("square %d,%d is held by unit %d (type %d), which stands on %d,%d", k % w->gw, k / w->gw, s->occ[k] - 1, u->type, u->sx, u->sy);
	}
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		uint16_t me = (uint16_t)(i + 1);
		int inside, c, moved = u->sx != a->sx[i] || u->sy != a->sy[i];
		if (u->thing < 0 || u->thing >= w->nThing) AUDIT_FAIL("unit %d (type %d) has no picture entry (%d)", i, u->type, u->thing);
		if (u->state == UNIT_ABOARD) {
			if (!u->aboard || u->aboard > s->nUnit) AUDIT_FAIL("unit %d (type %d) is aboard vehicle %d, which is not there", i, u->type, u->aboard - 1);
			for (c = 0; c < SIM_CARGO && s->unit[u->aboard - 1].cargo[c] != me; c++) {}
			if (c == SIM_CARGO) AUDIT_FAIL("unit %d (type %d) is aboard vehicle %d, which does not carry it", i, u->type, u->aboard - 1);
			if (s->unit[u->aboard - 1].state != UNIT_ALIVE) AUDIT_FAIL("unit %d (type %d) is aboard vehicle %d, which is gone (state %d)", i, u->type, u->aboard - 1, s->unit[u->aboard - 1].state);
			continue;
		}
		if (u->state != UNIT_ALIVE) continue;
		if (!u->hp) AUDIT_FAIL("unit %d (type %d) is alive with no hit points", i, u->type);
		if (u->sx < 0 || u->sy < 0 || u->sx >= w->gw || u->sy >= w->gh) AUDIT_FAIL("unit %d (type %d) stands off the map at %d,%d", i, u->type, u->sx, u->sy);
		if (u->nx >= 0 && (u->nx >= w->gw || u->ny < 0 || u->ny >= w->gh)) AUDIT_FAIL("unit %d (type %d) steps off the map to %d,%d", i, u->type, u->nx, u->ny);
		if (w->game != 2 && (u->type == 8 || u->type == 9)) continue;   /* War Wind's clouds hold no square, and drift a square at a time over anything */
		if (s->occ[u->sy * w->gw + u->sx] != me && s->tick > 0) {
			/* units placed on one square by the map share it until one walks away: the holder alive and
			 * on it too (a unit stepping claims the square first, below; tests/check.h has the same) */
			int h = s->occ[u->sy * w->gw + u->sx] - 1;
			int shared = h >= 0 && h < s->nUnit && s->unit[h].state == UNIT_ALIVE && s->unit[h].sx == u->sx && s->unit[h].sy == u->sy;
			if (!shared) AUDIT_FAIL("unit %d (type %d owner %d) is at %d,%d but the square is held by unit %d", i, u->type, u->owner, u->sx, u->sy, s->occ[u->sy * w->gw + u->sx] - 1);
		}
		if (u->nx >= 0 && s->occ[u->ny * w->gw + u->nx] != me) AUDIT_FAIL("unit %d (type %d) steps into %d,%d held by unit %d", i, u->type, u->nx, u->ny, s->occ[u->ny * w->gw + u->nx] - 1);
		inside = u->in[2] && u->sx >= u->in[0] && u->sy >= u->in[1] && u->sx < u->in[2] && u->sy < u->in[3];
		inside |= u->out[2] && u->sx >= u->out[0] && u->sy >= u->out[1] && u->sx < u->out[2] && u->sy < u->out[3];
		if (u->state == UNIT_ALIVE && u->sx >= 0 && u->sy >= 0 && u->sx < w->gw && u->sy < w->gh) {   /* where the map put it is the map's business (a cloud over a wall) */
			if (!(a->told[i] >> 1)) a->told[i] |= (uint8_t)((w->blocked[u->sy * w->gw + u->sx] ? 2 : 1) << 1);
			else if (moved) a->told[i] = (uint8_t)((a->told[i] & 1) | 2);
		}
		if (!inside && (a->told[i] >> 1) != 2 && (u->swims ? !(w->ground[u->sy * w->gw + u->sx] & GROUND_WATER) : w->blocked[u->sy * w->gw + u->sx] && u->amphib != 2 && !(u->amphib && (w->ground[u->sy * w->gw + u->sx] & GROUND_WATER))))
			AUDIT_FAIL("unit %d (type %d owner %d) stands on the blocked square %d,%d", i, u->type, u->owner, u->sx, u->sy);
		for (k = 0; k < u->npath; k++)
			if (u->path[k][0] < 0 || u->path[k][1] < 0 || u->path[k][0] >= w->gw || u->path[k][1] >= w->gh) AUDIT_FAIL("unit %d (type %d) has a path off the map (%d,%d)", i, u->type, u->path[k][0], u->path[k][1]);
		if (u->target > s->nUnit) AUDIT_FAIL("unit %d (type %d) attacks unit %d of %d", i, u->type, u->target - 1, s->nUnit);
		if (u->targetB > w->nThing) AUDIT_FAIL("unit %d (type %d) attacks building %d of %d things", i, u->type, u->targetB - 1, w->nThing);
		if (u->castOn > s->nUnit) AUDIT_FAIL("unit %d (type %d) casts on unit %d of %d", i, u->type, u->castOn - 1, s->nUnit);
		if (u->loads > SIM_LOADS) AUDIT_FAIL("unit %d (type %d) carries %d loads", i, u->type, u->loads);
		if (s->stats[u->type].mana && u->mana > s->stats[u->type].mana) AUDIT_FAIL("unit %d (type %d) has %d mana of %d", i, u->type, u->mana, s->stats[u->type].mana);
		for (c = 0; c < SIM_SLOTS; c++)
			if (u->item[c] && (u->item[c] > w->nThing)) AUDIT_FAIL("unit %d (type %d) carries item %d of %d things", i, u->type, u->item[c] - 1, w->nThing);
		for (c = 0; c < SIM_CARGO; c++) {
			if (!u->cargo[c]) continue;
			if (u->cargo[c] > s->nUnit) AUDIT_FAIL("vehicle %d (type %d) carries unit %d of %d", i, u->type, u->cargo[c] - 1, s->nUnit);
			if (s->unit[u->cargo[c] - 1].state != UNIT_ABOARD || s->unit[u->cargo[c] - 1].aboard != me)
				AUDIT_FAIL("vehicle %d (type %d) carries unit %d, which is not aboard it (state %d)", i, u->type, u->cargo[c] - 1, s->unit[u->cargo[c] - 1].state);
		}
		/* stuck: it has a way to walk and has not left its square */
		if (moved || !u->npath) { a->sx[i] = u->sx; a->sy[i] = u->sy; a->since[i] = s->tick; a->told[i] &= (uint8_t)~1u; }
		else if (!(a->told[i] & 1) && s->tick - a->since[i] >= AUDIT_STUCK) {
			a->told[i] |= 1;
			int h = s->occ[u->path[u->npath - 1][1] * w->gw + u->path[u->npath - 1][0]] - 1;
			const Unit *o = h >= 0 ? &s->unit[h] : NULL;
			AUDIT_FAIL("stuck: unit %d (type %d owner %d job %d) at %d,%d has had a path of %d squares for %d s without a step (next %d,%d held by unit %d: type %d owner %d job %d at %d,%d path %d next %d,%d stepping to %d,%d target %d; its source %d,%d)",
			           i, u->type, u->owner, u->job, u->sx, u->sy, u->npath, (int)((s->tick - a->since[i]) / SIM_HZ),
			           u->path[u->npath - 1][0], u->path[u->npath - 1][1], h, o ? o->type : -1, o ? o->owner : -1, o ? o->job : -1, o ? o->sx : -1, o ? o->sy : -1,
			           o ? o->npath : -1, o && o->npath ? o->path[o->npath - 1][0] : -1, o && o->npath ? o->path[o->npath - 1][1] : -1, o ? o->nx : -1, o ? o->ny : -1, o ? o->target - 1 : -1, u->srcx, u->srcy);
		}
	}
#undef AUDIT_FAIL
	return NULL;
}
#endif
