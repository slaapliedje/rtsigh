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
#endif
