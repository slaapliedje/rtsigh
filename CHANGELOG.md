# Changelog

What changed in each release of RTSigh, newest first. The downloads are on the
[releases page](https://github.com/slaapliedje/rtsigh/releases); each release's notes there also
say what was not tried.

## Not yet released

- Faster on the Vampire: the order things are drawn in is worked out without a division per thing every frame. A frame of play on Confluence took 28 ms on a V4 and takes 22 now.
- Faster on large screens, most of all while scrolling: the pictures kept from frame to frame are no longer copied when the view moves, and the bars round the map are no longer worked out a pixel at a time. On a V4 at 1920 x 1080 a frame took 57 ms standing still and 136 scrolling, and takes 43 and 76 now; at 1280 x 720, 41 and 81 before, 32 and 54 now.

## 0.2.14 (2026-12-31)

- War Wind: the Countenance holds two squares by two, as the original's code has it. Before, it
  held one, so units could walk past it where the original blocks the way (Maze of Ruin's
  corridors).
- War Wind: a Countenance that is killed sinks back into its yellow growth and is gone, as in the original. Before it vanished at once.
- War Wind: a selected building's own line ("Citadel (Courthouse) 3000R. Typically the first building built. Resources kept here.") stays in the bottom bar while it is selected, as in the original. Reported by a player.
- A long hint (the Build row's "Citadel (Courthouse) 3000R. Typically the first building
  built...") was cut off at the screen's edge when the Command Strip is on. It is now wrapped at
  word gaps, with the last line in the bottom bar and the others above it. Reported by a player.
- War Wind: the tech tree was checked line by line against the original's own code, after a
  player's list of what each race is offered. What changed:
  - An advanced worker builds everything a worker builds. Before, it was refused with "This can
    only be constructed by a ...".
  - Promotions count per promoted unit, as in the original: 5 Servants for the first Architect,
    10 for the second, and so on for every race and rank.
  - The Tha'Roon Destroyer and Assassin also need a Laboratory.
  - Offensive walls need the Architect (Tha'Roon) or Engineer (Obblinox); Obblinox Workers may
    lay paved roads.
- War Wind: commands that cannot be used now are no longer shown, as in the original. The Build
  row lists only what the unit may build and the clan can pay for; Train appears only when a
  training is open; Research only with the influence and resources it costs; Drop and Return
  only while the unit carries something. (If the Build row
  would be empty, a line says more resources are needed.)
- War Wind: bio-upgrades can be ordered wherever the unit stands, once you have a technical
  facility. The unit walks into the nearest one and gets its upgrade there, as in the original.
  Before, the command showed only inside the building.
- War Wind: another side's fence, wall or road piece laid out of sight no longer shows in the
  dark on explored ground; like its buildings, it appears once it has been in sight. (Seen at a
  computer player's door.)
- War Wind: Attack clicked on a Ruin Smoke or Retch Cloud sends the unit to that spot, as the
  original does (a cloud is no target). Before, the click did nothing.
- War Wind: a vehicle within two squares of an Ionic Brakus still cannot move, but it can now
  fight what is in reach, as the original's code has it. Before, it did nothing at all. (The
  Rover, Biker, Jump Troop, Colossus and Grenadier are still held completely.)
- War Wind: the Countenance shows its face all the time, as in the original. Ours showed a
  small yellow growth until a unit came within four squares.
- War Wind: after loading a game, other sides' buildings on explored ground are shown again.
  Before, each stayed hidden until it came into sight once more.
- War Wind: each vehicle takes its own time to make. Before, every one took a Truck's 12 seconds; now a Barge is whole after about 10 and a Cruiser after about 17, as in the original's tables. Mending a vehicle goes at each vehicle's own pace too.
- War Wind: a Barge is two squares by two, as in the original, and lies across the shore: at least two of its squares on water, the others on free ground. It is laid down with the same box as a Truck.
- War Wind: a Ferry is two squares by two as well, and docks where the original's does: right beside its dock. It keeps strictly to its line: when something is in its way it turns round and waits instead of steering round. A unit sent aboard gets in once the Ferry lies at the dock (one that got in as it came in was put straight back out). A Ferry that a map gave to one side can be ridden by everybody.

## 0.2.13 (2026-12-25)

War Wind, from a look at the original (The Thieves Corridor, 2026-12-25):

- A Slinck Weed that has got up walks after its victims, as in the original, where ours stayed rooted to its square. Seen there: it killed a Biker beside it, then walked some five squares to the next one.
- A Slinck Weed or Rubble Fiend that is up stays up. 0.2.12's rule that it lies down again after ten quiet seconds is taken out: in the original a Weed stood for the five minutes watched.
- Saved games from 0.2.12 cannot be loaded (the creatures' state changed again).
- The Steam and GOG copies of War Wind are the same, byte for byte (WW.EXE, the data, the maps), so what is seen in one holds for the other.

## 0.2.12 (2026-12-25)

From a player's report (2026-12-25), War Wind:

- The leader's Raise Influence command is there: 1000 resources for 1000 Influence, up to the full 5000. As in the original it shows on the leader's bar (the star, last) only while you have 1000 resources and Influence is not full.
- A tree cut down leaves its stump and a mined crystal its rubble, as in the original, where before the ground was left bare. Both can be walked and built over, and the Eaggra's Tree Growth grows the stumps back. Found with it: maps hold each plant in two forms, and ours took one form of the crystals for rubble (walked through, worth a load) and the stumps for trees; they are read as the original reads them now.
- A builder called away from a building ends the job for good, as in the original: the building stands and serves at the hit points it has, and only the Repair command (which is paid for) raises them. Before, a worker sent back in carried on building. The computer players' workers still hand their sites on.
- Units being trained, researching or given a bio-upgrade walk on the spot inside the building, turning now and then, where before they stood still.
- Single maps: with a map picked, the list's arrows would not scroll past it, so a map far down could only be reached with the keys. The arrows scroll freely now, and so does the mouse wheel (both games' lists).
- A vehicle with someone aboard lights its hatch in its owner's colour, as in the original (seen there: purple for player 2), where ours lit it red for everyone.
- Items lying on the ground (a Bonca's bag of resources, Bio-Slag, scrolls, things put down) were drawn about six squares up and left of where they really lay, so they looked far off and could not be picked up where they showed. They are drawn on their own square now. They also show on a copy of the game that has no editor folder, where before none did.

War Wind's creatures, from the same player's report and the original's own code:

- Wandering is the original's: the Bonca Fledgling and a lone Snipethorn are always on the move, the Bonca, the Foul Fess and the Ionic Brakus take a step now and then, and none is tied to where it began.
- The Dinge Vermin steals. It goes for your nearest Courthouse from anywhere on the map, takes 100-199 resources when it gets beside it, carries the bag back to where it came from, puts it down and comes again. Kill it or walk to its hoard to get the bags back. With Computers Fight on it robs the computer players too.
- A Bonca Fledgling that is struck stands and screams for five seconds, and every idle Bonca within 12 squares comes for whoever struck it. A Fledgling never fights units itself; it goes for buildings and vehicles.
- The Ionic Brakus has its blue ring. A Rover, Biker, Jump Troop, Colossus or Grenadier within two squares of one can do nothing at all, and at three to five squares is at its slowest; vehicles stop or crawl the same way. The ring is drawn on everything it has hold of.
- Ruin Smoke and Retch Cloud cannot be attacked or hurt. They drift about where the map put them, faint while they are off, and only do harm while they are on and still: Ruin Smoke to buildings and vehicles under it, Retch Cloud to units. Before, both hurt every unit near them all the time and could be killed.
- The Snipethorn walks and goes for units it sees, where before it stood rooted. The Bonca, the Dinge Vermin and the Countenance start no fights and only strike back. A Rubble Fiend lying low gets up for a unit three squares away, a Slinck Weed for one beside it.
- A map's Mondra Harth starts at 144 of its 400 hit points, as in the original (a quirk of how it stores them), and attacks only who attacks it.
- A Slinck Weed or Rubble Fiend that got up lies down again after ten quiet seconds with nobody near enough to wake it. This is our own rule: what the original does was not found.
- The Countenance shows its face while anyone's unit is within four squares and sinks back afterwards, where before it stayed a small blob. Its pictures are the game's; when it shows them is our guess.
- Saved games from 0.2.11 and before cannot be loaded (the creatures' state is new in them).
- The Fledgling's scream and the clouds' turning on and off are heard (the original's sounds).
- Ruin Smoke and Retch Cloud fly as in the original (filmed): straight to a spot at about four squares a second, over any ground, then rest. Ours crept a square at a time at half that speed and stopped at cliffs.

## 0.2.11 (2026-12-24)

- Linux, Windows, Mac: even pixels at any window size. Where the window is not a whole number of times the game's picture (most full-screen sizes), some pixels used to come out wider than others. The picture is now enlarged a whole number of times with hard edges and then fitted smoothly, so pixels stay sharp and the same size. At a whole multiple nothing changes. It is the Even Pixels switch on the new Graphics page (on at first).
- Our options are three pages now instead of one full one: Display (screen size, full screen, VSync), Graphics (Smooth Fog, Even Pixels) and Play (the computer player's option, Command Strip, Computers Fight). The word between Accept and Back names the next page and turns to it.

## 0.2.10 (2026-12-24)

- War Wind: a Truck or Cruiser takes up two squares by two all the time, not only when it is placed, as in the original (read from the running game). It needs room for all four squares to drive somewhere, so it no longer fits through a gap one square wide, and other units go round the whole of it. Units get in, get out, repair and attack from beside any of its four squares. (reported)
- War Wind: a vehicle emptied by Unload stays where it is. Shot at, it used to drive off and fight with nobody in it.
- War Wind: the war machines can be made. An Assassin, Captain, Artisan or Guru with all five bio-upgrades gets the Train command and becomes a Jump Troop, Colossus, Grenadier or Elemental for 1000, 1200, 1300 or 1200, once its side has researched it and has the buildings the game asks for (the help's page 35). Until now nothing in ours could make them. The new machine stands outside the building's door, as it may not be inside one. The Jump Troop's Jump is not in yet.
- War Wind: the original's computer player makes war machines too, and weighs a fight as the original does: a fighter facing more than twice its side's strength there has its leader give the Battle Cry at a full meter, or, on a side with an even Stance, steps back three squares.

## 0.2.9 (2026-12-23)

- War Wind: repair costs half of what it did. The game's help gives a price "per point" (Tha'Roon and Shama'Li 2, Obblinox and Eaggra 1), but in the original that is the price of a stroke of two points: a Shama'Li pays 1 a point, an Obblinox 1 for two. Measured in the running original. This goes for buildings, unfinished buildings and vehicles.
- War Wind: the original's computer player casts spells. Its mages know every spell their side could learn, as in the original, and cast by race when they have a target: Tha'Roon Mental Blast, Fear or Command Voice; Obblinox Crumbling at buildings and Fiery Bolt at units; Eaggra Regenerative Touch, Nature's Voice or Meteor Storm; Shama'Li Healing and Vision Quest.
- War Wind: the worker who starts a building finishes it for its price, but work on a building its builder left is repair and is paid as repair, stroke by stroke, as in the original (seen there: a worker's Repair on a building stopped at 34 of 400 cost 366). If the resources run out the work stops. (reported)
- War Wind: a new building cannot be attacked or harmed in its first seconds, while it is rubble, as in the original. (reported)
- War Wind: a builder at work has one command in its bar, an X that stops the work, as in the original. The building stays as it stands and nothing is taken or given back.

## 0.2.8 (2026-12-23)

Saved games from 0.2.7 and earlier do not load in this version.

- War Wind: a building is paid for when the builder reaches the place and the site appears, as in the original, not when the place is chosen. If the resources are gone by then the plan is dropped, with a message. A plan nobody reaches costs nothing.
- War Wind: vehicles are made as in the original. The price is paid when the worker reaches the spot, and a wreck of nobody's is put down there; after about 12 seconds of work it is whole, with hardly any life, and the worker goes on mending it. A new vehicle is nobody's until someone gets in. A vehicle that is destroyed stays on the map as a wreck, and a worker's Repair on it makes it usable again. Saved games from 0.2.7 do not load. (reported)
- War Wind: a truck or cruiser needs two squares by two of free land to be put down, and its outline is that size, as in the original.
- War Wind: the stealth corners are drawn under the unit, not over it.
- War Wind: Eaggra workers can build a truck. The rule (two Scrubs a truck) counted the wrong units, so the truck was never offered.
- War Wind: your own units show their stealth level as four coloured corners (Masked red, Disguised yellow, Hidden cyan, Invisible white), and your specialists carry their race's blue sign, as in the original. Other players do not see either. (reported)
- War Wind: a unit's bio-upgrades show on the small figure in the panel, each as its own piece, as in the original. (reported)

## 0.2.7 (2026-12-23)

New (War Wind):
- War Wind: a truck's hatch lights up red while someone is aboard, as in the original. (reported)
- War Wind: a vehicle everyone has left belongs to nobody, and whoever gets in next takes it,
  enemy or friend. (reported)
- War Wind: when a vehicle is destroyed those aboard get out onto the land beside it; only those
  with nowhere to stand (open water) are lost with it. Before, everyone aboard died. (reported)
- War Wind: a selected vehicle shows its picture, and the names of those aboard under its bars.
  (reported)
- War Wind: a unit standing among trees is drawn over the trees of its own row, as in the original (it was hidden under them); the row below still covers its feet.
- War Wind: hiring a mercenary costs what the original asks (Tha'Roon 1200, Obblinox 1300, Eaggra 1400, Shama'Li 1000); it was 850 or 800.
- War Wind: your buildings need a free row above and below them, on bare ground, as in the original (its placement test, read from WW.EXE); trees in the way are cut first. The computer's own buildings are unchanged.
- War Wind: a tree is used up after two loads (measured in the original; it was eight), so forests recede four times faster.
- War Wind: a new building starts as rubble for its first five seconds of work, as in the original, before its damaged picture.
- War Wind: a building plan whose builder cannot walk to it is dropped and its price given back (the check for this never ran; the builder stood there with the price gone).
- War Wind: a crystal gives one load and is gone, as in the original (ours gave four), and a building can be placed over crystal debris. Shama'Li mission 6 could not be got out of before this: the Courthouse you need inside the crystal ring was refused.
- The original's computer player, rebuilt from WW.EXE and measured against the running game
  (docs/computer-ww1.md), now plays the sides a map gives to a computer on single maps. Like
  the original it leaves its buildings half built, hides its leader in a home, fences its
  doorsteps, and only comes for you once its units have seen yours. "Own Computer" on our
  options page brings back RTSigh's own computer player. Campaign missions, network games and
  sides the original would leave empty keep ours.

Fixed (War Wind, measured against the original):
- Workers earned about a third of what they do in the original from a forest: a delivery is now
  400 where it was 200, and a trip to a nearby forest takes 15 seconds where it took 25.
- A unit sent to train that was held up at the building's door could forget where it was going
  and lose what it had paid.
- A unit coming out of a building could be shut in for good by one of its own standing idle on
  the doorstep; the idle one now steps aside.
- A unit stopped in the middle of a step could stand between two squares for good, blocking a
  doorway; a walking unit could push a builder off its work.

Fixed (War Wind, from a player's report with screenshots):
- An empty building was still drawn as its roof alone in play: the fix in 0.2.5 reached only the
  map editor's drawing.
- Only one room of a building could be stood in. A unit goes to the room pointed at, and one
  inside can change rooms: four and the door in a Courthouse, two and the door in the long
  buildings.

- Units fought through walls: those inside ran out after enemies, and shots went into and out
  of buildings. As in the original now: a fight needs both in the same building or both outside,
  or the one inside standing in the doorway. A unit ordered to attack one inside goes in by the
  door.
- Mercenaries and creatures walked into buildings. As in the original they stay outdoors, and so
  do summoned units; a hired mercenary appears outside the inn's door, mounted.
- The panel showed another side's unit with its own portrait, and one unit's portrait for a
  group. As in the original: the race's plain face for another side's unit, the race's group
  picture when several of yours are selected.
- A driving truck or boat flickered through its "nobody aboard" and attack pictures. A vehicle
  now shows its hatch and lamps lit with a crew, dark without one, and its attack picture only
  when it attacks.
- Another side's building put up on ground you had explored earlier showed through the fog at
  once. It is now hidden until one of your units has seen it.
- A fallen building kept its damaged picture. It is now a heap of rubble, as in the original,
  and gives no cover.

Changed (War Wind):
- A building's roof comes off only when one of your side is inside, or it is yours and occupied,
  and only in sight. Other sides' buildings keep their roofs on and hide who is in them.

## 0.2.6 (2026-12-21)

New:
- **Computers Fight**, an option on the display page, off at first. In the original a unit starts
  a fight by itself only when a person's units are involved, so computer players leave each other
  alone and creatures bother only you. With this on, computer players' units and creatures go for
  each other too when they meet (allies excepted). Not in network games. Asked for by a player.

Changed:
- The display page's off/on rows sit a little closer to make room for the sixth.

## 0.2.5 (2026-12-21)

New:
- **Zoom** (Linux, Windows, Mac): Ctrl with + or -, or Ctrl with the mouse wheel, steps through
  the screen sizes that fill the display with every pixel 1, 2, 3 ... across. The choice is kept.
- A window opens as large as the display has room for.
- The display page says under each size how large things come out on your display.

Fixed (War Wind, from a player's report with screenshots):
- Units walked through buildings' walls. Buildings now have the original's door in the bottom
  wall, and units go in and out only by it. Gathering is a little slower for the walk round.
- Roofed buildings looked cut off at the bottom: the roof was drawn alone. It now goes over the
  building's open picture.
- Mercenaries waiting in an inn sat on their mounts. They wait on foot, as in the original.

## 0.2.4 (2026-12-21)

Fixed (War Wind, from players' reports):
- The inn filled up past its walls with up to ten figures, hiding the building. Those waiting
  stand on its six inner squares, and nobody else comes until one is hired, as in the original.
- The Housing count in the bottom bar was written on top of a long hint.

## 0.2.3 (2026-12-20)

New:
- A screen size chosen on the display page counts at once, in the middle of a game too (Linux,
  Windows, Mac).
- War Wind's Escape menu has a Change Display Options line; elsewhere the button reads Display
  where it read More.
- Amiga: the sizes offered are the machine's own 256-colour screen modes (a new size there counts
  from the next start).
- Windows: the `.msi` has a welcome page with the folder to install into, a progress bar and a
  finish page.

Fixed:
- A key tapped and let go very quickly (Escape, for one) could be missed on a fast screen.

## 0.2.2 (2026-12-20)

Fixed (War Wind, from players' first reports on Steam):
- Typing dropped letters on fast screens, so cheats and messages needed keys pressed many times.
- A building served only at full hit points. It now works from the first stroke of work, as in
  the original, and can be finished later.
- Placing a building and then sending the worker elsewhere left an invisible building that was
  paid for. The price comes back.
- Crystals, stumps, rocks and ridges could be walked over. Workers now mine a crystal from the
  square beside it.
- The Eaggra Primemaker could not build, work land or repair.
- Battle Cry on the leader's bar did nothing.
- Builders and harvesters stood still while working. They swing their tools.

Changed:
- Windows: an `.msi` installer package replaces the setup program, and the program carries its
  name and version (unsigned setup programs are what antivirus tools flag most often).

## 0.2.1 (2026-12-18)

New:
- Windows: a setup program with Start menu and desktop entries and an uninstaller.
- When no Steam or GOG copy of a game is found, RTSigh asks for the game's folder in a window and
  remembers it.
- Vampire V4: the installer brings v4recv 0.3 (its own window, a progress bar, a Stop button).

Fixed:
- Started with a double-click and finding no game, RTSigh quit without showing anything.
- Windows: a black console window stayed behind the game.

## 0.2 (2026-12-18)

New:
- Any screen size in both games, up to 7680x4320, ultrawide included; the options list sizes made
  for your display.
- A launcher for each game on Windows, macOS and Linux (`rtsigh --launchers` adds menu entries).
- Vampire V4: the installer ticks both games to start with.

Fixed:
- On a larger screen, a click on the map where the minimap sits at 640x480 was not taken as an
  order.

## 0.1.1 (2026-12-17)

New:
- Vampire V4: the RTSigh drawer has an icon for each game and for each game's map editor.
- `rtsigh --editor` opens the map editor directly.

Fixed:
- Starting read the game's picture archive twice (50 MB for War Wind II, about 7 seconds on a V4).
- The editor loaded sound it did not need until a map is tried.

## 0.1 (2026-12-17)

The first release: both games' campaigns, single maps and scenarios with films, music and sound;
computer players; network play over TCP; a map editor that saves the games' own formats; larger
screens, full screen, vsync, smooth fog and a tactical pause as options; MIDI music to a real
synthesizer. For Linux, Windows, macOS and the Apollo Vampire V4.
