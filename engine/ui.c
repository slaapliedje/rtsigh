#include <stdlib.h>
#include "ui.h"
#include "hall.h"
#include "ww1exe.h"
#include <stdio.h>
#include <string.h>

#define SET_FRAME   193                /* + race: sidebar (frame 0), bottom bar (1), slots */
#define SET_GROUP   222                /* several of one's own selected: the race's group, frame = race */
#define SET_OTHERS  224                /* another side's unit: its race's face, frame = race */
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
#define HINT_AT     30, 460 + ui->oy
#define MSG_X 30                       /* messages: the hint font, top left of the view (seen) */
#define MSG_Y 15
#define MSG_LINE 12                    /* line spacing for wrapped messages (ours) */
#define MSG_WIDTH(out) ((out)->w - (640 - UI_VIEW_W) - 2 * MSG_X)   /* longer ones wrap at word gaps, at the view's width as it is (ours: the objectives) */
#define MESSAGES    812                /* RES.000: + 28 x race, the race's messages */
#define UNIT_NAMES  346                /* RES.000 string of unit type 0 */
#define VEHICLE_NAMES 453              /* and of vehicle 0, the Truck */
#define LEADER_AT   531, 27
#define FACE_AT     531, 302
#define NAME_X      579                /* centre of the name strip */
#define COUNT_X     578                /* and of the counter, as measured */
#define NAME_Y      284
#define COUNT_Y     116
#define SET_FLAG    203                /* + race: the race's flag beside the leader */
#define FLAG_X      588
#define FLAG_Y_EMPTY 70                /* at 0 influence; 26 at 5000 */
#define LEADER_BAR  ((Rect){ 531, 103, 626, 107 })   /* the leader's health, as measured */
#define BAR         ((Rect){ 531, 378, 626, 382 })   /* the selected unit's: same size, in its slot (531,378 96x5) */
#define MANA_BAR    ((Rect){ 531, 388, 626, 392 })   /* its mana, in yellow */
#define RIDERS_X    536                /* a vehicle's riders: the first name's pen, the rest 13 below each */
#define RIDERS_Y    401
#define SLOT1       ((Rect){ 594, 302, 625, 333 })   /* first inventory slot: black when empty */
#define SLOT2       ((Rect){ 594, 340, 625, 371 })   /* second: a worker's other load (black when empty: assumed) */
#define SET_VEHICLES 219               /* a vehicle's picture: frames Truck, Barge, Cruiser, Ferry (the Truck's seen in a player's screenshot of the original; the
                                          others by their order and look); 220 the two drones; the campaign's loaded truck is 223 frame 3 (by its look) */
#define SET_SACK    225                /* a load of resources in a slot: frame 0, seen on an Initiate */
#define SET_BUILDING 207               /* + race: a selected building's picture, frame BUILDING_FRAME[role] (WW.EXE) */
#define BUILDING_NAMES 425             /* RES.000 string of building type 0 */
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
	ui->player = player;
	for (i = 0; i < s->nUnit; i++)
		if (s->unit[i].owner == player && s->unit[i].type >= 12 && s->unit[i].type < 52) n[(s->unit[i].type - 12) / 10]++;
	ui->race = 3;
	for (i = 0; i < 4; i++) if (n[i] > n[ui->race]) ui->race = i;
	snprintf(path, sizeof path, "%s/Data/RES.000", dir);
	if (resOpen(&ui->text, path)) memset(&ui->text, 0, sizeof ui->text);   /* names are optional */
	snprintf(path, sizeof path, "%s/Data/RES.004", dir);
	if (resOpen(&ui->menus, path)) memset(&ui->menus, 0, sizeof ui->menus);
	snprintf(path, sizeof path, "%s/WW.EXE", dir);
	ui->labelsOk = !ww1ExeMapLabels(path, ui->labelX, ui->labelY);
	ui->health = nearest(w->palette, 0, 128, 248);
	ui->mana = nearest(w->palette, 232, 248, 0);
	ui->hint = -1; ui->selLine = -1;
	return 0;
}

static void briefFree(Ui *ui);

static struct { uint8_t *px; int w, h, ok; uint32_t sum[2]; unsigned made; const void *sets; } kept;   /* the panel's pixels (uiDraw) */

void uiFree(Ui *ui)
{
	free(kept.px); memset(&kept, 0, sizeof kept);
	briefFree(ui);
	if (ui->endOk) d3grFree(&ui->end);
	if (ui->text.data) resClose(&ui->text);
	if (ui->menus.data) resClose(&ui->menus);
	if (ui->optKitOk) d3grFree(&ui->optKit);
	if (ui->helpPicOk) d3grFree(&ui->helpPic);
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

/* Which picture of the race's set shows each role (WW.EXE: Courthouse 4, Inn 5, Home 0, war
 * college 2, technical facility 3, arcanery 1; seen: Shelter 0, Temple 1, Hostel 5). */
static const uint8_t BUILDING_FRAME[6] = { 4, 5, 0, 2, 3, 1 };

/* The unit's numbers (WW.EXE 0x417280): the kit's frame 21, then from x 531 a label and under it
 * its word: Melee Dmg 283 / 294, Range Dmg 316 / 327, Armor 349 / 360, Special 382 / 393 and for
 * units Stealth 415 / 426 and "HitPoints: n" at 437. Damage is worded from (low + high + bonus) / 2
 * (the original adds carried items' bonuses, which we don't have). */
static int damageWord(int lo, int hi, int add)
{
	int v = (lo + hi + add) / 2;
	if (!hi) return 961;                                  /* "None" (assumed for no attack) */
	return v < 5 ? 962 : v < 7 ? 963 : v < 10 ? 964 : v < 13 ? 965 : v < 16 ? 966 : v < 19 ? 967 : 968;
}

static void unitNumbers(Ui *ui, World *w, const Sim *s, const Unit *u, Surface *out)
{
	const UnitStats *st = &s->stats[u->type];
	const D3gr *font = worldSet(w, 0, FONT + 4 * ui->race);
	char buf[64], f[32];
	int word[4], k, veh = simIsVehicle(u->type) || simIsDrone(u->type);
	draw(w, out, SET_FRAME + ui->race, 21, -1, 0);
	word[0] = damageWord(st->meleeMin, st->melee, st->meleeAdd + ((u->bio & SIM_BIO_STRENGTH) ? 3 : 0));
	word[1] = damageWord(st->rangedMin, st->ranged, st->rangedAdd);
	word[2] = 951 + (st->armour > 4 ? 4 : st->armour);
	word[3] = 969 + (u->type < (int)sizeof s->special ? s->special[u->type] : 0);
	for (k = 0; k < 4; k++) {
		if (string(ui, 1039 + (unsigned)k, buf, sizeof buf)) text(font, out, 531, 283 + 33 * k, buf);
		if (string(ui, (unsigned)word[k], buf, sizeof buf)) text(font, out, 531, 294 + 33 * k, buf);
	}
	if (veh) return;
	if (string(ui, 1043, buf, sizeof buf)) text(font, out, 531, 415, buf);
	if (string(ui, 956 + (unsigned)(simStealth(s, u) > 4 ? 4 : simStealth(s, u)), buf, sizeof buf)) text(font, out, 531, 426, buf);
	if (string(ui, 1044, f, sizeof f) && strstr(f, "%d") && !strchr(strstr(f, "%d") + 1, '%')) { snprintf(buf, sizeof buf, f, u->hp); text(font, out, 531, 437, buf); }
}

/* The sidebar's two lists (WW.EXE 0x456eb4, 0x456f7c), over the minimap's place while held: the
 * ranks of the recruits waiting in the player's Inns, or "No units."; its projects, a line each
 * with the unit's name and a 47-pixel bar. Five lines; their pitch and the bar's place are ours. */
void uiListDraw(Ui *ui, World *w, const Sim *s, Surface *out)
{
	const D3gr *font = worldSet(w, 0, FONT + 4 * ui->race);
	char buf[48]; int i, n;
	if (!ui->list) return;
	gfxFill(out, UI_MINIMAP, 0);
	if (ui->list == 1) {
		uint8_t rank[30];
		n = simInnList(s, ui->player, rank, 30);
		if (!n && string(ui, 491, buf, sizeof buf)) text(font, out, 530, 139, buf);
		for (i = 0; i < n && i < 5; i++)
			if (string(ui, 491 + rank[i], buf, sizeof buf)) text(font, out, 530, 139 + 18 * i, buf);
	} else {
		int unit[5], done[5], of[5];
		n = simProjects(s, ui->player, unit, done, of, 5);
		if (!n && string(ui, 491, buf, sizeof buf)) text(font, out, 530, 139, buf);
		for (i = 0; i < n; i++) {
			const Unit *u = &s->unit[unit[i]];
			Rect bar = { 578, 143 + 18 * i, 578 + 47 * done[i] / of[i], 148 + 18 * i };
			if (string(ui, simIsVehicle(u->type) ? VEHICLE_NAMES + u->type - SIM_VEHICLE : UNIT_NAMES + u->type, buf, sizeof buf)) { buf[9] = 0; text(font, out, 530, 139 + 18 * i, buf); }
			if (bar.x1 > bar.x0) gfxFill(out, bar, ui->health);
		}
	}
}

static void panelDraw(Ui *ui, World *w, const Sim *s, int sel, int selB, long resources, Surface *out)
{
	char buf[32];
	gfxFill(out, (Rect){ UI_VIEW_W, 0, out->w, out->h }, 0);
	gfxFill(out, (Rect){ 0, UI_VIEW_H, out->w, out->h }, 0);
	draw(w, out, SET_FRAME + ui->race, 0, -1, 0);
	draw(w, out, SET_FRAME + ui->race, 1, -1, 0);
	draw(w, out, SET_FACES + ui->race, 0, LEADER_AT);
	{	/* the flag is the influence gauge: it climbs its pole, y = 70 - influence / 113 (WW.EXE), at the top at 5000 */
		long inf = s ? s->influence[ui->player] : INFLUENCE_MAX;
		if (inf < 0) inf = 0;
		draw(w, out, SET_FLAG + ui->race, 0, FLAG_X, (int)(FLAG_Y_EMPTY - inf / 113));
	}
	gfxFill(out, LEADER_BAR, ui->health);           /* full until the leader is tracked */
	snprintf(buf, sizeof buf, "%ld", resources);
	uiTextCentred(ui, w, out, COUNT_X, COUNT_Y, buf);
	if (sel >= 0 && sel < s->nUnit && ui->info && s->unit[sel].owner == ui->player) { unitNumbers(ui, w, s, &s->unit[sel], out); return; }
	if (sel >= 0 && sel < s->nUnit) {
		const Unit *u = &s->unit[sel];
		int full = s->stats[u->type].hp ? s->stats[u->type].hp : 1;
		Rect bar = BAR;
		{                                            /* another side's unit shows its race's face only; several of one's own, the race's group (a player's screenshots of the original; RES.001 224 and 222, a frame a race) */
			int many = 0, j;
			for (j = 0; j < s->nUnit && many < 2; j++) many += s->unit[j].selected && s->unit[j].owner == ui->player && s->unit[j].state == UNIT_ALIVE;
			if (many > 1 && u->owner == ui->player) draw(w, out, SET_GROUP, ui->race, FACE_AT);
			else if (u->type >= 12 && u->type < 52 && u->owner != ui->player) draw(w, out, SET_OTHERS, (u->type - 12) / 10, FACE_AT);
			else if (u->type >= 12 && u->type < 52) draw(w, out, SET_FACES + (u->type - 12) / 10, (u->type - 12) % 10, FACE_AT);			else if (w->game != 2 && simIsDrone(u->type)) draw(w, out, SET_VEHICLES + 1, u->type == SIM_DRONE ? 1 : 0, FACE_AT);
			else if (w->game != 2 && simIsVehicle(u->type) && u->type - SIM_VEHICLE < 4) draw(w, out, SET_VEHICLES, u->type - SIM_VEHICLE, FACE_AT);
			else if (w->game != 2 && u->type == SIM_VEHICLE + 4) draw(w, out, SET_VEHICLES + 4, 3, FACE_AT);
		}
		if (simUnitName(s, u)) uiTextCentred(ui, w, out, NAME_X, NAME_Y, simUnitName(s, u));   /* named in the Hall: the name in place of the type's (seen) */
		else if (string(ui, simIsDrone(u->type) ? VEHICLE_NAMES + (u->type == SIM_DRONE ? 7 : 6) : simIsVehicle(u->type) ? VEHICLE_NAMES + u->type - SIM_VEHICLE : UNIT_NAMES + u->type, buf, sizeof buf)) uiTextCentred(ui, w, out, NAME_X, NAME_Y, buf);
		bar.x1 = bar.x0 + (bar.x1 - bar.x0) * (u->hp > 0 ? u->hp : 0) / full;
		gfxFill(out, bar, ui->health);
		if (s->stats[u->type].mana) {                    /* its mana now, out of its full */
			Rect m = MANA_BAR;
			m.x1 = m.x0 + (m.x1 - m.x0) * u->mana / s->stats[u->type].mana;
			if (m.x1 > m.x0) gfxFill(out, m, ui->mana);
		}
		if (w->game == 2 || !simIsVehicle(u->type)) gfxFill(out, SLOT1, 0);   /* a vehicle holds nothing: its slots stay plain (a player's screenshot) */
		{                                            /* the slots: a worker's loads, then items (WW.EXE: 225, frame per kind) */
			int pic[2] = { -1, -1 }, n = 0, j;
			for (j = 0; j < u->loads && n < 2; j++) pic[n++] = 0;
			for (j = 0; j < 2 && n < 2; j++)
				if (u->item[j] && s->itemIcon[s->item[u->item[j] - 1] & 15]) pic[n++] = s->itemIcon[s->item[u->item[j] - 1] & 15] - 1;
			if (simWorkGroup(s, u) == 2 || simWorkGroup(s, u) == 3 || pic[1] >= 0) gfxFill(out, SLOT2, 0);
			if (pic[0] >= 0) draw(w, out, SET_SACK, pic[0], SLOT1.x0, SLOT1.y0);
			if (pic[1] >= 0) draw(w, out, SET_SACK, pic[1], SLOT2.x0, SLOT2.y0);
		}
		if (w->game != 2 && simIsVehicle(u->type) && u->owner == ui->player) {   /* a vehicle: those aboard, a name a line, in the box under its
		                                                       bars (a player's screenshot of the original, 2026-12-22: 536,403 and 13 apart) */
			int j, n = 0;
			for (j = 0; j < SIM_CARGO; j++)
				if (u->cargo[j]) {
					const Unit *r = &s->unit[u->cargo[j] - 1];
					const char *nm = simUnitName(s, r);
					if (!nm && string(ui, UNIT_NAMES + r->type, buf, sizeof buf)) nm = buf;
					if (nm) uiTextAt(ui, w, out, RIDERS_X, RIDERS_Y + 13 * n, nm);
					n++;
				}
		}
		if (u->type >= 12 && u->type < 52) draw(w, out, SET_BODY + (u->type - 12) / 10, 0, -1, 0);
		if (u->type >= 12 && u->type < 52) {            /* and each bio-upgrade it has: frames 1-5 in the order of WW.EXE's bits (Strength, Stealth,
		                                                   Vision, Resilience, Speed), each at its own place; seen by anyone (a player's screenshots
		                                                   of all four races, 2026-12-23) */
			int k;
			for (k = 0; k < 5; k++) if (u->bio & (1 << k)) draw(w, out, SET_BODY + (u->type - 12) / 10, 1 + k, -1, 0);
		}
	} else {                                        /* nothing selected: the empty slots are covered */
		draw(w, out, SET_FRAME + ui->race, 10, -1, 0);
		draw(w, out, SET_FRAME + ui->race, 14, -1, 0);
		draw(w, out, SET_FRAME + ui->race, 15, -1, 0);
		if (selB >= 0 && selB < w->nThing && w->thing[selB].kind == THING_BUILDING && w->thing[selB].type < 24) {
			const Thing *t = &w->thing[selB];         /* a building: its picture, name and hit points (blue, seen) */
			int full = s->bstats[t->type].hp ? s->bstats[t->type].hp : 1;
			Rect bar = BAR;
			draw(w, out, SET_BUILDING + t->type / 6, BUILDING_FRAME[t->type % 6], FACE_AT);
			if (string(ui, BUILDING_NAMES + t->type, buf, sizeof buf)) uiTextCentred(ui, w, out, NAME_X, NAME_Y, buf);
			bar.x1 = bar.x0 + (bar.x1 - bar.x0) * s->bhp[selB] / full;
			if (bar.x1 > bar.x0) gfxFill(out, bar, ui->health);
		}
	}
}

/* The panel changes seldom and costs much to draw (the frame's pictures are large): what it was
 * asked to draw is summed first (gfx.h), and while the sums stay the same its pixels, the strip
 * right of the view and the one under it, are put back from a copy. */
void uiDraw(Ui *ui, World *w, const Sim *s, int sel, int selB, long resources, Surface *out)
{
	uint32_t sum[2];
	int rw = out->w - UI_VIEW_W, bh = out->h - UI_VIEW_H, y, whole;
	if (rw <= 0 || bh <= 0) { panelDraw(ui, w, s, sel, selB, resources, out); return; }
	gfxSumBegin((Rect){ 0, 0, UI_VIEW_W, UI_VIEW_H });
	panelDraw(ui, w, s, sel, selB, resources, out);
	whole = gfxSumEnd(sum);                               /* 0: something reaches into the view, so nothing is kept */
	if (kept.w != out->w || kept.h != out->h || !kept.px) {
		uint8_t *px = realloc(kept.px, (size_t)rw * (size_t)out->h + (size_t)UI_VIEW_W * (size_t)bh);
		kept.ok = 0;
		if (px) { kept.px = px; kept.w = out->w; kept.h = out->h; }
	}
	if (whole && kept.ok && kept.w == out->w && kept.h == out->h && kept.sum[0] == sum[0] && kept.sum[1] == sum[1] && kept.made == w->made && kept.sets == (const void *)w->set[0]) {
		for (y = 0; y < out->h; y++) memcpy(out->px + (size_t)y * out->pitch + UI_VIEW_W, kept.px + (size_t)y * rw, (size_t)rw);
		for (y = 0; y < bh; y++) memcpy(out->px + (size_t)(UI_VIEW_H + y) * out->pitch, kept.px + (size_t)rw * out->h + (size_t)y * UI_VIEW_W, (size_t)UI_VIEW_W);
		return;
	}
	panelDraw(ui, w, s, sel, selB, resources, out);
	kept.ok = 0;
	if (whole && kept.px && kept.w == out->w && kept.h == out->h) {
		for (y = 0; y < out->h; y++) memcpy(kept.px + (size_t)y * rw, out->px + (size_t)y * out->pitch + UI_VIEW_W, (size_t)rw);
		for (y = 0; y < bh; y++) memcpy(kept.px + (size_t)rw * out->h + (size_t)y * UI_VIEW_W, out->px + (size_t)(UI_VIEW_H + y) * out->pitch, (size_t)UI_VIEW_W);
		kept.sum[0] = sum[0]; kept.sum[1] = sum[1]; kept.made = w->made; kept.sets = (const void *)w->set[0]; kept.ok = 1;
	}
}

/* Icon of each command (set 202, gold frame). Seen in the game: Move 0, Attack 2, Group move 12,
 * battle cry 16, Option screen 42; the others are read off the icon sheet and not yet seen. */
static int icon(int cmd)
{
	if (cmd >= CMD_UPGRADES && cmd < CMD_UPGRADES + 5) return 2 * cmd;   /* 124-132 (assumed) */
	switch (cmd) {
	case CMD_MOVE: return 0;
	case CMD_ATTACK: return 2;
	case CMD_STOP: return 4;
	case CMD_GROUP: return 12;
	case CMD_SPELL: return 14;
	case CMD_BATTLECRY: return 16;
	case CMD_INFLUENCE: return 18;                           /* 2 x the command, as all the others */
	case CMD_OPTIONS: return 42;
	case CMD_RECRUIT: return 46;                             /* 2 x the command (assumed), and its row's four */
	case CMD_RECRUITS: case CMD_RECRUITS + 1: case CMD_RECRUITS + 2: case CMD_RECRUITS + 3: return 2 * cmd;
	case CMD_BUILD: return 6;                                /* seen: the worker's bar and Build row */
	case CMD_DROP: return 8;
	case CMD_UNLOAD: return 10;                              /* 2 x the command, as all the others seen */
	case CMD_WORKLAND: return 20;
	case CMD_REPAIR: return 22;
	case CMD_RETURN: return 26;
	case CMD_TAKERES: return 24;                             /* 2 x the command (assumed) */
	case CMD_LEARN: return 48;
	case CMD_SENDAWAY: return 34;                            /* seen on a recruit in the Hostel */
	case CMD_TRAIN: return 32;                               /* seen: advance unit training */
	case CMD_TRAINMAGE: return 138;                          /* seen: train Mage */
	case CMD_TRAINWARRIOR: return 134;                       /* the others read off the icon sheet */
	case CMD_TRAINSCOUT: return 136;
	case CMD_TRAINADV: return 140;
	case CMD_RESEARCH: return 28;
	case CMD_BIO: return 30;                                 /* 2 x the command (assumed) */
	case CMD_TREAT: return 38;
	case CMD_HIRE: return 36;
	case CMD_SOLIDWALL: return 64;
	case CMD_TRUCK: return 72;                               /* 2 x the command (assumed, as the walls) */
	case CMD_BARGE: return 74;
	case CMD_CRUISER: return 76;
	case CMD_SCOUTDRONE: return 80;
	case CMD_ATTACKDRONE: return 82;
	case CMD_OFFWALL: return 66;
	case CMD_ROCKROAD: return 68;
	case CMD_MINE: return 62;                                /* 2 x the command (assumed, as the walls) */
	case CMD_PAVEDROAD: return 70;
	case CMD_BRIDGE: return 78;
	default:
		if (cmd >= CMD_BUILDING && cmd < CMD_BUILDING + 6) return 50 + 2 * (cmd - CMD_BUILDING);
		if (cmd >= CMD_SPELLS && cmd < CMD_SPELLS + 20) return 84 + 2 * (cmd - CMD_SPELLS);   /* the icon sheet's spell pictures, in spell order */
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
	if (group == SIM_DRONE_GROUP) {                         /* the scout Move only, the attack drone Attack only (WW.EXE 0x44d6a7) */
		cmd[n++] = u->type == SIM_DRONE ? CMD_ATTACK : CMD_MOVE;
		return u->state == UNIT_ALIVE ? n : 0;
	}
	if (group == SIM_VEHICLE_GROUP) {                       /* vehicles (assumed): move, attack if armed, let them out */
		if (u->ferry) return 0;                             /* the Ferry is offered nothing (WW.EXE 0x44ce00) */
		cmd[n++] = CMD_MOVE;
		if (s->stats[u->type].melee || s->stats[u->type].ranged) cmd[n++] = CMD_ATTACK;
		cmd[n++] = CMD_STOP;
		if (simPassengers(u)) cmd[n++] = CMD_UNLOAD;
		return n;
	}
	if (u->recruit) { cmd[n++] = CMD_SENDAWAY; cmd[n++] = CMD_HIRE; return n; }   /* seen, in this order */
	if (u->site && s->site[u->site - 1].state == SITE_RISING && s->site[u->site - 1].builder - 1 == (int)(u - s->unit)) {
		cmd[n++] = CMD_STOP;                                /* a builder at work: the X alone (seen: an Obblinox Worker, a Shama'Li Initiate) */
		return n;
	}
	cmd[n++] = CMD_MOVE; cmd[n++] = CMD_ATTACK;
	if (group == 1) {
		cmd[n++] = CMD_GROUP; cmd[n++] = CMD_BATTLECRY;
		if (simHasRole(s, u->owner, 1)) cmd[n++] = CMD_RECRUIT;   /* WW.EXE's command 23; shown once there is an Inn (assumed: not on the bar seen without one) */
		cmd[n++] = CMD_OPTIONS;
		if (simCanBuyInfluence(s, (int)(u - s->unit)) == 0) cmd[n++] = CMD_INFLUENCE;   /* WW.EXE 0x44d57e: last, with 1000 resources and less than full Influence */
	}
	if (simWorkGroup(s, u) == 2 || simWorkGroup(s, u) == 3) {   /* workers and advanced workers; the Primemaker (WW.EXE 0x44ce00) */
		cmd[n++] = CMD_BUILD; cmd[n++] = CMD_WORKLAND; cmd[n++] = CMD_REPAIR;   /* seen on an Obblinox Worker with empty hands: Move, Attack, Build, Work land, Repair and no more */
	}
	if (u->item[0] || u->item[1]) cmd[n++] = CMD_DROP;       /* WW.EXE 0x44ce00: only while it carries a thing */
	if (u->loads || simCashable(s, u)) cmd[n++] = CMD_RETURN;   /* and Return only while it carries resources, whoever it is */
	if (simCanSteal(s, (int)(u - s->unit))) cmd[n++] = CMD_TAKERES;                /* WW.EXE 0x44ce00 */
	if (group == 9 || group == 10) { cmd[n++] = CMD_SPELL; cmd[n++] = CMD_LEARN; }
	{
		int kinds[4];
		if (simTrainKinds(s, (int)(u - s->unit), kinds)) cmd[n++] = CMD_TRAIN;   /* seen last on the Initiate's bar */
		if (simResearchOpen(s, (int)(u - s->unit)) && s->influence[u->owner] >= RESEARCH_INFLUENCE
		    && s->resources[u->owner] >= simResearchPrice(u->type >= 12 && u->type < 52 ? (u->type - 12) / 10 : -1, simResearchRole(s, (int)(u - s->unit))))
			cmd[n++] = CMD_RESEARCH;                        /* WW.EXE 0x44ce00: with something left to find, 2500 influence and the price */
		if (simUpgrades(s, (int)(u - s->unit))) cmd[n++] = CMD_BIO;            /* WW.EXE: offered while one is left */
		if (simCanTreat(s, (int)(u - s->unit))) cmd[n++] = CMD_TREAT;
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
	b->nsub = n; b->from = from;
	for (i = 0; i < n; i++) b->subcmd[b->left ? n - 1 - i : i] = cmds[i];
	b->subx = b->left ? ix + 63 - n * ICON : ix + ICON - 63;
	if (b->subx + n * ICON > b->viewRight) b->subx = b->viewRight - n * ICON;   /* kept in the view (the bot found one at x -8) */
	if (b->subx < b->viewLeft) b->subx = b->viewLeft;
	b->suby = b->y + 2 * ICON <= b->viewBottom ? b->y + ICON : b->y - ICON;   /* above when it won't fit (assumed) */
	b->sub = 1;
}

/* The Build row (seen on an Initiate): the six buildings, then Solid wall, Offensive wall, Rock
 * road, Courthouse nearest the unit; then the vehicles. As WW.EXE 0x44d714 fills it: a building is
 * in the row only when its check (0x44aacc) finds nothing missing, its price included, and a piece
 * or vehicle only when its own (0x4508dc) does; what the worker may not have, or the clan cannot
 * pay, is not shown at all. */
void uiBuildRow(Ui *ui, const Sim *s)
{
	static const struct { uint8_t piece, cmd; } lay[] = {
		{ PIECE_MINE, CMD_MINE }, { PIECE_SOLIDWALL, CMD_SOLIDWALL }, { PIECE_OFFWALL, CMD_OFFWALL },
		{ PIECE_ROCKROAD, CMD_ROCKROAD }, { PIECE_PAVEDROAD, CMD_PAVEDROAD }, { PIECE_BRIDGE, CMD_BRIDGE } };
	int cmds[18], i, n = 0, unit = ui->bar.unit;
	const Unit *u = &s->unit[unit];
	int race = u->type >= 12 && u->type < 52 ? (u->type - 12) / 10 : ui->race;
	for (i = 0; i < 6; i++) if (simMayBuild(s, unit, ui->race * 6 + i) == 0) cmds[n++] = CMD_BUILDING + i;
	for (i = 0; i < 6; i++)
		if (simMayLay(s, unit, lay[i].piece) == 0 && s->resources[u->owner] >= simPiecePrice(s, lay[i].piece, race)) cmds[n++] = lay[i].cmd;
	for (i = 0; i < 3; i++) if (simVehicleCheck(s, unit, i) == 0) cmds[n++] = CMD_TRUCK + i;
	if (simVehicleCheck(s, unit, 7) == 0) cmds[n++] = CMD_SCOUTDRONE;
	if (simVehicleCheck(s, unit, 6) == 0) cmds[n++] = CMD_ATTACKDRONE;
	if (n) uiSubRow(ui, CMD_BUILD, cmds, n); else ui->bar.sub = 0;
}

void uiBarOpen(Ui *ui, const Sim *s, int u, int sqx, int sqy, Rect view)
{
	UiBar *b = &ui->bar;
	const Unit *un = &s->unit[u];
	int right = un->facing >= 1 && un->facing <= 3;          /* opens on the side it faces (seen) */
	b->n = commands(s, un, b->cmd);
	b->open = b->n > 0; b->unit = u; b->sub = 0; b->strip = 0; b->viewBottom = view.y1; b->viewLeft = view.x0; b->viewRight = view.x1;
	{                                                        /* seen: "Hire Initiate (900R)" */
		char name[32];
		if (!string(ui, UNIT_NAMES + un->type, name, sizeof name)) name[0] = 0;
		snprintf(ui->hire, sizeof ui->hire, "Hire %s (%dR)", name, simHirePrice(s, u));
	}
	if (!b->open) return;
	if (right && sqx + WORLD_SQ + b->n * ICON > view.x1) right = 0;
	if (!right && sqx - b->n * ICON < view.x0) right = 1;
	b->x = right ? sqx + WORLD_SQ : sqx - b->n * ICON;
	if (b->x + b->n * ICON > view.x1) b->x = view.x1 - b->n * ICON;   /* too long for either side (11 commands inside a technical facility, found by the bots): it stays in the view, over the unit if it must (ours) */
	if (b->x < view.x0) b->x = view.x0;
	b->y = sqy; b->left = !right;
	if (b->y + ICON > view.y1) b->y = view.y1 - ICON;     /* a unit at the view's edge: the bar stays in it (the bot found one at y -3) */
	if (b->y < view.y0) b->y = view.y0;
	if (!right) {                                            /* Move stays next to the unit */
		int i, t;
		for (i = 0; i < b->n / 2; i++) { t = b->cmd[i]; b->cmd[i] = b->cmd[b->n - 1 - i]; b->cmd[b->n - 1 - i] = t; }
	}
}

void uiBarShare(Ui *ui, const Sim *s)
{
	UiBar *b = &ui->bar;
	int i, k, j, n = 0, other[UI_BARMAX], no, owner;
	if (!b->open || b->sub) return;
	owner = s->unit[b->unit].owner;
	for (k = 0; k < b->n; k++) {
		int all = 1;
		for (i = 0; i < s->nUnit && all; i++) {
			const Unit *u = &s->unit[i];
			if (i == b->unit || !u->selected || u->owner != owner || u->state != UNIT_ALIVE) continue;
			no = commands(s, u, other);
			for (j = 0; j < no && other[j] != b->cmd[k]; j++) ;
			if (j == no) all = 0;
		}
		if (all) b->cmd[n++] = b->cmd[k];
	}
	if (b->left) b->x += (b->n - n) * ICON;                  /* it stays against the unit */
	b->n = n; b->open = n > 0;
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
	{
		int hx = ui->bar.open && ui->bar.strip ? ui->bar.x + ui->bar.n * ICON + 8 : 30;   /* the commands in the bottom bar: the hint after them */
		const char *t = i == CMD_HIRE ? ui->hire : i >= 0 && string(ui, HINTS + 75 * ui->race + i, buf, sizeof buf) ? buf : NULL;
		if (!t && i < 0 && ui->selLine >= 0 && string(ui, (unsigned)ui->selLine, buf, sizeof buf)) t = buf;
		ui->lineEnd = 0;
		if (t) {
			const D3gr *f = worldSet(w, 0, FONT + 4 * ui->race);
			if (!f || hx + textWidth(f, t) <= out->w - 4) { text(f, out, hx, 460 + ui->oy, t); ui->lineEnd = hx + textWidth(f, t); }
			else {                                          /* ours: too long for the line (the original cuts it off at the screen's edge): wrapped at word gaps, the last line in the bar and the others above it, clear of an open row and of the panel */
				char line[8][200]; int n = 0, k, x = hx, right = ui->bar.open && ui->bar.viewRight > hx ? ui->bar.viewRight - 4 : out->w - 4;
				const char *p = t;
				if (ui->bar.open && ui->bar.sub && ui->bar.subx + ui->bar.nsub * ICON + 8 > x) x = ui->bar.subx + ui->bar.nsub * ICON + 8;
				while (*p && n < 8) {
					int brk = 0, len;
					for (len = 0; p[len] && len < 198; len++) {
						memcpy(line[n], p, (size_t)len + 1); line[n][len + 1] = 0;
						if (x + textWidth(f, line[n]) > right && brk) break;
						if (p[len] == ' ') brk = len;
					}
					if (p[len] && brk) len = brk;
					memcpy(line[n], p, (size_t)len); line[n][len] = 0;
					p += len; while (*p == ' ') p++;
					n++;
				}
				for (k = 0; k < n; k++) {
					text(f, out, x, 460 + ui->oy - 16 * (n - 1 - k), line[k]);
					if (k == n - 1) ui->lineEnd = x + textWidth(f, line[k]);
				}
			}
		}
	}
	if (ui->msgTicks) {                                 /* wrapped at word gaps to the view's width */
		const D3gr *f = worldSet(w, 0, FONT + 4 * ui->race);
		const char *p = ui->msg; char line[256]; int y = 0, n;
		while (*p && f) {
			int brk = 0;
			for (n = 0; p[n] && n < 255; n++) {
				memcpy(line, p, (size_t)n + 1); line[n + 1] = 0;
				if (textWidth(f, line) > MSG_WIDTH(out) && brk) break;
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

/* RES.000 string `index` with two numbers put in ("%d units allowed / %d current"); its line
 * break becomes a space on the one-line message. */
void uiMessageNumbers(Ui *ui, int index, int a, int b)
{
	char f[96], *p; int pct = 0;
	if (!string(ui, (unsigned)index, f, sizeof f)) return;
	for (p = f; *p; p++) { if (*p == 1) *p = ' '; if (*p == '%') { if (p[1] != 'd') return; pct++; } }
	if (pct != 2) return;
	snprintf(ui->msg, sizeof ui->msg, f, a, b); ui->msgTicks = UI_MSG_TICKS;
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

void uiMessageText(Ui *ui, const char *t) { snprintf(ui->msg, sizeof ui->msg, "%s", t); ui->msgTicks = UI_MSG_TICKS; }
void uiLine(Ui *ui, World *w, Surface *out, const char *t) { text(worldSet(w, 0, FONT + 4 * ui->race), out, HINT_AT, t); }

void uiGlyphs(const D3gr *font, Surface *out, int x, int y, const char *str) { text(font, out, x, y, str); }
int uiGlyphsWidth(const D3gr *font, const char *str) { return textWidth(font, str); }
void uiTextAt(Ui *ui, World *w, Surface *out, int x, int y, const char *t) { text(worldSet(w, 0, FONT + 4 * ui->race), out, x, y, t); }

/* ---- the help ---- */

static void gameBox(World *w, Surface *out, int race, int x0, int y0, int bw, int bh);

/* Seen in the game: a box over the whole screen, text from 40, 44 in the hint font, 16 a line,
 * links underlined; the options kit's button strip (frame 6: tick and back) at 207, 362 with the
 * up / down button (frame 9) in its middle. A unit page ("[^pN]" first) is drawn over picture N of
 * the list 1644, its text laid out with spaces from 18, 30, the same strip over it. Up and
 * down go to the string before and after (a "-MORE-" page's next), back to the page come from. */
#define HELP_CONTENTS 1405
#define HELP_LAST 1642
#define HELP_LINKS 1643
#define HELP_PICTURES 1644
#define HELP_X 40
#define HELP_Y 43
#define HELP_PIC_X 18                     /* a picture page's text (seen) */
#define HELP_PIC_Y 28
#define HELP_DY 16
#define HELP_WIDTH 560
#define HELP_STRIP_X 207
#define HELP_STRIP_Y 362

static int helpList(const Ui *ui, unsigned list, int k)     /* item k of a reference list: its entry number, -1 none */
{
	uint32_t n; const uint8_t *p = resEntry(&ui->text, list, &n);
	if (!p || k < 0 || (uint32_t)k * 4 + 4 > n) return -1;
	return p[4 * k] | p[4 * k + 1] << 8;
}

static void helpShow(Ui *ui, World *w, int page)
{
	const D3gr *f = worldSet(w, 0, END_FONT + 4 * ui->race);
	uint32_t n; const uint8_t *src; char line[512]; int len = 0, ll = 0, pic = 0;
	uint32_t i = 0;
	if (page < HELP_CONTENTS) page = HELP_CONTENTS;
	if (page > HELP_LAST) page = HELP_LAST;
	ui->helpPage = page; ui->helpLines = 0; ui->nHelpLink = 0; line[0] = 0;
	if (ui->helpPicOk) { d3grFree(&ui->helpPic); ui->helpPicOk = 0; }
	if (!(src = resEntry(&ui->text, (unsigned)page, &n))) return;
	if (n > 4 && !memcmp(src, "[^p", 3)) {                  /* a picture page */
		int k = atoi((const char *)src + 3), e = helpList(ui, HELP_PICTURES, k);
		uint32_t pn; const uint8_t *pp = e >= 0 ? resEntry(&ui->menus, (uint32_t)e, &pn) : NULL;
		ui->helpPicOk = pp && !d3grParse(&ui->helpPic, pp, pn);
		while (i < n && src[i] != ']') i++;
		if (i < n) i++;
		pic = 1;
	}
#define ENDLINE() do { if (len + ll + 1 < (int)sizeof ui->helpText) { memcpy(ui->helpText + len, line, (size_t)ll + 1); len += ll + 1; ui->helpLines++; } ll = 0; line[0] = 0; } while (0)
	while (i < n && src[i]) {
		char word[256]; int wl = 0, link = -1, sp = 0, x0;
		if (src[i] == 1) { ENDLINE(); i++; continue; }
		while (i < n && src[i] == ' ') { sp++; i++; }
		if (i >= n || !src[i] || src[i] == 1) continue;       /* spaces at a line's end */
		if (src[i] == '[') {                                 /* [Text^N]: a link, kept whole */
			uint32_t j = i + 1;
			while (j < n && src[j] && src[j] != '^' && src[j] != ']' && wl < 255) word[wl++] = (char)src[j++];
			if (j < n && src[j] == '^') { link = atoi((const char *)src + j + 1); while (j < n && src[j] && src[j] != ']') j++; }
			i = j < n && src[j] == ']' ? j + 1 : j;
		} else while (i < n && src[i] && src[i] != ' ' && src[i] != 1 && src[i] != '[' && wl < 255) word[wl++] = (char)src[i++];
		word[wl] = 0;
		if (!pic && ll) {                                    /* wrapped at word gaps; a line's leading spaces stay */
			char test[1024];
			snprintf(test, sizeof test, "%s%*s%s", line, sp, "", word);
			if (textWidth(f, test) > HELP_WIDTH) { ENDLINE(); sp = 0; }
		}
		if (ll + sp + wl + 1 >= (int)sizeof line) continue;
		memset(line + ll, ' ', (size_t)sp); ll += sp; line[ll] = 0;
		x0 = textWidth(f, line);
		memcpy(line + ll, word, (size_t)wl + 1); ll += wl;
		if (link >= 0 && ui->nHelpLink < 64) {
			int target = helpList(ui, HELP_LINKS, link), k = ui->nHelpLink++;
			ui->helpLink[k].line = (int16_t)ui->helpLines; ui->helpLink[k].x0 = (int16_t)x0; ui->helpLink[k].x1 = (int16_t)textWidth(f, line);
			ui->helpLink[k].page = (int16_t)(target >= 0 ? target : HELP_CONTENTS);
		}
	}
	if (ll) ENDLINE();
#undef ENDLINE
}

void uiHelpOpen(Ui *ui, World *w)
{
	if (!ui->optKitOk && ui->menus.data) {                  /* the buttons: the options kit */
		uint32_t n; const uint8_t *d = resEntry(&ui->menus, 10 + (uint32_t)ui->race, &n);
		ui->optKitOk = d && !d3grParse(&ui->optKit, d, n);
	}
	ui->helpOn = 1; ui->helpDepth = 0; helpShow(ui, w, HELP_CONTENTS);
}

void uiHelpClose(Ui *ui)
{
	ui->helpOn = 0;
	if (ui->helpPicOk) { d3grFree(&ui->helpPic); ui->helpPicOk = 0; }
}

int uiHelpStep(Ui *ui, World *w, int dir)
{
	if (dir) { helpShow(ui, w, ui->helpPage + dir); return 1; }
	if (!ui->helpDepth) { uiHelpClose(ui); return 0; }
	helpShow(ui, w, ui->helpStack[--ui->helpDepth]);
	return 1;
}

enum { HELP_NONE, HELP_TICK, HELP_UP, HELP_DOWN, HELP_BACK };
static int helpButton(int x, int y)
{
	int dx, dy = y - (HELP_STRIP_Y + 36);
	if (abs(dy) > 24) return HELP_NONE;
	dx = x - (HELP_STRIP_X + 39); if (dx * dx + dy * dy <= 24 * 24) return HELP_TICK;
	dx = x - (HELP_STRIP_X + 221); if (dx * dx + dy * dy <= 24 * 24) return HELP_BACK;
	dx = x - (HELP_STRIP_X + 126); if (dx * dx + dy * dy <= 21 * 21) return dy < 0 ? HELP_UP : HELP_DOWN;
	return HELP_NONE;
}

int uiHelpClick(Ui *ui, World *w, int x, int y)
{
	int k, b = helpButton(x, y);
	if (b == HELP_TICK) { uiHelpClose(ui); return 0; }
	if (b == HELP_BACK) return uiHelpStep(ui, w, 0);
	if (b == HELP_UP) return uiHelpStep(ui, w, -1);
	if (b == HELP_DOWN) return uiHelpStep(ui, w, 1);
	for (k = 0; k < ui->nHelpLink; k++) {
		int ox = ui->helpPicOk ? HELP_PIC_X : HELP_X, ly = (ui->helpPicOk ? HELP_PIC_Y : HELP_Y) + HELP_DY * ui->helpLink[k].line;
		if (y < ly - 2 || y >= ly + HELP_DY - 2 || x < ox + ui->helpLink[k].x0 || x >= ox + ui->helpLink[k].x1) continue;
		if (ui->helpDepth < 32) ui->helpStack[ui->helpDepth++] = ui->helpPage;
		helpShow(ui, w, ui->helpLink[k].page);
		return 1;
	}
	return 1;
}

void uiHelpDraw(Ui *ui, World *w, Surface *out, int mx, int my, int held)
{
	const D3gr *f = worldSet(w, 0, END_FONT + 4 * ui->race);
	Rect all = { 0, 0, out->w, out->h };
	const char *p = ui->helpText;
	int k, b = held ? helpButton(mx, my) : HELP_NONE, y, ox = ui->helpPicOk ? HELP_PIC_X : HELP_X, oy = ui->helpPicOk ? HELP_PIC_Y : HELP_Y;
	uint8_t ink = 0;
	gfxFill(out, all, 0);
	if (ui->helpPicOk && ui->helpPic.count && ui->helpPic.frame[0].pixels) gfxBlit(out, all, &ui->helpPic.frame[0], 0, 0, 0);
	else gameBox(w, out, ui->race, 16, 24, 36, 25);
	if (f && 'H' < f->count && f->frame['H'].pixels) {       /* the underline: the font's own colour */
		const D3grFrame *g = &f->frame['H'];
		for (k = 0; k < g->w * g->h && !ink; k++) ink = g->pixels[k];
	}
	for (k = 0, y = oy; k < ui->helpLines; k++, y += HELP_DY) { text(f, out, ox, y, p); p += strlen(p) + 1; }
	for (k = 0; k < ui->nHelpLink && ink; k++) {
		Rect r = { ox + ui->helpLink[k].x0, oy + HELP_DY * ui->helpLink[k].line + 12, ox + ui->helpLink[k].x1, oy + HELP_DY * ui->helpLink[k].line + 13 };
		gfxFill(out, r, ink);
	}
	if (ui->optKitOk) {
		Rect a2 = all;
		const D3gr *kit = &ui->optKit;
#define KIT(fr, px, py) do { if ((fr) < kit->count && kit->frame[fr].pixels) gfxBlit(out, a2, &kit->frame[fr], (px) + kit->frame[fr].x, (py) + kit->frame[fr].y, 0); } while (0)
		KIT(6, HELP_STRIP_X, HELP_STRIP_Y);
		if (b == HELP_TICK) KIT(7, HELP_STRIP_X, HELP_STRIP_Y);
		if (b == HELP_BACK) KIT(8, HELP_STRIP_X, HELP_STRIP_Y);
		KIT(b == HELP_UP ? 10 : b == HELP_DOWN ? 11 : 9, HELP_STRIP_X + 105, HELP_STRIP_Y + 14);
#undef KIT
	}
}

/* ---- the end screen ---- */

#define END_PICTURE_WON  19            /* + race, RES.004 */
#define END_PICTURE_LOST 27
#define END_PALETTE_WON  15            /* + race: 32 bytes, then 256 x 6-bit RGB */
#define END_PALETTE_LOST 23
#define END_STRINGS      1045          /* "Victory", "Defeat", then the six counts' "...: %d" */

/* Briefing layout, from the game's button table (WW.EXE 0x4b6f78) and the screenshots. */
#define BRIEF_PALETTE  24                  /* RES.004: the menu palette (all races) */
#define BRIEF_STRINGS  1179                /* + 20 x race + 2 x map */
#define BRIEF_BOX_X0 20                    /* the map window, filled dark, holds the text */
#define BRIEF_BOX_Y0 20
#define BRIEF_BOX_X1 619                   /* the code clips to 20..618 x 20..306 */
#define BRIEF_BOX_Y1 307
#define BRIEF_TILES 197                    /* RES.001: + race, 16x16 tiles filling the box */
#define BRIEF_X 26                         /* text: font 231 + 4 x race, lines every 20 px (seen) */
#define BRIEF_Y 26
#define BRIEF_DY 20
#define BRIEF_WIDTH 588                     /* seen: a line 587 wide stays whole, one of 590 is broken (a built-in scenario's briefing) */
#define BRIEF_ROWS 14                      /* lines that fit */
#define BRIEF_HINT_X 26                    /* the hint under the box (assumed: the race's hint font) */
#define BRIEF_HINT_Y 313
#define BRIEF_HINT 525                     /* RES.000: + the button table's number */

static void briefFree(Ui *ui)
{
	if (ui->kitOk) { d3grFree(&ui->kit); ui->kitOk = 0; }
	if (ui->buttonsOk) { d3grFree(&ui->buttons); ui->buttonsOk = 0; }
	free(ui->brief); ui->brief = NULL; ui->briefLines = ui->briefTop = 0;
}

int uiBriefingOpen(Ui *ui, World *w, int race, int k, const char *clan, uint8_t pal[768])
{
	uint32_t n; const uint8_t *p; int i, len;
	const D3gr *f = worldSet(w, 0, END_FONT + 4 * race);
	char *raw, *src, *out, word[256];
	briefFree(ui);
	if (!ui->menus.data || !f) return -1;
	p = resEntry(&ui->menus, (uint32_t)race, &n);
	if (!p || d3grParse(&ui->kit, p, n)) return -1;
	ui->kitOk = 1;
	p = resEntry(&ui->menus, 4, &n);
	ui->buttonsOk = p && !d3grParse(&ui->buttons, p, n);
	p = resEntry(&ui->menus, BRIEF_PALETTE, &n);
	if (!p || n < 32 + 768) return -1;
	for (i = 0; i < 768; i++) pal[i] = (uint8_t)(p[32 + i] << 2);
	{	/* the box's dark fill, (20,12,12) on the screenshots: the nearest colour of the palette */
		int best = 1 << 30;
		for (i = 1; i < 256; i++) {
			int d = abs(pal[3*i] - 20) + abs(pal[3*i+1] - 12) + abs(pal[3*i+2] - 12);
			if (d < best) { best = d; ui->briefFill = (uint8_t)i; }
		}
		ui->hallBar = nearest(pal, 248, 132, 132); ui->hallPick = nearest(pal, 0, 152, 0); ui->hallEdge = nearest(pal, 88, 0, 0);   /* seen on the Hall */
	}
	/* the text: 0x01 breaks a line, %s is the clan's name; wrapped at word gaps */
	if (!(raw = malloc(8192)) || !(ui->brief = malloc(8192))) { free(raw); return -1; }
	{
		char fmt[4096];
		if (!string(ui, BRIEF_STRINGS + 20 * (unsigned)race + 2 * (unsigned)k, fmt, sizeof fmt)) fmt[0] = 0;
		snprintf(raw, 8192, fmt, clan);
	}
	out = ui->brief; src = raw; len = 0;
	{
		char line[768]; int gapN = 1; line[0] = 0;
		while (1) {
			int wl = 0;
			if (!line[0]) {                    /* a line's leading spaces stay (the clan's name is indented) */
				int sp = 0;
				while (src[sp] == ' ' && sp < 60) sp++;
				if (sp && src[sp] && src[sp] != 1) { memset(line, ' ', (size_t)sp); line[sp] = 0; }
			}
			{ int gap = 0; while (*src == ' ') src++, gap++; gapN = gap; }
			while (src[wl] && src[wl] != ' ' && src[wl] != 1 && wl < 255) wl++;
			memcpy(word, src, (size_t)wl); word[wl] = 0;
			if (wl) {
				char test[1100];
				int lead = line[0] && line[strspn(line, " ")] == 0;
				char gapS[8] = " ";
				if (gapN > 1 && gapN < 8) { memset(gapS, ' ', (size_t)gapN); gapS[gapN] = 0; }   /* the text's own gaps (two after a full stop) */
				snprintf(test, sizeof test, "%.511s%s%.255s", line, line[0] && !lead ? gapS : "", word);
				if (line[0] && textWidth(f, test) > BRIEF_WIDTH) {
					len += snprintf(out + len, (size_t)(8192 - len), "%s", line) + 1; ui->briefLines++;
					snprintf(line, sizeof line, "%s", word);
				} else snprintf(line, sizeof line, "%.760s", test);
				src += wl;
			}
			if (*src == 1 || !*src) {
				len += snprintf(out + len, (size_t)(8192 - len), "%s", line) + 1; ui->briefLines++;
				line[0] = 0;
				if (!*src || len > 8000) break;
				src++;
			}
		}
	}
	free(raw);
	return 0;
}

/* Click areas, from the game's button table (WW.EXE 0x4b6f78): records 0, 1, 2 and 6. */
static const struct { int x0, y0, x1, y1, id; } briefButton[] = {
	{ 446, 342, 480, 357, BRIEF_UP }, { 446, 358, 480, 376, BRIEF_DOWN },
	{ 509, 402, 555, 448, BRIEF_ACCEPT }, { 561, 402, 607, 448, BRIEF_BACK },
};

int uiBriefingAt(const Ui *ui, int x, int y)
{
	unsigned k;
	if (!ui->kitOk) return BRIEF_NONE;
	for (k = 0; k < sizeof briefButton / sizeof briefButton[0]; k++)
		if (x >= briefButton[k].x0 && x <= briefButton[k].x1 && y >= briefButton[k].y0 && y <= briefButton[k].y1) return briefButton[k].id;
	return BRIEF_NONE;
}

void uiBriefingScroll(Ui *ui, int lines)
{
	ui->briefTop += lines;
	if (ui->briefTop > ui->briefLines - BRIEF_ROWS) ui->briefTop = ui->briefLines - BRIEF_ROWS;
	if (ui->briefTop < 0) ui->briefTop = 0;
}

void uiBriefingDraw(Ui *ui, World *w, Surface *out, int mx, int my, int held)
{
	static const int kitFrames[] = { 0, 17, 41 };   /* frame, the plain lower panel, the plate over the unused button */
	Rect all = { 0, 0, out->w, out->h };
	const D3gr *f = worldSet(w, 0, END_FONT + 4 * ui->race), *hint = worldSet(w, 0, FONT + 4 * ui->race);
	int k, y, at = uiBriefingAt(ui, mx, my);
	const char *line;
	memset(out->px, 0, (size_t)out->pitch * (size_t)out->h);
	if (!ui->kitOk) return;
	for (k = 0; k < 3; k++) if (kitFrames[k] < ui->kit.count && ui->kit.frame[kitFrames[k]].pixels)
		gfxBlit(out, all, &ui->kit.frame[kitFrames[k]], ui->kit.frame[kitFrames[k]].x, ui->kit.frame[kitFrames[k]].y, 0);
	{	/* the code: the arrow lit when there is more text than fits (kit frame 34, 35/36 pressing
		 * its upper/lower half); Accept and Back pressed (frames 15, 16). Hovering only shows the
		 * hint: in the original the buttons did not light under the mouse. */
		int fr = -1, bx = 0, by = 0;
		if (ui->briefLines > BRIEF_ROWS - 1) { fr = held && at == BRIEF_UP ? 35 : held && at == BRIEF_DOWN ? 36 : 34; bx = 444; by = 340; }
		if (fr >= 0 && fr < ui->kit.count && ui->kit.frame[fr].pixels) gfxBlit(out, all, &ui->kit.frame[fr], bx, by, 0);
		fr = !held ? -1 : at == BRIEF_ACCEPT ? 15 : at == BRIEF_BACK ? 16 : -1;
		if (fr >= 0 && fr < ui->kit.count && ui->kit.frame[fr].pixels) gfxBlit(out, all, &ui->kit.frame[fr], ui->kit.frame[fr].x, ui->kit.frame[fr].y, 0);
	}
	{	/* the box: tiles 9, 10, 17, 18 of the race's set, picked by the C library's generator seeded
		 * with 0x8000 (as the game does), so the pattern is the same every time */
		static const uint8_t pick[4] = { 9, 10, 17, 18 };
		const D3gr *t = worldSet(w, 0, BRIEF_TILES + (unsigned)ui->race);
		Rect box = { BRIEF_BOX_X0, BRIEF_BOX_Y0, BRIEF_BOX_X1, BRIEF_BOX_Y1 };
		uint32_t seed = 0x8000; int x;
		gfxFill(out, box, ui->briefFill);
		for (y = BRIEF_BOX_Y0; y < BRIEF_BOX_Y1; y += 16)
			for (x = BRIEF_BOX_X0; x < BRIEF_BOX_X1; x += 16) {
				int fr;
				seed = seed * 0x41c64e6du + 0x3039u;
				fr = pick[((seed >> 16) & 0x7fff) % 4];
				if (t && fr < t->count && t->frame[fr].pixels) gfxBlit(out, box, &t->frame[fr], x, y, 1);
			}
	}
	for (k = 0, y = BRIEF_Y, line = ui->brief; line && k < ui->briefLines; k++, line += strlen(line) + 1)
		if (k >= ui->briefTop && k < ui->briefTop + BRIEF_ROWS) { text(f, out, BRIEF_X, y, line); y += BRIEF_DY; }
	if (at == BRIEF_ACCEPT || at == BRIEF_BACK) {    /* the button table: 2 Accept, 6 Back */
		char s[96];
		if (string(ui, BRIEF_HINT + (at == BRIEF_ACCEPT ? 2 : 6), s, sizeof s)) text(hint, out, BRIEF_HINT_X, BRIEF_HINT_Y, s);
	}
}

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

/* ---- The Hall of Heroes. Layout from the game's button table (records 0-14) and the running
 * game after Tha'Roon 1: kit frame 0, the campaign map of the next mission (kit frame = its
 * number), the + button (RES.004 entry 4, frame 4); while adding, the plate over Back (kit 40),
 * the unit shown on its plate (kit 10: its map picture, frame 12), its type and a health bar;
 * while choosing, the plate over Load/Save (kit 41). Slots: the unit's portrait at 22 + 59 x
 * slot, 389, framed in green when chosen. ---- */

#define HALL_LABELS 1259
#define HALL_LABEL_FONT 249
#define HALL_SLOT_X 22
#define HALL_SLOT_DX 59
#define HALL_SLOT_Y 389
#define HALL_SPRITE_X (-114)            /* the shown unit's picture: frame 12 at its offset from here */
#define HALL_SPRITE_Y 266
#define HALL_TYPE_X 74                  /* its type (RES.000 346 + type) and health bar, 104 px full */
#define HALL_TYPE_Y 353
#define HALL_NAME_Y 337
#define HALL_BAR_X 75
#define HALL_BAR_Y 373
#define HALL_HINT_ADD 1101              /* "Click on + button to add units to the Hall of Heroes." */
#define HALL_HINT_PICK 1102             /* "Left-Click on portraits to select some units from hall for next scenario" */

static const struct { int x0, y0, x1, y1, id, adding, picking; } hallButton[] = {
	{ 446, 342, 480, 357, HALL_PREV, 1, 0 }, { 446, 358, 480, 376, HALL_NEXT, 1, 0 },
	{ 509, 345, 555, 391, HALL_ADD, 1, 0 }, { 561, 345, 607, 368, HALL_LOAD, 1, 0 }, { 561, 369, 607, 391, HALL_SAVE, 1, 0 },
	{ 509, 402, 555, 448, HALL_ACCEPT, 1, 1 }, { 561, 402, 607, 448, HALL_BACK, 0, 1 },
};

int uiHallAt(int pick, int x, int y)
{
	unsigned k;
	for (k = 0; k < sizeof hallButton / sizeof hallButton[0]; k++)
		if ((pick ? hallButton[k].picking : hallButton[k].adding) &&
		    x >= hallButton[k].x0 && x <= hallButton[k].x1 && y >= hallButton[k].y0 && y <= hallButton[k].y1) return hallButton[k].id;
	for (k = 0; k < HALL_SLOTS; k++)
		if (x >= HALL_SLOT_X + HALL_SLOT_DX * (int)k && x <= HALL_SLOT_X + HALL_SLOT_DX * (int)k + 52 && y >= HALL_SLOT_Y && y <= HALL_SLOT_Y + 68) return HALL_SLOT0 + (int)k;
	return HALL_NONE;
}

static void kitDraw(Surface *out, const D3gr *g, int f)
{
	Rect all = { 0, 0, out->w, out->h };
	if (f >= 0 && f < g->count && g->frame[f].pixels) gfxBlit(out, all, &g->frame[f], g->frame[f].x, g->frame[f].y, 0);
}

int uiHallNameFits(const Ui *ui, World *w, const char *name, int ch)
{
	const D3gr *hint = worldSet(w, 0, FONT + 4 * ui->race);
	char one[2] = { (char)ch, 0 };
	return strlen(name) < SIM_NAME - 1 && hint && textWidth(hint, name) + textWidth(hint, one) < 96;
}

void uiHallDraw(Ui *ui, World *w, const Sim *s, Surface *out, const Hall *h, int pick, int mission, int limit, int mx, int my, int held)
{
	const D3gr *hint = worldSet(w, 0, FONT + 4 * ui->race);
	Rect all = { 0, 0, out->w, out->h };
	int at = uiHallAt(pick, mx, my), k;
	char buf[160];
	(void)s;
	memset(out->px, 0, (size_t)out->pitch * (size_t)out->h);
	if (!ui->kitOk) return;
	kitDraw(out, &ui->kit, 0);
	kitDraw(out, &ui->kit, mission >= 1 && mission <= 7 ? mission : 1);
	if (mission >= 1 && mission <= 7 && ui->labelsOk) {   /* its three place names (WW.EXE: RES.000 1259 + 21 x race + 3 x mission, font 249) */
		const D3gr *lf = worldSet(w, 0, HALL_LABEL_FONT);
		for (k = 0; k < 3; k++) {
			int i = 21 * ui->race + 3 * (mission - 1) + k;
			if (lf && string(ui, HALL_LABELS + (unsigned)i, buf, sizeof buf)) text(lf, out, ui->labelX[i], ui->labelY[i], buf);
		}
	}
	kitDraw(out, &ui->kit, pick ? 41 : 40);
	if (ui->buttonsOk) kitDraw(out, &ui->buttons, held && at == HALL_ADD ? 5 : 4);
	if (held) kitDraw(out, &ui->kit, at == HALL_ACCEPT ? 15 : at == HALL_BACK ? 16 : at == HALL_PREV ? 12 : at == HALL_NEXT ? 13 : at == HALL_LOAD ? 18 : at == HALL_SAVE ? 19 : -1);
	if (!pick && h->cur >= 0 && h->cur < h->ncand) {       /* the unit shown */
		const SimHero *c = &h->cand[h->cur];
		const D3gr *set = worldUnitSet(w, c->type);
		kitDraw(out, &ui->kit, 10);
		if (set && set->count > 12 && set->frame[12].pixels) gfxBlit(out, all, &set->frame[12], HALL_SPRITE_X + set->frame[12].x, HALL_SPRITE_Y + set->frame[12].y, 0);
		snprintf(buf, sizeof buf, "%s_", c->name);         /* its name as typed so far, and the mark for the next letter */
		text(hint, out, HALL_TYPE_X, HALL_NAME_Y, buf);
		if (string(ui, UNIT_NAMES + c->type, buf, sizeof buf)) text(hint, out, HALL_TYPE_X, HALL_TYPE_Y, buf);
		gfxRect(out, all, HALL_BAR_X - 1, HALL_BAR_Y - 1, HALL_BAR_X + 104, HALL_BAR_Y + 6, ui->hallEdge);
		if (h->candHp[h->cur]) gfxFill(out, (Rect){ HALL_BAR_X, HALL_BAR_Y, HALL_BAR_X + h->candHp[h->cur], HALL_BAR_Y + 6 }, ui->hallBar);
	}
	for (k = 0; k < HALL_SLOTS; k++) {
		int x = HALL_SLOT_X + HALL_SLOT_DX * k, t = h->hero[k].type;
		if (!h->used[k]) continue;
		if (t >= 12 && t < 52) draw(w, out, SET_FACES + (unsigned)(t - 12) / 10, (t - 12) % 10, x, HALL_SLOT_Y);
		if (pick ? h->chosen[k] : h->sel == k) gfxRect(out, all, x, HALL_SLOT_Y, x + 52, HALL_SLOT_Y + 72, ui->hallPick);   /* seen: 81-133 x 389-461 on slot 2 */
	}
	if (pick && !h->told) {                                 /* choosing begins with its instructions in a box, until a click (WW.EXE 0x46b3f1):
	                                                           9 x 7 pieces at 240,200, the words from 260,220 in lines of 16, 112 wide */
		char *word, *save, line[128] = "";
		int y = 220;
		gameBox(w, out, ui->race, 240, 200, 9, 7);
		if (!string(ui, HALL_HINT_PICK, buf, sizeof buf)) return;
		for (word = strtok_r(buf, " ", &save); word; word = strtok_r(NULL, " ", &save)) {
			char next[320];
			snprintf(next, sizeof next, "%s%s%s", line, line[0] ? " " : "", word);
			if (line[0] && textWidth(hint, next) > 112) { text(hint, out, 260, y, line); y += 16; snprintf(line, sizeof line, "%.127s", word); }
			else snprintf(line, sizeof line, "%.127s", next);
		}
		if (line[0]) text(hint, out, 260, y, line);
		return;
	}
	{	/* the hint: the thing under the mouse (RES.000 504 + its number in the button table), else the screen's own */
		int id = -1;
		if (at == HALL_PREV) id = 504; else if (at == HALL_NEXT) id = 505; else if (at == HALL_ACCEPT) id = pick ? 525 : 506;
		else if (at == HALL_ADD) id = 507; else if (at == HALL_LOAD) id = 508; else if (at == HALL_SAVE) id = 509; else if (at == HALL_BACK) id = 524;
		if (at >= HALL_SLOT0) {
			char fmt[128]; int sl = at - HALL_SLOT0;
			id = !h->used[sl] ? 511 : pick && h->chosen[sl] ? 523 : 521;
			if (string(ui, (unsigned)id, fmt, sizeof fmt)) { snprintf(buf, sizeof buf, fmt, sl + 1); text(hint, out, BRIEF_HINT_X, BRIEF_HINT_Y, buf); }
			return;
		}
		if (id < 0 && pick) {                                /* choosing: how many more the mission takes (seen: 3, then 2 with one chosen) */
			char fmt[128]; int n = limit;
			for (k = 0; k < HALL_SLOTS; k++) n -= h->used[k] && h->chosen[k];
			if (string(ui, 526, fmt, sizeof fmt)) { snprintf(buf, sizeof buf, fmt, n > 0 ? n : 0); text(hint, out, BRIEF_HINT_X, BRIEF_HINT_Y, buf); }
			return;
		}
		if (id < 0) id = HALL_HINT_ADD;
		if (string(ui, (unsigned)id, buf, sizeof buf)) text(hint, out, BRIEF_HINT_X, BRIEF_HINT_Y, buf);
	}
}

/* The game's boxes (WW.EXE): 16 x 16 pieces of RES.001 197 + race around w x h inner pieces, the
 * C library's generator seeded with 0x8000 for each box: top 0, 1, w - 2 of 4-7, 2, 3; the first
 * inner row 8, w of 9/10/17/18, 11; then h - 2 rows of 12-15, w inner, 20-23; the last 16, w
 * inner, 19; the bottom 24, 25, w - 2 of 28-31, 26, 27. Checked against the game menu and its
 * question box. */
static void gameBox(World *w, Surface *out, int race, int x0, int y0, int bw, int bh)
{
	static const uint8_t inner[4] = { 9, 10, 17, 18 };
	const D3gr *t = worldSet(w, 0, BRIEF_TILES + (unsigned)race);
	Rect all = { 0, 0, out->w, out->h };
	uint32_t seed = 0x8000; int r, c, x, y = y0;
#define RND() (seed = seed * 0x41c64e6du + 0x3039u, (int)((seed >> 16) & 0x7fff))
#define PUT(fr, px, py) do { int f_ = (fr); if (t && f_ < t->count && t->frame[f_].pixels) gfxBlit(out, all, &t->frame[f_], (px) + t->frame[f_].x, (py) + t->frame[f_].y, 0); } while (0)
	PUT(0, x0, y); PUT(1, x0 + 16, y);
	for (c = 0; c < bw - 2; c++) PUT(RND() % 4 + 4, x0 + 32 + 16 * c, y);
	PUT(2, x0 + 32 + 16 * (bw - 2), y); PUT(3, x0 + 48 + 16 * (bw - 2), y);
	for (r = 0; r < bh; r++) {
		y += 16;
		if (r == 0) PUT(8, x0, y); else if (r == bh - 1) PUT(16, x0, y); else PUT(RND() % 4 + 12, x0, y);
		for (c = 0, x = x0 + 16; c < bw; c++, x += 16) PUT(inner[RND() % 4], x, y);
		if (r == 0) PUT(11, x, y); else if (r == bh - 1) PUT(19, x, y); else PUT(RND() % 4 + 20, x, y);
	}
	y += 16;
	PUT(24, x0, y); PUT(25, x0 + 16, y);
	for (c = 0; c < bw - 2; c++) PUT(RND() % 4 + 28, x0 + 32 + 16 * c, y);
	PUT(26, x0 + 32 + 16 * (bw - 2), y); PUT(27, x0 + 48 + 16 * (bw - 2), y);
#undef PUT
#undef RND
}

/* The game menu: a box at 144,100 of 18 x 12 inner pieces, the lines (RES.000) centred at x 304
 * from pen y 125, 20 apart, the one under the mouse in the next font (blue; seen with Tha'Roon's).
 * The question: a box at 240,200 of 9 x 4, its text centred at 328, pen y 220, Yes and No at
 * 270 and 356, pen y 250 (measured). */
static const short gmString[GM_LINES] = { 634, 616, 628, 629, 631, 632, 622, 635, 630 };
/* Ours: a tenth line, "Display Options" (the screen's size, full screen, the fog...), under the
 * original's Game Options; the box is one piece taller for it. The rows as shown: */
static const signed char gmRow[GM_LINES + 1] = { GM_SAVE, GM_LOAD, GM_SOUND, GM_OPTIONS, GM_DISPLAY, GM_RESTART, GM_GOAL, GM_MAINMENU, GM_RESUME, GM_QUIT };
#define GM_X0 144
#define GM_Y0 100
#define GM_CX 304
#define GM_Y  125
#define GM_DY 20
#define ASK_X0 240
#define ASK_Y0 200

int uiGameMenuAt(const Ui *ui, int ask, int x, int y)
{
	(void)ui;
	if (ask) {
		if (y >= ASK_Y0 + 46 && y < ASK_Y0 + 62) {
			if (x >= ASK_X0 + 22 && x < ASK_X0 + 60) return GM_YES;
			if (x >= ASK_X0 + 106 && x < ASK_X0 + 140) return GM_NO;
		}
		return -1;
	}
	if (x < GM_X0 + 16 || x >= GM_X0 + 16 * 19 || y < GM_Y - 4) return -1;
	y = (y - (GM_Y - 4)) / GM_DY;
	return y <= GM_LINES ? gmRow[y] : -1;
}

void uiGameMenuDraw(Ui *ui, World *w, Surface *out, int ask, int mx, int my)
{
	const D3gr *f = worldSet(w, 0, FONT + 4 * ui->race), *hi = worldSet(w, 0, FONT + 4 * ui->race + 1);
	int k, at = uiGameMenuAt(ui, 0, mx, my);
	char s[96];
	if (!f) return;
	if (!hi) hi = f;
	gameBox(w, out, ui->race, GM_X0, GM_Y0, 18, 13);
	for (k = 0; k <= GM_LINES; k++) {
		if (gmRow[k] == GM_DISPLAY) snprintf(s, sizeof s, "CHANGE DISPLAY OPTIONS");
		else if (!string(ui, (unsigned)gmString[gmRow[k]], s, sizeof s)) continue;
		text(!ask && gmRow[k] == at ? hi : f, out, GM_CX - (textWidth(f, s) + 1) / 2, GM_Y + GM_DY * k, s);
	}
	if (ask) {
		at = uiGameMenuAt(ui, ask, mx, my);
		gameBox(w, out, ui->race, ASK_X0, ASK_Y0, 9, 4);
		if (string(ui, (unsigned)ask, s, sizeof s)) text(f, out, ASK_X0 + 88 - (textWidth(f, s) + 1) / 2, ASK_Y0 + 20, s);
		if (string(ui, 1056, s, sizeof s)) text(at == GM_YES ? hi : f, out, ASK_X0 + 30, ASK_Y0 + 50, s);
		if (string(ui, 1057, s, sizeof s)) text(at == GM_NO ? hi : f, out, ASK_X0 + 116, ASK_Y0 + 50, s);
	}
}

/* "Did you select units?" (WW.EXE 0x46acd4, 0x46b464): the question box, the words from 260,220,
 * Yes at 270 and No at 356, pen y 250; Yes is x 265-297, No x 350-374, both y 250-270. */
int uiUnitsAskAt(int x, int y)
{
	if (y < 250 || y > 270) return -1;
	return x >= 265 && x <= 297 ? GM_YES : x >= 350 && x <= 374 ? GM_NO : -1;
}

void uiUnitsAskDraw(Ui *ui, World *w, Surface *out, int mx, int my)
{
	const D3gr *f = worldSet(w, 0, FONT + 4 * ui->race), *hi = worldSet(w, 0, FONT + 4 * ui->race + 1);
	int at = uiUnitsAskAt(mx, my);
	char s[96];
	if (!f) return;
	if (!hi) hi = f;
	gameBox(w, out, ui->race, ASK_X0, ASK_Y0, 9, 4);
	if (string(ui, 0, s, sizeof s)) text(f, out, 260, 220, s);
	if (string(ui, 1056, s, sizeof s)) text(at == GM_YES ? hi : f, out, 270, 250, s);
	if (string(ui, 1057, s, sizeof s)) text(at == GM_NO ? hi : f, out, 356, 250, s);
}

void uiOptionsOpen(Ui *ui, World *w, Options *o, const char *path, int sound)
{
	OptPanel *p = &ui->opt;
	int k;
	if (!ui->optKitOk && ui->menus.data) {
		uint32_t n; const uint8_t *d = resEntry(&ui->menus, 10 + (unsigned)ui->race, &n);
		ui->optKitOk = d && !d3grParse(&ui->optKit, d, n);
	}
	p->opt = o; p->path = path; p->x = 144;
	p->tiles = worldSet(w, 0, BRIEF_TILES + (unsigned)ui->race);
	p->kit = ui->optKitOk ? &ui->optKit : NULL;
	p->font = worldSet(w, 0, FONT + 4 * ui->race);
	for (k = 0; k < 7; k++) string(ui, optPanelLabel[k], p->label[k], sizeof p->label[k]);
	string(ui, 643, p->off, sizeof p->off); string(ui, 644, p->on, sizeof p->on);
	p->sound = sound;
	for (k = 0; k < 2; k++) string(ui, 641 + k, p->volume[k], sizeof p->volume[k]);
	for (k = 0; k < 10; k++) string(ui, 645 + k, p->track[k], sizeof p->track[k]);
	p->ntrack = 10;
	optPanelOpen(p);
}
