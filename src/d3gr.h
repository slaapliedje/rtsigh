/* War Wind D3GR resources: sprites, terrain tiles, cursors, fonts, pictures and palettes.
 * Every frame is stored uncompressed; see docs/formats.md. */
#ifndef D3GR_H
#define D3GR_H
#include <stdint.h>

enum {                                   /* byte 5 of the header */
	D3GR_TILE    = 0x80,                 /* terrain tile set */
	D3GR_PALETTE = 0x20,                 /* carries a 256-colour palette */
	D3GR_HOTSPOT = 0x10                  /* cursor: one hotspot (x, y bytes) per frame */
};
#define D3GR_FONT 0x10                   /* in byte 4, above the version nibble */

typedef struct {
	int16_t  x, y;                       /* placement offset of the frame */
	uint16_t w, h;
	uint8_t  hotx, hoty;                 /* cursors only */
	const uint8_t *pixels;               /* w * h bytes, NULL when empty */
	uint32_t *runs;                      /* made by whoever draws it, freed with the set: where its rows have colour (gfx.c) */
} D3grFrame;

typedef struct {
	uint8_t  version;                    /* 1 or 2 */
	uint8_t  kind;                       /* byte 5: D3GR_TILE / D3GR_PALETTE / D3GR_HOTSPOT / 0 */
	uint8_t  font;                       /* nonzero for glyph sets */
	uint16_t width;                      /* version 2 only: a width >= the widest frame */
	const uint8_t *palette;              /* 768 bytes of 6-bit RGB, or NULL */
	uint16_t count;
	D3grFrame *frame;                    /* count entries, malloc'd */
} D3gr;

int  d3grParse(D3gr *g, const uint8_t *data, uint32_t size);   /* 0 on success */
void d3grFree(D3gr *g);
#endif
