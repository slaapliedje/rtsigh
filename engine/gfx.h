/* 8-bit indexed drawing: one screen-sized surface, frames blitted with clipping. The engine draws
 * only through this, so every platform gets the same pixels (the V4 shows them as they are). */
#ifndef GFX_H
#define GFX_H
#include <stdint.h>
#include "../src/d3gr.h"

typedef struct { int w, h, pitch; uint8_t *px; } Surface;
typedef struct { int x0, y0, x1, y1; } Rect;   /* x1, y1 exclusive */

int  gfxInit(Surface *s, int w, int h);           /* 0 on success */
void gfxFree(Surface *s);
void gfxFill(Surface *s, Rect r, uint8_t c);
/* Where frame f's rows have colour, made at first use and kept on the frame: h offsets, then for
 * each row (at (const uint16_t *)(runs + h) + runs[row]) a count and that many pairs of first
 * column and the column after the last. NULL without memory. */
const uint32_t *gfxRuns(const D3grFrame *f);
void gfxFillClip(Surface *s, Rect clip, Rect r, uint8_t c);         /* r cut to clip as well */
/* Draw frame f with its top-left at (x, y), clipped to r. Colour 0 is transparent unless opaque.
 * The frame's own x, y offsets are not applied: callers add them. */
void gfxBlit(Surface *s, Rect r, const D3grFrame *f, int x, int y, int opaque);
void gfxBlitMirror(Surface *s, Rect r, const D3grFrame *f, int x, int y);   /* left-right flipped, colour 0 transparent */
void gfxBlitFaint(Surface *s, Rect r, const D3grFrame *f, int x, int y, int mirror);   /* every other pixel, as a checkerboard */
void gfxRect(Surface *s, Rect clip, int x0, int y0, int x1, int y1, uint8_t c);   /* outline */
/* Summing: between gfxSumBegin and gfxSumEnd the calls above draw nothing; they fold what they
 * were asked to draw (which picture, where, cut to what, which colour) into two sums. The same
 * sums mean the same pixels, so a caller can keep what a piece of drawing made and put it back
 * while its sums stay the same (the side panel: ui.c). gfxSumEnd gives 0 if any of it would have
 * drawn inside `hole`, the part of the surface the caller does not keep. */
void gfxSumBegin(Rect hole);
int  gfxSumEnd(uint32_t sums[2]);
#endif
