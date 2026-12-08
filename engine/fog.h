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
	uint8_t *light;                    /* (gw+1) x (gh+1) corner light 0..16, for soft edges: only the corners lx0..lx1, ly0..ly1 are
	                                    * worked out, as of update number lightSeen */
	unsigned seen, lightSeen; int lx0, ly0, lx1, ly1;
	uint8_t shade[FOG_SHADES][256];    /* palette colour -> darker palette colour */
	uint8_t black;
	uint8_t *darkSq;                   /* gw x gh, the view's squares only: VIEW_SQ_DARK = wholly out of sight (all four corners' light 0) */
	uint8_t *dark; int darkW, darkH, darkStyle, darkX, darkY; unsigned darkChange;   /* the view's ground as it looks out of sight */
} Fog;

int  fogInit(Fog *f, const World *w, int player, int style);
void fogFree(Fog *f);
void fogUpdate(Fog *f, const Sim *s);  /* recompute from the player's units */
int  fogSees(const Fog *f, int sx, int sy);
/* Before the view is drawn: tells it which squares are wholly out of sight and how things look
 * there (view.h), so it draws them that way itself: the same pixels as fog over everything, for
 * a fraction of the work. Without it (or without memory) fogDraw goes over every square. */
void fogPrepare(Fog *f, View *v, const World *w, const Surface *s);
void fogDraw(Fog *f, const View *v, Surface *s);     /* over the view as drawn */
#endif
