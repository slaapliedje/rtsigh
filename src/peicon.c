#include "peicon.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

/* The file offset of an RVA, by the section that holds it; 0 if none. */
static uint32_t fileAt(const uint8_t *d, uint32_t size, uint32_t secs, int nsec, uint32_t rva)
{
	int i;
	for (i = 0; i < nsec; i++) {
		const uint8_t *s = d + secs + 40u * (uint32_t)i;
		uint32_t va = rd32(s + 12), vs = rd32(s + 8), raw = rd32(s + 16), ptr = rd32(s + 20);
		if (vs < raw) vs = raw;
		if (rva >= va && rva < va + vs && ptr + (rva - va) < size) return ptr + (rva - va);
	}
	return 0;
}

/* One icon image (a DIB with its AND mask) into ic; 0 on success. */
static int decode(const uint8_t *b, uint32_t n, PeIcon *ic)
{
	int32_t w, h;
	int bits, colours, x, y, i;
	uint32_t pal, xorAt, xorRow, andAt, andRow;
	if (n < 40 || rd32(b) < 40) return -1;
	w = (int32_t)rd32(b + 4); h = (int32_t)rd32(b + 8) / 2; bits = rd16(b + 14);
	if (w <= 0 || h <= 0 || w > 64 || h > 64 || (bits != 1 && bits != 4 && bits != 8)) return -1;
	colours = rd32(b + 32) ? (int)rd32(b + 32) : 1 << bits;
	if (colours > 256) return -1;
	pal = rd32(b);
	xorAt = pal + (uint32_t)colours * 4; xorRow = (((uint32_t)w * (uint32_t)bits + 31) / 32) * 4;
	andAt = xorAt + xorRow * (uint32_t)h; andRow = (((uint32_t)w + 31) / 32) * 4;
	if (andAt + andRow * (uint32_t)h > n) return -1;
	ic->w = w; ic->h = h; ic->colours = colours + 1;
	memset(ic->rgb, 0, sizeof ic->rgb);
	for (i = 0; i < colours; i++) {                     /* BGRA */
		ic->rgb[(i + 1) * 3] = b[pal + 4u * (uint32_t)i + 2];
		ic->rgb[(i + 1) * 3 + 1] = b[pal + 4u * (uint32_t)i + 1];
		ic->rgb[(i + 1) * 3 + 2] = b[pal + 4u * (uint32_t)i];
	}
	for (y = 0; y < h; y++) {                           /* rows from the bottom up */
		const uint8_t *xr = b + xorAt + xorRow * (uint32_t)(h - 1 - y), *ar = b + andAt + andRow * (uint32_t)(h - 1 - y);
		for (x = 0; x < w; x++) {
			int v = bits == 8 ? xr[x] : bits == 4 ? (xr[x / 2] >> (x & 1 ? 0 : 4)) & 15 : (xr[x / 8] >> (7 - (x & 7))) & 1;
			int clear = (ar[x / 8] >> (7 - (x & 7))) & 1;
			ic->px[y * w + x] = clear || v >= colours ? 0 : (uint8_t)(v + 1);
		}
	}
	return 0;
}

int peIconRead(const char *exePath, PeIcon *ic)
{
	FILE *f = fopen(exePath, "rb");
	uint8_t *d;
	long size;
	uint32_t pe, secs, res, rsize, best = 0, bestN = 0;
	int nsec, i, j, k, bestArea = 0;
	if (!f) return -1;
	if (fseek(f, 0, SEEK_END) || (size = ftell(f)) < 0x200 || fseek(f, 0, SEEK_SET)) { fclose(f); return -1; }
	d = malloc((size_t)size);
	if (!d || fread(d, 1, (size_t)size, f) != (size_t)size) { free(d); fclose(f); return -1; }
	fclose(f);
	pe = rd32(d + 0x3c);
	if (d[0] != 'M' || d[1] != 'Z' || pe + 0xf8 > (uint32_t)size || memcmp(d + pe, "PE\0\0", 4)) { free(d); return -1; }
	nsec = rd16(d + pe + 6);
	secs = pe + 24 + rd16(d + pe + 20);
	if (rd16(d + pe + 24) != 0x10b || secs + 40u * (uint32_t)nsec > (uint32_t)size) { free(d); return -1; }   /* PE32 only */
	res = fileAt(d, (uint32_t)size, secs, nsec, rd32(d + pe + 24 + 96 + 2 * 8));   /* data directory 2: resources */
	rsize = rd32(d + pe + 24 + 96 + 2 * 8 + 4);
	if (!res || !rsize || res + 16 > (uint32_t)size) { free(d); return -1; }
	{
		const uint8_t *root = d + res;
		int n = rd16(root + 12) + rd16(root + 14);
		for (i = 0; i < n; i++) {                       /* type 3: the icon images */
			const uint8_t *e = root + 16 + 8 * i;
			uint32_t sub = rd32(e + 4);
			if (rd32(e) != 3 || !(sub & 0x80000000u)) continue;
			{
				const uint8_t *t = d + res + (sub & 0x7fffffffu);
				int nn = rd16(t + 12) + rd16(t + 14);
				for (j = 0; j < nn; j++) {               /* each icon, then its first language */
					uint32_t l = rd32(t + 16 + 8 * j + 4);
					const uint8_t *lang, *leaf;
					if (!(l & 0x80000000u)) continue;
					lang = d + res + (l & 0x7fffffffu);
					if (rd16(lang + 12) + rd16(lang + 14) < 1) continue;
					k = (int)(rd32(lang + 16 + 4) & 0x7fffffffu);
					leaf = d + res + k;
					{
						uint32_t at = fileAt(d, (uint32_t)size, secs, nsec, rd32(leaf)), len = rd32(leaf + 4);
						int32_t w, h;
						if (!at || at + len > (uint32_t)size || len < 40) continue;
						w = (int32_t)rd32(d + at + 4); h = (int32_t)rd32(d + at + 8) / 2;
						if (w > 0 && h > 0 && w <= 64 && h <= 64 && w * h > bestArea) { bestArea = w * h; best = at; bestN = len; }
					}
				}
			}
		}
	}
	i = best ? decode(d + best, bestN, ic) : -1;
	free(d);
	return i;
}
