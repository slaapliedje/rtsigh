#!/usr/bin/env python3
"""ww2makes: the machines a War Wind II builder makes, through the screen.

    ww2makes.py [--asan] [--ww2 DIR] [--out DIR] [--level N]

On a mission where a unit of the player's may make a machine (level 48 by default: a Gun Car)
the unit's build list must offer it after the buildings. With nothing to pay the plate is
crossed and a click on it only says why. With the means, a click on it waits for a click on the
map: on a place with no room (the builder's own square) the click does nothing; on
free ground the builder goes there, the order's price is taken once, the machine stands there
with little life and nobody's, held, and gains life until it is whole, when the builder is idle
again and the machine no longer held (report: mach=). Exits 1 if a step did not do what it
should. The engine only gets mouse and key commands (engine/bot.h), and the bots' shortcuts
"set res" and "set but". Settings go to OUT/home.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2mission import Game

BTN_MAKE, CMD_BUILD = 9, 3
PEND_MAKE = 2300
SQ = 24
GUN_CAR, GUN_CAR_LIFE, GUN_CAR_PRICE, GUN_CAR_BUTANIUM = 78, 125, 1250, 3


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2makes"))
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

    def machines():   # unit, type, owner, sx, sy, life, held: the machines within 8 squares of the selected unit
        return [[int(x) for x in e.split(":")] for e in g.s.get("mach", "").split(";") if e]

    def res():
        return int(g.s.get("res", "0"))

    def but():
        return int(g.s.get("but", "0"))

    g.send("wait 12"); g.send("set res 30000"); g.send("set but 9"); g.send("report")
    if not check(g.s.get("scr") == "play", "the mission is on (%s)" % g.s.get("scr")):
        return 1
    builder = None
    for u in entries(g.s.get("own", "")):                 # the unit in view with the most Construction
        g.send("click %d %d L" % (u[2], u[3])); g.send("report")
        f = first()
        if f[0] == u[0] and len(f) > 10 and (builder is None or f[9] > builder[9]):
            builder = f + [u[2], u[3]]
    if not check(builder is not None and builder[9] >= 1, "a unit of the player's in view has Construction (%s)" % (builder[:11] if builder else None)):
        return 1

    def offered():    # select the builder, open its list: the MAKE buttons [kind, value, crossed, x, y]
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
        return me[0], [b for b in entries(g.s.get("btn", "")) if b[0] == BTN_MAKE]

    me, mk = offered()
    if not check(mk is not None and [b[1] for b in mk] == [GUN_CAR] and not mk[0][2], "its build list offers the Gun Car and no other machine (%s)" % mk):
        return 1
    g.shot("list")

    g.send("set res 100"); g.send("report")
    me, mk = offered()
    if check(bool(mk) and mk[0][2] == 1, "with 100 resources the plate is crossed (%s)" % mk):
        g.send("click %d %d L" % (mk[0][3], mk[0][4])); g.send("report")
        check(g.s.get("pending") == "-1" and g.s.get("msg", "") != "", "a click on the crossed plate only says why (pending %s, %r)" % (g.s.get("pending"), g.s.get("msg")))
    g.send("set res 30000"); g.send("set but 0"); g.send("report")
    me, mk = offered()
    check(bool(mk) and mk[0][2] == 1, "with no butanium the plate is crossed (%s)" % mk)
    g.send("set but 9"); g.send("wait 200"); g.send("report")

    def ask(dx, dy):  # click the plate, then the square dx, dy off the builder
        me, mk = offered()
        if not check(bool(mk) and not mk[0][2], "the Gun Car is offered (%s)" % mk):
            return None
        g.send("click %d %d L" % (mk[0][3], mk[0][4])); g.send("report")
        if not check(g.s.get("pending") == str(PEND_MAKE + GUN_CAR), "a click on it waits for a click on the map (pending %s)" % g.s.get("pending")):
            return None
        f = first()
        g.send("move %d %d" % (me[2] + dx * SQ, me[3] + dy * SQ)); g.send("wait 1")
        if (dx, dy) != (0, 0) and not bad:
            g.shot("outline%d_%d" % (dx, dy))
        g.send("click %d %d L" % (me[2] + dx * SQ, me[3] + dy * SQ)); g.send("wait 2"); g.send("report")
        return f[2] + dx, f[3] + dy

    r0, b0, n0 = res(), but(), len(machines())
    at = ask(0, 0)
    if at:
        g.send("wait 60"); g.send("report")
        check(res() == r0 and but() == b0 and len(machines()) == n0 and g.s.get("pending") == str(PEND_MAKE + GUN_CAR),
              "on its own square, where four squares are not free: nothing made, nothing paid, and the order still waits (pending %s)" % g.s.get("pending"))
        g.send("key esc"); g.send("report")
        check(g.s.get("pending") == "-1", "Escape ends the waiting (pending %s)" % g.s.get("pending"))

    made = None
    for dx, dy in ((2, 2), (-4, 2), (2, -3), (-4, -3), (3, 4), (-5, 4), (4, 0), (-6, 0)):
        r0, b0 = res(), but()
        before = set(m[0] for m in machines())
        at = ask(dx, dy)
        if at is None:
            break
        new = None
        for _ in range(30):                               # on its way: nothing is paid before it stands by the place
            g.send("wait 10"); g.send("report")
            new = [m for m in machines() if m[0] not in before]
            if new or [u for u in entries(g.s.get("own", "")) if u[0] == builder[0] and u[4] == 0]:
                break
            if res() != r0:
                check(False, "resources went from %d to %d before a machine stood there" % (r0, res())); break
        if not new:
            if res() != r0:
                check(False, "no machine, and %d resources gone" % (r0 - res()))
                break
            continue                                      # no room or no way there: another place
        m = new[0]
        check(m[1] == GUN_CAR and m[2] == 0 and m[5] < GUN_CAR_LIFE and m[6] == 1, "a Gun Car stands at %d,%d: nobody's, %d of %d life, held (%s)" % (m[3], m[4], m[5], GUN_CAR_LIFE, m))
        check(abs(m[3] - at[0]) <= 1 and abs(m[4] - at[1]) <= 1, "on the place asked, %s" % (at,))
        check(r0 - res() == GUN_CAR_PRICE, "for %d resources (the order's price %d)" % (r0 - res(), GUN_CAR_PRICE))
        check(b0 - but() == GUN_CAR_BUTANIUM, "and %d butanium (%d)" % (b0 - but(), GUN_CAR_BUTANIUM))
        g.shot("halfmade")
        life, grew, r1 = m[5], True, res()
        for _ in range(40):
            g.send("wait 10"); g.send("report")
            now = [x for x in machines() if x[0] == m[0]]
            if not now:
                break
            grew = grew and now[0][5] >= life
            life = now[0][5]
            if life >= GUN_CAR_LIFE:
                break
        g.send("wait 6"); g.send("report")
        now = [x for x in machines() if x[0] == m[0]]
        check(bool(now) and now[0][5] == GUN_CAR_LIFE and grew, "it gains life until it has %d (%s)" % (GUN_CAR_LIFE, now))
        check(bool(now) and now[0][6] == 0 and now[0][2] == 0, "whole, it is no longer held and still nobody's (%s)" % now)
        check(res() == r1, "nothing more was paid while it was worked on (%d, %d)" % (r1, res()))
        mine = [u for u in entries(g.s.get("own", "")) if u[0] == builder[0]]
        check(bool(mine) and mine[0][4] == 0, "the builder is idle again (%s)" % mine)
        g.shot("whole")
        made = m
        break
    check(made is not None, "a Gun Car was made somewhere round the builder")

    g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)
    err = open(os.path.join(a.out, "stderr.txt")).read()
    if g.p.returncode != 0 or "ERROR" in err or "runtime error" in err:
        print("FAIL the engine ended with %d: %s" % (g.p.returncode, err[-600:])); bad.append("engine")
    print("%d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
