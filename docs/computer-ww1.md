# War Wind (1996, WW.EXE) computer player: how it decides

Read from WW.EXE's code and tables, 2026-12-21, in one pass (register arguments taken from a
disassembly). Each claim carries the routine's address and a tag: **[read]** = seen directly in the
code or data, **[inferred]** = deduced from how a value is used. Addresses are virtual addresses in
WW.EXE. **Only four claims were read a second time** (the builder leaving at half hit points, people
only as targets, the Stance bit tests, the Production table): take the rest as a first reading, to
be checked as each part goes into the engine. The engine's computer player for War Wind
(engine/ai.c) is still our own design; engine/ai1.c follows this document as far as it has got
(sections 4 and 5: building, hiring, gathering; 7 and 8: the leader's home, what it knows, scouting,
the war rule and the march; 6: training, research, bio-upgrades), tried with RTSIGH_AI1=1. Where the engine departs from the reading it
says so in ai1.c (the scouting point is taken from the party, not the side's leader).

Where ai1.c is ours and not the reading (each marked "ours" in the code): a need for a building
stays raised until it is ordered (read at 0x479248 a second time: one need bit a step, first match;
what clears a bit is not read); a wanted building that lacks another building asks for that one;
a training is ordered only when the building has room and the unit can walk to its door (in our
engine the price is paid at the order); a wanted advanced fighter that cannot be made asks for the
basic kind and for research; a builder that leaves at half walks out of the building; a hired
worker is left alone until it has walked out of the Inn; a unit done with its upgrades steps three
squares off, and asks again two minutes later.

Summary of the design: the computer player is **hard-coded logic plus a few static tables in the
executable**. Nothing is scripted per scenario. A scenario contributes only two bytes per player
(Production, Stance); a campaign level contributes four hard-coded arguments per side.
There are three layers:

1. a per-player handler run **every game step** (strategy: war switch, attack/scout dispatch, one
   production action, per-unit order assignment);
2. a per-unit "AI order" (a dword in the unit record) executed from the unit's own update;
3. the ordinary unit auto-target scan, which is also the AI's only source of knowledge about enemies.

Conventions used below: player numbers are 1-based; `S(p)` = AI state of player p =
`0x580a80 + p*0x7628`; `B(p)` = player record = `0x5440f8 + (p-1)*0x101`; unit record `U` =
`0x4ea7a0 + index*0x78`; positions are packed as `y*0xc0 + x`.

---------------------------------------------------------------------------------------------------

## 1. Entry point and top-level order

- **Game step.** `FUN_0041bb84` is the main tick; it re-arms itself with `now + 0x3e` ms (0x41be11), so a
  step is 62 ms (about 16 steps a second). After the world update `FUN_0041a4c0` it runs, if the byte
  `DAT_004b2663` is non-zero (set to 1 by `FUN_00421fe8`), a loop over the 13 AI state slots
  (0x41bcb1 / 0x41bcef: `ebx` from 0 to 0x60008 step 0x7628) calling `FUN_004578a0(S.player)`. [read]
  In network mode (`DAT_004b66ec == 1`) the loop only runs when `DAT_004b26ca == 0`. [read; what
  0x4b26ca means was not determined]
- **Dispatch.** `FUN_004578a0(player)`: if `player <= 13`, calls
  `handler[ S(player)+0 ]` from the table at `0x4b66c4` with `eax = player`. [read] Table contents [read]:

  | kind | handler | what it runs |
  |---|---|---|
  | 0 | 0x4774f4 | nothing (returns 0) |
  | 1 | 0x477e7c | "creature side" handler (walks all objects of the owner; see section 8) |
  | 2 | 0x4775c0 | `FUN_00492c50`, `FUN_004916e0` (empty), `FUN_00499c70`: no attack dispatch, **no production** |
  | 3,4,5,6,7 | 0x4774f8 (same code) | `FUN_00492c50`, `FUN_00493480`, `FUN_004916e0` (empty), `FUN_004793ac`, `FUN_00499c70` |

  So **there is no timer**: the full handler runs every step for every computer player, in this order:
  1. `FUN_00492c50` war switch,
  2. `FUN_00493480` send attackers / scouts,
  3. `FUN_004793ac` production: choose one action and execute it,
  4. `FUN_00499c70` walk the player's units and hand out per-unit orders.
- **Per-unit layer.** The unit update (`FUN_004391e8` at 0x439e07, vehicles `FUN_0043e858` at 0x43f184)
  calls `FUN_004995ac(unit)` whenever the unit's AI order (`U+0x61`, vehicles `+0x20`) is non-zero;
  `FUN_004995ac` dispatches on the order through the jump table at 0x4994fc (list in section 2). [read]
- **Who gets a handler.** `FUN_00457920(eax=player, edx=kind, bl=stance, cl=flag)` initialises the state
  [read]:
  - scenario (skirmish/network) games: `FUN_0041f4e8` at 0x41f58a..0x41f5b1, for each slot whose lobby
    type byte (`0x61a150 + slot*?`) is 1: `kind = {4,6,5,7}[Production]` (the 4 bytes at `0x415958`),
    `bl = Stance`, `cl = 1`. [read] Slots of type 8 or 0x10 become humans (flag 4), anything else
    "neither" (flag 0x10).
  - campaign: one hard-coded call per side per level inside the level set-up code at 0x4606xx..0x4681xx
    (about 200 call sites). Kinds used there: 0 (96 calls), 2 (50), 1 (41, always player 0 = creatures),
    4 (9), 3 (7), 5 and 6 (1 each); stance byte values 1 (almost always), 0x11, 0x10, 0. [read, by a
    mechanical scan of the call sites; individual levels were not tabulated]
  - `FUN_00457920` also sets the player's flag byte `B+0x9c` to "computer" (|8, &~4) for players 1..8, 9
    and 11 [read], and for players 9 and 11 without a leader creates a leader unit of the player's race
    (types 12, 22, 32, 42) [read].

## 2. Per-player AI state

`S(p) = 0x580a80 + p*0x7628` (13 slots, p = 0..12). All offsets [read] unless noted.

| offset | address (p=0) | type | meaning |
|---|---|---|---|
| +0 | 0x580a80 | i32 | handler kind (table above). Written by `FUN_00457920` from `FUN_0047846c` |
| +4 | 0x580a84 | i32 | player number; 0xff when the slot is cleared (`FUN_004578bc`) |
| +8 | 0x580a88 | u8 | **Stance** byte as given (scenario "StanceN" or campaign constant) |
| +9 | 0x580a89 | u16[96][96] | half-resolution map (2x2 squares per cell): time stamp of last visit (`DAT_00556890`) |
| +0x4809 | 0x585289 | u8[96][96] | per cell: bit mask of players 1..8 seen there |
| +0x6c09 | 0x587689 | u32[96][3] | explored bitmap (1 bit per cell) |
| +0x7089 | 0x587b09 | u8 | mode: 0 = peace, 1 = war (set by `FUN_00492c50`); production runs only while < 2 (`FUN_00479380`); value 2 is tested in `FUN_0047917c` but never written by code I found |
| +0x708a | 0x587b0a | u32 | **needs1**: production need flags (bit list below) |
| +0x708e | 0x587b0e | u32 | **needs2**: research need flags |
| +0x7093 | 0x587b13 | i32[13] | **table A**: last seen position of the *leader* of player i (-1 = unknown) |
| +0x70c7 | 0x587b47 | i32 | used by `FUN_00492c50` region (0x492dd4/0x492df9); not analysed |
| +0x70cb | 0x587b4b | 39 x 11 bytes | per production action: +0 u8 "feasible now", +1 i32 weight, +5 i32 accumulator, +9 u16 unit assigned to the action |
| +0x7278 | 0x587cf8 | 6 x 0x51 bytes | per building role: +0 u16 assigned builder, +2 i32, +6 i32 (both initialised 0xc0), +0xa u8 (0x80), +0xb 35 words of site-search memory |
| +0x745e | 0x587ede | n x 0x14 bytes | "base rectangles": x0,y0,x1,y1 (u16 each, building site grown by 20 squares each way and clamped), +8 u16 builder |
| +0x75ee | 0x58806e | u8 | number of base rectangles |
| +0x75ef | 0x58806f | u8 | the `cl` argument of `FUN_00457920`: 1 for every scenario computer player, 0/1 per campaign level. Gates the whole attack/scout step `FUN_00493480` |
| +0x75f0 | 0x588070 | i32 | number of bio-upgrade orders outstanding/issued (`FUN_00499838`) |
| +0x75f4 | 0x588074 | i32[13] | **table B**: position of a seen *building* of player i (-1 = unknown) |

needs1 bits [read from `FUN_00479248`, `FUN_00490b44`, `FUN_0048eee4`, `FUN_0048e758`, table 0x4b7acc]:
0x1 build role 2; 0x2 build role 0; 0x4 build role 3; 0x8 build role 4; 0x10 build role 5;
0x40000000 build role 1; 0x40 hire worker; 0x20 hire mercenary; 0x80 make advanced worker;
0x400 / 0x800 fighter groups 5 / 6; 0x100 / 0x200 groups 7 / 8; 0x1000 / 0x2000 groups 9 / 10;
0x10000 action 37; 0x8000 action 38; 0x20000, 0x40000, 0x80000 vehicles 0, 1, 2;
0x20000000 dismiss mercenaries waiting in the inn.

Per-unit AI order (`U+0x61`, argument `U+0x65`) -> handler, from the jump table at 0x4994fc [read]:
3 `FUN_00494ee8`, 4 `FUN_004951b8`, 5 `FUN_004959a8`, 6 `FUN_0049606c`, 7 `FUN_00496360`,
8 `FUN_00496a5c`, 9 `FUN_00496b28`, 0xb `FUN_00496ba0`, 0xe `FUN_00496dd4`, 0xf `FUN_00497094`,
0x10 `FUN_00497334`, 0x11 `FUN_004974cc`, 0x12 `FUN_00497c38`, 0x13 `FUN_00497df4`,
0x14 `FUN_004982cc`, 0x15 `FUN_00498664`, 0x18 `FUN_00498d5c`, 0x28 `FUN_00499038`,
0x29 `FUN_00498a00`, 0x2a `FUN_00498fc0`, 0x2b `FUN_00494e20`, 0x2c `FUN_004966dc`.
All other values (1, 2, 0xa, 0xc, 0xd, 0x16, 0x17, 0x19..0x27): nothing is run. Order 0: the unit runs
the normal auto-target step `FUN_004771f4` and, every 4th step (`(unit number & 3) == (tick & 3)`),
`FUN_004306d0`. A unit that is not on the map (object flag 0x80 clear) gets its order reset to 0
(0x4995e4). [read]

## 3. Stance and Production

Where the scenario values live [read, `FUN_00486e24`]: the scenario header is read into a block at
0x612764; each player has a 0x2a-byte record starting at `0x6127a4 + 0x2a*(n-1)`:
+0 name (0x21 bytes), +0x21 Type, +0x22 Race, +0x23 Alliances, +0x24 Resources (u16),
+0x26 Influences (u16), **+0x28 Production** (`0x6127cc + 0x2a*(n-1)`),
**+0x29 Stance** (`0x6127cd + 0x2a*(n-1)`). The section name for the last two is the string at
0x4b1dbc. (The addresses 0x6128c1.. / 0x6128eb.. are the Type bytes of players 7 and 8, etc., not AI
settings.)

Both bytes are read in exactly one place: `FUN_0041f4e8` at 0x41f592 / 0x41f598 [read; no other
reference to these addresses exists in the disassembly].

**Production** (0..3) selects the handler kind through the 4-byte table at 0x415958 = `04 06 05 07`
[read]: 0 -> kind 4, 1 -> kind 6, 2 -> kind 5, 3 -> kind 7. A value above 3 indexes past the table
(reads the following code bytes) [read]. All of kinds 3..7 run the same handler; the only difference is
the **weight row** copied by `FUN_0047846c` into the 39 per-action records from the table at
`0x4b7d3c + kind*0x9c` (39 i32 each) [read]:

| kind | non-zero weights (action: weight) |
|---|---|
| 0,1,2,3 | none |
| 4 (Production 0) | 6:10, 7:10, 11:50, 12:10, 13:50, 14:10, 15:50, 16:10, 17:50, 37:50 |
| 5 (Production 2) | 12:100, 13:100 |
| 6 (Production 1) | 14:100, 15:100, 37:100 |
| 7 (Production 3) | 16:100, 17:100 |

Actions: 6 hire worker, 7 hire mercenary, 11 advanced worker, 12/13 fighter groups 5/6,
14/15 groups 7/8, 16/17 groups 9/10 (first of each pair is the basic form, second the advanced form),
37 = category 2 index 13 (unit group 13, "summoned"). So Production 0 is a mixed army with the advanced
forms weighted 5:1 over basic ones; 1, 2 and 3 each concentrate on one fighter line. How the weights
enter the choice is in section 6.

**Stance** is stored unchanged in `S+8` and is used as a **bit field**; only two bits are ever tested,
in three places [read]:
- `FUN_00457920` 0x457c2b / 0x457c71 (only when `DAT_004b66ec == 1`, for every unit the player already has),
- `FUN_0042b47c` 0x42b880 / 0x42b8e5 and `FUN_0042caa4` 0x42ce40 / 0x42ceb1 (when a unit is created or
  changes type).

  In all three: **bit 0x01 set -> clear unit flag 0x100; bit 0x01 clear -> set unit flag 0x100**
  (flag dword at `U+0x23`; 0x100 is bit 0x01 of the byte `U+0x24`). **Bit 0x10 set -> set unit flag
  0x400** (bit 0x04 of `U+0x24`), else clear it; in `FUN_0042b47c` this is skipped (flag cleared) for
  workers and advanced workers (groups 2, 3), in `FUN_0042caa4` when its `di` argument is 2.
- Consequence for scenario values 0..3: **only odd/even matters**. Stance 1 and 3 behave identically,
  as do 0 and 2. With an even Stance every unit carries flag 0x100, and `FUN_004771f4` (0x477261)
  skips the whole "look for a target and attack it" block for such a unit: the units never open fire
  on their own. [read] With an odd Stance they auto-engage. Bit 0x10 is not reachable from scenario
  values 0..3; campaign levels use 1, 0x11, 0x10 and 0.
- The names Passive/Defensive/Active/Aggressive do not exist in the executable; nothing in the code
  distinguishes four levels. [read: only the two bit tests exist]
- The Stance does **not** gate the strategic layer: the war switch, attack dispatch and scouting
  (`FUN_00492c50`, `FUN_00493480`) never read `S+8`. [read]

## 4. Building

Roles are numbered 0..5 (building type = race*6 + role; table at 0x4b5e4c, 0x18 bytes each: +1 u16 hit
points 1000/750/400/550/550/550, +7 height, +8 width, +0xe u16 cost). The AI code indexes this table
by **role only**, i.e. it uses the race-0 rows for footprint and (in `FUN_00478ed0`) for cost; the
footprints are the same for every race (w 4,5,3,3,3,3; h 4,4,3,4,4,4), the costs are not. [read]
The executable has no names for the roles; role 2 is the one whose count limits population (below).

### 4.1 Which building it wants: `FUN_00479248` [read, from disassembly 0x479248..0x479374]

Run every step (while mode < 2). Exactly one flag is set per step, first match wins:

1. no role-0 building -> needs1 |= 0x2;
2. no role-1 building -> needs1 |= 0x40000000;
3. `FUN_00479118` true -> needs1 |= 0x1 (role 2). True when there is no role-2 building, or
   `(count_role2 - 1) * K[race] < unit count` (u16 at `B+0x98`); K = 4, 3, 4, 5 for races 0..3
   (u16 table at 0x4b47e4);
4. no role-4 building -> needs1 |= 0x8;
5. no role-3 building -> needs1 |= 0x4;
6. no role-5 building -> needs1 |= 0x10;
7. otherwise `FUN_0047917c` true -> needs1 |= 0x40000000 (a further role-1 building). True when
   mode != 2, `count(role 1) < 2 * number of base rectangles` (`S+0x75ee`), and
   `resources - money already committed (FUN_00479040) >= 2 * cost of building type 0` (3000; the call
   passes index 0, not 1).

Then `FUN_00490b44` (other needs, section 5/6) and `FUN_00490554` (choice) run.
Flags are sticky: a bit is cleared when its action is chosen (`FUN_0048eee4`), when `FUN_0047a32c` finds
the thing is no longer needed, or by `FUN_004721c4` when a builder finishes. [read]

Order among buildings in the chooser `FUN_0048eee4`: role 0, 1, 2, 4, 3, 5. A role is tried only if its
bit is set and no unit is currently assigned to that action. If it is not feasible now, the reasons
returned by `FUN_0044aacc` are turned into further need bits by `FUN_0048e538` (e.g. "no role-0" ->
needs1 |= 2, "needs an advanced worker" unit missing -> needs1 |= 0x80, missing research -> needs2). [read]

### 4.2 Feasibility of "build role r": `FUN_0047a32c` (actions 0..5) [read]

a. a builder exists (`FUN_0047a0bc`);
b. `FUN_0044aacc(player, role, builder's unit type) == 0`. Its result bits: 1 cannot afford
   (resources < cost of type race*6+role); 2 no role-0 building; 4 no role-1; 0x40 no role-5;
   0x80 / 0x100 / 0x2000 a required unit type is missing; 0x800000 research bit 1 missing;
   0x8000 builder must be a worker or advanced worker; 0x10000 builder must be an advanced worker;
   -1 = building forbidden on this campaign level (hard-coded per campaign race and level index at the
   top of the function; skipped when `DAT_004b66ec == 1`). If the result is exactly 0x10000 the first
   free advanced worker is substituted and the test repeated. Per-race rules:
   - race 0: roles 3 and 5 need an advanced worker as builder, an existing advanced worker, and role 0;
     role 4 needs role 1;
   - race 1: role 3 needs roles 0 and 1; role 4 needs role 1; role 5 needs an advanced worker, role 0
     and research bit 1;
   - race 2: roles 3 and 5 need an advanced worker (role 5 also role 0);
   - race 3: role 3 needs a worker unit to exist and a unit of group 9 or 10 (types 0x32/0x33); role 4
     needs roles 5, 1 and 0.
c. a site is found (`FUN_00479a0c`);
d. `FUN_00478d70` does not return -1 ("not needed": for role 2 when
   `unit count <= (count2-1)*K`, for other roles when one already exists).

Any failure resets the role's record (builder 0, x = y = 0xc0, flag 0x80).

### 4.3 The builder: `FUN_0047a0bc`, `FUN_0047951c` [read]

Keep the recorded builder if it is still free. Otherwise take the first free **advanced worker** (list
`B`-relative 0x5441b5), else the first free **worker** (0x5441b1) that is on the map. "Free"
(`FUN_0047951c`): on the map; not in states 0x19..0x1c; state != 0x6d; unit flag 0x2000000 clear;
AI order is 0, 7 or 0x28 (i.e. idle or gathering); not assigned to any of the 39 actions.

### 4.4 The site: `FUN_00479a0c(builder, role)` and `FUN_004796e8` [read]

- If the builder is already the unit assigned to this action and a site is recorded, that site is
  returned unchecked.
- Otherwise the search is centred **on the builder's current position** (not on the base or leader).
  Rings r = 0..20 (constant at 0x47a023): the square ring from (x-r, y-r) to (x+r, y+r), clamped to
  the map; for each cx along the top and bottom edges (top first, then bottom), then for each cy along
  the left and right edges. The candidate's top-left is (cx - w/2, cy - h/2).
- `FUN_004796e8` tests the rectangle x..x+w-1 by **y-2..y+h+1** (two rows of margin above and below,
  none at the sides). Result 0 = free: taken at once. 0x80 = impossible. Other values = usable after
  clearing: remembered as fallback (a later one replaces an earlier one) and used only if no free site
  exists in all 21 rings.
  Per square: off map -> 0x80; terrain class (high byte of the map word & 0xf8) 0x00/0x08 or
  0x30/0x38 -> "must be cleared" (|= 8); a unit other than the builder -> 0x80; otherwise the square
  must pass `FUN_00425568(builder, square)`; a building -> 0x80 unless it has 0 hit points, the same
  type byte as the role, the same position, and nobody working on it; terrain class 0xe8 -> 0x80.
- There is no check of distance to resources, to the enemy, or to other buildings beyond the 2-row
  margin. [read: nothing else is tested]

### 4.5 Issuing the order: `FUN_00474cb4` cases 0..5 [read]

Roles 1..5 additionally require a role-0 building to exist. The builder gets unit flag 0x800000 and the
ordinary command **0xb + role** is sent through `FUN_0048a684` with the packed position of the site
centre; the unit is recorded in the action record. The command handler (0x48d07f..0x48d0be) gives a
computer-owned unit AI order 0x12.
Role 0 only: unless the centre lies inside an existing base rectangle (`FUN_00491168`), a new **base
rectangle** {cx-20, cy-20, cx+w+20, cy+h+20, builder} is appended (`S+0x745e`, count `S+0x75ee`; no
bound check).

### 4.6 While building: orders 0x12 and 0x11 [read]

- Order 0x12 (`FUN_00497c38`): if the unit went idle, order becomes 0x11. If it is in a build state
  (0xb..0x10) and its target building has **more than half its maximum hit points**
  (`FUN_0044c208 == 0`, 0x497cc2), the unit is stopped, its order and action record are cleared and
  `FUN_004721c4` runs. **So a computer builder walks away as soon as the building passes half hit
  points.** (`FUN_0044c208`: 4 if hp == 0, 0 if hp > max/2, else 2.)
- Order 0x11 (`FUN_004974cc`, acts only when idle): if the worker carries something (`U+0x16` and
  `U+0x18` both non-zero) it first walks to the nearest own role-0 building; otherwise it re-tests its
  recorded site: impossible -> cancel everything; needs clearing -> sends command 7 (terrain class
  0x00/0x08) or 8 (class 0x30/0x38) on the first such square and stays in order 0x11; clear -> resends
  the build command (order 0x12).
- Construction step `FUN_0042ea08`: the role count `B+0x3c+role` is incremented at the **first** work
  step (when hit points are 0), not on completion (0x42ebd7); each step adds 2 hit points (0x42ec03).
  If a builder does reach full hit points, a computer owner gets `FUN_004721c4` (clears the action
  records holding the unit and their need bits, moves the unit 3 squares in a random direction, order
  0x2b); a human owner just gets order 0.

### 4.7 Rebuilding, resuming, repairing

- **Rebuild**: yes, as a consequence of 4.1: counts are decremented when a building is destroyed
  (0x44a891, 0x45b603) and `FUN_00479248` re-raises the flag on the next step. [read + inferred] The
  site is chosen afresh around whichever worker is picked; the old ruin is reused only if the search
  happens to land on exactly its position.
- **Resume an unfinished building**: no code found. Once the first work step has been done the count
  is non-zero, so nothing sends a builder back. [inferred from absence]
- **Repair**: no. Repair is unit state 0x31 (`FUN_0042edd0`); no function in the AI ranges
  (0x474000-0x47b000, 0x48e000-0x49a340) issues it; the only two sources (0x44f0b2, 0x46c4d9) are in
  interface code. Combined with 4.6, computer buildings normally stand at just over half hit points.
  [read for the absence of direct calls; command lists built with `FUN_0045e500` were not exhaustively
  checked]
- An idle computer worker does nothing on its own: `FUN_004306d0` in state 0 only turns the unit to a
  random facing with probability 25/1000 per call. [read]
- Dead code: `FUN_00476c40` (sends helpers to clear a site), `FUN_00491208` (adds base rectangles),
  0x492cb8 (a building scanning for enemies into a list at `S+0x70c7`) have no callers. [read]

## 5. Workers and economy

- **How many workers.** `FUN_00490b44` (every step) sets "hire a worker" (needs1 |= 0x40) when the
  number of *free* workers W2 (`FUN_004795f0`: on-map workers that are idle or gathering and not
  assigned to an action) is **below 2**, or when no building is currently wanted
  (`needs1 & 0x4000001f == 0`), or needs1 is exactly 0x20000000. Otherwise it sets "hire a mercenary"
  (0x20) and adds 0x40 only if no mercenary recruit is waiting. [read] So there is no target worker
  count: whenever it has nothing to build it keeps hiring workers as long as recruits and money allow,
  bounded by the population cap below and by workers being consumed by training.
- **Mercenaries.** needs1 |= 0x20 when W2 >= 2 and the byte `B+0x4d` <= 4 and `S+0x7092` == 0
  (0x490bf8). `B+0x4d` is the count of unit type 4 (a creature type), not of mercenaries, so the test
  is effectively always true. [read; that a mercenary count was intended is inferred]
- **Hiring** (actions 6, 7; `FUN_00490554` executes them immediately, before anything else, when the
  bit is set). The recruit is the first unit of group 2 / 4 in the player's own list that is **not on
  the map** (`FUN_00474ad8`), i.e. it takes whichever recruit the game currently offers; there is no
  choice between recruits. Condition `FUN_0042bc5c(player, type) == 0`: can afford, **population cap**
  not reached (units / cap(race) < number of role-2 buildings; cap = 4, 3, 4, 5), prerequisites met.
  Sent as the ordinary command 0x5e (`FUN_00473068`); the hire is charged normally and a computer's
  hire receives unit flag 0x100. [read]
  Quirk: the AI checks affordability against the unit-type price (worker 1000/950/900/900, mercenary
  850/800/800/800 by race) while command 0x5e charges from table 0x4ba4b8 (mercenary
  1200/1300/1400/1000). [read]
- **Dismissing recruits.** If "hire worker" is wanted and every waiting slot of a role-1 building
  (3 x 2 squares beside it) holds a mercenary (`FUN_00490a1c`), needs1 |= 0x20000000 and
  `FUN_00490554` sends command 0x5d to one off-map mercenary per step (debug text "Production AI(clan
  %d): sent away mercenary"). [read; that this frees a slot for a worker recruit is inferred]
- **Gathering** (order 0x28, `FUN_00499038`). `FUN_00499c70` gives order 0x28 to every order-less
  worker and advanced worker each step. An idle unit on this order:
  - not carrying: reference point = centre of the nearest own role-0 building (else its own square);
    it looks for the nearest resource square (terrain class 0x00 or 0x08 of the map word's high byte)
    with `FUN_00426344` from the reference point, then from its own square, then from the square of
    another own unit that is near resources (`FUN_00490ea4`), and goes to harvest it (state 7). If none
    is found: flag 0x400000 and a 10-step retry timer (debug text "... trying to find resources");
  - carrying (`U+0x16`/`U+0x18`): walks to the nearest own role-0 building to deliver (state 9).
  Only this one resource kind is gathered by the AI. [read] The amount per delivery was not determined.
- Advanced workers on order 0x28 additionally try `FUN_00491980` (order 0x2c, cost row 0x4b62ba:
  125/100/75/100) and `FUN_00491bdc` (order 7, cost row 0x4b62a6: 650/600/550/700), each of which
  places a "category 5" structure through `FUN_00436acc`. **What these two structures are was not
  determined** (candidates by cost: the wall/road/mine pieces of object class 5).
  By their prices they are the offensive wall (125/100/75/100) and the land mine (650/600/550/700):
  the fences and mines a long-time player remembers at the computer's doors [inferred from the
  price rows; where it puts them is in those two routines, not yet read].
  Second reading of the two routines (2026-12-21, decompiled; the calls that test each square lost
  their arguments, so the squares are **[inferred]** from what is compared): both walk the squares
  within a radius of the worker (the byte at +0x1c of its unit record; taken as its sight), column
  by column, and neither runs while a building going up costs more than the side has. For each
  free square they fetch the object on a neighbouring square and add that object's type's offsets
  from the table at 0x4b5e4f / 0x4b5e51 (the buildings' door squares) to its position. 0x491980
  (the offensive wall) takes the square when that door is the square above it: **a fence on the
  doorstep**. 0x491bdc (the land mine) takes it when there is an object above and its door is
  **not** that square: **mines along the rest of the building's front**. Whose buildings is not
  read; ai1.c does its own.
- **Resource thresholds.** There is no reserve: an action is feasible when
  `cost <= resources - committed`, where committed (`FUN_00479040`) is the summed cost of actions whose
  assigned unit is currently in state 0x6d. The only multiples are "2 x 3000 free" before a further
  role-1 building (4.1). [read]

## 6. Training, research, upgrades

### 6.1 The planner

39 actions, descriptor table at 0x4b7acc (16 bytes: enabled, category, index, needs1 mask) [read]:

| action | meaning | needs1 bit |
|---|---|---|
| 0..5 | build role 0..5 | 2, 0x40000000, 1, 4, 8, 0x10 |
| 6 / 7 | hire worker / mercenary | 0x40 / 0x20 |
| 8..10 | hire group 12 (never happens: no such recruits) | - |
| 11 (0xb) | worker -> advanced worker | 0x80 |
| 12 / 13 | worker -> group 5; group 5 -> group 6 | 0x400 / 0x800 |
| 14 / 15 | worker -> group 7; group 7 -> group 8 | 0x100 / 0x200 |
| 16 / 17 | worker -> group 9; group 9 -> group 10 | 0x1000 / 0x2000 |
| 18..22, 23..25, 26, 38 | category 5 (5 items), vehicles 0..2, category 4, category 8 | (0x20000..0x80000, 0x8000) |
| 27..31 | disabled | - |
| 32..36 (0x20..0x24) | research | (needs2) |
| 37 (0x25) | promote a fully bio-upgraded elite unit to the race's group-13 unit | 0x10000 |

**Actions 18..31 and 38 are never executed**: their cases in `FUN_00474cb4` (jump table 0x474c1c) jump
straight to the return, and `FUN_0047a32c` reports them infeasible. **The computer player never builds
vehicles and never makes items through the planner.** [read]

Each step (`FUN_004793ac` -> `FUN_00479248` -> `FUN_00490b44` -> `FUN_00490554` -> `FUN_00474cb4`):

1. `FUN_00490b44` picks the best training action among 11..17 with `FUN_0047ac2c`:
   **maximum of score / cost** (ties to the higher score), and sets its needs1 bit.
   - score (`FUN_00478d70`) = weight + accumulator + `FUN_00478cf0`; `FUN_00478cf0` = 1 if the
     player already has the product (`FUN_00478b00`), else 1 + sum over every action j that this action
     unlocks (matrix `0x4b821c[race*1521 + action*39 + j] != 0`) and whose "feasible" byte is 0, of
     (weight[j] + accumulator[j] + 1). -1 means "not wanted now".
   - weights come from the Production/kind row (section 3). The accumulator is zeroed at init and no
     write to it was found, so it is effectively always 0. The "feasible" bytes are computed once at
     initialisation (`FUN_004793c8`, only for players 1..8) and never refreshed. [read; "never" rests on
     a search for direct and offset writes]
   - cost (`FUN_00478ed0`) for training = row at 0x4b61fc by target group and race (table in section 10).
   - The dependency matrix (4 races x 39 x 39 bytes) is listed in the appendix.
2. `FUN_00490b44` also raises worker/mercenary needs (section 5), research needs (needs2, when a
   group-9 or group-10 unit exists and techs are missing from the race mask 0x7c0 / 0x1e0 / 0x1f8 /
   0x70180), and needs1 |= 0x98000 when (role 0 and role 1) or role 4 exists (only bit 0x10000 =
   action 37 has any effect).
3. `FUN_00490554` then acts in this fixed order and executes **at most one** planner action per step
   (hires are extra): dismiss a mercenary; hire worker; hire mercenary; research (`FUN_0048f3c4`);
   per-race research preparation (`FUN_0048f7c4`: never returns an action, only raises needs for
   group 9/10 units and needs2 |= 8); buildings (`FUN_0048eee4`: roles 0, 1, 2, 4, 3, 5); units
   (`FUN_0048e758`: actions 11, 14, 12, 16, 15, 13, 17, 37). An action is taken only if its need bit
   is set, no unit is assigned to it, and `FUN_0047a32c` says feasible; if not feasible, the missing
   prerequisites (`FUN_0042b958` / `FUN_0044aacc`) are converted to further need bits
   (`FUN_0048e5e8` / `FUN_0048e538`), which is how prerequisite buildings and source units get queued.

### 6.2 Training (actions 11..17) [read]

- Feasible when prerequisites hold (`FUN_0042b958`: building roles and source units from the unit type
  record: +0x1c flag bits 2/4/0x10/0x20/0x40 = roles 0/1/3/4/5, 0x80.. = own unit types with a
  ratio from +0x19, +0x1a = required techs) and `cost <= resources - committed`.
- **Worker reserve rule** for the actions that consume a worker (11, 12, 14, 16): with W = usable
  workers on the map (`FUN_0047966c`), A = number of advanced workers, N = 5 / 4 / 3 / 4 by race (byte
  at 0x4b3c91 + (race*10+12)*0x20): if `W <= N*(A+1)` then action 11 is infeasible, and 12/14/16 are
  infeasible when A == 0 or W < 1 or W + A < 3. I.e. it keeps N workers per (advanced worker + 1)
  before turning workers into anything else, and makes an advanced worker first.
- The trainee (`FUN_00474888`) is the idle or gathering unit of the source group **nearest to the
  first building of the training role**. Source group / building role / command: 11: workers / role 4
  / 0x81; 12: workers / role 3 / 0x82; 13: group 5 / role 4 / 0x81; 14: workers / role 3 / 0x83;
  15: group 7 / role 4 / 0x81; 16: workers / role 5 / 0x84; 17: group 9 / role 4 / 0x81.
  The command sets AI order 0x13; `FUN_00497df4` sends command 0x62 on arrival; cost and duration are
  charged/applied by the ordinary command code.

### 6.3 Research (actions 0x20..0x24) [read]

- Chosen by `FUN_0048f3c4` from needs2 bits; infeasible once the race's tech mask for that action is
  complete (masks: 0x22 = 0x1f838 / 0x7819 / 0x4e04 / 0x3e50; 0x23 = 3 / 2 / 1 / 5;
  0x24 = 0x7c4 / 0x1e4 / 0x1fa / 0x4180; 0x20 = bit 2; 0x21 = bit 8). Needs a unit of the right group
  and a usable building of the right role: 0x20 role 5 (worker, else advanced worker); 0x21 role 3
  (advanced worker); 0x22 role 4 (worker, else advanced worker); 0x23 role 3 (group 7, else 5);
  0x24 role 5 (group 9). The unit walks there (command 0x87, order 0x15) and `FUN_00498664` sends
  command 0x63. Resource cost row 0x4b61ac by building role and race (section 10); which tech is
  granted is decided by the ordinary game code (`FUN_004500b0`).
- Race 3 with both group-9 and group-10 units takes a different path: an idle group-9 unit gets
  command 0x43 (effect not determined).

### 6.4 Bio-upgrades (`FUN_00499838`, order 0x14) [read]

Tried each step by `FUN_00499c70` for an order-less **leader**, every **fighter** (groups 5..10), and
race-2 advanced workers; not for workers or mercenaries. Conditions: a usable role-4 building exists
and outstanding upgrade orders `S+0x75f0 < 3 x number of role-4 buildings`; then the first of these the
unit lacks (bits at `U+0x23`), is offered (`FUN_0048e048`) and affordable (`resources >= cost`, no
reserve):

| order | unit bit | order argument | cost by race 0..3 |
|---|---|---|---|
| 1 | 8 | 0x18 | 75 / 100 / 175 / 125 |
| 2 (only if `U+0x1e` < 4) | 2 | 0x15 | 100 / 150 / 200 / 75 |
| 3 | 4 | 0x16 | 75 / 150 / 150 / 125 |
| 4 | 0x10 | 0x17 | 100 / 200 / 200 / 200 |
| 5 | 1 | 0x14 | 75 / 125 / 150 / 150 |

The unit gets order 0x14 (walk to the building; `FUN_004982cc` sends command 0x61 with argument-0x14).
Bio-upgrades take priority over everything else an idle fighter would do, including being sent to
attack (the order makes it non-idle for `FUN_00493480`).

### 6.5 Action 37 [read; the description is inferred]

`FUN_00474b70` picks a unit of group 6 / 8 / 3 / 10 (race 0..3) that has all five bio-upgrade bits;
`FUN_004513bc` requires a role-4 building and race-specific tech/building conditions (and, in the
campaign, level != 0); command 0x90 turns it into unit type 0x43 + race (group 13), cost
1000 / 1200 / 1300 / 1200.

In ours (2026-12-24): these are the four war machines (the help's page 35), and a person's unit
with all five bio-upgrades gets the same change from its Train command (docs/rules.md). `bio()` in
ai1.c orders it for any idle unit of its side that is offered it. The "losing" verdict of 8.5 is
`verdicts()` there, with the attack taken as the type's better one and 70 in 100 always.

## 7. The leader

- At initialisation, for handler kinds >= 2, the leader gets AI order 0xf (`FUN_0047846c` 0x4784b2).
  Each step `FUN_00499c70` gives an order-less leader: first a bio-upgrade attempt (`FUN_00499838`,
  section 6); if none, order 0xf again (0x499d6e). [read]
- **Order 0xf (`FUN_00497094`): walk to the centre of the nearest own role-2 building
  (`FUN_0044b4ec(2, ...)`) and stand on it**; the order ends (0) once it stands there or when no such
  building exists. Since `FUN_00499c70` re-issues 0xf whenever the order is 0, the leader is sent back
  every time it has been pulled away. [read] Whether "standing on" means inside the building in game
  terms was not checked.
- The leader never gets the gathering order 0x28 and is never picked by the attack dispatch
  (`FUN_004770e8` only accepts groups 5..10). [read]
- When the leader itself acquires a target or is hit (`FUN_00494830`, group 1 branch): it first tries a
  spell; otherwise it **retreats** to the point 3 squares straight away from the target (order 0x10)
  while every other own unit in its box attacks; only if no retreat square exists does it fight, and
  it then fires the leader command. [read]
- **Leader command ("Battle Cry") `FUN_0044ea00`**: sets player flag 2, zeroes the meter at
  `B+0x34` (0x54412c, the scenario "Influences" value is its start), gives +10 hit points (capped) to
  all own units except groups 1, 4, 12, 13. Used by the computer in `FUN_00494830` when the leader is
  alive, player flag 2 is clear and one of: the target is an enemy leader and meter >= 5000 (0x1388);
  the acting unit is the leader (no meter test in that branch); the local strength verdict is "losing"
  with no retreat made and meter >= 5000. Not available to a computer on campaign levels 0..1. [read;
  the identification with the manual's "Battle Cry" is inferred]

## 8. Scouting, attacking, defending

### 8.1 What it knows

- Only what its units have seen. The auto-target scan `FUN_00472690(unit)` (box of radius
  max(sight of type, `U+0x1c`) + 3) records, for the scanner's owner: **table A[q]** = position of
  player q's leader when one is seen (and returns it at once as the target: enemy leaders have absolute
  priority), **table B[q]** = position of a building of player q (set when unknown, or replaced when
  the recorded square no longer holds an object of q). Both only for objects that pass the target
  filter. [read]
- The exploration maps (`S+9`, `S+0x4809`, `S+0x6c09`) are filled by `FUN_00429c4c` from the sight
  rectangle of the computer's own moving units (0x439f7b, 0x44b22e, 0x43f25c), at the same places the
  human's fog is lifted. [read]
- Target preference inside one scan (`FUN_00472690`): leader first; then lowest hit points, ties to the
  nearest. The code has a class ladder (unit over vehicle over building; buildings ranked by the
  per-role table at 0x4b79b0 = 2,3,0,1,1,1 for roles 0..5, then lowest hit points, then nearest), but
  at the first candidate it stores the **scanner's** class instead of the candidate's (0x472f32), so
  for a unit scanner every later candidate is compared as if the best so far were a unit. [read]

### 8.2 Who can be a target: `FUN_00471f48`, `FUN_0045d39c` [read]

- A candidate is accepted only if its owner is non-zero, differs from the scanner's, passes
  `FUN_0045d39c`, and **the candidate's owner is human (flag 4) or is side 9 or 11**; failing that, a
  *unit* candidate is still accepted if the **scanner's** owner is human, 9 or 11. (For building and
  vehicle candidates the second test re-reads the candidate's flags, so only scanner owners 9 and 11
  pass it.)
- Therefore **a computer player's units never auto-target another computer player's objects**, and
  tables A/B are never filled for a computer player. Computer players are effectively at peace with
  each other regardless of the alliance settings.
- `FUN_0045d39c(A, B)` refuses when: either object has flag 0x20; both owners are 1..8 and the
  alliance byte of A's owner (`0x544198`) has bit (B.owner-1) set (one-directional; the only use of the
  alliance bits in combat code); B's owner > 8; B is dying (state 2, 3, 0x55); plus a stealth rule
  (below, section 9).
- The strategic layer agrees: `FUN_00492c50` and `FUN_00493480` only consider players with flag 4.
  The only other attack source is retaliation (8.6), which targets whoever did the damage.

### 8.3 Peace -> war: `FUN_00492c50` [read]

While mode == 0, each step: if table A or table B holds a position for **any human player** and
`FUN_0047714c(player, 1) > 12` (0x492c8f), mode becomes 1 (and `DAT_004b6560[player] = 2`).
`FUN_0047714c(p, 1)` counts the player's on-map fighters (groups 5..10) plus mercenaries; because of a
stray absolute read (0x47719b tests the group of the type of object number 13) it counts **every** unit
of the player whenever object 13 happens to be of a type whose group is non-zero. [read]
There is no way back to mode 0 in the code. [read: the only writers of `S+0x7089` are this and init]

### 8.4 Attack and scout dispatch: `FUN_00493480` [read]

Runs every step, only when `S+0x75ef != 0` (always in scenario games; per level in the campaign):

1. Every crewless-order vehicle of the player with AI order 0 gets order 5 (0x4934df).
2. Pick the **human** player whose known leader position (table A) is nearest to the computer's own
   leader (straight-line distance, `FUN_00472180`). If there is one **and mode != 0**: every fighter
   (groups 5..10, on map) that is idle (state 0), not already on order 3 and for which
   `FUN_0048198c` (reachability from its square to the target) succeeds gets **order 3, argument =
   that player**. No group size, no waiting for others: each fighter leaves as soon as it is idle.
3. Otherwise the same with table B (building positions) and **order 0x18**.
4. Otherwise (nothing known, or still at peace): if more than 3 fighters are idle with no order
   (`FUN_0047714c(p, 0) > 3`, 0x493886), `FUN_0049301c` forms one **scouting party**: up to 3 idle,
   ungrouped fighters, the 2nd and 3rd within 5 squares (each axis) of the 1st; they are grouped, their
   flags 0x100 and 0x400 are cleared (so they do engage), they are sent to a point from `FUN_0047f6cc`
   and get order 5.
   `FUN_0047f6cc`: 8 compass directions starting from (leader's facing + rand%7), the point **10
   squares** from the leader in that direction; it must be on the map, empty, reachable, and for unit
   scouts not cross terrain classes 0xe0/0xf0 on the straight line; the first one whose cell is
   unexplored is taken, else the one with the oldest visit stamp.

### 8.5 On the way and on arrival [read unless noted]

- Order 3 (`FUN_00494ee8`): scans every call; an enemy leader in view -> `FUN_00494830` (attack
  decision). Otherwise walks to table A[arg] (command 0 = move). When within sight range (type +0xd) of
  the position and no leader is seen: **table A[arg] = -1** (0x495098) and the unit drops to order 5.
- Order 0x18 (`FUN_00498d5c`): the same with table B; any target seen is attacked; on arrival with
  nothing in view table B[arg] = -1 and order 5.
- Order 5 (`FUN_004959a8`, scout/roam; also given to every mercenary by `FUN_00499c70`): attacks what
  it sees; when the party is idle it is moved to a fresh `FUN_0047f6cc` point (`FUN_004932d8`); an idle
  non-mercenary will board a free vehicle in view. So after an attack the survivors keep roaming and
  re-discovering; a new leader/building sighting re-arms step 2/3 above.
  The function also contains an "infiltrate a foreign building" branch (orders 4 = enter and steal
  rand%100+100 resources, 6, 0x2a) that the reader found gated on the unit's own player being human
  (0x492b63); if that gate is as read, the computer never uses it. [uncertain]
- Attack decision `FUN_00494830(unit, target)`: computes local strength (own attack x hit chance minus
  enemy armour, both sides, in a box around the unit; hit chance base 70 in skirmish, difficulty tables
  0x4b6d9c / 0x4b6d90 in the campaign). "Losing" = enemy margin more than twice ours. A losing unit
  **that carries flag 0x100** retreats 3 squares straight away (order 0x10); otherwise it attacks, and
  `FUN_0045bac8` pulls every eligible own unit in the box onto the same target. Workers flee from
  units when they carry flag 0x100. There is no random element in this decision.
- Spells (`FUN_00493f48`, tried before a normal attack): cast when the unit knows the spell (bits at
  `U+0x27`) and has the mana (`U+0x12`); commands 0x33 + spell index. Costs (0x12-byte records around
  0x4b6400): race 0 on a unit: 10 / 10 / 60; race 1: 35 on a building (aimed at the densest point), 15
  on a unit; race 2: 25 (on the most damaged own unit within 8), 40 (on an enemy creature), 60 (at the
  target); race 3: 10 (most damaged own unit within 2), 25 (best own unit within 3). Named
  2026-12-23 from the spell records (cost at 0x4b63ee + 18 x spell; a race's first spell is 0, 5, 9,
  15): Tha'Roon Mental Blast, Compulsive Fear, Command Voice; Obblinox Crumbling (building), Fiery
  Bolt (unit); Eaggra Regenerative Touch, Nature's Voice, Meteor Storm; Shama'Li Healing, Vision
  Quest. Before choosing, the routine ORs what the unit could learn into its learned byte: a
  computer's caster pays nothing to learn. In engine/ai1.c as `spells()`.
- Vehicles: an idle fighter boards an unowned, undamaged-enough vehicle in view (`FUN_004916e8`;
  types 3 and 5 excluded); the highest-ranking crew member gets marker order 0x16 (driver); a vehicle
  that acquires a target makes the rest of its crew dismount and attack.

### 8.6 Defence at home

- **No recall and no base defence logic.** The base rectangles are only used by production. [read]
- Retaliation only: when something is damaged, the hit code calls `FUN_0045c314(victim, attacker)`;
  this ends in `FUN_0045bac8`, which sets every eligible own unit **inside the victim's box** on the
  attacker (for handler kinds 2 and 3 with a living leader it goes through `FUN_00494830` instead).
- With an even Stance (flag 0x100 on all units) units do not acquire targets themselves, so
  retaliation and the scouting parties (whose flag is cleared) are the only ways they fight; and units
  sent by order 3 / 0x18 still attack through the handler's own scan. [read + inferred from the above]

### 8.7 Handler kind 1 (creature side) and kind 2

- Kind 1 (0x477e7c): walks all objects of the owner; most creature types just wander
  (`FUN_00473f64`: 95% chance to step per call; 85% along the facing, 15% random); unit type 3 picks
  the nearest standing role-0 building of any non-computer player, map-wide and without a sight test,
  and goes to enter it (order 4); units without flag 0x100 scan and attack.
- Kind 2 (most campaign enemies): no production, no attack dispatch; `FUN_00499c70` only runs the
  auto-target step for each unit. Such a side just reacts with what the level gave it.
- Unit flags that drive this layer (dword at `U+0x23`): 0x100 no auto-scan + may retreat; 0x400 roam
  (random walk when idle); 0x1000 acquire targets while moving (set only by scenario scripts); 0x2000
  walk toward the local player's leader (scripts only); 0x800000 "AI command issued" latch, handlers do
  nothing while it is set (where it is cleared was not found); 0x400000 set by the gathering order.

## 9. Cheats

Found [read]:
- **Research ignores the second currency.** `FUN_00421844` (the only charge routine) charges
  resources and, for research, 2500 of the counter at `B+0x34` (the same counter the leader command
  needs at 5000; scenario "Influences"). For a computer player the second amount is clamped to what it
  holds, so it can never block. Resources are charged in full.
- **Stealth.** `FUN_0045d39c`: a target at stealth level 1..2 that fails the normal visibility test
  (`FUN_0042aa9c`) is still targetable when the attacker's owner is side 0 or a computer player.
- **Roam-to-leader flag** (unit flag 0x2000, set only by scenario scripts): the unit walks toward the
  local player's leader using its true position (0x477464).
- **Campaign spawn** `FUN_00423040` (call at 0x4595e2; trigger not determined): creates a unit with
  order 3 and writes the local leader's true position into a computer player's table A.
- The creature-side handler's unit type 3 reads building positions of non-computer players map-wide.

Not found [read for the listed scope]:
- No free resources: none of the writers of the resource field is conditional on the computer flag.
- No free units: nothing at or above 0x472000 calls a unit-creation routine; hires and training go
  through the same commands and charges as a human's.
- No fog cheat in the strategic layer: tables A/B and the exploration maps are filled only from the
  sight of the computer's own units.

Not checked: all ~55 places that test the player flag byte, and scenario scripts.

## 10. Constants

| value | where | meaning |
|---|---|---|
| 62 ms | 0x41be11 | game step; AI handler runs every step |
| 4 | 0x4997fb | idle-unit default behaviour every 4th step |
| {4,6,5,7} | 0x415958 | Production 0..3 -> handler kind |
| 39 x i32 per kind | 0x4b7d3c + kind*0x9c | action weights (section 3) |
| 39 x 16 bytes | 0x4b7acc | action descriptors |
| 4 x 39 x 39 bytes | 0x4b821c | "action unlocks action" matrix |
| 12 | 0x492c8f | unit count that must be exceeded to go to war |
| 3 | 0x493886 | idle fighters that must be exceeded to send a scouting party |
| 3 | 0x493897 | scouting party size |
| 5 | 0x4930df / 0x4930ef | party members within 5 squares of the first |
| 10 | 0x47f7a2 / 0x47f7b8 | scouting step: 10 squares from the leader |
| rand % 7 | 0x47f72d | random start direction for the scouting point |
| +3 | 0x472757 | scan radius = max(sight, `U+0x1c`) + 3 |
| 2,3,0,1,1,1 | 0x4b79b0 | building target priority by role |
| 4,3,4,5 | 0x4b47e4 | population per role-2 building, by race |
| 5,4,3,4 | 0x4b3c91 + (race*10+12)*0x20 | workers kept per (advanced worker + 1) |
| 2 | `FUN_00490b44` | free workers below which a worker is hired |
| 4 | 0x490bf8 area | "mercenary" limit (tests the wrong counter) |
| 2 x, 2 x 3000 | `FUN_0047917c` | role-1 buildings per base rectangle; money needed |
| 20 | 0x47a023; 0x475813.. | site search rings; base rectangle margin |
| 2 rows | `FUN_004796e8` | clear margin above and below a site |
| hp > max/2 | 0x497cc2, `FUN_0044c208` | builder leaves |
| +2 hp | 0x42ec03 | per construction step |
| 3 x role-4 count | `FUN_00499838` | outstanding bio-upgrade orders |
| 5000 (0x1388) | `FUN_00494830` | leader-command meter needed; meter cap |
| +10 hp | `FUN_0044ea00` | leader command effect |
| 2500 | 0x48c0df | second-currency price of research (not enforced for computers) |
| a > 2b / b > 2a | `FUN_00494830` | winning / losing verdict |
| 3 squares | `FUN_004938d8`; `FUN_004721c4` | retreat distance; step away from a finished building |
| 70 | `FUN_00491f0c` | base hit chance used in the strength estimate (skirmish) |
| 95 %, 85/15 % | 0x474354, `FUN_00473f64` | roam: chance to step; along facing vs random |
| 21 %, +-9, +-10 | `FUN_00473c08` | creature-side class-8 objects wandering |
| 25/1000 | `FUN_004306d0` | idle unit turns to a random facing |
| rand%100 + 100 | `FUN_004951b8` | resources stolen by order 4 |
| 10 steps | `FUN_00499038` | retry delay when no resource is found |

Cost rows (u16 by race 0..3) [read]:

| table | values | use |
|---|---|---|
| 0x4b5e4c + role*0x18 + 0xe | 3000, 1750, 650, 2000, 1750, 2000 | building cost as the planner sees it (race-0 rows) |
| 0x4b3c4f + type*0x20 | worker 1000/950/900/900; mercenary 850/800/800/800 | hire price the AI tests |
| 0x4ba4b8 | worker 1000/950/900/900; mercenary 1200/1300/1400/1000 | hire price actually charged |
| 0x4b61fc + (group-1)*10 | g3 250/175/100/175; g5 125/150/175/150; g6 100/125/150/125; g7 150/100/200/150; g8 125/100/175/125; g9 150/300/200/100; g10 100/250/150/50; g13 1000/1200/1300/1200 | training |
| 0x4b61ac + (role-3)*10 | role 3: 1000/2000/1500/2000; role 4: 1000/1500/2000/1500; role 5: 1500/2000/1500/1000 | research |
| 0x4b61ca, d4, de, e8, f2 | 75/125/150/150; 100/150/200/75; 75/150/150/125; 100/200/200/200; 75/100/175/125 | bio-upgrades (bits 1, 2, 4, 0x10, 8) |
| 0x4b62a6, 0x4b62ba | 650/600/550/700; 125/100/75/100 | the two advanced-worker structures (orders 7, 0x2c) |

## 11. What could not be determined

1. Names of the six building roles and of the spells; the executable has none. Role 2 = the building
   whose count sets the population cap and on which the leader is parked; role 1 = the building where
   recruits wait; role 0 = where resources are delivered; role 4 = bio-upgrades and "advanced"
   training; roles 3 and 5 = basic training of groups 5/7 and 9.
2. What the two structures placed by advanced workers on the gathering order are (orders 7 and 0x2c,
   `FUN_00491bdc` / `FUN_00491980`).
3. Whether a building left at just over half hit points is fully functional, and what clears an action
   record if its builder dies mid-task.
4. The "infiltrate/steal" branch of order 5: the gate at 0x492b63 was read as "own player is human",
   which would make it human-only; not double-checked.
5. Where the "AI command issued" latch (unit flag 0x800000) is cleared.
6. What `DAT_004b26ca` (which suppresses the AI loop in network mode) is; presumably only one machine
   runs the AI.
7. Mode value 2 of `S+0x7089` (tested, never written by code found).
8. Whether the per-action accumulator and "feasible" bytes are ever changed after init by indirect
   writes; none was found, which makes the dependency-matrix term of the score static.
9. Command 0x43 (race 3 research path), command 0x92 (sent before the move in order 3), order 0x2a.
10. Resource amount per delivery; the per-level campaign arguments (kind, stance, flag) were counted
    but not tabulated by level.
11. Terrain classes 0x00/0x08 (the resource the AI gathers), 0x30/0x38, 0xe0/0xe8/0xf0 were not
    mapped to names.
12. Each section written from a parallel reader's notes (4, 5, 6, 7, 8) was spot-checked only at its
    main claims (half-hit-point stop, human-only targeting, the Stance bit tests, the Production
    table); the remaining details there are a single reading of the disassembly.

## 12. Measured in the running game (2026-12-21)

The original under Wine, single-player game on "Confluence" (NETWORK/LEVEL50.LVL), the person idle,
players 2 and 3 computers (Shama'Li and Obblinox as the lobby gave them), the player records read
from memory once a minute (resources at `B+0x2c`, the meter at `B+0x34`, buildings by role at
`B+0x3c..0x41`, units at `B+0x98`). Units are without the five creatures each side owns on this
map. "Ours" is engine/ai1.c the same day on the same map, its Obblinox side.

| min | Obblinox: resources | buildings by role 0-5 | units | ours: resources | buildings | units | Shama'Li: resources | buildings | units | meter |
|---|---|---|---|---|---|---|---|---|---|---|
| 0 | 1900 | 1 1 1 0 0 0 | 3 | 4000 | 1 0 0 0 0 0 | 3 | 250 | 1 1 0 0 0 1 | 3 | 5000 |
| 1 | 1300 | 1 1 2 0 0 0 | 3 | 350 | 1 1 2 0 0 0 | 4 | 250 | 1 1 0 0 0 1 | 3 | 5000 |
| 2 | 150 | 1 1 3 0 0 0 | 4 | 150 | 1 1 3 0 0 0 | 4 | 250 | 1 1 1 0 0 1 | 3 | 5000 |
| 3 | 500 | 1 1 4 0 0 0 | 6 | 0 | 1 1 3 0 0 0 | 5 | 250 | 1 1 2 0 0 1 | 3 | 5000 |
| 4 | 1200 | 1 1 5 0 0 0 | 8 | 450 | 1 1 3 0 0 0 | 6 | 50 | 1 1 3 0 0 1 | 3 | 5000 |
| 5 | 3800 | 1 1 6 0 0 0 | 8 | 350 | 1 1 4 0 0 0 | 8 | 650 | 1 1 3 0 0 1 | 4 | 5000 |
| 6 | 7900 | 1 1 6 0 0 0 | 10 | 300 | 1 1 4 0 0 0 | 11 | 850 | 1 1 4 0 0 1 | 7 | 5000 |
| 7 | 15500 | 1 1 6 0 0 0 | 10 | 850 | 1 1 5 0 0 0 | 14 | 350 | 1 1 4 0 0 1 | 12 | 5000 |
| 8 | 19400 | 1 1 7 0 0 0 | 12 | 1450 | 1 1 6 0 0 0 | 18 | 50 | 1 1 5 0 0 1 | 14 | 2500 |
| 9 | 25850 | 1 1 7 0 0 0 | 13 | 2050 | 1 1 8 0 0 0 | 22 | 450 | 1 1 5 0 1 1 | 15 | 5000 |
| 10 | 31100 | 1 1 8 0 0 0 | 14 | 4600 | 1 1 9 0 1 0 | 24 | 850 | 1 1 5 1 1 1 | 11 | 5000 |
| 11 | 39750 | 1 1 8 0 0 0 | 15 | 5075 | 1 1 10 1 1 0 | 25 | 1250 | 1 1 5 1 1 1 | 12 | 5000 |
| 12 | 46400 | 1 1 8 0 0 0 | 16 | 1350 | 1 1 10 1 1 0 | 27 | 1900 | 1 1 5 1 1 1 | 13 | 5000 |
| 13 | 53250 | 1 1 9 0 0 0 | 17 | 1175 | 1 1 11 1 1 0 | 29 | 850 | 1 1 5 1 1 1 | 13 | 2500 |
| 14 | 59400 | 1 1 9 0 0 0 | 19 | 2075 | 1 1 12 1 1 0 | 33 | 2500 | 1 1 5 1 1 1 | 13 | 5000 |
| 15 | 62900 | 1 1 10 0 0 0 | 21 | 5525 | 1 1 13 1 1 0 | 36 | 5100 | 1 1 5 1 1 1 | 14 | 5000 |
| 16 | 69000 | 1 1 10 1 0 0 | 21 | 9525 | 1 1 14 1 1 0 | 39 | 5800 | 1 1 6 1 1 1 | 16 | 5000 |

What it shows, against the reading above and against ai1.c:

- **Its income is several times ours.** The Obblinox side went from 1200 to 69000 in twelve minutes
  with 6 to 18 workers and almost nothing spent: about 6000 a minute from a dozen workers. Ours
  brings in about a third of that from twice the workers. Whether a person's workers earn the
  same in the original is not measured; section 9 found no free resources in the code.
- **It hires about one worker a minute**; ours hires two to four.
- **Homes follow the rule as read**, with the creatures counted among its units:
  (homes - 1) x 3 < units for the Obblinox side throughout.
- **The Obblinox side built nothing but homes for sixteen minutes** with tens of thousands in
  hand; its first other building, at minute 16, was the role-3 one. What held it back is not
  known. Ours builds the role-4 one at minute 10.
- **The Shama'Li side built its role-5 building straight after the Inn**, before any home, then
  homes, the role-4 building at minute 9 and the role-3 at minute 10. It had units of new types by
  minute 5 and 7, before its role-4 building stood.
- **Its meter starts full** (5000) for a computer, drops to 2500 when it researches (minutes 8 and
  13) and is full again within the minute.
- Neither side had found the person after seventeen minutes.

A second run of 45 minutes on the same map, the person again idle (2026-12-22): neither computer
side ever came. The person's eight units stood untouched to the end while the two sides grew to
56 and 58 units (creatures included), with 34 000 and 59 000 in hand; the Obblinox side had 21
homes, its role-3 building at minute 18, role-4 at 21 and role-5 at 39. So a computer that does
not find an idle person on a large map is the original's behaviour, not a fault of ours; ours on
this map did the same for 20 minutes.

Taken into ai1.c from this, as measured and not as read: one hire every 50 seconds, and the meter
full from the start and full again within a minute. With those, ours on the same map has its
role-4 building at minute 5, its role-3 at minute 8, its first fighters at minute 9 and ten of them
at minute 16, with one worker left: closer to what a long-time player describes than to the
Obblinox side in this one game.

## Appendix: dependency matrix at 0x4b821c ("action a unlocks actions ...")

```
race 0
   0 unlocks: 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30 31 34 35 36 37 38
   1 unlocks: 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 20 22 24 25 27 28 29 30 31 34 35 36 37 38
   2 unlocks: 6 7 8 9 10 11 12 13 14 15 16 17 37
   3 unlocks: 12 13 14 15 18 35 37
   4 unlocks: 3 5 11 12 13 14 15 16 17 18 20 22 24 25 26 27 28 29 30 31 34 35 36 37 38
   5 unlocks: 16 17 25 36 37
   6 unlocks: 3 5 11 12 13 14 15 16 17 18 20 22 24 25 35 36 37
  11 unlocks: 3 5 12 13 14 15 16 17 18 20 22 24 25 35 36 37
  12 unlocks: 13 37
  14 unlocks: 15
  16 unlocks: 17
  23 unlocks: 25
  24 unlocks: 25
  27 unlocks: 37
  28 unlocks: 37
  29 unlocks: 37
  30 unlocks: 37
  31 unlocks: 37
  34 unlocks: 18 24 25 27 28 29 30 31 37
  35 unlocks: 13 15 37
  36 unlocks: 17
race 1
   0 unlocks: 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30 31 34 35 36 37 38
   1 unlocks: 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 20 23 25 26 27 28 29 30 31 34 35 36 37 38
   2 unlocks: 6 7 8 9 10 11 12 13 14 15 16 17 37
   3 unlocks: 12 13 14 15 16 17 18 35 37
   4 unlocks: 5 11 12 13 15 16 17 18 20 23 25 26 27 28 29 30 31 34 36 37 38
   5 unlocks: 16 17 36 37
   6 unlocks: 5 11 12 13 14 15 16 17 18 20 25 30 36 37
  11 unlocks: 5 16 17 18 20 25 30 36 37
  12 unlocks: 13
  14 unlocks: 12 13 15 37
  15 unlocks: 13 37
  16 unlocks: 17
  23 unlocks: 25
  27 unlocks: 37
  28 unlocks: 37
  29 unlocks: 37
  30 unlocks: 37
  31 unlocks: 37
  34 unlocks: 5 16 17 25 27 29 31 36 37
  35 unlocks: 13
  36 unlocks: 17
race 2
   0 unlocks: 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30 31 34 35 36 37 38
   1 unlocks: 3 5 6 7 8 9 10 11 12 13 14 15 16 17 18 23 24 25 35 36 37
   2 unlocks: 6 7 8 9 10 11 12 13 14 15 16 17 37
   3 unlocks: 7 12 13 14 15 35
   4 unlocks: 3 5 11 12 13 14 15 17 18 24 25 26 27 28 29 30 31 34 35 36 37 38
   5 unlocks: 16 17 36
   6 unlocks: 3 5 11 12 13 14 15 16 17 18 23 24 25 35 36 37
  11 unlocks: 3 5 12 13 14 15 17 18 24 25 35 36 37
  12 unlocks: 13
  14 unlocks: 15
  16 unlocks: 17
  27 unlocks: 37
  28 unlocks: 37
  29 unlocks: 37
  30 unlocks: 37
  31 unlocks: 37
  34 unlocks: 25 28 29 30 37
  35 unlocks: 15
  36 unlocks: 17
race 3
   0 unlocks: 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27 28 29 30 31 32 33 34 35 36 37 38
   1 unlocks: 3 4 6 7 8 9 10 11 12 13 14 15 16 17 18 22 23 24 25 27 28 29 30 31 32 33 37 38
   2 unlocks: 6 7 8 9 10 11 12 13 14 15 16 17 37
   3 unlocks: 12 13 14 15 18 24 25 27 28 29 30 31 32 33 37
   4 unlocks: 11 18 22 23 24 25 26 27 28 29 30 31 33 38
   5 unlocks: 3 4 7 11 12 13 14 15 16 17 18 22 23 24 25 27 28 29 30 31 32 33 37 38
   6 unlocks: 3 11 12 13 14 15 16 17 18 22 23 24 25 27 28 29 30 31 32 33 37
  11 unlocks: 18 22 23 24 25 33
  12 unlocks: 13
  14 unlocks: 15
  16 unlocks: 3 12 13 14 15 17 18 23 24 25 26 27 28 29 30 31 32 33 34 35 36 37
  17 unlocks: 13 15 18 23 24 25 26 27 28 29 30 31 32 33 34 35 36 37
  24 unlocks: 25
  27 unlocks: 37
  28 unlocks: 37
  29 unlocks: 37
  30 unlocks: 37
  31 unlocks: 37
  32 unlocks: 25
  34 unlocks: 24 25 26 27 28 29 30 31 37
  35 unlocks: 13 15 18
  36 unlocks: 14 25 32 33
```
