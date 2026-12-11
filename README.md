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

    build/rtsigh [--scale N] WARWIND_DIR              the menus, as in the original
    build/rtsigh [--scale N] WARWIND_DIR MAP          straight into a map
    build/rtsigh --campaign RACE[:MISSION] WARWIND_DIR
    build/rtsigh --load FILE WARWIND_DIR
    build/rtsigh --host [--name NAME] WARWIND_DIR      network play: host a game
    build/rtsigh --join ADDRESS [--name NAME] WARWIND_DIR    network play: join it
    build/rtsigh --record FILE ... / --replay FILE WARWIND_DIR   record a game's orders, play them back

Network play (docs/network.md): "Network game" on the list of custom games opens a screen to
host, or to type the host's address and join. The host picks a custom map as usual, and its
set-up screen is the lobby; a machine that joins sees it and clicks a slot to take it. TCP port
47112 (`--port`).

WARWIND_DIR is your War Wind folder (the one with `Data/`). With no map the game starts at the
original's main menu: a race's emblem opens its menu (leader's and clan's names, Begin new
campaign, Load a saved game, Load a built-in scenario: the race's three in turn, options, View
ideology, earned cinematics, View credits), the centre figure a list of the custom scenarios (Accept opens the
setup: click a slot's player or race to change it, Accept again plays), the diamonds load the
saved game, show the credits or quit. Given your War Wind II folder, it starts at War Wind II's own main menu: a side's emblem opens that campaign's screen, with its opening briefing and Start, the mortarboard the tutorial, the arrow loads the saved game, the bottom button quits; the credits roll from it and from a campaign's screen, whose options and sound buttons open War Wind II's panels; multi-player and the editor are not in yet. Its maps end on the side's Victory or Defeat picture with the six counts, then the game's film for that map won or the side's lost film. Between two campaign maps comes the game's own Hall of Heroes screen: survivors dragged into its eight slots, then into the next map's places, and the leader chosen. The opening film plays at the start and from the menu's film button, and a campaign's films button replays the films of its maps won. MAP is a map under `Data/` (`NETWORK/LEVEL50.LVL` is Confluence; campaign
maps are `SCENARIO/LEVELS.DAT:0` to `:27`). In play: left click or drag selects, right click
orders, right click on a unit opens its commands; F5 saves and F8 loads (one quick save in your
user data folder); F1 is the game's help, Tab or Pause a tactical pause (orders are still taken); F9-F12 choose who
your Inns attract; Alt + right click sets way points (end on the unit for a patrol), Ctrl + right
click moves a leader's group in formation, Space + right click attacks hand to hand; hold the
right button on a unit's picture for its numbers, "[" and "]" for the Inn and projects lists;
the cinematics play as in the game (`--no-intro` skips the two at the start; Escape or a click ends one); Escape opens the game menu (save, load, restart, review the goal, main menu, quit; the game waits while it is open). Game options (speed, opponent difficulty, scroll speed, health bars) are on the race menu and in the game menu; they are kept in options.cfg in the same folder as the saves, which also holds our own choices (Smooth Fog=0 gives the original's checkerboard fog; Screen Width and Screen Height, or `--size 1024x768`, give a larger play screen that shows more of the map, with the menus still 640x480; VSync=0 and Fullscreen=1, or `--vsync 0` and `--fullscreen`; Alt + Enter switches to the whole display and back; the word More between the options panel's Accept and Back, or Tab, turns to a page of ours with the size, Full Screen, VSync and Smooth Fog). Sound options: the original's panel (race menu and game menu): effects and music on/off and volume, and the track played in a game. Sound: the recorded music and the game's effects (units' voices for clicks, orders, blows, hits and falls; bolts and spells; the alarm when something of yours is hit out of view; engines of riders, vehicles and drones; a job done; menu and interface clicks); volumes, music on/off and the track in play are in options.cfg too (Sound FX Volume, Music Volume 0-64, Music Status, Music Selection 0-11). MIDI music: `MIDI Music=1` in options.cfg (or `--midi PORT` for one run) plays the game's Data/MIDI files to a MIDI port instead of the recordings, as the original does when the recordings are not installed; `MIDI Port=` takes an ALSA `client:port`, part of a port's name (`UM-ONE`), or nothing for the first hardware port. A track whose MIDI file is missing (GOG's copy lacks stormgm and shadowgm, tracks 0, 4 and 7) plays its recording. Linux only for now (ALSA); other systems build without it. Fog of
war: `--fog classic` draws it like the original, `--fog off` turns it off. Unit stats, the
game's rules and each campaign mission's script for its computer sides come from your WW.EXE. `--shot OUT.png` draws one frame to a PNG without a window
(see `engine/main.c` for the test options). `make test` runs the
simulation checks against your data (`make test WW="path to War Wind"`). `make sweep` loads every
campaign mission and scenario map and lets the computer play all sides for 10 game minutes
(`MINUTES=30` for longer), checking the game's rules every step; a crash or hang on one map is
reported and the sweep goes on. `make campaign-check` runs the 28 campaign missions up to an hour each with their goals checked, the computer playing your side too, and says which were won, lost (and why) or still open; `SWEEP_TRACE=1` on the sweep prints each of player 1's losses and who stood nearest. `make campaign-odds` (`SEEDS=`, 8) plays each mission that many times with other rolls of the dice (`SWEEP_SEED`) and says how often it was won: a plan that wins now and then wins by luck.

The V4 build has begun with the simulation: `make v4-check` (needs bebbo's `m68k-amigaos-gcc` on the path or in `V4CC`, Amiberry, a Kickstart ROM and UAEquit; see tools/v4/emu.sh) builds tests/v4bench.c for 68k AmigaOS, plays five games on the PC and in the emulator and checks that both play the same game. `V4_HOST=address make v4-hw` does the same on a real V4 over rsh and scp (the War Wind folder is expected in `Games:WarWind`, or `V4_WW`), with the time every ten game seconds cost. `make build/v4/rtsigh` builds the whole engine for 68k AmigaOS (platform/amiga.c: an 8-bit screen from the display database, Intuition's mouse and keys, timer.device, sound through ahi.device), and `make v4-tour` checks in the emulator that its bot mode shows the same pictures as the PC build. On a real V4SA it has run on its own 640x480 screen (films, menus, play) with the PC's pictures, at 15 ms a frame of play before the picture goes to the screen and some 39 pictures a second on it, and its sound has played through AHI at volume 0; PLAN.md has the measurements and what is not yet tried there (a person at the mouse, and ears).

The bots play the real program through `--bot` (commands on standard input, one report line
after each; see `engine/bot.h`): `make bot-walk` goes through the menus (each race's ideology
pages, credits and a built-in scenario too), every command on every unit's bar, quick save and
load, and all four campaigns won mission by mission with the test cheat (a quick save and load on each map, and the first one lost once); `make bot-ww2-menu` goes from War Wind II's main menu to a won and a lost map and back; `make bot-monkey` (`STEPS=`, `SEED=`) plays at random, and `make bot-monkey2` does the same in War Wind II on maps picked by chance. `make bot-ww2-campaigns` plays War Wind II's four campaigns from the first map to the last (both answers where a map asks), saving and loading on every map, and loses a map once. Both use a build with the address
and undefined-behaviour checkers and write what looks wrong, with screenshots, to
`out/bot-*/issues.md`. Their saves go to a folder of their own (`RTSIGH_HOME`). `make
bot-scenarios` starts each of the 39 scenarios and lets it run 5 game minutes with the player
idle, flagging any that is won that way or lost within 30 seconds.
`make bot-fleet` (`MINUTES=`, `JOBS=`, `ASAN=1`, `GAMES=scen:8:0,camp:2:2`) is the fleet: a bot for
every scenario with each of the four races and for every campaign mission, 184 games side by
side. Each gives itself resources, influence and quick work, then goes from unit to unit using
every command on its bar and second rows (building, hiring, training, spells, research and
upgrades inside the research buildings, vehicles), checks that each order has its effect, and
half way saves, loads and compares everything of its side. The engine checks its own rules
while they play (`engine/audit.h`). `out/fleet/report.md` has the issues of all games together,
with pictures in each game's folder, the messages orders were answered with, and which commands
were used.
