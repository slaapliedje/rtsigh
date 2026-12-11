/* Smacker films (see smacker.h): written from the published description of the format.
 *
 * The file: "SMK2", width, height, frames, the frame time (> 0 milliseconds, < 0 tens of
 * microseconds, as a negative number), flags (1 one more frame for looping, 2 the lines with black
 * between, 4 each line twice), seven tracks' largest sound sizes, the size of the trees, the four
 * trees' sizes, seven tracks' sound formats (bits 0-23 the rate, 31 compressed, 30 there, 29
 * 16-bit, 28 stereo), one word more: 104 bytes. Then each frame's size (its low two bits are
 * flags), each frame's type (bit 0 a palette change, bit 1 + n sound for track n), the trees, and
 * the frames.
 *
 * Bits are read from the lowest of each byte up. A small tree: 1 if there is one, then the tree
 * (1 a node: its 0 branch then its 1 branch; 0 a leaf: its 8-bit value), then a 0. A big tree: 1
 * if there is one, a small tree for the values' low bytes and one for their high bytes, three
 * 16-bit marks, the tree (a leaf's value is read through the two small trees; a leaf whose value
 * is a mark stands instead for one of the last three values decoded), then a 0. Each frame those
 * three start at 0 again.
 *
 * A frame: its palette change (a byte, the change's size / 4 counting that byte; then for each of
 * the 256 colours in turn: 0x80 + n keeps the next n + 1, 0x40 + n copies n + 1 from the old
 * palette at the next byte's index, else three 6-bit values, red, green, blue), its sound (per
 * track a 32-bit size counting itself, then the data), then the picture in 4 x 4 blocks left to
 * right, top to bottom: a type code (bits 0-1 the kind, 2-7 the run of blocks by a table, 8-15 a
 * colour), then per block of the run: kind 0 a colour pair and a 16-bit map, 1 each row's pixels
 * 2-3 then 0-1 as two 16-bit codes, 2 unchanged, 3 filled with the type's colour.
 *
 * Compressed sound: the unpacked size, 1 if there is data, 1 if stereo, 1 if 16-bit, a small tree
 * per byte of a sample (two for 16-bit mono), the first sample (16 bits, its bytes swapped), then
 * each further sample as the difference from the one before. */
#include "smacker.h"
#include <stdlib.h>
#include <string.h>

typedef struct { const uint8_t *p; uint32_t len, pos; int bad; } Bits;

static int bit(Bits *b)
{
	if (b->pos >= b->len * 8) { b->bad = 1; return 0; }
	{ int v = b->p[b->pos >> 3] >> (b->pos & 7) & 1; b->pos++; return v; }
}

static unsigned bits(Bits *b, int n)
{
	unsigned v = 0; int i;
	for (i = 0; i < n; i++) v |= (unsigned)bit(b) << i;
	return v;
}

#define NO_TREE INT32_MIN

static void treeFree(SmkTree *t) { free(t->val); free(t->node); memset(t, 0, sizeof *t); t->root = NO_TREE; }

static int grow(SmkTree *t, int cap)
{
	if (!(t->val = calloc((size_t)cap, sizeof *t->val)) || !(t->node = calloc((size_t)cap * 2, sizeof *t->node))) return -1;
	return 0;
}

/* A small tree's branches (into t), a big one's when lo is set; -1 - leaf for a leaf. */
static int32_t branch(Bits *b, SmkTree *t, int cap, const SmkTree *lo, const SmkTree *hi, const unsigned esc[3], int depth);

static unsigned decode(Bits *b, SmkTree *t)
{
	int32_t x = t->root;
	if (x == NO_TREE) return 0;
	while (x >= 0 && !b->bad) x = t->node[2 * x + bit(b)];
	if (x >= 0) return 0;
	x = -1 - x;
	if (t->last[0] >= 0) {                                /* a big tree: the last three values */
		unsigned v = t->val[x];
		if (v != t->val[t->last[0]]) { t->val[t->last[2]] = t->val[t->last[1]]; t->val[t->last[1]] = t->val[t->last[0]]; t->val[t->last[0]] = (uint16_t)v; }
		return v;
	}
	return t->val[x];
}

static int32_t branch(Bits *b, SmkTree *t, int cap, const SmkTree *lo, const SmkTree *hi, const unsigned esc[3], int depth)
{
	if (depth > 64 || b->bad) { b->bad = 1; return -1; }
	if (bit(b)) {
		int32_t n = t->nnode++, l, r;
		if (n >= cap) { b->bad = 1; return -1; }
		l = branch(b, t, cap, lo, hi, esc, depth + 1); r = branch(b, t, cap, lo, hi, esc, depth + 1);
		t->node[2 * n] = l; t->node[2 * n + 1] = r;
		return n;
	} else {
		int32_t i = t->nleaf++; unsigned v;
		if (i >= cap) { b->bad = 1; return -1; }
		if (lo) {
			v = decode(b, (SmkTree *)lo) | decode(b, (SmkTree *)hi) << 8;
			if (v == esc[0]) { t->last[0] = i; v = 0; }
			else if (v == esc[1]) { t->last[1] = i; v = 0; }
			else if (v == esc[2]) { t->last[2] = i; v = 0; }
		} else v = bits(b, 8);
		t->val[i] = (uint16_t)v;
		return -1 - i;
	}
}

static int small(Bits *b, SmkTree *t)
{
	memset(t, 0, sizeof *t); t->root = NO_TREE; t->last[0] = t->last[1] = t->last[2] = -1;
	if (!bit(b)) return 0;
	if (grow(t, 512)) return -1;
	t->root = branch(b, t, 512, NULL, NULL, NULL, 0);
	bit(b);
	return b->bad ? -1 : 0;
}

static int big(Bits *b, SmkTree *t, uint32_t size)
{
	SmkTree lo, hi; unsigned esc[3]; int cap = (int)((size + 3) / 4) + 4, k, r = 0;
	memset(t, 0, sizeof *t); t->root = NO_TREE; t->last[0] = t->last[1] = t->last[2] = -1;
	if (!bit(b)) return 0;
	if (cap < 8 || cap > 1 << 20) return -1;
	if (small(b, &lo) || small(b, &hi)) { treeFree(&lo); treeFree(&hi); return -1; }
	for (k = 0; k < 3; k++) esc[k] = bits(b, 16);
	if (grow(t, cap)) r = -1;
	else {
		t->root = branch(b, t, cap - 3, &lo, &hi, esc, 0);
		bit(b);
		for (k = 0; k < 3; k++) if (t->last[k] < 0) t->last[k] = t->nleaf++;   /* no mark: a slot of its own */
		if (b->bad) r = -1;
	}
	treeFree(&lo); treeFree(&hi);
	return r;
}

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static int frameRead(Smk *s, int k)
{
	uint32_t n = s->size[k];
	if (n > s->bufCap) { uint8_t *p = realloc(s->buf, n); if (!p) return -1; s->buf = p; s->bufCap = n; }
	if (fseek(s->f, (long)s->off[k], SEEK_SET) || fread(s->buf, 1, n, s->f) != n) return -1;
	return 0;
}

/* One track's sound in a frame, added to s->pcm (16-bit mono or 8-bit mono; stereo is mixed down). */
static int sound(Smk *s, const uint8_t *p, uint32_t n, uint32_t format)
{
	int stereo = format >> 28 & 1, b16 = format >> 29 & 1, ch, i;
	if (!(format >> 31 & 1)) {                            /* not compressed */
		int per = (b16 ? 2 : 1) * (stereo ? 2 : 1), m = (int)n / per;
		int16_t *q = realloc(s->pcm, sizeof *q * (size_t)(s->pcmLen + m));
		if (!q) return -1;
		s->pcm = q;
		for (i = 0; i < m; i++) {
			int a = b16 ? (int16_t)(p[i * per] | p[i * per + 1] << 8) : (p[i * per] - 128) * 256;
			if (stereo) { int c = b16 ? (int16_t)(p[i * per + 2] | p[i * per + 3] << 8) : (p[i * per + 1] - 128) * 256; a = (a + c) / 2; }
			s->pcm[s->pcmLen++] = (int16_t)a;
		}
		return 0;
	} else {
		Bits b = { p + 4, n > 4 ? n - 4 : 0, 0, 0 };
		uint32_t unpacked; SmkTree t[4]; int pred[2], m, r = 0, ntree;
		int16_t *q;
		if (n < 4) return -1;
		unpacked = le32(p);
		if (!bit(&b)) return 0;
		stereo = bit(&b); b16 = bit(&b);
		ntree = 1 << (stereo + b16);
		for (i = 0; i < 4; i++) { memset(&t[i], 0, sizeof t[i]); t[i].root = NO_TREE; t[i].last[0] = -1; }
		for (i = 0; i < ntree; i++) if (small(&b, &t[i])) r = -1;
		m = (int)(unpacked / (unsigned)((b16 ? 2 : 1) * (stereo ? 2 : 1)));
		if (!r && m > 0 && (q = realloc(s->pcm, sizeof *q * (size_t)(s->pcmLen + m)))) {
			s->pcm = q;
			for (ch = stereo; ch >= 0; ch--) {
				if (b16) { unsigned v = bits(&b, 16); pred[ch] = (int16_t)(v >> 8 | (v & 255) << 8); }
				else pred[ch] = (int)bits(&b, 8);
			}
			for (i = 0; i < m && !b.bad; i++) {
				int out[2];
				for (ch = 0; ch <= stereo; ch++) {
					if (i > 0) {
						if (b16) { unsigned v = decode(&b, &t[2 * ch]) | decode(&b, &t[2 * ch + 1]) << 8; pred[ch] = (int16_t)(pred[ch] + (int16_t)v); }
						else pred[ch] = (uint8_t)(pred[ch] + (int8_t)decode(&b, &t[ch]));
					}
					out[ch] = b16 ? pred[ch] : (pred[ch] - 128) * 256;
				}
				s->pcm[s->pcmLen++] = (int16_t)(stereo ? (out[0] + out[1]) / 2 : out[0]);
			}
		} else if (!r && m > 0) r = -1;
		for (i = 0; i < ntree; i++) treeFree(&t[i]);
		return r;
	}
}

int smkOpen(Smk *s, const char *path)
{
	uint8_t h[104]; uint32_t trees, tsz[4], audio; int k, i;
	memset(s, 0, sizeof *s);
	for (k = 0; k < 4; k++) s->tree[k].root = NO_TREE;
	if (!(s->f = fopen(path, "rb"))) return -1;
	if (fread(h, 1, sizeof h, s->f) != sizeof h || memcmp(h, "SMK2", 4)) goto bad;
	s->w = (int)le32(h + 4); s->h = (int)le32(h + 8); s->frames = (int)le32(h + 12); s->flags = (int)le32(h + 20);
	{ int32_t rate = (int32_t)le32(h + 16); s->usPerFrame = rate > 0 ? rate * 1000 : rate < 0 ? -rate * 10 : 100000; }
	if (s->flags & 1) s->frames++;
	trees = le32(h + 52);
	for (k = 0; k < 4; k++) tsz[k] = le32(h + 56 + 4 * k);
	audio = le32(h + 72);
	if (s->w <= 0 || s->h <= 0 || s->w > 1280 || s->h > 1024 || (s->w | s->h) & 3 || s->frames <= 0 || s->frames > 100000 || trees > (1u << 24)) goto bad;
	if (!(s->off = calloc((size_t)s->frames, sizeof *s->off)) || !(s->size = calloc((size_t)s->frames, sizeof *s->size)) ||
	    !(s->type = calloc((size_t)s->frames, 1)) || !(s->pic = calloc((size_t)s->w * (size_t)s->h, 1))) goto bad;
	for (k = 0; k < s->frames; k++) { uint8_t b[4]; if (fread(b, 1, 4, s->f) != 4) goto bad; s->size[k] = le32(b) & ~3u; }
	if (fread(s->type, 1, (size_t)s->frames, s->f) != (size_t)s->frames) goto bad;
	{
		uint8_t *t = malloc(trees ? trees : 1); Bits b;
		if (!t || fread(t, 1, trees, s->f) != trees) { free(t); goto bad; }
		b.p = t; b.len = trees; b.pos = 0; b.bad = 0;
		for (k = 0; k < 4; k++) if (big(&b, &s->tree[k], tsz[k])) { free(t); goto bad; }
		free(t);
	}
	{
		uint32_t at = 104 + 5 * (uint32_t)s->frames + trees;
		for (k = 0; k < s->frames; k++) { s->off[k] = at; at += s->size[k]; }
	}
	s->pcmRate = audio >> 30 & 1 ? (int)(audio & 0xffffff) : 0;
	if (s->pcmRate)                                        /* the first track's sound, whole */
		for (k = 0; k < s->frames; k++) {
			uint32_t p = 0;
			if (!(s->type[k] & 2)) continue;
			if (frameRead(s, k)) goto bad;
			if (s->type[k] & 1) { if (!s->size[k]) goto bad; p = (uint32_t)s->buf[0] * 4; }
			if (p + 4 > s->size[k]) goto bad;
			{
				uint32_t n = le32(s->buf + p);
				if (n < 4 || p + n > s->size[k]) goto bad;
				if (sound(s, s->buf + p + 4, n - 4, audio)) goto bad;
			}
		}
	(void)i;
	return 0;
bad:
	smkClose(s);
	return -1;
}

void smkClose(Smk *s)
{
	int k;
	if (s->f) fclose(s->f);
	for (k = 0; k < 4; k++) treeFree(&s->tree[k]);
	free(s->off); free(s->size); free(s->type); free(s->buf); free(s->pic); free(s->pcm);
	memset(s, 0, sizeof *s);
}

static const uint16_t runs[64] = {
	1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30,
	31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59,
	128, 256, 512, 1024, 2048,
};

static int frameDecode(Smk *s, int k)
{
	uint32_t p = 0, n = s->size[k]; const uint8_t *d; int t, bw = s->w / 4, blocks = bw * (s->h / 4), blk = 0;
	Bits b;
	if (frameRead(s, k)) return -1;
	d = s->buf;
	if (s->type[k] & 1) {                                  /* the palette change */
		uint32_t len = n ? (uint32_t)d[0] * 4 : 0, q = 1; uint8_t old[768]; int c = 0;
		if (!len || len > n) return -1;
		memcpy(old, s->pal, sizeof old);
		while (c < 256 && q < len) {
			unsigned v = d[q++];
			if (v & 0x80) c += (int)(v & 0x7f) + 1;
			else if (v & 0x40) {
				int m = (int)(v & 0x3f) + 1, from;
				if (q >= len) return -1;
				from = d[q++];
				while (m-- && c < 256 && from < 256) { memcpy(s->pal + 3 * c, old + 3 * from, 3); c++; from++; }
			} else {
				int j;
				if (q + 2 > len) return -1;
				for (j = 0; j < 3; j++) { unsigned x = (j ? d[q++] : v) & 0x3f; s->pal[3 * c + j] = (uint8_t)(x << 2 | x >> 4); }
				c++;
			}
		}
		p = len;
	}
	for (t = 0; t < 7; t++)                                /* the sound, decoded at the start */
		if (s->type[k] & 2 << t) {
			uint32_t m;
			if (p + 4 > n) return -1;
			m = le32(d + p);
			if (m < 4 || p + m > n) return -1;
			p += m;
		}
	for (t = 0; t < 4; t++)
		if (s->tree[t].root != NO_TREE) { int j; for (j = 0; j < 3; j++) s->tree[t].val[s->tree[t].last[j]] = 0; }
	b.p = d + p; b.len = n - p; b.pos = 0; b.bad = 0;
	while (blk < blocks && !b.bad) {
		unsigned type = decode(&b, &s->tree[3]);
		int run = runs[type >> 2 & 0x3f], kind = (int)(type & 3);
		while (run-- > 0 && blk < blocks) {
			uint8_t *o = s->pic + (size_t)(blk / bw) * 4 * (size_t)s->w + (size_t)(blk % bw) * 4;
			int r, x;
			if (kind == 0) {
				unsigned c = decode(&b, &s->tree[1]), map = decode(&b, &s->tree[0]);
				for (r = 0; r < 4; r++, o += s->w) for (x = 0; x < 4; x++, map >>= 1) o[x] = (uint8_t)(map & 1 ? c >> 8 : c & 0xff);
			} else if (kind == 1) {
				for (r = 0; r < 4; r++, o += s->w) {
					unsigned v = decode(&b, &s->tree[2]);
					o[2] = (uint8_t)v; o[3] = (uint8_t)(v >> 8);
					v = decode(&b, &s->tree[2]);
					o[0] = (uint8_t)v; o[1] = (uint8_t)(v >> 8);
				}
			} else if (kind == 3) {
				for (r = 0; r < 4; r++, o += s->w) memset(o, (int)(type >> 8), 4);
			}
			blk++;
		}
	}
	return 0;                                              /* data running out early leaves the rest as it was */
}

int smkSeek(Smk *s, int frame)
{
	if (frame >= s->frames) frame = s->frames - 1;
	while (s->at <= frame) { if (frameDecode(s, s->at)) return -1; s->at++; }
	return 0;
}
