#!/usr/bin/env python3
"""ww2orders: gives War Wind II's orders through the screen, as a player would, and checks each.

    ww2orders.py [--asan] [--ww2 DIR] [--out DIR]

On Anchor Lake (the player has a leader, a Farmer, an Engineer and a House of Justice): the
Farmer's command bar and build list, a Garden, a Lookout Tower (and its research) and then the School of Growth
that asks for both put down and waited for, the Farmer trained there, the Engineer sent to
extended training, and the leader told to move by its key.
The engine only gets mouse and key commands (engine/bot.h); what happened is read from its
report. Exits 1 if a step did not do what it should. Settings go to OUT/home.
"""
import argparse, os, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import parse, entries

U_FARMER, U_ENGINEER, U_LEADER, U_DEFENDER = 14, 16, 13, 18
B_GARDEN, B_TOWER, B_SCHOOL = 0, 4, 5
CMD_MOVE, CMD_BUILD = 0, 3
BTN_BUILD, BTN_RESEARCH, BTN_TRAIN, BTN_EXTEND = 1, 2, 3, 4
VIEW = (8, 26, 488, 457)


class Game:
    def __init__(self, exe, ww2, out):
        env = dict(os.environ, RTSIGH_HOME=os.path.join(out, "home"), SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        os.makedirs(env["RTSIGH_HOME"], exist_ok=True)
        self.out = out
        self.p = subprocess.Popen([exe, "--bot", "--no-ai", ww2, "NETWORK/ANCHLAKE.LVL"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=open(os.path.join(out, "stderr.txt"), "w"), text=True, env=env, cwd=out)
        self.s = {}

    def send(self, cmd):
        self.p.stdin.write(cmd + "\n"); self.p.stdin.flush()
        while True:
            line = self.p.stdout.readline()
            if not line:
                raise SystemExit("the engine stopped after: " + cmd)
            if line.startswith("@S"):
                self.s = parse(line); return self.s

    def units(self):   # index, type, x, y, job, hp
        return entries(self.s.get("own", ""))

    def unit(self, kind):
        for u in self.units():
            if u[1] == kind:
                return u
        return None

    def buildings(self):   # thing, type, owner, x, y, ?, hp
        return entries(self.s.get("blds", ""))

    def buttons(self):     # kind, value, crossed, x, y
        return entries(self.s.get("btn", ""))

    def bar(self):         # command, x, y
        return entries(self.s.get("bar", ""))

    def shot(self, name):
        self.send("shot " + os.path.join(self.out, name + ".png"))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "ww2orders"))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    g = Game(os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh"), a.ww2, os.path.abspath(a.out))
    bad = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            bad.append(what); g.shot("fail%d" % len(bad))
        return ok

    g.send("wait 12"); g.send("set res 30000"); g.send("report")
    f = g.unit(U_FARMER)
    if not check(f is not None, "the Farmer is in view"):
        return 1

    def build(kind, name):
        """The Farmer's bar, Build, the list's button, the outline on free ground; then until it stands."""
        f = g.unit(U_FARMER)
        g.send("click %d %d L" % (f[2], f[3])); g.send("click %d %d R" % (f[2], f[3])); g.send("report")
        cmds = [b[0] for b in g.bar()]
        if not check(CMD_MOVE in cmds and CMD_BUILD in cmds, "the Farmer's bar offers Move and Build (%s)" % cmds):
            return None
        if kind == B_GARDEN:
            g.shot("bar")
        for b in g.bar():
            if b[0] == CMD_BUILD:
                g.send("click %d %d L" % (b[1], b[2]))
        g.send("report")
        want = [b for b in g.buttons() if b[0] == BTN_BUILD and b[1] == kind]
        if not check(len(want) == 1 and not want[0][2], "the build list offers a %s (%s)" % (name, [b[1] for b in g.buttons()])):
            return None
        g.shot("list%d" % kind)
        res = int(g.s["res"])
        g.send("click %d %d L" % (want[0][3], want[0][4])); g.send("report")
        check(g.s.get("placing") == str(kind), "its outline is out")
        for y in range(VIEW[1] + 40, VIEW[3] - 100, 48):     # put down on the first free ground of a coarse grid
            for x in range(VIEW[0] + 40, VIEW[2] - 100, 48):
                if g.s.get("placing") == str(kind):
                    g.send("click %d %d L" % (x, y)); g.send("report")
        if not check(g.s.get("placing") == "-1" and int(g.s["res"]) < res, "it is put down and paid for (%s left)" % g.s["res"]):
            g.send("key esc"); return None
        site, same = None, 0
        for _ in range(600):                             # until it stands: its hit points stop rising and the Farmer is out
            g.send("wait 50"); g.send("report")
            b = [b for b in g.buildings() if b[1] == kind]
            same = same + 1 if b and site is not None and b[0][6] == site[6] and b[0][6] > 2 else 0   # a site has 2 for the first half of its time
            site = b[0] if b else site
            if same >= 3 and g.unit(U_FARMER):
                break
        check(site is not None and same >= 3 and g.unit(U_FARMER) is not None, "the %s stands and the Farmer is out again (%s)" % (name, site))
        return site

    build(B_GARDEN, "Garden")
    tower = build(B_TOWER, "Lookout Tower")
    if tower:                                            # research: the tower's one button, crossed until the player has the influence
        g.send("set inf 100"); g.send("click %d %d L" % (tower[3], tower[4])); g.send("report")
        r = [b for b in g.buttons() if b[0] == BTN_RESEARCH]
        check(len(r) == 1 and r[0][2] == 1, "the Lookout Tower's research is crossed without influence (%s)" % g.buttons())
        if r:
            g.send("click %d %d L" % (r[0][3], r[0][4])); g.send("report")
            check("restige" in g.s.get("msg", ""), "and a click says why (%s)" % g.s.get("msg"))
        g.send("set inf 5000"); g.send("wait 80"); g.send("report")
        r = [b for b in g.buttons() if b[0] == BTN_RESEARCH]
        check(len(r) == 1 and r[0][2] == 0, "with 5000 influence it is offered")
        g.shot("research")
        if r:
            res = int(g.s["res"])
            g.send("click %d %d L" % (r[0][3], r[0][4])); g.send("report")
            check(int(g.s["res"]) == res - 5000 and int(g.s["inf"]) < 100, "it costs 5000 resources and 5000 influence")
            g.send("wait 200"); g.send("report")
            check(not [b for b in g.buttons() if b[0] == BTN_RESEARCH], "and once known it is offered no more")
    site = build(B_SCHOOL, "School of Growth")           # it asks for a Garden, a Lookout Tower and the House of Justice
    g.shot("school")
    if site is None:
        print("%d failed" % len(bad)); return 1
    # training: the School's button, then the Farmer
    g.send("click %d %d L" % (site[3], site[4])); g.send("report")
    train = [b for b in g.buttons() if b[0] == BTN_TRAIN and b[1] == U_DEFENDER]
    check(len(train) == 1 and not train[0][2], "the School offers the Defender's training (%s)" % g.buttons())
    g.shot("trains")
    if train:
        res = int(g.s["res"])
        g.send("click %d %d L" % (train[0][3], train[0][4])); g.send("report")
        check(int(g.s["pending"]) >= 2100, "the training waits for its unit")
        f = g.unit(U_FARMER)
        g.send("click %d %d L" % (f[2], f[3])); g.send("report")
        check(int(g.s["res"]) < res, "it is paid for at the click")
        for _ in range(100):
            g.send("wait 30"); g.send("report")
            if g.unit(U_FARMER) is None and (g.unit(U_DEFENDER) or g.unit(U_DEFENDER + 1)):
                break
        check(g.unit(U_FARMER) is None and (g.unit(U_DEFENDER) or g.unit(U_DEFENDER + 1)) is not None, "the Farmer became a Defender")
    # extended training: the House of Justice's button, then the Engineer
    hall = [b for b in g.buildings() if b[1] in (1, 2)]
    e = g.unit(U_ENGINEER)
    if check(bool(hall) and e is not None, "the House of Justice and the Engineer are in view"):
        g.send("click %d %d L" % (hall[0][3], hall[0][4])); g.send("report")
        ext = [b for b in g.buttons() if b[0] == BTN_EXTEND]
        check(len(ext) == 1, "the House of Justice offers extended training (%s)" % g.buttons())
        g.shot("hall")
        if ext:
            res = int(g.s["res"])
            g.send("click %d %d L" % (ext[0][3], ext[0][4])); g.send("report")
            check(g.s.get("pending") == "2001", "which waits for its unit")
            g.send("click %d %d L" % (e[2], e[3])); g.send("report")
            for _ in range(60):
                g.send("wait 20"); g.send("report")
                if int(g.s["res"]) == res - 500:
                    break
            check(int(g.s["res"]) == res - 500, "the Engineer paid its 500 at the House of Justice")
    # a command by its key
    l = g.unit(U_LEADER)
    if check(l is not None, "the leader is in view"):
        g.send("click %d %d L" % (l[2], l[3])); g.send("key m"); g.send("report")
        check(g.s.get("pending") == "0", "M asks where to move")
        g.send("click %d %d L" % (l[2] + 72, l[3])); g.send("wait 60"); g.send("report")
        m = g.unit(U_LEADER)
        check(m is not None and m[2] > l[2] + 40, "and the leader went there")
    g.shot("end")
    g.p.stdin.write("quit\n"); g.p.stdin.flush(); g.p.wait(timeout=30)
    err = open(os.path.join(a.out, "stderr.txt")).read()
    check("ERROR" not in err and "runtime error" not in err, "nothing from the memory checker")
    print("%d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
