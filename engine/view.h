/* The map view: a camera over the world, drawn into a rectangle of the screen. */
#ifndef VIEW_H
#define VIEW_H
#include <stddef.h>
#include "gfx.h"
#include "world.h"

enum { VIEW_SQ_DARK = 1, VIEW_SQ_KEEP = 2 };

/* A picture kept from frame to frame that moves with the view. It lies in twice its own room, so
 * that a move is a new start (px) and no pixel is copied until the room on that side runs out:
 * copying three such pictures was a third of a scrolling frame on a V4 at 1920 x 1080. */
typedef struct { uint8_t *mem, *px; size_t n; } Kept;

typedef struct {
	int x, y;                          /* map pixel at the view's top-left */
	Rect screen;                       /* where on the screen the view is drawn */
	/* Set by fogPrepare for the picture being drawn, NULL otherwise: the squares wholly out of
	 * sight are drawn as the fog leaves them, ground and things, so the fog need not go over them. */
	const uint8_t *dark; int darkW, darkH;   /* a byte a map square: VIEW_SQ_DARK = wholly out of sight; VIEW_SQ_KEEP = leave its
	                                          * pixels as they are (scene.h: nothing on it changed since the last picture) */
	const uint8_t *darkGround;         /* the view's ground as it looks there (laid out as viewGround's) */
	const uint8_t *shade;              /* a colour as it looks there; NULL: every other pixel black */
	uint8_t black;
} View;

void viewScroll(View *v, const World *w, int dx, int dy);   /* moves and keeps inside the map */
void viewDraw(const View *v, const World *w, Surface *s);
/* The four corners that go under a thing whose corner is level (1-4): k 0-3 is top left, top
 * right, bottom left, bottom right; *dx, *dy where the picture goes from the thing's x + ox,
 * y + oy. col[level - 1] is its colours (edge, inside, shade, dark; none of them 0), given with
 * viewCornerColours whenever the palette is another. */
const D3grFrame *viewCorner(int level, int k, int *dx, int *dy);
void viewCornerColours(const uint8_t col[4][4]);
/* The ground alone for the view's squares that are not to be kept (all of them without v->dark):
 * as it is, or as it looks out of sight where the square is. */
void viewDrawGround(const View *v, const World *w, Surface *s);
/* The ground under the view without the things on it, kept from picture to picture: the view's
 * width x height, one row after the other; *change is another number whenever it was made anew.
 * NULL without memory. */
const uint8_t *viewGround(const View *v, const World *w, unsigned *change);
/* A picture over the view's ground (colour 0 lets it through), cut to the view: as it is, or as
 * the fog leaves it where it lies on squares out of sight. faint: every other pixel only. */
/* Was the ground's last change a move of the view (by dx, dy) that kept the rest? Then what was
 * made from the ground can move the same way (viewShift) and make only the strips (viewStrips). */
int  viewGroundMoved(int *dx, int *dy);
void viewShift(Kept *k, int w, int h, int dx, int dy);
/* Room for a kept picture of w x h pixels (what it held is lost): its pixels are at k->px, or 0 for no memory. */
int keptSize(Kept *k, int w, int h);
int  viewStrips(int w, int h, int dx, int dy, Rect out[2]);
void viewBlit(const View *v, Surface *s, const D3grFrame *f, int x, int y, int mirror, int faint);
/* Screen rectangle of thing i's current frame (x1, y1 exclusive). */
Rect viewThingRect(const View *v, const World *w, int i);
/* The topmost thing of the given kind with a visible pixel at screen (x, y), or -1. */
int  viewThingAt(const View *v, const World *w, int x, int y, int kind);
int  viewThingHit(const View *v, const World *w, int thing, int x, int y);   /* is the point on this thing's picture? */
#endif
