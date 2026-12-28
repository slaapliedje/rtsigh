/* The game simulation: units with stats, orders and movement on the 24-pixel square grid. Integer
 * arithmetic only, advanced in fixed steps (SIM_HZ a second), so the same orders give the same
 * game on every machine: needed for replays and network play. */
#ifndef SIM_H
#define SIM_H
#include <stdint.h>
#include "world.h"
#include "ww2exe.h"

#define SIM_HZ 30
#define SIM_MAXPATH 512

typedef struct {
	uint16_t hp;
	uint8_t group;                     /* 1-10 place in its race's block, 11 creature, 12 hero, 13 summoned */
	uint8_t stealth;                   /* WW.EXE unit table +14: 0 Normal, 1 Masked, 2 Disguised, 3 Hidden, 4 Invisible */
	uint8_t speed, armour, melee, ranged, delay, range, sight, mana;   /* melee, ranged: the attack's highest roll */
	uint8_t meleeMin, meleeAdd, rangedMin, rangedAdd;  /* WW.EXE: a hit is low + 1 .. high, plus the bonus */
	uint8_t aimMelee, aimRanged;       /* WW.EXE unit table +11, +12: added to the chance to hit in melee, taken off it at range */
	uint16_t price;
	uint8_t known;                     /* 1 when read from the game's tables */
	uint8_t move;                      /* War Wind II: how it moves (ww2exe.h, WW2_MOVE_ bits), 0 in War Wind */
	uint8_t shotsClose, shotsFar;      /* War Wind II: rolls an attack makes next to the target and farther off */
	uint8_t kind, cls;                 /* War Wind II: kind of attack (9 hand-to-hand), 1 a being or 2 a vehicle */
	int8_t destruction;                /* War Wind II: the Destruction skill, -1 none */
	int16_t aim;                       /* War Wind II: added to the chance to hit (200: never misses) */
	uint32_t flags;                    /* War Wind II: the type's flags (ww2exe.h) */
	uint8_t carry, from;               /* War Wind II: loads or items it carries; the type it is hired or trained from, 0 none */
	uint8_t stance;                    /* War Wind II: the stance a new unit of the type has (STANCE2_) */
	int8_t build, construct;           /* War Wind II: the two skills buildings ask for, -1 none */
	int8_t persuasion, gatherer;       /* War Wind II: the Persuasion skill, -1 none; 1 when it goes on cutting until it is full */
	uint32_t special, trainer;         /* War Wind II: the research it needs (a bit), the buildings it needs (bits: sim.c) */
	uint8_t eats, burns;               /* War Wind II: supplies and butanium it uses while it lives */
	int8_t skill[10];                  /* War Wind II: the type's ten skills, -1 none (ww2exe.h); a unit's own: simSkill2 */
	uint8_t side5;                     /* War Wind II: which row of the highest skills is its (0-4, from the type's flags) */
	uint8_t priceSupplies, priceButanium;   /* War Wind II: and what making it takes of each */
	uint8_t react;                     /* War Wind II: the table's second combat time (+44), from which a throw's and a freeze's time are made */
} UnitStats;

enum { PIECE_MINE, PIECE_SOLIDWALL, PIECE_OFFWALL, PIECE_ROCKROAD, PIECE_PAVEDROAD, PIECE_BRIDGE, PIECES };
enum { JOB_NONE, JOB_MINE, JOB_HOME, JOB_TRAIN, JOB_RESEARCH, JOB_LEARN, JOB_REPAIR, JOB_LAY, JOB_TAKE, JOB_BOARD, JOB_VEHICLE, JOB_UPGRADE, JOB_TREAT, JOB_HIRE, JOB_BUTANIUM, JOB_EXTEND, JOB_USE, JOB_UNLOAD, JOB_PACIFY, JOB_MOUNT };   /* UNLOAD: a War Wind II vehicle on its way to where its riders get out; PACIFY, MOUNT: on its way to the animal (takeT) */
/* War Wind II's things to carry (map class 7): Sim.item holds 1 + the kind, their names are
 * RES.000 218 + kind and their pictures RES.001 entry 846, frame kind. 19-28 are the missions' own. */
enum { ITEM2_CANISTER = 0, ITEM2_MEDKIT = 1, ITEM2_POISON = 2, ITEM2_RAGE = 3, ITEM2_CHEMICAL = 4, ITEM2_OIL = 5, ITEM2_CRYO = 6, ITEM2_DEFOLIATE = 7,
       ITEM2_ARMOUR = 8, ITEM2_SUPPLIES = 9, ITEM2_RATIONS = 10, ITEM2_FOG = 11, ITEM2_TELEPORT = 12, ITEM2_TOOLS = 13,
       ITEM2_RESOURCES = 14, ITEM2_TANK = 15, ITEM2_QUEST = 19, ITEM2_KINDS = 29 };
#define SIM_SLOTS 4                      /* places for things a unit carries: War Wind uses two, War Wind II up to four */
/* Items (WW.EXE): kind = a map class 6 object's frame + 3; their names are RES.000 929 + kind. */
enum { ITEM_LUMBER = 1, ITEM_CRYSTAL, ITEM_RESOURCES, ITEM_TREASURE, ITEM_BIOSLAG, ITEM_ARMOR, ITEM_TABLET,
       ITEM_SCROLL, ITEM_ROUNDS, ITEM_EXPLOSIVES, ITEM_WEAPONS, ITEM_SPELLSCROLL, ITEM_RESEARCHSCROLL, ITEM_NATURALSLAG };
/* Vehicles are units of type SIM_VEHICLE + map subtype (0 Truck, 1 Barge, 2 Cruiser, 3 Ferry,
 * 4 the monument Truck, 5 Mondra Harth), group SIM_VEHICLE_GROUP; each carries up to 4 units. */
#define SIM_VEHICLE 80
#define SIM_BUILDING_TYPES 48             /* War Wind has 28 building types, War Wind II 45 */
#define SIM_VEHICLE_GROUP 14
/* Drones: SIM_DRONE the attack drone, SIM_DRONE + 1 the scout drone, group SIM_DRONE_GROUP. */
#define SIM_DRONE (SIM_VEHICLE + 6)
#define SIM_DRONE_GROUP 15
#define SIM_CARGO 4
#define FERRY_FARE 100                 /* War Wind: a Ferry ride (the help) */
#define FERRY_WAIT 0x70                /* War Wind: steps a Ferry lies at a dock (WW.EXE 0x43e465) */
/* A unit kept in the Hall of Heroes between campaign missions (WW.EXE): what it brings to the next
 * mission. It comes back at full hit points and mana; of its items only the kinds the game keeps. */
#define SIM_NAME 40                    /* a unit's name with its end: 39 characters (WW.EXE) */
/* A unit kept from mission to mission. War Wind: item[] are the kinds in its two places. War Wind
 * II: trained and stance as the unit's, item[] 1 + the kind (ITEM2_) of what it carries, 0 nothing. */
typedef struct { uint8_t type, spells, bio, trained, magic, stance, item[SIM_SLOTS]; uint16_t amt[SIM_SLOTS]; char name[SIM_NAME]; } SimHero;
#define SIM_HERO_PLACES 11             /* map units of owner 90-100 mark where heroes come in */
#define SIM_LOADS 2                    /* a worker carries two loads (help) */

typedef struct {
	uint8_t w, h;                      /* footprint in squares */
	uint16_t price, hp, sprite;
	uint32_t need;                     /* steps of one builder's work */
	uint16_t step;                     /* steps per 2 hit points of building or repair */
	uint8_t kind;                      /* War Wind II: 0 one units go into, 1 and 2 others; 2 needs no free row above and below */
	uint32_t first;                    /* War Wind II: steps before the first hit points come */
	uint16_t per;                      /* War Wind II: the game's own steps (16 a second) per 2 hit points after that */
	uint8_t greater;                   /* War Wind II: the building type it can be made into, 0 none */
	uint8_t store, trains[3];          /* War Wind II: loads are brought here; the unit types it trains, 0 none */
	uint8_t supplies, butanium;        /* War Wind II: what the player has to have of each to build it (asked for, not taken) */
	uint32_t offers;                   /* War Wind II: bits, the research done in it */
} BuildingStats;

/* A building ordered by a player: a site until its builder arrives, then going up, then done. */
enum { SITE_FREE, SITE_WAITING, SITE_RISING, SITE_DONE };
#define SIM_MAXSITES 128
#define SIM_LABS 16                    /* War Wind II: researches under way at once */
#define SIM_SPARE_UNITS 512            /* room for units that arrive during play */
typedef struct {
	uint8_t state, type, owner;
	uint8_t left;                      /* War Wind: its builder left it as it rose: work on it from then on is repair, and paid as repair (in what was padding: old saves read 0) */
	int16_t sx, sy;                    /* top-left square of the footprint */
	int thing;                         /* its World.thing once it stands, else -1 */
	uint16_t builder;                  /* 1 + the unit building it, 0 = none */
	uint32_t work;                     /* steps worked */
} Site;

/* War Wind II: the spells on a unit, with the game's own bit numbers (object +0x48): Pathfinder,
 * The Eye, Earth Form, Great Earth Spirit, Soothing Voice (never wears off), Naga Rom's Touch,
 * Darkened Mind, Will The Weak.
 * Cerebral Stun (its time is Unit.stunUntil). A Rage Potion is Unit.rage. FX2T_: their places in
 * fx2Until. */
enum { FX2_PATH = 1, FX2_EYE = 2, FX2_EARTH = 4, FX2_SPIRIT = 8, FX2_SOOTHED = 0x10, FX2_TOUCH = 0x20, FX2_DARK = 0x80, FX2_WILLED = 0x100, FX2_STUN = 0x200 };
enum { FX2T_SPIRIT, FX2T_TOUCH, FX2T_DARK, FX2T_WILLED, FX2T_PATH, FX2T_EYE, FX2T_EARTH, FX2_TIMED };
#define SIM_SPELLS2 31
#define SIM_AREA2 73
typedef struct {
	int thing;                         /* its entry in World.thing (for drawing) */
	uint8_t type, owner, selected;
	uint16_t hp;
	int32_t x, y;                      /* top-left of its square, map pixels << 8 */
	int16_t path[SIM_MAXPATH][2];      /* squares still to walk, last one first */
	int npath;
	int16_t sx, sy;                    /* the square it holds: stands on, or is stepping out of */
	int16_t nx, ny;                    /* the square it is stepping into and holds too; nx < 0 = none */
	uint8_t swims;                     /* starts in water (Foul Fess): water is its ground, land blocks it */
	uint8_t wait;                      /* steps spent waiting for a square another unit holds */
	uint8_t facing;                    /* 0 N, 1 NE ... 7 NW */
	uint8_t animates;                  /* its sprite set has the walk layout below */
	int32_t walked;                    /* map pixels << 8 walked, for the walk cycle */
	uint8_t state;                     /* UNIT_ALIVE, UNIT_DYING, UNIT_DEAD */
	uint16_t target;                   /* 1 + the unit it attacks, 0 = none */
	uint16_t targetB;                  /* 1 + the building (World.thing) it attacks, 0 = none */
	int16_t tgx, tgy;                  /* the target's square when the path to it was made */
	uint16_t cool;                     /* steps until it may strike again */
	uint8_t swing;                     /* steps into the attack it is making, 0 = none */
	uint8_t repath;                    /* steps until it may look for a way to its target again */
	uint16_t dead;                     /* steps since it fell */
	uint8_t dormant;                   /* 1: a creature lying low (weed bud, rock pile) until woken */
	uint8_t waking;                    /* steps into getting up, 0 = not */
	uint16_t site;                     /* 1 + the site it is ordered to build, 0 = none */
	int16_t in[4];                     /* inside a building: its footprint x0, y0, x1, y1 (exclusive), which it may cross; in[2] = 0: not inside */
	uint8_t entering;                  /* walking into the building in[] names */
	int16_t out[4];                    /* the building it is leaving for another (in[] changed while inside); out[2] = 0: none */
	uint8_t job;                       /* JOB_NONE, JOB_MINE (to the source, mining), JOB_HOME (carrying it home) */
	int16_t srcx, srcy;                /* the square it mines */
	uint8_t loads;                     /* loads carried, up to SIM_LOADS */
	uint16_t carried;                  /* their worth */
	uint16_t jobt;                     /* steps into the load being mined */
	uint8_t srckind, tries;            /* the source's GROUND_ kind; attempts to get there */
	uint8_t recruit;                   /* waiting in an Inn to be hired: only Hire and Send away */
	uint8_t trained;                   /* War Wind II: extended trainings it has had (each raises its skills by one) */
	uint8_t trainTo, researchRole;     /* JOB_TRAIN: the rank it becomes; JOB_RESEARCH: where */
	uint8_t mana;                      /* now; the full mana is its type's */
	uint8_t spells;                    /* learned: the bits of its race's learn records */
	uint8_t learning;                  /* JOB_LEARN: the spell 0-19 */
	uint8_t cast;                      /* 1 + a spell it is on its way to cast, 0 none */
	uint16_t castOn;                   /* its target: 1 + a unit, or 0 and the square castX, castY */
	int16_t castX, castY;
	uint16_t repairB;                  /* JOB_REPAIR: 1 + the building */
	uint8_t layKind, layLeft;          /* JOB_LAY: the piece (PIECE_*), pieces still to lay */
	uint32_t struck;                   /* step of its last attack: stealth is off for a while after (help) */
	uint8_t bio;                       /* bio-upgrades had, WW.EXE's bits: 1 Strength, 2 Stealth, 4 Vision, 8 Resilience, 16 Speed */
	uint8_t upKind;                    /* JOB_UPGRADE: the upgrade being given, 0-4 (Strength, Stealth, Vision, Speed, Resilience) */
	int16_t way[4][2];                 /* way points ("rubber band"): squares to walk to in turn */
	uint8_t wayN, wayAt, wayLoop;      /* how many (0 none), the next, and whether it starts over (a patrol) */
	uint8_t close;                     /* its attack was ordered hand to hand (SPACE + click): range taken as 1 */
	uint8_t fly, nway;                 /* UNIT_FLYING: 1 taking off, 2 flying, 3 hovering (the scout, until its fuel is gone), 4 diving or falling; waypoints left */
	int16_t wayX[3], wayY[3];          /* the drone's waypoints, the last its end */
	uint32_t flyT;                     /* steps in the present stage */
	uint8_t madeBy;                    /* War Wind: a vehicle's maker (side 1-8), 0 one of the map's; it is nobody's until someone gets in */
	uint8_t vehType, amphib;           /* JOB_VEHICLE: the vehicle being made (0 Truck, 1 Barge, 2 Cruiser); amphib 1 goes on land and water (the Cruiser), 2 flies over anything (War Wind II) */
	int16_t vehX, vehY;                /* JOB_VEHICLE: where it will stand */
	int8_t layDx, layDy;               /* and the way the line runs */
	int16_t layX, layY, layPendX, layPendY;   /* the next square; a solid wall piece waiting for the worker to step off (-1 none) */
	uint16_t item[SIM_SLOTS];          /* items carried: 1 + their World.thing, 0 none; they share the slots with a worker's loads (War Wind: the first two) */
	uint16_t takeT;                    /* JOB_TAKE: 1 + the item it walks to */
	uint16_t making;                   /* JOB_VEHICLE in War Wind II: 1 + the machine it is working on (vehType its unit type, vehX and vehY where) */
	uint16_t cargo[SIM_CARGO];         /* a vehicle: 1 + the units aboard, 0 none */
	uint16_t aboard;                   /* UNIT_ABOARD: 1 + the vehicle; JOB_BOARD: 1 + the vehicle it walks to */
	uint8_t hall;                      /* brought from the Hall of Heroes: 1 + its slot there, 0 not */
	uint8_t sflags;                    /* a mission script's behaviour bits: SF_PASSIVE, SF_AGGRESSIVE, SF_HUNT */
	uint8_t stance;                    /* War Wind II: STANCE2_ */
	uint8_t autoT;                     /* War Wind II: its target is its own choice, not an order (a unit holding its ground lets such a one go) */
	uint8_t must, note;                /* War Wind II: its death loses the mission; 1 + its place in World.note, 0 none */
	uint8_t air;                       /* War Wind II: in the air (Fly and Land; the map's flag 0x200000) */
	int8_t lift;                       /* War Wind II: taking off (1 and up) or landing (below 0), in steps; 0 neither */
	uint8_t wish2;                     /* War Wind II: ordered between two squares: 1 take off, 2 land, 3 burrow, once it is on its square */
	int8_t dig;                        /* War Wind II, the Burrower: going under (1 and up) or coming up (below 0), in steps; 0 neither */
	uint8_t under;                     /* War Wind II, the Burrower: under the ground, on its way to (digX, digY) */
	int16_t digX, digY;
	uint16_t tame;                     /* War Wind II: 1 + the unit its attack is to tame (order 5); it counts while that is its target */
	uint16_t tamer;                    /* War Wind II: 1 + the unit that tamed this animal */
	uint8_t tamed;                     /* War Wind II: how many animals it has tamed that live */
	uint8_t wasOwner;                  /* War Wind II, a mount (type 24): whose the Bonca was, and is again when the rider gets off */
	uint8_t sells;                     /* War Wind II: it is a trader (simShop2) */
	uint8_t route, routeAt, roam;      /* War Wind II, single maps: 1 + the route it is sent along (ROUTE2_LEFT: it has left the map at its end) and how many of its squares it has been given; 1 + the direction 0-7 it wanders in */
	uint8_t squad;                     /* 1 + its squad (a mission script's), 0 none */
	uint16_t hitBy;                    /* 1 + the unit that last hurt it, 0 none */
	int16_t homeX, homeY;              /* a wandering creature's first square (set with wanderAt) */
	uint32_t wanderAt;                 /* when it next sets off, 0 not started */
	uint64_t trigs;                    /* the mission script's triggers whose group it is in (bit per trigger) */
	uint8_t effect, effectBy;          /* the one spell effect on it (EFF_*), and the owner of who cast it */
	uint32_t effectUntil;              /* step it wears off */
	uint32_t afraidUntil;              /* Compulsive Fear: runs from afraidOf until this step, 0 not afraid */
	uint16_t afraidOf;                 /* 1 + the caster it runs from (first run away from it, then anywhere) */
	uint32_t stunUntil;                /* stunned (after Command Voice) until this step */
	uint32_t diesAt;                   /* a summoned creature goes at this step, 0 never */
	uint8_t illusion;                  /* Phantasm: its blows do nothing; Clairvoyance and Seer end it */
	uint8_t rage;                      /* War Wind II: it has drunk a Rage Potion (and dies at diesAt) */
	uint8_t berserk;                   /* War Wind II: a Raging Spirit gone berserk (and dies at diesAt) */
	uint8_t magic;                     /* War Wind II: how far extended training has raised its magic skill */
	uint16_t fx2;                      /* War Wind II: the spells on it, FX2_ bits (the game's own, object +0x48) */
	uint16_t join;                     /* War Wind II: 1 + the next caster joined to it for one spell, 0 none (the game's chain, object +0x219) */
	uint32_t fx2Until[FX2_TIMED];      /* the step each timed one wears off (FX2T_) */
	uint8_t ferry;                     /* War Wind's Ferry: 1 + the way it sails (0 north, 2 east, 4 south, 6 west), 0 not a ferry */
	uint16_t ferryWait;                /* steps it still lies at a dock, 0 under way */
	uint8_t thief;                     /* War Wind's Dinge Vermin: 1 on its way to a Courthouse, 2 on its way home with what it took, 0 neither */
	uint16_t thiefB;                   /* 1 + the building it is after */
	uint32_t screamUntil;              /* War Wind's Bonca Fledgling: screaming until this step, 0 not */
	uint16_t screamAt;                 /* 1 + who made it scream */
	uint8_t cloudOff;                  /* War Wind's Ruin Smoke and Retch Cloud: 1 faint and harmless, 0 at work */
	uint8_t ring;                      /* War Wind, near an Ionic Brakus: 1 slowed, 2 held, 0 neither */
} Unit;
enum { EFF_NONE, EFF_SHIELD, EFF_BOIL, EFF_LANDVISION, EFF_GROUNDFRIEND, EFF_REGEN, EFF_QUEST };   /* WW.EXE's object +0x1b */

/* A mission script's unit behaviour (WW.EXE's unit flags 0x100, 0x400, 0x2000: docs/formats.md) */
enum { SF_PASSIVE = 1, SF_AGGRESSIVE = 2, SF_HUNT = 4 };
/* War Wind II's stances, by the game's numbers (a unit's 16 bits at +0x1ec; WARWIND2.EXE 0x432a70):
 * aggressive fires on sight and follows; defensive fires on sight and holds its ground; reactive
 * fires when fired on, then follows; evasive gets away from who fires on it and fights when it cannot. */
enum { STANCE2_AGGRESSIVE = 0, STANCE2_DEFENSIVE = 1, STANCE2_REACTIVE = 2, STANCE2_EVASIVE = 3 };

#define SIM_TRIGGERS 64
typedef struct {                       /* a mission script's trigger, made at the start (docs/formats.md) */
	uint8_t cond, act, cmd, once, done;
	uint8_t cls, side, type;           /* condition 1: the class, side and type (255 any); 7, 11: the side */
	int16_t count, reload;             /* condition 1: how many; 5: the countdown and its reload */
	int16_t ox, oy, oatk; uint8_t opoint;   /* order 2 (or 1 with a place given): the square, attack (1) or go (0) */
	int16_t num[2];                    /* order 4: numbers for the action (9: the unit flags, 1 set or 2 clear) */
	int16_t pts[4][2]; uint8_t npts;   /* condition 7: the squares */
	int16_t rect[4][7]; uint8_t nrect; /* condition 3: the objects listed (owner, class, type, x0, y0, x1, y1) */
	uint16_t item[8]; uint8_t nitem;   /* condition 6: the items listed (World.thing) */
	int32_t startRes;                  /* condition 11: the side's resources at the start */
} SimTrigger;

enum { SIM_EV_FIRE = 1, SIM_EV_LAND, SIM_EV_DEATH, SIM_EV_SPELL, SIM_EV_STRUCT_HIT, SIM_EV_RAZED, SIM_EV_WALL_BROKEN,
       SIM_EV_SAY, SIM_EV_MINE, SIM_EV_DRONE,
       /* for sound (WW.EXE's calls): a unit strikes or fires (a = the unit), is hit and stands (a = the unit), a job in a
        * building is done (a = the owner), an item picked up (a = the unit) or put down, a unit joins the player (a = the unit) */
       SIM_EV_ATTACK, SIM_EV_HURT, SIM_EV_DONE, SIM_EV_PICKUP, SIM_EV_DROP, SIM_EV_JOIN,
       SIM_EV_WORK, SIM_EV_FOUND, SIM_EV_NOWAY,
       SIM_EV_USE, SIM_EV_BLAST, SIM_EV_ALARM, SIM_EV_CAST2, SIM_EV_NOCAST, SIM_EV_NOFUNDS };   /* NOFUNDS: War Wind, a = the owner: its builder got to the place and the price was not there */   /* CAST2: a War Wind II spell (a) has been cast; NOCAST: one (a) came to nothing where it was to be cast */       /* War Wind II: a unit (a) has used a thing it held; a bomb of kind a (ITEM2_) has gone off */   /* NOWAY: a planned building dropped, its builder cannot walk there (a = the owner) */
             /* a worker's stroke at a resource (a = the unit); a building begins to rise (a = the owner) */   /* DRONE: a = the drone's sound (RES.003) */          /* MINE: a land mine went off */                       /* SAY: a = a RES.000 string for the human player (a spell failed) */
/* a: the bolt's colour (0-4) for fire and land, the unit's index for death, the spell for a spell cast */
enum { UNIT_ALIVE, UNIT_DYING, UNIT_DEAD, UNIT_ABOARD, UNIT_FLYING, UNIT_WRECK };   /* ABOARD: a passenger in a vehicle, off the map; FLYING: a drone in the air, over everything and not to be hurt (WW.EXE) */

/* A ranged attack in flight, and the sparks it leaves behind (seen in the game: the Shaman's bolt
 * is frame 0 of RES.001 set 269, its trail and the burst on the target frames 1-3). */
#define SIM_MAXSHOTS 128
#define SIM_FUSES 16
#define SIM_MAXPUFFS 512
#define SHOT_AT_BUILDING 0xffff
typedef struct {
	int32_t x, y;                      /* centre, map pixels << 8 */
	uint16_t from, to;                 /* 1 + shooter, 1 + target; to = 0: slot free, SHOT_AT_BUILDING: see tb */
	uint16_t tb;                       /* 1 + the building it flies at */
	uint8_t age;                       /* steps in flight */
	uint16_t sprite;                   /* RES.001 entry of the bolt */
} Shot;
typedef struct {
	int16_t x, y;                      /* centre, map pixels */
	uint8_t age;                       /* steps since it was left; 0 = slot free */
	uint16_t sprite;
} Puff;

/* Spells, from WW.EXE: who may learn them (per race, six records) and what casting costs. */
#define SIM_SPELLS 20
typedef struct { uint32_t need; uint8_t spell, bit, advanced, minMana; } LearnRule;
typedef struct { uint8_t cost; int8_t range; uint16_t time; } SpellStats;
#define SPELL_ANYWHERE (-64)           /* a range in the table: no limit */
/* What Clairvoyance and Seer leave: the player sees the squares x0..x1, y0..y1 until `until`. */
#define SIM_MAXEYES 32
#define SIM_MAXMETEOR 256
typedef struct { uint8_t owner; int16_t x0, y0, x1, y1; uint32_t until; } Eye;

typedef struct {
	World *world;
	UnitStats stats[256];
	BuildingStats bstats[SIM_BUILDING_TYPES];
	LearnRule learn[4][6];
	SpellStats spell[SIM_SPELLS];
	Eye eye[SIM_MAXEYES];
	struct { int16_t x, y; uint8_t owner; uint16_t caster; uint32_t until; } meteor[SIM_MAXMETEOR];   /* Meteor Storm: burning squares */
	uint8_t creatureKinds, creatureKind[11], creaturesListed;   /* the creature types on the map, for Phantasm and Summoning (WW.EXE: listed at load) */
	long resources[9];                 /* per player */
	Site site[SIM_MAXSITES];
	uint8_t *left;                     /* gw x gh: loads left in a crystal or forest square */
	uint16_t *btimer;                  /* per World.thing: a building's timer (an Inn's next arrival) */
	uint16_t *bhp;                     /* per World.thing: a building's hit points */
	uint8_t *item;                     /* per World.thing: an item's kind (ITEM_*), 0 not an item; carried items are THING_GONE */
	uint16_t vehicleWork[8], vehicleStroke[8];       /* War Wind: steps before a laid-down vehicle is whole, and steps a repair stroke on it */
	uint16_t vehicleSprite[8], vehiclePrice[8][4];   /* from WW.EXE; 6 and 7 the drones */
	int16_t heroX[SIM_HERO_PLACES], heroY[SIM_HERO_PLACES];   /* the map's hero places, -1 none */
	char heroName[8][SIM_NAME];        /* the names typed in the Hall, by slot (a unit's hall - 1); empty: none */
	uint8_t itemIcon[16];              /* per kind: 1 + its slot picture (RES.001 225), from WW.EXE */
	uint16_t *itemAmt;                 /* and its amount (resources 100-299, bio-slag 1-2; WW.EXE) */
	long razed[9];
	uint16_t piecePrice[PIECES + 2][4];  /* by race, from WW.EXE; then the attack and scout drones */                     /* per player: its buildings destroyed */
	int vehiclesMade[9];
	uint16_t bioPrice[5][4], treatPrice[4];   /* WW.EXE: bio-upgrade prices by kind and race, treatment a point by race */
	uint16_t upgradeSteps;             /* WW.EXE's time for an upgrade (its time table, entry 3), as simulation steps (assumed) */               /* per player, for tests */
	uint32_t discovered[9];            /* per player: the race's discoveries made (bits 0-17, docs/formats.md) */
	long influence[9];                 /* per player, 0-5000 */
	long supplies[9], butanium[9];     /* War Wind II, per player: the two stocks */
	uint8_t food;                      /* War Wind II's "Use Food": 0 supplies only count who may be made (the game's default), 1 they are a stock that is eaten */
	uint8_t hungry[9], dry[9];         /* War Wind II: out of supplies, out of butanium when they were last settled */
	int8_t skillMax[5][10];            /* War Wind II: the highest extended training takes each skill, by side5 */
	struct { uint8_t level, self, range; uint16_t mana, time; } spell2[SIM_SPELLS2];   /* War Wind II: the spells and inventions (ww2exe.h, Ww2Spell) */
	uint8_t spellN2[5][6], spellFirst2[5];   /* by side5: how many spells each level adds, and the kind's first */
	int16_t route2[2][14][2];          /* War Wind II: the two routes of maps 28 and 24 (ww2exe.h, ww2ExeRoutes) */
	int8_t area2[SIM_AREA2][2];        /* the squares round a place the area spells reach, as offsets */
	uint32_t nature2[9], world2[9];    /* War Wind II, per player: the step until which it sees through nobody's animals (Nature Seeing) and sees the whole map (Worldly Sight) */
	uint8_t magic2[9][2];              /* per player: the spell level reached by research, [0] for side5 1, 2 and 4, [1] for 0 and 3 */
	struct { int32_t thing; uint16_t left; uint8_t bit, owner; } lab[SIM_LABS];   /* War Wind II: research under way in a building; left 0 = free */
	int human;                         /* the person's player in a campaign or a game alone, 0 none (the campaign's rules: units given over, its script's "human") */
	uint16_t humans;                   /* bit p: player p is a person (at this or another machine; network play); 0: only human is. Only a person's units take on sides 9-12 by themselves (WW.EXE); the map's lists of what may be built are a person's */
	int32_t leaderUnit;                /* War Wind II's campaign: the person's leader, a unit + 1 (simLeaderStart2); 0: whoever is of a leader's type */
	uint8_t side2[9];                  /* War Wind II: each player's side, 1-4, 0 none (the game: the player's record; here from what it has as the map starts, or simLeaderStart2) */
	uint8_t ally[9];
	uint8_t scripted[13];              /* a mission script runs the side: 1 with no plan of its own (modes 0-3), 2 with one */
	int nTrig, nSquad;
	SimTrigger trig[SIM_TRIGGERS];                   /* per player: bit q-1 = player q on its side (the scenario's Alliances; 0 none) */
	int news[9];                       /* per player: 1 + the discovery just made, or -1 nothing found; 0 none */
	/* per player, for the end screen: units that have joined (at the start and hired), lost,
	 * destroyed of others', buildings finished */
	long clan[9], lost[9], killed[9], built[9];
	long gathered[9];
	/* the Inns (WW.EXE, docs/formats.md): each player's strategy, the misses since its last
	 * newcomer, the cheat that hurries them, and for heroes the game's mission number (0: none
	 * come) with the missions each may come in */
	uint8_t recruitPlan[9], innMiss[9], innFast;
	uint8_t special[96];               /* per unit type: its "Special" (RES.000 969 + it), WW.EXE's tables */
	uint8_t quickWork;                 /* the cheat: building, training and research take one step */
	uint8_t stacked;                   /* the map put two or more units on one square (they share it until they walk away) */
	int heroMission; uint32_t heroMask[14];
	int mission;                       /* a campaign mission 0-6 (the human's race's), -1 none: its restrictions apply */                  /* resources brought in by its workers */
	Unit *unit; int nUnit, capUnit;    /* units arriving during play are added at the end */
	uint16_t *occ;                     /* gw x gh: 1 + the unit holding the square, 0 = none */
	uint8_t *detect;                   /* 9 x gw x gh: per player, the highest stealth level found on each square (remade every step) */
	struct { uint16_t price; uint8_t supplies, butanium; } make2[104];   /* War Wind II: what the order to make a machine pays, by unit type (ww2exe.h, Ww2Make); price 0: not a machine */
	Ww2AiTables ai2t;                  /* War Wind II: the computer players' tables (ww2exe.h), for ai2.c */
	struct { uint16_t ask, price, steps; uint8_t butanium; } laid2[9];   /* War Wind II: what a builder lays, by LAY2_ (ww2exe.h, Ww2Laid; steps: the simulation's) */
	int8_t wallFrame2[32]; int16_t roadFrame2[16];   /* War Wind II: a wall or road piece's frame by its neighbours (ww2exe.h, ww2ExePieces) */
	uint8_t researchUnit2[16];         /* War Wind II: the unit type each of the first 16 researches is for (0x4c6570) */
	uint8_t mission2, phase2; uint16_t ev2;   /* War Wind II: the campaign map 1-48 (0 none), map 23's part, EV2_ bits */
	uint32_t tick;
	uint32_t rng;                      /* the game's own random numbers: same seed, same game */
	uint32_t waits, detours, stops, swaps;   /* counts, for tests */
	uint32_t hits, misses, deaths, shots;
	Shot shot[SIM_MAXSHOTS];
	struct { uint16_t thing, by; uint8_t byType; int16_t x, y; uint32_t at; } fuse2[SIM_FUSES];   /* War Wind II: bombs thrown and lying until they go off: 1 + the thing (0 free), 1 + who threw it and its type, the square, the step */
	Puff puff[SIM_MAXPUFFS];
	/* Events for sound (and anything else outside the simulation): the caller reads ev[0..nev) and
	 * clears nev; when full the oldest stay. Not part of the game's outcome. */
	struct { uint8_t kind; uint16_t a; int16_t sx, sy; } ev[96];
	int nev;
	uint8_t hitChance[9];              /* per player: the base chance to hit, % (70, War Wind II 65; the options' difficulty changes it) */
	int8_t hitHarm[9];                 /* per player: % more damage its units take (War Wind; 0, the difficulty changes it) */
	uint32_t cryUntil[9];              /* per player: the step its Battle Cry ends (War Wind); last in the struct: saves made before it load (save.c) */
} Sim;

#define SIM_PUFF_STEP 3                /* steps per spark frame (1, 2, 3), then it is gone */

/* Builds the units from the world's things and the passability grid. exe: the game's WW.EXE,
 * for the unit tables (may be NULL: then every unit gets placeholder stats). */
int  simInit(Sim *s, World *w, const char *exe);
void simFree(Sim *s);
/* What the path finder keeps between searches (the ways a group shares, findPath) is
 * stale: for whoever changes the map's blocked squares or the units behind the simulation's back
 * (loading a saved game). */
void simPathsForget(void);
void simStep(Sim *s);
int  simBig(const Unit *u);         /* War Wind's Truck and Cruiser: holds two squares by two, (sx, sy) the top left one */
/* Orders: move the selected units of player `owner` to square (sx, sy). */
void simOrderMove(Sim *s, int owner, int sx, int sy);
/* Orders: the selected units of player `owner` attack unit `target` (an index into unit[]). */
void simOrderAttack(Sim *s, int owner, int target);
/* Orders: the selected units of player `owner` stop (finishing the step under way). */
void simOrderStop(Sim *s, int owner);
void simOrderAttackClose(Sim *s, int owner, int target);   /* attack, closing to the next square whatever its range */
/* Way points (WW.EXE's "rubber band"): the selected units walk to each square in turn; with
 * loop each ends on its own square and starts over for ever (a patrol). simWayLimit: how many
 * points the selection may have (its highest member's: 4, 3 or 2). 0, or why not. */
enum { SIM_WAY_MOVING = -40, SIM_WAY_MANY = -41, SIM_WAY_FAR = -42, SIM_WAY_TYPES = -43, SIM_FORM_NONE = -44 };
/* The sidebar's lists (WW.EXE): the ranks (1-12) of the player's recruits waiting in its Inns,
 * and its projects under way: the unit and how far along (done of `of` steps). Each: how many. */
int  simInnList(const Sim *s, int owner, uint8_t *rank, int max);
int  simProjects(const Sim *s, int owner, int *unit, int *done, int *of, int max);
int  simWayLimit(const Sim *s, int owner);
int  simWayCheck(const Sim *s, int owner);
int  simOrderWay(Sim *s, int owner, const int16_t (*pts)[2], int n, int loop);
/* The group move: each selected unit keeps its place relative to `anchor` (a unit, or -1 for
 * the one nearest the place). Only with a leader, advanced scout or advanced warrior selected
 * (SIM_FORM_NONE without); 4 units for each of the latter two and 3 for a leader, the rest
 * leave the selection (*allowed, *had say so). */
int  simOrderFormation(Sim *s, int owner, int tx, int ty, int anchor, int *allowed, int *had);
/* May player `owner` put building `type` (0-23) with its top-left at square (sx, sy)? builder:
 * the unit that will build it (it may stand there), or -1. Squares must be on the map, open
 * ground (not water, forest, walls or buildings) and free of other units; whether the player
 * has looked there is the caller's to check. */
/* The steps of a walk from the unit's square to (tx, ty) or next to it, -1 when there is no way. */
int  simPathLength(const Sim *s, int unit, int tx, int ty);
int  simCanPlace(const Sim *s, int type, int sx, int sy, int builder);
/* Orders: unit `builder` of player `owner` builds `type` at (sx, sy), paying its price now (seen
 * in the game). 0 on success, -1 not allowed there, -2 not enough resources. */
int  simOrderBuild(Sim *s, int owner, int builder, int type, int sx, int sy);
/* May unit `builder` build `type` at all (the tech tree: who may build it, which buildings,
 * units and research it needs, and its price)? 0, SIM_NEED_BUILDER - rank, SIM_NEED_BUILDING -
 * role, SIM_NEED_UNIT - rank, SIM_NEED_RESEARCH - role or SIM_NEED_RESOURCES. simOrderBuild
 * checks it too (and returns its code). In War Wind II: -1 (not its side's, or one of the greater
 * buildings nobody builds), SIM_NEED_BUILDER - level of the building skill (1, 2), SIM_NEED_BUILDER
 * - 4 - level of the construction skill, SIM_NEED_BUILDING - the building type missing, or
 * SIM_NEED_RESOURCES; simCanPlace takes the footprint's top left square and the builder will
 * stand one square in from it. */
int  simMayBuild(const Sim *s, int builder, int type);
/* Whether a campaign mission forbids a building role or a trained unit type for a race (the
 * game hides those; WW.EXE). */
int  simForbiddenRole(const Sim *s, int race, int role);
int  simForbiddenUnit(const Sim *s, int race, int type);
/* The unfinished site of `owner` covering square (sx, sy), or -1; and sending a worker to carry on
 * building it (a site whose builder was sent elsewhere waits). 0 or -1. */
int  simSiteAt(const Sim *s, int owner, int sx, int sy);
int  simOrderResume(Sim *s, int owner, int unit, int site);
/* Orders: unit `worker` of `owner` mines the crystal or forest at square (sx, sy) and carries
 * the loads to the nearest Courthouse, over and over, moving on to the nearest other source of
 * the same kind when it is used up. 0, or -1 (no worker, nothing to mine there). */
int  simOrderMine(Sim *s, int owner, int worker, int sx, int sy);
/* Orders: the worker takes what it carries to the nearest Courthouse now. */
int  simOrderReturn(Sim *s, int owner, int worker);   /* loads, and items worth resources (simCashable), to the nearest Courthouse */
int  simCashable(const Sim *s, const Unit *u);
int  simMayLay(const Sim *s, int worker, int kind);
int  simSeesMine(const Sim *s, int player, int k);   /* may the player see the land mine World.thing k (its own, spent, or found by Clairvoyance, Seer, Land Vision or Vision Quest) */
enum { DETECT_LEVEL = 7, DETECT_MINES = 0x80 };   /* Sim.detect: the stealth level found, and mines found */   /* who may lay a piece (WW.EXE 0x4508dc): 0, or the SIM_NEED_ code */
int  simCanSteal(const Sim *s, int u);   /* "Take resources": a worker inside a Courthouse with resources in it */
int  simOrderSteal(Sim *s, int owner, int u);
/* Items: the one lying on square (sx, sy) or -1; slots a unit has free; walking onto an item to
 * pick it up; putting down what it carries (the second slot first) on its square or the nearest
 * free one round it. */
int  simItemAt(const Sim *s, int sx, int sy);
/* War Wind II: the kind of the item thing (ITEM2_), -1 not one; lying about or carried. */
int  simItemKind2(const Sim *s, int thing);
/* War Wind II: the stance for every selected unit and vehicle of `owner` (0x436130 and the three after it); for one unit. */
void simOrderStance2(Sim *s, int owner, int stance);
/* War Wind II's campaign missions have no scripts; the game's code has cases for some maps
 * (docs/formats.md, "What the game's code does for single maps"). simMission2 says which map,
 * 1-48, is played. Sim.ev2 keeps what happened that the mission's end asks about; Sim.phase2 is
 * 1 in the second part of map 23. simNoteRead2: the person has read what the unit has to say. */
enum { EV2_MUST = 1, EV2_T66 = 2, EV2_T91 = 4, EV2_BONCA = 8, EV2_READ = 16, EV2_PACIFIED = 32, EV2_PHOTO = 64, EV2_LEFT = 128 };   /* PHOTO: map 10's trader has sold the photograph (on to map 12); LEFT: on map 24 a unit has reached its route's end (lost) */
#define ROUTE2_LEFT 255   /* PACIFIED: map 9's Prime Minister of player 2 has been under a Soothing Voice (0x40cca0) */
void simMission2(Sim *s, int level);
/* War Wind II: a trader (0x487e60 bit 26, 0x41f4c0, 0x4194d0). simShop2: what the unit sells on
 * this map, as item kinds (ITEM2_) with their prices in resources; the number of them, 0 when it
 * sells nothing. simOrderBuy2: the player pays, the trader takes the thing in a free hand and
 * puts all it holds down round itself. 0, SIM_NEED_RESOURCES, or -1 (not sold, or no hand free). */
#define SIM_SHOP2 6
int  simShop2(const Sim *s, int unit, uint8_t kind[SIM_SHOP2], uint16_t price[SIM_SHOP2]);
int  simOrderBuy2(Sim *s, int owner, int unit, int kind);
void simNoteRead2(Sim *s, int unit);
void simUnitStance2(Sim *s, int unit, int stance);
int  simFreeSlots(const Sim *s, const Unit *u);
int  simOrderTake(Sim *s, int owner, int unit, int thing);
int  simOrderDrop(Sim *s, int owner, int unit);
/* War Wind II: using what a unit holds (sim.c, "using what is carried"). simItemUse2: what a
 * click on the thing in that place would do: 0 nothing, SIM_USE_NOW at once (Medical Kit, Rage
 * Potion), SIM_USE_BOMB or SIM_USE_TELEPORT after a click on a square. simOrderUse2 does it (tx,
 * ty: the square, not read for SIM_USE_NOW): 0 done or on its way, -1 not now (nothing there,
 * full life, too far, no room to land), SIM_USE_HERE the bomb went off where the unit stands,
 * for want of the bomb skill. simArmour2 and simEats2: a unit's armour and what it eats with
 * what it holds counted. simGiveItem2 (for tests): a new thing of a kind into the unit's first
 * free place; the place, or -1. */
enum { SIM_USE_NOW = 1, SIM_USE_BOMB, SIM_USE_TELEPORT, SIM_USE_HERE };
int  simItemUse2(const Sim *s, int unit, int slot);
int  simOrderUse2(Sim *s, int owner, int unit, int slot, int tx, int ty);
int  simArmour2(const Sim *s, const Unit *u);
int  simEats2(const Sim *s, const Unit *u);
int  simGiveItem2(Sim *s, int unit, int kind, int amt);
/* War Wind II: spells and inventions (sim.c, "spells and inventions"). The 31 are numbered as the
 * game's table; SPELL2_DONE has a bit for each the engine does. simSpellLevel2: a unit's magic
 * skill, 0 none. simSpells2: the spells its list shows, in the list's order; how many.
 * simSpellCost2: the mana one would take now. simMayCast2: 0, SIM_NEED_MANA, SIM_SPELL_NOT (the
 * engine does not do that one) or SIM_CANNOT (not its spell, stunned, pacified, no free place for
 * what it makes). simOrderCast2: as simMayCast2; a spell with Sim.spell2[].self is done at once,
 * any other when the unit has come within its range of the square (tx, ty), where it may still
 * fail (SIM_EV_NOCAST). */
enum { SPELL2_PATHFINDER, SPELL2_EYE, SPELL2_NATURE, SPELL2_EARTHFORM, SPELL2_REGROWTH, SPELL2_RESURRECT,
       SPELL2_SPIRIT, SPELL2_SOOTHE, SPELL2_HARVEST, SPELL2_TOUCH, SPELL2_WIND, SPELL2_IMPLORE,
       SPELL2_DARK, SPELL2_ANTIMAGIC, SPELL2_BLAST, SPELL2_STUN, SPELL2_WILL, SPELL2_WORLDLY,
       SPELL2_POISON, SPELL2_RAGE, SPELL2_OIL, SPELL2_ENCHANT,
       SPELL2_RATIONS, SPELL2_DEFOLIANT, SPELL2_FOG, SPELL2_CRYO, SPELL2_TOOLS, SPELL2_CHEMICAL, SPELL2_MEDKIT, SPELL2_ARMOUR, SPELL2_TELEPORT };
#define SPELL2_DONE (1u << SPELL2_PATHFINDER | 1u << SPELL2_EYE | 1u << SPELL2_NATURE | 1u << SPELL2_EARTHFORM | 1u << SPELL2_RESURRECT | 1u << SPELL2_IMPLORE | 1u << SPELL2_WORLDLY | 1u << SPELL2_REGROWTH | 1u << SPELL2_SPIRIT | 1u << SPELL2_SOOTHE | 1u << SPELL2_HARVEST | 1u << SPELL2_TOUCH | 1u << SPELL2_WIND \
	| 1u << SPELL2_DARK | 1u << SPELL2_ANTIMAGIC | 1u << SPELL2_BLAST | 1u << SPELL2_STUN | 1u << SPELL2_WILL \
	| 1u << SPELL2_POISON | 1u << SPELL2_RAGE | 1u << SPELL2_OIL | 1u << SPELL2_ENCHANT \
	| 1u << SPELL2_RATIONS | 1u << SPELL2_DEFOLIANT | 1u << SPELL2_CRYO | 1u << SPELL2_TOOLS | 1u << SPELL2_CHEMICAL | 1u << SPELL2_MEDKIT | 1u << SPELL2_ARMOUR | 1u << SPELL2_TELEPORT)
#define SIM_SPELL_NOT (-702)
int  simSpellLevel2(const Sim *s, const Unit *u);
int  simSpells2(const Sim *s, const Unit *u, uint8_t out[SIM_SPELLS2]);
int  simSpellCost2(const Sim *s, const Unit *u, int spell);
int  simMayCast2(const Sim *s, int unit, int spell);
int  simOrderCast2(Sim *s, int owner, int unit, int spell, int tx, int ty);
/* Casters join (0x48c740, 0x48cd60, 0x48a340): the other selected units of the caster's owner
 * that know the spell put their mana with the caster's. simMayCast2 counts theirs when the
 * caster is selected; simOrderCast2 links them, and the price is shared out when the spell is
 * cast. simGroupMana2: the mana the caster and those would have together.
 * Earth Form: simCanUnmorph2 a unit that may turn back; simOrderUnmorph2 does it.
 * simSeesMine2: player p sees War Wind II mine (thing k): its own, or found by The Eye.
 * simNature2, simWorldly2: player p sees through nobody's animals, sees the whole map now. */
int  simGroupMana2(const Sim *s, int unit, int spell);
int  simCanUnmorph2(const Sim *s, int unit);
int  simOrderUnmorph2(Sim *s, int owner, int unit);
int  simSeesMine2(const Sim *s, int p, int k);
int  simNature2(const Sim *s, int p);
int  simWorldly2(const Sim *s, int p);
void simHurtUnit(Sim *s, int unit, int dmg);       /* for tests: that much harm from nobody */
void simHurtBuilding(Sim *s, int thing, int dmg);  /* for tests: that much harm to a building or wall piece from nobody */
void simGiveUnit(Sim *s, int unit, int owner);    /* for tests: the unit changes sides, as Command Voice does it */
int  simAddUnit(Sim *s, int type, int owner, int sx, int sy);   /* for tests: a new unit on a free square; its number, or -1 (Sim.unit may move) */

/* War Wind II: what a builder lays on the ground (WARWIND2.EXE 0x454260 who may, 0x42fc60 and
 * 0x42f300 the order, 0x42c740 the thing appearing; docs/formats.md "Mines and alarms"). LAY2_ is
 * the place in the game's list. Made so far: the two mines, the alarm and the Chemical Bomb.
 * simMayLay2: 0, SIM_NEED_RESOURCES (the list shows it crossed), or SIM_CANNOT (not offered: the
 * skill is short, or the engine cannot make it yet). simOrderLay2 sends the unit to stand beside
 * the square; there it pays, works the thing's time and the thing is on the square: 0, or
 * SIM_NEED_RESOURCES, SIM_NEED_BUTANIUM, SIM_CANNOT (not there). simLayPrice2: its resources,
 * and through *butanium its butanium. simSetAt2: the mine or alarm (a World.thing) on a square,
 * -1 none. simDetonate2: the owner's Remote Mine goes off (0x43c030 order 0xdc); 0 if it did.
 * simPlaceSet2 puts a mine or an alarm (WW2_TRIP, WW2_REMOTE, WW2_ALARM), a wall or road piece
 * (WW2_BARRICADE ... WW2_ROAD_YAVAUN) or a bridge (WW2_BRIDGE, WW2_CONTROL) down at once, for
 * tests: the thing, or -1. An alarm that has begun to ring raises SIM_EV_ALARM (a: the thing). */
enum { LAY2_ROAD, LAY2_BARRICADE, LAY2_FENCE, LAY2_BRIDGE, LAY2_CONTROL, LAY2_TRIP, LAY2_REMOTE, LAY2_ALARM, LAY2_BOMB, LAY2_KINDS };
int  simMayLay2(const Sim *s, int unit, int what);
int  simOrderLay2(Sim *s, int owner, int unit, int what, int tx, int ty);
/* A road, a barricade or a fence in a line: from (tx, ty) towards (ex, ey) along the longer of
 * the two ways, a piece at a time, each paid as it is begun; it ends where a piece has no room.
 * Anything else is laid once, at (tx, ty); a bridge covers the 2 x 2 squares from there. */
int  simOrderLayLine2(Sim *s, int owner, int unit, int what, int tx, int ty, int ex, int ey);
/* War Wind II: the machines a builder makes (vehicles, drones, cannons, towers: unit types; a
 * side's are in its build list after the buildings). simMayMake2: 0; SIM_NEED_RESOURCES,
 * SIM_NEED_BUTANIUM or SIM_NEED_SUPPLIES (the list shows it crossed); anything else: not offered
 * (not its side's, the skill, a building or the research missing, forbidden on the map).
 * simMakeKind2: how a type is put down, MAKE2_ONE a square of land, MAKE2_BLOCK 2 x 2 squares of
 * land, MAKE2_SKIFF a square of water at the shore, MAKE2_BOAT 2 x 2 squares half of them water,
 * MAKE2_SELF nowhere (the builder turns into it); -1 not a machine. simMakeRoom2: may it be put
 * with its top left square there. simOrderMake2: the builder goes to stand by the place, pays
 * there (simMakePrice2: the order's own table) and the machine is there with 1 hit point, a
 * being its maker's, a vehicle nobody's; it gains 2 every step of the game's 16 a second while
 * the builder stays at work: 0, a SIM_NEED_ code, SIM_CANNOT. */
enum { MAKE2_ONE, MAKE2_BLOCK, MAKE2_SKIFF, MAKE2_BOAT, MAKE2_SELF };
int  simMayMake2(const Sim *s, int unit, int type);
int  simMakeKind2(const Sim *s, int type);
int  simMakeRoom2(const Sim *s, int type, int x, int y);
int  simMakePrice2(const Sim *s, int type, int *butanium);
int  simOrderMake2(Sim *s, int owner, int unit, int type, int tx, int ty);
int  simLayRoom2(const Sim *s, int unit, int what, int x, int y);   /* 1 if that thing may be laid there by that unit now */
int  simPieceAt2(const Sim *s, int x, int y, int type);            /* the wall or road piece (WW2_BARRICADE ...) on a square, -1 none */
int  simBridgeAt2(const Sim *s, int x, int y);                     /* the bridge covering a square, -1 none */
int  simToggleBridge2(Sim *s, int owner, int thing);               /* a control bridge of the player's: drawn in, or out again; 0 done */
int  simWallFrame2(const Sim *s, int x, int y, int type);          /* the frame a wall piece there would show by its neighbours */
int  simRoadBits2(const Sim *s, int x, int y, int type);           /* the sides a road of that type lies on (1 north, 2 east, 4 south, 8 west of it; 15: the road itself) */
int  simLayPrice2(const Sim *s, int what, int *butanium);
int  simSetAt2(const Sim *s, int x, int y);
int  simDetonate2(Sim *s, int owner, int thing);
int  simPlaceSet2(Sim *s, int owner, int kind, int x, int y);
/* Vehicles: a unit walks up to an own vehicle with room and gets in; a vehicle lets everyone out
 * on the free squares round it (land for land units). A passenger counts as alive. */
/* The Hall of Heroes: may unit u go into it (the owner's living units but the leader, its
 * mercenaries, heroes, creatures, summoned ones and vehicles); what it would keep; and putting
 * heroes on the map's places in order (place k gets hero k; returns how many came in). */
int  simHallMay(const Sim *s, int owner, int unit);
void simHeroOf(const Sim *s, int unit, SimHero *out);
const char *simUnitName(const Sim *s, const Unit *u);   /* the name typed for it in the Hall, or NULL */
int  simPlaceHeroes(Sim *s, int owner, const SimHero *h, const uint8_t *slot, int n);
int  simIsVehicle(int type);
int  simIsDrone(int type);
int  simAlive(const Unit *u);
static inline unsigned simPersons(const Sim *s) { return s->humans ? s->humans : s->human >= 1 && s->human <= 12 ? 1u << s->human : 0; }   /* Sim.humans, or else the one human */
static inline int simPerson(const Sim *s, int player) { return player >= 1 && player <= 12 && (simPersons(s) >> player & 1); }   /* a person plays it */
int  simPassengers(const Unit *v);
int  simOrderBoard(Sim *s, int owner, int unit, int vehicle);
int  simOrderUnload(Sim *s, int owner, int vehicle);
int  simIsSource(const Sim *s, int sx, int sy);
/* Hiring a recruit waiting in an Inn: 0 hired (it walks out), SIM_NEED_RESOURCES, or
 * SIM_NEED_HOME (no room in the player's homes; nothing is taken). Send away: it leaves. */
enum { SIM_NEED_RESOURCES = -2, SIM_NEED_HOME = -3 };
int  simHire(Sim *s, int owner, int recruit);
int  simSendAway(Sim *s, int owner, int recruit);
int  simHirePrice(const Sim *s, int unit);
enum { RECRUIT_NORMAL, RECRUIT_WAR, RECRUIT_BALANCED, RECRUIT_HERO };
void simSetRecruitPlan(Sim *s, int player, int plan);
/* A campaign mission: heroes may come to the Inns as WW.EXE's table says (mission: the game's
 * number, LEVELS.DAT slot + 1). */
void simHeroMission(Sim *s, const char *exe, int mission);
int  simPopulation(const Sim *s, int owner);     /* own units that need housing */
int  simHousing(const Sim *s, int owner);        /* how many the player's finished homes house */

/* Training (docs/rules.md, tech tree): a unit becomes another rank of its race in a war college
 * (role 3), technical facility (4) or arcanery (5). Ranks: 1 leader, 2 worker, 3 advanced
 * worker, 4 mercenary, 5 scout, 6 advanced scout, 7 warrior, 8 advanced warrior, 9 mage, 10
 * advanced mage. Kinds offered: TRAIN_WARRIOR ... TRAIN_ADVWORKER, as the game's four "train"
 * commands. simTrainKinds lists the kinds unit u may be offered (the player has the building and
 * its research); simOrderTrain pays at the order and sends it in: 0, SIM_NEED_RESOURCES,
 * SIM_NEED_BUILDING - role, or SIM_NEED_UNIT - rank (for the game's "You need ..." messages). */
enum { TRAIN_WARRIOR, TRAIN_SCOUT, TRAIN_MAGE, TRAIN_ADVWORKER, TRAIN_MACHINE };   /* MACHINE: War Wind's war machine, of a unit with all five bio-upgrades */
enum { SIM_NEED_BUILDING = -100, SIM_NEED_UNIT = -200, SIM_NEED_BUILDER = -300, SIM_NEED_RESEARCH = -400, SIM_FORBIDDEN = -500 };
int  simTrainKinds(const Sim *s, int u, int kinds[4]);
void simUnitWalkOut(Sim *s, int unit);                /* a unit standing in a building (a builder done with it) walks out of it, as one does when its building is finished */
int  simDoorOffset(int type, int *dx, int *dy);                 /* War Wind: where in its footprint a building of this type has its door; 0 none */
int  simDoorSquare(const Sim *s, int thing, int *x, int *y);   /* War Wind: a building's door square (inside its footprint); 0 none */
int  simTrainRole(const Sim *s, int u, int kind);   /* War Wind: the role of the building that training is done in; -1 none */
int  simOrderTrain(Sim *s, int owner, int u, int kind);
/* Research: a unit standing in a finished war college, technical facility or arcanery whose
 * research the player hasn't done can conduct it. simResearchRole: that role, or -1. */
int  simResearchRole(const Sim *s, int u);
/* The discoveries a research by unit u (inside the building) could make now, as the game decides
 * them by race, building and the unit's rank; 0 = nothing to research there. */
uint32_t simResearchOpen(const Sim *s, int u);
/* War Wind II (WARWIND2.EXE; docs/formats.md, "War Wind II's economy"). Cutting trees and bringing
 * the loads to a store are simOrderMine and simOrderReturn; training is simOrderTrain with the type
 * the command names as `kind` (a unit "with potential" becomes the next type). */
long simStoreLimit(const Sim *s, int owner);             /* the most resources the owner's stores hold; no limit in War Wind */
int  simHirePrice2(const Sim *s, int hirer);             /* what this unit pays to hire a townsperson; -1: it cannot hire */
int  simHiredType2(const Sim *s, int hirer, int type);   /* the type a hired unit of `type` becomes */
/* War Wind II's campaign (0x475d50): the person's leader is the unit of theirs standing on the
 * map's start marker, whatever its type; where nobody stands there the side's first leader (Prime
 * Maker, Prime Minister, K. Richards, J. Bruener) is put there. Returns the unit, -1 none. */
int  simLeaderStart2(Sim *s, int player, int side, int type);
/* War Wind II (0x45abe0): every being of `owner` that is of a leader's type of `side` gets back
 * what that leader had when the last map was won: store[type - the side's first], where has[] is set. */
void simLeadersBack2(Sim *s, int owner, int side, const SimHero *store, const uint8_t *has);
int  simOnStart2(const Sim *s, int unit);             /* it stands on the map's start marker, or rides in a vehicle that does */
int  simLeaderFirst2(int side, int *count);          /* the side's first leader type and how many it has (0x45a600); 0 no such side */
int  simLeaderPick2(Sim *s, int player, int side, int type, const SimHero *store, const uint8_t *has);   /* the leader made at the start becomes another of the side's; 0 done */
/* A player's leader: the unit, -1 none (dead, or never had one). */
int  simLeader2(const Sim *s, int player);
int  simSide2(int unitType);                             /* War Wind II's side of a unit type, 1-4; 0 none */
int  simBuildingSide2(int type);                         /* and of a building type */
/* War Wind II: making a standing building into the greater one its table names (a House of Justice
 * into a Sanctuary): at once, for 5000 resources whatever the greater one's price (as the game's
 * code has it; the price is only what the player must have to be offered it). simMayGreater2: 0,
 * -1 (nothing to become, not the player's, not standing), SIM_NEED_BUILDING - type, SIM_CANNOT (no
 * room for the greater footprint) or SIM_NEED_RESOURCES. */
int  simMayGreater2(const Sim *s, int owner, int thing);
int  simOrderGreater2(Sim *s, int owner, int thing);
/* War Wind II's research and extended training (sim.c, "research"). A research is a building's
 * job: bit 0-20 of Sim.discovered. simMayResearch2: 0, -1 (not offered there, known already, not
 * the player's), SIM_CANNOT (the building is busy), SIM_NEED_RESEARCH - bit (the one it builds
 * on), SIM_NEED_RESOURCES or SIM_NEED_INFLUENCE. simSkill2: a unit's own skill k (0-9), -1 none.
 * simExtendGains2: how many of a unit's skills an extended training would raise;
 * simOrderExtend2 sends it to the player's nearest town centre for one: 0, -1 or
 * SIM_NEED_RESOURCES. */
#define SIM_RESEARCH2 21
/* Bits 21-27 of a building's research word are not discoveries but the next spell level
 * (0x466d60): which of the player's two counters (Sim.magic2) and how far that building takes it.
 * simSpellResearch2: the level such a research would reach (2-6), 0 none. */
#define SIM_RESEARCH2_ALL 28
int  simSpellResearch2(const Sim *s, int owner, int bit);
int  simMayResearch2(const Sim *s, int owner, int thing, int bit);
int  simOrderResearch2(Sim *s, int owner, int thing, int bit);
int  simResearching2(const Sim *s, int thing);          /* the bit, or -1 */
int  simSkill2(const Sim *s, const Unit *u, int k);
int  simHeroSkill2(const Sim *s, const SimHero *h, int k);   /* a kept unit's skill k, as simSkill2 without what it holds */
int  simExtendGains2(const Sim *s, const Unit *u);
int  simOrderExtend2(Sim *s, int owner, int unit);
/* War Wind II's supplies and butanium (sim.c, "supplies and butanium"). Made and used are counted
 * from what stands and lives; simOrderButanium2 sends a Workbot to a butanium square next to which
 * it works (7 more butanium each time while it does): 0 or -1. */
enum { SIM_NEED_SUPPLIES = -3001, SIM_NEED_BUTANIUM = -3002 };
int  simSuppliesMade2(const Sim *s, int owner);
int  simSuppliesUsed2(const Sim *s, int owner);
int  simSuppliesLimit2(const Sim *s, int owner);
int  simButaniumMade2(const Sim *s, int owner);
int  simButaniumUsed2(const Sim *s, int owner);
int  simButaniumLimit2(const Sim *s, int owner);
int  simOrderButanium2(Sim *s, int owner, int unit, int sx, int sy);
int  simOrderHire2(Sim *s, int owner, int hirer, int target);   /* walks to a neutral unit and hires it: 0, -1, SIM_NEED_RESOURCES */
/* War Wind II's other bar commands (sim.c, "Repair, Take resources and Buy influence").
 * Hire: a unit that is nobody's and may join `owner` is hired where it stands: 0, SIM_CANNOT,
 * SIM_NEED_RESOURCES, SIM_NEED_SUPPLIES or SIM_NEED_BUTANIUM. simPlayerSide2: a player's side, 1-4, 0 none.
 * Repair: simRepairs2: is the unit offered it; simRepairAt2: what it would repair on the square,
 * a unit (*isUnit 1) or a building thing (0), -1 nothing; simOrderRepair2: 0 or -1. The work
 * uses JOB_REPAIR with repairB (a building) or takeT (a unit).
 * Take resources: for a unit inside a store, 0 or SIM_CANNOT. Buy influence: for a leader, 0,
 * SIM_CANNOT (not the leader, or influence full) or SIM_NEED_RESOURCES. */
int  simPlayerSide2(const Sim *s, int owner);
int  simHireDirectPrice2(const Sim *s, int owner);
int  simCanHireDirect2(const Sim *s, int owner, int target);
int  simHireDirect2(Sim *s, int owner, int target);
int  simHireDirectFor2(Sim *s, int owner, int target, int price);   /* the same at a given price (the computer's, 0x495b20: always 1500) */
int  simRepairs2(const Sim *s, int unit);
int  simRepairAt2(const Sim *s, int unit, int sx, int sy, int *isUnit);
int  simOrderRepair2(Sim *s, int owner, int unit, int sx, int sy);
int  simCanTake2(const Sim *s, int unit);
int  simOrderTake2(Sim *s, int owner, int unit);
int  simCanBuyInfluence2(const Sim *s, int unit);
int  simOrderInfluence2(Sim *s, int owner, int unit);
/* War Wind II: Fly, Land and Unload (WARWIND2.EXE 0x487e60 bits 7, 8 and 19; orders 0xab, 0xac and
 * 0x10). A type flies when its way of moving has the flying bit, the two drones aside. One that
 * only flies goes nowhere on the ground: asked to go or to attack it takes off first (0x434da0,
 * 0x42e0f0). One that also walks flies by order and stays up until it is told to land; with its
 * target in reach it comes down to fight, if it may land there, and goes closer if not
 * (0x42e0f0). What is in the air is hit only by the attacks of kinds 0-7: not by hand, flame,
 * freeze, laser or the lob of kind 12 (0x42e0f0). Land: on a square the type could stand on,
 * never the two satellites (0x409360).
 * Unload: the riders get out onto the squares round the vehicle, the one it faces first and on
 * clockwise, until one finds no square; a vehicle emptied is nobody's and on the ground
 * (0x49c510). Clicked next to the vehicle it turns that way first; farther off it goes there. */
int  simFlies2(const Sim *s, int type);
int  simGrounded2(const Sim *s, int unit);              /* one that only flies, on the ground: Move is not offered */
int  simCanFly2(const Sim *s, int unit);
int  simOrderFly2(Sim *s, int owner, int unit);
int  simCanLand2(const Sim *s, int unit);
int  simOrderLand2(Sim *s, int owner, int unit);
int  simCanUnload2(const Sim *s, int unit);
/* War Wind II: Burrow (docs/formats.md, "Burrow"). The Burrower (type 26) goes under where it
 * stands, travels under anything to the square, or the nearest one towards itself that it could
 * stand on, and comes up there with whoever is in it. Going under, under and coming up it takes
 * no orders and nothing reaches it. -1 when the order cannot be given. */
int  simCanBurrow2(const Sim *s, int unit);
/* War Wind II: Berserk, Explore (docs/formats.md, "Berserk, Explore, Waypoint and Unmorph").
 * Berserk: the Raging Spirit (type 30), once: for 250 steps nothing hurts it, it hits twice as
 * hard, a quarter faster and walks a speed number faster; then it dies. Explore: the unit
 * wanders off in direction 0-7 (0 up, then clockwise; simDir8 makes one of a difference in
 * squares) until its next order. -1 when the order cannot be given. */
int  simCanBerserk2(const Sim *s, int unit);
int  simOrderBerserk2(Sim *s, int owner, int unit);
int  simCanExplore2(const Sim *s, int unit);
int  simOrderExplore2(Sim *s, int owner, int unit, int dir);
/* The computer's way (WARWIND2.EXE 0x4460d0, 0x445b70): the instruction set directly, no
 * command asked for; a unit with a way to go walks it first, then wanders. -1: it cannot move. */
int  simRoam2(Sim *s, int unit, int dir);
int  simExploring2(const Sim *s, int unit);              /* 0 no, else 1 + its direction now */
int  simDir8(int dx, int dy);
int  simOrderBurrow2(Sim *s, int owner, int unit, int sx, int sy);
int  simBurrowed2(const Sim *s, int unit);               /* 0 no, 1 going under, 2 under, 3 coming up */
/* War Wind II: Pacify, Tame and Mount (docs/formats.md, "Tame, Pacify and Mount").
 * Pacify: a unit with Animal handling above 1 goes up to a being; one of the creature types
 * (below 12) stops what it does and is evasive from then on. Tame: with the skill above 2 and
 * fewer tamed than the skill less 2, an attack on a being that is nobody's; at every blow the
 * animal is the tamer's player's with (skill x 2 - 2) x 15 in a hundred, and the blow lands all
 * the same. Mount: a Cavalier (19) goes up to a Bonca (type 0), whoever's: the Bonca becomes the
 * mounted Cavalier (24) of the rider's player with the rider in it and the rider's things; Unload
 * (simOrderUnload2) puts the rider down again, the things on the ground, and the Bonca is its
 * old owner's. The orders give -1 when they cannot be given. */
int  simCanPacify2(const Sim *s, int unit);
int  simOrderPacify2(Sim *s, int owner, int unit, int target);
int  simCanTame2(const Sim *s, int unit);
int  simOrderTame2(Sim *s, int owner, int unit, int target);
int  simCanMount2(const Sim *s, int unit);
int  simOrderMount2(Sim *s, int owner, int unit, int target);
int  simOrderUnload2(Sim *s, int owner, int vehicle, int sx, int sy);
int  simTrainsInto2(const Sim *s, int type, int to);     /* what a unit of `type` becomes by the training `to`: to, to + 1, or 0 it cannot */
/* War Wind II: what the map lets nobody make (World.forbid2; WARWIND2.EXE 0x419160, 0x4191c0).
 * A forbidden unit type is trained by nobody, the computer's players included (0x426bb0,
 * 0x426c70). A forbidden building type is not in the person's list of things to build
 * (0x490fc0), a building of theirs is not made into it, nor one of a forbidden type into
 * anything (0x466460), and a research for a forbidden unit type is not offered to them; the
 * computer's own building does not ask. */
int  simForbidden2(const Sim *s, int unitType);
int  simBuildingForbidden2(const Sim *s, int type);
int  simMayTrain2(const Sim *s, int owner, int to);      /* 0, SIM_NEED_BUILDING, or SIM_FORBIDDEN (not researched yet) */
long simResearchPrice(int race, int role);   /* resources; it also costs RESEARCH_INFLUENCE */
#define RESEARCH_INFLUENCE 2500
#define INFLUENCE_MAX 5000
enum { SIM_NEED_INFLUENCE = -600, SIM_NOTHING_TO_RESEARCH = -601 };
int  simOrderResearch(Sim *s, int owner, int u);
/* Orders: the selected units of `owner` go into the owner's finished building covering square
 * (sx, sy) (seen: a click on a building sends units in). 1 if there is such a building. */
int  simOrderEnter(Sim *s, int owner, int sx, int sy);
int  simRank(int type);                          /* 1-10 for the race units 12-51, else 0 */
int  simStanding2(const Sim *s, int thing);      /* War Wind II: a building up and standing, not a site going up */
int  simFinished(const Sim *s, int thing);       /* a finished race building (not a site going up) */
int  simWorkGroup(const Sim *s, const Unit *u);   /* its group for work: the Primemaker's is a worker's (WW.EXE 0x44ce00) */
/* The leader's Battle Cry (War Wind; the game's help, RES.000 1522 and 1530; not read in WW.EXE):
 * it takes the clan's Influence at its full 5000 and all of it; for 30 seconds every unit of the
 * player's but the leader and the vehicles has 10 life healed at once, +2 damage, a quicker rate
 * of fire (three quarters of the wait: "+1 level", assumed), +1 speed, 10 less chance to hit and
 * casts no spells. 0 done, SIM_NEED_INFLUENCE, or -1. */
int  simBattleCry(Sim *s, int owner, int unit);
/* War Wind's Raise Influence (the leader's command 9; WW.EXE 0x44d57e offers it, order 0x6e does
 * it): 1000 resources for 1000 Influence, up to the full 5000. 0, SIM_CANNOT (not the leader, or
 * Influence full) or SIM_NEED_RESOURCES. */
#define INFLUENCE_PRICE 1000
int  simCanBuyInfluence(const Sim *s, int unit);
int  simOrderInfluence(Sim *s, int owner, int unit);
int  simBattleCryLeader(Sim *s, int owner, int unit);   /* the computer's when its leader fights: whatever its Influence (WW.EXE 0x494830) */
int  simCrying(const Sim *s, const Unit *u);   /* under its side's Battle Cry now */
int  simComplete(const Sim *s, int thing);   /* simFinished and no longer being built (War Wind 1's serve from the first stroke; this is the end of the work) */
int  simHasRole(const Sim *s, int owner, int role);
int  simCountRank(const Sim *s, int owner, int race, int rank);
/* Orders for one unit, leaving everyone's selection alone (for the computer players). */
void simUnitMove(Sim *s, int unit, int sx, int sy);
int  simUnitLaunch(Sim *s, int unit, int sx, int sy);   /* a drone on the ground off at the square: 0, or SIM_CANNOT */
/* The mission script (engine/script.h) of the game's mission number `mission`, read from WW.EXE
 * and set going: which sides it runs, unit flags, squads and triggers. 0 done, -1 none. */
int  simScriptStart(Sim *s, const char *exePath, int mission);
void simUnitAttack(Sim *s, int unit, int target);
int simFaint(const Sim *s, const Unit *u);      /* War Wind: a cloud that is off, drawn see-through */
int simIsCloud(const Sim *s, const Unit *u);         /* War Wind's Ruin Smoke or Retch Cloud */
/* Attacking buildings (WW.EXE: hit points 1000 Courthouse, 750 Inn, 400 Home, 550 the others):
 * the selected units, or one unit, attack building `thing` of another player. A building that
 * falls is gone: its squares open, recruits waiting in it leave, its owner loses 5 x its hit points
 * of influence and the attacker's clan gains 7 x. */
void simOrderAttackBuilding(Sim *s, int owner, int thing);
/* A building that falls is not gone in the game: it stays as a ruin of nobody's (owner 0, no hit
 * points), drawn damaged. Repair (WW.EXE): a worker beside the building adds 2 hit points a step
 * of work, paying the race's price per point (2, 1, 1, 2: the help), until it is whole or the
 * money runs out; a step lasts as long as building it from nothing at that rate would take
 * (assumed: the game builds with the same 2 points). Repairing a ruin takes it over, as the same
 * kind of building of the worker's race. 0, SIM_CANNOT (not a worker, nothing to repair). At half
 * its hit points or less a building looks damaged (frames 2 and 3). */
int  simOrderRepair(Sim *s, int owner, int worker, int thing);
/* Walls and roads (class 5 on the maps; WW.EXE): PIECE_ subtypes, prices by race from WW.EXE
 * (0x4b62a6, 10-byte records). Seen: the worker walks to the square clicked and lays a line from
 * it, one piece a square, the way it walked there, 10 pieces at most, paying for each. Solid walls
 * block; walls have 60 hit points (WW.EXE). Each piece's frame follows its neighbours (read off
 * the maps). 0 or SIM_CANNOT, SIM_NEED_RESOURCES. */
#define LAY_MAX 10
#define WALL_HP 60
int  simCanLay(const Sim *s, int kind, int sx, int sy, int worker);
/* Vehicles made by workers (WW.EXE's check, by race): kind 0 Truck, 1 Barge, 2 Cruiser. simVehicleCheck:
 * may this worker make one now? 0, SIM_NEED_BUILDER - 3 (an advanced worker only), SIM_NEED_BUILDING -
 * role, SIM_NEED_RESEARCH - role (a discovery missing), SIM_NEED_UNIT - 1 (Eaggra: two workers a
 * truck) or SIM_NEED_RESOURCES (checked last). simCanPlaceVehicle: a free square of land (Truck,
 * Cruiser) or water at the shore (Barge). simOrderVehicle pays at the order and sends the worker to
 * within two squares, where it works and the empty vehicle appears: 0 or a refusal. */
int  simVehicleCheck(const Sim *s, int worker, int kind);
/* War Wind's wrecks (WW.EXE 0x436568, 0x45a7f4, 0x42edd0, 0x43f964): a vehicle is laid down as a
 * wreck (UNIT_WRECK: on its square, nobody's, 0 hit points, not to be hurt, boarded or ordered)
 * when its maker gets there, which is when it is paid; the maker's work makes it whole, with
 * hardly any life, and then goes on as a repair. A vehicle that is lost is a wreck again, and
 * stays. A worker's Repair makes a wreck whole at its first stroke and mends a damaged vehicle of
 * its side or nobody's: 0 or SIM_CANNOT. */
int  simOrderRepairVehicle(Sim *s, int owner, int worker, int vehicle);
/* Bio-upgrades and treatment in a technical facility (WW.EXE 0x450ea4, 0x450f48): kind 0 Strength,
 * 1 Stealth, 2 Vision, 3 Speed, 4 Resilience. simUpgrades: the mask (bit per kind) a unit inside its
 * clan's finished technical facility may still have; not mercenaries (rank 4) nor heroes. A
 * Tha'Roon or Shama'Li one needs its discovery; Obblinox Resilience comes with the Garage and
 * Stealth with an Engineer; Eaggra Strength and Speed with the Plant. simOrderUpgrade pays at the
 * order and the unit stays inside while it is done: 0, SIM_NEED_RESOURCES or SIM_CANNOT.
 * simOrderTreat heals it inside, paying the race's price a point: 0, SIM_CANNOT (not hurt, a
 * mercenary, not inside) or SIM_NEED_RESOURCES. */
#define SIM_BIO_STRENGTH 1
#define SIM_BIO_STEALTH 2
#define SIM_BIO_VISION 4
#define SIM_BIO_RESILIENCE 8
#define SIM_BIO_SPEED 16
int  simUpgrades(const Sim *s, int unit);
int  simUpgradePrice(const Sim *s, int unit, int kind);
int  simOrderUpgrade(Sim *s, int owner, int unit, int kind);
int  simCanTreat(const Sim *s, int unit);
int  simOrderTreat(Sim *s, int owner, int unit);
int  simSight(const Sim *s, const Unit *u);       /* sight with Vision */
/* Stealth (help; WW.EXE 0x4293ec, 0x423830, 0x42aa9c): a unit's level 0-4 (its type's, +1 with the
 * Stealth upgrade, none for a while after it attacks). Each unit of a player finds stealthed units
 * up to its own level within its sight; leaders and units with Vision find every level, and so do
 * Clairvoyance and Seer. simSeenAs: the level at which player p sees unit u, 0 if p sees it as it
 * is (its own, or found): 1 not on p's minimap, 2 looks like one of p's own, 3 see-through and not
 * on the minimap, 4 not seen at all. */
int  simStealth(const Sim *s, const Unit *u);
int  simSeenAs(const Sim *s, int p, const Unit *u);
int  simCanPlaceVehicle(const Sim *s, int kind, int sx, int sy);
int  simOrderVehicle(Sim *s, int owner, int worker, int kind, int sx, int sy);
int  simOrderLay(Sim *s, int owner, int worker, int kind, int sx, int sy);
int  simPiecePrice(const Sim *s, int kind, int race);
int  simRuin(const Sim *s, int thing);
void simUnitAttackBuilding(Sim *s, int unit, int thing);
int  simHostileBuilding(const Sim *s, const Unit *u, int thing);
int  simUnitEnter(Sim *s, int unit, int sx, int sy);
int  simSpeedPerTick(const Sim *s, const Unit *u);   /* map pixels << 8 */
/* Does owner a spare owner b: the same, or b on a's alliance list (one way, as WW.EXE's target
 * test at 0x45d39c reads it). */
int  simAllied(const Sim *s, int a, int b);
void simBrawl(int on);                 /* ours, an option: computer sides and creatures pick fights with each other unbidden too (set as a game starts; off: the original's rule) */
int  simHostile(const Sim *s, const Unit *a, const Unit *b);   /* may a attack b? */
int  simPuffFrame(const Puff *p);      /* frame of the spark set to draw */

/* Spells 0-19 in the game's order (Clairvoyance ... Summoning; docs/formats.md). A mage learns
 * the spells its clan has researched (Shama'Li are born knowing three: Seer, Healing and the
 * Guru's Insight), advanced mages also those marked for them, if its full mana is enough. Masks:
 * a bit per spell. Learning costs LEARN_PRICE and takes LEARN_STEPS (measured on Vision Quest).
 * Casting walks into range, takes the mana and works at once. Only Clairvoyance, Seer, Mental
 * Blast, Fiery Bolt, Crumbling and Healing do anything yet: simSpellTarget gives -1 for the rest. */
#define LEARN_PRICE 150
#define LEARN_STEPS (20 * SIM_HZ)
#define MANA_EVERY  28                 /* steps for each point of mana back (WW.EXE) */
enum { SPELL_CLAIRVOYANCE, SPELL_MENTAL_BLAST, SPELL_FEAR, SPELL_MIND_SHIELD, SPELL_COMMAND_VOICE, SPELL_FIERY_BOLT, SPELL_CRUMBLING,
       SPELL_BLOOD_BOIL, SPELL_PHANTASM, SPELL_LAND_VISION, SPELL_GROUND_FRIEND, SPELL_TREE_GROWTH, SPELL_REGEN_TOUCH, SPELL_METEOR_STORM,
       SPELL_NATURES_VOICE, SPELL_SEER, SPELL_HEALING, SPELL_INSIGHT, SPELL_VISION_QUEST, SPELL_SUMMONING };
enum { SIM_CANNOT = -700, SIM_NEED_MANA = -701 };
enum { TARGET_FRIEND, TARGET_ENEMY, TARGET_GROUND, TARGET_ANY, TARGET_SELF };   /* ANY: a unit of anyone; SELF: cast at once on the caster's square */
uint32_t simLearnable(const Sim *s, int u);
uint32_t simKnownSpells(const Sim *s, int u);
int  simSpellTarget(int spell);        /* TARGET_..., or -1: not in the engine yet */
void simLearnFree(Sim *s, int u);      /* the original's computer player: its caster knows all it could learn */
int  simOrderLearn(Sim *s, int owner, int u, int spell);   /* 0, SIM_NEED_RESOURCES or SIM_CANNOT */
/* target: a unit, or -1 and the square (sx, sy). 0, SIM_NEED_MANA or SIM_CANNOT. */
int  simOrderCast(Sim *s, int owner, int u, int spell, int target, int sx, int sy);
#endif
