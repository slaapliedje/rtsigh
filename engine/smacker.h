/* War Wind II's films: Smacker files (version 2), our own reader and decoder written from the
 * published description of the format. The pictures are 8-bit with a palette of their own that
 * a frame may change; the sound, 16-bit mono here, is decoded whole when the file is opened.
 * Pictures are decoded in order: smkSeek only goes forwards. */
#ifndef SMACKER_H
#define SMACKER_H
#include <stdint.h>
#include <stdio.h>

typedef struct {
	int nleaf, nnode;
	uint16_t *val;                     /* the leaves' values; the last three may stand for the values just decoded */
	int32_t *node;                     /* per node: [2 * n] the branch for a 0 bit, [2 * n + 1] for a 1 (>= 0 a node, < 0 the leaf -1 - x) */
	int root;                          /* a node, or a leaf as above; INT32_MIN: no tree, every code is 0 */
	int last[3];                       /* the leaves that stand for the last three values */
} SmkTree;

typedef struct {
	FILE *f;
	int w, h, frames, usPerFrame, flags;   /* flags: 2 every other line (the file's lines with black between), 4 each line twice */
	uint32_t *off, *size; uint8_t *type;   /* each frame in the file */
	SmkTree tree[4];                   /* the block maps, block colours, full blocks, block types */
	uint8_t *buf; uint32_t bufCap;
	uint8_t *pic;                      /* the picture now: w x h, 8-bit */
	uint8_t pal[768];                  /* its colours, 0-255 a channel */
	int at;                            /* frames decoded so far */
	int16_t *pcm; int pcmLen, pcmRate; /* the sound of the first track, mono */
} Smk;

int  smkOpen(Smk *s, const char *path);   /* 0 on success */
void smkClose(Smk *s);
int  smkSeek(Smk *s, int frame);          /* decode on to frame; 0, or -1 on bad data */
#endif
