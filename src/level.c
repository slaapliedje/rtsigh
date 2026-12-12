/* A level map as bytes to change and save (level.h). */
#include "level.h"
#include "warmap.h"
#include "warmap2.h"
#include "res.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v & 0xffff); put16(p + 2, v >> 16); }

/* War Wind: the block of side records for a class (2 unit, 1 building, 3 vehicle), 0 none */
static int sideBlockOf(int cls) { return cls == 2 ? 5 : cls == 1 ? 6 : cls == 3 ? 7 : 0; }

static int find(Level *l)
{
	if (l->size >= 10 && warmap2Is(l->data, l->size)) {
		Warmap2 m;
		if (warmap2Parse(&m, l->data, l->size)) return -1;
		l->game = 2; l->gw = WARMAP2_GW; l->gh = WARMAP2_GH; l->cw = WARMAP2_W; l->ch = WARMAP2_H;
		l->cells = (uint32_t)(m.cells - l->data);
		l->squares = (uint32_t)(m.squares - l->data);
		l->list = (uint32_t)(m.objects - l->data);
		return 0;
	} else {
		Warmap m; int i;
		if (warmapParse(&m, l->data, l->size)) return -1;
		l->game = 1; l->gw = WARMAP_GW; l->gh = WARMAP_GH; l->cw = WARMAP_W; l->ch = WARMAP_H;
		for (i = 0; i < 9; i++) {
			l->blk[i] = (uint32_t)(m.block[i].data - l->data);
			l->bsize[i] = m.block[i].size; l->bcount[i] = m.block[i].count;
		}
		return l->bsize[WARMAP_OBJECTS] >= 25 ? 0 : -1;
	}
}

int levelOpen(Level *l, const uint8_t *data, uint32_t size)
{
	memset(l, 0, sizeof *l);
	if (!(l->data = malloc(size ? size : 1))) return -1;
	memcpy(l->data, data, size);
	l->size = l->cap = size;
	if (find(l)) { levelFree(l); return -1; }
	return 0;
}

void levelFree(Level *l) { free(l->data); memset(l, 0, sizeof *l); }

int levelSave(const Level *l, const char *path)
{
	FILE *f = fopen(path, "wb");
	int ok;
	if (!f) return -1;
	ok = fwrite(l->data, 1, l->size, f) == l->size;
	return fclose(f) == 0 && ok ? 0 : -1;
}

static int inCells(const Level *l, int x, int y) { return x >= 0 && y >= 0 && x < l->cw && y < l->ch; }
static int inSquares(const Level *l, int x, int y) { return x >= 0 && y >= 0 && x < l->gw && y < l->gh; }

unsigned levelCell(const Level *l, int x, int y)
{
	if (l->game != 1 || !inCells(l, x, y)) return 0;
	return le16(l->data + l->blk[2] + 2u * (unsigned)(y * l->cw + x));
}

void levelSetCell(Level *l, int x, int y, unsigned v)
{
	if (l->game == 1 && inCells(l, x, y)) put16(l->data + l->blk[2] + 2u * (unsigned)(y * l->cw + x), v);
}

void levelCell2(const Level *l, int x, int y, unsigned *frame, unsigned *set)
{
	const uint8_t *p;
	*frame = *set = 0;
	if (l->game != 2 || !inCells(l, x, y)) return;
	p = l->data + l->cells + 8u * (unsigned)(y * l->cw + x);
	*frame = le16(p); *set = le16(p + 2);
}

void levelSetCell2(Level *l, int x, int y, unsigned frame, unsigned set)
{
	uint8_t *p;
	if (l->game != 2 || !inCells(l, x, y)) return;
	p = l->data + l->cells + 8u * (unsigned)(y * l->cw + x);
	put16(p, frame); put16(p + 2, set);
}

static uint8_t *square(const Level *l, int x, int y)
{
	if (!inSquares(l, x, y)) return NULL;
	return l->game == 1 ? l->data + l->blk[WARMAP_GRID] + 2u * (unsigned)(y * l->gw + x)
	                    : l->data + l->squares + 6u * (unsigned)(y * l->gw + x);
}

unsigned levelGround(const Level *l, int x, int y)
{
	const uint8_t *p = square(l, x, y);
	if (!p) return 0;
	return l->game == 1 ? WARMAP_SQTYPE(le16(p)) : le16(p + 2);
}

void levelSetGround(Level *l, int x, int y, unsigned v)
{
	uint8_t *p = square(l, x, y);
	if (!p) return;
	if (l->game == 1) put16(p, (le16(p) & 0x7ff) | (v & 31) << 11);
	else put16(p + 2, v);
}

unsigned levelSquareObject(const Level *l, int x, int y)
{
	const uint8_t *p = square(l, x, y);
	if (!p) return 0;
	return l->game == 1 ? WARMAP_SQOBJ(le16(p)) : le16(p);
}

static void setSquareObject(Level *l, int x, int y, unsigned id)
{
	uint8_t *p = square(l, x, y);
	if (!p) return;
	if (l->game == 1) put16(p, (le16(p) & 0xf800) | (id & 0x7ff));
	else put16(p, id);
}

/* War Wind II: where the object list stops (the offset of the last number, before the size 0) */
static uint32_t listEnd(const Level *l)
{
	uint32_t p = l->list;
	while (p + 8 <= l->size) {
		uint32_t sz = le32(l->data + p + 4);
		if ((sz != 0 && sz != WARMAP2_OBJSIZE) || p + 8 + sz > l->size) break;
		if (!sz) break;
		p += 8 + sz;
	}
	return p;
}

/* War Wind II: the offset of object id's size field, 0 none */
static uint32_t entryOf(const Level *l, unsigned id)
{
	uint32_t p = l->list, end = listEnd(l);
	while (p < end) {
		uint32_t sz = le32(l->data + p + 4);
		if (sz == WARMAP2_OBJSIZE && le32(l->data + p + 8 + sz) == id) return p + 4;
		p += 8 + sz;
	}
	return 0;
}

static int used1(const Level *l, unsigned slot)
{
	const uint8_t *r;
	unsigned k;
	if (slot >= l->bcount[WARMAP_OBJECTS]) return 0;
	r = l->data + l->blk[WARMAP_OBJECTS] + slot * l->bsize[WARMAP_OBJECTS];
	for (k = 0; k < l->bsize[WARMAP_OBJECTS]; k++) if (r[k]) return 1;
	return 0;
}

unsigned levelNextObject(const Level *l, uint32_t *pos)
{
	if (l->game == 1) {
		while (++*pos < l->bcount[WARMAP_OBJECTS]) if (used1(l, *pos)) return *pos;
		return 0;
	} else {
		uint32_t end = listEnd(l);
		if (*pos == 0) *pos = l->list;
		while (*pos < end) {
			uint32_t sz = le32(l->data + *pos + 4), at = *pos;
			*pos += 8 + sz;
			if (sz == WARMAP2_OBJSIZE) return le32(l->data + at + 8 + sz);
		}
		return 0;
	}
}

uint8_t *levelObject(const Level *l, unsigned id)
{
	uint32_t e;
	if (l->game == 1) return id && used1(l, id) ? l->data + l->blk[WARMAP_OBJECTS] + id * l->bsize[WARMAP_OBJECTS] : NULL;
	return id && (e = entryOf(l, id)) ? l->data + e + 4 : NULL;
}

int levelObjectXY(const Level *l, unsigned id, int *x, int *y, int *cls, int *type)
{
	const uint8_t *r = levelObject(l, id);
	if (!r) return -1;
	if (l->game == 1) { *x = le16(r + 4); *y = le16(r + 6); *cls = r[1]; *type = r[0]; }
	else { *x = le16(r + 82); *y = le16(r + 84); *cls = le16(r + 8); *type = le16(r + 4); }
	return 0;
}

/* War Wind: the side record naming slot, its offset, 0 none */
static uint32_t sideOf(const Level *l, int b, unsigned slot)
{
	unsigned j, k;
	if (!b || l->bsize[b] < 2) return 0;
	for (j = 0; j < l->bcount[b]; j++) {
		const uint8_t *r = l->data + l->blk[b] + j * l->bsize[b];
		for (k = 0; k < l->bsize[b] && !r[k]; k++) ;
		if (k < l->bsize[b] && le16(r) == slot) return l->blk[b] + j * l->bsize[b];
	}
	return 0;
}

int levelTemplate(const Level *l, unsigned id, LevelTemplate *t)
{
	int x, y, sx, sy;
	const uint8_t *r = levelObject(l, id);
	memset(t, 0, sizeof *t);
	if (!r || levelObjectXY(l, id, &x, &y, &t->cls, &t->type)) return -1;
	t->game = l->game;
	t->recSize = l->game == 1 ? l->bsize[WARMAP_OBJECTS] : WARMAP2_OBJSIZE;
	if (t->recSize > sizeof t->rec) return -1;
	memcpy(t->rec, r, t->recSize);
	if (l->game == 1 && (t->sideBlock = sideBlockOf(t->cls))) {
		uint32_t s = sideOf(l, t->sideBlock, id);
		if (s && l->bsize[t->sideBlock] <= sizeof t->side) { t->sideSize = l->bsize[t->sideBlock]; memcpy(t->side, l->data + s, t->sideSize); }
		else t->sideBlock = 0;
	}
	for (sy = y - 8; sy <= y + 8; sy++)    /* what it covers lies near its square (buildings are at most 5 x 5) */
		for (sx = x - 8; sx <= x + 8; sx++)
			if (levelSquareObject(l, sx, sy) == id && t->nFoot < LEVEL_FOOT) {
				t->foot[t->nFoot][0] = (int8_t)(sx - x); t->foot[t->nFoot][1] = (int8_t)(sy - y); t->nFoot++;
			}
	return 0;
}

static int grow(Level *l, uint32_t more)
{
	uint8_t *d;
	uint32_t cap;
	if (l->size + more <= l->cap) return 0;
	cap = l->cap * 2 > l->size + more ? l->cap * 2 : l->size + more + 4096;
	if (!(d = realloc(l->data, cap))) return -1;
	l->data = d; l->cap = cap;
	return 0;
}

unsigned levelAddObject(Level *l, const LevelTemplate *t, int x, int y, unsigned owner)
{
	unsigned id = 0;
	uint8_t *r;
	int k;
	if (t->game != l->game || !inSquares(l, x, y)) return 0;
	if (l->game == 1) {
		uint32_t side = 0;
		if (t->recSize != l->bsize[WARMAP_OBJECTS]) return 0;
		for (id = 1; id < l->bcount[WARMAP_OBJECTS] && id <= 0x7ff && used1(l, id); id++) ;
		if (id >= l->bcount[WARMAP_OBJECTS] || id > 0x7ff) return 0;
		if (t->sideBlock) {                /* the first free record of its block */
			unsigned j, b = (unsigned)t->sideBlock, n;
			if (t->sideSize != l->bsize[b]) return 0;
			for (j = 0; j < l->bcount[b] && !side; j++) {
				const uint8_t *s = l->data + l->blk[b] + j * l->bsize[b];
				for (n = 0; n < l->bsize[b] && !s[n]; n++) ;
				if (n == l->bsize[b]) side = l->blk[b] + j * l->bsize[b];
			}
			if (!side) return 0;
			memcpy(l->data + side, t->side, t->sideSize);
			put16(l->data + side, id);
		}
		r = l->data + l->blk[WARMAP_OBJECTS] + id * l->bsize[WARMAP_OBJECTS];
		memcpy(r, t->rec, t->recSize);
		put16(r + 4, (unsigned)x); put16(r + 6, (unsigned)y);
		r[24] = (uint8_t)owner;
	} else {
		uint32_t p = 0, at;
		unsigned n;
		while ((n = levelNextObject(l, &p))) if (n > id) id = n;
		id++;
		at = listEnd(l) + 4;               /* before the size 0 that ends the list */
		if (grow(l, 8 + WARMAP2_OBJSIZE)) return 0;
		memmove(l->data + at + 8 + WARMAP2_OBJSIZE, l->data + at, l->size - at);
		l->size += 8 + WARMAP2_OBJSIZE;
		put32(l->data + at, WARMAP2_OBJSIZE);
		r = l->data + at + 4;
		memcpy(r, t->rec, WARMAP2_OBJSIZE);
		put32(r + WARMAP2_OBJSIZE, id);
		put16(r + 82, (unsigned)x); put16(r + 84, (unsigned)y);
		r[78] = (uint8_t)owner;
		/* a copy is nobody's passenger, rider or townsperson, and carries nobody */
		for (k = 0; k < 4; k++) put32(r + 190 + 4 * k, 0);
		put32(r + 492, 0); put16(r + 498, 0);
		r[90] &= (uint8_t)~0x20;
	}
	for (k = 0; k < t->nFoot; k++) {
		int sx = x + t->foot[k][0], sy = y + t->foot[k][1];
		if (inSquares(l, sx, sy) && !levelSquareObject(l, sx, sy)) setSquareObject(l, sx, sy, id);
	}
	if (!t->nFoot && !levelSquareObject(l, x, y)) setSquareObject(l, x, y, id);
	return id;
}

int levelRemoveObject(Level *l, unsigned id)
{
	int x, y;
	if (!levelObject(l, id)) return -1;
	for (y = 0; y < l->gh; y++)
		for (x = 0; x < l->gw; x++)
			if (levelSquareObject(l, x, y) == id) setSquareObject(l, x, y, 0);
	if (l->game == 1) {
		uint8_t *r = levelObject(l, id);
		int b = sideBlockOf(r[1]);
		uint32_t s = sideOf(l, b, id);
		if (s) memset(l->data + s, 0, l->bsize[b]);
		memset(r, 0, l->bsize[WARMAP_OBJECTS]);
	} else {
		uint32_t e = entryOf(l, id), p = 0;
		unsigned other;
		int k;
		memmove(l->data + e, l->data + e + 8 + WARMAP2_OBJSIZE, l->size - e - 8 - WARMAP2_OBJSIZE);
		l->size -= 8 + WARMAP2_OBJSIZE;
		while ((other = levelNextObject(l, &p))) {
			uint8_t *r = levelObject(l, other);
			for (k = 0; k < 4; k++) if (le32(r + 190 + 4 * k) == id) put32(r + 190 + 4 * k, 0);
			if (le32(r + 492) == id) put32(r + 492, 0);
			if (le16(r + 498) == id) put16(r + 498, 0);
		}
	}
	return 0;
}
