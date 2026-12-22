/* War Wind's own computer player, as WW.EXE has it (docs/computer-ww1.md), part by part. Done so
 * far: which building it wants and where it puts it, the builder that walks off once the
 * building passes half its hit points, hiring, the advanced worker it needs for some buildings,
 * and gathering. Not yet: its leader, training by score, research, upgrades, scouting and war
 * (a side run by this alone fights only as its units do by themselves). It keeps nothing of its
 * own between steps but how many Courthouses it has ordered: the rest is read from the game. */
#include <stdlib.h>
#include <string.h>
#include "ai.h"

static uint8_t classic[9];             /* players run by this instead of ours */
static uint8_t bases[9];               /* Courthouses it ordered itself (the original's "base rectangles", 0x474cb4) */
static uint32_t noSite[9];             /* the step a site search last found nothing: not again for a second (ours, to spare the machine) */

void ai1Set(int p, int on) { if (p >= 1 && p <= 8) { classic[p] = (uint8_t)!!on; bases[p] = 0; noSite[p] = 0; } }
int  ai1On(int p) { return p >= 1 && p <= 8 && classic[p]; }

static int group(const Sim *s, const Unit *u) { return s->stats[u->type].group; }

/* A worker or advanced worker with nothing to do but gathering (0x47951c). */
static int freeWorker(const Ai *ai, const Sim *s, int p, int i)
{
	const Unit *u = &s->unit[i];
	int g = group(s, u);
	return u->owner == p && u->state == UNIT_ALIVE && !u->recruit && (g == 2 || g == 3) && !u->site &&
	       (u->job == JOB_NONE || u->job == JOB_MINE || u->job == JOB_HOME) && ai->keep[p] != i + 1;
}

static int firstFree(const Ai *ai, const Sim *s, int p, int g)
{
	int i;
	for (i = 0; i < s->nUnit; i++) if (freeWorker(ai, s, p, i) && group(s, &s->unit[i]) == g) return i;
	return -1;
}

static int count(const Sim *s, int p, int role)        /* its buildings of the role, from the first stroke of work (0x42ebd7) */
{
	const World *w = s->world; int i, n = 0;
	EACH_BUILDING(w, i) n += w->thing[i].owner == p && w->thing[i].type < 24 && w->thing[i].type % 6 == role;
	return n;
}

static int inFlight(const Sim *s, int p, int role)     /* 1 + the site of that role somebody of its is on the way to or at work on, 0 none */
{
	int k;
	for (k = 0; k < SIM_MAXSITES; k++) {
		const Site *t = &s->site[k];
		if (t->owner == p && t->type % 6 == role && (t->state == SITE_WAITING || t->state == SITE_RISING) && t->builder &&
		    s->unit[t->builder - 1].state == UNIT_ALIVE && s->unit[t->builder - 1].site == k + 1) return k + 1;
	}
	return 0;
}

static int units(const Sim *s, int p) { return simPopulation(s, p); }

/* The one building it wants now, first match (0x479248); -1 none. */
static int wanted(const Sim *s, int p, int race)
{
	static const int K[4] = { 4, 3, 4, 5 };
	static const int after[3] = { 4, 3, 5 };
	int k, n2;
	if (!count(s, p, 0)) return 0;
	if (!count(s, p, 1)) return 1;
	n2 = count(s, p, 2);
	if (!n2 || (n2 - 1) * K[race] < units(s, p)) return 2;
	for (k = 0; k < 3; k++) if (!count(s, p, after[k])) return after[k];
	if (count(s, p, 1) < 2 * bases[p] && s->resources[p] >= 3000) return 1;   /* a further Inn: twice the Courthouse's price to spare */
	return -1;
}

/* Where: rings 0-20 round the builder itself, the top and bottom edges then the sides; the
 * footprint with two rows free above and below it (0x479a0c, 0x4796e8). Ground that would have
 * to be cleared first is passed over (the original takes it when there is nothing else). */
static int site(const Sim *s, int type, int builder, int *ox, int *oy)
{
	const World *w = s->world; const BuildingStats *b = &s->bstats[type];
	const Unit *u = &s->unit[builder];
	int r, e, c, x, y, i, j, ok;
	for (r = 0; r <= 20; r++)
		for (e = 0; e < 4; e++)
			for (c = -r; c <= r; c++) {
				int cx = e < 2 ? u->sx + c : u->sx + (e == 2 ? -r : r), cy = e < 2 ? u->sy + (e == 0 ? -r : r) : u->sy + c;
				if (r == 0 && e) continue;
				x = cx - b->w / 2; y = cy - b->h / 2;
				if (x < 0 || y < 2 || x + b->w > w->gw || y + b->h + 2 > w->gh) continue;
				if (!simCanPlace(s, type, x, y, builder)) continue;
				for (ok = 1, j = y - 2; j < y + b->h + 2 && ok; j++)
					for (i = x; i < x + b->w && ok; i++) {
						int o = s->occ[j * w->gw + i];
						ok = !w->blocked[j * w->gw + i] && !simIsSource(s, i, j) && (!o || o - 1 == builder);
					}
				if (ok) { *ox = x; *oy = y; return 1; }
			}
	return 0;
}

/* Sets *adv when the building waits for an advanced worker. */
static void build(Ai *ai, Sim *s, int p, int race, int role, int *adv)
{
	int type = race * 6 + role, i, r, x, y;
	if (inFlight(s, p, role)) return;
	if ((i = firstFree(ai, s, p, 3)) < 0 && (i = firstFree(ai, s, p, 2)) < 0) return;   /* an advanced worker first (0x47a0bc) */
	r = simMayBuild(s, i, type);
	if (r == SIM_NEED_BUILDER - 3) { *adv = 1; return; }      /* it has no free advanced worker: one is wanted */
	if (r) return;
	if (noSite[p] && s->tick - noSite[p] < SIM_HZ) return;
	if (!site(s, type, i, &x, &y)) { noSite[p] = s->tick ? s->tick : 1; return; }
	if (simOrderBuild(s, p, i, type, x, y) == 0) { ai->builds[p]++; if (!role) bases[p]++; }
}

/* Its builders leave once the building passes half its hit points (0x497cc2), and nobody goes
 * back to it. */
static void leave(Sim *s, int p)
{
	int k;
	for (k = 0; k < SIM_MAXSITES; k++) {
		Site *t = &s->site[k];
		if (t->owner != p || t->state != SITE_RISING || !t->builder || t->thing < 0) continue;
		if (s->bhp[t->thing] > s->bstats[t->type].hp / 2) { s->unit[t->builder - 1].site = 0; t->builder = 0; }
	}
}

/* Hiring (0x490b44, 0x490554): a worker when fewer than two are free or nothing is to be built,
 * else a mercenary (and a worker too if no mercenary waits); whoever of that kind waits first.
 * With a worker wanted and every place in its Inns taken by mercenaries, one is sent away. */
static void hire(Ai *ai, Sim *s, int p, int building)
{
	int i, freeW = 0, wantW, wantM, mercs = 0, waiting = 0, firstM = -1;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		freeW += freeWorker(ai, s, p, i);
		if (u->owner == p && u->recruit && u->state == UNIT_ALIVE) {
			waiting++;
			if (group(s, u) == 4) { mercs++; if (firstM < 0) firstM = i; }
		}
	}
	wantW = freeW < 2 || !building;
	wantM = !wantW;
	if (wantM && !mercs) wantW = 1;
	if (wantW && mercs && mercs == waiting && waiting >= 6 * count(s, p, 1)) { simSendAway(s, p, firstM); return; }
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int g;
		if (u->owner != p || !u->recruit || u->state != UNIT_ALIVE) continue;
		g = group(s, u);
		if (g == 2 && wantW) { if (simHire(s, p, i) == 0) ai->hires[p]++; wantW = 0; }
		else if (g == 4 && wantM) { if (simHire(s, p, i) == 0) ai->hires[p]++; wantM = 0; }
	}
}

/* An advanced worker when a building waits for one, keeping N workers for each advanced worker
 * it has and one more (0x47a32c: N 5, 4, 3, 4 by race). */
static void advanced(Ai *ai, Sim *s, int p, int race)
{
	static const int N[4] = { 5, 4, 3, 4 };
	int i, W = 0, A = 0, kinds[4], n, k;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != p || u->state != UNIT_ALIVE || u->recruit) continue;
		if (group(s, u) == 3) A++;
		else if (group(s, u) == 2) { if (u->job == JOB_TRAIN) return; W++; }   /* one at a time */
	}
	if (W <= N[race] * (A + 1)) return;
	if ((i = firstFree(ai, s, p, 2)) < 0) return;
	n = simTrainKinds(s, i, kinds);
	for (k = 0; k < n; k++) if (kinds[k] == TRAIN_ADVWORKER && simOrderTrain(s, p, i, TRAIN_ADVWORKER) == 0) { ai->trains[p]++; return; }
}

/* Workers with nothing to do gather: the source nearest its nearest Courthouse, else nearest
 * themselves (0x499038). */
static int nearSource(const Sim *s, int cx, int cy, int *ox, int *oy)
{
	int r, x, y;
	for (r = 0; r <= 48; r++)
		for (y = cy - r; y <= cy + r; y++)
			for (x = cx - r; x <= cx + r; x += (y == cy - r || y == cy + r || r == 0) ? 1 : 2 * r)
				if (simIsSource(s, x, y)) { *ox = x; *oy = y; return 1; }
	return 0;
}

static void gather(const Ai *ai, Sim *s, int p)
{
	const World *w = s->world; int i, k;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int hx = u->sx, hy = u->sy, sx, sy; long bd = -1;
		if (!freeWorker(ai, s, p, i) || u->job != JOB_NONE || u->npath || u->nx >= 0 || u->target || u->targetB) continue;
		if ((s->tick + (uint32_t)i) % SIM_HZ) continue;          /* looks once a second (ours) */
		EACH_BUILDING(w, k) {
			const Thing *t = &w->thing[k];
			long dx, dy, d;
			if (t->owner != p || t->type >= 24 || t->type % 6) continue;
			dx = t->x / WORLD_SQ + 2 - u->sx; dy = t->y / WORLD_SQ + 2 - u->sy; d = dx * dx + dy * dy;
			if (bd < 0 || d < bd) { bd = d; hx = t->x / WORLD_SQ + 2; hy = t->y / WORLD_SQ + 2; }
		}
		if (nearSource(s, hx, hy, &sx, &sy) || nearSource(s, u->sx, u->sy, &sx, &sy)) simOrderMine(s, p, i, sx, sy);
	}
}

void ai1Step(Ai *ai, Sim *s, int p)
{
	int race = ai->race[p], role, adv = 0;
	if ((s->tick + (uint32_t)p) % 2) return;                 /* the original thinks every step of its 16 a second; ours has 30 */
	leave(s, p);
	role = wanted(s, p, race);
	hire(ai, s, p, role >= 0);
	if (role >= 0) build(ai, s, p, race, role, &adv);
	if (adv) advanced(ai, s, p, race);
	gather(ai, s, p);
}
