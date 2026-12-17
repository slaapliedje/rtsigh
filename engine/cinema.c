#include <strings.h>
#include "cinema.h"
#include "smacker.h"
#include "movie.h"
#include "../platform/plat.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CAPTION_FONT 250               /* RES.001: capitals only (the one font whose widths fit what was seen) */
#define CAPTION_FIRST 746              /* RES.000: the first subtitle */
#define CAPTION_X 320
#define CAPTION_Y 400                  /* the pen of the first line (capitals from 402, seen) */
#define CAPTION_DY 20                  /* seen: capitals from 402 and from 422 */
#define CAPTION_WIDTH 608              /* seen: a line 599 wide; the widest allowed is assumed */
#define SPARE 40                       /* palette entries before the colour cube */

typedef struct { int from, to, text; } Caption;

void cinemaOpen(Cinema *c, const char *dir, const Res *r1, const Res *text)
{
	char path[1100]; uint32_t n; const uint8_t *p; int i;
	memset(c, 0, sizeof *c);
	snprintf(c->dir, sizeof c->dir, "%s", dir);
	if (r1) { c->r1 = *r1; c->r1Ok = 2; }               /* 2: borrowed, not closed here */
	else { snprintf(path, sizeof path, "%s/Data/RES.001", dir); c->r1Ok = !resOpen(&c->r1, path); }
	if (text) { c->text = *text; c->textOk = 2; }
	else { snprintf(path, sizeof path, "%s/Data/RES.000", dir); c->textOk = !resOpen(&c->text, path); }
	for (i = 0; i < 216; i++) {                         /* the cube after the spare entries */
		c->cube[i] = (uint8_t)(SPARE + i);
		c->pal[(SPARE + i) * 3] = (uint8_t)(i / 36 * 51); c->pal[(SPARE + i) * 3 + 1] = (uint8_t)(i / 6 % 6 * 51); c->pal[(SPARE + i) * 3 + 2] = (uint8_t)(i % 6 * 51);
	}
	c->pal[3] = c->pal[4] = c->pal[5] = 255; c->pal[6] = c->pal[7] = c->pal[8] = 192; c->pal[9] = c->pal[10] = c->pal[11] = 128; c->pal[12] = c->pal[13] = c->pal[14] = 2;
	if (c->r1Ok && (p = resEntry(&c->r1, CAPTION_FONT, &n)) && !d3grParse(&c->font, p, n)) {
		c->fontOk = 1;
		/* the font is drawn in the fixed colours 255, 7 and 248 (seen: white, 192 and 128) with an
		 * outline in 10 (seen: 2, 2, 2) */
		for (i = 1; i < 256; i++) c->ink[i] = (uint8_t)(i == 255 ? 1 : i == 7 ? 2 : i == 248 ? 3 : 4);
	}
}

void cinemaClose(Cinema *c)
{
	if (c->fontOk) d3grFree(&c->font);
	if (c->r1Ok == 1) resClose(&c->r1);
	if (c->textOk == 1) resClose(&c->text);
	memset(c, 0, sizeof *c);
}

static int advance(const D3gr *g, uint8_t ch)
{
	const D3grFrame *f = ch < g->count ? &g->frame[ch] : NULL;
	if (!f || !f->w) return 4;
	return f->x + f->w - (g->font ? 1 : 0);
}

static int width(const D3gr *g, const char *s, int n)
{
	int x = 0;
	for (; n > 0 && *s; s++, n--) x += advance(g, (uint8_t)*s);
	return x;
}

static void line(const Cinema *c, Surface *out, int x, int y, const char *s, int n)
{
	for (; n > 0 && *s; s++, n--) {
		uint8_t ch = (uint8_t)*s;
		const D3grFrame *f = ch < c->font.count ? &c->font.frame[ch] : NULL;
		if (f && f->pixels && ch != ' ') {
			int px, py;
			for (py = 0; py < f->h; py++)
				for (px = 0; px < f->w; px++) {
					int v = f->pixels[py * f->w + px], ox = x + f->x + px, oy = y + f->y + py;
					if (v && ox >= 0 && ox < out->w && oy >= 0 && oy < out->h) out->px[(size_t)oy * (size_t)out->pitch + (size_t)ox] = c->ink[v];
				}
		}
		x += advance(&c->font, ch);
	}
}

/* A subtitle, broken at spaces into lines no wider than CAPTION_WIDTH, each centred. */
static void caption(const Cinema *c, Surface *out, int index)
{
	uint32_t n; const uint8_t *p;
	char t[512]; int len, at = 0, y = CAPTION_Y;
	if (!c->fontOk || !c->textOk || index < 0 || (uint32_t)(CAPTION_FIRST + index) >= c->text.count) return;
	if (!(p = resEntry(&c->text, (uint32_t)(CAPTION_FIRST + index), &n))) return;
	snprintf(t, sizeof t, "%.*s", (int)(n < sizeof t - 1 ? n : sizeof t - 1), (const char *)p);
	len = (int)strlen(t);
	while (at < len) {
		int end = at, k = at, w;
		while (t[at] == ' ') at++;
		for (k = at; k <= len; k++)
			if (k == len || t[k] == ' ') {
				if (width(&c->font, t + at, k - at) > CAPTION_WIDTH && end > at) break;
				end = k;
			}
		if (end <= at) end = len;
		w = width(&c->font, t + at, end - at);
		line(c, out, CAPTION_X - w / 2, y, t + at, end - at);
		y += CAPTION_DY; at = end;
	}
}

/* The movie's lines of Data/VIDS.CAP: "[NAME]", then "CAPTION = from to text  from to text ...". */
static int captions(const Cinema *c, const char *name, Caption *cap, int max)
{
	char path[1100], ln[512], want[32];
	const char *base = strrchr(name, '/');
	FILE *f; int n = 0, mine = 0, i;
	base = base ? base + 1 : name;
	snprintf(want, sizeof want, "[%s]", base);
	for (i = 0; want[i]; i++) want[i] = (char)toupper((unsigned char)want[i]);
	snprintf(path, sizeof path, "%s/Data/VIDS.CAP", c->dir);
	if (!(f = fopen(path, "r"))) return 0;
	while (fgets(ln, sizeof ln, f)) {
		if (ln[0] == '[') {
			for (i = 0; ln[i] && ln[i] != ']'; i++) ln[i] = (char)toupper((unsigned char)ln[i]);
			mine = !strncmp(ln, want, strlen(want));
		} else if (mine && !strncmp(ln, "CAPTION", 7)) {
			char *p = strchr(ln, '=');
			while (p && n < max) {
				char *e; long a, b, t;
				a = strtol(p + 1, &e, 10); if (e == p + 1) break;
				p = e; b = strtol(p, &e, 10); if (e == p) break;
				p = e; t = strtol(p, &e, 10); if (e == p) break;
				p = e - 1;
				cap[n].from = (int)a; cap[n].to = (int)b; cap[n].text = (int)t; n++;
			}
			break;
		}
	}
	fclose(f);
	return n;
}

/* War Wind II's films: name ends in ".SMK" and is under DATA, as "VIDS/CINE/SUN01.SMK". The
 * picture keeps its own palette, 640 wide; a file of 160 lines that wants black lines between
 * (flag 2) shows as 320, one that wants each line twice (flag 4) as well, in the middle of the
 * screen. No subtitles: War Wind II has none. */
static int isSmk(const char *name) { size_t n = strlen(name); return n > 4 && !strcasecmp(name + n - 4, ".SMK"); }

static int openSmk(const Cinema *c, const char *name, Smk *m)
{
	char path[1200]; int i;
	snprintf(path, sizeof path, "%s/DATA/%s", c->dir, name);
	for (i = 0; path[i]; i++) if (path[i] == '\\') path[i] = '/';
	return smkOpen(m, path);
}

static void showSmk(const Smk *m, Surface *screen)
{
	Rect all = { 0, 0, screen->w, screen->h };
	int tall = m->flags & 6 ? 2 * m->h : m->h, x0 = (screen->w - m->w) / 2, y0 = (screen->h - tall) / 2, r, y;
	gfxFill(screen, all, 0);
	for (r = 0; r < m->h; r++)
		for (y = 0; y < ((m->flags & 4) ? 2 : 1); y++) {
			int oy = y0 + ((m->flags & 6) ? 2 * r + y : r), w = m->w, sx = 0, ox = x0;
			if (oy < 0 || oy >= screen->h) continue;
			if (ox < 0) { sx = -ox; w += ox; ox = 0; }
			if (ox + w > screen->w) w = screen->w - ox;
			if (w > 0) memcpy(screen->px + (size_t)oy * (size_t)screen->pitch + (size_t)ox, m->pic + (size_t)r * (size_t)m->w + (size_t)sx, (size_t)w);
		}
}

static int playSmk(Cinema *c, const char *name, Sound *snd, Surface *screen, int *quit)
{
	static Smk m;
	static Input in;
	static uint8_t shownPal[768];
	int shown = -1, r = 1, wait = 1, drawn = 0;
	uint32_t t0;
	(void)c;
	if (openSmk(c, name, &m)) return 0;
	memset(&in, 0, sizeof in);
	if (snd) { soundMusic(snd, -1); soundMovie(snd, m.pcm, m.pcmLen, m.pcmRate); }
	t0 = platMillis();
	for (;;) {
		long at = snd ? soundMovieAt(snd) : -1;
		int frame = at >= 0 && m.pcmRate ? (int)((double)at * 1e6 / m.pcmRate / m.usPerFrame) : (int)((double)(platMillis() - t0) * 1000.0 / m.usPerFrame);
		platPoll(&in);
		if (in.quit) { if (quit) *quit = 1; r = 2; break; }
		if (wait && !in.buttons && !in.key[KEY_ESCAPE] && !in.key[KEY_RETURN] && !in.key[KEY_SPACE]) wait = 0;
		if (!wait && (in.pressed || in.hit[KEY_ESCAPE] || in.hit[KEY_RETURN] || in.hit[KEY_SPACE])) { r = 2; break; }
		in.pressed = in.released = 0; in.ntext = in.ntyped = 0; memset(in.hit, 0, sizeof in.hit);
		if (frame >= m.frames) break;
		if (frame != shown) {
			if (smkSeek(&m, frame)) break;
			if (shown < 0 || memcmp(shownPal, m.pal, sizeof shownPal)) { memcpy(shownPal, m.pal, sizeof shownPal); platPalette(m.pal); }
			showSmk(&m, screen);
			platPresent(screen);
			shown = frame; drawn++;
			continue;                                   /* look again at once: no sleep after a picture */
		}
		platSleep(5);
	}
	printf("rtsigh: film %s: %d of %d pictures shown%s\n", name, drawn, shown + 1 < m.frames ? shown + 1 : m.frames, r == 2 ? " (stopped)" : "");   /* fewer: the machine could not keep up */
	if (snd) soundMovie(snd, NULL, 0, 0);
	smkClose(&m);
	in.key[KEY_ESCAPE] = 0;
	return r;
}

static int openMovie(const Cinema *c, const char *name, Movie *m)
{
	char path[1200];
	snprintf(path, sizeof path, "%s/Data/VIDS/%s.AVI", c->dir, name);
	return movieOpen(m, path);
}

static void show(const Cinema *c, const Movie *m, Surface *screen, int full, const Caption *cap, int ncap, int frame)
{
	int scale = full ? (screen->w / m->w < screen->h / m->h ? screen->w / m->w : screen->h / m->h) : 1, i, x, y, w, h;
	if (scale < 1) scale = 1;
	w = m->w * scale; h = m->h * scale; x = (screen->w - w) / 2; y = (screen->h - h) / 2;
	if (x > 0 || y > 0) {                                 /* only the border round the picture: the picture covers the rest */
		Rect top = { 0, 0, screen->w, y }, bottom = { 0, y + h, screen->w, screen->h }, left = { 0, y, x, y + h }, right = { x + w, y, screen->w, y + h };
		gfxFill(screen, top, 0); gfxFill(screen, bottom, 0); gfxFill(screen, left, 0); gfxFill(screen, right, 0);
	}
	movieBlit(m, screen, x, y, scale, c->cube);
	if (!full) for (i = 0; i < ncap; i++) if (frame >= cap[i].from && frame <= cap[i].to) { caption(c, screen, cap[i].text); break; }
}

int cinemaStill(Cinema *c, const char *name, int frame, Surface *screen, int full, int subtitles)
{
	static Movie m;
	Caption cap[16]; int ncap, r;
	if (isSmk(name)) {                                     /* its palette goes to c->pal, for the caller to show */
		static Smk k;
		if (openSmk(c, name, &k)) return -1;
		r = smkSeek(&k, frame);
		showSmk(&k, screen);
		memcpy(c->pal, k.pal, sizeof c->pal);
		smkClose(&k);
		return r;
	}
	if (openMovie(c, name, &m)) return -1;
	ncap = subtitles ? captions(c, name, cap, 16) : 0;
	r = movieSeek(&m, frame);
	show(c, &m, screen, full, cap, ncap, frame);
	movieClose(&m);
	return r;
}

int cinemaPlay(Cinema *c, const char *name, Sound *snd, Surface *screen, int full, int subtitles, int *quit)
{
	static Movie m;
	static Input in;
	Caption cap[16];
	int ncap, shown = -1, r = 1, wait = 1, drawn = 0;
	uint32_t t0;
	if (isSmk(name)) return playSmk(c, name, snd, screen, quit);
	if (openMovie(c, name, &m)) return 0;
	ncap = subtitles ? captions(c, name, cap, 16) : 0;
	platPalette(c->pal);
	memset(&in, 0, sizeof in);
	if (snd) { soundMusic(snd, -1); soundMovie(snd, m.pcm, m.pcmLen, m.pcmRate); }
	t0 = platMillis();
	for (;;) {
		long at = snd ? soundMovieAt(snd) : -1;
		int frame = at >= 0 && m.pcmRate ? (int)((double)at * 1e6 / m.pcmRate / m.usPerFrame) : (int)((double)(platMillis() - t0) * 1000.0 / m.usPerFrame);
		platPoll(&in);
		if (in.quit) { if (quit) *quit = 1; r = 2; break; }
		if (wait && !in.buttons && !in.key[KEY_ESCAPE] && !in.key[KEY_RETURN] && !in.key[KEY_SPACE]) wait = 0;   /* the click that started it is let go first */
		if (!wait && (in.pressed || in.hit[KEY_ESCAPE] || in.hit[KEY_RETURN] || in.hit[KEY_SPACE])) { r = 2; break; }
		in.pressed = in.released = 0; in.ntext = in.ntyped = 0; memset(in.hit, 0, sizeof in.hit);
		if (frame >= m.frames) break;
		if (frame != shown) {
			if (movieSeek(&m, frame)) break;
			show(c, &m, screen, full, cap, ncap, frame);
			platPresent(screen);
			shown = frame; drawn++;
			continue;                                   /* look again at once: no sleep after a picture */
		}
		platSleep(5);
	}
	printf("rtsigh: film %s: %d of %d pictures shown%s\n", name, drawn, shown + 1 < m.frames ? shown + 1 : m.frames, r == 2 ? " (stopped)" : "");   /* fewer: the machine could not keep up */
	if (snd) soundMovie(snd, NULL, 0, 0);
	movieClose(&m);
	in.key[KEY_ESCAPE] = 0;
	return r;
}
