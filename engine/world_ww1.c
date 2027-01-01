/* Fill a World from War Wind 1's own files. The drawing rules are the ones checked against the
 * running game (docs/formats.md); tools/maprender.c follows the same rules for PNG output. */
#include "world.h"
#include "ww1exe.h"
#include "../src/warmap.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXSETS 64
#define PLANTSET 178                   /* plant set of the four first missions; 179, 180 open */
#define BUILDINGSETS 112               /* building type t -> RES.001 entry 112 + t, frame 1 */

/* Unit type -> game sprite set: the unit table in WW.EXE names it (it agreed with all 14 types
 * measured in the game). Read once per load; -1 where the table is missing. */
static int unitEntries[WW1_UNIT_TYPES];

static void loadUnitEntries(const char *dir)
{
	uint8_t buf[WW1_UNIT_TYPES * WW1_UNIT_SIZE]; char exe[1024]; int t;
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (ww1ExeUnits(exe, buf)) { for (t = 0; t < WW1_UNIT_TYPES; t++) unitEntries[t] = -1; return; }
	for (t = 0; t < WW1_UNIT_TYPES; t++) unitEntries[t] = buf[t * WW1_UNIT_SIZE + 19] | buf[t * WW1_UNIT_SIZE + 20] << 8;
}

static int unitEntry(unsigned type) { return type < WW1_UNIT_TYPES ? unitEntries[type] : -1; }

const D3gr *worldUnitSet(World *w, unsigned type)
{
	int e = w->game == 2 ? (int)(WORLD_WW2_UNITSETS + type) : unitEntry(type);
	return e >= 0 ? worldSet(w, 0, (unsigned)e) : NULL;
}

const D3gr *worldSet(World *w, int a, unsigned entry)
{
	uint32_t sz; const uint8_t *e;
	if (a < 0 || a > 1 || !w->res[a].data || entry >= w->res[a].count) return NULL;
	if (!w->set[a]) {
		w->set[a] = calloc(w->res[a].count, sizeof *w->set[a]);
		w->parsed[a] = calloc(w->res[a].count, 1);
		if (!w->set[a] || !w->parsed[a]) return NULL;
	}
	if (!w->parsed[a][entry]) {
		w->parsed[a][entry] = 2;                           /* 2: tried and failed */
		e = resEntry(&w->res[a], entry, &sz);
		if (e && sz >= 4 && !memcmp(e, "D3GR", 4) && !d3grParse(&w->set[a][entry], e, sz)) w->parsed[a][entry] = 1;
	}
	return w->parsed[a][entry] == 1 ? &w->set[a][entry] : NULL;
}

static int isTileSet(const D3gr *g, unsigned frames)
{
	return g && g->count == frames && (g->kind & D3GR_TILE) && g->frame[0].w == WORLD_TILE && g->frame[0].h == WORLD_TILE;
}

static int byDepth(const void *a, const void *b)
{
	const Thing *p = a, *q = b;
	if (p->y != q->y) return p->y < q->y ? -1 : 1;
	return p->x < q->x ? -1 : p->x > q->x;
}

/* Things by depth, those of one square in the map file's order: a merge sort of our own, because
 * qsort leaves equal ones in an order that differs from C library to C library (seen: the PC's and
 * the Amiga's), and the simulation numbers its units by this order. */
static int sortThings(Thing *t, int n)
{
	Thing *tmp, *a = t, *b, *x;
	int w, i;
	if (n < 2) return 0;
	if (!(tmp = malloc(sizeof *tmp * (size_t)n))) return -1;
	b = tmp;
	for (w = 1; w < n; w *= 2) {
		for (i = 0; i < n; i += 2 * w) {
			int l = i, m = i + w < n ? i + w : n, r = i + 2 * w < n ? i + 2 * w : n, j = m, k = i;
			while (l < m && j < r) b[k++] = byDepth(&a[j], &a[l]) < 0 ? a[j++] : a[l++];
			while (l < m) b[k++] = a[l++];
			while (j < r) b[k++] = a[j++];
		}
		x = a; a = b; b = x;
	}
	if (a != t) memcpy(t, a, sizeof *t * (size_t)n);
	free(tmp);
	return 0;
}

/* War Wind's items as they lie on the ground: nine 16-pixel pictures, RES.001 226 (the editor's
 * RES.005 207 is the same and was used before, so a copy without the editor showed none). */
const D3gr *worldItemSet(World *w)
{
	const D3gr *g = worldSet(w, 0, 226);
	return g && g->count >= 9 ? g : worldSet(w, 1, 207);
}

static void addThing(World *w, int x, int y, int kind, unsigned type, unsigned owner, const D3gr *set, unsigned frame)
{
	Thing *t;
	if (!set || !set->count) return;
	t = &w->thing[w->nThing++];
	t->x = x * WORLD_SQ; t->y = y * WORLD_SQ;
	t->set = set; t->frame = (uint16_t)(frame < set->count ? frame : 0);
	t->kind = (uint8_t)kind; t->type = (uint8_t)type; t->owner = (uint8_t)owner;
	/* an item's pictures are placed from their own corner, not from the anchor a unit's are: without
	 * this it was drawn 147 pixels left of and 88 above its square (a player's report: the Bonca's
	 * bag "farther away" and not to be picked up where it showed). In the middle of the square: ours. */
	if (w->game == 1 && set == worldItemSet(w)) { t->ox = WORLD_ANCHOR_X + (WORLD_SQ - 16) / 2; t->oy = WORLD_ANCHOR_Y + (WORLD_SQ - 16) / 2; }
}

static int fail(char *err, int n, const char *msg, const char *arg)
{
	snprintf(err, (size_t)n, msg, arg);
	return -1;
}

int worldRaceSwap(World *w, const char *exe, const int race[9])
{
	uint8_t units[WW1_UNIT_TYPES * WW1_UNIT_SIZE], role[WW1_BUILDING_TYPES];
	int r[9], p, i;
	if (ww1ExeUnits(exe, units) || ww1ExeBuildingRoles(exe, role)) return -1;
	for (p = 1; p <= 8; p++) {
		r[p] = race && race[p] >= 0 && race[p] <= 3 ? race[p] : -1;
		for (i = 0; i < w->nThing && r[p] < 0; i++) {
			const Thing *t = &w->thing[i];
			if (t->kind == THING_UNIT && t->owner == p && t->type >= 12 && t->type < 52 && units[t->type * WW1_UNIT_SIZE] == 1) r[p] = (t->type - 12) / 10;
		}
	}
	for (i = 0; i < w->nThing; i++) {
		Thing *t = &w->thing[i];
		int to = -1, ue;
		if (t->owner < 1 || t->owner > 8 || r[t->owner] < 0) continue;
		if (t->kind == THING_UNIT && t->type < WW1_UNIT_TYPES) {
			int g = units[t->type * WW1_UNIT_SIZE];
			if (g == 13) to = 67 + r[t->owner];
			else if (g != 11 && g != 12) to = r[t->owner] * 10 + 11 + g;
			if (to >= 0 && to < WW1_UNIT_TYPES && to != t->type && (ue = unitEntry((unsigned)to)) >= 0) { t->type = (uint8_t)to; t->set = worldSet(w, 0, (unsigned)ue); t->frame = 0; }
		} else if (t->kind == THING_BUILDING && t->type < WW1_BUILDING_TYPES) {
			to = r[t->owner] * 6 + role[t->type];
			if (role[t->type] < 6 && to != t->type) { t->type = (uint8_t)to; t->set = worldSet(w, 0, BUILDINGSETS + (unsigned)to); }
		}
	}
	return 0;
}

void worldDropPlayer(World *w, const char *exe, int player)
{
	uint8_t b[WW1_BUILDING_TYPES * WW1_BUILDING_SIZE];
	int i, x, y, have = !ww1ExeBuildings(exe, b);
	for (i = 0; i < w->nThing; i++) {
		Thing *t = &w->thing[i];
		if (t->owner != player || (t->kind != THING_UNIT && t->kind != THING_BUILDING && t->kind != THING_VEHICLE)) continue;
		if (t->kind == THING_BUILDING && w->game == 1) {  /* its squares are free again (the load blocked them; War Wind II's loader does not) */
			int bw = have && t->type < WW1_BUILDING_TYPES ? b[t->type * WW1_BUILDING_SIZE + 4] : 3, bh = have && t->type < WW1_BUILDING_TYPES ? b[t->type * WW1_BUILDING_SIZE + 3] : 3;
			for (y = t->y / WORLD_SQ; y < t->y / WORLD_SQ + bh && y < w->gh; y++)
				for (x = t->x / WORLD_SQ; x < t->x / WORLD_SQ + bw && x < w->gw; x++)
					if (!(w->ground[y * w->gw + x] & GROUND_WATER)) w->blocked[y * w->gw + x] = 0;
		}
		t->kind = THING_GONE; t->hidden = 1; t->owner = 0;
	}
}

int worldLoadWW1(World *w, const char *dir, const char *map, char *err, int errlen)
{
	char path[1024]; const char *colon; const uint8_t *md; uint32_t msize, i;
	const D3gr *base[MAXSETS], *edge[MAXSETS]; int nBase = 0, nEdge = 0, x, y;
	Warmap m; const D3gr *pal;
	memset(w, 0, sizeof *w);
	w->game = 1;
	loadUnitEntries(dir);
	snprintf(path, sizeof path, "%s/Data/RES.001", dir);
	if (resOpen(&w->res[0], path)) return fail(err, errlen, "cannot open %s", path);
	snprintf(path, sizeof path, "%s/Editor/Data/RES.005", dir);
	if (resOpen(&w->res[1], path)) memset(&w->res[1], 0, sizeof w->res[1]);   /* optional */

	if (!(pal = worldSet(w, 0, 0)) || !pal->palette) return fail(err, errlen, "%s", "RES.001 entry 0 is not a palette");
	for (i = 0; i < 768; i++) w->palette[i] = (uint8_t)(pal->palette[i] << 2);   /* 6-bit x 4, as the game shows it */

	/* Terrain sets: the first run of 4-frame 48x48 sets, then the run of 64-frame sets after it. */
	for (i = 0; i < w->res[0].count && nEdge < MAXSETS; i++) {
		const D3gr *g = worldSet(w, 0, i);
		if (!nEdge && nBase < MAXSETS && isTileSet(g, 4)) { base[nBase++] = g; continue; }
		if (nBase && g && g->count == 64 && (g->kind & D3GR_TILE)) { edge[nEdge++] = g; continue; }
		if (nEdge) break;
	}
	if (!nBase || !nEdge) return fail(err, errlen, "%s", "no terrain sets in RES.001");

	colon = strrchr(map, ':');
	if (worldGiven.data) {                         /* worldLoadBytes: the map is in memory */
		w->mapFile = malloc(worldGiven.size ? worldGiven.size : 1);
		if (!w->mapFile) return fail(err, errlen, "%s", "out of memory");
		memcpy(w->mapFile, worldGiven.data, worldGiven.size);
		md = w->mapFile; msize = worldGiven.size;
	} else if (colon && colon[1] >= '0' && colon[1] <= '9' && !worldMapIsPath(map)) {
		snprintf(path, sizeof path, "%s/Data/%.*s", dir, (int)(colon - map), map);
		if (resOpen(&w->mapArchive, path)) return fail(err, errlen, "cannot open %s", path);
		if (!(md = resEntry(&w->mapArchive, (uint32_t)atoi(colon + 1), &msize))) return fail(err, errlen, "no map %s", map);
	} else {
		FILE *f;
		if (worldMapIsPath(map)) snprintf(path, sizeof path, "%s", map);
		else snprintf(path, sizeof path, "%s/Data/%s", dir, map);
		if (!(f = fopen(path, "rb"))) return fail(err, errlen, "cannot open %s", path);
		fseek(f, 0, SEEK_END); msize = (uint32_t)ftell(f); fseek(f, 0, SEEK_SET);
		w->mapFile = malloc(msize ? msize : 1);
		if (!w->mapFile || fread(w->mapFile, 1, msize, f) != msize) { fclose(f); return fail(err, errlen, "cannot read %s", path); }
		fclose(f);
		md = w->mapFile;
	}
	if (warmapParse(&m, md, msize)) return fail(err, errlen, "%s is not a War Wind 1 map", map);
	snprintf(w->title, sizeof w->title, "%s", map);
	w->markX = w->markY = -1;
	if (m.block[8].data && m.block[8].size * m.block[8].count >= 4) {   /* 200, 200 = none */
		int x = m.block[8].data[0] | m.block[8].data[1] << 8, y = m.block[8].data[2] | m.block[8].data[3] << 8;
		if (x < 192 && y < 192) { w->markX = x; w->markY = y; }
	}

	for (i = 0; i < 8; i++) w->baseOf[i] = m.baseSet[i] < (unsigned)nBase ? base[m.baseSet[i]] : NULL;
	w->cw = WARMAP_W; w->ch = WARMAP_H;
	w->pw = w->cw * WORLD_TILE; w->ph = w->ch * WORLD_TILE;
	w->cell = calloc((size_t)w->cw * w->ch, sizeof *w->cell);
	w->capThing = (int)m.block[WARMAP_OBJECTS].count + WARMAP_GW * WARMAP_GH + WORLD_SPARE;
	w->thing = calloc((size_t)w->capThing, sizeof *w->thing);
	w->building = calloc((size_t)w->capThing, sizeof *w->building);
	if (!w->cell || !w->thing) return fail(err, errlen, "%s", "out of memory");
	for (y = 0; y < w->ch; y++)
		for (x = 0; x < w->cw; x++) {
			uint16_t v = warmapCell(&m, x, y);
			unsigned b = WARMAP_BASE(v), bs = m.baseSet[(b >> 2) & 7], e = WARMAP_EDGE(v);
			WorldCell *c = &w->cell[y * w->cw + x];
			if (bs < (unsigned)nBase) c->base = &base[bs]->frame[b & 3];
			if (e != WARMAP_NOEDGE && m.edgeSet[e & 7] < nEdge) c->edge = &edge[m.edgeSet[e & 7]]->frame[WARMAP_EDGEFRAME(v)];
		}

	for (i = 0; i < m.block[WARMAP_OBJECTS].count; i++) {
		WarmapObject o; int ue;
		if (!warmapObject(&m, i, &o)) continue;
		switch (o.cls) {
		case 1:
			if (o.type < 24) addThing(w, o.x, o.y, THING_BUILDING, o.type, o.player, worldSet(w, 0, BUILDINGSETS + o.type), 1);
			else addThing(w, o.x, o.y, THING_BUILDING, o.type, o.player, worldSet(w, o.archive == 5, o.entry), o.frame);
			break;
		case 2:
			if (o.type == 254 && o.player < 90) break;            /* start position marker; owner 90+k is hero place k (simInit takes it): several maps mark their places so (Tha'Roon 3-7, Obblinox 3-4, Shama'Li 3) */
			if ((ue = unitEntry(o.type)) >= 0) addThing(w, o.x, o.y, THING_UNIT, o.type, o.player, worldSet(w, 0, (unsigned)ue), 0);
			else addThing(w, o.x, o.y, THING_UNIT, o.type, o.player, worldSet(w, o.archive == 5, o.entry), o.frame);
			break;
		case 3: addThing(w, o.x, o.y, THING_VEHICLE, o.type, o.player, worldSet(w, 1, 167 + o.type), o.frame); break;
		case 4: addThing(w, o.x, o.y, THING_BRIDGE, o.type, o.player, worldSet(w, 1, 214), o.frame); break;
		case 5:                                                   /* walls and roads */
			if (o.type == 3 || o.type == 4) addThing(w, o.x, o.y, THING_WALL, o.type, o.player, worldSet(w, 0, 261u + o.type), o.frame);
			else addThing(w, o.x, o.y, THING_WALL, o.type, o.player, worldSet(w, 1, 208 + o.type), o.frame);
			break;
		case 6: addThing(w, o.x, o.y, THING_FEATURE, o.type, o.player, worldItemSet(w), o.frame); break;
		default: break;                                           /* class 0: invisible markers */
		}
	}
	w->gw = WARMAP_GW; w->gh = WARMAP_GH;
	w->blocked = calloc((size_t)w->gw * w->gh, 1);
	w->ground = calloc((size_t)w->gw * w->gh, 1);
	w->plant = malloc(sizeof *w->plant * (size_t)w->gw * w->gh);
	if (!w->blocked || !w->ground || !w->plant) return fail(err, errlen, "%s", "out of memory");
	for (i = 0; i < (uint32_t)(w->gw * w->gh); i++) w->plant[i] = -1;
	for (y = 0; y < WARMAP_GH; y++)
		for (x = 0; x < WARMAP_GW; x++) {
			uint16_t v = warmapSquare(&m, x, y);
			unsigned t = WARMAP_SQTYPE(v), on = WARMAP_SQOBJ(v);
			uint8_t *b = &w->blocked[y * w->gw + x];
			WarmapObject o; int blockedType = 0;
			if (t < WARMAP_PLANTS) {
				/* Plant set frames: 0 and 1 trees, 2 what a cut tree leaves; 6 and 7 rock crystals, 8
				 * what a mined one leaves; 12-26 red stumps and rocks. A map's 3-5 and 9-11 are 0-2
				 * and 6-8 again: the game folds them at the load (WW.EXE 0x41f64c), and draws its
				 * types 3-5 as frame 2 and 9-11 as frame 8 (0x419870). Only the trees and the
				 * crystals are worked; the remains are open ground one may build on. */
				if ((t >= 3 && t <= 5) || (t >= 9 && t <= 11)) t -= 3;
				addThing(w, x, y, THING_PLANT, t, 0, worldSet(w, 0, PLANTSET), t);
				if (t < 2) w->ground[y * w->gw + x] |= GROUND_FOREST;
				else if (t == 6 || t == 7) w->ground[y * w->gw + x] |= GROUND_CRYSTAL;
			}
			if (t == WARMAP_WATER) { *b = 1; w->ground[y * w->gw + x] |= GROUND_WATER; }
			/* What a walker may not stand on (WW.EXE 0x425568, the stand test): the crystals of
			 * frames 6 and 7 (a map's 9 and 10 too, folded above), the stumps and rocks 12-26, and
			 * types 27 and 28 (28: the ridges); the trees and what is left of a tree or a crystal
			 * are walked over. Players walked through the crystals before this (reported 2026-12). */
			if (t == 6 || t == 7 || (t >= 12 && t <= 28)) *b = 1;
			blockedType = *b && t != WARMAP_WATER;
			if (on && warmapObject(&m, on, &o)) {
				if (o.cls == 1) *b = 1;                                   /* building */
				else if ((o.cls == 2 || o.cls == 3) && blockedType) *b = 0;   /* a unit the map starts there stands there (ours: two do on Shama'Li 6) */
				else if (o.cls == 5 && o.type == 1) *b = 1;               /* solid wall; offensive walls (2) are walked through and hurt (WW.EXE), 3 and 4 are roads */
				if (o.cls == 5 && o.type == 2) w->ground[y * w->gw + x] |= GROUND_OFFWALL;
				else if (o.cls == 4) *b = 0;                              /* bridge over water */
				/* roads: 3 rock, 4 paved (WW.EXE's prices) */
				if (o.cls == 5 && o.type == 3) w->ground[y * w->gw + x] |= GROUND_ROCKROAD;
				if (o.cls == 5 && o.type == 4) w->ground[y * w->gw + x] |= GROUND_PAVED;
			}
		}
	if (!w->building || sortThings(w->thing, w->nThing)) return fail(err, errlen, "%s", "out of memory");
	worldIndexBuildings(w);
	for (i = 0; i < (uint32_t)w->nThing; i++)             /* each square's plant, after sorting */
		if (w->thing[i].kind == THING_PLANT) w->plant[(w->thing[i].y / WORLD_SQ) * w->gw + w->thing[i].x / WORLD_SQ] = (int32_t)i;
	if (!(w->order = malloc(sizeof *w->order * (size_t)w->capThing))) return fail(err, errlen, "%s", "out of memory");
	for (i = 0; i < (uint32_t)w->nThing; i++) w->order[i] = (int)i;
	{ static unsigned made; w->made = ++made; }
	return 0;
}

int worldLoad(World *w, const char *dir, const char *map, char *err, int errlen)
{
	return worldIsWW2(dir) ? worldLoadWW2(w, dir, map, err, errlen) : worldLoadWW1(w, dir, map, err, errlen);
}

WorldGiven worldGiven;

int worldLoadBytes(World *w, const char *dir, const char *name, const uint8_t *data, uint32_t size, char *err, int errlen)
{
	int r;
	worldGiven.data = data; worldGiven.size = size;
	r = worldLoad(w, dir, name, err, errlen);
	worldGiven.data = NULL; worldGiven.size = 0;
	return r;
}

void worldIndexBuildings(World *w)
{
	int i;
	for (w->nBuilding = 0, i = 0; i < w->nThing; i++) if (w->thing[i].kind == THING_BUILDING) w->building[w->nBuilding++] = i;
}

int worldAddThing(World *w, int x, int y, int kind, unsigned type, unsigned owner, const D3gr *set, unsigned frame)
{
	int n = w->nThing;
	if (n >= w->capThing || !set || !set->count) return -1;
	addThing(w, x, y, kind, type, owner, set, frame);
	if (kind == THING_BUILDING) w->building[w->nBuilding++] = n;
	w->order[n] = n;                                   /* worldSortDepth puts it in place */
	return n;
}

/* Roads and bridges lie on the ground: drawn before everything that stands, whatever their depth
 * (by depth alone a road square lower on the screen was drawn over the unit walking on it). */
static inline int flat(const World *w, const Thing *t)
{
	if (t->kind != THING_WALL) return t->kind == THING_BRIDGE;
	return w->game == 2 ? t->type == WW2_ROAD_HUMAN || t->type == WW2_ROAD_YAVAUN : t->type == 3 || t->type == 4;
}

static inline int before(const World *w, const Thing *p, const Thing *q)
{
	int a = flat(w, p), b = flat(w, q);
	if (a != b) return a;
	/* the cheap tests first: this runs for every thing every frame, and the divisions are real ones on a 68080 */
	if (w->game == 1 && (p->kind == THING_PLANT) != (q->kind == THING_PLANT)
	    && (p->kind == THING_UNIT || q->kind == THING_UNIT || p->kind == THING_VEHICLE || q->kind == THING_VEHICLE)
	    && p->y / WORLD_SQ == q->y / WORLD_SQ)
		return p->kind == THING_PLANT;                    /* War Wind: a tree of the unit's own row is under it; the row below is over it (a player's account, and seen in the running game) */
	return p->y != q->y ? p->y < q->y : p->x < q->x;
}

void worldSortDepth(World *w)
{
	int i, j;
	for (i = 1; i < w->nThing; i++) {                  /* insertion sort: nearly sorted already */
		int k = w->order[i];
		const Thing *p = &w->thing[k], *q = &w->thing[w->order[i - 1]];
		if (!before(w, p, q)) continue;                  /* in its place, as nearly all are */
		for (j = i; j > 0 && before(w, p, &w->thing[w->order[j - 1]]); j--) w->order[j] = w->order[j - 1];
		w->order[j] = k;
	}
}

void worldHatch(World *w, const D3gr *set, int frame, const uint16_t *off, int n)
{
	int k;
	for (k = 0; k < w->nHatch && w->hatch[k].set != set; k++) ;
	if (k == w->nHatch) {
		if (k == 5) return;
		w->hatch[k].hole = calloc((size_t)set->count, sizeof *w->hatch[k].hole);
		w->hatch[k].own = calloc((size_t)set->count, sizeof *w->hatch[k].own);
		if (!w->hatch[k].hole || !w->hatch[k].own) { free(w->hatch[k].hole); free(w->hatch[k].own); return; }
		w->hatch[k].set = set; w->nHatch++;
	}
	if (frame < 0 || frame >= set->count || n <= 0 || w->hatch[k].hole[frame]) return;
	if (!(w->hatch[k].hole[frame] = malloc((size_t)(n + 1) * sizeof(uint16_t)))) return;
	w->hatch[k].hole[frame][0] = (uint16_t)n;
	memcpy(w->hatch[k].hole[frame] + 1, off, (size_t)n * sizeof(uint16_t));
	if (!w->ownerCol[1]) {                              /* the players' colours: the first colour of each of RES.001 173's eight pictures */
		const D3gr *c = worldSet(w, 0, 173);
		int i, j;
		for (i = 0; c && c->count >= 8 && i < 8; i++)
			for (j = 0; c->frame[i].pixels && j < c->frame[i].w * c->frame[i].h; j++)
				if (c->frame[i].pixels[j]) { w->ownerCol[i + 1] = c->frame[i].pixels[j]; break; }
	}
}

const D3grFrame *worldOwnFrame(const World *w, const Thing *t, int frame)
{
	const D3grFrame *f = &t->set->frame[frame];
	int k, c;
	if (t->owner < 2 || t->owner > 8 || !(c = w->ownerCol[t->owner])) return f;
	for (k = 0; k < w->nHatch; k++) {
		const uint16_t *h; D3grFrame *o; int i;
		if (w->hatch[k].set != t->set) continue;
		if (!(h = w->hatch[k].hole[frame])) return f;
		if (!w->hatch[k].own[frame] && !(w->hatch[k].own[frame] = calloc(7, sizeof(D3grFrame)))) return f;
		o = &w->hatch[k].own[frame][t->owner - 2];
		if (!o->pixels) {
			uint8_t *p = malloc((size_t)f->w * f->h);
			if (!p) return f;
			memcpy(p, f->pixels, (size_t)f->w * f->h);
			for (i = 1; i <= h[0]; i++) p[h[i]] = (uint8_t)c;
			*o = *f; o->pixels = p; o->runs = NULL;
		}
		return o;
	}
	return f;
}

void worldFree(World *w)
{
	{
		int k, f, o;
		for (k = 0; k < w->nHatch; k++) {
			for (f = 0; f < w->hatch[k].set->count; f++) {
				free(w->hatch[k].hole[f]);
				if (w->hatch[k].own[f]) for (o = 0; o < 7; o++) { free((void *)w->hatch[k].own[f][o].pixels); free(w->hatch[k].own[f][o].runs); }
				free(w->hatch[k].own[f]);
			}
			free(w->hatch[k].hole); free(w->hatch[k].own);
		}
		w->nHatch = 0;
	}
	int a; uint32_t i;
	for (a = 0; a < 2; a++) {
		if (w->set[a]) for (i = 0; i < w->res[a].count; i++) if (w->parsed[a][i] == 1) d3grFree(&w->set[a][i]);
		free(w->set[a]); free(w->parsed[a]);
		if (w->res[a].data) resClose(&w->res[a]);
	}
	if (w->mapArchive.data) resClose(&w->mapArchive);
	for (a = 0; a < w->nCut; a++) { free((void *)w->cut[a].pixels); free(w->cut[a].runs); }
	free(w->cut); free(w->carrier);
	free(w->mapFile); free(w->cell); free(w->thing); free(w->building); free(w->blocked); free(w->ground); free(w->under); free(w->plant); free(w->order);
	memset(w, 0, sizeof *w);
}
