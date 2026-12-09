#!/usr/bin/env python3
"""ww2fly: War Wind II's Fly, Land and Unload, through the screen.

    ww2fly.py [--asan] [--ww2 DIR] [--out DIR]

Mission 43 gives the player two WASPs on the ground, each with a rider. A WASP only flies: on
the ground its commands have Fly and Unload and no Move. Fly takes it up on its square; then
Move is there, and Land where Fly was. It is sent five squares on and stays up there. Land
brings it down; Unload and a click on the square next to it put the rider out beside it, and
the WASP is nobody's. The rider, sent at it with the other button, takes it again. Mission 21
has Jump Troops, who walk as well: Move is offered on the ground beside Fly, and in the air one
stays up where it is sent until Land. (The rules' other cases are in the sweep: SWEEP_FLY=1
build/sweep2.) Exits 1 if a step did not do what it should. The engine only gets mouse and key
commands (engine/bot.h). Settings go to OUT/home.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2mission import Game

MOVE, ATTACK, FLY, LAND, GROUP, UNLOAD = 0, 1, 7, 8, 17, 19
WASP, JUMP = 81, 47
ABOARD, AIR, LIFT = 4, 128, 256      # the census's flags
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


def wasp(exe, ww2, out, bad):
    t = Play(exe, ww2, out, 43, bad); g = t.g; check = t.check
    g.send("wait 12")
    units = t.census()
    ws = [u for u in units if u[1] == WASP]
    if not check(g.s.get("scr") == "play" and len(ws) >= 1 and all(not u[7] & (AIR | LIFT) for u in ws), "mission 43 is on with the player's WASPs on the ground (%s)" % ws):
        t.end(); return
    w = ws[0][0]; x0, y0 = ws[0][2], ws[0][3]
    riders = [u for u in units if u[7] & ABOARD and (u[2], u[3]) == (x0, y0)]
    check(len(riders) == 1, "one rider is in the first (%s)" % riders)

    p, b = t.bar(w)
    check(FLY in b and UNLOAD in b and ATTACK in b and MOVE not in b and GROUP not in b and LAND not in b,
          "on the ground its commands have Fly and Unload, and no Move, Group move or Land (%s)" % sorted(b))
    g.shot("ground")
    if not check(FLY in b, "Fly can be clicked"):
        t.end(); return
    t.click(b[FLY], 4)
    u = t.unit(w)
    check(u[7] & LIFT and not u[7] & AIR and (u[2], u[3]) == (x0, y0), "Fly: it is taking off on its square (%s)" % u)
    g.shot("rising")
    g.send("wait 30")
    u = t.unit(w)
    check(u[7] & AIR and not u[7] & LIFT and (u[2], u[3]) == (x0, y0), "a second later it is in the air, on the same square (%s)" % u)
    p, b = t.bar(w)
    check(MOVE in b and GROUP in b and LAND in b and UNLOAD in b and FLY not in b, "in the air its commands have Move, Group move, Land and Unload, and no Fly (%s)" % sorted(b))
    g.shot("air")
    if MOVE in b:
        t.click(b[MOVE]); t.click((p[0] + 5 * PX, p[1]), 20)
        g.shot("going"); g.send("wait 120")
        u = t.unit(w)
        check((u[2], u[3]) == (x0 + 5, y0) and u[7] & AIR, "Move and a click five squares east: it is there, still in the air (%s)" % u)
        rr = [r for r in t.census() if r[0] == riders[0][0]] if riders else []
        check(bool(rr) and rr[0][7] & ABOARD and (rr[0][2], rr[0][3]) == (u[2], u[3]), "its rider is with it (%s)" % rr)
    else:
        t.close()
    p, b = t.bar(w)
    if check(LAND in b, "Land is offered there (%s)" % sorted(b)):
        t.click(b[LAND], 4)
        u = t.unit(w)
        check(u[7] & LIFT and not u[7] & AIR, "Land: it is coming down (%s)" % u)
        g.shot("landing")
        g.send("wait 30")
        u = t.unit(w)
        check(not u[7] & (AIR | LIFT), "a second later it is on the ground (%s)" % u)
    else:
        t.close()
    u = t.unit(w); x1, y1 = u[2], u[3]
    p, b = t.bar(w)
    check(FLY in b and UNLOAD in b and MOVE not in b and LAND not in b, "its commands are those of the ground again (%s)" % sorted(b))
    if check(UNLOAD in b, "Unload can be clicked"):
        t.click(b[UNLOAD])
        check(g.s.get("pending") == "2004", "Unload waits for a click on the map (%s)" % g.s.get("pending"))
        t.click((p[0] + PX, p[1]), 10)
        mine = t.census()
        out = [r for r in mine if riders and r[0] == riders[0][0]]
        check(not [m for m in mine if m[0] == w], "a click on the square east of it: the WASP is not the player's any more")
        check(bool(out) and not out[0][7] & ABOARD and (out[0][2], out[0][3]) == (x1 + 1, y1), "the rider stands on that square (%s; the WASP at %d,%d)" % (out, x1, y1))
        g.send("report")
        empty = [e for e in entries(g.s.get("foes", "")) if e[0] == w]     # unit, type, owner, x, y
        check(bool(empty) and empty[0][2] == 0, "the WASP is nobody's (%s)" % empty)
        g.shot("unloaded")
        # ---- the rider takes it again
        if out and empty and t.select(out[0][0]):
            g.send("report")
            empty = [e for e in entries(g.s.get("foes", "")) if e[0] == w]
            if check(bool(empty), "the empty WASP is on the screen"):
                g.send("click %d %d R" % (empty[0][3], empty[0][4])); g.send("wait 30")
                mine = t.census()
                back = [m for m in mine if m[0] == w]; rr = [m for m in mine if m[0] == out[0][0]]
                check(bool(back) and bool(rr) and rr[0][7] & ABOARD, "the rider sent at it with the other button gets in, and it is the player's again (%s, %s)" % (back, rr))
                p, b = t.bar(w)
                check(FLY in b and UNLOAD in b, "it is offered Fly and Unload again (%s)" % sorted(b))
                t.close()
    else:
        t.close()
    t.end()


def jump(exe, ww2, out, bad):
    t = Play(exe, ww2, out, 21, bad); g = t.g; check = t.check
    g.send("wait 12")
    js = [u for u in t.census() if u[1] == JUMP]
    if not check(g.s.get("scr") == "play" and bool(js) and not js[0][7] & (AIR | LIFT), "mission 21 is on with the player's Jump Troops on the ground (%s)" % js):
        t.end(); return
    j = js[0][0]; x0, y0 = js[0][2], js[0][3]
    p, b = t.bar(j)
    check(MOVE in b and FLY in b and LAND not in b and UNLOAD not in b, "a Jump Troop's commands on the ground have Move and Fly (%s)" % sorted(b))
    if not check(FLY in b, "Fly can be clicked"):
        t.end(); return
    t.click(b[FLY], 34)
    u = t.unit(j)
    check(u[7] & AIR and (u[2], u[3]) == (x0, y0), "Fly: it is in the air on its square (%s)" % u)
    p, b = t.bar(j)
    check(MOVE in b and LAND in b and FLY not in b, "in the air it has Move and Land (%s)" % sorted(b))
    g.shot("jump-air")
    if MOVE in b:
        t.click(b[MOVE]); t.click((p[0] + 4 * PX, p[1] + 2 * PX), 150)
        u = t.unit(j)
        check((u[2], u[3]) == (x0 + 4, y0 + 2) and u[7] & AIR, "sent four squares on it is there and stays in the air (%s)" % u)
    else:
        t.close()
    p, b = t.bar(j)
    if check(LAND in b, "Land is offered there (%s)" % sorted(b)):
        t.click(b[LAND], 34)
        u = t.unit(j)
        check(not u[7] & (AIR | LIFT), "Land: it is on the ground (%s)" % u)
        p, b = t.bar(j)
        check(MOVE in b and FLY in b and LAND not in b, "and has Move and Fly again (%s)" % sorted(b))
        t.close()
    else:
        t.close()
    t.end()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2fly"))
    a = ap.parse_args()
    exe = os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh")
    bad = []
    out = os.path.abspath(a.out)
    wasp(exe, a.ww2, os.path.join(out, "wasp"), bad)
    jump(exe, a.ww2, os.path.join(out, "jump"), bad)
    print("ww2fly: %d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
