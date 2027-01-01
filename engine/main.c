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
 *   --select T    (with --shot) select the player's units of unit type T
 *   --bar         (with --select) open the first selected unit's command bar
 *   --resources N the resource counter shows N (until the economy keeps it)
 *   --fog STYLE   smooth (default), classic (the original's checkerboard) or off
 *   --size WxH    the play screen's size (640x480, the original's, to 7680x4320); menus stay 640x480
 *   --fullscreen  the whole display (Alt + Enter switches); --vsync 0|1
 * Mouse: left click or drag selects, right click sends the selected units there; right click on
 * one of your selected units opens its command bar (or press the command's letter: M move, A
 * attack, S stop), then a left click gives the order. On the minimap,
 * left moves the view, right sends the selected units. Arrow keys or the mouse at the window edge
 * scroll; Escape quits. */
#include "gfx.h"
#include "audit.h"
#include "ww2exe.h"
#include "world.h"
#include "view.h"
#include "sim.h"
#include "order.h"
#include "net.h"
#include "fog.h"
#include "scene.h"
#include "options.h"
#include "sound.h"
#include "midi.h"
#include "bot.h"
#include "ww1exe.h"
#include <dirent.h>
#include <strings.h>
#include "minimap.h"
#include "ui.h"
#include "ui2.h"
#include "scenario.h"
#include "ai.h"
#include "victory.h"
#include "hall.h"
#include "save.h"
#include "menu.h"
#include "pointer.h"
#include "icons.h"
#include "../src/peicon.h"
#include "editor.h"
#include "findgame.h"
#include "cinema.h"
#include "ww1exe.h"
#include "../platform/plat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#ifdef RTSIGH_SHOT
#include "../tools/png.h"
#endif

#define SCREEN_W 640
#define SCREEN_H 480
#define SIDE_W (SCREEN_W - UI_VIEW_W)   /* the sidebar's width and the bottom bar's height */
#define BAR_H (SCREEN_H - UI_VIEW_H)
#define FOG_EVERY 6                    /* recompute sight every 6 steps (0.2 s) */
#define TICK_MS (1000 / SIM_HZ)
static void lap(int k);                /* RTSIGH_TIME: the time since the last lap goes to part k */
#define SCROLL 12                      /* pixels per step */
#define EDGE 4                         /* mouse this close to the window edge scrolls */
static int thePlayer = 1;
#define PLAYER thePlayer               /* the human player's number on the map: 1, or the slot chosen for a scenario */
#define DRAG 4                         /* a press that moves less than this is a click */

#define PEND2_PERSUADE 2000            /* War Wind II's waiting orders in g->pending: a click on who is to be hired, */
#define PEND2_EXTEND   2001            /* on the unit that takes extended training, */
#define PEND2_REPAIR   2003            /* on what the selected units are to repair, */
#define PEND2_UNLOAD   2004            /* on where the selected vehicles' riders are to get out, */
#define PEND2_TAME     2005            /* on the animal to tame, */
#define PEND2_PACIFY   2006            /* on the creature to pacify, */
#define PEND2_MOUNT    2007            /* on the Bonca the Cavalier is to mount (caster), */
#define PEND2_BURROW   2008            /* on the square the selected Burrowers are to come up on, */
#define PEND2_EXPLORE  2009            /* on a square in the direction the selected units are to explore, */
#define PEND2_USE      2002            /* on the square a bomb is thrown at or a Teleport Device takes its holder to (caster, useSlot), */
#define PEND2_LAY      2010            /* + LAY2_: on the square a mine, an alarm or a bomb is laid on (builder), */
#define PEND2_CAST     2050            /* + the spell (SPELL2_): on the square it is cast at (caster), */
#define PEND2_TRAIN    2100            /* + the type: on the unit to train into it */
#define PEND2_MAKE     2300            /* + the unit type: on the square a machine is to be made on (builder) */
#define PLACE_PIECE 100                /* g->placing at or above: a wall or road piece, PLACE_PIECE + PIECE_ kind */
#define PLACE_VEHICLE 200              /* at or above: a vehicle, PLACE_VEHICLE + 0 Truck, 1 Barge, 2 Cruiser */

typedef struct { uint8_t seen, mirror; uint16_t frame; int32_t x, y; } Ghost;   /* where a unit was last seen */

typedef struct {
	World world; View view; Sim sim; Fog fog; Minimap minimap; Ui ui; Ai ai; Victory victory; int quit;
	Ui2 ui2; int two;                  /* War Wind II: its own play screen (ui2.h) */
	int level2;                        /* War Wind II: a campaign mission, the map 1-48 (LEVELS.DAT slot + 1); 0 not */
	int nextLevel2;                    /* the map that follows it once won (victoryNext2) */
	int note2;                         /* 1 + the unit whose words are on the screen (the game stands still), 0 none */
	int shop2; Rect shopAt[SIM_SHOP2 + 1];   /* 1 + the trader whose list is on the screen (the game stands still), and where its lines are clicked */
	int ask2; Rect askAt[2];           /* 1 + the question the won map ends in, and where its answers are clicked */
	int carry2;                        /* this map was reached by winning the one before: who leads and who comes along is asked (again when it is played again) */
	int useSlot;                       /* War Wind II: PEND2_USE: the place of the thing in the caster's hands */
	int brief2, briefLines2; Rect briefAt[2];   /* War Wind II: the mission's words and "Start Game?" are up over the standing map (0x476b40 puts them up at every start that is not a load) */
	int carryUp; Ui2Heroes heroes;    /* that screen is up (the game stands still), and its state */
	uint8_t heroPal[768];              /* its palette, RES.001 0 */
	int ended;                         /* the end screen is up: GAME_WON or GAME_LOST, 0 = playing */
	int newPalette;                    /* the palette changed: the platform must be told */
	uint8_t endPalette[768];
	long endStat[6];
	const char *dir; char map[1024];   /* what is being played (a map of one's own by its full path) */
	int fogMode, noAi;
	Options opt;                       /* the player's settings (options.cfg in the user's data folder) */
	int fogForced;                     /* --fog given: it wins over the setting */
	int speedAcc;                      /* game speed: simulation steps owed, in quarters */
	Sound *snd;                        /* NULL in shots */
	/* A larger play screen (ours; docs/rules.md): the view grows, the sidebar keeps to the right
	 * edge and the bottom bar to the bottom. The interface is still drawn as on 640 x 480, into
	 * `panel`, and its two parts copied to their places; `chrome` is it with nothing selected,
	 * for the stretches that fill the extra length. Menus, briefings and the like stay 640 x 480. */
	int W, H;                          /* the play screen's size; 640 x 480 the original's */
	Surface big, panel, chrome;        /* big.px NULL at the original's size */
	uint32_t loops;                    /* the lasting sounds now on (effects 86 + bit) */
	Midi midi;                         /* MIDI out, when a port is there */
	char midiDir[1024], midiName[12][16];
	int midiTrack, midiWanted;         /* the track the MIDI player has, -1 none; the port opened for */
	void *menu;                        /* the menus (Menu *), for the options panel over a game */
	int slot;                          /* a campaign mission: LEVELS.DAT slot (race x 7 + mission), -1 not */
	int16_t way[4][2]; int nway;       /* way points being set with ALT (WW.EXE's "rubber band") */
	int loaded;                        /* startMap is for a saved game: its player stands */
	char tag[16];                      /* a scenario's file in Data/NETWORK; empty: found by the map */
	int setup, who[9], srace[9];       /* the setup screen's choices (MENU_WHO_*, race 0-3 or 4 the map's); setup 0: the scenario's own */
	int crace, ck;                     /* a campaign map's race and place: 0-6 the missions, 7-9 the built-in scenarios (WW.EXE's table) */
	int builtIn;                       /* WW.EXE's "Built In Scenarios" value: which of the three comes next (0 or 7, 1, 3) */
	int metOld;                        /* a game was just loaded: what stands on explored ground counts as met (which was met is not saved) */
	int fogWas, wonAll;                /* cheats: the fog style before the map was shown; the campaign won outright */
	int paused;                        /* the tactical pause (ours): the game waits, orders are still taken */
	Net net;                           /* network play (net.h): the lobby, then the game every machine runs */
	char netName[16];                  /* this machine's player's name there (--name) */
	char recPath[1024]; FILE *rec; uint32_t recNext;   /* --record: the file, open from the first step, and the step of the next sum */
	FILE *play; int playState; uint8_t playKind; Order playOrder; uint32_t playTick, playSum;   /* --replay: the file, 1 playing, 2 same, 3 not the same; the record read next */
	int ctrl, alt, space;              /* the keys held with this frame's click */
	int wayBar;                        /* War Wind II: Waypoint was clicked in the bar: the next clicks are way points, as with ALT held (0x4c6198) */
	char say[48]; int saying;          /* the message line (Enter): what is typed so far */
	int group[10][32], ngroup[10];     /* the number keys' groups: unit indices */
	int battleX, battleY;              /* the square of the last fight near the player's units, -1 none */
	int next;                          /* set at the end screen: 1 next mission, 2 the same again, 3 quit */
	int briefing;                      /* the briefing is up before a campaign mission */
	Hall hall; int hallState;          /* the Hall of Heroes between missions: -1 not up, 0 adding units, 1 choosing them */
	int askUnits;                      /* the briefing's "Did you select units?" is up */
	int heroesIn;                      /* the chosen heroes are on the map */
	int mapOn;                         /* a map is loaded (endMap frees it) */
	int gmenu, gask;                   /* the game menu is open; its question (RES.000 string), 0 none */
	int reviewing;                     /* the briefing reopened from the game menu */
	int exitAll;                       /* Quit game: leave the program, not just the map */
	Cinema cin;                        /* the cinematics */
	char movie[10][24]; int nmovie;    /* those to show before the game goes on ("TH/TH1MS") */
	int earned[4];                     /* per race: bits 0-5 the cinematics after missions 1-6, 6 the defeat, 7 and 8 the endings (8: the Tha'Roon's other one) */
	int earned2[4];                    /* War Wind II, per side 1-4: bit n the film after the campaign's map n + 1, won (the game's "Scenario Victories") */
	char earnedPath[420];
	char clanBuf[64];                  /* the clan's name, when it came from a saved game */
	char loadPath[512]; int wantLoad;  /* a saved game to load at the end of this frame */
	uint8_t briefPalette[768];
	const char *clan;                  /* the clan's name in the briefings */
	long carried;                      /* influence at the end of the last campaign mission, -1 none */
	Ghost *ghost;
	const D3gr **realSet;              /* per unit: its own sprite set while it is drawn disguised */
	int mapDrag;                       /* left button went down on the minimap */
	long resources;                    /* --resources, -1 = the scenario's */
	int pending;                       /* command waiting for a left click on the map, -1 none */
	int hint2;                         /* War Wind II: the RES.000 string of the order that waits for a click, -1 none */
	int placing, builder;              /* building type being placed (-1 none; PLACE_PIECE + kind: a wall or road) and who builds it */
	int selB;                          /* the selected building, -1 none (a click on it with no unit there) */
	int caster;                        /* the unit whose spell (pending = CMD_SPELLS + spell) waits for its target */
	uint8_t okColour, badColour;
	int dragging, dx0, dy0;            /* left button held: where it went down (screen) */
	int autoSig, autoOff;              /* the selection the command bar was last opened for (OPT_AUTOBAR); autoOff: never (bot mode) */
	int lining, lx0, ly0;              /* War Wind II: the button went down for a road, barricade or fence: the square the line starts on */
	uint8_t selColour, dragColour;
} Game;

/* How the answer to an order is told to the player who gave it (Order.report; order.h). */
enum { REP_NONE, REP_1, REP_2, REP_CAST2, REP_WAY, REP_GROUP, REP_HIRE1, REP_USE2, REP_BUY2 };
static void orderStart(Game *g, Order *o, int op, int extra);
static int give(Game *g, Order *o, int report);
static int applyCome(Game *g, const Order *o, int mine, OrderOut *out);

static uint8_t nearestColour(const uint8_t *pal, int r, int g, int b)
{
	int i, best = 0; long bd = -1;
	for (i = 1; i < 256; i++) {
		long d = (long)(pal[3 * i] - r) * (pal[3 * i] - r) + (long)(pal[3 * i + 1] - g) * (pal[3 * i + 1] - g) + (long)(pal[3 * i + 2] - b) * (pal[3 * i + 2] - b);
		if (bd < 0 || d < bd) { bd = d; best = i; }
	}
	return (uint8_t)best;
}

static void shiftRect(Rect *r, int dx, int dy) { r->x0 += dx; r->x1 += dx; r->y0 += dy; r->y1 += dy; }

static void shiftMouse(Input *in, int dx, int dy)
{
	in->mx += dx; in->pmx += dx; in->rmx += dx;
	in->my += dy; in->pmy += dy; in->rmy += dy;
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
	for (i = 0; i < g->sim.nUnit; i++)
		if (g->sim.unit[i].thing == thing) return g->sim.unit[i].state == UNIT_ALIVE ? &g->sim.unit[i] : NULL;
	return NULL;
}

/* WW.EXE's race of a unit type (its voices): the races' blocks, then heroes and the rest; -1 none. */
static int voiceRace(int t)
{
	if (t >= 12 && t < 52) return (t - 12) / 10;
	if (t >= 52 && t < 55) return 0;
	if (t >= 55 && t < 58) return 2;
	if (t >= 58 && t < 61) return 3;
	if (t >= 61 && t < 64) return 1;
	if (t >= 67 && t < 71) return t - 67;
	return t == 66 ? 0 : t == 64 ? 1 : t == 65 ? 2 : -1;
}

/* The sound for clicking a unit or building (WW.EXE): an unfinished building 484, a finished one
 * 152 + its type; the player's units 425 + race x 3 + 0 (workers), 2 (ranks 2-3) or 1 (the rest);
 * an owned creature the middle voice of the player's race; another player's units 401 + race x 3
 * (+ the same), creatures 113 + their type. */
static void clickSound(Game *g, int unit, int building)
{
	int id = -1;
	if (!g->snd) return;
	if (building >= 0) {
		const Thing *b = &g->world.thing[building];
		id = g->sim.bhp[building] < g->sim.bstats[b->type].hp ? 484 : 152 + (b->type < 24 ? b->type : 0);
	} else if (unit >= 0) {
		const Unit *u = &g->sim.unit[unit];
		int r = voiceRace(u->type), gr = g->sim.stats[u->type].group, k = gr == 1 ? 0 : gr == 2 || gr == 3 ? 2 : 1;
		if (u->owner == PLAYER) id = r < 0 ? 426 + g->ui.race * 3 : 425 + r * 3 + k;
		else id = r < 0 ? 113 + u->type : 401 + r * 3 + k;
	}
	soundPlay(g->snd, id);
}

/* The simulation's events as sounds (WW.EXE's calls; docs/formats.md, Sound). A sound tied to a
 * place or unit is heard when it is on screen (22 x 20 squares from the view's corner) or the unit
 * is selected (0x47c264); the player's own notices are heard anywhere (0x47c92c). */
static const uint16_t spellSound[20] = {   /* WW.EXE's spell handlers; Crumbling and spell 13 play none */
	461, 463, 462, 464, 465, 467, 0, 466, 468, 469, 473, 472, 470, 0, 471, 475, 477, 474, 478, 476 };

static void fx(Game *g, int id) { if (g->snd && id >= 0) soundPlay(g->snd, id); }

static int heardAt(const Game *g, int sx, int sy)
{
	int vx = g->view.x / WORLD_SQ, vy = g->view.y / WORLD_SQ;
	int w = (g->view.screen.x1 - g->view.screen.x0 + WORLD_SQ - 1) / WORLD_SQ, h = (g->view.screen.y1 - g->view.screen.y0 + WORLD_SQ - 1) / WORLD_SQ;
	if (w < 22) w = 22;                                 /* WW.EXE's 22 x 20; more on a larger play screen */
	if (h < 20) h = 20;
	return sx >= vx && sx <= vx + w && sy >= vy && sy <= vy + h;
}

static int voiceKind(const Game *g, int type)        /* WW.EXE's table 0x4b6d86: the six voices of a race by rank */
{
	static const uint8_t k[11] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5 };
	int gr = g->sim.stats[type].group;
	return gr < 11 ? k[gr] : 0;
}

static int voiceOf3(const Game *g, int type)         /* the three voices of a race: leader 0, ranks 2-3 2, the rest 1 */
{
	int gr = g->sim.stats[type].group;
	return gr == 1 ? 0 : gr == 2 || gr == 3 ? 2 : 1;
}

/* A unit's blow or shot, or a worker's stroke (0x47c368): creatures 113 + type, a race's units
 * race x 6 + voice, heroes 15 + type; every Obblinox unit's is 485 (the code plays that for race 1
 * unless the unit is in action 1, which no striking unit is). */
static int strikeSound(const Game *g, int type)
{
	if (simIsVehicle(type)) return -1;
	if (type < 12) return 113 + type;
	if (type >= 52) return 15 + type;
	return (type - 12) / 10 == 1 ? 485 : (type - 12) / 10 * 6 + voiceKind(g, type);
}

/* A unit falling (0x47c2d8): creatures 125 + type, a race's units 24 + race x 6 + voice, heroes type - 4. */
static int fallSound(const Game *g, int type)
{
	if (simIsVehicle(type)) return -1;
	if (type < 12) return 125 + type;
	if (type >= 52) return type - 4;
	return 24 + (type - 12) / 10 * 6 + voiceKind(g, type);
}

/* "We are under attack" (0x45b31a): something of the player's is hit out of view; the player's
 * race's 146 + race, not while it still plays. */
static void alarm(Game *g, int sx, int sy)
{
	if (!g->snd || heardAt(g, sx, sy) || soundPlaying(g->snd, 146 + (g->ui.race & 3))) return;
	soundPlay(g->snd, 146 + (g->ui.race & 3));
}

static void eventSounds(Game *g)
{
	int i;
	for (i = 0; i < g->sim.nev; i++) {                  /* the last fight by the player's units, for the leader's portrait */
		int k = g->sim.ev[i].kind, j;
		if (k == SIM_EV_SAY) { if (g->sim.ev[i].a >> 24 == PLAYER || !(g->sim.ev[i].a >> 24)) uiMessageString(&g->ui, g->sim.ev[i].a & 0xffffff); continue; }   /* the words of this machine's player's unit */
		if (k == SIM_EV_ALARM && g->two) {                  /* one of the player's alarms has begun to ring: its name on the message line (ours, until the game's sound for it, 0x800200db, is played) */
			int a = g->sim.ev[i].a; char buf[96];
			if (a >= 0 && a < g->world.nThing && g->world.thing[a].owner == PLAYER) uiMessageText(&g->ui, ui2Text(&g->ui2, 236, buf, sizeof buf));
			continue;
		}
		if (k == SIM_EV_NOCAST && g->two) {                 /* a spell of the player's came to nothing where it was to be cast (0x48c880) */
			int a = g->sim.ev[i].a; char buf[96];
			if (a >= 0 && a < g->sim.nUnit && g->sim.unit[a].owner == PLAYER) uiMessageText(&g->ui, ui2Text(&g->ui2, 1051, buf, sizeof buf));
			continue;
		}
		if (k == SIM_EV_NOFUNDS) { if (g->sim.ev[i].a == PLAYER) uiMessageText(&g->ui, "Not enough resources for the building: the plan is dropped."); continue; }   /* our own words */
		if (k == SIM_EV_NOWAY && g->sim.ev[i].a != PLAYER) continue;
		if (k == SIM_EV_NOWAY) { uiMessageText(&g->ui, "No way to the building site: the plan is dropped."); continue; }   /* our own words */
		if (k != SIM_EV_FIRE && k != SIM_EV_LAND && k != SIM_EV_DEATH && k != SIM_EV_STRUCT_HIT && k != SIM_EV_MINE) continue;
		for (j = 0; j < g->sim.nUnit; j++) {
			const Unit *u = &g->sim.unit[j];
			if (u->owner == PLAYER && u->state == UNIT_ALIVE && abs(u->sx - g->sim.ev[i].sx) <= 3 && abs(u->sy - g->sim.ev[i].sy) <= 3) { g->battleX = g->sim.ev[i].sx; g->battleY = g->sim.ev[i].sy; break; }
		}
	}
	for (i = 0; i < g->sim.nev && g->snd; i++) {
		int kind = g->sim.ev[i].kind, a = g->sim.ev[i].a, c = a > 3 ? 3 : a, sx = g->sim.ev[i].sx, sy = g->sim.ev[i].sy;
		int here = heardAt(g, sx, sy);
		const Unit *u = (kind == SIM_EV_DEATH || kind == SIM_EV_ATTACK || kind == SIM_EV_HURT || kind == SIM_EV_PICKUP || kind == SIM_EV_DROP ||
		                 kind == SIM_EV_JOIN || kind == SIM_EV_WORK) && a < g->sim.nUnit ? &g->sim.unit[a] : NULL;
		int near = here || (u && u->selected && u->owner == PLAYER);
		switch (kind) {
		case SIM_EV_FIRE: if (here) fx(g, 176 + c); break;
		case SIM_EV_LAND: if (here) fx(g, 180 + c); break;
		case SIM_EV_SPELL: if (here && a < 20 && spellSound[a]) fx(g, spellSound[a]); break;
		case SIM_EV_STRUCT_HIT: case SIM_EV_RAZED: case SIM_EV_WALL_BROKEN:
			if (here) fx(g, kind == SIM_EV_STRUCT_HIT ? 480 : kind == SIM_EV_RAZED ? 481 : 483);
			if (a < g->world.nThing && g->world.thing[a].owner == PLAYER) alarm(g, sx, sy);
			break;
		case SIM_EV_MINE: if (here) fx(g, 151); break;     /* WW.EXE 0x80020097 */
		case SIM_EV_DRONE: if (here) fx(g, a); break;      /* the simulation names the effect */
		case SIM_EV_ATTACK: if (u && near) fx(g, strikeSound(g, u->type)); break;
		case SIM_EV_WORK: if (u && u->selected && u->owner == PLAYER) fx(g, strikeSound(g, u->type)); break;   /* a worker's strokes only when it is selected (0x47c368) */
		case SIM_EV_HURT:                                  /* hit and standing (0x45b0a7): a race's unit cries out; the two plants have their own */
			if (!u) break;
			if (near && voiceRace(u->type) >= 0) fx(g, 413 + voiceRace(u->type) * 3 + voiceOf3(g, u->type));
			else if (near && (u->type == 7 || u->type == 10)) fx(g, u->type == 7 ? 140 : 141);
			if (u->owner == PLAYER) alarm(g, sx, sy);
			break;
		case SIM_EV_DEATH:
			if (!u) break;
			if (near) { fx(g, fallSound(g, u->type)); if (u->type == 2) fx(g, 139); }   /* 0x45a4cf: creature 2's own as well */
			break;
		case SIM_EV_PICKUP:                                /* 0x438dec: the unit's race's voice, the player's race for one of none (or of race 0, as the code tests) */
			if (u && near) { int r = voiceRace(u->type); fx(g, 449 + (r > 0 ? r : g->ui.race & 3) * 3 + voiceOf3(g, u->type)); }
			break;
		case SIM_EV_DROP: if (near) fx(g, 150); break;     /* 0x430325 */
		case SIM_EV_DONE: if (a == PLAYER) fx(g, 495); break;    /* training, an upgrade, research, a building: the player's, anywhere (0x47c92c) */
		case SIM_EV_FOUND: if (a == PLAYER) fx(g, 479); break;   /* 0x42ed91 */
		case SIM_EV_JOIN: fx(g, 496); break;               /* 0x48bc53 */
		default: break;
		}
	}
	g->sim.nev = 0;
}

/* The sounds that last while something on screen moves (WW.EXE 0x47c730 asks for them each frame,
 * 0x47c6b4 starts those asked for and stops the rest): effects 86-106. Riders (the fourth unit of
 * each race and three heroes), vehicles (another when under half their hit points) and drones. */
static void loopSounds(Game *g, int playing)
{
	uint32_t want = 0;
	int i;
	if (!g->snd) return;
	for (i = 0; playing && i < g->sim.nUnit; i++) {
		const Unit *u = &g->sim.unit[i];
		int t = u->type, k = -1;
		if ((u->state != UNIT_ALIVE && u->state != UNIT_FLYING) || !heardAt(g, u->sx, u->sy)) continue;
		if (u->state == UNIT_ALIVE && !u->npath && u->nx < 0) continue;          /* standing still */
		if (!fogSees(&g->fog, u->sx, u->sy)) continue;
		if (simIsDrone(t)) k = t == SIM_DRONE ? 3 : 2;
		else if (simIsVehicle(t)) {
			int kind = t - SIM_VEHICLE, weak = u->hp < g->sim.stats[t].hp / 2;
			k = kind == 0 || kind == 4 ? (weak ? 17 : 10) : kind == 1 ? (weak ? 18 : 11) : kind == 2 ? (weak ? 19 : 12) : kind == 3 ? 13 : -1;
		} else k = t == 15 ? 6 : t == 25 ? 7 : t == 35 ? 8 : t == 45 ? 9 : t == 68 ? 4 : t == 70 ? 20 : -1;
		if (k >= 0) want |= 1u << k;
	}
	for (i = 0; i < 21; i++) {
		if (want >> i & 1) { if (!soundPlaying(g->snd, 86 + i)) soundPlay(g->snd, 86 + i); }
		else if (g->loops >> i & 1) soundStop(g->snd, 86 + i);
	}
	g->loops = want;
}

/* The music for what is on screen (WW.EXE's tracks): 10 in the menus, 1 on the campaign
 * screens, the player's choice in play; the volumes from the options. */
/* The MIDI file of a track in Data/MIDI, whatever the case of its name on disk; 0 found. */
static int midiFile(Game *g, int track, char *out, size_t n)
{
	DIR *d; struct dirent *e; int ok = 0;
	if (track < 0 || track > 11 || !g->midiName[track][0] || !(d = opendir(g->midiDir))) return -1;
	while ((e = readdir(d)))
		if (!strcasecmp(e->d_name, g->midiName[track])) { snprintf(out, n, "%s/%s", g->midiDir, e->d_name); ok = 1; break; }
	closedir(d);
	return ok ? 0 : -1;
}

/* The music for what is on screen: with MIDI chosen and a port open, the track's MIDI file (as
 * the original does without RES.003), else, or when the file is missing, the recording. */
static void openSound(Game *g, const char *dir)
{
	static Sound snd;
	char exe[1100];
	soundOpen(&snd, dir); g->snd = &snd;
	snprintf(g->midiDir, sizeof g->midiDir, "%s/Data/MIDI", dir);
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (ww1ExeMidiNames(exe, g->midiName)) memset(g->midiName, 0, sizeof g->midiName);
	g->midiTrack = -1;
	if (!snd.on) fprintf(stderr, "rtsigh: no sound\n");
}

static void soundFollow(Game *g, int inMenu)
{
	static int lastFx = -1, lastMusic = -1;
	const int *v = g->opt.v;
	int track = !v[OPT_MUSIC] ? -1 : inMenu == 2 ? 12 : inMenu ? 10 : g->briefing ? 1 : v[OPT_TRACK];   /* WW.EXE: the credits ask for 12 */
	char path[1400];
	if (!g->snd || g->snd->quiet) return;
	if (v[OPT_MIDI] && !g->midi.open && g->midiWanted == 0) {
		g->midiWanted = 1;
		if (midiOpen(&g->midi, g->opt.midiPort)) fprintf(stderr, "rtsigh: no MIDI port%s%s\n", g->opt.midiPort[0] ? " matching " : "", g->opt.midiPort);
		else fprintf(stderr, "rtsigh: MIDI music to %s\n", platMidiName());
	}
	if (!v[OPT_MIDI] && g->midi.open) { midiClose(&g->midi); g->midiTrack = -1; g->midiWanted = 0; }
	{
		int fx = v[OPT_SFX] ? v[OPT_SFXVOL] : 0;     /* WW.EXE: effects off play at -100 dB */
		static uint32_t lastPreview;
		if (fx != lastFx && lastFx >= 0 && platMillis() - lastPreview > 600) { soundVolume(g->snd, fx, v[OPT_MUSICVOL]); soundPlay(g->snd, 486); lastPreview = platMillis(); }   /* WW.EXE: a sample while the slider moves */
		if (fx != lastFx || v[OPT_MUSICVOL] != lastMusic) {
			soundVolume(g->snd, fx, v[OPT_MUSICVOL]); midiVolume(&g->midi, v[OPT_MUSICVOL]);
			lastFx = fx; lastMusic = v[OPT_MUSICVOL];
		}
	}
	if (g->midi.open && track >= 0 && !midiFile(g, track, path, sizeof path)) {
		soundMusic(g->snd, -1);
		if (g->midiTrack != track) { midiPlay(&g->midi, path); g->midiTrack = track; }
		return;
	}
	if (g->midiTrack >= 0) { midiStop(&g->midi); g->midiTrack = -1; }
	soundMusic(g->snd, track);
}

/* Shift held (add): a click adds the unit under the mouse to the selection or takes it out, a box
 * adds what it holds; only the player's own units join a group (help: "SHIFT Left-click to add or
 * subtract a unit from a selected group"). */
static void selectAt(Game *g, int x0, int y0, int x1, int y1, int add)
{
	int i, t;
	if (add) {                                       /* keep a selection of the player's own units only */
		for (i = 0; i < g->sim.nUnit; i++) if (g->sim.unit[i].selected && g->sim.unit[i].owner != PLAYER) add = 0;
	}
	g->nway = 0;
	if (!add) for (i = 0; i < g->sim.nUnit; i++) g->sim.unit[i].selected = 0;
	g->selB = -1;
	if (abs(x1 - x0) < DRAG && abs(y1 - y0) < DRAG) {          /* click: the unit under the mouse, else the building */
		Unit *u;
		if ((t = viewThingAt(&g->view, &g->world, x1, y1, THING_UNIT)) >= 0 && (u = unitOfThing(g, t))) {
			if (u->state == UNIT_FLYING) return;               /* a drone in the air: not to be selected (ours) */
			if (add) for (i = 0; i < g->sim.nUnit; i++) if (g->sim.unit[i].selected && simIsDrone(g->sim.unit[i].type)) g->sim.unit[i].selected = 0;
			if (simIsDrone(u->type)) for (i = 0; i < g->sim.nUnit; i++) g->sim.unit[i].selected = 0;
			if (add && u->owner == PLAYER) { u->selected = !u->selected; if (u->selected) clickSound(g, (int)(u - g->sim.unit), -1); return; }
			if (add) for (i = 0; i < g->sim.nUnit; i++) g->sim.unit[i].selected = 0;
			u->selected = 1; clickSound(g, (int)(u - g->sim.unit), -1); return;
		}
		if (add) return;
		if (g->two) {                                       /* War Wind II (0x472e60): a click on one's own Remote Mine sets it off (the game wants nothing selected for it, its help a unit: here either) */
			int cx = (g->view.x + x1 - g->view.screen.x0) / WORLD_SQ, cy = (g->view.y + y1 - g->view.screen.y0) / WORLD_SQ;
			if (simSetAt2(&g->sim, cx, cy) >= 0 || simBridgeAt2(&g->sim, cx, cy) >= 0) {   /* and on one's own control bridge draws it in, or out again (0x472e60 case 5, order 0xdd) */
				Order o; orderStart(g, &o, ORD_SETOFF2, -1); o.a[0] = cx; o.a[1] = cy;
				if (!give(g, &o, REP_NONE)) return;
			}
		}
		if ((t = viewThingAt(&g->view, &g->world, x1, y1, THING_BUILDING)) >= 0 && g->world.thing[t].type < (g->two ? 40 : 24)) {
			const Thing *b = &g->world.thing[t];
			int ex = g->fog.explored[(b->y / WORLD_SQ) * g->fog.gw + b->x / WORLD_SQ];
			if (g->two) {                                   /* War Wind II: a seen square of it was clicked (its corner square may never have been seen) */
				int cx = (g->view.x + x1 - g->view.screen.x0) / WORLD_SQ, cy = (g->view.y + y1 - g->view.screen.y0) / WORLD_SQ;
				ex = cx >= 0 && cy >= 0 && cx < g->fog.gw && cy < g->world.gh && g->fog.explored[cy * g->fog.gw + cx];
			}
			if (ex) { g->selB = t; clickSound(g, -1, t); }
		}
		return;
	}
	if (x0 > x1) { t = x0; x0 = x1; x1 = t; }                    /* box: the player's units inside */
	if (y0 > y1) { t = y0; y0 = y1; y1 = t; }
	for (i = 0; i < g->sim.nUnit; i++) {
		Unit *u = &g->sim.unit[i];
		Rect r = viewThingRect(&g->view, &g->world, u->thing);
		int cx = (r.x0 + r.x1) / 2, cy = (r.y0 + r.y1) / 2;
		if (u->owner == PLAYER && u->state == UNIT_ALIVE && !u->recruit && g->sim.stats[u->type].group != 11 && !simIsDrone(u->type) && cx >= x0 && cx <= x1 && cy >= y0 && cy <= y1) u->selected = 1;
	}
}

/* The source a click at map point (mx, my) means: the square under it, else a neighbour (the pods
 * stand out of their squares). 1 and the square, or 0. */
static int sourceAt(Game *g, int mx, int my, int *sx, int *sy)
{
	int cx = mx / WORLD_SQ, cy = my / WORLD_SQ, k;
	static const int8_t d[9][2] = { {0,0}, {0,1}, {0,-1}, {1,0}, {-1,0}, {1,1}, {-1,1}, {1,-1}, {-1,-1} };
	for (k = 0; k < 9; k++)
		if (simIsSource(&g->sim, cx + d[k][0], cy + d[k][1]) && g->fog.explored[(cy + d[k][1]) * g->fog.gw + cx + d[k][0]]) {
			*sx = cx + d[k][0]; *sy = cy + d[k][1]; return 1;
		}
	return 0;
}

/* The building of another player covering map pixel (mx, my), or -1. */
static int enemyBuildingAt(Game *g, int mx, int my, int anyWall)
{
	int i, sx = mx / WORLD_SQ, sy = my / WORLD_SQ;
	for (i = 0; i < g->world.nThing; i++) {
		const Thing *t = &g->world.thing[i];
		const BuildingStats *b;
		if (t->kind == THING_WALL && (g->two ? t->type == WW2_BARRICADE || t->type == WW2_FENCE || t->type == WW2_ALARM : t->type == PIECE_SOLIDWALL || t->type == PIECE_OFFWALL) && !t->hidden && g->sim.bhp[i] && t->owner != PLAYER &&
		    (anyWall || t->owner != 0) && t->x / WORLD_SQ == sx && t->y / WORLD_SQ == sy) return i;   /* a wall: another's, or with Attack anyone's */
		if (t->kind != THING_BUILDING || t->owner == PLAYER || t->owner == 0 || t->type >= SIM_BUILDING_TYPES || !g->sim.bhp[i]) continue;
		b = &g->sim.bstats[t->type];
		if (sx >= t->x / WORLD_SQ && sy >= t->y / WORLD_SQ && sx < t->x / WORLD_SQ + b->w && sy < t->y / WORLD_SQ + b->h) return i;
	}
	return -1;
}

/* A unit answering an order (WW.EXE): the first selected one's race x 3 + 437 + 0 (workers), 2
 * (ranks 2-3) or 1; a unit of no race the player's race x 3 + 437. */
static void answerSound(Game *g)
{
	int i;
	for (i = 0; i < g->sim.nUnit && g->snd; i++) {
		const Unit *u = &g->sim.unit[i];
		int r, gr;
		if (!u->selected || u->owner != PLAYER || u->state != UNIT_ALIVE) continue;
		r = voiceRace(u->type); gr = g->sim.stats[u->type].group;
		soundPlay(g->snd, r < 0 ? 437 + g->ui.race * 3 : 437 + r * 3 + (gr == 1 ? 0 : gr == 2 || gr == 3 ? 2 : 1));
		return;
	}
}

/* What was typed on the message line. The game's published cheats, as typed there with the "!":
 * "!i am the bishop of battle" wins the mission (checked in the game), "!golden boy" gives
 * resources (how many is not known: 10000, ours), "!the sun also rises" lifts the fog. Anything
 * else would go to the other players; here it is only shown. */
static void centreView(Game *g, int mx, int my);
static void applySight(Game *g);
static int cheat(Game *g, int which)                    /* a cheat that changes the game is an order too (a replay) */
{
	Order o;
	if (g->net.role != NET_OFF) { uiMessageText(&g->ui, "No cheats in a network game."); return -1; }   /* ours */
	orderStart(g, &o, ORD_CHEAT, -1); o.a[0] = which;
	return give(g, &o, REP_NONE);
}

/* The message line's cheats, as WW.EXE takes them (docs/formats.md): a line starting with "!",
 * the rest in capitals hashed, and the hash chooses. Anything else is shown as a message. */
static void said(Game *g)
{
	uint32_t h = 0; int i, on = -1;
	if (g->say[0] != '!') { if (g->say[0]) uiMessageText(&g->ui, g->say); return; }
	for (i = 1; g->say[i]; i++) {
		uint32_t c = (uint8_t)(g->say[i] >= 'a' && g->say[i] <= 'z' ? g->say[i] - 32 : g->say[i]);
		h += c * (uint32_t)i; h ^= c; h |= (uint32_t)i;
	}
	switch (h) {
	case 0xf7e: cheat(g, CHEAT_RESOURCES); break;      /* golden boy */
	case 0x145d: cheat(g, CHEAT_INFLUENCE); break;
	case 0x2f3a:                                         /* the sun also rises: the map shown, or back */
		if (g->fog.style != FOG_OFF) { g->fogWas = g->fog.style; g->fog.style = FOG_OFF; on = 1; }
		else { g->fog.style = g->fogWas; on = 0; }
		fogUpdate(&g->fog, &g->sim); applySight(g);
		break;
	case 0x44f7: on = cheat(g, CHEAT_QUICK); break;   /* building, training and research in no time */
	case 0x495f: on = cheat(g, CHEAT_INN); break;     /* the Inns fill fast */
	case 0x2cdb: g->wonAll = 1;                          /* the great pumpkin: the campaign won */
		/* fall through */
	case 0x549d: victoryWin(&g->victory, &g->sim); break;    /* i am the bishop of battle */
	default: return;                                     /* (the debug line, the CD tray and the Boncas' other picture are left out) */
	}
	if (on >= 0) uiMessageString(&g->ui, on ? 927 : 928);   /* "Enabled A Cheat." / "Disabled A Cheat." */
}

static int leaderSquare(const Game *g, int *x, int *y)
{
	int i;
	for (i = 0; i < g->sim.nUnit; i++) {
		const Unit *u = &g->sim.unit[i];
		if (u->owner == PLAYER && simAlive(u) && g->sim.stats[u->type].group == 1) { *x = u->sx; *y = u->sy; return 1; }
	}
	return 0;
}

/* The keys of the help's "Play Selections" page: Shift + a number keeps the selection as that
 * group and the number alone selects it and centres on it; Home centres on the leader, End on the
 * last fight; Backspace selects every unit of the player's on the screen; + and - change the game
 * speed, < and > the music track. */
static void recruitPlan(Game *g, int plan);

/* Ours (OPT_AUTOBAR): the selection's commands stay in the bottom bar while it lasts, as newer
 * games show them in a fixed place: the first selected unit's, with several the ones they share;
 * a row they open (Build, training) comes up just above. The original's bar beside the unit, on a
 * right click on a selected unit, still works. War Wind II: its row opens when the selection
 * changes. */
static void autoBar(Game *g)
{
	int i, first = -1, n = 0, sig;
	if (!g->opt.v[OPT_AUTOBAR] || g->autoOff) {
		if (g->ui.bar.open && g->ui.bar.strip) g->ui.bar.open = 0;
		g->autoSig = -1; return;
	}
	for (i = 0; i < g->sim.nUnit; i++) {
		const Unit *u = &g->sim.unit[i];
		if (!u->selected || u->owner != PLAYER || u->state != UNIT_ALIVE) continue;
		if (first < 0) first = i;
		n++;
	}
	sig = first < 0 ? -1 : first * 4096 + n;
	if (g->two) {
		if (sig == g->autoSig) return;
		g->autoSig = sig;
		if (first >= 0 && g->placing < 0 && g->pending < 0 && !g->ui2.bar.open) ui2BarOpen(&g->ui2, &g->sim, first, g->view.screen, g->view.x, g->view.y);
		return;
	}
	g->autoSig = sig;
	if (first < 0) { if (g->ui.bar.open && g->ui.bar.strip) g->ui.bar.open = 0; return; }
	if (g->placing >= 0 || g->pending >= 0) return;
	if (g->ui.bar.open && (!g->ui.bar.strip || g->ui.bar.sub)) return;   /* the bar beside a unit, or a row open: left as it is */
	{                                                  /* every frame: the commands follow what the units can do now */
		UiBar *b = &g->ui.bar;
		uiBarOpen(&g->ui, &g->sim, first, g->view.screen.x0, g->view.screen.y0, g->view.screen);
		if (n > 1) uiBarShare(&g->ui, &g->sim);
		if (!b->open) return;
		if (b->left)
			for (i = 0; i < b->n / 2; i++) { int t = b->cmd[i]; b->cmd[i] = b->cmd[b->n - 1 - i]; b->cmd[b->n - 1 - i] = t; }
		b->left = 0; b->strip = 1;
		b->x = 32; b->y = UI_VIEW_H + 1 + g->ui.oy;
	}
}

/* Ours: zoom. The play screen takes the display's size (in a window: the room a window has) divided by 1, 2, 3 ... (down to no less
 * than the original's 640 x 480), so the picture fills the display with every pixel that many
 * across: in shows less of the map, larger; out more, smaller. It is the options' screen size,
 * changed from the keyboard, and kept. Not where a size counts from the next start only. */
static void zoom(Game *g, int dir)
{
	int dw, dh, n, max, best = 1, k; char word[32];
	if (optPanelNextStart || !platRoom(&dw, &dh)) return;
	max = dw / optionsMin(OPT_WIDTH) < dh / optionsMin(OPT_HEIGHT) ? dw / optionsMin(OPT_WIDTH) : dh / optionsMin(OPT_HEIGHT);
	if (max < 1) return;
	for (k = 1; k <= max; k++) if (abs(dw / k - g->opt.v[OPT_WIDTH]) < abs(dw / best - g->opt.v[OPT_WIDTH])) best = k;
	n = best + dir;
	while (n >= 1 && (dw / n > optionsMax(OPT_WIDTH) || dh / n > optionsMax(OPT_HEIGHT))) n += dir > 0 ? 1 : -1;   /* a display larger than the largest play screen */
	if (n < 1 || n > max) return;
	g->opt.v[OPT_WIDTH] = dw / n; g->opt.v[OPT_HEIGHT] = dh / n;
	optionsSave(&g->opt, ((Menu *)g->menu)->optPath);
	snprintf(word, sizeof word, "Zoom %d x", n);
	if (!g->two) uiMessageText(&g->ui, word);
}

static void playKeys(Game *g, Input *in)
{
	int d, i, x, y;
	for (d = 0; d < 10; d++) {
		if (!in->hit[KEY_0 + d]) continue;
		in->hit[KEY_0 + d] = 0;
		if (in->key[KEY_SHIFT]) {
			g->ngroup[d] = 0;
			for (i = 0; i < g->sim.nUnit && g->ngroup[d] < 32; i++) if (g->sim.unit[i].selected && g->sim.unit[i].owner == PLAYER) g->group[d][g->ngroup[d]++] = i;
		} else if (g->ngroup[d]) {
			int first = -1;
			for (i = 0; i < g->sim.nUnit; i++) g->sim.unit[i].selected = 0;
			g->selB = -1; g->ui.bar.open = 0;
			for (i = 0; i < g->ngroup[d]; i++) {
				Unit *u = &g->sim.unit[g->group[d][i]];
				if (g->group[d][i] >= g->sim.nUnit || u->owner != PLAYER || u->state != UNIT_ALIVE) continue;
				u->selected = 1; if (first < 0) first = g->group[d][i];
			}
			if (first >= 0) centreView(g, g->sim.unit[first].sx * WORLD_SQ + WORLD_SQ / 2, g->sim.unit[first].sy * WORLD_SQ + WORLD_SQ / 2);
		}
	}
	if (in->hit[KEY_HOME] && leaderSquare(g, &x, &y)) centreView(g, x * WORLD_SQ + WORLD_SQ / 2, y * WORLD_SQ + WORLD_SQ / 2);
	if (in->hit[KEY_END] && g->battleX >= 0) centreView(g, g->battleX * WORLD_SQ + WORLD_SQ / 2, g->battleY * WORLD_SQ + WORLD_SQ / 2);
	if (in->hit[KEY_BACKSPACE]) {
		g->selB = -1; g->ui.bar.open = 0;
		for (i = 0; i < g->sim.nUnit; i++) g->sim.unit[i].selected = 0;
		selectAt(g, g->view.screen.x0, g->view.screen.y0, g->view.screen.x1 - 1, g->view.screen.y1 - 1, 0);
	}
	if (in->hit[KEY_F9]) recruitPlan(g, RECRUIT_NORMAL);  /* WW.EXE 0x47b3a5: F9 Normal, F10 War, F11 Balanced, F12 Hero */
	if (in->hit[KEY_F10]) recruitPlan(g, RECRUIT_WAR);
	if (in->hit[KEY_F11]) recruitPlan(g, RECRUIT_BALANCED);
	if (in->hit[KEY_F12]) recruitPlan(g, RECRUIT_HERO);
	in->hit[KEY_F9] = in->hit[KEY_F10] = in->hit[KEY_F11] = in->hit[KEY_F12] = 0;
	if ((in->hit[KEY_PAUSE] || in->hit[KEY_TAB]) && g->net.role == NET_OFF) g->paused = !g->paused;   /* ours: the tactical pause (Pause or Tab) */
	in->hit[KEY_PAUSE] = in->hit[KEY_TAB] = 0;
	if (in->key[KEY_CTRL] && (in->hit[KEY_PLUS] || in->hit[KEY_MINUS] || in->wheel)) {   /* ours: Ctrl with + or -, or with the wheel: zoom */
		zoom(g, in->hit[KEY_PLUS] || in->wheel > 0 ? 1 : -1);
		in->hit[KEY_PLUS] = in->hit[KEY_MINUS] = 0;
	}
	in->wheel = 0;
	if (in->hit[KEY_PLUS] && g->opt.v[OPT_SPEED] < 5) { g->opt.v[OPT_SPEED]++; uiMessageText(&g->ui, "Faster"); }   /* the words seen in the game */
	if (in->hit[KEY_MINUS] && g->opt.v[OPT_SPEED] > 0) { g->opt.v[OPT_SPEED]--; uiMessageText(&g->ui, "Slower"); }
	if (in->hit[KEY_GREATER]) g->opt.v[OPT_TRACK] = (g->opt.v[OPT_TRACK] + 1) % 10;
	if (in->hit[KEY_LESS]) g->opt.v[OPT_TRACK] = (g->opt.v[OPT_TRACK] + 9) % 10;
	in->hit[KEY_HOME] = in->hit[KEY_END] = in->hit[KEY_BACKSPACE] = in->hit[KEY_PLUS] = in->hit[KEY_MINUS] = in->hit[KEY_GREATER] = in->hit[KEY_LESS] = 0;
}

/* The cinematics (WW.EXE 0x4787c0): <race><n>MS after mission n's briefing, <race><n>CH after
 * winning missions 1-6, <race>GOOD after winning the 7th (the Tha'Roon have two: A when the Prime
 * Minister's death won it, 0x42c38a, else B), <race>BAD after a lost mission. What was shown after
 * a mission is kept for the race menu's "View earned cinematics" (the game keeps it in the
 * registry, "Scenario Victories"). */
static const char *const movieRace[4] = { "TH", "OB", "EA", "SH" };

static void movieQueue(Game *g, const char *fmt, int race, int n)
{
	if (g->nmovie >= 10 || race < 0 || race > 3) return;
	snprintf(g->movie[g->nmovie++], sizeof g->movie[0], fmt, movieRace[race], movieRace[race], n);
}

#define HALLED(g) ((g)->ck > 0 && (g)->ck < 7)        /* the Hall of Heroes comes before missions 2-7 */

/* The race and place of campaign map g->slot, by WW.EXE's table of mission numbers. */
static void campaignPlace(Game *g, const char *exe)
{
	int id[4][10], r, k;
	g->crace = g->slot >= 0 ? g->slot / 7 : 0; g->ck = g->slot >= 0 ? g->slot % 7 : 0;
	if (g->slot < 28 || ww1ExeMissionIds(exe, id)) return;
	for (r = 0; r < 4; r++) for (k = 7; k < 10; k++) if (id[r][k] == g->slot + 1) { g->crace = r; g->ck = k; }
}

static void earnedSave(const Game *g)
{
	FILE *f = g->earnedPath[0] ? fopen(g->earnedPath, "w") : NULL;
	if (!f) return;
	fprintf(f, "%d %d %d %d\n%d\n%d %d %d %d\n", g->earned[0], g->earned[1], g->earned[2], g->earned[3], g->builtIn, g->earned2[0], g->earned2[1], g->earned2[2], g->earned2[3]);
	fclose(f);
}

static void earnedLoad(Game *g)
{
	FILE *f = g->earnedPath[0] ? fopen(g->earnedPath, "r") : NULL;
	memset(g->earned, 0, sizeof g->earned); memset(g->earned2, 0, sizeof g->earned2); g->builtIn = 0;
	if (!f) return;
	if (fscanf(f, "%d %d %d %d", &g->earned[0], &g->earned[1], &g->earned[2], &g->earned[3]) != 4) memset(g->earned, 0, sizeof g->earned);
	if (fscanf(f, "%d", &g->builtIn) != 1) g->builtIn = 0;
	if (fscanf(f, "%d %d %d %d", &g->earned2[0], &g->earned2[1], &g->earned2[2], &g->earned2[3]) != 4) memset(g->earned2, 0, sizeof g->earned2);
	fclose(f);
}

/* War Wind II's film after its campaign map n (0-11) of side 1-4 is won, named as WARWIND2.EXE
 * names it (0x47c070). variant: the map was won the other way (maps 5, 42 and 44: the leader at
 * its place). The game picks map 10's film by a number that map never gives it, so SUN10.SMK
 * never shows there; nor here. */
static void film2(char *out, size_t size, int side, int n, int variant)
{
	static const char *const sun[12] = { "SUN01", "SUN02", "SUN03", "SUN04", "SUN05A", "SUN06", "SUN07", "SUN08", "SUN09", "SUN10A", "SUN11", "SUN12" };
	static const char *const ovl[12] = { "OVERLO1", "OVERLD02", "OVERLO3", "OVERLD04", "OVERLO5", "OVERLO6", "OVERLD07", "OVERLO8", "OVERLD09", "OVERLO10", "OVERLO11", "OVERLD12" };
	static const char *const des[12] = { "DESCN01", "DESCN02", "DESCN03B", "DESCN04", "DESCN05", "DESCN06A", "DESCN07", "DESCN08A", "DESCN09", "DESCN10", "DESCN011", "DESCN12" };
	char name[16];
	out[0] = 0;
	if (n < 0 || n > 11 || side < 1 || side > 4) return;
	if (side == 1) snprintf(name, sizeof name, "%s", n == 4 && variant ? "SUN05" : sun[n]);
	else if (side == 2) snprintf(name, sizeof name, "%s", ovl[n]);
	else if (side == 3) snprintf(name, sizeof name, "MARINE%02d", n + 1);
	else snprintf(name, sizeof name, "%s", (n == 5 || n == 7) && variant ? (n == 5 ? "DESCN06B" : "DESCN08B") : des[n]);
	snprintf(out, size, "VIDS/CINE/%s.SMK", name);
}

static void movieQueue2(Game *g, const char *name)
{
	if (g->nmovie < 10 && name[0]) snprintf(g->movie[g->nmovie++], sizeof g->movie[0], "%s", name);
}

/* War Wind II: after a campaign map's end screen, its film if won (0x476b40 with 0x47c520 kind 2)
 * or the side's lost film (0x4657a0, kind 3). A win is kept for the campaign screen's films. */
static void movieAfter2(Game *g)
{
	int side = (g->level2 - 1) / 12 + 1, n = (g->level2 - 1) % 12;
	char name[32];
	static const char *const lost[4] = { "SUNLOSE", "OVERLORD", "MARINELO", "DESCNLOS" };
	if (!g->level2) return;
	if (g->ended == GAME_LOST) { snprintf(name, sizeof name, "VIDS/CINE/%s.SMK", lost[side - 1]); movieQueue2(g, name); return; }
	film2(name, sizeof name, side, n, g->victory.end2);
	movieQueue2(g, name);
	g->earned2[side - 1] |= 1 << n;
	earnedSave(g);
}

/* The campaign screen's films button (0x41d810 case 5, 0x4204c0): the films of the maps won, in
 * order. The game reads them back under another name for the Overlord than it keeps them under,
 * so it never shows the Overlord's; here it does. Maps won the other way show the first film. */
static void movieEarned2(Game *g, int side)
{
	int n; char name[32];
	if (side < 1 || side > 4) return;
	for (n = 0; n < 12; n++) if (g->earned2[side - 1] >> n & 1) { film2(name, sizeof name, side, n, 0); movieQueue2(g, name); }
}

/* After a campaign mission's end screen. */
static void movieAfter(Game *g)
{
	int race = g->crace, n = g->ck + 1, i, pm = 0;
	if (g->two) { movieAfter2(g); return; }
	if (g->slot < 0 || race > 3 || g->ck > 6) return;      /* none for the built-in scenarios */
	if (g->ended == GAME_LOST) { movieQueue(g, "%s/%sBAD", race, 0); g->earned[race] |= 64; }
	else if (n < 7 && !g->wonAll) { movieQueue(g, "%s/%s%dCH", race, n); g->earned[race] |= 1 << (n - 1); }
	else {
		for (i = 0; i < g->sim.nUnit; i++) if (g->sim.unit[i].type == 54 && simAlive(&g->sim.unit[i])) pm = 1;
		if (race == 0 && !pm) { movieQueue(g, "%s/%sGOODA", race, 0); g->earned[race] |= 256; }
		else { movieQueue(g, race == 0 ? "%s/%sGOODB" : "%s/%sGOOD", race, 0); g->earned[race] |= 128; }
	}
	earnedSave(g);
}

/* The race menu's "View earned cinematics": those after the missions, then the defeat, then the ending. */
static void movieEarned(Game *g, int race)
{
	int k, e = g->earned[race & 3];
	for (k = 0; k < 6; k++) if (e >> k & 1) movieQueue(g, "%s/%s%dCH", race, k + 1);
	if (e & 64) movieQueue(g, "%s/%sBAD", race, 0);
	if (e & 256) movieQueue(g, "%s/%sGOODA", race, 0);
	if (e & 128) movieQueue(g, race == 0 ? "%s/%sGOODB" : "%s/%sGOOD", race, 0);
}

static int firstSelected(Game *g);
/* Why an order was refused, in the game's words (RES.000 1034-1037). */
static int wayRefused(Game *g, int r)
{
	if (r && g->two) {                                      /* War Wind II's own four lines */
		char buf[96];
		uiMessageText(&g->ui, ui2Text(&g->ui2, (unsigned)(r == SIM_WAY_MOVING ? 1006 : r == SIM_WAY_MANY ? 1007 : r == SIM_WAY_FAR ? 1008 : 1009), buf, sizeof buf));
		g->nway = 0;
		return r;
	}
	if (r == SIM_WAY_MOVING) uiMessageString(&g->ui, 1034);       /* "Can't rubber band when units are moving" */
	else if (r == SIM_WAY_MANY) uiMessageString(&g->ui, 1035);    /* "... with a group larger than four units" */
	else if (r == SIM_WAY_FAR) uiMessageString(&g->ui, 1036);     /* "Too far for a rubber band way point" */
	else if (r == SIM_WAY_TYPES) uiMessageString(&g->ui, 1037);   /* "... with those unit types" */
	if (r) g->nway = 0;
	return r;
}

/* A way point at square (sx, sy): with ALT held it joins the list, which goes off when it is as
 * long as the selection may have; without ALT it is the last one. Ending on a selected unit makes
 * it a patrol (WW.EXE). */
static void wayPoint(Game *g, int sx, int sy, int last, int onSelected)
{
	int limit = simWayLimit(&g->sim, PLAYER), px, py, i;
	if (!limit) { g->nway = 0; return; }
	if (!g->nway && wayRefused(g, simWayCheck(&g->sim, PLAYER))) return;
	if (g->nway) { px = g->way[g->nway - 1][0]; py = g->way[g->nway - 1][1]; }
	else { i = firstSelected(g); px = i >= 0 ? g->sim.unit[i].sx : sx; py = i >= 0 ? g->sim.unit[i].sy : sy; }
	if ((long)(sx - px) * (sx - px) + (long)(sy - py) * (sy - py) > 50L * 50) { wayRefused(g, SIM_WAY_FAR); return; }
	if (g->nway < 4) { g->way[g->nway][0] = (int16_t)sx; g->way[g->nway][1] = (int16_t)sy; g->nway++; }
	if (last || g->nway >= limit) {
		Order o; orderStart(g, &o, ORD_WAY, -1);
		o.a[0] = g->nway; o.a[5] = onSelected;
		for (i = 0; i < g->nway; i++) o.a[1 + i] = (int32_t)((uint16_t)g->way[i][0] | (uint32_t)(uint16_t)g->way[i][1] << 16);
		give(g, &o, REP_WAY);
		g->nway = 0;
	}
}

/* The group move to square (sx, sy): the selection keeps its shape (WW.EXE). */
static void groupMove(Game *g, int sx, int sy, int anchor)
{
	Order o; orderStart(g, &o, ORD_FORMATION, -1);
	o.a[0] = sx; o.a[1] = sy; o.a[2] = anchor;
	give(g, &o, REP_GROUP);
}

/* Where the map shows when it is as large as the screen lets it be. War Wind II's frame keeps its
 * widths: the left strip, the top bar, the panel and the bottom bar round UI2_VIEW. */
#define SIDE2_W (SCREEN_W - 488)       /* War Wind II's panel */
#define TOP2_H 26
#define LEFT2_W 8
#define BAR2_H (SCREEN_H - 457)
static Rect playRect(const Game *g)
{
	if (g->two) return (Rect){ LEFT2_W, TOP2_H, g->W - SIDE2_W, g->H - BAR2_H };
	return (Rect){ 0, 0, g->W - SIDE_W, g->H - BAR_H };
}

/* War Wind II on a larger screen: a point of the screen as the interface's 640 x 480 has it (its
 * panel has moved right, its bottom bar down); 0 when the point is on none of its parts (the map,
 * the stretches between). At the original's size every point is its own. */
static int panelPoint2(const Game *g, int x, int y, int *px, int *py)
{
	int ox = g->W - SCREEN_W, oy = g->H - SCREEN_H;
	*px = x; *py = y;
	if (!g->big.px) return 1;
	if (x >= g->W - SIDE2_W) {
		*px = x - ox;
		if (y < SCREEN_H - BAR2_H) return 1;
		if (y >= g->H - BAR2_H) { *py = y - oy; return 1; }
		return 0;
	}
	if (y >= g->H - BAR2_H) { *py = y - oy; return x < SCREEN_W - SIDE2_W; }
	if (y < TOP2_H) return x < SCREEN_W - SIDE2_W;
	if (x < LEFT2_W) return y < SCREEN_H - BAR2_H;
	return 0;
}

static int inView(const Game *g, int x, int y) { return x >= g->view.screen.x0 && y >= g->view.screen.y0 && x < g->view.screen.x1 && y < g->view.screen.y1; }

/* War Wind II: the game's own words for a refusal (RES.000 953-958). */
static void report2(Game *g, int r)
{
	char buf[96];
	int k = r == SIM_NEED_RESOURCES ? 955 : r == SIM_NEED_INFLUENCE ? 954 : r == SIM_NEED_SUPPLIES ? 956 : r == SIM_NEED_BUTANIUM ? 957 : r == SIM_CANNOT ? 958 : 0;
	if (k) uiMessageText(&g->ui, ui2Text(&g->ui2, (unsigned)k, buf, sizeof buf));
}

static void reportCast2(Game *g, int r)             /* the game's two lines: not enough mana (1004), cannot cast (1051) */
{
	char buf[96];
	if (r) uiMessageText(&g->ui, ui2Text(&g->ui2, r == SIM_NEED_MANA ? 1004u : 1051u, buf, sizeof buf));
}

/* War Wind II, after Waypoint in the bar (0x4c6198, 0x47a310): a left click on the map is a way
 * point. The way goes off at its fourth point, on a second click on the last one, or on a
 * selected unit (a patrol). A right click gives it up. */
static void wayBarAt(Game *g, int x, int y)
{
	int mx = g->view.x + x - g->view.screen.x0, my = g->view.y + y - g->view.screen.y0, t, sx, sy, sel;
	const Unit *v;
	if (!inView(g, x, y)) return;
	t = viewThingAt(&g->view, &g->world, x, y, THING_UNIT);
	v = t >= 0 && !g->world.thing[t].hidden ? unitOfThing(g, t) : NULL;
	sx = mx / WORLD_SQ; sy = my / WORLD_SQ; sel = v && v->selected && v->owner == PLAYER;
	wayPoint(g, sx, sy, g->nway && (sel || (g->way[g->nway - 1][0] == sx && g->way[g->nway - 1][1] == sy)), sel);
	if (!g->nway) g->wayBar = 0;
}

static void orderAt(Game *g, int x, int y)
{
	int mx = g->view.x + x - g->view.screen.x0, my = g->view.y + y - g->view.screen.y0;
	if (minimapToMap(&g->minimap, &g->world, x - (g->W - SCREEN_W), y, &mx, &my)) answerSound(g);   /* a point on the minimap (it has moved right with its panel on a larger screen) */
	else if (!inView(g, x, y)) return;                                    /* elsewhere on the interface */
	else {
		answerSound(g);                                                                /* on another side's unit: attack it */
		int t = viewThingAt(&g->view, &g->world, x, y, THING_UNIT);
		Unit *v = t >= 0 && !g->world.thing[t].hidden ? unitOfThing(g, t) : NULL;
		if (!(v && (v->selected || v->owner != PLAYER))) {              /* another of the player's own in front of a selected unit's picture: the selected one is meant (ours; the bots' clicks went to the unit in front) */
			int i;
			for (i = 0; i < g->sim.nUnit; i++) {
				Unit *u = &g->sim.unit[i];
				Rect r;
				if (!u->selected || u->owner != PLAYER || u->state != UNIT_ALIVE) continue;
				r = viewThingRect(&g->view, &g->world, u->thing);   /* its frame will do, unless a vehicle to get into is in front */
				if (viewThingHit(&g->view, &g->world, u->thing, x, y) ||
				    (!(v && simIsVehicle(v->type)) && x >= r.x0 && y >= r.y0 && x < r.x1 && y < r.y1)) { v = u; break; }
			}
		}
		if (g->alt || g->nway) { wayPoint(g, mx / WORLD_SQ, my / WORLD_SQ, !g->alt, v && v->selected); return; }   /* ALT: way points */
		if (g->two && v && (v->owner == 9 || v->owner == 11)) {           /* War Wind II: on someone who belongs to nobody, a selected unit that can hire does (ours: the game's way is the Persuade command) */
			int i;
			for (i = 0; i < g->sim.nUnit; i++)
				if (g->sim.unit[i].selected && simHirePrice2(&g->sim, i) >= 0) {
					Order o; orderStart(g, &o, ORD_UNIT, -1); o.a[0] = UNIT_HIRE2; o.a[1] = i; o.a[2] = (int)(v - g->sim.unit);
					give(g, &o, REP_2); return;
				}
		}
		if (g->two && v && v->selected && v->owner != PLAYER && ui2Commands(&g->sim, (int)(v - g->sim.unit), PLAYER)) {   /* War Wind II: another's unit that is selected and has something to say: its row (Talk to) */
			ui2BarOpen(&g->ui2, &g->sim, (int)(v - g->sim.unit), g->view.screen, g->view.x, g->view.y);
			return;
		}
		if (v && v->owner != PLAYER && !(v->owner == 0 && simIsVehicle(v->type))) {
			Order o; orderStart(g, &o, g->space ? ORD_ATTACK_CLOSE : ORD_ATTACK, -1);   /* SPACE: hand to hand */
			o.a[0] = (int)(v - g->sim.unit);
			give(g, &o, REP_NONE);
			return;
		}
		if (v && v->selected) {                                           /* own selected unit: its bar (War Wind II: its row of commands) */
			if (g->two) ui2BarOpen(&g->ui2, &g->sim, (int)(v - g->sim.unit), g->view.screen, g->view.x, g->view.y);
			else {
				Thing *th = &g->world.thing[v->thing];
				uiBarOpen(&g->ui, &g->sim, (int)(v - g->sim.unit), g->view.screen.x0 - g->view.x + th->x,
				          g->view.screen.y0 - g->view.y + th->y, g->view.screen);
				if (g->ctrl) uiBarShare(&g->ui, &g->sim);
			}
			return;
		}
		{	/* the rest is the selection's business, decided as the order is applied (order.c): the group
			 * move with CTRL, into a vehicle, Workbots to butanium, another's building, a thing to
			 * pick up, a source to mine, a ruin to repair, a site to carry on with, a building to go
			 * into, else there; what this player has explored is decided here */
			Order o; int sx, sy;
			orderStart(g, &o, ORD_GROUND, -1);
			o.a[0] = mx / WORLD_SQ; o.a[1] = my / WORLD_SQ;
			o.a[2] = (g->ctrl ? GROUND_CTRL : 0) | (g->two ? GROUND_TWO : 0) | (g->fog.explored[(my / WORLD_SQ) * g->fog.gw + mx / WORLD_SQ] ? GROUND_EXPLORED : 0);
			o.a[3] = v && simIsVehicle(v->type) ? (int)(v - g->sim.unit) : -1;
			if (sourceAt(g, mx, my, &sx, &sy)) { o.a[2] |= GROUND_SOURCE; o.a[4] = sx; o.a[5] = sy; }
			give(g, &o, REP_GROUP);
			return;
		}
	}
	{
		Order o; orderStart(g, &o, ORD_MOVE, -1);              /* on the minimap: there */
		o.a[0] = mx / WORLD_SQ; o.a[1] = my / WORLD_SQ;
		give(g, &o, REP_NONE);
	}
}

/* The Inns' package: "'War' recruiting package selected." (RES.000 946 + package). */
static void recruitPlan(Game *g, int plan)
{
	Order o; orderStart(g, &o, ORD_RECRUIT_PLAN, -1); o.a[0] = plan;
	give(g, &o, REP_NONE);
	uiMessageString(&g->ui, 946 + plan);
}

static int firstSelected(Game *g)
{
	int i;
	for (i = 0; i < g->sim.nUnit; i++) if (g->sim.unit[i].selected && g->sim.unit[i].owner == PLAYER) return i;
	return -1;
}

/* A command chosen from the bar or by its key: Stop acts at once, Move and Attack wait for a
 * click on the map, the rest do nothing yet. */
/* The game's message for a refusal code from the simulation (the race's 28 messages: docs/formats.md). */
static void report(Game *g, int r)
{
	static const int8_t byRank[11] = { -1, -1, 0, 1, -1, 2, 3, 4, 5, 6, 7 };   /* rank -> place in the unit lists */
	int k;
	if (r == SIM_NEED_RESOURCES) uiMessage(&g->ui, UI_MSG_RESOURCES);
	else if (r == SIM_NEED_INFLUENCE) uiMessageString(&g->ui, 985);          /* RES.000: "Your Influence is too low." */
	else if (r == SIM_NOTHING_TO_RESEARCH) uiMessageString(&g->ui, 992);     /* "Unable to perform Research." */
	else if (r == SIM_NEED_MANA) { uiMessageString(&g->ui, 988); if (g->snd) soundPlay(g->snd, 482); }   /* "Not enough mana to cast spell."; its sound WW.EXE 0x455663 */
	else if (r <= SIM_NEED_RESEARCH && r > SIM_NEED_RESEARCH - 6) uiMessage(&g->ui, SIM_NEED_RESEARCH - r == 5 ? UI_MSG_RESEARCH_ARCANERY : UI_MSG_RESEARCH_TECH);
	else if (r <= SIM_NEED_BUILDER && r > SIM_NEED_BUILDER - 11 && (k = byRank[SIM_NEED_BUILDER - r]) >= 0) uiMessage(&g->ui, UI_MSG_BUILDER + k);
	else if (r <= SIM_NEED_UNIT && r > SIM_NEED_UNIT - 11 && (k = byRank[SIM_NEED_UNIT - r]) >= 0) uiMessage(&g->ui, UI_MSG_UNIT + k);
	else if (r <= SIM_NEED_BUILDING && r > SIM_NEED_BUILDING - 6) uiMessage(&g->ui, UI_MSG_BUILD + SIM_NEED_BUILDING - r);
}

/* ---- Orders (order.h): every change the player makes to the game is one, given here ---- */

/* An order of the player's: the units now selected, and one more (-1 none) that the order is
 * for as well (the bar's unit). */
static void orderStart(Game *g, Order *o, int op, int extra)
{
	int i;
	memset(o, 0, sizeof *o);
	o->op = (uint8_t)op; o->player = (uint8_t)PLAYER; o->tick = g->sim.tick;
	for (i = 0; i < g->sim.nUnit && o->n < ORDER_UNITS; i++)
		if (g->sim.unit[i].selected || i == extra) o->unit[o->n++] = (uint16_t)i;
}

/* The answer to an order of this machine's player, in the game's words. */
static void answered(Game *g, const Order *o, const OrderOut *out)
{
	char buf[96]; int r = out->r, i;
	switch (o->report) {
	case REP_1: report(g, r); break;
	case REP_2: report2(g, r); break;
	case REP_CAST2: reportCast2(g, r); break;
	case REP_WAY: wayRefused(g, r); break;
	case REP_GROUP: if (out->any && out->had > out->allowed) uiMessageNumbers(&g->ui, 1033, out->allowed, out->had); break;   /* "%d units allowed / %d current" */
	case REP_HIRE1:
		if (r == SIM_NEED_HOME) uiMessage(&g->ui, UI_MSG_BUILD + 2);      /* "You need to build a Shelter" (seen) */
		else if (r == SIM_NEED_RESOURCES) uiMessage(&g->ui, UI_MSG_RESOURCES);
		else if (r == 0) for (i = 0; i < g->sim.nUnit; i++) g->sim.unit[i].selected = i == o->a[1];   /* the one hired, selected */
		break;
	case REP_USE2: if (r == SIM_USE_HERE) uiMessageText(&g->ui, ui2Text(&g->ui2, 1727, buf, sizeof buf)); break;   /* no bomb skill: the game's words for it */
	case REP_BUY2:
		if (r == SIM_NEED_RESOURCES) { ui2Text(&g->ui2, 1000u, g->ui.msg, sizeof g->ui.msg); g->ui.msgTicks = UI_MSG_TICKS; }   /* 0x478ed0 */
		else if (!r) g->shop2 = 0;                       /* bought: back to the map */
		break;
	}
}

static void recordPut(Game *g, int kind, const uint8_t *b, int len);

/* Gives an order: kept in the record, and applied at once (before the next step). Its answer. */
static int give(Game *g, Order *o, int report)
{
	OrderOut out;
	o->report = (uint8_t)report;
	if (g->play && g->playState == 1) return -1;         /* a replay: its orders are the record's */
	if (g->net.role != NET_OFF && g->mapOn) {           /* a network game: to the host, applied (and answered) at the step it gives it */
		if (g->net.state != NET_PLAYING) return -1;
		netGive(&g->net, o);
		return 0;
	}
	if (g->rec) {                                       /* (before the first step there is no record yet: the order is in its saved game) */
		uint8_t b[ORDER_WIRE_MAX];
		recordPut(g, 'O', b, orderPack(o, b));
	}
	orderApply(&g->sim, o, 1, &out);
	answered(g, o, &out);
	return out.r;
}

/* One unit's order (order.h's UNIT_): its answer. */
static int unitOrder(Game *g, int what, int unit, int a2, int a3, int a4, int a5, int report)
{
	Order o; orderStart(g, &o, ORD_UNIT, -1);
	o.a[0] = what; o.a[1] = unit; o.a[2] = a2; o.a[3] = a3; o.a[4] = a4; o.a[5] = a5;
	return give(g, &o, report);
}

/* Every selected unit (and `extra`) does EACH_ what, at square or unit (x, y). */
static void eachOrder(Game *g, int what, int extra, int x, int y)
{
	Order o; orderStart(g, &o, ORD_EACH, extra);
	o.a[0] = what; o.a[1] = x; o.a[2] = y;
	give(g, &o, REP_NONE);
}

/* ---- Record and replay (--record FILE, --replay FILE; ours) ----
 * FILE.sav is the game as it stands at the record's start (its first step), FILE then
 * holds, in order: "RTSR", a version; and records of a kind byte: 'O' an order (two bytes of
 * length, then orderPack's bytes), 'S' the step and orderSum every ten game seconds, 'E' the
 * same at the end. A replay loads FILE.sav and applies each order before the step it was given
 * at; at each sum it checks the game is still the one recorded. */
#define RECORD_SUMS recordEvery()
static uint32_t recordEvery(void)                      /* a sum every ten game seconds; RTSIGH_RECORD_EVERY=N every N steps (to find where two machines part) */
{
	static uint32_t n; const char *e;
	if (!n) n = (e = getenv("RTSIGH_RECORD_EVERY")) && atoi(e) > 0 ? (uint32_t)atoi(e) : 10 * SIM_HZ;
	return n;
}

static void saveTo(Game *g, int stage, const char *path, int quiet);

static void recordPut(Game *g, int kind, const uint8_t *b, int len)
{
	uint8_t h[3] = { (uint8_t)kind, (uint8_t)len, (uint8_t)(len >> 8) };
	if (!g->rec) return;
	fwrite(h, 1, kind == 'O' ? 3 : 1, g->rec);
	fwrite(b, 1, (size_t)len, g->rec);
}

static void recordSum(Game *g, int kind)
{
	uint8_t b[8]; uint32_t t = g->sim.tick, h = orderSum(&g->sim); int k;
	for (k = 0; k < 4; k++) { b[k] = (uint8_t)(t >> 8 * k); b[4 + k] = (uint8_t)(h >> 8 * k); }
	recordPut(g, kind, b, 8);
}

static void recordStart(Game *g)
{
	char path[1100];
	if (g->rec || !g->recPath[0] || !g->mapOn) return;
	snprintf(path, sizeof path, "%s.sav", g->recPath);
	saveTo(g, SAVE_PLAYING, path, 1);
	if (!(g->rec = fopen(g->recPath, "wb"))) { printf("could not write %s\n", g->recPath); g->recPath[0] = 0; return; }
	fwrite("RTSR\1\0\0\0", 1, 8, g->rec);
	g->recNext = g->sim.tick + RECORD_SUMS;
	printf("recording to %s from step %u\n", g->recPath, g->sim.tick);
}

static void recordEnd(Game *g)                         /* the map is over: the last sum, and the record is closed */
{
	if (!g->rec) return;
	recordSum(g, 'E');
	fclose(g->rec); g->rec = NULL; g->recPath[0] = 0;
}

static void replayRead(Game *g)                        /* the next record into playKind ... (0: none left) */
{
	uint8_t h[3], b[ORDER_WIRE_MAX]; int len;
	g->playKind = 0;
	if (fread(h, 1, 1, g->play) != 1) return;
	if (h[0] == 'O') {
		if (fread(h + 1, 1, 2, g->play) != 2) return;
		len = h[1] | h[2] << 8;
		if (len > (int)sizeof b || fread(b, 1, (size_t)len, g->play) != (size_t)len || orderUnpack(&g->playOrder, b, len) < 0) return;
		g->playTick = g->playOrder.tick;
	} else if (h[0] == 'S' || h[0] == 'E') {
		if (fread(b, 1, 8, g->play) != 8) return;
		g->playTick = (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
		g->playSum = (uint32_t)b[4] | (uint32_t)b[5] << 8 | (uint32_t)b[6] << 16 | (uint32_t)b[7] << 24;
	} else return;
	g->playKind = h[0];
}

/* Before a step (and after one): the records that are due. Steps also go on after a replay. */
static void replayDue(Game *g)
{
	while (g->play && g->playState == 1 && g->playKind && g->playTick <= g->sim.tick) {
		if (g->playKind == 'O') applyCome(g, &g->playOrder, 0, NULL);
		else if (orderSum(&g->sim) != g->playSum || g->playTick != g->sim.tick) {
			printf("replay: not the same game at step %u (sum %08lx, recorded %08lx at %u)\n", g->sim.tick, (unsigned long)orderSum(&g->sim), (unsigned long)g->playSum, g->playTick);
			g->playState = 3; break;
		} else if (g->playKind == 'E') { printf("replay: the same game to step %u\n", g->sim.tick); g->playState = 2; break; }
		replayRead(g);
	}
	if (g->play && g->playState == 1 && !g->playKind) { printf("replay: the record ends without its last sum\n"); g->playState = 3; }
	if (g->play && g->playState != 1) { fclose(g->play); g->play = NULL; }
}

static int replayOpen(Game *g, const char *path)
{
	char head[8];
	if (!(g->play = fopen(path, "rb")) || fread(head, 1, 8, g->play) != 8 || memcmp(head, "RTSR\1", 5)) {
		if (g->play) fclose(g->play);
		g->play = NULL; return -1;
	}
	g->playState = 1;
	replayRead(g);
	return 0;
}

/* An order that came from the network or a replay. A handover (a machine left) also starts the
 * computer player on that side, at the same step on every machine. */
static int applyCome(Game *g, const Order *o, int mine, OrderOut *out)
{
	int r = orderApply(&g->sim, o, mine, out);
	if (o->op == ORD_HANDOVER && r == 0) {
		aiTakeOver(&g->ai, &g->sim, o->a[0]);
		g->who[o->a[0]] = MENU_WHO_COMPUTER;
		printf("player %d: the computer takes over at step %u\n", o->a[0], g->sim.tick);
	}
	return r;
}

/* One step of the game, as every way of running it takes it: the orders due, the computer
 * players, the sim, and the record's sum. */
static void gameStep(Game *g)
{
	if (g->recPath[0]) recordStart(g);
	replayDue(g);
	if (g->net.state == NET_PLAYING) {                  /* a network game: the orders the host gave this step, in its order */
		Order o; OrderOut out;
		while (netTake(&g->net, g->sim.tick, &o)) {
			int mine = o.player == PLAYER;
			if (g->rec) { uint8_t b[ORDER_WIRE_MAX]; recordPut(g, 'O', b, orderPack(&o, b)); }
			applyCome(g, &o, mine, &out);
			if (mine) answered(g, &o, &out);
		}
	}
	aiStep(&g->ai, &g->sim);
	simStep(&g->sim);
	if (g->net.state == NET_PLAYING) netStepped(&g->net, g->sim.tick, g->sim.tick % NET_SUMS == 0 ? orderSum(&g->sim) : 0);
	if (g->rec && g->sim.tick >= g->recNext) { recordSum(g, 'S'); g->recNext += RECORD_SUMS; }
	replayDue(g);
}

static void command(Game *g, int cmd)
{
	if (cmd == CMD_BUILD) {                             /* the Build row opens under the bar */
		if (g->ui.bar.open) {
			uiBuildRow(&g->ui, &g->sim);
			if (!g->ui.bar.sub) uiMessageString(&g->ui, UI_STR_BUILD_RESOURCES);   /* ours: the row is empty (the original shows only what can be built and paid for now, 0x44d714), so say why nothing opened */
		}
		return;
	}
	if (cmd >= CMD_BUILDING && cmd < CMD_BUILDING + 6 && g->ui.bar.open) {   /* then the outline */
		int type = g->ui.race * 6 + cmd - CMD_BUILDING, r = simMayBuild(&g->sim, g->ui.bar.unit, type);
		g->ui.bar.open = 0; g->pending = -1;
		if (r == SIM_NEED_RESOURCES) { uiMessageString(&g->ui, UI_STR_BUILD_RESOURCES); g->ui.hint = -1; return; }
		if (r) { report(g, r); g->ui.hint = -1; return; }
		g->placing = type; g->builder = g->ui.bar.unit; g->ui.hint = cmd;
		return;
	}
	if ((cmd == CMD_SOLIDWALL || cmd == CMD_OFFWALL || cmd == CMD_ROCKROAD || cmd == CMD_MINE || cmd == CMD_PAVEDROAD || cmd == CMD_BRIDGE) && g->ui.bar.open) {   /* a one-square outline (seen); a bridge's 2 x 2 */
		int kind = cmd == CMD_SOLIDWALL ? PIECE_SOLIDWALL : cmd == CMD_OFFWALL ? PIECE_OFFWALL : cmd == CMD_ROCKROAD ? PIECE_ROCKROAD : cmd == CMD_MINE ? PIECE_MINE : cmd == CMD_PAVEDROAD ? PIECE_PAVEDROAD : PIECE_BRIDGE;
		int r = simMayLay(&g->sim, g->ui.bar.unit, kind);
		if (r) { g->ui.bar.open = 0; g->pending = -1; report(g, r); g->ui.hint = -1; return; }
		Unit *u = &g->sim.unit[g->ui.bar.unit];
		int race = (u->type - 12) / 10;
		g->ui.bar.open = 0; g->pending = -1;
		if (g->sim.resources[PLAYER] < simPiecePrice(&g->sim, kind, race)) { uiMessageString(&g->ui, UI_STR_BUILD_RESOURCES); g->ui.hint = -1; return; }
		g->placing = PLACE_PIECE + kind; g->builder = g->ui.bar.unit; g->ui.hint = cmd;
		return;
	}
	if (((cmd >= CMD_TRUCK && cmd <= CMD_CRUISER) || cmd == CMD_SCOUTDRONE || cmd == CMD_ATTACKDRONE) && g->ui.bar.open) {   /* a vehicle or drone: one square */
		int kind = cmd == CMD_SCOUTDRONE ? 7 : cmd == CMD_ATTACKDRONE ? 6 : cmd - CMD_TRUCK;
		int r = simVehicleCheck(&g->sim, g->ui.bar.unit, kind);
		g->ui.bar.open = 0; g->pending = -1;
		if (r) { report(g, r); g->ui.hint = -1; return; }
		g->placing = PLACE_VEHICLE + kind; g->builder = g->ui.bar.unit; g->ui.hint = cmd;
		return;
	}
	if (cmd == CMD_RECRUIT) {                           /* the leader's four recruiting packages */
		static const int cmds[4] = { CMD_RECRUITS, CMD_RECRUITS + 1, CMD_RECRUITS + 2, CMD_RECRUITS + 3 };
		if (g->ui.bar.open) uiSubRow(&g->ui, CMD_RECRUIT, cmds, 4);
		return;
	}
	if (cmd >= CMD_RECRUITS && cmd < CMD_RECRUITS + 4) {
		static const int plan[4] = { RECRUIT_WAR, RECRUIT_BALANCED, RECRUIT_HERO, RECRUIT_NORMAL };   /* WW.EXE 0x44c990 */
		g->ui.bar.open = 0; g->pending = -1; g->ui.hint = -1;
		recruitPlan(g, plan[cmd - CMD_RECRUITS]);
		return;
	}
	if (cmd == CMD_BIO) {                               /* the row of upgrades it may still have */
		int k, n = 0, cmds[5], m;
		if (!g->ui.bar.open) return;
		m = simUpgrades(&g->sim, g->ui.bar.unit);
		for (k = 0; k < 5; k++) if (m >> k & 1) cmds[n++] = CMD_UPGRADES + k;
		if (n) uiSubRow(&g->ui, CMD_BIO, cmds, n);
		return;
	}
	if ((cmd >= CMD_UPGRADES && cmd < CMD_UPGRADES + 5) || cmd == CMD_TREAT) {
		int u = g->ui.bar.open ? g->ui.bar.unit : firstSelected(g);
		g->ui.bar.open = 0; g->pending = -1; g->ui.hint = -1;
		if (u < 0) return;
		unitOrder(g, cmd == CMD_TREAT ? UNIT_TREAT : UNIT_UPGRADE, u, cmd - CMD_UPGRADES, 0, 0, 0, REP_1);
		return;
	}
	if (cmd == CMD_TRAIN) {                             /* the row of "train" choices */
		int kinds[4], n, k, cmds[4];
		if (!g->ui.bar.open) return;
		n = simTrainKinds(&g->sim, g->ui.bar.unit, kinds);
		if (n == 1 && kinds[0] == TRAIN_MACHINE) {       /* War Wind's war machine: the one command does it (WW.EXE 0x44d2ed gives it the same button) */
			int u = g->ui.bar.unit;
			g->ui.bar.open = 0; g->pending = -1; g->ui.hint = -1;
			unitOrder(g, UNIT_TRAIN, u, TRAIN_MACHINE, 0, 0, 0, REP_1);
			return;
		}
		for (k = 0; k < n; k++) cmds[k] = CMD_TRAINWARRIOR + kinds[k];
		uiSubRow(&g->ui, CMD_TRAIN, cmds, n);
		return;
	}
	if (cmd == CMD_SPELL || cmd == CMD_LEARN) {          /* the row of spells it knows, or may learn */
		int k, n = 0, cmds[UI_BARMAX];
		uint32_t m;
		if (!g->ui.bar.open) return;
		m = cmd == CMD_SPELL ? simKnownSpells(&g->sim, g->ui.bar.unit) : simLearnable(&g->sim, g->ui.bar.unit);
		for (k = 0; k < SIM_SPELLS && n < UI_BARMAX; k++) if (m >> k & 1) cmds[n++] = CMD_SPELLS + k;
		if (n) uiSubRow(&g->ui, cmd, cmds, n);
		else if (cmd == CMD_SPELL) uiMessageString(&g->ui, 1068);
		else uiMessageString(&g->ui, 1359);                       /* nothing to learn: the help's "Spells must be Researched..." (assumed) */   /* "Can't cast spell.": none known (found by the bot; where the original says it is assumed) */
		return;
	}
	if (cmd >= CMD_SPELLS && cmd < CMD_SPELLS + SIM_SPELLS) {
		int u = g->ui.bar.open ? g->ui.bar.unit : firstSelected(g), learn = g->ui.bar.open && g->ui.bar.sub && g->ui.bar.from == CMD_LEARN;
		g->ui.bar.open = 0; g->pending = -1; g->ui.hint = -1;
		if (u < 0) return;
		if (learn) { unitOrder(g, UNIT_LEARN, u, cmd - CMD_SPELLS, 0, 0, 0, REP_1); return; }
		if (simSpellTarget(cmd - CMD_SPELLS) < 0) { uiMessageString(&g->ui, 1068); return; }   /* not in the engine yet: "Can't cast spell." */
		if (g->sim.unit[u].mana < g->sim.spell[cmd - CMD_SPELLS].cost) { report(g, SIM_NEED_MANA); return; }
		if (simSpellTarget(cmd - CMD_SPELLS) == TARGET_SELF) { unitOrder(g, UNIT_CAST, u, cmd - CMD_SPELLS, -1, 0, 0, REP_1); return; }   /* cast at once */
		g->pending = cmd; g->caster = u; g->ui.hint = cmd;              /* then a click on its target */
		return;
	}
	if ((cmd >= CMD_TRAINWARRIOR && cmd <= CMD_TRAINADV) || cmd == CMD_RESEARCH) {
		int u = g->ui.bar.open ? g->ui.bar.unit : firstSelected(g);
		g->ui.bar.open = 0; g->pending = -1; g->ui.hint = -1;
		if (u < 0) return;
		unitOrder(g, cmd == CMD_RESEARCH ? UNIT_RESEARCH : UNIT_TRAIN, u, cmd - CMD_TRAINWARRIOR, 0, 0, 0, REP_1);
		return;
	}
	if (cmd == CMD_HIRE || cmd == CMD_SENDAWAY) {        /* the recruit whose bar it is */
		int u = g->ui.bar.open ? g->ui.bar.unit : firstSelected(g);
		g->ui.bar.open = 0; g->pending = -1; g->ui.hint = -1;
		if (u < 0) return;
		if (cmd == CMD_SENDAWAY) { unitOrder(g, UNIT_SENDAWAY, u, 0, 0, 0, 0, REP_NONE); return; }
		unitOrder(g, UNIT_HIRE, u, 0, 0, 0, 0, REP_HIRE1);   /* the one hired becomes the selection */
		return;
	}
	g->ui.bar.open = 0;
	if (cmd == CMD_STOP) { Order o; orderStart(g, &o, ORD_STOP, -1); give(g, &o, REP_NONE); g->pending = -1; g->ui.hint = -1; return; }
	if (cmd == CMD_UNLOAD || cmd == CMD_DROP || cmd == CMD_TAKERES || cmd == CMD_RETURN) {   /* vehicles let everyone out; what is carried put down; resources taken; carried home */
		eachOrder(g, cmd == CMD_UNLOAD ? EACH_UNLOAD : cmd == CMD_DROP ? EACH_DROP : cmd == CMD_TAKERES ? EACH_STEAL : EACH_RETURN, -1, 0, 0);
		g->pending = -1; g->ui.hint = -1; return;
	}
	if (cmd == CMD_BATTLECRY) {                          /* the leader's Battle Cry: at once, for the whole clan */
		int r = unitOrder(g, UNIT_BATTLECRY, g->ui.bar.unit, 0, 0, 0, 0, REP_NONE);
		if (r == SIM_NEED_INFLUENCE) uiMessageString(&g->ui, 985);   /* "Your Influence is too low." */
		else if (r == 0) uiMessageText(&g->ui, "Battle Cry!");        /* ours */
		g->pending = -1; g->ui.hint = -1; return;
	}
	if (cmd == CMD_INFLUENCE) {                          /* the leader's Raise Influence: at once */
		unitOrder(g, UNIT_INFLUENCE, g->ui.bar.unit, 0, 0, 0, 0, REP_NONE);
		g->pending = -1; g->ui.hint = -1; return;
	}
	if (cmd == CMD_GROUP) g->caster = g->ui.bar.unit;                     /* the unit whose bar it was is the anchor */
	g->pending = cmd == CMD_MOVE || cmd == CMD_ATTACK || cmd == CMD_GROUP || cmd == CMD_WORKLAND || cmd == CMD_REPAIR ? cmd : -1;
	g->ui.hint = g->pending;
}

/* War Wind II: a command from the bar or its key (ui2.h). Move, Attack, Group move, Harvest,
 * Persuade and Repair wait for a click; Build puts the builder's list in the panel; Hire, Take
 * resources and Buy influence are done at once. */
static void command2(Game *g, int cmd)
{
	int unit = g->ui2.bar.open ? g->ui2.bar.unit : firstSelected(g);
	g->ui2.bar.open = 0; g->pending = -1; g->ui.hint = -1; g->hint2 = -1;
	if (unit < 0) return;
	if (cmd == U2_STOP) { Order o; orderStart(g, &o, ORD_STOP, -1); give(g, &o, REP_NONE); return; }
	if (cmd == U2_BUILD) { g->ui2.build = unit; g->ui2.spells = -1; return; }
	if (cmd == U2_CAST) { g->ui2.spells = unit; g->ui2.build = -1; return; }   /* its list of spells in the panel (0x46a820) */
	if (cmd == U2_PURCHASE) { uint8_t kd[SIM_SHOP2]; uint16_t pr[SIM_SHOP2]; if (simShop2(&g->sim, unit, kd, pr)) g->shop2 = unit + 1; return; }   /* its list (message 0x7d, the game's state 10) */
	if (cmd == U2_TALK) { if (g->sim.unit[unit].note) { g->note2 = unit + 1; unitOrder(g, UNIT_NOTE2, unit, 0, 0, 0, 0, REP_NONE); } return; }   /* what it has to say (message 0x7c) */
	if (cmd == U2_INFLUENCE) { unitOrder(g, UNIT_INFLUENCE2, unit, 0, 0, 0, 0, REP_2); return; }   /* the leader, at once (order 0x6e) */
	if (cmd == U2_BERSERK) { eachOrder(g, EACH_BERSERK2, unit, 0, 0); return; }   /* at once, for everybody selected (order 0xe3) */
	if (cmd == U2_WAYPOINT) { g->wayBar = 1; g->nway = 0; return; }   /* the next clicks on the map are way points */
	if (cmd == U2_UNMORPH) { eachOrder(g, EACH_UNMORPH2, unit, 0, 0); return; }   /* back from the tree, for everybody selected (order 0x69) */
	if (cmd == U2_FLY || cmd == U2_LAND) { eachOrder(g, cmd == U2_FLY ? EACH_FLY2 : EACH_LAND2, unit, 0, 0); return; }   /* at once, for everybody selected (orders 0xab, 0xac) */
	if (cmd == U2_HIRE || cmd == U2_TAKE) {                  /* at once, for everybody selected (orders 0x71, 0x6f) */
		Order o; orderStart(g, &o, ORD_HIRE_TAKE2, unit); o.a[0] = cmd == U2_TAKE;
		give(g, &o, REP_2);
		return;
	}
	if (cmd == U2_DROP || cmd == U2_STORE) { eachOrder(g, cmd == U2_DROP ? EACH_DROP : EACH_STORE2, -1, 0, 0); return; }   /* at once, for everybody selected */
	g->caster = unit;
	g->pending = cmd == U2_MOVE ? CMD_MOVE : cmd == U2_ATTACK ? CMD_ATTACK : cmd == U2_GROUP ? CMD_GROUP : cmd == U2_HARVEST ? CMD_WORKLAND : cmd == U2_PERSUADE ? PEND2_PERSUADE : cmd == U2_REPAIR ? PEND2_REPAIR : cmd == U2_UNLOAD ? PEND2_UNLOAD : cmd == U2_TAME ? PEND2_TAME : cmd == U2_PACIFY ? PEND2_PACIFY : cmd == U2_MOUNT ? PEND2_MOUNT : cmd == U2_BURROW ? PEND2_BURROW : cmd == U2_EXPLORE ? PEND2_EXPLORE : -1;
	if (g->pending >= 0) g->hint2 = 102 + cmd;
}

/* War Wind II: a button of the panel's middle. A crossed one says why; a building goes to its
 * outline; research and the greater building start at once; a training waits for a click on
 * the unit that is to take it (0x471f00). */
static void button2(Game *g, const Ui2Button *b)
{
	g->pending = -1; g->hint2 = -1;
	if (b->no == UI2_NOT_YET) { uiMessageText(&g->ui, "This spell is not in the engine yet."); return; }   /* our own words */
	if (b->no) { char buf[96]; uiMessageText(&g->ui, ui2Text(&g->ui2, (unsigned)b->no, buf, sizeof buf)); return; }
	if (b->kind == U2B_STANCE) { Order o; orderStart(g, &o, ORD_STANCE2, -1); o.a[0] = b->value; give(g, &o, REP_NONE); return; }   /* for everybody selected */
	if (b->kind == U2B_ITEM) {                              /* a held thing (0x4712f0): used at once, or it waits for a click on the map */
		int how = simItemUse2(&g->sim, g->ui2.shown, b->value);
		if (how == SIM_USE_NOW) unitOrder(g, UNIT_USE2, g->ui2.shown, b->value, -1, -1, 0, REP_NONE);
		else if (how) { g->caster = g->ui2.shown; g->useSlot = b->value; g->pending = PEND2_USE; g->hint2 = b->hint; }
		return;
	}
	if (b->kind == U2B_SPELL) {                             /* 0x489ce0, 0x48c740: done where the caster stands, or it waits for a click on the map */
		if (g->ui2.spells < 0) return;
		if (g->sim.spell2[b->value].self) { unitOrder(g, UNIT_CAST2, g->ui2.spells, b->value, -1, -1, 0, REP_CAST2); g->ui2.spells = -1; }
		else { g->caster = g->ui2.spells; g->pending = PEND2_CAST + b->value; g->hint2 = b->hint; }
		return;
	}
	if (b->kind == U2B_LAY && g->ui2.build >= 0) { g->builder = g->ui2.build; g->pending = PEND2_LAY + b->value; g->hint2 = b->hint; }
	else if (b->kind == U2B_MAKE && g->ui2.build >= 0) {    /* 0x4896f0: a place on the map next, but for the one a unit turns into */
		if (simMakeKind2(&g->sim, b->value) == MAKE2_SELF) unitOrder(g, UNIT_MAKE2, g->ui2.build, b->value, -1, -1, 0, REP_2);
		else { g->builder = g->ui2.build; g->pending = PEND2_MAKE + b->value; g->hint2 = b->hint; }
	}
	else if (b->kind == U2B_BUILD && g->ui2.build >= 0) { g->placing = b->value; g->builder = g->ui2.build; g->hint2 = b->hint; }
	else if (b->kind == U2B_RESEARCH && g->selB >= 0) unitOrder(g, UNIT_RESEARCH2, g->selB, b->value, 0, 0, 0, REP_2);
	else if (b->kind == U2B_GREATER && g->selB >= 0) unitOrder(g, UNIT_GREATER2, g->selB, 0, 0, 0, 0, REP_2);
	else if (b->kind == U2B_TRAIN) { g->pending = PEND2_TRAIN + b->value; g->hint2 = b->hint; }
	else if (b->kind == U2B_EXTEND) { g->pending = PEND2_EXTEND; g->hint2 = b->hint; }
}

/* The left click that completes a Move or Attack. */
/* War Wind II: where a line begun at (lx0, ly0) ends with the mouse at screen (x, y): along the
 * row or the column, whichever the mouse has gone further on. */
static void lineEnd(const Game *g, int x, int y, int *ex, int *ey)
{
	int mx, my;
	if (x < g->view.screen.x0) x = g->view.screen.x0;
	if (y < g->view.screen.y0) y = g->view.screen.y0;
	if (x >= g->view.screen.x1) x = g->view.screen.x1 - 1;
	if (y >= g->view.screen.y1) y = g->view.screen.y1 - 1;
	mx = (g->view.x + x - g->view.screen.x0) / WORLD_SQ; my = (g->view.y + y - g->view.screen.y0) / WORLD_SQ;
	if (mx >= g->world.gw) mx = g->world.gw - 1;
	if (my >= g->world.gh) my = g->world.gh - 1;
	if (abs(mx - g->lx0) >= abs(my - g->ly0)) { *ex = mx; *ey = g->ly0; } else { *ex = g->lx0; *ey = my; }
}

static void pendingAt(Game *g, int x, int y)
{
	int mx = g->view.x + x - g->view.screen.x0, my = g->view.y + y - g->view.screen.y0;
	answerSound(g);
	if (!minimapToMap(&g->minimap, &g->world, x - (g->W - SCREEN_W), y, &mx, &my)) {   /* the minimap is where its panel is */
		int t = viewThingAt(&g->view, &g->world, x, y, THING_UNIT);
		Unit *v = t >= 0 && !g->world.thing[t].hidden ? unitOfThing(g, t) : NULL;
		int sx = mx / WORLD_SQ, sy = my / WORLD_SQ, vi = v ? (int)(v - g->sim.unit) : -1;
		Order o;
		if (g->pending == CMD_ATTACK && v && simIsCloud(&g->sim, v)) { v = NULL; vi = -1; }   /* a cloud is no target: the click counts as one on the ground under it (seen in the original: the leader walked to the spot and stood) */
		if (g->pending == CMD_ATTACK && v && v->owner != PLAYER) { orderStart(g, &o, ORD_ATTACK, -1); o.a[0] = vi; give(g, &o, REP_NONE); goto done; }
		if (g->pending == CMD_ATTACK && !v && (t = enemyBuildingAt(g, mx, my, 1)) >= 0) { orderStart(g, &o, ORD_ATTACK_BUILDING, -1); o.a[0] = t; give(g, &o, REP_NONE); goto done; }
		if (g->pending >= CMD_SPELLS && g->pending < CMD_SPELLS + SIM_SPELLS) {
			int spell = g->pending - CMD_SPELLS;
			if (simSpellTarget(spell) == TARGET_GROUND) unitOrder(g, UNIT_CAST, g->caster, spell, -1, sx, sy, REP_1);
			else if (v) unitOrder(g, UNIT_CAST, g->caster, spell, vi, 0, 0, REP_1);
			goto done;                                  /* no target there: nothing happens */
		}
		if (g->pending == CMD_GROUP) { groupMove(g, sx, sy, g->caster); goto done; }
		if (g->pending == CMD_WORKLAND) {                  /* War Wind II's Workbots to butanium, else the workers mine; nothing there: nothing happens */
			int qx, qy;
			orderStart(g, &o, ORD_WORK, -1); o.a[0] = sx; o.a[1] = sy; o.a[2] = g->two ? GROUND_TWO : 0;
			if (sourceAt(g, mx, my, &qx, &qy)) { o.a[2] |= GROUND_SOURCE; o.a[4] = qx; o.a[5] = qy; }
			give(g, &o, REP_NONE);
			goto done;
		}
		if (g->pending == PEND2_UNLOAD) { eachOrder(g, EACH_UNLOAD2, g->caster, sx, sy); goto done; }   /* every selected vehicle with riders (order 0x10) */
		if (g->pending == PEND2_REPAIR) { eachOrder(g, EACH_REPAIR2, g->caster, sx, sy); goto done; }   /* everybody selected that may (0x40b420, order 0x22); nothing to repair there: nothing happens */
		if (g->pending == PEND2_TAME || g->pending == PEND2_PACIFY) {   /* everybody selected that may (0x40b420, orders 5 and 0xdf); no being there: nothing happens */
			if (vi >= 0) eachOrder(g, g->pending == PEND2_TAME ? EACH_TAME2 : EACH_PACIFY2, g->caster, vi, 0);
			goto done;
		}
		if (g->pending == PEND2_EXPLORE) { eachOrder(g, EACH_EXPLORE2, g->caster, sx, sy); goto done; }   /* everybody selected, each in the direction from where it stands (order 0xe5) */
		if (g->pending == PEND2_BURROW) { eachOrder(g, EACH_BURROW2, g->caster, sx, sy); goto done; }   /* everybody selected that may (order 0xae) */
		if (g->pending == PEND2_MOUNT) { if (v) unitOrder(g, UNIT_MOUNT2, g->caster, vi, 0, 0, 0, REP_NONE); goto done; }   /* 0xe0: only on a Bonca */
		if (g->pending == PEND2_PERSUADE) { if (v && v != &g->sim.unit[g->caster]) unitOrder(g, UNIT_HIRE2, g->caster, vi, 0, 0, 0, REP_2); goto done; }
		if (g->pending == PEND2_USE) { unitOrder(g, UNIT_USE2, g->caster, g->useSlot, sx, sy, 0, REP_USE2); goto done; }
		if (g->pending >= PEND2_LAY && g->pending < PEND2_LAY + LAY2_KINDS) { unitOrder(g, UNIT_LAY2, g->builder, g->pending - PEND2_LAY, sx, sy, 0, REP_2); goto done; }
		if (g->pending >= PEND2_MAKE) {                     /* where the outline says no, the click does nothing and the order goes on waiting (0x46e0d5) */
			if (!simMakeRoom2(&g->sim, g->pending - PEND2_MAKE, sx, sy)) return;
			unitOrder(g, UNIT_MAKE2, g->builder, g->pending - PEND2_MAKE, sx, sy, 0, REP_2); goto done;
		}
		if (g->pending >= PEND2_CAST && g->pending < PEND2_CAST + SIM_SPELLS2) {
			unitOrder(g, UNIT_CAST2, g->caster, g->pending - PEND2_CAST, sx, sy, 0, REP_CAST2);
			if (g->two) g->ui2.spells = -1;
			goto done;
		}
		if (g->pending == PEND2_EXTEND) { if (v && v->owner == PLAYER) unitOrder(g, UNIT_EXTEND2, vi, 0, 0, 0, 0, REP_2); goto done; }
		if (g->pending >= PEND2_TRAIN) { if (v && v->owner == PLAYER) unitOrder(g, UNIT_TRAIN, vi, g->pending - PEND2_TRAIN, 0, 0, 0, REP_2); goto done; }
		if (g->pending == CMD_REPAIR) { orderStart(g, &o, ORD_REPAIR_AT, -1); o.a[0] = sx; o.a[1] = sy; o.a[2] = 0; give(g, &o, REP_NONE); goto done; }
	}
	{
		Order o; orderStart(g, &o, ORD_MOVE, -1);
		o.a[0] = mx / WORLD_SQ; o.a[1] = my / WORLD_SQ;
		give(g, &o, REP_NONE);
	}
done:
	g->pending = -1; g->ui.hint = -1; g->hint2 = -1;
}

/* The building outline under the mouse: its top-left square, and whether it may go there (seen in
 * the game: the square under the mouse minus half the footprint; green where allowed, red not;
 * only on squares the player has seen). */
static int placeAt(Game *g, int x, int y, int *sx, int *sy)
{
	const BuildingStats *b;
	int i, j;
	if (g->placing >= PLACE_VEHICLE) {                  /* a vehicle: the square under the mouse is its top left (seen) */
		*sx = (g->view.x + x - g->view.screen.x0) / WORLD_SQ;
		*sy = (g->view.y + y - g->view.screen.y0) / WORLD_SQ;
		return simCanPlaceVehicle(&g->sim, g->placing - PLACE_VEHICLE, *sx, *sy) && g->fog.explored[*sy * g->fog.gw + *sx];
	}
	if (g->placing >= PLACE_PIECE) {                    /* a wall or road: one square */
		*sx = (g->view.x + x - g->view.screen.x0) / WORLD_SQ;
		*sy = (g->view.y + y - g->view.screen.y0) / WORLD_SQ;
		return simCanLay(&g->sim, g->placing - PLACE_PIECE, *sx, *sy, g->builder) && g->fog.explored[*sy * g->fog.gw + *sx];
	}
	b = &g->sim.bstats[g->placing];
	*sx = (g->view.x + x - g->view.screen.x0) / WORLD_SQ - b->w / 2;
	*sy = (g->view.y + y - g->view.screen.y0) / WORLD_SQ - b->h / 2;
	if (!simCanPlace(&g->sim, g->placing, *sx, *sy, g->builder)) return 0;
	for (j = *sy; j < *sy + b->h; j++)
		for (i = *sx; i < *sx + b->w; i++) if (!g->fog.explored[j * g->fog.gw + i]) return 0;
	return 1;
}

static void centreView(Game *g, int mx, int my)
{
	g->view.x = mx - (g->view.screen.x1 - g->view.screen.x0) / 2;
	g->view.y = my - (g->view.screen.y1 - g->view.screen.y0) / 2;
	viewScroll(&g->view, &g->world, 0, 0);
}

/* Other players' units: hidden out of sight, or drawn where they were last seen. */
static void applySight(Game *g)
{
	int i;
	for (i = 0; i < g->world.nThing; i++)               /* others' land mines: only where a spell finds them (WW.EXE) */
		if (g->world.thing[i].kind == THING_WALL && !g->two && g->world.thing[i].type == PIECE_MINE) g->world.thing[i].unseen = !simSeesMine(&g->sim, PLAYER, i);
		else if (g->world.thing[i].kind == THING_WALL && g->two && (g->world.thing[i].type == WW2_TRIP || g->world.thing[i].type == WW2_REMOTE))
			g->world.thing[i].unseen = !simSeesMine2(&g->sim, PLAYER, i);   /* War Wind II: another owner's mine only where The Eye finds it (its Detection skill is not in the engine) */
	for (i = 0; i < g->sim.nUnit; i++) {
		Unit *u = &g->sim.unit[i];
		Thing *t = &g->world.thing[u->thing];
		Ghost *gh = &g->ghost[i];
		if (u->state == UNIT_DEAD || u->state == UNIT_ABOARD) { t->hidden = 1; gh->seen = 0; u->selected = 0; continue; }
		t->faint = 0;
		if (u->owner == PLAYER || (fogSees(&g->fog, u->sx, u->sy) && simSeenAs(&g->sim, PLAYER, u) < 4)) {
			t->faint = simSeenAs(&g->sim, PLAYER, u) == 3 || simFaint(&g->sim, u);     /* Hidden: see-through (help); a cloud that is off (WW.EXE 0x4207c1) */
			gh->seen = 1; gh->x = t->x; gh->y = t->y; gh->frame = t->frame; gh->mirror = t->mirror;
			t->hidden = 0;
		} else {
			if (fogSees(&g->fog, u->sx, u->sy)) gh->seen = 0;   /* Invisible in plain sight: no memory of it there either */
			t->hidden = 1;
			u->selected = 0;
		}
	}
	/* War Wind: a building's roof comes off for the player only when one of the player's side is
	 * inside, or it is the player's side's own and someone is in it; and only in sight. Otherwise
	 * it is drawn roofed and those inside are not seen. (A player's account of the original: a
	 * building hides what goes on inside from an enemy; not read from WW.EXE.) */
	for (i = 0; i < g->world.nThing && !g->two; i++) {
		Thing *t = &g->world.thing[i];
		int x0, y0, x1, y1, k, open = 0, lit = 0, old = 0, x, y;
		if (t->kind == THING_WALL && t->type != PIECE_MINE) {   /* another side's wall, fence or road piece likewise (ours; seen: a computer's fence at its door showing in the dark) */
			x = t->x / WORLD_SQ; y = t->y / WORLD_SQ;
			if (x < 0 || y < 0 || x >= g->fog.gw || y >= g->fog.gh || fogSees(&g->fog, x, y) || (g->metOld && g->fog.explored[y * g->fog.gw + x])
			    || t->owner == PLAYER || !t->owner || simAllied(&g->sim, PLAYER, t->owner) || g->sim.tick < 2) t->met = 1;
			t->unseen = !t->met;
			continue;
		}
		if (t->kind != THING_BUILDING || t->type >= 24) continue;
		t->roofed = 0;
		x0 = t->x / WORLD_SQ; y0 = t->y / WORLD_SQ; x1 = x0 + g->sim.bstats[t->type].w; y1 = y0 + g->sim.bstats[t->type].h;
		for (y = y0; y < y1 && !lit; y++) for (x = x0; x < x1 && !lit; x++) lit = fogSees(&g->fog, x, y);
		/* another side's building is not drawn until it has been in sight once (ours: the fog keeps what was seen; one put up since on explored ground showed at once, a player's report) */
		for (y = y0; y < y1 && !old && g->metOld; y++) for (x = x0; x < x1 && !old; x++) old = x < g->fog.gw && y < g->fog.gh && g->fog.explored[y * g->fog.gw + x];
		if (lit || old || t->owner == PLAYER || !t->owner || simAllied(&g->sim, PLAYER, t->owner) || g->sim.tick < 2) t->met = 1;
		t->unseen = !t->met;
		if (!simFinished(&g->sim, i)) continue;
		for (k = 0; k < g->sim.nUnit && lit && !open; k++) {
			const Unit *u = &g->sim.unit[k];
			if (u->state != UNIT_ALIVE || u->sx < x0 || u->sy < y0 || u->sx >= x1 || u->sy >= y1) continue;
			open = u->owner == PLAYER || (u->owner && simAllied(&g->sim, PLAYER, u->owner)) || t->owner == PLAYER || (t->owner && simAllied(&g->sim, PLAYER, t->owner));
		}
		if (open) continue;
		t->roofed = 1;
		for (k = 0; k < g->sim.nUnit; k++) {
			Unit *u = &g->sim.unit[k];
			if (u->state != UNIT_ALIVE || u->sx < x0 || u->sy < y0 || u->sx >= x1 || u->sy >= y1) continue;
			g->world.thing[u->thing].hidden = 1; g->ghost[k].seen = 0; u->selected = 0;
		}
	}
}

/* Draw the remembered ghosts in place of hidden units, then put the real state back. */
static void swapGhosts(Game *g, int in)
{
	int i, race = -1;
	for (i = 0; i < g->sim.nUnit && race < 0; i++) if (g->sim.unit[i].owner == PLAYER && g->sim.unit[i].type >= 12 && g->sim.unit[i].type < 52) race = (g->sim.unit[i].type - 12) / 10;
	for (i = 0; i < g->sim.nUnit && g->realSet; i++) {      /* Disguised: drawn as the player's own unit of its rank (help) */
		Unit *u = &g->sim.unit[i];
		Thing *t = &g->world.thing[u->thing];
		if (in) {
			const D3gr *d;
			g->realSet[i] = NULL;
			if (t->hidden || race < 0 || simRank(u->type) < 1 || simSeenAs(&g->sim, PLAYER, u) != 2) continue;
			d = worldUnitSet(&g->world, (unsigned)(12 + race * 10 + simRank(u->type) - 1));
			if (!d || d->count <= t->frame) continue;
			g->realSet[i] = t->set; t->set = d;
		} else if (g->realSet[i]) { t->set = g->realSet[i]; g->realSet[i] = NULL; }
	}
	for (i = 0; i < g->sim.nUnit; i++) {
		Thing *t = &g->world.thing[g->sim.unit[i].thing];
		Ghost *gh = &g->ghost[i];
		Ghost keep;
		if (!t->hidden && in) continue;
		if (in) {
			if (!gh->seen || g->sim.unit[i].state == UNIT_ABOARD) continue;
			keep.x = t->x; keep.y = t->y; keep.frame = t->frame; keep.mirror = t->mirror; keep.seen = 2;
			t->x = gh->x; t->y = gh->y; t->frame = gh->frame; t->mirror = gh->mirror; t->hidden = 0;
			*gh = keep;                                     /* gh now holds the real state */
		} else if (gh->seen == 2) {
			keep = *gh;
			gh->x = t->x; gh->y = t->y; gh->frame = t->frame; gh->mirror = t->mirror; gh->seen = 1;
			t->x = keep.x; t->y = keep.y; t->frame = keep.frame; t->mirror = keep.mirror; t->hidden = 1;
		}
	}
}

/* Turns this step's input into scrolling, selection and orders, then advances the game. */
#define END_DELAY (2 * SIM_HZ)
#define CAMPAIGN_OBJECTIVES 1180     /* RES.000: + 20 x race + 2 x mission (docs/formats.md) */
#define OBJECTIVE_TICKS (15 * SIM_HZ)   /* the objective stays up this long at the start (ours) */          /* the end screen comes this long after the game ends (assumed) */

/* War Wind II: the campaign map a name such as SCENARIO/LEVELS/LEVELS.DAT:12 is, 1-48; 0 another map. */
static int level2Of(const char *map)
{
	const char *c = strrchr(map, ':'), *f = c;
	int n;
	while (f && f > map && f[-1] != '/' && f[-1] != '\\') f--;
	if (!c || c - f != 10 || (strncmp(f, "LEVELS.DAT", 10) && strncmp(f, "levels.dat", 10))) return 0;
	n = atoi(c + 1);
	return n >= 0 && n < WW2_LEVELS && c[1] >= '0' && c[1] <= '9' ? n + 1 : 0;
}

static void endScreen(Game *g, int state)
{
	int i; long left = 0;
	for (i = 0; i < g->sim.nUnit; i++) {
		const Unit *u = &g->sim.unit[i];
		left += u->owner == PLAYER && (g->two ? simAlive(u) : u->state == UNIT_ALIVE) && !u->recruit && g->sim.stats[u->type].group != 11;   /* War Wind II: riders too (the game counts made less lost, 0x8ee44c) */
	}
	g->endStat[0] = g->sim.resources[PLAYER]; g->endStat[1] = g->sim.clan[PLAYER]; g->endStat[2] = left;
	g->endStat[3] = g->sim.lost[PLAYER]; g->endStat[4] = g->sim.built[PLAYER]; g->endStat[5] = g->sim.killed[PLAYER];
	if (g->two ? ui2EndOpen(&g->ui2, state == GAME_WON, g->endPalette) : uiEndOpen(&g->ui, state == GAME_WON, g->endPalette)) memcpy(g->endPalette, g->world.palette, sizeof g->endPalette);
	g->ended = state; g->newPalette = 1;
	g->ui.bar.open = 0; g->placing = -1; g->pending = -1; g->dragging = 0; g->lining = 0;
}

/* The quick save: one file in the platform's folder for saved games. */
static void quickPath(char *out, int size)
{
	char dir[400];
	platSaveDir(dir, sizeof dir);
	snprintf(out, (size_t)size, "%squick.sav", dir);
}

static void saveTo(Game *g, int stage, const char *path, int quiet)
{
	SaveInfo info;
	memset(&info, 0, sizeof info);
	info.stage = stage; info.slot = g->slot; info.carried = g->carried; info.heroesIn = g->heroesIn; info.carry2 = g->carry2;
	info.viewX = g->view.x; info.viewY = g->view.y;
	snprintf(info.map, sizeof info.map, "%s", g->map);
	snprintf(info.clan, sizeof info.clan, "%s", g->clan);
	snprintf(info.tag, sizeof info.tag, "%s", g->tag); info.player = PLAYER; info.setup = g->setup;
	memcpy(info.who, g->who, sizeof info.who); memcpy(info.race, g->srace, sizeof info.race);
	if (saveWrite(path, &info, &g->hall, &g->world, &g->sim, &g->fog, &g->ai, &g->victory, g->ghost, (size_t)g->sim.capUnit * sizeof *g->ghost)) {
		snprintf(g->ui.msg, sizeof g->ui.msg, "Could not save the game."); printf("could not write %s\n", path);
	} else if (quiet) return;
	else { snprintf(g->ui.msg, sizeof g->ui.msg, "Game saved."); printf("saved %s\n", path); }
	g->ui.msgTicks = UI_MSG_TICKS;
}

static void saveNow(Game *g, int stage)
{
	char path[512];
	quickPath(path, sizeof path);
	saveTo(g, stage, path, 0);
}

static int startMap(Game *g, char *err, int errlen);
static void endMap(Game *g);

/* Loads a saved game: the map as usual, then the saved state over it. 0 on success. */
static int loadGame(Game *g, const char *path, char *err, int errlen)
{
	SaveInfo info;
	if (saveReadInfo(path, &info, &g->hall)) { snprintf(err, (size_t)errlen, "%s is not a saved game of this version", path); return -1; }
	g->slot = info.slot; g->carried = info.carried; g->loaded = 1;
	snprintf(g->clanBuf, sizeof g->clanBuf, "%s", info.clan); g->clan = g->clanBuf;
	snprintf(g->map, sizeof g->map, "%s", info.map);
	snprintf(g->tag, sizeof g->tag, "%s", info.tag); g->setup = info.setup; thePlayer = info.player;
	memcpy(g->who, info.who, sizeof g->who); memcpy(g->srace, info.race, sizeof g->srace);
	if (startMap(g, err, errlen)) { g->loaded = 0; return -1; }
	g->loaded = 0;
	if (info.stage == SAVE_HALL) { if (g->briefing && HALLED(g)) g->hallState = 0; return 0; }
	if (saveReadState(path, &g->world, &g->sim, &g->fog, &g->ai, &g->victory, g->ghost, (size_t)g->sim.capUnit * sizeof *g->ghost)) {
		snprintf(err, (size_t)errlen, "%s does not fit this map", path); return -1;
	}
	g->briefing = 0; g->askUnits = 0; g->hallState = -1; g->heroesIn = info.heroesIn; g->carry2 = info.carry2; g->carryUp = 0; g->brief2 = 0; g->newPalette = 1;
	g->view.x = info.viewX; g->view.y = info.viewY; viewScroll(&g->view, &g->world, 0, 0);
	fogUpdate(&g->fog, &g->sim); g->metOld = 1; applySight(g); g->metOld = 0;
	snprintf(g->ui.msg, sizeof g->ui.msg, "Game loaded."); g->ui.msgTicks = UI_MSG_TICKS;
	return 0;
}

/* The chosen heroes come in on the map's hero places, once, when the briefing is accepted. */
static void heroesIn(Game *g)
{
	SimHero h[HALL_SLOTS]; uint8_t slot[HALL_SLOTS]; int n;
	if (g->heroesIn || (g->slot < 0 && !g->two)) return;
	g->heroesIn = 1;
	if ((n = hallChosen(&g->hall, h, slot)) > 0) {
		printf("%d heroes from the Hall came in\n", simPlaceHeroes(&g->sim, PLAYER, h, slot, n));
		fogUpdate(&g->fog, &g->sim); applySight(g);
	}
}

/* War Wind II: how many kept units the map takes: its own number, and no more than it has places for. */
static int carryLimit(const Game *g)
{
	int k, places = 0;
	for (k = 0; k < SIM_HERO_PLACES && g->sim.heroX[k] >= 0; k++) places++;
	return g->world.bring2 < places ? g->world.bring2 : places;
}

static void centreOnPlayer(Game *g);

/* War Wind II: the choices are made: the leader becomes the one picked and the chosen units come in. */
static void carryDone(Game *g)
{
	Hall *h = &g->hall; int side = (g->level2 - 1) / 12 + 1, k, n = 0, limit = carryLimit(g);
	g->carryUp = 0;
	for (k = 0; k < HALL_SLOTS; k++) if (h->used[k] && h->chosen[k] && ++n > limit) h->chosen[k] = 0;   /* never more than the map takes */
	if (h->nLead > 1) simLeaderPick2(&g->sim, PLAYER, side, h->leadType, h->lead, h->leadHas);
	heroesIn(g);
	fogUpdate(&g->fog, &g->sim); applySight(g);
	centreOnPlayer(g);
}

/* The Hall of Heroes: adding (0) then choosing (1); Accept while choosing opens the briefing. */
static void hallStep(Game *g, Input *in, unsigned pressed)
{
	int at = (pressed & 1) ? uiHallAt(g->hallState, in->pmx, in->pmy) : HALL_NONE, k;
	if (at != HALL_NONE) fx(g, at == HALL_ACCEPT ? 488 : at == HALL_BACK ? 489 : 487);   /* WW.EXE 0x48dafc */
	int race = g->crace, mission = g->ck, limit = race >= 0 && race < 4 && mission < 7 ? g->hall.limit[race][mission] : 0;
	for (k = 0; k < in->ntyped; k++) if (in->typed[k] == '\r') at = HALL_ACCEPT;
	if (in->hit[KEY_RETURN]) { in->hit[KEY_RETURN] = 0; at = HALL_ACCEPT; }
	in->ntyped = 0;
	if (in->quit) { g->quit = 1; return; }
	if (in->key[KEY_ESCAPE]) { in->key[KEY_ESCAPE] = 0; at = g->hallState ? HALL_BACK : HALL_NONE; }
	if (g->hallState == 0) {
		if (g->hall.cur >= 0 && g->hall.cur < g->hall.ncand) {   /* the unit shown takes a name: letters and spaces, Backspace (WW.EXE 0x46c018) */
			char *name = g->hall.cand[g->hall.cur].name; size_t n;
			for (k = 0; k < in->ntext; k++) {
				int ch = (unsigned char)in->text[k];
				if ((isalpha(ch) || ch == ' ') && ch < 128 && uiHallNameFits(&g->ui, &g->world, name, ch)) { n = strlen(name); name[n] = (char)ch; name[n + 1] = 0; }
			}
			if (in->hit[KEY_BACKSPACE]) { in->hit[KEY_BACKSPACE] = 0; if ((n = strlen(name)) > 0) name[n - 1] = 0; }
		}
		in->ntext = 0;
		if (at == HALL_PREV) hallNext(&g->hall, -1);
		else if (at == HALL_NEXT) hallNext(&g->hall, 1);
		else if (at == HALL_ADD) hallAdd(&g->hall);
		else if (at == HALL_ACCEPT) { g->hallState = 1; g->hall.told = 0; }
		else if (at == HALL_SAVE) saveNow(g, SAVE_HALL);
		else if (at == HALL_LOAD) { quickPath(g->loadPath, sizeof g->loadPath); g->wantLoad = 1; }
		else if (at >= HALL_SLOT0) g->hall.sel = g->hall.sel == at - HALL_SLOT0 ? -1 : at - HALL_SLOT0;
	} else {
		if (!g->hall.told) {                            /* the instructions box: a click only puts it away (WW.EXE); Enter, ours, goes on as well */
			if (pressed & 1) { g->hall.told = 1; return; }
			if (at == HALL_ACCEPT || at == HALL_BACK) g->hall.told = 1;
		}
		if (at == HALL_BACK) g->hallState = 0;
		else if (at == HALL_ACCEPT) g->hallState = -1;  /* on to the briefing */
		else if (at >= HALL_SLOT0) hallChoose(&g->hall, at - HALL_SLOT0, limit);
	}
}

/* The game's steps this frame: as Game Speed has it, or in a network game one step a frame as
 * the host grants them (a few more when this machine is behind), whatever is open on the screen. */
static void runSteps(Game *g)
{
	/* Game Speed (WW.EXE divides its delays by setting + 1; we measured at the default, 4):
	 * setting + 1 quarter-steps a frame, so 7.5 to 45 simulation steps a second */
	int p, differ = 0; Order o;
	if (g->net.role != NET_CLIENT) {                    /* the difficulty setting, as an order when it changes (a replay, every machine); a network game's is the host's */
		orderStart(g, &o, ORD_HIT, -1);
		for (p = 0; p < 9; p++) {
			int human = g->net.role ? simPerson(&g->sim, p) : p == PLAYER, h = optionsHitChance(&g->opt, g->world.game, human);
			int harm = g->net.role ? 0 : optionsHarm(&g->opt, g->world.game, human);   /* none in a network game (WW.EXE) */
			o.a[p / 4] |= (int32_t)((uint32_t)(uint8_t)h << 8 * (p % 4)); o.a[3 + p / 4] |= (int32_t)((uint32_t)(uint8_t)(int8_t)harm << 8 * (p % 4));
			differ |= h != g->sim.hitChance[p] || harm != g->sim.hitHarm[p];
		}
		if (differ && g->mapOn) give(g, &o, REP_NONE);
	}
	if (g->net.role != NET_OFF) {
		int n;
		if (g->net.saidNew) { uiMessageText(&g->ui, g->net.said); printf("network: %s\n", g->net.said); g->net.saidNew = 0; }
		if (g->net.role == NET_HOST) netAdvance(&g->net, g->sim.tick);
		n = netBehind(&g->net, g->sim.tick) > NET_DELAY + 2 ? 3 : 1;
		while (n-- > 0 && g->mapOn && netMayStep(&g->net, g->sim.tick)) {   /* (also on the end screen: the others play on) */
			gameStep(g);
			if (g->sim.tick % FOG_EVERY == 0) { lap(0); fogUpdate(&g->fog, &g->sim); applySight(g); lap(9); }
		}
	} else {
		g->speedAcc += g->opt.v[OPT_SPEED] + 1;
		if (g->paused) g->speedAcc = 0;
		while (g->speedAcc >= 4 && !g->ended && !g->note2 && !g->shop2 && !g->carryUp && !g->brief2) {
			g->speedAcc -= 4;
			gameStep(g);
			if (g->sim.tick % FOG_EVERY == 0) { lap(0); fogUpdate(&g->fog, &g->sim); applySight(g); lap(9); }
		}
	}
	eventSounds(g);
	loopSounds(g, !g->paused && !g->ended);
}

static void step(Game *g, Input *in)
{
	int dx = 0, dy = 0, ox = g->W - SCREEN_W;           /* ox: how far right the sidebar has moved */
	int cx = (g->W - SCREEN_W) / 2, cy = (g->H - SCREEN_H) / 2;   /* where the panels over the game sit */
	unsigned pressed = in->pressed, released = in->released;
	if (in->hit[KEY_ESCAPE]) { in->key[KEY_ESCAPE] = 1; in->hit[KEY_ESCAPE] = 0; }   /* a quick tap counts as held */
	in->pressed = in->released = 0;
	if (g->net.role != NET_OFF && g->mapOn) runSteps(g);   /* a network game: every frame, whatever this player has open (it waits for nobody's panels) */
	if (g->briefing && g->reviewing) {                 /* the goal again: any button or Escape goes back */
		int at = (pressed & 1) ? uiBriefingAt(&g->ui, in->pmx, in->pmy) : BRIEF_NONE;
		if (at == BRIEF_UP || in->key[KEY_UP]) uiBriefingScroll(&g->ui, -1);
		if (at == BRIEF_DOWN || in->key[KEY_DOWN]) uiBriefingScroll(&g->ui, 1);
		if (at == BRIEF_ACCEPT || at == BRIEF_BACK || in->key[KEY_ESCAPE]) { g->briefing = g->reviewing = 0; g->newPalette = 1; in->key[KEY_ESCAPE] = 0; }
		if (in->quit) g->quit = g->exitAll = 1;
		return;
	}
	if (g->ui.opt.open) {                               /* the options panel: the game waits */
		if (in->quit) { g->quit = g->exitAll = 1; return; }
		in->pressed = pressed; in->released = released;   /* step() took them above */
		shiftMouse(in, -cx, -cy);
		optPanelStep(&g->ui.opt, in);
		shiftMouse(in, cx, cy);
		if (g->ui.opt.sfx) { fx(g, g->ui.opt.sfx); g->ui.opt.sfx = 0; }
		in->pressed = in->released = 0;
		in->ntyped = 0;
		return;
	}
	if (g->ui.helpOn) {                                 /* the help: the game waits */
		in->ntyped = 0;
		if (in->quit) { g->quit = g->exitAll = 1; return; }
		if (in->key[KEY_ESCAPE] || in->hit[KEY_F1]) uiHelpClose(&g->ui);
		else if (in->hit[KEY_UP]) uiHelpStep(&g->ui, &g->world, -1);
		else if (in->hit[KEY_DOWN]) uiHelpStep(&g->ui, &g->world, 1);
		else if (in->hit[KEY_BACKSPACE]) uiHelpStep(&g->ui, &g->world, 0);
		else if (pressed & 1) uiHelpClick(&g->ui, &g->world, in->pmx, in->pmy);
		in->key[KEY_ESCAPE] = 0; in->hit[KEY_F1] = in->hit[KEY_UP] = in->hit[KEY_DOWN] = in->hit[KEY_BACKSPACE] = 0;
		return;
	}
	if (g->gmenu) {                                     /* the game menu: the game waits */
		int at = !(pressed & 1) ? -1 : g->two ? ui2MenuAt(g->gask, in->pmx - cx, in->pmy - cy) : uiGameMenuAt(&g->ui, g->gask, in->pmx - cx, in->pmy - cy);
		in->ntyped = 0;
		if (in->quit) { g->quit = g->exitAll = 1; return; }
		if (in->key[KEY_ESCAPE]) { in->key[KEY_ESCAPE] = 0; if (g->gask) g->gask = 0; else g->gmenu = 0; return; }
		if (g->gask) {
			if (at == GM_NO) g->gask = 0;
			else if (at == GM_YES) {
				if (g->gask == 1055) { if (g->net.role == NET_OFF) g->next = 4; }   /* restart: the same map again (not a network game's) */
				else { g->quit = 1; g->exitAll = g->gask == 1054; }
				g->gask = g->gmenu = 0;
			}
			return;
		}
		switch (at) {
		case GM_SAVE: saveNow(g, SAVE_PLAYING); g->gmenu = 0; break;
		case GM_LOAD: quickPath(g->loadPath, sizeof g->loadPath); g->wantLoad = 1; g->gmenu = 0; break;
		case GM_RESTART: g->gask = 1055; break;              /* "Restart Scenario?" */
		case GM_MAINMENU: g->gask = 1053; break;             /* "Return To Main Menu?" */
		case GM_QUIT: g->gask = 1054; break;                 /* "Quit Game?" */
		case GM_RESUME: g->gmenu = 0; break;
		case GM_GOAL:
			g->gmenu = 0;
			if (g->slot >= 0 && uiBriefingOpen(&g->ui, &g->world, g->crace, g->ck, g->clan, g->briefPalette) == 0) { g->briefing = g->reviewing = 1; g->newPalette = 1; }
			break;
		case GM_OPTIONS: g->gmenu = 0; uiOptionsOpen(&g->ui, &g->world, &g->opt, ((Menu *)g->menu)->optPath, 0); if (g->two) ui2OptionsDress(&g->ui2, &g->world, &g->ui.opt); break;
		case GM_DISPLAY: g->gmenu = 0; uiOptionsOpen(&g->ui, &g->world, &g->opt, ((Menu *)g->menu)->optPath, 0); g->ui.opt.more = 1; break;   /* ours: straight to the display page */
		case GM_SOUND: g->gmenu = 0; uiOptionsOpen(&g->ui, &g->world, &g->opt, ((Menu *)g->menu)->optPath, 1); if (g->two) ui2OptionsDress(&g->ui2, &g->world, &g->ui.opt); break;
		default: break;
		}
		return;
	}
	if (g->briefing) {                                  /* Accept (or Enter) starts, Back (or Escape) quits */
		int at = (pressed & 1) ? uiBriefingAt(&g->ui, in->pmx, in->pmy) : BRIEF_NONE, k;
		if (at != BRIEF_NONE && g->hallState < 0) fx(g, at == BRIEF_ACCEPT ? 488 : at == BRIEF_BACK ? 489 : 490);
		if (g->hallState < 0 && HALLED(g) && (at == BRIEF_BACK || in->key[KEY_ESCAPE]) && !in->quit) { g->hallState = 1; in->key[KEY_ESCAPE] = 0; return; }   /* back to choosing heroes */
		if (g->hallState >= 0) { hallStep(g, in, pressed); return; }
		if (g->askUnits) {                              /* "Did you select units?": Yes starts, No goes back to the briefing (WW.EXE 0x46b690); the keys are ours */
			int a = (pressed & 1) ? uiUnitsAskAt(in->pmx, in->pmy) : -1;
			for (k = 0; k < in->ntyped; k++) a = in->typed[k] == '\r' || in->typed[k] == 'y' ? GM_YES : in->typed[k] == 'n' ? GM_NO : a;
			if (in->hit[KEY_RETURN]) { in->hit[KEY_RETURN] = 0; a = GM_YES; }
			if (in->key[KEY_ESCAPE]) { in->key[KEY_ESCAPE] = 0; a = GM_NO; }
			in->ntyped = 0;
			if (in->quit) { g->quit = 1; return; }
			if (a == GM_NO) { g->askUnits = 0; fx(g, 489); }
			if (a != GM_YES) return;
			g->askUnits = 0; fx(g, 488); at = BRIEF_ACCEPT;
		} else if (HALLED(g)) {                         /* missions 2-7 ask first, whether or not any were chosen */
			int ask = at == BRIEF_ACCEPT || in->hit[KEY_RETURN];
			for (k = 0; k < in->ntyped; k++) if (in->typed[k] == '\r' || in->typed[k] == ' ') ask = 1;
			if (ask && !in->quit && !in->key[KEY_ESCAPE]) { in->hit[KEY_RETURN] = 0; in->ntyped = 0; g->askUnits = 1; return; }
		}
		if (in->quit || in->key[KEY_ESCAPE] || at == BRIEF_BACK) { g->quit = 1; return; }
		for (k = 0; k < in->ntyped; k++) if (in->typed[k] == '\r' || in->typed[k] == ' ') at = BRIEF_ACCEPT;
		if (in->hit[KEY_RETURN]) { in->hit[KEY_RETURN] = 0; at = BRIEF_ACCEPT; }
		in->ntyped = 0;
		if (at == BRIEF_UP || in->key[KEY_UP]) uiBriefingScroll(&g->ui, -1);
		if (at == BRIEF_DOWN || in->key[KEY_DOWN]) uiBriefingScroll(&g->ui, 1);
		if (at == BRIEF_ACCEPT) { g->briefing = 0; g->newPalette = 1; heroesIn(g); if (g->slot >= 0 && g->ck < 7) movieQueue(g, "%s/%s%dMS", g->crace, g->ck + 1); }
		return;
	}
	if (g->carryUp) {                                   /* War Wind II, between two maps (0x45fec0: 0x45f770 down, 0x45ee10 up, 0x45fb90 the right button, 0x45fdf0 keys) */
		Ui2Heroes *st = &g->heroes; Hall *h = &g->hall;
		int k, go = 0, id, up, limit = carryLimit(g);
		if (in->quit) { g->quit = 1; g->exitAll = 1; return; }
		if (st->notYet > 0) st->notYet--;
		if (st->naming && h->cur >= 0 && h->cur < h->ncand) {   /* the unit shown takes a name: letters, digits, spaces; Backspace; Enter ends */
			char *nm = h->cand[h->cur].name; size_t n;
			for (k = 0; k < in->ntext; k++) {
				int ch = (unsigned char)in->text[k];
				if (ch < 128 && (isalnum(ch) || ch == ' ') && ui2HeroesNameFits(&g->world, nm, ch) && (n = strlen(nm)) + 1 < SIM_NAME) { nm[n] = (char)ch; nm[n + 1] = 0; }
			}
			if (in->hit[KEY_BACKSPACE] && (n = strlen(nm)) > 0) nm[n - 1] = 0;
			if (in->hit[KEY_RETURN] || in->hit[KEY_ESCAPE]) st->naming = 0;   /* Escape: ours */
			in->hit[KEY_BACKSPACE] = in->hit[KEY_RETURN] = in->hit[KEY_ESCAPE] = 0; in->ntext = in->ntyped = 0;
			if (!(pressed & 2)) return;
		}
		if (in->hit[KEY_ESCAPE]) { in->hit[KEY_ESCAPE] = 0; if (st->box) st->box = 0; else st->box = H2_BOX_QUIT; }   /* ours */
		for (k = 0; k < in->ntyped; k++) if (in->typed[k] == '\r') go = 1;
		if (in->hit[KEY_RETURN]) { in->hit[KEY_RETURN] = 0; go = 1; }   /* ours: Enter goes straight on to the map */
		in->ntyped = 0; in->ntext = 0;
		if (go) { st->box = 0; carryDone(g); return; }
		if (pressed & 2) {                              /* the right button: show a Hall or place unit while held; a question is answered No */
			st->naming = 0; st->box = 0;
			id = ui2HeroesAt(h, st, in->pmx, in->pmy, 1);
			st->view = id >= H2_SLOT && id < H2_SLOT + 8 ? id - H2_SLOT : id >= H2_PLACE && id < H2_PLACE + 8 ? 8 + id - H2_PLACE : -1;
		}
		if (!(in->buttons & 2)) st->view = -1;
		if ((pressed & 1) && !st->box) {
			id = ui2HeroesAt(h, st, in->pmx, in->pmy, 0);
			st->pressed = id;
			if (id == H2_UP && st->top[st->page] > 0) st->top[st->page]--;
			else if (id == H2_DOWN && st->top[st->page] + 16 < st->lines) st->top[st->page]++;
			else if (id == H2_PREV) hallNext(h, -1);
			else if (id == H2_NEXT) hallNext(h, 1);
			else if (id >= H2_LEAD && id < H2_LEAD + 4 && id - H2_LEAD < h->nLead) { h->leadType = h->leadChoice[id - H2_LEAD]; st->held = id - H2_LEAD; }
			else if (id == H2_PORTRAIT && st->stage == 1 && h->cur >= 0 && h->cur < h->ncand) st->drag = 1;
			else if (id >= H2_SLOT && id < H2_SLOT + 8 && st->stage == 2 && h->used[id - H2_SLOT] && !h->chosen[id - H2_SLOT]) { st->drag = 2; st->from = id - H2_SLOT; }
			else if (id >= H2_PLACE && id < H2_PLACE + 8 && st->stage == 2 && hallPlaceOf2(h, id - H2_PLACE) >= 0) { st->drag = 3; st->from = id - H2_PLACE; }
			else if (id == H2_NAME && st->stage == 1 && h->cur >= 0 && h->cur < h->ncand) st->naming = 1;
		}
		if (!(released & 1)) return;
		st->held = -1;
		if (st->box) {                                  /* Yes or No */
			int a = ui2HeroesBox(st, in->rmx, in->rmy), box = st->box;
			if (a == 2) st->box = 0;
			if (a != 1) return;
			st->box = 0;
			if (box == H2_BOX_GO && st->stage == 1) st->stage = 2;
			else if (box == H2_BOX_GO) carryDone(g);
			else if (box == H2_BOX_QUIT) { g->quit = 1; g->exitAll = 1; g->carryUp = 0; }
			else if (box == H2_BOX_MENU) { g->quit = 1; g->carryUp = 0; }
			else if (box == H2_BOX_REPLACE) hallPut2(h, st->boxSlot);
			return;
		}
		up = ui2HeroesAt(h, st, in->rmx, in->rmy, 0);       /* the drops (0x45b470) */
		if (st->drag == 1 && up >= H2_SLOT && up < H2_SLOT + 8) {
			if (h->used[up - H2_SLOT]) { st->box = H2_BOX_REPLACE; st->boxSlot = up - H2_SLOT; }
			else hallPut2(h, up - H2_SLOT);
		} else if (st->drag == 2 && up >= H2_PLACE && up < H2_PLACE + 8) hallToPlace2(h, st->from, up - H2_PLACE, limit);
		else if (st->drag == 3 && up >= H2_SLOT && up < H2_SLOT + 8) hallFromPlace2(h, st->from, up - H2_SLOT);
		st->drag = 0;
		if (st->pressed == up) {                        /* the buttons, let go on them */
			if (up == H2_GO) st->box = H2_BOX_GO;
			else if (up == H2_QUIT) st->box = H2_BOX_QUIT;
			else if (up == H2_MENU) st->box = H2_BOX_MENU;
			else if (up == H2_HELP) st->page = 1;
			else if (up == H2_BRIEF) st->page = 0;
			else if (up == H2_LOAD) { quickPath(g->loadPath, sizeof g->loadPath); g->wantLoad = 1; }   /* ours: the quick save, not a file list */
			else if (up == H2_SAVE) st->notYet = 3 * SIM_HZ;   /* not in yet: the game saves this screen itself */
		}
		st->pressed = -1;
		return;
	}
	if (g->shop2) {                                     /* a trader's list: a click on a line buys it; the last line, Escape or the right button: nothing */
		uint8_t kd[SIM_SHOP2]; uint16_t pr[SIM_SHOP2];
		int n = simShop2(&g->sim, g->shop2 - 1, kd, pr), k, pick = -1;
		if (in->quit) { g->quit = 1; return; }
		for (k = 0; k <= n && (pressed & 1); k++)
			if (in->pmx >= g->shopAt[k].x0 && in->pmx < g->shopAt[k].x1 && in->pmy >= g->shopAt[k].y0 && in->pmy < g->shopAt[k].y1) pick = k;
		if (!n || in->key[KEY_ESCAPE] || (pressed & 2) || pick == n) g->shop2 = 0;
		else if (pick >= 0) unitOrder(g, UNIT_BUY2, g->shop2 - 1, kd[pick], 0, 0, 0, REP_BUY2);   /* bought: back to the map */
		in->ntyped = 0; in->key[KEY_ESCAPE] = 0;
		return;
	}
	if (g->note2) {                                     /* a unit's words: a click or a key takes them away (0x471f00) */
		if (in->key[KEY_ESCAPE] || in->quit) g->quit = 1;
		else if (pressed || in->ntyped) g->note2 = 0;
		in->ntyped = 0;
		return;
	}
	if (g->brief2) {                                    /* War Wind II: "Start Game?" (0x46dca0, 0x472e60; the keys y and n 0x4747f0; Enter and Escape are ours) */
		int k, pick = 0;
		if (in->quit) { g->quit = 1; return; }
		for (k = 0; k < in->ntyped; k++) pick = in->typed[k] == 'y' || in->typed[k] == 'Y' || in->typed[k] == '\r' ? 1 : in->typed[k] == 'n' || in->typed[k] == 'N' ? 2 : pick;
		if (in->hit[KEY_RETURN]) { in->hit[KEY_RETURN] = 0; pick = 1; }
		if (in->key[KEY_ESCAPE]) { in->key[KEY_ESCAPE] = 0; pick = 2; }
		in->ntyped = 0;
		if (pressed & 1) for (k = 0; k < 2; k++)
			if (in->pmx >= g->briefAt[k].x0 && in->pmx < g->briefAt[k].x1 && in->pmy >= g->briefAt[k].y0 && in->pmy < g->briefAt[k].y1) pick = k + 1;
		if (pick == 1) g->brief2 = 0;                   /* Yes: the map begins */
		else if (pick == 2) g->quit = 1;                /* No: out of the mission (the game: back to its menu) */
		return;
	}
	if (g->ended && g->ask2) {                          /* War Wind II: the question a won map ends in, answered by a click or 1 and 2 */
		int k, pick = 0;
		if (in->key[KEY_ESCAPE] || in->quit) { g->quit = 1; return; }
		for (k = 0; k < in->ntyped; k++) if (in->typed[k] == '1' || in->typed[k] == '2') pick = in->typed[k] - '0';
		for (k = 0; k < 2 && (pressed & 1); k++)
			if (in->pmx >= g->askAt[k].x0 && in->pmx < g->askAt[k].x1 && in->pmy >= g->askAt[k].y0 && in->pmy < g->askAt[k].y1) pick = k + 1;
		in->ntyped = 0;
		if (pick) { g->nextLevel2 = victoryNext2(&g->victory, &g->sim, pick, NULL); g->ask2 = 0; g->next = g->nextLevel2 > 0 ? 1 : 3; }   /* its film came before the question */
		return;
	}
	if (g->ended) {                                     /* the end screen: a click or a key ends it */
		if (in->key[KEY_ESCAPE] || in->quit) g->quit = 1;
		else if (pressed || in->ntyped) {               /* in a campaign: on to the next mission, or this one again */
			if (g->two && g->level2 && g->ended == GAME_WON) {   /* War Wind II: the map the game goes on to; some ask first */
				int ask = -1;
				g->nextLevel2 = victoryNext2(&g->victory, &g->sim, 0, &ask);
				if (g->nextLevel2 < 0) { g->ask2 = ask + 1; g->newPalette = 1; in->ntyped = 0; movieAfter(g); return; }   /* the question comes over the map, in its colours, after the film */
				g->next = g->nextLevel2 > 0 ? 1 : 3;
			}
			else if (g->two) g->next = !g->level2 ? 3 : 2;
			else g->next = g->slot < 0 || g->ck > 6 ? 3 : g->ended == GAME_LOST ? 2 : g->ck < 6 && !g->wonAll ? 1 : 3;   /* a built-in scenario: back to the race menu (seen after a win; assumed after a loss) */
			movieAfter(g);
		}
		in->ntyped = 0;
		return;
	}
	if (in->hit[KEY_F5]) saveNow(g, SAVE_PLAYING);     /* F5 quick save, F8 quick load (ours; F9-F12 are the game's own) */
	if (in->hit[KEY_F8]) { quickPath(g->loadPath, sizeof g->loadPath); g->wantLoad = 1; }
	in->hit[KEY_F5] = in->hit[KEY_F8] = 0;
	if (g->saying) {                                    /* the message line: Enter sends it (the cheats), Escape drops it */
		int k;
		for (k = 0; k < in->ntext; k++) { size_t n = strlen(g->say); if (n + 1 < sizeof g->say) { g->say[n] = in->text[k]; g->say[n + 1] = 0; } }
		if (in->hit[KEY_BACKSPACE] && g->say[0]) g->say[strlen(g->say) - 1] = 0;
		if (in->key[KEY_ESCAPE]) { g->saying = 0; in->key[KEY_ESCAPE] = 0; }
		else if (in->hit[KEY_RETURN]) { g->saying = 0; said(g); }
		in->ntyped = in->ntext = 0; memset(in->hit, 0, sizeof in->hit);
	} else if (in->hit[KEY_RETURN]) { in->hit[KEY_RETURN] = 0; g->saying = 1; g->say[0] = 0; in->ntyped = in->ntext = 0; }
	playKeys(g, in);
	autoBar(g);
	if (in->hit[KEY_F1]) { in->hit[KEY_F1] = 0; g->ui.bar.open = 0; g->pending = -1; g->placing = -1; uiHelpOpen(&g->ui, &g->world); return; }   /* F1: the help (WW.EXE) */
	if (g->victory.state == GAME_ON && g->sim.tick % SIM_HZ == 0) victoryStep(&g->victory, &g->sim, PLAYER);
	if (g->victory.state != GAME_ON && g->sim.tick - g->victory.endTick >= END_DELAY) { endScreen(g, g->victory.state); return; }
	if (g->sim.news[PLAYER] > 0) {                     /* "<discovery> Researched": RES.000 674 + 18 x race + discovery */
		uiMessageString(&g->ui, 674 + 18 * g->ui.race + g->sim.news[PLAYER] - 1);
		g->sim.news[PLAYER] = 0;
	} else if (g->sim.news[PLAYER] < 0) { uiMessageString(&g->ui, 992); g->sim.news[PLAYER] = 0; }
	if (!g->dragging) {
		int sc = SCROLL * (g->opt.v[OPT_SCROLL] + 1) / 2;   /* Screen Scroll Speed: the default (1) 12 px a step */
		if (in->key[KEY_LEFT]  || (in->mouseIn && in->mx < EDGE)) dx -= sc;
		if (in->key[KEY_RIGHT] || (in->mouseIn && in->mx >= g->W - EDGE)) dx += sc;
		if (in->key[KEY_UP]    || (in->mouseIn && in->my < EDGE)) dy -= sc;
		if (in->key[KEY_DOWN]  || (in->mouseIn && in->my >= g->H - EDGE)) dy += sc;
		viewScroll(&g->view, &g->world, dx, dy);
	}
	{                                                   /* typed command letters */
		int k, u = firstSelected(g);
		for (k = 0; k < in->ntyped && u >= 0 && g->two; k++) {
			int cmd = ui2CommandKey(&g->ui2, &g->sim, u, in->typed[k]);
			if (cmd >= 0) command2(g, cmd);
		}
		for (k = 0; k < in->ntyped && u >= 0 && !g->two; k++) {
			int cmd = uiCommandKey(&g->ui, &g->sim, u, in->typed[k]);
			if (cmd < 0 && in->typed[k] == 's') cmd = CMD_STOP;
			if (cmd >= 0) command(g, cmd);
		}
		in->ntyped = 0;
	}
	if ((pressed & 1) && g->two && g->ui2.bar.open) {  /* War Wind II's bar: the same */
		int cmd = ui2BarAt(&g->ui2, in->pmx, in->pmy);
		if (cmd >= 0) { fx(g, 145); command2(g, cmd); pressed &= ~1u; }
		else g->ui2.bar.open = 0;
	}
	if ((pressed & 1) && g->two) {                     /* and a button of its panel */
		int px, py;
		const Ui2Button *b = panelPoint2(g, in->pmx, in->pmy, &px, &py) ? ui2ButtonAt(&g->ui2, px, py) : NULL;
		if (b) { fx(g, 145); g->placing = -1; button2(g, b); pressed &= ~1u; }
	}
	if ((pressed & 1) && g->ui.bar.open) {             /* a click on the bar, or anywhere: it closes */
		int cmd = uiBarAt(&g->ui, in->pmx, in->pmy);
		if (cmd >= 0) { fx(g, 145); command(g, cmd); pressed &= ~1u; }   /* a button's click (WW.EXE 0x41ebcf) */
		else g->ui.bar.open = 0;
	}
	if ((pressed & 1) && g->placing >= 0 && inView(g, in->pmx, in->pmy)) {
		int sx, sy;
		if (placeAt(g, in->pmx, in->pmy, &sx, &sy) &&
		    (g->placing >= PLACE_VEHICLE ? unitOrder(g, UNIT_VEHICLE, g->builder, g->placing - PLACE_VEHICLE, sx, sy, 0, REP_NONE) :
		     g->placing >= PLACE_PIECE ? unitOrder(g, UNIT_LAY, g->builder, g->placing - PLACE_PIECE, sx, sy, 0, REP_NONE) : unitOrder(g, UNIT_BUILD, g->builder, g->placing, sx, sy, 0, REP_NONE)) == 0) {
			g->placing = -1; g->ui.hint = -1; g->hint2 = -1; if (g->two) g->ui2.build = g->ui2.spells = -1;
		}
		pressed &= ~1u;
	}
	if ((pressed & 2) && g->placing >= 0) { g->placing = -1; g->ui.hint = -1; g->hint2 = -1; pressed &= ~2u; }
	if ((pressed & 1) && g->two && g->pending >= PEND2_LAY + LAY2_ROAD && g->pending <= PEND2_LAY + LAY2_FENCE && inView(g, in->pmx, in->pmy)) {
		g->lining = 1; pressed &= ~1u;                    /* a line: from this square to the one the button comes up on (0x42d1a0) */
		g->lx0 = (g->view.x + in->pmx - g->view.screen.x0) / WORLD_SQ; g->ly0 = (g->view.y + in->pmy - g->view.screen.y0) / WORLD_SQ;
	}
	if ((pressed & 1) && g->pending >= 0) { pendingAt(g, in->pmx, in->pmy); pressed &= ~1u; }
	if ((pressed & 1) && g->wayBar) { wayBarAt(g, in->pmx, in->pmy); pressed &= ~1u; }
	if ((pressed & 3) && in->pmx - ox >= 531 && in->pmx - ox < 591 && in->pmy >= 27 && in->pmy < 101) {   /* the leader's portrait (help): right centres on the leader, left on the last fight */
		int x = -1, y = -1;
		if (pressed & 2) leaderSquare(g, &x, &y);
		if (pressed & 1) { x = g->battleX; y = g->battleY; }
		if (x >= 0) centreView(g, x * WORLD_SQ + WORLD_SQ / 2, y * WORLD_SQ + WORLD_SQ / 2);
		pressed &= ~3u;
	}
	if ((pressed & 2) && g->two) {                     /* War Wind II: the right button puts the bar and the build list away */
		if (g->ui2.bar.open && ui2BarAt(&g->ui2, in->pmx, in->pmy) < 0) g->ui2.bar.open = 0;
		if ((g->ui2.build >= 0 || g->ui2.spells >= 0) && g->pending < 0) { g->ui2.build = g->ui2.spells = -1; pressed &= ~2u; }
	}
	if (pressed & 2) { g->ui.bar.open = 0; if (g->pending >= 0) { g->pending = -1; g->ui.hint = -1; g->hint2 = -1; pressed &= ~2u; } if (g->wayBar) { g->wayBar = 0; g->nway = 0; pressed &= ~2u; } }
	if (pressed & 1) {
		int mx, my;
		if (minimapToMap(&g->minimap, &g->world, in->pmx - ox, in->pmy, &mx, &my)) g->mapDrag = 1;
		else if (inView(g, in->pmx, in->pmy)) { g->dragging = 1; g->dx0 = in->pmx; g->dy0 = in->pmy; }
	}
	if (g->mapDrag) {
		int mx, my, x = (in->buttons & 1 ? in->mx : in->rmx) - ox, y = in->buttons & 1 ? in->my : in->rmy;
		if (x < g->minimap.area.x0) x = g->minimap.area.x0;
		if (y < g->minimap.area.y0) y = g->minimap.area.y0;
		if (x >= g->minimap.area.x1) x = g->minimap.area.x1 - 1;
		if (y >= g->minimap.area.y1) y = g->minimap.area.y1 - 1;
		if (minimapToMap(&g->minimap, &g->world, x, y, &mx, &my)) centreView(g, mx, my);
		if (!(in->buttons & 1)) g->mapDrag = 0;
	}
	if (g->lining && (g->pending < PEND2_LAY || g->pending > PEND2_LAY + LAY2_FENCE)) g->lining = 0;
	if ((released & 1) && g->lining) {
		int ex, ey;
		lineEnd(g, in->rmx, in->rmy, &ex, &ey);
		g->lining = 0; answerSound(g);
		{ Order o; orderStart(g, &o, ORD_UNIT, -1); o.a[0] = UNIT_LAYLINE2; o.a[1] = g->builder; o.a[2] = g->pending - PEND2_LAY; o.a[3] = g->lx0; o.a[4] = g->ly0; o.a[5] = ex; o.a[6] = ey; give(g, &o, REP_2); }
		g->pending = -1; g->ui.hint = -1; g->hint2 = -1;
	}
	if ((released & 1) && g->dragging) {
		int x = in->rmx < g->view.screen.x1 ? in->rmx : g->view.screen.x1 - 1;
		int y = in->rmy < g->view.screen.y1 ? in->rmy : g->view.screen.y1 - 1;
		if (x < g->view.screen.x0) x = g->view.screen.x0;
		if (y < g->view.screen.y0) y = g->view.screen.y0;
		g->dragging = 0; selectAt(g, g->dx0, g->dy0, x, y, in->key[KEY_SHIFT]);
	}
	g->ctrl = in->key[KEY_CTRL]; g->alt = in->key[KEY_ALT]; g->space = in->key[KEY_SPACE];
	{	/* the unit's numbers while the right button is held on its picture, with one own unit selected; the two lists while their key or button is held (WW.EXE) */
		int i, n = 0, own = 0;
		Rect a = UI_INFO_SPOT, b = UI_INN_BUTTON, c = UI_PROJECTS_BUTTON;
		for (i = 0; i < g->sim.nUnit; i++) if (g->sim.unit[i].selected) { n++; own += g->sim.unit[i].owner == PLAYER; }
		int sx = in->mx - ox;                         /* the mouse as the sidebar has it */
		g->ui.info = (in->buttons & 2) && n == 1 && own == 1 && sx >= a.x0 && sx < a.x1 && in->my >= a.y0 && in->my < a.y1;
		g->ui.list = in->key[KEY_LBRACKET] || ((in->buttons & 1) && sx >= b.x0 && sx < b.x1 && in->my >= b.y0 && in->my < b.y1) ? 1 :
		             in->key[KEY_RBRACKET] || ((in->buttons & 1) && sx >= c.x0 && sx < c.x1 && in->my >= c.y0 && in->my < c.y1) ? 2 : 0;
	}
	if (pressed & 2) orderAt(g, in->pmx, in->pmy);
	{
		/* Game Speed (WW.EXE divides its delays by setting + 1; we measured at the default, 4):
		 * setting + 1 quarter-steps a frame, so 7.5 to 45 simulation steps a second */
		if (g->net.role == NET_OFF) runSteps(g);
	}
	if (g->ui.msgTicks) g->ui.msgTicks--;
	if (in->key[KEY_ESCAPE] && (g->ui.bar.open || g->pending >= 0 || g->placing >= 0 || (g->two && (g->ui2.bar.open || g->ui2.build >= 0 || g->ui2.spells >= 0)))) {   /* Escape cancels first */
		g->ui.bar.open = 0; g->pending = -1; g->placing = -1; g->ui.hint = -1; in->key[KEY_ESCAPE] = 0;
		g->hint2 = -1; if (g->two) { g->ui2.bar.open = 0; g->ui2.build = g->ui2.spells = -1; }
	}
	if (in->key[KEY_ESCAPE]) { in->key[KEY_ESCAPE] = 0; g->gmenu = 1; g->gask = 0; }   /* the game menu */
	if (in->quit) g->quit = g->exitAll = 1;
}

/* A spark-set frame centred on map point (x, y): frames of one set share frame 0's centre. */
static int sceneOn;                    /* this frame's map picture goes through scene.h (not with RTSIGH_PLAIN, or without memory) */

/* What only a unit's owner sees on it (a player's screenshots of the original, 2026-12-23):
 * - its stealth level as four corners round it: Masked red, Disguised yellow, Hidden cyan,
 *   Invisible white. Each is a triangle of 6 pixels a side with a black edge; the yellow one's
 *   pixels and the 30-pixel box were measured on a Rogue in the running game, the other colours'
 *   shades are ours.
 * - on a specialist (the advanced worker, scout, warrior and mage) its race's blue sign, RES.001
 *   271 frame = race, placed by the frame's own offset like the unit's picture. */
/* Stealth corners: each of one's own units of the four races has its level's under it (view.h).
 * Red, yellow, cyan, white for levels 1-4: yellow's three shades are the original's (a Disguised
 * Rogue, seen); the others' are ours, made alike. */
static void setCorners(Game *g)
{
	static const uint8_t rgb[4][4][3] = {
		{ { 216, 0, 0 }, { 248, 60, 60 }, { 160, 0, 0 }, { 0, 0, 0 } },          /* edge, inside, shade, dark */
		{ { 236, 204, 0 }, { 232, 248, 0 }, { 240, 156, 0 }, { 0, 0, 0 } },
		{ { 0, 204, 236 }, { 0, 248, 248 }, { 0, 156, 240 }, { 0, 0, 0 } },
		{ { 216, 216, 216 }, { 248, 248, 248 }, { 160, 160, 160 }, { 0, 0, 0 } } };
	static uint32_t madeFor;
	uint32_t h = 1;
	int i, l, k;
	for (i = 0; i < 768; i++) h = h * 31 + g->world.palette[i];   /* the palette is another from map to map */
	if (madeFor != h) {
		uint8_t col[4][4];
		for (l = 0; l < 4; l++)
			for (k = 0; k < 4; k++) {
				col[l][k] = nearestColour(g->world.palette, rgb[l][k][0], rgb[l][k][1], rgb[l][k][2]);
				if (!col[l][k]) col[l][k] = g->fog.black ? g->fog.black : 1;   /* 0 lets the ground through */
			}
		viewCornerColours(col);
		madeFor = h;
	}
	for (i = 0; i < g->sim.nUnit; i++) {
		const Unit *u = &g->sim.unit[i];
		if (u->thing < 0 || u->thing >= g->world.nThing) continue;
		g->world.thing[u->thing].corner = !g->two && u->owner == PLAYER && u->state == UNIT_ALIVE && u->type >= 12 && u->type < 52 ? (uint8_t)simStealth(&g->sim, u) : 0;
	}
}

static void drawSpark(Game *g, Surface *s, unsigned entry, int frame, int x, int y)
{
	const D3gr *set = worldSet(&g->world, 0, entry);
	const D3grFrame *f0, *f;
	if (!set || frame >= set->count) return;
	f0 = &set->frame[0]; f = &set->frame[frame];
	x = g->view.screen.x0 - g->view.x + x + f->x - (f0->x + f0->w / 2); y = g->view.screen.y0 - g->view.y + y + f->y - (f0->y + f0->h / 2);
	if (sceneOn) sceneAdd(&g->view, f, x, y, 0, 0);
	else viewBlit(&g->view, s, f, x, y, 0, 0);
}

/* A larger play screen: the interface's two parts from the panel to their places. The sidebar
 * goes to the right edge; under it, down to the bottom bar, its lowest box (empty) again and
 * again. The bottom bar's two ends go to the corners, with a plain stretch of it repeated
 * between them. Which rows and columns repeat is our choice. */
#define SIDE_TILE_Y 396                /* the sidebar's lowest box starts here */
#define BAR_L 60                       /* the bottom bar's left end, with its orb */
#define BAR_R 180                      /* and its right end, under the sidebar */
/* War Wind II's: the top bar's 488 columns stay left and the panel goes to the right edge, the
 * bottom bar's ends go to its corners; between them a plain stretch of each bar again and again.
 * The left strip repeats downwards, and under the panel its empty middle box does. Which
 * stretches repeat is our choice. */
#define TOP2_PLAIN 141                 /* the top bar between its first two counters: 64 plain columns */
#define TOP2_PLAIN_W 64
#define SIDE2_PLAIN 100                /* the panel's middle box, inside its edges: 210 rows */
#define SIDE2_PLAIN_H 210
/* A stretch of a bar filled with its plain part over and over: copies, not a remainder a pixel
 * (a division is 20 cycles on the 68080, and a wide screen's bars took 15 ms a frame that way). */
static void tileRow(uint8_t *dst, const uint8_t *plain, int period, int n)
{
	while (n > 0) { int k = n < period ? n : period; memcpy(dst, plain, (size_t)k); dst += k; n -= k; }
}

static void chrome2ToScreen(const Game *g, Surface *s)
{
	const Surface *p = &g->panel, *c = &g->chrome;
	int vx = SCREEN_W - SIDE2_W, vy = SCREEN_H - BAR2_H, W = g->W, H = g->H, y;
	for (y = 0; y < H; y++) {
		uint8_t *dst = s->px + y * s->pitch;
		if (y < TOP2_H) {                               /* the top bar */
			memcpy(dst, p->px + y * p->pitch, (size_t)vx);
			tileRow(dst + vx, c->px + y * c->pitch + TOP2_PLAIN, TOP2_PLAIN_W, W - SIDE2_W - vx);
		} else if (y >= H - BAR2_H) {                   /* the bottom bar */
			const uint8_t *row = p->px + (vy + y - (H - BAR2_H)) * p->pitch, *plain = c->px + (vy + y - (H - BAR2_H)) * c->pitch;
			memcpy(dst, row, (size_t)vx);
			tileRow(dst + vx, plain + LEFT2_W, vx - LEFT2_W, W - SIDE2_W - vx);
			memcpy(dst + W - SIDE2_W, row + vx, SIDE2_W);
			continue;
		} else {                                        /* the left strip */
			int sy = y < vy ? y : TOP2_H + (y - vy) % (vy - TOP2_H);
			memcpy(dst, (y < vy ? p : c)->px + sy * p->pitch, LEFT2_W);
		}
		if (y < vy) memcpy(dst + W - SIDE2_W, p->px + y * p->pitch + vx, SIDE2_W);   /* the panel */
		else memcpy(dst + W - SIDE2_W, c->px + (SIDE2_PLAIN + (y - vy) % SIDE2_PLAIN_H) * c->pitch + vx, SIDE2_W);
	}
}

static void chromeToScreen(const Game *g, Surface *s)
{
	int vw = g->W - SIDE_W, vh = g->H - BAR_H, y;
	const Surface *p = &g->panel, *c = &g->chrome;
	if (g->two) { chrome2ToScreen(g, s); return; }
	for (y = 0; y < vh; y++) {
		const Surface *src = y < UI_VIEW_H ? p : c;
		int sy = y < UI_VIEW_H ? y : SIDE_TILE_Y + (y - UI_VIEW_H) % (UI_VIEW_H - SIDE_TILE_Y);
		memcpy(s->px + y * s->pitch + vw, src->px + sy * src->pitch + UI_VIEW_W, SIDE_W);
	}
	for (y = 0; y < BAR_H; y++) {
		uint8_t *dst = s->px + (vh + y) * s->pitch;
		const uint8_t *row = p->px + (UI_VIEW_H + y) * p->pitch, *plain = c->px + (UI_VIEW_H + y) * c->pitch;
		memcpy(dst, row, BAR_L);
		tileRow(dst + BAR_L, plain + BAR_L, SCREEN_W - BAR_R - BAR_L, g->W - BAR_R - BAR_L);
		memcpy(dst + g->W - BAR_R, row + SCREEN_W - BAR_R, BAR_R);
	}
}

static unsigned long botPlayFrames; static uint32_t botPlayStart;   /* frames of play run by the bot, and when the first began */
static const char *const lapName[] = { "the game's step", "ground and things", "fog", "the side panel", "the rest of the picture", "the bot's part", "sorting and what the fog needs", "the minimap", "lists and the larger screen's panels", "sight (in the step)" };
#define LAPS 10
static uint32_t lapMs[LAPS], lapAt; static int lapOn;        /* RTSIGH_TIME: where a frame's time goes */
static void lap(int k) { if (lapOn) { uint32_t t = platMillis(); lapMs[k] += t - lapAt; lapAt = t; } }

/* Draws the frame and returns the surface it is on: `page` (640 x 480) for the full-screen pages
 * and for play at the original's size, the larger one for play on a larger screen. */
static Surface *draw(Game *g, Surface *page, const Input *in)
{
	int i;
	Surface *s = page, *panel = page;
	if (g->briefing && g->hallState >= 0) { uiHallDraw(&g->ui, &g->world, &g->sim, s, &g->hall, g->hallState, g->ck + 1, g->crace >= 0 && g->crace < 4 && g->ck < 7 ? g->hall.limit[g->crace][g->ck] : 0, in ? in->mx : -1, in ? in->my : -1, in && (in->buttons & 1)); return s; }
	if (g->briefing) {
		uiBriefingDraw(&g->ui, &g->world, s, in && !g->askUnits ? in->mx : -1, in ? in->my : -1, in && (in->buttons & 1));
		if (g->askUnits) uiUnitsAskDraw(&g->ui, &g->world, s, in ? in->mx : -1, in ? in->my : -1);
		return s;
	}
	if (g->ui.helpOn) { uiHelpDraw(&g->ui, &g->world, s, in ? in->mx : -1, in ? in->my : -1, in && (in->buttons & 1)); return s; }
	if (g->ended && !g->two) { uiEndDraw(&g->ui, &g->world, s, g->ended == GAME_WON, g->endStat); return s; }
	if (g->ended && g->two && !g->ask2) { ui2EndDraw(&g->ui2, &g->world, s, g->ended == GAME_WON, g->endStat); return s; }   /* War Wind II: its end picture; the question some maps end in comes over the map */
	if (g->big.px) {
		s = &g->big; panel = &g->panel;
		Rect all = playRect(g);
		if (g->view.screen.x1 < all.x1 || g->view.screen.y1 < all.y1) gfxFill(s, all, g->fog.black);   /* a map smaller than the view: black beside it */
	}
	{
		static int plain = -1;                              /* RTSIGH_PLAIN: every picture drawn whole, to compare with */
		if (plain < 0) plain = getenv("RTSIGH_PLAIN") != NULL;
		setCorners(g);
		swapGhosts(g, 1);
		worldSortDepth(&g->world);
		sceneOn = !plain && sceneBegin(&g->view, &g->world, &g->fog, s);
		if (!sceneOn) fogPrepare(&g->fog, &g->view, &g->world, s);
		lap(6);
		if (sceneOn) sceneThings(&g->view, &g->world);
		else viewDraw(&g->view, &g->world, s);
		swapGhosts(g, 0);
		for (i = 0; i < SIM_MAXPUFFS; i++)
			if (g->sim.puff[i].age) drawSpark(g, s, g->sim.puff[i].sprite, simPuffFrame(&g->sim.puff[i]), g->sim.puff[i].x, g->sim.puff[i].y);
		for (i = 0; i < SIM_MAXSHOTS; i++)
			if (g->sim.shot[i].to) drawSpark(g, s, g->sim.shot[i].sprite, 0, g->sim.shot[i].x >> 8, g->sim.shot[i].y >> 8);
		lap(1);
		if (sceneOn) sceneEnd(&g->view, &g->world, &g->fog, s);
		else fogDraw(&g->fog, &g->view, s);
		lap(2);
	}
	for (i = 0; i < g->nway; i++) {                     /* way points set so far: a small box on each square (ours: the original's marks not seen) */
		int x = g->view.screen.x0 - g->view.x + g->way[i][0] * WORLD_SQ + WORLD_SQ / 2, y = g->view.screen.y0 - g->view.y + g->way[i][1] * WORLD_SQ + WORLD_SQ / 2;
		gfxRect(s, g->view.screen, x - 3 - i, y - 3 - i, x + 3 + i, y + 3 + i, g->selColour);
	}
	{                                                   /* the sidebar shows the first selected unit */
		int sel = -1;
		for (i = 0; i < g->sim.nUnit && sel < 0; i++) if (g->sim.unit[i].selected) sel = i;
		if (g->two) ui2Draw(&g->ui2, &g->world, &g->sim, sel, sel < 0 ? g->selB : -1, panel);
		else uiDraw(&g->ui, &g->world, &g->sim, sel, sel < 0 ? g->selB : -1, g->sim.resources[PLAYER], panel);
	}
	lap(3);
	minimapDraw(&g->minimap, &g->world, &g->sim, &g->fog, &g->view, panel);
	lap(7);
	if (!g->two) uiListDraw(&g->ui, &g->world, &g->sim, panel);
	if (panel != s) chromeToScreen(g, s);
	lap(8);
	if (g->selB >= 0) {                                 /* the selected building: a box round its picture (seen) */
		Rect r = viewThingRect(&g->view, &g->world, g->selB);
		gfxRect(s, g->view.screen, r.x0, r.y0, r.x1 - 1, r.y1 - 1, g->selColour);
	}
	for (i = 0; i < g->sim.nUnit; i++) {
		const Unit *u = &g->sim.unit[i];
		Rect r;
		int bars = g->opt.v[OPT_HEALTH] && u->state == UNIT_ALIVE && (u->owner == PLAYER || fogSees(&g->fog, u->sx, u->sy));   /* Enemy Health Bars: every unit in sight (WW.EXE) */
		if (!g->two && u->owner == PLAYER && u->state == UNIT_ALIVE && !g->world.thing[u->thing].hidden && u->type >= 12 && u->type < 52) {
			const Thing *t = &g->world.thing[u->thing];
			int grp = g->sim.stats[u->type].group;
			if (grp == 3 || grp == 6 || grp == 8 || grp == 10) {
				const D3gr *set = worldSet(&g->world, 0, 271);
				int race = (u->type - 12) / 10;
				if (set && race < set->count) {
					const D3grFrame *f = &set->frame[race];
					viewBlit(&g->view, s, f, g->view.screen.x0 - g->view.x + t->x + t->ox + f->x - WORLD_ANCHOR_X, g->view.screen.y0 - g->view.y + t->y + t->oy + f->y - WORLD_ANCHOR_Y, 0, 0);
				}
			}
		}
		if (!g->two && u->state == UNIT_ALIVE && !g->world.thing[u->thing].hidden && (u->ring || (u->type == 5 && g->sim.stats[5].group == 11))) {
			/* the Ionic Brakus's ring, on it and on each engine it slows or holds (WW.EXE 0x420a7b, 0x420cd4: RES.001 273, a frame every two game steps) */
			const Thing *t = &g->world.thing[u->thing];
			const D3gr *set = worldSet(&g->world, 0, 273);
			if (set && set->count) {
				const D3grFrame *f = &set->frame[(g->sim.tick * 8 / 15 % 8 / 2) % (unsigned)set->count];
				viewBlit(&g->view, s, f, g->view.screen.x0 - g->view.x + t->x + t->ox + f->x - WORLD_ANCHOR_X, g->view.screen.y0 - g->view.y + t->y + t->oy + f->y - WORLD_ANCHOR_Y, 0, 0);
			}
		}
		if ((!u->selected && !bars) || g->world.thing[u->thing].hidden) continue;
		r = viewThingRect(&g->view, &g->world, u->thing);
		if (u->selected) gfxRect(s, g->view.screen, r.x0 - 2, r.y0 - 2, r.x1 + 1, r.y1 + 1, g->selColour);
		{                                               /* health under the box, as the original */
			int w = r.x1 - r.x0 + 3, full = g->sim.stats[u->type].hp ? g->sim.stats[u->type].hp : 1;
			int fill = w * u->hp / full;
			Rect bar = { r.x0 - 2, r.y1 + 3, r.x0 - 2 + w, r.y1 + 6 };
			Rect lit = bar; lit.x1 = bar.x0 + fill;
			bar.x0 = lit.x1;
			gfxFillClip(s, g->view.screen, lit, g->selColour);
			gfxFillClip(s, g->view.screen, bar, g->fog.black);
		}
	}
	if (in && g->placing >= 0 && inView(g, in->mx, in->my)) {   /* the outline */
		int sx, sy, ok = placeAt(g, in->mx, in->my, &sx, &sy), bw = 1, bh = 1;
		int x0 = g->view.screen.x0 - g->view.x + sx * WORLD_SQ, y0 = g->view.screen.y0 - g->view.y + sy * WORLD_SQ;
		if (g->placing < PLACE_PIECE) { bw = g->sim.bstats[g->placing].w; bh = g->sim.bstats[g->placing].h; }
		else if (g->placing == PLACE_PIECE + PIECE_BRIDGE) bw = bh = 2;
		else if (g->placing >= PLACE_VEHICLE && g->placing <= PLACE_VEHICLE + 2) bw = bh = 2;   /* a Truck, Barge or Cruiser: the original's box of 48 (seen for the Truck) */
		gfxRect(s, g->view.screen, x0, y0, x0 + bw * WORLD_SQ, y0 + bh * WORLD_SQ, ok ? g->okColour : g->badColour);
	}
	if (in && g->two && g->pending >= PEND2_MAKE && inView(g, in->mx, in->my)) {   /* a machine's place: one square or four, in the colour that says whether it may stand there (0x46e0d5) */
		int type = g->pending - PEND2_MAKE, kind = simMakeKind2(&g->sim, type), n = kind == MAKE2_BLOCK || kind == MAKE2_BOAT ? 2 : 1;
		int sx = (in->mx - g->view.screen.x0 + g->view.x) / WORLD_SQ, sy = (in->my - g->view.screen.y0 + g->view.y) / WORLD_SQ;
		int x0 = g->view.screen.x0 - g->view.x + sx * WORLD_SQ, y0 = g->view.screen.y0 - g->view.y + sy * WORLD_SQ;
		gfxRect(s, g->view.screen, x0, y0, x0 + n * WORLD_SQ, y0 + n * WORLD_SQ, simMakeRoom2(&g->sim, type, sx, sy) ? g->okColour : g->badColour);
	}
	if (g->two) {                                       /* War Wind II: one line of words, in the bottom bar */
		char line[64];
		/* on a larger screen the boxes over the map are drawn as on 640 x 480, in its middle
		 * (`mid`), and the bottom bar's line where the bar now is (`low`) */
		int cx = (s->w - SCREEN_W) / 2, cy = (s->h - SCREEN_H) / 2, mmx = in ? in->mx - cx : -1, mmy = in ? in->my - cy : -1, k;
		Surface mid = *s, low = *s;
		mid.w = SCREEN_W; mid.h = SCREEN_H; mid.px = s->px + cy * s->pitch + cx;
		low.w = SCREEN_W; low.h = SCREEN_H; low.px = s->px + (s->h - SCREEN_H) * s->pitch;
		if (g->note2 && g->note2 <= g->sim.nUnit && g->sim.unit[g->note2 - 1].note) ui2Note(&g->ui2, &g->world, &mid, g->world.note[g->sim.unit[g->note2 - 1].note - 1]);
		if (g->ask2) { ui2Ask(&g->ui2, &g->world, &mid, g->ask2 - 1, g->askAt); for (k = 0; k < 2; k++) shiftRect(&g->askAt[k], cx, cy); }
		if (g->shop2) { uint8_t kd[SIM_SHOP2]; uint16_t pr[SIM_SHOP2]; int n = simShop2(&g->sim, g->shop2 - 1, kd, pr); if (n) { ui2Shop(&g->ui2, &g->world, &mid, kd, n, mmx, mmy, g->shopAt); for (k = 0; k <= n; k++) shiftRect(&g->shopAt[k], cx, cy); } else g->shop2 = 0; }
		if (g->carryUp) { ui2Heroes(&g->ui2, &g->world, &g->sim, page, &g->hall, &g->heroes, in ? in->mx : -1, in ? in->my : -1); return page; }   /* a whole screen of its own */
		if (g->brief2) { g->briefLines2 = ui2Brief(&g->ui2, &g->world, &mid, g->level2, mmx, mmy, g->briefAt); for (k = 0; k < 2; k++) shiftRect(&g->briefAt[k], cx, cy); }
		if (g->ended) { char words[120]; ui2Line(&g->ui2, &g->world, &low, ui2Text(&g->ui2, g->ended == GAME_WON ? 1017u : 1018u, words, sizeof words)); }   /* the game's "Victory" and "Defeat" */
		else if (g->saying) { snprintf(line, sizeof line, "%s_", g->say); ui2Line(&g->ui2, &g->world, &low, line); }
		else if (g->paused) ui2Line(&g->ui2, &g->world, &low, "Paused");
		else if (g->ui.msgTicks) ui2Line(&g->ui2, &g->world, &low, g->ui.msg);
		else {                                          /* what the pointer is on, else the order that waits for its click */
			int h = -1, px, py;
			if (in && (h = ui2BarAt(&g->ui2, in->mx, in->my)) >= 0) h = ui2Hover(&g->ui2, in->mx, in->my);   /* the bar is on the map: the screen's own point */
			else if (in && panelPoint2(g, in->mx, in->my, &px, &py)) { const Ui2Button *b = ui2ButtonAt(&g->ui2, px, py); h = b ? b->hint : -1; }
			if (h < 0) h = g->hint2;
			if (h >= 0) { char words[120]; ui2Line(&g->ui2, &g->world, &low, ui2Text(&g->ui2, (unsigned)h, words, sizeof words)); }
		}
		ui2DrawBar(&g->ui2, &g->world, s, g->view.screen, in ? in->mx : -1, in ? in->my : -1);
	} else {
	/* A selected building's own line stays in the bottom bar while it is selected (seen in the original
	 * 2026-12-31, Confluence: a click on the Citadel showed "Citadel (Courthouse) 3000R. Typically the
	 * first building built. Resources kept here." until a unit was selected or a right click let go;
	 * pointing at a building shows nothing). The line is the Build row's, of the building's own race. */
	g->ui.selLine = g->selB >= 0 && g->world.thing[g->selB].kind == THING_BUILDING && g->world.thing[g->selB].type < 24
		? 2 + 75 * (g->world.thing[g->selB].type / 6) + CMD_BUILDING + g->world.thing[g->selB].type % 6 : -1;
	uiDrawBar(&g->ui, &g->world, s, in ? in->mx : -1, in ? in->my : -1);
	if (g->opt.v[OPT_AUTOBAR] && !g->saying) {         /* ours, with the command strip: the units that need room and the room the homes give */
		char h[32];
		snprintf(h, sizeof h, "Housing %d/%d", simPopulation(&g->sim, PLAYER), simHousing(&g->sim, PLAYER));
		if (g->ui.lineEnd < g->view.screen.x1 - 104) uiTextAt(&g->ui, &g->world, s, g->view.screen.x1 - 96, 460 + g->ui.oy, h);   /* not over a hint that reaches it */
	}
	if (g->paused) uiTextAt(&g->ui, &g->world, s, g->view.screen.x0 + 8, g->view.screen.y0 + 6, "Paused");
	if (g->saying) { char line[64]; snprintf(line, sizeof line, "%s_", g->say); uiLine(&g->ui, &g->world, s, line); }
	}
	if (g->gmenu || g->ui.opt.open) {                  /* the panels over the game, in its middle: drawn as on 640 x 480 */
		int cx = (s->w - SCREEN_W) / 2, cy = (s->h - SCREEN_H) / 2;
		Surface mid = *s; Input t;
		mid.w = SCREEN_W; mid.h = SCREEN_H; mid.px = s->px + cy * s->pitch + cx;
		if (in) { t = *in; shiftMouse(&t, -cx, -cy); }
		if (g->gmenu && g->two) ui2MenuDraw(&g->ui2, &g->world, &mid, g->gask, in ? t.mx : -1, in ? t.my : -1);
		else if (g->gmenu) uiGameMenuDraw(&g->ui, &g->world, &mid, g->gask, in ? t.mx : -1, in ? t.my : -1);
		if (g->ui.opt.open) optPanelDraw(&g->ui.opt, &mid, in ? &t : NULL);
	}
	if (in && g->lining) {                               /* the line so far, square by square */
		int ex, ey, x0, y0, x1, y1;
		lineEnd(g, in->mx, in->my, &ex, &ey);
		x0 = (g->lx0 < ex ? g->lx0 : ex) * WORLD_SQ - g->view.x + g->view.screen.x0; x1 = ((g->lx0 > ex ? g->lx0 : ex) + 1) * WORLD_SQ - g->view.x + g->view.screen.x0 - 1;
		y0 = (g->ly0 < ey ? g->ly0 : ey) * WORLD_SQ - g->view.y + g->view.screen.y0; y1 = ((g->ly0 > ey ? g->ly0 : ey) + 1) * WORLD_SQ - g->view.y + g->view.screen.y0 - 1;
		gfxRect(s, g->view.screen, x0, y0, x1, y1, g->dragColour);
	}
	if (in && g->dragging && (abs(in->mx - g->dx0) >= DRAG || abs(in->my - g->dy0) >= DRAG))
		gfxRect(s, g->view.screen, g->dx0 < in->mx ? g->dx0 : in->mx, g->dy0 < in->my ? g->dy0 : in->my,
		        g->dx0 > in->mx ? g->dx0 : in->mx, g->dy0 > in->my ? g->dy0 : in->my, g->dragColour);
	return s;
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

/* ---- bot mode (bot.h): one report line after each command ---- */

/* The editor's Save, play (editor.c's EDITOR_TRY): the map played, and the editor to come back to
 * when that game ends. MENU_TRY is the menus' answer for it, kept here (the menus never give it). */
#define MENU_TRY 100
static char tryPath[1024];
static int tryBack;

static Bot *bot;                       /* --bot: input from commands, a report after each */

static char botMovie[400];             /* the cinematics shown since the last report, for the bot */

/* Show the cinematics that wait. The bot only hears their names. */
static void moviesPlay(Game *g, Surface *screen, Input *in)
{
	int k, quit = 0;
	if (!bot) pointerShow(NULL, POINTER_NONE);           /* no pointer over a film */
	for (k = 0; k < g->nmovie && !quit; k++) {
		{ size_t l = strlen(botMovie); if (l + strlen(g->movie[k]) + 2 < sizeof botMovie) snprintf(botMovie + l, sizeof botMovie - l, "%s%s", l ? "," : "", g->movie[k]); }
		if (!bot) cinemaPlay(&g->cin, g->movie[k], g->snd, screen, g->opt.v[OPT_CINEMA], g->opt.v[OPT_SUBTITLES], &quit);
	}
	g->nmovie = 0;
	if (quit) { g->quit = g->exitAll = 1; in->quit = 1; }
	in->buttons = 0; in->pressed = in->released = 0; in->ntyped = in->ntext = 0;
	memset(in->key, 0, sizeof in->key); memset(in->hit, 0, sizeof in->hit);
}
static int botOwed;                    /* a report is due after the next frame drawn */
static const uint8_t *botPal;          /* the palette shown, for the bot's pictures */

static void setPalette(const uint8_t *pal) { botPal = pal; if (!bot) platPalette(pal); }

static void quoted(FILE *f, const char *s)
{
	fputc('"', f);
	for (; *s; s++) fputc(*s == '"' || *s == '\n' ? '\'' : *s, f);
	fputc('"', f);
}

static Audit botAudit;                      /* the rules checked as the bot plays (audit.h) */
static char botBad[512];                    /* the first one broken since the last report */
static Sound *botSnd;                       /* the quiet sound module: what it was asked to play since the last report */
static void botHeard(void)
{
	int i;
	if (!botSnd || !botSnd->nheard) return;
	printf(" snd=");
	for (i = 0; i < botSnd->nheard; i++) printf("%s%d", i ? "," : "", botSnd->heard[i]);
	botSnd->nheard = 0;
}

static void botReportEditor(const Editor *e)
{
	unsigned objects = 0;
	uint32_t pos = 0;
	if (e->open) while (levelNextObject(&e->lev, &pos)) objects++;
	printf("@S f=%lu scr=editor:%s maps=%d sel=%d tool=%d choice=%d brush=%d changed=%d view=%d,%d objects=%u kinds=%d owner=%u map=", bot->frame,
	       e->screen == ED_MAP ? "map" : e->screen == ED_PLAYERS ? "players" : "list",
	       e->nMaps, e->sel, e->tool, e->choice[e->tool], e->brush, e->changed, e->view.x, e->view.y, objects, e->nKinds, e->owner);
	quoted(stdout, e->open ? e->name : ""); printf(" save="); quoted(stdout, e->open ? e->savePath : "");
	printf(" line="); quoted(stdout, e->lineUntil > platMillis() ? e->line : "");
	if (bot->error[0]) { printf(" err="); quoted(stdout, bot->error); bot->error[0] = 0; }
	botHeard();
	printf("\n");
	fflush(stdout);
}

static void botReportMenu(const Menu *m)
{
	static const char *const scr[5] = { "main", "race", "scenarios", "setup", "net" };
	printf("@S f=%lu scr=menu:%s%s%s race=%d ", bot->frame, m->screen >= 0 && m->screen < 5 ? scr[m->screen] : "?", m->optOpen ? "+options" : "",
	       m->page == MENU_PAGE_IDEOLOGY ? "+ideology" : m->page == MENU_PAGE_CREDITS ? "+credits" : m->page == MENU_PAGE_TEAM ? "+team" : "", m->race);
	if (m->page) printf("page=%d,%d,%d ", m->pageTop, m->pageLines, m->creditY);
	if (m->screen == MENU_SETUP) { int p; printf("setup=%d:", m->me); for (p = 1; p <= 8; p++) printf("%d", m->who[p]); printf(":"); for (p = 1; p <= 8; p++) printf("%d", m->srace[p]); printf(":%s ", m->sc.tag); }
	if (m->net || m->screen == MENU_NET) { printf("lobby=%d netline=", m->net); quoted(stdout, m->netLine); printf(" netname="); quoted(stdout, m->netName); printf(" netaddr="); quoted(stdout, m->netAddr); printf(" "); }
	printf("leader=");
	quoted(stdout, m->leader); printf(" clan="); quoted(stdout, m->clan);
	printf(" editing=%d scen=%d pick=%d top=%d btn=", m->editing, m->nscen, m->scenPick, m->scenTop);
	{
		int b[32][5], n = menuButtons(m, b, 32), k;
		for (k = 0; k < n; k++) printf("%s%d:%d,%d,%d,%d", k ? ";" : "", b[k][0], b[k][1], b[k][2], b[k][3], b[k][4]);
	}
	if (botMovie[0]) { printf(" movie=%s", botMovie); botMovie[0] = 0; }
	if (bot->error[0]) { printf(" err="); quoted(stdout, bot->error); bot->error[0] = 0; }
	botHeard();
	printf("\n");
	fflush(stdout);
}

static void botReportGame(Game *g)
{
	const View *v = &g->view;
	int i, n, sel = 0, first = -1;
	const char *scr = g->hallState >= 0 ? (g->hallState ? "hall:choose" : "hall:add") : g->briefing ? (g->askUnits ? "briefing:ask" : "briefing") : g->carryUp ? "carry" : g->brief2 ? "briefing" : g->note2 ? "note" : g->shop2 ? "shop" : g->ask2 ? "ask" : g->ended ? (g->ended == GAME_WON ? "won" : "lost") :
	                  g->ui.helpOn ? "help" : g->gmenu ? "gamemenu" : g->ui.opt.open ? "options" : "play";
	for (i = 0; i < g->sim.nUnit; i++) if (g->sim.unit[i].selected) { sel++; if (first < 0) first = i; }
	printf("@S f=%lu scr=%s map=%s slot=%d me=%d tick=%u res=%ld inf=%ld view=%d,%d sel=%d", bot->frame, scr, g->map, g->slot, PLAYER, g->sim.tick,
	       g->mapOn ? (long)g->sim.resources[PLAYER] : 0L, g->mapOn ? (long)g->sim.influence[PLAYER] : 0L, v->x, v->y, sel);
	if (first >= 0) printf(" selu=%d:%d", first, g->sim.unit[first].type);
	if (g->selB >= 0) printf(" selb=%d:%d", g->selB, g->world.thing[g->selB].type);
	if (g->net.role) printf(" net=%s:%d granted=%u", g->net.state == NET_LOBBY ? "lobby" : g->net.state == NET_PLAYING ? "play" : "over", g->net.me, g->net.granted);
	if (g->playState) printf(" replay=%s", g->playState == 1 ? "on" : g->playState == 2 ? "same" : "differs");
	if (g->gmenu) printf(" ask=%d", g->gask);
	if (g->gmenu || g->ui.opt.open) {                    /* whose pictures the panel is drawn with: War Wind II's own (two), War Wind 1's (one), or something else */
		const OptPanel *p = &g->ui.opt;
		printf(" art=%s", !g->two ? "one" : g->gmenu ? (g->ui2.boxOk ? "two" : "plain") : p->tiles == &g->ui2.boxKit && p->kit == &g->ui2.optKit && p->font ? "two" : "other");
	}
	if (g->ui.opt.open) printf(" more=%d optw=%d opth=%d full=%d vsync=%d sfog=%d fog=%d aifix=%d aiown=%d even=%d", g->ui.opt.more, g->opt.v[OPT_WIDTH], g->opt.v[OPT_HEIGHT], g->opt.v[OPT_FULLSCREEN], g->opt.v[OPT_VSYNC], g->opt.v[OPT_SMOOTHFOG], g->fog.style, g->opt.v[OPT_AIFIX], g->opt.v[OPT_AIOWN], g->opt.v[OPT_EVENPIX]);
	if (g->two && g->mapOn) {                               /* War Wind II's computer players: player:kind:outings or not:on:steps done:outings:slips put right:buildings standing */
		const Ai2 *a = &g->ai.two; int p, k, nb;
		printf(" ai2=");
		for (p = 0, n = 0; p <= 8; p++) {
			if (a->kind[p] == 0xff) continue;
			for (k = 0, nb = 0; k < g->world.nThing; k++) nb += g->world.thing[k].owner == p && simStanding2(&g->sim, k);
			printf("%s%d:%d:%d:%d:%d:%d:%d:%d", n++ ? ";" : "", p, a->kind[p], a->attacks[p], p ? g->ai.on[p] : 1,
			       p ? a->hires[p] + a->trains[p] + a->builds[p] + a->greaters[p] + a->extends[p] : 0, p ? a->outings[p] : 0, a->fix, nb);
		}
	}
	if (g->carryUp) {                                       /* War Wind II's screen between maps: the leader and how many may lead; units in the pool and the one shown; slots used, in places, places the map takes;
	                                                          the stage, the question open, the page and its first line, the name being typed; where each part is; the leaders; the slots (type, place + 1); the places (slot) */
		const Hall *h = &g->hall; const Ui2Heroes *st = &g->heroes; int k, used = 0, chosen = 0;
		for (k = 0; k < HALL_SLOTS; k++) { used += h->used[k]; chosen += h->used[k] && h->chosen[k]; }
		printf(" choose=%d:%d:%d:%d:%d:%d:%d h2=%d:%d:%d:%d:%d name=", h->leadType, h->nLead, h->ncand, h->ncand > 0 ? h->cand[h->cur].type : -1, used, chosen, carryLimit(g),
		       st->stage, st->box, st->page, st->top[st->page], st->naming);
		quoted(stdout, h->ncand > 0 ? h->cand[h->cur].name : "");
		printf(" parts=");
		for (k = 0; k <= H2_MENU; k++) { Rect r = ui2HeroesPart(k); printf("%s%d:%d:%d", k ? ";" : "", k, (r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2); }
		printf(" leads=");
		for (k = 0; k < h->nLead && k < 4; k++) printf("%s%d", k ? ";" : "", h->leadChoice[k]);
		printf(" slots=");
		for (k = 0; k < HALL_SLOTS; k++) printf("%s%d:%d", k ? ";" : "", h->used[k] ? h->hero[k].type : -1, h->used[k] ? h->chosen[k] : 0);
	}
	if (g->brief2 && !g->carryUp)                           /* War Wind II's "Start Game?": the lines of words, then where Yes and No are clicked */
		printf(" words=%d yes=%d:%d no=%d:%d", g->briefLines2, (g->briefAt[0].x0 + g->briefAt[0].x1) / 2, (g->briefAt[0].y0 + g->briefAt[0].y1) / 2,
		       (g->briefAt[1].x0 + g->briefAt[1].x1) / 2, (g->briefAt[1].y0 + g->briefAt[1].y1) / 2);
	if (g->hallState >= 0) {                                /* the Hall: slots in use and chosen, the unit shown and its name (spaces as _) */
		int k, used = 0, chosen = 0;
		for (k = 0; k < HALL_SLOTS; k++) { used += g->hall.used[k]; chosen += g->hall.used[k] && g->hall.chosen[k]; }
		printf(" hall=%d:%d:%d told=%d", used, chosen, g->hall.ncand, g->hall.told);
		if (!g->hallState && g->hall.cur >= 0 && g->hall.cur < g->hall.ncand) {
			const char *c = g->hall.cand[g->hall.cur].name;
			printf(" hname=");
			for (; *c; c++) putchar(*c == ' ' ? '_' : *c);
		}
	}
	if (first >= 0 && simUnitName(&g->sim, &g->sim.unit[first])) {
		const char *c = simUnitName(&g->sim, &g->sim.unit[first]);
		printf(" selname=");
		for (; *c; c++) putchar(*c == ' ' ? '_' : *c);
	}
	if (g->paused) printf(" paused=1");
	if (g->ui.info) printf(" info=1");
	if (g->ui.list) printf(" list=%d", g->ui.list);
	if (g->nway) printf(" way=%d", g->nway);
	if (g->wayBar) printf(" waybar=1");
	printf(" plan=%d", g->sim.recruitPlan[PLAYER]);
	if (botMovie[0]) { printf(" movie=%s", botMovie); botMovie[0] = 0; }
	if (g->ui.helpOn) printf(" page=%d lines=%d links=%d", g->ui.helpPage, g->ui.helpLines, g->ui.nHelpLink);
	if (g->ui.bar.open) {
		printf(" bar=%d@%d,%d:", g->ui.bar.unit, g->ui.bar.x, g->ui.bar.y);
		for (i = 0; i < g->ui.bar.n; i++) printf("%s%d", i ? "," : "", g->ui.bar.cmd[i]);
		if (g->ui.bar.sub) {
			printf(" row=%d@%d,%d:", g->ui.bar.from, g->ui.bar.subx, g->ui.bar.suby);
			for (i = 0; i < g->ui.bar.nsub; i++) printf("%s%d", i ? "," : "", g->ui.bar.subcmd[i]);
		}
	}
	printf(" hint=%d placing=%d pending=%d msg=", g->ui.hint, g->placing, g->pending);
	quoted(stdout, g->ui.msgTicks > 0 ? g->ui.msg : "");
	if (g->two && g->mapOn) {                           /* War Wind II: the open bar's commands with the middle of each, and the panel's buttons: kind:value:crossed:x:y */
		printf(" bar=");
		for (i = 0; g->ui2.bar.open && i < g->ui2.bar.n; i++) printf("%s%d:%d:%d", i ? ";" : "", g->ui2.bar.cmd[i], g->ui2.bar.x + g->ui2.bar.step * 24 * i + 12, g->ui2.bar.y + 12);
		printf(" btn=");
		for (i = 0; i < g->ui2.nButton; i++) printf("%s%d:%d:%d:%d:%d", i ? ";" : "", g->ui2.button[i].kind, g->ui2.button[i].value, g->ui2.button[i].no != 0, g->ui2.button[i].x + 14 + (g->big.px ? g->W - SCREEN_W : 0),   /* where it is on the screen */ g->ui2.button[i].y + 14);
	}
	if (g->mapOn && g->two) {                           /* War Wind II's things to carry: how many lie about; the being of the player's with a free hand nearest to one, with that thing (unit:sx:sy:kind:sx:sy); who carries what (unit:kind,kind;...) */
		const World *w = &g->world; int lying = 0, bu = -1, bt = -1, bd = 0, k, n = 0;
		for (k = 0; k < w->nThing; k++) {
			if (w->thing[k].kind != THING_FEATURE || simItemKind2(&g->sim, k) < 0) continue;
			lying++;
			for (i = 0; i < g->sim.nUnit; i++) {
				const Unit *u = &g->sim.unit[i]; int dx = abs(u->sx - w->thing[k].x / WORLD_SQ), dy = abs(u->sy - w->thing[k].y / WORLD_SQ), d = dx > dy ? dx : dy;
				if (u->owner != PLAYER || u->state != UNIT_ALIVE || g->sim.stats[u->type].cls != 1 || u->type < 12 || !g->sim.stats[u->type].speed || simFreeSlots(&g->sim, u) < 1) continue;
				if (bu < 0 || d < bd) { bu = i; bt = k; bd = d; }
			}
		}
		{ int f = firstSelected(g); printf(" stance=%d", f >= 0 ? g->sim.unit[f].stance : -1); }
		printf(" but=%ld", (long)g->sim.butanium[PLAYER]);
		{ int f = firstSelected(g); const Unit *u = f >= 0 ? &g->sim.unit[f] : NULL;   /* the first selected unit: unit:life:sx:sy:armour:rage:frozen:free hands:bomb skill:construction:building */
		  if (u) printf(" first=%d:%d:%d:%d:%d:%d:%d:%d:%d:%d:%d", f, u->hp, u->sx, u->sy, simArmour2(&g->sim, u), u->rage, u->stunUntil > g->sim.tick, simFreeSlots(&g->sim, u), simSkill2(&g->sim, u, 1), simSkill2(&g->sim, u, 3), simSkill2(&g->sim, u, 2)); else printf(" first=-1"); }
		{ int q = 0;                                        /* mines and alarms: thing:type:owner:sx:sy:frame:life */
		  printf(" sets=");
		  for (i = 0; i < w->nThing && q < 24; i++) if (w->thing[i].kind == THING_WALL && w->thing[i].type >= WW2_TRIP && w->thing[i].type <= WW2_ALARM) printf("%s%d:%d:%d:%d:%d:%d:%d", q++ ? ";" : "", i, w->thing[i].type, w->thing[i].owner, w->thing[i].x / WORLD_SQ, w->thing[i].y / WORLD_SQ, w->thing[i].frame, g->sim.bhp[i]); }
		{ int q = 0, f = firstSelected(g);               /* walls, roads and bridges within 8 squares of the first selected unit: thing:kind:type:owner:sx:sy:frame:life (kind 4 a bridge, 5 a wall or road piece) */
		  printf(" pieces=");
		  for (i = w->nThing - 1; f >= 0 && i >= 0 && q < 120; i--) {   /* the newest first */
			const Thing *t = &w->thing[i];
			if (!(t->kind == THING_BRIDGE || (t->kind == THING_WALL && t->type >= WW2_BARRICADE && t->type <= WW2_ROAD_YAVAUN))) continue;
			if (abs(t->x / WORLD_SQ - g->sim.unit[f].sx) > 8 || abs(t->y / WORLD_SQ - g->sim.unit[f].sy) > 8) continue;
			printf("%s%d:%d:%d:%d:%d:%d:%d:%d", q++ ? ";" : "", i, t->kind, t->type, t->owner, t->x / WORLD_SQ, t->y / WORLD_SQ, t->frame, g->sim.bhp[i]);
		  } }
		{ int q = 0;                                      /* the player's casters: unit:type:mana:level:sx:sy, and the players' spell levels */
		  printf(" lvl=%d:%d cast=", g->sim.magic2[PLAYER][0], g->sim.magic2[PLAYER][1]);
		  for (i = 0; i < g->sim.nUnit && q < 40; i++) {
			const Unit *m = &g->sim.unit[i];
			if (m->state != UNIT_ALIVE || m->owner != PLAYER || !g->sim.stats[m->type].mana) continue;
			printf("%s%d:%d:%d:%d:%d:%d", q++ ? ";" : "", i, m->type, m->mana, simSpellLevel2(&g->sim, m), m->sx, m->sy);
		  }
		  printf(" fx=");                                  /* every unit with a spell on it: unit:owner:bits:life */
		  for (i = q = 0; i < g->sim.nUnit && q < 40; i++) {
			const Unit *m = &g->sim.unit[i];
			if (m->state == UNIT_ALIVE && m->fx2) printf("%s%d:%d:%d:%d", q++ ? ";" : "", i, m->owner, m->fx2, m->hp);
		  } }
		{ int q = 0, f = firstSelected(g);               /* the machines a builder makes within 8 squares of the first selected unit: unit:type:owner:sx:sy:life:held */
		  printf(" mach=");
		  for (i = 0; f >= 0 && i < g->sim.nUnit && q < 40; i++) {
			const Unit *m = &g->sim.unit[i];
			if (m->state != UNIT_ALIVE || simMakeKind2(&g->sim, m->type) < 0 || abs(m->sx - g->sim.unit[f].sx) > 8 || abs(m->sy - g->sim.unit[f].sy) > 8) continue;
			printf("%s%d:%d:%d:%d:%d:%d:%d", q++ ? ";" : "", i, m->type, m->owner, m->sx, m->sy, m->hp, m->stunUntil > g->sim.tick);
		  } }
		printf(" things=%d take=%d:%d:%d:%d:%d:%d carry=", lying, bu, bu < 0 ? -1 : g->sim.unit[bu].sx, bu < 0 ? -1 : g->sim.unit[bu].sy, bt < 0 ? -1 : simItemKind2(&g->sim, bt),
		       bt < 0 ? -1 : w->thing[bt].x / WORLD_SQ, bt < 0 ? -1 : w->thing[bt].y / WORLD_SQ);
		for (i = 0; i < g->sim.nUnit && n < 16; i++) {
			const Unit *u = &g->sim.unit[i];
			if (u->owner != PLAYER || u->state == UNIT_DEAD || !(u->item[0] | u->item[1] | u->item[2] | u->item[3])) continue;
			printf("%s%d:", n++ ? ";" : "", i);
			for (k = 0; k < SIM_SLOTS; k++) if (u->item[k]) printf("%d,", simItemKind2(&g->sim, u->item[k] - 1));
		}
	}
	if (g->mapOn && g->two && g->level2) {                    /* a War Wind II mission: the leader, and of those to rescue how many and the one nearest it */
		int l = simLeader2(&g->sim, PLAYER), held = 0, best = -1, bd = 0;
		for (i = 0; i < g->sim.nUnit; i++) {
			const Unit *u = &g->sim.unit[i]; int d;
			if (u->owner != 10 || u->state != UNIT_ALIVE) continue;
			d = l < 0 ? 0 : abs(u->sx - g->sim.unit[l].sx) + abs(u->sy - g->sim.unit[l].sy);
			held++; if (best < 0 || d < bd) { best = i; bd = d; }
		}
		printf(" level=%d winnable=%d lead=%d:%d:%d held=%d:%d:%d", g->level2, g->victory.playable2, l, l < 0 ? -1 : g->sim.unit[l].sx, l < 0 ? -1 : g->sim.unit[l].sy,
		       held, best < 0 ? -1 : g->sim.unit[best].sx, best < 0 ? -1 : g->sim.unit[best].sy);
		{                                                   /* the leader's type, trainings and what it carries (kinds); how many units the person has */
			int mine = 0, j;
			for (i = 0; i < g->sim.nUnit; i++) mine += g->sim.unit[i].owner == PLAYER && simAlive(&g->sim.unit[i]);
			printf(" mine=%d leadis=%d:%d:", mine, l < 0 ? -1 : g->sim.unit[l].type, l < 0 ? -1 : g->sim.unit[l].trained);
			for (j = 0; l >= 0 && j < SIM_SLOTS; j++) printf("%s%d", j ? "," : "", g->sim.unit[l].item[j] ? simItemKind2(&g->sim, g->sim.unit[l].item[j] - 1) : -1);
		}
		printf(" part=%d ev=%d ask=%d opt=%d:%d;%d:%d notes=", g->sim.phase2, g->sim.ev2, g->ask2 - 1, (g->askAt[0].x0 + g->askAt[0].x1) / 2, (g->askAt[0].y0 + g->askAt[0].y1) / 2,
		       (g->askAt[1].x0 + g->askAt[1].x1) / 2, (g->askAt[1].y0 + g->askAt[1].y1) / 2);   /* who has something to say: unit, square, owner, type */
		for (i = 0, n = 0; i < g->sim.nUnit; i++) {
			const Unit *u = &g->sim.unit[i];
			if (u->note && u->state == UNIT_ALIVE) printf("%s%d:%d:%d:%d:%d", n++ ? ";" : "", i, u->sx, u->sy, u->owner, u->type);
		}
		printf(" traders=");                                /* who sells: unit, square, owner, type */
		for (i = 0, n = 0; i < g->sim.nUnit; i++) {
			const Unit *u = &g->sim.unit[i];
			if (u->sells && u->state == UNIT_ALIVE) printf("%s%d:%d:%d:%d:%d", n++ ? ";" : "", i, u->sx, u->sy, u->owner, u->type);
		}
		printf(" shop=");                                   /* the list that is up: kind, price and the middle of its line; the last is "nothing" */
		if (g->shop2) {
			uint8_t kd[SIM_SHOP2]; uint16_t pr[SIM_SHOP2]; int k, m = simShop2(&g->sim, g->shop2 - 1, kd, pr);
			for (k = 0; k <= m; k++) printf("%s%d:%d:%d:%d", k ? ";" : "", k < m ? kd[k] : -1, k < m ? pr[k] : 0, (g->shopAt[k].x0 + g->shopAt[k].x1) / 2, (g->shopAt[k].y0 + g->shopAt[k].y1) / 2);
		}
	}
	if (g->mapOn && !g->briefing && g->hallState < 0) {        /* what is on the map view, in screen pixels (the middle of each) */
		int x0 = v->screen.x0 - v->x, y0 = v->screen.y0 - v->y;
		{                                                   /* every player's living units, the whole map: owner 0 to 10 */
			int cnt[11] = { 0 };
			for (i = 0; i < g->sim.nUnit; i++) if (g->sim.unit[i].state == UNIT_ALIVE && g->sim.unit[i].owner <= 10) cnt[g->sim.unit[i].owner]++;
			printf(" owners=");
			for (i = 0; i <= 10; i++) printf("%s%d", i ? "," : "", cnt[i]);
		}
		printf(" own=");
		for (i = 0, n = 0; i < g->sim.nUnit && n < 32; i++) {
			const Unit *u = &g->sim.unit[i];
			int x = x0 + (u->x >> 8) + WORLD_SQ / 2, y = y0 + (u->y >> 8) + WORLD_SQ / 2;
			if (u->owner != PLAYER || u->state != UNIT_ALIVE || x < v->screen.x0 || y < v->screen.y0 || x >= v->screen.x1 || y >= v->screen.y1) continue;
			printf("%s%d:%d:%d:%d:%d:%d", n++ ? ";" : "", i, u->type, x, y, u->job, u->hp);
		}
		printf(" foes=");
		for (i = 0, n = 0; i < g->sim.nUnit && n < 16; i++) {
			const Unit *u = &g->sim.unit[i];
			int x = x0 + (u->x >> 8) + WORLD_SQ / 2, y = y0 + (u->y >> 8) + WORLD_SQ / 2;
			if (u->owner == PLAYER || u->state != UNIT_ALIVE || g->world.thing[u->thing].hidden || x < v->screen.x0 || y < v->screen.y0 || x >= v->screen.x1 || y >= v->screen.y1) continue;
			printf("%s%d:%d:%d:%d:%d:%d", n++ ? ";" : "", i, u->type, u->owner, x, y, u->stance);
		}
		printf(" blds=");
		for (i = 0, n = 0; i < g->world.nThing && n < 16; i++) {
			const Thing *t = &g->world.thing[i];
			int x, y;
			if (t->kind != THING_BUILDING || t->type >= SIM_BUILDING_TYPES || t->hidden) continue;
			x = x0 + t->x + g->sim.bstats[t->type].w * WORLD_SQ / 2; y = y0 + t->y + g->sim.bstats[t->type].h * WORLD_SQ / 2;
			if (x < v->screen.x0 || y < v->screen.y0 || x >= v->screen.x1 || y >= v->screen.y1) continue;
			printf("%s%d:%d:%d:%d:%d:%d:%d", n++ ? ";" : "", i, t->type, t->owner, x, y, g->two ? simStanding2(&g->sim, i) : simFinished(&g->sim, i), g->sim.bhp[i]);
		}
	}
	if (bot->error[0]) { printf(" err="); quoted(stdout, bot->error); bot->error[0] = 0; }
	if (bot->census && g->mapOn) {                     /* everything of the player's: units i:type:sx:sy:job:hp:mana:flags (1 recruit, 2 inside, 4 aboard, 8 walking, 16 attacking, 32 flying, 64 casting or learning, 128 War Wind II: in the air, 256 taking off or landing), buildings thing:type:sx:sy:hp */
		int n, p;
		printf(" all=");
		for (i = 0, n = 0; i < g->sim.nUnit; i++) {
			const Unit *u = &g->sim.unit[i];
			if (u->owner != PLAYER || (u->state != UNIT_ALIVE && u->state != UNIT_ABOARD && u->state != UNIT_FLYING)) continue;
			printf("%s%d:%d:%d:%d:%d:%d:%d:%d", n++ ? ";" : "", i, u->type, u->sx, u->sy, u->job, u->hp, u->mana,
			       (u->recruit ? 1 : 0) | (u->in[2] ? 2 : 0) | (u->state == UNIT_ABOARD ? 4 : 0) | (u->npath ? 8 : 0) | (u->target || u->targetB ? 16 : 0) | (u->state == UNIT_FLYING ? 32 : 0) | (u->cast || u->job == JOB_LEARN ? 64 : 0) | (u->air ? 128 : 0) | (u->lift ? 256 : 0) | (simBurrowed2(&g->sim, i) ? 512 : 0) | (u->berserk ? 1024 : 0) | (simExploring2(&g->sim, i) ? 2048 : 0) | (u->wayN ? 4096 : 0) | (u->fx2 & FX2_EARTH ? 8192 : 0) | (u->fx2 & FX2_PATH ? 16384 : 0) | (u->fx2 & FX2_EYE ? 32768 : 0));
		}
		printf(" mine=");
		for (i = 0, n = 0; i < g->world.nThing; i++) {
			const Thing *t = &g->world.thing[i];
			if (t->kind != THING_BUILDING || t->owner != PLAYER || t->type >= SIM_BUILDING_TYPES) continue;
			printf("%s%d:%d:%d:%d:%d", n++ ? ";" : "", i, t->type, t->x / WORLD_SQ, t->y / WORLD_SQ, g->sim.bhp[i]);
		}
		printf(" disc=%x pop=", (unsigned)g->sim.discovered[PLAYER]);
		for (p = 1; p <= 8; p++) {
			for (i = 0, n = 0; i < g->sim.nUnit; i++) n += g->sim.unit[i].owner == p && g->sim.unit[i].state == UNIT_ALIVE;
			printf("%s%d", p > 1 ? "," : "", n);
		}
		printf(" size=%dx%d", g->world.gw, g->world.gh);
	}
	bot->census = 0;
	if (botBad[0]) { printf(" bad="); quoted(stdout, botBad); botBad[0] = 0; }
	botHeard();
	printf("\n");
	fflush(stdout);
}

static void botAfterFrame(Game *g, const Menu *m, const Surface *screen)
{
#ifdef RTSIGH_SHOT
	if (bot->shot[0]) { if (botPal && writeShot(bot->shot, screen, botPal)) fprintf(stderr, "rtsigh: cannot write %s\n", bot->shot); bot->shot[0] = 0; }
#else
	(void)screen;
#endif
	if (botSnd) soundTick(botSnd, 33);                 /* its clock: a frame */
	if (!botOwed) return;
	botOwed = 0;
	if (m) botReportMenu(m); else botReportGame(g);
}

/* Loads g->map and sets everything up for playing it; 0 on success. */
static int startMap(Game *g, char *err, int errlen)
{
	char exe[1024]; int i, found = 0, said = 0;
	Scenario sc;
	const char *dir = g->dir, *map = g->map;
	g->level2 = 0;
	g->note2 = 0; g->shop2 = 0; g->ask2 = 0; g->nextLevel2 = 0; g->carryUp = 0; g->brief2 = 0;
	g->ended = 0; g->next = 0; g->newPalette = 1; g->wonAll = 0; g->nway = 0; g->wayBar = 0; g->fogWas = g->fogMode != FOG_OFF ? g->fogMode : FOG_SMOOTH; g->paused = 0; g->saying = 0; memset(g->ngroup, 0, sizeof g->ngroup); g->battleX = g->battleY = -1; g->heroesIn = 0; g->hallState = -1;
	if (worldLoad(&g->world, dir, map, err, (size_t)errlen)) return -1;
	snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	if (g->world.game == 2) {                           /* War Wind II: the player is slot 1, or the one taken on the set-up screen; its computer players are ai2.c's */
		if (!g->setup) thePlayer = 1;
		else for (i = 1; i <= 8; i++) if (g->who[i] == MENU_WHO_CLOSED && g->world.slotType[i]) worldDropPlayer(&g->world, "", i);   /* ours: a closed slot's side is not on the map, as War Wind 1 does (seen there) */
	}
	else if (g->slot < 0) {                                /* a scenario: every side's units and buildings become its race's */
		found = g->tag[0] ? scenarioRead(dir, g->tag, &sc) : scenarioFind(dir, map, &sc);
		if (found && g->setup)                            /* the setup screen's choices over the scenario's */
			for (i = 1; i <= 8; i++) { sc.race[i] = g->srace[i]; sc.type[i] = g->who[i] == MENU_WHO_CLOSED ? 0 : g->who[i] == MENU_WHO_YOU || g->who[i] == MENU_WHO_REMOTE ? 1 : 2; }
		else if (found && !g->loaded) {                   /* none made: the first slot a person may take (Make Way's player 1 is the computer's) */
			thePlayer = 1;
			for (i = 8; i >= 1; i--) if (sc.type[i] == 1 || sc.type[i] == 3) thePlayer = i;
		}
		if (!found && !g->loaded) thePlayer = 1;
		worldRaceSwap(&g->world, exe, found ? sc.race : NULL);
		for (i = 1; i <= 8 && found; i++) if (!sc.type[i]) worldDropPlayer(&g->world, exe, i);   /* a closed slot's side is not on the map (WW.EXE, seen) */
	} else thePlayer = 1;
	if (g->world.game == 2 && ww2ExeFind(dir, exe, sizeof exe)) exe[0] = 0;
	if (simInit(&g->sim, &g->world, exe[0] ? exe : NULL)) { snprintf(err, (size_t)errlen, "out of memory"); return -1; }
	simBrawl(g->opt.v[OPT_AIBRAWL] && g->net.role == NET_OFF);   /* ours, an option; not in a network game (every machine must play by one rule) */
	g->selColour = nearestColour(g->world.palette, 0, 252, 0);
	g->dragColour = nearestColour(g->world.palette, 252, 252, 252);
	g->two = g->world.game == 2;
	optPanelGame(g->two ? 2 : 1);
	g->view.screen = playRect(g);
	if (g->view.screen.x1 - g->view.screen.x0 > g->world.pw) g->view.screen.x1 = g->view.screen.x0 + g->world.pw;   /* never more than the map */
	if (g->view.screen.y1 - g->view.screen.y0 > g->world.ph) g->view.screen.y1 = g->view.screen.y0 + g->world.ph;
	g->pending = -1; g->hint2 = -1; g->placing = -1; g->dragging = 0; g->lining = 0; g->mapDrag = 0; g->selB = -1;
	g->okColour = nearestColour(g->world.palette, 0, 152, 0);
	g->badColour = nearestColour(g->world.palette, 248, 0, 0);
	if (!g->fogForced) g->fogMode = g->opt.v[OPT_SMOOTHFOG] ? FOG_SMOOTH : FOG_CLASSIC;
	if (fogInit(&g->fog, &g->world, PLAYER, g->fogMode) ||
	    uiInit(&g->ui, dir, &g->world, &g->sim, PLAYER) ||
	    (g->two && ui2Init(&g->ui2, dir, &g->sim, PLAYER)) ||
	    minimapInit(&g->minimap, &g->world, g->two ? UI2_MINIMAP : UI_MINIMAP) ||
	    !(g->ghost = calloc((size_t)g->sim.capUnit, sizeof *g->ghost)) || !(g->realSet = calloc((size_t)g->sim.capUnit, sizeof *g->realSet))) {
		snprintf(err, (size_t)errlen, "out of memory"); return -1;
	}
	g->ui.oy = g->H - SCREEN_H;
	if (g->big.px && g->two) ui2Draw(&g->ui2, &g->world, &g->sim, -1, -1, &g->chrome);   /* the interface with nothing selected, for the stretches */
	else if (g->big.px) uiDraw(&g->ui, &g->world, &g->sim, -1, -1, 0, &g->chrome);
	{
		if (found) for (i = 1; i <= 8; i++) { g->sim.resources[i] = sc.resources[i]; g->sim.influence[i] = sc.influence[i]; }
		if (g->resources >= 0 && g->net.role == NET_OFF) g->sim.resources[PLAYER] = g->resources;
		/* computer players: those the scenario marks computer or either (campaign maps: every
		 * other player with units, active), unless --no-ai */
		g->sim.human = PLAYER;
		if (g->net.role != NET_OFF) {                       /* a network game: every person's slot, the same on every machine */
			g->sim.humans = 0; g->sim.human = 0;
			for (i = 8; i >= 1; i--) if (g->who[i] == MENU_WHO_YOU || g->who[i] == MENU_WHO_REMOTE) { g->sim.humans |= (uint16_t)(1u << i); g->sim.human = i; }
		}
		if (found) for (i = 1; i <= 8; i++) { if (i != PLAYER && sc.type[i] == 1 && !(g->setup && g->who[i] == MENU_WHO_REMOTE)) sc.type[i] = 2; g->sim.ally[i] = (uint8_t)(sc.alliance[i] & ~(1u << (i - 1))); }   /* one person at the machine: the other human slots are the computer's */
		if (g->two) {                                       /* War Wind II: the map's header says who plays what; where it says nothing (most campaign maps) every other player with units is the computer's */
			for (i = 1; i <= 8; i++) {
				sc.type[i] = g->world.slotType[i] == 1 && i != PLAYER ? 2 : g->world.slotType[i];
				if (g->setup && g->world.slotType[i]) sc.type[i] = g->who[i] == MENU_WHO_CLOSED ? 0 : g->who[i] == MENU_WHO_YOU || g->who[i] == MENU_WHO_REMOTE ? 1 : 2;   /* the set-up screen's choices */
				sc.production[i] = g->world.slotProduction[i]; sc.stance[i] = g->world.slotStance[i];
				if (g->world.slotType[i]) said = 1;
			}
		}
		if (aiInit(&g->ai, &g->sim, g->noAi && g->net.role == NET_OFF ? -1 : PLAYER, found || said ? sc.type : NULL, found || said ? sc.production : NULL, found || said ? sc.stance : NULL)) {
			snprintf(err, (size_t)errlen, "out of memory"); return -1;
		}
		if (g->noAi && g->net.role == NET_OFF) memset(g->ai.on, 0, sizeof g->ai.on);
		{ int q; for (q = 1; q <= 8; q++) ai1Set(q, g->world.game != 2 && g->net.role == NET_OFF && g->ai.on[q] && (getenv("RTSIGH_AI1") || (g->slot < 0 && !g->opt.v[OPT_AIOWN] && (found || said) && (sc.type[q - 1] == 3 || sc.type[q - 1] == 2)))); }   /* the original's computer player (ai1.c) on single maps, for the sides the map gives to a computer (Type 3: the only ones the original lets a computer take), unless the option asks for ours. The sides the original would leave empty, campaign missions and network games keep ours (RTSIGH_AI1 forces it everywhere, for trying) */
		if (g->slot >= 0) {
			static uint8_t objectives[WW1_OBJECTIVES * WW1_OBJECTIVE_SIZE];
			long res[9], inf[9];
			int race, ok = !ww1ExeObjectives(exe, objectives);
			campaignPlace(g, exe); race = g->crace;
			g->sim.mission = g->ck < 7 ? g->ck : -1;                 /* its restrictions (the human's race: that of the slot) */
			if (!ww1ExeCampaignStart(exe, race, g->ck, res, inf)) {   /* the mission's starting resources */
				for (i = 1; i <= 8; i++) { g->sim.resources[i] = res[i]; g->sim.influence[i] = inf[i]; }
				if (g->ck && g->ck < 7 && g->carried >= 0) g->sim.influence[PLAYER] = g->carried;   /* set at mission 1, then carried over (WW.EXE) */
				if (g->resources >= 0) g->sim.resources[PLAYER] = g->resources;
			}
			victoryCampaign(&g->victory, &g->sim, g->slot, g->world.markX, g->world.markY,
			                ok ? objectives + (race * 10 + g->ck) * WW1_OBJECTIVE_SIZE : NULL);
			if (!g->victory.goals.playable) printf("mission %d: its goal can't be checked yet; it can only be lost\n", g->ck + 1);
			simHeroMission(&g->sim, exe, g->slot + 1);
			if (!simScriptStart(&g->sim, exe, g->slot + 1))           /* the computer sides as WW.EXE's mission script runs them */
				for (i = 1; i <= 8; i++) if (g->sim.scripted[i] == 1) g->ai.on[i] = 0;
			uiMessageString(&g->ui, CAMPAIGN_OBJECTIVES + 20 * (g->crace) + 2 * (g->ck));
			g->ui.msgTicks = OBJECTIVE_TICKS;
		} else if (g->two && (g->level2 = level2Of(map)) != 0) {   /* a War Wind II campaign mission */
			static unsigned char goal[WW2_LEVELS][WW2_GOAL_SIZE], alt[4][WW2_GOAL_SIZE];
			int level[4][12], L = g->level2, a = L == 5 ? 0 : L == 10 ? 1 : L == 42 ? 2 : L == 44 ? 3 : -1;
			char exe2[1024], *c;
			int ok = !ww2ExeFind(dir, exe2, sizeof exe2) && !ww2ExeCampaign(exe2, level, goal, alt);
			if (!g->loaded) {                               /* the leader: the one on the start marker, else the one who led last or was picked (0x475d50), with what it had (0x45abe0) */
				int side = (L - 1) / 12 + 1;
				if (!g->carry2) hallInit2(&g->hall);        /* a mission begun by itself: nothing is kept (the game empties its stores on a campaign's first map) */
				hallLeaders2(&g->hall, &g->sim, PLAYER, side);
				simLeaderStart2(&g->sim, PLAYER, side, g->hall.leadType);
				simLeadersBack2(&g->sim, PLAYER, side, g->hall.lead, g->hall.leadHas);
				g->brief2 = 1;                              /* and the mission's words come up first */
			}
			victoryCampaign2(&g->victory, &g->sim, L, g->world.markX, g->world.markY, ok ? goal[L - 1] : NULL, ok && a >= 0 ? alt[a] : NULL);
			simMission2(&g->sim, L);
			if (!ok) printf("level %d: no goals in WARWIND2.EXE; it can only be lost\n", L);
			else if (!g->victory.playable2) printf("level %d: its goal can't be checked yet; it can only be lost\n", L);
			for (i = 1; i <= 8; i++) g->ai.on[i] = !g->noAi && i != PLAYER;   /* the mission's own set-up says who gets a routine (0x422a80) */
			ai2Setup(&g->ai, &g->sim, PLAYER, L, g->opt.v[OPT_AIFIX]);
			for (i = 1; i <= 8; i++) if (g->ai.two.kind[i] == 0xff) g->ai.on[i] = 0;
			ui2Text(&g->ui2, (unsigned)(1152 + L - 1), g->ui.msg, sizeof g->ui.msg);   /* the objective, its first line */
			for (c = g->ui.msg; *c; c++) if ((unsigned char)*c < 32) { *c = 0; break; }
			g->ui.msgTicks = OBJECTIVE_TICKS;
		} else {
			victoryInit(&g->victory, &g->sim, found ? sc.victory : VICTORY_ALLUNITS, found ? sc.alliance : NULL);
			if (g->two) ai2Setup(&g->ai, &g->sim, PLAYER, 0, g->opt.v[OPT_AIFIX]);
		}
		for (i = 1; i <= 8; i++) if (g->ai.on[i]) printf("player %d: computer (race %d, stance %d, production %d)\n", i, g->ai.race[i], g->ai.stance[i], g->ai.production[i]);
	}
	fogUpdate(&g->fog, &g->sim); applySight(g);
	centreOnPlayer(g);
	g->briefing = g->slot >= 0 && uiBriefingOpen(&g->ui, &g->world, g->crace, g->ck, g->clan, g->briefPalette) == 0;
	g->askUnits = 0;
	g->mapOn = 1;
	return 0;
}

static void endMap(Game *g)
{
	if (bot) auditFree(&botAudit);                     /* another map: other units */
	if (!g->mapOn) return;                              /* nothing loaded, or already freed */
	recordEnd(g);
	if (g->net.role != NET_OFF && g->net.state != NET_LOBBY) netLeave(&g->net);   /* ours: leaving the map leaves the network game */
	g->mapOn = 0;
	g->view.dark = g->view.darkGround = g->view.shade = NULL; aiFree(&g->ai); fogFree(&g->fog); minimapFree(&g->minimap); uiFree(&g->ui); if (g->two) { ui2Free(&g->ui2); g->two = 0; } free(g->ghost); g->ghost = NULL; free(g->realSet); g->realSet = NULL;
	simFree(&g->sim); worldFree(&g->world);
}

/* The play screen takes another size while running: its surface, the parts stretched from the
 * interface, the map's view and the window. Left as it was if there is no memory for it. */
static void playSize(Game *g, int w, int h)
{
	Surface nb;
	int mx = 0, my = 0;
	memset(&nb, 0, sizeof nb);
	if (w < SCREEN_W) w = SCREEN_W;
	if (h < SCREEN_H) h = SCREEN_H;
	if (w > optionsMax(OPT_WIDTH)) w = optionsMax(OPT_WIDTH);
	if (h > optionsMax(OPT_HEIGHT)) h = optionsMax(OPT_HEIGHT);
	if (w == g->W && h == g->H) return;
	if (w != SCREEN_W || h != SCREEN_H) {
		if (gfxInit(&nb, w, h)) return;
		if ((!g->panel.px && gfxInit(&g->panel, SCREEN_W, SCREEN_H)) || (!g->chrome.px && gfxInit(&g->chrome, SCREEN_W, SCREEN_H))) { gfxFree(&nb); return; }
	}
	if (g->mapOn) { mx = g->view.x + (g->view.screen.x1 - g->view.screen.x0) / 2; my = g->view.y + (g->view.screen.y1 - g->view.screen.y0) / 2; }   /* what the view looks at */
	gfxFree(&g->big);
	g->big = nb; g->W = w; g->H = h;
	platResize(w, h, 8);                                 /* the window: as many times the picture as the display has room for */
	if (!g->mapOn) return;                              /* a game going on: its interface and view follow */
	g->ui.oy = g->H - SCREEN_H;
	g->view.screen = playRect(g);
	if (g->view.screen.x1 - g->view.screen.x0 > g->world.pw) g->view.screen.x1 = g->view.screen.x0 + g->world.pw;
	if (g->view.screen.y1 - g->view.screen.y0 > g->world.ph) g->view.screen.y1 = g->view.screen.y0 + g->world.ph;
	g->view.x = mx - (g->view.screen.x1 - g->view.screen.x0) / 2; g->view.y = my - (g->view.screen.y1 - g->view.screen.y0) / 2;   /* still in the middle */
	viewScroll(&g->view, &g->world, 0, 0);
	if (g->big.px && g->two) ui2Draw(&g->ui2, &g->world, &g->sim, -1, -1, &g->chrome);
	else if (g->big.px) uiDraw(&g->ui, &g->world, &g->sim, -1, -1, 0, &g->chrome);
	g->ui.bar.open = 0; g->pending = -1;
}

/* Our settings, changed in a panel, count at once: vsync, the whole display, the fog's style, and
 * the play screen's size once the panel is closed (where the system can: platResize). */
static void ourSettings(Game *g, int vsyncArg, int *noVsync)
{
	static int vs = -1, fs = -1, sf = -1, sw, sh;
	const int *v = g->opt.v;
	if (vs < 0) { vs = v[OPT_VSYNC]; fs = v[OPT_FULLSCREEN]; sf = v[OPT_SMOOTHFOG]; sw = v[OPT_WIDTH]; sh = v[OPT_HEIGHT]; optPanelNextStart = platResize(0, 0, 0) < 0; }
	if ((v[OPT_WIDTH] != sw || v[OPT_HEIGHT] != sh) && !optPanelNextStart && !g->ui.opt.open && !(g->menu && ((Menu *)g->menu)->panel.open)) {
		sw = v[OPT_WIDTH]; sh = v[OPT_HEIGHT];
		playSize(g, sw, sh);
	}
	{ static int br = -1; if (v[OPT_AIBRAWL] != br) { br = v[OPT_AIBRAWL]; simBrawl(br && g->net.role == NET_OFF); } }   /* at once, in a game too */
	if (v[OPT_VSYNC] != vs) { vs = v[OPT_VSYNC]; if (vsyncArg < 0) { *noVsync = !vs; platVsync(vs); } }
	if (v[OPT_FULLSCREEN] != fs) { fs = v[OPT_FULLSCREEN]; platFullscreen(fs); }
	{ static int ev = -1; if (v[OPT_EVENPIX] != ev) { if (ev < 0 && !platSmooth(-1)) optPanelHide(OPT_EVENPIX); ev = v[OPT_EVENPIX]; platSmooth(ev); } }
	if (v[OPT_SMOOTHFOG] != sf) {
		sf = v[OPT_SMOOTHFOG];
		if (!g->fogForced) {
			g->fogMode = sf ? FOG_SMOOTH : FOG_CLASSIC;
			if (g->mapOn) { if (g->fog.style != FOG_OFF) g->fog.style = g->fogMode; else g->fogWas = g->fogMode; }
		}
	}
}

/* ---- Network play's lobby (net.h; ours): the set-up screen is shared ----
 * The host's set-up screen goes to every machine as it changes; the slots other machines have
 * taken show their players' names. A joined machine shows the host's set-up and asks for a
 * slot by clicking it. */
static void lobbyPublish(Game *g, Menu *m)              /* the host: its set-up screen as NetSetup, sent when it changed */
{
	Net *n = &g->net; NetSetup s = n->setup; int p;
	memset(s.map, 0, sizeof s.map); memset(s.tag, 0, sizeof s.tag);
	s.game = (uint8_t)(m->two ? 2 : 1);
	/* s.map: the game's maps only, since one's own are not offered over the network yet (menuSetupOpen) */
	if (m->screen == MENU_SETUP) { snprintf(s.map, sizeof s.map, "%.63s", m->map); snprintf(s.tag, sizeof s.tag, "%s", m->sc.tag); }
	for (p = 1; p <= 8; p++) {
		int remote = n->setup.who[p] > NET_MACHINE && strcmp(s.map, n->setup.map) == 0;   /* another machine's, on this same map */
		if (m->who[p] == MENU_WHO_REMOTE && !remote) m->who[p] = MENU_WHO_COMPUTER;   /* it left, or another map */
		if (remote && m->screen == MENU_SETUP) { m->who[p] = MENU_WHO_REMOTE; snprintf(m->remoteName[p], sizeof m->remoteName[p], "%s", n->setup.name[n->setup.who[p] - NET_MACHINE]); continue; }
		s.who[p] = (uint8_t)(m->screen != MENU_SETUP || !m->sc.type[p] || m->who[p] == MENU_WHO_CLOSED ? NET_CLOSED : m->who[p] == MENU_WHO_YOU ? NET_MACHINE + 0 : NET_COMPUTER);
		s.race[p] = (uint8_t)m->srace[p];
	}
	if (memcmp(&s, &n->setup, sizeof s)) netSetSetup(n, &s);
}

static void lobbyJoined(Game *g, Menu *m)               /* a joined machine: the host's set-up onto the screen */
{
	Net *n = &g->net; int p, k;
	n->changed = 0;
	if (n->setup.game != (m->two ? 2 : 1)) { snprintf(m->netLine, sizeof m->netLine, "The host plays the other War Wind."); return; }
	if (strcmp(n->setup.map, m->map) || m->screen != MENU_SETUP) {
		for (k = 0; k < m->nscen && (strcmp(m->scenMap[k], n->setup.map) || strcmp(m->scenTag[k], n->setup.tag)); k++) ;
		if (n->setup.map[0] && k < m->nscen) menuSetupOpen(m, k);
		else { memset(&m->sc, 0, sizeof m->sc); snprintf(m->map, sizeof m->map, "%s", n->setup.map); m->setupDescLines = 0; m->screen = MENU_SETUP; m->me = 0; }
		m->palChanged = 1;
	}
	m->me = 0;
	for (p = 1; p <= 8; p++) {
		int w = n->setup.who[p];
		m->who[p] = w == NET_CLOSED ? MENU_WHO_CLOSED : w == NET_COMPUTER ? MENU_WHO_COMPUTER : w == NET_MACHINE + n->me ? MENU_WHO_YOU : MENU_WHO_REMOTE;
		if (m->who[p] == MENU_WHO_YOU) m->me = p;
		if (m->who[p] == MENU_WHO_REMOTE) snprintf(m->remoteName[p], sizeof m->remoteName[p], "%s", n->setup.name[w - NET_MACHINE]);
		m->srace[p] = n->setup.race[p];
	}
}

/* Every frame of the menus: 1 when a joined machine's game begins. */
static int lobbyFrame(Game *g, Menu *m)
{
	Net *n = &g->net; int k, others = 0;
	if (n->role == NET_OFF) { m->net = 0; if (m->screen != MENU_NET) m->netLine[0] = 0; return 0; }   /* the network screen keeps what it says */
	netPoll(n);
	if (n->role == NET_HOST) {
		if (m->screen == MENU_MAIN) {                  /* the host went back past the list: it hosts no more */
			netLeave(n); menuNetOpen(m, "You stopped hosting.");
			printf("network: stopped hosting\n");
			return 0;
		}
		m->net = 1;
		if (n->state == NET_LOBBY) lobbyPublish(g, m);
		for (k = 1; k < NET_MACHINES; k++) others += n->setup.name[k][0] != 0;
		if (n->saidNew) { snprintf(m->netLine, sizeof m->netLine, "%s", n->said); n->saidNew = 0; }
		else if (!m->netLine[0] || (!others && m->screen == MENU_SETUP)) snprintf(m->netLine, sizeof m->netLine, others ? "Players here: %d. Start when ready." : "Waiting for players to join...", others + 1);
		return 0;
	}
	m->net = 2;
	if (m->leave || n->state == NET_OVER) {             /* back to network play's screen, saying why */
		char why[160];
		snprintf(why, sizeof why, "%s", n->state == NET_OVER ? n->error : "You left the game.");
		netLeave(n); m->leave = 0; menuNetOpen(m, why);
		printf("network: %s\n", why);
		return 0;
	}
	if (m->askSlot) { netAskSlot(n, m->askSlot); m->askSlot = 0; }
	if (n->changed) lobbyJoined(g, m);
	if (n->saidNew) { snprintf(m->netLine, sizeof m->netLine, "%s", n->said); n->saidNew = 0; }
	else if (!m->netLine[0] || strncmp(m->netLine, "The host", 8)) snprintf(m->netLine, sizeof m->netLine, n->me < 0 ? "Joining..." : !n->setup.map[0] ? "Waiting for the host to choose a map." : m->me ? "Waiting for the host to start." : "Click a slot to take it.");
	if (n->started) { n->started = 0; return 1; }
	return 0;
}

/* Network play's screen (menu.c, ours): Host or Join as asked; the name and address are kept in
 * network.cfg beside the options. */
static char netCfgPath[420];
static void netCfgSave(const Menu *m)
{
	FILE *f;
	if (!netCfgPath[0] || !(f = fopen(netCfgPath, "w"))) return;
	fprintf(f, "name=%s\naddress=%s\n", m->netName, m->netAddr);
	fclose(f);
}
static void netCfgLoad(Menu *m)
{
	char line[128]; FILE *f;
	if (!netCfgPath[0] || !(f = fopen(netCfgPath, "r"))) return;
	while (fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (!strncmp(line, "name=", 5)) snprintf(m->netName, sizeof m->netName, "%.15s", line + 5);
		else if (!strncmp(line, "address=", 8)) snprintf(m->netAddr, sizeof m->netAddr, "%.63s", line + 8);
	}
	fclose(f);
}

/* ADDRESS[:PORT] into its address and port (port the default when not given). */
static void netSplit(const char *s, char *host, size_t size, int *port)
{
	const char *c = strrchr(s, ':');
	snprintf(host, size, "%s", s);
	if (c && !strchr(c + 1, ']') && atoi(c + 1) > 0) { if ((size_t)(c - s) < size) host[c - s] = 0; *port = atoi(c + 1); }
}

static void netFromMenu(Game *g, Menu *m, int r, int port)
{
	NetSetup none; char host[128];
	netCfgSave(m);
	memset(&none, 0, sizeof none);
	if (r == MENU_NET_HOST) {
		if (netHost(&g->net, port, m->netName, &none)) { snprintf(m->netLine, sizeof m->netLine, "Cannot host: %.140s", g->net.error); return; }
		printf("network: hosting on port %d\n", port);
		m->netLine[0] = 0; menuLobbyOpen(m, 0);
		return;
	}
	netSplit(m->netAddr, host, sizeof host, &port);
	if (netJoin(&g->net, host, port, m->netName)) { snprintf(m->netLine, sizeof m->netLine, "Cannot join %.40s: %.100s", m->netAddr, g->net.error); return; }
	printf("network: joining %s port %d\n", host, port);
	m->netLine[0] = 0; menuLobbyOpen(m, 1);
}

/* What every machine of a network game must have the same: the map as loaded and the game's tables. */
static uint32_t gameData(const Game *g)
{
	uint32_t h = orderSum(&g->sim) ^ (uint32_t)g->world.gw << 16 ^ (uint32_t)g->world.gh;
	size_t k; int j;
#define MIX(v) (h = (h ^ (uint32_t)(v)) * 16777619u)   /* by value, field by field: the same on every machine, whatever its byte order and padding */
	for (k = 0; k < sizeof g->sim.stats / sizeof *g->sim.stats; k++) {
		const UnitStats *u = &g->sim.stats[k];
		MIX(u->hp); MIX(u->group); MIX(u->stealth); MIX(u->speed); MIX(u->armour); MIX(u->melee); MIX(u->ranged); MIX(u->delay); MIX(u->range); MIX(u->sight); MIX(u->mana);
		MIX(u->meleeMin); MIX(u->meleeAdd); MIX(u->rangedMin); MIX(u->rangedAdd); MIX(u->aimMelee); MIX(u->aimRanged); MIX(u->price); MIX(u->known); MIX(u->move);
		MIX(u->shotsClose); MIX(u->shotsFar); MIX(u->kind); MIX(u->cls); MIX(u->destruction); MIX(u->aim); MIX(u->flags); MIX(u->carry); MIX(u->from); MIX(u->stance);
		MIX(u->build); MIX(u->construct); MIX(u->persuasion); MIX(u->gatherer); MIX(u->special); MIX(u->trainer); MIX(u->eats); MIX(u->burns);
		for (j = 0; j < 10; j++) MIX(u->skill[j]);
		MIX(u->side5); MIX(u->priceSupplies); MIX(u->priceButanium); MIX(u->react);
	}
	for (k = 0; k < sizeof g->sim.bstats / sizeof *g->sim.bstats; k++) {
		const BuildingStats *t = &g->sim.bstats[k];
		MIX(t->w); MIX(t->h); MIX(t->price); MIX(t->hp); MIX(t->sprite); MIX(t->need); MIX(t->step); MIX(t->kind); MIX(t->first); MIX(t->per); MIX(t->greater);
		MIX(t->store); MIX(t->trains[0]); MIX(t->trains[1]); MIX(t->trains[2]); MIX(t->supplies); MIX(t->butanium); MIX(t->offers);
	}
#undef MIX
	for (k = 0; k < (size_t)g->world.gw * (size_t)g->world.gh; k++) h = (h ^ g->world.ground[k] ^ (uint32_t)g->world.blocked[k] << 8) * 16777619u;
	return h;
}

/* The game a program's own name asks for: 2 with "warwind2" or "warwindii" in the letters and
 * digits of its file name, 1 with "warwind", 0 neither; *editor with "editor" in it too. */
static int gameOfName(const char *argv0, int *editor)
{
	char b[48]; size_t n = 0; const char *p = argv0, *s;
	for (s = argv0; *s; s++) if (*s == '/' || *s == '\\' || *s == ':') p = s + 1;
	for (; *p && n + 1 < sizeof b; p++) if (isalnum((unsigned char)*p)) b[n++] = (char)tolower((unsigned char)*p);
	b[n] = 0;
	if (!strstr(b, "warwind")) return 0;
	*editor = strstr(b, "editor") != NULL;
	return strstr(b, "warwind2") || strstr(b, "warwindii") ? 2 : 1;
}

int main(int argc, char **argv)
{
	int builtR = -1, builtK = 0;
	const char *midiArg = NULL;
	static Game g; Surface screen; Input in; char err[256];
	const char *shot = NULL, *dir, *map = "NETWORK/LEVEL50.LVL";
	int briefShot = 0, shotMx = -1, shotMy = -1, hallShot = -1, hallAdds = 0;
	const char *loadFile = NULL, *menuShot = NULL, *replayFile = NULL, *netJoinArg = NULL; int netHostArg = 0, netPort = NET_PORT; static char replaySave[1100];
	int fromMenu; static Menu menu;
	int sizeW = 0, sizeH = 0, fullArg = 0, vsyncArg = -1, noVsync = 0;
	int i, ax = -1, ay = -1, scale = 0, mvx = -1, mvy = -1, ticks = 0, fog = FOG_SMOOTH, a = 1, attack = 0, pick = -1, pickB = -1, bar = 0, row = -1, noAi = 0, endWant = 0, gmenuShot = -1, helpShot = -1, movieFrame = 0, movieFull = 0, noIntro = 0;
	const char *movieShot = NULL;
	int gameArg = 0, iconsOnly = 0, editorFirst = 0, editorOnly = 0;
	long endStats[6] = { -1, 0, 0, 0, 0, 0 };
	uint32_t next;
	g.resources = -1; g.slot = -1; g.carried = -1; g.clan = "House Rtsigh"; g.hallState = -1;
	while (a < argc && argv[a][0] == '-' && argv[a][1] == '-') {
		if (!strcmp(argv[a], "--shot") && a + 1 < argc) shot = argv[a + 1], a += 2;
		else if (!strcmp(argv[a], "--bot")) { static Bot b; botOpen(&b, stdin); bot = &b; g.autoOff = 1; a++; }   /* commands on standard input (bot.h) */
		else if (!strcmp(argv[a], "--at") && a + 1 < argc && sscanf(argv[a + 1], "%d,%d", &ax, &ay) == 2) a += 2;
		else if (!strcmp(argv[a], "--move") && a + 1 < argc && sscanf(argv[a + 1], "%d,%d", &mvx, &mvy) == 2) a += 2;
		else if (!strcmp(argv[a], "--attack")) attack = 1, a++;
		else if (!strcmp(argv[a], "--bar")) bar = 1, a++;
		else if (!strcmp(argv[a], "--row") && a + 1 < argc) bar = 1, row = atoi(argv[a + 1]), a += 2;   /* --bar, then that bar command (shots of the rows) */
		else if (!strcmp(argv[a], "--no-ai")) noAi = 1, a++;
		else if (!strcmp(argv[a], "--launchers")) {      /* Linux: menu entries to play and to edit each game found, then quit (--launchers remove takes them away) */
			int rm = a + 1 < argc && !strcmp(argv[a + 1], "remove"), n = iconsDesktop(argv[0], rm);
			if (n < 0) { fprintf(stderr, "rtsigh: --launchers is for Linux; on Windows and the Mac the download has a program for each game\n"); return 1; }
			printf("rtsigh: %d menu entr%s %s\n", n, n == 1 ? "y" : "ies", rm ? "removed" : "written");
			return 0;
		}
		else if (!strcmp(argv[a], "--icons")) iconsOnly = 1, a++;   /* the Amiga's icons only (the installer runs it), then quit */
		else if (!strcmp(argv[a], "--editor")) editorFirst = editorOnly = 1, noIntro = 1, a++;   /* straight into the map editor (with --game 2: War Wind II's); leaving it quits */
		else if (!strcmp(argv[a], "--no-intro")) noIntro = 1, a++;
		else if (!strcmp(argv[a], "--game") && a + 1 < argc) gameArg = atoi(argv[a + 1]) == 2 ? 2 : 1, a += 2;   /* with no folder: which game to look for */   /* straight to the menu */
		else if (!strcmp(argv[a], "--campaign") && a + 1 < argc) {   /* RACE[:MISSION], race by name or 0-3 */
			static const char *races[4] = { "tharoon", "obblinox", "eaggra", "shamali" };
			int r, m = 1; const char *c = strchr(argv[a + 1], ':');
			for (r = 0; r < 4 && strncmp(argv[a + 1], races[r], strlen(races[r])); r++) {}
			if (r == 4) r = atoi(argv[a + 1]) & 3;
			if (c) m = atoi(c + 1);
			if (m < 1 || m > 10) m = 1;                  /* 8-10: the race's built-in scenarios */
			g.slot = r * 7 + m - 1; builtR = m > 7 ? r : -1; builtK = m - 1;
			a += 2;
		}
		else if (!strcmp(argv[a], "--end") && a + 1 < argc) {   /* shot of the end screen: won|lost[:6 counts] */
			const char *c = strchr(argv[a + 1], ':');
			endWant = !strncmp(argv[a + 1], "won", 3) ? GAME_WON : GAME_LOST;
			if (c) sscanf(c + 1, "%ld,%ld,%ld,%ld,%ld,%ld", &endStats[0], &endStats[1], &endStats[2], &endStats[3], &endStats[4], &endStats[5]);
			a += 2;
		}
		else if (!strcmp(argv[a], "--movie") && a + 2 < argc) movieShot = argv[a + 1], movieFrame = atoi(argv[a + 2]), a += 3;   /* shot: picture N of the cinematic NAME ("TH/TH1MS") */
		else if (!strcmp(argv[a], "--movie-full")) movieFull = 1, a++;
		else if (!strcmp(argv[a], "--help-page") && a + 1 < argc) helpShot = atoi(argv[a + 1]), a += 2;   /* shot: the help at RES.000 string N */
		else if (!strcmp(argv[a], "--game-menu") && a + 1 < argc) gmenuShot = atoi(argv[a + 1]), a += 2;   /* shot: 0 the game menu, or a question 1053-1055 */
		else if (!strcmp(argv[a], "--clan") && a + 1 < argc) g.clan = argv[a + 1], a += 2;
		else if (!strcmp(argv[a], "--briefing")) briefShot = 1, a++;
		else if (!strcmp(argv[a], "--menu") && a + 1 < argc) menuShot = argv[a + 1], a += 2;   /* with --shot: main, race:N or list, and --mouse */
		else if (!strcmp(argv[a], "--load") && a + 1 < argc) loadFile = argv[a + 1], a += 2;
		else if (!strcmp(argv[a], "--host")) netHostArg = 1, a++;                     /* network play: host a game (the menus' custom games are its lobby) */
		else if (!strcmp(argv[a], "--join") && a + 1 < argc) netJoinArg = argv[a + 1], a += 2;   /* network play: join the game at ADDRESS[:PORT] */
		else if (!strcmp(argv[a], "--port") && a + 1 < argc) netPort = atoi(argv[a + 1]), a += 2;
		else if (!strcmp(argv[a], "--name") && a + 1 < argc) { snprintf(g.netName, sizeof g.netName, "%s", argv[a + 1]); a += 2; }
		else if (!strcmp(argv[a], "--record") && a + 1 < argc) { snprintf(g.recPath, sizeof g.recPath, "%s", argv[a + 1]); a += 2; }   /* the game's orders, from its first step, and FILE.sav (ours) */
		else if (!strcmp(argv[a], "--replay") && a + 1 < argc) { replayFile = argv[a + 1]; snprintf(replaySave, sizeof replaySave, "%s.sav", replayFile); loadFile = replaySave; a += 2; }   /* plays a record back, checking it is the same game */   /* a saved game (F5 writes quick.sav in the user's data folder) */
		else if (!strcmp(argv[a], "--hall") && a + 1 < argc) { briefShot = 1; hallShot = atoi(argv[a + 1]); if (strchr(argv[a + 1], ':')) hallAdds = atoi(strchr(argv[a + 1], ':') + 1); a += 2; }   /* STATE[:ADDED]: the Hall before a campaign mission, from the last one's units */
		else if (!strcmp(argv[a], "--mouse") && a + 1 < argc && sscanf(argv[a + 1], "%d,%d", &shotMx, &shotMy) == 2) a += 2;
		else if (!strcmp(argv[a], "--resources") && a + 1 < argc) g.resources = atol(argv[a + 1]), a += 2;
		else if (!strcmp(argv[a], "--select") && a + 1 < argc) pick = atoi(argv[a + 1]), a += 2;
		else if (!strcmp(argv[a], "--select-building") && a + 1 < argc) pickB = atoi(argv[a + 1]), a += 2;   /* type: the player's first */
		else if (!strcmp(argv[a], "--ticks") && a + 1 < argc && (ticks = atoi(argv[a + 1])) >= 0) a += 2;
		else if (!strcmp(argv[a], "--fog") && a + 1 < argc) {
			g.fogForced = 1;
			fog = !strcmp(argv[a + 1], "classic") ? FOG_CLASSIC : !strcmp(argv[a + 1], "off") ? FOG_OFF : FOG_SMOOTH;
			a += 2;
		}
		else if (!strcmp(argv[a], "--scale") && a + 1 < argc && (scale = atoi(argv[a + 1])) > 0) a += 2;
		else if (!strcmp(argv[a], "--size") && a + 1 < argc && sscanf(argv[a + 1], "%dx%d", &sizeW, &sizeH) == 2) a += 2;   /* the play screen, 640x480 to 7680x4320 */
		else if (!strcmp(argv[a], "--fullscreen")) fullArg = 1, a++;
		else if (!strcmp(argv[a], "--vsync") && a + 1 < argc) vsyncArg = atoi(argv[a + 1]) != 0, a += 2;
		else if (!strcmp(argv[a], "--midi") && a + 1 < argc) midiArg = argv[a + 1], a += 2;   /* PORT, or "" for the first */
		else break;
	}
	if (argc - a > 2) {
		fprintf(stderr, "usage: rtsigh [--host [--port N] | --join ADDRESS[:PORT]] [--name NAME] [--record FILE | --replay FILE] [--at X,Y] [--scale N] [--size WxH] [--fullscreen] [--vsync 0|1] [--fog smooth|classic|off] [--no-ai] [--editor] [--campaign RACE[:MISSION]] [--shot F.png [--move SX,SY | --attack] [--ticks N] | --game 1|2] [GAME_DIR [MAP]]\n");
		return 1;
	}
#if defined(__amigaos__) || defined(__AMIGA__)
	if (argc == 0) {                                    /* an icon: "War Wind II" has GAME=2, the editors EDITOR too */
		int wg = 0, we = 0;
		platWorkbenchArgs(&wg, &we);
		if (!gameArg) gameArg = wg;
		if (we) editorFirst = editorOnly = 1, noIntro = 1;
	}
#endif
	if (!gameArg && a >= argc && argc > 0) {            /* started under a game's name ("War Wind II.exe", warwind2, "War Wind Editor"): that game, as --game and --editor */
		int ed = 0;
		gameArg = gameOfName(argv[0], &ed);
		if (ed) editorFirst = editorOnly = 1, noIntro = 1;
	}
	if (a < argc) dir = argv[a];
	else {                                              /* no folder named: the one played last, else an installed copy */
		static FoundGame found[FIND_MAX]; static char last[FIND_PATH]; char sd[400];
		int n = findGames(argc > 0 ? argv[0] : NULL, found, FIND_MAX), k;   /* argc 0: started from a Workbench icon */
		platSaveDir(sd, sizeof sd);
		dir = NULL;
		if (!gameArg && !findLast(sd, last, sizeof last)) dir = last;
		for (k = 0; !dir && k < n; k++) if (found[k].game == (gameArg ? gameArg : 1)) dir = found[k].dir;
		if (!dir && !gameArg && n) dir = found[0].dir;
		for (k = 1; !dir && k <= 2; k++)                 /* a folder the player chose before */
			if ((!gameArg || gameArg == k) && !findChosen(sd, k, last, sizeof last)) dir = last;
		if (!dir) {
			const char *what = gameArg == 2 ? "War Wind II" : gameArg == 1 ? "War Wind" : "War Wind or War Wind II";
			const char *exe = gameArg == 2 ? "WARWIND2.EXE" : gameArg == 1 ? "WW.EXE" : "WW.EXE or WARWIND2.EXE";
			static char msg[700], pick[FIND_PATH], title[160];
			fprintf(stderr, "rtsigh: no copy of %s found; name its folder: rtsigh \"path/to/War Wind\"\n", what);
			if (bot || shot || iconsOnly) return 1;
			snprintf(msg, sizeof msg, "RTSigh needs the files of your own copy of %s,\nand did not find one where Steam and GOG put it.\n\n"
			         "Not installed yet? Install it from Steam or GOG,\nthen start RTSigh again.\n\n"
			         "Installed somewhere else? Press OK and choose its folder\n(the one that holds %s) in the next window.", what, exe);
			platMessage(msg);
			snprintf(title, sizeof title, "Where is %s? Choose the folder that holds %s", what, exe);
			for (;;) {
				static char at[FIND_PATH];
				if (platAskFolder(title, pick, sizeof pick)) return 1;
				k = findNear(pick, at, sizeof at);
				if (k && (!gameArg || k == gameArg)) { findChoose(sd, k, at); snprintf(last, sizeof last, "%s", at); dir = last; break; }
				snprintf(msg, sizeof msg, "%s is not in that folder:\n%s\n\nPress OK to choose again\n(Cancel in the next window gives up).", exe, pick);
				platMessage(msg);
			}
		}
		printf("rtsigh: playing %s\n", dir);
	}
	if (a + 1 < argc) map = argv[a + 1];
#if defined(__amigaos__) || defined(__AMIGA__)
	if (!bot) iconsMakeMissing(argc > 0 ? argv[0] : NULL, dir);   /* the Workbench's icons, where there are none yet */
#endif
	if (iconsOnly) return 0;
	g.dir = dir; g.fogMode = fog; g.noAi = noAi;
	fromMenu = a + 1 >= argc && g.slot < 0 && !loadFile && (!shot || menuShot);   /* no map named: the menus */
	if (menuOpen(&menu, dir)) {
		static char msg[FIND_PATH + 200];
		snprintf(msg, sizeof msg, "RTSigh cannot read the game's files in:\n%s\n\nIs the game installed completely? (Steam: Properties, Installed Files, Verify.)", dir);
		fprintf(stderr, "rtsigh: cannot read the menus from %s\n", dir);
		if (!bot && !shot) platMessage(msg);
		return 1;
	}
	{ char own[400]; platSaveDir(own, sizeof own); menuOwnMaps(&menu, own); }   /* the editor's maps on the custom games list */
	if (netHostArg || netJoinArg) {                     /* network play: from the menus */
		if (!fromMenu) { fprintf(stderr, "rtsigh: network play starts from the menus: name no map\n"); return 1; }
		if (!g.netName[0]) snprintf(g.netName, sizeof g.netName, "%s", netHostArg ? "Host" : "Player");
		if (netHostArg) {
			NetSetup none; memset(&none, 0, sizeof none);
			if (netHost(&g.net, netPort, g.netName, &none)) { fprintf(stderr, "rtsigh: cannot host a game: %s\n", g.net.error); return 1; }
			printf("network: hosting on port %d\n", netPort);
		} else {
			char host[256]; int port = netPort;
			netSplit(netJoinArg, host, sizeof host, &port);
			if (netJoin(&g.net, host, port, g.netName)) { fprintf(stderr, "rtsigh: cannot join %s: %s\n", netJoinArg, g.net.error); return 1; }
			printf("network: joining %s port %d\n", host, port);
		}
		menuLobbyOpen(&menu, netJoinArg != NULL);
		noIntro = 1;
	}
	menu.opt = &g.opt; g.menu = &menu;
	menu.lockStep = bot != NULL;
	if (!shot) {                                       /* shots use the defaults and save nothing */
		char od[400];
		platSaveDir(od, sizeof od);
		snprintf(menu.optPath, sizeof menu.optPath, "%soptions.cfg", od);
		if (!bot) findRemember(od, dir);              /* a start with no folder plays this one again */
		optionsLoad(&g.opt, menu.optPath);
		snprintf(netCfgPath, sizeof netCfgPath, "%snetwork.cfg", od);
		netCfgLoad(&menu);
	} else optionsDefault(&g.opt);
	if (g.netName[0]) snprintf(menu.netName, sizeof menu.netName, "%s", g.netName);   /* --name */
	if (!menu.netName[0]) snprintf(menu.netName, sizeof menu.netName, "Player");
	if (netJoinArg) snprintf(menu.netAddr, sizeof menu.netAddr, "%s", netJoinArg);   /* --join: shown, and there to try again */
	if (midiArg) { g.opt.v[OPT_MIDI] = 1; snprintf(g.opt.midiPort, sizeof g.opt.midiPort, "%s", midiArg); }
	/* the play screen's size: --size, else the setting; shots and bots keep the original's unless told
	 * (RTSIGH_BOT_SIZE=WxH tells a bot's engine without touching its script: the same test, larger) */
	if (bot && !sizeW && getenv("RTSIGH_BOT_SIZE") && sscanf(getenv("RTSIGH_BOT_SIZE"), "%dx%d", &sizeW, &sizeH) != 2) sizeW = sizeH = 0;
	g.W = sizeW ? sizeW : shot || bot ? SCREEN_W : g.opt.v[OPT_WIDTH];
	g.H = sizeW ? sizeH : shot || bot ? SCREEN_H : g.opt.v[OPT_HEIGHT];
	if (g.W < SCREEN_W) g.W = SCREEN_W;
	if (g.H < SCREEN_H) g.H = SCREEN_H;
	if (g.W > optionsMax(OPT_WIDTH)) g.W = optionsMax(OPT_WIDTH);
	if (g.H > optionsMax(OPT_HEIGHT)) g.H = optionsMax(OPT_HEIGHT);
	if ((g.W != SCREEN_W || g.H != SCREEN_H) &&
	    (gfxInit(&g.big, g.W, g.H) || gfxInit(&g.panel, SCREEN_W, SCREEN_H) || gfxInit(&g.chrome, SCREEN_W, SCREEN_H))) { fprintf(stderr, "rtsigh: out of memory\n"); return 1; }
#ifdef RTSIGH_SHOT
	if (shot && movieShot) {
		static Cinema cin;
		cinemaOpen(&cin, dir, &menu.r1, &menu.text);
		if (gfxInit(&screen, SCREEN_W, SCREEN_H)) return 1;
		if (cinemaStill(&cin, movieShot, movieFrame, &screen, movieFull, 1)) { fprintf(stderr, "rtsigh: cannot show %s\n", movieShot); return 1; }
		if (writeShot(shot, &screen, cin.pal)) { fprintf(stderr, "rtsigh: cannot write %s\n", shot); return 1; }
		printf("wrote %s (cinematic %s, picture %d)\n", shot, movieShot, movieFrame);
		gfxFree(&screen);
		return 0;
	}
	if (shot && menuShot) {
		Input mi; memset(&mi, 0, sizeof mi); mi.mx = shotMx; mi.my = shotMy;
		if (!strncmp(menuShot, "race", 4)) { menu.race = (menuShot[4] == ':' ? atoi(menuShot + 5) : 0) & 3; menu.screen = MENU_RACE; }
		else if (!strncmp(menuShot, "options", 7)) { menu.race = (menuShot[7] == ':' ? atoi(menuShot + 8) : 0) & 3; menu.screen = MENU_RACE; menuOptionsOpen(&menu, 0); }
		else if (!strncmp(menuShot, "sound", 5)) { menu.race = (menuShot[5] == ':' ? atoi(menuShot + 6) : 0) & 3; menu.screen = MENU_RACE; menuOptionsOpen(&menu, 1); }
		else if (!strcmp(menuShot, "list")) menu.screen = MENU_SCENARIOS;
		else if (!strncmp(menuShot, "setup", 5)) { menu.screen = MENU_SCENARIOS; menuSetupOpen(&menu, menuShot[5] == ':' ? atoi(menuShot + 6) : 0); }
		else if (!strncmp(menuShot, "ideology", 8)) { const char *c = strchr(menuShot + 8, ','); menu.race = (menuShot[8] == ':' ? atoi(menuShot + 9) : 0) & 3; menu.screen = MENU_RACE; menuShowScreen(&menu); menuPageOpen(&menu, MENU_PAGE_IDEOLOGY); if (c) menu.pageTop = atoi(c + 1); }
		else if (!strncmp(menuShot, "credits", 7)) { menuPageOpen(&menu, MENU_PAGE_CREDITS); if (menuShot[7] == ':') menu.creditY = atoi(menuShot + 8); }
		else if (!strncmp(menuShot, "team", 4)) { menuPageOpen(&menu, MENU_PAGE_CREDITS); if (menu.page) menu.page = MENU_PAGE_TEAM; if (menuShot[4] == ':') { mi.mx = atoi(menuShot + 5); mi.my = strchr(menuShot, ',') ? atoi(strchr(menuShot, ',') + 1) : 0; } }
		if (gfxInit(&screen, SCREEN_W, SCREEN_H)) return 1;
		menuShowScreen(&menu);
		menuDraw(&menu, &screen, &mi);
		if (writeShot(shot, &screen, menuPalette(&menu))) { fprintf(stderr, "rtsigh: cannot write %s\n", shot); return 1; }
		printf("wrote %s (menu)\n", shot);
		return 0;
	}
#endif
	if (builtR >= 0) {
		char exe[1024]; int id[4][10];
		snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
		if (ww1ExeMissionIds(exe, id)) { fprintf(stderr, "rtsigh: no built-in scenarios in this WW.EXE\n"); return 1; }
		g.slot = id[builtR][builtK] - 1;
	}
	if (g.slot >= 0) snprintf(g.map, sizeof g.map, "SCENARIO/LEVELS.DAT:%d", g.slot);
	else snprintf(g.map, sizeof g.map, "%s", map);
	if (gfxInit(&screen, SCREEN_W, SCREEN_H)) { fprintf(stderr, "rtsigh: out of memory\n"); return 1; }
	if (!fromMenu) {
	if (g.slot >= 0) {
		char exe[1024];
		snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
		hallInit(&g.hall, exe);
		if (hallShot >= 0 && g.slot >= 0 && g.slot < 28 && g.slot % 7) {             /* the last mission's units as they started, for the Hall */
			static World pw; static Sim ps; char pm[64];
			snprintf(pm, sizeof pm, "SCENARIO/LEVELS.DAT:%d", g.slot - 1);
			if (!worldLoadWW1(&pw, dir, pm, err, sizeof err) && !simInit(&ps, &pw, exe)) {
				hallAfterWin(&g.hall, &ps, PLAYER);
				for (i = 0; i < hallAdds; i++) { hallAdd(&g.hall); if (hallShot) hallChoose(&g.hall, i, 8); }
				simFree(&ps); worldFree(&pw);
			}
		}
	}
	if (loadFile ? loadGame(&g, loadFile, err, sizeof err) : startMap(&g, err, sizeof err)) { fprintf(stderr, "rtsigh: %s\n", err); return 1; }
	if (replayFile && replayOpen(&g, replayFile)) { fprintf(stderr, "rtsigh: %s is not a record\n", replayFile); return 1; }
	if (hallShot >= 0 && g.briefing && g.ck && g.ck < 7) g.hallState = hallShot;
	fogUpdate(&g.fog, &g.sim); applySight(&g);
	if (ax >= 0) { g.view.x = ax; g.view.y = ay; viewScroll(&g.view, &g.world, 0, 0); }
	else if (!loadFile) centreOnPlayer(&g);
	}

	if (shot) {
#ifdef RTSIGH_SHOT
		if (mvx >= 0) {
			for (i = 0; i < g.sim.nUnit; i++) g.sim.unit[i].selected = g.sim.unit[i].owner == PLAYER;
			simOrderMove(&g.sim, PLAYER, mvx, mvy);
		}
		if (attack) {                                   /* every own unit attacks the nearest other one */
			int best = -1; long bd = 0, cx = 0, cy = 0, n = 0;
			for (i = 0; i < g.sim.nUnit; i++)
				if (g.sim.unit[i].owner == PLAYER) { g.sim.unit[i].selected = 1; cx += g.sim.unit[i].sx; cy += g.sim.unit[i].sy; n++; }
			for (i = 0; n && i < g.sim.nUnit; i++) {
				const Unit *u = &g.sim.unit[i];
				long d = (u->sx - cx / n) * (u->sx - cx / n) + (u->sy - cy / n) * (u->sy - cy / n);
				if (u->owner != PLAYER && (best < 0 || d < bd)) { best = i; bd = d; }
			}
			if (best >= 0) {
				simOrderAttack(&g.sim, PLAYER, best);
				printf("attack: unit type %d (owner %d, hp %d) at square %d,%d\n", g.sim.unit[best].type,
				       g.sim.unit[best].owner, g.sim.unit[best].hp, g.sim.unit[best].sx, g.sim.unit[best].sy);
			}
		}
		if (pickB >= 0)
			for (i = 0; i < g.world.nThing && g.selB < 0; i++)
				if (g.world.thing[i].kind == THING_BUILDING && g.world.thing[i].owner == PLAYER && g.world.thing[i].type == pickB) g.selB = i;
		if (pick >= 0)
			for (i = 0; i < g.sim.nUnit; i++) g.sim.unit[i].selected = g.sim.unit[i].owner == PLAYER && g.sim.unit[i].type == pick;
		for (i = 0; i < ticks && !g.ended; i++) {
			if (g.victory.state == GAME_ON && g.sim.tick % SIM_HZ == 0) victoryStep(&g.victory, &g.sim, PLAYER);
			if (g.victory.state != GAME_ON && g.sim.tick - g.victory.endTick >= END_DELAY) {
				endScreen(&g, g.victory.state);
				printf("game %s at tick %u (%u.%u min)\n", g.ended == GAME_WON ? "won" : "lost", g.victory.endTick, (g.victory.endTick + 3 * SIM_HZ) / (60 * SIM_HZ), (g.victory.endTick + 3 * SIM_HZ) / (6 * SIM_HZ) % 10);   /* no floats: the V4's C library prints none without a maths library */
				break;
			}
			gameStep(&g);
			if (g.sim.tick % FOG_EVERY == 0) { fogUpdate(&g.fog, &g.sim); applySight(&g); }
		}
		fogUpdate(&g.fog, &g.sim); applySight(&g);
		if (bar && (i = firstSelected(&g)) >= 0) {
			Thing *th = &g.world.thing[g.sim.unit[i].thing];
			uiBarOpen(&g.ui, &g.sim, i, g.view.screen.x0 - g.view.x + th->x, g.view.screen.y0 - g.view.y + th->y, g.view.screen);
			g.ui.hint = CMD_MOVE;
			if (row >= 0) command(&g, row);
		}
		if (!briefShot) g.briefing = g.brief2 = 0;
		if (helpShot >= 0) { g.briefing = 0; uiHelpOpen(&g.ui, &g.world); if (helpShot > 0) { uiHelpStep(&g.ui, &g.world, helpShot - 1405); } }
		if (gmenuShot >= 0) { g.briefing = 0; g.gmenu = 1; g.gask = gmenuShot; }
		if (gmenuShot == 1) { g.gmenu = 0; g.gask = 0; uiOptionsOpen(&g.ui, &g.world, &g.opt, NULL, 0); }   /* 1: the options panel */
		if (gmenuShot == 2) { g.gmenu = 0; g.gask = 0; uiOptionsOpen(&g.ui, &g.world, &g.opt, NULL, 1); }   /* 2: the sound panel */
		if ((gmenuShot == 1 || gmenuShot == 2) && g.two) ui2OptionsDress(&g.ui2, &g.world, &g.ui.opt);
		if (endWant) {
			endScreen(&g, endWant);
			if (endStats[0] >= 0) memcpy(g.endStat, endStats, sizeof g.endStat);
		}
		{
			Surface *drawn;
			if (shotMx >= 0) { Input fake; memset(&fake, 0, sizeof fake); fake.mx = shotMx; fake.my = shotMy; fake.mouseIn = 1; drawn = draw(&g, &screen, &fake); }
			else drawn = draw(&g, &screen, NULL);
			if (drawn != &screen) { gfxFree(&screen); screen = *drawn; memset(drawn, 0, sizeof *drawn); }   /* the larger play screen */
		}
		if (writeShot(shot, &screen, g.briefing ? g.briefPalette : g.carryUp ? g.heroPal : g.ended && !g.ask2 ? g.endPalette : g.world.palette)) { fprintf(stderr, "rtsigh: cannot write %s\n", shot); return 1; }
		{
			int hid = 0;
			for (i = 0; i < g.sim.nUnit; i++) hid += g.world.thing[g.sim.unit[i].thing].hidden;
			printf("%s: %s, view at %d,%d, %d things, %d units (%d out of sight), tick %u\n", shot, g.world.title,
			       g.view.x, g.view.y, g.world.nThing, g.sim.nUnit, hid, g.sim.tick);
			printf("combat: %u shots, %u hits, %u misses, %u deaths\n", g.sim.shots, g.sim.hits, g.sim.misses, g.sim.deaths);
		}
		for (i = 0; i < g.sim.nUnit; i++) {
			const Unit *u = &g.sim.unit[i];
			if (u->owner == PLAYER || u->state != UNIT_ALIVE || u->hp < g.sim.stats[u->type].hp)
				printf("  %s unit type %d owner %d hp %d speed %d frame %d%s at square %d,%d (%d,%d px) path %d\n", u->state == UNIT_ALIVE ? "alive" : u->state == UNIT_DYING ? "fallen" : "gone", u->type, u->owner, u->hp,
				       g.sim.stats[u->type].speed, g.world.thing[u->thing].frame, g.world.thing[u->thing].mirror ? "m" : "", (u->x >> 8) / WORLD_SQ, (u->y >> 8) / WORLD_SQ, u->x >> 8, u->y >> 8, u->npath);
		}
		endMap(&g); gfxFree(&screen);
		return 0;
#else
		fprintf(stderr, "rtsigh: built without --shot\n");
		return 1;
#endif
	}

	if (!scale) scale = g.big.px ? 8 : 2;               /* the window: twice the original's size; a larger play screen as many times as the display has room for */
	if (!bot && platInit(g.W, g.H, scale, "RTSigh")) { fprintf(stderr, "rtsigh: cannot open a window\n"); return 1; }
	{	/* the sizes the options offer: the system's own screen modes where it has a fixed set, else by the display's size */
		static short modes[32][2]; int dw, dh, nm = bot ? 0 : platModes(modes, 32);
		if (nm) { int k; optPanelSizeList((const short (*)[2])modes, nm); printf("rtsigh: screen modes:"); for (k = 0; k < nm; k++) printf(" %dx%d", modes[k][0], modes[k][1]); printf("\n"); }
		else if (!bot && platDisplaySize(&dw, &dh)) optPanelSizes(dw, dh);
	}
	if (!bot) {
		noVsync = vsyncArg >= 0 ? !vsyncArg : !g.opt.v[OPT_VSYNC];
		if (noVsync) platVsync(0);
		if (fullArg || g.opt.v[OPT_FULLSCREEN]) platFullscreen(1);
		{                                                /* the window's icon: the game's own, from its program */
			static PeIcon ic;
			char exe[1100];
			snprintf(exe, sizeof exe, "%s/WARWIND2.EXE", dir);
			if (peIconRead(exe, &ic)) { snprintf(exe, sizeof exe, "%s/WW.EXE", dir); if (peIconRead(exe, &ic)) ic.w = 0; }
			if (ic.w) platIcon(ic.px, ic.w, ic.h, ic.rgb);
		}
	}
	if (bot) { static Sound quiet; soundOpenQuiet(&quiet, dir); g.snd = botSnd = &quiet; }   /* no device: the effects asked for go into the reports */
	if (!bot && !editorOnly) openSound(&g, dir);         /* started as the editor: only when a map is tried */
	memset(&in, 0, sizeof in);
	cinemaOpen(&g.cin, dir, &menu.r1, &menu.text);
	{
		char od[400];
		platSaveDir(od, sizeof od);
		snprintf(g.earnedPath, sizeof g.earnedPath, "%searned.cfg", od);
		earnedLoad(&g);
	}
	if (fromMenu && !bot && !noIntro) {                /* the game opens with its two (WW.EXE 0x478784); War Wind II with its one (0x47bd30, 0x47c4c0) */
		optPanelGame(menu.two ? 2 : 1);
		if (menu.two) { snprintf(g.movie[0], sizeof g.movie[0], "VIDS/CINE/WW2OPEN.SMK"); g.nmovie = 1; }
		else { snprintf(g.movie[0], sizeof g.movie[0], "OPEN/LOGOS"); snprintf(g.movie[1], sizeof g.movie[1], "OPEN/WWOPEN"); g.nmovie = 2; }
		moviesPlay(&g, &screen, &in);
	}
	for (;;) {
		if (fromMenu && g.exitAll) break;
		if (fromMenu) {                                 /* the menus, until a game is chosen */
			int r = tryBack || editorFirst ? MENU_EDITOR : MENU_STAY;   /* a map tried from the editor: back to the editor */
			editorFirst = 0;
			if (g.net.role == NET_OFF) menu.net = 0;          /* a network game ended: this machine's own menus again */
			menuShowScreen(&menu);
			setPalette(menuPalette(&menu));
			if (g.snd) { int e; for (e = 0; e < 21; e++) soundStop(g.snd, 86 + e); g.loops = 0; }   /* nothing of the game sounds on in the menus */
			if (bot && botOwed) { menuDraw(&menu, &screen, &in); botAfterFrame(&g, &menu, &screen); }   /* a command that left the game ends here */
			while (r == MENU_STAY) {
				if (bot) { if (botPoll(bot, &in)) botOwed = 1; } else platPoll(&in);
				r = menuStep(&menu, &in);
				if (r == MENU_NET_HOST || r == MENU_NET_JOIN) { netFromMenu(&g, &menu, r, netPort); r = MENU_STAY; }
				if (r == MENU_STAY && lobbyFrame(&g, &menu)) r = MENU_SCENARIO;   /* network play: the host began the game */
				if (menu.sfx) { if (g.snd) soundPlay(g.snd, menu.sfx); menu.sfx = 0; }
				if (menu.wantMovie) {
					if (menu.wantMovie == 1 && menu.two) { snprintf(g.movie[0], sizeof g.movie[0], "VIDS/CINE/WW2OPEN.SMK"); g.nmovie = 1; }   /* 0x424610 case 5 */
					else if (menu.wantMovie == 1) { snprintf(g.movie[0], sizeof g.movie[0], "OPEN/LOGOS"); snprintf(g.movie[1], sizeof g.movie[1], "OPEN/WWOPEN"); g.nmovie = 2; }
					else if (menu.two) movieEarned2(&g, menu.race + 1);
					else movieEarned(&g, menu.race);
					menu.wantMovie = 0;
					if (g.nmovie) { moviesPlay(&g, &screen, &in); setPalette(menuPalette(&menu)); if (g.exitAll) r = MENU_QUIT; }
				}
				if (menu.palChanged) { setPalette(menuPalette(&menu)); menu.palChanged = 0; }
				if (bot && bot->quit) r = MENU_QUIT;
				soundFollow(&g, menu.page >= MENU_PAGE_CREDITS ? 2 : 1);
				in.pressed = in.released = 0; in.ntext = 0; in.ntyped = 0; memset(in.hit, 0, sizeof in.hit);
				ourSettings(&g, vsyncArg, &noVsync);
				menuDraw(&menu, &screen, &in);
				if (bot) { if (r == MENU_STAY) botAfterFrame(&g, &menu, &screen); }
				else { pointerShow(&menu.r1, menu.two ? 605 : 189); platPresent(&screen); platSleep(15); }
			}
			if (r == MENU_QUIT) break;
			if (r == MENU_EDITOR) {                       /* the map editor, until it is left (editor.c) */
				static Editor ed;
				char own[400];
				platSaveDir(own, sizeof own);
				int tried = 0;
				if (editorOpen(&ed, dir, menu.two, own, &menu.r1, menuPalette(&menu))) { fprintf(stderr, "rtsigh: the editor found no maps\n"); editorClose(&ed); tryBack = 0; continue; }
				if (tryBack) { editorOpenPath(&ed, tryPath); tryBack = 0; }
				if (bot && botOwed) {                     /* the command that opened it ends here, before the next is read */
					if (ed.palChanged) { setPalette(editorPalette(&ed)); ed.palChanged = 0; }
					editorDraw(&ed, &screen, &in);
					botOwed = 0; botReportEditor(&ed);
				}
				for (;;) {
					int leave;
					if (bot) { if (botPoll(bot, &in)) botOwed = 1; if (bot->quit) in.quit = 1; } else platPoll(&in);
					if (in.quit) { g.exitAll = 1; break; }
					{
						int er = editorStep(&ed, &in);
						leave = er == EDITOR_LEAVE;
						if (er == EDITOR_TRY) { snprintf(tryPath, sizeof tryPath, "%s", ed.savePath); tried = leave = 1; }
					}
					if (ed.palChanged) { setPalette(editorPalette(&ed)); ed.palChanged = 0; }
					in.pressed = in.released = 0; in.ntext = 0; in.ntyped = 0; memset(in.hit, 0, sizeof in.hit);
					editorDraw(&ed, &screen, &in);
					if (!bot) pointerShow(&menu.r1, menu.two ? 605 : 189);
					if (bot) {
#ifdef RTSIGH_SHOT
						if (bot->shot[0]) { if (botPal && writeShot(bot->shot, &screen, botPal)) fprintf(stderr, "rtsigh: cannot write %s\n", bot->shot); bot->shot[0] = 0; }
#endif
						if (botOwed && !leave) { botOwed = 0; botReportEditor(&ed); }
					} else { platPresent(&screen); platSleep(15); }
					if (leave) break;
				}
				editorClose(&ed);
				menuOwnMaps(&menu, own);                  /* a map saved in it is on the list */
				if (!tried && editorOnly) break;          /* started as the editor: leaving it quits */
				if (!tried) continue;
				if (!g.snd && !bot) openSound(&g, dir);
				r = MENU_TRY;
			}
			endMap(&g);
			memset(in.hit, 0, sizeof in.hit); in.ntyped = in.ntext = 0;
			snprintf(g.clanBuf, sizeof g.clanBuf, "%s", menu.clan); g.clan = g.clanBuf;
			g.slot = -1; g.carried = -1; g.quit = 0; g.hallState = -1; g.heroesIn = 0; g.carry2 = 0; g.tag[0] = 0; g.setup = 0; thePlayer = 1;
			memset(&g.hall, 0, sizeof g.hall);
			if (r == MENU_LOAD) {
				quickPath(g.loadPath, sizeof g.loadPath);
				if (loadGame(&g, g.loadPath, err, sizeof err)) { fprintf(stderr, "rtsigh: %s\n", err); continue; }
			} else {
				if (menu.two && (r == MENU_CAMPAIGN || r == MENU_TUTORIAL)) {   /* War Wind II: a campaign's first map (0x4c617c), or the first tutorial (0x4c6280) */
					snprintf(g.map, sizeof g.map, "SCENARIO/LEVELS/LEVELS.DAT:%d", r == MENU_TUTORIAL ? 48 : menu.race * 12);
				} else if (r == MENU_CAMPAIGN || r == MENU_BUILTIN) {
					char exe[1024]; int id[4][10];
					g.slot = menu.race * 7;
					snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
					if (r == MENU_BUILTIN) {                  /* the next of the race's three, by WW.EXE's stored value (0x46edc8): 0 or 7 the first, 1 the second, 3 the third */
						int k = g.builtIn == 1 ? 8 : g.builtIn == 3 ? 9 : 7;
						if (ww1ExeMissionIds(exe, id)) { fprintf(stderr, "rtsigh: no built-in scenarios in this WW.EXE\n"); continue; }
						g.slot = id[menu.race & 3][k] - 1;
						g.builtIn = k == 7 ? 1 : k == 8 ? 3 : 7;
						earnedSave(&g);
					}
					hallInit(&g.hall, exe);
					snprintf(g.map, sizeof g.map, "SCENARIO/LEVELS.DAT:%d", g.slot);
				} else if (r == MENU_TRY) {               /* the editor's map: its scenario is found by its path (the first slot a person may take) */
					snprintf(g.map, sizeof g.map, "%s", tryPath);
					tryBack = 1;
				} else {                                  /* a scenario, as set up */
					snprintf(g.map, sizeof g.map, "%s", menu.map);
					snprintf(g.tag, sizeof g.tag, "%s", menu.sc.tag); g.setup = 1; thePlayer = menu.me;
					memcpy(g.who, menu.who, sizeof g.who); memcpy(g.srace, menu.srace, sizeof g.srace);
				}
				if (g.net.role == NET_HOST) lobbyPublish(&g, &menu);   /* the set-up as started */
				if (startMap(&g, err, sizeof err)) { fprintf(stderr, "rtsigh: %s\n", err); continue; }
				if (g.net.role == NET_HOST) { netStart(&g.net, gameData(&g)); printf("network: the game begins\n"); }
				else if (g.net.role == NET_CLIENT && netCheckData(&g.net, gameData(&g))) { printf("network: %s\n", g.net.error); snprintf(menu.netLine, sizeof menu.netLine, "%s", g.net.error); endMap(&g); continue; }
				fogUpdate(&g.fog, &g.sim); applySight(&g); centreOnPlayer(&g);
			}
		}
		setPalette(g.briefing ? g.briefPalette : g.world.palette);
		next = platMillis();
		if (bot && botOwed) botAfterFrame(&g, NULL, draw(&g, &screen, &in));   /* a command that started this game ends here */
		while (!g.quit) {
			uint32_t now; int stepped = 0;
			if (g.net.role != NET_OFF) netPoll(&g.net);
			if (bot) {
				if (!botPlayFrames++) { botPlayStart = lapAt = platMillis(); lapOn = getenv("RTSIGH_TIME") != NULL; }
				lap(5);
				if (botPoll(bot, &in)) botOwed = 1;
				if (bot->set[0] && g.mapOn) {                /* the bots' shortcuts (bot.h) */
					static const char *const tests[] = { "res", "inf", "quick", "inn", "disc", "but", "unit", "magic", "hp", "harm", "give", "hurt" };   /* order.h's TEST_, in order */
					static const int testOf[] = { TEST_RES, TEST_INF, TEST_QUICK, TEST_INN, TEST_DISC, TEST_BUT, TEST_UNIT, TEST_MAGIC, TEST_HP, TEST_HARM, TEST_GIVE, TEST_HURT };
					int k, done = 0;
					for (k = 0; k < (int)(sizeof tests / sizeof *tests) && !done; k++)
						if (!strcmp(bot->set, tests[k])) {          /* the game's state: an order, so a record of the bots' game replays */
							Order o; orderStart(&g, &o, ORD_TEST, -1); o.a[0] = testOf[k]; o.a[1] = (int32_t)bot->setTo; done = 1;
							if (give(&g, &o, REP_NONE) < 0 && (testOf[k] == TEST_GIVE || testOf[k] == TEST_UNIT)) snprintf(bot->error, sizeof bot->error, "%s %ld", tests[k], bot->setTo);
						}
					if (done) ;
					else if (!strcmp(bot->set, "pause")) g.paused = bot->setTo != 0;
					else if (!strcmp(bot->set, "autobar")) g.autoOff = bot->setTo == 0;   /* the bar on selecting (off in bot mode unless asked for) */
					else if (!strcmp(bot->set, "time")) { botPlayFrames = 0; memset(lapMs, 0, sizeof lapMs); }   /* RTSIGH_TIME counts from the next frame */
					else if (!strcmp(bot->set, "seen")) { memset(g.fog.explored, 1, (size_t)g.fog.gw * (size_t)g.fog.gh); g.fog.seen++; }   /* the whole map explored: buildings may be placed anywhere open */
					else if (!strcmp(bot->set, "msg")) g.ui.msgTicks = 0;
					else if (!strcmp(bot->set, "play")) aiTakeOver(&g.ai, &g.sim, PLAYER);   /* the computer plays our side too (films of play; not in a record) */   /* the message on screen away, so the next is the next order's */
					else snprintf(bot->error, sizeof bot->error, "set %.100s", bot->set);
				}
				bot->set[0] = 0;
				if (bot->look) { bot->look = 0; if (g.mapOn) centreView(&g, bot->lookX * WORLD_SQ + WORLD_SQ / 2, bot->lookY * WORLD_SQ + WORLD_SQ / 2); }
				step(&g, &in); stepped = 1;
				if (g.mapOn && !g.quit && g.sim.tick % 10 == 0 && !botBad[0]) {   /* the rules, a few times a second */
					const char *broken = auditStep(&botAudit, &g.sim);
					if (broken) snprintf(botBad, sizeof botBad, "%s", broken);
				}
			}
			else {
				platPoll(&in);
				now = platMillis();
				while ((int32_t)(now - next) >= 0 && !g.quit) { step(&g, &in); next += TICK_MS; stepped = 1; }
			}
			if (g.nmovie) { moviesPlay(&g, &screen, &in); g.newPalette = 1; next = platMillis(); }
			soundFollow(&g, 0);
			if (!bot) pointerShow(&menu.r1, menu.two ? 605 : 185 + (g.ui.race & 3));   /* WW.EXE: 185 + the race (0x4b342e); War Wind II's in play not read yet */
			if (stepped) { in.ntext = 0; memset(in.hit, 0, sizeof in.hit); }   /* typed text and key taps wait for a step to read them: a screen faster than the game dropped letters (reported 2026-12); a tap once read is done with (the platform holds a quickly tapped key down until then) */
			if (g.wantLoad && g.net.role != NET_OFF) { g.wantLoad = 0; uiMessageText(&g.ui, "No loading in a network game."); }   /* ours */
			if (g.wantLoad) {                               /* a saved game: checked before the game under way goes */
				SaveInfo info; static Hall probe;
				g.wantLoad = 0;
				if (saveReadInfo(g.loadPath, &info, &probe)) { snprintf(g.ui.msg, sizeof g.ui.msg, "No saved game to load."); g.ui.msgTicks = UI_MSG_TICKS; }
				else {
					endMap(&g);
					if (loadGame(&g, g.loadPath, err, sizeof err)) { fprintf(stderr, "rtsigh: %s\n", err); break; }
					g.newPalette = 1;
				}
			}
			if (g.next == 3) g.quit = 1;
			else if (g.next) {                              /* the next campaign mission, or this one again */
				if (g.two) {
					if (g.next == 1) { hallAfterWin2(&g.hall, &g.sim, PLAYER, (g.level2 - 1) / 12 + 1); g.carry2 = 1; }   /* the leaders as they are, and who may be kept (0x45afe0, 0x459170) */
					if (g.next != 4) snprintf(g.map, sizeof g.map, "SCENARIO/LEVELS/LEVELS.DAT:%d", (g.next == 1 ? g.nextLevel2 : g.level2) - 1);
					g.heroesIn = 0;
				}
				else {
					if (g.next == 1) { g.slot++; g.carried = g.sim.influence[PLAYER]; hallAfterWin(&g.hall, &g.sim, PLAYER); }
					if (g.next != 4) snprintf(g.map, sizeof g.map, "SCENARIO/LEVELS.DAT:%d", g.slot);   /* 4: restart this map */
				}
				endMap(&g);
				if (startMap(&g, err, sizeof err)) { fprintf(stderr, "rtsigh: %s\n", err); break; }
				if (g.briefing && g.ck && g.ck < 7) g.hallState = 0;   /* the Hall comes before the briefing */
				if (g.two && g.level2 && g.carry2) {            /* War Wind II: asked only where there is something to choose */
					if (g.hall.nLead > 1 || (carryLimit(&g) > 0 && (hallCount(&g.hall) || g.hall.ncand))) {   /* ours: the game shows the screen after every win */
						const D3gr *p = worldSet(&g.world, 0, 0);
						int i;
						g.carryUp = 1; g.newPalette = 1;
						ui2HeroesInit(&g.heroes, carryLimit(&g), g.level2);
						for (i = 0; i < 768; i++) g.heroPal[i] = p && p->palette ? (uint8_t)(p->palette[i] << 2) : g.world.palette[i];   /* RES.001 0 (0x45fec0) */
					}
					else carryDone(&g);
				}
			}
			if (bot && g.quit && fromMenu && !g.exitAll && !in.quit) continue;   /* the bot's answer comes from the menu it leads to, not from the game just left */
			if (g.newPalette) { setPalette(g.briefing ? g.briefPalette : g.carryUp ? g.heroPal : g.ended && !g.ask2 ? g.endPalette : g.world.palette); g.newPalette = 0; }
			ourSettings(&g, vsyncArg, &noVsync);
			{
				Surface *drawn;
				lap(0);
				drawn = draw(&g, &screen, &in);
				lap(4);
				if (bot) { botAfterFrame(&g, NULL, drawn); continue; }
				platPresent(drawn);
			}
			now = platMillis();
			if ((int32_t)(next - now) > 0) platSleep(noVsync || next - now <= 5 ? next - now : 5);   /* without vsync: one picture a step */
		}

		endMap(&g);
		if (!fromMenu || in.quit || g.exitAll) break;
		g.quit = 0;
	}
	if (g.net.role != NET_OFF) netLeave(&g.net);
	midiClose(&g.midi);
	if (bot && botPlayFrames && getenv("RTSIGH_TIME"))      /* what a frame of play costs here (game step and picture, nothing shown) */
	{
		int k;
		printf("rtsigh: %lu frames of play in %lu ms\n", botPlayFrames, (unsigned long)(platMillis() - botPlayStart));   /* with the bot's reports: AROS's shell does not redirect the error stream */
		for (k = 0; k < LAPS; k++) printf("rtsigh:   %s %lu ms\n", lapName[k], (unsigned long)lapMs[k]);
	}
	if (!bot) platQuit();
	if (fromMenu) menuFree(&menu);
	gfxFree(&screen);
	return 0;
}
