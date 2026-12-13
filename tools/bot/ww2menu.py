#!/usr/bin/env python3
"""ww2menu: War Wind II from its own main menu to the end of a map and back, through the screen.

    ww2menu.py [--asan] [--ww2 DIR] [--out DIR]

The engine starts with no map named, so it opens War Wind II's main menu: eleven buttons where
WARWIND2.EXE's table has them, and a hint in the box at the bottom while the mouse is on one. A
editor button opens the map editor and Escape comes back; the credits roll and a click leaves them. S.U.N.'s emblem opens its campaign screen (the
briefing scrolls, its options and sound panels open and close, its credits roll, the main
menu button goes back); its start button starts the first map; won with the game's
phrase, the end screen shows its picture and counts (not the map), and a click goes on to the
second map. The game menu's "main menu", Yes, comes back to the main menu. Overlord then starts
map 13; the tutorial button map 49; Descendants map 37, lost by its leader's death, shows the
end screen in the other picture. The load button brings back a quick save made on the first
map. Last, the quit button ends the engine. Exits 1 if a step did
not do what it should. Settings go to OUT/home.
"""
import argparse, os, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import entries
from ww2mission import Game
from ww2campaigns import WIN, check, bad, on_map
from PIL import Image

BUTTONS = {0: (211, 239, 298, 288), 1: (42, 33, 146, 138), 2: (489, 333, 593, 437), 3: (42, 333, 146, 437),
           4: (489, 33, 593, 138), 5: (277, 69, 343, 109), 6: (57, 214, 122, 253), 7: (266, 179, 352, 230),
           8: (277, 362, 343, 403), 9: (503, 214, 569, 253), 10: (318, 239, 404, 288)}   # WARWIND2.EXE 0x4bc3a0


class MenuGame(Game):
    def __init__(self, exe, ww2, out):
        env = dict(os.environ, RTSIGH_HOME=os.path.join(out, "home"), SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        os.makedirs(env["RTSIGH_HOME"], exist_ok=True)
        self.out = out
        self.p = subprocess.Popen([exe, "--bot", "--fog", "off", ww2], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=open(os.path.join(out, "stderr.txt"), "w"), text=True, env=env, cwd=out)
        self.s = {}
        self.pick = 1
        self.films = []     # every film the engine says it showed (it does not play them under the bot)

    def send(self, cmd):
        s = Game.send(self, cmd)
        if s.get("movie"):
            self.films += s["movie"].split(",")
        return s

    def film(self):         # the films shown since the last call
        f, self.films = self.films, []
        return f


def centre(b):
    x0, y0, x1, y1 = BUTTONS[b]
    return (x0 + x1) // 2, (y0 + y1) // 2


def lit(path, box):        # how many pixels of the box are not black
    b = Image.open(path).convert("RGB").crop(box).tobytes()
    return sum(1 for i in range(0, len(b), 3) if max(b[i], b[i + 1], b[i + 2]) > 24)


def to_menu(g):            # the game menu's "main menu", then Yes
    g.send("key esc"); g.send("wait 2"); g.send("click 300 250 L"); g.send("wait 2"); g.send("click 280 256 L")
    for _ in range(10):
        g.send("wait 3"); g.send("report")
        if g.s.get("scr", "").startswith("menu"):
            break
    return g.s.get("scr") == "menu:main"


CAMP = {4: (123, 105, 166, 137), 2: (123, 183, 166, 215), 1: (123, 262, 166, 294), 18: (123, 340, 166, 372),
        14: (474, 105, 517, 137), 10: (474, 183, 517, 215), 5: (474, 262, 517, 294), 21: (474, 340, 517, 372),
        31: (300, 379, 340, 412), 32: (300, 415, 340, 447), 15: (247, 6, 312, 46), 0: (328, 6, 393, 46)}   # 0x420000


def begin(g, b, name):     # an emblem opens the campaign's screen; its start button starts the first map
    press(g, b)
    check(g, g.s.get("scr") == "menu:race", "%s opens its campaign screen (%s)" % (name, g.s.get("scr")))
    x0, y0, x1, y1 = CAMP[0]
    g.send("click %d %d L" % ((x0 + x1) // 2, (y0 + y1) // 2)); g.send("wait 5"); g.send("report")


def press(g, b):
    g.send("click %d %d L" % centre(b)); g.send("wait 5"); g.send("report")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "bot-ww2-menu"))
    a = ap.parse_args()
    a.out = os.path.abspath(a.out)
    exe = os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh")
    os.makedirs(a.out, exist_ok=True)
    g = MenuGame(exe, a.ww2, a.out)

    g.send("wait 2"); g.send("report")
    check(g, g.s.get("scr") == "menu:main", "with no map named War Wind II opens its main menu (%s)" % g.s.get("scr"))
    btn = {int(e[0]): tuple(int(v) for v in e[1].split(",")) for e in (x.split(":") for x in g.s.get("btn", "").split(";") if x)}
    check(g, btn == BUTTONS, "its eleven buttons are where the game's table has them")
    g.send("move 20 20"); g.send("wait 2"); g.shot("menu")
    g.send("move %d %d" % centre(1)); g.send("wait 2"); g.shot("hint")
    hint = (180, 432, 460, 452)
    off, on = lit(os.path.join(a.out, "menu.png"), hint), lit(os.path.join(a.out, "hint.png"), hint)
    check(g, on > off + 50, "on a button its hint is in the box at the bottom (%d against %d lit pixels)" % (on, off))
    press(g, 6); g.send("wait 100"); g.shot("credits")
    check(g, g.s.get("scr") == "menu:main+credits", "the credits button rolls the credits (%s)" % g.s.get("scr"))
    check(g, lit(os.path.join(a.out, "credits.png"), (0, 0, 640, 480)) > 500, "with words on black")
    g.send("click 300 200 L"); g.send("wait 3"); g.send("report")
    check(g, g.s.get("scr") == "menu:main", "a click leaves them (%s)" % g.s.get("scr"))
    press(g, 9)
    check(g, g.s.get("scr") == "editor:list", "the editor button opens the map editor's list (%s)" % g.s.get("scr"))
    g.send("key esc"); g.send("wait 3"); g.send("report")
    check(g, g.s.get("scr") == "menu:main", "Escape comes back to the main menu (%s)" % g.s.get("scr"))
    g.film(); press(g, 5); g.send("wait 2"); g.send("report")
    f = g.film()
    check(g, f == ["VIDS/CINE/WW2OPEN.SMK"] and g.s.get("scr") == "menu:main", "the film button shows the opening film and comes back (%s, %s)" % (f, g.s.get("scr")))

    press(g, 2)
    check(g, g.s.get("scr") == "menu:race", "S.U.N.'s emblem opens its campaign screen (%s)" % g.s.get("scr"))
    btn = {int(e[0]): tuple(int(v) for v in e[1].split(",")) for e in (x.split(":") for x in g.s.get("btn", "").split(";") if x)}
    check(g, btn == CAMP, "its twelve buttons are where the game makes them")
    g.send("move 20 470"); g.send("wait 2"); g.shot("campaign")
    for _ in range(3):
        g.send("click 320 431 L"); g.send("wait 2")
    g.shot("campaign-down")
    a1, a2 = (Image.open(os.path.join(a.out, n + ".png")).convert("RGB").crop((180, 110, 460, 360)).tobytes() for n in ("campaign", "campaign-down"))
    check(g, a1 != a2, "its scroll button moves the briefing")
    for bid, what in ((14, "options"), (10, "sound")):
        x0, y0, x1, y1 = CAMP[bid]
        g.send("click %d %d L" % ((x0 + x1) // 2, (y0 + y1) // 2)); g.send("wait 3"); g.send("report")
        check(g, g.s.get("scr") == "menu:race+options", "its %s button opens the panel (%s)" % (what, g.s.get("scr")))
        g.shot("campaign-" + what)
        g.send("key esc"); g.send("wait 2"); g.send("report")
        check(g, g.s.get("scr") == "menu:race", "and Escape closes it (%s)" % g.s.get("scr"))
    x0, y0, x1, y1 = CAMP[21]
    g.send("click %d %d L" % ((x0 + x1) // 2, (y0 + y1) // 2)); g.send("wait 3"); g.send("report")
    check(g, g.s.get("scr") == "menu:race+credits", "its credits button rolls the credits (%s)" % g.s.get("scr"))
    g.send("key esc"); g.send("wait 3"); g.send("report")
    check(g, g.s.get("scr") == "menu:race", "and they end back on it (%s)" % g.s.get("scr"))
    g.send("click 145 356 L"); g.send("wait 3"); g.send("report")
    check(g, g.s.get("scr") == "menu:main", "its main menu button goes back (%s)" % g.s.get("scr"))
    begin(g, 2, "S.U.N.")
    check(g, g.s.get("map", "").endswith("LEVELS.DAT:0"), "its start button starts S.U.N.'s first map (%s)" % g.s.get("map"))
    check(g, on_map(g), "and it can be played (%s)" % g.s.get("scr"))
    g.send("wait 20"); g.send("key f5"); g.send("wait 3")   # a quick save, loaded from the menu at the end
    g.send("key return"); g.send("type " + WIN); g.send("key return")
    for _ in range(40):
        g.send("wait 10"); g.send("report")
        if g.s.get("scr") != "play":
            break
    check(g, g.s.get("scr") == "won", "the phrase wins it (%s)" % g.s.get("scr"))
    g.shot("won")
    won = os.path.join(a.out, "won.png")
    check(g, lit(won, (0, 0, 640, 480)) > 200000, "the end screen is a whole picture (%d lit pixels)" % lit(won, (0, 0, 640, 480)))
    check(g, lit(won, (140, 150, 500, 300)) > 2000, "with the word and the counts on it")
    g.film(); g.send("click 300 200 L"); g.send("wait 5")
    check(g, on_map(g) and g.s.get("map", "").endswith("LEVELS.DAT:1"), "a click goes on to the second map (%s)" % g.s.get("map"))
    f = g.film()
    check(g, f == ["VIDS/CINE/SUN01.SMK"], "after S.U.N.'s first map's film (%s)" % f)
    check(g, to_menu(g), "the game menu's main menu, Yes, comes back to the main menu (%s)" % g.s.get("scr"))
    press(g, 2); g.film()
    x0, y0, x1, y1 = CAMP[5]
    g.send("click %d %d L" % ((x0 + x1) // 2, (y0 + y1) // 2)); g.send("wait 3"); g.send("report")
    f = g.film()
    check(g, "VIDS/CINE/SUN01.SMK" in f and g.s.get("scr") == "menu:race", "S.U.N.'s films button shows the films of the maps won (%s, %s)" % (f, g.s.get("scr")))
    g.send("click 145 356 L"); g.send("wait 3"); g.send("report")

    begin(g, 1, "Overlord")
    check(g, g.s.get("map", "").endswith("LEVELS.DAT:12"), "Overlord starts map 13 (%s)" % g.s.get("map"))
    on_map(g)
    check(g, to_menu(g), "and back to the main menu (%s)" % g.s.get("scr"))
    press(g, 10)
    check(g, g.s.get("map", "").endswith("LEVELS.DAT:48"), "the tutorial button starts map 49 (%s)" % g.s.get("map"))
    on_map(g)
    check(g, to_menu(g), "and back to the main menu (%s)" % g.s.get("scr"))

    begin(g, 3, "Descendants")
    check(g, g.s.get("map", "").endswith("LEVELS.DAT:36"), "Descendants starts map 37 (%s)" % g.s.get("map"))
    on_map(g)
    lead = g.three("lead")
    g.send("look %d %d" % (lead[1], lead[2])); g.send("report")
    me = [u for u in entries(g.s.get("own", "")) if u[0] == lead[0]]
    if check(g, bool(me), "its leader is in view (%s)" % lead):
        g.send("click %d %d L" % (me[0][2], me[0][3])); g.send("set harm 30000")
        for _ in range(30):
            g.send("wait 10"); g.send("report")
            if g.s.get("scr") != "play":
                break
        check(g, g.s.get("scr") == "lost", "with its leader killed the map is lost (%s)" % g.s.get("scr"))
        g.shot("lost")
        lost = os.path.join(a.out, "lost.png")
        check(g, lit(lost, (0, 0, 640, 480)) > 150000, "the end screen is a whole picture (%d lit pixels)" % lit(lost, (0, 0, 640, 480)))
        p, q = Image.open(won).convert("RGB").tobytes(), Image.open(lost).convert("RGB").tobytes()
        same = sum(1 for i in range(0, len(p), 3) if p[i:i + 3] == q[i:i + 3])
        check(g, same < 100000, "and not the won one (%d pixels the same)" % same)
        g.film(); g.send("click 300 200 L"); g.send("wait 5"); on_map(g)   # a click after a loss starts the map again
        f = g.film()
        check(g, f == ["VIDS/CINE/DESCNLOS.SMK"], "after the Descendants' lost film (%s)" % f)
    check(g, to_menu(g), "back on the main menu (%s)" % g.s.get("scr"))
    press(g, 7); g.send("wait 5"); g.send("report")
    check(g, g.s.get("scr") == "play" and g.s.get("map", "").endswith("LEVELS.DAT:0") and int(g.s.get("tick", "0")) > 0,
          "the load button brings back the map saved on S.U.N.'s first (%s, %s, tick %s)" % (g.s.get("scr"), g.s.get("map"), g.s.get("tick")))
    check(g, to_menu(g), "and back to the main menu (%s)" % g.s.get("scr"))
    g.p.stdin.write("click %d %d L\n" % centre(8)); g.p.stdin.flush()
    try:
        rc = g.p.wait(timeout=60)
    except subprocess.TimeoutExpired:
        g.p.kill(); rc = -1
    what = "the quit button ends the engine (exit %s)" % rc
    print(("ok   " if rc == 0 else "FAIL ") + what)
    if rc != 0:
        bad.append(what)
    print("%d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
