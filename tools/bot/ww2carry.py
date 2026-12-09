#!/usr/bin/env python3
"""ww2carry: what War Wind II takes from one campaign map to the next, through the screen.

    ww2carry.py [--asan] [--ww2 DIR] [--out DIR]

Map 1 is won (with the game's own win phrase, typed) and a click brings map 2, which first asks
who comes along. There the bot keeps three of the last map's units, chooses two of them, tries
to choose more than the map takes, and starts the map: its units must be two more than the map's
own, and the leader the one the map names. Map 2 and map 3 are won the same way; before map 4,
which names no leader, the leader who did not lead map 3 is picked and must be the one on the map,
and the unit that was kept but never taken must still be in its place while the two that went
along are among the units to keep again. The engine only gets mouse and key commands
(engine/bot.h); what happened is read from its report. Exits 1 if a step did not do what it
should. Settings go to OUT/home.
"""
import argparse, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ww2mission import Game

WIN = "!i am the bishop of battle"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2carry"))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    g = Game(os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh"), a.ww2, os.path.abspath(a.out), 1)
    bad = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            bad.append(what); g.shot("fail%d" % len(bad))
        return ok

    def ch():      # the leader, how many may lead, units to keep, the one shown, places used, chosen, the map's number
        return [int(x) for x in g.s.get("choose", "-1:0:0:-1:0:0:0").split(":")]

    def at(key):
        return [int(x) for x in g.s.get(key, "0:0").split(":")]

    def slots():   # type, chosen, x, y of each of the eight places
        return [[int(x) for x in e.split(":")] for e in g.s.get("slots", "").split(";") if e]

    def click(xy, button="L"):
        g.send("click %d %d %s" % (xy[0], xy[1], button)); g.send("wait 2"); g.send("report")

    def win_to(level):
        g.send("key return"); g.send("type " + WIN); g.send("key return")
        for _ in range(20):
            g.send("wait 10"); g.send("report")
            if g.s.get("scr") != "play":
                break
        if not check(g.s.get("scr") == "won", "map %d is won (%s)" % (level - 1, g.s.get("scr"))):
            return False
        for _ in range(12):
            g.send("click 300 200 L"); g.send("wait 10"); g.send("report")
            if g.s.get("level") == str(level):
                break
        return check(g.s.get("level") == str(level) and g.s.get("scr") == "carry", "a click brings map %d, which asks who comes along (%s, level %s)" % (level, g.s.get("scr"), g.s.get("level")))

    def go(level):
        click(at("go"))
        g.send("wait 5"); g.send("report")
        if g.s.get("scr") == "briefing":                     # the map's words: Yes
            g.begin()
        return check(g.s.get("scr") == "play" and g.s.get("level") == str(level), "Go starts map %d (%s)" % (level, g.s.get("scr")))

    g.send("wait 10"); g.send("report")
    check(g.s.get("scr") == "play" and g.s.get("level") == "1", "map 1 begins without the question (%s)" % g.s.get("scr"))
    lead1 = g.s.get("leadis", "").split(":")[0]

    # ---- map 2: keep three, choose two
    if win_to(2):
        c = ch(); n0 = c[2]
        check(c[0] == int(lead1) and c[1] == 1 and n0 >= 3 and c[4] == 0 and c[6] == 4, "map 2 names its leader (type %d), takes 4 units, and map 1 left %d to keep" % (c[0], n0))
        mine0 = int(g.s.get("mine", "0"))
        first = c[3]
        click(at("next"))
        check(ch()[3] >= 12 and ch()[2] == n0, "the arrow shows the next of them (type %d after %d) and takes none away" % (ch()[3], first))
        kept = []
        for _ in range(3):
            kept.append(ch()[3]); click(at("keep"))
        c = ch(); sl = slots()
        check(c[4] == 3 and c[2] == n0 - 3 and [s[0] for s in sl[:3]] == kept, "Keep three times: three places hold them (types %s), %d are left" % (kept, c[2]))
        g.shot("keep")
        click(sl[0][2:4]); click(sl[2][2:4])
        check(ch()[5] == 2 and [s[1] for s in slots()[:3]] == [1, 0, 1], "a click on the first and third chooses them (%d chosen)" % ch()[5])
        click(slots()[0][2:4]); click(slots()[0][2:4])
        check(ch()[5] == 2, "a second click takes the choice back, a third makes it again")
        click((300, 160))
        check(ch()[5] == 2 and ch()[4] == 3 and g.s.get("scr") == "carry", "a click on nothing changes nothing")
        g.shot("choose")
        if go(2):
            mine = int(g.s.get("mine", "0"))
            check(mine == mine0 + 2 and g.s.get("leadis", "").split(":")[0] == lead1, "with two more units than the map's own (%d, were %d) and the same leader" % (mine, mine0))
            g.shot("map2")

    # ---- map 3: the two that went are units to keep again; the one left is still in its place
    if not bad and win_to(3):
        c = ch(); sl = slots()
        check(c[4] == 1 and sl[1][0] == kept[1] and sl[0][0] == -1 and sl[2][0] == -1, "before map 3 the unit left behind is still in the second place, the two taken along have left theirs (%s)" % [s[0] for s in sl])
        check(c[2] >= 2, "and are among the %d units to keep" % c[2])
        limit = c[6]
        for _ in range(7):
            click(at("keep"))
        c = ch()
        check(c[4] == 8 and at("keep") == [0, 0], "seven more fill the eight places, and Keep is gone")
        for s in slots():
            click(s[2:4])
        check(ch()[5] == limit and limit < 8, "of eight clicked only the %d the map takes are chosen" % limit)
        cur = ch()[3]; was = slots()[7][0]
        if ch()[2] > 0:
            click(slots()[7][2:4], "R")
            check(slots()[7][0] == cur and ch()[3] == was and ch()[4] == 8, "a right click on the last place swaps it with the unit shown (type %d for %d)" % (cur, was))
        go(3)
    led = g.s.get("leadis", "").split(":")[0]                 # map 3 names the side's other leader

    # ---- map 4: no leader on the map, so one is picked
    if not bad and win_to(4):
        c = ch(); leads = [[int(x) for x in e.split(":")] for e in g.s.get("leads", "").split(";") if e]
        check(c[1] == 2 and len(leads) == 2 and str(c[0]) == led, "map 4 lets either leader of the side lead; the one who led map 3 is marked (type %d of %s)" % (c[0], [l[0] for l in leads]))
        other = [l for l in leads if l[0] != c[0]]
        if check(len(other) == 1, "there is another to pick"):
            click(other[0][1:3])
            check(ch()[0] == other[0][0], "a click picks it (type %d)" % ch()[0])
            g.shot("leader")
            if go(4):
                check(g.s.get("leadis", "").split(":")[0] == str(other[0][0]), "and it is the leader on map 4 (type %s)" % g.s.get("leadis", "").split(":")[0])
                g.send("wait 100"); g.send("report")
                check(g.s.get("scr") == "play" and g.three("lead")[0] >= 0, "the map goes on with it")
    g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)
    err = open(os.path.join(a.out, "stderr.txt")).read()
    check("ERROR" not in err and "runtime error" not in err, "nothing from the memory checker")
    print("ww2carry: %d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
