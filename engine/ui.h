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

#define UI_VIEW_W 518                  /* the map view: the sidebar starts here */
#define UI_VIEW_H 453                  /* and the bottom bar here */
#define UI_MINIMAP ((Rect){ 530, 136, 626, 232 })

typedef struct {
	int race;                          /* 0 Tha'Roon, 1 Obblinox, 2 Eaggra, 3 Shama'Li */
	Res text;                          /* RES.000: the game's strings (unit names) */
	uint8_t health, mana;              /* colours of the health and mana bars */
} Ui;

/* dir: the War Wind folder. The race is the one most of the player's units belong to. */
int  uiInit(Ui *ui, const char *dir, World *w, const Sim *s, int player);
void uiFree(Ui *ui);
/* Everything but the minimap, which is drawn into UI_MINIMAP afterwards. sel: the unit whose
 * panel is shown, or -1. */
void uiDraw(Ui *ui, World *w, const Sim *s, int sel, long resources, Surface *out);
/* Text in font 245, centred on x; y is the top of the line. */
void uiTextCentred(World *w, Surface *out, int x, int y, const char *str);
#endif
