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
		if (s->world->game == 2) { if (u->owner >= 1 && u->owner <= 8 && simSide2(u->type)) count[u->owner][simSide2(u->type) - 1]++; }   /* War Wind II: its side, 0-3 */
		else if (u->owner >= 1 && u->owner <= 8 && u->type >= 12 && u->type < 52) count[u->owner][(u->type - 12) / 10]++;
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
	ai->region = calloc((size_t)s->world->gw * s->world->gh, sizeof *ai->region);
	return ai->wave && ai->region ? 0 : -1;
}

void aiTakeOver(Ai *ai, const Sim *s, int p)
{
	int i, r, best = -1, count[4] = { 0 };
	if (p < 1 || p > 8 || ai->on[p]) return;
	for (i = 0; i < s->nUnit; i++) {                     /* its race: as aiInit finds it */
		const Unit *u = &s->unit[i];
		if (u->owner != p || u->state == UNIT_DEAD) continue;
		if (s->world->game == 2) { if (simSide2(u->type)) count[simSide2(u->type) - 1]++; }
		else if (u->type >= 12 && u->type < 52) count[(u->type - 12) / 10]++;
	}
	for (r = 0; r < 4; r++) if (count[r] && (best < 0 || count[r] > count[best])) best = r;
	ai->on[p] = 1; ai->race[p] = best < 0 ? 0 : best;
	ai->production[p] = 0; ai->stance[p] = 2;
	ai->lastWave[p] = s->tick;                           /* ours: no wave at once, the side gets its bearings first */
	ai->researcher[p] = ai->upgrader[p] = ai->keep[p] = 0;
	if (s->world->game == 2) ai2TakeOver(ai, s, p);
}

void aiFree(Ai *ai) { free(ai->wave); free(ai->region); memset(ai, 0, sizeof *ai); }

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
	EACH_BUILDING(w, i) {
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
		if (i == not || u == kept || u->owner != p || u->state != UNIT_ALIVE || u->recruit || (g != 2 && g != 3) || u->site ||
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
		EACH_BUILDING(s->world, i) nb += s->world->thing[i].kind == THING_BUILDING && s->world->thing[i].owner == p;
		for (i = 0; i < s->nUnit; i++) nf += s->unit[i].owner == p && fighter(s, &s->unit[i]);
		if (nb >= ai->holdAt[p] && nf < ai->holdFighters[p]) return 0;
	}
	for (k = 0; k < (ai->nOrder[p] ? ai->nOrder[p] : (int)(sizeof buildOrder / sizeof *buildOrder)); k++) {
		int role = ai->nOrder[p] ? ai->order[p][k] : buildOrder[k], type = race * 6 + role;
		if (ai->nOrder[p]) {                                /* a given order: each entry is one more of that role */
			int want = 0, got = 0, j;
			for (j = 0; j <= k; j++) want += ai->order[p][j] == role;
			EACH_BUILDING(s->world, j) got += s->world->thing[j].kind == THING_BUILDING && s->world->thing[j].owner == p && s->world->thing[j].type == type;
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
	/* the Inns' package (ours): mercenaries once it has the workers it keeps, or when only fighters are wanted */
	simSetRecruitPlan(s, p, ai->hireRank[p] > 2 || simCountRank(s, p, ai->race[p], 2) >= (ai->keepWorkers[p] ? ai->keepWorkers[p] : WORKERS) ? RECRUIT_WAR : RECRUIT_NORMAL);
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
	EACH_BUILDING(w, i) {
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
	EACH_BUILDING(w, i) {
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
	EACH_BUILDING(w, i) {
		const Thing *t = &w->thing[i];
		int busy = 0, wk;
		if (t->owner != p || t->type >= 24 || !simComplete(s, i) || s->bhp[i] * 4 >= s->bstats[t->type].hp * 3) continue;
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
	EACH_BUILDING(s->world, i) {
		const Thing *t = &s->world->thing[i];
		long dx, dy, d;
		if (t->kind != THING_BUILDING || simAllied(s, p, t->owner) || t->owner < 1 || t->owner > 8 || t->type >= SIM_BUILDING_TYPES) continue;
		dx = t->x / WORLD_SQ - x; dy = t->y / WORLD_SQ - y; d = dx * dx + dy * dy;
		if (d <= (long)reach * reach && (best < 0 || d < bd)) { best = i; bd = d; }
	}
	return best;
}

/* The land in pieces: squares one can walk between get one number (water, forest and buildings
 * part them; a bridge joins them). Worked out again every REGION_EVERY, as forests are cut and
 * bridges laid. War Wind II's water is not in `blocked` (its bridges take the water off). */
#define SHUT(k) (w->blocked[k] || (w->game == 2 && (w->ground[k] & GROUND_WATER)))
#define REGION_EVERY (30 * SIM_HZ)
void aiRegions(Ai *ai, const Sim *s)
{
	const World *w = s->world;
	int n = w->gw * w->gh, k, next = 0, *stack;
	if (ai->regionTick && s->tick - ai->regionTick < REGION_EVERY) return;
	if (!(stack = malloc(sizeof *stack * (size_t)n))) return;
	memset(ai->region, 0, sizeof *ai->region * (size_t)n);
	for (k = 0; k < n; k++) {
		int top = 0;
		if (ai->region[k] || SHUT(k)) continue;
		if (next == 65535) break;
		ai->region[k] = (uint16_t)++next; stack[top++] = k;
		while (top) {
			int q = stack[--top], x = q % w->gw, y = q / w->gw, dx, dy;
			for (dy = -1; dy <= 1; dy++)
				for (dx = -1; dx <= 1; dx++) {
					int nx = x + dx, ny = y + dy, j = ny * w->gw + nx;
					if (nx < 0 || ny < 0 || nx >= w->gw || ny >= w->gh || ai->region[j] || SHUT(j)) continue;
					ai->region[j] = (uint16_t)next; stack[top++] = j;
				}
		}
	}
	free(stack);
	ai->regionTick = s->tick ? s->tick : 1;
}
#undef SHUT

int aiRegionOf(const Ai *ai, const Sim *s, int x, int y)   /* of the square itself; 0 blocked or not worked out */
{
	const World *w = s->world;
	return ai->region && x >= 0 && y >= 0 && x < w->gw && y < w->gh ? ai->region[y * w->gw + x] : 0;
}

static int regionAt(const Ai *ai, const Sim *s, int x, int y)    /* of the square, or of the land right round it (a building's) */
{
	const World *w = s->world;
	int d, dx, dy;
	for (d = 0; d <= 3; d++)
		for (dy = -d; dy <= d; dy++)
			for (dx = -d; dx <= d; dx++) {
				int nx = x + dx, ny = y + dy;
				if (nx >= 0 && ny >= 0 && nx < w->gw && ny < w->gh && ai->region[ny * w->gw + nx]) return ai->region[ny * w->gw + nx];
			}
	return 0;
}

/* The nearest enemy unit or building to (x, y) on the land `region` (0: any land); *b set for a
 * building. -1: none. */
static int enemyOn(const Ai *ai, const Sim *s, int p, int region, int x, int y, int *b, int *ex, int *ey)
{
	int i, best = -1; long bd = 0;
	*b = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *v = &s->unit[i];
		long d;
		if (v->state != UNIT_ALIVE || v->owner < 1 || v->owner > 8 || simAllied(s, p, v->owner) || v->recruit || simSeenAs(s, p, v) == 4) continue;
		if (region && regionAt(ai, s, v->sx, v->sy) != region) continue;
		d = (long)(v->sx - x) * (v->sx - x) + (long)(v->sy - y) * (v->sy - y);
		if (best < 0 || d < bd) { best = i; bd = d; *ex = v->sx; *ey = v->sy; }
	}
	EACH_BUILDING(s->world, i) {
		const Thing *t = &s->world->thing[i];
		long dx, dy, d;
		if (t->kind != THING_BUILDING || simAllied(s, p, t->owner) || t->owner < 1 || t->owner > 8 || t->type >= SIM_BUILDING_TYPES) continue;
		if (region && regionAt(ai, s, t->x / WORLD_SQ, t->y / WORLD_SQ) != region) continue;
		dx = t->x / WORLD_SQ - x; dy = t->y / WORLD_SQ - y; d = dx * dx + dy * dy;
		if (best < 0 || d < bd) { best = i; bd = d; *b = 1; *ex = t->x / WORLD_SQ; *ey = t->y / WORLD_SQ; }
	}
	return best;
}

static int shoreOf(const Ai *ai, const Sim *s, int x, int y, int region)   /* a water square with land of the region beside it */
{
	const World *w = s->world;
	int dx, dy;
	if (x < 0 || y < 0 || x >= w->gw || y >= w->gh || !(w->ground[y * w->gw + x] & GROUND_WATER) || !w->blocked[y * w->gw + x]) return 0;
	for (dy = -1; dy <= 1; dy++)
		for (dx = -1; dx <= 1; dx++) {
			int nx = x + dx, ny = y + dy;
			if (nx >= 0 && ny >= 0 && nx < w->gw && ny < w->gh && ai->region[ny * w->gw + nx] == region) return 1;
		}
	return 0;
}

/* A barge is p's to use: its own, or one it made that nobody has got into yet (War Wind: a new vehicle is nobody's). */
static int bargeOf(const Unit *u, int p) { return u->owner == p || (!u->owner && u->madeBy == p); }

static int cargoOf(const Unit *b) { int k, n = 0; for (k = 0; k < SIM_CARGO; k++) n += !!b->cargo[k]; return n; }

/* Across the water (ours; WW.EXE's computer is not read): when no enemy stands on its own land it
 * makes barges at its shore (an advanced worker and whatever its race needs for one), fills them
 * with idle fighters four at a time, sails them to the nearest shore of the enemy's land it can
 * reach, lets them out there as a wave, and comes back for more. Returns 1 while it is at it. */
enum { FERRY_HOME, FERRY_OVER, FERRY_BACK };
#define FERRY_LAND_EVERY (60 * SIM_HZ)
static int cross(Ai *ai, Sim *s, int p, int hx, int hy)
{
	const World *w = s->world;
	int homeR, b, ex = 0, ey = 0, enemyR, i, k, nb = 0, slot;
	aiRegions(ai, s);
	int under = 0;
	for (k = 0; k < AI_FERRIES; k++) under |= ai->ferry[p][k].unit != 0;
	if (!under && (s->tick / THINK) % 5) return 0;        /* with no barge: a look every 5 seconds */
	under = 0;
	homeR = regionAt(ai, s, hx, hy);                       /* 0: all it has is afloat */
	for (k = 0; k < AI_FERRIES; k++) {                      /* a crossing under way is seen through */
		int u = ai->ferry[p][k].unit - 1;
		under |= u >= 0 && (ai->ferry[p][k].state == FERRY_OVER || cargoOf(&s->unit[u]));
	}
	for (i = 0; i < s->nUnit && !under; i++) under = s->unit[i].owner == p && s->unit[i].state == UNIT_ALIVE && s->unit[i].type == SIM_VEHICLE + 1 && cargoOf(&s->unit[i]);
	if (!under && homeR && enemyOn(ai, s, p, homeR, hx, hy, &b, &ex, &ey) >= 0) return 0;      /* someone to fight on foot */
	if (enemyOn(ai, s, p, 0, hx, hy, &b, &ex, &ey) < 0) return 0;
	if (!(enemyR = regionAt(ai, s, ex, ey))) return 0;
	for (k = 0; k < AI_FERRIES; k++) {                      /* its barges: drop the lost, take in the new */
		int u = ai->ferry[p][k].unit - 1;
		if (u >= 0 && (!bargeOf(&s->unit[u], p) || !simAlive(&s->unit[u]) || s->unit[u].type != SIM_VEHICLE + 1)) ai->ferry[p][k].unit = 0;
		nb += ai->ferry[p][k].unit != 0;
	}
	for (i = 0; i < s->nUnit && nb < AI_FERRIES; i++) {
		const Unit *u = &s->unit[i];
		int known = 0;
		if (!bargeOf(u, p) || u->state != UNIT_ALIVE || u->type != SIM_VEHICLE + 1) continue;
		for (k = 0; k < AI_FERRIES; k++) known |= ai->ferry[p][k].unit == i + 1;
		if (known) continue;                                /* wherever it is: that is where it comes back to */
		for (k = 0; k < AI_FERRIES; k++) if (!ai->ferry[p][k].unit) break;
		ai->ferry[p][k].unit = i + 1; ai->ferry[p][k].state = cargoOf(u) ? FERRY_OVER : FERRY_HOME; ai->ferry[p][k].hx = u->sx; ai->ferry[p][k].hy = u->sy;
		nb++;
	}
	if (nb < 2 && homeR) {                                  /* another barge: the nearest shore of its land to home */
		int wk = -1, r = SIM_CANNOT, making = 0;
		for (i = 0; i < s->nUnit; i++) making |= s->unit[i].owner == p && s->unit[i].state == UNIT_ALIVE && s->unit[i].job == JOB_VEHICLE;
		for (i = 0; i < s->nUnit && !making; i++) {
			const Unit *u = &s->unit[i];
			int g = s->stats[u->type].group, c;
			if (u->owner != p || u->state != UNIT_ALIVE || u->recruit || (g != 2 && g != 3) || u->job == JOB_TRAIN || u->site) continue;
			c = simVehicleCheck(s, i, 1);
			if (c == 0 && (wk < 0 || r)) { wk = i; r = 0; }
			else if (wk < 0 || (r && c == SIM_NEED_RESOURCES)) { wk = i; r = c; }
		}
		if (!making && wk >= 0 && r == SIM_NEED_BUILDER - 3) ai->needAdv[p] = 1;
		if (!making && wk >= 0 && r == 0) {
			int d, x, y, done = 0;
			for (d = 1; d <= 60 && !done; d++)
				for (y = hy - d; y <= hy + d && !done; y++)
					for (x = hx - d; x <= hx + d && !done; x += (y == hy - d || y == hy + d) ? 1 : 2 * d)
						if (shoreOf(ai, s, x, y, homeR) && simCanPlaceVehicle(s, 1, x, y) && simOrderVehicle(s, p, wk, 1, x, y) == 0) done = 1;
		}
	}
	if (!nb) return 1;
	if (!ai->landTick[p] || s->tick - ai->landTick[p] > FERRY_LAND_EVERY) {   /* the landing: a shore of their land a barge can sail to, the nearest to them */
		int bu = -1, x, y, tries = 0; long bd = 0;
		for (k = 0; k < AI_FERRIES; k++) if (ai->ferry[p][k].unit) { bu = ai->ferry[p][k].unit - 1; break; }
		ai->landTick[p] = s->tick ? s->tick : 1; ai->landX[p] = -1;
		for (;;) {
			int cx = -1, cy = -1; long cd = 0;
			for (y = 0; y < w->gh; y++)
				for (x = 0; x < w->gw; x++) {
					long d = (long)(x - ex) * (x - ex) + (long)(y - ey) * (y - ey);
					if (d <= bd || (cx >= 0 && d >= cd) || !shoreOf(ai, s, x, y, enemyR) || s->occ[y * w->gw + x]) continue;
					cx = x; cy = y; cd = d;
				}
			if (cx < 0 || ++tries > 12) break;
			bd = cd + 24;                                   /* the next try a little further off */
			if (simPathLength(s, bu, cx, cy) >= 0) { ai->landX[p] = cx; ai->landY[p] = cy; break; }
		}
	}
	if (ai->landX[p] < 0) return 1;
	for (slot = 0; slot < AI_FERRIES; slot++) {
		int bi = ai->ferry[p][slot].unit - 1, cargo, boarding = 0, moving;
		Unit *bu;
		if (bi < 0) continue;
		bu = &s->unit[bi]; cargo = cargoOf(bu); moving = bu->npath || bu->nx >= 0;
		for (i = 0; i < s->nUnit; i++) boarding += s->unit[i].owner == p && s->unit[i].state == UNIT_ALIVE && s->unit[i].job == JOB_BOARD && s->unit[i].aboard == bi + 1;
		switch (ai->ferry[p][slot].state) {
		case FERRY_HOME:
			if (moving) break;
			if (abs(bu->sx - ai->ferry[p][slot].hx) > 2 || abs(bu->sy - ai->ferry[p][slot].hy) > 2) { simUnitMove(s, bi, ai->ferry[p][slot].hx, ai->ferry[p][slot].hy); break; }
			for (i = 0; i < s->nUnit && cargo + boarding < SIM_CARGO; i++) {
				const Unit *u = &s->unit[i];
				if (u->owner != p || !fighter(s, u) || !idle(u) || ai->wave[i] || regionAt(ai, s, u->sx, u->sy) != homeR) continue;
				if (simOrderBoard(s, p, i, bi) == 0) boarding++;
			}
			if (cargo == SIM_CARGO || (cargo >= 2 && !boarding)) { simUnitMove(s, bi, ai->landX[p], ai->landY[p] + (slot ? (slot & 1 ? 1 : -1) : 0)); ai->ferry[p][slot].state = FERRY_OVER; }
			break;
		case FERRY_OVER:
			if (moving) break;
			if (abs(bu->sx - ai->landX[p]) > 3 || abs(bu->sy - ai->landY[p]) > 3) { simUnitMove(s, bi, ai->landX[p], ai->landY[p]); break; }
			for (k = 0; k < SIM_CARGO; k++) if (bu->cargo[k] && bu->cargo[k] - 1 < ai->capUnit) ai->wave[bu->cargo[k] - 1] = 1;   /* out as a wave */
			simOrderUnload(s, p, bi);
			ai->ferried[p] += cargo - cargoOf(bu);
			if (!cargoOf(bu)) { ai->ferry[p][slot].state = FERRY_BACK; simUnitMove(s, bi, ai->ferry[p][slot].hx, ai->ferry[p][slot].hy); }
			break;
		case FERRY_BACK:
			if (!moving) ai->ferry[p][slot].state = FERRY_HOME;
			break;
		}
	}
	return 1;
}

/* An attack drone when it can make one and is rich: beside the worker, then off at the nearest
 * enemy building or unit within its 48 squares (ours). */
static void drone(Ai *ai, Sim *s, int p, int hx, int hy, int reserve)
{
	int i, b, ex, ey, e, has = 0;
	for (i = 0; i < s->nUnit && !has; i++) has = s->unit[i].owner == p && s->unit[i].state == UNIT_ALIVE && s->unit[i].type == SIM_DRONE;
	if (!has && (s->resources[p] < reserve + 6000 || !(s->discovered[p] >> (ai->race[p] == 0 ? 17 : 15) & 1))) return;   /* nothing to send or make */
	if ((e = enemyOn(ai, s, p, 0, hx, hy, &b, &ex, &ey)) < 0) return;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (u->owner != p || u->state != UNIT_ALIVE) continue;
		if (u->type == SIM_DRONE) {                         /* one on the ground: off with it */
			int far = abs(ex - u->sx) > abs(ey - u->sy) ? abs(ex - u->sx) : abs(ey - u->sy);
			if (far > 48) continue;
			if (simUnitLaunch(s, i, ex, ey) == 0) ai->drones[p]++;
			return;
		}
	}
	if (s->resources[p] < reserve + 6000) return;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int x, y;
		if (u->owner != p || !idle(u) || s->stats[u->type].group != 3 || simVehicleCheck(s, i, 6)) continue;
		if ((abs(ex - u->sx) > abs(ey - u->sy) ? abs(ex - u->sx) : abs(ey - u->sy)) > 44) continue;
		for (y = u->sy - 2; y <= u->sy + 2; y++)
			for (x = u->sx - 2; x <= u->sx + 2; x++)
				if ((x != u->sx || y != u->sy) && simCanPlaceVehicle(s, 6, x, y) && simOrderVehicle(s, p, i, 6, x, y) == 0) return;
	}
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
		else if (regionAt(ai, s, u->sx, u->sy) != regionAt(ai, s, hx, hy)) {   /* landed over the water: on to whoever is on that land, or hold */
			int b, ex, ey, e = enemyOn(ai, s, p, regionAt(ai, s, u->sx, u->sy), u->sx, u->sy, &b, &ex, &ey);
			if (e >= 0) { if (b) simUnitAttackBuilding(s, i, e); else simUnitAttack(s, i, e); }
		}
		else { ai->wave[i] = 0; simUnitMove(s, i, hx, hy); }
	}
	/* a new wave */
	if (!waveSize[ai->stance[p]]) return;
	if (cross(ai, s, p, hx, hy)) return;                   /* nobody to walk to: by barge */
	if (s->tick - ai->lastWave[p] < WAVE_GAP) return;
	for (i = 0; i < s->nUnit; i++) n += s->unit[i].owner == p && fighter(s, &s->unit[i]) && idle(&s->unit[i]) && !ai->wave[i];
	if (n < waveSize[ai->stance[p]] || (target = enemyNear(s, p, hx, hy, 1000, 0)) < 0) return;
	for (i = 0; i < s->nUnit; i++)
		if (s->unit[i].owner == p && fighter(s, &s->unit[i]) && idle(&s->unit[i])) { simUnitAttack(s, i, target); ai->wave[i] = 1; }
	ai->lastWave[p] = s->tick; ai->waves[p]++;
}

void aiStep(Ai *ai, Sim *s)
{
	int p;
	if (s->world->game == 2) { ai2Step(ai, s); return; }
	for (p = 1; p <= 8; p++) {
		int hx, hy, at, reserve, wantAdv = 0;
		if (ai->on[p] && ai1On(p)) { ai1Step(ai, s, p); continue; }
		if (!ai->on[p] || (s->tick + (uint32_t)p * 3) % THINK) continue;   /* players think in turn */
		if (!(at = home(s, p, &hx, &hy))) continue;
		kept = ai->keep[p] > 0 && ai->keep[p] <= s->nUnit ? &s->unit[ai->keep[p] - 1] : NULL;
		reserve = buildNext(ai, s, p, hx, hy, &wantAdv);
		if (reserve) reserve = reserve > RESERVE ? reserve : RESERVE;
		if (at == 2) gather(s, p, hx, hy);
		hire(ai, s, p, reserve);
		if (ai->needAdv[p]) { wantAdv = 1; ai->needAdv[p] = 0; }
		train(ai, s, p, reserve, wantAdv);
		research(ai, s, p);
		upgrade(ai, s, p, reserve);
		repair(ai, s, p, hx, hy, reserve);
		cast(ai, s, p, reserve);
		aiRegions(ai, s);
		if (waveSize[ai->stance[p]]) drone(ai, s, p, hx, hy, reserve);
		fight(ai, s, p, hx, hy);
	}
}
