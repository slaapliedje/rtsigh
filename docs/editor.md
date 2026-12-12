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
