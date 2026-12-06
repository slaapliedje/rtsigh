#include "ui.h"
#include <stdio.h>
#include <string.h>

#define SET_FRAME   193                /* + race: sidebar (frame 0), bottom bar (1), slots */
#define SET_FACES   211                /* + race: portraits, frame = rank - 1 */
#define FONT        245
#define UNIT_NAMES  346                /* RES.000 string of unit type 0 */
#define LEADER_AT   531, 27
#define FACE_AT     531, 302
#define NAME_X      579                /* centre of the name strip */
#define COUNT_X     578                /* and of the counter, as measured */
#define NAME_Y      284
#define COUNT_Y     116
#define SET_FLAG    203                /* + race: the race's flag beside the leader */
#define FLAG_AT     588, 26
#define LEADER_BAR  ((Rect){ 531, 103, 626, 107 })   /* the leader's health, as measured */
#define BAR         ((Rect){ 531, 378, 626, 382 })   /* the selected unit's: same size, in its slot (531,378 96x5) */
#define MANA_BAR    ((Rect){ 531, 388, 626, 392 })   /* its mana, in yellow */
#define SLOT1       ((Rect){ 594, 302, 625, 333 })   /* first inventory slot: black when empty */
#define SET_BODY    227                /* + race: the bio-upgrade figure (frame 0) */

static uint8_t nearest(const uint8_t *pal, int r, int g, int b)
{
	int i, best = 1; long bd = -1;
	for (i = 1; i < 256; i++) {
		long d = (long)(pal[3 * i] - r) * (pal[3 * i] - r) + (long)(pal[3 * i + 1] - g) * (pal[3 * i + 1] - g) + (long)(pal[3 * i + 2] - b) * (pal[3 * i + 2] - b);
		if (bd < 0 || d < bd) { bd = d; best = i; }
	}
	return (uint8_t)best;
}

int uiInit(Ui *ui, const char *dir, World *w, const Sim *s, int player)
{
	char path[1024]; int n[4] = { 0 }, i;
	memset(ui, 0, sizeof *ui);
	for (i = 0; i < s->nUnit; i++)
		if (s->unit[i].owner == player && s->unit[i].type >= 12 && s->unit[i].type < 52) n[(s->unit[i].type - 12) / 10]++;
	ui->race = 3;
	for (i = 0; i < 4; i++) if (n[i] > n[ui->race]) ui->race = i;
	snprintf(path, sizeof path, "%s/Data/RES.000", dir);
	if (resOpen(&ui->text, path)) memset(&ui->text, 0, sizeof ui->text);   /* names are optional */
	ui->health = nearest(w->palette, 0, 128, 248);
	ui->mana = nearest(w->palette, 232, 248, 0);
	return 0;
}

void uiFree(Ui *ui) { if (ui->text.data) resClose(&ui->text); }

static const D3grFrame *frameOf(World *w, unsigned set, int f)
{
	const D3gr *g = worldSet(w, 0, set);
	return g && f >= 0 && f < g->count && g->frame[f].pixels ? &g->frame[f] : NULL;
}

static int textWidth(World *w, const char *str)
{
	int x = 0; const D3grFrame *f;
	for (; *str; str++)
		if ((f = frameOf(w, FONT, (uint8_t)*str)) || (f = frameOf(w, FONT, ' '))) x += f->w + 1;
		else x += 4;
	return x;
}

void uiTextCentred(World *w, Surface *out, int x, int y, const char *str)
{
	Rect all = { 0, 0, out->w, out->h };
	const D3gr *g = worldSet(w, 0, FONT);
	x -= (textWidth(w, str) + 1) / 2;
	for (; g && *str; str++) {
		uint8_t c = (uint8_t)*str;
		const D3grFrame *f = c < g->count ? &g->frame[c] : NULL;
		if (f && f->pixels && c != ' ') gfxBlit(out, all, f, x + f->x, y + f->y, 0);
		x += f && f->w ? f->w + 1 : 4;
	}
}

static void draw(World *w, Surface *out, unsigned set, int f, int x, int y)   /* x < 0: at the frame's own place */
{
	Rect all = { 0, 0, out->w, out->h };
	const D3grFrame *fr = frameOf(w, set, f);
	if (fr) gfxBlit(out, all, fr, x < 0 ? fr->x : x, x < 0 ? fr->y : y, 0);
}

void uiDraw(Ui *ui, World *w, const Sim *s, int sel, long resources, Surface *out)
{
	char buf[32];
	gfxFill(out, (Rect){ UI_VIEW_W, 0, out->w, out->h }, 0);
	gfxFill(out, (Rect){ 0, UI_VIEW_H, out->w, out->h }, 0);
	draw(w, out, SET_FRAME + ui->race, 0, -1, 0);
	draw(w, out, SET_FRAME + ui->race, 1, -1, 0);
	draw(w, out, SET_FACES + ui->race, 0, LEADER_AT);
	draw(w, out, SET_FLAG + ui->race, 0, FLAG_AT);
	gfxFill(out, LEADER_BAR, ui->health);           /* full until the leader is tracked */
	snprintf(buf, sizeof buf, "%ld", resources);
	uiTextCentred(w, out, COUNT_X, COUNT_Y, buf);
	if (sel >= 0 && sel < s->nUnit) {
		const Unit *u = &s->unit[sel];
		int full = s->stats[u->type].hp ? s->stats[u->type].hp : 1;
		Rect bar = BAR;
		if (u->type >= 12 && u->type < 52)
			draw(w, out, SET_FACES + (u->type - 12) / 10, (u->type - 12) % 10, FACE_AT);
		if (ui->text.data && (uint32_t)(UNIT_NAMES + u->type) < ui->text.count) {
			uint32_t n; const uint8_t *p = resEntry(&ui->text, UNIT_NAMES + u->type, &n);
			if (p && n) {
				snprintf(buf, sizeof buf, "%.*s", (int)(n < sizeof buf - 1 ? n : sizeof buf - 1), (const char *)p);
				uiTextCentred(w, out, NAME_X, NAME_Y, buf);
			}
		}
		bar.x1 = bar.x0 + (bar.x1 - bar.x0) * (u->hp > 0 ? u->hp : 0) / full;
		gfxFill(out, bar, ui->health);
		if (s->stats[u->type].mana) gfxFill(out, MANA_BAR, ui->mana);   /* full until mana is spent */
		gfxFill(out, SLOT1, 0);
		if (u->type >= 12 && u->type < 52) draw(w, out, SET_BODY + (u->type - 12) / 10, 0, -1, 0);
	} else {                                        /* nothing selected: the empty slots are covered */
		draw(w, out, SET_FRAME + ui->race, 10, -1, 0);
		draw(w, out, SET_FRAME + ui->race, 14, -1, 0);
		draw(w, out, SET_FRAME + ui->race, 15, -1, 0);
	}
}
