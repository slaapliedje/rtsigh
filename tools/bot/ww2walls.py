#!/usr/bin/env python3
"""ww2walls: laying roads, walls and bridges in War Wind II, through the screen.

    ww2walls.py [--asan] [--ww2 DIR] [--out DIR] [--level N]

On a mission where the player has a unit with Building 3 (level 48 by default) the unit's build
list must offer the road, the barricade, the electric fence, the bridge and the control bridge.
The road is clicked and the mouse dragged over three squares: the unit lays three pieces, each
paid as it is begun, and the squares beside them get their shoulders. A barricade and a fence go
down with a click each, a bridge and a control bridge on four free squares. A click on the
control bridge draws it in, another puts it out again (report: pieces=). With nothing to pay the
list shows all five crossed. Exits 1 if a step did not do what it should. The engine only gets
mouse and key commands (engine/bot.h), and the bots' shortcuts "set res" and "set but".
Settings go to OUT/home.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2mission import Game

BTN_LAY, CMD_BUILD = 8, 3
ROAD, BARRICADE, FENCE, BRIDGE, CONTROL = 0, 1, 2, 3, 4
PEND_LAY = 2010
SQ = 24
K_BRIDGE, K_PIECE = 4, 5                 # a thing's kind in the report
T_BARRICADE, T_FENCE, T_ROADS, T_BRIDGE, T_CONTROL = 29, 30, (31, 32), 4, 5


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2walls"))
    ap.add_argument("--level", type=int, default=48)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    g = Game(os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh"), a.ww2, os.path.abspath(a.out), a.level)
    bad = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            bad.append(what); g.shot("fail%d" % len(bad))
        return ok

    def first():      # unit, life, sx, sy, armour, rage, frozen, free hands, bomb skill, construction, building
        return [int(x) for x in g.s.get("first", "-1").split(":")]

    def pieces():     # thing, kind, type, owner, sx, sy, frame, life: what lies within 8 squares of the selected unit
        return [[int(x) for x in e.split(":")] for e in g.s.get("pieces", "").split(";") if e]

    def res():
        return int(g.s.get("res", "0"))

    g.send("wait 12"); g.send("set res 30000"); g.send("set but 9"); g.send("report")
    if not check(g.s.get("scr") == "play", "the mission is on (%s)" % g.s.get("scr")):
        return 1
    builder = None
    for u in entries(g.s.get("own", "")):                 # the unit in view with the most Building
        g.send("click %d %d L" % (u[2], u[3])); g.send("report")
        f = first()
        if f[0] == u[0] and len(f) > 10 and (builder is None or f[10] > builder[10]):
            builder = f + [u[2], u[3]]
    if not check(builder is not None and builder[10] >= 3, "a unit of the player's in view has Building 3 (%s)" % (builder[:11] if builder else None)):
        return 1

    def offered():    # select the builder, open its list: the first five LAY buttons [kind, value, crossed, x, y]
        g.send("look %d %d" % (builder[2], builder[3])); g.send("report")
        me = [u for u in entries(g.s.get("own", "")) if u[0] == builder[0]]
        if not me:
            return None, None
        for ox, oy in ((0, 0), (3, 0), (-3, 0), (3, -6), (-3, -6), (6, -3), (-6, -3), (0, -8)):   # its picture need not cover the middle of its square
            g.send("click %d %d L" % (me[0][2] + ox, me[0][3] + oy)); g.send("report")
            if first()[0] == builder[0]:
                break
        g.send("click %d %d R" % (me[0][2] + ox, me[0][3] + oy)); g.send("report")
        bar = [b for b in entries(g.s.get("bar", "")) if b[0] == CMD_BUILD]
        if not bar:                                       # the row was open and the click closed it: once more
            g.send("click %d %d R" % (me[0][2] + ox, me[0][3] + oy)); g.send("report")
            bar = [b for b in entries(g.s.get("bar", "")) if b[0] == CMD_BUILD]
        if not bar:
            return me[0], None
        g.send("click %d %d L" % (bar[0][1], bar[0][2])); g.send("report")
        return me[0], [b for b in entries(g.s.get("btn", "")) if b[0] == BTN_LAY and b[1] <= CONTROL]

    me, lay = offered()
    if not check(lay is not None and [b[1] for b in lay] == [ROAD, BARRICADE, FENCE, BRIDGE, CONTROL] and not [b for b in lay if b[2]],
                 "its build list offers the road, the barricade, the fence, the bridge and the control bridge (%s)" % lay):
        return 1
    g.shot("list")

    def order(what, dx, dy, n):   # click the thing, then press on the square dx, dy off the builder and let go n - 1 squares to the right
        me, lay = offered()
        b = [x for x in (lay or []) if x[1] == what]
        if not check(bool(b), "thing %d is offered" % what):
            return None
        g.send("click %d %d L" % (b[0][3], b[0][4])); g.send("report")
        if not check(g.s.get("pending") == str(PEND_LAY + what), "a click on it waits for a click on the map (pending %s)" % g.s.get("pending")):
            return None
        f = first()
        x, y = me[2] + dx * SQ, me[3] + dy * SQ
        g.send("drag %d %d %d %d" % (x, y, x + (n - 1) * SQ, y + 5) if n > 1 else "click %d %d L" % (x, y)); g.send("wait 2"); g.send("report")
        return f[2] + dx, f[3] + dy

    def work(steps):
        for _ in range(steps // 60 + 1):
            g.send("wait 60"); g.send("report")
            mine = [u for u in entries(g.s.get("own", "")) if u[0] == builder[0]]
            if mine and mine[0][4] == 0:
                return True
        return False

    spots = ((2, 2), (-4, 2), (2, -2), (-4, -2), (2, 4), (-4, 4), (2, -4), (-4, -4), (3, 0), (-5, 0))
    def lay_some(what, name, price, but, steps, n, there):
        for dx, dy in spots:
            r0 = res()
            at = order(what, dx, dy, n)
            if at is None:
                return None
            if g.s.get("pending") != "-1":
                check(False, "the click on the map ended the waiting"); return None
            if not work(n * (steps + 300)):
                check(False, "the %s: the unit never finished" % name); return None
            offered(); g.send("key Escape"); g.send("report")      # the builder selected: what lies round it now
            got = [p for p in pieces() if there(p, at)]
            if res() == r0:                               # no room there or no way: nothing paid, try another place
                continue
            if len(got) < n and r0 - res() == price * len(got):   # something stood in the line's way: what was laid was paid, the rest not
                continue
            check(r0 - res() == price * n and len(got) == n, "%d of the %s from %s for %d resources%s (%s)" % (n, name, at, r0 - res(), " and %d butanium each" % but if but else "", got or [p for p in pieces() if abs(p[4] - at[0]) < 3 and abs(p[5] - at[1]) < 3]))
            return at, got
        check(False, "the %s could be laid nowhere round the unit" % name)
        return None

    rd = lay_some(ROAD, "road", 25, 0, 150, 3, lambda p, at: p[1] == K_PIECE and p[2] in T_ROADS and p[5] == at[1] and at[0] <= p[4] < at[0] + 3 and p[6] in (349, 328))
    if rd:
        at = rd[0]
        sh = [p for p in pieces() if p[1] == K_PIECE and p[2] in T_ROADS and at[0] <= p[4] < at[0] + 3 and abs(p[5] - at[1]) == 1]
        check(len(sh) >= 3, "the squares above and below the road have their shoulders (%d pieces)" % len(sh))
        g.shot("road")
    ba = lay_some(BARRICADE, "barricade", 50, 0, 150, 1, lambda p, at: p[1] == K_PIECE and p[2] == T_BARRICADE and (p[4], p[5]) == at and p[3] == 1 and p[7] == 75)
    fe = lay_some(FENCE, "electric fence", 50, 0, 450, 2, lambda p, at: p[1] == K_PIECE and p[2] == T_FENCE and p[5] == at[1] and at[0] <= p[4] < at[0] + 2 and p[3] == 1 and p[7] == 50)
    if fe and len(fe[1]) == 2:
        check(fe[1][0][6] != fe[1][1][6], "the two fence pieces side by side show two frames (%d, %d)" % (fe[1][0][6], fe[1][1][6]))
    br = lay_some(BRIDGE, "bridge", 200, 0, 1350, 1, lambda p, at: p[1] == K_BRIDGE and p[2] == T_BRIDGE and (p[4], p[5]) == at and p[3] == 1 and p[7] == 100)
    cb = lay_some(CONTROL, "control bridge", 1000, 2, 2250, 1, lambda p, at: p[1] == K_BRIDGE and p[2] == T_CONTROL and (p[4], p[5]) == at and p[3] == 1 and p[7] == 200 and p[6] == 1)
    g.shot("laid")
    if cb:
        at = cb[0]
        def frame():
            me, lay = offered(); g.send("key Escape"); g.send("report")
            f = first()
            return me, f, [p for p in pieces() if p[0] == cb[1][0][0]]
        me, f, p = frame()
        g.send("click %d %d L" % (me[2] + (at[0] - f[2]) * SQ + SQ, me[3] + (at[1] - f[3]) * SQ + SQ)); g.send("wait 2")
        me, f, p = frame()
        check(len(p) == 1 and p[0][6] == 0, "a click on the control bridge draws it in (%s)" % p)
        g.shot("in")
        g.send("click %d %d L" % (me[2] + (at[0] - f[2]) * SQ + SQ, me[3] + (at[1] - f[3]) * SQ + SQ)); g.send("wait 2")
        me, f, p = frame()
        check(len(p) == 1 and p[0][6] == 1, "and another puts it out again (%s)" % p)

    g.send("set res 0"); g.send("report")
    me, lay = offered()
    if check(lay is not None and len(lay) == 5 and all(b[2] for b in lay), "with nothing to pay all five are crossed (%s)" % lay):
        n0 = len(pieces())
        g.send("set msg 0"); g.send("click %d %d L" % (lay[0][3], lay[0][4])); g.send("wait 2"); g.send("report")
        check(g.s.get("pending") == "-1" and len(pieces()) == n0, "and a click on one orders nothing")
    g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)
    err = open(os.path.join(a.out, "stderr.txt")).read()
    check("ERROR" not in err and "runtime error" not in err, "nothing from the memory checker")
    print("%d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
