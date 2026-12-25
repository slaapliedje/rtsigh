/* Orders as commands (ours). Every change a player makes to a game goes through an Order: which
 * player, what, the units that were selected, and the step it takes effect at. The same orders
 * at the same steps make the same game on every machine (network play) and in a replay; the sim
 * has no other way in from a player.
 *
 * An order is applied before the step its tick names (the order is given while the game shows
 * that tick; aiStep and simStep come after). The units are those selected when it was given:
 * while it is applied they are the selected ones, whatever the machine that applies it has
 * selected itself, and that selection is put back afterwards.
 *
 * Several orders are chains, as the interface has them: a right click on the ground tries, in
 * turn, the group move (with CTRL), getting into a vehicle, the Workbots to butanium, attacking
 * another's building, picking up a thing, mining, repairing a ruin, carrying on with a site,
 * going into a building and, failing all, walking there. They are decided here, at the step, on
 * the state every machine shares; only what the giver alone knows (what it has explored) is
 * decided when the order is given and carried in it. */
#ifndef ORDER_H
#define ORDER_H
#include <stdint.h>
#include "sim.h"

#define ORDER_UNITS 255                /* the selection an order carries; more are left out */
#define ORDER_ARGS 8

enum {                                 /* Order.op */
	ORD_NONE,
	/* the selected units */
	ORD_MOVE,                          /* a0 a1: the square */
	ORD_ATTACK,                        /* a0: the unit */
	ORD_ATTACK_CLOSE,                  /* a0: the unit, hand to hand */
	ORD_ATTACK_BUILDING,               /* a0: the thing */
	ORD_STOP,
	ORD_WAY,                           /* a0: points (1-4), a1-a4: x | y << 16, a5: a patrol */
	ORD_FORMATION,                     /* a0 a1: the square, a2: the anchor unit or -1 */
	ORD_GROUND,                        /* the right click's chain; a0 a1: the square, a2: GROUND_ flags, a3: a vehicle or -1, a4 a5: the source to mine */
	ORD_WORK,                          /* Harvest's click: a0 a1: the square, a2: GROUND_ flags (TWO, SOURCE), a4 a5: the source */
	ORD_REPAIR_AT,                     /* a0 a1: the square, a2: ruins only */
	ORD_STANCE2,                       /* a0: the stance */
	ORD_EACH,                          /* a0: EACH_ what, for every selected unit; a1 a2: a square or a unit */
	ORD_HIRE_TAKE2,                    /* a0: 0 Hire, 1 Take, for every selected unit (one answer for all) */
	/* one unit, or one thing */
	ORD_UNIT,                          /* a0: UNIT_ what, a1: the unit, a2-a7: what it needs */
	ORD_SETOFF2,                       /* a0 a1: a square: the Remote Mine there goes off, else the control bridge there moves */
	ORD_RECRUIT_PLAN,                  /* a0: the Inns' package */
	ORD_CHEAT,                         /* a0: CHEAT_ */
	ORD_TEST,                          /* the bots' shortcuts: a0: TEST_, a1: the value, on the first selected unit */
	ORD_HIT,                           /* the hit chances: a0-a2: nine bytes, player 0 first (the difficulty setting) */
	ORD_HANDOVER,                      /* network play, the host's only (player 0): a0, a person's player, is the computer's from now (its machine left) */
	ORD_KINDS
};

enum { GROUND_CTRL = 1, GROUND_TWO = 2, GROUND_EXPLORED = 4, GROUND_SOURCE = 8 };

enum {                                 /* ORD_EACH: what every selected unit does */
	EACH_UNLOAD, EACH_DROP, EACH_STEAL, EACH_RETURN,             /* War Wind */
	EACH_BERSERK2, EACH_UNMORPH2, EACH_FLY2, EACH_LAND2,         /* War Wind II, at once */
	EACH_UNLOAD2, EACH_REPAIR2, EACH_BURROW2, EACH_EXPLORE2,     /* at the square a1 a2 (Explore: in its direction from each) */
	EACH_TAME2, EACH_PACIFY2,                                    /* the unit a1 */
	EACH_STORE2,                                                 /* War Wind II's Store: Return */
	EACH_KINDS
};

enum {                                 /* ORD_UNIT: what unit a1 does (a2... its arguments) */
	UNIT_TREAT, UNIT_UPGRADE,          /* a2: the upgrade */
	UNIT_LEARN, UNIT_CAST,             /* a2: the spell; CAST a3: the target unit or -1, a4 a5: the square */
	UNIT_RESEARCH, UNIT_TRAIN,         /* TRAIN a2: the kind (War Wind II: the unit a1 takes training a2) */
	UNIT_HIRE, UNIT_SENDAWAY,
	UNIT_INFLUENCE2, UNIT_NOTE2,
	UNIT_USE2,                         /* a2: the slot, a3 a4: the square or -1 */
	UNIT_CAST2,                        /* a2: the spell, a3 a4: the square or -1 */
	UNIT_MAKE2,                        /* a2: the type, a3 a4: the square or -1 */
	UNIT_LAY2,                         /* a2: what, a3 a4: the square */
	UNIT_LAYLINE2,                     /* a2: what, a3 a4 to a5 a6 */
	UNIT_RESEARCH2,                    /* a1: the building (thing), a2: the discovery */
	UNIT_GREATER2,                     /* a1: the building (thing) */
	UNIT_EXTEND2,
	UNIT_MOUNT2, UNIT_HIRE2,           /* a2: the Bonca, the one to hire */
	UNIT_BUY2,                         /* a1: the trader, a2: the kind */
	UNIT_BUILD, UNIT_LAY, UNIT_VEHICLE,   /* a1: the builder, a2: the type, piece or vehicle, a3 a4: the square */
	UNIT_BATTLECRY,                    /* a1: the leader */
	UNIT_INFLUENCE,                    /* a1: the leader */
	UNIT_KINDS
};

enum { CHEAT_RESOURCES, CHEAT_INFLUENCE, CHEAT_QUICK, CHEAT_INN };   /* golden boy, the influence one, building at once, the Inns fill fast */
enum { TEST_RES, TEST_INF, TEST_QUICK, TEST_INN, TEST_DISC, TEST_BUT, TEST_UNIT, TEST_MAGIC, TEST_HP, TEST_HARM, TEST_GIVE, TEST_HURT };

typedef struct {
	uint32_t tick;                     /* applied before the step that leaves the game at tick + 1 */
	uint8_t player, op;
	uint8_t report;                    /* the giver's interface: how to tell its player the answer (main.c's REP_) */
	uint8_t pad;
	int32_t a[ORDER_ARGS];
	uint16_t n;                        /* the selected units */
	uint16_t unit[ORDER_UNITS];
} Order;

typedef struct { int r, allowed, had, any; } OrderOut;   /* the answer; the group move's two numbers; whether any unit took it */

/* Applies o to s. mine: o was given at this machine, whose player selects with the same flags
 * (when its selection is still o's units, the selection as the order leaves it is kept, as
 * when an order is applied at once; otherwise only the units the order took out of it leave
 * it). Returns out->r. */
int orderApply(Sim *s, const Order *o, int mine, OrderOut *out);

/* The bytes of an order on the wire and in a replay: the fixed part and its units (little-endian). */
#define ORDER_WIRE_MAX (16 + 4 * ORDER_ARGS + 2 * ORDER_UNITS)
int orderPack(const Order *o, uint8_t *b);              /* returns the length */
int orderUnpack(Order *o, const uint8_t *b, int len);   /* returns the length used, or -1 */

/* A sum of the game's state for the checks that two machines, or a replay, are still the same game. */
uint32_t orderSum(const Sim *s);
#endif
