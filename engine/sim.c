#include "sim.h"
#include "ai.h"
#include "ww2exe.h"
#include "ww1exe.h"
#include "script.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One builder's work per unit of the table's build time: about 17 s, from the Sanctuary (10) and
 * Hostel (9) timed in the game with one Initiate (180-195 s and 163-184 s, walking included). */
#define BUILD_STEPS (17 * SIM_HZ)
#define TREAT_EVERY 10                 /* steps a point of treatment (assumed: 3 a second) */
#define REGEN_EVERY 20                 /* Resilience heals a point this often outside: half the treatment rate (help) */
#define WORK_STROKE 24                 /* steps between a miner's strokes, for their sound (assumed) */
#define WORK_SWING 10                  /* steps of the work swing before each 2 points (assumed: fits the Sanctuary's 180-195 s) */
static int rules2;
static uint8_t outdoor1[256];                    /* War Wind: by unit type, 1 one that never stands in a building: a mercenary (group 4), a creature (11), a summoned one (13). WW.EXE 0x425568 */
static uint8_t door1[WW1_BUILDING_TYPES][2];   /* War Wind: each building's door square inside its footprint */
/* a piece a unit can strike: War Wind's two walls; War Wind II's barricade, fence and alarm (0x44fb30) */
static int isWall(const Thing *t) { return t->kind == THING_WALL && !t->hidden && (rules2 ? t->type == WW2_BARRICADE || t->type == WW2_FENCE || t->type == WW2_ALARM : t->type == PIECE_SOLIDWALL || t->type == PIECE_OFFWALL); }

/* Harvesting (see the harvesting section below for what is seen and what assumed). */
#define MINE_STEPS    (7 * SIM_HZ)     /* per load: a trip minus the walk, halved */
#define FOREST_WORTH  200              /* a forest load. Measured in the running game, 2026-12-21: one worker on a forest five squares from its Courthouse brought 400 a delivery (two loads) every 15 s, a Tha'Roon Servant and an Eaggra Scrub alike */
#define FOREST_STEPS  (2 * SIM_HZ)     /* per forest load, to fit that 15 s with the walk */
#define TICKS2(n) ((n) * SIM_HZ / 16)  /* War Wind II's own steps, 16 a second (see "War Wind II: stores" below) */
#define HARVEST2_STEPS TICKS2(160)
#define TRAIN2_STEPS   TICKS2(16)
#define SUPPLIES2_STEPS TICKS2(720)    /* supplies are settled every 45 s, butanium every 75 (WARWIND2.EXE 0x4c6088, 0x4c6090) */
#define BUTANIUM2_STEPS TICKS2(1200)
#define WORKBOT 83
#define RESEARCH2_STEPS TICKS2(100)    /* a research (0x43c5b7: timer 9 at 100), an extended training (order 0x76: timer 10 at 60) */
#define EXTEND2_STEPS   TICKS2(60)
#define RESEARCH2_PRICE 5000
#define EXTEND2_PRICE   500
#define CRYSTAL_LOADS 1                              /* seen in the running game (2026-12-22, Shama'Li 6): about nine crystals gone for 1300 delivered */
#define FOREST_LOADS  2                              /* seen in the running game (2026-12-21, Confluence): 9200 delivered in 23 trips cleared some 14-20 squares, a tree a trip; 8 was assumed */
#define SOURCE_REACH  15               /* squares it looks for another source of the same kind */
/* Inns, by WW.EXE's rules (docs/formats.md): every INN_EVERY steps a player with a leader rolls
 * for a newcomer, the chance rising with each miss; on one, each of its Inns rolls who comes.
 * A newcomer takes the first free inner square of the Inn (WW.EXE 0x455fc4: rows 1 to h - 2,
 * columns 1 to w - 2, in that order: six in the 5 x 4 Inn, never a wall square); with none free
 * nobody comes. */
#define INN_EVERY     384
#define INN_FAST      30               /* with the cheat */
static const uint8_t innChance[4][5] = { { 45, 65, 100, 100, 100 }, { 25, 40, 60, 80, 100 }, { 25, 40, 60, 80, 100 }, { 15, 30, 45, 60, 85 } };
static const uint8_t innKind[4][2] = { { 85, 10 }, { 10, 85 }, { 30, 35 }, { 10, 30 } };   /* worker, mercenary per cent; the rest heroes */

static void newMage(Sim *s, Unit *u);

/* Which game's numbers the questions about a type are asked of, set when a game starts
 * (simInit; one game runs at a time). War Wind's are fixed: race units 12-51, ten a race in
 * rank order; vehicles from SIM_VEHICLE; two drones; race buildings 0-23, race x 6 + role (0 the
 * leader's seat, 1 the inn, 2 homes, 3-5 the schools). War Wind II's vehicles are what its unit
 * table says; its ranks, races, drones and the roles of its buildings are not in yet, so none of
 * the rules that ask for them applies to its maps. */
static int starved2(const Sim *s, const Unit *u);
static int held2(const Sim *s, const Unit *u, int kind);
static void explode2(Sim *s, int k);
static void lay2(Sim *s, Unit *u);
static void make2(Sim *s, Unit *u);
static void alarms2(Sim *s);
#define ALARM2_HP 50
#define BARRICADE2_HP 75                 /* 0x455a60; the help's number too */
#define FENCE2_HP 50
#define BRIDGE2_HP 100                   /* 0x42c740 */
#define CONTROL2_HP 200
static int pieceAt2(const World *w, int x, int y, int type);
static int fenceHurts2(const Sim *s, int fenceOwner, int unitOwner);
static int blastOwner2 = -1;             /* while a mine goes off: its owner, whose units, buildings, walls and bridges it spares (0x44e890 hands the mine to 0x44fb30 as the attacker, and 0x44fb30 does nothing to a target of the attacker's owner while Friendly Fire is off) */
static void breakPiece2(Sim *s, int k);
static void hurtBridge2(Sim *s, Unit *by, int k, int dmg);
static int bush2(const World *w, int k);                   /* the help's number for a Security Alarm (the code read sets a new one's life to its maker's number: taken as a slip) */
static int fused2(const Sim *s, int thing);
static void use2(Sim *s, Unit *u);
static void cast2(Sim *s, Unit *u);
static void effects2(Sim *s, Unit *u);
static int magicUp2(const Sim *s, const Unit *u);
static void fuses2(Sim *s);
static uint8_t vehicle2[256];
#define RACE_BUILDINGS (rules2 ? 0 : 24)
#define ROLE(type) (rules2 ? -1 : (int)((type) % 6))

/* War Wind II's numbers (WARWIND2.EXE's tables, ww2exe.h) in the shape the simulation has for
 * War Wind's. Not carried over yet: an attack's reaction time, supplies and butanium, skills
 * but Destruction. Speed: the help's levels 1-7 are taken as War
 * Wind's 3-9 (assumed: its medium is 7 there too). */
static int loadStats2(Sim *s, const char *exe)
{
	static Ww2Unit un[WW2_UNIT_TYPES]; static Ww2Building bd[WW2_BUILDING_TYPES];
	int t, r;
	if ((r = ww2ExeUnits(exe, un)) || (r = ww2ExeBuildings(exe, bd))) return r;
	if ((r = ww2ExeResearchUnit(exe, s->researchUnit2))) return r;
	if ((r = ww2ExeAi(exe, &s->ai2t))) return r;
	{ int wl[32], rd[16], k; if ((r = ww2ExePieces(exe, wl, rd))) return r; for (k = 0; k < 32; k++) s->wallFrame2[k] = (int8_t)wl[k]; for (k = 0; k < 16; k++) s->roadFrame2[k] = (int16_t)rd[k]; }
	{ Ww2Laid ld[WW2_LAID]; int k; if ((r = ww2ExeLaid(exe, ld))) return r;
	  for (k = 0; k < WW2_LAID; k++) { s->laid2[k].ask = (uint16_t)ld[k].ask; s->laid2[k].price = (uint16_t)ld[k].price; s->laid2[k].butanium = (uint8_t)ld[k].butanium; s->laid2[k].steps = (uint16_t)(ld[k].time * SIM_HZ / 16); } }
	{ static Ww2Make mk[WW2_UNIT_TYPES]; int k; if ((r = ww2ExeMakes(exe, mk))) return r;
	  for (k = 0; k < WW2_UNIT_TYPES; k++) { s->make2[k].price = (uint16_t)mk[k].price; s->make2[k].supplies = (uint8_t)mk[k].supplies; s->make2[k].butanium = (uint8_t)mk[k].butanium; } }
	{ signed char mx[5][WW2_SKILLS]; int a, b2; if ((r = ww2ExeSkillMax(exe, mx))) return r; for (a = 0; a < 5; a++) for (b2 = 0; b2 < 10; b2++) s->skillMax[a][b2] = mx[a][b2]; }
	{ static Ww2Spell sp[WW2_SPELLS]; signed char ar[WW2_SPELL_AREA][2]; int k;
	  if ((r = ww2ExeSpells(exe, sp, s->spellN2, s->spellFirst2, ar))) return r;
	  for (k = 0; k < WW2_SPELLS; k++) { s->spell2[k].level = (uint8_t)sp[k].level; s->spell2[k].self = (uint8_t)sp[k].self; s->spell2[k].range = (uint8_t)sp[k].range; s->spell2[k].mana = (uint16_t)sp[k].mana; s->spell2[k].time = (uint16_t)sp[k].time; }
	  for (k = 0; k < WW2_SPELL_AREA; k++) { s->area2[k][0] = ar[k][0]; s->area2[k][1] = ar[k][1]; }
	  for (k = 0; k < 9; k++) s->magic2[k][0] = s->magic2[k][1] = 1; }
	{ short rt[2][WW2_ROUTE][2]; int a, k; if ((r = ww2ExeRoutes(exe, rt))) return r; for (a = 0; a < 2; a++) for (k = 0; k < WW2_ROUTE; k++) { s->route2[a][k][0] = rt[a][k][0]; s->route2[a][k][1] = rt[a][k][1]; } }   /* the spell level a player starts with (assumed: the research list only shows a next level above 0) */
	for (t = 0; t < WW2_UNIT_TYPES; t++) {
		const Ww2Unit *w = &un[t];
		UnitStats *u = &s->stats[t];
		memset(u, 0, sizeof *u);
		u->hp = (uint16_t)w->hp;
		u->speed = (uint8_t)(w->speed ? w->speed + 2 : 0);
		u->armour = (uint8_t)w->armour; u->stealth = (uint8_t)w->stealth; u->sight = (uint8_t)w->sight;
		u->mana = (uint8_t)(w->mana > 255 ? 255 : w->mana);
		u->melee = (uint8_t)w->closeMax; u->meleeMin = (uint8_t)w->closeMin;   /* a hit rolls low + 1 .. high, as War Wind's (WARWIND2.EXE 0x425300) */
		u->ranged = (uint8_t)w->farMax; u->rangedMin = (uint8_t)w->farMin;
		u->shotsClose = (uint8_t)w->closeShots; u->shotsFar = (uint8_t)w->farShots; u->kind = (uint8_t)w->attack; u->cls = (uint8_t)w->cls;
		u->aim = (int16_t)w->aim; u->flags = w->flags; u->destruction = (int8_t)w->skill[4];
		u->delay = (uint8_t)(w->fireDelay > 255 ? 255 : w->fireDelay);
		u->react = (uint8_t)(w->reaction < 0 ? 0 : w->reaction > 255 ? 255 : w->reaction);
		u->range = (uint8_t)(w->range > 0 ? w->range : 1);
		u->price = (uint16_t)w->price;
		u->group = (uint8_t)(t < 12 ? 11 : 5);              /* the creatures come first, as in War Wind; the rest a plain rank until its leaders and workers are known */
		vehicle2[t] = w->cls == 2;
		u->carry = (uint8_t)(w->carry > 0 && w->carry < 8 ? w->carry : 0);
		u->stance = (uint8_t)(w->stance & 3);
		u->from = (uint8_t)(w->from > 0 && w->from < 255 ? w->from : 0);
		u->persuasion = (int8_t)w->skill[8]; u->gatherer = w->skill[2] >= 0 || w->skill[3] >= 0;   /* building or construction (0x426050, 0x425f40) */
		u->build = (int8_t)w->skill[2]; u->construct = (int8_t)w->skill[3];
		u->special = w->special; u->trainer = w->trainer;
		{ int k; for (k = 0; k < 10; k++) u->skill[k] = (int8_t)(w->skill[k] < -1 || w->skill[k] > 100 ? -1 : w->skill[k]); }
		u->side5 = (uint8_t)(w->flags & 0x800000 ? 0 : w->flags & 0x1000000 ? 2 : w->flags & 0x2000000 ? 3 : w->flags & 0x400000 ? 1 : 4);   /* 0x427c10 */
		u->eats = (uint8_t)(w->eats > 0 && w->eats < 255 ? w->eats : 0); u->burns = (uint8_t)(w->burns > 0 && w->burns < 255 ? w->burns : 0);
		u->priceSupplies = (uint8_t)(w->supplies > 0 && w->supplies < 255 ? w->supplies : 0); u->priceButanium = (uint8_t)(w->butanium > 0 && w->butanium < 255 ? w->butanium : 0);
		u->move = (uint8_t)w->move;
		u->known = 1;
	}
	for (t = 0; t < WW2_BUILDING_TYPES; t++) {
		BuildingStats *b = &s->bstats[t];
		b->w = (uint8_t)bd[t].w; b->h = (uint8_t)bd[t].h; b->hp = (uint16_t)bd[t].hp; b->price = (uint16_t)bd[t].price;
		b->store = (uint8_t)bd[t].store; b->kind = (uint8_t)bd[t].kind; b->greater = (uint8_t)bd[t].upgrade;
		b->supplies = (uint8_t)(bd[t].supplies > 0 && bd[t].supplies < 255 ? bd[t].supplies : 0); b->butanium = (uint8_t)(bd[t].butanium > 0 && bd[t].butanium < 255 ? bd[t].butanium : 0);
		/* building (0x42ef70, 0x42be10, 0x42c1c0): half the table's time with nothing to show, then 2 hit
		 * points every (time / 2) / hit points of the game's steps, at least 1 */
		b->per = (uint16_t)(bd[t].time / 2 / bd[t].hp > 1 ? bd[t].time / 2 / bd[t].hp : 1);
		b->first = (uint32_t)(bd[t].time / 2 * SIM_HZ / 16);
		b->need = b->first + (uint32_t)((bd[t].hp + 1) / 2 * b->per * SIM_HZ / 16);
		b->step = (uint16_t)(b->per * SIM_HZ / 16);
		for (r = 0; r < 3; r++) b->trains[r] = (uint8_t)bd[t].trains[r];
		b->offers = bd[t].offers;
	}
	return 0;
}

static int loadStats(Sim *s, const char *exe)
{
	uint8_t buf[WW1_UNIT_TYPES * WW1_UNIT_SIZE]; int t, r;
	if ((r = ww1ExeUnits(exe, buf))) return r;
	for (t = 0; t < WW1_UNIT_TYPES; t++) {
		const uint8_t *r = buf + t * WW1_UNIT_SIZE;
		UnitStats *u = &s->stats[t];
		u->group = r[0];
		u->hp = (uint16_t)(r[1] | r[2] << 8);
		u->speed = r[3]; u->armour = r[16]; u->melee = r[5]; u->ranged = r[8];   /* armour: +16, copied to each unit as it is made */
		u->meleeMin = r[4]; u->meleeAdd = r[6]; u->rangedMin = r[7]; u->rangedAdd = r[9]; u->aimMelee = r[11]; u->aimRanged = r[12];
		u->delay = r[10]; u->range = r[13]; u->stealth = r[14]; u->sight = r[15]; u->mana = r[18];
		u->price = (uint16_t)(r[23] | r[24] << 8);
		u->known = 1;
	}
	{ uint16_t hire[4][2];                                /* an Inn's own prices for a worker and a mercenary (0x4577e8): the mercenary's differ from its record (850, 800: reported 2026-12) */
	  if ((r = ww1ExeHire(exe, hire))) return r;
	  for (t = 0; t < 4; t++) { s->stats[13 + 10 * t].price = hire[t][0]; s->stats[15 + 10 * t].price = hire[t][1]; } }
	{
		uint8_t b[WW1_BUILDING_TYPES * WW1_BUILDING_SIZE];
		uint16_t hp[WW1_BUILDING_TYPES];
		if ((r = ww1ExeBuildings(exe, b))) return r;
		uint16_t times[WW1_TIMES];
		if ((r = ww1ExeBuildingHp(exe, hp))) return r;
		if ((r = ww1ExeBuildingDoors(exe, door1))) return r;
		ai1Load(exe);                                       /* the computer player's tables; without them it trains nobody */
		{ int t; for (t = 0; t < 256; t++) outdoor1[t] = t < WW1_UNIT_TYPES && (s->stats[t].group == 4 || s->stats[t].group == 11 || s->stats[t].group == 13); }
		if ((r = ww1ExeTimes(exe, times))) return r;
		if ((r = ww1ExePieces(exe, s->piecePrice))) return r;
		if ((r = ww1ExeItemIcons(exe, s->itemIcon))) return r;
		{
			uint8_t v[6]; int k;
			if ((r = ww1ExeSpecials(exe, s->special, v))) return r;
			for (k = 0; k < 6; k++) s->special[SIM_VEHICLE + k] = v[k];
		}
		{
			uint8_t v[WW1_VEHICLES * WW1_VEHICLE_SIZE]; int k, q;
			if ((r = ww1ExeVehicles(exe, v))) return r;
		if ((r = ww1ExeBioPrices(exe, s->bioPrice, s->treatPrice))) return r;
		s->upgradeSteps = times[3];
			for (k = 0; k < WW1_VEHICLES; k++) {
				const uint8_t *e = v + k * WW1_VEHICLE_SIZE;
				UnitStats *st = &s->stats[SIM_VEHICLE + k];
				st->group = SIM_VEHICLE_GROUP; st->hp = (uint16_t)(e[0] | e[1] << 8);
				st->sight = e[3]; st->speed = e[16]; st->melee = e[18]; st->ranged = e[21]; st->delay = e[23];
				st->range = e[26]; st->armour = 0; st->known = 1;   /* the hit takes armour off units only (WW.EXE 0x45c3cc) */
				st->meleeMin = e[17]; st->meleeAdd = e[19]; st->rangedMin = e[20]; st->rangedAdd = e[22];
				s->vehicleSprite[k] = (uint16_t)(e[4] | e[5] << 8);
				for (q = 0; q < 4; q++) s->vehiclePrice[k][q] = (uint16_t)(e[8 + 2 * q] | e[9 + 2 * q] << 8);
				st->price = s->vehiclePrice[k][0];
				{	/* the record's byte 16 is an entry of the work times (WW.EXE 0x436846, 0x42e9c8): time / 2
					 * ticks before the laid-down vehicle is whole, then a stroke every swing plus
					 * max(1, time / 2 / hit points) ticks. A tick is a fiftieth of a second: the Truck's
					 * 600 were seen as 11-13 s. */
					uint32_t tm = e[16] < WW1_TIMES ? times[e[16]] : 1200, d = st->hp ? tm / 2u / st->hp : 1;
					if (d < 1) d = 1;
					s->vehicleWork[k] = (uint16_t)(tm / 2u * SIM_HZ / 50u);
					d = (d * SIM_HZ + 25u) / 50u;
					s->vehicleStroke[k] = (uint16_t)(WORK_SWING + (d < 1 ? 1 : d));
				}
			}
			for (k = 0; k < 2; k++) {                      /* the drones (WW.EXE): 80 hit points, sight 5 and 15 */
				UnitStats *st = &s->stats[SIM_DRONE + k];
				memset(st, 0, sizeof *st);
				st->group = SIM_DRONE_GROUP; st->hp = 80; st->sight = k ? 15 : 5; st->known = 1;
				s->vehicleSprite[6 + k] = (uint16_t)(106 + k);
				for (q = 0; q < 4; q++) s->vehiclePrice[6 + k][q] = s->piecePrice[PIECES + k][q];
				st->price = s->vehiclePrice[6 + k][0];
			}
		}
		for (t = 0; t < WW1_BUILDING_TYPES; t++) s->bstats[t].hp = hp[t];
		for (t = 0; t < WW1_BUILDING_TYPES; t++) {
			const uint8_t *r = b + t * WW1_BUILDING_SIZE;
			BuildingStats *bs = &s->bstats[t];
			bs->h = r[3]; bs->w = r[4]; bs->sprite = r[6];
			bs->price = (uint16_t)(r[10] | r[11] << 8);
			{	/* hit points / 2 steps of work, each the swing plus max(1, time / 2 / hp) (WW.EXE) */
				uint32_t d = r[12] < WW1_TIMES && bs->hp ? times[r[12]] / 2u / bs->hp : 1;
				bs->step = (uint16_t)(WORK_SWING + (d < 1 ? 1 : d));
				bs->need = (uint32_t)(bs->hp + 1) / 2 * bs->step;
			}
		}
	}
	{
		uint8_t l[WW1_LEARN_SIZE], c[WW1_SPELL_SIZE]; int race, k;
		if ((r = ww1ExeSpells(exe, l, c))) return r;
		for (race = 0; race < 4; race++)
			for (k = 0; k < 6; k++) {
				const uint8_t *e = l + race * 54 + k * 9;
				LearnRule *lr = &s->learn[race][k];
				lr->need = (uint32_t)e[0] | (uint32_t)e[1] << 8 | (uint32_t)e[2] << 16 | (uint32_t)e[3] << 24;
				lr->spell = (uint8_t)(e[4] >= 29 ? e[4] - 29 : 0); lr->bit = e[6]; lr->advanced = e[7]; lr->minMana = e[8];
			}
		for (k = 0; k < SIM_SPELLS; k++) {
			const uint8_t *e = c + 18 * k;
			s->spell[k].cost = e[6]; s->spell[k].range = (int8_t)e[7]; s->spell[k].time = (uint16_t)(e[8] | e[9] << 8);
		}
	}
	return 0;
}

/* Seen in the game (docs/formats.md): the walk cycle goes 2, 3, 2, 1, 0, 1 within a direction's
 * four frames, a frame every 4 px (one cycle per square), and frame 2 is the standing pose. After
 * the 20 walk frames come 5 directions x 4 attack frames (20-39), about 3 steps each, then 4
 * frames of falling (40-43), about 10 steps each, the last one the body left on the ground. */
#define WALK_STEP     (4 << 8)
#define ATTACK_FRAME  20
#define DIE_FRAME     40
#define SWING_STEP    3                /* steps per attack frame */
#define SWING_HIT     (2 * SWING_STEP) /* the blow lands as the third frame shows (assumed) */
#define DIE_STEP      10               /* steps per falling frame */
#define BODY_STEPS    (60 * SIM_HZ)    /* how long the body stays before it is gone (not measured) */
/* Creatures whose sets have 48 frames (Rubble Fiend, Slinck Weed) lie low as frame 44 and get up
 * through 45-47, about 8 steps each, when another side's unit comes next to them (seen). */
#define DORMANT_FRAME 44
#define WAKE_STEP     8
#define FACE_STEP     8                /* steps per picture of a dying Countenance (seen: about a quarter second) */
#define GUARD_EVERY   6                /* steps between creatures looking around */
/* Ranged attacks, measured on the Shaman: the bolt appears 1.5 squares out from the shooter and
 * flies about 460 px a second (36 px every 0.08 s), leaving sparks that fade in about 0.3 s. The
 * spark set follows the race: RES.001 266 + race (0 Tha'Roon red, 1 Obblinox white, 2 Eaggra
 * yellow, 3 Shama'Li cyan), seen on each race's mage and on the Shama'Li Disciple. Creatures,
 * heroes and the other units are not seen yet and use the purple set 270. */
#define SHOT_START    (36 << 8)
#define SHOT_SPEED    (15 << 8)        /* per step: 450 px a second */
#define SHOT_TRAIL    2                /* steps between trail sparks */
#define SHOT_SPRITE   266
#define SHOT_OTHER    270

static void event(Sim *s, int kind, int a, int32_t x, int32_t y);
static int launch(Sim *s, Unit *u, int tx, int ty);
static uint16_t shotSprite(int type)       /* unit types 12-51: ten per race, in race order */
{
	return !rules2 && type >= 12 && type < 52 ? (uint16_t)(SHOT_SPRITE + (type - 12) / 10) : SHOT_OTHER;
}

/* War Wind II: taking off and landing show five frames (0x427f30: a counter to 5 and back); how
 * long each stays is ours. In the air a unit's two frames of its direction take turns. */
#define LIFT2_FRAMES 5
#define LIFT2_STEP   3
#define LIFT2_STEPS  (LIFT2_FRAMES * LIFT2_STEP)
#define AIR2_STEP    3
static int liftFrame2(const Unit *u)
{
	int k = u->lift > 0 ? (u->lift - 1) / LIFT2_STEP : (-u->lift - 1) / LIFT2_STEP;
	return k < 0 ? 0 : k >= LIFT2_FRAMES ? LIFT2_FRAMES - 1 : k;
}

static void setFrame(Sim *s, Unit *u)
{
	static const uint8_t base[8] = { 0, 4, 8, 12, 16, 12, 8, 4 }, cycle[6] = { 2, 3, 2, 1, 0, 1 };
	Thing *t = &s->world->thing[u->thing];
	if (!u->animates) return;
	if (rules2 && simIsVehicle(u->type)) {                /* War Wind II (0x49bad0): 5 directions of 2 frames (0-9), the same firing (10-19), 20 the wreck, 21 with nobody in it, 22-31 in the air, 32-36 taking off */
		int n = t->set ? (int)t->set->count : 0, dir = u->facing > 4 ? 8 - u->facing : u->facing;
		if (u->type == 26) dir = 0;                         /* the Burrower: one direction */
		if (simFlies2(s, u->type) && !u->air && !u->lift && dir < 3) dir = 3;   /* a flier's pictures on the ground are of the two directions it lands in (the rest of 0-9 are empty) */
		t->mirror = u->facing > 4;
		if (u->state != UNIT_ALIVE) { t->frame = 20; t->mirror = 0; }
		else if (!u->owner && n > 21) { t->frame = 21; t->mirror = 0; }
		else if (u->lift && n >= 37) { t->frame = (uint16_t)(32 + liftFrame2(u)); t->mirror = 0; }
		else if (u->dig && n >= 27) { t->frame = (uint16_t)(22 + ((u->dig > 0 ? u->dig : -u->dig) - 1) / LIFT2_STEP); t->mirror = 0; }   /* the Burrower going under, and the same backwards coming up (0x49bad0, 0x427f30) */
		else if (u->swing) t->frame = (uint16_t)(10 + dir * 2 + ((u->swing - 1) / SWING_STEP & 1));
		else if (u->air && n >= 32) t->frame = (uint16_t)(22 + dir * 2 + (s->tick / AIR2_STEP & 1));
		else t->frame = (uint16_t)(dir * 2 + (u->nx >= 0 ? (u->walked / WALK_STEP) & 1 : 0));
		return;
	}
	if (rules2 && (u->type == 84 || u->type == 85) && u->state == UNIT_ALIVE && t->set && t->set->count >= 50) {   /* the two satellites (0x428670): 44 on the ground, 45-49 going up, then two frames a direction, four apart */
		int dir = u->facing > 4 ? 8 - u->facing : u->facing;
		t->mirror = 0;
		if (u->lift) t->frame = (uint16_t)(45 + liftFrame2(u));
		else if (!u->air) t->frame = 44;
		else { t->frame = (uint16_t)(dir * 4 + (s->tick / AIR2_STEP & 1)); t->mirror = u->facing > 4; }
		return;
	}
	if (rules2 && (u->air || u->lift) && u->state == UNIT_ALIVE && !u->swing && t->set && t->set->count >= 59) {   /* a being in the air (0x428670): 44-53 by direction, 54-58 taking off */
		int dir = u->facing > 4 ? 8 - u->facing : u->facing;
		if (u->lift) { t->frame = (uint16_t)(54 + liftFrame2(u)); t->mirror = 0; }
		else { t->frame = (uint16_t)(44 + dir * 2 + (s->tick / AIR2_STEP & 1)); t->mirror = u->facing > 4; }
		return;
	}
	if (simIsVehicle(u->type)) {                          /* 5 directions of 4 frames, the west mirrored; 20 the wreck */
		if (u->state != UNIT_ALIVE) { t->frame = 20; t->mirror = 0; return; }
		/* each direction's four pictures (seen in the sprites: the Truck's): 0 as it stands with
		 * someone aboard (hatch and lamps lit), 1 the same a step on (driving), 2 with nobody aboard
		 * (hatch and lamps dark), 3 its attack (the ram out). */
		if (u->type == SIM_VEHICLE + 5) t->frame = (uint16_t)(base[u->facing] + (u->walked / WALK_STEP) % 4);   /* the Mondra Harth: a beast, its pictures not looked at */
		else if (u->swing) t->frame = (uint16_t)(base[u->facing] + 3);
		else if (!simPassengers(u) && !u->ferry) t->frame = (uint16_t)(base[u->facing] + 2);
		else t->frame = (uint16_t)(base[u->facing] + (u->walked / WALK_STEP & 1));
		t->mirror = u->facing > 4;
		return;
	}
	if (u->recruit && u->owner && u->state == UNIT_ALIVE && t->set && t->set->count == 45) {   /* waiting in the Inn: a rider's set has a 45th picture, the rider on foot (the mercenaries', and some heroes') */
		t->frame = 44; t->mirror = 0;
		return;
	}
	if (u->dormant || u->waking) {
		t->frame = (uint16_t)(DORMANT_FRAME + (u->dormant ? 0 : 1 + (u->waking - 1) / WAKE_STEP));
		t->mirror = 0;
		return;
	}
	if (u->state != UNIT_ALIVE) {
		int k = u->dead / DIE_STEP;
		t->frame = (uint16_t)(DIE_FRAME + (k > 3 ? 3 : k));
	} else if (u->swing)
		t->frame = (uint16_t)(ATTACK_FRAME + base[u->facing] + (u->swing - 1) / SWING_STEP % 4);
	else
		t->frame = (uint16_t)(base[u->facing] + cycle[(u->walked / WALK_STEP) % 6]);
	t->mirror = u->facing > 4;
}

static int facingOf(int32_t dx, int32_t dy)
{
	/* 8 directions; a step is straight when one axis is under half the other */
	int sx = dx > 0 ? 1 : dx < 0 ? -1 : 0, sy = dy > 0 ? 1 : dy < 0 ? -1 : 0;
	int32_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
	if (ay * 2 < ax) sy = 0;
	if (ax * 2 < ay) sx = 0;
	static const int8_t map[3][3] = { { 7, 0, 1 }, { 6, -1, 2 }, { 5, 4, 3 } };   /* [sy+1][sx+1] */
	return map[sy + 1][sx + 1];
}

/* Turns u toward (dx, dy); on its own square (-1) it keeps its facing. */
static void faceTo(Unit *u, int32_t dx, int32_t dy) { int f = facingOf(dx, dy); if (f >= 0) u->facing = (uint8_t)f; }

int simSpeedPerTick(const Sim *s, const Unit *u)
{
	/* Measured: speed 7 walks 49 px/s, speeds 9 and 10 both about 74 px/s, i.e. about 12.3 px/s
	 * per level above 3. The help: off-road at most 9, rock road +1 (at most 9), paved road +2 (at
	 * most 10), forest -1 except for the Eaggra. Provisional until more units are timed. */
	const World *w = s->world;
	int level = s->stats[u->type].speed + !!(u->bio & SIM_BIO_SPEED) - !!(u->bio & SIM_BIO_RESILIENCE), cap = 9;   /* help: Speed +1, Resilience -1 */
	if (u->effect == EFF_BOIL || u->effect == EFF_QUEST || u->effect == EFF_GROUNDFRIEND) level++;
	if (simCrying(s, u)) level++;                        /* the Battle Cry: +1 speed (the help) */   /* WW.EXE: +2 of its speed points, a road's +2 (one level here) */
	int gx = u->nx >= 0 ? u->nx : u->sx, gy = u->nx >= 0 ? u->ny : u->sy;     /* the square it walks into */
	uint8_t g = w->ground[gy * w->gw + gx];
	if (rules2) {
		if (u->fx2 & FX2_SPIRIT) level++;                   /* Great Earth Spirit (0x425a50) */
		if (u->berserk) level++;                            /* Berserk (the same routine) */
		/* WARWIND2.EXE 0x432a70: the type's speed number, changed by the ground under the unit for
		 * the three kinds of mover that walk or drive (exactly 1 normal, 2 roadster, 4 off-road):
		 * in the trees normal -2, off-road +1; in the bush normal -1, roadster -2; in the open
		 * roadster -1, off-road -2; and on a road piece, on top of that, normal +1, roadster +3,
		 * off-road -3. Never under 2. The game then takes its steps a square from a table
		 * (0x4b7b40: 24, 24, 12, 8, 6, 4, 3, 2 and 2 from 7 up); here a number is still one of the
		 * engine's levels (its speed + 2, 12.3 pixels a second each), which is ours. */
		int mv = s->stats[u->type].move;
		if ((mv == WW2_MOVE_NORMAL || mv == WW2_MOVE_ROADSTER || mv == WW2_MOVE_OFFROAD) && !(u->fx2 & FX2_PATH)) {   /* Pathfinder: none of it (0x433395) */
			if (g & GROUND_FOREST) level += mv == WW2_MOVE_NORMAL ? -2 : mv == WW2_MOVE_OFFROAD ? 1 : 0;
			else if (bush2(w, gy * w->gw + gx)) level += mv == WW2_MOVE_NORMAL ? -1 : mv == WW2_MOVE_ROADSTER ? -2 : 0;
			else level += mv == WW2_MOVE_ROADSTER ? -1 : mv == WW2_MOVE_OFFROAD ? -2 : 0;
			if (g & GROUND_ROCKROAD) level += mv == WW2_MOVE_NORMAL ? 1 : mv == WW2_MOVE_ROADSTER ? 3 : -3;
		}
	}
	else if (g & GROUND_PAVED) { level += 2; cap = 10; }
	else if (g & GROUND_ROCKROAD) level += 1;
	else if ((g & GROUND_FOREST) && !rules2 && !(u->type >= 32 && u->type <= 41)) level -= 1;
	if (rules2 && !(u->fx2 & FX2_PATH)) level -= starved2(s, u);                 /* WARWIND2.EXE 0x432a70 takes 2 off its walking step for each; one level here (assumed) */   /* 32-41: Eaggra */
	if (level > cap) level = cap;
	if (level < 4) level = 4;
	if (!rules2 && u->ring == 1 && !simIsVehicle(u->type)) level = 4;   /* three to five squares from an Ionic Brakus: its slowest (WW.EXE 0x4394f5 forces a field of the unit to its floor; that it is the speed is taken from what players see) */
	return (level - 3) * 105;                           /* 12.3 px/s * 256 / 30 steps */
}

static uint32_t rnd(Sim *s, uint32_t n);
#define BRIDGE_HP 50                     /* a bridge piece (WW.EXE) */
static void dropAll(Sim *s, Unit *u);
static void scatter18(Sim *s, const Unit *leader);
#define unroam(u) do { if ((u)->roam & 0x80) (u)->roam = 0; } while (0)   /* a new order ends Explore (not a map's own wander instruction) */
static int needsKeys26(const Sim *s, const Unit *u, const Unit *v);
static int putDown(Sim *s, int k, int sx, int sy, int facing);
static void groundItem2(Sim *s, int x, int y, int kind, int amt);
static int armed(const Sim *s, const Unit *u);
static int busy(const Unit *u);
static int skill2(const Sim *s, const Unit *u, int k);
static int tame2(Sim *s, Unit *u, Unit *v);
static void earthEnd2(Sim *s, Unit *v);
static void fxEnd2(Sim *s, Unit *v);
static void stopAll2(Unit *u);
static int cheb(int ax, int ay, int bx, int by);
static int canStand(const World *w, const Unit *u, int x, int y);

/* War Wind's Truck and Cruiser hold two squares by two, (sx, sy) the top left one: read from the
 * running game's grid (0x4f1f28), 2026-12-24, at rest and at every step of a drive, and a truck
 * sent where its four squares do not fit stops where they last did. The Barge and the Ferry too
 * (their own stand rules, canStand): 0x43c0ac gives every vehicle size 2. */
/* War Wind: two squares by two, the square it stands on the top left one: the vehicles (0x43c0ac), and of the
 * beings the Countenance, type 2 (0x424fa8 clears a square of whatever holds it: a being of type 2 holds
 * x..x+1, y..y+1 as a vehicle does; the loader, 0x447058, lays it down by the vehicles' routine 0x43b77c). */
static int big(const Unit *u) { return !rules2 && ((u->type >= SIM_VEHICLE && u->type <= SIM_VEHICLE + 3) || u->type == 2); }
int simBig(const Unit *u) { return big(u); }

/* How many squares (x, y) is from the square(s) v holds: 0 on them. */
static int gapTo(const Unit *v, int x, int y)
{
	int e = big(v), dx = x < v->sx ? v->sx - x : x > v->sx + e ? x - v->sx - e : 0, dy = y < v->sy ? v->sy - y : y > v->sy + e ? y - v->sy - e : 0;
	return dx > dy ? dx : dy;
}

/* u takes the square(s) it holds when it stands at (x, y); free: only those nobody has. */
static void hold(Sim *s, const Unit *u, int x, int y, int free)
{
	const World *w = s->world;
	uint16_t me = (uint16_t)(u - s->unit + 1);
	int e = big(u), i, j;
	for (j = 0; j <= e; j++)
		for (i = 0; i <= e; i++)
			if (x + i < w->gw && y + j < w->gh && (!free || !s->occ[(y + j) * w->gw + x + i])) s->occ[(y + j) * w->gw + x + i] = me;
}

/* Who else holds a square u would hold standing at (x, y): 1 + the unit, one that stands still
 * before one that walks; 0 if nobody. */
static uint16_t otherOn(const Sim *s, const Unit *u, int x, int y)
{
	const World *w = s->world;
	uint16_t me = (uint16_t)(u - s->unit + 1), o, r = 0;
	int e = big(u), i, j;
	for (j = 0; j <= e; j++)
		for (i = 0; i <= e; i++) {
			if (x + i >= w->gw || y + j >= w->gh || !(o = s->occ[(y + j) * w->gw + x + i]) || o == me) continue;
			if (!s->unit[o - 1].npath) return o;
			if (!r) r = o;
		}
	return r;
}
static void setMover2(const Sim *s, Unit *u);
static int fly2(Sim *s, Unit *u);
static int burrow2(Sim *s, Unit *u);
static void unload2(Sim *s, Unit *v);
static void animal2(Sim *s, Unit *u);
static int riderOut2(Sim *s, const Unit *v, Unit *p)       /* War Wind II: off a lost vehicle; 0 when there is no square for it */
{
	World *w = s->world; int r, cx, cy, x = -1, y = -1, best = 1 << 30;
	int vi = (int)(v - s->unit) + 1;
	p->swims = 0;
	for (r = 0; r <= 2 && x < 0; r++)
		for (cy = v->sy - r; cy <= v->sy + r; cy++)
			for (cx = v->sx - r; cx <= v->sx + r; cx++) {
				int d, o;
				if (cx < 0 || cy < 0 || cx >= w->gw || cy >= w->gh || !canStand(w, p, cx, cy)) continue;
				o = s->occ[cy * w->gw + cx];
				if (o && o != vi) continue;                    /* the wreck's own squares are free now */
				d = abs(cx - v->sx) + abs(cy - v->sy);
				if (d < best) { best = d; x = cx; y = cy; }
			}
	if (x < 0) return 0;
	p->sx = (int16_t)x; p->sy = (int16_t)y; p->nx = p->ny = -1; p->npath = 0; p->job = JOB_NONE; p->target = 0;
	p->x = (x * WORLD_SQ) << 8; p->y = (y * WORLD_SQ) << 8;
	s->occ[y * w->gw + x] = (uint16_t)((p - s->unit) + 1);
	w->thing[p->thing].x = x * WORLD_SQ; w->thing[p->thing].y = y * WORLD_SQ; w->thing[p->thing].hidden = 0;
	return 1;
}
static void newItem(Sim *s, int x, int y, int kind, int amt);
static void pickUp(Sim *s, Unit *u);
static int grantDiscovery(Sim *s, Unit *u);
static void take(Sim *s, Unit *u);
static void takeSpot(const Sim *s, const Unit *u, int x, int y, int *tx, int *ty);

static void getIn(Sim *s, Unit *p, int vi);
static void board(Sim *s, Unit *u);
static int unloadAll(Sim *s, Unit *v);
static void walkToVehicle(Sim *s, Unit *u, const Unit *v);

/* War Wind's vehicles: in the pictures with someone aboard the hatch's eight slices are holes
 * (colour 0 inside the picture), and the game shows them bright red (seen in the original with
 * one rider, Tha'Roon 4's truck, 2026-12-22, and in a player's screenshot: #F80000, all eight).
 * Ours: holes of 3-12 pixels closed in by the picture, four or more close together, are made
 * that red in the set itself, once (the pictures with nobody aboard have none). The colour is
 * the owner's: player 2's truck showed them purple (#804C90) with one rider and the same with
 * two (seen in the original, Maze of Ruin, 2026-12-25), so the count aboard is not shown. The
 * pixels are noted in the world, which hands the drawing a copy in the owner's colour (RES.001
 * 173's eight: red, purple, blue, green, yellow, cyan, pink, light green). */
static void lightHatches(World *w, const D3gr *set)
{
	int f, i, red = 1; long bd = -1;
	if (!set) return;
	for (i = 1; i < 256; i++) {
		long dr = w->palette[3 * i] - 248, dg = w->palette[3 * i + 1], db = w->palette[3 * i + 2], d = dr * dr + dg * dg + db * db;
		if (bd < 0 || d < bd) { bd = d; red = i; }
	}
	for (f = 0; f < set->count; f++) {
		D3grFrame *fr = &set->frame[f];
		int fw = fr->w, fh = fr->h, n = fw * fh, head, tail, k;
		uint8_t *px = (uint8_t *)fr->pixels, *mark; int *q;
		if (!px || n <= 0 || !(mark = calloc((size_t)n, 1))) continue;
		if (!(q = malloc((size_t)n * sizeof *q))) { free(mark); continue; }
		head = tail = 0;                                   /* 1: colour 0 that reaches the frame's edge */
		for (k = 0; k < n; k++) {
			int x = k % fw, y = k / fw;
			if ((x == 0 || y == 0 || x == fw - 1 || y == fh - 1) && !px[k]) { mark[k] = 1; q[tail++] = k; }
		}
		while (head < tail) {
			int c = q[head++], x = c % fw, y = c / fw, d;
			static const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
			for (d = 0; d < 4; d++) {
				int X = x + dx[d], Y = y + dy[d], j = Y * fw + X;
				if (X >= 0 && Y >= 0 && X < fw && Y < fh && !px[j] && !mark[j]) { mark[j] = 1; q[tail++] = j; }
			}
		}
		{                                                  /* each closed-in hole of 3-12 pixels; a hatch is at least four of them close together */
			int hx[64], hy[64], hk[64], nh = 0, a, b2, nOff = 0;
			uint16_t off[768];
			for (k = 0; k < n && nh < 64; k++) {
				int c, d, sx2 = 0, sy2 = 0;
				if (px[k] || mark[k]) continue;
				head = tail = 0; mark[k] = 2; q[tail++] = k;
				while (head < tail) {
					int x, y;
					static const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
					c = q[head++]; x = c % fw; y = c / fw; sx2 += x; sy2 += y;
					for (d = 0; d < 4; d++) {
						int X = x + dx[d], Y = y + dy[d], j = Y * fw + X;
						if (X >= 0 && Y >= 0 && X < fw && Y < fh && !px[j] && !mark[j]) { mark[j] = 2; q[tail++] = j; }
					}
				}
				if (tail >= 3 && tail <= 12) { hx[nh] = sx2 / tail; hy[nh] = sy2 / tail; hk[nh] = k; nh++; }
			}
			for (a = 0; a < nh; a++) {
				int near = 0, c, d;
				for (b2 = 0; b2 < nh; b2++) near += b2 != a && abs(hx[b2] - hx[a]) <= 9 && abs(hy[b2] - hy[a]) <= 9;
				if (near < 3) continue;
				head = tail = 0; px[hk[a]] = (uint8_t)red; q[tail++] = hk[a];   /* fill it */
				if (n <= 65535 && nOff < 768) off[nOff++] = (uint16_t)hk[a];
				while (head < tail) {
					int x, y;
					static const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
					c = q[head++]; x = c % fw; y = c / fw;
					for (d = 0; d < 4; d++) {
						int X = x + dx[d], Y = y + dy[d], j = Y * fw + X;
						if (X >= 0 && Y >= 0 && X < fw && Y < fh && !px[j] && mark[j] == 2) { px[j] = (uint8_t)red; q[tail++] = j; if (n <= 65535 && nOff < 768) off[nOff++] = (uint16_t)j; }
					}
				}
				free(fr->runs); fr->runs = NULL;
			}
			if (nOff) worldHatch(w, set, f, off, nOff);
		}
		free(q); free(mark);
	}
}

int simInit(Sim *s, World *w, const char *exe)
{
	int nPlace = 0;                                     /* War Wind II's hero places so far */
	int i, n = 0, t;
	simPathsForget();                                   /* another game: nothing kept about the last one's land */
	memset(s, 0, sizeof *s);
	memset(s->hitChance, w->game == 2 ? 65 : 70, sizeof s->hitChance);
	s->mission = -1;
	s->world = w;
	for (t = 0; t < 256; t++) { s->stats[t].hp = 50; s->stats[t].speed = 7; s->stats[t].range = 1; }
	for (t = 0; t < SIM_BUILDING_TYPES; t++) { s->bstats[t].w = s->bstats[t].h = 3; s->bstats[t].need = 9 * BUILD_STEPS; s->bstats[t].hp = 500; s->bstats[t].step = 11; }
	rules2 = w->game == 2; memset(vehicle2, 0, sizeof vehicle2);
	if (exe && (w->game == 2 ? loadStats2(s, exe) : loadStats(s, exe))) fprintf(stderr, "rtsigh: no unit table in %s, using placeholder stats\n", exe);
	if (w->game != 2) { int k; for (k = 0; k < 5; k++) if (s->vehicleSprite[k]) lightHatches(w, worldSet(w, 0, s->vehicleSprite[k])); }   /* not the Mondra Harth, a beast */
	s->rng = 0x5eed1234u;
	for (i = 0; i < w->nThing; i++) if (w->thing[i].kind == THING_UNIT || (w->thing[i].kind == THING_VEHICLE && w->thing[i].type < 6)) n++;
	s->capUnit = n + SIM_SPARE_UNITS;
	s->unit = calloc((size_t)s->capUnit, sizeof *s->unit);
	s->btimer = calloc((size_t)w->capThing, sizeof *s->btimer);
	s->bhp = calloc((size_t)w->capThing, sizeof *s->bhp);
	s->item = calloc((size_t)w->capThing, 1);
	s->itemAmt = calloc((size_t)w->capThing, sizeof *s->itemAmt);
	for (i = 0; i < SIM_HERO_PLACES; i++) s->heroX[i] = s->heroY[i] = -1;
	s->occ = calloc((size_t)w->gw * w->gh, sizeof *s->occ);
	s->left = calloc((size_t)w->gw * w->gh, 1);
	s->detect = calloc((size_t)9 * w->gw * w->gh, 1);
	if (!s->unit || !s->occ || !s->detect || !s->left || !s->btimer || !s->bhp || !s->item || !s->itemAmt) return -1;
	for (i = 0; i < w->nThing; i++) {                     /* items lying on the map (WW.EXE's loader) */
		Thing *t = &w->thing[i];
		if (t->kind != THING_FEATURE || t->type > 8) continue;
		s->item[i] = (uint8_t)(t->type + 3);
		if (t->type == 0) s->itemAmt[i] = (uint16_t)(100 + rnd(s, 200));
		else if (t->type == 2) s->itemAmt[i] = (uint16_t)(1 + rnd(s, 2));
		else if (s->item[i] == ITEM_SCROLL && !(t->x / WORLD_SQ == 23 && t->y / WORLD_SQ == 179) && !(t->x / WORLD_SQ == 1 && t->y / WORLD_SQ == 73))
			s->item[i] = (uint8_t)(rnd(s, 100) > 50 ? ITEM_RESEARCHSCROLL : ITEM_SPELLSCROLL);   /* but the missions' own documents (Obblinox 4, Eaggra 8) */
	}
	if (w->game == 2) for (i = 0; i < w->nThing; i++) {   /* War Wind II's: the loader made the frame the kind */
		const Thing *t = &w->thing[i];
		if (t->type == WORLD_WW2_ITEM && (t->kind == THING_FEATURE || t->kind == THING_GONE) && t->frame < ITEM2_KINDS) s->item[i] = (uint8_t)(t->frame + 1);
	}
	for (i = 0; i < w->nThing; i++) if (w->thing[i].kind == THING_BUILDING && w->thing[i].type < SIM_BUILDING_TYPES) s->bhp[i] = s->bstats[w->thing[i].type].hp;
	for (i = 0; i < w->nThing; i++) if (isWall(&w->thing[i])) s->bhp[i] = WALL_HP;
	for (i = 0; i < w->nThing; i++)                       /* the maps' own mines, armed (frame 0) */
		if (w->thing[i].kind == THING_WALL && w->thing[i].type == PIECE_MINE && !w->thing[i].frame) w->ground[(w->thing[i].y / WORLD_SQ) * w->gw + w->thing[i].x / WORLD_SQ] |= GROUND_MINE;
	for (i = 0; i < w->nThing; i++) if (w->thing[i].kind == THING_BRIDGE) s->bhp[i] = BRIDGE_HP;
	if (rules2) for (i = 0; i < w->nThing; i++) {         /* War Wind II's mines and alarms set on the map */
		const Thing *t = &w->thing[i];
		if (t->kind != THING_WALL) continue;
		if (t->type == WW2_TRIP) w->ground[(t->y / WORLD_SQ) * w->gw + t->x / WORLD_SQ] |= GROUND_MINE;
		if (t->type == WW2_ALARM) s->bhp[i] = ALARM2_HP;
		if (t->type == WW2_BARRICADE) s->bhp[i] = BARRICADE2_HP;
		if (t->type == WW2_FENCE) s->bhp[i] = FENCE2_HP;
	}
	if (rules2) for (i = 0; i < w->nThing; i++) if (w->thing[i].kind == THING_BRIDGE) s->bhp[i] = w->thing[i].type == WW2_CONTROL ? CONTROL2_HP : BRIDGE2_HP;
	for (i = 0; i < w->nThing; i++) {                     /* a building blocks its whole footprint: the map names one object a square, */
		const Thing *t = &w->thing[i];                    /* and under the Eaggra 2 depot that is the weapons stored there, not the depot */
		int x, y;
		if (t->kind != THING_BUILDING || t->type >= SIM_BUILDING_TYPES) continue;
		for (y = t->y / WORLD_SQ; y < t->y / WORLD_SQ + s->bstats[t->type].h && y < w->gh; y++)
			for (x = t->x / WORLD_SQ; x < t->x / WORLD_SQ + s->bstats[t->type].w && x < w->gw; x++) { w->blocked[y * w->gw + x] = 1; simPathsForget(); }
	}
	for (i = 0; i < w->gw * w->gh; i++) {                 /* loads in each source (assumed) */
		if (w->ground[i] & GROUND_CRYSTAL) s->left[i] = CRYSTAL_LOADS;   /* frames 6 and 7 block, the debris 8-11 does not (world_ww1.c) */
		else if (w->ground[i] & GROUND_FOREST) s->left[i] = rules2 ? 1 : FOREST_LOADS;   /* War Wind II: a tree is one load (WARWIND2.EXE 0x429780) */
	}
	if (rules2) for (i = 1; i <= 8; i++) {
		s->resources[i] = w->startResources[i]; s->supplies[i] = w->startSupplies[i]; s->butanium[i] = w->startButanium[i];
		s->influence[i] = w->startInfluence[i] > INFLUENCE_MAX ? INFLUENCE_MAX : w->startInfluence[i];
	}
	for (i = 0; i < w->nThing; i++) {
		Thing *th = &w->thing[i];
		Unit *u;
		if (!rules2 && th->kind == THING_UNIT && th->type == 6 && th->owner < 90) { th->kind = THING_VEHICLE; th->type = 5; }   /* a map's Mondra Harth becomes the vehicle of that name (WW.EXE 0x44732c) */
		if (th->kind == THING_VEHICLE && th->type < 6) {     /* a vehicle: a unit with the vehicle table's stats and sprite */
			const D3gr *set = worldSet(w, 0, s->vehicleSprite[th->type]);
			if (set) { th->set = set; th->frame = 0; }
			th->kind = THING_UNIT; th->type = (uint8_t)(SIM_VEHICLE + th->type);
		}
		/* War Wind II, maps 17, 29, 38 and 42: a vehicle with a hero place's number beside that place. The game
		 * (0x480240) gives it to the kept unit that comes in there and leaves it nobody's otherwise; here it is
		 * the person's, player 1 in every mission, and the units come on foot (ours) */
		if (rules2 && th->kind == THING_UNIT && th->owner >= 90 && s->stats[th->type].cls == 2) th->owner = 1;
		if (th->kind == THING_UNIT && th->owner >= 90) {    /* owner 90+k: place k for a hero from the Hall (WW.EXE fills them in order and deletes the rest). War Wind II: the places in the map's own order, whatever their numbers (0x459900 walks the objects; map 42's are 92-96) */
			int k = rules2 ? nPlace++ : th->owner - 90;
			if (k < SIM_HERO_PLACES) { s->heroX[k] = (int16_t)(th->x / WORLD_SQ); s->heroY[k] = (int16_t)(th->y / WORLD_SQ); }
			th->kind = THING_GONE; continue;
		}
		if (th->kind != THING_UNIT) continue;
		if (w->game == 2 && th->owner == 11 && s->stats[th->type].group == 11) th->owner = 0;   /* War Wind II's wild creatures are side 11's, with the villagers: nobody's here, so that they fight and are fought as War Wind's (assumed) */
		u = &s->unit[s->nUnit++];
		u->thing = i; u->type = th->type; u->owner = th->owner;
		u->hp = s->stats[u->type].hp;
		if (!rules2 && simIsVehicle(u->type)) u->hp &= 0xff;   /* the original keeps a vehicle's hit points in a byte (0x446f81): the Mondra Harth's 400 start as 144, the others fit */
		if (w->game == 2) { u->stance = th->stance & 3; u->must = th->must; u->note = th->note; u->sells = th->sells; }
		newMage(s, u);
		u->x = th->x << 8; u->y = th->y << 8;
		u->sx = (int16_t)(th->x / WORLD_SQ); u->sy = (int16_t)(th->y / WORLD_SQ); u->nx = u->ny = -1;
		if (s->occ[u->sy * w->gw + u->sx]) s->stacked = 1;
		s->occ[u->sy * w->gw + u->sx] = (uint16_t)(s->nUnit);       /* 1 + index */
		u->swims = (w->ground[u->sy * w->gw + u->sx] & GROUND_WATER) != 0;
		if (w->game != 2 && u->type == SIM_VEHICLE + 1) u->swims = 1;   /* a Barge across the shore, its top left square on land */
		if (w->game == 2) {                               /* War Wind II: by how the type moves; hovercraft cross land and water alike, flyers anything (they still hold a square: no two levels yet) */
			u->air = th->air && simFlies2(s, u->type);
			setMover2(s, u);
		} else
		if (u->type == SIM_VEHICLE + 2) u->amphib = 1, u->swims = 0;   /* the Cruiser goes over land and water (help) */
		/* Sprite sets of 44 frames or more, units' and most creatures': walk, attack and fall
		 * frames for 5 directions, N, NE, E, SE, S; the west side is the east side mirrored. Seen
		 * in the game: they start facing east. Other creatures' sets are not understood yet. */
		u->animates = th->set && (th->set->count >= 44 || (simIsVehicle(u->type) && th->set->count >= 21));
		u->dormant = u->animates && th->set->count >= 48 && s->stats[u->type].group == 11;
		if (rules2 && u->type != 6 && u->type != 7) u->dormant = 0;   /* War Wind II: other creatures' sets have 48 frames too (the Bonca Fledgling's, the Ionic Brakus's);
		                                                                 only the Rubble Fiend and the Slink Weed lie low, as in War Wind 1 (assumed: the game's code for it not read) */
		u->facing = 2; u->walked = 0;                       /* standing: frame 8 + 2 */
		if (simIsVehicle(u->type)) u->facing = 0;           /* vehicles: the map's frame, 0 or 1 on every campaign map: facing north */
		if (!rules2 && u->type == SIM_VEHICLE + 3) u->ferry = (uint8_t)(1 + (th->frame == 1 ? 2 : 0));   /* the Ferry (WW.EXE 0x43c590): frame 1 sails east first, else north; under way from the start */
		if (u->ferry && u->owner) { u->owner = 0; w->thing[u->thing].owner = 0; }   /* ours: a Ferry a map gives to a side (one on Confluence) is nobody's like the rest, or only that side could ever ride it; the game empties one of its owner when its riders leave (0x43bebc) */
		if (rules2 && th->face) u->facing = (uint8_t)(th->face - 1);   /* War Wind II's maps say which way (the game's frame routines go by it) */
		setFrame(s, u);
		if (u->owner >= 1 && u->owner <= 8 && s->stats[u->type].group != 11) s->clan[u->owner]++;   /* creatures aside */
		if (w->blocked[u->sy * w->gw + u->sx]) {          /* starts in a building: inside it, free to walk out */
			int j;
			for (j = 0; j < w->nThing; j++) {
				const Thing *b = &w->thing[j];
				int bx = b->x / WORLD_SQ, by = b->y / WORLD_SQ;
				if (b->kind != THING_BUILDING || b->type >= SIM_BUILDING_TYPES) continue;
				if (u->sx < bx || u->sy < by || u->sx >= bx + s->bstats[b->type].w || u->sy >= by + s->bstats[b->type].h) continue;
				u->in[0] = (int16_t)bx; u->in[1] = (int16_t)by;
				u->in[2] = (int16_t)(bx + s->bstats[b->type].w); u->in[3] = (int16_t)(by + s->bstats[b->type].h);
				break;
			}
		}
	}
	if (rules2) {                                       /* each player's side: the side most of its units and buildings are of */
		int cntS[9][5], p, k;
		memset(cntS, 0, sizeof cntS);
		for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner >= 1 && s->unit[i].owner <= 8) cntS[s->unit[i].owner][simSide2(s->unit[i].type)]++;
		for (i = 0; i < w->nThing; i++) if (w->thing[i].kind == THING_BUILDING && w->thing[i].owner >= 1 && w->thing[i].owner <= 8) cntS[w->thing[i].owner][simBuildingSide2(w->thing[i].type)]++;
		for (p = 1; p <= 8; p++) { s->side2[p] = 0; for (k = 1; k <= 4; k++) if (cntS[p][k] > (s->side2[p] ? cntS[p][s->side2[p]] : 0)) s->side2[p] = (uint8_t)k; }
	}
	for (i = 0; i < s->nUnit; i++) {                      /* units placed on a vehicle's square start aboard it (Eaggra 2's barges) */
		Unit *v = &s->unit[i]; int j;
		if (!simIsVehicle(v->type) || w->game == 2) continue;
		for (j = 0; j < s->nUnit && simPassengers(v) < SIM_CARGO; j++) {
			Unit *p = &s->unit[j];
			int wet = p->type >= 12 && p->type < 72 && (w->ground[p->sy * w->gw + p->sx] & GROUND_WATER);   /* a race unit on the water by it: aboard, whoever's (map 80) */
			if (j == i || simIsVehicle(p->type) || p->state != UNIT_ALIVE || (p->owner != v->owner && !wet) || gapTo(v, p->sx, p->sy) > 1) continue;
			getIn(s, p, i);
		}
		hold(s, v, v->sx, v->sy, 1);                       /* the squares of its that nobody stands on */
	}
	if (w->carrier)                                     /* War Wind II: the map says who sits in which vehicle or on which mount */
		for (i = 0; i < s->nUnit; i++) {
			Unit *p = &s->unit[i]; int j, c = w->carrier[p->thing];
			if (c < 0) continue;
			for (j = 0; j < s->nUnit && s->unit[j].thing != c; j++) ;
			if (j == s->nUnit || j == i || s->unit[j].state != UNIT_ALIVE) continue;
			getIn(s, p, j);
			s->occ[s->unit[j].sy * w->gw + s->unit[j].sx] = (uint16_t)(j + 1);
		}
	if (w->carrier)                                     /* and who starts with which thing in hand */
		for (i = 0; i < w->nThing; i++) {
			int j, k, c = w->carrier[i];
			if (!s->item[i] || w->thing[i].kind != THING_GONE) continue;
			if (c < 0) { s->item[i] = 0; continue; }       /* hidden on the map and in nobody's hands: not there */
			for (j = 0; j < s->nUnit && s->unit[j].thing != c; j++) ;
			for (k = 0; j < s->nUnit && k < SIM_SLOTS && s->unit[j].item[k]; k++) ;
			if (j < s->nUnit && k < SIM_SLOTS) s->unit[j].item[k] = (uint16_t)(i + 1);
			else s->item[i] = 0;                            /* nobody's: gone */
		}
	return 0;
}

static void stealthForget(const uint8_t *buf);
void simFree(Sim *s) { simPathsForget(); stealthForget(s->detect); free(s->unit); free(s->occ); free(s->detect); free(s->left); free(s->btimer); free(s->bhp); free(s->item); free(s->itemAmt); memset(s, 0, sizeof *s); }

/* ---- paths: A* over squares, 8 directions, no cutting past blocked corners ---- */

/* War Wind: a race building is entered and left by its door, a square of its bottom row (WW.EXE's
 * building records, +3 and +5; 0x441eb8 leads a unit to it). The rest of the footprint's rim is
 * wall. Whether (x, y), inside the footprint `box`, is such a wall square. */
static int wall1(const World *w, const int16_t *box, int x, int y)
{
	int i;
	if (rules2 || (x > box[0] && y > box[1] && x < box[2] - 1 && y < box[3] - 1)) return 0;
	for (i = 0; i < w->nBuilding; i++) {
		const Thing *t = &w->thing[w->building[i]];
		if (t->kind != THING_BUILDING || t->type >= 24 || t->x / WORLD_SQ != box[0] || t->y / WORLD_SQ != box[1]) continue;
		return x != box[0] + door1[t->type][0] || y != box[1] + door1[t->type][1];
	}
	return 0;                                           /* nothing stands there (yet) */
}

static int canStand1(const World *w, const Unit *u, int x, int y)
{
	if (x < 0 || y < 0 || x >= w->gw || y >= w->gh) return 0;
	if (u->swims) return (w->ground[y * w->gw + x] & GROUND_WATER) != 0;
	if (u->amphib == 2) return 1;                       /* a flyer: over anything */
	if (u->amphib && (w->ground[y * w->gw + x] & GROUND_WATER)) return 1;
	if (rules2 && (w->ground[y * w->gw + x] & GROUND_WATER)) return 0;   /* War Wind II's water is not in `blocked`: a bridge's squares are not water while it is there */
	if (!rules2 && outdoor1[u->type] && !u->recruit) return !w->blocked[y * w->gw + x];   /* never into a building (0x425568) */
	if (u->in[2] && x >= u->in[0] && y >= u->in[1] && x < u->in[2] && y < u->in[3]) return !wall1(w, u->in, x, y) || (x == u->sx && y == u->sy);   /* walking in or out of a building, by its door */
	if (u->out[2] && x >= u->out[0] && y >= u->out[1] && x < u->out[2] && y < u->out[3]) return !wall1(w, u->out, x, y) || (x == u->sx && y == u->sy);   /* or out of the one before */
	return !w->blocked[y * w->gw + x];
}

static int canStand(const World *w, const Unit *u, int x, int y)   /* with (x, y) the top left of what it holds */
{
	if (!rules2 && u->type == SIM_VEHICLE + 1) {        /* the Barge (WW.EXE 0x43cae4): at least two of its four squares water, the others ground with nothing on it, so it lies across a shore */
		int i, water = 0;
		if (x < 0 || y < 0 || x + 1 >= w->gw || y + 1 >= w->gh) return 0;
		for (i = 0; i < 4; i++) {
			int k = (y + (i >> 1)) * w->gw + x + (i & 1);
			if (w->ground[k] & GROUND_WATER) water++;
			else if (w->blocked[k]) return 0;
		}
		return water >= 2;
	}
	if (!rules2 && u->type == SIM_VEHICLE + 3) {        /* the Ferry (0x43cae4, mode -1): all four squares, water or ground with nothing on it (its test does not ask for water) */
		int i;
		if (x < 0 || y < 0 || x + 1 >= w->gw || y + 1 >= w->gh) return 0;
		for (i = 0; i < 4; i++) {
			int k = (y + (i >> 1)) * w->gw + x + (i & 1);
			if (!(w->ground[k] & GROUND_WATER) && w->blocked[k]) return 0;
		}
		return 1;
	}
	if (big(u)) return canStand1(w, u, x, y) && canStand1(w, u, x + 1, y) && canStand1(w, u, x, y + 1) && canStand1(w, u, x + 1, y + 1);
	return canStand1(w, u, x, y);
}

/* Its building is now (x0, y0)-(x1, y1); if it stands in another, that one stays its way out. */
static void setIn(Unit *u, int x0, int y0, int x1, int y1)
{
	int on = u->in[2] && ((u->sx >= u->in[0] && u->sy >= u->in[1] && u->sx < u->in[2] && u->sy < u->in[3]) ||
	         (u->nx >= 0 && u->nx >= u->in[0] && u->ny >= u->in[1] && u->nx < u->in[2] && u->ny < u->in[3]));   /* on it or stepping onto it */
	if (on && (u->in[0] != x0 || u->in[1] != y0)) memcpy(u->out, u->in, sizeof u->out);
	u->in[0] = (int16_t)x0; u->in[1] = (int16_t)y0; u->in[2] = (int16_t)x1; u->in[3] = (int16_t)y1;
}

typedef struct {
	int32_t *g, *from, *heap, *hk, *f; int nheap, cap;  /* heap: squares waiting, hk: the key each went in with; f: a square's distance to the goal */
	uint8_t *state;
	uint8_t *stand;                    /* this search's answers of canStand: 0 not asked, 1 yes, 2 no */
	uint8_t *bite;                     /* how many biting plants stand on or beside each square (zero between searches) */
	int16_t *x, *y;                    /* a square's column and row (no divisions in the search) */
	uint32_t *pk; uint32_t gen;        /* sealed(): the search's number x 4 + 1 being looked at, 2 sealed off, 3 not */
	int32_t *q;                        /* its queue */
	int n, gw;                         /* what the buffers were made for */
} Search;
static Search S;                                        /* reused between searches */

/* The squares waiting, least first, by the key an entry went in with (cost so far + distance
 * still to go). A square reached more cheaply later goes in again with its new key and the old
 * entry is passed over when it comes up. (The keys were once read from the square, where they
 * changed under entries already in the heap: squares then came out of order, some paths were a
 * step longer than they had to be, and a search that stopped early could end with another path
 * than one that went on.) */
static void hpPush(int32_t *heap, int32_t *hk, int *nheap, int cap, int node, int key)
{
	int i;
	if (*nheap >= cap) return;                            /* full (4 entries a square: not seen): the square keeps the entry it has */
	i = (*nheap)++;
	while (i > 0) {
		int p = (i - 1) / 2;
		if (hk[p] <= key) break;
		heap[i] = heap[p]; hk[i] = hk[p]; i = p;
	}
	heap[i] = node; hk[i] = key;
}

static void hpDown(int32_t *heap, int32_t *hk, int nheap, int i, int node, int key)   /* (node, key) sinks from place i */
{
	for (;;) {
		int c = 2 * i + 1;
		if (c >= nheap) break;
		if (c + 1 < nheap && hk[c + 1] < hk[c]) c++;
		if (key <= hk[c]) break;
		heap[i] = heap[c]; hk[i] = hk[c]; i = c;
	}
	heap[i] = node; hk[i] = key;
}

static int hpPop(int32_t *heap, int32_t *hk, int *nheap)
{
	int top = heap[0];
	if (--*nheap) hpDown(heap, hk, *nheap, 0, heap[*nheap], hk[*nheap]);
	return top;
}

static void heapPush(int node, int key) { hpPush(S.heap, S.hk, &S.nheap, S.cap, node, key); }
static int heapPop(void) { return hpPop(S.heap, S.hk, &S.nheap); }

static int dist(int ax, int ay, int bx, int by)          /* octile: straight 10, diagonal 14 */
{
	int dx = abs(ax - bx), dy = abs(ay - by);
	return dx > dy ? 10 * (dx - dy) + 14 * dy : 10 * (dy - dx) + 14 * dx;
}

/* Fills u->path from (sx, sy) to (tx, ty); if the goal can't be reached, to the reachable square
 * nearest to it. avoid: also go round units standing still; 2: and round any unit within two
 * squares of the start. Returns the number of steps. */
/* A unit other than u standing still on (x, y)? */
static int standing(const Sim *s, const Unit *u, int x, int y)
{
	uint16_t o = s->occ[y * s->world->gw + x];
	return o && &s->unit[o - 1] != u && !s->unit[o - 1].npath;
}

static int pieceAt(const World *w, int x, int y);
static int bites(const Sim *s, const Unit *u);
/* Adds d to S.bite on and round every square a biting plant other than u holds: where it stands
 * and, if it is ever stepping, where it steps to (the squares the occupancy grid can name it on). */
static void biteMark(const Sim *s, const Unit *u, int d, uint8_t *bite)
{
	const World *w = s->world;
	int i, q, ax, ay;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *c = &s->unit[i];
		int at[2];
		if (c->owner || c->state != UNIT_ALIVE || c == u || !bites(s, c)) continue;
		at[0] = c->sy * w->gw + c->sx; at[1] = c->nx >= 0 ? c->ny * w->gw + c->nx : -1;
		if (at[1] == at[0]) at[1] = -1;
		for (q = 0; q < 2; q++) {
			if (at[q] < 0 || s->occ[at[q]] != (uint16_t)(i + 1)) continue;
			for (ay = S.y[at[q]] - 1; ay <= S.y[at[q]] + 1; ay++)
				for (ax = S.x[at[q]] - 1; ax <= S.x[at[q]] + 1; ax++)
					if (ax >= 0 && ay >= 0 && ax < w->gw && ay < w->gh) bite[ay * w->gw + ax] = (uint8_t)(bite[ay * w->gw + ax] + d);
		}
	}
}

static uint8_t lookAt(const Sim *s, const Unit *u, int x, int y, int avoid, int sx, int sy)   /* findPath's LOOK */
{
	const World *w = s->world;
	uint16_t o;
	if (!canStand(w, u, x, y)) return 2;
	if (big(u)) {
		o = otherOn(s, u, x, y);
		return o && ((avoid && !s->unit[o - 1].npath) || (avoid == 2 && abs(x - sx) <= 2 && abs(y - sy) <= 2)) ? 3 : 1;
	}
	if (avoid && standing(s, u, x, y)) return 3;
	o = s->occ[y * w->gw + x];
	return avoid == 2 && abs(x - sx) <= 2 && abs(y - sy) <= 2 && o && &s->unit[o - 1] != u ? 3 : 1;
}

/* The search's buffers, made for this map's size at the first search. 0 without memory. */
static int searchRoom(const World *w)
{
	int n = w->gw * w->gh, i;
	if (S.n != n || S.gw != w->gw) {                    /* the first search, or a map of another size */
		free(S.g); free(S.from); free(S.f); free(S.heap); free(S.hk); free(S.state); free(S.stand); free(S.bite); free(S.x); free(S.y); free(S.pk); free(S.q);
		S.g = malloc(sizeof *S.g * (size_t)n); S.from = malloc(sizeof *S.from * (size_t)n);
		S.f = malloc(sizeof *S.f * (size_t)n); S.heap = malloc(sizeof *S.heap * 4 * (size_t)n); S.hk = malloc(sizeof *S.hk * 4 * (size_t)n); S.cap = 4 * n;
		S.state = malloc((size_t)n); S.stand = malloc((size_t)n); S.bite = calloc(1, (size_t)n);
		S.x = malloc(sizeof *S.x * (size_t)n); S.y = malloc(sizeof *S.y * (size_t)n);
		S.pk = calloc((size_t)n, sizeof *S.pk); S.q = malloc(sizeof *S.q * (size_t)n); S.gen = 0;
		if (!S.g || !S.from || !S.f || !S.heap || !S.hk || !S.state || !S.stand || !S.bite || !S.x || !S.y || !S.pk || !S.q) { S.n = 0; return 0; }
		for (i = 0; i < n; i++) { S.x[i] = (int16_t)(i % w->gw); S.y[i] = (int16_t)(i / w->gw); }
		S.n = n; S.gw = w->gw;
	}
	return 1;
}

/* The pieces of land: every square that is not blocked gets the number of the piece it lies in
 * (squares joined side to side; in War Wind a diagonal step needs both squares beside it, so it joins nothing
 * more; War Wind II steps corner to corner past anything, so there corners join too). Made again
 * when the map's blocked squares are not what they were (compared, so nothing
 * has to remember to say so). NULL without memory or with more than 65535 pieces. Uses S.q. */
static struct { uint8_t *was; uint16_t *part; int n, gw, ok, diag; } land;

static const uint16_t *landParts(const World *w)
{
	int n = w->gw * w->gh, k, next = 0;
	if (land.n != n || land.gw != w->gw || !land.part) {
		free(land.was); free(land.part);
		land.was = malloc((size_t)n); land.part = malloc(sizeof *land.part * (size_t)n);
		if (!land.was || !land.part) { free(land.was); free(land.part); land.was = NULL; land.part = NULL; land.n = 0; return NULL; }
		land.n = n; land.gw = w->gw; land.ok = 0;
		land.was[0] = (uint8_t)!w->blocked[0];             /* not what it is: made below */
	}
	if (land.diag == rules2 && !memcmp(land.was, w->blocked, (size_t)n)) return land.ok ? land.part : NULL;
	memcpy(land.was, w->blocked, (size_t)n); land.diag = rules2;
	memset(land.part, 0, sizeof *land.part * (size_t)n);
	land.ok = 0;
	for (k = 0; k < n; k++) {
		int head = 0, tail = 0;
		if (land.part[k] || w->blocked[k]) continue;
		if (++next > 0xffff) return NULL;
		land.part[k] = (uint16_t)next; S.q[tail++] = k;
		while (head < tail) {
			int q = S.q[head++], x = S.x[q], y = S.y[q];
			if (x > 0 && !land.part[q - 1] && !w->blocked[q - 1]) { land.part[q - 1] = (uint16_t)next; S.q[tail++] = q - 1; }
			if (x < w->gw - 1 && !land.part[q + 1] && !w->blocked[q + 1]) { land.part[q + 1] = (uint16_t)next; S.q[tail++] = q + 1; }
			if (y > 0 && !land.part[q - w->gw] && !w->blocked[q - w->gw]) { land.part[q - w->gw] = (uint16_t)next; S.q[tail++] = q - w->gw; }
			if (y < w->gh - 1 && !land.part[q + w->gw] && !w->blocked[q + w->gw]) { land.part[q + w->gw] = (uint16_t)next; S.q[tail++] = q + w->gw; }
			if (rules2) {                                   /* War Wind II steps corner to corner past anything */
				int d;
				for (d = 0; d < 4; d++) {
					int ax = x + (d & 1 ? 1 : -1), ay = y + (d & 2 ? 1 : -1), a = ay * w->gw + ax;
					if (ax < 0 || ay < 0 || ax >= w->gw || ay >= w->gh || land.part[a] || w->blocked[a]) continue;
					land.part[a] = (uint16_t)next; S.q[tail++] = a;
				}
			}
		}
	}
	land.ok = 1;
	return land.part;
}

/* The pieces of land unit u can be on, walking from (sx, sy): the start's own, and those joined to
 * it through the building it is walking out of (and the one before), whose squares it may stand
 * on. Returns how many, 0 for "not known" (then nothing is ruled out). */
#define PARTS_MAX 12
static int landOf(const World *w, const Unit *u, const uint16_t *part, int sx, int sy, uint16_t ids[PARTS_MAX])
{
	int n = 0, pass, b, x, y, j;
	if (part[sy * w->gw + sx]) ids[n++] = part[sy * w->gw + sx];
	for (pass = 0; pass < 2; pass++)
		for (b = 0; b < 2; b++) {
			const int16_t *r = b ? u->out : u->in;
			int touch = 0;
			if (!r[2]) continue;
			if (sx >= r[0] && sy >= r[1] && sx < r[2] && sy < r[3]) touch = 1;
			for (y = r[1] - 1; y <= r[3] && !touch; y++)
				for (x = r[0] - 1; x <= r[2] && !touch; x++) {
					if (x < 0 || y < 0 || x >= w->gw || y >= w->gh || ((x < r[0] || x >= r[2]) && (y < r[1] || y >= r[3]))) continue;   /* not the corners outside */
					for (j = 0; j < n; j++) if (part[y * w->gw + x] == ids[j]) touch = 1;
				}
			if (!touch) continue;
			for (y = r[1] - 1; y <= r[3]; y++)
				for (x = r[0] - 1; x <= r[2]; x++) {
					int pc;
					if (x < 0 || y < 0 || x >= w->gw || y >= w->gh || ((x < r[0] || x >= r[2]) && (y < r[1] || y >= r[3]))) continue;
					if (!(pc = part[y * w->gw + x])) continue;
					for (j = 0; j < n && ids[j] != pc; j++) ;
					if (j < n) continue;
					if (n == PARTS_MAX) return 0;
					ids[n++] = (uint16_t)pc;
				}
		}
	return n;
}

/* When a search stops at its floor it ends on the square, and by the way, the whole search would
 * have ended with (checked: eight games are the same with no early stop at all), so LOOK_AGAIN is
 * only a matter of cost: the second look costs more than the first, and most searches end soon. */
#define LOOK_AGAIN 200                  /* squares a search may take before it asks whether its goal is sealed off */
#define SEAL_MAX 512                    /* a place of more squares than this is not looked through to its end */
/* ---- what is kept between searches, and when it is stale ---- */

static long stepPops;                  /* squares the searches of this game step have taken so far (the detours' limit, moveUnit) */
static void fieldForget(void);
static void pathsStale(void) { fieldForget(); }        /* the blocked squares changed: every place that changes one says so */
void simPathsForget(void) { pathsStale(); }

/* ---- one search for many ----
 * A group sent somewhere made a search a unit, each across the same land to nearly the same
 * place (six units sent after one enemy across the map were half a second on the V4). Now the
 * first of them searches as before, and if that was a long search its way is kept: every square
 * of it, and the square that follows it. The search of the next unit of the same side with a goal
 * close by is the same search as ever, but it ends at the first square of a kept way it comes to
 * (it heads for its goal, and so did the unit whose way that is), and the unit goes on by the
 * kept way, with a short search of its own from where that comes near to its own goal. Its own
 * squares up to there are kept as well, for the ones after it. A search that meets no kept way
 * is the unit's own, whole, as before: nothing is searched twice.
 * For units that walk on plain land. A way found going round units (a chase, a detour) is not
 * for a search that goes round none, nor the other way about; a detour, which also goes round
 * every unit by its start, joins no nearer than that.
 * Kept for the game step they were found in, and not past a change of the land.
 * (Tried first: one search from the goal outwards for all of them, each unit reading its way off
 * it. Every way was then the shortest, but into a walled base it looked over more than twice
 * the squares, and it had to be looked over before the first unit had a way at all.) */
#define DETOUR_POPS 3000                /* about 30 ms of searching on the V4 */
#define FIELD_N 2                       /* kept ways: two groups ordered in one step */
#define FIELD_WORTH 300                 /* a search that took this many squares is worth keeping */
#define FIELD_NEAR 6                    /* a goal this near a kept way's (in squares) uses it */
#define FIELD_LEG 8                     /* the unit leaves the kept way this near its own goal */
typedef struct {
	int32_t *next;                                      /* for a square on a kept way: the square after it, -1 at the end */
	uint8_t *mark;                                      /* on a kept way */
	int n, ok, round, goal, owner;                      /* round: found going round units; goal: where its first unit was sent */
	const Sim *sim;
} Field;
static Field fields[FIELD_N];
static int fieldNext;
static const uint8_t *joinMark;                        /* for the search under way: it ends on a square marked here */
static int lastPops, lastOut, lastJoin;                /* the last search: the squares it took, whether it ran out, the kept square it ended on (-1: none) */

static void fieldForget(void) { int i; for (i = 0; i < FIELD_N; i++) fields[i].ok = 0; }

static int fieldPlain(const Unit *u) { return u->owner && !u->swims && !u->amphib && !big(u); }

/* The kept way a search for u to (tx, ty) may end on, or NULL. */
static Field *fieldFor(const Sim *s, const Unit *u, int tx, int ty, int avoid)
{
	const World *w = s->world;
	int i;
	if (!fieldPlain(u) || tx < 0 || ty < 0 || tx >= w->gw || ty >= w->gh) return NULL;
	for (i = 0; i < FIELD_N; i++)
		if (fields[i].ok && fields[i].n == w->gw * w->gh && fields[i].sim == s && fields[i].owner == u->owner && fields[i].round == (avoid != 0) &&
		    abs(fields[i].goal % w->gw - tx) <= FIELD_NEAR && abs(fields[i].goal / w->gw - ty) <= FIELD_NEAR) return &fields[i];
	return NULL;
}

/* The squares of u->path from its k-th on (towards the unit) onto kept way f; `after` is the
 * square that follows the k-th (-1: the way ends there). Squares of the unit's own building are
 * left out: the others do not go through it. */
static void fieldMark(const World *w, Field *f, const Unit *u, int k, int after)
{
	for (; k < u->npath; k++) {
		int c = u->path[k][1] * w->gw + u->path[k][0];
		if (w->blocked[c] || f->mark[c]) break;
		f->mark[c] = 1; f->next[c] = after;
		after = c;
	}
}

/* The way u's own search has just found (in u->path, to where it was sent: tx, ty) is kept for the
 * others, if it was a long search that came to an end and all of the way is there. */
static void fieldKeep(const Sim *s, const Unit *u, int tx, int ty, int avoid)
{
	const World *w = s->world;
	Field *f = NULL;
	int n = w->gw * w->gh, i, goal;
	if (lastOut || lastJoin >= 0 || lastPops < FIELD_WORTH || !fieldPlain(u) || u->npath < 2 || u->npath >= SIM_MAXPATH) return;
	if (tx < 0 || ty < 0 || tx >= w->gw || ty >= w->gh) return;
	goal = ty * w->gw + tx;
	for (i = 0; i < FIELD_N && !f; i++)                   /* in place of one for the same goal, else of one not in use, else of the older */
		if (fields[i].ok && fields[i].sim == s && fields[i].owner == u->owner && fields[i].round == (avoid != 0) && fields[i].goal == goal) f = &fields[i];
	for (i = 0; i < FIELD_N && !f; i++) if (!fields[i].ok) f = &fields[i];
	if (!f) { f = &fields[fieldNext]; fieldNext = (fieldNext + 1) % FIELD_N; }
	f->ok = 0;
	if (f->n != n) {
		free(f->next); free(f->mark);
		f->next = malloc(sizeof *f->next * (size_t)n); f->mark = malloc((size_t)n);
		f->n = n;
		if (!f->next || !f->mark) { f->n = 0; return; }
	}
	memset(f->mark, 0, (size_t)n);
	f->sim = s; f->owner = u->owner; f->round = avoid != 0; f->goal = goal;
	fieldMark(w, f, u, 0, -1);
	f->ok = 1;
}

static int findForward(const Sim *s, Unit *u, int sx, int sy, int tx, int ty, int avoid);

/* u's search to (tx, ty) ended on kept way f at lastJoin, its squares up to there in u->path: the
 * rest of its way from f, and from where that comes near (tx, ty) by a search of its own. */
static int fieldJoin(const Sim *s, Field *f, Unit *u, int tx, int ty, int avoid)
{
	static int16_t head[SIM_MAXPATH][2];
	static int32_t way[SIM_MAXPATH];
	const World *w = s->world;
	int nh = u->npath, goal = ty * w->gw + tx, c, len = 0, cut, nl, total, drop, i;
	memcpy(head, u->path, sizeof head[0] * (size_t)nh);
	for (c = f->next[lastJoin]; c >= 0 && len < SIM_MAXPATH; c = f->next[c]) way[len++] = c;   /* the squares after the one it ended on */
	if (goal == f->goal || !len) { cut = len; nl = 0; }   /* sent where the kept way's unit was: to where that one ends */
	else {
		int from = lastJoin;
		for (cut = 0; cut < len && from != goal && (abs(S.x[from] - tx) > FIELD_LEG || abs(S.y[from] - ty) > FIELD_LEG || w->blocked[from]); cut++) from = way[cut];
		nl = from == goal ? 0 : findForward(s, u, S.x[from], S.y[from], tx, ty, avoid);   /* last square first in u->path */
	}
	total = nl + cut + nh;                                /* the leg, way[0 .. cut-1], the head */
	drop = total > SIM_MAXPATH ? total - SIM_MAXPATH : 0; /* too long: the squares nearest the unit are kept, as its own search does */
	if (drop >= nl) { drop -= nl; nl = 0; }
	else { if (drop) memmove(u->path, u->path + drop, sizeof u->path[0] * (size_t)(nl - drop)); nl -= drop; drop = 0; }
	u->npath = nl;
	for (i = cut - 1 - drop; i >= 0; i--) {
		u->path[u->npath][0] = S.x[way[i]]; u->path[u->npath][1] = S.y[way[i]];
		u->npath++;
	}
	memcpy(u->path + u->npath, head, sizeof head[0] * (size_t)nh);
	u->npath += nh;
	if (nh) fieldMark(w, f, u, u->npath - nh + 1, u->path[u->npath - nh][1] * w->gw + u->path[u->npath - nh][0]);   /* its own squares onto the kept way, for the next */
	return u->npath;
}

/* War Wind II: a type whose speed is 0 (the Stealth Cannon, the Missile Tower) never leaves its
 * square: the game's two walking routines end at once for it (WARWIND2.EXE 0x4319d0, 0x49ca40)
 * and an order to go somewhere is taken as done (0x444cb0). */
static int fixed2(const Sim *s, const Unit *u) { return rules2 && !s->stats[u->type].speed; }

static void walkOutOf(Sim *s, Unit *u, int x0, int y0, int x1, int y1);
static int findPath(const Sim *s, Unit *u, int sx, int sy, int tx, int ty, int avoid)
{
	Field *f;
	int n;
	if (fixed2(s, u)) { u->npath = 0; return 0; }
	f = fieldFor(s, u, tx, ty, avoid);
	joinMark = f ? f->mark : NULL;
	n = findForward(s, u, sx, sy, tx, ty, avoid);
	joinMark = NULL;
	if (f && lastJoin >= 0) return fieldJoin(s, f, u, tx, ty, avoid);
	fieldKeep(s, u, tx, ty, avoid);
	return n;
}

static int findForward(const Sim *s, Unit *u, int sx, int sy, int tx, int ty, int avoid)
{
	const World *w = s->world;
	static const int dx[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, dy[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
	int n = w->gw * w->gh, best, bestH, k, budget = 20000, i, floorH, exact, cur = 0, cx = 0, cy = 0, h = 0;
	const uint16_t *part = NULL;                        /* the pieces of land, for the second look at the floor */
	uint16_t parts[PARTS_MAX];
	int nparts = 0, back = 0, fc = -1;                  /* back: the second look was asked for by the search under way; fc: the square the floor came from */
	lastJoin = -1; lastPops = 0; lastOut = 0;
	if (!searchRoom(w)) return 0;
	memset(S.state, 0, (size_t)n);
	memset(S.stand, 0, (size_t)n);
	if (u->owner) biteMark(s, u, 1, S.bite);                    /* the plants that bite, once for the search */
	/* a square for this search, asked once: 1 open, 2 cannot be stood on, 3 can be but is shut to the
	 * search (a unit standing still there when it goes round them, any unit by the start for avoid 2) */
#define LOOK(X, Y) ((X) < 0 || (Y) < 0 || (X) >= w->gw || (Y) >= w->gh ? 2 : S.stand[(Y) * w->gw + (X)] ? S.stand[(Y) * w->gw + (X)] : (S.stand[(Y) * w->gw + (X)] = lookAt(s, u, (X), (Y), avoid, sx, sy)))
#define STAND(X, Y) (LOOK(X, Y) != 2)
#define OPEN(X, Y) (LOOK(X, Y) == 1)
	S.nheap = 0;
	best = sy * w->gw + sx; bestH = dist(sx, sy, tx, ty);
	/* The nearest to the goal any square of this search can be: the start, or a square the search
	 * may step on (rings round the goal, till none further out can be nearer). A search whose goal
	 * is taken or walled in then stops at the first square that near, which is the one the whole
	 * search would have ended with: most of the path finder's time went into such searches running
	 * to their limit. A search that has still not ended after LOOK_AGAIN squares asks again, and
	 * this time leaves out squares that nothing can walk onto (a goal inside a pen: six units
	 * sent there at once cost the V4 over a second). */
	exact = 0;
floor:
	floorH = dist(sx, sy, tx, ty);
	nparts = 0;
	if (exact && !u->swims && !u->amphib && (part = landParts(w)) != NULL) nparts = landOf(w, u, part, sx, sy, parts);
	for (i = 0; 10 * i < floorH; i++) {
		int x, y;
		for (y = ty - i; y <= ty + i; y++)
			for (x = tx - i; x <= tx + i; x += (y == ty - i || y == ty + i) ? 1 : 2 * i > 0 ? 2 * i : 1) {
				int h = dist(x, y, tx, ty);
				if (h >= floorH || !OPEN(x, y)) continue;
				if (exact) {
					/* Can anything walk onto this square? Looked for backwards from it, by the search's own
					 * rules (a step onto an open square, a diagonal one past two squares that can be stood
					 * on): the start found, or SEAL_MAX squares and still going, and it is taken for
					 * reachable as before; the squares running out first, and they are sealed off (a pen,
					 * a hole between buildings) and no search will end on them. */
					uint32_t *pk = S.pk, mine = S.gen * 4;
					int c = y * w->gw + x, head = 0, tail = 0, open = pk[c] == mine + 3, j;
					if (nparts && part[c]) {                          /* on a piece of land the unit is not on (an island, the far shore): never */
						for (j = 0; j < nparts && parts[j] != part[c]; j++) ;
						if (j == nparts) continue;
					}
					if (pk[c] == mine + 2) continue;
					if (!open) { S.q[tail++] = c; pk[c] = mine + 1; }
					while (!open && head < tail) {
						int q = S.q[head++], qx = S.x[q], qy = S.y[q];
						for (k = 0; k < 8 && !open; k++) {
							int px = qx + dx[k], py = qy + dy[k], pq;
							if (px < 0 || py < 0 || px >= w->gw || py >= w->gh) continue;
							if (k >= 4 && !rules2 && (!STAND(px, qy) || !STAND(qx, py))) continue;
							pq = py * w->gw + px;
							if ((px == sx && py == sy) || pk[pq] == mine + 3) { open = 1; break; }
							if (pk[pq] == mine + 1 || pk[pq] == mine + 2 || !OPEN(px, py)) continue;
							pk[pq] = mine + 1; S.q[tail++] = pq;
							if (tail > SEAL_MAX) open = 1;
						}
					}
					for (j = 0; j < tail; j++) pk[S.q[j]] = mine + (open ? 3 : 2);
					if (!open) continue;
				}
				floorH = h; fc = y * w->gw + x;
			}
	}
	if (back) goto floored;
	/* The square the floor came from lies on another piece of land than the unit, going by the
	 * pieces as they were last made (they may be out of date: this only says when to look
	 * properly, and that look makes them again): the second look now, not after LOOK_AGAIN
	 * squares. */
	if (!exact && fc >= 0 && land.ok && land.n == n && land.gw == w->gw && !u->swims && !u->amphib &&
	    land.part[fc] && land.part[sy * w->gw + sx] && land.part[fc] != land.part[sy * w->gw + sx]) {
		exact = 1;
		if (!++S.gen || S.gen >= 0x3fffffff) { memset(S.pk, 0, sizeof *S.pk * (size_t)n); S.gen = 1; }
		goto floor;
	}
	S.g[best] = 0; S.f[best] = bestH; S.from[best] = -1; S.state[best] = 1;
	heapPush(best, bestH);
	while (S.nheap && budget--) {
		cur = heapPop(); cx = S.x[cur]; cy = S.y[cur];   /* (declared above: the look at the floor leaves this block and comes back) */
		if (S.state[cur] == 2) continue;
		S.state[cur] = 2;
		if (joinMark && joinMark[cur] && (avoid < 2 || abs(cx - sx) > 2 || abs(cy - sy) > 2)) { best = cur; lastJoin = cur; break; }   /* a kept way: by that from here (fieldJoin) */
		h = dist(cx, cy, tx, ty);
		if (h < bestH) { bestH = h; best = cur; }
		if (h <= floorH) break;
		if (!exact && budget < 20000 - LOOK_AGAIN) {       /* a long search: is the square it is after sealed off? (floor, above) */
			exact = 1; back = 1;
			if (!++S.gen || S.gen >= 0x3fffffff) { memset(S.pk, 0, sizeof *S.pk * (size_t)n); S.gen = 1; }
			goto floor;
floored:
			if (bestH <= floorH) break;                     /* nothing nearer can be reached: the square the whole search would end with */
		}
		for (k = 0; k < 8; k++) {
			int nx = cx + dx[k], ny = cy + dy[k], nb, g;
			if (nx < 0 || ny < 0 || nx >= w->gw || ny >= w->gh) continue;
			nb = ny * w->gw + nx;
			if (S.state[nb] == 2) continue;                   /* done with: no way there is cheaper than the one it was reached by */
			if (!OPEN(nx, ny)) continue;
			if (k >= 4 && !rules2 && (!STAND(nx, cy) || !STAND(cx, ny))) continue;   /* War Wind II: a diagonal step past two rocks too (the step 0x4319d0 and the walk round 0x40e940 test only the square stepped onto, by 0x40e730) */
			g = S.g[cur] + (k < 4 ? 10 : 14);
			if (w->ground[nb] & GROUND_OFFWALL) {             /* another side's offensive wall: worth a long way round (ours, not WW.EXE's: not looked for) */
				int pc = rules2 ? -1 : pieceAt(w, nx, ny);       /* War Wind II: a fence's square costs everybody more (0x4877a0: 400 times; here the same 200 on top) */
				if (pc < 0 || !simAllied(s, w->thing[pc].owner, u->owner)) g += 200;
			}
			g += 100 * S.bite[nb];                            /* on or beside a plant that bites: worth a long way round too (ours) */
			if (S.state[nb] && g >= S.g[nb]) continue;
			if (!S.state[nb]) S.f[nb] = dist(nx, ny, tx, ty);
			S.g[nb] = g; S.from[nb] = cur; S.state[nb] = 1;
			heapPush(nb, g + S.f[nb]);
		}
	}
#undef OPEN
#undef STAND
#undef LOOK
	if (u->owner) biteMark(s, u, -1, S.bite);                   /* the marks off again */
	stepPops += 20000 - budget; lastPops = 20000 - budget; lastOut = budget < 0;
	u->npath = 0;
	for (k = best; k >= 0 && S.from[k] >= 0; k = S.from[k]) {        /* walks back: last step first */
		if (u->npath == SIM_MAXPATH) { memmove(u->path, u->path + 1, sizeof u->path[0] * (SIM_MAXPATH - 1)); u->npath--; }
		u->path[u->npath][0] = (int16_t)(k % w->gw); u->path[u->npath][1] = (int16_t)(k / w->gw);
		u->npath++;
	}
	return u->npath;
}

/* ---- orders ---- */

/* The k-th square of a square spiral around (0, 0): rings of growing radius. */
static void spiral(int k, int *dx, int *dy)
{
	int r = 0, side, pos;
	if (k == 0) { *dx = *dy = 0; return; }
	while ((2 * r + 1) * (2 * r + 1) <= k) r++;
	pos = k - (2 * r - 1) * (2 * r - 1);               /* 0 .. 8r-1 around ring r */
	side = pos / (2 * r); pos %= 2 * r;
	switch (side) {
	case 0: *dx = r; *dy = -r + 1 + pos; break;
	case 1: *dx = r - 1 - pos; *dy = r; break;
	case 2: *dx = -r; *dy = r - 1 - pos; break;
	default: *dx = -r + 1 + pos; *dy = -r; break;
	}
}

void simOrderMove(Sim *s, int owner, int tx, int ty)
{
	/* Each selected unit heads for a free square spiralling out from the target. A unit that
	 * can't get there stops at the nearest square it can reach; no two units end on the same
	 * square. */
	enum { MAXCLAIM = 256, MAXK = 31 * 31 };
	int16_t claim[MAXCLAIM][2]; int nclaim = 0, i, next = 0;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		int sx, sy, k, tries = 0;
		if (!u->selected || u->owner != owner || u->state != UNIT_ALIVE || u->recruit || (rules2 && (u->fx2 & FX2_EARTH)) || u->ferry) continue;   /* War Wind II: a tree takes no order (0x40b420); the Ferry goes its own way (WW.EXE 0x429028) */
		if (simIsDrone(u->type)) { launch(s, u, tx, ty); continue; }   /* any order sends a drone off (WW.EXE) */
		u->target = 0; u->site = 0; u->job = JOB_NONE; u->cast = 0; u->wayN = 0; unroam(u); u->close = 0; u->targetB = 0;
		sx = u->nx >= 0 ? u->nx : u->sx; sy = u->nx >= 0 ? u->ny : u->sy;   /* finish the step under way */
		u->npath = 0; u->wait = 0;
		for (k = next; k < MAXK && tries < 8; k++) {
			int gx, gy, ex, ey, c, dx, dy;
			spiral(k, &dx, &dy); gx = tx + dx; gy = ty + dy;
			if (!canStand(s->world, u, gx, gy)) continue;
			for (c = 0; c < nclaim && (claim[c][0] != gx || claim[c][1] != gy); c++) {}
			if (c < nclaim) continue;                       /* another unit's goal */
			tries++;
			findPath(s, u, sx, sy, gx, gy, 0);
			ex = u->npath ? u->path[0][0] : sx; ey = u->npath ? u->path[0][1] : sy;
			for (c = 0; c < nclaim && (claim[c][0] != ex || claim[c][1] != ey); c++) {}
			if (c == nclaim) {
				if (nclaim < MAXCLAIM) { claim[nclaim][0] = (int16_t)ex; claim[nclaim][1] = (int16_t)ey; nclaim++; }
				if (ex == gx && ey == gy && k == next) next = k + 1;   /* reached goals are used up in order */
				break;
			}
			u->npath = 0;                                   /* would end where another does */
		}
		if (u->nx >= 0) {                                   /* the step under way comes first */
			if (u->npath == SIM_MAXPATH) { memmove(u->path, u->path + 1, sizeof u->path[0] * (SIM_MAXPATH - 1)); u->npath--; }
			u->path[u->npath][0] = u->nx; u->path[u->npath][1] = u->ny; u->npath++;
		}
	}
}

/* ---- one step ---- */

#define WAIT_STEPS 15                  /* wait this long (0.5 s) for a walking unit to clear a square */

static void letGo(Sim *s, int k, uint16_t me);
static void letGoBut(Sim *s, const Unit *u, int x, int y, int kx, int ky);

static int inFootprint(const Unit *u, int x, int y);
static void moveUnit(Sim *s, Unit *u)
{
	const World *w = s->world;
	uint16_t me = (uint16_t)(u - s->unit + 1);
	int left = simSpeedPerTick(s, u);
	if (!u->npath && u->nx >= 0) { u->path[0][0] = u->nx; u->path[0][1] = u->ny; u->npath = 1; }   /* its way was dropped in the middle of a step (an order that stops it where it stands): the step is finished, or it stood between two squares for good, holding both (found in a computer player's doorway) */
	while (left > 0 && u->npath) {
		int px = u->path[u->npath - 1][0], py = u->path[u->npath - 1][1];
		int32_t gx, gy, ddx, ddy, adx, ady, d;
		int f;
		if (u->nx < 0) {                                /* on its square: may it step into the next? */
			uint16_t o = big(u) ? otherOn(s, u, px, py) : s->occ[py * w->gw + px];
			if (u->ferry && (!canStand(w, u, px, py) || (o && o != me))) { u->npath = 0; break; }   /* the Ferry never leaves its line: it stops, and turns round (ferries) */
			if (!canStand(w, u, px, py)) {                  /* something went up on its way since: a new way */
				int gx0 = u->path[0][0], gy0 = u->path[0][1];
				s->detours++;
				if (!canStand(w, u, gx0, gy0) || !findPath(s, u, u->sx, u->sy, gx0, gy0, 0)) u->npath = 0;
				break;
			}
			if (o && o != me) {
				const Unit *other = &s->unit[o - 1];
				if (u->npath == 1 && !other->npath) { u->npath = 0; s->stops++; break; }   /* someone stands on the goal */
				if (!big(u) && !big(other) && other->npath && other->nx < 0 && other->path[other->npath - 1][0] == u->sx && other->path[other->npath - 1][1] == u->sy) {
					/* head on, each wanting the other's square: they pass each other. The squares
					 * change hands at once; each then walks into its new square from where it is */
					Unit *o2 = &s->unit[o - 1];
					s->occ[py * w->gw + px] = me; s->occ[u->sy * w->gw + u->sx] = o;
					o2->sx = u->sx; o2->sy = u->sy; o2->wait = 0;
					u->sx = (int16_t)px; u->sy = (int16_t)py; u->wait = 0;
					s->swaps++;
					continue;
				}
				if (!big(u) && !other->npath && other->nx < 0 && other->owner == u->owner && other->state == UNIT_ALIVE && !other->target && !other->job && !other->site && !fixed2(s, other) &&
				    !other->swing && !other->dormant && !other->aboard && !simIsVehicle(other->type) && u->npath > 1 && canStand(w, other, u->sx, u->sy) && (!w->blocked[u->sy * w->gw + u->sx] || (other->in[2] && inFootprint(other, u->sx, u->sy)))) {   /* also inside a building both are in: one in its door, or waiting in the Inn, in the way of one leaving */
					/* a unit of its own side standing idle in the way: they change places (ours; a crowd
					 * would otherwise box a unit in for good) */
					Unit *o2 = &s->unit[o - 1];
					int ox = o2->sx, oy = o2->sy;
					s->occ[py * w->gw + px] = me; s->occ[u->sy * w->gw + u->sx] = o;
					o2->sx = u->sx; o2->sy = u->sy; o2->path[0][0] = u->sx; o2->path[0][1] = u->sy; o2->npath = 1; o2->wait = 0;   /* it walks over */
					u->sx = (int16_t)ox; u->sy = (int16_t)oy; u->wait = 0;
					s->swaps++;
					continue;
				}
				if (!rules2 && !other->npath && other->nx < 0 && other->owner == u->owner && other->state == UNIT_ALIVE && !other->target && !other->job && !other->site && !other->recruit &&
				    !other->swing && !other->dormant && !other->aboard && !simIsVehicle(other->type) && u->npath > 1 && ++u->wait >= WAIT_STEPS) {
					/* one of its own standing idle where they cannot change places (on a doorstep, with
					 * this one coming out of the building): the idle one steps aside (ours; a worker
					 * with its load stood inside its Courthouse for good behind its own leader) */
					walkOutOf(s, &s->unit[o - 1], px - 1, py - 1, px + 2 + big(u), py + 2 + big(u));
					u->wait = 0; s->waits++; break;
				}
				if (other->npath && ++u->wait < WAIT_STEPS) { s->waits++; break; }   /* it is walking: wait */
				/* Going round is a search of its own that nothing shares (it starts from where this unit
				 * is held up), and a held-up group asked for several long ones in one step: once this
				 * step's searches have taken DETOUR_POPS squares, the unit waits a step more, unless
				 * there is a kept way to its goal for its search to end on. */
				if (stepPops >= DETOUR_POPS && !fieldFor(s, u, u->path[0][0], u->path[0][1], 2)) { if (u->wait > WAIT_STEPS) u->wait = WAIT_STEPS; s->waits++; break; }
				u->wait = 0; s->detours++;                                     /* go round */
				findPath(s, u, u->sx, u->sy, u->path[0][0], u->path[0][1], other->npath ? 2 : 1);
				break;
			}
			u->wait = 0;
			hold(s, u, px, py, 0);
			u->nx = (int16_t)px; u->ny = (int16_t)py;
		}
		gx = (int32_t)px * WORLD_SQ << 8; gy = (int32_t)py * WORLD_SQ << 8;
		ddx = gx - u->x; ddy = gy - u->y; adx = abs(ddx); ady = abs(ddy);
		d = adx > ady ? adx : ady;                      /* squares are reached on both axes at once */
		f = facingOf(ddx, ddy);
		if (f >= 0) u->facing = (uint8_t)f;
		if (d <= left) {                                /* arrived: let go of the square behind */
			u->x = gx; u->y = gy; left -= d; u->walked += d; u->npath--;
			if (u->sx != px || u->sy != py) letGoBut(s, u, u->sx, u->sy, px, py);
			u->sx = (int16_t)px; u->sy = (int16_t)py; u->nx = u->ny = -1;
			continue;
		}
		u->x += (int32_t)((int64_t)ddx * left / d);
		u->y += (int32_t)((int64_t)ddy * left / d);
		u->walked += left;
		left = 0;
	}
}

/* ---- combat ---- */

static uint32_t rnd(Sim *s, uint32_t n)                 /* 0 .. n-1 */
{
	s->rng = s->rng * 1103515245u + 12345u;
	return ((s->rng >> 16) & 0x7fff) % n;
}

int simAllied(const Sim *s, int a, int b)
{
	if (a == b) return 1;
	if (a < 1 || a > 8 || b < 1 || b > 8) return 0;
	return s->ally[a] >> (b - 1) & 1;
}

/* War Wind's Ruin Smoke (type 8) and Retch Cloud (type 9): not units in the original (the loader
 * makes them class 8, 0x4478be), so nothing targets or hurts them and they hold no square. */
static int isCloud(const Sim *s, const Unit *u) { return s->world->game != 2 && (u->type == 8 || u->type == 9); }
static int fledgling(const Sim *s, const Unit *u) { return s->world->game != 2 && u->type == 1 && !u->owner; }
int simFaint(const Sim *s, const Unit *u) { return isCloud(s, u) && u->cloudOff; }
int simIsCloud(const Sim *s, const Unit *u) { return isCloud(s, u); }
static void screamStart(Sim *s, Unit *v, const Unit *by);
static void screamEnd(Sim *s, Unit *v);

int simHostile(const Sim *s, const Unit *a, const Unit *b)
{
	return a != b && !isCloud(s, b) && !simAllied(s, a->owner, b->owner) && b->owner <= 8 && b->state == UNIT_ALIVE;   /* sides 9-12 are never targets (WW.EXE 0x45d39c) */
}

void simOrderAttack(Sim *s, int owner, int target)
{
	int i;
	if (target < 0 || target >= s->nUnit || s->unit[target].state != UNIT_ALIVE) return;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (!u->selected || u->owner != owner || u->state != UNIT_ALIVE || u->recruit) continue;
		if (simIsDrone(u->type)) { launch(s, u, s->unit[target].sx, s->unit[target].sy); continue; }
		if (!simHostile(s, u, &s->unit[target])) continue;      /* own side: not allowed (seen) */
		u->target = (uint16_t)(target + 1); u->site = 0; u->job = JOB_NONE; u->cast = 0; u->wayN = 0; unroam(u); u->close = 0; u->targetB = 0; u->tame = 0;
		u->tgx = u->tgy = -1; u->repath = 0; u->autoT = 0;
	}
}

void simOrderAttackClose(Sim *s, int owner, int target)
{
	int i;
	simOrderAttack(s, owner, target);
	for (i = 0; i < s->nUnit; i++)
		if (s->unit[i].selected && s->unit[i].owner == owner && s->unit[i].target == target + 1) s->unit[i].close = 1;
}

void simOrderStop(Sim *s, int owner)
{
	int i;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (!u->selected || u->owner != owner || u->state != UNIT_ALIVE || u->recruit) continue;
		u->target = 0; u->npath = 0; u->wait = 0; u->tame = 0; u->site = 0; u->job = JOB_NONE; u->cast = 0; u->wayN = 0; unroam(u); u->close = 0; u->targetB = 0;
		if (u->nx >= 0) { u->path[0][0] = u->nx; u->path[0][1] = u->ny; u->npath = 1; }
	}
}

static int squaresApart(const Unit *a, const Unit *b)   /* Chebyshev distance between held squares */
{
	int ea = big(a), eb = big(b);
	int dx = a->sx + ea < b->sx ? b->sx - a->sx - ea : b->sx + eb < a->sx ? a->sx - b->sx - eb : 0;
	int dy = a->sy + ea < b->sy ? b->sy - a->sy - ea : b->sy + eb < a->sy ? a->sy - b->sy - eb : 0;
	return dx > dy ? dx : dy;
}

/* A unit lets go of its square k: free, or, where the map put several units on one square, the
 * square of another still standing on it (ours: else the others stand on a free square that a
 * passer-by may take, found by the bots on 3 Rivers Team, whose map puts three on one corner) */
static void letGo(Sim *s, int k, uint16_t me)
{
	const World *w = s->world; int j;
	if (s->occ[k] != me) return;
	s->occ[k] = 0;
	if (!s->stacked) return;
	for (j = 0; j < s->nUnit; j++) {
		const Unit *v = &s->unit[j];
		if (j + 1 != me && v->state == UNIT_ALIVE && v->sy * w->gw + v->sx == k && !isCloud(s, v)) { s->occ[k] = (uint16_t)(j + 1); return; }
	}
}

/* War Wind's vehicles that are wrecks when lost and when laid down: the Truck, Barge, Cruiser,
 * Ferry and the monument Truck (the Mondra Harth is a beast and the drones fly: as before). */
static int wrecks(const Unit *v) { return !rules2 && v->type >= SIM_VEHICLE && v->type < SIM_VEHICLE + 5; }

/* u lets go of what it holds at (x, y), but for what it holds at (kx, ky) (kx < 0: all of it). */
static void letGoBut(Sim *s, const Unit *u, int x, int y, int kx, int ky)
{
	const World *w = s->world;
	uint16_t me = (uint16_t)(u - s->unit + 1);
	int e = big(u), i, j;
	for (j = 0; j <= e; j++)
		for (i = 0; i <= e; i++) {
			int cx = x + i, cy = y + j;
			if (cx >= w->gw || cy >= w->gh || (kx >= 0 && cx >= kx && cx <= kx + e && cy >= ky && cy <= ky + e)) continue;
			letGo(s, cy * w->gw + cx, me);
		}
}

static void release(Sim *s, Unit *u)
{
	if (u->nx >= 0) letGoBut(s, u, u->nx, u->ny, -1, -1);
	letGoBut(s, u, u->sx, u->sy, -1, -1);
}

int simPuffFrame(const Puff *p)
{
	return 1 + (p->age - 1) / SIM_PUFF_STEP;
}

static void puff(Sim *s, int32_t x, int32_t y, uint16_t sprite)
{
	int i;
	for (i = 0; i < SIM_MAXPUFFS; i++)
		if (!s->puff[i].age) { s->puff[i] = (Puff){ (int16_t)(x >> 8), (int16_t)(y >> 8), 1, sprite }; return; }
}

/* The whole square root of v (0 for v <= 0), bit pair by bit pair. The loop is counted with an
 * int: bebbo's m68k gcc 6.5 tests a 64-bit "while (b)" after "b >>= 2" by the flags of the
 * shift's last instruction (roxr), which see only the low 32 bits, so every v of 2^32 or more
 * gave 0 on the V4 (a shot from more than ten squares away landed at once). */
static int32_t isqrt(int64_t v)
{
	uint64_t r = 0, b, x = (uint64_t)v; int k = 62;
	if (v <= 0) return 0;
	while (k > 0 && ((uint64_t)1 << k) > x) k -= 2;
	for (; k >= 0; k -= 2) {
		b = (uint64_t)1 << k;
		if (x >= r + b) { x -= r + b; r = (r >> 1) + b; } else r >>= 1;
	}
	return (int32_t)r;
}

#define CENTRE ((WORLD_TILE / 2) << 8)

static void hurt(Sim *s, Unit *u, Unit *v, int dmg);
static void hurtBuilding(Sim *s, Unit *u, int k, int dmg);
static int carries(const Sim *s, const Unit *u, int kind)   /* it has an item of that kind */
{
	return (u->item[0] && s->item[u->item[0] - 1] == kind) || (u->item[1] && s->item[u->item[1] - 1] == kind);
}
static int wanders(const Sim *s, const Unit *u);
static void strikeBuilding(Sim *s, Unit *u, int k, int ranged);

/* War Wind II's attack (WARWIND2.EXE 0x4518d0, 0x450e40, 0x4260d0): the chance to hit is 65 %
 * (the single-player game sets it by difficulty, not done) plus the attacker's aim, 15 more next
 * to the target, 10 less against a moving target (assumed to be what the target's flag 2 says;
 * the help has it), 10 more against a vehicle, 10 less against a humanoid; next to the target or hand-to-hand it rolls the
 * close damage as often as the close attack has shots, else the far one; every roll that hits
 * is low + 1 .. high less the target's armour, not below 0, and the sum is taken off. Not done:
 * 15 more from inside a tower, the songs, hunger and fuel, the cybernetics, stealth, a target
 * under ground. */
static void strike2(Sim *s, Unit *u, Unit *v, int ranged)
{
	const UnitStats *a = &s->stats[u->type], *d = &s->stats[v->type];
	int close = !ranged || a->kind == 9, shots = close ? a->shotsClose : a->shotsFar;
	int lo = close ? a->meleeMin : a->rangedMin, max = close ? a->melee : a->ranged;
	int chance = (u->owner < 9 ? s->hitChance[u->owner] : 65) + a->aim + (ranged ? 0 : 15) - (v->npath ? 10 : 0) - (v->air ? 20 : 0) + (d->cls == 2 ? 10 : 0) - (d->flags & 0x20000 ? 10 : 0) - starved2(s, u) * 30, total = 0, hit = 0, k;   /* 20 less at what is in the air (0x4518d0) */
	u->struck = s->tick ? s->tick : 1;
	if (v->dormant) {
		v->dormant = 0; v->waking = 1;
		v->target = (uint16_t)(u - s->unit + 1); v->tgx = v->tgy = -1; v->repath = 0;
	}
	for (k = 0; k < shots && max; k++) {
		int dmg;
		if ((int)rnd(s, 100) >= chance) continue;
		dmg = (lo + 1 + (max > lo ? (int)rnd(s, (uint32_t)(max - lo)) : 0)) * (u->rage ? 2 : 1) * (u->berserk ? 2 : 1);
		dmg += v->fx2 & (FX2_EYE | FX2_EARTH) ? 3 : -simArmour2(s, v);   /* under The Eye or Earth Form: 3 more and no armour (0x4530e0) */   /* a Rage Potion doubles it (0x4260d0); armour with what is held (0x425e30) */
		total += dmg > 0 ? dmg : 0; hit = 1;
	}
	if (!hit) { s->misses++; return; }
	s->hits++;
	hurt(s, u, v, total);
}

/* The same against a building: 30 more to hit, no armour (a building's is not found yet), and
 * the sum times the attacker's Destruction skill + 1 (0x4260d0). */
static void strikeBuilding2(Sim *s, Unit *u, int k, int ranged)
{
	const UnitStats *a = &s->stats[u->type];
	int close = !ranged || a->kind == 9, shots = close ? a->shotsClose : a->shotsFar;
	int lo = close ? a->meleeMin : a->rangedMin, max = close ? a->melee : a->ranged, chance = (u->owner < 9 ? s->hitChance[u->owner] : 65) + a->aim + 30 + (ranged ? 0 : 15) - starved2(s, u) * 30, total = 0, hit = 0, i;
	u->struck = s->tick ? s->tick : 1;
	for (i = 0; i < shots && max; i++) {
		if ((int)rnd(s, 100) >= chance) continue;
		total += (lo + 1 + (max > lo ? (int)rnd(s, (uint32_t)(max - lo)) : 0)) * (u->rage ? 2 : 1) * (u->berserk ? 2 : 1); hit = 1;
	}
	if (!hit) { s->misses++; return; }
	s->hits++;
	if (simSkill2(s, u, 4) > 0) total *= simSkill2(s, u, 4) + 1;
	hurtBuilding(s, u, k, total);
}

static void strike(Sim *s, Unit *u, Unit *v, int ranged)
{
	/* WW.EXE 0x45c3cc: the chance to hit is 70 % (by the difficulty option, s->hitChance), 10 more
	 * in melee, 10 less beyond 4 squares, plus the attacker's melee aim or less its ranged aim, 10
	 * less against a moving target; a hit rolls low + 1 .. high plus the bonus (0x429a28), less
	 * the target's armour. Not modelled: 10 less for a kind of ground under the target (0x424e4c),
	 * the side and object flags it tests. Melee next to the target, the ranged attack farther out. */
	const UnitStats *a = &s->stats[u->type], *d = &s->stats[v->type];
	int chance = (u->owner < 9 ? s->hitChance[u->owner] : 70) - (v->npath ? 10 : 0), max, lo, add, dmg, far;
	int useRanged = ranged;                             /* next to the target always melee: a Grenadier (melee 0-0) does nothing there (seen) */
	if (s->world->game == 2) { strike2(s, u, v, ranged); return; }
	max = useRanged ? a->ranged : a->melee;
	lo = useRanged ? a->rangedMin : a->meleeMin;
	add = useRanged ? a->rangedAdd : a->meleeAdd;
	far = squaresApart(u, v) > 4;
	chance += (useRanged ? -a->aimRanged : 10 + a->aimMelee) - (far ? 10 : 0) + (u->effect == EFF_QUEST ? 30 : 0);   /* Vision Quest +30 (WW.EXE) */
	if (simCrying(s, u)) chance -= 10;                   /* the Battle Cry (the help) */
	u->struck = s->tick ? s->tick : 1;                  /* stealth off for a while (help) */
	if (u->effect == EFF_SHIELD) u->effect = 0;          /* attacking ends Mind Shield (WW.EXE) */
	if (v->dormant) {                                   /* any attack wakes a creature lying low (seen) */
		v->dormant = 0; v->waking = 1;
		v->target = (uint16_t)(u - s->unit + 1); v->tgx = v->tgy = -1; v->repath = 0;
	}
	if (fledgling(s, v)) screamStart(s, v, u);           /* a blow at a Bonca Fledgling, landed or not (WW.EXE 0x45c9f2) */
	if ((int)rnd(s, 100) >= chance || !max || u->illusion) { s->misses++; return; }   /* an illusion's blows do nothing (WW.EXE) */
	dmg = lo + 1 + (max > lo ? (int)rnd(s, (uint32_t)(max - lo)) : 0) + add + (u->bio & SIM_BIO_STRENGTH ? 3 : 0) - d->armour - !!(v->bio & SIM_BIO_RESILIENCE);   /* help: Strength +3 damage, Resilience +1 armour */
	dmg += (u->effect == EFF_BOIL ? 10 : u->effect == EFF_QUEST ? 6 : 0) - (v->effect == EFF_BOIL ? 3 : 0);   /* Blood Boil +10 and +3 armour, Vision Quest +6 (WW.EXE) */
	if (simCrying(s, u)) dmg += 2;                       /* the Battle Cry (the help) */
	if (useRanged && carries(s, u, ITEM_ROUNDS)) dmg += 7;   /* Explosive Rounds: ranged hits +7 (WW.EXE 0x45b938) */
	if (v->owner < 9 && s->hitHarm[v->owner] && dmg > 0)   /* the difficulty: a percentage more or less, rounded (WW.EXE 0x45c793) */
		dmg += (dmg * s->hitHarm[v->owner] + (s->hitHarm[v->owner] > 0 ? 50 : -50)) / 100;
	if (dmg < 1) dmg = 1;                                /* a hit does at least 1 (WW.EXE 0x45aa4c) */
	s->hits++;
	hurt(s, u, v, dmg);
}

/* Unit u takes dmg hit points off v: v hits back if idle, or falls (and the clans' counts and
 * influence change). */
static void fired2(Sim *s, Unit *u, Unit *v);
static void hurt(Sim *s, Unit *u, Unit *v, int dmg)
{
	if (v->state != UNIT_ALIVE) return;                /* a drone in the air is never hurt (WW.EXE 0x45abbd) */
	if (isCloud(s, v)) return;                          /* nor a cloud */
	if (rules2 && v->berserk) return;                   /* War Wind II: nothing hurts a Raging Spirit gone berserk (0x44fb30) */
	if (rules2 && (v->fx2 & FX2_EARTH)) earthEnd2(s, v);  /* attacked: back from the tree (help) */
	if (v->dormant) {                                   /* anything that hurts it wakes it */
		v->dormant = 0; v->waking = 1;
		if (u) { v->target = (uint16_t)(u - s->unit + 1); v->tgx = v->tgy = -1; v->repath = 0; }
	}
	if (v->state == UNIT_WRECK) return;
	if (u) v->hitBy = (uint16_t)(u - s->unit + 1);
	if (v->hp > dmg) {
		v->hp = (uint16_t)(v->hp - dmg);
		event(s, SIM_EV_HURT, (int)(v - s->unit), v->x, v->y);
		if (rules2 && u && v->type >= 12) { fired2(s, u, v); return; }   /* War Wind II: by its stance */
		if (u && !v->target && (!v->npath || wanders(s, v)) && (s->stats[v->type].melee || s->stats[v->type].ranged) && !fledgling(s, v))   /* a Fledgling screams instead (0x45c9f2) */
			{ v->target = (uint16_t)(u - s->unit + 1); v->tgx = v->tgy = -1; v->repath = 0; }   /* hits back */
		return;
	}
	if (v->screamUntil) screamEnd(s, v);                 /* a Fledgling that dies screaming calls its Boncas off (0x45a256) */
	v->thief = 0; v->ring = 0;
	dropAll(s, v);
	if (v->bio && !simIsVehicle(v->type)) {                  /* Bio-Slag worth its upgrades (WW.EXE 0x45a1f4) */
		int b, n = 0;
		for (b = 0; b < 5; b++) n += v->bio >> b & 1;
		newItem(s, v->sx, v->sy, ITEM_BIOSLAG, n);
	}
	if (!rules2 && !v->illusion && !simIsVehicle(v->type) && (v->type == 0 || v->type == 5))   /* a Bonca's or Ionic Brakus's treasure */
		newItem(s, v->sx, v->sy, ITEM_RESOURCES, v->type == 0 ? 400 + (int)rnd(s, 200) : 600 + (int)rnd(s, 400));
	if (rules2 && v->tamer) {                             /* 0x44f000: its tamer may tame another (the game: a creature type or 0x65; here also one that died as a mount) */
		Unit *t = &s->unit[v->tamer - 1];
		if (t->tamed) t->tamed--;
		v->tamer = 0;
	}
	if (rules2 && !v->illusion && !v->aboard) {            /* 0x44f000: with Use Food a Bonca or Elder Bonca leaves Supplies of 400-599, an Ionic Brakus always Resources of 600-999 */
		if ((v->type == 0 || v->type == 2) && s->food) groundItem2(s, v->sx, v->sy, ITEM2_SUPPLIES, 400 + (int)rnd(s, 200));
		if (v->type == 10) groundItem2(s, v->sx, v->sy, ITEM2_RESOURCES, 600 + (int)rnd(s, 400));
	}
	if (!rules2 && simIsVehicle(v->type)) unloadAll(s, v);   /* War Wind (WW.EXE 0x45a7f4): a lost vehicle first unloads, as the order does (0x43d234);
	                                                            those who find no square to stand on (water all round) go down with it */
	if (simIsVehicle(v->type) || (rules2 && v->type == WW2_MOUNT)) {   /* those still aboard go down with it; War Wind II's mount: its rider is on foot again (the game's help) */
		int j;
		for (j = 0; j < SIM_CARGO; j++)
			if (v->cargo[j]) {
				Unit *p = &s->unit[v->cargo[j] - 1];
				v->cargo[j] = 0; p->aboard = 0; p->state = UNIT_ALIVE; p->sx = v->sx; p->sy = v->sy; p->nx = -1;
				/* WARWIND2.EXE 0x44f000: what a dying unit holds, riders too, is put down on its
				 * square where that is land, and is gone where it is not. Ours: one to a square
				 * here, so a rider gets the free square nearest the wreck (within two), and one
				 * that finds none is lost with it. */
				if (rules2 && !(s->world->ground[v->sy * s->world->gw + v->sx] & GROUND_WATER) && riderOut2(s, v, p)) continue;
				hurt(s, u, p, p->hp + 1);
			}
	}
	event(s, SIM_EV_DEATH, (int)(v - s->unit), v->x, v->y);
	if (rules2) {                                       /* what a mission's end asks about (0x44f000, 0x44fb30) */
		if (v->must) s->ev2 |= EV2_MUST;
		if (s->mission2 == 18 && v->owner == 2 && simRank(v->type) == 1) scatter18(s, v);
		if (v->type == 66 && v->owner == 3) s->ev2 |= EV2_T66;
		if (v->type == 91 && v->owner == 10) s->ev2 |= EV2_T91;
		if (u && (u->type == 0 || u->type == 2) && s->stats[v->type].cls == 1) s->ev2 |= EV2_BONCA;
	}
	v->hp = 0; v->dead = 0; v->npath = 0; v->target = 0; v->swing = 0; v->selected = 0;
	if (wrecks(v)) {                                        /* War Wind (0x45a7f4): a lost vehicle stays where it is, a wreck */
		if (v->nx >= 0) letGoBut(s, v, v->nx, v->ny, v->sx, v->sy);
		v->nx = v->ny = -1; v->x = (v->sx * WORLD_SQ) << 8; v->y = (v->sy * WORLD_SQ) << 8;
		v->state = UNIT_WRECK; v->job = JOB_NONE; v->route = 0;
	} else {
		v->state = UNIT_DYING;
		release(s, v);
	}
	s->deaths++;
	if (v->owner >= 1 && v->owner <= 8 && s->stats[v->type].group != 11) s->lost[v->owner]++;   /* creatures aside, as in clan */
	if (u && u->owner <= 8 && v->owner != u->owner) s->killed[u->owner]++;
	if (u && v->owner != u->owner) {                        /* influence (WW.EXE): +7 x the victim's life, -5 x for its owner; none when hurt by no one (an offensive wall) */
		long life = s->stats[v->type].hp;
		if (u->owner >= 1 && u->owner <= 8) { s->influence[u->owner] += 7 * life; if (s->influence[u->owner] > INFLUENCE_MAX) s->influence[u->owner] = INFLUENCE_MAX; }
		if (v->owner >= 1 && v->owner <= 8) { s->influence[v->owner] -= 5 * life; if (s->influence[v->owner] < 0) s->influence[v->owner] = 0; }
	}
	if (v->state == UNIT_WRECK) {                           /* and nobody's */
		Thing *t = &s->world->thing[v->thing];
		v->owner = 0; t->owner = 0; t->x = v->sx * WORLD_SQ; t->y = v->sy * WORLD_SQ; t->ox = t->oy = 0;
		setFrame(s, v);
	}
}

static void event(Sim *s, int kind, int a, int32_t x, int32_t y)   /* x, y: map pixels << 8 */
{
	if (s->nev >= (int)(sizeof s->ev / sizeof s->ev[0])) return;
	s->ev[s->nev].kind = (uint8_t)kind; s->ev[s->nev].a = (uint16_t)a;
	s->ev[s->nev].sx = (int16_t)((x >> 8) / WORLD_SQ); s->ev[s->nev].sy = (int16_t)((y >> 8) / WORLD_SQ); s->nev++;
}

static void shoot(Sim *s, Unit *u, Unit *v)
{
	int i;
	int32_t dx = v->x - u->x, dy = v->y - u->y, d = isqrt((int64_t)dx * dx + (int64_t)dy * dy);
	u->struck = s->tick ? s->tick : 1;                  /* firing shows it too */
	if (u->effect == EFF_SHIELD) u->effect = 0;
	for (i = 0; i < SIM_MAXSHOTS && s->shot[i].to; i++) ;
	if (i == SIM_MAXSHOTS) { strike(s, u, v, 1); return; }   /* no room: lands at once */
	s->shot[i].x = u->x + CENTRE + (d ? (int32_t)((int64_t)dx * SHOT_START / d) : 0);
	s->shot[i].y = u->y + CENTRE + (d ? (int32_t)((int64_t)dy * SHOT_START / d) : 0);
	s->shot[i].from = (uint16_t)(u - s->unit + 1); s->shot[i].to = (uint16_t)(v - s->unit + 1);
	s->shot[i].age = 0; s->shot[i].sprite = shotSprite(u->type);
	event(s, SIM_EV_FIRE, s->shot[i].sprite - 266, u->x, u->y);
	s->shots++;
}

static void flyShots(Sim *s)
{
	int i;
	for (i = 0; i < SIM_MAXPUFFS; i++)
		if (s->puff[i].age && ++s->puff[i].age > 3 * SIM_PUFF_STEP) s->puff[i].age = 0;
	for (i = 0; i < SIM_MAXSHOTS; i++) {
		Shot *h = &s->shot[i];
		Unit *v;
		int32_t dx, dy, d;
		if (!h->to) continue;
		if (h->to == SHOT_AT_BUILDING) {                /* at a building's middle */
			int k = h->tb - 1, cx, cy;
			const Thing *t = &s->world->thing[k];
			if ((t->kind != THING_BUILDING && !isWall(t)) || !s->bhp[k]) { puff(s, h->x, h->y, h->sprite); h->to = 0; continue; }
			cx = (t->x / WORLD_SQ + s->bstats[t->type].w / 2) * WORLD_SQ; cy = (t->y / WORLD_SQ + s->bstats[t->type].h / 2) * WORLD_SQ;
			dx = (cx << 8) + CENTRE - h->x; dy = (cy << 8) + CENTRE - h->y;
			d = isqrt((int64_t)dx * dx + (int64_t)dy * dy);
			if (d <= SHOT_SPEED) { puff(s, h->x, h->y, h->sprite); event(s, SIM_EV_LAND, h->sprite - 266, h->x, h->y); strikeBuilding(s, &s->unit[h->from - 1], k, 1); h->to = 0; continue; }
			if (++h->age % SHOT_TRAIL == 0) puff(s, h->x, h->y, h->sprite);
			h->x += (int32_t)((int64_t)dx * SHOT_SPEED / d); h->y += (int32_t)((int64_t)dy * SHOT_SPEED / d);
			continue;
		}
		v = &s->unit[h->to - 1];
		if (v->state != UNIT_ALIVE) { puff(s, h->x, h->y, h->sprite); h->to = 0; continue; }   /* fizzles */
		dx = v->x + CENTRE - h->x; dy = v->y + CENTRE - h->y;   /* follows its target */
		d = isqrt((int64_t)dx * dx + (int64_t)dy * dy);
		if (d <= SHOT_SPEED) {                          /* arrives: the burst, then the hit is rolled */
			puff(s, v->x + CENTRE, v->y + CENTRE, h->sprite);
			event(s, SIM_EV_LAND, h->sprite - 266, v->x, v->y);
			strike(s, &s->unit[h->from - 1], v, 1);
			h->to = 0;
			continue;
		}
		if (++h->age % SHOT_TRAIL == 0) puff(s, h->x, h->y, h->sprite);
		h->x += (int32_t)((int64_t)dx * SHOT_SPEED / d);
		h->y += (int32_t)((int64_t)dy * SHOT_SPEED / d);
	}
}

/* ---- buildings under attack ---- */

static void walkOut(Sim *s, Unit *u);

#define RUBBLE_STEPS (5 * SIM_HZ)      /* seen in the running game (2026-12-22, an Eaggra Greenhouse): on one capture of those taken every 5 s */
/* War Wind: a site in its rubble seconds. The original puts the building down with no life, as
 * a ruin (the rubble picture is a ruin's), and only its first stroke of work makes it a building
 * of the builder's race (WW.EXE 0x42ea08, the test for no life); a ruin is nobody's target. A
 * player's account too ("not attackable"). Ours keeps 2 points on it, so this stands in. */
static int inRubble(const Sim *s, int k)
{
	int i;
	if (rules2) return 0;
	for (i = 0; i < SIM_MAXSITES; i++) {
		const Site *t = &s->site[i];
		if (t->state == SITE_RISING && t->thing == k) return t->work < RUBBLE_STEPS && s->bstats[t->type].need > 2 * RUBBLE_STEPS;
	}
	return 0;
}

int simHostileBuilding(const Sim *s, const Unit *u, int k)
{
	const Thing *t;
	if (k < 0 || k >= s->world->nThing) return 0;
	t = &s->world->thing[k];
	if (isWall(t)) return !simAllied(s, u->owner, t->owner) && t->owner <= 8 && !t->hidden && s->bhp[k] > 0;      /* walls: anyone's but its own, nobody's too */
	return t->kind == THING_BUILDING && !simAllied(s, u->owner, t->owner) && t->owner != 0 && t->owner <= 8 && t->type < SIM_BUILDING_TYPES && s->bhp[k] && !inRubble(s, k);
}

/* Squares from u to building k's footprint (0 inside it, 1 next to it); its middle square. */
static void reshape(World *w, int x, int y);
static int pieceAt(const World *w, int x, int y);

/* A wall piece at 0 hit points is gone: its square opens, its neighbours take new shapes, nobody
 * goes on attacking it. */
static void breakWall(Sim *s, int k)
{
	World *w = s->world;
	Thing *t = &w->thing[k];
	int x = t->x / WORLD_SQ, y = t->y / WORLD_SQ, i;
	if (rules2) { breakPiece2(s, k); return; }
	s->bhp[k] = 0; t->hidden = 1; t->kind = THING_GONE;
	w->blocked[y * w->gw + x] = 0; w->ground[y * w->gw + x] &= (uint8_t)~GROUND_OFFWALL; pathsStale();
	for (i = 0; i < s->nUnit; i++) if (s->unit[i].targetB == k + 1) s->unit[i].targetB = 0;
	reshape(w, x, y);
}

static int buildingDist(const Sim *s, const Unit *u, int k, int *cx, int *cy)
{
	const Thing *t = &s->world->thing[k];
	int bw = isWall(t) ? 1 : s->bstats[t->type].w, bh = isWall(t) ? 1 : s->bstats[t->type].h;   /* a wall piece: its square */
	int x0 = t->x / WORLD_SQ, y0 = t->y / WORLD_SQ, x1 = x0 + bw - 1, y1 = y0 + bh - 1;
	int dx = u->sx < x0 ? x0 - u->sx : u->sx > x1 ? u->sx - x1 : 0;
	int dy = u->sy < y0 ? y0 - u->sy : u->sy > y1 ? u->sy - y1 : 0;
	if (cx) { *cx = x0 + bw / 2; *cy = y0 + bh / 2; }
	return dx > dy ? dx : dy;
}

/* War Wind's rubble, one picture a shape (RES.001 164-167: a home's, a long building's, an Inn's, a
 * Courthouse's): a fallen building, and a site for its first seconds. */
static const D3gr *rubbleSet(World *w, const BuildingStats *b)
{
	int area = b->w * b->h;
	const D3gr *rub = worldSet(w, 0, 164u + (area <= 9 ? 0 : area <= 12 ? 1 : area <= 16 ? 2 : 3));
	return rub && rub->count ? rub : NULL;
}

/* Building k falls: it becomes a ruin of nobody's, anyone inside is outside, recruits waiting in
 * it leave, a site going up is lost; influence as for a unit, with its hit points (WW.EXE). */
static void walkOutOf(Sim *s, Unit *u, int x0, int y0, int x1, int y1);
static void raze(Sim *s, Unit *u, int k)
{
	World *w = s->world;
	Thing *t = &w->thing[k];
	const BuildingStats *b = &s->bstats[t->type];
	int x0 = t->x / WORLD_SQ, y0 = t->y / WORLD_SQ, i;
	long life = b->hp;
	for (i = 0; i < s->nUnit; i++) {
		Unit *v = &s->unit[i];
		int inside = v->state == UNIT_ALIVE && v->sx >= x0 && v->sy >= y0 && v->sx < x0 + b->w && v->sy < y0 + b->h;
		if (v->targetB == k + 1) v->targetB = 0;
		if (!inside) continue;
		if (v->recruit) { release(s, v); v->state = UNIT_DEAD; v->hp = 0; w->thing[v->thing].hidden = 1; continue; }
		v->entering = 0;                                  /* the ruin still blocks: out they walk (assumed) */
		v->in[0] = (int16_t)x0; v->in[1] = (int16_t)y0; v->in[2] = (int16_t)(x0 + b->w); v->in[3] = (int16_t)(y0 + b->h);
		if (v->job == JOB_TRAIN || v->job == JOB_RESEARCH) v->job = JOB_NONE;
		if (!v->npath && v->nx < 0) walkOutOf(s, v, x0, y0, x0 + b->w, y0 + b->h);
	}
	for (i = 0; i < SIM_MAXSITES; i++)
		if (s->site[i].state != SITE_FREE && s->site[i].thing == k) {
			if (s->site[i].builder) s->unit[s->site[i].builder - 1].site = 0;
			s->site[i].state = SITE_FREE; s->site[i].thing = -1;
		}
	if (t->owner >= 1 && t->owner <= 8) {
		s->razed[t->owner]++;
		s->influence[t->owner] -= 5 * life; if (s->influence[t->owner] < 0) s->influence[t->owner] = 0;
	}
	if (u && u->owner >= 1 && u->owner <= 8) { s->influence[u->owner] += 7 * life; if (s->influence[u->owner] > INFLUENCE_MAX) s->influence[u->owner] = INFLUENCE_MAX; }
	t->owner = 0; s->bhp[k] = 0; t->frame = 2;                /* a ruin, nobody's (WW.EXE) */
	if (!rules2 && t->type < 24) {                          /* War Wind: drawn as rubble, one picture a shape (RES.001 164-167: a home's, a long building's, an Inn's, a Courthouse's; a player's account, and the pictures) */
		const D3gr *rub = rubbleSet(w, b);
		if (rub) { t->set = rub; t->frame = 0; }
	}
}

static void hurtBuilding(Sim *s, Unit *u, int k, int dmg)
{
	const Thing *t = &s->world->thing[k];
	int32_t ex = (int32_t)t->x << 8, ey = (int32_t)t->y << 8;
	if ((t->kind != THING_BUILDING && !isWall(t)) || !s->bhp[k] || inRubble(s, k)) return;
	if (rules2 && isWall(t) && ((u && u->owner == t->owner) || blastOwner2 == (int)t->owner || (dmg -= t->type == WW2_BARRICADE ? 3 : t->type == WW2_ALARM ? 1 : 0) <= 0)) return;   /* 0x44fb30: nothing from its own owner; the help's armour: a barricade 3, an alarm 1, a fence none */
	if (s->bhp[k] > dmg) { s->bhp[k] = (uint16_t)(s->bhp[k] - dmg); event(s, SIM_EV_STRUCT_HIT, k, ex, ey); return; }
	if (isWall(t)) { breakWall(s, k); event(s, SIM_EV_WALL_BROKEN, k, ex, ey); return; }
	raze(s, u, k);
	event(s, SIM_EV_RAZED, k, ex, ey);
}

/* A blow or bolt at a building or wall (WW.EXE 0x45c3cc): the chance to hit as for a unit, 10
 * higher, without the moving-target and distance terms worked out per square; the same roll; no
 * armour; a worker's blow counts double ("workers damage buildings quickly", help). */
static void strikeBuilding(Sim *s, Unit *u, int k, int ranged)
{
	const UnitStats *a = &s->stats[u->type];
	int useRanged = ranged, max = useRanged ? a->ranged : a->melee;
	int lo = useRanged ? a->rangedMin : a->meleeMin, add = useRanged ? a->rangedAdd : a->meleeAdd, dmg;
	int chance = (u->owner < 9 ? s->hitChance[u->owner] : 70) + 10 + (useRanged ? -a->aimRanged : 10 + a->aimMelee);
	if (s->world->game == 2) { strikeBuilding2(s, u, k, ranged); return; }
	u->struck = s->tick ? s->tick : 1;
	if ((int)rnd(s, 100) >= chance || !max) { s->misses++; return; }
	s->hits++;
	dmg = lo + 1 + (max > lo ? (int)rnd(s, (uint32_t)(max - lo)) : 0) + add + (u->bio & SIM_BIO_STRENGTH ? 3 : 0);
	if (a->group == 2) dmg *= 2;
	hurtBuilding(s, u, k, dmg);
}

static void shootBuilding(Sim *s, Unit *u, int k)
{
	int i, cx, cy;
	int32_t dx, dy, d;
	buildingDist(s, u, k, &cx, &cy);
	dx = ((cx * WORLD_SQ) << 8) - u->x; dy = ((cy * WORLD_SQ) << 8) - u->y;
	d = isqrt((int64_t)dx * dx + (int64_t)dy * dy);
	for (i = 0; i < SIM_MAXSHOTS && s->shot[i].to; i++) ;
	if (i == SIM_MAXSHOTS) { strikeBuilding(s, u, k, 1); return; }
	s->shot[i].x = u->x + CENTRE + (d ? (int32_t)((int64_t)dx * SHOT_START / d) : 0);
	s->shot[i].y = u->y + CENTRE + (d ? (int32_t)((int64_t)dy * SHOT_START / d) : 0);
	s->shot[i].from = (uint16_t)(u - s->unit + 1); s->shot[i].to = SHOT_AT_BUILDING; s->shot[i].tb = (uint16_t)(k + 1);
	s->shot[i].age = 0; s->shot[i].sprite = shotSprite(u->type);
	event(s, SIM_EV_FIRE, s->shot[i].sprite - 266, u->x, u->y);
	s->shots++;
}

void simOrderAttackBuilding(Sim *s, int owner, int k)
{
	int i;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (!u->selected || u->owner != owner || u->state != UNIT_ALIVE || u->recruit) continue;
		if (simIsDrone(u->type)) { launch(s, u, s->world->thing[k].x / WORLD_SQ, s->world->thing[k].y / WORLD_SQ); continue; }
		if (!simHostileBuilding(s, u, k)) continue;
		u->target = 0; u->targetB = (uint16_t)(k + 1); u->site = 0; u->job = JOB_NONE; u->cast = 0; u->wayN = 0; unroam(u); u->close = 0;
		u->tgx = u->tgy = -1; u->repath = 0;
	}
}

static void fight(Sim *s, Unit *u);
static int airFight2(Sim *s, Unit *u, int inReach, const Unit *v, int k, int range);
static void wayStep(Sim *s, Unit *u);
static int reach(const Unit *u, const UnitStats *a)   /* attack range; Vision Quest +4 for a shooter (WW.EXE) */
{
	if (u->close) return 1;                               /* ordered in hand to hand (SPACE + click, WW.EXE) */
	return (a->range ? a->range : 1) + (u->effect == EFF_QUEST && a->range > 1 ? 4 : 0);
}
/* An attack on a building under way: walk up until it is in reach, then strike or shoot. */
static void fightBuilding(Sim *s, Unit *u)
{
	const UnitStats *a = &s->stats[u->type];
	int k = u->targetB - 1, range = reach(u, a), d, cx, cy;
	if (!simHostileBuilding(s, u, k)) { u->targetB = 0; return; }
	if (u->nx >= 0) return;
	d = buildingDist(s, u, k, &cx, &cy);
	if (rules2 && airFight2(s, u, d <= range, NULL, k, range)) return;
	if (d <= range) {
		u->npath = 0;
		faceTo(u, cx - u->sx, cy - u->sy);
		if (!u->cool) { u->swing = 1; u->walked = 0; }
		return;
	}
	if (u->repath) { u->repath--; return; }
	if (u->npath && u->tgx == cx && u->tgy == cy) return;
	findPath(s, u, u->sx, u->sy, cx, cy, 1);
	if (!u->npath) { u->targetB = 0; s->stops++; return; }
	u->tgx = (int16_t)cx; u->tgy = (int16_t)cy; u->repath = SIM_HZ / 2;
}

/* Whether u may pick v as a target by itself (WW.EXE 0x471f48): only when one of the two is on a
 * human side (side flag 4, set from the player types as a game starts) or u is of side 9 or 11.
 * So creatures go only for the human's units, and computer sides start no fights of their own
 * accord: their attacks are orders. Units owned by nobody (creatures) are never picked. With no
 * human (tests), everyone else may. */
/* War Wind: the race building whose footprint holds (x, y): 1 + its World.thing, 0 none. */
static int houseAt(const Sim *s, int x, int y)
{
	const World *w = s->world; int i;
	if (rules2 || x < 0 || y < 0 || x >= w->gw || y >= w->gh || !w->blocked[y * w->gw + x]) return 0;
	for (i = 0; i < w->nBuilding; i++) {
		const Thing *t = &w->thing[w->building[i]];
		const BuildingStats *b;
		int x0, y0;
		if (t->kind != THING_BUILDING || t->type >= 24 || t->hidden || !s->bhp[w->building[i]]) continue;   /* a ruin shelters nobody (0x45d39c takes one in a ruin as outside) */
		b = &s->bstats[t->type]; x0 = t->x / WORLD_SQ; y0 = t->y / WORLD_SQ;
		if (x >= x0 && y >= y0 && x < x0 + b->w && y < y0 + b->h) return w->building[i] + 1;
	}
	return 0;
}

/* War Wind: may u hit v where they stand (WW.EXE 0x45d39c)? Yes when both are in the same
 * building or both outside. Otherwise only across a door: the one inside stands on its
 * building's door square and the other is outside. Never from one building into another. */
static int clear1(const Sim *s, const Unit *u, const Unit *v)
{
	int a, b;
	if (rules2) return 1;
	a = houseAt(s, u->sx, u->sy); b = houseAt(s, v->sx, v->sy);
	if (a == b) return 1;
	if (a && b) return 0;
	if (a) { const Thing *t = &s->world->thing[a - 1]; return u->sx == t->x / WORLD_SQ + door1[t->type][0] && u->sy == t->y / WORLD_SQ + door1[t->type][1]; }
	{ const Thing *t = &s->world->thing[b - 1]; return v->sx == t->x / WORLD_SQ + door1[t->type][0] && v->sy == t->y / WORLD_SQ + door1[t->type][1]; }
}

static int brawl;
void simBrawl(int on) { brawl = on != 0; }
static int selfTarget(const Sim *s, const Unit *u, const Unit *v)
{
	if (!clear1(s, u, v)) return 0;                     /* not into, out of or between buildings, but across a door (0x45d39c) */
	if (!rules2 && ai1Holds(s, u)) return 0;            /* a computer side with an even Stance: its units take no target themselves (0x477261) */
	if (!v->owner) return 0;                            /* nobody takes a creature on by itself (and an Initiate beside a Bonca didn't, seen) */
	if (!rules2 && v->type == SIM_VEHICLE + 5) return 0;   /* nor a Mondra Harth, whoever's: a vehicle in the original, and its target search looks at none (0x472690's callers) */
	if (!rules2 && wrecks(u) && !u->ferry && !simPassengers(u)) return 0;   /* War Wind: an empty vehicle does nothing (the help) */
	if (rules2 && v->air && s->stats[u->type].kind > 7) return 0;   /* War Wind II: its kind of attack does not reach what is in the air (0x42e0f0) */
	if (rules2 && (v->under || v->dig)) return 0;       /* nor anything the Burrower while it is going under, under or coming up (0x453ae0) */
	return brawl || !simPersons(s) || simPerson(s, u->owner) || simPerson(s, v->owner) || u->owner == 9 || u->owner == 11;
}

/* The Bonca and the Bonca Fledgling wander [seen]: a Bonca watched in the game moved about within a
 * few squares, now and then, and left an idle Initiate beside it alone for 40 seconds. WW.EXE's
 * idle routine skips the target search for a unit that is walking (state 1). Which other creatures
 * wander, and how far and how often, are not found in the code: guessed from what was seen. */
/* The Slinck Weed bites what comes beside it and does not follow [seen, 2026-12-07: an Initiate
 * beside one died in about 6 s; a Cavalier that rode off 20 squares was not followed]. The
 * Snipethorn (a plant too) and the Countenance (speed 0 in the table) are taken to be the same. */
/* The Slinck Weed once it is up is not rooted [seen in the original, 2026-12-25, The Thieves
 * Corridor: it killed a Biker that came beside it, then walked some five squares to the next and
 * killed that; it then stood, turning, for the five minutes watched, units two squares off in a
 * building it could not reach: it did not lie down again]. */
static int rooted(const Sim *s, const Unit *u) { return rules2 ? u->type < 12 && (s->stats[u->type].flags & 0x80000) != 0 : s->stats[u->type].group == 11 && u->type == 2; }
static int bites(const Sim *s, const Unit *u) { return rules2 ? rooted(s, u) : s->stats[u->type].group == 11 && (u->type == 2 || u->type == 10); }   /* the plants the computer's units keep clear of */   /* War Wind II: its three plant creatures (5, 7, 11; assumed). The flag alone is every plant: the Eaggra carry it too, and they walk */

static int wanders(const Sim *s, const Unit *u) { return !rules2 && s->stats[u->type].group == 11 && u->owner == 0 && (u->type == 0 || u->type == 1 || u->type == 4 || u->type == 5 || u->type == 11); }   /* the Bonca, its Fledgling, the Foul Fess, the Ionic Brakus and the Snipethorn (WW.EXE 0x477e7c) */

static void fight(Sim *s, Unit *u)
{
	Unit *v;
	const UnitStats *a = &s->stats[u->type];
	int range;
	if (u->cool) u->cool--;
	if (!rules2 && wrecks(u) && !u->ferry && !simPassengers(u)) { u->target = 0; u->targetB = 0; u->autoT = 0; return; }   /* War Wind: an empty vehicle does nothing, fired on or not (the help: it does not move unless occupied) */
	if (u->waking) { if (++u->waking > 3 * WAKE_STEP) u->waking = 0; return; }
	if ((s->stats[u->type].melee || s->stats[u->type].ranged) && (u->dormant || (rules2 && s->stats[u->type].group == 11 && !u->target && !u->npath)) && !(u->sflags & SF_PASSIVE) && (s->tick + (uint32_t)(u - s->unit)) % GUARD_EVERY == 0) {
		/* creatures go for another side's unit that comes next to them. War Wind: only those lying low,
		 * the Slinck Weed for one within a square and the Rubble Fiend within three (WW.EXE 0x4746e4);
		 * the others look around in wildlife() */
		int j, near = !rules2 && u->type == 7 ? 3 : 1;
		for (j = 0; j < s->nUnit; j++) {
			Unit *o = &s->unit[j];
			if (o->state != UNIT_ALIVE || s->stats[o->type].group == 11 || !simHostile(s, u, o) || !selfTarget(s, u, o) || squaresApart(u, o) > near || simStealth(s, o) == 4) continue;   /* not the Invisible */
			if (rules2 && (u->stance == STANCE2_EVASIVE || (u->type < 12 && skill2(s, o, 0) >= 1))) continue;   /* War Wind II: the pacified pick nobody; a creature leaves alone who has Animal handling (0x450ed0) */
			u->target = (uint16_t)(j + 1); u->tgx = u->tgy = -1; u->repath = 0;
			break;
		}
	}
	if (u->dormant) {
		if (!u->target) return;
		u->dormant = 0; u->waking = 1;                  /* gets up first, then fights */
		return;
	}
	if (u->swing) {                                     /* an attack under way plays out */
		v = u->target ? &s->unit[u->target - 1] : NULL;
		if (u->swing + 1 == SWING_HIT && !v && u->targetB && simHostileBuilding(s, u, u->targetB - 1)) {
			int k = u->targetB - 1;
			event(s, SIM_EV_ATTACK, (int)(u - s->unit), u->x, u->y);
			if (buildingDist(s, u, k, NULL, NULL) > 1 && a->ranged) shootBuilding(s, u, k);
			else strikeBuilding(s, u, k, 0);
		}
		if (++u->swing == SWING_HIT && v && v->state == UNIT_ALIVE) {
			int tamed = 0;
			if (rules2 && u->tame && u->tame == u->target && (tamed = tame2(s, u, v)) < 0) { u->target = 0; u->tame = 0; u->swing = 0; return; }   /* not an animal of nobody's: it stops (0x42dd30) */
			event(s, SIM_EV_ATTACK, (int)(u - s->unit), u->x, u->y);
			if (squaresApart(u, v) > 1 && a->ranged) shoot(s, u, v);
			else strike(s, u, v, 0);
			if (tamed) { u->target = 0; u->tame = 0; u->autoT = 0; if (v->state == UNIT_ALIVE && v->target == (uint16_t)(u - s->unit + 1)) v->target = 0; }   /* the blow landed all the same; the tamer stops (ours: and its animal does not turn on it) */
		}
		if (u->swing > 4 * SWING_STEP) { u->swing = 0; u->cool = a->delay ? a->delay : SIM_HZ; if (u->effect == EFF_BOIL) u->cool /= 2; if (simCrying(s, u)) u->cool = (uint16_t)(u->cool * 3 / 4); if (u->rage) u->cool = (uint16_t)(u->cool * 3 / 4); if (u->berserk) u->cool = (uint16_t)(u->cool * 3 / 4); }   /* Blood Boil: twice as fast (WW.EXE) */
		return;
	}
	if (!u->target && u->targetB) { fightBuilding(s, u); return; }
	if (!u->target) return;
	v = &s->unit[u->target - 1];
	if (v->state != UNIT_ALIVE) { u->target = 0; return; }
	if (u->nx >= 0) return;                             /* finish the step first */
	if (rules2 && v->air && a->kind > 7) { u->target = 0; u->autoT = 0; return; }   /* War Wind II: out of its attack's reach in the air (0x42e0f0) */
	if (rules2 && (v->under || v->dig)) { u->target = 0; u->autoT = 0; return; }   /* a Burrower in the ground is no target (0x453ae0) */
	range = reach(u, a);
	if (rules2 && airFight2(s, u, squaresApart(u, v) <= range, v, -1, range)) return;
	if (!clear1(s, u, v)) {                             /* War Wind: a wall between them (0x45d39c) */
		int k = houseAt(s, v->sx, v->sy);
		if (u->autoT || rooted(s, u) || s->stats[u->type].group == 11) { u->target = 0; u->autoT = 0; return; }   /* one it chose itself: let go; it does not run out or in after it */
		if (k && outdoor1[u->type]) { u->target = 0; return; }   /* it cannot follow inside */
		if (k && !inFootprint(u, v->sx, v->sy)) {       /* ordered: in by the door after it (ours; the original's order is not read) */
			const Thing *t = &s->world->thing[k - 1]; const BuildingStats *b = &s->bstats[t->type];
			setIn(u, t->x / WORLD_SQ, t->y / WORLD_SQ, t->x / WORLD_SQ + b->w, t->y / WORLD_SQ + b->h);
			u->npath = 0;
		}
		range = 0;                                      /* walk on until nothing is between them */
	}
	if (range && squaresApart(u, v) <= range) {
		u->npath = 0;
		faceTo(u, v->sx - u->sx, v->sy - u->sy);
		if (!u->cool) { u->swing = 1; u->walked = 0; }   /* the delay counts from the end of the swing (seen) */
		return;
	}
	if (rooted(s, u)) { u->target = 0; return; }        /* a plant does not follow */
	if (rules2 && u->autoT && (u->stance & 1)) { u->target = 0; u->autoT = 0; return; }   /* War Wind II: holding its ground (defensive, evasive), it lets go of a target it chose itself (0x42e0f0) */
	if (u->repath) { u->repath--; return; }
	if (u->npath && v->sx == u->tgx && v->sy == u->tgy) return;
	/* walk towards it, round units standing still, to the nearest square it can reach; it stops
	 * as soon as the target is in reach */
	findPath(s, u, u->sx, u->sy, v->sx, v->sy, 1);
	if (u->npath && u->path[0][0] == v->sx && u->path[0][1] == v->sy) u->npath--, memmove(u->path, u->path + 1, sizeof u->path[0] * (size_t)u->npath);
	if (!u->npath) { u->target = 0; s->stops++; return; }   /* no way to get closer: give up */
	u->tgx = v->sx; u->tgy = v->sy; u->repath = SIM_HZ / 2;
}

/* ---- buildings ---- */

int simPathLength(const Sim *s, int unit, int tx, int ty)
{
	static Unit tmp;
	int n;
	if (unit < 0 || unit >= s->nUnit) return -1;
	tmp = s->unit[unit];
	n = findPath(s, &tmp, tmp.sx, tmp.sy, tx, ty, 0);
	if (n <= 0) return tmp.sx == tx && tmp.sy == ty ? 0 : -1;
	return abs(tmp.path[0][0] - tx) <= 1 && abs(tmp.path[0][1] - ty) <= 1 ? n : -1;
}

/* Where the builder stands in the footprint: its middle in War Wind; in War Wind II one square in
 * from the top left (0x42ef70 takes the footprint from the square before the one ordered). */
static int spotX(const BuildingStats *b) { return rules2 ? b->w > 1 : b->w / 2; }
static int spotY(const BuildingStats *b) { return rules2 ? b->h > 1 : b->h / 2; }

int simLeader2(const Sim *s, int player)
{
	int i;
	if (player == s->human && s->leaderUnit) {
		const Unit *u = &s->unit[s->leaderUnit - 1];
		return simAlive(u) && u->owner == player ? s->leaderUnit - 1 : -1;
	}
	for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == player && simAlive(&s->unit[i]) && simRank(s->unit[i].type) == 1) return i;   /* also one riding in a vehicle */
	return -1;
}

int simSide2(int type) { return type < 12 ? 0 : type < 31 ? 1 : type < 49 ? 2 : type < 66 ? 3 : type < 86 ? 4 : 0; }   /* 0x465460 */
int simBuildingSide2(int type) { return type < 0 ? 0 : type < 10 ? 1 : type < 21 ? 2 : type < 31 ? 3 : type < 40 ? 4 : 0; }

/* War Wind II (0x492fe0): every square of the footprint, and of the row above and the row below
 * it unless the building is of kind 2, is ground the builder walks on with no tree, building or
 * other unit; a Butanium Synth or Refinery (19, 30) only with its top left square on butanium
 * (the square features 252-255). Taken as: land, since every builder walks. */
static int canPlace2(const Sim *s, int type, int sx, int sy, int builder)
{
	const World *w = s->world; const BuildingStats *b;
	int x, y, m;
	if (!simBuildingSide2(type)) return 0;
	b = &s->bstats[type]; m = b->kind != 2;
	if (sx < 0 || sy - m < 0 || sx + b->w > w->gw || sy + b->h + m > w->gh) return 0;
	if ((type == 19 || type == 30) && !(w->ground[sy * w->gw + sx] & GROUND_BUTANIUM)) return 0;
	for (y = sy - m; y < sy + b->h + m; y++)
		for (x = sx; x < sx + b->w; x++) {
			int k = y * w->gw + x, o = s->occ[k];
			if (w->blocked[k] || (w->ground[k] & (GROUND_FOREST | GROUND_WATER))) return 0;
			if (o && o - 1 != builder) return 0;
		}
	for (x = 0; x < SIM_MAXSITES; x++) {
		const Site *t = &s->site[x]; const BuildingStats *tb = &s->bstats[t->type];
		if (t->state == SITE_WAITING && sx < t->sx + tb->w && t->sx < sx + b->w && sy - m < t->sy + tb->h && t->sy < sy + b->h + m) return 0;
	}
	return 1;
}

int simCanPlace(const Sim *s, int type, int sx, int sy, int builder)
{
	const World *w = s->world; const BuildingStats *b;
	int x, y;
	if (rules2) return canPlace2(s, type, sx, sy, builder);
	if (type < 0 || type >= RACE_BUILDINGS) return 0;
	b = &s->bstats[type];
	if (sx < 0 || sy < 0 || sx + b->w > w->gw || sy + b->h > w->gh) return 0;
	if (builder >= 0 && builder < s->nUnit && simPerson(s, s->unit[builder].owner)) {
		/* A person's building, WW.EXE 0x44c434 (the test behind the outline; the click sends the order
		 * with no second test): the footprint and one row above and one below it, none at the sides.
		 * Each square must be one the builder may stand on, hold no other unit and no building, and
		 * be bare ground, plants 4 and 5 or crystal debris 10 and 11 (the map word's type 31, 4, 5,
		 * 10, 11: any other plant refuses. The game's 2, 3, 8 and 9 are a stump or rubble not yet
		 * seen, which turn 4, 5, 10 and 11 in sight; ours are frames 2 and 8 at once). The computer's own
		 * test (0x4796e8) differs: two rows, and trees and crystals are cleared first. */
		if (sy < 1 || sy + b->h > w->gh - 1) return 0;       /* the game keeps the outline a row inside the map */
		for (y = sy - 1; y <= sy + b->h; y++)
			for (x = sx; x < sx + b->w; x++) {
				int k = y * w->gw + x, o = s->occ[k], pl = w->plant ? w->plant[k] : -1;
				int t = pl >= 0 && w->thing[pl].kind == THING_PLANT && !w->thing[pl].hidden ? w->thing[pl].frame : 31;   /* a tree cut down is bare ground to us */
				if (w->blocked[k] || (w->ground[k] & GROUND_WATER) || (o && o - 1 != builder)) return 0;
				if (t != 31 && t != 2 && t != 8) return 0;
			}
	}
	for (y = sy; y < sy + b->h; y++)
		for (x = sx; x < sx + b->w; x++) {
			int k = y * w->gw + x, o = s->occ[k];
			if (w->blocked[k] || (w->ground[k] & (GROUND_FOREST | GROUND_WATER)) || (rules2 && (w->ground[k] & GROUND_CRYSTAL))) return 0;   /* War Wind: a standing crystal is blocked anyway; its debris takes a building (seen in the running game, Shama'Li 6: a Courthouse inside the ring) */
			if (o && o - 1 != builder) return 0;
		}
	for (x = 0; x < SIM_MAXSITES; x++) {                     /* nor over another planned building */
		const Site *t = &s->site[x]; const BuildingStats *tb = &s->bstats[t->type];
		if (t->state == SITE_WAITING && sx < t->sx + tb->w && t->sx < sx + b->w && sy < t->sy + tb->h && t->sy < sy + b->h) return 0;
	}
	return 1;
}

static void moveOne(Sim *s, int unit, int x, int y)    /* a move order for one unit alone */
{
	int j;
	uint8_t *sel = malloc((size_t)s->nUnit);
	if (!sel) return;
	for (j = 0; j < s->nUnit; j++) { sel[j] = s->unit[j].selected; s->unit[j].selected = j == unit; }
	{
		Unit *u = &s->unit[unit]; uint8_t job = u->job, roam = u->roam; uint16_t site = u->site;
		simOrderMove(s, u->owner, x, y);
		u->job = job; u->site = site; u->roam = roam;       /* the engine's own move: an explorer goes on exploring */
	}
	for (j = 0; j < s->nUnit; j++) s->unit[j].selected = sel[j];
	free(sel);
}

/* Out of the building in u->in[]: to the free square nearest below its middle, in rings round
 * it (below the middle first: assumed). */
static int inFootprint(const Unit *u, int x, int y)
{
	return x >= u->in[0] && y >= u->in[1] && x < u->in[2] && y < u->in[3];
}

static void walkOutOf(Sim *s, Unit *u, int x0, int y0, int x1, int y1)
{
	const World *w = s->world;
	int r, x, y, bx = -1, by = -1; long bd = 0;
	int cx = (x0 + x1) / 2, cy = y1;
	for (r = 1; r <= 8 && bx < 0; r++)
		for (y = y0 - r; y < y1 + r; y++)
			for (x = x0 - r; x < x1 + r; x++) {
				long d;
				if (x >= x0 - r + 1 && x < x1 + r - 1 && y >= y0 - r + 1 && y < y1 + r - 1) continue;   /* the ring only */
				if (x < 0 || y < 0 || x >= w->gw || y >= w->gh || w->blocked[y * w->gw + x] || s->occ[y * w->gw + x]) continue;
				if (u->swims != !!(w->ground[y * w->gw + x] & GROUND_WATER)) continue;
				d = (long)(x - cx) * (x - cx) + (long)(y - cy) * (y - cy);
				if (bx < 0 || d < bd) { bx = x; by = y; bd = d; }
			}
	if (bx >= 0) moveOne(s, (int)(u - s->unit), bx, by);
}

static void walkOut(Sim *s, Unit *u) { walkOutOf(s, u, u->in[0], u->in[1], u->in[2], u->in[3]); }

/* War Wind: what a side has promised and not yet paid: its plans no builder has reached, and the
 * vehicles its workers are on their way to lay down. A new plan or vehicle needs its price on
 * top of that (ours: so that nobody, the computer players least of all, plans more than it has). */
static int raceOf(const Unit *u);
static const uint8_t repairPrice[4] = { 2, 1, 1, 2 };   /* a stroke of two points, by race (the help says "per point"; read from the running game's memory, 2026-12-23: a Shama'Li paid 366 for 366 points, an Obblinox 128 for 256) */
static long promised(const Sim *s, int owner)
{
	long n = 0; int i;
	if (rules2) return 0;
	for (i = 0; i < SIM_MAXSITES; i++) if (s->site[i].state == SITE_WAITING && s->site[i].owner == owner) n += s->bstats[s->site[i].type].price;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner == owner && u->state == UNIT_ALIVE && u->job == JOB_VEHICLE && u->vehType < 6 && !u->making) n += s->vehiclePrice[u->vehType][raceOf(u) < 0 ? 0 : raceOf(u)];
	}
	return n;
}

int simOrderBuild(Sim *s, int owner, int builder, int type, int sx, int sy)
{
	Unit *u; const BuildingStats *b; int i;
	if (builder < 0 || builder >= s->nUnit || s->unit[builder].owner != owner || s->unit[builder].state != UNIT_ALIVE) return -1;
	if ((i = simMayBuild(s, builder, type)) != 0) return i;
	if (!simCanPlace(s, type, sx, sy, builder)) return -1;
	if (rules2 && !worldSet(s->world, 0, (unsigned)(s->world->buildingArt + type))) return -1;   /* no picture for it */
	b = &s->bstats[type];
	for (i = 0; i < SIM_MAXSITES && s->site[i].state != SITE_FREE; i++) ;
	if (i == SIM_MAXSITES) return -1;
	if (rules2) s->resources[owner] -= b->price;           /* War Wind: paid when the builder gets there (below) */
	s->site[i].state = SITE_WAITING; s->site[i].type = (uint8_t)type; s->site[i].owner = (uint8_t)owner; s->site[i].left = 0;
	s->site[i].sx = (int16_t)sx; s->site[i].sy = (int16_t)sy; s->site[i].thing = -1;
	s->site[i].builder = (uint16_t)(builder + 1); s->site[i].work = 0;
	u = &s->unit[builder];
	u->job = JOB_NONE; u->target = 0;                       /* building is its job now (its loads stay with it) */
	moveOne(s, builder, sx + spotX(b), sy + spotY(b));       /* to the middle of the site (seen) */
	u->site = (uint16_t)(i + 1);
	return 0;
}

int simSiteAt(const Sim *s, int owner, int sx, int sy)
{
	int i;
	for (i = 0; i < SIM_MAXSITES; i++) {
		const Site *t = &s->site[i];
		const BuildingStats *b = &s->bstats[t->type];
		if ((t->state == SITE_WAITING || t->state == SITE_RISING) && t->owner == owner &&
		    sx >= t->sx && sy >= t->sy && sx < t->sx + b->w && sy < t->sy + b->h) return i;
	}
	return -1;
}

int simOrderResume(Sim *s, int owner, int unit, int site)
{
	Unit *u; Site *t; const BuildingStats *b; int g;
	if (unit < 0 || unit >= s->nUnit || site < 0 || site >= SIM_MAXSITES) return -1;
	u = &s->unit[unit]; t = &s->site[site]; b = &s->bstats[t->type];
	g = simWorkGroup(s, u);
	if (rules2) g = simSkill2(s, u, 2) >= 1 ? 2 : 0;   /* whoever has the building skill */
	if (u->owner != owner || u->state != UNIT_ALIVE || u->recruit || (g != 2 && g != 3) || t->owner != owner ||
	    (t->state != SITE_WAITING && t->state != SITE_RISING)) return -1;
	if (t->builder && t->builder - 1 != unit) {             /* one builder at a time */
		const Unit *v = &s->unit[t->builder - 1];
		if (v->state == UNIT_ALIVE && v->site == site + 1) return -1;
	}
	u->job = JOB_NONE; u->target = 0;
	if (t->state == SITE_RISING) setIn(u, t->sx, t->sy, t->sx + b->w, t->sy + b->h);   /* it may walk into what stands */
	moveOne(s, unit, t->sx + spotX(b), t->sy + spotY(b));
	u->site = (uint16_t)(site + 1);
	t->builder = (uint16_t)(unit + 1);
	return 0;
}

/* Seen in the game: nothing shows until the builder reaches the middle of the site; then the
 * building stands as frame 2 (its damaged, open picture) with the builder inside, frame 0 (open)
 * from about halfway, and when done frame 1 (roofed), or 0 while units are inside. */
static void buildSites(Sim *s)
{
	World *w = s->world; int i, x, y;
	for (i = 0; i < SIM_MAXSITES; i++) {
		Site *t = &s->site[i];
		const BuildingStats *b = &s->bstats[t->type];
		Unit *u = t->builder ? &s->unit[t->builder - 1] : NULL;
		int working;
		if (t->state == SITE_FREE) continue;
		if (t->state == SITE_DONE) continue;
		working = u && u->state == UNIT_ALIVE && u->site == i + 1 && !u->npath && u->nx < 0 &&
		          u->sx == t->sx + spotX(b) && u->sy == t->sy + spotY(b);
		if (!working) {
			if (u && (u->state != UNIT_ALIVE || u->site != i + 1)) t->builder = 0;   /* sent elsewhere: it waits */
			/* War Wind: the building job is free to its end only for the worker who began it and
			 * stays (WW.EXE 0x42ea08 pays nothing); anyone's work on it afterwards is the repair
			 * stroke, which pays before each (0x42edd0, through 0x421844). A player's account too. */
			if (!rules2 && t->state == SITE_RISING) t->left = 1;
			if (!rules2 && t->state == SITE_RISING && !t->builder && simPerson(s, t->owner)) {
				/* A person's builder gone from it: the job is over for good. What stands is a building
				 * like any other, at the hit points it got to, and only the Repair command raises
				 * them (a player's account, 2026-12-25, and WW.EXE has no "going up" state to come
				 * back to). The computer players' workers still hand a site on (ai.c, ai1.c). */
				w->thing[t->thing].set = worldSet(w, 0, b->sprite);
				t->state = SITE_DONE; s->built[t->owner]++;
				continue;
			}
			if (!t->builder && t->state == SITE_WAITING) {
				/* Nothing stands yet and nobody is coming (ours; a player reported the price gone and no
				 * building, 2026-12): after two seconds without a builder the plan is dropped and its
				 * price given back (a computer player hands a plan to another worker within that; `work`
				 * counts the wait, it is not used before the building stands). What the original does
				 * here has not been watched. */
				if (++t->work > 2 * SIM_HZ) { if (rules2) s->resources[t->owner] += b->price; t->state = SITE_FREE; }
				continue;
			}
			if (t->state == SITE_WAITING) t->work = 0;
			if (u && t->state == SITE_WAITING && !u->npath && u->nx < 0 && s->tick % 30 == (uint32_t)i % 30) {
				/* Its builder stands still somewhere else (ours; the bots found plans left for ever with their
				 * price paid): whoever stands on the middle steps off, the builder tries again, and a site it
				 * cannot walk to is dropped and its price given back. */
				int cx = t->sx + spotX(b), cy = t->sy + spotY(b), o = s->occ[cy * w->gw + cx];
				if (o && o - 1 != t->builder - 1) {
					Unit *v = &s->unit[o - 1];
					if (!v->npath && v->nx < 0) walkOutOf(s, v, t->sx, t->sy, t->sx + b->w, t->sy + b->h);
				}
				else if (simPathLength(s, t->builder - 1, cx, cy) < 0) {
					if (rules2) s->resources[t->owner] += b->price;
					t->state = SITE_FREE; t->builder = 0; u->site = 0;
					if (simPerson(s, t->owner)) event(s, SIM_EV_NOWAY, t->owner, u->x, u->y);
				}
				else { moveOne(s, t->builder - 1, cx, cy); u->site = (uint16_t)(i + 1); }
			}
			continue;
		}
		if (t->state == SITE_WAITING) {                         /* the builder is there: it goes up */
			int k, j, clear = 1;
			for (j = 0; j < s->nUnit; j++) {                    /* once nobody else stands on it (others step off: assumed) */
				Unit *v = &s->unit[j];
				int on = v->sx >= t->sx && v->sy >= t->sy && v->sx < t->sx + b->w && v->sy < t->sy + b->h;
				if (v == u || v->state != UNIT_ALIVE) continue;
				if (v->in[2] && inFootprint(v, v->sx, v->sy)) on = 0;   /* in a building of its own: only if it is stepping out onto the site (the War Wind II sweep found a worker walled in) */
				if (!on && v->nx >= 0) on = v->nx >= t->sx && v->ny >= t->sy && v->nx < t->sx + b->w && v->ny < t->sy + b->h;
				if (!on) continue;
				clear = 0;
				if (!v->npath && v->nx < 0) walkOutOf(s, v, t->sx, t->sy, t->sx + b->w, t->sy + b->h);
			}
			if (!clear) continue;
			if (!rules2) {
				/* War Wind: the price goes as the builder gets there and the rubble appears, not when
				 * the place is chosen (seen: Obblinox 1, a Dormitory, 5000 for the four seconds the
				 * Worker walked, 4400 from the first picture of the site; as a vehicle's, 0x436568).
				 * Ours: without the price by then the plan is dropped. */
				if (s->resources[t->owner] < b->price) {
					t->state = SITE_FREE; t->builder = 0; u->site = 0;
					if (simPerson(s, t->owner)) event(s, SIM_EV_NOFUNDS, t->owner, u->x, u->y);
					continue;
				}
				s->resources[t->owner] -= b->price;
			}
			k = rules2 ? worldAddThing(w, t->sx, t->sy, THING_BUILDING, t->type, t->owner, worldSet(w, 0, (unsigned)(w->buildingArt + t->type)), 1)   /* its damaged picture while it rises (ours) */
			           : worldAddThing(w, t->sx, t->sy, THING_BUILDING, t->type, t->owner, worldSet(w, 0, b->sprite), 2);
			if (k < 0) continue;
			event(s, SIM_EV_FOUND, t->owner, ((t->sx * WORLD_SQ) << 8), ((t->sy * WORLD_SQ) << 8));
			t->thing = k; t->state = SITE_RISING; t->work = 0; s->bhp[k] = 2;       /* rises from nothing, 2 points a step (WW.EXE) */
			for (y = t->sy; y < t->sy + b->h; y++)
				for (x = t->sx; x < t->sx + b->w; x++) {
					int it = rules2 ? simItemAt(s, x, y) : -1;
					w->blocked[y * w->gw + x] = 1; pathsStale();
					if (it >= 0) { s->item[it] = 0; w->thing[it].kind = THING_GONE; }   /* War Wind II: what lies under a new building is gone (0x4926e0) */
				}
			setIn(u, t->sx, t->sy, t->sx + b->w, t->sy + b->h);
		}
		if (!u->swing && t->work % (WORK_SWING + 1) == 0) { u->swing = 1; u->walked = 0; event(s, SIM_EV_WORK, t->builder - 1, u->x, u->y); }   /* the builder's strokes show and sound, as a repairer's do (a player missed them, 2026-12) */
		if (rules2) {                                           /* nothing for the first half of its time, then 2 points a step of its own */
			long past = (long)++t->work - (long)b->first, hp = past < 0 ? 2 : 2 + 2 * (past * 16 / ((long)SIM_HZ * b->per));
			s->bhp[t->thing] = (uint16_t)(hp < b->hp ? hp : b->hp);   /* (the game shows 0 until then; 2 here, as 0 is a ruin) */
		}
		else if (++t->work % b->step == 0) {
			if (t->left) {                                      /* resumed: each two points at the repair price, or the work stops */
				int race = raceOf(u) < 0 ? 0 : raceOf(u);
				if (s->resources[t->owner] < repairPrice[race]) { t->work--; u->site = 0; continue; }
				s->resources[t->owner] -= repairPrice[race];
			}
			s->bhp[t->thing] = (uint16_t)(s->bhp[t->thing] + 2 < b->hp ? s->bhp[t->thing] + 2 : b->hp);
		}
		if (rules2 ? s->bhp[t->thing] >= b->hp || s->quickWork : t->work >= b->need || s->quickWork) {              /* done: the builder walks out below it (assumed) */
			s->bhp[t->thing] = b->hp;
			t->state = SITE_DONE; u->site = 0; s->built[t->owner]++;
			event(s, SIM_EV_DONE, t->owner, u->x, u->y);
			if (!rules2) w->thing[t->thing].set = worldSet(w, 0, b->sprite);
			if (rules2) {                                       /* whole, and its roof on (as the map's buildings have it) */
				const D3gr *set = w->thing[t->thing].set;
				w->thing[t->thing].frame = 2;
				if (set->count > 4 && set->frame[4].pixels) worldAddThing(w, t->sx, t->sy, THING_FEATURE, WORLD_WW2_ROOF, t->owner, set, 4);
			}
			walkOut(s, u);
		}
		else if (!rules2) {                                     /* rubble for its first seconds, then its damaged open picture, whole from halfway (seen) */
			Thing *bt = &w->thing[t->thing];
			const D3gr *rub = t->work < RUBBLE_STEPS && b->need > 2 * RUBBLE_STEPS ? rubbleSet(w, b) : NULL;
			if (rub) { bt->set = rub; bt->frame = 0; }
			else { bt->set = worldSet(w, 0, b->sprite); bt->frame = t->work * 2 >= b->need ? 0 : 2; }
		}
	}
}

/* ---- harvesting ----
 * Seen in the game: an Initiate sent to rock crystals 17-18 squares from the Sanctuary delivered
 * every 30-34 s, 200-500 a trip (300 on average), and moved on to another crystal by itself.
 * The help: forests give a steady yield, crystals a random one, sometimes higher; workers carry
 * two loads. Assumed until measured: the mining time per load, the worth of a forest load, how
 * many loads a source holds, and that a used-up source leaves bare ground. */

int simIsSource(const Sim *s, int sx, int sy)
{
	const World *w = s->world;
	return sx >= 0 && sy >= 0 && sx < w->gw && sy < w->gh && s->left[sy * w->gw + sx] > 0;
}

static unsigned kindAt(const World *w, int sx, int sy) { return w->ground[sy * w->gw + sx] & (GROUND_CRYSTAL | GROUND_FOREST); }

/* The nearest source of the given kind to (cx, cy), in rings; 0 if none within reach. */
static int nearestSource(const Sim *s, unsigned kind, int cx, int cy, int *ox, int *oy)
{
	const World *w = s->world; int r, x, y;
	for (r = 0; r <= SOURCE_REACH; r++)
		for (y = cy - r; y <= cy + r; y++)
			for (x = cx - r; x <= cx + r; x++) {
				if (abs(x - cx) != r && abs(y - cy) != r) continue;
				if (simIsSource(s, x, y) && (kindAt(w, x, y) & kind)) { *ox = x; *oy = y; return 1; }
			}
	return 0;
}

/* The owner's nearest finished Courthouse (building role 0) to the unit: its World.thing, -1 none. */
static int store2(const Sim *s, const Unit *u);
static int courthouse(const Sim *s, const Unit *u)
{
	const World *w = s->world; int i, j, best = -1; long bd = 0;
	if (rules2) return store2(s, u);
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		long dx, dy, d;
		if (t->kind != THING_BUILDING || t->owner != u->owner || t->type >= RACE_BUILDINGS || t->type % 6) continue;
		(void)j;                                          /* one still going up serves too: WW.EXE counts a building from its first stroke of work (0x42ea08) */
		dx = t->x / WORLD_SQ - u->sx; dy = t->y / WORLD_SQ - u->sy; d = dx * dx + dy * dy;
		if (best < 0 || d < bd) { best = i; bd = d; }
	}
	return best;
}

/* What an item brings at the Courthouse (WW.EXE 0x434fd4): Cut Lumber 200; Crystal Shards a roll of
 * 100-500 (50, 20, 10, 10, 10 %); Resources their amount; Treasure the crystal roll twice over;
 * Bio-Slag 100 a unit of it. 0: not a thing to bring. */
static int crystalRoll(Sim *s)
{
	int r = (int)rnd(s, 100);
	return r < 50 ? 100 : r < 70 ? 200 : r < 80 ? 300 : r < 90 ? 400 : 500;
}
int simItemKind2(const Sim *s, int thing) { return rules2 && thing >= 0 && thing < s->world->nThing && s->item[thing] ? s->item[thing] - 1 : -1; }

/* War Wind II, at a store (0x42d0f0, order 12 at 0x43c030): of what a unit carries the store
 * takes Resources (the item's amount, 500 where it has none), Canisters and Butanium Tanks
 * (butanium: the amount, or 1) and, with Use Food, Supplies (the amount, or 1), each only where
 * the player's limit has the room; the rest stays with the unit (the game puts it down). */
static int cashable2(const Sim *s, const Unit *u)
{
	int j;
	for (j = 0; j < SIM_SLOTS; j++) {
		int k = u->item[j] ? s->item[u->item[j] - 1] - 1 : -1;
		if (k == ITEM2_RESOURCES || k == ITEM2_CANISTER || k == ITEM2_TANK || (k == ITEM2_SUPPLIES && s->food)) return 1;
	}
	return 0;
}
static void cashItems2(Sim *s, Unit *u)
{
	int j, p = u->owner;
	for (j = 0; j < SIM_SLOTS; j++) {
		int t = u->item[j] - 1, k = t >= 0 ? s->item[t] - 1 : -1, amt = t >= 0 ? s->itemAmt[t] : 0;
		if (k == ITEM2_RESOURCES) {
			if (!amt) amt = 500;
			if (s->resources[p] + amt > simStoreLimit(s, p)) continue;
			s->resources[p] += amt; s->gathered[p] += amt;
		} else if (k == ITEM2_CANISTER || k == ITEM2_TANK) {
			if (!amt) amt = 1;
			if (s->butanium[p] + amt > simButaniumLimit2(s, p)) continue;
			s->butanium[p] += amt;
		} else if (k == ITEM2_SUPPLIES && s->food) {
			if (!amt) amt = 1;
			if (s->supplies[p] + amt > simSuppliesLimit2(s, p)) continue;
			s->supplies[p] += amt;
		} else continue;
		s->item[t] = 0; s->world->thing[t].kind = THING_GONE; u->item[j] = 0;
	}
}

int simCashable(const Sim *s, const Unit *u)
{
	int j;
	if (rules2) return cashable2(s, u);
	for (j = 0; j < 2; j++)
		if (u->item[j]) { int k = s->item[u->item[j] - 1]; if ((k >= ITEM_LUMBER && k <= ITEM_BIOSLAG) || k == ITEM_NATURALSLAG) return 1; }
	return 0;
}
static void cashItems(Sim *s, Unit *u)
{
	int j;
	if (rules2) { cashItems2(s, u); return; }
	for (j = 0; j < 2; j++) {
		int t, k, v;
		if (!u->item[j]) continue;
		t = u->item[j] - 1; k = s->item[t];
		v = k == ITEM_LUMBER ? 200 : k == ITEM_CRYSTAL ? crystalRoll(s) : k == ITEM_RESOURCES ? s->itemAmt[t] :
		    k == ITEM_TREASURE ? 2 * crystalRoll(s) : (k == ITEM_BIOSLAG || k == ITEM_NATURALSLAG) ? 100 * s->itemAmt[t] : -1;
		if (v < 0) continue;
		s->resources[u->owner] += v; s->gathered[u->owner] += v;
		s->item[t] = 0; s->world->thing[t].kind = THING_GONE; u->item[j] = 0;
	}
}

static void goHome(Sim *s, Unit *u)
{
	int k = courthouse(s, u);
	const BuildingStats *b;
	const Thing *t;
	if (k < 0) { u->job = JOB_NONE; return; }            /* nowhere to take it: it waits, loaded */
	t = &s->world->thing[k]; b = &s->bstats[t->type];
	setIn(u, t->x / WORLD_SQ, t->y / WORLD_SQ, t->x / WORLD_SQ + b->w, t->y / WORLD_SQ + b->h);
	u->entering = 1; u->job = JOB_HOME; u->tries = 0;
	moveOne(s, (int)(u - s->unit), u->in[0] + b->w / 2, u->in[1] + b->h / 2);   /* in, as seen */
}

static void goMine(Sim *s, Unit *u)
{
	u->job = JOB_MINE; u->jobt = 0; u->entering = 0;
	moveOne(s, (int)(u - s->unit), u->srcx, u->srcy);
}

static void takeLoad(Sim *s, Unit *u)
{
	World *w = s->world;
	int k = u->srcy * w->gw + u->srcx;
	if (rules2) {                                         /* WARWIND2.EXE 0x429780: worth by the kind of tree, and the tree is a stump */
		int f = w->plant[k] >= 0 ? w->thing[w->plant[k]].frame : 0;
		u->carried = (uint16_t)(u->carried + (f < 3 ? 100 + rnd(s, 101) : f < 6 ? 200 + rnd(s, 101) : 750 + rnd(s, 501)));
		u->loads++; s->left[k] = 0;
		w->ground[k] &= (uint8_t)~GROUND_FOREST;
		if (w->plant[k] >= 0 && w->thing[w->plant[k]].set && w->thing[w->plant[k]].set->count > WW2_STUMP + 2) w->thing[w->plant[k]].frame = (uint16_t)(WW2_STUMP + (u->srcx + u->srcy) % 3);
		return;
	}
	if (w->ground[k] & GROUND_CRYSTAL) {                  /* 100-200, now and then 250 (assumed) */
		static const uint16_t worth[8] = { 100, 100, 150, 150, 150, 200, 200, 250 };
		u->carried = (uint16_t)(u->carried + worth[rnd(s, 8)]);
	} else u->carried = (uint16_t)(u->carried + FOREST_WORTH);
	u->loads++;
	if (!--s->left[k]) {                                  /* used up: the tree leaves its stump (frame 2), the crystal its rubble (8): WW.EXE 0x4306d0 gives the square type 2 or 8 */
		int crystal = w->ground[k] & GROUND_CRYSTAL;
		w->ground[k] &= (uint8_t)~(GROUND_CRYSTAL | GROUND_FOREST);
		w->blocked[k] = 0; pathsStale();
		if (w->plant[k] >= 0) w->thing[w->plant[k]].frame = crystal ? 8 : 2;
	}
}

static void work(Sim *s, Unit *u)
{
	World *w = s->world;
	int idle = !u->npath && u->nx < 0, x, y;
	if (u->job == JOB_HOME) {
		int inside = u->sx >= u->in[0] && u->sy >= u->in[1] && u->sx < u->in[2] && u->sy < u->in[3];
		if (!inside) {
			if (idle && ++u->tries > 3) u->job = JOB_NONE;    /* can't get in */
			else if (idle) goHome(s, u);
			return;
		}
		if (!idle) return;
		if (rules2 && s->resources[u->owner] + u->carried > simStoreLimit(s, u->owner)) { u->carried = 0; u->loads = 0; u->job = JOB_NONE; u->entering = 0; return; }   /* no room: the game drops the loads at the door; here they are gone (once it kept them, and the computer sent it in again for good, found by the bots) */
		s->resources[u->owner] += u->carried; s->gathered[u->owner] += u->carried;
		u->carried = 0; u->loads = 0;
		cashItems(s, u);
		if (!u->srckind) { u->job = JOB_NONE; return; }   /* came only to bring items */
		if (!simIsSource(s, u->srcx, u->srcy)) {
			if (!nearestSource(s, u->srckind, u->srcx, u->srcy, &x, &y)) { u->job = JOB_NONE; u->entering = 0; return; }
			u->srcx = (int16_t)x; u->srcy = (int16_t)y;
		}
		goMine(s, u);
		return;
	}
	/* JOB_MINE */
	if (!simIsSource(s, u->srcx, u->srcy)) {              /* used up: the nearest other one */
		if (!nearestSource(s, u->srckind, u->srcx, u->srcy, &x, &y)) {
			if (u->loads) goHome(s, u); else u->job = JOB_NONE;
			return;
		}
		u->srcx = (int16_t)x; u->srcy = (int16_t)y;
		goMine(s, u);
		return;
	}
	if (!idle) return;
	if (abs(u->sx - u->srcx) > 1 || abs(u->sy - u->srcy) > 1) {   /* stopped short of it */
		if (++u->tries > 3) { u->job = JOB_NONE; return; }
		goMine(s, u);
		return;
	}
	u->tries = 0;
	if (u->srcx != u->sx || u->srcy != u->sy) u->facing = (uint8_t)facingOf(u->srcx - u->sx, u->srcy - u->sy);
	if (u->jobt % WORK_STROKE == WORK_STROKE / 2) { if (!u->swing) { u->swing = 1; u->walked = 0; } event(s, SIM_EV_WORK, (int)(u - s->unit), u->x, u->y); }   /* the stroke shows, as a repairer's does */
	if (++u->jobt < (rules2 ? HARVEST2_STEPS : (s->world->ground[u->srcy * s->world->gw + u->srcx] & GROUND_CRYSTAL) ? MINE_STEPS : FOREST_STEPS)) return;
	u->jobt = 0;
	takeLoad(s, u);
	if (simFreeSlots(s, u) <= 0 || (rules2 && !s->stats[u->type].gatherer)) goHome(s, u);   /* War Wind II: without the skill, home with each load */
	(void)w;
}

int simOrderMine(Sim *s, int owner, int worker, int sx, int sy)
{
	Unit *u;
	if (worker < 0 || worker >= s->nUnit) return -1;
	u = &s->unit[worker];
	if (u->owner != owner || u->state != UNIT_ALIVE || !simIsSource(s, sx, sy)) return -1;
	if (rules2 ? s->stats[u->type].cls != 1 || !s->stats[u->type].carry : simWorkGroup(s, u) != 2 && simWorkGroup(s, u) != 3) return -1;   /* War Wind II: any being that carries */
	u->target = 0; u->site = 0;
	u->srcx = (int16_t)sx; u->srcy = (int16_t)sy; u->srckind = (uint8_t)kindAt(s->world, sx, sy); u->tries = 0;
	if (simFreeSlots(s, u) <= 0) { if (u->loads) goHome(s, u); else return -1; } else goMine(s, u);
	return 0;
}

int simOrderReturn(Sim *s, int owner, int worker)
{
	Unit *u;
	if (worker < 0 || worker >= s->nUnit) return -1;
	u = &s->unit[worker];
	if (u->owner != owner || u->state != UNIT_ALIVE || (!u->loads && !simCashable(s, u))) return -1;
	u->target = 0; u->site = 0;
	if (!u->srckind) u->srcx = u->srcy = -1;
	goHome(s, u);
	return u->job == JOB_HOME ? 0 : -1;
}

/* ---- Inns, hiring, housing ---- */

/* A finished building of the race buildings (0-23): not a site still going up. */
static int finished(const Sim *s, int i)
{
	const Thing *t = &s->world->thing[i];
	int j;
	if (t->kind != THING_BUILDING || t->type >= RACE_BUILDINGS || t->hidden || !s->bhp[i]) return 0;
	/* War Wind 1: it serves from its first stroke of work, at any hit points: WW.EXE has no
	 * "going up" state, 0x42ea08 adds it to its owner's buildings of that role on the first step
	 * (players missed this, 2026-12). War Wind II's are kept as they were. */
	if (!rules2) return 1;
	for (j = 0; j < SIM_MAXSITES; j++) if (s->site[j].state == SITE_RISING && s->site[j].thing == i) return 0;
	return 1;
}

static int hasRole(const Sim *s, int owner, int role)
{
	int i;
	EACH_BUILDING(s->world, i)
		if (s->world->thing[i].owner == owner && ROLE(s->world->thing[i].type) == role && finished(s, i)) return 1;
	return 0;
}

int simHousing(const Sim *s, int owner)
{
	static const int perHome[4] = { 4, 3, 4, 5 };      /* units a home houses, per race (help) */
	int i, n = 0;
	EACH_BUILDING(s->world, i) {
		const Thing *t = &s->world->thing[i];
		if (t->owner == owner && ROLE(t->type) == 2 && finished(s, i)) n += perHome[t->type / 6];
	}
	return n;
}

int simPopulation(const Sim *s, int owner)
{
	int i, n = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int g = s->stats[u->type].group;
		if (u->owner == owner && u->state == UNIT_ALIVE && !u->recruit && g != 0 && g != 11) n++;
	}
	return n;
}

/* A hero's price is the resources its coming asks for (WW.EXE 0x4569fc); the others' their type's. */
int simHirePrice(const Sim *s, int unit)
{
	static const uint16_t hero[14] = { 1000, 1500, 2000, 900, 0, 1200, 600, 0, 0, 0, 1750, 1500, 0, 0 };
	int t = s->unit[unit].type;
	return t >= 52 && t <= 65 && hero[t - 52] ? hero[t - 52] : s->stats[t].price;
}

/* A new unit of `type` for `owner` on square (sx, sy): its index, or -1 when there is no room. */
static int raceOf(const Unit *u);
static void makeVehicle(Sim *s, Unit *u);
static void bioWork(Sim *s, Unit *u);
static void findStealth(Sim *s);
static uint32_t rnd(Sim *s, uint32_t n);
/* A unit made: half its full mana (WW.EXE); an advanced mage knows two of its race's spells,
 * picked at random from the first five (Tha'Roon, Shama'Li), four (Obblinox) or six (Eaggra). */
static void newMage(Sim *s, Unit *u)
{
	static const uint8_t picks[4] = { 5, 4, 6, 5 };
	int race = raceOf(u), k;
	u->mana = (uint8_t)(s->stats[u->type].mana / 2);
	if (s->stats[u->type].group == 10 && race >= 0)
		for (k = 0; k < 2; k++) u->spells |= (uint8_t)(1u << rnd(s, picks[race]));
}

static int addUnit(Sim *s, int type, int owner, int sx, int sy)
{
	World *w = s->world;
	Unit *u; int k;
	if (s->nUnit >= s->capUnit) return -1;
	const D3gr *set = !rules2 && (simIsVehicle(type) || simIsDrone(type)) ? worldSet(w, 0, s->vehicleSprite[type - SIM_VEHICLE]) : worldUnitSet(w, (unsigned)type);
	if ((k = worldAddThing(w, sx, sy, THING_UNIT, (unsigned)type, (unsigned)owner, set, 0)) < 0) return -1;
	u = &s->unit[s->nUnit];
	memset(u, 0, sizeof *u);
	u->thing = k; u->type = (uint8_t)type; u->owner = (uint8_t)owner;
	u->hp = s->stats[type].hp;
	if (rules2) u->stance = s->stats[type].stance;      /* the unit table's (0x427630) */
	newMage(s, u);
	u->x = (sx * WORLD_SQ) << 8; u->y = (sy * WORLD_SQ) << 8;
	u->sx = (int16_t)sx; u->sy = (int16_t)sy; u->nx = u->ny = -1;
	hold(s, u, sx, sy, 0);
	u->animates = w->thing[k].set && (w->thing[k].set->count >= 44 || (rules2 && simIsVehicle(type) && w->thing[k].set->count >= 21));   /* War Wind II's machines: 22 frames and more */
	u->facing = 2;
	if (rules2) setMover2(s, u);                        /* by how its type moves, as the map's own units */
	s->nUnit++;
	setFrame(s, u);
	return s->nUnit - 1;
}

static int freeNear(const Sim *s, int x, int y, int *ox, int *oy);

static void becomes(Sim *s, Unit *u, int type);

int simLeaderFirst2(int side, int *count)
{
	static const uint8_t first[4] = { 12, 31, 49, 66 }, n[4] = { 2, 2, 3, 4 };
	if (side < 1 || side > 4) { if (count) *count = 0; return 0; }
	if (count) *count = n[side - 1];
	return first[side - 1];
}

int simOnStart2(const Sim *s, int ui)
{
	const World *w = s->world; const Unit *u = &s->unit[ui];
	if (w->startX < 0 || !simAlive(u)) return 0;
	if (u->state == UNIT_ABOARD && u->aboard) u = &s->unit[u->aboard - 1];   /* a vehicle stands on up to two squares each way */
	else return u->sx == w->startX && u->sy == w->startY;
	return abs(u->sx - w->startX) <= 1 && abs(u->sy - w->startY) <= 1;
}

int simLeaderStart2(Sim *s, int player, int side, int type)
{
	World *w = s->world;
	int i, x = w->startX, y = w->startY, k, n, first = simLeaderFirst2(side, &n);
	s->leaderUnit = 0;
	if (player >= 1 && player <= 8 && side >= 1 && side <= 4) s->side2[player] = (uint8_t)side;
	if (x < 0 || y < 0) {                               /* no marker: whoever is of a leader's type */
		for (i = 0; i < s->nUnit; i++)
			if (s->unit[i].owner == player && simAlive(&s->unit[i]) && simRank(s->unit[i].type) == 1) return i;
		return -1;
	}
	k = s->occ[y * w->gw + x];
	if (k && s->unit[k - 1].state == UNIT_ALIVE && s->unit[k - 1].owner == player && s->stats[s->unit[k - 1].type].cls == 1) { s->leaderUnit = k; return k - 1; }
	for (i = 0; i < s->nUnit; i++)                      /* one riding in a vehicle there (0x4751a0; map 25) */
		if (s->unit[i].owner == player && simRank(s->unit[i].type) == 1 && simOnStart2(s, i)) { s->leaderUnit = i + 1; return i; }
	/* nobody there: the game makes the leader chosen for the map (DAT_004c5588), on the first map the side's first */
	if (!first) return -1;
	if (type < first || type >= first + n) type = first;
	if (!freeNear(s, x, y, &x, &y) || (i = addUnit(s, type, player, x, y)) < 0) return -1;
	s->leaderUnit = i + 1;
	return i;
}

/* What a kept unit carried, into the unit's places as new things (0x45abe0, 0x459900). */
static void heroItems2(Sim *s, Unit *u, const SimHero *h)
{
	World *w = s->world; int j, n = 0, room = s->stats[u->type].cls == 1 ? s->stats[u->type].carry : 0;
	for (j = 0; j < SIM_SLOTS; j++) if (u->item[j]) { s->item[u->item[j] - 1] = 0; u->item[j] = 0; }   /* what the map gave it is replaced */
	if (room > SIM_SLOTS) room = SIM_SLOTS;
	for (j = 0; j < SIM_SLOTS && n < room; j++) {
		int t;
		if (!h->item[j] || h->item[j] > ITEM2_KINDS) continue;
		if ((t = worldAddThing(w, u->sx, u->sy, THING_GONE, WORLD_WW2_ITEM, 0, worldSet(w, 0, 846), (unsigned)(h->item[j] - 1))) < 0) break;
		w->thing[t].ox = WORLD_ANCHOR_X; w->thing[t].oy = WORLD_ANCHOR_Y;
		s->item[t] = h->item[j]; s->itemAmt[t] = h->amt[j];
		u->item[n++] = (uint16_t)(t + 1);
	}
}

void simLeadersBack2(Sim *s, int owner, int side, const SimHero *store, const uint8_t *has)
{
	int i, n, first = simLeaderFirst2(side, &n);
	if (!rules2 || !first) return;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (u->owner != owner || !simAlive(u) || u->type < first || u->type >= first + n || !has[u->type - first]) continue;
		u->trained = store[u->type - first].trained; u->magic = store[u->type - first].magic;   /* its skills (the game: the twelve values at +0x102) */
		heroItems2(s, u, &store[u->type - first]);
		u->hp = s->stats[u->type].hp;                    /* 0x425cb0: whole again */
	}
}

int simLeaderPick2(Sim *s, int player, int side, int type, const SimHero *store, const uint8_t *has)
{
	int n, first = simLeaderFirst2(side, &n);
	Unit *u;
	if (!rules2 || !first || type < first || type >= first + n || !s->leaderUnit) return -1;
	u = &s->unit[s->leaderUnit - 1];
	if (!simAlive(u) || u->owner != player || !simRank(u->type)) return -1;
	if (u->type != type) {
		int j;
		for (j = 0; j < SIM_SLOTS; j++) if (u->item[j]) { s->item[u->item[j] - 1] = 0; u->item[j] = 0; }
		becomes(s, u, type);
		u->hp = s->stats[type].hp; u->stance = s->stats[type].stance;
	}
	if (has[type - first]) { u->trained = store[type - first].trained; u->magic = store[type - first].magic; heroItems2(s, u, &store[type - first]); }
	return 0;
}

/* Whether hero `type` (52-65) may come to player p's Inn now (WW.EXE 0x4563b8, 0x4562e8). */
static int heroComes(const Sim *s, int p, int type, int race)
{
	long r = s->resources[p];
	int i, units = 0, scouts = 0, q;
	if (!s->heroMission || !(s->heroMask[type - 52] >> ((s->heroMission - 1) & 31) & 1)) return 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->state == UNIT_DEAD) continue;
		if (u->type == type) return 0;                       /* one of each */
		if (u->owner == p && simAlive(u) && !u->recruit) { units++; scouts += u->type == 12 + race * 10 + 4; }
	}
	switch (type) {
	case 52: return r >= 1000;
	case 53: return r >= 1500 && s->killed[p] >= 10;
	case 54: return r >= 2000;
	case 55: return r >= 900 && units >= 30;
	case 56: return units < 20;
	case 57: return r >= 1200;
	case 58: return r >= 600 && scouts <= 2;
	case 59: return units < 10;
	case 61: return units <= 5 && s->clan[p] >= 25;
	case 62: return r >= 1750 && s->gathered[p] >= 5000 && hasRole(s, p, 5);
	case 63:
		for (q = 1; q <= 8; q++) if (q != p && s->lost[q] > s->lost[p]) return 0;
		return race == 1 && (s->heroMission - 1) % 7 == 6 && r >= 1500;
	}
	return 0;
}

/* Someone comes to this Inn: a worker, a mercenary or a hero by its owner's strategy. */
static void arrive(Sim *s, int inn)
{
	World *w = s->world;
	const Thing *t = &w->thing[inn];
	const BuildingStats *b = &s->bstats[t->type];
	int race = t->type / 6, x0 = t->x / WORLD_SQ, y0 = t->y / WORLD_SQ, i, n = 0, k, start, u, type, roll;
	const uint8_t *kind = innKind[s->recruitPlan[t->owner] & 3];
	for (i = 0; i < s->nUnit; i++) {
		const Unit *v = &s->unit[i];
		n += v->recruit && v->state == UNIT_ALIVE && v->sx >= x0 && v->sy >= y0 && v->sx < x0 + b->w && v->sy < y0 + b->h;
	}
	roll = (int)rnd(s, 100);
	if (n >= (b->w - 2) * (b->h - 2)) return;
	type = 12 + race * 10 + 1;
	if (roll >= kind[0] && roll < kind[0] + kind[1]) {
		/* mercenaries: the Eaggra need a Garrison (role 3), the Shama'Li a Temple (role 5); without
		 * it nobody comes this time */
		if (race >= 2 && !hasRole(s, t->owner, race == 2 ? 3 : 5)) return;
		type = 12 + race * 10 + 3;
	} else if (roll >= kind[0] + kind[1]) {                /* a hero: the first of a shuffled list that may come, else a worker */
		int order[14];
		for (i = 0; i < 14; i++) order[i] = 52 + i;
		for (i = 13; i > 0; i--) { int j = (int)rnd(s, (uint32_t)i + 1), x = order[i]; order[i] = order[j]; order[j] = x; }
		for (i = 0; i < 14; i++) if (heroComes(s, t->owner, order[i], race)) { type = order[i]; break; }
	}
	(void)start;
	for (k = 0; k < (b->w - 2) * (b->h - 2); k++) {        /* the first free inner square */
		int x = x0 + 1 + k % (b->w - 2), y = y0 + 1 + k / (b->w - 2);
		if (s->occ[y * w->gw + x]) continue;
		if ((u = addUnit(s, type, t->owner, x, y)) < 0) return;
		s->unit[u].recruit = 1;
		s->unit[u].in[0] = (int16_t)x0; s->unit[u].in[1] = (int16_t)y0;
		s->unit[u].in[2] = (int16_t)(x0 + b->w); s->unit[u].in[3] = (int16_t)(y0 + b->h);
		s->unit[u].facing = (uint8_t)rnd(s, 8);                 /* they stand every which way (seen) */
		setFrame(s, &s->unit[u]);
		return;
	}
}

static void inns(Sim *s)
{
	int i, p;
	if (!s->tick || s->tick % (uint32_t)(s->innFast ? INN_FAST : INN_EVERY)) return;
	for (p = 1; p <= 8; p++) {
		int plan = s->recruitPlan[p] & 3, miss = s->innMiss[p], leader = 0;
		for (i = 0; i < s->nUnit && !leader; i++) leader = s->unit[i].owner == p && simAlive(&s->unit[i]) && !s->unit[i].recruit && s->stats[s->unit[i].type].group == 1;
		if (!leader) continue;                              /* the timer is the leader's */
		if ((int)rnd(s, 100) >= innChance[plan][miss]) { s->innMiss[p] = (uint8_t)(miss + 1 < 5 ? miss + 1 : plan == RECRUIT_HERO ? 0 : 4); continue; }
		s->innMiss[p] = 0;
		for (i = 0; i < s->world->nThing; i++)
			if (s->world->thing[i].kind == THING_BUILDING && s->world->thing[i].owner == p && ROLE(s->world->thing[i].type) == 1 && finished(s, i)) arrive(s, i);
	}
}

void simSetRecruitPlan(Sim *s, int player, int plan) { if (player >= 1 && player <= 8 && plan >= 0 && plan <= 3) s->recruitPlan[player] = (uint8_t)plan; }

void simHeroMission(Sim *s, const char *exe, int mission)
{
	s->heroMission = !ww1ExeHeroMasks(exe, s->heroMask) ? mission : 0;
}

/* War Wind: a unit of a kind that never stands in a building (a mercenary just hired, a unit
 * that has just become a war machine) is stood on the free square nearest the building's door. */
static void standOutside(Sim *s, Unit *u)
{
	const World *w = s->world;
	int k = houseAt(s, u->sx, u->sy), r, x, y, bx = -1, by = -1; long bd = 0;
	if (k) {
		const Thing *t = &w->thing[k - 1]; const BuildingStats *b = &s->bstats[t->type];
		int x0 = t->x / WORLD_SQ, y0 = t->y / WORLD_SQ, x1 = x0 + b->w, y1 = y0 + b->h, cx = x0 + door1[t->type][0];
		for (r = 1; r <= 8 && bx < 0; r++)
			for (y = y0 - r; y < y1 + r; y++)
				for (x = x0 - r; x < x1 + r; x++) {
					long d;
					if (x >= x0 - r + 1 && x < x1 + r - 1 && y >= y0 - r + 1 && y < y1 + r - 1) continue;
					if (x < 0 || y < 0 || x >= w->gw || y >= w->gh || w->blocked[y * w->gw + x] || s->occ[y * w->gw + x] || (w->ground[y * w->gw + x] & GROUND_WATER)) continue;
					d = (long)(x - cx) * (x - cx) + (long)(y - y1) * (y - y1);
					if (bx < 0 || d < bd) { bx = x; by = y; bd = d; }
				}
	}
	if (bx >= 0) {
		release(s, u);
		u->sx = (int16_t)bx; u->sy = (int16_t)by; u->nx = u->ny = -1; u->npath = 0;
		u->x = (bx * WORLD_SQ) << 8; u->y = (by * WORLD_SQ) << 8;
		s->world->thing[u->thing].x = bx * WORLD_SQ; s->world->thing[u->thing].y = by * WORLD_SQ;
		s->occ[by * w->gw + bx] = (uint16_t)(r = (int)(u - s->unit) + 1);
		u->in[2] = 0; u->out[2] = 0;
	}
}

int simHire(Sim *s, int owner, int r)
{
	Unit *u;
	int price;
	if (r < 0 || r >= s->nUnit) return -1;
	u = &s->unit[r];
	if (!u->recruit || u->owner != owner || u->state != UNIT_ALIVE) return -1;
	if (simPopulation(s, owner) >= simHousing(s, owner)) return SIM_NEED_HOME;   /* seen: nothing taken */
	price = simHirePrice(s, r);
	if (s->resources[owner] < price) return SIM_NEED_RESOURCES;
	s->resources[owner] -= price;                           /* at the click (seen) */
	u->recruit = 0; s->clan[owner]++;
	if (!rules2 && outdoor1[u->type]) {                     /* a mercenary cannot walk through the inn (0x425568): it stands outside the door, mounted (a player's account) */
		standOutside(s, u);
		return 0;
	}
	walkOut(s, u);                                          /* walks out at once (seen) */
	return 0;
}

int simSendAway(Sim *s, int owner, int r)
{
	Unit *u;
	if (r < 0 || r >= s->nUnit) return -1;
	u = &s->unit[r];
	if (!u->recruit || u->owner != owner || u->state != UNIT_ALIVE) return -1;
	release(s, u);
	u->state = UNIT_DEAD; u->selected = 0; u->recruit = 0;
	s->world->thing[u->thing].hidden = 1;
	return 0;
}

/* ---- War Wind II: stores, hiring and training (WARWIND2.EXE; docs/formats.md, "War Wind II's economy") ----
 * The game counts 16 steps a second (its table of times at 0x4c60a0 is 1, 5, 15, 30 ... 120 s in
 * those steps; the help's "roughly 75 seconds" for butanium is the table's 1200: inferred, not
 * measured). A tree takes 160 of them to cut, a training 16. */

static void becomes(Sim *s, Unit *u, int type);
static void enter(Sim *s, Unit *u, int k);
static int standing2(const Sim *s, int i)                 /* a building that is up, not one still rising */
{
	const Thing *t = &s->world->thing[i];
	int j;
	if (t->kind != THING_BUILDING || t->type >= SIM_BUILDING_TYPES || t->hidden || !s->bhp[i]) return 0;
	for (j = 0; j < SIM_MAXSITES; j++) if (s->site[j].state == SITE_RISING && s->site[j].thing == i) return 0;
	return 1;
}

static int owns2(const Sim *s, int owner, int a, int b)   /* a standing building of type a or b */
{
	const World *w = s->world; int i;
	for (i = 0; i < w->nThing; i++)
		if (w->thing[i].owner == owner && (w->thing[i].type == a || w->thing[i].type == b) && standing2(s, i)) return 1;
	return 0;
}

/* What a player's stores hold (0x42b9c0 when one is finished, 0x451d10 when one falls, 0x493dc0
 * when one is made greater): a town centre 20 000, the greater one it becomes 30 000, a Silo or
 * Warehouse 10 000. A load that would pass the limit is not taken in. */
long simStoreLimit(const Sim *s, int owner)
{
	const World *w = s->world; long cap = 0; int i;
	if (!rules2) return 0x7fffffffL;
	for (i = 0; i < w->nThing; i++) {
		int t = w->thing[i].type;
		if (w->thing[i].owner != owner || !standing2(s, i)) continue;
		if (t == 1 || t == 11 || t == 22 || t == 32) cap += 20000;
		else if (t == 2 || t == 12 || t == 23 || t == 33) cap += 30000;
		else if (t == 9 || t == 20) cap += 10000;
	}
	return cap;
}

static int storeReached(const Sim *s, const Unit *u, const Thing *t)   /* its way, as goHome would walk it, ends in the store */
{
	static Unit tmp; const BuildingStats *b = &s->bstats[t->type];
	int x0 = t->x / WORLD_SQ, y0 = t->y / WORLD_SQ, n;
	if (u->sx >= x0 && u->sy >= y0 && u->sx < x0 + b->w && u->sy < y0 + b->h) return 1;
	tmp = *u;
	setIn(&tmp, x0, y0, x0 + b->w, y0 + b->h); tmp.entering = 1;
	n = findPath(s, &tmp, tmp.sx, tmp.sy, x0 + b->w / 2, y0 + b->h / 2, 0);
	return n > 0 && tmp.path[0][0] >= x0 && tmp.path[0][1] >= y0 && tmp.path[0][0] < x0 + b->w && tmp.path[0][1] < y0 + b->h;
}

static int store2(const Sim *s, const Unit *u)            /* 0x492200: the owner's nearest building that takes loads */
{
	/* Ours: of those the unit can walk to (one on another island is passed over: the bots found two
	 * workers on Archipelago sent to such a one for good, each waiting on the other's square). */
	const World *w = s->world; int i, best = -1; long bd = 0;
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		long dx, dy, d;
		if (t->owner != u->owner || !standing2(s, i) || !s->bstats[t->type].store) continue;
		if (!storeReached(s, u, t)) continue;
		dx = t->x / WORLD_SQ + s->bstats[t->type].w / 2 - u->sx; dy = t->y / WORLD_SQ + s->bstats[t->type].h / 2 - u->sy;
		d = labs(dx) > labs(dy) ? labs(dx) : labs(dy);
		if (best < 0 || d < bd) { best = i; bd = d; }
	}
	return best;
}

/* ---- War Wind II: supplies and butanium ----
 * Read from WARWIND2.EXE (0x46caf0, 0x46cb80, 0x46cc10 the settling; 0x425d20, 0x425de0 what a
 * unit uses; 0x42b9c0, 0x451d10 what buildings add; 0x42fc60 order 0xf1 and 0x426400 the Workbot;
 * 0x478ed0 paying). The game keeps running counts in the player's record; here they are counted
 * from what stands and lives each time they are asked for.
 *
 * Butanium: every 1200 of the game's steps (75 s) the stock gets what is made less what is used: 7 a
 * standing Butanium Synthesizer or Refinery (19, 30), 7 a Workbot at work next to a butanium
 * square, less the unit table's number for each unit (1 or 2 for most vehicles and machines). It does not grow
 * past the limit the stores give (50 a town centre, Silo or Warehouse, 100 a greater town centre);
 * a stock that starts above the limit only falls. Below nothing it is nothing, the player is "dry"
 * until the next time it is not, and its influence is cut to 2500.
 *
 * Supplies, with the game's "Use Food" off (its default): no stock at all. A Gardens, Food
 * Synthesizer, Mess Hall or Farm (0, 10, 21, 31) makes 5, every unit that eats uses 1, and nobody
 * can be hired while used is not below made. With it on: the same sum as butanium every 720 steps
 * (45 s) with the table's own numbers for what a unit eats; out of supplies the player is
 * "hungry" and its influence is gone.
 *
 * A hungry player's units that eat, and a dry player's that use butanium, hit 30 % less often
 * and walk slower.
 *
 * Not kept: the items that lower what a unit eats (10), the unit states in which the game counts
 * a unit as using one more or none (object flags 0x4, 0x8000000, 0x22400000, 0x400000: not
 * identified), the songs a hungry player loses, and one oddity of the game's: with Use Food on a
 * farm that falls takes 4 off what is made, not the 5 it gave. Assumed: nothing is settled at the
 * very first step. */
static int eats2(const Sim *s, const Unit *u)
{
	const UnitStats *st = &s->stats[u->type];
	int e = st->eats ? st->eats : !s->food && st->cls == 1 && (st->flags & 0x20000);   /* counted simply, every humanoid being is one */
	e -= held2(s, u, ITEM2_RATIONS);                       /* each Rations it holds, one less (0x425d20) */
	return e < 0 ? 0 : e;
}

int simEats2(const Sim *s, const Unit *u) { return rules2 ? eats2(s, u) : 0; }

static int starved2(const Sim *s, const Unit *u)
{
	if (!rules2 || u->owner < 1 || u->owner > 8) return 0;
	return (s->hungry[u->owner] && eats2(s, u) > 0) + (s->dry[u->owner] && s->stats[u->type].burns > 0);
}

static int count2(const Sim *s, int owner, int a, int b, int c, int d)   /* standing buildings of four types */
{
	const World *w = s->world; int i, n = 0;
	for (i = 0; i < w->nThing; i++) {
		int t = w->thing[i].type;
		if (w->thing[i].owner == owner && (t == a || t == b || t == c || t == d) && standing2(s, i)) n++;
	}
	return n;
}

int simSuppliesMade2(const Sim *s, int owner) { return rules2 ? 5 * count2(s, owner, 0, 10, 21, 31) : 0; }

int simSuppliesUsed2(const Sim *s, int owner)
{
	int i, n = 0;
	if (!rules2) return 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int e;
		if (u->owner != owner || (u->state != UNIT_ALIVE && u->state != UNIT_ABOARD)) continue;
		e = eats2(s, u);
		n += s->food ? e : e > 0;
	}
	return n;
}

int simSuppliesLimit2(const Sim *s, int owner)
{
	return rules2 ? 50 * count2(s, owner, 1, 11, 22, 32) + 100 * count2(s, owner, 2, 12, 23, 33) + 50 * count2(s, owner, 9, 20, 9, 20) : 0;
}

int simButaniumLimit2(const Sim *s, int owner) { return simSuppliesLimit2(s, owner); }   /* the same stores hold as much of each */

int simButaniumMade2(const Sim *s, int owner)
{
	int i, n;
	if (!rules2) return 0;
	n = 7 * count2(s, owner, 19, 30, 19, 30);
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner == owner && u->state == UNIT_ALIVE && u->job == JOB_BUTANIUM && u->jobt) n += 7;
	}
	return n;
}

int simButaniumUsed2(const Sim *s, int owner)
{
	int i, n = 0;
	if (!rules2) return 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner == owner && (u->state == UNIT_ALIVE || u->state == UNIT_ABOARD)) n += s->stats[u->type].burns;
	}
	return n;
}

static long settled2(long stock, long limit, long d)      /* 0x46caf0, 0x46cb80: may be below nothing */
{
	if (limit < stock + d) {
		if (limit >= stock) d = limit - stock;
		else if (d >= 0) d = 0;
	}
	return stock + d;
}

static void supplies2(Sim *s)
{
	int p;
	if (!s->tick) return;
	if (s->tick % BUTANIUM2_STEPS == 0)
		for (p = 1; p <= 8; p++) {
			long v = settled2(s->butanium[p], simButaniumLimit2(s, p), (long)simButaniumMade2(s, p) - simButaniumUsed2(s, p));
			s->dry[p] = v < 0; s->butanium[p] = v < 0 ? 0 : v;
			if (v < 0 && s->influence[p] > 2500) s->influence[p] = 2500;
		}
	if (s->food && s->tick % SUPPLIES2_STEPS == 0)
		for (p = 1; p <= 8; p++) {
			long v = settled2(s->supplies[p], simSuppliesLimit2(s, p), (long)simSuppliesMade2(s, p) - simSuppliesUsed2(s, p));
			s->hungry[p] = v < 0; s->supplies[p] = v < 0 ? 0 : v;
			if (v < 0) s->influence[p] = 0;
		}
	if (s->tick % TICKS2(16) == 0)                          /* 0x46cc10: influence comes back by itself, 5 a second */
		for (p = 1; p <= 8; p++) if (s->influence[p] < INFLUENCE_MAX) s->influence[p] = s->influence[p] + 5 < INFLUENCE_MAX ? s->influence[p] + 5 : INFLUENCE_MAX;
}

/* The Workbot (type 83, order 0xf1): it goes to butanium of frames 252-254 (0x408cc0) and works
 * for as long as one of the eight squares round it is such a square; while it does, 7 more
 * butanium each time (0x42fc60 adds it when it gets there, 0x426400 takes it off with any other
 * order). */
static int butaniumAt(const Sim *s, int x, int y)
{
	const World *w = s->world; int k;
	if (x < 0 || y < 0 || x >= w->gw || y >= w->gh) return 0;
	k = w->plant[y * w->gw + x];
	return k >= 0 && w->thing[k].frame >= WW2_BUTANIUM0 && w->thing[k].frame <= WW2_BUTANIUM0 + 2;
}

static int butaniumNear(const Sim *s, const Unit *u)
{
	int dx, dy;
	for (dy = -1; dy <= 1; dy++) for (dx = -1; dx <= 1; dx++)
		if ((dx || dy) && butaniumAt(s, u->sx + dx, u->sy + dy)) { return 1 + (dy + 1) * 3 + (dx + 1); }
	return 0;
}

/* It works from a square next to the butanium, never on it (the game looks at the eight squares
 * round the Workbot): the nearest of those it can stand on. Assumed: which of them the game picks. */
static void toButanium(Sim *s, Unit *u)
{
	const World *w = s->world; int dx, dy, bx = u->srcx, by = u->srcy; long bd = -1;
	for (dy = -1; dy <= 1; dy++) for (dx = -1; dx <= 1; dx++) {
		int x = u->srcx + dx, y = u->srcy + dy; long d;
		if (!(dx || dy) || x < 0 || y < 0 || x >= w->gw || y >= w->gh || !canStand(w, u, x, y) || s->occ[y * w->gw + x]) continue;
		d = (long)(x - u->sx) * (x - u->sx) + (long)(y - u->sy) * (y - u->sy);
		if (bd < 0 || d < bd) { bd = d; bx = x; by = y; }
	}
	moveOne(s, (int)(u - s->unit), bx, by);
}

int simOrderButanium2(Sim *s, int owner, int unit, int sx, int sy)
{
	Unit *u;
	if (!rules2 || unit < 0 || unit >= s->nUnit || !butaniumAt(s, sx, sy)) return -1;
	u = &s->unit[unit];
	if (u->owner != owner || u->state != UNIT_ALIVE || u->type != WORKBOT) return -1;
	u->target = 0; u->site = 0; u->job = JOB_BUTANIUM; u->jobt = 0; u->tries = 0;
	u->srcx = (int16_t)sx; u->srcy = (int16_t)sy;
	if (!butaniumNear(s, u)) toButanium(s, u);
	return 0;
}

static void workbot2(Sim *s, Unit *u)
{
	int k;
	if (u->npath || u->nx >= 0) { u->jobt = 0; return; }   /* walking */
	if ((k = butaniumNear(s, u))) {
		if (!u->jobt) { u->jobt = 1; u->facing = (uint8_t)facingOf((k - 1) % 3 - 1, (k - 1) / 3 - 1); }
		return;
	}
	u->jobt = 0;
	if (++u->tries > 3) { u->job = JOB_NONE; return; }       /* cannot get next to it */
	toButanium(s, u);
}

/* ---- War Wind II: research and extended training ----
 * Read from WARWIND2.EXE (0x468410 what a building offers, 0x4543f0 what it asks, 0x43c5b7 order
 * 0x77, 0x40cca0 the end of it; 0x404c90 order 0x20, 0x43c5b7 order 0x76, 0x425640 the skills).
 *
 * Research is a building's own job, no unit in it: the building table's +74 has a bit for each
 * research done there, bit k the game's research 0x68 + k: 0 Stealth Cannon, 1 Drone, 2 Raging
 * Spirit, 3 Cannon, 4 Jump Troop, 5 Colossus, 6 Techie, 7 Viper, 8 Legionnaire, 9 Bio-Droid,
 * 10 Frogman, 11 the better Dog, 12 WASP, 13 Missile Tower, 14 Workbot, 15 Satellite, 16-18 the
 * three Cybernetics (each needs the one before), 19 Animal Training, 20 Vehicle Upgrades. It costs
 * 5000 resources and 5000 influence, paid at the order, and is known 100 steps later; a building
 * does one thing at a time. The unit table's word 25 is the bit a type waits for (simMayTrain2).
 * Not kept: bits 21-27 of +74, the spell levels (two counters in the player's record), and the
 * map's own list of types that may not be made, which hides the research for them.
 *
 * Extended training (500): the unit goes to the player's nearest town centre of its side (the
 * greater one counts), pays when it stands next to it, and 60 steps later each skill it has goes
 * up one, as far as the table at 0x4c6378 lets it (animal handling 4, bomb planting 1, building
 * and construction 3, destruction 6, detection 3, persuasion 3, stealth 4). The game keeps the
 * ten numbers on the unit; as nothing else changes them here, the unit keeps how many trainings it
 * has had. Not kept: the two magic skills, which also wait for the player's spell level. Assumed:
 * a unit trained into another type starts from that type's skills. */
/* The magic skill (7) is the unit's spell level (0x46a820). An extended training raises it by one
 * while it is under the player's spell level for that kind of unit (Sim.magic2, raised by
 * research) and under the table's top for it (0x425640). The other skill word, 6, is a set of
 * bits on three leader types and is not kept. */
int simSpellLevel2(const Sim *s, const Unit *u)
{
	int base;
	if (!rules2 || !s->stats[u->type].mana) return 0;
	base = s->stats[u->type].skill[7];
	if (base < 0) return 0;
	return base + u->magic > 6 ? 6 : base + u->magic;
}

static int magicUp2(const Sim *s, const Unit *u)
{
	const UnitStats *st = &s->stats[u->type];
	int l;
	if (!rules2 || !st->mana || st->skill[7] < 0 || !u->owner || u->owner > 8) return 0;
	l = simSpellLevel2(s, u);
	return l < s->magic2[u->owner][st->side5 == 0 || st->side5 == 3] && l < s->skillMax[st->side5][7];
}

static int skill2(const Sim *s, const Unit *u, int k)   /* its own, without what it holds */
{
	const UnitStats *st = &s->stats[u->type];
	int base, top;
	if (!rules2 || k < 0 || k > 9) return -1;
	base = st->skill[k];
	if (base < 0 || k == 6 || k == 7 || !u->trained) return base;
	top = s->skillMax[st->side5][k];
	return base >= top ? base : base + u->trained > top ? top : base + u->trained;
}

/* With Work Tools (0x425f40, 0x425fb0): each one held is one more Construction (a being's) and
 * one more Destruction, for a unit that has the skill at all. */
int simSkill2(const Sim *s, const Unit *u, int k)
{
	int v = skill2(s, u, k);
	if (v < 0 || (k != 3 && k != 4) || (k == 3 && s->stats[u->type].cls != 1)) return v;
	return v + held2(s, u, ITEM2_TOOLS);
}

int simHeroSkill2(const Sim *s, const SimHero *h, int k)   /* a kept unit's: skill2's rule on its trainings */
{
	const UnitStats *st = &s->stats[h->type];
	int base, top;
	if (!rules2 || k < 0 || k > 9) return -1;
	base = st->skill[k];
	if (base < 0 || k == 6 || k == 7 || !h->trained) return base;
	top = s->skillMax[st->side5][k];
	return base >= top ? base : base + h->trained > top ? top : base + h->trained;
}

int simExtendGains2(const Sim *s, const Unit *u)
{
	const UnitStats *st = &s->stats[u->type];
	int k, n = 0;
	if (!rules2) return 0;
	for (k = 0; k < 10; k++) if (k != 6 && k != 7 && st->skill[k] >= 0 && skill2(s, u, k) < s->skillMax[st->side5][k]) n++;
	return n + magicUp2(s, u);
}

static int townCentre2(const Sim *s, const Unit *u)       /* 0x494390, 0x492330: the nearest standing one of the unit's side */
{
	static const uint8_t tc[5] = { 0, 1, 11, 22, 32 };
	const World *w = s->world; int i, best = -1, side = simSide2(u->type); long bd = 0;
	if (!side) return -1;
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		long dx, dy, d;
		if (t->owner != u->owner || (t->type != tc[side] && t->type != tc[side] + 1) || !standing2(s, i)) continue;
		dx = labs((long)(u->sx - s->bstats[t->type].w / 2 - t->x / WORLD_SQ)); dy = labs((long)(u->sy - s->bstats[t->type].h / 2 - t->y / WORLD_SQ));
		d = dx > dy ? dx : dy;
		if (best < 0 || d < bd) { best = i; bd = d; }
	}
	return best;
}

static int beside2(const Sim *s, const Unit *u, int thing)   /* does the unit stand against the building's footprint */
{
	const Thing *t = &s->world->thing[thing]; const BuildingStats *b = &s->bstats[t->type];
	int x0 = t->x / WORLD_SQ, y0 = t->y / WORLD_SQ;
	return u->sx >= x0 - 1 && u->sy >= y0 - 1 && u->sx <= x0 + b->w && u->sy <= y0 + b->h;
}

static void toBuilding2(Sim *s, Unit *u, int thing)       /* to the nearest free square round it */
{
	const World *w = s->world; const Thing *t = &w->thing[thing]; const BuildingStats *b = &s->bstats[t->type];
	int x0 = t->x / WORLD_SQ, y0 = t->y / WORLD_SQ, x, y, bx = -1, by = -1; long bd = -1;
	for (y = y0 - 1; y <= y0 + b->h; y++) for (x = x0 - 1; x <= x0 + b->w; x++) {
		long d;
		if ((x >= x0 && x < x0 + b->w && y >= y0 && y < y0 + b->h) || x < 0 || y < 0 || x >= w->gw || y >= w->gh || !canStand(w, u, x, y) || s->occ[y * w->gw + x]) continue;
		d = (long)(x - u->sx) * (x - u->sx) + (long)(y - u->sy) * (y - u->sy);
		if (bd < 0 || d < bd) { bd = d; bx = x; by = y; }
	}
	if (bx >= 0) moveOne(s, (int)(u - s->unit), bx, by);
}

int simOrderExtend2(Sim *s, int owner, int unit)
{
	Unit *u; int k;
	if (!rules2 || unit < 0 || unit >= s->nUnit) return -1;
	u = &s->unit[unit];
	if (u->owner != owner || u->state != UNIT_ALIVE || (k = townCentre2(s, u)) < 0) return -1;
	if (s->resources[owner] < EXTEND2_PRICE) return SIM_NEED_RESOURCES;
	u->target = 0; u->site = 0; u->job = JOB_EXTEND; u->jobt = 0; u->tries = 0; u->takeT = (uint16_t)(k + 1);
	if (!beside2(s, u, k)) toBuilding2(s, u, k);
	return 0;
}

static void extend2(Sim *s, Unit *u)
{
	int k = u->takeT ? u->takeT - 1 : -1;
	if (k < 0 || !standing2(s, k) || s->world->thing[k].owner != u->owner) { u->job = JOB_NONE; u->takeT = 0; return; }
	if (u->npath || u->nx >= 0) return;
	if (!u->jobt) {
		if (!beside2(s, u, k)) {
			if (++u->tries > 4) { u->job = JOB_NONE; u->takeT = 0; return; }
			toBuilding2(s, u, k);
			return;
		}
		if (s->resources[u->owner] < EXTEND2_PRICE) { u->job = JOB_NONE; u->takeT = 0; return; }
		s->resources[u->owner] -= EXTEND2_PRICE;
	}
	if (++u->jobt < EXTEND2_STEPS && !s->quickWork) return;
	if (magicUp2(s, u)) u->magic++;
	if (u->trained < 20) u->trained++;
	u->job = JOB_NONE; u->takeT = 0; u->jobt = 0;
	event(s, SIM_EV_DONE, u->owner, u->x, u->y);
}

int simResearching2(const Sim *s, int thing)
{
	int i;
	for (i = 0; i < SIM_LABS; i++) if (s->lab[i].left && s->lab[i].thing == thing) return s->lab[i].bit;
	return -1;
}

/* Which byte of a side's array a type is (the game's code has these as lists of cases: units
 * 0x418e20, 0x418f00, 0x418fd0, 0x419090, buildings 0x418b20, 0x418be0, 0x418cb0, 0x418d70); a
 * side's leaders and whatever is not listed are never forbidden. */
int simForbidden2(const Sim *s, int type)
{
	static const int8_t first[4] = { 14, 33, 52, 70 };
	static const int8_t at[4][17] = {
		{ 0, 1, 9, 10, 2, 3, 7, 8, 11, 12, 4, 5, 23, 24, 25, 26, 6 },
		{ 0, 1, 7, 8, 2, 3, 9, 10, 5, 6, 23, 24, 25, 26, 4, 11, -1 },
		{ 0, 1, 2, 3, 5, 6, 20, 21, 22, 4, 8, 23, 9, 7, -1, -1, -1 },
		{ 0, 1, 2, 3, 6, 7, 4, 5, 19, 18, 17, 20, 21, 22, 23, 24, -1 } };
	int side = simSide2(type), k;
	if (!rules2 || !side) return 0;
	k = type - first[side - 1];
	if (k < 0 || k >= 17 || at[side - 1][k] < 0) return 0;
	return s->world->forbid2[side - 1][at[side - 1][k]] != 0;
}

int simBuildingForbidden2(const Sim *s, int type)
{
	static const int8_t first[4] = { 0, 10, 21, 31 };
	static const int8_t at[4][11] = {
		{ 13, 14, 17, 20, 16, 18, 19, 21, 22, 15, -1 },
		{ 12, 13, 16, 19, 14, 17, 18, 20, 21, 15, 22 },
		{ 10, 11, 14, 15, 12, 17, 16, 18, 19, 13, -1 },
		{ 8, 9, 11, 12, 10, 13, 14, 15, 16, -1, -1 } };
	int side = simBuildingSide2(type), k;
	if (!rules2 || !side) return 0;
	k = type - first[side - 1];
	if (k < 0 || k >= 11 || at[side - 1][k] < 0) return 0;
	return s->world->forbid2[side - 1][at[side - 1][k]] != 0;
}

/* The spell levels (0x466d60, 0x40cca0): bit 21-27 of a building's word says which of the
 * player's two counters its research raises by one and where that building stops; it is listed
 * while the counter is above 0 and under that. */
static const struct { uint8_t which, top; } spellBit2[7] = { { 0, 6 }, { 0, 4 }, { 0, 6 }, { 1, 4 }, { 1, 6 }, { 0, 6 }, { 1, 4 } };

int simSpellResearch2(const Sim *s, int owner, int bit)
{
	int c;
	if (!rules2 || bit < SIM_RESEARCH2 || bit >= SIM_RESEARCH2_ALL || owner < 1 || owner > 8) return 0;
	c = s->magic2[owner][spellBit2[bit - SIM_RESEARCH2].which];
	return c > 0 && c < spellBit2[bit - SIM_RESEARCH2].top ? c + 1 : 0;
}

int simMayResearch2(const Sim *s, int owner, int thing, int bit)
{
	const World *w = s->world;
	if (!rules2 || owner < 1 || owner > 8 || thing < 0 || thing >= w->nThing || bit < 0 || bit >= SIM_RESEARCH2_ALL) return -1;
	if (simPerson(s, owner) && bit < 16 && simForbidden2(s, s->researchUnit2[bit])) return -1;   /* the map does not have that unit */
	if (w->thing[thing].owner != owner || !standing2(s, thing) || !(s->bstats[w->thing[thing].type].offers >> bit & 1)) return -1;
	if (bit >= SIM_RESEARCH2 ? !simSpellResearch2(s, owner, bit) : (int)(s->discovered[owner] >> bit & 1)) return -1;
	if ((bit == 17 || bit == 18) && !(s->discovered[owner] >> (bit - 1) & 1)) return SIM_NEED_RESEARCH - (bit - 1);
	if (simResearching2(s, thing) >= 0) return SIM_CANNOT;
	if (s->resources[owner] < RESEARCH2_PRICE) return SIM_NEED_RESOURCES;
	if (s->influence[owner] < RESEARCH2_PRICE) return SIM_NEED_INFLUENCE;
	return 0;
}

int simOrderResearch2(Sim *s, int owner, int thing, int bit)
{
	int r = simMayResearch2(s, owner, thing, bit), i;
	if (r) return r;
	for (i = 0; i < SIM_LABS && s->lab[i].left; i++) ;
	if (i == SIM_LABS) return SIM_CANNOT;
	s->resources[owner] -= RESEARCH2_PRICE; s->influence[owner] -= RESEARCH2_PRICE;
	s->lab[i].thing = thing; s->lab[i].bit = (uint8_t)bit; s->lab[i].owner = (uint8_t)owner;
	s->lab[i].left = (uint16_t)(s->quickWork ? 1 : RESEARCH2_STEPS);
	return 0;
}

static void labs2(Sim *s)
{
	const World *w = s->world; int i;
	for (i = 0; i < SIM_LABS; i++) {
		if (!s->lab[i].left) continue;
		if (!standing2(s, s->lab[i].thing) || w->thing[s->lab[i].thing].owner != s->lab[i].owner) { s->lab[i].left = 0; continue; }   /* lost with the building */
		if (--s->lab[i].left) continue;
		if (s->lab[i].bit >= SIM_RESEARCH2) {
			uint8_t *c = &s->magic2[s->lab[i].owner][spellBit2[s->lab[i].bit - SIM_RESEARCH2].which];
			if (*c < 6) ++*c;
		} else s->discovered[s->lab[i].owner] |= 1u << s->lab[i].bit;
		event(s, SIM_EV_DONE, s->lab[i].owner, w->thing[s->lab[i].thing].x, w->thing[s->lab[i].thing].y);
	}
}

/* Hiring (0x42f830, order 0x72): a unit with the Persuasion skill hires a unit that is nobody's
 * (owner 9 or 11) for (85 - 10 x skill) x 15 resources (x 10 with influence at its limit of 5000:
 * not kept here). A townsperson becomes the worker of its race, a Human an Enlistee or, for the
 * Descendants, an Intern; anyone else stays what it is. Assumed: the hirer has to stand next to
 * it, and whose side the hirer's type belongs to stands for the player's (the game keeps that in
 * the player's record). With supplies only counted (Sim.food 0) the player has to make more
 * than it uses; the butanium of the hired unit's type is asked for and taken. */
int simHirePrice2(const Sim *s, int hirer)
{
	int p;
	if (!rules2 || hirer < 0 || hirer >= s->nUnit || (p = simSkill2(s, &s->unit[hirer], 8)) < 1) return -1;
	return (85 - 10 * p) * (s->influence[s->unit[hirer].owner <= 8 ? s->unit[hirer].owner : 0] >= INFLUENCE_MAX ? 10 : 15);
}

static int hiredType2(int descendants, int type)
{
	static const uint8_t worker[10] = { 52, 16, 14, 33, 35, 53, 17, 15, 34, 36 };
	if (type < 86 || type > 95) return type;
	if (type == 86 || type == 91) return descendants ? (type == 86 ? 70 : 71) : worker[type - 86];
	return worker[type - 86];
}

int simHiredType2(const Sim *s, int hirer, int type)
{
	int ht = hirer >= 0 && hirer < s->nUnit ? s->unit[hirer].type : 0;
	return hiredType2(ht >= 66 && ht <= 85, type);
}

static int hireable2(const Unit *v) { return v->state == UNIT_ALIVE && (v->owner == 9 || v->owner == 11); }

/* The end of every hiring (0x42f830): the unit is the player's, a townsperson the worker it
 * becomes, and the player has 500 more influence, up to the limit. */
static void hired2(Sim *s, int p, Unit *v, int type)
{
	v->owner = (uint8_t)p; s->world->thing[v->thing].owner = (uint8_t)p;
	if (type != v->type) becomes(s, v, type);
	if (p >= 1 && p <= 8) {
		s->clan[p]++;
		s->influence[p] = s->influence[p] + 500 > INFLUENCE_MAX ? INFLUENCE_MAX : s->influence[p] + 500;
	}
	event(s, SIM_EV_DONE, p, v->x, v->y);
}

/* Hire in the bar of a unit that is nobody's (0x487e60 bit 12, 0x488de0, order 0x71): owner 9, or
 * owner 11 and of the player's side, or a Human where the player is the Descendants. No hirer
 * walks anywhere: 1500 resources, 1000 with influence at its limit, and the type's butanium; with
 * supplies only counted the player has to make more than it uses. Type 0 is never hired. The
 * side of a townsperson is the game's (0x465460); the player's side (Sim.side2) is the one most
 * of its units and buildings are of as the map starts, or the campaign's (the game keeps it in
 * the player's record; where it comes from was not read). */
static int sideOf2(int type)
{
	static const uint8_t town[10] = { 3, 1, 1, 2, 2, 3, 1, 1, 2, 2 };   /* 86-95 */
	return type >= 86 && type <= 95 ? town[type - 86] : simSide2(type);
}

int simPlayerSide2(const Sim *s, int owner) { return rules2 && owner >= 1 && owner <= 8 ? s->side2[owner] : 0; }

int simHireDirectPrice2(const Sim *s, int owner) { return owner >= 1 && owner <= 8 && s->influence[owner] >= INFLUENCE_MAX ? 1000 : 1500; }

int simCanHireDirect2(const Sim *s, int owner, int target)
{
	const Unit *v; int side, mine;
	if (!rules2 || owner < 1 || owner > 8 || target < 0 || target >= s->nUnit) return 0;
	v = &s->unit[target];
	if (!hireable2(v) || !v->type) return 0;
	if (v->owner == 9) return 1;
	side = sideOf2(v->type); mine = simPlayerSide2(s, owner);
	return side == mine || (side == 3 && mine == 4);
}

int simHireDirect2(Sim *s, int owner, int target) { return simHireDirectFor2(s, owner, target, simHireDirectPrice2(s, owner)); }

int simHireDirectFor2(Sim *s, int owner, int target, int price)
{
	Unit *v;
	if (!simCanHireDirect2(s, owner, target)) return SIM_CANNOT;
	v = &s->unit[target];
	if (!s->food && simSuppliesMade2(s, owner) - simSuppliesUsed2(s, owner) < 1) return SIM_NEED_SUPPLIES;
	if (s->resources[owner] < price) return SIM_NEED_RESOURCES;
	if (s->butanium[owner] < s->stats[v->type].priceButanium) return SIM_NEED_BUTANIUM;
	s->resources[owner] -= price; s->butanium[owner] -= s->stats[v->type].priceButanium;
	hired2(s, owner, v, hiredType2(simPlayerSide2(s, owner) == 4, v->type));
	return 0;
}

int simOrderHire2(Sim *s, int owner, int hirer, int target)
{
	Unit *u; int price = simHirePrice2(s, hirer);
	if (price < 0 || target < 0 || target >= s->nUnit || target == hirer) return -1;
	u = &s->unit[hirer];
	if (u->owner != owner || u->state != UNIT_ALIVE || !hireable2(&s->unit[target])) return -1;
	if (s->resources[owner] < price) return SIM_NEED_RESOURCES;
	if (!s->food && simSuppliesMade2(s, owner) - simSuppliesUsed2(s, owner) < 1) return SIM_NEED_SUPPLIES;
	if (s->butanium[owner] < s->stats[s->unit[target].type].priceButanium) return SIM_NEED_BUTANIUM;
	u->target = 0; u->site = 0; u->job = JOB_HIRE; u->takeT = (uint16_t)(target + 1); u->tries = 0;
	return 0;
}

static void hire2(Sim *s, Unit *u)
{
	Unit *v = u->takeT ? &s->unit[u->takeT - 1] : NULL;
	int idle = !u->npath && u->nx < 0, price = simHirePrice2(s, (int)(u - s->unit)), type;
	if (!v || !hireable2(v) || price < 0) { u->job = JOB_NONE; u->takeT = 0; return; }
	if (abs(u->sx - v->sx) > 1 || abs(u->sy - v->sy) > 1) {
		if (!idle) return;
		if (++u->tries > 8) { u->job = JOB_NONE; u->takeT = 0; return; }   /* cannot get to it */
		moveOne(s, (int)(u - s->unit), v->sx, v->sy);
		return;
	}
	u->job = JOB_NONE; u->takeT = 0;
	if (s->resources[u->owner] < price || s->butanium[u->owner] < s->stats[v->type].priceButanium) return;
	if (!s->food && simSuppliesMade2(s, u->owner) - simSuppliesUsed2(s, u->owner) < 1) return;
	s->resources[u->owner] -= price; s->butanium[u->owner] -= s->stats[v->type].priceButanium;
	type = simHiredType2(s, (int)(u - s->unit), v->type);
	hired2(s, u->owner, v, type);
}

/* ---- War Wind II: Repair, Take resources and Buy influence ----
 * Read from WARWIND2.EXE (0x487e60 who is offered them, 0x488de0 the bar, 0x40b420 and 0x46e8e0
 * what Repair may be given, 0x43c030 orders 0x22, 0x6e and 0x6f, 0x42fc60 and 0x431800 the work,
 * 0x429780 its timer, 0x42c1c0 and 0x42c710 its length, 0x407570 who is being built).
 *
 * Repair is offered to a type that has either of the two builders' skills at all. What it may be
 * given: a unit or vehicle on the square whose type is a machine (flag 0x40000) and of the
 * repairer's side (or type 103 for a repairer of side 4), below its full life; or else the building there,
 * below its full life and of the repairer's side. Whose it is is not asked. The repairer stands
 * next to it and, every so many of the game's steps (a building's as when it was built, a
 * machine's every step), pays 3 resources and adds 3 life, until it is whole or the 3 cannot be
 * paid. A building at no life, a ruin, becomes the repairer's with the first 3.
 * Assumed or ours: somebody standing inside a building does not keep it from being repaired; a
 * machine's life stops at its full life (the game's last step can leave it up
 * to 2 over); a site still going up is not repaired (the game: not while somebody builds it). */
int simRepairs2(const Sim *s, int unit)
{
	const UnitStats *st;
	if (!rules2 || unit < 0 || unit >= s->nUnit || s->unit[unit].state != UNIT_ALIVE) return 0;
	st = &s->stats[s->unit[unit].type];
	return st->skill[2] >= 0 || st->skill[3] >= 0;
}

static int buildingOn2(const Sim *s, int sx, int sy)
{
	const World *w = s->world; int i;
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i]; int x0, y0;
		if (t->kind != THING_BUILDING || t->type >= WW2_BUILDING_TYPES || t->hidden) continue;
		x0 = t->x / WORLD_SQ; y0 = t->y / WORLD_SQ;
		if (sx >= x0 && sy >= y0 && sx < x0 + s->bstats[t->type].w && sy < y0 + s->bstats[t->type].h) return i;
	}
	return -1;
}

static int rising2(const Sim *s, int k)
{
	int j;
	for (j = 0; j < SIM_MAXSITES; j++) if (s->site[j].state != SITE_FREE && s->site[j].thing == k) return 1;
	return 0;
}

static int mendsUnit2(const Sim *s, const Unit *u, const Unit *v)
{
	if (v == u || !simAlive(v) || v->state != UNIT_ALIVE || !(s->stats[v->type].flags & 0x40000) || v->hp >= s->stats[v->type].hp) return 0;
	return sideOf2(v->type) == sideOf2(u->type) || (sideOf2(u->type) == 4 && v->type == 103);
}

static int mendsBuilding2(const Sim *s, const Unit *u, int k)
{
	const Thing *t = &s->world->thing[k];
	if (t->kind != THING_BUILDING || t->type >= WW2_BUILDING_TYPES || t->hidden || s->bhp[k] >= s->bstats[t->type].hp || rising2(s, k)) return 0;
	return simBuildingSide2(t->type) == sideOf2(u->type);
}

int simRepairAt2(const Sim *s, int unit, int sx, int sy, int *isUnit)
{
	const World *w = s->world; const Unit *u; int o, k;
	if (!simRepairs2(s, unit) || sx < 0 || sy < 0 || sx >= w->gw || sy >= w->gh) return -1;
	u = &s->unit[unit];
	k = buildingOn2(s, sx, sy);
	if ((o = s->occ[sy * w->gw + sx]) != 0 && (k < 0 || mendsUnit2(s, u, &s->unit[o - 1]))) {   /* who stands there comes first (0x408610, 0xb); ours: not somebody inside a building, unless it is to be repaired itself */
		if (isUnit) *isUnit = 1;
		return mendsUnit2(s, u, &s->unit[o - 1]) ? o - 1 : -1;
	}
	if (isUnit) *isUnit = 0;
	return k >= 0 && mendsBuilding2(s, u, k) ? k : -1;
}

int simOrderRepair2(Sim *s, int owner, int unit, int sx, int sy)
{
	Unit *u; int isUnit = 0, k = simRepairAt2(s, unit, sx, sy, &isUnit);
	if (k < 0 || s->unit[unit].owner != owner || s->unit[unit].air || s->unit[unit].lift) return -1;   /* not from the air (0x43c030, order 0x22) */
	u = &s->unit[unit];
	u->target = 0; u->targetB = 0; u->site = 0; u->wayN = 0; unroam(u); u->cast = 0; u->making = 0;
	u->job = JOB_REPAIR; u->repairB = (uint16_t)(isUnit ? 0 : k + 1); u->takeT = (uint16_t)(isUnit ? k + 1 : 0);
	u->jobt = 0; u->tries = 0; u->tgx = u->tgy = -1; u->repath = 0;
	return 0;
}

#define REPAIR2_PRICE 3                /* 0x4c43b8: resources a step, */
#define REPAIR2_LIFE  3                /* and the life it adds (0x429780) */
static void repair2(Sim *s, Unit *u)
{
	int ui = (int)(u - s->unit), k = u->repairB - 1, per, g0, g1, cx, cy, p = u->owner;
	Unit *v = u->takeT ? &s->unit[u->takeT - 1] : NULL;
	if (k >= 0 ? !mendsBuilding2(s, u, k) : !v || !mendsUnit2(s, u, v)) { u->job = JOB_NONE; u->repairB = 0; u->takeT = 0; return; }
	if (u->nx >= 0) return;
	if (k >= 0) {
		if (buildingDist(s, u, k, &cx, &cy) > 1) {           /* walk up to it */
			if (u->npath) return;
			if (++u->tries > 5) { u->job = JOB_NONE; u->repairB = 0; return; }
			findPath(s, u, u->sx, u->sy, cx, cy, 1);
			u->tgx = (int16_t)cx; u->tgy = (int16_t)cy;
			return;
		}
		per = s->bstats[s->world->thing[k].type].per;
	} else {
		if (cheb(u->sx, u->sy, v->sx, v->sy) > 1) {
			if (u->npath) return;
			if (++u->tries > 8) { u->job = JOB_NONE; u->takeT = 0; return; }   /* cannot get to it */
			moveOne(s, ui, v->sx, v->sy);
			return;
		}
		cx = v->sx; cy = v->sy;
		per = 8 / (s->stats[v->type].hp ? s->stats[v->type].hp : 1);   /* 0x42c710: half the table's first time over its life */
	}
	if (per < 1) per = 1;
	u->npath = 0; u->tries = 0;
	faceTo(u, cx - u->sx, cy - u->sy);
	if (!u->swing && u->jobt % (WORK_SWING + 1) == 0) { u->swing = 1; u->walked = 0; event(s, SIM_EV_WORK, ui, u->x, u->y); }
	g0 = u->jobt * 16 / SIM_HZ; u->jobt++; g1 = u->jobt * 16 / SIM_HZ;   /* the game's steps */
	for (; g0 < g1; g0++) {
		if ((g0 + 1) % per) continue;
		if (p < 1 || p > 8 || s->resources[p] < REPAIR2_PRICE) { u->job = JOB_NONE; u->repairB = 0; u->takeT = 0; return; }   /* it cannot be paid: the work stops */
		s->resources[p] -= REPAIR2_PRICE;
		if (k >= 0) {
			Thing *t = &s->world->thing[k]; int full = s->bstats[t->type].hp;
			if (!s->bhp[k]) t->owner = (uint8_t)p;            /* a ruin: the repairer's from now on */
			s->bhp[k] = (uint16_t)(s->bhp[k] + REPAIR2_LIFE < full ? s->bhp[k] + REPAIR2_LIFE : full);
			if (s->bhp[k] >= full) { u->job = JOB_NONE; u->repairB = 0; event(s, SIM_EV_DONE, p, t->x, t->y); return; }
		} else {
			int full = s->stats[v->type].hp;
			v->hp = (uint16_t)(v->hp + REPAIR2_LIFE < full ? v->hp + REPAIR2_LIFE : full);
			if (v->hp >= full) { u->job = JOB_NONE; u->takeT = 0; return; }
		}
	}
}

/* Take resources (bit 14, order 0x6f): offered to a unit standing on a square of a building that
 * takes loads. It takes 100 to 999 resources out, or all the building's owner has if that is
 * less, as a thing in a free hand. Assumed: the building stands, the unit has a hand free (the
 * game makes the thing even with none) and the owner has something (a thing of nothing would be
 * worth the default here). */
static int storeUnder2(const Sim *s, const Unit *u)
{
	int k = buildingOn2(s, u->sx, u->sy);
	return k >= 0 && s->bstats[s->world->thing[k].type].store && standing2(s, k) ? k : -1;
}

int simCanTake2(const Sim *s, int unit)
{
	const Unit *u; int k, o;
	if (!rules2 || unit < 0 || unit >= s->nUnit) return 0;
	u = &s->unit[unit];
	if (u->state != UNIT_ALIVE || u->recruit || u->air || u->lift || simFreeSlots(s, u) <= 0 || (k = storeUnder2(s, u)) < 0) return 0;
	o = s->world->thing[k].owner;
	return o >= 1 && o <= 8 && s->resources[o] > 0;
}

int simOrderTake2(Sim *s, int owner, int unit)
{
	Unit *u; int victim; long amt;
	if (!simCanTake2(s, unit) || s->unit[unit].owner != owner) return SIM_CANNOT;
	u = &s->unit[unit]; victim = s->world->thing[storeUnder2(s, u)].owner;
	amt = 100 + (long)rnd(s, 900);
	if (amt > s->resources[victim]) amt = s->resources[victim];
	if (simGiveItem2(s, unit, ITEM2_RESOURCES, (int)amt) < 0) return SIM_CANNOT;
	s->resources[victim] -= amt;
	return 0;
}

/* Buy influence (bit 18, order 0x6e): the player's leader turns 2000 resources into 1000
 * influence, as long as influence is below its limit of 5000. */
int simCanBuyInfluence2(const Sim *s, int unit)
{
	const Unit *u;
	if (!rules2 || unit < 0 || unit >= s->nUnit) return 0;
	u = &s->unit[unit];
	return u->state == UNIT_ALIVE && u->owner >= 1 && u->owner <= 8 && simLeader2(s, u->owner) == unit;
}

int simOrderInfluence2(Sim *s, int owner, int unit)
{
	if (!simCanBuyInfluence2(s, unit) || s->unit[unit].owner != owner || s->influence[owner] >= INFLUENCE_MAX) return SIM_CANNOT;
	if (s->resources[owner] < 2000) return SIM_NEED_RESOURCES;
	s->influence[owner] = s->influence[owner] + 1000 > INFLUENCE_MAX ? INFLUENCE_MAX : s->influence[owner] + 1000;
	s->resources[owner] -= 2000;
	return 0;
}

/* Training (0x493c80 who may become what, 0x426870 what the player needs, orders 0x73 and 0x74):
 * the command names a type; a unit of the type that one is made from becomes it, and for the
 * commands with two outcomes a unit "with potential" (the type the next one is made from) becomes
 * the next. Each bit of the type's building word asks for a standing building of the player's,
 * and its research bit has to be among the player's discoveries. It costs the new type's price.
 * Assumed: it is done inside the nearest of the player's buildings that lists the command's type
 * (the building table's three), paid at the order: the price, the type's butanium and, with
 * Use Food on, its supplies (0x426bb0, 0x478ed0). */
static const struct { uint32_t bit; uint8_t a, b; } need2[] = {
	{ 0x1, 5, 6 }, { 0x2, 7, 8 }, { 0x4, 15, 16 }, { 0x8, 16, 16 }, { 0x10, 22, 23 }, { 0x20, 27, 27 }, { 0x40, 23, 23 },
	{ 0x80, 37, 37 }, { 0x100, 32, 33 }, { 0x200, 36, 36 }, { 0x400, 39, 39 }, { 0x800, 38, 38 },
	{ 0x40000, 26, 26 }, { 0x80000, 28, 28 }, { 0x100000, 18, 18 } };

int simTrainsInto2(const Sim *s, int type, int to)
{
	static const uint8_t two[] = { 14, 16, 18, 20, 22, 33, 35, 37, 39, 41, 52, 54, 56, 70, 72, 74, 76 };
	static const uint8_t one[] = { 30, 47, 61, 62, 63, 64, 65 };
	unsigned i;
	if (!rules2 || type < 12) return 0;
	for (i = 0; i < sizeof two; i++)
		if (to == two[i]) return s->stats[to].from == type ? to : s->stats[to + 1].from == type ? to + 1 : 0;
	for (i = 0; i < sizeof one; i++) if (to == one[i]) return s->stats[to].from == type ? to : 0;
	return to == 48 && (type == 42 || type == 40) ? 48 : 0;   /* the Colossus: of a Minister or a War Alchemist */
}

int simMayTrain2(const Sim *s, int owner, int to)
{
	unsigned i;
	if (!rules2 || to < 12 || to >= 104 || owner < 1 || owner > 8) return -1;
	if (simForbidden2(s, to)) return SIM_FORBIDDEN;                          /* not on this map, whoever asks */
	for (i = 0; i < sizeof need2 / sizeof *need2; i++)
		if ((s->stats[to].trainer & need2[i].bit) && !owns2(s, owner, need2[i].a, need2[i].b)) return SIM_NEED_BUILDING;
	if (s->stats[to].special & ~s->discovered[owner]) return SIM_FORBIDDEN;
	return 0;
}

static int trainer2(const Sim *s, const Unit *u, int to)  /* the owner's nearest building that lists the training */
{
	const World *w = s->world; int i, j, best = -1; long bd = 0;
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		long dx, dy, d;
		if (t->owner != u->owner || !standing2(s, i)) continue;
		for (j = 0; j < 3 && s->bstats[t->type].trains[j] != to; j++) ;
		if (j == 3) continue;
		dx = t->x / WORLD_SQ - u->sx; dy = t->y / WORLD_SQ - u->sy; d = dx * dx + dy * dy;
		if (best < 0 || d < bd) { best = i; bd = d; }
	}
	return best;
}

static int orderTrain2(Sim *s, Unit *u, int to)
{
	int into = simTrainsInto2(s, u->type, to), r, k;
	if (!into) return -1;
	if ((r = simMayTrain2(s, u->owner, into))) return r;
	if ((k = trainer2(s, u, to)) < 0) return SIM_NEED_BUILDING;
	if (s->resources[u->owner] < s->stats[into].price) return SIM_NEED_RESOURCES;
	if (s->butanium[u->owner] < s->stats[into].priceButanium) return SIM_NEED_BUTANIUM;
	if (s->food && s->supplies[u->owner] < s->stats[into].priceSupplies) return SIM_NEED_SUPPLIES;
	s->resources[u->owner] -= s->stats[into].price; s->butanium[u->owner] -= s->stats[into].priceButanium;
	if (s->food) s->supplies[u->owner] -= s->stats[into].priceSupplies;
	u->target = 0; u->site = 0;
	u->job = JOB_TRAIN; u->trainTo = (uint8_t)into; u->jobt = 0; u->tries = 0;
	enter(s, u, k);
	return 0;
}

/* ---- training and research ----
 * The tech tree from the dependency chart and the help (docs/rules.md): who can be trained into
 * what, where, and what it needs. "need" counts units of the starting rank in play. Seen in the
 * game: an Initiate in the Temple was offered "train Mage" alone; it cost 100 (the Shaman's
 * price in the unit table) at the click, and the Shaman walked out by itself, within 3 s; a
 * Temple's research cost 1000 and kept the unit busy 44-54 s. Assumed: every training takes
 * 3 s, every research 1000 and 50 s; a unit sent to train from outside walks in first.
 * Checked against WW.EXE's own table (unit record +0x19 a count, +0x1a discoveries, +0x1c a mask of
 * building roles and unit ranks; read by 0x42b958): the rows agree, with two things the chart does
 * not say. The Destroyer and the Assassin need a Laboratory. And a count is per unit of the new
 * rank: with n of them already, n + 1 times the count are needed (5 Servants for the first
 * Architect, 10 for the second), a unit on its way to its training counted as what it will be
 * (0x4514c8). The command is offered only when all of it holds (0x4514c8, 0x44df9c). */
#define TRAIN_STEPS    (3 * SIM_HZ)
#define RESEARCH_STEPS (50 * SIM_HZ)
#define NONE 255
typedef struct { uint8_t from, kind, to, role, need, research, reqRole, reqRank; } Training;
static const Training trainings[4][7] = {
	{	/* Tha'Roon */
		{ 2, TRAIN_WARRIOR, 7, 3, 0, NONE, NONE, 0 },  /* Executioner at the Academy */
		{ 2, TRAIN_SCOUT, 5, 3, 0, NONE, NONE, 0 },    /* Rogue */
		{ 2, TRAIN_MAGE, 9, 5, 0, NONE, NONE, 0 },     /* Psychic at the University */
		{ 2, TRAIN_ADVWORKER, 3, 4, 5, NONE, NONE, 0 },/* Architect: 5 Servants, Laboratory */
		{ 7, TRAIN_WARRIOR, 8, 3, 3, 1, 4, 0 },        /* Destroyer: 3 Executioners, a Laboratory, discovery 1 */
		{ 5, TRAIN_SCOUT, 6, 3, 4, 0, 4, 0 },          /* Assassin: 4 Rogues, a Laboratory, discovery 0 */
		{ 9, TRAIN_MAGE, 10, 5, 4, 2, NONE, 0 },       /* Psionic: 4 Psychics, discovery 2 */
	}, {	/* Obblinox */
		{ 2, TRAIN_WARRIOR, 7, 3, 0, NONE, NONE, 0 },  /* Veteran at the Military Base */
		{ 2, TRAIN_SCOUT, 5, 3, 0, NONE, NONE, 8 },    /* Agent: needs a Captain */
		{ 2, TRAIN_MAGE, 9, 5, 0, NONE, 3, 0 },        /* Sorcerer at a Cathedral: needs a Military Base */
		{ 2, TRAIN_ADVWORKER, 3, 4, 4, NONE, NONE, 0 },/* Engineer: 4 Workers, Garage */
		{ 7, TRAIN_WARRIOR, 8, 3, 3, NONE, 4, 0 },     /* Captain: 3 Veterans, a Garage */
		{ 5, TRAIN_SCOUT, 6, 3, 4, 1, 4, 0 },          /* Spy: 4 Agents, Garage, discovery 1 */
		{ 9, TRAIN_MAGE, 10, 5, 5, 2, NONE, 0 },       /* Warlock: 5 Sorcerers, discovery 2 */
	}, {	/* Eaggra */
		{ 2, TRAIN_WARRIOR, 7, 3, 0, NONE, 0, 0 },     /* Squire at a Garrison: needs a Plantation */
		{ 2, TRAIN_SCOUT, 5, 3, 0, NONE, NONE, 0 },    /* Scout */
		{ 2, TRAIN_MAGE, 9, 5, 0, NONE, NONE, 0 },     /* Druid at a Conservatory */
		{ 2, TRAIN_ADVWORKER, 3, 4, 3, NONE, NONE, 0 },/* Artisan: 3 Scrubs, Plant */
		{ 7, TRAIN_WARRIOR, 8, 3, 5, 0, NONE, 0 },     /* Knight: 5 Squires, discovery 0 */
		{ 5, TRAIN_SCOUT, 6, 3, 4, NONE, NONE, 0 },    /* Ranger: 4 Scouts */
		{ 9, TRAIN_MAGE, 10, 5, 4, 1, NONE, 0 },       /* Arch Druid: 4 Druids, discovery 1 */
	}, {	/* Shama'Li */
		{ 2, TRAIN_WARRIOR, 7, 3, 0, 1, NONE, 0 },     /* Defender at an Outpost: discovery 1 (at a Temple) */
		{ 2, TRAIN_SCOUT, 5, 3, 0, NONE, NONE, 0 },    /* Disciple at an Outpost */
		{ 2, TRAIN_MAGE, 9, 5, 0, NONE, NONE, 0 },     /* Shaman at the Temple */
		{ 2, TRAIN_ADVWORKER, 3, 4, 4, NONE, NONE, 0 },/* Designer: 4 Initiates, Guild House */
		{ 7, TRAIN_WARRIOR, 8, 3, 4, 2, NONE, 0 },     /* Templar: 4 Defenders, discovery 2 */
		{ 5, TRAIN_SCOUT, 6, 3, 4, 0, NONE, 0 },       /* Grand Master: 4 Disciples, discovery 0 */
		{ 9, TRAIN_MAGE, 10, 5, 4, NONE, NONE, 0 },    /* Guru: 4 Shamans at the Temple */
	}
};

/* War Wind II (WARWIND2.EXE 0x45afe0): each side's leaders are its first types, 12-13, 31-32, 49-51
 * and 66-69; they are rank 1 here and its other types have no rank yet. */
/* The group a unit works as: WW.EXE's command bar (0x44ce00) takes the Primemaker (type 32) and
 * the hero of type 57 as group 2, a worker, so they build, work the land and repair (a player
 * missed it, 2026-12). */
int simWorkGroup(const Sim *s, const Unit *u)
{
	if (!rules2 && (u->type == 32 || u->type == 57)) return 2;
	return s->stats[u->type].group;
}

int simRank(int type)
{
	if (rules2) return type == 12 || type == 13 || type == 31 || type == 32 || (type >= 49 && type <= 51) || (type >= 66 && type <= 69);
	return type >= 12 && type < 52 ? (type - 12) % 10 + 1 : 0;
}

static int countRank(const Sim *s, int owner, int race, int rank)
{
	int i, n = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *v = &s->unit[i];
		n += v->owner == owner && v->state == UNIT_ALIVE && !v->recruit && v->type == 12 + race * 10 + rank - 1;
	}
	return n;
}

/* Unit u's race (0-3), or -1 for creatures and others. */
static int raceOf(const Unit *u) { return rules2 ? -1 : u->type >= 12 && u->type < 52 ? (u->type - 12) / 10 : u->type >= 67 && u->type <= 70 ? u->type - 67 : -1; }   /* the four war machines too (WW.EXE 0x42b3e8) */

/* The war machines (WW.EXE 0x4513bc, 0x42b47c; the help's page 35): an Assassin, Captain, Artisan
 * or Guru with all five bio-upgrades becomes its race's Jump Troop, Colossus, Grenadier or
 * Elemental (types 67-70) through the same "advance unit training" command. It needs a technical
 * facility, the race's discovery (Tha'Roon 16, the others 14) and, Tha'Roon and Obblinox, an
 * arcanery; Shama'Li a war college. 1000, 1200, 1300, 1200 (the training table's row for group
 * 13, 0x4b61fc). Ours: it is done in the technical facility (the game: in the building it is in). */
static const Training machines[4] = {
	{ 6, TRAIN_MACHINE, 13, 4, 0, 16, 5, 0 }, { 8, TRAIN_MACHINE, 13, 4, 0, 14, 5, 0 },
	{ 3, TRAIN_MACHINE, 13, 4, 0, 14, NONE, 0 }, { 10, TRAIN_MACHINE, 13, 4, 0, 14, 3, 0 } };
static const uint16_t machinePrice[4] = { 1000, 1200, 1300, 1200 };
static int trainedType(int race, int to) { return to == 13 ? 67 + race : 12 + race * 10 + to - 1; }
static int trainPrice(const Sim *s, int race, int to) { return to == 13 ? machinePrice[race] : s->stats[12 + race * 10 + to - 1].price; }

static const Training *training(const Unit *u, int kind)
{
	int race = raceOf(u), k;
	if (race < 0) return NULL;
	if (kind == TRAIN_MACHINE) return u->type < 52 && machines[race].from == simRank(u->type) && (u->bio & 0x1f) == 0x1f ? &machines[race] : NULL;
	for (k = 0; k < 7; k++)
		if (trainings[race][k].from == simRank(u->type) && trainings[race][k].kind == kind) return &trainings[race][k];
	return NULL;
}

/* As WW.EXE 0x4514c8 counts a rank: a unit on its way to be trained is what it will be. */
static int countAs(const Sim *s, int owner, int race, int rank)
{
	int i, n = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *v = &s->unit[i]; int r;
		if (v->owner != owner || v->state != UNIT_ALIVE || v->recruit || raceOf(v) != race) continue;
		r = v->job == JOB_TRAIN && v->trainTo ? v->trainTo : v->type < 52 ? simRank(v->type) : 13;
		n += r == rank;
	}
	return n;
}

/* What unit u lacks for training t: 0 nothing, or simOrderTrain's codes. The price is not part of it. */
static int trainMissing(const Sim *s, const Unit *u, const Training *t, int kind)
{
	int owner = u->owner, race = raceOf(u);
	if (!hasRole(s, owner, t->role)) return SIM_NEED_BUILDING - t->role;
	if (t->reqRole != NONE && !hasRole(s, owner, t->reqRole)) return SIM_NEED_BUILDING - t->reqRole;
	if (simForbiddenUnit(s, race, trainedType(race, t->to))) return SIM_FORBIDDEN;
	if (t->reqRank && !countAs(s, owner, race, t->reqRank)) return SIM_NEED_UNIT - t->reqRank;
	if (t->need && countAs(s, owner, race, t->from) < t->need * (countAs(s, owner, race, t->to) + 1)) return SIM_NEED_UNIT - t->from;
	if (t->research != NONE && !(s->discovered[owner] >> t->research & 1)) return SIM_NEED_RESEARCH - (kind == TRAIN_MACHINE ? 4 : t->role);
	return 0;
}

void simUnitWalkOut(Sim *s, int unit) { if (unit >= 0 && unit < s->nUnit && s->unit[unit].state == UNIT_ALIVE) walkOut(s, &s->unit[unit]); }

int simDoorSquare(const Sim *s, int thing, int *x, int *y)
{
	const Thing *t;
	if (rules2 || thing < 0 || thing >= s->world->nThing) return 0;
	t = &s->world->thing[thing];
	if (t->kind != THING_BUILDING || t->type >= WW1_BUILDING_TYPES) return 0;
	*x = t->x / WORLD_SQ + door1[t->type][0]; *y = t->y / WORLD_SQ + door1[t->type][1];
	return 1;
}

int simDoorOffset(int type, int *dx, int *dy)
{
	if (rules2 || type < 0 || type >= WW1_BUILDING_TYPES) return 0;
	*dx = door1[type][0]; *dy = door1[type][1];
	return 1;
}

int simTrainRole(const Sim *s, int u, int kind)
{
	const Training *t = u >= 0 && u < s->nUnit && !rules2 ? training(&s->unit[u], kind) : NULL;
	return t ? t->role : -1;
}

int simTrainKinds(const Sim *s, int u, int kinds[4])
{
	const Unit *un = &s->unit[u];
	int k, n = 0;
	if (un->recruit || un->state != UNIT_ALIVE) return 0;
	for (k = TRAIN_WARRIOR; k <= TRAIN_MACHINE; k++) {
		const Training *t = training(un, k);
		if (!t || trainMissing(s, un, t, k)) continue;
		kinds[n++] = k;
	}
	return n;
}

/* The owner's nearest finished building of `role` to the unit: its World.thing, -1 none. */
static int nearestRole(const Sim *s, const Unit *u, int role)
{
	const World *w = s->world; int i, best = -1; long bd = 0;
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		long dx, dy, d;
		if (t->owner != u->owner || ROLE(t->type) != role || !finished(s, i)) continue;
		dx = t->x / WORLD_SQ - u->sx; dy = t->y / WORLD_SQ - u->sy; d = dx * dx + dy * dy;
		if (best < 0 || d < bd) { best = i; bd = d; }
	}
	return best;
}

static int insideThing(const Sim *s, const Unit *u, int k)
{
	const Thing *t = &s->world->thing[k];
	const BuildingStats *b = &s->bstats[t->type];
	int x0 = t->x / WORLD_SQ, y0 = t->y / WORLD_SQ;
	return u->sx >= x0 && u->sy >= y0 && u->sx < x0 + b->w && u->sy < y0 + b->h;
}

static void enter(Sim *s, Unit *u, int k)                 /* walk into building k */
{
	const Thing *t = &s->world->thing[k];
	const BuildingStats *b = &s->bstats[t->type];
	setIn(u, t->x / WORLD_SQ, t->y / WORLD_SQ, t->x / WORLD_SQ + b->w, t->y / WORLD_SQ + b->h);
	u->entering = 1;
	moveOne(s, (int)(u - s->unit), u->in[0] + b->w / 2, u->in[1] + b->h / 2);
}

/* War Wind: onto the square of building k that was pointed at, when it is one of its rooms or its
 * door (a player's account: a Courthouse has four rooms and its door, the long buildings two and
 * the door, and each can be stood in); else as enter(). A unit already inside changes rooms. */
static void enterAt(Sim *s, Unit *u, int k, int sx, int sy)
{
	const Thing *t = &s->world->thing[k];
	const BuildingStats *b = &s->bstats[t->type];
	int16_t box[4];
	box[0] = (int16_t)(t->x / WORLD_SQ); box[1] = (int16_t)(t->y / WORLD_SQ); box[2] = (int16_t)(box[0] + b->w); box[3] = (int16_t)(box[1] + b->h);
	if (rules2 || t->type >= 24 || sx < box[0] || sy < box[1] || sx >= box[2] || sy >= box[3] || wall1(s->world, box, sx, sy)) {
		if (!insideThing(s, u, k)) enter(s, u, k);
		return;
	}
	if (u->sx == sx && u->sy == sy) return;
	setIn(u, box[0], box[1], box[2], box[3]);
	u->entering = 1;
	moveOne(s, (int)(u - s->unit), sx, sy);
}

int simOrderEnter(Sim *s, int owner, int sx, int sy)
{
	const World *w = s->world; int i, k = -1;
	for (i = 0; i < w->nThing && k < 0; i++) {
		const Thing *t = &w->thing[i]; const BuildingStats *b;
		int x0, y0;
		if (t->owner != owner || !(rules2 ? standing2(s, i) && (!s->bstats[t->type].kind || s->bstats[t->type].store) : finished(s, i))) continue;   /* War Wind II (assumed): the buildings with a door, and the stores */
		b = &s->bstats[t->type]; x0 = t->x / WORLD_SQ; y0 = t->y / WORLD_SQ;
		if (sx >= x0 && sy >= y0 && sx < x0 + b->w && sy < y0 + b->h) k = i;
	}
	if (k < 0) return 0;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (!u->selected || u->owner != owner || u->state != UNIT_ALIVE || u->recruit || s->stats[u->type].group == 11 || (!rules2 && outdoor1[u->type])) continue;
		u->target = 0; u->site = 0; u->job = JOB_NONE; u->cast = 0; u->wayN = 0; unroam(u); u->close = 0; u->targetB = 0;
		enterAt(s, u, k, sx, sy);
	}
	return 1;
}

int simOrderTrain(Sim *s, int owner, int ui, int kind)
{
	Unit *u; const Training *t; int race, price, k;
	if (ui < 0 || ui >= s->nUnit) return -1;
	u = &s->unit[ui];
	if (rules2) return u->owner == owner && u->state == UNIT_ALIVE ? orderTrain2(s, u, kind) : -1;
	if (u->owner != owner || u->state != UNIT_ALIVE || u->recruit || !(t = training(u, kind))) return -1;
	race = raceOf(u);
	if (u->job == JOB_TRAIN) return -1;                     /* already on its way to one */
	if ((k = trainMissing(s, u, t, kind))) return k;
	price = trainPrice(s, race, t->to);
	if (s->resources[owner] < price) return SIM_NEED_RESOURCES;
	s->resources[owner] -= price;                           /* at the click (seen) */
	k = nearestRole(s, u, t->role);
	u->target = 0; u->site = 0;
	u->job = JOB_TRAIN; u->trainTo = t->to; u->jobt = 0; u->tries = 0;
	if (!insideThing(s, u, k)) enter(s, u, k);
	else {                                                   /* already in it: the footprint is its way out */
		const Thing *th = &s->world->thing[k]; const BuildingStats *b = &s->bstats[th->type];
		setIn(u, th->x / WORLD_SQ, th->y / WORLD_SQ, th->x / WORLD_SQ + b->w, th->y / WORLD_SQ + b->h);
		u->npath = 0;
	}
	return 0;
}

/* Research, as WW.EXE decides it (docs/formats.md): what a unit can find depends on its race,
 * the building's role (3 war college, 4 technical facility, 5 arcanery), its rank (1-10) and what
 * the clan has found and built. It costs 2500 influence (and needs that much) and the price of
 * the race and building, at the click; when done, the open discoveries are shuffled and the first
 * is made; if none is left by then, both are paid back. Kept from our measurements: 50 s. */
static const uint16_t researchPrice[3][4] = {            /* WW.EXE 0x4b61ac: role 3, 4, 5 x race */
	{ 1000, 2000, 1500, 2000 }, { 1000, 1500, 2000, 1500 }, { 1500, 2000, 1500, 1000 } };

long simResearchPrice(int race, int role)
{
	return race >= 0 && race < 4 && role >= 3 && role <= 5 ? researchPrice[role - 3][race] : 0;
}

static uint32_t openDiscoveries(const Sim *s, int owner, int race, int role, int rank)
{
	uint32_t had = s->discovered[owner], o = 0;
	int net = s->mission < 0, m = s->mission;            /* outside a campaign every mission gate is open */
	int war = hasRole(s, owner, 3), tech = hasRole(s, owner, 4), arc = hasRole(s, owner, 5);
#define H(b) (had >> (b) & 1)
	switch (race) {
	case 0:                                               /* Tha'Roon */
		if (role == 3) { if (rank == 5 && !H(0)) o |= 1u << 0; if (rank == 7 && !H(1)) o |= 1u << 1; }
		else if (role == 4) {
			if (rank == 3) {
				if (!H(3) && war) o |= 1u << 3;
				if (!H(4)) o |= 1u << 4;
				if (!H(5) && H(4) && arc) o |= 1u << 5;
				if (net || m != 0) { if (!H(16) && H(4) && arc) o |= 1u << 16; if (!H(17) && H(4) && arc) o |= 1u << 17; }
			}
			o |= ~had & 0xf800;
		} else if (role == 5) {
			if (rank == 9) { o = ~had & 0x3c0; if (!H(2)) o |= 1u << 2; }
			else if (rank == 10) o = ~had & 0x7c0;
		}
		break;
	case 1:                                               /* Obblinox */
		if (role == 3) { if (rank == 5 && !H(1)) o |= 1u << 1; }
		else if (role == 4) {
			if (rank == 3) {
				if (!H(3)) o |= 1u << 3;
				if (!H(4) && H(3) && tech) o |= 1u << 4;
				if ((net || m != 2) && !H(0)) o |= 1u << 0;
				if (net || m != 0) { if (!H(14) && H(3)) o |= 1u << 14; if (!H(15) && H(3)) o |= 1u << 15; }
			}
			o |= ~had & 0x3800;
		} else if (role == 5) {
			if (rank == 9) { if (!H(2)) o |= 1u << 2; o |= ~had & 0x60; }
			else if (rank == 10) o = ~had & 0x1e0;
		}
		break;
	case 2:                                               /* Eaggra */
		if (role == 3) { if (rank == 7 && !H(0)) o |= 1u << 0; }
		else if (role == 4) {
			if (rank == 3) {
				if (!H(2)) o |= 1u << 2;
				if (net || m != 0) { if (!H(14)) o |= 1u << 14; if (!H(15)) o |= 1u << 15; }
			}
			o |= ~had & 0xe00;
		} else if (role == 5) {
			if (rank == 9) { o = ~had & 0x78; if (!H(1)) o |= 1u << 1; }
			else if (rank == 10) o = ~had & 0x1f8;
		}
		break;
	case 3:                                               /* Shama'Li */
		if (role == 3) {
			if (rank == 5 && !H(0)) o |= 1u << 0;
			else if (rank == 7 && !H(2)) o |= 1u << 2;
			else if (rank == 3 && !H(3)) o |= 1u << 3;
		} else if (role == 4) {
			if (rank == 3 && !H(4)) o |= 1u << 4;
			if (!H(6)) o |= 1u << 6;
			if (net || m != 1) o |= ~had & 0x3e00;        /* Shama'Li 2: no bio-upgrades */
			else o &= ~had;
		} else if (role == 5) {
			if ((rank == 2 || rank == 3) && !H(1)) o |= 1u << 1;
			else if (rank == 9 && !H(7)) o |= 1u << 7;
			else if (rank == 10 && !H(8)) o |= 1u << 8;
		}
		break;
	}
#undef H
	(void)tech;
	return o & 0x3ffff;
}

/* The building role unit u stands in, if it is a finished research building of its owner; -1. */
static int researchBuilding(const Sim *s, const Unit *u)
{
	const World *w = s->world; int i;
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		int role = t->type % 6;
		if (t->owner == u->owner && t->type < RACE_BUILDINGS && role >= 3 && finished(s, i) && insideThing(s, u, i)) return role;
	}
	return -1;
}

int simResearchRole(const Sim *s, int ui)
{
	const Unit *u = &s->unit[ui];
	if (u->state != UNIT_ALIVE || u->recruit || raceOf(u) < 0 || u->job == JOB_RESEARCH) return -1;
	return researchBuilding(s, u);
}

uint32_t simResearchOpen(const Sim *s, int ui)
{
	const Unit *u = &s->unit[ui];
	int role = simResearchRole(s, ui), j;
	uint32_t o;
	if (role < 0) return 0;
	o = openDiscoveries(s, u->owner, raceOf(u), role, simRank(u->type));
	for (j = 0; j < s->nUnit && o; j++) {                 /* the game holds one back per research under way */
		const Unit *v = &s->unit[j];
		if (v->job == JOB_RESEARCH && v->owner == u->owner && raceOf(v) == raceOf(u)) {
			int b;
			for (b = 0; b < 32; b++) if (o >> b & 1) { o &= ~(1u << b); break; }
		}
	}
	return o;
}

int simOrderResearch(Sim *s, int owner, int ui)
{
	Unit *u; int role; long price;
	if (ui < 0 || ui >= s->nUnit || s->unit[ui].owner != owner || (role = simResearchRole(s, ui)) < 0) return -1;
	if (!simResearchOpen(s, ui)) return SIM_NOTHING_TO_RESEARCH;
	if (s->influence[owner] < RESEARCH_INFLUENCE) return SIM_NEED_INFLUENCE;
	price = simResearchPrice(raceOf(&s->unit[ui]), role);
	if (s->resources[owner] < price) return SIM_NEED_RESOURCES;
	s->resources[owner] -= price;                          /* at the click (seen) */
	s->influence[owner] -= RESEARCH_INFLUENCE;
	u = &s->unit[ui];
	u->target = 0; u->site = 0; u->npath = 0;
	u->job = JOB_RESEARCH; u->researchRole = (uint8_t)role; u->jobt = 0;
	return 0;
}

static void discover(Sim *s, Unit *u)
{
	int race = raceOf(u), k, owner = u->owner;
	uint32_t o = openDiscoveries(s, owner, race, u->researchRole, simRank(u->type));
	uint8_t order[32];
	for (k = 0; k < 32; k++) order[k] = (uint8_t)k;
	for (k = 0; k < 32; k++) { int r = (int)rnd(s, 32); uint8_t t = order[k]; order[k] = order[r]; order[r] = t; }   /* as the game shuffles */
	for (k = 0; k < 32; k++)
		if (o >> order[k] & 1) { s->discovered[owner] |= 1u << order[k]; s->news[owner] = 1 + order[k]; return; }
	s->influence[owner] += RESEARCH_INFLUENCE;            /* nothing left: paid back */
	if (s->influence[owner] > INFLUENCE_MAX) s->influence[owner] = INFLUENCE_MAX;
	s->resources[owner] += simResearchPrice(race, u->researchRole);
	s->news[owner] = -1;
}

static void becomes(Sim *s, Unit *u, int type)            /* trained: the same unit, a new type */
{
	Thing *t = &s->world->thing[u->thing];
	int full = s->stats[u->type].hp ? s->stats[u->type].hp : 1;
	u->hp = (uint16_t)((long)u->hp * s->stats[type].hp / full);   /* keeps its share of hit points (assumed) */
	if (!u->hp) u->hp = 1;
	u->type = (uint8_t)type; t->type = (uint8_t)type;
	u->trained = 0; u->magic = 0;                         /* War Wind II: the new type's skills (assumed) */
	if (s->stats[type].mana && !u->mana && !u->spells) newMage(s, u);   /* a new mage (assumed: as if made) */
	t->set = worldUnitSet(s->world, (unsigned)type);
	u->animates = t->set && (t->set->count >= 44 || (rules2 && simIsVehicle(u->type) && t->set->count >= 21));
	u->loads = 0; u->carried = 0;
	setFrame(s, u);
}

/* ---- bio-upgrades and treatment in a technical facility (WW.EXE: 0x450ea4, 0x450f48, 0x48b29b) ---- */

static int techInside(const Sim *s, const Unit *u)
{
	const World *w = s->world; int i;
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		if (t->owner == u->owner && t->type < RACE_BUILDINGS && t->type % 6 == 4 && finished(s, i) && insideThing(s, u, i)) return 1;
	}
	return 0;
}

static int countType(const Sim *s, int owner, int type)
{
	int i, n = 0;
	for (i = 0; i < s->nUnit; i++) if (s->unit[i].owner == owner && s->unit[i].state == UNIT_ALIVE && !s->unit[i].recruit && s->unit[i].type == type) n++;
	return n;
}

int simUpgrades(const Sim *s, int ui)
{
	static const uint8_t bit[5] = { SIM_BIO_STRENGTH, SIM_BIO_STEALTH, SIM_BIO_VISION, SIM_BIO_SPEED, SIM_BIO_RESILIENCE };
	static const uint8_t at[5] = { 3, 1, 2, 4, 0 };         /* each kind's discovery after the race's first: Resilience, Stealth, Vision, Strength, Speed */
	const Unit *u; int race, rank, base, k, m = 0; uint32_t d;
	if (ui < 0 || ui >= s->nUnit) return 0;
	u = &s->unit[ui]; race = raceOf(u); rank = simRank(u->type);
	if (race < 0 || u->state != UNIT_ALIVE || u->recruit || rank == 4 || u->job == JOB_UPGRADE || !hasRole(s, u->owner, 4)) return 0;   /* wherever it stands, while the clan has a technical facility (0x450ea4: player +0x40) */
	d = s->discovered[u->owner]; base = race == 0 ? 11 : 9;
	for (k = 0; k < 5; k++) {
		int ok = (d >> (base + at[k])) & 1;
		if (race == 1 && k == 4) ok = 1;                    /* Obblinox: Resilience with the Garage */
		if (race == 1 && k == 1) ok = countType(s, u->owner, 24) > 0;   /* and Stealth with an Engineer */
		if (race == 3 && !hasRole(s, u->owner, 3)) ok = 0;  /* Shama'Li: and an Outpost */
		if (race == 2 && (k == 0 || k == 3)) ok = 1;        /* Eaggra: Strength and Speed with the Plant */
		if (ok && !(u->bio & bit[k])) m |= 1 << k;
	}
	return m;
}

int simUpgradePrice(const Sim *s, int ui, int kind)
{
	int race = ui >= 0 && ui < s->nUnit ? raceOf(&s->unit[ui]) : -1;
	return race < 0 || kind < 0 || kind > 4 ? 0 : s->bioPrice[kind][race];
}

int simOrderUpgrade(Sim *s, int owner, int ui, int kind)
{
	Unit *u; int price;
	if (ui < 0 || ui >= s->nUnit || s->unit[ui].owner != owner || kind < 0 || kind > 4 || !(simUpgrades(s, ui) >> kind & 1)) return SIM_CANNOT;
	price = simUpgradePrice(s, ui, kind);
	if (s->resources[owner] < price) return SIM_NEED_RESOURCES;
	s->resources[owner] -= price;                           /* at the order (as the code: the price comes off first) */
	u = &s->unit[ui];
	u->target = 0; u->site = 0; u->npath = 0;
	u->job = JOB_UPGRADE; u->upKind = (uint8_t)kind; u->jobt = 0; u->tries = 0;
	if (!techInside(s, u)) {                                /* from outside it walks into the nearest one first (a player's account of the original) */
		int k = nearestRole(s, u, 4);
		u->cast = 0; u->wayN = 0; unroam(u); u->close = 0; u->targetB = 0;
		if (k >= 0) enter(s, u, k);
	}
	return 0;
}

int simCanTreat(const Sim *s, int ui)
{
	const Unit *u;
	if (ui < 0 || ui >= s->nUnit) return 0;
	u = &s->unit[ui];
	return raceOf(u) >= 0 && u->state == UNIT_ALIVE && !u->recruit && simRank(u->type) != 4 && u->job != JOB_TREAT
	       && u->hp < s->stats[u->type].hp && techInside(s, u);   /* help: not mercenaries */
}

int simOrderTreat(Sim *s, int owner, int ui)
{
	Unit *u;
	if (ui < 0 || ui >= s->nUnit || s->unit[ui].owner != owner || !simCanTreat(s, ui)) return SIM_CANNOT;
	if (s->resources[owner] < s->treatPrice[raceOf(&s->unit[ui])]) return SIM_NEED_RESOURCES;
	u = &s->unit[ui];
	u->target = 0; u->site = 0; u->npath = 0;
	u->job = JOB_TREAT; u->jobt = 0;
	return 0;
}

int simSight(const Sim *s, const Unit *u)
{
	if (u->effect == EFF_LANDVISION) return 12;           /* Land Vision: a fixed 12 (WW.EXE) */
	if (u->fx2 & FX2_DARK) return 1;                      /* War Wind II's Darkened Mind (0x4259b0) */
	return s->stats[u->type].sight + !!(u->bio & SIM_BIO_VISION) + (u->effect == EFF_QUEST ? 4 : 0);
}

#define STEALTH_OFF (5 * SIM_HZ)       /* after an attack a unit is Normal this long (help: "some time"; assumed) */

static int stealthOf(const Sim *s, const Unit *u)
{
	int l = s->stats[u->type].stealth + !!(u->bio & SIM_BIO_STEALTH);
	if (rules2 && (u->fx2 & FX2_EARTH)) l = 3;          /* War Wind II: Earth Form (0x425ef0) */
	return l > 4 ? 4 : l;
}

int simStealth(const Sim *s, const Unit *u)
{
	if (u->struck && s->tick - u->struck < STEALTH_OFF) return 0;
	return stealthOf(s, u);
}

/* Each player's units paint the levels they find over their sight (WW.EXE keeps five bit maps a
 * player); remade every step from the units, so it holds no state of its own. */
/* What the last findStealth wrote into which detect grid: only that is wiped the next time
 * (the whole grid, a third of a megabyte for the largest map, was most of a quiet step's cost). */
static struct { const uint8_t *buf; size_t sq; uint8_t any[9]; int16_t box[9][4]; } wrote;

static void wroteBox(const World *w, int p, int x0, int y0, int x1, int y1)
{
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= w->gw) x1 = w->gw - 1;
	if (y1 >= w->gh) y1 = w->gh - 1;
	if (x0 > x1 || y0 > y1) return;
	if (!wrote.any[p]) { wrote.any[p] = 1; wrote.box[p][0] = (int16_t)x0; wrote.box[p][1] = (int16_t)y0; wrote.box[p][2] = (int16_t)x1; wrote.box[p][3] = (int16_t)y1; return; }
	if (x0 < wrote.box[p][0]) wrote.box[p][0] = (int16_t)x0;
	if (y0 < wrote.box[p][1]) wrote.box[p][1] = (int16_t)y0;
	if (x1 > wrote.box[p][2]) wrote.box[p][2] = (int16_t)x1;
	if (y1 > wrote.box[p][3]) wrote.box[p][3] = (int16_t)y1;
}

static void stealthForget(const uint8_t *buf) { if (wrote.buf == buf) memset(&wrote, 0, sizeof wrote); }

/* For a disc of radius r (dx dx + dy dy <= r r): how far the row dy squares from the middle reaches
 * to each side. Made at first use. */
#define DISC_MAX 32
static const uint8_t *discHalf(int r)
{
	static uint8_t half[DISC_MAX][DISC_MAX], made;
	if (!made) {
		int rr, dy, h;
		for (rr = 0; rr < DISC_MAX; rr++)
			for (dy = 0; dy <= rr; dy++) {
				for (h = 0; (h + 1) * (h + 1) + dy * dy <= rr * rr; h++) ;
				half[rr][dy] = (uint8_t)h;
			}
		made = 1;
	}
	return half[r];
}

static void findStealth(Sim *s)
{
	const World *w = s->world;
	size_t sq = (size_t)w->gw * w->gh;
	int i, x, y;
	if (wrote.buf != s->detect || wrote.sq != sq) {      /* another game's grid: all of it, once */
		memset(s->detect, 0, 9 * sq);
		memset(&wrote, 0, sizeof wrote); wrote.buf = s->detect; wrote.sq = sq;
	} else
		for (i = 0; i < 9; i++) {
			if (!wrote.any[i]) continue;
			for (y = wrote.box[i][1]; y <= wrote.box[i][3]; y++)
				memset(s->detect + (size_t)i * sq + (size_t)y * w->gw + wrote.box[i][0], 0, (size_t)(wrote.box[i][2] - wrote.box[i][0] + 1));
			wrote.any[i] = 0;
		}
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int lvl, r, p = u->owner, mines;
		uint8_t *d;
		if (u->state != UNIT_ALIVE || p < 1 || p > 8 || u->recruit) continue;
		if (rules2 && (u->fx2 & FX2_EYE)) {                /* War Wind II: The Eye finds mines within 6 (0x432a70) */
			d = s->detect + (size_t)p * sq;
			wroteBox(w, p, u->sx - 6, u->sy - 6, u->sx + 6, u->sy + 6);
			for (y = u->sy - 6; y <= u->sy + 6; y++)
				for (x = u->sx - 6; x <= u->sx + 6; x++)
					if (x >= 0 && y >= 0 && x < w->gw && y < w->gh) d[y * w->gw + x] |= DETECT_MINES;
		}
		lvl = stealthOf(s, u);
		if (s->stats[u->type].group == 1 || (u->bio & SIM_BIO_VISION) || u->effect == EFF_LANDVISION) lvl = 4;   /* leaders, Vision, Land Vision: every level */
		if (u->effect == EFF_QUEST) lvl = 5;               /* Vision Quest: Mind Shield too (WW.EXE 0x45d3ff) */
		if (!lvl) continue;
		r = simSight(s, u); d = s->detect + (size_t)p * sq;
		mines = u->effect == EFF_LANDVISION || u->effect == EFF_QUEST ? DETECT_MINES : 0;   /* the spells that find mines (help) */
		wroteBox(w, p, u->sx - r, u->sy - r, u->sx + r, u->sy + r);
		if (r >= 0 && r < DISC_MAX) {                      /* the disc row by row: how far a row reaches comes from a table */
			const uint8_t *half = discHalf(r);
			int y0 = u->sy - r < 0 ? 0 : u->sy - r, y1 = u->sy + r >= w->gh ? w->gh - 1 : u->sy + r;
			for (y = y0; y <= y1; y++) {
				int h = half[abs(y - u->sy)], x0 = u->sx - h < 0 ? 0 : u->sx - h, x1 = u->sx + h >= w->gw ? w->gw - 1 : u->sx + h;
				uint8_t *q = d + (size_t)y * w->gw + x0, *e = q + (x1 - x0 + 1);
				if (x0 > x1) continue;
				if (mines) for (; q < e; q++) { if ((*q & DETECT_LEVEL) < lvl) *q = (uint8_t)((*q & DETECT_MINES) | lvl); *q |= (uint8_t)mines; }
				else for (; q < e; q++) if ((*q & DETECT_LEVEL) < lvl) *q = (uint8_t)((*q & DETECT_MINES) | lvl);
			}
			continue;
		}
		for (y = u->sy - r; y <= u->sy + r; y++)
			for (x = u->sx - r; x <= u->sx + r; x++)
				if (x >= 0 && y >= 0 && x < w->gw && y < w->gh && (x - u->sx) * (x - u->sx) + (y - u->sy) * (y - u->sy) <= r * r) {
					uint8_t *q = &d[y * w->gw + x];
					if ((*q & DETECT_LEVEL) < lvl) *q = (uint8_t)((*q & DETECT_MINES) | lvl);
					*q |= (uint8_t)mines;
				}
	}
	for (i = 0; i < SIM_MAXEYES; i++) {                     /* Clairvoyance and Seer find them too */
		const Eye *e = &s->eye[i];
		if (!e->until || s->tick >= e->until || e->owner < 1 || e->owner > 8) continue;
		wroteBox(w, e->owner, e->x0, e->y0, e->x1, e->y1);
		for (y = e->y0; y <= e->y1; y++)
			for (x = e->x0; x <= e->x1; x++)
				if (x >= 0 && y >= 0 && x < w->gw && y < w->gh) { uint8_t *q = &s->detect[(size_t)e->owner * sq + y * w->gw + x]; *q = (uint8_t)(DETECT_MINES | ((*q & DETECT_LEVEL) > 4 ? (*q & DETECT_LEVEL) : 4)); }
	}
}

int simSeesMine(const Sim *s, int p, int k)
{
	const Thing *t = &s->world->thing[k];
	if (t->owner == p || t->frame || p < 1 || p > 8) return 1;     /* one's own, and a spent one */
	return (s->detect[(size_t)p * s->world->gw * s->world->gh + (t->y / WORLD_SQ) * s->world->gw + t->x / WORLD_SQ] & DETECT_MINES) != 0;
}

int simSeenAs(const Sim *s, int p, const Unit *u)
{
	int l;
	if (u->owner == p || p < 1 || p > 8) return 0;
	if (rules2 && s->world2[p] > s->tick) return 0;      /* War Wind II: Worldly Sight shows all (0x40cca0) */
	l = simStealth(s, u);
	if (u->effect == EFF_SHIELD && !simAllied(s, p, u->owner) && p != u->effectBy)   /* Mind Shield: unseen by the others but a Vision Quest */
		return (s->detect[(size_t)p * s->world->gw * s->world->gh + u->sy * s->world->gw + u->sx] & DETECT_LEVEL) >= 5 ? 0 : 4;
	if (!l || (s->detect[(size_t)p * s->world->gw * s->world->gh + u->sy * s->world->gw + u->sx] & DETECT_LEVEL) >= l) return 0;
	return l;
}

/* War Wind: a unit being trained, researching or given an upgrade walks on the spot, turning
 * now and then (a player's account of the original, 2026-12-25; how often it turns is ours).
 * The turns come from the step count and the unit's number, not the game's dice. */
static void paceInside(const Sim *s, Unit *u)
{
	uint32_t h = (s->tick / (SIM_HZ * 3 / 4) + (uint32_t)(u - s->unit) * 7u) * 2654435761u;
	if (rules2 || u->swing) return;
	u->facing = (uint8_t)(h >> 29);
	u->walked += WALK_STEP / 3;
}

static void bioWork(Sim *s, Unit *u)
{
	static const uint8_t bit[5] = { SIM_BIO_STRENGTH, SIM_BIO_STEALTH, SIM_BIO_VISION, SIM_BIO_SPEED, SIM_BIO_RESILIENCE };
	if (!techInside(s, u)) {
		if (u->job == JOB_UPGRADE && !u->jobt) {            /* on its way in; standing still outside, it tries again a few times */
			int k;
			if (u->npath || u->nx >= 0) return;
			if (++u->tries % 10) return;
			if (u->tries <= 40 && (k = nearestRole(s, u, 4)) >= 0) { enter(s, u, k); return; }
		}
		u->job = JOB_NONE; return;                          /* it left, or cannot get in: an upgrade paid for is lost (ours) */
	}
	if (u->job == JOB_UPGRADE) {
		u->entering = 0;
		paceInside(s, u);
		if (++u->jobt >= s->upgradeSteps) { u->bio |= bit[u->upKind]; u->job = JOB_NONE; event(s, SIM_EV_DONE, u->owner, u->x, u->y); }
		return;
	}
	if (++u->jobt < TREAT_EVERY) return;                    /* treatment: a point at a time, paid for each */
	u->jobt = 0;
	if (u->hp >= s->stats[u->type].hp || s->resources[u->owner] < s->treatPrice[raceOf(u)]) { u->job = JOB_NONE; return; }
	s->resources[u->owner] -= s->treatPrice[raceOf(u)];
	u->hp++;
}

static void study(Sim *s, Unit *u)
{
	int idle = !u->npath && u->nx < 0;
	if (u->job == JOB_RESEARCH) {
		paceInside(s, u);
		if (++u->jobt >= RESEARCH_STEPS || s->quickWork) { u->job = JOB_NONE; discover(s, u); event(s, SIM_EV_DONE, u->owner, u->x, u->y); }
		return;
	}
	if (!u->in[2] || u->sx < u->in[0] || u->sy < u->in[1] || u->sx >= u->in[2] || u->sy >= u->in[3]) {
		if (!idle) return;
		if (!rules2 && u->in[2] && u->tries < 40) {         /* War Wind (ours; found with the computer's crowds: a unit standing in the doorway, or in the room it was sent to, cost the trainee its price over and over): every third of a second whoever stands idle in the door or before it steps aside, and it tries again for a free room; it gives up after 13 s */
			const World *w = s->world; int k = houseAt(s, u->in[0], u->in[1]) - 1, x, y, d;
			if (++u->tries % 10) return;
			if (k >= 0 && w->thing[k].owner == u->owner) {
				const Thing *t = &w->thing[k];
				int dx = u->in[0] + door1[t->type][0], dy = u->in[1] + door1[t->type][1], tx = -1, ty = -1;
				for (d = 0; d < 2; d++) {
					int o = dy + d < w->gh ? s->occ[(dy + d) * w->gw + dx] : 0;
					Unit *v = o ? &s->unit[o - 1] : NULL;
					if (v && v != u && v->state == UNIT_ALIVE && !v->npath && v->nx < 0 && !v->job && !v->target) walkOutOf(s, v, u->in[0] - 1, u->in[1], u->in[2] + 1, u->in[3] + 2);
				}
				for (y = u->in[1] + 1; y < u->in[3] - 1 && tx < 0; y++)
					for (x = u->in[0] + 1; x < u->in[2] - 1 && tx < 0; x++)
						if (!s->occ[y * w->gw + x]) { tx = x; ty = y; }
				if (tx >= 0) { u->entering = 1; moveOne(s, (int)(u - s->unit), tx, ty); u->job = JOB_TRAIN; setIn(u, t->x / WORLD_SQ, t->y / WORLD_SQ, t->x / WORLD_SQ + s->bstats[t->type].w, t->y / WORLD_SQ + s->bstats[t->type].h); }
			}
			return;
		}
		if (++u->tries > 3) u->job = JOB_NONE;               /* can't get in (it has paid: kept, assumed) */
		return;
	}
	if (!idle) return;
	u->entering = 0;
	paceInside(s, u);
	if (++u->jobt < (rules2 ? TRAIN2_STEPS : TRAIN_STEPS) && !s->quickWork) return;
	becomes(s, u, rules2 ? u->trainTo : trainedType(raceOf(u), u->trainTo));
	u->job = JOB_NONE;
	event(s, SIM_EV_DONE, u->owner, u->x, u->y);
	if (!rules2 && outdoor1[u->type]) { standOutside(s, u); return; }   /* a war machine: it cannot cross the room (0x425568) */
	walkOut(s, u);                                          /* walks out by itself (seen) */
}

/* ---- spells ---- */

static uint32_t clanKnows(const Sim *s, const Unit *u)   /* discoveries, with the Shama'Li's three from birth */
{
	return s->discovered[u->owner <= 8 ? u->owner : 0] | (raceOf(u) == 3 ? 0x70000u : 0);
}

uint32_t simKnownSpells(const Sim *s, int ui)
{
	const Unit *u = &s->unit[ui];
	int race = raceOf(u), k; uint32_t m = 0;
	if (race < 0) return 0;
	for (k = 0; k < 6; k++) if (s->learn[race][k].bit & u->spells) m |= 1u << s->learn[race][k].spell;
	return m;
}

uint32_t simLearnable(const Sim *s, int ui)
{
	/* WW.EXE: a mage (rank 9) the spells not marked for advanced mages, an advanced mage (rank
	 * 10) any; each needs its research and enough full mana, and not learned yet */
	const Unit *u = &s->unit[ui];
	int race = raceOf(u), rank = simRank(u->type), k; uint32_t m = 0, had = clanKnows(s, u);
	if (race < 0 || (rank != 9 && rank != 10) || u->state != UNIT_ALIVE || u->job == JOB_LEARN) return 0;
	for (k = 0; k < 6; k++) {
		const LearnRule *l = &s->learn[race][k];
		if (!l->bit || !(l->need & had) || (l->bit & u->spells) || l->minMana > s->stats[u->type].mana) continue;
		if (l->advanced && rank != 10) continue;
		m |= 1u << l->spell;
	}
	return m;
}

int simSpellTarget(int spell)
{
	switch (spell) {
	case SPELL_HEALING: return TARGET_FRIEND;
	case SPELL_MENTAL_BLAST: return TARGET_ENEMY;
	case SPELL_FIERY_BOLT: case SPELL_CRUMBLING: case SPELL_CLAIRVOYANCE: case SPELL_SEER: case SPELL_TREE_GROWTH: case SPELL_METEOR_STORM: return TARGET_GROUND;
	case SPELL_MIND_SHIELD: case SPELL_COMMAND_VOICE: case SPELL_BLOOD_BOIL: case SPELL_GROUND_FRIEND: case SPELL_REGEN_TOUCH:
	case SPELL_NATURES_VOICE: case SPELL_VISION_QUEST: return TARGET_ANY;   /* WW.EXE checks no owner for these */
	case SPELL_FEAR: case SPELL_PHANTASM: case SPELL_LAND_VISION: case SPELL_INSIGHT: case SPELL_SUMMONING: return TARGET_SELF;   /* the record's self-cast flag */
	default: return -1;
	}
}

/* A computer player's caster knows whatever it could learn, for nothing (WW.EXE 0x493f48 ORs
 * what 0x455674 allows into the learned byte before it looks for a spell to cast). */
void simLearnFree(Sim *s, int ui)
{
	Unit *u = &s->unit[ui];
	uint32_t m = simLearnable(s, ui); int race = raceOf(u), k;
	if (race < 0 || !m) return;
	for (k = 0; k < 6; k++) if (m >> s->learn[race][k].spell & 1) u->spells |= s->learn[race][k].bit;
}

int simOrderLearn(Sim *s, int owner, int ui, int spell)
{
	Unit *u = &s->unit[ui];
	if (u->owner != owner || spell < 0 || spell >= SIM_SPELLS || !(simLearnable(s, ui) >> spell & 1)) return SIM_CANNOT;
	if (s->resources[owner] < LEARN_PRICE) return SIM_NEED_RESOURCES;
	s->resources[owner] -= LEARN_PRICE;
	u->job = JOB_LEARN; u->learning = (uint8_t)spell; u->jobt = 0;
	u->npath = 0; u->target = 0; u->site = 0; u->cast = 0; u->targetB = 0;
	return 0;
}

static void learn(Sim *s, Unit *u)                       /* standing where it is (seen) */
{
	int race = raceOf(u), k;
	if (++u->jobt < LEARN_STEPS) return;
	for (k = 0; k < 6; k++) if (s->learn[race][k].spell == u->learning) u->spells |= s->learn[race][k].bit;
	u->job = JOB_NONE;
}

int simOrderCast(Sim *s, int owner, int ui, int spell, int target, int sx, int sy)
{
	Unit *u = &s->unit[ui];
	int kind = spell >= 0 && spell < SIM_SPELLS ? simSpellTarget(spell) : -1;
	if (u->owner != owner || u->state != UNIT_ALIVE || kind < 0 || !(simKnownSpells(s, ui) >> spell & 1)) return SIM_CANNOT;
	if (simCrying(s, u)) return SIM_CANNOT;              /* no spells under the Battle Cry (the help) */
	if (kind == TARGET_SELF) { target = ui; sx = u->sx; sy = u->sy; }
	if (kind != TARGET_GROUND) {
		const Unit *v;
		if (target < 0 || target >= s->nUnit) return SIM_CANNOT;
		v = &s->unit[target];
		if (v->state != UNIT_ALIVE || (kind == TARGET_FRIEND && !simAllied(s, owner, v->owner)) || (kind == TARGET_ENEMY && !simHostile(s, u, v))) return SIM_CANNOT;
	} else if (sx < 0 || sy < 0 || sx >= s->world->gw || sy >= s->world->gh) return SIM_CANNOT;
	if (u->mana < s->spell[spell].cost) return SIM_NEED_MANA;   /* "Not enough mana to cast spell." */
	u->cast = (uint8_t)(spell + 1);
	u->castOn = kind == TARGET_GROUND ? 0 : (uint16_t)(target + 1);
	u->castX = (int16_t)sx; u->castY = (int16_t)sy;
	u->target = 0; u->job = JOB_NONE; u->site = 0; u->tgx = u->tgy = -1; u->repath = 0;
	return 0;
}

/* The unit goes to the owner (Command Voice, Nature's Voice): stops, forgets its orders and its
 * mission script's part. Units no longer hostile to it that were attacking it stop (ours, not
 * read from WW.EXE: the escort that wore Tha'Roon 4's Rubble Fiend down went on hitting it once it
 * had joined, and killed it). */
#define METEOR_SPRITE 261                 /* RES.001 (WW.EXE 0x80010105), on half the burning squares */
static void giveUnit(Sim *s, Unit *v, int owner)
{
	int i, me = (int)(v - s->unit) + 1;
	v->owner = (uint8_t)owner; s->world->thing[v->thing].owner = (uint8_t)owner;
	for (i = 0; i < s->nUnit; i++) {
		Unit *o = &s->unit[i];
		if (o != v && (o->target == me || o->targetB == me) && !simHostile(s, o, v)) { if (o->target == me) o->target = 0; if (o->targetB == me) o->targetB = 0; }
	}
	v->target = 0; v->targetB = 0; v->npath = 0; v->job = JOB_NONE; v->cast = 0; v->selected = 0;
	v->sflags = 0; v->squad = 0; v->trigs = 0; v->afraidUntil = 0;
	if (v->dormant) { v->dormant = 0; v->waking = 1; }   /* a creature taken while lying low gets up: else it never walks for its new side (Tha'Roon 4's Rubble Fiend) */
}
void simHurtBuilding(Sim *s, int thing, int dmg) { if (thing >= 0 && thing < s->world->nThing) hurtBuilding(s, NULL, thing, dmg); }
void simGiveUnit(Sim *s, int unit, int owner) { if (unit >= 0 && unit < s->nUnit) giveUnit(s, &s->unit[unit], owner); }

/* The free square nearest (x, y), searching rings out to 4; 1 and the square, or 0. */
static int freeNear(const Sim *s, int x, int y, int *ox, int *oy)
{
	const World *w = s->world;
	int r, i, j;
	for (r = 0; r <= 4; r++)
		for (j = y - r; j <= y + r; j++)
			for (i = x - r; i <= x + r; i++) {
				if ((abs(i - x) != r && abs(j - y) != r) || i < 0 || j < 0 || i >= w->gw || j >= w->gh) continue;
				if (w->blocked[j * w->gw + i] || (w->ground[j * w->gw + i] & GROUND_WATER) || s->occ[j * w->gw + i]) continue;
				*ox = i; *oy = j; return 1;
			}
	return 0;
}

/* A creature of the kinds the map has, for the owner, next to (x, y) (Phantasm, Summoning). */
static Unit *conjure(Sim *s, int owner, int x, int y)
{
	int type = s->creatureKinds ? s->creatureKind[rnd(s, s->creatureKinds)] : 0, k, fx, fy;   /* none on the map: a Bonca (WW.EXE) */
	Unit *c;
	if (!freeNear(s, x, y, &fx, &fy) || (k = addUnit(s, type, owner, fx, fy)) < 0) return NULL;
	c = &s->unit[k];
	c->facing = (uint8_t)rnd(s, 8);
	return c;
}

static void say(Sim *s, const Unit *u, int string)   /* a message for the human player about their unit */
{
	if (simPerson(s, u->owner)) event(s, SIM_EV_SAY, string | u->owner << 24, u->x, u->y);   /* the string, and whose unit says it */
}

/* Insight: one discovery the caster's race may still make, from what its research buildings
 * offer (WW.EXE: the roles 5, 4, 3 in turn, the first that offers any, for all ranks that research). */
static int insight(Sim *s, Unit *u) { return grantDiscovery(s, u); }
static int grantDiscovery(Sim *s, Unit *u)   /* also the Research Scroll's (the same list in WW.EXE) */
{
	static const uint8_t ranks[8] = { 2, 3, 5, 6, 7, 8, 9, 10 };
	int race = raceOf(u), role, k;
	uint32_t o = 0;
	uint8_t order[32];
	if (race < 0) return 0;
	for (role = 5; role >= 3 && !o; role--)
		for (k = 0; k < 8; k++) o |= openDiscoveries(s, u->owner, race, role, ranks[k]);
	if (!o) return 0;
	for (k = 0; k < 32; k++) order[k] = (uint8_t)k;
	for (k = 0; k < 32; k++) { int r = (int)rnd(s, 32); uint8_t t = order[k]; order[k] = order[r]; order[r] = t; }
	for (k = 0; k < 32; k++)
		if (o >> order[k] & 1) { s->discovered[u->owner] |= 1u << order[k]; s->news[u->owner] = 1 + order[k]; break; }
	return 1;
}

static void putEffect(Sim *s, Unit *v, int effect, int spell, int by)
{
	v->effect = (uint8_t)effect; v->effectBy = (uint8_t)by;          /* one at a time: a new one ends the old */
	v->effectUntil = s->tick + (uint32_t)s->spell[spell].time * 16;
}

/* What the spell does (WW.EXE): Mental Blast takes 12 hit points off its target; Fiery Bolt 20-40
 * off every unit in the 5 x 5 squares round the spot, the caster's own too; Healing gives 10
 * back, up to the full (none if already full, and then no mana is spent). */
static int spellWorks(Sim *s, Unit *u, int spell, Unit *v, int tx, int ty)
{
	int i;
	switch (spell) {
	case SPELL_MENTAL_BLAST:
		puff(s, v->x + CENTRE, v->y + CENTRE, shotSprite(u->type));
		hurt(s, u, v, 12);
		return 1;
	case SPELL_HEALING: {
		int full = s->stats[v->type].hp;
		if (v->hp >= full) return 0;
		v->hp = (uint16_t)(v->hp + 10 < full ? v->hp + 10 : full);
		puff(s, v->x + CENTRE, v->y + CENTRE, shotSprite(u->type));
		return 1;
	}
	case SPELL_CLAIRVOYANCE: case SPELL_SEER: {
		/* an eye at the spot: the squares from (x - 10) / 2 to (x + 11) / 2 in two-square cells,
		 * for the table's time x 16 steps (WW.EXE; it also shows stealthed units there, which the
		 * engine doesn't have yet) */
		int x0 = (tx - 10) / 2 * 2, y0 = (ty - 10) / 2 * 2, x1 = (tx + 11) / 2 * 2 + 1, y1 = (ty + 11) / 2 * 2 + 1;
		Eye *e = NULL;
		for (i = 0; i < SIM_MAXEYES && !e; i++) if (!s->eye[i].owner) e = &s->eye[i];
		if (!e) return 0;
		e->owner = u->owner;
		e->x0 = (int16_t)(x0 < 0 ? 0 : x0); e->y0 = (int16_t)(y0 < 0 ? 0 : y0);
		e->x1 = (int16_t)(x1 >= s->world->gw ? s->world->gw - 1 : x1); e->y1 = (int16_t)(y1 >= s->world->gh ? s->world->gh - 1 : y1);
		e->until = s->tick + (uint32_t)s->spell[spell].time * 16;
		for (i = 0; i < s->nUnit; i++) {                  /* and ends the illusions there (WW.EXE) */
			Unit *o = &s->unit[i];
			if (o->illusion && o->state == UNIT_ALIVE && o->sx >= e->x0 && o->sx <= e->x1 && o->sy >= e->y0 && o->sy <= e->y1) hurt(s, NULL, o, o->hp + 1);
		}
		return 1;
	}
	case SPELL_CRUMBLING:                               /* each building with a square in the 7 x 7: 100-500 */
		puff(s, ((tx * WORLD_SQ) << 8) + CENTRE, ((ty * WORLD_SQ) << 8) + CENTRE, shotSprite(u->type));
		for (i = 0; i < s->world->nThing; i++) {
			const Thing *t = &s->world->thing[i];
			int x0, y0;
			x0 = t->x / WORLD_SQ; y0 = t->y / WORLD_SQ;
			if (isWall(t) && s->bhp[i] && x0 >= tx - 3 && x0 <= tx + 3 && y0 >= ty - 3 && y0 <= ty + 3) { hurtBuilding(s, u, i, 100 + (int)rnd(s, 401)); continue; }   /* and walls (WW.EXE) */
			if (t->kind != THING_BUILDING || t->type >= SIM_BUILDING_TYPES) continue;
			if (x0 > tx + 3 || y0 > ty + 3 || x0 + s->bstats[t->type].w - 1 < tx - 3 || y0 + s->bstats[t->type].h - 1 < ty - 3) continue;
			hurtBuilding(s, u, i, 100 + (int)rnd(s, 401));
		}
		return 1;
	case SPELL_FIERY_BOLT:
		puff(s, ((tx * WORLD_SQ) << 8) + CENTRE, ((ty * WORLD_SQ) << 8) + CENTRE, shotSprite(u->type));
		for (i = 0; i < s->nUnit; i++) {
			Unit *o = &s->unit[i];
			if (o->state != UNIT_ALIVE || abs(o->sx - tx) > 2 || abs(o->sy - ty) > 2 || o->recruit) continue;
			hurt(s, u, o, 20 + (int)rnd(s, 21));
		}
		return 1;
	case SPELL_FEAR: {                                  /* up to 4 units in the 9 x 9 round the caster, anyone's, run for time x 16 steps */
		int n = 0, r, x, y;
		for (r = 1; r <= 4 && n < 4; r++)               /* nearest first */
			for (y = u->sy - r; y <= u->sy + r && n < 4; y++)
				for (x = u->sx - r; x <= u->sx + r && n < 4; x++) {
					Unit *o;
					if ((abs(x - u->sx) != r && abs(y - u->sy) != r) || x < 0 || y < 0 || x >= s->world->gw || y >= s->world->gh) continue;
					if (!s->occ[y * s->world->gw + x] || (o = &s->unit[s->occ[y * s->world->gw + x] - 1]) == u) continue;
					if (o->state != UNIT_ALIVE || o->afraidUntil || simIsVehicle(o->type) || o->recruit) continue;
					o->afraidUntil = s->tick + (uint32_t)s->spell[spell].time * 16; o->afraidOf = (uint16_t)(u - s->unit + 1);
					o->target = 0; o->targetB = 0; o->npath = 0; o->cast = 0; o->job = JOB_NONE;
					n++;
				}
		return 1;
	}
	case SPELL_MIND_SHIELD:
		if (v->state != UNIT_ALIVE) return 0;
		putEffect(s, v, EFF_SHIELD, spell, u->owner);
		return 1;
	case SPELL_COMMAND_VOICE: {
		int t = v->type;
		if (v->state != UNIT_ALIVE) return 0;
		if (t == 2 || t == 4 || t == 6 || t == 8 || t == 9) { say(s, u, 1038); return 0; }   /* "Creature has a natural immunity to that spell." */
		u->mana = (uint8_t)(u->mana - s->spell[spell].cost);
		u->stunUntil = s->tick + 240;                   /* the caster, either way (WW.EXE 0x4b26a4) */
		if ((int)rnd(s, 100) < 100 - v->hp / 2) giveUnit(s, v, u->owner);   /* the weaker, the likelier */
		else say(s, u, 945);                            /* "Attempt Failed." */
		return 2;
	}
	case SPELL_BLOOD_BOIL:
		if (v->state != UNIT_ALIVE || s->stats[v->type].group == 1) return 0;   /* not on a leader */
		putEffect(s, v, EFF_BOIL, spell, u->owner);
		return 1;
	case SPELL_PHANTASM: {
		Unit *c = conjure(s, u->owner, u->sx, u->sy);
		if (!c) return 0;
		c->illusion = 1;
		return 1;
	}
	case SPELL_SUMMONING: {
		Unit *c = conjure(s, u->owner, u->sx, u->sy);
		if (!c) return 0;
		c->diesAt = s->tick + (uint32_t)s->spell[spell].time * 16;
		return 1;
	}
	case SPELL_LAND_VISION: putEffect(s, u, EFF_LANDVISION, spell, u->owner); return 1;
	case SPELL_GROUND_FRIEND:
		if (v->state != UNIT_ALIVE) return 0;
		putEffect(s, v, EFF_GROUNDFRIEND, spell, u->owner);
		return 1;
	case SPELL_REGEN_TOUCH:
		if (v->state != UNIT_ALIVE) return 0;
		putEffect(s, v, EFF_REGEN, spell, u->owner);
		return 1;
	case SPELL_VISION_QUEST:
		if (v->state != UNIT_ALIVE) return 0;
		v->hp = s->stats[v->type].hp;
		putEffect(s, v, EFF_QUEST, spell, u->owner);
		return 1;
	case SPELL_TREE_GROWTH: {                           /* the 5 x 5 round the spot: thinned forest grows thick again */
		World *w = s->world; int x, y;
		for (y = ty - 2; y <= ty + 2; y++)
			for (x = tx - 2; x <= tx + 2; x++) {
				int k = y * w->gw + x, p;
				if (x < 0 || y < 0 || x >= w->gw || y >= w->gh || (p = w->plant[k]) < 0 || s->occ[k] || w->blocked[k]) continue;
				if (w->thing[p].frame > 5 || (w->thing[p].frame < 2 && !w->thing[p].hidden)) continue;
				w->thing[p].frame = (uint16_t)rnd(s, 2); w->thing[p].hidden = 0;
				w->ground[k] |= GROUND_FOREST; s->left[k] = FOREST_LOADS;
			}
		return 1;
	}
	case SPELL_METEOR_STORM: {                          /* a random block of 2 x 9 .. 9 x 2 squares burns for 96 steps */
		static const uint8_t side[6] = { 2, 3, 4, 5, 7, 9 };
		int k = (int)rnd(s, 6), h = side[k], wd = side[5 - k], x, y, m = 0;
		for (y = ty - h / 2; y < ty - h / 2 + h; y++)
			for (x = tx - wd / 2; x < tx - wd / 2 + wd; x++) {
				if (x < 0 || y < 0 || x >= s->world->gw || y >= s->world->gh) continue;
				while (m < SIM_MAXMETEOR && s->meteor[m].until > s->tick) m++;
				if (m == SIM_MAXMETEOR) return 1;
				s->meteor[m].x = (int16_t)x; s->meteor[m].y = (int16_t)y; s->meteor[m].owner = u->owner;
				s->meteor[m].caster = (uint16_t)(u - s->unit + 1); s->meteor[m].until = s->tick + 96;
				if (rnd(s, 100) < 50) puff(s, ((x * WORLD_SQ) << 8) + CENTRE, ((y * WORLD_SQ) << 8) + CENTRE, METEOR_SPRITE);
			}
		u->mana = (uint8_t)(u->mana - s->spell[spell].cost);
		return 2;
	}
	case SPELL_NATURES_VOICE: {                         /* a creature joins: likelier the more mana; it costs 100 whatever */
		int k = u->mana / 25 - 1;
		if (k > 3) k = 3;
		if (v->state != UNIT_ALIVE || s->stats[v->type].group != 11) return 0;
		u->mana = (uint8_t)(u->mana > 100 ? u->mana - 100 : 0);
		if (k > 0 && (int)rnd(s, 100) <= 30 * k) giveUnit(s, v, u->owner);
		else say(s, u, 945);
		return 2;
	}
	case SPELL_INSIGHT:                                 /* a discovery, and the caster dies; nothing to find: nothing happens */
		if (!insight(s, u)) return 0;
		hurt(s, NULL, u, u->hp + 1);
		return 2;
	}
	return 0;
}

/* A cast under way: walk until the target is within the spell's range (its own, or the caster's
 * reach when the game gives -1), then cast, playing the attack frames. */
static void castStep(Sim *s, Unit *u)
{
	int spell = u->cast - 1, range = s->spell[spell].range, tx, ty, d;
	Unit *v = NULL;
	if (range == SPELL_ANYWHERE) range = 10000;
	else if (range < 0) range = s->stats[u->type].range ? s->stats[u->type].range : 1;
	if (u->castOn) {
		v = &s->unit[u->castOn - 1];
		if (v->state != UNIT_ALIVE) { u->cast = 0; return; }
		tx = v->sx; ty = v->sy;
	} else { tx = u->castX; ty = u->castY; }
	if (u->swing || u->nx >= 0) return;                 /* finish the step or swing first */
	d = abs(tx - u->sx) > abs(ty - u->sy) ? abs(tx - u->sx) : abs(ty - u->sy);
	if (d <= range) {
		u->npath = 0;
		if (d) u->facing = (uint8_t)facingOf(tx - u->sx, ty - u->sy);
		if (u->mana >= s->spell[spell].cost) {
			int r = spellWorks(s, u, spell, v, tx, ty);   /* 2: it took the mana itself */
			if (r == 1) u->mana = (uint8_t)(u->mana - s->spell[spell].cost);
			if (r) event(s, SIM_EV_SPELL, spell, u->x, u->y);
			if (r && u->state == UNIT_ALIVE) { u->swing = 1; u->walked = 0; u->struck = s->tick ? s->tick : 1; }
		}
		u->cast = 0;
		return;
	}
	if (u->repath) { u->repath--; return; }
	if (u->npath && tx == u->tgx && ty == u->tgy) return;
	findPath(s, u, u->sx, u->sy, tx, ty, 1);
	if (u->npath && u->path[0][0] == tx && u->path[0][1] == ty) u->npath--, memmove(u->path, u->path + 1, sizeof u->path[0] * (size_t)u->npath);
	if (!u->npath) { u->cast = 0; s->stops++; return; }
	u->tgx = (int16_t)tx; u->tgy = (int16_t)ty; u->repath = SIM_HZ / 2;
}

/* ---- walls and roads ---- */

#define LAY_STEPS (SIM_HZ * 3 / 2)       /* work per piece (assumed: about 2 s a piece with the step, seen) */
static const uint16_t pieceSet[PIECES] = { 181, 183, 182, 264, 265, 214 };   /* RES.001 (WW.EXE); the bridge from the editor sets, as the maps draw it */

int simPiecePrice(const Sim *s, int kind, int race)
{
	return kind >= 0 && kind < PIECES && race >= 0 && race < 4 ? s->piecePrice[kind][race] : 0;
}

static int pieceAt(const World *w, int x, int y)
{
	int i;
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		if (t->kind == THING_WALL && !t->hidden && t->x / WORLD_SQ == x && t->y / WORLD_SQ == y) return i;
	}
	return -1;
}

/* The frame a piece shows by its neighbours of the same sort (walls join walls, a road its own
 * kind), read off all the maps: walls 5 north-south, 4 east-west, corners 0 ES 1 SW 2 NE 3 NW,
 * ends 6 (only N) 7 (only S) 8 (only W) 9 (only E), T-junctions as their straight part, alone 9;
 * roads 1 north-south, 0 otherwise, ends 2 N 5 S 3 W 4 E (rock) and 2 N 5 S 4 W 3 E (paved). */
static int pieceFrame(const World *w, int x, int y, int kind)
{
	static const uint8_t wall[16] = { 9, 6, 9, 2, 7, 5, 0, 5, 8, 3, 4, 4, 1, 5, 4, 4 };
	static const uint8_t rock[16] = { 0, 2, 4, 0, 5, 1, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0 };
	static const uint8_t paved[16] = { 1, 2, 3, 1, 5, 1, 1, 1, 4, 1, 1, 1, 1, 1, 1, 1 };
	static const int8_t d[4][2] = { { 0, -1 }, { 1, 0 }, { 0, 1 }, { -1, 0 } };
	int m = 0, b, wallish = kind == PIECE_SOLIDWALL || kind == PIECE_OFFWALL;
	if (kind == PIECE_MINE) return 0;
	for (b = 0; b < 4; b++) {
		int k = pieceAt(w, x + d[b][0], y + d[b][1]), o;
		if (k < 0) continue;
		o = w->thing[k].type;
		if (wallish ? o == PIECE_SOLIDWALL || o == PIECE_OFFWALL : o == kind) m |= 1 << b;
	}
	return wallish ? wall[m] : kind == PIECE_ROCKROAD ? rock[m] : paved[m];
}

static void reshape(World *w, int x, int y)               /* a piece and its neighbours take their shapes */
{
	static const int8_t d[5][2] = { { 0, 0 }, { 0, -1 }, { 1, 0 }, { 0, 1 }, { -1, 0 } };
	int b;
	for (b = 0; b < 5; b++) {
		int k = pieceAt(w, x + d[b][0], y + d[b][1]);
		if (k >= 0 && w->thing[k].type != PIECE_MINE) w->thing[k].frame = (uint16_t)pieceFrame(w, x + d[b][0], y + d[b][1], w->thing[k].type);
	}
}

/* Who may lay what (WW.EXE 0x4508dc): solid walls and rock roads any worker; an offensive wall
 * the Tha'Roon and Obblinox advanced worker, any Eaggra or Shama'Li worker; a paved road the
 * Tha'Roon and Shama'Li advanced worker, any Obblinox or Eaggra worker; a land mine the Tha'Roon Architect with an Academy and discovery 3,
 * the Obblinox advanced worker with a war college, the Eaggra advanced worker or Tywald, the
 * Shama'Li Designer with discovery 3; a bridge any worker, with a technical facility (the
 * Shama'Li: discovery 6). The war college is building role 3, the technical facility 4. */
int simMayLay(const Sim *s, int wi, int kind)
{
	const Unit *u;
	int race, g, owner;
	uint32_t disc;
	if (wi < 0 || wi >= s->nUnit || kind < 0 || kind >= PIECES) return SIM_CANNOT;
	u = &s->unit[wi]; race = raceOf(u); g = simWorkGroup(s, u); owner = u->owner; disc = s->discovered[owner];
	if (race < 0 || (g != 2 && g != 3) || u->state != UNIT_ALIVE) return SIM_CANNOT;
	switch (kind) {
	case PIECE_PAVEDROAD: if ((race == 0 || race == 3) && g != 3) return SIM_NEED_BUILDER - 3; break;
	case PIECE_OFFWALL: if ((race == 0 || race == 1) && g != 3) return SIM_NEED_BUILDER - 3; break;
	case PIECE_MINE:
		if (race == 2 && u->type != 34 && u->type != 57) return SIM_NEED_BUILDER - 3;
		if (race != 2 && g != 3) return SIM_NEED_BUILDER - 3;
		if ((race == 0 || race == 1) && !hasRole(s, owner, 3)) return SIM_NEED_BUILDING - 3;
		if ((race == 0 || race == 3) && !(disc >> 3 & 1)) return SIM_NEED_RESEARCH - 4;
		break;
	case PIECE_BRIDGE:
		if (race == 3 ? !(disc >> 6 & 1) : !hasRole(s, owner, 4)) return race == 3 ? SIM_NEED_RESEARCH - 4 : SIM_NEED_BUILDING - 4;
		break;
	}
	if (s->resources[owner] < simPiecePrice(s, kind, race)) return SIM_NEED_RESOURCES;
	return 0;
}

static int bridgeStand(const Sim *s, const Unit *u, int sx, int sy, int *ox, int *oy);
static int bridgeAt(const World *w, int x, int y)          /* the bridge piece covering (x, y), -1 none */
{
	int i;
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		int bx = t->x / WORLD_SQ, by = t->y / WORLD_SQ;
		if (t->kind == THING_BRIDGE && !t->hidden && x >= bx && y >= by && x < bx + 2 && y < by + 2) return i;
	}
	return -1;
}

/* A bridge piece's 2 x 2 block at (sx, sy) (WW.EXE 0x4248e4): every square free (water, or land
 * with nothing on it); the first piece half water along one edge, the later ones all water next to
 * a piece (within 2 squares). Returns 0, or 1 + the way the bridge runs: 1 north, 2 east, 3 south,
 * 4 west (into the water). */
static int bridgeBlock(const Sim *s, int sx, int sy)
{
	const World *w = s->world;
	int m = 0, b, x, y, i;
	if (sx < 0 || sy < 0 || sx + 1 >= w->gw || sy + 1 >= w->gh) return 0;
	for (b = 0; b < 4; b++) {
		int k;
		x = sx + (b & 1); y = sy + (b >> 1); k = y * w->gw + x;
		if (s->occ[k] || bridgeAt(w, x, y) >= 0 || pieceAt(w, x, y) >= 0) return 0;
		if (w->ground[k] & GROUND_WATER) m |= 1 << b;              /* bits: 0 top-left, 1 top-right, 2 bottom-left, 3 bottom-right */
		else if (w->blocked[k] || (w->ground[k] & (GROUND_FOREST | GROUND_CRYSTAL))) return 0;
	}
	if (m == 3) return 1;
	if (m == 12) return 3;
	if (m == 10) return 2;
	if (m == 5) return 4;
	if (m != 15) return 0;
	for (i = 0; i < w->nThing; i++) {                          /* all water: next to a piece, running on from it */
		const Thing *t = &w->thing[i];
		int bx = t->x / WORLD_SQ, by = t->y / WORLD_SQ;
		if (t->kind != THING_BRIDGE || t->hidden || abs(bx - sx) > 2 || abs(by - sy) > 2) continue;
		if (by - sy == 2 && bx == sx) return 1;
		if (by - sy == -2 && bx == sx) return 3;
		if (bx - sx == -2 && by == sy) return 2;
		if (bx - sx == 2 && by == sy) return 4;
	}
	return 0;
}

int simCanLay(const Sim *s, int kind, int sx, int sy, int worker)
{
	const World *w = s->world;
	int k, o;
	if (kind == PIECE_BRIDGE) return bridgeBlock(s, sx, sy) != 0;
	if (kind < 0 || kind >= PIECES || sx < 0 || sy < 0 || sx >= w->gw || sy >= w->gh) return 0;
	k = sy * w->gw + sx; o = s->occ[k];
	if (w->blocked[k] || (w->ground[k] & (GROUND_FOREST | GROUND_WATER | GROUND_CRYSTAL))) return 0;
	if (pieceAt(w, sx, sy) >= 0) return 0;
	if (kind == PIECE_SOLIDWALL && o && o - 1 != worker) return 0;
	for (o = 0; o < SIM_MAXSITES; o++) {
		const Site *t = &s->site[o]; const BuildingStats *tb = &s->bstats[t->type];
		if (t->state == SITE_WAITING && sx >= t->sx && sy >= t->sy && sx < t->sx + tb->w && sy < t->sy + tb->h) return 0;
	}
	return 1;
}

int simOrderLay(Sim *s, int owner, int wi, int kind, int sx, int sy)
{
	Unit *u;
	int g, race, dx, dy;
	if (wi < 0 || wi >= s->nUnit) return SIM_CANNOT;
	u = &s->unit[wi]; g = simWorkGroup(s, u); race = raceOf(u);
	if (u->owner != owner || u->state != UNIT_ALIVE || (g != 2 && g != 3) || race < 0) return SIM_CANNOT;
	if ((dx = simMayLay(s, wi, kind)) && dx != SIM_NEED_RESOURCES) return dx;
	if (!simCanLay(s, kind, sx, sy, wi)) return SIM_CANNOT;
	if (s->resources[owner] < simPiecePrice(s, kind, race)) return SIM_NEED_RESOURCES;
	if (kind == PIECE_BRIDGE) {                            /* runs into the water from the land side */
		static const int8_t bx[5] = { 0, 0, 1, 0, -1 }, by[5] = { 0, -1, 0, 1, 0 };
		int d = bridgeBlock(s, sx, sy), wx, wy;
		dx = bx[d]; dy = by[d];
		if (!bridgeStand(s, u, sx, sy, &wx, &wy)) return SIM_CANNOT;
		u->job = JOB_LAY; u->layKind = PIECE_BRIDGE; u->layLeft = LAY_MAX; u->layDx = (int8_t)dx; u->layDy = (int8_t)dy;
		u->layX = (int16_t)sx; u->layY = (int16_t)sy; u->layPendX = u->layPendY = -1; u->jobt = 0; u->tries = 0;
		u->target = 0; u->targetB = 0; u->site = 0; u->cast = 0; u->repairB = 0;
		moveOne(s, wi, wx, wy);
		return 0;
	}
	dx = sx - u->sx; dy = sy - u->sy;                      /* the line runs the way it walked: the main axis */
	if (dx == 0 && dy == 0) dy = 1;
	if ((dx < 0 ? -dx : dx) >= (dy < 0 ? -dy : dy)) { dx = dx < 0 ? -1 : 1; dy = 0; } else { dy = dy < 0 ? -1 : 1; dx = 0; }
	u->job = JOB_LAY; u->layKind = (uint8_t)kind; u->layLeft = kind == PIECE_MINE ? 1 : LAY_MAX; u->layDx = (int8_t)dx; u->layDy = (int8_t)dy;   /* a mine at a time (WW.EXE) */
	u->layX = (int16_t)sx; u->layY = (int16_t)sy; u->layPendX = u->layPendY = -1; u->jobt = 0; u->tries = 0;
	u->target = 0; u->targetB = 0; u->site = 0; u->cast = 0; u->repairB = 0;
	moveOne(s, wi, sx, sy);
	return 0;
}

/* Where a worker stands to lay the bridge block at (sx, sy): a square it can stand on within 2 of the
 * block (WW.EXE's reach), nearest the worker. */
static int bridgeStand(const Sim *s, const Unit *u, int sx, int sy, int *ox, int *oy)
{
	const World *w = s->world;
	int x, y, best = 1 << 30;
	for (y = sy - 2; y <= sy + 3; y++)
		for (x = sx - 2; x <= sx + 3; x++) {
			int d;
			if (x < 0 || y < 0 || x >= w->gw || y >= w->gh || (x >= sx && x <= sx + 1 && y >= sy && y <= sy + 1)) continue;
			if (!canStand(w, u, x, y) || (s->occ[y * w->gw + x] && &s->unit[s->occ[y * w->gw + x] - 1] != u)) continue;
			d = abs(x - u->sx) + abs(y - u->sy);
			if (d < best) { best = d; *ox = x; *oy = y; }
		}
	return best < (1 << 30);
}

/* A bridge piece: the block's water opens; frames 0-2 run north to south (end, middle, end),
 * 3-5 west to east (assumed: which end frame is which is not known). */
static void placeBridge(Sim *s, Unit *u, int x, int y, int first, int last)
{
	World *w = s->world;
	int vertical = u->layDy != 0, toLow = u->layDy < 0 || u->layDx < 0, frame, k, b;
	if (first && last) frame = 1;
	else if (first) frame = toLow ? 2 : 0;                 /* the land end */
	else if (last) frame = toLow ? 0 : 2;
	else frame = 1;
	k = worldAddThing(w, x, y, THING_BRIDGE, 0, u->owner, worldSet(w, 1, pieceSet[PIECE_BRIDGE]), (unsigned)(frame + (vertical ? 0 : 3)));
	if (k < 0) return;
	s->bhp[k] = BRIDGE_HP;
	for (b = 0; b < 4; b++) w->blocked[(y + (b >> 1)) * w->gw + x + (b & 1)] = 0;
	pathsStale();
}

static void place(Sim *s, Unit *u, int x, int y)
{
	World *w = s->world;
	if (u->layKind == PIECE_MINE) {                        /* armed; the worker who laid it gets the credit */
		int k = worldAddThing(w, x, y, THING_WALL, PIECE_MINE, u->owner, worldSet(w, 0, pieceSet[PIECE_MINE]), 0);
		if (k < 0) return;
		w->ground[y * w->gw + x] |= GROUND_MINE;
		s->itemAmt[k] = (uint16_t)(u - s->unit + 1);
		return;
	}
	int k = worldAddThing(w, x, y, THING_WALL, u->layKind, u->owner, worldSet(w, 0, pieceSet[u->layKind]), 0);
	if (k < 0) return;
	if (u->layKind == PIECE_SOLIDWALL || u->layKind == PIECE_OFFWALL) s->bhp[k] = WALL_HP;
	if (u->layKind == PIECE_SOLIDWALL) { w->blocked[y * w->gw + x] = 1; pathsStale(); }
	if (u->layKind == PIECE_OFFWALL) w->ground[y * w->gw + x] |= GROUND_OFFWALL;
	if (u->layKind == PIECE_ROCKROAD) w->ground[y * w->gw + x] |= GROUND_ROCKROAD;
	if (u->layKind == PIECE_PAVEDROAD) w->ground[y * w->gw + x] |= GROUND_PAVED;
	reshape(w, x, y);
}

/* ---- vehicles made by workers (WW.EXE: the check at 0x4508dc, the making at 0x436568) ---- */

static int countRankOf(const Sim *s, int owner, int group)
{
	int i, n = 0;
	for (i = 0; i < s->nUnit; i++)
		if (s->unit[i].owner == owner && s->unit[i].state == UNIT_ALIVE && !s->unit[i].recruit && s->stats[s->unit[i].type].group == group && raceOf(&s->unit[i]) >= 0) n++;
	return n;
}

int simVehicleCheck(const Sim *s, int wi, int kind)
{
	const Unit *u;
	int race, g, adv, owner, disc;
	if (wi < 0 || wi >= s->nUnit || kind < 0 || (kind > 2 && kind < 6) || kind > 7) return SIM_CANNOT;
	u = &s->unit[wi]; race = raceOf(u); g = simWorkGroup(s, u); owner = u->owner;
	if (race < 0 || (g != 2 && g != 3) || u->state != UNIT_ALIVE) return SIM_CANNOT;
	adv = g == 3; disc = (int)s->discovered[owner];
	if (kind >= 6) {                                              /* the drones: an advanced worker and the discovery (17 Tha'Roon, 15 others) */
		if (!adv) return SIM_NEED_BUILDER - 3;
		if (!(disc >> (race == 0 ? 17 : 15) & 1)) return SIM_NEED_RESEARCH - 4;
		if (s->resources[owner] < s->vehiclePrice[kind][race]) return SIM_NEED_RESOURCES;
		return 0;
	}
#define NEED_ADV() do { if (!adv) return SIM_NEED_BUILDER - 3; } while (0)
#define NEED_ROLE(r) do { if (!hasRole(s, owner, r)) return SIM_NEED_BUILDING - (r); } while (0)
#define NEED_BIT(b) do { if (!(disc >> (b) & 1)) return SIM_NEED_RESEARCH - 4; } while (0)
	switch (race * 3 + kind) {
	case 0: NEED_ROLE(4); break;                                   /* Tha'Roon truck: a Laboratory */
	case 1: NEED_ADV(); NEED_BIT(4); break;                        /* barge: Architect, Barge found */
	case 2: NEED_ADV(); NEED_BIT(5); NEED_ROLE(5); break;          /* cruiser: and a University */
	case 3: NEED_ROLE(4); break;                                   /* Obblinox truck: a Garage */
	case 4: NEED_ADV(); NEED_BIT(3); break;
	case 5: NEED_ADV(); NEED_BIT(4); NEED_ROLE(4); break;
	case 6: {                                                      /* Eaggra truck: two Scrubs a truck */
		int i, trucks = 0;
		for (i = 0; i < s->nUnit; i++) if ((s->unit[i].owner == owner || (!s->unit[i].owner && s->unit[i].madeBy == owner)) && (s->unit[i].state == UNIT_ALIVE || (s->unit[i].state == UNIT_WRECK && s->unit[i].madeBy == owner && !s->unit[i].hitBy)) && s->unit[i].type == SIM_VEHICLE) trucks++;   /* its own, and those it made that nobody is in yet or that are still being made */
		if (countRankOf(s, owner, 2) / 2 <= trucks) return SIM_NEED_UNIT - 1;   /* group 2: the Scrubs (it counted group 1, the leader, so no Eaggra could make a truck; the original offers one on Eaggra 1, seen) */
		break;
	}
	case 7: NEED_ADV(); NEED_ROLE(4); break;                       /* barge: Artisan, a Plant */
	case 8: NEED_ADV(); NEED_BIT(2); break;
	case 9: NEED_ADV(); break;                                     /* Shama'Li truck: a Designer */
	case 10: NEED_ADV(); NEED_BIT(4); NEED_ROLE(3); break;         /* barge: and an Outpost */
	case 11: NEED_ADV(); NEED_ROLE(3); NEED_BIT(5); break;
	}
#undef NEED_ADV
#undef NEED_ROLE
#undef NEED_BIT
	if (s->resources[owner] - promised(s, owner) < s->vehiclePrice[kind][race]) return SIM_NEED_RESOURCES;
	return 0;
}

int simCanPlaceVehicle(const Sim *s, int kind, int sx, int sy)
{
	const World *w = s->world;
	int dx, dy, water;
	if (sx < 0 || sy < 0 || sx >= w->gw || sy >= w->gh || s->occ[sy * w->gw + sx]) return 0;
	water = (w->ground[sy * w->gw + sx] & GROUND_WATER) != 0;
	if (kind == 0 || kind == 2) {                                  /* a Truck or Cruiser: two squares by two of free land, this one the top left (WW.EXE 0x43cae4 tests them, 0x43c0ac takes them) */
		for (dy = 0; dy < 2; dy++)
			for (dx = 0; dx < 2; dx++) {
				int x = sx + dx, y = sy + dy;
				if (x >= w->gw || y >= w->gh || s->occ[y * w->gw + x] || (w->ground[y * w->gw + x] & GROUND_WATER) || w->blocked[y * w->gw + x]) return 0;
			}
		return 1;
	}
	if (kind != 1) return !water && !w->blocked[sy * w->gw + sx];
	water = 0;                                                     /* a barge: two or three of its four squares water, so at the water's edge (0x43cae4, mode -5; the help) */
	for (dy = 0; dy < 2; dy++)
		for (dx = 0; dx < 2; dx++) {
			int x = sx + dx, y = sy + dy;
			if (x >= w->gw || y >= w->gh || s->occ[y * w->gw + x]) return 0;
			if (w->ground[y * w->gw + x] & GROUND_WATER) water++;
			else if (w->blocked[y * w->gw + x]) return 0;
		}
	return water == 2 || water == 3;
}

/* The worker goes to a free square it can stand on within two of the spot (WW.EXE makes it from
 * there), the nearest to it. */
static void walkToMake(Sim *s, Unit *u)
{
	const World *w = s->world;
	int dx, dy, bx = -1, by = -1; long bd = 0;
	for (dy = -2; dy <= 2; dy++)
		for (dx = -2; dx <= 2; dx++) {
			int x = u->vehX + dx, y = u->vehY + dy; long d;
			if ((dx == 0 && dy == 0) || (u->vehType != 1 && u->vehType < 6 && dx >= 0 && dx <= 1 && dy >= 0 && dy <= 1) || !canStand(w, u, x, y) || (s->occ[y * w->gw + x] && s->occ[y * w->gw + x] != (uint16_t)(u - s->unit + 1))) continue;
			d = (long)(x - u->sx) * (x - u->sx) + (long)(y - u->sy) * (y - u->sy);
			if (bx < 0 || d < bd) { bx = x; by = y; bd = d; }
		}
	if (bx < 0) { u->job = JOB_NONE; return; }
	if (bx != u->sx || by != u->sy) moveOne(s, (int)(u - s->unit), bx, by);
}

int simOrderVehicle(Sim *s, int owner, int wi, int kind, int sx, int sy)
{
	Unit *u; int r;
	if (wi < 0 || wi >= s->nUnit || s->unit[wi].owner != owner) return SIM_CANNOT;
	if ((r = simVehicleCheck(s, wi, kind))) return r;
	if (!simCanPlaceVehicle(s, kind, sx, sy)) return SIM_CANNOT;
	u = &s->unit[wi];
	if (kind >= 6) s->resources[owner] -= s->vehiclePrice[kind][raceOf(u)];   /* a drone: at the order (assumed); a vehicle: when it is laid down (WW.EXE 0x436568) */
	u->making = 0;
	u->job = JOB_VEHICLE; u->vehType = (uint8_t)kind; u->vehX = (int16_t)sx; u->vehY = (int16_t)sy; u->jobt = 0; u->tries = 0;
	u->target = 0; u->targetB = 0; u->site = 0; u->cast = 0; u->repairB = 0;
	walkToMake(s, u);
	return 0;
}

/* A vehicle (WW.EXE 0x436568): within two squares of the spot the maker pays and lays it down, a
 * wreck of nobody's with no life (seen: Eaggra 1, a Scrub's truck; 850 gone as the wreck
 * appeared). After its work the wreck is whole, with hardly any life (seen 11-13 s later, the
 * panel's bar a sliver), and the maker goes on mending it as a repair does (0x42edd0). The work
 * is half the vehicle's time entry in ticks (0x436846): 12 s a Truck, 9.6 a Barge, 16.8 a
 * Cruiser. Called away, the maker leaves
 * the wreck, which any worker's Repair makes whole.
 * A drone: a swing for every 2 hit points as for a building (assumed), then it is there. */
static void wholeVehicle(Sim *s, Unit *v)
{
	v->state = UNIT_ALIVE; v->hp = 2; v->facing = 0;
	setFrame(s, v);
}

static void makeVehicle(Sim *s, Unit *u)
{
	World *w = s->world;
	int kind = u->vehType, d, vi, type = SIM_VEHICLE + kind, price = s->vehiclePrice[kind][raceOf(u)];
	if (u->nx >= 0 || u->npath) return;
	if (kind < 6 && u->making) {                            /* at work on the wreck */
		Unit *v = &s->unit[u->making - 1];
		if (v->state != UNIT_WRECK || v->type != type) { u->job = JOB_NONE; u->making = 0; return; }   /* somebody else made it whole */
		if (!u->swing && u->jobt % (WORK_SWING + 1) == 0) { u->swing = 1; u->walked = 0; event(s, SIM_EV_WORK, (int)(u - s->unit), u->x, u->y); }
		if (++u->jobt < (s->vehicleWork[kind] ? s->vehicleWork[kind] : 12 * SIM_HZ)) return;
		wholeVehicle(s, v);
		u->job = JOB_REPAIR; u->repairB = 0; u->takeT = u->making; u->making = 0; u->jobt = 0; u->tries = 0;
		return;
	}
	d = abs(u->vehX - u->sx) > abs(u->vehY - u->sy) ? abs(u->vehX - u->sx) : abs(u->vehY - u->sy);
	if (d > 2) { if (++u->tries > 3) { u->job = JOB_NONE; if (kind >= 6) s->resources[u->owner] += price; } else walkToMake(s, u); return; }
	if (d) u->facing = (uint8_t)facingOf(u->vehX - u->sx, u->vehY - u->sy);
	if (kind < 6) {
		Unit *v;
		if (s->resources[u->owner] < price || !simCanPlaceVehicle(s, kind, u->vehX, u->vehY) || (vi = addUnit(s, type, 0, u->vehX, u->vehY)) < 0) { u->job = JOB_NONE; return; }
		s->resources[u->owner] -= price;
		v = &s->unit[vi];
		v->swims = kind == 1; v->amphib = kind == 2; v->facing = 0; v->hp = 0; v->state = UNIT_WRECK; v->madeBy = u->owner;
		v->animates = w->thing[v->thing].set && w->thing[v->thing].set->count >= 21;
		setFrame(s, v);
		s->vehiclesMade[u->owner]++;
		u->making = (uint16_t)(vi + 1); u->jobt = 0;
		return;
	}
	if (!u->swing && u->jobt % (WORK_SWING + 1) == 0) { u->swing = 1; u->walked = 0; event(s, SIM_EV_WORK, (int)(u - s->unit), u->x, u->y); }
	if (++u->jobt < (s->stats[type].hp / 2) * (WORK_SWING + 1)) return;
	u->job = JOB_NONE;
	if (!simCanPlaceVehicle(s, kind, u->vehX, u->vehY) || (vi = addUnit(s, type, u->owner, u->vehX, u->vehY)) < 0) {
		s->resources[u->owner] += price;                      /* the spot was taken: paid back (ours) */
		return;
	}
	w->thing[s->unit[vi].thing].frame = 0;
}

/* A bridge going up: within 2 squares of the block, the work (three times a wall's: WW.EXE's time
 * entries 5 and 3), then the piece; the worker steps onto it and goes on with the next while the
 * water goes on (WW.EXE). */
static void layBridge(Sim *s, Unit *u)
{
	int wi = (int)(u - s->unit), race = raceOf(u), price = simPiecePrice(s, PIECE_BRIDGE, race), wx, wy, nx, ny, go, first;
	if (u->sx < u->layX - 2 || u->sy < u->layY - 2 || u->sx > u->layX + 3 || u->sy > u->layY + 3) {   /* not there yet */
		if (++u->tries > 3 || !bridgeStand(s, u, u->layX, u->layY, &wx, &wy)) { u->layLeft = 0; return; }
		moveOne(s, wi, wx, wy);
		return;
	}
	if (!bridgeBlock(s, u->layX, u->layY) || s->resources[u->owner] < price) { u->layLeft = 0; return; }
	if (++u->jobt < 3 * LAY_STEPS) return;
	u->jobt = 0; u->tries = 0;
	s->resources[u->owner] -= price;
	first = u->layLeft == LAY_MAX;
	u->layLeft--;
	nx = u->layX + 2 * u->layDx; ny = u->layY + 2 * u->layDy;
	go = u->layLeft > 0;
	if (go) {                                              /* the next must be all water */
		const World *w = s->world; int b;
		for (b = 0; b < 4 && go; b++) {
			int x = nx + (b & 1), y = ny + (b >> 1);
			go = x >= 0 && y >= 0 && x < w->gw && y < w->gh && (w->ground[y * w->gw + x] & GROUND_WATER) && !s->occ[y * w->gw + x] && bridgeAt(w, x, y) < 0;
		}
	}
	placeBridge(s, u, u->layX, u->layY, first, !go);
	if (!go) { u->layLeft = 0; return; }
	wx = u->layX + (u->layDx > 0 ? 1 : 0); wy = u->layY + (u->layDy > 0 ? 1 : 0);   /* onto the piece, at its far side */
	if (u->layDx == 0) wx = u->layX;
	if (u->layDy == 0) wy = u->layY;
	u->layX = (int16_t)nx; u->layY = (int16_t)ny;
	moveOne(s, wi, wx, wy);
}

/* A land mine goes off (WW.EXE 0x426dc8): every unit in the 5 x 5 round it takes 30, the one on it 40
 * more, each less its armour (at least 1), credited to the worker who laid it; it stays, spent. */
static void explode(Sim *s, int k, Unit *on)
{
	World *w = s->world;
	Thing *t = &w->thing[k];
	int x = t->x / WORLD_SQ, y = t->y / WORLD_SQ, i;
	Unit *by = s->itemAmt[k] ? &s->unit[s->itemAmt[k] - 1] : NULL;
	w->ground[y * w->gw + x] &= (uint8_t)~GROUND_MINE;
	t->frame = 1;
	event(s, SIM_EV_MINE, 0, ((x * WORLD_SQ) << 8) + CENTRE, ((y * WORLD_SQ) << 8) + CENTRE);
	for (i = 0; i < s->nUnit; i++) {
		Unit *v = &s->unit[i];
		int dmg;
		if (v->state != UNIT_ALIVE || abs(v->sx - x) > 2 || abs(v->sy - y) > 2) continue;
		dmg = 30 + (v == on ? 40 : 0) - (simIsVehicle(v->type) ? 0 : s->stats[v->type].armour);
		hurt(s, by, v, dmg < 1 ? 1 : dmg);
	}
}

/* A unit stepped onto (x, y): an armed mine of another owner there goes off (a mine of nobody's for
 * anyone). */
static void mineCheck(Sim *s, Unit *u)
{
	World *w = s->world;
	int i;
	if (!(w->ground[u->sy * w->gw + u->sx] & GROUND_MINE)) return;
	if (rules2 && u->under) return;                         /* under the ground nothing on it touches the Burrower (0x432a70) */
	if (rules2) {                                          /* War Wind II (0x432a70): a Trip Mine of another owner */
		for (i = 0; i < w->nThing; i++) {
			const Thing *t = &w->thing[i];
			if (t->kind != THING_WALL || t->type != WW2_TRIP || t->x / WORLD_SQ != u->sx || t->y / WORLD_SQ != u->sy) continue;
			if (t->owner != u->owner) explode2(s, i);
			return;
		}
		return;
	}
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		if (t->kind == THING_WALL && t->type == PIECE_MINE && !t->frame && t->x / WORLD_SQ == u->sx && t->y / WORLD_SQ == u->sy) {
			if (t->owner && t->owner == u->owner) return;
			explode(s, i, u);
			return;
		}
	}
}

static void lay(Sim *s, Unit *u)
{
	int wi = (int)(u - s->unit), race = raceOf(u), price;
	if (u->layPendX >= 0 && !(u->sx == u->layPendX && u->sy == u->layPendY) && !(u->nx == u->layPendX && u->ny == u->layPendY)
	    && s->occ[u->layPendY * s->world->gw + u->layPendX] == 0) {
		place(s, u, u->layPendX, u->layPendY);              /* the worker is off it: the wall goes up */
		u->layPendX = u->layPendY = -1;
	}
	if (!u->layLeft) { if (u->layPendX < 0) u->job = JOB_NONE; return; }
	if (u->nx >= 0 || u->npath) return;                      /* still walking */
	if (u->layKind == PIECE_BRIDGE) { layBridge(s, u); return; }
	if (u->sx != u->layX || u->sy != u->layY) {              /* got stuck short of the square */
		if (++u->tries > 3) { u->layLeft = 0; return; }
		moveOne(s, wi, u->layX, u->layY);
		return;
	}
	price = simPiecePrice(s, u->layKind, race);
	if (!simCanLay(s, u->layKind, u->layX, u->layY, wi) || s->resources[u->owner] < price) { u->layLeft = 0; return; }
	if (++u->jobt < LAY_STEPS) return;
	u->jobt = 0; u->tries = 0;
	s->resources[u->owner] -= price;
	u->layLeft--;
	{
		int nx = u->layX + u->layDx, ny = u->layY + u->layDy, go = u->layLeft && simCanLay(s, u->layKind, nx, ny, wi);
		if (u->layKind == PIECE_SOLIDWALL) {                 /* steps on, or aside, then the piece goes up behind it */
			u->layPendX = u->layX; u->layPendY = u->layY;
			if (go && !s->world->blocked[ny * s->world->gw + nx] && !s->occ[ny * s->world->gw + nx]) moveOne(s, wi, nx, ny);
			else { u->layLeft = 0; walkOutOf(s, u, u->layX, u->layY, u->layX + 1, u->layY + 1); }
		} else {
			place(s, u, u->layX, u->layY);
			if (go) moveOne(s, wi, nx, ny); else u->layLeft = 0;
		}
		u->layX = (int16_t)nx; u->layY = (int16_t)ny;
	}
}

/* ---- repair ---- */


int simRuin(const Sim *s, int k)
{
	const Thing *t = &s->world->thing[k];
	return t->kind == THING_BUILDING && t->type < RACE_BUILDINGS && !s->bhp[k];
}

int simOrderRepair(Sim *s, int owner, int wi, int k)
{
	Unit *u = &s->unit[wi];
	const Thing *t;
	int g = simWorkGroup(s, u);
	if (wi < 0 || wi >= s->nUnit || k < 0 || k >= s->world->nThing) return SIM_CANNOT;
	t = &s->world->thing[k];
	if (u->owner != owner || u->state != UNIT_ALIVE || (g != 2 && g != 3) || raceOf(u) < 0) return SIM_CANNOT;
	if (t->kind != THING_BUILDING || t->type >= RACE_BUILDINGS || simSiteAt(s, owner, t->x / WORLD_SQ, t->y / WORLD_SQ) >= 0) return SIM_CANNOT;
	if (!simRuin(s, k) && (t->owner != owner || s->bhp[k] >= s->bstats[t->type].hp)) return SIM_CANNOT;
	u->job = JOB_REPAIR; u->repairB = (uint16_t)(k + 1); u->jobt = 0; u->tries = 0;
	u->target = 0; u->targetB = 0; u->site = 0; u->cast = 0; u->tgx = u->tgy = -1; u->repath = 0;
	return 0;
}

int simOrderRepairVehicle(Sim *s, int owner, int wi, int vi)
{
	Unit *u, *v; int g;
	if (rules2 || wi < 0 || wi >= s->nUnit || vi < 0 || vi >= s->nUnit) return SIM_CANNOT;
	u = &s->unit[wi]; v = &s->unit[vi]; g = simWorkGroup(s, u);
	if (u->owner != owner || u->state != UNIT_ALIVE || (g != 2 && g != 3) || raceOf(u) < 0 || !wrecks(v)) return SIM_CANNOT;
	if (v->state != UNIT_WRECK && (v->state != UNIT_ALIVE || (v->owner && v->owner != owner) || v->hp >= s->stats[v->type].hp)) return SIM_CANNOT;
	u->job = JOB_REPAIR; u->repairB = 0; u->takeT = (uint16_t)(vi + 1); u->jobt = 0; u->tries = 0; u->making = 0;
	u->target = 0; u->targetB = 0; u->site = 0; u->cast = 0; u->tgx = u->tgy = -1; u->repath = 0;
	return 0;
}

/* A vehicle mended (WW.EXE 0x42edd0, 0x43f964): next to it, a stroke adds to its life, the first
 * on a wreck making it whole (state 2), until it is full. A stroke is 2 points for the race's
 * repair price, as on a building (0x42eeb0, 0x42f0fd), and the next comes after the swing and
 * max(1, time / 2 / hit points) ticks (0x42e9c8): 4 a Truck, 2 a Barge, 8 a Cruiser, 5 a Ferry. */
static void repairVehicle(Sim *s, Unit *u)
{
	Unit *v = &s->unit[u->takeT - 1];
	int race = raceOf(u), full = s->stats[v->type].hp, r = v->swims && !u->swims ? 2 : 1;
	if (!wrecks(v) || (v->state != UNIT_WRECK && (v->state != UNIT_ALIVE || (v->owner && v->owner != u->owner) || v->hp >= full))) { u->job = JOB_NONE; u->takeT = 0; return; }
	if (u->nx >= 0) return;
	if (gapTo(v, u->sx, u->sy) > r) {                        /* walk up to it */
		if (u->npath) return;
		if (++u->tries > 5) { u->job = JOB_NONE; u->takeT = 0; return; }
		walkToVehicle(s, u, v);
		return;
	}
	u->npath = 0;
	faceTo(u, v->sx - u->sx, v->sy - u->sy);
	if (!u->swing && u->jobt == 0) { u->swing = 1; u->walked = 0; event(s, SIM_EV_WORK, (int)(u - s->unit), u->x, u->y); }
	{ int k = v->type - SIM_VEHICLE, st = k >= 0 && k < 8 && s->vehicleStroke[k] ? s->vehicleStroke[k] : WORK_SWING + 1;
	  if (++u->jobt < st) return; }
	u->jobt = 0;
	if (s->resources[u->owner] < repairPrice[race]) { u->job = JOB_NONE; u->takeT = 0; return; }
	s->resources[u->owner] -= repairPrice[race];
	if (v->state == UNIT_WRECK) wholeVehicle(s, v);
	else v->hp = (uint16_t)(v->hp + 2 < full ? v->hp + 2 : full);
	if (v->hp >= full) { u->job = JOB_NONE; u->takeT = 0; }
}

static void repair(Sim *s, Unit *u)
{
	World *w = s->world;
	int k = u->repairB - 1, race = raceOf(u), cx, cy, d;
	Thing *t;
	const BuildingStats *b;
	uint32_t every;
	if (k < 0) { if (u->takeT) repairVehicle(s, u); else u->job = JOB_NONE; return; }
	t = &w->thing[k];
	if (t->kind != THING_BUILDING || (t->owner != u->owner && !simRuin(s, k))) { u->job = JOB_NONE; return; }
	if (u->nx >= 0) return;
	d = buildingDist(s, u, k, &cx, &cy);
	if (d > 1) {                                            /* walk up to it */
		if (u->npath && u->tgx == cx && u->tgy == cy) return;
		if (u->npath) return;
		if (++u->tries > 5) { u->job = JOB_NONE; return; }
		findPath(s, u, u->sx, u->sy, cx, cy, 1);
		u->tgx = (int16_t)cx; u->tgy = (int16_t)cy;
		return;
	}
	u->npath = 0;
	faceTo(u, cx - u->sx, cy - u->sy);
	if (simRuin(s, k)) {                                    /* takes the ruin over, for its own race */
		int type = race * 6 + t->type % 6;
		t->owner = u->owner; t->type = (uint8_t)type;
		t->set = worldSet(w, 0, s->bstats[type].sprite);
	}
	b = &s->bstats[t->type];
	every = b->step ? b->step : 1;
	if (++u->jobt < every) return;
	u->jobt = 0;
	if (s->resources[u->owner] < repairPrice[race]) { u->job = JOB_NONE; return; }
	s->resources[u->owner] -= repairPrice[race];
	s->bhp[k] = (uint16_t)(s->bhp[k] + 2 < b->hp ? s->bhp[k] + 2 : b->hp);
	if (s->bhp[k] >= b->hp) u->job = JOB_NONE;
}

/* Who may build what (dependency chart and help, docs/rules.md; the game's messages "This can
 * only be constructed by a ..." confirm the builder is meant): builder rank, buildings needed (a
 * bit per role), a unit rank in play, research needed (role). */
typedef struct { uint8_t builder, roles, rank, research; } BuildRule;
static const BuildRule buildRules[4][6] = {
	{ { 2, 0, 0, NONE }, { 2, 0, 0, NONE }, { 2, 0, 0, NONE },          /* Citadel, Grande Parlour, Manor: a Servant */
	  { 3, 1 << 0, 0, NONE }, { 2, 1 << 1, 0, NONE }, { 3, 1 << 0, 0, NONE } },   /* Academy: Architect, Citadel; Laboratory: Grande Parlour; University: Architect, Citadel */
	{ { 2, 0, 0, NONE }, { 2, 0, 0, NONE }, { 2, 0, 0, NONE },          /* Stronghold, Mead Hall, Dormitory: a Worker */
	  { 2, 1 << 0 | 1 << 1, 0, NONE }, { 2, 1 << 1, 0, NONE }, { 3, 1 << 0, 0, 0 } },  /* Military Base: Mead Hall, Stronghold; Garage: Mead Hall; Cathedral: Engineer, Stronghold, discovery 0 ("Arcanery", at the Garage) */
	{ { 2, 0, 0, NONE }, { 2, 0, 0, NONE }, { 2, 0, 0, NONE },          /* Plantation, Watering Hole, Greenhouse: a Scrub */
	  { 3, 0, 0, NONE }, { 2, 0, 0, NONE }, { 3, 1 << 0, 0, NONE } },   /* Garrison: Artisan; Plant: Scrub; Conservatory: Artisan, Plantation */
	{ { 2, 0, 0, NONE }, { 2, 0, 0, NONE }, { 2, 0, 0, NONE },          /* Sanctuary, Hostel, Shelter: an Initiate */
	  { 2, 0, 9, NONE }, { 2, 1 << 0 | 1 << 1 | 1 << 5, 0, NONE }, { 2, 0, 0, NONE } },  /* Outpost: a Shaman (and an Initiate); Guild House: Sanctuary, Hostel, Temple; Temple */
};

/* The campaign's restrictions, as WW.EXE has them (by race and mission index, missions 1-7 = 0-6):
 * buildings by role (1 Inn, 3 War college, 4 Tech, 5 Arcanery; Tha'Roon 6 none at all) and two
 * unit types that may not be trained (Tha'Roon 2: the Architect; Obblinox 3: type 31). */
int simForbiddenRole(const Sim *s, int race, int role)
{
	int m = s->mission;
	if (m < 0) return 0;
	switch (race) {
	case 0: return (role == 5 && m < 3) || m == 5;
	case 1: return (role == 4 && m == 0) || (role == 5 && m < 3);
	case 2: return (role == 5 && (m == 0 || m == 2)) || ((role == 1 || role == 3) && m == 0);
	case 3: return (role == 3 || role == 4) && m == 0;
	}
	return 0;
}

int simForbiddenUnit(const Sim *s, int race, int type)
{
	return s->mission >= 0 && ((race == 0 && type == 14 && s->mission == 1) || (race == 1 && type == 31 && s->mission == 2));
}

/* War Wind II (0x490fc0): a building of the builder's own side; its Build skill (and for three
 * dishes and the antenna the Construct skill) at the level asked; the player's standing buildings
 * it needs, some as one of two. The greater buildings (2, 6, 8, 12, 16, 18, 23, 33) are what
 * another is made into and nobody builds them. Not kept: an item that adds to the skills, the
 * supplies some ask for, research. */
#define N -1
static const struct { int8_t build, construct, need[3][2]; } rule2[40] = {
	{ 1, 0, { { N, N }, { N, N }, { N, N } } }, { 1, 0, { { N, N }, { N, N }, { N, N } } }, { 0, 0, { { 5, 6 }, { 7, 8 }, { N, N } } },
	{ 2, 3, { { 2, N }, { N, N }, { N, N } } }, { 1, 0, { { N, N }, { N, N }, { N, N } } }, { 1, 0, { { 4, N }, { 0, N }, { 1, 2 } } },
	{ 0, 0, { { 2, N }, { N, N }, { N, N } } }, { 1, 0, { { 4, N }, { 0, N }, { 1, 2 } } }, { 0, 0, { { 2, N }, { N, N }, { N, N } } },
	{ 2, 0, { { N, N }, { N, N }, { N, N } } },
	{ 1, 0, { { N, N }, { N, N }, { N, N } } }, { 1, 0, { { N, N }, { N, N }, { N, N } } }, { 0, 0, { { 15, 16 }, { 17, 18 }, { N, N } } },
	{ 2, 2, { { 12, N }, { N, N }, { N, N } } }, { 1, 0, { { N, N }, { N, N }, { N, N } } }, { 1, 0, { { 11, 12 }, { 10, N }, { 14, N } } },
	{ 0, 0, { { 12, N }, { N, N }, { N, N } } }, { 1, 0, { { 11, 12 }, { 10, N }, { 14, N } } }, { 0, 0, { { 12, N }, { N, N }, { N, N } } },
	{ 2, 0, { { N, N }, { N, N }, { N, N } } }, { 1, 0, { { 11, 12 }, { N, N }, { N, N } } },
	{ 1, 0, { { N, N }, { N, N }, { N, N } } }, { 1, 0, { { N, N }, { N, N }, { N, N } } }, { 0, 0, { { 29, N }, { 27, N }, { N, N } } },
	{ 2, 1, { { 23, N }, { N, N }, { N, N } } }, { 1, 0, { { N, N }, { N, N }, { N, N } } }, { 2, 0, { { 23, N }, { N, N }, { N, N } } },
	{ 1, 0, { { 21, N }, { 22, 23 }, { 25, N } } }, { 2, 0, { { 23, N }, { N, N }, { N, N } } }, { 1, 0, { { 21, N }, { 22, 23 }, { 25, N } } },
	{ 2, 0, { { N, N }, { N, N }, { N, N } } },
	{ 1, 0, { { N, N }, { N, N }, { N, N } } }, { 1, 0, { { N, N }, { N, N }, { N, N } } }, { 0, 0, { { 37, N }, { 38, N }, { N, N } } },
	{ 2, 1, { { 33, N }, { N, N }, { N, N } } }, { 1, 0, { { N, N }, { N, N }, { N, N } } }, { 2, 0, { { 33, N }, { N, N }, { N, N } } },
	{ 1, 0, { { 31, N }, { 32, 33 }, { 35, N } } }, { 1, 0, { { 31, N }, { 32, 33 }, { 35, N } } }, { 2, 0, { { 33, N }, { N, N }, { N, N } } },
};
#undef N

static int mayBuild2(const Sim *s, const Unit *u, int type)
{
	int k, side = simBuildingSide2(type);
	if (!side || side != simSide2(u->type) || !rule2[type].build) return -1;
	if (simPerson(s, u->owner) && simBuildingForbidden2(s, type)) return -1;   /* not in the person's list on this map */
	if (simSkill2(s, u, 2) < rule2[type].build) return SIM_NEED_BUILDER - rule2[type].build;
	if (simSkill2(s, u, 3) < rule2[type].construct) return SIM_NEED_BUILDER - 4 - rule2[type].construct;
	for (k = 0; k < 3; k++) {
		int a = rule2[type].need[k][0], b = rule2[type].need[k][1];
		if (a >= 0 && !owns2(s, u->owner, a, b >= 0 ? b : a)) return SIM_NEED_BUILDING - a;
	}
	if (s->resources[u->owner] < s->bstats[type].price) return SIM_NEED_RESOURCES;
	if (s->butanium[u->owner] < s->bstats[type].butanium) return SIM_NEED_BUTANIUM;   /* 0x490fc0: asked for, not taken (0x42ef70 pays resources alone) */
	if (s->food ? s->supplies[u->owner] < s->bstats[type].supplies
	            : s->bstats[type].supplies && simSuppliesUsed2(s, u->owner) == simSuppliesMade2(s, u->owner)) return SIM_NEED_SUPPLIES;   /* counted simply: only when used is exactly what is made, as the game has it */
	return 0;
}

/* The greater building (order 0x78, 0x493dc0, 0x493f90): the footprint it will have, two squares
 * further left for the Greater Temple and the Arcanery (8, 16), free but for the building itself. */
static int greaterRoom2(const Sim *s, int thing, int to)
{
	const World *w = s->world; const Thing *t = &w->thing[thing];
	const BuildingStats *o = &s->bstats[t->type], *b = &s->bstats[to];
	int x0 = t->x / WORLD_SQ, y0 = t->y / WORLD_SQ, nx = x0 - (to == 8 || to == 16 ? 2 : 0), x, y;
	if (nx < 0 || nx + b->w > w->gw || y0 + b->h > w->gh) return 0;
	for (y = y0; y < y0 + b->h; y++)
		for (x = nx; x < nx + b->w; x++) {
			int k = y * w->gw + x;
			if (x >= x0 && x < x0 + o->w && y < y0 + o->h) continue;
			if (w->blocked[k] || s->occ[k] || (w->ground[k] & (GROUND_FOREST | GROUND_WATER))) return 0;
		}
	for (x = 0; x < s->nUnit; x++) {                        /* nor anyone on its way onto one of them (ours: the sweep found a worker walled in) */
		const Unit *v = &s->unit[x];
		if (v->state != UNIT_ALIVE || v->nx < 0) continue;
		if (v->nx >= nx && v->nx < nx + b->w && v->ny >= y0 && v->ny < y0 + b->h && !(v->nx >= x0 && v->nx < x0 + o->w && v->ny < y0 + o->h)) return 0;
	}
	return 1;
}

int simMayGreater2(const Sim *s, int owner, int thing)
{
	const Thing *t; int to, k;
	if (!rules2 || thing < 0 || thing >= s->world->nThing) return -1;
	t = &s->world->thing[thing];
	if (t->owner != owner || !standing2(s, thing) || !(to = s->bstats[t->type].greater) || to >= 40) return -1;
	if (simPerson(s, owner) && (simBuildingForbidden2(s, t->type) || simBuildingForbidden2(s, to))) return -1;   /* the map forbids one of the two */
	for (k = 0; k < 3; k++) {
		int a = rule2[to].need[k][0], b = rule2[to].need[k][1];
		if (a >= 0 && !owns2(s, owner, a, b >= 0 ? b : a)) return SIM_NEED_BUILDING - a;
	}
	if (!greaterRoom2(s, thing, to)) return SIM_CANNOT;
	if (s->resources[owner] < s->bstats[to].price || s->resources[owner] < 5000) return SIM_NEED_RESOURCES;
	return 0;
}

int simOrderGreater2(Sim *s, int owner, int thing)
{
	World *w = s->world; Thing *t; const BuildingStats *b; const D3gr *set, *old;
	int r, to, i, x, y, ox, oy;
	if ((r = simMayGreater2(s, owner, thing)) != 0) return r;
	t = &w->thing[thing]; to = s->bstats[t->type].greater; b = &s->bstats[to];
	if (!(set = worldSet(w, 0, (unsigned)(w->buildingArt + to)))) return -1;
	s->resources[owner] -= 5000;
	s->bhp[thing] = (uint16_t)((long)b->hp * s->bhp[thing] / s->bstats[t->type].hp);   /* as hurt as it was */
	if (!s->bhp[thing]) s->bhp[thing] = 1;
	ox = t->x; oy = t->y; old = t->set;
	if (to == 8 || to == 16) t->x -= 2 * WORLD_SQ;
	t->type = (uint8_t)to; t->set = set;
	for (i = 0; i < w->nThing; i++) {                       /* its roof goes with it */
		Thing *f = &w->thing[i];
		if (f->kind == THING_FEATURE && f->type == WORLD_WW2_ROOF && f->x == ox && f->y == oy && f->set == old) {
			f->x = t->x; f->set = set;
			if (set->count <= 4 || !set->frame[4].pixels) f->hidden = 1;
		}
	}
	for (y = t->y / WORLD_SQ; y < t->y / WORLD_SQ + b->h; y++)
		for (x = t->x / WORLD_SQ; x < t->x / WORLD_SQ + b->w; x++) w->blocked[y * w->gw + x] = 1;
	pathsStale();
	event(s, SIM_EV_DONE, owner, (t->x + b->w * WORLD_SQ / 2) << 8, (t->y + b->h * WORLD_SQ / 2) << 8);
	return 0;
}

int simMayBuild(const Sim *s, int bi, int type)
{
	const Unit *u = &s->unit[bi];
	const BuildRule *r;
	int race = !rules2 && u->type == 57 ? 2 : raceOf(u), role;   /* the hero of type 57 is asked as an Eaggra Artisan (WW.EXE 0x44d714) */
	if (rules2) return mayBuild2(s, u, type);
	if (type < 0 || type >= RACE_BUILDINGS || race < 0) return -1;
	role = type % 6;
	if (simForbiddenRole(s, type / 6, role)) return SIM_FORBIDDEN;
	r = &buildRules[type / 6][role];
	{	/* WW.EXE 0x44aacc: what a worker builds its advanced worker builds too; the Primemaker (32) is asked
		 * as itself and so builds what needs no Artisan; the hero of type 57 is asked as an Artisan (0x44d714) */
		int b = u->type == 57 ? 3 : u->type == 32 ? 2 : simRank(u->type);
		if (b != r->builder && !(r->builder == 2 && b == 3)) return SIM_NEED_BUILDER - r->builder;
	}
	for (role = 0; role < 6; role++)
		if ((r->roles >> role & 1) && !hasRole(s, u->owner, role)) return SIM_NEED_BUILDING - role;
	if (r->rank && !countRank(s, u->owner, race, r->rank)) return SIM_NEED_UNIT - r->rank;
	if (r->research != NONE && !(s->discovered[u->owner] >> r->research & 1)) return SIM_NEED_RESEARCH - 4;   /* all such: the technical facility */
	if (s->resources[u->owner] - promised(s, u->owner) < s->bstats[type].price) return SIM_NEED_RESOURCES;
	return 0;
}

/* A unit of the human player standing on any square of x0..x1, y0..y1. */
static int humanNear(const Sim *s, int x0, int y0, int x1, int y1)
{
	int i;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *v = &s->unit[i];
		if (v->owner == s->human && v->state == UNIT_ALIVE && v->sx >= x0 && v->sx <= x1 && v->sy >= y0 && v->sy <= y1) return 1;
	}
	return 0;
}

/* Sides 9-12 won over (WW.EXE 0x429248, each frame): a unit or vehicle of side 9 or 10, leaders
 * aside, with one of the human's units on a square around it, and a building of sides 9-12 with
 * one on a square around its footprint, become the human's (its message 0x6c). Frees the slaves of
 * Eaggra 4 and brings over free heroes, neutral vehicles and buildings. */
static void winOver(Sim *s)
{
	World *w = s->world;
	int i;
	if (s->human < 1 || s->human > 8) return;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if ((u->owner != 9 && u->owner != 10) || u->state != UNIT_ALIVE || (!simIsVehicle(u->type) && s->stats[u->type].group == 1)) continue;
		if (!humanNear(s, u->sx - 1, u->sy - 1, u->sx + 1, u->sy + 1)) continue;
		u->owner = (uint8_t)s->human; w->thing[u->thing].owner = (uint8_t)s->human;
		u->target = 0; u->targetB = 0; u->npath = 0; u->job = JOB_NONE;
		event(s, SIM_EV_JOIN, i, u->x, u->y);
	}
	for (i = 0; i < w->nThing; i++) {
		Thing *t = &w->thing[i];
		int x, y;
		if (t->kind != THING_BUILDING || t->owner < 9 || t->owner > 12 || t->type >= SIM_BUILDING_TYPES) continue;
		x = t->x / WORLD_SQ; y = t->y / WORLD_SQ;
		if (humanNear(s, x - 1, y - 1, x + s->bstats[t->type].w, y + s->bstats[t->type].h)) t->owner = (uint8_t)s->human;
	}
}

/* War Wind II, rescued (0x40c9f0, each step): a unit or vehicle of player 10 with one of the
 * human's on a square next to it (one further right and down for a unit of 2 x 2), and a building
 * of player 10 with one in the box from the square before its corner to two past its far edges,
 * becomes the human's. */
static void rescue2(Sim *s)
{
	World *w = s->world;
	int i;
	if (s->human < 1 || s->human > 8) return;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		int far = 1;                                      /* 2 for a unit of 2 x 2 squares, which the engine keeps on one */
		if (u->owner != 10 || u->state != UNIT_ALIVE) continue;
		if (!humanNear(s, u->sx - 1, u->sy - 1, u->sx + far, u->sy + far)) continue;
		u->owner = (uint8_t)s->human; w->thing[u->thing].owner = (uint8_t)s->human;
		u->target = 0; u->targetB = 0; u->npath = 0; u->job = JOB_NONE;
		event(s, SIM_EV_JOIN, i, u->x, u->y);
	}
	EACH_BUILDING(w, i) {
		Thing *t = &w->thing[i];
		int x, y;
		if (t->owner != 10 || t->type >= SIM_BUILDING_TYPES) continue;
		x = t->x / WORLD_SQ; y = t->y / WORLD_SQ;
		if (humanNear(s, x - 1, y - 1, x + s->bstats[t->type].w + 2, y + s->bstats[t->type].h + 2)) t->owner = (uint8_t)s->human;
	}
}

/* War Wind II, map 23 (0x46ccd0, 0x46cc40): once players 2 and 3 have nobody left, the human's
 * Obblinox (types 35, 36, 39 and 40: 0x44e7d0) go over to player 2, aggressive, and the second
 * part begins; only then is the goal tested. Not there: the other way into it, ordering one of
 * the human's units to attack an Obblinox of its own. */
static void turn23(Sim *s)
{
	int i;
	if (s->human < 1 || s->human > 8 || s->tick % 16) return;
	for (i = 0; i < s->nUnit; i++) if ((s->unit[i].owner == 2 || s->unit[i].owner == 3) && simAlive(&s->unit[i])) return;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (u->owner != s->human || !simAlive(u) || (u->type != 35 && u->type != 36 && u->type != 39 && u->type != 40)) continue;
		u->owner = 2; s->world->thing[u->thing].owner = 2;
		u->stance = STANCE2_AGGRESSIVE; u->autoT = 0; u->selected = 0;
		u->target = 0; u->targetB = 0; u->npath = 0; u->job = JOB_NONE;
	}
	s->phase2 = 1;
}

/* ---- War Wind II: what single maps tell a player's units to do (WARWIND2.EXE 0x422a80 the
 * set-up, 0x4063d0 the 47 instructions a unit can be under, of which 0x405cf0 is the route and
 * 0x402bf0 the wandering; docs/formats.md, "What the code does for single maps") ----
 * Maps 24 and 28: every unit and vehicle of player 2 is made aggressive and sent along a route
 * of squares (Sim.route2; map 28's is the first, map 24's the second). One that has in its
 * sight somebody it would take on, and that is a unit or vehicle of the person's, gives the
 * route up for good and fights (not a type without an attack). Map 24's set out at once, map
 * 28's when 3000 of the game's steps have gone by. At each square the next is taken; past the
 * last the unit is taken off the map with all aboard, and on map 24 the mission is then lost
 * (map 28: victory.c, when the vehicle the goal names has left).
 * Ours: the game wants a unit on the very square before it gives the next; here one that has
 * come as near as it can get counts, since only one unit stands on a square. */
static void leave2(Sim *s, Unit *u)                       /* 0x427040 */
{
	int j, k;
	for (j = 0; j < SIM_CARGO; j++)
		if (u->cargo[j]) {
			Unit *p = &s->unit[u->cargo[j] - 1];
			for (k = 0; k < SIM_SLOTS; k++) if (p->item[k]) { if (s->item[p->item[k] - 1] - 1 >= ITEM2_QUEST) s->ev2 |= EV2_MUST; s->item[p->item[k] - 1] = 0; p->item[k] = 0; }
			p->state = UNIT_DEAD; p->hp = 0; p->aboard = 0; p->selected = 0; p->route = ROUTE2_LEFT; u->cargo[j] = 0;
		}
	for (k = 0; k < SIM_SLOTS; k++) if (u->item[k]) { if (s->item[u->item[k] - 1] - 1 >= ITEM2_QUEST) s->ev2 |= EV2_MUST; s->item[u->item[k] - 1] = 0; u->item[k] = 0; }   /* a quest object gone: lost (0x40a1a0) */
	release(s, u);
	u->state = UNIT_DEAD; u->hp = 0; u->selected = 0; u->npath = 0; u->nx = u->ny = -1; u->target = 0; u->targetB = 0; u->job = JOB_NONE; u->route = ROUTE2_LEFT;
	s->world->thing[u->thing].hidden = 1;
}

static void routes2(Sim *s)
{
	int i, j;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i]; int n, best = -1, bd = 0, sight;
		if (!u->route || u->route == ROUTE2_LEFT || u->state != UNIT_ALIVE || (s->tick + (uint32_t)i) % 8) continue;
		n = u->route - 1; sight = simSight(s, u);
		for (j = 0; j < s->nUnit; j++) {                     /* the nearest it would take on (0x494f40) */
			const Unit *v = &s->unit[j]; int d;
			if (v->state != UNIT_ALIVE || v->owner == u->owner || abs(v->sx - u->sx) > sight || abs(v->sy - u->sy) > sight) continue;
			if (!simHostile(s, u, v) || v->recruit || simSeenAs(s, u->owner, v) >= 4) continue;
			d = cheb(u->sx, u->sy, v->sx, v->sy);
			if (best < 0 || d < bd) { best = j; bd = d; }
		}
		if (best >= 0 && s->unit[best].owner == s->human && s->human && armed(s, u)) {   /* the person's: the route is over */
			u->route = 0; u->npath = 0; u->tgx = u->tgy = -1;
			continue;
		}
		if (u->target || u->targetB) continue;               /* fighting back first */
		if (!n && s->tick < (uint32_t)TICKS2(3000)) continue;
		if (u->npath || u->nx >= 0) continue;                /* on its way */
		for (j = 0; j < 2; j++) {
			int at = u->routeAt, x, y;
			if (at && (u->sx != s->route2[n][at - 1][0] || u->sy != s->route2[n][at - 1][1]) && !j) {   /* not there yet: go on */
				moveOne(s, i, s->route2[n][at - 1][0], s->route2[n][at - 1][1]);
				if (u->npath || u->nx >= 0) break;
			}
			if (at >= WW2_ROUTE || s->route2[n][at][0] < 0) {  /* past the last */
				if (n == 1) s->ev2 |= EV2_LEFT;
				leave2(s, u);
				break;
			}
			x = s->route2[n][at][0]; y = s->route2[n][at][1];
			u->routeAt++;
			moveOne(s, i, x, y);
			if (u->npath || u->nx >= 0 || (u->sx == x && u->sy == y)) break;
		}
	}
}

/* Map 18 (0x44f000): when player 2's leader dies every other unit of player 2 is told to wander,
 * each in a direction 0-7 taken by chance. Wandering (0x402bf0, 0x413010): seven squares at a
 * time, in a zigzag for the four straight directions, turning to the next direction where the
 * way ends; it still fights what it sees.
 * Ours: the turn is one direction on whenever no way is found, and seven squares every time
 * (the game alternates seven and one on the diagonals and turns two on at the map's edge). */
static void scatter18(Sim *s, const Unit *leader)
{
	int i;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (u == leader || u->owner != 2 || !simAlive(u) || u->type < 12) continue;
		u->roam = (uint8_t)(1 + rnd(s, 8));
	}
}

static void roam2(Sim *s)
{
	static const int8_t dx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, dy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
	const World *w = s->world; int i;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i]; int d, x, y;
		if (!u->roam || u->state != UNIT_ALIVE || u->under || u->dig || (s->tick + (uint32_t)i) % 16 || busy(u) || !s->stats[u->type].speed) continue;
		d = (u->roam & 0x7f) - 1;
		if (!(d & 1)) { d = (d + (u->routeAt & 1 ? 7 : 1)) & 7; u->routeAt ^= 1; }   /* a straight direction: to either side of it in turn */
		x = u->sx + 7 * dx[d]; y = u->sy + 7 * dy[d];
		if (x < 0) x = 0;
		if (y < 0) y = 0;
		if (x >= w->gw) x = w->gw - 1;
		if (y >= w->gh) y = w->gh - 1;
		if (x != u->sx || y != u->sy) moveOne(s, i, x, y);
		if (!u->npath && u->nx < 0) u->roam = (uint8_t)((u->roam & 0x80) | (1 + (u->roam & 7)));   /* no way: the next direction */
	}
}

void simMission2(Sim *s, int level)
{
	int i;
	s->mission2 = (uint8_t)(level >= 1 && level <= 48 ? level : 0); s->phase2 = 0; s->ev2 = 0;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		u->route = u->routeAt = u->roam = 0;
		if ((level == 24 || level == 28) && u->owner == 2 && u->state == UNIT_ALIVE && u->type >= 12 && (s->stats[u->type].cls == 1 || s->stats[u->type].cls == 2)) {
			u->route = level == 24 ? 2 : 1; u->stance = STANCE2_AGGRESSIVE;
		}
	}
}

/* ---- War Wind II: the trader (WARWIND2.EXE 0x487e60 bit 26, 0x41f4c0 the list, 0x4194d0 a
 * purchase, 0x4293a0, 0x49c510; docs/formats.md, "The trader") ----
 * A unit whose record has a number at +486 offers Purchase, whoever owns it. It sells Rations,
 * Work Tools, a Medical Kit and Shield Armor; map 10's also quest object 21 (and having sold it,
 * the campaign goes on to map 12 instead of 11); map 26's, while it is one that has to live,
 * quest object 22, the keys; map 19's nothing but quest object 19, which it holds, for nothing.
 * The person pays in resources; the trader needs a hand free, takes the thing and puts all it
 * holds down round itself. Selling object 21 or 22 ends its having to live; selling the keys
 * empties the map's vehicle of its riders, which makes it nobody's (0x49c510), and from then
 * on only a unit that holds the keys gets into it (0x434030); object 19 ends the trading.
 * Ours: the vehicle is the first one of the trader's player (the game: the map's object 21). */
static const struct { uint8_t kind; uint16_t price; } shop2[] = { { ITEM2_RATIONS, 500 }, { ITEM2_TOOLS, 1500 }, { ITEM2_MEDKIT, 2000 }, { ITEM2_ARMOUR, 2500 } };

int simShop2(const Sim *s, int ui, uint8_t kind[SIM_SHOP2], uint16_t price[SIM_SHOP2])
{
	const Unit *u; int n = 0, k;
	if (!rules2 || ui < 0 || ui >= s->nUnit) return 0;
	u = &s->unit[ui];
	if (!u->sells || u->state != UNIT_ALIVE) return 0;
	if (s->mission2 != 19) for (k = 0; k < 4; k++) { kind[n] = shop2[k].kind; price[n++] = shop2[k].price; }
	if (s->mission2 == 10) { kind[n] = 21; price[n++] = 3000; }
	if (s->mission2 == 26 && u->must) { kind[n] = 22; price[n++] = 3000; }
	if (s->mission2 == 19) { kind[n] = 19; price[n++] = 0; }
	return n;
}

int simOrderBuy2(Sim *s, int owner, int ui, int kind)
{
	static const int8_t dx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, dy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
	uint8_t kd[SIM_SHOP2]; uint16_t pr[SIM_SHOP2];
	World *w = s->world; Unit *u; int n = simShop2(s, ui, kd, pr), k, j, d;
	for (k = 0; k < n && kd[k] != kind; k++) ;
	if (k == n || owner < 1 || owner > 8) return -1;
	u = &s->unit[ui];
	if (simFreeSlots(s, u) <= 0) return -1;                 /* no hand free: nothing happens */
	if (s->resources[owner] < pr[k]) return SIM_NEED_RESOURCES;
	s->resources[owner] -= pr[k];
	if (kind == 19) u->sells = 0;
	else if (simGiveItem2(s, ui, kind, 0) >= 0) {
		if (kind > 18) u->must = 0;
		if (s->mission2 == 10 && kind == 21) s->ev2 |= EV2_PHOTO;
		if (kind == 22)
			for (j = 0; j < s->nUnit; j++) {
				Unit *v = &s->unit[j];
				if (v->owner != u->owner || v->state != UNIT_ALIVE || !simIsVehicle(v->type)) continue;
				simOrderUnload(s, v->owner, j);
				if (!simPassengers(v)) { v->owner = 0; w->thing[v->thing].owner = 0; v->target = 0; v->npath = 0; v->route = 0; }
				break;
			}
	}
	for (j = 0; j < SIM_SLOTS; j++) {                       /* all it holds, round itself from where it faces (0x4293a0) */
		int t = u->item[j] - 1, put = 0;
		if (t < 0) continue;
		for (d = 0; d < 8 && !put; d++) {
			int f = (u->facing + d) & 7, x = u->sx + dx[f], y = u->sy + dy[f];
			if (x < 0 || y < 0 || x >= w->gw || y >= w->gh || w->blocked[y * w->gw + x] || simItemAt(s, x, y) >= 0) continue;
			w->thing[t].x = x * WORLD_SQ; w->thing[t].y = y * WORLD_SQ; w->thing[t].kind = THING_FEATURE; put = 1;
		}
		if (!put && !putDown(s, t, u->sx, u->sy, u->facing)) continue;
		u->item[j] = 0;
	}
	return 0;
}

void simNoteRead2(Sim *s, int unit)
{
	if (unit >= 0 && unit < s->nUnit && s->mission2 == 40 && s->unit[unit].type == 102) s->ev2 |= EV2_READ;   /* 0x46d8f0 */
}

/* ---- Mission scripts (WW.EXE's per-mission setup: docs/formats.md) ---- */

static int sideOf(const Sim *s, ScriptVal v) { return v.t == SV_HUMAN ? s->human : v.t == SV_INT ? v.v : -1; }

/* A side's leader's square at the start (-1 none). */
static int leaderSquare(const Sim *s, int side, int *x, int *y)
{
	int i;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (u->owner == side && simAlive(u) && !u->recruit && !simIsVehicle(u->type) && s->stats[u->type].group == 1) { *x = u->sx; *y = u->sy; return 0; }
	}
	return -1;
}

static int ownerMatch(const Sim *s, int want, int owner) { return want == -1 || (want == -2 ? owner == s->human : owner == want); }

/* Whether thing k (a World.thing) is in a script group (one rectangle; class, owner, type). */
static int thingIn(const Sim *s, const ScriptGroup *g, int k)
{
	const Thing *t = &s->world->thing[k];
	int x, y, w = 1, h = 1;
	static const uint8_t kindOf[7] = { 255, THING_BUILDING, THING_UNIT, THING_VEHICLE, THING_BRIDGE, THING_WALL, THING_FEATURE };
	if (g->cls < 1 || g->cls > 6 || t->kind != kindOf[g->cls] || !ownerMatch(s, g->owner, t->owner)) return 0;
	if (g->type >= 0 && g->type != 255 && t->type != g->type) return 0;
	x = t->x / WORLD_SQ; y = t->y / WORLD_SQ;
	if (t->kind == THING_BUILDING && t->type < SIM_BUILDING_TYPES) { w = s->bstats[t->type].w; h = s->bstats[t->type].h; }
	return x <= g->x1 && x + w - 1 >= g->x0 && y <= g->y1 && y + h - 1 >= g->y0;
}

/* Whether unit i is in a script group (any rectangle of the chain). */
static int unitIn(const Sim *s, const MissionScript *ms, int g, int i)
{
	const Unit *u = &s->unit[i];
	int n = 0;
	for (; g >= 0 && n < SCRIPT_GROUPS; g = ms->group[g].next, n++) {
		const ScriptGroup *q = &ms->group[g];
		int veh = simIsVehicle(u->type), type = veh ? u->type - SIM_VEHICLE : u->type;
		if (!((q->cls == 2 && !veh) || (q->cls == 3 && veh))) continue;
		if (!ownerMatch(s, q->owner, u->owner) || (q->type >= 0 && q->type != 255 && type != q->type)) continue;
		if (u->sx >= q->x0 && u->sx <= q->x1 && u->sy >= q->y0 && u->sy <= q->y1) return 1;
	}
	return 0;
}

static void applyFlag(Unit *u, int bit, int op, int action)
{
	int f = bit == 0x100 ? SF_PASSIVE : bit == 0x400 ? SF_AGGRESSIVE : bit == 0x2000 ? SF_HUNT : 0;
	if (op == 1) u->sflags |= (uint8_t)f;
	else if (op == 2) { u->sflags &= (uint8_t)~f; if (action && bit == 0x100) u->sflags |= SF_AGGRESSIVE | SF_HUNT; }   /* woken by action 9: hunts (WW.EXE) */
}

static void makeTrigger(Sim *s, const MissionScript *ms, const ScriptOp *op)
{
	SimTrigger *t;
	ScriptVal a[16]; int kind[16], n = 0, k, c, i, cmdAt = -1;
	if (s->nTrig >= SIM_TRIGGERS) return;
	for (k = op->c; k >= 0 && n < 16; k = ms->node[k].next) { a[n] = ms->node[k].val; kind[n] = ms->node[k].kind; n++; }
	for (k = 0; k < n; k++) if (kind[k] == 2) { cmdAt = k; break; }
	t = &s->trig[s->nTrig];
	memset(t, 0, sizeof *t);
	t->cond = (uint8_t)op->a; t->act = (uint8_t)op->b; t->once = op->e != 0;
	t->cmd = cmdAt >= 0 && a[cmdAt].t == SV_INT ? (uint8_t)a[cmdAt].v : 0;
	switch (t->cond) {
	case 1: if (n >= 4) { t->cls = (uint8_t)a[0].v; t->side = (uint8_t)sideOf(s, a[1]); t->count = (int16_t)a[2].v; t->type = (uint8_t)a[3].v; } break;
	case 3: case 6:
		if (n && a[0].t == SV_GROUP)
			for (c = a[0].v; c >= 0 && t->nrect < 4; c = ms->group[c].next) {
				const ScriptGroup *q = &ms->group[c];
				int16_t *r = t->rect[t->nrect++];
				r[0] = (int16_t)q->owner; r[1] = (int16_t)q->cls; r[2] = (int16_t)q->type; r[3] = (int16_t)q->x0; r[4] = (int16_t)q->y0; r[5] = (int16_t)q->x1; r[6] = (int16_t)q->y1;
				if (t->cond == 6)                       /* the items in it now */
					for (i = 0; i < s->world->nThing && t->nitem < 8; i++) if (thingIn(s, q, i)) t->item[t->nitem++] = (uint16_t)i;
			}
		break;
	case 5: if (n >= 2) { t->count = (int16_t)a[0].v; t->reload = (int16_t)a[1].v; } break;
	case 7: if (n) t->side = (uint8_t)sideOf(s, a[0]);
		for (k = 1; k < n && t->npts < 4; k++) if (a[k].t == SV_POINT) { t->pts[t->npts][0] = ms->point[a[k].v].x; t->pts[t->npts][1] = ms->point[a[k].v].y; t->npts++; }
		break;
	case 11: if (n) { t->side = (uint8_t)sideOf(s, a[0]); if (t->side <= 12) t->startRes = s->resources[t->side <= 8 ? t->side : 0]; } break;
	}
	if (cmdAt >= 0) {                                   /* what comes after the order */
		int v[4], nv = 0, lx, ly;
		for (k = cmdAt + 1; k < n && nv < 4; k++) {
			if (a[k].t == SV_LEADER_X || a[k].t == SV_LEADER_Y) {
				if (!leaderSquare(s, a[k].v, &lx, &ly)) { t->ox = (int16_t)lx; t->oy = (int16_t)ly; t->oatk = 1; t->opoint = 1; }
				nv = 4; break;
			}
			if (a[k].t == SV_POINT) { v[nv++] = ms->point[a[k].v].x; if (nv < 4) v[nv++] = ms->point[a[k].v].y; continue; }
			v[nv++] = a[k].t == SV_INT ? a[k].v : 0;
		}
		if (!t->opoint && t->cmd == 2 && nv >= 2) { t->ox = (int16_t)v[0]; t->oy = (int16_t)v[1]; t->oatk = (int16_t)(nv >= 3 ? v[2] != 0 : 0); t->opoint = 1; }
		if (t->cmd == 4 && nv >= 2) { t->num[0] = (int16_t)v[0]; t->num[1] = (int16_t)v[1]; }
	}
	for (i = 0; i < s->nUnit; i++) if (op->d >= 0 && unitIn(s, ms, op->d, i)) s->unit[i].trigs |= 1ull << s->nTrig;
	s->nTrig++;
}

int simScriptStart(Sim *s, const char *exePath, int mission)
{
	static MissionScript ms;                            /* large: kept out of the stack */
	int i, k, squads = 0;
	if (ww1ScriptRead(exePath, mission, &ms)) return -1;
	for (i = 0; i < ms.nSide; i++) {
		int side = ms.side[i].side;
		if (side >= 1 && side <= 12 && side != s->human) s->scripted[side] = ms.side[i].mode <= 3 ? 1 : 2;
	}
	for (k = 0; k < ms.nOp; k++) {
		const ScriptOp *op = &ms.op[k];
		if (op->op == SOP_TRIGGER) makeTrigger(s, &ms, op);
		else if (op->op == SOP_SQUAD) {
			if (squads >= 254) continue;
			squads++;
			for (i = 0; i < s->nUnit; i++) if (unitIn(s, &ms, op->a, i)) s->unit[i].squad = (uint8_t)squads;
		} else if (op->op == SOP_FLAG && op->a >= 0)
			for (i = 0; i < s->nUnit; i++) if (unitIn(s, &ms, op->a, i)) applyFlag(&s->unit[i], op->b, op->c, 0);
	}
	s->nSquad = squads;
	return 0;
}

static int busy(const Unit *u) { return u->target || u->targetB || u->npath || u->nx >= 0 || u->job || u->cast || u->site; }
static int cheb(int ax, int ay, int bx, int by) { int dx = abs(ax - bx), dy = abs(ay - by); return dx > dy ? dx : dy; }

/* The nearest unit hostile to u within r squares (r < 0: anywhere), -1 none. */
static int foeNear(const Sim *s, const Unit *u, int x, int y, int r, int own)   /* own: its own choice (selfTarget), not an order */
{
	int i, best = -1, bd = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *v = &s->unit[i];
		int d;
		if (!simHostile(s, u, v) || v->recruit || simSeenAs(s, u->owner, v) >= 4 || (own && !selfTarget(s, u, v))) continue;
		d = cheb(x, y, v->sx, v->sy);
		if ((r < 0 || d <= r) && (best < 0 || d < bd)) { best = i; bd = d; }
	}
	return best;
}

/* An order from a trigger: attack whoever stands at (or near) the square, or go there. */
static void scriptOrder(Sim *s, int i, int x, int y, int attack)
{
	Unit *u = &s->unit[i];
	int e = attack ? foeNear(s, u, x, y, 3, 0) : -1;
	u->sflags &= (uint8_t)~SF_PASSIVE;
	if (e >= 0) simUnitAttack(s, i, e);
	else simUnitMove(s, i, x, y);
}

/* Whether trigger t's condition holds now, and the place it found. */
static int trigHolds(Sim *s, SimTrigger *t, int idx, int *px, int *py)
{
	World *w = s->world;
	int i, k, n = 0;
	*px = *py = -1;
	switch (t->cond) {
	case 1:                                             /* a side has so many objects of a class (and type) */
		if (t->cls == 2 || t->cls == 3) {
			for (i = 0; i < s->nUnit; i++) {
				const Unit *u = &s->unit[i];
				int veh = simIsVehicle(u->type);
				if (u->owner != t->side || !simAlive(u) || u->recruit || veh != (t->cls == 3)) continue;
				if (t->type != 255 && (veh ? u->type - SIM_VEHICLE : u->type) != t->type) continue;
				if (++n >= t->count) { *px = u->sx; *py = u->sy; return 1; }
			}
		} else if (t->cls == 1)
			for (i = 0; i < w->nThing; i++) {
				const Thing *b = &w->thing[i];
				if (b->kind != THING_BUILDING || b->owner != t->side || (t->type != 255 && b->type != t->type) || !simFinished(s, i)) continue;
				if (++n >= t->count) { *px = b->x / WORLD_SQ; *py = b->y / WORLD_SQ; return 1; }
			}
		return 0;
	case 2: case 3: case 4:
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (!(u->trigs >> idx & 1) || !simAlive(u)) continue;
			if (t->cond == 4) return u->hp <= s->stats[u->type].hp / 2;   /* the group's first unit */
			if (t->cond == 2 && !u->target && (k = foeNear(s, u, u->sx, u->sy, simSight(s, u) + 5, 0)) >= 0) { *px = s->unit[k].sx; *py = s->unit[k].sy; return 1; }
			if (t->cond == 3 && u->hitBy && simAlive(&s->unit[u->hitBy - 1])) { *px = s->unit[u->hitBy - 1].sx; *py = s->unit[u->hitBy - 1].sy; return 1; }
		}
		if (t->cond == 3)                               /* or a listed building or wall damaged */
			for (k = 0; k < t->nrect; k++) {
				ScriptGroup g; const int16_t *r = t->rect[k];
				g.owner = r[0]; g.cls = r[1]; g.type = r[2]; g.x0 = r[3]; g.y0 = r[4]; g.x1 = r[5]; g.y1 = r[6]; g.next = -1;
				if (g.cls != 1 && g.cls != 5) continue;
				for (i = 0; i < w->nThing; i++) {
					const Thing *b = &w->thing[i];
					int full = g.cls == 5 ? WALL_HP : b->type < SIM_BUILDING_TYPES ? s->bstats[b->type].hp : 0;
					if (!thingIn(s, &g, i) || (g.cls == 1 && !simFinished(s, i))) continue;
					if (s->bhp[i] < full) { *px = b->x / WORLD_SQ; *py = b->y / WORLD_SQ; return 1; }
				}
			}
		return 0;
	case 5:                                             /* a countdown, reloaded each time it runs out */
		if (t->count > 0) { t->count--; return 0; }
		t->count = t->reload;
		return 1;
	case 6:                                             /* a listed item carried off */
		for (k = 0; k < t->nitem; k++)
			for (i = 0; i < s->nUnit; i++) {
				const Unit *u = &s->unit[i];
				if (simAlive(u) && (u->item[0] == t->item[k] + 1 || u->item[1] == t->item[k] + 1)) { *px = u->sx; *py = u->sy; return 1; }
			}
		return 0;
	case 7:                                             /* a unit of the side on one of the squares */
		for (i = 0; i < s->nUnit; i++) {
			const Unit *u = &s->unit[i];
			if (u->owner != t->side || !simAlive(u)) continue;
			for (k = 0; k < t->npts; k++) if (u->sx == t->pts[k][0] && u->sy == t->pts[k][1]) { *px = u->sx; *py = u->sy; return 1; }
		}
		return 0;
	case 11:                                            /* the side has spent or earned something */
		return t->side >= 1 && t->side <= 8 && s->resources[t->side] != t->startRes;
	}
	return 0;
}

/* Ruin Smoke (type 8) and Retch Cloud (type 9), WW.EXE 0x4306d0, 0x430380, 0x4304d4: each is
 * looked at every fourth step and one time in ten hurts every unit (Ruin Smoke: and vehicle) from
 * 2 squares before it to 3 after, each way, by Ruin Smoke's roll; straight off the hit points (no
 * roll to hit, no armour). */
#define TYPE_RUIN_SMOKE  8
#define TYPE_RETCH_CLOUD 9
static void clouds(Sim *s)
{
	int i, j;
	for (i = 0; i < s->nUnit; i++) {
		Unit *c = &s->unit[i];
		const UnitStats *a = &s->stats[TYPE_RUIN_SMOKE];
		if ((c->type != TYPE_RUIN_SMOKE && c->type != TYPE_RETCH_CLOUD) || !simAlive(c) || (s->tick & 3) != ((uint32_t)i & 3)) continue;
		if (rnd(s, 100) >= 10) continue;
		for (j = 0; j < s->nUnit; j++) {
			Unit *v = &s->unit[j];
			int dmg;
			if (j == i || !simAlive(v) || v->recruit || (simIsVehicle(v->type) && c->type == TYPE_RETCH_CLOUD)) continue;
			if (v->sx < c->sx - 2 || v->sx > c->sx + 3 || v->sy < c->sy - 2 || v->sy > c->sy + 3) continue;
			dmg = a->meleeMin + 1 + (a->melee > a->meleeMin ? (int)rnd(s, (uint32_t)(a->melee - a->meleeMin)) : 0) + a->meleeAdd;
			hurt(s, c, v, dmg);
		}
	}
}

static void runTriggers(Sim *s)
{
	int k, i;
	for (k = 0; k < s->nTrig; k++) {
		SimTrigger *t = &s->trig[k];
		int px, py, x, y, attack;
		if (t->done || !trigHolds(s, t, k, &px, &py)) continue;
		x = t->opoint ? t->ox : px; y = t->opoint ? t->oy : py;
		attack = t->opoint ? t->oatk : t->cmd == 1;
		for (i = 0; i < s->nUnit; i++) {
			Unit *u = &s->unit[i];
			if (!(u->trigs >> k & 1) || !simAlive(u) || u->recruit) continue;
			if (t->act == 2 && x >= 0 && t->cmd != 3) scriptOrder(s, i, x, y, attack);
			else if (t->act == 4) { u->sflags |= SF_AGGRESSIVE; if (!u->squad && s->nSquad < 254) u->squad = (uint8_t)++s->nSquad; }
			else if (t->act == 9) applyFlag(u, t->num[0], t->num[1], 1);
		}
		if (t->once) t->done = 1;
	}
}

/* ---- War Wind II's stances (WARWIND2.EXE 0x432a70, 0x494f40, 0x4943e0, 0x450ed0, 0x42e0f0) ----
 * The game keeps a number 0-3 with each unit and turns it into three bits every step: 8 "does
 * not look for a fight" (reactive, evasive), 0x10 "holds its ground" (defensive, evasive), 0x20
 * "gets away" (evasive). Here:
 * - Every 16 steps an idle unit without bit 8 looks for the nearest enemy unit in its sight
 *   that it would take on (the game: of players 1-4, not allied, seen, and one of the two
 *   players a person: selfTarget) and attacks it. One holding its ground only takes what it
 *   can hit from where it stands, and lets a target of its own choice go when it is out of
 *   reach; an attack it was ordered to make it follows as before.
 * - Fired on: an evasive unit walks three squares away from who did it, and fights if there is
 *   no way; the others fire back, one holding its ground only at what it can reach. Idle
 *   units of its side nearby (the game: in a box max(6, sight) across, centred on it) that do
 *   not hold their ground come to help; those that do help if they can reach.
 * Not in: the game's group (a unit's group mates join its target), enemy buildings as targets of
 * an idle unit, a unit with bit 8 running from an enemy more than twice as strong as it
 * (0x446d30), leaders running under half their life, the computer's changes of stance. */
static int canReach2(const Sim *s, const Unit *u, const Unit *v) { return squaresApart(u, v) <= reach(u, &s->stats[u->type]); }
static int armed(const Sim *s, const Unit *u) { return (s->stats[u->type].melee || s->stats[u->type].ranged) && !(u->fx2 & FX2_SOOTHED); }   /* a pacified unit fights nobody (0x450ed0, 0x432a70) */

static void take2(Sim *s, Unit *u, const Unit *v)        /* a target of its own choosing */
{
	u->target = (uint16_t)(v - s->unit + 1); u->tgx = u->tgy = -1; u->repath = 0; u->autoT = 1; u->tame = 0;
}

static int evade2(Sim *s, Unit *v, const Unit *u)        /* three squares away from u, or to either side of that; 0: no way */
{
	static const int8_t dx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, dy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 }, turn[5] = { 0, 1, 7, 2, 6 };
	const World *w = s->world; int d = facingOf(v->sx - u->sx, v->sy - u->sy), k;
	if (!s->stats[v->type].speed || v->nx >= 0 || v->npath) return v->npath > 0 || v->nx >= 0;   /* already on its way */
	for (k = 0; k < 5; k++) {
		int dd = (d + turn[k]) % 8, x = v->sx + 3 * dx[dd], y = v->sy + 3 * dy[dd];
		if (x < 0 || y < 0 || x >= w->gw || y >= w->gh || w->blocked[y * w->gw + x] || s->occ[y * w->gw + x]) continue;
		moveOne(s, (int)(v - s->unit), x, y);
		if (v->npath) return 1;
	}
	return 0;
}

static void fired2(Sim *s, Unit *u, Unit *v)             /* u has hurt v */
{
	int i, half, away = 0;
	if (v->owner == u->owner) return;
	if (v->stance == STANCE2_EVASIVE && !v->target) away = evade2(s, v, u);
	if (!away && !v->target && (!v->npath || v->stance == STANCE2_EVASIVE) && armed(s, v) && (!(v->stance & 1) || canReach2(s, v, u))) take2(s, v, u);
	half = simSight(s, v) > 6 ? simSight(s, v) / 2 : 3;
	for (i = 0; i < s->nUnit; i++) {                         /* those of its side nearby */
		Unit *f = &s->unit[i];
		if (f == v || f->owner != v->owner || f->state != UNIT_ALIVE || f->type < 12 || f->recruit || f->dormant || busy(f) || !armed(s, f)) continue;
		if (cheb(f->sx, f->sy, v->sx, v->sy) > half || f->stance == STANCE2_EVASIVE || !simHostile(s, f, u)) continue;
		if ((f->stance & 1) && !canReach2(s, f, u)) continue;
		take2(s, f, u);
	}
}

static void stances2(Sim *s)
{
	int i, j;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i]; int best = -1, bd = 0, sight;
		if ((s->tick + (uint32_t)i) % 16 || u->state != UNIT_ALIVE || u->type < 12 || !u->owner || (u->stance & 2) || u->recruit || u->dormant || busy(u) || !armed(s, u)) continue;
		sight = simSight(s, u);
		for (j = 0; j < s->nUnit; j++) {
			const Unit *v = &s->unit[j]; int d;
			if (v->state != UNIT_ALIVE || v->owner == u->owner || abs(v->sx - u->sx) > sight || abs(v->sy - u->sy) > sight) continue;
			if (!simHostile(s, u, v) || v->recruit || !selfTarget(s, u, v) || simSeenAs(s, u->owner, v) >= 4) continue;
			if ((u->stance & 1) && !canReach2(s, u, v)) continue;
			d = cheb(u->sx, u->sy, v->sx, v->sy);
			if (best < 0 || d < bd) { best = j; bd = d; }
		}
		if (best >= 0) take2(s, u, &s->unit[best]);
	}
}

void simUnitStance2(Sim *s, int unit, int stance)
{
	Unit *u;
	if (!rules2 || unit < 0 || unit >= s->nUnit) return;
	u = &s->unit[unit];
	if (!simAlive(u) || (s->stats[u->type].cls != 1 && s->stats[u->type].cls != 2)) return;
	u->stance = (uint8_t)(stance & 3);
}

void simOrderStance2(Sim *s, int owner, int stance)
{
	int i;
	for (i = 0; i < s->nUnit; i++) if (s->unit[i].selected && s->unit[i].owner == owner && !s->unit[i].recruit) simUnitStance2(s, i, stance);
}

/* Idle units, each half second (WW.EXE 0x4771f4, which the units' own state routines call for
 * every unit, whoever owns it): an idle unit that is not passive attacks an enemy within its
 * weapon's range + 3 squares (War Wind II: sight + 3), and the idle members of its squad join it (those near enough, or all if it
 * is aggressive); an idle unit that hunts goes for the nearest enemy anywhere. War Wind's units of
 * every side, not only the sides a script runs (the player's stood by while the one in front was
 * killed); War Wind II's player and unscripted sides go by their stances (stances2). War Wind's
 * sides 9-12 start no fights, and nobody idle starts one with a passive unit (seen in the original:
 * on Eaggra 1 the player's leader five squares from a passive Obblinox, and a side-10 Eaggra as
 * near the leader, all stood for a minute; the code's reason not found). Hit, they hit back. */
static int idleFoe(const Sim *s, const Unit *u, int r)
{
	int i, best = -1, bd = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *v = &s->unit[i];
		int d;
		if (!rules2 && (v->sflags & SF_PASSIVE)) continue;
		if (!simHostile(s, u, v) || v->recruit || simSeenAs(s, u->owner, v) >= 4 || !selfTarget(s, u, v)) continue;
		d = cheb(u->sx, u->sy, v->sx, v->sy);
		if ((r < 0 || d <= r) && (best < 0 || d < bd)) { best = i; bd = d; }
	}
	return best;
}

static void scriptUnits(Sim *s)
{
	int i, j;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		int e;
		if ((s->tick + (uint32_t)i) % (SIM_HZ / 2) || !u->owner || u->owner > 12) continue;
		if ((!s->scripted[u->owner] || u->owner == s->human) && rules2) continue;
		if (!simAlive(u) || u->recruit || u->dormant || busy(u) || !(s->stats[u->type].melee || s->stats[u->type].ranged)) continue;
		if (!rules2 && u->type == SIM_VEHICLE + 5) continue;   /* a Mondra Harth only strikes back (the original's target search is not run for vehicles) */
		if (u->afraidUntil > s->tick || u->stunUntil > s->tick) continue;   /* afraid: runs; stunned: stands */
		e = -1;
		if (!(u->sflags & SF_PASSIVE) && (rules2 || u->owner <= 8)) e = idleFoe(s, u, (rules2 ? simSight(s, u) : s->stats[u->type].range) + 3);   /* War Wind: the weapon's range + 3 (0x472690 reads unit table +13, against a unit byte that is small but for spells; not the sight: its workers let Eaggra 1's Obblinox 6 squares off be) */
		if (e < 0 && (u->sflags & SF_AGGRESSIVE) && (u->sflags & SF_HUNT)) e = idleFoe(s, u, -1);
		if (e < 0) continue;
		simUnitAttack(s, i, e);
		if (u->squad)
			for (j = 0; j < s->nUnit; j++) {
				Unit *v = &s->unit[j];
				if (j == i || v->squad != u->squad || v->owner != u->owner || !simAlive(v) || v->recruit || busy(v)) continue;
				if ((u->sflags & SF_AGGRESSIVE) || cheb(v->sx, v->sy, s->unit[e].sx, s->unit[e].sy) <= simSight(s, v) + 3) simUnitAttack(s, j, e);
			}
	}
}

/* ---- War Wind's creatures (WW.EXE 0x477e7c, the handler of player 0, which runs once a game step of
 * 62 ms; the wander step 0x473f64; the Dinge Vermin 0x47808d, 0x4951e4, 0x477cf0, 0x4775dc, 0x47796c;
 * the Fledgling's scream 0x45c9f2, 0x438b40, 0x438cb8; the Ionic Brakus 0x43e7bc, 0x4394f5, 0x43e9db;
 * the clouds 0x45dc20, 0x473c08, 0x45d90c, 0x45dd00) ----
 * - Wandering, one square at a time, no leash. The Bonca, the Foul Fess, the Ionic Brakus and a
 *   Snipethorn in a group: one step in a hundred, to a random neighbour. The Bonca Fledgling and a
 *   Snipethorn alone: 95 steps in a hundred; 85 times in a hundred of those straight on, else a
 *   random neighbour. Never onto or off a building's ground.
 * - Looking for a fight: the Foul Fess, the Ionic Brakus, the Snipethorn, and the Slinck Weed and
 *   Rubble Fiend once up. The Bonca and the Dinge Vermin never do (the loader's flag 0x100), nor
 *   the Countenance; they strike back. A Fledgling takes buildings and vehicles, never a unit
 *   (0x471f48). The range is the units' (the weapon's + 3; 0x472690 not read again).
 * - A blow at a Fledgling (landed or not) makes it stand and scream for 80 steps; each step every
 *   idle Bonca within 12 squares is sent at who struck. At the end, or when it dies, the Boncas
 *   still on their way are called off.
 * - A Dinge Vermin picks the nearest standing Courthouse of a side that is not the computer's,
 *   anywhere on the map, and remembers where it stood. Beside the building it takes 100-199 (no
 *   more than there is) as a bag in hand, walks back and puts the bag down, then goes again.
 * - Within two squares of an Ionic Brakus a Rover, Biker, Jump Troop, Colossus or Grenadier does
 *   nothing at all; at three to five it is at its slowest. A vehicle one or two squares off does
 *   not move (ours: nor fight, as players see it), at three to five it moves one step in six.
 * Ours: how far the look reaches for buildings (sight, if more), the half second between looks. */
#define STEPS1(n) ((uint32_t)(n) * SIM_HZ / 16)        /* the original's steps in ours */
static int step1(const Sim *s) { return s->tick * 8 / 15 != (s->tick + 1) * 8 / 15; }   /* one of the original's steps falls in this one of ours */
static int idle1(const Unit *u) { return !u->target && !u->targetB && !u->npath && u->nx < 0 && !u->dormant && !u->waking && !u->swing; }

static void wanderStep(Sim *s, int i, int mode)
{
	static const int8_t fx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, fy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
	const World *w = s->world; Unit *u = &s->unit[i];
	int x = u->sx, y = u->sy, r = 0;
	if (mode == 0) { if (rnd(s, 100) != 5) return; }
	else { if (rnd(s, 100) < 5) return; r = (int)rnd(s, 100); }
	if (r < 15) { int a = (int)rnd(s, 3), b = (int)rnd(s, 3); x += a == 1 ? -1 : a == 2; y += b == 1 ? -1 : b == 2; }
	else { x += fx[u->facing & 7]; y += fy[u->facing & 7]; }
	if (x < 1) x = 1;
	if (y < 1) y = 1;
	if (x > w->gw - 2) x = w->gw - 2;
	if (y > w->gh - 2) y = w->gh - 2;
	if ((x == u->sx && y == u->sy) || !canStand(w, u, x, y) || s->occ[y * w->gw + x] || houseAt(s, x, y) != houseAt(s, u->sx, u->sy)) return;
	moveOne(s, i, x, y);
}

static void screamStart(Sim *s, Unit *v, const Unit *by)
{
	if (v->state != UNIT_ALIVE || by == v) return;
	if (!v->screamUntil) event(s, SIM_EV_DRONE, 137, v->x, v->y);   /* its scream, WW.EXE 0x80020089 (the original starts it again whenever it has ended; ours once a scream) */
	v->screamUntil = s->tick + STEPS1(80); v->screamAt = (uint16_t)(by - s->unit + 1);
	v->npath = 0; v->target = 0; v->targetB = 0; v->autoT = 0;
}

static void screamEnd(Sim *s, Unit *v)
{
	int i;
	for (i = 0; i < s->nUnit && v->screamAt; i++) {
		Unit *b = &s->unit[i];
		if (b->type != 0 || s->stats[0].group != 11 || b->state != UNIT_ALIVE || b->target != v->screamAt || b->swing) continue;
		if (squaresApart(b, &s->unit[b->target - 1]) <= reach(b, &s->stats[0])) continue;   /* at it already: it fights on */
		b->target = 0; b->npath = 0;
	}
	v->screamUntil = 0; v->screamAt = 0;
}

static void screamCall(Sim *s, const Unit *v)
{
	const Unit *t = &s->unit[v->screamAt - 1];
	int i;
	if (t->state != UNIT_ALIVE) return;
	for (i = 0; i < s->nUnit; i++) {
		Unit *b = &s->unit[i];
		if (b->type != 0 || s->stats[0].group != 11 || b->state != UNIT_ALIVE || !idle1(b) || b->owner == t->owner) continue;
		if (abs(b->sx - v->sx) > 12 || abs(b->sy - v->sy) > 12) continue;
		b->target = v->screamAt; b->tgx = b->tgy = -1; b->repath = 0; b->autoT = 0;
	}
}

static int theirs(const Sim *s, int owner) { return owner >= 1 && owner <= 8 && (brawl || !simPersons(s) || simPerson(s, owner)); }   /* a side the creatures bother: a person's (all, with Computers Fight) */

static void fledglingLook(Sim *s, Unit *u)               /* a vehicle or a building, never a unit */
{
	const UnitStats *a = &s->stats[u->type];
	int r = a->range + 3, i, best = -1, bd = 0, d;
	if (simSight(s, u) > r) r = simSight(s, u);
	for (i = 0; i < s->nUnit; i++) {
		const Unit *v = &s->unit[i];
		if (!simIsVehicle(v->type) || !simHostile(s, u, v) || !selfTarget(s, u, v) || (d = cheb(u->sx, u->sy, v->sx, v->sy)) > r) continue;
		if (best < 0 || d < bd) { best = i; bd = d; }
	}
	if (best >= 0) { u->target = (uint16_t)(best + 1); u->tgx = u->tgy = -1; u->repath = 0; u->autoT = 1; return; }
	EACH_BUILDING(s->world, i) {
		if (!theirs(s, s->world->thing[i].owner) || !simHostileBuilding(s, u, i) || (d = buildingDist(s, u, i, NULL, NULL)) > r) continue;
		if (best < 0 || d < bd) { best = i; bd = d; }
	}
	if (best >= 0) { u->targetB = (uint16_t)(best + 1); u->npath = 0; u->tgx = u->tgy = -1; u->repath = 0; }
}

static void verminDrop(Sim *s, Unit *u)
{
	if (u->item[0]) { putDown(s, u->item[0] - 1, u->sx, u->sy, u->facing); u->item[0] = 0; }
	u->thief = 0; u->thiefB = 0; u->npath = 0;
}

static void vermin(Sim *s, int i)
{
	World *w = s->world; Unit *u = &s->unit[i];
	int k, cx, cy;
	if (u->target || u->swing || u->nx >= 0) return;      /* striking back, or in mid-step */
	if (!u->thief) {
		long bd = 0;
		int best = -1;
		if ((s->tick + (uint32_t)i) % (SIM_HZ / 2) || s->tick < u->wanderAt) return;
		EACH_BUILDING(w, k) {
			const Thing *t = &w->thing[k];
			long dx, dy, d;
			if (!theirs(s, t->owner) || ROLE(t->type) != 0 || !finished(s, k)) continue;
			dx = t->x / WORLD_SQ - u->sx; dy = t->y / WORLD_SQ - u->sy; d = dx * dx + dy * dy;
			if (best < 0 || d < bd) { best = k; bd = d; }
		}
		if (best < 0) return;
		u->thief = 1; u->thiefB = (uint16_t)(best + 1); u->homeX = u->sx; u->homeY = u->sy; u->repath = 0; u->npath = 0;
	}
	if (u->thief == 1) {
		k = u->thiefB - 1;
		if (!finished(s, k) || ROLE(w->thing[k].type) != 0) { u->thief = 0; u->npath = 0; return; }
		if (buildingDist(s, u, k, &cx, &cy) <= 1) {       /* beside it: it takes what it can carry */
			int owner = w->thing[k].owner, t;
			long amt = 100 + (long)rnd(s, 100);
			if (amt > s->resources[owner]) amt = s->resources[owner];
			u->npath = 0;
			if (amt > 0 && !u->item[0] && (t = worldAddThing(w, u->sx, u->sy, THING_GONE, 0, 0, worldItemSet(w), 0)) >= 0) {
				s->resources[owner] -= amt;
				s->item[t] = ITEM_RESOURCES; s->itemAmt[t] = (uint16_t)amt; w->thing[t].hidden = 1;
				u->item[0] = (uint16_t)(t + 1);
			}
			u->thief = 2; u->repath = 0;
			return;
		}
		if (u->repath) { u->repath--; return; }
		if (u->npath) return;
		findPath(s, u, u->sx, u->sy, cx, cy, 1);
		u->repath = SIM_HZ / 2;
		if (!u->npath) { u->thief = 0; u->wanderAt = s->tick + 10 * SIM_HZ; }   /* no way there: it looks again later (ours) */
		return;
	}
	if (u->sx == u->homeX && u->sy == u->homeY) { verminDrop(s, u); return; }
	if (u->repath) { u->repath--; return; }
	if (u->npath) return;
	findPath(s, u, u->sx, u->sy, u->homeX, u->homeY, 1);
	u->repath = SIM_HZ / 2;
	if (!u->npath) verminDrop(s, u);                     /* as near as it gets (the original drops when either of x and y is home's) */
}

static void brakus(Sim *s)
{
	int list[32], n = 0, i, j;
	for (i = 0; i < s->nUnit && n < 32; i++)
		if (s->unit[i].type == 5 && s->unit[i].state == UNIT_ALIVE && s->stats[5].group == 11) list[n++] = i;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		int d = 10, veh = simIsVehicle(u->type);
		u->ring = 0;
		if (!n || u->state != UNIT_ALIVE || (!veh && u->type != 15 && u->type != 25 && (u->type < 67 || u->type > 69))) continue;
		for (j = 0; j < n; j++) { int c = cheb(u->sx, u->sy, s->unit[list[j]].sx, s->unit[list[j]].sy); if (c < d) d = c; }
		if (veh) u->ring = d >= 1 && d <= 2 ? 2 : d >= 3 && d <= 5 ? 1 : 0;
		else u->ring = d < 3 ? 2 : d < 6 ? 1 : 0;
	}
}

/* A cloud. Off at first (drawn faint) for 160-1600 steps, then on and off every 16-160. Idle, one
 * step in five it sets off for a square up to 9 away each way, within 10 of where the map put
 * it. Only while it is on and not drifting, one step in ten: Ruin Smoke hurts the building, or
 * else the vehicle, on each of the 36 squares from 2 before it to 3 after (a building once for
 * every square of it there); Retch Cloud each unit there. 2-7, Ruin Smoke's roll, off the hit
 * points. Ours: how fast it drifts (the original moves it on most steps, by how much not read),
 * and that it stops, not turns, at ground it cannot enter. */
#define CLOUD_SQ 8                                      /* ticks a square: the original's goes half a square every two steps, about 3.75 squares a second (filmed, 2026-12-25) */
static void cloudStep(Sim *s, Unit *u)
{
	const World *w = s->world; const UnitStats *a = &s->stats[TYPE_RUIN_SMOKE];
	int x, y;
	if (!u->wanderAt) {
		u->homeX = u->sx; u->homeY = u->sy; u->cloudOff = 1; u->tgx = u->sx; u->tgy = u->sy; u->dormant = 0; u->target = 0; u->targetB = 0; u->npath = 0; u->nx = u->ny = -1; u->repath = 0;
		u->wanderAt = s->tick + STEPS1(160 * (1 + rnd(s, 10)));
		letGo(s, u->sy * w->gw + u->sx, (uint16_t)(u - s->unit + 1));
	}
	if (s->tick >= u->wanderAt) {
		u->cloudOff = !u->cloudOff; u->wanderAt = s->tick + STEPS1(16 + 16 * rnd(s, 10));
		event(s, SIM_EV_DRONE, u->type == TYPE_RUIN_SMOKE ? 142 : 143, u->x, u->y);   /* 0x8002008e, 0x8002008f, at each change (0x45dc20) */
	}
	if (u->nx >= 0) {                                    /* drifting */
		u->x += (u->nx - u->sx) * ((WORLD_SQ << 8) / CLOUD_SQ); u->y += (u->ny - u->sy) * ((WORLD_SQ << 8) / CLOUD_SQ);
		if (--u->repath) return;
		u->sx = u->nx; u->sy = u->ny; u->nx = u->ny = -1;
	} else if (u->sx == u->tgx && u->sy == u->tgy) {      /* still: a new place to go, or harm. On its way it keeps straight on (filmed: runs of ten squares and more, then a pause) */
		if (!step1(s)) return;
		if (rnd(s, 100) < 21) {
			int a3 = (int)rnd(s, 3), b3 = (int)rnd(s, 3);
			x = u->sx + (a3 == 1 ? -(int)rnd(s, 10) : a3 == 2 ? (int)rnd(s, 10) : 0);
			y = u->sy + (b3 == 1 ? -(int)rnd(s, 10) : b3 == 2 ? (int)rnd(s, 10) : 0);
			if (x < u->homeX - 10) x = u->homeX - 10;
			if (x > u->homeX + 10) x = u->homeX + 10;
			if (y < u->homeY - 10) y = u->homeY - 10;
			if (y > u->homeY + 10) y = u->homeY + 10;
			if (x < 1) x = 1;
			if (y < 1) y = 1;
			if (x > w->gw - 2) x = w->gw - 2;
			if (y > w->gh - 2) y = w->gh - 2;
			u->tgx = (int16_t)x; u->tgy = (int16_t)y;
		} else {
			if (u->cloudOff || rnd(s, 100) >= 10) return;
			for (y = u->sy - 2; y <= u->sy + 3; y++)
				for (x = u->sx - 2; x <= u->sx + 3; x++) {
					int dmg = a->meleeMin + 1 + (a->melee > a->meleeMin ? (int)rnd(s, (uint32_t)(a->melee - a->meleeMin)) : 0) + a->meleeAdd, k, o;
					Unit *v;
					if (x < 0 || y < 0 || x >= w->gw || y >= w->gh) continue;
					if (u->type == TYPE_RUIN_SMOKE && (k = houseAt(s, x, y)) != 0) { hurtBuilding(s, NULL, k - 1, dmg); continue; }
					if (!(o = s->occ[y * w->gw + x])) continue;
					v = &s->unit[o - 1];
					if (v->state != UNIT_ALIVE || v->recruit || isCloud(s, v) || (u->type == TYPE_RUIN_SMOKE) != (simIsVehicle(v->type) != 0)) continue;
					hurt(s, NULL, v, dmg);
				}
			return;
		}
	}
	if (u->sx == u->tgx && u->sy == u->tgy) return;        /* there */
	x = u->sx + (u->tgx > u->sx) - (u->tgx < u->sx); y = u->sy + (u->tgy > u->sy) - (u->tgy < u->sy);
	u->nx = (int16_t)x; u->ny = (int16_t)y; u->repath = CLOUD_SQ;
	faceTo(u, x - u->sx, y - u->sy);
}

static void wildlife(Sim *s)
{
	int i, st = step1(s);
	brakus(s);
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		const UnitStats *a;
		if (u->owner || u->type >= 12 || u->state != UNIT_ALIVE || isCloud(s, u)) continue;
		a = &s->stats[u->type];
		if (a->group != 11) continue;
		if (u->screamUntil) { if (s->tick >= u->screamUntil) screamEnd(s, u); else if (st) screamCall(s, u); continue; }
		if (u->type == 3) { vermin(s, i); continue; }
		if (u->type == 2) {                                /* the Countenance: its eight pictures are a growth swelling into a face. At rest the
		                                                    * original shows the face (seen 2026-12-26 on Maze of Ruin: one picture for 75 s, units
		                                                    * 7 to 13 squares off). The growing pictures are its death, backwards (the
		                                                    * step loop) */
			Thing *t = &s->world->thing[u->thing];
			if (t->set && t->set->count == 8) t->frame = 7;
			continue;
		}
		if (!u->target && !u->targetB && !u->dormant && !u->waking && !u->swing && (a->melee || a->ranged) && !(u->sflags & SF_PASSIVE) && (s->tick + (uint32_t)i) % (SIM_HZ / 2) == 0) {
			if (u->type == 1) fledglingLook(s, u);
			else if (u->type == 4 || u->type == 5 || u->type == 7 || u->type == 10 || u->type == 11) {
				int e = idleFoe(s, u, rooted(s, u) ? reach(u, a) : a->range + 3);
				if (e >= 0) { u->target = (uint16_t)(e + 1); u->tgx = u->tgy = -1; u->repath = 0; u->autoT = 1; }
			}
		}
		if (st && idle1(u) && wanders(s, u)) wanderStep(s, i, u->type == 1 || (u->type == 11 && !u->squad && !u->trigs));
	}
}

/* What the spells left on a unit, each step: effects wearing off (Blood Boil kills as it does),
 * Regenerative Touch's hit point every 16 steps, a summoned creature's end, the caster stunned
 * after Command Voice, and Compulsive Fear's running: 3 squares at a time, first away from the
 * caster, then anywhere (WW.EXE). 1: it does nothing else this step. */
static int spellEffects(Sim *s, Unit *u)
{
	if (u->effect && s->tick >= u->effectUntil) {
		int e = u->effect;
		u->effect = 0;
		if (e == EFF_BOIL) { hurt(s, NULL, u, u->hp + 1); return 1; }
	}
	if (u->effect == EFF_REGEN && s->tick % 16 == 0 && u->hp < s->stats[u->type].hp) u->hp++;
	if (u->diesAt && s->tick >= u->diesAt) { u->berserk = 0; hurt(s, NULL, u, u->hp + 1); return 1; }   /* a Rage Potion's and Berserk's end (0x432a70) */
	if (u->stunUntil > s->tick) { u->npath = 0; u->target = 0; u->targetB = 0; u->cast = 0; return u->nx < 0; }
	if (u->afraidUntil) {
		if (s->tick >= u->afraidUntil) { u->afraidUntil = 0; u->afraidOf = 0; u->npath = 0; return 0; }
		u->target = 0; u->targetB = 0; u->cast = 0;
		if (!u->npath && u->nx < 0) {
			static const int8_t dx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, dy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
			int d, k, x, y;
			if (u->afraidOf) {                              /* the first run: straight away from the caster */
				const Unit *c = &s->unit[u->afraidOf - 1];
				d = facingOf(u->sx - c->sx, u->sy - c->sy);
				u->afraidOf = 0;
			} else d = (int)rnd(s, 8);
			for (k = 0; k < 8; k++) {
				int dd = (d + k) % 8;
				x = u->sx + 3 * dx[dd]; y = u->sy + 3 * dy[dd];
				if (x >= 0 && y >= 0 && x < s->world->gw && y < s->world->gh) break;
			}
			if (k < 8) moveOne(s, (int)(u - s->unit), x, y);
		}
		return 0;                                       /* it walks */
	}
	return 0;
}

/* Meteor Storm's burning squares: every 16 steps one thing on each takes 8-20, a unit first, then a
 * building, armour off (WW.EXE). */
static void meteors(Sim *s)
{
	int m, i;
	if (s->tick % 16) return;
	for (m = 0; m < SIM_MAXMETEOR; m++) {
		Unit *by;
		if (s->meteor[m].until <= s->tick) continue;
		by = s->meteor[m].caster ? &s->unit[s->meteor[m].caster - 1] : NULL;
		if (s->occ[s->meteor[m].y * s->world->gw + s->meteor[m].x]) {
			Unit *v = &s->unit[s->occ[s->meteor[m].y * s->world->gw + s->meteor[m].x] - 1];
			int dmg = 8 + (int)rnd(s, 13) - s->stats[v->type].armour - (v->effect == EFF_BOIL ? 3 : 0);
			if (v->state == UNIT_ALIVE) hurt(s, by, v, dmg < 1 ? 1 : dmg);
			continue;
		}
		for (i = 0; i < s->world->nThing; i++) {
			const Thing *t = &s->world->thing[i];
			int x0 = t->x / WORLD_SQ, y0 = t->y / WORLD_SQ;
			if (t->kind != THING_BUILDING || t->type >= SIM_BUILDING_TYPES || !s->bhp[i]) continue;
			if (s->meteor[m].x < x0 || s->meteor[m].y < y0 || s->meteor[m].x >= x0 + s->bstats[t->type].w || s->meteor[m].y >= y0 + s->bstats[t->type].h) continue;
			if (by) hurtBuilding(s, by, i, 8 + (int)rnd(s, 13));
			break;
		}
	}
}

/* The creature types on the map, for Phantasm and Summoning (WW.EXE at load: up to 11, not the
 * Countenance, Foul Fess, Mondra'Harth, Ruin Smoke or Retch Cloud). */
static void listCreatures(Sim *s)
{
	int i, k;
	s->creaturesListed = 1;
	for (i = 0; i < s->nUnit && s->creatureKinds < 11; i++) {
		int t = s->unit[i].type;
		if (simIsVehicle(t) || s->stats[t].group != 11 || t == 2 || t == 4 || t == 6 || t == 8 || t == 9) continue;
		for (k = 0; k < s->creatureKinds && s->creatureKind[k] != t; k++) ;
		if (k == s->creatureKinds) s->creatureKind[s->creatureKinds++] = (uint8_t)t;
	}
}

/* Drones (WW.EXE 0x45d7d4-0x45e4fc). Any order sends a drone on the ground off at the square, no
 * further than 48 squares (the attack drone) or 96 (the scout) on the longer axis; it leaves the
 * map's squares and can't be hurt from then on. It takes off (frames 2-9 of its ground set, 2 a
 * stage), flies a square every DRONE_SQ steps over everything, the attack drone straight, the
 * scout by three waypoints; the attack drone dives and blows up at the end, the scout hovers for
 * its fuel (240 steps at the slowest game speeds, 120 at the usual: we take 120) and falls. */
#define DRONE_SQ 4                       /* steps a square (assumed: WW.EXE's two updates a square, the rate not found) */
#define DRONE_FUEL 120
static int launch(Sim *s, Unit *u, int tx, int ty)
{
	World *w = s->world;
	int scout = u->type == SIM_DRONE + 1, far = scout ? 96 : 48, dx = tx - u->sx, dy = ty - u->sy, m = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
	if (u->state != UNIT_ALIVE || !simIsDrone(u->type)) return SIM_CANNOT;
	if (m > far) { dx = dx * far / m; dy = dy * far / m; }
	tx = u->sx + dx; ty = u->sy + dy;
	tx = tx < 0 ? 0 : tx >= w->gw ? w->gw - 1 : tx;
	ty = ty < 0 ? 0 : ty >= w->gh ? w->gh - 1 : ty;
	if (scout && m > 3) {                                  /* the zig-zag: off to either side at a third and two thirds (the shape assumed) */
		int px = -(ty - u->sy) / 4, py = (tx - u->sx) / 4, k;
		u->wayX[0] = (int16_t)(u->sx + (tx - u->sx) / 3 + px); u->wayY[0] = (int16_t)(u->sy + (ty - u->sy) / 3 + py);
		u->wayX[1] = (int16_t)(u->sx + 2 * (tx - u->sx) / 3 - px); u->wayY[1] = (int16_t)(u->sy + 2 * (ty - u->sy) / 3 - py);
		for (k = 0; k < 2; k++) {
			u->wayX[k] = (int16_t)(u->wayX[k] < 0 ? 0 : u->wayX[k] >= w->gw ? w->gw - 1 : u->wayX[k]);
			u->wayY[k] = (int16_t)(u->wayY[k] < 0 ? 0 : u->wayY[k] >= w->gh ? w->gh - 1 : u->wayY[k]);
		}
		u->wayX[2] = (int16_t)tx; u->wayY[2] = (int16_t)ty; u->nway = 3;
	} else { u->wayX[2] = (int16_t)tx; u->wayY[2] = (int16_t)ty; u->nway = 1; }
	letGo(s, u->sy * w->gw + u->sx, (uint16_t)(u - s->unit + 1));
	u->state = UNIT_FLYING; u->fly = 1; u->flyT = 0; u->selected = 0; u->npath = 0; u->nx = u->ny = -1;
	w->thing[u->thing].frame = 2;
	event(s, SIM_EV_DRONE, scout ? 108 : 107, u->x, u->y);  /* WW.EXE 0x8002006c, 0x8002006b */
	return 0;
}

/* The blast (WW.EXE 0x45df5c): everything on the drone's square takes low+1 .. high, everything in
 * the 5 x 5 round it (that square too) half a roll, units less their armour, at least 1; every
 * side's, the attack drone 10 .. 50, the scout 1 .. 12 and 1 .. 5. A building is hit once however
 * many of its squares are in the blast (ours: not checked). */
static void blast(Sim *s, Unit *d)
{
	World *w = s->world;
	int scout = d->type == SIM_DRONE + 1, lo = scout ? 1 : 10, hi = scout ? 12 : 50, lo2 = scout ? 1 : 10, hi2 = scout ? 5 : 50;
	int x = d->sx, y = d->sy, i, k;
	for (i = 0; i < s->nUnit; i++) {
		Unit *v = &s->unit[i];
		int dmg = 0, arm;
		if (v->state != UNIT_ALIVE || abs(v->sx - x) > 2 || abs(v->sy - y) > 2) continue;
		arm = simIsVehicle(v->type) || simIsDrone(v->type) ? 0 : s->stats[v->type].armour;
		if (v->sx == x && v->sy == y) { int h = lo + 1 + (int)rnd(s, (uint32_t)(hi - lo)) - arm; dmg += h < 1 ? 1 : h; }
		{ int h = (lo2 + 1 + (int)rnd(s, (uint32_t)(hi2 - lo2))) / 2 - arm; dmg += h < 1 ? 1 : h; }
		hurt(s, d, v, dmg);
	}
	for (k = 0; k < (int)w->nThing; k++) {
		const Thing *t = &w->thing[k];
		int bx = t->x / WORLD_SQ, by = t->y / WORLD_SQ, bw = 1, bh = 1, dmg;
		if ((t->kind != THING_BUILDING && !isWall(t)) || !s->bhp[k]) continue;
		if (t->kind == THING_BUILDING && t->type < SIM_BUILDING_TYPES) { bw = s->bstats[t->type].w; bh = s->bstats[t->type].h; }
		if (bx > x + 2 || by > y + 2 || bx + bw - 1 < x - 2 || by + bh - 1 < y - 2) continue;
		dmg = (lo2 + 1 + (int)rnd(s, (uint32_t)(hi2 - lo2))) / 2;
		if (x >= bx && y >= by && x < bx + bw && y < by + bh) dmg += lo + 1 + (int)rnd(s, (uint32_t)(hi - lo));
		hurtBuilding(s, d, k, dmg < 1 ? 1 : dmg);
	}
}

static void droneStep(Sim *s, Unit *u)
{
	World *w = s->world;
	Thing *t = &w->thing[u->thing];
	int scout = u->type == SIM_DRONE + 1;
	u->flyT++;
	switch (u->fly) {
	case 1:                                                /* taking off: 2 frames a stage to 9 (a stage 2 steps, assumed) */
		if (u->flyT % 2) return;
		if (t->frame + 2 <= 9) { t->frame = (uint16_t)(t->frame + 2); return; }
		{ const D3gr *set = worldSet(w, 0, scout ? 109 : 108); if (set) t->set = set; }
		t->frame = 0; u->fly = 2; u->flyT = 0;
		return;
	case 2: {                                              /* flying, a straight line to each waypoint */
		int k = 3 - u->nway, tx = u->wayX[k], ty = u->wayY[k], dx, dy;
		int32_t gx, gy, step = (WORLD_SQ << 8) / DRONE_SQ;
		gx = (tx * WORLD_SQ) << 8; gy = (ty * WORLD_SQ) << 8;
		dx = gx > u->x ? 1 : gx < u->x ? -1 : 0; dy = gy > u->y ? 1 : gy < u->y ? -1 : 0;
		if (dx || dy) u->facing = (uint8_t)facingOf(dx, dy);
		u->x += dx * (abs(gx - u->x) < step ? abs(gx - u->x) : step);
		u->y += dy * (abs(gy - u->y) < step ? abs(gy - u->y) : step);
		u->sx = (int16_t)((u->x >> 8) / WORLD_SQ); u->sy = (int16_t)((u->y >> 8) / WORLD_SQ);
		t->x = u->x >> 8; t->y = u->y >> 8;
		if (u->x != gx || u->y != gy) return;
		if (--u->nway) return;
		event(s, SIM_EV_DRONE, scout ? 110 : 109, u->x, u->y);   /* arrived: 0x8002006e, 0x8002006d */
		u->fly = scout ? 3 : 4; u->flyT = 0;
		return;
	}
	case 3:                                                /* the scout hovers until its fuel is gone */
		if (u->flyT < DRONE_FUEL) return;
		u->fly = 4; u->flyT = 0;
		return;
	case 4:                                                /* diving or falling: the blast set, then the blast */
		if (u->flyT == 1) {
			const D3gr *set = worldSet(w, 0, scout ? 111 : 110);
			if (set) { t->set = set; t->frame = 0; }
			event(s, SIM_EV_DRONE, scout ? 112 : 111, u->x, u->y);   /* 0x80020070, 0x8002006f */
			return;
		}
		if (u->flyT % 2 == 0 && t->set && t->frame + 1 < t->set->count && t->frame < 3) { t->frame++; return; }
		if (u->flyT < 8) return;
		blast(s, u);
		u->state = UNIT_DEAD; u->hp = 0; t->hidden = 1;
		return;
	}
}

/* War Wind's Ferry (WW.EXE 0x43e314, each step; it takes no orders, 0x429028 and 0x44ce00): it
 * sails straight its own way, riders or not, until the square just ahead of the four it holds,
 * on its top left square's line, has a dock on it (a piece of class 5 type 5): two squares on
 * sailing east or south, one sailing north or west. There it lies 0x70 steps with its way turned
 * round (0x426ef8), and sails back. Its riders get out at the dock (the help); a Ferry nobody is
 * left in belongs to nobody again (0x43bebc). One that finds no dock ahead or cannot get on
 * (the ground, or somebody on one of the four squares ahead) turns round and waits the same. */
static int ferryDock(const World *w, int x, int y)
{
	int i;
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		if (t->kind == THING_WALL && t->type == 5 && !t->hidden && t->x / WORLD_SQ == x && t->y / WORLD_SQ == y) return 1;
	}
	return 0;
}

static int ferryAhead(const World *w, const Unit *u, int d)   /* squares to the next dock that way, 0 none */
{
	int k, dx = d == 2 ? 1 : d == 6 ? -1 : 0, dy = d == 0 ? -1 : d == 4 ? 1 : 0;
	for (k = 1; k < w->gw; k++) {
		int x = u->sx + dx * k, y = u->sy + dy * k;
		if (x < 0 || y < 0 || x >= w->gw || y >= w->gh) return 0;
		if (ferryDock(w, x, y)) return k;
	}
	return 0;
}

static void ferries(Sim *s)
{
	World *w = s->world;
	int i;
	if (rules2) return;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		int d, dx, dy, k, off, tx = -1, ty = -1;
		if (!u->ferry || u->state != UNIT_ALIVE) continue;
		if (u->ferryWait) { u->ferryWait--; continue; }
		if (u->nx >= 0 || u->npath) continue;               /* under way */
		d = u->ferry - 1;
		if (!ferryAhead(w, u, d) && !ferryAhead(w, u, (d + 4) & 7) && (ferryAhead(w, u, (d + 2) & 7) || ferryAhead(w, u, (d + 6) & 7)))
			d = ferryAhead(w, u, (d + 2) & 7) ? (d + 2) & 7 : (d + 6) & 7;   /* no dock along its way but across it: the docks say which way it runs (its map frame did not, on Shama'Li 3) */
		u->ferry = (uint8_t)(d + 1);
		dx = d == 2 ? 1 : d == 6 ? -1 : 0; dy = d == 0 ? -1 : d == 4 ? 1 : 0;
		off = d == 2 || d == 4 ? 2 : 1;                      /* how far ahead of its top left square the square past its four is */
		for (k = 1; k < w->gw && tx < 0; k++) {               /* the next dock ahead, and the last place before it where it fits */
			int x = u->sx + dx * k, y = u->sy + dy * k, j;
			if (x < 0 || y < 0 || x >= w->gw || y >= w->gh) break;
			if (!ferryDock(w, x, y)) continue;
			for (j = k >= off ? k - off : 0; j >= 0 && tx < 0; j--) if (j == 0 || canStand(w, u, u->sx + dx * j, u->sy + dy * j)) { tx = u->sx + dx * j; ty = u->sy + dy * j; }
		}
		if (tx >= 0 && (tx != u->sx || ty != u->sy) && canStand(w, u, u->sx + dx, u->sy + dy) && !otherOn(s, u, u->sx + dx, u->sy + dy)) {   /* the way ahead free (0x43cae4 before each step) */
			findPath(s, u, u->sx, u->sy, tx, ty, 0);
			if (u->npath) continue;
		}
		if (tx == u->sx && ty == u->sy && simPassengers(u)) {   /* docked: everybody out */
			unloadAll(s, u);
			if (!simPassengers(u)) { u->owner = 0; w->thing[u->thing].owner = 0; }
		}
		u->ferry = (uint8_t)(1 + ((d + 4) & 7));             /* round, and lie a while */
		u->ferryWait = FERRY_WAIT;
	}
}

void simStep(Sim *s)
{
	int i;
	fieldForget();                                      /* the kept search is for one step's orders */
	stepPops = 0;
	findStealth(s);
	if (!rules2) { winOver(s); ferries(s); }
	else if (s->tick % 4 == 0) rescue2(s);
	if (rules2 && s->tick == 0 && !s->food)                 /* without Use Food the game takes the Supplies off the map (0x40c9f0) */
		for (i = 0; i < s->world->nThing; i++)
			if (s->item[i] == ITEM2_SUPPLIES + 1 && s->world->thing[i].kind == THING_FEATURE) { s->item[i] = 0; s->world->thing[i].kind = THING_GONE; }
	if (s->nTrig) runTriggers(s);
	if (rules2) clouds(s); else wildlife(s);
	scriptUnits(s);
	if (rules2) stances2(s);
	if (rules2 && s->mission2 == 23 && !s->phase2) turn23(s);
	if (rules2 && (s->mission2 == 24 || s->mission2 == 28)) routes2(s);
	if (rules2) roam2(s);                                   /* map 18's scattered units and the player's explorers */
	if (!s->creaturesListed) listCreatures(s);
	meteors(s);
	if (rules2) { supplies2(s); labs2(s); }
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		Thing *t = &s->world->thing[u->thing];
		if (u->state == UNIT_DEAD || u->state == UNIT_ABOARD || u->state == UNIT_WRECK) continue;
		if (u->state == UNIT_FLYING) { droneStep(s, u); continue; }
		if (u->state == UNIT_DYING) {
			if (!rules2 && u->type == 2 && t->set && t->set->count == 8) {   /* the Countenance sinks back into its growth: its pictures backwards from the face, then gone (seen in the original 2026-12-31, Lowland Peaks, shot dead by a Rogue: seven pictures in about 1.8 s) */
				if (++u->dead > 7 * FACE_STEP) { u->state = UNIT_DEAD; t->hidden = 1; }
				else t->frame = (uint16_t)(6 - (u->dead - 1) / FACE_STEP);
				continue;
			}
			if (!u->animates || ++u->dead >= BODY_STEPS) { u->state = UNIT_DEAD; t->hidden = 1; continue; }
			setFrame(s, u);
			continue;
		}
		if (!rules2 && isCloud(s, u)) { cloudStep(s, u); t->x = u->x >> 8; t->y = u->y >> 8; setFrame(s, u); continue; }
		if (!rules2 && (u->screamUntil || (u->ring == 2 && !simIsVehicle(u->type)))) { setFrame(s, u); continue; }   /* a screaming Fledgling stands (0x439cd9); an engine within two squares of an Ionic Brakus does nothing at all (0x4394f5: its whole update is skipped) */
		if (rules2 && fly2(s, u)) { setFrame(s, u); continue; }   /* taking off or landing: nothing else meanwhile */
		if (rules2 && burrow2(s, u)) { setFrame(s, u); continue; }   /* going under or coming up: the same */
		if (rules2 && (u->fx2 & FX2_EARTH) && u->nx < 0) stopAll2(u);   /* a tree does nothing, whatever it was told (0x40b420 skips it) */
		if (spellEffects(s, u)) { if (u->state != UNIT_ALIVE) continue; }
		else {
			if (u->cast) { if (rules2) cast2(s, u); else castStep(s, u); }
			if (!u->afraidUntil) fight(s, u);
		}
		if (u->wayN && u->state == UNIT_ALIVE && (s->tick & 7) == 0) wayStep(s, u);
		if (!u->dormant && !u->waking && u->state == UNIT_ALIVE) {
			int ox = u->sx, oy = u->sy;
			if (!(u->ring && simIsVehicle(u->type) && (u->ring == 2 || s->tick % 6))) moveUnit(s, u);   /* within two it does not move at all, but its step's end, where it fights, still runs (0x43f0ef) */   /* a vehicle three to five squares from an Ionic Brakus moves one step in six (0x43e9db) */
			if (u->sx != ox || u->sy != oy) { mineCheck(s, u); if (u->state == UNIT_ALIVE) pickUp(s, u); }   /* stepped onto a new square */
		}
		if (rules2 ? s->tick % SIM_HZ == 0 && s->stats[u->type].cls == 1 && u->mana < s->stats[u->type].mana   /* 0x489ee0: one a second, beings only */
		           : s->tick % MANA_EVERY == 0 && u->mana < s->stats[u->type].mana) u->mana++;
		if (u->fx2 && u->state == UNIT_ALIVE) effects2(s, u);
		if ((u->bio & SIM_BIO_RESILIENCE) && s->tick % REGEN_EVERY == 0 && u->hp < s->stats[u->type].hp) u->hp++;
		t->x = u->x >> 8; t->y = u->y >> 8;
		setFrame(s, u);
		if (simIsVehicle(u->type)) {                      /* its passengers go where it goes */
			int j;
			for (j = 0; j < SIM_CARGO; j++)
				if (u->cargo[j]) { Unit *p = &s->unit[u->cargo[j] - 1]; p->sx = u->sx; p->sy = u->sy; p->x = u->x; p->y = u->y; }
		}
	}
	flyShots(s);
	for (i = 0; i < SIM_MAXEYES; i++) if (s->eye[i].owner && s->tick >= s->eye[i].until) s->eye[i].owner = 0;
	buildSites(s);
	inns(s);
	if (s->tick % 6 == 0) {                                  /* finished buildings: open while anyone is inside (seen) */
		World *w = s->world; int j;
		for (i = 0; i < w->nThing; i++) {
			Thing *t = &w->thing[i];
			const BuildingStats *b;
			int x0, y0, inside = 0;
			if (t->kind != THING_BUILDING || t->type >= RACE_BUILDINGS || !finished(s, i)) continue;
			if (t->set && t->set->count < 4) { t->frame = 0; continue; }   /* a site still drawn as rubble: one picture */
			b = &s->bstats[t->type]; x0 = t->x / WORLD_SQ; y0 = t->y / WORLD_SQ;
			for (j = 0; j < s->nUnit && !inside; j++) {
				const Unit *v = &s->unit[j];
				inside = v->state == UNIT_ALIVE && v->sx >= x0 && v->sy >= y0 && v->sx < x0 + b->w && v->sy < y0 + b->h;
			}
			t->frame = (inside ? 0 : 1) + (s->bhp[i] <= b->hp / 2 ? 2 : 0);   /* damaged at half or less (WW.EXE) */
		}
	}
	if (rules2 ? s->tick % 15 == 0 || s->tick % 15 == 8 : s->tick % 4 == 0)   /* offensive walls: 2-7 to anyone not the wall's owner standing on one, every 4th step (WW.EXE); War Wind II's fence the same, every 4th of its 16 steps a second (0x432a70) */
		for (i = 0; i < s->nUnit; i++) {
			Unit *u = &s->unit[i];
			int k;
			if (u->state != UNIT_ALIVE || !(s->world->ground[u->sy * s->world->gw + u->sx] & GROUND_OFFWALL)) continue;
			if (rules2) {                                     /* less its armour, as 0x44fb30 is asked to */
				int dmg;
				if (u->amphib == 2 || (k = pieceAt2(s->world, u->sx, u->sy, WW2_FENCE)) < 0 || !fenceHurts2(s, s->world->thing[k].owner, u->owner)) continue;
				dmg = 2 + (int)rnd(s, 6) - simArmour2(s, u);
				hurt(s, NULL, u, dmg > 0 ? dmg : 0);
				continue;
			}
			if ((k = pieceAt(s->world, u->sx, u->sy)) < 0 || simAllied(s, s->world->thing[k].owner, u->owner)) continue;   /* an ally's offensive wall spares it (assumed) */
			hurt(s, NULL, u, 2 + (int)rnd(s, 6));
		}
	if (rules2) { fuses2(s); if ((s->tick & 15) == 0) alarms2(s); }
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (u->state != UNIT_ALIVE || !u->job) continue;
		if (u->job == JOB_LEARN) learn(s, u);
		else if (u->job == JOB_REPAIR) { if (rules2) repair2(s, u); else repair(s, u); }
		else if (u->job == JOB_LAY) { if (rules2) lay2(s, u); else lay(s, u); }
		else if (u->job == JOB_VEHICLE) { if (rules2) make2(s, u); else makeVehicle(s, u); }
		else if (u->job == JOB_UPGRADE || u->job == JOB_TREAT) bioWork(s, u);
		else if (u->job == JOB_TAKE) take(s, u);
		else if (u->job == JOB_BOARD) board(s, u);
		else if (u->job == JOB_UNLOAD) unload2(s, u);
		else if (u->job == JOB_PACIFY || u->job == JOB_MOUNT) animal2(s, u);
		else if (u->job == JOB_HIRE) hire2(s, u);
		else if (u->job == JOB_USE) use2(s, u);
		else if (u->job == JOB_BUTANIUM) workbot2(s, u);
		else if (u->job == JOB_EXTEND) extend2(s, u);
		else if (u->job == JOB_TRAIN || u->job == JOB_RESEARCH) study(s, u); else work(s, u);
	}
	for (i = 0; i < s->nUnit; i++) {                         /* out of a building it was inside */
		Unit *u = &s->unit[i];
		if (u->entering && u->in[2] && u->sx >= u->in[0] && u->sy >= u->in[1] && u->sx < u->in[2] && u->sy < u->in[3] && !u->npath) u->entering = 0;   /* in */
		if (u->in[2] && !u->entering && !inFootprint(u, u->sx, u->sy) && (u->nx < 0 || !inFootprint(u, u->nx, u->ny))) {
			int k, back = 0;                                /* out, unless its path leads back in */
			for (k = 0; k < u->npath && !back; k++) back = inFootprint(u, u->path[k][0], u->path[k][1]);
			if (!back && !(!rules2 && u->job == JOB_TRAIN)) u->in[2] = 0;   /* a trainee held up at the door keeps its building: study() tries again (it forgot, gave up and lost its price) */
		}
		if (u->out[2] && !(u->sx >= u->out[0] && u->sy >= u->out[1] && u->sx < u->out[2] && u->sy < u->out[3]) &&
		    (u->nx < 0 || !(u->nx >= u->out[0] && u->ny >= u->out[1] && u->nx < u->out[2] && u->ny < u->out[3]))) u->out[2] = 0;
	}
	s->tick++;
}

/* ---- the sidebar's lists ---- */

int simInnList(const Sim *s, int owner, uint8_t *rank, int max)
{
	int i, n = 0;
	for (i = 0; i < s->nUnit && n < max; i++)
		if (s->unit[i].owner == owner && s->unit[i].recruit && s->unit[i].state == UNIT_ALIVE) rank[n++] = s->stats[s->unit[i].type].group;
	return n;
}

int simProjects(const Sim *s, int owner, int *unit, int *done, int *of, int max)
{
	int i, n = 0;
	for (i = 0; i < s->nUnit && n < max; i++) {
		const Unit *u = &s->unit[i];
		long d = -1, t = 1;
		if (u->owner != owner || u->state != UNIT_ALIVE || u->recruit) continue;
		if (u->job == JOB_TRAIN) { d = u->jobt; t = TRAIN_STEPS; }
		else if (u->job == JOB_RESEARCH) { d = u->jobt; t = RESEARCH_STEPS; }
		else if (u->job == JOB_UPGRADE) { d = u->jobt; t = s->upgradeSteps ? s->upgradeSteps : 1; }
		else if (u->job == JOB_VEHICLE && rules2) { if (!u->making || simMakeKind2(s, u->vehType) < 0) continue; d = s->unit[u->making - 1].hp; t = s->stats[u->vehType].hp; }
		else if (u->job == JOB_VEHICLE) { d = u->jobt; t = (s->stats[SIM_VEHICLE + u->vehType].hp / 2) * (WORK_SWING + 1); }
		else if (u->site && s->site[u->site - 1].state == SITE_RISING) { d = (long)s->site[u->site - 1].work; t = (long)s->bstats[s->site[u->site - 1].type].need; }
		if (d < 0) continue;
		if (t < 1) t = 1;
		unit[n] = i; done[n] = (int)(d > t ? t : d); of[n] = (int)t; n++;
	}
	return n;
}

/* ---- way points and the group move (WW.EXE, docs/formats.md) ---- */

static int ordered(const Unit *u, int owner) { return u->selected && u->owner == owner && u->state == UNIT_ALIVE && !u->recruit; }

int simWayLimit(const Sim *s, int owner)
{
	int i, best = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int g, n;
		if (!ordered(u, owner)) continue;
		if (rules2) return 4;                                 /* War Wind II: four for every type (0x472c20: five squares with the start) */
		g = s->stats[u->type].group;
		n = g == 1 || g == 5 || g == 6 ? 4 : g == 4 || (g >= 7 && g <= 10) || g == 12 || simIsVehicle(u->type) ? 3 : 2;
		if (n > best) best = n;
	}
	return best;
}

int simWayCheck(const Sim *s, int owner)
{
	int i, n = 0;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		if (!ordered(u, owner)) continue;
		if (rules2) {                                        /* War Wind II (0x472c80, 0x472bf0): beings and vehicles, none on its way, sixteen at most */
			if ((s->stats[u->type].cls != 1 && s->stats[u->type].cls != 2) || !s->stats[u->type].speed) return SIM_WAY_TYPES;
			if (u->npath || u->nx >= 0) return SIM_WAY_MOVING;
			if (++n > 16) return SIM_WAY_MANY;
			continue;
		}
		if (simIsDrone(u->type) || s->stats[u->type].group == 11) return SIM_WAY_TYPES;   /* (which types the original refuses was not read: ours, drones and creatures) */
		if (u->npath || u->nx >= 0) return SIM_WAY_MOVING;
		n++;
	}
	return n > (rules2 ? 16 : 4) ? SIM_WAY_MANY : n ? 0 : SIM_WAY_TYPES;
}

int simOrderWay(Sim *s, int owner, const int16_t (*pts)[2], int n, int loop)
{
	int i, k, r = simWayCheck(s, owner), limit = simWayLimit(s, owner);
	if (r) return r;
	if (n < 1) return 0;
	if (n > limit) n = limit;
	for (k = 1; k < n; k++) {
		long dx = pts[k][0] - pts[k - 1][0], dy = pts[k][1] - pts[k - 1][1];
		if (dx * dx + dy * dy > 50L * 50) return SIM_WAY_FAR;
	}
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		if (!ordered(u, owner)) continue;
		u->target = 0; u->targetB = 0; u->site = 0; u->job = JOB_NONE; u->cast = 0; u->close = 0; u->npath = 0;
		for (k = 0; k < n; k++) { u->way[k][0] = pts[k][0]; u->way[k][1] = pts[k][1]; }
		u->wayN = (uint8_t)n; u->wayAt = 0; u->wayLoop = (uint8_t)(loop != 0); unroam(u);
		if (loop) { u->way[n - 1][0] = u->sx; u->way[n - 1][1] = u->sy; }   /* a patrol ends where each began */
	}
	return 0;
}

/* A unit with way points and nothing else to do heads for the next one; a patrol starts over. */
static void wayStep(Sim *s, Unit *u)
{
	int gx, gy;
	if (u->job != JOB_NONE || u->site || u->cast) { u->wayN = 0; unroam(u); return; }
	if (u->target || u->targetB || u->npath || u->nx >= 0 || u->swing) return;
	if (u->wayAt >= u->wayN) {
		if (!u->wayLoop) { u->wayN = 0; unroam(u); return; }
		u->wayAt = 0;
	}
	gx = u->way[u->wayAt][0]; gy = u->way[u->wayAt][1]; u->wayAt++;
	if (gx != u->sx || gy != u->sy) findPath(s, u, u->sx, u->sy, gx, gy, 0);
}

int simOrderFormation(Sim *s, int owner, int tx, int ty, int anchor, int *allowed, int *had)
{
	World *w = s->world;
	int i, lead = 0, adv = 0, n = 0, room, ax, ay, bd = 1 << 30;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int g;
		if (!ordered(u, owner)) continue;
		g = s->stats[u->type].group; n++;
		lead += g == 1; adv += g == 6 || g == 8;
	}
	if (!lead && !adv) return SIM_FORM_NONE;
	room = 4 * adv + 3 * lead;
	if (allowed) *allowed = room;
	if (had) *had = n;
	for (i = s->nUnit - 1; i >= 0 && n > room; i--) {        /* too many: the others leave the selection */
		Unit *u = &s->unit[i];
		int g = s->stats[u->type].group;
		if (!ordered(u, owner) || g == 1 || g == 6 || g == 8) continue;
		u->selected = 0; n--;
	}
	if (anchor < 0 || anchor >= s->nUnit || !ordered(&s->unit[anchor], owner))
		for (i = 0, anchor = -1; i < s->nUnit; i++) {          /* the selected unit nearest the place */
			const Unit *u = &s->unit[i];
			int d;
			if (!ordered(u, owner)) continue;
			d = (u->sx - tx) * (u->sx - tx) + (u->sy - ty) * (u->sy - ty);
			if (d < bd) { bd = d; anchor = i; }
		}
	if (anchor < 0) return SIM_FORM_NONE;
	ax = s->unit[anchor].sx; ay = s->unit[anchor].sy;
	for (i = 0; i < s->nUnit; i++) {
		const Unit *u = &s->unit[i];
		int gx, gy;
		if (!ordered(u, owner)) continue;
		gx = tx + u->sx - ax; gy = ty + u->sy - ay;
		gx = gx < 0 ? 0 : gx >= w->gw ? w->gw - 1 : gx; gy = gy < 0 ? 0 : gy >= w->gh ? w->gh - 1 : gy;
		simUnitMove(s, i, gx, gy);
	}
	return 0;
}

/* ---- for the computer players ---- */

int simFinished(const Sim *s, int thing) { return finished(s, thing); }
int simCrying(const Sim *s, const Unit *u)
{
	return !rules2 && u->owner >= 1 && u->owner <= 8 && s->cryUntil[u->owner] > s->tick && simRank(u->type) != 1 && !simIsVehicle(u->type);
}

static int cryFree;
/* The computer's, when its leader itself has to fight: no test of the meter (WW.EXE 0x494830, the
 * group 1 branch), and not while one is on (its player flag 2). */
int simBattleCryLeader(Sim *s, int owner, int unit)
{
	int r;
	if (owner < 1 || owner > 8 || s->cryUntil[owner] > s->tick) return -1;
	cryFree = 1; r = simBattleCry(s, owner, unit); cryFree = 0;
	return r;
}

int simCanBuyInfluence(const Sim *s, int unit)
{
	const Unit *u;
	if (rules2 || unit < 0 || unit >= s->nUnit) return SIM_CANNOT;
	u = &s->unit[unit];
	if (u->state != UNIT_ALIVE || u->owner < 1 || u->owner > 8 || simRank(u->type) != 1 || s->influence[u->owner] >= INFLUENCE_MAX) return SIM_CANNOT;
	return s->resources[u->owner] < INFLUENCE_PRICE ? SIM_NEED_RESOURCES : 0;
}

int simOrderInfluence(Sim *s, int owner, int unit)
{
	int r = simCanBuyInfluence(s, unit);
	if (r) return r;
	if (s->unit[unit].owner != owner) return SIM_CANNOT;
	s->influence[owner] = s->influence[owner] + 1000 > INFLUENCE_MAX ? INFLUENCE_MAX : s->influence[owner] + 1000;
	s->resources[owner] -= INFLUENCE_PRICE;
	return 0;
}

int simBattleCry(Sim *s, int owner, int unit)
{
	int i;
	if (rules2 || owner < 1 || owner > 8 || unit < 0 || unit >= s->nUnit) return -1;
	if (s->unit[unit].owner != owner || s->unit[unit].state != UNIT_ALIVE || simRank(s->unit[unit].type) != 1) return -1;
	if (s->influence[owner] < INFLUENCE_MAX && !cryFree) return SIM_NEED_INFLUENCE;
	s->influence[owner] = 0;
	s->cryUntil[owner] = s->tick + 30 * SIM_HZ;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		int full = s->stats[u->type].hp;
		if (u->state != UNIT_ALIVE || !simCrying(s, u)) continue;
		u->hp = (uint16_t)(u->hp + 10 < full ? u->hp + 10 : u->hp > full ? u->hp : full);
	}
	return 0;
}

int simComplete(const Sim *s, int thing)                 /* built to the end: nobody is still building it */
{
	int j;
	if (!finished(s, thing)) return 0;
	for (j = 0; j < SIM_MAXSITES; j++) if (s->site[j].state == SITE_RISING && s->site[j].thing == thing) return 0;
	return 1;
}
int simStanding2(const Sim *s, int thing)               /* War Wind II: a building up and standing (simFinished counts War Wind 1's only) */
{
	const Thing *t; int j;
	if (thing < 0 || thing >= s->world->nThing) return 0;
	t = &s->world->thing[thing];
	if (t->kind != THING_BUILDING || t->type >= SIM_BUILDING_TYPES || t->hidden || s->bhp[thing] <= 0) return 0;
	for (j = 0; j < SIM_MAXSITES; j++) if (s->site[j].state == SITE_RISING && s->site[j].thing == thing) return 0;
	return 1;
}
int simHasRole(const Sim *s, int owner, int role) { return hasRole(s, owner, role); }
int simCountRank(const Sim *s, int owner, int race, int rank) { return countRank(s, owner, race, rank); }

/* Runs order(owner) with only `unit` selected, then puts every selection back. */
static void alone(Sim *s, int unit, void (*order)(Sim *, int, int, int, int), int a, int b)
{
	int j;
	uint8_t *sel = malloc((size_t)s->nUnit);
	if (!sel) return;
	for (j = 0; j < s->nUnit; j++) { sel[j] = s->unit[j].selected; s->unit[j].selected = j == unit; }
	order(s, s->unit[unit].owner, a, b, unit);
	for (j = 0; j < s->nUnit; j++) s->unit[j].selected = sel[j];
	free(sel);
}

static void doMove(Sim *s, int owner, int x, int y, int unit) { (void)unit; simOrderMove(s, owner, x, y); }
static void doAttack(Sim *s, int owner, int t, int unused, int unit) { (void)unused; (void)unit; simOrderAttack(s, owner, t); }
static int entered;
static void doEnter(Sim *s, int owner, int x, int y, int unit) { (void)unit; entered = simOrderEnter(s, owner, x, y); }

void simUnitMove(Sim *s, int unit, int sx, int sy) { alone(s, unit, doMove, sx, sy); }
void simUnitAttack(Sim *s, int unit, int target) { alone(s, unit, doAttack, target, 0); }
static void doAttackB(Sim *s, int owner, int k, int unused, int unit) { (void)unused; (void)unit; simOrderAttackBuilding(s, owner, k); }
void simUnitAttackBuilding(Sim *s, int unit, int k) { alone(s, unit, doAttackB, k, 0); }
int simUnitEnter(Sim *s, int unit, int sx, int sy) { entered = 0; alone(s, unit, doEnter, sx, sy); return entered; }

/* ---- Items (WW.EXE: the drop and the take code; picking up by walking onto one is assumed) ---- */

int simItemAt(const Sim *s, int sx, int sy)
{
	int i;
	for (i = 0; i < s->world->nThing; i++) {
		const Thing *t = &s->world->thing[i];
		if (s->item[i] && t->kind == THING_FEATURE && t->x / WORLD_SQ == sx && t->y / WORLD_SQ == sy && !fused2(s, i)) return i;
	}
	return -1;
}

int simFreeSlots(const Sim *s, const Unit *u)
{
	if (rules2) { int f = (s->stats[u->type].cls == 1 ? s->stats[u->type].carry : 0) - u->loads - (u->item[0] != 0) - (u->item[1] != 0) - (u->item[2] != 0) - (u->item[3] != 0); return f < 0 ? 0 : f; }
	int g = s->stats[u->type].group, slots = (g == 2 || g == 3 || (!rules2 && (u->type == 32 || u->type == 57)) || (u->bio & SIM_BIO_STRENGTH)) ? SIM_LOADS : 1;   /* workers, the Prime Maker and Tywald carry 2, others 1, 2 with Strength (WW.EXE) */
	int n = slots - u->loads - (u->item[0] != 0) - (u->item[1] != 0);
	return n < 0 ? 0 : n;
}

int simOrderTake(Sim *s, int owner, int ui, int k)
{
	Unit *u;
	if (ui < 0 || ui >= s->nUnit || k < 0 || k >= s->world->nThing || !s->item[k] || s->world->thing[k].kind != THING_FEATURE) return -1;
	u = &s->unit[ui];
	if (u->owner != owner || u->state != UNIT_ALIVE || u->recruit || s->stats[u->type].group == 11 || simFreeSlots(s, u) <= 0) return -1;
	u->target = 0; u->targetB = 0; u->site = 0; u->cast = 0;
	u->job = JOB_TAKE; u->takeT = (uint16_t)(k + 1); u->tries = 0;
	{
		int tx, ty;
		takeSpot(s, u, s->world->thing[k].x / WORLD_SQ, s->world->thing[k].y / WORLD_SQ, &tx, &ty);
		moveOne(s, ui, tx, ty);
	}
	return 0;
}

/* An item stored in a building (the Eaggra 2 depot's weapons): taken by a unit standing next to
 * the building's footprint (assumed; how the original lets them out is not known). */
static int besideStore(const Sim *s, const Unit *u, int x, int y)
{
	int i;
	for (i = 0; i < s->world->nThing; i++) {
		const Thing *t = &s->world->thing[i];
		int x0, y0, x1, y1;
		if (t->kind != THING_BUILDING || t->type >= SIM_BUILDING_TYPES) continue;
		x0 = t->x / WORLD_SQ; y0 = t->y / WORLD_SQ; x1 = x0 + s->bstats[t->type].w; y1 = y0 + s->bstats[t->type].h;
		if (x < x0 || y < y0 || x >= x1 || y >= y1) continue;
		return u->sx >= x0 - 1 && u->sy >= y0 - 1 && u->sx <= x1 && u->sy <= y1;
	}
	return 0;
}

/* Where to walk to take the item on (x, y): the square itself if open, else the open square next
 * to it, or to the building it is stored in, nearest the unit. */
static void takeSpot(const Sim *s, const Unit *u, int x, int y, int *tx, int *ty)
{
	const World *w = s->world;
	int i, x0 = x, y0 = y, x1 = x + 1, y1 = y + 1, best = 1 << 30, cx, cy;
	*tx = x; *ty = y;
	if (!w->blocked[y * w->gw + x]) return;
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		int bx, by;
		if (t->kind != THING_BUILDING || t->type >= SIM_BUILDING_TYPES) continue;
		bx = t->x / WORLD_SQ; by = t->y / WORLD_SQ;
		if (x >= bx && y >= by && x < bx + s->bstats[t->type].w && y < by + s->bstats[t->type].h) {
			x0 = bx; y0 = by; x1 = bx + s->bstats[t->type].w; y1 = by + s->bstats[t->type].h; break;
		}
	}
	for (cy = y0 - 1; cy <= y1; cy++)
		for (cx = x0 - 1; cx <= x1; cx++) {
			int d;
			if ((cx >= x0 && cx < x1 && cy >= y0 && cy < y1) || cx < 0 || cy < 0 || cx >= w->gw || cy >= w->gh || w->blocked[cy * w->gw + cx]) continue;
			d = abs(cx - u->sx) + abs(cy - u->sy);
			if (d < best) { best = d; *tx = cx; *ty = cy; }
		}
}

static void take(Sim *s, Unit *u)
{
	int k = u->takeT - 1, x, y, j;
	Thing *t;
	if (k < 0 || k >= s->world->nThing || s->world->thing[k].kind != THING_FEATURE || !s->item[k] || simFreeSlots(s, u) <= 0) { u->job = JOB_NONE; u->takeT = 0; return; }
	t = &s->world->thing[k];
	x = t->x / WORLD_SQ; y = t->y / WORLD_SQ;
	if (u->nx >= 0 || u->npath) return;                      /* still walking */
	if ((abs(u->sx - x) > 1 || abs(u->sy - y) > 1) && !besideStore(s, u, x, y)) {   /* short of it */
		int tx, ty;
		if (++u->tries > 3) { u->job = JOB_NONE; u->takeT = 0; return; }
		takeSpot(s, u, x, y, &tx, &ty);
		moveOne(s, (int)(u - s->unit), tx, ty);
		return;
	}
	j = u->item[0] ? 1 : 0;                                  /* into the first free slot */
	u->item[j] = (uint16_t)(k + 1);
	t->kind = THING_GONE;
	event(s, SIM_EV_PICKUP, (int)(u - s->unit), u->x, u->y);
	u->job = JOB_NONE; u->takeT = 0;
}

/* Puts item k down on (sx, sy) or the nearest square round it with no item and nothing solid,
 * searching outwards (WW.EXE tries the eight squares round the unit, from where it faces). */
static int putDown(Sim *s, int k, int sx, int sy, int facing)
{
	World *w = s->world;
	int r, d;
	for (r = 0; r <= 3; r++)
		for (d = 0; d < (r ? 8 * r : 1); d++) {
			static const int8_t dx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, dy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
			int x, y;
			if (!r) { x = sx; y = sy; }
			else if (r == 1) { int f = (facing + d) & 7; x = sx + dx[f]; y = sy + dy[f]; }
			else {                                       /* round the ring of radius r */
				int side = d / (2 * r), off = d % (2 * r);
				static const int8_t ox[4] = { -1, 1, 1, -1 }, oy[4] = { -1, -1, 1, 1 }, mx[4] = { 1, 0, -1, 0 }, my[4] = { 0, 1, 0, -1 };
				x = sx + ox[side] * r + mx[side] * off; y = sy + oy[side] * r + my[side] * off;
			}
			if (x < 0 || y < 0 || x >= w->gw || y >= w->gh || w->blocked[y * w->gw + x] || simItemAt(s, x, y) >= 0) continue;
			w->thing[k].x = x * WORLD_SQ; w->thing[k].y = y * WORLD_SQ;
			w->thing[k].kind = THING_FEATURE;
			return 1;
		}
	return 0;
}

int simOrderDrop(Sim *s, int owner, int ui)
{
	Unit *u; int j;
	if (ui < 0 || ui >= s->nUnit) return -1;
	u = &s->unit[ui];
	if (u->owner != owner || u->state != UNIT_ALIVE) return -1;
	for (j = SIM_SLOTS - 1; j >= 0 && !u->item[j]; j--) ;     /* the last thing taken */
	if (j < 0 || !putDown(s, u->item[j] - 1, u->sx, u->sy, u->facing)) return -1;
	u->item[j] = 0;
	event(s, SIM_EV_DROP, ui, u->x, u->y);
	return 0;
}

/* A new item of `kind` worth `amt`, put down on (x, y) or near it. */
static void newItem(Sim *s, int x, int y, int kind, int amt)
{
	World *w = s->world;
	int t = worldAddThing(w, x, y, THING_GONE, (unsigned)(kind - 3), 0, worldItemSet(w), kind >= 3 ? (unsigned)(kind - 3) : 0);   /* as the map draws items */
	if (t < 0) return;
	s->item[t] = (uint8_t)kind; s->itemAmt[t] = (uint16_t)amt;
	if (!putDown(s, t, x, y, 0)) s->item[t] = 0;
}

/* Picked up by stepping onto it (WW.EXE 0x439439): units of players 1-8, into a free slot. A
 * Research Scroll gives a discovery and a Spell Scroll teaches a mage a spell of its race's, and
 * are used up, if they can; otherwise they are carried like the rest. */
/* War Wind II (0x432a70, 0x4326c0): a being of the person's that comes onto a square where a
 * thing lies takes it into its first free place. (The game: of players 1-8 whose flag 2 is off,
 * taken to be the players a person plays.) Resources are left lying by a unit that is cutting
 * trees; a Medical Kit is good for three uses. */
static void pickUp2(Sim *s, Unit *u)
{
	int k, kind, j;
	if (u->owner < 1 || u->owner > 8 || !simPerson(s, u->owner) || s->stats[u->type].cls != 1 || u->type < 12) return;
	if ((k = simItemAt(s, u->sx, u->sy)) < 0 || simFreeSlots(s, u) <= 0) return;
	kind = s->item[k] - 1;
	if (kind == ITEM2_RESOURCES && u->job == JOB_MINE) return;
	if (kind == ITEM2_SUPPLIES && !s->food) { s->item[k] = 0; s->world->thing[k].kind = THING_GONE; return; }   /* without Use Food there are none (0x40c9f0) */
	if (kind == ITEM2_MEDKIT && (s->itemAmt[k] < 1 || s->itemAmt[k] > 3)) s->itemAmt[k] = 3;
	for (j = 0; j < SIM_SLOTS && u->item[j]; j++) ;
	if (j == SIM_SLOTS) return;
	u->item[j] = (uint16_t)(k + 1);
	s->world->thing[k].kind = THING_GONE;
	event(s, SIM_EV_PICKUP, (int)(u - s->unit), u->x, u->y);
}

static void pickUp(Sim *s, Unit *u)
{
	int k, kind, race = raceOf(u), j;
	if (rules2) { pickUp2(s, u); return; }
	if (u->owner < 1 || u->owner > 8 || u->recruit || simIsVehicle(u->type) || s->stats[u->type].group == 11 || u->illusion) return;
	if ((k = simItemAt(s, u->sx, u->sy)) < 0) return;
	kind = s->item[k];
	if ((kind == ITEM_RESEARCHSCROLL && grantDiscovery(s, u)) ||
	    (kind == ITEM_SPELLSCROLL && s->stats[u->type].mana && race >= 0 && (u->spells |= s->learn[race][rnd(s, 6)].bit))) {
		s->item[k] = 0; s->world->thing[k].kind = THING_GONE;
		event(s, SIM_EV_PICKUP, (int)(u - s->unit), u->x, u->y);
		return;
	}
	if (simFreeSlots(s, u) <= 0) return;
	j = u->item[0] ? 1 : 0;
	u->item[j] = (uint16_t)(k + 1);
	s->world->thing[k].kind = THING_GONE;
	event(s, SIM_EV_PICKUP, (int)(u - s->unit), u->x, u->y);
}

/* "Take resources" (WW.EXE 0x48bf11): a worker inside a finished Courthouse whose owner has any
 * takes 100-999 of them, at most what there is, as a Resources item. No owner or stealth check
 * was found: in one's own it takes one's own out. */
static int inCourthouse(const Sim *s, const Unit *u)
{
	int i;
	for (i = 0; i < s->world->nThing; i++) {
		const Thing *t = &s->world->thing[i];
		if (t->kind == THING_BUILDING && t->type < RACE_BUILDINGS && t->type % 6 == 0 && t->owner >= 1 && t->owner <= 8 && finished(s, i) && insideThing(s, u, i)) return i;
	}
	return -1;
}
int simCanSteal(const Sim *s, int ui)
{
	const Unit *u = &s->unit[ui];
	int g = s->stats[u->type].group, k;
	if (u->state != UNIT_ALIVE || u->recruit || !(g == 2 || g == 3 || (!rules2 && (u->type == 32 || u->type == 57))) || simFreeSlots(s, u) <= 0) return 0;
	return (k = inCourthouse(s, u)) >= 0 && s->resources[s->world->thing[k].owner] > 0;
}
int simOrderSteal(Sim *s, int owner, int ui)
{
	Unit *u = &s->unit[ui];
	int k, victim, j, t; long amt;
	if (u->owner != owner || !simCanSteal(s, ui)) return SIM_CANNOT;
	k = inCourthouse(s, u); victim = s->world->thing[k].owner;
	amt = 100 + (long)rnd(s, 900);
	if (amt > s->resources[victim]) amt = s->resources[victim];
	t = worldAddThing(s->world, u->sx, u->sy, THING_GONE, 0, 0, worldItemSet(s->world), 0);
	if (t < 0) return SIM_CANNOT;
	s->resources[victim] -= amt;
	s->item[t] = ITEM_RESOURCES; s->itemAmt[t] = (uint16_t)amt; s->world->thing[t].hidden = 1;
	j = u->item[0] ? 1 : 0;
	u->item[j] = (uint16_t)(t + 1);
	return 0;
}

static void dropAll(Sim *s, Unit *u)                      /* a fallen unit's items stay where it fell (WW.EXE) */
{
	int j;
	for (j = 0; j < SIM_SLOTS; j++)
		if (u->item[j]) { putDown(s, u->item[j] - 1, u->sx, u->sy, u->facing); u->item[j] = 0; }
}

/* ---- War Wind II: using what is carried (WARWIND2.EXE 0x4712f0: a click on a held thing; the
 * orders 0x49, 0x4a, 0xde, 3 and 4 of 0x43c030; 0x458800, 0x4586c0, 0x458940, 0x458c80,
 * 0x458ad0 and the bombs 0x457890, 0x458350, 0x457fe0, 0x457c30, 0x457430; 0x425e30, 0x425d20,
 * 0x425f40, 0x425fb0 for what only has to be held).
 *
 * Held: Shield Armor is 1 armour each, Rations 1 less eaten each, Work Tools 1 more Construction
 * and Destruction each. Medical Kit: nothing at full life; else a roll of 11-40 is tried, and if
 * that would not fill the unit a second roll is added (ours: never past full; the game's second
 * roll can go over), else it is full; three uses. Rage Potion: blows count double, 5 more
 * armour, the fire delay three quarters, and 250 steps later the unit dies (0x432a70). Teleport
 * Device: to a square the unit could stand on, 1 to 6 squares off (the game's distance is a
 * float cut short: taken as the straight line), for half its life. A bomb or the Poison Potion,
 * in the hands of a unit without the bomb skill, goes off where the unit stands; else the unit
 * walks until the square is within its attack's reach and throws: the thing lies there for 50
 * steps and the thrower's combat time (react x 5 + 5, 0-3 more or less) and goes off (a unit
 * whose attack is of kind 3 sets it off at once). All but the Defoliate Bomb take the square and
 * the eight round it, and everything standing there, friend or foe, the thrower too:
 *   Poison Potion 16-75, half off the middle, armour not counted, and only when the thrower's
 *     type eats (the game's code tests the thrower, its help says the target);
 *   Chemical Bomb 11-100 less armour;  Oil Bomb 26-50, half off the middle, less armour;
 *   Cryo Bomb 6-10 less armour, and a being that lives stands frozen for three of its own
 *     combat times;
 *   Defoliate Bomb: plants gone two squares round; beings whose type has flag 0x80000 take 3-10
 *     on the inner nine squares, armour not counted.
 * A building takes a roll for each of its squares in the blast. A Bonca Fledgling (type 1, as
 * the code has it) that lives through any but the Cryo Bomb is held for 80 steps.
 * Not done: enchanted things (twice the effect), the faster walk of rage, the scorched ground,
 * a teleport into a vehicle, the Fog Device, mines and alarms, a vehicle's or building's armour,
 * what the help says of farms and gardens under a Defoliate Bomb (not in that routine). ---- */

static int held2(const Sim *s, const Unit *u, int kind)   /* how many of a kind it holds */
{
	int j, n = 0;
	if (!rules2) return 0;
	for (j = 0; j < SIM_SLOTS; j++) if (u->item[j] && s->item[u->item[j] - 1] == kind + 1) n++;
	return n;
}

static int fused2(const Sim *s, int thing)               /* thrown and not yet gone off: nobody picks it up */
{
	int f;
	for (f = 0; f < SIM_FUSES; f++) if (s->fuse2[f].thing == thing + 1) return 1;
	return 0;
}

int simArmour2(const Sim *s, const Unit *u)
{
	const UnitStats *st = &s->stats[u->type];
	return st->armour + (st->cls == 1 ? held2(s, u, ITEM2_ARMOUR) : 0) + (u->rage ? 5 : 0);
}

int simItemUse2(const Sim *s, int ui, int slot)
{
	const Unit *u; int k;
	if (!rules2 || ui < 0 || ui >= s->nUnit || slot < 0 || slot >= SIM_SLOTS) return 0;
	u = &s->unit[ui];
	if (u->state != UNIT_ALIVE || !u->item[slot]) return 0;
	k = s->item[u->item[slot] - 1] - 1;
	return k == ITEM2_MEDKIT || k == ITEM2_RAGE ? SIM_USE_NOW : k == ITEM2_POISON || (k >= ITEM2_CHEMICAL && k <= ITEM2_DEFOLIATE) ? SIM_USE_BOMB : k == ITEM2_TELEPORT ? SIM_USE_TELEPORT : 0;
}

static void spend2(Sim *s, Unit *u, int slot)            /* the thing in that place is used up (0x40a360) */
{
	int t = u->item[slot] - 1;
	s->item[t] = 0; s->world->thing[t].kind = THING_GONE; u->item[slot] = 0;
}

static void blast2(Sim *s, int by, int byType, int kind, int cx, int cy)
{
	World *w = s->world;
	Unit *att = by && by <= s->nUnit && s->unit[by - 1].state == UNIT_ALIVE ? &s->unit[by - 1] : NULL;
	int r = kind == ITEM2_DEFOLIATE ? 2 : 1, organic = s->stats[byType].eats > 0, i, x, y;
	event(s, SIM_EV_BLAST, kind, (int32_t)cx * WORLD_SQ << 8, (int32_t)cy * WORLD_SQ << 8);
	puff(s, ((int32_t)cx * WORLD_SQ << 8) + CENTRE, ((int32_t)cy * WORLD_SQ << 8) + CENTRE, 851);   /* the game's effect picture (RES.001 0x353); three of its frames, ours */
	if (kind == ITEM2_DEFOLIATE) {                         /* trees, shrubs and stumps go */
		int any = 0;
		for (y = cy - 2; y <= cy + 2; y++)
			for (x = cx - 2; x <= cx + 2; x++) {
				int k = y * w->gw + x;
				if (x < 0 || y < 0 || x >= w->gw || y >= w->gh || w->plant[k] < 0) continue;
				w->thing[w->plant[k]].hidden = 1; w->ground[k] &= (uint8_t)~GROUND_FOREST; s->left[k] = 0; any = 1;
			}
		if (any) pathsStale();
	}
	for (i = 0; i < s->nUnit; i++) {
		Unit *v = &s->unit[i];
		const UnitStats *d = &s->stats[v->type];
		int ring, dmg = 0, hit = 1;
		if (v->state != UNIT_ALIVE || v->under || abs(v->sx - cx) > r || abs(v->sy - cy) > r) continue;   /* not a Burrower under the ground (assumed) */
		ring = abs(v->sx - cx) > abs(v->sy - cy) ? abs(v->sx - cx) : abs(v->sy - cy);
		switch (kind) {
		case ITEM2_POISON: if (!organic) continue; dmg = (16 + (int)rnd(s, 60)) / (ring ? 2 : 1); break;
		case ITEM2_CHEMICAL: dmg = 11 + (int)rnd(s, 90) - simArmour2(s, v); break;
		case ITEM2_OIL: dmg = (26 + (int)rnd(s, 25)) / (ring ? 2 : 1) - simArmour2(s, v); break;
		case ITEM2_CRYO: dmg = 6 + (int)rnd(s, 5) - simArmour2(s, v); break;
		default:
			if (ring < 2 && d->cls == 1 && (d->flags & 0x80000)) dmg = 3 + (int)rnd(s, 8); else hit = 0;
		}
		if (hit) hurt(s, att, v, dmg > 0 ? dmg : 0);
		if (v->state != UNIT_ALIVE) continue;
		if (kind == ITEM2_CRYO) {
			if (d->cls == 1) {
				int base = d->react * 5 + 5, o = (int)rnd(s, 4), t = rnd(s, 2) ? base + o : base - o;
				v->stunUntil = s->tick + (uint32_t)(t > 0 ? t : 0) * 3;
			}
		} else if (v->type == 1) v->stunUntil = s->tick + 80;
		else if (!hit && att && v->type >= 12) fired2(s, att, v);   /* not hurt, but it answers (0x451700) */
	}
	if (kind == ITEM2_DEFOLIATE) return;
	for (i = 0; i < w->nThing; i++) {                      /* a building: a roll for each of its squares in the blast */
		const Thing *t = &w->thing[i];
		int x0, y0, bx, by2;
		if (isWall(t) && kind != ITEM2_POISON && abs(t->x / WORLD_SQ - cx) <= 1 && abs(t->y / WORLD_SQ - cy) <= 1) {   /* an alarm, a barricade or a fence takes it too (0x44fb30) */
			int mid = t->x / WORLD_SQ == cx && t->y / WORLD_SQ == cy;
			hurtBuilding(s, att, i, kind == ITEM2_CHEMICAL ? 11 + (int)rnd(s, 90) : kind == ITEM2_OIL ? (26 + (int)rnd(s, 25)) / (mid ? 1 : 2) : 6 + (int)rnd(s, 5));
			continue;
		}
		if (t->kind == THING_BRIDGE && kind != ITEM2_POISON) {  /* and a bridge, for each of its squares in the blast */
			for (by2 = t->y / WORLD_SQ; by2 < t->y / WORLD_SQ + 2; by2++)
				for (bx = t->x / WORLD_SQ; bx < t->x / WORLD_SQ + 2; bx++)
					if (abs(bx - cx) <= 1 && abs(by2 - cy) <= 1 && w->thing[i].kind == THING_BRIDGE)
						hurtBridge2(s, att, i, kind == ITEM2_CHEMICAL ? 11 + (int)rnd(s, 90) : kind == ITEM2_OIL ? (26 + (int)rnd(s, 25)) / (bx == cx && by2 == cy ? 1 : 2) : 6 + (int)rnd(s, 5));
			continue;
		}
		if (t->kind != THING_BUILDING || !s->bhp[i] || (kind == ITEM2_POISON && !organic)) continue;
		x0 = t->x / WORLD_SQ; y0 = t->y / WORLD_SQ;
		for (by2 = y0; by2 < y0 + s->bstats[t->type].h && s->bhp[i]; by2++)
			for (bx = x0; bx < x0 + s->bstats[t->type].w && s->bhp[i]; bx++) {
				int mid = bx == cx && by2 == cy;
				if (abs(bx - cx) > 1 || abs(by2 - cy) > 1 || w->thing[i].kind != THING_BUILDING) continue;
				hurtBuilding(s, att, i, kind == ITEM2_POISON ? (16 + (int)rnd(s, 60)) / (mid ? 1 : 2) : kind == ITEM2_CHEMICAL ? 11 + (int)rnd(s, 90) :
				                        kind == ITEM2_OIL ? (26 + (int)rnd(s, 25)) / (mid ? 1 : 2) : 6 + (int)rnd(s, 5));
			}
	}
}

int simOrderUse2(Sim *s, int owner, int ui, int slot, int tx, int ty)
{
	World *w = s->world; Unit *u;
	int how = simItemUse2(s, ui, slot), t, k;
	if (!how) return -1;
	u = &s->unit[ui];
	if (u->owner != owner || u->stunUntil > s->tick) return -1;
	t = u->item[slot] - 1; k = s->item[t] - 1;
	if (k == ITEM2_MEDKIT) {
		int max = s->stats[u->type].hp, a;
		if (u->hp >= max) return -1;
		a = 11 + (int)rnd(s, 30);
		if (u->hp + a < max) { a = u->hp + 11 + (int)rnd(s, 30); u->hp = (uint16_t)(a > max ? max : a); } else u->hp = (uint16_t)max;
		if (s->itemAmt[t] < 1 || s->itemAmt[t] > 3) s->itemAmt[t] = 3;
		if (!--s->itemAmt[t]) spend2(s, u, slot);
		event(s, SIM_EV_USE, ui, u->x, u->y);
		return 0;
	}
	if (k == ITEM2_RAGE) {
		spend2(s, u, slot);
		u->rage = 1; u->diesAt = s->tick + 250;
		event(s, SIM_EV_USE, ui, u->x, u->y);
		return 0;
	}
	if (tx < 0 || ty < 0 || tx >= w->gw || ty >= w->gh) return -1;
	if (k == ITEM2_TELEPORT) {
		int dx = tx - u->sx, dy = ty - u->sy, sq = ty * w->gw + tx;
		if (!(dx | dy) || dx * dx + dy * dy >= 49 || u->in[2]) return -1;
		if (w->blocked[sq] || s->occ[sq] || (w->ground[sq] & (GROUND_FOREST | GROUND_WATER | GROUND_CRYSTAL))) return -1;   /* where it could stand (0x409410; taken as: open land) */
		spend2(s, u, slot);
		u->hp = (uint16_t)(u->hp / 2 > 0 ? u->hp / 2 : 1);
		release(s, u);
		u->sx = (int16_t)tx; u->sy = (int16_t)ty; u->nx = u->ny = -1; u->npath = 0; u->wayN = 0; unroam(u);
		u->x = (int32_t)tx * WORLD_SQ << 8; u->y = (int32_t)ty * WORLD_SQ << 8;
		u->target = 0; u->targetB = 0; u->site = 0; u->job = JOB_NONE; u->takeT = 0;
		s->occ[sq] = (uint16_t)(ui + 1);
		event(s, SIM_EV_USE, ui, u->x, u->y);
		return 0;
	}
	if (simSkill2(s, u, 1) < 1) {                          /* no bomb skill: it goes off in its hands */
		int x = u->sx, y = u->sy, type = u->type;
		spend2(s, u, slot);
		blast2(s, ui + 1, type, k, x, y);
		return SIM_USE_HERE;
	}
	u->target = 0; u->targetB = 0; u->site = 0; u->wayN = 0; unroam(u);
	u->job = JOB_USE; u->takeT = (uint16_t)(t + 1); u->castX = (int16_t)tx; u->castY = (int16_t)ty; u->tries = 0;
	return 0;
}

static void use2(Sim *s, Unit *u)                        /* on its way to throw the thing takeT at castX, castY */
{
	const UnitStats *a = &s->stats[u->type];
	World *w = s->world;
	int t = u->takeT - 1, ui = (int)(u - s->unit), j, d, kind, f, tx = u->castX, ty = u->castY;
	for (j = 0; j < SIM_SLOTS && (t < 0 || u->item[j] != t + 1); j++) ;
	if (j == SIM_SLOTS) { u->job = JOB_NONE; u->takeT = 0; return; }   /* it no longer holds it */
	if (u->nx >= 0) return;
	d = abs(u->sx - tx) > abs(u->sy - ty) ? abs(u->sx - tx) : abs(u->sy - ty);
	if (d > reach(u, a)) {
		if (u->npath) return;
		if (++u->tries > 8) { u->job = JOB_NONE; u->takeT = 0; return; }   /* cannot get near */
		moveOne(s, ui, tx, ty);
		u->takeT = (uint16_t)(t + 1); u->castX = (int16_t)tx; u->castY = (int16_t)ty;
		return;
	}
	u->npath = 0; u->job = JOB_NONE; u->takeT = 0; u->item[j] = 0;
	faceTo(u, tx - u->sx, ty - u->sy);
	kind = s->item[t] - 1;
	event(s, SIM_EV_USE, ui, u->x, u->y);
	for (f = 0; f < SIM_FUSES && s->fuse2[f].thing; f++) ;
	if (a->kind == 3 || f == SIM_FUSES) {                  /* set off at once (order 3); or no room to keep it (ours) */
		s->item[t] = 0; w->thing[t].kind = THING_GONE;
		blast2(s, ui + 1, u->type, kind, tx, ty);
		return;
	}
	{
		int base = a->react * 5 + 5, o = (int)rnd(s, 4), fuse = rnd(s, 2) ? base + o : base - o;
		s->fuse2[f].thing = (uint16_t)(t + 1); s->fuse2[f].by = (uint16_t)(ui + 1); s->fuse2[f].byType = u->type;
		s->fuse2[f].x = (int16_t)tx; s->fuse2[f].y = (int16_t)ty; s->fuse2[f].at = s->tick + 50 + (uint32_t)(fuse > 0 ? fuse : 0);
		w->thing[t].x = tx * WORLD_SQ; w->thing[t].y = ty * WORLD_SQ; w->thing[t].kind = THING_FEATURE;   /* it lies there meanwhile */
	}
}

static void fuses2(Sim *s)
{
	int f;
	for (f = 0; f < SIM_FUSES; f++) {
		int t = s->fuse2[f].thing - 1, kind, by = s->fuse2[f].by, type = s->fuse2[f].byType, x = s->fuse2[f].x, y = s->fuse2[f].y;
		if (t < 0 || s->tick < s->fuse2[f].at) continue;
		kind = s->item[t] - 1;
		s->fuse2[f].thing = 0; s->item[t] = 0; s->world->thing[t].kind = THING_GONE;
		if (kind >= 0) blast2(s, by, type, kind, x, y);
	}
}

static void groundItem2(Sim *s, int x, int y, int kind, int amt)   /* a new thing lying on (x, y) or near it */
{
	World *w = s->world;
	int t = worldAddThing(w, x, y, THING_GONE, WORLD_WW2_ITEM, 0, worldSet(w, 0, 846), (unsigned)kind);
	if (t < 0) return;
	w->thing[t].ox = WORLD_ANCHOR_X; w->thing[t].oy = WORLD_ANCHOR_Y;
	s->item[t] = (uint8_t)(kind + 1); s->itemAmt[t] = (uint16_t)amt;
	if (!putDown(s, t, x, y, 0)) s->item[t] = 0;
}

int simGiveItem2(Sim *s, int ui, int kind, int amt)
{
	World *w = s->world; Unit *u; int j, t;
	if (!rules2 || ui < 0 || ui >= s->nUnit || kind < 0 || kind >= ITEM2_KINDS) return -1;
	u = &s->unit[ui];
	if (simFreeSlots(s, u) <= 0) return -1;
	for (j = 0; j < SIM_SLOTS && u->item[j]; j++) ;
	if (j == SIM_SLOTS) return -1;
	if ((t = worldAddThing(w, u->sx, u->sy, THING_GONE, WORLD_WW2_ITEM, 0, worldSet(w, 0, 846), (unsigned)kind)) < 0) return -1;
	w->thing[t].ox = WORLD_ANCHOR_X; w->thing[t].oy = WORLD_ANCHOR_Y;
	s->item[t] = (uint8_t)(kind + 1); s->itemAmt[t] = (uint16_t)amt;
	u->item[j] = (uint16_t)(t + 1);
	return j;
}

/* ---- War Wind II: spells and inventions (WARWIND2.EXE 0x489ce0, 0x48c740, 0x48c880, 0x48cd60,
 * 0x48a340, 0x489ee0, 0x48a050, 0x46a820 and the 31 routines the table at 0x4c9658 names;
 * docs/formats.md, "Spells and inventions") ----
 * A being with mana and a magic skill has the spells of its kind (side5) up to that level. Mana
 * comes back one a second. A spell done where the caster stands (Sim.spell2[].self) is done when
 * it is ordered; for any other the caster comes within the spell's range of the square first, and
 * there the spell may still come to nothing (no such target), which costs no mana. A unit takes a
 * spell only while fewer than two are on it (0x48a010).
 * Done here: Regrowth (a unit or a building at full life; the trees and the ground are not),
 * Great Earth Spirit (20 life and one speed more for its time), Soothing Voice (for good it
 * fights nobody; not a machine), Ground Harvest (5 butanium from a butanium square, while the
 * stock has room), Naga Rom's Touch (one life a second for its time; not a machine), Wind Spirit
 * (the caster is on the square with half its life), Darkened Mind (sight 1), Anti-Magic Force
 * (round the square every being loses the spells on it, and its mana if its type is under 49),
 * Brain Blast (20 life; the caster needs 11 of its own), Cerebral Stun (round the caster 5 life
 * and no moving for its time), Will The Weak (the caster's mana up to 90, at least 20, is spent
 * and is the chance in a hundred that the being is the caster's for 300 of the game's steps;
 * then it is nobody's), the three brews and eight inventions (the thing into a free place) and
 * Enchant (30 mana for each thing held: Supplies become Rations, Resources a Butanium Tank, a
 * Butanium Tank a Defoliate Bomb; the doubled effect of an enchanted thing is not kept).
 * Not done (simMayCast2 says SIM_SPELL_NOT): Pathfinder, The Eye, Nature Seeing, Earth Form,
 * and the three that cost more mana than one caster has (Resurrection, Implore For Help, Worldly
 * Sight: the game adds up the mana of several casters, which is not here). The Fog Device's
 * routine does nothing in the game and its list leaves it out.
 * Assumed: Brain Blast and Cerebral Stun take their life whatever the armour; Naga Rom's Touch
 * lasts the table's time (the game starts another timer's number than the one its end stops);
 * ending a Rage Potion's spell also ends the death that waits for the drinker. Ours: Will The
 * Weak is not cast on a leader or on a unit of the caster's own, and Enchant not with empty
 * hands. Not kept: half price for a player with the game's flag 0x80000000, and no spells for
 * the hungry. */
#define SECS2(n) ((uint32_t)(n) * SIM_HZ)

int simSpells2(const Sim *s, const Unit *u, uint8_t out[SIM_SPELLS2])
{
	int row = s->stats[u->type].side5, lvl = simSpellLevel2(s, u), k, l, j, n = 0;
	if (lvl < 1 || row > 4) return 0;
	k = s->spellFirst2[row];
	for (l = 0; l < lvl; l++)
		for (j = 0; j < s->spellN2[row][l]; j++) {
			if (k == SPELL2_FOG) k++;                       /* 0x46a820 steps over it */
			if (k >= SIM_SPELLS2 || n >= SIM_SPELLS2) return n;
			out[n++] = (uint8_t)k++;
		}
	return n;
}

static int heldAll2(const Unit *u) { int j, n = 0; for (j = 0; j < SIM_SLOTS; j++) if (u->item[j]) n++; return n; }

int simSpellCost2(const Sim *s, const Unit *u, int spell)
{
	if (spell < 0 || spell >= SIM_SPELLS2) return 0;
	if (spell == SPELL2_ENCHANT) return s->spell2[spell].mana * heldAll2(u);
	if (spell == SPELL2_WILL) return u->mana > 90 ? 90 : u->mana < s->spell2[spell].mana ? s->spell2[spell].mana : u->mana;
	return s->spell2[spell].mana;
}

static int makes2(int spell)                             /* the thing a brew or an invention makes (ITEM2_), -1 none */
{
	switch (spell) {
	case SPELL2_POISON: return ITEM2_POISON; case SPELL2_RAGE: return ITEM2_RAGE; case SPELL2_OIL: return ITEM2_OIL;
	case SPELL2_RATIONS: return ITEM2_RATIONS; case SPELL2_DEFOLIANT: return ITEM2_DEFOLIATE; case SPELL2_CRYO: return ITEM2_CRYO;
	case SPELL2_TOOLS: return ITEM2_TOOLS; case SPELL2_CHEMICAL: return ITEM2_CHEMICAL; case SPELL2_MEDKIT: return ITEM2_MEDKIT;
	case SPELL2_ARMOUR: return ITEM2_ARMOUR; case SPELL2_TELEPORT: return ITEM2_TELEPORT;
	}
	return -1;
}

static int knows2(const Sim *s, const Unit *u, int spell)  /* in its list, and able to cast now */
{
	uint8_t list[SIM_SPELLS2]; int n, k;
	if (u->state != UNIT_ALIVE || u->stunUntil > s->tick || (u->fx2 & (FX2_SOOTHED | FX2_EARTH))) return 0;
	n = simSpells2(s, u, list);
	for (k = 0; k < n && list[k] != spell; k++) ;
	return k < n;
}

/* The casters that would join unit ui: the other selected units of its owner that know the
 * spell (0x48c740 links every selected unit; the help says each must know a group spell, so
 * only those are taken here). */
static int joins2(const Sim *s, int ui, int spell, int j)
{
	const Unit *u = &s->unit[ui], *v = &s->unit[j];
	return j != ui && u->selected && v->selected && v->owner == u->owner && knows2(s, v, spell);
}

int simGroupMana2(const Sim *s, int ui, int spell)
{
	int j, m;
	if (ui < 0 || ui >= s->nUnit) return 0;
	m = s->unit[ui].mana;
	if (s->unit[ui].selected) for (j = 0; j < s->nUnit; j++) if (joins2(s, ui, spell, j)) m += s->unit[j].mana;
	return m;
}

static int chainMana2(const Sim *s, const Unit *u)      /* the caster and the casters joined to it (0x48cd60) */
{
	int m = 0, n = 0;
	for (; u && n <= s->nUnit; u = u->join ? &s->unit[u->join - 1] : NULL, n++) if (u->state == UNIT_ALIVE) m += u->mana;
	return m;
}

static void unchain2(Sim *s, Unit *u)
{
	int n = 0;
	while (u && n++ <= s->nUnit) { Unit *nx = u->join ? &s->unit[u->join - 1] : NULL; u->join = 0; u = nx; }
}

static int mayCast2(const Sim *s, int ui, int spell, int mana)
{
	const Unit *u;
	if (!rules2 || ui < 0 || ui >= s->nUnit || spell < 0 || spell >= SIM_SPELLS2) return SIM_CANNOT;
	u = &s->unit[ui];
	if (!knows2(s, u, spell)) return SIM_CANNOT;
	if (!(SPELL2_DONE >> spell & 1)) return SIM_SPELL_NOT;
	if (spell == SPELL2_ENCHANT && !heldAll2(u)) return SIM_CANNOT;
	if (mana < simSpellCost2(s, u, spell)) return SIM_NEED_MANA;
	if (makes2(spell) >= 0 && simFreeSlots(s, u) <= 0) return SIM_CANNOT;
	return 0;
}

int simMayCast2(const Sim *s, int ui, int spell)
{
	return mayCast2(s, ui, spell, ui >= 0 && ui < s->nUnit && spell >= 0 && spell < SIM_SPELLS2 ? simGroupMana2(s, ui, spell) : 0);
}

static int fxCount2(const Unit *u) { int n = (u->rage != 0) + (u->berserk != 0), b; for (b = 0; b < 16; b++) n += u->fx2 >> b & 1; return n; }
/* The price shared out (0x48a340): each joined caster with mana in its type pays its share,
 * one that has not enough pays what it has and the rest is carried on, with the remainder of
 * the division, to the casters after it; then the chain is undone. */
static void spendMana2(Sim *s, Unit *u, int cost)
{
	Unit *v; int n = 0, k = 0, share, rest;
	for (v = u; v && k <= s->nUnit; v = v->join ? &s->unit[v->join - 1] : NULL, k++) if (s->stats[v->type].mana > 0) n++;
	if (n < 1) n = 1;
	share = cost / n; rest = cost % n;
	for (v = u, k = 0; v && k <= s->nUnit; v = v->join ? &s->unit[v->join - 1] : NULL, k++) {
		int t;
		if (s->stats[v->type].mana <= 0) continue;
		if (v->mana < share) { rest += share - v->mana; v->mana = 0; } else v->mana = (uint8_t)(v->mana - share);
		t = v->mana < rest ? v->mana : rest;
		v->mana = (uint8_t)(v->mana - t); rest -= t;
	}
	unchain2(s, u);
}

static void earthEnd2(Sim *s, Unit *v)                   /* Earth Form over (0x429780 state 100): the creatures lose that only, the rest all their spells */
{
	if (!(v->fx2 & FX2_EARTH)) return;
	if (v->type < 12) { v->fx2 &= (uint16_t)~FX2_EARTH; v->fx2Until[FX2T_EARTH] = 0; }
	else fxEnd2(s, v);
}

static void stopAll2(Unit *u)                            /* what a new order would drop */
{
	u->target = 0; u->targetB = 0; u->site = 0; u->job = JOB_NONE; u->takeT = 0; u->cast = 0; u->wayN = 0; unroam(u); u->npath = 0;
}

static Unit *bodyAt2(Sim *s, int x, int y)              /* 0x408610 for a unit in state 6: a being's body lying on the square, the last to fall where there are several */
{
	int i; Unit *b = NULL;
	for (i = 0; i < s->nUnit; i++) {
		Unit *v = &s->unit[i];
		if (v->state == UNIT_DYING && v->sx == x && v->sy == y && s->stats[v->type].cls == 1 && !v->recruit && !simIsVehicle(v->type) && (!b || v->dead <= b->dead)) b = v;
	}
	return b;
}

static int implore2(Sim *s, Unit *u)                     /* 0x48afb0: a unit of a random type on a random square */
{
	World *w = s->world; int tries, type = -1;
	for (tries = 0; tries < 500 && type < 0; tries++) {   /* a type of the table's 104 that walks, drives or flies */
		int t = (int)rnd(s, 104), mv = s->stats[t].move;
		if (s->stats[t].hp && (s->stats[t].cls == 1 || s->stats[t].cls == 2) && !(mv & (WW2_MOVE_WATER | WW2_MOVE_BURROW)) && mv) type = t;
	}
	if (type < 0) return 0;
	for (tries = 0; tries < 500; tries++) {             /* within 11 squares of the caster (the game: of the view's corner, 22 across) */
		int x = u->sx - 11 + (int)rnd(s, 23), y = u->sy - 11 + (int)rnd(s, 23), sq, k;
		if (x < 0 || y < 0 || x >= w->gw || y >= w->gh) continue;
		sq = y * w->gw + x;
		if (w->blocked[sq] || s->occ[sq] || (w->ground[sq] & (GROUND_FOREST | GROUND_WATER | GROUND_CRYSTAL))) continue;
		if ((k = addUnit(s, type, u->owner, x, y)) < 0) return 0;
		s->unit[k].mana = s->stats[type].mana;
		return 1;
	}
	return 0;
}


static Unit *beingAt2(Sim *s, int x, int y)             /* 0x408610 asked for class 1: the being on the square */
{
	const World *w = s->world; int k;
	if (x < 0 || y < 0 || x >= w->gw || y >= w->gh || !(k = s->occ[y * w->gw + x])) return NULL;
	return s->unit[k - 1].state == UNIT_ALIVE && s->stats[s->unit[k - 1].type].cls == 1 ? &s->unit[k - 1] : NULL;
}

static void fxEnd2(Sim *s, Unit *v)                      /* 0x48a050 told to end them all */
{
	if (v->fx2 & FX2_WILLED) giveUnit(s, v, 0);
	if (v->fx2 & FX2_STUN) v->stunUntil = 0;
	if (v->rage) { v->rage = 0; if (!v->berserk) v->diesAt = 0; }
	v->fx2 = 0; memset(v->fx2Until, 0, sizeof v->fx2Until);
}

static void effects2(Sim *s, Unit *u)                    /* every step for a unit with a spell on it */
{
	if ((u->fx2 & FX2_PATH) && s->tick >= u->fx2Until[FX2T_PATH]) u->fx2 &= (uint16_t)~FX2_PATH;   /* timer 7 clears its bit only (0x40d6b0) */
	if ((u->fx2 & FX2_EYE) && s->tick >= u->fx2Until[FX2T_EYE]) fxEnd2(s, u);                      /* timer 0x12: all its spells end (0x48a050) */
	if (u->fx2 & FX2_EARTH) {
		if (s->tick >= u->fx2Until[FX2T_EARTH]) earthEnd2(s, u);
		else stopAll2(u);                                /* a tree does nothing (help) */
	}
	if ((u->fx2 & FX2_SPIRIT) && s->tick >= u->fx2Until[FX2T_SPIRIT]) u->fx2 &= (uint16_t)~FX2_SPIRIT;
	if ((u->fx2 & FX2_DARK) && s->tick >= u->fx2Until[FX2T_DARK]) u->fx2 &= (uint16_t)~FX2_DARK;
	if (u->fx2 & FX2_TOUCH) {
		if (s->tick >= u->fx2Until[FX2T_TOUCH]) u->fx2 &= (uint16_t)~FX2_TOUCH;
		else if (s->tick % SIM_HZ == 0 && u->hp < s->stats[u->type].hp) u->hp++;   /* 0x489ee0 */
	}
	if ((u->fx2 & FX2_STUN) && u->stunUntil <= s->tick) u->fx2 &= (uint16_t)~FX2_STUN;
	if ((u->fx2 & FX2_WILLED) && s->tick >= u->fx2Until[FX2T_WILLED]) { u->fx2 &= (uint16_t)~FX2_WILLED; giveUnit(s, u, 0); }   /* 0x48a050: it is nobody's now */
	if (u->fx2 & FX2_SOOTHED) {
		u->target = 0; u->targetB = 0;
		if (s->mission2 == 9 && u->type == 31 && u->owner == 2) s->ev2 |= EV2_PACIFIED;   /* 0x40cca0: the mission's goal waits for this */
	}
}

static int spell2Do(Sim *s, Unit *u, int spell, int tx, int ty)   /* 1 cast and paid for, 0 it came to nothing */
{
	World *w = s->world;
	int ui = (int)(u - s->unit), cost = simSpellCost2(s, u, spell), k, j, n = 0;
	Unit *v = beingAt2(s, tx, ty);
	if (tx < 0 || ty < 0 || tx >= w->gw || ty >= w->gh) return 0;
	if ((k = makes2(spell)) >= 0) {                        /* 0x48bcf0 ... 0x48c660 */
		if (simGiveItem2(s, ui, k, 0) < 0) return 0;
		spendMana2(s, u, cost);
		return 1;
	}
	if (v && v != u && (v->fx2 & FX2_EARTH)) earthEnd2(s, v);   /* the target of a spell: back from the tree (help) */
	switch (spell) {
	case SPELL2_PATHFINDER:                                /* 0x48a4e0 */
		if (!v || fxCount2(v) >= 2) return 0;
		v->fx2 |= FX2_PATH; v->fx2Until[FX2T_PATH] = s->tick + SECS2(s->spell2[spell].time);
		break;
	case SPELL2_EYE:                                       /* 0x48a590 */
		u->fx2 |= FX2_EYE; u->fx2Until[FX2T_EYE] = s->tick + SECS2(s->spell2[spell].time);
		break;
	case SPELL2_NATURE:                                    /* 0x48a610 */
		if (u->owner >= 1 && u->owner <= 8) s->nature2[u->owner] = s->tick + SECS2(s->spell2[spell].time);
		break;
	case SPELL2_EARTHFORM:                                 /* 0x48a6b0 */
		u->fx2 |= FX2_EARTH; u->fx2Until[FX2T_EARTH] = s->tick + SECS2(s->spell2[spell].time);
		stopAll2(u);
		break;
	case SPELL2_RESURRECT: {                               /* 0x48aaf0 */
		Unit *b = bodyAt2(s, tx, ty);
		int sq = ty * w->gw + tx, type;
		if (!b || s->occ[sq] || w->blocked[sq]) return 0;  /* where somebody stands now: nothing (ours) */
		type = b->type;
		b->state = UNIT_DEAD; w->thing[b->thing].hidden = 1;
		if ((k = addUnit(s, type, u->owner, tx, ty)) < 0) return 0;
		s->unit[k].mana = s->stats[type].mana;
		break;
	}
	case SPELL2_IMPLORE:                                   /* 0x48afb0 */
		if (!implore2(s, u)) return 0;
		break;
	case SPELL2_WORLDLY:                                   /* 0x48bc50 */
		if (u->owner >= 1 && u->owner <= 8) s->world2[u->owner] = s->tick + SECS2(s->spell2[spell].time);
		break;
	case SPELL2_ENCHANT:                                   /* 0x48bf90 */
		for (j = 0; j < SIM_SLOTS; j++) {
			int t = u->item[j] - 1, kind;
			if (t < 0) continue;
			kind = s->item[t] - 1;
			if (kind == ITEM2_TANK) kind = ITEM2_DEFOLIATE;
			if (kind == ITEM2_SUPPLIES) kind = ITEM2_RATIONS;
			if (kind == ITEM2_RESOURCES) kind = ITEM2_TANK;
			if (kind != s->item[t] - 1) { s->item[t] = (uint8_t)(kind + 1); w->thing[t].frame = (uint16_t)kind; }
			n++;
		}
		if (!n) return 0;
		break;
	case SPELL2_REGROWTH: {                                /* 0x48a740 */
		int o = s->occ[ty * w->gw + tx];
		if (o && s->unit[o - 1].state == UNIT_ALIVE) { s->unit[o - 1].hp = (uint16_t)s->stats[s->unit[o - 1].type].hp; break; }
		for (k = 0; k < w->nThing; k++) {
			const Thing *t = &w->thing[k];
			if (t->kind != THING_BUILDING || !standing2(s, k) || tx < t->x / WORLD_SQ || ty < t->y / WORLD_SQ
			    || tx >= t->x / WORLD_SQ + s->bstats[t->type].w || ty >= t->y / WORLD_SQ + s->bstats[t->type].h) continue;
			s->bhp[k] = (uint16_t)s->bstats[t->type].hp;
			break;
		}
		if (k == w->nThing) return 0;                       /* open ground: the game grows trees there (not here) */
		break;
	}
	case SPELL2_SPIRIT:                                    /* 0x48abf0 */
		if (!v || s->stats[v->type].burns || fxCount2(v) >= 2) return 0;
		v->fx2 |= FX2_SPIRIT; v->fx2Until[FX2T_SPIRIT] = s->tick + SECS2(s->spell2[spell].time);
		v->hp = (uint16_t)(v->hp + 20 < s->stats[v->type].hp ? v->hp + 20 : s->stats[v->type].hp);
		break;
	case SPELL2_SOOTHE:                                    /* 0x48ad00 */
		if (!v || fxCount2(v) >= 2 || (s->stats[v->type].flags & 0x40000)) return 0;
		v->fx2 |= FX2_SOOTHED; v->target = 0; v->targetB = 0;
		break;
	case SPELL2_HARVEST:                                   /* 0x48ada0 */
		if (!(w->ground[ty * w->gw + tx] & GROUND_BUTANIUM)) return 0;
		if (u->owner && u->owner <= 8 && s->butanium[u->owner] + 5 <= simButaniumLimit2(s, u->owner)) s->butanium[u->owner] += 5;
		break;
	case SPELL2_TOUCH:                                     /* 0x48ae40 */
		if (!v || (s->stats[v->type].flags & 0x40000) || fxCount2(v) >= 2) return 0;
		v->fx2 |= FX2_TOUCH; v->fx2Until[FX2T_TOUCH] = s->tick + SECS2(s->spell2[spell].time);
		break;
	case SPELL2_WIND: {                                    /* 0x48af10 */
		int sq = ty * w->gw + tx;
		if (u->in[2] || w->blocked[sq] || s->occ[sq] || (w->ground[sq] & (GROUND_FOREST | GROUND_WATER | GROUND_CRYSTAL))) return 0;   /* as the Teleport Device lands */
		u->hp = (uint16_t)(u->hp / 2 > 0 ? u->hp / 2 : 1);
		release(s, u);
		u->sx = (int16_t)tx; u->sy = (int16_t)ty; u->nx = u->ny = -1; u->npath = 0; u->wayN = 0; unroam(u);
		u->x = (int32_t)tx * WORLD_SQ << 8; u->y = (int32_t)ty * WORLD_SQ << 8;
		u->target = 0; u->targetB = 0; u->site = 0; u->job = JOB_NONE; u->takeT = 0;
		s->occ[sq] = (uint16_t)(ui + 1);
		break;
	}
	case SPELL2_DARK:                                      /* 0x48b330 */
		if (!v || fxCount2(v) >= 2) return 0;
		v->fx2 |= FX2_DARK; v->fx2Until[FX2T_DARK] = s->tick + SECS2(s->spell2[spell].time);
		break;
	case SPELL2_ANTIMAGIC:                                 /* 0x48b3e0 */
		for (k = 0; k < SIM_AREA2; k++) {
			Unit *o = beingAt2(s, tx + s->area2[k][0], ty + s->area2[k][1]);
			if (!o) continue;
			fxEnd2(s, o);
			if (o->type < 49) o->mana = 0;
			n++;
		}
		if (!n) return 0;
		break;
	case SPELL2_BLAST:                                     /* 0x48b4d0 */
		if (!v || u->hp < 11) return 0;
		hurt(s, u, v, 20);
		if (v->state == UNIT_ALIVE && v->type == 1) v->stunUntil = s->tick + TICKS2(80);
		break;
	case SPELL2_STUN:                                      /* 0x48b920 */
		for (k = 0; k < SIM_AREA2; k++) {
			int x = u->sx + s->area2[k][0], y = u->sy + s->area2[k][1], o;
			Unit *t;
			if (x < 0 || y < 0 || x >= w->gw || y >= w->gh || !(o = s->occ[y * w->gw + x]) || o == ui + 1) continue;
			t = &s->unit[o - 1];
			if (t->state != UNIT_ALIVE || (s->stats[t->type].flags & 0x200000) || t->stunUntil == s->tick + SECS2(s->spell2[spell].time)) continue;   /* the list names some squares twice */
			hurt(s, u, t, 5);
			n++;
			if (t->state != UNIT_ALIVE) continue;
			t->fx2 |= FX2_STUN; t->stunUntil = s->tick + SECS2(s->spell2[spell].time);
		}
		if (!n) return 0;
		break;
	case SPELL2_WILL:                                      /* 0x48ba40 */
		if (!v || v->type == 0x65 || fxCount2(v) >= 2 || u->mana < s->spell2[spell].mana) return 0;
		if (v->owner == u->owner || v->must || (s->stats[v->type].flags & 0x100000) || s->leaderUnit == (int)(v - s->unit) + 1) return 0;   /* ours */
		if ((int)rnd(s, 100) <= cost) {
			if (v->tamer) { if (s->unit[v->tamer - 1].tamed) s->unit[v->tamer - 1].tamed--; v->tamer = 0; }   /* a tamed animal is its tamer's no more */
			giveUnit(s, v, u->owner);
			v->fx2 |= FX2_WILLED; v->fx2Until[FX2T_WILLED] = s->tick + (uint32_t)TICKS2(s->spell2[spell].time);
		}
		break;
	default: return 0;
	}
	spendMana2(s, u, cost);
	return 1;
}

void simHurtUnit(Sim *s, int unit, int dmg) { if (unit >= 0 && unit < s->nUnit && s->unit[unit].state == UNIT_ALIVE && dmg > 0) hurt(s, NULL, &s->unit[unit], dmg); }

int simAddUnit(Sim *s, int type, int owner, int sx, int sy)
{
	const World *w = s->world;
	if (type < 0 || type >= (int)(sizeof s->stats / sizeof s->stats[0]) || owner < 0 || owner > 8 || sx < 0 || sy < 0 || sx >= w->gw || sy >= w->gh || s->occ[sy * w->gw + sx] || w->blocked[sy * w->gw + sx]) return -1;
	return addUnit(s, type, owner, sx, sy);
}

int simOrderCast2(Sim *s, int owner, int ui, int spell, int tx, int ty)
{
	int r = simMayCast2(s, ui, spell);
	Unit *u;
	if (r) return r;
	u = &s->unit[ui];
	if (u->owner != owner) return SIM_CANNOT;
	{                                                      /* the selected casters join (0x48c740) */
		Unit *last = u; int j;
		unchain2(s, u);
		for (j = 0; j < s->nUnit; j++) {
			if (!joins2(s, ui, spell, j)) continue;
			stopAll2(&s->unit[j]);
			last->join = (uint16_t)(j + 1); last = &s->unit[j]; last->join = 0;
		}
	}
	if (s->spell2[spell].self) {
		if (!spell2Do(s, u, spell, u->sx, u->sy)) { unchain2(s, u); return SIM_CANNOT; }
		event(s, SIM_EV_CAST2, spell, u->x, u->y);
		return 0;
	}
	if (tx < 0 || ty < 0 || tx >= s->world->gw || ty >= s->world->gh) return SIM_CANNOT;
	u->target = 0; u->targetB = 0; u->site = 0; u->wayN = 0; unroam(u); u->job = JOB_NONE; u->takeT = 0;
	u->cast = (uint8_t)(spell + 1); u->castOn = 0; u->castX = (int16_t)tx; u->castY = (int16_t)ty; u->tries = 0;
	return 0;
}

int simCanUnmorph2(const Sim *s, int ui) { return rules2 && ui >= 0 && ui < s->nUnit && s->unit[ui].state == UNIT_ALIVE && (s->unit[ui].fx2 & FX2_EARTH); }

int simOrderUnmorph2(Sim *s, int owner, int ui)          /* bar command 24, order 0x69 */
{
	if (!simCanUnmorph2(s, ui) || s->unit[ui].owner != owner) return SIM_CANNOT;
	earthEnd2(s, &s->unit[ui]);
	return 0;
}

int simSeesMine2(const Sim *s, int p, int k)
{
	const Thing *t = &s->world->thing[k];
	if (t->owner == p || p < 1 || p > 8) return 1;
	return (s->detect[(size_t)p * s->world->gw * s->world->gh + (t->y / WORLD_SQ) * s->world->gw + t->x / WORLD_SQ] & DETECT_MINES) != 0;
}

int simNature2(const Sim *s, int p) { return rules2 && p >= 1 && p <= 8 && s->nature2[p] > s->tick; }
int simWorldly2(const Sim *s, int p) { return rules2 && p >= 1 && p <= 8 && s->world2[p] > s->tick; }

static void cast2(Sim *s, Unit *u)                       /* 0x48c880: on its way to the square castX, castY */
{
	int spell = u->cast - 1, tx = u->castX, ty = u->castY, ui = (int)(u - s->unit);
	if (u->swing || u->nx >= 0) return;
	if (mayCast2(s, ui, spell, chainMana2(s, u))) { u->cast = 0; unchain2(s, u); return; }
	if (cheb(u->sx, u->sy, tx, ty) > s->spell2[spell].range) {
		if (u->npath) return;
		if (++u->tries > 8) { u->cast = 0; unchain2(s, u); return; }     /* cannot get near */
		moveOne(s, ui, tx, ty);
		u->cast = (uint8_t)(spell + 1); u->castOn = 0; u->castX = (int16_t)tx; u->castY = (int16_t)ty;
		return;
	}
	u->npath = 0; u->cast = 0;
	faceTo(u, tx - u->sx, ty - u->sy);
	if (spell2Do(s, u, spell, tx, ty)) event(s, SIM_EV_CAST2, spell, u->x, u->y);
	else { unchain2(s, u); event(s, SIM_EV_NOCAST, ui, u->x, u->y); }
}

/* ---- War Wind II: mines and alarms (WARWIND2.EXE 0x454260, 0x42fc60, 0x42f300, 0x42c740,
 * 0x432a70, 0x44e890, 0x450e40, 0x40cca0, 0x472e60; docs/formats.md, "Mines and alarms") ----
 * A mine or an alarm is a World.thing of kind THING_WALL and type WW2_TRIP, WW2_REMOTE or
 * WW2_ALARM, its owner the thing's; who laid it is in itemAmt, an alarm's life in bhp. The maps
 * bring their own.
 * Laying: the list wants Construction 3 for a Trip Mine, 2 for a Remote Mine, 1 for an alarm,
 * and for a Chemical Bomb 3 on the first side and 2 on the others, and the player to have the
 * listed resources. The unit goes to the square, pays resources and butanium there, works the
 * thing's time and the thing is on the square. (The game has it lay on the square it faces from
 * up to two squares off; here it stands beside the square named.)
 * A Trip Mine goes off under a unit of another owner that steps onto it (nobody's under anyone).
 * A Remote Mine goes off when its owner says so. Either takes the square and the eight round it:
 * a Trip Mine 60 on its square and 30 round it; a Remote Mine a roll of unit type 17's close
 * attack (the game looks the mine's type, 17, up in the unit table), each less the armour and 3
 * more off a unit whose attack is of kind 3. A Bonca Fledgling (type 1) that lives is held 80
 * steps. Mines in the blast go off too; an alarm takes the same less 1; a building takes it for
 * each of its squares in the blast, as with the bombs.
 * An alarm rings while a unit of another owner is within 8 squares of it either way (beings of
 * owners 0-4, vehicles of any owner but nobody's), and those units are uncovered as by a blow.
 * A mine does nothing to what its own owner has: the game hands the mine to its damage routine
 * as the attacker, and that routine spares the attacker's owner while Friendly Fire is off.
 * Not done: seeing other owners' mines with the Detection skill (they are never shown), the
 * alarm's sound, half the time with the game's player flag 0x40000000, the builder being
 * uncovered by laying, computer players laying, the Friendly Fire option itself. ---- */


/* ---- War Wind II: walls, roads and bridges (WARWIND2.EXE 0x42fc60, 0x42f300, 0x42c740, 0x455a60,
 * 0x455d70, 0x4553f0, 0x42d1a0, 0x4122a0, 0x47cbe0, 0x432a70, 0x4328d0, 0x44fb30, 0x4548f0, 0x456020) ----
 * A barricade (75 life) shuts its square; an electric fence (50) lets units through and bites:
 * every 4th of the game's steps 2-7, less armour, to a unit standing on it that is nobody's, or
 * another owner's unless both that owner and the fence's are computer players or nobody. Either
 * shows the frame its four neighbours of the same kind make (the game's table), and can be
 * struck: nothing from its own owner, and gone at 0.
 * A road is its own square plus a shoulder on each of the four squares beside it, pieces of the
 * same type whose frame says on which sides the road lies; a square between two roads carries two
 * pieces. Roads are never hurt. A unit on a road square or a shoulder moves by simSpeedPerTick's
 * numbers. A builder of sides 1 and 2 lays the Yavaunian road, of 3 and 4 the Human one.
 * A bridge (100 life) and a control bridge (200) make their 2 x 2 squares land. A control
 * bridge's owner draws it in and out again; a unit on it that cannot be on what is underneath
 * dies when it goes, as it does when either bridge is destroyed.
 * Laying: the builder goes beside the square (a bridge: within two squares of its corner both
 * ways, as in the game), the price is taken, and after the thing's time it is there. A person's
 * road, barricade or fence goes on square by square towards the end of the line it was given.
 * Ours or assumed: the builder beside the square (the game: within two squares, on it too);
 * where a piece may go (open land without water or trees, and nobody there for a wall; no water
 * round a road, as in the game); a shoulder only on open land; armour from the help (barricade
 * 3, bridge 1); the ground under a new bridge (world_ww2.c, WORLD_UNDER_BRIDGE).
 * Not done: a strike at a bridge (only blasts hurt one), the fence pushing a creature on, the
 * builder being uncovered, computer players laying or working a control bridge. ---- */

static int person2(const Sim *s, int owner) { return !simPersons(s) || simPerson(s, owner); }

static int pieceAt2(const World *w, int x, int y, int type)
{
	int i;
	if (x < 0 || y < 0 || x >= w->gw || y >= w->gh) return -1;
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		if (t->kind == THING_WALL && (int)t->type == type && t->x / WORLD_SQ == x && t->y / WORLD_SQ == y) return i;
	}
	return -1;
}

int simPieceAt2(const Sim *s, int x, int y, int type) { return rules2 ? pieceAt2(s->world, x, y, type) : -1; }
int simBridgeAt2(const Sim *s, int x, int y) { return rules2 ? bridgeAt(s->world, x, y) : -1; }

static int fenceHurts2(const Sim *s, int fenceOwner, int unitOwner)   /* 0x432a70 */
{
	if (!unitOwner) return 1;
	if (unitOwner == fenceOwner) return 0;
	return person2(s, unitOwner) || (fenceOwner && person2(s, fenceOwner));
}

static int bush2(const World *w, int k)                  /* 0x408c40: the square's growth is 9-59 or 90-92 (the shrubs; under 9 are the trees) */
{
	int p = w->plant[k], f;
	if (p < 0 || w->thing[p].kind != THING_PLANT) return 0;
	f = w->thing[p].frame;
	return (f >= 9 && f <= 59) || (f >= 90 && f <= 92);
}

int simWallFrame2(const Sim *s, int x, int y, int type)
{
	const World *w = s->world;
	int bits = 4 | (pieceAt2(w, x, y + 1, type) >= 0 ? 1 : 0) | (pieceAt2(w, x + 1, y, type) >= 0 ? 2 : 0) |
	           (pieceAt2(w, x - 1, y, type) >= 0 ? 8 : 0) | (pieceAt2(w, x, y - 1, type) >= 0 ? 16 : 0);
	return (type == WW2_BARRICADE ? 256 : 274) + s->wallFrame2[bits];
}

static void reframe2(Sim *s, int k)                      /* a wall piece by its neighbours; the two straight runs have two looks each, one taken at random (0x455d70) */
{
	Thing *t = &s->world->thing[k];
	int f, off;
	if (t->kind != THING_WALL || (t->type != WW2_BARRICADE && t->type != WW2_FENCE)) return;
	f = simWallFrame2(s, t->x / WORLD_SQ, t->y / WORLD_SQ, t->type);
	off = f - (t->type == WW2_BARRICADE ? 256 : 274);
	if (off == 13 || off == 15) { if (t->frame == f || t->frame == f + 1) return; f += (int)rnd(s, 2); }
	if (t->set && (unsigned)f < t->set->count) t->frame = (uint16_t)f;
}

static int wallPut2(Sim *s, int x, int y, int type, int owner)
{
	static const int dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };
	World *w = s->world;
	const D3gr *set = worldSet(w, 1, w->pieceEntry2);
	int base = type == WW2_BARRICADE ? 256 : 274, k, d;
	if (!set || (unsigned)(base + 17) >= set->count) return -1;
	if ((k = worldAddThing(w, x, y, THING_WALL, (unsigned)type, (unsigned)owner, set, (unsigned)(base + s->wallFrame2[4]))) < 0) return -1;
	w->thing[k].ox = WORLD_ANCHOR_X; w->thing[k].oy = WORLD_ANCHOR_Y;
	s->item[k] = 0; s->itemAmt[k] = 0; s->bhp[k] = type == WW2_BARRICADE ? BARRICADE2_HP : FENCE2_HP;
	if (type == WW2_BARRICADE) { w->blocked[y * w->gw + x] = 1; pathsStale(); }
	else w->ground[y * w->gw + x] |= GROUND_OFFWALL;
	reframe2(s, k);
	for (d = 0; d < 4; d++) { int n = pieceAt2(w, x + dx[d], y + dy[d], type); if (n >= 0) reframe2(s, n); }
	return k;
}

static void breakPiece2(Sim *s, int k)                   /* a barricade, a fence or an alarm at no life (0x4548f0, 0x456020) */
{
	static const int dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 };
	World *w = s->world;
	Thing *t = &w->thing[k];
	int x = t->x / WORLD_SQ, y = t->y / WORLD_SQ, type = t->type, sq = y * w->gw + x, i;
	s->bhp[k] = 0; t->kind = THING_GONE; t->hidden = 1;
	for (i = 0; i < s->nUnit; i++) if (s->unit[i].targetB == k + 1) s->unit[i].targetB = 0;
	if (type == WW2_BARRICADE) { w->blocked[sq] = w->under && (w->under[sq] & WORLD_UNDER_BLOCKED); pathsStale(); }
	if (type == WW2_FENCE) w->ground[sq] &= (uint8_t)~GROUND_OFFWALL;
	if (type == WW2_BARRICADE || type == WW2_FENCE)
		for (i = 0; i < 4; i++) { int n = pieceAt2(w, x + dx[i], y + dy[i], type); if (n >= 0) reframe2(s, n); }
}

/* roads: the sides a road lies on, kept in its pieces' frames */
static int roadBitsOfFrame2(const Sim *s, int frame, int type)
{
	int b, f = frame + (type == WW2_ROAD_YAVAUN ? 21 : 0);
	for (b = 1; b < 16; b++) if (s->roadFrame2[b] == f) return b;
	return 0;
}

int simRoadBits2(const Sim *s, int x, int y, int type)
{
	const World *w = s->world; int i, bits = 0;
	if (!rules2 || x < 0 || y < 0 || x >= w->gw || y >= w->gh) return 0;
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		if (t->kind == THING_WALL && (int)t->type == type && t->x / WORLD_SQ == x && t->y / WORLD_SQ == y) bits |= roadBitsOfFrame2(s, t->frame, type);
	}
	return bits;
}

static void roadSet2(Sim *s, int x, int y, int type, int owner, int bits)   /* the square shows those sides: one piece, or two for a road on both sides of it (0x4553f0) */
{
	World *w = s->world;
	const D3gr *set = worldSet(w, 1, w->pieceEntry2);
	int want[2], nwant = 1, have = 0, i, less = type == WW2_ROAD_YAVAUN ? 21 : 0;
	if (bits == 5) { want[0] = s->roadFrame2[4]; want[1] = s->roadFrame2[1]; nwant = 2; }
	else if (bits == 10) { want[0] = s->roadFrame2[2]; want[1] = s->roadFrame2[8]; nwant = 2; }
	else want[0] = s->roadFrame2[bits & 15];
	for (i = 0; i < nwant; i++) if ((want[i] -= less) < 0 || !set || (unsigned)want[i] >= set->count) return;
	for (i = 0; i < w->nThing; i++) {
		Thing *t = &w->thing[i];
		if (t->kind != THING_WALL || (int)t->type != type || t->x / WORLD_SQ != x || t->y / WORLD_SQ != y) continue;
		if (have < nwant) t->frame = (uint16_t)want[have++];
		else { t->kind = THING_GONE; t->hidden = 1; }
	}
	for (; have < nwant; have++) {
		int k = worldAddThing(w, x, y, THING_WALL, (unsigned)type, (unsigned)owner, set, (unsigned)want[have]);
		if (k < 0) return;
		w->thing[k].ox = WORLD_ANCHOR_X; w->thing[k].oy = WORLD_ANCHOR_Y;
		s->item[k] = 0; s->itemAmt[k] = 0; s->bhp[k] = 0;
	}
	w->ground[y * w->gw + x] |= GROUND_ROCKROAD;
}

static int shoulderRoom2(const World *w, int x, int y)   /* ours: open land */
{
	int k;
	if (x < 0 || y < 0 || x >= w->gw || y >= w->gh) return 0;
	k = y * w->gw + x;
	return !w->blocked[k] && !(w->ground[k] & (GROUND_WATER | GROUND_FOREST | GROUND_CRYSTAL));
}

static void roadPut2(Sim *s, int x, int y, int type, int owner)
{
	static const int dx[4] = { 0, 1, 0, -1 }, dy[4] = { -1, 0, 1, 0 }, bit[4] = { 4, 8, 1, 2 };   /* the square north of it has the road to its south, and so on (0x4c464c) */
	int d;
	roadSet2(s, x, y, type, owner, 15);
	for (d = 0; d < 4; d++) {
		int nx = x + dx[d], ny = y + dy[d], b;
		if (!shoulderRoom2(s->world, nx, ny)) continue;
		b = simRoadBits2(s, nx, ny, type);
		if (b != 15 && (b | bit[d]) != b) roadSet2(s, nx, ny, type, owner, b | bit[d]);
	}
}

/* bridges */
static void bridgeGround2(Sim *s, int k, int land)       /* its four squares: land while it is there and out, else what lies underneath */
{
	World *w = s->world;
	const Thing *t = &w->thing[k];
	int x0 = t->x / WORLD_SQ, y0 = t->y / WORLD_SQ, x, y, i;
	for (y = y0; y < y0 + 2 && y < w->gh; y++)
		for (x = x0; x < x0 + 2 && x < w->gw; x++) {
			int sq = y * w->gw + x;
			if (land) { w->blocked[sq] = 0; w->ground[sq] &= (uint8_t)~GROUND_WATER; continue; }
			for (i = 0; i < w->nThing; i++) {                 /* another bridge over the same square holds it */
				const Thing *o = &w->thing[i];
				if (i != k && o->kind == THING_BRIDGE && !o->hidden && (o->type == WW2_BRIDGE || o->frame) && x >= o->x / WORLD_SQ && y >= o->y / WORLD_SQ && x < o->x / WORLD_SQ + 2 && y < o->y / WORLD_SQ + 2) break;
			}
			if (i < w->nThing || !w->under) continue;
			w->blocked[sq] = (w->under[sq] & WORLD_UNDER_BLOCKED) != 0;
			if (w->under[sq] & WORLD_UNDER_WATER) w->ground[sq] |= GROUND_WATER;
			if (s->occ[sq]) {                                 /* who stood on it and cannot be there now (0x44f000) */
				Unit *v = &s->unit[s->occ[sq] - 1];
				if (v->state == UNIT_ALIVE && !canStand(w, v, x, y)) hurt(s, NULL, v, v->hp + 1);
			}
		}
	pathsStale();
}

static void hurtBridge2(Sim *s, Unit *by, int k, int dmg)   /* 0x44fb30, classes 4 and 5 */
{
	Thing *t = &s->world->thing[k];
	if (t->kind != THING_BRIDGE || !s->bhp[k] || (by && by->owner == t->owner) || blastOwner2 == (int)t->owner || --dmg <= 0) return;   /* the help: armour 1 */
	if (s->bhp[k] > dmg) { s->bhp[k] = (uint16_t)(s->bhp[k] - dmg); return; }
	s->bhp[k] = 0;
	t->hidden = 1;                                         /* out of bridgeAt's sight before its squares are given back */
	bridgeGround2(s, k, 0);
	t->kind = THING_GONE;
	event(s, SIM_EV_WALL_BROKEN, k, (int32_t)t->x << 8, (int32_t)t->y << 8);
}

int simToggleBridge2(Sim *s, int owner, int k)           /* order 0xdd: +8 between 1 (out) and 0 (drawn in) */
{
	Thing *t;
	if (!rules2 || k < 0 || k >= s->world->nThing) return -1;
	t = &s->world->thing[k];
	if (t->kind != THING_BRIDGE || t->type != WW2_CONTROL || t->hidden || (int)t->owner != owner || !s->bhp[k] || !t->set || t->set->count < 2) return -1;
	t->frame = (uint16_t)!t->frame;
	bridgeGround2(s, k, t->frame != 0);
	return 0;
}

static int bridgeRoom2(const Sim *s, int x, int y)       /* 0x4122a0: all four squares on ground that takes one, with nothing on them */
{
	const World *w = s->world; int dx, dy;
	if (x < 0 || y < 0 || x + 1 >= w->gw || y + 1 >= w->gh || !w->under) return 0;
	for (dy = 0; dy < 2; dy++)
		for (dx = 0; dx < 2; dx++) {
			int sq = (y + dy) * w->gw + x + dx;
			if (!(w->under[sq] & WORLD_UNDER_BRIDGE) || (w->under[sq] & WORLD_UNDER_BLOCKED) || w->blocked[sq] || s->occ[sq]) return 0;
			if (bridgeAt(w, x + dx, y + dy) >= 0 || simSetAt2(s, x + dx, y + dy) >= 0 || (w->ground[sq] & (GROUND_OFFWALL | GROUND_ROCKROAD))) return 0;
		}
	return 1;
}

int simSetAt2(const Sim *s, int x, int y);
static int setAdd2(Sim *s, int owner, int kind, int x, int y, int by)
{
	World *w = s->world;
	int k = worldAddThing(w, x, y, THING_WALL, kind, owner, worldSet(w, 0, 846), (unsigned)kind);
	if (k < 0) return -1;
	w->thing[k].ox = WORLD_ANCHOR_X; w->thing[k].oy = WORLD_ANCHOR_Y;
	s->item[k] = 0; s->itemAmt[k] = (uint16_t)by; s->bhp[k] = kind == WW2_ALARM ? ALARM2_HP : 0;
	if (kind == WW2_TRIP) w->ground[y * w->gw + x] |= GROUND_MINE;
	return k;
}

int simSetAt2(const Sim *s, int x, int y)
{
	const World *w = s->world; int i;
	if (!rules2) return -1;
	for (i = 0; i < w->nThing; i++) {
		const Thing *t = &w->thing[i];
		if (t->kind == THING_WALL && t->type >= WW2_TRIP && t->type <= WW2_ALARM && t->x / WORLD_SQ == x && t->y / WORLD_SQ == y) return i;
	}
	return -1;
}

static int setRoom2(const Sim *s, int what, int x, int y, int self)   /* self: 1 + a unit that may be standing there (the builder, who steps off first), 0 nobody; may it be laid there: open land, and no mine or alarm there already (taken from 0x409410: where a unit could stand) */
{
	const World *w = s->world; int k, dx, dy;
	if (x < 0 || y < 0 || x >= w->gw || y >= w->gh) return 0;
	if (what == LAY2_BRIDGE || what == LAY2_CONTROL) return bridgeRoom2(s, x, y);
	k = y * w->gw + x;
	if (w->blocked[k] || (w->ground[k] & (GROUND_FOREST | GROUND_WATER | GROUND_CRYSTAL))) return 0;
	if (what == LAY2_ROAD) {                               /* 0x42f300: no water on the eight squares round it; and not on a bridge, a wall or a road's own square */
		for (dy = -1; dy <= 1; dy++)
			for (dx = -1; dx <= 1; dx++)
				if (x + dx >= 0 && y + dy >= 0 && x + dx < w->gw && y + dy < w->gh && w->under && (w->under[(y + dy) * w->gw + x + dx] & WORLD_UNDER_WATER)) return 0;
		return !(w->ground[k] & GROUND_OFFWALL) && bridgeAt(w, x, y) < 0 && simRoadBits2(s, x, y, WW2_ROAD_HUMAN) != 15 && simRoadBits2(s, x, y, WW2_ROAD_YAVAUN) != 15;
	}
	if (what == LAY2_BARRICADE || what == LAY2_FENCE)      /* nobody on it, nothing set there, not on a bridge */
		return (!s->occ[k] || s->occ[k] == self) && !(w->ground[k] & GROUND_OFFWALL) && simSetAt2(s, x, y) < 0 && bridgeAt(w, x, y) < 0;
	return what == LAY2_BOMB || simSetAt2(s, x, y) < 0;
}

int simLayRoom2(const Sim *s, int ui, int what, int x, int y)
{
	if (!rules2 || ui < 0 || ui >= s->nUnit || what < 0 || what >= LAY2_KINDS) return 0;
	return setRoom2(s, what, x, y, ui + 1);
}

static int bridgePut2(Sim *s, int x, int y, int type, int owner)   /* 0x42c740: a bridge (RES.001 885), a control bridge (884) out at once */
{
	World *w = s->world;
	const D3gr *set = worldSet(w, 0, type == WW2_BRIDGE ? 885u : 884u);
	int k = set && set->count > (type == WW2_CONTROL) ? worldAddThing(w, x, y, THING_BRIDGE, (unsigned)type, (unsigned)owner, set, type == WW2_CONTROL) : -1;
	if (k < 0) return -1;
	s->item[k] = 0; s->itemAmt[k] = 0; s->bhp[k] = type == WW2_BRIDGE ? BRIDGE2_HP : CONTROL2_HP;
	bridgeGround2(s, k, 1);
	return k;
}

int simPlaceSet2(Sim *s, int owner, int kind, int x, int y)
{
	if (!rules2) return -1;
	if (kind == WW2_BARRICADE || kind == WW2_FENCE) return setRoom2(s, kind == WW2_BARRICADE ? LAY2_BARRICADE : LAY2_FENCE, x, y, 0) ? wallPut2(s, x, y, kind, owner) : -1;
	if (kind == WW2_ROAD_HUMAN || kind == WW2_ROAD_YAVAUN) { if (!setRoom2(s, LAY2_ROAD, x, y, 0)) return -1; roadPut2(s, x, y, kind, owner); return pieceAt2(s->world, x, y, kind); }
	if (kind == WW2_BRIDGE || kind == WW2_CONTROL) return setRoom2(s, LAY2_BRIDGE, x, y, 0) ? bridgePut2(s, x, y, kind, owner) : -1;
	if (kind < WW2_TRIP || kind > WW2_ALARM || !setRoom2(s, LAY2_TRIP, x, y, 0)) return -1;
	return setAdd2(s, owner, kind, x, y, 0);
}

int simLayPrice2(const Sim *s, int what, int *butanium)
{
	if (what < 0 || what >= LAY2_KINDS) return 0;
	if (butanium) *butanium = s->laid2[what].butanium;
	return s->laid2[what].price;
}

int simMayLay2(const Sim *s, int ui, int what)
{
	const Unit *u; int c, need;
	if (!rules2 || ui < 0 || ui >= s->nUnit || what < 0 || what > LAY2_BOMB) return SIM_CANNOT;
	u = &s->unit[ui];
	if (u->state != UNIT_ALIVE || u->owner < 1 || u->owner > 8) return SIM_CANNOT;
	if (what < LAY2_TRIP) {                                /* 0x454260: by Building; a road and a bridge 1, a barricade and a control bridge 2, a fence 3 */
		if (simSkill2(s, u, 2) < (what == LAY2_FENCE ? 3 : what == LAY2_BARRICADE || what == LAY2_CONTROL ? 2 : 1)) return SIM_CANNOT;
		return s->resources[u->owner] < s->laid2[what].ask ? SIM_NEED_RESOURCES : 0;
	}
	c = simSkill2(s, u, 3);                                /* Construction, Work Tools counted (0x425f40) */
	need = what == LAY2_TRIP ? 3 : what == LAY2_REMOTE ? 2 : what == LAY2_ALARM ? 1 : simSide2(u->type) == 1 ? 3 : 2;   /* the bomb: by the player's side in the game, here the unit's */
	if (c < need) return SIM_CANNOT;
	return s->resources[u->owner] < s->laid2[what].ask ? SIM_NEED_RESOURCES : 0;
}

int simOrderLayLine2(Sim *s, int owner, int ui, int what, int tx, int ty, int ex, int ey)
{
	Unit *u; int r, n = 0, dx = 0, dy = 0;
	if (!rules2 || ui < 0 || ui >= s->nUnit) return SIM_CANNOT;
	u = &s->unit[ui];
	if (u->owner != owner || u->stunUntil > s->tick) return SIM_CANNOT;
	if ((r = simMayLay2(s, ui, what))) return r;
	if (s->resources[owner] < s->laid2[what].price) return SIM_NEED_RESOURCES;
	if (s->butanium[owner] < s->laid2[what].butanium) return SIM_NEED_BUTANIUM;
	if (!setRoom2(s, what, tx, ty, ui + 1)) return SIM_CANNOT;
	if (what <= LAY2_FENCE && person2(s, owner)) {         /* 0x42d1a0: a person's line, along the row or the column */
		if (abs(ex - tx) >= abs(ey - ty)) { dx = ex > tx ? 1 : ex < tx ? -1 : 0; n = abs(ex - tx); }
		else { dy = ey > ty ? 1 : -1; n = abs(ey - ty); }
	}
	u->target = 0; u->targetB = 0; u->site = 0; u->wayN = 0; unroam(u); u->cast = 0; u->takeT = 0;
	u->job = JOB_LAY; u->layKind = (uint8_t)what; u->layX = (int16_t)tx; u->layY = (int16_t)ty; u->jobt = 0; u->tries = 0;
	u->layLeft = (uint8_t)(n > 255 ? 255 : n); u->layDx = (int8_t)dx; u->layDy = (int8_t)dy;
	return 0;
}

int simOrderLay2(Sim *s, int owner, int ui, int what, int tx, int ty) { return simOrderLayLine2(s, owner, ui, what, tx, ty, tx, ty); }

static void lay2(Sim *s, Unit *u)                        /* on its way to (layX, layY), or at work beside it */
{
	World *w = s->world;
	int ui = (int)(u - s->unit), what = u->layKind, tx = u->layX, ty = u->layY, d, p = u->owner;
	int big = what == LAY2_BRIDGE || what == LAY2_CONTROL, reach = big ? 2 : 1;
	if (what < 0 || what > LAY2_BOMB) { u->job = JOB_NONE; return; }
	if (u->nx >= 0) return;
	if (!u->jobt) {
		int x, y, bx = -1, by = -1, best = 1 << 30, on;
		d = abs(u->sx - tx) > abs(u->sy - ty) ? abs(u->sx - tx) : abs(u->sy - ty);
		on = u->sx >= tx && u->sy >= ty && u->sx <= tx + big && u->sy <= ty + big;
		if (d > reach || on) {
			if (u->npath) return;
			if (++u->tries > 8) { u->job = JOB_NONE; return; }   /* cannot get beside it */
			for (y = ty - reach; y <= ty + reach; y++)          /* the free square by it that is nearest */
				for (x = tx - reach; x <= tx + reach; x++) {
					int o, dd;
					if ((x >= tx && y >= ty && x <= tx + big && y <= ty + big) || x < 0 || y < 0 || x >= w->gw || y >= w->gh || !canStand(w, u, x, y)) continue;
					o = s->occ[y * w->gw + x];
					if (o && o - 1 != ui) continue;
					dd = (x - u->sx) * (x - u->sx) + (y - u->sy) * (y - u->sy);
					if (dd < best) { best = dd; bx = x; by = y; }
				}
			if (bx < 0) { u->job = JOB_NONE; return; }
			moveOne(s, ui, bx, by);
			return;
		}
		if (!setRoom2(s, what, tx, ty, 0) || s->resources[p] < s->laid2[what].price || s->butanium[p] < s->laid2[what].butanium) { u->job = JOB_NONE; return; }   /* 0x42f300: no room now, or it cannot be paid */
		s->resources[p] -= s->laid2[what].price; s->butanium[p] -= s->laid2[what].butanium;
		u->npath = 0; faceTo(u, tx - u->sx, ty - u->sy);
		u->jobt = 1;
		return;
	}
	if (u->jobt++ <= s->laid2[what].steps) return;
	u->job = JOB_NONE; u->jobt = 0;
	if (what == LAY2_BOMB) {                               /* a Chemical Bomb lying on the square (0x42c740: class 7, type 4) */
		int t = worldAddThing(w, tx, ty, THING_FEATURE, WORLD_WW2_ITEM, 0, worldSet(w, 0, 846), ITEM2_CHEMICAL);
		if (t >= 0) { w->thing[t].ox = WORLD_ANCHOR_X; w->thing[t].oy = WORLD_ANCHOR_Y; s->item[t] = ITEM2_CHEMICAL + 1; s->itemAmt[t] = 0; }
		return;
	}
	if (what >= LAY2_TRIP) {
		if (simSetAt2(s, tx, ty) < 0) setAdd2(s, p, what == LAY2_TRIP ? WW2_TRIP : what == LAY2_REMOTE ? WW2_REMOTE : WW2_ALARM, tx, ty, ui + 1);
		return;
	}
	if (!setRoom2(s, what, tx, ty, 0)) return;                /* somebody stepped onto it meanwhile: the price is lost (0x42c740 fails the same way) */
	if (big) { bridgePut2(s, tx, ty, what == LAY2_BRIDGE ? WW2_BRIDGE : WW2_CONTROL, p); return; }
	if (what == LAY2_ROAD) roadPut2(s, tx, ty, simSide2(u->type) <= 2 ? WW2_ROAD_YAVAUN : WW2_ROAD_HUMAN, p);   /* 0x42c740: by the builder's side */
	else wallPut2(s, tx, ty, what == LAY2_BARRICADE ? WW2_BARRICADE : WW2_FENCE, p);
	if (u->layLeft) {                                      /* 0x42d1a0: on to the next square of the line, while there is room and the price */
		int nx = tx + u->layDx, ny = ty + u->layDy;
		u->layLeft--;
		if (setRoom2(s, what, nx, ny, ui + 1) && s->resources[p] >= s->laid2[what].price) {
			u->job = JOB_LAY; u->layX = (int16_t)nx; u->layY = (int16_t)ny; u->tries = 0;
		}
	}
}

/* ---- War Wind II: the machines a builder makes (WARWIND2.EXE 0x4896f0 the list's click,
 * 0x490fc0 and 0x426d50 who may, 0x46e0d5 where, 0x42fc60 and 0x431340 the order, 0x427630 the new
 * unit, 0x42d350 and 0x49d990 the work; docs/formats.md "The machines a builder makes").
 * A side's build list ends with unit types: its vehicles, drones, cannons and towers. Who may
 * make one is asked like a training (the unit table's word of buildings and its research bit),
 * with four more bits of that word for the builder's Building and Construction and one for its
 * type. The list asks for the unit table's price; the order pays its own table's (make2), which
 * is not always the same. At the place the game makes the unit at once with 1 hit point (a being
 * the builder's, a vehicle nobody's until somebody gets in) and the builder adds 2 every step
 * from the 8th on, until it has its type's; then the order is over. A builder called away
 * leaves the machine as it is.
 * Different here, the engine's units standing on one square each: a machine for 2 x 2 squares
 * needs them all but stands on the first (a boat on the first of them that is water); the
 * builder stands within 1 square of it (the game: 1 or 2 by the way it faces) and is not sent
 * off a square of the block (the game wants the block empty). The game counts a made unit for
 * its player; the engine has no such count. A machine does nothing itself while its builder is
 * at work on it, which is assumed: no rule for it was found in the code read. ---- */
int simMakeKind2(const Sim *s, int type)
{
	static const uint8_t block[] = { 44, 46, 58, 59, 78, 80, 81, 82 };   /* 0x4896f0: the pointer for 2 x 2 squares (0x15) */
	unsigned i;
	if (!rules2 || type < 12 || type >= 104 || !s->make2[type].price) return -1;
	if (type == WW2_BIODROID) return MAKE2_SELF;
	if (type == WW2_SKIFF) return MAKE2_SKIFF;             /* pointer 0x16 */
	if (type == WW2_STINGRAY) return MAKE2_BOAT;           /* pointer 0x17 */
	for (i = 0; i < sizeof block; i++) if (block[i] == type) return MAKE2_BLOCK;
	return MAKE2_ONE;                                      /* pointer 0x19 */
}

int simMakePrice2(const Sim *s, int type, int *butanium)
{
	if (simMakeKind2(s, type) < 0) return 0;
	if (type == WW2_BIODROID) { if (butanium) *butanium = s->stats[type].priceButanium; return s->stats[type].price; }   /* 0x43c030 order 0x60: the unit table's */
	if (butanium) *butanium = s->make2[type].butanium;
	return s->make2[type].price;
}

int simMayMake2(const Sim *s, int ui, int type)
{
	static const uint8_t lo[5] = { 0, 12, 31, 49, 66 }, hi[5] = { 0, 30, 48, 65, 85 };   /* 0x490fc0: a side's own types */
	const Unit *u; const UnitStats *t; uint32_t need; unsigned i; int side, p;
	if (!rules2 || ui < 0 || ui >= s->nUnit || simMakeKind2(s, type) < 0) return SIM_CANNOT;
	u = &s->unit[ui]; p = u->owner; side = simSide2(u->type); t = &s->stats[type];
	if (u->state != UNIT_ALIVE || p < 1 || p > 8 || side < 1 || type < lo[side] || type > hi[side]) return SIM_CANNOT;
	if (simForbidden2(s, type)) return SIM_FORBIDDEN;      /* 0x426d50 */
	need = t->trainer;
	for (i = 0; i < sizeof need2 / sizeof *need2; i++)
		if ((need & need2[i].bit) && !owns2(s, p, need2[i].a, need2[i].b)) return SIM_NEED_BUILDING;
	if (((need & 0x1000) && simSkill2(s, u, 2) < 2) || ((need & 0x2000) && simSkill2(s, u, 2) < 3)) return SIM_CANNOT;   /* Building */
	if (((need & 0x4000) && simSkill2(s, u, 3) < 1) || ((need & 0x8000) && simSkill2(s, u, 3) < 2) || ((need & 0x10000) && simSkill2(s, u, 3) < 3)) return SIM_CANNOT;   /* Construction */
	if ((need & 0x20000) && u->type != WW2_TECHIE) return SIM_CANNOT;
	if (t->special & ~s->discovered[p]) return SIM_FORBIDDEN;
	if (s->resources[p] < t->price) return SIM_NEED_RESOURCES;
	if (s->butanium[p] < t->priceButanium) return SIM_NEED_BUTANIUM;
	if (s->food && s->supplies[p] < t->priceSupplies) return SIM_NEED_SUPPLIES;
	return 0;
}

static int landFree2(const Sim *s, int x, int y, int bare)   /* 0x409410: land a unit may stand on with nobody there; bare: and nothing laid on it but a road */
{
	const World *w = s->world; int k;
	if (x < 0 || y < 0 || x >= w->gw || y >= w->gh) return 0;
	k = y * w->gw + x;
	if (w->blocked[k] || (w->ground[k] & GROUND_WATER) || s->occ[k]) return 0;
	return !bare || (!(w->ground[k] & GROUND_OFFWALL) && simSetAt2(s, x, y) < 0);
}

static int waterFree2(const Sim *s, int x, int y)
{
	const World *w = s->world;
	return x >= 0 && y >= 0 && x < w->gw && y < w->gh && (w->ground[y * w->gw + x] & GROUND_WATER) && !s->occ[y * w->gw + x];
}

/* Where the machine itself will stand for a place (x, y): the place, or for a boat the first
 * square of its block that is water. 0 with no room. */
static int makeSpot2(const Sim *s, int type, int x, int y, int *mx, int *my)
{
	const World *w = s->world; int b, n = 0, dx, dy;
	*mx = x; *my = y;
	switch (simMakeKind2(s, type)) {
	case MAKE2_ONE: return landFree2(s, x, y, 1);          /* 0x409410 with -4 */
	case MAKE2_BLOCK:                                      /* 0x49bd80 with -6: all four */
		for (b = 0; b < 4; b++) if (!landFree2(s, x + (b & 1), y + (b >> 1), 0)) return 0;
		return 1;
	case MAKE2_SKIFF:                                      /* 0x409410 with -8, and 0x46dc20: land to stand on beside it */
		if (!waterFree2(s, x, y)) return 0;
		for (dy = -1; dy <= 1; dy++) for (dx = -1; dx <= 1; dx++) if ((dx || dy) && landFree2(s, x + dx, y + dy, 0)) return 1;
		return 0;
	case MAKE2_BOAT:                                       /* 0x49bd80 with -5: no building, bridge or rock on the four, and just two of them water with nobody on it */
		for (b = 3; b >= 0; b--) {
			int bx = x + (b & 1), by = y + (b >> 1);
			if (bx < 0 || by < 0 || bx >= w->gw || by >= w->gh || w->blocked[by * w->gw + bx] || bridgeAt(w, bx, by) >= 0) return 0;
			if (waterFree2(s, bx, by)) { n++; *mx = bx; *my = by; }
		}
		return n == 2;
	}
	return 0;
}

int simMakeRoom2(const Sim *s, int type, int x, int y) { int mx, my; return rules2 && makeSpot2(s, type, x, y, &mx, &my); }

#define BIO2_STEPS   (100 * SIM_HZ / 16)                 /* 0x43c030 order 0x60: 100 of the game's steps */

int simOrderMake2(Sim *s, int owner, int ui, int type, int tx, int ty)
{
	Unit *u; int r, kind, mx, my;
	if (!rules2 || ui < 0 || ui >= s->nUnit) return SIM_CANNOT;
	u = &s->unit[ui];
	if (u->owner != owner || u->stunUntil > s->tick) return SIM_CANNOT;
	if ((r = simMayMake2(s, ui, type))) return r;
	kind = simMakeKind2(s, type);
	if (kind == MAKE2_SELF) {                              /* paid at the order (0x478ed0 with the unit table's price) */
		const UnitStats *t = &s->stats[type];
		s->resources[owner] -= t->price; s->butanium[owner] -= t->priceButanium;
		if (s->food) s->supplies[owner] -= t->priceSupplies;
		tx = u->sx; ty = u->sy;
	} else {
		if (s->resources[owner] < s->make2[type].price) return SIM_NEED_RESOURCES;
		if (s->butanium[owner] < s->make2[type].butanium) return SIM_NEED_BUTANIUM;
		if (s->food && s->supplies[owner] < s->make2[type].supplies) return SIM_NEED_SUPPLIES;
		if (!makeSpot2(s, type, tx, ty, &mx, &my)) return SIM_CANNOT;
	}
	u->target = 0; u->targetB = 0; u->site = 0; u->wayN = 0; unroam(u); u->cast = 0; u->takeT = 0; u->repairB = 0;
	if (kind == MAKE2_SELF) { u->npath = 0; }
	u->job = JOB_VEHICLE; u->vehType = (uint8_t)type; u->vehX = (int16_t)tx; u->vehY = (int16_t)ty; u->jobt = 0; u->tries = 0; u->making = 0;
	return 0;
}

/* By how the type moves. In the air a unit goes over anything; so does one that only flies even
 * while it stands, as far as finding its way goes: it takes off before it moves (fly2). The two
 * drones are not ordered to fly or land and stay as they were: over anything. One that flies and
 * walks is a walker while it is down. */
static void setMover2(const Sim *s, Unit *u)
{
	int mv = s->stats[u->type].move;
	if (u->under) { u->amphib = 2; u->swims = 0; return; }   /* the Burrower under the ground goes under anything (0x42d770, 0x444cb0) */
	if ((mv & WW2_MOVE_FLY) && (u->air || u->lift > 0 || mv == WW2_MOVE_FLY || !simFlies2(s, u->type))) { u->amphib = 2; u->swims = 0; return; }   /* taking off: where it is sent now, it goes by air */
	mv &= ~WW2_MOVE_FLY;
	u->amphib = (mv & WW2_MOVE_HOVER) || ((mv & WW2_MOVE_WATER) && (mv & (WW2_MOVE_NORMAL | WW2_MOVE_ROADSTER | WW2_MOVE_OFFROAD)));
	u->swims = !u->amphib && (mv & WW2_MOVE_WATER);
}

/* ---- War Wind II: Fly, Land and Unload (sim.h) ---- */
int simFlies2(const Sim *s, int type) { return rules2 && (unsigned)type < 256 && (s->stats[type].move & WW2_MOVE_FLY) && type != 28 && type != 29; }
static int onlyFlies2(const Sim *s, const Unit *u) { return simFlies2(s, u->type) && s->stats[u->type].move == WW2_MOVE_FLY; }
int simGrounded2(const Sim *s, int unit) { return rules2 && unit >= 0 && unit < s->nUnit && onlyFlies2(s, &s->unit[unit]) && !s->unit[unit].air; }

static int downAt2(const Sim *s, const Unit *u, int x, int y)   /* could it stand on this square once it is down? */
{
	Unit g = *u; int mv = s->stats[u->type].move & ~WW2_MOVE_FLY;
	g.air = 0; g.lift = 0; g.in[2] = g.out[2] = 0;
	if (!mv) mv = WW2_MOVE_NORMAL;                            /* one that only flies: where a walker could stand (assumed) */
	g.amphib = (mv & WW2_MOVE_HOVER) || ((mv & WW2_MOVE_WATER) && (mv & (WW2_MOVE_NORMAL | WW2_MOVE_ROADSTER | WW2_MOVE_OFFROAD)));
	g.swims = !g.amphib && (mv & WW2_MOVE_WATER);
	return canStand(s->world, &g, x, y);
}

static int mayLand2(const Sim *s, const Unit *u)         /* 0x409360: as if it were down, may it stand here? Ours: the square is its own already (no two levels) */
{
	if (!u->air || u->lift || u->type == 84 || u->type == 85) return 0;   /* the two satellites stay up */
	return downAt2(s, u, u->sx, u->sy);
}

static void rise2(const Sim *s, Unit *u) { u->lift = 1; u->wish2 = 0; u->facing = simIsVehicle(u->type) ? 3 : 1; setMover2(s, u); }   /* the frames of taking off are of one direction (0x49bad0, 0x428670) */
static void land2(Sim *s, Unit *u)
{
	u->air = 0; u->lift = -LIFT2_STEPS; u->wish2 = 0; u->npath = 0;
	u->facing = simIsVehicle(u->type) ? 3 : 1;              /* order 0xac: 1 for a being, 3 for a vehicle */
	setMover2(s, u);
}

/* A flier's step; 1 while it is taking off or landing, when it does nothing else. */
static int fly2(Sim *s, Unit *u)
{
	if (!simFlies2(s, u->type)) return 0;
	if (u->lift > 0) {
		if (++u->lift > LIFT2_STEPS) { u->lift = 0; u->air = 1; setMover2(s, u); }
		return 1;
	}
	if (u->lift < 0) { u->lift++; return 1; }
	if (u->nx >= 0) return 0;                                 /* between two squares */
	if (!u->air) {
		if (u->wish2 == 1 || (onlyFlies2(s, u) && (u->owner || !simIsVehicle(u->type)) && u->npath)) { rise2(s, u); return 1; }   /* ordered up, or one that only flies asked to go (0x434da0; not a vehicle with nobody in it) */
		u->wish2 = 0;
		if (onlyFlies2(s, u)) u->npath = 0;                   /* down it goes nowhere (a vehicle with nobody in it) */
		return 0;
	}
	if (u->wish2 == 2) { u->wish2 = 0; if (mayLand2(s, u)) { land2(s, u); return 1; } }
	return 0;
}

/* ---- War Wind II: Berserk and Explore (sim.h; WARWIND2.EXE 0x487e60, 0x4365f0, 0x40a590,
 * 0x425a50, 0x4260d0, 0x425be0, 0x44fb30, 0x432a70; 0x472e60, 0x43c030 order 0xe5, 0x402bf0) ----
 * Berserk is a Rage Potion's timer (250 steps on the same slot) under another status bit: twice
 * the damage, the fire delay times 0.75, one speed number up, and nothing hurts the unit; when
 * the time is up it dies. Explore gives the unit the wander instruction (roam2) in the
 * direction of the click, with a mark that the next order takes it off again. */
int simCanBerserk2(const Sim *s, int unit)
{
	const Unit *u;
	if (!rules2 || unit < 0 || unit >= s->nUnit) return 0;
	u = &s->unit[unit];
	return u->state == UNIT_ALIVE && u->type == 30 && u->owner && !u->berserk;
}

int simOrderBerserk2(Sim *s, int owner, int unit)
{
	Unit *u;
	if (!simCanBerserk2(s, unit) || s->unit[unit].owner != owner) return -1;
	u = &s->unit[unit];
	u->berserk = 1; u->diesAt = s->tick + 250;
	u->target = 0; u->targetB = 0; u->job = JOB_NONE; u->site = 0; u->cast = 0; u->wayN = 0; unroam(u); u->tame = 0; u->npath = 0;   /* it stands (state 0) */
	if (u->nx >= 0) { u->path[0][0] = u->nx; u->path[0][1] = u->ny; u->npath = 1; }
	return 0;
}

int simCanExplore2(const Sim *s, int unit)
{
	const Unit *u;
	if (!rules2 || unit < 0 || unit >= s->nUnit) return 0;
	u = &s->unit[unit];
	return u->state == UNIT_ALIVE && u->owner && s->stats[u->type].speed && !simGrounded2(s, unit) && u->type != 28 && u->type != 29 && !u->under && !u->dig;
}

int simOrderExplore2(Sim *s, int owner, int unit, int dir)
{
	Unit *u;
	if (!simCanExplore2(s, unit) || s->unit[unit].owner != owner || dir < 0 || dir > 7) return -1;
	u = &s->unit[unit];
	u->target = 0; u->targetB = 0; u->job = JOB_NONE; u->site = 0; u->cast = 0; u->wayN = 0; u->tame = 0; u->npath = 0;
	if (u->nx >= 0) { u->path[0][0] = u->nx; u->path[0][1] = u->ny; u->npath = 1; }
	u->roam = (uint8_t)(0x80 | (1 + dir)); u->routeAt = 0;
	return 0;
}

int simRoam2(Sim *s, int unit, int dir)
{
	Unit *u;
	if (!rules2 || unit < 0 || unit >= s->nUnit || dir < 0 || dir > 7) return -1;
	u = &s->unit[unit];
	if (u->state != UNIT_ALIVE || !s->stats[u->type].speed || u->under || u->dig) return -1;
	u->roam = (uint8_t)(0x80 | (1 + dir)); u->routeAt = 0;
	return 0;
}

int simExploring2(const Sim *s, int unit) { return rules2 && unit >= 0 && unit < s->nUnit && (s->unit[unit].roam & 0x80) ? (s->unit[unit].roam & 0x7f) : 0; }

int simDir8(int dx, int dy)                               /* 0 up, then clockwise, as roam2 counts */
{
	int ax = abs(dx), ay = abs(dy);
	if (2 * ay < ax) return dx > 0 ? 2 : 6;
	if (2 * ax < ay) return dy > 0 ? 4 : 0;
	return dx > 0 ? (dy > 0 ? 3 : 1) : (dy > 0 ? 5 : 7);
}

/* ---- War Wind II: Burrow (sim.h; WARWIND2.EXE 0x487e60 bit 9, 0x43c030 orders 0xae and 0xaf,
 * 0x427f30 the two counters, 0x42fc60 and 0x42e0f0 state 0xad, 0x444cb0 and 0x42d770 the way
 * under anything, 0x453ae0 no target, 0x432a70 nothing on the ground touches it, 0x40b420 and
 * 0x487e60 no orders, 0x49bad0 frames 22-26) ----
 * The order takes the square clicked or, where the Burrower could not stand there, the next
 * one towards itself, and so on back to its own square. It goes under in five frames, then
 * travels; where its way ends and it can stand, it comes up in the same five frames backwards.
 * Ours: under the ground it still holds its square (one level, as with fliers), so its way
 * goes round other units; it is not drawn; where it cannot stand at the end of its way (the
 * game waits there) it makes for the nearest free square within eight where it can. */
int simCanBurrow2(const Sim *s, int unit)
{
	const Unit *u;
	if (!rules2 || unit < 0 || unit >= s->nUnit) return 0;
	u = &s->unit[unit];
	return u->state == UNIT_ALIVE && u->type == 26 && u->owner && !u->under && !u->dig;
}

int simBurrowed2(const Sim *s, int unit)
{
	const Unit *u;
	if (!rules2 || unit < 0 || unit >= s->nUnit) return 0;
	u = &s->unit[unit];
	return u->dig > 0 || u->wish2 == 3 ? 1 : u->under ? 2 : u->dig < 0 ? 3 : 0;
}

static int upAt2(const Sim *s, const Unit *u, int x, int y)   /* could it stand on this square once it is up? */
{
	Unit g = *u;
	g.under = 0; g.dig = 0; g.in[2] = g.out[2] = 0;
	setMover2(s, &g);
	return canStand(s->world, &g, x, y);
}

int simOrderBurrow2(Sim *s, int owner, int unit, int sx, int sy)
{
	const World *w = s->world; Unit *u; int x = sx, y = sy;
	if (!simCanBurrow2(s, unit) || s->unit[unit].owner != owner || sx < 0 || sy < 0 || sx >= w->gw || sy >= w->gh) return -1;
	u = &s->unit[unit];
	while ((x != u->sx || y != u->sy) && !upAt2(s, u, x, y)) {   /* back towards itself until it could stand there (0x43c030, order 0xae) */
		x += (u->sx > x) - (u->sx < x); y += (u->sy > y) - (u->sy < y);
	}
	u->digX = (int16_t)x; u->digY = (int16_t)y;
	u->npath = 0; u->job = JOB_NONE; u->target = 0; u->targetB = 0; u->wayN = 0; unroam(u); u->swing = 0; u->selected = 0;
	if (u->nx >= 0) { u->path[0][0] = u->nx; u->path[0][1] = u->ny; u->npath = 1; u->wish2 = 3; }   /* between two squares: from the next one */
	else { u->dig = 1; u->wish2 = 0; }
	return 0;
}

/* The Burrower's step; 1 while it is going under or coming up, when it does nothing else. */
static int burrow2(Sim *s, Unit *u)
{
	const World *w = s->world; Thing *t = &s->world->thing[u->thing];
	int ui = (int)(u - s->unit), r, x, y, bx = -1, by = -1, best = 1 << 30;
	if (u->type != 26) return 0;
	if (u->dig > 0) {
		u->selected = 0;                                      /* no orders from here on (0x40b420, 0x487e60) */
		if (++u->dig > 5 * LIFT2_STEP) {
			u->dig = 0; u->under = 1; u->tries = 0; t->hidden = 1;
			u->npath = 0; u->wayN = 0; unroam(u); u->job = JOB_NONE; u->target = 0; u->targetB = 0;   /* whatever it was told while it went under */
			setMover2(s, u);
			if (u->sx != u->digX || u->sy != u->digY) moveOne(s, ui, u->digX, u->digY);
		}
		return 1;
	}
	if (u->dig < 0) { u->dig++; return 1; }
	if (u->wish2 == 3) {
		if (u->nx >= 0 || u->npath) return 0;
		u->wish2 = 0; u->dig = 1;
		return 1;
	}
	if (!u->under) return 0;
	u->selected = 0; u->target = 0; u->targetB = 0; u->job = JOB_NONE; u->wayN = 0; unroam(u);   /* no orders, no fight (0x40b420, 0x487e60) */
	if (u->nx >= 0 || u->npath) return 0;                    /* on its way */
	if ((u->sx != u->digX || u->sy != u->digY) && u->tries < 4) { u->tries++; moveOne(s, ui, u->digX, u->digY); return 0; }
	if (upAt2(s, u, u->sx, u->sy)) {                         /* 0x42fc60, state 0xad: there, and it may stand: up (order 0xaf) */
		u->under = 0; u->dig = (int8_t)-(5 * LIFT2_STEP); t->hidden = 0;
		setMover2(s, u);
		return 1;
	}
	if (u->repath) { u->repath--; return 0; }
	u->repath = SIM_HZ / 2;
	for (r = 1; r <= 8 && bx < 0; r++)
		for (y = u->sy - r; y <= u->sy + r; y++)
			for (x = u->sx - r; x <= u->sx + r; x++) {
				int d;
				if (x < 0 || y < 0 || x >= w->gw || y >= w->gh || s->occ[y * w->gw + x] || !upAt2(s, u, x, y)) continue;
				d = (x - u->sx) * (x - u->sx) + (y - u->sy) * (y - u->sy);
				if (d < best) { best = d; bx = x; by = y; }
			}
	if (bx >= 0) { u->digX = (int16_t)bx; u->digY = (int16_t)by; u->tries = 0; moveOne(s, ui, bx, by); }
	return 0;
}

/* A flier with something to attack (0x42e0f0), on its square: a unit (v) or a building (k). One
 * that only flies and is down takes off first. One that also walks and is up, with the target
 * in reach, comes down to fight if it may land; if not it goes on towards the target. Ours: at
 * the end of that way and still over a place it cannot come down on (water, a building, the
 * target itself), it makes for the nearest square within reach of the target where it can.
 * 1: it does not attack this step. */
static int airFight2(Sim *s, Unit *u, int inReach, const Unit *v, int k, int range)
{
	const World *w = s->world; int r, x, y;
	if (!simFlies2(s, u->type) || u->lift) return 0;
	if (onlyFlies2(s, u)) {
		if (!u->air && (u->owner || !simIsVehicle(u->type))) { rise2(s, u); return 1; }
		return 0;
	}
	if (!u->air || !inReach) return 0;
	if (mayLand2(s, u)) { land2(s, u); return 1; }
	if (u->npath) return 1;                                 /* on its way */
	if (u->repath) { u->repath--; return 1; }
	u->repath = SIM_HZ / 2;
	for (r = 1; r <= 8; r++)
		for (y = u->sy - r; y <= u->sy + r; y++)
			for (x = u->sx - r; x <= u->sx + r; x++) {
				Unit g;
				if ((abs(x - u->sx) != r && abs(y - u->sy) != r) || x < 0 || y < 0 || x >= w->gw || y >= w->gh || s->occ[y * w->gw + x] || !downAt2(s, u, x, y)) continue;
				g = *u; g.sx = (int16_t)x; g.sy = (int16_t)y;
				if ((v ? squaresApart(&g, v) : buildingDist(s, &g, k, NULL, NULL)) > range) continue;
				findPath(s, u, u->sx, u->sy, x, y, 0);
				if (u->npath) return 1;
			}
	return 1;
}

int simCanFly2(const Sim *s, int unit)
{
	const Unit *u;
	if (!rules2 || unit < 0 || unit >= s->nUnit) return 0;
	u = &s->unit[unit];
	return u->state == UNIT_ALIVE && simFlies2(s, u->type) && !u->air && !u->lift;
}

int simOrderFly2(Sim *s, int owner, int unit)
{
	Unit *u;
	if (!simCanFly2(s, unit) || s->unit[unit].owner != owner) return -1;
	u = &s->unit[unit];
	u->npath = 0; u->job = JOB_NONE; u->target = 0; u->targetB = 0; u->wayN = 0; unroam(u); u->swing = 0;
	if (u->nx >= 0) { u->path[0][0] = u->nx; u->path[0][1] = u->ny; u->npath = 1; u->wish2 = 1; }   /* between two squares: from the next one */
	else rise2(s, u);
	return 0;
}

int simCanLand2(const Sim *s, int unit) { return rules2 && unit >= 0 && unit < s->nUnit && s->unit[unit].state == UNIT_ALIVE && mayLand2(s, &s->unit[unit]); }

int simOrderLand2(Sim *s, int owner, int unit)
{
	Unit *u;
	if (!simCanLand2(s, unit) || s->unit[unit].owner != owner) return -1;
	u = &s->unit[unit];
	u->npath = 0; u->job = JOB_NONE; u->target = 0; u->targetB = 0; u->wayN = 0; unroam(u); u->swing = 0;
	if (u->nx >= 0) { u->path[0][0] = u->nx; u->path[0][1] = u->ny; u->npath = 1; u->wish2 = 2; }   /* on the next square, if it may land there */
	else land2(s, u);
	return 0;
}

int simCanUnload2(const Sim *s, int unit)
{
	const Unit *v;
	if (!rules2 || unit < 0 || unit >= s->nUnit) return 0;
	v = &s->unit[unit];
	return v->state == UNIT_ALIVE && !v->under && !v->dig && (simIsVehicle(v->type) || v->type == WW2_MOUNT) && simPassengers(v) > 0;   /* bit 19: a vehicle with somebody in it, and the mounted Cavalier */
}

/* The rider is off (order 0xe1 of 0x42fc60, 0x4293a0, 0x4264e0): what the mount carried lies on
 * the ground (the game: on the squares round it, from the one it faces on; here from its own
 * square out), and it is a Bonca again, its old owner's, with its share of life. */
static void dismounted2(Sim *s, Unit *v)
{
	int old = v->wasOwner;
	dropAll(s, v);
	giveUnit(s, v, old);
	v->wasOwner = 0; v->autoT = 0; v->wayN = 0; unroam(v); v->route = 0; v->tame = 0;
	becomes(s, v, 0);
	setMover2(s, v); setFrame(s, v);
}

/* The riders out (0x49c510, 0x49c070): each onto the first of the eight squares round the vehicle
 * it can stand on with nobody there, from the one the vehicle faces on clockwise; the first that
 * finds none stays in with those after it. With the last one out the vehicle is nobody's and, if
 * it was in the air, down. Not there: the game's search farther out past its own units, and its
 * counts of supplies. The number that got out. */
static int ridersOut2(Sim *s, Unit *v)
{
	static const int8_t dx[8] = { 0, 1, 1, 1, 0, -1, -1, -1 }, dy[8] = { -1, -1, 0, 1, 1, 1, 0, -1 };
	World *w = s->world; int j, d, out = 0;
	if (v->nx >= 0 || v->lift) return 0;                     /* on the move: nobody gets out */
	for (j = 0; j < SIM_CARGO; j++) {
		Unit *p; int x = -1, y = -1;
		if (!v->cargo[j]) continue;
		p = &s->unit[v->cargo[j] - 1];
		p->in[2] = p->out[2] = 0;
		for (d = 0; d < 8 && x < 0; d++) {
			int cx = v->sx + dx[(v->facing + d) & 7], cy = v->sy + dy[(v->facing + d) & 7];
			if (cx < 0 || cy < 0 || cx >= w->gw || cy >= w->gh || !canStand(w, p, cx, cy) || s->occ[cy * w->gw + cx]) continue;
			x = cx; y = cy;
		}
		if (x < 0) break;
		v->cargo[j] = 0; p->aboard = 0; p->state = UNIT_ALIVE; p->job = JOB_NONE; p->target = 0; p->npath = 0;
		p->sx = (int16_t)x; p->sy = (int16_t)y; p->nx = p->ny = -1; p->facing = v->type == WW2_MOUNT ? 3 : v->facing;   /* off a mount it faces 3 (order 0xe1) */
		p->x = (x * WORLD_SQ) << 8; p->y = (y * WORLD_SQ) << 8;
		s->occ[y * w->gw + x] = (uint16_t)((p - s->unit) + 1);
		w->thing[p->thing].x = x * WORLD_SQ; w->thing[p->thing].y = y * WORLD_SQ; w->thing[p->thing].hidden = 0;
		out++;
	}
	if (out && !simPassengers(v) && v->type == WW2_MOUNT) dismounted2(s, v);
	else if (out && !simPassengers(v)) {
		v->owner = 0; w->thing[v->thing].owner = 0; v->selected = 0;
		v->target = 0; v->targetB = 0; v->npath = 0; v->job = JOB_NONE; v->wayN = 0; unroam(v); v->route = 0;
		v->air = 0; v->lift = 0; v->wish2 = 0; setMover2(s, v); setFrame(s, v);
	}
	return out;
}

int simOrderUnload2(Sim *s, int owner, int vi, int sx, int sy)
{
	Unit *v; const World *w = s->world;
	if (!simCanUnload2(s, vi) || s->unit[vi].owner != owner || sx < 0 || sy < 0 || sx >= w->gw || sy >= w->gh) return -1;
	v = &s->unit[vi];
	v->target = 0; v->targetB = 0; v->wayN = 0; unroam(v); v->job = JOB_UNLOAD; v->tries = 0;
	if (cheb(v->sx, v->sy, sx, sy) <= 1) {                   /* next to it: it turns that way and they get out (order 0x10) */
		v->npath = 0;
		if (sx != v->sx || sy != v->sy) faceTo(v, sx - v->sx, sy - v->sy);
	} else moveOne(s, vi, sx, sy);
	return 0;
}

static void unload2(Sim *s, Unit *v)                     /* JOB_UNLOAD: there, or as near as it gets */
{
	if (v->nx >= 0 || v->npath || v->lift) return;
	if (!simPassengers(v)) { v->job = JOB_NONE; return; }
	ridersOut2(s, v);
	if (v->job == JOB_UNLOAD) v->job = JOB_NONE;
}

/* ---- War Wind II: Pacify, Tame and Mount (sim.h; WARWIND2.EXE 0x487e60 who is offered them,
 * 0x472760 and 0x40b420 the click, 0x43c030 the orders 0xdf, 5 and 0xe0, 0x42fc60 what they do
 * once the unit is there, 0x42dd30 the taming blow, 0x4264e0 the change of type, 0x450ed0 whom
 * a creature leaves alone) ---- */
int simCanPacify2(const Sim *s, int unit)                /* bit 21: Animal handling above 1 */
{
	if (!rules2 || unit < 0 || unit >= s->nUnit) return 0;
	return s->unit[unit].state == UNIT_ALIVE && skill2(s, &s->unit[unit], 0) > 1;
}

int simCanTame2(const Sim *s, int unit)                  /* bit 16: the skill above 2, and fewer tamed than the skill less 2 */
{
	const Unit *u; int h;
	if (!rules2 || unit < 0 || unit >= s->nUnit) return 0;
	u = &s->unit[unit]; h = skill2(s, u, 0);
	return u->state == UNIT_ALIVE && h > 2 && u->tamed < h - 2;
}

int simCanMount2(const Sim *s, int unit)                 /* bit 20: the Cavalier, whatever its skill */
{
	if (!rules2 || unit < 0 || unit >= s->nUnit) return 0;
	return s->unit[unit].state == UNIT_ALIVE && s->unit[unit].type == 19;
}

static int animalOrder2(Sim *s, int owner, int unit, int target, int job)
{
	Unit *u; const Unit *v;
	if (target < 0 || target >= s->nUnit || target == unit) return -1;
	u = &s->unit[unit]; v = &s->unit[target];
	if (u->owner != owner || v->state != UNIT_ALIVE || s->stats[v->type].cls != 1) return -1;   /* the click takes a being on the square (0x408610) */
	if (job == JOB_MOUNT && v->type != 0) return -1;         /* only a Bonca (0x40b420) */
	u->target = 0; u->targetB = 0; u->site = 0; u->cast = 0; u->wayN = 0; unroam(u); u->tame = 0;
	u->job = (uint8_t)job; u->takeT = (uint16_t)(target + 1); u->tries = 0;
	return 0;
}

int simOrderPacify2(Sim *s, int owner, int unit, int target) { return simCanPacify2(s, unit) ? animalOrder2(s, owner, unit, target, JOB_PACIFY) : -1; }
int simOrderMount2(Sim *s, int owner, int unit, int target) { return simCanMount2(s, unit) ? animalOrder2(s, owner, unit, target, JOB_MOUNT) : -1; }

int simOrderTame2(Sim *s, int owner, int unit, int target)   /* order 5: an attack that tames */
{
	Unit *u; const Unit *v;
	if (!simCanTame2(s, unit) || target < 0 || target >= s->nUnit || target == unit) return -1;
	u = &s->unit[unit]; v = &s->unit[target];
	if (u->owner != owner || v->state != UNIT_ALIVE || s->stats[v->type].cls != 1 || v->owner) return -1;   /* the blow would only stop it (0x42dd30): not given at all here */
	simUnitAttack(s, unit, target);
	if (u->target != (uint16_t)(target + 1)) return -1;
	u->tame = u->target; u->autoT = 0;
	return 0;
}

/* The taming blow (0x42dd30): -1 the target is no being of nobody's, 1 tamed, 0 not this time. */
static int tame2(Sim *s, Unit *u, Unit *v)
{
	int h = skill2(s, u, 0);
	if (s->stats[v->type].cls != 1 || v->owner) return -1;
	if ((int)rnd(s, 100) + 1 > (h * 2 - 2) * 15) return 0;   /* 1-100 against 60 at skill 3, 90 at 4 */
	giveUnit(s, v, u->owner);
	v->dormant = 0; v->waking = 0; v->autoT = 0;
	if (u->tamed < 255) u->tamed++;
	v->tamer = (uint16_t)(u - s->unit + 1);
	event(s, SIM_EV_DONE, u->owner, v->x, v->y);
	return 1;
}

static void animal2(Sim *s, Unit *u)                     /* JOB_PACIFY, JOB_MOUNT: up to the animal, then the deed */
{
	Unit *v = u->takeT ? &s->unit[u->takeT - 1] : NULL;
	int ui = (int)(u - s->unit), idle = !u->npath && u->nx < 0, j, k, sel;
	if (!v || v->state != UNIT_ALIVE || (u->job == JOB_MOUNT && (v->type != 0 || u->type != 19))) { u->job = JOB_NONE; u->takeT = 0; return; }
	if (abs(u->sx - v->sx) > 1 || abs(u->sy - v->sy) > 1) {
		if (!idle) return;
		if (++u->tries > 8) { u->job = JOB_NONE; u->takeT = 0; return; }   /* cannot get to it (ours: the game does the deed wherever its way ends) */
		moveOne(s, ui, v->sx, v->sy);
		return;
	}
	if (u->nx >= 0 || v->nx >= 0) return;                    /* both on their squares first */
	if (u->job == JOB_PACIFY) {                              /* 0xdf: a creature stops and is evasive from now on */
		u->job = JOB_NONE; u->takeT = 0; u->npath = 0;
		if (skill2(s, u, 0) > 1 && s->stats[v->type].cls == 1 && v->type < 12) {
			v->target = 0; v->targetB = 0; v->npath = 0; v->autoT = 0; v->tame = 0;
			v->stance = STANCE2_EVASIVE;
			event(s, SIM_EV_DONE, u->owner, v->x, v->y);
		}
		return;
	}
	/* 0xe0: the Bonca is the rider's player's mounted Cavalier, the rider in it; what the rider
	 * holds goes into the mount's free places */
	sel = u->selected;
	v->wasOwner = v->owner;
	giveUnit(s, v, u->owner);
	v->dormant = 0; v->waking = 0; v->autoT = 0; v->tame = 0;
	becomes(s, v, WW2_MOUNT);
	setMover2(s, v);
	for (j = 0; j < SIM_SLOTS; j++) {
		if (!u->item[j] || simFreeSlots(s, v) <= 0) continue;
		for (k = 0; k < SIM_SLOTS && v->item[k]; k++) ;
		if (k == SIM_SLOTS) break;
		v->item[k] = u->item[j]; u->item[j] = 0;
	}
	u->job = JOB_NONE; u->takeT = 0;
	getIn(s, u, (int)(v - s->unit));
	v->selected = (uint8_t)sel;
	setFrame(s, v);
	event(s, SIM_EV_DONE, u->owner, v->x, v->y);
}

static void make2(Sim *s, Unit *u)                       /* on its way to the place, or at work on the machine */
{
	World *w = s->world;
	int ui = (int)(u - s->unit), type = u->vehType, kind = simMakeKind2(s, type), p = u->owner, mx, my, vi, g0, g1;
	Unit *v;
	if (kind < 0) { u->job = JOB_NONE; return; }
	if (kind == MAKE2_SELF) {                              /* 0x429780 case 0x60: after its time the Techie is a Bio-Droid */
		if (u->nx >= 0) return;
		if (++u->jobt < BIO2_STEPS) return;
		u->job = JOB_NONE; u->jobt = 0;
		becomes(s, u, type); setMover2(s, u);
		return;
	}
	if (u->nx >= 0) return;
	if (!u->making) {
		int x, y, bx = -1, by = -1, best = 1 << 30, d;
		if (!makeSpot2(s, type, u->vehX, u->vehY, &mx, &my)) {   /* the builder itself may be in the way: it steps off first */
			int k = u->sy * w->gw + u->sx, was = s->occ[k], ok;
			s->occ[k] = 0; ok = makeSpot2(s, type, u->vehX, u->vehY, &mx, &my); s->occ[k] = (uint16_t)was;
			if (!ok) { u->job = JOB_NONE; return; }
		}
		d = abs(u->sx - mx) > abs(u->sy - my) ? abs(u->sx - mx) : abs(u->sy - my);
		if (d != 1 || (kind == MAKE2_BLOCK && u->sx >= u->vehX && u->sy >= u->vehY && u->sx <= u->vehX + 1 && u->sy <= u->vehY + 1)) {
			if (u->npath) return;
			if (++u->tries > 8) { u->job = JOB_NONE; return; }   /* cannot get beside it */
			for (y = my - 1; y <= my + 1; y++)
				for (x = mx - 1; x <= mx + 1; x++) {
					int o, dd;
					if ((x == mx && y == my) || x < 0 || y < 0 || x >= w->gw || y >= w->gh || !canStand(w, u, x, y)) continue;
					if (kind == MAKE2_BLOCK && x >= u->vehX && y >= u->vehY && x <= u->vehX + 1 && y <= u->vehY + 1) continue;
					o = s->occ[y * w->gw + x];
					if (o && o - 1 != ui) continue;
					dd = (x - u->sx) * (x - u->sx) + (y - u->sy) * (y - u->sy);
					if (dd < best) { best = dd; bx = x; by = y; }
				}
			if (bx < 0) { u->job = JOB_NONE; return; }
			moveOne(s, ui, bx, by);
			return;
		}
		if (s->resources[p] < s->make2[type].price || s->butanium[p] < s->make2[type].butanium || (s->food && s->supplies[p] < s->make2[type].supplies) ||
		    s->nUnit >= s->capUnit) { u->job = JOB_NONE; return; }   /* 0x431340: it cannot be paid (the game takes the price before it finds no unit free; here nothing is taken then) */
		if ((vi = addUnit(s, type, s->stats[type].cls == 1 ? p : 0, mx, my)) < 0) { u->job = JOB_NONE; return; }
		u = &s->unit[ui];
		s->resources[p] -= s->make2[type].price; s->butanium[p] -= s->make2[type].butanium;
		if (s->food) s->supplies[p] -= s->make2[type].supplies;
		v = &s->unit[vi];
		v->hp = 1; setMover2(s, v); setFrame(s, v);         /* 0x427630: 1 hit point; a vehicle nobody's (who gets in takes it) */
		v->stunUntil = s->tick + 2;                         /* held while it is worked on (assumed) */
		u->npath = 0; faceTo(u, mx - u->sx, my - u->sy);
		u->making = (uint16_t)(vi + 1); u->jobt = 0;
		return;
	}
	v = &s->unit[u->making - 1];
	if (!simAlive(v) || v->type != type || abs(v->sx - u->sx) > 1 || abs(v->sy - u->sy) > 1) { u->job = JOB_NONE; u->making = 0; return; }   /* 0x42d350, 0x407860: gone, or no longer beside it */
	if (!u->swing && u->jobt % (WORK_SWING + 1) == 0) { u->swing = 1; u->walked = 0; event(s, SIM_EV_WORK, ui, u->x, u->y); }
	if (v->stunUntil < s->tick + 2) v->stunUntil = s->tick + 2;
	g0 = u->jobt * 16 / SIM_HZ; u->jobt++; g1 = u->jobt * 16 / SIM_HZ;   /* the game's steps: the first 2 after 8 of them, then 2 a step (0x42c710) */
	for (; g0 < g1; g0++)
		if (g0 + 1 >= 8 && v->hp < s->stats[type].hp) v->hp = (uint16_t)(v->hp + 2 > s->stats[type].hp ? s->stats[type].hp : v->hp + 2);
	if (v->hp >= s->stats[type].hp) { u->job = JOB_NONE; u->making = 0; u->jobt = 0; }   /* 0x49d990: whole */
}

static void explode2(Sim *s, int k)                      /* 0x40a530, 0x44e890 */
{
	World *w = s->world;
	Thing *t = &w->thing[k];
	const UnitStats *row = &s->stats[WW2_REMOTE];          /* the game's look-up for anything but a Trip Mine: the unit table's row of the mine's type */
	int cx = t->x / WORLD_SQ, cy = t->y / WORLD_SQ, kind = t->type, i, by = s->itemAmt[k], was = blastOwner2;
	Unit *att = by && by <= s->nUnit && s->unit[by - 1].state == UNIT_ALIVE ? &s->unit[by - 1] : NULL;
	if (t->kind != THING_WALL || (kind != WW2_TRIP && kind != WW2_REMOTE)) return;
	t->kind = THING_GONE; blastOwner2 = t->owner;
	if (kind == WW2_TRIP) w->ground[cy * w->gw + cx] &= (uint8_t)~GROUND_MINE;
	event(s, SIM_EV_BLAST, kind, (int32_t)cx * WORLD_SQ << 8, (int32_t)cy * WORLD_SQ << 8);
	puff(s, ((int32_t)cx * WORLD_SQ << 8) + CENTRE, ((int32_t)cy * WORLD_SQ << 8) + CENTRE, 851);
#define MINE2_ROLL(mid) (kind == WW2_TRIP ? ((mid) ? 60 : 30) : row->meleeMin + 1 + (int)rnd(s, row->melee > row->meleeMin ? (uint32_t)(row->melee - row->meleeMin) : 1))
	for (i = 0; i < s->nUnit; i++) {
		Unit *v = &s->unit[i];
		int dmg;
		if (v->state != UNIT_ALIVE || abs(v->sx - cx) > 1 || abs(v->sy - cy) > 1 || v->owner == blastOwner2) continue;   /* 0x44fb30: the mine is the attacker, and nothing of its own owner's is hurt (the game's Friendly Fire option, off unless the player turns it on; the option itself is not done) */
		dmg = MINE2_ROLL(v->sx == cx && v->sy == cy) - simArmour2(s, v) - (s->stats[v->type].kind == 3 ? 3 : 0);
		hurt(s, att, v, dmg > 0 ? dmg : 0);
		if (v->state == UNIT_ALIVE && v->type == 1) v->stunUntil = s->tick + 80;
	}
	for (i = 0; i < w->nThing; i++) {
		const Thing *o = &w->thing[i];
		int x0 = o->x / WORLD_SQ, y0 = o->y / WORLD_SQ, bx, by2;
		if (o->kind == THING_WALL && abs(x0 - cx) <= 1 && abs(y0 - cy) <= 1) {
			if (o->type == WW2_TRIP || o->type == WW2_REMOTE) explode2(s, i);   /* this one is gone already, so the chain ends */
			else if (isWall(o)) hurtBuilding(s, att, i, MINE2_ROLL(x0 == cx && y0 == cy));   /* an alarm, a barricade, a fence (0x44fb30) */
			continue;
		}
		if (o->kind == THING_BRIDGE) {                         /* a bridge: for each of its squares in the blast */
			for (by2 = y0; by2 < y0 + 2; by2++)
				for (bx = x0; bx < x0 + 2; bx++)
					if (abs(bx - cx) <= 1 && abs(by2 - cy) <= 1 && w->thing[i].kind == THING_BRIDGE) hurtBridge2(s, att, i, MINE2_ROLL(bx == cx && by2 == cy));
			continue;
		}
		if (o->kind != THING_BUILDING || !s->bhp[i] || (int)o->owner == blastOwner2) continue;
		for (by2 = y0; by2 < y0 + s->bstats[o->type].h && s->bhp[i]; by2++)
			for (bx = x0; bx < x0 + s->bstats[o->type].w && s->bhp[i]; bx++) {
				if (abs(bx - cx) > 1 || abs(by2 - cy) > 1 || w->thing[i].kind != THING_BUILDING) continue;
				hurtBuilding(s, att, i, MINE2_ROLL(bx == cx && by2 == cy));
			}
	}
	blastOwner2 = was;
#undef MINE2_ROLL
}

int simDetonate2(Sim *s, int owner, int k)
{
	const Thing *t;
	if (!rules2 || k < 0 || k >= s->world->nThing) return -1;
	t = &s->world->thing[k];
	if (t->kind != THING_WALL || t->type != WW2_REMOTE || t->owner != owner) return -1;
	explode2(s, k);
	return 0;
}

static void alarms2(Sim *s)                              /* 0x40cca0, class 6 type 18: every alarm looks round it */
{
	World *w = s->world; int i, j;
	for (i = 0; i < w->nThing; i++) {
		Thing *t = &w->thing[i];
		int x, y, found = 0;
		if (t->kind != THING_WALL || t->type != WW2_ALARM) continue;
		x = t->x / WORLD_SQ; y = t->y / WORLD_SQ;
		for (j = 0; j < s->nUnit; j++) {
			Unit *v = &s->unit[j];
			if (v->state != UNIT_ALIVE || v->owner == t->owner || abs(v->sx - x) > 8 || abs(v->sy - y) > 8) continue;
			if (simIsVehicle(v->type) ? v->owner == 0 : v->owner >= 5) continue;
			found = 1;
			v->struck = s->tick ? s->tick : 1;              /* uncovered (0x4076a0) */
		}
		if (found && t->frame != WW2_ALARM_RINGS) event(s, SIM_EV_ALARM, i, (int32_t)t->x << 8, (int32_t)t->y << 8);
		t->frame = (uint16_t)(found ? WW2_ALARM_RINGS : WW2_ALARM);
	}
}

/* ---- Vehicles (WW.EXE: four passenger slots each, units inside count as the side's; the way
 * in and out is assumed: walking up to it, and Unload onto the squares round it) ---- */

int simIsVehicle(int type) { return rules2 ? (unsigned)type < 256 && vehicle2[type] : type >= SIM_VEHICLE && type < SIM_VEHICLE + 6; }
int simUnitLaunch(Sim *s, int unit, int sx, int sy) { return unit >= 0 && unit < s->nUnit ? launch(s, &s->unit[unit], sx, sy) : SIM_CANNOT; }
int simIsDrone(int type) { return !rules2 && (type == SIM_DRONE || type == SIM_DRONE + 1); }
int simAlive(const Unit *u) { return u->state == UNIT_ALIVE || u->state == UNIT_ABOARD; }

int simPassengers(const Unit *v)
{
	int j, n = 0;
	for (j = 0; j < SIM_CARGO; j++) if (v->cargo[j]) n++;
	return n;
}

static void getIn(Sim *s, Unit *p, int vi)
{
	Unit *v = &s->unit[vi];
	int j, pi = (int)(p - s->unit);
	for (j = 0; j < SIM_CARGO && v->cargo[j]; j++) ;
	if (j == SIM_CARGO) return;
	if (v->ferry) {                                          /* a ride costs 100 (the help, RES.000 1504; where the game takes it was not found: on boarding, assumed) */
		if (p->owner < 1 || p->owner > 8 || s->resources[p->owner] < FERRY_FARE) { p->job = JOB_NONE; p->aboard = 0; return; }
		s->resources[p->owner] -= FERRY_FARE;
	}
	if (!v->owner) { v->owner = p->owner; s->world->thing[v->thing].owner = p->owner; if (rules2) setFrame(s, v); }   /* nobody's vehicle: whoever gets in takes it (assumed) */
	v->cargo[j] = (uint16_t)(pi + 1);
	release(s, p);
	p->state = UNIT_ABOARD; p->aboard = (uint16_t)(vi + 1); p->selected = 0;
	p->job = JOB_NONE; p->npath = 0; p->nx = -1; p->target = 0; p->targetB = 0; p->site = 0; p->cast = 0;
	p->sx = v->sx; p->sy = v->sy; p->x = v->x; p->y = v->y;
	if (rules2) { p->air = 0; p->lift = 0; p->wish2 = 0; setMover2(s, p); }   /* a flier that gets in is not in the air any more */
	s->world->thing[p->thing].hidden = 1;
}

int simOrderBoard(Sim *s, int owner, int ui, int vi)
{
	Unit *u, *v;
	if (ui < 0 || ui >= s->nUnit || vi < 0 || vi >= s->nUnit || ui == vi) return -1;
	u = &s->unit[ui]; v = &s->unit[vi];
	if (u->owner != owner || (v->owner != owner && v->owner != 0) || u->state != UNIT_ALIVE || v->state != UNIT_ALIVE || u->recruit
	    || simIsVehicle(u->type) || !simIsVehicle(v->type) || s->stats[u->type].group == 11 || simPassengers(v) >= SIM_CARGO) return -1;
	if (!rules2 && v->type == SIM_VEHICLE + 5) return -1;   /* nobody rides a Mondra Harth (ours: not looked for in the original) */
	if (needsKeys26(s, u, v)) return -1;
	if (rules2 && (v->air || v->lift || v->under || v->dig)) return -1;   /* War Wind II: nobody gets into what is in the air or in the ground (assumed) */
	if (simPassengers(u)) return -1;                       /* what carries someone (a mounted Cavalier: the Bonca with its rider) does not get in itself (assumed; found by the bots) */
	u->target = 0; u->targetB = 0; u->site = 0; u->cast = 0;
	u->job = JOB_BOARD; u->aboard = (uint16_t)(vi + 1); u->tries = 0;
	walkToVehicle(s, u, v);
	return 0;
}

/* Walk unit u to the free square next to vehicle v it can stand on, nearest to it. */
static void walkToVehicle(Sim *s, Unit *u, const Unit *v)
{
	const World *w = s->world;
	int cx, cy, tx = v->sx, ty = v->sy, best = 1 << 30, r = v->swims && !u->swims ? 2 : 1, e = big(v);
	for (cy = v->sy - r; cy <= v->sy + e + r; cy++)
		for (cx = v->sx - r; cx <= v->sx + e + r; cx++) {
			int d, o;
			if (cx < 0 || cy < 0 || cx >= w->gw || cy >= w->gh || !canStand(w, u, cx, cy)) continue;
			o = s->occ[cy * w->gw + cx];
			if (o && o != (int)(u - s->unit) + 1) continue;
			d = abs(cx - u->sx) + abs(cy - u->sy);
			if (d < best) { best = d; tx = cx; ty = cy; }
		}
	moveOne(s, (int)(u - s->unit), tx, ty);
}

/* Map 26 (0x434030): into the vehicle that is nobody's only one that holds the keys gets (the
 * game: the map's object 21 while nobody's; ours: any vehicle that is nobody's there). */
static int needsKeys26(const Sim *s, const Unit *u, const Unit *v) { return rules2 && s->mission2 == 26 && !v->owner && !held2(s, u, 22); }

static void board(Sim *s, Unit *u)
{
	Unit *v = u->aboard ? &s->unit[u->aboard - 1] : NULL;
	if (!v || v->state != UNIT_ALIVE || simPassengers(v) >= SIM_CARGO || (v->owner && v->owner != u->owner) || needsKeys26(s, u, v) || (rules2 && (v->air || v->lift || v->under || v->dig))) { u->job = JOB_NONE; u->aboard = 0; return; }
	if (!(v->ferry && !v->ferryWait)) {                      /* a Ferry under way: wait for it to dock (one who got in as it came in was put out again at that dock) */
		int reach = v->swims && !u->swims ? 2 : 1;              /* a boat off the shore: from two squares (assumed) */
		if (gapTo(v, u->sx, u->sy) <= reach) { getIn(s, u, (int)(v - s->unit)); return; }
	}
	if (u->nx >= 0 || u->npath) return;                      /* still walking */
	if (v->ferry && !v->ferryWait) return;
	if (++u->tries > 6) { u->job = JOB_NONE; u->aboard = 0; return; }
	walkToVehicle(s, u, v);                                  /* it may have moved, or we stopped short */
}

int simOrderUnload(Sim *s, int owner, int vi)
{
	Unit *v;
	if (vi < 0 || vi >= s->nUnit) return -1;
	v = &s->unit[vi];
	if (v->owner != owner || v->state != UNIT_ALIVE || !simIsVehicle(v->type) || v->ferry) return -1;   /* the Ferry is offered no Unload (WW.EXE 0x44ce00): it unloads at its docks */
	{
		int r = unloadAll(s, v);
		if (!rules2 && !simPassengers(v)) { v->owner = 0; s->world->thing[v->thing].owner = 0; v->selected = 0; v->target = 0; v->targetB = 0; v->autoT = 0; if (v->nx < 0) v->npath = 0; v->route = 0; }   /* emptied: nobody's, for whoever gets in next (WW.EXE 0x43d234), and it does nothing by itself (the help: a vehicle does not move unless occupied; ours let it drive at an enemy as a creature would, found by the truck test) */
		return r;
	}
}

static int unloadAll(Sim *s, Unit *v)                     /* everybody out onto free squares round it; 0 if anybody got out */
{
	World *w = s->world; int j, out = 0;
	for (j = 0; j < SIM_CARGO; j++) {
		Unit *p; int r, x = -1, y = -1, best = 1 << 30, cx, cy;
		if (!v->cargo[j]) continue;
		p = &s->unit[v->cargo[j] - 1];
		p->state = UNIT_ALIVE; p->swims = 0;                    /* to look for a square it can stand on */
		for (r = 1; r <= 2 && x < 0; r++)
			for (cy = v->sy - r; cy <= v->sy + big(v) + r; cy++)
				for (cx = v->sx - r; cx <= v->sx + big(v) + r; cx++) {
					int d;
					if (cx < 0 || cy < 0 || cx >= w->gw || cy >= w->gh || !canStand(w, p, cx, cy) || s->occ[cy * w->gw + cx]) continue;
					d = abs(cx - v->sx) + abs(cy - v->sy);
					if (d < best) { best = d; x = cx; y = cy; }
				}
		if (x < 0) { p->state = UNIT_ABOARD; continue; }        /* no room: stays aboard */
		v->cargo[j] = 0; p->aboard = 0;
		p->sx = (int16_t)x; p->sy = (int16_t)y; p->nx = p->ny = -1; p->npath = 0;
		p->x = (x * WORLD_SQ) << 8; p->y = (y * WORLD_SQ) << 8;
		s->occ[y * w->gw + x] = (uint16_t)(v->cargo[j] ? 0 : (p - s->unit) + 1);
		w->thing[p->thing].x = x * WORLD_SQ; w->thing[p->thing].y = y * WORLD_SQ;
		out++;
	}
	return out ? 0 : -1;
}

/* ---- The Hall of Heroes (WW.EXE: who may go in, what comes back) ---- */

static const uint8_t keptItem[16] = { 0, 1, 1, 1, 1, 1, 1, 0, 0, 1, 0, 0, 1, 1, 1, 0 };   /* 0x4b6f64: the tablet, scroll, explosives and weapons box stay behind */

int simHallMay(const Sim *s, int owner, int ui)
{
	const Unit *u; int g;
	if (ui < 0 || ui >= s->nUnit) return 0;
	u = &s->unit[ui]; g = s->stats[u->type].group;
	if (rules2)                                         /* 0x459170: a living being of types 12-85 that is no leader, not the mounted Cavalier (24, whose things go to the unit it belongs to) and whose type lacks flag bit 20 (set for 27, 46 and 82: the two cannons and the Missile Tower) */
		return u->owner == owner && simAlive(u) && s->stats[u->type].cls == 1 && u->type >= 12 && u->type < 86 && u->type != 24 && !simRank(u->type)
		       && !(s->stats[u->type].flags & 0x100000) && s->leaderUnit != ui + 1;
	return u->owner == owner && simAlive(u) && !u->recruit && !simIsVehicle(u->type) && g != 1 && g != 4 && g != 11 && g != 12 && g != 13 && g != 0;
}

void simHeroOf(const Sim *s, int ui, SimHero *h)
{
	const Unit *u = &s->unit[ui]; int j;
	memset(h, 0, sizeof *h);
	h->type = u->type; h->spells = u->spells; h->bio = u->bio;
	if (rules2) {                                       /* the whole record goes along (0x45b470, 0x45afe0): here its trainings, stance and things */
		int n = 0, lead = simRank(u->type);
		h->trained = u->trained; h->magic = u->magic; h->stance = u->stance;
		for (j = 0; j < SIM_SLOTS; j++) {
			int k = u->item[j] ? s->item[u->item[j] - 1] : 0;
			if (!k || (!lead && k - 1 >= ITEM2_QUEST && k - 1 <= 28)) continue;   /* kinds 19-28, the missions' own things, stay behind (0x459170); a leader keeps them */
			h->item[n] = (uint8_t)k; h->amt[n] = s->itemAmt[u->item[j] - 1]; n++;
		}
		return;
	}
	if (u->hall && u->hall <= 8) memcpy(h->name, s->heroName[u->hall - 1], SIM_NAME);
	for (j = 0; j < 2; j++)
		if (u->item[j]) { int k = s->item[u->item[j] - 1]; if (k < 16 && keptItem[k]) { h->item[j] = (uint8_t)k; h->amt[j] = s->itemAmt[u->item[j] - 1]; } }
}

const char *simUnitName(const Sim *s, const Unit *u)
{
	return u->hall && u->hall <= 8 && s->heroName[u->hall - 1][0] ? s->heroName[u->hall - 1] : NULL;
}

int simPlaceHeroes(Sim *s, int owner, const SimHero *h, const uint8_t *slot, int n)
{
	World *w = s->world; int k, place = 0, came = 0;
	for (k = 0; k < n; k++) {
		int x, y, r, ui, j, cx, cy, found, boat = -1;
		Unit *u;
		while (place < SIM_HERO_PLACES && s->heroX[place] < 0) place++;   /* in the places' order, past numbers the map leaves out (Tha'Roon 3 has only 91) */
		if (place >= SIM_HERO_PLACES) break;                /* no more places: the rest stay home */
		x = s->heroX[place]; y = s->heroY[place]; place++;
		if (w->ground[y * w->gw + x] & GROUND_WATER)        /* a place on the water: aboard the owner's vehicle there (Tha'Roon 6's barges) */
			for (j = 0; j < s->nUnit && boat < 0; j++) {
				const Unit *v = &s->unit[j];
				if (simIsVehicle(v->type) && v->owner == owner && simAlive(v) && simPassengers(v) < SIM_CARGO && abs(v->sx - x) <= 2 && abs(v->sy - y) <= 2) boat = j;
			}
		for (r = 0, found = boat >= 0; r <= 3 && !found; r++)   /* the place, or the nearest free square to it */
			for (cy = y - r; cy <= y + r && !found; cy++)
				for (cx = x - r; cx <= x + r && !found; cx++)
					if (cx >= 0 && cy >= 0 && cx < w->gw && cy < w->gh && !w->blocked[cy * w->gw + cx] && !(w->ground[cy * w->gw + cx] & GROUND_WATER) && !s->occ[cy * w->gw + cx]) { x = cx; y = cy; found = 1; }
		if (!found || (ui = addUnit(s, h[k].type, owner, boat >= 0 ? s->unit[boat].sx : x, boat >= 0 ? s->unit[boat].sy : y)) < 0) continue;
		u = &s->unit[ui];
		if (boat >= 0) { s->occ[u->sy * w->gw + u->sx] = (uint16_t)(boat + 1); getIn(s, u, boat); }
		u->mana = s->stats[u->type].mana;                    /* full hit points (addUnit) and mana */
		if (rules2) { u->trained = h[k].trained; u->magic = h[k].magic; u->stance = h[k].stance; heroItems2(s, u, &h[k]); came++; continue; }   /* 0x459900 */
		u->spells = h[k].spells; u->bio = h[k].bio;
		u->hall = (uint8_t)(slot ? slot[k] + 1 : k + 1);
		if (u->hall <= 8) { memcpy(s->heroName[u->hall - 1], h[k].name, SIM_NAME); s->heroName[u->hall - 1][SIM_NAME - 1] = 0; }
		for (j = 0; j < 2; j++)
			if (h[k].item[j]) {
				int t = worldAddThing(w, x, y, THING_GONE, h[k].item[j] - 3, 0, worldItemSet(w), h[k].item[j] >= 3 ? h[k].item[j] - 3 : 0);   /* as the map draws items */
				if (t < 0) continue;
				w->thing[t].hidden = 1;
				s->item[t] = h[k].item[j]; s->itemAmt[t] = h[k].amt[j];
				u->item[j] = (uint16_t)(t + 1);
			}
		came++;
	}
	return came;
}
