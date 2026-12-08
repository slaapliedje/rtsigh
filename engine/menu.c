/* The menus before play (menu.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "scenario.h"

#define MAIN_PICTURE 5                 /* RES.004; palette RES.001 entry 1 for every menu here */
#define RACE_PICTURE 6                 /* + race */
#define LIST_PICTURE 31                /* the original's scenario list picture */
#define RACE_KIT 14
#define MENU_PALETTE 1
#define BOX_TILES 201                  /* RES.001: the 16 x 16 pieces the name boxes are built of */
#define FONT 247                       /* RES.001; 248 the same letters highlighted */
#define MAIN_HINTS 606                 /* RES.000: the main menu's hints, by button */
#define DEFAULT_LEADER 1077            /* + race: "Druk Angrak" ... */
#define DEFAULT_CLAN 1081              /* + race: "House Mondra" ... */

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
	return 0;
}

static void names(Menu *m)
{
	string(m, DEFAULT_LEADER + (unsigned)m->race, m->leader, sizeof m->leader);
	string(m, DEFAULT_CLAN + (unsigned)m->race, m->clan, sizeof m->clan);
}

int menuOpen(Menu *m, const char *dir)
{
	char path[1024]; uint32_t n; const uint8_t *p; D3gr pal; int i;
	memset(m, 0, sizeof *m);
	snprintf(path, sizeof path, "%s/Data/RES.001", dir); if (resOpen(&m->r1, path)) return -1;
	snprintf(path, sizeof path, "%s/Data/RES.004", dir); if (resOpen(&m->r4, path)) return -1;
	snprintf(path, sizeof path, "%s/Data/RES.000", dir); if (resOpen(&m->text, path)) return -1;
	if (!(p = resEntry(&m->r1, MENU_PALETTE, &n)) || d3grParse(&pal, p, n) || !pal.palette) return -1;
	for (i = 0; i < 768; i++) m->pal[i] = (uint8_t)(pal.palette[i] << 2);   /* 6-bit values x 4, as the game shows them */
	d3grFree(&pal);
	if ((p = resEntry(&m->r1, FONT, &n)) && !d3grParse(&m->font, p, n)) {
		if ((p = resEntry(&m->r1, FONT + 1, &n)) && !d3grParse(&m->fontHi, p, n)) m->fontOk = 1;
		else d3grFree(&m->font);
	}
	if ((p = resEntry(&m->r4, RACE_KIT, &n)) && !d3grParse(&m->kit, p, n)) m->kitOk = 1;
	if ((p = resEntry(&m->r1, BOX_TILES, &n)) && !d3grParse(&m->tiles, p, n)) m->tilesOk = 1;
	if (!m->fontOk || picture(m, MAIN_PICTURE)) return -1;
	m->nscen = scenarioList(dir, m->scenTitle, m->scenMap, MENU_MAX_SCENARIOS);
	m->pressed = -1; m->scenPick = -1;
	names(m);
	return 0;
}

void menuFree(Menu *m)
{
	if (m->picOk) d3grFree(&m->pic);
	if (m->kitOk) d3grFree(&m->kit);
	if (m->tilesOk) d3grFree(&m->tiles);
	if (m->fontOk) { d3grFree(&m->font); d3grFree(&m->fontHi); }
	resClose(&m->r1); resClose(&m->r4); resClose(&m->text);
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
	return L_NONE;
}

int menuButtons(const Menu *m, int out[][5], int max)
{
	int k, n = 0;
	if (m->screen == MENU_MAIN) {
		for (k = 0; k < 9 && n < max; k++) { out[n][0] = mainButton[k][4]; out[n][1] = mainButton[k][0]; out[n][2] = mainButton[k][1]; out[n][3] = mainButton[k][2]; out[n][4] = mainButton[k][3]; n++; }
	} else if (m->screen == MENU_RACE) {
		for (k = m->optOpen ? (m->panel.sound ? R_COUNT : R_BEGIN) : 0; k < R_COUNT && n < max; k++) {
			const short *b = raceButton[k];
			int x1 = b[0] + b[2];
			if (k < R_BEGIN) { char s[64]; string(m, (unsigned)b[5], s, sizeof s); x1 = b[0] + b[2] + 5 + textWidth(&m->font, s); }
			out[n][0] = k; out[n][1] = b[0]; out[n][2] = b[1]; out[n][3] = x1 - 1; out[n][4] = b[1] + b[3] - 1; n++;
		}
	} else {
		static const short fixed[4][5] = { { L_ACCEPT, 222, 368, 277, 423 }, { L_UP, 315, 376, 357, 396 }, { L_DOWN, 315, 397, 357, 418 }, { L_BACK, 398, 368, 455, 423 } };
		for (k = 0; k < 4 && n < max; k++) { out[n][0] = fixed[k][0]; out[n][1] = fixed[k][1]; out[n][2] = fixed[k][2]; out[n][3] = fixed[k][3]; out[n][4] = fixed[k][4]; n++; }
		for (k = m->scenTop; k < m->nscen && k < m->scenTop + LIST_LINES && n < max; k++) {
			int y = LIST_Y + (k - m->scenTop) * LIST_LINE;
			out[n][0] = k; out[n][1] = LIST_X - 4; out[n][2] = y; out[n][3] = 603; out[n][4] = y + LIST_LINE - 1; n++;
		}
	}
	return n;
}

static int at(const Menu *m, int x, int y)
{
	return m->screen == MENU_MAIN ? mainAt(x, y) : m->screen == MENU_RACE ? raceAt(m, x, y) : listAt(m, x, y);
}

int menuStep(Menu *m, Input *in)
{
	int k, here = at(m, in->mx, in->my), r = MENU_STAY;
	if (m->editing) {                                  /* typing a name: letters, space, backspace; Enter or a click ends it */
		char *s = m->editing == 1 ? m->leader : m->clan;
		for (k = 0; k < in->ntext; k++) {
			size_t n = strlen(s);
			if (n < 20) { s[n] = in->text[k]; s[n + 1] = 0; }
		}
		if (in->hit[KEY_BACKSPACE] && *s) s[strlen(s) - 1] = 0;
		if (in->hit[KEY_RETURN] || in->hit[KEY_ESCAPE]) m->editing = 0;
		in->ntext = in->ntyped = 0; in->hit[KEY_BACKSPACE] = in->hit[KEY_RETURN] = in->hit[KEY_ESCAPE] = 0;
		if (!(in->pressed & 1)) return MENU_STAY;
		m->editing = 0;
	}
	in->ntyped = in->ntext = 0;
	if (in->quit) return MENU_QUIT;
	if (m->optOpen && menuOptionsStep(m, in)) return MENU_STAY;   /* it took the input */
	if (in->hit[KEY_ESCAPE]) {
		in->hit[KEY_ESCAPE] = 0;
		if (m->screen == MENU_MAIN) return MENU_QUIT;
		m->screen = MENU_MAIN; picture(m, MAIN_PICTURE);
		return MENU_STAY;
	}
	if (m->screen == MENU_SCENARIOS) {
		if (in->hit[KEY_UP] && m->scenPick > 0) m->scenPick--;
		if (in->hit[KEY_DOWN] && m->scenPick < m->nscen - 1) m->scenPick++;
		in->hit[KEY_UP] = in->hit[KEY_DOWN] = 0;
		if (m->scenPick >= 0 && m->scenPick < m->scenTop) m->scenTop = m->scenPick;
		if (m->scenPick >= m->scenTop + LIST_LINES) m->scenTop = m->scenPick - LIST_LINES + 1;
	}
	if (in->pressed & 1) m->pressed = here;
	if ((in->released & 1) && m->pressed >= 0 && m->pressed == here) {
		if (m->screen == MENU_MAIN) {
			if (here >= 1 && here <= 4) { m->race = here - 1; names(m); m->screen = MENU_RACE; picture(m, RACE_PICTURE + m->race); }
			else if (here == 0) { m->screen = MENU_SCENARIOS; picture(m, LIST_PICTURE); }
			else if (here == 5) m->wantMovie = 1;
			else if (here == 7) r = MENU_LOAD;
			else if (here == 8) r = MENU_QUIT;
		} else if (m->screen == MENU_RACE) {
			if (here == R_BEGIN) r = MENU_CAMPAIGN;
			else if (here == R_LOAD) r = MENU_LOAD;
			else if (here == R_OPTIONS) menuOptionsOpen(m, 0);
			else if (here == R_SOUND) menuOptionsOpen(m, 1);
			else if (here == R_CINEMATICS) m->wantMovie = 2;
			else if (here == R_QUIT) r = MENU_QUIT;
			else if (here == R_BACK) { m->optOpen = 0; m->screen = MENU_MAIN; picture(m, MAIN_PICTURE); }
			else if (here == R_LEADER) m->editing = 1;
			else if (here == R_CLAN) m->editing = 2;
		} else {
			if (here >= 0 && here < m->nscen) m->scenPick = here;
			else if (here == L_UP && m->scenTop > 0) m->scenTop--;
			else if (here == L_DOWN && m->scenTop + LIST_LINES < m->nscen) m->scenTop++;
			else if (here == L_BACK) { m->screen = MENU_MAIN; picture(m, MAIN_PICTURE); }
			else if (here == L_ACCEPT && m->scenPick >= 0) r = MENU_SCENARIO;
		}
	}
	if (m->screen == MENU_SCENARIOS && in->hit[KEY_RETURN] && m->scenPick >= 0) r = MENU_SCENARIO;
	in->hit[KEY_RETURN] = 0;
	if (in->released & 1) m->pressed = -1;
	if (r == MENU_SCENARIO) snprintf(m->map, sizeof m->map, "%s", m->scenMap[m->scenPick]);
	return r;
}

void menuDraw(Menu *m, Surface *out, const Input *in)
{
	Rect all = { 0, 0, out->w, out->h };
	int here = at(m, in->mx, in->my), held = (in->buttons & 1) && m->pressed >= 0 && m->pressed == here, k;
	char s[128];
	if (m->picOk && m->pic.count) gfxBlit(out, all, &m->pic.frame[0], 0, 0, 1);
	if (m->screen == MENU_MAIN) {
		if (here >= 0) {                               /* the hint, centred at the bottom */
			string(m, MAIN_HINTS + (unsigned)here, s, sizeof s);
			text(&m->font, out, 320 - textWidth(&m->font, s) / 2, 465, s);
		}
	} else if (m->screen == MENU_RACE) {
		for (k = m->optOpen ? R_BEGIN : 0; k < R_COUNT; k++) {
			const short *b = raceButton[k];
			int hi = k == here || (k == R_LEADER && m->editing == 1) || (k == R_CLAN && m->editing == 2);
			if (m->optOpen && m->panel.sound) continue;      /* WW.EXE: the sound panel hides the rest */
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
	} else {
		for (k = 0; k < LIST_LINES && m->scenTop + k < m->nscen; k++) {
			int i = m->scenTop + k;
			text(i == m->scenPick || i == here ? &m->fontHi : &m->font, out, LIST_X, LIST_Y + k * LIST_LINE + 2, m->scenTitle[i]);
		}
		text(&m->font, out, 22, 366, "CUSTOM SCENARIOS");
	}
}

void menuShowScreen(Menu *m)
{
	picture(m, m->screen == MENU_MAIN ? MAIN_PICTURE : m->screen == MENU_RACE ? RACE_PICTURE + m->race : LIST_PICTURE);
	if (m->screen == MENU_RACE) names(m);
}

/* The options panel over the race menu: the menu's box pieces and kit, at 328. */
void menuOptionsOpen(Menu *m, int sound)
{
	int k;
	OptPanel *p = &m->panel;
	if (!m->opt) return;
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
	if (!m->panel.open) m->optOpen = 0;
	return r;
}

void menuOptionsDraw(Menu *m, Surface *out, const Input *in) { if (m->optOpen) optPanelDraw(&m->panel, out, in); }
