#!/usr/bin/env python3
"""The fleet: bots that play every scenario with every race and every campaign mission through
the real program (--bot), using every command they can reach, and write down what goes wrong.

  fleet.py [--jobs N] [--minutes M] [--asan] [--size WxH] [--only SPEC,...] [--out DIR]
  fleet.py --one SPEC --out DIR          one game (what the fleet runs for each)

A game is `scen:K:RACE` (scenario K of the list, the player's side as race 0-3) or
`camp:RACE:MISSION` (mission 1-7). In each the bot gives itself resources, influence and quick
work (the bots' `set` command), then goes from unit to unit: opens its command bar, uses every
command on it and on its second rows, and checks that the order has its effect (a building
rises, a unit is trained, hired, moves, a spell costs mana, research finds something). Half way
it pauses, saves, loads and compares everything of the player's. The engine checks its own rules
as it runs (engine/audit.h: squares, references, resources, units that cannot get on).

Out: DIR/<game>/issues.md with a picture for each issue, and DIR/report.md: the issues of all
games together (the same one counted once, with how many games had it), which commands were
used with what result, and the messages orders were refused with."""
import argparse, concurrent.futures, importlib.util, json, os, re, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("rtbot", os.path.join(HERE, "rtbot.py"))
rb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rb)

SQ = 24                                 # a square, pixels (engine/world.h)
HZ = 30                                 # game steps a second
CMD_MOVE, CMD_ATTACK, CMD_STOP, CMD_HIRE, CMD_RESEARCH, CMD_SENDAWAY = 0, 1, 2, 18, 14, 17
CMD_BUILDING, CMD_TRUCK, CMD_SCOUTDRONE, CMD_ATTACKDRONE, CMD_SPELLS, CMD_UPGRADES, CMD_TRAINWARRIOR = 25, 36, 40, 41, 42, 62, 67
VEHICLE, DRONE_ATTACK, DRONE_SCOUT = 80, 86, 87
JOB_TRAIN, JOB_RESEARCH = 3, 4
F_RECRUIT, F_INSIDE, F_ABOARD, F_WALK, F_ATTACK, F_FLY, F_CAST = 1, 2, 4, 8, 16, 32, 64


class Log(rb.Log):
    """the bot's log, also kept as a list for the fleet's report."""
    def __init__(self, out):
        super().__init__(out)
        self.items = []

    def issue(self, eng, kind, text, key=None):
        before = self.n
        super().issue(eng, kind, text, key)
        if self.n > before:
            self.items.append({"kind": kind, "text": text, "pic": "issue%03d.png" % self.n})


class Player(rb.Bot):
    def __init__(self, args):
        super().__init__(args)
        self.log = Log(args.out)
        self.used = {}                  # "unit type:command" -> what came of it
        self.result = {}                # the same, for the report (commands 100 + role: sent into the building of that role)
        self.refused = {}               # message -> how often
        self.tried = {}                 # "unit type:command" -> how often it was refused and tried again
        self.expect = []                # (by tick, what, check(census) -> bool, key)
        self.race = -1
        self.more = ()
        if getattr(args, "size", None):                  # a larger play screen: the view is the screen less the sidebar and bottom bar
            w, h = (int(v) for v in args.size.split("x"))
            self.more = ("--size", args.size)
            rb.VIEW = (0, 0, w - 122, h - 27)

    # ---- starting a game ----
    def begin(self, game):
        kind, a, b = game.split(":")
        a, b = int(a), int(b)
        if kind == "camp":
            self.race = a
            r = self.start(self.more + ("--campaign", "%d:%d" % (a, b)))
            for _ in range(8):                           # the Hall and the briefing, as they stand
                if r.get("scr") == "play":
                    break
                r = self.send("key return")
                r = self.send("wait 3")
            return r
        self.race = b
        r = self.start(self.more)
        r = self.send("click %d %d" % rb.buttons(r)[0])
        for _ in range(a + 1):
            r = self.send("key down")
        r = self.send("key return")
        if r.get("scr") != "menu:setup":
            self.log.issue(self.eng, "menu", "Enter on scenario %d did not open its setup (%s)" % (a, r.get("scr")))
            return r
        me, who, race = self.setup_state(r)
        btn = rb.buttons(r)
        for _ in range(6):                               # the player's side to the race wanted
            if me < 1 or race[me - 1] == b or 320 + me not in btn:
                break
            r = self.send("click %d %d" % btn[320 + me])
            me, who, race = self.setup_state(r)
        if me >= 1 and race[me - 1] != b:
            self.log.issue(self.eng, "setup", "the player's race could not be set to %d (it is %d)" % (b, race[me - 1]))
        r = self.send("click %d %d" % btn[100])
        r = self.send("wait 3")
        return r

    # ---- seeing ----
    def census(self):
        r = self.send("census")
        r["units"] = rb.entries(r.get("all"))
        r["blds"] = rb.entries(r.get("mine"))
        return r

    def unit(self, c, i):
        for u in c["units"]:
            if u[0] == i:
                return u
        return None

    def look(self, sx, sy):
        return self.send("look %d %d" % (sx, sy))

    def screen_of(self, r, sx, sy):
        """where square sx, sy is on the screen now (its middle)."""
        vx, vy = (int(v) for v in r.get("view", "0,0").split(","))
        return sx * SQ + SQ // 2 - vx, sy * SQ + SQ // 2 - vy

    # ---- one command ----
    def note(self, typ, cmd, what):
        self.used["%d:%d" % (typ, cmd)] = what           # what steers the bot: an entry may be taken out for another try
        self.result["%d:%d" % (typ, cmd)] = what         # what the report shows: the last that came of it

    def message(self, r):
        m = r.get("msg", "")
        if m:
            self.refused[m] = self.refused.get(m, 0) + 1
        return m

    def use(self, i, typ, cmd, x, y, depth=0):
        """click the icon at x, y for unit i and follow what it asks for; then note what came of it
        and what is expected to follow."""
        self.send("set msg 0")                           # a message still up is not this order's
        before = self.census()
        me = self.unit(before, i)
        r = self.send("click %d %d" % (x, y))
        r = self.send("wait 2")
        if r.get("scr") != "play":                       # the options panel, the game menu: out again
            self.note(typ, cmd, "screen " + r.get("scr", "?"))
            for _ in range(3):
                if r.get("scr") == "play":
                    break
                r = self.send("key esc")
            return r
        if not rb.changed(before, r):
            self.note(typ, cmd, "nothing")
            self.log.issue(self.eng, "dead command", "command %d on the bar of unit type %d (race %d) did nothing visible" % (cmd, typ, self.race), key=("dead", cmd, typ))
            return r
        tick = int(r.get("tick", 0))
        if int(r.get("placing", -1)) >= 0:               # something to place: near the unit, further out each try
            placed = False
            at = self.screen_of(r, me[2], me[3]) if me else (rb.VIEW[2] // 2, rb.VIEW[3] // 2)
            spots = [(x, y) for y in range(18, rb.VIEW[3] - 12, 30) for x in range(18, rb.VIEW[2] - 12, 30)]
            spots.sort(key=lambda q: (q[0] - at[0]) ** 2 + (q[1] - at[1]) ** 2)   # the nearest first
            gw, gh = (int(v) for v in before.get("size", "64x64").split("x"))
            for dx, dy in ((0, 0), (18, 0), (-18, 0), (0, 16), (0, -16), (18, 16), (-18, -16), (18, -16), (-18, 16)):   # this view, then those round it
                if (dx or dy) and me:
                    r = self.look(min(max(me[2] + dx, 0), gw - 1), min(max(me[3] + dy, 0), gh - 1))
                for px, py in spots:
                    r = self.send("click %d %d" % (px, py))
                    if int(r.get("placing", -1)) < 0:
                        placed = True
                        break
                if placed or not me:
                    break
            m = self.message(r)
            if not placed:
                r = self.send("key esc")
                self.note(typ, cmd, "no place found" + (" (%s)" % m if m else ""))
                return r
            self.note(typ, cmd, "placed")
            if CMD_BUILDING <= cmd < CMD_BUILDING + 6:
                kind, n0 = self.race * 6 + cmd - CMD_BUILDING, len(before["blds"])
                now = self.unit(self.census(), i)
                if now and not now[7] & F_WALK and len(self.census()["blds"]) == n0:
                    self.note(typ, cmd, "placed, the unit does not go")   # it is there already and waits for others to step off, or it is not this unit's to build
                else:
                    noway = []

                    def rose(c, n0=n0):
                        if "No way" in c.get("msg", ""):     # across water or forest (the bot places anywhere open): the engine drops the plan
                            noway.append(1)
                        return bool(noway) or len(c["blds"]) > n0
                    self.settle("a building of type %d placed by unit type %d, which set off for it, rises" % (kind, typ), 150, rose, ("rise", self.race, cmd))
                    if noway:
                        self.note(typ, cmd, "placed, no way there")
            elif CMD_TRUCK <= cmd < CMD_TRUCK + 3:
                v, n0 = VEHICLE + cmd - CMD_TRUCK, sum(1 for u in before["units"] if u[1] == VEHICLE + cmd - CMD_TRUCK)
                self.settle("a vehicle of type %d placed by unit type %d is made" % (v, typ), 150,
                                    lambda c, v=v, n0=n0: sum(1 for u in c["units"] if u[1] == v) > n0, ("vehicle", self.race, cmd))
            return r
        if int(r.get("pending", -1)) >= 0:               # a target to choose
            foes = rb.entries(r.get("foes"))
            at = self.screen_of(r, me[2], me[3]) if me else None
            if cmd == CMD_MOVE and at:
                tx = min(max(at[0] + (4 * SQ if at[0] < rb.VIEW[2] // 2 else -4 * SQ), 12), rb.VIEW[2] - 12)
                r = self.send("click %d %d" % (tx, at[1]))
            elif foes and cmd != CMD_MOVE:
                r = self.send("click %d %d" % (foes[0][3], foes[0][4]))
            elif at:
                r = self.send("click %d %d" % at)
            else:
                r = self.send("key esc")
            r = self.send("wait 2")
            if int(r.get("pending", -1)) >= 0:
                r = self.send("key esc")
                self.note(typ, cmd, "target refused" + (" (%s)" % self.message(r) if r.get("msg") else ""))
                return r
            m = self.message(r)
            self.note(typ, cmd, "said: " + m if m else "target given")
            if cmd == CMD_MOVE and me and not m:
                now = self.unit(self.census(), i)
                if now and now[7] & F_WALK:              # it found a way: then it must get going
                    self.settle("unit type %d ordered to move, with a way found, leaves its square" % typ, 20,
                                        lambda c, i=i, sx=me[2], sy=me[3]: (lambda u: u is None or u[2] != sx or u[3] != sy or u[7] & (F_INSIDE | F_ABOARD))(self.unit(c, i)), ("move", typ))
            if CMD_SPELLS <= cmd < CMD_SPELLS + 20 and me and not m:   # on a target the spell is not for, nothing happens and nothing is said (WW.EXE's handlers): noted, not an issue
                c, end = self.census(), tick + 30 * HZ
                while c.get("scr") == "play" and int(c.get("tick", 0)) < end and (self.unit(c, i) or me)[6] >= me[6] and not c.get("msg") and self.unit(c, i):
                    self.send("wait %d" % (2 * HZ))
                    c = self.census()
                u = self.unit(c, i)
                self.note(typ, cmd, "cast" if not u or u[6] < me[6] else "said: " + self.message(c) if c.get("msg") else "cast, nothing came of it")
            return r
        if depth == 0 and r.get("row"):                  # a second row: each of its commands
            for c in list(rb.bar(r, "row")[2]):
                if not r.get("row"):                     # open it again from the bar
                    b = self.open_bar(i)
                    if not b or cmd not in b[2]:
                        break
                    r = self.send("click %d %d" % (b[0] + b[2].index(cmd) * rb.ICON + rb.ICON // 2, b[1] + rb.ICON // 2))
                    if not r.get("row"):
                        break
                row = rb.bar(r, "row")
                if c not in row[2]:
                    continue
                r = self.use(i, typ, c, row[0] + row[2].index(c) * rb.ICON + rb.ICON // 2, row[1] + rb.ICON // 2, 1)
                if r.get("scr") != "play":
                    return r
            self.note(typ, cmd, "row")
            return r
        m = self.message(r)                              # done at once, or refused with a message
        self.note(typ, cmd, "said: " + m if m else "done")
        if m:
            return r
        if cmd == CMD_HIRE and me and me[7] & F_RECRUIT:
            self.settle("a recruit of type %d hired is no longer a recruit" % typ, 5,
                                lambda c, i=i: (lambda u: u is None or not u[7] & F_RECRUIT)(self.unit(c, i)), ("hire", self.race))
        if CMD_TRAINWARRIOR <= cmd < CMD_TRAINWARRIOR + 4 and me:
            self.settle("unit type %d sent to train (command %d) becomes another unit" % (typ, cmd), 150,
                                lambda c, i=i, t=typ: (lambda u: u is None or u[1] != t)(self.unit(c, i)), ("train", self.race, cmd))
        if cmd == CMD_RESEARCH and me:
            self.settle("unit type %d sent to research finds something" % typ, 150,
                                lambda c, d=before.get("disc"): c.get("disc") != d, ("research", self.race, typ))
        if cmd in (CMD_SCOUTDRONE, CMD_ATTACKDRONE):
            v = DRONE_SCOUT if cmd == CMD_SCOUTDRONE else DRONE_ATTACK
            n0 = sum(1 for u in before["units"] if u[1] == v)
            self.settle("a drone of type %d ordered by unit type %d is made" % (v, typ), 150,
                                lambda c, v=v, n0=n0: sum(1 for u in c["units"] if u[1] == v) > n0, ("drone", self.race, cmd))
        return r

    def settle(self, what, seconds, ok, key):
        """the unit is left alone until what its order should bring has come; an issue if it has
        not within `seconds` of game time."""
        c = self.census()
        end = int(c.get("tick", 0)) + seconds * HZ
        while c.get("scr") == "play" and not ok(c):
            if int(c.get("tick", 0)) >= end:
                self.log.issue(self.eng, "no effect", "%s: not within %d s (race %d)" % (what, seconds, self.race), key=key)
                return False
            self.send("wait %d" % (2 * HZ))
            c = self.census()
        return True

    def enter(self, c, entered):
        """a unit of a kind that has not been there goes into one of the player's research buildings
        (roles 3-5), where the research, upgrade and treatment commands are; True if one was sent."""
        for b in c["blds"]:
            if b[1] >= 24 or b[1] % 6 < 3:
                continue
            for u in c["units"]:
                if not 12 <= u[1] < 52 or (u[1], b[1]) in entered or u[7] & (F_RECRUIT | F_ABOARD | F_FLY | F_INSIDE | F_WALK):
                    continue
                entered.add((u[1], b[1]))
                r = self.look(u[2], u[3])
                if r.get("bar") or int(r.get("pending", -1)) >= 0 or int(r.get("placing", -1)) >= 0:
                    self.send("key esc")
                at = self.where(u[0])
                if not at:
                    return True
                r = self.send("click %d %d" % at)
                if not r.get("selu", "").startswith("%d:" % u[0]) or r.get("sel") != "1":
                    return True
                r = self.look(b[2] + 1, b[3] + 1)
                self.send("click %d %d R" % self.screen_of(r, b[2] + 1, b[3] + 1))
                v = None
                for k in range(20):
                    self.send("wait %d" % (2 * HZ))
                    v = self.unit(self.census(), u[0])
                    if not v or v[7] & F_INSIDE or (k > 2 and not v[7] & F_WALK):
                        break
                self.result["%d:%d" % (u[1], 100 + b[1] % 6)] = "inside" if v and v[7] & F_INSIDE else "did not get in"
                return True
        return False

    def due(self, c):
        """what was expected by now and has not happened is an issue."""
        tick, left = int(c.get("tick", 0)), []
        for by, what, ok, key in self.expect:
            if ok(c):
                continue
            if tick >= by:
                self.log.issue(self.eng, "no effect", "%s: it did not (race %d)" % (what, self.race), key=key)
            else:
                left.append((by, what, ok, key))
        self.expect = left

    def round_trip(self):
        """paused: save, load, and everything of the player's is as it was."""
        r = self.send("key tab")
        if r.get("paused") != "1":
            r = self.send("key tab")
        a = self.census()
        self.send("key f5")
        self.send("key f8")
        self.send("set pause 1")                         # the loaded game runs: held before its first step
        b = self.census()
        for k in ("all", "mine", "res", "inf", "disc", "pop", "tick", "me", "map"):
            if a.get(k) != b.get(k):
                x, y = a.get(k, ""), b.get(k, "")
                d = next((j for j in range(min(len(x), len(y))) if x[j] != y[j]), min(len(x), len(y)))
                self.log.issue(self.eng, "save and load", "after saving and loading, %s differs: ...%s -> ...%s" % (k, x[max(0, d - 30):d + 40], y[max(0, d - 30):d + 40]), key=("save", k))
        if b.get("paused") == "1":
            self.send("key tab")
        return self.eng.rep

    # ---- a game ----
    def play(self, game, minutes):
        result = {"game": game, "end": "?", "ticks": 0}
        try:
            r = self.begin(game)
            if r.get("scr") != "play":
                self.log.issue(self.eng, "start", "%s did not start (%s)" % (game, r.get("scr")))
                result["end"] = "no start"
                return result
            for s in ("res 60000", "inf 5000", "quick 1", "inn 1", "seen 1"):
                self.send("set " + s)
            t0 = int(r.get("tick", 0))
            end, half, saved, opened, idle, have, entered = t0 + minutes * 60 * HZ, t0 + minutes * 30 * HZ, False, {}, 0, None, set()
            while True:
                c = self.census()
                tick = int(c.get("tick", 0))
                if c.get("scr") != "play" or tick >= end:
                    break
                self.due(c)
                now = (frozenset(b[1] for b in c["blds"]), frozenset(u[1] for u in c["units"]), c.get("disc"))
                if now != have:                          # a new building, kind of unit or discovery: what was refused before may go now
                    have, opened = now, {}
                    for k in [k for k, v in self.used.items() if v.startswith(("said", "no place", "placed, "))]:
                        self.tried[k] = self.tried.get(k, 0) + 1
                        if self.tried[k] < 4:
                            del self.used[k]
                if tick >= half and not saved:
                    saved = True
                    self.round_trip()
                    self.send("set disc 1")              # the second half: everything researched, so every command shows
                    self.send("set res 60000")
                    opened, entered = {}, set()
                    continue
                todo = None
                for u in c["units"]:                     # a unit of a kind with commands still to use (recruits are their own kind); three goes each
                    k = (u[1], u[7] & (F_RECRUIT | F_INSIDE))
                    if opened.get(k, 0) < 3 and not u[7] & (F_ABOARD | F_FLY):
                        todo = u
                        break
                if not todo:
                    if self.enter(c, entered):
                        continue
                    self.send("set res 60000")
                    self.send("set inf 5000")
                    idle += 1
                    self.send("wait %d" % (5 * HZ))
                    if idle % 12 == 0:                   # a minute on: kinds may have new commands
                        opened = {}
                    continue
                i, typ = todo[0], todo[1]
                kind = (typ, todo[7] & (F_RECRUIT | F_INSIDE))
                opened[kind] = opened.get(kind, 0) + 1
                for _ in range(6):                       # on its way somewhere: let it arrive
                    u = self.unit(self.census(), i)
                    if not u or not u[7] & F_WALK:
                        break
                    self.send("wait %d" % (3 * HZ))
                todo = self.unit(self.census(), i) or todo
                self.look(todo[2], todo[3])
                b = self.open_bar(i)
                if not b:
                    r = self.eng.rep
                    at = self.where(i)
                    near = at and any(abs(f[3] - at[0]) < 40 and abs(f[4] - at[1]) < 40 for f in rb.entries(r.get("foes")))   # another side's unit drawn over it takes the click, as an attack: a person clicks where the unit shows
                    if r.get("scr") == "play" and typ >= 12 and at and not near and r.get("selu", "").startswith("%d:" % i) and not todo[7] & (F_RECRUIT | F_INSIDE):
                        self.log.issue(self.eng, "bar", "right-click on own unit type %d (race %d) opened no bar" % (typ, self.race), key=("nobar", typ))
                    if r.get("scr") != "play":
                        self.send("key esc")
                    continue
                if all("%d:%d" % (typ, cmd) in self.used or cmd == CMD_SENDAWAY for cmd in b[2]):
                    opened[kind] = 3                     # every command of this kind has had its turn
                    continue
                for cmd in sorted(b[2], key=lambda q: (q in (CMD_ATTACK, CMD_MOVE), q == CMD_MOVE)):   # the orders that send it away last
                    if "%d:%d" % (typ, cmd) in self.used:
                        continue
                    if cmd == CMD_SENDAWAY:              # would send the recruit off before Hire is tried
                        continue
                    self.look(*((lambda u: (u[2], u[3]) if u else (todo[2], todo[3]))(self.unit(self.census(), i))))
                    b2 = self.open_bar(i)
                    if not b2 or cmd not in b2[2]:
                        continue
                    r = self.use(i, typ, cmd, b2[0] + b2[2].index(cmd) * rb.ICON + rb.ICON // 2, b2[1] + rb.ICON // 2)
                    if r.get("scr") != "play":
                        r = self.send("key esc")
                    if self.eng.rep.get("scr") != "play":
                        break
                if self.eng.rep.get("bar") or int(self.eng.rep.get("pending", -1)) >= 0 or int(self.eng.rep.get("placing", -1)) >= 0:
                    self.send("key esc")
                self.send("wait %d" % (2 * HZ))
            c = self.census() if self.eng.rep.get("scr") == "play" else self.eng.rep
            if c.get("scr") == "play":
                self.due(dict(c, tick=str(10 ** 9)))     # the game is over: what is still owed never came
            result["end"], result["ticks"] = self.eng.rep.get("scr", "?"), int(self.eng.rep.get("tick", 0)) - t0
            self.eng.close()
        except rb.Died as e:                             # False: the bot left by the game's own Quit
            result["end"] = "died: " + str(e) if self.died(str(e)) else "quit"
        result.update(used=self.result, refused=self.refused, issues=self.log.items, race=self.race)
        return result


def one(args):
    args.seed = sum(ord(ch) for ch in args.one)
    p = Player(args)
    res = p.play(args.one, args.minutes)
    with open(os.path.join(args.out, "result.json"), "w") as f:
        json.dump(res, f)
    print("%-12s %-10s %4d s played, %d issue(s)" % (args.one, res["end"][:10], res["ticks"] // HZ, len(res.get("issues", []))), flush=True)


def norm(text):
    """an issue's words with its numbers of the moment taken out, so the same one in two games counts once."""
    t = re.sub(r"\((?:NETWORK|SCENARIO)[^)]*\)", "", text.splitlines()[0])
    t = re.sub(r"\bunit \d+", "unit #", t)
    t = re.sub(r"\b\d+,\d+\b", "#,#", t)
    t = re.sub(r"for \d+ s", "for # s", t)
    t = re.sub(r"path of \d+", "path of #", t)
    return t.strip()


def fleet(args):
    os.makedirs(args.out, exist_ok=True)
    if args.only:
        games = args.only.split(",")
    else:
        probe = rb.Bot(argparse.Namespace(asan=args.asan, ww=args.ww, out=os.path.join(args.out, "probe"), seed=1))
        r = probe.start()
        r = probe.send("click %d %d" % rb.buttons(r)[0])
        n = int(r.get("scen", 0))
        probe.eng.close()
        games = ["scen:%d:%d" % (k, race) for k in range(n) for race in range(4)] + ["camp:%d:%d" % (race, m) for race in range(4) for m in range(1, 8)]
    t0 = time.time()

    def run(game):
        out = os.path.join(args.out, game.replace(":", "-"))
        cmd = [sys.executable, "-I", os.path.abspath(__file__), "--one", game, "--out", out, "--minutes", str(args.minutes), "--ww", args.ww] + (["--asan"] if args.asan else []) + (["--size", args.size] if args.size else [])
        try:
            p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=args.minutes * 240 + 600)
            tail = p.stdout.strip().splitlines()[-1] if p.stdout.strip() else "(no output)"
        except subprocess.TimeoutExpired:
            tail = "%-12s timed out" % game
        print(tail, flush=True)
        try:
            return json.load(open(os.path.join(out, "result.json")))
        except (OSError, ValueError):
            return {"game": game, "end": "no result", "ticks": 0, "used": {}, "refused": {}, "race": -1,
                    "issues": [{"kind": "bot", "text": "the bot for %s gave no result: %s" % (game, tail), "pic": None}]}

    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as ex:
        results = list(ex.map(run, games))
    groups, used, refused, ends = {}, {}, {}, {}
    for res in results:
        ends[res["end"].split(":")[0]] = ends.get(res["end"].split(":")[0], 0) + 1
        for it in res.get("issues", []):
            g = groups.setdefault((it["kind"], norm(it["text"])), {"games": [], "first": it, "dir": res["game"].replace(":", "-")})
            g["games"].append(res["game"])
        for k, v in res.get("used", {}).items():
            typ, cmd = k.split(":")
            d = used.setdefault((res.get("race", -1), int(typ), int(cmd)), {})
            w = v.split(":")[0].split(" (")[0]
            d[w] = d.get(w, 0) + 1
        for m, n in res.get("refused", {}).items():
            refused[m] = refused.get(m, 0) + n
    with open(os.path.join(args.out, "report.md"), "w") as f:
        f.write("# Fleet report\n\n%d games, %d minutes each%s, %.0f s. Ended: %s.\n\n" % (
            len(results), args.minutes, " (sanitizer build)" if args.asan else "", time.time() - t0, ", ".join("%s %d" % kv for kv in sorted(ends.items()))))
        f.write("## Issues (%d kinds)\n\n" % len(groups))
        for (kind, text), g in sorted(groups.items(), key=lambda kv: (-len(kv[1]["games"]), kv[0])):
            f.write("- **%s** x%d: %s\n  - games: %s%s\n  - first: `%s`%s\n" % (
                kind, len(g["games"]), text, ", ".join(g["games"][:6]), " ..." if len(g["games"]) > 6 else "",
                g["first"]["text"].splitlines()[0][:300], ", picture %s/%s" % (g["dir"], g["first"]["pic"]) if g["first"].get("pic") else ""))
        f.write("\n## Messages orders were answered with\n\n")
        for m, n in sorted(refused.items(), key=lambda kv: -kv[1]):
            f.write("- x%d %s\n" % (n, m))
        f.write("\n## Commands used (race, unit type, command: results)\n\n")
        for (race, typ, cmd), d in sorted(used.items()):
            f.write("- race %d type %d command %d: %s\n" % (race, typ, cmd, ", ".join("%s x%d" % kv for kv in sorted(d.items()))))
    print("fleet: %d games, %d kinds of issue in %.0f s; see %s" % (len(results), len(groups), time.time() - t0, os.path.join(args.out, "report.md")))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--one", help="play this one game")
    ap.add_argument("--only", help="the fleet plays only these games (comma between)")
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) // 2))
    ap.add_argument("--minutes", type=int, default=20, help="game minutes each")
    ap.add_argument("--ww", default=os.path.join(rb.ROOT, "data-gog", "War Wind"))
    ap.add_argument("--out", default=os.path.join(rb.ROOT, "out", "fleet"))
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--size", help="WxH: play on a larger screen")
    ap.add_argument("--seed", type=int, default=1)
    args = ap.parse_args()
    if args.one:
        one(args)
    else:
        fleet(args)


if __name__ == "__main__":
    main()
