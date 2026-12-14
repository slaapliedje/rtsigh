# Testing

`--shot OUT.png` draws one frame to a PNG without a window
(see `engine/main.c` for the test options). `make test` runs the
simulation checks against your data (`make test WW="path to War Wind"`). `make sweep` loads every
campaign mission and scenario map and lets the computer play all sides for 10 game minutes
(`MINUTES=30` for longer), checking the game's rules every step; a crash or hang on one map is
reported and the sweep goes on. `make campaign-check` runs the 28 campaign missions up to an hour each with their goals checked, the computer playing your side too, and says which were won, lost (and why) or still open; `SWEEP_TRACE=1` on the sweep prints each of player 1's losses and who stood nearest. `make campaign-odds` (`SEEDS=`, 8) plays each mission that many times with other rolls of the dice (`SWEEP_SEED`) and says how often it was won: a plan that wins now and then wins by luck.

## The V4

The V4 build has begun with the simulation: `make v4-check` (needs bebbo's `m68k-amigaos-gcc` on the path or in `V4CC`, Amiberry, a Kickstart ROM and UAEquit; see tools/v4/emu.sh) builds tests/v4bench.c for 68k AmigaOS, plays five games on the PC and in the emulator and checks that both play the same game. `V4_HOST=address make v4-hw` does the same on a real V4 over rsh and scp (the War Wind folder is expected in `Games:WarWind`, or `V4_WW`), with the time every ten game seconds cost. `make build/v4/rtsigh` builds the whole engine for 68k AmigaOS (platform/amiga.c: an 8-bit screen from the display database, Intuition's mouse and keys, timer.device, sound through ahi.device), and `make v4-tour` checks in the emulator that its bot mode shows the same pictures as the PC build. On a real V4SA it has run on its own 640x480 screen (films, menus, play) with the PC's pictures, at 15 ms a frame of play before the picture goes to the screen and some 39 pictures a second on it, and its sound has played through AHI at volume 0; PLAN.md has the measurements and what is not yet tried there (a person at the mouse, and ears).

## Bots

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
