#!/usr/bin/env python3
"""ww2skirmish: a War Wind II custom game set up from its main menu, through the screen.

    ww2skirmish.py [--asan] [--ww2 DIR] [--out DIR]

The main menu's multi-player button opens our list of DATA/NETWORK's maps by title (the original
sets these up in a Windows wizard). The list scrolls; a map is picked; Start opens its set-up
with a line for each slot the map has. On "One of Each" (four slots any side may take) the
player takes slot 2 and closes slot 3. Start puts them on the map as player 2: slot 3's side
is not there, slots 1 and 4 are the computer's. Back on the menu, Escape and the main menu
button go back one screen each. Exits 1 if a step did not do what it should.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ww2campaigns import check, bad
from ww2menu import MenuGame, press, centre

MAP = "1OFEACH.LVL"


def buttons(g):
    return {int(e[0]): tuple(int(v) for v in e[1].split(",")) for e in (x.split(":") for x in g.s.get("btn", "").split(";") if x)}


def click(g, b):
    x0, y0, x1, y1 = buttons(g)[b]
    g.send("click %d %d L" % ((x0 + x1) // 2, (y0 + y1) // 2)); g.send("wait 3"); g.send("report")


def setup(g):              # me, who[1..8], race[1..8], tag
    me, who, race, tag = g.s.get("setup", "0:00000000:00000000:").split(":")
    return int(me), [int(c) for c in who], [int(c) for c in race], tag


def titles(ww2):
    import glob
    t = []
    for f in glob.glob(os.path.join(ww2, "DATA", "NETWORK", "*.LVL")):
        with open(f, "rb") as h:
            b = h.read(0x4a)
        t.append((b[0x0a:0x4a].split(b"\0")[0].decode("latin1"), os.path.basename(f)))
    return [f for _, f in sorted(t, key=lambda x: x[0].lower())]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "bot-ww2-skirmish"))
    a = ap.parse_args()
    a.out = os.path.abspath(a.out)
    exe = os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh")
    os.makedirs(a.out, exist_ok=True)
    g = MenuGame(exe, a.ww2, a.out)
    order = titles(a.ww2)

    g.send("wait 2"); g.send("report")
    check(g, g.s.get("scr") == "menu:main", "War Wind II's main menu (%s)" % g.s.get("scr"))
    press(g, 0)
    check(g, g.s.get("scr") == "menu:scenarios", "the multi-player button opens the list of maps (%s)" % g.s.get("scr"))
    check(g, int(g.s.get("scen", 0)) == len(order) == 31, "with every map of DATA/NETWORK (%s of %d)" % (g.s.get("scen"), len(order)))
    g.send("move 20 20"); g.send("wait 2"); g.shot("list")
    g.send("key esc"); g.send("wait 3"); g.send("report")
    check(g, g.s.get("scr") == "menu:main", "Escape goes back to the main menu (%s)" % g.s.get("scr"))
    press(g, 0)
    b = buttons(g)
    check(g, all(1000 + k in b for k in range(19)) and 1019 not in b and 504 in b, "nineteen maps show at a time, and the way to network play under them")
    click(g, 32); click(g, 32)
    check(g, g.s.get("top") == "2", "the lower arrow scrolls down (top %s)" % g.s.get("top"))
    click(g, 31)
    check(g, g.s.get("top") == "1", "the upper arrow scrolls up (top %s)" % g.s.get("top"))
    k = order.index(MAP)
    while 1000 + k not in buttons(g):
        click(g, 32 if k >= int(g.s.get("top")) else 31)
    click(g, 1000 + k)
    check(g, g.s.get("pick") == str(k), "a click picks a map (%s, wanted %d)" % (g.s.get("pick"), k))
    click(g, 0)
    me, who, race, tag = setup(g)
    check(g, g.s.get("scr") == "menu:setup" and tag == MAP, "Start opens its set-up (%s, %s)" % (g.s.get("scr"), tag))
    check(g, me == 1 and who[:5] == [1, 2, 2, 2, 0] and race[:4] == [4, 4, 4, 4],
          "the player in slot 1, the computer in 2 to 4, no slot 5, the map's races (%s)" % g.s.get("setup"))
    check(g, all(300 + p in buttons(g) for p in (1, 2, 3, 4)) and 305 not in buttons(g), "a line for each of the map's four slots")
    g.send("move 20 20"); g.send("wait 2"); g.shot("setup")
    for _ in range(3):                                 # computer, closed, you
        me, who, _, _ = setup(g)
        if me == 2:
            break
        click(g, 302)
    me, who, _, _ = setup(g)
    check(g, me == 2 and who[0] == 2, "clicks on slot 2 make it the player's, and slot 1 the computer's (%s)" % g.s.get("setup"))
    click(g, 303)
    me, who, _, _ = setup(g)
    check(g, who[2] == 0, "a click closes slot 3 (%s)" % g.s.get("setup"))
    for p in (1, 4):
        while setup(g)[1][p - 1] != 0:
            click(g, 300 + p)
    click(g, 0)
    check(g, g.s.get("scr") == "menu:setup", "without a computer opponent Start does nothing (%s)" % g.s.get("scr"))
    g.send("move 20 20"); g.send("wait 2"); g.shot("not-ready")
    while setup(g)[1][0] != 2:
        click(g, 301)
    while setup(g)[1][3] != 2:
        click(g, 304)
    me, who, _, _ = setup(g)
    check(g, me == 0, "cycling slot 1 through \"You\" took the player out of slot 2 (%s)" % g.s.get("setup"))
    while setup(g)[0] != 2:
        click(g, 302)
    me, who, _, _ = setup(g)
    check(g, me == 2 and who[:4] == [2, 1, 0, 2], "slot 1 and 4 the computer's, 2 the player's, 3 closed (%s)" % g.s.get("setup"))
    click(g, 18)
    check(g, g.s.get("scr") == "menu:scenarios", "the main menu button goes back to the list (%s)" % g.s.get("scr"))
    click(g, 0)
    me, who, _, _ = setup(g)
    check(g, g.s.get("scr") == "menu:setup" and me == 1, "Start opens the set-up afresh (%s)" % g.s.get("setup"))
    while setup(g)[0] != 2:
        click(g, 302)
    while setup(g)[1][2] != 0:
        click(g, 303)
    g.send("key return"); g.send("wait 10"); g.send("report")
    check(g, g.s.get("scr", "").startswith("play") or g.s.get("map", "").endswith(MAP), "Enter starts the game (%s, %s)" % (g.s.get("scr"), g.s.get("map")))
    check(g, g.s.get("map") == "NETWORK/" + MAP and g.s.get("me") == "2", "on %s as player 2 (%s, me %s)" % (MAP, g.s.get("map"), g.s.get("me")))
    own = [int(c) for c in g.s.get("owners", "0,0,0,0,0,0,0,0,0,0,0").split(",")]
    check(g, own[3] == 0 and own[1] > 0 and own[2] > 0 and own[4] > 0, "slot 3's side is not on the map; 1, 2 and 4 are (%s)" % own)
    ai = {int(e.split(":")[0]): e.split(":") for e in g.s.get("ai2", "").split(";") if e}
    on = sorted(p for p, e in ai.items() if p and e[3] == "1")
    check(g, on == [1, 4], "the computer plays 1 and 4 (%s)" % on)
    g.send("wait 300"); g.send("report"); g.shot("play")
    own = [int(c) for c in g.s.get("owners", "0,0,0,0,0,0,0,0,0,0,0").split(",")]
    check(g, own[2] > 0 and own[3] == 0, "ten seconds later the player still has units and slot 3 none (%s)" % own)
    g.send("quit")
    g.p.wait(timeout=60)
    print("ww2skirmish: %d failed" % len(bad))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
