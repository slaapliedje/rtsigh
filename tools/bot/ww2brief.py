#!/usr/bin/env python3
"""ww2brief: War Wind II's words before a campaign map, through the screen.

    ww2brief.py [--asan] [--ww2 DIR] [--out DIR]

Every one of the 48 maps begins under its words with "Start Game?", Yes and No on the screen. On
map 1 the game stands still under them; a click beside the answers and a key that is neither change
nothing; a click on Yes starts the map. Won with the game's phrase, the next map brings its own
words after the choosing screen, and Enter there starts it. The key y starts map 5; a click on No
leaves map 3 and the key n map 4. Exits 1 if a step did not do what it should. Settings go to OUT/home.
"""
import argparse, os, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.dirname(__file__))
from ww2mission import Game

WIN = "!i am the bishop of battle"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2brief"))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    exe = os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh")
    out = os.path.abspath(a.out)
    bad = []
    g = None

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            bad.append(what)
            if g and g.p.poll() is None:
                g.shot("fail%d" % len(bad))
        return ok

    def at(key):
        return [int(x) for x in g.s.get(key, "-1:-1").split(":")]

    def end(g):
        if g.p.poll() is None:
            g.p.stdin.write("quit\n"); g.p.stdin.flush()
        g.p.wait(timeout=60)
        return g.p.returncode

    # every map: its words are up, and the answers are on the screen
    wrong = []; fewest = most = None
    for level in range(1, 49):
        g = Game(exe, a.ww2, out, level, words=True)
        g.send("wait 1"); g.send("report")
        n = int(g.s.get("words", "0")); yes = at("yes"); no = at("no")
        if not (g.s.get("scr") == "briefing" and g.s.get("level") == str(level) and n >= 10 and yes[0] == 284 and no[0] == 324 and yes[1] == no[1] and 0 < yes[1] < 462):
            wrong.append("%d (%s, %d lines, Yes at %s)" % (level, g.s.get("scr"), n, yes))
        fewest = n if fewest is None else min(fewest, n); most = n if most is None else max(most, n)
        if end(g) != 0:
            wrong.append("%d: the engine ended with %s" % (level, g.p.returncode))
    g = None
    check(not wrong, "all 48 maps begin under their words, %s to %s lines, with Yes and No on the screen%s" % (fewest, most, ": not " + "; ".join(wrong) if wrong else ""))

    # map 1: the game stands still; only the answers do anything
    g = Game(exe, a.ww2, out, 1, words=True)
    g.send("wait 1"); g.send("report")
    tick = g.s.get("tick")
    g.shot("words")
    g.send("wait 40"); g.send("report")
    check(g.s.get("scr") == "briefing" and g.s.get("tick") == tick, "map 1: the game stands still under them (tick %s after %s)" % (g.s.get("tick"), tick))
    yes = at("yes"); no = at("no")
    g.send("click 300 200 L"); g.send("click %d %d L" % ((yes[0] + no[0]) // 2, yes[1] + 30)); g.send("type x"); g.send("click %d %d R" % (yes[0], yes[1])); g.send("report")
    check(g.s.get("scr") == "briefing", "a click beside the answers, another key and the right button change nothing (%s)" % g.s.get("scr"))
    g.send("move %d %d" % (yes[0], yes[1])); g.shot("yes")
    g.send("click %d %d L" % (yes[0], yes[1])); g.send("wait 30"); g.send("report")
    check(g.s.get("scr") == "play" and g.s.get("tick") != tick, "a click on Yes starts the map (%s, tick %s)" % (g.s.get("scr"), g.s.get("tick")))

    # the next map has its own, after the choosing screen
    g.send("key return"); g.send("type " + WIN); g.send("key return")
    for _ in range(20):
        g.send("wait 10"); g.send("report")
        if g.s.get("scr") != "play":
            break
    if check(g.s.get("scr") == "won", "map 1 is won with the game's phrase (%s)" % g.s.get("scr")):
        for _ in range(12):
            g.send("click 300 200 L"); g.send("wait 10"); g.send("report")
            if g.s.get("level") == "2":
                break
        if g.s.get("scr") == "carry":
            g.send("key return"); g.send("wait 2"); g.send("report")
        tick = g.s.get("tick")
        if check(g.s.get("scr") == "briefing" and g.s.get("level") == "2", "map 2 brings its own words after the choosing screen (%s, level %s)" % (g.s.get("scr"), g.s.get("level"))):
            g.send("key return"); g.send("wait 30"); g.send("report")
            check(g.s.get("scr") == "play" and g.s.get("tick") != tick, "and Enter starts it (%s)" % g.s.get("scr"))
    check(end(g) == 0, "the engine ends cleanly (%s)" % g.p.returncode)

    # the game's keys: y starts the map
    g = Game(exe, a.ww2, out, 5, words=True)
    g.send("wait 1"); g.send("report")
    if check(g.s.get("scr") == "briefing", "map 5 begins under its words"):
        g.send("key y"); g.send("wait 30"); g.send("report")
        check(g.s.get("scr") == "play" and g.s.get("tick") != "0", "the key y starts it (%s)" % g.s.get("scr"))
    check(end(g) == 0, "the engine ends cleanly (%s)" % g.p.returncode)

    # No, and the key n, leave the mission
    for level, how in ((3, "a click on No"), (4, "the key n")):
        g = Game(exe, a.ww2, out, level, words=True)
        g.send("wait 1"); g.send("report")
        no = at("no")
        if check(g.s.get("scr") == "briefing" and no[0] > 0, "map %d begins under its words" % level):
            g.p.stdin.write(("click %d %d L\nwait 5\n" % (no[0], no[1])) if level == 3 else "key n\nwait 5\n"); g.p.stdin.flush()
            try:
                g.p.wait(timeout=60); left = True
            except Exception:
                left = False
            check(left and g.p.returncode == 0, "%s leaves the mission (%s)" % (how, "the engine ended with %s" % g.p.returncode if left else "the engine is still running"))
            if not left:
                g.p.kill()
    g = None
    err = open(os.path.join(out, "stderr.txt")).read()
    check("ERROR" not in err and "runtime error" not in err, "nothing from the memory checker")
    print("ww2brief: %d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
