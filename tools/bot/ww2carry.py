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

    def ch():      # the leader, how many may lead, units in the pool, the one shown, slots used, in places, places the map takes
        return [int(x) for x in g.s.get("choose", "-1:0:0:-1:0:0:0").split(":")]

    def h2():      # stage, question open, page, its first line, naming
        return [int(x) for x in g.s.get("h2", "0:0:0:0:0").split(":")]

    def part(i):   # where the screen's part i is (the game's numbers: 0 Go, 1-8 Hall, 18-21 leaders, 22-29 places, 30 portrait, 31 name)
        for e in g.s.get("parts", "").split(";"):
            v = [int(x) for x in e.split(":")]
            if v[0] == i:
                return v[1:3]
        return [0, 0]

    def slots():   # type and place + 1 of each Hall slot
        return [[int(x) for x in e.split(":")] for e in g.s.get("slots", "").split(";") if e]

    def click(xy, button="L"):
        g.send("click %d %d %s" % (xy[0], xy[1], button)); g.send("wait 2"); g.send("report")

    def drag(a_, b_):
        g.send("drag %d %d %d %d" % (a_[0], a_[1], b_[0], b_[1])); g.send("wait 2"); g.send("report")

    YES, NO, YES3, NO3 = (240, 260), (322, 260), (260, 280), (342, 280)   # Yes and No of the small and the large questions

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
        return check(g.s.get("level") == str(level) and g.s.get("scr") == "carry" and h2()[0] == 1,
                     "a click brings map %d's Hall of Heroes, in its first stage (%s, level %s)" % (level, g.s.get("scr"), g.s.get("level")))

    def stage2():
        click(part(0))
        check(h2()[1] == 1, "the check mark asks whether units were chosen")
        click(YES)
        return check(h2()[0] == 2 and h2()[1] == 0, "Yes opens the second stage, the next map's places")

    def go(level):
        click(part(0)); click(YES)
        g.send("wait 5"); g.send("report")
        if g.s.get("scr") == "briefing":                     # the map's words: Yes
            g.begin()
        return check(g.s.get("scr") == "play" and g.s.get("level") == str(level), "the check mark and Yes start map %d (%s)" % (level, g.s.get("scr")))

    g.send("wait 10"); g.send("report")
    check(g.s.get("scr") == "play" and g.s.get("level") == "1", "map 1 begins without the screen (%s)" % g.s.get("scr"))
    lead1 = g.s.get("leadis", "").split(":")[0]

    # ---- map 2: three into the Hall, two of them into the places
    if win_to(2):
        c = ch(); n0 = c[2]
        check(c[0] == int(lead1) and c[1] == 1 and n0 >= 3 and c[4] == 0 and c[6] == 4, "map 2 names its leader (type %d), takes 4 units, and map 1 left %d to keep" % (c[0], n0))
        g.shot("hall")
        mine0 = int(g.s.get("mine", "0"))
        first = c[3]
        click(part(11))
        check(ch()[3] >= 12 and ch()[2] == n0, "the next arrow shows the next of them (type %d after %d) and takes none away" % (ch()[3], first))
        click(part(31)); g.send("type Rex"); g.send("key return"); g.send("wait 2"); g.send("report")
        check(g.s.get("name") == "Rex" and h2()[4] == 0, "a click on the name field, typing and Enter name the unit shown (%s)" % g.s.get("name"))
        kept = []
        for k in range(3):
            kept.append(ch()[3]); drag(part(30), part(1 + k))
        c = ch(); sl = slots()
        check(c[4] == 3 and c[2] == n0 - 3 and [x[0] for x in sl[:3]] == kept, "three dragged from the portrait into the first three Hall slots (types %s), %d left" % (kept, c[2]))
        drag(part(30), part(1))
        check(h2()[1] == 3, "one dragged onto a filled slot asks whether to replace it")
        click(NO3)
        check(h2()[1] == 0 and slots()[0][0] == kept[0] and ch()[2] == n0 - 3, "No leaves it")
        drag(part(1), part(22))
        check(slots()[0][1] == 0, "in the first stage the places take nobody")
        if stage2():
            drag(part(1), part(22)); drag(part(3), part(23))
            check([x[1] for x in slots()[:3]] == [1, 0, 2] and ch()[5] == 2, "the first and third dragged into places 1 and 2 (%s)" % [x[1] for x in slots()[:3]])
            drag(part(22), part(1))
            check([x[1] for x in slots()[:3]] == [0, 0, 2], "one dragged back to its slot leaves its place")
            drag(part(1), part(22))
            drag(part(2), part(22 + 4))
            check(ch()[5] == 2, "a place the map does not have (5 of 4) takes nobody (%d in places)" % ch()[5])
            g.shot("places")
            if go(2):
                mine = int(g.s.get("mine", "0"))
                check(mine == mine0 + 2 and g.s.get("leadis", "").split(":")[0] == lead1, "with two more units than the map's own (%d, were %d) and the same leader" % (mine, mine0))
                g.shot("map2")

    # ---- map 3: the two that went are units to keep again; the one left is still in its slot
    if not bad and win_to(3):
        c = ch(); sl = slots()
        check(c[4] == 1 and sl[1][0] == kept[1] and sl[0][0] == -1 and sl[2][0] == -1, "before map 3 the unit left behind is still in the second slot, the two taken along have left theirs (%s)" % [x[0] for x in sl])
        check(c[2] >= 2, "and are among the %d units in the pool" % c[2])
        limit = c[6]
        for k in range(8):
            if slots()[k][0] < 0 and ch()[2] > 0:
                drag(part(30), part(1 + k))
        c = ch()
        check(c[4] == 8, "seven more fill the eight slots")
        if ch()[2] > 0:
            cur = ch()[3]; n = ch()[2]
            drag(part(30), part(8)); click(YES3)
            check(slots()[7][0] == cur and ch()[2] == n - 1, "Yes to replacing puts the unit shown in the last slot (type %d)" % cur)
        if stage2():
            for k in range(8):
                drag(part(1 + k), part(22 + k))
            check(ch()[5] == limit and limit < 8, "of eight dragged down only the %d places the map has are filled" % limit)
        go(3)
    led = g.s.get("leadis", "").split(":")[0]                 # map 3 names the side's other leader

    # ---- map 4: no leader on the map, so one is picked
    if not bad and win_to(4):
        c = ch(); leads = [int(x) for x in g.s.get("leads", "").split(";") if x]
        check(c[1] == 2 and len(leads) == 2 and str(c[0]) == led, "map 4 lets either leader of the side lead; the one who led map 3 is marked (type %d of %s)" % (c[0], leads))
        other = [k for k, t in enumerate(leads) if t != c[0]]
        if check(len(other) == 1, "there is another to pick"):
            click(part(18 + other[0]))
            check(ch()[0] == leads[other[0]], "a click picks it (type %d)" % ch()[0])
            g.send("down L"); g.send("move %d %d" % tuple(part(18 + other[0]))); g.send("wait 2"); g.shot("leader"); g.send("up L"); g.send("wait 2")
            stage2()
            if go(4):
                check(g.s.get("leadis", "").split(":")[0] == str(leads[other[0]]), "and it is the leader on map 4 (type %s)" % g.s.get("leadis", "").split(":")[0])
                g.send("wait 100"); g.send("report")
                check(g.s.get("scr") == "play" and g.three("lead")[0] >= 0, "the map goes on with it")
    g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)
    err = open(os.path.join(a.out, "stderr.txt")).read()
    check("ERROR" not in err and "runtime error" not in err, "nothing from the memory checker")
    print("ww2carry: %d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
