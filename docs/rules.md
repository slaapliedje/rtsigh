# War Wind rules

The rules of War Wind (1996) as our engine needs them, in our own words. Each fact says where it
came from:

- **[help]**: the game's own help screens (WW1 RES.000 strings 1405-1641 and their pictures,
  RES.004 entries 31-88, page N = entry 31 + N).
- **[chart]**: GOG's "Dependency Charts.pdf" (the printed tech tree).
- **[bars]**: measured from the stat bars on the help pages (see Units).
- **[seen]**: observed in the running game (docs/observing.md).
- **[cmd]**: the prices printed in the command hints (WW1 RES.000 strings 0-300, one block of
  75 per race in race order).
- **open**: still to be measured.

War Wind II gets its own section once its help text (WW2 RES.000 from 1405, which gives numbers)
has been worked through.

## Races and their buildings
Every race has the same six building roles under its own names, a worker, and a clan leader whose
death ends the game for that player [help][chart].

| role | Tha'Roon | Obblinox | Eaggra | Shama'Li |
|---|---|---|---|---|
| Courthouse (stores resources; build first) | Citadel | Stronghold | Plantation | Sanctuary |
| Inn (units appear for hire) | Grande Parlour | Mead Hall | Watering Hole | Hostel |
| Home (housing) | Manor | Dormitory | Greenhouse | Shelter |
| Technical facility (advanced worker, bio-upgrades, vehicles, healing) | Laboratory | Garage | Plant | Guild House |
| War college (warriors, scouts) | Academy | Military Base | Garrison | Outpost |
| Arcanery (mages, spells) | University | Cathedral | Conservatory | Temple |
| Worker | Servant | Worker | Scrub | Initiate |
| Clan leader | Minister | War General | Prime Maker | Shadow Dancer |
| Housing: one home per | 4 units | 3 units | 4 units | 5 units |

Also available to all: solid walls, offensive walls (damage whoever passes through; cannot be
destroyed), rock roads, paved roads, bridges, land mines, truck, barge (water's edge only),
cruiser, scout drone, attack drone [chart][help].

## Prices [cmd]
Resources (R). Each race pays its own prices:

| item | Tha'Roon | Obblinox | Eaggra | Shama'Li |
|---|---|---|---|---|
| Courthouse | 3000 | 2500 | 2250 | 2750 |
| Inn | 1750 | 1500 | 1250 | 1500 |
| Home | 650 | 600 | 550 | 600 |
| War college | 2000 | 2000 | 2000 | 2000 |
| Technical facility | 1750 | 1750 | 1500 | 1750 |
| Arcanery | 2000 | 3000 | 2250 | 2250 |
| Land mine | 650 | 600 | 550 | 700 |
| Solid wall | 60 | 50 | 35 | 50 |
| Offensive wall | 125 | 100 | 75 | 100 |
| Rock road | 50 | 40 | 35 | 50 |
| Paved road | 85 | 85 | 60 | 75 |
| Truck | 1250 | 1250 | 850 | 1500 |
| Barge | 1750 | 1750 | 1250 | 1750 |
| Cruiser | 2500 | 2500 | 2000 | 3000 |
| Bridge | 400 | 400 | 300 | 350 |
| Scout drone | 765 | 750 | 740 | 750 |
| Attack drone | 3500 | 3400 | 3300 | 3500 |
| Strength upgrade | 75 | 125 | 150 | 150 |
| Stealth upgrade | 100 | 150 | 200 | 75 |
| Vision upgrade | 75 | 150 | 150 | 125 |
| Speed upgrade | 100 | 200 | 200 | 200 |
| Resilience upgrade | 75 | 100 | 175 | 125 |
| Repair, per stroke of two points (the help says "per point"; see below) | 2 | 1 | 1 | 2 |
| Treatment (healing), per point | 2 | 4 | 3 | 5 |
| Raise influence by 1000 [help] | 1000 | 1000 | 1000 | 1000 |

Checked in the game: Shama'Li rock road 50 per square and Sanctuary 2750, as printed [seen]. One
Shama'Li Initiate builds a Sanctuary in 180-195 s at the default game speed [seen]: ordered at 0 s,
work started at about 20 s, the worker's own command bar (Stop only while building) came back
between 200 and 214 s. The picture looks finished well before that (its last change at about
120 s), so the picture is no completion signal.

Walking speed [seen], on open ground in the test scenario, timed from screenshots about every
0.2 s (docs/observing.md): Initiate (speed level 4) 49 pixels a second, Shadow Dancer (level 6)
74, both straight lines within 3 pixels. That is about 12.3 pixels a second per level, half a
square (24 px) a second per level. The Cavalier (bar level 7): see below. Starting to move took 0.3-0.8 s after the order.

More measured in the test scenario [seen]:
- Shama'Li Hostel cost 1500, as printed. Townspeople then gather in it, one about every 20-30 s
  (1 at 44 s after the order, 6 by 200 s, 9 by 305 s), and wait to be hired.
- Hiring one: select the figure in the inn, right click for its bar, the thumbs-up icon reads
  "Hire Initiate (900R)". With only the starting four units and no Shelter it is refused with
  "You need to build a Shelter": housing counts from the first unit hired.
- Shama'Li Shelter cost 600, as printed, three times. One Initiate builds it in 92-95 s (the
  money is taken when work starts; the worker's full command bar came back 91-95 s later).
- A second worker does not join a building by being sent to it: it has to use Repair on the
  unfinished building. Repairing it is charged at the repair price (Shama'Li 1 per point of life, see below) and
  speeds the build up: a Shelter started at 4 s, helped by a second Initiate from about 58 s (66
  resources = 33 points of repair), was finished by 71 s instead of about 97 s.
- **Read from the running game's memory, 2026-12-23** (a building's life is the 16-bit word at
  0x503f28 + 7 x its index + 2; the single test map, as Shama'Li and again as Obblinox). These
  correct the lines around them, whose "points" were worked out from the counter at an assumed 2
  a point:
  - A site appears when the builder arrives and the price is taken then; its life stays 0 for
    about 6 s (the rubble), then rises about 6.3 a second (19 every 3 s) and, left alone, goes
    all the way to full (an Obblinox Dormitory: 0 at 9-12 s, 4 at 15 s, 400 at 80 s). The
    resources do not move in that time: the builder's own work is free.
  - The S key or the X stops it where it stands (a Shelter at 34, a Dormitory at 70; unchanged
    seconds later). A box-select and right-click on the building with its builder in it also
    stopped the work (a Shelter at 222).
  - The worker's Repair on that unfinished building raises it again at about 6.3 a second and is
    paid as it goes: a Shama'Li 366 resources for 34 -> 400 (1 a point of life), an Obblinox 128
    for 70 -> 326 (1 for two points). So the help's "per point" prices (2, 1, 1, 2) are the price
    of a stroke of two points. Ours charged double until 2026-12-23.
- One Initiate repairs at 6.2-6.4 points a second (6.2-6.4 resources a second, see above),
  logged from the counter every 2-5 s on two buildings. Helping from the start:
  - Shelter: work began at 2 s, the helper from about 14 s; repair stopped at about 44 s after
    94 points (188 resources), and both workers were free. So about 42 s instead of 92-95 s.
  - Sanctuary: work began at 7 s, the helper (late, by mistake) from about 104 s; repair
    stopped at about 146 s after 129 points (258), building finished. About 139 s instead of
    180-195 s.
  - If a builder adds a fixed number of points a second, these give about 1.8 points a second
    on the Shelter but about 2.8 on the Sanctuary, so either build rates differ by building or
    the model is wrong. Hit points per building are needed to settle it.
- Hostel 1500 and Temple 2250, both as printed. One Initiate builds the Hostel in 179-184 s and
  the Temple in 141-145 s (from the charge to the full command bar).
- Hiring: "Hire Initiate (900R)"; the 900 is taken at the click and the unit walks out at once.
  One Shelter houses five units: with four starting units and one hire, the next hire is refused
  with "You need to build a Shelter" (printed at the top left of the view) and nothing is taken.
- Training: a worker inside the Temple gets "advance (U)nit training"; its one choice, "train
  (M)age", takes 100 at the click, and the unit is a Shaman within 3 s. It walks out by itself
  (seen outside 15 s later). The Shaman's bar: spells, Attack, Move; spells Healing and Seer.
- A second Sanctuary with the helper from about 48 s: 211 points of repair (422 resources) at
  3.1 points a second, finished about 113 s after work began. With the earlier Sanctuary (139 s,
  129 points) and a fixed rate per builder, that gives about 3.6 points a second per builder and
  about 600 points for a Sanctuary (alone: about 170 s, against 180-195 s measured). The Shelter
  does not fit the same rate (see above).
- A second Temple took 140-145 s for one Initiate, the same as the first.
- Harvesting ("(W)ork Land" on the worker's bar): an Initiate sent to blue rock crystals about
  420 px (17-18 squares) from the Sanctuary delivered every 30-34 s (seven trips: 300, 300, 200,
  200, 300, 500, 300; average 300). After the first crystal it moved on to another by itself.
  An Initiate sent to Work Land on a patch of swirly dark ground stayed there and delivered
  nothing in 3 minutes.
- In a game loaded from a save (town2) the Initiate already carried two loads (two sacks in its
  slots). Sent to Work land on crystals it stood there working for 2.5 minutes and delivered
  nothing; ordered to return resources it walked into the Sanctuary, but the counter didn't
  change and it kept both sacks. Probably the original losing state across save and load; the
  fresh-game trips above are the measurement to go by.
- Engine rule for now (assumed where not measured): a worker mines 7 s per load next to the
  source, carries two loads, walks into the nearest finished Courthouse and delivers. A crystal
  load is worth 100, 150, 200 or now and then 250 (two loads: 200-500, about 350 on average,
  against 300 measured); a forest load 200 and 2 s to cut (measured in the running game,
  2026-12-21: one worker on a forest five squares from its Courthouse brought 400 a delivery
  every 15 s, a Tha'Roon Servant and an Eaggra Scrub alike; ours had 200 every 25 s until
  then). A tree is gone after two loads (the same run: 9200 delivered in 23 trips cleared
  about 15-20 squares; ours assumed eight until 2026-12-22). A person's building needs its
  footprint and one row above and one below on bare ground with no unit, tree or rock (WW.EXE
  0x44c434, the test behind the outline); a worker cuts trees with no Courthouse until it is full. A crystal holds one load (seen in the running game, 2026-12-22, Shama'Li 6's map: about
  nine crystals gone, counted by eye, for 1300 delivered in 80 s; it was 4, assumed), a forest square 8, then
  leaves its stump (plant frame 2) or rubble (frame 8): WW.EXE 0x4306d0 gives the square type 2 or 8, which turns 4 or 10 once in sight, and until then it is still drawn as the tree or crystal (0x419870). At the map's load types 3-5 and 9-11 become 0-2 and 6-8 (0x41f64c), so a map's 9 and 10 are crystals and its 5 and 11 remains. Crystals (types 6 and 7) cannot be walked on, nor can the red stumps and rocks (12-26) and the ridges (square type 28); trees, stumps and rubble can (WW.EXE's stand test, 0x425568). A worker mines such a crystal from the square beside it. With no Courthouse a worker sent at a crystal only stands by it (seven minutes, nothing removed). A building may go up over crystal debris: the game took a Courthouse in the middle of that ring once the leader stood aside (ours refused any crystal square until then). Seen in the running game (2026-12-22, Shama'Li 6's map): a unit ordered past a ring of crystals walks up to it and stops. With no Courthouse the worker waits, loaded.
- Engine rule for Inns, now WW.EXE's (docs/formats.md, "Inn recruiting"): every 384 steps
  (12.8 s) a player with a leader rolls for a newcomer, the chance rising with each miss by its
  recruiting package (Normal, War, Balanced, Hero: F9-F12, or the leader's "change recruitment
  strategy" row); on one, each of its Inns rolls who comes (worker, mercenary or hero by the
  package). Under Normal that is a newcomer about every 24 s (46 workers and 4 mercenaries in 20
  minutes in the test), which fits the 20-30 s seen. Heroes come only in campaign missions, by
  WW.EXE's mission table and their own conditions, and cost what their condition asks for.
  Ours or assumed: up to 10 wait anywhere in the Inn's footprint (WW.EXE: six inner squares; 9
  were seen waiting); the leader's bar shows the command only once there is an Inn; its icons;
  computer players choose War once they have the workers they keep, else Normal.
  Hiring costs
  the Inn's own table for a worker or a mercenary (WW.EXE 0x4ba4b8 by race: workers 1000, 950,
  900, 900; mercenaries 1200, 1300, 1400, 1000; a hero's is in the code, 0x4577e8), taken at the click [seen]; it is refused, with nothing taken, while the
  player's units (leader included, recruits not) fill its homes [seen]: one home per 4, 3, 4, 5
  units by race [help]. The hired unit walks out below the Inn (assumed). Buildings show open,
  without roof, while any unit is inside (seen on the Hostel and Sanctuary).
- Engine rule for training and research: the tech tree above as a table (who trains into what,
  in which building, how many of the starting rank must be in play, which research and other
  buildings or units are needed). Training is offered where the player has the building and the
  research; the price (the new unit's, from the unit table) is taken at the order [seen], the
  unit walks into the nearest such building and comes out the new unit [seen] after 3 s
  (assumed). A missing building or unit gives the game's "You need ..." message. Research: a
  unit inside a war college, technical facility or arcanery whose research the player hasn't
  done; 1000 at the order [seen at a Temple] and 50 s (44-54 s seen); assumed the same for
  every building and race, and no influence cost. A click on one of your own finished buildings
  sends the selected units in [seen].
- Engine rule for building: the tech tree's builder ("This can only be constructed by a ..."
  in the game's messages says the builder is meant), buildings, units and research per
  building, checked when the building is picked from the Build row and again at the order.
  Assumed where the chart doesn't say: the Laboratory, Plant, Military Base, Garage, Guild House
  and Outpost are built by the race's worker; the Outpost's "Shaman, Initiate" means a Shaman in
  play and an Initiate building it; advanced workers have the worker's bar (build, mine).
  Not enough resources gives "More resources needed to construct buildings." (assumed).
- Seen again in town2: an Initiate in the Temple offered "train Mage"; 100 came off the counter
  and it walked out a Shaman (the change came more than 5 s after the click there, so the
  earlier "within 3 s" may have been a quicker click).
- A freshly trained Shaman already has Healing and Seer, before any research; so the Temple's
  research gives something else (its hint: "Rsrch spells, Defender").
- Research by a Shaman inside the Temple (its bar: Move, Attack, research, "Learn Spell"): 1000
  resources, done within 44 s, and the influence bar stayed full (it starts at 5000 here). It
  added "(P)ersonal vision quest" to the Temple's Learn Spell list (known spells are drawn yellow
  there, unlearned ones green); learning it took 150 resources and kept the Shaman busy about
  20 s. This matches the help (Vision Quest by research at the Temple).
- Once a Temple exists, a worker's bar has "advance unit training" (train Mage) wherever the
  worker stands, not only inside the Temple.
- Hostel arrivals with a Temple standing were Initiates and Cavaliers (no heroes seen in about
  ten arrivals). "Hire Cavalier (1000R)", taken at the click; recruits can also be dismissed
  ("(S)end away").
- Second runs: a Hostel 163-167 s (179-184 s the first time), a Shelter 89-94 s; so build times
  vary by about 15 s from run to run.
- Engine rule for now: one builder does one unit of the WW.EXE table's build time (+12) in about
  17 s, which fits the Sanctuary (10 units) and Hostel (9) timings minus the walk; the Shelter
  and Temple don't fit it yet. The price is taken when the builder gets to the place and the site appears (seen 2026-12-23, Obblinox 1: a Dormitory's 600 stayed for the four seconds the Worker walked; the earlier "when it is ordered" was a builder standing next to the place). A builder at work has one command in its bar, an X: it stops the work, the building stays as it stands, and nothing is taken or given back (seen). The building job is free to its end for the worker who began it (WW.EXE 0x42ea08 pays nothing); work on it by anyone after that is the repair stroke, paid before each (0x42edd0). A site is laid down with no life, a ruin with the rubble picture, and its first stroke makes it a building of the worker's race: until then it is nobody's target (ours: the first five seconds of work).
- Same path, same session (town2, open ground, 350 px east): Initiate 49.0 px/s (39 frames),
  Cavalier 75.1 px/s. All speeds measured so far fall into two groups: workers about 49 px/s
  (2.0 squares a second) and the Shadow Dancer, Cavalier and Shaman 74-75 px/s (3.1 squares a
  second), a ratio of about 3 to 2. Working guess for the engine until more units are timed:
  2 and 3 squares a second at the default game speed.
- The help pictures (RES.004 entries 31 + page, e.g. 63 for the mages page 32) show the four
  units top to bottom, each with its own box of five bars; the bottom unit of the mages page has
  the long range bar, as the Shaman should. So the race order looks right, and the fifth bar
  still does not match walking speed.
- The Shaman walks at 74-75 px/s (fitted over 29 frames), the same as the Shadow Dancer and the
  Cavalier, though its help bar is the shortest (level 2). Only the Initiate (49 px/s) is slower
  so far. So the fifth help bar is not walking speed as read, or the bars are matched to the
  wrong units (the race order of the four portraits on each help page is still an assumption).
- Research: a worker inside the Temple also gets "(H)conduct research". The click starts it at
  once (no list) and takes 1000 resources; the worker shows only Stop for 49-54 s. Afterwards
  the research icon is gone for good at that Temple. What it gave is not yet known. The bar under the leader portrait did
  not change, so it is not the influence bar, or research costs no influence here.
- Shama'Li buildings are drawn without their roof while a unit is inside, and with it (the
  domed picture) once empty: the picture says nothing about completion.
- The Cavalier walks at 73-75 px/s, the same as the Shadow Dancer (level 6), though its help bar
  says 7: so either bar 7 is capped at the level-6 speed or the bar is not the speed level.

Combat [seen], against a Slinck Weed (a creature that stays where it is placed), in the
"AAC Creature Test" scenario. Damage is read from the selected unit's health bar in the sidebar
(95 pixels when full), so it is relative to that unit's hit points:
- Slinck Weed against an Initiate: hits about 1.0 s apart taking 43, 12, 21 and at least 19
  pixels; dead after four hits, 5 s.
- Slinck Weed against a Cavalier (two fights): hits 1.05-1.45 s apart taking 33, 5, 17, 19, 5
  pixels in one fight; about 88 pixels over about 9 s in the other.
- Cavalier against the Slinck Weed: hits 1.0-1.45 s apart (one gap of 2.65 s, probably a miss)
  taking 8, 20, 21, 14, 21 and the last 11 pixels; dead after six hits, 9 s.
- So damage per hit varies widely (a ratio of 6 or more between hits on the same target), and
  attacks come about every 1-1.4 s. The weed took about 24 pixels a hit off the Initiate and
  about 16 off the Cavalier: a ratio of 1.5, against 1.75 between their hit-point bars in the
  help (14 and 8), so the help's hit-point bar is roughly proportional to hit points.
- Player units cannot attack their own side: a Cavalier ordered to attack an Initiate walked up
  to it and did nothing.
- A unit cannot be attacked or seen under fog unless it was seen before; the weed, once seen,
  stayed drawn (dimmed) under the fog and could be targeted there.

The scenario's [AI] stance does not keep a computer player at home: in "AAB Combat Test" with
Stance8=0 (Passive) and its base kept, its units still came and fought within a minute.

Engine rules for winning and losing (engine/victory.c; the rules' names are the scenario
editor's, how the original applies them is not measured): a player is out when its leader is
dead (Destroy leaders; a player that starts without a leader is out when all its units are) or
when all its units are (Destroy all units). Recruits and creatures don't count. The human wins
when every player not on its side that started with units is out, and loses when it is out
or, under any rule, has no units left. The end screen comes 2 s after (assumed). Campaign maps
use Destroy all units until their objectives are read.

Campaign missions (engine/victory.c) follow the game's own objective records and starting
resources from WW.EXE (docs/formats.md "Campaign objectives and setup"). The mission is lost when
the leader dies or no units are left, and by the record's loss limit, escape rule and key units.
Not yet: goals with items or vehicles (7 missions: Tha'Roon 6, Obblinox 4 and 5, Eaggra 2 and 5,
Shama'Li 6 and 7 need them), influence, Tha'Roon 7's two extra checks. We check every second
instead of every 160 steps. Typing the letters of the
original's cheat (iamthebishopofbattle) wins a campaign mission, for testing.

Engine rules for the computer players (our own, not measured; engine/ai.c): they think once a
second and use only the orders a human has, so they pay the same prices and meet the same
building, unit and research requirements. Build order: Courthouse, Inn, home (again whenever
the homes are within one of full), technical facility, war college, arcanery, one at a time,
near the Courthouse with a free square round each building. They keep 6 workers and train the
rest; hire whenever there is room, keeping 1000 back while saving for a building; research once
they have 3000; defend 12 squares round home; send waves at most once a minute (Passive and
Defensive: none; Active: 6 fighters; Aggressive: 4). A wave moves on to enemies within 30
squares of where it is, then goes home.
- Units passing head on (each wanting the other's square) swap squares, and a walking unit whose
  next square holds an idle unit of its own side changes places with it (ours: a packed crowd
  otherwise boxed a unit in for good; how the original clears a crowd is not known); a unit whose path is
  crossed by a building that has gone up since finds a new way; a site goes up once nobody but
  its builder stands on it (others step off); a unit sent from one building to another may
  cross the first on its way out; a builder called away leaves its site waiting, and any worker
  can carry on (right-click on the site). All assumed: the original does something, unknown.

All times here were taken at the default game speed: the Game Speed slider in the options sits
a little past the middle (about 58 % along its track).

The hire price of a unit at an inn is shown when it is hired ("Hire NAME (nR)"); training and
research prices are not printed in the hints: open, to be read off the resource counter in-game.

## Tech tree [chart][help]
"Train at X" means a unit enters building X and is trained there; "research at X" means some unit
trained in that kind of building has done research there (see Research). A count such as
"5 Servants" means that many must be in play.

Checked against WW.EXE's own checks on 2026-12-29 (buildings 0x44aacc, units 0x42b958 with the
unit table's +0x19/+0x1a/+0x1c, pieces and vehicles 0x4508dc), after a player's list of what the
running game offers each race. The tables below agree with the code but for these, which the
engine now follows:
- **What a worker builds, its advanced worker builds too.** The building check asks for "a worker
  or an advanced worker" (types 13/14, 23/24, 43/44) where the chart says worker, and asks for no
  builder at all for the Courthouse, Inn and home of every race, the Eaggra Plant and the Shama'Li
  Temple. Only the advanced worker's own buildings are closed to the worker. (Ours had refused an
  advanced worker every building of a worker's, with "This can only be constructed by a ...".)
- **A count is per unit of the new rank.** With n of the advanced rank already, (n + 1) times the
  count of the lower rank are needed: 5 Servants for the first Architect, 10 for the second. A
  unit on its way to its training is counted as what it will be (0x4514c8).
- **The Destroyer and the Assassin need a Laboratory** as well (unit table: role 4).
- **Offensive walls**: the Tha'Roon Architect and the Obblinox Engineer; any Eaggra or Shama'Li
  worker. **Paved roads**: the Tha'Roon Architect and the Shama'Li Designer; any Obblinox or
  Eaggra worker.
- **The hero of type 57** is asked as an Eaggra Artisan (0x44d714).
- **Nothing that cannot be had now is shown.** The Build row (0x44d714) lists a building, piece or
  vehicle only when its check returns nothing missing, the price included; Train is on the bar
  only when a training is open (0x4514c8), Research only with 2500 influence, something to find
  and its price (0x44ce00), Drop and Return only while something is carried. Seen in the
  original: an Obblinox Worker with empty hands and 5000 has Move, Attack, Build, Work land,
  Repair, and its Build row has the Courthouse, Inn, home, solid wall, rock road and paved road.
- **Bio-upgrades are offered wherever the unit stands** once the clan has a technical facility
  (0x450ea4 looks at the clan, not at where the unit is; the bar at 0x44ce00 asks nothing more);
  a player's account: the unit walks into the nearest one by itself. Treatment and Research are
  offered only inside (0x44ce00 takes the building the unit stands in).

### Tha'Roon
| to get | needs |
|---|---|
| Servant | Grande Parlour (appears for hire) |
| Architect | 5 Servants, Laboratory; train a Servant there. At most 1 Architect per 5 Servants |
| Rover (mercenary) | Grande Parlour |
| Executioner | Servant trained at an Academy |
| Destroyer | 3 Executioners, Laboratory, research at the Academy; train one |
| Rogue | Servant trained at an Academy |
| Assassin | 4 Rogues, Laboratory, research at the Academy; train one at the Academy |
| Psychic | Servant trained at a University |
| Psionic | 4 Psychics, research at the University; train one |
| Jump Troop | Assassin with all five bio-upgrades and the cruiser's requirements |
| Manor, Citadel, Grande Parlour, solid wall, rock road | Servant |
| Laboratory | Grande Parlour |
| Academy, University | Architect, Citadel |
| Offensive walls, paved roads | Architect |
| Bridge, truck | Servant, Laboratory |
| Land mine | Architect, Academy, research at the Laboratory |
| Barge | Architect, research at the Laboratory |
| Cruiser, scout drone, attack drone | Architect, truck and barge, University, research at the Laboratory |
| Spells: Clairvoyance, Fear, Mind Blast, Mind Shield | Psychic, research at the University |
| Spell: Command Voice | Psionic, research at the University |
| Bio-upgrades (all five) | research at the Laboratory |

### Obblinox
| to get | needs |
|---|---|
| Worker, Biker (mercenary) | Mead Hall |
| Engineer | 4 Workers, Garage; train one there |
| Veteran | Worker trained at a Military Base |
| Captain | 3 Veterans, Garage; train one at the Military Base |
| Agent | a Captain; train a Worker at the Military Base |
| Spy | 4 Agents, Garage, research at the Military Base; train one |
| Sorcerer | Military Base; train a Worker at a Cathedral |
| Warlock | 5 Sorcerers, research at the Cathedral; train one there |
| Colossus | Captain with all five bio-upgrades and the cruiser's requirements |
| Dormitory, Stronghold, Mead Hall, solid wall, paved and rock roads | Worker |
| Garage | Worker, Mead Hall |
| Military Base | Worker, Mead Hall, Stronghold |
| Cathedral | Engineer, Stronghold, research at the Garage |
| Offensive walls | Engineer |
| Paved roads | Worker |
| Bridge, truck | Worker, Garage |
| Land mines | Engineer, Military Base |
| Barge | Engineer, research at the Garage |
| Cruiser, scout drone, attack drone | Engineer, truck, research at the Garage |
| Spells: Fiery Bolt, Crumble | Sorcerer, research at the Cathedral |
| Spells: Blood Boil, Phantasm | Warlock, research at the Cathedral |
| Bio-upgrades | Stealth: an Engineer. Resilience: a Garage. Strength, Vision, Speed: research at the Garage |

### Eaggra
| to get | needs |
|---|---|
| Scrub | Watering Hole |
| Artisan | 3 Scrubs, Plant; train one there |
| Weed (mercenary) | Watering Hole, Garrison |
| Squire | Plantation; train a Scrub at a Garrison |
| Knight | 5 Squires, research at the Garrison; train one there |
| Scout | Scrub trained at a Garrison |
| Ranger | 4 Scouts; train one at the Garrison |
| Druid | Scrub trained at a Conservatory |
| Arch Druid | 4 Druids, research at the Conservatory; train one there |
| Grenadier | Artisan with all five bio-upgrades and the cruiser's requirements |
| Greenhouse, Plantation, Watering Hole, Plant, walls, roads | Scrub |
| Garrison | Artisan |
| Conservatory | Artisan, Plantation |
| Bridge | Plantation (help: 2 Scrubs and a Plant) |
| Land mines | Artisan |
| Truck | 2 Scrubs |
| Barge | Artisan, Plantation (help: Artisan and Plant) |
| Cruiser, scout drone, attack drone | Artisan, research at the Plant |
| Spells: Land Vision, Ground Friend, Regenerative Touch, Tree Growth | Druid, research at the Conservatory |
| Spells: Meteor Storm, Nature's Voice | Arch Druid, research at the Conservatory |
| Bio-upgrades | Strength, Speed: a Plant. Stealth, Vision, Resilience: research at the Plant |

### Shama'Li
| to get | needs |
|---|---|
| Initiate | Hostel |
| Designer | 4 Initiates, Guild House; train one there |
| Cavalier (mercenary) | Hostel, Temple |
| Defender | research at a Temple; train an Initiate at an Outpost |
| Templar | 4 Defenders, research at the Outpost; train one there |
| Disciple | Initiate trained at an Outpost |
| Grand Master | 4 Disciples, research at the Outpost; train one there |
| Shaman | Initiate trained at a Temple |
| Guru | 4 Shamans; train one at the Temple. Always 4 Shamans per Guru |
| Elemental | Guru with all five bio-upgrades and the cruiser's requirements |
| Shelter, Sanctuary, Hostel, Temple, walls, rock roads | Initiate |
| Guild House | Sanctuary, Hostel, Temple |
| Outpost | Shaman, Initiate |
| Paved roads, truck | Designer |
| Bridge | Initiate, research at the Guild House |
| Land mine | Designer, research at the Outpost |
| Barge | Designer, Outpost, research at the Guild House |
| Cruiser, scout drone, attack drone | a barge, and an Insight spell cast |
| Spells: Seer | Temple. Healing: Shaman. Insight: Guru (the caster dies; builds a Temple, Guild House or Outpost at once) |
| Spells: Vision Quest (Shaman), Summoning (Guru) | research at the Temple |
| Bio-upgrades | Outpost, research at the Guild House |

## Units [bars][help]
Help pages 25-35 show four units each (in race order Tha'Roon, Obblinox, Eaggra, Shama'Li) with
five bars: hit points, melee damage, ranged damage, attack range, speed. The table gives the bar
lengths in pixels as drawn; the scale is not printed, so these are relative values until checked
in-game (open). Speed bars come in steps of 6 pixels (2, 8, ..., 38): speed levels 1-7, which
fits the help's road rule (+1 on rock roads to at most 9, +2 on paved roads to at most 10). An
attack range bar of 2 with no ranged damage means melee only.

| class | unit | HP | melee | ranged | range | speed level |
|---|---|---|---|---|---|---|
| Leader | Minister | 31 | 8 | 6 | 21 | 5 |
| Leader | War General | 32 | 14 | 10 | 15 | 5 |
| Leader | Prime Maker | 38 | 4 | 12 | 23 | 5 |
| Leader | Shadow Dancer | 38 | 17 | 0 | 2 | 6 |
| Worker | Servant | 6 | 1 | 0 | 2 | 4 |
| Worker | Worker | 12 | 2 | 0 | 2 | 5 |
| Worker | Scrub | 8 | 2 | 0 | 2 | 5 |
| Worker | Initiate | 8 | 5 | 0 | 2 | 4 |
| Adv. worker | Architect | 6 | 5 | 0 | 2 | 5 |
| Adv. worker | Engineer | 12 | 7 | 0 | 2 | 5 |
| Adv. worker | Artisan | 10 | 7 | 0 | 2 | 6 |
| Adv. worker | Designer | 8 | 7 | 0 | 2 | 5 |
| Warrior | Executioner | 20 | 10 | 10 | 19 | 5 |
| Warrior | Veteran | 22 | 14 | 9 | 17 | 3 |
| Warrior | Squire | 16 | 4 | 4 | 19 | 3 |
| Warrior | Defender | 16 | 19 | 2 | 15 | 4 |
| Adv. warrior | Destroyer | 22 | 12 | 14 | 19 | 4 |
| Adv. warrior | Captain | 26 | 18 | 11 | 17 | 5 |
| Adv. warrior | Knight | 22 | 8 | 4 | 21 | 4 |
| Adv. warrior | Templar | 20 | 24 | 4 | 17 | 4 |
| Scout | Rogue | 8 | 4 | 14 | 23 | 5 |
| Scout | Agent | 16 | 8 | 11 | 19 | 4 |
| Scout | Scout | 12 | 5 | 14 | 25 | 5 |
| Scout | Disciple | 14 | 10 | 10 | 17 | 6 |
| Adv. scout | Assassin | 12 | 11 | 18 | 25 | 6 |
| Adv. scout | Spy | 18 | 10 | 12 | 21 | 6 |
| Adv. scout | Ranger | 14 | 7 | 24 | 25 | 6 |
| Adv. scout | Grand Master | 18 | 10 | 12 | 21 | 6 |
| Mage | Psychic | 10 | 1 | 0 | 2 | 2 |
| Mage | Sorcerer | 14 | 9 | 0 | 2 | 3 |
| Mage | Druid | 8 | 4 | 0 | 2 | 1 |
| Mage | Shaman | 6 | 1 | 1 | 21 | 2 |
| Adv. mage | Psionic | 12 | 2 | 0 | 2 | 2 |
| Adv. mage | Warlock | 16 | 9 | 0 | 2 | 4 |
| Adv. mage | Arch Druid | 10 | 8 | 0 | 2 | 2 |
| Adv. mage | Guru | 8 | 5 | 5 | 25 | 2 |
| Mercenary | Rover | 16 | 9 | 0 | 2 | 7 |
| Mercenary | Biker | 18 | 8 | 0 | 2 | 7 |
| Mercenary | Weed | 14 | 7 | 0 | 2 | 5 |
| Mercenary | Cavalier | 14 | 15 | 0 | 2 | 7 |
| War machine | Jump Troop | 22 | 13 | 22 | 27 | 7 |
| War machine | Colossus | 32 | 23 | 17 | 15 | 4 |
| War machine | Grenadier | 18 | 0 | 38 | 38 | 1 |
| War machine | Elemental | 36 | 27 | 0 | 2 | 5 |

Stealth levels, from the help and chart: Masked: Minister, Captain, Psionic, Weed. Disguised:
Rogue, Agent, Scout, Disciple. Hidden: Shadow Dancer, Assassin, Spy, Grand Master. Invisible:
Ranger.

Other unit facts [help]:
- Visual range has three levels: short (workers, mercenaries), normal (warriors, most units),
  long (scouts, buildings, vehicles).
- Attack range has three kinds: hand-to-hand, short, long.
- Rate of fire: slow (scouts, spells), average, fast (some short-range weapons, most melee). The
  slowest is a little over half the speed of the fastest. Melee units never pause; ranged units
  pause after each shot and again briefly when ordered to move.
- Carrying: at most 2 items. Workers carry 2; others carry 1, or 2 with the Strength upgrade.
  The Eaggra leader and the Eaggra hero Tywald carry 2.
- Way points: 2 to 4 by rank (workers 2, clan leaders 4); a last way point on the unit itself
  makes a patrol.
- Formations: an advanced scout or advanced warrior can hold 3 other units in formation, a clan
  leader 2.
- Advanced units can be downgraded back to workers at a technical facility, for free.
- Spell casters regenerate spell points at about 1 point per 5 seconds and enter play with half
  their maximum.

## Combat [help]
- Base chance to hit: 70 % for every unit.
- Modifiers: target moving -10 %, target stealthed -10 %, target is a building +10 %, attacker
  in a forest -10 %, range 4 or more -10 %, close combat +10 %.
- Damage per hit is reduced by the target's armour, but never below 1.
  WW.EXE's hit routine (0x45c3cc) says more:
  - **Chance to hit:** starts at 70 % (by the difficulty option), +10 in melee, -10 beyond 4
    squares, plus the attacker's melee aim or less its ranged aim, -10 against a moving unit, -10
    for one kind of ground under the target (not yet matched to ours), +10 against a building.
  - **Damage:** a roll of low + 1 .. high plus the bonus, from the attack's own three numbers in
    the unit table; +5 for a unit field not yet known, +7 on ranged hits when carrying Explosive
    Rounds (item 9; the Weapons Box, item 11, does nothing). The target's armour comes off for
    units only, not vehicles or buildings. The damage routine (0x45aa4c) keeps a hit at 1 or more,
    as the help says. Spells add to this: Blood Boil +10 and +3 armour, Vision Quest +6 and +30 to
    hit (docs/formats.md).
  - **Workers' blows count double against buildings and walls.**
- **Clouds** (WW.EXE 0x4478be, 0x45dc20, 0x473c08, 0x45d90c, 0x45dd00, 0x430380, 0x4304d4; read
  2026-12-25, which corrects what stood here: "every fourth frame" and "every unit" were another
  branch, 0x430a5f, that map clouds never reach). The loader turns a map's Ruin Smoke and Retch
  Cloud into objects of their own class (8): the target search (0x471f48) takes only buildings,
  units and vehicles, so nothing goes for a cloud, and they are not on the squares units are
  looked up by. Each starts off, drawn with the same faint bit as a hidden unit, for 160-1600
  game steps, then turns on and off every 16-160 steps. Idle, 21 steps in a hundred it sets off
  for a square up to 9 away each way, kept within 10 of where the map put it. It does no harm
  while it drifts or is off. On and still, one step in ten: the Ruin Smoke hurts the building,
  or else the vehicle, on each of the 36 squares from 2 before it to 3 after, each way (a
  building once for every one of its squares there, so a big one loses several rolls at a time);
  the Retch Cloud hurts each unit on those squares. 2-7, Ruin Smoke's roll for both, straight off
  the hit points, whoever's. On 11 of the 28 campaign maps. Filmed in the original
  (2026-12-25, a stock map): once it has a spot it flies straight there without stopping, half a
  square every two steps (about 3.75 squares a second), over any ground, the void included, then
  rests. Ours does the same (a square in 8 of our steps); whether a person can order an attack on a
  cloud was not found (ours: no).
- **The creatures' own doings** (WW.EXE 0x477e7c, the handler of player 0, once a game step;
  read 2026-12-25, with a player's account of the original):
  - *Wandering* (0x473f64), a square at a time, with no leash, never onto or off a building's
    ground. The Bonca, the Foul Fess, the Ionic Brakus and a Snipethorn that is in a group: one
    step in a hundred, to a random neighbour. The Bonca Fledgling and a Snipethorn alone: 95 steps
    in a hundred, 85 times in a hundred of those straight on, else a random neighbour. The
    Countenance, the Slinck Weed and the Rubble Fiend do not wander.
  - *Looking for a fight*: the Foul Fess, the Ionic Brakus, the Snipethorn, and the Slinck Weed
    and Rubble Fiend once they are up. The loader gives the Bonca and the Dinge Vermin the flag
    (unit +0x23 bit 0x100) that turns the search off, and the handler does nothing for the
    Countenance: these three only strike back. The Fledgling's search refuses units (0x471f48)
    and takes buildings and vehicles. Our range is the units' (the weapon's + 3; for the
    Fledgling its sight if that is more), looked at each half second; 0x472690 was not read again.
  - *Lying low*: the Slinck Weed gets up for a person's unit within 1 square, the Rubble Fiend
    within 3 (0x4746e4), or when struck. Once up a Weed walks to its victims and stays up
    [seen, 2026-12-25, The Thieves Corridor: a Biker beside it killed in about 7 s, then some
    five squares walked to the next Biker and that killed; then five minutes standing and
    turning with units two squares off in a building]. It never lies down again: lying low is a flag on the
    object (+0x23 bit 0x10000) that only the map loader sets (0x447058, for types 7 and 10);
    every other place that touches it clears it [code, the whole program searched, 2026-12-31].
    Ours stays up too.
  - *The Fledgling's scream* (0x45c9f2, 0x438b40, 0x438cb8): a blow at it that does not kill,
    landed or not, makes it stand for 80 steps (5 s) with its attacker as its target; each step
    every idle Bonca within 12 squares each way is sent at that attacker. At the end, or when
    the Fledgling dies, the Boncas still on their way are called off. Its sound (0x80020089) the
    original starts again whenever it has ended; ours plays it once a scream.
  - *The Dinge Vermin* (0x47808d, 0x4951e4, 0x477cf0, 0x4775dc, 0x47796c): with nothing to do
    it picks the nearest standing Courthouse (role 0) of a side that is not a computer's,
    anywhere on the map, and remembers the square it stands on. Beside the building it takes
    100-199 resources (no more than the side has) as a bag in its hand, walks back and puts the
    bag down, then goes again from there. The bags do not merge: each lies on the nearest free
    square. Killed on the way, it drops the bag. The older picker (0x47786c, "Using old dinge
    vermin code") is not called. Ours: with Computers Fight on, the computers' Courthouses too.
  - *The Ionic Brakus* (list 0x4b4800, distance 0x43e7bc = the larger of dx and dy, to the
    nearest one, anybody's): a Rover, Biker, Jump Troop, Colossus or Grenadier (types 15, 25,
    67-69; a fixed list) within 2 squares has its whole update skipped (0x4394f5): it neither
    moves nor fights nor answers; at 3-5 squares a field of it is forced to its floor (taken as
    the speed: ours walks at its slowest). A vehicle of any kind 1 or 2 squares off does not move
    (0x43e9db), but the end of its step, where a vehicle with a target looks for it in range and strikes (0x43f0ef, 0x43df30), still runs: held, it can fight what is in reach (read 2026-12-26, not seen in the running game; ours had it do nothing until then), at 3-5 it moves one step in six; on the
    Brakus's own square nothing happens to it. The ring (RES.001 273, four frames, one every two
    steps) is drawn on the Brakus and on each engine it slows or holds. On Tha'Roon 1 the
    player's Rover starts three squares from one.
  - *The Mondra Harth*: the loader makes a map's Mondra Harth (unit type 6) the vehicle of that
    name (class 3 type 5, 0x44732c). A vehicle's hit points are kept in a byte (0x446f81), so its
    400 start as 144 (36 %; the other vehicles' fit). The target search is not run for vehicles
    and looks at none, so it starts no fight and nobody starts one with it unbidden; struck, it
    strikes back (0x45bac8). Ours: nobody can get into one.
  - *What they leave* (0x45a6de): a Bonca 400-599 resources, an Ionic Brakus 600-999, as a bag on
    the square it dies on.
  - Not found: what the search's message (0x48a684, number 1) does beyond sending the creature at
    its target; where the latch 0x800000 it sets is cleared.
  - *The Countenance's pictures* (its set, RES.001 30: eight, a yellow growth swelling into a
    face) [seen]: alive it shows the full face, one unchanging picture (2026-12-26, Maze of
    Ruin, units 7 to 13 squares away; 2026-12-31, Lowland Peaks, while a Rogue shot it from
    about 8 squares for half a minute). Killed, it sinks back into the growth: the other seven
    pictures from the face down to the smallest, about a quarter second each (seven in 1.8 s,
    recorded at 5 pictures a second), and then nothing is left on the ground. Ours the same
    since 2026-12-31 (8 steps a picture). Not seen: whether it strikes back at a unit beside
    it (the Rogue out of its reach lost nothing).
- **Idle units** turn to a random facing now and then (25 in 1000 each fourth frame; the same
  routine). The Bonca's wandering is the creatures' handler's (above).
- **Who picks fights on their own** (WW.EXE 0x471f48, the target search's filter): a unit takes a
  target by itself only when it or the target is on a human side, or it is of side 9 or 11. As a
  game starts each side's flag byte is set from its player type (0x41f4e8): 4 human, 8 computer,
  0x10 neither. So creatures go only for the human's units, and computer sides never start fights
  with each other on their own: their attacks come from orders (tasks, waves, triggers).
  Units owned by nobody are never picked either: the filter skips owner 0, so nobody takes on a
  creature unbidden (an Initiate left beside a Bonca did not, seen). Our computer player's home
  defence likewise counts a creature only when it is after one of its units.
- Ours, an option (Computers Fight, off at first; never in a network game): with it on the filter
  lets every side through, so computer sides' units and creatures also take each other on when one
  comes within reach. Allies and creatures as targets are as before (nobody takes a creature on
  unbidden). Asked for by a player, 2026-12.
- **The Bonca wanders** [seen, 2026-12-07, the creature test map]: it moved about within a few
  squares every few seconds, came up beside an idle Initiate, stood there about 40 seconds and went
  off, leaving it at full health. The code for it is under "The creatures' own doings" above.
- **The Slinck Weed bites and does not follow** [seen, 2026-12-07, the creature test map with c10]:
  an Initiate ordered to the square beside one died in about 6 s; a Cavalier sent beside it, hurt,
  then ordered 20 squares away, was not followed. The engine keeps the Countenance (speed 0)
  rooted too (assumed). The Countenance holds two squares by two, the square it stands on the
  top left one, as a vehicle does [code: 0x424fa8, 0x447058 lays it by 0x43b77c, 0x42bfb4
  frees its three other squares; ours since 2026-12-31. On Maze of Ruin each of the two looked
  at has those squares free, and one fills a corridor two squares wide, which is what stopped
  the walk on 2026-12-26], and paths count each square beside a rooted creature as 10 squares of
  walking (ours). The Snipethorn walks (the handler above).
- **Offensive walls and paths** (ours, not looked for in WW.EXE): a path counts each square of
  another side's offensive wall as 20 squares of walking, so units go round a line of them when
  there is a way.
  - **Difficulty:** two percentage tables, one for the human's attacks and one for everyone
    else's; both are 0 at the default difficulty.
- Units cannot fire through walls or buildings; they path around to attack.
- Workers damage buildings and walls quickly.
- Offensive walls damage units that pass through them.
- Units with ranged attacks move into range by themselves when ordered to attack.
- Battle Cry (clan leader; costs all 5000 influence, so influence must be full): for 30 seconds
  all trainable units heal 10 life, get +2 damage, +1 rate-of-fire level, +1 speed, -10 % to
  hit, and cannot cast spells.

## Movement and terrain [help]
- Forest: -1 speed (except Eaggra), units inside cannot be seen from outside and see less; their
  stealth drops while inside; -10 % to hit.
- Rock road +1 speed (max 9), paved road +2 (max 10).
- Rock, water, chasms, buildings and other units block movement. Mined-out forest or rock is
  rough and slows units. Ruins slow by forcing detours.
- A destroyed vehicle unloads first; riders with no square to stand on die with it [code: WW.EXE
  0x45a7f4, 0x43d234]. A vehicle emptied by Unload is nobody's.
- Wrecks [code: WW.EXE 0x436568, 0x43c0ac, 0x45a7f4, 0x42edd0, 0x43f964; seen: Eaggra 1, a
  Scrub's truck, twice]. A vehicle's object has a state byte: 1 someone aboard, 2 empty, 9 a
  wreck, 0x14 just laid down. Making one: when the maker stands within two squares of the spot
  the price is paid and the vehicle is put there with 0 hit points, nobody's, state 0x14 (seen:
  the wreck picture appears and 850 goes as the Scrub arrives, not at the order). The maker
  works; 11-13 s later the picture is the whole truck and its bar in the panel is a sliver. The
  repair routine is what does it: a stroke on a vehicle with 0 hit points sets state 2 and adds
  the stroke's points, and strokes go on until it is full. A lost vehicle (0x45a7f4) is not
  taken off the map: state 9, nobody's, 0 hit points, so a worker's Repair makes it whole again
  the same way. The routine that lays a vehicle down marks two squares by two as taken, and the
  placing cursor is a box of 48 pixels (two squares of 24). Read from the running game's grid
  (0x4f1f28: a word a square, the low 11 bits the object on it), 2026-12-24, on Maze of Ruin and
  Circle of Four: a Truck holds two squares by two, the square it stands on the top left one, at
  rest and at every step of a drive (never more than four), and it steps a square at a time,
  diagonally too. Sent to a square it went there (that square its top left). Sent to a square in
  the ruins it stopped where the square below the next one west was ruin, though the next one
  west itself was free: all four are tested. A unit is put aboard by selecting it and
  left-clicking the vehicle (the help says so; a right-click or Move does not do it). Ours: the
  Truck and the Cruiser the same, and a Truck sent where it does not fit goes to the nearest
  place it does, which can be nearer than where the game's stopped (it gave up at 89,102 where
  ours goes on to 85,99). The Barge and the Ferry hold two by two as well (ours since 2026-12-27 and 2026-12-29): 0x43c0ac gives every vehicle it makes size 2, and at rest on Circle of Four the vehicle of type 82 held (95,32)-(96,33) and the Ferry (14,90)-(15,91) [seen in the grid]. A Barge is laid where two or three of its four squares are water (0x43cae4, mode -5: the stand test 0x425568 takes that mode as a boat's, a square of type 30), so across the shore; read earlier as "land". Under way it fits where at least two of the four are water, and the others hold no unit, building, crystal, rock or ridge; no other vehicle on any of them [code]. A Ferry needs all four, and its stand test does not ask for water: on Confluence one docks with three of its squares on the shore. Ours: both so. The work before a wreck is whole is half
  the vehicle's time entry in ticks [code: 0x436846; the record's byte 16, read so far as a
  speed, is an entry of the work times at 0x4b269e]: Truck 600, Barge 480, Cruiser 840. The
  Truck's was seen as 11-13 s, so a tick is a fiftieth of a second: 12 s, 9.6 s, 16.8 s (the
  Barge and Cruiser not timed). A repair stroke on a vehicle is a building's: the race's price
  (2, 1, 1, 2 at 0x4b6292, paid before the points, 0x42eeb0) for 2 points (0x42f0fd), and the
  next stroke after the swing and max(1, time / 2 / hit points) ticks (0x42e9c8): 4 a Truck, 2 a
  Barge, 8 a Cruiser, 5 a Ferry [code, not timed]. A wreck being repaired after a loss is whole
  at the first stroke without the 12 s. The maker called away: the half-made vehicle stays as it was laid (state 0x14, no life,
  nobody's), and any worker's Repair stroke makes it whole, since the stroke (0x42edd0) sets
  state 2 on a vehicle without life whatever its state was [code; not seen in the running
  game]. Ours the same (simtest).
- Vehicles move only with at least one unit aboard; each holds up to 4 units, all of one race;
  any race may use any race's vehicle. Ferries are pre-placed and cost 100 resources per trip;
  units leave a ferry by themselves when it docks. The Ferry sails between its two docks all game,
  lying 0x70 steps at each, and takes no orders [code: docs/formats.md, Vehicles]. Assumed: the
  100 is paid on boarding (a unit whose side has less does not get in); a unit sent to a Ferry
  under way waits for it to dock, and gets in only while it lies there (one who got in as it
  came in was put out again at the same dock); when its map frame gives a way with no dock on
  it, the docks decide (Shama'Li 3). It docks when the square just ahead of its four, on its
  top left square's line, holds the dock: one square short of it sailing north or west, two
  sailing south or east [code: 0x43e314]. When it does not fit ahead, or somebody stands on
  one of the four squares ahead, it turns round and lies its 0x70 steps where it is [code;
  not seen], so units standing on the shore squares it docks on keep it out. Ours the same; a
  Ferry a map gives to a side (one on Confluence, player 2's) is nobody's in ours like the rest.
  Circle of Four's first Ferry starts at 14,89 by the map's record and was seen holding
  (14,90)-(15,91) in the game at a moment not noted: no difference, it sails north and south
  along x 14 (in ours between about 14,82 and 14,99) and passes that square.
- Bridges and other contested structures are held by the strongest force nearby.

## Economy [help]
- Resources are mined by workers from forests (steady yield) and rock crystals (random yield,
  sometimes higher) and carried to a courthouse, two loads at a time. Mined ground becomes
  rough.
- Bio-slag (dropped when a bio-upgraded unit dies) and treasure add resources; treasure is worth
  the most.
- A stealthed unit entering an enemy courthouse steals resources.
- Inns attract units now and then; an arriving unit is a worker 60 %, a mercenary 30 %, a hero
  10 % (when the scenario allows heroes). The leader can bias inns towards one kind (F9-F12);
  heroes stay rare. More inns, more arrivals. Heroes mostly also need a minimum influence.
- Rescued units join for free; hired units cost resources (or influence for heroes).
- Buildings are repaired by workers; several workers repair faster. Units are healed inside a
  technical facility (not mercenaries).

## Research [help]
- Done in war colleges, arcaneries and technical facilities, by a unit trained in that kind of
  building. The result is random: research is general, and one of the open advances in that
  building becomes available to the clan. Once found, an advance stays for the scenario.
- Costs 2000 influence plus 1000-2000 resources, depending on the race (exact amounts open).
- Bio-upgrades (bought per unit at the technical facility once researched; not for heroes and
  mercenaries; the same for all races): Strength +3 damage and 2 carried items; Stealth +1
  stealth level (or Masked); Vision +1 visual range and sees stealthed units as normal; Speed +1;
  Resilience +1 armour, regenerates at half the technical facility's healing rate, -1 speed.

## Influence [help]
- A gauge from 0 to 5000 on the leader's flag.
- Rises for every kill of something not of the clan; some heroes add a one-off amount; the leader
  can turn 1000 resources into 1000 influence.
- Falls by 2000 per research, 5000 per Battle Cry, and by a lost unit's maximum life whenever one
  of the clan's units dies.
- Below certain levels research and Battle Cry are not available (thresholds open).

## Stealth [help]
Five levels: Normal; Masked (not on the enemy minimap); Disguised (looks like the enemy's own
unit, but on the minimap); Hidden (translucent, not on the minimap); Invisible (not seen at all).
A stealthed unit looks normal to enemies of the same or higher stealth level; leaders and units
with the Vision upgrade see everything. After attacking, a unit is Normal until some time after
its last attack.

## Spells [help]
Spells belong to one race. Research makes a spell available; each caster must then learn it
before casting. Casting out of range makes the caster walk into range first.

| race | spell | effect |
|---|---|---|
| Tha'Roon | Clairvoyance | reveals a large area out of the fog for a short time |
| | Fear | up to 4 units in range (friend or foe) flee from the caster for a short time |
| | Mind Blast | damages one living target in sight; armour does not help |
| | Mind Shield | makes one object invisible to enemies, medium range and duration; ends if it attacks |
| | Command Voice (adv.) | an enemy unit within 3 squares joins the clan; the caster is stunned briefly |
| Obblinox | Fiery Bolt | damages all living things near the caster |
| | Crumble | damages vehicles, walls, buildings and bridges within medium range; not living things |
| | Blood Boil (adv.) | one touched unit gets more armour, speed and damage and double rate of fire; it dies when the spell runs out |
| | Phantasm (adv.) | creates a controllable illusion of a local creature; does no damage |
| Eaggra | Land Vision | long sight through the fog for a short time |
| | Ground Friend | target unit or vehicle crosses any terrain |
| | Regenerative Touch | touched unit regenerates at the clan's Plant rate |
| | Tree Growth | grows permanent forest on clear ground near the caster |
| | Meteor Storm (adv.) | damages everything living in a large random area near the caster |
| | Nature's Voice (adv.) | a touched creature joins the clan until killed or driven off |
| Shama'Li | Seer | reveals a large area and removes illusions there |
| | Healing | heals one injured unit in sight until healed or the caster runs out |
| | Vision Quest | target regenerates fully, gains attack, range, sight, speed, sees stealth; dispels illusions in sight |
| | Insight (adv.) | lets the clan instantly build a Temple, Guild House or Outpost; the caster dies |
| | Summoning (adv.) | summons a random local creature to serve the clan |

Engine, assumed for spells (the rest is WW.EXE's, docs/formats.md):
- Self-cast spells (Fear, Phantasm, Land Vision, Insight, Summoning) act at the caster's square;
  Phantasm and Summoning put the creature on the nearest free square.
- Speed points: +2 of WW.EXE's is one of our speed levels (a rock road's worth).
- Tree Growth also regrows a square the engine mined bare (our mining does not thin the forest
  frame by frame as the game does).
- Mind Shield is cast on units only; a shielded unit is drawn as Invisible to the others.
- Computer players cast Meteor Storm (where it misses their own), Vision Quest on themselves and
  Summoning near enemies; they do not learn Insight or Blood Boil.

## Open
- Bar scale: hit points, damage and range in game units (measure a few units in-game).
- Hire, training and research prices; build, training and research times.
- Influence thresholds for research and Battle Cry.
- Inn arrival rate; crystal yields; healing and regeneration rates; spell costs, ranges and
  durations.
- AI behaviour.

## Next to the target: always melee

Seen in the original (AAE Unit Test, a computer Eaggra Grenadier): an Initiate ordered onto the
Grenadier stood beside it and hit it for about 90 s until it died, and its own health never moved.
The Grenadier (melee 0-0, ranged 5-50 + 6, range 15) did not fire at it either while it walked up
from 6 squares. So a unit next to its target uses its melee attack, even with none: the Grenadier
can do nothing up close. The engine did the same only for units with a melee attack; now for all.
Not yet known: whether the Grenadier fires at a unit that stays out of its reach without
attacking it (it did not in 10 s at 6 squares).

## Land mines, bridges, paved roads (engine, assumed beyond WW.EXE's rules in docs/formats.md)
- A mine is laid on the square clicked once the worker stands on it (the game lays it on the
  square the worker faces); time twice a wall piece's, a bridge piece three times (the game's time
  entries 4, 5 and 3).
- A bridge's end frames: 0 and 3 taken as the north and west ends, 2 and 5 the south and east.
  The worker stands within 2 squares of the block, then steps onto each piece for the next.
- Bridges are not yet damaged by attacks (their 50 hit points are set); Crumbling's hit on them
  is not wired either.
- Enemy mines are drawn only where Clairvoyance, Seer, Land Vision or Vision Quest find them.

## Drones (engine; WW.EXE's rules in docs/formats.md)
- Flying speed: a square every 4 steps (WW.EXE moves one every second update; the rate of updates
  was not found). Take-off: 2 frames every 2 steps.
- The scout's zig-zag: waypoints a third and two thirds of the way, a quarter of the distance off
  to either side. The shape is our guess; WW.EXE only says three waypoints.
- Scout fuel: 120 steps, WW.EXE's value at the usual game speed.
- A building in the blast is hit once (half a roll), plus a full roll if the drone's square is
  one of its own; whether WW.EXE hits it once per square was not checked.
- A drone in the air can't be selected or given orders again; WW.EXE's rule for that not found.
- Map-placed drones (class 8 objects) are not loaded yet; the computer players don't build drones.

## Computer players over water, and drones (ours; WW.EXE's computer not read for these)
- With no enemy on its own land it makes up to two barges at its nearest shore, loads idle
  fighters four at a time, lands them at the nearest shore of the enemy's land a barge can reach,
  and goes back for more. Those landed fight on as a wave. Barges it already has are used.
- What a barge needs (advanced worker, research, building) it waits for: it trains the advanced
  worker, but does not hunt creatures for the influence research costs.
- It makes an attack drone when it has the discovery and 6000 to spare, and sends it at the
  nearest enemy within 48 squares. It lays no mines or bridges and makes no scout drones.

## Keys (the help's "Play Selections" page; engine status)
- In: F1 help; Shift + number keeps a group, the number selects it and centres on it; Home the
  leader, End the last fight; Backspace selects every unit of yours on the screen; + and - the
  game speed ("Faster", "Slower", the words seen in the game); < and > the music track; Enter
  the message line.
- The cheats, by WW.EXE's own test (a line starting with "!", hashed): `!golden boy` 5000
  resources (and 5000 on the income count), `!the sun also rises` the map shown or hidden again,
  `!i am the bishop of battle` wins the mission, `!the great pumpkin` the campaign, and three
  whose phrases we know only as hashes besides "pump an ahrn" (influence 5000), "on a mission
  from gawd" (building, training and research at once) and "oh come all ye faithful" (the Inns
  fill fast). The toggles say "Enabled A Cheat." / "Disabled A Cheat.". Left out: the debug
  line, the CD tray and the Boncas' other picture. Typing the letters without the message line
  no longer does anything.
- F9-F12: the Inns' recruiting package (Normal, War, Balanced, Hero), also on the leader's bar.
- ALT + right click: way points (WW.EXE's "rubber band"), at most 4 for a leader or scouts, 3 for
  fighters, mages, heroes and vehicles, 2 for workers; the list goes off when full or with a click
  without ALT. Ending on a selected unit makes it a patrol: each unit's last point is its own
  square and it goes round for ever. Refused with the game's messages: more than four units,
  units moving, a leg over 50 squares, wrong types (ours: drones and creatures; the original's
  list was not read). Ours: the small boxes that mark the points set so far; a patrol waits
  while its unit fights and then goes on; Stop or any other order ends it.
- CTRL + right click on the ground, or "Group move" on the bar: the selection moves keeping its
  shape round the unit nearest the place (or the one whose bar it was). Only with a leader,
  advanced scout or advanced warrior selected: 3 units for a leader, 4 for each of the others,
  the rest leave the selection ("%d units allowed / %d current"). Without one, CTRL + right click
  is a plain move.
- SPACE + right click on an enemy: the attack hand to hand (range taken as 1, WW.EXE).
- The unit's numbers: hold the right button on the selected unit's picture in the sidebar
  (x 531-585, y 302-372), one own unit or vehicle selected: Melee Dmg, Range Dmg, Armor, Special
  and for units Stealth and HitPoints, in the game's words and places (WW.EXE; the panel is the
  sidebar kit's frame 21). The damage word leaves out carried items' bonuses.
- "[" or the mug button: the Inn list (who waits in your Inns, by rank, or "No units.") over the
  minimap while held; "]" or the tools button: the projects (training, research, upgrades,
  vehicles and buildings under way, with a bar). The lists' line pitch, the bar's place and which
  jobs count as projects are ours (WW.EXE: timers of kinds 5 and 11-14).
- Ours: F5 quick save, F8 quick load.
  Pause or Tab: the tactical pause - the game waits ("Paused" in the view's corner) while units
  can still be selected and given orders.
- Ctrl + right click on a selected unit: its bar with only the commands every selected unit has
  (help: "brings up shared icons by units in party"; which commands the original keeps is not
  checked).
- The original orders with the left button (left click on the ground moves the selected units, a
  right click on empty ground unselects, ALT / CTRL / SPACE + left click for the above); the
  engine orders with the right button. Not decided.
- Names and the Hall's two boxes are in (see docs/formats.md, Hall of Heroes): a name typed for
  the unit shown, the instructions box when choosing begins, and "Did you select units?" before
  missions 2-7. Ours: Enter on the instructions box goes on to the briefing as well (the original
  takes clicks only), and Enter or Y answers Yes, Escape or N answers No; the Yes and No sounds
  (the Accept and Back sounds) are assumed. Only letters and spaces go into a name, as in the
  original; the width test is taken to be the name's width plus the new letter's under 96.

## The race menu's built-in scenarios, ideology and credits (engine status)
- In, by WW.EXE's rules (docs/formats.md): "Load a built-in scenario" gives the race's three in
  turn and goes straight to the briefing; "View ideology" with its two pages; "View credits"
  (also on the main menu) with the rising text and the closing picture's captions.
- Ours or assumed: Escape leaves the credits at once (the original was only tried with clicks);
  Enter and Space count as a click there; the arrow keys turn the ideology's pages and Escape or
  Enter close it; a lost built-in scenario goes back to the race menu like a won one (only the
  win was seen); a built-in scenario has no mission restrictions and no heroes at the Inn (the
  code's tests name missions 1-7; not checked for these maps); the registry's "Scenario
  Victories" value is not kept.

## Scenario setup (engine; ours, with the wizard's choices from docs/formats.md)
- Accept on the scenario list opens the setup: the title, the description, and a line for each
  slot the scenario opens. A click on a slot's player turns it: You, Computer, Closed (a
  computer's slot: Computer, Closed); a click on its race: Map Default, then the four races.
  Play needs you in a slot and a computer opponent, as in the original.
- As the original: a closed slot's units, buildings and vehicles are not on the map; a chosen
  race turns the slot's units and buildings into that race's; you may take any slot a person may
  take (so the engine's player is no longer always player 1; Make Way's player 1 is the
  computer's and you start as player 2).
- Ours: a slot meant for another person starts as the computer's (the original leaves it Open,
  for the network) and may be the computer's; slots the scenario closes are not shown; walls of
  a closed player stay (not checked); no "Show Me" filter. A saved game keeps the setup.
- A map started from the command line takes the first slot a person may take and the
  scenario's own races; slots the scenario closes are dropped there too (assumed the same as a
  slot closed in the wizard).

## Sounds (engine status; the calls are in docs/formats.md)
- As WW.EXE: the blow, hurt and fall voices, the alarm for something of yours hit out of view,
  the riders', vehicles' and drones' lasting sounds, the job-done, building-begun, joined, item
  and no-mana sounds, the interface click and the menus' button sounds.
- Assumed or ours: a miner's stroke sounds every 24 steps (the original's is a step of its work
  animation, not measured); a rider or vehicle counts as moving while it has a path; the engine's
  vehicle kinds are taken to be WW.EXE's vehicle types; menu sounds play as the button goes down;
  the scenario list's and setup's buttons take the sounds of the same kind of button; the alarm
  has no 5-frame counter, only "not while it plays".
- Not done: the stealth sound 494 (the engine has no moment a unit hides), fires (100-102), the
  three effects not looked into (137, 138, 184), a worker's strokes while building (the builder
  is inside).

## A larger play screen, vsync and the whole display (ours; all optional)
- The original's 640 x 480 is the default and is drawn exactly as before. `Screen Width` and
  `Screen Height` in options.cfg (or `--size WxH`, up to 7680 x 4320) give a larger play screen:
  the map view takes the extra room, the sidebar keeps to the right edge and the bottom bar to
  the bottom. A map smaller than the view is shown whole with black beside it.
- The sidebar's lowest box (the empty one) repeats down to the bottom bar, and a plain stretch
  of the bottom bar repeats between its two ends; which rows and columns repeat is our choice.
- War Wind II the same: the map view takes the extra room between its left strip, top bar, panel
  and bottom bar. The top bar's 488 columns stay left and the panel (with its minimap) goes to
  the right edge; a plain stretch of the top bar (between its first two counters) and of the
  bottom bar repeat between them, the left strip repeats downwards, and under the panel its
  empty middle box does. The boxes over the map (a mission's words, a unit's words, a trader's
  list, the question a map ends in) are drawn in the middle of the screen, the bottom bar's line
  where the bar is. The screen between two campaign maps stays 640 x 480.
- The game menu and the options panels sit in the middle of the play screen. Menus, the
  briefing, the Hall of Heroes, the help, the end screens and the cinematics stay 640 x 480 and
  are scaled to the window.
- Sounds tied to a place are heard over the whole larger view (the original's 22 x 20 squares
  at its own size).
- `VSync=0` (or `--vsync 0`) stops waiting for the display; the game then draws one picture a
  step. `Fullscreen=1` (or `--fullscreen`) uses the whole display at its own resolution; Alt +
  Enter switches while playing (not kept in options.cfg).
- Not done: a size chosen in the panel counts from the next start, not at once. The bots play at
  640 x 480 unless RTSIGH_BOT_SIZE=WxH is set for their engine: the same tests then run on a
  larger screen (panel buttons are reported where they are on the screen).
- These settings have a page of their own in the options panel (over the menus and in play): the
  word between Accept and Back, or Tab, turns to it and back. It is drawn with the original
  panel's own parts: the size on a slider (it counts from the next start; the sizes are made for
  the display the window is on: the stock ones that fit it, from 640 x 480 up, the display's own
  size, and its half, third and quarter where no smaller than 640 x 480, which full screen shows
  with every pixel 2, 3 or 4 across: a 3840 x 1200 display offers 3840 x 1200 and 1920 x 600), Full Screen, VSync and Smooth Fog off or on. Those three count at once,
  and Back puts them back. MIDI music is not on it (it needs a port: options.cfg).
- Messages wrap at the view's width as it is on a larger screen.

## What the bots' fleet changed (ours; none of it checked against the original)

The fleet (`make bot-fleet`, tools/bot/fleet.py) plays every scenario with every race and every
campaign mission through the real program and uses every command it can reach. What it found, and
what the engine does about it now:

- A click on a unit counts anywhere in its picture's frame when no picture is under the mouse
  exactly: thin units (the Shama'Li on foot), a worker between two frames of its work and the dark
  parts of a vehicle let the click through to the ground before.
- A right click meant for the selected unit opens its bar although another of the player's units
  is drawn over it (a rider one square below covers the unit behind). Not when the unit in front
  is another side's (that is an attack), and a vehicle in front is still got into where its own
  picture is under the mouse.
- A planned building whose builder stands still somewhere else: whoever stands on the middle of
  the site steps off and the builder is sent again; if it has no way there (the site is across
  water or forest) the plan is dropped, its price given back, and the player told in our own
  words. Before, the price was gone and the plan stayed for ever.
- A command bar too long for either side of its unit (a worker inside a technical facility has
  eleven commands) stays inside the map view, over the unit if it must.
- Nothing is said when a spell is cast on a target it is not for (Nature's Voice on anything but a
  creature): WW.EXE's handlers do nothing then, and so does the engine.

In bot mode the engine checks its own rules every ten steps (engine/audit.h): squares held by
units that are not there, units on blocked ground (but where the map itself put them: a cloud
over a wall on one built-in scenario), references to units, items and sites that do not exist,
resources below nothing, and units with a way that have not moved for 45 seconds.

## Building: what a player may count on (WW.EXE 0x42ea08, read 2026-12-19)
- A building is entered and left by its door: a square of the footprint's bottom row (WW.EXE's
  building records at 0x4b5e4c, u16 at +3 and +5: column 2 of the courthouses and Inns, 1 of the
  Obblinox Stronghold and every 3-wide building). The rest of the rim is wall; the squares inside
  it are the floor. Ours: a unit leaving changes places with an idle one in its way inside (one
  standing in the door, those waiting in the Inn); what the original does there is not known.
- Nobody hits through a wall (WW.EXE 0x45d39c, the "may it attack" test the target search and
  others call): a unit may hit another when both are in the same building or both outside.
  Otherwise only across a door: the one inside stands on its building's door square and the other
  is outside. Never from one building into another. So a unit in a room does not go for those
  outside, and is safe from them until they come in or the building falls. Ours: a unit ordered to
  attack one inside walks in by the door after it (the original's order is not read); a target it
  chose itself is let go.
- War machines (WW.EXE 0x4513bc the test, 0x42b47c the change, 0x44d2ed the bar; the help's page
  35): a unit of type 17, 29, 34 or 51 (Assassin, Captain, Artisan, Guru) with all five
  bio-upgrade bits is given the bar's "advance unit training" command (bit 16, the same one as a
  training) and becomes type 67-70 (Jump Troop, Colossus, Grenadier, Elemental), when its side
  has a technical facility and: Tha'Roon discovery 16 and an arcanery; Obblinox discovery 14 and
  an arcanery; Eaggra discovery 14; Shama'Li discovery 14 and a war college. Not in a campaign's
  first mission. The price is the training table's row for group 13: 1000, 1200, 1300, 1200.
  Its hit points: the new type's less what it had lost, 1 at least; its bio-upgrades' gains are
  carried over. Ours: done in the technical facility (the game: in the building it stands in,
  not confirmed which), hit points kept by share, and it is stood outside the door afterwards,
  as a hired mercenary is. Commands 20 ("Worker conversion") and 22 ("Jump", the Jump Troop's)
  exist in the game's text and are not in ours; what the first does is not known.
- Who never stands in a building (WW.EXE 0x425568, the "may it stand here" test: a square of a
  building is refused to unit groups 4, 11 and 13): mercenaries, creatures and summoned units.
  The four war machines are group 13, so they are kept out too (as a player remembers). Ours: a
  hired mercenary is put on the nearest free square outside the door, mounted [the placing is a
  player's account]; ordered into a building or after a target inside, such a unit stays where
  it is.
- A building's roof comes off for the player only in sight and when one of the player's side is
  inside, or the building is of the player's side and anyone is in it. Otherwise it is drawn
  roofed and those inside are not drawn or selectable [a player's account: buildings hide what
  goes on inside from an enemy; WW.EXE not read for it]. A unit sent into a War Wind building goes to
  the room pointed at (any inner square or the door), and one inside can change rooms [the same
  account: a Courthouse has four rooms and its door, the long buildings two and the door].
- A finished building with nobody inside is drawn as its open picture with the roof picture over
  it (frames 0 + 1, damaged 2 + 3): the roof alone has no walls or shadow [a player's report,
  and the sprites].
- One waiting in the Inn whose sprite set has 45 pictures (the mercenaries, riders) shows the
  45th: the rider on foot [a player's report, and the sprites].
- Those waiting in an Inn stand on its inner squares only, the first free one in reading order
  (WW.EXE 0x455fc4): six in the 5 x 4 Inn, none on a wall square, and with all six taken nobody
  comes. (Ours took any square of the footprint, up to ten, until 2026-12-20.)
- A building serves from the first stroke of work, at whatever hit points: the original has no
  "going up" state. Its first step of work adds it to its owner's buildings of that role, then
  each step adds 2 hit points, as repair does. So a Courthouse half built takes deliveries, and a
  builder called away leaves a working building that can be finished later (send a worker to it,
  or repair it). War Wind II is kept as it was.
- Ours: a plan whose builder is sent elsewhere before anything stands is dropped after two
  seconds and its price given back. What the original does there has not been watched.
- The Primemaker (type 32) has a worker's commands: Build, Work land, Repair (WW.EXE's command bar,
  0x44ce00, takes it and the hero of type 57 as group 2). Which buildings it may build is assumed:
  a Scrub's.
- The builder's and the harvester's strokes show (the swing animation), as a repairer's did.

## Battle Cry (the game's help, RES.000 1522 and 1530; not read in WW.EXE)
The leader's command: it needs Influence at its full 5000 and takes all of it. For 30 seconds
every unit of the clan but the leader and the vehicles: 10 life healed at once, +2 damage,
+1 speed, 10 less chance to hit, no spells. "+1 level in Rate of Fire" is taken as three
quarters of the wait between blows (assumed). The message "Battle Cry!" is ours; no sound yet.
