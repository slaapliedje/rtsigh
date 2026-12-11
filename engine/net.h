/* Network play (ours; docs/network.md): lockstep over TCP. One machine hosts: it gathers every
 * machine's orders, gives each the step it takes effect at, and grants the steps every machine
 * may run, with the orders for them, in one order for all. Every machine runs the whole game,
 * and sends a sum of it now and then; the host stops the game if two differ.
 *
 * Before the game, the lobby: the host's set-up (the map, who plays each slot: closed, the
 * computer or a machine, and the race) goes to every machine whenever it changes; a joining
 * machine asks for a slot. */
#ifndef NET_H
#define NET_H

#include <stdint.h>
#include "order.h"

#define NET_PORT 47112
#define NET_MACHINES 8                 /* the host and up to seven more */
#define NET_DELAY 4                    /* steps between an order and the step it is applied at (133 ms) */
#define NET_AHEAD 12                   /* the host grants at most this many steps past the slowest machine */
#define NET_SUMS (10 * 30)             /* every ten game seconds, each machine's sum */

enum { NET_OFF, NET_HOST, NET_CLIENT };
enum { NET_LOBBY, NET_PLAYING, NET_OVER };
enum { NET_CLOSED, NET_COMPUTER, NET_MACHINE };   /* NetSetup.who: NET_MACHINE + m is machine m's */

typedef struct {
	uint8_t game;                      /* 1 War Wind, 2 War Wind II */
	char map[64], tag[16];             /* the map to play (as the set-up screen names it) and its scenario's tag */
	uint8_t who[9], race[9];           /* by slot 1-8: NET_CLOSED, NET_COMPUTER or NET_MACHINE + machine; race 0-3, 4 the map's */
	char name[NET_MACHINES][16];       /* each machine's player name; empty: nobody */
	uint32_t data;                     /* START: a sum of the map and the game's tables, which every machine must have the same */
} NetSetup;

typedef struct {
	int role, state;
	int me;                            /* this machine's number: the host 0 */
	int listener, peer[NET_MACHINES];  /* the host: peer[m] for machine m; a client: peer[0], the host; -1 none */
	uint8_t *in[NET_MACHINES]; int nin[NET_MACHINES], capin[NET_MACHINES];
	NetSetup setup;
	int changed;                       /* the set-up came or changed: for the caller to show and clear */
	int started;                       /* START came (a client) or was sent (the host): the caller starts the map and clears it */
	char error[160];                   /* why the game or the lobby ended, for the screen */
	char said[160]; int saidNew;       /* the last thing the lobby or game has to tell the player */
	/* playing */
	uint32_t granted;                  /* every step below it has all its orders here */
	uint32_t issued, ack[NET_MACHINES];   /* the host: the next step to grant; each machine's step */
	Order *wait; int nwait, capwait;   /* the host: orders not yet given a step */
	Order *due; int ndue, capdue, firstDue;   /* orders with their step, in the order to apply them */
	uint32_t sumTick[8], sum[8];       /* the host: its own latest sums */
	uint32_t lastAck;
} Net;

int  netHost(Net *n, int port, const char *name, const NetSetup *setup);   /* 0, or -1 with n->error */
int  netJoin(Net *n, const char *host, int port, const char *name);
void netLeave(Net *n);                 /* closes everything; the Net is NET_OFF after */
void netPoll(Net *n);                  /* every frame: reads what came, the host takes in new machines */
void netSetSetup(Net *n, const NetSetup *s);   /* the host: changed, to everyone */
void netAskSlot(Net *n, int slot);     /* a client: take slot (or give it back, if it is its own) */
void netStart(Net *n, uint32_t data);  /* the host: the game begins */
int  netCheckData(Net *n, uint32_t data);   /* a client, at START: its own sum; -1 (and the lobby is left) if it differs */
int  netSlotOf(const Net *n, int machine);   /* the first slot that machine plays, 0 none */
/* Playing. */
void netGive(Net *n, const Order *o);  /* this machine's order: to the host (or, on the host, into its list) */
void netAdvance(Net *n, uint32_t tick);   /* the host: grant steps up to tick + NET_DELAY, as the slowest machine allows */
int  netMayStep(const Net *n, uint32_t tick);   /* every order for that step is here */
int  netTake(Net *n, uint32_t tick, Order *o);   /* the next order to apply before step tick: 1, or 0 none left */
void netStepped(Net *n, uint32_t tick, uint32_t sum);   /* after a step: tell the host how far, and the sum when due */
int  netBehind(const Net *n, uint32_t tick);   /* steps granted and not yet run: more than a few, the caller runs faster */

#endif
