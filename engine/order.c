/* Orders as commands: applying one, and its bytes (order.h). The chains are main.c's own, moved
 * here so that they decide on the state every machine shares. */
#include <stdlib.h>
#include <string.h>
#include "order.h"
#include "world.h"

/* The building of another player covering square (sx, sy), or -1 (a wall too: another's, or
 * with anyWall anyone's but the player's own). */
static int enemyBuildingAt(const Sim *s, int player, int sx, int sy, int anyWall)
{
	const World *w = s->world;
	int i, two = w->game == 2;
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		const BuildingStats *b;
		if (t->kind == THING_WALL && (two ? t->type == WW2_BARRICADE || t->type == WW2_FENCE || t->type == WW2_ALARM : t->type == PIECE_SOLIDWALL || t->type == PIECE_OFFWALL) && !t->hidden && s->bhp[i] && t->owner != player &&
		    (anyWall || t->owner != 0) && t->x / WORLD_SQ == sx && t->y / WORLD_SQ == sy) return i;
		if (t->kind != THING_BUILDING || t->owner == player || t->owner == 0 || t->type >= SIM_BUILDING_TYPES || !s->bhp[i]) continue;
		b = &s->bstats[t->type];
		if (sx >= t->x / WORLD_SQ && sy >= t->y / WORLD_SQ && sx < t->x / WORLD_SQ + b->w && sy < t->y / WORLD_SQ + b->h) return i;
	}
	return -1;
}

static int mineAt(Sim *s, int player, int sx, int sy)      /* the selected workers mine that source; 1 if any did */
{
	int i, n = 0;
	for (i = 0; i < s->nUnit; i++)
		if (s->unit[i].selected && simOrderMine(s, player, i, sx, sy) == 0) n++;
	return n > 0;
}

/* The building covering the square that the selected workers may repair (an own damaged one, or
 * a ruin), ordering them to; 1 if there was one. */
static int repairAt(Sim *s, int player, int sx, int sy, int ruinsOnly)
{
	const World *w = s->world;
	int i, k, any = 0;
	for (k = 0; k < w->nThing; k++) {
		const Thing *t = &w->thing[k];
		const BuildingStats *b;
		if (t->kind != THING_BUILDING || t->type >= 24 || (ruinsOnly && !simRuin(s, k))) continue;
		b = &s->bstats[t->type];
		if (sx < t->x / WORLD_SQ || sy < t->y / WORLD_SQ || sx >= t->x / WORLD_SQ + b->w || sy >= t->y / WORLD_SQ + b->h) continue;
		for (i = 0; i < s->nUnit; i++)
			if (s->unit[i].selected && simOrderRepair(s, player, i, k) == 0) any = 1;
		return any;
	}
	for (k = 0; k < 2 * s->nUnit && !ruinsOnly; k++) {    /* War Wind: a wreck or a damaged vehicle on that square, or (its picture is wider than its square) next to it */
		const Unit *v = &s->unit[k % s->nUnit];
		int far = k >= s->nUnit;
		if (!simIsVehicle(v->type) || (v->state != UNIT_WRECK && v->state != UNIT_ALIVE) || abs(v->sx - sx) > far || abs(v->sy - sy) > far) continue;
		for (i = 0; i < s->nUnit; i++)
			if (s->unit[i].selected && simOrderRepairVehicle(s, player, i, k % s->nUnit) == 0) any = 1;
		if (any) return 1;
	}
	return 0;
}

static int butaniumAt(Sim *s, int player, int sx, int sy)  /* War Wind II: the selected Workbots go to work at that butanium; 1 if any did */
{
	int i, n = 0;
	for (i = 0; i < s->nUnit; i++)
		if (s->unit[i].selected && s->unit[i].type == 83 && simOrderButanium2(s, player, i, sx, sy) == 0) n++;
	return n > 0;
}

static int firstSelected(const Sim *s, int player)
{
	int i;
	for (i = 0; i < s->nUnit; i++) if (s->unit[i].selected && s->unit[i].owner == player) return i;
	return -1;
}

/* The right click's chain (main.c's orderAt, from where it is the selection's business). */
static int ground(Sim *s, const Order *o, OrderOut *out)
{
	int p = o->player, sx = o->a[0], sy = o->a[1], f = o->a[2], veh = o->a[3], i;
	if (f & GROUND_CTRL) {
		int allowed = 0, had = 0;
		if (!simOrderFormation(s, p, sx, sy, -1, &allowed, &had)) { out->allowed = allowed; out->had = had; out->any = 1; return 0; }
	}
	if (veh >= 0 && veh < s->nUnit) {                       /* an own vehicle: the selected units get in */
		int any = 0;
		for (i = 0; i < s->nUnit; i++) if (s->unit[i].selected && simOrderBoard(s, p, i, veh) == 0) any = 1;
		if (any) return 0;
	}
	if ((f & GROUND_TWO) && butaniumAt(s, p, sx, sy)) return 0;
	if (f & GROUND_EXPLORED) {
		int t = enemyBuildingAt(s, p, sx, sy, 0), k, best = -1, bd = 1 << 30;
		if (t >= 0) { simOrderAttackBuilding(s, p, t); return 0; }
		if ((k = simItemAt(s, sx, sy)) >= 0) {              /* a thing: the nearest selected unit with a free slot walks over and picks it up */
			for (i = 0; i < s->nUnit; i++) {
				const Unit *u = &s->unit[i];
				int d = abs(u->sx - sx) + abs(u->sy - sy);
				if (u->selected && u->owner == p && simFreeSlots(s, u) > 0 && d < bd) { bd = d; best = i; }
			}
			if (best >= 0 && simOrderTake(s, p, best, k) == 0) return 0;
		}
	}
	if ((f & GROUND_SOURCE) && mineAt(s, p, o->a[4], o->a[5])) return 0;
	if (repairAt(s, p, sx, sy, 1)) return 0;               /* a ruin: workers repair it, taking it over */
	{
		int site = simSiteAt(s, p, sx, sy);                 /* an own unfinished building: the first selected worker carries on building it */
		if (site >= 0)
			for (i = 0; i < s->nUnit; i++)
				if (s->unit[i].selected && s->unit[i].owner == p && simOrderResume(s, p, i, site) == 0) return 0;
	}
	if (simOrderEnter(s, p, sx, sy)) return 0;            /* an own building: in */
	simOrderMove(s, p, sx, sy);
	return 0;
}

static int each(Sim *s, const Order *o)
{
	int i, p = o->player, x = o->a[1], y = o->a[2];
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (!u->selected) continue;
		switch (o->a[0]) {
		case EACH_UNLOAD: simOrderUnload(s, p, i); break;
		case EACH_DROP: simOrderDrop(s, p, i); break;
		case EACH_STEAL: simOrderSteal(s, p, i); break;
		case EACH_RETURN: case EACH_STORE2: simOrderReturn(s, p, i); break;
		case EACH_BERSERK2: simOrderBerserk2(s, p, i); break;
		case EACH_UNMORPH2: simOrderUnmorph2(s, p, i); break;
		case EACH_FLY2: simOrderFly2(s, p, i); break;
		case EACH_LAND2: simOrderLand2(s, p, i); break;
		case EACH_UNLOAD2: simOrderUnload2(s, p, i, x, y); break;
		case EACH_REPAIR2: simOrderRepair2(s, p, i, x, y); break;
		case EACH_BURROW2: simOrderBurrow2(s, p, i, x, y); break;
		case EACH_EXPLORE2: if (x != u->sx || y != u->sy) simOrderExplore2(s, p, i, simDir8(x - u->sx, y - u->sy)); break;
		case EACH_TAME2: if (x >= 0 && x < s->nUnit) simOrderTame2(s, p, i, x); break;
		case EACH_PACIFY2: if (x >= 0 && x < s->nUnit) simOrderPacify2(s, p, i, x); break;
		}
	}
	return 0;
}

static int unitOrder(Sim *s, const Order *o)
{
	int p = o->player, u = o->a[1];
	const int32_t *a = o->a;
	if (o->a[0] != UNIT_RESEARCH2 && o->a[0] != UNIT_GREATER2 && (u < 0 || u >= s->nUnit)) return -1;
	switch (a[0]) {
	case UNIT_TREAT: return simOrderTreat(s, p, u);
	case UNIT_UPGRADE: return simOrderUpgrade(s, p, u, a[2]);
	case UNIT_LEARN: return simOrderLearn(s, p, u, a[2]);
	case UNIT_CAST: return simOrderCast(s, p, u, a[2], a[3], a[4], a[5]);
	case UNIT_RESEARCH: return simOrderResearch(s, p, u);
	case UNIT_TRAIN: return simOrderTrain(s, p, u, a[2]);
	case UNIT_HIRE: return simHire(s, p, u);
	case UNIT_SENDAWAY: return simSendAway(s, p, u);
	case UNIT_BATTLECRY: return simBattleCry(s, p, u);
	case UNIT_INFLUENCE: return simOrderInfluence(s, p, u);
	case UNIT_INFLUENCE2: return simOrderInfluence2(s, p, u);
	case UNIT_NOTE2: simNoteRead2(s, u); return 0;
	case UNIT_USE2: return simOrderUse2(s, p, u, a[2], a[3], a[4]);
	case UNIT_CAST2: return simOrderCast2(s, p, u, a[2], a[3], a[4]);
	case UNIT_MAKE2: return simOrderMake2(s, p, u, a[2], a[3], a[4]);
	case UNIT_LAY2: return simOrderLay2(s, p, u, a[2], a[3], a[4]);
	case UNIT_LAYLINE2: return simOrderLayLine2(s, p, u, a[2], a[3], a[4], a[5], a[6]);
	case UNIT_RESEARCH2: return simOrderResearch2(s, p, u, a[2]);
	case UNIT_GREATER2: return simOrderGreater2(s, p, u);
	case UNIT_EXTEND2: return simOrderExtend2(s, p, u);
	case UNIT_MOUNT2: return a[2] >= 0 && a[2] < s->nUnit ? simOrderMount2(s, p, u, a[2]) : -1;
	case UNIT_HIRE2: return a[2] >= 0 && a[2] < s->nUnit ? simOrderHire2(s, p, u, a[2]) : -1;
	case UNIT_BUY2: return simOrderBuy2(s, p, u, a[2]);
	case UNIT_BUILD: return simOrderBuild(s, p, u, a[2], a[3], a[4]);
	case UNIT_LAY: return simOrderLay(s, p, u, a[2], a[3], a[4]);
	case UNIT_VEHICLE: return simOrderVehicle(s, p, u, a[2], a[3], a[4]);
	}
	return -1;
}

static int test(Sim *s, const Order *o)               /* the bots' shortcuts (bot.h), on the first selected unit */
{
	const World *w = s->world;
	int p = o->player, f = firstSelected(s, p), k;
	long v = o->a[1];
	switch (o->a[0]) {
	case TEST_RES: s->resources[p] = v; return 0;
	case TEST_INF: s->influence[p] = v < 0 ? 0 : v > INFLUENCE_MAX ? INFLUENCE_MAX : v; return 0;
	case TEST_QUICK: s->quickWork = v != 0; return 0;
	case TEST_INN: s->innFast = v != 0; return 0;
	case TEST_DISC: s->discovered[p] = 0x3ffff; return 0;
	case TEST_BUT: s->butanium[p] = v; return 0;
	case TEST_GIVE: return f < 0 || simGiveItem2(s, f, (int)v, 3) < 0 ? -1 : 0;
	case TEST_UNIT: {                                   /* another of the first selected unit's type at x + 256 y; + 65536 (1 + a type): of that type; + 16777216: nobody's */
		int ty = (int)(v >> 16 & 255);
		if (f < 0 && !ty) return -1;
		return simAddUnit(s, ty ? ty - 1 : s->unit[f].type, v >> 24 & 1 ? 0 : p, (int)(v & 255), (int)(v >> 8 & 255)) < 0 ? -1 : 0;
	}
	case TEST_MAGIC: if (f >= 0 && v >= 0 && v <= 6) { s->unit[f].magic = (uint8_t)v; s->unit[f].mana = s->stats[s->unit[f].type].mana; } return 0;
	case TEST_HP: if (f >= 0 && v > 0) s->unit[f].hp = (uint16_t)v; return 0;
	case TEST_HARM: if (f >= 0) simHurtUnit(s, f, (int)v); return 0;
	case TEST_HURT:
		for (k = 0; k < w->nThing; k++) if (w->thing[k].kind == THING_BUILDING && w->thing[k].owner == p && s->bhp[k] > v) s->bhp[k] = (uint16_t)(s->bhp[k] - v);
		return 0;
	}
	return -1;
}

static int run(Sim *s, const Order *o, OrderOut *out)
{
	int p = o->player, i, r = 0;
	switch (o->op) {
	case ORD_MOVE: simOrderMove(s, p, o->a[0], o->a[1]); return 0;
	case ORD_HANDOVER:                                   /* the sim's half; the caller starts the computer player on it (aiTakeOver) */
		if (p || o->a[0] < 1 || o->a[0] > 8) return -1;
		s->humans &= (uint16_t)~(1u << o->a[0]);
		if (s->human == o->a[0]) for (s->human = 0, i = 8; i >= 1 && !s->human; i--) if (s->humans >> i & 1) s->human = i;
		return 0;
	case ORD_ATTACK: if (o->a[0] >= 0 && o->a[0] < s->nUnit) simOrderAttack(s, p, o->a[0]); return 0;
	case ORD_ATTACK_CLOSE: if (o->a[0] >= 0 && o->a[0] < s->nUnit) simOrderAttackClose(s, p, o->a[0]); return 0;
	case ORD_ATTACK_BUILDING: if (o->a[0] >= 0 && o->a[0] < s->world->nThing) simOrderAttackBuilding(s, p, o->a[0]); return 0;
	case ORD_STOP: simOrderStop(s, p); return 0;
	case ORD_WAY: {
		int16_t pts[4][2]; int n = o->a[0] < 1 ? 1 : o->a[0] > 4 ? 4 : o->a[0];
		for (i = 0; i < n; i++) { pts[i][0] = (int16_t)(o->a[1 + i] & 0xffff); pts[i][1] = (int16_t)(o->a[1 + i] >> 16); }
		return simOrderWay(s, p, (const int16_t (*)[2])pts, n, o->a[5]);
	}
	case ORD_FORMATION: {
		int allowed = 0, had = 0;
		r = simOrderFormation(s, p, o->a[0], o->a[1], o->a[2], &allowed, &had);
		out->allowed = allowed; out->had = had; out->any = !r;
		return r;
	}
	case ORD_GROUND: return ground(s, o, out);
	case ORD_WORK:
		if ((o->a[2] & GROUND_TWO) && butaniumAt(s, p, o->a[0], o->a[1])) return 0;
		if (o->a[2] & GROUND_SOURCE) mineAt(s, p, o->a[4], o->a[5]);
		return 0;
	case ORD_REPAIR_AT: out->any = repairAt(s, p, o->a[0], o->a[1], o->a[2]); return 0;
	case ORD_STANCE2: simOrderStance2(s, p, o->a[0]); return 0;
	case ORD_EACH: return each(s, o);
	case ORD_HIRE_TAKE2: {                              /* one answer for all: SIM_CANNOT only when nobody could (main.c's command2) */
		int any = 0;
		for (i = 0; i < s->nUnit; i++)
			if (s->unit[i].selected) { int q = o->a[0] ? simOrderTake2(s, p, i) : simHireDirect2(s, p, i); if (!q) any = 1; else if (!r || q != SIM_CANNOT) r = q; }
		return any && r == SIM_CANNOT ? 0 : r;
	}
	case ORD_UNIT: return unitOrder(s, o);
	case ORD_SETOFF2: {                                 /* 0x472e60: one's own Remote Mine goes off, else one's own control bridge moves */
		int m = simSetAt2(s, o->a[0], o->a[1]);
		if (m >= 0 && !simDetonate2(s, p, m)) return 0;
		if ((m = simBridgeAt2(s, o->a[0], o->a[1])) >= 0 && !simToggleBridge2(s, p, m)) return 0;
		return -1;
	}
	case ORD_RECRUIT_PLAN: simSetRecruitPlan(s, p, o->a[0]); return 0;
	case ORD_CHEAT:
		switch (o->a[0]) {
		case CHEAT_RESOURCES: s->resources[p] += 5000; s->gathered[p] += 5000; return 0;
		case CHEAT_INFLUENCE: s->influence[p] = 5000; return 0;
		case CHEAT_QUICK: return s->quickWork = !s->quickWork;
		case CHEAT_INN: return s->innFast = !s->innFast;
		}
		return -1;
	case ORD_TEST: return test(s, o);
	case ORD_HIT:
		for (i = 0; i < 9; i++) s->hitChance[i] = (uint8_t)(o->a[i / 4] >> (8 * (i % 4)));
		for (i = 0; i < 9; i++) s->hitHarm[i] = (int8_t)(uint8_t)(o->a[3 + i / 4] >> (8 * (i % 4)));
		return 0;
	}
	return -1;
}

int orderApply(Sim *s, const Order *o, int mine, OrderOut *out)
{
	int n0 = s->nUnit, i, same = 1;
	uint8_t *keep = malloc((size_t)n0 + 1), *in = calloc((size_t)n0 + 1, 1);
	OrderOut spare;
	if (!out) out = &spare;
	memset(out, 0, sizeof *out);
	if (!keep || !in) { free(keep); free(in); out->r = -1; return -1; }
	for (i = 0; i < o->n; i++) if (o->unit[i] < n0) in[o->unit[i]] = 1;
	for (i = 0; i < n0; i++) {
		keep[i] = s->unit[i].selected;
		if ((keep[i] != 0) != in[i]) same = 0;
		s->unit[i].selected = in[i];
	}
	out->r = run(s, o, out);
	if (!(mine && same)) {                                  /* put the machine's own selection back */
		for (i = 0; i < n0; i++) s->unit[i].selected = (uint8_t)(keep[i] && !(mine && in[i] && !s->unit[i].selected));
		if (!mine) for (i = n0; i < s->nUnit; i++) s->unit[i].selected = 0;
	}
	free(keep); free(in);
	return out->r;
}

static void put32(uint8_t *b, uint32_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); b[2] = (uint8_t)(v >> 16); b[3] = (uint8_t)(v >> 24); }
static uint32_t get32(const uint8_t *b) { return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }

int orderPack(const Order *o, uint8_t *b)
{
	int i, n = o->n > ORDER_UNITS ? ORDER_UNITS : o->n, len = 0;
	put32(b, o->tick); b[4] = o->player; b[5] = o->op; b[6] = o->report; b[7] = (uint8_t)n; len = 8;
	for (i = 0; i < ORDER_ARGS; i++, len += 4) put32(b + len, (uint32_t)o->a[i]);
	for (i = 0; i < n; i++, len += 2) { b[len] = (uint8_t)o->unit[i]; b[len + 1] = (uint8_t)(o->unit[i] >> 8); }
	return len;
}

int orderUnpack(Order *o, const uint8_t *b, int len)
{
	int i, n, need;
	if (len < 8 + 4 * ORDER_ARGS) return -1;
	n = b[7]; need = 8 + 4 * ORDER_ARGS + 2 * n;
	if (len < need || b[5] >= ORD_KINDS) return -1;
	memset(o, 0, sizeof *o);
	o->tick = get32(b); o->player = b[4]; o->op = b[5]; o->report = b[6]; o->n = (uint16_t)n;
	for (i = 0; i < ORDER_ARGS; i++) o->a[i] = (int32_t)get32(b + 8 + 4 * i);
	for (i = 0; i < n; i++) o->unit[i] = (uint16_t)(b[8 + 4 * ORDER_ARGS + 2 * i] | b[9 + 4 * ORDER_ARGS + 2 * i] << 8);
	return need;
}

uint32_t orderSum(const Sim *s)
{
	uint32_t h = 2166136261u; int i, k;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		uint32_t v[8] = { (uint32_t)u->x, (uint32_t)u->y, (uint32_t)u->hp, u->state, u->type, u->owner, (uint32_t)u->target, (uint32_t)u->npath };
		for (k = 0; k < 8; k++) h = (h ^ v[k]) * 16777619u;
	}
	for (k = 0; k <= 8; k++) {
		uint32_t v[6] = { (uint32_t)s->resources[k], (uint32_t)s->influence[k], (uint32_t)s->supplies[k], (uint32_t)s->butanium[k], s->discovered[k], s->hitChance[k] };
		for (i = 0; i < 6; i++) h = (h ^ v[i]) * 16777619u;
	}
	for (k = 0; k < s->world->nThing; k++) h = (h ^ (uint32_t)s->bhp[k] ^ (uint32_t)s->world->thing[k].owner << 16) * 16777619u;
	h = (h ^ (uint32_t)s->quickWork ^ (uint32_t)s->innFast << 1 ^ (uint32_t)s->world->nThing << 2) * 16777619u;
	h = (h ^ (uint32_t)s->rng) * 16777619u;
	h = (h ^ s->tick) * 16777619u;
	return h;
}
