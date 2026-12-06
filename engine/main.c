/* rtsigh: the engine. For now it shows a War Wind 1 map; the player's units can be selected and
 * moved.
 *
 *   rtsigh [options] WARWIND_DIR [MAP]
 *
 * WARWIND_DIR is the War Wind folder (with Data/ and WW.EXE), MAP a map under Data/ (default
 * NETWORK/LEVEL50.LVL, "Confluence"), or an archive entry such as SCENARIO/LEVELS.DAT:0.
 *   --at X,Y      view's top-left at map pixel X,Y (default: centred on the player's units)
 *   --scale N     window N times 640x480 (default 2; it can be resized)
 *   --shot F.png  draw one frame into F.png without a window, and exit
 *   --move SX,SY  (with --shot) order all the player's units to square SX,SY first
 *   --ticks N     (with --shot) run N game steps (30 a second) before drawing
 * Mouse: left click or drag selects, right click sends the selected units there. Arrow keys or the
 * mouse at the window edge scroll; Escape quits. */
#include "gfx.h"
#include "world.h"
#include "view.h"
#include "sim.h"
#include "../platform/plat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef RTSIGH_SHOT
#include "../tools/png.h"
#endif

#define SCREEN_W 640
#define SCREEN_H 480
#define TICK_MS (1000 / SIM_HZ)
#define SCROLL 12                      /* pixels per step */
#define EDGE 4                         /* mouse this close to the window edge scrolls */
#define PLAYER 1                       /* the human player's number on the map */
#define DRAG 4                         /* a press that moves less than this is a click */

typedef struct {
	World world; View view; Sim sim; int quit;
	int dragging, dx0, dy0;            /* left button held: where it went down (screen) */
	uint8_t selColour, dragColour;
} Game;

static uint8_t nearestColour(const uint8_t *pal, int r, int g, int b)
{
	int i, best = 0; long bd = -1;
	for (i = 1; i < 256; i++) {
		long d = (long)(pal[3 * i] - r) * (pal[3 * i] - r) + (long)(pal[3 * i + 1] - g) * (pal[3 * i + 1] - g) + (long)(pal[3 * i + 2] - b) * (pal[3 * i + 2] - b);
		if (bd < 0 || d < bd) { bd = d; best = i; }
	}
	return (uint8_t)best;
}

static void centreOnPlayer(Game *g)
{
	long sx = 0, sy = 0; int n = 0, i;
	for (i = 0; i < g->sim.nUnit; i++) {
		const Unit *u = &g->sim.unit[i];
		if (u->owner == PLAYER) { sx += u->x >> 8; sy += u->y >> 8; n++; }
	}
	if (!n) { sx = g->world.pw / 2; sy = g->world.ph / 2; n = 1; }
	g->view.x = (int)(sx / n) - (g->view.screen.x1 - g->view.screen.x0) / 2;
	g->view.y = (int)(sy / n) - (g->view.screen.y1 - g->view.screen.y0) / 2;
	viewScroll(&g->view, &g->world, 0, 0);
}

static Unit *unitOfThing(Game *g, int thing)
{
	int i;
	for (i = 0; i < g->sim.nUnit; i++) if (g->sim.unit[i].thing == thing) return &g->sim.unit[i];
	return NULL;
}

static void selectAt(Game *g, int x0, int y0, int x1, int y1)
{
	int i, t;
	for (i = 0; i < g->sim.nUnit; i++) g->sim.unit[i].selected = 0;
	if (abs(x1 - x0) < DRAG && abs(y1 - y0) < DRAG) {          /* click: the unit under the mouse */
		Unit *u;
		if ((t = viewThingAt(&g->view, &g->world, x1, y1, THING_UNIT)) >= 0 && (u = unitOfThing(g, t))) u->selected = 1;
		return;
	}
	if (x0 > x1) { t = x0; x0 = x1; x1 = t; }                    /* box: the player's units inside */
	if (y0 > y1) { t = y0; y0 = y1; y1 = t; }
	for (i = 0; i < g->sim.nUnit; i++) {
		Unit *u = &g->sim.unit[i];
		Rect r = viewThingRect(&g->view, &g->world, u->thing);
		int cx = (r.x0 + r.x1) / 2, cy = (r.y0 + r.y1) / 2;
		if (u->owner == PLAYER && g->sim.stats[u->type].group != 11 && cx >= x0 && cx <= x1 && cy >= y0 && cy <= y1) u->selected = 1;
	}
}

static void orderAt(Game *g, int x, int y)
{
	int mx = g->view.x + x - g->view.screen.x0, my = g->view.y + y - g->view.screen.y0;
	simOrderMove(&g->sim, PLAYER, mx / WORLD_SQ, my / WORLD_SQ);
}

/* Turns this step's input into scrolling, selection and orders, then advances the game. */
static void step(Game *g, Input *in)
{
	int dx = 0, dy = 0;
	unsigned pressed = in->pressed, released = in->released;
	in->pressed = in->released = 0;
	if (!g->dragging) {
		if (in->key[KEY_LEFT]  || (in->mouseIn && in->mx < EDGE)) dx -= SCROLL;
		if (in->key[KEY_RIGHT] || (in->mouseIn && in->mx >= SCREEN_W - EDGE)) dx += SCROLL;
		if (in->key[KEY_UP]    || (in->mouseIn && in->my < EDGE)) dy -= SCROLL;
		if (in->key[KEY_DOWN]  || (in->mouseIn && in->my >= SCREEN_H - EDGE)) dy += SCROLL;
		viewScroll(&g->view, &g->world, dx, dy);
	}
	if (pressed & 1) { g->dragging = 1; g->dx0 = in->pmx; g->dy0 = in->pmy; }
	if ((released & 1) && g->dragging) { g->dragging = 0; selectAt(g, g->dx0, g->dy0, in->rmx, in->rmy); }
	if (pressed & 2) orderAt(g, in->pmx, in->pmy);
	simStep(&g->sim);
	if (in->key[KEY_ESCAPE] || in->quit) g->quit = 1;
}

static void draw(Game *g, Surface *s, const Input *in)
{
	int i;
	worldSortDepth(&g->world);
	viewDraw(&g->view, &g->world, s);
	for (i = 0; i < g->sim.nUnit; i++) {
		const Unit *u = &g->sim.unit[i];
		Rect r;
		if (!u->selected) continue;
		r = viewThingRect(&g->view, &g->world, u->thing);
		gfxRect(s, g->view.screen, r.x0 - 2, r.y0 - 2, r.x1 + 1, r.y1 + 1, g->selColour);
	}
	if (in && g->dragging && (abs(in->mx - g->dx0) >= DRAG || abs(in->my - g->dy0) >= DRAG))
		gfxRect(s, g->view.screen, g->dx0 < in->mx ? g->dx0 : in->mx, g->dy0 < in->my ? g->dy0 : in->my,
		        g->dx0 > in->mx ? g->dx0 : in->mx, g->dy0 > in->my ? g->dy0 : in->my, g->dragColour);
}

#ifdef RTSIGH_SHOT
static int writeShot(const char *path, const Surface *s, const uint8_t *pal)
{
	uint8_t *rgba = malloc((size_t)s->w * s->h * 4); int i, r;
	if (!rgba) return -1;
	for (i = 0; i < s->w * s->h; i++) {
		const uint8_t *c = pal + 3 * s->px[i];
		rgba[i * 4] = c[0]; rgba[i * 4 + 1] = c[1]; rgba[i * 4 + 2] = c[2]; rgba[i * 4 + 3] = 255;
	}
	r = pngWriteRGBA(path, rgba, (unsigned)s->w, (unsigned)s->h);
	free(rgba);
	return r;
}
#endif

int main(int argc, char **argv)
{
	static Game g; Surface screen; Input in; char err[256], exe[1024];
	const char *shot = NULL, *dir, *map = "NETWORK/LEVEL50.LVL";
	int ax = -1, ay = -1, scale = 2, mvx = -1, mvy = -1, ticks = 0, a = 1;
	uint32_t next;
	while (a < argc && argv[a][0] == '-' && argv[a][1] == '-') {
		if (!strcmp(argv[a], "--shot") && a + 1 < argc) shot = argv[a + 1], a += 2;
		else if (!strcmp(argv[a], "--at") && a + 1 < argc && sscanf(argv[a + 1], "%d,%d", &ax, &ay) == 2) a += 2;
		else if (!strcmp(argv[a], "--move") && a + 1 < argc && sscanf(argv[a + 1], "%d,%d", &mvx, &mvy) == 2) a += 2;
		else if (!strcmp(argv[a], "--ticks") && a + 1 < argc && (ticks = atoi(argv[a + 1])) >= 0) a += 2;
		else if (!strcmp(argv[a], "--scale") && a + 1 < argc && (scale = atoi(argv[a + 1])) > 0) a += 2;
		else break;
	}
	if (a >= argc || argc - a > 2) {
		fprintf(stderr, "usage: rtsigh [--at X,Y] [--scale N] [--shot F.png [--move SX,SY] [--ticks N]] WARWIND_DIR [MAP]\n");
		return 1;
	}
	dir = argv[a];
	if (a + 1 < argc) map = argv[a + 1];
	if (worldLoadWW1(&g.world, dir, map, err, sizeof err)) { fprintf(stderr, "rtsigh: %s\n", err); return 1; }
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (simInit(&g.sim, &g.world, exe)) { fprintf(stderr, "rtsigh: out of memory\n"); return 1; }
	if (gfxInit(&screen, SCREEN_W, SCREEN_H)) { fprintf(stderr, "rtsigh: out of memory\n"); return 1; }
	g.selColour = nearestColour(g.world.palette, 0, 252, 0);
	g.dragColour = nearestColour(g.world.palette, 252, 252, 252);
	g.view.screen = (Rect){ 0, 0, SCREEN_W, SCREEN_H };
	if (ax >= 0) { g.view.x = ax; g.view.y = ay; viewScroll(&g.view, &g.world, 0, 0); }
	else centreOnPlayer(&g);

	if (shot) {
#ifdef RTSIGH_SHOT
		int i;
		if (mvx >= 0) {
			for (i = 0; i < g.sim.nUnit; i++) g.sim.unit[i].selected = g.sim.unit[i].owner == PLAYER;
			simOrderMove(&g.sim, PLAYER, mvx, mvy);
		}
		for (i = 0; i < ticks; i++) simStep(&g.sim);
		draw(&g, &screen, NULL);
		if (writeShot(shot, &screen, g.world.palette)) { fprintf(stderr, "rtsigh: cannot write %s\n", shot); return 1; }
		printf("%s: %s, view at %d,%d, %d things, %d units, tick %u\n", shot, g.world.title, g.view.x, g.view.y,
		       g.world.nThing, g.sim.nUnit, g.sim.tick);
		for (i = 0; i < g.sim.nUnit; i++) {
			const Unit *u = &g.sim.unit[i];
			if (u->owner == PLAYER)
				printf("  unit type %d hp %d speed %d frame %d%s at square %d,%d (%d,%d px) path %d\n", u->type, u->hp,
				       g.sim.stats[u->type].speed, g.world.thing[u->thing].frame, g.world.thing[u->thing].mirror ? "m" : "", (u->x >> 8) / WORLD_SQ, (u->y >> 8) / WORLD_SQ, u->x >> 8, u->y >> 8, u->npath);
		}
		simFree(&g.sim); gfxFree(&screen); worldFree(&g.world);
		return 0;
#else
		fprintf(stderr, "rtsigh: built without --shot\n");
		return 1;
#endif
	}

	if (platInit(SCREEN_W, SCREEN_H, scale, "RTSigh")) { fprintf(stderr, "rtsigh: cannot open a window\n"); return 1; }
	platPalette(g.world.palette);
	memset(&in, 0, sizeof in);
	next = platMillis();
	while (!g.quit) {
		uint32_t now;
		platPoll(&in);
		now = platMillis();
		while ((int32_t)(now - next) >= 0 && !g.quit) { step(&g, &in); next += TICK_MS; }
		draw(&g, &screen, &in);
		platPresent(&screen);
		now = platMillis();
		if ((int32_t)(next - now) > 0) platSleep(next - now > 5 ? 5 : next - now);
	}
	platQuit();
	simFree(&g.sim); gfxFree(&screen); worldFree(&g.world);
	return 0;
}
