#!/usr/bin/env python3
"""nettwo: network play with two engines on this computer, driven by bots (engine/net.h).

    nettwo.py [--asan] [--ww DIR] [--ww2 DIR] [--out DIR] [--steps N] [--seed S]

For each War Wind: one engine hosts (--host), another joins it (--join). The host goes to the
list of custom games, which the joined machine shows as "waiting for the host"; the host picks
a map, the joined machine shows its set-up and clicks slot 2, which then shows its player's
name on the host's screen; the host starts. Both then play on: each selects and sends units
about at random, and both are run in turns so that neither gets far ahead. The host checks a
sum of the game from the other machine every ten game seconds and would stop the game if it
differed: it must still be on at the end, past at least N steps (default 4000), with both
machines on the same map as the players they chose. Then the joined machine quits, and the
host must say so and play on. Exits 1 if a step did not do what it should.
"""
import argparse, os, random, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rtbot import parse

bad = []


class Eng:
    def __init__(self, exe, data, out, name, extra):
        os.makedirs(out, exist_ok=True)
        env = dict(os.environ, RTSIGH_HOME=os.path.join(out, "home"), SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        os.makedirs(env["RTSIGH_HOME"], exist_ok=True)
        self.out, self.name = out, name
        self.p = subprocess.Popen([exe, "--bot", "--fog", "off", "--name", name] + extra + [data], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, stderr=open(os.path.join(out, "stderr.txt"), "w"), text=True, env=env, cwd=out)
        self.s, self.said = {}, []

    def send(self, cmd):
        self.p.stdin.write(cmd + "\n"); self.p.stdin.flush()
        while True:
            line = self.p.stdout.readline()
            if not line:
                raise SystemExit("%s: the engine stopped after: %s" % (self.name, cmd))
            if line.startswith("@S"):
                self.s = parse(line); return self.s
            if line.startswith("network:"):
                self.said.append(line.strip())

    def buttons(self):
        return {int(e[0]): tuple(int(v) for v in e[1].split(",")) for e in (x.split(":") for x in self.s.get("btn", "").split(";") if x)}

    def click(self, b):
        x0, y0, x1, y1 = self.buttons()[b]
        self.send("click %d %d L" % ((x0 + x1) // 2, (y0 + y1) // 2)); self.send("wait 3"); return self.send("report")

    def setup(self):
        me, who, race, tag = (self.s.get("setup") or "0:00000000:00000000:").split(":")
        return int(me), [int(c) for c in who], tag

    def net(self):
        return self.s.get("net", "-:-1").split(":")[0]

    def shot(self, name):
        self.send("shot " + os.path.join(self.out, name + ".png"))

    def close(self):
        if self.p.poll() is None:
            try:
                self.send("quit")
            except (SystemExit, OSError):
                pass
        try:
            self.p.wait(timeout=60)
        except subprocess.TimeoutExpired:
            self.p.kill()
        try:
            self.p.stdin.close()
        except OSError:
            pass


def check(ok, what, *engines):
    print(("ok   " if ok else "FAIL ") + what, flush=True)
    if not ok:
        bad.append(what)
        for e in engines:
            try:
                e.shot("fail%d-%s" % (len(bad), e.name))
            except SystemExit:
                pass
    return ok


def pump(a, b, until, frames=3, most=400):
    for _ in range(most):
        a.send("wait %d" % frames); b.send("wait %d" % frames)
        a.send("report"); b.send("report")
        if until():
            return True
    return False


def play(e, rng, two):
    """one random thing a player does: select by dragging, send by right click, stop, or a shortcut"""
    vw, vh = (500, 330) if two else (500, 420)
    if e.s.get("scr") != "play":
        return                  # an end screen (a player can lose their leader to random orders): it stays, and the game goes on under it
    r = rng.random()
    x, y = rng.randrange(10, vw), rng.randrange(10, vh)
    e.last = (getattr(e, "last", []) + [(r, x, y, e.s.get("scr"), e.s.get("tick"))])[-8:]
    if r < 0.45:
        e.send("drag %d %d %d %d" % (x, y, min(vw, x + rng.randrange(30, 200)), min(vh, y + rng.randrange(30, 160))))
    elif r < 0.85:
        e.send("click %d %d R" % (x, y))
    elif r < 0.92:
        e.send("key s")
    else:
        e.send(rng.choice(["set res 5000", "set quick 1", "set quick 0"]))


def game(exe, data, two, out, port, steps, rng):
    tag = "WW2" if two else "WW1"
    host = Eng(exe, data, os.path.join(out, tag + "-host"), "Host", ["--host", "--port", str(port)])
    guest = Eng(exe, data, os.path.join(out, tag + "-guest"), "Guest", ["--join", "127.0.0.1:%d" % port])
    try:
        host.send("report"); guest.send("report")
        check(host.s.get("scr") == "menu:scenarios" and host.s.get("lobby") == "1", "%s: the host is on the list of custom games (%s)" % (tag, host.s.get("scr")), host)
        check(pump(host, guest, lambda: "choose a map" in guest.s.get("netline", "")),
              "%s: the joined machine waits for the host to choose a map (%s)" % (tag, guest.s.get("netline")), host, guest)
        check("joined" in host.s.get("netline", "") or "Players here: 2" in host.s.get("netline", ""), "%s: the host says Guest has joined (%s)" % (tag, host.s.get("netline")), host)
        # the host picks a map with a slot 2 a person may take
        found = False
        for k in range(int(host.s.get("scen", 0))):
            b = host.buttons()
            key = (1000 + k) if two else k
            while key not in b:
                down = (32 if two else 102)
                if down not in b:
                    break
                host.click(down); b = host.buttons()
            if key not in b:
                break
            host.click(key)
            host.click(0 if two else 100)
            me, who, mtag = host.setup()
            if host.s.get("scr") == "menu:setup" and 302 in host.buttons() and who[1] != 0:
                found = True
                break
            host.click(18 if two else 103)
        if not check(found, "%s: the host opened the set-up of a map with a second slot (%s)" % (tag, host.s.get("setup")), host):
            return
        me, who, mtag = host.setup()
        check(pump(host, guest, lambda: guest.s.get("scr") == "menu:setup" and guest.setup()[2] == mtag),
              "%s: the joined machine shows the host's set-up (%s, %s)" % (tag, guest.s.get("setup"), guest.s.get("netline")), host, guest)
        host.shot("lobby-host"); guest.shot("lobby-guest")
        if 302 in guest.buttons():
            guest.click(302)
        check(pump(host, guest, lambda: guest.setup()[0] == 2 and host.setup()[1][1] == 3),
              "%s: a click takes slot 2; the host shows it as the other machine's (host %s, guest %s)" % (tag, host.s.get("setup"), guest.s.get("setup")), host, guest)
        host.shot("lobby-host-taken")
        host.click(0 if two else 100)
        check(pump(host, guest, lambda: host.net() == "play" and guest.net() == "play" and guest.s.get("scr", "").startswith("play")),
              "%s: Start begins the game on both machines (host %s %s, guest %s %s)" % (tag, host.s.get("scr"), host.s.get("net"), guest.s.get("scr"), guest.s.get("net")), host, guest)
        check(host.s.get("me") == "1" and guest.s.get("me") == "2" and host.s.get("map") == guest.s.get("map"),
              "%s: on %s, the host player 1, the joined machine player 2 (%s, %s)" % (tag, host.s.get("map"), host.s.get("me"), guest.s.get("me")), host, guest)
        if host.s.get("scr", "").startswith("briefing") or guest.s.get("scr", "").startswith("briefing"):
            host.send("key y"); guest.send("key y")
        rounds = 0
        while int(host.s.get("tick", 0)) < steps and rounds < 20000:
            rounds += 1
            play(host, rng, two); play(guest, rng, two)
            host.send("wait %d" % rng.randrange(2, 12)); guest.send("wait %d" % rng.randrange(2, 12))
            host.send("report"); guest.send("report")
            if host.net() != "play" or guest.net() != "play":
                for e in (host, guest):
                    print("  %s: %s, last actions %s" % (e.name, e.s.get("scr"), e.last))
                break
        ht, gt = int(host.s.get("tick", 0)), int(guest.s.get("tick", 0))
        check(host.net() == "play" and guest.net() == "play" and ht >= steps,
              "%s: %d steps later the game is on, with the sums every ten seconds the same (host %s at %d, guest %s at %d)" % (tag, ht, host.net(), ht, guest.net(), gt), host, guest)
        check(abs(ht - gt) <= 20, "%s: neither machine is more than a few steps ahead (%d, %d)" % (tag, ht, gt), host, guest)
        host.shot("play-host"); guest.shot("play-guest")
        guest.close()
        for _ in range(30):
            host.send("wait 5")
        t0 = int(host.send("report").get("tick", 0))
        host.send("wait 60"); host.send("report")
        check(host.net() == "play" and int(host.s.get("tick", 0)) > t0 + 30, "%s: the joined machine quit; the host plays on (%s, step %s)" % (tag, host.net(), host.s.get("tick")), host)
    finally:
        host.close(); guest.close()
        for e in (host, guest):
            print("  %s said: %s" % (e.name, "; ".join(e.said[-4:])))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--ww", default=os.path.join(ROOT, "data-gog", "War Wind"))
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "bot-net"))
    ap.add_argument("--steps", type=int, default=4000)
    ap.add_argument("--seed", type=int, default=1)
    a = ap.parse_args()
    exe = os.path.join(ROOT, "build", "rtsigh-asan" if a.asan else "rtsigh")
    rng = random.Random(a.seed)
    port = 47300 + os.getpid() % 400
    game(exe, a.ww, False, os.path.abspath(a.out), port, a.steps, rng)
    game(exe, a.ww2, True, os.path.abspath(a.out), port + 1, a.steps, rng)
    print("nettwo: %d failed" % len(bad))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
