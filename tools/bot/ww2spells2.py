#!/usr/bin/env python3
"""ww2spells2: War Wind II's last spells and casters joining, through the screen.

    ww2spells2.py [--asan] [--ww2 DIR] [--out DIR]

Mission 1. Three Druids are put on the map in a row (the bots' shortcut "set unit") and
raised to spell level 6 ("set magic"). One alone: its list has the six spells of its kind, and
Resurrection (300 mana) is crossed. Pathfinder waits for a click on the map; a click on another
Druid puts the spell on it (report: fx=) for 15 mana. Earth Form from the second Druid's list
turns it into a tree at once: its command row is only Unmorph, a move order leaves it where it
stands, and a click on Unmorph turns it back. Then the three are selected together with a box:
Resurrection is no longer crossed, since their mana is counted together. (The rules' other cases
are in the sweep: SWEEP_SPELLS2=1 build/sweep2.) Exits 1 if a step did not do what it should.
The engine only gets mouse and key commands (engine/bot.h) and the shortcuts. Settings go to
OUT/home.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2last import Play

DRUID = 23
BTN_SPELL, CMD_CAST, UNMORPH = 10, 11, 24
PATHFINDER, EARTHFORM, RESURRECT = 0, 3, 5
EARTH, PATH = 8192, 16384             # the census's flags
FX_PATH, FX_EARTH = 1, 4               # report fx=: the spells on a unit
PX = 24


def spells2(exe, ww2, out, bad):
    t = Play(exe, ww2, out, 1, bad); g = t.g; check = t.check
    g.send("wait 12")

    def spells():     # kind, value, crossed, x, y
        return [b for b in entries(g.s.get("btn", "")) if b[0] == BTN_SPELL]

    def mana(i):
        u = t.unit(i)
        return u[6] if u else -1

    def cast_list(i):  # its command row, then Cast: its plates
        p, bar = t.bar(i)
        if not p or CMD_CAST not in bar:
            return None
        t.click(bar[CMD_CAST])
        return spells()

    home = [u for u in t.census() if not u[7] & (4 | 8)]
    if not check(g.s.get("scr") == "play" and bool(home), "mission 1 is on and the player has a unit standing"):
        t.end(); return
    x0, y0 = home[0][2], home[0][3]
    d = []
    for dy in range(-3, 4):                              # three free squares in a row near it, a square apart (pictures overlap)
        for dx in range(-6, 3):
            had = set(u[0] for u in t.census())
            ok = True
            for k in range(3):
                g.send("set unit %d" % ((x0 + dx + 2 * k) + 256 * (y0 + 3 + dy) + 65536 * (DRUID + 1)))
                if "err" in g.s:
                    ok = False
                    break
            new = [u[0] for u in t.census() if u[0] not in had and u[1] == DRUID]
            if ok and len(new) == 3:
                d = new
                break
        if d:
            break
    if not check(len(d) == 3, "three Druids are put in a row (%s)" % d):
        t.end(); return
    for i in d:
        if t.select(i):
            g.send("set magic 4"); g.send("wait 1")
    check(all(mana(i) == 100 for i in d), "each has its full mana (%s)" % [mana(i) for i in d])

    sp = cast_list(d[0])
    if check(sp is not None and [b[1] for b in sp] == [0, 1, 2, 3, 4, 5], "one Druid's list: the six spells of its kind (%s)" % sp):
        cr = {b[1]: b[2] for b in sp}
        check(not cr[PATHFINDER] and not cr[EARTHFORM] and cr[RESURRECT], "alone, Resurrection (300) is crossed, Pathfinder and Earth Form are not (%s)" % cr)
        g.shot("list")
        m0 = mana(d[0])
        b = [s for s in sp if s[1] == PATHFINDER][0]
        t.click((b[3], b[4]))
        check(g.s.get("pending") == str(2050 + PATHFINDER), "Pathfinder waits for a click on the map (%s)" % g.s.get("pending"))
        p = t.on_screen(d[1])
        t.click(p, 30)
        fx = {e[0]: e[2] for e in entries(g.s.get("fx", ""))}
        check(fx.get(d[1], 0) & FX_PATH and m0 - 15 <= mana(d[0]) <= m0 - 15 + 2, "a click on the second Druid: Pathfinder is on it (%s) for 15 mana (%d -> %d)" % (fx, m0, mana(d[0])))

    sp = cast_list(d[1])
    if check(sp is not None and EARTHFORM in [b[1] for b in sp], "the second Druid's list has Earth Form (%s)" % sp):
        b = [s for s in sp if s[1] == EARTHFORM][0]
        m0 = mana(d[1])
        t.click((b[3], b[4]), 4)
        u = t.unit(d[1])
        check(u and u[7] & EARTH and m0 - 75 <= u[6] <= m0 - 75 + 2, "a click: it is a tree at once, for 75 mana (%s)" % u)
        g.shot("tree")
        p, bar = t.bar(d[1])
        check(sorted(bar) == [UNMORPH], "a tree's command row is only Unmorph (%s)" % sorted(bar))
        if bar:
            t.close()
        u0 = t.unit(d[1])
        if t.select(d[1]):
            g.send("click %d %d R" % (p[0] + 3 * PX, p[1])); g.send("wait 40")   # a right click on the ground: the move order
        u = t.unit(d[1])
        check(u and (u[2], u[3]) == (u0[2], u0[3]) and u[7] & EARTH, "told to move, the tree stays where it is (%s)" % u)
        p, bar = t.bar(d[1])
        if check(UNMORPH in bar, "Unmorph is there (%s)" % sorted(bar)):
            t.click(bar[UNMORPH])
            u = t.unit(d[1])
            check(u and not u[7] & EARTH, "a click on Unmorph: it is itself again (%s)" % u)

    for i in d:                                          # the mana back, then the three together
        if t.select(i):
            g.send("set magic 4"); g.send("wait 1")
    t.on_screen(d[1])                                    # the view on the middle one: both ends from the same report
    own = {e[0]: (e[2], e[3]) for e in entries(g.s.get("own", ""))}
    p0, p2 = own.get(d[0]), own.get(d[2])
    if check(p0 and p2, "the three are on the screen"):
        g.send("click 20 300 L"); g.send("wait 2")
        g.send("drag %d %d %d %d" % (min(p0[0], p2[0]) - 30, min(p0[1], p2[1]) - 30, max(p0[0], p2[0]) + 30, max(p0[1], p2[1]) + 30))
        g.send("wait 2"); g.send("report")
        if check(g.s.get("sel") == "3", "a box round them selects the three (%s)" % g.s.get("sel")):
            g.send("click %d %d R" % p0); g.send("wait 2"); g.send("report")
            bar = {b[0]: (b[1], b[2]) for b in entries(g.s.get("bar", ""))}
            if check(CMD_CAST in bar, "their command row has Cast (%s)" % sorted(bar)):
                t.click(bar[CMD_CAST])
                cr = {b[1]: b[2] for b in spells()}
                check(RESURRECT in cr and not cr[RESURRECT], "selected together, Resurrection is offered: their mana counts together (%s)" % cr)
                g.shot("together")
                t.close()
    t.end()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2spells2"))
    a = ap.parse_args()
    exe = os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh")
    bad = []
    spells2(exe, a.ww2, os.path.abspath(a.out), bad)
    print("ww2spells2: %d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
