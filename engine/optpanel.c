#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "optpanel.h"

/* The options panel (WW.EXE's code, checked against the Tha'Roon race menu and the game menu):
 * a box of 18 x 20 inner pieces at x,59, the button strip (kit frame 6) at x+33,330, the labels
 * from pen x+31,93, 32 apart; three sliders (kit frame 0) at x+177, 91 + 32k with the thumb
 * (frame 1) at x+193 + (value x 57 + 2) / 5, values 0-5; four off/on pairs at x+223 and x+257,
 * y 187 + 32k (frame 2 lit, 3 not), the first three with OFF and ON centred in 24 from x+219 and
 * x+253 at pen y 205 + 32k. Held arrows show frames 12 and 13 over the bar; a pressed Accept or
 * Back the strip's frames 7 and 8.
 * The sound panel (same code, its fourth screen): a box of 17 x 25 inner pieces at x,25; the
 * strip at x+24,358; "SFX VOLUME" and "MUSIC VOLUME" from pen x+31,60 and x+31,91; for each an
 * off/on pair at x+126 and x+160 (OFF and ON centred in 23 from x+121 and x+155 at pen y 74
 * under the first) and a slider at x+192 with its thumb at x+208 + (volume x 57 + 32) / 64,
 * rows y 58 + 32k; ten tracks with a box at x+32, 114 + 25k (kit frame 4 ticked, 5 not, drawn
 * 2 left and 4 up) and the name from pen x+64, 116 + 25k. Volumes 0-64: an arrow held steps one
 * a frame, the bar takes ((mouse - (x+208)) x 64 + 28) / 57. */
#define Y0 59
#define SY0 25
enum { OC_NONE = -1, OC_LEFT = 0, OC_RIGHT = 3, OC_DRAG = 6, OC_OFF = 9, OC_ON = 15, OC_ACCEPT = 21, OC_BACK, OC_TRACK, OC_MORE = 40 };

/* Our own page, in the original panel's box and with its parts: the play screen's size on the
 * first row's slider (one of these; it counts from the next start), then three off/on rows. The
 * word that turns the page is centred at x+161, pen y 353, between Accept and Back. */
static const short stockSize[][2] = { { 640, 480 }, { 800, 600 }, { 1024, 768 }, { 1280, 720 }, { 1280, 800 }, { 1280, 960 }, { 1366, 768 },
                                      { 1600, 900 }, { 1600, 1200 }, { 1920, 1080 }, { 1920, 1200 }, { 2560, 1440 }, { 2560, 1600 } };
#define STOCK_SIZES ((int)(sizeof stockSize / sizeof stockSize[0]))
#define SIZES_MAX (STOCK_SIZES + 20)
int optPanelNextStart;
static short moreSize[SIZES_MAX][2];
static int MORE_SIZES;                              /* 0 until the list is made */

static void sizeAdd(int w, int h)                   /* kept in order of width, then height; one of each */
{
	int k, j;
	for (k = 0; k < MORE_SIZES && (moreSize[k][0] < w || (moreSize[k][0] == w && moreSize[k][1] < h)); k++) {}
	if (k < MORE_SIZES && moreSize[k][0] == w && moreSize[k][1] == h) return;
	if (MORE_SIZES >= SIZES_MAX) return;
	for (j = MORE_SIZES; j > k; j--) { moreSize[j][0] = moreSize[j - 1][0]; moreSize[j][1] = moreSize[j - 1][1]; }
	moreSize[k][0] = (short)w; moreSize[k][1] = (short)h;
	MORE_SIZES++;
}

void optPanelSizeList(const short (*size)[2], int n)
{
	int k;
	MORE_SIZES = 0;
	for (k = 0; k < n; k++)
		if (size[k][0] >= optionsMin(OPT_WIDTH) && size[k][1] >= optionsMin(OPT_HEIGHT) && size[k][0] <= optionsMax(OPT_WIDTH) && size[k][1] <= optionsMax(OPT_HEIGHT)) sizeAdd(size[k][0], size[k][1]);
	if (!MORE_SIZES) sizeAdd(640, 480);
}

/* The sizes offered. With the display's size known (dw, dh > 0): the stock sizes that fit it, the
 * display's own, and its half, third and quarter where those are no smaller than the original's
 * 640 x 480 (the picture then fills the display with every pixel 2, 3 or 4 across: a 3840 x 1200
 * display offers 1920 x 600 too). Not known: the stock sizes. */
static int dispW, dispH;                 /* the display's size, where known: the page says how large a size is drawn on it */
void optPanelSizes(int dw, int dh)
{
	int k, n;
	dispW = dw; dispH = dh;
	MORE_SIZES = 0;
	for (k = 0; k < STOCK_SIZES; k++)
		if (dw <= 0 || (stockSize[k][0] <= dw && stockSize[k][1] <= dh)) sizeAdd(stockSize[k][0], stockSize[k][1]);
	if (dw > 0 && dw <= optionsMax(OPT_WIDTH) && dh <= optionsMax(OPT_HEIGHT))
		for (n = 1; n <= 4; n++)
			if (dw / n >= optionsMin(OPT_WIDTH) && dh / n >= optionsMin(OPT_HEIGHT)) sizeAdd(dw / n, dh / n);
	if (!MORE_SIZES) sizeAdd(640, 480);
}
/* Ours: three pages after the game's own, turned by the word between Accept and Back (Tab: to
 * the first of them and back): Display (the screen's size, the whole display, vsync), Graphics
 * (how the picture is made) and Play (how the game is played). A page holds up to six rows. */
#define PAGES 3
#define ROWS_MAX 6
typedef struct { const char *name; int slider, n; int opt[ROWS_MAX]; const char *label[ROWS_MAX]; } Page;
static Page page[PAGES] = {
	{ "Display", 1, 2, { OPT_FULLSCREEN, OPT_VSYNC }, { "Full Screen", "VSync" } },
	{ "Graphics", 0, 2, { OPT_SMOOTHFOG, OPT_EVENPIX }, { "Smooth Fog", "Even Pixels" } },
	{ "Play", 0, 3, { OPT_AIOWN, OPT_AUTOBAR, OPT_AIBRAWL }, { "Own Computer", "Command Strip", "Computers Fight" } },
};
void optPanelGame(int game)                         /* Play's first row is the game's own: each has its computer player's option */
{
	page[2].opt[0] = game == 2 ? OPT_AIFIX : OPT_AIOWN; page[2].label[0] = game == 2 ? "Fix Computer" : "Own Computer";
}
void optPanelHide(int opt)                          /* an option this system has no use for */
{
	int k, j;
	for (k = 0; k < PAGES; k++)
		for (j = 0; j < page[k].n; j++)
			if (page[k].opt[j] == opt) { for (; j + 1 < page[k].n; j++) { page[k].opt[j] = page[k].opt[j + 1]; page[k].label[j] = page[k].label[j + 1]; } page[k].n--; return; }
}
#define MORE_STEP 30                                /* a little closer than the original panel's rows */
#define MORE_TOP 34                                 /* under the size's slider, where the page has one */
#define PG(p) (&page[((p)->more - 1) % PAGES])
#define ROW_Y(pg, k) (Y0 + 32 + ((pg)->slider ? MORE_TOP : 0) + MORE_STEP * (k))
static int moreSizeAt(const int *v)                 /* the listed size nearest to the setting */
{
	int k, best = 0, bd = 1 << 30;
	if (!MORE_SIZES) optPanelSizes(0, 0);
	for (k = 0; k < MORE_SIZES; k++) {
		int d = abs(moreSize[k][0] - v[OPT_WIDTH]) + abs(moreSize[k][1] - v[OPT_HEIGHT]);
		if (d < bd) { bd = d; best = k; }
	}
	return best;
}
const unsigned short optPanelLabel[7] = { 655, 656, 657, 658, 659, 1070, 1071 };

static int advance(const D3gr *g, uint8_t c)
{
	const D3grFrame *f = g && c < g->count ? &g->frame[c] : NULL;
	if (!f || !f->w) return 4;
	return f->x + f->w - (g->font ? 1 : 0);
}

static int textWidth(const D3gr *g, const char *s)
{
	int x = 0;
	for (; *s; s++) x += advance(g, (uint8_t)*s);
	return x;
}

static void text(const D3gr *g, Surface *out, int x, int y, const char *s)
{
	Rect all = { 0, 0, out->w, out->h };
	for (; g && *s; s++) {
		uint8_t c = (uint8_t)*s;
		const D3grFrame *f = c < g->count ? &g->frame[c] : NULL;
		if (f && f->pixels && c != ' ') gfxBlit(out, all, f, x + f->x, y + f->y, 0);
		x += advance(g, c);
	}
}

static void put(const D3gr *set, Surface *out, int f, int x, int y)
{
	Rect all = { 0, 0, out->w, out->h };
	if (set && f >= 0 && f < set->count && set->frame[f].pixels) gfxBlit(out, all, &set->frame[f], x + set->frame[f].x, y + set->frame[f].y, 0);
}

/* WW.EXE's boxes: the C library's generator seeded with 0x8000 for each box; top 0, 1, bw - 2 of
 * 4-7, 2, 3; the first inner row 8, bw of 9/10/17/18, 11; then bh - 2 rows of 12-15, bw inner,
 * 20-23; the last 16, bw inner, 19; the bottom 24, 25, bw - 2 of 28-31, 26, 27. */
void optPanelBox(const D3gr *t, Surface *out, int x0, int y0, int bw, int bh)
{
	static const uint8_t inner[4] = { 9, 10, 17, 18 };
	uint32_t seed = 0x8000; int r, c, x, y = y0;
#define RND() (seed = seed * 0x41c64e6du + 0x3039u, (int)((seed >> 16) & 0x7fff))
	if (!t) return;
	put(t, out, 0, x0, y); put(t, out, 1, x0 + 16, y);
	for (c = 0; c < bw - 2; c++) put(t, out, RND() % 4 + 4, x0 + 32 + 16 * c, y);
	put(t, out, 2, x0 + 32 + 16 * (bw - 2), y); put(t, out, 3, x0 + 48 + 16 * (bw - 2), y);
	for (r = 0; r < bh; r++) {
		y += 16;
		put(t, out, r == 0 ? 8 : r == bh - 1 ? 16 : RND() % 4 + 12, x0, y);
		for (c = 0, x = x0 + 16; c < bw; c++, x += 16) put(t, out, inner[RND() % 4], x, y);
		put(t, out, r == 0 ? 11 : r == bh - 1 ? 19 : RND() % 4 + 20, x, y);
	}
	y += 16;
	put(t, out, 24, x0, y); put(t, out, 25, x0 + 16, y);
	for (c = 0; c < bw - 2; c++) put(t, out, RND() % 4 + 28, x0 + 32 + 16 * c, y);
	put(t, out, 26, x0 + 32 + 16 * (bw - 2), y); put(t, out, 27, x0 + 48 + 16 * (bw - 2), y);
#undef RND
}

static int soundAt(const OptPanel *p, int x, int y)
{
	int k;
	x -= p->x; y -= SY0;
	for (k = 0; k < 2; k++) {
		int by = 33 + 32 * k;
		if (y < by || y >= by + 16) continue;
		if (x >= 126 && x < 142) return OC_OFF + k;
		if (x >= 160 && x < 176) return OC_ON + k;
		if (x >= 192 && x < 208) return OC_LEFT + k;
		if (x >= 272 && x < 288) return OC_RIGHT + k;
		if (x >= 208 && x < 272) return OC_DRAG + k;
	}
	for (k = 0; k < p->ntrack && k < 10; k++) {                         /* ours: the box or its name */
		int by = 89 + 25 * k;
		if (y >= by - 4 && y < by + 21 && x >= 30 && x < 270) return OC_TRACK + k;
	}
	if (y >= 338 && y < 393) {
		if (x >= 36 && x < 91) return OC_ACCEPT;
		if (x >= 213 && x < 268) return OC_BACK;
	}
	return OC_NONE;
}

static int at(const OptPanel *p, int x, int y)
{
	int k;
	if (p->sound) return soundAt(p, x, y);
	x -= p->x - 328;                                   /* the menu's coordinates */
	if (y >= 345 && y < 372 && x >= 445 && x < 533) return OC_MORE;
	if (p->more) {
		const Page *pg = PG(p);
		if (pg->slider && y >= Y0 + 32 && y < Y0 + 48) {
			if (x >= 505 && x < 521) return OC_LEFT;
			if (x >= 585 && x < 601) return OC_RIGHT;
			if (x >= 521 && x < 585) return OC_DRAG;
		}
		for (k = 0; k < pg->n; k++) {
			int by = ROW_Y(pg, k);
			if (y < by || y >= by + 16) continue;
			if (x >= 551 && x < 567) return OC_OFF + k;
			if (x >= 585 && x < 601) return OC_ON + k;
		}
		if (y >= 335 && y < 390) {
			if (x >= 373 && x < 428) return OC_ACCEPT;
			if (x >= 550 && x < 605) return OC_BACK;
		}
		return OC_NONE;
	}
	for (k = 0; k < 3; k++) {
		int by = Y0 + 32 + 32 * k;
		if (y < by || y >= by + 16) continue;
		if (x >= 505 && x < 521) return OC_LEFT + k;
		if (x >= 585 && x < 601) return OC_RIGHT + k;
		if (x >= 521 && x < 585) return OC_DRAG + k;
	}
	for (k = 0; k < 4; k++) {
		int by = 187 + 32 * k;
		if (y < by || y >= by + 16) continue;
		if (x >= 551 && x < 567) return OC_OFF + k;
		if (x >= 585 && x < 601) return OC_ON + k;
	}
	if (y >= 335 && y < 390) {
		if (x >= 373 && x < 428) return OC_ACCEPT;
		if (x >= 550 && x < 605) return OC_BACK;
	}
	return OC_NONE;
}

void optPanelOpen(OptPanel *p)
{
	if (!p->opt) return;
	p->was = *p->opt; p->open = 1; p->held = OC_NONE; p->repeat = 0; p->more = 0;
}

static void close(OptPanel *p, int keep)
{
	if (keep) { if (p->path && p->path[0]) optionsSave(p->opt, p->path); }
	else *p->opt = p->was;
	p->open = 0; p->held = OC_NONE;
}

int optPanelStep(OptPanel *p, Input *in)
{
	int here = at(p, in->mx, in->my), *v;
	if (!p->open || !p->opt) return 0;
	v = p->opt->v;
	if (in->hit[KEY_ESCAPE] || in->key[KEY_ESCAPE]) { in->hit[KEY_ESCAPE] = in->key[KEY_ESCAPE] = 0; close(p, 0); return 1; }
	if (in->hit[KEY_RETURN]) { in->hit[KEY_RETURN] = 0; close(p, 1); return 1; }
	if ((in->pressed & 1) && here != OC_NONE)
		p->sfx = here == OC_ACCEPT ? 488 : here == OC_BACK ? 489 : here >= OC_OFF && here < OC_ACCEPT ? 491 : 490;
	if (p->sound) {
		if (in->pressed & 1) {
			p->held = here;
			if (here >= OC_OFF && here < OC_OFF + 2) v[here == OC_OFF ? OPT_SFX : OPT_MUSIC] = 0;
			else if (here >= OC_ON && here < OC_ON + 2) v[here == OC_ON ? OPT_SFX : OPT_MUSIC] = 1;
			else if (here >= OC_TRACK) v[OPT_TRACK] = here - OC_TRACK;
		}
		if ((in->buttons & 1) && p->held >= 0 && p->held < OC_OFF && p->held % 3 < 2) {
			int *s = &v[p->held % 3 ? OPT_MUSICVOL : OPT_SFXVOL];
			if (p->held >= OC_DRAG) {
				int x = in->mx - p->x;
				*s = x < 208 ? 0 : x > 265 ? 64 : ((x - 208) * 64 + 28) / 57;   /* WW.EXE */
			} else if (here == p->held) {
				if (p->held < OC_RIGHT) { if (*s > 0) (*s)--; }
				else if (*s < 64) (*s)++;
			}
		}
		if (in->released & 1) {
			int held = p->held;
			p->held = OC_NONE;
			if (held == here && held == OC_ACCEPT) { close(p, 1); return 1; }
			if (held == here && held == OC_BACK) { close(p, 0); return 1; }
		}
		return in->mx >= p->x && in->mx < p->x + 16 * 19 && in->my >= SY0 && in->my < SY0 + 16 * 27 && (in->pressed | in->released | in->buttons);
	}
	if (in->hit[KEY_TAB]) { in->hit[KEY_TAB] = 0; p->more = !p->more; p->held = OC_NONE; return 1; }
	if ((in->pressed & 1) && here == OC_MORE) { p->more = (p->more + 1) % (PAGES + 1); p->held = OC_NONE; return 1; }
	if (p->more) {
		if (in->pressed & 1) {
			p->held = here; p->repeat = 0;
			if (here >= OC_OFF && here < OC_OFF + PG(p)->n) v[PG(p)->opt[here - OC_OFF]] = 0;
			else if (here >= OC_ON && here < OC_ON + PG(p)->n) v[PG(p)->opt[here - OC_ON]] = 1;
		}
		if ((in->buttons & 1) && (p->held == OC_LEFT || p->held == OC_RIGHT || p->held == OC_DRAG)) {
			int k = moreSizeAt(v), was = k;
			if (p->held == OC_DRAG) {
				int x = in->mx - (p->x - 328);
				k = x < 521 ? 0 : x > 578 ? MORE_SIZES - 1 : ((x - 521) * (MORE_SIZES - 1) + 28) / 57;
			} else if (here == p->held && p->repeat-- <= 0) {
				if (p->held == OC_LEFT) { if (k > 0) k--; }
				else if (k < MORE_SIZES - 1) k++;
				p->repeat = 8;
			}
			if (k != was || p->held == OC_DRAG) { v[OPT_WIDTH] = moreSize[k][0]; v[OPT_HEIGHT] = moreSize[k][1]; }
		}
		if (in->released & 1) {
			int held = p->held;
			p->held = OC_NONE;
			if (held == here && held == OC_ACCEPT) { close(p, 1); return 1; }
			if (held == here && held == OC_BACK) { close(p, 0); return 1; }
		}
		return in->mx >= p->x && in->mx < p->x + 16 * 20 && in->my >= Y0 && in->my < Y0 + 16 * 22 && (in->pressed | in->released | in->buttons);
	}
	if (in->pressed & 1) {
		p->held = here; p->repeat = 0;
		if (here >= OC_OFF && here < OC_ON) v[OPT_SUBTITLES + here - OC_OFF] = 0;
		else if (here >= OC_ON && here < OC_ACCEPT) v[OPT_SUBTITLES + here - OC_ON] = 1;
	}
	if ((in->buttons & 1) && p->held >= 0 && p->held < OC_OFF) {   /* the arrows step, repeating; the bar drags */
		int k = p->held % 3, *s = &v[OPT_SPEED + k];
		if (p->held >= OC_DRAG) {
			int x = in->mx - (p->x - 328);
			*s = x < 521 ? 0 : x > 578 ? 5 : ((x - 521) * 5 + 28) / 57;   /* WW.EXE */
		} else if (here == p->held && p->repeat-- <= 0) {
			if (p->held < OC_RIGHT) { if (*s > 0) (*s)--; }
			else if (*s < 5) (*s)++;
			p->repeat = 8;                         /* ours: about 4 steps a second while held */
		}
	}
	if (in->released & 1) {
		int held = p->held;
		p->held = OC_NONE;
		if (held == here && held == OC_ACCEPT) { close(p, 1); return 1; }
		if (held == here && held == OC_BACK) { close(p, 0); return 1; }
	}
	return in->mx >= p->x && in->mx < p->x + 16 * 20 && in->my >= Y0 && in->my < Y0 + 16 * 22 && (in->pressed | in->released | in->buttons);
}

void optPanelDraw(const OptPanel *p, Surface *out, const Input *in)
{
	const int *v = p->opt ? p->opt->v : NULL;
	int k, held = in && (in->buttons & 1) ? p->held : OC_NONE, here = in ? at(p, in->mx, in->my) : OC_NONE, dx = p->x - 328;
	if (!v || !p->open) return;
	if (p->sound) {
		int X = p->x, Y = SY0;
		optPanelBox(p->tiles, out, X, Y, 17, 25);
		put(p->kit, out, held == OC_ACCEPT && here == OC_ACCEPT ? 7 : held == OC_BACK && here == OC_BACK ? 8 : 6, X + 24, Y + 333);
		for (k = 0; k < 2; k++) {
			int y = Y + 33 + 32 * k, on = v[k ? OPT_MUSIC : OPT_SFX];
			text(p->font, out, X + 31, Y + 35 + 31 * k, p->volume[k]);
			put(p->kit, out, 2 + on, X + 126, y); put(p->kit, out, 2 + !on, X + 160, y);
			put(p->kit, out, 0, X + 192, y);
			if (held == OC_LEFT + k && here == held) put(p->kit, out, 12, X + 192, y);
			if (held == OC_RIGHT + k && here == held) put(p->kit, out, 13, X + 192, y);
			put(p->kit, out, 1, X + 208 + (v[k ? OPT_MUSICVOL : OPT_SFXVOL] * 57 + 32) / 64, y);
		}
		text(p->font, out, X + 121 + (23 - textWidth(p->font, p->off)) / 2, Y + 49, p->off);
		text(p->font, out, X + 155 + (23 - textWidth(p->font, p->on)) / 2, Y + 49, p->on);
		for (k = 0; k < p->ntrack && k < 10; k++) {
			int bx = X + 32, by = Y + 89 + 25 * k;
			put(p->kit, out, v[OPT_TRACK] == k ? 4 : 5, bx - 2, by - 4);
			text(p->font, out, bx + 32, by + 2, p->track[k]);
		}
		return;
	}
	optPanelBox(p->tiles, out, p->x, Y0, 18, 20);
	put(p->kit, out, held == OC_ACCEPT && here == OC_ACCEPT ? 7 : held == OC_BACK && here == OC_BACK ? 8 : 6, p->x + 33, Y0 + 271);
	{	/* ours: the word that turns the page */
		const char *word = p->more == PAGES ? "Game" : page[p->more].name;   /* the page it turns to */
		text(p->font, out, 489 + dx - textWidth(p->font, word) / 2, 353, word);
	}
	if (p->more) {
		char size[32];
		const Page *pg = PG(p);
		int y = Y0 + 32, at = moreSizeAt(v);
		snprintf(size, sizeof size, "%d x %d", v[OPT_WIDTH], v[OPT_HEIGHT]);
		if (!pg->slider) goto rows;
		text(p->font, out, p->x + 31, Y0 + 34, "Screen Size");
		if (optPanelNextStart) text(p->font, out, p->x + 31, Y0 + 52, "from the next start");
		else if (dispW > 0 && v[OPT_WIDTH] > 0 && v[OPT_HEIGHT] > 0) {   /* a larger size shows more of the map, not larger things: say how large they come out */
			char zoom[40]; int z = dispW / v[OPT_WIDTH] < dispH / v[OPT_HEIGHT] ? dispW / v[OPT_WIDTH] : dispH / v[OPT_HEIGHT];
			snprintf(zoom, sizeof zoom, z > 1 ? "things up to %d x as large" : "most map; things smallest", z);
			text(p->font, out, p->x + 31, Y0 + 52, zoom);
		}
		put(p->kit, out, 0, 505 + dx, y);
		if (held == OC_LEFT && here == held) put(p->kit, out, 12, 505 + dx, y);
		if (held == OC_RIGHT && here == held) put(p->kit, out, 13, 505 + dx, y);
		put(p->kit, out, 1, 521 + dx + (MORE_SIZES > 1 ? at * 57 / (MORE_SIZES - 1) : 0), y);
		text(p->font, out, 505 + dx + (96 - textWidth(p->font, size)) / 2, y + 18, size);
	rows:
		for (k = 0; k < pg->n; k++) {
			int on = v[pg->opt[k]];
			y = ROW_Y(pg, k);
			text(p->font, out, p->x + 31, y + 2, pg->label[k]);
			put(p->kit, out, on ? 3 : 2, 551 + dx, y); put(p->kit, out, on ? 2 : 3, 585 + dx, y);
			text(p->font, out, 547 + dx + (24 - textWidth(p->font, p->off)) / 2, y + 18, p->off);
			text(p->font, out, 581 + dx + (24 - textWidth(p->font, p->on)) / 2, y + 18, p->on);
		}
		return;
	}
	for (k = 0; k < 7; k++) text(p->font, out, p->x + 31, Y0 + 34 + 32 * k, p->label[k]);
	for (k = 0; k < 3; k++) {
		int y = Y0 + 32 + 32 * k;
		put(p->kit, out, 0, 505 + dx, y);
		if (held == OC_LEFT + k && here == held) put(p->kit, out, 12, 505 + dx, y);
		if (held == OC_RIGHT + k && here == held) put(p->kit, out, 13, 505 + dx, y);
		put(p->kit, out, 1, 521 + dx + (v[OPT_SPEED + k] * 57 + 2) / 5, y);
	}
	for (k = 0; k < 4; k++) {
		int y = 187 + 32 * k, on = v[OPT_SUBTITLES + k];
		put(p->kit, out, on ? 3 : 2, 551 + dx, y); put(p->kit, out, on ? 2 : 3, 585 + dx, y);
		if (k < 3) {
			text(p->font, out, 547 + dx + (24 - textWidth(p->font, p->off)) / 2, 205 + 32 * k, p->off);
			text(p->font, out, 581 + dx + (24 - textWidth(p->font, p->on)) / 2, 205 + 32 * k, p->on);
		}
	}
}
