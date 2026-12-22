#!/usr/bin/env python3
"""The map editor, step 3, on both games: the Objects tool puts a unit down on a network map and
Backspace takes it away again; the owner changes; the players' page changes player 2's resources;
the map is saved among one's own (War Wind: with its scenario file beside it) and that saved map
then starts a game in the engine, with the unit on it.

    python3 -I tools/bot/editor.py [--asan] [--ww1 DIR] [--ww2 DIR] [--out DIR]
"""
import argparse
import glob
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ww2mission import Game

fails = 0


def check(ok, what):
    global fails
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        fails += 1


class EdGame(Game):
    def __init__(self, exe, data, out, home, mapfile=None):
        env = dict(os.environ, RTSIGH_HOME=home, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        self.out = out
        self.p = subprocess.Popen([exe, "--bot", "--fog", "off", data] + ([mapfile] if mapfile else []), stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=open(os.path.join(out, "stderr.txt"), "a"), text=True, env=env, cwd=out)
        self.s = {}
        self.pick = 1


def quit(g):
    try:
        g.p.stdin.write("quit\n"); g.p.stdin.flush()
    except OSError:
        pass
    try:
        g.p.wait(20)
    except subprocess.TimeoutExpired:
        g.p.kill()


def num(g, k):
    try:
        return int(g.s.get(k, "-1"))
    except ValueError:
        return -1


def one(exe, name, data, two, out):
    print("== %s" % name)
    home = os.path.join(out, "home")
    os.makedirs(home, exist_ok=True)
    for f in glob.glob(os.path.join(home, "**", "*"), recursive=True):
        if os.path.isfile(f) and f.upper().endswith((".LVL", ".WSC")):
            os.remove(f)
    g = EdGame(exe, data, out, home)
    g.send("wait 5"); g.send("report")
    check(g.s.get("scr") == "menu:main", "%s: the main menu (%s)" % (name, g.s.get("scr")))
    scen0 = num(g, "scen")
    if two:
        g.send("click 536 233 L")
    else:
        g.send("key e")
    g.send("wait 3"); g.send("report")
    check(g.s.get("scr") == "editor:list", "%s: the editor's list (%s)" % (name, g.s.get("scr")))
    g.send("key return"); g.send("wait 3"); g.send("report")
    check(g.s.get("scr") == "editor:map", "%s: a map opens (%s, %s)" % (name, g.s.get("scr"), g.s.get("map")))
    n0 = num(g, "objects")
    g.send("key tab"); g.send("key tab"); g.send("wait 2"); g.send("report")
    check(g.s.get("tool") == "2" and num(g, "kinds") > 20, "%s: the Objects tool, %s kinds of object found on the game's maps" % (name, g.s.get("kinds")))
    placed = None
    for y in range(60, 440, 48):
        for x in range(40, 500, 56):
            g.send("click %d %d L" % (x, y)); g.send("wait 1"); g.send("report")
            if num(g, "objects") == n0 + 1:
                placed = (x, y)
                break
        if placed:
            break
    check(placed is not None and g.s.get("changed") == "1", "%s: a click puts one down (%d objects, then %s, at %s)" % (name, n0, g.s.get("objects"), placed))
    if not placed:
        quit(g); return
    g.send("move %d %d" % placed); g.send("wait 2"); g.shot(name + "-objects")
    g.send("key backspace"); g.send("wait 1"); g.send("report")
    check(num(g, "objects") == n0, "%s: Backspace takes it away (%s)" % (name, g.s.get("objects")))
    o0 = g.s.get("owner")
    g.send("key o"); g.send("wait 1"); g.send("report")
    check(g.s.get("owner") != o0, "%s: O gives the next owner (%s, then %s)" % (name, o0, g.s.get("owner")))
    g.send("click %d %d L" % placed); g.send("wait 1"); g.send("report")
    check(num(g, "objects") == n0 + 1, "%s: put down again for the owner (%s)" % (name, g.s.get("objects")))
    g.send("key p"); g.send("wait 2"); g.send("report")
    check(g.s.get("scr") == "editor:players", "%s: P opens the players' page (%s)" % (name, g.s.get("scr")))
    col = 3 if two else 5                                  # Resources
    g.send("click %d %d L" % (96 + col * 72 + 10, 84 + 22 + 6)); g.send("wait 2"); g.shot(name + "-players")
    g.send("key esc"); g.send("wait 1"); g.send("report")
    check(g.s.get("scr") == "editor:map", "%s: Escape goes back to the map (%s)" % (name, g.s.get("scr")))
    g.send("key s"); g.send("wait 2"); g.send("report")
    save = g.s.get("save", "")
    check(g.s.get("changed") == "0" and os.path.isfile(save), "%s: S saves it among one's own (%s)" % (name, save))
    g.send("key t"); g.send("wait 5"); g.send("report")
    check(g.s.get("scr") == "play" and g.s.get("map") == save, "%s: T plays it (%s, %s)" % (name, g.s.get("scr"), g.s.get("map")))
    g.send("key esc"); g.send("wait 2")                                  # the game menu: its main menu line, then Yes
    if two:
        g.send("click 300 250 L"); g.send("wait 2"); g.send("click 280 256 L")
    else:
        g.send("click 304 271 L"); g.send("wait 2"); g.send("click 280 254 L")   # one line lower since the display options got a line of their own
    g.send("wait 5"); g.send("report")
    check(g.s.get("scr") == "editor:map" and g.s.get("save") == save, "%s: leaving that game comes back to the editor on the map (%s)" % (name, g.s.get("scr")))
    g.send("key esc"); g.send("wait 2"); g.send("key esc"); g.send("wait 3"); g.send("report")
    check(g.s.get("scr") == "menu:main" and num(g, "scen") == scen0 + 1, "%s: back in the menus, the custom games list has it too (%s, %s games, %d before)" % (name, g.s.get("scr"), g.s.get("scen"), scen0))
    if two:                                                              # chosen there (the last on the list), set up and started
        g.send("click 254 263 L"); g.send("wait 3")
        for _ in range(num(g, "scen")):
            g.send("key down")
        g.send("key return"); g.send("wait 3"); g.send("report")
        check(g.s.get("scr") == "menu:setup", "%s: chosen from the list it opens the set-up screen (%s)" % (name, g.s.get("scr")))
        g.send("key return"); g.send("wait 5"); g.send("report")
        check(g.s.get("scr") == "play" and g.s.get("map") == save, "%s: and starts (%s, %s)" % (name, g.s.get("scr"), g.s.get("map")))
    quit(g)
    if not os.path.isfile(save):
        return
    if two:
        b = open(save, "rb").read()
        res2 = int.from_bytes(b[0x1a2 + 4:0x1a2 + 8], "little")
        check(res2 > 0 and res2 % 500 == 0, "%s: player 2's resources in the map's header are %d" % (name, res2))
    else:
        wsc = save[:-4] + ".WSC"
        ok = os.path.isfile(wsc)
        txt = open(wsc, "rb").read().decode("latin1") if ok else ""
        check(ok and txt.count("\r\n") > 60 and "MapPath=DATA\\NETWORK\\" in txt, "%s: its scenario file is beside it (%s)" % (name, os.path.basename(wsc)))
        sect = txt.split("[Resources]")[1] if "[Resources]" in txt else ""
        r2 = [l for l in sect.split("\r\n") if l.startswith("Player2=")]
        check(r2 and int(r2[0][8:]) % 500 == 0 and int(r2[0][8:]) > 0, "%s: player 2's resources there: %s" % (name, r2))
    # the saved map in a game: one thing more than the game's own map had
    g = EdGame(exe, data, out, home, save)
    g.send("wait 5"); g.send("report")
    check(g.s.get("scr") == "play", "%s: the saved map starts a game (%s)" % (name, g.s.get("scr")))
    g.shot(name + "-game")
    quit(g)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww1", default=os.path.join(ROOT, "data-gog", "War Wind"))
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "bot-editor"))
    a = ap.parse_args()
    a.out = os.path.abspath(a.out)
    a.ww1, a.ww2 = os.path.abspath(a.ww1), os.path.abspath(a.ww2)   # the engine runs in the output folder
    os.makedirs(a.out, exist_ok=True)
    exe = os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh")
    one(exe, "ww1", a.ww1, False, a.out)
    one(exe, "ww2", a.ww2, True, a.out)
    print("editor: %d failed" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
