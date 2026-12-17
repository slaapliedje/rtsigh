/* The map editor (editor.h; ours). */
#include "editor.h"
#include "ui.h"
#include "scenario.h"
#include "../src/warmap.h"
#include "../src/warmap2.h"
#include "../src/res.h"
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define ED_VIEW_W 512                     /* the map; the panel is to its right, the status line below */
#define ED_VIEW_H 448
#define PANEL_X 512
#define LINE_Y 452
#define ROW 14                         /* a line of text */
#define LIST_ROWS 28
#define RELOAD_MS 120                  /* while painting, the map shown is made anew this often */
#define WW1_FONT 233
#define WW2_FONT 876

static const char *const toolName[TOOL_COUNT] = { "Terrain", "Ground", "Objects", "Take away" };

static const D3gr *font(Editor *e)
{
	if (!e->open && e->listFontOk) return &e->listFont;
	return worldSet(e->open ? &e->world : &e->look, 0, e->two ? WW2_FONT : WW1_FONT);
}

static void say(Editor *e, const char *t)
{
	snprintf(e->line, sizeof e->line, "%.159s", t);
	e->lineUntil = platMillis() + 4000;
}

static uint8_t nearest(const uint8_t *pal, int r, int g, int b)
{
	int i, best = 0; long bd = 1L << 30;
	for (i = 1; i < 256; i++) {
		long d = (long)(pal[3 * i] - r) * (pal[3 * i] - r) + (long)(pal[3 * i + 1] - g) * (pal[3 * i + 1] - g) + (long)(pal[3 * i + 2] - b) * (pal[3 * i + 2] - b);
		if (d < bd) { bd = d; best = i; }
	}
	return (uint8_t)best;
}

static void colours(Editor *e, const uint8_t *pal)
{
	e->black = nearest(pal, 0, 0, 0);
	e->panel = nearest(pal, 40, 36, 32);
	e->edge = nearest(pal, 150, 140, 120);
	e->mark = nearest(pal, 255, 230, 60);
	e->wet = nearest(pal, 60, 140, 255);
	e->shore = nearest(pal, 120, 255, 255);
	e->bad = nearest(pal, 255, 40, 40);
}

static uint8_t *readAll(const char *path, uint32_t *size)
{
	FILE *f = fopen(path, "rb");
	uint8_t *d = NULL;
	long n;
	if (!f) return NULL;
	if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0 && (d = malloc((size_t)n))) {
		if (fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); d = NULL; }
		else *size = (uint32_t)n;
	}
	fclose(f);
	return d;
}

static int isLvl(const char *n)
{
	size_t k = strlen(n);
	return k > 4 && n[k - 4] == '.' && toupper((unsigned char)n[k - 3]) == 'L' && toupper((unsigned char)n[k - 2]) == 'V' && toupper((unsigned char)n[k - 1]) == 'L';
}

/* the game's data folder for this game, as it is spelt there */
static void dataDir(const Editor *e, char *out, int n)
{
	static const char *const sub[] = { "Data", "DATA", "data" };
	int i;
	for (i = 0; i < 3; i++) {
		DIR *d;
		snprintf(out, (size_t)n, "%s/%s", e->dir, sub[i]);
		if ((d = opendir(out))) { closedir(d); return; }
	}
	snprintf(out, (size_t)n, "%s/Data", e->dir);
}

static void addMap(Editor *e, const char *label, const char *path, int mine)
{
	int i, at;
	if (e->nMaps >= EDITOR_MAPS) return;
	for (at = e->nMaps; at > 0; at--) {            /* one's own first, then by name */
		int before = e->mine[at - 1] > mine || (e->mine[at - 1] == mine && strcmp(e->label[at - 1], label) <= 0);
		if (before) break;
	}
	for (i = e->nMaps; i > at; i--) {
		memcpy(e->label[i], e->label[i - 1], sizeof e->label[i]);
		memcpy(e->path[i], e->path[i - 1], sizeof e->path[i]);
		e->mine[i] = e->mine[i - 1];
	}
	snprintf(e->label[at], sizeof e->label[at], "%s", label);
	snprintf(e->path[at], sizeof e->path[at], "%s", path);
	e->mine[at] = (uint8_t)mine;
	e->nMaps++;
}

static void listFolder(Editor *e, const char *folder, int mine)
{
	DIR *d = opendir(folder);
	struct dirent *de;
	if (!d) return;
	while ((de = readdir(d))) {
		char path[1024], label[64];
		uint32_t size;
		uint8_t *data;
		if (!isLvl(de->d_name)) continue;
		snprintf(path, sizeof path, "%s%s%s", folder, mine ? "" : "/", de->d_name);
		if (!(data = readAll(path, &size))) continue;
		if (warmap2Is(data, size) != e->two) { free(data); continue; }   /* the other game's map */
		snprintf(label, sizeof label, "%s%.50s", mine ? "* " : "", de->d_name);
		if (!mine && !e->two) {                        /* War Wind: the title a scenario file gives the map */
			int k;
			for (k = 0; k < e->nTitles; k++)
				if (!strcasecmp(strrchr(e->titleMap[k], '/') ? strrchr(e->titleMap[k], '/') + 1 : e->titleMap[k], de->d_name)) {
					snprintf(label, sizeof label, "%.40s (%.20s)", e->title[k], de->d_name);
					break;
				}
		}
		if (e->two && data[WARMAP2_TITLE]) {          /* War Wind II maps carry a title */
			char t[65]; memcpy(t, data + WARMAP2_TITLE, 64); t[64] = 0;
			snprintf(label, sizeof label, "%s%.60s", mine ? "* " : "", t);
		}
		free(data);
		addMap(e, label, path, mine);
	}
	closedir(d);
}

/* the maps to open: one's own, then the game's network maps */
static void relist(Editor *e)
{
	char net[1100];
	e->nMaps = 0;
	if (e->own[0]) listFolder(e, e->own, 1);
	dataDir(e, net, sizeof net);
	strncat(net, "/NETWORK", sizeof net - strlen(net) - 1);
	listFolder(e, net, 0);
	if (e->sel >= e->nMaps) e->sel = e->nMaps ? e->nMaps - 1 : 0;
}

int editorOpen(Editor *e, const char *dir, int two, const char *own, const Res *r1, const uint8_t *pal)
{
	char err[256];
	memset(e, 0, sizeof *e);
	snprintf(e->dir, sizeof e->dir, "%s", dir);
	snprintf(e->own, sizeof e->own, "%s", own);
	e->two = two; e->brush = 1;
	e->choice[TOOL_GROUND] = two ? 0 : WARMAP_WATER;
	if (!two) {
		char tag[64][16];
		e->nTitles = scenarioList(dir, e->title, e->titleMap, tag, 64);
	}
	relist(e);
	if (!e->nMaps) return -1;
	if (r1 && pal) {                                    /* the menus' font and palette */
		uint32_t sz; const uint8_t *f = resEntry(r1, two ? WW2_FONT : WW1_FONT, &sz);
		e->listFontOk = f && sz >= 4 && !memcmp(f, "D3GR", 4) && !d3grParse(&e->listFont, f, sz);
	}
	if (e->listFontOk) {
		memcpy(e->listPal, pal, sizeof e->listPal);
		colours(e, e->listPal);
		e->palChanged = 1;
		return 0;
	}
	{   /* else the list is drawn with the palette and the font of a map of the game */
		uint32_t size; uint8_t *d = readAll(e->path[e->nMaps - 1], &size);
		e->lookOk = d && !worldLoadBytes(&e->look, dir, "look", d, size, err, sizeof err);
		free(d);
	}
	if (!e->lookOk) return -1;
	colours(e, e->look.palette);
	e->palChanged = 1;
	return 0;
}

const uint8_t *editorPalette(const Editor *e) { return e->open ? e->world.palette : e->listFontOk ? e->listPal : e->look.palette; }

static void closeMap(Editor *e)
{
	if (!e->open) return;
	worldFree(&e->world); levelFree(&e->lev);
	e->open = 0;
}

void editorClose(Editor *e)
{
	closeMap(e);
	if (e->lookOk) worldFree(&e->look);
	if (e->listFontOk) d3grFree(&e->listFont);
	e->lookOk = e->listFontOk = 0;
	free(e->kind); e->kind = NULL; e->nKinds = 0; e->kindsTried = 0;
}

/* the world shown, made anew from the bytes as they are now; the view stays where it was */
static int remake(Editor *e)
{
	char err[256];
	World w;
	if (worldLoadBytes(&w, e->dir, e->name, e->lev.data, e->lev.size, err, sizeof err)) { say(e, err); return -1; }
	if (e->open) worldFree(&e->world);
	e->world = w;
	worldSortDepth(&e->world);
	e->stale = 0;
	return 0;
}

/* ---- War Wind: the players' set-up, a scenario file beside the map ---- */

/* the sides as letters: players whose masks name each other share a letter, in order of their lowest player */
static void teamsFromMasks(Editor *e)
{
	int p, q, next = 1;
	memset(e->team, 0, sizeof e->team);
	for (p = 1; p <= 8; p++) {
		int m = e->sc.alliance[p] & ~(1 << (p - 1));
		if (!m || e->team[p]) continue;
		for (q = 1; q < p && !e->team[p]; q++) if (e->team[q] && (m >> (q - 1) & 1)) e->team[p] = e->team[q];
		if (!e->team[p]) e->team[p] = next < 4 ? next++ : 4;
		for (q = p + 1; q <= 8; q++) if (m >> (q - 1) & 1 && !e->team[q]) e->team[q] = e->team[p];
	}
}

static void masksFromTeams(Editor *e)
{
	int p, q;
	for (p = 1; p <= 8; p++) {
		int m = 0;
		if (e->team[p]) for (q = 1; q <= 8; q++) if (e->team[q] == e->team[p]) m |= 1 << (q - 1);
		e->sc.alliance[p] = m;
	}
}

static void setupRead(Editor *e, int i)
{
	int p;
	e->scOk = scenarioFind(e->dir, e->path[i], &e->sc);
	if (!e->scOk) {                                /* a map with no scenario: two players (ours) */
		memset(&e->sc, 0, sizeof e->sc);
		for (p = 1; p <= 8; p++) { e->sc.race[p] = 4; e->sc.stance[p] = 1; }
		e->sc.type[1] = 1; e->sc.type[2] = 3;
		e->sc.resources[1] = e->sc.resources[2] = 4000;
		snprintf(e->sc.name[1], sizeof e->sc.name[1], "Player 1"); snprintf(e->sc.name[2], sizeof e->sc.name[2], "Player 2");
	}
	if (!e->sc.title[0]) snprintf(e->sc.title, sizeof e->sc.title, "%.60s", e->label[i][0] == '*' ? e->label[i] + 2 : e->label[i]);
	teamsFromMasks(e);
}

static int openMap(Editor *e, int i);

int editorOpenPath(Editor *e, const char *path)
{
	int i;
	for (i = 0; i < e->nMaps; i++)
		if (!strcmp(e->path[i], path)) { e->sel = i; if (e->sel >= e->top + LIST_ROWS) e->top = e->sel; return openMap(e, i); }
	return -1;
}

static int openMap(Editor *e, int i)
{
	uint32_t size;
	uint8_t *d = readAll(e->path[i], &size);
	const char *base;
	if (!d) { say(e, "Cannot read that map."); return -1; }
	closeMap(e);
	if (levelOpen(&e->lev, d, size)) { free(d); say(e, "That is not a map this editor knows."); return -1; }
	free(d);
	base = strrchr(e->path[i], '/'); base = base ? base + 1 : e->path[i];
	snprintf(e->name, sizeof e->name, "%s", e->label[i][0] == '*' ? e->label[i] + 2 : e->label[i]);
	if (e->mine[i]) snprintf(e->savePath, sizeof e->savePath, "%s", e->path[i]);
	else {                                         /* a copy among one's own maps, never over the game's */
		int k;
		FILE *f;
		char stem[256];
		size_t n = strlen(base);
		snprintf(stem, sizeof stem, "%.*s", (int)(n > 4 ? n - 4 : n), base);
		snprintf(e->savePath, sizeof e->savePath, "%.760s%.200s.LVL", e->own, stem);
		for (k = 2; k < 100 && (f = fopen(e->savePath, "rb")); k++) { fclose(f); snprintf(e->savePath, sizeof e->savePath, "%.760s%.200s-%d.LVL", e->own, stem, k); }
	}
	if (!e->two) {                                 /* which base tiles are water: what the squares under them are */
		long wet[32] = { 0 }, all[32] = { 0 };
		int x, y, b;
		for (y = 0; y < e->lev.gh; y++)
			for (x = 0; x < e->lev.gw; x++) {
				b = (int)WARMAP_BASE(levelCell(&e->lev, x / 2, y / 2));
				all[b]++; wet[b] += levelGround(&e->lev, x, y) == WARMAP_WATER;
			}
		for (b = 0; b < 32; b++) e->water[b] = (int8_t)(!all[b] ? -1 : wet[b] * 10 >= all[b] * 9);
	}
	if (!e->two) setupRead(e, i);
	e->open = 0;
	if (remake(e)) { levelFree(&e->lev); return -1; }
	e->open = 1;
	memset(&e->view, 0, sizeof e->view);
	e->view.screen.x1 = ED_VIEW_W; e->view.screen.y1 = ED_VIEW_H;
	e->changed = 0; e->screen = ED_MAP; e->palChanged = 1;
	colours(e, e->world.palette);
	return 0;
}

static int save(Editor *e)
{
	char t[200];
	if (!e->own[0]) { say(e, "There is no folder for maps of your own."); return -1; }
	if (levelSave(&e->lev, e->savePath)) { say(e, "Could not save the map."); return -1; }
	if (!e->two) {                                 /* War Wind: the players' set-up beside it, as the game's own scenario files */
		char wsc[1100], mp[300];
		const char *b = strrchr(e->savePath, '/');
		size_t n = strlen(e->savePath);
		b = b ? b + 1 : e->savePath;
		snprintf(wsc, sizeof wsc, "%.*s.WSC", (int)(n > 4 ? n - 4 : n), e->savePath);
		snprintf(mp, sizeof mp, "DATA\\NETWORK\\%.200s", b);
		masksFromTeams(e);
		if (scenarioWrite(wsc, &e->sc, mp)) { say(e, "Saved the map, but could not save its players."); return -1; }
	}
	e->changed = 0;
	snprintf(t, sizeof t, "Saved: %.150s", strrchr(e->savePath, '/') ? strrchr(e->savePath, '/') + 1 : e->savePath);
	say(e, t);
	return 0;
}

/* something changed in the bytes: the picture is made anew */
static void touched(Editor *e)
{
	e->warned = 0;
	if (!e->stale) e->staleSince = platMillis();
	e->stale = 1; e->changed = 1;
}

/* ---- objects: what the Objects tool puts down, gathered from the game's maps ---- */

static int isActor(int cls) { return cls >= 1 && cls <= 3; }   /* units, buildings, vehicles (both games) */

static int thingKind(const Editor *e, int cls)   /* the World's kind of a class */
{
	static const int one[4] = { -1, THING_BUILDING, THING_UNIT, THING_VEHICLE }, two[4] = { -1, THING_UNIT, THING_VEHICLE, THING_BUILDING };
	return cls >= 1 && cls <= 3 ? (e->two ? two : one)[cls] : -1;
}

static int classOrder(const Editor *e, int cls)   /* units, buildings, vehicles, then the rest */
{
	int k = thingKind(e, cls);
	return k == THING_UNIT ? 0 : k == THING_BUILDING ? 1 : k == THING_VEHICLE ? 2 : 3 + cls;
}

static void kindName(const Editor *e, const Res *text, int cls, int type, char *buf, int n)
{
	static const char *const ww1Wall[5] = { "Wall piece", "Wall", "Offensive wall", "Rock road", "Paved road" };
	long str = -1;
	uint32_t len;
	const uint8_t *p;
	if (e->two) str = cls == 1 || cls == 2 ? 247 + type : cls == 3 ? 613 + type : -1;
	else str = cls == 2 ? 346 + type : cls == 1 ? 425 + type : cls == 3 ? 453 + type : -1;
	if (str >= 0 && text->data && (uint32_t)str < text->count && (p = resEntry(text, (uint32_t)str, &len)) && len && p[0]) {
		snprintf(buf, (size_t)n, "%.*s", (int)(len < 36 ? len : 36), (const char *)p);
		return;
	}
	if (!e->two && cls == 5) snprintf(buf, (size_t)n, "%s", ww1Wall[type >= 0 && type < 5 ? type : 0]);
	else if (!e->two && cls == 4) snprintf(buf, (size_t)n, "Bridge %d", type);
	else if (e->two && cls == 7) snprintf(buf, (size_t)n, "Marker %d", type);
	else snprintf(buf, (size_t)n, "Thing %d of class %d", type, cls);
}

/* every class and type on l not yet known; of copies of one type, the one covering most squares
 * (other things stand on parts of some buildings on the shipped maps) */
static void addKinds(Editor *e, const Level *l, const Res *text)
{
	uint32_t pos = 0;
	unsigned id;
	while ((id = levelNextObject(l, &pos))) {
		int x, y, cls, type, k;
		LevelTemplate t;
		if (levelObjectXY(l, id, &x, &y, &cls, &type)) continue;
		for (k = 0; k < e->nKinds; k++) if (e->kind[k].t.cls == cls && e->kind[k].t.type == type) break;
		if (k < e->nKinds && thingKind(e, cls) != THING_BUILDING) continue;
		if (levelTemplate(l, id, &t)) continue;
		if (k < e->nKinds) { if (t.nFoot > e->kind[k].t.nFoot) e->kind[k].t = t; continue; }
		if (e->nKinds >= EDITOR_KINDS) return;
		e->kind[e->nKinds].t = t;
		kindName(e, text, cls, type, e->kind[e->nKinds].name, sizeof e->kind[e->nKinds].name);
		e->nKinds++;
	}
}

static const Editor *sorting;
static int kindCmp(const void *a, const void *b)
{
	const EditorKind *p = a, *q = b;
	int d = classOrder(sorting, p->t.cls) - classOrder(sorting, q->t.cls);
	return d ? d : p->t.type - q->t.type;
}

/* the open map, then the game's network and campaign maps */
static void gatherKinds(Editor *e)
{
	char d[1100], path[1200];
	Res text = { 0 }, levels;
	int i;
	uint32_t k;
	if (e->kindsTried) return;
	e->kindsTried = 1;
	if (!(e->kind = malloc(EDITOR_KINDS * sizeof *e->kind))) return;
	dataDir(e, d, sizeof d);
	snprintf(path, sizeof path, "%s/RES.000", d);
	if (resOpen(&text, path)) memset(&text, 0, sizeof text);
	addKinds(e, &e->lev, &text);
	for (i = 0; i < e->nMaps; i++) {
		uint32_t size;
		uint8_t *data;
		Level l;
		if (e->mine[i] || !(data = readAll(e->path[i], &size))) continue;
		if (!levelOpen(&l, data, size)) { addKinds(e, &l, &text); levelFree(&l); }
		free(data);
	}
	snprintf(path, sizeof path, "%s/SCENARIO/%sLEVELS.DAT", d, e->two ? "LEVELS/" : "");
	if (!resOpen(&levels, path)) {
		for (k = 0; k < levels.count; k++) {
			uint32_t size;
			const uint8_t *data = resEntry(&levels, k, &size);
			Level l;
			if (data && size > 64 && !levelOpen(&l, data, size)) { addKinds(e, &l, &text); levelFree(&l); }
		}
		resClose(&levels);
	}
	if (text.data) resClose(&text);
	sorting = e;
	qsort(e->kind, (size_t)e->nKinds, sizeof *e->kind, kindCmp);
	e->choice[TOOL_OBJECT] = 0;
}

/* the picture of the kind chosen: a thing of its kind and type on the map shown, if there is one */
static const D3grFrame *kindPicture(Editor *e)
{
	const EditorKind *k;
	int i, want;
	if (!e->nKinds) return NULL;
	k = &e->kind[e->choice[TOOL_OBJECT]];
	if ((want = thingKind(e, k->t.cls)) < 0) return NULL;
	for (i = 0; i < e->world.nThing; i++) {
		const Thing *t = &e->world.thing[i];
		if (t->kind == want && t->type == (k->t.type < 255 ? k->t.type : 255) && t->set && t->frame < t->set->count) return &t->set->frame[t->frame];
	}
	return NULL;
}

/* the object on square x, y: the one the square names, else one standing there */
static unsigned objectAt(const Editor *e, int x, int y)
{
	unsigned id = levelSquareObject(&e->lev, x, y);
	uint32_t pos = 0;
	if (id && levelObject(&e->lev, id)) return id;
	while ((id = levelNextObject(&e->lev, &pos))) {
		int ox, oy, cls, type;
		if (!levelObjectXY(&e->lev, id, &ox, &oy, &cls, &type) && ox == x && oy == y) return id;
	}
	return 0;
}

/* may t stand at x, y: its squares on the map, free of other things, and (units, buildings and
 * vehicles) on ground one may stand on */
static int fits(const Editor *e, const LevelTemplate *t, int x, int y)
{
	int k, n = t->nFoot ? t->nFoot : 1;
	for (k = 0; k < n; k++) {
		int sx = x + (t->nFoot ? t->foot[k][0] : 0), sy = y + (t->nFoot ? t->foot[k][1] : 0);
		if (sx < 0 || sy < 0 || sx >= e->lev.gw || sy >= e->lev.gh || objectAt(e, sx, sy)) return 0;
		if (isActor(t->cls) && sx < e->world.gw && sy < e->world.gh && e->world.blocked[sy * e->world.gw + sx]) return 0;
	}
	return 1;
}

static void placeAt(Editor *e, int x, int y)
{
	const LevelTemplate *t;
	char m[120];
	if (!e->nKinds) { say(e, "No objects were found on the game's maps to copy."); return; }
	t = &e->kind[e->choice[TOOL_OBJECT]].t;
	if (!fits(e, t, x, y)) { say(e, "It does not fit there."); return; }
	if (!levelAddObject(&e->lev, t, x, y, e->owner)) { say(e, "The map has no room for another of those."); return; }
	snprintf(m, sizeof m, "Put down: %.40s", e->kind[e->choice[TOOL_OBJECT]].name);
	say(e, m);
	touched(e);
}

static void eraseAt(Editor *e, int x, int y)
{
	unsigned id = objectAt(e, x, y);
	if (id && !levelRemoveObject(&e->lev, id)) touched(e);
}

static unsigned storedOwner(const Editor *e, unsigned id)
{
	const uint8_t *r = levelObject(&e->lev, id);
	return r ? r[e->two ? 78 : 24] : 0;
}

static void pickObject(Editor *e, int x, int y)
{
	unsigned id = objectAt(e, x, y);
	int ox, oy, cls, type, k;
	gatherKinds(e);
	if (!id || levelObjectXY(&e->lev, id, &ox, &oy, &cls, &type)) return;
	for (k = 0; k < e->nKinds; k++)
		if (e->kind[k].t.cls == cls && e->kind[k].t.type == type) { e->choice[TOOL_OBJECT] = k; break; }
	e->owner = storedOwner(e, id);
	if (e->tool == TOOL_ERASE) e->tool = TOOL_OBJECT;
}

/* the owners one may give, as the files store them. War Wind: 0 creatures and nobody's, 1-4
 * players 1-4, 9-12 players 5-8. War Wind II: 0 nobody, 1-8 players, 11 neutral (villages, creatures). */
static const unsigned ww1Owners[] = { 0, 1, 2, 3, 4, 9, 10, 11, 12 }, ww2Owners[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 11 };

static void stepOwner(Editor *e, int by)
{
	const unsigned *o = e->two ? ww2Owners : ww1Owners;
	int n = e->two ? 10 : 9, k, at = 0;
	for (k = 0; k < n; k++) if (o[k] == e->owner) at = k;
	e->owner = o[(at + by + n) % n];
}

static const char *ownerName(const Editor *e, unsigned o, char *buf, int n)
{
	if (e->two) {
		if (o >= 1 && o <= 8) snprintf(buf, (size_t)n, "Player %u", o);
		else if (o == 11) snprintf(buf, (size_t)n, "Neutral");
		else if (o == 0) snprintf(buf, (size_t)n, "Nobody");
		else snprintf(buf, (size_t)n, "Owner %u", o);
	} else {
		if (o >= 1 && o <= 4) snprintf(buf, (size_t)n, "Player %u", o);
		else if (o >= 9 && o <= 12) snprintf(buf, (size_t)n, "Player %u", o - 4);
		else if (o >= 5 && o <= 8) snprintf(buf, (size_t)n, "Side %u", o + 4);
		else if (o == 0) snprintf(buf, (size_t)n, "Creatures");
		else snprintf(buf, (size_t)n, "Owner %u", o);
	}
	return buf;
}

/* ---- what the tools put down ---- */

static int choices(const Editor *e, int tool)
{
	if (tool == TOOL_OBJECT) return e->nKinds > 0 ? e->nKinds : 1;
	if (tool == TOOL_ERASE) return 1;
	if (tool == TOOL_TERRAIN) return e->two ? 3 * 64 : 32;   /* War Wind II: set x 64 + frame (frames past a set's end are skipped); War Wind: the map's 32 base tiles */
	return e->two ? WARMAP2_NOFEATURE + 1 : 32;
}

static int validChoice(Editor *e, int tool, int v)
{
	if (tool == TOOL_TERRAIN && e->two) {
		const D3gr *g = worldSet(&e->world, 1, 3 * (unsigned)e->lev.data[WARMAP2_CLIMATE] + (unsigned)(v / 64));
		return g && v % 64 < (int)g->count;
	}
	if (tool == TOOL_GROUND && !e->two) return v <= 26 || v >= 29;   /* plants, shore, water, open */
	return 1;
}

static void stepChoice(Editor *e, int by)
{
	int n = choices(e, e->tool), v = e->choice[e->tool], k;
	for (k = 0; k < n; k++) {
		v = (v + by + n) % n;
		if (validChoice(e, e->tool, v)) break;
	}
	e->choice[e->tool] = v;
}

static const char *choiceName(const Editor *e, char *buf, int n)
{
	int v = e->choice[e->tool];
	if (e->tool == TOOL_OBJECT) { snprintf(buf, (size_t)n, "%.38s", e->nKinds ? e->kind[v].name : "none found"); return buf; }
	if (e->tool == TOOL_ERASE) { snprintf(buf, (size_t)n, "what is clicked"); return buf; }
	if (e->tool == TOOL_TERRAIN) {
		if (e->two) snprintf(buf, (size_t)n, "set %d, tile %d", v / 64, v % 64);
		else snprintf(buf, (size_t)n, "tile %d (set %d)", v, v >> 2);
	} else if (e->two) {
		if (v == WARMAP2_NOFEATURE) snprintf(buf, (size_t)n, "nothing");
		else snprintf(buf, (size_t)n, "feature %d", v);
	} else if (v == WARMAP_WATER) snprintf(buf, (size_t)n, "water");
	else if (v == WARMAP_SHORE) snprintf(buf, (size_t)n, "shore");
	else if (v == WARMAP_OPEN) snprintf(buf, (size_t)n, "open ground");
	else if (v == 28) snprintf(buf, (size_t)n, "open (28)");
	else snprintf(buf, (size_t)n, "plant %d", v);
	return buf;
}

/* the picture of the choice, for the panel */
static const D3grFrame *choicePicture(Editor *e)
{
	int v = e->choice[e->tool];
	const D3gr *g;
	if (e->tool == TOOL_ERASE) return NULL;
	if (e->tool == TOOL_OBJECT) return kindPicture(e);
	if (e->tool == TOOL_TERRAIN) {
		if (e->two) g = worldSet(&e->world, 1, 3 * (unsigned)e->lev.data[WARMAP2_CLIMATE] + (unsigned)(v / 64)), v %= 64;
		else { g = e->world.baseOf[(v >> 2) & 7]; v &= 3; }
	} else if (e->two) {
		if (v == WARMAP2_NOFEATURE) return NULL;
		g = worldSet(&e->world, 1, WARMAP2_FEATURES + e->lev.data[WARMAP2_CLIMATE]);
	} else {
		if (v > 26) return NULL;
		g = worldSet(&e->world, 0, 178);
	}
	return g && v < (int)g->count ? &g->frame[v] : NULL;
}

/* the cell or square side the tool paints, map pixels */
static int toolGrid(const Editor *e) { return e->tool == TOOL_TERRAIN ? (e->two ? 96 : 48) : WORLD_SQ; }


static void paintAt(Editor *e, int mx, int my)
{
	int g = toolGrid(e), cx = mx / g, cy = my / g, x, y, v = e->choice[e->tool], did = 0;
	int lo = -(e->brush - 1) / 2, hi = e->brush / 2;
	for (y = cy + lo; y <= cy + hi; y++)
		for (x = cx + lo; x <= cx + hi; x++) {
			if (e->tool == TOOL_TERRAIN) {
				if (e->two) {
					unsigned f, s; levelCell2(&e->lev, x, y, &f, &s);
					if (x < 0 || y < 0 || x >= e->lev.cw || y >= e->lev.ch || (f == (unsigned)(v % 64) && s == (unsigned)(v / 64))) continue;
					levelSetCell2(&e->lev, x, y, (unsigned)(v % 64), (unsigned)(v / 64));
				} else {
					/* the base tile, and no transition over it (ours: the transitions the games'
					 * editors lay along an edge are not made yet) */
					unsigned nv = (unsigned)WARMAP_NOEDGE << 12 | (unsigned)v;
					if (x < 0 || y < 0 || x >= e->lev.cw || y >= e->lev.ch || levelCell(&e->lev, x, y) == nv) continue;
					levelSetCell(&e->lev, x, y, nv);
					if (e->water[v] >= 0) {     /* a water tile's squares are water; a land tile's are not (ours) */
						int sx, sy;
						for (sy = 2 * y; sy < 2 * y + 2; sy++)
							for (sx = 2 * x; sx < 2 * x + 2; sx++) {
								unsigned gnd = levelGround(&e->lev, sx, sy);
								if (e->water[v]) levelSetGround(&e->lev, sx, sy, WARMAP_WATER);
								else if (gnd == WARMAP_WATER || gnd == WARMAP_SHORE) levelSetGround(&e->lev, sx, sy, WARMAP_OPEN);
							}
					}
				}
			} else {
				if (x < 0 || y < 0 || x >= e->lev.gw || y >= e->lev.gh || levelGround(&e->lev, x, y) == (unsigned)v) continue;
				levelSetGround(&e->lev, x, y, (unsigned)v);
			}
			did = 1;
		}
	if (did) touched(e);
}

static void pickAt(Editor *e, int mx, int my)
{
	int g = toolGrid(e), x = mx / g, y = my / g;
	if (e->tool == TOOL_OBJECT || e->tool == TOOL_ERASE) { pickObject(e, x, y); return; }
	if (e->tool == TOOL_TERRAIN) {
		if (e->two) { unsigned f, s; levelCell2(&e->lev, x, y, &f, &s); e->choice[TOOL_TERRAIN] = (int)(s * 64 + f); }
		else e->choice[TOOL_TERRAIN] = (int)WARMAP_BASE(levelCell(&e->lev, x, y));
	} else e->choice[TOOL_GROUND] = (int)levelGround(&e->lev, x, y);
}

/* ---- the panel's buttons: rows of text, their y ---- */
enum { B_TOOL, B_PREV, B_NEXT, B_BRUSH, B_OWNER, B_PLAYERS, B_TRY, B_SAVE, B_LEAVE, B_COUNT };
static const short buttonY[B_COUNT] = { 30, 196, 196, 230, 248, 352, 372, 400, 420 };

static int buttonAt(int x, int y)
{
	int k;
	if (x < PANEL_X + 4) return -1;
	for (k = 0; k < B_COUNT; k++) {
		if (y < buttonY[k] - 2 || y >= buttonY[k] + ROW) continue;
		if (k == B_PREV) { if (x < PANEL_X + 64) return k; continue; }
		if (k == B_NEXT) { if (x >= PANEL_X + 64) return k; continue; }
		return k;
	}
	return -1;
}

/* ---- the players' page: a row a player, a column a setting; left button the next value (more),
 * right the one before (less), Shift ten times as much ---- */
#define PL_X0 96
#define PL_W 72
#define PL_Y0 84
#define PL_ROW 22
#define PL_COLS 7
static const char *const plHead1[PL_COLS] = { "Type", "Race", "Side", "Stance", "Builds", "Resources", "Influence" };
static const char *const plHead2[PL_COLS] = { "Type", "Stance", "Builds", "Resources", "Butanium", "Influence", "Supplies" };
static const char *const plType[4] = { "Closed", "Human", "Computer", "Either" };
static const char *const plRace[5] = { "Tha'Roon", "Obblinox", "Eaggra", "Shama'Li", "Any" };
static const char *const plStance1[4] = { "Passive", "Defensive", "Active", "Aggressive" };
static const char *const plStance2[4] = { "Defensive", "Reactive", "Evasive", "Aggressive" };
static const char *const plMake[4] = { "Balanced", "Warriors", "Stealth", "Magic" };
static const char *const plVictory[5] = { "Destroy leaders", "Destroy all units", "Get hunt items", "Player 1 leaves", "Anyone leaves" };
static const char *const plGame1[7] = { "Free for All", "Rabbit", "Us vs. Them", "Seven vs. Computer", "Battle Royal", "Scavenger Hunt", "Escort" };
static const char *const plGame2[5] = { "Build Your Forces", "Battle Royal", "Team Up", "Computer Opponent", "Rabbit" };

static long get32(const uint8_t *p) { return (long)((uint32_t)p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24); }
static void set32(uint8_t *p, long v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

#define H2(off) (e->lev.size > 0x202 ? e->lev.data + (off) : NULL)

/* War Wind II's columns 3-6 in a player's record (warmap2.h) */
static const int rec2[4] = { WARMAP2_REC_RESOURCES, WARMAP2_REC_BUTANIUM, WARMAP2_REC_INFLUENCE, WARMAP2_REC_SUPPLIES };

/* the value in player p's column c as a number, and the text shown for it */
static long plValue(Editor *e, int p, int c, char *buf, int n)
{
	long v = 0;
	if (!e->two) {
		Scenario *sc = &e->sc;
		switch (c) {
		case 0: v = sc->type[p]; snprintf(buf, (size_t)n, "%s", plType[v & 3]); break;
		case 1: v = sc->race[p]; snprintf(buf, (size_t)n, "%s", plRace[v >= 0 && v <= 4 ? v : 4]); break;
		case 2: v = e->team[p]; snprintf(buf, (size_t)n, "%c", v ? (int)('A' + v - 1) : '-'); break;
		case 3: v = sc->stance[p]; snprintf(buf, (size_t)n, "%s", plStance1[v & 3]); break;
		case 4: v = sc->production[p]; snprintf(buf, (size_t)n, "%s", plMake[v & 3]); break;
		case 5: v = sc->resources[p]; snprintf(buf, (size_t)n, "%ld", v); break;
		default: v = sc->influence[p]; snprintf(buf, (size_t)n, "%ld", v); break;
		}
	} else {
		static const int at[PL_COLS] = { 0x17a, 0x15a, 0x16a, 0x1a2, 0x182, 0x1c2, 0x1e2 };
		const uint8_t *h = H2(0);
		if (!h) { buf[0] = 0; return 0; }
		const uint8_t *r = c >= 3 ? warmap2Records(e->lev.data, e->lev.size) : NULL;
		if (c < 3) v = h[at[c] + p - 1];
		else if (r) v = get32(r + (p - 1) * WARMAP2_RECSIZE + rec2[c - 3]);   /* the player's record: what the game goes by */
		else v = get32(h + at[c] + 4 * (p - 1));
		if (c == 0) snprintf(buf, (size_t)n, "%s", plType[v & 3]);
		else if (c == 1) snprintf(buf, (size_t)n, "%s", plStance2[v & 3]);
		else if (c == 2) snprintf(buf, (size_t)n, "%s", plMake[v & 3]);
		else snprintf(buf, (size_t)n, "%ld", v);
	}
	return v;
}

static void plChange(Editor *e, int p, int c, int by, int big)
{
	char t[40];
	long v = plValue(e, p, c, t, sizeof t);
	int amount = !e->two ? c >= 5 : c >= 3;
	if (amount) {
		static const long step1[PL_COLS] = { 0, 0, 0, 0, 0, 500, 100 }, step2[PL_COLS] = { 0, 0, 0, 500, 100, 100, 10 };
		v += by * (e->two ? step2 : step1)[c] * (big ? 10 : 1);
		if (v < 0) v = 0;
		if (v > 999999) v = 999999;
	} else {
		int n = !e->two && c == 1 ? 5 : !e->two && c == 2 ? 5 : 4;
		v = ((v + by) % n + n) % n;
	}
	if (!e->two) {
		Scenario *sc = &e->sc;
		switch (c) {
		case 0: sc->type[p] = (int)v; break;
		case 1: sc->race[p] = (int)v; break;
		case 2: e->team[p] = (int)v; masksFromTeams(e); break;
		case 3: sc->stance[p] = (int)v; break;
		case 4: sc->production[p] = (int)v; break;
		case 5: sc->resources[p] = v; break;
		default: sc->influence[p] = v; break;
		}
	} else {
		static const int at[PL_COLS] = { 0x17a, 0x15a, 0x16a, 0x1a2, 0x182, 0x1c2, 0x1e2 };
		uint8_t *h = H2(0);
		if (!h) return;
		uint8_t *r = c >= 3 ? warmap2Records(e->lev.data, e->lev.size) : NULL;
		if (c < 3) h[at[c] + p - 1] = (uint8_t)v;
		else {
			set32(h + at[c] + 4 * (p - 1), v);                                  /* the header, kept the same */
			if (r) set32(r + (p - 1) * WARMAP2_RECSIZE + rec2[c - 3], v);      /* and the record, which the game reads */
		}
	}
	e->changed = 1; e->warned = 0;
}

/* the general line: War Wind's victory and game type; War Wind II's game type */
static void plGeneral(Editor *e, int which, int by)
{
	if (!e->two) {
		if (which == 0) e->sc.victory = ((e->sc.victory + by) % 5 + 5) % 5;
		else e->sc.gameType = ((e->sc.gameType + by) % 7 + 7) % 7;
	} else {
		uint8_t *h = H2(WARMAP2_GAMETYPE);
		if (!h || which == 0) return;
		set32(h, ((get32(h) + by) % 5 + 5) % 5);
	}
	e->changed = 1; e->warned = 0;
}

static int playersStep(Editor *e, Input *in)
{
	int k, by = (in->released & 1) ? 1 : (in->pressed & 2) ? -1 : 0, x = (in->released & 1) ? in->rmx : in->mx, y = (in->released & 1) ? in->rmy : in->my;
	for (k = 0; k < in->ntyped; k++) {
		if (in->typed[k] == 'p') { e->screen = ED_MAP; return EDITOR_STAY; }
		if (in->typed[k] == 's') save(e);
	}
	if (in->hit[KEY_ESCAPE]) { e->screen = ED_MAP; return EDITOR_STAY; }
	if (!by) return EDITOR_STAY;
	if (y >= 440 && y < 440 + ROW) { if (x < 200) e->screen = ED_MAP; else if (x < 320) save(e); return EDITOR_STAY; }
	if (y >= 36 && y < 36 + ROW) { plGeneral(e, x < 320 ? 0 : 1, by); return EDITOR_STAY; }
	if (y >= PL_Y0 && y < PL_Y0 + 8 * PL_ROW && x >= PL_X0 && x < PL_X0 + PL_COLS * PL_W)
		plChange(e, 1 + (y - PL_Y0) / PL_ROW, (x - PL_X0) / PL_W, by, in->key[KEY_SHIFT]);
	return EDITOR_STAY;
}

static void textAt(Editor *e, Surface *out, int x, int y, const char *s);

static void playersDraw(Editor *e, Surface *out, const Input *in)
{
	Rect all = { 0, 0, out->w, out->h };
	char t[200];
	int p, c;
	gfxFill(out, all, e->black);
	snprintf(t, sizeof t, "Players of %.50s   (P or Escape: back to the map)", e->name);
	textAt(e, out, 16, 12, t);
	if (!e->two) {
		snprintf(t, sizeof t, "Victory: %s", plVictory[e->sc.victory >= 0 && e->sc.victory < 5 ? e->sc.victory : 0]);
		textAt(e, out, 16, 36, t);
		snprintf(t, sizeof t, "Game: %s", plGame1[e->sc.gameType >= 0 && e->sc.gameType < 7 ? e->sc.gameType : 0]);
		textAt(e, out, 336, 36, t);
	} else if (H2(0)) {
		long g = get32(H2(WARMAP2_GAMETYPE));
		snprintf(t, sizeof t, "Victory: %ld (as the map has it)", get32(H2(WARMAP2_VICTORY)));
		textAt(e, out, 16, 36, t);
		snprintf(t, sizeof t, "Game: %s", g >= 0 && g < 5 ? plGame2[g] : "?");
		textAt(e, out, 336, 36, t);
	}
	for (c = 0; c < PL_COLS; c++) textAt(e, out, PL_X0 + c * PL_W + 2, PL_Y0 - 18, (e->two ? plHead2 : plHead1)[c]);
	gfxFill(out, (Rect){ 16, PL_Y0 - 4, PL_X0 + PL_COLS * PL_W, PL_Y0 - 3 }, e->edge);
	for (p = 1; p <= 8; p++) {
		int y = PL_Y0 + (p - 1) * PL_ROW;
		if (in->my >= y && in->my < y + PL_ROW && in->mx >= PL_X0 && in->mx < PL_X0 + PL_COLS * PL_W) {
			int cx = PL_X0 + (in->mx - PL_X0) / PL_W * PL_W;
			gfxFill(out, (Rect){ cx, y, cx + PL_W - 2, y + PL_ROW - 3 }, e->panel);
		}
		snprintf(t, sizeof t, "Player %d", p);
		textAt(e, out, 16, y + 3, t);
		for (c = 0; c < PL_COLS; c++) { plValue(e, p, c, t, sizeof t); textAt(e, out, PL_X0 + c * PL_W + 2, y + 3, t); }
	}
	textAt(e, out, 16, PL_Y0 + 8 * PL_ROW + 12, "Left button: the next value, or more. Right button: the one before, or less. Shift: ten times.");
	if (!e->two) textAt(e, out, 16, PL_Y0 + 8 * PL_ROW + 28, "Side: players with the same letter are allies. Race Any: the race the player picks.");
	textAt(e, out, 16, 440, "Back to the map");
	textAt(e, out, 216, 440, e->changed ? "Save (S) *" : "Save (S)");
	if (e->lineUntil > platMillis()) textAt(e, out, 16, LINE_Y + 10, e->line);
}

int editorStep(Editor *e, Input *in)
{
	if (e->screen == ED_LIST) {
		int row = (in->my - 40) / ROW + e->top;
		if (in->hit[KEY_ESCAPE]) return EDITOR_LEAVE;
		if (in->hit[KEY_UP] && e->sel > 0) e->sel--;
		if (in->hit[KEY_DOWN] && e->sel < e->nMaps - 1) e->sel++;
		if ((in->released & 1) && in->my >= 40 && row >= 0 && row < e->nMaps && row < e->top + LIST_ROWS) {
			if (row == e->sel) openMap(e, e->sel); else e->sel = row;
		} else if (in->hit[KEY_RETURN]) openMap(e, e->sel);
		if (e->sel < e->top) e->top = e->sel;
		if (e->sel >= e->top + LIST_ROWS) e->top = e->sel - LIST_ROWS + 1;
		return EDITOR_STAY;
	}
	if (e->screen == ED_PLAYERS) return playersStep(e, in);
	{
		int onMap = in->mx >= 0 && in->my >= 0 && in->mx < ED_VIEW_W && in->my < ED_VIEW_H;
		int mx = in->mx + e->view.x, my = in->my + e->view.y, sp = in->key[KEY_SHIFT] ? 32 : 12, b;
		if (in->hit[KEY_ESCAPE]) {
			if (e->changed && !e->warned) { e->warned = 1; say(e, "Not saved: Escape again leaves without saving, S saves."); return EDITOR_STAY; }
			e->warned = 0;
			closeMap(e); e->screen = ED_LIST; e->palChanged = 1;
			relist(e);                                 /* a map saved just now is among one's own */
			return EDITOR_STAY;
		}
		if (in->key[KEY_LEFT]) viewScroll(&e->view, &e->world, -sp, 0);
		if (in->key[KEY_RIGHT]) viewScroll(&e->view, &e->world, sp, 0);
		if (in->key[KEY_UP]) viewScroll(&e->view, &e->world, 0, -sp);
		if (in->key[KEY_DOWN]) viewScroll(&e->view, &e->world, 0, sp);
		if (in->hit[KEY_TAB]) { e->tool = (e->tool + 1) % TOOL_COUNT; }
		if (e->tool == TOOL_OBJECT) gatherKinds(e);
		if (in->hit[KEY_LBRACKET]) stepChoice(e, -1);
		if (in->hit[KEY_RBRACKET]) stepChoice(e, 1);
		if (in->hit[KEY_1]) e->brush = 1;
		if (in->hit[KEY_2]) e->brush = 2;
		if (in->hit[KEY_3]) e->brush = 3;
		if (in->hit[KEY_4]) e->brush = 4;
		{
			int k;
			for (k = 0; k < in->ntyped; k++) {
				if (in->typed[k] == 's') save(e);
				if (in->typed[k] == 'o') stepOwner(e, 1);
				if (in->typed[k] == 'p') { e->screen = ED_PLAYERS; return EDITOR_STAY; }
				if (in->typed[k] == 't') return save(e) ? EDITOR_STAY : EDITOR_TRY;
			}
		}
		if (in->hit[KEY_BACKSPACE] && onMap) eraseAt(e, mx / WORLD_SQ, my / WORLD_SQ);
		if ((in->pressed & 1) && onMap && e->tool == TOOL_OBJECT) placeAt(e, mx / WORLD_SQ, my / WORLD_SQ);
		else if ((in->pressed & 1) && onMap) { e->fresh = 1; e->lastX = mx; e->lastY = my; }
		if (!(in->buttons & 1)) e->fresh = 0;
		if (e->fresh && onMap) {                       /* along the line from where the mouse was, so a quick stroke leaves no gaps */
			int dx = mx - e->lastX, dy = my - e->lastY, n = (abs(dx) > abs(dy) ? abs(dx) : abs(dy)) / (toolGrid(e) / 2) + 1, k;
			for (k = 1; k <= n; k++) {
				int px = e->lastX + dx * k / n, py = e->lastY + dy * k / n;
				if (e->tool == TOOL_ERASE) eraseAt(e, px / WORLD_SQ, py / WORLD_SQ); else paintAt(e, px, py);
			}
			e->lastX = mx; e->lastY = my;
		}
		if ((in->pressed & 2) && onMap) pickAt(e, mx, my);
		if ((in->released & 1) && (b = buttonAt(in->rmx, in->rmy)) >= 0 && buttonAt(in->pmx, in->pmy) == b) {
			if (b == B_TOOL) { e->tool = (e->tool + 1) % TOOL_COUNT; if (e->tool == TOOL_OBJECT) gatherKinds(e); }
			else if (b == B_OWNER && e->tool == TOOL_OBJECT) stepOwner(e, 1);
			else if (b == B_PLAYERS) e->screen = ED_PLAYERS;
			else if (b == B_TRY) return save(e) ? EDITOR_STAY : EDITOR_TRY;
			else if (b == B_PREV) stepChoice(e, -1);
			else if (b == B_NEXT) stepChoice(e, 1);
			else if (b == B_BRUSH) e->brush = e->brush % 4 + 1;
			else if (b == B_SAVE) save(e);
			else if (b == B_LEAVE) { in->hit[KEY_ESCAPE] = 1; return editorStep(e, in); }
		}
		if (e->stale && (!e->fresh || platMillis() - e->staleSince >= RELOAD_MS)) {   /* the picture follows the bytes */
			int vx = e->view.x, vy = e->view.y;
			remake(e);
			e->view.x = vx; e->view.y = vy;
		}
	}
	return EDITOR_STAY;
}

static void textAt(Editor *e, Surface *out, int x, int y, const char *s) { uiGlyphs(font(e), out, x, y, s); }

void editorDraw(Editor *e, Surface *out, const Input *in)
{
	Rect all = { 0, 0, out->w, out->h };
	char t[200];
	if (e->screen == ED_LIST) {
		int k;
		gfxFill(out, all, e->black);
		textAt(e, out, 24, 12, "Map editor: pick a map (* your own). Enter or a second click opens it, Escape goes back.");
		for (k = e->top; k < e->nMaps && k < e->top + LIST_ROWS; k++) {
			int y = 40 + (k - e->top) * ROW;
			if (k == e->sel) gfxFill(out, (Rect){ 20, y - 1, 400, y + ROW - 1 }, e->panel);
			textAt(e, out, 24, y, e->label[k]);
		}
		if (e->lineUntil > platMillis()) textAt(e, out, 24, LINE_Y + 10, e->line);
		return;
	}
	if (e->screen == ED_PLAYERS) { playersDraw(e, out, in); return; }
	viewDraw(&e->view, &e->world, out);
	if (e->tool == TOOL_GROUND && !e->two) {           /* War Wind's water and shore squares are not drawn: the Ground tool shows them */
		int x0 = e->view.x / WORLD_SQ, y0 = e->view.y / WORLD_SQ, x, y;
		for (y = y0; y <= y0 + ED_VIEW_H / WORLD_SQ + 1; y++)
			for (x = x0; x <= x0 + ED_VIEW_W / WORLD_SQ + 1; x++) {
				unsigned gnd = levelGround(&e->lev, x, y);
				int sx = x * WORLD_SQ - e->view.x, sy = y * WORLD_SQ - e->view.y;
				if (gnd == WARMAP_WATER) gfxRect(out, e->view.screen, sx + 2, sy + 2, sx + WORLD_SQ - 3, sy + WORLD_SQ - 3, e->wet);
				else if (gnd == WARMAP_SHORE) gfxRect(out, e->view.screen, sx + 5, sy + 5, sx + WORLD_SQ - 6, sy + WORLD_SQ - 6, e->shore);
			}
	}
	if (e->tool == TOOL_OBJECT && e->nKinds && in->mx >= 0 && in->my >= 0 && in->mx < ED_VIEW_W && in->my < ED_VIEW_H) {
		/* the squares it would cover: yellow where it fits, red where not */
		const LevelTemplate *tp = &e->kind[e->choice[TOOL_OBJECT]].t;
		int x = (in->mx + e->view.x) / WORLD_SQ, y = (in->my + e->view.y) / WORLD_SQ, k, n = tp->nFoot ? tp->nFoot : 1;
		uint8_t c = fits(e, tp, x, y) ? e->mark : e->bad;
		for (k = 0; k < n; k++) {
			int sx = (x + (tp->nFoot ? tp->foot[k][0] : 0)) * WORLD_SQ - e->view.x, sy = (y + (tp->nFoot ? tp->foot[k][1] : 0)) * WORLD_SQ - e->view.y;
			gfxRect(out, e->view.screen, sx, sy, sx + WORLD_SQ - 1, sy + WORLD_SQ - 1, c);
		}
	} else if (in->mx >= 0 && in->my >= 0 && in->mx < ED_VIEW_W && in->my < ED_VIEW_H) {   /* where the brush goes down */
		int g = toolGrid(e), cx = (in->mx + e->view.x) / g, cy = (in->my + e->view.y) / g;
		int lo = -(e->brush - 1) / 2, hi = e->brush / 2;
		int x0 = (cx + lo) * g - e->view.x, y0 = (cy + lo) * g - e->view.y, x1 = (cx + hi + 1) * g - e->view.x - 1, y1 = (cy + hi + 1) * g - e->view.y - 1;
		gfxRect(out, e->view.screen, x0, y0, x1, y1, e->mark);
	}
	gfxFill(out, (Rect){ PANEL_X, 0, out->w, out->h }, e->panel);
	gfxFill(out, (Rect){ 0, ED_VIEW_H, PANEL_X, out->h }, e->panel);
	gfxFill(out, (Rect){ PANEL_X, 0, PANEL_X + 1, out->h }, e->edge);
	gfxFill(out, (Rect){ 0, ED_VIEW_H, PANEL_X, ED_VIEW_H + 1 }, e->edge);
	textAt(e, out, PANEL_X + 8, 8, e->name);
	snprintf(t, sizeof t, "Tool: %s", toolName[e->tool]);
	textAt(e, out, PANEL_X + 8, buttonY[B_TOOL], t);
	{
		const D3grFrame *f = choicePicture(e);
		Rect box = { PANEL_X + 16, 56, PANEL_X + 112, 152 };
		gfxRect(out, all, box.x0 - 1, box.y0 - 1, box.x1, box.y1, e->edge);
		if (f) gfxBlit(out, box, f, box.x0 + (f->w < 96 ? (96 - f->w) / 2 : 0), box.y0 + (f->h < 96 ? (96 - f->h) / 2 : 0), 1);
	}
	textAt(e, out, PANEL_X + 8, 166, choiceName(e, t, sizeof t));
	textAt(e, out, PANEL_X + 8, buttonY[B_PREV], "< [");
	textAt(e, out, PANEL_X + 72, buttonY[B_NEXT], "] >");
	if (e->tool == TOOL_TERRAIN || e->tool == TOOL_GROUND) {
		snprintf(t, sizeof t, "Brush: %d", e->brush);
		textAt(e, out, PANEL_X + 8, buttonY[B_BRUSH], t);
	}
	if (e->tool == TOOL_OBJECT) {
		char o[32];
		snprintf(t, sizeof t, "For: %s", ownerName(e, e->owner, o, sizeof o));
		textAt(e, out, PANEL_X + 8, buttonY[B_OWNER], t);
	}
	{
		static const char *const help[TOOL_COUNT][5] = {
			{ "Tab: tool", "1-4: brush", "Right: pick", "Arrows: move", "" },
			{ "Tab: tool", "1-4: brush", "Right: pick", "Arrows: move", "" },
			{ "Tab: tool", "Left: put down", "Right: pick", "O: owner", "Backspace: take" },
			{ "Tab: tool", "Left: take away", "Right: pick", "Arrows: move", "" } };
		int k;
		for (k = 0; k < 5; k++) textAt(e, out, PANEL_X + 8, 276 + 14 * k, help[e->tool][k]);
	}
	textAt(e, out, PANEL_X + 8, buttonY[B_PLAYERS], "Players (P)");
	textAt(e, out, PANEL_X + 8, buttonY[B_TRY], "Save, play (T)");
	textAt(e, out, PANEL_X + 8, buttonY[B_SAVE], e->changed ? "Save (S) *" : "Save (S)");
	textAt(e, out, PANEL_X + 8, buttonY[B_LEAVE], "Leave (Esc)");
	if (e->lineUntil > platMillis()) textAt(e, out, 8, LINE_Y, e->line);
	else if (in->mx >= 0 && in->my >= 0 && in->mx < ED_VIEW_W && in->my < ED_VIEW_H) {
		int sx = (in->mx + e->view.x) / WORLD_SQ, sy = (in->my + e->view.y) / WORLD_SQ;
		unsigned id = objectAt(e, sx, sy);
		int ox, oy, cls, type, k;
		char o[32], nm[40] = "";
		if (id && !levelObjectXY(&e->lev, id, &ox, &oy, &cls, &type)) {
			for (k = 0; k < e->nKinds; k++) if (e->kind[k].t.cls == cls && e->kind[k].t.type == type) { snprintf(nm, sizeof nm, "%.38s", e->kind[k].name); break; }
			if (!nm[0]) snprintf(nm, sizeof nm, "class %d type %d", cls, type);
			snprintf(t, sizeof t, "Square %d, %d   ground %u   %s, %s", sx, sy, levelGround(&e->lev, sx, sy), nm, ownerName(e, storedOwner(e, id), o, sizeof o));
		} else snprintf(t, sizeof t, "Square %d, %d   ground %u", sx, sy, levelGround(&e->lev, sx, sy));
		textAt(e, out, 8, LINE_Y, t);
	}
}
