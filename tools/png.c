#include "png.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef PNG_STORED
#include <zlib.h>
#else
/* Without zlib (the V4 build): the picture goes into the file unpacked, as "stored" deflate
 * blocks, with the two checksums done here. Any PNG reader takes it; the files are just large. */
typedef unsigned char Bytef;
typedef unsigned long uLongf;
#define Z_OK 0
static uint32_t crc32(uint32_t crc, const Bytef *p, size_t n)
{
	static uint32_t t[256];
	size_t i; int k;
	if (!t[1]) for (i = 0; i < 256; i++) { uint32_t c = (uint32_t)i; for (k = 0; k < 8; k++) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1; t[i] = c; }
	crc = ~crc;
	for (i = 0; i < n; i++) crc = t[(crc ^ p[i]) & 255] ^ (crc >> 8);
	return ~crc;
}
static uLongf compressBound(size_t n) { return (uLongf)(n + n / 65535 * 5 + 16); }
static int compress2(uint8_t *z, uLongf *zlen, const uint8_t *raw, size_t n, int level)
{
	uint32_t a = 1, b = 0; size_t i, at = 0, o = 2;
	(void)level;
	z[0] = 0x78; z[1] = 0x01;
	do {
		size_t len = n - at > 65535 ? 65535 : n - at;
		z[o++] = at + len == n;                                /* the last block? */
		z[o++] = (uint8_t)len; z[o++] = (uint8_t)(len >> 8); z[o++] = (uint8_t)~len; z[o++] = (uint8_t)(~len >> 8);
		memcpy(z + o, raw + at, len); o += len; at += len;
	} while (at < n);
	for (i = 0; i < n; i++) { a = (a + raw[i]) % 65521u; b = (b + a) % 65521u; }
	z[o++] = (uint8_t)(b >> 8); z[o++] = (uint8_t)b; z[o++] = (uint8_t)(a >> 8); z[o++] = (uint8_t)a;
	*zlen = (uLongf)o;
	return Z_OK;
}
#endif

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
