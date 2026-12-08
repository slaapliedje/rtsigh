# Observing the original games

Behaviour and pictures are checked against the originals running under Wine on the player's own
copy. Nothing is disassembled; we only look at the screen and control mouse and keyboard.

## Rig: `tools/wwshot.sh`
- `tools/wwshot.sh setup` once: creates a Wine prefix (default `~/.local/share/wineprefixes/warwind`).
- `tools/wwshot.sh shot OUT.png [SECONDS]`: starts the game, skips the intro, captures the main menu.
- `tools/wwshot.sh campaign OUT.png [RACE]`: starts a campaign (tharoon, obblinox, eaggra,
  shamali) and captures mission 1, leaving the game running. Mission 1 is LEVELS.DAT slot 0 for
  the Tha'Roon (view origin at map pixel 312,1128), 7 for the Obblinox (4080,96), 14 for the
  Eaggra (1296,2112), 21 for the Shama'Li (1968,3120).
- Scrolling: the arrow keys. A left click on the minimap orders the selected units there.
- Enemy units stay hidden under fog, so a race's units are measured on its own campaign.
- `tools/wwshot.sh start` / `stop`: leave it running for scripted input (`DISPLAY=:98 xdotool ...`).

The game gets its own headless X server on display `:98`: Xorg with the dummy video driver and
`tools/xorg-dummy.conf`. Started through `/usr/lib/Xorg` directly as an ordinary user (the
`Xorg.wrap` front end refuses non-console users).

## What War Wind needs under Wine (found 2026-12-05)
- **Windows 98 version.** On NT versions it stops with "Operation under Windows NT is not
  supported".
- **Real display mode changes.** It sets 320x240x8 for the intro videos and 640x480x8 for the game
  through DirectDraw. Wayland desktops and Xvfb refuse these mode changes (Xvfb has one fixed mode),
  and the screen stays black while sound plays. The dummy X server has both modes.
- **Native Cinepak codec** (`winetricks cinepak`). Wine's own decoder reports corruption on the
  intro videos and the game never shows anything.
- **GOG's `ddraw.dll` wrapper** (in the game folder, override ddraw=native,builtin). With Wine's own
  DirectDraw the menus work but the game crashes the moment a mission starts ("memory could not be
  written" at address 0). The wrapper draws through Direct3D 9, which runs on the server's software
  OpenGL (llvmpipe); it needs the 320x240 mode too.
- The registry value GOG's installer sets: `HKLM\Software\Strategic Simulations Inc.\War Wind\1.0`,
  `Full Screen Cinematics` = 0.
- The multiplayer wizard's single-player game with both other slots closed crashed the same way;
  not retried with the wrapper.
- Sound off in the prefix (Audio driver = empty) for scripted runs.

## Checks so far
- Mission 1 of all four campaigns against maprender: 98.0%, 93.8%, 97.7% and 98.4% of the visible,
  not fog-dimmed pixels equal (Tha'Roon, Obblinox, Eaggra, Shama'Li). The rest is unit facing and
  animation, selection marks, and the fog's dithered edges.
- Campaign map 0, opening view: terrain, roads, plants and four unit types match our render in
  every pixel; 96.5% of all visible pixels are equal, the rest being unit facings and animation,
  selection marks and units that had moved. Fog of war blacks out every other pixel; comparisons
  skip black pixels.
- Main menu = RES.004 picture 5 with RES.001 palette 1: no differing pixel outside the cursor and
  the hint text line.

## War Wind II
- `WARWIND2.EXE` runs in the same prefix and on the same server with nothing added. Escape skips
  the intro; the multiplayer wizard (same layout as WW1's) lists the network scenarios by title.
- Badlands, single player with two computer slots: the opening view shows map pixel (2278, 335) at
  screen (6, 24); the view is 482 x 432. Against map2render, 82 % of the unfogged view is equal,
  the rest being fog edges (WW2's fog is a half-tone, not black).
- Campaigns: the main menu's corner emblems (94,84 Overlord; 543,84 Marines; 94,380 Descendants;
  543,380 S.U.N.) open the campaign screen with the first briefing; Start Game (350,25), then the
  tip of the day (its right button moves on), then Yes on the briefing (press and release slowly;
  a quick click is missed). Overlord mission 1 opens with screen (8,25) = map (0,0).

## Cheats and screens (WW1)
- Enter opens the message line; published cheat codes typed there work: `!i am the bishop of
  battle` wins the mission (checked: Tha'Roon mission 1 went to the Victory screen and the Hall of
  Heroes). Also published: `!golden boy` (resources), `!the sun also rises` (fog off), `!the
  great pumpkin` (wins the campaign); not tried yet.
- The game has a unit info display with numbers (strings "HitPoints: %d", "Melee Dmg:", "Range
  Dmg:", "Armor:", "Stealth:"). The Hall of Heroes hint says a right click on a hero slot shows it,
  but right clicks sent with xdotool did nothing there, neither quick nor held. Right clicks do
  reach the game in a mission (checked): on empty ground they clear the selection, on a selected
  unit they open its command bar (for the Tha'Roon leader: Move, Attack, Group move, Option
  screen). The in-mission sidebar has no info button (its hover hints, top to bottom: leader's
  name, influence, leader's portrait, total resources, show active units, show units in inn,
  selected object's name, first inventory, portrait, health bar, the five upgrades and the
  bio-upgrades figure), so the numbers screen is the Hall of Heroes one.
- `!golden boy` checked: "Cheater most foul!" and the resource counter goes from 0 to 5000.
  Tha'Roon mission 1 has no worker (leader, Executioners, a Rogue), so measuring build and
  training prices needs a scenario that starts with workers.
- The map editor (Editor/MAPEDIT.EXE, started from its own folder) runs on the same server; it
  ignores a map named on its command line. It saves anywhere through its dialog (e.g. a Z:\ path
  into a scratch folder), which is how the subtype names in formats.md were found.

## Single-player scenarios (WW1, with the wrapper)
- Main menu centre figure (320,250) opens the multiplayer wizard: Next (288,302), Single Player
  (175,217), Next, Finish (287,302); the scenario list is the drop-down at (166,47) (typing a
  letter cycles through titles starting with it). Each slot's Player drop-down offers Closed,
  Open, the player's name, and for computer slots Computer; Play at (424,136).
- A scenario with no computer player (Confluence with slots 2-3 closed) goes straight back to the
  main menu. Trench Warfare (TAG95, Seven vs. Computer) with slot 1 taken, the others closed and
  the Computer slot set to Computer starts (Shama'Li, 3000 R) and doesn't crash with the wrapper.
  `!golden boy` stacks (two uses: 13000). Its start area is attacked within a minute and the game
  returned to the menu (the leader was probably killed), so it is no place to time builds.

## Test scenario in a copy of the game (WW1)
- `cp -a "data-gog/War Wind/." out/wwcopy/` (git-ignored), then `tools/ww1testmap.py out/wwcopy`
  writes "AAA Rules Test" (LEVEL99/TAG99) into the copy: player 1's four Shama'Li units, one
  distant computer unit, 30000 resources. Start it with `WW_DIR=out/wwcopy tools/wwshot.sh start`,
  then the wizard: the title is the fourth press of A in the scenario list; slot 1 = the player,
  slots 2-7 Closed, Computer = Computer. The game warns "Player 8 was not given a leader"; No plays
  on. Pressing Escape in the wizard cancels it.
- Commands: right click a selected unit opens its bar to its right (Move, Attack, Build, Harvest,
  Repair for an Initiate); its icons need a slow click (button held about 0.3 s). Build opens a
  second row (Sanctuary, Hostel, Shelter, Temple, Offensive Wall, Rock Road, ...). The placement
  outline is green (0,152,0) where allowed and red (248,0,0) where not; a quick click places.
  S stops the selected unit.
- Measured at the default game speed: a rock road costs 50 per square (the worker kept laying it
  in a line, 10 squares = 500, until stopped). The Sanctuary cost 2750 (29500 -> 26750), as the
  hint says. Its build, one Initiate: the worker reached the site 18-22 s after the click; the
  building showed its middle stage at 35-40 s and its last picture change at 118-122 s, but the
  work went on: rerun with the worker's command bar polled every 15 s (it shows only Stop while the
  worker builds), the bar came back between 200 and 214 s. Most of the open ground near the start refused the Sanctuary (one spot of 42 tried was
  allowed): the placement rule is not known yet.
- `tools/wwshot.sh test OUT.png` (with WW_DIR=out/wwcopy) starts the test scenario by itself.
- Walking speed: order a move along the open strip between the two trenches of the start area
  (y = 225 on screen), capture every 0.15-0.2 s and follow the selection box (its red/orange
  vertical edges, at least 20 pixels tall). Results in docs/rules.md.
- Don't park the mouse in a screen corner (630,470 included): the view scrolls by itself. Park
  it over the sidebar, e.g. (575,200).
- The placement outline blinks: green (0,152,0) where allowed, red (248,0,0) where not, yellow
  (232,248,0) as the in-between phase of either. Scan with two captures per spot and count green.
  Allowed spots so far were all on explored plain squares away from the trench lines and units;
  the exact rule is open.
- Inn: the figures standing in it are selectable; their bar's thumbs-up icon shows "Hire NAME
  (nR)" while hovered. Selected units' boxes: small units a full red/orange box, large ones
  (Cavalier) orange corner brackets (240,156,0).
- Placing a building: keep the cursor still over the spot for about 0.8 s before clicking. A
  click straight after moving there is ignored without a message (that was the cause of several
  "nothing was built" runs).
- A unit's command bar opens to its right, or to its left when the unit is near the right side
  of the view, and the build row under it is mirrored too. Poll a worker's state over the full
  width: its bar shows only Stop while it builds; the full bar has yellow (248,204,0) icon
  borders (about 400 pixels in a 30-pixel band).
- Clicking the minimap with the left button sends the selected units there; the right button
  moves the view. Arrow keys scroll ever faster the longer they are held.
- Repair on a building with a unit in it: click the building away from the unit, or the click
  goes to the unit and is ignored.
- Buildings have no command bar. Training and research are on the bar of a worker standing inside
  the building (send it there with a left click on the building). Near the right of the view the
  bar opens to the left, so the extra icons are its leftmost ones.
- Messages such as "You need to build a Shelter" are printed at the top left of the view for a
  few seconds, not in the hint line.
- Repair, build and research costs can be followed by cropping the counter (100x30+530+105) every
  few seconds and laying the crops out in a montage.
- Escape in a mission opens the game menu (save, load, game options, restart, main menu, quit).
  "Save current game" opens a Windows file dialog in the game folder's Saves directory (files
  .NSV for these scenarios). out/wwcopy/Saves/town1.nsv is the test scenario with a Sanctuary,
  a Temple, a Shaman and two Initiates, 30478 resources: load it instead of building again.
- Game options: Game Speed (default a little past the middle), opponent difficulty, scroll
  speed, and "Show Health Bars", which adds a bar a few pixels wide over each unit: too small
  to read hit points from.
- Repair and harvest targets: the cursor shows four blue corner marks over a valid target.
  Check for them before clicking; a click without them is ignored.
- Saved games load only from the in-game menu (Escape, "Load a saved game"), not from the main
  menu (which loads campaign saves) or the multiplayer wizard. `WW_DIR=out/wwcopy tools/wwshot.sh
  load NAME OUT.png` starts the test scenario and loads Saves/NAME.nsv. town2 adds a Hostel, a
  Shelter and a hired Cavalier to town1.
- The sidebar: the vertical green bar beside the leader's portrait is influence, the blue bar
  under it the leader's health (hover them for the names). A worker carrying loads shows them as
  bags beside its portrait.
- Catching a worker that shuttles out of view: drag a selection box over the area it passes
  through, read the selected name, and press S to stop it once it is caught.
- Combat scenarios: `tools/ww1testmap.py out/wwcopy cN` makes "AAC Creature Test", the quiet
  map with one creature (c10 Slinck Weed stays put; c0 Bonca wanders) 17 squares north of the
  start; `TEST_PRESSES=3 tools/wwshot.sh test` starts it. Keeping a computer unit instead
  ("AAB Combat Test") crashed the game when its base was removed, and brought its army when the
  base was kept.
- The Bonca (2026-12-07, `tools/ww1testmap.py out/wwcopy c0`, `TEST_PRESSES=3 tools/wwshot.sh
  test`, then six presses of Up): it wanders in and out of view within a few squares of the start
  area. Ordered (right-click the unit, Move, then the square) to the square beside it, an
  Initiate stood next to it about 40 s; its bar stayed full and the Bonca walked off.
- The Slinck Weed (2026-12-07, the same map made with `c10`): an Initiate moved beside it died in
  about 6 s; a Cavalier, moved beside it and then 20 squares off after a bite, was not followed.
- Tha'Roon 2 (2026-12-07, reached by winning mission 1 with the cheat, Accept twice in the Hall,
  the goal button, Begin, Yes): the leader and two Servants start in forest beside a Bonca. The
  Courthouse outline was red over the forest and everywhere along the bare path in view, as the
  engine has it (the nearest room is 34 squares off). The briefing warns of "enemy
  reconnaissance, including Eaggra and Shama'Li units": in the script, the human's second
  building sends a Scout and a Ranger (invisible) from 173,8. Not watched yet.
- Eaggra 1, checked against the engine (2026-12-07): after 10 idle minutes every unit is alive
  and the Obblinox stand still. Selecting everything on screen, A, then a click on the Obblinox
  nearest the leader: the others come one or two at a time from different sides, some shooting;
  about a minute later no Obblinox is left and 9 of the 13-14 Eaggra stand. The engine, given the
  same orders (`PLAN_EXPERIMENT=1` in the campaign check), ends with 9 units and no Obblinox.
- Keys: the letter in brackets in a command hint is its key: with a unit selected, A then a
  click on the target attacks, even when the unit is out of view.
- Health: the selected unit's sidebar bar (row y=380, x 531-625, colour 0,128,248) can be logged
  as fast as screenshots allow (about 50 a second for a 1-pixel crop).

## Campaign plans: what each second mission needs (engine findings, not yet seen in the original)

- Eaggra 2: no land route from the start to Ghumb; the clan's Jynni Creeper is Invisible (stealth 4)
  and no Obblinox there has any stealth sight, so it walks through the town. Both barges to the
  shore at 118,114, the Jynni carries the ten crates out to it one at a time, everyone takes some
  and the barges bring them to the mark: won in 5.6 minutes in our engine. A Foul Fess (lake
  creature) follows a barge across the lake.
- Shama'Li 2: nothing grows near the start; the nearest crystals are 160 squares east (150-174,
  110-120). Every Obblinox unit is on land with no walk from there: the mission needs barges (the
  briefing allows only barge and bridge research). Bridges are not in the engine yet.
  Won in our engine in 53 minutes: base by the eastern crystals; creatures killed for the 2500
  influence; a Designer (only rank 3 can find the barge in the Guild House, anyone finds the
  bridge) researches it; three barges sail full and together down the east sea to the Obblinox
  shore at about 156,170 (the land just over the narrow channel is shut off from them by forest);
  whoever has landed holds the landing until the crossing is done, then all hunt.
- Obblinox 2 (seen in the original, reached through Obblinox 1 with the win cheat and the Hall):
  the briefing says the Eaggra traitors flee south and must not reach the wild lands. Left alone
  for ten minutes the mission was neither lost nor won. In our engine the fleeing Scrubs walk to
  the bottom edge (45,187 within 75 s) and stay there without leaving the map, so the edge rule
  (goal byte 40) never fires either. The base's Grenadier (range 15, 5-50 + 6) and Rangers (range 8)
  beat our eleven fighters in under 20 s when they rush it; how the original's fight goes there
  is not yet watched.
- Comparing one fight with the engine: `tools/ww1testmap.py out/wwcopy uTYPE` turns the computer's
  nearest unit on the quiet test map into a unit of that type ("AAE Unit Test", TEST_PRESSES=4), and
  `SWEEP_FIGHT=N build/sweep out/wwcopy 2 NETWORK/LEVEL96.LVL` plays the same fight in the engine
  (player 1's units but the leader attack unit N; hit points every half second). In the original
  the map crashes ("memory could not be read") at the first move order once a unit has been
  changed to a type the map was not made with: the Grenadier (u69), and player 1's units given new
  types. Two causes, both found: a scenario game turns every unit into its owner's race's own
  (docs/formats.md, Race1-8), so the computer's race must be the new unit's; and a computer player
  left with no leader and no buildings crashes the game once your units move near it, so the unit
  test is built on the combat test, which keeps the computer whole. With both, the Grenadier map
  loads and plays (a computer Eaggra Grenadier attacked and killed the leader inside half a minute,
  before the fight could be steered). In the engine the Grenadier (range 15, 5-50 + 6)
  kills a Cavalier and two Initiates in 12.6 s, three Cavaliers in 10.4 s.
- Obblinox 2, after that rule: the lure plan kills 20 of the 26 Eaggra (10 before). Rushing the
  Grenadier first kills it, but the base's Squires and Knights then beat the army; not kept.
