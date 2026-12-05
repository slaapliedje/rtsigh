#include "png.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static void be32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

static void chunk(FILE *f, const char *type, const uint8_t *data, uint32_t len)
{
	uint8_t b[4]; uint32_t crc = crc32(0, (const Bytef *)type, 4);
	if (len) crc = crc32(crc, data, len);
	be32(b, len); fwrite(b, 1, 4, f); fwrite(type, 1, 4, f);
	if (len) fwrite(data, 1, len, f);
	be32(b, crc); fwrite(b, 1, 4, f);
}

int pngWriteRGBA(const char *path, const uint8_t *rgba, unsigned w, unsigned h)
{
	size_t row = (size_t)w * 4 + 1, rawlen = row * h, y;
	uLongf zlen = compressBound(rawlen);
	uint8_t *raw = malloc(rawlen), *z = malloc(zlen), ihdr[13] = { 0 };
	FILE *f = fopen(path, "wb");
	int ok = raw && z && f;
	if (ok) {
		for (y = 0; y < h; y++) { raw[y * row] = 0; memcpy(raw + y * row + 1, rgba + y * w * 4, (size_t)w * 4); }
		ok = compress2(z, &zlen, raw, rawlen, 6) == Z_OK;
	}
	if (ok) {
		be32(ihdr, w); be32(ihdr + 4, h); ihdr[8] = 8; ihdr[9] = 6;
		fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
		chunk(f, "IHDR", ihdr, 13); chunk(f, "IDAT", z, (uint32_t)zlen); chunk(f, "IEND", NULL, 0);
	}
	if (f) fclose(f);
	free(raw); free(z);
	return ok ? 0 : -1;
}
