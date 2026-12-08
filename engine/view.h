/* The map view: a camera over the world, drawn into a rectangle of the screen. */
#ifndef VIEW_H
#define VIEW_H
#include "gfx.h"
#include "world.h"

typedef struct {
	int x, y;                          /* map pixel at the view's top-left */
	Rect screen;                       /* where on the screen the view is drawn */
	/* Set by fogPrepare for the picture being drawn, NULL otherwise: the squares wholly out of
	 * sight are drawn as the fog leaves them, ground and things, so the fog need not go over them. */
	const uint8_t *dark; int darkW, darkH;   /* a byte a map square: 1 = wholly out of sight */
	const uint8_t *darkGround;         /* the view's ground as it looks there (laid out as viewGround's) */
	const uint8_t *shade;              /* a colour as it looks there; NULL: every other pixel black */
	uint8_t black;
} View;

void viewScroll(View *v, const World *w, int dx, int dy);   /* moves and keeps inside the map */
void viewDraw(const View *v, const World *w, Surface *s);
/* The ground under the view without the things on it, kept from picture to picture: the view's
 * width x height, one row after the other; *change is another number whenever it was made anew.
 * NULL without memory. */
const uint8_t *viewGround(const View *v, const World *w, unsigned *change);
/* A picture over the view's ground (colour 0 lets it through), cut to the view: as it is, or as
 * the fog leaves it where it lies on squares out of sight. faint: every other pixel only. */
void viewBlit(const View *v, Surface *s, const D3grFrame *f, int x, int y, int mirror, int faint);
/* Screen rectangle of thing i's current frame (x1, y1 exclusive). */
Rect viewThingRect(const View *v, const World *w, int i);
/* The topmost thing of the given kind with a visible pixel at screen (x, y), or -1. */
int  viewThingAt(const View *v, const World *w, int x, int y, int kind);
int  viewThingHit(const View *v, const World *w, int thing, int x, int y);   /* is the point on this thing's picture? */
#endif
