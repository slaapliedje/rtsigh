#!/usr/bin/env python3
"""ww2story: what War Wind II's campaign does between and inside its maps, through the screen.

    ww2story.py [--asan] [--ww2 DIR] [--out DIR]

On map 40 two units that are not the player's have something to say. One is of a type that is
not seen until found; the other is selected, its row of commands opened with the right button,
and Talk to shows its words while the game stands still; a click takes them away. Then map 39 is won with the game's own cheat phrase: it ends in a
question with two answers, and the second leads to map 40, the first to map 41. The engine only
gets mouse and key commands (engine/bot.h); what happened is read from its report. Exits 1 if a
step did not do what it should. Settings go to OUT/home.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2mission import Game

TALK = 25
SQ = 24      # a square of the map on screen
WIN = "!i am the bishop of battle"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2story"))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    exe = os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh")
    bad = []
    g = Game(exe, a.ww2, os.path.abspath(a.out), 40)

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            bad.append(what); g.shot("fail%d" % len(bad))
        return ok

    def level():
        return int(g.s.get("level", "0"))

    def win(g):
        g.send("key return"); g.send("type " + WIN); g.send("key return")
        for _ in range(20):
            g.send("wait 10"); g.send("report")
            if g.s.get("scr") != "play":
                break

    # ---- a unit with something to say
    g.send("wait 12"); g.send("report")
    notes = [[int(x) for x in n.split(":")] for n in g.s.get("notes", "").split(";") if n]
    them = [n for n in notes if n[4] != 102]
    if not check(g.s.get("scr") == "play" and len(notes) == 2 and len(them) == 1, "map 40 is on and two units there have something to say, one of them of the hidden type 102 (%d do)" % len(notes)):
        return 1
    unit, sx, sy = them[0][0], them[0][1], them[0][2]
    g.send("look %d %d" % (sx, sy)); g.send("report")
    view = [int(x) for x in g.s["view"].split(",")]
    x, y = 8 + sx * SQ - view[0] + SQ // 2, 26 + sy * SQ - view[1] + SQ // 2
    g.send("click %d %d L" % (x, y)); g.send("wait 2"); g.send("report")
    check(g.s.get("sel") == "1", "a click selects it, though it is player %d's (%s selected)" % (them[0][3], g.s.get("sel")))
    g.send("click %d %d R" % (x, y)); g.send("wait 2"); g.send("report")
    bar = [[int(v) for v in b.split(":")] for b in g.s.get("bar", "").split(";") if b]
    talk = [b for b in bar if b[0] == TALK]
    if check(len(talk) == 1 and sorted(b[0] for b in bar) == [12, TALK], "the right button opens its commands: Hire, as for anybody of player 9's, and Talk to (%s)" % g.s.get("bar")):
        tick = g.s["tick"]
        g.send("click %d %d L" % (talk[0][1], talk[0][2])); g.send("wait 30"); g.send("report")
        check(g.s.get("scr") == "note" and g.s["tick"] == tick, "Talk to puts its words on the screen and the game stands still (%s, tick %s after %s)" % (g.s.get("scr"), g.s["tick"], tick))
        check(int(g.s.get("ev", "0")) & 16 == 0, "which is not the talk the mission's end asks about: that is the type 102's (events %s)" % g.s.get("ev"))
        g.shot("note")
        g.send("click 250 400 L"); g.send("wait 20"); g.send("report")
        check(g.s.get("scr") == "play" and g.s["tick"] != tick, "a click takes them away and the game goes on (%s)" % g.s.get("scr"))
    g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)
    errs = open(os.path.join(a.out, "stderr.txt")).read()

    # ---- a won map that ends in a question, answered both ways
    for answer, to in ((2, 40), (1, 41)):
        g = Game(exe, a.ww2, os.path.abspath(a.out), 39)
        g.send("wait 12"); g.send("report")
        win(g)
        if not check(g.s.get("scr") == "won", "map 39 is won with the game's phrase (%s)" % g.s.get("scr")):
            return 1
        g.send("click 250 250 L"); g.send("wait 3"); g.send("report")
        opt = [[int(v) for v in o.split(":")] for o in g.s.get("opt", "").split(";") if o]
        if check(g.s.get("scr") == "ask" and g.s.get("ask") == "9" and len(opt) == 2, "a click brings its question (%s, question %s)" % (g.s.get("scr"), g.s.get("ask"))):
            if answer == 2:
                g.shot("ask")
            g.send("click 250 60 L"); g.send("wait 3"); g.send("report")
            check(g.s.get("scr") == "ask", "a click beside the answers changes nothing (%s)" % g.s.get("scr"))
            g.send("click %d %d L" % (opt[answer - 1][0], opt[answer - 1][1]))
            for _ in range(30):
                g.send("wait 10"); g.send("report")
                if g.s.get("scr") == "carry":           # who comes along: nobody (ww2carry.py is the test of that screen)
                    g.send("key return"); g.send("report")
                if g.s.get("scr") == "briefing":        # the next map's words: Yes
                    g.begin()
                if g.s.get("scr") == "play" and level() != 39:
                    break
            check(g.s.get("scr") == "play" and level() == to, "answer %d leads to map %d (%s, map %d)" % (answer, to, g.s.get("scr"), level()))
        g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)
        errs += open(os.path.join(a.out, "stderr.txt")).read()
    check("ERROR" not in errs and "runtime error" not in errs, "nothing from the memory checker")
    print("%d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
