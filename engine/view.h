/* The map view: a camera over the world, drawn into a rectangle of the screen. */
#ifndef VIEW_H
#define VIEW_H
#include "gfx.h"
#include "world.h"

typedef struct {
	int x, y;                          /* map pixel at the view's top-left */
	Rect screen;                       /* where on the screen the view is drawn */
} View;

void viewScroll(View *v, const World *w, int dx, int dy);   /* moves and keeps inside the map */
void viewDraw(const View *v, const World *w, Surface *s);
/* Screen rectangle of thing i's current frame (x1, y1 exclusive). */
Rect viewThingRect(const View *v, const World *w, int i);
/* The topmost thing of the given kind with a visible pixel at screen (x, y), or -1. */
int  viewThingAt(const View *v, const World *w, int x, int y, int kind);
int  viewThingHit(const View *v, const World *w, int thing, int x, int y);   /* is the point on this thing's picture? */
#endif
