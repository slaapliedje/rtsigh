#!/usr/bin/env python3
"""ww2animals: War Wind II's Mount, Unload of a mount, Pacify and Tame, through the screen.

    ww2animals.py [--asan] [--ww2 DIR] [--out DIR]

Mission 2 gives the player a mounted Cavalier. Its commands have Unload and no Mount; Unload
and a click beside it put the Cavalier on that square and leave a Bonca that is nobody's. The
Cavalier's commands have Mount; a click on empty ground does nothing, a click on the Bonca
sends it there, and the mounted Cavalier is the player's again with its rider in it. Then a
Zoologist and two Boncas are put on the map (the bots' shortcut "set unit"): its commands have
Pacify and Tame; Pacify and a click make a Bonca evasive, Tame and a click make one the
player's, after which Tame is not offered any more. (The rules' other cases are in the sweep:
SWEEP_ANIMALS=1 build/sweep2.) Exits 1 if a step did not do what it should. The engine only
gets mouse and key commands (engine/bot.h) and the shortcut. Settings go to OUT/home, with
"Fix Computer" on: with the game's slips the creatures' routine of a campaign map sets a
Bonca's stance again every game step, and a pacified one would not stay evasive.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2mission import Game

MOVE, TAME, UNLOAD, MOUNT, PACIFY = 0, 16, 19, 20, 21
BONCA, CAVALIER, MOUNTED, ZOOLOGIST = 0, 19, 24, 77
EVASIVE = 3
ABOARD, AIR, LIFT = 4, 128, 256      # the census's flags
PX = 24                              # a square on the screen


class Play:
    def __init__(self, exe, ww2, out, level, bad):
        os.makedirs(os.path.join(out, "home"), exist_ok=True)
        with open(os.path.join(out, "home", "options.cfg"), "w") as f:
            f.write("Fix Computer Players=1\n")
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


def put(t, type_, x, y, nobody=False):     # a new unit on a free square near x, y: its number, or None
    g = t.g
    for dy in (0, 1, -1, 2, -2):
        for dx in (0, 1, -1, 2, -2):
            g.send("report"); before = g.s.get("units")
            g.send("set unit %d" % ((x + dx) + 256 * (y + dy) + 65536 * (type_ + 1) + (16777216 if nobody else 0)))
            if "err" in g.s:
                continue
            g.send("look %d %d" % (x + dx, y + dy)); g.send("report")
            if nobody:
                f = [e for e in entries(g.s.get("foes", "")) if e[1] == type_ and e[2] == 0]
                f = [e for e in f if e[0] == max(v[0] for v in f)]
            else:
                f = [u for u in t.census() if u[1] == type_ and (u[2], u[3]) == (x + dx, y + dy)]
            if f:
                return f[0][0]
    return None


def foe(t, i, x, y):      # a unit that is not the player's, as the report has it: unit, type, owner, x, y, stance
    g = t.g
    g.send("look %d %d" % (x, y)); g.send("report")
    f = [e for e in entries(g.s.get("foes", "")) if e[0] == i]
    return f[0] if f else None


def animals(exe, ww2, out, bad):
    t = Play(exe, ww2, out, 2, bad); g = t.g; check = t.check
    g.send("wait 12")
    units = t.census()
    ms = [u for u in units if u[1] == MOUNTED]
    if not check(g.s.get("scr") == "play" and len(ms) >= 1, "mission 2 is on with the player's mounted Cavalier (%s)" % ms):
        t.end(); return
    m = ms[0][0]; x0, y0 = ms[0][2], ms[0][3]
    riders = [u for u in units if u[7] & ABOARD and (u[2], u[3]) == (x0, y0) and u[1] == CAVALIER]
    if not check(len(riders) == 1, "a Cavalier is in it (%s)" % riders):
        t.end(); return
    r = riders[0][0]
    p, b = t.bar(m)
    check(UNLOAD in b and MOVE in b and MOUNT not in b and TAME not in b and PACIFY not in b, "its commands have Move and Unload, and no Mount, Tame or Pacify (%s)" % sorted(b))
    g.shot("mounted")
    if not check(UNLOAD in b, "Unload can be clicked"):
        t.end(); return
    t.click(b[UNLOAD])
    check(g.s.get("pending") == "2004", "Unload waits for a click on the map (%s)" % g.s.get("pending"))
    t.click((p[0], p[1]), 12)
    mine = t.census()
    rr = [u for u in mine if u[0] == r]
    check(not [u for u in mine if u[0] == m], "a click on it: the mount is not the player's any more")
    check(bool(rr) and not rr[0][7] & ABOARD and max(abs(rr[0][2] - x0), abs(rr[0][3] - y0)) == 1, "the Cavalier stands beside it (%s; the mount at %d,%d)" % (rr, x0, y0))
    e = foe(t, m, x0, y0)
    check(bool(e) and e[1] == BONCA and e[2] == 0, "what is left is a Bonca that is nobody's (%s)" % (e,))
    g.shot("off")
    if not (rr and e):
        t.end(); return
    p, b = t.bar(r)
    check(MOUNT in b and UNLOAD not in b and TAME not in b and PACIFY not in b, "the Cavalier's commands have Mount, and no Unload, Tame or Pacify (%s)" % sorted(b))
    if check(MOUNT in b, "Mount can be clicked"):
        t.click(b[MOUNT])
        check(g.s.get("pending") == "2007", "Mount waits for a click on the map (%s)" % g.s.get("pending"))
        g.send("report")
        own = [u for u in entries(g.s.get("own", "")) if u[0] == r]
        t.click((own[0][2], own[0][3]), 20)                # on itself: no Bonca
        u = t.unit(r)
        check(g.s.get("pending") in ("-1", None) and u and not u[7] & ABOARD and e and foe(t, m, x0, y0)[1] == BONCA, "a click where no Bonca is does nothing (%s, pending %s)" % (u, g.s.get("pending")))
        p, b = t.bar(r)
        if check(MOUNT in b, "Mount is still offered"):
            t.click(b[MOUNT])
            e = foe(t, m, x0, y0)
            if check(bool(e), "the Bonca is on the screen"):
                t.click((e[3], e[4]), 60)
                mine = t.census()
                back = [u for u in mine if u[0] == m]; rr = [u for u in mine if u[0] == r]
                check(bool(back) and back[0][1] == MOUNTED and bool(rr) and rr[0][7] & ABOARD, "a click on the Bonca: the mounted Cavalier is the player's again, the Cavalier in it (%s, %s)" % (back, rr))
                g.shot("on-again")
                p, b = t.bar(m)
                check(UNLOAD in b and MOUNT not in b, "and is offered Unload again (%s)" % sorted(b))
                t.close()
    else:
        t.close()

    # ---- a Zoologist and two Boncas
    z = put(t, ZOOLOGIST, x0 + 3, y0 + 3)
    if not check(z is not None, "a Zoologist of the player's is put on the map"):
        t.end(); return
    u = t.unit(z); zx, zy = u[2], u[3]
    b1 = put(t, BONCA, zx + 2, zy, True)
    if not check(b1 is not None, "and a Bonca that is nobody's, two squares from it"):
        t.end(); return
    p, b = t.bar(z)
    check(PACIFY in b and TAME in b and MOUNT not in b, "the Zoologist's commands have Pacify and Tame, and no Mount (%s)" % sorted(b))
    g.shot("zoologist")
    if check(PACIFY in b, "Pacify can be clicked"):
        t.click(b[PACIFY])
        check(g.s.get("pending") == "2006", "Pacify waits for a click on the map (%s)" % g.s.get("pending"))
        e = foe(t, b1, zx, zy)
        if check(bool(e) and e[5] != EVASIVE, "the Bonca is on the screen and not evasive (%s)" % (e,)):
            t.click((e[3], e[4]), 90)
            e = foe(t, b1, zx, zy)
            check(bool(e) and e[5] == EVASIVE and e[2] == 0, "a click on it: the Bonca is evasive, and still nobody's (%s)" % (e,))
            g.shot("pacified")
    else:
        t.close()
    tamed = False
    for go in range(5):
        u = t.unit(z)
        if not u:
            break
        zx, zy = u[2], u[3]
        b2 = put(t, BONCA, zx - 2, zy, True)
        if not check(b2 is not None, "another Bonca that is nobody's is put beside the Zoologist"):
            break
        p, b = t.bar(z)
        if not check(TAME in b, "Tame can be clicked (%s)" % sorted(b)):
            t.close(); break
        t.click(b[TAME])
        check(g.s.get("pending") == "2005", "Tame waits for a click on the map (%s)" % g.s.get("pending"))
        e = foe(t, b2, zx, zy)
        if not check(bool(e), "the Bonca is on the screen"):
            break
        t.click((e[3], e[4]), 30)
        for w in range(20):
            if [v for v in t.census() if v[0] == b2] or not foe(t, b2, zx, zy):
                break
            g.send("wait 60")
        got = [v for v in t.census() if v[0] == b2]
        if got:
            check(got[0][1] == BONCA, "Tame and a click on it: the Bonca is the player's (%s, try %d)" % (got, go + 1))
            g.shot("tamed")
            p, b = t.bar(z)
            check(TAME not in b and PACIFY in b, "with one animal tamed the Zoologist is not offered Tame any more (%s)" % sorted(b))
            t.close()
            tamed = True
            break
        print("     the Bonca died of the blows before it was tamed; another")
    check(tamed, "a Bonca was tamed within five tries")
    t.end()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2animals"))
    a = ap.parse_args()
    exe = os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh")
    bad = []
    animals(exe, a.ww2, os.path.abspath(a.out), bad)
    print("ww2animals: %d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
