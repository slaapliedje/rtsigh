#include "warmap2.h"
#include "res.h"
#include <string.h>

int warmap2Is(const uint8_t *d, uint32_t size)
{
	return size > WARMAP2_CELLS + 8 && !memcmp(d, "WARMAP", 6) && le32(d + 6) == 1 &&
	       le32(d + WARMAP2_CELLS) == 8 && le32(d + WARMAP2_CELLS + 4) == WARMAP2_W * WARMAP2_H;
}

/* After the object list: the build plan (4, 1080), then a few small blocks, then the players'
 * records (1762, 12). The game loads its player records from them (resources, supplies,
 * butanium, influence), not from the header's four arrays, which it reads and never uses: the
 * original starts Monster Isle's players on 20 000, the records' figure, where the header says
 * 14 000. */
uint8_t *warmap2Records(const uint8_t *d, uint32_t size)
{
	uint32_t p = WARMAP2_CELLS + 8 + 8 * WARMAP2_W * WARMAP2_H + 8 + 6u * WARMAP2_GW * WARMAP2_GH, q;
	int k;
	if (!warmap2Is(d, size)) return NULL;
	while (p + 8 <= size) {
		uint32_t sz = le32(d + p + 4);
		if ((sz != 0 && sz != WARMAP2_OBJSIZE) || p + 8 + sz > size) break;
		p += 8 + sz;
	}
	for (q = p; q < p + 16 && q + 8 + 4u * 1080 <= size; q++)
		if (le32(d + q) == 4 && le32(d + q + 4) == 1080) break;
	if (q >= p + 16 || q + 8 + 4u * 1080 > size) return NULL;
	q += 8 + 4u * 1080;
	for (k = 0; k < 8 && q + 8 <= size; k++) {
		uint32_t n = le32(d + q), c = le32(d + q + 4);
		if (n == WARMAP2_RECSIZE && c == 12) return q + 8 + 12u * WARMAP2_RECSIZE <= size ? (uint8_t *)(d + q + 8) : NULL;
		if (!n || !c || (uint64_t)n * c > size - q - 8) return NULL;
		q += 8 + n * c;
	}
	return NULL;
}

int warmap2Parse(Warmap2 *m, const uint8_t *d, uint32_t size)
{
	uint32_t p = WARMAP2_CELLS + 8 + 8 * WARMAP2_W * WARMAP2_H;
	memset(m, 0, sizeof *m);
	if (!warmap2Is(d, size)) return -1;
	if (p + 8 + 6u * WARMAP2_GW * WARMAP2_GH > size || le32(d + p) != 6 || le32(d + p + 4) != WARMAP2_GW * WARMAP2_GH)
		return -2;
	memcpy(m->title, d + WARMAP2_TITLE, 64);
	memcpy(m->desc, d + WARMAP2_DESC, 256);
	m->gameType = le32(d + WARMAP2_GAMETYPE);
	m->victory = le32(d + WARMAP2_VICTORY);
	{ int k; for (k = 0; k < 8; k++) { m->resources[k] = le32(d + 0x1a2 + 4 * k); m->butanium[k] = le32(d + 0x182 + 4 * k); m->influence[k] = le32(d + 0x1c2 + 4 * k); m->supplies[k] = le32(d + 0x1e2 + 4 * k); } }
	memcpy(m->stance, d + 0x15a, 8); memcpy(m->production, d + 0x16a, 8); memcpy(m->type, d + 0x17a, 8);
	m->climate = d[WARMAP2_CLIMATE];
	m->endX = m->endY = m->startX = m->startY = -1;
	if (size > 0x10000 && le32(d + size - 380) == 4 && le32(d + size - 376) == 1) {
		int x = d[size - 372] | d[size - 371] << 8, y = d[size - 370] | d[size - 369] << 8;
		if (x < WARMAP2_GW && y < WARMAP2_GH) { m->endX = x; m->endY = y; }
		if (d[size - 368] >= 90 && d[size - 368] <= 98) m->bring = d[size - 368] - 90;   /* the byte after the end marker */
	}
	if (size > 0x10000 && le32(d + size - 151) == 4 && le32(d + size - 147) == 1) {
		int x = d[size - 143] | d[size - 142] << 8, y = d[size - 141] | d[size - 140] << 8;
		if (x < WARMAP2_GW && y < WARMAP2_GH) { m->startX = x; m->startY = y; }
	}
	memset(m->forbid, 0, sizeof m->forbid);
	if (size > 0x10000) {                  /* the file's last 139 bytes: four blocks (1, n) of bytes, then four bytes a side that the game reads and never uses */
		static const uint8_t n[4] = { 27, 27, 24, 25 };
		uint8_t f[4][27]; uint32_t q = size - 139; int k, ok = 1;
		memset(f, 0, sizeof f);
		for (k = 0; k < 4; k++) {
			if (le32(d + q) != 1 || le32(d + q + 4) != n[k]) ok = 0;
			memcpy(f[k], d + q + 8, n[k]); q += 8u + n[k];
		}
		if (ok) memcpy(m->forbid, f, sizeof f);
	}
	m->cells = d + WARMAP2_CELLS + 8;
	m->squares = d + p + 8;
	p += 8 + 6u * WARMAP2_GW * WARMAP2_GH;
	m->objects = d + p;
	while (p + 8 <= size) {                /* a number, then (u32 size 644, data, u32 the object's number) each; size 0 ends the list */
		uint32_t sz = le32(d + p + 4);
		if ((sz != 0 && sz != WARMAP2_OBJSIZE) || p + 8 + sz > size) break;
		p += 8 + sz;
	}
	m->objectsEnd = (uint32_t)(d + p - m->objects);
	{ uint32_t q;                          /* the plan comes a byte or so after the list's end */
	  for (q = p; q < p + 16 && q + 8 + 4u * 1080 <= size; q++)
		if (le32(d + q) == 4 && le32(d + q + 4) == 1080) { m->plan = d + q + 8; break; } }
	if ((m->records = warmap2Records(d, size))) {
		int k;
		for (k = 0; k < 8; k++) {
			const uint8_t *r = m->records + k * WARMAP2_RECSIZE;
			m->resources[k] = le32(r + WARMAP2_REC_RESOURCES); m->supplies[k] = le32(r + WARMAP2_REC_SUPPLIES);
			m->butanium[k] = le32(r + WARMAP2_REC_BUTANIUM); m->influence[k] = le32(r + WARMAP2_REC_INFLUENCE);
		}
	}
	return 0;
}

int warmap2NextObject(const Warmap2 *m, uint32_t *pos, Warmap2Object *o)
{
	while (*pos + 8 <= m->objectsEnd) {
		const uint8_t *e = m->objects + *pos, *r = e + 8;
		uint32_t sz = le32(e + 4);
		*pos += 8 + sz;
		if (sz != WARMAP2_OBJSIZE) continue;
		o->slot = *pos + 4 <= m->objectsEnd ? le32(m->objects + *pos) : 0;   /* its number comes after it: what the squares it stands on hold */
		o->type = le16(r + 4); o->cls = le16(r + 8); o->frame = le16(r + 12); o->owner = r[78];
		o->x = le16(r + 82); o->y = le16(r + 84);
		o->entry = le16(r + 86); o->archive = le16(r + 88) & 0x7fff;
		o->hp = le16(r + 206); o->rec = r;
		return 1;
	}
	return 0;
}
