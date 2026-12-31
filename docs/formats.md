# War Wind data formats (our notes)

All integers little-endian. Both games share these formats.

## RES archive
- u32 count, then count+1 u32 offsets from the start of the file. The last offset is not
  reliable: treat the file end as the end of the last entry.
- No names or types: an entry's kind is told from its first bytes (`D3GR`, `RIFF`, CR LF = removed).

| file | War Wind | War Wind II |
|---|---|---|
| RES.000 | 1646 small entries (strings, tables) | 2938 |
| RES.001 | sprites + 2 palettes | sprites + palettes (incl. `x002` family) |
| RES.002 | 493 WAV effects | 1041 WAV |
| RES.003 | 17 long WAV (speech/music) | 29 |
| RES.004 | interface pictures + 10 palettes | interface + 5 palettes |
| RES.005/.008 | (editor only) | more sprites |

## D3GR (sprites, tiles, cursors, fonts, pictures, palettes)
**No D3GR frame is compressed.** Every frame in all six archives that hold D3GR (WW1 RES.001/.004,
WW2 RES.001/.004/.005/.008) is exactly 16 + w*h bytes. The flag word says what the entry is, not
how it is packed.

| off | size | field |
|---|---|---|
| 0 | 4 | `D3GR` |
| 4 | 1 | low nibble: format version, 1 or 2 (WW2 uses both). Bit 0x10: glyph set (font) |
| 5 | 1 | kind bits: 0x80, 0x20 palette, 0x10 cursor; 0x00 plain (see below) |
| 6 | 2 | 0 |
| 8 | 4 | start of frame data (offsets in the frame table count from here) |
| 12 | 4 | palette, offset from byte 4 (so the colours start at value + 4); 0 = none |
| 16 | 4 | cursors (kind 0x10): offset of the hotspot table, which follows the frame table; else 0 |
| 20 | 4 | 0 in every file |
| 24 | 2 | frame count |
| 26 | 2 | version 1: 0. Version 2: a width >= the widest frame (often 320 or 640); likely the canvas the frame offsets refer to |
| 28 | 4 x n | frame offsets |
| ... | 2 x n | cursors only: hotspot x, y (one byte each) per frame |

Kind byte (byte 5):
- 0x20: carries a palette. With 0 frames it is a bare palette (800 bytes: 32 header + 768);
  with one 640x480 frame it is a picture with its own palette.
- 0x10: mouse cursor, with the hotspot table.
- 0x80: WW1 terrain tile sets (48x48 tiles, 4 or 64 per set) and creature/unit animation sets.
- 0x00: buildings (a few frames each), single objects, full-screen pictures (RES.004), interface parts.
- What 0x80 means for the engine is still open: both tiles and units have it, and it doesn't
  change the pixel data. Possibly "use the shared world palette" or "has team colours"; check in game.

Version 2 changes nothing in the frame data; it adds the width at +26. Fonts are byte 4 = 0x11 (WW1)
/ 0x12 (WW2): 260 glyphs, many empty.

Frame: u32 size (= 16 + w*h), u32 1 for an empty frame (0x0) or 2 for a frame with pixels, s16 x,
s16 y, u16 height, u16 width, then w*h bytes, rows top to bottom. x,y place the frame: unit and
building frames carry values around (140, 80), terrain tiles and pictures 0,0.

**Colour 0 is transparent** (unit and building frames are framed by 0; terrain tiles don't use it).
The most common opaque index is black (112 in WW1, 144 in WW2), probably outline and shadow.

### Palettes
256 colours x 3 bytes, 6 bits each (0..63). Colours 0-9 and 246-255 are the 20 Windows system
colours in the main game palette. On screen the game uses value x 4 (63 shows as 252, not 255):
measured on 234 colour components of a screenshot, all exact.

| where | entries | use (found by rendering) |
|---|---|---|
| WW1 RES.001 | 0, 1 | 0 = the game world: terrain, units, buildings. 1 = the main menu (RES.004 picture 5), checked pixel for pixel against the running game |
| WW1 RES.004 | 15-18 | pictures 19-22, in order |
| WW1 RES.004 | 23-26 | pictures 27-30, in order; also the four colour schemes of the in-game screens (e.g. picture 60), so probably one per race |
| WW1 RES.004 | 90 | pictures 91-92 (ordering information) |
| WW1 RES.004 | 93 | open (not the main menu's, although picture 5 looks closest under it) |
| WW2 RES.001 | 0, 1, 2 | 0 = the game world (also right for version-2 sprites); 1 like WW1's 1; 2 (the only 0x2002) looks like a scrambled order, maybe a remap table |
| WW2 RES.001 | 888-891 | pictures with their own palette (kind 0x20, one frame) |
| WW2 RES.004 | 16-31 | likewise, version 2 |

The archives don't say which palette goes with which picture. Still to do: RES.004 pictures 0-14
and 31-89, and the WW2 interface.

`d3grdump RES PALRES PALENTRY OUTDIR [ENTRY...]` writes PNG sheets (OUTDIR `-` = summary only).

## RES.000 (text)
Almost every entry is a NUL-terminated string: command names with the hotkey in angle brackets
(`<W>ork land`), messages with printf fields (`%s is building a Garage`), unit and building names,
briefings, mission objectives, place names, credits, tips. Help pages use byte 0x01 as line break,
`[Topic^N]` for links and `[^pN]` for a picture. No unit statistics (costs, hit points) are in it.

The last entries are reference lists, ended by the string `(EOS)`. Each item is a u32:
0x80000000 | archive << 16 | entry. In WW1, entry 1643 lists RES.000 strings from 1406 on (the
help pages) and 1644 lists RES.004 pictures from 31 on (probably what `[^pN]` indexes).
WW1 has 1646 entries, WW2 2938, laid out the same way.

## Levels (.LVL, and SCENARIO/LEVELS.DAT)
`LEVELS.DAT` uses the RES layout (count, offsets) and holds the 40 single-player maps in 75 slots;
unused slots hold the 7-byte text `EMPTY` CR LF. NETWORK/*.LVL are the multiplayer maps, set up by
the `TAGnn.WSC` files (below). Campaign order: see Campaigns.

A level: `WARMAP`, u32 version (1), then nine blocks, each u32 record size, u32 record count,
then size x count bytes. In WW1 every map is 170998 bytes:

| block | size x count | contents |
|---|---|---|
| 0 | 1 x 8 | base terrain sets used by this map (numbers into the 4-tile sets) |
| 1 | 1 x 8 | transition sets used (numbers into the 64-tile sets) |
| 2 | 2 x 9216 | 96 x 96 cells, rows top to bottom |
| 3 | 2 x 36864 | 192 x 192 squares of 24 pixels: what each square is, and which object stands on it (below) |
| 4 | 32 x 2048 | placed objects (below) |
| 5 | 40 x 255 | per-unit extra data: +0 object slot of the unit, +16 a value (90 in LEVEL50: hit points?) |
| 6 | 6 x 50 | per-building extra data: u16 object slot, u16 value (150, 50: hit points or stock?) |
| 7 | 27 x 100 | per-vehicle extra data: +0 u16 object slot of a class-3 object (a vehicle), rest mostly zero (+21 = 1 on some: cargo?). Checked on all 28 campaign maps: every record points at a vehicle, e.g. the truck of Eaggra mission 5 ("get the truck bearing the monument ..."). Not objectives |
| 8 | 4 x 1 | the mission's designated location, x, y in 24-pixel squares; 200, 200 = none. Set exactly on the campaign maps whose objective names a place (Tha'Roon 4 and 6, Obblinox 4 and 7, Eaggra 2, 5 and 7, Shama'Li 3-7; the escort scenarios too). Not yet checked in-game |

Cell (u16): bits 15-12 = transition index into block 1 (15 = no transition), bits 11-6 = frame in
that transition set, bits 5-0 = base tile b: set block0[b >> 2], frame b & 3 (the four frames are
variants; maps alternate them in a checkerboard).

Terrain sets in WW1 RES.001: entries 3-12 are the ten 4-tile base sets (five terrains, each in a
dark and a light version: dirt, purple ground, ice, cratered dirt, swirled ground, water); entries
13-24 the twelve 64-tile transition sets (shores, ridges, pit edges). Transition frames are cropped:
x,y in the frame header place them inside the 48 x 48 cell, and colour 0 lets the base show
through. The editor's own RES.005 has these sets plus extra ones (18 base, 21 transition) that no
shipped WW1 map uses.

### Squares (block 3)
One u16 per 24-pixel square, rows top to bottom. Bits 10-0 = the block-4 object slot standing on
the square (0 = none; units fill their one square, road pieces theirs). Bits 15-11 = the square's
type:

| type | meaning |
|---|---|
| 0-26 | a plant: drawn with frame `type` of the plant set, anchored like an object at the square |
| 27 | never used |
| 28 | a ridge: not walked over (WW.EXE 0x425568; seen as the ridge lines on Tha'Roon 2) |
| 29 | the band along water |
| 30 | water |
| 31 | plain ground |

What a walker may stand on (WW.EXE 0x425568): not types 6, 7, 12-27, 28, nor water without a bridge; a building may only be placed on types 31, 4, 5, 10 and 11 (0x44c4.., the test before 0x44c674).

Plants have no object record; the grid is the only place they are. Frames 6-11 are the rock
crystals workers mine (seen: Work land on blue pods); 0-5 are taken to be the forest. RES.001 set
225 frame 0 (32x32, offset 0,0) is a load of resources in a worker's inventory slot, drawn at
594,302 for the first load and 594,340 for the second (seen on an Initiate carrying two). WW1 RES.001 entries 178, 179
and 180 are three plant sets of 27 frames (0-2 three plant forms, repeated as 3-5; 6-11 blue pods
and debris; 12-26 red stumps and rocks). They differ in colours per frame; all four first missions use 178
(179 shares frames 0, 2, 3, 5-11 with it; 180 differs). What 179 and 180 are for is open. Checked in the running game: every visible pixel of three
plants matched.

The record counts match the editor's limits ("out of unit / structure / vehicle space"): 255 units,
50 structures, 100 records in block 7 (vehicles?).

### Objects (block 4)
32-byte records, all zero = free slot:

| off | size | field |
|---|---|---|
| 0 | 1 | subtype within the class (unit type, building type, feature kind) |
| 1 | 1 | class (table below) |
| 2 | 2 | serial number within the class |
| 4 | 2 | x, in half cells (24 pixels) |
| 6 | 2 | y |
| 8 | 2 | frame (piece shape for walls, roads and bridges; variant for features) |
| 10 | 4 | sprite reference: 0x80000000 \| archive << 16 \| entry, as in RES.000 |
| 24 | 1 | owner as stored: 0 = creatures (wildlife) and objects nobody owns, 1 = the human player (in campaigns always the campaign's race), 2-4 players 2-4, **9-12 players 5-8, 5-8 the non-player sides 9-12**; 90-97 hero places. WW.EXE swaps 5-8 and 9-12 as it loads a map (its table at 0x4b48c8, in every game mode), and only owners 1-8 count as players there. Campaign missions give starting resources only to players 2-5, so the file's owner 9 (common there) is player 5. The sides 9-12 hold the slaves of Eaggra 4, free heroes and mercenaries, and a town on Obblinox 6; WW.EXE's target test (0x45d39c) never lets anyone target a unit of sides 9-12, and lets a player's unit leave another player's alone when that player is on its own alliance list (one way: the list of the one acting). They are won over by walking up to them (WW.EXE 0x429248, each frame): a unit or vehicle of side 9 or 10 (leaders aside) with a unit of the player at the machine on any of the 3 x 3 squares around it, or a building of sides 9-12 with one on a square around its footprint, is handed to that player (network message 0x6c, which also hands over buildings and vehicles). That frees Eaggra 4's slaves (side 10). Only the player at the machine does it, not computer players; units of sides 11-12 are not won over. Whether sides 9-12 attack anyone, and any economy for them, is still open. Found by the bot: "Bring it On!" counted as won at once while players 5-8 were read as sides |
| others | | 0 so far |

A sprite is drawn with its top-left at (x*24 + frame.x - 147, y*24 + frame.y - 88): the frame
offsets are relative to an anchor at (147, 88). Measured in the running game (campaign map 0), pixel
exact for units and plants.

The sprite reference names the editor's picture, not necessarily the game's. Most WW1 maps refer
to archive 5, the map editor's own RES.005; the others to archive 1, with entry numbers that fit
the game's RES.001 for buildings and units but point at cursors and markers for other classes (an
older RES.001 numbering, it seems). The game picks sprites by class and subtype. Measured in the
running game on mission 1 of all four campaigns (every visible pixel of the sprite matched):

| class | subtype -> WW1 RES.001 entry |
|---|---|
| 0 | not drawn at all: markers (subtype 3 fills whole areas, about 1000 records on the campaign maps) |
| 1 buildings | 112 + subtype (measured 18, 20), frame 1 = the finished building (frame 0 is a foundation) |
| 2 Tha'Roon | 12 -> 40, 15 -> 42, 16 -> 43, 18 -> 44 |
| 2 Obblinox | 22 -> 46, 23 -> 47, 25 -> 48, 27 -> 49, 28 -> 50 |
| 2 Eaggra | 32 -> 52, 33 -> 53 |
| 2 Shama'Li | 42 -> 58, 43 -> 59, 46 -> 61 |
| 2 other | 57 -> 69 |
| 5 roads | 3 -> 264, 4 -> 265 (pixel-identical to the editor's 211, 212) |

Unit subtypes, named by placing every unit of the map editor's lists on an empty map and saving
it (the records come out in placement order; MAPEDIT.EXE, run under Wine):

| position in block | role | Tha'Roon | Obblinox | Eaggra | Shama'Li |
|---|---|---|---|---|---|
| 0 | clan leader | 12 Minister | 22 War General | 32 Prime Maker | 42 Shadow Dancer |
| 1 | worker | 13 Servant | 23 Worker | 33 Scrub | 43 Initiate |
| 2 | advanced worker | 14 Architect | 24 Engineer | 34 Artisan | 44 Designer |
| 3 | mercenary | 15 Rover | 25 Biker | 35 Weed | 45 Cavalier |
| 4 | scout | 16 Rogue | 26 Agent | 36 Scout | 46 Disciple |
| 5 | advanced scout | 17 Assassin | 27 Spy | 37 Ranger | 47 Grand Master |
| 6 | warrior | 18 Executioner | 28 Veteran | 38 Squire | 48 Defender |
| 7 | advanced warrior | 19 Destroyer | 29 Captain | 39 Knight | 49 Templar |
| 8 | mage | 20 Psychic | 30 Sorcerer | 40 Druid | 50 Shaman |
| 9 | advanced mage | 21 Psionic | 31 Warlock | 41 Arch Druid | 51 Guru |
| - | war machine | 67 Jump Troop | 68 Colossus | 69 Grenadier | 70 Elemental |

Creatures are subtypes 0-11 in the editor's order: 0 Bonca, 1 Fledgling, 2 Counten., 3 Dinge
Vermin, 4 Foul Fess (one placement failed; 4 is inferred from the order), 5 Ionic Brakus, 6 Mon.
Harth, 7 Rubble F., 8 Ruin Smoke, 9 Retch Cloud, 10 Slinck Weed, 11 Snipethorn. 52-66 are probably
the heroes (the editor's Heroes lists, not yet placed). The editor's sprite for a unit is RES.005
entry 90 + subtype.

So unit subtypes come in blocks of ten per race (Tha'Roon 12-21, Obblinox 22-31, Eaggra 32-41,
Shama'Li 42-51) and each race has six sprite sets (40-45, 46-51, 52-57, 58-63). Within a race the
same positions map the same way in every race measured so far: 0 -> 0, 1 -> 1, 3 -> 2, 4 and 5 ->
3, 6 -> 4; positions 2, 7-9 not seen yet. The frame shown (facing, animation) is not stored in the
map: for 23 measured units the object record's frame field is 0 and the block-5 record holds only
the object slot and 90 at +16, whatever frame the game showed (1, 2, 4, 5, 6, 9, 13, 16, 17, 18). The
game picks it at start.

RES.001 layout around the units: entries 28-39 creatures, 40-63 the four races' units (six each),
64-81 special units and heroes, 82-105 the same shapes as 40-63 in other colours; 112-135 are
4-frame building sets, repeated as 140-163 in other colours. 164-167: one picture each, the rubble of a fallen
building by its shape (3x3 homes, 3x4 long buildings, 4x4 courthouses, 5x4 inns); the engine draws
a ruin with them (not yet looked at on screen).
(Entry 170 is a boat, not a plant; the class 0 row below was a guess from the map reference.)

The editor's sprite for each class:

| class | meaning (by its pictures) | editor RES.005 sprite | game RES.001 match (same frames) |
|---|---|---|---|
| 0 | sub 3: small ground plants (sub 0, 1: no sprite, markers?) | (game ref 170) | 170 |
| 1 | buildings, subtype = building type | 172 + type | 153 + type (refs) |
| 2 | units and creatures, subtype = unit type; 254 = start position | thumbnails 90-160; 216 | 73... (refs) |
| 3 | vehicles | 167 + type | frames of 172 |
| 4 | bridge pieces: frames 0-2 vertical start/middle/end, 3-5 horizontal | 214 | 175 |
| 5 | walls and roads, frame = piece shape: 0 land mine, 1 solid wall, 2 offensive wall, 3 rock road, 4 paved road, 5 ? (WW.EXE's price code) | 208 + type | 59, 183, 182, 264, 265, 170 |
| 6 | items, frame = kind - 3 (see Items) | 207 | 226 |
| 8 | ? (two campaign maps) | 165, 166 | 106, 107 |

`maprender MAP RES001 OUT.png [SHRINK [EDITORRES005]]` draws a map (MAP = file.LVL or
LEVELS.DAT:N): terrain, and with the editor's RES.005 the objects too, using the editor's sprites
for classes 3-6. All 146 WW1 maps render.

## Multiplayer scenarios (NETWORK/TAGnn.WSC)
INI text, CR LF. Not a script: the settings the scenario editor (SCNEDIT.EXE) writes; its tabs
are the sections. Option names below are read off the editor's lists, in list order (value =
position), and agree with the scenario descriptions.

| section | keys | values |
|---|---|---|
| General | GameType | 0 Free for All, 1 Rabbit, 2 Us vs. Them, 3 Seven vs. Computer, 4 Battle Royal, 5 Scavenger Hunt, 6 Escort (the game's "Show Me" list) |
| | Author, Title, Description | text |
| | Victory | 0 Destroy leaders, 1 Destroy all units, 2 Get hunt items, 3 Player 1 exits map, 4 Any player exits map |
| | Duration | minutes, 0 = no limit (only the Rabbit games set it, to 30) |
| | MapPath | `DATA\NETWORK\LEVELnn.LVL`; several scenarios share a map |
| Players | Name1-8 | slot names |
| | Type1-8 | 0 Closed, 1 Human, 2 Computer, 3 Either |
| | Race1-8 | 0 Tha'Roon, 1 Obblinox, 2 Eaggra, 3 Shama'Li, 4 Any (the map's) |

In a scenario game (not the campaign) WW.EXE turns every unit and building of players 1-8 into its
owner's race's own as the map loads: a unit of group 1-10 (the unit table's byte +0) becomes
race x 10 + 11 + group, one of group 13 (Jump Troop, Colossus, Grenadier, Elemental) becomes 67 +
race, groups 11 and 12 (heroes, mercenaries) stay; a building becomes race x 6 + its role (the byte
at 0x4b5e4c + 24 x type). The race is the scenario's, or with 4 the player's own. So a map's unit
types only matter by rank: the editor's Obblinox Biker is a Shama'Li Cavalier for a Shama'Li
player. The engine does the same (worldRaceSwap).
| Alliances | Player1-8 | bit mask of the players on this one's side, its own bit included (14 = players 2-4) |
| Resources | Player1-8 | starting resources |
| Influences | Player1-8 | starting influence |
| AI | Production1-8 | 0 Balanced, 1 Warriors, 2 Stealth, 3 Magic |
| | Stance1-8 | 0 Passive, 1 Defensive, 2 Active, 3 Aggressive |

The race order is the order of the unit subtype blocks (Tha'Roon 12-21 ... Shama'Li 42-51).
WW1 ships 39 scenarios (one, TAG33, has no [AI] section).

## Campaigns (WW1)
Each race has seven campaign missions and three built-in scenarios (the race menu's "Load a
built-in scenario"), all in SCENARIO/LEVELS.DAT. Race order as everywhere: Tha'Roon, Obblinox,
Eaggra, Shama'Li.

| race | missions 1-7 (slots) | built-in scenarios (slots) |
|---|---|---|
| Tha'Roon | 0-6 | 54, 60, 65 |
| Obblinox | 7-13 | 58, 63, 74 |
| Eaggra | 14-20 | 55, 69, 71 |
| Shama'Li | 21-27 | 51, 62, 72 |

Briefing and objective text are RES.000 strings 1179-1258: for race r (0-3) and map k (0-6 the
missions, 7-9 the scenarios in slot order) the briefing is 1179 + 20r + 2k and the objective the
string after it. Checked: mission 1 of each race was found in-game on these slots; player 1's
units on every map are of the race, and the objectives name exactly the races the maps' other
players have (Tha'Roon mission 3, "defeat all Shama' Li warriors": slot 2's enemies are Shama'Li;
scenario "defeat all Eaggra, Obblinox, and Shama' Li forces": slot 54 has exactly those three).
Players numbered 90-97 on some maps own units of player 1's race; meaning open.

### Campaign objectives and setup (WW.EXE, found by reading the game's code)
No WSC file exists for campaign maps; their setup and objectives are tables in WW.EXE's data
section (GOG build; addresses are the data section's, file offset = address - 0x4b0000 +
0x91000). Every map of a race has an index k: 0-6 the missions, 7-9 the built-in scenarios in
slot order (the same order as the briefings).

- 0x4b2774, 4 x 11 int32: the game's mission number, = LEVELS.DAT slot + 1 (Tha'Roon 1-7, 55,
  61, 66, -1). Hard-coded rules test it (below).
- 0x4b2824, 4 x 10 int32: player 1's starting resources (Tha'Roon 1: 0, as seen; Tha'Roon 2:
  5000). 0x4b28c4, 4 x 10: player 1's influence, set only at the first mission of a campaign
  (it carries on after that) and in other game modes.
- 0x4b2964: records {mission number, player 2-5, resources, influence}, int32 each, ending at
  mission number 0: the computer players' starting amounts (mostly 0).
- 0x4b66f4, 4 x 10 records of 42 bytes: the objective. All fields that are set must hold at
  once; the game tests them every 160 steps:

| off | size | meaning |
|---|---|---|
| 0 | u32 | resources in the courthouse at least this (Eaggra 3: 10000; on hand, not gathered) |
| 4 | 6 x u8 | finished buildings by role (Courthouse, Inn, Home, War college, Tech, Arcanery) |
| 10 | 3 x u8 | races (0-3) with no unit left among players 1-8 other than the human; 255 none. Units inside vehicles count; heroes count as their race |
| 13 | 10 x u8 | own units of each rank 1-10 of the leader's race (Obblinox 1: 2 Veterans, rank 7) |
| 23 | 3 x (u8 class, u8 type) | objects that must be gone, whoever owns them (2, 22: the Obblinox leader); 255 none |
| 29 | u8 | 1: the leader within 2 squares of the designated location (block 8) |
| 30 | u8 | gather: kind of object (2 unit, 3 vehicle, 5 or 6 item), 255 none |
| 31 | u8 | its type (unit 7 the Rubble Fiend, 64 Adonna, 65 the Druid; vehicle 4 the truck; items 7 tablets, 8 document or scroll, 10 bomb, 11 crates or supplies) |
| 32, 34 | u8, u8 | near an object of this class and type (1, 25: the weapons depot), 255 none |
| 36 | u8 | how many (Eaggra 2: 10 crates) |
| 37 | u8 | 1: near the designated location instead |
| 38 | u8 | within this many squares |
| 39 | u8 | lost when more own units than this are lost (Obblinox 4: 3), 255 none |
| 40 | u8 | race whose units must not leave over the map's edge (lost if one does), 255 none |
| 41 | u8 | not 255: every enslaved unit (owner 9 or 10) freed |

Hard-coded on top, by mission number: 1 (Tha'Roon 1) an Eaggra over the edge costs 200
influence instead of the mission; 28 (Shama'Li 7) exactly nine Gurus (type 51) on squares
x 62-70, y 29-37; 7 (Tha'Roon 7) two further checks not yet read. When a unit dies: the Rubble
Fiend (type 7) in mission 4, the Druid (65) in 25, Adonna (64) in 24, 52 and 75, the Prime
Minister (54) in 66, the truck in 19 lose the mission; the Prime Minister's death in 7 wins it.
The end screen's font is RES.001 231 + 4 x race.

Research (code at 0x4500b0, 0x4506a0, 0x4305d0): each clan has 18 discoveries, a bit each
(player record +0x90); their names are RES.000 674 + 18 x race + bit ("Assassin Researched"...).
Tha'Roon: 0 Assassin, 1 Destroyer, 2 Psionic, 3 Mine, 4 Barge, 5 Cruiser, 6-10 spells
(Clairvoyance, Mental Blast, Compulsive Fear, Mind Shield, Command Voice), 11-15 bio-upgrades
(Resilience, Stealth, Vision, Strength, Speed), 16 Jump Troop, 17 Drones. Obblinox: 0 Arcanery
(lets the Cathedral be built), 1 Spy, 2 Warlock, 3 Barge, 4 Cruiser, 5-8 spells, 9-13
bio-upgrades, 14 Colossus, 15 Drones. Eaggra: 0 Knight, 1 Arch Druid, 2 Cruiser, 3-8 spells,
9-13 bio-upgrades, 14 Grenadier, 15 Drones. Shama'Li: 0 Grand Master, 1 Defender, 2 Templar, 3
Mine, 4 Barge, 5 Cruiser, 6 Bridge, 7 Vision Quest, 8 Summon, 9-13 bio-upgrades, 14 Elemental,
15 Drones. Which are open depends on race, the building's role (3 war college, 4 technical
facility, 5 arcanery), the researching unit's rank (byte 0 of its unit record, 1-10), what is
already found, which research buildings the clan has (player +0x3f/+0x40/+0x41) and, in a
campaign, the mission (mission 1 shuts several; Shama'Li 2 has no bio-upgrades); the engine's
sim.c has the full rules. A research needs 2500 influence and costs it plus a price by building
role and race (0x4b61ac: war college 1000/2000/1500/2000, technical 1000/1500/2000/1500,
arcanery 1500/2000/1500/1000 for Tha'Roon/Obblinox/Eaggra/Shama'Li); one open discovery is held
back per research already under way. When it finishes, the 32 bit numbers are shuffled with
rand() and the first open one is found; if none is open by then, the influence (capped at 5000)
and the price are paid back. Nothing is kept from one campaign mission to the next: the
mission's start (0x41ff67, which takes the map from the table at 0x4b2774 by race and mission)
calls 0x41f64c, which zeroes every player's discoveries (+0x90 of the records at 0x5440f8 +
0x101 x player) with the rest of the record. A unit from the Hall keeps the spells it knows.
A player's own lists of who researches what and where (Steam, 2026-12) were compared line by
line with this routine on 2026-12-31: Tha'Roon, Obblinox and Eaggra agree. Shama'Li differ in
two lines, and ours follows the code: the player has the worker researching warriors at the war
college, the code gives the Defender (discovery 1) to ranks 2 and 3 at the building of role 5;
the player says Shama'Li cannot research mines, the code gives the Mine (discovery 3) to an
advanced worker at the building of role 3. Neither was tried in the running game.

Spells (tables at 0x4b6310 and 0x4b63e8, code at 0x455674, 0x455a1c, 0x451768 and the
handlers each spell record points at): spells are numbered 0-19 in the order of their commands
(RES.000 command 42 + spell: Clairvoyance, Mental Blast, Compulsive Fear, Mind Shield, Command
Voice, Fiery Bolt, Crumbling, Blood Boil, Phantasm, Land Vision, Ground Friend, Tree Growth,
Regenerative Touch, Meteor Storm, Nature's Voice, Seer, Healing, Insight, Personal Vision Quest,
Summoning); their icons are frames 84 + 2 x spell of the icon sheet (RES.001 202). Each race has
six learn records of 9 bytes: the discoveries that open it (u32), the spell (as its job number,
29 + spell), the bit it sets in the unit's learned-spells byte, a flag for advanced mages only, and
the full mana a unit needs to learn it. A mage (rank 9) may learn the unflagged ones, an advanced
mage (rank 10) any. The Shama'Li records for Seer, Healing and Insight ask for discoveries 16-18,
which research never gives: they behave as known from the start (a fresh Shaman could learn Seer
and Healing in the game). Each spell has an 18-byte record: job number, +6 mana cost, +7 range in
squares (signed; -1 seems to mean the caster's own reach, -64 anywhere), +8 u16 duration, and
the addresses of its handlers. Mental Blast takes 12 hit points off its target; Fiery Bolt (range
7) takes 20 + rand() % 21 off every unit in the 5 x 5 squares round the spot, the caster's own
too; Healing gives back 10, up to the full, and costs nothing on a unit already full.
Clairvoyance and Seer (range -64) put an eye at the spot that shows the squares from (x - 10) / 2
to (x + 11) / 2 in two-square cells (22 x 22 squares) for the table's time x 16 steps, and
reveal stealthed units there. Crumbling (range 10) hits each building, wall or bridge with a
square in the 7 x 7 round the spot once, for 100 + rand() % 401. A unit is
made with half its full mana and gets 1 back every 28 game steps; an advanced mage is made knowing
two random spells of its race (from the first 5, 4, 6, 5 records by race). Learning sets the bit
when the learn job's animation ends; its price and time are not found in the code yet (measured
on Vision Quest: 150 and about 20 s). "Not enough mana to cast spell." is RES.000 988.

The other spells, from their handlers (the record's +4 byte flags advanced mages, +5 casting on
oneself; a unit-targeted spell's second handler picks the target, and none checks its owner).
Durations are the record's time x 16 game steps. A unit holds one spell effect at a time
(object +0x1b: 1 Mind Shield, 2 Blood Boil, 3 Land Vision, 4 Ground Friend, 5 Regenerative
Touch, 6 Vision Quest); a new one ends the old with its bonuses.
- Compulsive Fear (self): up to 4 units, anyone's, nearest first within 4 squares of the caster;
  each runs 3 squares straight away from it, then 3 squares at a time in random directions, until
  the time is up. Not the caster, not the dying or the already afraid.
- Mind Shield: a unit (or a vehicle or a finished building) is unseen by others than the caster's
  side; it ends when it strikes or shoots, or with the time. A unit under Vision Quest sees it.
- Command Voice: not on the Countenance, Foul Fess, Mondra'Harth, Ruin Smoke or Retch Cloud
  (RES.000 1038). The mana goes, and the unit joins the caster's side if rand() % 100 < 100 -
  its hit points / 2, else RES.000 945 "Attempt Failed."; the caster is stunned for 240 steps
  either way. No distance check was found beyond the record's range of 1 (the help says 3).
  The engine also stops every unit no longer hostile to the new member that was attacking it
  (ours, not read from WW.EXE: without it the escort that wore Tha'Roon 4's Rubble Fiend down
  went on hitting it after it had joined, and killed it).
- Blood Boil: not on a leader. +2 speed points, +3 armour, +10 damage a blow, half the delay
  between blows; the unit dies when it wears off.
- Phantasm (self): a creature of a kind the map has (WW.EXE lists up to 11 kinds at load, not
  those immune to Command Voice; none: the Bonca) appears by the caster, for its side, with an
  illusion flag: its blows do no damage and it is not counted. Clairvoyance and Seer destroy the
  illusions in their area. It has no time limit.
- Land Vision (self): sight a fixed 12, and it sees every stealth level.
- Ground Friend: a unit or a vehicle gets +2 speed points. Nothing else was found (the help's
  "crosses any terrain" is in no path check read).
- Tree Growth: the squares in the 5 x 5 round the spot whose plant frame is 2-5 (thinned forest),
  with no unit or building, become frame 0 or 1 (thick forest).
- Regenerative Touch: +1 hit point every 16 steps up to the full, for the time (the Plant rate).
- Meteor Storm: a block of h x w squares round the spot, h = one of 2, 3, 4, 5, 7, 9 at random and
  w the size from the other end of that list (2 x 9 .. 9 x 2). Each square burns for 96 steps
  and every 16 hits one thing on it, a unit first, then a vehicle, then a building, for 8-20 (armour
  off), credited to the caster; half the squares show RES.001 261. It takes its mana itself.
- Nature's Voice: a creature only. k = mana / 25 - 1, at most 3; 100 mana goes whatever the
  record says; the creature joins for good if rand() % 100 <= 30 k, else "Attempt Failed.".
- Insight (self, no mana): one random discovery its race may still make, from what the
  research buildings of roles 5, 4, 3 offer (the first that offers any, for every researching
  rank); then the caster dies. Nothing open: nothing happens.
- Personal Vision Quest: full hit points, sight +4, speed +2 points, shooters' range +4, +6
  damage a blow, +30 to hit, sees every stealth level and Mind Shields.
- Summoning (self): as Phantasm but a real creature, gone after the time.
Spell sounds are in the engine's table (main.c); Meteor Storm and Crumbling have none.

Buildings under attack (damage code at 0x45aa4c): a building's hit points are the u16 at the
game's building record + 1 (0x4b5e4d + 24 x type; the records the tools list start 4 bytes on, at
0x4b5e50, so their +21 is the next type's): Courthouse 1000, Inn 750, Home 400, war college,
technical facility and arcanery 550, the four others 150. When one falls its owner loses 5 x its
hit points of influence and the destroyer's clan gains 7 x (capped at 5000), as with units.
A fallen building is not removed: its owner becomes 0 and it stays, with no hit points, as a
ruin. Hit points change only through one routine (0x44c028); construction (0x42e9..) and repair
(0x42edd0) both call it with +2 a step of work, and a worker working on a ruin first makes it the
same role of its own race and its own. A building's look (0x44c208): whole above half its hit
points, damaged at half or less, ruined at 0; each building set has four frames, open and closed
whole (0, 1) and open and closed damaged (2, 3). The price of repair per point is the help's (2,
1, 1, 2 by race). A step of work: the routine ends by queueing the unit's next turn
(0x426ef8, a queue of unit, countdown, kind that flips a flag on the unit when the countdown
runs out) after max(1, time / 2 / hit points) ticks (0x42e984), where time is the u16 at
0x4b269e + 2 x the building's byte +16 (the byte read so far as "build time": 10 Courthouse, 9
Inn, 5 Home, 7 war college, 8 technical facility, 10 arcanery); the table holds 16, 80, 240 ...
1920 and is refilled at start from 0x4b268c divided by a factor, likely the game speed. For every
race building that gives 1 tick, so a step is the work swing plus a tick: about 0.35 s from the
Sanctuary's 500 steps in 180-195 s. The engine takes 10 steps of swing plus the delay (assumed);
the Shelter (200 steps, 89-94 s) and Hostel (375, 163-184 s) fit with the walk to the site, the
Temple (275 steps, 140-145 s seen) does not yet.
A building selected (a click on it with nothing else there) shows in the sidebar: its name
(RES.000 string 425 + building type), a picture from RES.001 set 207 + race in the portrait's
place, frame by role from a WW.EXE table (Courthouse 4, Inn 5, Home 0, war college 2, technical
facility 3, arcanery 1; seen for the Shama'Li Shelter, Temple and Hostel), and its hit points in
the unit's bar, blue; on the map a box round its picture.

Influence (player +0x34, 0-5000): a kill gives the killer's clan 7 x the victim's full life and
takes 5 x from the victim's clan (not below 0); buildings likewise with theirs. The leader turns
1000 resources into 1000. Campaigns set it at mission 1 (0x4b28c4) and carry it on; scenarios
give it in [Influences]. The leader's flag is the gauge: drawn at y = 70 - influence / 113.

Briefing screen (code at 0x46acd4 and the button table at 0x4b6f78, checked pixel for pixel
against Tha'Roon 1 and Obblinox 1): palette RES.004 entry 24 (the same for every race); the
race's kit RES.004 entry = race, frames 0 (the frame), 17 (the plain lower panel) and 41 (a plate
over a button the briefing does not use), each at its own position. The text box (x 20-618,
y 20-306) is tiled with 16x16 tiles from RES.001 197 + race: tiles 9, 10, 17, 18 picked by the C
library's rand() (s = s * 1103515245 + 12345, (s >> 16) & 0x7fff, % 4) seeded with 0x8000, row
by row from the top left, so the pattern never changes. Text: font RES.001 231 + 4 x race, from
x 26, y 26, lines 20 px apart; the briefing string is RES.000 1179 + 20 x race + 2 x mission,
with 0x01 for a line break and %s for the clan's name; its own gaps (two spaces after a full
stop, the indent before the name) are kept. Buttons (rectangles from the table): scroll arrow
446,342-480,376 (upper half up), Accept 509,402-555,448, Back 561,402-607,448. The arrow is kit
frame 34 at 444,340 when the text has more than 13 lines (35/36 while its half is pressed);
Accept and Back show kit frames 15 and 16 only while pressed, not under the mouse. The hint
under the box (RES.000 525 + the button's table number: 527 "Begin the scenario.") is in the
race's hint font at 26,313.

Mission restrictions (code, by race and mission 1-7): the game hides these buildings from the
Build row: Tha'Roon arcanery in 1-3 and everything in 6; Obblinox tech building in 1, arcanery in
1-3; Eaggra arcanery in 1 and 3, inn and war college in 1; Shama'Li war college and tech building
in 1. Training refuses the Architect (type 14) in Tha'Roon 2 and type 31 in Obblinox 3. The
research a building offers depends on race, building and the researching unit's rank; in
Shama'Li 2 the tech building leaves out one group of research (barge and bridge stay). Heroes:
a table at 0x4b6594 (14 records of 10 bytes: u16 hero type 52-65, u32 bit mask of mission
numbers, 4 bytes) says in which missions each hero may come to the inn. The
briefing (1179 + ...) uses 0x01 for a line break and %s for the clan name; its hints include
"Protect your Clan Leader. If your Clan Leader dies, the game is over."

## Computer sides in a mission (WW1, from WW.EXE's code)
The computer sides in a campaign mission are not run by a general plan. WW.EXE has one setup routine
(0x46060c) with a hand-written script per map, picked by the game's mission number (40 maps: the 28
campaign missions and 12 others). `tools/ww1scripts.py WW.EXE [MISSION...]` lists what each script
does. A script can do five things:

- **Set up a computer side**, with a mode and a flag byte. The mode chooses a row of 39 task weights
  (table at 0x4b7d3c, 39 dwords a row). Modes 0-3 have every weight at 0, so a side in those modes
  makes no plans of its own: no building, no training, no attack waves. Most campaign sides use
  them (mode 0 or 1 for 134 sides, 2 or 3 for 56). Modes 2 and 3 also give the side's leader a value
  (unit field 0x61 = 15); what it does is open. Modes 4-6 have weights and are used by 12 sides. The
  flag byte sets behaviour bits on the side's new units (bits 0x01 and 0x10 seen).
- **Gather a group:** a side's objects of a class (and a type, or any) inside a rectangle of squares.
- **Make a squad:** the group's units are told about each other (each unit keeps a list of its
  squad). When a unit picks a target on its own, the idle members of its squad join it: those
  within range, or all of them if the unit is aggressive (flag 0x400). 204 squads in all.
- **Set or clear unit flags on a group** (see below).
- **Make a trigger:** a record of a condition, an action, an argument list and a group, plus two
  flags: whether the record is dropped once it fires, and whether the group waits for it. Up to 50
  records; the game tests each one's condition and, when it holds, runs the action on every unit
  of the group. 61 triggers in all.

**Unit flags** (a unit's behaviour bits, dword at unit field 0x23):
- 0x100 passive: the unit does not look for targets on its own. Without it an idle unit attacks
  an enemy within its weapon's range plus 3 squares (0x472690 takes the larger of unit table byte
  13, the range, and a unit byte that spells raise; the engine uses the range). The idle routine
  runs for the units of every side, the person's too; its squad's idle members join. Seen in the
  original (Eaggra 1, a minute with no orders, 2026-12-13): the player's leader five squares from
  a passive Obblinox, and a side-10 Eaggra as near the leader, all stood; so in the engine idle
  units leave passive units alone and sides 9-12 start nothing (the code's reason not found:
  0x471f48 picks a candidate only if the attacker's or the target's player has flag 4 in its byte at
  0x544194 + (player - 1) x 0x101, which 0x41f4e8 sets for the persons of a network game; how
  campaigns set it is open).
- 0x400 aggressive: an idle unit goes hunting (toward enemies), and its squad answers it from
  anywhere.
- 0x2000 with 0x400: the hunt heads for the human player instead of roaming. Read in the idle
  routine (0x4771f4, 2026-12-13): an idle aggressive unit with no job is given an order (0x473f64)
  whose arguments are, with 0x2000, first the direction (one of 8, 0x427970) from the unit to an
  object of the human player (the object number at player record +1, records of 0x101 bytes from
  0x5441ac; probably its leader), then the unit and 1. So it walks in that direction and fights
  what it meets (the idle rule above), rather than being sent at a unit.
- 0x200 is set on groups in 28 places; what it does is open.

**Conditions** (table at 0x4b6dc4, numbers 1-11); each one, when it holds, also gives the group one
of the orders below toward a place it found:
1. a side has at least N objects of a class (and type): toward the last one counted.
2. a group member with no target has an enemy within its sight plus 5 squares: toward that enemy.
3. a group member is attacked, or an object on a list is damaged (a building below full hit points,
   a wall below 60): toward the attacker.
4. the group's first unit is down to half its hit points.
5. a countdown: true when its count reaches 0, which then reloads from a second number, so it
   repeats while the record stays.
6. a group member has object flag 0x20 (probably: seen by the human).
7. a unit of a given side stands on one of a list of squares.
8. one of the human's units has unit flag 0x800.
9, 10. never true.
11. a side's resources differ from the copy kept at 0x544128 (probably the amount it started with):
    true once that side has spent or earned anything.

**Actions** (table at 0x4b6e44): 2 orders each unit to a square, the way a player's click does;
4 makes each unit aggressive (and a squad of one if it had no squad); 9 sets or clears the given
unit flags, and clearing 0x100 also sets 0x400 and 0x2000 (wake up and hunt). Used: condition 1
with action 2 23 times, 5 with 2 10 times, 7 with 2 6 times, 5 with 4 4 times, 3 with 9 4 times,
and a few others.

**Orders** given by a condition (table at 0x4b6e04, numbers 1-8): each sets every group unit's order
list (unit object field 0x2d). 3 clears it; 1, 2 and 4-8 set lists built from the place found and
the record's arguments; the details are still open.

**In the engine** (engine/script.c, sim.c): each campaign mission's script is read out of WW.EXE
as the map loads, by stepping through that mission's part of the routine and noting its calls (the
same way as the tool). Sides it sets up in modes 0-3 get no computer player of ours; their units
follow the script: passive, aggressive and hunting bits, squads, and the triggers, tested every
step. Not modelled yet: conditions 4 (in no script) and 8 (unit flag 0x800 unknown), the order lists
beyond their first square, flag 0x200, the side flag byte, the hunt's walk toward the human player (our hunters
are sent at the nearest enemy, so a whole side's hunters arrive together where the original's
come a step at a time), the routine's common start is read too (it makes every
ownerless Ionic Brakus passive on every map). Assumed: a woken unit hunts the nearest enemy; an order "toward a place" attacks an
enemy within 3 squares of it, else walks there.

**Eaggra 1 as an example:** every Obblinox unit is made passive. They wake and hunt when one of
them is attacked, when one of their buildings or one of the map's walls is damaged (condition 3),
or when the human's resources change (condition 11), that is once the player starts working. So
the Obblinox beside the Eaggra leader at the start stand still, as the original shows; our engine,
which runs every computer side on its general plan, has them kill the leader within 15 seconds.

## War Wind II levels
Also `WARMAP`, u32 version 1, but laid out differently (the version does not tell the games
apart; `warmap2Is` checks for the cell block at 0x203). NETWORK/*.LVL (31 maps) and
SCENARIO/LEVELS/LEVELS.DAT (RES layout, 58 maps: 48 campaign maps and 10 tutorials, entries
48-57 titled "Tutorial 1"-"Tutorial 10") all have it.

| offset | contents |
|---|---|
| 0x00a | title, 64 bytes NUL-padded (empty on campaign maps) |
| 0x04a | description, 256 bytes |
| 0x14a | u32 game type: 0 Build Your Forces, 1 Battle Royal, 2 Team Up, 3 Computer Opponent, 4 Rabbit (the game's "Show Me" list; matches the descriptions) |
| 0x14e | u32 victory condition (values 0-2 seen) |
| 0x152 | three blocks, each a header (u32 1, u32 8) and a byte a player slot, as the game's reader names them (0x47e720): stance (bytes at 0x15a), production (0x16a) and type (0x17a). Type: 0 closed, 1 human, 2 computer, 3 either (all 0 on 47 of the 58 campaign maps). Stance is what the player's units start with and what a unit it hires is told (0x427630, 0x42f830): 0 Defensive, 1 Reactive, 2 Evasive, 3 Aggressive, the four buttons of a unit's plate; 0 on nearly every map. Production: 0 on all but two maps (0-3, as War Wind's balanced, warriors, stealth, magic) |
| 0x182 | four arrays of 8 x u32 without headers, one number a player slot, in the order the game's own reader and writer take them (0x47e720; its error messages name them): butanium (0x182), resources (0x1a2: 10 000-12 000 on most multiplayer maps, 1000 on Badlands, 0 to 25 000 in the campaign maps), influence (0x1c2, 0-5000) and supplies (0x1e2). The game reads and writes them but never uses them: what a player starts with is in its record after the object list (below); the editor's player screen shows the records and sets both. |
| 0x202 | u8 climate: 0 = RES.008 tile sets 0-2 (dirt), 1 = sets 3-5 (snow). Checked in-game on Badlands (1) |
| 0x203 | block (8, 1024): 32 x 32 cells of 96 x 96 pixels (the map is 3072 pixels square) |
| then | block (6, 16384): 128 x 128 squares of 24 pixels (the counterpart of WW1 block 3), below |
| then | the object list: a u32 (1 on all 89 maps), then for each object u32 size (644), that many bytes, and a u32: the object's number, rising down the list, which is what the squares it stands on hold. A size of 0 ends the list (what follows, starting 1024, 276480, is not decoded). Checked on all 89 maps: 12 900 of 13 400 units, vehicles and buildings stand on a square holding their number; the rest have another object's number or none there |

Cell (8 bytes): u16 frame, u16 set 0-2 (RES.008 entry 3 x climate + set), u16 0, u16 15. Over all
31 network maps the largest frame per set is 38, 35, 30, inside sets of 39, 36 and 32 frames.
The 96 x 96 tiles carry their own transitions (no overlay like WW1's).
WW2's palette 0 is RES.001 entry 0. The GOG copy of War Wind II runs in the same Wine prefix as
War Wind (GOG's ddraw wrapper, its intro is Smacker at 640x480).

Square (6 bytes): u16 the slot of the object standing on it (0 = none), u16 a feature frame,
u16 0. The feature is a plant, rock, tree or creek piece: that frame of RES.008 entry 6 + climate
(370 frames; 370 = no feature). These are the creeks and plants of the map, which the cells do not
carry.

Object record (644 bytes; u16 unless noted; most of the rest is game state, mostly zero in a map):

| offset | contents |
|---|---|
| +0 | 1 |
| +4 | subtype |
| +8 | class: 1 unit, 2 vehicle, 3 building, 4 (one sprite, RES.001 885), 6 ground feature (walls, pipes, dirt), 7 marker (RES.001 846, frame = subtype; the game draws nothing) |
| +12 | frame |
| +78 | byte, owner: player 1-8, 11 neutral (villages, creatures), 0 none (plants, walls; also 46 units on Badlands, not identified). On Badlands each of the three players has its buildings and exactly one unit (probably its leader) |
| +82, +84 | x, y in squares (24 pixels) |
| +90 | u32 flags: 0x20 inside something (a vehicle, a mount, a building); 0x80 on most units (not understood) |
| +190, +194, +198, +202 | a vehicle: the numbers of up to four units inside it (the driver first). They stand in the map on a square the vehicle covers and have 0x20 set at +90; the squares name the vehicle. A being: the same four numbers are what it carries (a load of resources is an item of type 14 with its worth; type 27 of the unit table says how many it holds) |
| +492 | a mount (unit type 24): the number of its rider, a unit of its own on the same square |
| +498 | a unit that belongs to a building (a townsperson to its hut, a guard to its tower): the building's number |
| +86 | sprite entry |
| +88 | 0x8000 + archive number: 1 = RES.001, 8 = RES.008 |
| +206 | hit points (units 25-200, buildings 250-1000, walls 30-75) |
| +238, +250, +254, +258, +314 | set on units and vehicles only; not player (checked), perhaps facing, AI group |
| +338 | a second flag word; bits 8, 0x10 and 0x20 follow the stance |
| +496 | units and vehicles: the stance, 0 aggressive, 1 defensive, 2 reactive, 3 evasive (see "Stances") |

Unlike WW1, every object names the sprite the game draws: checked in-game on Badlands, where the
buildings, the vehicle, the pipes, the dirt and the plants all match pixel for pixel outside the
fog (82 % of the unfogged view equal; the rest is fog edges). Drawing rules found there:

- A sprite standing at square (x, y) is drawn at (x * 24 + frame.x - 147, y * 24 + frame.y - 88),
  the same anchor as WW1. The one unit in view matched exactly at (149, 87) instead; with one
  sample it is open whether units carry a sub-square offset.
- Class 6 ground features are 24-pixel tiles drawn at x * 24 + frame.x, y * 24 + frame.y (no
  anchor). Square features are drawn 4 pixels left and 9 up of that.
- Buildings: frames 0-2 are the base (ruined, damaged, whole), frames 3-4 the roof (ruined, whole)
  drawn over it. Maps name base frame 2; the game also draws roof frame 4.
- Depth order: by square y, then x.
- Unit and vehicle sprites come in recoloured copies 208 entries apart (RES.001 entries 7... and
  215...: entries 11-14 and 219-222 are the same sets), so the entry also chooses the player
  colour. "One of Each" uses the first copy, Badlands the second.

Over all 89 maps (31 network, 58 in LEVELS.DAT), counted 2026-12-08:

- Units (class 1) and vehicles (class 2) share one list of types, 0-104 (93 of them used on the
  maps; the vehicles are 25, 26, 43, 44, 58-60, 78-81 and 103). Type t names RES.001 entry 7 + t,
  or the same 104 or 208 entries on (111 + t, 215 + t; a few 312 on): the recoloured copies.
- Buildings (class 3) have types 0-44: RES.001 entry 423 + t, or 45, 90 or 135 on (468, 513, 558).
- Owners seen: 0-4, 9, 10, 11, and 90-97 on units and vehicles (War Wind 1 used 90 + k for the
  Hall of Heroes' places; not checked here). No map has more than four players.
- Class 4 is always type 0 (517 objects), class 5 type 0 (44 objects, owners 1, 3 and 4), class 6
  types 16-32 (six of them), class 7 types 0-28 (things to carry: see "Things to carry" below).

The engine loads these maps (engine/world_ww2.c): each 96-pixel terrain picture is cut into four
of its 48-pixel cells, a square under a building is blocked (the square block names the object
on it), and nothing else about the ground is known yet: which plants, rocks and creek pieces
stop a unit, where there is water, what the walls of class 6 are.

### War Wind II's tables (WARWIND2.EXE)

Found 2026-12-08 by searching the program's data for the prices and hit points the help gives;
no code read. GOG build: the data section is at 0x4b3000 in memory, 0xb1600 in the file.
`tools/ww2tables.py DIR out/ww2-tables.md` prints both with names; `engine/ww2exe.c` reads them.

**Units, 0x4bc4d0: 104 records of 184 bytes (46 int32), one per map type** (RES.000 name
247 + type; the list starts with 12 creatures, then each side's units, the townspeople at 86-95,
and the mission characters). The game's code reads a type's record from 0x4bc4d0 + 184 x type
(the first note here had the table 8 bytes earlier, with every record's last two numbers as the
next one's first two). By int32 index:

| index | what |
|---|---|
| 0 | 1 a being, 2 a vehicle |
| 1 | hit points |
| 2 | how it moves, bits: 1 normal, 2 roadster, 4 off-road, 8 water, 16 burrows, 32 hovers, 64 ?, 128 flies |
| 3 | speed 0-7: the help's crawl ... fast (0 does not move, 1 crawl, 3 slow, 4 medium/slow, 5 medium, 6 medium/fast, 7 fast) |
| 4, 5, 6 | damage at range 1: lowest, highest, shots |
| 7, 8, 9 | damage beyond it: lowest, highest, shots |
| 10 | time between attacks: 14 rapid, 21 average, 32 slow, 47 very slow, 71 on what does not attack |
| 11 | reaction: 1 fast, 2 slow (0 and 3 occur) |
| 12 | aim, added to the chance to hit: -15 on the help's "inaccurate" units, 0, 200 on flame, laser and freeze attacks (never miss) |
| 13, 14 | range: farthest, nearest |
| 15, 16, 17, 18 | stealth, sight, armour, mana |
| 19, 20, 21 | price in resources, supplies, butanium |
| 23 | 1-7, rising with the unit's worth (not understood) |
| 24 | the type it is made from (a Farmer from townsperson 88, a Defender from Farmer 14), 0 none |
| 25 | a bit on each type that has to be researched before it can be made (the code at 0x426870 tests it against the player's discoveries), 0 on the rest |
| 26 | bits: the buildings a player needs to make it, tested by the same code: for each bit a standing building of one of the types named. 0x1: 5 or 6; 0x2: 7 or 8; 0x4: 15 or 16; 0x8: 16; 0x10: 22 or 23; 0x20: 27; 0x40: 23; 0x80: 37; 0x100: 32 or 33; 0x200: 36; 0x400: 39; 0x800: 38; 0x40000: 26; 0x80000: 28; 0x100000: 18. The bits 0x1000-0x20000 on the vehicles and towers are not tested there |
| 27 | how many things it carries: loads and items for a being, passengers for a vehicle |
| 30 | kind of attack: 9 hand-to-hand, 0 ballistic, 2 shotgun, 3 and 12 lob blast, 4 and 7 missile blast, 6 mental jolt, 8 flame, 10 freeze ray, 11 laser, 13 none |
| 31-42 | skills, -1 without: 31 animal handling, 32 bomb planting, 33 building, 34 construction, 35 destruction, 36 detection, 38 magic, 39 persuasion, 40 stealth (37, 41, 42 not understood) |
| 43 | squares a side: 1 or 2 (a 2 covers 2 x 2 squares from the one its record names) |
| 45 | flags: 0x20000 a humanoid (harder to hit), 0x40000 a machine (the Destruction skill multiplies damage to it), 0x80000 a plant (Grabby Briar, Slink Weed, Snipethorn, and the Eaggra: Prime Maker, Engineer, Ranger, Druid and the Eaggra townspeople), 0x10000000 on the creatures and a few more; the rest not understood |

Checked against the help's unit pages (docs/rules-ww2.md): hit points, mana, damage and shots,
range, sight, armour, carry, price and the skills agree for every unit looked at. A unit "with
potential" is a type of its own (two Farmers, two Engineers ...).

**In memory** the game keeps an object as the map has it less the first four bytes (640 bytes
at 0x5c8d60 + 640 x number: its code's offset + 4 is the map's), so what the code does with a
field says what the map's field is: +78 the owner, +186 whom it last fought, +206 hit points,
+246 its armour, +278 its Destruction skill, +338 status bits.

**An attack** (code at 0x4518d0, 0x450e40, 0x4260d0, 2026-12-08). The chance to hit starts at 65;
in a single-player game at a number by the difficulty setting instead, one list for the player's
units (0x4c3be0: 90, 78, 65, 65, 60, 55) and one for everyone else's (0x4c3bc8: 55, 65, 65, 65,
80, 90). Added: 15 at range 1, 15 from inside a tower (building types 4, 14, 25, 35), the
attacker's aim, 10 and 30 for two things not identified (a side's flag, a unit's status bit:
the help's War Song and Bionic Senses fit), less 30 for each of two shortages of the side (hunger
and fuel fit); by the target: less 10 and less 20 for two of its flags (the help's moving target
and stealth fit, which is which not known), 10 more for a vehicle, 10 less for a humanoid, 30
more for a building, less 30 for a flag of its side (the Travel Song fits). Never below 0. Then
it rolls once per shot (the close attack's shots at range 1 or for a hand-to-hand type, else the
far one's): under the chance, the damage is lowest + 1 .. highest, less the target's armour, not
below 0; the shots' sum is what the target loses. Before that the sum is halved for a lob at a
target with the 0x200000 flag, multiplied by the attacker's Destruction skill + 1 against a
building or a machine, and raised by several side and status flags not identified.

**Buildings, 0x4ca5c0: 45 records of 110 bytes** (RES.000 name 613 + type):

| offset | what |
|---|---|
| +0, +4 | int32: building types it needs or is the upgrade of (Sanctuary: 5 and 7), 0 none |
| +8 | int32 kind: 0 has a door, 1 and 2 have none |
| +12 | int32 hit points |
| +16, +18 | u16: the door's square inside the footprint (kind 0) |
| +20 | u16 height in squares |
| +24 | int32 width in squares |
| +32, +36, +40 | int32 price in resources, supplies and butanium. The game's own tests take +36 against the player's supplies, and only when the game is played with supplies (Corral, Kennels and Mash Facility 5, Laboratory 2); +40 is 0 on all. Starting a building takes the resources only (0x42ef70) |
| +74, +76 | u16 bit masks: +74 one bit each for 16 of the buildings (towers, Dish, Antenna, Uplink, Barracks ...), +76 several bits on the schools and workshops; meaning not known |
| +78 | int32: the building type it is made into (House of Justice: Sanctuary; Stronghold: Citadel; Headquarters: Base; College: Campus; Temple: Greater Temple; Academy: Arcanery; Garage: Bio-Wing; School of Growth: Corral), 0 none. +0 and +4 of the upgraded building are what it needs besides |
| +82, +86, +90 | int32: up to three unit types it trains (School of Growth: Defender, Ranger; Barracks: Grunt, Frogman; Arcanery: Exterminator, Alchemist, Psionic ...), 0 none |
| +48 | int32 5-10: how long it takes to build, as a place in the game's table of times at 0x4c609c (5: 45 s, 6: 60, 7: 75, 8: 90, 9: 105, 10: 120, if the game counts 16 steps a second; see the economy below); the building rules below say how) |
| +69 | byte: 1 on the buildings loads are brought to (the four town centres, the four they are made into, the Silo and the Warehouse) |
| the rest | not understood (+70 flags: 2048 on the eight town centres, +104 a number on the workshops) |

The sizes agree with the squares a building's number is written on in the maps (all of the
footprint but, where someone is inside, the door square). Armour is not in the fields found.

**Ground pieces and bridges.** A square's first number is the object covering it, so a piece
covering more than one square is named on each. Class 4 (type 0, 100 hit points) and class 5
(type 0, 200) are the bridge and the control bridge: each piece covers 2 x 2 squares, four in
five lie on water. Class 6 by type: 29 the defensive wall (75 hit points), 30 the offensive
wall (50), 31 and 32 the two roads (30; units stand on them), 16 and 18 the Trip Mine and
the Security Alarm ("Mines and alarms"). The engine makes a bridge's squares land, a defensive
wall's blocked ("Roads, walls and bridges").

**The ground** (read from the game's code, 2026-12-08: the function at 0x47c6e0 answers what
a square is). In memory the game keeps the terrain cells (frame, set) and the squares as the map
has them. For square x, y it takes the byte `table[set][frame * 16 + (y & 3) * 4 + (x & 3)]` of
the 96-pixel picture the square lies in: 0 nothing passes, 1 land, 2 water. The three tables are
at 0x4c70b8 (set 0, 39 pictures: 30-32 all water, 33-38 all land, 0-29 the shores between), 0x4c7328 (set 1, 36
pictures of land and 0) and 0x4c7568 (set 2, 32 pictures). Then, where that is not 0 and the
square has a feature frame under 370, the byte for that frame in the table at 0x4c77a8 decides:
0 and the square is blocked (rocks, trunks), 1 or 2 and it stays what it was (2, frames 172-183,
is not told apart yet). The same tables serve both climates. Against the 89 maps: every boat
stands on water, 10 792 of 10 832 land units on land, none on a blocked square.

### War Wind II's economy (read from WARWIND2.EXE's code, 2026-12-08)

**Time.** The game's timed actions take their length from a table at 0x4c60a0: 16, 80, 240, 480,
720, 960, 1200, 1440, 1680, 1920. Read as 16 steps a second that is 1, 5, 15, 30 ... 120 seconds,
and the 1200 is the help's "roughly 75 seconds" for a load of butanium: so the engine takes 16
steps for a second. Inferred, not measured in the running game.

**Trees** (0x408c90, 0x42fc60 order 11, 0x429780). The trees a load is cut from are the square
features with frames 0-8. Any being with a free place to carry (unit table 27) may cut. Cutting
takes 160 steps (half with the bit 0x40000000 in the player's flags, probably the Work Song). It
gives one load, an item of type 14 worth 100-200 for frames 0-2, 200-300 for 3-5 and 750-1250 for
6-8, and the tree becomes a stump: frame 25 + (x + y) mod 3. A unit with neither the building nor the
construction skill (33, 34) goes home with each load; one with either goes on to the next tree until all its places are
full. The Workbot (type 83) has an order of its own for butanium (0xf1, below).

**Stores** (0x492200, 0x42b9c0, 0x451d10, 0x493dc0). A load goes to the player's nearest standing
building with byte +69 set. There a load of resources is added to the player's if the sum stays
within what the stores hold, else it is not taken (the game drops it; the engine leaves it on the
unit). A town centre (types 1, 11, 22, 32) holds 20 000 resources, 50 supplies and 50 butanium; made
into the greater one (2, 12, 23, 33) 30 000, 100 and 100; a Silo or Warehouse (9, 20) 10 000, 50 and
50. Canisters and Butanium Tanks (items 0 and 15) brought in add butanium, Supplies (item 9)
supplies, each within its own limit. A Butanium Synthesizer or Refinery (19, 30) adds 7 to the
butanium a player gets each time; a Gardens, Food Synthesizer, Mess Hall or Farm (0, 10, 21, 31)
adds 5 to the supplies it makes. A unit that walks into another player's store without a load takes
100-199 of that player's resources out as a load. The player's record is 0x6e2 bytes at 0x8ee000 +
0x6e2 x player: +0x3d0 resources, +0x3d8 what the stores hold, +0x3dc and +0x3e0 supplies used and
made, +0x3e4 and +0x3e8 the supplies limit and stock, +0x3f4 butanium made each time, +0x3f8 and
+0x3fc the butanium limit and stock, +0x108 the side (4 the Descendants), +0x114 + 4 x type how many
of each building it has. The engine keeps resources and the limit, and counts the rest from what
stands and lives (next).

**Supplies and butanium** (0x46caf0, 0x46cb80, 0x46cc10; 0x425d20, 0x425de0; 0x478ed0). The main
loop settles butanium whenever the step counter divides by 1200 (75 s; the number at 0x4c6090),
supplies when it divides by 720 (45 s; 0x4c6088) and only where the game is played with "Use Food"
(a setting of the player's, off as the program comes; a saved game carries its own), and adds 5
influence to every player below 5000 every 16 steps. Settling is the same sum for both: the stock
gets what is made less what is used; a stock at or under the limit stops at the limit, one that is
already over it does not grow. Below nothing it becomes nothing and the player is marked: out of
butanium its influence is cut to 2500, out of supplies it is set to 0 and the player's songs end.
While a player is marked, each of its units that uses the thing hits 30 % less often (both attack
routines) and has 2 taken off its walking step (0x432a70).

- Butanium made: 7 a standing Butanium Synthesizer or Refinery (19, 30), and 7 a Workbot at work.
  The Workbot's order (0xf1) sends it to butanium of feature frames 252-254 (0x408cc0; a Synth may
  stand on 255 too). When one of the eight squares round it is such a square the 7 is added, and
  any other order takes it off again (0x426400). Used: the unit table's +116 for every unit: 1 or
  2 for all vehicles but one and for thirteen beings (the Workbot and other machines among them), 0
  for the other 67.
- Supplies made: 5 a standing Gardens, Food Synthesizer, Mess Hall or Farm. Used: the unit table's
  +112 (1 for 51 beings, 2 for five, 3 for one vehicle, 0 for the rest: the other vehicles, the
  townspeople, the machines and a few more). With Use Food off there is no stock: each
  unit that eats (and every humanoid being whose number is 0) counts 1, and nobody is hired while
  used is not below made. A building with a supplies price needs that much in stock with Use Food
  on; with it off the test only fails when used is exactly what is made. The price is asked for,
  not taken: the building order pays resources alone.
- Paying (0x478ed0) takes resources, influence, supplies and butanium in one call, supplies only
  with Use Food on. Training pays the type's three prices (+76, +80, +84), hiring the price and the
  butanium of the unit's type.

The engine does these (Sim.food is the setting, off). Not there: the items that lower what a unit
eats (type 10), the unit states in which the game counts a unit as using one more or nothing
(object flags 0x4, 0x8000000, 0x22400000 and 0x400000, not identified), deliveries of Canisters,
Tanks and Supplies (items are not in War Wind II's rules yet), the songs. One thing is left out on
purpose: with Use Food on a farm that falls takes 4 off what is made, not the 5 it gave. Assumed:
the first settling is not at step 0; a slower walk is one speed level; a Workbot goes to the
nearest free square beside the butanium.

**Research** (0x468410 the list a building shows, 0x4543f0 what each asks, order 0x77 at
0x43c5b7, the end of it in 0x40cca0). Research is a building's own job; no unit goes in. The
building table's +74 is a word of bits, one for each research done in that building. Bit k is the
game's research number 0x68 + k, and the same bit is set in the player's record (+0x408) when it
is known:

| bit | research | bit | research |
|---|---|---|---|
| 0 | Stealth Cannon (unit 27) | 11 | the better Dog |
| 1 | Drone (28, 29) | 12 | WASP (81) |
| 2 | Raging Spirit (30) | 13 | Missile Tower (82) |
| 3 | Cannon (46) | 14 | Workbot (83) |
| 4 | Jump Troop (47) | 15 | Satellite (84, 85) |
| 5 | Colossus (48) | 16-18 | Cybernetics, three steps |
| 6 | Techie (62) | 19 | Animal Training |
| 7 | Viper (59) | 20 | Vehicle Upgrades |
| 8 | Legionnaire (65) | 21-27 | spell levels (see below) |
| 9 | Bio-Droid (64) | | |
| 10 | Frogman (61) | | |

The unit numbers come from the unit table's word 25, the bit a type waits for before it may be
trained. Each research costs 5000 resources and 5000 influence, paid when it is ordered; the
building is marked busy (object flag 0x80000), its timer 9 runs 100 steps, and then the bit is
set. A busy building shows its list greyed. The second and third Cybernetics are only listed when
the one before is known. For bits 0-15 the list also leaves out a research whose unit type is
marked in a byte table at 0x8ee670 (taken as: types the map does not allow; not read further).

Bits 21-27 of +74 are spell levels: research numbers 0x7d and 0x7e raise two counters in the
player's record (+0x428 and +0x42c), the bit saying which counter and whether it stops at 4 or
6 in that building ("Spells and inventions" below has the bits; the engine keeps them).

Which building has what: 3 Drone; 4 Stealth Cannon; 6 Animal Training; 7 and 8 the Cybernetics;
8 also Raging Spirit; 13 Colossus; 14 Cannon; 17 Cybernetics 1-2 and Vehicle Upgrades; 18 the
same with the third step and Jump Troop; 23 Techie; 24 Viper; 26 Legionnaire; 27 Bio-Droid and
Frogman; 29 Cybernetics; 34 Satellite; 35 Missile Tower; 38 WASP and Vehicle Upgrades; 39 Workbot
and Cybernetics 2-3 (`tools/ww2tables.py` prints the word as its two halves, +74 and +76).

**A unit's skills and extended training** (order 0x20 in 0x404c90, order 0x76, 0x425640). The game
copies the unit table's skill words onto each unit (object +258 + 4k) and tests those. Extended
training raises them: the unit walks to its player's nearest town centre of its own side (types
1, 11, 22, 32; the greater one counts), pays 500 resources when it stands against it, and 60
steps later every skill it has goes up by one, as far as a table at 0x4c6378 allows (five rows of
19 words; the row is chosen by four of the type's flag bits, and all but a few leader types use
the last). The limits there: animal handling 4, bomb planting 1, building 3, construction 3,
destruction 6, detection 3, persuasion 3, stealth 4. The two magic skills (6 and 7) go up only
while they are below the player's spell-level counter as well; the engine keeps skill 7 this
way (`Unit.magic`, "Spells and inventions" below) and leaves skill 6 alone. A
skill the type does not have (-1) stays missing.

The engine keeps the number of trainings on the unit and works the skill out from the type's
number, which gives the same result while nothing else changes a skill. Assumed: a unit trained
into another type starts again from that type's skills.

**Hiring** (0x42f830, order 0x72). A unit with the Persuasion skill (39) hires a unit that belongs
to nobody (owner 9 or 11). It costs (85 - 10 x skill) x 15 resources, x 10 instead when the player's
number at +0x404 is 5000 (its influence at the limit; see "Buy influence"), plus the butanium of the unit's type;
and where supplies are counted simply, the player has to make more than it uses. A townsperson
becomes the worker of its race: 86 an Enlistee (52) or, for the Descendants, an Intern (70); 87 an
Engineer (16); 88 a Farmer (14); 89 an Imperial Guard (33); 90 a Herdsman (35); 91-95, the ones
"with potential", the type after each of those. Anyone else hired stays what it is.

**Training** (0x493c80, 0x426870, orders 0x73 and 0x74). A training names a type. A unit of the
type that one is made from (table 24) becomes it; for 14, 16, 18, 20, 22, 33, 35, 37, 39, 41, 52,
54, 56, 70, 72, 74, 76 a unit of the type the next one is made from becomes the next (a Farmer
"with potential" sent to become a Shaman becomes a Guru). 30, 47 and 61-65 have the one outcome,
and a Colossus (48) is made of a Minister (42) or a War Alchemist (40). The player needs the
buildings of the type's word 26 and the research of its word 25 and pays the type's price,
supplies and butanium. The change itself comes 16 steps after it is started. Which building the
unit goes to is not read yet: the engine sends it into the nearest of the player's that lists the
training (building table +82, +86, +90).

**Building** (0x42ef70 the order, 0x492fe0 where, 0x490fc0 who and what, 0x42be10 and 0x42c1c0 the
work; orders 0xb0 + building type). The square ordered is where the builder will stand: the
footprint starts one square up and left of it. Every square of the footprint, and of the row above
and the row below it unless the building's kind (+8) is 2, has to be ground the builder walks on
with no tree, no building and no unit but the builder; a Butanium Synth or Refinery (19, 30) needs
butanium (a square feature 252-255) under its top left square. The price in resources is paid when
the building is put down, with nothing of it standing yet.

Who may build what: a building of the builder's own side (unit types 12-30 build 0-9, 31-48 build
10-20, 49-65 build 21-30, 66-85 build 31-39), with the building skill (unit table 33) at 1 for
most, 2 for those marked, and for four the construction skill (34) as well; and the player's
standing buildings, some as one of two:

| building | skill | needs |
|---|---|---|
| 0, 1, 4; 10, 11, 14; 21, 22, 25; 31, 32, 35 | 1 | |
| 5, 7 | 1 | 4, 0, and 1 or 2 |
| 15, 17 | 1 | 10, 14, and 11 or 12 |
| 20 | 1 | 11 or 12 |
| 27, 29 | 1 | 21, 25, and 22 or 23 |
| 37, 38 | 1 | 31, 35, and 32 or 33 |
| 9, 19, 30 | 2 | |
| 26, 28 | 2 | 23 |
| 36, 39 | 2 | 33 |
| 3 | 2, construction 3 | 2 |
| 13 | 2, construction 2 | 12 |
| 24 | 2, construction 1 | 23 |
| 34 | 2, construction 1 | 33 |

A carried item of type 13 adds one to either skill (not in the engine). The table at 0x4cb920 has
the same needs once more as a word of bits per building type; the engine does not read it.

The work: the builder stands inside. For the first half of the building's time (+48: 720 to 1920
steps) nothing is added; then it gains 2 hit points every (time / 2) / (its hit points) steps, at
least 1, half as many with the player's flag 0x40000000, until it has them all. So a Supply synth
(300 points, 720 steps) takes 360 + 150 steps, about 32 seconds, and a Stronghold (1000 points,
1200 steps) 600 + 500, about 69. When it is finished the player's count of that type goes up, the
builder is put below the door of a building of kind 0 or 1 (the engine walks it out of every
kind), and a store adds to the player's limits.

**The greater buildings** (order 0x78, 0x493dc0, 0x493f90). The eight buildings another is made
into (+78: 2, 6, 8, 12, 16, 18, 23, 33) are not built. The player is offered the change on a
standing building when the greater one's needs are met (2: 5 or 6, and 7 or 8; 6 and 8: 2; 12: 15
or 16, and 17 or 18; 16 and 18: 12; 23: 29 and 27; 33: 37 and 38), the greater footprint is free
(it starts two squares further left for the Greater Temple and the Arcanery) and the player has
the greater one's price, supplies and butanium. The order itself takes 5000 resources whatever
that price is, and the building is the greater one at once, as hurt in proportion as it was. A
greater town centre adds 10 000 to the store's limit and 50 each to those of supplies and
butanium.

**Building pictures** (0x4c5f78, 0x4c5f88). A building's picture is RES.001 entry base + type: the
base is 423 on terrain set 0 and 513 on set 1 (sets 2 and 3 have 7 and 215, not seen in a map),
and 468 and 557 for a player of the same side as the one at the screen, in its second colours
(the engine does not do that yet). Frames 0-2 are the ruin, the damaged and the whole building, 3
and 4 the roof.

**Leaders** (0x45afe0). Each side's leaders are its first unit types: 12-13 (the Shama'Li and
Eaggra side), 31-32 (Tha'Roon and Obblinox), 49-51 (the Marines), 66-69 (the Descendants). The
one the player chose is looked up among the player's units of those types when a map starts, and
the game complains about a multiplayer map that gives a player none. The engine gives these types
the leader's rank: a side that starts with one is out when it has none left (the help's rule).

### War Wind II campaigns
Four campaigns of 12 missions each, in LEVELS.DAT order:

| campaign | main-menu emblem | slots | first objective |
|---|---|---|---|
| S.U.N. | bottom right (sun) | 0-11 | Rescue all surviving units |
| Overlord | top left | 12-23 | Destroy all S.U.N. structures |
| Marines | top right (star) | 24-35 | Build 2 Towers, 3 Mess Halls, and 1 Headquarters |
| Descendants | bottom left (atom) | 36-47 | Build or repair 1 College, 3 Farms, and 2 Towers |

Slot i has its short objective at RES.000 string 1152 + i and its full briefing (objective,
restrictions, story) at 1201 + i. Checked: each campaign's opening briefing in-game, and the
Overlord mission 1 map against LEVELS.DAT slot 12 (87 % of the view equal; the rest is units).
Strings 1200 and 1249 are a 49th objective and briefing ("Kill the Overlord Prime Minister") with
no map in LEVELS.DAT: open. 1250-1260 are the tutorials' texts (slots 48-57). The game's help
pages (RES.000 from 1405) carry each unit's life, speed, attack and damage figures.

The campaign maps carry no title, description or player settings (all zero), like WW1's.
The owner of each object is byte +78 of its record (found from the three player bases on Badlands).
After the object list come the build plan (4, 1080), three small blocks ((4, 1), (24, 250), (4, 1),
(4, 1)) and then the players' records, a block (1762, 12): players 1-12, each the game's player
record as it stands in memory from 0x8ee0de + 0x6e2 x player (so a field the notes give as +n of
the record at 0x8ee000 + 0x6e2 x player is at +n - 0xde here). Read with the game running (its
memory read through ReadProcessMemory under Wine, 2026-12-15), a player starts with exactly what
its record says, not the header's arrays: Monster Isle's sides start on 20 000 resources (header
14 000), and Labyrinth Intercept's closed slots on 4000. The fields:

| record offset | memory offset | contents |
|---|---|---|
| +0x2a | +0x108 | the side, 1-4 |
| +0x2f2 | +0x3d0 | resources |
| +0x30a | +0x3e8 | supplies in stock |
| +0x31e | +0x3fc | butanium in stock (the green figure at the top of the screen) |
| +0x326 | +0x404 | influence (the game's code caps it at 5000) |

The records differ from the header on most maps (Badlands 2800 against 1000, Gauntlet Gorge and
Melee Mountain 25 000, campaign map 8 2900 against 25 000). `warmap2Records` (src/warmap2.c) finds
the block. Before this the tail was noted as a (1024, 276480) header: that was the build plan's
header read one byte early.

#### What a mission asks for (WARWIND2.EXE, read from its code)
The order of the maps is a table of 32-bit numbers at 0x4c617c, read as [campaign x 13 + mission]
with the campaign 1-4 (S.U.N., Overlord, Marines, Descendants) and the mission 0-11: the map's
number, 1-48, which is its LEVELS.DAT slot + 1; each campaign's thirteenth entry is -1. The
tutorials' ten are at 0x4c6280 (49-58). `ww2ExeCampaign` (engine/ww2exe.c) reads the table and
the goals.

Every 160 steps (10 s) the game tests the mission (0x46ccd0 -> 0x402260 -> 0x4012c0). The person
has lost when their leader is gone. They have won when the map's goal record holds; maps 5, 10,
42 and 44 have a second record and are won by either. The records are 263 bytes: 48 at 0x4b3eb0
by map number - 1, the four second ones at 0x4b3a90, the tutorials' ten at 0x4b3048.

| offset | size | meaning |
|---|---|---|
| 0 | u32 | resources to have (0 in every campaign record) |
| 4 | 45 | finished buildings to own, a count for each building type. The game compares a count it keeps in the player's record (+0x0c), filled where not traced; the engine counts the player's buildings that stand and are not a site still rising (ours) |
| 49 | 4 | races no enemy unit may be left of: 0 Eaggra, 1 Shama'Li, 2 Tha'Roon, 3 Obblinox, 4 the rest; 255 unused. The race is in the unit table's flags (0x427c10) |
| 53 | 3 | sides no enemy unit may be left of, 1-4 (255 unused). The side is by type (0x465460): units 12-30, 31-48, 49-65, 66-85; the townspeople 86-95 have one each |
| 56 | 104 | own units to have, a count for each unit type |
| 160 | 3 x 2 | class and type of objects that must all be gone, whoever owns them (class 255 unused) |
| 166 | 1 | not 0: the leader within 2 squares of the end marker (maps 5, 42, 44 and 48 have their own squares in the code instead) |
| 167 | 10 x 9 | things to bring: kind (1 unit, 2 vehicle, 3 building, 6 and 7 a thing to carry, lying there or in the hands of a unit or a vehicle's passenger there; 255 unused), type, class and type of an object to bring them to (two 16-bit numbers), how many, 1 = to the end marker instead, reach r. Counted in the box from x - r + 1 to x + r, the same in y |
| 257 | 3 | sides whose players may have no building left: byte k is for player k + 2 (255: that player is not asked) |
| 260 | 1 | not 0: no creature (unit type under 12) may be left |
| 261 | 1 | not 255: nothing of player 10's may be left: all rescued or dead |
| 262 | 1 | on maps 5, 42 and 44 the map's own number: these are won in two ways that lead to different maps (see "The order of the maps") |

An enemy unit is a being of players 1-8 other than the person. Some maps have more in the code
itself: on 9 a leader has to be made peaceful, 23 is in two parts, 28 and 46 end on one
vehicle or unit changing hands, 15 also wants one building type gone from the map (see "What
the code does for single maps").

Player 10's are the ones to rescue (0x40c9f0, every step): a unit or vehicle of player 10 with
one of the person's units on a square next to it, or a building of player 10 with one in the box
from one square before its corner to two past its far sides, becomes the person's.

#### What the code does for single maps (WARWIND2.EXE 0x422a80, 0x45fec0, 0x4657a0, 0x45f013, 0x46ccd0, 0x46cc40, 0x44f000, 0x44fb30, 0x46d8f0, 0x487e60, 0x4063d0, 0x405cf0, 0x402bf0, 0x413010, 0x4012c0, 0x434030, 0x41f4c0, 0x4194d0, 0x4293a0, 0x49c510, 0x40a1a0, table 0x4b7070, read 2026-12-09)

War Wind II's missions have no script files. What is special about a map is in the game's code,
as tests of the map's number; the rest is in the map's own records:

- **Who has to live.** Bit 30 of a unit's or vehicle's second flag word (+338 of its record):
  when it dies the mission is lost (0x44f000), whoever owns it. 23 such on 12 of the maps (a
  vehicle on 4, the ones to rescue on 6, 8 and 39, the leader to make peaceful on 9, ...).
- **What a unit has to say.** Up to 80 letters at +406 of its record. A selected unit that has
  some is offered command 25, Talk to (0x487e60, bit 25), whoever owns it; the command (message
  0x7c) puts the words in a box in the middle of the screen (0x46d8f0: broken at 300 pixels,
  lines 12 apart, round y 188) and the game stands still until a click. 17 units on 13 maps.
  The game also plays a spoken line, picked by map and by the words' first letters (0x424140);
  not done. The box is built as under "The words before a map, and the game's boxes".

**The order of the maps.** A campaign's twelve maps are not all played. A won map goes on to
the next in the table (0x4657a0), but first the between-maps screen (0x45fec0) steps over maps
by the number of the one just won, and seven maps end in a question with two answers (RES.000
string 1728 + 3 k the question, the next two the answers; 0x45b320 draws it, the answers 35
and 55 pixels under the question, clicked between x 155 and 480; 0x45f013 takes the click):

| won | then |
|---|---|
| 5 | 6 if won by its second record (the leader at its place), 7 if by its first |
| 6, 7 | 8 |
| 8 | question 0: first answer 10, second 9 |
| 9 | 11 |
| 10 | 12 if the person's flag 0x400 is set, else 11. The flag is set when the map's trader sells quest object 21 (0x4194d0, "The trader" below) |
| 11, 12 | the campaign is over |
| 19 | question 1: first 21, second 20; without a question 20 if player 3's unit of type 66 has died |
| 20 | question 2: first 22, second 23 |
| 21 | 24 |
| 22, 23, 24 | over |
| 27 | question 4: first 28, second 29; without a question 29 if the type 91 of player 10 has died |
| 28, 29 | 30 |
| 30 | question 5: first 32, second 31, asked only if a unit of type 0 or 2 has killed a being on the map; else 31 |
| 31, 32 | 33 |
| 34 | question 6: first 35, second 36 |
| 35, 36 | over |
| 39 | question 3: first 41, second 40 |
| 40 | 42 if the unit of type 102 there has been talked to (it is of a type that is not seen until found), else 43 |
| 41 | 43 |
| 42 | 44 if won by its second record (the leader at its place), 45 if by its first |
| 43 | 45 |
| 44 | over if won at its first place (x 108-111, y 4-7, where the code tests two more numbers that were not read), else 46 |
| 48 | over |

Every other map goes on to the next one. "Over" is the campaign's last film and the menu.

**Single maps.**
- All maps: nobody's units of type 10 are made reactive at the start (0x422a80).
- 9: the goal is not looked at (0x4012c0) until a flag is set, and the flag is set (0x40cca0,
  every step, never cleared during the map) while player 2's unit of type 31 carries bit 0x10
  in the state word at +0x48 of its record: the Soothing Voice's bit ("Spells and inventions"). On the
  map that Prime Minister sits in a vehicle, where no spell finds him; he has to be got out
  of it first (a lost vehicle's riders are put down, see there).
- 18: when player 2's leader dies, each of player 2's other units is given instruction 5 with
  a number 0-7 taken by chance (0x44f000): it wanders off in that direction ("Instructions"
  below).
- 23: in two parts (0x46ccd0). The first ends when players 2 and 3 have no units left, or
  when the person orders one of their units to attack an Obblinox of their own (0x44fb30);
  then every unit and vehicle of the person's that is an Obblinox (types 35, 36, 39, 40 by
  0x44e7d0) becomes player 2's, aggressive (0x46cc40), and from then on the goal is tested.
- 24 and 28: at the start every unit and vehicle of player 2 on the map is made aggressive
  and given instruction 0x2f with the number 1 (24) or 0 (28): it follows a route of squares
  and leaves the map at its end ("Instructions" below). On 24 the mission is lost when the
  first of them gets there. On 28 the goal (0x4012c0) keeps the vehicle it names (class 2,
  type 103: player 2's truck, which starts with two riders): won when that is destroyed,
  lost when it has been taken off the map, which is what the end of its route does.
- 26: a unit is only let into the map's object 21 (player 2's vehicle of type 58, the one
  the goal wants at the marker) while that is nobody's if it holds quest object 22 in one
  of its four hands (0x434030); otherwise nothing happens. The map's trader sells object
  22, and that sale is also what makes the vehicle nobody's ("The trader" below).
- 33: the mission is lost when a unit that is not the person's gets into a vehicle of type
  103 (0x434030). Map 33 as shipped has no such vehicle (the type is on maps 28, 45 and 48
  only), so the case never comes up; the engine does not have it.
- 10 and 40: the flags in "The order of the maps".

**Instructions.** A unit or vehicle carries an instruction (+0x17e of it in memory, 0 none)
and a number that goes with it (+0x182). One that has an instruction is passed over by its
computer player's own routine (0x406a10) and each step given to the instruction's routine
instead (0x4063d0, a table of 48). The shipped maps set none in their records; the code
gives two:

- 5, wander (0x402bf0): the number is a direction, 0-7. The unit goes that way in legs of
  seven squares (the four straight directions in a zigzag, 0x413010), turns one or two
  directions on at the map's edge or where it cannot go on, and still looks for targets as
  any unit does.
- 0x2f, route (0x405cf0): the number picks one of two lists of squares at 0x4b7070 (2 x 14
  pairs of 16-bit numbers, x then y, -1 after the last):

  | number | map | squares |
  |---|---|---|
  | 0 | 28 | 89,85 · 42,100 · 28,64 · 60,59 · 65,0 |
  | 1 | 24 | 49,122 · 49,90 · 38,77 · 54,71 · 73,51 · 73,36 · 91,36 · 91,55 · 112,55 · 113,18 · 29,18 · 29,37 · 0,37 |

  Each step the unit looks through its sight for something of another owner that it would
  take on (0x494f40, outwards from itself). If that is a unit or vehicle of the person's, and
  its own type has an attack (attack kind not 13), the instruction is cleared for good and
  it behaves as any aggressive unit. Otherwise, with number 1 at once, with number 0 once
  the game has run more than 2999 of its steps (about three minutes): with no square yet,
  or standing on the one it was given, it takes the next and walks there. Past the last
  square the unit is taken off the map with whatever rides in it (0x427040), and with
  number 1 the mission is lost.

When a carried quest object (kinds 19-28) is taken out of the game, by whatever way, the
mission is lost at the next test (0x40a1a0).

**The trader.** A unit whose record has a number other than 0 in the 16 bits at +486 is
offered command 26, Purchase (0x487e60, bit 26), whoever owns it; four units on the shipped
maps: map 10 (type 98, player 11), 14 (type 97, player 11), 19 (type 66, player 3, the one
whose death decides the map after 19) and 26 (type 99, player 2, one that has to live). The
command (message 0x7d) puts a list in the middle of the screen while the game stands still
(0x41f4c0): a box at 144,100, 18 pieces wide and 13 high, two more for each line past five;
lines 32 apart from y 128, each centred in 320 pixels, the one under the pointer in the
other font. The lines are RES.000 strings 819-827 by the menu's numbers 22-30:

| line | sold | price | where |
|---|---|---|---|
| 22 | Rations (kind 10) | 500 | all but map 19 |
| 23 | Fog Device (kind 11) | 1000 | never listed |
| 24 | Work Tools (13) | 1500 | all but map 19 |
| 25 | Medical Kit (1) | 2000 | all but map 19 |
| 26 | Shield Armor (8) | 2500 | all but map 19 |
| 27 | quest object 21 | 3000 | map 10 |
| 28 | quest object 22 | 3000 | map 26, while the trader is one that has to live |
| 29 | quest object 19 | 0 | map 19 only, and alone |
| 30 | nothing | | always last |

A purchase (0x4194d0) needs a free hand of the trader's and the price in the person's
resources (else string 1000). The thing is made in the trader's hand; then the trader puts
down everything it holds on the squares round it, starting where it faces, its own square
if none is free (0x4293a0), and the game goes on. Besides:

- a quest object sold ends the trader's having to live;
- object 21 on map 10 sets the flag that leads to map 12;
- object 22 puts the riders of the map's object 21 out (0x49c510); a vehicle so emptied
  becomes nobody's, which is what lets the person's unit with the keys in;
- object 19 is not made: map 19's trader holds one already and puts that down with the
  rest; its number at +486 is cleared, so it sells nothing more.

The engine (sim.c, "what single maps tell a player's units to do" and "the trader"):
`simMission2` gives the routes, `routes2` and `roam2` step them, `simShop2` and
`simOrderBuy2` are the list and the purchase, `ui2Shop` the box. Ours or assumed: a unit
that has stopped as near to a route square as it can get counts as there (one unit to a
square); wandering is seven squares at a time with one turn on when no way is found; the
nearest thing in sight stands for the first the game's search finds; map 26's vehicle is
the trader's player's first one, and any vehicle that is nobody's on that map wants the
keys; that an emptied vehicle becomes nobody's is done for the keys' sale only.

#### The computer players (WARWIND2.EXE 0x46fc10, 0x47bb40, 0x422a80, 0x48f4f0, 0x495b20, 0x4460d0, 0x406a10, 0x4989b0; read 2026-12-10)

Every game step (16 a second) the game runs a routine for each of twelve blocks of 0x6400 bytes
at 0x579460 whose player byte (+4) is not 0xff; the block's kind (+0) picks the routine from
the table at 0x4c6d10: kind 0 its units only (0x498390), 1 the creatures (0x4989b0), 3-7 its
units and a build plan (0x4983d0). Kinds 2 and 8 have routines but are never given.

**Who gets what (0x422a80, 0x47bbc0).** Every player the map has gets a block: the person kind
0, the others kind 4, 6, 5 or 7 by the map header's production number 0-3, without outings. A
map played on its own (0x4c6174 set) gives every computer player the same again with outings,
and the creatures no routine. A campaign map instead runs a case for its level that gives the
creatures (player 0) kind 1 and names players 2-4 again; the engine has the cases as a table
in ai2.c (`ai2Setup`) and the sweep writes them out a second way. The call also copies the
map's plan numbers for the player's side and kind: block (4, 1080) right after the map's object
list, 36 rows of 30, row = side-1 + 4 x kind, one number for each of the side's steps but its
last. Only three maps have any (3RIVTEAM, ANCHLAKE, MELEE).

**The plan (0x4983d0).** Each side has a range of steps in a table of 160 (0x4cc7a0: kind 1
unit, 2 vehicle, 3 building, the type, and a bit). The player keeps three sets of wanted bits.
Each game step it brings them up to date (0x48ff20): the unit step worth most for its price
(what waits on it, from the table at 0x4cdefc, plus the plan numbers, over 1500 for a worker or
basic unit, else the price), a worker while it has fewer than two free or wants no building,
and the research its spell counters still miss. Then it picks one step (0x48f4f0): a farm
when it uses all it makes; the first wanted building it may start; the first extended training
it may start; the first wanted unit it may start. What it cannot start makes it want what that
needs (the buildings, the skill, the unit it is made from). A step that starts clears its bit.

**The steps (0x495b20).** Hire: the nearest townsperson of the type's start to its leader, at
1500 whatever its influence. Train: the free unit of the type it is made from nearest the
building. Build: the first free unit with Building skill (2 for four steps), the first place
in rings of radius 0-20 around it where the building fits (the greater form's size for the
four buildings that become greater). Greater: its first building of that type. Extended
training: its most skilled free unit, to a town centre. A step's unit is held in a slot until
it stands idle or dies; "free" is a unit standing or gathering and in no slot. About thirty
steps do nothing and almost all research and extended training can never be picked.

**Its units (0x406a10) and outings (0x4460d0).** A player of kind 3-7 sends its leaders out of
vehicles and its workers to the nearest tree by its nearest store, and back with a load. With
outings: its vehicles with nothing to do wander, and while it has more than three fighters
standing (fewer than half its units wandering, for kinds 3-7) up to three of them within five
squares of each other walk up to eight squares from its leader the way the leader looks, then
wander on that way; two or three stay a group and are not sent again. No room that way: the
leader looks a random way next time. The two ways the code has to go for a known enemy are
never taken (the mode they need is never set).

**Creatures (0x4989b0).** Each step: their stances by type, a 1 in 100 chance of a step to one
side for the milling kinds, the fledgling and the Snipethorn wandering off, the Dinge Vermin
for a town centre of a player without a routine (every player has one, so never).

**The game's slips**, kept unless the option "Fix Computer" is on: with nothing to do and some
research wanted it is given every discovery; the plan reads the waiting steps of side 1 for
every side; a step it has no entry for comes back as another (type less 14); the Sec. Office's
need looks at the Garage's step; the trainee nearest the building is measured with the
building's y for its x; the creatures' stances are set again every step, so a pacified creature
on a campaign map is evasive for one step only. Not a slip but a gap the option also fills: the
player never lowers its own control bridges (only a click sends order 0xdd), so on Border War
sides 3 and 4, whose workers start across the water from their stores, gather nothing all game;
with the option on, a computer player lowers its raised control bridges.

**In the engine** (engine/ai2.c): the same, through the simulation's orders. Ours or assumed:
the gift sets the 21 discoveries, not the whole word; a building place is one the builder can
walk to (the game's 0x440b50 is taken as that); the tree search is a square ring, not the
game's pattern, out to 64 squares, passing over trees with none of the worker's land beside them
(on Border War the trees near a store were all across a cliff and the nearest one in reach 26
squares off: with the first search, 12 squares, the workers stood for the rest of the game); the Elder Bonca's grazing is not there (it mills); "busy" for a building means
researching; the scatter of an outing is the engine's wander. Not read: the Lab size copy's
effect in the build order. `SWEEP_GAMEAI=1 build/sweep2` checks it.

#### What a map lets a side make (WARWIND2.EXE 0x47e620 the reader, 0x419160 and 0x4191c0 the questions, read 2026-12-09)

A map's last 139 bytes are four blocks (count 1, then the size) of 27, 27, 24 and 25 bytes, one
for each side in the order of the unit types (12-30, 31-48, 49-65, 66-85), and after them four
single bytes, one a side, that the game reads, saves and clears but never asks for (not 0 on
maps 12, 18, 36, 44 and 47). A byte that is not 0 forbids one unit or building type on this map.
Which byte belongs to which type is a list of cases in the code:

| side | unit types, in the order of their bytes' places | building types |
|---|---|---|
| 1 | places 0-12: 14, 15, 18, 19, 24, 25, 30, 20, 21, 16, 17, 22, 23; places 23-26: 26, 27, 28, 29 | places 13-22: 0, 1, 9, 4, 2, 5, 6, 3, 7, 8 |
| 2 | places 0-11: 33, 34, 37, 38, 47, 41, 42, 35, 36, 39, 40, 48; places 23-26: 43, 44, 45, 46 | places 12-22: 10, 11, 14, 19, 12, 15, 16, 13, 17, 18, 20 |
| 3 | places 0-9: 52, 53, 54, 55, 61, 56, 57, 65, 62, 64; places 20-23: 58, 59, 60, 63 | places 10-19: 21, 22, 25, 30, 23, 24, 27, 26, 28, 29 |
| 4 | places 0-7: 70, 71, 72, 73, 76, 77, 74, 75; places 17-24: 80, 79, 78, 81, 82, 83, 84, 85 | places 8-16: 31, 32, 35, 33, 34, 36, 37, 38, 39 |

Every one of the 103 bytes is one type's. Each side's first types (12-13, 31-32, 49-51, 66-69:
the leaders among them) and the types from 86 up have no byte and are never forbidden. The flag the questions look at first
(0x4c5fcc) is a 1 in the program's data that nothing writes.

Who is held to it:
- **Units** (0x419160): a forbidden type cannot be trained. The three routines that say whether
  a player may make a unit all ask: the one behind a building's list on the panel (0x426bb0), the
  one the computer's players train by (0x426c70, from 0x49ae70) and the one for what a builder
  makes (0x426d50). So this binds every player.
- **Buildings** (0x4191c0): a forbidden type is left out of a builder's list on the panel
  (0x490fc0), a building is not offered its greater form when its own type or the greater one is
  forbidden (0x466460), and of the first sixteen researches one is not offered when the unit type
  it is for (table at 0x4c6570: 27, 28, 30, 46, 47, 48, 62, 59, 65, 64, 61, 61, 81, 82, 83, 84) is
  forbidden. All three are asked on the panel only: nothing else in the program reads the
  buildings' bytes, so the computer's own building is not held to them.

On the maps: the campaigns open their sides up map by map (map 1 forbids everything, map 4 four
of side 1's ten buildings and seven of its units, map 12 nothing), and the other sides are
often forbidden whole. 41 of the 89 maps forbid nothing; four of the multiplayer maps do.

#### From map to map: leaders and kept units (WARWIND2.EXE 0x475d50, 0x45afe0, 0x45abe0, 0x45fec0, 0x459170, 0x4595c0, 0x45a600, 0x45b470, 0x459900, 0x480240, read 2026-12-09)

Between two campaign maps the game keeps two things: what each of the side's leaders is, and
up to eight other units. Nothing was found that carries resources; they come from each map's
header.

**In the map file.** One byte 368 before the end (just after the end marker's record) is 90
plus the number of kept units the map takes, 0-8:

| maps | takes |
|---|---|
| 1, 13, 19, 25, 37 and 49-58 | 0 |
| 2, 3, 7, 18, 21, 26, 27, 32, 40 | 4 |
| 17 | 5 |
| 4, 28, 30, 39, 41, 43 | 6 |
| 42, 47 | 7 |
| the other 25 | 8 |

Where they come in is marked by objects of class 1, type 104, with owners 90-99, one a unit.
There are as many as the byte says, except on map 42 (seven by the byte, five places, with
owners 92-96). Maps 17, 29, 38 and 42 also have a vehicle with a place's owner number on the
square beside that place.

**The leader at a map's start (0x475d50).** The leader is the being of the person's that stands
on the start marker, or rides in a vehicle there (map 25). With nobody there one is made on
the marker: on a campaign's first map of the side's first leader type (12, 31, 49, 66), later of
the type chosen before the map (one variable, 0x4c5588). Its hit points are set to its type's.
The sides have 2, 2, 3 and 4 leader types (12-13, 31-32, 49-51, 66-69).

**The leaders' store (0x45afe0, 0x45abe0).** One 0x280-byte record a leader type (0x8b0a30) and
three more for what it carries (0x74d3e0). Every living being of the person's that is of a
leader type is copied there whole: at the start of a campaign's first map (where a fresh one of
each other type is stored too) and after every win. On every later map each such being gets
back from its type's record: the three things it carried (made anew), its twelve skill values
(+0x102), about a dozen other fields, and whole hit points. A leader keeps every kind of thing.

**After a win (0x45fec0, then 0x4595c0, 0x45a600, 0x45afe0, 0x459170).** The next map's objects
and start marker are read into scratch memory with its number of units. Then:
- Who may lead it (0x45a600): if a leader type of the person's stands on its start marker, that
  one and nobody is asked; else every leader type of the side that the map does not already
  hold for the person (the code stops taking types off the list at four, so side 4 keeps all).
  Two bytes that both have to be 42 pin the choice to the last leader; what sets them was not
  read.
- Who may be kept (0x459170): every living being of the person's, of types 12-85, that is not
  the leader, not of a leader type, and whose type lacks bit 20 of the unit table's flags (set
  for 27, 46 and 82). Type 24 is not listed and hands what it carries to the unit it belongs
  to. Things of kinds 19-28 (the missions' own) are taken out of their hands.

**The eight slots (0x76e210, 0x284 bytes each, things at 0x768600) and the clicks (0x45b470).**
A unit that may be kept is copied whole into a free slot with its three things. A slot is moved
into one of the mission's places (0x8af630, things at 0x743940) while there are fewer than the
map takes, and back again; a unit that goes on a mission has left its slot, and if it lives
it is one of the next win's units like any other. Slots keep their units from map to map; all
are emptied on a campaign's first map.

**On the next map (0x480420 calls 0x459900, then 0x480240).** The objects are walked in order;
each class-1 object with an owner of 90-99 takes the next of the mission's places, keeping its
own position: the stored record is copied over it, its things are made anew, its hit points
are whole. Then every vehicle with such an owner gets the owner of a being riding in it, or
nobody, and every object still owned by 90 and up is deleted.

**The screen (0x45fec0; drawn by 0x45c460, its parts 0x4c4840, clicks 0x45f770, 0x45ee10,
0x45fb90, keys 0x45fdf0; read 2026-12-10).** A whole screen of its own in RES.001 palette 0: the
stone panel RES.001 886 frame 0, its other frames drawn at their own places (arrows, covers, the
closed box 15 and the open box 18 of a slot, skill icons 23-38, the mana bar 19), and the round
buttons of RES.001 887 (frames 0-6, pressed 7-13): Save, Load, Quit, back to the main menu, Go
(a check mark), the instructions ("?") and the briefing (a folder). Portraits are RES.001 742 +
type (50 x 50), the font RES.001 876, the lit one 877. The game's table of 80 parts gives each a
rectangle, a hint (RES.000 0x295 + its number, shown on the line at 106,387) and the frame
it shows pressed. The parts that are clicked:

| part | where (inclusive) | what |
|---|---|---|
| 0 | 588,345-622,369 | Go: asks "Did you select units?" (RES.000 0); Yes moves to the second stage, then to the map |
| 1-8 | 26 + 77k,4 - 75 + 77k,53 | the Hall of Heroes' eight slots |
| 9 | 18,345-52,369 | Quit (asks) |
| 10, 11 | 293,329-318,359 / 322,329-347,359 | the previous and next survivor (only in the first stage, with one to show) |
| 14, 15 | 596,202-626,227 / 596,231-626,256 | the words up and down a line |
| 16, 17 | 488,345-522,369 / 445,345-479,369 | the instructions (RES.000 0x4e2) or the next map's briefing (1200 + map) in the box at 391,133, 184 wide, 11 a line, 17 lines |
| 18-21 | 87,147-136,196; 178,147; 87,239; 178,239 (50 x 50) | the leaders to choose from (a click picks; held down, the leader's stats and its own words, RES.000 0x6ab + its place among the eleven leader types) |
| 22-29 | 26 + 77k,406 - 75 + 77k,455 | the next map's places (as many as the map takes, in the second stage) |
| 30 | 295,113-344,162 | the survivor shown: dragged from here into a Hall slot |
| 31 | 283,92-354,108 | its name, typed after a click (letters, digits and spaces, under 39 and narrower than 66) |
| 32, 33 | 122,345-156,369 / 70,345-104,369 | Load, Save (Windows file lists) |
| 34 | 536,345-570,369 | back to the main menu (asks) |

In the first stage the survivors are dragged from the portrait into the Hall; one dropped on a
filled slot asks whether to replace it (that unit is then lost). In the second stage Hall units
are dragged into the places and back. The right button held on a filled slot or place shows that
unit in the middle. The middle shows a unit's name, portrait, a health bar (the game draws it
whole always: it reads the same number for both ends), a mana bar if its type has mana, its
three things, the supplies and butanium it uses, its armour, magic and attack ratings, and up to
five of its skills as rows of icons a level each (Detection and Stealth by their own icons).

The engine draws this screen and works it as described, with these of its own (ours): Save says
"NOT IN YET" on the hint line; Load loads the quick save; Enter goes straight on to the map and
Escape asks Quit or closes a question; the screen comes up only when there is something to
choose (a leader, or units with places for them), where the game shows it after every win; the
armour and attack numbers are the type's (the game's ratings add for things and upgrades, not
read); the upgrade icon is not shown; the unit carried shows under the pointer (the game changes
the pointer to RES.001 615); no sounds; a placed unit keeps its slot in the engine's records
(marked by the place it is in) where the game moves it out.

Not read: the copies kept for playing a map again (0x7671e0 and after), and what the unit
states 6 and 7 (+0x13a), which wipe a record, stand for.

#### The words before a map, and the game's boxes (WARWIND2.EXE 0x476b40, 0x46da40, 0x46dca0, 0x472e60, 0x4747f0, 0x419b50, 0x44c780, read 2026-12-09)
War Wind II has no briefing screen of its own. When a campaign map has been set up (0x476b40,
after the leader and the kept units are in), a box with the mission's words is put up over the
map, unless the game comes from a flag set at 0x4242a0 (taken to be a loaded game; assumed) or is
a network game (0x4b3038 = 1). While it is up the step routine (0x46ccd0) draws the map and the
box and returns before anything moves.

**The box (0x46da40).** Font RES.001 876. The words are RES.000 string 1200 + level (the
tutorials take theirs through a table at 0x4c6280; not done). With `lines` the number of lines
they take at 300 pixels and top = 188 - 6 x lines:

| what | where |
|---|---|
| the box | x 125, y top - 12; `lines` rows and 20 columns (maps 45 and 46: three rows fewer) |
| the words | from x 150, y top + 12, lines 12 apart |
| string 2019, the question | x 262, y top + 12 x lines + 30 |
| strings 1028 and 1029, its answers | x 273 and x 313, y top + 12 x lines + 45 |

The pointer (0x46dca0) is on the first answer from x 268 to 300 and on the second from 308 to
340, in the 21 rows from the answers' y; the one pointed at is drawn again in font 877. A click
(0x472e60) on the first takes the box away and the map begins; on the second the screen goes
dark and the game goes to its state 1 (taken to be the main menu). The keys y and n (0x4747f0) do the same. Nothing
else is answered.

The 48 texts take 14 to 34 lines here. By this arithmetic the box of 30 lines and more starts
above the screen's top (maps 23 and 46), and map 23's 34 lines put the answers at y 437 with the
box ending below the screen; how the game shows that one was not seen. Ours: the top is kept at
the screen's top, and map 23's two gaps are 18 and 30 instead of 30 and 45.

**Breaking words into lines (0x44c780).** A line takes words while their widths, with one
space's width between them, stay within the given width, and ends at the space before the word
that no longer fits; spaces after the break are skipped. A byte 1 ends the line where it stands,
so two of them leave an empty line (the briefings: objective, restrictions and story are parted
so). A glyph's width is its frame's width less the font's spacing value plus the frame's word at
+14 (0x44c6a0). A single word wider than the line is not provided for.

**Boxes (0x419b50: kit, x, y, rows, columns).** Built of 16 x 16 pieces, RES.005 entry 75 (32
frames), columns + 2 pieces wide and rows + 2 high:

| row | left | between | right |
|---|---|---|---|
| top | 0, 1 | one of 4-7 | 2, 3 |
| first | 8 | inside | 11 |
| between | one of 12-15 | inside | one of 20-23 |
| last | 16 | inside | 19 |
| bottom | 24, 25 | one of 28-31 | 26, 27 |

Inside is one of 9, 10, 17, 18. With one row only the last row's sides are used. "One of" is
rand() & 3 at every drawing; the engine lets the place decide, so a box stands still. The same
routine makes the box for a unit's words (x 125, lines + 1 rows), the question after a won map
(x 145, lines + 3 rows) and others (at 10, 28; at 201, 200; at 110, 100; and through another
kit at 0x4d3f80) whose screens were not read.

#### Things to carry (map class 7; WARWIND2.EXE 0x4326c0, 0x432a70, 0x425940, 0x40c9f0, read 2026-12-09)

A class 7 object is a thing a being can carry. There are 29 kinds, named by RES.000 string
218 + kind and drawn from RES.001 entry 846, frame = kind, as a 24-pixel piece on its square:

| Kind | What | Kind | What |
|---|---|---|---|
| 0 | canister (butanium) | 10 | rations |
| 1 | medical kit | 11 | fog device |
| 2, 3 | two potions | 12 | teleport device |
| 4-7 | four bombs | 13 | work tools |
| 8 | armour | 14 | resources |
| 9 | supplies | 15 | butanium tank |
| 16, 17 | two mines | 18 | alarm |
| 19-28 | ten things that belong to missions | | |

- **The kind of a thing lying on the map is its picture number (+12), not its type (+4).** When
  a unit takes a thing the game copies the frame into the type. On nine campaign maps many
  things have type 7 and another frame, among them the ones a goal asks for by kind. A thing
  that starts in a unit's hands (0x20 set at +90) has frame 0 and its kind in the type.
- A being's four numbers at +190..+202 are the things it holds, as object numbers (the same
  fields are a vehicle's passengers). Five units on the 58 campaign maps start with one.
- The amount (+102) is 0 on every map; the code fills in a default where it uses one.
- How many things a unit type holds: the unit table's number 27 (0-4), one more with one of the
  unit's upgrade flags (not in the engine).
- Taking (0x432a70 in the unit's step, then 0x4326c0): a being of players 1-8, with a place
  free, on the square of a thing that is not hidden. Two more flags are tested, one on the unit
  and one on the player; what sets them was not followed. The engine takes the player flag to
  mean a computer player: only the person's units take things (assumed). Resources are left
  alone by a unit that is cutting; a medical kit taken with an amount outside 1-3 gets 3; a unit
  without the bomb skill that takes a bomb is told so (message string 1727).
- Storing (order 12; offered while holding kind 0, 9, 14 or 15): the unit walks to its nearest
  store. There a canister or tank adds its amount (1 if 0) to the butanium, supplies add theirs
  (1 if 0) to the supplies when Use Food is on, resources add theirs (500 if 0), each only up
  to the player's limit; over the limit the thing is put down at the door.
- Every step (0x40c9f0): supplies lying about are removed when Use Food is off; fog devices are
  always removed.
- A building put down removes the things under it (0x4926e0).
- Class 6 types 16-28 use the same pictures: mines and alarms as set objects.

What the things do when used is in the next section, the mines and alarms as set objects in the
one after it. Not read: the fog device, the quest objects beyond what the goals ask.

#### Using what is carried (WARWIND2.EXE 0x4712f0, 0x43c030 orders 3, 4, 0x45-0x4a, 0xde; 0x458800, 0x4586c0, 0x458940, 0x458c80, 0x458ad0; 0x457890, 0x458350, 0x457fe0, 0x457c30, 0x457430; 0x425e30, 0x425d20, 0x425f40, 0x425fb0, 0x426050, 0x4260d0, 0x425be0, 0x432a70, read 2026-12-09)

A click on a held thing in the panel (0x4712f0) first marks that thing "in use" (orders 0x45,
0x46, 0x47 for the first three places set flag 0x20000000 on it) and then, by its kind:

| Kind | Click does | Order |
|---|---|---|
| 1 medical kit | used at once | 0x49 |
| 3 rage potion | used at once | 0x4a |
| 2 poison potion, 4 chemical, 5 oil, 6 cryo, 7 defoliate bomb | the pointer waits for a square | 3 if the unit type's attack kind (+0x78) is 3, else 4 |
| 12 teleport device | the pointer waits for a square | 0xde |
| anything else | order 0x42 (not read) | |

Things that only have to be held (all four places are looked at):
- Kind 8, shield armour: armour + 1 each (0x425e30; + 2 enchanted).
- Kind 10, rations: what the unit eats - 1 each, not below 0 (0x425d20; - 2 enchanted).
- Kind 13, work tools: Construction + 1 each for a being, Destruction + 1 each (0x425f40,
  0x425fb0), only where the unit has the skill (-1 stays -1). An enchanted one also gives
  Building + 1 (0x426050).

Enchanted is flag 0x2000000 on the thing (the help names a spell for it); it doubles or betters each effect.

Medical kit (0x458800): nothing at full life (life + 10 with one unit flag). Otherwise a roll
of 11-40 is tried: if life + roll is under full, a second roll is added (which can go past
full), else the unit is full; enchanted fills it. The kit's amount, set to 3 if outside 0-3,
goes down one; at 0 the kit is gone.

Rage potion (0x4586c0), only for a unit with fewer than two of its 16 status bits set: status
bit 0x400 (the status word, record +0x48), a 250-step timer on slot 0x11, the potion gone.
While raging: damage doubled (0x4260d0), armour + 5 (0x425e30), the fire delay times 0.75
(0x425be0). When the timer has run out the unit's own step (0x432a70) takes the bit off and
kills the unit (0x44f000).

Teleport device (0x458940): for a unit of size 1; the square must be 1-6 away (8 enchanted;
0x4350b0, a float distance cut to an integer) and either hold a vehicle or be one the unit may
stand on by the usual test (0x409410). Life is halved (not below 1; not when enchanted), the
unit is put there (0x435e70: a being already there dies, a vehicle there loses its passengers
and takes the unit), the device is gone.

The bombs and the poison potion (orders 3, 4): a unit whose bomb skill (record +0x106) is
under 1 has the thing go off on its own square at once, and its player is told (string 1727).
Otherwise the order is carried out like an attack order: the unit walks until the square is in
reach. Then order 3 sets it off at once; order 4 throws it (0x458c80): the thing leaves the
hand and lies on the square (flag 0x40000000) with a timer of the thrower's combat time + 50,
and goes off when that runs out. The combat time (0x42d4f0, kind 2) is the type's second
combat number (+0x2c, less 1 for each of two unit flags and 2 for a research) times 5, plus 5,
plus or minus 0-3.

Going off (0x458ad0 by kind; a class 6 set object counts as a chemical bomb): a sound, an
effect object on the square (class 8 type 0x1b, picture RES.001 0x353), on plain ground a
scorched tile, and for every object on the squares named that is not in states 6 or 7:

| Kind | Squares | Damage (0x44fb30) |
|---|---|---|
| 2 poison | 3 x 3 | 16-75, halved off the middle, armour not counted; class 7 skipped; only when the type of the unit that used it eats (+0x70 > 0; the help says organic targets) |
| 4 chemical | 3 x 3 | 11-100 less armour |
| 5 oil | 3 x 3 | 26-50, halved off the middle, less armour |
| 6 cryo | 3 x 3 | 6-10 less armour; a being that lives is frozen (flag 0x40000) for three of its own combat times (twice that enchanted); a being of size 2 there ends the routine |
| 7 defoliate | 5 x 5 | plants removed on all 25; on the inner 9 a being whose type has flag 0x80000 takes 3-10, armour not counted (the test for the outer ring is a roll modulo 1, so never) |

An object that lives is told who attacked it (0x451700); in all but the cryo routine an object
of type 1 is instead held for 80 steps (timer slot 6). A thing that is enchanted does double
damage. The help's damage to farms and gardens from the defoliate bomb is not in that routine.

In the engine (engine/sim.c, "using what is carried"): all of the above except enchanted
things, the scorched tile, a teleport onto a vehicle or onto a being, the size tests (beings
that carry are of size 1), the two unit flags and the research in the combat time, and
vehicles' and buildings' armour. The rage potion's faster walk (the help has it) was not found
in the code read and is not done. The teleport's distance is taken as the straight line, and
its landing test as open land.

#### Mines and alarms (WARWIND2.EXE 0x454260, 0x466d60, 0x4895e0, 0x42fc60, 0x42f300, 0x42c740, 0x40a0d0, 0x432a70, 0x40a530, 0x44e890, 0x450e40, 0x472e60, 0x43c030 order 0xdc, 0x40cca0, 0x4076a0, 0x44fb30, read 2026-12-09)

**The list.** After the buildings and machines a builder's list has nine things laid on the
ground (list kind 2; 0x466d60 asks 0x454260 with the number from the table at 0x4c69f0, which
is 0-8 in order). A click arms the pointer with an order number (0x4895e0):

| Place | Thing | Order | Skill wanted (0x454260) | Record the order pays from | Time |
|---|---|---|---|---|---|
| 0 | road (by side: strings 2, 3) | 0x58 | Building 1 | 0x4c4490 | 5 s |
| 1 | barricade | 0x56 | Building 2 | 0x4c4460 | 5 s |
| 2 | electric fence | 0x57 | Building 3 | 0x4c4478 | 15 s |
| 3 | bridge | 0x50 | Building 1 | 0x4c43d0 | 45 s |
| 4 | control bridge | 0x51 | Building 2 | 0x4c43e8 | 75 s |
| 5 | trip mine | 0x53 | Construction 3 | 0x4c4400 (the bomb's; 0x4c4418 is not used) | 30 s |
| 6 | remote mine | 0x54 | Construction 2 | 0x4c4430 | 5 s |
| 7 | security alarm | 0x55 | Construction 1 | 0x4c4448 | 15 s |
| 8 | chemical bomb | 0x52 | Construction 3 for a player of side 1, else 2 | 0x4c4400 | 30 s |

0x454260 also sets the "resources short" bit when the player has less than the first number of
the thing's 16-byte record at 0x4c3d08 (25, 50, 50, 200, 1000, 500, 250, 200, 500). The skills
are read with Work Tools counted (0x426050, 0x425f40). The map's forbidden lists are not asked.
The order's records are six int32: resources, 0, butanium, 0, a place in the table of times
(0x4c609c), 0. The times above are the table's at 16 steps a second.

**The order** (0x42fc60 by order number, all through 0x42f300). The square named is in the
unit's record (+0x62, x + 128 y). For a mine, an alarm or the bomb the unit has to be within
two squares of it both ways; when it is in neither the square's row nor its column the square
also has to be one a unit could stand on (0x409410). Then the price is taken (0x478ed0); if
that fails the order fails (0x453f40). The unit's timer (slot 0xc, mark 0x1000) is set to the
thing's time, halved when the player has flag 0x40000000.

When the timer is out (0x42c740) the thing is made on the square the unit faces (its own
square plus the direction table at 0x4b7d70), by 0x40a0d0(type, class, the unit):
- trip mine: class 6 type 0x10, picture RES.001 0x34e (846), +8 = 0x10, the unit's owner;
- remote mine: the same with 0x11; security alarm: the same with 0x12;
- chemical bomb: class 7 type 4, lying there (its "held" flag cleared).
0x40a0d0 writes its third argument, here the unit's number, into both the amount (+0x62) and
the life (+0xca) of the new object. The unit is uncovered (0x4076a0) by laying anything but a
trip mine. The record's +8 is what the map files have as the frame: the maps' own mines have 16
there and their alarms 18. (The test after it, for a type 0x10 object with +8 = 0 under the
new thing, cannot be true of these.)

**A trip mine** goes off (0x40a530) when a being has stepped onto its square, in the being's
own step (0x432a70): the class 6 object there is of type 0x10, its owner is not the being's,
and its +8 is 0x10. No alliance is asked.

**A remote mine** goes off when its owner clicks it (0x472e60: the object under the pointer is
class 6 type 0x11 and the player's, and the game's "first selected" number, 0x4c6178, is 0;
the pointer changes over it by the same test, 0x46e8e0): order 0xdc to the mine, which calls
0x40a530. The game's help has one of the player's units selected for it.

**Going off** (0x40a530: once, the amount set to -1; then 0x44e890 and the object removed). On
the mine's square an effect object (class 8 type 0x1b, picture 0x353) and, on plain ground, a
scorched tile. Then for every object on the nine squares, a building ending a square's list:
- another mine there (type 0x10 or 0x11, not gone off) goes off;
- one dying or with flag 0x20 is passed over; the others are uncovered and take
  0x450e40's number: for a trip mine 60 on its own square and 30 on the others; for anything
  else a roll between the first two attack numbers (+0x10, +0x14) of the unit table's row of
  the mine's type, so for a remote mine row 17's 3 and 13: 4-13. Less the target's armour
  (+0xf2), and 3 more off a target whose attack kind (+0x78) is 3; a mine with status bit 8
  adds 3 instead.
- one of type 1 that lives is held for 80 steps; other units are told who attacked.

**A security alarm** (0x40cca0, each step): the 17 x 17 squares round it are looked through
for a vehicle that has an owner other than the alarm's and life, or a being of owner 0-4 other
than the alarm's that is not dying. At the first found the search stops: what stands on that
square is uncovered (0x4076a0: flag 0x800 for 160 steps, timer slot 0x10), the alarm's +8 goes
to 0x1d and sound 0x800200db starts unless it is playing. With none found +8 goes back to 0x12
and the sound stops. In the damage routine (0x44fb30) class 6 objects of types 0x1d, 0x1e and
0x12 lose life and are removed at 0; the other class 6 types take nothing.

In the engine (engine/sim.c, "mines and alarms"; ww2exe.c `ww2ExeLaid` reads the two tables):
the maps' mines and alarms are live; the list offers the two mines, the alarm and the bomb.
Different from the above: the unit stands beside the square named and the thing is laid on
that square; every unit an alarm finds is uncovered, not the first; an alarm has 50 life (the
help's number; see 0x40a0d0 above) and 1 armour; another owner's mines are never drawn (the
Detection skill is not in the engine); a click sets a Remote Mine off whatever is selected.
A mine spares its owner's units, buildings, walls and bridges ("Roads, walls and bridges",
damage). An alarm can be struck like a wall piece. Not done: status bit 8, the scorched tile,
the sound, the halved time.

#### Walking past corners (WARWIND2.EXE 0x4319d0, 0x40e940, 0x40e730, 0x409410, 0x47c6e0, read 2026-12-11)

A unit's step (0x4319d0) picks a direction and asks only whether the square ahead can be stood on
(0x40e730, which for a walker is 0x409410: the ground's value by 0x47c6e0, 0 rock, 1 land, 2
water, then the feature on the square and whatever stands there). The routine that walks round
something in the way (0x40e940) asks the same of each square it tries. Neither looks at the two
squares beside a diagonal step, so a unit goes corner to corner between two rocks. War Wind's own
rule in our path finder (a diagonal step needs both squares beside it) had been used for War
Wind II too; it shut map 11's start in among rock spires, which its briefing has the diplomats
walk out of. The engine now lets War Wind II step past corners, and its pieces of land join
corner to corner. War Wind 1 keeps its rule, which nothing marks as read from WW.EXE.

Map 48's end place (the leader within x 97-102, y 99-104, 0x4012c0) lies in land shut off by rock
by the game's own tables as well; how a person gets there is not found yet.

#### Roads, walls and bridges (WARWIND2.EXE 0x454260, 0x42fc60, 0x42f300, 0x4122a0, 0x47cbe0, 0x42c740, 0x455a60, 0x455d70, 0x4553f0, 0x42d1a0, 0x465460, 0x432a70, 0x4328d0, 0x4877a0, 0x44fb30, 0x44e890, 0x4548f0, 0x456020, 0x472e60, 0x43c030 order 0xdd, read 2026-12-09)

**On the maps.** 89 maps bring 2538 barricades and 1019 fence pieces (class 6, types 29 and
30), 10489 road pieces (types 31 the Human road, 32 the Yavaunian), 517 bridges (class 4) and
44 control bridges (class 5; on BORDOUT, BORDWAR, campaign map 20 and tutorial map 57, owners
1, 3 and 4, all with +8 = 0). Class 6 pieces are drawn from the editor archive's entry 6 +
climate; bridges from RES.001 entry 885, control bridges from 884 (frame 0 four corner posts,
frame 1 the deck).

**The orders** (0x42fc60 hands unit, class, type and price record to 0x42f300; the list and
the skills are in the table under "Mines and alarms"): 0x50 bridge (class 4), 0x51 control
bridge (class 5), 0x56 barricade (class 6 type 0x1d), 0x57 fence (0x1e), 0x58 road (0x1f).
0x42f300 wants the unit within two squares of the target both ways. For a bridge, 0x4122a0
wants the 2 x 2 squares from the target inside the map and each passing 0x47cbe0 with -10: the
cell's ground picture is of set 0, no object stands on the square, and the square's growth
number is 27 or more with table 0x4c77a8 not 0 for it. For a road, none of the eight squares
round the target is water (0x47c6e0 = 2). For a wall or road the stand test (0x409410) is
made only when the unit is in neither the target's row nor its column.

**Done** (0x42c740, when the order's time is out). A bridge: 0x40a0d0(0, 4, 0x32), picture
0x80010375, +8 = 0, life 100, the builder's owner, written on its four squares. A control
bridge: 0x40a0d0(0, 5, 0x32), picture 0x80010374, +8 = 1, life 200. A barricade: 0x455a60 with
grid 0x8c5440 and type 0x1d; a fence: 0x455a60 with grid 0x8bd440 and type 0x1e; a road by the
builder's side (0x465460): sides 1 and 2 lay type 0x20 (grid 0x8c9440), sides 3 and 4 type
0x1f (grid 0x8b9440), through 0x4553f0. A wall fails when the target cannot be stood on and
the being on it is not the builder. For a person (player flag 2 clear), after a wall or road
piece: if the line's end (+0x182) is in the piece's column or row, 0x42d1a0 gives the same
order for the next square towards it, as long as that square can be stood on (or is the
builder's) and has no bridge; otherwise the target (+0x62) becomes -1 and the order ends.

**Wall pieces** (0x455a60, 0x455d70). A grid byte per square: 4 the piece itself, 1 a piece to
the south, 2 east, 8 west, 0x10 north (0x4c4640 and 0x4c4648 hold the bits by direction).
Barricades join barricades, fences fences. The frame is 256 (barricade) or 274 (fence) plus
table 0x4c4500[byte] (32 numbers; -1 where bit 4 is clear). The two straight runs (west and
east; north and south) have two frames each, one taken at random. A new piece is
0x40a0d0(type, 6, 0x3c) with life 75 or 50. Removal (0x4548f0, 0x456020) clears the bits and
gives the neighbours their new frames. All 3557 wall pieces on the maps show the frame this
table makes of their neighbours.

**Road pieces** (0x4553f0). The square's byte becomes 0xf; the squares north, east, south and
west of it get |= 4, 8, 1, 2 (0x4c464c): a shoulder, an object of the same type, whose frame
is table 0x4c4580[byte] (16 numbers; the Yavaunian road's are 21 less). A byte of 5 or 10 (a
road on both sides) is drawn as two objects. Life 30; the damage routine takes nothing from
roads.

**Speed** (0x432a70, each step). The unit's own number (+0x136), +6 with player flag
0x10000000, -2 for each of the two food states, then by its movement kind (unit table +8,
exactly 1 normal, 2 roadster, 4 off-road): in trees (growth 0-8, 0x408c90) normal -2, off-road
+1; in bush (growth 9-59, 90-92, or 1000 up but 0x55a; 0x408c40) normal -1, roadster -2; in the
open roadster -1, off-road -2; and on top, with a class 6 object of type 0x1f or 0x20 on the
square, normal +1, roadster +3, off-road -3. Never under 2. The steps a square takes come from
table 0x4b7b40 by that number (0x4b7ae0 a second table of the same kind). Skipped for flag
0x200000, order 0xad and two more flags.

**The fence** (0x432a70, 0x4328d0). A being on a square with a type 0x1e object is bitten if
its owner is 0; not if the owners are the same; otherwise unless its owner is a computer player
(flag 2) and the fence's is 0 or a computer too. Every 4th step: rand % 6 + 2 through 0x44fb30
with armour counted; a unit of owner 0 or above 4 is also sent one square on. The path finder
(0x4877a0) makes a fence's square cost 400 times as much, one's own Trip Mine 300 times.

**Damage** (0x44fb30). Nothing when attacker and target have the same owner, unless the
game's Friendly Fire option (0x4bbd80: 0 in the file, kept with the game's settings under
that name) is on. A blast (0x44e890) hands the exploding object over as the attacker, so a mine spares its
owner's side. Classes 4 and 5 lose life and at 0 are removed with what stands on their four
squares; class 6 types 0x1d, 0x1e and 0x12 lose life and are removed at 0.

**The control bridge.** A click on one of the player's (0x472e60 case 5) sends order 0xdd,
which turns +8 between 1 and 0. Over water +8 = 0 counts as no bridge: a unit there that
neither hovers nor flies dies (0x44f000). Nothing else sends 0xdd.

In the engine (engine/sim.c, "walls, roads and bridges"; world_ww2.c makes the maps' pieces
THING_WALL of types 29-32 and bridges THING_BRIDGE of types 4 and 5, and keeps the land under
them in World.under; ww2exe.c `ww2ExePieces` reads the two frame tables): as above, and
different in this: the builder stands beside the square (a bridge: within two squares of its
corner); a wall goes on open land with nobody on it, a shoulder on open land only; the speed
number is one of the engine's levels, not the game's steps a square; a barricade has armour 3
and a bridge 1 (the help's numbers; the code's new records have none); the ground test for a
bridge uses the loader's table of what a unit can cross. War Wind II's land units now stay off
water: before this step nothing kept them off it. Not done: striking a bridge (only blasts
hurt one), the fence sending a creature on, the Friendly Fire option, thrown bombs sparing the
thrower's side, the builder being uncovered, computer players laying anything or working a
control bridge.

#### The machines a builder makes (WARWIND2.EXE 0x4896f0, 0x490fc0, 0x426d50, 0x426870, 0x46e0d5, 0x49bd80, 0x409410, 0x46dc20, 0x42fc60, 0x431340, 0x427630, 0x478ed0, 0x429780, 0x42d350, 0x49d990, 0x42c710, 0x407860, 0x43c030 order 0x60, 0x4319d0, 0x49ca40, 0x444cb0, read 2026-12-09)

**The list.** A number of the build list (0x4c6920) from 45 up is 45 + a unit type: the 45
building types come first. Each side's run ends with its machines:

| Side | Places | Unit types |
|---|---|---|
| 1 | 7-10 | 26 Burrower, 27 Stealth Cannon, 28 Attack Drone, 29 Scout Drone |
| 2 | 19-22 | 43 Hover Pod, 44 Hover Tank, 45 Chain Gun Mech, 46 Cannon |
| 3 | 32-35 | 58 Incinerator, 59 Viper, 60 Stingray, 64 Bio-Droid |
| 4 | 44-50 | 80 Ambulance, 79 Mortar Skiff, 78 Gun Car, 81 WASP, 82 Missile Tower, 83 Workbot, 85 Def. Satellite |

Place 51 holds 0. The click routine has an order for it (0xec, type 84, the Surv. Satellite),
but with 0 in the table the plate is asked as building type 0, which is not side 4's, so
nothing is ever shown there.

**Who may (0x490fc0 hands a unit type to 0x426d50).** The type has to be one of the builder's
side (12-30, 31-48, 49-65, 66-85) and not forbidden on the map (0x419160). Then the unit
table's word of buildings (field 26, as for a training) with more bits read here:

| Bit | Asks for |
|---|---|
| 0x1000, 0x2000 | the builder's Building at least 2, 3 (0x426050) |
| 0x4000, 0x8000, 0x10000 | its Construction at least 1, 2, 3 (0x425f40, Work Tools counted) |
| 0x20000 | the builder is a Techie (type 62) |

and the type's research bit (field 25, 0x426870). Short of the **unit table's** price
(resources, butanium, supplies with Use Food) the plate is shown crossed.

**The click (0x4896f0).** A plate sets a waiting order and a pointer; the Bio-Droid's order
(0x60) is given at once with no place. The pointer says how the machine is put down (0x46e0d5
draws the outline, red where the click is refused):

| Pointer | Types | Place |
|---|---|---|
| 0x19 | 26-29, 43, 45, 83, 85 | one square: land, no building, nothing laid on it but a road, nobody there (0x409410 with -4) |
| 0x15 | 44, 46, 58, 59, 78, 80, 81, 82 | 2 x 2 squares, all four land a unit can stand on (0x49bd80 with -6) |
| 0x16 | 79 Mortar Skiff | one square of water without a bridge and nobody on it, with land to stand on on one of the eight squares round it (0x46dc20) |
| 0x17 | 60 Stingray | 2 x 2 squares with no building, bridge or rock, exactly two of them water (0x49bd80 with -5) |

**The order (0x42fc60 turns the order number into the type and calls 0x431340).** The
builder has to be within one square of the place (two in one direction, by the way it faces)
or the order ends. There it pays (0x478ed0) from a table of its own, 20 bytes a unit type at
0x4c3ce8: resources, supplies, butanium. The table mostly repeats the unit table, but not
always: the Viper costs 5000 here and 4000 there, the Workbot's butanium is 0 here. What
cannot be paid ends the order. 0x427630 then makes the unit on the place with **1 hit point**,
on four squares when the unit table's size is not 1; a being (class 1) is the builder's
player's, a vehicle (class 2) nobody's until somebody gets in. With no free unit record the
person is told (string 1073). The builder's work timer is set to 8 steps.

**The work (0x429780's cases, 0x42d350).** Each time the timer runs out with the machine in
the 3 x 3 squares round the builder (0x407860), 0x49d990 adds 2 hit points up to the type's;
whole, the order is over, else the timer is set again to 8 / the type's hit points, at least 1
(0x42c710): every step. So a machine takes 8 steps and then half its hit points in steps, at
16 steps a second (a Hover Tank's 250: about 8 seconds). A machine out of reach ends the order
and keeps what it has.

**The Bio-Droid (0x43c030 order 0x60).** The Techie pays the unit table's price of type 64 at
the order, works 100 steps and is then a Bio-Droid itself.

**Speed 0.** The Stealth Cannon and the Missile Tower have speed 0 in the unit table. The
game's two walking routines end at once for such a type (0x4319d0, 0x49ca40) and an order to
go somewhere counts as done (0x444cb0): they stay where they are made.

**In the engine** (engine/sim.c `simMayMake2`, `simMakeRoom2`, `simOrderMake2`, `make2`;
engine/ww2exe.c `ww2ExeMakes`): as above, with the engine's one square a unit. A machine for
2 x 2 squares needs all four and stands on the first, a Stingray on the first of its block
that is water. The builder stands within one square of the machine's square, outside the
block, and is not paid for before it stands there. Ours or assumed: a machine does nothing
itself while its builder is at work on it (no rule for that was found in the code read); the
builder may stand on the block when the order is given and steps off; the game's count of made
units per player is not kept. Not done: the computer's players making machines, fliers' taking
off (order 0xab), the Surv. Satellite. (Repair of machines: "Repair, Take resources, Buy
influence and Hire in the bar".)

#### Spells and inventions (WARWIND2.EXE 0x489ce0, 0x48c740, 0x48a4e0, 0x48a590, 0x48a610, 0x48a6b0, 0x48aaf0, 0x48afb0, 0x48bc50, 0x425ef0, 0x429780, 0x4530e0, 0x48c880, 0x48cd60, 0x48a340, 0x489ee0, 0x48a010, 0x48a050, 0x46a820, 0x487e60, 0x408610, 0x44f000, 0x40cca0, 0x4012c0 and the 31 routines named by the table at 0x4c9658; read 2026-12-09)

**The spell table** is at 0x4c9658: 31 records of nine 32-bit numbers. Of them: 0 the order
number the caster is given, 1 the level, 2 whether it is done where the caster stands (1) or
on a square (0), 3 the mana, 4 the range in squares, 5 a time, 7 the routine. RES.000 strings
12 + n name them, RES.001 entry 692 frame n is the picture.

| n | spell | level | on a square | mana | range | time |
|---|---|---|---|---|---|---|
| 0 | Pathfinder | 1 | yes | 15 | 5 | 180 |
| 1 | The Eye | 2 | no | 40 | 6 | 90 |
| 2 | Nature Seeing | 3 | no | 50 | - | 25 |
| 3 | Earth Form | 4 | no | 75 | - | 180 |
| 4 | Regrowth | 5 | yes | 100 | 8 | - |
| 5 | Resurrection | 6 | yes | 300 | 5 | - |
| 6 | Great Earth Spirit | 1 | yes | 15 | 4 | 120 |
| 7 | Soothing Voice | 2 | yes | 25 | 6 | - |
| 8 | Ground Harvest | 3 | yes | 70 | 8 | - |
| 9 | Naga Rom's Touch | 4 | yes | 40 | 3 | 300 |
| 10 | Wind Spirit | 5 | yes | 85 | 6 | - |
| 11 | Implore For Help | 6 | no | 600 | - | - |
| 12 | Darkened Mind | 1 | yes | 15 | 8 | 60 |
| 13 | Anti-Magic Force | 2 | yes | 40 | 8 | - |
| 14 | Brain Blast | 3 | yes | 20 | 6 | - |
| 15 | Cerebral Stun | 4 | no | 60 | - | 6 |
| 16 | Will The Weak | 5 | yes | 20 | 1 | 300 (steps) |
| 17 | Worldly Sight | 6 | no | 350 | - | 15 |
| 18-21 | Poison Potion, Rage Potion, Oil Bomb, Enchant | 1-4 | no | 20, 15, 30, 30 | - | - |
| 22-30 | Rations, Defoliant Bomb, Fog Device, Cryo Bomb, Work Tools, Chemical Bomb, Medical Kit, Shield Armor, Teleport Device | 1, 1, 2, 2, 3, 3, 4, 5, 6 | no | 50, 30, 60, 40, 100, 70, 70, 70, 100 | - | - |

The times are seconds but for Will The Weak, whose 300 are steps of the game's 16 a second.

**Who has which** (0x46a820, the list in the panel). A unit's spell level is its skill 7
(record +0x11e). Its kind is the row the type's flags give in the table at 0x4c6378 (the one
the skill limits are in): row 0 for flag 0x800000, 2 for 0x1000000, 3 for 0x2000000, 1 for
0x400000, else 4. Words 12-17 of the row say how many spells each level adds and word 18 the
first one: row 0 spells 0-5, row 1 6-11, row 2 12-17, row 3 18-21 (four levels), row 4 22-30
with two at levels 1 and 3, stepping over the Fog Device (24), whose routine does nothing. The
unit has the spells of levels 1 to its own. With several selected the list is that of the
lowest level, and empty when they are not of one kind. The plates start at 505,96, 30 apart,
a new row after four, over a backing picture (entry 0x37e + side, frame 0x3d).

The types with mana (unit table field 18) and their kind and starting level: Shadow Dancer
(13) 70 mana, row 1, level 1; Shaman (20) 100, row 1, 1; Guru (21) 125, row 1, 2; Druid (23)
100, row 0, 2; Prime Minister (31) 70, row 2, 0; Alchemist (39) 100, row 3, 1; War Alchemist
(40) 80, row 3, 1; Psionic (41) 100, row 2, 1; Minister (42) 125, row 2, 2; Techie (62) 100,
row 4, 1; Professor (72) 70, row 4, 0; Inventor (73) 100, row 4, 2; types 97 and 98 (two
leaders) 120 and 150, rows 0 and 1, levels 3 and 6.

**Spell levels.** The player has two counters; the first is for rows 1, 2 and 4, the second
for rows 0 and 3. Seven bits of a building's research word raise them:

| bit | counter | up to | buildings |
|---|---|---|---|
| 21 | first | 6 | 23, 37 |
| 22 | first | 4 | 7 |
| 23 | first | 6 | 8 |
| 24 | second | 4 | 7 |
| 25 | second | 6 | 8 |
| 26 | first | 6 | 16 |
| 27 | second | 4 | 16 |

Such a research is listed only while the counter is above 0 and under that top; its picture
and name are those of research number 0x7d + the counter (frame 39 + counter of RES.001 693,
string 82 + counter), and done it adds one. Extended training raises a unit's skill 7 by one
while that is under the player's counter for its kind and under the row's limit (6, 6, 6, 4,
6).

**Casting.** The command (11) is in a unit's row when it has mana left, a spell level, is not
under a Soothing Voice and its player is not hungry (0x487e60). A click on a spell tests the
mana (string 1004 when short). A spell done on the spot runs at once; any other waits for a
click on the map, the caster walks until it is within the spell's range and then the routine
runs (0x48c880). A routine that finds nothing to do answers 0: the order ends, string 1051 is
shown and no mana is taken. Mana is taken by 0x48a340, which shares the cost over a chain of
casters linked for it; that is how the three spells that cost more than any caster holds are
paid. A player flag (0x80000000) halves every cost.
How the chain is made (0x48c740): when a spell is chosen, each other selected unit is given
order 0xf2, which links it after the caster (object +0x215 back, +0x219 forward). 0x48cd60
adds up the chain's mana against the cost. 0x48a340 counts the chain's units whose type has
mana, gives each the cost divided by that number to pay, and takes what one lacks, together
with the remainder, from those after it, as far as their mana goes; then it undoes the
chain. Mana comes back one a second for beings,
up to the type's (0x489ee0). A unit takes a spell only while fewer than two of the timed
effects are on it (0x48a010); 0x48a050 ends them all.

The routines look for their target with 0x408610, which walks the square's objects for a
being and passes over one that is inside a vehicle: a rider cannot be the target of a spell.

**What they do**, as far as read:
- Regrowth: the unit, vehicle or building on the square is at full life; on open ground trees
  and ground grow back.
- Resurrection: a dead being on the square stands up as the caster's with full life and mana.
- Great Earth Spirit: a being that burns no butanium gets state bit 8 for the time, 20 life
  (not past its full life) and one speed more (0x425a50).
- Soothing Voice: a being that is not a machine (type flag 0x40000) gets bit 0x10, with no
  timer. Its attack and cast commands are gone and it picks no target.
- Ground Harvest: on a butanium square, 5 butanium while the stock has room for them.
- Naga Rom's Touch: not a machine: bit 0x20, one life a second, 300 seconds.
- Wind Spirit: the caster is on the square at once, with half its life (at least 1).
- Darkened Mind: bit 0x80, sight 1 (0x4259b0), 60 seconds.
- Anti-Magic Force: every being in the area round the square (below) loses all effects, and
  its mana when its type is under 49. Nothing there: not cast.
- Brain Blast: the caster needs 11 life; 20 damage; a Bonca Fledgling that lives is held 80
  steps.
- Cerebral Stun: every unit of class 1 or 2 in the area round the caster, but for the caster
  and types with flag 0x200000: 5 damage and bit 0x200 for 6 seconds.
- Will The Weak: not on type 101; the caster needs 20 mana; the cost is all its mana up to
  90, and a roll of 0-99 not above the cost makes the being the caster's for 300 steps, after
  which it is nobody's (owner 0).
- Pathfinder (0x48a4e0): a being on the square with fewer than two effects gets state bit 1
  for the time (timer slot 7). In the unit's step (0x432a70, at 0x433395) that bit skips the
  block that changes the walking speed by the ground under the unit.
- The Eye (0x48a590): bit 2 on the caster for the time (slot 0x12). Each step, for the
  person's unit, the step searches within 6 squares as level 3 of the Detection skill does and
  marks the mines found as seen.
- Nature Seeing (0x48a610): for the person's caster, player flag 0x4000000 for the time
  (slot 0x1a, whose end clears the flag). The help: the player sees through the eyes of the
  map's neutral animals.
- Earth Form (0x48a6b0): the mana first, then bit 4 on the caster for the time (slot 0x13) and
  state 100, the change of shape. 0x425ef0 (a unit's stealth level) answers 3 while bit 4 is
  set. The click orders (0x40b420, 0x40be80) pass over such a unit; its command row (0x487e60)
  is only bit 24, Unmorph, which gives order 0x69 and so state 100 again. At the end of that
  state the shape flag (object +0x14e bit 0x200) flips; going back, a unit of type 12 or more
  loses all its effects (0x48a050), a creature only this one. When the timer ends, 0x48a050
  sets state 100 for a unit still in the shape. The help: a tree, which can see, heal and get
  mana back, but does nothing else, and turns back when attacked or made a spell's target.
- The Eye and Earth Form both make a unit easier to hit: in the attack at 0x4530e0 a target
  with bit 2 or 4 takes 3 more and its armour is not taken off.
- Resurrection (0x48aaf0): a being on the square in state 6 (a body) is taken away and a new
  unit of its type made there (0x427630) for the caster's player, with the type's full mana.
- Implore For Help (0x48afb0): a unit of a random type of the table's 104 for the caster's
  player, put on a random square 0-21 across from the view's corner, tried up to 500 times
  with the routine that finds a square for a unit (0x40e730). After 20 tries, and after 4
  water squares, it changes to a type of move kind 8 (one that floats).
- Worldly Sight (0x48bc50): for the person's caster, player flag 0x8000000 for the time
  (slot 0x1b). The drawing (0x40cca0) then draws every player's units as the person's own.
- The brews and inventions put their thing into a free place of the caster's hands: item
  types 2, 3, 5 (Poison, Rage, Oil) and 10, 7, 6, 13, 4, 1, 8, 12 (Rations, Defoliate, Cryo,
  Work Tools, Chemical, Medical Kit, Shield Armor, Teleport Device). Enchant turns Supplies
  into Rations, Resources into a Butanium Tank and a Butanium Tank into a Defoliate Bomb, marks
  everything held as enchanted, and costs 30 mana a thing held.

The area of the two area spells is a list of 73 offsets at 0x4b72a0 (pairs of 16-bit numbers):
a disc of about four and a half squares, with a few squares named twice and one left out.

**Code against the game's own hints.** The hints of the inventions name a price in resources;
the routines read take mana only, and neither the click nor the order takes resources. Not
checked against the running game (it is not running here).

**A lost vehicle's riders** (0x44f000). When a unit dies, what its slots hold is put down on
its square where the ground there is land (0x47c6e0 answers 1) and is gone otherwise. For a
vehicle the slots are its riders, so on land they get out alive.

**In the engine** (engine/sim.c "War Wind II: spells and inventions", engine/ww2exe.c
`ww2ExeSpells`): the three tables are read from the EXE. Done: Regrowth for units and
buildings, Great Earth Spirit, Soothing Voice, Ground Harvest, Naga Rom's Touch, Wind Spirit,
Darkened Mind, Anti-Magic Force, Brain Blast, Cerebral Stun, Will The Weak, the three brews,
Enchant's three changes and the eight inventions; Pathfinder (no speed change by the ground,
nor by hunger), The Eye (its owner sees others' mines within 6 squares), Nature Seeing (the
player's fog lifts where nobody's animals of types 0-11 see), Earth Form (stealth level 3, no
orders, no target, nothing to do; Unmorph, a blow, a spell on it or its time end it), the
weakness of both, Resurrection, Implore For Help and Worldly Sight (the whole map seen, every
unit shown whatever its stealth); casters joining; the spell levels, their research and the
extended training; mana by the second; map 9's flag; riders off a lost vehicle.
- Assumed: a player's two counters start at 1 (a research is only listed above 0); the spell
  level research costs what every research does; the end of The Eye ends all the caster's effects, and
  so does the end of Earth Form for a unit of type 12 or more (0x48a050, read as "end them
  all"); Brain Blast and Cerebral Stun take their life
  whatever the armour; a unit on a square the area list names twice is hit once (the game
  gathers the area's units into a list of at most 50 with 0x40dc20, which was not read); Naga
  Rom's Touch lasts the table's 300 seconds (the routine starts a
  timer with another number than the one its end stops); ending a Rage Potion by Anti-Magic
  Force also ends the death that waits for the drinker.
- Ours: Will The Weak is not cast on a leader, on a unit that has to live or on the caster's
  own; Enchant is refused with empty hands; Wind Spirit lands where the Teleport Device may;
  a unit to a square, so a rider gets the free square nearest the wreck within two, and dies
  with it when there is none; only the selected units that know the spell join it (the help
  says each must know a group spell), and casters of one kind selected together get Cast
  with the clicked one's list (the game shows the list of the lowest level); a body on a
  square somebody stands on is not raised; Implore For Help puts its unit within 11 squares
  of the caster (the view is not the simulation's) and never a type that floats or burrows;
  The Eye works for every player, Nature Seeing and Worldly Sight are kept for every player
  (the game: the person's only); the body taken is the last to fall on its square.
- Not there: the tree's picture (a unit in Earth Form is drawn as itself); trees and ground
  grown back; the doubled effect of an enchanted thing; the half price flag; no spells for the
  hungry; the computer casting; the sounds.

#### Repair, Take resources, Buy influence and Hire in the bar (WARWIND2.EXE 0x488de0, 0x487e60, 0x40b420, 0x46e8e0, 0x43c030, 0x42fc60, 0x431800, 0x429780, 0x42c1c0, 0x42c710, 0x407570, 0x425cb0, 0x407860, 0x408610, 0x465460, 0x42f830, 0x478ed0, table 0x48956c, read 2026-12-09)

**What a click on the bar does** (0x488de0, a jump table of 28 at 0x48956c). Some commands give
their order at once to everybody selected, some change the pointer and keep an order waiting
for the next click on the map, two open a list:

| # | command | pointer mode | order |
|---|---|---|---|
| 0 | Move | 0xc | 0 |
| 1 | Attack | 0xb | 1 |
| 2 | Stop | | 0x69 at once |
| 3 | Build | | (list) |
| 4 | Harvest | 8 | 0xf1 or 0xb |
| 5 | Store | | 0xc at once |
| 6 | Drop | 6 | 0xe or 0x10 |
| 7 | Fly | | 0xab at once |
| 8 | Land | | 0xac at once |
| 9 | Burrow | 0xc | 0xae |
| 10 | Detonate | | (nothing here) |
| 11 | Cast | | (list) |
| 12 | Hire | | 0x71 at once |
| 13 | Repair | 9 | 0x22 |
| 14 | Take resources | | 0x6f at once |
| 15 | Persuade | 0x1c | 0x72 |
| 16 | Tame | 0x1e | 5 |
| 17 | Group move | 0xc | 0x82 |
| 18 | Buy influence | | 0x6e at once |
| 19 | Unload | 6 | 0xe1 or 0x10 |
| 20 | Mount | 0x1f | 0xe0 |
| 21 | Pacify | 0x1d | 0xdf |
| 22 | Explore | 7 | 0 |
| 23 | Waypoint | | (a flag for the next clicks) |
| 24 | Unmorph | | 0x69, then 0x64 |
| 25 | Talk | | 0x7c |
| 26 | Purchase | | 0x7d |
| 27 | Berserk | | 0xe3 at once |

**Repair** (13). Offered (0x487e60) to a unit type with either of the two builder skills
(type table +0x84, +0x88). The click (0x40b420 case 0x22, the pointer's test 0x46e8e0 case 9)
takes whatever unit or vehicle stands on the square first: it has to be a machine (the type's
flag 0x40000), below its full life (0x425cb0), and of the repairer's side going by the two types
(0x465460), or of type 103 when the repairer is of side 4. Otherwise it takes the building
there: below its type's full life, of the repairer's side by type, and not one that somebody is
still putting up (0x407570). Nobody asks who owns the target. The machine types are 26-29,
43-46, 48, 58-60, 64, 78-85 and 103.

The repairer walks up (state 0x22, target at +0xb6). With the target on the square in front
(0x431800) it starts a timer; each time the timer runs out (0x429780) the target has to be
within the nine squares round the repairer still and the player pays 3 resources (0x478ed0), or
the work ends. Then the target gets 3 life. The time between two such steps is half the type's
building time divided by its full life, at least one of the game's steps (0x42c1c0; for a
machine half of 16 divided by its life, 0x42c710), so in practice one step. A building that
stood at no life becomes the repairer's player's with its first 3 life. A building stops at its
full life exactly; a machine stops once it is at or over it.

**Take resources** (14). Offered to a unit that is not in the air and not held and stands on a
square of a building whose type has the byte at +0x3d of the building table set: types 1, 2, 9,
11, 12, 20, 22, 23, 32 and 33, the stores. The order (0x6f) picks an amount of 100 to 999 at
random, limits it to what the building's owner has and takes it from that player, and puts a
thing of the resources kind (0xe) worth that much into the unit's first free hand.

**Buy influence** (18). Offered to the unit that is its player's leader (player record +0x45c).
The order (0x6e) does nothing at 5000 influence or below 2000 resources; otherwise it takes
2000 resources and adds 1000 influence, to 5000 at most. This is what shows that the player's
number at +0x404 is its influence.

**Hire** (12). Offered for a selected unit that belongs to player 9, or to player 11 when its
side by type is the person's (townspeople 87, 88, 92, 93 count as side 1; 89, 90, 94, 95 as
side 2; 86 and 91 as side 3), or is side 3 with the person of side 4. The order (0x71) ends in
the same routine as Persuade (0x42f830, "Hiring" above) with a price of 1500 resources, 1000
when the person's influence is 5000. That routine also adds 500 influence, to 5000 at most,
for every unit hired either way, and never hires a unit of type 0.

In the engine (engine/sim.c: `simRepairs2`, `simRepairAt2`, `simOrderRepair2`, `repair2`,
`simCanTake2`, `simOrderTake2`, `simCanBuyInfluence2`, `simOrderInfluence2`,
`simCanHireDirect2`, `simHireDirect2`, `hired2`; engine/ui2.c `ui2Commands`; engine/main.c
`command2`): the four commands as above. Ours or assumed:
- A player's side is the side most of its units and buildings are of when the map starts, or
  the side of the leader the campaign gives it (the game keeps it at +0x108 of the player
  record; what sets it was not read).
- A unit inside a building does not keep the building from being repaired, unless that unit is
  itself a machine to be repaired.
- A machine is repaired to its full life exactly (the game can end up to 2 over), and the case
  of 10 more full life that 0x425cb0 has for a flag is not there.
- "Still being put up" is a building site in the engine's sense.
- A unit gets onto a store's square by going into it: units are now let into their own
  buildings that have a door and into their stores (the game's own rule for entering was not
  read for this).
- Take resources needs a free hand and an owner with resources; the game makes the thing even
  with both hands full.
- Not there: the game's sounds for these, a flag (0x100000) the game sets on what is being
  repaired, repair of walls and bridges, computer players using any of the four. (The other
  commands have their own sections below; only Unmorph is not in the engine.)

#### Fly, Land and Unload; the pictures of vehicles and fliers (WARWIND2.EXE 0x49bad0, 0x428670, 0x477620, 0x427f30, 0x409360, 0x409230, 0x40e730, 0x43c030, 0x42fc60, 0x42e0f0, 0x434da0, 0x4319d0, 0x49ca40, 0x44fb30, 0x49c510, 0x49c070, 0x4533f0, 0x487e60, 0x488de0, read 2026-12-09)

**In the map file.** Bit 0x200000 of an object's first flag word (+90) says it is in the air.
On the shipped maps only Vipers (type 59) and WASPs (81) have it: 23 of them on ten campaign
maps, every one with an owner and riders; the fliers that are nobody's stand on the ground.
The way an object faces is the 32 bits at +238, 0 north and on clockwise to 7: 4 (south) for
everything on every shipped map, 3 for the Vipers.

**A vehicle's picture** (0x49bad0, called for class 2 by the drawing routine 0x477620). The
direction is the facing folded onto five (facing 5-7 are 3-1 mirrored); the Burrower (type
26) always has direction 0. A vehicle's set has 22 frames (ground vehicles), 27 (the
Burrower) or 37 (fliers and hovercraft):

| frames | when |
|---|---|
| 0-9 | standing or moving: two a direction (moving: the two take turns) |
| 10-19 | firing: two a direction |
| 20 | no life left (the wreck) |
| 21 | nobody's (nobody in it) |
| 22-31 | in the air: two a direction |
| 32-36 | taking off or landing (five, one direction) |
| 22-26 | the Burrower going under and coming up |

A flier's set has pictures on the ground only for the two directions it lands in (frames
6-9; 0-5 are empty).

**A flying being's picture** (0x428670). The Jump Troop's (47) and the Bio-Droid's (64) sets
have 59 frames: 0-43 as every being's, 44-53 in the air (two a direction), 54-58 taking off
or landing. The two satellites (84, 85; 50 frames) take off with 45-49.

**Who is offered what** (0x487e60). A type flies when its way of moving has bit 0x80, the two
drones (28, 29) aside. Fly (bit 7) when it is not in the air; Land (bit 8) when it is and may
land. Move, Group move, Waypoint and Explore only when the type does not only fly or the unit
is in the air (and it is no drone and has a speed). Unload (bit 19) for a vehicle with
somebody in it and for the mounted Cavalier (type 24); Mount (bit 20) for the Cavalier (19);
Burrow (bit 9) for the Burrower. Take resources is not offered in the air.

**May it land** (0x409360): never the two satellites; otherwise, taken as not in the air, it
must be able to stand on its square (0x40e730) and nothing else may be on the squares it
covers (0x409230). So in the game what flies does not hold a square on the ground.

**The orders** (0x43c030). Fly is 0xab: the unit stops, state 0xab, a counter from 0; the
animation routine (0x427f30) runs the counter to 5, sets the flag and sends the unit on to
where it was going. Land is 0xac, given only where it may land: it stops, faces 1 (a being)
or 3 (a vehicle), the flag is cleared at once and the counter runs from 4 down to 0.

**By itself.** One that only flies (way of moving exactly 0x80), on the ground, with an owner
or not a vehicle, takes off whenever it is to go somewhere (0x434da0, 0x4319d0, 0x49ca40),
when it is set upon (0x44fb30) and before it attacks (0x42e0f0). One that also walks stays up
until it is told to land; in the air and with its target in reach it lands first, if it may,
and where it may not it goes closer (0x42e0f0). A target in the air is given up by an
attacker whose kind of attack is above 7 (flame, by hand, freeze, laser, the lob of kind 12)
or that has flag 0x4000 (0x42e0f0). The Repair order (0x22) is not taken in the air. The
line-of-sight routine (0x4533f0) says yes whenever the shooter or the target is in the air.

**Unload** (the bar's 19: pointer mode 6, then order 0x10; 0xe1 for the mounted Cavalier). A
click on a square next to the vehicle: it turns that way and unloads; farther off: it goes
there first. Nothing happens while it moves. Each rider in turn is put down (0x49c510,
0x49c070) on the square given if it can stand there, else on the first of the eight round
the vehicle, from the one it faces on clockwise; if none will do the search goes on from the
squares the owner's own things hold, up to 50 of them. It stops at the first rider that finds
no place. With the last one out the vehicle is nobody's (owner 0), its supplies and butanium
come off the player's counts, and the in-the-air flag is cleared.

In the engine (engine/sim.c: `setFrame`, `setMover2`, `fly2`, `airFight2`, `simCanFly2`,
`simOrderFly2`, `simCanLand2`, `simOrderLand2`, `simCanUnload2`, `simOrderUnload2`,
`ridersOut2`, `unload2`; engine/world_ww2.c for the two map fields; engine/ui2.c
`ui2Commands`; engine/main.c `command2`): the pictures, the flag from the map, the three
commands, taking off before going or attacking, landing before striking, and who lets go of a
target in the air, as above. Ours or assumed:
- One level of squares: what flies still holds its square and nothing stands under it. A unit
  may land where its type could stand as a walker; one that only flies is taken to land where
  a unit on foot could stand.
- Taking off and landing take 15 steps of the engine's 30 a second (five frames of three
  steps); in the air the two frames of a direction take turns every three steps. The game
  goes by its own animation counter.
- On the ground a flier facing a direction it has no picture for shows direction 3.
- The satellites' pictures in the air (two a direction, four apart, frames 0-17) are read off
  the set, not from the code; 44 is taken as the one on the ground.
- Fly or Land ordered between two squares happens on the next square.
- Nobody gets into a vehicle that is in the air or taking off.
- A flier that walks, in the air with its target in reach over a place it may not land on,
  goes on towards the target as in the game. At the end of that way and still not able to come
  down (over water, over a building, over the building it was sent at), it makes for the
  nearest free square, up to eight off, that it could stand on and that has the target in
  reach, and lands there. The game's code has nothing for this that was read.
- A unit told where to go while it takes off goes there by air; told while it lands, on foot
  once it is down. A flier that gets into a vehicle is not in the air any more.
- Unload puts riders only on the eight squares round the vehicle. The engine counts supplies
  from what a player owns, so nothing is taken off for the emptied vehicle.
- Units that come into play later (trained, hired, made, put down) now move by their type as
  the map's own do, and a machine's picture animates; before this they were walkers with a
  still picture.
- Not there: two levels of squares and drawing fliers above everything; the line of sight that
  an airborne unit always has; flag 0x4000; a flier set upon taking off unless its stance makes
  it fight back; computer players giving any of the three
  orders; the sounds.

#### Berserk, Explore, Waypoint and Unmorph (WARWIND2.EXE 0x487e60, 0x472760, 0x4365f0, 0x40a590, 0x40d6b0, 0x425a50, 0x4260d0, 0x425be0, 0x44fb30, 0x432a70, 0x472e60, 0x46e8e0, 0x43c030, 0x402bf0, 0x472c80, 0x472bf0, 0x472c20, 0x472c30, 0x472df0, 0x47a310, read 2026-12-09)

The last four of the bar's 28 commands.

**Berserk** (27, bit 0x8000000). Offered to type 30, the Raging Spirit, while status bit 0x800
(record +0x48) is clear. The bar gives order 0xe3 at once to everybody selected (0x472760).
The order (0x4365f0) sets the bit, works the unit's numbers out again, puts a 250-step timer
on slot 0x11 (0x40a590: the Rage Potion's slot) and makes the unit stand. With the bit set:
- the damage it does is doubled (0x4260d0), its fire delay is times 0.75 (0x425be0, the
  factor the Rage Potion uses), its speed number is one higher, 7 at most (0x425a50);
- a hit on it does nothing (0x44fb30 leaves at once).
When the timer runs out (0x40d6b0 sets bit 0x20000 of the word at +0x5a) the unit's own step
(0x432a70) kills it, as it does after a Rage Potion.

**Explore** (22, bit 0x400000). Offered with Move. The pointer (mode 7) is one of eight arrows
by where it is from the unit (0x46e8e0); the click (0x472e60) gives every selected unit order
0xe5 with instruction 5 and that direction. Order 0xe5 (0x43c030) keeps the unit's old
instruction, sets the new one and starts the first leg. Instruction 5 is the wander
instruction ("What the code does for single maps"): legs of seven squares, the four straight
directions in a zigzag, a turn where it cannot go on. The unit still fights by its stance.
Stop (0x69) clears the instruction.

**Waypoint** (23, bit 0x800000). Offered with Move when 0x472c80 says the selection may have
way points: every unit a being or a vehicle (0x472bf0; else line 1009), none on its way (flag
2 of the word at +0x56; line 1006), and no more than sixteen (line 1007). The bar sets a
flag (0x4c6198) that does what holding ALT does: the following left clicks are way points
(0x47a310). Five squares are kept, the first the unit's own, so four way points for every
type (0x472c20 gives 5 for all). A point more than 50 from the one before is refused (0x472df0,
line 1008). A click on the last point again sends the way off; so does the fourth point.
This is War Wind 1's rubber band with other limits.

**Unmorph** (24, bit 0x1000000). Offered to a unit with flag 0x200 of the word at +0x14e (it
is in Earth Form) and not in state 100; it gives order 0x69 (as Stop) and then 100.

In the engine (engine/sim.c: `simCanBerserk2`, `simOrderBerserk2`, `simCanExplore2`,
`simOrderExplore2`, `simExploring2`, `simDir8`, `roam2`, `unroam`, the War Wind II cases of
`simWayCheck` and `simWayLimit`; engine/ui2.c `ui2Commands`; engine/main.c `command2`,
`wayBarAt`, the waiting click 2009): Berserk, Explore and Waypoint. Ours or assumed:
- Nothing at all hurts a berserk unit (blasts, mines, fences and spells too; the code read
  is the hit routine's).
- The speed is one of the engine's levels up.
- Any order ends Explore, not Stop alone (how the game's other orders treat the instruction
  was not read). The wandering is the engine's simplified one.
- The direction is taken from the unit's square to the square clicked, in eight sectors.
- After Waypoint in the bar a right click gives the way up; a click on a selected unit makes
  the way a patrol, as with ALT in War Wind 1.
Not there: Unmorph (Earth Form is not in the engine); the eight arrow pointers; the flash and
sound of Berserk; computer players using any of them.

#### Burrow (WARWIND2.EXE 0x487e60, 0x488de0, 0x40b420, 0x43c030, 0x427f30, 0x42fc60, 0x42e0f0, 0x444cb0, 0x42d770, 0x453ae0, 0x432a70, 0x49bad0, 0x481c50, read 2026-12-09)

Burrow (bar picture 9, bit 0x200) is offered to type 26, the Burrower, by its type alone; the
bar puts the pointer into mode 0xc and a click on the map gives order 0xae. The hints are
RES.000 2838-2840.

**The order (0x43c030, case 0xae).** The square clicked is taken as it is where the Burrower
could stand on it (0x47c6e0) and nothing of class 3 is on it. Otherwise the square next to it
towards the Burrower is tried, and so on until one will do or the Burrower's own square is
reached. That square is the one waypoint of its way; the state is 0xae.

**Going under (0x427f30).** In state 0xae a counter goes 0 to 5, one frame each; at 5 the
state is 0xad. The picture (0x49bad0) is frame 22 + the counter, so 22-26.

**Under (state 0xad).** The way goes straight to the square: the way finder (0x444cb0) and the
step's test of the next square (0x42d770) are both skipped for 0xae and 0xad. Meanwhile:
- a click on the map gives it no order (0x40b420) and its bar is empty (0x487e60, also in
  0xae and 0xaf); a group with one in it loses the commands the rest would share (0x487d00);
- it is no target for anybody (0x453ae0, with 0xae and 0xaf);
- what lies on the ground does not touch it: the step's tests for fences, mines and the like
  are skipped (0x432a70);
- its owner hears a sound of its own, 0xd9, where others hear nothing (0x481c50).
When it has arrived (0x40e730) and its type may stand on the square (0x409230), order 0xaf:
the counter runs back from 5 to 0 with the same frames and the state is 0 again, or 1 where a
flag (0x80) says it was on its way to attack. Where it may not stand it stays under.

In the engine (engine/sim.c: `simCanBurrow2`, `simOrderBurrow2`, `simBurrowed2`, `burrow2`,
`upAt2`, the under cases of `setMover2`, `setFrame`, `selfTarget`, `fight`, `mineCheck`;
engine/ui2.c `ui2Commands`; engine/main.c `command2` and the waiting click 2008): the above,
with those inside travelling along. Ours or assumed:
- Each of the five frames lasts three steps, as taking off does.
- Under the ground the Burrower still holds its square (one level of squares, as with
  fliers), so its way goes round other units, not under them. It goes under everything else.
- It is not drawn while it is under (whether the game draws it was not read).
- Where its way ends on a square it may not stand on, it makes for the nearest free square
  within eight where it may. The game waits there.
- A blast does not reach it under the ground; nobody gets in or out while it is in the ground.
- An order given while it goes under is dropped.
Not there: the attack on coming up (flag 0x80), the owner's sound, computer players using it.

#### Tame, Pacify and Mount (WARWIND2.EXE 0x487e60, 0x472760, 0x40b420, 0x43c030, 0x42fc60, 0x42dd30, 0x42e0f0, 0x453f40, 0x4264e0, 0x4293a0, 0x49c070, 0x450ed0, 0x44f000, 0x4252f0, 0x4518d0, read 2026-12-09)

All three hang on skill 0, Animal handling (unit record +0x102, the first of the ten). Types
that have it in the table: Cavalier, Druid, both Herdsmen and Elder Mates 1; Techie, T. Safien
and Zoo Keeper 2; Zoologist and Wenda of Ohio 3. No type has 4; the roll below allows for it.

**Who is offered what (0x487e60).** Pacify (bar picture 21, bit 0x200000): the skill above 1.
Tame (16, bit 0x10000): the skill above 2 and the unit's count of tamed animals (+0x1fe) below
the skill less 2, so one animal at 3. Mount (20, bit 0x100000): type 19, the Cavalier, with
no test of the skill (the help speaks of level 2). Unload (bit 0x80000): also type 24, the
mounted Cavalier. The bar's click (0x472760) puts the pointer into modes 0x1d, 0x1e and 0x1f;
the hints are RES.000 118 (Tame) and 122 (Mount).

**The click (0x40b420).** Pacify needs a being (class 1) on the square, or the order is
dropped; Mount needs that being to be type 0, a Bonca, whoever's it is; Tame takes its target
the way Attack does (orders 1, 3 and 5 share the code). The order routine (0x43c030) has no
case of its own for 0xdf (Pacify), 5 (Tame) or 0xe0 (Mount): the unit gets the order as its
state, the being as its target, and walks up.

**Pacify (0x42fc60, case 0xdf).** With the handler's skill above 1 and the target a being of
a creature type (below 12): the target stops and lets go of its own target (0x453f40), its
stance becomes 3 (evasive), and a counter at +0x10 is set to 5 (it flashes). The handler stops
either way.

**Tame (order 5; 0x42e0f0, the blow at 0x42dd30).** Order 5 runs as an attack. At each blow:
no target, a target that is no being, or one that has an owner, and the tamer just stops.
Otherwise a number 1-100 (0x4252f0) is rolled against (skill x 2 - 2) x 15, which is 60 at
skill 3 and 90 at 4 (the help says 70 %). A roll that is not above it: the animal stops, is
the tamer's player's (its flags become 0x200), the tamer's count goes up and the animal's
+0x1fe names the tamer. The blow of the tamer's own attack is then struck in either case; a
tamed animal flashes and the tamer stops, an untamed one is attacked again (and rolled for
again at the next blow). The count goes down when a tamed creature (type below 12, or 0x65)
dies (0x44f000) or changes hands (a routine just before 0x48a340).

**Animal handling 1 (0x450ed0).** A creature does not pick, by itself, a unit whose Animal
handling is 1 or more, unless what the creature is already after is after it.

**Mount (0x42fc60, case 0xe0).** The target is a being of type 0: the rider gets the "inside"
flag (0x20) and is taken off the map (0x409090); the Bonca's +0x1e4 is set to 24 and 0x4264e0
makes it that type (its life keeps its share of the new full life; its skills are the new
type's); it is the rider's player's; +0x1e4 then holds its old owner and +0x1e8 the rider; what
the rider holds goes into the mount's free places; the selection goes to the mount. A map
file has the same two fields (file +488 and +492): all 69 mounted Cavaliers on the shipped
maps name a rider and have old owner 0.

**Getting off (order 0xe1, which Unload gives for type 24).** The rider faces 3 and is put
down at or beside the mount (0x49c070). If that works: what the mount holds is put on the
squares round it, from the one it faces on clockwise (0x4293a0); it is type 0 again (0x4264e0)
and its old owner's; the rider field is cleared.

**What they leave (0x44f000).** With Use Food a dying Bonca or Elder Bonca (types 0, 2) leaves
Supplies (item kind 9) worth 400-599; a dying Ionic Brakus (type 10) leaves Resources (kind
14) worth 600-999 whether Use Food is on or not.

**To hit what is in the air (0x4518d0).** The chance to hit is 20 lower against a target with
the in-the-air flag (0x200000). (Found while reading the blow; it belongs to the section above.)

**Not found in the code that was read.**
- What happens to the rider when a mount dies: 0x44f000 puts down only what the dying unit
  holds (+0xba). The help says the Bonca dies and the Cavalier is on foot again.
- How a Rook (type 25, class 2) is made. The help says a Cavalier turns an Elder Bonca into
  one; the Rook is in no training list (0x493c80) and in no builder's list, and the Mount
  click takes only type 0. Six stand on the shipped maps. 0x4937d0 lists the Animal Training
  upgrades (0x98-0x9a) for types 24, 25 and the creatures.

In the engine (engine/sim.c: `simCanPacify2`, `simOrderPacify2`, `simCanTame2`,
`simOrderTame2`, `tame2`, `simCanMount2`, `simOrderMount2`, `animal2`, `dismounted2`,
`groundItem2`, the creatures' part of `fight`, the death code in `hurt`; engine/ui2.c
`ui2Commands`; engine/main.c `command2` and the waiting clicks 2005-2007): all of the above.
Ours or assumed:
- A unit sent to pacify or mount stands within one square of the animal, both of them on
  their squares, and gives up after eight tries to get there. The game acts wherever the walk
  ends.
- Tame is not taken at all for a target that has an owner (the game takes it and the first
  blow stops it). A tamed animal that was fighting back lets go of its tamer.
- A pacified creature (stance 3) picks no target by itself. The game sets the stance; that
  creatures act on it this way is the engine's own rule, since creatures do not use the
  stances code here.
- The rider of a killed mount is on foot on the nearest free square within two, as a rider of
  a wrecked vehicle is (from the help, see above).
- What a mount held when its rider gets off is put down from its own square outward, not from
  the square it faces.
- A tamer's count also goes down when its animal dies as a mount.
- The game's "flash" counter is not drawn.
Not there: making a Rook; the supplies counts the game adjusts on mounting; a mount's rider
as a hero place's unit; computer players using any of the three; the sounds.

#### Stances (WARWIND2.EXE 0x432a70, 0x436130, 0x494f40, 0x4943e0, 0x450ed0, 0x42e0f0, read 2026-12-09)

Every unit and vehicle has one of four stances, a 16-bit number at +496 of its map record
(+0x1ec in memory): 0 aggressive, 1 defensive, 2 reactive, 3 evasive. On the 89 maps 4329 units
have 0, 6956 have 1, 413 have 2 and 23 have 3; everybody to be rescued (player 10) is reactive.
A unit made during play gets its type's stance from the unit table (16 bits at +180 of the
type's record): defensive for most leaders and a few others, evasive for six types, aggressive
for the rest.

Each step (0x432a70) the number is turned into three bits of the unit's second flag word
(+338 in the file): 8 for reactive and evasive, 0x10 for defensive and evasive, 0x20 for evasive
alone. The code tests the bits:

- **8, does not look for a fight.** Every 16 steps (staggered by unit number) an idle unit of
  players 0-4 without the bit looks for a target (0x494f40): the nearest object in its sight
  (the type's sight, more with an upgrade or in a tower) that passes 0x4943e0: a unit, vehicle
  or standing building of players 1-4, of another player that is not an ally, that it can see,
  where one of the two players has the first bit of its player flags set (taken to be: is a
  person). The members of its group that are idle attack the same target. The computer's own
  unit loops (0x498800, 0x4989b0) do the same for its players. A nobody's unit that is
  reactive never looks.
- **0x10, holds its ground.** When its target is out of reach (0x42e0f0) such a unit gives up a
  target it took by itself (a fourth bit, 0x80000000, marks those) instead of walking after it;
  an attack it was ordered to make it follows.
- **0x20, gets away.** Fired on (0x450ed0), it first tries to run from the attacker's square
  (0x453d80) and fights only if that fails or the attacker is where it can be hit.

0x450ed0 is the answer to an attack: own units, vehicles and buildings in a box round the one
attacked (a square max(6, sight) across for a being, 5 for a vehicle) that are free to do so
are sent at the attacker; one holding its ground only if the attacker is in its reach.
0x446d30, which calls it, compares the two sides' strength first: a unit with bit 8 facing more
than twice its strength walks away instead, and a leader under half its life does too.

The four orders (0x436130 and the three after it) set the number for a unit or vehicle; a
click on the map with a modifier held steps a unit's stance on by one (not in the engine).
On the play screen the four buttons are frames 24, 26, 28 and 30 of the side's kit, 30 apart
from 505,223; the stance the unit has is framed from x to x + 27, 223 to 250, two pixels thick,
in a colour that goes from 8 to 15 and back.

The map file ends with two markers, each a block of one 4-byte record (x and y as 16-bit
numbers, 200 for none): the end marker 372 bytes before the end of the file, the start marker
143 bytes before it. Between them is a 50-record block (not read); after the start marker come
the four arrays of what the map lets each side make (below).

At a mission's start (0x475d50) the person's leader is their unit of a leader's type; where they
have none, the unit standing on the start marker (also one riding in a vehicle there); where
nobody stands there the game makes one on it: on a campaign's first map the side's first leader
type (12, 31, 49, 66), later the type the leader had on the map before.

The mission's set-up (0x422a80) also gives each player its computer routine ("The computer
players" above).

After a won mission the game mostly goes to the next in the table; it skips one after some maps
by how the mission ended (0x4601c0), and a campaign ends after its twelfth map or after maps 11,
22, 23 and 35. Not followed in the engine yet: it plays the twelve in the file's order.

`map2render MAP RES001 RES008 OUT.png [SHRINK]` draws any of the 89 maps: terrain, square
features and objects (env WW2_CLASS=n draws one class, WW2_ANCHOR="x,y" moves the anchor, for
fitting against screenshots).

## War Wind II's play screen

Read from WARWIND2.EXE (0x466460 the frame and the top, 0x466dd0 the selected thing, 0x44c6d0
words in a box) and from the pictures; not yet compared with the running game. The game's
resource numbers are 0x8000 + archive in the high word and the entry in the low: 0x8001037e is
RES.001 entry 894, 0x800000f7 string 247 of RES.000.

**The kit.** RES.001 entries 895-898 (894 + side: S.U.N., Overlords, Marines, Descendants) are 62
frames each, every frame stored with its place on the 640 x 480 screen
(`D3GR_LIST=1 build/d3grdump ... 895` lists them):

| frame | place, size | what |
|---|---|---|
| 0 | 0,0 640 x 26 | the top bar |
| 1 | 478,0 162 x 457 | the side panel (from x 488 below the top bar) |
| 2 | 0,457 640 x 23 | the bottom bar: one line of words at 13,465 |
| 3 | 379,3 | the supplies box, drawn with "Use Food" |
| 4 | 5,5 | drawn over the help button when a flag is set (taken as: lit) |
| 5 | 497,29 | a button at the panel's top left, lit |
| 6 | 605,67 | the influence marker; drawn (influence x 41 / 5000) pixels higher |
| 7-14 | 492-514, 56-72 | four small buttons, plain and lit: the leader's songs |
| 16 | 506,96 116 x 87 | the selected thing's plate: name box, picture box, bar |
| 17 | 537,184 | the mana bar's box |
| 18, 19 | 507,123 and 507,158 | butanium and supplies used, a number in each |
| 20 | 597,121 | a round slot for the unit's state pictures (entry 893) |
| 21, 22, 23 | 517,197 552,196 588,196 | armour, magic skill, attack: a number in each |
| 24-31 | 505-595, 223 28 x 28 | four buttons, plain and pressed: how the unit behaves |
| 32 | 508,254 | a carry slot; the next ones 46 pixels to the right |
| 36 | 506,96 116 x 22 | a name plate alone (a building's lines) |
| 40 | 500,92 128 x 229 | a plain plate over the whole middle |
| 41 | 602,23 | a ring round the influence marker at 5000 |
| 42, 43 | 0,26 and 632,26 8 x 431 | the map's left edge; its right edge with the panel hidden |
| 44-60 | 512,224 | small pictures for the slots |
| 61 | 28 x 28 | the plate under a list's button (research: column at 506, from 119, 28 apart) |

So the map shows between x 8 and 488, y 26 and 457 (480 x 431, 20 squares by 18). The panel's
boxes, measured on frame 1: the leader's name 507-620 x 4-22, picture 538-588 x 26-76, health
538-588 x 81-87, the influence column 605-617 x 28-79, the minimap 499-627 x 324-452.

**The top.** Resources in the middle of a box 98 wide at 37,7; butanium at 208,7; with Use Food,
supplies at 379,7. Font RES.001 876; butanium and supplies are written in 877 (another colour)
when the stock is not below its limit. A glyph's step is its x offset plus its width, as in
War Wind. The leader (the player's record +0x45c): picture entry 742 + unit type at 539,27, name
(the unit's own, else string 247 + type) in a box 108 wide at 506,7, health a bar at 540,83, 4
high and up to 48 long (hit points x 48 / full, rounded, at least 1), colour 0x4d.

**A selected unit.** Plate 16; name in a box 115 wide at 506,101; picture 742 + type at 539,120;
health bar at 540,176; if its type has mana, frame 17 and a bar at 540,187 in colour 0x0f.
Another player's unit shows only its side: string 459 + side and picture 904 + side. Numbers,
each in the middle of a small box: butanium used at 507,125 and supplies used at 507,161 (23
wide); armour at 517,202; the magic skill at 552,203 when it has one; attack at 588,203. The
attack number is, for the close and the far attack, half of (lowest + highest roll) x rolls;
the mean of the two where a type has both, half of the one otherwise; then what the unit's
state and its player's songs add (0x4260d0, not in the engine).

**A selected building.** The same plate; name string 613 + type at 509,101; picture entry 697 +
type at 539,120; health bar at 540,176. For the player's own the research list follows (see
Research), and with Use Food off three or four lines about its supplies on frame 36.

The four buttons of frames 24-31 are the unit's stance (hints 193-196: aggressive, defensive,
reactive, evasive), at 505, 535, 565 and 595, 223, each 28 square.

Not read yet: the minimap's drawing, the skills page of a unit (frames 54 on), the hidden panel.

## War Wind II's orders on screen

Read from WARWIND2.EXE (0x487d00 and 0x487e60 the command bar, 0x4878e0 its drawing, 0x469340
the panel's middle, 0x469d90 on the build lists, 0x468410 a building's list, 0x47b090 the
pictures, 0x471f00 the clicks, 0x456130 the hints); not yet compared with the running game.

**The command bar** is War Wind's: a right click on a selected unit of the player's opens a row
of 24 x 24 pictures on the unit's own row, from the square to its right where the unit stands
in the view's left twelve columns, else from the square to its left and leftwards, so that the
first command is always next to the unit. Pictures: RES.001 entry 696, frame = the command's
number, + 28 for the one the pointer is on; its name is RES.000 string 102 + number, the key in
angle brackets. The 28 commands: 0 Move, 1 Attack, 2 Stop, 3 Build, 4 Harvest, 5 Store, 6 Drop,
7 Fly, 8 Land, 9 Burrow, 10 Detonate, 11 Cast spell, 12 Hire, 13 Repair, 14 Take resources, 15
Persuade, 16 Tame animal, 17 Group move, 18 Buy influence, 19 Unload vehicle, 20 Mount, 21
Pacify animal, 22 Explore map, 23 Waypoint move, 24 Unmorph, 25 Talk to, 26 Purchase, 27
Berserk. Which a unit is offered:

- Move, Group move and Explore: its type moves (and a flyer's kind only in one of its two
  states); Waypoint move with them when 0x472c80 says so ("Berserk, Explore, Waypoint and
  Unmorph").
- Attack: the type's kind of attack is not 13 (none), and the player's flags 0x90000000 (two of
  the leader's songs, it seems) are off.
- Stop: it has an order.
- Build: the type has the Building or the Construction skill and the unit's own is above 0;
  Repair with the type's skill alone.
- Harvest: the unit has the Building or the Construction skill at all, be it 0; and the Workbot.
- Store: it carries resources; Drop: it carries anything.
- Take resources: it stands on a building that stores them (table byte +69).
- Cast spell: it has mana and a spell level.
- Persuade: its Persuasion skill is above 0. Pacify with Animal handling above 1, Tame above 2
  while it has tamed fewer than the skill less 2.
- Buy influence: it is the player's leader. Fly, Land, Burrow, Mount, Unload, Berserk: by type.
- Hire is what a unit that belongs to nobody (owner 9, or 11 of the player's side) offers.

With several units selected the bar has what all of them are offered, never Build or Mount,
and Stop if any has an order. The lists are kept apart by a number: 0 these commands, 1 the
buildings, 2 the spells, each with its own routine for a click.

**The build list.** Build puts a list in the panel's middle in place of the unit's plate: a
plate (kit frame 61) every 30 pixels from 505, four to a row, rows 32 apart from 96, the picture
2 pixels in. A side's list is a run of the table at 0x4c6920 (52 numbers: places 0-10 the first
side, 11-22, 23-35, 36-51): building types, then from 45 up 45 + a unit type, the side's machines
("The machines a builder makes").
A place's picture is frame = place of RES.001 entry 690 and its hint RES.000 string 130 +
place. After them come nine things laid on the ground, pictures entry 689 frames 0-8 and
hints strings 2-11: road, barricade, fence, bridge, control bridge, the mines, alarm and bomb.
Each is asked of the game's "may it be built" (0x490fc0, 0x454260). If only what the player
has is short (influence, resources, supplies, butanium: bits 28-31 of the answer, messages
954-957) it is shown with a cross over it (entry 693 frame 112) and a click says which;
anything else missing (skill, buildings, research) and it is not shown, the others closing up.

**A building's list** is drawn with the selected building's plate, in three columns:

- left, plates at 506 from 119 down, 28 apart: the researches it offers that the player has
  not got (command 0x68 + bit). Pictures are entry 693, frame 18 + bit, hints string 43 + frame.
- middle, at 550 from 188 down: up to three trainings (the building table's unit types at +82),
  shown when the type's research is known and the buildings it needs stand. Frames, by type
  trained into: 18 0, 20 1, 22 2, 30 3, 37 4, 39 6, 41 5, 47 7, 48 8, 54 13, 56 12, 61 11, 62 10,
  63 14, 65 9, 72 17, 74 16, 76 15.
- right, at 594 from 119 down: extended training (frame 45) at the buildings with bit 0x800 of
  the table's +70, the eight town centres; then what the researched upgrades let it grant
  (the cybernetics: frames 34-36 with hints 99-101; an animal's or a vehicle's: frames 46-53).
  At 594,287: making it the greater building (frame 55, command 0xa1).

The same cross marks what the player cannot pay for, and everything while the building is busy
(message 958). A click on a research or on the greater building orders it at once. A click on
a training or a grant changes the pointer, and the next click on a unit gives it the order.

In the engine (engine/ui2.c, main.c): the bar with Move, Attack, Stop, Build, Harvest, Store,
Drop, Cast, Hire, Repair, Take resources, Persuade, Group move and Buy influence, by the pointer
or the key; the build list with the side's buildings; a
building's researches, trainings, extended training and greater building. A right click on a
unit that belongs to nobody hires it where a selected unit can (ours), and one on butanium
sends the selected Workbots there. Of the things laid on the ground the list has the two mines,
the alarm and the bomb. Talk to and Purchase are in the bar of any unit that has words or
sells, whoever owns it ("What the code does for single maps"). Not there: the other commands,
the grants, the changed pointer (the bottom line names the order that waits instead).


## WW.EXE data tables (War Wind 1)
WW.EXE (GOG build, md5 6c76007334d1bbd37f759cc796a8a8f7) keeps the unit and building stats as plain
tables in its data section (DGROUP, file offset 0x91000 = address 0x4b0000). They were found by
searching that section for known prices and sprite numbers; no code was read. `tools/ww1tables.py`
prints them (output goes under `out/`, it is game data).

**Units:** 71 records of 32 bytes at 0x4b3c38, indexed by unit type; RES.000 string 346 + type
is the name. Offsets in the record:

| off | size | meaning | evidence |
|---|---|---|---|
| +0 | u8 | group: 1-10 position in the race's block (1 leader, 2 worker ...), 11 creature, 12 hero, 13 summoned | cycles 1-10 per race |
| +1 | u16 | hit points | Initiate 40, Cavalier 55, Slinck Weed 60; matches the share of the bar one weed hit took [seen] |
| +3 | u8 | probably speed level (6-10) | Initiate 7, Cavalier 10, Shaman and Shadow Dancer 9; how it maps to px/s is open |
| +4, +5, +6 | u8 | melee attack: low, high, bonus. A hit rolls low + 1 .. high, plus the bonus | dice routine 0x429a28 called with them (0x45b938) |
| +7, +8, +9 | u8 | ranged attack: low, high, bonus (0 for melee units) | the same, for a ranged attack |
| +11 | u8 | melee aim: added to the chance to hit in melee | hit routine 0x45c3cc |
| +12 | u8 | ranged aim: taken off the chance to hit at range | the same |
| +16 | u8 | armour: copied to each unit as it is made (unit data +0x1b), taken off each hit on it | object set-up 0x447c69; hit routine |
| +10 | u8 | probably delay between attacks, in 1/30 s | 20-30; hits came every 1-1.4 s [seen] |
| +13 | u8 | attack range in squares (1 = melee) | mages 6-8 |
| +15 | u8 | probably sight | |
| +18 | u8 | mana (spell casters) | Shaman 85, Guru 110 |
| +19 | u16 | RES.001 sprite entry; +21 u16 0x8001 | the 14 entries measured in-game all match |
| +23 | u16 | price: hire for base units, training for advanced ones | Initiate 900, Shaman 100 [seen]; Cavalier says 800 but hiring cost 1000 [seen]: open |
| +25 | u8 | probably the unit it is trained from (by position) | |
| +28 | u8 | ability flags (not decoded) | |

**Buildings:** 28 records of 24 bytes at 0x4b5e50. Records 0-23 are the four races (Tha'Roon,
Obblinox, Eaggra, Shama'Li), six each in the order courthouse, inn, home, war college, technical
facility, arcanery; 24-27 are four more not yet identified. +3, +4 footprint (probably, in
cells), +6 u16 RES.001 sprite entry (112 + record), +8 0x8001, +10 u16 price (all 24 match the
hint prices), +12 build time in units of about 18.5 s at default speed (Sanctuary 10, Hostel 9,
Shelter 5 fit [seen]; the Temple says 10 but took 140-145 s: open), +21 u16 probably hit points.

A third table holds the vehicles: see Vehicles (WW1).

## Unit animation (War Wind 1, seen in the game)
Matched frame by frame against the Shama'Li Initiate (RES.001 entry 59) walking in all eight
directions in the test scenario (exact pixel matches). The first 20 frames of a unit's sprite set
are 5 directions x 4 walk frames: 0-3 north, 4-7 north-east, 8-11 east, 12-15 south-east,
16-19 south. South-west, west and north-west use the south-east, east and north-east frames
mirrored. Within a direction the walk cycle goes 2, 3, 2, 1, 0, 1, moving on about every 4 pixels
walked (one cycle per square), and frame 2 is the standing pose; a unit that stops keeps its last
frame. Units start a mission facing east (frame 10). A mirrored frame is drawn at
x = square + 31 - (frame x - 147 + width) (two samples gave 31, one 30).

Frames 20-39 are the attack, 5 directions x 4 frames in the same order (20-23 north ... 36-39
south), about 3 game steps (1/30 s) per frame; afterwards the unit shows its standing pose.
Frames 40-43 are falling, about 10 steps per frame, and 43 is the body left on the ground. Seen
with an Initiate attacking a Slinck Weed northwards at about 21 captures a second: attacks began
1.23-1.45 s apart, i.e. the swing (about 0.36 s) plus the table's delay (30 steps = 1 s), and the
first attack came as soon as the unit arrived. Which attack frame lands the blow is not known
(the engine uses the third). The Cavalier's set adds frame 44, the rider alone. Assumed, not yet
checked, for the other races' units and the other attack directions.

Creatures (types 0-11, sets 28-39 as the unit table says): the sets of 44 frames or more (Bonca,
Bonca Fledgling, Dinge Vermin, Foul Fess, Rubble Fiend, Slinck Weed, Snipethorn) use the same
layout; the Slinck Weed was matched in the game (standing south = 18, attacking south = 36-39).
The 48-frame sets add 44-47: the creature lying low (a weed bud, a pile of rocks) and getting up. In War Wind II other creatures' sets have 48 frames too
(the Bonca Fledgling's, the Ionic Brakus's); there the engine lets only the Rubble Fiend and the
Slink Weed lie low (assumed; the game's code for it not read).
The weed showed 44 until the Initiate stepped next to it, then 45, 46, 47 at about 0.28 s each,
turned and struck back. Countenance (8 frames), Ionic Brakus (36), Mondra'Harth (22), Ruin Smoke
and Retch Cloud (4 each) have other layouts, not yet understood. The sprite set the maps name for
a creature (archive and entry in the object record) is not the one the game draws: the game uses
the unit table's.

## Ranged attacks (War Wind 1, seen in the game)

Watched with a Shaman (type 50) shooting a Slinck Weed six squares away, on open ground:

- The bolt is frame 0 of RES.001 set 269 (a cyan ball). It appears about 1.5 squares (36 px)
  out from the shooter, towards the target, and moves 36 px about every 0.08 s, so roughly
  460 px a second; six squares took about 0.25 s.
- Behind it, each place it passed shows frames 1, 2, 3 of the same set (the ball breaking into
  sparks), about 0.08 s each, then nothing. On arrival the same burst plays on the target.
- The hit woke the weed, which had been lying low as a bud: a ranged hit wakes a dormant
  creature, not only an enemy stepping next to it.
- Sets 266-270 are five such spark sets in different colours (red, white, yellow, cyan,
  purple), and 260 / 263 / 261 look like explosion, smoke and debris. The set follows the
  shooter's race: 266 + race (0 Tha'Roon red, 1 Obblinox white, 2 Eaggra yellow, 3 Shama'Li
  cyan). Seen on each race's mage (Psychic, Sorceror, Druid, Shaman) and on the Shama'Li
  Disciple, with the creature test map run once per race (`Race1` in the scenario file); no
  field in the unit table carries it. Who fires the purple set 270 (creatures, heroes, the
  other units?) is not seen yet. Every bolt flew in 36 px steps in each run.
- Units placed on a map take their owner's race: a Shama'Li player's unit of the Tha'Roon
  Rogue type (16) came out as a Disciple (46), the Shama'Li unit of the same rank. The game
  crashes if a player's leader is replaced.
- The help: units cannot fire through walls and structures (they walk round), and a ranged
  unit pauses after each volley ("rate of fire") and again when ordered to move. Units with
  both attacks used melee when next to the target.
- Tha'Roon Rogues and Executioners ordered against an Ionic Brakus in forest stopped about
  five squares away and turned to it without any bolt showing; why is open (the help gives
  forest only a -10 % to hit).

## End screen (War Wind 1, seen on the Tha'Roon victory)

- RES.004 19 + race: the victory picture (640x480, one frame at 0,0, stored raw), drawn with its
  own palette RES.004 15 + race (a 32-byte header, then 256 x 6-bit RGB; shown x 4). Matched:
  the Tha'Roon victory screen, 99.8 % of the picture (the rest is a twinkling star). RES.004
  27 + race with palette 23 + race are, from what they show, the defeat pictures (not seen in
  the game yet). All eight pictures: Tha'Roon, Obblinox, Eaggra, Shama'Li in race order.
- Text in RES.001 font 231 (a green font with lower case, not the race's font): RES.000 1045
  "Victory" (1046 "Defeat") centred on x = 320 with its top line at y = 154, then six counts at
  x = 144, one every 20 px below it: 1047 "Resources In Courthouse: %d", 1048 "Total Units In
  Your Clan: %d", 1049 "Total Units You Have Remaining: %d", 1050 "Number Of Your Units
  Destroyed: %d", 1051 "Total Buildings Created: %d", 1052 "Total Units You Destroyed: %d".
  The engine's screen with the same counts is identical to the original's, every pixel.
- Seen counts: 8 in the clan, 7 remaining, 1 destroyed on a mission that started with 8, so
  the clan counts the units the player has had. The engine counts the starting units and those
  hired, leaving creatures out; units destroyed counts the player's lost units the same way.
- 1053-1057 "Return To Main Menu?", "Quit Game?", "Restart Scenario?", "Yes", "No" follow, for
  what comes after (not seen yet). The font is 231 + 4 x race (read in WW.EXE: the race fonts, as in the hint line).

## In-mission interface (War Wind 1)

Drawn from RES.001, not RES.004 (RES.004 holds the menus' widgets, full-screen pictures and the
campaign map screens). Checked pixel for pixel against the running game for Shama'Li and
Tha'Roon, with and without a unit selected.

- 193 + race (0 Tha'Roon ... 3 Shama'Li): the sidebar and bottom bar, 22 frames whose x, y are
  screen positions. Frame 0 the sidebar (518,0 122x453), 1 the bottom bar (0,453 640x27), 7-8
  and 17-20 the two buttons and their pressed states, 10 / 14 / 15 covers for the name strip and
  the two bar slots, drawn when nothing is selected. The map view is therefore 518x453.
- 203 + race: the race flag, drawn at (588,26). 211 + race: portraits (55x71), frame = the unit's
  rank in its race's block - 1; frame 0 (the leader) is drawn at (531,27), the selected unit's at
  (531,302). 227 + race: the bio-upgrade figure, frame 0 at its own place (531,398); frames 1-5
  are its parts.
- The minimap is 96x96 at (530,136). The leader's health bar fills (531-625, 103-106) in
  colour 0,128,248; the selected unit's (531-625, 378-381) in the same colour, its mana
  (531-625, 388-391) in 232,248,0. The first inventory slot (594-624, 302-332) is black when a
  unit is selected.
- Text: font 245 (one frame per character code, drawn at its own x, y offset), advance = glyph
  width + 1. The unit name (RES.000 string 346 + type) is centred on x 579 with its top at
  y 284, the resource counter on x 578 at y 116; the pen starts (width + 1) / 2 left of the
  centre.
- Fonts: one per race, 233 + 4 x race (Tha'Roon 233, Obblinox 237, Eaggra 241, Shama'Li 245),
  used for the counter, the unit name and the hint line. A glyph's advance is its x offset plus
  its width, one less when the set has the font flag (0x10 in byte 4, set only on Eaggra's 241
  of these four); checked on all four races.
- The hint line: the command's RES.000 string, pen at (30,460) in the race font. Command hints
  are 75 strings per race from string 2: 2 + 75 x race + command (0 Move, 1 Attack, 2 Stop, 3
  Build, 4 Drop, 5 Unload, 6 Group move, 7 Cast spell, 8 battle cry, 10 Work land, 11 Repair,
  12 Take resources, 13 Return resources, 14 research, 15 bio-upgrade, 16 advance unit training,
  17 Send away, 18 Hire, 19 Treatment, 20 Worker conversion, 21 Option screen, 22 Jump, 31-41
  mines, walls, roads, vehicles, bridge, drones, 42-61 spells, 62-66 upgrades, 67-70 training).
  The letter in angle brackets is the key. Checked pixel for pixel against the game.
- A selected building's line [seen, 2026-12-31, Confluence]: a left click on a building with
  nothing selected selects it (red corners, its name and picture in the panel) and the hint line
  shows that building's Build-row string ("Citadel (Courthouse) 3000R. Typically the first
  building built. Resources kept here.") for as long as it stays selected: with the pointer
  anywhere, after ten seconds, after a left click on open ground. Selecting a unit or a right
  click clears it. Pointing at a building shows nothing; a selected unit shows nothing. Ours the
  same since 2026-12-31, with the string of the building's own race (an enemy's building was not
  tried in the original).
- Command bar: icons from set 202 (150 frames of 24x24 at offset 310,230, in pairs: even gold,
  odd green = highlighted, which the hint line then names). Seen: Move 0, Attack 2, Group move
  12, battle cry 16, Option screen 42. The bar is one row of icons on the unit's square row,
  starting one square to the right of the unit when it faces east (NE, E, SE), else ending one
  square to its left, with the order mirrored so that Move is always next to the unit. Seen: the
  leader (Move, Attack, Group move, battle cry, Option screen) open right while facing east and
  left while facing west; a Rogue (Move, Attack) facing north opened left, wherever it was
  clicked. Also seen: Stop 4, Build 6, Drop 8, Cast spell 14, Work land 20, Repair 22, Return
  resources 26, advance unit training 32, Learn spell 48. A Shaman offers Move, Attack, Cast
  spell, Learn spell; an Initiate (the worker) Move, Attack, Build, Drop, Work land, Repair,
  Return resources, and advance unit training while inside a Temple.
- A recruit waiting in an Inn: its bar is Send away (icon 34, thumbs down) next to the unit, then
  Hire (36, thumbs up); no Move or Attack. The Hire hint is not a string of its own but put
  together: "Hire Initiate (900R)" (name and price; no key brackets, though H works). Its sidebar
  shows both inventory slots black. Seen on the Shama'Li Hostel.
- Messages: RES.000 string 812 + 28 x race + k: k 0 "You need more resources.", 1-6 "You need to
  build a <building>" by role (Courthouse ... Arcanery), 7-14 "You need a <unit>" and 15-22 "This
  can only be constructed by a <unit>", both by rank (2, 3, 5, 6, 7, 8, 9, 10), 23 "This requires
  research in the <arcanery>", 24 "... in the <technical facility>", 25 "This requires you to
  cast an Insight Spell", 26-27 the truck and barge. Other messages are single strings: 926 "More
  resources needed to construct buildings.", 924 "Unit cannot be hired", 925 "Unit cannot find
  room to stand outside your inn.", 982-985 commanding, 988 mana. Printed in the hint font with the pen at 30,15 (the hint line's pen is
  30,460: capitals' tops are 2 rows below the pen in both), for at least 4 s. Seen: "You need
  to build a Shelter" on refusing a hire for want of housing.
- Build row: Build opens a second row one icon below the bar: the race's six buildings
  (icons 50, 52, ... 60, Courthouse first, nearest the unit), Solid wall 64, Offensive wall 66,
  Rock road 68.
- Training row: advance unit training (icon 32, the last on an Initiate's bar) opens a row of
  the "train" choices the unit has where the player has the building: an Initiate with a Temple
  was offered train Mage alone (icon 138, a wand; hint "train <M>age"). Read off the icon sheet,
  not yet seen: train Warrior 134 (sword), train Scout 136 (binoculars), train Advanced worker
  140 (pickaxe), conduct research 28 (open book).
- Rows under the bar (seen on bars opened to the unit's left: the Build row of 9 and the
  training row of 1): the row ends 63 px right of the left edge of the icon that opened it, its
  first command nearest the unit. The engine mirrors that for bars opened to the right, and
  opens the row above the bar where it would not fit in the view (both assumed).
- Placing a building: an outline follows the mouse, a rectangle on square boundaries of the
  building's footprint (from the WW.EXE building table: +4 width, +3 height in squares), its
  top-left square being the square under the mouse minus half the footprint. It is green
  (0,152,0) where the building may go and red (248,0,0) where not; the price is taken at the
  click. Nothing shows while the worker walks over; when it reaches the middle of the site the
  building appears as frame 2 of its sprite set (open, unfinished) with the worker inside, at
  the footprint's top-left square with the usual sprite anchor; frame 0 (open, finished walls)
  from about halfway; frame 1 (roofed) when done. Seen on the Shama'Li Hostel (set 131).
- 222: the four races' group pictures (frame = race), shown as the face when several of one's own
  are selected; 224: the four races' plain faces (frame = race), shown for another side's unit
  [a player's screenshots of the original]. 219: four vehicle pictures.
- 207-210, 215-218, 220, 221, 223: more portrait sets (heroes, creatures, the leader's states?), not yet placed.

## Walls and roads (WW1)
Prices by race, WW.EXE records of 10 bytes (4 u16 prices, then a u16 that is 5, 2, 3, 3, 2,
likely the time-table entry): land mine 0x4b62a6, solid wall 0x4b62b0, offensive wall 0x4b62ba,
paved road 0x4b62c4, rock road 0x4b62ce. The paved road is 85, 75, 60, 75 there (the help
printed 85, 85, 60, 75). The code that starts the job passes class 5 and the subtype. New pieces
use RES.001 181 (mine), 183, 182, 264, 265; both walls start with 60 hit points.
Seen on a Shama'Li Initiate: Solid Wall shows a one-square outline; the worker walks to the
square clicked and lays a line from it, one piece a square, the way it walked there (south
here), 10 pieces and 500 at 50 each, all in about 24 s; the rock road did the same earlier.
A piece's frame by its neighbours, from every wall and road on the WW1 maps (most common frame
per neighbour set): walls (solid and offensive join) 5 north-south, 4 east-west, corners 0 ES,
1 SW, 2 NE, 3 NW, ends 6 (only N), 7 (only S), 8 (only W), 9 (only E), T-junctions as their
straight part; rock roads 1 north-south, 0 otherwise, ends 2 N, 5 S, 3 W, 4 E; paved roads 1,
ends 2 N, 5 S, 4 W, 3 E.
Walls in combat (WW.EXE): while a unit walks, an object of subtype 2 (offensive wall) on its
square whose owner is not the unit's hurts it by 2 + rand % 6 every 4th step (0x43eadb); so
offensive walls are walked through, and walls of nobody's (those placed on the maps) hurt
everyone. Subtype 0 (land mine) of another owner calls another routine there, the explosion.
Walls take damage like buildings (60 hit points) and Crumbling hits them; a broken piece is
gone (the engine opens its square and reshapes its neighbours: assumed).

Build jobs (unit +0x15, all made by 0x42f364): 0x49 bridge, 0x4a land mine, 0x4b solid wall,
0x4c offensive wall, 0x4d paved road, 0x4e rock road, 0x4f scout drone, 0x50 attack drone. The
u16 after a price record's four prices indexes 0x4b269e (2: 80, 3: 240, 4: 480, 5: 720 steps
before the game-speed rescale): mine 4, bridge 5 (0x4b62a4 is the bridge's), walls and paved
road 3, rock road 2.
- Land mine: 650, 600, 550, 700. Tha'Roon need the Architect, a war college and discovery 3;
  Obblinox their advanced worker and a war college; Eaggra types 34 or 57; Shama'Li type 44 and
  discovery 3. One per order, on the square the worker faces, not on another mine. A walking unit
  of another owner (alliances not checked; a mine of nobody's goes off for anyone) on an armed mine
  sets it off, as does a vehicle, building or piece put on it. Every unit in the 5 x 5 round it
  takes 30 (the owner's too), the one on it 40 more, each less armour (at least 1); credited to the
  worker who laid it. Spent mines stay as frame 1. Drawn for its owner, while it explodes, or
  where the player finds level 5 (spells only).
- Bridge: 400, 350, 300, 350 a piece. Any worker; Tha'Roon, Obblinox and Eaggra need a technical
  facility, the Shama'Li discovery 6. A piece is a 2 x 2 block, free of objects, within 2 squares of
  the worker: the first half water along one edge, later ones all water next to a piece (an
  all-land block next to one is refused). Frames 0-2 run north-south (start, middle, end), 3-5
  east-west. After each piece the worker moves 2 squares on and lays the next while it may. 50 hit
  points a piece; water with a bridge on it is walked.
- Drones: map class 8 objects with a unit record. Scout drone (type 1): 765, 750, 740, 750, RES.001
  107, 80 hit points, sight 15. Attack drone (type 0): 3500, 3400, 3300, 3500, RES.001 106, 80 hit
  points, sight 5. Tha'Roon: the Architect and discovery 17; others: their advanced worker (24,
  34, 44) and discovery 15. Put on the free square clicked; always selected alone; flying ones
  pass over everything, a landed one blocks its square. The attack drone flies straight to its
  target, the scout zig-zags (three legs of a third of the way each, the first turned one
  direction left, the second half a turn the other way). Its blast, the scout's fuel and the crash
  were not found.
- Roads: paved 85, 75, 60, 75 (advanced worker for all but the Eaggra), rock 50, 40, 35, 50; no hit
  points. Movement: speed = type speed - (6 - game speed) / 2, +4 on paved, +2 on rock, -4 or -2 in
  forest, +2 Speed upgrade; the result falls in one of four bands (5 or less, 6-7, 8-9, 10 and up),
  each with its own steps per frame (0x4b3a9c), the last two alike.

## Items (WW1)
Read in WW.EXE's code; picking up off the ground was not found there and is assumed.
- A map object of class 6 is an item: its in-game kind is the map frame + 3. Kinds, named by
  RES.000 929 + kind: 1 Cut Lumber, 2 Crystal Shards, 3 Resources, 4 Treasure, 5 Bio-Slag,
  6 Armor, 7 Tablet, 8 Scroll, 9 Explosive Rounds, 10 Explosives (the Tha'Roon 6 bomb), 11 Weapons
  Box (the Eaggra 2 and Obblinox 5 crates), 12 Spell Scroll, 13 Research Scroll, 14 Natural
  Bio-Slag (929 itself is "Inventory (Empty)").
- At load: Resources get an amount of 100-299, Bio-Slag 1-2. A Scroll turns into a Spell Scroll or a
  Research Scroll (50/50), except the missions' own documents at square 23,179 in mission 11
  (Obblinox 4) and 1,73 in mission 56 (Eaggra 8).
- Several items may share a square. Eaggra 2 keeps its ten Weapons Boxes on four squares inside
  the Obblinox Weapons Depot's footprint, where the map's square grid names the boxes, not the
  depot: the depot still blocks those squares (the game links every object on a square).
- A unit has two slots (unit record +0x16, +0x18: object numbers); a worker's loads of resources are
  items in them too. The sidebar draws slot n at (594, 302 + 38 n) with RES.001 225, frame = the
  byte at 0x4b33e3 + kind, minus 1 (0: nothing). On the map an item is RES.001 226, frame = the
  byte at 0x4b3b08 + 2 x kind.
- Dropping puts an item from the first slot on the unit's square; when that square already holds
  an item of the same kind the two merge (amounts added). Another drop routine tries the eight
  squares round the unit, starting from where it faces. A fallen unit's items are put down where
  it fell.
- The gather objective (objective record +30 = 5 or 6) counts items of the type lying within the
  radius, and items in the slots of units there (and of units in vehicles there).

Read later in the code (0x439439, 0x434fd4, 0x48bf11, 0x45a1f4):
- A unit of players 1-8 standing on an item's square picks it up into slot 1 if empty; slot 2 is
  for workers, advanced workers, the Prime Maker, Tywald and units with the Strength upgrade.
- "Return resources" (offered for kinds 1-5 and 14) at the owner's nearest Courthouse adds per
  slot: Cut Lumber 200; Crystal Shards 100/200/300/400/500 at 50/20/10/10/10 %; Resources its
  amount; Treasure the crystal roll x 2; Bio-Slag and Natural Bio-Slag amount x 100.
- Armor: +2 armour on the stats panel only; the combat code does not read it.
- Explosive Rounds (kind 9): +7 damage on ranged hits. The Weapons Box, Explosives, Tablet and
  Scroll have no effect of their own.
- A Research Scroll picked up gives a random open discovery (arcanery, then technical facility,
  then war college); a Spell Scroll taught a mage a random spell of its race's table. Otherwise
  they are carried.
- A unit with bio-upgrades leaves Bio-Slag worth its number of upgrades; a killed Bonca leaves
  Resources worth 400-599, an Ionic Brakus 600-999. Dinge Vermin next to a building take 100-199
  of its owner's resources and carry them home.
- "Take resources" (a worker inside a finished Courthouse of an owner with resources) takes
  100-999, at most what that owner has, as a Resources item. No stealth check was found.
- A hit does at least 1 damage after armour (0x45aa4c).

In the engine now: stepping onto an item picks it up (the order to take one, below, still walks
next to items that sit in a building); Return brings items worth resources to the Courthouse;
scrolls, Bio-Slag, the Bonca's and Ionic Brakus's treasure and Take resources as read above.
Assumed: Take resources works in any Courthouse the worker stands inside (how a unit enters an
enemy's is not known); a Phantasm illusion leaves no treasure.

Engine, assumed earlier: a unit picks an item up by walking onto it or next to it, or, for an item
stored in a building, next to the building; it goes in the first free slot. Drop puts down the
second slot's item first, on the unit's square or the nearest free square round it, without
merging. Others than workers get Drop on their bar while carrying something.

## Vehicles (WW1)
Read in WW.EXE's code and tables; getting in and out was not found and is assumed.
- Map class 3, subtype = vehicle: 0 Truck, 1 Barge, 2 Cruiser, 3 Ferry, 4 Truck (the Eaggra 5
  monument truck), 5 Mondra Harth. Names RES.000 453 + subtype. The map's frame is 0 or 1 on every
  campaign map. Many campaign vehicles belong to nobody (owner 0).
- 0x4b4804 + 28 x subtype: +0 u16 hit points (150, 200, 100, 150, 150, 400), +2 10, +3 sight or
  range (5, 7, 9, 5, 5, 8), +4 u16 RES.001 sprite (168 Truck, 169 Barge, 171 Cruiser, 170 Ferry,
  172 monument truck, 34), +6 0x8001, +8 4 x u16 price by race (Truck 1250 1000 850 1500, Barge
  1750 1500 1250 1750, the others 2500 2500 2000 3000), +16 speed (7, 6, 9, 9, 9, 9), +17 (2, 4,
  2, 0, 0, 4), +18 melee (12, 14, 18, 0, 0, 40), +20 (0, 4, 2, 0, 0, 5), +21 ranged (0, 14, 18, 0,
  0, 40), +23 delay (30, Mondra Harth 20: the units' +10 in the same function), +24, +25 (Barge 2 1,
  Cruiser 2 0), +26 range or sight (1, 3, 4, 0, 0, 6), +27 armour (4, 3, 2, 2, 4, 4: the function
  that gives a unit's armour, +2 with an Armor item, gives this for a vehicle).
- Sprites: 21 frames, five directions of four (N, NE, E, SE, S; the west mirrored, as units) and
  20 the wreck. A direction's four [seen in the Truck's, Barge's and Cruiser's pictures]: 0 standing
  with someone aboard (hatch and lamps lit), 1 the same a step on (under way), 2 with nobody aboard
  (hatch and lamps dark), 3 its attack (the Truck's ram out, the boats firing). The engine cycled
  all four while it moved until 2026-12-21 (a player saw an "attack animation" on a driving truck). The monument truck has 11 frames.
- Per vehicle (0x4e9800 + 0x28 x its record): +0xc four u16 passengers (object numbers, 0 empty);
  full when all four are set. The race-wipe and gather goals count units inside vehicles. When a
  vehicle is lost the game runs its death routine for every passenger.
- Units placed on a vehicle's square start in it (Eaggra 2: two Barges with 2 and 4 units).
- **The Ferry** (subtype 3; on Tha'Roon 2 and 6, Eaggra 2, Shama'Li 3 and 4) takes no orders: the
  command bar offers it nothing (0x44ce00) and a right click with it selected skips it (0x429028).
  Its docks are class 5 type 5 pieces (the "?" piece), one on each shore, in a straight line with
  it. At load (0x43c590) its way (vehicle record +0x17, the eight directions of 0x4b3ac2) is set to
  east if record +0x15 holds 1 at that moment, else north, and it is set going. Each step
  (0x43e314) it sails straight on; when the square ahead (two ahead going east or south) holds a
  dock piece, it stops, turns round (+4) and queues a timed event of 0x70 steps (0x426ef8; the
  queue at 0x5425b8 counts down and sets bit 1 << type in object +0x14 when it runs out,
  0x426f58); with that bit set it sets off again with a sound (0x47c264). Riders or not, it
  goes to and fro. When it cannot go on it waits the same and turns round. When the last rider
  gets out of any vehicle it belongs to nobody again (0x43bebc). The help (RES.000 1504): units
  board by being sent to it, are unloaded when it docks, and a ride costs 100R; where the code
  takes the 100 was not found.
- Map units of owner 90 and up are the hero places: see Hall of Heroes (WW1).

Engine, assumed: a unit walks up to an own vehicle, or one nobody owns (which becomes its side's),
and gets in from next to it, from two squares off a boat in water; Unload puts everyone on the
nearest free squares within two that they can stand on, and those with no room stay in. Vehicles
get Move, Attack (if armed), Stop and Unload (icon 10, as 2 x the command for every icon seen).
Passengers go down with their vehicle.

Stealth (WW.EXE: a unit's level is unit table +14, copied to the unit at 0x4ea7be when it is made;
the Stealth upgrade adds 1; levels above 4 count as 4). Types with a level: Rogue, Agent, Scout,
Disciple 2; Assassin, Spy, Grand Master, Shadow Dancer 3; Ranger 4; Minister, Psionic, Captain,
Weed 1; the creatures Dinge Vermin 3, Rubble Fiend, Ruin Smoke, Retch Cloud, Slinck Weed 1; heroes
Ptasha Selver, Jynni Creeper, Grandmaster 'Ieo 4, Prime Minister, Tywald 1. Every step (0x4293ec)
each unit paints its own level over its sight into its player's maps (five bit maps a player,
read at 0x42aa9c); a leader paints 4, and Vision adds 1; 0x423830 gives the level a unit shows,
0 where the looking player's maps reach it. The help: 1 Masked (off the enemy minimap), 2
Disguised (looks like the enemy's own unit), 3 Hidden (see-through, off the minimap), 4 Invisible;
Normal for some time after attacking. Engine: the same rule, plus Clairvoyance and Seer find every
level; Normal for 5 s after an attack, a bolt or a spell (assumed); Hidden drawn as every other
pixel (ours); Disguised drawn with the player's own race's unit of the same rank; computer players
and creatures leave Invisible units they have not found alone.

Bio-upgrades and treatment (WW.EXE: which ones at 0x450ea4 and 0x450f48, buying at 0x48b29b).
Prices at 0x4b61ca, five words a kind (four races, then the time-table entry, 3 for all): Strength
75/125/150/150, Stealth 100/150/200/75, Vision 75/150/150/125, Speed 100/200/200/200, Resilience
75/100/175/125. Treatment a point at 0x4b6288: 2/4/3/5. A unit's upgrades are a byte of bits: 1
Strength, 2 Stealth, 4 Vision, 8 Resilience, 16 Speed. Offered, wherever the unit stands, once
the clan has a technical facility (0x450ea4 reads player +0x40; the engine has the unit walk into
the nearest one, as a player saw the original do) to race units of rank below 11 but not 4 (mercenaries), each once: Tha'Roon by discoveries 11-15,
Obblinox Vision/Strength/Speed by discoveries 11-13 with Resilience free and Stealth once it has an
Engineer, Eaggra Resilience/Stealth/Vision by discoveries 9-11 with Strength and Speed free,
Shama'Li by discoveries 9-13 and only with an Outpost. Stealth is not offered to a unit already at
stealth level 4. Paid at the order; done after time-table entry 3 (240; the engine takes it as
steps, 8 s, assumed). The order (0x48b29b) pays (0x421844), starts the unit's wait of that
time and sets its task to 0x14 + the kind; nothing keeps the price, and no code reading the
price table (0x4b61c8) gives it back, so an upgrade broken off by another order has cost its
price [code, read 2026-12-30; not seen in the running game]. Ours the same. Effects from the help: Strength +3 damage and two items carried (others
carry one), Vision +1 sight, Speed +1, Resilience +1 armour, -1 speed and heals a point every 20
steps; Stealth adds a stealth level. Treatment in the engine: a point
every 10 steps (assumed), paid a point at a time, not for mercenaries. Heroes keep their
upgrades. The computer players buy them (0x499838) but ours do not yet.

Making vehicles (WW.EXE: the check at 0x4508dc, items 6-16 = land mine, solid wall, offensive
wall, rock road, paved road, truck, barge, cruiser, bridge, scout drone, attack drone; the making
at 0x436568). The check returns flags: 1 too dear, 0x10000 not the right unit (the race's rank 3
worker: types 14, 24, 34, 44), 0x10 / 0x20 / 0x40 no war college / technical facility /
arcanery, 0x1000000 a discovery missing, 0x80 (Eaggra trucks) no more trucks than half its
workers. By race, truck / barge / cruiser: Tha'Roon technical / advanced worker + discovery 4 /
advanced + 5 + arcanery; Obblinox technical / advanced + 3 / advanced + 4 + technical; Eaggra
two workers a truck / advanced + technical / advanced + 2; Shama'Li advanced / advanced + 4 +
war college / advanced + war college + 5. The vehicle appears on the chosen square, which must
be within two squares of the worker; the clan's count of that vehicle goes up. Engine, assumed:
paid at the order, the worker works one swing per 2 of the vehicle's hit points (Truck about 28
s), the Barge only on water by the shore, the Cruiser on land and goes over land and water;
Truck, Barge and Cruiser are on the Build row when allowed (icons 72, 74, 76 assumed). Bridges,
mines, paved roads and drones are not made yet.

## Hall of Heroes (WW1)
Read in WW.EXE's code, checked in the running game after Tha'Roon 1 (Hall, choosing, and the hero
coming in on Tha'Roon 2).
- Eight slots, empty at the start of a campaign; each keeps a whole unit (its object and unit
  records). The campaign screens have three states: 0 adding (after a won mission; before mission
  1 the same state is the race's start screen with Load, Save, Back), 1 choosing, 2 the briefing.
- Adding: Previous/Next step through the clan's surviving units, except the leader (group 1),
  mercenaries (4), creatures (11), heroes (12) and summoned units (13). + puts the one shown into
  the picked slot, or the first free one; a picked slot in use swaps the two.
- Choosing: a click on a slot's portrait toggles it, up to the next mission's number: int32 at
  0x4b74d0 + 32 x race + 4 x mission (Tha'Roon 0 3 1 5 2 2 8, Obblinox 0 3 2 3 4 6 8, Eaggra 0 2 4 4
  6 8 8, Shama'Li 0 4 2 3 3 7 8). Each campaign map has exactly that many hero places: units of
  owner 90 + k (their type is a placeholder). Hero k chosen (in slot order) takes place k; places
  left over are deleted. The hero keeps its type, spells and upgrades, comes back at full hit points
  and mana, and keeps the items whose kind is marked at 0x4b6f64 (all but the Tablet, Scroll,
  Explosives and Weapons Box).
- After a won mission, units brought from the Hall (unit record +0x53 = slot + 1) are copied back
  into their slots as they are; the slots of those that fell are emptied. Slots not chosen keep
  their units. The leader is kept too (its items, at 0x5e0bb0), not yet in the engine.
- Screen (kit = RES.004 entry race, palette 24): kit frame 0; the campaign map of the next mission,
  kit frame = its number 1-7, with three place names, RES.000 1259 + 21 x race + 3 x (mission - 1),
  font RES.001 249, x, y at 0x4b755e + 4 i and 0x4b7560 + 4 i; the + button RES.004 entry 4 frame 4
  (5 pressed). Adding: kit 40 covers Back; the unit shown on kit 10 at 20,334, its map picture
  frame 12 at (-114, 266) + the frame's offset, "_" for its name at 74,337, its type at 74,353 in
  the race's hint font, a health bar 75-178 x 373-378 (248,132,132) in a (88,0,0) outline.
  Choosing: kit 41 covers Load/Save; chosen slots framed (0,152,0) at x .. x + 52, 389 .. 461.
  Slot k: the unit's sidebar portrait (RES.001 211 + race, rank - 1) at 22 + 59 k, 389. Click
  areas from the button table at 0x4b6f78 (records 0-14; per record six u16 visibility flags,
  three states x before/after mission 1). Hints: RES.000 504 + the record's number (slots: 511,
  521, 522, 523 with the slot number); 1101 while adding, 1102 in a box when choosing begins.
- Names (0x46bee8, 0x46be7c; seen): while adding, a letter or a space typed goes onto the name of
  the unit shown, if the name has under 39 characters and stays under 96 pixels; Backspace takes
  the last one off. It is drawn in the hint font at 74,337 with "_" after it, and stays with the
  unit through its slot. In play the sidebar's unit name strip shows it in place of the type's
  name (seen on a hero in Tha'Roon 2; the strip at the top is the leader's).
- Choosing begins under a box (0x46b3f1; seen): 9 x 7 pieces at 240,200 with string 1102 from
  260,220 in lines of 16, 112 wide. A click anywhere only puts it away. After it the hint line
  shows string 526 with how many more the mission takes (the limit less those chosen; seen 3,
  then 2).
- Accept on the briefing of missions 2-7 asks first (0x46b8a1, drawn at 0x46acd4; seen): the
  question box of 9 x 4 at 240,200, string 0 from 260,220, Yes (1056) at 270 and No (1057) at 356,
  pen y 250, the one under the mouse in the font after the hint font. Yes is x 265-297, No x
  350-374, both y 250-270 (0x46b464). Yes starts the mission; No leaves the briefing up; a click
  elsewhere does nothing. It asks whether or not anyone was chosen.
- All three are in the engine and equal the original's pictures pixel for pixel but for the mouse
  pointer. Not yet in: a marker on the campaign map (RES.001 185), the hints for the name, type
  and health of the unit shown (strings 512-520), the right-click info panel. Load and Save use the engine's own quick save (see
  engine/save.h); the original's .SAV files are not read.

## Menus (WW1)
Checked against the running game: the main menu and the Tha'Roon race menu are equal pixel for
pixel but for the cursor (and a few texture pixels inside the name boxes).
- Main menu: RES.004 picture 5, palette RES.001 entry 1 (6-bit values x 4; every menu here uses
  it). Nine click areas at WW.EXE 0x4b6ea6, 12 bytes each (x0, y0, x1, y1, button, button):
  0 the centre figure (custom and multiplayer games), 1-4 the race emblems (Tha'Roon top left,
  Obblinox top right, Eaggra bottom left, Shama'Li bottom right), 5 opening cinematic (top
  diamond), 6 credits (right), 7 load a saved campaign game (left), 8 quit (bottom). The hint
  for the area under the mouse is RES.000 606 + button, font RES.001 247, centred at x 320, pen
  y 465. Picking a race sets the leader's and clan's names to RES.000 1077 + race and 1081 +
  race ("Druk Angrak" / "House Mondra" ...).
- Race menu: RES.004 picture 6 + race. Buttons from RES.004 entry 14 (41 x 41; Begin and
  Previous 55 x 55) at x 353, y 64 + 43 k: Load a saved game (frame 14), Load a built-in scenario
  (18), Change game options (20), Change sound options (22), View ideology (24), View earned
  cinematics (26), View credits (31), Quit game (33); Begin new campaign (37) at 353,408 and
  Previous screen (35) at 497,408. Labels (RES.000 616, 617, 629, 625, 619, 620, 636, 630; 615,
  633) in font 247 at the button's right + 4, pen y + 15; the row under the mouse in 248, the
  same letters highlighted. Begin's and Previous' labels centred 25 to the button's right at pen
  y 463. The name boxes are 9 x 3 pieces of RES.001 201 (16 x 16) at 333,16 and 477,16, their
  headings (623, 624) at pen y 0 and the names at pen y 32, centred 68 in. The box's inner pieces
  (frame 10) are a guess: a few pixels differ under the text.
- The centre figure opens a Windows wizard in the original; the engine lists the scenarios of
  Data/NETWORK by title on RES.004 picture 31 (the original's list picture) instead.
- Game menu (Escape in play; seen in Tha'Roon 1): a box at 144,100 of 18 x 12 inner pieces with
  nine lines, RES.000 634 save, 616 load, 628 sound options, 629 game options, 631 restart, 632
  review the goal, 622 main menu, 635 return to the game, 630 quit, in the race's hint font
  (233 + 4 x race) centred at x 304 from pen y 125, 20 apart; the line under the mouse in the next
  font (234, blue, seen with Tha'Roon; for the other races assumed the same rule). Restart, main
  menu and quit ask first in a box at 240,200 of 9 x 4: the question (1055, 1053, 1054) centred
  at 328, pen y 220, Yes (1056) and No (1057) at 270 and 356, pen y 250 (measured).
- Boxes (WW.EXE): built of RES.001 197 + race, 16 x 16 pieces, with the C library's generator
  seeded with 0x8000 for every box: top row 0, 1, then w - 2 pieces of 4-7, 2, 3; the first inner
  row 8, w pieces of 9/10/17/18, 11; h - 2 rows of 12-15, w inner, 20-23; the last 16, w inner,
  19; the bottom 24, 25, w - 2 of 28-31, 26, 27 (each random piece the generator's next value
  modulo 4). Both boxes above came out pixel for pixel.
- Options panel (WW.EXE; seen on the race menu at x 328 and from the game menu at x 144, top 59
  both): a box of 18 x 20 inner pieces (RES.001 201 on the menu, 197 + race in play), the kit
  (RES.004 14 on the menu, 10 + race in play: the same frame numbers) with the button strip (frame
  6; 7 and 8 with Accept or Back pressed) at x+33,330; labels RES.000 655-659, 1070, 1071 from pen
  x+31,93, 32 apart (font 247 on the menu, the race's hint font in play); three sliders (frame 0)
  at x+177, 91 + 32k with the thumb (frame 1) at x+193 + (value x 57 + 2) / 5, values 0-5, held
  arrows frames 12 and 13 over the bar, dragging sets ((mx - (x+193)) x 5 + 28) / 57; four off/on
  pairs (frame 2 lit, 3 not) at x+223 and x+257, y 187 + 32k, the first three with OFF and ON (643,
  644) centred in 24 from x+219 and x+253 at pen y 205 + 32k. Both came out pixel for pixel.
- Settings (WW.EXE keeps them in the registry): "Game Speed" 0-5 (default 3), "Opponent
  Difficulty" 0-5 (2), "Screen Scroll Speed" 0-5 (1), "Cinematic Subtitles", "Enemy Health Bars",
  "Full Screen Cinematics" (0/1; defaults 0, 0, 1), the startup tips elsewhere. Game speed: the
  game divides its delay tables by setting + 1 (one by setting + 1, one by (setting + 2) / 2; our
  measurements were all at the default). Difficulty: the base chance to hit, 55, 65, 70, 70, 80,
  90 for the computer's units and 90, 80, 70, 70, 60, 55 for the human's by level (so 70 % both at
  the default); then -10 against a moving target, -10 beyond 4 squares, +30 against a target in
  one state not yet identified. The damage a unit takes then changes by a percentage, rounded,
  by the same setting: -10, -10, 0, 0, +10, +15 % for the human's units (0x4b6daa) and +10, 0,
  0, -10, -10, -10 % for everyone else's (0x4b6db6), used at 0x45c793; not in a network game. Scroll speed: the scrolling speeds up by setting + 1 a frame.
  Health bars: every unit in sight gets one.
- Sound (WW.EXE): RES.002 holds 497 effects (mono WAVs, almost all 16-bit 11025 Hz), RES.003 17
  recordings (mono 16-bit 22050 Hz). Music: with RES.003 present the game plays RES.003 entry N,
  else the MIDI file in slot N of a table (0 stormgm, 1 callgm, 2 forestgm, 3 hitgm, 4 stormgm,
  5 kinggm, 6 preludgm, 7 shadowgm, 8 callgm, 9 darkgm, 10 and 11 revoltgm; GOG's copy lacks
  stormgm and shadowgm) from Data/MIDI. The menus ask for track 10, the campaign screens 1, other
  screens 11 and 12, play the player's "Music Selection". Volumes ("Sound FX Volume", "Music
  Volume", 0-64, default 64) are DirectSound attenuations of 20 x v - 1280 hundredths of a dB.
  Effects tied to a unit play only within 22 x 20 squares of the view's corner. Clicking: a
  building still going up 484, a finished one 152 + type; the player's unit 425 + race x 3 + 0
  (group 1), 2 (groups 2-3) or 1; an owned creature 426 + the player's race x 3; another player's
  unit 401 + race x 3 (+ the same), a creature 113 + type. A bolt leaving 176 + its kind, landing
  180 + it (kind 5 counts as 3); a race's unit falling 413 + race x 3 + 1, or + 2 for groups 2-3.
  Ordering the player's units: 437 + race x 3 (+ 0, 2 or 1 as for clicking; a unit of no race
  437 + the player's race x 3). Spells (handlers in the table of 18-byte records at 0x4b63f2,
  one per spell): 0 461, 1 463, 2 462, 3 464, 4 465, 5 467, 7 466, 8 468, 9 469, 10 473, 11 472,
  12 470, 14 471, 15 475, 16 477, 17 474, 18 478, 19 476; Crumbling (6) and 13 none. Structures:
  a building or wall piece hit and still standing 480, a building falling 481, a wall piece
  broken 483.
- More of the sound calls (WW.EXE, read 2026-12-08). The play routine 0x47c264 plays an effect
  for an object when it is within the view's 22 x 20 squares or the object is selected; 0x47c92c
  plays one for the local player's object wherever it is.
  - A unit's blow or shot, at step 3 of the attack's animation (0x47c368): creatures 113 + type,
    a race's units race x 6 + voice (table 0x4b6d86 by group: 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5),
    types 52 and up 15 + type. For race 1 (Obblinox) the code plays 485 instead unless the unit's
    action is 1, which a striking unit's is not. The work actions (11-16) call the same routine,
    which then plays only for a selected unit.
  - A unit hit and still standing (0x45b0a7): a race's unit 413 + race x 3 + voice of three
    (group 1: 0, groups 2-3: 2, the rest 1); creature 7 with a unit flag 140, creature 10 141.
  - A unit falling (0x47c2d8, from 0x45a1f4): creatures 125 + type, a race's units 24 + race x 6
    + voice, types 52 and up type - 4; creature 2 also 139.
  - Something of the local player's hit out of view (0x45b31a, and the same for buildings and
    walls): 146 + the player's race, unless it is still playing or a 5-frame counter runs.
  - Lasting sounds, effects 86-106: each frame every object asks for its own (0x47c730) and
    0x47c6b4 starts those asked for and stops the rest. Moving units of types 15, 25, 35, 45
    (92-95), 68 (90), 70 (106), 67 in action 0x55 (91); moving vehicles by type 0 and 4: 96, 1:
    97, 2: 98, 3: 99, and 103, 104, 105 for the first three under half their hit points; class 8
    (drones) type 0: 89, 1: 88, 9: 87, others 86; an object flag (+0x11 bit 6), creature 5 and
    two class-7 objects ask for 100-102 (not looked into).
  - 495: a job done in a building for the local player (training, the upgrades, research, the
    actions 0x1d-0x30). 479: in 0x42ea08 as a building takes its type, for the local player.
    496: a unit handed to the local player (0x48bc53). 449 + race x 3 + voice of three: a unit
    picks an item up (0x438dec; a unit of race 0 or none uses the player's race). 150: an item
    put down (0x430325). 494: a unit with a stealth level hides or shows (0x4236b8, 0x423758).
    482: a spell asked for with too little mana (0x455663). 145: a button of the game's interface
    pressed (0x41ebcf, 0x47b5f7).
  - Menu buttons get their sounds as a screen is built (0x46cba0): rows 487, the tick 488, back
    489, arrows and bars 490, the on/off boxes 491.
  - Not looked into: 137 (a unit flag, 0x439ce9), 138 (0x42bda0, something moved to a random
    place), 184 (a moving vehicle, 0x43e67c).
- The MIDI files (Data/MIDI/*GM.MID) are Standard MIDI Files, format 1, 120 ticks per beat,
  14-19 tracks of General MIDI channel messages with tempo changes and no SysEx. WW.EXE's name
  table is 12 pointers at 0x4ba3ec to lower-case names ("callgm.mid"); the files on disk are
  upper case.
- Sound options panel (WW.EXE's menu screen 4, drawn by the options code at 0x46d014): a box of
  17 x 25 inner pieces at x,25 (x 328 over the race menu, which then shows none of its buttons,
  labels or names); the button strip (kit frame 6) at x+24,358; "SFX VOLUME" / "MUSIC VOLUME"
  (641-642) from pen x+31,60 and x+31,91; per row an off/on pair at x+126 and x+160 (frame 2 +
  the setting for OFF, 2 + its opposite for ON; OFF and ON centred in 23 from x+121 and x+155 at
  pen y 74) and a slider at x+192 (thumb at x+208 + (v x 57 + 32) / 64), rows at y 58 and 90;
  ten tracks (645-654: the Music Selection 0-9) with a box at x+32, 114 + 25k (frame 4 ticked, 5
  not, drawn 2 left, 4 up) and the name from pen x+64, 116 + 25k. Held arrows step a volume by 1
  a frame; the bar sets ((mouse - (x+208)) x 64 + 28) / 57, 0 left of x+208, 64 right of x+265.
  While the effects slider moves the game plays effect 486 at the new volume. Settings: "Sound FX
  Status", "Music Status" (on/off), "Sound FX Volume", "Music Volume", "Music Selection".
- War Wind II's game menu and options panels (WARWIND2.EXE: the menu's lines built at 0x4201b0,
  the options' at 0x41efe0, the sound panel's at 0x41f9c0, all drawn by 0x41ad80, boxes by
  0x419b50). In play they stand where War Wind 1's do and are laid out alike: the menu a box of
  18 x 12 inner pieces at 144,100 with nine lines 320 wide and 20 high from y 120 (save, load,
  sound options, game options, restart, review goal, main menu, back to the game, quit: RES.000
  0x31d + the game's button number 0x13, 1, 0xd, 0xe, 0x10, 0x11, 7, 0x14, 0xf), the words
  centred at y + 5 in RES.001 font 876, the line pointed at in 877; its questions in a box of
  9 x 4 at 240,200 (RES.000 1025-1027, Yes and No 1028-1029 at 270 and 356, y 250). The box
  pieces are RES.005 entry 75 and the panels' kit RES.004 entry 11, whose frames are used as War
  Wind 1's kit's are (sliders 0 and 1, off and on 2 and 3, tracks 4 and 5, the strip 6-8, held
  arrows 12 and 13). Words: SFX and music volume, OFF and ON at 0x35b-0x35e, nine tracks at
  0x35f-0x367, the options at 0x369-0x36d and 0x41d. The game's options panel has more lines than
  War Wind 1's (voices, friendly fire, units eating) and two more columns of buttons; the engine
  still shows its War Wind 1 lines in War Wind II's pictures and words (its seventh, full-screen
  films, in our words), and lists the nine tracks.
- War Wind II's main menu (WARWIND2.EXE: the window at 0x424f00, drawn by 0x424540): the picture
  RES.004 entry 6 in the palette RES.001 entry 2 (set at 0x425203; the RES.001 605 handed to
  0x44c260 is not a palette, most likely the pointer), eleven buttons from the table at 0x4bc3a0
  (x0, y0, x1, y1: multi-player 211,239-298,288; Overlord 42,33-146,138; S.U.N. 489,333-593,437;
  Descendants 42,333-146,437; Marines 489,33-593,138; film 277,69-343,109; credits 57,214-122,253;
  load 266,179-352,230; quit 277,362-343,403; editor 503,214-569,253; tutorial 318,239-404,288).
  A button counts when it is both pressed (0x424ee0) and let go (0x424610) on it. While the mouse
  is on one, its hint (RES.000 786 + button) stands centred in 0-630 at y 438 (0x4244b0) in font
  RES.001 876. A campaign's button sets the game's campaign and goes to its state 3, the
  campaign screen below. The tutorial starts map 49; credits roll the credits (below).
  Multi-player, the film and the editor are not in; their buttons say so on the hint line.
- War Wind II's campaign screen (state 3: the buttons made at 0x420000, drawn by 0x41ad80, a
  click at 0x41d810, the window 0x41a9d0 sets palette RES.001 0 on opening): RES.001 892, whose
  frame 0 is the panel and frames 1-26 a frame at rest and a lit one for each button, at their own
  places; 27 a stone plate that covers the scroll buttons while a panel is open. Buttons by the
  game's number (x0, y0, x1, y1; frame at rest): 4 first briefing 123,105-166,137 (1), 2 tutorial
  123,183-166,215 (3), 1 load 123,262-166,294 (5), 18 main menu 123,340-166,372 (7), 14 options
  474,105-517,137 (9), 10 sound 474,183-517,215 (11), 5 earned films 474,262-517,294 (13), 21
  credits 474,340-517,372 (15), 31 and 32 scroll 300,379-340,412 and 300,415-340,447 (17, 19), 15
  quit 247,6-312,46 (21), 0 start 328,6-393,46 (25; 23 is "confirm" while a panel is open).
  Labels in font 876: quit and start (RES.000 0x33c, 0x33d) at 117,20 and 453,20, then two lines
  each beside the side buttons (0x341-0x350, pen positions in engine/menu.c). In the middle the
  campaign's first briefing, RES.000 1200 + its first map, wrapped to 265 from 187,115, 12 a line,
  20 lines from the one scrolled to (0x41a930). Start (0x41d810 case 0) begins the first map; the
  main menu button goes back to the main menu. There are no names to type here, unlike War Wind
  1's race menu. Its options and sound buttons open smaller panels of their own (0x41f6e0,
  0x41fd60) inside the middle box, which the engine does not have: it opens War Wind II's in-play
  panels there instead (ours), with frame 27 over the scroll buttons and the briefing hidden, as
  the game does while a panel is open. Its credits button rolls the credits, its films button the
  films of the maps won (below). The lit frames' other uses are not in.
- War Wind II's films: DATA/VIDS/CINE, 58 Smacker files (version 2), 640 wide, 15 a second, each
  with one track of 16-bit mono sound at 22050 a second. Those 160 lines high want a black line
  between each two (their flag 2) and show 320 high; the opening is 480 high. The engine reads them
  with its own decoder (engine/smacker.c, from the format's published description), in the middle
  of a black screen in each film's own colours. The game plays (0x47c520):
  - the opening, WW2OPEN, when it starts (0x47bd30) and from the main menu's film button (0x424610);
  - after a campaign map is won, once the end screen is clicked, the film of that map's place in
    its campaign (0x476b40, the names 0x47c070): SUN, OVERLO or OVERLD, MARINE or DESCN with the
    place's number, in the game's spellings. Two places have two: S.U.N.'s fifth (SUN05 when won by
    the leader at its place, else SUN05A) and the Descendants' sixth and eighth (B when won by the
    leader at its place, else A). S.U.N.'s tenth picks SUN10 by a number its map never gives, so the
    game shows SUN10A there always, and so does the engine. A question after a map comes after its
    film, as in the game (0x45fec0 asks once the film is over);
  - after a campaign map is lost, the side's lost film (0x4657a0, names 0x47c380): SUNLOSE,
    OVERLORD, MARINELO, DESCNLOS;
  - from a campaign's films button (0x41d810 case 5, 0x4204c0): each won place's film in order. The
    game keeps the places won in the registry ("Scenario Victories" per side, 0x465580); it reads
    the Overlord's back under another name than it writes them, so it never shows the Overlord's.
    The engine keeps them in earned.cfg and shows them for every side, the first of two films where
    there are two (ours).
  A click or Escape, Return or Space ends a film, as for War Wind 1's.
- War Wind II's credits (0x420600, 0x420710): DATA/CREDITS.TXT up to its ESC, a line at each LF,
  CR as a space, on black, each line centred in 0-640 in the font of the screen they came from
  (876), 13 apart. The first line starts at y 480 and moves up 2 a frame; once y / 14 is no more
  than 35 - lines the text stands with its first line at 488 - 14 x lines, and when y / 14 is
  below 12 - lines it is over and the screen it came from comes back. There is no team picture
  after them as in War Wind 1. The palette stays the screen's own (taken; the code sets none).
  Ours: a click or a key leaves at once.
- War Wind II's end screen (0x46ccd0 once the map is won or lost, the words 0x41a0a0): the screen
  cleared, the palette RES.004 15 + side (won) or 23 + side (lost) and the picture 19 + side or
  27 + side (sides 1 S.U.N., 2 Overlord, 3 Marines, 4 Descendants). "Victory" or "Defeat"
  (RES.000 1017, 1018) centred at y 154 in font RES.001 879 (won) or 880 (lost), then the six
  counts (1019-1024, the same six as War Wind 1's) from x 144, 20 apart, in the same font. The
  game also starts its won or lost music, and after a loss with a reason (a unit or thing the
  map needs) puts the reason under the word; neither is in the engine yet. A map that ends in a
  question shows the question over the map, in the map's palette, before the end screen.

### Drones once built (WW.EXE 0x45d7d4-0x45e4fc)
- Command bar: the scout Move only, the attack drone Attack only. Any order launches it at the
  clicked square, pulled back to 48 squares (attack) or 96 (scout) on the longer axis.
- Never lands or returns. Damage only applies while it is on the ground (0x45abbd): in the air it
  can't be hurt. Not drawn on the minimap (0x4214c0).
- Sets: on the ground RES.001 106 (attack) / 107 (scout); flying 108 / 109; diving or falling
  110 / 111. Sounds: launch 0x6b / 0x6c, arrival 0x6d / 0x6e, blast 0x6f / crash 0x70 (+0x80020000).
- Attack drone: blows up at the end of its path. Everything on its square takes 11-50, everything
  in the 5 x 5 round it (that square too) half a roll, units less armour, at least 1, every side.
- Scout drone: after its zig-zag it hovers for 240 steps divided by ceil((game speed + 1) / 2),
  then falls: 2-12 on its square, 1-2 round it.

### The help (F1)
- Seen in the game and matched: a box over the whole screen (the seeded 16 x 16 pieces, 36 x 25
  inner pieces at 16, 24), text from 40, 43 in font 231 + 4 x race, 16 a line, links underlined;
  the options kit's (RES.004 10 + race) strip, frame 6, at 207, 362 with the up / down button
  (frame 9) at +105, +14; pressed: 7 tick, 8 back, 10 up, 11 down.
- The contents page is RES.000 1405. `[Text^N]` links to the string that item N of the list 1643
  names (not 1406 + N: the list skips the "continued" pages). A page that starts `[^pN]` is drawn
  over the 640 x 480 picture that item N of the list 1644 names in RES.004, text from 18, 28, laid
  out with spaces, the same strip over it. The game palette shows these pictures as they are (it
  differs from the menu palette, RES.004 24, in 15 colours they do not use).
- Up and down show the string before and after (seen: from a topic list to its neighbour), back
  the page come from, the tick closes.

### Cinematics (Data/VIDS, Data/VIDS.CAP)
- 63 AVI files: Cinepak pictures, 320 x 240 at 15 a second, with 16-bit mono sound at 22050 Hz.
  `engine/movie.c` reads and decodes them (our own code from the formats' published
  descriptions); `make movie-test` decodes every picture of every file under the sanitizer.
  Three pictures were compared with ffmpeg's: the same to the last bit.
- When each plays (WW.EXE 0x4787c0, kinds 1-5): OPEN/LOGOS then OPEN/WWOPEN as the game starts
  and from the main menu's top diamond; `<R>/<R><n>MS` after mission n's briefing is accepted
  (R = TH, OB, EA, SH; not for the built-in scenarios); after the end screen `<R>/<R><n>CH` for
  a won mission 1-6, `<R>/<R>GOOD` for a won 7th, `<R>/<R>BAD` for a lost mission. The Tha'Roon
  have two endings: THGOODA when the Prime Minister's (type 54) death won mission 7 (0x42c38a),
  else THGOODB. Music stops for a cinematic and the menu's or game's track starts again after.
- "View earned cinematics" (race menu, 0x47174c): the race's CH cinematics already seen, in
  order, then BAD, then GOOD if seen. The game keeps the bits in the registry ("Scenario
  Victories", a byte a race); we keep `earned.cfg` in the save folder.
- Seen in the game: with "Full Screen Cinematics" on, the screen goes to 320 x 240, the picture
  fills it and no subtitle shows (we double the picture instead). With it off the picture stands
  at 160, 120 on black and the subtitle is under it: font RES.001 250 (capitals only) in its own
  fixed colours 255, 7, 248 (white, 192, 128) with outline colour 10 (2, 2, 2), lines centred on
  x 320 and broken at spaces (608 wide at most: assumed; a 600 line was seen), pen y 400, 20 a
  line. Compared with a capture: the same to the pixel.
- VIDS.CAP: `[NAME]` then `CAPTION = from to text ...`, any number of triples: the pictures the
  subtitle shows over, and its text, RES.000 746 + text (66 texts).
- The engine shows the pictures in 256 colours as the game did: a 6 x 6 x 6 colour cube with an
  ordered dither (ours; the original used the codec's own palette). Escape, Return, Space or a
  mouse button ends a cinematic (the original: Escape, seen).

### Interface rules read from WW.EXE (2026-12-07)
**Inn recruiting.**
- A strategy per owner, dword at 0x4b6560 + 4 x owner: 0 Normal, 1 War, 2 Balanced, 3 Hero
  (messages RES.000 946-949), set by order 0x7b (0x48bc67). Keys (0x47b3a5): F9 Normal, F10 War,
  F11 Balanced, F12 Hero. The leader's command 23 row maps through bytes 1, 2, 3, 0 at 0x44c990:
  command 71 (pamphlets for mercenaries) War, 72 (all are welcome) Balanced, 73 (heroes) Hero,
  74 (laborers wanted) Normal.
- A repeating timer on each leader (kind 0xf, 0x455f38, reload 0x42709f) fires every 384 ticks
  from the game's start and sends order 0x71 (0x4566f8). (384 engine steps = 12.8 s; with the
  Normal list below that gives a newcomer about every 22 s, which fits what was timed.)
- Each firing rolls 0-99 against a list for the strategy (0x4b6620), indexed by the misses since
  the last arrival (0x57f1f0); a miss moves to the next entry:
  Normal 45, 65, 100; War 25, 40, 60, 80, 100; Balanced 25, 40, 60, 80, 100;
  Hero 15, 30, 45, 60, 85, then from the start again.
- On an arrival every standing Inn of the player rolls its own kind (0x4b6680), worker /
  mercenary / hero per cent: Normal 85 / 10 / 5, War 10 / 85 / 5, Balanced 30 / 35 / 35,
  Hero 10 / 30 / 60. (The help's 60 / 30 / 10 is not what the code does.) Worker = type race x
  10 + 13, mercenary race x 10 + 15. A mercenary needs, for the Eaggra, a role-3 building and for
  the Shama'Li a role-5 building; without it nobody comes to that Inn that time. The newcomer
  takes a free inner square of the Inn's 5 x 4 footprint (0x455fc4): six an Inn.
- Heroes (0x4563b8, 0x4562e8): never in multiplayer. Types 52-65 are shuffled and the first that
  passes comes; if none does, a worker. Common tests: the mission's bit in the table 0x4b6594,
  both flag bytes of that record zero, no unit of the type on the map. Own tests (R = resources,
  also the hire price, 0x4569fc): 52 R >= 1000; 53 R >= 1500 and kills >= 10; 54 R >= 2000;
  55 R >= 900 and units >= 30; 56 units < 20; 57 R >= 1200; 58 R >= 600 and at most 2 own scouts;
  59 units < 10; 61 units <= 5 and 25 units ever had; 62 R >= 1750, total income >= 5000 and a
  role-5 building; 63 race 1, mission index 6, R >= 1500 and nobody has lost more units.
  54, 57, 60, 64, 65 have empty mission masks (never come). No influence test at arrival.

**Way points ("rubber band").** ALT + left click adds a point (0x41e6ba); the path is sent when
the limit is reached or by a click without ALT, which is the last point. Limits (0x41d894):
leader, scout, advanced scout 4; mercenary, warrior, mages, heroes, vehicles 3; workers and the
rest 2; a group gets its highest member's (0x41d8f4). Refused (0x41d948): more than 4 units
(string 1035), a unit moving (1034), wrong types (1037), a leg over 50 squares in a straight line
(1036). Patrol (0x41d35c): when the last point's square holds a selected object, each unit's last
point is its own square and the list repeats from point 1 for ever (0x41d4e4); otherwise it stops
at the end.

**Group move (order 0x6b).** CTRL + left click on ground, only when the selection holds a
leader, advanced scout or advanced warrior (0x428764). Size allowed (0x427ba8): 4 x (advanced
scouts + advanced warriors) + 3 x leaders; other units beyond that leave the selection. The
anchor is the selected unit nearest the click (0x4288b5), or with the bar's command 6 the unit
whose bar it was. Each unit goes to the click + (its square - the anchor's square), kept on the
map. How the units move differently from a plain move was not read.

**SPACE + click.** Turns the attack order into order 0x72 (0x428e35), which sets bit 0x8000 of
the object's flags (0x42b344); with it the attack range is taken as 1 (0x434772, 0x43e00c), so
the unit closes to a next square (and there strikes hand to hand, by the next-square rule).

**Cheats (message line).** The line starts with "!"; the rest in capitals is hashed, i from 1:
h += c x i; h ^= c; h |= i (0x4218fc), and the hash chooses (0x421a50): 0xf7e ("golden boy")
+5000 resources and +5000 total income; 0x145d influence = 5000; 0x2f3a ("the sun also rises")
map shown, a toggle; 0x44f7 building, training and research take 1, a toggle; 0x495f the Inn
timer 30 ticks instead of 384, a toggle; 0x549d ("i am the bishop of battle") wins the mission;
0x2cdb ("the great pumpkin") wins the campaign; 0x205f a debug line, 0xcbf the CD tray, 0x11bb
another picture for Boncas. Toggles print "Enabled A Cheat." / "Disabled A Cheat.".

**Names and the unit's numbers.** No naming in play: the name (39 characters, under 96 pixels) is
typed in the Hall of Heroes for the unit shown (0x46bee8); the sidebar shows it in place of the
type's name. Holding the right button at x 531-585, y 302-372 with one own unit or vehicle
selected (0x41fcb4) shows, from x 531, y 283 (0x417280): Melee Dmg, Range Dmg, Armor, Special,
and for units Stealth and "HitPoints: n". Damage is worded from (low + high + bonus + items) / 2
in bands under 5 / 7 / 10 / 13 / 16 / 19 (strings 962-968, 0x42b0d4); armour 0-4 is strings
951-955, stealth 956-960.

**The sidebar's two lists.** "[" or the button at x 588-626, y 237-275 shows the Inn list while
held: the rank names (strings 492-503) of own units waiting in Inns, or "No units." (0x456eb4).
"]" or the button at x 531-569 shows the projects: a line for each running timer of kinds 5 and
11-14 with the unit's name and a 47-pixel bar (0x456f7c). Both from about 530, 139, five lines.

### The race menu's other buttons (WW.EXE, 2026-12-07)

**Load a built-in scenario** (0x46f74c). Sets the game mode (0x4b66ec) to 2 and picks the map by
a value kept in the registry, "Built In Scenarios" (0x46edc8): 0 or 7 gives the race's map index
7 and stores 1; 1 gives index 8 and stores 3; 3 gives index 9 and stores 7. So the three come in
turn, one for each press, whatever the race. The slot is the mission number table's (0x4b2774)
entry less one; briefing, objectives record and starting resources by the index as for a mission.
It goes straight to the briefing: no Hall of Heroes, no cinematic before or after. Seen: the
first press on a new install gives the Tha'Roon slot 54 with 4500 resources and the same
units and objective line as the engine shows; the second press the next one; winning (by the
cheat) shows the end screen and then the race menu again. The briefing wraps its text at 588
pixels (seen: a line 587 wide stays whole, one of 590 is broken). The engine keeps the value in
its own earned.cfg (second line).

**View ideology** (0x46d65b, set up at 0x470d2d). Over the race menu's picture, with the menu's
rows and names not drawn: a box of 36 x 25 inner pieces (the menu's pieces, RES.001 201) at
16,25; the race's text, RES.000 1175 + race, in font RES.001 251 + race, pen 40,43, a line every
20 pixels, wrapped at 560; the button strip (menu kit frame 6) at 208,363 with the arrows (frame
9; 10 and 11 pressed) at 313,374 and frames 7 and 8 for the pressed tick and back. 16 lines
show. The arrows move a whole page (seen: one press shows lines 16 on, more presses nothing, up
goes back); tick and back both close it. In the text 0x01 ends a line and 0x02 (before the
signature) shows as nothing. A gap that no longer fits the line ends it as well: the first
paragraph's last line is nearly full, its two closing spaces start a new line, and the two 0x01
that follow leave two empty lines where the other paragraphs get one. Checked: both pages of
the Tha'Roon text equal the original's picture, pixel for pixel.

**View credits** (0x4718fc; the main menu's button 6 too). Reads Data/credits.txt up to its ESC
byte (0x1b); LF ends a line, CR becomes a space. Palette RES.004 93 (entry 0 shows black), a
black screen, font RES.001 253. The first line starts at y 480 and everything rises 2 pixels a
frame (seen: 50 pixels a second); a line every 13 pixels, each centred on 320 (x = 320 - (width
+ 1) / 2), drawn while its y is from -12 to 479. Music track 12. When -(y / 12) reaches the
line count + 40, or at a click (seen), the closing picture comes: RES.004 92, its top 20 rows
black, and a caption at pen y 3: for every area of the table at 0x4b7748 (35 x {x0, y0, x1,
y1} as int32) holding the mouse, "name, title" from RES.000 1103 + 2 i and 1104 + 2 i; over none
of them string 1173. A click there goes back to the menu. Checked: a frame of the text, the
picture, and two captions equal the original's, pixel for pixel.

### Setting up a scenario (the original's wizard, seen 2026-12-07)

The centre figure's wizard ends on a Windows page (strings RES.000 556-605): the scenario list
with the "Show Me" game-type boxes, the description, and for each of the eight slots a Player
list and a Race list. Slots the scenario closes (Type 0) are greyed out. Player offers Closed,
Open (for a network player), Computer (only on slots of type 2 or 3) and the player's own name;
Race offers the four races and Map Default. Play is greyed out until a computer opponent is
set. Seen on Confluence with player 1 as Tha'Roon, player 2 the computer and player 3 Closed:
player 1's building and units were Tha'Roon, and player 3's building and units were not on the
map at all. The Race lists keep what the scenario shown before set when the new one says 4
(Confluence showed Circle of Four's races); whether those stale races are used was not checked.

**War Wind II's** wizard is the same kind of Windows dialog (RES.000 716-769; the race lists
0x463760). Its Race list offers None, S.U.N., Overlord, Marine, Descendant (RES.000 459-463) only
on slots whose record says Map Default, and at most two players a side; otherwise it shows the
side the slot has. The engine's own set-up (ours) is drawn on the campaign screen's panel,
behind the main menu's multi-player button: the maps of DATA/NETWORK by their header's title
(0x00a), then the one picked with its description, game type (RES.000 2303 + the type) and a
line a slot the header's type byte opens (0x17a). Each slot cycles You, Computer, Closed (You
only where the type is 1 or 3); as in War Wind 1, Start wants the player in a slot and a
computer opponent. Not in yet: the race lists (every slot keeps the map's side). Ours too: a
slot made for a person (type 1) may be the computer's, which the wizard does not offer (17 of
the 31 maps have only such slots); a closed slot's units are taken off the map, as War Wind 1
does (not checked in War Wind II); the player may take any slot, not only the first.

Seven maps are shared by two scenarios each (LEVEL57, 71, 77, 78, 82, 83, 87: TAG57 and 98, 71
and 97, 77 and 31, 78 and 99, 82 and 96, 83 and 30, 87 and 33), so a scenario is known by its
TAG file, not by its map. The engine's scenarioFind (a map given on the command line) takes the
file numbered like the map.
