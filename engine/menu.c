/* The menus before play (menu.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "scenario.h"
#include "ww1exe.h"
#include "world.h"
#include "../src/warmap2.h"
#include <dirent.h>
#include <strings.h>

#define MAIN_PICTURE 5                 /* RES.004; palette RES.001 entry 1 for every menu here */
#define RACE_PICTURE 6                 /* + race */
#define LIST_PICTURE 31                /* the original's scenario list picture */
#define LIST_PALETTE 24                /* RES.004: its palette (the in-game screens' one) */
#define RACE_KIT 14
#define MENU_PALETTE 1
#define BOX_TILES 201                  /* RES.001: the 16 x 16 pieces the name boxes are built of */
#define FONT 247                       /* RES.001; 248 the same letters highlighted */
#define MAIN_HINTS 606                 /* RES.000: the main menu's hints, by button */
#define DEFAULT_LEADER 1077            /* + race: "Druk Angrak" ... */
#define DEFAULT_CLAN 1081              /* + race: "House Mondra" ... */

/* The ideology page (WW.EXE 0x46d65b): a box over the race menu, the race's text in its own font,
 * a page of 16 lines at a time (seen: the arrows move a whole page). */
#define PAGE_FONT 251                  /* RES.001: + race */
#define IDEOLOGY 1175                  /* RES.000: + race */
#define PAGE_BOX_X 16
#define PAGE_BOX_Y 25
#define PAGE_X 40
#define PAGE_Y 43
#define PAGE_DY 20
#define PAGE_WIDTH 560
#define PAGE_ROWS 16
#define PAGE_STRIP_X 208               /* kit frame 6; the arrows (frame 9) at 313,374 */
#define PAGE_STRIP_Y 363
enum { P_NONE = -1, P_TICK = 200, P_UP, P_DOWN, P_BACK };

/* The credits (WW.EXE 0x4718fc): Data/credits.txt up to its ESC, a line every 13 px in font 253,
 * centred, rising 2 px a frame from the bottom of a black screen in palette RES.004 93; when
 * the last line is 40 lines gone, picture RES.004 92 with a name for the area under the mouse. */
#define CREDIT_FONT 253
#define CREDIT_PALETTE 93
#define CREDIT_DY 13
#define CREDIT_FRAME_MS 40             /* seen: 50 px a second */
#define TEAM_PICTURE 92
#define TEAM_NAMES 1103                /* RES.000: name, title for each area; 1173 for none */
#define TEAM_ALL 1173
#define TEAM_STRIP 20                  /* rows cleared to black for the caption (seen) */
#define TEAM_Y 3                       /* the caption's pen (seen: letters from y 4) */

/* The main menu's buttons (WW.EXE 0x4b6ea6: x0, y0, x1, y1, button): 0 custom and multiplayer
 * games, 1-4 the races, 5 opening cinematic, 6 credits, 7 load a campaign game, 8 quit. */
static const short mainButton[9][5] = {
	{ 257, 122, 389, 343, 0 }, { 46, 31, 185, 166, 1 }, { 435, 43, 591, 145, 2 }, { 47, 326, 180, 440, 3 },
	{ 442, 358, 587, 447, 4 }, { 252, 41, 402, 116, 5 }, { 453, 215, 577, 323, 6 }, { 259, 381, 408, 447, 8 },
	{ 46, 210, 189, 307, 7 },
};

/* The race menu (seen on the Tha'Roon one): eight rows of a 41 x 41 button and its label, then
 * Begin new campaign and Previous screen, 55 x 55. Kit frame = normal picture (pressed: + 1,
 * assumed); string = its label (RES.000). */
enum { R_LOAD, R_BUILTIN, R_OPTIONS, R_SOUND, R_IDEOLOGY, R_CINEMATICS, R_CREDITS, R_QUIT, R_BEGIN, R_BACK, R_LEADER, R_CLAN, R_COUNT };
static const short raceButton[R_COUNT][6] = {   /* x, y, w, h, kit frame, string */
	{ 353,  64, 41, 41, 14, 616 }, { 353, 107, 41, 41, 18, 617 }, { 353, 150, 41, 41, 20, 629 }, { 353, 193, 41, 41, 22, 625 },
	{ 353, 236, 41, 41, 24, 619 }, { 353, 279, 41, 41, 26, 620 }, { 353, 322, 41, 41, 31, 636 }, { 353, 365, 41, 41, 33, 630 },
	{ 353, 408, 55, 55, 37, 615 }, { 497, 408, 55, 55, 35, 633 },
	{ 333, 16, 144, 48, -1, 623 }, { 477, 16, 144, 48, -1, 624 },
};

/* The scenario list (our layout on the list picture): the box, its lines, and the three buttons
 * drawn on the picture (Accept, scroll, Back). */
#define LIST_X 76
#define LIST_Y 40
#define LIST_LINE 18
#define LIST_LINES 15
enum { L_NONE = -1, L_ACCEPT = 100, L_UP, L_DOWN, L_BACK };
/* The buttons' sounds (WW.EXE sets one on each button as it builds a screen: 0x46ff30, 0x470cf8, 0x470df0) */
enum { MENU_SFX_ROW = 487, MENU_SFX_TICK = 488, MENU_SFX_BACK = 489, MENU_SFX_ARROW = 490 };

/* The setup screen (ours, on the list picture; the original's is a Windows wizard): the title,
 * the description, then a line for each slot the scenario opens: who plays it and its race. The
 * choices and words are the wizard's (RES.000). */
#define SETUP_PLAYER 586               /* + slot - 1: "Player 1" ... */
#define SETUP_HEAD_WHO 571             /* "Player:" */
#define SETUP_HEAD_RACE 601            /* "Race:" */
#define SETUP_CLOSED 603
#define SETUP_COMPUTER 605
#define SETUP_DEFAULT 559              /* "Map Default" */
#define SETUP_RACE 421                 /* + race */
#define SETUP_WHO_X (LIST_X + 150)
#define SETUP_RACE_X (LIST_X + 330)
#define SETUP_DESC_LINES 4
#define SETUP_ROW 5                    /* the headings' line; slot p on line SETUP_ROW + p */
enum { S_WHO = 300, S_RACE = 320 };    /* + slot */
enum { N_NAME = 500, N_ADDR, N_HOST, N_JOIN, N_OPEN };   /* the network screen's lines, and the lists' way to it (ours) */
#define NET_ROW_NAME 2                 /* the network screen's lines: the name, the address, host, join, then what it says */
#define NET_ROW_ADDR 3
#define NET_ROW_HOST 5
#define NET_ROW_JOIN 6
#define NET_ROW_SAY 8
#define NET_OPEN_X 22                  /* War Wind 1's list: "NETWORK GAME" under "CUSTOM SCENARIOS" */
#define NET_OPEN_Y 392

/* A name box, 9 x 3 pieces of RES.001 201 (seen on the race menu); -1 none. */
static const signed char boxTile[3][9] = {
	{ 0, 1, 6, 4, 6, 5, 5, 2, 3 },
	{ 15, 18, 10, 10, 10, 10, 10, 17, 23 },
	{ 24, 25, 29, 31, 31, 29, 31, 26, 27 },
};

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
	for (; *s; s++) {
		uint8_t c = (uint8_t)*s;
		const D3grFrame *f = c < g->count ? &g->frame[c] : NULL;
		if (f && f->pixels && c != ' ') gfxBlit(out, all, f, x + f->x, y + f->y, 0);
		x += advance(g, c);
	}
}

static void string(const Menu *m, unsigned i, char *buf, int len)
{
	uint32_t n; const uint8_t *p = i < m->text.count ? resEntry(&m->text, i, &n) : NULL;
	if (!p) { buf[0] = 0; return; }
	snprintf(buf, (size_t)len, "%.*s", (int)(n < (uint32_t)len - 1 ? n : (uint32_t)len - 1), (const char *)p);
}

static int picture(Menu *m, int entry)
{
	uint32_t n; const uint8_t *p;
	if (m->picOk && m->picEntry == entry) return 0;
	if (m->picOk) { d3grFree(&m->pic); m->picOk = 0; }
	if (!(p = resEntry(&m->r4, (uint32_t)entry, &n)) || d3grParse(&m->pic, p, n)) return -1;
	m->picOk = 1; m->picEntry = entry;
	m->palChanged = 1;                             /* a picture may bring its own palette */
	return 0;
}

static void names(Menu *m)
{
	string(m, DEFAULT_LEADER + (unsigned)m->race, m->leader, sizeof m->leader);
	string(m, DEFAULT_CLAN + (unsigned)m->race, m->clan, sizeof m->clan);
}

/* Wraps a text for a page: 0x01 ends a line, words wrap at the width, the text's own gaps stay
 * (two spaces after a full stop). A gap that no longer fits ends the line too, which is how
 * the original comes to two empty lines after a full line. out: the lines, each ending in 0. */
static int wrap(const D3gr *f, const char *src, int width, char *out, int max)
{
	char line[768] = "", test[1024]; int len = 0, lines = 0;
#define FLUSH() do { int l_ = (int)strlen(line); if (len + l_ + 1 < max) { memcpy(out + len, line, (size_t)l_ + 1); len += l_ + 1; lines++; } line[0] = 0; } while (0)
	while (1) {
		int gap = 0, wl = 0;
		while (src[gap] == ' ') gap++;
		src += gap;
		while (*src == 2) src++;                       /* before the signature: shows as nothing */
		while (src[wl] && src[wl] != ' ' && src[wl] != 1 && wl < 200) wl++;
		snprintf(test, sizeof test, "%.500s%*s%.*s", line, line[0] && gap < 16 ? gap : 0, "", wl, src);
		if (line[0] && textWidth(f, test) > width) { FLUSH(); snprintf(line, sizeof line, "%.*s", wl, src); }
		else snprintf(line, sizeof line, "%.760s", test);
		src += wl;
		if (*src == 1) { FLUSH(); src++; }
		else if (!*src) { if (line[0]) FLUSH(); break; }
	}
#undef FLUSH
	return lines;
}

static void pageClose(Menu *m)
{
	if (m->pageFontOk) { d3grFree(&m->pageFont); m->pageFontOk = 0; }
	if (m->teamPicOk) { d3grFree(&m->teamPic); m->teamPicOk = 0; }
	free(m->pageText); m->pageText = NULL; free(m->credits); m->credits = NULL;
	if (m->page >= MENU_PAGE_CREDITS) m->palChanged = 1;
	m->page = MENU_PAGE_NONE; m->pageLines = m->pageTop = m->creditLines = 0;
}

/* Data/credits.txt, whatever its case: the bytes up to the ESC, a line at each LF, CR a space. */
static int creditsLoad(Menu *m)
{
	char path[1400], data[1100]; DIR *d; struct dirent *e; FILE *f = NULL; long n; int i;
	snprintf(data, sizeof data, "%s/%s", m->dir, m->two ? "DATA" : "Data");   /* War Wind II: DATA/CREDITS.TXT */
	if (!(d = opendir(data))) return -1;
	while ((e = readdir(d)))
		if (!strcasecmp(e->d_name, "credits.txt")) { snprintf(path, sizeof path, "%s/%s", data, e->d_name); f = fopen(path, "rb"); break; }
	closedir(d);
	if (!f) return -1;
	if (!(m->credits = malloc(65536))) { fclose(f); return -1; }
	n = (long)fread(m->credits, 1, 65535, f); fclose(f);
	m->credits[n] = 27;
	for (i = 0, m->creditLines = 0; m->credits[i] != 27; i++) {
		if (m->credits[i] == '\n') { m->credits[i] = 0; m->creditLines++; }
		else if (m->credits[i] == '\r') m->credits[i] = ' ';
		else if (!m->credits[i]) m->credits[i] = ' ';
	}
	m->credits[i] = 0;                                 /* what follows the last LF is not shown */
	return m->creditLines ? 0 : -1;
}

void menuPageOpen(Menu *m, int page)
{
	uint32_t n; const uint8_t *p; char exe[1100]; int i;
	pageClose(m);
	if (page == MENU_PAGE_IDEOLOGY) {
		char raw[4096];
		if (!(p = resEntry(&m->r1, PAGE_FONT + (uint32_t)m->race, &n)) || d3grParse(&m->pageFont, p, n)) return;
		m->pageFontOk = 1;
		string(m, IDEOLOGY + (unsigned)m->race, raw, sizeof raw);
		if (!(m->pageText = malloc(8192))) { pageClose(m); return; }
		m->pageLines = wrap(&m->pageFont, raw, PAGE_WIDTH, m->pageText, 8192);
		m->page = page;
	} else if (page == MENU_PAGE_CREDITS && m->two) {   /* War Wind II (0x420600): on black, in the screen's own colours and font 876 */
		memcpy(m->creditPal, menuPalette(m), sizeof m->creditPal);
		if (!(p = resEntry(&m->r1, 876, &n)) || d3grParse(&m->pageFont, p, n)) return;   /* MAIN2_FONT */
		m->pageFontOk = 1;
		if (creditsLoad(m)) { pageClose(m); return; }
		m->creditY = 480; m->creditStart = platMillis();
		m->page = page; m->palChanged = 1; m->optOpen = 0;
	} else if (page == MENU_PAGE_CREDITS) {
		D3gr pal;
		if (!(p = resEntry(&m->r1, CREDIT_FONT, &n)) || d3grParse(&m->pageFont, p, n)) return;
		m->pageFontOk = 1;
		if (creditsLoad(m)) { pageClose(m); return; }
		if ((p = resEntry(&m->r4, CREDIT_PALETTE, &n)) && !d3grParse(&pal, p, n)) {
			if (pal.palette) for (i = 0; i < 768; i++) m->creditPal[i] = (uint8_t)(pal.palette[i] << 2);
			d3grFree(&pal);
		} else if (p && n >= 800) for (i = 0; i < 768; i++) m->creditPal[i] = (uint8_t)(p[32 + i] << 2);
		m->creditPal[0] = m->creditPal[1] = m->creditPal[2] = 0;   /* entry 0 is Windows' black whatever the file says (seen) */
		if ((p = resEntry(&m->r4, TEAM_PICTURE, &n)) && !d3grParse(&m->teamPic, p, n)) m->teamPicOk = 1;
		snprintf(exe, sizeof exe, "%s/WW.EXE", m->dir);
		m->teamOk = !ww1ExeTeam(exe, m->team);
		m->creditY = 480; m->creditStart = platMillis();
		m->page = page; m->palChanged = 1; m->optOpen = 0;
	}
}

/* War Wind 1's scenario list picture (RES.004 31) goes with palette RES.004 24, the in-game
 * screens' one (our briefing uses it too); under the main menu's palette it came out olive and
 * yellow (found on the user's Windows screenshot, 2026-12-12). pal2 holds it for War Wind 1. */
const uint8_t *menuPalette(const Menu *m)
{
	if (m->page >= MENU_PAGE_CREDITS) return m->creditPal;
	if (m->two) return m->screen != MENU_MAIN ? m->pal2 : m->pal;
	return m->picOk && m->picEntry == LIST_PICTURE && m->listPalOk ? m->pal2 : m->pal;
}

static int pageAt(int x, int y)
{
	int dx, dy = y - (PAGE_STRIP_Y + 35);
	dx = x - (PAGE_STRIP_X + 38); if (dx * dx + dy * dy <= 24 * 24) return P_TICK;
	dx = x - (PAGE_STRIP_X + 220); if (dx * dx + dy * dy <= 24 * 24) return P_BACK;
	dx = x - (PAGE_STRIP_X + 125); if (dx * dx + dy * dy <= 21 * 21) return dy < 0 ? P_UP : P_DOWN;
	return P_NONE;
}

/* A step of an open page; 1: it took the input. */
static int pageStep(Menu *m, Input *in)
{
	int here, k, click = (in->released & 1) != 0;
	if (m->page == MENU_PAGE_NONE) return 0;
	if (m->page == MENU_PAGE_IDEOLOGY) {
		here = pageAt(in->mx, in->my);
		if (in->pressed & 1) { m->pressed = here; if (here != P_NONE) m->sfx = here == P_TICK ? MENU_SFX_TICK : here == P_BACK ? MENU_SFX_BACK : MENU_SFX_ARROW; }
		if (click && m->pressed == here) {
			if (here == P_UP && m->pageTop >= PAGE_ROWS) m->pageTop -= PAGE_ROWS;
			else if (here == P_DOWN && m->pageTop + PAGE_ROWS < m->pageLines) m->pageTop += PAGE_ROWS;
			else if (here == P_TICK || here == P_BACK) pageClose(m);
		}
		if (m->page && in->hit[KEY_UP] && m->pageTop >= PAGE_ROWS) m->pageTop -= PAGE_ROWS;
		if (m->page && in->hit[KEY_DOWN] && m->pageTop + PAGE_ROWS < m->pageLines) m->pageTop += PAGE_ROWS;
		if (m->page && (in->hit[KEY_ESCAPE] || in->hit[KEY_RETURN])) pageClose(m);
	} else {
		if (m->page == MENU_PAGE_CREDITS) {
			if (m->lockStep) m->creditY -= 2;
			else m->creditY = 480 - 2 * (int)((platMillis() - m->creditStart) / CREDIT_FRAME_MS);
			if (m->two) {                              /* 0x420710: done once y / 14 is below 12 - lines (ours: a click or a key leaves too) */
				if (m->creditY / 14 < 12 - m->creditLines || click || in->hit[KEY_ESCAPE] || in->hit[KEY_RETURN] || in->hit[KEY_SPACE]) {
					pageClose(m);
					if (in->released & 1) m->pressed = -1;
					for (k = 0; k < KEY_COUNT; k++) in->hit[k] = 0;
					in->ntext = in->ntyped = 0;
					return 1;
				}
			} else if (-(m->creditY / 12) >= m->creditLines + 40) m->page = MENU_PAGE_TEAM;
		}
		if (in->hit[KEY_ESCAPE]) pageClose(m);                    /* ours: Escape leaves at once */
		else if (click || in->hit[KEY_RETURN] || in->hit[KEY_SPACE]) {   /* seen: a click during the text goes to the picture, one on the picture leaves */
			if (m->page == MENU_PAGE_CREDITS) m->page = MENU_PAGE_TEAM; else pageClose(m);
		}
	}
	if (in->released & 1) m->pressed = -1;
	for (k = 0; k < KEY_COUNT; k++) in->hit[k] = 0;
	in->ntext = in->ntyped = 0;
	return 1;
}

static void pageDraw(Menu *m, Surface *out, const Input *in)
{
	Rect all = { 0, 0, out->w, out->h };
	const char *p; int k, y;
	if (m->page == MENU_PAGE_IDEOLOGY) {
		int here = pageAt(in->mx, in->my), held = (in->buttons & 1) && m->pressed == here ? here : P_NONE;
		if (m->tilesOk) optPanelBox(&m->tiles, out, PAGE_BOX_X, PAGE_BOX_Y, 36, 25);
		for (k = 0, p = m->pageText; k < m->pageLines; k++, p += strlen(p) + 1)
			if (k >= m->pageTop && k < m->pageTop + PAGE_ROWS) text(&m->pageFont, out, PAGE_X, PAGE_Y + PAGE_DY * (k - m->pageTop), p);
		if (m->kitOk) {
			const D3gr *kit = &m->kit;
#define KIT(fr, px, py) do { if ((fr) < kit->count && kit->frame[fr].pixels) gfxBlit(out, all, &kit->frame[fr], (px) + kit->frame[fr].x, (py) + kit->frame[fr].y, 0); } while (0)
			KIT(6, PAGE_STRIP_X, PAGE_STRIP_Y);
			if (held == P_TICK) KIT(7, PAGE_STRIP_X, PAGE_STRIP_Y);
			if (held == P_BACK) KIT(8, PAGE_STRIP_X, PAGE_STRIP_Y);
			KIT(held == P_UP ? 10 : held == P_DOWN ? 11 : 9, 313, 374);
#undef KIT
		}
		return;
	}
	gfxFill(out, all, 0);
	if (m->page == MENU_PAGE_CREDITS) {
		y = m->creditY;
		if (m->two && y / 14 <= 35 - m->creditLines) y = 488 - 14 * m->creditLines;   /* 0x420710: the text stops when its end comes up */
		for (k = 0, p = m->credits; k < m->creditLines; k++, p += strlen(p) + 1, y += CREDIT_DY)
			if (y > -13 && y < 480) text(&m->pageFont, out, 320 - (textWidth(&m->pageFont, p) + 1) / 2, y, p);
	} else {
		char s[160], a[64], b[64]; int found = 0;
		if (m->teamPicOk && m->teamPic.count) gfxBlit(out, all, &m->teamPic.frame[0], 0, 0, 1);
		{ Rect top = { 0, 0, out->w, TEAM_STRIP }; gfxFill(out, top, 0); }
		for (k = 0; k < 35 && m->teamOk; k++)
			if (in->mx >= m->team[k][0] && in->mx <= m->team[k][2] && in->my >= m->team[k][1] && in->my <= m->team[k][3]) {
				string(m, TEAM_NAMES + 2 * (unsigned)k, a, sizeof a); string(m, TEAM_NAMES + 1 + 2 * (unsigned)k, b, sizeof b);
				snprintf(s, sizeof s, "%s, %s", a, b);
				text(&m->pageFont, out, 320 - (textWidth(&m->pageFont, s) + 1) / 2, TEAM_Y, s);
				found = 1;
			}
		if (!found) { string(m, TEAM_ALL, s, sizeof s); text(&m->pageFont, out, 320 - (textWidth(&m->pageFont, s) + 1) / 2, TEAM_Y, s); }
	}
}

static int menu2Open(Menu *m, const char *dir);

/* A copy of a font recoloured for the scenario list's palette (ours): each colour becomes the
 * one of pal2 nearest to how it looks under the main menu's palette, so the words keep their
 * blue and pink on the list picture. Colour 0 stays see-through. */
static int recolourFont(Menu *m, uint32_t entry, D3gr *g, uint8_t **store)
{
	uint8_t map[256]; uint32_t n, total = 0, at = 0; const uint8_t *p; int i, j;
	if (!(p = resEntry(&m->r1, entry, &n)) || d3grParse(g, p, n)) return -1;
	for (i = 0; i < 256; i++) {
		int best = 1, bd = 1 << 30;
		for (j = 1; j < 256; j++) {
			int dr = m->pal[3*i] - m->pal2[3*j], dg = m->pal[3*i+1] - m->pal2[3*j+1], db = m->pal[3*i+2] - m->pal2[3*j+2];
			int d = 3 * dr * dr + 4 * dg * dg + 2 * db * db;
			if (d < bd) { bd = d; best = j; }
		}
		map[i] = (uint8_t)best;
	}
	map[0] = 0;
	for (i = 0; i < g->count; i++) if (g->frame[i].pixels) total += (uint32_t)g->frame[i].w * g->frame[i].h;
	if (!(*store = malloc(total ? total : 1))) { d3grFree(g); return -1; }
	for (i = 0; i < g->count; i++) {
		D3grFrame *f = &g->frame[i]; uint32_t k, len = (uint32_t)f->w * f->h;
		if (!f->pixels) continue;
		for (k = 0; k < len; k++) (*store)[at + k] = map[f->pixels[k]];
		f->pixels = *store + at; at += len;
	}
	return 0;
}

int menuOpen(Menu *m, const char *dir)
{
	char path[1024]; uint32_t n; const uint8_t *p; D3gr pal; int i;
	memset(m, 0, sizeof *m);
	snprintf(m->dir, sizeof m->dir, "%s", dir);
	if (worldIsWW2(dir)) return menu2Open(m, dir);
	snprintf(path, sizeof path, "%s/Data/RES.001", dir); if (resOpen(&m->r1, path)) return -1;
	snprintf(path, sizeof path, "%s/Data/RES.004", dir); if (resOpen(&m->r4, path)) return -1;
	snprintf(path, sizeof path, "%s/Data/RES.000", dir); if (resOpen(&m->text, path)) return -1;
	if (!(p = resEntry(&m->r1, MENU_PALETTE, &n)) || d3grParse(&pal, p, n) || !pal.palette) return -1;
	for (i = 0; i < 768; i++) m->pal[i] = (uint8_t)(pal.palette[i] << 2);   /* 6-bit values x 4, as the game shows them */
	d3grFree(&pal);
	if ((p = resEntry(&m->r4, LIST_PALETTE, &n)) && !d3grParse(&pal, p, n)) {
		if (pal.palette) { for (i = 0; i < 768; i++) m->pal2[i] = (uint8_t)(pal.palette[i] << 2); m->listPalOk = 1; }
		d3grFree(&pal);
	}
	if ((p = resEntry(&m->r1, FONT, &n)) && !d3grParse(&m->font, p, n)) {
		if ((p = resEntry(&m->r1, FONT + 1, &n)) && !d3grParse(&m->fontHi, p, n)) m->fontOk = 1;
		else d3grFree(&m->font);
	}
	if ((p = resEntry(&m->r4, RACE_KIT, &n)) && !d3grParse(&m->kit, p, n)) m->kitOk = 1;
	if ((p = resEntry(&m->r1, BOX_TILES, &n)) && !d3grParse(&m->tiles, p, n)) m->tilesOk = 1;
	if (!m->fontOk || picture(m, MAIN_PICTURE)) return -1;
	if (m->listPalOk && !recolourFont(m, FONT, &m->fontL, &m->fontLPix)) {
		if (!recolourFont(m, FONT + 1, &m->fontHiL, &m->fontHiLPix)) m->fontLOk = 1;
		else { d3grFree(&m->fontL); free(m->fontLPix); m->fontLPix = NULL; }
	}
	m->nscen = scenarioList(dir, m->scenTitle, m->scenMap, m->scenTag, MENU_MAX_SCENARIOS);
	m->pressed = -1; m->scenPick = -1;
	names(m);
	return 0;
}

void menuFree(Menu *m)
{
	pageClose(m);
	if (m->picOk) d3grFree(&m->pic);
	if (m->kitOk) d3grFree(&m->kit);
	if (m->tilesOk) d3grFree(&m->tiles);
	if (m->fontOk) { d3grFree(&m->font); d3grFree(&m->fontHi); }
	if (m->fontLOk) { d3grFree(&m->fontL); d3grFree(&m->fontHiL); free(m->fontLPix); free(m->fontHiLPix); m->fontLOk = 0; }
	if (m->box2Ok) d3grFree(&m->box2);
	if (m->opt2Ok) d3grFree(&m->opt2);
	if (m->r5.data) resClose(&m->r5);
	resClose(&m->r1); resClose(&m->r4); resClose(&m->text);
}

/* War Wind II's main menu (WARWIND2.EXE): the picture RES.004 entry 6 with palette RES.001 2
 * (0x424540; palette 0x425203, the pointer RES.001 605 at 0x425186), the buttons at 0x4bc3a0 (x0, y0, x1, y1 inclusive, button; 0x424450), and
 * for the one under the pointer its hint, RES.000 786 + button, centred in x 0-630 at y 438
 * (0x4244b0, 0x44c6d0). Buttons: 0 multi-player, 1 Overlord, 2 S.U.N., 3 Descendants, 4 Marines,
 * 5 opening film, 6 credits, 7 load a campaign game, 8 quit, 9 the scenario editor, 10 tutorial. */
#define MAIN2_PICTURE 6
#define MAIN2_PALETTE 2
#define MAIN2_FONT 876
#define MAIN2_HINTS 786
#define MAIN2_HINT_Y 438
static const short main2Button[11][5] = {
	{ 211, 239, 298, 288, 0 }, { 42, 33, 146, 138, 1 }, { 489, 333, 593, 437, 2 }, { 42, 333, 146, 437, 3 },
	{ 489, 33, 593, 138, 4 }, { 277, 69, 343, 109, 5 }, { 57, 214, 122, 253, 6 }, { 266, 179, 352, 230, 7 },
	{ 277, 362, 343, 403, 8 }, { 503, 214, 569, 253, 9 }, { 318, 239, 404, 288, 10 },
};
static const signed char campaignOf[5] = { -1, 1, 0, 3, 2 };   /* button 1-4 -> campaign (0x424610: the game's campaigns 2, 1, 4, 3) */

/* War Wind II's campaign screen, state 3 (0x420000 makes its buttons, 0x41ad80 draws it, 0x41d810
 * acts on a click): RES.001 892 in the palette RES.001 0 (0x41a9d0, message 0x1402). Frame 0 is the
 * panel; each button has a frame at rest and a lit one after it, at their own places. Buttons (the
 * game's numbers; x0, y0, x1, y1 inclusive; frame at rest): 4 the first briefing 123,105-166,137
 * (1, lit 2 while the briefing shows, which here is always), 2 the tutorial 123,183-166,215 (3),
 * 1 load 123,262-166,294 (5), 18 the main menu 123,340-166,372 (7), 14 options 474,105-517,137 (9),
 * 10 sound 474,183-517,215 (11), 5 earned films 474,262-517,294 (13), 21 credits 474,340-517,372
 * (15), 31 and 32 scroll the briefing 300,379-340,412 and 300,415-340,447 (17, 19), 15 quit
 * 247,6-312,46 (21), 0 start 328,6-393,46 (25). Labels in font 876: RES.000 0x33c and 0x33d over
 * quit and start at 117,20 and 453,20, 0x341-0x350 two lines each beside the side buttons. The
 * briefing is RES.000 1200 + the campaign's first map, wrapped to 265 from 187,115, 12 a line, 20
 * lines (0x41a930). What is not in yet says so (ours: "NOT IN YET"). */
#define CAMP2_SET 892
#define CAMP2_PALETTE 0
#define CAMP2_BRIEF 1200
#define CAMP2_X 187
#define CAMP2_Y 115
#define CAMP2_W 265
#define CAMP2_LINES 20
static const short camp2Button[12][6] = {
	{ 123, 105, 166, 137, 4, 1 }, { 123, 183, 166, 215, 2, 3 }, { 123, 262, 166, 294, 1, 5 }, { 123, 340, 166, 372, 18, 7 },
	{ 474, 105, 517, 137, 14, 9 }, { 474, 183, 517, 215, 10, 11 }, { 474, 262, 517, 294, 5, 13 }, { 474, 340, 517, 372, 21, 15 },
	{ 300, 379, 340, 412, 31, 17 }, { 300, 415, 340, 447, 32, 19 }, { 247, 6, 312, 46, 15, 21 }, { 328, 6, 393, 46, 0, 25 },
};
static const short camp2Label[18][2] = {
	{ 117, 20 }, { 453, 20 }, { 47, 106 }, { 41, 125 }, { 50, 184 }, { 41, 203 }, { 31, 263 }, { 49, 282 }, { 32, 341 }, { 35, 360 },
	{ 536, 106 }, { 553, 125 }, { 534, 184 }, { 553, 203 }, { 537, 263 }, { 544, 282 }, { 559, 341 }, { 553, 360 },
};
static const unsigned short camp2LabelText[18] = { 0x33c, 0x33d, 0x341, 0x342, 0x343, 0x344, 0x345, 0x346, 0x347, 0x348,
	0x349, 0x34a, 0x34b, 0x34c, 0x34d, 0x34e, 0x34f, 0x350 };

static int camp2At(int x, int y)
{
	int k;
	for (k = 0; k < 12; k++)
		if (x >= camp2Button[k][0] && x <= camp2Button[k][2] && y >= camp2Button[k][1] && y <= camp2Button[k][3]) return camp2Button[k][4];
	return -1;
}

static void camp2Open(Menu *m, int campaign)
{
	char raw[4096];
	m->race = campaign; m->screen = MENU_RACE; m->palChanged = 1; m->brief2Top = 0; m->notYet = 0;
	string(m, CAMP2_BRIEF + 1 + 12 * (unsigned)campaign, raw, sizeof raw);   /* the campaign's first map: 1, 13, 25, 37 (0x4c617c) */
	m->brief2Lines = wrap(&m->font, raw, CAMP2_W, m->brief2, sizeof m->brief2);
}

static int menu2Open(Menu *m, const char *dir)
{
	char path[1024]; uint32_t n; const uint8_t *p; D3gr pal; int i;
	snprintf(path, sizeof path, "%s/DATA/RES.001", dir); if (resOpen(&m->r1, path)) return -1;
	snprintf(path, sizeof path, "%s/DATA/RES.004", dir); if (resOpen(&m->r4, path)) return -1;
	snprintf(path, sizeof path, "%s/DATA/RES.000", dir); if (resOpen(&m->text, path)) return -1;
	if (!(p = resEntry(&m->r1, MAIN2_PALETTE, &n)) || d3grParse(&pal, p, n) || !pal.palette) return -1;
	for (i = 0; i < 768; i++) m->pal[i] = (uint8_t)(pal.palette[i] << 2);
	d3grFree(&pal);
	if ((p = resEntry(&m->r1, MAIN2_FONT, &n)) && !d3grParse(&m->font, p, n)) {
		if ((p = resEntry(&m->r1, MAIN2_FONT + 1, &n)) && !d3grParse(&m->fontHi, p, n)) m->fontOk = 1;
		else d3grFree(&m->font);
	}
	if ((p = resEntry(&m->r1, CAMP2_PALETTE, &n)) && !d3grParse(&pal, p, n)) {
		if (pal.palette) for (i = 0; i < 768; i++) m->pal2[i] = (uint8_t)(pal.palette[i] << 2);
		d3grFree(&pal);
	}
	m->kitOk = (p = resEntry(&m->r1, CAMP2_SET, &n)) && !d3grParse(&m->kit, p, n) && m->kit.count >= 26;
	m->opt2Ok = (p = resEntry(&m->r4, 11, &n)) && !d3grParse(&m->opt2, p, n) && m->opt2.count >= 14;   /* as ui2.c: OPT_KIT */
	snprintf(path, sizeof path, "%s/DATA/RES.005", dir);
	if (!resOpen(&m->r5, path)) m->box2Ok = (p = resEntry(&m->r5, 75, &n)) && !d3grParse(&m->box2, p, n) && m->box2.count >= 32;   /* BOX_KIT */
	m->two = 1;
	if (!m->fontOk || !m->kitOk || picture(m, MAIN2_PICTURE)) return -1;
	m->pressed = -1; m->scenPick = -1;
	m->nscen = scenarioList2(dir, m->scenTitle, m->scenMap, m->scenTag, MENU_MAX_SCENARIOS);
	return 0;
}

static int main2At(int x, int y)
{
	int k;
	for (k = 0; k < 11; k++)
		if (x >= main2Button[k][0] && x <= main2Button[k][2] && y >= main2Button[k][1] && y <= main2Button[k][3]) return main2Button[k][4];
	return -1;
}

static int mainAt(int x, int y)
{
	int k;
	for (k = 0; k < 9; k++)
		if (x >= mainButton[k][0] && x <= mainButton[k][2] && y >= mainButton[k][1] && y <= mainButton[k][3]) return mainButton[k][4];
	return -1;
}

static int raceAt(const Menu *m, int x, int y)
{
	int k;
	for (k = m->optOpen ? (m->panel.sound ? R_COUNT : R_BEGIN) : 0; k < R_COUNT; k++) {   /* the panel covers the rows */
		const short *b = raceButton[k];
		int x1 = b[0] + b[2];
		if (k < R_BEGIN) {                             /* a row: its button and its label */
			char s[64]; string(m, (unsigned)b[5], s, sizeof s);
			x1 = b[0] + b[2] + 5 + textWidth(&m->font, s);
		}
		if (x >= b[0] && x < x1 && y >= b[1] && y < b[1] + b[3]) return k;
	}
	return -1;
}

static int listAt(const Menu *m, int x, int y)
{
	if (x >= 222 && x <= 277 && y >= 368 && y <= 423) return L_ACCEPT;
	if (x >= 315 && x <= 357 && y >= 376 && y <= 396) return L_UP;
	if (x >= 315 && x <= 357 && y >= 397 && y <= 418) return L_DOWN;
	if (x >= 398 && x <= 455 && y >= 368 && y <= 423) return L_BACK;
	if (x >= LIST_X - 4 && x < 604 && y >= LIST_Y && y < LIST_Y + LIST_LINES * LIST_LINE) {
		int k = m->scenTop + (y - LIST_Y) / LIST_LINE;
		return k < m->nscen ? k : L_NONE;
	}
	if (!m->net && x >= NET_OPEN_X - 4 && x < 200 && y >= NET_OPEN_Y - 2 && y < NET_OPEN_Y + 14) return N_OPEN;
	return L_NONE;
}

/* ---- Network play's screen (ours): the player's name, the host's address, Host or Join ----
 * War Wind 1 draws it in the list's box, War Wind II in the campaign screen's middle; both by
 * lines, as their lists. Accept (Start) joins, Back goes back to the list. */
static int netRowY(const Menu *m, int k) { return m->two ? CAMP2_Y + 12 * k : LIST_Y + k * LIST_LINE + 2; }
static int netValueX(const Menu *m) { return m->two ? CAMP2_X + 80 : LIST_X + 150; }

static int netAt(const Menu *m, int x, int y)
{
	int k, x0 = m->two ? CAMP2_X - 2 : LIST_X - 4, x1 = m->two ? CAMP2_X + CAMP2_W : 604, h = m->two ? 12 : LIST_LINE;
	static const int rows[4][2] = { { N_NAME, NET_ROW_NAME }, { N_ADDR, NET_ROW_ADDR }, { N_HOST, NET_ROW_HOST }, { N_JOIN, NET_ROW_JOIN } };
	if (x < x0 || x >= x1) return -1;
	for (k = 0; k < 4; k++) { int ry = netRowY(m, rows[k][1]) - (m->two ? 0 : 2); if (y >= ry && y < ry + h) return rows[k][0]; }
	return -1;
}

void menuNetOpen(Menu *m, const char *line)
{
	m->screen = MENU_NET; m->editing = 0; m->net = 0;
	snprintf(m->netLine, sizeof m->netLine, "%s", line ? line : "");
	if (!m->two) picture(m, LIST_PICTURE);
	m->palChanged = 1;
}

static int netStep(Menu *m, Input *in, int here)
{
	int r = MENU_STAY, join = m->two ? 0 : L_ACCEPT, back = m->two ? 18 : L_BACK;
	if (in->hit[KEY_ESCAPE]) { in->hit[KEY_ESCAPE] = 0; menuNetOpen(m, ""); m->screen = MENU_SCENARIOS; return r; }
	if (in->pressed & 1) { m->pressed = here; if (here >= 0) m->sfx = here == join ? MENU_SFX_TICK : here == back ? MENU_SFX_BACK : MENU_SFX_ROW; }
	if ((in->released & 1) && m->pressed >= 0 && m->pressed == here) {
		if (here == back) { m->screen = MENU_SCENARIOS; m->netLine[0] = 0; m->palChanged = 1; }
		else if (m->two && here == 15) r = MENU_QUIT;
		else if (here == N_NAME) m->editing = 3;
		else if (here == N_ADDR) m->editing = 4;
		else if (here == N_HOST) r = m->netName[0] ? MENU_NET_HOST : (snprintf(m->netLine, sizeof m->netLine, "Type your name first."), MENU_STAY);
		else if (here == N_JOIN || here == join) r = MENU_NET_JOIN;
	}
	if (in->hit[KEY_RETURN]) r = MENU_NET_JOIN;
	if (r == MENU_NET_JOIN && (!m->netAddr[0] || !m->netName[0])) { snprintf(m->netLine, sizeof m->netLine, !m->netName[0] ? "Type your name first." : "Type the host's address first."); r = MENU_STAY; }
	if (r == MENU_NET_HOST || r == MENU_NET_JOIN) snprintf(m->netLine, sizeof m->netLine, r == MENU_NET_HOST ? "Hosting..." : "Joining...");
	in->hit[KEY_RETURN] = in->hit[KEY_UP] = in->hit[KEY_DOWN] = 0;
	if (in->released & 1) m->pressed = -1;
	return r;
}

static void netDraw(Menu *m, Surface *out, int here)
{
	char s[96], lines[512]; int k, n, w = m->two ? CAMP2_W : 520, x = m->two ? CAMP2_X : LIST_X;
	text(&m->fontHi, out, x, netRowY(m, 0), "Network game");
	text(&m->font, out, x, netRowY(m, NET_ROW_NAME), "Your name:");
	snprintf(s, sizeof s, "%s%s", m->netName, m->editing == 3 ? "_" : "");
	text(here == N_NAME || m->editing == 3 ? &m->fontHi : &m->font, out, netValueX(m), netRowY(m, NET_ROW_NAME), s);
	text(&m->font, out, x, netRowY(m, NET_ROW_ADDR), "Address:");
	snprintf(s, sizeof s, "%s%s", m->netAddr, m->editing == 4 ? "_" : "");
	text(here == N_ADDR || m->editing == 4 ? &m->fontHi : &m->font, out, netValueX(m), netRowY(m, NET_ROW_ADDR), s);
	text(here == N_HOST ? &m->fontHi : &m->font, out, x, netRowY(m, NET_ROW_HOST), "Host a game");
	text(here == N_JOIN ? &m->fontHi : &m->font, out, x, netRowY(m, NET_ROW_JOIN), "Join the game at the address");
	n = wrap(&m->font, m->netLine[0] ? m->netLine : "Click a line to type in it. Hosting, the others join this machine's address (TCP port 47112 unless given as ADDRESS:PORT).", w, lines, sizeof lines);
	{ const char *l = lines; for (k = 0; k < n && k < 6; k++, l += strlen(l) + 1) text(m->netLine[0] ? &m->fontHi : &m->font, out, x, netRowY(m, NET_ROW_SAY + k), l); }
}


void menuOwnMaps(Menu *m, const char *own)
{
	DIR *d;
	struct dirent *e;
	int k;
	if (!m->nscenGame) m->nscenGame = m->nscen;
	m->nscen = m->nscenGame;
	for (k = 0; k < m->nscen; k++) m->scenPath[k][0] = 0;
	if (!own || !own[0] || !(d = opendir(own))) return;
	while (m->nscen < MENU_MAX_SCENARIOS && (e = readdir(d))) {
		size_t n = strlen(e->d_name);
		char path[1024];
		uint8_t head[WARMAP2_CELLS + 16];
		Scenario sc;
		FILE *f;
		int two, at, j;
		if (n < 5 || strcasecmp(e->d_name + n - 4, ".LVL") || n + strlen(own) >= sizeof m->scenPath[0]) continue;
		snprintf(path, sizeof path, "%s%s", own, e->d_name);
		if (!(f = fopen(path, "rb"))) continue;
		two = warmap2Is(head, (uint32_t)fread(head, 1, sizeof head, f));   /* both games' maps begin "WARMAP" */
		fclose(f);
		if (two != m->two) continue;                   /* the other game's */
		if (two ? !scenarioRead2Path(path, &sc) : !scenarioFind(m->dir, path, &sc)) memset(&sc, 0, sizeof sc);
		for (at = m->nscen; at > m->nscenGame && strcasecmp(m->scenPath[at - 1], path) > 0; at--) ;   /* by file name */
		for (j = m->nscen; j > at; j--) {
			memcpy(m->scenTitle[j], m->scenTitle[j - 1], sizeof m->scenTitle[j]); memcpy(m->scenMap[j], m->scenMap[j - 1], sizeof m->scenMap[j]);
			memcpy(m->scenTag[j], m->scenTag[j - 1], sizeof m->scenTag[j]); memcpy(m->scenPath[j], m->scenPath[j - 1], sizeof m->scenPath[j]);
		}
		snprintf(m->scenTitle[at], sizeof m->scenTitle[at], "* %.58s", sc.title[0] ? sc.title : e->d_name);
		m->scenMap[at][0] = m->scenTag[at][0] = 0;
		snprintf(m->scenPath[at], sizeof m->scenPath[at], "%.399s", path);
		m->nscen++;
	}
	closedir(d);
	if (m->scenPick >= m->nscen) m->scenPick = -1;
	if (m->scenTop >= m->nscen) m->scenTop = 0;
}

void menuSetupOpen(Menu *m, int pick)
{
	int p;
	if (pick < 0 || pick >= m->nscen) return;
	if (m->scenPath[pick][0]) {                        /* a map of one's own: its scenario beside it (War Wind), or its header (War Wind II) */
		if (m->net) { snprintf(m->netLine, sizeof m->netLine, "Maps of your own cannot be played over the network yet."); return; }
		if (m->two ? !scenarioRead2Path(m->scenPath[pick], &m->sc) : !scenarioFind(m->dir, m->scenPath[pick], &m->sc)) {
			memset(&m->sc, 0, sizeof m->sc);             /* none: two players, the person and the computer (ours) */
			for (p = 1; p <= 8; p++) m->sc.race[p] = 4;
			m->sc.type[1] = 1; m->sc.type[2] = 2;
		}
		m->sc.tag[0] = 0;                              /* found again by the map's path when it starts */
		snprintf(m->sc.title, sizeof m->sc.title, "%s", m->scenTitle[pick] + 2);
	} else if (!(m->two ? scenarioRead2(m->dir, m->scenTag[pick], &m->sc) : scenarioRead(m->dir, m->scenTag[pick], &m->sc))) return;
	m->me = 0;
	for (p = 1; p <= 8; p++) {
		int t = m->sc.type[p];
		m->srace[p] = m->sc.race[p] >= 0 && m->sc.race[p] <= 3 ? m->sc.race[p] : 4;
		if (!t) m->who[p] = MENU_WHO_CLOSED;
		else if (!m->me && (t == 1 || t == 3)) { m->who[p] = MENU_WHO_YOU; m->me = p; }
		else m->who[p] = MENU_WHO_COMPUTER;            /* ours: a slot meant for another person is the computer's */
	}
	m->setupDescLines = wrap(&m->font, m->sc.description, m->two ? CAMP2_W : 520, m->setupDesc, sizeof m->setupDesc);
	snprintf(m->map, sizeof m->map, "%s", m->scenPath[pick][0] ? m->scenPath[pick] : m->scenMap[pick]);
	m->screen = MENU_SETUP;
}

/* Network play (ours): the host goes to the list of custom games, a joined machine to an empty
 * set-up screen that the host's set-up fills. */
void menuLobbyOpen(Menu *m, int joined)
{
	m->net = joined ? 2 : 1;
	m->screen = MENU_SCENARIOS;
	if (!m->two) picture(m, LIST_PICTURE);
	m->palChanged = 1;
	if (joined) { memset(&m->sc, 0, sizeof m->sc); m->map[0] = 0; m->setupDescLines = 0; m->me = 0; m->screen = MENU_SETUP; }
}

/* Play needs the player in a slot and a computer opponent (the wizard's rule). */
static int setupReady(const Menu *m)
{
	int p, computers = 0;
	if (m->net == 2) return 0;                         /* joined: the host starts */
	for (p = 1; p <= 8; p++) computers += m->who[p] == MENU_WHO_COMPUTER || m->who[p] == MENU_WHO_REMOTE;   /* an opponent: the computer, or a person at another machine */
	return m->me > 0 && computers > 0;
}

static int setupAt(const Menu *m, int x, int y)
{
	int k = y >= LIST_Y ? (y - LIST_Y) / LIST_LINE : -1, p = k - SETUP_ROW;
	if (x >= 222 && x <= 277 && y >= 368 && y <= 423) return L_ACCEPT;
	if (x >= 398 && x <= 455 && y >= 368 && y <= 423) return L_BACK;
	if (p < 1 || p > 8 || !m->sc.type[p]) return L_NONE;
	if (x >= SETUP_WHO_X && x < SETUP_RACE_X - 8) return S_WHO + p;
	if (x >= SETUP_RACE_X && x < 604 && m->who[p] != MENU_WHO_CLOSED) return S_RACE + p;
	return L_NONE;
}

static void setupClick(Menu *m, int here)
{
	if (here >= S_RACE + 1 && here <= S_RACE + 8) {
		int p = here - S_RACE;
		m->srace[p] = m->srace[p] == 4 ? 0 : m->srace[p] == 3 ? 4 : m->srace[p] + 1;
	} else if (here >= S_WHO + 1 && here <= S_WHO + 8 && m->who[here - S_WHO] != MENU_WHO_REMOTE) {   /* another machine's slot is theirs */
		int p = here - S_WHO, human = m->sc.type[p] == 1 || m->sc.type[p] == 3, q;
		int next = m->who[p] == MENU_WHO_YOU ? MENU_WHO_COMPUTER : m->who[p] == MENU_WHO_COMPUTER ? MENU_WHO_CLOSED : human ? MENU_WHO_YOU : MENU_WHO_COMPUTER;
		if (m->who[p] == MENU_WHO_YOU) m->me = 0;
		if (next == MENU_WHO_YOU) {                    /* one player: the slot they had is the computer's */
			for (q = 1; q <= 8; q++) if (m->who[q] == MENU_WHO_YOU) m->who[q] = MENU_WHO_COMPUTER;
			m->me = p;
		}
		m->who[p] = next;
	}
}

static void setupDraw(Menu *m, Surface *out, int here)
{
	char s[128]; const char *d = m->setupDesc; int k, p;
#define ROW(k) (LIST_Y + (k) * LIST_LINE + 2)
	text(&m->fontHi, out, LIST_X, ROW(0), m->sc.title);
	for (k = 0; k < m->setupDescLines; k++, d += strlen(d) + 1) if (k < SETUP_DESC_LINES) text(&m->font, out, LIST_X, ROW(1 + k), d);
	string(m, SETUP_HEAD_WHO, s, sizeof s); text(&m->font, out, SETUP_WHO_X, ROW(SETUP_ROW), s);
	string(m, SETUP_HEAD_RACE, s, sizeof s); text(&m->font, out, SETUP_RACE_X, ROW(SETUP_ROW), s);
	for (p = 1; p <= 8; p++) {
		if (!m->sc.type[p]) continue;
		string(m, SETUP_PLAYER + (unsigned)p - 1, s, sizeof s); text(&m->font, out, LIST_X, ROW(SETUP_ROW + p), s);
		if (m->who[p] == MENU_WHO_YOU) snprintf(s, sizeof s, "You");
		else if (m->who[p] == MENU_WHO_REMOTE) snprintf(s, sizeof s, "%s", m->remoteName[p]);
		else string(m, m->who[p] == MENU_WHO_COMPUTER ? SETUP_COMPUTER : SETUP_CLOSED, s, sizeof s);
		text(here == S_WHO + p ? &m->fontHi : &m->font, out, SETUP_WHO_X, ROW(SETUP_ROW + p), s);
		if (m->who[p] == MENU_WHO_CLOSED) continue;
		string(m, m->srace[p] == 4 ? SETUP_DEFAULT : SETUP_RACE + (unsigned)m->srace[p], s, sizeof s);
		text(here == S_RACE + p ? &m->fontHi : &m->font, out, SETUP_RACE_X, ROW(SETUP_ROW + p), s);
	}
	if (m->netLine[0]) text(&m->fontHi, out, LIST_X, ROW(14), m->netLine);
	else if (!setupReady(m)) text(&m->fontHi, out, LIST_X, ROW(14), m->me ? "A computer opponent is needed." : "Choose your slot.");
#undef ROW
}

/* War Wind II's custom games (ours: the original sets them up in a Windows wizard, WARWIND2.EXE
 * 0x463760 and its pages, RES.000 716-769). Drawn on the campaign screen's panel: the maps of
 * DATA/NETWORK by title in its middle box, then the one picked with a slot for each player.
 * Its start, quit, scroll and "main menu" buttons work as on the campaign screen; the main menu
 * button goes back one screen. The race stays the map's (the wizard's race lists are not in). */
#define SETUP2_HEAD 731                /* "Player:" */
#define SETUP2_RACE 761                /* "Race:" */
#define SETUP2_PLAYER 746              /* + slot - 1 */
#define SETUP2_CLOSED 763
#define SETUP2_COMPUTER 765
#define SETUP2_DEFAULT 719             /* "Map Default" */
#define SETUP2_KIND 2303               /* + the game type */
#define SETUP2_DESC 6                  /* description lines shown */
#define SETUP2_ROW 9                   /* the headings' line; slot p on line SETUP2_ROW + p */
#define SETUP2_WHO_X (CAMP2_X + 80)
#define SETUP2_RACE_X (CAMP2_X + 165)

static int list2Rows(const Menu *m) { return m->net ? CAMP2_LINES : CAMP2_LINES - 1; }   /* the list's; the last line, alone, leads to network play */

static int list2At(const Menu *m, int x, int y)
{
	int k = camp2At(x, y), row = y >= CAMP2_Y ? (y - CAMP2_Y) / 12 : -1;
	if (k == 0 || k == 15 || k == 18 || k == 31 || k == 32) return k;
	if (m->screen == MENU_NET) return netAt(m, x, y);
	if (x < CAMP2_X - 2 || x >= CAMP2_X + CAMP2_W || row < 0 || row >= CAMP2_LINES) return -1;
	if (m->screen == MENU_SCENARIOS && row >= list2Rows(m)) return m->net ? -1 : N_OPEN;
	if (m->screen == MENU_SCENARIOS) return m->scenTop + row < m->nscen ? 1000 + m->scenTop + row : -1;
	row -= SETUP2_ROW;
	if (row < 1 || row > 8 || !m->sc.type[row] || x < SETUP2_WHO_X || x >= SETUP2_RACE_X - 4) return -1;
	return S_WHO + row;
}

static int list2Step(Menu *m, Input *in, int here)
{
	int r = MENU_STAY, rows = list2Rows(m), most = m->nscen > rows ? m->nscen - rows : 0;
	if (in->hit[KEY_ESCAPE]) { in->hit[KEY_ESCAPE] = 0; m->screen = m->screen == MENU_SETUP ? MENU_SCENARIOS : MENU_MAIN; m->palChanged = 1; return r; }
	if (m->screen == MENU_SCENARIOS) {
		int was = m->scenPick;
		if (in->hit[KEY_UP] && m->scenPick > 0) m->scenPick--;
		if (in->hit[KEY_DOWN] && m->scenPick < m->nscen - 1) m->scenPick++;
		if (m->scenPick != was) {                           /* the keys keep the pick in sight; the buttons and the wheel may leave it behind */
			if (m->scenPick < m->scenTop) m->scenTop = m->scenPick;
			if (m->scenPick >= m->scenTop + rows) m->scenTop = m->scenPick - rows + 1;
		}
		m->scenTop -= in->wheel;
		if (m->scenTop > most) m->scenTop = most;
		if (m->scenTop < 0) m->scenTop = 0;
	}
	in->wheel = 0;
	in->hit[KEY_UP] = in->hit[KEY_DOWN] = 0;
	if (in->pressed & 1) { m->pressed = here; if (here >= 0) m->sfx = MENU_SFX_ROW; }
	if ((in->released & 1) && m->pressed >= 0 && m->pressed == here) {
		if (here == 15) r = MENU_QUIT;
		else if (here == 18) { m->screen = m->screen == MENU_SETUP ? MENU_SCENARIOS : MENU_MAIN; m->palChanged = 1; }
		else if (m->screen == MENU_SCENARIOS) {
			if (here >= 1000) m->scenPick = here - 1000;
			else if (here == N_OPEN) menuNetOpen(m, "");
			else if (here == 31 && m->scenTop > 0) m->scenTop--;
			else if (here == 32 && m->scenTop < most) m->scenTop++;
			else if (here == 0 && m->scenPick >= 0) menuSetupOpen(m, m->scenPick);
		} else {
			if (here == 0) { if (setupReady(m)) r = MENU_SCENARIO; }
			else if (here >= S_WHO + 1 && here <= S_WHO + 8) setupClick(m, here);
		}
	}
	if (in->hit[KEY_RETURN]) {
		if (m->screen == MENU_SETUP && setupReady(m)) r = MENU_SCENARIO;
		else if (m->screen == MENU_SCENARIOS && m->scenPick >= 0) menuSetupOpen(m, m->scenPick);
	}
	in->hit[KEY_RETURN] = 0;
	if (in->released & 1) m->pressed = -1;
	return r;
}

static void list2Draw(Menu *m, Surface *out, int here, int held)
{
	Rect all = { 0, 0, out->w, out->h };
	const D3grFrame *f = m->kit.frame; char s[128]; int k, p;
	gfxBlit(out, all, &f[0], f[0].x, f[0].y, 1);
	for (k = 0; k < 5; k++) {
		const short *b = camp2Button[k == 0 ? 3 : k == 1 ? 8 : k == 2 ? 9 : k == 3 ? 10 : 11];
		int fr = b[5] + (b[4] == here && held);
		if (fr < m->kit.count && f[fr].pixels) gfxBlit(out, all, &f[fr], f[fr].x, f[fr].y, 0);
	}
	for (k = 0; k < 18; k++)                           /* the labels of the buttons that work: quit, start, main menu */
		if ((k < 2 || k == 8 || k == 9) && (string(m, camp2LabelText[k], s, sizeof s), s[0])) text(&m->font, out, camp2Label[k][0], camp2Label[k][1], s);
#define ROW2(k) (CAMP2_Y + 12 * (k))
	if (m->screen == MENU_NET) { netDraw(m, out, here); return; }
	if (m->screen == MENU_SCENARIOS) {
		for (k = 0; k < list2Rows(m) && m->scenTop + k < m->nscen; k++) {
			int i = m->scenTop + k;
			text(i == m->scenPick || 1000 + i == here ? &m->fontHi : &m->font, out, CAMP2_X, ROW2(k), m->scenTitle[i]);
		}
		if (!m->net) text(here == N_OPEN ? &m->fontHi : &m->font, out, CAMP2_X, ROW2(CAMP2_LINES - 1), "Network game...");   /* ours */
		return;
	}
	{
		const char *d = m->setupDesc;
		text(&m->fontHi, out, CAMP2_X, ROW2(0), m->sc.title);
		for (k = 0; k < m->setupDescLines && k < SETUP2_DESC; k++, d += strlen(d) + 1) text(&m->font, out, CAMP2_X, ROW2(1 + k), d);
		if (m->sc.gameType >= 0 && m->sc.gameType <= 4) { string(m, SETUP2_KIND + (unsigned)m->sc.gameType, s, sizeof s); text(&m->fontHi, out, CAMP2_X, ROW2(SETUP2_DESC + 1), s); }
	}
	string(m, SETUP2_HEAD, s, sizeof s); text(&m->font, out, SETUP2_WHO_X, ROW2(SETUP2_ROW), s);
	string(m, SETUP2_RACE, s, sizeof s); text(&m->font, out, SETUP2_RACE_X, ROW2(SETUP2_ROW), s);
	for (p = 1; p <= 8; p++) {
		if (!m->sc.type[p]) continue;
		string(m, SETUP2_PLAYER + (unsigned)p - 1, s, sizeof s); text(&m->font, out, CAMP2_X, ROW2(SETUP2_ROW + p), s);
		if (m->who[p] == MENU_WHO_YOU) snprintf(s, sizeof s, "You");   /* ours: the wizard shows the player's own name */
		else if (m->who[p] == MENU_WHO_REMOTE) snprintf(s, sizeof s, "%s", m->remoteName[p]);
		else string(m, m->who[p] == MENU_WHO_COMPUTER ? SETUP2_COMPUTER : SETUP2_CLOSED, s, sizeof s);
		text(here == S_WHO + p ? &m->fontHi : &m->font, out, SETUP2_WHO_X, ROW2(SETUP2_ROW + p), s);
		if (m->who[p] == MENU_WHO_CLOSED) continue;
		string(m, SETUP2_DEFAULT, s, sizeof s); text(&m->font, out, SETUP2_RACE_X, ROW2(SETUP2_ROW + p), s);
	}
	if (m->netLine[0]) text(&m->fontHi, out, CAMP2_X, ROW2(CAMP2_LINES - 1), m->netLine);
	else if (!setupReady(m)) text(&m->fontHi, out, CAMP2_X, ROW2(CAMP2_LINES - 1), m->me ? "A computer opponent is needed." : "Choose your slot.");   /* ours */
#undef ROW2
}

/* Joined to another machine's game (network play, ours): its set-up is shown, a click on a slot
 * asks the host for it, Back or Escape leaves; nothing else is ours to change. */
static int joinedStep(Menu *m, Input *in, int here)
{
	if (in->hit[KEY_ESCAPE]) m->leave = 1;
	if ((in->pressed & 1)) m->pressed = here;
	if ((in->released & 1) && m->pressed == here && here >= 0) {
		if (here >= S_WHO + 1 && here <= S_WHO + 8) m->askSlot = here - S_WHO;
		else if (here == (m->two ? 18 : L_BACK)) m->leave = 1;
		else if (m->two && here == 15) return MENU_QUIT;
	}
	if (in->released & 1) m->pressed = -1;
	in->hit[KEY_ESCAPE] = in->hit[KEY_RETURN] = in->hit[KEY_UP] = in->hit[KEY_DOWN] = 0;
	return MENU_STAY;
}

int menuButtons(const Menu *m, int out[][5], int max)
{
	int k, n = 0;
	if (m->page == MENU_PAGE_IDEOLOGY) {              /* the page's own: 200 tick, 201 up, 202 down, 203 back */
		static const short pb[4][5] = { { P_TICK, 230, 382, 262, 414 }, { P_UP, 320, 380, 346, 396 }, { P_DOWN, 320, 400, 346, 416 }, { P_BACK, 412, 382, 444, 414 } };
		for (k = 0; k < 4 && n < max; k++, n++) { int j; for (j = 0; j < 5; j++) out[n][j] = pb[k][j]; }
		return n;
	}
	if (m->page) return 0;                             /* the credits: any click leaves */
	if (m->screen == MENU_NET) {                       /* network play's: N_NAME ... N_JOIN, and Accept (Start) and Back; War Wind II's Quit */
		static const short ww1[2][5] = { { L_ACCEPT, 222, 368, 277, 423 }, { L_BACK, 398, 368, 455, 423 } };
		static const unsigned char rows2[3] = { 3, 8, 11 };
		static const int ids[4] = { N_NAME, N_ADDR, N_HOST, N_JOIN }, at[4] = { NET_ROW_NAME, NET_ROW_ADDR, NET_ROW_HOST, NET_ROW_JOIN };
		if (m->two) for (k = 0; k < 3 && n < max; k++, n++) { const short *b = camp2Button[rows2[k]]; out[n][0] = b[4]; out[n][1] = b[0]; out[n][2] = b[1]; out[n][3] = b[2]; out[n][4] = b[3]; }
		else for (k = 0; k < 2 && n < max; k++, n++) { int j; for (j = 0; j < 5; j++) out[n][j] = ww1[k][j]; }
		for (k = 0; k < 4 && n < max; k++, n++) {
			int y = netRowY(m, at[k]) - (m->two ? 0 : 2);
			out[n][0] = ids[k]; out[n][1] = m->two ? CAMP2_X - 2 : LIST_X - 4; out[n][2] = y; out[n][3] = m->two ? CAMP2_X + CAMP2_W - 1 : 603; out[n][4] = y + (m->two ? 11 : LIST_LINE - 1);
		}
		return n;
	}
	if (m->two && (m->screen == MENU_SCENARIOS || m->screen == MENU_SETUP)) {   /* 0 start, 15 quit, 18 back, 31 and 32 scroll; 1000 + a map; S_WHO + a slot; N_OPEN */
		static const unsigned char rows[5] = { 3, 8, 9, 10, 11 };
		for (k = 0; k < 5 && n < max; k++, n++) { const short *b = camp2Button[rows[k]]; out[n][0] = b[4]; out[n][1] = b[0]; out[n][2] = b[1]; out[n][3] = b[2]; out[n][4] = b[3]; }
		for (k = 0; k < CAMP2_LINES && n < max; k++) {
			int y = CAMP2_Y + 12 * k, id = -1;
			if (m->screen == MENU_SCENARIOS) { if (k >= list2Rows(m)) id = m->net ? -1 : N_OPEN; else if (m->scenTop + k < m->nscen) id = 1000 + m->scenTop + k; }
			else if (k - SETUP2_ROW >= 1 && k - SETUP2_ROW <= 8 && m->sc.type[k - SETUP2_ROW]) id = S_WHO + k - SETUP2_ROW;
			if (id < 0) continue;
			out[n][0] = id; out[n][2] = y; out[n][4] = y + 11;
			out[n][1] = id >= 1000 ? CAMP2_X - 2 : SETUP2_WHO_X; out[n][3] = id >= 1000 ? CAMP2_X + CAMP2_W - 1 : SETUP2_RACE_X - 5; n++;
		}
	} else if (m->two && m->screen == MENU_RACE) {
		for (k = 0; k < 12 && n < max; k++, n++) { out[n][0] = camp2Button[k][4]; out[n][1] = camp2Button[k][0]; out[n][2] = camp2Button[k][1]; out[n][3] = camp2Button[k][2]; out[n][4] = camp2Button[k][3]; }
	} else if (m->two) {
		for (k = 0; k < 11 && n < max; k++, n++) { out[n][0] = main2Button[k][4]; out[n][1] = main2Button[k][0]; out[n][2] = main2Button[k][1]; out[n][3] = main2Button[k][2]; out[n][4] = main2Button[k][3]; }
	} else if (m->screen == MENU_MAIN) {
		for (k = 0; k < 9 && n < max; k++) { out[n][0] = mainButton[k][4]; out[n][1] = mainButton[k][0]; out[n][2] = mainButton[k][1]; out[n][3] = mainButton[k][2]; out[n][4] = mainButton[k][3]; n++; }
	} else if (m->screen == MENU_RACE) {
		for (k = m->optOpen ? (m->panel.sound ? R_COUNT : R_BEGIN) : 0; k < R_COUNT && n < max; k++) {
			const short *b = raceButton[k];
			int x1 = b[0] + b[2];
			if (k < R_BEGIN) { char s[64]; string(m, (unsigned)b[5], s, sizeof s); x1 = b[0] + b[2] + 5 + textWidth(&m->font, s); }
			out[n][0] = k; out[n][1] = b[0]; out[n][2] = b[1]; out[n][3] = x1 - 1; out[n][4] = b[1] + b[3] - 1; n++;
		}
	} else if (m->screen == MENU_SETUP) {
		static const short fixed[2][5] = { { L_ACCEPT, 222, 368, 277, 423 }, { L_BACK, 398, 368, 455, 423 } };
		for (k = 0; k < 2 && n < max; k++, n++) { int j; for (j = 0; j < 5; j++) out[n][j] = fixed[k][j]; }
		for (k = 1; k <= 8 && n + 1 < max; k++) {
			int y = LIST_Y + (SETUP_ROW + k) * LIST_LINE;
			if (!m->sc.type[k]) continue;
			out[n][0] = S_WHO + k; out[n][1] = SETUP_WHO_X; out[n][2] = y; out[n][3] = SETUP_RACE_X - 9; out[n][4] = y + LIST_LINE - 1; n++;
			if (m->who[k] == MENU_WHO_CLOSED) continue;
			out[n][0] = S_RACE + k; out[n][1] = SETUP_RACE_X; out[n][2] = y; out[n][3] = 603; out[n][4] = y + LIST_LINE - 1; n++;
		}
	} else {
		static const short fixed[4][5] = { { L_ACCEPT, 222, 368, 277, 423 }, { L_UP, 315, 376, 357, 396 }, { L_DOWN, 315, 397, 357, 418 }, { L_BACK, 398, 368, 455, 423 } };
		for (k = 0; k < 4 && n < max; k++) { out[n][0] = fixed[k][0]; out[n][1] = fixed[k][1]; out[n][2] = fixed[k][2]; out[n][3] = fixed[k][3]; out[n][4] = fixed[k][4]; n++; }
		if (!m->net && n < max) { out[n][0] = N_OPEN; out[n][1] = NET_OPEN_X - 4; out[n][2] = NET_OPEN_Y - 2; out[n][3] = 199; out[n][4] = NET_OPEN_Y + 13; n++; }
		for (k = m->scenTop; k < m->nscen && k < m->scenTop + LIST_LINES && n < max; k++) {
			int y = LIST_Y + (k - m->scenTop) * LIST_LINE;
			out[n][0] = k; out[n][1] = LIST_X - 4; out[n][2] = y; out[n][3] = 603; out[n][4] = y + LIST_LINE - 1; n++;
		}
	}
	return n;
}

static int at(const Menu *m, int x, int y)
{
	if (!m->two && m->screen == MENU_NET) { int k = listAt(m, x, y); return k == L_ACCEPT || k == L_BACK ? k : netAt(m, x, y); }
	return m->two ? (m->screen == MENU_RACE ? camp2At(x, y) : m->screen == MENU_SCENARIOS || m->screen == MENU_SETUP || m->screen == MENU_NET ? list2At(m, x, y) : main2At(x, y)) : m->screen == MENU_MAIN ? mainAt(x, y) : m->screen == MENU_RACE ? raceAt(m, x, y) : m->screen == MENU_SETUP ? setupAt(m, x, y) : listAt(m, x, y);
}

int menuStep(Menu *m, Input *in)
{
	int k, here = at(m, in->mx, in->my), r = MENU_STAY;
	if (m->editing) {                                  /* typing a name: letters, space, backspace; Enter or a click ends it */
		char *s = m->editing == 1 ? m->leader : m->editing == 2 ? m->clan : m->editing == 3 ? m->netName : m->netAddr;
		size_t most = m->editing <= 2 ? 20 : m->editing == 3 ? sizeof m->netName - 1 : sizeof m->netAddr - 1;
		for (k = 0; k < in->ntext; k++) {
			size_t n = strlen(s);
			if (n < most && (m->editing != 4 || in->text[k] != ' ')) { s[n] = in->text[k]; s[n + 1] = 0; }
		}
		if (in->hit[KEY_BACKSPACE] && *s) s[strlen(s) - 1] = 0;
		if (in->hit[KEY_RETURN] || in->hit[KEY_ESCAPE]) m->editing = 0;
		in->ntext = in->ntyped = 0; in->hit[KEY_BACKSPACE] = in->hit[KEY_RETURN] = in->hit[KEY_ESCAPE] = 0;
		if (!(in->pressed & 1)) return MENU_STAY;
		m->editing = 0;
	}
	if (m->screen == MENU_MAIN && !m->two && !m->page && !m->optOpen) {   /* ours: E opens the map editor */
		int k;
		for (k = 0; k < in->ntyped; k++) if (in->typed[k] == 'e') return MENU_EDITOR;
	}
	in->ntyped = in->ntext = 0;
	if (in->quit) return MENU_QUIT;
	if (pageStep(m, in)) return MENU_STAY;
	if (m->optOpen && menuOptionsStep(m, in)) return MENU_STAY;   /* it took the input */
	if (m->two && m->screen == MENU_RACE) {            /* the campaign screen: pressed and let go on the same button (0x41eaf0, 0x41d810) */
		int most = m->brief2Lines > CAMP2_LINES ? m->brief2Lines - CAMP2_LINES : 0;
		if (in->hit[KEY_ESCAPE]) { in->hit[KEY_ESCAPE] = 0; m->screen = MENU_MAIN; m->palChanged = 1; return MENU_STAY; }   /* ours */
		if (in->hit[KEY_UP] && m->brief2Top > 0) m->brief2Top--;
		if (in->hit[KEY_DOWN] && m->brief2Top < most) m->brief2Top++;
		if (in->pressed & 1) { m->pressed = here; if (here >= 0) m->sfx = MENU_SFX_ROW; }
		if ((in->released & 1) && m->pressed >= 0 && m->pressed == here && !m->optOpen) {   /* ours: with a panel open only the panel takes clicks */
			if (here == 0) r = MENU_CAMPAIGN;
			else if (here == 15) r = MENU_QUIT;
			else if (here == 18) { m->screen = MENU_MAIN; m->palChanged = 1; }
			else if (here == 2) r = MENU_TUTORIAL;
			else if (here == 1) r = MENU_LOAD;
			else if (here == 31) { if (m->brief2Top > 0) m->brief2Top--; }
			else if (here == 32) { if (m->brief2Top < most) m->brief2Top++; }
			else if (here == 14) menuOptionsOpen(m, 0);
			else if (here == 10) menuOptionsOpen(m, 1);
			else if (here == 21) menuPageOpen(m, MENU_PAGE_CREDITS);
			else if (here == 5) m->wantMovie = 2;              /* the films of the maps won (0x41d810 case 5) */
			else if (here != 4) m->notYet = platMillis() + 2000;
		}
		if (in->released & 1) m->pressed = -1;
		in->hit[KEY_RETURN] = 0;
		return r;
	}
	if (m->screen == MENU_NET) return netStep(m, in, here);
	if (m->net == 2 && (m->screen == MENU_SCENARIOS || m->screen == MENU_SETUP)) return joinedStep(m, in, here);
	if (m->two && (m->screen == MENU_SCENARIOS || m->screen == MENU_SETUP)) return list2Step(m, in, here);
	if (m->two) {                                      /* War Wind II's main menu: a click is a button pressed and let go on it (0x424ee0, 0x424610) */
		if (in->hit[KEY_ESCAPE]) { in->hit[KEY_ESCAPE] = 0; return MENU_QUIT; }
		if (in->pressed & 1) { m->pressed = here; if (here >= 0) m->sfx = MENU_SFX_ROW; }
		if ((in->released & 1) && m->pressed >= 0 && m->pressed == here) {
			if (here >= 1 && here <= 4) camp2Open(m, campaignOf[here]);   /* the campaign's screen, state 3 (0x420000) */
			else if (here == 10) r = MENU_TUTORIAL;
			else if (here == 7) r = MENU_LOAD;
			else if (here == 8) r = MENU_QUIT;
			else if (here == 6) menuPageOpen(m, MENU_PAGE_CREDITS);
			else if (here == 5) m->wantMovie = 1;           /* the opening film (0x424610 case 5) */
			else if (here == 0) { m->screen = MENU_SCENARIOS; m->palChanged = 1; }   /* multi-player: our own list of the custom games, for one person against the computer */
			else if (here == 9) r = MENU_EDITOR;          /* the scenario editor: ours (editor.c) */
		}
		if (in->released & 1) m->pressed = -1;
		in->hit[KEY_RETURN] = 0;
		return r;
	}
	if (in->hit[KEY_ESCAPE]) {
		in->hit[KEY_ESCAPE] = 0;
		if (m->screen == MENU_MAIN) return MENU_QUIT;
		if (m->screen == MENU_SETUP) { m->screen = MENU_SCENARIOS; return MENU_STAY; }
		m->screen = MENU_MAIN; picture(m, MAIN_PICTURE);
		return MENU_STAY;
	}
	if (m->screen == MENU_SCENARIOS) {
		int was = m->scenPick, most = m->nscen > LIST_LINES ? m->nscen - LIST_LINES : 0;
		if (in->hit[KEY_UP] && m->scenPick > 0) m->scenPick--;
		if (in->hit[KEY_DOWN] && m->scenPick < m->nscen - 1) m->scenPick++;
		in->hit[KEY_UP] = in->hit[KEY_DOWN] = 0;
		if (m->scenPick != was) {                           /* the keys keep the pick in sight; the arrows and the wheel may leave it behind */
			if (m->scenPick < m->scenTop) m->scenTop = m->scenPick;
			if (m->scenPick >= m->scenTop + LIST_LINES) m->scenTop = m->scenPick - LIST_LINES + 1;
		}
		m->scenTop -= in->wheel;
		if (m->scenTop > most) m->scenTop = most;
		if (m->scenTop < 0) m->scenTop = 0;
	}
	in->wheel = 0;
	if (in->pressed & 1) {
		m->pressed = here;
		if (here >= 0)                                  /* ours for the list and setup, by the kind of button */
			m->sfx = m->screen == MENU_MAIN ? MENU_SFX_ROW
			       : m->screen == MENU_RACE ? (here == R_BEGIN ? MENU_SFX_TICK : here == R_BACK ? MENU_SFX_BACK : MENU_SFX_ROW)
			       : here == L_ACCEPT ? MENU_SFX_TICK : here == L_BACK ? MENU_SFX_BACK : here == L_UP || here == L_DOWN || here >= S_WHO ? MENU_SFX_ARROW : MENU_SFX_ROW;
	}
	if ((in->released & 1) && m->pressed >= 0 && m->pressed == here) {
		if (m->screen == MENU_MAIN) {
			if (here >= 1 && here <= 4) { m->race = here - 1; names(m); m->screen = MENU_RACE; picture(m, RACE_PICTURE + m->race); }
			else if (here == 0) { m->screen = MENU_SCENARIOS; picture(m, LIST_PICTURE); }
			else if (here == 5) m->wantMovie = 1;
			else if (here == 6) menuPageOpen(m, MENU_PAGE_CREDITS);
			else if (here == 7) r = MENU_LOAD;
			else if (here == 8) r = MENU_QUIT;
		} else if (m->screen == MENU_RACE) {
			if (here == R_BEGIN) r = MENU_CAMPAIGN;
			else if (here == R_BUILTIN) r = MENU_BUILTIN;
			else if (here == R_LOAD) r = MENU_LOAD;
			else if (here == R_OPTIONS) menuOptionsOpen(m, 0);
			else if (here == R_SOUND) menuOptionsOpen(m, 1);
			else if (here == R_CINEMATICS) m->wantMovie = 2;
			else if (here == R_IDEOLOGY) { m->optOpen = 0; menuPageOpen(m, MENU_PAGE_IDEOLOGY); }
			else if (here == R_CREDITS) menuPageOpen(m, MENU_PAGE_CREDITS);
			else if (here == R_QUIT) r = MENU_QUIT;
			else if (here == R_BACK) { m->optOpen = 0; m->screen = MENU_MAIN; picture(m, MAIN_PICTURE); }
			else if (here == R_LEADER) m->editing = 1;
			else if (here == R_CLAN) m->editing = 2;
		} else if (m->screen == MENU_SETUP) {
			if (here == L_BACK) m->screen = MENU_SCENARIOS;
			else if (here == L_ACCEPT) { if (setupReady(m)) r = MENU_SCENARIO; }
			else setupClick(m, here);
		} else {
			if (here >= 0 && here < m->nscen) m->scenPick = here;
			else if (here == N_OPEN) menuNetOpen(m, "");
			else if (here == L_UP && m->scenTop > 0) m->scenTop--;
			else if (here == L_DOWN && m->scenTop + LIST_LINES < m->nscen) m->scenTop++;
			else if (here == L_BACK) { m->screen = MENU_MAIN; picture(m, MAIN_PICTURE); }
			else if (here == L_ACCEPT && m->scenPick >= 0) menuSetupOpen(m, m->scenPick);
		}
	}
	if (m->screen == MENU_SETUP && in->hit[KEY_RETURN] && setupReady(m)) r = MENU_SCENARIO;
	else if (m->screen == MENU_SCENARIOS && in->hit[KEY_RETURN] && m->scenPick >= 0) menuSetupOpen(m, m->scenPick);
	in->hit[KEY_RETURN] = 0;
	if (in->released & 1) m->pressed = -1;
	return r;
}

static void menuDrawIn(Menu *m, Surface *out, const Input *in);

/* On the scenario list's palette the recoloured fonts are drawn (see recolourFont). */
void menuDraw(Menu *m, Surface *out, const Input *in)
{
	if (m->fontLOk && menuPalette(m) == m->pal2 && !m->two) {
		D3gr f = m->font, h = m->fontHi;
		m->font = m->fontL; m->fontHi = m->fontHiL;
		menuDrawIn(m, out, in);
		m->fontL = m->font; m->fontHiL = m->fontHi; m->font = f; m->fontHi = h;
		return;
	}
	menuDrawIn(m, out, in);
}

static void menuDrawIn(Menu *m, Surface *out, const Input *in)
{
	Rect all = { 0, 0, out->w, out->h };
	int here = at(m, in->mx, in->my), held = (in->buttons & 1) && m->pressed >= 0 && m->pressed == here, k;
	char s[128];
	if (m->page >= MENU_PAGE_CREDITS) { pageDraw(m, out, in); return; }
	if (m->page) here = -1;
	if (m->two && (m->screen == MENU_SCENARIOS || m->screen == MENU_SETUP || m->screen == MENU_NET)) { list2Draw(m, out, here, held); return; }
	if (m->two && m->screen == MENU_RACE) {
		const D3grFrame *f = m->kit.frame;
		gfxBlit(out, all, &f[0], f[0].x, f[0].y, 1);
		if (m->optOpen) here = -1;
		for (k = 0; k < 12; k++) {
			int fr = camp2Button[k][5] + ((k == 0 && !m->optOpen) || (camp2Button[k][4] == here && held));   /* the briefing's is lit while it shows */
			if (fr < m->kit.count && f[fr].pixels) gfxBlit(out, all, &f[fr], f[fr].x, f[fr].y, 0);
		}
		if (m->optOpen && m->kit.count > 27 && f[27].pixels) gfxBlit(out, all, &f[27], f[27].x, f[27].y, 0);   /* the plate over the scroll buttons */
		for (k = 0; k < 18; k++)
			if (string(m, camp2LabelText[k], s, sizeof s), s[0]) text(&m->font, out, camp2Label[k][0], camp2Label[k][1], s);
		for (k = 0; k < CAMP2_LINES && !m->optOpen && m->brief2Top + k < m->brief2Lines; k++) {
			const char *line = m->brief2; int j;
			for (j = 0; j < m->brief2Top + k; j++) line += strlen(line) + 1;
			text(&m->font, out, CAMP2_X, CAMP2_Y + 12 * k, line);
		}
		if (m->notYet && platMillis() < m->notYet) text(&m->font, out, 320 - textWidth(&m->font, "NOT IN YET") / 2, 462, "NOT IN YET");   /* ours */
		if (m->optOpen) menuOptionsDraw(m, out, in);
		return;
	}
	if (m->picOk && m->pic.count) gfxBlit(out, all, &m->pic.frame[0], 0, 0, 1);
	if (m->two) {
		if (m->notYet && platMillis() < m->notYet) snprintf(s, sizeof s, "NOT IN YET");   /* ours */
		else if (here >= 0) string(m, MAIN2_HINTS + (unsigned)here, s, sizeof s);
		else s[0] = 0;
		if (s[0]) text(&m->font, out, (630 - textWidth(&m->font, s)) / 2, MAIN2_HINT_Y, s);
		(void)held; (void)k;
		return;
	}
	if (m->screen == MENU_MAIN) {
		if (here >= 0) {                               /* the hint, centred at the bottom */
			string(m, MAIN_HINTS + (unsigned)here, s, sizeof s);
			text(&m->font, out, 320 - textWidth(&m->font, s) / 2, 465, s);
		} else if (!m->optOpen && !m->page) {         /* ours: War Wind's menu has no editor button (its editor was a program of its own) */
			snprintf(s, sizeof s, "E: map editor");
			text(&m->font, out, 320 - textWidth(&m->font, s) / 2, 465, s);
		}
	} else if (m->screen == MENU_RACE) {
		for (k = m->optOpen ? R_BEGIN : 0; k < R_COUNT; k++) {
			const short *b = raceButton[k];
			int hi = k == here || (k == R_LEADER && m->editing == 1) || (k == R_CLAN && m->editing == 2);
			if ((m->optOpen && m->panel.sound) || m->page) continue;      /* WW.EXE: the sound panel hides the rest; so does the ideology page (seen) */
			if (b[4] >= 0 && m->kitOk && b[4] + 1 < m->kit.count)
				gfxBlit(out, all, &m->kit.frame[b[4] + (k == here && held)], b[0], b[1], 0);
			string(m, (unsigned)b[5], s, sizeof s);
			if (k < R_BEGIN) text(hi ? &m->fontHi : &m->font, out, b[0] + b[2] + 4, b[1] + 15, s);
			else if (k < R_LEADER) text(hi ? &m->fontHi : &m->font, out, b[0] + 25 - (textWidth(&m->font, s) + 1) / 2, 463, s);   /* measured */
			else {                                     /* a name: its heading above, the name in its box */
				const char *name = k == R_LEADER ? m->leader : m->clan;
				int cx = b[0] + 68, r, c;          /* measured: the heading and name centred 68 in */
				for (r = 0; r < 3 && m->tilesOk; r++)
					for (c = 0; c < 9; c++) {
						int t = boxTile[r][c];
						if (t >= 0 && t < m->tiles.count && m->tiles.frame[t].pixels)
							gfxBlit(out, all, &m->tiles.frame[t], b[0] + 16 * c + m->tiles.frame[t].x, b[1] + 16 * r + m->tiles.frame[t].y, 0);
					}
				text(&m->font, out, cx - (textWidth(&m->font, s) + 1) / 2, 0, s);
				snprintf(s, sizeof s, "%s%s", name, hi && m->editing ? "_" : "");
				text(hi ? &m->fontHi : &m->font, out, cx - (textWidth(&m->font, s) + 1) / 2, 32, s);
			}
		}
		if (m->optOpen) menuOptionsDraw(m, out, in);
		if (m->page == MENU_PAGE_IDEOLOGY) pageDraw(m, out, in);
	} else if (m->screen == MENU_SETUP) {
		setupDraw(m, out, here);
		text(&m->font, out, 22, 366, "CUSTOM SCENARIOS");
	} else if (m->screen == MENU_NET) {
		netDraw(m, out, here);
		text(&m->font, out, 22, 366, "NETWORK GAME");
	} else {
		for (k = 0; k < LIST_LINES && m->scenTop + k < m->nscen; k++) {
			int i = m->scenTop + k;
			text(i == m->scenPick || i == here ? &m->fontHi : &m->font, out, LIST_X, LIST_Y + k * LIST_LINE + 2, m->scenTitle[i]);
		}
		text(&m->font, out, 22, 366, "CUSTOM SCENARIOS");
		if (!m->net) text(here == N_OPEN ? &m->fontHi : &m->font, out, NET_OPEN_X, NET_OPEN_Y, "NETWORK GAME");   /* ours */
	}
}

void menuShowScreen(Menu *m)
{
	if (m->two && m->net) { if (m->screen == MENU_MAIN) picture(m, MAIN2_PICTURE); m->palChanged = 1; return; }   /* network play's lobby stays where it is */
	if (m->two && m->screen == MENU_NET) { m->palChanged = 1; return; }   /* network play's screen, after a network game or a failed join */
	if (m->two) { m->screen = MENU_MAIN; picture(m, MAIN2_PICTURE); return; }   /* War Wind II comes back to its main menu (0x41d810, button 7) */
	picture(m, m->screen == MENU_MAIN ? MAIN_PICTURE : m->screen == MENU_RACE ? RACE_PICTURE + m->race : LIST_PICTURE);
	if (m->screen == MENU_RACE) names(m);
}

/* The options panel over the race menu: the menu's box pieces and kit, at 328. */
void menuOptionsOpen(Menu *m, int sound)
{
	int k;
	OptPanel *p = &m->panel;
	if (!m->opt) return;
	if (m->two) {                                      /* War Wind II's campaign screen: its in-play panels, as ui2OptionsDress dresses them (ours:
	                                                      the game has smaller ones of its own here, 0x41f6e0 and 0x41fd60) */
		p->opt = m->opt; p->x = 144; p->path = m->optPath;
		p->tiles = m->box2Ok ? &m->box2 : NULL; p->kit = m->opt2Ok ? &m->opt2 : NULL; p->font = &m->font;
		for (k = 0; k < 5; k++) string(m, 0x369 + (unsigned)k, p->label[k], sizeof p->label[k]);
		string(m, 0x41d, p->label[5], sizeof p->label[5]);
		snprintf(p->label[6], sizeof p->label[6], "%s", "Full Screen Films");   /* ours, as in play */
		for (k = 0; k < 2; k++) string(m, 0x35b + (unsigned)k, p->volume[k], sizeof p->volume[k]);
		string(m, 0x35d, p->off, sizeof p->off); string(m, 0x35e, p->on, sizeof p->on);
		p->ntrack = 9;
		for (k = 0; k < 9; k++) string(m, 0x35f + (unsigned)k, p->track[k], sizeof p->track[k]);
		p->sound = sound;
		optPanelOpen(p);
		m->optOpen = 1;
		return;
	}
	p->opt = m->opt; p->x = 328; p->path = m->optPath;
	p->tiles = m->tilesOk ? &m->tiles : NULL; p->kit = m->kitOk ? &m->kit : NULL; p->font = &m->font;
	for (k = 0; k < 7; k++) string(m, optPanelLabel[k], p->label[k], sizeof p->label[k]);
	string(m, 643, p->off, sizeof p->off); string(m, 644, p->on, sizeof p->on);
	p->sound = sound;
	for (k = 0; k < 2; k++) string(m, 641 + k, p->volume[k], sizeof p->volume[k]);
	for (k = 0; k < 10; k++) string(m, 645 + k, p->track[k], sizeof p->track[k]);
	optPanelOpen(p);
	m->optOpen = 1;
}

int menuOptionsStep(Menu *m, Input *in)
{
	int r;
	if (!m->optOpen) return 0;
	r = optPanelStep(&m->panel, in);
	if (m->panel.sfx) { m->sfx = m->panel.sfx; m->panel.sfx = 0; }
	if (!m->panel.open) m->optOpen = 0;
	return r;
}

void menuOptionsDraw(Menu *m, Surface *out, const Input *in) { if (m->optOpen) optPanelDraw(&m->panel, out, in); }
