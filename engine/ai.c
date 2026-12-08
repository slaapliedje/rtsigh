#include "ai.h"
#include <stdlib.h>
#include <string.h>

#define THINK        SIM_HZ            /* each computer player thinks once a second */
#define WORKERS      6                 /* workers it keeps; more are trained into fighters */
#define DEFEND       12                /* squares round its buildings it defends */
#define WAVE_GAP     (60 * SIM_HZ)     /* at least this long between attack waves */
#define CHASE        30                /* squares a wave looks for its next target */
#define RESERVE      1000              /* kept back from hiring and training while it builds */
static const int waveSize[4] = { 0, 0, 6, 4 };   /* by stance: Passive and Defensive send none */
static const int buildOrder[] = { 0, 1, 2, 4, 3, 5 };   /* Courthouse, Inn, home, technical, war college, arcanery */

int aiInit(Ai *ai, const Sim *s, int human, const int *type, const int *production, const int *stance)
{
	int p, i, count[9][4];
	memset(ai, 0, sizeof *ai);
	memset(count, 0, sizeof count);
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner >= 1 && u->owner <= 8 && u->type >= 12 && u->type < 52) count[u->owner][(u->type - 12) / 10]++;
	}
	for (p = 1; p <= 8; p++) {
		int r, best = -1;
		for (r = 0; r < 4; r++) if (count[p][r] && (best < 0 || count[p][r] > count[p][best])) best = r;
		if (p == human || best < 0) continue;
		if (type && type[p] != 2 && type[p] != 3) continue;
		ai->on[p] = 1; ai->race[p] = best;
		ai->production[p] = production ? production[p] & 3 : 0;
		ai->stance[p] = stance ? stance[p] & 3 : 2;
	}
	ai->capUnit = s->capUnit;
	ai->wave = calloc((size_t)s->capUnit, 1);
	return ai->wave ? 0 : -1;
}

void aiFree(Ai *ai) { free(ai->wave); memset(ai, 0, sizeof *ai); }

static const Unit *kept;                               /* the unit a plan keeps for itself, for idle() */
static int idle(const Unit *u)
{
	return u != kept && u->state == UNIT_ALIVE && !u->recruit && !u->job && !u->site && !u->target && !u->targetB && !u->cast && !u->npath && u->nx < 0;
}

static int fighter(const Sim *s, const Unit *u)
{
	int g = s->stats[u->type].group;
	return g >= 4 && g <= 10 && !u->recruit && u->state == UNIT_ALIVE;
}

/* Its home: the middle of its first finished Courthouse, else of any unit; 0 if it has nothing. */
static int home(const Sim *s, int p, int *hx, int *hy)
{
	const World *w = s->world; int i;
	*hx = *hy = 0;
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		if (t->owner == p && t->type < 24 && t->type % 6 == 0 && simFinished(s, i)) {
			*hx = t->x / WORLD_SQ + s->bstats[t->type].w / 2; *hy = t->y / WORLD_SQ + s->bstats[t->type].h / 2;
			return 2;
		}
	}
	{	/* no Courthouse yet: the unit nearest the middle of its units */
		long cx = 0, cy = 0, n = 0, bd = -1;
		for (i = 0; i < s->nUnit; i++)
			if (s->unit[i].owner == p && s->unit[i].state == UNIT_ALIVE && !s->unit[i].recruit) { cx += s->unit[i].sx; cy += s->unit[i].sy; n++; }
		if (!n) return 0;
		cx /= n; cy /= n;
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			long d = (u->sx - cx) * (u->sx - cx) + (u->sy - cy) * (u->sy - cy);
			if (u->owner == p && u->state == UNIT_ALIVE && !u->recruit && (bd < 0 || d < bd)) { bd = d; *hx = u->sx; *hy = u->sy; }
		}
		return 1;
	}
}

static long d2(const Unit *u, int x, int y) { return (long)(u->sx - x) * (u->sx - x) + (long)(u->sy - y) * (u->sy - y); }

/* Its free worker nearest (x, y) that is not `not` (and of rank `rank`, if not 0); -1 none. */
static int nearestWorker(const Sim *s, int p, int x, int y, int rank, int not)
{
	int i, best = -1;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int g = s->stats[u->type].group;
		if (i == not || u->owner != p || u->state != UNIT_ALIVE || u->recruit || (g != 2 && g != 3) || u->site ||
		    u->job == JOB_TRAIN || u->job == JOB_RESEARCH || (rank && simRank(u->type) != rank)) continue;
		if (best < 0 || d2(u, x, y) < d2(&s->unit[best], x, y)) best = i;
	}
	return best;
}

static int building(const Sim *s, int p)                   /* a site of its own still going up */
{
	int i;
	for (i = 0; i < SIM_MAXSITES; i++)
		if (s->site[i].owner == p && (s->site[i].state == SITE_WAITING || s->site[i].state == SITE_RISING)) return 1;
	return 0;
}

static int has(const Sim *s, int p, int role)                /* finished or going up */
{
	int i;
	if (simHasRole(s, p, role)) return 1;
	for (i = 0; i < SIM_MAXSITES; i++)
		if (s->site[i].owner == p && s->site[i].type % 6 == role && (s->site[i].state == SITE_WAITING || s->site[i].state == SITE_RISING)) return 1;
	return 0;
}

/* A spot for building `type` near (hx, hy) with a free square all round it, so paths stay open. */
static int spot(const Sim *s, int type, int builder, int hx, int hy, int *ox, int *oy)
{
	const World *w = s->world; const BuildingStats *b = &s->bstats[type];
	int r, dx, dy, x, y, i, j, ok;
	for (r = 2; r <= 64; r += 1)            /* some starts are clearings: Tha'Roon 2's nearest room is 34 squares off */
		for (dy = -r; dy <= r; dy += 2)
			for (dx = -r; dx <= r; dx += 2) {
				if (abs(dx) != r && abs(dy) != r) continue;
				x = hx + dx - b->w / 2; y = hy + dy - b->h / 2;
				if (x < 1 || y < 1 || x + b->w + 1 >= w->gw || y + b->h + 1 >= w->gh) continue;
				if (!simCanPlace(s, type, x, y, builder)) continue;
				for (ok = 1, i = 0; i < s->nUnit && ok; i++) {    /* not beside a creature that stays put and bites (the Bonca wanders off) */
					const Unit *c = &s->unit[i];
					ok = !(c->owner == 0 && simAlive(c) && s->stats[c->type].group == 11 && c->type > 1 && (s->stats[c->type].melee || s->stats[c->type].ranged) &&
					       c->sx >= x - 3 && c->sx < x + b->w + 3 && c->sy >= y - 3 && c->sy < y + b->h + 3);
					if (ok && c->owner >= 1 && c->owner <= 8 && c->owner != s->unit[builder].owner && !simAllied(s, s->unit[builder].owner, c->owner) && simAlive(c) && !c->recruit &&
					    c->sx >= x - 12 && c->sx < x + b->w + 12 && c->sy >= y - 12 && c->sy < y + b->h + 12) ok = 0;   /* nor near an enemy */
				}
				if (!ok) continue;
				for (ok = 1, j = y - 1; j <= y + b->h && ok; j++)
					for (i = x - 1; i <= x + b->w && ok; i++) ok = !w->blocked[j * w->gw + i];
				if (ok && builder >= 0) {                   /* and a walk not much longer than the way (valleys that don't meet) */
					int d = abs(x - s->unit[builder].sx) > abs(y - s->unit[builder].sy) ? abs(x - s->unit[builder].sx) : abs(y - s->unit[builder].sy);
					int n = simPathLength(s, builder, x, y);
					ok = n >= 0 && n <= 2 * d + 12;
				}
				if (ok) { *ox = x; *oy = y; return 1; }
			}
	return 0;
}

/* Builds the next thing on its list it may; sets *wantAdv when an advanced worker is needed.
 * Returns the price it is saving for, or 0. */
static int buildNext(Ai *ai, Sim *s, int p, int hx, int hy, int *wantAdv)
{
	int k, i, race = ai->race[p];
	for (k = 0; k < SIM_MAXSITES; k++) {                    /* a site of its own nobody is building: send a worker */
		const Site *t = &s->site[k];
		const BuildingStats *b = &s->bstats[t->type];
		Unit *v; int old = -1, mx = t->sx + b->w / 2, my = t->sy + b->h / 2;
		if (t->owner != p || (t->state != SITE_WAITING && t->state != SITE_RISING)) continue;
		v = t->builder ? &s->unit[t->builder - 1] : NULL;
		if (v && v->state == UNIT_ALIVE && v->site == k + 1) {
			if (v->npath || v->nx >= 0 || (v->sx == mx && v->sy == my)) continue;   /* on its way, or at work */
			v->site = 0; old = t->builder - 1;              /* stopped short (no way there): another one */
		}
		if ((i = nearestWorker(s, p, mx, my, 0, old)) >= 0) simOrderResume(s, p, i, k);
	}
	if (building(s, p)) return 0;
	if (ai->holdAt[p]) {                                    /* hold back until it has an army (a plan's choice) */
		int nb = 0, nf = 0;
		for (i = 0; i < s->world->nThing; i++) nb += s->world->thing[i].kind == THING_BUILDING && s->world->thing[i].owner == p;
		for (i = 0; i < s->nUnit; i++) nf += s->unit[i].owner == p && fighter(s, &s->unit[i]);
		if (nb >= ai->holdAt[p] && nf < ai->holdFighters[p]) return 0;
	}
	for (k = 0; k < (ai->nOrder[p] ? ai->nOrder[p] : (int)(sizeof buildOrder / sizeof *buildOrder)); k++) {
		int role = ai->nOrder[p] ? ai->order[p][k] : buildOrder[k], type = race * 6 + role;
		if (ai->nOrder[p]) {                                /* a given order: each entry is one more of that role */
			int want = 0, got = 0, j;
			for (j = 0; j <= k; j++) want += ai->order[p][j] == role;
			for (j = 0; j < s->world->nThing; j++) got += s->world->thing[j].kind == THING_BUILDING && s->world->thing[j].owner == p && s->world->thing[j].type == type;
			for (j = 0; j < SIM_MAXSITES; j++) got += s->site[j].owner == p && s->site[j].type == type && (s->site[j].state == SITE_WAITING || s->site[j].state == SITE_RISING);
			if (got >= want) continue;
		} else if (role == 2 ? simHousing(s, p) > simPopulation(s, p) + 1 || (has(s, p, 1) == 0 && simHasRole(s, p, 2)) : has(s, p, role)) continue;
		{	/* the nearest worker of the rank that may build it */
			int r, x, y, rank;
			if ((i = nearestWorker(s, p, hx, hy, 2, -1)) < 0 && (i = nearestWorker(s, p, hx, hy, 3, -1)) < 0) return 0;
			r = simMayBuild(s, i, type);
			if (r <= SIM_NEED_BUILDER && r > SIM_NEED_BUILDER - 11) {
				rank = SIM_NEED_BUILDER - r;
				if ((i = nearestWorker(s, p, hx, hy, rank, -1)) < 0) { if (rank == 3) *wantAdv = 1; continue; }
				r = simMayBuild(s, i, type);
			}
			if (r == SIM_NEED_RESOURCES) return s->bstats[type].price;
			if (r) continue;                                /* needs another building, unit or research first */
			if (spot(s, type, i, hx, hy, &x, &y) && simOrderBuild(s, p, i, type, x, y) == 0) { ai->builds[p]++; return 0; }
		}
	}
	return 0;
}

static void gather(Sim *s, int p, int hx, int hy)          /* idle workers mine near home */
{
	int i, r, x, y, sx = -1, sy = -1;
	for (r = 1; r <= 25 && sx < 0; r++)
		for (y = hy - r; y <= hy + r && sx < 0; y++)
			for (x = hx - r; x <= hx + r && sx < 0; x++)
				if ((abs(x - hx) == r || abs(y - hy) == r) && simIsSource(s, x, y)) { sx = x; sy = y; }
	if (sx < 0) return;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int g = s->stats[u->type].group;
		if (u->owner == p && (g == 2 || g == 3) && idle(u)) simOrderMine(s, p, i, sx, sy);
	}
}

static void hire(Ai *ai, Sim *s, int p, int reserve)
{
	int i;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner != p || !u->recruit || u->state != UNIT_ALIVE) continue;
		if (ai->hireRank[p] && simRank(u->type) < ai->hireRank[p]) continue;
		if (s->resources[p] < simHirePrice(s, i) + reserve) return;
		if (ai->maxUnits[p]) {
			int j, n = 0;
			for (j = 0; j < s->nUnit; j++) n += s->unit[j].owner == p && s->unit[j].state == UNIT_ALIVE && !s->unit[j].recruit;
			if (n >= ai->maxUnits[p]) return;
		}
		if (simHire(s, p, i) == SIM_NEED_HOME) return;
		ai->hires[p]++;
	}
}

static void train(Ai *ai, Sim *s, int p, int reserve, int wantAdv)
{
	int i, kinds[4], n, k, want, workers = simCountRank(s, p, ai->race[p], 2);
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int rank = simRank(u->type);
		if (u->owner != p || u->state != UNIT_ALIVE || u->recruit || u->site || u->job == JOB_TRAIN || u->job == JOB_RESEARCH) continue;
		if (s->resources[p] < reserve + 200) return;
		if (!(n = simTrainKinds(s, i, kinds))) continue;
		if (rank == 2) {                                    /* a worker: advanced worker when needed, else a fighter if there are enough workers */
			int order[4], no = 0, j;
			for (k = 0; k < n; k++) if (kinds[k] == TRAIN_ADVWORKER && wantAdv) order[no++] = TRAIN_ADVWORKER;
			if (!no && workers > (ai->keepWorkers[p] ? ai->keepWorkers[p] : WORKERS)) {                 /* the preferred kind first, then the others it may have */
				int pref = ai->production[p] == 1 ? TRAIN_WARRIOR : ai->production[p] == 2 ? TRAIN_SCOUT :
				           ai->production[p] == 3 ? TRAIN_MAGE : (int)(ai->trained[p] % 3);
				for (k = 0; k < n; k++) if (kinds[k] == pref) order[no++] = pref;
				for (k = 0; k < n; k++) if (kinds[k] != TRAIN_ADVWORKER && kinds[k] != pref) order[no++] = kinds[k];
			}
			for (j = 0; j < no; j++) {
				want = order[j];
				if (simOrderTrain(s, p, i, want) == 0) { ai->trains[p]++; ai->trained[p]++; workers--; if (want == TRAIN_ADVWORKER) wantAdv = 0; break; }
			}
		} else if (rank >= 5 && idle(u)) {                  /* a fighter: its advanced rank when allowed */
			if (simOrderTrain(s, p, i, kinds[0]) == 0) { ai->trains[p]++; }
		}
	}
}

static void research(Ai *ai, Sim *s, int p)
{
	const World *w = s->world;
	int i, r = ai->researcher[p] - 1;
	if (r >= 0) {                                           /* the one sent in: research once inside */
		const Unit *u = &s->unit[r];
		if (u->state != UNIT_ALIVE || u->owner != p) { ai->researcher[p] = 0; return; }
		if (u->job == JOB_RESEARCH) return;
		if (simResearchRole(s, r) >= 0) {
			int role = simResearchRole(s, r);
			if (simOrderResearch(s, p, r) == 0) ai->researches[p]++;
			else if (!simResearchOpen(s, r)) { ai->barren[p] |= (uint8_t)(1u << role); ai->barrenTick[p] = s->tick; }
			ai->researcher[p] = 0;
		}
		else if (!u->npath && u->nx < 0 && !u->entering) ai->researcher[p] = 0;   /* didn't get in */
		return;
	}
	if (ai->noResearch[p] || s->resources[p] < 3000 || s->influence[p] < RESEARCH_INFLUENCE) return;
	if (ai->barren[p] && s->tick - ai->barrenTick[p] > 180 * SIM_HZ) ai->barren[p] = 0;   /* try again later (ours) */
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		int role = t->type % 6, j;
		if (t->owner != p || t->type >= 24 || role < 3 || (ai->barren[p] >> role & 1) || !simFinished(s, i)) continue;
		for (j = 0; j < s->nUnit; j++) {
			const Unit *u = &s->unit[j];
			if (u->owner == p && idle(u) && simRank(u->type) >= 2 && simUnitEnter(s, j, t->x / WORLD_SQ + 1, t->y / WORLD_SQ + 1)) {
				ai->researcher[p] = j + 1;
				return;
			}
		}
	}
}

/* Bio-upgrades (WW.EXE's computer, 0x499838: it buys them in the order Resilience, Stealth,
 * Vision, Speed, Strength, each it can afford). Ours: one fighter at a time is sent into the
 * technical facility and given what it may have while money is left over. */
static void upgrade(Ai *ai, Sim *s, int p, int reserve)
{
	static const int order[5] = { 4, 1, 2, 3, 0 };
	const World *w = s->world;
	int i, k, r = ai->upgrader[p] - 1;
	if (r >= 0) {
		const Unit *u = &s->unit[r];
		int m;
		if (u->state != UNIT_ALIVE || u->owner != p) { ai->upgrader[p] = 0; return; }
		if (u->job == JOB_UPGRADE) return;
		if ((m = simUpgrades(s, r))) {
			for (k = 0; k < 5; k++)
				if (m >> order[k] & 1 && s->resources[p] >= reserve + simUpgradePrice(s, r, order[k]) + 500) {
					if (simOrderUpgrade(s, p, r, order[k]) == 0) { ai->upgrades[p]++; return; }
				}
			ai->upgrader[p] = 0;                            /* nothing more it can have now */
		} else if (!u->npath && u->nx < 0 && !u->entering) ai->upgrader[p] = 0;
		return;
	}
	if (s->resources[p] < reserve + 1500) return;
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		int j;
		if (t->owner != p || t->type >= 24 || t->type % 6 != 4 || !simFinished(s, i)) continue;
		for (j = 0; j < s->nUnit; j++) {
			const Unit *u = &s->unit[j];
			if (u->owner == p && idle(u) && fighter(s, u) && simRank(u->type) >= 5 && u->bio != 0x1f && !ai->wave[j] &&
			    simUnitEnter(s, j, t->x / WORLD_SQ + 1, t->y / WORLD_SQ + 1)) { ai->upgrader[p] = j + 1; return; }
		}
	}
}

/* Its workers repair its damaged buildings, one at each (ours). */
static void repair(Ai *ai, Sim *s, int p, int hx, int hy, int reserve)
{
	const World *w = s->world;
	int i, j;
	(void)reserve;
	if (s->resources[p] < 200) return;                      /* before anything else (ours) */
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		int busy = 0, wk;
		if (t->owner != p || t->type >= 24 || !simFinished(s, i) || s->bhp[i] * 4 >= s->bstats[t->type].hp * 3) continue;
		for (j = 0; j < s->nUnit && !busy; j++) busy = s->unit[j].owner == p && s->unit[j].job == JOB_REPAIR && s->unit[j].repairB == i + 1;
		if (busy) continue;
		if ((wk = nearestWorker(s, p, t->x / WORLD_SQ, t->y / WORLD_SQ, 0, -1)) < 0) continue;
		(void)hx; (void)hy;
		if (simOrderRepair(s, p, wk, i) == 0) ai->repairs[p]++;
	}
}

/* Mages learn the spells the engine has, then heal the hurt and blast enemies near them (ours). */
static int enemyNear(const Sim *s, int p, int x, int y, int reach, int creatures);
static void cast(Ai *ai, Sim *s, int p, int reserve)
{
	int i, j;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		int g = s->stats[u->type].group, target;
		uint32_t known;
		if (u->owner != p || u->state != UNIT_ALIVE || u->recruit || (g != 9 && g != 10) || u->cast || u->job != JOB_NONE) continue;
		known = simKnownSpells(s, i);
		if (known >> SPELL_HEALING & 1 && u->mana >= s->spell[SPELL_HEALING].cost) {
			int best = -1, bd = 0;
			for (j = 0; j < s->nUnit; j++) {
				const Unit *v = &s->unit[j];
				int d = abs(v->sx - u->sx) + abs(v->sy - u->sy);
				if (v->owner != p || v->state != UNIT_ALIVE || v->recruit || d > 8 || v->hp * 5 >= s->stats[v->type].hp * 3) continue;
				if (best < 0 || d < bd) { best = j; bd = d; }
			}
			if (best >= 0 && simOrderCast(s, p, i, SPELL_HEALING, best, -1, -1) == 0) { ai->casts[p]++; continue; }
		}
		if ((target = enemyNear(s, p, u->sx, u->sy, 8, 0)) < 0) {
			if (idle(u) && s->resources[p] >= reserve + LEARN_PRICE + 1000) {   /* learn one it may */
				uint32_t m = simLearnable(s, i); int k;
				for (k = 0; k < SIM_SPELLS; k++) if (m >> k & 1 && simSpellTarget(k) >= 0 && k != SPELL_CRUMBLING && k != SPELL_INSIGHT && k != SPELL_BLOOD_BOIL) break;
				if (k < SIM_SPELLS && simOrderLearn(s, p, i, k) == 0) ai->learns[p]++;
			}
			continue;
		}
		if (known >> SPELL_FIERY_BOLT & 1 && u->mana >= s->spell[SPELL_FIERY_BOLT].cost) {   /* not where it would burn its own */
			const Unit *v = &s->unit[target]; int own = 0;
			for (j = 0; j < s->nUnit && !own; j++) own = simAllied(s, p, s->unit[j].owner) && s->unit[j].state == UNIT_ALIVE && abs(s->unit[j].sx - v->sx) <= 2 && abs(s->unit[j].sy - v->sy) <= 2;
			if (!own && simOrderCast(s, p, i, SPELL_FIERY_BOLT, -1, v->sx, v->sy) == 0) { ai->casts[p]++; continue; }
		}
		if (known >> SPELL_METEOR_STORM & 1 && u->mana >= s->spell[SPELL_METEOR_STORM].cost) {   /* as Fiery Bolt, with room for its spread */
			const Unit *v = &s->unit[target]; int own = 0;
			for (j = 0; j < s->nUnit && !own; j++) own = simAllied(s, p, s->unit[j].owner) && s->unit[j].state == UNIT_ALIVE && abs(s->unit[j].sx - v->sx) <= 5 && abs(s->unit[j].sy - v->sy) <= 5;
			if (!own && simOrderCast(s, p, i, SPELL_METEOR_STORM, -1, v->sx, v->sy) == 0) { ai->casts[p]++; continue; }
		}
		if (known >> SPELL_VISION_QUEST & 1 && u->effect != EFF_QUEST && u->mana >= s->spell[SPELL_VISION_QUEST].cost && simOrderCast(s, p, i, SPELL_VISION_QUEST, i, -1, -1) == 0) { ai->casts[p]++; continue; }   /* on itself, as WW.EXE's player does */
		if (known >> SPELL_SUMMONING & 1 && u->mana >= s->spell[SPELL_SUMMONING].cost && simOrderCast(s, p, i, SPELL_SUMMONING, -1, 0, 0) == 0) { ai->casts[p]++; continue; }
		if (known >> SPELL_MENTAL_BLAST & 1 && u->mana >= s->spell[SPELL_MENTAL_BLAST].cost && simOrderCast(s, p, i, SPELL_MENTAL_BLAST, target, -1, -1) == 0) ai->casts[p]++;
	}
}

/* The enemy unit nearest (x, y) within `reach` squares: another player's, or with creatures
 * a creature that is up; -1 none. */
static int enemyNear(const Sim *s, int p, int x, int y, int reach, int creatures)
{
	int i, best = -1; long bd = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *v = &s->unit[i];
		long d;
		if (v->state != UNIT_ALIVE || simAllied(s, p, v->owner) || v->recruit || simSeenAs(s, p, v) == 4) continue;   /* not an Invisible one it has not found */
		if (v->owner == 0 ? !creatures || v->dormant || !v->target || s->unit[v->target - 1].owner != p : v->owner > 8) continue;   /* creatures only when they are after its units */
		d = (long)(v->sx - x) * (v->sx - x) + (long)(v->sy - y) * (v->sy - y);
		if (d <= (long)reach * reach && (best < 0 || d < bd)) { best = i; bd = d; }
	}
	return best;
}

/* The nearest building of another player (1-8) within reach squares of (x, y), or -1. */
static int buildingNear(const Sim *s, int p, int x, int y, int reach)
{
	int i, best = -1; long bd = 0;
	for (i = 0; i < s->world->nThing; i++) {
		const Thing *t = &s->world->thing[i];
		long dx, dy, d;
		if (t->kind != THING_BUILDING || simAllied(s, p, t->owner) || t->owner < 1 || t->owner > 8 || t->type >= 32) continue;
		dx = t->x / WORLD_SQ - x; dy = t->y / WORLD_SQ - y; d = dx * dx + dy * dy;
		if (d <= (long)reach * reach && (best < 0 || d < bd)) { best = i; bd = d; }
	}
	return best;
}

static void fight(Ai *ai, Sim *s, int p, int hx, int hy)
{
	int i, n = 0, target;
	/* defend: anyone near home */
	if ((target = enemyNear(s, p, hx, hy, DEFEND, 1)) >= 0)
		for (i = 0; i < s->nUnit; i++)
			if (s->unit[i].owner == p && fighter(s, &s->unit[i]) && idle(&s->unit[i])) simUnitAttack(s, i, target);
	/* units out on a wave: on to the next target near them, or home */
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (!ai->wave[i] || u->owner != p) continue;
		if (u->state != UNIT_ALIVE) { ai->wave[i] = 0; continue; }
		if (!idle(u)) continue;
		if ((target = enemyNear(s, p, u->sx, u->sy, CHASE, 0)) >= 0) simUnitAttack(s, i, target);
		else if ((target = buildingNear(s, p, u->sx, u->sy, CHASE)) >= 0) simUnitAttackBuilding(s, i, target);   /* then the town */
		else { ai->wave[i] = 0; simUnitMove(s, i, hx, hy); }
	}
	/* a new wave */
	if (!waveSize[ai->stance[p]] || s->tick - ai->lastWave[p] < WAVE_GAP) return;
	for (i = 0; i < s->nUnit; i++) n += s->unit[i].owner == p && fighter(s, &s->unit[i]) && idle(&s->unit[i]) && !ai->wave[i];
	if (n < waveSize[ai->stance[p]] || (target = enemyNear(s, p, hx, hy, 1000, 0)) < 0) return;
	for (i = 0; i < s->nUnit; i++)
		if (s->unit[i].owner == p && fighter(s, &s->unit[i]) && idle(&s->unit[i])) { simUnitAttack(s, i, target); ai->wave[i] = 1; }
	ai->lastWave[p] = s->tick; ai->waves[p]++;
}

void aiStep(Ai *ai, Sim *s)
{
	int p;
	for (p = 1; p <= 8; p++) {
		int hx, hy, at, reserve, wantAdv = 0;
		if (!ai->on[p] || (s->tick + (uint32_t)p * 3) % THINK) continue;   /* players think in turn */
		if (!(at = home(s, p, &hx, &hy))) continue;
		kept = ai->keep[p] > 0 && ai->keep[p] <= s->nUnit ? &s->unit[ai->keep[p] - 1] : NULL;
		reserve = buildNext(ai, s, p, hx, hy, &wantAdv);
		if (reserve) reserve = reserve > RESERVE ? reserve : RESERVE;
		if (at == 2) gather(s, p, hx, hy);
		hire(ai, s, p, reserve);
		train(ai, s, p, reserve, wantAdv);
		research(ai, s, p);
		upgrade(ai, s, p, reserve);
		repair(ai, s, p, hx, hy, reserve);
		cast(ai, s, p, reserve);
		fight(ai, s, p, hx, hy);
	}
}
