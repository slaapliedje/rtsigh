#!/usr/bin/env python3
"""ww2items: a unit of the player's takes a thing lying on a War Wind II map and puts it down again, through the screen.

    ww2items.py [--asan] [--ww2 DIR] [--out DIR] [--level N]

On a mission where one of the player's units stands near a thing to carry (level 15 by default):
select the unit, M, a click on the thing's square; the unit must then have it in hand, with one
thing fewer lying on the map. Its bar must then offer Drop; a click on that puts the thing back
on the map. The engine only gets mouse and key commands (engine/bot.h); what happened is read
from its report. Exits 1 if a step did not do what it should. Settings go to OUT/home.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2mission import Game, SQ

CMD_DROP = 6


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2items"))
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

    def take():
        return [int(x) for x in g.s.get("take", "-1:-1:-1:-1:-1:-1").split(":")]

    def carried(unit):
        for e in g.s.get("carry", "").split(";"):
            if e.startswith("%d:" % unit):
                return [int(k) for k in e.split(":")[1].split(",") if k]
        return []

    def me(unit, sx, sy):
        g.send("look %d %d" % (sx, sy)); g.send("report")
        f = [u for u in entries(g.s.get("own", "")) if u[0] == unit]
        return f[0] if f else None

    g.send("wait 12"); g.send("report")
    lying, t = int(g.s.get("things", "0")), take()
    if not check(g.s.get("scr") == "play" and lying > 0 and t[0] >= 0, "things lie on the map (%d) and a unit has a free hand (%s)" % (lying, t)):
        return 1
    unit, kind = t[0], t[3]
    at, walks = t[1:3], 0
    while not carried(unit) and walks < 30:
        f = me(unit, at[0], at[1])
        if not check(f is not None, "the unit is in view at %s" % at):
            break
        if walks == 0:
            g.shot("start")
        g.send("click %d %d L" % (f[2], f[3])); g.send("key m"); g.send("report")
        if not check(g.s.get("pending") == "0", "M asks where to move"):
            break
        dx, dy = t[4] - at[0], t[5] - at[1]                  # onto the thing's square, or as far towards it as is in view
        far = max(abs(dx), abs(dy))
        if far > 6:
            dx, dy = round(dx * 6 / far), round(dy * 6 / far)
        g.send("click %d %d L" % (f[2] + dx * SQ, f[3] + dy * SQ))
        for _ in range(20):
            g.send("wait 20"); g.send("report")
            now = [u for u in g.s.get("carry", "").split(";") if u.startswith("%d:" % unit)]
            if now:
                break
        g.send("report")
        f = me(unit, at[0], at[1]) or f
        own = [u for u in entries(g.s.get("own", "")) if u[0] == unit]
        tt = take()
        if tt[0] == unit:
            at = tt[1:3]
        elif not carried(unit):
            at = [at[0] + dx, at[1] + dy]
        walks += 1
    check(carried(unit) == [kind], "unit %d has the thing of kind %d in hand after %d walk(s) (%s)" % (unit, kind, walks, carried(unit)))
    check(int(g.s.get("things", "-1")) == lying - 1, "and one thing fewer lies on the map (%s of %d)" % (g.s.get("things"), lying))
    f = None
    for e in entries(g.s.get("own", "")):
        if e[0] == unit:
            f = e
    if f is None:                                            # wherever it stands now: every own unit in view is listed
        for sx, sy in ((t[4], t[5]), (at[0], at[1])):
            f = me(unit, sx, sy)
            if f:
                break
    if not check(f is not None, "the unit is in view with it"):
        return 1
    g.send("click %d %d L" % (f[2], f[3])); g.send("wait 2"); g.shot("carried")
    g.send("click %d %d R" % (f[2], f[3])); g.send("report")
    bar = [[int(x) for x in b.split(":")] for b in g.s.get("bar", "").split(";") if b]
    drop = [b for b in bar if b[0] == CMD_DROP]
    if check(bool(drop), "its bar offers Drop (%s)" % [b[0] for b in bar]):
        g.shot("bar")
        g.send("click %d %d L" % (drop[0][1], drop[0][2])); g.send("wait 4"); g.send("report")
        check(not carried(unit) and int(g.s.get("things", "-1")) == lying, "Drop puts it back on the map (%s lying, in hand %s)" % (g.s.get("things"), carried(unit)))
        g.shot("dropped")
    g.send("wait 100"); g.send("report")
    check(g.s.get("scr") == "play", "and the game goes on (%s)" % g.s.get("scr"))
    g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)
    err = open(os.path.join(a.out, "stderr.txt")).read()
    check("ERROR" not in err and "runtime error" not in err, "nothing from the memory checker")
    print("%d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
