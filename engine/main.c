/* rtsigh: the engine. For now it shows a War Wind 1 map and scrolls around it.
 *
 *   rtsigh [--shot OUT.png] [--at X,Y] [--scale N] WARWIND_DIR [MAP]
 *
 * WARWIND_DIR is the War Wind folder (with Data/), MAP a map under Data/ (default
 * NETWORK/LEVEL50.LVL, "Confluence"), or an archive entry such as SCENARIO/LEVELS.DAT:0.
 * --at puts the view's top-left at map pixel X,Y (default: centred on the player's units).
 * --scale sets the window size to N times 640x480 (default 2; the window can be resized).
 * --shot draws one frame into OUT.png without opening a window, and exits.
 * Keys: arrows or the mouse at the window edge scroll, Escape quits. */
#include "gfx.h"
#include "world.h"
#include "view.h"
#include "../platform/plat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef RTSIGH_SHOT
#include "../tools/png.h"
#endif

#define SCREEN_W 640
#define SCREEN_H 480
#define TICK_MS 33                     /* fixed simulation step: 30 a second */
#define SCROLL 12                      /* pixels per step */
#define EDGE 4                         /* mouse this close to the window edge scrolls */

typedef struct { World world; View view; int quit; } Game;

static void centreOnPlayer(Game *g)
{
	long sx = 0, sy = 0; int n = 0, i;
	for (i = 0; i < g->world.nThing; i++) {
		const Thing *t = &g->world.thing[i];
		if (t->owner == 1 && t->kind == THING_UNIT) { sx += t->x; sy += t->y; n++; }
	}
	if (!n) { sx = g->world.pw / 2; sy = g->world.ph / 2; n = 1; }
	g->view.x = (int)(sx / n) - (g->view.screen.x1 - g->view.screen.x0) / 2;
	g->view.y = (int)(sy / n) - (g->view.screen.y1 - g->view.screen.y0) / 2;
	viewScroll(&g->view, &g->world, 0, 0);
}

/* One fixed step of the game. */
static void step(Game *g, const Input *in)
{
	int dx = 0, dy = 0;
	if (in->key[KEY_LEFT]  || (in->mouseIn && in->mx < EDGE)) dx -= SCROLL;
	if (in->key[KEY_RIGHT] || (in->mouseIn && in->mx >= SCREEN_W - EDGE)) dx += SCROLL;
	if (in->key[KEY_UP]    || (in->mouseIn && in->my < EDGE)) dy -= SCROLL;
	if (in->key[KEY_DOWN]  || (in->mouseIn && in->my >= SCREEN_H - EDGE)) dy += SCROLL;
	viewScroll(&g->view, &g->world, dx, dy);
	if (in->key[KEY_ESCAPE] || in->quit) g->quit = 1;
}

static void draw(Game *g, Surface *s)
{
	viewDraw(&g->view, &g->world, s);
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
	static Game g; Surface screen; Input in; char err[256];
	const char *shot = NULL, *dir, *map = "NETWORK/LEVEL50.LVL"; int ax = -1, ay = -1, scale = 2, a = 1;
	uint32_t next;
	while (a < argc && argv[a][0] == '-' && argv[a][1] == '-') {
		if (!strcmp(argv[a], "--shot") && a + 1 < argc) shot = argv[a + 1], a += 2;
		else if (!strcmp(argv[a], "--at") && a + 1 < argc && sscanf(argv[a + 1], "%d,%d", &ax, &ay) == 2) a += 2;
		else if (!strcmp(argv[a], "--scale") && a + 1 < argc && (scale = atoi(argv[a + 1])) > 0) a += 2;
		else break;
	}
	if (a >= argc || argc - a > 2) {
		fprintf(stderr, "usage: rtsigh [--shot OUT.png] [--at X,Y] [--scale N] WARWIND_DIR [MAP]\n");
		return 1;
	}
	dir = argv[a];
	if (a + 1 < argc) map = argv[a + 1];
	if (worldLoadWW1(&g.world, dir, map, err, sizeof err)) { fprintf(stderr, "rtsigh: %s\n", err); return 1; }
	if (gfxInit(&screen, SCREEN_W, SCREEN_H)) { fprintf(stderr, "rtsigh: out of memory\n"); return 1; }
	g.view.screen = (Rect){ 0, 0, SCREEN_W, SCREEN_H };
	if (ax >= 0) { g.view.x = ax; g.view.y = ay; viewScroll(&g.view, &g.world, 0, 0); }
	else centreOnPlayer(&g);

	if (shot) {
#ifdef RTSIGH_SHOT
		draw(&g, &screen);
		if (writeShot(shot, &screen, g.world.palette)) { fprintf(stderr, "rtsigh: cannot write %s\n", shot); return 1; }
		printf("%s: %s, view at %d,%d, %d things\n", shot, g.world.title, g.view.x, g.view.y, g.world.nThing);
		gfxFree(&screen); worldFree(&g.world);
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
		draw(&g, &screen);
		platPresent(&screen);
		now = platMillis();
		if ((int32_t)(next - now) > 0) platSleep(next - now > 5 ? 5 : next - now);
	}
	platQuit();
	gfxFree(&screen); worldFree(&g.world);
	return 0;
}
