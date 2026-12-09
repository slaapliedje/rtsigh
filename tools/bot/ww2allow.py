#!/usr/bin/env python3
"""ww2allow: what a War Wind II map lets the player build, seen through the screen.

    ww2allow.py [--asan] [--ww2 DIR] [--out DIR] [--exe FILE]

The first S.U.N. mission forbids every building and the fourth four of the side's ten (the map
file's last blocks, docs/formats.md "What a map lets a side make"). On each a Farmer of the
player's is selected, its row of commands opened and Build clicked, with resources for
everything: on the first the list must be empty (without the map's say it holds three
buildings), on the fourth it must offer something and nothing the map forbids. The engine only gets mouse and key commands (engine/bot.h); what
happened is read from its report. Exits 1 if a step did not do what it should. Settings go to
OUT/home.
"""
import argparse, os, struct, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2mission import Game

U_FARMER, CMD_BUILD, BTN_BUILD = 14, 3, 1
SUN_BUILDINGS = (13, 14, 17, 20, 16, 18, 19, 21, 22, 15)   # the byte of the side's array each of its building types 0-9 has


def forbidden(ww2, level):
    """The side's building types the map's first array forbids, read from the map itself."""
    path = None
    for base, _, files in os.walk(ww2):
        for f in files:
            if f.upper() == "LEVELS.DAT" and os.path.basename(base).upper() == "LEVELS":
                path = os.path.join(base, f)
    d = open(path, "rb").read()
    n = struct.unpack_from("<I", d, 0)[0]
    o = struct.unpack_from("<%dI" % (n + 1), d, 4)
    lv = d[o[level - 1]:o[level]]
    at = len(lv) - 139
    assert struct.unpack_from("<II", lv, at) == (1, 27)
    sun = lv[at + 8:at + 35]
    return [t for t in range(10) if sun[SUN_BUILDINGS[t]]]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2allow"))
    ap.add_argument("--exe", default=None)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    bad, errs, g = [], "", None

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            bad.append(what); g.shot("fail%d" % len(bad))
        return ok

    for level, count in ((1, 10), (4, 4)):
        no = forbidden(a.ww2, level)
        g = Game(a.exe or os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh"), a.ww2, os.path.abspath(a.out), level)
        g.send("wait 12"); g.send("set res 30000"); g.send("report")
        check(len(no) == count, "map %d forbids %d of the side's ten buildings (%s)" % (level, count, no))
        farmers = [u for u in entries(g.s.get("own", "")) if u[1] == U_FARMER]
        if check(g.s.get("scr") == "play" and bool(farmers), "it is on and a Farmer of the player's is in view"):
            f = farmers[0]
            g.send("click %d %d L" % (f[2], f[3])); g.send("click %d %d R" % (f[2], f[3])); g.send("report")
            bar = [b for b in entries(g.s.get("bar", "")) if b[0] == CMD_BUILD]
            if check(len(bar) == 1, "its row of commands has Build"):
                g.send("click %d %d L" % (bar[0][1], bar[0][2])); g.send("report")
                offered = sorted(b[1] for b in entries(g.s.get("btn", "")) if b[0] == BTN_BUILD)
                if count == 10:
                    check(not offered, "the list is empty (%s)" % offered)
                else:
                    check(bool(offered), "the list offers something (%s)" % offered)
                    check(not [t for t in offered if t in no], "and nothing the map forbids")
                g.shot("list%d" % level)
        g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)
        errs += open(os.path.join(a.out, "stderr.txt")).read()
    check("ERROR" not in errs and "runtime error" not in errs, "nothing from the memory checker")
    print("%d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
