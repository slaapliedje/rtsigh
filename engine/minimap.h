/* The minimap: the whole map shrunk into a rectangle, black where the player has never looked,
 * with units as dots and a frame round the part the view shows. */
#ifndef MINIMAP_H
#define MINIMAP_H
#include "gfx.h"
#include "world.h"
#include "sim.h"
#include "fog.h"

typedef struct {
	Rect area;                         /* on the screen */
	uint8_t *cell;                     /* cw x ch: average colour of each terrain cell */
	uint8_t frame, own, other, wild;   /* colours */
} Minimap;

int  minimapInit(Minimap *m, const World *w, Rect area);
void minimapFree(Minimap *m);
void minimapDraw(const Minimap *m, const World *w, const Sim *s, const Fog *f, const View *v, Surface *out);
/* Map pixel under screen point (x, y), if it is on the minimap: 1, else 0. */
int  minimapToMap(const Minimap *m, const World *w, int x, int y, int *mx, int *my);
#endif
