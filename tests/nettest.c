/* nettest DIR MAP [STEPS] [SLOW]: network play without a screen (engine/net.h). A host and a
 * machine that joins it, in one program over this computer's own network: each runs its own copy
 * of the map, players 1 and 2 are the two persons, the computer plays the rest, and each person
 * gives random orders. The joining machine runs one step in SLOW frames (default 2), so the host
 * has to wait for it. At the end both games must be the same (orderSum), and no sum must have
 * differed on the way. Then the same is checked once more with one order changed on the joining
 * machine only, which must be found out. Last, a third machine joins as player 3 and leaves a third
 * of the way in: the host gives its side to the computer (ORD_HANDOVER), and the two machines left
 * must still end as the same game, with the computer playing player 3 on both. */
#define _POSIX_C_SOURCE 200809L
#include "../engine/sim.h"
#include "../engine/ai.h"
#include "../engine/net.h"
#include "../engine/order.h"
#include "../engine/scenario.h"
#include "../engine/ww2exe.h"
#include "../engine/world.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct { World w; Sim s; Ai ai; Net net; uint32_t rng; int player; } Machine;

static unsigned rnd(uint32_t *r) { *r = *r * 1103515245u + 12345u; return *r >> 8; }

static int start(Machine *m, const char *dir, const char *map, int player, int persons)
{
	char err[256], exe[1024] = "";
	Scenario sc; int type[9] = { 0 }, p, found;
	memset(&m->w, 0, sizeof m->w);
	if (worldLoad(&m->w, dir, map, err, sizeof err)) { printf("nettest: %s: %s\n", map, err); return -1; }
	if (m->w.game == 2) { if (ww2ExeFind(dir, exe, sizeof exe)) exe[0] = 0; }
	else snprintf(exe, sizeof exe, "%s/WW.EXE", dir);
	found = m->w.game == 1 && scenarioFind(dir, map, &sc);
	if (found) { worldRaceSwap(&m->w, exe, sc.race); for (p = 1; p <= 8; p++) if (!sc.type[p] && p > persons) worldDropPlayer(&m->w, exe, p); }
	if (simInit(&m->s, &m->w, exe[0] ? exe : NULL)) { printf("nettest: the simulation would not start\n"); return -1; }
	for (p = 1; p <= 8; p++) { m->s.resources[p] = found ? sc.resources[p] : 4000; m->s.influence[p] = found ? sc.influence[p] : 0; type[p] = p <= persons ? 1 : 2; }
	m->s.human = 1; m->s.humans = 0;
	for (p = 1; p <= persons; p++) m->s.humans |= (uint16_t)(1u << p);
	if (aiInit(&m->ai, &m->s, -1, type, NULL, NULL)) { printf("nettest: the computer players would not start\n"); return -1; }
	m->player = player; m->rng = 777u * (uint32_t)player;
	return 0;
}

static int randomOrder(Machine *m)
{
	Order o; int i, n = 0, pick[ORDER_UNITS];
	if (rnd(&m->rng) % 40) return 0;                    /* now and then */
	memset(&o, 0, sizeof o);
	o.player = (uint8_t)m->player; o.tick = m->s.tick;
	for (i = 0; i < m->s.nUnit && n < ORDER_UNITS; i++) if (m->s.unit[i].owner == m->player && simAlive(&m->s.unit[i])) pick[n++] = i;
	if (!n) return 0;
	for (i = 0; i < n; i++) if (rnd(&m->rng) % 3 == 0) o.unit[o.n++] = (uint16_t)pick[i];
	if (!o.n) o.unit[o.n++] = (uint16_t)pick[rnd(&m->rng) % (unsigned)n];
	switch (rnd(&m->rng) % 4) {
	case 0: o.op = ORD_MOVE; o.a[0] = (int32_t)(rnd(&m->rng) % (unsigned)m->w.gw); o.a[1] = (int32_t)(rnd(&m->rng) % (unsigned)m->w.gh); break;
	case 1: o.op = ORD_GROUND; o.a[0] = (int32_t)(rnd(&m->rng) % (unsigned)m->w.gw); o.a[1] = (int32_t)(rnd(&m->rng) % (unsigned)m->w.gh); o.a[2] = GROUND_EXPLORED | (m->w.game == 2 ? GROUND_TWO : 0); break;
	case 2: { int t = (int)(rnd(&m->rng) % (unsigned)m->s.nUnit); if (!simAlive(&m->s.unit[t]) || m->s.unit[t].owner == m->player) return 0; o.op = ORD_ATTACK; o.a[0] = t; break; }
	default: o.op = ORD_STOP; break;
	}
	netGive(&m->net, &o);
	return 1;
}

/* One frame of a machine: what came, the host's grants, then at most `steps` steps. */
static void frame(Machine *m, int steps, int *gave)
{
	Order o;
	netPoll(&m->net);
	if (m->net.state != NET_PLAYING) return;
	*gave += randomOrder(m);
	if (m->net.role == NET_HOST) netAdvance(&m->net, m->s.tick);
	while (steps-- > 0 && netMayStep(&m->net, m->s.tick)) {
		while (netTake(&m->net, m->s.tick, &o))
			if (orderApply(&m->s, &o, 0, NULL) == 0 && o.op == ORD_HANDOVER) aiTakeOver(&m->ai, &m->s, o.a[0]);   /* as main.c's applyCome */
		aiStep(&m->ai, &m->s);
		simStep(&m->s);
		netStepped(&m->net, m->s.tick, orderSum(&m->s));
	}
}

static Machine host, guest;

static void nap(long us) { struct timespec t = { 0, us * 1000 }; nanosleep(&t, NULL); }

/* A guest, in its own process (two games in one process would share the sim's caches): joins,
 * takes slot `player`, plays to `steps` (or until the game is stopped, or to `leave` if not 0, where
 * it leaves) and writes its step, its sum, its state, whether the computer plays player 3 and the
 * persons' bits to fd. */
static int guestRun(const char *dir, const char *map, uint32_t steps, int slow, int port, int spoil, int fd, int player, int persons, uint32_t leave)
{
	char line[96]; int gave = 0; uint32_t f;
	if (start(&guest, dir, map, player, persons)) return 2;
	if (netJoin(&guest.net, "127.0.0.1", port, "Guest")) { printf("nettest: joining: %s\n", guest.net.error); return 2; }
	for (f = 0; f < 20000 && !guest.net.started && guest.net.state == NET_LOBBY; f++) {
		netPoll(&guest.net);
		if (guest.net.me > 0 && guest.net.changed) { guest.net.changed = 0; if (netSlotOf(&guest.net, guest.net.me) != player) netAskSlot(&guest.net, player); }
		nap(500);
	}
	if (!guest.net.started || netCheckData(&guest.net, 1234)) { printf("nettest: the guest did not start (%s)\n", guest.net.error); return 1; }
	for (f = 0; guest.s.tick < steps && guest.net.state == NET_PLAYING && f < 2000000; f++) {
		uint32_t left = steps - guest.s.tick, n = 1 + (uint32_t)netBehind(&guest.net, guest.s.tick) / 4;
		if (spoil && guest.s.tick >= steps / 3) { guest.s.unit[0].hp ^= 1; spoil = 0; }   /* one machine's game made to differ */
		if (leave && guest.s.tick >= leave) { netLeave(&guest.net); return 0; }   /* this machine goes */
		frame(&guest, f % (uint32_t)slow == 0 ? (int)(n < left ? n : left) : 0, &gave);
		nap(100);
	}
	for (f = 0; f < 200; f++) { netPoll(&guest.net); nap(1000); }   /* a stop from the host, if one is coming */
	snprintf(line, sizeof line, "%u %u %d %d %u\n", guest.s.tick, orderSum(&guest.s), guest.net.state, guest.ai.on[3], (unsigned)guest.s.humans);
	if (write(fd, line, strlen(line)) < 0) return 2;
	netLeave(&guest.net);
	return 0;
}

/* mode 0 two persons; 1 one game spoiled; 2 a third person who leaves (the handover). */
static int run(const char *dir, const char *map, uint32_t steps, int slow, int port, int mode)
{
	NetSetup set; int k, gave = 0, fds[2], status, spoil = mode == 1, persons = mode == 2 ? 3 : 2, gai = 0; uint32_t f, gt = 0, gs = 0, gh = 0; int gstate = -1;
	char buf[96]; pid_t pid, pid3 = 0; ssize_t got;
	clock_t t0 = clock();
	if (start(&host, dir, map, 1, persons)) return 2;
	memset(&set, 0, sizeof set);
	set.game = (uint8_t)host.w.game; snprintf(set.map, sizeof set.map, "%s", map);
	for (k = 1; k <= 8; k++) set.who[k] = NET_COMPUTER;
	set.who[1] = NET_MACHINE + 0;
	if (netHost(&host.net, port, "Host", &set)) { printf("nettest: hosting: %s\n", host.net.error); return 2; }
	if (pipe(fds)) return 2;
	fflush(stdout);
	if ((pid = fork()) == 0) { close(fds[0]); _exit(guestRun(dir, map, steps, slow, port, spoil, fds[1], 2, persons, 0)); }
	for (f = 0; f < 20000 && host.net.setup.who[2] < NET_MACHINE + 1; f++) { netPoll(&host.net); nap(500); }   /* the lobby: the guest takes slot 2 */
	if (mode == 2 && (pid3 = fork()) == 0) { close(fds[0]); _exit(guestRun(dir, map, steps, slow, port, 0, fds[1], 3, persons, steps / 3)); }
	close(fds[1]);
	for (f = 0; f < 20000 && mode == 2 && host.net.setup.who[3] < NET_MACHINE + 1; f++) { netPoll(&host.net); nap(500); }   /* and the third, slot 3 */
	if (host.net.setup.who[2] < NET_MACHINE + 1 || (mode == 2 && host.net.setup.who[3] < NET_MACHINE + 1)) {
		printf("nettest: the guests did not take their slots\n"); kill(pid, SIGKILL); waitpid(pid, &status, 0); if (pid3 > 0) { kill(pid3, SIGKILL); waitpid(pid3, &status, 0); } return 1;
	}
	netStart(&host.net, 1234);
	fcntl(fds[0], F_SETFL, O_NONBLOCK);
	for (f = 0; f < 4000000; f++) {
		frame(&host, host.s.tick < steps ? 1 : 0, &gave);
		if ((got = read(fds[0], buf, sizeof buf - 1)) > 0) { buf[got] = 0; sscanf(buf, "%u %u %d %d %u", &gt, &gs, &gstate, &gai, &gh); break; }
		if (waitpid(pid, &status, WNOHANG) == pid) { pid = 0; if ((got = read(fds[0], buf, sizeof buf - 1)) > 0) { buf[got] = 0; sscanf(buf, "%u %u %d %d %u", &gt, &gs, &gstate, &gai, &gh); } break; }
		nap(100);
	}
	for (f = 0; f < 200 && host.s.tick < gt; f++) { frame(&host, 1, &gave); nap(100); }
	if (pid > 0) waitpid(pid, &status, 0);
	if (pid3 > 0) waitpid(pid3, &status, 0);
	close(fds[0]);
	printf("nettest %s%s: host at step %u, guest at %u, %d orders given by the host\n", map, spoil ? " (one game spoiled)" : mode == 2 ? " (a third machine leaves a third of the way in)" : "", host.s.tick, gt, gave);
	if (spoil) {
		int found = host.net.state == NET_OVER;
		printf("  %s%s\n", found ? "found out: " : "NOT found out", found ? host.net.error : "");
		netLeave(&host.net);
		return found ? 0 : 1;
	}
	if (host.net.state != NET_PLAYING || gstate != NET_PLAYING) { printf("  FAIL: %s (guest state %d)\n", host.net.error, gstate); netLeave(&host.net); return 1; }
	{
		uint32_t a = orderSum(&host.s);
		int same = a == gs && host.s.tick == gt, took = 1;
		printf("  sums %08lx %08lx: %s (%.1f s)\n", (unsigned long)a, (unsigned long)gs, same ? "the same game" : "FAIL: not the same game", (double)(clock() - t0) / CLOCKS_PER_SEC);
		if (mode == 2) {
			const Ai *ai = &host.ai; const Ai2 *t = &ai->two;
			int did = host.w.game == 2 ? t->hires[3] + t->trains[3] + t->builds[3] + t->gathers[3] + t->outings[3] + t->explores[3]
			                           : ai->builds[3] + ai->hires[3] + ai->trains[3] + ai->waves[3] + ai->repairs[3] + ai->researches[3];
			printf("  the computer's doings for player 3 since: %d\n", did);
			took = host.ai.on[3] && gai && !(host.s.humans >> 3 & 1) && gh == host.s.humans && did > 0;
			printf("  %s (host: computer %d, persons %x; guest: computer %d, persons %x)\n", took ? "the computer plays player 3 on both" : "FAIL: player 3 was not handed over on both",
			       host.ai.on[3], (unsigned)host.s.humans, gai, gh);
		}
		netLeave(&host.net);
		return same && took ? 0 : 1;
	}
}

int main(int argc, char **argv)
{
	uint32_t steps = argc > 3 ? (uint32_t)atoi(argv[3]) : 3000;
	int slow = argc > 4 ? atoi(argv[4]) : 2, port = 47200 + (int)(time(NULL) % 500), r;
	if (argc < 3) { fprintf(stderr, "usage: nettest DIR MAP [STEPS] [SLOW]\n"); return 2; }
	if (slow < 1) slow = 1;
	r = run(argv[1], argv[2], steps, slow, port, 0);
	if (!r) r = run(argv[1], argv[2], steps, slow, port + 1, 1);
	if (!r) r = run(argv[1], argv[2], steps, slow, port + 2, 2);
	return r;
}
