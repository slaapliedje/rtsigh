/* Network play: the lobby and lockstep over TCP (ours; net.h, docs/network.md).
 *
 * Every message: two bytes of length (low first; the kind byte and what follows), a kind byte,
 * then its data, numbers little-endian.
 *   'H' hello      a machine to the host: the protocol's version (4), its player's name (16)
 *   'W' welcome    the host to a machine: its number (1)
 *   'R' refused    the host to a machine: why (text)
 *   'L' set-up     the host to all: NetSetup (game 1, map 64, tag 16, who 9, race 9, names 8 x 16, data 4)
 *   'A' ask        a machine to the host: the slot it wants (1)
 *   'G' go         the host to all: the game begins (the last set-up's data sum is the one to have)
 *   'O' order      a machine to the host: orderPack's bytes
 *   'T' turn       the host to all: steps below (4) are granted; then a count (2) and that many
 *                  orders, each a length (2) and orderPack's bytes, the step each applies at in it
 *   'K' step       a machine to the host: the step it has reached (4)
 *   'S' sum        a machine to the host: a step (4) and orderSum then (4)
 *   'X' stop       the host to all: the game is over, and why (text)
 *   'M' message    the host to all: something to show (text) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "net.h"
#include "../platform/net.h"

#define NET_VERSION 1
#define MSG_MAX (8 + 2 + 64 * ORDER_WIRE_MAX)

static void put16(uint8_t *b, int v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *b, uint32_t v) { int k; for (k = 0; k < 4; k++) b[k] = (uint8_t)(v >> 8 * k); }
static int get16(const uint8_t *b) { return b[0] | b[1] << 8; }
static uint32_t get32(const uint8_t *b) { return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }

static void dropPeer(Net *n, int m, const char *why);

static void sendTo(Net *n, int m, int kind, const uint8_t *data, int len)
{
	uint8_t h[3];
	if (m < 0 || m >= NET_MACHINES || n->peer[m] < 0) return;
	put16(h, len + 1); h[2] = (uint8_t)kind;
	if (netSend(n->peer[m], h, 3) < 0 || (len > 0 && netSend(n->peer[m], data, len) < 0)) dropPeer(n, m, netError());
}

static void sendAll(Net *n, int kind, const uint8_t *data, int len)
{
	int m;
	for (m = 1; m < NET_MACHINES; m++) sendTo(n, m, kind, data, len);
}

static void sendText(Net *n, int m, int kind, const char *text)
{
	if (m < 0) sendAll(n, kind, (const uint8_t *)text, (int)strlen(text));
	else sendTo(n, m, kind, (const uint8_t *)text, (int)strlen(text));
}

static void say(Net *n, const char *text)
{
	snprintf(n->said, sizeof n->said, "%s", text); n->saidNew = 1;
}

static void over(Net *n, const char *why);
static int addOrder(Order **list, int *count, int *cap, const Order *o);

/* An order due at its step. The orders already taken are dropped from the front first, so the
 * list holds only what is still to come (it never emptied while orders kept coming, and grew
 * until memory ran out). An order that cannot be kept ends the game: a machine without it would
 * play another game. */
static void addDue(Net *n, const Order *o)
{
	if (n->firstDue > 0 && n->ndue >= n->capdue) {
		memmove(n->due, n->due + n->firstDue, (size_t)(n->ndue - n->firstDue) * sizeof *n->due);
		n->ndue -= n->firstDue; n->firstDue = 0;
	}
	if (addOrder(&n->due, &n->ndue, &n->capdue, o) < 0) {
		const char *why = "Too many orders to keep (out of memory). The game is stopped.";
		if (n->role == NET_HOST && n->state == NET_PLAYING) sendText(n, -1, 'X', why);
		over(n, why);
	}
}

static void over(Net *n, const char *why)
{
	if (n->state == NET_OVER) return;
	n->state = NET_OVER;
	snprintf(n->error, sizeof n->error, "%s", why);
	say(n, why);
}

static int setupPack(const NetSetup *s, uint8_t *b)
{
	int k = 0, m;
	b[k++] = s->game;
	memcpy(b + k, s->map, 64); k += 64;
	memcpy(b + k, s->tag, 16); k += 16;
	memcpy(b + k, s->who, 9); k += 9;
	memcpy(b + k, s->race, 9); k += 9;
	for (m = 0; m < NET_MACHINES; m++) { memcpy(b + k, s->name[m], 16); k += 16; }
	put32(b + k, s->data); k += 4;
	return k;
}

static int setupUnpack(NetSetup *s, const uint8_t *b, int len)
{
	int k = 0, m;
	if (len < 1 + 64 + 16 + 9 + 9 + 16 * NET_MACHINES + 4) return -1;
	s->game = b[k++];
	memcpy(s->map, b + k, 64); k += 64; s->map[63] = 0;
	memcpy(s->tag, b + k, 16); k += 16; s->tag[15] = 0;
	memcpy(s->who, b + k, 9); k += 9;
	memcpy(s->race, b + k, 9); k += 9;
	for (m = 0; m < NET_MACHINES; m++) { memcpy(s->name[m], b + k, 16); s->name[m][15] = 0; k += 16; }
	s->data = get32(b + k);
	return 0;
}

static void sendSetup(Net *n)
{
	uint8_t b[512];
	sendAll(n, 'L', b, setupPack(&n->setup, b));
}

static int addOrder(Order **list, int *count, int *cap, const Order *o)
{
	if (*count >= *cap) {
		if (*cap >= 65536) return -1;                  /* ours: more orders waiting than any game makes; a machine flooding the host is refused */
		int c = *cap ? *cap * 2 : 64;
		Order *p = realloc(*list, (size_t)c * sizeof *p);
		if (!p) return -1;
		*list = p; *cap = c;
	}
	(*list)[(*count)++] = *o;
	return 0;
}

static void reset(Net *n)
{
	int m;
	free(n->wait); free(n->due);
	for (m = 0; m < NET_MACHINES; m++) free(n->in[m]);
	memset(n, 0, sizeof *n);
	n->listener = -1;
	for (m = 0; m < NET_MACHINES; m++) n->peer[m] = -1;
}

int netHost(Net *n, int port, const char *name, const NetSetup *setup)
{
	reset(n);
	if ((n->listener = netListen(port)) < 0) { snprintf(n->error, sizeof n->error, "%s", netError()); return -1; }
	n->role = NET_HOST; n->state = NET_LOBBY; n->me = 0;
	n->setup = *setup;
	snprintf(n->setup.name[0], 16, "%s", name);
	n->changed = 1;
	return 0;
}

int netJoin(Net *n, const char *host, int port, const char *name)
{
	uint8_t b[20];
	reset(n);
	if ((n->peer[0] = netConnect(host, port)) < 0) { snprintf(n->error, sizeof n->error, "%s", netError()); return -1; }
	n->role = NET_CLIENT; n->state = NET_LOBBY; n->me = -1;
	put32(b, NET_VERSION); memset(b + 4, 0, 16); snprintf((char *)b + 4, 16, "%s", name);
	{ uint8_t h[3]; put16(h, 21); h[2] = 'H'; if (netSend(n->peer[0], h, 3) < 0 || netSend(n->peer[0], b, 20) < 0) { snprintf(n->error, sizeof n->error, "%s", netError()); netClose(n->peer[0]); n->peer[0] = -1; n->role = NET_OFF; return -1; } }
	return 0;
}

void netLeave(Net *n)
{
	int m;
	if (n->role == NET_HOST && n->state != NET_OVER) sendText(n, -1, 'X', "The host has left the game.");
	for (m = 0; m < NET_MACHINES; m++) if (n->peer[m] >= 0) netClose(n->peer[m]);
	if (n->listener >= 0) netClose(n->listener);
	reset(n);
}

int netSlotOf(const Net *n, int machine)
{
	int p;
	for (p = 1; p <= 8; p++) if (n->setup.who[p] == NET_MACHINE + machine) return p;
	return 0;
}

/* A machine has gone: in the lobby its slot is the computer's again; in a game the host gives
 * its side to the computer with a handover order, which every machine applies at the same step
 * (ours). The host gone ends a client's game. */
static void dropPeer(Net *n, int m, const char *why)
{
	char buf[160]; int p;
	if (n->peer[m] < 0) return;
	netClose(n->peer[m]); n->peer[m] = -1;
	n->nin[m] = 0;
	if (n->role == NET_CLIENT) {
		if (n->me < 0)                                 /* the host never answered: never connected */
			snprintf(buf, sizeof buf, "Could not reach the host: %s.", why && *why ? why : "no answer");
		else
			snprintf(buf, sizeof buf, "The connection to the host is lost: %s.", why && *why ? why : "closed");
		over(n, buf);
		return;
	}
	snprintf(buf, sizeof buf, n->state == NET_PLAYING && netSlotOf(n, m) ? "%s has left the game; the computer plays their side now." : "%s has left the game.",
	         n->setup.name[m][0] ? n->setup.name[m] : "A player");
	if (n->state == NET_PLAYING)
		for (p = 1; p <= 8; p++) if (n->setup.who[p] == NET_MACHINE + m) {
			Order o;
			memset(&o, 0, sizeof o);
			o.op = ORD_HANDOVER; o.a[0] = p;            /* player 0: the host's own; no machine may send one */
			addOrder(&n->wait, &n->nwait, &n->capwait, &o);
			n->setup.who[p] = NET_COMPUTER;
		}
	n->setup.name[m][0] = 0;
	if (n->state == NET_LOBBY) {
		for (p = 1; p <= 8; p++) if (n->setup.who[p] == NET_MACHINE + m) n->setup.who[p] = NET_COMPUTER;
		n->changed = 1;
		sendSetup(n);
	}
	say(n, buf);
	if (n->state == NET_PLAYING) sendText(n, -1, 'M', buf);
}

void netSetSetup(Net *n, const NetSetup *s)
{
	char names[NET_MACHINES][16];
	if (n->role != NET_HOST || n->state != NET_LOBBY) return;
	memcpy(names, n->setup.name, sizeof names);
	n->setup = *s;
	memcpy(n->setup.name, names, sizeof names);         /* who is here is the host's to know */
	n->changed = 1;
	sendSetup(n);
}

static void takeSlot(Net *n, int m, int slot)
{
	int p;
	if (slot < 1 || slot > 8 || n->setup.who[slot] == NET_CLOSED) return;
	if (n->setup.who[slot] == NET_MACHINE + m) n->setup.who[slot] = NET_COMPUTER;   /* given back */
	else if (n->setup.who[slot] == NET_COMPUTER) {
		for (p = 1; p <= 8; p++) if (n->setup.who[p] == NET_MACHINE + m) n->setup.who[p] = NET_COMPUTER;   /* one slot a machine */
		n->setup.who[slot] = (uint8_t)(NET_MACHINE + m);
	} else return;
	n->changed = 1;
	sendSetup(n);
}

void netAskSlot(Net *n, int slot)
{
	uint8_t b = (uint8_t)slot;
	if (n->state != NET_LOBBY) return;
	if (n->role == NET_HOST) takeSlot(n, 0, slot);
	else sendTo(n, 0, 'A', &b, 1);
}

void netStart(Net *n, uint32_t data)
{
	uint8_t b[4];
	if (n->role != NET_HOST || n->state != NET_LOBBY) return;
	n->setup.data = data;
	sendSetup(n);
	put32(b, data);
	sendAll(n, 'G', b, 4);
	n->state = NET_PLAYING; n->started = 1;
	n->granted = n->issued = 0;
	memset(n->ack, 0, sizeof n->ack);
}

int netCheckData(Net *n, uint32_t data)
{
	if (data == n->setup.data) return 0;
	snprintf(n->error, sizeof n->error, "This machine's map or game files differ from the host's.");
	sendText(n, 0, 'X', "A machine's map or game files differ from the host's.");
	netLeave(n);
	snprintf(n->error, sizeof n->error, "This machine's map or game files differ from the host's.");
	n->state = NET_OVER;
	return -1;
}

/* ---- playing ---- */

void netGive(Net *n, const Order *o)
{
	uint8_t b[ORDER_WIRE_MAX];
	if (n->state != NET_PLAYING) return;
	if (n->role == NET_HOST) addOrder(&n->wait, &n->nwait, &n->capwait, o);
	else sendTo(n, 0, 'O', b, orderPack(o, b));
}

void netAdvance(Net *n, uint32_t tick)
{
	static uint8_t b[MSG_MAX];
	uint32_t upto = tick + NET_DELAY, slow = tick;
	int m, k, len, count = 0;
	if (n->role != NET_HOST || n->state != NET_PLAYING) return;
	for (m = 1; m < NET_MACHINES; m++) if (n->peer[m] >= 0 && n->ack[m] < slow) slow = n->ack[m];
	if (upto > slow + NET_AHEAD) upto = slow + NET_AHEAD;
	if (upto <= n->issued) return;
	len = 6;
	for (k = 0; k < n->nwait && len + 2 + ORDER_WIRE_MAX <= MSG_MAX; k++) {   /* the waiting orders, at the first step not granted yet */
		int w;
		n->wait[k].tick = n->issued;
		w = orderPack(&n->wait[k], b + len + 2);
		put16(b + len, w); len += 2 + w;
		addDue(n, &n->wait[k]);
		count++;
	}
	if (count) memmove(n->wait, n->wait + count, (size_t)(n->nwait - count) * sizeof *n->wait);
	n->nwait -= count;
	put32(b, upto); put16(b + 4, count);
	sendAll(n, 'T', b, len);
	n->issued = n->granted = upto;
}

int netMayStep(const Net *n, uint32_t tick) { return n->state == NET_PLAYING && tick < n->granted; }

int netBehind(const Net *n, uint32_t tick) { return n->state == NET_PLAYING && n->granted > tick ? (int)(n->granted - tick) : 0; }

int netTake(Net *n, uint32_t tick, Order *o)
{
	if (n->firstDue >= n->ndue || n->due[n->firstDue].tick > tick) {
		if (n->firstDue >= n->ndue) n->firstDue = n->ndue = 0;   /* all taken: the list starts again */
		return 0;
	}
	*o = n->due[n->firstDue++];
	return 1;
}

static void compare(Net *n, int m, uint32_t tick, uint32_t sum)
{
	int k; char buf[160];
	for (k = 0; k < 8; k++)
		if (n->sumTick[k] == tick && tick) {
			if (n->sum[k] != sum) {
				snprintf(buf, sizeof buf, "The game on %s's machine is no longer the host's (step %u). The game is stopped.", n->setup.name[m][0] ? n->setup.name[m] : "a", tick);
				sendText(n, -1, 'X', buf);
				over(n, buf);
			}
			return;
		}
}

static uint32_t pendTick[NET_MACHINES], pendSum[NET_MACHINES];

void netStepped(Net *n, uint32_t tick, uint32_t sum)
{
	uint8_t b[8]; int m;
	if (n->state != NET_PLAYING) return;
	if (n->role == NET_HOST) {
		n->ack[0] = tick;
		if (tick % NET_SUMS == 0) {
			n->sumTick[tick / NET_SUMS % 8] = tick; n->sum[tick / NET_SUMS % 8] = sum;
			for (m = 1; m < NET_MACHINES; m++) if (pendTick[m] == tick) { compare(n, m, pendTick[m], pendSum[m]); pendTick[m] = 0; }
		}
		return;
	}
	if (tick % NET_SUMS == 0) { put32(b, tick); put32(b + 4, sum); sendTo(n, 0, 'S', b, 8); }
	if (tick - n->lastAck >= 2 || tick + 2 >= n->granted) { put32(b, tick); sendTo(n, 0, 'K', b, 4); n->lastAck = tick; }
}

/* ---- what came ---- */

static void message(Net *n, int m, int kind, const uint8_t *d, int len)
{
	char text[150];
	int tl = len < (int)sizeof text - 1 ? len : (int)sizeof text - 1;
	memcpy(text, d, (size_t)(tl > 0 ? tl : 0)); text[tl > 0 ? tl : 0] = 0;
	if (n->role == NET_HOST) {
		switch (kind) {
		case 'H': {
			int k; char name[16];
			if (len < 20 || get32(d) != NET_VERSION) { sendText(n, m, 'R', "This machine's RTSigh is another version than the host's."); dropPeer(n, m, ""); return; }
			if (n->state != NET_LOBBY) { sendText(n, m, 'R', "The game has already begun."); dropPeer(n, m, ""); return; }
			memcpy(name, d + 4, 15); name[15] = 0;
			for (k = 0; name[k]; k++) if ((unsigned char)name[k] < 32) name[k] = '?';
			snprintf(n->setup.name[m], 16, "%s", name[0] ? name : "Player");
			{ uint8_t id = (uint8_t)m; sendTo(n, m, 'W', &id, 1); }
			snprintf(text, sizeof text, "%s has joined.", n->setup.name[m]); say(n, text);
			n->changed = 1;
			sendSetup(n);
			break;
		}
		case 'A': if (len >= 1 && n->state == NET_LOBBY) takeSlot(n, m, d[0]); break;
		case 'O': {
			Order o;
			if (n->state != NET_PLAYING || orderUnpack(&o, d, len) < 0) break;
			if (!o.player || o.player > 8 || n->setup.who[o.player] != NET_MACHINE + m) break;   /* only for a slot that machine plays */
			addOrder(&n->wait, &n->nwait, &n->capwait, &o);
			break;
		}
		case 'K': if (len >= 4) n->ack[m] = get32(d); break;
		case 'S':
			if (len < 8) break;
			{
				uint32_t t = get32(d), s = get32(d + 4); int k, have = 0;
				for (k = 0; k < 8; k++) if (n->sumTick[k] == t) have = 1;
				if (have) compare(n, m, t, s); else { pendTick[m] = t; pendSum[m] = s; }
			}
			break;
		case 'X': dropPeer(n, m, text); break;
		}
		return;
	}
	switch (kind) {                                      /* a client: from the host */
	case 'W': if (len >= 1) n->me = d[0]; break;
	case 'R': over(n, text); break;
	case 'L': if (!setupUnpack(&n->setup, d, len)) n->changed = 1; break;
	case 'G': n->state = NET_PLAYING; n->started = 1; n->granted = 0; break;
	case 'T': {
		int k = 6, count, i;
		if (len < 6) break;
		count = get16(d + 4);
		for (i = 0; i < count && k + 2 <= len; i++) {
			Order o; int w = get16(d + k);
			if (k + 2 + w > len || orderUnpack(&o, d + k + 2, w) < 0) break;
			addDue(n, &o);
			k += 2 + w;
		}
		n->granted = get32(d);
		break;
	}
	case 'X': over(n, text); break;
	case 'M': say(n, text); break;
	}
}

static void readFrom(Net *n, int m)
{
	uint8_t buf[4096];
	int k;
	while (n->peer[m] >= 0 && (k = netRecv(n->peer[m], buf, sizeof buf)) != 0) {
		if (k < 0) { dropPeer(n, m, netError()); return; }
		if (n->nin[m] + k > n->capin[m]) {
			int c = (n->nin[m] + k) * 2;
			uint8_t *p = realloc(n->in[m], (size_t)c);
			if (!p) { dropPeer(n, m, "out of memory"); return; }
			n->in[m] = p; n->capin[m] = c;
		}
		memcpy(n->in[m] + n->nin[m], buf, (size_t)k); n->nin[m] += k;
	}
	k = 0;
	while (n->peer[m] >= 0 && n->nin[m] - k >= 3) {
		int len = get16(n->in[m] + k);
		if (len < 1 || len > MSG_MAX) { dropPeer(n, m, "a message that makes no sense"); return; }
		if (n->nin[m] - k - 2 < len) break;
		message(n, m, n->in[m][k + 2], n->in[m] + k + 3, len - 1);
		k += 2 + len;
	}
	if (n->peer[m] >= 0 && k) { memmove(n->in[m], n->in[m] + k, (size_t)(n->nin[m] - k)); n->nin[m] -= k; }
}

void netPoll(Net *n)
{
	int m, c;
	if (n->role == NET_OFF) return;
	if (n->role == NET_HOST && n->listener >= 0)
		while ((c = netAccept(n->listener)) >= 0) {
			for (m = 1; m < NET_MACHINES && n->peer[m] >= 0; m++) ;
			if (m == NET_MACHINES || n->state != NET_LOBBY) {
				uint8_t h[3]; const char *t = m == NET_MACHINES ? "The game is full." : "The game has already begun.";
				put16(h, (int)strlen(t) + 1); h[2] = 'R'; netSend(c, h, 3); netSend(c, t, (int)strlen(t));
				netClose(c); continue;
			}
			n->peer[m] = c; n->nin[m] = 0; n->ack[m] = 0; pendTick[m] = 0;
		}
	for (m = 0; m < NET_MACHINES; m++) if (n->peer[m] >= 0) readFrom(n, m);
}
