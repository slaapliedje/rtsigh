#include <stdlib.h>
#include "ui.h"
#include <stdio.h>
#include <string.h>

#define SET_FRAME   193                /* + race: sidebar (frame 0), bottom bar (1), slots */
#define SET_FACES   211                /* + race: portraits, frame = rank - 1 */
#define FONT        233                /* + 4 * race */
#define END_FONT    231                /* end screen: + 4 x race (WW.EXE; 231 seen on the Tha'Roon victory): */
#define END_X_TITLE 320                /* the title centred here; the counts start at */
#define END_X       144                /* END_X, one every END_DY below the title's line */
#define END_Y       154
#define END_DY      20
#define SET_ICONS   202                /* command icons, 24x24: even gold, odd (+1) highlighted */
#define ICON        24
#define HINTS       2                  /* RES.000: command hints, 75 per race */
#define HINT_AT     30, 460
#define MSG_X 30                       /* messages: the hint font, top left of the view (seen) */
#define MSG_Y 15
#define MSG_LINE 12                    /* line spacing for wrapped messages (ours) */
#define MSG_WIDTH (UI_VIEW_W - 2 * MSG_X)  /* longer ones wrap at word gaps (ours: the objectives) */
#define MESSAGES    812                /* RES.000: + 28 x race, the race's messages */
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
#define SLOT2       ((Rect){ 594, 340, 625, 371 })   /* second: a worker's other load (black when empty: assumed) */
#define SET_SACK    225                /* a load of resources in a slot: frame 0, seen on an Initiate */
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
	snprintf(path, sizeof path, "%s/Data/RES.004", dir);
	if (resOpen(&ui->menus, path)) memset(&ui->menus, 0, sizeof ui->menus);
	ui->health = nearest(w->palette, 0, 128, 248);
	ui->mana = nearest(w->palette, 232, 248, 0);
	ui->hint = -1;
	return 0;
}

void uiFree(Ui *ui)
{
	if (ui->endOk) d3grFree(&ui->end);
	if (ui->text.data) resClose(&ui->text);
	if (ui->menus.data) resClose(&ui->menus);
}

static const D3grFrame *frameOf(World *w, unsigned set, int f)
{
	const D3gr *g = worldSet(w, 0, set);
	return g && f >= 0 && f < g->count && g->frame[f].pixels ? &g->frame[f] : NULL;
}

/* A glyph's advance: its x offset plus its width, one less in fonts flagged as such (Eaggra's);
 * measured on the counter, unit names and hints of all four races. */
static int advance(const D3gr *g, uint8_t c)
{
	const D3grFrame *f = g && c < g->count ? &g->frame[c] : NULL;
	if (!f || !f->w) return 4;
	return f->x + f->w - (g->font ? 1 : 0);
}

static int textWidth(const D3gr *g, const char *str)
{
	int x = 0;
	for (; *str; str++) x += advance(g, (uint8_t)*str);
	return x;
}

static void text(const D3gr *g, Surface *out, int x, int y, const char *str)   /* x: the pen */
{
	Rect all = { 0, 0, out->w, out->h };
	for (; g && *str; str++) {
		uint8_t c = (uint8_t)*str;
		const D3grFrame *f = c < g->count ? &g->frame[c] : NULL;
		if (f && f->pixels && c != ' ') gfxBlit(out, all, f, x + f->x, y + f->y, 0);
		x += advance(g, c);
	}
}

void uiTextCentred(Ui *ui, World *w, Surface *out, int x, int y, const char *str)
{
	const D3gr *g = worldSet(w, 0, FONT + 4 * ui->race);
	text(g, out, x - (textWidth(g, str) + 1) / 2, y, str);
}

static int string(const Ui *ui, unsigned i, char *buf, int len)   /* RES.000 string i; 0 if none */
{
	uint32_t n; const uint8_t *p;
	if (!ui->text.data || i >= ui->text.count || !(p = resEntry(&ui->text, i, &n)) || !n) return 0;
	snprintf(buf, (size_t)len, "%.*s", (int)(n < (uint32_t)len - 1 ? n : (uint32_t)len - 1), (const char *)p);
	return 1;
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
	uiTextCentred(ui, w, out, COUNT_X, COUNT_Y, buf);
	if (sel >= 0 && sel < s->nUnit) {
		const Unit *u = &s->unit[sel];
		int full = s->stats[u->type].hp ? s->stats[u->type].hp : 1;
		Rect bar = BAR;
		if (u->type >= 12 && u->type < 52)
			draw(w, out, SET_FACES + (u->type - 12) / 10, (u->type - 12) % 10, FACE_AT);
		if (string(ui, UNIT_NAMES + u->type, buf, sizeof buf)) uiTextCentred(ui, w, out, NAME_X, NAME_Y, buf);
		bar.x1 = bar.x0 + (bar.x1 - bar.x0) * (u->hp > 0 ? u->hp : 0) / full;
		gfxFill(out, bar, ui->health);
		if (s->stats[u->type].mana) gfxFill(out, MANA_BAR, ui->mana);   /* full until mana is spent */
		gfxFill(out, SLOT1, 0);
		if (s->stats[u->type].group == 2 || s->stats[u->type].group == 3) {   /* a worker: its loads */
			gfxFill(out, SLOT2, 0);
			if (u->loads > 0) draw(w, out, SET_SACK, 0, SLOT1.x0, SLOT1.y0);
			if (u->loads > 1) draw(w, out, SET_SACK, 0, SLOT2.x0, SLOT2.y0);
		}
		if (u->type >= 12 && u->type < 52) draw(w, out, SET_BODY + (u->type - 12) / 10, 0, -1, 0);
	} else {                                        /* nothing selected: the empty slots are covered */
		draw(w, out, SET_FRAME + ui->race, 10, -1, 0);
		draw(w, out, SET_FRAME + ui->race, 14, -1, 0);
		draw(w, out, SET_FRAME + ui->race, 15, -1, 0);
	}
}

/* Icon of each command (set 202, gold frame). Seen in the game: Move 0, Attack 2, Group move 12,
 * battle cry 16, Option screen 42; the others are read off the icon sheet and not yet seen. */
static int icon(int cmd)
{
	switch (cmd) {
	case CMD_MOVE: return 0;
	case CMD_ATTACK: return 2;
	case CMD_STOP: return 4;
	case CMD_GROUP: return 12;
	case CMD_SPELL: return 14;
	case CMD_BATTLECRY: return 16;
	case CMD_OPTIONS: return 42;
	case CMD_BUILD: return 6;                                /* seen: the worker's bar and Build row */
	case CMD_DROP: return 8;
	case CMD_WORKLAND: return 20;
	case CMD_REPAIR: return 22;
	case CMD_RETURN: return 26;
	case CMD_LEARN: return 48;
	case CMD_SENDAWAY: return 34;                            /* seen on a recruit in the Hostel */
	case CMD_TRAIN: return 32;                               /* seen: advance unit training */
	case CMD_TRAINMAGE: return 138;                          /* seen: train Mage */
	case CMD_TRAINWARRIOR: return 134;                       /* the others read off the icon sheet */
	case CMD_TRAINSCOUT: return 136;
	case CMD_TRAINADV: return 140;
	case CMD_RESEARCH: return 28;
	case CMD_HIRE: return 36;
	case CMD_SOLIDWALL: return 64;
	case CMD_OFFWALL: return 66;
	case CMD_ROCKROAD: return 68;
	default:
		if (cmd >= CMD_BUILDING && cmd < CMD_BUILDING + 6) return 50 + 2 * (cmd - CMD_BUILDING);
		return -1;
	}
}

/* Which commands a unit's bar offers, in order from the unit outwards. Seen in the game: the
 * leader has Move, Attack, Group move, battle cry, Option screen; a Rogue Move, Attack; a Shaman
 * Move, Attack, Cast spell, Learn spell; an Initiate (the worker, rank 2) Move, Attack, Build,
 * Drop, Work land, Repair, Return resources (and advance unit training inside a Temple, left
 * out). Other ranks are assumed to be like the Rogue, the Guru like the Shaman. */
static int commands(const Sim *s, const Unit *u, int *cmd)
{
	int n = 0, group = s->stats[u->type].group;
	if (group == 11 || group == 0) return 0;                 /* creatures */
	if (u->recruit) { cmd[n++] = CMD_SENDAWAY; cmd[n++] = CMD_HIRE; return n; }   /* seen, in this order */
	cmd[n++] = CMD_MOVE; cmd[n++] = CMD_ATTACK;
	if (group == 1) { cmd[n++] = CMD_GROUP; cmd[n++] = CMD_BATTLECRY; cmd[n++] = CMD_OPTIONS; }
	if (group == 2 || group == 3) {                         /* workers; advanced workers too (assumed: they build) */
		cmd[n++] = CMD_BUILD; cmd[n++] = CMD_DROP; cmd[n++] = CMD_WORKLAND; cmd[n++] = CMD_REPAIR; cmd[n++] = CMD_RETURN;
	}
	if (group == 9 || group == 10) { cmd[n++] = CMD_SPELL; cmd[n++] = CMD_LEARN; }
	{
		int kinds[4];
		if (simTrainKinds(s, (int)(u - s->unit), kinds)) cmd[n++] = CMD_TRAIN;   /* seen last on the Initiate's bar */
		if (simResearchRole(s, (int)(u - s->unit)) >= 0) cmd[n++] = CMD_RESEARCH;  /* where: assumed */
	}
	return n;
}

/* A second row of icons one row under the bar, opened by bar command `from`; cmds in order from
 * the unit outwards. Seen on bars opened to the unit's left (the Build row, 9 icons, and the
 * training row, 1): the row ends 63 px right of the left edge of the icon that opened it, its
 * first command nearest the unit. Opened to the right it is assumed to mirror that. */
void uiSubRow(Ui *ui, int from, const int *cmds, int n)
{
	UiBar *b = &ui->bar; int i, j, ix;
	for (j = 0; j < b->n && b->cmd[j] != from; j++) ;
	if (j == b->n || n > UI_BARMAX) return;
	ix = b->x + j * ICON;
	b->nsub = n;
	for (i = 0; i < n; i++) b->subcmd[b->left ? n - 1 - i : i] = cmds[i];
	b->subx = b->left ? ix + 63 - n * ICON : ix + ICON - 63;
	b->suby = b->y + 2 * ICON <= b->viewBottom ? b->y + ICON : b->y - ICON;   /* above when it won't fit (assumed) */
	b->sub = 1;
}

/* The Build row (seen on an Initiate): the six buildings, then Solid wall, Offensive wall, Rock
 * road, Courthouse nearest the unit. */
void uiBuildRow(Ui *ui, const Sim *s)
{
	int cmds[9], i, n = 0;
	if (simForbiddenRole(s, ui->race, 0) && simForbiddenRole(s, ui->race, 2)) return;   /* no building at all */
	for (i = 0; i < 6; i++) if (!simForbiddenRole(s, ui->race, i)) cmds[n++] = CMD_BUILDING + i;
	cmds[n++] = CMD_SOLIDWALL; cmds[n++] = CMD_OFFWALL; cmds[n++] = CMD_ROCKROAD;
	uiSubRow(ui, CMD_BUILD, cmds, n);
}

void uiBarOpen(Ui *ui, const Sim *s, int u, int sqx, int sqy, Rect view)
{
	UiBar *b = &ui->bar;
	const Unit *un = &s->unit[u];
	int right = un->facing >= 1 && un->facing <= 3;          /* opens on the side it faces (seen) */
	b->n = commands(s, un, b->cmd);
	b->open = b->n > 0; b->unit = u; b->sub = 0; b->viewBottom = view.y1;
	{                                                        /* seen: "Hire Initiate (900R)" */
		char name[32];
		if (!string(ui, UNIT_NAMES + un->type, name, sizeof name)) name[0] = 0;
		snprintf(ui->hire, sizeof ui->hire, "Hire %s (%dR)", name, simHirePrice(s, u));
	}
	if (!b->open) return;
	if (right && sqx + WORLD_SQ + b->n * ICON > view.x1) right = 0;
	if (!right && sqx - b->n * ICON < view.x0) right = 1;
	b->x = right ? sqx + WORLD_SQ : sqx - b->n * ICON;
	b->y = sqy; b->left = !right;
	if (!right) {                                            /* Move stays next to the unit */
		int i, t;
		for (i = 0; i < b->n / 2; i++) { t = b->cmd[i]; b->cmd[i] = b->cmd[b->n - 1 - i]; b->cmd[b->n - 1 - i] = t; }
	}
}

int uiBarAt(const Ui *ui, int x, int y)
{
	const UiBar *b = &ui->bar;
	if (!b->open) return -1;
	if (b->sub && y >= b->suby && y < b->suby + ICON && x >= b->subx && x < b->subx + b->nsub * ICON)
		return b->subcmd[(x - b->subx) / ICON];
	if (y < b->y || y >= b->y + ICON || x < b->x || x >= b->x + b->n * ICON) return -1;
	return b->cmd[(x - b->x) / ICON];
}

void uiDrawBar(Ui *ui, World *w, Surface *out, int mx, int my)
{
	char buf[200]; int i, hover = uiBarAt(ui, mx, my);
	if (ui->bar.open)
		for (i = 0; i < ui->bar.n; i++) {
			int f = icon(ui->bar.cmd[i]);
			if (f >= 0) draw(w, out, SET_ICONS, f + (ui->bar.cmd[i] == hover), ui->bar.x + i * ICON, ui->bar.y);
		}
	if (ui->bar.open && ui->bar.sub)
		for (i = 0; i < ui->bar.nsub; i++) {
			int f = icon(ui->bar.subcmd[i]);
			if (f >= 0) draw(w, out, SET_ICONS, f + (ui->bar.subcmd[i] == hover), ui->bar.subx + i * ICON, ui->bar.suby);
		}
	i = hover >= 0 ? hover : ui->hint;
	if (i == CMD_HIRE) text(worldSet(w, 0, FONT + 4 * ui->race), out, HINT_AT, ui->hire);
	else if (i >= 0 && string(ui, HINTS + 75 * ui->race + i, buf, sizeof buf))
		text(worldSet(w, 0, FONT + 4 * ui->race), out, HINT_AT, buf);
	if (ui->msgTicks) {                                 /* wrapped at word gaps to the view's width */
		const D3gr *f = worldSet(w, 0, FONT + 4 * ui->race);
		const char *p = ui->msg; char line[256]; int y = 0, n;
		while (*p && f) {
			int brk = 0;
			for (n = 0; p[n] && n < 255; n++) {
				memcpy(line, p, (size_t)n + 1); line[n + 1] = 0;
				if (textWidth(f, line) > MSG_WIDTH && brk) break;
				if (p[n] == ' ') brk = n;
			}
			if (p[n] && brk) n = brk;
			memcpy(line, p, (size_t)n); line[n] = 0;
			text(f, out, MSG_X, MSG_Y + y, line);
			p += n; while (*p == ' ') p++;
			y += MSG_LINE;
		}
	}
}

void uiMessageString(Ui *ui, int index)
{
	if (string(ui, (unsigned)index, ui->msg, sizeof ui->msg)) ui->msgTicks = UI_MSG_TICKS;
}

void uiMessage(Ui *ui, int k) { uiMessageString(ui, MESSAGES + 28 * ui->race + k); }

int uiCommandKey(Ui *ui, const Sim *s, int u, char key)
{
	int cmd[UI_BARMAX], n = commands(s, &s->unit[u], cmd), i;
	char buf[64], *p;
	if (ui->bar.open && ui->bar.sub && ui->bar.unit == u)  /* an open row's commands first */
		for (i = 0; i < ui->bar.nsub; i++)
			if (string(ui, HINTS + 75 * ui->race + ui->bar.subcmd[i], buf, sizeof buf) && (p = strchr(buf, '<')) &&
			    (p[1] | 32) == key) return ui->bar.subcmd[i];
	for (i = 0; i < n; i++)                                  /* the letter in angle brackets */
		if (string(ui, HINTS + 75 * ui->race + cmd[i], buf, sizeof buf) && (p = strchr(buf, '<')) &&
		    (p[1] | 32) == key) return cmd[i];
	return -1;
}

/* ---- the end screen ---- */

#define END_PICTURE_WON  19            /* + race, RES.004 */
#define END_PICTURE_LOST 27
#define END_PALETTE_WON  15            /* + race: 32 bytes, then 256 x 6-bit RGB */
#define END_PALETTE_LOST 23
#define END_STRINGS      1045          /* "Victory", "Defeat", then the six counts' "...: %d" */

int uiEndOpen(Ui *ui, int won, uint8_t pal[768])
{
	uint32_t n; const uint8_t *p; int i;
	if (!ui->menus.data) return -1;
	if (ui->endOk) { d3grFree(&ui->end); ui->endOk = 0; }
	p = resEntry(&ui->menus, (uint32_t)((won ? END_PICTURE_WON : END_PICTURE_LOST) + ui->race), &n);
	if (!p || d3grParse(&ui->end, p, n)) return -1;
	ui->endOk = 1;
	p = resEntry(&ui->menus, (uint32_t)((won ? END_PALETTE_WON : END_PALETTE_LOST) + ui->race), &n);
	if (!p || n < 32 + 768) return -1;
	for (i = 0; i < 768; i++) pal[i] = (uint8_t)(p[32 + i] << 2);   /* the game shows 6-bit values x 4 */
	return 0;
}

void uiEndDraw(Ui *ui, World *w, Surface *out, int won, const long stat[6])
{
	Rect all = { 0, 0, out->w, out->h };
	const D3gr *g = worldSet(w, 0, END_FONT + 4 * ui->race);
	char fmt[64], line[96]; int k;
	memset(out->px, 0, (size_t)out->pitch * (size_t)out->h);
	if (ui->endOk && ui->end.count && ui->end.frame[0].pixels) gfxBlit(out, all, &ui->end.frame[0], 0, 0, 0);
	if (string(ui, END_STRINGS + (won ? 0 : 1), line, sizeof line)) text(g, out, END_X_TITLE - (textWidth(g, line) + 1) / 2, END_Y, line);
	for (k = 0; k < 6; k++)
		if (string(ui, END_STRINGS + 2 + (unsigned)k, fmt, sizeof fmt)) {
			snprintf(line, sizeof line, fmt, (int)stat[k]);
			text(g, out, END_X, END_Y + END_DY * (k + 1), line);
		}
}
