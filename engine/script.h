/* War Wind 1 mission scripts: what WW.EXE's mission setup does for each map (docs/formats.md,
 * "Computer sides in a mission"), read out of the user's WW.EXE as the map loads. The setup is
 * code, not a table, so ww1ScriptRead steps through that mission's part of it, keeping track of
 * constant register and stack values, and notes each call it makes: a computer side set up, a
 * group gathered, an argument node made, a trigger made, a squad made, a unit flag set or cleared.
 * Nothing of the game is kept in the engine: only the routine's address. */
#ifndef RTSIGH_SCRIPT_H
#define RTSIGH_SCRIPT_H
#include <stdint.h>

#define SCRIPT_SIDES  16
#define SCRIPT_GROUPS 512
#define SCRIPT_NODES  2048
#define SCRIPT_OPS    1024

enum { SV_UNKNOWN, SV_INT, SV_HUMAN, SV_GROUP, SV_POINT, SV_NODE, SV_LEADER, SV_LEADER_X, SV_LEADER_Y };   /* what a value is; the LEADER ones: v = the side, its leader's square at the start */
typedef struct { uint8_t t; int32_t v; } ScriptVal;                     /* v: the number, or an index */

typedef struct { int side, mode, flags; } ScriptSide;
typedef struct { int owner, cls, type, x0, y0, x1, y1, next; } ScriptGroup;   /* next: a group appended, -1 none */
typedef struct { ScriptVal val; int kind, next; } ScriptNode;           /* kind 0 number, 1 list, 2 order, 4 point */
typedef struct { int16_t x, y; } ScriptPoint;

enum { SOP_TRIGGER, SOP_SQUAD, SOP_FLAG };
typedef struct {
	int op;
	int a, b, c, d, e, f;   /* TRIGGER: condition, action, argument node, group, once, wait; SQUAD: group;
	                           FLAG: group, bit, 1 set / 2 clear (-1: no group) */
} ScriptOp;

typedef struct {
	int mission;            /* the game's mission number */
	int nSide, nGroup, nNode, nPoint, nOp;
	ScriptSide side[SCRIPT_SIDES];
	ScriptGroup group[SCRIPT_GROUPS];
	ScriptNode node[SCRIPT_NODES];
	ScriptPoint point[SCRIPT_NODES];
	ScriptOp op[SCRIPT_OPS];
} MissionScript;

/* The script of the game's mission number `mission` (a campaign slot + 1). 0 on success, -1 when
 * WW.EXE can't be read or has no script for it. */
int ww1ScriptRead(const char *exePath, int mission, MissionScript *out);

#endif
