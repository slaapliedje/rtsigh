/* War Wind II's play screen, drawn from the game's own pictures (RES.001): the side's kit of 62
 * frames (894 + side), each kept at its place on the 640 x 480 screen; the top bar with what the
 * player has; the leader at the top of the side panel; the selected unit or building under it;
 * the minimap's box at the bottom. Places and what goes where are WARWIND2.EXE's (0x466460 the
 * frame and the top, 0x466dd0 the selected thing); docs/formats.md, "War Wind II's play screen". */
#ifndef UI2_H
#define UI2_H
#include "gfx.h"
#include "world.h"
#include "sim.h"
#include "../src/res.h"

#define UI2_VIEW    ((Rect){ 8, 26, 488, 457 })     /* the map between the left strip, the top bar, the panel and the bottom bar */
#define UI2_MINIMAP ((Rect){ 500, 325, 628, 453 })  /* inside the panel's lowest box */

typedef struct {
	int side, player;                  /* 1-4: S.U.N., Overlords, Marines, Descendants */
	Res text; int textOk;              /* RES.000: names */
} Ui2;

int  ui2Init(Ui2 *u, const char *dir, const Sim *s, int player);
void ui2Free(Ui2 *u);
/* The frame and all that is on it. sel: the selected unit, selB: the selected building's thing, -1 none. */
void ui2Draw(Ui2 *u, World *w, const Sim *s, int sel, int selB, Surface *out);
/* A line of words in the bottom bar. */
void ui2Line(Ui2 *u, World *w, Surface *out, const char *text);
#endif
