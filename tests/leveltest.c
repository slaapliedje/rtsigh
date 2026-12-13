#define _GNU_SOURCE
#define _DEFAULT_SOURCE
/* leveltest WW1_DIR WW2_DIR SCRATCH_DIR: the map editor's file layer (src/level.c) on every map
 * of both games.
 *   - each map opens, and saved unchanged is the same file;
 *   - for each class of object on it, a copy of the first one added where it fits and taken away
 *     again leaves the file as it was, byte for byte;
 *   - a map with an added unit, saved outside the game's folders and loaded by its full path,
 *     has one thing more than the original (worldLoad). */
#include "../src/level.h"
#include "../engine/scenario.h"
#include "../src/res.h"
#include "../engine/world.h"
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static int failed, maps, adds;

static void bad(const char *map, const char *what)
{
	printf("FAIL %s: %s\n", map, what);
	failed++;
}

/* a place where every square t covers is on the map and free: 1 and x, y */
static int spot(const Level *l, const LevelTemplate *t, int *x, int *y)
{
	int sx, sy, k;
	for (sy = 10; sy < l->gh - 10; sy += 3)
		for (sx = 10; sx < l->gw - 10; sx += 3) {
			for (k = 0; k < t->nFoot; k++)
				if (levelSquareObject(l, sx + t->foot[k][0], sy + t->foot[k][1])) break;
			if (k == t->nFoot && !levelSquareObject(l, sx, sy)) { *x = sx; *y = sy; return 1; }
		}
	return 0;
}

static unsigned countObjects(const Level *l)
{
	uint32_t p = 0; unsigned n = 0;
	while (levelNextObject(l, &p)) n++;
	return n;
}

static void one(const char *name, const uint8_t *d, uint32_t size)
{
	Level l;
	uint32_t p = 0;
	unsigned id, n;
	int seen[256] = { 0 };
	char what[160];
	if (size < 6 || memcmp(d, "WARMAP", 6)) return;
	maps++;
	if (levelOpen(&l, d, size)) { bad(name, "does not open"); return; }
	if (l.size != size || memcmp(l.data, d, size)) bad(name, "not the same bytes when opened");
	n = countObjects(&l);
	while ((id = levelNextObject(&l, &p))) {
		LevelTemplate t;
		unsigned got;
		int x, y, cls, type;
		uint32_t q = p;
		if (levelObjectXY(&l, id, &x, &y, &cls, &type) || cls < 0 || cls > 255 || seen[cls]) continue;
		seen[cls] = 1;
		if (levelTemplate(&l, id, &t)) { snprintf(what, sizeof what, "object %u (class %d) is no template", id, cls); bad(name, what); continue; }
		if (!spot(&l, &t, &x, &y)) continue;
		if (!(got = levelAddObject(&l, &t, x, y, 1))) {
			if (l.game == 1 && t.sideBlock) continue;   /* its block of side records is full */
			snprintf(what, sizeof what, "a copy of class %d could not be added", cls); bad(name, what); continue;
		}
		adds++;
		if (countObjects(&l) != n + 1) { snprintf(what, sizeof what, "class %d: added, but %u objects, not %u", cls, countObjects(&l), n + 1); bad(name, what); }
		{ int ax, ay, ac, at;
		  if (levelObjectXY(&l, got, &ax, &ay, &ac, &at) || ax != x || ay != y || ac != cls || at != type || levelSquareObject(&l, x + (t.nFoot ? t.foot[0][0] : 0), y + (t.nFoot ? t.foot[0][1] : 0)) != got) {
			snprintf(what, sizeof what, "class %d: the copy is not where it was put", cls); bad(name, what); } }
		if (levelRemoveObject(&l, got)) { snprintf(what, sizeof what, "class %d: the copy could not be taken away", cls); bad(name, what); }
		if (l.size != size || memcmp(l.data, d, size)) { snprintf(what, sizeof what, "class %d: added and taken away, the file differs", cls); bad(name, what);
			levelFree(&l); levelOpen(&l, d, size); }
		p = q;
	}
	levelFree(&l);
}

static void archive(const char *dir, const char *sub, const char *file)
{
	char path[1024], name[1100];
	Res r;
	uint32_t i, size;
	snprintf(path, sizeof path, "%s/%s/%s", dir, sub, file);
	if (resOpen(&r, path)) { printf("FAIL cannot open %s\n", path); failed++; return; }
	for (i = 0; i < r.count; i++) {
		const uint8_t *d = resEntry(&r, i, &size);
		snprintf(name, sizeof name, "%s:%u", file, (unsigned)i);
		if (d) one(name, d, size);
	}
	resClose(&r);
}

static uint8_t *readAll(const char *path, uint32_t *size)
{
	FILE *f = fopen(path, "rb");
	uint8_t *d;
	if (!f) return NULL;
	fseek(f, 0, SEEK_END); *size = (uint32_t)ftell(f); fseek(f, 0, SEEK_SET);
	d = malloc(*size ? *size : 1);
	if (d && fread(d, 1, *size, f) != *size) { free(d); d = NULL; }
	fclose(f);
	return d;
}

static void folder(const char *dir, const char *sub)
{
	char path[1024], file[1300];
	DIR *dd;
	struct dirent *e;
	snprintf(path, sizeof path, "%s/%s", dir, sub);
	if (!(dd = opendir(path))) { printf("FAIL cannot list %s\n", path); failed++; return; }
	while ((e = readdir(dd))) {
		size_t n = strlen(e->d_name);
		uint32_t size;
		uint8_t *d;
		if (n < 5 || strcasecmp(e->d_name + n - 4, ".LVL")) continue;
		snprintf(file, sizeof file, "%s/%s", path, e->d_name);
		if (!(d = readAll(file, &size))) { bad(e->d_name, "cannot read"); continue; }
		one(e->d_name, d, size);
		free(d);
	}
	closedir(dd);
}

/* a unit added to map, saved to out and loaded from there by its full path */
static void loadBack(const char *dir, const char *data, const char *map, const char *out)
{
	World a, b;
	char err[256], path[1024], what[300];
	uint32_t size, p = 0;
	uint8_t *d;
	Level l;
	unsigned id, got = 0;
	int unitClass;
	snprintf(path, sizeof path, "%s/%s/%s", dir, data, map);
	if (!(d = readAll(path, &size)) || levelOpen(&l, d, size)) { bad(map, "cannot open for loading back"); free(d); return; }
	unitClass = l.game == 1 ? 2 : 1;
	while (!got && (id = levelNextObject(&l, &p))) {
		LevelTemplate t; int x, y, cls, type;
		if (levelObjectXY(&l, id, &x, &y, &cls, &type) || cls != unitClass || levelTemplate(&l, id, &t) || !spot(&l, &t, &x, &y)) continue;
		got = levelAddObject(&l, &t, x, y, 1);
	}
	if (!got) { bad(map, "no unit to copy"); levelFree(&l); free(d); return; }
	if (levelSave(&l, out)) { bad(out, "cannot save"); levelFree(&l); free(d); return; }
	if (worldLoad(&a, dir, map, err, sizeof err)) { bad(map, err); levelFree(&l); free(d); return; }
	if (worldLoad(&b, dir, out, err, sizeof err)) { bad(out, err); worldFree(&a); levelFree(&l); free(d); return; }
	if (b.nThing != a.nThing + 1) { snprintf(what, sizeof what, "loaded back by its path: %d things, not %d", b.nThing, a.nThing + 1); bad(map, what); }
	else printf("  %s with a unit more, saved and loaded back: %d things\n", map, b.nThing);
	worldFree(&a); worldFree(&b); levelFree(&l); free(d);
	remove(out);
}

static uint32_t unspace(uint8_t *d, uint32_t n)   /* spaces before a line's end taken out; the new length */
{
	uint32_t i, o = 0;
	for (i = 0; i < n; i++) {
		uint32_t j = i;
		while (j < n && d[j] == ' ') j++;
		if (j > i && (j == n || d[j] == '\r')) { i = j - 1; continue; }
		d[o++] = d[i];
	}
	return o;
}

/* War Wind's scenario files read and written again (the editor's players' page) are the same bytes */
static void scenarios(const char *dir, const char *scratch)
{
	char path[PATH_MAX + 64], out[PATH_MAX + 64], line[1024], mp[300];
	DIR *dd;
	struct dirent *e;
	int n = 0, same = 0;
	snprintf(path, sizeof path, "%s/Data/NETWORK", dir);
	snprintf(out, sizeof out, "%s/leveltest.wsc", scratch);
	if (!(dd = opendir(path))) { printf("FAIL cannot list %s\n", path); failed++; return; }
	while ((e = readdir(dd))) {
		size_t len = strlen(e->d_name);
		Scenario sc;
		FILE *f;
		uint32_t a, b;
		uint8_t *x, *y;
		if (len < 5 || strcasecmp(e->d_name + len - 4, ".WSC")) continue;
		snprintf(path, sizeof path, "%s/Data/NETWORK/%s", dir, e->d_name);
		mp[0] = 0;
		if ((f = fopen(path, "rb"))) {
			while (fgets(line, sizeof line, f)) if (!strncmp(line, "MapPath=", 8)) { line[strcspn(line, "\r\n")] = 0; snprintf(mp, sizeof mp, "%.290s", line + 8); }
			fclose(f);
		}
		n++;
		if (!scenarioReadPath(path, &sc) || scenarioWrite(out, &sc, mp)) { bad(e->d_name, "cannot read or write it again"); continue; }
		x = readAll(path, &a); y = readAll(out, &b);
		if (x && y) {                  /* allowed: spaces at a line's end (TAG87's names), and an [AI] section the file lacks (TAG68) */
			a = unspace(x, a); b = unspace(y, b);
			if (!memmem(x, a, "[AI]", 4) && memmem(y, b, "\r\n[AI]", 6)) b = (uint32_t)((uint8_t *)memmem(y, b, "\r\n[AI]", 6) - y);
		}
		if (x && y && a == b && !memcmp(x, y, a)) same++;
		else bad(e->d_name, "written again it is not the same bytes");
		free(x); free(y);
	}
	closedir(dd);
	remove(out);
	printf("  %d scenario files, %d written again the same\n", n, same);
}

int main(int argc, char **argv)
{
	char out[PATH_MAX + 32], scratch[PATH_MAX];
	if (argc < 4) { fprintf(stderr, "usage: leveltest WW1_DIR WW2_DIR SCRATCH_DIR\n"); return 2; }
	folder(argv[1], "Data/NETWORK");
	archive(argv[1], "Data/SCENARIO", "LEVELS.DAT");
	folder(argv[2], "DATA/NETWORK");
	archive(argv[2], "DATA/SCENARIO/LEVELS", "LEVELS.DAT");
	printf("  %d maps, %d objects added and taken away again\n", maps, adds);
	if (!realpath(argv[3], scratch)) { printf("FAIL no folder %s\n", argv[3]); return 1; }   /* a map of one's own is named by its full path */
	snprintf(out, sizeof out, "%s/leveltest1.lvl", scratch);
	loadBack(argv[1], "Data", "NETWORK/LEVEL50.LVL", out);
	snprintf(out, sizeof out, "%s/leveltest2.lvl", scratch);
	loadBack(argv[2], "DATA", "NETWORK/BADLANDS.LVL", out);
	scenarios(argv[1], scratch);
	printf("leveltest: %d maps, %d failed\n", maps, failed);
	return failed ? 1 : 0;
}
