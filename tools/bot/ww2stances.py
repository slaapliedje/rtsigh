#!/usr/bin/env python3
"""ww2stances: the four stance buttons of a War Wind II unit's panel, through the screen.

    ww2stances.py [--asan] [--ww2 DIR] [--out DIR] [--level N]

Selects the player's leader on a mission (level 15 by default): the panel must offer the four
stance buttons, and a click on each must give the unit that stance. The engine only gets mouse
and key commands (engine/bot.h); what happened is read from its report. Exits 1 if a step did
not do what it should. Settings go to OUT/home.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2mission import Game

BTN_STANCE = 6
NAMES = ["aggressive", "defensive", "reactive", "evasive"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2stances"))
    ap.add_argument("--level", type=int, default=15)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    g = Game(os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh"), a.ww2, os.path.abspath(a.out), a.level)
    bad = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            bad.append(what); g.shot("fail%d" % len(bad))
        return ok

    def buttons():
        return [[int(x) for x in b.split(":")] for b in g.s.get("btn", "").split(";") if b]

    g.send("wait 12"); g.send("report")
    lead = g.three("lead")
    if not check(g.s.get("scr") == "play" and lead[0] >= 0, "the mission is on, with a leader (%s)" % lead):
        return 1
    g.send("look %d %d" % (lead[1], lead[2])); g.send("report")
    me = [u for u in entries(g.s.get("own", "")) if u[0] == lead[0]]
    if not check(bool(me), "the leader is in view"):
        return 1
    g.send("click %d %d L" % (me[0][2], me[0][3])); g.send("wait 2"); g.send("report")
    st = [b for b in buttons() if b[0] == BTN_STANCE]
    first = int(g.s.get("stance", "-1"))
    if not check(len(st) == 4 and [b[1] for b in st] == [0, 1, 2, 3] and 0 <= first <= 3, "its panel has the four stance buttons; it is %s" % (NAMES[first] if 0 <= first <= 3 else first)):
        return 1
    for k in (3, 1, 2, 0, first):
        g.send("click %d %d L" % (st[k][3], st[k][4])); g.send("wait 2"); g.send("report")
        check(g.s.get("stance") == str(k), "a click on button %d makes it %s (%s)" % (k + 1, NAMES[k], g.s.get("stance")))
        if k == 3:
            g.shot("evasive")
    g.send("wait 60"); g.send("report")
    check(g.s.get("scr") == "play", "and the game goes on (%s)" % g.s.get("scr"))
    g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)
    err = open(os.path.join(a.out, "stderr.txt")).read()
    check("ERROR" not in err and "runtime error" not in err, "nothing from the memory checker")
    print("%d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
