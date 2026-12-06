#include "victory.h"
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

int victoryStep(Victory *v, const Sim *s, int human)
{
	int p, left = 0;
	if (v->state != GAME_ON) return v->state;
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
