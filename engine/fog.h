/* What one player can see: squares in sight now, squares ever seen, and drawing the fog over the
 * map view. The rules follow the original (sight circles round your units, terrain always shown,
 * other players' units hidden out of sight, remembered where last seen); the look is ours: a
 * see-through dark layer with soft edges, or the original's checkerboard with FOG_CLASSIC. */
#ifndef FOG_H
#define FOG_H
#include <stdint.h>
#include "gfx.h"
#include "view.h"
#include "sim.h"

enum { FOG_SMOOTH, FOG_CLASSIC, FOG_OFF };
#define FOG_SHADES 9                   /* 0 = full light ... 8 = darkest */
#define FOG_DARK 35                    /* brightness out of sight, percent */

typedef struct {
	int player, style;
	int gw, gh;
	uint8_t *visible;                  /* gw x gh, 1 = in sight now */
	uint8_t *explored;                 /* gw x gh, 1 = seen at some time */
	uint8_t *light;                    /* (gw+1) x (gh+1) corner light 0..16, for soft edges */
	uint8_t shade[FOG_SHADES][256];    /* palette colour -> darker palette colour */
	uint8_t black;
} Fog;

int  fogInit(Fog *f, const World *w, int player, int style);
void fogFree(Fog *f);
void fogUpdate(Fog *f, const Sim *s);  /* recompute from the player's units */
int  fogSees(const Fog *f, int sx, int sy);
void fogDraw(const Fog *f, const View *v, Surface *s);
#endif
