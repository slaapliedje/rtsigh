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
chance the difficulty setting gives each side (given whenever the setting changes).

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

## Still to come

- Two or more machines: the host gathers the orders, gives each a step a little ahead, and
  sends every step's orders to every machine, which runs a step only when it has them
  (lockstep, over TCP). Every machine sends its sum now and then; a difference stops the game.
  A lobby on the set-up screen: hosting, joining by address, who plays which slot.
- What a network game must not do: stand still for one player (the tactical pause, a trader's
  list, a unit's words), cheat, or take the hit chance from each machine's own setting.
- More than one person on a map: the sim's `human` is one player; the rules that treat the
  person's units apart (which units fight back by themselves, what a map forbids) must take
  every person.
- The V4: TCP through bsdsocket.library.
