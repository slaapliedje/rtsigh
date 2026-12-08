/* The cinematics: AVI files with Cinepak pictures (320 x 240, 15 a second) and 16-bit mono
 * sound. Our own reader and decoder, written from the published descriptions of both formats.
 * The picture is kept as RGB; movieBlit() shows it on the 8-bit screen through a 6 x 6 x 6 colour
 * cube with an ordered dither (the original also played them in 256 colours). */
#ifndef MOVIE_H
#define MOVIE_H
#include <stdint.h>
#include <stdio.h>
#include "gfx.h"

#define MOVIE_STRIPS 32

typedef struct {
	FILE *f;
	int w, h, frames, usPerFrame;
	uint32_t *off, *len;               /* each picture's data in the file */
	uint8_t *buf; uint32_t bufCap;
	uint8_t *rgb;                      /* the picture now: w x h x 3 */
	int at;                            /* pictures decoded so far */
	uint8_t (*v4)[256][12], (*v1)[256][12];   /* per strip: 256 entries of 4 RGB pixels */
	int16_t *pcm; int pcmLen, pcmRate; /* the sound, mono */
} Movie;

int  movieOpen(Movie *m, const char *path);   /* 0 on success */
void movieClose(Movie *m);
/* Decode on to picture `frame` (they only go forwards). 0, or -1 on bad data. */
int  movieSeek(Movie *m, int frame);
/* The colours movieBlit() uses: index cube[r * 36 + g * 6 + b] is (r, g, b) x 51. */
void movieBlit(const Movie *m, Surface *out, int x0, int y0, int scale, const uint8_t cube[216]);
#endif
