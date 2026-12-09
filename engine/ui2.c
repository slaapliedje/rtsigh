#include "ui2.h"
#include "ui.h"
#include <stdio.h>
#include <string.h>

/* RES.001 entries (the game's resource numbers 0x8001xxxx) and RES.000 strings. */
#define KIT        894u                /* + side: the play screen's 62 frames */
#define FONT       876u                /* the numbers and names */
#define FONT_FULL  877u                /* the same in another colour: a stock that is at its limit */
#define PORTRAIT   742u                /* + unit type: 50 x 50 */
#define BUILDING   697u                /* + building type */
#define EMBLEM     904u                /* + side: shown for another player's unit */
#define STR_UNIT     247               /* + unit type */
#define STR_SIDE     459               /* + side */
#define STR_BUILDING 613               /* + building type */

/* Frames of the kit (each has its own place): */
enum { F_TOP = 0, F_PANEL = 1, F_BOTTOM = 2, F_SUPPLIES = 3, F_INFLUENCE = 6, F_UNIT = 16, F_MANA = 17, F_BURNS = 18, F_EATS = 19,
       F_ARMOUR = 21, F_MAGIC = 22, F_ATTACK = 23, F_MODES = 24, F_SLOT = 32, F_FULL = 41, F_LEFT = 42 };

#define BAR_HEALTH 0x4d                /* palette colours of the two bars (0x466460, 0x466dd0) */
#define BAR_MANA   0x0f

int ui2Init(Ui2 *u, const char *dir, const Sim *s, int player)
{
	char path[1024]; int n[5] = { 0 }, i;
	memset(u, 0, sizeof *u);
	u->player = player;
	for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == player) n[simSide2(s->unit[i].type)]++;
	for (i = 0; i < s->world->nThing; i++) if (s->world->thing[i].kind == THING_BUILDING && s->world->thing[i].owner == player) n[simBuildingSide2(s->world->thing[i].type)]++;
	u->side = 1;                                        /* the side most of the player's units and buildings are of */
	for (i = 2; i <= 4; i++) if (n[i] > n[u->side]) u->side = i;
	snprintf(path, sizeof path, "%s/DATA/RES.000", dir);
	u->textOk = !resOpen(&u->text, path);
	return 0;
}

void ui2Free(Ui2 *u) { if (u->textOk) resClose(&u->text); u->textOk = 0; }

static const D3grFrame *frameOf(World *w, unsigned set, int f)
{
	const D3gr *g = worldSet(w, 0, set);
	return g && f >= 0 && f < g->count && g->frame[f].pixels ? &g->frame[f] : NULL;
}

static void kit(const Ui2 *u, World *w, Surface *out, Rect clip, int f, int dx, int dy)   /* a frame of the kit at its own place, moved by dx, dy */
{
	const D3grFrame *fr = frameOf(w, KIT + (unsigned)u->side, f);
	if (fr) gfxBlit(out, clip, fr, fr->x + dx, fr->y + dy, 0);
}

static void picture(World *w, Surface *out, unsigned set, int x, int y)
{
	const D3grFrame *fr = frameOf(w, set, 0);
	if (fr) gfxBlit(out, (Rect){ 0, 0, out->w, out->h }, fr, x + fr->x, y + fr->y, 0);
}

static void boxed(World *w, Surface *out, unsigned font, int x, int y, int width, const char *str)   /* in the middle of a box width wide (0x44c6d0) */
{
	const D3gr *g = worldSet(w, 0, font);
	if (g) uiGlyphs(g, out, x + ((width - uiGlyphsWidth(g, str)) >> 1), y, str);
}

static void number(World *w, Surface *out, unsigned font, int x, int y, int width, long v)
{
	char b[24];
	snprintf(b, sizeof b, "%ld", v);
	boxed(w, out, font, x, y, width, b);
}

static const char *name(const Ui2 *u, unsigned index, char *buf, size_t len)
{
	uint32_t size; const uint8_t *e = u->textOk ? resEntry(&u->text, index, &size) : NULL;
	size_t n = 0;
	if (e) while (n < size && n + 1 < len && e[n]) { buf[n] = (char)e[n]; n++; }
	buf[n] = 0;
	return buf;
}

static int bar48(long now, long full)                     /* 0x40dad0: a bar's length out of 48 */
{
	if (now <= 0 || full <= 0) return 0;
	if (now <= full) return (int)((now * 48 + (full >> 1)) / full);
	return full > 47 ? 48 : (int)full;
}

/* The attack number (0x426220): for the close attack and the far one, half the sum of the lowest
 * and highest roll times the number of rolls; the mean of the two where a type has both, half
 * of the one it has otherwise. The game then adds what a unit's state and its player's songs
 * give (0x4260d0), which are not in the engine yet. */
static int attack(const UnitStats *st)
{
	int a = (st->meleeMin + st->melee) * st->shotsClose, b = (st->rangedMin + st->ranged) * st->shotsFar;   /* twice the game's two numbers */
	return (a > 1 && b > 1 ? a + b : a > 1 ? a : b) / 4;
}

static int leaderOf(const Sim *s, int player)
{
	int i;
	for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == player && s->unit[i].state == UNIT_ALIVE && simRank(s->unit[i].type) == 1) return i;
	return -1;
}

static void unitPanel(const Ui2 *u, World *w, const Sim *s, const Unit *v, Surface *out)
{
	Rect all = { 0, 0, out->w, out->h };
	const UnitStats *st = &s->stats[v->type];
	char buf[80]; int own = v->owner == u->player, side = simSide2(v->type), len, k;
	kit(u, w, out, all, F_UNIT, 0, 0);
	if (own || v->owner < 1 || v->owner > 4 || !side) {
		boxed(w, out, FONT, 506, 101, 115, name(u, STR_UNIT + v->type, buf, sizeof buf));
		picture(w, out, PORTRAIT + v->type, 539, 120);
	} else {                                            /* another player's: only whose it is */
		boxed(w, out, FONT, 506, 101, 115, name(u, STR_SIDE + (unsigned)side, buf, sizeof buf));
		picture(w, out, EMBLEM + (unsigned)side, 539, 120);
	}
	len = bar48(v->hp, st->hp);
	gfxFill(out, (Rect){ 540, 176, 540 + (len < 1 ? 1 : len), 180 }, BAR_HEALTH);
	if (own && st->mana) {
		kit(u, w, out, all, F_MANA, 0, 0);
		if ((len = bar48(v->mana, st->mana)) > 0) gfxFill(out, (Rect){ 540, 187, 540 + len, 191 }, BAR_MANA);
	}
	kit(u, w, out, all, F_BURNS, 0, 0); kit(u, w, out, all, F_EATS, 0, 0);
	number(w, out, FONT, 507, 125, 23, st->burns);
	number(w, out, FONT, 507, 161, 23, st->eats);
	kit(u, w, out, all, F_ARMOUR, 0, 0); number(w, out, FONT, 517, 202, 23, st->armour);
	if (simSkill2(s, v, 7) > 0) { kit(u, w, out, all, F_MAGIC, 0, 0); number(w, out, FONT, 552, 203, 26, simSkill2(s, v, 7)); }
	kit(u, w, out, all, F_ATTACK, 0, 0); number(w, out, FONT, 588, 203, 24, attack(st));
	if (!own) return;
	for (k = 0; k < st->carry && k < 3; k++) kit(u, w, out, all, F_SLOT, 46 * k, 0);   /* what it carries: the slots */
	for (k = 0; k < 4; k++) kit(u, w, out, all, F_MODES + 2 * k, 0, 0);   /* the four ways to behave: drawn, not yet working */
}

static void buildingPanel(const Ui2 *u, World *w, const Sim *s, int thing, Surface *out)
{
	const Thing *t = &w->thing[thing];
	char buf[80]; int len;
	kit(u, w, out, (Rect){ 0, 0, out->w, out->h }, F_UNIT, 0, 0);
	boxed(w, out, FONT, 509, 101, 115, name(u, STR_BUILDING + t->type, buf, sizeof buf));
	picture(w, out, BUILDING + t->type, 539, 120);
	len = t->type < SIM_BUILDING_TYPES ? bar48(s->bhp[thing], s->bstats[t->type].hp) : 0;
	gfxFill(out, (Rect){ 540, 176, 540 + (len < 1 ? 1 : len), 180 }, BAR_HEALTH);
}

void ui2Draw(Ui2 *u, World *w, const Sim *s, int sel, int selB, Surface *out)
{
	Rect all = { 0, 0, out->w, out->h };
	int p = u->player, lead = leaderOf(s, p), len;
	char buf[80];
	kit(u, w, out, all, F_TOP, 0, 0);
	if (s->food) kit(u, w, out, all, F_SUPPLIES, 0, 0);
	kit(u, w, out, all, F_LEFT, 0, 0);
	kit(u, w, out, all, F_PANEL, 0, 0);
	kit(u, w, out, all, F_BOTTOM, 0, 0);
	if (lead >= 0) {                                    /* the leader: picture, name, health */
		const Unit *v = &s->unit[lead];
		picture(w, out, PORTRAIT + v->type, 539, 27);
		boxed(w, out, FONT, 506, 7, 108, name(u, STR_UNIT + v->type, buf, sizeof buf));
		len = bar48(v->hp, s->stats[v->type].hp);
		gfxFill(out, (Rect){ 540, 83, 540 + (len < 1 ? 1 : len), 87 }, BAR_HEALTH);
	}
	{                                                   /* influence: a marker that rises 41 pixels to 5000, a ring when it is there */
		long inf = s->influence[p] > 5000 ? 5000 : s->influence[p] < 0 ? 0 : s->influence[p];
		kit(u, w, out, all, F_INFLUENCE, 0, -(int)(inf * 41 / 5000));
		if (inf == 5000) kit(u, w, out, all, F_FULL, 0, 0);
	}
	number(w, out, FONT, 37, 7, 98, s->resources[p]);
	number(w, out, s->butanium[p] < simButaniumLimit2(s, p) ? FONT : FONT_FULL, 208, 7, 98, s->butanium[p]);
	if (s->food) number(w, out, s->supplies[p] < simSuppliesLimit2(s, p) ? FONT : FONT_FULL, 379, 7, 98, s->supplies[p]);
	if (sel >= 0 && sel < s->nUnit && s->unit[sel].state == UNIT_ALIVE) unitPanel(u, w, s, &s->unit[sel], out);
	else if (selB >= 0 && selB < w->nThing && w->thing[selB].kind == THING_BUILDING) buildingPanel(u, w, s, selB, out);
}

void ui2Line(Ui2 *u, World *w, Surface *out, const char *text)
{
	const D3gr *g = worldSet(w, 0, FONT);
	(void)u;
	if (g && text) uiGlyphs(g, out, 13, 465, text);        /* 0x466d20 */
}
