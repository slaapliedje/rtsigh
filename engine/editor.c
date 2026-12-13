/* The map editor (editor.h; ours). */
#include "editor.h"
#include "ui.h"
#include "scenario.h"
#include "../src/warmap.h"
#include "../src/warmap2.h"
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

static const char *const toolName[TOOL_COUNT] = { "Terrain", "Ground" };

static const D3gr *font(Editor *e)
{
	World *w = e->open ? &e->world : &e->look;
	return worldSet(w, 0, e->two ? WW2_FONT : WW1_FONT);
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

int editorOpen(Editor *e, const char *dir, int two, const char *own)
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
	{   /* the list is drawn with the palette and the font of a map of the game */
		uint32_t size; uint8_t *d = readAll(e->path[e->nMaps - 1], &size);
		e->lookOk = d && !worldLoadBytes(&e->look, dir, "look", d, size, err, sizeof err);
		free(d);
	}
	if (!e->lookOk) return -1;
	colours(e, e->look.palette);
	e->palChanged = 1;
	return 0;
}

const uint8_t *editorPalette(const Editor *e) { return e->open ? e->world.palette : e->look.palette; }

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
	e->lookOk = 0;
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
	e->changed = 0;
	snprintf(t, sizeof t, "Saved: %.150s", strrchr(e->savePath, '/') ? strrchr(e->savePath, '/') + 1 : e->savePath);
	say(e, t);
	return 0;
}

/* ---- what the tools put down ---- */

static int choices(const Editor *e, int tool)
{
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
	if (did) {
		e->warned = 0;
		if (!e->stale) e->staleSince = platMillis();
		e->stale = 1; e->changed = 1;
	}
}

static void pickAt(Editor *e, int mx, int my)
{
	int g = toolGrid(e), x = mx / g, y = my / g;
	if (e->tool == TOOL_TERRAIN) {
		if (e->two) { unsigned f, s; levelCell2(&e->lev, x, y, &f, &s); e->choice[TOOL_TERRAIN] = (int)(s * 64 + f); }
		else e->choice[TOOL_TERRAIN] = (int)WARMAP_BASE(levelCell(&e->lev, x, y));
	} else e->choice[TOOL_GROUND] = (int)levelGround(&e->lev, x, y);
}

/* ---- the panel's buttons: rows of text, their y ---- */
enum { B_TOOL, B_PREV, B_NEXT, B_BRUSH, B_SAVE, B_LEAVE, B_COUNT };
static const short buttonY[B_COUNT] = { 30, 196, 196, 230, 400, 420 };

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
		if (in->hit[KEY_LBRACKET]) stepChoice(e, -1);
		if (in->hit[KEY_RBRACKET]) stepChoice(e, 1);
		if (in->hit[KEY_1]) e->brush = 1;
		if (in->hit[KEY_2]) e->brush = 2;
		if (in->hit[KEY_3]) e->brush = 3;
		if (in->hit[KEY_4]) e->brush = 4;
		{ int k; for (k = 0; k < in->ntyped; k++) if (in->typed[k] == 's') save(e); }
		if ((in->pressed & 1) && onMap) { e->fresh = 1; e->lastX = mx; e->lastY = my; }
		if (!(in->buttons & 1)) e->fresh = 0;
		if (e->fresh && onMap) {                       /* along the line from where the mouse was, so a quick stroke leaves no gaps */
			int dx = mx - e->lastX, dy = my - e->lastY, n = (abs(dx) > abs(dy) ? abs(dx) : abs(dy)) / (toolGrid(e) / 2) + 1, k;
			for (k = 1; k <= n; k++) paintAt(e, e->lastX + dx * k / n, e->lastY + dy * k / n);
			e->lastX = mx; e->lastY = my;
		}
		if ((in->pressed & 2) && onMap) pickAt(e, mx, my);
		if ((in->released & 1) && (b = buttonAt(in->rmx, in->rmy)) >= 0 && buttonAt(in->pmx, in->pmy) == b) {
			if (b == B_TOOL) e->tool = (e->tool + 1) % TOOL_COUNT;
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
	if (in->mx >= 0 && in->my >= 0 && in->mx < ED_VIEW_W && in->my < ED_VIEW_H) {   /* where the brush goes down */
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
	snprintf(t, sizeof t, "Brush: %d", e->brush);
	textAt(e, out, PANEL_X + 8, buttonY[B_BRUSH], t);
	textAt(e, out, PANEL_X + 8, 270, "Tab: tool");
	textAt(e, out, PANEL_X + 8, 284, "1-4: brush");
	textAt(e, out, PANEL_X + 8, 298, "Right: pick");
	textAt(e, out, PANEL_X + 8, 312, "Arrows: move");
	textAt(e, out, PANEL_X + 8, buttonY[B_SAVE], e->changed ? "Save (S) *" : "Save (S)");
	textAt(e, out, PANEL_X + 8, buttonY[B_LEAVE], "Leave (Esc)");
	if (e->lineUntil > platMillis()) textAt(e, out, 8, LINE_Y, e->line);
	else if (in->mx >= 0 && in->my >= 0 && in->mx < ED_VIEW_W && in->my < ED_VIEW_H) {
		int sx = (in->mx + e->view.x) / WORLD_SQ, sy = (in->my + e->view.y) / WORLD_SQ;
		snprintf(t, sizeof t, "Square %d, %d   ground %u   object %u", sx, sy, levelGround(&e->lev, sx, sy), levelSquareObject(&e->lev, sx, sy));
		textAt(e, out, 8, LINE_Y, t);
	}
}
