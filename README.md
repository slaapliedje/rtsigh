# RTSigh

A real-time strategy engine for the Apollo Vampire V4 (68080, SAGA) that reads the data files of
DreamForge/SSI's War Wind (1996) and War Wind II: Human Onslaught (1997), and will also run a game
of our own with original art, units and campaign.

**To play the original games you need your own copy** (both are on GOG and Steam; War Wind itself
is currently free on both). This repository contains no game data and none may be added.

## Ground rules
- Clean-room: formats worked out from the data files themselves and from public community notes
  (IceReaper/retroGDX, MIT). The game executables are never disassembled.
- The engine's own formats are ours; the War Wind files are read by an importer.
- War Wind data is little-endian; the engine swaps on load.

## Layout
- `src/`   engine sources (portable C: host build for tests, V4 build for play)
- `tools/` data inspection tools for the PC
- `docs/`  format notes in our own words
