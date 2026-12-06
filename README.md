# RTSigh

A real-time strategy engine for the Apollo Vampire V4 (68080, SAGA) that reads the data files of
DreamForge/SSI's War Wind (1996) and War Wind II: Human Onslaught (1997), and will also run a game
of our own with original art, units and campaign.

**To play the original games you need your own copy** (both are on GOG and Steam; War Wind itself
is currently free on both). This repository contains no game data and none may be added.

## Ground rules
- Clean-room: formats worked out from the data files themselves and from public community notes
  (IceReaper/retroGDX, MIT). Data tables inside the executables (unit and building stats) are
  read like any other data file. Since 2026-12-06 the original's code is read too, where the
  data files can't tell us a rule (campaign objectives, for one), to learn what the game does.
  Its code is never copied: the engine is our own code, and the docs describe rules in our own
  words.
- The engine's own formats are ours; the War Wind files are read by an importer.
- War Wind data is little-endian; the engine swaps on load.

## Layout
- `engine/`   the engine: portable C, no platform code
- `platform/` what each platform provides (`plat.h`); `sdl.c` is the PC version (SDL2)
- `src/`      readers for the War Wind files, shared by the engine and the tools
- `tools/`    data inspection tools and test rigs for the PC
- `docs/`     format notes and game rules in our own words

## Building and running on the PC
Needs a C compiler, SDL2 and zlib. `make` builds `build/rtsigh` and the tools.

    build/rtsigh [--scale N] [--at X,Y] WARWIND_DIR [MAP]

WARWIND_DIR is your War Wind folder (the one with `Data/`). MAP is a map under `Data/`, by default
`NETWORK/LEVEL50.LVL`; campaign maps are `SCENARIO/LEVELS.DAT:0` to `:27`. So far it shows the map
with everything placed on it. Left click or drag selects units, right click sends your units
there (they find a way round water, buildings and walls). The minimap in the sidebar moves the
view (left click) or sends units (right click). Fog of war hides what your units can't see;
`--fog classic` draws it like the original, `--fog off` turns it off. Arrow keys or the mouse at
the window edge scroll; Escape quits. Unit stats come from your WW.EXE. `--shot OUT.png` draws one frame to
a PNG without a window (see `engine/main.c` for the test options). `make test` runs the
simulation checks against your data (`make test WW="path to War Wind"`).
