#!/usr/bin/env python3
"""ww2cmds: War Wind II's Repair, Buy influence, Take resources and Hire, through the screen.

    ww2cmds.py [--asan] [--ww2 DIR] [--out DIR]

Mission 35 gives the player an Enlistee, a town centre, a leader and, far off, townspeople who
belong to nobody. The Enlistee's commands have Repair among them and none of the other three.
With every building 30 short of its life (the bots' shortcut "set hurt") Repair and a click on
the town centre make it whole for 30 resources; on the whole building the same click does
nothing. The leader's commands have Buy influence: 2000 resources become 1000 influence, and
with too few resources it only says so. Sent into the town centre, the Enlistee is offered Take
resources: it takes 100 to 999 out as a thing in its hands, and Store puts them back. A
townsperson, selected, has Hire in its commands: 1500 resources and it is the player's, a
worker, with 500 more influence. (Machines, ruins and the prices' other cases are in the sweep:
SWEEP_CMDS=1 build/sweep2.) Exits 1 if a step did not do what it should. The engine only gets
mouse and key commands (engine/bot.h) and the bots' shortcuts "set res", "set inf" and
"set hurt". Settings go to OUT/home.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2mission import Game

STORE, HIRE, REPAIR, TAKE, INFLUENCE = 5, 12, 13, 14, 18
ENLISTEE, CENTRE, TOWNSMAN = 52, 22, 86


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2cmds"))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    exe = os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh")
    bad = []
    g = Game(exe, a.ww2, os.path.abspath(a.out), 35)

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            bad.append(what); g.shot("fail%d" % len(bad))
        return ok

    def res():
        return int(g.s.get("res", "0"))

    def inf():
        return int(g.s.get("inf", "0"))

    def census():     # the player's units: unit, type, sx, sy, job, hp, mana, flags; buildings: thing, type, sx, sy, hp
        g.send("census")
        return entries(g.s.get("all", "")), entries(g.s.get("mine", ""))

    def unit(i):
        return [u for u in census()[0] if u[0] == i][0]

    def building(k):
        return [b for b in census()[1] if b[0] == k][0]

    def on_screen(i):     # the unit's place on the screen, with the view moved to it
        u = unit(i)
        g.send("look %d %d" % (u[2], u[3])); g.send("report")
        f = [e for e in entries(g.s.get("own", "")) if e[0] == i]
        return (f[0][2], f[0][3]) if f else None

    def select(i):
        p = on_screen(i)
        if not p:
            return None
        g.send("click 20 300 L"); g.send("wait 2")           # nobody selected first
        g.send("click %d %d L" % p); g.send("wait 2"); g.send("report")
        return p if g.s.get("sel") == "1" else None

    def bar(p):           # the commands of the selected unit at p: {command: (x, y)}
        g.send("click %d %d R" % p); g.send("wait 2"); g.send("report")
        return {b[0]: (b[1], b[2]) for b in entries(g.s.get("bar", ""))}

    def command(i, cmd):  # select, open the commands, click one; False if it is not offered
        p = select(i)
        if not p:
            return False
        b = bar(p)
        if cmd not in b:
            g.send("key esc"); g.send("wait 2")
            return False
        g.send("click %d %d L" % b[cmd]); g.send("wait 2"); g.send("report")
        return True

    g.send("wait 12")
    units, blds = census()
    rep = [u for u in units if u[1] == ENLISTEE]
    centre = [b for b in blds if b[1] == CENTRE]
    lead = int(g.s.get("lead", "-1:0:0").split(":")[0])
    if not check(g.s.get("scr") == "play" and bool(rep) and bool(centre) and lead >= 0,
                 "mission 35 is on: an Enlistee (%s), a town centre (%s) and the leader (%s)" % (rep[:1], centre[:1], g.s.get("lead"))):
        return 1
    rep, centre = rep[0][0], centre[0]
    full = centre[4]

    # ---- who is offered what
    p = select(rep)
    b = bar(p) if p else {}
    check(REPAIR in b and HIRE not in b and TAKE not in b and INFLUENCE not in b,
          "the Enlistee's commands have Repair and not Hire, Take resources or Buy influence (%s)" % sorted(b))
    g.send("key esc"); g.send("wait 2")
    p = select(lead)
    b = bar(p) if p else {}
    check(INFLUENCE in b and HIRE not in b and TAKE not in b, "the leader's have Buy influence (%s)" % sorted(b))
    g.send("key esc"); g.send("wait 2")

    # ---- Repair
    def click_centre():
        g.send("report")
        f = [e for e in entries(g.s.get("blds", "")) if e[0] == centre[0]]   # thing, type, owner, x, y, finished, life
        if not f:
            return False
        g.send("click %d %d L" % (f[0][3], f[0][4])); g.send("wait 2"); g.send("report")
        return True

    g.send("set hurt 30"); g.send("set res 1000"); g.send("wait 2")
    check(building(centre[0])[4] == full - 30, "the town centre is 30 short of its %d (%d)" % (full, building(centre[0])[4]))
    ok = command(rep, REPAIR)
    check(ok and int(g.s.get("pending", "-1")) >= 0, "Repair waits for a click (pending %s)" % g.s.get("pending"))
    check(click_centre() and int(g.s.get("pending", "-1")) < 0, "a click on the town centre gives the order (pending %s)" % g.s.get("pending"))
    g.send("wait 30"); g.shot("repair")
    for _ in range(40):
        g.send("wait 15")
        if building(centre[0])[4] >= full:
            break
    check(building(centre[0])[4] == full and res() == 970 and unit(rep)[4] == 0,
          "the town centre is whole again (%d of %d) for 30 resources (%d of 1000 left), and the Enlistee is done (job %d)" % (building(centre[0])[4], full, res(), unit(rep)[4]))
    ok = command(rep, REPAIR) and click_centre()
    g.send("wait 30")
    check(ok and unit(rep)[4] == 0 and res() == 970, "Repair on the whole building does nothing (job %d, %d resources)" % (unit(rep)[4], res()))

    # ---- Buy influence
    g.send("set res 2500"); g.send("set inf 3500"); g.send("wait 2")
    ok = command(lead, INFLUENCE)
    i1 = inf()
    check(ok and res() == 500 and 4500 <= i1 <= 4520, "Buy influence: 2000 resources for 1000 influence (%d resources, %d influence; influence also grows by itself)" % (res(), i1))
    g.send("set msg 0"); g.send("wait 2")
    ok = command(lead, INFLUENCE)
    check(ok and res() == 500 and i1 <= inf() <= i1 + 20 and g.s.get("msg", "") != "", "with 500 resources it only says so (%r; %d, %d)" % (g.s.get("msg"), res(), inf()))

    # ---- Take resources: into the town centre first (a right click on it)
    p = select(rep)
    g.send("report")
    f = [e for e in entries(g.s.get("blds", "")) if e[0] == centre[0]]
    if check(bool(p) and bool(f), "the Enlistee and the town centre are in view"):
        g.send("click %d %d R" % (f[0][3], f[0][4]))
        for _ in range(40):
            g.send("wait 15")
            if unit(rep)[7] & 2 and not unit(rep)[7] & 8:
                break
        check(unit(rep)[7] & 2, "sent into the town centre, the Enlistee is inside (flags %d, at %d,%d)" % (unit(rep)[7], unit(rep)[2], unit(rep)[3]))
        g.send("set res 5000"); g.send("wait 2")
        ok = command(rep, TAKE)
        took = 5000 - res()
        check(ok and 100 <= took <= 999 and g.s.get("carry", "") != "", "inside, Take resources takes 100 to 999 out as a thing in its hands (%d; holds %s)" % (took, g.s.get("carry")))
        g.shot("take")
        ok = command(rep, STORE)
        g.send("wait 30"); g.send("report")
        check(ok and res() == 5000, "and Store puts them back (%d of 5000)" % res())

    # ---- Hire: a townsperson who is nobody's
    g.send("look 81 23"); g.send("wait 2"); g.send("report")
    town = [e for e in entries(g.s.get("foes", "")) if e[1] == TOWNSMAN]   # unit, type, owner, x, y
    if check(bool(town), "a townsperson is in view at 81,23 (%s)" % g.s.get("foes")):
        t = town[0]
        g.send("click 20 300 L"); g.send("wait 2")
        g.send("click %d %d L" % (t[3], t[4])); g.send("wait 2"); g.send("report")
        b = bar((t[3], t[4])) if g.s.get("sel") == "1" else {}
        check(HIRE in b and REPAIR not in b, "selected, its commands have Hire (%s)" % sorted(b))
        n0 = len(census()[0])
        g.send("set res 1400"); g.send("set inf 0"); g.send("set msg 0"); g.send("wait 2")
        if HIRE in b:
            g.send("click %d %d L" % b[HIRE]); g.send("wait 2"); g.send("report")
            check(res() == 1400 and len(census()[0]) == n0 and g.s.get("msg", "") != "", "with 1400 resources it only says so (%r)" % g.s.get("msg"))
            g.send("set res 1500"); g.send("wait 2"); g.send("report")
            town = [e for e in entries(g.s.get("foes", "")) if e[0] == t[0]]
            b = bar((town[0][3], town[0][4])) if town else {}
            if check(HIRE in b, "its commands come up again (%s)" % sorted(b)):
                g.send("click %d %d L" % b[HIRE]); g.send("wait 2"); g.send("report")
                mine = [u for u in census()[0] if u[0] == t[0]]
                check(bool(mine) and mine[0][1] == ENLISTEE and res() == 0 and 500 <= inf() <= 520,
                      "with 1500 it is the player's, an Enlistee, and influence is 500 more (%s; %d resources, %d influence)" % (mine, res(), inf()))
                g.shot("hired")

    g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)
    errs = open(os.path.join(a.out, "stderr.txt")).read()
    if "ERROR" in errs or "runtime error" in errs:
        print("FAIL the memory checker spoke:\n" + errs[-2000:]); bad.append("memory checker")
    print("ww2cmds: %d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
