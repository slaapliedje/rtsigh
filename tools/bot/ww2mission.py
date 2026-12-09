#!/usr/bin/env python3
"""ww2mission: plays War Wind II's first mission to its end through the screen, as a player would.

    ww2mission.py [--asan] [--ww2 DIR] [--out DIR]

The first S.U.N. mission is won when everybody held on the map has been rescued: the leader is
walked up to each of them in turn (select, M, a click on the ground beside them), until the
engine says the mission is won; a click then brings the second mission, which must begin
neither won nor lost. The engine only gets mouse and key commands (engine/bot.h); what happened
is read from its report. Exits 1 if a step did not do what it should. Settings go to OUT/home.
"""
import argparse, os, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import parse, entries

SQ = 32      # a square on screen: the engine reports squares for what is off screen, pixels for what is on it


class Game:
    def __init__(self, exe, ww2, out, level, words=False):   # words: leave the mission's words up (ww2brief.py is the test of them)
        env = dict(os.environ, RTSIGH_HOME=os.path.join(out, "home"), SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        os.makedirs(env["RTSIGH_HOME"], exist_ok=True)
        self.out = out
        self.p = subprocess.Popen([exe, "--bot", "--fog", "off", ww2, "SCENARIO/LEVELS/LEVELS.DAT:%d" % (level - 1)], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, stderr=open(os.path.join(out, "stderr.txt"), "w"), text=True, env=env, cwd=out)
        self.s = {}
        if not words:
            self.begin()

    def begin(self):          # the mission's words and "Start Game?": Yes
        self.send("report")
        if self.s.get("scr") == "briefing":
            self.send("key y"); self.send("wait 2"); self.send("report")
        return self.s

    def send(self, cmd):
        self.p.stdin.write(cmd + "\n"); self.p.stdin.flush()
        while True:
            line = self.p.stdout.readline()
            if not line:
                raise SystemExit("the engine stopped after: " + cmd)
            if line.startswith("@S"):
                self.s = parse(line); return self.s

    def three(self, key):
        return [int(x) for x in self.s.get(key, "-1:-1:-1").split(":")]

    def shot(self, name):
        self.send("shot " + os.path.join(self.out, name + ".png"))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2mission"))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    g = Game(os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh"), a.ww2, os.path.abspath(a.out), 1)
    bad = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            bad.append(what); g.shot("fail%d" % len(bad))
        return ok

    g.send("wait 12"); g.send("report")
    check(g.s.get("scr") == "play" and g.s.get("level") == "1" and g.s.get("winnable") == "1", "mission 1 is on, with a goal the engine can check (%s, level %s)" % (g.s.get("scr"), g.s.get("level")))
    lead, held = g.three("lead"), g.three("held")
    if not check(lead[0] >= 0 and held[0] > 0, "there is a leader (%s) and somebody to rescue (%s)" % (lead, held)):
        return 1
    g.shot("start")
    first, walks = held[0], 0
    while g.s.get("scr") == "play" and held[0] > 0 and walks < 40:
        g.send("look %d %d" % (lead[1], lead[2])); g.send("report")
        me = [u for u in entries(g.s.get("own", "")) if u[0] == lead[0]]
        if not check(bool(me), "the leader is in view at its square (%s)" % lead):
            break
        g.send("click %d %d L" % (me[0][2], me[0][3])); g.send("key m"); g.send("report")
        if not check(g.s.get("pending") == "0", "M asks where to move"):
            break
        dx, dy = held[1] - lead[1], held[2] - lead[2]            # as far towards them as is in view; the square beside, when they are
        far = max(abs(dx), abs(dy))
        if far > 6:
            dx, dy = round(dx * 6 / far), round(dy * 6 / far)
        else:
            dx, dy = dx - (dx > 0) + (dx < 0), dy - (dy > 0) + (dy < 0)
        g.send("click %d %d L" % (me[0][2] + dx * SQ, me[0][3] + dy * SQ))
        was = held[0]
        for _ in range(40):                                  # until it stands still again or somebody came over
            before = lead
            g.send("wait 30"); g.send("report")
            lead, held = g.three("lead"), g.three("held")
            if lead[1:] == before[1:] or held[0] != was or g.s.get("scr") != "play":
                break
        walks += 1
        if lead[0] < 0:
            break
    check(held[0] == 0, "all %d were rescued in %d walks" % (first, walks))
    for _ in range(30):                                      # the end comes a few seconds after the last of them
        g.send("wait 20"); g.send("report")
        if g.s.get("scr") != "play":
            break
    check(g.s.get("scr") == "won", "and the mission is won (%s)" % g.s.get("scr"))
    g.shot("won")
    for _ in range(12):                                      # a click: the next mission
        g.send("click 300 200 L"); g.send("wait 20"); g.send("report")
        if g.s.get("level") == "2":
            break
    if check(g.s.get("level") == "2" and g.s.get("scr") == "carry", "a click brings mission 2, which first asks who comes along (%s, level %s)" % (g.s.get("scr"), g.s.get("level"))):
        g.send("key return"); g.send("wait 5"); g.send("report")   # nobody: ww2carry.py is the test of that screen
    if check(g.s.get("level") == "2" and g.s.get("scr") == "briefing", "Enter there brings its words (%s, level %s)" % (g.s.get("scr"), g.s.get("level"))):
        g.begin()
    check(g.s.get("level") == "2" and g.s.get("scr") == "play", "and Yes starts it (%s, level %s)" % (g.s.get("scr"), g.s.get("level")))
    g.send("wait 200"); g.send("report")
    check(g.s.get("scr") == "play" and g.three("lead")[0] >= 0, "which goes on with its leader")
    g.shot("next")
    g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)
    err = open(os.path.join(a.out, "stderr.txt")).read()
    check("ERROR" not in err and "runtime error" not in err, "nothing from the memory checker")
    print("%d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
