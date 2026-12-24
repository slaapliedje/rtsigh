#!/usr/bin/env python3
"""ww2gameai: War Wind II's computer players as the game runs them, through the screen.

    ww2gameai.py [--asan] [--ww2 DIR] [--out DIR]

Bonca Pass, played on its own: player 1 is the person's (kind 0, no outings, left alone) and
player 2 the computer's, with a build plan by the map's production and outings. After two
minutes of play it has done steps of its plan and has more buildings than at the start. Then
the game menu's options, our page, "Fix Computer": on, Accept, and the setting is in the
settings file; the running players keep the slips (it counts from the next start); back off.
Mission 9 then starts with the campaign's set-up: the creatures' routine, players 2 and 3 with
plans and outings. (The rules' other cases are in the sweep: SWEEP_GAMEAI=1 build/sweep2.)
Exits 1 if a step did not do what it should. Settings go to OUT/home.
"""
import argparse, os, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries, parse


class Game:
    def __init__(self, exe, ww2, out, mapname):
        out = os.path.abspath(out); ww2 = os.path.abspath(ww2); exe = os.path.abspath(exe)
        env = dict(os.environ, RTSIGH_HOME=os.path.join(out, "home"), SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        os.makedirs(env["RTSIGH_HOME"], exist_ok=True)
        self.out = out; self.home = env["RTSIGH_HOME"]
        self.p = subprocess.Popen([exe, "--bot", ww2, mapname], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=open(os.path.join(out, "stderr-%s.txt" % mapname.replace("/", "_").replace(":", "_")), "w"), text=True, env=env, cwd=out)
        self.s = {}

    def send(self, cmd):
        self.p.stdin.write(cmd + "\n"); self.p.stdin.flush()
        while True:
            line = self.p.stdout.readline()
            if not line:
                raise SystemExit("the engine stopped after: " + cmd)
            if line.startswith("@S"):
                self.s = parse(line); return self.s

    def players(self):   # player, kind, outings, on, steps, outings sent, fix, buildings
        return {e[0]: e for e in entries(self.s.get("ai2", ""))}

    def buildings(self, owner):
        e = self.players().get(owner)
        return e[7] if e and len(e) > 7 else -1

    def shot(self, name):
        self.send("shot " + os.path.join(self.out, name + ".png"))

    def quit(self):
        try:
            self.p.stdin.write("quit\n"); self.p.stdin.flush(); self.p.wait(timeout=60)
        except Exception:
            self.p.kill()
        return self.p.returncode


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "bot-ww2-gameai"))
    a = ap.parse_args()
    a.out = os.path.abspath(a.out)
    cfg0 = os.path.join(a.out, "home", "options.cfg")
    if os.path.exists(cfg0):                     # the test's own settings from a run before: start from the defaults
        os.remove(cfg0)
    exe = os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh")
    os.makedirs(a.out, exist_ok=True)
    bad = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            bad.append(what)
        return ok

    g = Game(exe, a.ww2, a.out, "NETWORK/BONCAPAS.LVL")
    g.send("wait 2"); g.send("report")
    pl = g.players()
    check(1 in pl and pl[1][1] == 0 and pl[1][2] == 0 and pl[1][3] == 0, "player 1, the person's: kind 0, no outings, not run (%s)" % (pl.get(1),))
    check(2 in pl and 4 <= pl[2][1] <= 7 and pl[2][2] == 1 and pl[2][3] == 1, "player 2, the computer's: a plan by its production, with outings (%s)" % (pl.get(2),))
    check(pl.get(2, [0] * 8)[6] == 0, "the game's slips are kept by default")
    b0 = g.buildings(2)
    g.shot("start")
    for _ in range(24):                          # two minutes of play
        g.send("wait 150")
    g.send("report")
    pl = g.players(); b1 = g.buildings(2)
    check(pl.get(2, [0] * 7)[4] > 0, "player 2 has done steps of its plan (%s)" % pl.get(2, [0] * 7)[4])
    check(b1 > b0, "player 2 has more buildings: %d, at the start %d" % (b1, b0))
    check(pl.get(1, [0] * 7)[4] == 0, "player 1 has done none")
    g.shot("two-minutes")
    # the option: game menu, options, our page, Fix Computer on, Accept
    r = g.send("key esc")
    check(r.get("scr") == "gamemenu" and r.get("art") == "two", "Escape opens the game menu in War Wind II's own box (%s, %s)" % (r.get("scr"), r.get("art")))
    g.shot("game-menu")
    r = g.send("click 304 290")
    check(r.get("ask") == "1054" and r.get("art") == "two", "Quit Game asks first, in War Wind II's box (%s, %s)" % (r.get("ask"), r.get("art")))
    r = g.send("click 360 255")
    check(r.get("scr") == "gamemenu" and r.get("ask") == "0", "No goes back to the menu (%s, %s)" % (r.get("scr"), r.get("ask")))
    r = g.send("click 304 170")
    check(r.get("scr") == "options" and r.get("art") == "two", "the sound line opens the sound panel in War Wind II's pictures (%s, %s)" % (r.get("scr"), r.get("art")))
    g.shot("sound-panel")
    g.send("key esc"); g.send("key esc"); r = g.send("click 304 190")
    check(r.get("art") == "two", "the options panel is in War Wind II's pictures (%s)" % r.get("art"))
    g.shot("options-panel")
    if check(r.get("scr") == "options", "the game menu's options line opens the options (%s)" % r.get("scr")):
        for _ in range(3):                       # the word between Accept and Back: Display, Graphics, Play
            r = g.send("click 305 357")
        check(r.get("more") == "3" and r.get("aifix") == "0", "our Play page, Fix Computer off (%s, %s)" % (r.get("more"), r.get("aifix")))
        r = g.send("click 409 99")               # its first row
        check(r.get("aifix") == "1", "a click on its ON turns it on (%s)" % r.get("aifix"))
        g.shot("fix-on")
        r = g.send("click 216 362")
        cfg = os.path.join(g.home, "options.cfg")
        txt = open(cfg).read() if os.path.exists(cfg) else ""
        check("Fix Computer Players=1" in txt, "Accept writes it to the settings (%s)" % ("found" if txt else "no file"))
        r = g.send("report")
        check(r.get("scr") == "play", "Accept goes back to play (%s)" % r.get("scr"))
        check(g.players().get(2, [0] * 7)[6] == 0, "the running players keep the slips until the next start")
        g.send("key esc"); r = g.send("click 304 190")
        for _ in range(3):                       # to the Play page again
            if r.get("more") != "3":
                r = g.send("click 305 357")
        r = g.send("click 375 99"); r = g.send("click 216 362")
        txt = open(cfg).read() if os.path.exists(cfg) else ""
        check("Fix Computer Players=0" in txt, "and off again")
    g.quit()

    g = Game(exe, a.ww2, a.out, "SCENARIO/LEVELS/LEVELS.DAT:8")
    g.send("wait 2")
    for _ in range(3):                           # the mission's words and the question: Yes
        g.send("key return"); g.send("wait 2")
    g.send("report")
    pl = g.players()
    check(0 in pl and pl[0][1] == 1, "mission 9: the creatures have their routine (%s)" % (pl.get(0),))
    check(all(p in pl and 4 <= pl[p][1] <= 7 and pl[p][2] == 1 for p in (2, 3)), "mission 9: players 2 and 3 with plans and outings (%s, %s)" % (pl.get(2), pl.get(3)))
    for _ in range(4):
        g.send("wait 150")
    g.send("report")
    check(any(g.players().get(p, [0] * 7)[4] > 0 for p in (2, 3)), "mission 9: they do steps of their plans")
    g.shot("mission9")
    g.quit()

    print("%d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
