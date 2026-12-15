# Playing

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
user data folder; a saved game, like a network game's record, loads only on the kind of machine
that made it: a V4's not on a PC, nor the other way round); F1 is the game's help, Tab or Pause a tactical pause (orders are still taken); F9-F12 choose who
your Inns attract; Alt + right click sets way points (end on the unit for a patrol), Ctrl + right
click moves a leader's group in formation, Space + right click attacks hand to hand; hold the
right button on a unit's picture for its numbers, "[" and "]" for the Inn and projects lists;
the cinematics play as in the game (`--no-intro` skips the two at the start; Escape or a click ends one); Escape opens the game menu (save, load, restart, review the goal, main menu, quit; the game waits while it is open). Game options (speed, opponent difficulty, scroll speed, health bars) are on the race menu and in the game menu; they are kept in options.cfg in the same folder as the saves, which also holds our own choices (Smooth Fog=0 gives the original's checkerboard fog; Screen Width and Screen Height, or `--size 1024x768`, give a larger play screen that shows more of the map, with the menus still 640x480; VSync=0 and Fullscreen=1, or `--vsync 0` and `--fullscreen`; Alt + Enter switches to the whole display and back; the word More between the options panel's Accept and Back, or Tab, turns to a page of ours with the size, Full Screen, VSync and Smooth Fog). Sound options: the original's panel (race menu and game menu): effects and music on/off and volume, and the track played in a game. Sound: the recorded music and the game's effects (units' voices for clicks, orders, blows, hits and falls; bolts and spells; the alarm when something of yours is hit out of view; engines of riders, vehicles and drones; a job done; menu and interface clicks); volumes, music on/off and the track in play are in options.cfg too (Sound FX Volume, Music Volume 0-64, Music Status, Music Selection 0-11). MIDI music: `MIDI Music=1` in options.cfg (or `--midi PORT` for one run) plays the game's Data/MIDI files to a MIDI port instead of the recordings, as the original does when the recordings are not installed; `MIDI Port=` takes an ALSA `client:port`, part of a port's name (`UM-ONE`), or nothing for the first hardware port. A track whose MIDI file is missing (GOG's copy lacks stormgm and shadowgm, tracks 0, 4 and 7) plays its recording. Linux only for now (ALSA); other systems build without it. Fog of
war: `--fog classic` draws it like the original, `--fog off` turns it off. Unit stats, the
game's rules and each campaign mission's script for its computer sides come from your WW.EXE.
