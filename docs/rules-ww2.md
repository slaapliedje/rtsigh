# War Wind II rules

What the game's own help says, gathered for the engine (milestone 2). Source for everything here
unless marked otherwise: the in-game help, WW2 `RES.000` strings 1405-1705 (unit and structure
pages from 1429). Numbers are copied as facts; the wording is ours. **[seen]** marks what was
checked in the running game; nothing here is yet.

## Combat
- **Hit chance:** base 65%. Modifiers add up: +10% against vehicles, +10% against flyers, +15% at
  close range, +30% against buildings; -10% against humanoids, -10% against a moving target, -10%
  against stealth 2 or more, -15% for attackers marked inaccurate, -30% against a unit retreating
  under the Travel Song, -30% when hungry or out of fuel; War Song +10%; Bionic Senses +30%.
- **Always hit:** laser, freeze and flame attacks, but they can't target flyers. Blast attacks
  damage everything in their area without a hit roll.
- **Armour** subtracts from each hit's damage (6 damage on armour 2 = 4). It doesn't change the
  hit chance.
- **Attack types:**
  - hand-to-hand: range 1, can't hit flyers;
  - ballistic: one target, can't fire over walls;
  - shotgun/strafe: like ballistic, plus half damage to the squares left and right of the target;
  - missile blast: direct fire, can't cross walls or buildings; a miss lands on a random nearby
    square; full damage on the hit square, half on the adjacent ones;
  - lob blast: fires over walls at a square, usually at one fixed range; full/half like missiles;
  - freeze ray: damages and holds the target for the length of its reaction time;
  - flame: full damage to everything in its cone, worse up close;
  - bombs: planted by units with Bomb Planting (others set them off at once); lob units throw them.
- Damage written `NxA-B` is N shots of A-B each; `close/ranged` gives two damage ranges.
- **Reaction time** delays the start of an order (and only the first move of an attack); **rate of
  fire** sets the time between attacks: four levels, very slow to rapid.
- **Stances:** aggressive (chases, helps friends), defensive (fires but doesn't chase or help),
  evasive (flees, fights only when cornered), reactive (fights back and chases, doesn't help).

## Movement
Base speed levels: crawl, slow, medium/slow, medium, medium/fast, fast. Each unit has a movement
package that changes its speed by terrain:

| package | road | open | bush | forest |
|---|---|---|---|---|
| Roadster | +3 | -1 | -2 | can't enter |
| Normal | +1 | 0 | -1 | -2 |
| Off-Road | -3 | -2 | 0 | +1 |

Flyers ignore terrain; hovercraft and boats treat water as open ground; burrowing and jumping units
are unaffected while underground or in the air.

The game's code has the same numbers (formats.md, "Roads, walls and bridges", speed), and the
engine applies them to its speed levels: a road square or a road's shoulder counts as road,
growth numbers 9-59 and 90-92 as bush, the trees as forest. Roadsters still enter the trees.
Land units stay off water; a bridge's squares are land.

## Economy
- **Three goods:** Resources (harvested from trees, returned to a town centre or store), Butanium
  (Workbots and Butanium Rigs give 7 about every 75 s), Supplies (an optional game setting).
- **Units on one square:** where a map puts several units on one square (3 Rivers Team has three
  on a corner), they share it, and when the one holding it dies or walks off it passes to one
  still standing there (ours).
- **A full store:** a worker that brings more than the stores have room for lets its loads go at
  the door and is free again (the game drops them there; here they are gone).
- **Storage:** town centre 20,000 R / 50 B / 50 S; upgraded town centre 30,000 / 100 / 100; storage
  building 10,000 / 50 / 50. Deliveries stop when full.
- **Supplies on:** each Farm, Garden, Mess Hall or Supply synthesizer makes 5 Supplies about every
  45 s; organic units eat their amount every ~45 s. **Supplies off:** each such building supports
  5 units.
- **Hunger** (supplies empty): speed -2 levels, -30% to hit, no spells, no songs, influence 0 and
  frozen, flee at half life.
- **Fuel shortage** (butanium empty, for units that burn it every ~75 s): speed crawl, -30% to hit,
  no spells, influence held at half or below, flee at half life (not vehicles).
- **Repair:** 3 R per 3 points, charged in steps of 3. Buildings work until 0 life, then are gone.
- **Hiring:** townspeople join directly or through the leader's Persuasion: hire price 75% at level
  1, 60% at 2, 50% at 3, then 5% less per level up to 6.
- **Potential:** some recruits have it (shown by details in the portrait); the same training then
  makes a better unit, and they can advance further. It can't be influenced.
- **Extended training:** 500 R, raises every skill the unit already has by 1.

## Influence
- 0-5000. Rises slowly by itself, +500 per unit hired, +5000 for killing an enemy leader, + the
  life of each enemy unit or building destroyed; 2000 R buys 1000 influence.
- Spent: research 5000; War, Travel and Magic songs 2500; Work song 1250. Falls by the life of
  each own unit or building lost; diseased rats in town drain 5 per second.
- Losing the leader ends the scenario.
- **Songs** (30 s, whole faction):
  - War: heal 10, +5 damage per hit, rate of fire +1, +10% to hit, no spells;
  - Work: builders build and harvest twice as fast, damage to structures doubled;
  - Travel: reaction +2 levels, speed +2, no attacks or spells, -30% to be hit;
  - Magic: every unit regains 30 mana.

## Upgrades
- **Cybernetics** (humanoids only, one package per unit; a new one replaces the old). Each package
  is researched for 5000 R + 5000 influence.
  - Defensive, 100 R per unit: Cable Muscles (+1 armour, -1 speed), Additional Heart (+10 life),
    Cloaking Skin (+1 stealth).
  - Offensive, 200 R: Reactive Sinew (rate of fire +1), NitroStat Heart (speed +1), Hyper Nerves
    (reaction +1), Bionic Senses (+30% to hit).
  - Specialized, 200 R + 1 butanium every ~75 s: Explosive Strength (+10 damage, +1 carry),
    Adrenalized Heart (slow regeneration), Calcified Hide (+1 armour), Brain Chip (every skill +1),
    Telescopic Vision (+2 sight).
- **Vehicle upgrades** (all factions but the Marines; one research of 5000 R + 5000 influence opens
  them all): Radar Reflective Paint 200 (stealth 1), Solar Power Plant 500 (no butanium),
  All-Terrain Fitting 700 (all-terrain, -1 speed), Turbo Charger 200 (+2 speed, +1 butanium every
  ~75 s), Plated Chassis 500 (+2 armour, -1 speed), Electric Motor 1000 (no butanium).
- **Beast upgrades:** Obedience 150 (reaction and speed +1), Conditioning 500 (no supplies or
  butanium, +1 armour), Endurance 800 (slow regeneration).

## Skills
Building (0-3) and Construction (structures and devices need given levels), Destruction (extra
damage to buildings), Stealth, Detection, Magic, Persuasion (above), Bomb Planting (yes/no), Animal
Handling:
- level 1: neutral creatures don't attack first;
- level 2: also pacifies a creature;
- level 3: tames one creature by striking it, 70% chance;
- level 4: tames up to two, 90%.

## Constructed objects
| object | life / armour | price | needs |
|---|---|---|---|
| Defensive wall | 75 per section / 3 | | Building 2 |
| Offensive wall (passable, hurts) | 50 per section / 0 | | Building 3 |
| Road (Human: Descendants, Marines; Yavaunian: S.U.N., Overlords) | | | Building 1 |
| Bridge | 100 / 1 | 200 R per section | Building 1 |
| Control bridge (retracts) | | 1000 R + 2 B per section | Building 2 |
| Trip mine | | 500 R + 1 B | Construction 3 |
| Activated mine | | 250 R | Construction 2 |
| Security alarm (sees 8, ignores stealth) | 50 / 1 | 200 R | Construction 1 |
| Bomb | | 500 R | Construction 3 (S.U.N.) or 2 |

## Units
From the unit pages. Speed, rate of fire and reaction are the help's words; damage and range in
squares. Price: "hire" at an inn or town, "train" from a basic unit; a second figure is butanium or
supplies.

| unit | life | mana | speed | rate of fire | reaction | attack | damage | hit range | vision | armour | carry | skills | price |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Prime Maker | 100 |  | Medium/fast | Average | Slow | Flame | 7-15 close/5-10 ranged | 1-3 | 8 | 0 | 2 | Building-0, Construction-0, Destruction-0, Persuade-1 |  |
| Shadow Dancer | 115 | 70 | Medium/fast | Average | Slow | Magic missile blast | 1-12 close/1-15 ranged | 1-4 | 7 | 0 | 1 | Magic-1, Persuasion-2, Stealth-2 |  |
| Farmer | 40 |  | Medium | Slow | Slow | Hand-to-hand | 2x1-5 | 1 | 4 | 0 | 2 | Building-1, Construction-0, Destruction-1 | 1500 hire |
| Defender | 65 |  | Medium | Average | Fast | Hand-to-hand | 2x1-8 | 1 | 5 | 0 | 1 | Stealth-1 | 600 train |
| Cavalier | 70 |  | Medium | Rapid | Fast | Hand-to-hand | 3x1-8 | 1 | 6 | 0 | 1 | Stealth-1, Handling-1 | 600 train |
| Mounted Cavalier | 110 |  | Medium/fast | Rapid | Slow | hand-to-hand | 3x4-8 | 1 | 7 | 2 | 2 | Stealth-1, Handling-1 | 600 + 2 supplies |
| Shaman | 50 | 100 | Medium | Slow | Slow | Magic missile blast | 1-6 close/1-8 ranged | 1-6 | 8 | 0 | 1 | Magic-1 | 1000 train |
| Guru | 55 | 125 | Medium | Average | Fast | Magic missile blast | 1-7 close/1-11 ranged | 1-7 | 9 | 0 | 1 | Magic-2, Persuasion-1 | 1000 train |
| Combat Engineer | 50 |  | Medium | Slow | Fast | Lob blast | 3-10 (6-13 with potential)  | 2 | 4 | 0 | 2 | Building-0, Construction-2, Destruction-2, Detection-2, Destruction-3, Detection-3 | 1500 hire |
| Ranger | 60 |  | Medium/fast | Very slow | Slow | Laser | 4-25 close/4-25 ranged | 1-9 | 10 | 0 | 1 | Detection-1, Stealth-3 | 800 train |
| Druid | 55 | 100 | Medium/fast | Very slow | Slow | Freeze ray | 1-8 close/1-8 ranged | 1-7 | 8 | 0 | 1 | Magic-1 | 800 train |
| Raging Spirit | 120 |  | Medium/fast | Rapid | Slow | Hand-to-hand | 3x5-12 | 1 | 5 | 1 | 1 |  |  |
| Attack Drone | 80 |  | Fast |  | Slow | Blast | 15-75 |  | 4 | 0 | 0 |  | 2000 + 2 butanium |
| Scout Drone | 80 |  | Fast |  | Slow | Blast | 1-20 |  | 10 | 0 | 0 |  | 800 + 3 butanium |
| Prime Minister | 90 | 70 | Medium | Slow | Slow | Magic staff laser | 4-22 | 1-5 | 6 | 0 | 1 | Detection-1, Magic-0, Stealth-3, Persuasion-3 |  |
| Imperial Guard | 55 |  | Medium | Slow | Slow | Ballistic | 5x1-5 close/5x1-3 ranged | 1-5 | 6 | 0 | 2 |  | 1500 hire |
| Exterminator | 70 |  | Medium | Very slow | Slow | Flame | 9-17 close/5-12 ranged | 1-3 | 5 | 1 | 1 |  | 1000 train |
| Elite | 75 |  | Medium | Slow | Fast | Flame | 9-19 close/6-14 ranged | 1-3 | 6 | 1 | 1 |  | 1000 train |
| Psionic | 40 | 100 | Medium/fast | Slow | Slow | Ballistic mental jolt | 1-12 | 1-7 | 8 | 0 | 1 | Magic-1, Stealth-3 | 1000 train |
| Minister | 60 | 125 | Medium/fast | Slow | Slow | Ballistic mental jolt | 4-15 | 1-8 | 9 | 0 | 1 | Magic-2, Persuasion-1, Stealth-3 | 1000 train |
| Jump Troop | 125 |  | Medium | Very slow | Slow | Laser | 20-60 | 1-10 | 12 | 1 | 1 |  | 4000 train |
| War General | 125 |  | Medium | Slow | Slow | Shotgun ballistic | 10x1-4 close/8x1-4 ranged | 1-4 | 6 | 1 | 1 | Persuasion-1 |  |
| Herdsman | 55 |  | Medium/fast | Average | Fast | Wrench hand-to-hand | 3-7 | 1 | 3 | 0 | 2 | Building-1, Construction-0, Destruction-1, Construction-1 | 1500 hire |
| Alchemist | 55 | 100 | Medium | Slow | Fast | Lob blast | 1-9 | 3 | 6 | 0 | 2 | Magic-1 | 900 train |
| War Alchemist | 70 | 80 | Medium | Average | fast | Lob blast | 3-16 | 3 | 7 | 1 | 2 | Magic-1 | 900 train |
| Two-Headed Colossus | 175 |  | Slow | Average | slow | Missile blast | 5-30 close/8-45 ranged | 1-8 | 6 | 3 | 2 |  | 5000 + 5 butanium |
| Cannon | 150 |  | Crawl | Very slow | slow | Lob blast | 10-60 | 4-20 | 6 | 3 | 0 |  | 4000 + 4 butanium |
| Johnas Breuner | 55 |  | Medium | Slow | Slow | Cane hand-to-hand | 1-8 | 1 | 5 | 0 | 2 | Persuasion-3 |  |
| Domingo Mejia | 65 |  | Medium/fast | Average | Fast | Hammer hand-to-hand | 1-10 | 1 | 6 | 0 | 2 | Building-0, Construction-0, Destruction-3, Detection-3, Persuasion-1 |  |
| Taherih Safien | 75 |  | Medium/fast | Very slow | Slow | Rifle ballistic | 1-10 close/1-20 ranged | 1-8 | 10 | 0 | 1 | Persuasion-2, Stealth-3 |  |
| David The Stout | 100 |  | Medium | Slow | Fast | Shotgun ballistic | 8x1-6 close/5x1-6 ranged | 1-4 | 7 | 1 | 1 | Persuasion-1 |  |
| Intern | 35 |  | Medium/fast | Average | Fast | Hand-to-hand | 1-8 | 1 | 5 | 0 | 2 | Building-1, Construction-0, Destruction-2, Building-1, Construction-1 | 1500 hire |
| Professor | 40 | 70 | Medium | Very slow | Slow | Freeze ray | 4-8 | 1-7 | 8 | 0 | 2 | Building-2, Construction-2, Destruction-4, Magic-0 |  |
| Inventor | 45 | 100 | Medium/fast | Very slow | Slow | Freeze ray | 4-9 | 1-8 | 9 | 0 | 2 | Building-3, Construction-3, Destruction-5, Magic-2 | 800 train |
| Zoo Keeper | 70 |  | Medium | Rapid | Fast | Animal hand-to-hand | 3-8 | 1 | 6 | 0 | 1 |  | 800 train |
| Zoologist | 80 |  | Medium | Rapid | Fast | Animal hand-to-hand | 5-10 | 1 | 7 | 0 | 1 |  | 800 train |
| Security | 60 |  | Medium | Average | Slow | Revolver ballistic | 3x1-5 | 1-5 | 6 | 0 | 1 |  | 600 train |
| Officer | 65 |  | Medium | Average | Slow | Revolver ballistic | 4x1-5 | 1-6 | 7 | 0 | 1 |  | 600 train |
| Workbot | 110 |  | Medium |  | fast | none |  |  | 2 | 5 | 2 |  | 7000 + 3 butanium |
| Surveillance Satellite | 135 |  | Crawl |  | slow | none |  |  | 30 | 0 |  |  | 7000 + 4 butanium |
| Defense Satellite | 135 |  | Crawl | Very slow | slow | Laser | 20-80 | 1-5 | 5 | 0 |  |  | 7000 + 4 butanium |
| Karl Richards | 75 |  | Medium/slow | Average | Fast | Pistol ballistic | 3x1-10 close/3x1-7 ranged | 1-3 | 8 | 0 | 1 | Detection-1, Persuasion-1, Stealth-2 |  |
| Kate Turner | 80 |  | Fast | Rapid | fast | Karate hand-to-hand | 4-8 | 1 | 9 | 0 | 1 | Persuasion-3 |  |
| Malcolm | 100 |  | Medium | Average | Fast | Missile blast | 2-20 | 4 | 7 | 1 | 1 | Detection-1, Destruction-4, Stealth-3 |  |
| Enlistee | 40 |  | Medium | Average | Slow | Hand-to-hand | 1-8 | 1 | 3 | 0 | 2 | Building-1, Construction-0, Destruction-1 | 1500 hire |
| Sapper | 60 |  | Medium/slow | Slow | Slow | Lob blast | 1-20 | 1-4 | 4 | 2 | 1 | Detection-2, Destruction-3, Stealth-2 | 900 train |
| Grenadier | 65 |  | Medium | Slow | Slow | Lob blast | 5-25 | 1-4 | 5 | 2 | 2 | Detection-3, Destruction-4, Stealth-2 | 900 train |
| Grunt | 50 |  | Medium/fast | Slow | Slow | Ballistic strafe | 8x1-4 close/6x1-4 ranged | 1-4 | 6 | 0 | 1 | Stealth-1 | 800 train |
| Gunny Sergeant | 55 |  | Medium/fast | Average | Slow | Ballistic strafe | 8x1-6 close/6x1-6 ranged | 1-6 | 7 | 1 | 1 | Stealth-1 | 800 train |
| Dog | 45 |  | Fast | Rapid | fast | biting | 1-6 | 1 | 5 | 0 | 0 |  | 750 + 1 supplies |
| Techie | 60 |  | Medium/fast | Very slow | Slow | Freeze ray | 2-6 | 1-7 | 8 | 0 | 2 | Magic-1 | 1750 train |
| Frogman | 70 |  | Medium | Average | fast | hand-to-hand knife | 4x3-6 | 1 | 8 | 0 | 2 | Detection-3, Stealth-4 | 1500 train |
| Legionnaire | 75 |  | Medium | Very slow | slow | Laser | 20-80 | 1-10 | 11 | 1 | 1 | Stealth-1 | 2000 train |
| Bio-Droid | 185 |  | Medium/fast | Rapid | Slow | Shotgun ballistic | 12x2-4 close/10x1-4 ranged | 1-3 | 5 | 1 | 1 |  | 3000 + 3 butanium |
| Rook | 250 |  | Medium |  | slow | none |  |  |  | 3 | 4 |  | 2000 + 3 supplies |
| Burrower | 180 |  | Medium | Slow | Slow | Ballistic | 6x4-8 | 1 |  | 4 | 2 | Stealth-1 | 3000 + 5 butanium |
| Hover Pod | 90 |  | Fast | Slow | Fast | Ballistic | 3x2-5 close/3x1-4 ranged | 1-4 |  | 2 | 1 |  | 2000 + 3 butanium |
| Hover Tank | 250 |  | Medium | Very slow | slow | Missile blast | 5-30 | 1-7 |  | 4 | 2 |  | 3500 + 6 butanium |
| Chain Gun Mech | 235 |  | Medium/slow | Rapid | Slow | Ballistic strafe | 6x2-8 close/6x1-8 ranged | 1-4 |  | 4 |  |  | 6000 + 7 butanium |
| Ambulance | 160 |  | Fast |  | Slow | none |  |  |  | 3 | 4 |  | 2500 + 4 butanium |
| Mortar Skiff | 100 |  | Medium/fast | Very slow | Slow | Lob blast | 5-30 | 6 |  | 2 | 2 |  | 2000 + 3 butanium |
| Gun Car | 125 |  | Medium | Average | Slow | Ballistic strafe | 4x1-8 | 1-8 |  | 3 | 3 |  | 1250 + 3 butanium |
| WASP | 80 |  | Medium/fast | Slow | Slow | Missile blast | 5-15 | 1-8 |  | 0 | 1 | Stealth-1 | 3500 + 5 butanium |
| Incinerator | 330 |  | Medium | Very slow | Slow | Flame | 10-20 close/7-15 ranged | 1-3 |  | 5 | 4 |  | 4500 + 5 butanium |
| Viper | 145 |  | Medium/fast | Very slow | slow | Missile blast | 1-10 | 1-6 |  | 0 | 4 |  | 5000 + 5 butanium |
| Stingray | 200 |  | Medium/slow | Slow | slow | Ballistic strafe | 6x1-12 | 1-8 |  | 4 | 4 |  | 3750 + 4 butanium |
| Stealth Gun Tower | 145 |  |  | Average | fast | Ballistic strafe | 4x5-10 | 1-6 | 7 | 3 |  |  | 1500 |
| Missile Tower | 200 |  |  | Average | fast | Missile blast | 5-20 | 2-10 | 5 | 4 |  |  |  |
| Bonca | 90 |  | Medium | Average | Fast | Hand-to-hand | 4-14 | 1 | 4 | 1 | 1 |  |  |
| Elder Bonca | 180 |  | Medium/slow | Slow | fast | Hand-to-hand | 8-24 | 1 | 4 | 2 | 1 |  |  |
| Bonca Fledglling | 30 |  | Medium/fast | Slow | fast | none | 10-40 | 1 | 4 | 0 | 1 |  |  |
| Dinge Vermin | 40 |  | Medium/fast | Average | Fast | Throw junk ballistic | 1-9 | 1-3 | 4 | 0 | 3 | Detection-1, Stealth-3 |  |
| Diseased Rats | 30 |  | Fast | Rapid | fast | Hand-to-hand | 2-6 | 1 | 5 | 0 | 1 |  |  |
| Grabby Briar | 65 |  | Medium | Average | Slow | Hand-to-hand | 3-13 | 1 | 4 | 0 | 3 | Detection-1, Stealth-5 |  |
| Rubble Fiend | 120 |  | Medium | Average | Fast |  | 1-20 close/2-12 ranged | 1-3 | 4 | 3 | 1 | Detection-1, Stealth-5 |  |
| Slinck Weed | 55 |  | Medium | Slow | slow | Hand-to-hand | 2-20 | 1 | 4 | 0 | 1 | Detection-1, Stealth-5 |  |
| Foul Fess | 100 |  | Medium/slow | Average | Fast | Hand-to-hand | 5-25 | 1 | 4 | 4 | 1 | Stealth-1 |  |
| Ionic Braki | 95 |  | Slow | Average | slow | Hand-to-hand | 1-10 | 1 | 4 | 4 | 1 | Detection-3 |  |
| Snipe Thorn | 40 |  | Medium/fast | Slow | slow | Thorn bolts ballistic | 2x3-7 close/2x3-13 ranged | 1-7 | 8 | 0 | 1 |  |  |
| Wild Ape | 25 |  | Fast | Average | Fast | Hand-to-hand | 1-4 | 1 | 4 | 0 | 1 |  |  |
| Young Twins | 30 |  | Medium | Slow | Slow | Hand-to-hand | 1-4 | 1 | 4 | 0 | 2 |  |  |
| Juien Gien | 65 | 120 | Medium/slow | Slow | fast | Magic missile blast | 1-10 close/1-16 ranged | 1-6 | 7 | 0 | 1 | Magic-3, Detection-3 |  |
| Gamon the Seeing | 55 |  | Medium | Very slow | Fast | Magic missile blast | 1-10 close/1-20 ranged | 1-6 | 12 | 0 | 1 | Magic-6, Detection-3 |  |
| Boa The Trader | 80 |  | Medium/fast | Slow | Slow | Freeze ray | 5-15 close/5-20 ranged | 1-6 | 7 | 2 | 3 |  |  |
| Saw' Shaw | 100 |  | Medium/fast | Rapid | slow | Shotgun ballistic | 8x1-8 close/6x1-8 ranged | 1-3 | 5 | 5 | 1 | Persuasion-1 |  |
| Wenda of Ohio | 160 |  | Fast | Very slow | Slow | Sniper's rifle ballistic | 4x10-20 close/4x10-30 ranged | 1-10 | 12 | 1 | 2 | Stealth-4, Detection-3 |  |
| Elder Mates | 45 |  | Medium/fast | Rapid | fast | Hand-to-hand | 2-20 | 1 | 5 | 0 | 2 |  |  |
| Artifact Vehicle | 140 |  | Medium/fast |  | Fast |  |  |  |  | 2 | 2 |  |  |


## Structures

| structure | hit points | armour | price |
|---|---|---|---|
| Garden | 250 | 1 | 2000 |
| House of Justice | 1000 | 3 | 8000 |
| Sanctuary House | 1250 | 4 |  |
| Silo | 200 | 2 | 3500 |
| Lookout Tower | 650 | 4 | 2500 |
| School of Growth | 350 | 2 | 7000 |
| Corral | 400 | 2 |  |
| Temple of NagaRom | 750 | 3 | 8000 |
| Greater Temple | 1000 | 4 |  |
| Dish | 400 | 3 | 4500 |
| Supply Synthesizer | 300 | 1 | 2250 |
| Stronghold | 1000 | 3 | 8000 |
| Citadel | 1250 | 4 | 4000 |
| Warehouse | 200 | 1 | 3000 |
| Gun Tower | 650 | 4 | 2500 |
| Butanium Rig | 350 | 2 | 5000 |
| Academy | 400 | 1 | 7000 |
| Arcanery | 500 | 2 | 6000 |
| Garage | 600 | 2 | 6000 |
| Bio-Wing | 750 | 4 |  |
| Communications Antenna | 200 | 1 | 3500 |
| Farm | 250 | 1 | 2000 |
| College | 1000 | 3 | 9000 |
| Campus | 1250 | 4 |  |
| Watch Tower | 650 | 4 | 3000 |
| Security Office | 450 | 4 | 5000 |
| Academic Hall | 650 | 2 | 7000 |
| Engineering Lot | 550 | 2 | 6000 |
| Laboratory | 650 | 2 | 6000 |
| Radio Dispatch | 350 | 2 | 4500 |
| Mess Hall | 300 | 1 | 2250 |
| Headquarters | 1000 | 4 | 9500 |
| Base | 1250 | 4 |  |
| Guard Tower | 600 | 4 | 2250 |
| Butanium Rig | 450 | 3 | 6500 |
| Barracks | 400 | 2 | 7000 |
| Firing Range | 250 | 1 | 4000 |
| Kennel | 350 | 2 | 7000 |
| MASH Facility | 450 | 2 | 5000 |
| Uplink | 300 | 2 | 4000 |

Walls, bridges, mines, alarms and bombs: see Constructed objects above.

## Computer players

As WARWIND2.EXE runs them (formats.md, "The computer players"; engine/ai2.c). Each player gets
a routine when the map starts: the person's units are left alone; on a map played on its own
every other player builds by a plan and sends its fighters out; a campaign mission says for
each player whether it only moves its units, builds, or goes out, and the creatures get theirs.
- The plan, one step a game step at most: hire townspeople near its leader (1500 each), train
  the unit it wants most for the price, build what that needs near a builder, make buildings
  greater, send a unit to extended training. Its workers cut trees and bring the loads to the
  nearest store they can walk to (ours: the game takes the nearest; one on another island kept
  two workers going to the shore and back for good, found by the bots).
  Likewise a worker is sent only to a tree it can walk up to: the nearest one to its store, else
  to itself, else to a fellow at work, up to 64 squares away; else it waits a while (ours, for
  the same reason).
- Outings: more than three fighters standing, and up to three near each other walk eight
  squares from its leader the way the leader looks, then wander on. It never marches on an
  enemy; fights start where they meet one. Its vehicles wander.
- Creatures: each kind its stance; some mill about, some wander off.
- The game's own slips are kept: given every discovery when it runs out of things to do, a
  few table mistakes, and on a campaign map a pacified creature taking its stance back at once. The option "Fix Computer" (Options, More) puts them right. It also has a computer player lower
  its own control bridges, which the game's never does (on Border War two sides are cut off
  from their stores without it).
- Not there: the Elder Bonca grazing; computer players casting, flying, laying, walling or
  taming (the game's never do either).

## Stances
From WARWIND2.EXE's code (formats.md, "Stances"). In the engine (engine/sim.c, `stances2`,
`fired2`):
- Each unit starts with the stance its map record gives it; a new unit with its type's.
- Aggressive: idle, it attacks the nearest enemy unit in its sight and follows it.
- Defensive: idle, it attacks the nearest enemy unit it can hit from where it stands, and lets
  it go when it is out of reach. An attack it is ordered to make it follows.
- Reactive: it attacks only who hurt it, and follows.
- Evasive: hurt, it walks three squares away from who did it; with no way out it fights what
  it can reach.
- When a unit is hurt, the idle units of its side around it (half its sight, at least three
  squares) attack who did it; a defensive one only if it can reach, an evasive one never.
- As in the game an idle unit only picks a fight where one of the two players is a person
  (with nobody at the machine, as in the sweeps, everybody does).
- The four buttons of a unit's panel set the stance of everybody selected.
- Not there: buildings as an idle unit's target, a unit's group joining its target, running
  from an enemy more than twice as strong, a leader running under half its life, the
  computer changing its units' stances, the stance click on the map. Creatures (types under
  12) keep the engine's own rule: they bite what comes next to them.

## Things to carry
From WARWIND2.EXE's code (formats.md, "Things to carry"). In the engine (engine/sim.c, `pickUp2`,
`cashItems2`):
- The things lie on the map with the game's pictures; fog devices are left out, and supplies
  too when Use Food is off, as the game removes them.
- A unit holds as many things and loads of resources together as its type's carry number.
  Units that start with a thing have it.
- A unit of the person's that walks onto a thing's square takes it (assumed: on every square it
  steps onto, as in War Wind; and only the person's units, see formats.md). A unit that is
  cutting leaves resources lying.
- Drop puts the last thing taken down on the unit's square, or the nearest free one.
- Store sends the unit to its nearest store: resources (500 where the thing has no amount),
  canisters and tanks (butanium, 1), supplies with Use Food (1), while the limit has room.
  Over the limit the unit keeps the thing (the game puts it down at the door).
- A unit that dies leaves its things where it fell. A new building removes what lies under it.
- Not there: the extra place from an upgrade, the fog device, mines and alarms.

## Using what is carried
From WARWIND2.EXE's code (formats.md, "Using what is carried"). In the engine (engine/sim.c,
`simOrderUse2`, `blast2`; the panel's buttons on a unit's held things, engine/ui2.c):
- Held: each Shield Armor is 1 armour, each Rations 1 less eaten, each Work Tools 1 more
  Construction and Destruction for a unit that has the skill. The panel's numbers count them.
- A click on a held thing in the panel uses it. A Medical Kit heals (a roll of 11-40, or to
  full; nothing at full life) and is good for three uses. A Rage Potion doubles the unit's
  blows, gives 5 armour and a quarter less fire delay, and 250 steps later the unit dies.
- A Teleport Device, a bomb or the Poison Potion wait for a click on the map. The device takes
  the unit to open land 1-6 squares off for half its life.
- A unit without the bomb skill has the bomb go off where it stands (the game's message says
  so). One with it walks into its attack's reach and throws: the thing lies on the square for
  50 steps and the thrower's combat time, then goes off. Everything on the square and the eight
  round it is hit, the thrower's side too; buildings take a roll for each square in the blast.
  Chemical 11-100, Oil 26-50 (half off the middle), Cryo 6-10 and frozen, Poison 16-75 (half off
  the middle, no armour, and only from a thrower whose type eats, as the code has it). The
  Defoliate Bomb clears the plants two squares round and hurts only the beings its flag names.
- Our own: the blast is shown with three frames of the game's effect picture; a Medical Kit
  never heals past full; the 28 x 28 middle of a slot is the button.
- Assumed: the teleport's distance is the straight line; a landing square is open land.
- Not there: enchanted things, the scorched ground, teleporting into a vehicle, the faster walk
  of rage (in the help, not found in the code), sounds, computer players using things.
- Checks: `SWEEP_USE=1 build/sweep2` (every map with a being of player 1's: each kind used, 177
  bombs thrown); `make bot-ww2-use` through the screen.

## Mines and alarms
From WARWIND2.EXE's code (formats.md, "Mines and alarms"). In the engine (engine/sim.c,
`simOrderLay2`, `explode2`, `alarms2`; the build list's last entries, engine/ui2.c):
- The maps bring Trip Mines (229 on 89 maps) and Security Alarms (160), of the players' and of
  nobody's. They are live.
- A builder's list has, after the buildings: Trip Mine (Construction 3; 500 and 1 butanium;
  30 s), Remote Mine (Construction 2; 250; 5 s), Security Alarm (Construction 1; 200; 15 s),
  Chemical Bomb (Construction 3 on the first side, 2 on the others; 500 and 1 butanium; 30 s).
  Prices and times are read from the game's tables. One the player cannot pay is crossed.
- Click the thing, then a square of open land: the unit goes to stand beside it, pays there,
  works the time, and the thing is on the square. The bomb lies there to be picked up.
- A Trip Mine goes off under a unit of another owner that steps onto it (allies too; nobody's
  mine under anyone): 60 on its square, 30 on the eight round it, less armour.
- A Remote Mine goes off when its owner clicks it: a roll of 4-13 less armour on the nine
  squares (the game reads this from the unit table's row 17, as its code has it).
- Either sets off the mines in its blast, takes 1 less from an alarm there, and hits a building
  once for each of its squares in the blast.
- An alarm rings (its other picture; its name on the message line when it is the player's)
  while a unit of another owner is within 8 squares either way, and uncovers those units.
- Our own or assumed: the unit stands beside the square named (the game: the square it faces,
  from up to two off); every unit found is uncovered (the game: the first); an alarm's 50 life
  is the help's number; other owners' mines are never drawn; vehicles trip mines too (the code
  read is the beings' step); a click sets a Remote Mine off whatever is selected.
- Not there: the Detection skill finding mines, an attack on an alarm (only blasts hurt it),
  the alarm's sound, computer players laying things.
- A mine does nothing to its owner's own units, buildings, walls, alarms and bridges: the
  game's Friendly Fire option, which is off unless the player turns it on (the option itself
  is not in the engine). An alarm can be attacked like a wall piece.
- Checks: `SWEEP_SETS=1 build/sweep2` (every map: the map's own are live and every alarm rings
  when it should; on 80 maps a unit walks onto its own and another owner's Trip Mine; units
  with the skill lay each thing by order); `make bot-ww2-sets` through the screen.

## Roads, walls and bridges
From WARWIND2.EXE's code (formats.md, "Roads, walls and bridges"). In the engine (engine/sim.c,
`simOrderLayLine2`, `wallPut2`, `roadPut2`, `bridgePut2`, `simToggleBridge2`):
- The maps bring 2538 barricades, 1019 fence pieces, 10489 road pieces, 517 bridges and 44
  control bridges. All are live.
- A builder's list has, after the buildings and before the mines: road (Building 1; 5 s a
  piece), barricade (Building 2; 5 s), electric fence (Building 3; 15 s), bridge (Building 1;
  45 s), control bridge (Building 2; 75 s and 2 butanium). Prices and times are read from the
  game's tables.
- Road, barricade and fence: click the thing, press on a square and let go on another: the
  unit lays a line along the row or column, a piece at a time, each paid as it is begun. The
  line ends where a piece has no room or cannot be paid. Sides 1 and 2 lay the Yavaunian
  road, sides 3 and 4 the Human one.
- A barricade shuts its square (75 life, armour 3). A fence lets units through and bites one
  standing on it for 2-7 less armour four times a second (50 life): nobody's units always,
  another owner's unless both owners are computer players or nobody. Paths go round fences
  where they can. Both can be attacked, by anyone but their owner, and blown up.
- A wall piece shows the frame its four neighbours of the same kind make; a road gives the four
  squares beside it a shoulder. Both from the game's tables. Roads are never hurt.
- A bridge (100 life, armour 1) and a control bridge (200) make 2 x 2 squares land. A click on
  one's own control bridge draws it in, another puts it out. A unit on it that cannot be on
  the water dies when it goes, as when a blast brings a bridge down. The maps' control bridges
  start drawn in, as their records have it.
- Our own or assumed: the builder stands beside the square (the game: within two squares, or
  on it); a wall needs open land with nobody on it and a shoulder open land; a bridge may go
  wherever the game's ground test lets it, which is on land too; the armour is the help's.
- Not there: attacking a bridge (only blasts hurt one), the fence sending a creature one
  square on, the builder uncovered by laying, computer players laying or working a bridge.
- Checks: `SWEEP_WALLS=1 build/sweep2` (every map: the maps' pieces are live and every wall
  piece shows the frame the table makes of its neighbours; the speed numbers; pieces and
  bridges put down, blown up and worked; lines laid by order); `make bot-ww2-walls` through
  the screen.

## The machines a builder makes
From WARWIND2.EXE's code (formats.md, "The machines a builder makes"). In the engine
(engine/sim.c, `simMayMake2`, `simMakeRoom2`, `simOrderMake2`, `make2`):
- A builder's list has its side's machines after the buildings: 19 unit types in all, from the
  Burrower to the Def. Satellite. A machine is offered when the builder has the Building or
  Construction its type asks for, its player the buildings and the research, and the map does
  not forbid it. Short of the price the plate is crossed.
- Click the plate, then the place: one square of land for the small ones, 2 x 2 squares of
  land for the vehicles and towers, water at the shore for the Mortar Skiff, 2 x 2 squares
  half water for the Stingray. The outline is green where it may stand; a click elsewhere does
  nothing and the order goes on waiting.
- The builder walks to the place and pays there, from the order's own table (the Viper 5000,
  not the 4000 the plate asks for; the Workbot no butanium). The machine stands there at once
  with 1 hit point and gains 2 every step of the game's 16 a second from the 8th on, while the
  builder stays beside it. A builder called away leaves it as it is.
- A machine that is a being (drones, cannons, towers, the Workbot, the satellite) is its
  maker's; a vehicle is nobody's until somebody gets in.
- A Techie turns into a Bio-Droid: paid at the order, 100 of the game's steps.
- The Stealth Cannon and the Missile Tower never leave their square (speed 0 in the game's
  table; its walking routines end at once for them). Before this step they could walk.
- Our own or assumed: a machine does nothing while it is being worked on; the builder stands
  within one square of the machine's own square (the game: one or two of the place).
- Not there: the computer's players making machines, repairing a machine, the Surv. Satellite
  (the game's list has no plate for it).
- Checks: `SWEEP_MAKES=1 build/sweep2` (every map: every being's answer for every machine
  worked out again from the tables; each side's best builder makes each machine it can: price,
  place, owner, 1 hit point, the exact gain a step, the half-made one left alone, a vehicle got
  into, the Bio-Droid); `make bot-ww2-makes` through the screen.

## Spells and inventions
From WARWIND2.EXE's code (formats.md, "Spells and inventions"). In the engine (engine/sim.c,
`simSpells2`, `simMayCast2`, `simOrderCast2`, `spell2Do`, `effects2`):
- A unit with mana and a magic skill has Cast in its row; the list in the panel is the spells
  of its kind up to its level. Five kinds: two of the first side's (Druid; Shaman, Guru, Shadow
  Dancer), the Tha'Roon's (Psionic, Minister), the Alchemists' brews and the Descendants'
  inventions.
- Mana comes back one a second. A spell short of mana is crossed; one the engine does not do
  is crossed too and says so.
- A brew or an invention is in the caster's hands at once, for mana only. Any other spell
  waits for a click on the map; the caster walks into range and casts. With nothing there to
  cast on, nothing is spent and the game's line says it cannot be cast.
- Great Earth Spirit: 20 life and faster for two minutes. Naga Rom's Touch: one life a second
  for five minutes. Regrowth: a unit or a building whole again. Ground Harvest: 5 butanium
  from butanium ground. Wind Spirit: the caster there at once for half its life.
- Soothing Voice: the unit fights nobody from then on. Darkened Mind: it sees one square for
  a minute. Brain Blast: 20 life. Cerebral Stun: 5 life and six seconds held, everybody round
  the caster. Will The Weak: up to nine chances in ten that the unit is the caster's for about
  19 seconds, then nobody's. Anti-Magic Force: every spell off everybody round the square,
  and the mana of the first two sides' units.
- A unit carries two spells at most. Machines take neither Soothing Voice nor the Touch.
- Pathfinder: for three minutes the ground under the unit no longer changes its speed. The
  Eye: for 90 seconds its player sees others' mines within six squares of the caster. Nature
  Seeing: for 25 seconds the player also sees what nobody's animals see. Worldly Sight: for
  15 seconds the player sees the whole map and every unit on it, however well hidden.
- Earth Form: the caster becomes hard to find (stealth level 3) for three minutes and does
  nothing: no orders, no fighting, its bar only Unmorph. Unmorph, a blow, a spell cast at it
  or the end of the time turn it back, and with that every spell on it ends. Under The Eye or
  Earth Form a unit is easier to hurt: 3 more a hit and no armour.
- Resurrection: a body still lying on the map stands up as the caster's, with full life and
  mana and nothing it had. Implore For Help: a unit of a random type joins the caster's player
  nearby.
- Casters join: when several of a player's casters are selected, those that know the chosen
  spell put their mana together for it and the price is shared out among them. That is how
  Resurrection (300), Worldly Sight (350) and Implore For Help (600) are paid, which no single
  caster has the mana for. Casters of one kind selected together have Cast in their row.
- Spell levels: Temples, the Arcanery, the Base and the Academic Hall research the next
  level; extended training then raises a caster's level by one, up to the player's.
- A lost vehicle's riders get out next to the wreck on land (before this step they died with
  it); over water they are lost.
- Our own or assumed, and what is not there: formats.md lists them.
- Checks: `SWEEP_SPELLS=1 build/sweep2` (every map: the tables, every unit's list, the
  research, and with a caster of each kind put on the map every spell's effect, price,
  refusals and end; map 9's flag and the rider); `SWEEP_SPELLS2=1 build/sweep2` (the last
  seven and casters joining: price and shares, effect, refusals, ends, and Earth Form's four
  ways back); `make bot-ww2-spells` and `make bot-ww2-spells2` through the screen.

## Repair, Take resources, Buy influence, Hire
From WARWIND2.EXE's code (formats.md, "Repair, Take resources, Buy influence and Hire in the
bar"). In the engine (engine/sim.c, `simOrderRepair2`, `simOrderTake2`, `simOrderInfluence2`,
`simHireDirect2`):
- **Repair** is in the row of every unit that can build. It waits for a click on a building
  or a machine (vehicles, turrets, Bio-Droids and the like) of the unit's own side that is
  short of life; whose it is does not matter. The unit walks up and, standing next to it,
  adds 3 life for 3 resources about sixteen times a second until it is whole or the player
  cannot pay. A building at no life at all becomes the repairer's player's. A building that
  is still going up is not repaired. Only a Descendants' unit repairs type 103.
- **Take resources** is in the row of a unit standing in a store (town centres, storehouses
  and the like) whose owner has resources: it takes 100 to 999 of them out as a thing in its
  hands, which Store or a store of its own turns back into resources.
- **Buy influence** is in the leader's row: 2000 resources for 1000 influence, up to the
  limit of 5000.
- **Hire** is in the row of a selected unit that belongs to nobody: anyone of player 9's, and
  player 11's townspeople of the person's own side (the Humans' also for the Descendants). It
  costs 1500 resources, 1000 at full influence, plus the type's butanium, and needs supplies
  to spare where food is not used. A townsperson becomes its side's worker.
- Every unit hired, this way or by Persuade, adds 500 influence.
- A click with the other button on one of the player's own buildings that has a door, or on a
  store, sends the selected units inside.
- Our own or assumed, and what is not there: formats.md lists them.
- Checks: `SWEEP_CMDS=1 build/sweep2` (every map: who is offered what; buildings, machines
  and ruins repaired step by step with the price of every step; stores gone into and taken
  from; every leader buying; everybody who may be hired, hired); `make bot-ww2-cmds` through
  the screen.

## Fly, Land, Unload
From WARWIND2.EXE's code (formats.md, "Fly, Land and Unload; the pictures of vehicles and
fliers"). In the engine (engine/sim.c, `simOrderFly2`, `simOrderLand2`, `simOrderUnload2`):
- **Who flies:** the Viper, the WASP and the two satellites only fly; the Jump Troop and the
  Bio-Droid fly and walk. A map can start a flier in the air (23 Vipers and WASPs on the
  campaign maps do).
- **One that only flies** goes nowhere on the ground: Move is not in its row there. Fly takes
  it up on its square in half a second; told to go somewhere or to attack on the ground, it
  takes off first. In the air it goes over water, forest and buildings.
- **One that also walks** walks until it is told to fly and stays up until it is told to
  land. In the air, with something to attack in reach, it comes down first and fights on the
  ground, a unit or a building; where it cannot land (over water, over a building) it goes on
  towards the target and then to the nearest square in reach where it can (the last part is
  ours).
- **Land** is in the row of a unit in the air over a square it could stand on, so not over
  water or a building. The satellites never land.
- **What reaches a flier:** only attacks of the shooting kinds (ballistic, shotgun, the lob of
  kind 3, missile). A unit that fights by hand, with flame, freeze or laser lets go of a
  target in the air.
- **Unload** is in the row of a vehicle with riders. It waits for a click: on a square next
  to the vehicle it turns that way and the riders get out, the first in front of it and the
  others on clockwise; farther off it goes there first. A rider that finds no square stays in
  with those after it. Emptied, the vehicle is nobody's, shows its empty picture and, if it
  was in the air, is on the ground; whoever gets in next takes it.
- Nobody gets into a vehicle in the air. A unit in the air repairs nothing and takes no
  resources.
- **Pictures:** vehicles now show the game's own frames (two a direction, firing, wreck,
  empty, in the air, taking off). Before this step the engine used War Wind 1's layout for
  them, which showed wrong pictures.
- Our own or assumed, and what is not there: formats.md lists them (above all: a flier still
  holds its square on the ground, and nothing is drawn above everything else yet).
- Checks: `SWEEP_FLY=1 build/sweep2` (every map: what is in the air as it starts, who is
  offered what, every unit's picture at every step; on open ground a Viper, riders, a Jump
  Troop, a Bio-Droid and a satellite through every rule above); `make bot-ww2-fly` through
  the screen.

## Berserk, Explore, Waypoint

Read from the game's code (formats.md, "Berserk, Explore, Waypoint and Unmorph").

- **Berserk** (the Raging Spirit, once): for 250 steps nothing hurts it, its blows do twice
  the damage and come a quarter sooner, and it walks faster. Then it dies.
- **Explore** waits for a click; the unit wanders off that way in legs of seven squares,
  turning where it cannot go on, until its next order. It still fights by its stance.
- **Waypoint** makes the next left clicks way points, as ALT does: four at most, each within
  50 squares of the one before, for up to sixteen beings and vehicles that are standing. A
  second click on the last point sends them off; a click on a selected unit makes it a patrol.
- Our own or assumed: formats.md lists them.
- Checks: `SWEEP_LAST=1 build/sweep2` (every map: who is offered Berserk and Explore; on open
  ground a Raging Spirit's whole 250 steps in a fight, an explorer and what ends it, the way
  point limits, four points walked in order and a patrol's two laps); `make bot-ww2-last`
  through the screen.

## Burrow

Read from the game's code (formats.md, "Burrow").

- **Burrow** is in the Burrower's row and waits for a click on the map. It aims for that
  square or, where it could not stand there, the nearest one back towards itself.
- It goes under where it stands (five frames), travels under trees, water and buildings, and
  comes up at the end (the same frames backwards), with whoever is in it.
- From going under until it is up again it takes no orders, has no commands, cannot be
  attacked, and mines and fences do not touch it.
- Our own or assumed: formats.md lists them (above all: it still holds its square under the
  ground, so it goes round other units; it is not drawn while under).
- Checks: `SWEEP_BURROW=1 build/sweep2` (every map: who is offered it; on open ground a
  Burrower with a rider across the ground past a unit sent at it, on the spot, onto a square
  that is taken meanwhile, and at the nearest water); `make bot-ww2-burrow` through the
  screen.

## Tame, Pacify, Mount

Read from the game's code (formats.md, "Tame, Pacify and Mount"). All three go by the Animal
handling skill.

- **Level 1 and up:** creatures do not go for the unit by themselves.
- **Pacify** (level 2 and up) waits for a click on a being. The unit walks up; a creature
  stops what it is doing and is evasive from then on. On anybody else nothing happens.
- **Tame** (level 3 and up, while the unit has fewer tamed animals than its level less 2)
  waits for a click on a being that is nobody's and is an attack. At every blow the animal
  becomes the player's with a chance of 60 in 100 at level 3 (90 at 4), and the blow lands all
  the same, so a weak animal can die first. When the animal dies or is taken away, the unit
  may tame another.
- **Mount** is in the Cavalier's row and waits for a click on a Bonca, whoever's. The Cavalier
  walks up and the two are one unit, the mounted Cavalier, of the Cavalier's player: the
  Bonca's share of life carries over, and what the Cavalier held is the mount's.
- **Unload** on a mounted Cavalier puts the Cavalier down beside it. The Bonca is its old
  owner's again (nobody's, for a wild one) and what the mount held lies on the ground.
- A mounted Cavalier does not get into a vehicle (ours, assumed: the engine let it in with its
  rider inside, which the bots found).
- **A mount that is killed** leaves its Cavalier on foot (from the game's help; not found in
  its code).
- **Leavings:** with Use Food a dead Bonca or Elder Bonca leaves Supplies worth 400-599; a
  dead Ionic Brakus always leaves Resources worth 600-999.
- **In the air:** a target in the air is 20 in 100 harder to hit.
- Our own or assumed, and what is not there: formats.md lists them (above all: how a Rook is
  made was not found, and computer players use none of this).
- Checks: `SWEEP_ANIMALS=1 build/sweep2` (every map: who is offered what, the map's own
  mounted Cavaliers off and on again; on open ground a creature and whom it picks, Pacify,
  Tame with the tamer's count, Mount, the ride, getting off, a mount killed, the leavings);
  `make bot-ww2-animals` through the screen.

## Campaign missions
From WARWIND2.EXE's code (formats.md, "What a mission asks for"): a mission is lost when the
leader dies and won when its goal record holds, tested once a second here (the game: every
10 s). In the engine (engine/victory.c, `victoryCampaign2`):
- The goals that are checked: buildings to own, own units to have, no enemy unit left of a race
  or side, objects of a type gone, the leader at the end marker, units, vehicles and buildings
  brought to a place, players left without buildings, no creature left, everybody rescued.
- Things to bring count where they lie in the place, or in the hands of a unit standing there,
  or of a passenger of a vehicle standing there.
- Map 9 is won only after player 2's Prime Minister has been under a Soothing Voice (and the
  map's goal is met). He starts in a vehicle; he gets out when it is lost.
- Lost as well when a unit or vehicle that has to live dies (the map marks them), whoever
  owns it.
- Map 23 has two parts: once players 2 and 3 have no units left, the person's Obblinox go
  over to player 2 and fight; only then is the goal tested. Not there: the other way into
  the second part, ordering an attack on one's own Obblinox.
- Talk to: a selected unit that has something to say (17 on the campaign maps, most of them
  not the person's) offers the command in its row, opened with the right button; its words
  stand in a box and the game stands still until a click or a key. The box is a plain one and
  the spoken line is not played.
- Not modelled: an enemy whose stance makes it harmless does not count as left in the game;
  here every enemy unit of the race or side counts.
- Rescue: player 10's units, vehicles and buildings go over to the person when one of their
  units comes next to them, as the game has it. Only where somebody is at the machine.
- The leader: the person's unit of a leader's type, else whoever of theirs stands on the map's
  start marker, else a new leader of the side's first type put there (assumed for the later
  maps, where the game brings the leader of the map before).
- Only the players the game's set-up makes whole computer players build and attack; the
  others' units act by their stances (see "Stances").
- After "Victory" a click brings the map the game goes on to (formats.md, "The order of the
  maps"); on seven maps the question with its two answers comes first, answered by a click
  or the keys 1 and 2. After "Defeat" the same map again. A campaign that is over ends the
  program for now. Map 10 goes on to 12 when its trader has sold the map's quest object,
  else to 11. Assumed: map 44's first place always ends the campaign.
- **The mission's words.** Every campaign map that is not a loaded game begins standing
  still under a box with its words (objective, restrictions, story) and the question whether
  to start; after the choosing screen where there is one. Yes or the key y starts the map; No
  or the key n leaves the mission (the game goes to its main menu). Ours: Enter for yes and
  Escape for no; the box kept on the screen for the two longest texts (formats.md, "The words
  before a map, and the game's boxes"). Not there: reading them again during the map (not
  looked for in the game's code); the short objective stays in the bottom bar.
- **Traders** (maps 10, 14, 19 and 26; formats.md, "The trader"). A selected unit that sells
  offers Purchase in its row, whoever owns it. Its list stands in a box and the game stands
  still: Rations 500, Work Tools 1500, Medical Kit 2000, Shield Armor 2500 resources; on
  map 10 a quest object as well (3000; having bought it, the campaign goes on to map 12),
  on map 26 the keys (3000, once); on map 19 one quest object alone, for nothing, after
  which the trader sells no more. A click on a line buys it: the trader needs a hand free,
  the person the resources (said if not), and the thing is put down beside the trader
  with whatever else it held. The last line, Escape or the right button: nothing bought.
- **Map 26's keys.** Buying them puts the riders out of player 2's vehicle, which is then
  nobody's; only a unit that carries the keys can get into it (and it is the person's
  from then on).
- **Maps 24 and 28: the convoys.** Player 2's units and vehicles are aggressive and walk a
  fixed route, on 24 from the start, on 28 after about three minutes (3000 of the game's
  steps). One that sees a unit or vehicle of the person's gives the route up and fights,
  unless it has no attack. One that reaches the route's end leaves the map: on 24 that
  loses the mission, on 28 only when it is the truck the goal names (destroying it wins).
  Ours: a unit that has stopped as near to a route square as it can get counts as there.
- **Map 18.** When player 2's leader dies its other units scatter, each in a direction
  taken by chance, seven squares at a time. Simplified from the game's wandering (which
  zigzags and turns by its own table); they still fight what they see.
- A carried quest object that leaves the map with a unit loses the mission, as in the game.
- Not there: map 33's case (it cannot come up with the shipped map), the films, the
  tutorials' words.

## What a map allows
From WARWIND2.EXE's code (formats.md, "What a map lets a side make"): a map names the unit and
building types nobody may make on it. In the engine (engine/sim.c, `simForbidden2`,
`simBuildingForbidden2`):
- A forbidden unit type is trained by nobody, the computer's players included.
- A forbidden building is not in the person's list of things to build, a building of theirs
  is not made greater when it or its greater form is forbidden, and a research is not offered
  to them when the unit it is for is forbidden.
- The computer's players build what they like, as in the game, where only the panel asks.
- Seen on the screen: where everything is forbidden (map 1) Build opens an empty list. What
  the game shows there was not looked at.
- A forbidden machine is not offered in a builder's list either ("The machines a builder
  makes").

## From map to map
From WARWIND2.EXE's code (formats.md, "From map to map: leaders and kept units"). In the engine
(engine/hall.c, engine/sim.c `simLeaderStart2`, `simLeadersBack2`, `simPlaceHeroes`):
- **Leaders.** After a win every living leader of the side's is stored: its type, its extended
  trainings and what it carries. On the next map every unit of the person's of a leader type
  gets its trainings and things back and is whole. The leader is the one on the start marker;
  where there is none, one of the types the map lets lead is made there.
- **Kept units.** After a win every living being the game would list may be put into one of
  eight places, with its trainings, stance and things (not the missions' own kinds 19-28).
  Before the next map up to that map's number of them are chosen; they come in on the map's
  hero places, in the places' order, whole, and have then left their places for good.
- **When it is asked.** Only on a map reached by a win, and only where there is something to
  choose: two or more possible leaders, or a map that takes units while some are kept or may
  be. A map started by itself begins with nothing kept. Played again after a defeat, the map
  asks again with the same units.
- **Ours:** the screen (our own layout in a box of the game's pieces; the game's own is not read). The game has the player pick
  the leader before each such map; here the one who led last is marked and may be changed. A
  right click on a place swaps it with the unit shown. Units are put on the places in the
  order of the eight places, not into numbered mission places.
- **Assumed:** a leader's skills are its extended trainings, which is all the engine keeps of
  them. The vehicles beside hero places (maps 17, 29, 38, 42) are the person's from the
  start, and kept units come on foot; in the game they belong to whoever comes in beside them.
- **Not there:** the fresh second leader of a side has nothing stored until it has lived
  through a win (the game stores a new one of each type on the first map: the same thing, as a
  new one has nothing); the leader going aboard a vehicle on its square; the mounted
  Cavalier's things going to its other unit; the two bytes that pin the leader; resources,
  which the game does not carry either.

## Open
- Training and build times; resource harvest rates; how fast influence rises by itself.
- Speed and rate-of-fire levels as numbers (squares per second, seconds per attack).
- Which buildings research and train what for each faction (the faction building pages).
- Everything here is from the help; none of it is checked in-game yet.
