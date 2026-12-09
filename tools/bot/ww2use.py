#!/usr/bin/env python3
"""ww2use: using what a War Wind II unit holds, through the screen.

    ww2use.py [--asan] [--ww2 DIR] [--out DIR] [--level N]

Selects the player's leader on a mission (level 15 by default) and hands it one thing after
another with the bots' shortcut "set give K" (engine/bot.h). Each thing must show as a button on
its place in the panel, and a click on it must do what the thing does: Shield Armor only counts
as armour; a Medical Kit heals, three times; a Teleport Device waits for a click on the map and
takes the leader there for half its life; a Cryo Bomb in hands without the bomb skill goes off
there, with the game's words for it; a Rage Potion gives armour and, 250 steps on, the leader is
dead and the mission lost. Exits 1 if a step did not do what it should. Settings go to OUT/home.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2mission import Game

BTN_ITEM = 7
KIT, RAGE, CRYO, ARMOUR, TELEPORT = 1, 3, 6, 8, 12
PEND_USE = 2002
SQ = 24


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2use"))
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

    def items():      # the panel's buttons for held things: [place, x, y]
        return [[int(x) for x in b.split(":")] for b in g.s.get("btn", "").split(";") if b and b.split(":")[0] == str(BTN_ITEM)]

    def sel():        # unit, life, sx, sy, armour, rage, frozen, free hands, bomb skill
        return [int(x) for x in g.s.get("first", "-1").split(":")]

    def held(unit):   # the kinds the unit holds
        for e in g.s.get("carry", "").split(";"):
            if e.startswith("%d:" % unit):
                return [int(k) for k in e.split(":")[1].split(",") if k]
        return []

    def give(kind):
        g.send("set give %d" % kind); g.send("wait 2"); g.send("report")

    def where():      # the leader's place on screen
        me = [u for u in entries(g.s.get("own", "")) if u[0] == lead[0]]
        return me[0] if me else None

    g.send("wait 12"); g.send("report")
    lead = g.three("lead")
    if not check(g.s.get("scr") == "play" and lead[0] >= 0, "the mission is on, with a leader (%s)" % lead):
        return 1
    g.send("look %d %d" % (lead[1], lead[2])); g.send("report")
    me = where()
    if not check(me is not None, "the leader is in view"):
        return 1
    g.send("click %d %d L" % (me[2], me[3])); g.send("wait 2"); g.send("report")
    s0 = sel()
    if not check(s0[0] == lead[0] and s0[7] >= 1, "it is selected and has a free hand (%s)" % s0):
        return 1
    full = s0[1]

    give(ARMOUR)
    def button():     # the button of the last thing handed over (the highest place): kind, place, crossed, x, y
        bs = items()
        return bs[-1] if bs else None

    ba = button()
    s1 = sel()
    if check(ARMOUR in held(lead[0]) and ba is not None and s1[4] == s0[4] + 1, "Shield Armor in hand: a button on its place, armour %d -> %d" % (s0[4], s1[4])):
        g.send("click %d %d L" % (ba[3], ba[4])); g.send("wait 2"); g.send("report")
        check(ARMOUR in held(lead[0]) and g.s.get("pending") == "-1", "a click on it uses nothing up")
    g.send("key d"); g.send("wait 2"); g.send("report")     # the Drop command's key
    check(ARMOUR not in held(lead[0]) and sel()[4] == s0[4], "put down again, the armour is %d as before" % sel()[4])

    give(KIT)
    g.send("set hp 5"); g.send("wait 1"); g.send("report")
    bk = button()
    if check(KIT in held(lead[0]) and bk is not None and sel()[1] == 5, "a Medical Kit in hand, the leader at 5 life"):
        for use in (1, 2, 3):
            g.send("set hp 5"); g.send("wait 1"); g.send("click %d %d L" % (bk[3], bk[4])); g.send("wait 2"); g.send("report")
            life = sel()[1]
            check((16 <= life <= full) or life == full, "use %d heals it to %d of %d" % (use, life, full))
            if use == 1:
                g.shot("kit")
        check(KIT not in held(lead[0]), "after three uses the kit is gone")

    give(TELEPORT)
    bt = button()
    before = sel()
    if check(TELEPORT in held(lead[0]) and bt is not None, "a Teleport Device in hand"):
        went = False
        for dx, dy in ((3, 0), (-3, 0), (0, 3), (0, -3), (2, 2), (-2, -2), (2, -2), (-2, 2)):
            g.send("look %d %d" % (before[2], before[3])); g.send("report")
            me = where()
            g.send("click %d %d L" % (bt[3], bt[4])); g.send("wait 2"); g.send("report")
            if not check(g.s.get("pending") == str(PEND_USE), "a click on it waits for a click on the map (pending %s)" % g.s.get("pending")):
                break
            g.send("click %d %d L" % (me[2] + dx * SQ, me[3] + dy * SQ)); g.send("wait 2"); g.send("report")
            now = sel()
            if (now[2], now[3]) == (before[2] + dx, before[3] + dy):
                went = True
                check(now[1] == max(1, before[1] // 2) and TELEPORT not in held(lead[0]), "it is %d,%d squares off at once, at half its life (%d -> %d), and the device is gone" % (dx, dy, before[1], now[1]))
                g.shot("teleport")
                break
            if not check((now[2], now[3]) == (before[2], before[3]) and TELEPORT in held(lead[0]), "no room %d,%d squares off: it stays and keeps the device" % (dx, dy)):
                break
        check(went, "the Teleport Device took it somewhere")

    g.send("set hp %d" % full); g.send("wait 1")
    give(RAGE)
    br = button()
    s2 = sel()
    if check(RAGE in held(lead[0]) and br is not None, "a Rage Potion in hand"):
        g.send("click %d %d L" % (br[3], br[4])); g.send("wait 2"); g.send("report")
        s3 = sel()
        check(s3[5] == 1 and s3[4] == s2[4] + 5 and RAGE not in held(lead[0]), "drunk: raging, armour %d -> %d" % (s2[4], s3[4]))

    give(CRYO)
    bc = button()
    s4 = sel()
    if check(CRYO in held(lead[0]) and bc is not None, "a Cryo Bomb in hand (bomb skill %d)" % s4[8]):
        g.send("look %d %d" % (s4[2], s4[3])); g.send("set msg 0"); g.send("report")
        me = where()
        g.send("click %d %d L" % (bc[3], bc[4])); g.send("wait 2"); g.send("report")
        check(g.s.get("pending") == str(PEND_USE), "a click on it waits for a click on the map")
        g.send("click %d %d L" % (me[2] + 2 * SQ, me[3])); g.send("wait 2"); g.send("report")
        s5 = sel()
        if s4[8] < 1:
            check(CRYO not in held(lead[0]) and g.s.get("msg", "") != "" and s5[1] <= s4[1] and s5[6] == 1,
                  "without the bomb skill it goes off in its hands: frozen, life %d -> %d, and the game says so (%s)" % (s4[1], s5[1], g.s.get("msg", "")[:20] + "..."))
            g.shot("cryo")
        else:
            check(g.s.get("pending") == "-1", "with the bomb skill it is on its way to throw")

    g.send("wait 250"); g.send("report")
    check(g.three("lead")[0] != lead[0], "250 steps after the potion the leader is dead")
    g.send("wait 200"); g.send("report")
    check(g.s.get("scr") == "lost", "and the mission is lost (%s)" % g.s.get("scr"))
    g.shot("after")
    g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)
    err = open(os.path.join(a.out, "stderr.txt")).read()
    check("ERROR" not in err and "runtime error" not in err, "nothing from the memory checker")
    print("%d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
