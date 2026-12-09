#!/usr/bin/env python3
"""ww2burrow: War Wind II's Burrow, through the screen.

    ww2burrow.py [--asan] [--ww2 DIR] [--out DIR]

Mission 10 gives the player a Burrower. Its commands have Burrow; Burrow waits for a click on
the map. After the click it goes under where it stands and has no commands; a little later it
is under the ground and cannot be selected; then it is up again on the square clicked (or the
nearest one towards itself that it can stand on) and has its commands back. (The rules' other
cases are in the sweep: SWEEP_BURROW=1 build/sweep2.) Exits 1 if a step did not do what it
should. The engine only gets mouse and key commands (engine/bot.h). Settings go to OUT/home.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2mission import Game

MOVE, BURROW = 0, 9
BURROWER = 26
ABOARD, DUG = 4, 512                 # the census's flags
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


def burrow(exe, ww2, out, bad):
    t = Play(exe, ww2, out, 10, bad); g = t.g; check = t.check
    g.send("wait 12")
    bs = [u for u in t.census() if u[1] == BURROWER]
    if not check(g.s.get("scr") == "play" and len(bs) >= 1 and not bs[0][7] & DUG, "mission 10 is on with the player's Burrower on the ground (%s)" % bs):
        t.end(); return
    b = bs[0][0]; x0, y0 = bs[0][2], bs[0][3]
    done = False
    for dx, dy in ((4, 0), (-4, 0), (0, 4), (0, -4), (3, 3), (-3, -3)):
        p, bar = t.bar(b)
        if not check(BURROW in bar and MOVE in bar, "its commands have Move and Burrow (%s)" % sorted(bar)):
            break
        g.shot("ground")
        t.click(bar[BURROW])
        check(g.s.get("pending") == "2008", "Burrow waits for a click on the map (%s)" % g.s.get("pending"))
        t.click((p[0] + dx * PX, p[1] + dy * PX), 3)
        u = t.unit(b)
        check(u[7] & DUG and (u[2], u[3]) == (x0, y0), "a click %d,%d squares off: it is going under on its square (%s)" % (dx, dy, u))
        g.shot("going-under")
        p2, bar = t.bar(b)
        check(not bar, "going under it has no commands (%s)" % sorted(bar))
        if bar:
            t.close()
        g.send("wait 25")
        u = t.unit(b)
        if u[7] & DUG:
            g.send("look %d %d" % (u[2], u[3])); g.send("report")
            seen = [e for e in entries(g.s.get("own", "")) if e[0] == b]
            g.shot("under")
            check(t.select(b) is None, "under the ground it cannot be selected (on the screen's list: %s)" % seen)
        for w in range(30):
            u = t.unit(b)
            if not u[7] & DUG:
                break
            g.send("wait 20")
        u = t.unit(b)
        check(not u[7] & DUG, "it comes up again (%s)" % u)
        if (u[2], u[3]) == (x0 + dx, y0 + dy):
            check(True, "on the square clicked, %d,%d (from %d,%d)" % (u[2], u[3], x0, y0))
            g.send("look %d %d" % (u[2], u[3])); g.shot("up")
            p, bar = t.bar(b)
            check(BURROW in bar and MOVE in bar, "and has its commands back (%s)" % sorted(bar))
            t.close()
            done = True
            break
        print("     it came up on %d,%d, not on the square clicked (it is taken, or it cannot stand there); another direction" % (u[2], u[3]))
        x0, y0 = u[2], u[3]
    check(done, "one trip ended on the square clicked")
    t.end()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2burrow"))
    a = ap.parse_args()
    exe = os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh")
    bad = []
    burrow(exe, a.ww2, os.path.abspath(a.out), bad)
    print("ww2burrow: %d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
