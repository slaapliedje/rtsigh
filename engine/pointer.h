/* The mouse pointer from the game's own pictures (RES.001 sets with a hotspot), as the originals
 * choose it: War Wind (WW.EXE 0x413eb8 and its callers) 189 in the menus and 185 + the player's
 * race in play (0x4b342e); War Wind II's menu 605 (0x425186). None during films. */
#ifndef POINTER_H
#define POINTER_H
#include "../src/res.h"

enum { POINTER_NONE = -1 };

/* Show RES.001 entry `entry` (frame 0) of r as the pointer, POINTER_NONE to hide it; nothing
 * happens if it is already the one shown. pointerForget makes the next call set it again. */
void pointerShow(const Res *r, int entry);
void pointerForget(void);
#endif
