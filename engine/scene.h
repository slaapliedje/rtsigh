/* The map view's finished picture (ground, things, fog), kept from one frame to the next: a frame
 * lists what is to be drawn, and only the squares whose list or light changed since the kept
 * picture are drawn again. The result is the picture viewDraw and fogDraw make, pixel for pixel
 * (two 32-bit sums a square stand for its contents); the work is what moved. On a 68080, where
 * a pixel looked at costs some 30 cycles, that is the difference between 12 and 30 pictures a
 * second. What is drawn over the view afterwards (bars, boxes, the pointer) is not part of it. */
#ifndef SCENE_H
#define SCENE_H
#include "view.h"
#include "fog.h"

/* Start a frame's list. 0 (no memory, or the view is not wholly on s): draw with viewDraw and
 * fogDraw instead. Sets the view's fog fields (fogPrepare). */
int  sceneBegin(View *v, const World *w, Fog *f, const Surface *s);
void sceneAdd(const View *v, const D3grFrame *fr, int x, int y, int mirror, int faint);   /* a picture at screen (x, y), in drawing order */
void sceneThings(const View *v, const World *w);     /* every thing in the view, back to front (worldSortDepth first) */
void sceneEnd(View *v, const World *w, Fog *f, Surface *s);   /* draws what changed and puts the picture on s */
void sceneFree(void);
#endif
