/* The in-game interface of War Wind 1, drawn from the game's own pictures: the race's sidebar and
 * bottom bar (RES.001 193 + race, each frame placed at its screen position), the leader's and the
 * selected unit's portraits (211 + race, frame = rank - 1), the selected unit's name and health,
 * and the resource counter (font 245). Positions as measured in the running game, see
 * docs/formats.md. */
#ifndef UI_H
#define UI_H
#include "gfx.h"
#include "world.h"
#include "sim.h"
#include "optpanel.h"

#define UI_VIEW_W 518                  /* the map view: the sidebar starts here */
#define UI_VIEW_H 453                  /* and the bottom bar here */
#define UI_MINIMAP ((Rect){ 530, 136, 626, 232 })

/* Commands, numbered as their hint strings in RES.000 (2 + 75 * race + command). */
enum { CMD_MOVE = 0, CMD_ATTACK = 1, CMD_STOP = 2, CMD_BUILD = 3, CMD_DROP = 4, CMD_UNLOAD = 5, CMD_GROUP = 6,
       CMD_SPELL = 7, CMD_BATTLECRY = 8, CMD_INFLUENCE = 9, CMD_WORKLAND = 10, CMD_REPAIR = 11, CMD_TAKERES = 12, CMD_RETURN = 13,
       CMD_RESEARCH = 14, CMD_BIO = 15, CMD_TRAIN = 16, CMD_SENDAWAY = 17, CMD_HIRE = 18, CMD_TREAT = 19, CMD_OPTIONS = 21, CMD_RECRUIT = 23, CMD_LEARN = 24,
       CMD_BUILDING = 25,              /* + the race's building 0-5: Courthouse ... Arcanery */
       CMD_MINE = 31, CMD_SOLIDWALL = 32, CMD_OFFWALL = 33, CMD_ROCKROAD = 34, CMD_PAVEDROAD = 35, CMD_BRIDGE = 39,
       CMD_TRUCK = 36, CMD_BARGE = 37, CMD_CRUISER = 38, CMD_SCOUTDRONE = 40, CMD_ATTACKDRONE = 41,
       CMD_SPELLS = 42,                /* + spell 0-19: Clairvoyance ... Summoning */
       CMD_UPGRADES = 62,              /* + kind 0-4: Strength, Stealth, Vision, Speed, Resilience */
       CMD_TRAINWARRIOR = 67, CMD_TRAINSCOUT = 68, CMD_TRAINMAGE = 69, CMD_TRAINADV = 70,
       CMD_RECRUITS = 71,              /* + 0-3: War (pamphlets for mercenaries), Balanced (all are welcome), Hero, Normal (laborers wanted) */
       CMD_COUNT = 75 };
#define UI_BARMAX 16

typedef struct {                       /* a unit's command bar, open beside it on the map */
	int open, unit, n;
	int cmd[UI_BARMAX];
	int x, y;                          /* screen position of the first icon */
	int left;                          /* opened to the unit's left */
	int sub, nsub, subcmd[UI_BARMAX], subx, suby;   /* a row under it (Build, training), when open */
	int from;                          /* the bar command that opened that row */
	int viewBottom;                    /* the map view's bottom: a row that won't fit under opens above */
	int viewLeft, viewRight;           /* and its sides: a row is kept between them */
	int strip;                         /* ours: in the bottom bar, for the selection (OPT_AUTOBAR), not beside the unit */
} UiBar;

typedef struct {
	int race, player;                          /* 0 Tha'Roon, 1 Obblinox, 2 Eaggra, 3 Shama'Li */
	int lineEnd;                       /* where the hint drawn in the bottom bar ends (0: none), so nothing else is written over it */
	int oy;                            /* a larger play screen: how far down the bottom bar (the hint line) has moved */
	Res text;                          /* RES.000: the game's strings (unit names) */
	Res menus;                         /* RES.004: full-screen pictures (the end screens) */
	D3gr optKit; int optKitOk;         /* RES.004 10 + race: the options panel's buttons in play */
	OptPanel opt;                      /* the options panel over the game */
	D3gr end; int endOk;               /* the end screen's picture, when loaded */
	D3gr kit; int kitOk;               /* the campaign screens: the race's menu kit (RES.004 entry = race) */
	D3gr buttons; int buttonsOk;       /* and their shared buttons (RES.004 entry 4) */
	char *brief; int briefLines, briefTop; uint8_t briefFill, hallBar, hallPick, hallEdge;
	int16_t labelX[84], labelY[84]; int labelsOk;   /* the campaign maps' place names, 3 per mission (WW.EXE) */   /* the briefing text, wrapped (lines split by 0), and the first line shown */
	uint8_t health, mana;              /* colours of the health and mana bars */
	UiBar bar;
	int hint;                          /* command whose name the hint line shows, -1 none */
	int selLine;                       /* RES.000 string the hint line shows when no command's is due: the selected building's own line; -1 none */
	char hire[64];                     /* the Hire hint of the open bar's recruit: "Hire NAME (nR)" */
	char msg[256]; int msgTicks;        /* a message at the top left of the view, and steps left */
	/* the help (F1): the page shown (a RES.000 string), the pages come from, its lines and links */
	int info;                          /* the unit's numbers are shown in place of its picture (right button held on it) */
	int list;                          /* 1 the Inn list, 2 the projects, over the minimap while held */
	int helpOn, helpPage, helpStack[32], helpDepth, helpLines, nHelpLink;
	char helpText[6144];               /* the lines, each ended by 0 */
	struct { int16_t line, x0, x1; int16_t page; } helpLink[64];
	D3gr helpPic; int helpPicOk;       /* a picture page's picture (RES.004) */
} Ui;

/* dir: the War Wind folder. The race is the one most of the player's units belong to. */
int  uiInit(Ui *ui, const char *dir, World *w, const Sim *s, int player);
void uiFree(Ui *ui);
/* Everything but the minimap, which is drawn into UI_MINIMAP afterwards. sel: the unit whose
 * panel is shown, or -1. */
/* sel: the selected unit, or -1; selB: else the selected building (a thing), or -1. */
void uiDraw(Ui *ui, World *w, const Sim *s, int sel, int selB, long resources, Surface *out);
/* Text in the race's font, centred on x; y is the top of the line. */
void uiTextCentred(Ui *ui, World *w, Surface *out, int x, int y, const char *str);
/* Opens unit u's command bar; sqx, sqy: the screen position of the top-left of its square;
 * view: the map view's rectangle, which the bar stays inside. */
void uiBarOpen(Ui *ui, const Sim *s, int u, int sqx, int sqy, Rect view);
/* Opens the Build row under the open bar. */
void uiBuildRow(Ui *ui, const Sim *s);   /* leaves out what the mission forbids */
/* Opens a row of cmds (in order from the unit outwards) under the bar, by its command `from`. */
void uiSubRow(Ui *ui, int from, const int *cmds, int n);
/* Shows one of the race's messages at the top left of the view for a few seconds (seen): 0 "You
 * need more resources.", 1 + building role "You need to build a ...". */
enum { UI_MSG_RESOURCES = 0, UI_MSG_BUILD = 1, UI_MSG_UNIT = 7, UI_MSG_BUILDER = 15,
       UI_MSG_RESEARCH_ARCANERY = 23, UI_MSG_RESEARCH_TECH = 24 };   /* + place in the unit lists: ranks 2, 3, 5-10 */
void uiMessage(Ui *ui, int k);
/* Any RES.000 string as the message. */
#define UI_STR_BUILD_RESOURCES 926     /* "More resources needed to construct buildings." */
void uiMessageString(Ui *ui, int index);
void uiMessageText(Ui *ui, const char *text);
void uiMessageNumbers(Ui *ui, int index, int a, int b);   /* our own words (the engine's additions) */
void uiLine(Ui *ui, World *w, Surface *out, const char *text);
void uiTextAt(Ui *ui, World *w, Surface *out, int x, int y, const char *text);
/* Words in any of the games' fonts: x is the pen's place; the width they take. */
void uiGlyphs(const D3gr *font, Surface *out, int x, int y, const char *str);
int  uiGlyphsWidth(const D3gr *font, const char *str);   /* a line of text in the hint line's place */
#define UI_MSG_TICKS (5 * SIM_HZ)      /* how long it stays (seen: at least 4 s; assumed 5) */
/* The command of the icon at screen (x, y) on the open bar, or -1. */
/* Ctrl + right click (the help): the open bar keeps only the commands every selected unit of the
 * bar's owner has. */
void uiBarShare(Ui *ui, const Sim *s);
int  uiBarAt(const Ui *ui, int x, int y);
/* The bar and the hint line; mx, my: the mouse, for the highlighted icon. */
void uiDrawBar(Ui *ui, World *w, Surface *out, int mx, int my);
/* The Inn list or the projects (ui->list) over the minimap's place; call after the minimap. */
void uiListDraw(Ui *ui, World *w, const Sim *s, Surface *out);
#define UI_INFO_SPOT ((Rect){ 531, 302, 586, 373 })    /* WW.EXE: right button held here shows the unit's numbers */
#define UI_INN_BUTTON ((Rect){ 588, 237, 627, 276 })
#define UI_PROJECTS_BUTTON ((Rect){ 531, 237, 570, 276 })
/* The command a key letter (a-z) gives the unit's bar, or -1. */
int  uiCommandKey(Ui *ui, const Sim *s, int u, char key);
/* The end of a game (seen on the Tha'Roon victory): the race's picture, RES.004 19 + race for a
 * victory and 27 + race for a defeat (assumed from the pictures), with its own palette (15 + race,
 * 23 + race; 8-bit RGB into pal), "Victory" or "Defeat" and six counts in the race's font. 0 if
 * the picture was found. stat: resources, units in the clan, remaining, lost, buildings
 * finished, units destroyed. */
int  uiEndOpen(Ui *ui, int won, uint8_t pal[768]);
/* The game's help (F1): the contents page, links to topics, pages of text and the unit pages over
 * their pictures (RES.000 1405 on, the link list 1643 and the picture list 1644). The game waits
 * while it is open. uiHelpClick: a left press at x, y (a link, the tick, up / down, back);
 * uiHelpStep: -1 the page before, 1 the next, 0 back. Both return 0 once it has closed. */
void uiHelpOpen(Ui *ui, World *w);
void uiHelpClose(Ui *ui);
int  uiHelpClick(Ui *ui, World *w, int x, int y);
int  uiHelpStep(Ui *ui, World *w, int dir);
void uiHelpDraw(Ui *ui, World *w, Surface *out, int mx, int my, int held);

/* The briefing before a campaign mission (seen on Tha'Roon 1 and Obblinox 1): the race's
 * menu kit, the text with the clan's name, Accept and Back. pal: the menu palette. */
int  uiBriefingOpen(Ui *ui, World *w, int race, int k, const char *clan, uint8_t pal[768]);   /* k: 0-6 the missions, 7-9 the built-in scenarios */
void uiBriefingDraw(Ui *ui, World *w, Surface *out, int mx, int my, int held);   /* held: left button down */
enum { BRIEF_NONE, BRIEF_ACCEPT, BRIEF_BACK, BRIEF_UP, BRIEF_DOWN };
int  uiBriefingAt(const Ui *ui, int x, int y);      /* which button is at x, y */
void uiBriefingScroll(Ui *ui, int lines);
void uiEndDraw(Ui *ui, World *w, Surface *out, int won, const long stat[6]);
/* The Hall of Heroes (seen after Tha'Roon 1; the briefing must be open, for the kit and palette):
 * pick == 0 adding units, 1 choosing them for the next mission (mission: its number 1-7). */
struct Hall;
enum { HALL_NONE, HALL_PREV, HALL_NEXT, HALL_ADD, HALL_ACCEPT, HALL_BACK, HALL_LOAD, HALL_SAVE, HALL_SLOT0 };
/* The game menu Escape opens in play (seen in Tha'Roon 1), and its Yes/No questions. Lines: */
#define GM_DISPLAY 100                 /* ours: the game menu's line that opens the options' display page (War Wind) */
enum { GM_SAVE, GM_LOAD, GM_SOUND, GM_OPTIONS, GM_RESTART, GM_GOAL, GM_MAINMENU, GM_RESUME, GM_QUIT, GM_LINES,
       GM_YES = 100, GM_NO };
/* ask: 0 the menu, else the question's string (RES.000 1053 main menu, 1054 quit, 1055 restart) */
/* Change game options from the game menu: the options panel at 144 with the race's art. */
void uiOptionsOpen(Ui *ui, World *w, Options *o, const char *path, int sound);   /* sound: the sound panel */
void uiGameMenuDraw(Ui *ui, World *w, Surface *out, int ask, int mx, int my);
int  uiGameMenuAt(const Ui *ui, int ask, int x, int y);   /* a line, GM_YES, GM_NO or -1 */
int  uiHallAt(int pick, int x, int y);              /* HALL_SLOT0 + k for slot k */
void uiHallDraw(Ui *ui, World *w, const Sim *s, Surface *out, const struct Hall *h, int pick, int mission, int limit, int mx, int my, int held);   /* limit: heroes the mission takes */
int  uiHallNameFits(const Ui *ui, World *w, const char *name, int ch);   /* may this letter still go on the name (WW.EXE: 39 letters, under 96 pixels) */
/* "Did you select units?" over the briefing of missions 2-7 (WW.EXE 0x46acd4): GM_YES, GM_NO or -1 */
void uiUnitsAskDraw(Ui *ui, World *w, Surface *out, int mx, int my);
int  uiUnitsAskAt(int x, int y);
#endif
