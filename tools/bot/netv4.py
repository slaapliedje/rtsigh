#!/usr/bin/env python3
"""netv4: a network game between this computer and a real V4 (bsdsocket.library, platform/net_amiga.c).

    netv4.py --v4 V4_ADDRESS --me THIS_ADDRESS [--ww DIR] [--v4-ww Games:WarWind] [--steps N] [--seed S]

The PC's engine hosts, driven by a bot (as nettwo.py does it): it picks a War Wind map with a
second slot and waits in the lobby. Then the V4's engine is started over rsh, headless (--bot:
no screen, no sound), and joins THIS_ADDRESS. Its commands are a file written here: take slot 2,
wait for the start, then select and send units about at random now and then, and quit after a
while. The host starts when slot 2 is taken and plays with random orders too. The host compares
a sum of the game from the V4 every ten game seconds and would stop the game if it differed: it
must still be on past N steps (default 1500). When the V4 quits, the host must say the computer
plays its side now and play on.

One program at a time on the V4: the script stops if RAM:v4-busy exists, holds it while it runs
and deletes its files and it after. Exits 1 if a step did not do what it should.
"""
import argparse, builtins, os, random, subprocess, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import nettwo
from nettwo import Eng, check, play


def rsh(host, cmd, t=30):
    r = subprocess.run(["timeout", "-s", "KILL", str(t), "rsh", "-n", host, cmd], capture_output=True, text=True)
    return (r.stdout + r.stderr).replace("\r", "")


def upload(host, local, remote, t=120):
    subprocess.run(["timeout", "-s", "KILL", str(t), "scp", "-q", local, "%s:%s" % (host, remote)], check=False)
    want = os.path.getsize(local)
    got = rsh(host, "C:List %s NOHEAD" % remote).split()
    return len(got) > 1 and got[1] == str(want)


def v4cmds(click, rng, frames):
    """the V4's commands: take slot 2, wait for the start, then now and then an order, then quit"""
    out = ["report", "wait 600", "click %d %d L" % click, "wait 3", "report", "wait 1500", "report"]   # menu frames are not paced: long enough on any machine
    done = 0
    while done < frames:
        w = rng.randrange(15, 40)
        out.append("wait %d" % w); done += w
        r, x, y = rng.random(), rng.randrange(10, 500), rng.randrange(10, 420)
        if r < 0.45:
            out.append("drag %d %d %d %d" % (x, y, min(500, x + rng.randrange(30, 200)), min(420, y + rng.randrange(30, 160))))
        elif r < 0.9:
            out.append("click %d %d R" % (x, y))
        else:
            out.append("key s")
        if len(out) % 10 == 0:
            out.append("report")
    out += ["report", "quit"]
    return "\n".join(out) + "\n"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--v4", default="", help="the V4's address (rsh, scp)")
    ap.add_argument("--me", default="127.0.0.1", help="this computer's address, as the V4 reaches it")
    ap.add_argument("--exe", default=os.path.join(ROOT, "build", "rtsigh"))
    ap.add_argument("--v4-exe", default=os.path.join(ROOT, "build", "v4", "rtsigh"))
    ap.add_argument("--ww", default=os.path.join(ROOT, "data-gog", "War Wind"))
    ap.add_argument("--v4-ww", default="Games:WarWind")
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "netv4"))
    ap.add_argument("--steps", type=int, default=1500)
    ap.add_argument("--v4-frames", type=int, default=5000, help="frames of play the V4 gives orders for before it quits")
    ap.add_argument("--port", type=int, default=47150)
    ap.add_argument("--seed", type=int, default=7)
    ap.add_argument("--flood", action="store_true", help="the host's bot gives an order every round, not every 8 steps (hundreds a step while it waits)")
    ap.add_argument("--record", action="store_true", help="both record their games with a sum every step (host.rec, v4.rec in --out)")
    ap.add_argument("--guest-exe", help="with --local: the joining engine (another build, e.g. Windows' with NETV4_GUEST_PREFIX=wine)")
    ap.add_argument("--join-wait", type=int, default=900, help="with --person: seconds to wait for them to join")
    ap.add_argument("--person", action="store_true", help="no V4: a person joins this computer from another machine (e.g. a Windows VM) and takes slot 2, and quits when told")
    ap.add_argument("--local", action="store_true", help="the joining engine on this computer instead (to try the script; --v4 and --me are then ignored)")
    a = ap.parse_args()
    rng = random.Random(a.seed)
    os.makedirs(a.out, exist_ok=True)

    if a.local or a.person:
        global rsh, upload
        rsh = lambda host, cmd, t=30: "object not found" if "List" in cmd else ""
        upload = lambda host, local, remote, t=120: True
    if a.person:
        a.v4_exe = a.exe
        global print                                   # no V4 here: the texts name the machine that joined
        say = builtins.print
        print = lambda *x, **k: say(*(str(t).replace("the V4's", "the other machine's").replace("the V4", "the other machine") for t in x), **k)
        nettwo.print = print                           # check() prints from there
    elif not a.v4 and not a.local:
        ap.error("--v4 is needed")
    if "object not found" not in rsh(a.v4, "C:List RAM:v4-busy NOHEAD"):
        print("the V4 is busy: %s" % rsh(a.v4, "Type RAM:v4-busy").strip()); return 3
    rsh(a.v4, 'Echo "rtsigh: netv4" >RAM:v4-busy')
    host = None; job = {}
    try:
        if not check(upload(a.v4, a.v4_exe, "RAM:rtsigh"), "the engine is on the V4 (%d bytes)" % os.path.getsize(a.v4_exe)):
            return 1
        rec = ["--record", os.path.abspath(os.path.join(a.out, "host.rec"))] if a.record else []
        if a.record:
            os.environ["RTSIGH_RECORD_EVERY"] = "1"
        host = Eng(a.exe, a.ww, os.path.join(a.out, "host"), "PC", ["--host", "--port", str(a.port)] + rec)
        host.send("report")
        check(host.s.get("scr") == "menu:scenarios" and host.s.get("lobby") == "1", "the PC hosts, on the list of custom games (%s)" % host.s.get("scr"), host)
        found = False                                    # a map with a slot 2 a person may take (as nettwo.py)
        for k in range(int(host.s.get("scen", 0))):
            b = host.buttons()
            while k not in b and 102 in b:
                host.click(102); b = host.buttons()
            if k not in b:
                break
            host.click(k); host.click(100)
            me, who, tag = host.setup()
            if host.s.get("scr") == "menu:setup" and 302 in host.buttons() and who[1] != 0:
                found = True; break
            host.click(103)
        if not check(found, "the host opened the set-up of a map with a second slot (%s)" % host.s.get("setup"), host):
            return 1
        x0, y0, x1, y1 = host.buttons()[302]
        cmds = os.path.join(a.out, "v4.cmds")
        with open(cmds, "w") as f:
            f.write(v4cmds(((x0 + x1) // 2, (y0 + y1) // 2), rng, a.v4_frames))
        jobf = os.path.join(a.out, "v4job")
        with open(jobf, "w") as f:
            f.write("Stack 400000\nCD RAM:\nSet RTSIGH_NOSOUND 1\n%s"
                    "RAM:rtsigh <RAM:netv4.cmds >RAM:netv4.log --bot --fog off --name V4 %s--join %s:%d \"%s\"\n"
                    "Echo \"netv4 done\"\n" % ("Set RTSIGH_RECORD_EVERY 1\nSet RTSIGH_TIME 1\n" if a.record else "", "--record RAM:netv4.rec " if a.record else "", a.me, a.port, a.v4_ww))
        if not check(upload(a.v4, cmds, "RAM:netv4.cmds") and upload(a.v4, jobf, "RAM:netv4job"), "the V4's commands are there"):
            return 1

        def run():
            if a.person:
                job["out"] = "a person joins"
            elif a.local:
                env = dict(os.environ, RTSIGH_HOME=os.path.join(a.out, "guesthome"), SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
                with open(cmds) as i, open(os.path.join(a.out, "v4.log"), "w") as o:
                    r = subprocess.run((os.environ.get("NETV4_GUEST_PREFIX", "").split()) + [a.guest_exe or a.exe, "--bot", "--fog", "off", "--name", "V4", "--join", "127.0.0.1:%d" % a.port, a.ww], stdin=i, stdout=o, stderr=subprocess.STDOUT, env=env, timeout=900)
                job["out"] = "exit %d" % r.returncode
            else:
                job["out"] = rsh(a.v4, "Execute RAM:netv4job", t=900)
        th = threading.Thread(target=run); th.start()
        t0 = time.time()
        if a.person:
            print("  waiting for a person to join this computer (port %d) and take slot 2 ..." % a.port, flush=True)
        while time.time() - t0 < (a.join_wait if a.person else 120):   # the V4 joins and takes slot 2
            host.send("wait 3"); host.send("report")
            if host.setup()[1][1] == 3:
                break
        if not check(host.setup()[1][1] == 3, "the V4 joined and took slot 2 (%s; %s)" % (host.s.get("setup"), host.s.get("netline")), host):
            return 1
        host.shot("lobby")
        host.click(100)
        t0 = tstart = time.time()
        while host.net() != "play" and time.time() - t0 < 60:
            host.send("wait 3"); host.send("report")
        check(host.net() == "play", "Start begins the game (%s %s)" % (host.s.get("scr"), host.net()), host)
        t0, last = time.time(), time.time()
        acted = -100
        while host.net() == "play" and int(host.s.get("tick", 0)) < a.steps and time.time() - t0 < 900:
            if a.flood or int(host.s.get("tick", 0)) >= acted + 8:      # one action every 8 game steps at most, as a person might (the V4 sets the pace)
                play(host, rng, False); acted = int(host.s.get("tick", 0))
            host.send("wait %d" % rng.randrange(2, 12)); host.send("report")
            if time.time() - last > 15:
                last = time.time(); print("  step %s, %.0f s" % (host.s.get("tick"), time.time() - t0), flush=True)
        tick, secs = int(host.s.get("tick", 0)), time.time() - tstart
        early = [x for x in host.said if "left the game" in x or "differ" in x]
        check(not early, "the V4 is still in the game at step %d (%s)" % (tick, "; ".join(early) or "nobody left"), host)
        check(host.net() == "play" and tick >= a.steps,
              "%d steps in %.0f s (%.1f a second) with the sums every ten seconds the same (%s; %s)" % (tick, secs, tick / max(secs, 1), host.net(), "; ".join(host.said[-2:])), host)
        host.shot("play")
        t0 = time.time()
        if a.person:
            print("  step %s reached: quit the game on the other machine now" % host.s.get("tick"), flush=True)
        while time.time() - t0 < (600 if a.person else 300) and not any("computer plays their side" in x for x in host.said) and host.net() == "play":
            host.send("wait 10"); host.send("report")
        check(any("computer plays their side" in x for x in host.said), "the V4 quit; the host says the computer plays its side now (%s)" % "; ".join(host.said[-2:]), host)
        host.send("wait 60"); host.send("report")
        check(host.net() == "play", "and plays on (step %s)" % host.s.get("tick"), host)
        th.join(timeout=120)
        print("  the V4's job: %s" % job.get("out", "(still running)").strip().replace("\n", " | "))
        if not a.local and not a.person:
            subprocess.run(["timeout", "-s", "KILL", "60", "scp", "-q", "%s:RAM:netv4.log" % a.v4, os.path.join(a.out, "v4.log")], check=False)
            if a.record:
                for f in ("netv4.rec", "netv4.rec.sav"):
                    subprocess.run(["timeout", "-s", "KILL", "120", "scp", "-q", "%s:RAM:%s" % (a.v4, f), os.path.join(a.out, f.replace("netv4", "v4"))], check=False)
        try:
            lines = [l for l in open(os.path.join(a.out, "v4.log"), errors="replace").read().replace("\r", "").split("\n") if l]
            print("  the V4 said: " + " | ".join(l for l in lines if l.startswith("network:"))[:600])
            ticks = [l for l in lines if l.startswith("@S") and " tick=" in l]
            if ticks:
                t = ticks[-1]
                print("  the V4's last report in play: step %s" % t.split(" tick=")[1].split()[0])
            else:
                print("  the V4 never reported from a game")
            check(bool(ticks) and int(ticks[-1].split(" tick=")[1].split()[0]) >= a.steps, "the V4 played to step %d or further" % a.steps)
        except OSError:
            if not a.person:                           # a person's machine keeps no log for us
                print("  no log from the V4")
    finally:
        if host:
            host.close()
            print("  PC said: %s" % "; ".join(host.said[-4:]))
        rsh(a.v4, "Delete RAM:rtsigh RAM:netv4.cmds RAM:netv4job RAM:netv4.log RAM:netv4.rec RAM:netv4.rec.sav RAM:v4-busy QUIET")
    print("netv4: %d failed" % len(nettwo.bad))
    return 1 if nettwo.bad else 0


if __name__ == "__main__":
    sys.exit(main())
