# The map editor and campaigns of one's own

Decided with the user on 2026-12-12:

- **The editor is a screen inside RTSigh**, so it runs wherever the engine does (the V4, the PC,
  Windows). It saves the games' own level files (.LVL), so a map made with it also loads in the
  original War Wind or War Wind II. Both games shipped an editor of their own (War Wind's
  MAPEDIT.EXE, War Wind II's SCNEDIT.EXE); ours makes the same files. A map format of our own
  comes later, for what the old files cannot hold (bigger maps, new kinds of units).
- **A campaign is a plain text file**, in the style of the .WSC scenario files: the maps in
  order, each with its briefing, its goals from a fixed list (kill the leader, destroy all, hold
  for a time, bring a unit to a place, gather an amount) and simple triggers (when something
  happens: show text, give units, reveal the map, win, lose). There is no script language.

Nothing is ever written into the game folders. Maps of one's own are kept in the user's own
folder and named by their full path (`worldMapIsPath` in engine/world.h: `/...`, `\...` or
`C:\...`); both loaders take such a path where they take a map under the game's data.

## The map as bytes (src/level.c)

`Level` holds every byte of the file it was opened from and knows where its parts are. An edit
changes only the bytes it is about, so whatever is not understood yet stays as the game wrote
it: most of a War Wind II object's 644 bytes, War Wind's per-unit records, the blocks after
War Wind II's object list. A map saved with no change is the same file.

- **Cells**: War Wind's u16 (transition, frame, base tile) in block 2; War Wind II's frame and set.
- **Squares**: what the ground is (War Wind: the type in bits 15-11; War Wind II: the feature
  frame) and the object standing there.
- **Objects** are named by their slot (War Wind, block 4) or their number (War Wind II).
  - **Adding** copies a template: an object of the same kind from some map, with its record, its
    side record (War Wind: block 5 for a unit, 6 for a building, 7 for a vehicle) and the squares
    it covers, moved to the new place with a new owner (ours: a new object is then as complete as
    those the games' own editors wrote).
    - War Wind takes the first free slot from 1 and the first all-zero side record. The shipped
      maps have such holes in their side blocks (2304, 89 and 168 over the 146 maps), so the game
      takes them.
    - War Wind II appends to the object list, numbered one past the highest. A copy carries
      nobody and is nobody's passenger, rider or townsperson.
  - **Taking away** clears the record, its side record and the squares naming it. War Wind II's
    record is cut out of the list, and other objects' references to it are cleared: a vehicle's
    four passengers, a mount's rider, a townsperson's building.
  - The squares a building covers differ between copies of the same type on the shipped maps:
    other things stand on some of them. So a template takes the squares of the very object it
    was made from.
  - War Wind's slot 0 is used by 24 objects over the shipped maps. The squares cannot name it,
    and the level layer does not show it (ours).

`make test` runs tests/leveltest.c over every map of both games (146 War Wind, 89 War Wind II):
- each one opens and is the same bytes;
- for each class of object on it, a copy of the first one is added where it fits and taken away
  again, and the file must be the same as before (686 objects);
- a map with an added unit is saved outside the game folders and loaded back by its full path,
  and must have one thing more.

Not tried yet: a map saved this way in the original games (under Wine).

## The editor screen (engine/editor.c)

**Opening it:**
- `rtsigh --editor` (with `--game 2` for War Wind II's), or on the Amiga the War Wind Editor and
  War Wind II Editor icons: straight into the list, with no films and no sound until a map is
  tried; leaving the list quits.
- War Wind II: its main menu's editor button.
- War Wind: its main menu has no editor button (the game's editor was a program of its own),
  so E opens it; the hint line says so when the pointer is on no button (ours).

**The first screen lists the maps to open:**
- one's own (marked `*`), kept in the save folder (platSaveDir) as `.LVL` files;
- then the game's network maps. War Wind's carry the titles of their scenario files, War Wind
  II's their own titles. The empty BLANKnn maps are where a new War Wind map starts.

A game map is saved as a copy among one's own, never over the game's: its name, or `NAME-2`
and on when that is taken.

**The map screen:**
- the map view at the left (512 x 448);
- a panel at the right: the tool, a picture of what it puts down, its name, the brush size,
  Save and Leave;
- a status line: the square under the pointer, its ground and its object.

| what | does |
|---|---|
| left button | paints with the tool, along the mouse's path while held |
| right button | picks what is under the pointer as the tool's choice |
| Tab, or the tool's name | the next tool |
| [ ], or the arrows in the panel | the choice before / after |
| 1-4, or Brush | the brush: 1 to 4 cells or squares a side |
| O, or For | Objects: the next owner |
| Backspace | takes away what is under the pointer |
| P, or Players | the players' page; P or Escape back |
| arrow keys (Shift: faster) | move over the map |
| S | save |
| Escape | back to the list; with changes not saved, the first Escape only says so |

**The tools:**
- **Terrain** paints cells.
  - War Wind: one of the map's 32 base tiles, with no transition over it (ours: the edge
    transitions the games' own editors lay are not made yet, so a painted patch has hard
    edges). A water tile also makes its four squares water, and a land tile turns water and
    shore squares back to open ground (ours). Which tiles are water is taken from the map
    itself: a tile is water when nine in ten of the squares under it are water.
  - War Wind II: set 0-2 and a frame of it.
- **Ground** paints squares.
  - War Wind: plants 0-26, shore, water, open ground. Water and shore are not drawn by the
    game, so with this tool they are outlined (blue water, light blue shore).
  - War Wind II: a feature frame (plants, rocks, creek pieces) or nothing.

- **Objects** puts down units, buildings, vehicles and the other things maps hold (walls, roads,
  bridges, ground pieces, markers).
  - The kinds are gathered the first time the tool is used, from the open map, the game's
    network maps and its campaign maps: one of each class and type. For a building, the copy
    covering the most squares is kept, since other things stand on parts of some buildings on
    the shipped maps. Found: 124 kinds in War Wind, 183 in War Wind II.
  - Names come from the game's own text (RES.000: War Wind's units 346, buildings 425,
    vehicles 453; War Wind II's units and vehicles 247, buildings 613). Walls, roads, bridges
    and markers are named by us.
  - The picture is a thing of that kind on the open map, when there is one.
  - The squares it would cover are outlined under the pointer: yellow where it fits, red where
    not. It fits where all its squares are on the map and free of other things, and (units,
    buildings and vehicles) where one may stand (ours: the games' editors may allow more).
  - The owner (O, or the panel's line) is given as the file stores it:
    - War Wind: creatures (0), players 1-4, players 5-8 (stored as 9-12);
    - War Wind II: nobody (0), players 1-8, neutral (11).
- **Take away** takes away what is clicked, along the mouse's path while held. Backspace takes
  away what is under the pointer with any tool.
- With Objects or Take away, the right button picks the kind and owner of what is clicked.

**The players' page** (P, or the panel's Players line) has a row a player and a column a setting.
The left button gives the next value (or more), the right the one before (or less), and Shift
ten times as much.
- **War Wind:**
  - Columns: Type, Race, Side, Stance, Builds (production), Resources, Influence. Above them,
    the scenario's Victory and Game type.
  - These live in a scenario file. A map from the game opens with the game's scenario for it;
    one of one's own with the file beside it (same name, `.WSC`).
  - Saving writes that file beside the map, as the game's own are written. All 39 shipped files
    read and written again are the same bytes (`make test`), but for two things: spaces after
    some names (TAG87), which are dropped, and an [AI] section, which we always write (TAG68
    has none).
  - Side is shown as letters: players whose alliance masks name each other share a letter.
    Saving writes each player's mask as all players with its letter, itself included, and 0
    for none (the shipped files write 127 for seven allies).
- **War Wind II:**
  - Columns: Type, Stance, Builds, Resources, Butanium, Influence, Supplies, in the map's own
    header (0x152-0x201), and the Game type above them.
  - The victory number is only shown, since what its values mean is not known.

**Playing a map of one's own:**
- **From the editor:** T, or the panel's "Save, play", saves the map and starts a game on it.
  - Its players are as the map has them: War Wind's scenario file beside it, War Wind II's
    header. The person takes the first slot a person may.
  - When that game ends, or is left for the main menu, the editor opens again on the map.
- **From the menus:** one's own maps are on the custom games list after the game's, marked
  `*`. Both games' files are kept in the same folder; each game lists only its own (War Wind
  II's carry `warmap2Is`'s header; both begin "WARMAP").
  - War Wind: titled by the scenario file beside the map, else by the file's name.
  - War Wind II: titled by the map's own title, else by the file's name.
  - Chosen there, the set-up screen opens as for the game's own. A War Wind map with no
    scenario file has two players, the person and the computer (ours).
- **From the command line:** name its full path after the game's folder
  (`rtsigh DIR /path/MAP.LVL`).
- **Saved games** keep the map's full path (save version 37).
- **Not over the network yet:** the other machines would need the map too. Chosen while
  hosting, the list says so and does not open it.

While a stroke goes on, the map shown is made anew from the edited bytes every 120 ms and when
the button is let go (worldLoadBytes; 3-5 ms for a War Wind map on the PC, 12-20 ms for War
Wind II; not measured on the V4 yet).

Bots drive it like the menus (`--bot`). Its report is `scr=editor:list`, `editor:map` or
`editor:players`, with the tool, choice, brush, whether it changed, the view, how many objects the
map has, how many kinds were found, the owner, the map and where it saves.

`make bot-editor` (tools/bot/editor.py) runs it on a network map of each game:
- puts a unit down and takes it away again;
- changes the owner;
- raises player 2's resources on the players' page;
- saves (War Wind: with its scenario file);
- plays it with T, leaves that game and is back in the editor on it;
- finds it on the custom games list (War Wind II: chosen there, set up and started);
- starts a game on the saved map from the command line.
