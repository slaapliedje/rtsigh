/* Fill a World from War Wind II's own files (docs/formats.md, "War Wind II levels"). The drawing
 * rules are the ones checked against the running game on Badlands; tools/map2render.c follows the
 * same rules for PNG output.
 *
 * What differs from War Wind 1's maps: the terrain cells are 96 x 96 pictures with their own
 * transitions (cut here into the engine's 48-pixel cells), every object names its own sprite,
 * and plants, rocks and creeks are a frame number on the square. Units, vehicles and buildings
 * keep the map's type numbers: units and vehicles share one list (0-104, sprite RES.001 7 + type,
 * a recoloured copy every 104 entries), buildings have their own (0-44, sprite 423 + type, a copy
 * every 45). */
#include "world.h"
#include "../src/warmap2.h"
#include "ww2exe.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CELL2 96                       /* a War Wind II terrain cell, pixels */
#define FEATURE_DX 4                   /* square features stand this far left and up of their square */
#define FEATURE_DY 9

static int fail(char *err, int n, const char *msg, const char *arg)
{
	snprintf(err, (size_t)n, msg, arg);
	return -1;
}

/* The game's data folder under dir: DATA in the GOG copy; other spellings for copies made by hand. */
static int openData(const char *dir, const char *name, Res *r, char *path, size_t n)
{
	static const char *const sub[] = { "DATA", "Data", "data" };
	int i;
	for (i = 0; i < 3; i++) {
		snprintf(path, n, "%s/%s/%s", dir, sub[i], name);
		if (!resOpen(r, path)) return 0;
	}
	return -1;
}

int worldIsWW2(const char *dir)
{
	static const char *const exe[] = { "WARWIND2.EXE", "warwind2.exe", "WarWind2.exe" };
	char path[1024]; int i; FILE *f;
	for (i = 0; i < 3; i++) {
		snprintf(path, sizeof path, "%s/%s", dir, exe[i]);
		if ((f = fopen(path, "rb"))) { fclose(f); return 1; }
	}
	return 0;
}

static Thing *addThing(World *w, int x, int y, int kind, unsigned type, unsigned owner, const D3gr *set, unsigned frame)
{
	Thing *t;
	if (!set || !set->count || frame >= set->count || w->nThing >= w->capThing) return NULL;
	t = &w->thing[w->nThing++];
	t->x = x * WORLD_SQ; t->y = y * WORLD_SQ;
	t->set = set; t->frame = (uint16_t)frame;
	t->kind = (uint8_t)kind; t->type = (uint8_t)(type < 255 ? type : 255); t->owner = (uint8_t)owner;
	return t;
}

/* The four 48 x 48 quarters of a 96 x 96 terrain picture, as frames of their own. */
static int cutCell(World *w, const D3grFrame *f, D3grFrame *out)
{
	int q, x, y;
	for (q = 0; q < 4; q++) {
		uint8_t *px = calloc(WORLD_TILE * WORLD_TILE, 1);
		int qx = (q & 1) * WORLD_TILE, qy = (q >> 1) * WORLD_TILE;
		if (!px) return -1;
		for (y = 0; y < WORLD_TILE; y++)
			for (x = 0; x < WORLD_TILE; x++) {
				int fx = qx + x - f->x, fy = qy + y - f->y;
				if (f->pixels && fx >= 0 && fy >= 0 && fx < f->w && fy < f->h) px[y * WORLD_TILE + x] = f->pixels[fy * f->w + fx];
			}
		memset(&out[q], 0, sizeof out[q]);
		out[q].w = out[q].h = WORLD_TILE; out[q].pixels = px;
	}
	(void)w;
	return 0;
}

static int byDepth(const Thing *p, const Thing *q)
{
	if (p->y != q->y) return p->y < q->y ? -1 : 1;
	return p->x < q->x ? -1 : p->x > q->x;
}

/* By depth, those of one square in the order they were added (ground, plant, object, roof): a
 * merge sort of our own, as in the War Wind 1 loader, so that every C library gives one order. */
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

int worldLoadWW2(World *w, const char *dir, const char *map, char *err, int errlen)
{
	char path[1024]; const char *colon; const uint8_t *md; uint32_t msize, pos; int i, x, y, nobj = 0;
	Warmap2 m; Warmap2Object o; const D3gr *pal, *tiles[3];
	int *cutOf[3] = { NULL, NULL, NULL };                 /* per tile set and frame: its first quarter in w->cut, -1 not cut yet */
	uint8_t *slotClass = NULL, *slotType = NULL; unsigned maxSlot = 0;
	memset(w, 0, sizeof *w);
	w->game = 2;
	if (openData(dir, "RES.001", &w->res[0], path, sizeof path)) return fail(err, errlen, "cannot open RES.001 under %s", dir);
	if (openData(dir, "RES.008", &w->res[1], path, sizeof path)) return fail(err, errlen, "cannot open RES.008 under %s", dir);
	if (!(pal = worldSet(w, 0, 0)) || !pal->palette) return fail(err, errlen, "%s", "RES.001 entry 0 is not a palette");
	for (i = 0; i < 768; i++) w->palette[i] = (uint8_t)(pal->palette[i] << 2);

	colon = strrchr(map, ':');
	if (worldGiven.data) {                         /* worldLoadBytes: the map is in memory */
		w->mapFile = malloc(worldGiven.size ? worldGiven.size : 1);
		if (!w->mapFile) return fail(err, errlen, "%s", "out of memory");
		memcpy(w->mapFile, worldGiven.data, worldGiven.size);
		md = w->mapFile; msize = worldGiven.size;
	} else if (colon && colon[1] >= '0' && colon[1] <= '9' && !worldMapIsPath(map)) {
		char name[512];
		snprintf(name, sizeof name, "%.*s", (int)(colon - map), map);
		if (openData(dir, name, &w->mapArchive, path, sizeof path)) return fail(err, errlen, "cannot open %s", name);
		if (!(md = resEntry(&w->mapArchive, (uint32_t)atoi(colon + 1), &msize))) return fail(err, errlen, "no map %s", map);
	} else {
		static const char *const sub[] = { "DATA", "Data", "data" };
		FILE *f = NULL;
		if (worldMapIsPath(map)) { snprintf(path, sizeof path, "%s", map); f = fopen(path, "rb"); }
		for (i = 0; i < 3 && !f && !worldMapIsPath(map); i++) { snprintf(path, sizeof path, "%s/%s/%s", dir, sub[i], map); f = fopen(path, "rb"); }
		if (!f) return fail(err, errlen, "cannot open %s", map);
		fseek(f, 0, SEEK_END); msize = (uint32_t)ftell(f); fseek(f, 0, SEEK_SET);
		w->mapFile = malloc(msize ? msize : 1);
		if (!w->mapFile || fread(w->mapFile, 1, msize, f) != msize) { fclose(f); return fail(err, errlen, "cannot read %s", path); }
		fclose(f);
		md = w->mapFile;
	}
	if (warmap2Parse(&m, md, msize)) return fail(err, errlen, "%s is not a War Wind II map", map);
	snprintf(w->title, sizeof w->title, "%.63s", m.title[0] ? m.title : map);
	w->markX = w->markY = w->startX = w->startY = -1;

	/* terrain: each 96 x 96 cell as four of the engine's cells */
	for (i = 0; i < 3; i++) {
		if (!(tiles[i] = worldSet(w, 1, 3 * m.climate + (unsigned)i))) return fail(err, errlen, "%s", "RES.008 lacks a terrain set");
		if (!(cutOf[i] = malloc(sizeof *cutOf[i] * tiles[i]->count))) return fail(err, errlen, "%s", "out of memory");
		for (x = 0; x < tiles[i]->count; x++) cutOf[i][x] = -1;
		w->nCut += 4 * tiles[i]->count;
	}
	w->cut = calloc((size_t)w->nCut, sizeof *w->cut);
	w->cw = 2 * WARMAP2_W; w->ch = 2 * WARMAP2_H;
	w->pw = w->cw * WORLD_TILE; w->ph = w->ch * WORLD_TILE;
	w->cell = calloc((size_t)w->cw * w->ch, sizeof *w->cell);
	if (!w->cut || !w->cell) return fail(err, errlen, "%s", "out of memory");
	w->nCut = 0;
	for (y = 0; y < WARMAP2_H; y++)
		for (x = 0; x < WARMAP2_W; x++) {
			unsigned frame, set; int q;
			warmap2Cell(&m, x, y, &frame, &set);
			if (set > 2 || frame >= tiles[set]->count) continue;
			if (cutOf[set][frame] < 0) {
				if (cutCell(w, &tiles[set]->frame[frame], &w->cut[w->nCut])) return fail(err, errlen, "%s", "out of memory");
				cutOf[set][frame] = w->nCut; w->nCut += 4;
			}
			for (q = 0; q < 4; q++) w->cell[(2 * y + (q >> 1)) * w->cw + 2 * x + (q & 1)].base = &w->cut[cutOf[set][frame] + q];
		}
	for (i = 0; i < 3; i++) free(cutOf[i]);

	w->gw = WARMAP2_GW; w->gh = WARMAP2_GH;
	w->blocked = calloc((size_t)w->gw * w->gh, 1);
	w->ground = calloc((size_t)w->gw * w->gh, 1);
	w->under = calloc((size_t)w->gw * w->gh, 1);
	w->plant = malloc(sizeof *w->plant * (size_t)w->gw * w->gh);
	if (!w->blocked || !w->ground || !w->plant) return fail(err, errlen, "%s", "out of memory");
	for (i = 0; i < w->gw * w->gh; i++) w->plant[i] = -1;

	for (pos = 0; warmap2NextObject(&m, &pos, &o); ) { nobj++; if (o.slot > maxSlot) maxSlot = o.slot; }
	w->capThing = 2 * nobj + WARMAP2_GW * WARMAP2_GH + WORLD_SPARE;
	w->thing = calloc((size_t)w->capThing, sizeof *w->thing);
	w->building = calloc((size_t)w->capThing, sizeof *w->building);
	slotClass = calloc((size_t)maxSlot + 1, 1); slotType = calloc((size_t)maxSlot + 1, 1);
	if (!w->thing || !w->building || !slotClass || !slotType) { free(slotClass); free(slotType); return fail(err, errlen, "%s", "out of memory"); }

	/* plants, rocks and creek pieces: a frame of the climate's feature set on the square */
	{
		const D3gr *feat = worldSet(w, 1, WARMAP2_FEATURES + m.climate);
		for (y = 0; y < WARMAP2_GH && feat; y++)
			for (x = 0; x < WARMAP2_GW; x++) {
				unsigned f = warmap2SquareFeature(&m, x, y);
				Thing *t;
				if (f == WARMAP2_NOFEATURE || !(t = addThing(w, x, y, THING_PLANT, 255, 0, feat, f))) continue;
				t->ox = WORLD_ANCHOR_X - FEATURE_DX; t->oy = WORLD_ANCHOR_Y - FEATURE_DY;
			}
	}
	for (pos = 0; warmap2NextObject(&m, &pos, &o); ) {
		const D3gr *set = worldSet(w, o.archive == 8, o.entry);
		Thing *t;
		if (o.slot <= maxSlot) { slotClass[o.slot] = (uint8_t)o.cls; slotType[o.slot] = (uint8_t)(o.type < 255 ? o.type : 255); }
		if (o.archive != 1 && o.archive != 8) continue;
		switch (o.cls) {
		case 1: case 2:                                     /* units and vehicles: one list of types */
			if ((t = addThing(w, (int)o.x, (int)o.y, THING_UNIT, o.type, o.owner, set, o.frame))) {
				t->stance = o.rec[496] & 3;                 /* its stance (16 bits at +496) */
				t->sells = (o.rec[486] | o.rec[487]) != 0;  /* it offers Purchase (0x487e60, bit 26) */
				t->must = o.rec[341] >> 6 & 1;              /* bit 30 of the second flag word (+338): it has to live (0x44f000) */
				t->air = o.rec[92] >> 5 & 1;                /* bit 21 of the first (+90): in the air */
				t->face = (uint8_t)(1 + (o.rec[238] & 7));   /* the way it faces (32 bits at +238): 4, south, for all but the Viper's 3 */
				if (o.rec[406] && w->nNote < WORLD_NOTES) { /* what it has to say: up to 80 letters at +406 (0x46d8f0) */
					int n = 0;
					while (n < WORLD_NOTE_LEN && o.rec[406 + n]) { w->note[w->nNote][n] = (char)o.rec[406 + n]; n++; }
					w->note[w->nNote][n] = 0;
					t->note = (uint8_t)++w->nNote;
				}
			}
			break;
		case 3:
			/* frames 0-2 are the base (ruined, damaged, whole), 3-4 the roof over it (ruined, whole):
			 * the map names the base, the game adds the roof */
			if (!addThing(w, (int)o.x, (int)o.y, THING_BUILDING, o.type, o.owner, set, o.frame)) break;
			if (o.frame == 2 && set->count > 4 && set->frame[4].pixels) addThing(w, (int)o.x, (int)o.y, THING_FEATURE, WORLD_WW2_ROOF, o.owner, set, 4);
			break;
		case 6:                                             /* walls, pipes, dirt: 24-pixel pieces drawn where they are */
			if (o.type >= WW2_TRIP && o.type <= WW2_ALARM) {   /* a mine or an alarm set on the map: live (sim.c, "mines and alarms") */
				if ((t = addThing(w, (int)o.x, (int)o.y, THING_WALL, o.type, o.owner, set, o.type))) { t->ox = WORLD_ANCHOR_X; t->oy = WORLD_ANCHOR_Y; }
				break;
			}
			if (o.type >= WW2_BARRICADE && o.type <= WW2_ROAD_YAVAUN) {   /* a wall or road piece (sim.c, "walls, roads and bridges") */
				if ((t = addThing(w, (int)o.x, (int)o.y, THING_WALL, o.type, o.owner, set, o.frame))) { t->ox = WORLD_ANCHOR_X; t->oy = WORLD_ANCHOR_Y; }
				break;
			}
			if ((t = addThing(w, (int)o.x, (int)o.y, THING_FEATURE, WORLD_WW2_GROUND, o.owner, set, o.frame))) { t->ox = WORLD_ANCHOR_X; t->oy = WORLD_ANCHOR_Y; }
			break;
		case 4: case 5:                                     /* a bridge, a control bridge: 2 x 2 squares from here */
			addThing(w, (int)o.x, (int)o.y, THING_BRIDGE, o.cls, o.owner, set, o.frame);
			break;
		case 7: {                                           /* things to carry (RES.001 entry 846, a frame a kind) */
			/* the kind of one lying about is its picture: the game makes that its type when it is
			 * picked up (0x4326c0), and on nine maps the type is wrong; of one carried, the type */
			int held = (o.rec[90] & 0x20) != 0; unsigned kind = held ? o.type : o.frame;
			if (kind == 11) break;                          /* Fog Devices: the game takes them off every map (0x40c9f0) */
			if (!(t = addThing(w, (int)o.x, (int)o.y, THING_FEATURE, WORLD_WW2_ITEM, 0, set, kind))) break;
			t->ox = WORLD_ANCHOR_X; t->oy = WORLD_ANCHOR_Y;
			if (held) t->kind = THING_GONE;
			break;
		}
		default:                                            /* anything else: shown as the map draws it */
			addThing(w, (int)o.x, (int)o.y, THING_FEATURE, WORLD_WW2_OTHER, o.owner, set, o.frame);
			break;
		}
	}
	/* the ground as the game's own tables have it (ww2exe.h): water, and what nothing walks over */
	{
		static unsigned char tile[3][WW2_TILE_FRAMES * 16], feat[WW2_FEATURES];
		char exe[1024];
		unsigned art[4];
		if (!ww2ExeFind(dir, exe, sizeof exe) && !ww2ExeBuildingArt(exe, art) && m.climate < 4) w->buildingArt = (uint16_t)art[m.climate];
		if (!ww2ExeFind(dir, exe, sizeof exe) && !ww2ExeGround(exe, tile, feat))
			for (y = 0; y < w->gh; y++)
				for (x = 0; x < w->gw; x++) {
					unsigned frame, set, f = warmap2SquareFeature(&m, x, y); int g;
					warmap2Cell(&m, x / 4, y / 4, &frame, &set);
					g = set < 3 && frame < WW2_TILE_FRAMES ? tile[set][frame * 16 + (y & 3) * 4 + (x & 3)] : 1;
					if (g == 2) w->ground[y * w->gw + x] |= GROUND_WATER;
					if (!g || (f < WW2_FEATURES && !feat[f])) w->blocked[y * w->gw + x] = 1;
					if (!set && f >= 27 && (f >= WW2_FEATURES || feat[f])) w->under[y * w->gw + x] |= WORLD_UNDER_BRIDGE;   /* 0x47cbe0 with -10: the picture is of set 0, nothing grows there that stops a unit */
				}
		else fprintf(stderr, "rtsigh: no ground tables in WARWIND2.EXE, every square is open land\n");
	}
	for (i = 0; i < w->gw * w->gh; i++)                   /* the trees: walked through, and cut for resources */
		if (warmap2SquareFeature(&m, i % w->gw, i / w->gw) < WW2_TREES) w->ground[i] |= GROUND_FOREST;
	for (i = 0; i < w->gw * w->gh; i++) {                 /* butanium in the ground: where a Butanium Synth or Refinery goes */
		unsigned f = warmap2SquareFeature(&m, i % w->gw, i / w->gw);
		if (f >= WW2_BUTANIUM0 && f <= WW2_BUTANIUM1) w->ground[i] |= GROUND_BUTANIUM;
	}
	w->startX = m.startX; w->startY = m.startY; w->bring2 = m.bring;
	memcpy(w->forbid2, m.forbid, sizeof w->forbid2);
	memset(w->plan2, 0, sizeof w->plan2);
	if (m.plan) { int j, k; for (j = 0; j < 36; j++) for (k = 0; k < 30; k++) { const uint8_t *q = m.plan + 4 * (30 * j + k); w->plan2[j][k] = (int32_t)((uint32_t)q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16 | (uint32_t)q[3] << 24); } }
	w->markX = m.endX; w->markY = m.endY;                 /* the end marker: where a mission's leader, units or things are to be brought */
	for (i = 0; i < 8; i++) {
		w->slotStance[i + 1] = m.stance[i]; w->slotProduction[i + 1] = m.production[i]; w->slotType[i + 1] = m.type[i];
		w->startResources[i + 1] = m.resources[i] <= 1000000 ? (long)m.resources[i] : 0;
		w->startButanium[i + 1] = m.butanium[i] <= 1000000 ? (long)m.butanium[i] : 0;
		w->startInfluence[i + 1] = m.influence[i] <= 1000000 ? (long)m.influence[i] : 0;
		w->startSupplies[i + 1] = m.supplies[i] <= 1000000 ? (long)m.supplies[i] : 0;
	}
	for (i = 0; i < w->gw * w->gh; i++)                   /* the land itself, for when a bridge or a wall goes */
		w->under[i] |= (uint8_t)((w->ground[i] & GROUND_WATER ? WORLD_UNDER_WATER : 0) | (w->blocked[i] ? WORLD_UNDER_BLOCKED : 0));
	w->pieceEntry2 = (uint16_t)(WARMAP2_FEATURES + m.climate);
	/* walls, roads and bridges as the map has them: a barricade's square is shut, a fence's and
	 * a road's are marked, a bridge's four are land (a control bridge's while it is out: frame 1) */
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		int k = (t->y / WORLD_SQ) * w->gw + t->x / WORLD_SQ, dx, dy;
		if (t->kind == THING_WALL && t->type == WW2_BARRICADE) w->blocked[k] = 1;
		else if (t->kind == THING_WALL && t->type == WW2_FENCE) w->ground[k] |= GROUND_OFFWALL;
		else if (t->kind == THING_WALL && (t->type == WW2_ROAD_HUMAN || t->type == WW2_ROAD_YAVAUN)) w->ground[k] |= GROUND_ROCKROAD;
		else if (t->kind == THING_BRIDGE && (t->type == WW2_BRIDGE || t->frame))
			for (dy = 0; dy < 2; dy++)
				for (dx = 0; dx < 2; dx++) {
					int x = t->x / WORLD_SQ + dx, y = t->y / WORLD_SQ + dy;
					if (x < w->gw && y < w->gh) { w->blocked[y * w->gw + x] = 0; w->ground[y * w->gw + x] &= (uint8_t)~GROUND_WATER; }
				}
	}
	/* a square under a building is the building's: the map names the object standing on each */
	for (i = 0; i < w->gw * w->gh; i++) {
		unsigned slot = (unsigned)(m.squares[6 * i] | m.squares[6 * i + 1] << 8);
		if (!slot || slot > maxSlot) continue;
		if (slotClass[slot] == 3) w->blocked[i] = 1;   /* a bridge piece covers 2 x 2 squares: land to walk on (boats do not pass under: assumed, as in War Wind) */
	}
	free(slotClass); free(slotType);
	if (sortThings(w->thing, w->nThing)) return fail(err, errlen, "%s", "out of memory");
	for (i = 0; i < w->nThing; i++)
		if (w->thing[i].kind == THING_PLANT) w->plant[(w->thing[i].y / WORLD_SQ) * w->gw + w->thing[i].x / WORLD_SQ] = (int32_t)i;
	/* Who starts aboard what: a vehicle's record names up to four units inside it (u32 at +190,
	 * +194, +198, +202) and a mount's its rider (+492, type 24 only). Such a unit has bit 0x20 of
	 * its flags (+90) set and stands in the map on a square the carrier covers (a big vehicle
	 * covers 2 x 2). Looked up now that the things have their final places. */
	if (!(w->carrier = malloc(sizeof *w->carrier * (size_t)w->capThing))) return fail(err, errlen, "%s", "out of memory");
	for (i = 0; i < w->capThing; i++) w->carrier[i] = -1;
	for (pos = 0; warmap2NextObject(&m, &pos, &o); ) {
		int k, n = o.cls == 2 ? 4 : o.cls == 1 && o.type == WW2_MOUNT ? 1 : 0, c = -1;
		for (i = 0; i < w->nThing && c < 0 && n; i++) {
			const Thing *t = &w->thing[i];
			if (t->kind == THING_UNIT && t->x == (int)o.x * WORLD_SQ && t->y == (int)o.y * WORLD_SQ && t->type == o.type && w->carrier[i] < 0) c = i;
		}
		for (k = 0; k < n && c >= 0; k++) {
			const uint8_t *f = o.rec + (o.cls == 2 ? 190 + 4 * k : 492);
			unsigned who = (unsigned)(f[0] | f[1] << 8 | f[2] << 16) | (unsigned)f[3] << 24;
			Warmap2Object p; uint32_t q; int found = 0, r = -1;
			if (!who) continue;
			for (q = 0; !found && warmap2NextObject(&m, &q, &p); ) found = p.slot == who;
			if (!found || p.cls != 1 || !(p.rec[90] & 0x20) || p.x < o.x || p.y < o.y || p.x > o.x + 1 || p.y > o.y + 1) continue;
			for (i = 0; i < w->nThing && r < 0; i++) {
				const Thing *t = &w->thing[i];
				if (i != c && t->kind == THING_UNIT && t->x == (int)p.x * WORLD_SQ && t->y == (int)p.y * WORLD_SQ && t->type == p.type && w->carrier[i] < 0) r = i;
			}
			if (r >= 0) w->carrier[r] = c;
		}
	}
	/* What a being starts with: the same four numbers of its record name the things it carries. */
	for (pos = 0; warmap2NextObject(&m, &pos, &o); ) {
		int k, c = -1;
		if (o.cls != 1 || !(o.rec[190] | o.rec[191] | o.rec[194] | o.rec[195] | o.rec[198] | o.rec[199] | o.rec[202] | o.rec[203])) continue;
		for (i = 0; i < w->nThing && c < 0; i++) {
			const Thing *t = &w->thing[i];
			if (t->kind == THING_UNIT && t->x == (int)o.x * WORLD_SQ && t->y == (int)o.y * WORLD_SQ && t->type == o.type) c = i;
		}
		for (k = 0; k < 4 && c >= 0; k++) {
			const uint8_t *f = o.rec + 190 + 4 * k;
			unsigned who = (unsigned)(f[0] | f[1] << 8 | f[2] << 16) | (unsigned)f[3] << 24;
			Warmap2Object p; uint32_t q; int found = 0, r = -1;
			if (!who) continue;
			for (q = 0; !found && warmap2NextObject(&m, &q, &p); ) found = p.slot == who;
			if (!found || p.cls != 7 || !(p.rec[90] & 0x20)) continue;
			for (i = 0; i < w->nThing && r < 0; i++) {
				const Thing *t = &w->thing[i];
				if (t->kind == THING_GONE && t->type == WORLD_WW2_ITEM && t->frame == p.type && t->x == (int)p.x * WORLD_SQ && t->y == (int)p.y * WORLD_SQ && w->carrier[i] < 0) r = i;
			}
			if (r >= 0) w->carrier[r] = c;
		}
	}
	worldIndexBuildings(w);
	if (!(w->order = malloc(sizeof *w->order * (size_t)w->capThing))) return fail(err, errlen, "%s", "out of memory");
	for (i = 0; i < w->nThing; i++) w->order[i] = i;
	{ static unsigned made = 0x40000000u; w->made = ++made; }
	return 0;
}
