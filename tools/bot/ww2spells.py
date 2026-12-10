#!/usr/bin/env python3
"""ww2spells: War Wind II's spells and inventions, through the screen.

    ww2spells.py [--asan] [--ww2 DIR] [--out DIR]

Mission 20, where the player starts with Alchemists and Psionics. An Alchemist's command row has
Cast; its list is the one brew of its level, and a click on it puts the potion in its hands for
the spell's mana at once; brewing goes on until the plate is crossed (no mana left, or no hand
free), and a click on a crossed plate only says why. A Psionic's one spell waits for a click on
the map; Escape ends the waiting; cast at another unit it takes its mana and that unit has the
spell on it (report: fx=); cast at ground nobody stands on it comes to nothing, takes no mana
and says so. Mission 11: the leader's list has the six spells of its kind, the ones it has not
the mana for crossed. Map 55: the Base offers the next spell level,
and researching it raises the player's (report: lvl=). Exits 1 if a step did not do what it
should. The engine only gets mouse and key commands (engine/bot.h) and the bots' shortcuts
"set res" and "set inf". Settings go to OUT/home.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2mission import Game

BTN_RESEARCH, BTN_SPELL, CMD_CAST = 2, 10, 11
PEND_CAST = 2050
ALCHEMIST, PSIONIC, GAMON, BASE = 39, 41, 98, 23
POISON, DARK, DARK_BIT = 18, 12, 0x80
COST = {POISON: 20, DARK: 15}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2spells"))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    exe = os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh")
    bad = []
    g = None

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            bad.append(what); g.shot("fail%d" % len(bad))
        return ok

    def first():      # unit, life, sx, sy, armour, rage, frozen, free hands, ...
        return [int(x) for x in g.s.get("first", "-1").split(":")]

    def casters():    # unit, type, mana, level, sx, sy: the player's
        return entries(g.s.get("cast", ""))

    def caster(unit):
        return ([c for c in casters() if c[0] == unit] or [None])[0]

    def spells():     # kind, value, crossed, x, y
        return [b for b in entries(g.s.get("btn", "")) if b[0] == BTN_SPELL]

    def on_screen(unit):
        c = caster(unit)
        g.send("look %d %d" % (c[4], c[5])); g.send("report")
        return ([u for u in entries(g.s.get("own", "")) if u[0] == unit] or [None])[0]

    def open_list(unit):   # select it, open its command row, Cast: its spell plates (None: no Cast in the row)
        me = on_screen(unit)
        if not me:
            return None
        ox = oy = 0
        for ox, oy in ((0, 0), (3, 0), (-3, 0), (3, -6), (-3, -6), (6, -3), (-6, -3), (0, -8)):
            g.send("click %d %d L" % (me[2] + ox, me[3] + oy)); g.send("report")
            if first()[0] == unit:
                break
        if first()[0] != unit:
            return None
        g.send("click %d %d R" % (me[2] + ox, me[3] + oy)); g.send("report")
        bar = [b for b in entries(g.s.get("bar", "")) if b[0] == CMD_CAST]
        if not bar:
            g.send("click %d %d R" % (me[2] + ox, me[3] + oy)); g.send("report")
            bar = [b for b in entries(g.s.get("bar", "")) if b[0] == CMD_CAST]
        if not bar:
            return None
        g.send("click %d %d L" % (bar[0][1], bar[0][2])); g.send("report")
        return spells()

    # ---- mission 20: a brew and an aimed spell
    g = Game(exe, a.ww2, os.path.abspath(a.out), 20)
    g.send("wait 12"); g.send("report")
    if not check(g.s.get("scr") == "play", "mission 20 is on (%s)" % g.s.get("scr")):
        return 1
    alch = [c for c in casters() if c[1] == ALCHEMIST]
    psi = [c for c in casters() if c[1] == PSIONIC]
    if not check(bool(alch) and bool(psi), "the player has Alchemists and Psionics (%s)" % casters()):
        return 1
    al = alch[0][0]
    sp = open_list(al)
    if check(sp is not None and [b[1] for b in sp] == [POISON] and not sp[0][2], "an Alchemist's row has Cast and its list is the Poison Potion, offered (%s)" % sp):
        g.shot("list")
        m0, h0 = caster(al)[2], first()[7]
        g.send("click %d %d L" % (sp[0][3], sp[0][4])); g.send("report")
        check(m0 - COST[POISON] <= caster(al)[2] <= m0 - COST[POISON] + 3 and first()[7] == h0 - 1 and not spells() and g.s.get("pending") == "-1",
              "a click on it: %d mana less, but for what came back meanwhile (%d -> %d), a hand fewer free (%d -> %d), the list shut" % (COST[POISON], m0, caster(al)[2], h0, first()[7]))
        crossed = None
        for _ in range(4):                                # until it cannot: no mana, or no hand free
            sp = open_list(al)
            if not sp or sp[0][2]:
                crossed = sp
                break
            g.send("click %d %d L" % (sp[0][3], sp[0][4])); g.send("report")
        if check(bool(crossed), "brewing on, the plate ends up crossed (mana %d, %d hands free)" % (caster(al)[2], first()[7])):
            m0, h0 = caster(al)[2], first()[7]
            g.send("click %d %d L" % (crossed[0][3], crossed[0][4])); g.send("report")
            check(g.s.get("msg", "") != "" and caster(al)[2] == m0 and first()[7] == h0 and g.s.get("pending") == "-1",
                  "a click on the crossed plate only says why (%r)" % g.s.get("msg"))
            g.shot("crossed")
        g.send("key esc"); g.send("report")

    ps = psi[0][0]
    sp = open_list(ps)
    if check(sp is not None and [b[1] for b in sp] == [DARK] and not sp[0][2], "a Psionic's list is Darkened Mind, offered (%s)" % sp):
        g.send("click %d %d L" % (sp[0][3], sp[0][4])); g.send("report")
        check(g.s.get("pending") == str(PEND_CAST + DARK), "a click on it waits for a click on the map (pending %s)" % g.s.get("pending"))
        g.send("key esc"); g.send("report")
        check(g.s.get("pending") == "-1" and not spells(), "Escape ends the waiting and shuts the list (pending %s)" % g.s.get("pending"))

        # at ground nobody stands on: nothing, and the game's line
        me = on_screen(ps)
        near = [u for u in entries(g.s.get("own", "")) + entries(g.s.get("foes", "")) if len(u) > 3]
        nothing = False
        for dx, dy in ((2, 1), (-2, 1), (2, -2), (-2, -2), (3, 0), (-3, 0), (0, 3), (0, -3)):
            x, y = me[2] + dx * 24, me[3] + dy * 24
            if any(abs(u[2] - x) < 30 and abs(u[3] - y) < 30 for u in near):
                continue
            sp = open_list(ps)
            if not sp or sp[0][2]:
                break
            m0 = caster(ps)[2]
            g.send("click %d %d L" % (sp[0][3], sp[0][4])); g.send("click %d %d L" % (x, y)); g.send("wait 20"); g.send("report")
            if caster(ps)[2] >= m0 and g.s.get("msg", "") != "":
                nothing = True
                check(g.s.get("pending") == "-1", "cast at empty ground it comes to nothing, takes no mana and says so (%r)" % g.s.get("msg"))
                break
            g.send("wait 60")
        check(nothing, "an empty square was found to cast at")

        # at another unit of the player's: that unit has the spell on it
        sp = open_list(ps)
        me = on_screen(ps)
        others = [u for u in entries(g.s.get("own", "")) if u[0] != ps and abs(u[2] - me[2]) <= 8 * 24 and abs(u[3] - me[3]) <= 8 * 24 and 30 < u[2] < 470 and 50 < u[3] < 430]
        if check(bool(sp) and not sp[0][2] and bool(others), "Darkened Mind is offered again and another unit is in view (%s)" % (others[:3],)):
            t = others[0]
            m0 = caster(ps)[2]
            g.send("click %d %d L" % (sp[0][3], sp[0][4])); g.send("click %d %d L" % (t[2], t[3]))
            hit = None
            for _ in range(20):
                g.send("wait 10"); g.send("report")
                hit = [f for f in entries(g.s.get("fx", "")) if f[2] & DARK_BIT]
                if hit:
                    break
            m1 = caster(ps)[2]
            check(bool(hit) and m0 - COST[DARK] <= m1 <= m0 - COST[DARK] + 8, "cast at a unit: that unit has the spell on it (%s) for %d mana (%d -> %d)" % (hit, COST[DARK], m0, m1))
            g.shot("cast")
    g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)

    # ---- mission 11: a list of six
    g = Game(exe, a.ww2, os.path.abspath(a.out), 11)
    g.send("wait 12"); g.send("report")
    if g.s.get("scr") != "play":                          # the screen of who comes along: Go
        g.send("key return"); g.send("wait 4"); g.send("report")
        if g.s.get("scr") == "briefing":
            g.send("key y"); g.send("wait 4"); g.send("report")
    if check(g.s.get("scr") == "play", "mission 11 is on (%s)" % g.s.get("scr")):
        lead = [c for c in casters() if c[1] == GAMON]
        if check(bool(lead) and lead[0][3] == 6, "the player's Gamon has spell level 6 (%s)" % lead):
            sp = open_list(lead[0][0])
            mana = caster(lead[0][0])[2]
            check(sp is not None and [b[1] for b in sp] == [6, 7, 8, 9, 10, 11], "its list is the six spells of its kind (%s)" % sp)
            if sp and len(sp) == 6:
                check([b[2] for b in sp] == [0, 0, 0, 0, 1, 1], "with %d mana the first four are offered; Wind Spirit (85) and Implore For Help (600) are crossed" % mana)
                g.shot("six")
                g.send("click %d %d L" % (sp[5][3], sp[5][4])); g.send("report")
                check("mana" in g.s.get("msg", "") and g.s.get("pending") == "-1", "a click on Implore For Help: not enough mana, and nothing waits for a click (%r)" % g.s.get("msg"))
    g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)

    # ---- map 55: the Base researches the next spell level
    g = Game(exe, a.ww2, os.path.abspath(a.out), 55)
    g.send("wait 12"); g.send("report")
    if g.s.get("scr") != "play":
        g.send("key return"); g.send("wait 4"); g.send("report")
        if g.s.get("scr") == "briefing":
            g.send("key y"); g.send("wait 4"); g.send("report")
    if check(g.s.get("scr") == "play", "map 55 is on (%s)" % g.s.get("scr")):
        g.send("look 65 63"); g.send("set res 30000"); g.send("set inf 5000"); g.send("report")
        base = [b for b in entries(g.s.get("blds", "")) if b[1] == BASE and b[2] == 1]
        lvl0 = g.s.get("lvl", "")
        if check(bool(base) and lvl0 == "1:1", "the player's Base is in view and its spell levels are 1 and 1 (%s, %s)" % (base, lvl0)):
            g.send("click %d %d L" % (base[0][3], base[0][4])); g.send("report")
            r = [b for b in entries(g.s.get("btn", "")) if b[0] == BTN_RESEARCH and b[1] >= 21]
            if check(len(r) == 1 and r[0][1] == 21 and not r[0][2], "it offers the next spell level (%s)" % r):
                g.shot("research")
                res = int(g.s["res"])
                g.send("click %d %d L" % (r[0][3], r[0][4])); g.send("report")
                check(int(g.s["res"]) < res, "a click on it is paid for (%d -> %s)" % (res, g.s["res"]))
                for _ in range(80):
                    g.send("wait 50"); g.send("report")
                    if g.s.get("lvl") != lvl0:
                        break
                check(g.s.get("lvl") == "2:1", "and in time the player's spell level is 2 (%s)" % g.s.get("lvl"))
                g.send("click %d %d L" % (base[0][3], base[0][4])); g.send("report")
                r = [b for b in entries(g.s.get("btn", "")) if b[0] == BTN_RESEARCH and b[1] >= 21]
                check(len(r) == 1 and r[0][2] == 1, "after which it shows the one after, crossed with the influence spent (%s)" % r)
                g.send("set inf 5000"); g.send("report")
                r = [b for b in entries(g.s.get("btn", "")) if b[0] == BTN_RESEARCH and b[1] >= 21]
                check(len(r) == 1 and not r[0][2], "and offered again with 5000 influence (%s)" % r)
                g.shot("research2")
    g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)

    print("%d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
