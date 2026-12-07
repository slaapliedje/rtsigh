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
	int k, n = 0;
	for (k = 0; k < HALL_SLOTS; k++)
		if (h->used[k] && h->chosen[k]) { out[n] = h->hero[k]; if (slot) slot[n] = (uint8_t)k; n++; }
	return n;
}
