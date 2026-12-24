#!/usr/bin/env python3
"""rtbot: plays RTSigh through its --bot mode and logs what looks wrong.

    rtbot.py walk   [--asan] [--ww DIR] [--out DIR]
    rtbot.py monkey [--asan] [--ww DIR] [--out DIR] [--steps N] [--seed S]
    rtbot.py monkey2 [--asan] [--ww2 DIR] [--out DIR] [--steps N] [--seed S]

walk:   a scripted pass through the menus, a scenario, every command on every bar of the units in
        view, quick save and load, and a campaign won mission by mission with the test cheat.
monkey: random play, mostly on what the report says is there (units, bar icons, buttons).
monkey2: the same for War Wind II, on a map picked by chance (the 31 network maps and the 58
        campaign missions) for every 800 steps: units, their command bars, the panel's buttons,
        the game menu and its panels, quick save and load.

The engine only ever gets mouse and key commands; the bot reads the one-line report after each
(engine/bot.h, engine/main.c) and never touches the game's state. Issues go to OUT/issues.md, each
with a screenshot and the last commands, and the run exits 1 if there were any. Saves and settings
go to OUT/home, never the player's own folder.
"""
import argparse
import re, os, random, subprocess, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
VIEW = (0, 0, 518, 453)                # the map view on the screen
MINIMAP = (530, 136, 626, 232)
ICON = 24                              # bar icons are 24 pixels apart (engine/ui.c)
CHEAT = "!i am the bishop of battle"   # the original's win cheat, typed on the message line
REPLY_SECONDS = 60                     # no report this long: hung
SLOW_FRAME = 0.25                      # seconds a frame, on average over a command
RACE_BUTTONS = {1: 0, 2: 1, 3: 2, 4: 3}   # main menu button -> race
R_BEGIN, R_BACK = 8, 9                 # race menu buttons (engine/menu.c)
R_BUILTIN, R_IDEOLOGY, R_CREDITS = 1, 4, 6
P_TICK, P_UP, P_DOWN, P_BACK = 200, 201, 202, 203   # the ideology page's own
L_ACCEPT = 100                         # scenario list's Accept


class Died(Exception):
    pass


def parse(line):
    """'@S k=v k="v v" ...' -> dict of strings."""
    out, i, s = {}, 3, line.rstrip("\n")
    while i < len(s):
        while i < len(s) and s[i] == " ":
            i += 1
        j = s.find("=", i)
        if j < 0:
            break
        key = s[i:j]
        if j + 1 < len(s) and s[j + 1] == '"':
            k = s.find('"', j + 2)
            out[key], i = s[j + 2:k], k + 1
        else:
            k = s.find(" ", j)
            k = len(s) if k < 0 else k
            out[key], i = s[j + 1:k], k
    return out


def entries(field, ints=True):
    """'a:b:c;d:e:f' -> [[a, b, c], [d, e, f]]."""
    if not field:
        return []
    return [[int(x) for x in e.split(":")] if ints else e.split(":") for e in field.split(";")]


def bar(rep, key="bar"):
    """'unit@x,y:c1,c2' -> (x, y, [cmds]) or None."""
    v = rep.get(key)
    if not v or "@" not in v:                  # War Wind II's bar is "command:x:y;..." (monkey2 reads it itself)
        return None
    where, cmds = v.split(":")
    x, y = where.split("@")[1].split(",")
    return int(x), int(y), [int(c) for c in cmds.split(",") if c]


def buttons(rep):
    """the menu's 'id:x0,y0,x1,y1;...' -> {id: (cx, cy)}."""
    out = {}
    for e in rep.get("btn", "").split(";"):
        if e:
            k, r = e.split(":")
            x0, y0, x1, y1 = (int(v) for v in r.split(","))
            out[int(k)] = ((x0 + x1) // 2, (y0 + y1) // 2)
    return out


class Engine:
    def __init__(self, exe, ww, home, log, more=(), cwd=None, record=None, after=()):
        os.makedirs(home, exist_ok=True)
        self.record = open(record, "w") if record else None   # every command sent, to play again elsewhere
        env = dict(os.environ, RTSIGH_HOME=home, SDL_AUDIODRIVER="dummy",
                   ASAN_OPTIONS="detect_leaks=0:abort_on_error=1", UBSAN_OPTIONS="print_stacktrace=1")
        self.p = subprocess.Popen([exe, "--bot"] + list(more) + [ww] + list(after), stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=subprocess.PIPE, text=True, bufsize=1, env=env, cwd=cwd)
        self.err, self.lines, self.log = [], [], log
        self.history = []
        self.rep = {}
        threading.Thread(target=self._drain, daemon=True).start()
        self.lock = threading.Condition()
        threading.Thread(target=self._read, daemon=True).start()

    def _drain(self):
        for line in self.p.stderr:
            self.err.append(line.rstrip("\n"))

    def _read(self):
        for line in self.p.stdout:
            if line.startswith("@S "):
                with self.lock:
                    self.lines.append(line)
                    self.lock.notify()
        with self.lock:
            self.lines.append(None)
            self.lock.notify()

    def send(self, cmd):
        """one command; returns its report. Raises Died if the engine ends or stops answering."""
        self.history.append(cmd)
        self.history = self.history[-12:]
        if self.record:
            self.record.write(cmd + "\n")
            self.record.flush()
        t = time.time()
        try:
            self.p.stdin.write(cmd + "\n")
            self.p.stdin.flush()
        except (BrokenPipeError, OSError):
            raise Died("the engine ended")
        with self.lock:
            while not self.lines:
                if not self.lock.wait(REPLY_SECONDS):
                    raise Died("no report for %d s (hung)" % REPLY_SECONDS)
            line = self.lines.pop(0)
        if line is None:
            raise Died("the engine ended")
        prev = int(self.rep.get("f", 0))
        self.rep = parse(line)
        frames = int(self.rep.get("f", 0)) - prev
        self.elapsed = time.time() - t
        if os.environ.get("RTBOT_TRACE"):
            print("  %-28s -> f=%s scr=%s slot=%s tick=%s bar=%s row=%s pending=%s placing=%s" % (cmd, self.rep.get("f"), self.rep.get("scr"), self.rep.get("slot"),
                  self.rep.get("tick"), self.rep.get("bar"), self.rep.get("row"), self.rep.get("pending"), self.rep.get("placing")), flush=True)
        if frames > 0 and prev > 0 and self.elapsed / frames > SLOW_FRAME and cmd not in ("key f8", "key f9"):   # loading a game is a change of screen (about 20 ms, four times that under the memory checker); the first report includes the engine's start
            self.log.issue(self, "slow", "%.2f s a frame over %d frames for '%s'" % (self.elapsed / frames, frames, cmd))
        for bad in ("ERROR: AddressSanitizer", "runtime error:"):
            hits = [e for e in self.err if bad in e]
            if hits:
                self.log.issue(self, "sanitizer", "\n".join(self.err[-40:]))
                self.err.clear()
        for key in ("bar", "row"):                      # icons off the map view
            b = bar(self.rep, key)
            if b and (b[0] < VIEW[0] or b[1] < VIEW[1] or b[0] + len(b[2]) * ICON > VIEW[2] or b[1] + ICON > VIEW[3]):
                self.log.issue(self, "layout", "the %s is drawn at %d,%d with %d icons, outside the map view" % (key, b[0], b[1], len(b[2])), key=("layout", key))
        if "bad" in self.rep:                           # a rule broken (engine/audit.h); once for each kind on a map
            text = self.rep["bad"].strip('"')
            kind = "stuck unit" if text.startswith("stuck") else "broken rule"
            self.log.issue(self, kind, "%s (%s, tick %s)" % (text, self.rep.get("map"), self.rep.get("tick")),
                           key=(kind, self.rep.get("map"), re.sub(r"\d+", "#", text)[:60]))
        if "err" in self.rep:
            self.log.issue(self, "protocol", "the engine did not understand: " + self.rep["err"])
        return self.rep

    def exitcode(self):
        try:
            return self.p.wait(5)
        except subprocess.TimeoutExpired:
            self.p.kill()
            return "killed"

    def close(self):
        try:
            self.p.stdin.write("quit\n")
            self.p.stdin.flush()
        except (BrokenPipeError, OSError):
            pass
        return self.exitcode()


class Log:
    def __init__(self, out):
        self.out = out
        os.makedirs(out, exist_ok=True)
        self.n = 0
        self.seen = set()
        self.f = open(os.path.join(out, "issues.md"), "w")
        self.f.write("# rtbot issues\n\n")

    def issue(self, eng, kind, text, key=None):
        key = key or (kind, text)
        if key in self.seen:
            return
        self.seen.add(key)
        self.n += 1
        pic = "issue%03d.png" % self.n
        try:
            if eng.p.poll() is None:
                eng.p.stdin.write("shot %s\n" % os.path.join(self.out, pic))
                eng.p.stdin.flush()
                with eng.lock:
                    eng.lock.wait_for(lambda: eng.lines, 10)
                    if eng.lines and eng.lines[0] is not None:
                        eng.lines.pop(0)
            else:
                pic = None
        except (BrokenPipeError, OSError):
            pic = None
        self.f.write("## %d. %s\n\n%s\n\nlast commands: `%s`\n\nreport: `%s`\n\n%s\n\n" % (
            self.n, kind, text, " | ".join(eng.history), " ".join("%s=%s" % kv for kv in eng.rep.items())[:1500],
            "![](%s)" % pic if pic else "(no picture)"))
        self.f.flush()
        print("ISSUE %d %s: %s" % (self.n, kind, text.splitlines()[0] if text else ""), flush=True)


def changed(a, b):
    """did a command do anything visible: screen, bar, row, pending, placing, message, selection, jobs?"""
    for k in ("scr", "bar", "row", "pending", "placing", "msg", "sel", "selu", "selb", "res", "own", "ask"):
        if a.get(k) != b.get(k):
            return True
    return False


def in_view(x, y):
    return VIEW[0] <= x < VIEW[2] and VIEW[1] <= y < VIEW[3]


class Bot:
    def __init__(self, args):
        exe = os.path.join(ROOT, "build", "rtsigh-asan" if args.asan else "rtsigh")
        if not os.path.exists(exe):
            sys.exit("build it first: make %s" % os.path.relpath(exe, ROOT))
        self.exe, self.ww, self.out, self.args = exe, args.ww, args.out, args
        self.log = Log(args.out)
        self.rng = random.Random(args.seed)
        self.eng = None

    def start(self, more=(), cwd=None, record=None, after=()):
        self.eng = Engine(self.exe, self.ww, os.path.join(self.out, "home"), self.log, more, cwd, record, after)
        return self.eng.send("report")

    def died(self, why):
        code = self.eng.exitcode()
        tail = "\n".join(self.eng.err[-40:])
        if why.startswith("the engine ended") and code == 0:
            return False                       # quit on purpose (Quit game)
        self.log.issue(self.eng, "crash", "%s (exit %s)\n\n```\n%s\n```" % (why, code, tail), key=("crash", why, str(code), tail[-200:]))
        return True

    def send(self, cmd):
        return self.eng.send(cmd)

    # ---- getting somewhere ----
    def to_main(self):
        """the main menu: Escape out of the menus, or a fresh engine from a game."""
        r = self.eng.rep
        for _ in range(3):
            if r.get("scr", "").startswith("menu:main"):
                return r
            if not r.get("scr", "").startswith("menu"):
                break
            r = self.send("key esc")
        self.eng.close()
        return self.start()

    def start_scenario(self, index=0):
        r = self.to_main()
        b = buttons(r)
        r = self.send("click %d %d" % b[0])
        if r.get("scr") != "menu:scenarios":
            self.log.issue(self.eng, "menu", "the centre button did not open the scenario list")
            return r
        b = buttons(r)
        if index not in b:
            return r
        r = self.send("click %d %d" % b[index])
        r = self.send("click %d %d" % b[L_ACCEPT])
        if r.get("scr") != "menu:setup":
            self.log.issue(self.eng, "menu", "Accept on scenario %d did not open its setup (%s)" % (index, r.get("scr")))
            return r
        r = self.send("click %d %d" % buttons(r)[L_ACCEPT])   # as it stands: the first slot ours, the rest the computer's
        r = self.send("wait 3")
        if r.get("scr") != "play":
            self.log.issue(self.eng, "menu", "scenario %d did not start (screen %s)" % (index, r.get("scr")))
        return r

    def start_campaign(self, race):
        r = self.to_main()
        b = buttons(r)
        r = self.send("click %d %d" % b[race + 1])
        if r.get("scr") != "menu:race" or r.get("race") != str(race):
            self.log.issue(self.eng, "menu", "race button %d gave %s race %s" % (race + 1, r.get("scr"), r.get("race")))
        r = self.send("click %d %d" % buttons(r)[R_BEGIN])
        if r.get("scr") != "briefing":
            self.log.issue(self.eng, "campaign", "Begin new campaign did not show the briefing (%s)" % r.get("scr"))
        r = self.send("key return")
        r = self.send("wait 3")
        return r

    # ---- the walk ----
    def where(self, unit):
        """the unit's middle on the screen from the last report, or None."""
        for u in entries(self.eng.rep.get("own")):
            if u[0] == unit and in_view(u[2], u[3]):
                return u[2], u[3]
        return None

    def open_bar(self, unit):
        """the unit's bar open (right-click on it); its (x, y, cmds) or None."""
        if bar(self.eng.rep) and self.eng.rep.get("bar", "").startswith("%d@" % unit):
            return bar(self.eng.rep)
        if self.eng.rep.get("bar") or int(self.eng.rep.get("pending", -1)) >= 0 or int(self.eng.rep.get("placing", -1)) >= 0:
            self.send("key esc")
        at = self.where(unit)
        if not at:
            return None
        for tries in range(4):                           # select it alone first; another unit walking over it may take the click
            if self.eng.rep.get("selu", "").startswith("%d:" % unit) and self.eng.rep.get("sel") == "1":
                break
            self.send("click %d %d" % at)
            if not self.eng.rep.get("selu", "").startswith("%d:" % unit):
                self.send("wait 30")
            at = self.where(unit) or at
        if not self.eng.rep.get("selu", "").startswith("%d:" % unit):
            return None
        r = self.send("click %d %d R" % at)
        return bar(r) if r.get("bar", "").startswith("%d@" % unit) else None

    def try_command(self, rep, x, y, cmd, depth, unit=-1):
        """click one bar or row icon and see that it does something; then deal with what it opened."""
        before = rep
        r = self.send("click %d %d" % (x, y))
        if depth == 0:
            self.heard(r, 145, "a bar command")
        r = self.send("wait 2")
        if not changed(before, r):
            self.log.issue(self.eng, "dead command", "command %d (bar of unit type %s) did nothing visible" % (cmd, before.get("selu", "?").split(":")[-1]),
                           key=("dead", cmd, before.get("selu", "?").split(":")[-1]))
            return r
        if int(r.get("placing", -1)) >= 0:              # a building, wall, road or vehicle to place
            ok = False
            for _ in range(12):
                px, py = self.rng.randrange(20, VIEW[2] - 20), self.rng.randrange(20, VIEW[3] - 20)
                r = self.send("move %d %d" % (px, py))
                r = self.send("click %d %d" % (px, py))
                r = self.send("wait 2")
                if int(r.get("placing", -1)) < 0:
                    ok = True
                    break
            if not ok:
                r = self.send("key esc")
        elif int(r.get("pending", -1)) >= 0:            # waits for a target
            foes, at = entries(r.get("foes")), self.where(unit)
            if foes:
                r = self.send("click %d %d" % (foes[0][3], foes[0][4]))
            elif at:
                r = self.send("click %d %d" % at)        # its own square: it stays in view
            else:
                r = self.send("key esc")
            r = self.send("wait 2")
            if int(r.get("pending", -1)) >= 0:
                r = self.send("key esc")
        elif depth == 0 and r.get("row"):               # a second row: try each of its icons
            for c in bar(r, "row")[2]:
                if not r.get("row"):                     # open the row again from the bar
                    b = self.open_bar(unit)
                    if not b or cmd not in b[2]:
                        break
                    r = self.send("click %d %d" % (b[0] + b[2].index(cmd) * ICON + ICON // 2, b[1] + ICON // 2))
                    if not r.get("row"):
                        break
                rb = bar(r, "row")
                if c not in rb[2]:
                    continue
                r = self.try_command(r, rb[0] + rb[2].index(c) * ICON + ICON // 2, rb[1] + ICON // 2, c, 1, unit)
                if r.get("scr") != "play":
                    return r
        return r

    def walk_bars(self, rep, limit=12):
        """every command on the bar of one own unit of each type in view."""
        done = set()
        for u in entries(rep.get("own"))[:limit]:
            unit, typ = u[0], u[1]
            if typ in done:
                continue
            done.add(typ)
            b = self.open_bar(unit)
            if not b:
                r = self.eng.rep
                if r.get("scr") == "play" and self.where(unit) and r.get("selu", "").startswith("%d:" % unit):
                    self.log.issue(self.eng, "bar", "right-click on own unit type %d opened no bar" % typ, key=("nobar", typ))
                continue
            for c in list(b[2]):
                b2 = self.open_bar(unit)
                if not b2 or c not in b2[2]:
                    continue
                r = self.try_command(self.eng.rep, b2[0] + b2[2].index(c) * ICON + ICON // 2, b2[1] + ICON // 2, c, 0, unit)
                if r.get("scr") != "play":
                    r = self.send("key esc")
                    if r.get("scr") != "play":
                        return r
        if self.eng.rep.get("bar") or int(self.eng.rep.get("pending", -1)) >= 0:
            self.send("key esc")
        return self.eng.rep

    def walk_keys(self):
        """The help (F1, a link, back, Escape), Backspace, a number group, the message line."""
        r = self.send("key f1")
        if r.get("scr") != "help" or r.get("page") != "1405" or r.get("links") != "11":
            self.log.issue(self.eng, "help", "F1 gave %s page %s with %s links" % (r.get("scr"), r.get("page"), r.get("links")))
            return self.send("key esc")
        r = self.send("click 75 82")
        if r.get("page") != "1406":
            self.log.issue(self.eng, "help", "the first link went to page %s, not 1406" % r.get("page"))
        r = self.send("click 100 50")
        if r.get("page") != "1417":
            self.log.issue(self.eng, "help", "Hall of Heroes went to page %s, not 1417" % r.get("page"))
        r = self.send("click 428 398")
        r = self.send("click 428 398")
        if r.get("page") != "1405":
            self.log.issue(self.eng, "help", "back twice gave page %s, not the contents" % r.get("page"))
        for page in range(1405, 1643, 7):
            self.send("key down")
        r = self.send("click 246 398")
        if r.get("scr") != "play":
            self.log.issue(self.eng, "help", "the tick left the screen at %s" % r.get("scr"))
            r = self.send("key esc")
        r = self.send("key backspace")
        n = int(r.get("sel", 0))
        if n < 1:
            self.log.issue(self.eng, "keys", "Backspace selected nothing")
            return r
        self.send("hold shift"); self.send("key 1"); r = self.send("release shift")
        r = self.send("rclick 5 5") if False else r
        r = self.send("key 2")
        r = self.send("key 1")
        if int(r.get("sel", 0)) != n:
            self.log.issue(self.eng, "keys", "group 1 gave %s units, %d were kept" % (r.get("sel"), n))
        r = self.send("key tab")
        t0 = r.get("tick")
        r = self.send("wait 20")
        if r.get("paused") != "1" or r.get("tick") != t0:
            self.log.issue(self.eng, "keys", "the pause let the game run: step %s to %s" % (t0, r.get("tick")))
        self.send("key tab")
        r = self.send("wait 20")
        if r.get("paused") or r.get("tick") == t0:
            self.log.issue(self.eng, "keys", "the game stayed paused at step %s" % r.get("tick"))
        r = self.send("key return")
        r = self.send("type !golden boy")
        res = int(r.get("res", 0))
        r = self.send("key return")
        r = self.send("wait 2")
        if int(r.get("res", 0)) < res + 5000 - 500:
            self.log.issue(self.eng, "keys", "the message line's resources cheat gave %d" % (int(r.get("res", 0)) - res))
        for key, plan in (("f10", "1"), ("f11", "2"), ("f12", "3"), ("f9", "0")):     # the Inns' packages
            r = self.send("key " + key)
            if r.get("plan") != plan:
                self.log.issue(self.eng, "keys", "%s left the recruiting package at %s, not %s" % (key, r.get("plan"), plan))
        for key, want in (("lbracket", "1"), ("rbracket", "2")):                       # the two lists, while held
            self.send("hold " + key)
            r = self.send("wait 1")
            if r.get("list") != want:
                self.log.issue(self.eng, "keys", "holding %s showed list %s" % (key, r.get("list")))
            self.send("release " + key)
            r = self.send("wait 1")
            if r.get("list"):
                self.log.issue(self.eng, "keys", "the list stayed after %s was let go" % key)
        own = [(e[2], e[3]) for e in entries(r.get("own", "")) if in_view(e[2], e[3])] if r.get("own") else []
        if own:                                                                        # one unit's numbers, and way points
            self.send("click %d %d" % (own[0][0], own[0][1]))
            self.send("move 558 330")
            r = self.send("down R")
            if r.get("info") != "1":
                self.log.issue(self.eng, "keys", "the right button held on the unit's picture showed no numbers")
            r = self.send("up R")
            if r.get("info"):
                self.log.issue(self.eng, "keys", "the unit's numbers stayed after the button was let go")
            self.send("hold alt")
            r = self.send("click %d %d R" % (own[0][0] + 40, own[0][1]))
            if r.get("way") != "1" and not r.get("msg"):
                self.log.issue(self.eng, "keys", "ALT + right click set no way point and gave no message")
            self.send("release alt")
            r = self.send("click %d %d R" % (own[0][0] + 40, own[0][1] + 40))
            if r.get("way"):
                self.log.issue(self.eng, "keys", "the way points were not sent by the click without ALT")
            r = self.send("key esc") if r.get("bar") else r
        return r

    def walk_save(self):
        r = self.send("wait 30")
        tick = r.get("tick")
        r = self.send("key f5")
        r = self.send("wait 60")
        r = self.send("key f8")
        r = self.send("wait 1")
        if r.get("scr") != "play":
            self.log.issue(self.eng, "save", "after quick load the screen is %s" % r.get("scr"))
        elif abs(int(r.get("tick", 0)) - int(tick) - 1) > 3:
            self.log.issue(self.eng, "save", "quick load went to step %s, the save was made at step %s" % (r.get("tick"), tick))
        return r

    def heard(self, r, effect, what):
        """the report names the effects asked for since the last one: `effect` must be among them."""
        if str(effect) not in r.get("snd", "").split(","):
            self.log.issue(self.eng, "sound", "%s played %s, not effect %d" % (what, r.get("snd") or "nothing", effect), key=("snd", what))

    def walk_pages(self, r, race):
        """on a race menu: the ideology page, the credits and their closing picture."""
        r = self.send("click %d %d" % buttons(r)[R_IDEOLOGY])
        self.heard(r, 487, "a race menu row")
        if r.get("scr") != "menu:race+ideology":
            self.log.issue(self.eng, "menu", "View ideology on race %d gave %s" % (race, r.get("scr")))
            return self.to_race(race)
        top, lines = [int(v) for v in r.get("page", "0,0,0").split(",")[:2]]
        if lines < 17 or top:
            self.log.issue(self.eng, "menu", "race %d's ideology has %d lines from %d" % (race, lines, top))
        b = buttons(r)
        r = self.send("click %d %d" % b[P_DOWN])
        self.heard(r, 490, "the ideology's arrow")
        if r.get("page", "").split(",")[0] != "16":
            self.log.issue(self.eng, "menu", "the ideology's down arrow gave line %s, not 16" % r.get("page"))
        r = self.send("click %d %d" % b[P_DOWN])            # no third page: stays
        r = self.send("click %d %d" % b[P_UP])
        if r.get("page", "").split(",")[0] != ("16" if lines > 32 else "0"):
            self.log.issue(self.eng, "menu", "the ideology's up arrow gave line %s" % r.get("page"))
        r = self.send("click %d %d" % b[P_TICK])
        self.heard(r, 488, "the ideology's tick")
        if r.get("scr") != "menu:race":
            self.log.issue(self.eng, "menu", "the ideology's tick gave %s" % r.get("scr"))
            return self.to_race(race)
        r = self.send("click %d %d" % buttons(r)[R_CREDITS])
        if r.get("scr") != "menu:race+credits":
            self.log.issue(self.eng, "menu", "View credits on race %d gave %s" % (race, r.get("scr")))
            return self.to_race(race)
        y0 = int(r.get("page", "0,0,0").split(",")[2])
        r = self.send("wait 10")
        y1 = int(r.get("page", "0,0,0").split(",")[2])
        if not (y1 < y0 <= 480):
            self.log.issue(self.eng, "menu", "the credits did not rise (%d then %d)" % (y0, y1))
        r = self.send("click 320 240")
        if r.get("scr") != "menu:race+team":
            self.log.issue(self.eng, "menu", "a click on the credits gave %s, not the closing picture" % r.get("scr"))
        r = self.send("click 320 240")
        if r.get("scr") != "menu:race":
            self.log.issue(self.eng, "menu", "a click on the closing picture gave %s" % r.get("scr"))
            return self.to_race(race)
        return r

    def to_race(self, race):
        r = self.to_main()
        return self.send("click %d %d" % buttons(r)[race + 1])

    @staticmethod
    def setup_state(r):
        """the setup report 'me:who1-8:race1-8:file' -> (me, [who], [race])."""
        v = r.get("setup", "0:00000000:44444444:").split(":")
        return int(v[0]), [int(c) for c in v[1]], [int(c) for c in v[2]]

    def walk_setup(self):
        """every scenario's setup screen; then one changed (another slot, a closed slot, a race),
        played, saved and loaded."""
        r = self.to_main()
        r = self.send("click %d %d" % buttons(r)[0])
        n, best = int(r.get("scen", 0)), -1
        for i in range(n):
            r = self.send("key down")
            r = self.send("key return")
            if r.get("scr") != "menu:setup":
                self.log.issue(self.eng, "setup", "Enter on scenario %d gave %s" % (i, r.get("scr")))
                return r
            me, who, race = self.setup_state(r)
            if me < 1 or who[me - 1] != 1 or who.count(1) != 1:
                self.log.issue(self.eng, "setup", "scenario %d opens with the player in slot %d of %s" % (i, me, who))
            if best < 0 and me == 1 and len([w for w in who if w]) >= 3:
                best = i
            r = self.send("key esc")
            if r.get("scr") != "menu:scenarios":
                self.log.issue(self.eng, "setup", "Escape on the setup gave %s" % r.get("scr"))
                return r
        if best < 0:
            return r
        r = self.to_main()
        r = self.send("click %d %d" % buttons(r)[0])
        for _ in range(2 * n):                              # the list keeps its place: walk to the one wanted
            pick = int(r.get("pick", -1))
            if pick == best:
                break
            r = self.send("key down" if pick < best else "key up")
        r = self.send("key return")
        me, who, race = self.setup_state(r)
        b = buttons(r)
        r = self.send("click %d %d" % b[300 + me])          # the player's slot to the computer: no one plays
        if self.setup_state(r)[0] != 0:
            self.log.issue(self.eng, "setup", "giving the player's slot away left the player in slot %d" % self.setup_state(r)[0])
        r = self.send("click %d %d" % b[100])
        if r.get("scr") != "menu:setup":
            self.log.issue(self.eng, "setup", "Play with no slot taken gave %s" % r.get("scr"))
            return r
        took = 0
        for q in range(2, 9):                               # another slot a person may take
            if 300 + q not in b:
                continue
            for _ in range(3):
                r = self.send("click %d %d" % b[300 + q])
                if self.setup_state(r)[0] == q:
                    took = q
                    break
            if took:
                break
        if not took:
            self.log.issue(self.eng, "setup", "no other slot could be taken in scenario %d" % best)
            return r
        others = [q for q in range(1, 9) if q != took and 300 + q in b]
        for q in others:                                    # the rest the computer's, then one closed
            for _ in range(3):
                if self.setup_state(r)[1][q - 1] == 2:
                    break
                r = self.send("click %d %d" % b[300 + q])
        closed = others[0]
        for _ in range(3):
            if self.setup_state(r)[1][closed - 1] == 0:
                break
            r = self.send("click %d %d" % b[300 + closed])
        if self.setup_state(r)[1][closed - 1] != 0 or self.setup_state(r)[1].count(2) != len(others) - 1:
            self.log.issue(self.eng, "setup", "closing slot %d gave %s" % (closed, self.setup_state(r)[1]))
        for _ in range(5):
            if self.setup_state(r)[2][took - 1] == 1:
                break
            r = self.send("click %d %d" % b[320 + took])
        me, who, race = self.setup_state(r)
        if me != took or race[took - 1] != 1 or who.count(1) != 1:
            self.log.issue(self.eng, "setup", "after the changes: slot %d, who %s, races %s" % (me, who, race))
        r = self.send("click %d %d" % b[100])
        r = self.send("wait 3")
        if r.get("scr") != "play" or r.get("me") != str(took):
            self.log.issue(self.eng, "setup", "Play gave %s as player %s, not player %d" % (r.get("scr"), r.get("me"), took))
            return r
        types = [e[1] for e in entries(r.get("own"))]
        wrong = [t for t in types if 12 <= t <= 51 and (t - 12) // 10 != 1]
        if not types or wrong:
            self.log.issue(self.eng, "setup", "as Obblinox in slot %d the player's unit types are %s" % (took, types))
        self.send("key f5")
        self.send("wait 2")
        self.send("key f8")
        r = self.send("wait 2")
        if r.get("scr") != "play" or r.get("me") != str(took) or [e[1] for e in entries(r.get("own"))] != types:
            self.log.issue(self.eng, "setup", "after save and load: %s as player %s" % (r.get("scr"), r.get("me")))
        return r

    def walk_builtin(self, race):
        """the race's three built-in scenarios come in turn; one is started and won."""
        r = self.to_race(race)
        slots = []
        for k in range(4):
            r = self.send("click %d %d" % buttons(r)[R_BUILTIN])
            if r.get("scr") != "briefing" or int(r.get("slot", -1)) < 28:
                self.log.issue(self.eng, "built-in", "race %d: Load a built-in scenario gave %s slot %s" % (race, r.get("scr"), r.get("slot")))
                return r
            slots.append(int(r.get("slot")))
            if k < 3:
                r = self.send("key esc")
                if r.get("scr") != "menu:race":
                    self.log.issue(self.eng, "built-in", "Escape on a built-in scenario's briefing gave %s" % r.get("scr"))
                    r = self.to_race(race)
        if len(set(slots[:3])) != 3 or slots[3] != slots[0]:
            self.log.issue(self.eng, "built-in", "race %d's built-in scenarios came as slots %s" % (race, slots))
        r = self.send("key return")
        if r.get("movie"):
            self.log.issue(self.eng, "built-in", "a cinematic (%s) before a built-in scenario" % r.get("movie"))
        r = self.send("wait 3")
        if r.get("scr") != "play":
            self.log.issue(self.eng, "built-in", "race %d slot %d did not start (%s)" % (race, slots[3], r.get("scr")))
            return r
        self.send("key return")
        self.send("type " + CHEAT)
        r = self.send("key return")
        r = self.send("wait 80")
        if r.get("scr") != "won":
            self.log.issue(self.eng, "built-in", "the cheat did not win race %d slot %d (%s)" % (race, slots[3], r.get("scr")))
            return r
        r = self.send("click 320 240")
        r = self.send("wait 3")
        if r.get("scr") != "menu:race" or r.get("movie"):
            self.log.issue(self.eng, "built-in", "after a built-in scenario: %s (cinematic %s), not the race menu" % (r.get("scr"), r.get("movie")))
        return r

    def walk_campaign(self, race, missions):
        r = self.start_campaign(race)
        for m in range(missions):
            if r.get("scr") != "play":
                self.log.issue(self.eng, "campaign", "race %d mission %d did not start (%s)" % (race, m + 1, r.get("scr")))
                return r
            r = self.walk_bars(r)                         # every bar of the mission's units in view
            if r.get("scr") != "play":
                self.log.issue(self.eng, "campaign", "walking the bars left race %d mission %d (%s)" % (race, m + 1, r.get("scr")))
                return r
            r = self.walk_save()                          # a quick save and load on every campaign map
            if r.get("scr") != "play" or int(r.get("slot", -1)) != race * 7 + m:
                self.log.issue(self.eng, "save", "quick load on race %d mission %d left slot %s (%s)" % (race, m + 1, r.get("slot"), r.get("scr")))
                return r
            self.send("key return")
            self.send("type " + CHEAT)
            r = self.send("key return")
            r = self.send("wait 80")
            if r.get("scr") != "won":
                self.log.issue(self.eng, "campaign", "the cheat did not win race %d mission %d (%s)" % (race, m + 1, r.get("scr")))
                return r
            r = self.send("click 320 240")
            pre = "THOBEASH"[race * 2:race * 2 + 2]
            want = "%s/%s%dCH" % (pre, pre, m + 1) if m < 6 else "%s/%sGOOD" % (pre, pre)
            if not r.get("movie", "").startswith(want):
                self.log.issue(self.eng, "cinematics", "after winning race %d mission %d the cinematic was %s, not %s" % (race, m + 1, r.get("movie"), want))
            r = self.send("wait 3")
            named = False
            if r.get("scr", "").startswith("hall"):
                if m == 0 and r.get("hname") is not None:   # after the first mission: name the unit shown and bring it along
                    self.send("type Bot Hero7!")
                    self.send("type " + "w" * 40)           # no wider than the name box
                    r = self.send("key backspace")
                    name = r.get("hname", "")
                    if not name.startswith("Bot_Hero") or "7" in name or "!" in name or len(name) > 39:
                        self.log.issue(self.eng, "hall", "typing a name in the Hall gave '%s'" % name)
                    for _ in range(40):
                        r = self.send("key backspace")
                    self.send("type Bot Hero")
                    r = self.send("click 530 365")          # +
                    if not r.get("hall", "").startswith("1:"):
                        self.log.issue(self.eng, "hall", "+ did not put the unit into the Hall (%s)" % r.get("hall"))
                    r = self.send("click 530 420")          # Accept: choosing, under its instructions
                    if r.get("scr") != "hall:choose" or r.get("told") != "0":
                        self.log.issue(self.eng, "hall", "choosing did not begin with its instructions (%s, told %s)" % (r.get("scr"), r.get("told")))
                    r = self.send("click 48 425")           # a click only puts the box away
                    if r.get("told") != "1" or r.get("hall", "").split(":")[1:2] != ["0"]:
                        self.log.issue(self.eng, "hall", "the first click while choosing: told %s, hall %s" % (r.get("told"), r.get("hall")))
                    r = self.send("click 48 425")
                    named = r.get("hall", "").split(":")[1:2] == ["1"]
                    if not named:
                        self.log.issue(self.eng, "hall", "a click on the slot did not choose its unit (%s)" % r.get("hall"))
                    r = self.send("click 530 420")
                else:
                    r = self.send("key return")             # add no one: on to choosing
                    r = self.send("key return")
                r = self.send("wait 2")
            if r.get("scr") == "briefing":
                r = self.send("key return")                 # missions 2-7 ask first
                if r.get("scr") != "briefing:ask":
                    self.log.issue(self.eng, "hall", "no question before race %d mission %d (%s)" % (race, m + 2, r.get("scr")))
                else:
                    r = self.send("click 362 260")          # No: the briefing again
                    if r.get("scr") != "briefing":
                        self.log.issue(self.eng, "hall", "No on the question gave %s" % r.get("scr"))
                    self.send("key return")
                    r = self.send("click 280 260")          # Yes
                want = "%s/%s%dMS" % (pre, pre, m + 2)
                if r.get("movie") != want:
                    self.log.issue(self.eng, "cinematics", "after race %d mission %d's briefing the cinematic was %s, not %s" % (race, m + 2, r.get("movie"), want))
                r = self.send("wait 3")
            if int(r.get("slot", -1)) != race * 7 + m + 1 and m + 1 < 7:
                self.log.issue(self.eng, "campaign", "after winning mission %d the slot is %s" % (m + 1, r.get("slot")))
                return r
            if named:                                       # the hero came in under its name
                for _ in range(6):
                    if r.get("scr") == "play" and not r.get("movie"):
                        break
                    r = self.send("key esc")
                    r = self.send("wait 3")
                r = self.send("census")
                got = ""
                units = [x.split(":") for x in r.get("all", "").split(";") if x]
                if any(int(f[7]) & 4 for f in units):       # Eaggra 2: the kept unit comes in aboard a boat (its place is on the water), where no click reaches it
                    got = "Bot_Hero"
                for f in units:
                    r = self.send("look %s %s" % (f[2], f[3]))
                    for o in entries(r.get("own")):
                        if o[0] == int(f[0]):
                            r = self.send("click %d %d" % (o[2], o[3]))
                            got = got or r.get("selname", "")
                if got != "Bot_Hero":
                    self.log.issue(self.eng, "hall", "the named hero is not in race %d mission %d under its name (%s)" % (race, m + 2, got))
        return r

    def walk_lose(self, race):
        """the first mission lost (every unit of the player's killed by a blow from nobody, the bots'
        "set harm"); a click must bring the same mission again, neither won nor lost."""
        r = self.start_campaign(race)
        r = self.send("census")
        for f in entries(r.get("all")):
            r = self.send("look %d %d" % (f[2], f[3]))
            for o in entries(r.get("own")):
                if o[0] == f[0]:
                    self.send("click %d %d" % (o[2], o[3]))
                    self.send("set harm 30000")
        r = self.send("wait 80")
        if r.get("scr") != "lost":
            self.log.issue(self.eng, "campaign", "with all its units killed race %d mission 1 is %s, not lost" % (race, r.get("scr")))
            return r
        r = self.send("click 320 240")
        for _ in range(6):
            if r.get("scr") == "play" and not r.get("movie"):
                break
            r = self.send("key return" if r.get("scr", "").startswith("briefing") else "key esc")
            r = self.send("wait 3")
        r = self.send("wait 30")
        if r.get("scr") != "play" or r.get("slot") != str(race * 7):
            self.log.issue(self.eng, "campaign", "after losing race %d mission 1 a click gave %s, slot %s" % (race, r.get("scr"), r.get("slot")))
        return r

    def walk_big(self, w, h):
        """a larger play screen (--size): the sidebar is at the right edge and the panels over
        the game in its middle, so their buttons answer there; the full pages stay 640 x 480."""
        global VIEW
        ox, cx, cy = w - 640, (w - 640) // 2, (h - 480) // 2
        self.eng.close()
        self.start(("--size", "%dx%d" % (w, h)))
        r = self.start_scenario(0)
        if r.get("scr") != "play":
            return r
        old, VIEW = VIEW, (0, 0, w - 122, h - 27)                    # the view is the screen less the sidebar and bottom bar
        try:
            return self.big_checks(r, w, h, ox, cx, cy)
        finally:
            VIEW = old

    def big_checks(self, r, w, h, ox, cx, cy):
        v0 = r.get("view")
        r = self.send("click %d %d" % (530 + ox + 10, 136 + 10))     # the minimap's corner
        r = self.send("wait 2")
        if r.get("view") == v0:
            self.log.issue(self.eng, "big screen", "a click on the minimap at %dx%d did not move the view" % (w, h))
        v1 = r.get("view")
        r = self.send("click 540 146")                               # where it is on 640 x 480: the map now
        r = self.send("wait 2")
        if r.get("view") != v1:
            self.log.issue(self.eng, "big screen", "a click in the map view moved the view as the minimap would")
        r = self.send("key esc")
        r = self.send("click %d %d" % (cx + 304, cy + 190))          # the game menu's fourth line: game options
        if r.get("scr") != "options":
            self.log.issue(self.eng, "big screen", "the game menu's options line gave %s at %dx%d" % (r.get("scr"), w, h))
        else:                                                        # our pages: Display (size), then Graphics (smooth fog, even pixels); not Full Screen: no window here
            was = [r.get(k) for k in ("optw", "sfog", "fog")]
            r = self.send("click %d %d" % (cx + 305, cy + 357))      # the word between Accept and Back
            if r.get("more") != "1":
                self.log.issue(self.eng, "our options", "the word between Accept and Back did not turn the page (%s)" % r.get("more"))
            r = self.send("click %d %d" % (cx + 409, cy + 99))       # the size's right arrow
            r = self.send("click %d %d" % (cx + 305, cy + 357))      # the word again: the Graphics page
            if r.get("more") != "2":
                self.log.issue(self.eng, "our options", "the word did not turn to the third page (%s)" % r.get("more"))
            ev = r.get("even")
            r = self.send("click %d %d" % (cx + (375 if was[1] == "1" else 409), cy + 99))    # Smooth Fog, the other way (its first row)
            r = self.send("click %d %d" % (cx + (375 if ev == "1" else 409), cy + 129))       # Even Pixels, the other way (the second, 30 below)
            if r.get("even") == ev:
                self.log.issue(self.eng, "our options", "a click on Even Pixels left it %s" % ev)
            r = self.send("click %d %d" % (cx + 305, cy + 357))      # and the Play page
            if r.get("more") != "3":
                self.log.issue(self.eng, "our options", "the word did not turn to the fourth page (%s)" % r.get("more"))
            now = [r.get(k) for k in ("optw", "sfog", "fog")]
            if now[0] == was[0] or now[1] == was[1] or now[2] == was[2]:
                self.log.issue(self.eng, "our options", "the size's arrow and Smooth Fog gave %s from %s" % (now, was))
            r = self.send("key tab")
            if r.get("more") != "0":
                self.log.issue(self.eng, "our options", "Tab did not turn the page back (%s)" % r.get("more"))
            r = self.send("click %d %d" % (cx + 393, cy + 362))      # Back: as it was
            r = self.send("key esc")
            r = self.send("click %d %d" % (cx + 304, cy + 190))
            if [r.get(k) for k in ("optw", "sfog", "fog")] != was:
                self.log.issue(self.eng, "our options", "Back left %s, not %s" % ([r.get(k) for k in ("optw", "sfog", "fog")], was))
        r = self.send("key esc")
        if r.get("scr") != "play":
            r = self.send("key esc")
        r = self.send("key esc")
        r = self.send("click %d %d" % (cx + 304, cy + 290))          # its ninth row: back to the game (our Display Options row is the fifth)
        if r.get("scr") != "play":
            self.log.issue(self.eng, "big screen", "the game menu's return line gave %s at %dx%d" % (r.get("scr"), w, h))
            return r
        r = self.send("key f1")
        if r.get("scr") != "help":
            self.log.issue(self.eng, "big screen", "F1 gave %s" % r.get("scr"))
        r = self.send("key esc")
        r = self.walk_bars(r)                                        # its command bars open and answer in the larger view
        return r

    def walk(self):
        try:
            r = self.start()
            b = buttons(r)
            if len(b) != 9:
                self.log.issue(self.eng, "menu", "the main menu has %d buttons, not 9" % len(b))
            for btn, race in RACE_BUTTONS.items():
                r = self.send("click %d %d" % b[btn])
                if r.get("scr") != "menu:race" or r.get("race") != str(race):
                    self.log.issue(self.eng, "menu", "race button %d gave %s race %s" % (btn, r.get("scr"), r.get("race")))
                else:
                    r = self.walk_pages(r, race)
                r = self.send("click %d %d" % buttons(r)[R_BACK])
                if r.get("scr") != "menu:main":
                    self.log.issue(self.eng, "menu", "Previous screen from race %d gave %s" % (race, r.get("scr")))
            r = self.start_scenario(0)
            if r.get("scr") == "play":
                r = self.send("key esc")
                if r.get("scr") != "gamemenu":
                    self.log.issue(self.eng, "game menu", "Escape gave %s" % r.get("scr"))
                r = self.send("key esc")
                r = self.walk_keys()
                r = self.walk_bars(r)
                r = self.walk_save()
            r = self.walk_big(1024, 768)
            print("larger play screen: %s" % ("minimap, panels, help and command bars answer at 1024x768" if r.get("scr") == "play" else "stopped (%s)" % r.get("scr")), flush=True)
            self.eng.close()
            self.start()
            r = self.walk_setup()
            print("scenario setup: %s" % ("played another slot as another race, saved and loaded" if r.get("scr") == "play" else "stopped (%s)" % r.get("scr")), flush=True)
            self.eng.close()
            for race in range(4):
                self.start()
                r = self.walk_builtin(race)
                print("built-in scenario race %d: %s" % (race, "won, back at the race menu" if r.get("scr") == "menu:race" else "stopped (%s)" % r.get("scr")), flush=True)
                self.eng.close()
            for race in range(4):
                self.start()
                r = self.walk_campaign(race, 7)
                r = self.walk_bars(r) if r.get("scr") == "play" else r
                print("campaign race %d: %s" % (race, "won all 7 missions" if r.get("scr", "").startswith("menu") else "stopped at slot %s (%s)" % (r.get("slot"), r.get("scr"))), flush=True)
                self.eng.close()
            self.start()
            r = self.walk_lose(0)
            print("campaign race 0 lost: %s, slot %s" % (r.get("scr"), r.get("slot")), flush=True)
            self.eng.close()
        except Died as e:
            self.died(str(e))

    # ---- a short tour, recorded ----
    def tour(self):
        """A short path through the menus and one game with a picture at each stop; every command goes
        into tour.cmds, so another build (the V4's) can be given the same and compared picture by picture."""
        os.makedirs(self.out, exist_ok=True)
        n = [0]

        def shot():
            n[0] += 1
            return self.send("shot tour-%02d.png" % n[0])
        try:
            r = self.start(cwd=self.out, record=os.path.join(self.out, "tour.cmds"))
            shot()
            r = self.send("click %d %d" % buttons(r)[1])           # a race's menu
            shot()
            r = self.send("click %d %d" % buttons(r)[R_BACK])
            r = self.start_scenario(0)
            if r.get("scr") != "play":
                self.log.issue(self.eng, "tour", "the scenario did not start (%s)" % r.get("scr"))
                return
            shot()
            r = self.send("key esc")                              # the game menu
            shot()
            r = self.send("key esc")
            r = self.send("key f1")                               # help
            shot()
            r = self.send("key esc")
            own = entries(r.get("own"))
            if own and self.open_bar(own[0][0]):                    # a unit's command bar
                shot()
                self.send("key esc")
            for key in ("right", "down"):                           # scroll a little
                self.send("hold " + key)
                self.send("wait 20")
                self.send("release " + key)
            shot()
            r = self.send("wait 150")
            shot()
            r = self.walk_save()
            shot()
            r = self.send("wait 240")
            shot()
            self.send("quit")
        except Died as e:
            self.died(str(e))
        print("tour: %d pictures, commands in %s" % (n[0], os.path.join(self.out, "tour.cmds")), flush=True)

    # ---- every scenario ----
    def scenarios(self, minutes):
        """each scenario on the list started, then played for MINUTES with the player idle: a
        game that ends that soon, or one where nobody else does anything, is logged."""
        r = self.start()
        b = buttons(self.send("click %d %d" % buttons(r)[0]))
        n = int(self.eng.rep.get("scen", 0))
        self.eng.close()
        for k in range(n):
            try:
                r = self.start()
                r = self.send("click %d %d" % buttons(r)[0])
                for _ in range(k + 1):                    # the highlight down to it, then Enter
                    r = self.send("key down")
                if r.get("pick") != str(k):
                    self.log.issue(self.eng, "menu", "the list highlights %s after %d presses of down" % (r.get("pick"), k + 1))
                r = self.send("key return")              # its setup, then Enter again: play as it stands
                if r.get("scr") != "menu:setup":
                    self.log.issue(self.eng, "menu", "Enter on scenario %d did not open its setup (%s)" % (k, r.get("scr")))
                r = self.send("key return")
                r = self.send("wait 2")
                if r.get("scr") != "play":
                    self.log.issue(self.eng, "scenario", "scenario %d did not start (%s)" % (k, r.get("scr")))
                    self.eng.close()
                    continue
                start, mp = int(r.get("tick", 0)), r.get("map")
                r = self.send("wait %d" % (30 * 30))           # lost this soon, idle: suspicious
                if r.get("scr") == "lost":
                    self.log.issue(self.eng, "scenario", "%s (%s) lost within 30 s, the player idle" % (mp, k), key=("ended", mp))
                if r.get("scr") == "play" and minutes * 60 > 30:
                    r = self.send("wait %d" % ((minutes * 60 - 30) * 30))
                scr = r.get("scr")
                if scr == "won":                            # winning without doing anything: suspicious at any time
                    self.log.issue(self.eng, "scenario", "%s (%s) won within %d minute(s), the player idle" % (mp, k, minutes), key=("ended", mp))
                print("scenario %2d %-22s %s after %d min" % (k, mp, scr, minutes), flush=True)
                self.eng.close()
            except Died as e:
                self.died(str(e))

    # ---- the monkey ----
    def monkey_step(self, r):
        rng, scr = self.rng, r.get("scr", "")
        if scr.startswith("menu"):
            b = buttons(r)
            if b and rng.random() < 0.85:
                k = rng.choice(list(b))
                if scr == "menu:race" and k == 7 and rng.random() < 0.9:
                    k = R_BEGIN                          # Quit game: rarely
                return "click %d %d" % b[k]
            return rng.choice(["key esc", "key return", "key down", "type Bot", "click %d %d" % (rng.randrange(640), rng.randrange(480))])
        if scr.startswith("briefing") or scr in ("won", "lost") or scr.startswith("hall"):
            return rng.choice(["key return", "click %d %d" % (rng.randrange(640), rng.randrange(480)), "key up", "key down"] + (["key esc"] if rng.random() < 0.2 else []))
        if scr in ("gamemenu", "options"):
            return rng.choice(["key esc", "key esc", "click %d %d" % (rng.randrange(140, 500), rng.randrange(90, 400))])
        own, foes, blds = entries(r.get("own")), entries(r.get("foes")), entries(r.get("blds"))
        b, row = bar(r), bar(r, "row")
        x = rng.random()
        if row and x < 0.3:
            k = rng.randrange(len(row[2]))
            return "click %d %d" % (row[0] + k * ICON + ICON // 2, row[1] + ICON // 2)
        if b and x < 0.5:
            k = rng.randrange(len(b[2]))
            return "click %d %d" % (b[0] + k * ICON + ICON // 2, b[1] + ICON // 2)
        if int(r.get("placing", -1)) >= 0 or int(r.get("pending", -1)) >= 0:
            if foes and rng.random() < 0.5:
                f = rng.choice(foes)
                return "click %d %d" % (f[3], f[4])
            return "click %d %d" % (rng.randrange(VIEW[2]), rng.randrange(VIEW[3]))
        y = rng.random()
        if own and y < 0.35:
            u = rng.choice(own)
            return "click %d %d%s" % (u[2], u[3], " R" if rng.random() < 0.5 else "")
        if foes and y < 0.45:
            f = rng.choice(foes)
            return "click %d %d R" % (f[3], f[4])
        if blds and y < 0.55:
            t = rng.choice(blds)
            return "click %d %d%s" % (t[3], t[4], " R" if rng.random() < 0.5 else "")
        if y < 0.7:
            return "click %d %d%s" % (rng.randrange(VIEW[2]), rng.randrange(VIEW[3]), " R" if rng.random() < 0.6 else "")
        if y < 0.75:
            return "drag %d %d %d %d" % (rng.randrange(VIEW[2]), rng.randrange(VIEW[3]), rng.randrange(VIEW[2]), rng.randrange(VIEW[3]))
        if y < 0.8:
            return "click %d %d" % (rng.randrange(MINIMAP[0], MINIMAP[2]), rng.randrange(MINIMAP[1], MINIMAP[3]))
        if y < 0.9:
            return "key " + rng.choice(["left", "right", "up", "down", "esc", "f5", "f8", "return", "a", "s", "b"])
        return "wait %d" % rng.choice([5, 30, 100, 300])

    def monkey(self, steps):
        done = 0
        while done < steps:
            try:
                r = self.start()
                for _ in range(1000):                    # a fresh start every 1000 steps, for variety
                    if done >= steps:
                        break
                    r = self.send(self.monkey_step(r))
                    done += 1
                    if done % 500 == 0:
                        print("monkey: %d steps, screen %s, map %s" % (done, r.get("scr"), r.get("map", "-")), flush=True)
                self.eng.close()
            except Died as e:
                if self.died(str(e)):
                    print("monkey: restarting after a crash at step %d" % done, flush=True)

    # ---- the monkey for War Wind II ----
    def monkey2_maps(self):
        net = sorted(f for f in os.listdir(os.path.join(self.ww, "DATA", "NETWORK")) if f.upper().endswith(".LVL"))
        return ["NETWORK/" + f for f in net] + ["SCENARIO/LEVELS/LEVELS.DAT:%d" % k for k in range(58)]

    def monkey2_step(self, r):
        rng, scr = self.rng, r.get("scr", "")
        rnd = lambda: "click %d %d%s" % (rng.randrange(640), rng.randrange(480), " R" if rng.random() < 0.3 else "")
        if "yes" in r and scr != "play" and rng.random() < 0.8:          # "Start Game?" and the like
            x, y = (int(v) for v in r["yes"].split(":"))
            return "click %d %d" % (x, y)
        if scr == "carry":                                              # War Wind II's Hall of Heroes: its parts, drags between them, Yes and No
            parts = [tuple(int(v) for v in e.split(":")[1:3]) for e in r.get("parts", "").split(";") if e and e.split(":")[0] not in ("9", "34")]   # not Quit or the main menu
            if not parts or rng.random() < 0.05:
                return "key return"
            a_, b_ = rng.choice(parts), rng.choice(parts)
            return rng.choice(["click %d %d" % a_, "click %d %d R" % a_, "drag %d %d %d %d" % (a_ + b_), "click 240 260", "click 322 260",
                               "click 260 280", "click 342 280", rnd()])
        if scr.startswith("menu") or scr.startswith("hall"):
            b = buttons(r) if "btns" in r else {}
            if r.get("go") and rng.random() < 0.5:
                x, y = (int(v) for v in r["go"].split(":"))
                return "click %d %d" % (x, y)
            return rng.choice(["key return", "key esc", rnd()] + ["click %d %d" % b[k] for k in b])
        if scr in ("won", "lost") or scr.startswith("briefing") or scr in ("note", "help"):
            return rng.choice(["key return", "key esc", rnd(), "click 320 300"])
        if scr in ("gamemenu", "options"):
            if scr == "gamemenu" and r.get("ask", "0") == "0" and rng.random() < 0.6:
                line = rng.choice([0, 0, 1, 2, 3, 4, 5, 6, 8, 8])            # the rows: save, load, sound, options, display (ours), restart, goal, back to play
                return "click 304 %d" % (130 + 20 * line)
            return rng.choice(["key esc", "key esc", "key return", "click %d %d" % (rng.randrange(140, 500), rng.randrange(30, 420))])
        own, foes, blds = entries(r.get("own")), entries(r.get("foes")), entries(r.get("blds"))
        b2, btn = entries(r.get("bar")), entries(r.get("btn"))
        if not own and scr == "play" and rng.random() < 0.3:                # nothing of ours in view: go to one of them
            c = self.send("census")
            us = [u for u in entries(c.get("all")) if not (u[7] & 6)]
            if us:
                u = rng.choice(us)
                return "look %d %d" % (u[2], u[3])
        x = rng.random()
        if b2 and x < 0.45:
            c = rng.choice(b2)
            return "click %d %d" % (c[1], c[2])
        if btn and x < 0.6:
            c = rng.choice(btn)
            return "click %d %d" % (c[3], c[4])
        if (int(r.get("placing", -1)) >= 0 or int(r.get("pending", -1)) >= 0) and rng.random() < 0.8:
            if foes and rng.random() < 0.4:
                f = rng.choice(foes)
                return "click %d %d" % (f[3], f[4])
            if own and rng.random() < 0.3:
                u = rng.choice(own)
                return "click %d %d" % (u[2], u[3])
            return "click %d %d" % (rng.randrange(8, 470), rng.randrange(30, 470))
        y = rng.random()
        if own and y < 0.35:
            u = rng.choice(own)
            return "click %d %d%s" % (u[2], u[3], " R" if rng.random() < 0.5 else "")
        if foes and y < 0.45:
            f = rng.choice(foes)
            return "click %d %d R" % (f[3], f[4])
        if blds and y < 0.55:
            t = rng.choice(blds)
            return "click %d %d%s" % (t[3], t[4], " R" if rng.random() < 0.5 else "")
        if y < 0.66:
            return rnd()
        if y < 0.71:
            return "drag %d %d %d %d" % (rng.randrange(8, 470), rng.randrange(30, 470), rng.randrange(8, 470), rng.randrange(30, 470))
        if y < 0.8:
            return "key " + rng.choice(["left", "right", "up", "down", "esc", "f5", "f9", "return", "a", "s", "tab"])
        if y < 0.83:
            return rng.choice(["set quick 1", "set res 30000", "set but 30000", "set inf 9000", "set seen 1", "set quick 0"])
        return "wait %d" % rng.choice([5, 30, 100, 300, 900])

    def monkey2(self, steps):
        done, maps = 0, self.monkey2_maps()
        while done < steps:
            mp = self.rng.choice(maps)
            try:
                r = self.start(after=(mp,))
                for _ in range(800):
                    if done >= steps:
                        break
                    r = self.send(self.monkey2_step(r))
                    done += 1
                    if done % 500 == 0:
                        print("monkey2: %d steps, screen %s, map %s" % (done, r.get("scr"), mp), flush=True)
                self.eng.close()
            except Died as e:
                if self.died("%s (map %s)" % (e, mp)):
                    print("monkey2: restarting after a crash at step %d on %s" % (done, mp), flush=True)


    # ---- record and replay: the same orders must make the same game (engine/order.h) ----
    def replay(self, rounds, steps):
        """a monkey plays a map with --record; the engine replays the record and must find the same game at every sum."""
        ww1 = sorted(f for f in os.listdir(os.path.join(self.args.ww, "Data", "NETWORK")) if f.upper().endswith(".LVL"))
        for k in range(rounds):
            two = k % 2 == 1
            self.ww = self.args.ww2 if two else self.args.ww
            mp = self.rng.choice(self.monkey2_maps() if two else ["NETWORK/" + f for f in ww1] + ["SCENARIO/LEVELS.DAT:%d" % n for n in range(28)])
            path = os.path.join(self.out, "rec%d" % k)
            for f in (path, path + ".sav"):
                if os.path.exists(f):
                    os.remove(f)
            try:
                r = self.start(more=("--record", path), after=(mp,))
                tick = 0
                for _ in range(steps):
                    r = self.send(self.monkey2_step(r) if two else self.monkey_step(r))
                    if r.get("map") != mp:
                        break                            # another map, or the menus: the record has ended
                    tick = int(r.get("tick", 0))
                self.eng.close()
            except Died as e:
                if self.died("%s (recording %s)" % (e, mp)):
                    continue                             # a crash; quitting the game on purpose still leaves the record
            if not os.path.exists(path + ".sav"):
                print("replay %d: %s ended before its first step" % (k, mp), flush=True)
                continue
            try:
                r = self.start(more=("--replay", path))
                for _ in range(2000):
                    if r.get("replay", "on") != "on":
                        break
                    r = self.send("wait 300")
                got = r.get("replay", "?")
                print("replay %d: %s to step %d: %s" % (k, mp, tick, got), flush=True)
                if got != "same":
                    self.log.issue(self.eng, "replay", "the record of %s (%s) replays as: %s\n\n```\n%s\n```" % (mp, path, got, "\n".join(self.eng.lines[-20:])), key=("replay", mp, got))
                self.eng.close()
            except Died as e:
                self.died("%s (replaying %s)" % (e, mp))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("mode", choices=["walk", "monkey", "monkey2", "scenarios", "tour", "replay"])
    ap.add_argument("--minutes", type=int, default=1, help="scenarios: game minutes each")
    ap.add_argument("--ww", default=os.path.join(ROOT, "data-gog", "War Wind"))
    ap.add_argument("--ww2", default=os.path.join(ROOT, "data-gog", "War Wind II - Human Onslaught"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "bot"))
    ap.add_argument("--asan", action="store_true", help="use build/rtsigh-asan (make build/rtsigh-asan)")
    ap.add_argument("--steps", type=int, default=3000)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--rounds", type=int, default=4, help="replay: maps recorded and replayed")
    args = ap.parse_args()
    bot = Bot(args)
    t = time.time()
    if args.mode == "walk":
        bot.walk()
    elif args.mode == "scenarios":
        bot.scenarios(args.minutes)
    elif args.mode == "tour":
        bot.tour()
    elif args.mode == "replay":
        bot.replay(args.rounds, args.steps)
    elif args.mode == "monkey2":
        bot.ww = args.ww2
        bot.monkey2(args.steps)
    else:
        bot.monkey(args.steps)
    print("rtbot %s: %d issue(s) in %.0f s; see %s" % (args.mode, bot.log.n, time.time() - t, os.path.join(args.out, "issues.md")))
    sys.exit(1 if bot.log.n else 0)


if __name__ == "__main__":
    main()
