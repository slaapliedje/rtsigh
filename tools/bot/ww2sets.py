#!/usr/bin/env python3
"""ww2sets: laying mines, an alarm and a bomb in War Wind II, through the screen.

    ww2sets.py [--asan] [--ww2 DIR] [--out DIR] [--level N]

On a mission where the player has a unit with Construction 3 (level 48 by default) the unit's
build list must offer the Trip Mine, the Remote Mine, the Security Alarm and the Chemical Bomb
after the buildings. Each in turn is clicked and then a square near the unit: the unit goes
there, the price leaves the player's resources (and butanium), and after its time the thing is
on the square (report: sets=, things=). A click on the Remote Mine sets it off. With nothing to
pay the list shows the thing crossed and a click only says why. Exits 1 if a step did not do
what it should. The engine only gets mouse and key commands (engine/bot.h), and the bots'
shortcuts "set res" and "set but". Settings go to OUT/home.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2mission import Game

BTN_LAY, CMD_BUILD = 8, 3
TRIP, REMOTE, ALARM, BOMB = 5, 6, 7, 8
PEND_LAY = 2010
SQ = 24
T_TRIP, T_REMOTE, T_ALARM = 16, 17, 18


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2sets"))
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

    def first():      # unit, life, sx, sy, armour, rage, frozen, free hands, bomb skill, construction
        return [int(x) for x in g.s.get("first", "-1").split(":")]

    def sets():       # thing, type, owner, sx, sy, frame, life
        return [[int(x) for x in e.split(":")] for e in g.s.get("sets", "").split(";") if e]

    def res():
        return int(g.s.get("res", "0"))

    g.send("wait 12"); g.send("set res 30000"); g.send("set but 5"); g.send("report")
    if not check(g.s.get("scr") == "play", "the mission is on (%s)" % g.s.get("scr")):
        return 1
    builder = None
    for u in entries(g.s.get("own", "")):                 # the unit in view with the most Construction
        g.send("click %d %d L" % (u[2], u[3])); g.send("report")
        f = first()
        if f[0] == u[0] and len(f) > 9 and (builder is None or f[9] > builder[9]):
            builder = f + [u[2], u[3]]
    if not check(builder is not None and builder[9] >= 3, "a unit of the player's in view has Construction 3 (%s)" % (builder[:10] if builder else None)):
        return 1
    theirs = len(sets())

    def offered():    # select the builder, open its list: the LAY buttons [kind, value, crossed, x, y]
        g.send("look %d %d" % (builder[2], builder[3])); g.send("report")
        me = [u for u in entries(g.s.get("own", "")) if u[0] == builder[0]]
        if not me:
            return None, None
        g.send("click %d %d L" % (me[0][2], me[0][3])); g.send("click %d %d R" % (me[0][2], me[0][3])); g.send("report")
        bar = [b for b in entries(g.s.get("bar", "")) if b[0] == CMD_BUILD]
        if not bar:                                       # the row was open and the click closed it: once more
            g.send("click %d %d R" % (me[0][2], me[0][3])); g.send("report")
            bar = [b for b in entries(g.s.get("bar", "")) if b[0] == CMD_BUILD]
        if not bar:
            return me[0], None
        g.send("click %d %d L" % (bar[0][1], bar[0][2])); g.send("report")
        return me[0], [b for b in entries(g.s.get("btn", "")) if b[0] == BTN_LAY and b[1] >= TRIP]   # roads, walls and bridges come first in the list: ww2walls.py

    me, lay = offered()
    if not check(lay is not None and sorted(b[1] for b in lay) == [TRIP, REMOTE, ALARM, BOMB] and not [b for b in lay if b[2]],
                 "its build list ends with the Trip Mine, the Remote Mine, the alarm and the bomb (%s)" % lay):
        return 1
    g.shot("list")

    def order(what, dx, dy):      # click the thing, then the square dx, dy off the builder; wait for its job to end
        me, lay = offered()
        b = [x for x in (lay or []) if x[1] == what]
        if not check(bool(b), "thing %d is offered" % what):
            return None
        g.send("click %d %d L" % (b[0][3], b[0][4])); g.send("report")
        if not check(g.s.get("pending") == str(PEND_LAY + what), "a click on it waits for a click on the map (pending %s)" % g.s.get("pending")):
            return None
        f = first()
        g.send("click %d %d L" % (me[2] + dx * SQ, me[3] + dy * SQ)); g.send("wait 2"); g.send("report")
        return f[2] + dx, f[3] + dy

    def work(steps):
        for _ in range(steps // 60 + 1):
            g.send("wait 60"); g.send("report")
            mine = [u for u in entries(g.s.get("own", "")) if u[0] == builder[0]]
            if mine and mine[0][4] == 0:
                return True
        return False

    spots = ((2, 0), (-2, 0), (0, 2), (0, -2), (2, 2), (-2, -2), (2, -2), (-2, 2))
    def lay_one(what, name, price, but, steps, kind):
        for dx, dy in spots:
            r0 = res()
            at = order(what, dx, dy)
            if at is None:
                return None
            if g.s.get("pending") != "-1":
                check(False, "the click on the map ended the waiting"); return None
            if not work(steps + 400):
                check(False, "the %s: the unit never finished" % name); return None
            got = [s for s in sets() if s[1] == kind and (s[3], s[4]) == at] if kind else None
            if res() == r0:                               # no room there or no way: nothing paid, try another square
                continue
            ok = r0 - res() == price and (kind is None or (len(got) == 1 and got[0][2] == 1))
            check(ok, "the %s is at %s for %d resources%s (%s)" % (name, at, r0 - res(), " and %d butanium" % but if but else "", got))
            return at if kind is None else (got[0] if got else None)
        check(False, "the %s could be laid nowhere round the unit" % name)
        return None

    m = lay_one(REMOTE, "Remote Mine", 250, 0, 150, T_REMOTE)
    if m:
        g.shot("remote")
        me, lay = offered()                               # the builder selected again: where it is on the screen and on the map
        f = first()
        g.send("key Escape"); g.send("report")
        g.send("click %d %d L" % (me[2] + (m[3] - f[2]) * SQ, me[3] + (m[4] - f[3]) * SQ)); g.send("wait 2"); g.send("report")
        check(not [s for s in sets() if s[0] == m[0]], "a click on it sets it off")
        g.shot("gone")
    al = lay_one(ALARM, "Security Alarm", 200, 0, 450, T_ALARM)
    if al:
        check(al[6] == 50 and al[5] in (18, 29), "it has 50 life and shows frame %d" % al[5])
    tr = lay_one(TRIP, "Trip Mine", 500, 1, 900, T_TRIP)
    things = int(g.s.get("things", "0"))
    bo = lay_one(BOMB, "Chemical Bomb", 500, 1, 900, None)
    if bo:
        g.send("report")
        check(int(g.s.get("things", "0")) == things + 1, "one more thing lies on the map (%s, were %d)" % (g.s.get("things"), things))
    g.shot("laid")
    check(len(sets()) == theirs + (1 if al else 0) + (1 if tr else 0), "the map has the alarm and the Trip Mine more than it began with")

    g.send("set res 0"); g.send("report")
    me, lay = offered()
    if check(lay is not None and len(lay) == 4 and all(b[2] for b in lay), "with nothing to pay all four are crossed (%s)" % lay):
        n0 = len(sets())
        g.send("set msg 0"); g.send("click %d %d L" % (lay[0][3], lay[0][4])); g.send("wait 2"); g.send("report")
        check(g.s.get("pending") == "-1" and len(sets()) == n0, "and a click on one orders nothing")
    g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)
    err = open(os.path.join(a.out, "stderr.txt")).read()
    check("ERROR" not in err and "runtime error" not in err, "nothing from the memory checker")
    print("%d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
