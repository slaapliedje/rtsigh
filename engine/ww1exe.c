#include "ww1exe.h"
#include <stdio.h>
#include <string.h>

#define DATA_FILE 0x91000                  /* the data section: file offset, address */
#define DATA_VA   0x4b0000
#define UNITS_VA  0x4b3c38
#define BUILDINGS_VA 0x4b5e50
#define OBJECTIVES_VA 0x4b66f4
#define MISSION_ID_VA 0x4b2774           /* per race 11 ints: the game's mission number (slot + 1) */
#define START_RES_VA  0x4b2824           /* per race 10 ints: player 1's resources */
#define START_INF_VA  0x4b28c4           /* per race 10 ints: player 1's influence */
#define START_LIST_VA 0x4b2964           /* {mission, player, resources, influence}, 0 ends */
#define LEARN_VA      0x4b6310           /* per race 6 x 9 bytes */
#define SPELL_VA      0x4b63e8           /* 20 x 18 bytes, straight after */

int ww1ExeUnits(const char *path, uint8_t out[WW1_UNIT_TYPES * WW1_UNIT_SIZE])
{
	FILE *f; int t;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, DATA_FILE + UNITS_VA - DATA_VA, SEEK_SET) ||
	    fread(out, 1, WW1_UNIT_TYPES * WW1_UNIT_SIZE, f) != WW1_UNIT_TYPES * WW1_UNIT_SIZE) { fclose(f); return -1; }
	fclose(f);
	for (t = 0; t < WW1_UNIT_TYPES; t++)       /* every record names a game sprite: +21 = 0x8001 */
		if (out[t * WW1_UNIT_SIZE + 21] != 0x01 || out[t * WW1_UNIT_SIZE + 22] != 0x80) return -2;
	return 0;
}

int ww1ExeBuildingRoles(const char *path, uint8_t role[WW1_BUILDING_TYPES])
{
	FILE *f; int t;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	for (t = 0; t < WW1_BUILDING_TYPES; t++)
		if (fseek(f, DATA_FILE + BUILDINGS_VA - 4 + 24 * t - DATA_VA, SEEK_SET) || fread(&role[t], 1, 1, f) != 1) { fclose(f); return -1; }
	fclose(f);
	for (t = 0; t < 24; t++) if (role[t] != t % 6) return -2;
	return 0;
}

int ww1ExeBuildings(const char *path, uint8_t out[WW1_BUILDING_TYPES * WW1_BUILDING_SIZE])
{
	FILE *f; int b;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, DATA_FILE + BUILDINGS_VA - DATA_VA, SEEK_SET) ||
	    fread(out, 1, WW1_BUILDING_TYPES * WW1_BUILDING_SIZE, f) != WW1_BUILDING_TYPES * WW1_BUILDING_SIZE) { fclose(f); return -1; }
	fclose(f);
	for (b = 0; b < 24; b++)                   /* the race buildings use sprites 112-135 in order */
		if (out[b * WW1_BUILDING_SIZE + 6] != 112 + b) return -2;
	return 0;
}

int ww1ExeBuildingHp(const char *path, uint16_t hp[WW1_BUILDING_TYPES])
{
	uint8_t b[WW1_BUILDING_TYPES * WW1_BUILDING_SIZE]; FILE *f; int t;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, DATA_FILE + BUILDINGS_VA - 3 - DATA_VA, SEEK_SET) || fread(b, 1, sizeof b, f) != sizeof b) { fclose(f); return -1; }
	fclose(f);
	for (t = 0; t < WW1_BUILDING_TYPES; t++) hp[t] = (uint16_t)(b[t * WW1_BUILDING_SIZE] | b[t * WW1_BUILDING_SIZE + 1] << 8);
	return hp[0] && hp[0] < 10000 ? 0 : -2;
}

int ww1ExeBuildingDoors(const char *path, uint8_t door[WW1_BUILDING_TYPES][2])
{
	uint8_t b[WW1_BUILDING_TYPES * WW1_BUILDING_SIZE]; FILE *f; int t;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, DATA_FILE + BUILDINGS_VA - 4 - DATA_VA, SEEK_SET) || fread(b, 1, sizeof b, f) != sizeof b) { fclose(f); return -1; }   /* the records as the game indexes them (0x4b5e4c) */
	fclose(f);
	for (t = 0; t < WW1_BUILDING_TYPES; t++) { door[t][0] = b[t * WW1_BUILDING_SIZE + 3]; door[t][1] = b[t * WW1_BUILDING_SIZE + 5]; }
	for (t = 0; t < 24; t++) if (door[t][0] >= b[t * WW1_BUILDING_SIZE + 8] || door[t][1] != b[t * WW1_BUILDING_SIZE + 7] - 1) return -2;   /* in the bottom row of the footprint */
	return 0;
}

int ww1ExeHire(const char *path, uint16_t hire[4][2])
{
	FILE *f; int r;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	for (r = 0; r < 4; r++) {
		uint8_t b[4];
		if (fseek(f, (long)(DATA_FILE + 0x4ba4b8 + r * 10 - DATA_VA), SEEK_SET) || fread(b, 1, 4, f) != 4) { fclose(f); return -1; }
		hire[r][0] = (uint16_t)(b[0] | b[1] << 8); hire[r][1] = (uint16_t)(b[2] | b[3] << 8);
		if (hire[r][0] < 100 || hire[r][0] > 5000 || hire[r][1] < 100 || hire[r][1] > 5000) { fclose(f); return -2; }
	}
	fclose(f);
	return 0;
}

int ww1ExePieces(const char *path, uint16_t price[8][4])
{
	static const uint32_t va[8] = { 0x4b62a6, 0x4b62b0, 0x4b62ba, 0x4b62ce, 0x4b62c4, 0x4b629c, 0x4b62d8, 0x4b62e2 };
	FILE *f; int k, r;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	for (k = 0; k < 8; k++) {
		uint8_t b[8];
		if (fseek(f, (long)(DATA_FILE + va[k] - DATA_VA), SEEK_SET) || fread(b, 1, 8, f) != 8) { fclose(f); return -1; }
		for (r = 0; r < 4; r++) price[k][r] = (uint16_t)(b[2 * r] | b[2 * r + 1] << 8);
	}
	fclose(f);
	return price[1][0] == 60 && price[3][0] == 50 ? 0 : -2;
}

int ww1ExeTimes(const char *path, uint16_t t[WW1_TIMES])
{
	uint8_t b[2 * WW1_TIMES]; FILE *f; int i;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, DATA_FILE + 0x4b269e - DATA_VA, SEEK_SET) || fread(b, 1, sizeof b, f) != sizeof b) { fclose(f); return -1; }
	fclose(f);
	for (i = 0; i < WW1_TIMES; i++) t[i] = (uint16_t)(b[2 * i] | b[2 * i + 1] << 8);
	return t[1] == 16 && t[10] == 1920 ? 0 : -2;
}

int ww1ExeObjectives(const char *path, uint8_t out[WW1_OBJECTIVES * WW1_OBJECTIVE_SIZE])
{
	static const uint8_t th2[6] = { 1, 1, 5, 0, 1, 0 };   /* Tha'Roon 2: 5 Manors, Citadel, Grande Parlour, Laboratory */
	FILE *f; int i;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, DATA_FILE + OBJECTIVES_VA - DATA_VA, SEEK_SET) ||
	    fread(out, 1, WW1_OBJECTIVES * WW1_OBJECTIVE_SIZE, f) != WW1_OBJECTIVES * WW1_OBJECTIVE_SIZE) { fclose(f); return -1; }
	fclose(f);
	for (i = 0; i < 6; i++) if (out[WW1_OBJECTIVE_SIZE + 4 + i] != th2[i]) return -2;
	return 0;
}

int ww1ExeSpells(const char *path, uint8_t learn[WW1_LEARN_SIZE], uint8_t spell[WW1_SPELL_SIZE])
{
	FILE *f; int k;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, DATA_FILE + LEARN_VA - DATA_VA, SEEK_SET) || fread(learn, 1, WW1_LEARN_SIZE, f) != WW1_LEARN_SIZE ||
	    fread(spell, 1, WW1_SPELL_SIZE, f) != WW1_SPELL_SIZE) { fclose(f); return -1; }
	fclose(f);
	for (k = 0; k < 20; k++) if (spell[18 * k] != 29 + k || spell[18 * k + 1]) return -2;
	return 0;
}

static long le32(const uint8_t *p) { return (long)(int32_t)(p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24); }

int ww1ExeCampaignStart(const char *path, int race, int map, long resources[9], long influence[9])
{
	uint8_t buf[START_LIST_VA - MISSION_ID_VA + 16 * 160];
	FILE *f; int i; long id;
	for (i = 0; i < 9; i++) resources[i] = influence[i] = 0;
	if (race < 0 || race > 3 || map < 0 || map > 9) return -2;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, DATA_FILE + MISSION_ID_VA - DATA_VA, SEEK_SET) || fread(buf, 1, sizeof buf, f) != sizeof buf) { fclose(f); return -1; }
	fclose(f);
	id = le32(buf + race * 44 + map * 4);
	if (le32(buf) != 1 || id < 1 || id > 80) return -2;          /* Tha'Roon 1 is the game's mission 1 */
	resources[1] = le32(buf + START_RES_VA - MISSION_ID_VA + race * 40 + map * 4);
	influence[1] = le32(buf + START_INF_VA - MISSION_ID_VA + race * 40 + map * 4);
	for (i = 0; i < 160; i++) {
		const uint8_t *r = buf + START_LIST_VA - MISSION_ID_VA + 16 * i;
		long p = le32(r + 4);
		if (!le32(r)) break;
		if (le32(r) == id && p >= 2 && p <= 8) { resources[p] = le32(r + 8); influence[p] = le32(r + 12); }
	}
	return 0;
}

int ww1ExeMissionIds(const char *path, int id[4][10])
{
	uint8_t buf[4 * 44]; FILE *f; int r, k;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, DATA_FILE + MISSION_ID_VA - DATA_VA, SEEK_SET) || fread(buf, 1, sizeof buf, f) != sizeof buf) { fclose(f); return -1; }
	fclose(f);
	for (r = 0; r < 4; r++) for (k = 0; k < 10; k++) { id[r][k] = (int)le32(buf + r * 44 + k * 4); if (id[r][k] < 1 || id[r][k] > 80) return -2; }
	return id[0][0] == 1 && id[3][6] == 28 ? 0 : -2;
}

int ww1ExeTeam(const char *path, short rect[35][4])
{
	uint8_t buf[35 * 16]; FILE *f; int i, k;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, (long)(DATA_FILE + 0x4b7748 - DATA_VA), SEEK_SET) || fread(buf, 1, sizeof buf, f) != sizeof buf) { fclose(f); return -1; }
	fclose(f);
	for (i = 0; i < 35; i++) {
		for (k = 0; k < 4; k++) { long v = le32(buf + 16 * i + 4 * k); if (v < 0 || v > 639) return -2; rect[i][k] = (short)v; }
		if (rect[i][0] >= rect[i][2] || rect[i][1] >= rect[i][3] || rect[i][3] > 479) return -2;
	}
	return 0;
}

int ww1ExeItemIcons(const char *path, uint8_t icon[16])
{
	FILE *f;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, (long)(DATA_FILE + 0x4b33e3 - DATA_VA), SEEK_SET) || fread(icon, 1, 16, f) != 16) { fclose(f); return -1; }
	fclose(f);
	return icon[1] == 1 && icon[11] == 12 ? 0 : -2;
}

int ww1ExeSpecials(const char *path, uint8_t unit[71], uint8_t vehicle[6])
{
	FILE *f; int i;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, (long)(DATA_FILE + 0x4b4798 - DATA_VA), SEEK_SET) || fread(unit, 1, 71, f) != 71 || fread(vehicle, 1, 6, f) != 6) { fclose(f); return -1; }
	fclose(f);
	for (i = 0; i < 71; i++) if (unit[i] > 12) return -2;
	for (i = 0; i < 6; i++) if (vehicle[i] > 12) return -2;
	return unit[1] == 1 && unit[70] == 12 && vehicle[0] == 7 ? 0 : -2;
}

int ww1ExeVehicles(const char *path, uint8_t out[WW1_VEHICLES * WW1_VEHICLE_SIZE])
{
	FILE *f;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, (long)(DATA_FILE + 0x4b4804 - DATA_VA), SEEK_SET) || fread(out, 1, WW1_VEHICLES * WW1_VEHICLE_SIZE, f) != WW1_VEHICLES * WW1_VEHICLE_SIZE) { fclose(f); return -1; }
	fclose(f);
	return out[4] == 168 && out[WW1_VEHICLE_SIZE + 4] == 169 ? 0 : -2;   /* the Truck's and the Barge's sprites */
}

int ww1ExeBioPrices(const char *path, uint16_t bio[5][4], uint16_t treat[4])
{
	uint8_t b[10 * 5], t[8]; FILE *f; int k, r;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, (long)(DATA_FILE + 0x4b61ca - DATA_VA), SEEK_SET) || fread(b, 1, sizeof b, f) != sizeof b ||   /* 5 words a kind: 4 races, a time */
	    fseek(f, (long)(DATA_FILE + 0x4b6288 - DATA_VA), SEEK_SET) || fread(t, 1, sizeof t, f) != sizeof t) { fclose(f); return -1; }
	fclose(f);
	for (k = 0; k < 5; k++) for (r = 0; r < 4; r++) bio[k][r] = (uint16_t)(b[10 * k + 2 * r] | b[10 * k + 2 * r + 1] << 8);
	for (r = 0; r < 4; r++) treat[r] = (uint16_t)(t[2 * r] | t[2 * r + 1] << 8);
	return bio[0][0] == 75 && treat[0] == 2 ? 0 : -2;
}

int ww1ExeHeroLimits(const char *path, int out[4][8])
{
	uint8_t b[128]; FILE *f; int r, m;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, (long)(DATA_FILE + 0x4b74d0 - DATA_VA), SEEK_SET) || fread(b, 1, sizeof b, f) != sizeof b) { fclose(f); return -1; }
	fclose(f);
	for (r = 0; r < 4; r++) for (m = 0; m < 8; m++) out[r][m] = b[32 * r + 4 * m] | b[32 * r + 4 * m + 1] << 8;
	return out[0][0] == 0 && out[0][6] == 8 && out[2][1] == 2 ? 0 : -2;   /* no heroes into mission 1; 8 into the last */
}

int ww1ExeHeroMasks(const char *path, uint32_t mask[14])
{
	uint8_t b[140]; FILE *f; int i, seen = 0;
	memset(mask, 0, 14 * sizeof *mask);
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, (long)(DATA_FILE + 0x4b6594 - DATA_VA), SEEK_SET) || fread(b, 1, sizeof b, f) != sizeof b) { fclose(f); return -1; }
	fclose(f);
	for (i = 0; i < 14; i++) {
		int t = b[10 * i] | b[10 * i + 1] << 8;
		if (t < 52 || t > 65) return -2;
		mask[t - 52] = (uint32_t)b[10 * i + 2] | (uint32_t)b[10 * i + 3] << 8 | (uint32_t)b[10 * i + 4] << 16 | (uint32_t)b[10 * i + 5] << 24;
		seen |= 1 << (t - 52);
	}
	return seen == 0x3fff ? 0 : -2;
}

int ww1ExeMapLabels(const char *path, int16_t x[84], int16_t y[84])
{
	uint8_t b[4 * 84 + 4]; FILE *f; int i;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, (long)(DATA_FILE + 0x4b755e - DATA_VA), SEEK_SET) || fread(b, 1, sizeof b, f) != sizeof b) { fclose(f); return -1; }
	fclose(f);
	for (i = 0; i < 84; i++) { x[i] = (int16_t)(b[4 * i] | b[4 * i + 1] << 8); y[i] = (int16_t)(b[4 * i + 2] | b[4 * i + 3] << 8); }
	return x[3] == 258 && y[3] == 234 ? 0 : -2;   /* Tha'Roon 2's first: Wild Lands */
}

/* The music's MIDI files by track (WW.EXE: 12 pointers to names such as "callgm.mid"). */
int ww1ExeMidiNames(const char *path, char names[12][16])
{
	uint8_t b[48], s[16]; FILE *f; int i;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, (long)(DATA_FILE + 0x4ba3ec - DATA_VA), SEEK_SET) || fread(b, 1, sizeof b, f) != sizeof b) { fclose(f); return -1; }
	for (i = 0; i < 12; i++) {
		uint32_t va = (uint32_t)b[4 * i] | b[4 * i + 1] << 8 | b[4 * i + 2] << 16 | (uint32_t)b[4 * i + 3] << 24;
		names[i][0] = 0;
		if (va < DATA_VA || va > DATA_VA + 0x10000 || fseek(f, (long)(DATA_FILE + va - DATA_VA), SEEK_SET) || fread(s, 1, sizeof s, f) != sizeof s) continue;
		s[15] = 0; memcpy(names[i], s, 16);
	}
	fclose(f);
	return strstr(names[1], ".mid") ? 0 : -2;
}

int ww1ExeAi(const char *path, int32_t weight[8][39], uint8_t unlock[4][39][39], uint16_t cost[13][4])
{
	uint8_t b[8 * 39 * 4], c[13 * 10]; FILE *f; int k, a, r;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, (long)(DATA_FILE + 0x4b7d3c - DATA_VA), SEEK_SET) || fread(b, 1, sizeof b, f) != sizeof b ||
	    fseek(f, (long)(DATA_FILE + 0x4b821c - DATA_VA), SEEK_SET) || fread(unlock, 1, 4 * 39 * 39, f) != 4 * 39 * 39 ||
	    fseek(f, (long)(DATA_FILE + 0x4b61fc - DATA_VA), SEEK_SET) || fread(c, 1, sizeof c, f) != sizeof c) { fclose(f); return -1; }
	fclose(f);
	for (k = 0; k < 8; k++) for (a = 0; a < 39; a++) weight[k][a] = (int32_t)le32(b + (k * 39 + a) * 4);
	for (k = 0; k < 13; k++) for (r = 0; r < 4; r++) cost[k][r] = (uint16_t)(c[10 * k + 2 * r] | c[10 * k + 2 * r + 1] << 8);
	return weight[4][11] == 50 && weight[6][14] == 100 && weight[5][12] == 100 && weight[7][17] == 100 && cost[2][0] == 250 ? 0 : -2;
}
