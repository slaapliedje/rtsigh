/* The game's menus before play. The main menu and the four race menus are the original's (layout
 * from WW.EXE and the running game); the list of custom scenarios is our own, on the original's
 * list picture, as the original asks with a Windows wizard there. See docs/formats.md. */
#ifndef MENU_H
#define MENU_H
#include "../src/res.h"
#include "../src/d3gr.h"
#include "gfx.h"
#include "../platform/plat.h"

enum { MENU_MAIN, MENU_RACE, MENU_SCENARIOS };
enum { MENU_STAY, MENU_QUIT, MENU_CAMPAIGN, MENU_LOAD, MENU_SCENARIO };   /* menuStep's answer */
#define MENU_MAX_SCENARIOS 64

typedef struct {
	Res r1, r4, text;
	D3gr pic; int picOk, picEntry;     /* the screen's picture (RES.004) */
	D3gr kit; int kitOk;               /* the race menu's buttons (RES.004 entry 14) */
	D3gr font, fontHi; int fontOk;     /* RES.001 247 and 248 */
	D3gr tiles; int tilesOk;           /* RES.001 201: the name boxes' pieces */
	uint8_t pal[768];
	int screen, race;
	char leader[32], clan[32];
	int editing;                       /* 0 none, 1 the leader's name, 2 the clan's name */
	int nscen, scenTop, scenPick;
	char scenTitle[MENU_MAX_SCENARIOS][64], scenMap[MENU_MAX_SCENARIOS][32];
	int pressed;                       /* the button the left button went down on, -1 none */
	char map[64];                      /* MENU_SCENARIO: the map to play */
} Menu;

int  menuOpen(Menu *m, const char *dir);  /* 0 on success */
void menuFree(Menu *m);
int  menuStep(Menu *m, Input *in);         /* once a frame; MENU_STAY or what to do */
void menuDraw(Menu *m, Surface *out, const Input *in);
void menuShowScreen(Menu *m);              /* loads the picture of m->screen (after changing it from outside) */
#endif
