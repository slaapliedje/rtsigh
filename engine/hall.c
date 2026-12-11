/* The Hall of Heroes (hall.h). */
#include <string.h>
#include "hall.h"
#include "ww1exe.h"

void hallInit(Hall *h, const char *exe)
{
	memset(h, 0, sizeof *h);
	h->sel = -1;
	if (ww1ExeHeroLimits(exe, h->limit)) memset(h->limit, 0, sizeof h->limit);
}

void hallAfterWin(Hall *h, const Sim *s, int owner)
{
	int i, k;
	uint8_t back[HALL_SLOTS] = { 0 };
	for (i = 0; i < s->nUnit; i++) {                    /* those brought in come back as they are now, if they lived */
		const Unit *u = &s->unit[i];
		if (!u->hall || u->hall > HALL_SLOTS || u->owner != owner || !simAlive(u)) continue;
		simHeroOf(s, i, &h->hero[u->hall - 1]);
		back[u->hall - 1] = 1;
	}
	for (k = 0; k < HALL_SLOTS; k++) {
		if (h->chosen[k] && !back[k]) h->used[k] = 0;   /* fell in the mission */
		h->chosen[k] = 0;
	}
	h->sel = -1; h->ncand = 0; h->cur = 0;
	for (i = 0; i < s->nUnit && h->ncand < HALL_CANDIDATES; i++) {
		const Unit *u = &s->unit[i];
		int full;
		if (u->hall || !simHallMay(s, owner, i)) continue;
		simHeroOf(s, i, &h->cand[h->ncand]);
		full = s->stats[u->type].hp ? s->stats[u->type].hp : 1;
		h->candHp[h->ncand] = (uint8_t)(u->hp * 104 / full);
		h->ncand++;
	}
}

int hallAdd(Hall *h)
{
	int k = h->sel, j;
	if (h->cur < 0 || h->cur >= h->ncand) return -1;
	if (k < 0) for (k = 0; k < HALL_SLOTS && h->used[k]; k++) ;
	if (k >= HALL_SLOTS) return -1;                     /* full, and no slot picked */
	if (h->used[k]) {                                   /* a picked slot in use: the two change places (WW.EXE) */
		SimHero t = h->hero[k];
		h->hero[k] = h->cand[h->cur]; h->cand[h->cur] = t; h->candHp[h->cur] = 104;
	} else {
		h->hero[k] = h->cand[h->cur]; h->used[k] = 1;
		for (j = h->cur; j + 1 < h->ncand; j++) { h->cand[j] = h->cand[j + 1]; h->candHp[j] = h->candHp[j + 1]; }
		h->ncand--;
		if (h->cur >= h->ncand) h->cur = 0;
	}
	h->chosen[k] = 0; h->sel = -1;
	return 0;
}

void hallNext(Hall *h, int step)
{
	if (h->ncand <= 0) return;
	h->cur = (h->cur + step + h->ncand) % h->ncand;
}

int hallCount(const Hall *h)
{
	int k, n = 0;
	for (k = 0; k < HALL_SLOTS; k++) n += h->used[k];
	return n;
}

int hallChoose(Hall *h, int k, int limit)
{
	int n = 0, j;
	if (k < 0 || k >= HALL_SLOTS || !h->used[k]) return -1;
	if (h->chosen[k]) { h->chosen[k] = 0; return 0; }
	for (j = 0; j < HALL_SLOTS; j++) n += h->chosen[j];
	if (n >= limit) return -1;
	h->chosen[k] = 1;
	return 0;
}

int hallChosen(const Hall *h, SimHero *out, uint8_t *slot)
{
	int k, v, n = 0;
	for (v = 1; v <= 255; v++)                          /* by chosen: in War Wind II the place it was put in, 1-8 (else all 1, in slot order) */
		for (k = 0; k < HALL_SLOTS; k++)
			if (h->used[k] && h->chosen[k] == v) { out[n] = h->hero[k]; if (slot) slot[n] = (uint8_t)k; n++; }
	return n;
}

/* ---- War Wind II ---- */

void hallInit2(Hall *h)
{
	memset(h, 0, sizeof *h);
	h->sel = -1;
}

void hallAfterWin2(Hall *h, const Sim *s, int owner, int side)
{
	int i, k, n, first = simLeaderFirst2(side, &n), l = simLeader2(s, owner);
	for (i = 0; first && i < s->nUnit; i++) {            /* 0x45afe0: every living leader of the side's, whole */
		const Unit *u = &s->unit[i];
		if (u->owner != owner || !simAlive(u) || u->type < first || u->type >= first + n) continue;
		simHeroOf(s, i, &h->lead[u->type - first]); h->leadHas[u->type - first] = 1;
	}
	if (l >= 0 && first && s->unit[l].type >= first && s->unit[l].type < first + n) h->leadType = s->unit[l].type;
	for (k = 0; k < HALL_SLOTS; k++)                    /* those taken along left their slots (0x45b470); the living are among the units below */
		if (h->chosen[k]) { h->used[k] = 0; h->chosen[k] = 0; }
	h->sel = -1; h->ncand = 0; h->cur = 0;
	for (i = 0; i < s->nUnit && h->ncand < HALL_CANDIDATES; i++) {
		const Unit *u = &s->unit[i];
		int full;
		if (!simHallMay(s, owner, i)) continue;
		simHeroOf(s, i, &h->cand[h->ncand]);
		full = s->stats[u->type].hp ? s->stats[u->type].hp : 1;
		h->candHp[h->ncand] = (uint8_t)(u->hp * 104 / full);
		h->ncand++;
	}
}

void hallLeaders2(Hall *h, const Sim *s, int owner, int side)
{
	const World *w = s->world;
	int i, k, n, first = simLeaderFirst2(side, &n), keep[4] = { 1, 1, 1, 1 }, count = n;
	h->nLead = 0;
	if (!first) return;
	for (i = 0; w->startX >= 0 && i < s->nUnit; i++) {   /* one of them stands on the start marker: it leads, and nobody is asked */
		const Unit *u = &s->unit[i];
		if (u->owner != owner || u->type < first || u->type >= first + n || !simOnStart2(s, i)) continue;
		h->leadChoice[0] = u->type; h->nLead = 1; h->leadType = u->type;
		return;
	}
	for (i = 0; i < s->nUnit; i++) {                    /* else any the map does not already hold for the player; the game stops taking them off the list at four, so the side with four leaders keeps all */
		const Unit *u = &s->unit[i];
		if (u->owner == owner && simAlive(u) && u->type >= first && u->type < first + n && count < 4) { count--; keep[u->type - first] = 0; }
	}
	for (k = 0; k < n; k++) if (keep[k]) h->leadChoice[h->nLead++] = (uint8_t)(first + k);
	for (k = 0; k < h->nLead && h->leadChoice[k] != h->leadType; k++) ;
	if (k == h->nLead) h->leadType = h->nLead ? h->leadChoice[0] : (uint8_t)first;   /* the one who led last, where the map lets it (ours: the game has the player pick each time) */
}

/* ---- War Wind II's screen between maps (WARWIND2.EXE 0x45b470, 0x45ee10) ----
 * A unit put in one of the next map's places leaves its Hall slot there (the slot shows empty):
 * here it keeps the slot, marked chosen = place + 1. */

int hallPlaceOf2(const Hall *h, int place)
{
	int k;
	for (k = 0; k < HALL_SLOTS; k++) if (h->used[k] && h->chosen[k] == place + 1) return k;
	return -1;
}

int hallPut2(Hall *h, int slot)
{
	int j;
	if (slot < 0 || slot >= HALL_SLOTS || h->cur < 0 || h->cur >= h->ncand || (h->used[slot] && h->chosen[slot])) return -1;
	h->hero[slot] = h->cand[h->cur]; h->used[slot] = 1; h->chosen[slot] = 0;   /* one there before is lost (the game asks first) */
	for (j = h->cur; j + 1 < h->ncand; j++) { h->cand[j] = h->cand[j + 1]; h->candHp[j] = h->candHp[j + 1]; }
	h->ncand--;
	if (h->cur >= h->ncand) h->cur = 0;
	return 0;
}

int hallToPlace2(Hall *h, int slot, int place, int places)
{
	if (slot < 0 || slot >= HALL_SLOTS || !h->used[slot] || h->chosen[slot] || place < 0 || place >= places || place >= HALL_SLOTS || hallPlaceOf2(h, place) >= 0) return -1;
	h->chosen[slot] = (uint8_t)(place + 1);
	return 0;
}

int hallFromPlace2(Hall *h, int place, int slot)
{
	int j = hallPlaceOf2(h, place);
	if (j < 0 || slot < 0 || slot >= HALL_SLOTS) return -1;
	if (slot == j) { h->chosen[j] = 0; return 0; }
	if (h->used[slot] && !h->chosen[slot]) return -1;   /* a unit is in it */
	if (h->used[slot]) {                                /* its own unit is out in another place: the two records change slots */
		SimHero t = h->hero[slot]; uint8_t c = h->chosen[slot];
		h->hero[slot] = h->hero[j]; h->hero[j] = t; h->chosen[j] = c;
	} else { h->hero[slot] = h->hero[j]; h->used[slot] = 1; h->used[j] = 0; memset(&h->hero[j], 0, sizeof h->hero[j]); }
	h->chosen[slot] = 0;
	return 0;
}
