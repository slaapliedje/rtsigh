/* War Wind's own computer player, as WW.EXE has it (docs/computer-ww1.md), part by part. Done so
 * far: which building it wants and where it puts it, the builder that walks off once the
 * building passes half its hit points, hiring, the advanced worker it needs for some buildings,
 * gathering, what it knows from its own units' sight, its leader kept in a home, scouting
 * parties, war (each idle fighter walking alone to the person it knows of), training by the
 * original's weights for its Production, research and bio-upgrades, fences and mines, the
 * leader's command and its backing off, Stance, spells, the losing verdict. Not yet: the summoned
 * unit (action 37). */
#include <stdlib.h>
#include <string.h>
#include "ai.h"
#include "ww1exe.h"

static int32_t wt[8][39]; static uint8_t unl[4][39][39]; static uint16_t tcost[13][4]; static int tables;
int ai1Load(const char *exe) { tables = !ww1ExeAi(exe, wt, unl, tcost); return tables ? 0 : -1; }

static uint8_t classic[9];             /* players run by this instead of ours */
static uint8_t bases[9];               /* Courthouses it ordered itself (the original's "base rectangles", 0x474cb4) */
static uint32_t noSite[9];             /* the step a site search last found nothing: not again for a second (ours, to spare the machine) */


/* What it knows and is about (0x587b09 on in the original's record): at war or not, where it last
 * saw each person's leader (A) and one of their buildings (B) as 1 + y * gw + x, when its units
 * last stood on each 2 x 2 squares of the map, and the order each of its units is on. */
enum { ORD_NONE, ORD_LEADER = 3, ORD_ROAM = 5, ORD_BACK = 0x10, ORD_BIO = 0x14, ORD_TOWN = 0x18 };
#define CELLS 128
static struct { uint8_t war; int32_t A[9], B[9]; uint32_t rng; int scouts, marches; int researcher; uint8_t barren, needResearch, needB, even; uint32_t barrenAt, trainedAt; int cries, backs, lays[2]; uint32_t hiredAt; int gaveUp; } st[9];   /* researcher: 1 + the unit sent in; barren: a bit a role where there was nothing left to find */
static uint32_t (*seen)[CELLS * CELLS];    /* [player][cell]: 1 + the step, 0 never */
static uint8_t *ord, *arg, *bioDone; static int ordCap;   /* bioDone: it was inside a facility and there was no more for it */

static int researcherOf(int p) { return st[p].researcher; }
void ai1Set(int p, int on)
{
	if (p < 1 || p > 8) return;
	classic[p] = (uint8_t)!!on; bases[p] = 0; noSite[p] = 0;
	memset(&st[p], 0, sizeof st[p]); st[p].rng = 0x9e3779b9u * (uint32_t)p;
	if (seen) memset(seen[p], 0, sizeof seen[p]);
	if (ord) { memset(ord, 0, (size_t)ordCap); memset(arg, 0, (size_t)ordCap); memset(bioDone, 0, (size_t)ordCap); }
}
/* Stance (0x41f4e8; docs/computer-ww1.md section 3): only odd or even counts. Even: every unit of
 * the side carries flag 0x100 and takes no target by itself (0x477261). The scouting parties' flag
 * is cleared, and those marching (orders 3, 0x18) attack through the handler's own scan. */
int ai1Holds(const Sim *s, const Unit *u)
{
	int i = (int)(u - s->unit);
	if (u->owner < 1 || u->owner > 8 || !classic[u->owner] || !st[u->owner].even || !ord || i >= ordCap) return 0;
	return ord[i] != ORD_ROAM && ord[i] != ORD_LEADER && ord[i] != ORD_TOWN;
}

/* Its state for a save: all of it, as it is in memory (the same build reads it back). */
#define STATE_MAGIC 0x31494101u
size_t ai1StateSize(int nUnit)
{
	int p, any = 0;
	for (p = 1; p <= 8; p++) any |= classic[p];
	if (!any || !seen || !ord || nUnit > ordCap) return 0;
	return 8 + sizeof classic + sizeof bases + sizeof st + 9 * sizeof seen[0] + 3 * (size_t)nUnit;
}
void ai1StateWrite(void *buf, int nUnit)
{
	uint8_t *b = buf; uint32_t h[2] = { STATE_MAGIC, (uint32_t)sizeof st };
	memcpy(b, h, 8); b += 8;
	memcpy(b, classic, sizeof classic); b += sizeof classic;
	memcpy(b, bases, sizeof bases); b += sizeof bases;
	memcpy(b, st, sizeof st); b += sizeof st;
	memcpy(b, seen, 9 * sizeof seen[0]); b += 9 * sizeof seen[0];
	memcpy(b, ord, (size_t)nUnit); b += nUnit; memcpy(b, arg, (size_t)nUnit); b += nUnit; memcpy(b, bioDone, (size_t)nUnit);
}
static int room(const Sim *s);
int ai1StateRead(const void *buf, size_t n, int nUnit)
{
	const uint8_t *b = buf; uint32_t h[2];
	if (!seen) seen = calloc(9, sizeof *seen);          /* a game loaded before it has thought once */
	if (ordCap < nUnit) {
		ord = realloc(ord, (size_t)nUnit); arg = realloc(arg, (size_t)nUnit); bioDone = realloc(bioDone, (size_t)nUnit);
		if (!ord || !arg || !bioDone) { ordCap = 0; return -1; }
		ordCap = nUnit;
	}
	if (!seen || !ord || nUnit > ordCap || n != 8 + sizeof classic + sizeof bases + sizeof st + 9 * sizeof seen[0] + 3 * (size_t)nUnit) return -1;
	memcpy(h, b, 8); b += 8;
	if (h[0] != STATE_MAGIC || h[1] != sizeof st) return -1;
	memcpy(classic, b, sizeof classic); b += sizeof classic;
	memcpy(bases, b, sizeof bases); b += sizeof bases;
	memcpy(st, b, sizeof st); b += sizeof st;
	memcpy(seen, b, 9 * sizeof seen[0]); b += 9 * sizeof seen[0];
	memcpy(ord, b, (size_t)nUnit); b += nUnit; memcpy(arg, b, (size_t)nUnit); b += nUnit; memcpy(bioDone, b, (size_t)nUnit);
	memset(noSite, 0, sizeof noSite);
	return 0;
}
int ai1Lays(int p, int mine) { return p >= 1 && p <= 8 ? st[p].lays[mine != 0] : 0; }
static int machines[9];                 /* war machines it ordered (for the tests; not kept in saves) */
int ai1Machines(int p) { return p >= 1 && p <= 8 ? machines[p] : 0; }
int ai1Cries(int p) { return p >= 1 && p <= 8 ? st[p].cries : 0; }
int ai1Backs(int p) { return p >= 1 && p <= 8 ? st[p].backs : 0; }
int ai1War(int p) { return p >= 1 && p <= 8 && st[p].war; }
int ai1Knows(int p, int q) { return p >= 1 && p <= 8 && q >= 1 && q <= 8 ? (st[p].A[q] ? 1 : 0) | (st[p].B[q] ? 2 : 0) : 0; }   /* 1 its leader's place, 2 a building's */
int ai1Scouts(int p) { return p >= 1 && p <= 8 ? st[p].scouts : 0; }
int ai1Marches(int p) { return p >= 1 && p <= 8 ? st[p].marches : 0; }
int  ai1On(int p) { return p >= 1 && p <= 8 && classic[p]; }

static int group(const Sim *s, const Unit *u) { return s->stats[u->type].group; }

/* A worker or advanced worker with nothing to do but gathering (0x47951c). */
static int researcherOf(int p);
/* Still in the Inn it was hired in (walking out past those who wait there): left alone till it is
 * out; an order given in there leaves it standing among them. */
static int inInn(const Sim *s, const Unit *u)
{
	const World *w = s->world; int k;
	if (!u->in[2]) return 0;
	EACH_BUILDING(w, k) {
		const Thing *t = &w->thing[k];
		if (t->type < 24 && t->type % 6 == 1 && t->x / WORLD_SQ == u->in[0] && t->y / WORLD_SQ == u->in[1]) return u->sx >= u->in[0] && u->sy >= u->in[1] && u->sx < u->in[2] && u->sy < u->in[3];
	}
	return 0;
}
static int freeWorker(const Ai *ai, const Sim *s, int p, int i)
{
	const Unit *u = &s->unit[i];
	int g = group(s, u);
	return u->owner == p && u->state == UNIT_ALIVE && !u->recruit && (g == 2 || g == 3) && !u->site &&
	       (u->job == JOB_NONE || u->job == JOB_MINE || u->job == JOB_HOME) && ai->keep[p] != i + 1 && researcherOf(p) != i + 1 && !inInn(s, u);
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
static int site(const Ai *ai, const Sim *s, int type, int builder, int *ox, int *oy)
{
	const World *w = s->world; const BuildingStats *b = &s->bstats[type];
	const Unit *u = &s->unit[builder];
	int r, e, c, x, y, i, j, ok, land = aiRegionOf(ai, s, u->sx, u->sy), noWay = 0;
	for (r = 0; r <= 20; r++)
		for (e = 0; e < 4; e++)
			for (c = -r; c <= r; c++) {
				int cx = e < 2 ? u->sx + c : u->sx + (e == 2 ? -r : r), cy = e < 2 ? u->sy + (e == 0 ? -r : r) : u->sy + c;
				if (r == 0 && e) continue;
				x = cx - b->w / 2; y = cy - b->h / 2;
				if (x < 1 || y < 2 || x + b->w + 1 > w->gw || y + b->h + 2 > w->gh) continue;
				if (!simCanPlace(s, type, x, y, builder)) continue;
				if (land && aiRegionOf(ai, s, cx, cy) != land) continue;   /* ours: on land it can walk to (the rings cross water and cliffs) */
				for (ok = 1, j = y - 2; j < y + b->h + 2 && ok; j++)
					for (i = x - 1; i < x + b->w + 1 && ok; i++) {       /* ours: a free square on every side, so that a building never closes a way through (its homes in a row against a ridge cut one base in two) */
						int o = s->occ[j * w->gw + i];
						ok = !w->blocked[j * w->gw + i] && !simIsSource(s, i, j) && (!o || o - 1 == builder);
					}
				/* and that it has a way to: the pieces of land are a rough map (its own buildings and a
				 * ridge can wall a worker in). A worker with no way to four sites running stays put. */
				if (ok && (cx != u->sx || cy != u->sy) && simPathLength(s, builder, cx, cy) < 0) { if (++noWay >= 4) return 0; ok = 0; }
				if (ok) { *ox = x; *oy = y; return 1; }
			}
	return 0;
}

/* Sets *adv when the building waits for an advanced worker. 1 when it was ordered. */
static int build(Ai *ai, Sim *s, int p, int race, int role, int *adv)
{
	int type = race * 6 + role, i, r, x, y;
	if (inFlight(s, p, role)) return 0;
	if ((i = firstFree(ai, s, p, 3)) < 0 && (i = firstFree(ai, s, p, 2)) < 0) return 0;   /* an advanced worker first (0x47a0bc) */
	r = simMayBuild(s, i, type);
	if (r == SIM_NEED_BUILDER - 2 || r == SIM_NEED_BUILDER - 3) {   /* the other kind of worker builds this one */
		int g = SIM_NEED_BUILDER - r;
		if ((i = firstFree(ai, s, p, g)) < 0) { if (g == 3) *adv = 1; return 0; }   /* no free advanced worker: one is wanted */
		r = simMayBuild(s, i, type);
	}
	if (r <= SIM_NEED_BUILDING && r > SIM_NEED_BUILDING - 6) st[p].needB |= (uint8_t)(1u << (SIM_NEED_BUILDING - r));   /* ours: it lacks a building this one stands on (a race whose technical facility needs another first): that one is wanted too, or the first-match list would wait on it for ever */
	if (r) return 0;
	if (noSite[p] && s->tick - noSite[p] < SIM_HZ) return 0;
	if (!site(ai, s, type, i, &x, &y)) {                     /* ours: no place round this one (it may stand where nothing fits or be walled in): another free worker of its kind, three at most */
		int g = group(s, &s->unit[i]), j, tried = 0, got = 0;
		for (j = 0; j < s->nUnit && tried < 3 && !got; j++)
			if (j != i && group(s, &s->unit[j]) == g && freeWorker(ai, s, p, j) && simMayBuild(s, j, type) == 0) { tried++; if (site(ai, s, type, j, &x, &y)) { i = j; got = 1; } }
		if (!got) { noSite[p] = s->tick ? s->tick : 1; return 0; }
	}
	if (simOrderBuild(s, p, i, type, x, y) == 0) { ai->builds[p]++; if (!role) bases[p]++; return 1; }
	return 0;
}

/* What it wants built stays wanted until it is ordered or no longer needed (the need bits at
 * 0x587b0a: one is raised a step, first match; the chooser 0x48eee4 then takes the first of those
 * raised that it can do, in the order Courthouse, Inn, home, technical facility, war college,
 * arcanery). Without this a side that hires as fast as it houses would want homes for ever. */
static void builds(Ai *ai, Sim *s, int p, int race, int *adv)
{
	static const int K[4] = { 4, 3, 4, 5 }, order[6] = { 0, 1, 2, 4, 3, 5 };
	int role = wanted(s, p, race), k;
	if (role >= 0) st[p].needB |= (uint8_t)(1u << role);
	for (k = 0; k < 6; k++) {
		int r = order[k], n = count(s, p, r);
		if (!(st[p].needB >> r & 1) || r == role) continue;  /* raised earlier: is it still needed (0x478d70)? */
		if (r == 2 ? n && units(s, p) <= (n - 1) * K[race] : n > 0) st[p].needB &= (uint8_t)~(1u << r);
	}
	for (k = 0; k < 6; k++) {
		int r = order[k];
		if (!(st[p].needB >> r & 1)) continue;
		if (build(ai, s, p, race, r, adv)) { st[p].needB &= (uint8_t)~(1u << r); return; }   /* one action a step */
	}
}

/* Its builders leave once the building passes half its hit points (0x497cc2), and nobody goes
 * back to it. */
static uint32_t siteWork[SIM_MAXSITES], siteAt[SIM_MAXSITES];   /* a site's work when last looked at, and the step it last grew */
static void leave(Sim *s, int p)
{
	int k;
	for (k = 0; k < SIM_MAXSITES; k++) {
		Site *t = &s->site[k];
		/* Ours: a site its builder has not worked on for a minute (it cannot get there, or is held
		 * up for good) is given up: the builder is free and the building is wanted again. The
		 * original cancels when the site turns out impossible (0x4974cc). */
		if (t->owner == p && (t->state == SITE_WAITING || t->state == SITE_RISING) && t->builder) {
			if (t->work != siteWork[k] || !siteAt[k] || s->tick < siteAt[k]) { siteWork[k] = t->work; siteAt[k] = s->tick ? s->tick : 1; }
			else if (s->tick - siteAt[k] > 60 * SIM_HZ) { int b = t->builder - 1; if (s->unit[b].site == k + 1) { s->unit[b].site = 0; s->unit[b].job = JOB_NONE; } t->builder = 0; siteAt[k] = 0; st[p].gaveUp++; continue; }
		} else if (t->owner == p) siteAt[k] = 0;
		if (t->owner != p || t->state != SITE_RISING || !t->builder || t->thing < 0) continue;
		if (s->bhp[t->thing] > s->bstats[t->type].hp / 2) { int b = t->builder - 1; s->unit[b].site = 0; t->builder = 0; simUnitWalkOut(s, b); }   /* and out of it (0x4721c4 sends it three squares off) */
		else {                                              /* drawn away from its work and standing about: back to it (order 0x11, 0x4974cc) */
			const Unit *u = &s->unit[t->builder - 1]; const BuildingStats *b = &s->bstats[t->type];
			if (u->state == UNIT_ALIVE && !u->npath && u->nx < 0 && !u->target && (u->sx != t->sx + b->w / 2 || u->sy != t->sy + b->h / 2) && (s->tick / 2 + (uint32_t)k) % SIM_HZ == 0)
				simOrderResume(s, p, t->builder - 1, k);
		}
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
	/* Measured in the running game (docs/computer-ww1.md section 12): a computer side took on 18
	 * in fifteen minutes with its Inn never empty and tens of thousands in hand, where the rule as
	 * read would hire whoever waits at once. What holds it to that is not found in the code; ours
	 * waits 50 seconds between hires. */
	if (st[p].hiredAt && s->tick - st[p].hiredAt < 50 * SIM_HZ) return;
	wantW = freeW < 2 || !building;
	wantM = !wantW;
	if (wantM && !mercs) wantW = 1;
	if (wantW && mercs && mercs == waiting && waiting >= 6 * count(s, p, 1)) { simSendAway(s, p, firstM); return; }
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int g;
		if (u->owner != p || !u->recruit || u->state != UNIT_ALIVE) continue;
		g = group(s, u);
		if (g == 2 && wantW) { if (simHire(s, p, i) == 0) { ai->hires[p]++; st[p].hiredAt = s->tick ? s->tick : 1; return; } wantW = 0; }
		else if (g == 4 && wantM) { if (simHire(s, p, i) == 0) { ai->hires[p]++; st[p].hiredAt = s->tick ? s->tick : 1; return; } wantM = 0; }
	}
}

static uint32_t rnd(int p, uint32_t n) { st[p].rng = st[p].rng * 1664525u + 1013904223u; return (st[p].rng >> 16) % n; }

static int idle(const Unit *u)
{
	return u->state == UNIT_ALIVE && !u->recruit && !u->job && !u->site && !u->target && !u->targetB && !u->cast && !u->npath && u->nx < 0;
}
static int fighter(const Sim *s, const Unit *u) { int g = group(s, u); return g >= 5 && g <= 10 && u->state == UNIT_ALIVE && !u->recruit; }
static int foe(const Sim *s, int p, int q) { return q >= 1 && q <= 8 && q != p && simPerson(s, q) && !simAllied(s, p, q); }   /* people only (0x471f48) */
static int leaderOf(const Sim *s, int p)
{
	int i;
	for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == p && s->unit[i].state == UNIT_ALIVE && !s->unit[i].recruit && group(s, &s->unit[i]) == 1) return i;
	return -1;
}

/* Training (0x490b44, 0x47ac2c, 0x48e758). Of the seven trainings (actions 11-17) the one wanted
 * is the best score for its cost: score = the weight its Production gives the action + 1, and,
 * while it has none of what the action makes, + (weight + 1) of every action that one opens.
 * (The original leaves out of that sum the actions it found possible as the game began; that
 * list is not worked out here.) What the wanted one waits for is wanted too: the basic fighter
 * before the advanced one, an advanced worker before any fighter. Then the first it can do, in
 * the original's order, is done. A worker is turned into an advanced worker only while it has
 * more than N workers for each advanced worker and one more (5, 4, 3, 4 by race); into a fighter
 * only with an advanced worker, a worker and three of the two together. */
static const struct { uint8_t from, kind, to; } act[7] = {   /* actions 11-17: the group trained, as what, into which group */
	{ 2, TRAIN_ADVWORKER, 3 }, { 2, TRAIN_SCOUT, 5 }, { 5, TRAIN_SCOUT, 6 }, { 2, TRAIN_WARRIOR, 7 }, { 7, TRAIN_WARRIOR, 8 }, { 2, TRAIN_MAGE, 9 }, { 9, TRAIN_MAGE, 10 } };

/* Has it a building of the role a unit can walk into now: standing, nobody still building it
 * (the builder stands in its middle, where a unit sent in goes), the middle free? (Ours: a unit
 * sent to train that cannot get in loses what it paid.) */
static int roomIn(const Sim *s, int p, int role)        /* 1 + the building, 0 none */
{
	const World *w = s->world; int k, j;
	EACH_BUILDING(w, k) {
		const Thing *t = &w->thing[k]; const BuildingStats *b = &s->bstats[t->type];
		int busy = 0;
		if (t->owner != p || t->type >= 24 || t->type % 6 != role || !s->bhp[k]) continue;
		for (j = 0; j < SIM_MAXSITES && !busy; j++) busy = s->site[j].state == SITE_RISING && s->site[j].thing == k && s->site[j].builder;
		if (!busy && !s->occ[(t->y / WORLD_SQ + b->h / 2) * w->gw + t->x / WORLD_SQ + b->w / 2]) return k + 1;
		return 0;                                           /* the first is the one the game sends it to */
	}
	return 0;
}

static int trainOne(Ai *ai, Sim *s, int p, int a)       /* 1 ordered */
{
	int i, kinds[4], n, k;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != p || u->state != UNIT_ALIVE || u->recruit || group(s, u) != act[a].from || ai->keep[p] == i + 1) continue;
		if (act[a].from <= 3 ? !freeWorker(ai, s, p, i) : (u->job || u->site || u->target || u->targetB || (ord && ord[i] && ord[i] != ORD_ROAM))) continue;
		n = simTrainKinds(s, i, kinds);
		for (k = 0; k < n; k++) if (kinds[k] == act[a].kind) {
			int b = roomIn(s, p, simTrainRole(s, i, act[a].kind)) - 1;
			if (b < 0) return 0;
			{	/* can it walk to the door (ours: buildings side by side make pockets, and a unit that cannot get in loses its price)? The ground before the building's bottom row, by the pieces of land ai.c works out */
				const Thing *t = &s->world->thing[b]; const BuildingStats *bs = &s->bstats[t->type];
				int x0 = t->x / WORLD_SQ, y1 = t->y / WORLD_SQ + bs->h, x, me = aiRegionOf(ai, s, u->sx, u->sy), ok = 0;
				int inside = u->sx >= x0 && u->sx < x0 + bs->w && u->sy >= t->y / WORLD_SQ && u->sy < y1;
				for (x = x0; x < x0 + bs->w && !ok; x++) ok = y1 < s->world->gh && me && aiRegionOf(ai, s, x, y1) == me;
				for (x = x0; ok && x < x0 + bs->w; x++) if (simPathLength(s, i, x, y1) >= 0) break;
				if (ok && x == x0 + bs->w) ok = 0;                  /* and a way there in fact */
				if (!ok && !inside) break;                      /* not this one: the next of its kind */
			}
			if (simOrderTrain(s, p, i, act[a].kind) == 0) { ai->trains[p]++; return 1; }
			return 0;
		}
	}
	return 0;
}

static void train(Ai *ai, Sim *s, int p, int race, int adv)
{
	static const int N[4] = { 5, 4, 3, 4 }, kindOf[4] = { 4, 6, 5, 7 }, order[7] = { 0, 3, 1, 5, 4, 2, 6 };   /* 11, 14, 12, 16, 15, 13, 17 */
	const int32_t *wgt = wt[kindOf[ai->production[p] & 3]];
	int have[14] = { 0 }, busy[14] = { 0 }, want[7] = { 0 }, i, a, j, best = -1, W, A; long bs = 0, bc = 1;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != p || u->state != UNIT_ALIVE || u->recruit) continue;
		if (group(s, u) < 14) have[group(s, u)]++;       /* a side's creatures are of groups past the list */
		if (u->job == JOB_TRAIN && u->trainTo < 14) busy[u->trainTo]++;
	}
	W = have[2]; A = have[3];
	if (tables)
		for (a = 0; a < 7; a++) {
			long sc = wgt[11 + a] + 1, c = tcost[act[a].to - 1][race];
			if (!have[act[a].to]) for (j = 0; j < 39; j++) if (unl[race][11 + a][j]) sc += wgt[j] + 1;
			if (c < 1) c = 1;
			if (!a && W <= N[race] * (A + 1)) continue;        /* ours: the advanced worker its reserve rule (below) would refuse is not the best choice either (a side whose advanced worker scored best wanted nothing else, and trained nobody with 36 000 in hand) */
			if (wgt[11 + a] <= 0 && a) continue;             /* an action its Production gives no weight is not on the list (the advanced worker is asked for by need) */
			if (best < 0 || sc * bc > bs * c || (sc * bc == bs * c && sc > bs)) { best = a; bs = sc; bc = c; }
		}
	if (best >= 0) want[best] = 1;
	for (a = 6; a >= 0; a--) {                               /* what a wanted one waits for */
		if (!want[a]) continue;
		if (act[a].from > 3 && !have[act[a].from]) want[a - 1] = 1;
		if (act[a].from == 2 && a && !A) want[0] = 1;
	}
	if (adv) want[0] = 1;                                    /* a building waits for an advanced worker */
	for (a = 6; a >= 2; a -= 2) {                            /* a wanted advanced fighter it cannot make now: more of the basic kind are wanted (what it waits for becomes a need, 0x48e5e8), and research if the training is closed */
		int kinds[4], n, k, f = -1, open = 0;
		if (!want[a] || busy[act[a].to]) continue;
		if (trainOne(ai, s, p, a)) { st[p].trainedAt = s->tick; return; }
		for (i = 0; i < s->nUnit && f < 0; i++) if (s->unit[i].owner == p && s->unit[i].state == UNIT_ALIVE && !s->unit[i].recruit && group(s, &s->unit[i]) == act[a].from) f = i;
		n = f >= 0 ? simTrainKinds(s, f, kinds) : 0;
		for (k = 0; k < n; k++) open |= kinds[k] == act[a].kind;
		if (f >= 0 && !open) st[p].needResearch = 1;
		want[a] = 0; want[a - 1] = 1;
		if (!A) want[0] = 1;
	}
	for (j = 0; j < 7; j++) {
		a = order[j];
		if (!want[a] || busy[act[a].to]) continue;
		if (a == 0 && W <= N[race] * (A + 1)) continue;
		if (a && act[a].from == 2 && (!A || W < 1 || W + A < 3)) continue;
		if (trainOne(ai, s, p, a)) { st[p].trainedAt = s->tick; return; }   /* one action a step */
	}
}

/* Research (0x48f3c4, 0x498664): asked for when a training it wants is closed for want of a
 * discovery. Here: when an advanced fighter it wants is closed and it can pay, a free worker (an
 * advanced one where the building takes no other) goes into a war college, technical facility
 * or arcanery that still has something to find, and researches there. The original's computer is
 * not charged the influence a person pays; nor is this one. Which discovery comes is the game's
 * own choice, as for a person. */
static void research(Ai *ai, Sim *s, int p, int race)
{
	const World *w = s->world; int r = st[p].researcher - 1, k, i;
	if (r >= 0) {
		const Unit *u = &s->unit[r];
		int role;
		if (u->state != UNIT_ALIVE || u->owner != p) { st[p].researcher = 0; return; }
		if (u->job == JOB_RESEARCH) return;
		if (u->npath || u->nx >= 0) return;                  /* still walking in */
		if ((role = simResearchRole(s, r)) >= 0) {           /* inside */
			long inf = s->influence[p];
			s->influence[p] += RESEARCH_INFLUENCE;
			if (simOrderResearch(s, p, r) == 0) { ai->researches[p]++; st[p].needResearch = 0; }
			else { s->influence[p] = inf; if (!simResearchOpen(s, r)) { st[p].barren |= (uint8_t)(1u << role); st[p].barrenAt = s->tick; } }
			st[p].researcher = 0;
		}
		else if (!u->npath && u->nx < 0 && !u->entering) st[p].researcher = 0;
		return;
	}
	if (!st[p].needResearch || (s->tick + (uint32_t)p) % SIM_HZ >= 2) return;
	if (st[p].barren && s->tick - st[p].barrenAt > 300 * SIM_HZ) st[p].barren = 0;
	EACH_BUILDING(w, k) {
		const Thing *t = &w->thing[k];
		int role = t->type % 6, g;
		if (t->owner != p || t->type >= 24 || role < 3 || (st[p].barren >> role & 1) || !s->bhp[k]) continue;
		if (s->resources[p] < simResearchPrice(race, role)) continue;
		for (g = 2; g <= 3; g++)
			if ((i = firstFree(ai, s, p, g)) >= 0 && simUnitEnter(s, i, t->x / WORLD_SQ + 1, t->y / WORLD_SQ + 1)) { st[p].researcher = i + 1; return; }
	}
}

/* A unit done in a building walks a few squares off (0x4721c4 does this for a builder: three
 * squares in a random direction; here for whoever is done with its upgrades too, or its rooms
 * and door stay full). */
static void stepOff(Sim *s, int p, int i)
{
	const World *w = s->world; const Unit *u = &s->unit[i]; int k, r;
	for (k = 0; k < 16; k++) {
		int d = (int)rnd(p, 8), x, y;
		static const int dx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, dy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
		r = 3 + k / 4;
		x = u->sx + r * dx[d]; y = u->sy + r * dy[d];
		if (x < 0 || y < 0 || x >= w->gw || y >= w->gh || w->blocked[y * w->gw + x] || s->occ[y * w->gw + x]) continue;
		simUnitMove(s, i, x, y);
		if (s->unit[i].npath) return;
	}
}

/* Bio-upgrades (0x499838): its leader and fighters with nothing else to do go into a technical
 * facility, no more than three for each it has at a time, and take the first they lack and it
 * can pay for, in the original's order: Resilience, Stealth, Vision, Speed, Strength. */
static void bio(Ai *ai, Sim *s, int p)
{
	static const int kinds[5] = { 4, 1, 2, 3, 0 };
	const World *w = s->world; int i, k, out = 0, fac = -1, nfac = 0;
	EACH_BUILDING(w, k) if (w->thing[k].owner == p && w->thing[k].type < 24 && w->thing[k].type % 6 == 4 && s->bhp[k]) { if (fac < 0) fac = k; nfac++; }
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int m;
		if (u->owner != p || ord[i] != ORD_BIO) continue;
		if (u->state != UNIT_ALIVE || fac < 0) { ord[i] = 0; bioDone[i] = 0; continue; }
		out++;
		if (u->job == JOB_UPGRADE) continue;
		if (u->npath || u->nx >= 0) continue;               /* still walking in: not in the doorway, where it would stand in everyone's way */
		if ((m = simUpgrades(s, i))) {                       /* inside: the first it lacks and can pay for, else done */
			for (k = 0; k < 5; k++)
				if (m >> kinds[k] & 1 && s->resources[p] >= simUpgradePrice(s, i, kinds[k]) && simOrderUpgrade(s, p, i, kinds[k]) == 0) { ai->upgrades[p]++; break; }
			if (k == 5) { ord[i] = 0; out--; bioDone[i] = 1; stepOff(s, p, i); }
		}
		else if (!u->npath && u->nx < 0 && !u->entering) { ord[i] = 0; out--; }   /* did not get in */
	}
	if (fac < 0) return;
	for (i = 0; i < s->nUnit; i++) {                         /* action 37 (0x474b70): one with all five becomes its race's war machine */
		const Unit *u = &s->unit[i]; int kinds[4];
		if (u->owner != p || ord[i] || !idle(u) || u->bio != 0x1f || (s->tick + (uint32_t)i) % (2 * SIM_HZ) >= 2) continue;
		if (simTrainKinds(s, i, kinds) == 1 && kinds[0] == TRAIN_MACHINE && simOrderTrain(s, p, i, TRAIN_MACHINE) == 0) machines[p]++;
	}
	if (s->tick % (120 * SIM_HZ) < 2) for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == p) bioDone[i] = 0;   /* ours: asks again in two minutes (it may have the money then) */
	for (i = 0; i < s->nUnit && out < 3 * nfac; i++) {
		const Unit *u = &s->unit[i];
		int g = group(s, u);
		if (u->owner != p || ord[i] || !idle(u) || u->bio == 0x1f || bioDone[i] || !(g == 1 || (g >= 5 && g <= 10))) continue;
		if ((s->tick + (uint32_t)i) % (2 * SIM_HZ) >= 2) continue;
		if (s->resources[p] < 75) continue;
		if (simUnitEnter(s, i, w->thing[fac].x / WORLD_SQ + 1, w->thing[fac].y / WORLD_SQ + 1)) { ord[i] = ORD_BIO; out++; }
	}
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

/* Fences and mines (0x491980, 0x491bdc, read 2026-12-21 from the decompiled code; the squares'
 * tests lost their arguments there, so this is the reading that fits them and what a long-time
 * player remembers): an advanced worker on the gathering order looks over the squares within its
 * sight (taken as the radius: the byte at +0x1c of its unit record), column by column. A free
 * square whose square above is a building's door gets an offensive wall; a free square whose
 * square above is a building but not its door gets a land mine. Not while a building going up
 * needs the money. Ours: only at its own buildings (whose, is not read). One piece an order. */
static int fortify(const Ai *ai, Sim *s, int p, int i)
{
	const World *w = s->world; const Unit *u = &s->unit[i];
	int r = simSight(s, u), x, y, pass, f, k;
	long need = 0;
	for (f = 0; f < SIM_MAXSITES; f++)
		if (s->site[f].state == SITE_RISING && s->site[f].builder && s->unit[s->site[f].builder - 1].owner == p && s->bstats[s->site[f].type].price > need) need = s->bstats[s->site[f].type].price;
	for (pass = 0; pass < 2; pass++) {
		int kind = pass ? PIECE_MINE : PIECE_OFFWALL;
		if (simMayLay(s, i, kind) || s->resources[p] < simPiecePrice(s, kind, ai->race[p]) + need) continue;
		for (x = u->sx - r; x <= u->sx + r + 1; x++)
			for (y = u->sy - r; y <= u->sy + r + 1; y++) {
				int dx, dy, door = 0, above = 0;
				if (x < 0 || y < 1 || x >= w->gw || y >= w->gh || s->occ[y * w->gw + x] || !simCanLay(s, kind, x, y, i)) continue;
				EACH_BUILDING(w, k) {
					const Thing *t = &w->thing[k]; const BuildingStats *b = &s->bstats[t->type];
					int bx = t->x / WORLD_SQ, by = t->y / WORLD_SQ;
					if (t->owner != p || t->type >= 24 || !s->bhp[k] || x < bx || x >= bx + b->w || y - 1 < by || y - 1 >= by + b->h) continue;
					above = 1; door = simDoorSquare(s, k, &dx, &dy) && dx == x && dy == y - 1;
					break;
				}
				if (!above || door != !pass) continue;
				if (simOrderLay(s, p, i, kind, x, y) == 0) { s->unit[i].layLeft = 1; st[p].lays[pass]++; return 1; }
			}
	}
	return 0;
}

static void gather(const Ai *ai, Sim *s, int p)
{
	const World *w = s->world; int i, k;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int hx = u->sx, hy = u->sy, sx, sy; long bd = -1;
		if (freeWorker(ai, s, p, i) && group(s, u) == 3 && !u->target && (s->tick / 2 + (uint32_t)i) % (2 * SIM_HZ) == 0 && fortify(ai, s, p, i)) continue;   /* every other second (ours) */
		if (!freeWorker(ai, s, p, i) || u->job != JOB_NONE || u->npath || u->nx >= 0 || u->target || u->targetB) continue;
		if ((s->tick / 2 + (uint32_t)i) % (SIM_HZ / 2)) continue;   /* looks once a second (ours; by half steps: a side thinks every other step) */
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

static int room(const Sim *s)
{
	if (!seen && !(seen = calloc(9, sizeof *seen))) return 0;
	if (ordCap < s->capUnit) {
		uint8_t *a = realloc(ord, (size_t)s->capUnit), *b = a ? realloc(arg, (size_t)s->capUnit) : NULL, *c = b ? realloc(bioDone, (size_t)s->capUnit) : NULL;
		if (a) ord = a;
		if (b) arg = b;
		if (!c) return 0;
		bioDone = c; memset(bioDone + ordCap, 0, (size_t)(s->capUnit - ordCap));
		memset(ord + ordCap, 0, (size_t)(s->capUnit - ordCap)); memset(arg + ordCap, 0, (size_t)(s->capUnit - ordCap));
		ordCap = s->capUnit;
	}
	return 1;
}

/* Its units look round (0x472690): a person's leader in sight is remembered, and a building of
 * theirs when it knows none or the one it knew is gone. The ground they stand on is marked. */
static void look(const Sim *s, int p)
{
	const World *w = s->world; int i, j, k, q, gone[9];
	for (q = 1; q <= 8; q++) {
		gone[q] = 1;
		if (!st[p].B[q]) continue;
		EACH_BUILDING(w, k) {
			const Thing *t = &w->thing[k]; const BuildingStats *b = &s->bstats[t->type];
			int x = (st[p].B[q] - 1) % w->gw, y = (st[p].B[q] - 1) / w->gw;
			if (t->owner == q && t->type < 24 && x >= t->x / WORLD_SQ && y >= t->y / WORLD_SQ && x < t->x / WORLD_SQ + b->w && y < t->y / WORLD_SQ + b->h) { gone[q] = 0; break; }
		}
	}
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int r, cx, cy;
		if (u->owner != p || u->state != UNIT_ALIVE || u->recruit) continue;
		r = simSight(s, u) + 3;
		for (cy = (u->sy - r) / 2; cy <= (u->sy + r) / 2; cy++)
			for (cx = (u->sx - r) / 2; cx <= (u->sx + r) / 2; cx++)
				if (cx >= 0 && cy >= 0 && cx < CELLS && cy < CELLS) seen[p][cy * CELLS + cx] = s->tick + 1;
		for (j = 0; j < s->nUnit; j++) {
			const Unit *v = &s->unit[j];
			if (!foe(s, p, v->owner) || v->state != UNIT_ALIVE || v->recruit || group(s, v) != 1) continue;
			if (abs(v->sx - u->sx) <= r && abs(v->sy - u->sy) <= r) st[p].A[v->owner] = 1 + v->sy * w->gw + v->sx;
		}
		EACH_BUILDING(w, k) {
			const Thing *t = &w->thing[k]; const BuildingStats *b;
			int x, y;
			if (!foe(s, p, t->owner) || t->type >= 24 || !gone[t->owner]) continue;
			b = &s->bstats[t->type]; x = t->x / WORLD_SQ + b->w / 2; y = t->y / WORLD_SQ + b->h / 2;
			if (abs(x - u->sx) <= r && abs(y - u->sy) <= r) { st[p].B[t->owner] = 1 + y * w->gw + x; gone[t->owner] = 0; }
		}
	}
}

/* Its leader stands in its nearest home, and goes back there whenever it has been drawn away
 * (order 0xf, 0x497094). */
/* An even Stance: its units fight only when one of them is hurt (0x45c314 -> 0x45bac8): every unit
 * of its near the one hurt goes for whoever did it. "Near": five squares, as for the leader. With an
 * odd Stance the engine's own target search does this and more. */
static void retaliate(Sim *s, int p)
{
	int i, j;
	if (!st[p].even || (s->tick + (uint32_t)p) % 16 >= 2) return;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *v = &s->unit[i], *a;
		if (v->owner != p || v->state != UNIT_ALIVE || !v->hitBy) continue;
		a = &s->unit[v->hitBy - 1];
		if (a->state != UNIT_ALIVE || a->owner == p || !a->target || s->unit[a->target - 1].owner != p) continue;   /* still at one of its */
		if (abs(a->sx - v->sx) > 8 || abs(a->sy - v->sy) > 8) continue;
		for (j = 0; j < s->nUnit; j++) {
			const Unit *f = &s->unit[j];
			if (f->owner != p || f->state != UNIT_ALIVE || f->recruit || f->target || f->job == JOB_TRAIN || f->site || group(s, f) == 1) continue;
			if (group(s, f) < 4 || group(s, f) > 10) continue;                 /* fighters and mercenaries (which are "eligible" is not read) */
			if (abs(f->sx - v->sx) > 5 || abs(f->sy - v->sy) > 5) continue;
			simUnitAttack(s, j, v->hitBy - 1);
		}
	}
}

/* The leader in a fight (0x494830, the group 1 branch; its spell, if it knows one, is cast by spells() before this): it backs off to
 * the square three straight away from whoever is at it while every other unit of its side near it
 * goes for that one; with no such square it fights, and gives its command whatever the meter says.
 * A fighter that has an enemy leader for a target gives the command at a full meter. "Near": the
 * reading says "in its box"; taken as five squares. */
static void leaderFight(Sim *s, int p)
{
	const World *w = s->world; int l = leaderOf(s, p), i, t = -1;
	Unit *u;
	for (i = 0; i < s->nUnit && s->influence[p] >= INFLUENCE_MAX; i++) {   /* an enemy leader in a fighter's sights */
		const Unit *f = &s->unit[i];
		if (f->owner != p || !fighter(s, f) || !f->target) continue;
		if (group(s, &s->unit[f->target - 1]) == 1 && foe(s, p, s->unit[f->target - 1].owner) && l >= 0 && simBattleCry(s, p, l) == 0) st[p].cries++;
	}
	if (l < 0) return;
	u = &s->unit[l];
	if (u->target) t = u->target - 1;
	else if (u->hitBy && s->unit[u->hitBy - 1].state == UNIT_ALIVE && s->unit[u->hitBy - 1].target == l + 1) t = u->hitBy - 1;
	if (t < 0 || s->unit[t].state != UNIT_ALIVE || s->unit[t].owner == p) return;
	{
		const Unit *e = &s->unit[t];
		int dx = (u->sx > e->sx) - (u->sx < e->sx), dy = (u->sy > e->sy) - (u->sy < e->sy), x = u->sx + 3 * dx, y = u->sy + 3 * dy, back = 0;
		if (ord[l] == ORD_BACK && u->npath) back = 1;                   /* on its way off already */
		else if ((dx || dy) && x >= 0 && y >= 0 && x < w->gw && y < w->gh && !w->blocked[y * w->gw + x] && !s->occ[y * w->gw + x]) {
			simUnitMove(s, l, x, y);
			if (s->unit[l].npath) { ord[l] = ORD_BACK; back = 1; st[p].backs++; }
		}
		if (!back) {                                         /* nowhere to go: it fights, and calls */
			if (!u->target) simUnitAttack(s, l, t);
			if (simBattleCryLeader(s, p, l) == 0) st[p].cries++;
		}
		for (i = 0; i < s->nUnit; i++) {                     /* the others near it: at that one */
			const Unit *f = &s->unit[i];
			if (i == l || f->owner != p || f->state != UNIT_ALIVE || f->recruit || f->target == t + 1 || f->job == JOB_TRAIN) continue;
			if (abs(f->sx - u->sx) > 5 || abs(f->sy - u->sy) > 5) continue;
			simUnitAttack(s, i, t);
		}
	}
}

/* The verdict (0x494830 with 0x492320): a unit of its side that is at an enemy unit weighs the two
 * sides in a box round itself (as wide as its sight, six at least): each side's attacks, halved,
 * at 70 in 100, less the other's armour. Losing is the enemy's margin more than twice its own.
 * A losing unit of a side with an even Stance backs off three squares straight away from its
 * target; any other fights on, and its side's leader gives the command if the meter is full.
 * Ours: the attack is the type's better one; the original adds for weapons carried, bio-upgrades
 * and distance, takes its chance from the campaign's level, and counts some buildings. */
static long margin(const Sim *s, const Unit *c, int r, int own)
{
	long att = 0, arm = 0; int i, n = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *v = &s->unit[i]; const UnitStats *a = &s->stats[v->type];
		if (v->state != UNIT_ALIVE || v->recruit || !v->owner || abs(v->sx - c->sx) > r || abs(v->sy - c->sy) > r) continue;
		if ((v->owner == c->owner || simAllied(s, c->owner, v->owner)) == own) { att += (a->melee > a->ranged ? a->melee : a->ranged) / 2; n++; }
		else arm += a->armour;
	}
	return n ? att * 70 / 100 - arm : 0;
}
static int losing(const Sim *s, const Unit *u)
{
	int r = simSight(s, u); long mine, theirs;
	if (r < 6) r = 6;
	mine = margin(s, u, r / 2, 1); theirs = margin(s, u, r / 2, 0);
	return mine * 2 < theirs;
}
static void verdicts(Sim *s, int p)
{
	const World *w = s->world; int i, l = leaderOf(s, p);
	if ((s->tick + (uint32_t)p) % 16 >= 2) return;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i]; const Unit *e;
		if (u->owner != p || !fighter(s, u) || !u->target || i == l) continue;
		e = &s->unit[u->target - 1];
		if (e->state != UNIT_ALIVE || !e->owner || e->owner == p || !losing(s, u)) continue;
		if (st[p].even) {
			int dx = (u->sx > e->sx) - (u->sx < e->sx), dy = (u->sy > e->sy) - (u->sy < e->sy), x = u->sx + 3 * dx, y = u->sy + 3 * dy;
			if ((dx || dy) && x >= 0 && y >= 0 && x < w->gw && y < w->gh && !w->blocked[y * w->gw + x] && !s->occ[y * w->gw + x]) {
				simUnitMove(s, i, x, y);
				if (s->unit[i].npath) { ord[i] = ORD_BACK; st[p].backs++; continue; }
			}
		}
		if (l >= 0 && s->influence[p] >= INFLUENCE_MAX && simBattleCry(s, p, l) == 0) st[p].cries++;
	}
}

/* Spells (0x493f48, tried before an attack is carried on): a caster of its side that has a target
 * knows all it could learn, for nothing, and casts by its race, the first it knows and has the
 * mana for:
 *   Tha'Roon, at a unit: Mental Blast, else Compulsive Fear, else Command Voice;
 *   Obblinox: Crumbling at a building; Fiery Bolt at a unit;
 *   Eaggra: Regenerative Touch on its side's most damaged unit within 8; Nature's Voice on a
 *     creature against it; else Meteor Storm at the target;
 *   Shama'Li: Healing on its side's most damaged unit within 2; Vision Quest on its side's best
 *     unit within 3, else on itself.
 * Ours: "best" is the dearest; the creature is looked for within 8; Crumbling is aimed at the
 * building's middle (the original looks for where most stands, 0x493c5c); the Shama'Li's cast on
 * itself has a test in the original that was not understood (object +0x1b not 6) and is left out
 * here; Fear acts at the caster in our engine. Twice a second a side. */
static int casts[9], lastCast[9];
int ai1Casts(int p) { return p >= 1 && p <= 8 ? casts[p] : 0; }
int ai1LastCast(int p) { return p >= 1 && p <= 8 ? lastCast[p] : -1; }   /* the spell its last cast was (for the tests) */
static int hurtFriend(const Sim *s, int p, const Unit *c, int r)
{
	int i, best = -1, bd = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *v = &s->unit[i]; int d;
		if (v->owner != p || v->state != UNIT_ALIVE || v->recruit || group(s, v) == 11 || group(s, v) == 0) continue;
		if (abs(v->sx - c->sx) > r || abs(v->sy - c->sy) > r) continue;
		d = (int)s->stats[v->type].hp - (int)v->hp;
		if (d > bd) { bd = d; best = i; }
	}
	return best;
}
static void spells(Sim *s, int p)
{
	const World *w = s->world; int i;
	if ((s->tick + (uint32_t)p) % (SIM_HZ / 2) >= 2) return;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		int race, t, tb, j, x, y; uint32_t k;
		if (u->owner != p || u->state != UNIT_ALIVE || u->recruit || u->cast || (!u->target && !u->targetB)) continue;
		race = u->type >= 12 && u->type < 52 ? (u->type - 12) / 10 : -1;
		if (race < 0) continue;
		simLearnFree(s, i);
		if (!(k = simKnownSpells(s, i))) continue;
		t = u->target ? u->target - 1 : -1; tb = u->targetB ? u->targetB - 1 : -1;
		if (t >= 0 && s->unit[t].state != UNIT_ALIVE) t = -1;
#define KNOWS(sp) (k >> (sp) & 1)
#define CAST(sp, on, cx, cy) (KNOWS(sp) && simOrderCast(s, p, i, sp, on, cx, cy) == 0 && ((lastCast[p] = (sp)), 1))
		x = t >= 0 ? s->unit[t].sx : u->sx; y = t >= 0 ? s->unit[t].sy : u->sy;
		switch (race) {
		case 0:
			if (t >= 0 && (CAST(SPELL_MENTAL_BLAST, t, x, y) || CAST(SPELL_FEAR, t, x, y) || CAST(SPELL_COMMAND_VOICE, t, x, y))) casts[p]++;
			break;
		case 1:
			if (tb >= 0 && tb < w->nThing && w->thing[tb].type < 24) {
				const Thing *b = &w->thing[tb];
				if (CAST(SPELL_CRUMBLING, -1, b->x / WORLD_SQ + s->bstats[b->type].w / 2, b->y / WORLD_SQ + s->bstats[b->type].h / 2)) { casts[p]++; break; }
			}
			if (t >= 0 && CAST(SPELL_FIERY_BOLT, -1, x, y)) casts[p]++;
			break;
		case 2:
			if ((j = hurtFriend(s, p, u, 8)) >= 0 && CAST(SPELL_REGEN_TOUCH, j, s->unit[j].sx, s->unit[j].sy)) { casts[p]++; break; }
			if (KNOWS(SPELL_NATURES_VOICE)) {
				int c = -1;
				for (j = 0; j < s->nUnit && c < 0; j++) {
					const Unit *v = &s->unit[j];
					if (v->state == UNIT_ALIVE && group(s, v) == 11 && simHostile(s, u, v) && abs(v->sx - u->sx) <= 8 && abs(v->sy - u->sy) <= 8) c = j;
				}
				if (c >= 0 && CAST(SPELL_NATURES_VOICE, c, s->unit[c].sx, s->unit[c].sy)) { casts[p]++; break; }
			}
			if (t >= 0 && CAST(SPELL_METEOR_STORM, -1, x, y)) casts[p]++;
			break;
		case 3:
			if ((j = hurtFriend(s, p, u, 2)) >= 0 && CAST(SPELL_HEALING, j, s->unit[j].sx, s->unit[j].sy)) { casts[p]++; break; }
			if (KNOWS(SPELL_VISION_QUEST)) {
				int c = -1; long bp = -1;
				for (j = 0; j < s->nUnit; j++) {
					const Unit *v = &s->unit[j];
					if (j == i || v->owner != p || v->state != UNIT_ALIVE || v->recruit || abs(v->sx - u->sx) > 3 || abs(v->sy - u->sy) > 3) continue;
					if ((long)s->stats[v->type].price > bp) { bp = s->stats[v->type].price; c = j; }
				}
				if (c >= 0 && CAST(SPELL_VISION_QUEST, c, s->unit[c].sx, s->unit[c].sy)) casts[p]++;
			}
			break;
		}
#undef KNOWS
#undef CAST
	}
}

static void leaderHome(Sim *s, int p)
{
	const World *w = s->world; int i = leaderOf(s, p), k, hx = -1, hy = -1; long bd = -1;
	const Unit *u;
	if (i < 0 || !idle(u = &s->unit[i]) || (s->tick + (uint32_t)p) % SIM_HZ) return;
	EACH_BUILDING(w, k) {
		const Thing *t = &w->thing[k];
		long dx, dy, d; int x, y;
		if (t->owner != p || t->type >= 24 || t->type % 6 != 2 || !s->bhp[k]) continue;
		{ int j, busy = 0; for (j = 0; j < SIM_MAXSITES && !busy; j++) busy = s->site[j].state == SITE_RISING && s->site[j].thing == k && s->site[j].builder; if (busy) continue; }   /* not one its builder is still in: the leader would stand where it works */
		x = t->x / WORLD_SQ + s->bstats[t->type].w / 2; y = t->y / WORLD_SQ + s->bstats[t->type].h / 2;
		dx = x - u->sx; dy = y - u->sy; d = dx * dx + dy * dy;
		if (bd < 0 || d < bd) { bd = d; hx = x; hy = y; }
	}
	if (hx >= 0 && (u->sx != hx || u->sy != hy)) simUnitEnter(s, i, hx, hy);
}

/* A point to scout (0x47f6cc): ten squares from the party's first unit in one of the eight
 * directions, starting from its facing plus a throw of 0-6 (the reading says "the leader": taken
 * as the party's, since from the side's leader, who stays home, nothing past ten squares of home
 * would ever be found; to be read again); free ground one of the party can walk
 * to; the first it has never seen, else the one seen longest ago. */
static int scoutPoint(const Sim *s, int p, int unit, int *ox, int *oy)
{
	static const int dx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, dy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
	const World *w = s->world; int k, d0, best = -1; uint32_t bs = 0;
	const Unit *c = &s->unit[unit];
	d0 = c->facing + (int)rnd(p, 7);
	for (k = 0; k < 8; k++) {
		int d = (d0 + k) & 7, x = c->sx + 10 * dx[d], y = c->sy + 10 * dy[d]; uint32_t when;
		if (x < 0 || y < 0 || x >= w->gw || y >= w->gh || w->blocked[y * w->gw + x] || s->occ[y * w->gw + x]) continue;
		if (simPathLength(s, unit, x, y) < 0) continue;
		when = x / 2 < CELLS && y / 2 < CELLS ? seen[p][(y / 2) * CELLS + x / 2] : 0;
		if (!when) { *ox = x; *oy = y; return 1; }
		if (best < 0 || when < bs) { best = d; bs = when; *ox = x; *oy = y; }
	}
	return best >= 0;
}

/* What one of its units on an order sees to fight: a person's leader first, else the unit with
 * the fewest hit points, the nearer of two alike (0x472690); for the town and roaming orders a
 * building when there is no unit. 1 if it went for something. */
static int engage(Sim *s, int p, int i, int towns)
{
	const World *w = s->world; const Unit *u = &s->unit[i];
	int r = simSight(s, u), j, k, best = -1; long bhp = 0, bd = 0;
	for (j = 0; j < s->nUnit; j++) {
		const Unit *v = &s->unit[j];
		long d;
		if (!foe(s, p, v->owner) || v->state != UNIT_ALIVE || v->recruit || abs(v->sx - u->sx) > r || abs(v->sy - u->sy) > r) continue;
		if (group(s, v) == 1) { best = j; break; }
		d = (long)(v->sx - u->sx) * (v->sx - u->sx) + (long)(v->sy - u->sy) * (v->sy - u->sy);
		if (best < 0 || v->hp < bhp || (v->hp == bhp && d < bd)) { best = j; bhp = v->hp; bd = d; }
	}
	if (best >= 0) { simUnitAttack(s, i, best); return s->unit[i].target != 0; }
	if (!towns) return 0;
	EACH_BUILDING(w, k) {
		const Thing *t = &w->thing[k];
		int x, y;
		if (!foe(s, p, t->owner) || t->type >= 24 || !s->bhp[k]) continue;
		x = t->x / WORLD_SQ + s->bstats[t->type].w / 2; y = t->y / WORLD_SQ + s->bstats[t->type].h / 2;
		if (abs(x - u->sx) <= r && abs(y - u->sy) <= r) { simUnitAttackBuilding(s, i, k); return 1; }
	}
	return 0;
}

/* The war switch (0x492c50): once it knows where a person's leader or building is and has more
 * than 12 units. (The original means to count fighters and mercenaries; a stray read makes it
 * count every unit in most games, and that is what is done here.) There is no way back. */
static void warSwitch(const Sim *s, int p)
{
	int q, known = 0;
	if (st[p].war) return;
	for (q = 1; q <= 8; q++) known |= foe(s, p, q) && (st[p].A[q] || st[p].B[q]);
	if (known && units(s, p) > 12) st[p].war = 1;
}

/* Who goes where (0x493480, and the orders' own routines 0x494ee8, 0x498d5c, 0x4959a8). At war
 * every idle fighter walks, by itself, to the nearest person's leader it knows of, else to a
 * building it knows of; with nothing known, or at peace, parties of three scout. Mercenaries
 * always roam. */
/* Can the unit walk there (0x48198c)? By the pieces of land ours works out (ai.c): the same
 * piece as the place, or as ground within three squares of it (a building's middle is no ground). */
static int reach(const Ai *ai, const Sim *s, int i, int x, int y)
{
	int me = aiRegionOf(ai, s, s->unit[i].sx, s->unit[i].sy), dx, dy;
	if (!me) return 0;
	for (dy = -3; dy <= 3; dy++)
		for (dx = -3; dx <= 3; dx++)
			if (x + dx >= 0 && y + dy >= 0 && x + dx < s->world->gw && y + dy < s->world->gh && aiRegionOf(ai, s, x + dx, y + dy) == me) return 1;
	return 0;
}

static void dispatch(Ai *ai, Sim *s, int p)
{
	const World *w = s->world; int l = leaderOf(s, p), i, q, ta = 0, tb = 0, n = 0; long bd = -1;
	for (q = 1; q <= 8; q++) {                               /* the nearest known leader to its own, else any known building */
		int x, y; long d;
		if (!foe(s, p, q)) continue;
		if (st[p].B[q] && !tb) tb = q;
		if (!st[p].A[q]) continue;
		x = (st[p].A[q] - 1) % w->gw; y = (st[p].A[q] - 1) / w->gw;
		d = l < 0 ? 0 : (long)(x - s->unit[l].sx) * (x - s->unit[l].sx) + (long)(y - s->unit[l].sy) * (y - s->unit[l].sy);
		if (bd < 0 || d < bd) { bd = d; ta = q; }
	}
	for (i = 0; i < s->nUnit; i++) {                         /* the orders they are on */
		const Unit *u = &s->unit[i];
		if (u->owner != p || u->state != UNIT_ALIVE) { if (u->owner == p || !u->owner) ord[i] = 0; continue; }
		if (u->recruit) continue;
		if (group(s, u) == 4 && !ord[i]) ord[i] = ORD_ROAM;
		if (!ord[i] || ord[i] == ORD_BIO || (s->tick + (uint32_t)i) % 10 >= 2) continue;
		if (u->target || u->targetB) continue;
		if (engage(s, p, i, ord[i] != ORD_LEADER)) continue;
		if (!idle(u)) continue;
		if (ord[i] == ORD_LEADER || ord[i] == ORD_TOWN) {     /* there and nothing to see: forget the place, roam */
			int32_t *t = ord[i] == ORD_LEADER ? &st[p].A[arg[i]] : &st[p].B[arg[i]];
			int x = *t ? (*t - 1) % w->gw : -1, y = *t ? (*t - 1) / w->gw : -1, r = simSight(s, u);
			if (*t && (abs(x - u->sx) > r || abs(y - u->sy) > r)) { simUnitMove(s, i, x, y); continue; }   /* not there yet (a long way comes in pieces) */
			*t = 0; ord[i] = ORD_ROAM;
		}
		else if (st[p].war && (ta || tb) && fighter(s, u)) continue;   /* idle and a place known: the march below takes it (the original's dispatch runs before the orders) */
		else { int x, y; if (scoutPoint(s, p, i, &x, &y)) simUnitMove(s, i, x, y); }
	}
	if (st[p].war && (ta || tb)) {
		int o = ta ? ORD_LEADER : ORD_TOWN, t = ta ? ta : tb, at = ta ? st[p].A[t] : st[p].B[t];
		int x = (at - 1) % w->gw, y = (at - 1) / w->gw;
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (u->owner != p || !fighter(s, u) || !idle(u) || ord[i] == o || (s->tick + (uint32_t)i) % SIM_HZ >= 2) continue;
			if (!reach(ai, s, i, x, y)) continue;
			ord[i] = (uint8_t)o; arg[i] = (uint8_t)t; simUnitMove(s, i, x, y); st[p].marches++;
		}
		return;
	}
	for (i = 0; i < s->nUnit; i++) n += s->unit[i].owner == p && fighter(s, &s->unit[i]) && idle(&s->unit[i]) && !ord[i];
	if (n > 3) {                                             /* a scouting party: three, the others within 5 squares of the first */
		int first = -1, got = 0, x, y;
		for (i = 0; i < s->nUnit && got < 3; i++) {
			const Unit *u = &s->unit[i];
			if (u->owner != p || !fighter(s, u) || !idle(u) || ord[i]) continue;
			if (first < 0) { if (!scoutPoint(s, p, i, &x, &y)) return; first = i; }
			else if (abs(u->sx - s->unit[first].sx) > 5 || abs(u->sy - s->unit[first].sy) > 5) continue;
			ord[i] = ORD_ROAM; simUnitMove(s, i, x, y); got++;
		}
		if (got) st[p].scouts++;
	}
}

void ai1Step(Ai *ai, Sim *s, int p)
{
	int race = ai->race[p], adv = 0;
	if ((s->tick + (uint32_t)p) % 2) return;                 /* the original thinks every step of its 16 a second; ours has 30 */
	if (!room(s)) return;
	if ((s->tick + (uint32_t)p) % 16 < 2) look(s, p);
	warSwitch(s, p);
	aiRegions(ai, s);
	dispatch(ai, s, p);
	leave(s, p);
	builds(ai, s, p, race, &adv);
	hire(ai, s, p, st[p].needB != 0);
	train(ai, s, p, race, adv);
	research(ai, s, p, race);
	st[p].even = !(ai->stance[p] & 1);
	/* Its meter (measured, section 12): full from the start, where a person's starts at the map's
	 * value, and full again within a minute of a research taking half. */
	if (s->influence[p] < INFLUENCE_MAX) { s->influence[p] += 3; if (s->influence[p] > INFLUENCE_MAX || s->tick < 4) s->influence[p] = INFLUENCE_MAX; }
	retaliate(s, p);
	spells(s, p);
	verdicts(s, p);
	leaderFight(s, p);
	bio(ai, s, p);
	leaderHome(s, p);                                       /* after the upgrades: those come first (0x499c70) */
	gather(ai, s, p);
}
