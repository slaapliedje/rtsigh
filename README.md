# RTSigh

A new engine for DreamForge/SSI's real-time strategy games **War Wind** (1996) and **War Wind II:
Human Onslaught** (1997). It reads the games' own data files, so you play the original campaigns,
maps, art, sound and music, on Linux, Windows, macOS and the Apollo Vampire V4 (68080, SAGA). Later it
will also run a game of our own, with original art, units and campaign.

The originals are hard to run today: black screens, a fixed 640x480, no Linux, network play over
IPX. RTSigh is written from scratch in portable C and adds what a player expects now:

- larger play screens, full screen, vsync, smooth fog (each optional: the original look is one
  setting away);
- network play over TCP, between Linux, Windows and the V4;
- a tactical pause, MIDI music to a real synthesizer;
- a map editor inside the game that saves the games' own formats.

**You need your own copy of the games.** This repository contains no game data and none may be
added.

| Game | GOG | Steam |
|---|---|---|
| War Wind | [gog.com](https://www.gog.com/game/war_wind) | [store.steampowered.com](https://store.steampowered.com/app/1741140/War_Wind/) |
| War Wind II: Human Onslaught | [gog.com](https://www.gog.com/game/war_wind_ii_human_onslaught) | [store.steampowered.com](https://store.steampowered.com/app/1741150/) |

The GOG and Steam copies hold the same game files, byte for byte, and both are tested.

## Status

| | War Wind | War Wind II |
|---|---|---|
| Campaigns, built-in and custom scenarios | all four races, every mission | all four sides, every map |
| Computer players | the game's own, rebuilt, on single maps (an option gives ours); ours in campaigns and network games | the game's own plan, rebuilt (an option fixes its bugs) |
| Cinematics, music, sound | yes | yes |
| Network play | yes | yes |
| Map editor | yes | yes |
| Linux | yes | yes |
| Windows (64-bit) | yes, tried on Windows 10 and 11 | builds; not tried on Windows yet |
| macOS (Apple silicon, Intel) | builds and plays (tried headless on Apple silicon) | builds; not tried yet |
| Vampire V4 | runs on its own screen: menus, films, play, about 40 pictures a second | not tried on the machine yet |

Not there yet: campaigns of your own (a text file of maps, goals and triggers), your own maps
over the network, saved games that move between a V4 and a PC (each loads only its own). [PLAN.md](PLAN.md) has the details.

## Installing a release

What each release fixed and added is in [CHANGELOG.md](CHANGELOG.md).

Each release has an archive per system; none holds any game data. Install the games from GOG or
Steam first.

- **Linux:** unpack `rtsigh-VERSION-linux-x86_64.tar.gz` and run `rtsigh/warwind` or
  `rtsigh/warwind2`. `rtsigh/rtsigh --launchers` adds each game you have, and its map editor, to
  your desktop's menu with an icon drawn from the game (`--launchers remove` takes them out).
  It needs SDL2 (and ALSA for MIDI) from your distribution.
- **Windows:** open `rtsigh-VERSION-windows-x86_64.msi` (an installer package: Windows' own
  installer runs it). It is not signed, so Windows may say it does not know the publisher. It
  installs for your user only and adds **War Wind** and **War Wind II** (and their map editors)
  to the Start menu, folder RTSigh, and the desktop; remove it under Settings, Apps. If RTSigh
  cannot find your Steam or GOG copy of a game, it says so and lets you choose the game's
  folder; it remembers it.
  Antivirus programs sometimes flag small unsigned programs such as this one. Every download is
  built from this source by GitHub (see the Actions tab), not on anyone's PC.
  Without installing: unpack `rtsigh-VERSION-windows-x86_64.zip` anywhere and run
  `RTSigh\War Wind.exe` or `RTSigh\War Wind II.exe`.
- **macOS:** unpack `rtsigh-VERSION-macos-arm64.zip` (Apple silicon) or `-x86_64.zip` (Intel) and
  open `War Wind.app` or `War Wind II.app` in `RTSigh`; they are not signed, so the first time
  right-click one and choose Open.
- **Vampire V4:** unpack `rtsigh-VERSION-vampire-v4.zip` (UnZip comes with ApolloOS) and
  double-click **Install-RTSigh** in the `RTSigh-Install` drawer. It makes an `RTSigh` drawer
  where you choose, then gets the games' files one of three ways:
  - **over the network from your PC:** it starts v4recv, which shows a code; on the PC run
    [v4send](https://github.com/slaapliedje/v4send) in the `manifests` folder of RTSigh's PC
    download (`v4send warwind` or `v4send warwind2`), which finds your Steam or GOG copy and the
    Vampire by itself;
  - **from a drawer:** a copy of the game's folder on a USB stick, a CD or a network share;
  - **later:** put the game's folder (the one with WW.EXE or WARWIND2.EXE) in the RTSigh drawer as
    `WarWind` or `WarWind2` yourself. The `VIDS` films can be left out to save room.

  To play, double-click **War Wind** or **War Wind II** in the `RTSigh` drawer; **War Wind
  Editor** and **War Wind II Editor** open the map editor. The installer makes these icons for
  each game it finds, from the game's own art (rtsigh makes any that are missing when it starts,
  and `rtsigh --icons` only makes them). The program `rtsigh` has no icon of its own; from the
  Shell it plays the game played last. RTSigh looks for the games in `WarWind` and `WarWind2` in its own
  drawer and in `Games:WarWind` and `Games:WarWind2`, or takes `--game 2` or a folder's path in
  the Shell. It needs a 640x480 RTG mode and AHI for sound.

RTSigh finds an installed game by itself on Linux, Windows and macOS; otherwise name the folder.

## Building

**Linux:** a C compiler, SDL2 and zlib (ALSA for MIDI, optional). `make` builds `build/rtsigh`.

**Windows:** cross-built with MinGW-w64 and SDL2's MinGW development package:
`make win WIN_SDL=path/to/SDL2-2.x/x86_64-w64-mingw32` gives `build/win/rtsigh.exe` and
`SDL2.dll`. MIDI goes to the system's MIDI mapper unless a device is chosen.

**macOS:** the Xcode command line tools and, from Homebrew, `sdl2`, `pkg-config` and
`dylibbundler`. `make mac` gives `build/War Wind.app` and `build/War Wind II.app`, each with SDL2
inside. They are not signed: start one
the first time with right-click, Open. MIDI goes out through CoreMIDI to a device or a software
synth (macOS has no built-in General MIDI synth there). The games are found beside the app, in
Steam, GOG Galaxy, CrossOver or Whisky, or wherever you point it.

Every push is built for Linux, Windows and macOS (Apple silicon and Intel) by GitHub Actions
(`.github/workflows/build.yml`).

**Vampire V4:** with bebbo's `m68k-amigaos-gcc`, `make build/v4/rtsigh`. It needs an RTG screen
mode of 640x480 and, for sound, AHI. `make dist-v4` also takes v4recv from the
[v4send](https://github.com/slaapliedje/v4send) repo, cloned next to this one (`V4SEND=path` for
another place).

**Release archives:** `make dist-linux`, `make dist-win` (with `WIN_SDL` as above) and
`make dist-v4` put them in `build/dist`. A tag `v*` pushed to GitHub builds Linux, Windows and
macOS and makes a draft release from them; the V4's archive is added to it by hand.

## Running

    rtsigh                                             the game played last, else an installed copy
    rtsigh --game 2                                    the same, War Wind II
    warwind, warwind2, "War Wind II.exe"               rtsigh under a game's name starts that game
    rtsigh --launchers [remove]                        Linux: menu entries for the games found and their editors
    rtsigh --editor [--game 2]                         straight into the map editor; leaving it quits
    rtsigh "path/to/War Wind"                          the menus, as in the original
    rtsigh "path/to/War Wind II - Human Onslaught"     the same for War Wind II
    rtsigh --size 1920x600 --fullscreen GAME_DIR       a larger play screen (640x480 to 7680x4320), the whole display
    rtsigh --host GAME_DIR / --join ADDRESS GAME_DIR   network play (TCP port 47112)

With no folder named, RTSigh looks for the games where Steam, GOG Galaxy, Heroic and Wine put
them on Linux and Windows, and in the folder it is started from. GAME_DIR is the folder the store
installed the game into (the one with WW.EXE or WARWIND2.EXE). Unit stats and rules are read from
those programs, so they must be there.

In play: left click or drag selects, and the selection's commands show in the strip at the bottom
(an option; right click on a unit opens them beside it as in the original); right click orders.
F1 is the game's help, Tab or Pause a tactical pause, F5 quick save, F8 quick load, Escape the
game menu. Options, both the original's and ours, are kept in `options.cfg` next to the saves.
**Our options:** Escape, then **Change Display Options** (War Wind; in War Wind II and on the
main menu: Game Options, then the word **Display**, or Tab). They are three pages, turned by the
word between Accept and Back: Display (the screen's size, full screen, vsync), Graphics (Smooth
Fog, Even Pixels) and Play (the computer player's option, Command Strip, Computers Fight). A new
size counts as soon as the panel is accepted; on an Amiga the sizes offered are its 256-colour
screen modes, and one chosen counts from the next start.
**Computers Fight** (on the Play page, off at first): in the original a unit starts a fight by
itself only when a person's units are involved, so computer players leave each other alone and
creatures bother only you. With this on, computer players' units and creatures go for each other
too when they meet (allies excepted). Not in network games.
**Zoom (large displays):** in play, Ctrl with + or -, or Ctrl with the mouse wheel. Zooming in
shows less of the map with everything larger; out, more of it, smaller. It picks the screen size
that fills the display (or a window as large as the display has room for) with every pixel 1, 2,
3 ... across, so on a 4K display 1280 x 720 comes out three times as large. Not on an Amiga.
[docs/playing.md](docs/playing.md) has every key and option, [docs/editor.md](docs/editor.md) the
map editor, [docs/network.md](docs/network.md) network play.

## How it was made

- Clean room: the file formats were worked out from the data files themselves and from public
  community notes (IceReaper/retroGDX). To learn rules the data cannot tell (campaign goals, the
  computer players), the original programs' code was read. None of it was copied: the engine is
  our own code, and the docs describe the rules in our own words.
- Data tables (unit and building stats) are read from your copy of the game when it starts.
- The engine is tested by bots that play the real program: through the menus, every command of
  every unit, all campaigns, random play under the memory checkers, and games between machines
  that must stay the same game. [docs/testing.md](docs/testing.md) has the details.

## Layout

- `engine/`   the engine: portable C, no platform code
- `platform/` what each platform provides (`plat.h`): SDL2 for the PC, AmigaOS for the V4
- `src/`      readers for the War Wind files, shared by the engine and the tools
- `tests/`    simulation checks, sweeps and benchmarks
- `tools/`    data tools, the bots and the V4 test rig
- `docs/`     format notes and game rules in our own words

## Thanks

To Mosquitoslayer, whose long and careful reports from the original game (prices, the creatures,
the buildings, the computer player, what the screen should show, with screenshots) are behind
most of the War Wind fixes since 0.2.1. The changelog's "reported" entries are theirs.

## Licence

RTSigh is free software under the GNU General Public License, version 3 or later; see
[COPYING](COPYING).

War Wind and War Wind II are trademarks of their owners. RTSigh is not affiliated with or endorsed
by them, and it contains none of their data.
