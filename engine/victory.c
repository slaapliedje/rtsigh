#include <stdio.h>
#include "victory.h"
#include <stdlib.h>
#include <string.h>

static int units(const Sim *s, int p, int leaderOnly)
{
	int i, n = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != p || !simAlive(u) || u->recruit || s->stats[u->type].group == 11) continue;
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
	case 19: g->keyType = SIM_VEHICLE + 4; break;       /* Eaggra 5: the monument truck */
	}
	for (i = 0; i < s->nUnit; i++)
		if (simAlive(&s->unit[i]) && s->unit[i].type == g->keyType) g->keyPresent++;
	for (i = 0; i < 3; i++) if (g->killClass[i] >= 0 && g->killClass[i] != 2) g->playable = 0;
	if (g->gatherKind >= 0 && !g->useMark && g->refClass != 1) g->playable = 0;
}

static int near(int x, int y, int cx, int cy, int r) { return abs(x - cx) <= r && abs(y - cy) <= r; }

/* Whether the human has met every goal (the game checks every 160 steps; we check every second). */
static const char *unmet = "";
const char *victoryUnmet(void) { return unmet; }

static int goalsMet(const Victory *v, const Sim *s, int human)
{
	const Goals *g = &v->goals;
	int i, k, n[6] = { 0 }, rank[10] = { 0 }, got = 0, leaderRace = -1, reached = 0;
	if (g->keyPresent && g->keyWins) {
		for (i = 0; i < s->nUnit; i++) if (simAlive(&s->unit[i]) && s->unit[i].type == g->keyType) break;
		if (i == s->nUnit) return 1;
	}
	if (!g->found || !g->playable) { unmet = "no record, or a goal not checked"; return 0; }
	if (s->resources[human] < g->resources) { unmet = "resources"; return 0; }
	for (i = 0; i < s->nUnit; i++) {                    /* the leader's race counts the ranks */
		const Unit *u = &s->unit[i];
		if (u->owner == human && simAlive(u) && !u->recruit && simRank(u->type) == 1) {
			leaderRace = raceOfType(u->type);
			if (v->markX >= 0 && near(u->sx, u->sy, v->markX, v->markY, 2)) reached = 1;
		}
	}
	if (g->reach && !reached) { unmet = "leader not at the mark"; return 0; }
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int r = raceOfType(u->type);
		if (!simAlive(u) || u->recruit) continue;
		for (k = 0; k < 3; k++) if (g->killClass[k] == 2 && u->type == g->killType[k]) { unmet = "a unit to kill lives"; return 0; }
		if (g->slaves && (u->owner == 9 || u->owner == 10)) { unmet = "slaves not freed"; return 0; }
		if (u->owner == human) {
			if (r == leaderRace && simRank(u->type) >= 1 && simRank(u->type) <= 10) rank[simRank(u->type) - 1]++;
			continue;
		}
		if (u->owner >= 1 && u->owner <= 8 && r >= 0)
			for (k = 0; k < 3; k++) if (g->race[k] == r) { unmet = "an enemy of the race lives"; return 0; }
	}
	for (k = 0; k < 10; k++) if (rank[k] < g->rank[k]) { unmet = "ranks"; return 0; }
	for (i = 0; i < s->world->nThing; i++) {
		const Thing *t = &s->world->thing[i];
		if (t->owner == human && t->kind == THING_BUILDING && t->type < 24 && simFinished(s, i)) n[t->type % 6]++;
	}
	for (k = 0; k < 6; k++) if (n[k] < g->build[k]) { unmet = "buildings"; return 0; }
	if (g->gatherKind == 2 || g->gatherKind == 3 || g->gatherKind == 5 || g->gatherKind == 6) {   /* units, or items, of a type near the location or a building */
		int cx = v->markX, cy = v->markY, j;
		for (j = 0; !g->useMark && j < s->world->nThing; j++) {
			const Thing *t = &s->world->thing[j];
			if (t->kind == THING_BUILDING && t->type == g->refType) {
				cx = t->x / WORLD_SQ + s->bstats[t->type & 31].w / 2; cy = t->y / WORLD_SQ + s->bstats[t->type & 31].h / 2; break;
			}
		}
		if (cx < 0) { unmet = "no place to gather at"; return 0; }
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (!simAlive(u) || !near(u->sx, u->sy, cx, cy, g->radius)) continue;
			if (g->gatherKind == 2 || g->gatherKind == 3) { if (u->type == g->gatherType + (g->gatherKind == 3 ? SIM_VEHICLE : 0)) got++; continue; }
			for (j = 0; j < 2; j++) if (u->item[j] && s->item[u->item[j] - 1] == g->gatherType) got++;   /* carried counts (WW.EXE) */
		}
		for (i = 0; g->gatherKind >= 5 && i < s->world->nThing; i++) {   /* and lying there */
			const Thing *t = &s->world->thing[i];
			if (t->kind == THING_FEATURE && s->item[i] == g->gatherType && near(t->x / WORLD_SQ, t->y / WORLD_SQ, cx, cy, g->radius)) got++;
		}
		if (got < g->gatherCount) { unmet = "not gathered"; return 0; }
	}
	if (g->id == 28) {                                  /* Shama'Li 7: exactly nine Gurus round the place */
		for (i = got = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (simAlive(u) && u->type == 51 && u->sx >= 62 && u->sx <= 70 && u->sy >= 29 && u->sy <= 37) got++;
		}
		if (got != 9) { unmet = "not nine Gurus round the place"; return 0; }
	}
	unmet = "";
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
		for (i = 0; i < s->nUnit; i++) if (simAlive(&s->unit[i]) && s->unit[i].type == g->keyType) break;
		if (i == s->nUnit) return 1;
	}
	if (g->edgeRace >= 0 && g->id != 1)
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (simAlive(u) && raceOfType(u->type) == g->edgeRace &&
			    (u->sx == 0 || u->sy == 0 || u->sx == s->world->gw - 1 || u->sy == s->world->gh - 1)) return 1;
		}
	return 0;
}

/* ---- War Wind II's campaign ---- */

/* The side of a unit type as the goals count it (0x465460): the townspeople have one too. */
static int sideOf2(int t)
{
	static const uint8_t town[10] = { 3, 1, 1, 2, 2, 3, 1, 1, 2, 2 };   /* 86-95 */
	if (t >= 86 && t < 96) return town[t - 86];
	return simSide2(t);
}

/* The race of a unit type by the unit table's flags (0x427c10). */
static int raceOf2(const Sim *s, int t)
{
	unsigned f = s->stats[t].flags >> 16;
	return f & 0x80 ? 0 : f & 0x100 ? 2 : f & 0x200 ? 3 : f & 0x40 ? 1 : 4;
}

static int leaderUnit2(const Sim *s, int p) { return simLeader2(s, p); }   /* a unit of a leader's type (0x464c70), or the one the mission began with */

void victoryCampaign2(Victory *v, const Sim *s, int level, int markX, int markY, const uint8_t *goal, const uint8_t *alt)
{
	int p, i;
	memset(v, 0, sizeof *v);
	v->rule = VICTORY_LEADERS; v->campaign = 2; v->level2 = level; v->markX = markX; v->markY = markY;
	for (p = 1; p <= 8; p++) {
		int l = leaderUnit2(s, p);
		v->side[p] = (uint16_t)(1u << (p - 1));
		v->leader[p] = l >= 0;
		v->side2[p] = (uint8_t)(l >= 0 ? sideOf2(s->unit[l].type) : 0);
		for (i = 0; i < s->nUnit && !v->present[p]; i++) v->present[p] = s->unit[i].owner == p && simAlive(&s->unit[i]);
	}
	if (!goal) return;
	memcpy(v->goal2, goal, VICTORY_GOAL2); v->found2 = v->playable2 = 1;
	if (alt) { memcpy(v->alt2, alt, VICTORY_GOAL2); v->hasAlt2 = 1; }
}

/* The box the game looks through round cx, cy for a reach of r: cx - r + 1 .. cx + r (0x4012c0). */
static int inBox2(int x, int y, int cx, int cy, int r) { return x > cx - r && x <= cx + r && y > cy - r && y <= cy + r; }

static int goal2Met(const Victory *v, const Sim *s, int human, const uint8_t *r)
{
	const World *w = s->world;
	int i, k, own[104] = { 0 }, built[45] = { 0 }, lead = leaderUnit2(s, human), level = v->level2;
	if (s->resources[human] < (long)(r[0] | r[1] << 8 | r[2] << 16 | (uint32_t)r[3] << 24)) { unmet = "resources"; return 0; }
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		if (t->kind != THING_BUILDING || t->type >= 45 || s->bhp[i] <= 0) continue;
		for (k = 0; k < 3; k++) if (r[160 + 2 * k] == 3 && r[161 + 2 * k] == t->type) { unmet = "a building to destroy stands"; return 0; }
		if (r[261] != 255 && t->owner == 10) { unmet = "player 10 has a building"; return 0; }
		if (t->owner == human && simStanding2(s, i)) built[t->type]++;   /* up, not a site still rising (ours: the game's own count, at +0x0c of the player's record, is filled where not traced; simFinished knows War Wind 1's buildings only) */
		if (level == 15 && t->type == 0) { unmet = "the Gardens stand"; return 0; }      /* the Gardens of level 15, whoever's they are */
	}
	for (k = 0; k < 45; k++) if (built[k] < r[4 + k]) { unmet = "buildings"; return 0; }
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (!simAlive(u) || u->type >= 104) continue;
		if (u->owner == human) own[u->type]++;
		for (k = 0; k < 3; k++) {
			if ((r[160 + 2 * k] != 1 && r[160 + 2 * k] != 2) || r[161 + 2 * k] != u->type) continue;
			if (level == 46 && u->owner == human) return 1;   /* the Elder Mates captured */
			unmet = "a unit to destroy lives"; return 0;
		}
		if (r[260] && u->type < 12) { unmet = "a creature lives"; return 0; }
		if (r[261] != 255 && u->owner == 10 && (level == 6 ? u->type == 98 : level == 39 ? u->type == 97 : 1)) { unmet = "someone waits to be rescued"; return 0; }
		if (u->owner < 1 || u->owner > 8 || u->owner == human || s->stats[u->type].cls != 1) continue;
		for (k = 0; k < 4; k++) if (r[49 + k] == raceOf2(s, u->type)) { static char why[80]; snprintf(why, sizeof why, "an enemy of the race lives: unit %d type %d owner %d at %d,%d", i, u->type, u->owner, u->sx, u->sy); unmet = why; return 0; }
		for (k = 0; k < 3; k++) if (r[53 + k] == sideOf2(u->type)) { static char why[80]; snprintf(why, sizeof why, "an enemy of the side lives: unit %d type %d owner %d at %d,%d", i, u->type, u->owner, u->sx, u->sy); unmet = why; return 0; }
	}
	for (k = 0; k < 104; k++) if (own[k] < r[56 + k]) { unmet = "own units"; return 0; }
	if (r[166]) {                                       /* the leader at the end marker; four levels have their own place */
		int x, y;
		unmet = "leader not at the end marker";
		if (lead < 0 || s->unit[lead].state != UNIT_ALIVE) return 0;   /* on its own feet (assumed) */
		x = s->unit[lead].sx; y = s->unit[lead].sy;
		if (level == 5) { if (x < 1 || x > 4 || y < 49 || y > 53) return 0; }
		else if (level == 42) { if (x < 120 || x > 123 || y < 20 || y > 23) return 0; }
		else if (level == 44) { if (!(x >= 108 && x <= 111 && y >= 4 && y <= 7) && !(x >= 120 && x <= 123 && y >= 56 && y <= 58)) return 0; }
		else if (level == 48) { if (x < 97 || x > 102 || y < 99 || y > 104) return 0; }
		else if (v->markX < 0 || abs(x - v->markX) > 2 || abs(y - v->markY) > 2) return 0;
	}
	for (k = 0; k < 10; k++) {                          /* things to bring */
		const uint8_t *e = r + 167 + 9 * k;
		int kind = e[0], cx = v->markX, cy = v->markY, got = 0;
		if (kind == 255) continue;
		unmet = "not brought";
		if (kind != 1 && kind != 2 && kind != 3 && kind != 6 && kind != 7) return 0;
		if (!e[7]) {                                    /* to an object of a class and type: a building's middle */
			int cls = e[2] | e[3] << 8, type = e[4] | e[5] << 8;
			cx = cy = -50;
			for (i = 0; i < w->nThing && cx < 0 && cls == 3; i++) {
				const Thing *t = &w->thing[i];
				if (t->kind == THING_BUILDING && t->type == type && s->bhp[i] > 0) { cx = t->x / WORLD_SQ + s->bstats[t->type].w / 2; cy = t->y / WORLD_SQ + s->bstats[t->type].h / 2; }
			}
			for (i = 0; i < s->nUnit && cx < 0 && (cls == 1 || cls == 2); i++)
				if (simAlive(&s->unit[i]) && s->unit[i].type == type) { cx = s->unit[i].sx; cy = s->unit[i].sy; }
		}
		if (cx < 0 && e[7]) { static char why[96]; snprintf(why, sizeof why, "not brought: entry %d (kind %d type %d) has no place", k, kind, e[1]); unmet = why; return 0; }
		for (i = 0; i < s->nUnit && kind < 3; i++) {
			const Unit *u = &s->unit[i];
			if (u->state == UNIT_ALIVE && u->type == e[1] && inBox2(u->sx, u->sy, cx, cy, e[8])) got++;
		}
		for (i = 0; i < w->nThing && kind > 3; i++) {       /* a thing to carry: lying there */
			const Thing *t = &w->thing[i];
			if (t->kind == THING_FEATURE && simItemKind2(s, i) == e[1] && inBox2(t->x / WORLD_SQ, t->y / WORLD_SQ, cx, cy, e[8])) got++;
		}
		for (i = 0; i < s->nUnit && kind > 3; i++) {        /* or in the hands of a unit standing there */
			const Unit *u = &s->unit[i]; int j, c;
			if (u->state != UNIT_ALIVE || !inBox2(u->sx, u->sy, cx, cy, e[8])) continue;
			for (j = 0; j < SIM_SLOTS; j++) got += u->item[j] && simItemKind2(s, u->item[j] - 1) == e[1];
			for (c = 0; c < SIM_CARGO; c++) {               /* and of whoever rides in a vehicle standing there */
				const Unit *p = u->cargo[c] ? &s->unit[u->cargo[c] - 1] : NULL;
				for (j = 0; p && j < SIM_SLOTS; j++) got += p->item[j] && simItemKind2(s, p->item[j] - 1) == e[1];
			}
		}
		for (i = 0; i < w->nThing && kind == 3; i++) {
			const Thing *t = &w->thing[i];
			int x, y, x0 = t->x / WORLD_SQ, y0 = t->y / WORLD_SQ;
			if (t->kind != THING_BUILDING || t->type != e[1] || t->type >= 45 || !simStanding2(s, i)) continue;   /* a finished one (assumed: the game counts whatever stands there) */
			for (y = y0; y < y0 + s->bstats[t->type].h; y++)
				for (x = x0; x < x0 + s->bstats[t->type].w; x++) got += inBox2(x, y, cx, cy, e[8]);
		}
		if (got < e[6]) { static char why[120]; snprintf(why, sizeof why, "not brought: entry %d kind %d type %d, %d of %d within %d of %d,%d (to %s)", k, kind, e[1], got, e[6], e[8], cx, cy, e[7] ? "the marker" : "an object"); unmet = why; return 0; }
	}
	for (k = 0; k < 3; k++) {                           /* players 2-4 of these sides: no building left */
		int p = k + 2, side = v->side2[p], j, n = 0;
		if (r[257 + k] == 255 || !side) continue;
		if (r[257] != side && r[258] != side && r[259] != side) continue;
		for (j = 0; j < w->nThing; j++) n += w->thing[j].kind == THING_BUILDING && w->thing[j].owner == p && s->bhp[j] > 0;
		if (n) { unmet = "a side still has buildings"; return 0; }
	}
	unmet = "";
	return 1;
}

static int step2(Victory *v, const Sim *s, int human)
{
	int i, k, units = 0, left = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		units += u->owner == human && simAlive(u);
		if (v->level2 == 28 && v->found2 && u->route == ROUTE2_LEFT)   /* 0x4012c0: the vehicle map 28's goal names is off the map, at its route's end */
			for (k = 0; k < 3; k++) left |= (v->goal2[160 + 2 * k] == 1 || v->goal2[160 + 2 * k] == 2) && v->goal2[161 + 2 * k] == u->type;
	}
	if (!units || (v->leader[human] && leaderUnit2(s, human) < 0) || (s->ev2 & (EV2_MUST | EV2_LEFT)) || left) v->state = GAME_LOST;   /* 0x44f000: one that has to live is dead; 0x405cf0: one of map 24's has got away */
	else if (v->found2 && v->playable2 && !(v->level2 == 23 && !s->phase2)) {   /* map 23 is tested in its second part only (0x46ccd0) */
		if (v->level2 == 9 && !(s->ev2 & EV2_PACIFIED)) ;     /* 0x4012c0: map 9's goal is not looked at until player 2's Prime Minister has been pacified */
		else if (goal2Met(v, s, human, v->goal2)) v->state = GAME_WON;
		else if (v->hasAlt2 && goal2Met(v, s, human, v->alt2)) { v->state = GAME_WON; v->end2 = 1; }
		if (v->state == GAME_WON && v->level2 == 44) {  /* its first place ends the campaign (0x4012c0; the game asks two more numbers there, not read) */
			int l = leaderUnit2(s, human);
			v->end2 = l >= 0 && s->unit[l].sx >= 108 && s->unit[l].sx <= 111 && s->unit[l].sy >= 4 && s->unit[l].sy <= 7;
		}
	}
	if (v->state != GAME_ON) v->endTick = s->tick;
	return v->state;
}

/* The order of a campaign's twelve maps is not the order they are played in: each is won on
 * to the next in the file, less what the game's code skips (0x45fec0) and what the person
 * answers (0x45f013). */
int victoryNext2(const Victory *v, const Sim *s, int choice, int *ask)
{
	int L = v->level2, q = -1, a = 0, b = 0;            /* a question, and where its two answers lead */
	if (ask) *ask = -1;
	switch (L) {
	case 5:  return v->end2 ? 6 : 7;                    /* the leader at its place: 6; the building brought: 7 */
	case 6:  return 8;
	case 8:  q = 0; a = 10; b = 9; break;
	case 9:  return 11;
	case 10: return s->ev2 & EV2_PHOTO ? 12 : 11;      /* 12 when the map's trader has sold quest object 21 (0x4194d0) */
	case 11: case 12: return 0;
	case 19: if (s->ev2 & EV2_T66) return 20; q = 3; a = 21; b = 20; break;   /* asked while player 3's type 66 lives */
	case 20: q = 6; a = 22; b = 23; break;
	case 21: return 24;
	case 22: case 23: case 24: return 0;
	case 27: if (s->ev2 & EV2_T91) return 29; q = 12; a = 28; b = 29; break;  /* asked while the type 91 to rescue lives */
	case 28: return 30;
	case 30: if (!(s->ev2 & EV2_BONCA)) return 31; q = 15; a = 32; b = 31; break;   /* asked when a creature of type 0 or 2 has killed somebody */
	case 31: return 33;
	case 34: q = 18; a = 35; b = 36; break;
	case 35: case 36: return 0;
	case 39: q = 9; a = 41; b = 40; break;
	case 40: return s->ev2 & EV2_READ ? 42 : 43;        /* 42 when the type 102 there has been talked to */
	case 41: return 43;
	case 42: return v->end2 ? 44 : 45;                  /* the leader at its place: 44; the buildings gone: 45 */
	case 43: return 45;
	case 44: return v->end2 ? 0 : 46;
	case 48: return 0;
	default: return L >= 1 && L < 48 ? L + 1 : 0;
	}
	if (choice == 1) return a;
	if (choice == 2) return b;
	if (ask) *ask = q;
	return -1;
}

void victoryWin(Victory *v, const Sim *s)
{
	if (v->state == GAME_ON) { v->state = GAME_WON; v->endTick = s->tick; }
}

int victoryStep(Victory *v, const Sim *s, int human)
{
	int p, left = 0;
	if (v->state != GAME_ON) return v->state;
	if (v->campaign == 2) return step2(v, s, human);
	if (v->campaign) {
		int leaders = 0, units = 0, i;
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (u->owner != human || !simAlive(u) || u->recruit || s->stats[u->type].group == 11) continue;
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
