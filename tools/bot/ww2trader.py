#!/usr/bin/env python3
"""ww2trader: War Wind II's trader, through the screen.

    ww2trader.py [--asan] [--ww2 DIR] [--out DIR]

Mission 14 has a trader, not the player's, across water from where the player starts, so first
one of the player's units is put beside it (the bots' shortcut "set unit"). Then a click
selects the trader, the right button opens its commands and Purchase is among them; Purchase
puts its list on the screen (report: scr=shop, shop=) and the game stands still. A click
beside the lines does nothing; a click on a thing without the resources only says so; with
them the resources go down by its price, the thing lies by the trader and the game goes on.
The last line and Escape shut the list and buy nothing. (The keys of mission 26 and the other
maps' things are in the sweep: SWEEP_ORDERS=1 build/sweep2.) Exits 1 if a step did not do what
it should. The engine only gets mouse and key commands
(engine/bot.h) and the bots' shortcuts "set res" and "set unit". Settings go to OUT/home.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2mission import Game

PURCHASE = 26
RATIONS, TOOLS, MEDKIT, ARMOUR = 10, 13, 1, 8
PRICE = {RATIONS: 500, TOOLS: 1500, MEDKIT: 2000, ARMOUR: 2500}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2trader"))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    exe = os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh")
    bad = []
    g = Game(exe, a.ww2, os.path.abspath(a.out), 14)

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            bad.append(what); g.shot("fail%d" % len(bad))
        return ok

    def shop():       # kind, price, x, y; the last line is kind -1
        return entries(g.s.get("shop", ""))

    def res():
        return int(g.s.get("res", "0"))

    def things():
        return int(g.s.get("things", "0"))

    g.send("wait 12"); g.send("report")
    tr = entries(g.s.get("traders", ""))
    if not check(g.s.get("scr") == "play" and len(tr) == 1 and tr[0][3] != 1, "mission 14 is on and has one trader, not the player's (%s)" % g.s.get("traders")):
        return 1
    unit, sx, sy = tr[0][0], tr[0][1], tr[0][2]

    def census():     # unit, type, sx, sy, ...: every one of the player's
        g.send("census")
        return entries(g.s.get("all", ""))

    def near():       # the player's units within 4 squares of the trader
        return [u for u in census() if max(abs(u[2] - sx), abs(u[3] - sy)) <= 4]

    # ---- somebody has to be there: the trader is out of sight, across water (the bots' shortcut "set unit")
    mine = census()
    g.send("look %d %d" % (mine[0][2], mine[0][3])); g.send("report")
    f = [e for e in entries(g.s.get("own", "")) if e[0] == mine[0][0]]
    if not check(bool(f), "one of the player's units is in view (%s)" % g.s.get("own")):
        return 1
    g.send("click %d %d L" % (f[0][2], f[0][3])); g.send("report")
    for dx, dy in ((1, 1), (0, 1), (1, 0), (-1, 1), (1, -1), (0, -1), (-1, 0), (-1, -1)):
        if 0 <= sx + dx < 128 and 0 <= sy + dy < 128:
            g.send("set unit %d" % (sx + dx + 256 * (sy + dy)))
            if near():
                break
    if not check(bool(near()), "one of the player's units is put beside the trader (%s)" % near()):
        return 1
    g.send("wait 60")
    g.send("look %d %d" % (sx, sy)); g.send("report")
    there = [e for e in entries(g.s.get("foes", "")) if e[0] == unit]   # unit, type, owner, x, y: the others' in view
    if not check(bool(there), "the trader is in view now (%s)" % g.s.get("foes")):
        return 1
    x, y = there[0][3], there[0][4]

    def open_list():
        g.send("click %d %d L" % (x, y)); g.send("wait 2"); g.send("report")
        if g.s.get("sel") != "1":
            return None
        g.send("click %d %d R" % (x, y)); g.send("wait 2"); g.send("report")
        bar = [b for b in entries(g.s.get("bar", "")) if b[0] == PURCHASE]
        if not bar:
            return None
        g.send("click %d %d L" % (bar[0][1], bar[0][2])); g.send("wait 20"); g.send("report")
        return shop()

    tick0 = None
    sh = open_list()
    if not check(sh is not None and g.s.get("scr") == "shop", "a click selects the trader, the right button opens its commands, and Purchase puts its list up (%s, bar %s)" % (g.s.get("scr"), g.s.get("bar"))):
        return 1
    check([e[0] for e in sh] == [RATIONS, TOOLS, MEDKIT, ARMOUR, -1] and [e[1] for e in sh[:-1]] == [PRICE[e[0]] for e in sh[:-1]],
          "the list: Rations, Work Tools, Medical Kit and Shield Armor at their prices, then nothing (%s)" % g.s.get("shop"))
    tick0 = g.s["tick"]
    g.send("move %d %d" % (sh[2][2], sh[2][3])); g.send("wait 20"); g.send("report")
    check(g.s["tick"] == tick0 and g.s.get("scr") == "shop", "the game stands still while it is up (tick %s after %s)" % (g.s["tick"], tick0))
    g.shot("list")
    g.send("click 60 60 L"); g.send("wait 2"); g.send("report")
    check(g.s.get("scr") == "shop", "a click beside the lines does nothing (%s)" % g.s.get("scr"))

    g.send("set res 100"); g.send("report")
    t0 = things()
    g.send("click %d %d L" % (sh[0][2], sh[0][3])); g.send("wait 2"); g.send("report")
    check(g.s.get("scr") == "shop" and res() == 100 and things() == t0 and g.s.get("msg", "") != "",
          "Rations without the resources: it only says so (%r), resources %d, things lying %d of %d" % (g.s.get("msg"), res(), things(), t0))

    g.send("set res 4000"); g.send("report")
    g.send("click %d %d L" % (sh[0][2], sh[0][3])); g.send("wait 3"); g.send("report")
    check(g.s.get("scr") == "play" and res() == 4000 - PRICE[RATIONS] and things() == t0 + 1,
          "with them: %d less (%d left), one more thing lying (%d -> %d), the game goes on (%s)" % (PRICE[RATIONS], res(), t0, things(), g.s.get("scr")))
    g.send("wait 10"); g.send("report")
    check(g.s["tick"] != tick0, "and the clock runs again (tick %s)" % g.s["tick"])

    sh = open_list()
    if check(sh is not None and len(sh) == 5, "the list comes up again (%s)" % g.s.get("shop")):
        t0 = things()
        g.send("click %d %d L" % (sh[3][2], sh[3][3])); g.send("wait 3"); g.send("report")
        check(g.s.get("scr") == "play" and res() == 4000 - PRICE[RATIONS] - PRICE[ARMOUR] and things() == t0 + 1,
              "Shield Armor: %d less (%d left), one more thing lying (%d -> %d)" % (PRICE[ARMOUR], res(), t0, things()))
        g.shot("bought")
    sh = open_list()
    if check(sh is not None and len(sh) == 5, "and again (%s)" % g.s.get("shop")):
        r0, t0 = res(), things()
        g.send("click %d %d L" % (sh[-1][2], sh[-1][3])); g.send("wait 3"); g.send("report")
        check(g.s.get("scr") == "play" and res() == r0 and things() == t0, "the last line shuts it and buys nothing (%s, resources %d)" % (g.s.get("scr"), res()))
    sh = open_list()
    if check(sh is not None and g.s.get("scr") == "shop", "up once more (%s)" % g.s.get("scr")):
        r0, t0 = res(), things()
        g.send("key esc"); g.send("wait 3"); g.send("report")
        check(g.s.get("scr") == "play" and res() == r0 and things() == t0, "Escape shuts it and buys nothing (%s)" % g.s.get("scr"))

    g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)
    errs = open(os.path.join(a.out, "stderr.txt")).read()
    if "ERROR" in errs or "runtime error" in errs:
        print("FAIL the memory checker spoke:\n" + errs[-2000:]); bad.append("memory checker")
    print("ww2trader: %d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
