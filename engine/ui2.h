/* War Wind II's play screen, drawn from the game's own pictures (RES.001): the side's kit of 62
 * frames (894 + side), each kept at its place on the 640 x 480 screen; the top bar with what the
 * player has; the leader at the top of the side panel; the selected unit or building under it;
 * the minimap's box at the bottom. Places and what goes where are WARWIND2.EXE's (0x466460 the
 * frame and the top, 0x466dd0 the selected thing); docs/formats.md, "War Wind II's play screen". */
#ifndef UI2_H
#define UI2_H
#include <stddef.h>
#include "gfx.h"
#include "world.h"
#include "sim.h"
#include "../src/res.h"
#include "../src/d3gr.h"
#include "optpanel.h"

#define UI2_VIEW    ((Rect){ 8, 26, 488, 457 })     /* the map between the left strip, the top bar, the panel and the bottom bar */
#define UI2_MINIMAP ((Rect){ 500, 325, 628, 453 })  /* inside the panel's lowest box */

/* A unit's commands, by the game's numbers (0x487e60): RES.000 string 102 + n names one and
 * RES.001 entry 696 frame n is its picture. The engine has these of the 28. */
enum { U2_MOVE = 0, U2_ATTACK = 1, U2_STOP = 2, U2_BUILD = 3, U2_HARVEST = 4, U2_STORE = 5, U2_DROP = 6, U2_FLY = 7, U2_LAND = 8, U2_BURROW = 9, U2_CAST = 11, U2_HIRE = 12, U2_REPAIR = 13, U2_TAKE = 14, U2_PERSUADE = 15, U2_TAME = 16, U2_GROUP = 17, U2_INFLUENCE = 18, U2_UNLOAD = 19, U2_MOUNT = 20, U2_PACIFY = 21, U2_EXPLORE = 22, U2_WAYPOINT = 23, U2_UNMORPH = 24, U2_TALK = 25, U2_PURCHASE = 26, U2_BERSERK = 27, U2_COMMANDS = 28 };
/* A button in the panel's middle: what a builder may put up, or what a building does. */
enum { U2B_BUILD = 1, U2B_RESEARCH, U2B_TRAIN, U2B_EXTEND, U2B_GREATER, U2B_STANCE, U2B_ITEM, U2B_LAY, U2B_MAKE, U2B_SPELL };   /* SPELL: a spell of the caster's list (value: its number, SPELL2_) */   /* MAKE: a machine the builder makes (value: its unit type); LAY: a thing the builder lays on the ground (value: LAY2_) */     /* STANCE: one of a unit's four (value: STANCE2_); ITEM: a thing the shown unit holds (value: its place) */
typedef struct {
	uint8_t kind;                      /* U2B_ */
	int16_t value;                     /* a building type, a research's bit, the unit type trained into */
	int16_t no;                        /* 0, or the RES.000 string that says why not now (it is drawn crossed) */
	int16_t hint;                      /* the RES.000 string that names it */
	int16_t icon;                      /* frame of RES.001 690 (to build) or 693 (the rest) */
	int16_t x, y;                      /* its 28 x 28 plate */
} Ui2Button;
#define UI2_BUTTONS 24
#define UI2_NOT_YET 30000              /* a button's `no` for what the engine does not do yet (the words are ours) */

typedef struct {
	int side, player;                  /* 1-4: S.U.N., Overlords, Marines, Descendants */
	Res text; int textOk;              /* RES.000: names */
	Res art; D3gr boxKit; int boxOk;   /* RES.005 entry 75: the 32 pieces boxes are built of */
	Res menus; D3gr optKit; int optOk; /* RES.004 entry 11: the options panels' sliders, buttons and strip */
	D3gr endPic; int endOk;            /* the end of a map: RES.004 19 + side (won) or 27 + side (lost) */
	struct { int open, unit, x, y, step, n; uint8_t cmd[U2_COMMANDS]; } bar;   /* the row of commands beside a unit */
	int build;                         /* the unit whose build list fills the panel's middle, -1 none */
	int spells;                        /* the unit whose spell list does, -1 none */
	int shown;                         /* the unit the panel shows (whose held things the U2B_ITEM buttons are), -1 none */
	int list[52], listOk;              /* the build lists (ww2exe.h) */
	Ui2Button button[UI2_BUTTONS]; int nButton;   /* what the panel offers now: set by ui2Draw */
} Ui2;

int  ui2Init(Ui2 *u, const char *dir, const Sim *s, int player);
/* The game menu over play (0x4201b0, drawn by 0x41ad80): a box of 18 x 12 inner pieces at 144,100
 * and nine lines in the order of ui.h's GM_ (RES.000 0x31d + the game's button number), each
 * 320 wide from x 144, 20 high from y 120, its words centred at y + 5, the one pointed at in the
 * other colour (RES.001 877). A question (ask: the War Wind 1 string, 1053-1055) in a box of
 * 9 x 4 at 240,200, its words from 260,220 and Yes and No at 270 and 356, y 250. */
void ui2MenuDraw(Ui2 *u, World *w, Surface *out, int ask, int mx, int my);
int  ui2MenuAt(int ask, int x, int y);   /* a line, GM_YES, GM_NO or -1 */
/* The options and sound panels in War Wind II's pictures and words: its box pieces, the kit of
 * RES.004 entry 11 (the same frames as War Wind 1's), the font 876 and the strings 0x35b-0x367
 * and 0x369-0x36d, 0x41d. Call after uiOptionsOpen. */
void ui2OptionsDress(Ui2 *u, World *w, OptPanel *p);
/* The end of a map (WARWIND2.EXE 0x46ccd0, 0x41a0a0): the side's picture and palette, then the
 * word and the six counts. ui2EndOpen fills pal (0-255 a channel); -1 when the art is not there. */
int  ui2EndOpen(Ui2 *u, int won, uint8_t pal[768]);
void ui2EndDraw(Ui2 *u, World *w, Surface *out, int won, const long stat[6]);
void ui2Free(Ui2 *u);
/* The frame and all that is on it. sel: the selected unit, selB: the selected building's thing, -1 none. */
void ui2Draw(Ui2 *u, World *w, const Sim *s, int sel, int selB, Surface *out);
/* What a unit has to say (0x46d8f0): its words in a box in the middle of the map, 300 pixels
 * wide. ui2Ask: the question a won map ends in (0x45b320), RES.000 string 1728 + q, and its two
 * answers under it; at[k]: where answer k + 1 is clicked. The boxes are built as the game builds
 * them (0x419b50), of the 16-pixel pieces of RES.005 entry 75; where the game takes one of four
 * like pieces by chance at every drawing, the place decides here, so a box stands still. */
void ui2Note(Ui2 *u, World *w, Surface *out, const char *text);
void ui2Ask(Ui2 *u, World *w, Surface *out, int q, Rect at[2]);
/* Before a campaign map begins (0x46da40): the mission's words (RES.000 string 1200 + level) in
 * such a box over the standing map, "Start Game?" under them and Yes and No, the one pointed at
 * (mx, my) in the other colour. at[0], at[1]: where Yes and No are clicked. Returns the number of
 * lines the words take. */
int  ui2Brief(Ui2 *u, World *w, Surface *out, int level, int mx, int my, Rect at[2]);
/* What a trader sells (the game's menu of 0x41f4c0, drawn as its in-game menus are at
 * 0x419d40): a box at 144,100, eighteen pieces wide and thirteen high and two more for every
 * thing past four, a line every 32 pixels from y 128 in the middle of 320 pixels, the last one
 * "Nothing, thanks"; the one pointed at in the other colour. RES.000 strings 819-827. kind[]:
 * the n item kinds (ITEM2_). at[k]: where line k is clicked, at[n] the last one. */
void ui2Shop(Ui2 *u, World *w, Surface *out, const uint8_t *kind, int n, int mx, int my, Rect *at);
/* A line of words in the bottom bar. */
void ui2Line(Ui2 *u, World *w, Surface *out, const char *text);
/* Between two campaign maps: who leads and which kept units come along. The screen is ours (the
 * game's own, 0x45c460, is not read yet); the rules are the game's (hall.h). `limit`: how many
 * the map takes. Fills in where each thing is clicked; a Rect of nothing where it is not there. */
struct Hall;
/* The screen between two campaign maps (WARWIND2.EXE 0x45fec0, drawn by 0x45c460, its parts the
 * table at 0x4c4840, clicks 0x45f770, 0x45ee10, 0x45fb90): the stone panel RES.001 886 in RES.001
 * palette 0, the Hall of Heroes' eight slots along the top, the next map's places along the
 * bottom, the side's leaders on the left, the unit shown in the middle, the briefing or the
 * instructions on the right, and the round buttons of RES.001 887. In stage 1 the unit shown
 * (the last map's survivors, in turn) is dragged into the Hall; in stage 2 Hall units are
 * dragged into the places. The parts' numbers are the game's (H2_). */
enum { H2_GO = 0, H2_SLOT = 1, H2_QUIT = 9, H2_PREV = 10, H2_NEXT = 11, H2_UP = 14, H2_DOWN = 15, H2_HELP = 16, H2_BRIEF = 17,
       H2_LEAD = 18, H2_PLACE = 22, H2_PORTRAIT = 30, H2_NAME = 31, H2_LOAD = 32, H2_SAVE = 33, H2_MENU = 34, H2_PARTS = 49 };
enum { H2_BOX_NONE, H2_BOX_GO, H2_BOX_QUIT, H2_BOX_REPLACE, H2_BOX_MENU };
typedef struct {
	int stage;                         /* 1 the Hall, 2 the places */
	int places;                        /* how many the next map takes */
	int level;                         /* the next map (1-48), for its briefing */
	int page, top[2], lines;           /* page 0 the briefing, 1 the instructions; the first line of each; lines in view (set by drawing) */
	int box, boxSlot, boxHover;        /* H2_BOX_; the slot a replacing would fill; 1 Yes, 2 No under the pointer (set by drawing) */
	int drag, from;                    /* carried by the pointer: 1 the unit shown, 2 a Hall slot's (from), 3 a place's (from) */
	int held;                          /* the leader option held down (its panel shows), -1 */
	int view;                          /* the right button held on a filled slot 0-7 or place 8-15, -1 */
	int naming;                        /* the unit shown is being named */
	int pressed;                       /* the part held down, -1 */
	int notYet;                        /* ticks to show "not in yet" on the hint line (ours) */
} Ui2Heroes;
void ui2HeroesInit(Ui2Heroes *st, int places, int level);
void ui2Heroes(Ui2 *u, World *w, const Sim *s, Surface *out, const struct Hall *h, Ui2Heroes *st, int mx, int my);
/* The part under a point (the game's hit test 0x45b470: parts that are not there now do not
 * count), -1 none. ui2HeroesBox: 1 Yes, 2 No of the open question, 0 neither. */
int  ui2HeroesAt(const struct Hall *h, const Ui2Heroes *st, int x, int y, int right);
int  ui2HeroesBox(const Ui2Heroes *st, int x, int y);
Rect ui2HeroesPart(int id);        /* where a part is (x1, y1 exclusive), for the bots */
int  ui2HeroesNameFits(World *w, const char *name, int ch);
/* RES.000's string `index` without the brackets round a command's key letter. */
const char *ui2Text(const Ui2 *u, unsigned index, char *buf, size_t len);
/* The command bar (0x487d00, 0x4878e0): opened on a selected unit of the player's (viewX, viewY:
 * the map pixel at the view's corner), it offers what every selected unit may do. ui2BarAt: the
 * command under a point, -1 none. ui2CommandKey: the command of the unit's whose key letter was
 * typed, -1. */
unsigned ui2Commands(const Sim *s, int unit, int player);
void ui2BarOpen(Ui2 *u, const Sim *s, int unit, Rect view, int viewX, int viewY);
int  ui2BarAt(const Ui2 *u, int x, int y);
void ui2DrawBar(const Ui2 *u, World *w, Surface *out, Rect clip, int mx, int my);
int  ui2CommandKey(const Ui2 *u, const Sim *s, int unit, char key);
const Ui2Button *ui2ButtonAt(const Ui2 *u, int x, int y);
/* The RES.000 string for what is under the pointer (a command, a button), -1 nothing. */
int  ui2Hover(const Ui2 *u, int mx, int my);
#endif
