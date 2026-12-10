#!/usr/bin/env python3
"""ww2last: War Wind II's Explore, Waypoint and Berserk, through the screen.

    ww2last.py [--asan] [--ww2 DIR] [--out DIR]

Mission 1. One of the player's walkers has Explore and Waypoint among its commands. Explore
waits for a click on the map; after a click to its east it is exploring and walks; Stop ends
that. Waypoint makes the next clicks way points: two clicks and a second click on the last
one send it off along them. Then a Raging Spirit is put on the map (the bots' shortcut "set
unit"): its commands have Berserk; a click makes it berserk at once, Berserk is not offered
again, and 250 steps later it is dead. (The rules' other cases are in the sweep: SWEEP_LAST=1
build/sweep2.) Exits 1 if a step did not do what it should. The engine only gets mouse and
key commands (engine/bot.h) and the shortcut. Settings go to OUT/home.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2mission import Game

MOVE, STOP, EXPLORE, WAYPOINT, BERSERK = 0, 2, 22, 23, 27
SPIRIT = 30
ABOARD, MOVING, BERSERKING, EXPLORING, WAYS = 4, 8, 1024, 2048, 4096   # the census's flags
PX = 24                              # a square on the screen


class Play:
    def __init__(self, exe, ww2, out, level, bad):
        os.makedirs(out, exist_ok=True)
        self.g = Game(exe, ww2, out, level); self.bad = bad; self.out = out

    def check(self, ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            self.bad.append(what); self.g.shot("fail%d" % len(self.bad))
        return ok

    def census(self):     # the player's units: unit, type, sx, sy, job, hp, mana, flags
        self.g.send("census")
        return entries(self.g.s.get("all", ""))

    def unit(self, i):
        f = [u for u in self.census() if u[0] == i]
        return f[0] if f else None

    def on_screen(self, i):
        u = self.unit(i)
        if not u:
            return None
        self.g.send("look %d %d" % (u[2], u[3])); self.g.send("report")
        f = [e for e in entries(self.g.s.get("own", "")) if e[0] == i]
        return (f[0][2], f[0][3]) if f else None

    def select(self, i):
        g = self.g
        p = self.on_screen(i)
        if not p:
            return None
        g.send("click 20 300 L"); g.send("wait 2")
        g.send("click %d %d L" % p); g.send("wait 2"); g.send("report")
        return p if g.s.get("sel") == "1" else None

    def bar(self, i):     # select, open its commands: (where it is on the screen, {command: (x, y)})
        g = self.g
        p = self.select(i)
        if not p:
            return None, {}
        g.send("click %d %d R" % p); g.send("wait 2"); g.send("report")
        return p, {b[0]: (b[1], b[2]) for b in entries(g.s.get("bar", ""))}

    def click(self, xy, wait=2):
        self.g.send("click %d %d L" % xy); self.g.send("wait %d" % wait); self.g.send("report")

    def close(self):
        self.g.send("key esc"); self.g.send("wait 2")

    def end(self):
        g = self.g
        g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)
        errs = open(os.path.join(self.out, "stderr.txt")).read()
        if "ERROR" in errs or "runtime error" in errs:
            print("FAIL the memory checker spoke:\n" + errs[-2000:]); self.bad.append("memory checker")


def put(t, type_, x, y):     # a new unit of the player's on a free square near x, y: its number, or None
    g = t.g
    for dy in (0, 1, -1, 2, -2):
        for dx in (1, -1, 0, 2, -2):
            had = set(u[0] for u in t.census())
            g.send("set unit %d" % ((x + dx) + 256 * (y + dy) + 65536 * (type_ + 1)))
            if "err" in g.s:
                continue
            new = [u for u in t.census() if u[0] not in had and u[1] == type_]
            if new:
                return new[0][0]
    return None


def last(exe, ww2, out, bad):
    t = Play(exe, ww2, out, 1, bad); g = t.g; check = t.check
    g.send("wait 12")
    w = None
    for u in t.census():      # a walker of the player's with the three commands
        if u[7] & (ABOARD | MOVING):
            continue
        r = t.bar(u[0])
        if r and r[1] and MOVE in r[1] and EXPLORE in r[1] and WAYPOINT in r[1]:
            w = u[0]; t.close(); break
        if r and r[1]:
            t.close()
    if not check(g.s.get("scr") == "play" and w is not None, "mission 1 is on and one of the player's units has Move, Explore and Waypoint"):
        t.end(); return
    u0 = t.unit(w)

    u0 = t.unit(w)
    p, bar = t.bar(w)                                   # Explore
    t.click(bar[EXPLORE])
    check(g.s.get("pending") == "2009", "Explore waits for a click on the map (%s)" % g.s.get("pending"))
    t.click((p[0] + 4 * PX, p[1]), 3)
    u = t.unit(w)
    check(u[7] & EXPLORING, "a click to its east: it is exploring (%s)" % u)
    g.send("wait 150")
    u = t.unit(w)
    check(u and u[7] & EXPLORING and (u[2], u[3]) != (u0[2], u0[3]), "150 steps on it is still exploring and has left %d,%d (%s)" % (u0[2], u0[3], u))
    g.shot("exploring")
    for k in range(8):                                  # it is walking: the click may miss it
        r = t.bar(w)
        p, bar = r if r else (None, {})
        if STOP in bar:
            break
    check(STOP in bar, "its commands have Stop (%s)" % sorted(bar))
    t.click(bar[STOP]); g.send("wait 40")
    u = t.unit(w)
    check(not u[7] & (EXPLORING | MOVING), "Stop: it explores no more and stands (%s)" % u)

    p, bar = t.bar(w)                                   # Waypoint
    if check(WAYPOINT in bar, "standing, its commands have Waypoint (%s)" % sorted(bar)):
        t.click(bar[WAYPOINT])
        check(g.s.get("waybar") == "1", "Waypoint: the next clicks are way points (%s)" % g.s.get("waybar"))
        t.click((p[0] + 2 * PX, p[1]))
        check(g.s.get("way") == "1", "a click two squares east is the first (%s)" % g.s.get("way"))
        t.click((p[0] + 2 * PX, p[1] + 2 * PX))
        check(g.s.get("way") == "2", "a click two squares south of it is the second (%s)" % g.s.get("way"))
        g.shot("waypoints")
        t.click((p[0] + 2 * PX, p[1] + 2 * PX))
        u = t.unit(w)
        check("way" not in g.s and "waybar" not in g.s and u[7] & WAYS, "a second click on it sends the unit off (%s)" % u)
        x1, y1 = u[2], u[3]
        for k in range(40):
            g.send("wait 20")
            u = t.unit(w)
            if not u or not u[7] & (WAYS | MOVING):
                break
        check(u and not u[7] & WAYS and (u[2], u[3]) != (x1, y1), "it walks them and stands, way points done: from %d,%d to %s" % (x1, y1, u))

    u = t.unit(w)                                       # Berserk
    r = put(t, SPIRIT, u[2], u[3])
    if check(r is not None, "a Raging Spirit is put beside it (%s)" % r):
        p, bar = t.bar(r)
        if check(BERSERK in bar, "its commands have Berserk (%s)" % sorted(bar)):
            t.click(bar[BERSERK])
            s = t.unit(r)
            check(s and s[7] & BERSERKING, "a click: it is berserk at once (%s)" % s)
            g.shot("berserk")
            p, bar = t.bar(r)
            check(bar and BERSERK not in bar, "Berserk is not offered again (%s)" % sorted(bar))
            if bar:
                t.close()
            g.send("wait 200")
            s = t.unit(r)
            check(s and s[7] & BERSERKING and s[5] > 0, "200 steps on it lives (%s)" % s)
            g.send("wait 70")
            check(t.unit(r) is None, "and 70 steps later it is dead (%s)" % t.unit(r))
    t.end()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2last"))
    a = ap.parse_args()
    exe = os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh")
    bad = []
    last(exe, a.ww2, os.path.abspath(a.out), bad)
    print("ww2last: %d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
