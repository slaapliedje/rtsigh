#!/usr/bin/env python3
"""ww2campaigns: War Wind II's four campaigns from their first map to their last, through the screen.

    ww2campaigns.py [--asan] [--ww2 DIR] [--out DIR] [--pick 1|2] [--only N]

Each campaign starts on its first map. On every map the bot checks that it begins neither won
nor lost with a goal the engine can test, saves (F5) and loads (F8) it, then wins it with the
game's own phrase typed on the message line and clicks on: a question is answered with choice
PICK, the units to take along are left as they are (Go), the map's words are answered Yes. Every
map that follows must be one of the campaign's own and not one already played; the campaign is
over when the engine ends after a win. Last, the first S.U.N. map is lost (its leader killed by a
blow from nobody, the bots' "set harm") and a click must bring the same map back, neither won nor
lost. The engine only gets mouse and key commands (engine/bot.h); what happened is read from its
report. Exits 1 if a step did not do what it should. Settings go to OUT/home.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2mission import Game

WIN = "!i am the bishop of battle"
NAMES = ["S.U.N.", "Overlord", "Marines", "Descendants"]
bad = []


def check(g, ok, what):
    print(("ok   " if ok else "FAIL ") + what, flush=True)
    if not ok:
        bad.append(what)
        try:
            g.shot("fail%d" % len(bad))
        except SystemExit:
            pass
    return ok


def at(g, key):
    return [int(x) for x in g.s.get(key, "0:0").split(":")[:2]]


def on_map(g):
    """Answer what stands between a click and play: a question, who comes along, the map's words."""
    for _ in range(30):
        g.send("report")
        scr = g.s.get("scr")
        if scr == "play":
            return True
        if scr == "ask":
            opt = [[int(v) for v in e.split(":")] for e in g.s.get("opt", "0:0;0:0").split(";")]
            g.send("click %d %d L" % tuple(opt[g.pick - 1]))
        elif scr == "carry":                    # the Hall of Heroes: Enter goes straight on (ww2carry.py tests the screen)
            g.send("key return")
        elif scr == "briefing":
            g.send("key y")
        else:
            g.send("click 300 200 L")
        g.send("wait 10")
    return False


def campaign(exe, ww2, out, c, pick):
    first = c * 12 + 1
    d = os.path.join(out, "c%d-pick%d" % (c + 1, pick))
    os.makedirs(d, exist_ok=True)
    g = Game(exe, ww2, d, first)
    g.pick = pick
    seen, asked = [], False
    try:
        on_map(g)
        while True:
            level = int(g.s.get("level", "0"))
            if not check(g, g.s.get("scr") == "play" and c * 12 < level <= c * 12 + 12 and level not in seen,
                         "%s: map %d is on, one of the campaign's and new (%s)" % (NAMES[c], level, g.s.get("scr"))):
                break
            seen.append(level)
            check(g, g.s.get("winnable") == "1" and int(g.three("lead")[0]) >= 0, "  with a goal the engine can test and a leader (winnable %s, leader %s)" % (g.s.get("winnable"), g.three("lead")))
            g.send("wait 20"); g.send("key f5"); g.send("wait 5"); g.send("key f8"); g.send("wait 5"); g.send("report")
            check(g, g.s.get("scr") == "play" and g.s.get("level") == str(level), "  saved and loaded again (%s, map %s)" % (g.s.get("scr"), g.s.get("level")))
            g.send("key return"); g.send("type " + WIN); g.send("key return")
            for _ in range(30):
                g.send("wait 10"); g.send("report")
                if g.s.get("scr") != "play":
                    break
            if not check(g, g.s.get("scr") == "won", "  the phrase wins it (%s)" % g.s.get("scr")):
                break
            if len(seen) == 1:
                g.shot("won-first")
            g.send("click 300 200 L"); g.send("wait 5"); g.send("report")
            asked |= g.s.get("scr") == "ask"
            if not on_map(g):
                check(g, False, "  a click brings the next map (stuck at %s)" % g.s.get("scr"))
                break
    except SystemExit as e:                                  # the engine ended: after a win, the campaign is over
        check(g, "the engine stopped" in str(e) and len(seen) >= 8 and g.s.get("scr") in ("won", "ask", "play", "carry", "briefing"),
              "%s ends after a win, %d maps played: %s" % (NAMES[c], len(seen), seen))
        return asked
    check(g, False, "%s did not end (%d maps: %s)" % (NAMES[c], len(seen), seen))
    try:
        g.send("quit")
    except SystemExit:
        pass
    return asked


def lose(exe, ww2, out):
    d = os.path.join(out, "lose")
    os.makedirs(d, exist_ok=True)
    g = Game(exe, ww2, d, 1)
    g.pick = 1
    on_map(g)
    lead = g.three("lead")
    g.send("look %d %d" % (lead[1], lead[2])); g.send("report")
    me = [u for u in entries(g.s.get("own", "")) if u[0] == lead[0]]
    if not check(g, bool(me), "the leader of map 1 is in view (%s)" % lead):
        return
    g.send("click %d %d L" % (me[0][2], me[0][3])); g.send("set harm 30000")
    for _ in range(30):
        g.send("wait 10"); g.send("report")
        if g.s.get("scr") != "play":
            break
    check(g, g.s.get("scr") == "lost", "with its leader killed map 1 is lost (%s)" % g.s.get("scr"))
    g.shot("lost")
    g.send("click 300 200 L"); g.send("wait 5")
    ok = on_map(g)
    check(g, ok and g.s.get("level") == "1" and int(g.three("lead")[0]) >= 0, "a click brings map 1 again, with its leader (%s, map %s)" % (g.s.get("scr"), g.s.get("level")))
    g.send("wait 30"); g.send("report")
    check(g, g.s.get("scr") == "play", "and it is neither won nor lost (%s)" % g.s.get("scr"))
    g.send("quit")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2campaigns"))
    ap.add_argument("--only", type=int, default=0, help="one campaign, 1-4")
    a = ap.parse_args()
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    exe = os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh")
    for c in ([a.only - 1] if a.only else range(4)):
        if campaign(exe, a.ww2, out, c, 1):                 # it asked somewhere: the other answer too
            campaign(exe, a.ww2, out, c, 2)
    if not a.only:
        lose(exe, a.ww2, out)
    for root, _, files in os.walk(out):
        for f in files:
            if f.startswith("stderr") and "AddressSanitizer" in open(os.path.join(root, f), errors="replace").read():
                bad.append("memory checker: " + os.path.join(root, f))
                print("FAIL memory checker in " + os.path.join(root, f))
    print("ww2campaigns: %d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
