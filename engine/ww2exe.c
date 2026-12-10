#include "ww2exe.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* The GOG build: .data is at 0x4b3000 in memory and 0xb1600 in the file. */
#define FILE_OF(va) ((long)((va) - 0x4b3000u + 0xb1600u))
#define UNITS      0x4bc4d0u               /* 104 records of 184 bytes: 46 int32 (the game's code reads 0x4bc4d0 + 184 x type) */
#define UNIT_SIZE  184
#define BUILDINGS  0x4ca5c0u               /* 45 records of 110 bytes */
#define BUILDING_SIZE 110

static int32_t i32(const uint8_t *p) { return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24); }
static int u16(const uint8_t *p) { return p[0] | p[1] << 8; }

int ww2ExeFind(const char *dir, char *path, size_t n)
{
	static const char *const name[] = { "WARWIND2.EXE", "warwind2.exe", "WarWind2.exe" };
	int i; FILE *f;
	for (i = 0; i < 3; i++) {
		snprintf(path, n, "%s/%s", dir, name[i]);
		if ((f = fopen(path, "rb"))) { fclose(f); return 0; }
	}
	return -1;
}

static int readAt(const char *exe, uint32_t va, uint8_t *buf, size_t n)
{
	FILE *f = fopen(exe, "rb");
	int ok;
	if (!f) return -1;
	ok = !fseek(f, FILE_OF(va), SEEK_SET) && fread(buf, 1, n, f) == n;
	fclose(f);
	return ok ? 0 : -1;
}

int ww2ExeUnits(const char *exe, Ww2Unit out[WW2_UNIT_TYPES])
{
	static uint8_t buf[WW2_UNIT_TYPES * UNIT_SIZE];
	int t, k;
	if (readAt(exe, UNITS, buf, sizeof buf)) return -1;
	for (t = 0; t < WW2_UNIT_TYPES; t++) {
		const uint8_t *r = buf + t * UNIT_SIZE;
		Ww2Unit *u = &out[t];
		u->cls = i32(r + 0); u->hp = i32(r + 4); u->move = i32(r + 8); u->speed = i32(r + 12);
		u->closeMin = i32(r + 16); u->closeMax = i32(r + 20); u->closeShots = i32(r + 24);
		u->farMin = i32(r + 28); u->farMax = i32(r + 32); u->farShots = i32(r + 36);
		u->fireDelay = i32(r + 40); u->reaction = i32(r + 44); u->aim = i32(r + 48);
		u->range = i32(r + 52); u->rangeMin = i32(r + 56); u->stealth = i32(r + 60); u->sight = i32(r + 64);
		u->armour = i32(r + 68); u->mana = i32(r + 72); u->price = i32(r + 76); u->supplies = i32(r + 80); u->butanium = i32(r + 84);
		u->eats = i32(r + 112); u->burns = i32(r + 116);
		u->from = i32(r + 96); u->special = (unsigned)i32(r + 100); u->trainer = (unsigned)i32(r + 104); u->carry = i32(r + 108); u->attack = i32(r + 120); u->stance = r[180] & 3;
		for (k = 0; k < WW2_SKILLS; k++) u->skill[k] = i32(r + 124 + 4 * k);
		u->size = i32(r + 172); u->flags = (unsigned)i32(r + 180);
		if ((u->cls != 1 && u->cls != 2) || u->hp < 1 || u->hp > 2000 || u->speed < 0 || u->speed > 9 || u->sight < 0 || u->sight > 40 ||
		    u->price < 0 || u->price > 20000 || u->size < 1 || u->size > 2 || u->closeMax < 0 || u->closeMax > 255 || u->farMax < 0 || u->farMax > 255) return -2;
	}
	return 0;
}

int ww2ExeBuildings(const char *exe, Ww2Building out[WW2_BUILDING_TYPES])
{
	static uint8_t buf[WW2_BUILDING_TYPES * BUILDING_SIZE];
	uint8_t times[11 * 4], res[WW2_BUILDING_TYPES * 4];
	int t;
	if (readAt(exe, BUILDINGS, buf, sizeof buf) || readAt(exe, 0x4c609cu, times, sizeof times) || readAt(exe, 0x4cb920u, res, sizeof res)) return -1;
	for (t = 0; t < WW2_BUILDING_TYPES; t++) {
		const uint8_t *r = buf + t * BUILDING_SIZE;
		Ww2Building *b = &out[t];
		b->need[0] = i32(r); b->need[1] = i32(r + 4); b->kind = i32(r + 8); b->hp = i32(r + 12);
		b->doorX = u16(r + 16); b->doorY = u16(r + 18); b->h = u16(r + 20); b->w = i32(r + 24);
		b->price = i32(r + 32); b->supplies = i32(r + 36); b->butanium = i32(r + 40);
		b->time = i32(r + 48) >= 0 && i32(r + 48) <= 10 ? i32(times + 4 * i32(r + 48)) : 0;
		b->research = (unsigned)i32(res + 4 * t);
		b->store = r[69] != 0; b->offers = (unsigned)i32(r + 74);
		b->upgrade = i32(r + 78); b->trains[0] = i32(r + 82); b->trains[1] = i32(r + 86); b->trains[2] = i32(r + 90);
		if (b->upgrade < 0 || b->upgrade >= WW2_BUILDING_TYPES || b->trains[0] < 0 || b->trains[0] >= WW2_UNIT_TYPES || b->trains[1] < 0 || b->trains[1] >= WW2_UNIT_TYPES || b->trains[2] < 0 || b->trains[2] >= WW2_UNIT_TYPES) return -2;
		if (b->hp < 50 || b->hp > 5000 || b->w < 1 || b->w > 12 || b->h < 1 || b->h > 12 || b->kind < 0 || b->kind > 2 || b->price < 0 || b->price > 20000) return -2;
	}
	return 0;
}

int ww2ExeBuildingArt(const char *exe, unsigned art[4])
{
	uint8_t b[16]; int k;
	if (readAt(exe, 0x4c5f78u, b, sizeof b)) return -1;
	for (k = 0; k < 4; k++) { if (((uint32_t)i32(b + 4 * k) & 0xffff0000u) != 0x80010000u) return -2; art[k] = (unsigned)i32(b + 4 * k) & 0xffff; }
	return 0;
}

int ww2ExeSkillMax(const char *exe, signed char max[5][WW2_SKILLS])
{
	uint8_t b[5 * 76]; int s, k;
	if (readAt(exe, 0x4c6378u, b, sizeof b)) return -1;
	for (s = 0; s < 5; s++) for (k = 0; k < WW2_SKILLS; k++) {
		int v = i32(b + 76 * s + 4 * k);
		if (v < 0 || v > 20) return -2;
		max[s][k] = (signed char)v;
	}
	return 0;
}

int ww2ExeSpells(const char *exe, Ww2Spell out[WW2_SPELLS], unsigned char spellN[5][6], unsigned char spellFirst[5], signed char area[WW2_SPELL_AREA][2])
{
	static uint8_t b[WW2_SPELLS * 36]; uint8_t r[5 * 76], a[WW2_SPELL_AREA * 4]; int k, j;
	if (readAt(exe, 0x4c9658u, b, sizeof b) || readAt(exe, 0x4c6378u, r, sizeof r) || readAt(exe, 0x4b72a0u, a, sizeof a)) return -1;
	for (k = 0; k < WW2_SPELLS; k++) {
		const uint8_t *q = b + 36 * k;
		out[k].level = i32(q + 4); out[k].self = i32(q + 8); out[k].mana = i32(q + 12); out[k].range = i32(q + 16); out[k].time = i32(q + 20);
		if (out[k].level < 1 || out[k].level > 6 || (unsigned)out[k].self > 1 || out[k].mana < 1 || out[k].mana > 1000 || (unsigned)out[k].range > 20 || (unsigned)out[k].time > 600) return -2;
	}
	for (k = 0; k < 5; k++) {
		int n = 0;
		for (j = 0; j < 6; j++) { int v = i32(r + 76 * k + 4 * (12 + j)); if ((unsigned)v > 4) return -2; spellN[k][j] = (unsigned char)v; n += v; }
		j = i32(r + 76 * k + 72);
		if (j < 0 || j + n > WW2_SPELLS) return -2;
		spellFirst[k] = (unsigned char)j;
	}
	for (k = 0; k < WW2_SPELL_AREA; k++) {
		int x = (int16_t)(a[4 * k] | a[4 * k + 1] << 8), y = (int16_t)(a[4 * k + 2] | a[4 * k + 3] << 8);
		if (x < -5 || x > 5 || y < -5 || y > 5) return -2;
		area[k][0] = (signed char)x; area[k][1] = (signed char)y;
	}
	return 0;
}

int ww2ExeRoutes(const char *exe, short route[2][WW2_ROUTE][2])
{
	uint8_t b[2 * WW2_ROUTE * 4]; int r, k;
	if (readAt(exe, 0x4b7070u, b, sizeof b)) return -1;
	for (r = 0; r < 2; r++)
		for (k = 0; k < WW2_ROUTE; k++) {
			const uint8_t *q = b + 4 * (WW2_ROUTE * r + k);
			int x = (int16_t)(q[0] | q[1] << 8), y = (int16_t)(q[2] | q[3] << 8);
			if (x < -1 || x > 127 || y < -1 || y > 127 || (x < 0) != (y < 0)) return -2;
			route[r][k][0] = (short)x; route[r][k][1] = (short)y;
		}
	if (route[0][0][0] < 0 || route[1][0][0] < 0 || route[0][WW2_ROUTE - 1][0] >= 0 || route[1][WW2_ROUTE - 1][0] >= 0) return -2;
	return 0;
}

int ww2ExeResearchUnit(const char *exe, unsigned char type[16])
{
	uint8_t b[16 * 4]; int k;
	if (readAt(exe, 0x4c6570u, b, sizeof b)) return -1;
	for (k = 0; k < 16; k++) {
		int v = i32(b + 4 * k);
		if (v < 12 || v >= WW2_UNIT_TYPES) return -2;
		type[k] = (unsigned char)v;
	}
	return 0;
}

int ww2ExeLaid(const char *exe, Ww2Laid out[WW2_LAID])
{
	static const uint32_t rec[WW2_LAID] = { 0x4c4490u, 0x4c4460u, 0x4c4478u, 0x4c43d0u, 0x4c43e8u, 0x4c4400u, 0x4c4430u, 0x4c4448u, 0x4c4400u };
	uint8_t ask[WW2_LAID * 16], times[11 * 4], r[24]; int k;
	if (readAt(exe, 0x4c3d08u, ask, sizeof ask) || readAt(exe, 0x4c609cu, times, sizeof times)) return -1;
	for (k = 0; k < WW2_LAID; k++) {
		int t;
		if (readAt(exe, rec[k], r, sizeof r)) return -1;
		out[k].ask = i32(ask + 16 * k); out[k].price = i32(r); out[k].butanium = i32(r + 8); t = i32(r + 16);
		if (out[k].ask < 1 || out[k].ask > 5000 || out[k].price < 1 || out[k].price > 5000 || out[k].butanium < 0 || out[k].butanium > 9 || t < 0 || t > 10) return -2;
		out[k].time = i32(times + 4 * t);
	}
	return 0;
}

int ww2ExePieces(const char *exe, int wall[32], int road[16])
{
	uint8_t b[32 * 4]; int k;
	if (readAt(exe, 0x4c4500u, b, 32 * 4)) return -1;
	for (k = 0; k < 32; k++) { wall[k] = i32(b + 4 * k); if (wall[k] < -1 || wall[k] > 17 || ((k & 4) != 0) != (wall[k] >= 0)) return -2; }
	if (readAt(exe, 0x4c4580u, b, 16 * 4)) return -1;
	for (k = 0; k < 16; k++) { road[k] = i32(b + 4 * k); if (k ? road[k] < 349 || road[k] > 371 : road[k] != -1) return -2; }
	return 0;
}

int ww2ExeBuildList(const char *exe, int list[WW2_BUILD_LIST])
{
	uint8_t b[WW2_BUILD_LIST * 4]; int k;
	if (readAt(exe, 0x4c6920u, b, sizeof b)) return -1;
	for (k = 0; k < WW2_BUILD_LIST; k++) {
		list[k] = i32(b + 4 * k);
		if (list[k] < 0 || list[k] >= 71 + WW2_UNIT_TYPES) return -2;
	}
	return list[1] == 1 && list[12] == 11 ? 0 : -2;     /* the first two town centres */
}

int ww2ExeMakes(const char *exe, Ww2Make out[WW2_UNIT_TYPES])
{
	int list[WW2_BUILD_LIST], k, n = 0; uint8_t b[12];
	if ((k = ww2ExeBuildList(exe, list))) return k;
	memset(out, 0, sizeof *out * WW2_UNIT_TYPES);
	for (k = 0; k < WW2_BUILD_LIST; k++) {
		int t = list[k] - WW2_LIST_UNITS;
		if (t < 12 || t >= WW2_UNIT_TYPES) continue;
		if (readAt(exe, 0x4c3ce8u + 20u * (uint32_t)t, b, sizeof b)) return -1;
		out[t].price = i32(b); out[t].supplies = i32(b + 4); out[t].butanium = i32(b + 8);
		if (out[t].price < 100 || out[t].price > 20000 || out[t].supplies < 0 || out[t].supplies > 50 || out[t].butanium < 0 || out[t].butanium > 50) return -2;
		n++;
	}
	return n == 19 ? 0 : -2;
}

int ww2ExeGround(const char *exe, unsigned char tile[3][WW2_TILE_FRAMES * 16], unsigned char feature[WW2_FEATURES])
{
	static const uint32_t at[3] = { 0x4c70b8u, 0x4c7328u, 0x4c7568u };   /* 39, 36 and 32 pictures of 16 bytes, then the features at 0x4c77a8 */
	static const int frames[3] = { 39, 36, 32 };
	int k, i;
	memset(tile, 0, 3 * WW2_TILE_FRAMES * 16);
	for (k = 0; k < 3; k++) {
		if (readAt(exe, at[k], tile[k], (size_t)frames[k] * 16)) return -1;
		for (i = 0; i < frames[k] * 16; i++) if (tile[k][i] > 2) return -2;
	}
	if (readAt(exe, 0x4c77a8u, feature, WW2_FEATURES)) return -1;
	for (i = 0; i < WW2_FEATURES; i++) if (feature[i] > 2) return -2;
	return 0;
}

int ww2ExeCampaign(const char *exe, int level[4][12], unsigned char goal[WW2_LEVELS][WW2_GOAL_SIZE], unsigned char alt[4][WW2_GOAL_SIZE])
{
	uint8_t b[4 * 13 * 4]; int c, m;
	if (readAt(exe, 0x4c617cu + 13 * 4, b, sizeof b)) return -1;    /* 13 a campaign: twelve maps and -1 */
	for (c = 0; c < 4; c++) {
		for (m = 0; m < 12; m++) {
			level[c][m] = i32(b + 4 * (13 * c + m));
			if (level[c][m] < 1 || level[c][m] > WW2_LEVELS) return -2;
		}
		if (i32(b + 4 * (13 * c + 12)) != -1) return -2;
	}
	if (readAt(exe, 0x4b3eb0u, goal[0], (size_t)WW2_LEVELS * WW2_GOAL_SIZE) || readAt(exe, 0x4b3a90u, alt[0], 4 * WW2_GOAL_SIZE)) return -1;
	return goal[1][4] == 3 && goal[1][4 + 1] == 1 && goal[1][4 + 4] == 2 ? 0 : -2;   /* the second map: three Gardens, a House of Justice, two towers */
}

int ww2ExeAi(const char *exe, Ww2AiTables *t)
{
	static uint8_t b[WW2_AI_STEPS * 16 > 150 * 30 ? WW2_AI_STEPS * 16 : 150 * 30];
	int k, j;
	memset(t, 0, sizeof *t);
	if (readAt(exe, 0x4cc7a0u, b, WW2_AI_STEPS * 16)) return -1;
	for (k = 0; k < WW2_AI_STEPS; k++) {
		int f0 = i32(b + 16 * k), kind = i32(b + 16 * k + 4), type = i32(b + 16 * k + 8);
		if (f0 < 0 || f0 > 1 || kind < 0 || kind > 3 || type < 0 || type >= WW2_UNIT_TYPES) return -2;
		t->f0[k] = (uint8_t)f0; t->kind[k] = (uint8_t)kind; t->type[k] = (uint8_t)type; t->bit[k] = (uint32_t)i32(b + 16 * k + 12);
	}
	if (t->type[0] != 14 || t->bit[0] != 0x400 || t->kind[13] != 3) return -2;
	for (j = 0; j < 5; j++) {
		if (readAt(exe, j ? 0x4c9b20u + 0x80u * (uint32_t)(j - 1) : 0x4c9d20u, b, 32 * 4)) return -1;
		for (k = 0; k < 32; k++) { int v = i32(b + 4 * k); if (v < -1 || v >= WW2_AI_STEPS) return -2; t->bitStep[j][k] = (int16_t)v; }
	}
	if (readAt(exe, 0x4ca59cu, b, 40)) return -1;
	for (j = 0; j < 5; j++) { t->maskA[j] = (uint32_t)i32(b + 4 * j); t->maskB[j] = (uint32_t)i32(b + 16 + 4 * j); }   /* by side; the second list starts at the first's fifth word */
	if (readAt(exe, 0x4cf08cu, b, 40)) return -1;
	for (j = 0; j < 5; j++) {
		int f = i32(b + 4 * j), l = i32(b + 16 + 4 * j);
		if (f < 0 || l < 0 || f > 102 || l > 102) return -2;
		t->first[j] = (uint8_t)f; t->last[j] = (uint8_t)l;
	}
	if (t->first[2] != 27 || t->last[4] != 102) return -2;
	if (readAt(exe, 0x4cb920u, b, 40 * 4)) return -1;
	for (k = 0; k < 40; k++) t->needs[k] = (uint32_t)i32(b + 4 * k);
	if (readAt(exe, 0x4cdefcu, b, 150 * 30)) return -1;
	for (k = 0; k < 150; k++) for (j = 0; j < 30; j++) { if (b[30 * k + j] > 1) return -2; t->dep[k][j] = b[30 * k + j]; }
	if (readAt(exe, 0x4cbd70u, b, WW2_UNIT_TYPES * 4)) return -1;
	for (k = 0; k < WW2_UNIT_TYPES; k++) { int v = i32(b + 4 * k); if (v < -1 || v >= 40) return -2; t->trainAt[k] = (int8_t)v; }
	for (k = 0; k < WW2_UNIT_TYPES; k++) {
		if (readAt(exe, 0x4bc534u + 0xb8u * (uint32_t)k, b, 8)) return -1;
		t->research[k] = (uint32_t)i32(b); t->buildings[k] = (uint32_t)i32(b + 4);
	}
	for (k = 0; k < 40; k++) {
		if (readAt(exe, 0x4ca5d0u + 0x6eu * (uint32_t)k, b, 4)) return -1;
		t->door[k][0] = (int16_t)(b[0] | b[1] << 8); t->door[k][1] = (int16_t)(b[2] | b[3] << 8);
	}
	return 0;
}
