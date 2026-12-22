/* War Wind 1's data tables inside WW.EXE (docs/formats.md): plain data, found by searching the
 * data section for known prices and sprite numbers, and (the objectives) from reading the
 * game's code. Only the GOG build's layout is known. */
#ifndef WW1EXE_H
#define WW1EXE_H
#include <stdint.h>

#define WW1_UNIT_TYPES 71
#define WW1_UNIT_SIZE  32

/* Reads the unit table (71 records of 32 bytes) from the WW.EXE at `path` into `out`. Returns 0,
 * or -1 if the file can't be read, -2 if the records don't look right (another build). */
int ww1ExeUnits(const char *path, uint8_t out[WW1_UNIT_TYPES * WW1_UNIT_SIZE]);

#define WW1_BUILDING_TYPES 28              /* 6 per race in race order, then 4 others */
#define WW1_BUILDING_SIZE  24
/* The building table: +3 height, +4 width in squares, +6 sprite (RES.001), +10 u16 price, +12
 * build time (about 17 s each for one builder) (+21 u16 is the next type's hit points: see ww1ExeBuildingHp). Same returns. */
int ww1ExeBuildings(const char *path, uint8_t out[WW1_BUILDING_TYPES * WW1_BUILDING_SIZE]);

/* Building hit points: the u16 at the game's record start + 1 (0x4b5e4d + 24 x type), which is
 * 3 bytes before the records ww1ExeBuildings gives; read by the game's damage code. */
int ww1ExeBuildingHp(const char *path, uint16_t hp[WW1_BUILDING_TYPES]);
/* The door of each building: its square inside the footprint (the game's records at 0x4b5e4c, u16 at +3 and +5;
 * the race buildings have it in the bottom row). Same returns. */
int ww1ExeBuildingDoors(const char *path, uint8_t door[WW1_BUILDING_TYPES][2]);
/* Building role: the byte at the game's record start (0x4b5e4c + 24 x type), 0-5 for the race
 * buildings; in a scenario game a building of player 1-8 becomes its race's building of that
 * role (race x 6 + role). Same returns. */
int ww1ExeBuildingRoles(const char *path, uint8_t role[WW1_BUILDING_TYPES]);
/* The time table a building's byte +12 indexes (WW.EXE 0x4b269e, u16; the game refills it from
 * 0x4b268c divided by a speed factor, 1 assumed): one step of construction or repair adds 2 hit
 * points and waits max(1, time / 2 / hit points) ticks after the work swing. Same returns. */
/* Land mine, solid wall, offensive wall, rock road, paved road: price by race (WW.EXE 0x4b62a6,
 * 0x4b62b0, 0x4b62ba, 0x4b62ce, 0x4b62c4; 4 u16 then a fifth, likely their time-table entry). */
/* What hiring at an Inn costs, by race: [0] a worker, [1] a mercenary (the table at 0x4ba4b8, ten
 * bytes a race, read by 0x4577e8; the unit table's own price is not what the game asks). */
int ww1ExeHire(const char *path, uint16_t hire[4][2]);
int ww1ExePieces(const char *path, uint16_t price[8][4]);   /* mine, walls, rock and paved road, bridge, attack and scout drone */
/* 0x4b33e3: per item kind, 1 + its picture in RES.001 225 (the inventory slots), 0 none. */
int ww1ExeItemIcons(const char *path, uint8_t icon[16]);
/* 0x4b4798: a byte per unit type 0-70, 0x4b47df: per vehicle 0-5: its "Special" on the unit's
 * numbers, RES.000 969 + the byte (None, Destruction, Item Theft ... Weak Mind). */
int ww1ExeSpecials(const char *path, uint8_t unit[71], uint8_t vehicle[6]);
/* 0x4b4804, 6 records of 28 bytes, one per vehicle (map class 3 subtype: 0 Truck, 1 Barge,
 * 2 Cruiser, 3 Ferry, 4 the monument Truck, 5 Mondra Harth): +0 u16 hit points, +3 sight?,
 * +4 u16 RES.001 sprite, +8 4 x u16 price by race, +16 speed, +18 melee, +21 ranged, +23 delay,
 * +26 range?, +27 armour (docs/formats.md). */
/* 0x4b74d0: int32 [race 0-3][mission 0-7], heroes the Hall may send into each campaign mission. */
int ww1ExeHeroLimits(const char *path, int out[4][8]);
/* 0x4b6594, 14 records of 10 bytes (u16 hero type 52-65, u32 mask, 4 bytes): bit (mission
 * number - 1) set where the hero may come to an Inn; mask[type - 52]. */
int ww1ExeHeroMasks(const char *path, uint32_t mask[14]);
/* 0x4b755e: the campaign maps' place names, 3 per race x mission (21 per race): x, y as two
 * 4-byte steps apart (x at +4 i, y at +4 i + 2). */
int ww1ExeMapLabels(const char *path, int16_t x[84], int16_t y[84]);
int ww1ExeMidiNames(const char *path, char names[12][16]);   /* the music's MIDI file names by track */
#define WW1_VEHICLES 6
#define WW1_VEHICLE_SIZE 28
int ww1ExeVehicles(const char *path, uint8_t out[WW1_VEHICLES * WW1_VEHICLE_SIZE]);
/* Bio-upgrade prices (kind 0-4: Strength, Stealth, Vision, Speed, Resilience) and treatment a point, by race. */
/* The computer player's tables (docs/computer-ww1.md): each handler kind's weight for its 39 actions
 * (0x4b7d3c), which action opens which by race (0x4b821c), and what it reckons a training costs by the
 * group trained into, 1 up, and race (0x4b61fc). */
int ww1ExeAi(const char *path, int32_t weight[8][39], uint8_t unlock[4][39][39], uint16_t cost[13][4]);
int ww1ExeBioPrices(const char *path, uint16_t bio[5][4], uint16_t treat[4]);
#define WW1_TIMES 12
int ww1ExeTimes(const char *path, uint16_t t[WW1_TIMES]);

#define WW1_OBJECTIVES     40              /* 10 per race: missions 1-7, then the 3 built-in scenarios */
#define WW1_OBJECTIVE_SIZE 42
/* The campaign objectives (docs/formats.md "Campaign objectives"); same returns. */
int ww1ExeObjectives(const char *path, uint8_t out[WW1_OBJECTIVES * WW1_OBJECTIVE_SIZE]);
/* A campaign map's starting resources and influence: race 0-3, map 0-9 (missions 1-7, then the
 * built-in scenarios). Player 1 from the per-race table, the computer players from the game's
 * list by mission; others 0. Same returns. */
int ww1ExeCampaignStart(const char *path, int race, int map, long resources[9], long influence[9]);
/* 0x4b2774: the game's mission number (LEVELS.DAT slot + 1) of each race's maps 0-9. */
int ww1ExeMissionIds(const char *path, int id[4][10]);
/* 0x4b7748: the 35 areas (x0, y0, x1, y1) of the credits' closing picture, one per name. */
int ww1ExeTeam(const char *path, short rect[35][4]);
/* Spells (docs/formats.md "Spells"): who may learn what, per race 6 records of 9 bytes (u32
 * discoveries needed, u16 the spell's job number 29-48 = spell 0-19, the bit it sets in the unit's
 * learned spells, 1 = advanced mages only, the full mana a unit needs), and per spell 18 bytes
 * (u16 job number, +6 mana cost, +7 range in squares (signed: -1 the caster's own reach, -64 any),
 * +8 u16 how long it lasts, in steps, ...). Same returns. */
#define WW1_LEARN_SIZE (4 * 6 * 9)
#define WW1_SPELL_SIZE (20 * 18)
int ww1ExeSpells(const char *path, uint8_t learn[WW1_LEARN_SIZE], uint8_t spell[WW1_SPELL_SIZE]);
#endif
