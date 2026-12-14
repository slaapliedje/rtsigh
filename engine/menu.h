/* The game's menus before play. The main menu and the four race menus are the original's (layout
 * from WW.EXE and the running game); the list of custom scenarios is our own, on the original's
 * list picture, as the original asks with a Windows wizard there. See docs/formats.md. */
#ifndef MENU_H
#define MENU_H
#include "../src/res.h"
#include "../src/d3gr.h"
#include "gfx.h"
#include "../platform/plat.h"

enum { MENU_MAIN, MENU_RACE, MENU_SCENARIOS, MENU_SETUP, MENU_NET };   /* MENU_NET: network play's screen (ours): a name, an address, host or join */
enum { MENU_WHO_CLOSED, MENU_WHO_YOU, MENU_WHO_COMPUTER, MENU_WHO_REMOTE };   /* a slot on the setup screen (REMOTE: a person at another machine, network play) */
enum { MENU_PAGE_NONE, MENU_PAGE_IDEOLOGY, MENU_PAGE_CREDITS, MENU_PAGE_TEAM };   /* shown over a menu */
enum { MENU_STAY, MENU_QUIT, MENU_CAMPAIGN, MENU_LOAD, MENU_SCENARIO, MENU_BUILTIN, MENU_TUTORIAL, MENU_NET_HOST, MENU_NET_JOIN, MENU_EDITOR };   /* menuStep's answer (MENU_TUTORIAL: War Wind II's first tutorial) */
#define MENU_MAX_SCENARIOS 128

#include "optpanel.h"
#include "scenario.h"

typedef struct {
	Res r1, r4, text;
	D3gr pic; int picOk, picEntry;     /* the screen's picture (RES.004) */
	D3gr kit; int kitOk;               /* the race menu's buttons (RES.004 entry 14) */
	D3gr font, fontHi; int fontOk;     /* RES.001 247 and 248 */
	D3gr tiles; int tilesOk;           /* RES.001 201: the name boxes' pieces */
	uint8_t pal[768];
	int screen, race;
	char leader[32], clan[32];
	int editing;                       /* 0 none, 1 the leader's name, 2 the clan's name, 3 netName, 4 netAddr */
	int nscen, scenTop, scenPick;
	char scenTitle[MENU_MAX_SCENARIOS][64], scenMap[MENU_MAX_SCENARIOS][32], scenTag[MENU_MAX_SCENARIOS][16];
	char scenPath[MENU_MAX_SCENARIOS][400];   /* a map of one's own (after the game's, marked *): its full path; empty for the game's */
	int nscenGame;                     /* how many of the list are the game's */
	/* the setup screen (ours, with the original wizard's choices): the scenario picked and who plays it */
	Scenario sc;
	int me;                            /* the slot the player takes, 0 none */
	int who[9], srace[9];              /* MENU_WHO_*; race 0-3, 4 the map's */
	char setupDesc[1024]; int setupDescLines;
	/* network play (net.h; set by the caller): the set-up screen is the lobby */
	int net;                           /* 0 none; 1 this machine hosts (its set-up goes to the others); 2 joined (it shows the host's, and asks for a slot) */
	char remoteName[9][16];            /* by slot: the name of the person at another machine who has it */
	char netLine[160];                 /* what the lobby has to say, under the slots */
	int askSlot;                       /* joined: the slot clicked, for the caller to ask the host for (0 none) */
	int leave;                         /* joined: the player left the lobby (Back, Escape), for the caller */
	char netName[16], netAddr[64];     /* the network screen's: the player's name, the host's address (ADDRESS[:PORT]) */
	int pressed;                       /* the button the left button went down on, -1 none */
	char map[1024];                    /* MENU_SCENARIO: the map to play (a map of one's own by its full path) */
	Options *opt;                      /* the settings the options panel changes (set by the caller) */
	char optPath[1024];                /* where Accept saves them; empty: not saved */
	int optOpen;                       /* the options panel is open over the race menu */
	int wantMovie;                     /* set by a click: 1 the opening cinematic, 2 the race's earned cinematics; the caller plays and clears it */
	OptPanel panel;
	/* the ideology page and the credits (WW.EXE 0x46d65b and 0x4718fc) */
	char dir[1024];
	int page;                          /* MENU_PAGE_* */
	D3gr pageFont; int pageFontOk;     /* RES.001 251 + race (ideology), 253 (credits) */
	char *pageText; int pageLines, pageTop;   /* the ideology's wrapped lines, each ending in 0 */
	char *credits; int creditLines;    /* credits.txt's lines, each ending in 0 */
	int creditY;                       /* the first line's y: 480, then 2 less each 1/25 s */
	uint32_t creditStart;              /* platMillis() when they started */
	int sfx;                           /* the effect of a button pressed this step, for the caller to play and clear; 0 none */
	int lockStep;                      /* set by the caller: a frame of the credits each menuStep (the bot) */
	uint8_t creditPal[768];            /* RES.004 93 */
	int palChanged;                    /* the caller shows menuPalette() and clears it */
	D3gr teamPic; int teamPicOk;       /* RES.004 92 */
	short team[35][4]; int teamOk;
	int two;                           /* War Wind II's main menu (WARWIND2.EXE 0x424540, 0x424610); race is then the campaign: 0 S.U.N., 1 Overlord, 2 Marines, 3 Descendants */
	uint32_t notYet;                   /* War Wind II: platMillis() until which "not in yet" stands where the hints go (ours) */
	/* War Wind II's campaign screen (screen MENU_RACE; WARWIND2.EXE 0x420000, 0x41ad80): RES.001 892 in kit, palette RES.001 0 */
	uint8_t pal2[768];                  /* WW2: the screens after the main menu; WW1: the scenario list's (RES.004 24) */
	int listPalOk;
	D3gr fontL, fontHiL;                /* WW1: the fonts recoloured for pal2 (ours) */
	uint8_t *fontLPix, *fontHiLPix;
	int fontLOk;
	char brief2[8192]; int brief2Lines, brief2Top;   /* the campaign's first briefing, wrapped */
	Res r5; D3gr box2, opt2; int box2Ok, opt2Ok;      /* War Wind II's box pieces (RES.005 75) and panels' kit (RES.004 11), for the options panels */
} Menu;

int  menuOpen(Menu *m, const char *dir);  /* 0 on success */
void menuFree(Menu *m);
int  menuStep(Menu *m, Input *in);         /* once a frame; MENU_STAY or what to do */
void menuDraw(Menu *m, Surface *out, const Input *in);
void menuShowScreen(Menu *m);
const uint8_t *menuPalette(const Menu *m);   /* the palette of what is shown now */
void menuPageOpen(Menu *m, int page);       /* MENU_PAGE_IDEOLOGY or MENU_PAGE_CREDITS */
void menuSetupOpen(Menu *m, int pick);      /* the setup screen for scenario pick of the list */
/* The maps of one's own in folder own (the editor's), after the game's scenarios on the list. */
void menuOwnMaps(Menu *m, const char *own);
void menuLobbyOpen(Menu *m, int joined);
void menuNetOpen(Menu *m, const char *line);   /* network play's screen, saying line (may be empty) */   /* network play: the host to the list of custom games, a joined machine to the host's set-up */
/* The buttons on the screen now, for the bot: id (main: what it does; race: R_*; list: 100 Accept,
 * 101 up, 102 down, 103 Back, else the scenario number), then x0, y0, x1, y1 inclusive. */
int  menuButtons(const Menu *m, int out[][5], int max);
/* The options panel (seen on the race menu): open, then step and draw it; menuOptionsStep returns
 * 1 when it closes. Also used over a game, with the menu's palette. */
void menuOptionsOpen(Menu *m, int sound);   /* sound: the sound panel */
int  menuOptionsStep(Menu *m, Input *in);
void menuOptionsDraw(Menu *m, Surface *out, const Input *in);              /* loads the picture of m->screen (after changing it from outside) */
#endif
