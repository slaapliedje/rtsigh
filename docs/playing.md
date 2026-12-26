# Playing

How to start a game, the keys and the options. Installing is in the [README](../README.md),
network play in [network.md](network.md), the map editor in [editor.md](editor.md).

## Starting

- **By icon or name:** the War Wind and War Wind II launchers (or `warwind`, `warwind2`) start
  that game. Plain `rtsigh` starts the game played last.
- **By folder:** `rtsigh GAME_DIR` starts the game in that folder, the one with WW.EXE or
  WARWIND2.EXE. Unit stats, the rules and each campaign mission's script are read from that
  program, so it must be there.
- **One map:** `rtsigh GAME_DIR MAP` plays a map under `Data/` straight away.
  `NETWORK/LEVEL50.LVL` is Confluence; War Wind's campaign maps are `SCENARIO/LEVELS.DAT:0`
  to `:27`.

## The menus

**War Wind** starts at the original's main menu.

- A race's emblem opens its menu: leader's and clan's names, Begin new campaign, Load a saved
  game, Load a built-in scenario (the race's three in turn), options, View ideology, earned
  cinematics, View credits.
- The centre figure lists the custom scenarios. Accept opens the set-up: click a slot's player
  or race to change it, Accept again plays. "Network game" on that list hosts or joins a game.
- The diamonds load the saved game, show the credits or quit.

**War Wind II** starts at its own main menu.

- A side's emblem opens that campaign's screen, with its opening briefing and Start. Its
  options and sound buttons open War Wind II's panels, and its films button replays the films
  of maps already won.
- The mortarboard is the tutorial, the arrow loads the saved game, the bottom button quits.
- A map ends on the side's Victory or Defeat picture with the six counts, then the game's film.
- Between two campaign maps comes the Hall of Heroes: drag survivors into its eight slots, then
  into the next map's places, and choose the leader.

The cinematics play as in the games. `--no-intro` skips the two at the start; Escape or a click
ends one.

## In play

| Do | How |
|---|---|
| Select | left click, or drag a box |
| Order | right click on the ground, an enemy, a building |
| A unit's commands | the strip at the bottom of the screen (the Command Strip option); a right click on the unit opens them beside it, as in the original |
| A unit's numbers | hold the right button on its picture |
| Way points | Alt + right click; end on the unit itself for a patrol |
| Move a leader's group in formation | Ctrl + right click |
| Attack hand to hand | Space + right click |
| Who your Inns attract | F9 to F12 |
| The Inn and projects lists | `[` and `]` |
| Tactical pause (orders are still taken) | Tab or Pause |
| The game's help | F1 |
| Quick save, quick load | F5, F8 |
| Zoom in and out (not on an Amiga) | Ctrl with + or -, or Ctrl with the mouse wheel |
| The whole display and back | Alt + Enter |
| Game menu | Escape: save, load, restart, review the goal, main menu, quit. The game waits while it is open. |

In War Wind the leader's command row also has Raise Influence (the star, last): 1000 resources
for 1000 Influence. It shows only while you have the resources and Influence is not full.

## Saved games

- One quick save (F5, F8), kept in your user data folder, and the games' own save and load.
- A saved game, like a network game's record, loads only on the kind of machine that made it:
  a V4's not on a PC, nor the other way round.
- A new release may refuse older saves; the [changelog](../CHANGELOG.md) says when.

## Options

The games' own options (speed, opponent difficulty, scroll speed, health bars, sound) are on
the race menu and in the game menu, as in the originals.

Ours are three more pages of the same panel. The word between Accept and Back names the next
page and turns to it; Tab goes to the first. In War Wind's game menu the line **Change Display
Options** opens them directly.

| Page | Option | What it does |
|---|---|---|
| Display | Screen Size | a larger play screen shows more of the map; the menus stay 640x480. On an Amiga the sizes offered are its 256-colour screen modes, and a new one counts from the next start. |
| Display | Full Screen | the whole display, or a window |
| Display | VSync | waits for the display before showing a picture |
| Graphics | Smooth Fog | off gives the original's checkerboard fog |
| Graphics | Even Pixels | keeps every pixel the same size when the window is not a whole multiple of the picture; off gives plain scaling. Not shown on an Amiga. |
| Play | Own Computer (War Wind) | on single maps the computer player is the original's, rebuilt; this brings back RTSigh's own |
| Play | Fix Computer (War Wind II) | puts right the slips in the original's computer player |
| Play | Command Strip | a selected unit's commands along the bottom of the screen |
| Play | Computers Fight | computer players' units and creatures go for each other when they meet, where the original has them fight only a person's units. Not in network games. |

Everything is kept in `options.cfg`, in the same folder as the saves, under the names the
original uses and ours after them (`Smooth Fog`, `Screen Width`, `Screen Height`, `VSync`,
`Fullscreen`, `Even Pixels`, `Command Strip`, ...). The same from the command line for one
run: `--size 1024x768`, `--fullscreen`, `--vsync 0`, `--fog classic` (the original's look) or
`--fog off`.

## Sound and music

- The original's sound panel (race menu and game menu): effects and music on or off, their
  volumes, and the track played in a game.
- Effects are the games' own: units' voices, blows and falls, bolts and spells, the alarm when
  something of yours is hit out of view, engines, a job done, and the interface clicks.
- **MIDI music:** `MIDI Music=1` in `options.cfg` (or `--midi PORT` for one run) plays the
  game's `Data/MIDI` files to a MIDI port instead of the recordings, as the original does when
  the recordings are not installed.
  - Linux (ALSA): `MIDI Port=` takes a `client:port`, part of a port's name (`UM-ONE`), or
    nothing for the first hardware port.
  - Windows: the system's MIDI mapper unless a device is named.
  - macOS: CoreMIDI, to a device or a software synth.
  - A track whose MIDI file is missing plays its recording (GOG's copy lacks stormgm and
    shadowgm: tracks 0, 4 and 7).
