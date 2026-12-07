#include "victory.h"
#include <stdlib.h>
#include <string.h>

static int units(const Sim *s, int p, int leaderOnly)
{
	int i, n = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != p || u->state != UNIT_ALIVE || u->recruit || s->stats[u->type].group == 11) continue;
		if (!leaderOnly || simRank(u->type) == 1) n++;
	}
	return n;
}

void victoryInit(Victory *v, const Sim *s, int rule, const int *alliances)
{
	int p;
	memset(v, 0, sizeof *v);
	v->rule = rule;
	for (p = 1; p <= 8; p++) {
		v->present[p] = units(s, p, 0) > 0;
		v->leader[p] = units(s, p, 1) > 0;
		v->side[p] = (uint16_t)((alliances ? alliances[p] : 0) | 1u << (p - 1));
	}
}

/* The race of a unit type, heroes included (as the game counts them), -1 for creatures. */
static int raceOfType(int t)
{
	static const int8_t hero[19] = { 0, 0, 0, 2, 2, 2, 3, 3, 3, 1, 1, 1, 1, 2, 0, 0, 1, 2, 3 };   /* 52-70 */
	if (t >= 12 && t < 52) return (t - 12) / 10;
	if (t >= 52 && t < 71) return hero[t - 52];
	return -1;
}

static int byteOr(const uint8_t *r, int o) { return r[o] == 255 ? -1 : r[o]; }

void victoryCampaign(Victory *v, const Sim *s, int slot, int markX, int markY, const uint8_t *r)
{
	Goals *g = &v->goals; int i;
	victoryInit(v, s, VICTORY_LEADERS, NULL);
	v->campaign = 1; v->markX = markX; v->markY = markY;
	memset(g, 0, sizeof *g);
	g->id = slot + 1;
	if (!r) return;
	g->found = g->playable = 1;
	g->resources = (long)(r[0] | r[1] << 8 | r[2] << 16 | (uint32_t)r[3] << 24);
	memcpy(g->build, r + 4, 6);
	for (i = 0; i < 3; i++) g->race[i] = byteOr(r, 10 + i);
	memcpy(g->rank, r + 13, 10);
	for (i = 0; i < 3; i++) { g->killClass[i] = byteOr(r, 23 + 2 * i); g->killType[i] = r[24 + 2 * i]; }
	g->reach = r[29];
	g->gatherKind = byteOr(r, 30); g->gatherType = r[31];
	g->refClass = byteOr(r, 32); g->refType = r[34];
	g->gatherCount = r[36]; g->useMark = r[37]; g->radius = r[38];
	g->lossLimit = byteOr(r, 39); g->edgeRace = byteOr(r, 40); g->slaves = r[41] != 255;
	/* the game's mission numbers whose key unit may not die (WW.EXE, on a unit's death) */
	g->keyType = -1;
	switch (g->id) {
	case 4:  g->keyType = 7; break;                     /* Tha'Roon 4: the Rubble Fiend */
	case 25: g->keyType = 65; break;                    /* Shama'Li 4: the Druid */
	case 24: case 52: case 75: g->keyType = 64; break;  /* Adonna */
	case 66: g->keyType = 54; break;                    /* escorting the Prime Minister */
	case 7:  g->keyType = 54; g->keyWins = 1; break;    /* Tha'Roon 7: his death wins */
	}
	for (i = 0; i < s->nUnit; i++)
		if (s->unit[i].state == UNIT_ALIVE && s->unit[i].type == g->keyType) g->keyPresent++;
	for (i = 0; i < 3; i++) if (g->killClass[i] >= 0 && g->killClass[i] != 2) g->playable = 0;
	if (g->gatherKind == 3) g->playable = 0;                          /* vehicles: not yet */
	if (g->gatherKind >= 0 && !g->useMark && g->refClass != 1) g->playable = 0;
}

static int near(int x, int y, int cx, int cy, int r) { return abs(x - cx) <= r && abs(y - cy) <= r; }

/* Whether the human has met every goal (the game checks every 160 steps; we check every second). */
static int goalsMet(const Victory *v, const Sim *s, int human)
{
	const Goals *g = &v->goals;
	int i, k, n[6] = { 0 }, rank[10] = { 0 }, got = 0, leaderRace = -1, reached = 0;
	if (g->keyPresent && g->keyWins) {
		for (i = 0; i < s->nUnit; i++) if (s->unit[i].state == UNIT_ALIVE && s->unit[i].type == g->keyType) break;
		if (i == s->nUnit) return 1;
	}
	if (!g->found || !g->playable) return 0;
	if (s->resources[human] < g->resources) return 0;
	for (i = 0; i < s->nUnit; i++) {                    /* the leader's race counts the ranks */
		const Unit *u = &s->unit[i];
		if (u->owner == human && u->state == UNIT_ALIVE && !u->recruit && simRank(u->type) == 1) {
			leaderRace = raceOfType(u->type);
			if (v->markX >= 0 && near(u->sx, u->sy, v->markX, v->markY, 2)) reached = 1;
		}
	}
	if (g->reach && !reached) return 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int r = raceOfType(u->type);
		if (u->state != UNIT_ALIVE || u->recruit) continue;
		for (k = 0; k < 3; k++) if (g->killClass[k] == 2 && u->type == g->killType[k]) return 0;
		if (g->slaves && (u->owner == 9 || u->owner == 10)) return 0;
		if (u->owner == human) {
			if (r == leaderRace && simRank(u->type) >= 1 && simRank(u->type) <= 10) rank[simRank(u->type) - 1]++;
			continue;
		}
		if (u->owner >= 1 && u->owner <= 8 && r >= 0)
			for (k = 0; k < 3; k++) if (g->race[k] == r) return 0;
	}
	for (k = 0; k < 10; k++) if (rank[k] < g->rank[k]) return 0;
	for (i = 0; i < s->world->nThing; i++) {
		const Thing *t = &s->world->thing[i];
		if (t->owner == human && t->kind == THING_BUILDING && t->type < 24 && simFinished(s, i)) n[t->type % 6]++;
	}
	for (k = 0; k < 6; k++) if (n[k] < g->build[k]) return 0;
	if (g->gatherKind == 2 || g->gatherKind == 5 || g->gatherKind == 6) {   /* units, or items, of a type near the location or a building */
		int cx = v->markX, cy = v->markY, j;
		for (j = 0; !g->useMark && j < s->world->nThing; j++) {
			const Thing *t = &s->world->thing[j];
			if (t->kind == THING_BUILDING && t->type == g->refType) {
				cx = t->x / WORLD_SQ + s->bstats[t->type & 31].w / 2; cy = t->y / WORLD_SQ + s->bstats[t->type & 31].h / 2; break;
			}
		}
		if (cx < 0) return 0;
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (u->state != UNIT_ALIVE || !near(u->sx, u->sy, cx, cy, g->radius)) continue;
			if (g->gatherKind == 2) { if (u->type == g->gatherType) got++; continue; }
			for (j = 0; j < 2; j++) if (u->item[j] && s->item[u->item[j] - 1] == g->gatherType) got++;   /* carried counts (WW.EXE) */
		}
		for (i = 0; g->gatherKind != 2 && i < s->world->nThing; i++) {   /* and lying there */
			const Thing *t = &s->world->thing[i];
			if (t->kind == THING_FEATURE && s->item[i] == g->gatherType && near(t->x / WORLD_SQ, t->y / WORLD_SQ, cx, cy, g->radius)) got++;
		}
		if (got < g->gatherCount) return 0;
	}
	if (g->id == 28) {                                  /* Shama'Li 7: exactly nine Gurus round the place */
		for (i = got = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (u->state == UNIT_ALIVE && u->type == 51 && u->sx >= 62 && u->sx <= 70 && u->sy >= 29 && u->sy <= 37) got++;
		}
		if (got != 9) return 0;
	}
	return 1;
}

/* Lost by the record: more units lost than allowed, or a unit of the race over the map's edge
 * (Tha'Roon 1, the game's mission 1, only costs prestige there instead: not modelled). */
static int goalsLost(const Victory *v, const Sim *s, int human)
{
	const Goals *g = &v->goals; int i;
	if (!g->found) return 0;
	if (g->lossLimit >= 0 && s->lost[human] > g->lossLimit) return 1;
	if (g->keyPresent && !g->keyWins) {
		for (i = 0; i < s->nUnit; i++) if (s->unit[i].state == UNIT_ALIVE && s->unit[i].type == g->keyType) break;
		if (i == s->nUnit) return 1;
	}
	if (g->edgeRace >= 0 && g->id != 1)
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (u->state == UNIT_ALIVE && raceOfType(u->type) == g->edgeRace &&
			    (u->sx == 0 || u->sy == 0 || u->sx == s->world->gw - 1 || u->sy == s->world->gh - 1)) return 1;
		}
	return 0;
}

void victoryWin(Victory *v, const Sim *s)
{
	if (v->state == GAME_ON) { v->state = GAME_WON; v->endTick = s->tick; }
}

int victoryStep(Victory *v, const Sim *s, int human)
{
	int p, left = 0;
	if (v->state != GAME_ON) return v->state;
	if (v->campaign) {
		int leaders = 0, units = 0, i;
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (u->owner != human || u->state != UNIT_ALIVE || u->recruit || s->stats[u->type].group == 11) continue;
			units++; leaders += simRank(u->type) == 1;
		}
		if (!units || (v->leader[human] && !leaders) || goalsLost(v, s, human)) v->state = GAME_LOST;
		else if (goalsMet(v, s, human)) v->state = GAME_WON;
		if (v->state != GAME_ON) v->endTick = s->tick;
		return v->state;
	}
	for (p = 1; p <= 8; p++) {
		if (!v->present[p] || v->out[p]) continue;
		if (!units(s, p, 0)) v->out[p] = 1;
		else if (v->rule == VICTORY_LEADERS && v->leader[p] && !units(s, p, 1)) v->out[p] = 1;
	}
	if (v->out[human] || !units(s, human, 0)) v->state = GAME_LOST;
	else if (v->rule == VICTORY_LEADERS || v->rule == VICTORY_ALLUNITS) {
		for (p = 1; p <= 8; p++)
			if (v->present[p] && !v->out[p] && !(v->side[human] >> (p - 1) & 1)) left++;
		if (!left) v->state = GAME_WON;
	}
	if (v->state != GAME_ON) v->endTick = s->tick;
	return v->state;
}
