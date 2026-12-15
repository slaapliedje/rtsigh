# Network play, orders and replays (ours)

The original games play over IPX with a Windows dialog to set up; none of that is copied. The
engine's way, here, is the usual one for real-time strategy games: every machine runs the whole
game, and only the players' orders travel. The same orders applied at the same steps make the
same game everywhere, because the simulation is integer-only and draws its random numbers from
its own generator (`Sim.rng`), with nothing taken from the clock or the machine.

## Orders (engine/order.h, engine/order.c)

Everything a player does to the game is an `Order`: the player, what (`ORD_`), up to eight
numbers, the units that were selected, and the step (`tick`) it takes effect at. The interface
(main.c) never calls the sim's order functions itself; it builds an order and gives it. An
order is applied before the step its tick names: after the step that brought the game to that
tick and before the computer players and the sim run again.

What only the giver knows is decided when the order is given and carried in it: what its
player has explored (whether a click on a building attacks it, which source a click mines), the
square the mouse was on, which unit's bar was open. Everything else is decided when the order
is applied, on the state every machine shares. That is why several of the interface's chains
are one order each: a right click on the ground (`ORD_GROUND`) tries the group move (with
CTRL), getting into a vehicle, the Workbots to butanium, attacking another's building, picking
up a thing, mining, repairing a ruin, carrying on with a site, going into a building, and
otherwise walks there, in that order, and stops at the first that the selection takes.

The units an order carries are its selection while it is applied: each machine's own
selection is put aside and put back afterwards (the units the order took out of the selection,
such as one that boarded a vehicle, leave it on the giver's machine too). The selection itself
is not part of the game: the sim reads it only inside the order functions.

The answer to an order (not enough resources, no room, and so on) goes back to the player who
gave it, in the game's words, when it is applied.

Also orders, because they change the game: the cheats that do (resources, influence, building
at once, the Inns filling fast), the bots' shortcuts (`set res` and the like), and the hit
chance the difficulty setting gives each side and, in War Wind, the change to the damage it takes
(given whenever the setting changes; the damage change is never used in a network game, as in
WW.EXE).

Things the sim keeps that are not the game, and that each machine may have differently: the
selection, the things' `hidden` flags (what the player sees; the sim never reads a unit's), the
events list and the "news" the interface takes off it.

## Record and replay (--record FILE, --replay FILE)

`--record FILE` writes `FILE.sav`, the game as it stands at its first step (an ordinary saved
game), and then `FILE`:

    "RTSR" 1 0 0 0
    records, each one kind byte and its data:
      'O' length (2 bytes, low first), the order (orderPack: tick, player, op, report, count,
          eight 32-bit numbers, the units; little-endian)
      'S' tick (4), sum (4)     every ten game seconds
      'E' tick (4), sum (4)     the end of the map (another map, the menus, or quitting)

The sum (`orderSum`) covers every unit's place, life, state, type, owner, target and path
length; each side's stocks, discoveries and hit chance; every thing's life and owner; the
switches the cheats set; the random generator and the step.

`--replay FILE` loads `FILE.sav`, applies each order before the step it was given at, ignores
the orders the player gives meanwhile, and checks each sum. It says on the standard output, and
in the bots' report (`replay=on|same|differs`), whether it was the same game to the end. A
record with one order changed (a selected unit sent to another square) is found out at the
next sum.

`make bot-replay` has monkeys play twelve maps of both games with `--record`, then replays
each record under the memory checker; every one must be the same game.

## Playing over the network

From the menus (ours): each War Wind's list of custom games has a way to network play's screen,
War Wind 1's "NETWORK GAME" under the list, War Wind II's last line of the list. The screen has
the player's name and an address to click and type in, "Host a game" and "Join the game at the
address" (Accept or Start, or Enter, join too); Back goes back to the list. The name and the
address are kept in network.cfg beside the options. What goes wrong (no one hosting there, the
host gone, the host's machine with another War Wind) is said on that screen, which a joined
machine comes back to when it leaves a lobby; the host going back past its list stops hosting.

Or from the command line, straight to the lobby:

    rtsigh --host [--port N] [--name NAME] DIR          hosts a game (port 47112 unless --port)
    rtsigh --join ADDRESS[:PORT] [--name NAME] DIR      joins it

`--port` also sets the port the menus' Host uses, and Join's when the address names none.

The host goes to the list of custom games and picks a map as for a game alone; its set-up
screen is the lobby. Every machine that joins sees the host's set-up as it changes, says what
it is waiting for under the slots, and takes a slot by clicking it (one slot a machine; a slot
another machine has shows its player's name on every screen). The host starts when it likes:
a person at another machine counts as an opponent. Both War Winds play over the network; the
two must be the same game (a machine with the other War Wind is told so).

The protocol (engine/net.c, over platform/net.h's TCP):

- Each message is a length, a kind byte and its data. A machine says hello with the protocol's
  version and its name; the host answers with the machine's number, or why not (another version,
  a game already begun, full: eight machines at most).
- The lobby: the host sends the set-up (the map, its scenario, who has each slot: closed, the
  computer or a machine, and the race) whenever it changes; a machine asks for a slot.
- The start: every machine loads the map, and checks a sum of what it loaded (the map's ground
  and units, the game's tables) against the host's. A machine whose files differ leaves.
- The game: a machine sends each order to the host. The host gives the orders a step four ahead
  of its own (133 ms) and sends every machine, as it goes, the steps it may run with the orders
  for them, in the one order every machine applies them in. It grants no more than twelve
  steps past the slowest machine, so a slow machine slows the game rather than falling behind;
  a machine that is behind runs three steps a frame until it has caught up. A step's orders
  are applied before it, the answer to an order going to the player who gave it.
- Every ten game seconds each machine sends the host the sum of its game (orderSum). If one
  differs, the host stops the game on every machine and says whose differed, and at which step.

In a network game (all ours):

- The game runs at 30 steps a second whatever Game Speed says, and does not wait for anyone:
  the game menu, the options, the help, a trader's list or a unit's words leave the others
  playing, and there is no tactical pause.
- No cheats, no loading a saved game, no restarting the map.
- Only the host's difficulty setting counts, and it counts for every person.
- A unit's words, and "no way to the building site", show only to its own player.
- The sim keeps which players are persons (Sim.humans): only a person's units take on the
  creatures by themselves, and the map's lists of what may be built are a person's. Saved
  games are version 36 for it.
- A machine that leaves (its player quits, or loses and leaves the end screen) hands its side
  to the computer; the others play on and are told so. The host puts a handover order
  (ORD_HANDOVER, player 0, which no other machine may send) in with the others, so every machine
  makes the change at the same step: the side is no longer a person's (Sim.humans), and the
  computer player starts on it as it would for a computer slot on a map played on its own
  (War Wind 1: our player, balanced and active, its race from its units, no wave at once; War
  Wind II: the game's build plan for the map's production for that slot, going out). The host
  leaving still ends the game for everyone.

`make nettest` plays the game on a host and a machine that joins it, in two processes without a
screen, with random orders on both and the joining machine running slower; the two must be the
same game at the end, and a game changed on one machine must be found out at the next sum.
`make bot-net` does it with two engines and bots at both: first through the menus (opening the
network screen, typing the address, joining where no one hosts, hosting, joining, leaving and
joining again, the host stopping), then the lobby, taking a slot, the start,
4000 steps of play with random orders on both sides in both War Winds, and one machine leaving.
`make nettest` also has a third machine join as player 3 and leave a third of the way in: the
host and the other machine must still end as the same game, with the computer playing player 3
on both and having done something for it.

## On the V4

platform/net_amiga.c does the same as net_posix.c through bsdsocket.library (Roadshow on
CoffinOS; any stack with that library should do), opened at the first call; without a stack
running, Host and Join say so. `make v4-net V4_HOST=... V4_ME=...` (tools/bot/netv4.py) plays a
War Wind 1 game between this computer and a V4: the PC hosts with a bot, the V4 joins headless
from a file of commands, both give orders, and the host must find the same game at every sum.
With orders at a person's pace (2026-12-11) the two ran 4578 steps together, the V4 at about 60
steps a second. Getting there found three things:

- The check that both machines have the same files summed the unit and building tables as raw
  memory, which differs between byte orders and paddings. It sums them field by field now.
- The 68k build's square root gave 0 from 2^32 up, so a shot from more than ten squares away
  landed at once on the V4 only: bebbo's gcc tests a 64-bit value for zero after a 64-bit shift
  by the shift's last instruction's flags, which see only the low half. sim.c's isqrt counts its
  loop with an int now, and the V4 builds stop if a branch on equal or not-equal follows a
  roxr/roxl (Makefile). `v4bench ... orders` (players 1 and 2 giving random orders through
  order.c) is the comparison that found it: the "ai" games never fired from that far.
- A bot that gave hundreds of orders a step made the list of orders due grow until the V4 had no
  memory for it, and the orders it could not keep were dropped without a word. The list now
  drops the orders already taken, holds at most 65536, and an order that cannot be kept stops
  the game for everyone.

Saved games are not portable between the PC and the V4 (they are written in the machine's own
byte order), so a record made on one cannot be replayed on the other yet.

## On Windows

platform/net_win.c is the same again through Winsock 2 (started at the first call). `make win`
cross-builds build/win/rtsigh.exe with MinGW-w64; `make win-net` plays this computer's build
against the Windows build under Wine, once with each one hosting (2026-12-11: the same game for
over 3600 steps both ways, and the host plays on when the other leaves). Joining where nobody
hosts says "Could not reach the host: nobody is hosting there".

On Windows 10 itself (2026-12-12, a virtual machine joining this computer): the VM took slot 2,
the game ran 3000 steps with every sum the same, and when the VM quit the computer took its side.
`tools/bot/netv4.py --person [--join-wait S]` is the host's half of such a test: it waits for a
person on another machine to join and take slot 2, and tells them when to quit. Found there: the
window was twice 640x480 whatever the screen, so on a 1024x768 desktop its edges were off the
screen; it now takes the largest scale that fits (and asks Windows for real pixels, not its
desktop scaling).

## Still to come

- The host leaving: another machine could carry on as host.
- Saving a network game, and taking it up again on the same machines (and saved games and
  records that load on both byte orders).
- War Wind II: joined casters are the selected ones when a spell is cast in the step (sim.c's
  joins2), and each machine has its own selection, so a group cast can differ between machines.
- A Windows machine hosting (the firewall asks the first time; not tried yet).
