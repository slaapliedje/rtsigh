# RTSigh plan

Goal: War Wind (1996) and War Wind II: Human Onslaught (1997) fully playable on the Vampire V4
from the player's own data files, on an engine of our own; then a new game of our own on the
same engine.

## Ground rules
- Clean-room. Formats come from the data files, community notes (retroGDX, MIT) and the games'
  own documentation (manual, the dependency chart PDF, the scenario editor's files). Behaviour
  comes from playing the originals under Wine and measuring. Since 2026-12-06 (the user's
  decision) the executables' code may be read to learn rules the data doesn't hold; nothing is
  copied from it, and the engine stays our own code.
- No game data, text or art in the repository. Test output (PNG dumps, screenshots) stays out
  of git.
- The engine keeps its own formats. War Wind files go through an importer. Our own game later
  uses the engine formats directly, so it doesn't have to fit War Wind's limits.
- One code base: a PC build (SDL2, for development, tests and side-by-side comparison) and the
  V4 build (68080, SAGA, Arne). Portable C, no endianness assumptions.
- Ask before every push; nothing private (LAN IP, home paths, email) in commits.

## Target: what the V4 gives us
- **Screen**: War Wind is 640x480 in 256 colours. SAGA has an 8-bit chunky 640x480 mode with a
  hardware palette, so sprites go to the screen as they are, with no colour conversion. Own
  frame buffers, display pointer `$DFF1EC`, triple buffering (the OpenLara V4 recipe).
- **Drawing**: a 2D game; the CPU blits tiles and sprites (the blitter is 100x slower than the
  CPU on SAGA, and Maggie isn't needed). Hot loops in 68080 asm by the core engineer's rules
  (dbra.l loops, short code, AMMX for 8-byte moves).
- **Sound**: WAV effects and speech through Arne (16 hardware voices) or AHI; MIDI music through
  a software synth or pre-rendered at install time (decide in milestone 7).
- **Input**: mouse and keyboard through Intuition (IDCMP_RAWKEY, never AddKBInt).
- **Memory**: the whole RES.001 sprite set is 11 MB (WW1) / 50 MB (WW2) unpacked; load on
  demand per race and tileset, keep an LRU cache.
- **CPU budget**: a 1996 Pentium 90 game. The 68080 has room to spare for logic; the risk is
  fill rate at 640x480 (about 300 KB per frame): measure in milestone 3.

## Milestones

**Where it stands (2026-12-08).** War Wind 1: every system is in (the boxes ticked below; the
notes under each say what was measured and what is assumed) and all 28 missions and the network
maps load and run, but nobody has played it through by hand: the test players win 6 of 28
missions in an hour. Open for it: MIDI on the V4, the
long path search, a few rules (Mondra Harth, two checks of Tha'Roon 7), and the 17
assumptions marked in docs/rules.md. War Wind II: maps and tables are in (see its item), rules
and interface are not. After that: bot testing of both games.

### 1. Formats (PC tools only)
- [x] RES archive reader, `reslist`.
- [x] D3GR raw frames (flags 0x8001) checked.
- [x] All D3GR variants of WW1 and WW2: none is compressed; flags give the kind (palette,
      cursor, font, tile/unit set). `d3grdump` writes PNG sheets. Agrees with retroGDX
      (which reads every frame as raw). Still to do: compare with in-game screenshots.
- [ ] Palettes: which palette each sprite uses (terrain sets, races, interface). World palette,
      menu palette and the first RES.004 picture/palette pairs found; the rest open.
      2026-12-12: War Wind 1's scenario list picture (RES.004 31) goes with RES.004 24, not the
      main menu's palette (it came out olive on the user's Windows screenshot); the menu's fonts
      are recoloured for it (ours). Race pictures 6-9 are right with the main menu's palette.
- [x] RES.000: strings and tables (unit names, costs, stats?). Map entry indices to meaning.
      Found: all text plus resource-reference lists; no stats.
- [x] `WARMAP` levels: tile grid, height/terrain types, start positions, placed units and
      buildings, triggers. Render a whole map to PNG. Terrain and objects drawn (`maprender`,
      all WW1 maps); block 3 (squares, plants) decoded and checked in-game; the game's class/subtype -> sprite table
      half built (15 unit types, buildings, roads measured on all four first missions); blocks 5-8 and plant-set choice open; unit facing is not in the map (the game picks it).
- [x] `.WSC` files (INI text): all sections, keys and values named (from the scenario editor's
      lists). They are multiplayer settings, not scripts.
- [ ] WW2: `WW.DAT`, `SCENARIO/`, `NETWORK/` maps, differences from WW1. Map header, settings
      terrain, squares (plants, creeks) and objects decoded; all 89 maps render (`map2render`),
      checked in-game on Badlands. Campaign order and briefings found (4 x 12 missions), object owner
      (+78). The state dump after the object list and `WW.DAT` (10 bytes) open.
- [ ] Campaign structure of both games: mission order per race, briefings, cutscene links.
      WW1 done for maps and briefings (7 missions + 3 scenarios per race); campaign mission setup
      (AI, resources, victory rule), cutscene links and WW2 open.
- Output: `docs/formats.md` complete, a `wwdump` tool that exports everything to look at.

### 2. Observation of the originals (behaviour reference): done enough (2026-12-05)
Closed with gaps that get filled when the engine needs them: armour, ranged combat, spells, AI
behaviour, the meaning of the help's speed bar, WW2 build and training times. WW1 keeps no unit
stats in its data files; they are plain data tables inside WW.EXE (hit points, damage, range,
prices, build times), read by tools/ww1tables.py and checked against the measurements.
- [ ] Run both games under Wine with screenshots and a mouse/keyboard script, so the same
      situation can be set up repeatedly. WW1 runs headless (`tools/wwshot.sh`, docs/observing.md);
      scripted play and WW2 still to do.
- [x] Record: unit speeds, attack ranges, rates, damage, hit points, build and research
      times, costs, resource gathering rates, sight radius, veterancy thresholds, spell costs.
      Use the manual, the dependency chart PDF and the scenario editor's unit lists first;
      measure only what they don't say.
- [x] Record AI behaviour per difficulty (what it builds, when it attacks), at the level a
      player can see. Read in the code (2026-12-15): in neither game does the setting change
      what the computer player does. War Wind's changes the chance to hit and the damage taken
      (by a percentage), War Wind II's the chance to hit only; both are in the engine.
- Output: `docs/rules.md`: the game rules in our own words, with numbers and how each was found.
      WW1 started: tech tree of all four races (dependency chart + help), combat, movement,
      economy, research, influence, stealth and spells from the in-game help, relative unit stats
      from the help's stat bars, all prices printed in the command hints. WW2 in
      `docs/rules-ww2.md`: combat, movement, economy, influence, upgrades and every unit's and
      structure's numbers, from its help. Still to do: WW1 bar scale and hire/train/research
      prices, build and research times in both, speed and rate levels as real units.

### 3. Engine core on the PC
- [ ] Engine formats: tilesets, sprite sheets with frames per direction/action, unit and
      building definitions (text files), maps, scenarios.
- [ ] Importer: War Wind data to engine formats (run once, at install time, on the V4 too).
- [x] Map view: tile renderer, scrolling, fog of war, minimap. Started: `build/rtsigh` draws a
      WW1 map with everything on it (identical to maprender's output, which was checked against
      the game) and scrolls; fixed 30 steps a second. Fog of war: sight circles of about the
      unit's sight value in squares (rough measurement), terrain always shown, other players' units
      hidden out of sight and remembered where last seen; drawn as a see-through dark layer at 35 % (ours) or
      the original's checkerboard (--fog classic). Minimap in a sidebar: black where never seen;
      left click moves the view, right click sends units. To do: forest hides units and cuts
      sight, the original's exact sight radius.
- [x] Units: started. Stats from WW.EXE; select (click, drag), move orders with A* over the
      24-px squares (water, buildings, walls block), one unit per end square, measured walking
      speeds (speed 7 = 49 px/s, 9 and over = 74 px/s, provisional). Facing and walk cycle as seen
      in the game (docs/formats.md). Units hold their square (and the next while stepping), wait
      0.5 s for a walking unit, then go round; forest -1 speed (not Eaggra), roads +1/+2 as the
      help says (which map road type is rock and which paved is a guess); water creatures swim.
      `make test` plays 10 minutes of random move and attack orders on two maps, checks no square
      is shared, and that the same orders replay to the same game. Every unit type is drawn from the sprite set the WW.EXE table names. Creatures
      with the unit layout animate; the Rubble Fiend and Slinck Weed lie low until woken. To do:
      the five creatures with other layouts.
- [x] Sprite renderer: sorting by depth, team colours, selection markers, animation player.
- [x] Fixed-step simulation (decoupled from frame rate; deterministic, for replays and later
      network play), integer maths only.
- [x] Measure the renderer on the V4 at 640x480 early: scrolling a full map with 100 units.

### 4. Units and the world
- [x] Unit state machine: idle, move, attack, gather, build, repair, die.
- [x] Pathfinding: tile A* with path smoothing and group movement; terrain costs; buildings
      blocking.
- [x] Combat: started. Right-click on another side's unit attacks: walk into reach (melee next to
      it, ranged units from their range), 70 % to hit (60 % against a moving target), damage
      1..max less armour (at least 1), the table's delay after each swing; a unit that is hit with
      no orders hits back; a target no path gets closer to is given up. Attack and fall frames
      and timing as seen in the game; bodies stay 60 s (not measured); health bar under selected
      units. Deterministic random numbers. Ranged attacks fire a bolt that flies to the target and
      leaves sparks, in the shooter's race colour, as seen in the game; any hit wakes a creature lying low.
      To do: who fires the purple sparks (creatures and heroes use them for now), the help's other hit modifiers, how far creatures look for prey (now: next to them, as the weed did), spells, the stance settings.
- [x] Resources and economy as War Wind does it (gathering, storage, upkeep). Done: workers
      mine crystals and forest (Work land, or right click), carry two loads to the nearest
      Courthouse and go back, moving on to the next source when one is used up; Return
      resources; loads shown as sacks. Assumed until measured: mining time, load worth, loads per
      source, crystals blocking movement. Inns draw recruits, who are hired (or sent away)
      from their own bar, refused with the game's message when homes are full. Training (the
      tech tree as a table: the training row, price, walking in and out as a new unit) and
      research (gating training). Who may build what (builder, buildings, units, research),
      refused with the game's own messages. To do: research
      unlocking spells and vehicles, storage,
      bio-slag, treasure, theft, heroes and the leader's inn bias.
- [x] Buildings: construction, production queues, research, the dependency tree.
- [x] Buildings under attack: done for units and bolts (hit points from WW.EXE, influence moves;
      right-click or Attack on another's building; computer waves go on to the town once no units
      are left near them). A fallen building stays as a ruin of nobody's; workers repair (Repair,
      or right-click a ruin) 2 points a step at the race's price, and a repaired ruin becomes
      theirs; damaged look at half; selected buildings show their picture, name and health. Construction rises 2 points
      a step as in the code (a step: the swing, assumed 10 steps, plus the table's delay). To do:
      why the Temple builds slower than that, walls and bridges (walls and roads can be laid: lines of up to 10, prices from WW.EXE, shapes by neighbours; offensive walls are walked through and hurt others, walls can be attacked and Crumbled; to do: paved roads on advanced workers' rows, mines, bridges),
      units inside when it falls, measured hit chance against buildings, the computer repairing.
- [x] Veterancy and unit skills, spells/special abilities per race.
      Spells begun: the learn and cast tables come from WW.EXE; mages have mana (half at the
      start, 1 back every 28 steps), learn what their clan has researched (Learn spell row,
      150 and 20 s as measured), and cast from the Cast spell row with a click on the target,
      walking into range first. Working: Clairvoyance, Seer, Mental Blast, Fiery Bolt, Healing.
      Crumbling works too. To do: the other
      14 spells (durations are in the table), the computer players casting, the cast and learn
      animations and sounds, the learn price and time from the code.

### 5. Interface
- [x] War Wind's interface layout from its own art: panels, buttons, portraits, cursors, menus,
      briefing screens. Done: the in-mission sidebar and bottom bar (RES.001 193-230, not
      RES.004, which holds menus and campaign maps), pixel-exact against the original for two
      races: leader portrait and flag, resource counter, the selected unit's name, portrait,
      health and mana bars and bio-upgrade figure. To do: the minimap's look (the original draws
      units as small icons), the leader's name, inventory and upgrade states, the two sidebar
      buttons, cursors, what the command bar offers each unit type (seen: leader and Rogue).
      Done too: the race fonts, the hint line (pixel-exact) and the command bar: right click on
      an own selected unit or the command's letter; Move, Attack and Stop work. Workers' and
      mages' bars as seen in the original; the Build row; placing a building (outline green or
      red, only on explored open ground) and the worker putting it up, with the construction
      frames seen in the original. Starting resources come from the map's scenario (.WSC).
- [x] Visual improvements as options, the original look always available: the smooth fog
      (`--fog classic` gives the original's), a larger play screen (`--size`, Screen Width and
      Height), vsync and the whole display (docs/rules.md). Still to come: a place for them in
      the options panels.
- [x] Tactical pause for single-player games (the user's wish, 2026-12): pause the game and
      still select units, open their bars and give orders, which start when play resumes.
      Off in network games. The original has no such pause.
- [ ] Ideas from players on the Steam forum (2026-12), not decided; each one optional, with
      the original's way always there:
      - a new skirmish / multiplayer set-up screen (the original's is old and awkward);
      - quality-of-life changes in play;
      - defensive towers, and easier road and wall building;
      - new graphics (the user is not sure about this; PixelLab would be the tool, see 10).
- [x] Selection (click, drag box, groups), orders (right-click context, hotkeys).
- [x] Load/save (engine format), options.

### 6. Scenarios, AI and campaigns
- [x] Scenario loader: start conditions, triggers, victory/defeat, messages. Done: winning and
      losing by the scenario's Victory rule (Destroy leaders, Destroy all units) and alliances,
      then the end screen (Victory or Defeat over the race's picture, with the game's six
      counts; pixel-exact against the original's Tha'Roon victory). To do: hunt items, exiting
      the map, the Rabbit time limit, what comes after the end screen in network games (the
      original: "Return To Main Menu?").
- [x] Campaigns: `--campaign RACE[:MISSION]` plays mission to mission: the objective shown
      at the start, a win goes on to the next mission, a loss replays it. Objectives, starting
      resources and the key-unit rules are the game's own tables and rules in WW.EXE (found by
      reading its code, 2026-12-06); all 28 missions can be won now. Menus done (the game menu on Escape and the game options too; the original's main and race menus, our own custom scenario list on
      its list picture). Saving done (F5 / F9, --load, the Hall's Load and Save; our own format,
      not the original's .SAV). Hall of Heroes done (units kept between missions, chosen
      ones on the hero places). Vehicles done: map
      vehicles are units with the table's stats, carry four, Unload, start loaded (Eaggra 2); building
      them and Mondra Harth's own rules are still to do; the Ferry done (2026-12-15). Items done: picked up, carried in the two slots, dropped, left where a unit
      falls, counted by the gather goals (picking up is assumed; the rest from WW.EXE).
      Done: the briefing screen before each campaign mission (pixel-exact but for the game's own
      cursor; --clan sets the clan's name). To do: the campaign map, the Hall
      of Heroes, heroes by mission (table found); research and influence done (spells, vehicles and
      bio-upgrades they unlock still to come), Tha'Roon 7's two extra checks.
- [ ] Computer player: build orders, scouting, attack waves, defence, per difficulty level.
      First version in (engine/ai.c, our own design, as the original's isn't known): players the
      scenario marks Computer or Either; it mines, builds its town in a fixed order by the human's
      rules (sending another worker when a builder is called away or can't get there), hires,
      trains (Production: warriors, scouts, mages or a mix), researches, defends its buildings,
      and with an Active or Aggressive stance sends waves of 6 or 4 fighters at the nearest
      enemy at most once a minute. `--no-ai` turns it off. To do: scouting, walls, spells,
      vehicles, retreating, the campaign missions' own setups. Difficulty levels: done as the
      games have them (hit chance and damage, not behaviour).
- [ ] WW1 campaigns (all four races) playable start to finish.
- [ ] WW2 differences (new races, units, rules), WW2 campaigns playable.
      Begun (2026-12-08): the engine opens a War Wind II folder when a map is named
      (`rtsigh DIR NETWORK/BADLANDS.LVL`, `SCENARIO/LEVELS/LEVELS.DAT:12`) and shows it: terrain,
      plants, ground pieces, buildings with their roofs, units and vehicles, the minimap. All 89
      maps load and run under the memory checker. No rules yet: every unit has placeholder
      numbers, no computer players, the side panel is empty (War Wind 1's art is not there).
      The tables are found (2026-12-08; docs/formats.md, engine/ww2exe.c): 104 unit types and
      45 building types with hit points, speed, damage, range, sight, armour, mana, prices,
      skills and footprints; the simulation takes its numbers from them. An object's number in
      a map comes after its record (the squares name it): buildings block their own footprint.
      The ground is the game's own (2026-12-08, from its code at 0x47c6e0 and four tables):
      water, land and what nothing passes, per square; boats swim, hovercraft and flyers cross
      both, the rest keep to land. Units walk with War Wind's frame layout (their sets have
      the same 44 frames).
      An attack is the game's own (from its code at 0x4518d0): 65 % plus aim, 15 more at
      range 1, less 10 for a moving target or a humanoid, 10 more for a vehicle, 30 for a
      building; a roll per shot, each less the armour; Destruction multiplies against buildings.
      War Wind's type-number rules no longer touch its maps (vehicles are what its table says;
      no ranks, races, drones, inns or building roles yet), its wild creatures fight, drivers,
      passengers and riders start aboard as the map says, flyers stand anywhere.
      `make sweep2 WW2=...` runs every one of its 89 maps with all fighters at the nearest
      enemy and the rule checks each step (89 pass).
      Not done in it: units of 2 x 2 squares (they hold one), flyers on a level of their own,
      blast, flame, freeze and shotgun attacks (all hit one target), reaction time, the
      difficulty's hit chance, songs, hunger and fuel, stealth.
      Bridges are walkable and defensive walls solid; the building table says what each
      building is made into and which units it trains (read, not used yet).
      The economy's first part is the game's own (2026-12-08, from its code; docs/formats.md,
      "War Wind II's economy"): any being that carries cuts trees (one load a tree, worth by
      the kind of tree, 10 s, the tree left a stump), brings the loads to its side's nearest
      store and is refused when the stores are full (20 000 a town centre, 30 000 the greater
      one, 10 000 a Silo or Warehouse); a unit with Persuasion hires townspeople, who become
      their race's worker; a training turns a unit into the type made from it, where the
      player has the buildings and research the unit table asks for. A map's starting
      resources are taken from its header. The sweep does all three on every map and checks
      the limits. Assumed there: the hirer stands next to the townsperson, training happens
      in the nearest building that lists it. The engine has no orders for any of it on screen.
      Not done: supplies and butanium (stocks, limits, what makes them, what units use),
      the Workbot, research (so the types that need it cannot be trained), stealing, items.
      Building, second part (same notes, "Building" and "The greater buildings"): a unit
      with the building skill puts up its side's buildings where the footprint and a row
      above and below are free, the Butanium Synth and Refinery on butanium only; what each
      needs (skill level, the player's other buildings) is the game's own list; it pays at
      the start and the building rises as the code has it (half its time with nothing, then
      2 points a step). A standing building is made into the greater one for 5000 at once.
      The sweep builds one a side every ten seconds and makes greater what it may (89 maps
      pass; it found a worker walled in by a building that rose as it stepped out of the one
      next door, which War Wind's code had too). Not there: skills are still a type's, not a
      unit's, so without extended training nobody but the Descendants has building 2 (Silo,
      Butanium Synth, the dishes); the supplies some buildings ask for; repair; the builder
      stays out of the finished building; the second colours of a same-side enemy.
      Leaders are the eleven types the game's code names (12-13, 31-32, 49-51, 66-69): a
      side that starts with one is out when it dies.
      Supplies and butanium, read from the game's code: butanium is settled every 75 s
      (7 a Synth or Refinery and a Workbot at work, less 1 a vehicle), supplies every 45 s
      where the game is played with Use Food, and with it off (the game's default) they
      are a count: 5 a farm, 1 a unit that eats, nobody hired at the limit. Out of either,
      the units that use it hit 30 % less and walk slower, and influence falls. The
      map header's four player arrays are butanium, resources, influence and supplies.
      The sweep sends Workbots to butanium and checks that no stock goes below nothing or
      grows past what the stores hold, with Use Food off and on. Not there: items that
      bring supplies or butanium, the unit states that change what a unit uses.
      Research and extended training are in (formats.md): a building researches one of
      21 things for 5000 resources and 5000 influence in 100 steps, which opens the unit
      types that wait for it; a unit pays 500 at its town centre and each skill it has
      goes up one, to the game's limits, so every side's builders reach the higher
      buildings. The sweep researches and trains on all 89 maps. Not there: spell
      levels, the magic skills, cybernetics and the other researches that change units
      rather than open them, the map's list of forbidden types.
      The play screen is the game's own (engine/ui2.c, formats.md "War Wind II's play
      screen"): the side's frame, the top bar's resources, butanium and supplies, the
      leader with name, picture, health and influence, the minimap in its box, and the
      selected unit's or building's plate with its numbers. 640 x 480 only so far.
      Not there: a unit's state pictures, the songs, the help button.
      Stances (formats.md "Stances", rules-ww2.md): each unit has the map's, the four
      panel buttons set it, and it decides who an idle unit attacks, whether it
      follows, and what it does when hurt. `SWEEP_STANCES=N build/sweep2` gives
      everybody stance N for a minute on every map and checks nobody does what the
      stance forbids; `make bot-ww2-stances` clicks the buttons.
      Orders on screen (formats.md "War Wind II's orders on screen"): the game's command
      bar beside a unit (Move, Attack, Stop, Build, Harvest, Persuade, Group move, by
      pointer or key), the builder's list of its side's buildings in the panel, and a
      building's researches, trainings, extended training and greater building, crossed
      out when the player cannot pay. `make bot-ww2` plays them through the screen on
      Anchor Lake (tools/bot/ww2orders.py). Stances, the side's machines and the things laid
      on the ground came later (below). Not there: the grants, spells.
      Computer players (engine/ai2.c) as WARWIND2.EXE runs them: the routine each
      player gets from the mission's set-up, the build plan with the map's plan numbers,
      hiring, training, building, greater buildings, extended training, gathering, the
      outings from the leader and the creatures, with the game's slips (the option "Fix
      Computer" puts them right). `SWEEP_GAMEAI=1 build/sweep2` checks it. A smarter
      player of our own (spells, mines, fliers) may come later as another option.
      `make sweep2-ai` plays every map with the computer on every side. A game ends
      for the player with the game's "Victory" or "Defeat" on the bottom line (when it
      has no units left or no enemy has; the game's own conditions are not read).
      Not there: machines and vehicles, crossing water, spells, repair, teams (every
      player is everyone's enemy), the header's production, a unit's stance.
      Campaigns (formats.md "What a mission asks for", rules-ww2.md "Campaign missions"):
      a map named `SCENARIO/LEVELS/LEVELS.DAT:N` (N 0-47) is played as its mission.
      The game's goal records, the lose rule (the leader), the rescue of player 10's,
      the leader at the start marker and which players are whole computer players are
      read from WARWIND2.EXE; the objective's first line shows at the start, and a
      click after "Victory" brings the next map. 47 of the 48 have a goal the engine
      checks; the other (a leader to pacify) can only be lost.
      `SWEEP_GOALS=1 build/sweep2` loads every mission with its goals and checks none
      is won by itself in five minutes (two, maps 3 and 20, are lost in that time with
      nobody at the controls, now that units fight by their stances); `make bot-ww2-mission` plays mission 1
      through the screen to "Victory" and on into mission 2.
      Things to carry (formats.md "Things to carry", rules-ww2.md): the 29 kinds lie on
      the maps, a unit of the person's takes one by walking onto it, holds up to its
      type's number, shows them in its panel, puts them down with Drop and hands
      resources, canisters, tanks and supplies in with Store; goals count them.
      `SWEEP_ITEMS=1 build/sweep2` has a unit take and drop one on every map that
      allows it; `make bot-ww2-items` does it through the screen.
      Using them (formats.md "Using what is carried"): armour, rations and tools count
      while held; a click on a held thing in the panel uses a Medical Kit or a Rage
      Potion, or waits for a click on the map for a Teleport Device, a bomb or the
      Poison Potion (thrown by a unit with the bomb skill, going off in the hands of
      one without). `SWEEP_USE=1 build/sweep2` uses every kind on every map that has
      a being of player 1's; `make bot-ww2-use` does it through the screen.
      Not there: enchanted things, the fog device, teleporting into a vehicle, the
      computer using things.
      Mines and alarms (formats.md "Mines and alarms"): the maps' own Trip Mines and
      Security Alarms are live; a builder lays Trip Mines, Remote Mines, alarms and
      Chemical Bombs from its list; a Trip Mine goes off under another owner's unit,
      a Remote Mine at its owner's click, an alarm rings at units within 8 squares.
      `SWEEP_SETS=1 build/sweep2` and `make bot-ww2-sets` check it.
      Not there: the Detection skill (other owners' mines are never shown), the
      computer laying things.
      Roads, walls and bridges (formats.md "Roads, walls and bridges"): the maps' own
      barricades, fences, roads, bridges and control bridges are live; a builder lays
      each from its list, roads and walls in lines; fences bite, barricades block and
      both can be destroyed; roads, bush and trees change speed by the kind of mover;
      a click works one's own control bridge; land units stay off water (nothing kept
      them off it before). `SWEEP_WALLS=1 build/sweep2` and `make bot-ww2-walls`
      check it. Not there: attacking a bridge, the game's Friendly Fire option (its
      default, off, is what mines follow), the computer laying or working bridges.
      The machines a builder makes (formats.md "The machines a builder makes"): a
      side's vehicles, drones, cannons and towers are in its builders' lists; the
      builder walks to the place, pays the order's own price and works the machine up
      from 1 hit point; beings are its maker's, vehicles nobody's until boarded; a
      Techie turns into a Bio-Droid; the two types with speed 0 stay put.
      `SWEEP_MAKES=1 build/sweep2` and `make bot-ww2-makes` check it. Not there: the
      computer making machines, repair, the Surv. Satellite (no plate in the game).
      The game's cases for single maps (formats.md "What the code does for single
      maps"; there are no mission scripts): the order of the maps with its seven
      questions, units that have to live, what units have to say (Talk to), map 23's
      two parts. `SWEEP_GOALS=1 build/sweep2` also checks the order (every map leads
      to a later one of its campaign or ends it; all but map 12 are reached), what is
      said, the ones that have to live and map 23's turn; `make bot-ww2-story` talks
      to a unit and answers a question through the screen.
      What a map lets a side make (formats.md, rules-ww2.md "What a map allows"): the
      four arrays at a map's end, read as the game's code does: forbidden unit types
      are trained by nobody, forbidden buildings, greater forms and researches are
      not offered to the person. Every sweep2 run checks the arrays' places against
      the types and every answer against the same map with nothing forbidden;
      `make bot-ww2-allow` opens a Farmer's build list on maps 1 and 4.
      From map to map (formats.md "From map to map: leaders and kept units",
      rules-ww2.md "From map to map"): each of the side's leaders keeps its trainings
      and things, where a map names no leader one of the side's is picked, up to eight
      units are kept and as many as the next map takes (a byte of the map) come in on
      its hero places. The choosing screen is ours.
      `SWEEP_CARRY=1 build/sweep2` walks all four campaigns map to map and checks the
      leaders' and units' trainings, things and places; `make bot-ww2-carry` keeps,
      chooses and picks a leader through the screen over maps 1 to 4.
      The words before a map: War Wind II has no briefing screen, it holds the new map
      still under a box with the mission's text and "Start Game?" (0x46da40). Done as the
      game does it: the text broken as the game breaks it (0x44c780), the box built of the
      game's 16-pixel pieces (0x419b50; now also round a unit's words, the question after
      a won map and our choosing screen), Yes, No and the keys y and n.
      `make bot-ww2-brief` checks all 48 maps and answers through the screen.
      Spells and inventions (formats.md, rules-ww2.md "Spells and inventions"): the
      game's spell table, who has which spell, the spell levels with their research
      and extended training, mana by the second, Cast in the row and the list in the
      panel; all 30 spells do what the game's routines do, and casters selected
      together share the price of one. Map 9's goal (pacify the Prime Minister) is checked with it,
      and a lost vehicle's riders get out on land as in the game.
      `SWEEP_SPELLS=1` and `SWEEP_SPELLS2=1 build/sweep2`, `make bot-ww2-spells` and
      `make bot-ww2-spells2` check it. Not there: the tree's picture for Earth Form,
      trees grown back by Regrowth, enchanted things' doubled effect, the computer
      casting.
      Single maps (formats.md, "Instructions" and "The trader"): the trader's
      Purchase list on maps 10, 14, 19 and 26 (with map 10's way on to 12 and map
      26's keys), the convoys' routes on maps 24 and 28 with their ways to lose,
      and the scatter on map 18. `SWEEP_ORDERS=1` and `=2 build/sweep2` and
      `make bot-ww2-trader` check it. Map 33's case cannot come up with the
      shipped map and is not there.
      Four more of the bar's commands (formats.md, "Repair, Take resources, Buy
      influence and Hire in the bar"): Repair for buildings and machines, Take
      resources in a store, the leader's Buy influence, and Hire for a selected
      unit that is nobody's; every hire adds 500 influence; units go into their
      own buildings. `SWEEP_CMDS=1 build/sweep2` and `make bot-ww2-cmds` check
      it. Not there: the computer using these four.
      Fly, Land and Unload (formats.md, "Fly, Land and Unload; the pictures of
      vehicles and fliers"): the map's fliers start in the air where it says so;
      one that only flies takes off before it goes or attacks, one that also
      walks lands before it strikes; only shooting attacks reach a flier; Unload
      puts the riders out in front and on clockwise and leaves the vehicle
      nobody's. Vehicles show the game's own frames. `SWEEP_FLY=1 build/sweep2`
      and `make bot-ww2-fly` check it. Not there: two levels of squares (a flier
      holds its square), drawing fliers above everything, the computer using
      the three.
      Tame, Pacify and Mount as the game's code has them: creatures leave
      alone who has Animal handling; Pacify makes a creature evasive; Tame is
      an attack that wins the animal with 60 in 100 a blow; a Cavalier and a
      Bonca become the mounted Cavalier and Unload parts them again; Boncas
      and the Ionic Brakus leave Supplies and Resources. `SWEEP_ANIMALS=1
      build/sweep2` and `make bot-ww2-animals` check it. Not there: how a
      Rook is made (not found in the code), the computer using the three.
      Burrow: the Burrower goes under, travels under anything to the square
      (or the nearest one back towards itself it can stand on) and comes up,
      untouchable and without orders meanwhile. `SWEEP_BURROW=1 build/sweep2`
      and `make bot-ww2-burrow` check it. Berserk (the Raging Spirit: 250
      steps unhurt and stronger, then dead), Explore (wanders off the way
      clicked until its next order) and Waypoint (the bar's way into War
      Wind 1's way points, with this game's limits): `SWEEP_LAST=1
      build/sweep2`, `make bot-ww2-last`. With Unmorph (with Earth Form,
      above) all 28 of the bar's commands are in.
      War Wind II's own main menu (the four campaigns, the tutorial, load,
      quit), each campaign's screen (its opening briefing, Start) and its end screen (the side's Victory or Defeat picture and the
      six counts), its films (the opening, after each map won or lost, a campaign's films won;
      our own Smacker decoder, `make smktest`): `make bot-ww2-menu`.
      The screen between maps (the Hall of Heroes, the next map's places, the leader): `make bot-ww2-carry`.
      Custom games from the main menu's multi-player button: our own list and set-up on the campaign panel
      (any slot, You / Computer / Closed; the race lists not in): `make bot-ww2-skirmish`.
      Not there: saving on the screen between maps, the menu's
      editor button, network play (the campaign screen's options and sound open the in-play panels, not its own), the end screen's music and reason
      for a loss, the tutorials' words, the spoken lines for what units say.
- [x] Skirmish on the `NETWORK/` maps against the computer.
- [x] Orders as commands, record and replay (2026-12-11; docs/network.md): every change a
      player makes is an order (engine/order.h) applied at a step; `--record` and `--replay`;
      `make bot-replay` replays monkeys' games of both War Winds as the same game.
- [x] Network play on the PC (2026-12-11; docs/network.md): `--host` and `--join`, the set-up
      screen as the lobby, lockstep over TCP (the host gives each order its step), sums every
      ten seconds that stop a game that has drifted apart; several persons on a map (Sim.humans);
      nothing stands the game still for one player. `make nettest`, `make bot-net`.
- [x] Hosting and joining from the menus: network play's screen from each list of custom games,
      the name and address typed and kept.
- [x] A side whose machine left is the computer's from the same step on every machine (a
      handover order from the host); `make nettest` checks it with a third machine.
- [x] Network play on the V4 (bsdsocket.library, platform/net_amiga.c): a game between the PC and
      the V4 stays the same game (`make v4-net`); fixed on the way: the files check on byte order,
      a 68k square root miscompiled by bebbo gcc (and a build guard), orders dropped when memory ran out.
- [x] Network play on Windows (Winsock, platform/net_win.c; `make win`, `make win-net` under Wine both ways); and on Windows 10 itself, a VM joining the PC.
- [ ] Network play, still to do: a Windows machine hosting; records and saved games that load on both
      byte orders; War Wind II's group casting reads each machine's own selection.
- [ ] Bot testing to the real goals. `make campaign2-check` plays every War Wind II campaign map
      with tests/plan2.h on the person's side (the game's computer player runs its economy;
      QUICK=1 for building at once): 4 of 48 won (1, 6, 13, 43; 37 with quick building), 15
      lost, 29 open after 40 minutes. It found that no War Wind II building goal could ever be met
      (the goal counted War Wind 1's buildings only; maps 2, 14, 25, 37 and the two that want a
      building at the marker). `make play2-check` keeps the four wins. War Wind 1's
      `make campaign-check`: 7 won (4.5 now: a leader on its own heads for the mark at once).
      Its tactics now (2026-12-11): fighters guard every unit, the leader and convoy hit back but
      never chase and fall back when hurt, units to bring travel as a convoy behind one lead, the
      army attacks only when it is as many as the enemies there, sites left without a builder are
      finished. That found War Wind II's corner steps (an engine fault: our walk wanted War Wind's
      both-sides rule, which shut map 11's start). Now 3 won (1, 6, 13; 43 is open, 6 enemies left; 37 with quick
      building), 15 lost, 30 open: what is left is mostly strength (armies of 20-90 enemies), not
      wandering. Open: map 48's end place lies in rock by the game's own tables; the maps only
      other ways of winning reach (6, 12, 22, 32, 42, 44).

### 7. Sound, music, video
- [x] Sound effects and speech (WAV): positional volume/pan, voice priorities, on Arne.
- [ ] Music: decide between a small MIDI synth on the 68080 and rendering the MIDI files to
      samples at install time.
- [ ] Cutscenes: WW1 Cinepak AVI (320x240, 15 fps; the V4 has decoders), WW2 Smacker. Both play on
      the PC (engine/movie.c, engine/smacker.c, our own); not yet tried on the V4.

### 8. The V4 build
- [x] The simulation builds for 68k AmigaOS and plays the same game as the PC build: `make
      v4-check` (tests/v4bench.c, tools/v4/) plays five games on both, the 68k one in Amiberry,
      and compares a sum of the game's state every ten game seconds. Found and fixed with it: the
      map's things were sorted with qsort, which orders equal ones differently on the Amiga's C
      library, so units were numbered differently there.
- [x] The same check on the real V4SA (`make v4-hw`, 2026-12-08, core 12846): the games are the
      same as the PC's. Times at first: an opening with 69 units 0.8 s for ten game seconds (8 %
      of the machine), but ten minutes into an eight-player game with the computer playing
      every side (117 units) 3 to 9 s for ten game seconds.
- [x] A cheaper path finder with the same paths (every sum unchanged): a search asks once
      whether a square can be stood on, marks the biting plants once instead of looking round
      every neighbour, and does no divisions. On the V4 the ten-minute game went from 162 s to
      101 s, Eaggra 1's first minute from 23 s to 13 s.
- [x] Cheaper again, still with every game unchanged: a search stops at the nearest square it
      could ever reach (searches for a taken or walled-in goal ran to their limit of 20000
      squares: 146 of them were 99 % of the path finder's work), the stealth search wipes only
      what it wrote, and searches for a side's buildings walk a list of buildings. On the V4
      the ten-minute eight-player game now costs 29 s (5 % of the machine; 162 s at first),
      Eaggra 1's first minute 2.6 s (23 s), a quiet opening 0.3 s for ten game seconds.
- [x] The spike at the end of that game was one step: six units sent at once to a place
      inside a pen, each search walking 20000 squares. A search still going after 1500
      squares now asks again how near its goal it can get and leaves out squares nothing can
      walk onto (found backwards from them, by the search's own rules), and it asks about a
      square once a search. Every game unchanged (six games' sums, the campaign check line
      for line); that step costs 2.5 times less (on the PC 2.2 ms for 5.6). On the V4 the
      ten game seconds holding it cost 1.1 s (1.9 before) and the whole game 25 s (29).
- [x] The stealth search paints each unit's disc row by row from a table of how far a row
      reaches (it tested every square of the disc's box with two multiplications): it was a
      quarter of a battle frame's work on the PC. Every game unchanged again. On the V4 the
      step of a battle frame costs 3.6 ms (6.8), of a standing one 3.1 (4.5).
- [x] Orders to the far shore: a group sent across water walked all the land it stands on,
      a unit (Shama'Li 2 with made-up orders: one step of 5.7 ms on the PC, 1.3 s for ten
      game seconds on the V4). The long search's second look now knows the pieces of land
      (squares joined side to side, made again when the blocked squares are not what they
      were) and leaves out squares on a piece the unit is not on. Every game unchanged; that
      step 2.1 ms on the PC. Not timed on the V4 yet.
- [x] The search's heap keeps each entry's own key (2026-12-08; changes play, every game's
      sums changed once). Keys used to change in place under entries already waiting, so
      squares came out of order and one the search had finished with could be reached
      shorter later. The paths are now the shortest ones, and stopping early is exact:
      eight games came out the same with no early stop at all, with the second look after
      1, 200 or 1500 squares, and with that look taken at once for a goal on another piece
      of land (which is in again). The second look comes after 200 squares.
- [x] A group shares one search (2026-12-08; changes play). The first unit searches as
      before; the way of a long search (300 squares or more) is kept for the game step, and
      the search of the next unit of that side with a goal within 6 squares ends at the
      first kept square it comes to and goes on by the kept way, with a short search of its
      own near its own goal. Its own squares are kept too. For move orders, chases and
      detours of units that walk on plain land. A detour waits a step more once the step
      has searched 3000 squares, unless there is a kept way for it. Worst steps on the PC,
      before and now: the ten-minute game 2.3 ms and 0.6; LEVEL60 (400 s) 5.1 and 1.3;
      LEVEL82 (300 s) 3.0 and 0.5; Shama'Li 2 with made-up orders 2.2 and 0.7; Obblinox 7
      (300 s) 3.1 and 0.8. Six units sent after one enemy searched 66000 squares in a step
      and now 12000, 11300 of them the first unit's. On the V4SA (same sums as the PC): the
      ten-minute game 24.5 s (25), its worst ten game seconds 0.9 s (1.1); Shama'Li 2's six
      ten-second spans 499 570 447 369 350 368 ms (1306 1097 1261 499 401 418).
      Tried first and taken out: one search from the goal outwards that every unit reads its
      way off. Every way was the shortest, but into a walled base it looked over more than
      twice the squares, before the first unit had a way at all.
      Tests, sweep, bot walk and four long games under the memory checker clean; the 68k
      build plays the same games as the PC's. The campaign check is 6 won, 4 lost, 18 open
      as before, with five missions changing sides; over 32 seeds Tha'Roon 1, Eaggra 1 and
      Shama'Li 2 are won as often as before (25, 23 and 20 of 32; 24, 23 and 14). Tha'Roon
      2's plan only worked when our computer player happened to put the Courthouse in the
      valley (21 of 32 before, 7 with the shortest paths): the plan now places it by hand
      and wins 31 of 32.
- [ ] Left: one long search is still one step. A group setting out across the map costs
      one search of 7000 to 11000 squares, 70 to 110 ms on the V4, once. Splitting a single
      search over several steps needs the search's state saved with the game (a game
      loaded in the middle would otherwise play differently from one played through), or a
      cheaper search for long ways (a coarse map first).
- [x] The whole engine as a 68k program (`make build/v4/rtsigh`, platform/amiga.c): in its bot
      mode it shows the same as the PC build. `make v4-tour` plays a recorded tour (menus, a
      scenario, the game menu, help, a command bar, scrolling, quick save and load) on both,
      the 68k one in the emulator: all 39 reports and all 10 pictures are the same.
- [x] platform/amiga.c on the real V4SA (2026-12-08): the engine on a 640x480 8-bit screen of
      its own (an RTG mode from the display database), the films, the menus, a scenario and
      the game menu, driven through its hook files in RAM: (click, key, picture, quit) and
      ended cleanly; in bot mode the tour's 39 reports and 10 pictures are the PC's. Mouse and
      keys in a person's hands: not tried yet.
- [x] A frame of play on the V4, measured headless (step and drawing, 2207 frames standing in
      a busy scene, 711 scrolling): 73 ms at first; 38 with the ground kept and sprites drawn
      by their runs; 35 with tables in place of divisions (20 cycles each on the 68080) and a
      fog edge without a branch a pixel; 17 standing and 21 scrolling with the finished map
      picture kept from frame to frame and only changed squares drawn again (engine/scene.c);
      15 and 19 with the minimap's map kept between sight updates and a cheaper depth order;
      12 standing with the side panel kept while nothing on it changes (1.2 ms of a frame
      for 2.5; the drawing calls can sum what they are asked to draw without drawing it) and
      the cheaper stealth search.
      Every stage gives the same pixels as the first (pictures compared with the build before
      the work). Of the 15 ms: the game's step 4.5, the changed squares 2.6, the side panel
      2.5, the depth order and the fog's lights 2.2, the list of pictures 2.0, the minimap 0.6.
- [x] A battle on the V4 (the last Obblinox mission, the army marched into the Tha'Roon:
      some 25 units fighting in view for 500 frames, by `set time` in the bot's commands):
      24 ms a frame, 53 drawn whole. The game's step 6.8, the changed squares 9.3, the side
      panel 4.4 (a unit selected), the rest 3.7. With the kept side panel and the cheaper
      stealth search 18 ms: the step 3.6, the changed squares 9.2, the panel 1.3, the rest
      3.8. With the copy to the screen some 23 ms a picture, about 43 a second.
- [x] On the V4's screen (2026-12-08): the picture goes into the screen's own memory
      (cybergraphics.library's LockBitMap; WriteChunkyPixels where that cannot be), and the
      system's ReadPixel gave back every one of the 307,200 pixels, at the start and after
      scrolling. The copy is not the gain hoped for: some 5 ms a picture against 6 (10 in an
      earlier run), so the screen's memory is slow to write, however it is done. Without
      vsync the engine showed 39 pictures a second either way, which is its own limit (a
      picture a pass of the loop, the loop sleeping to the game's step); with vsync 26 to 28,
      every second refresh.
- [x] Sound through ahi.device from a process of its own (22050 Hz mono, two linked
      requests): on the V4 at volume 0, 2857 buffers of 512 samples in 66.4 s, which is
      22,017 samples a second, on AHI unit 0. Not heard by anyone yet.
- [ ] Left on the machine: a person at its mouse and keyboard, and listening; MIDI; the clock
      now read from the E clock (the system's time moved in 20 ms steps during one run), run
      in the emulator only; SAGA's own display pointer (`$DFF1EC`, own buffers) if a picture
      every refresh is wanted.
- [ ] 68080 blitters where they still pay (team colours, AMMX); ENV:/tooltype options.
- [x] Test rig: off-screen runs over rsh with scripted input, reports and pictures compared
      against the PC build (`make v4-hw`, the tour). One program on the V4 at a time
      (RAM:v4-busy).
- [ ] Performance: 30 fps minimum with a full army on screen: held in a battle of 25 units
      (23 ms a picture with the copy to the screen); a larger one is not timed. Memory under
      the V4's 512 MB with room to spare.
- [ ] Installer: copies War Wind data from the player's CD/GOG folder and runs the importer.

### 8b. Map editor and campaigns of one's own (2026-12-12, the user's decisions; docs/editor.md)
- Editor: a screen inside RTSigh (so on the V4, PC and Windows), saving the games' own .LVL
  files, so a map also loads in the original War Wind or War Wind II. Maps of one's own are kept
  outside the game folders and named by full path. A format of our own comes later, for what the
  old files cannot hold.
- Campaigns: a plain text file (like the .WSC files): the maps in order, each with its briefing,
  goals from a fixed list and simple triggers (show text, give units, reveal, win, lose). No
  script language.
- [x] The map as bytes to edit (src/level.c): cells, squares, objects added as copies of a
      template and taken away; every map of both games (235) saved unchanged is the same file,
      and 686 objects added and taken away leave each file as it was (`make test`, leveltest).
- [x] The editor screen (engine/editor.c): a list of one's own and the game's maps; the map
      with a panel; Terrain and Ground tools with a brush, picking, saving a copy among one's
      own. War Wind II's editor button, E on War Wind's menu.
- [ ] Terrain edges: the transitions along a painted patch (War Wind's 64-tile sets), and War
      Wind II's water and blocked ground under painted tiles.
- [x] Placing and taking away units, buildings, vehicles and things (the Objects and Take away
      tools, kinds gathered from every map of the game, owners); the players' page (War Wind:
      its scenario file written beside the map; War Wind II: the map's header). `make
      bot-editor`; the 39 scenario files written again are the same (`make test`).
- [x] Trying the map from the editor (T: saved, played, back to the editor after); one's own
      maps on the custom games list, marked *; their full path in saved games (save version 37).
      `make bot-editor`.
- [ ] One's own maps in network play: the host sends the map to the others (the network's
      set-up names a map in 64 bytes, and the others do not have the file).
- [ ] The campaign file and playing it.
- [ ] A map saved by the editor loads in the original games (to try under Wine).

### 9. Release
- [ ] Public repository, with the user's OK; README says the games must be owned.
- [ ] Aminet / Apollo forum release with the user's OK.
- [ ] PC release too (Linux and Windows): the originals run badly on today's systems (WW1 needs
      Windows 98 mode, real 256-colour mode switches, GOG's ddraw wrapper and a Cinepak codec just
      to start a mission), so the PC build we test with is worth shipping as a way to play. Needs a
      PC platform layer good enough for players: windowed/fullscreen with scaling, sound, the
      installer reading a GOG or Steam folder.
- [ ] What players ask for (the Steam discussion, 2026-12): higher resolutions, subtitles and
      translations (Chinese asked for by name), no black screens, Linux. Translations need our
      own text path: the game's fonts are 8-bit with Latin letters only, so other scripts need
      a Unicode font (and CJK glyphs) drawn alongside them, and strings looked up through a
      translation table instead of straight from RES.000.

### 9a. A long-time player's account of the original (Steam, 2026-12-21): to check against WW.EXE, then match

From memory of 25 years' play; each to be confirmed in the code or the running original first.
- Note on the next item: the original watched under Wine (2026-12, the Shama'Li Hostel) showed
  the site as the building's damaged open picture, the whole one from about halfway, and
  WW.EXE 0x42ea08 counts the building from its first stroke of work. "Rubble" may be that
  damaged picture. Whether a new worker's work on an unfinished building is charged (repair,
  0x42edd0) is the open point: to watch in the original, or the player's check.
  Watched again 2026-12-22 (Eaggra Greenhouse, 550, on Confluence): for about five seconds
  after the builder arrives the site is a different, dark picture (the player's "rubble"),
  then the damaged open picture, the whole one from about 35-40 s, done at about 80 s; the
  price is taken when the place is chosen (corrected 2026-12-23: when the builder gets there; see below). I did not manage to call the builder off in time
  (twice), so whether resumed work is charged is still not seen. Also seen: the outline for a
  home was accepted at only 2 of 120 places tried across that valley, open ground included,
  so the original's place test for a person is stricter than ours (the computer's test,
  0x4796e8, wants two free rows above and below): not matched yet.
  The rubble picture is RES.001 164 (the same as a fallen home's): done, five seconds of work
  (`RUBBLE_STEPS`), simtest "build".
  **A person's placement test, read (WW.EXE 0x44c434, called only from the outline at 0x41b3b9; the
  click sends the order with no second test):** the footprint plus ONE row above and one below, none
  at the sides; each square must pass the stand test for the builder, hold no other unit, no
  building, not be a resource square (classes 0x00/0x08) and have map-word type (word >> 11) 31, 4,
  5, 10 or 11; a fogged square skips all but the type test. No even-square or distance rule.
  Tried in ours (person's builder only, plant frame taken as the type): Confluence's start gives a
  3x3 home 9 sites in 475 squares, like the 2 in 120 seen in the original. On Tha'Roon 2's map the
  original refused the Courthouse over the whole valley (scanned under fog, squares about 42..59 by
  14..28), as ours then does; and there a Servant told to gather a tree with no Courthouse cut two
  or three and stopped (seen, 2 minutes), so the first site is made by cutting. Merged 2026-12-22
  (`simCanPlace`, a person's builder only; a cut tree counts as bare). With it a tree is 2 loads
  (`FOREST_LOADS`, was 8 assumed: on Confluence 9200 delivered in 23 trips cleared about 15-20
  squares). The test player gets its Courthouse in Tha'Roon 2 by cutting one tree (`mpSiteNear`,
  `mpBuildCleared`: one worker a tree, the others step off the cleared site) but no longer wins
  it: wherever the Inn goes (45,30; 47,33; 52,14 tried) a hunter of side 4 (unit 13, type 37)
  kills both workers at about 350-430 s, before it is finished,
  (The hunter is the mission's own script: its first trigger, condition 1 with action 2, sends the
  two side-4 scouts at 173,7 and 173,9 toward a unit of the human's as the map starts, and they
  fight what they meet on the way. Watched in the original's own campaign (mission 1 won with the
  cheat, 2026-12-22): with the player idle at the start nobody came in nine minutes, and ours
  idle is the same (the two scouts stay at 173,7 and 173,9 for ten minutes). So the trigger waits
  for something the player does, most likely the first building (its condition counts the
  human's objects of a class); ours sets them off when the Courthouse is placed and they arrive
  five to six minutes later. How long the original's take from there is not measured.
  Read again from the script (2026-12-22): the trigger is "the human has two buildings", the
  same data in both games, so it fires as the second building leaves its rubble; the scouts are
  at the Inn a minute and a half later and kill its builder. The test player's leader now meets
  them there and the mission is won again (1117 s). The
  briefing warns of it ("Be alert for enemy reconnaissance, including Eaggra and Shama'Li units"). A plan
  step that turned every unit on a raider within 8 squares changed nothing (the builders are at
  their site and the leader stays in), dropped.)
  nor 2.3 (lost at 1189 s with two-load trees, won with eight): test-player work. Open: types 4
  and 5 are trees to us (forest frames 0-5) yet pass the original's list; they may be what a cut
  tree leaves (the litter seen where a forest was cut), as 10 and 11 are crystal debris.
- [x] A fallen building is drawn as rubble (RES.001 164-167, by shape) and shelters nobody
      (0x45d39c). Repairing a ruin into one's own was there already.
- [x] A building's price goes when the builder gets there and the rubble appears, not when the
      place is chosen (the original, Obblinox 1, 2026-12-23: 5000 for the four seconds the Worker
      walked, 4400 from the first picture of the site; the earlier note of "when the place is
      chosen" was a builder standing next to it). Ours: plans not yet paid count against new ones;
      without the price on arrival the plan is dropped with a message. War Wind II unchanged.
      Also seen: a builder at work has one command in its bar, an X. Seen on a single map the
      same day (a Shama'Li Initiate, a home for 600): the X stops the work at once, the building
      stays as it stands (it shows its roof when the worker steps out), nothing is taken or given
      back, and the worker has its usual bar again. The worker sent back in stood inside for 35
      seconds and the resources did not move; whether it was working then, and the building's
      life, could not be read (a click on the building does not select it while a unit is
      selected). Ours now shows the X alone to a builder at work (it had its whole bar and no X);
      Stop leaves the site and going back is free, as seen.
- [x] Building: a site starts as a rubble picture (four shapes), unusable and not attackable; work
      turns it into the building at 1 hit point, and the same worker carries on to full for
      nothing more. A builder called away does not resume for free: Repair, at its price.
      A destroyed building leaves rubble that any side may repair into its own.
      Done 2026-12-23, from WW.EXE: the building stroke (0x42ea08) pays nothing; the repair
      stroke (0x42edd0) pays through 0x421844 before each; both, on a building with no life, make
      it the worker's own and of the worker's race, so the site is laid down as a ruin and its
      first stroke makes it a building. Ours: `Site.left` once the builder has gone, then two
      points for the repair price a step; `inRubble` keeps harm and attackers off for
      `RUBBLE_STEPS`; simtest "build". Seen in the running game 2026-12-23, life read from
      its memory: the builder's own work is free and goes to full; stopped (S or the X) the
      building stays as it is; the worker's Repair on it is paid as it goes, a Shama'Li 1 a
      point and an Obblinox 1 for two points, which is half of what ours charged for all
      repair (now a stroke of two points for the help's price; docs/rules.md). Not seen:
      whether a right-click sends a worker back to work there (the notes say only Repair
      does; ours takes the right-click as that). The computer players pay it too.
- [x] A unit inside a building does not run out after enemies by itself; nobody shoots into,
      out of or through a building: the fight is inside, or the building is razed. Found in
      WW.EXE 0x45d39c (across a door square it is allowed); simtest "walls".
- [x] Mercenaries and creatures cannot enter buildings (and summoned units: WW.EXE 0x425568,
      groups 4, 11, 13); a hired mercenary appears outside the door, mounted. War machines are
      not in the code's list: left able to enter until seen otherwise in the original.
- [x] Vehicles' pictures: lit with a crew, dark without, the attack picture only in an attack
      (the engine cycled all four while driving). The hatch is lit or dark in the sprites; the
      eight segments a player remembers are not in them.
- [x] A lost vehicle unloads first (WW.EXE 0x45a7f4 calls the Unload routine 0x43d234, then kills
      whoever is still aboard): on land the riders live, on open water they are lost. Unload also
      makes an emptied vehicle nobody's (owner 0). The original's search starts at the square the
      vehicle faces and spreads through touching own units (0x43ce4c); ours takes the nearest free
      square within two. simtest "vehicles". The panel shows a vehicle's picture (RES.001 219:
      Truck seen in a player's screenshot; Barge, Cruiser, Ferry by order; drones 220; the
      campaign truck 223 frame 3 by its look) and the riders' names (536,401, 13 apart, seen).
- [x] A vehicle emptied by the Unload order is nobody's (owner 0), and whoever boards takes it.
- [x] The hatch: the pictures with someone aboard have the hatch's eight slices as holes (colour
      0), which the original shows bright red (#F80000), all eight with one rider (seen: Tha'Roon
      4's truck boarded by a Rogue, 2026-12-22; a player's screenshot). Ours fills them in the
      set as the game starts. It does not count riders. The colour is the owner's
      (see "Vehicles, still open"); how the original fills them is not read. In the original a
      click on the minimap with a unit selected sends the unit there, and a left click on a
      vehicle boards it.
- [x] Vehicles made and lost as the original (tester's list; WW.EXE 0x436568, 0x45a7f4, 0x42edd0,
      0x43f964; the original run on Eaggra 1, 2026-12-23): paid and laid down as a wreck of
      nobody's when the maker gets there, whole after its work (12 s seen) with hardly any life,
      the maker mending on; a lost vehicle stays as a wreck that a worker's Repair makes whole.
      docs/rules.md, "Wrecks", says what is ours. simtest "vehicle making".
- [x] Vehicles, two squares by two: a Truck or Cruiser holds four squares at rest and under way,
      stands only where all four are free land, and others walk round all of it (sim.c: big,
      hold, otherOn, letGoBut; canStand tests the four). Measured in the running game's grid
      first (docs/rules.md, Wrecks). Checked by simtest's truck test on the same map and drive,
      the audit's occupancy rule, sweeps and bots. The Barge and the Ferry followed (2026-12-27,
      2026-12-29). Not done: the game's way of giving up early when sent where it does not fit.
- [x] War machines (2026-12-24): a unit with all five bio-upgrades becomes its race's Jump Troop,
      Colossus, Grenadier or Elemental by its Train command (docs/rules.md; simtest `machine`, all
      four races). Until then nothing in ours made them. Open: the Jump Troop's Jump (command
      22) and "Worker conversion" (command 20, unknown).
- [x] The hatch in its owner's colour (seen in the original 2026-12-25, GOG copy: player 2's
      truck lit all eight slices purple, #804C90, with one rider and the same with two, so it
      does not count riders as a tester's screenshot suggested). Ours: the eight colours are
      RES.001 173's (red, purple, blue, green, yellow, cyan, pink, light green; the second is
      that purple), painted into a copy of the picture for owners 2-8 when first drawn. Seen
      on screen for all eight with a test switch; only player 2's is checked against the
      original.
- [x] Vehicles: calling the maker away leaves the wreck for any worker's Repair (WW.EXE
      0x42edd0, read 2026-12-30; ours already did, now in simtest; not seen in the running game). The Ferry is two squares by two
      since 2026-12-29 (docks as 0x43e314 has it, turns round when blocked, boarded only while it
      lies at a dock; simtest's ferry test rides it over on Tha'Roon 2, and all 43 ferries of
      the 11 maps that have one were watched to lie only at their docks; not seen on screen), the Barge since
      2026-12-27 (at least two of its four squares water, laid where two or three are, docs/rules.md). Done 2026-12-27, from WW.EXE: the
      work before a wreck is whole (12 s a Truck, 9.6 a Barge, 16.8 a Cruiser) and a repair stroke
      on a vehicle (2 points at the race's price, its own pause after each); not timed in the game.
- [x] Hiring a mercenary costs 1200, 1300, 1400, 1000 (Tha'Roon, Obblinox, Eaggra, Shama'Li),
      not the unit record's 850/800: the Inn's own table (WW.EXE 0x4ba4b8, read by 0x4577e8), which
      also holds the workers' 1000, 950, 900, 900 (those matched). Reported by the tester from
      the Steam copy; he found every other price right, raising influence (1000) included.
- [x] Trees against units, by rows (tester, with a screenshot): a tree on the unit's own row or
      the row above is drawn under the unit; a tree on the row below is drawn over it, partly
      hiding it. Ours drew the own row's trees over the unit (Tha'Roon 2's start: the units could
      hardly be seen); now as the original, compared on that start (`before`, world_ww1.c).
- [x] Panel: another side's unit shows its race's generic portrait (RES.001 224); several of
      one's own selected show the race's group portrait (222). The group one seen on screen;
      the other not yet. The name and bars under a group are still the first unit's.
- [x] Fog: another side's building put up after its ground was explored showed at once; it is
      now not drawn or clickable until it has been in sight. Seen on screen 2026-12-26 (a computer
      side's three new buildings stayed dark for ten minutes, showed with the fog lifted and
      stayed once met); its walls and fences now follow the same rule (one showed at its door),
      and after a load whatever stands on explored ground counts as met (which was met is not
      saved). Still live in the fog once met: its damage and its fall.
- [ ] The same player's next report (2026-12-23, for after the update; three screenshots kept
      outside the repository):
      - [x] Specialists (the advanced worker, scout, warrior and mage: groups 3, 6, 8, 10) carry
        their race's blue sign, to their owner only: RES.001 271, frame = race, at the frame's
        own offset. Seen in ours on Obblinox 7's army, placed as in the player's picture.
      - [x] Stealth: four coloured corners round the unit, to its owner only (red, yellow, cyan,
        white for levels 1-4). Drawn by us: no such pictures were found in RES.001. The yellow
        triangle's pixels and the box of 30 were measured on a Rogue in the original; ours
        beside it on Tha'Roon 4's start looks the same, the leader's red too. The other three
        colours' shades are ours. Ours draws them over the unit, the original under it.
      - Found on the way: RES.001 173 and 174 hold eight plain colours (red, purple, blue,
        green, yellow, cyan, pink, light green), probably the players' colours; player 1's red
        would explain the truck's hatch. Not used: where WW.EXE uses them was not found, and
        an enemy's occupied truck has not been seen in the original, so the hatch stays red.
      - [x] Bio-upgrades: the small figure gains each upgrade's piece, seen by anyone: RES.001
        227 + race, frames 1-5 in the order of the unit's bits (Strength, Stealth, Vision,
        Resilience, Speed). Compared with the player's sheet for all four races, all seven
        columns.
- [ ] The same player's report of 2026-12-25 (after 0.2.11):
      - [x] The leader's Raise Influence: command 9, offered last on the leader's bar with 1000
        resources and Influence under 5000 (WW.EXE 0x44d57e), +1000 for 1000 (order 0x6e's
        code). Pressed in a bot game: 1500/2500 became 500/3500 and the icon went.
      - [x] Stumps and rubble: WW.EXE 0x4306d0 gives a worked-out square type 2 (tree) or 8
        (crystal); the map load (0x41f64c) folds types 3-5 and 9-11 onto 0-2 and 6-8 and the
        drawing (0x419870) shows 3-5 as frame 2 and 9-11 as frame 8. In the original a square
        out of sight keeps its tree's picture until seen (types 2, 3, 8, 9 turn 4, 5, 10, 11
        in sight); ours shows the stump at once. Seen in ours: Scrubs cutting Eaggra 1's wood.
      - [x] A person's builder gone from a rising building ends the job; Repair goes on from
        there, paid. Checked in simtest's build test. Not watched in the original by us.
      - [x] Trainees, researchers and units being upgraded walk on the spot and turn. How
        often they turn is ours. Seen on screen 2026-12-26 (a Tha'Roon worker in training,
        mission 5: steps and turns inside the building).
      - [x] Single maps: the list snapped back to the pick each frame, so its arrows could not
        scroll past a picked map. Fixed in both games' lists; the wheel scrolls them too.
      - [x] Wildlife, from the player's account and a reading of WW.EXE's creature code
        (0x477e7c and what it calls; docs/rules.md, "The creatures' own doings" and "Clouds"):
        the wander step's two modes, who looks for a fight and who only strikes back, the Dinge
        Vermin's thefts and hoard, the Fledgling's scream, the Ionic Brakus's hold on engines and
        its ring, the clouds as things that cannot be targeted and are on and off, the Slinck
        Weed's and Rubble Fiend's waking distances, the Mondra Harth as a vehicle at 144 of 400.
        The Bonca's bag "far off, cannot be picked up": found 2026-12-25. Every item on the
        ground was drawn 147 pixels left of and 88 above its square (its pictures are placed
        from their own corner, not from the anchor a unit's are), so it showed six squares
        from where it lay. Fixed: drawn in the middle of its square (the middle is ours; the
        original's place in the square is not looked at), from the game's own RES.001 226
        (before: the editor's copy, so an install without the editor showed no items). Seen
        on screen with a test bag.
        (The rules were right all along: it drops on the Bonca's own square and a unit takes
        it, SIMTEST_ONLY=bag; only the picture was off.) Test: SIMTEST_ONLY=wild.
        The scripted test player does worse for it (campaign check: 3 won, 8 lost, 17 open; before
        5, 5, 18): its plans walk into Snipethorns.
      - [ ] Wildlife, left over (the scream's and the clouds' sounds are in, not listened to):
        (a cloud's flight is filmed and matched, 2026-12-25) a cloud cannot be
        ordered attacked (seen in the original 2026-12-26: Attack clicked on a Ruin Smoke that
        was on sent the leader to the spot, where it stood while the cloud drifted off; ours
        now does the same, before the click did nothing); a Weed or Fiend never lies low again (only the loader sets the flag; read 2026-12-31, ours the same); a vehicle held by a Brakus still fights by WW.EXE's code (0x43f0ef; ours now too, not seen in the original); the Countenance shows its face at rest (seen; ours did not, fixed) and its growing pictures are its death, backwards (seen 2026-12-31 on Lowland Peaks; ours now the same). A look at each in the original
        under Wine would settle most.
- [ ] War Wind's computer player as the original has it (ours is our own design): never builds
      past the first whole picture, hides its leader in a house, one inn, many workers, 2-3
      mercenaries sent roaming to find the enemy, then most workers trained at once, upgrades
      as money allows, all sent in once the enemy's base is known, looking for the leader
      building by building; fences and mines at its doors; rebuilds what is lost; Battle Cry
      at every fight. WW.EXE's routine is read: docs/computer-ww1.md (a first reading). It
      bears the player out on the builder leaving at half hit points, the leader kept on a
      home, hiring whoever comes, training by score, war once a person's place is known and
      more than 12 units are counted, each fighter then walking in alone, and the leader's
      command in fights. Its advanced workers lay two pieces whose prices are the offensive
      wall's and the land mine's (the player's fences and mines; where, not read yet). Not in
      the code as read: mercenaries sent as scouts (parties of 3 of any fighters scout). engine/ai1.c follows that document, part by part; ours
      stays the default until it is whole (RTSIGH_AI1=1 tries it). Done: the building order
      and site, the builder leaving at half, hiring, the advanced worker a building waits for,
      gathering; what it knows from its units' sight, the leader kept in a home, scouting
      parties of three, mercenaries roaming, war once a person is known and it has more than
      12 units, each idle fighter then walking in alone; training by its Production's
      weights (tables read from WW.EXE), research, bio-upgrades (tests: SIMTEST_ONLY=ai1).
      The slow training is found and fixed (40 trainings in 8 minutes with 20000 on one map,
      9 on the other): three engine faults (a unit stopped in mid-step stood between two
      squares for good, holding a doorway; a walking unit swapped a builder off its work; a
      trainee gave up at a blocked door and lost its price) and several of ai1's own (see the
      list of what is ours in docs/computer-ww1.md). To do:
      Done too: the leader backing off three squares from whoever is at it, its command when
      cornered (no meter test) and at a full meter against an enemy leader. The "losing"
      verdict done 2026-12-24 (`verdicts()`: the two sides' attacks at 70 in 100 less the other's
      armour in the unit's box; losing, an even-Stance unit steps back three squares, another's
      leader calls at a full meter; simtest ai1), and action 37, the war machine. No command on
      campaign levels 0-1 is not done (it does not play campaigns). Spells done
      2026-12-23 (0x493f48 read again: which spell by race and target, and that its casters
      know all they could learn for nothing): `spells()` in ai1.c, simtest ai1 (one fighter made
      each race's advanced mage in turn and set on an enemy casts within a second what the rule
      says: Mental Blast; Fiery Bolt; Regenerative Touch when hurt, Meteor Storm when whole;
      Healing when hurt, Vision Quest on one of its own beside it when whole. Crumbling and
      Nature's Voice are not exercised by a test). Ours there: the dearest unit as "best", 8 squares for the
      creature, Crumbling at the building's middle, no Vision Quest on the caster itself. To do:
      Done too: Stance (even: its units take no target themselves and only answer an attack;
      not tried in a fight yet) and its state in saves (a chunk of its own; older saves load).
      Fences and mines too: an advanced worker lays an offensive wall on the doorstep of its
      side's buildings and land mines along the rest of their fronts (walls seen laid in the
      test; no mine yet: none of the test's sides could make or pay for one).
      Measured against the original in a running game (docs/computer-ww1.md section 12):
      one hire every 50 seconds and a full meter taken from that. Not explained yet: its
      income (about three times ours a side), and an Obblinox side that built only homes.
      Ours, found with the higher income: a free square round each of its buildings, a real
      path asked for before a builder or trainee is sent, a site nobody works on given up
      after a minute, and a refused advanced worker no longer the only thing wanted. One
      Obblinox side still sits on 40 000 and trains little (so did the original's).
      The default on single maps now, for the sides a map marks for a computer (Type 2 or 3);
      "Own Computer" on our options page gives ours. 45 minutes of the original on a large
      map with the person idle: it never came, as ours does not.
      Campaign check, 2026-12-22 (the test player, an hour a mission): won 1.1, 2.1, 2.3, 3.1,
      4.1. No longer won since 0.2.2 made rocks, stumps, ridges and crystals unwalkable: 1.2
      (its Inn's one place in the valley, 49,29, has a rock at 50,30, and nothing else fits),
      4.5 and 4.6 (the straight walk to the mark is shut), and 2.2 and 4.2 (not looked at).
      The original's own site test (0x4796e8) refuses a rock too and clears forest first, so
      the rule stands; 1.2's plan now cuts the tree at 54,31 and puts its Inn at 51,30 (won
      again, 857 s). 4.6 starts its leader and worker inside a ring of crystals: the way out
      has to be mined, which the general goal player does not do. Seen in the running game
      (2026-12-22, the mission's map played as a single map): a unit ordered past the ring
      walks up to the crystals and stops, and a worker set on a crystal with no Courthouse
      had not removed it after two minutes. So the mission wants a Courthouse inside the ring
      (it gives 2750) and a way mined out; the goal player has to learn that.
      Tried (2026-12-22) and not kept: in ours the only place inside the ring that takes a
      Courthouse is 89,188, on the map's bottom row, and its door then faces the map edge:
      the worker that built it is shut in for good (no path to anywhere). So ours cannot
      solve 4.6 that way, for the test player or a person. Open: what the original does
      there (does a Courthouse fit elsewhere in the ring, does a builder come out another
      way, does a worker with no Courthouse clear a crystal given longer than two minutes),
      and whether `simCanPlace` should refuse a site whose doorstep cannot be walked to.
      Settled the same day in the running game: that was wrong. The original takes a Courthouse
      in the middle of the ring (leader moved aside); ours refused it because crystal debris
      counted as crystal. With a Courthouse the worker's gather command clears crystals, one
      load each, and it walks out. Fixed in `simCanPlace` and `CRYSTAL_LOADS`; the goal player
      now digs out (`planDigOut`) and its leader gets as far as 149,188 of 190,190 in the hour:
      the rest of 4.6 (fetch the thing the goal asks for, past another wall at x 179) is still
      to do. The builder that stood for the hour by a site it could not reach: the check for that
      in `buildSites` was unreachable code (an `else if` after the same test), now fixed. Still
      open: a site whose doorstep is shut is accepted (what the original does is not seen).
      Campaign check after the crystal and site changes (2026-12-22): 28 maps, 0 failed; won
      1.1, 1.2, 2.1, 2.3, 3.1, 4.1 (1.2 back; nothing lost against the run before). 4.2: the
      side's workers fall to creatures by its base at 159,105 (one, unit 6 at 769 s, with no
      attacker on record: not looked into); 4.5: the lone leader is killed at 45,55 after 68 s.
      the summoned unit (action 37); the leader's spell;
      Stance and Production; ground cleared for a site; its state in saves and network games.

### 9b. Atari Falcon (after the V4 build is out)
- [ ] Target: Falcon030 with a CT60/CT63 (68060) and SuperVidel (chunky 8-bit 640x480, fast
      video RAM). A stock Falcon (68030, bitplane VIDEL) is too slow for 640x480 and is not a goal.
- [ ] One more platform layer: SuperVidel screen and flip, IKBD/mouse input, sound (16-bit DMA
      sound or the DSP), GEMDOS file access. The 68k code paths of the V4 build should mostly carry
      over; AMMX/SAGA-only paths need plain 68060 fallbacks.
- [ ] Keeps a rule for all earlier work: no platform code in the engine core.

### 10. Our own game (after the engine plays both War Winds)
- World, races, story and campaign: the user's design. Original names, art, units, sound.
- Art pipeline: engine sprite format from PNG sheets; tools to build tilesets and units.
- Making new maps and campaigns is a goal from the start (the user's plan): the engine is meant
  for people to make their own. War Wind II's own scenario editor (Editor/SCNEDIT.EXE) writes
  maps the engine already loads; our own editor and campaign format: 8b.
- New art: the user has PixelLab for generating pixel art.
- Uses the engine formats directly; can go past War Wind's limits (more colours, bigger maps,
  more factions) where the V4 has room.
- First step (2026-12-12): races, units, buildings, prices, spells and research from a data file
  of our own instead of the tables read from WW.EXE / WARWIND2.EXE. The engine already takes them
  as loaded tables, so this is a new loader, not a rewrite.
- Genre still open (the user, 2026-12-12): sci-fi fits War Wind II's vehicles, fliers and machines
  as they are; a fantasy one works too, with siege engines (catapult, ram, siege tower, wagon) in
  the vehicle slots, which are just built units that can carry others.
- Order (the user): release the engine first (9), post it in a few places, then the new game.

## Order of work and checkpoints
1 → 3 (map view on the PC) → 8 early (map view on the V4, measure) → 4 → 5 → 6 (WW1 first) → 7 →
WW2 → 9 (V4, then PC release) → 9b (Falcon). Checkpoints to show the user: a rendered WW1 map (end of 1), units walking on the V4
(early 8), a full WW1 mission won (6), first campaign complete, WW2 campaign complete.

## Open questions
- Network play (IPX originally): TCP (docs/network.md); on the V4 through bsdsocket.library,
  still to do.
- How much of WW2's engine differs from WW1's (resolution, colour depth, rules)?
- Where WW1 keeps its campaign missions (RES.000 or elsewhere).
