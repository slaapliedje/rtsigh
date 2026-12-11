#include "ui2.h"
#include "ui.h"
#include "ww2exe.h"
#include "hall.h"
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
#define ITEMS      846u                /* the things to carry: frame = kind */
#define COMMANDS   696u                /* a unit's commands: frame n, n + 28 the one pointed at */
#define TO_LAY     689u                /* what a builder lays on the ground: frame = LAY2_ */
#define STR_TO_LAY   3                 /* + LAY2_ (the road has two strings, 2 and 3, by side) */
#define TO_BUILD   690u                /* a builder's list: frame = the place in the list */
#define TO_DO      693u                /* a building's list; frame 112 the cross over what cannot be had now */
#define CROSS      112
#define STR_COMMAND  102               /* + command */
#define STR_STANCE   193               /* + stance */
#define STR_ITEM     218               /* + kind of thing (ITEM2_) */
#define STR_TO_BUILD 130               /* + place in the build list */
#define STR_TO_DO    43                /* + frame of TO_DO */
#define STR_NO_INFLUENCE 954           /* the four "not now" and the busy building (0x471f00) */
#define STR_NO_RESOURCES 955
#define STR_NO_SUPPLIES  956
#define STR_NO_BUTANIUM  957
#define STR_BUSY         958
#define BOX_KIT    75u                 /* RES.005: a box's pieces, 16 x 16 */
#define OPT_KIT    11u                 /* RES.004: the options panels' kit */
#define FONT_HI    877u                /* the line pointed at */
#define STR_MENU     0x31d             /* + the game's button number */
#define STR_ASK      1025              /* Return To Main Menu?, Quit Game?, Restart Scenario? */
#define STR_VOLUME   0x35b             /* SFX VOLUME, MUSIC VOLUME, OFF, ON, then the nine tracks */
#define STR_OPTIONS  0x369             /* Game Speed ... Show Health Bars */
#define STR_TIPS     0x41d
#define STR_BRIEF    1200              /* + level: the mission's words */
#define STR_START    2019              /* "Start Game?", and its two answers */
#define STR_YES      1028
#define STR_NO       1029

/* Frames of the kit (each has its own place): */
enum { F_TOP = 0, F_PANEL = 1, F_BOTTOM = 2, F_SUPPLIES = 3, F_INFLUENCE = 6, F_UNIT = 16, F_MANA = 17, F_BURNS = 18, F_EATS = 19,
       F_ARMOUR = 21, F_MAGIC = 22, F_ATTACK = 23, F_MODES = 24, F_SLOT = 32, F_FULL = 41, F_LEFT = 42, F_PLATE = 61 };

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
	snprintf(path, sizeof path, "%s/DATA/RES.005", dir);
	if (!resOpen(&u->art, path)) {
		uint32_t sz; const uint8_t *e = resEntry(&u->art, BOX_KIT, &sz);
		u->boxOk = e && sz >= 4 && !memcmp(e, "D3GR", 4) && !d3grParse(&u->boxKit, e, sz) && u->boxKit.count >= 32;
		if (!u->boxOk) resClose(&u->art);
	}
	snprintf(path, sizeof path, "%s/DATA/RES.004", dir);
	if (!resOpen(&u->menus, path)) {
		uint32_t sz; const uint8_t *e = resEntry(&u->menus, OPT_KIT, &sz);
		u->optOk = e && sz >= 4 && !memcmp(e, "D3GR", 4) && !d3grParse(&u->optKit, e, sz) && u->optKit.count >= 14;
		if (!u->optOk) resClose(&u->menus);
	}
	u->build = -1; u->spells = -1;
	u->listOk = !ww2ExeFind(dir, path, sizeof path) && !ww2ExeBuildList(path, u->list);
	return 0;
}

void ui2Free(Ui2 *u)
{
	if (u->textOk) resClose(&u->text);
	if (u->boxOk) { d3grFree(&u->boxKit); resClose(&u->art); }
	if (u->endOk) d3grFree(&u->endPic);
	if (u->optOk) { d3grFree(&u->optKit); resClose(&u->menus); }
	u->textOk = u->boxOk = u->optOk = u->endOk = 0;
}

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

const char *ui2Text(const Ui2 *u, unsigned index, char *buf, size_t len)
{
	size_t i, n = 0;
	name(u, index, buf, len);
	for (i = 0; buf[i]; i++) if (buf[i] != '<' && buf[i] != '>') buf[n++] = buf[i];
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
	return simLeader2(s, player);
}

static void unitPanel(Ui2 *u, World *w, const Sim *s, const Unit *v, Surface *out)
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
	number(w, out, FONT, 507, 161, 23, simEats2(s, v));
	kit(u, w, out, all, F_ARMOUR, 0, 0); number(w, out, FONT, 517, 202, 23, simArmour2(s, v));
	if (simSkill2(s, v, 7) > 0) { kit(u, w, out, all, F_MAGIC, 0, 0); number(w, out, FONT, 552, 203, 26, simSkill2(s, v, 7)); }
	kit(u, w, out, all, F_ATTACK, 0, 0); number(w, out, FONT, 588, 203, 24, attack(st));
	if (!own) return;
	u->shown = (int)(v - s->unit);
	for (k = 0; k < st->carry && k < 3; k++) {            /* what it carries: the slots, a thing's picture in each (its place in the slot is ours) */
		const D3grFrame *sl = frameOf(w, KIT + (unsigned)u->side, F_SLOT), *it;
		int kind = v->item[k] ? simItemKind2(s, v->item[k] - 1) : -1;
		kit(u, w, out, all, F_SLOT, 46 * k, 0);
		if (sl && kind >= 0 && (it = frameOf(w, ITEMS, kind))) gfxBlit(out, all, it, sl->x + 46 * k + ((int)sl->w - (int)it->w) / 2, sl->y + ((int)sl->h - (int)it->h) / 2, 0);
		if (sl && kind >= 0 && u->nButton < UI2_BUTTONS) {   /* a click on it uses it (0x4712f0); the 28 x 28 in the slot's middle, ours */
			Ui2Button *b = &u->button[u->nButton++];
			b->kind = U2B_ITEM; b->value = (int16_t)k; b->no = 0; b->hint = (int16_t)(STR_ITEM + kind); b->icon = 0;
			b->x = (int16_t)(sl->x + 46 * k + ((int)sl->w - 28) / 2); b->y = (int16_t)(sl->y + ((int)sl->h - 28) / 2);
		}
	}
	for (k = 0; k < 4; k++) {                              /* the four stances (0x466dd0): aggressive, defensive, reactive, evasive, 30 apart from 505,223 */
		kit(u, w, out, all, F_MODES + 2 * k, 0, 0);
		if (u->nButton < UI2_BUTTONS) {
			Ui2Button *b = &u->button[u->nButton++];
			b->kind = U2B_STANCE; b->value = (int16_t)k; b->no = 0; b->hint = (int16_t)(STR_STANCE + k); b->icon = 0; b->x = (int16_t)(505 + 30 * k); b->y = 223;
		}
	}
	{                                                     /* a frame two thick round the one it has, its colour going 8..15 and back */
		int c = (int)(s->tick / 2 % 14), x0 = 505 + 30 * (v->stance & 3);
		uint8_t col = (uint8_t)(8 + (c < 7 ? c : 14 - c));
		gfxRect(out, all, x0, 223, x0 + 27, 250, col); gfxRect(out, all, x0 + 1, 224, x0 + 26, 249, col);
	}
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

/* What the game's "may it" answers come to here: 0 offered, a string it is crossed out with
 * (the player cannot pay, or the building is busy), -1 not shown at all. */
static int why(int r)
{
	return r == 0 ? 0 : r == SIM_NEED_RESOURCES ? STR_NO_RESOURCES : r == SIM_NEED_INFLUENCE ? STR_NO_INFLUENCE :
	       r == SIM_NEED_SUPPLIES ? STR_NO_SUPPLIES : r == SIM_NEED_BUTANIUM ? STR_NO_BUTANIUM : r == SIM_CANNOT ? STR_BUSY : -1;
}

static int button(Ui2 *u, World *w, Surface *out, int kind, int value, int no, unsigned set, int icon, int hint, int x, int y)
{
	Rect all = { 0, 0, out->w, out->h };
	const D3grFrame *fr;
	Ui2Button *b;
	if (no < 0 || u->nButton >= UI2_BUTTONS) return 0;
	b = &u->button[u->nButton++];
	b->kind = (uint8_t)kind; b->value = (int16_t)value; b->no = (int16_t)no; b->hint = (int16_t)hint; b->icon = (int16_t)icon;
	b->x = (int16_t)x; b->y = (int16_t)y;
	kit(u, w, out, all, F_PLATE, x, y);
	if ((fr = frameOf(w, set, icon))) gfxBlit(out, all, fr, x + 2, y + 2, 0);
	if (no && (fr = frameOf(w, TO_DO, CROSS))) gfxBlit(out, all, fr, x + 2, y + 2, 0);
	return 1;
}

/* A builder's list (0x469d90 and the three after it): four to a row from 505,96, 30 across and
 * 32 down, the buildings of its side in the list's order. What it has not the skill or the
 * buildings for is left out; what the player cannot pay for is crossed. The side's machines
 * follow in the same list (a number from 45 up is 45 + a unit type), then what it lays on the
 * ground, the game's nine. */
static void buildList(Ui2 *u, World *w, const Sim *s, int unit, Surface *out)
{
	static const uint8_t from[6] = { 0, 0, 11, 23, 36, 52 };
	const Unit *v = &s->unit[unit];
	int side = simSide2(v->type), k, n = 0;
	if (!u->listOk || side < 1 || side > 4) return;
	for (k = from[side]; k < from[side + 1]; k++) {
		int type = u->list[k], no;
		if (type >= WW2_LIST_UNITS) {                       /* 0x490fc0 hands these to 0x426d50 */
			int r = simMayMake2(s, unit, type - WW2_LIST_UNITS);
			if (r == SIM_CANNOT || (no = why(r)) < 0) continue;
			n += button(u, w, out, U2B_MAKE, type - WW2_LIST_UNITS, no, TO_BUILD, k, STR_TO_BUILD + k, 505 + 30 * (n % 4), 96 + 32 * (n / 4));
			continue;
		}
		if (type >= SIM_BUILDING_TYPES) continue;
		if ((no = why(simMayBuild(s, unit, type))) < 0) continue;
		n += button(u, w, out, U2B_BUILD, type, no, TO_BUILD, k, STR_TO_BUILD + k, 505 + 30 * (n % 4), 96 + 32 * (n / 4));
	}
	for (k = LAY2_ROAD; k <= LAY2_BOMB; k++) {              /* 0x466d60 list 2, 0x454260 */
		int no = why(simMayLay2(s, unit, k));
		if (no < 0 || no == STR_BUSY) continue;
		n += button(u, w, out, U2B_LAY, k, no, TO_LAY, k, k == LAY2_ROAD && side <= 2 ? STR_TO_LAY - 1 : STR_TO_LAY + k, 505 + 30 * (n % 4), 96 + 32 * (n / 4));   /* sides 1 and 2 lay the Yavaunian road (string 2) */
	}
}

/* A caster's list (0x46a820): the spells of its kind up to its level, four to a row from 505,96
 * like the build list, pictures RES.001 entry 692 by the spell's number, names RES.000 string
 * 12 + it. One it has not the mana for is crossed, and so is one the engine does not do. */
#define SPELL_ART  692u
#define STR_SPELL  12
static void spellList(Ui2 *u, World *w, const Sim *s, int unit, Surface *out)
{
	uint8_t list[SIM_SPELLS2];
	int n = simSpells2(s, &s->unit[unit], list), k, shown = 0;
	for (k = 0; k < n; k++) {
		int r = simMayCast2(s, unit, list[k]);
		shown += button(u, w, out, U2B_SPELL, list[k], r == 0 ? 0 : r == SIM_NEED_MANA ? 1004 : r == SIM_SPELL_NOT ? UI2_NOT_YET : 1051,
		                SPELL_ART, list[k], STR_SPELL + list[k], 505 + 30 * (shown % 4), 96 + 32 * (shown / 4));
	}
}

/* A building's list (0x468410): its researches down the left from 506,119, 28 apart; what it
 * trains in the middle from 550,188; on the right extended training at the town centres, and at
 * 594,287 making it the greater building. The game's grants (cybernetics, an animal's or a
 * vehicle's) and the spell levels are not in the engine. */
static void buildingList(Ui2 *u, World *w, const Sim *s, int thing, Surface *out)
{
	static const uint8_t trained[][2] = { { 18, 0 }, { 20, 1 }, { 22, 2 }, { 30, 3 }, { 37, 4 }, { 39, 6 }, { 41, 5 }, { 47, 7 }, { 48, 8 },
		{ 54, 13 }, { 56, 12 }, { 61, 11 }, { 62, 10 }, { 63, 14 }, { 65, 9 }, { 72, 17 }, { 74, 16 }, { 76, 15 } };   /* 0x47b090: a type's picture */
	static const uint8_t centre[] = { 1, 2, 11, 12, 22, 23, 32, 33 };
	const Thing *t = &w->thing[thing];
	const BuildingStats *b;
	int p = u->player, k, n, j;
	if (t->owner != p || t->type >= SIM_BUILDING_TYPES || simSiteAt(s, p, t->x / WORLD_SQ, t->y / WORLD_SQ) >= 0) return;
	b = &s->bstats[t->type];
	for (k = n = 0; k < SIM_RESEARCH2; k++) {
		if (!(b->offers >> k & 1) || (s->discovered[p] >> k & 1)) continue;
		n += button(u, w, out, U2B_RESEARCH, k, why(simMayResearch2(s, p, thing, k)), TO_DO, 18 + k, STR_TO_DO + 18 + k, 506, 119 + 28 * n);
	}
	for (k = SIM_RESEARCH2; k < SIM_RESEARCH2_ALL; k++) {   /* the next spell level: its picture and name are the level's (frame 38 + it) */
		int lvl = simSpellResearch2(s, p, k);
		if (!(b->offers >> k & 1) || !lvl) continue;
		n += button(u, w, out, U2B_RESEARCH, k, why(simMayResearch2(s, p, thing, k)), TO_DO, 38 + lvl, STR_TO_DO + 38 + lvl, 506, 119 + 28 * n);
	}
	for (k = n = 0; k < 3; k++) {
		int to = b->trains[k], no;
		if (!to || simMayTrain2(s, p, to)) continue;
		for (j = 0; j < (int)(sizeof trained / sizeof *trained) && trained[j][0] != to; j++) ;
		if (j == (int)(sizeof trained / sizeof *trained)) continue;
		no = s->resources[p] < s->stats[to].price ? STR_NO_RESOURCES : s->butanium[p] < s->stats[to].priceButanium ? STR_NO_BUTANIUM :
		     s->food && s->supplies[p] < s->stats[to].priceSupplies ? STR_NO_SUPPLIES : 0;
		n += button(u, w, out, U2B_TRAIN, to, no, TO_DO, trained[j][1], STR_TO_DO + trained[j][1], 550, 188 + 28 * n);
	}
	for (k = 0; k < (int)sizeof centre; k++)
		if (centre[k] == t->type) button(u, w, out, U2B_EXTEND, 0, s->resources[p] < 500 ? STR_NO_RESOURCES : 0, TO_DO, 45, STR_TO_DO + 45, 594, 119);
	if (b->greater) {
		int r = simMayGreater2(s, p, thing);
		button(u, w, out, U2B_GREATER, b->greater, r == SIM_CANNOT ? -1 : why(r), TO_DO, 55, STR_TO_DO + 55, 594, 287);
	}
}

const Ui2Button *ui2ButtonAt(const Ui2 *u, int x, int y)
{
	int k;
	for (k = 0; k < u->nButton; k++)
		if (x >= u->button[k].x && x < u->button[k].x + 28 && y >= u->button[k].y && y < u->button[k].y + 28) return &u->button[k];
	return NULL;
}

/* What a unit of the player's is offered (0x487e60), as far as the engine has the orders: Move
 * and Group move for what moves, Attack for what has an attack, Stop while it has something to
 * do, Build with a building or construction skill above nothing, Harvest for whoever has one of
 * those two skills at all and for the Workbot, Persuade (hiring) with that skill, Store with
 * resources or a thing a store takes, Drop with a thing in hand. */
unsigned ui2Commands(const Sim *s, int unit, int player)
{
	const Unit *v; const UnitStats *st; unsigned m = 0;
	if (unit < 0 || unit >= s->nUnit) return 0;
	v = &s->unit[unit]; st = &s->stats[v->type];
	if (v->state != UNIT_ALIVE || simBurrowed2(s, unit)) return 0;   /* nothing for a Burrower going under, under or coming up (0x487e60) */
	if (v->note) m |= 1u << U2_TALK;                        /* it has something to say, whoever's it is (0x487e60, bit 25) */
	if (v->sells) m |= 1u << U2_PURCHASE;                   /* a trader, whoever's it is (bit 26) */
	if (simCanHireDirect2(s, player, unit)) m |= 1u << U2_HIRE;   /* nobody's, and it may join (bit 12) */
	if (v->owner != player) return m;
	if (simCanUnmorph2(s, unit)) return m | 1u << U2_UNMORPH;   /* a tree: only turning back (0x487e60, bit 24) */
	if (simCanExplore2(s, unit)) {                          /* with Move (0x487e60): Explore, and Waypoint when the selection may have way points (0x472c80) */
		m |= 1u << U2_EXPLORE;
		if (v->selected && !simWayCheck(s, player)) m |= 1u << U2_WAYPOINT;
	}
	if (simCanBerserk2(s, unit)) m |= 1u << U2_BERSERK;     /* bit 27: the Raging Spirit, once */
	if (st->speed && !simGrounded2(s, unit) && v->type != 28 && v->type != 29) m |= 1u << U2_MOVE | 1u << U2_GROUP;   /* not one that only flies while it is down, nor the two drones (0x487e60) */
	if (simCanFly2(s, unit)) m |= 1u << U2_FLY;             /* bit 7: a flier on the ground */
	else if (simCanLand2(s, unit)) m |= 1u << U2_LAND;      /* bit 8: in the air over a square it can stand on */
	if (simCanBurrow2(s, unit)) m |= 1u << U2_BURROW;       /* bit 9: the Burrower */
	if (simCanUnload2(s, unit)) m |= 1u << U2_UNLOAD;       /* bit 19: a vehicle with somebody in it, the mounted Cavalier */
	if (simCanPacify2(s, unit)) m |= 1u << U2_PACIFY;       /* bit 21: Animal handling above 1 */
	if (simCanTame2(s, unit)) m |= 1u << U2_TAME;           /* bit 16: above 2, and room for another tamed animal */
	if (simCanMount2(s, unit)) m |= 1u << U2_MOUNT;         /* bit 20: the Cavalier */
	if (st->kind != 13) m |= 1u << U2_ATTACK;
	if (v->job != JOB_NONE || v->npath || v->target) m |= 1u << U2_STOP;
	if (simSkill2(s, v, 2) > 0 || simSkill2(s, v, 3) > 0) m |= 1u << U2_BUILD;
	if (simSkill2(s, v, 2) >= 0 || simSkill2(s, v, 3) >= 0 || v->type == 83) m |= 1u << U2_HARVEST;
	if (simHirePrice2(s, unit) >= 0) m |= 1u << U2_PERSUADE;
	if (simRepairs2(s, unit)) m |= 1u << U2_REPAIR;         /* a type with a builder's skill (bit 13) */
	if (simCanTake2(s, unit)) m |= 1u << U2_TAKE;           /* inside a store (bit 14) */
	if (simCanBuyInfluence2(s, unit)) m |= 1u << U2_INFLUENCE;   /* the leader (bit 18) */
	if (v->mana > 0 && simSpellLevel2(s, v) > 0 && !(v->fx2 & FX2_SOOTHED)) m |= 1u << U2_CAST;   /* 0x487e60, bit 11 */
	if (v->loads || simCashable(s, v)) m |= 1u << U2_STORE;  /* it carries something a store takes */
	if (v->item[0] || v->item[1] || v->item[2] || v->item[3]) m |= 1u << U2_DROP;   /* a thing in hand (loads of resources are not things here) */
	return m;
}

/* The bar is a row of 24 x 24 pictures on the unit's row: from the square to its right where
 * the unit is in the view's left twelve columns, else from the square to its left and leftwards.
 * Several selected: what all of them may do, without Build; Stop if any is doing something. */
void ui2BarOpen(Ui2 *u, const Sim *s, int unit, Rect view, int viewX, int viewY)
{
	const Unit *v = &s->unit[unit];
	unsigned m = ui2Commands(s, unit, u->player), stop = 0; int i, many = 0, kinds = 0, col = (v->sx * WORLD_SQ - viewX) / WORLD_SQ;
	for (i = 0; i < s->nUnit; i++) {
		unsigned o;
		if (!s->unit[i].selected || i == unit || !(o = ui2Commands(s, i, u->player))) continue;
		many = 1; stop |= o & 1u << U2_STOP; m = (m & o) | (m & 1u << U2_STOP);
		if (s->stats[s->unit[i].type].side5 != s->stats[v->type].side5) kinds = 1;
	}
	if (many) m &= ~(1u << U2_BUILD | 1u << U2_MOUNT | (kinds ? 1u << U2_CAST : 0));   /* casters of one kind cast together (0x48c740): the list is the clicked one's, and the others that know a spell join it */
	m |= stop;
	u->bar.n = 0;
	for (i = 0; i < U2_COMMANDS; i++) if (m >> i & 1) u->bar.cmd[u->bar.n++] = (uint8_t)i;
	u->bar.open = u->bar.n > 0; u->bar.unit = unit;
	u->bar.step = col < 12 ? 1 : -1;
	u->bar.x = view.x0 + (v->sx + u->bar.step) * WORLD_SQ - viewX;
	u->bar.y = view.y0 + v->sy * WORLD_SQ - viewY - 1;
}

int ui2BarAt(const Ui2 *u, int x, int y)
{
	int k;
	if (!u->bar.open || y < u->bar.y || y >= u->bar.y + 24) return -1;
	for (k = 0; k < u->bar.n; k++) {
		int x0 = u->bar.x + u->bar.step * 24 * k;
		if (x >= x0 && x < x0 + 24) return u->bar.cmd[k];
	}
	return -1;
}

void ui2DrawBar(const Ui2 *u, World *w, Surface *out, Rect clip, int mx, int my)
{
	int k, hot = ui2BarAt(u, mx, my);
	if (!u->bar.open) return;
	for (k = 0; k < u->bar.n; k++) {
		const D3grFrame *fr = frameOf(w, COMMANDS, u->bar.cmd[k] + (u->bar.cmd[k] == hot ? U2_COMMANDS : 0));
		if (fr) gfxBlit(out, clip, fr, u->bar.x + u->bar.step * 24 * k, u->bar.y, 0);
	}
}

int ui2CommandKey(const Ui2 *u, const Sim *s, int unit, char key)
{
	unsigned m = ui2Commands(s, unit, u->player); int k;
	char buf[80], *p;
	for (k = 0; k < U2_COMMANDS; k++) {
		if (!(m >> k & 1)) continue;
		name(u, STR_COMMAND + (unsigned)k, buf, sizeof buf);
		if ((p = strchr(buf, '<')) && p[1] && p[2] == '>' && (p[1] | 0x20) == key) return k;
	}
	return -1;
}

int ui2Hover(const Ui2 *u, int mx, int my)
{
	const Ui2Button *b;
	int c = ui2BarAt(u, mx, my);
	if (c >= 0) return STR_COMMAND + c;
	if ((b = ui2ButtonAt(u, mx, my))) return b->hint;
	return -1;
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
	u->nButton = 0; u->shown = -1;
	if (u->build >= 0 && (u->build != sel || s->unit[sel].state != UNIT_ALIVE || s->unit[sel].owner != p)) u->build = -1;   /* its builder is no longer the one selected */
	if (u->spells >= 0 && (u->spells != sel || s->unit[sel].state != UNIT_ALIVE || s->unit[sel].owner != p || simSpellLevel2(s, &s->unit[sel]) < 1)) u->spells = -1;
	if (u->bar.open && (u->bar.unit >= s->nUnit || !s->unit[u->bar.unit].selected || s->unit[u->bar.unit].state != UNIT_ALIVE)) u->bar.open = 0;
	if (u->build >= 0) buildList(u, w, s, u->build, out);    /* in place of the unit's plate (0x469340) */
	else if (u->spells >= 0) spellList(u, w, s, u->spells, out);
	else if (sel >= 0 && sel < s->nUnit && s->unit[sel].state == UNIT_ALIVE) unitPanel(u, w, s, &s->unit[sel], out);
	else if (selB >= 0 && selB < w->nThing && w->thing[selB].kind == THING_BUILDING) { buildingPanel(u, w, s, selB, out); buildingList(u, w, s, selB, out); }
}

/* Words broken into lines of at most `width` pixels, 12 apart, as the game breaks them
 * (0x44c780): at the last space that still fits, and at every byte 1 (two of them leave a line
 * empty). out NULL: only counted. A word wider than a line gets a line to itself, which is ours:
 * the game's code has no such word and would go wrong on one. */
static int wrapped(const D3gr *font, Surface *out, int x, int y, int width, const char *text)
{
	char word[160]; int lines = 0, space;
	if (!text) return 0;
	space = uiGlyphsWidth(font, " ");
	while (*text) {
		const char *p = text, *end; int w = 0, lead = 0;
		for (;;) {
			const char *e = p; int n;
			while (*e && *e != ' ' && *e != 1) e++;
			n = (int)(e - p); if (n > (int)sizeof word - 1) n = (int)sizeof word - 1;
			memcpy(word, p, (size_t)n); word[n] = 0;
			if (w + lead + uiGlyphsWidth(font, word) > width && p > text) { end = p - 1; break; }
			w += lead + uiGlyphsWidth(font, word);
			if (*e != ' ') { end = e; break; }
			p = e + 1; lead = space;
		}
		if (out && end > text) {
			char line[200]; int n = (int)(end - text);
			if (n > (int)sizeof line - 1) n = (int)sizeof line - 1;
			memcpy(line, text, (size_t)n); line[n] = 0;
			uiGlyphs(font, out, x, y + 12 * lines, line);
		}
		lines++;
		if (!*end) break;
		text = end + 1;
		if (*end == ' ') while (*text == ' ') text++;
	}
	return lines;
}

/* A box as the game builds it (0x419b50): cols + 2 pieces wide and rows + 2 high, from x, y. Of
 * the kit's 32 pieces 0-3 and 4-7 are the top's ends and middles, 8 and 11 the sides of the first
 * row, 12-15 and 20-23 those of the rows between, 16 and 19 those of the last row, 24-27 and
 * 28-31 the bottom's ends and middles, and 9, 10, 17, 18 the inside. Without the kit: a plain one. */
static void box(const Ui2 *u, Surface *out, int x, int y, int rows, int cols)
{
	static const uint8_t inside[4] = { 9, 10, 17, 18 };
	Rect all = { 0, 0, out->w, out->h };
	int r, c;
	if (rows < 1) rows = 1;
	if (cols < 1) cols = 1;
	if (!u->boxOk) {
		int x1 = x + (cols + 2) * 16, y1 = y + (rows + 2) * 16;
		gfxFillClip(out, all, (Rect){ x, y, x1, y1 }, 0);
		gfxRect(out, all, x, y, x1 - 1, y1 - 1, 15); gfxRect(out, all, x + 2, y + 2, x1 - 3, y1 - 3, 8);
		return;
	}
#define ANY(c, r) ((int)((((unsigned)(c) * 7u + (unsigned)(r) * 13u) ^ ((unsigned)(c) * (unsigned)(r))) & 3u))   /* the game: one of four by chance */
#define PIECE(f, c, r) do { const D3grFrame *fr = &u->boxKit.frame[f]; if (fr->pixels) gfxBlit(out, all, fr, x + (c) * 16 + fr->x, y + (r) * 16 + fr->y, 0); } while (0)
	for (r = 0; r < rows + 2; r++) {
		int top = r == 0, bottom = r == rows + 1;
		if (top || bottom) {
			int f = top ? 0 : 24;
			PIECE(f, 0, r); PIECE(f + 1, 1, r);
			for (c = 2; c < cols; c++) PIECE(f + 4 + ANY(c, r), c, r);
			PIECE(f + 2, cols, r); PIECE(f + 3, cols + 1, r);
		} else {
			int last = r == rows, first = r == 1 && !last;
			PIECE(last ? 16 : first ? 8 : 12 + ANY(0, r), 0, r);
			for (c = 1; c <= cols; c++) PIECE(inside[ANY(c, r)], c, r);
			PIECE(last ? 19 : first ? 11 : 20 + ANY(1, r), cols + 1, r);
		}
	}
#undef PIECE
#undef ANY
}

void ui2Note(Ui2 *u, World *w, Surface *out, const char *text)
{
	const D3gr *g = worldSet(w, 0, FONT);
	int lines, y0;
	if (!g || !text) return;
	lines = wrapped(g, NULL, 0, 0, 300, text); y0 = 188 - lines * 6;
	box(u, out, 125, y0 - 12, lines + 1, 20);
	wrapped(g, out, 150, y0 + 12, 300, text);
}

void ui2Ask(Ui2 *u, World *w, Surface *out, int q, Rect at[2])
{
	const D3gr *g = worldSet(w, 0, FONT);
	char words[600]; int lines, y0, k;
	at[0] = at[1] = (Rect){ 0, 0, 0, 0 };
	if (!g) return;
	ui2Text(u, 1728u + (unsigned)q, words, sizeof words);
	lines = wrapped(g, NULL, 0, 0, 300, words); y0 = 188 - lines * 6;
	box(u, out, 145, y0 - 12, lines + 3, 20);
	wrapped(g, out, 170, y0 + 12, 300, words);
	for (k = 0; k < 2; k++) {                               /* the answers: 0x23 and 0x37 under the question, clicked from x 155 to 480 */
		int y = y0 + lines * 12 + (k ? 0x37 : 0x23);
		uiGlyphs(g, out, 170, y, ui2Text(u, 1729u + (unsigned)q + (unsigned)k, words, sizeof words));
		at[k] = (Rect){ 155, y - 4, 481, y + 12 };
	}
}

void ui2Shop(Ui2 *u, World *w, Surface *out, const uint8_t *kind, int n, int mx, int my, Rect *at)
{
	const D3gr *g = worldSet(w, 0, FONT), *lit = worldSet(w, 0, FONT_FULL);
	char b[64]; int k;
	if (!g) { for (k = 0; k <= n; k++) at[k] = (Rect){ 0, 0, 0, 0 }; return; }
	box(u, out, 144, 100, 13 + (n > 4 ? 2 * (n - 4) : 0), 18);
	for (k = 0; k <= n; k++) {
		/* the menu's numbers 22-30: Rations, (Fog Device, never listed), Work Tools, Medical Kit, Shield Armor, quest objects 21, 22 and 19, Nothing */
		unsigned str = k == n ? 827u : kind[k] == 10 ? 819u : kind[k] == 13 ? 821u : kind[k] == 1 ? 822u : kind[k] == 8 ? 823u : kind[k] == 21 ? 824u : kind[k] == 22 ? 825u : 826u;
		int y = 128 + 32 * k, over;
		at[k] = (Rect){ 144, y, 465, y + 21 };
		over = mx >= at[k].x0 && mx < at[k].x1 && my >= at[k].y0 && my < at[k].y1;
		ui2Text(u, str, b, sizeof b);
		uiGlyphs(over && lit ? lit : g, out, 144 + ((320 - uiGlyphsWidth(g, b)) >> 1), y + 5, b);
	}
}

int ui2Brief(Ui2 *u, World *w, Surface *out, int level, int mx, int my, Rect at[2])
{
	const D3gr *g = worldSet(w, 0, FONT), *lit = worldSet(w, 0, FONT_FULL);
	static char words[2048]; char b[64];
	int lines, y0, y, k, ask = 0x1e, answers = 0x2d;       /* under the words: "Start Game?" and its answers */
	at[0] = at[1] = (Rect){ 0, 0, 0, 0 };
	if (!g || level < 1) return 0;
	name(u, STR_BRIEF + (unsigned)level, words, sizeof words);
	lines = wrapped(g, NULL, 0, 0, 300, words); y0 = 188 - lines * 6;
	if (y0 < 12) y0 = 12;                                   /* ours: the game's place for 30 lines and more (maps 23 and 46) starts above the screen */
	if (y0 + lines * 12 + answers > 444) { ask = 0x12; answers = 0x1e; }   /* ours: map 23's 34 lines leave no room for the game's gaps */
	box(u, out, 125, y0 - 12, level == 45 || level == 46 ? lines - 3 : lines, 20);   /* those two: three rows less */
	wrapped(g, out, 150, y0 + 12, 300, words);
	y = y0 + lines * 12;
	uiGlyphs(g, out, 262, y + ask, name(u, STR_START, b, sizeof b));
	at[0] = (Rect){ 268, y + answers, 301, y + answers + 21 };   /* 0x46dca0: Yes from x 268 to 300, No from 308 to 340, 21 high */
	at[1] = (Rect){ 308, y + answers, 341, y + answers + 21 };
	for (k = 0; k < 2; k++) {
		int over = mx >= at[k].x0 && mx < at[k].x1 && my >= at[k].y0 && my < at[k].y1;
		uiGlyphs(over && lit ? lit : g, out, k ? 313 : 273, y + answers, name(u, k ? STR_NO : STR_YES, b, sizeof b));
	}
	return lines;
}

/* ---- Between two campaign maps (see ui2.h) ---- */
#define H2_PANEL 886u                  /* RES.001: the stone panel and its pieces */
#define H2_ROUND 887u                  /* the round buttons, frames 0-6 and 7-13 pressed */
#define H2_FACE 742u                   /* + type: a unit's portrait, 50 x 50 */
#define H2_THINGS 846u                 /* things carried, frame kind */
#define H2_FONT 876u
#define H2_FONT_LIT 877u
#define H2_HINTS 661u                  /* RES.000 0x295 + a part's hint number */
#define H2_INSTRUCTIONS 1250u          /* 0x4e2 */
#define H2_BRIEFING 1200u              /* + map */
#define H2_LEADER_WORDS 1707u          /* 0x6ab + the leader's place in leaderTypes */

static const struct { int16_t x0, y0, x1, y1, hint, press; } h2part[H2_PARTS] = {   /* 0x4c4840: inclusive corners, the hint, the pressed frame of 887 */
	{ 588, 345, 622, 369, 0, 11 },
	{ 26, 4, 75, 53, 1, -1 }, { 103, 4, 152, 53, 2, -1 }, { 180, 4, 229, 53, 3, -1 }, { 257, 4, 306, 53, 4, -1 },
	{ 334, 4, 383, 53, 5, -1 }, { 411, 4, 460, 53, 6, -1 }, { 488, 4, 537, 53, 7, -1 }, { 565, 4, 614, 53, 8, -1 },
	{ 18, 345, 52, 369, 9, 9 }, { 293, 329, 318, 359, 10, -1 }, { 322, 329, 347, 359, 11, -1 },
	{ -1, -1, -1, -1, 12, -1 }, { -1, -1, -1, -1, 13, -1 },      /* the left arrows: always covered */
	{ 596, 202, 626, 227, 14, -1 }, { 596, 231, 626, 256, 15, -1 },
	{ 488, 345, 522, 369, 16, 12 }, { 445, 345, 479, 369, 17, 13 },
	{ 87, 147, 136, 196, 18, -1 }, { 178, 147, 227, 196, 19, -1 }, { 87, 239, 136, 288, 20, -1 }, { 178, 239, 227, 288, 21, -1 },
	{ 26, 406, 75, 455, 22, -1 }, { 103, 406, 152, 455, 23, -1 }, { 180, 406, 229, 455, 24, -1 }, { 257, 406, 306, 455, 25, -1 },
	{ 334, 406, 383, 455, 26, -1 }, { 411, 406, 460, 455, 27, -1 }, { 488, 406, 537, 455, 28, -1 }, { 565, 406, 614, 455, 29, -1 },
	{ 295, 113, 344, 162, 30, -1 }, { 283, 92, 354, 108, 31, -1 },
	{ 122, 345, 156, 369, 32, 8 }, { 70, 345, 104, 369, 33, 7 }, { 536, 345, 570, 369, 34, 10 },
	/* the panel's parts that only name themselves on the hint line */
	{ 295, 166, 344, 171, 35, -1 }, { 267, 149, 286, 162, 36, -1 }, { 267, 116, 286, 129, 37, -1 }, { 274, 186, 292, 203, 38, -1 },
	{ 348, 186, 363, 203, 39, -1 }, { 273, 302, 289, 318, 40, -1 }, { 312, 302, 328, 318, 41, -1 }, { 350, 302, 366, 318, 42, -1 },
	{ 307, 367, 333, 379, 43, -1 }, { 58, 129, 255, 326, -1, -1 }, { 384, 129, 581, 326, 44, -1 }, { 103, 384, 537, 401, 46, -1 },
	{ 295, 175, 344, 180, 50, -1 },
};

static const uint8_t leaderTypes[11] = { 12, 13, 31, 32, 49, 50, 51, 66, 67, 68, 69 };

Rect ui2HeroesPart(int id)
{
	if (id < 0 || id >= H2_PARTS) return (Rect){ 0, 0, 0, 0 };
	return (Rect){ h2part[id].x0, h2part[id].y0, h2part[id].x1 + 1, h2part[id].y1 + 1 };
}

void ui2HeroesInit(Ui2Heroes *st, int places, int level)
{
	memset(st, 0, sizeof *st);
	st->stage = 1; st->places = places; st->level = level;
	st->held = st->view = st->pressed = -1;
}

static int shownUnit(const Hall *h, const Ui2Heroes *st) { return st->stage == 1 && h->cur >= 0 && h->cur < h->ncand; }

int ui2HeroesAt(const Hall *h, const Ui2Heroes *st, int x, int y, int right)
{
	int id;
	for (id = 0; id <= H2_MENU; id++) {
		if (x < h2part[id].x0 || x > h2part[id].x1 || y < h2part[id].y0 || y > h2part[id].y1) continue;
		if (id >= H2_SLOT && id < H2_SLOT + 8 && right && !(h->used[id - H2_SLOT] && !h->chosen[id - H2_SLOT])) continue;
		if (id >= H2_PLACE && id < H2_PLACE + 8 && right && (st->stage != 2 || id - H2_PLACE >= st->places || hallPlaceOf2(h, id - H2_PLACE) < 0)) continue;
		if (id >= H2_LEAD && id < H2_LEAD + 4 && h->nLead && id - H2_LEAD >= h->nLead) continue;
		if ((id == H2_PREV || id == H2_NEXT) && !shownUnit(h, st)) continue;
		return id;
	}
	return -1;
}

int ui2HeroesBox(const Ui2Heroes *st, int x, int y)    /* 0x45eb10: Yes and No of the box open */
{
	int small = st->box == H2_BOX_GO || st->box == H2_BOX_QUIT, yy = small ? 250 : 270;
	if (!st->box || y < yy || y > yy + 20) return 0;
	if (small ? x >= 226 && x <= 258 : x >= 246 && x <= 278) return 1;
	if (small ? x >= 311 && x <= 335 : x >= 331 && x <= 355) return 2;
	return 0;
}

int ui2HeroesNameFits(World *w, const char *name, int ch)   /* 0x45fdf0: fewer than 39 letters, narrower than 66 */
{
	const D3gr *g = worldSet(w, 0, H2_FONT); char t[64]; size_t n = strlen(name);
	if (!g || n >= 38) return 0;
	memcpy(t, name, n); t[n] = (char)ch; t[n + 1] = 0;
	return uiGlyphsWidth(g, t) < 66;
}

static void piece(World *w, Surface *out, unsigned set, int f, int dx, int dy)   /* a frame at its own place, moved by dx, dy */
{
	const D3grFrame *fr = frameOf(w, set, f);
	if (fr) gfxBlit(out, (Rect){ 0, 0, out->w, out->h }, fr, fr->x + dx, fr->y + dy, 0);
}

/* Lines first..first+count of text wrapped at width, lineh apart (0x44c780); the number of lines in all. */
static int wrappedLines(const D3gr *font, Surface *out, int x, int y, int width, int lineh, int first, int count, const char *text)
{
	char word[160]; int lines = 0, space;
	if (!text || !font) return 0;
	space = uiGlyphsWidth(font, " ");
	while (*text) {
		const char *p = text, *end; int w = 0, lead = 0;
		for (;;) {
			const char *e = p; int n;
			while (*e && *e != ' ' && *e != 1) e++;
			n = (int)(e - p); if (n > (int)sizeof word - 1) n = (int)sizeof word - 1;
			memcpy(word, p, (size_t)n); word[n] = 0;
			if (w + lead + uiGlyphsWidth(font, word) > width && p > text) { end = p - 1; break; }
			w += lead + uiGlyphsWidth(font, word);
			if (*e != ' ') { end = e; break; }
			p = e + 1; lead = space;
		}
		if (out && end > text && lines >= first && lines <= first + count) {
			char line[200]; int n = (int)(end - text);
			if (n > (int)sizeof line - 1) n = (int)sizeof line - 1;
			memcpy(line, text, (size_t)n); line[n] = 0;
			uiGlyphs(font, out, x, y + lineh * (lines - first), line);
		}
		lines++;
		if (!*end) break;
		text = end + 1;
		if (*end == ' ') while (*text == ' ') text++;
	}
	return lines;
}

/* One unit's details in the middle (0x45c460): name, portrait, bars, things, the four numbers,
 * the skills. The health bar is whole, as the game draws it (it reads the type's hit points for
 * both ends of the bar); the units come back whole anyway. */
static void heroPanel(Ui2 *u, World *w, const Sim *s, Surface *out, const SimHero *hero, int num, int naming)
{
	const UnitStats *st = &s->stats[hero->type];
	const D3gr *g = worldSet(w, 0, H2_FONT);
	char b[96]; int k, r = 0, t = hero->type;
	static const int8_t shown[9] = { 0, 1, 2, 3, 4, 5, 8, 9, 11 };
	static const int8_t skillFrame[12] = { 23, 24, 25, 26, 27, 28, 0, 0, 31, 32, 0, 37 };
	if (naming && g) { snprintf(b, sizeof b, "%s_", hero->name); uiGlyphs(g, out, 283, 95, b); }
	else boxed(w, out, H2_FONT, 283, 95, 70, hero->name[0] ? hero->name : name(u, 351u + (unsigned)t, b, sizeof b));
	gfxFill(out, (Rect){ 295, 113, 345, 163 }, 0);
	picture(w, out, H2_FACE + (unsigned)t, 295, 113);
	if (st->hp) gfxFill(out, (Rect){ 296, 167, 344, 171 }, 0x4d);
	if (st->mana) { piece(w, out, H2_PANEL, 19, 0, 0); gfxFill(out, (Rect){ 296, 176, 344, 180 }, 15); }
	for (k = 0; k < 3; k++) {
		gfxFill(out, (Rect){ 273 + 39 * k, 302, 289 + 39 * k, 318 }, 0);
		if (k < SIM_SLOTS && hero->item[k]) { const D3grFrame *fr = frameOf(w, H2_THINGS, hero->item[k] - 1); if (fr) gfxBlit(out, (Rect){ 0, 0, out->w, out->h }, fr, 273 + 39 * k, 302, 0); }
	}
	if (num > 0) number(w, out, H2_FONT, 307, 368, 26, num);
	number(w, out, H2_FONT, 267, 150, 19, st->eats);
	number(w, out, H2_FONT, 267, 117, 19, st->burns);
	number(w, out, H2_FONT, 274, 189, 18, st->armour);             /* ours: the type's armour (the game adds for things and upgrades) */
	if (hero->magic) number(w, out, H2_FONT, 313, 190, 12, hero->magic);
	number(w, out, H2_FONT, 347, 190, 18, st->melee > st->ranged ? st->melee : st->ranged);   /* ours: the type's highest roll (the game's rating not read) */
	piece(w, out, H2_PANEL, 39, 0, 0);                                /* no upgrade shown (ours) */
	for (k = 0; k < 30; k++) if (k != 29) gfxFill(out, (Rect){ 268 + 18 * (k % 6), 211 + 18 * (k / 6), 282 + 18 * (k % 6), 225 + 18 * (k / 6) }, 0);
	for (k = 0; k < 9 && r < 5; k++) {                              /* 0x458e00: up to five skills, one a row, a square a level */
		int sk = shown[k], v = sk < 10 ? simHeroSkill2(s, hero, sk) : -1, c;
		if (v < 0) continue;
		if (v > 6) v = 6;
		if (sk == 5 || sk == 9) for (c = 0; c < v; c++) piece(w, out, H2_PANEL, (sk == 5 ? 28 : 32) + c, 18 * c, 18 * r);
		else if (!v) { piece(w, out, H2_PANEL, skillFrame[sk], 0, 18 * r); piece(w, out, H2_PANEL, 38, 0, 18 * r); }
		else for (c = 0; c < v; c++) piece(w, out, H2_PANEL, skillFrame[sk], 18 * c, 18 * r);
		r++;
	}
}

static void slotFace(Ui2 *u, World *w, Surface *out, const SimHero *hero, int x, int y)   /* a Hall slot's or a place's unit */
{
	char b[64];
	boxed(w, out, H2_FONT, x - 11, y + 55, 71, hero->name[0] ? hero->name : name(u, 351u + hero->type, b, sizeof b));
	picture(w, out, H2_FACE + hero->type, x, y);
}

static void hBox(Ui2 *u, World *w, Surface *out, int kind, int hover)   /* 0x45c460: the four questions */
{
	const D3gr *g = worldSet(w, 0, H2_FONT), *lit = worldSet(w, 0, H2_FONT_LIT);
	static const uint16_t first[5] = { 0, 0, 1026, 1039, 1042 };
	char b[96]; int small = kind == H2_BOX_GO || kind == H2_BOX_QUIT, k, yy = small ? 250 : 270, x = small ? 231 : 251;
	if (!g) return;
	box(u, out, 201, 200, small ? 4 : 5, small ? 11 : 12);
	for (k = 0; k < (small ? 1 : 3); k++) uiGlyphs(g, out, 226, 220 + 11 * k, name(u, first[kind] + (unsigned)k, b, sizeof b));
	uiGlyphs(hover == 1 && lit ? lit : g, out, x, yy, name(u, 1028u, b, sizeof b));
	uiGlyphs(hover == 2 && lit ? lit : g, out, x + 86, yy, name(u, 1029u, b, sizeof b));
}

void ui2Heroes(Ui2 *u, World *w, const Sim *s, Surface *out, const Hall *h, Ui2Heroes *st, int mx, int my)
{
	const D3gr *g = worldSet(w, 0, H2_FONT);
	static char text[4096]; char b[160];
	int k, at, hint = -1, leaderIdx = -1;
	memset(out->px, 0, (size_t)out->pitch * (size_t)out->h);
	if (!g) return;
	piece(w, out, H2_PANEL, 0, 0, 0);
	piece(w, out, H2_PANEL, 1, 0, 0); piece(w, out, H2_PANEL, 3, 0, 0);
	piece(w, out, H2_PANEL, 10, 0, 0); piece(w, out, H2_PANEL, 12, 0, 0);
	piece(w, out, H2_ROUND, 0, 70, 345); piece(w, out, H2_ROUND, 1, 122, 345); piece(w, out, H2_ROUND, 3, 536, 345);
	piece(w, out, H2_ROUND, 2, 18, 345); piece(w, out, H2_ROUND, 4, 588, 345);
	piece(w, out, H2_PANEL, 5, 0, 0);
	for (k = 0; k < h->nLead && k < 4; k++) {                      /* the leaders to choose from (0x45aac0) */
		int x = k & 1 ? 167 : 76, y = k & 2 ? 294 : 202;
		boxed(w, out, H2_FONT, x, y, 72, name(u, 351u + h->leadChoice[k], b, sizeof b));
		picture(w, out, H2_FACE + h->leadChoice[k], x + 11, y - 55);
	}
	piece(w, out, H2_PANEL, 16, 0, 0);
	if (st->page == 0) { piece(w, out, H2_ROUND, 13, 445, 345); piece(w, out, H2_ROUND, 5, 488, 345); name(u, H2_BRIEFING + (unsigned)st->level, text, sizeof text); }
	else { piece(w, out, H2_ROUND, 12, 488, 345); piece(w, out, H2_ROUND, 6, 445, 345); name(u, H2_INSTRUCTIONS, text, sizeof text); }
	st->lines = wrappedLines(g, NULL, 0, 0, 184, 11, 0, 0, text);
	if (st->held < 0) wrappedLines(g, out, 391, 133, 184, 11, st->top[st->page], 16, text);
	for (k = h->nLead ? h->nLead : 1; k < 4; k++) piece(w, out, H2_PANEL, 15, h2part[H2_LEAD + k].x0 - 12, h2part[H2_LEAD + k].y0 - 1);
	for (k = 0; k < h->nLead && k < 4; k++)
		if (h->leadChoice[k] == (h->leadType ? h->leadType : h->leadChoice[0])) {   /* the one leading: two outlines */
			Rect all = { 0, 0, out->w, out->h };
			gfxRect(out, all, h2part[H2_LEAD + k].x0, h2part[H2_LEAD + k].y0, h2part[H2_LEAD + k].x1 + 1, h2part[H2_LEAD + k].y1 + 1, 14);
			gfxRect(out, all, h2part[H2_LEAD + k].x0 + 1, h2part[H2_LEAD + k].y0 + 1, h2part[H2_LEAD + k].x1, h2part[H2_LEAD + k].y1, 14);
			leaderIdx = k;
		}
	if (st->held >= 0 && st->held < h->nLead) {                     /* a leader held down: its own panel and words */
		int t = h->leadChoice[st->held], i;
		SimHero lead; memset(&lead, 0, sizeof lead);
		for (i = 0; i < 4; i++) if (h->leadHas[i] && h->lead[i].type == t) lead = h->lead[i];
		lead.type = (uint8_t)t;
		gfxFill(out, (Rect){ 384, 129, 582, 327 }, 0);
		for (i = 0; i < 11; i++) if (leaderTypes[i] == t) wrappedLines(g, out, 391, 133, 184, 11, 0, 16, name(u, H2_LEADER_WORDS + (unsigned)i, text, sizeof text));
		piece(w, out, H2_PANEL, 17, 0, 0);
		heroPanel(u, w, s, out, &lead, 0, 0);
	} else if (st->view >= 0 && st->view < 8 && h->used[st->view] && !h->chosen[st->view]) heroPanel(u, w, s, out, &h->hero[st->view], 0, 0);
	else if (st->view >= 8 && hallPlaceOf2(h, st->view - 8) >= 0) heroPanel(u, w, s, out, &h->hero[hallPlaceOf2(h, st->view - 8)], 0, 0);
	else if (shownUnit(h, st)) heroPanel(u, w, s, out, &h->cand[h->cur], h->cur + 1, st->naming);
	else {
		piece(w, out, H2_PANEL, 14, 0, 0); piece(w, out, H2_PANEL, 39, 0, 0);
		gfxFill(out, (Rect){ 295, 113, 345, 163 }, 0);
		for (k = 0; k < 3; k++) gfxFill(out, (Rect){ 273 + 39 * k, 302, 289 + 39 * k, 318 }, 0);
		for (k = 0; k < 30; k++) if (k != 29) gfxFill(out, (Rect){ 268 + 18 * (k % 6), 211 + 18 * (k / 6), 282 + 18 * (k % 6), 225 + 18 * (k / 6) }, 0);
	}
	if (st->pressed >= 0 && st->pressed < H2_PARTS && h2part[st->pressed].press >= 0) piece(w, out, H2_ROUND, h2part[st->pressed].press, h2part[st->pressed].x0, h2part[st->pressed].y0);
	if (st->pressed == H2_PREV && h->ncand > 1) piece(w, out, H2_PANEL, 2, 0, 0);
	if (st->pressed == H2_NEXT && h->ncand > 1) piece(w, out, H2_PANEL, 4, 0, 0);
	if (st->pressed == H2_UP) piece(w, out, H2_PANEL, 11, 0, 0);
	if (st->pressed == H2_DOWN) piece(w, out, H2_PANEL, 13, 0, 0);
	for (k = 0; k < 8; k++) {                                      /* the Hall of Heroes */
		if (h->used[k] && !h->chosen[k]) slotFace(u, w, out, &h->hero[k], 26 + 77 * k, 4);
		else piece(w, out, H2_PANEL, 15, 14 + 77 * k, 3);
	}
	if (st->stage == 2)                                            /* the next map's places */
		for (k = 0; k < 8 && k < st->places; k++) {
			int j = hallPlaceOf2(h, k);
			if (j >= 0) { piece(w, out, H2_PANEL, 18, 14 + 77 * k, 405); slotFace(u, w, out, &h->hero[j], 26 + 77 * k, 406); }
			else piece(w, out, H2_PANEL, 15, 14 + 77 * k, 405);
		}
	if (st->box) { st->boxHover = ui2HeroesBox(st, mx, my); hBox(u, w, out, st->box, st->boxHover); return; }
	at = -1;                                                       /* 0x45bcf0: what is under the pointer, on the hint line */
	for (k = 0; k < H2_PARTS; k++)
		if (mx >= h2part[k].x0 && mx <= h2part[k].x1 && my >= h2part[k].y0 && my <= h2part[k].y1) { at = k; break; }
	if (at >= 0) {
		hint = h2part[at].hint;
		if (at == H2_GO && st->stage == 2) hint = 0x2f;
		if ((at == H2_PREV || at == H2_NEXT || at == 43) && !shownUnit(h, st)) hint = -1;
		if (at >= H2_PLACE && at < H2_PLACE + 8 && (st->stage != 2 || at - H2_PLACE >= st->places)) hint = -1;
		if (at >= H2_LEAD && at < H2_LEAD + 4 && at - H2_LEAD >= (h->nLead ? h->nLead : 1)) hint = 0x30;
		if (at == 45) hint = st->held >= 0 ? 0x31 : st->page ? 0x2c : 0x2d;
	}
	if (st->notYet > 0) uiGlyphs(g, out, 106, 387, "NOT IN YET");   /* ours */
	else if (hint >= 0 && name(u, H2_HINTS + (unsigned)hint, b, sizeof b)[0]) uiGlyphs(g, out, 106, 387, b);
	(void)leaderIdx;
	if (st->drag) {                                                /* ours: the unit carried by the pointer */
		const SimHero *c = st->drag == 1 && shownUnit(h, st) ? &h->cand[h->cur] : st->drag == 2 && st->from >= 0 && st->from < 8 ? &h->hero[st->from] :
		                   st->drag == 3 && hallPlaceOf2(h, st->from) >= 0 ? &h->hero[hallPlaceOf2(h, st->from)] : NULL;
		if (c) picture(w, out, H2_FACE + c->type, mx - 25, my - 25);
	}
}

void ui2Line(Ui2 *u, World *w, Surface *out, const char *text)
{
	const D3gr *g = worldSet(w, 0, FONT);
	(void)u;
	if (g && text) uiGlyphs(g, out, 13, 465, text);        /* 0x466d20 */
}

/* The game menu (0x4201b0): its lines in our GM_ order, as the game's button numbers. */
static const uint8_t menuButton[GM_LINES] = { 0x13, 1, 0xd, 0xe, 0x10, 0x11, 7, 0x14, 0xf };

int ui2MenuAt(int ask, int x, int y)
{
	if (ask) {                                          /* the words Yes and No (0x41ad80) */
		if (y < 246 || y >= 266) return -1;
		return x >= 262 && x < 300 ? GM_YES : x >= 348 && x < 382 ? GM_NO : -1;
	}
	if (x < 144 || x >= 464 || y < 120) return -1;
	y = (y - 120) / 20;
	return y < GM_LINES ? y : -1;
}

void ui2MenuDraw(Ui2 *u, World *w, Surface *out, int ask, int mx, int my)
{
	char s[96]; int k, at = ui2MenuAt(0, mx, my);
	box(u, out, 144, 100, 12, 18);
	for (k = 0; k < GM_LINES; k++)
		if (name(u, STR_MENU + menuButton[k], s, sizeof s)[0]) boxed(w, out, !ask && k == at ? FONT_HI : FONT, 144, 125 + 20 * k, 320, s);
	if (ask >= 1053 && ask <= 1055) {
		const D3gr *g = worldSet(w, 0, FONT);
		at = ui2MenuAt(ask, mx, my);
		box(u, out, 240, 200, 4, 9);
		if (g && name(u, STR_ASK + (unsigned)(ask == 1053 ? 0 : ask == 1054 ? 1 : 2), s, sizeof s)[0]) uiGlyphs(g, out, 260, 220, s);
		if ((g = worldSet(w, 0, at == GM_YES ? FONT_HI : FONT)) && name(u, STR_YES, s, sizeof s)[0]) uiGlyphs(g, out, 270, 250, s);
		if ((g = worldSet(w, 0, at == GM_NO ? FONT_HI : FONT)) && name(u, STR_NO, s, sizeof s)[0]) uiGlyphs(g, out, 356, 250, s);
	}
}

void ui2OptionsDress(Ui2 *u, World *w, OptPanel *p)
{
	static const unsigned label[6] = { STR_OPTIONS, STR_OPTIONS + 1, STR_OPTIONS + 2, STR_OPTIONS + 3, STR_OPTIONS + 4, STR_TIPS };
	int k;
	p->tiles = u->boxOk ? &u->boxKit : NULL;
	p->kit = u->optOk ? &u->optKit : NULL;
	p->font = worldSet(w, 0, FONT);
	for (k = 0; k < 6; k++) name(u, label[k], p->label[k], sizeof p->label[k]);
	snprintf(p->label[6], sizeof p->label[6], "%s", "Full Screen Films");   /* ours: War Wind II has no such line */
	for (k = 0; k < 2; k++) name(u, STR_VOLUME + (unsigned)k, p->volume[k], sizeof p->volume[k]);
	name(u, STR_VOLUME + 2, p->off, sizeof p->off); name(u, STR_VOLUME + 3, p->on, sizeof p->on);
	p->ntrack = 9;
	for (k = 0; k < 9; k++) name(u, STR_VOLUME + 4 + (unsigned)k, p->track[k], sizeof p->track[k]);
}

/* The end of a map, as 0x46ccd0 shows it once the test has found it won or lost: the screen
 * cleared, the palette of RES.004 15 + side (won) or 23 + side (lost), the picture 19 + side or
 * 27 + side (sides 1 S.U.N., 2 Overlord, 3 Marines, 4 Descendants). Then 0x41a0a0: "Victory"
 * (RES.000 1017, font 879) or "Defeat" (1018, font 880) centred on the screen at y 154, and the
 * six counts (1019-1024) in the same font at x 144, 20 apart below it. The game also plays its
 * won or lost music (0x481ec0) and, after a loss with a reason, puts the reason under the word;
 * neither is here yet. */
#define END_WON_PIC   19
#define END_LOST_PIC  27
#define END_WON_PAL   15
#define END_LOST_PAL  23
#define END_WORD      1017u
#define END_COUNTS    1019u
#define END_FONT_WON  879u
#define END_FONT_LOST 880u
#define END_Y         154
#define END_X         144
#define END_DY        20

int ui2EndOpen(Ui2 *u, int won, uint8_t pal[768])
{
	uint32_t sz; const uint8_t *e; D3gr p; int i, side = u->side >= 1 && u->side <= 4 ? u->side : 4;
	if (u->endOk) { d3grFree(&u->endPic); u->endOk = 0; }
	if (!u->optOk) return -1;                              /* RES.004 is open with the options kit */
	if (!(e = resEntry(&u->menus, (uint32_t)((won ? END_WON_PAL : END_LOST_PAL) + side), &sz)) || d3grParse(&p, e, sz)) return -1;
	if (!p.palette) { d3grFree(&p); return -1; }
	for (i = 0; i < 768; i++) pal[i] = (uint8_t)(p.palette[i] << 2);
	d3grFree(&p);
	if (!(e = resEntry(&u->menus, (uint32_t)((won ? END_WON_PIC : END_LOST_PIC) + side), &sz)) || d3grParse(&u->endPic, e, sz)) return -1;
	u->endOk = u->endPic.count > 0;
	return u->endOk ? 0 : -1;
}

void ui2EndDraw(Ui2 *u, World *w, Surface *out, int won, const long stat[6])
{
	char fmt[96], line[128]; int k;
	const D3gr *g = worldSet(w, 0, won ? END_FONT_WON : END_FONT_LOST);
	memset(out->px, 0, (size_t)out->pitch * (size_t)out->h);
	if (u->endOk && u->endPic.frame[0].pixels) gfxBlit(out, (Rect){ 0, 0, out->w, out->h }, &u->endPic.frame[0], u->endPic.frame[0].x, u->endPic.frame[0].y, 0);
	if (name(u, END_WORD + (won ? 0 : 1), line, sizeof line)[0]) boxed(w, out, won ? END_FONT_WON : END_FONT_LOST, 0, END_Y, 640, line);
	for (k = 0; k < 6 && g; k++)
		if (name(u, END_COUNTS + (unsigned)k, fmt, sizeof fmt)[0]) {
			snprintf(line, sizeof line, fmt, (int)stat[k]);
			uiGlyphs(g, out, END_X, END_Y + END_DY * (k + 1), line);
		}
}
