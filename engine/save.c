/* Saved games (save.h). Layout: "RTSV", u32 version, then chunks of u32 tag, u32 size, data:
 * INFO, HALL, and when playing WRLD (sizes, then the blocked, ground and plant grids), THNG (the
 * things, each sprite set as archive and entry), SIM (the Sim record without its pointers), UNIT,
 * OCC, LEFT, BTIM, BHP, ITEM, IAMT, AI, WAVE, FOG (squares explored), VICT, GHST. Files are
 * written in the machine's own byte order: they go back into the same build. */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "save.h"

#define SAVE_VERSION 44                /* 44: each vehicle's own work times in the rules; 43: without the Weed's and Fiend's rest; 42: with it; 41: War Wind's creatures (thief, scream, cloud, ring); 40: War Wind's wrecks; 39: War Wind's Ferry; 38: the difficulty's change to damage (War Wind); 37: a map of one's own by its full path; 36: the players persons play (network play); 35: units the map put on one square; 34: War Wind II's computer players as the game runs them; 33: War Wind II's last spells (Pathfinder, The Eye, Earth Form, joined casters, Nature Seeing and Worldly Sight); 32: War Wind II's Berserk and Explore; 31: War Wind II's Burrower in the ground; 30: War Wind II's tamers, tamed animals and mounts; 29: War Wind II's fliers (in the air, taking off, landing) and vehicles unloading; 28: War Wind II's sides of the players (Repair, Take resources, Buy influence, Hire); 27: War Wind II's traders and what single maps tell units (a unit's route and wandering); 26: War Wind II's spells (a unit's magic skill and the spells on it, the players' spell levels); 25: War Wind II's machines (the one a builder works on); 24: War Wind II's walls, roads and bridges, and where a thing made during play is drawn (ox, oy); 23: what a War Wind II builder lays (the laid things' numbers); 22: War Wind II's use of carried things (rage, thrown bombs); 21: War Wind II's leaders and kept units between maps; 20: what a map forbids; 19: War Wind II's missions (notes, who has to live, map 23's parts); 18: War Wind II's stances; 17: four places for carried things; 16: War Wind II's campaign goals; 15: War Wind II's research and a unit's trainings; 14: War Wind II's supplies and butanium; 13: names from the Hall; 12: more events for sound; 11: a scenario's setup; 2: units and heroes carry bio-upgrades; 3: alliances; 4: the human player; 5: mission scripts; 6: wandering creatures; 7: spell effects; 8: drones; 9: the computer's barges; 10: the Inns' strategies */
#define TAG(a, b, c, d) ((uint32_t)(a) | (uint32_t)(b) << 8 | (uint32_t)(c) << 16 | (uint32_t)(d) << 24)

typedef struct { int32_t x, y; int16_t arc; uint16_t entry; uint16_t frame; int16_t ox, oy; uint8_t kind, type, owner, mirror, hidden; } SavedThing;

static int put(FILE *f, uint32_t tag, const void *data, size_t size)
{
	uint32_t h[2] = { tag, (uint32_t)size };
	return fwrite(h, sizeof h, 1, f) == 1 && (!size || fwrite(data, size, 1, f) == 1) ? 0 : -1;
}

/* The next chunk must be `tag` of exactly `size` bytes. */
static int get(FILE *f, uint32_t tag, void *data, size_t size)
{
	uint32_t h[2];
	if (fread(h, sizeof h, 1, f) != 1 || h[0] != tag || h[1] != size) return -1;
	return !size || fread(data, size, 1, f) == 1 ? 0 : -1;
}

/* A sprite set as (archive, entry): the world parses one per archive entry into set[arc]. */
static void setCode(const World *w, const D3gr *p, int16_t *arc, uint16_t *entry)
{
	int a;
	*arc = -1; *entry = 0;
	for (a = 0; a < 2 && p; a++)
		if (w->set[a] && p >= w->set[a] && p < w->set[a] + w->res[a].count) { *arc = (int16_t)a; *entry = (uint16_t)(p - w->set[a]); return; }
}

int saveWrite(const char *path, const SaveInfo *info, const Hall *hall, const World *w, const Sim *s,
              const Fog *fg, const Ai *ai, const Victory *v, const void *ghost, size_t ghostSize)
{
	FILE *f = fopen(path, "wb");
	uint32_t ver = SAVE_VERSION; int ok = 0, i;
	size_t sq;
	if (!f) return -1;
	ok |= fwrite("RTSV", 4, 1, f) != 1 || fwrite(&ver, 4, 1, f) != 1;
	ok |= put(f, TAG('I','N','F','O'), info, sizeof *info);
	ok |= put(f, TAG('H','A','L','L'), hall, sizeof *hall);
	if (info->stage == SAVE_PLAYING) {
		int32_t dims[4] = { w->gw, w->gh, w->nThing, s->nUnit };
		SavedThing *t;
		Sim copy = *s;
		Ai acopy = *ai;
		sq = (size_t)w->gw * (size_t)w->gh;
		ok |= put(f, TAG('W','R','L','D'), dims, sizeof dims);
		ok |= put(f, TAG('B','L','K','D'), w->blocked, sq);
		ok |= put(f, TAG('G','R','N','D'), w->ground, sq);
		ok |= put(f, TAG('P','L','N','T'), w->plant, sq * sizeof *w->plant);
		if (!(t = calloc((size_t)w->nThing + 1, sizeof *t))) { fclose(f); return -1; }
		for (i = 0; i < w->nThing; i++) {
			const Thing *th = &w->thing[i];
			t[i].x = th->x; t[i].y = th->y; t[i].frame = th->frame; t[i].kind = th->kind; t[i].type = th->type; t[i].ox = th->ox; t[i].oy = th->oy;
			t[i].owner = th->owner; t[i].mirror = th->mirror; t[i].hidden = th->hidden;
			setCode(w, th->set, &t[i].arc, &t[i].entry);
		}
		ok |= put(f, TAG('T','H','N','G'), t, (size_t)w->nThing * sizeof *t);
		free(t);
		copy.world = NULL; copy.left = NULL; copy.btimer = NULL; copy.bhp = NULL; copy.item = NULL;
		copy.itemAmt = NULL; copy.unit = NULL; copy.occ = NULL; copy.detect = NULL;
		ok |= put(f, TAG('S','I','M',' '), &copy, sizeof copy);
		ok |= put(f, TAG('U','N','I','T'), s->unit, (size_t)s->nUnit * sizeof *s->unit);
		ok |= put(f, TAG('O','C','C',' '), s->occ, sq * sizeof *s->occ);
		ok |= put(f, TAG('L','E','F','T'), s->left, sq);
		ok |= put(f, TAG('B','T','I','M'), s->btimer, (size_t)w->nThing * sizeof *s->btimer);
		ok |= put(f, TAG('B','H','P',' '), s->bhp, (size_t)w->nThing * sizeof *s->bhp);
		ok |= put(f, TAG('I','T','E','M'), s->item, (size_t)w->nThing);
		ok |= put(f, TAG('I','A','M','T'), s->itemAmt, (size_t)w->nThing * sizeof *s->itemAmt);
		acopy.wave = NULL;
		ok |= put(f, TAG('A','I',' ',' '), &acopy, sizeof acopy);
		ok |= put(f, TAG('W','A','V','E'), ai->wave, (size_t)ai->capUnit);
		ok |= put(f, TAG('F','O','G',' '), fg->explored, sq);
		ok |= put(f, TAG('V','I','C','T'), v, sizeof *v);
		ok |= put(f, TAG('G','H','S','T'), ghost, ghostSize);
		{	/* War Wind's own computer player, when it runs a side: last, so a save without it reads as before */
			size_t n = ai1StateSize(s->nUnit); void *b = n ? malloc(n) : NULL;
			if (b) { ai1StateWrite(b, s->nUnit); ok |= put(f, TAG('A','I','1',' '), b, n); free(b); }
		}
	}
	ok |= fclose(f) != 0;
	return ok ? -1 : 0;
}

static FILE *openSave(const char *path)
{
	FILE *f = fopen(path, "rb");
	char magic[4]; uint32_t ver;
	if (!f) return NULL;
	if (fread(magic, 4, 1, f) != 1 || memcmp(magic, "RTSV", 4) || fread(&ver, 4, 1, f) != 1 || ver != SAVE_VERSION) { fclose(f); return NULL; }
	return f;
}

int saveReadInfo(const char *path, SaveInfo *info, Hall *hall)
{
	FILE *f = openSave(path);
	int r;
	if (!f) return -1;
	r = get(f, TAG('I','N','F','O'), info, sizeof *info) || get(f, TAG('H','A','L','L'), hall, sizeof *hall);
	fclose(f);
	info->map[sizeof info->map - 1] = 0; info->clan[sizeof info->clan - 1] = 0;
	info->tag[sizeof info->tag - 1] = 0;
	if (info->player < 1 || info->player > 8) info->player = 1;
	return r ? -1 : 0;
}

int saveReadState(const char *path, World *w, Sim *s, Fog *fg, Ai *ai, Victory *v, void *ghost, size_t ghostSize)
{
	FILE *f = openSave(path);
	SaveInfo info; static Hall hall;
	int32_t dims[4]; size_t sq; int i, r = -1;
	SavedThing *t = NULL;
	Sim keep; Ai akeep;
	if (!f) return -1;
	if (get(f, TAG('I','N','F','O'), &info, sizeof info) || get(f, TAG('H','A','L','L'), &hall, sizeof hall) || info.stage != SAVE_PLAYING) goto out;
	if (get(f, TAG('W','R','L','D'), dims, sizeof dims) || dims[0] != w->gw || dims[1] != w->gh || dims[2] < 0 || dims[2] > w->capThing || dims[3] < 0 || dims[3] > s->capUnit) goto out;
	sq = (size_t)w->gw * (size_t)w->gh;
	simPathsForget();                                   /* the land and the units are about to be other ones */
	if (get(f, TAG('B','L','K','D'), w->blocked, sq) || get(f, TAG('G','R','N','D'), w->ground, sq) ||
	    get(f, TAG('P','L','N','T'), w->plant, sq * sizeof *w->plant)) goto out;
	if (!(t = calloc((size_t)dims[2] + 1, sizeof *t)) || get(f, TAG('T','H','N','G'), t, (size_t)dims[2] * sizeof *t)) goto out;
	for (i = 0; i < dims[2]; i++) {
		Thing *th = &w->thing[i];
		const D3gr *set = t[i].arc >= 0 ? worldSet(w, t[i].arc, t[i].entry) : NULL;
		th->x = t[i].x; th->y = t[i].y; th->frame = t[i].frame; th->kind = t[i].kind; th->type = t[i].type; th->ox = t[i].ox; th->oy = t[i].oy;
		th->owner = t[i].owner; th->mirror = t[i].mirror; th->hidden = t[i].hidden;
		if (set || t[i].arc < 0) th->set = set;
		if (i >= w->nThing) w->order[i] = i;
	}
	w->nThing = dims[2];
	worldIndexBuildings(w);
	worldSortDepth(w);
	keep = *s;
	{	/* the sim, whole; one saved before the Battle Cry's field came (the struct's last) is shorter and loads with none sounding */
		uint32_t h[2];
		if (fread(h, sizeof h, 1, f) != 1 || h[0] != TAG('S','I','M',' ') || h[1] > sizeof *s || h[1] < offsetof(Sim, cryUntil) || fread(s, h[1], 1, f) != 1) { *s = keep; goto out; }
		if (h[1] < sizeof *s) memset(s->cryUntil, 0, sizeof s->cryUntil);
	}
	s->world = keep.world; s->left = keep.left; s->btimer = keep.btimer; s->bhp = keep.bhp; s->item = keep.item;
	s->itemAmt = keep.itemAmt; s->unit = keep.unit; s->occ = keep.occ; s->detect = keep.detect; s->capUnit = keep.capUnit;
	if (s->nUnit != dims[3]) goto out;
	if (get(f, TAG('U','N','I','T'), s->unit, (size_t)s->nUnit * sizeof *s->unit) ||
	    get(f, TAG('O','C','C',' '), s->occ, sq * sizeof *s->occ) ||
	    get(f, TAG('L','E','F','T'), s->left, sq) ||
	    get(f, TAG('B','T','I','M'), s->btimer, (size_t)w->nThing * sizeof *s->btimer) ||
	    get(f, TAG('B','H','P',' '), s->bhp, (size_t)w->nThing * sizeof *s->bhp) ||
	    get(f, TAG('I','T','E','M'), s->item, (size_t)w->nThing) ||
	    get(f, TAG('I','A','M','T'), s->itemAmt, (size_t)w->nThing * sizeof *s->itemAmt)) goto out;
	akeep = *ai;
	if (get(f, TAG('A','I',' ',' '), ai, sizeof *ai)) { *ai = akeep; goto out; }
	ai->wave = akeep.wave; ai->capUnit = akeep.capUnit; ai->region = akeep.region; ai->regionTick = 0;
	if (get(f, TAG('W','A','V','E'), ai->wave, (size_t)ai->capUnit) ||
	    get(f, TAG('F','O','G',' '), fg->explored, sq) ||
	    get(f, TAG('V','I','C','T'), v, sizeof *v) ||
	    get(f, TAG('G','H','S','T'), ghost, ghostSize)) goto out;
	{	/* War Wind's own computer player, if the save has it: else those sides start thinking afresh */
		uint32_t h[2]; void *b;
		if (fread(h, sizeof h, 1, f) == 1 && h[0] == TAG('A','I','1',' ') && h[1] && (b = malloc(h[1]))) {
			if (fread(b, h[1], 1, f) == 1) ai1StateRead(b, h[1], s->nUnit);
			free(b);
		}
	}
	r = 0;
out:
	free(t);
	fclose(f);
	return r;
}
