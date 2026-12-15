/* Bot mode (--bot): the engine reads its input from commands instead of the mouse and keys, runs
 * one frame per step of a command with no clock (lock-step: the same commands give the same
 * game), and after each command writes one report line, so a program can play it and check what
 * it sees. Commands, one a line:
 *   move X Y            the mouse to X, Y (one frame)
 *   click X Y [L|R]     move there, press, release (two frames)
 *   down L|R, up L|R    press or release a button (one frame)
 *   drag X0 Y0 X1 Y1    left button from one point to the other (four frames)
 *   key NAME            left right up down esc return backspace f1 f5 f9 f12 shift ctrl alt, or a letter (one frame)
 *   hold NAME, release NAME   keep a key down from now on, let it go (one frame each)
 *   type TEXT           the text typed, as into a name box (one frame)
 *   wait N              N frames with nothing done
 *   shot PATH           a PNG of the screen after this frame
 *   report              just the report
 *   census              the report with every unit and building of the player's, wherever they are
 *   look SX SY          the view centred on that square (the bots' own way to get somewhere)
 *   set NAME N          the player's res(ources) or inf(luence) to N; quick (work in no time) or inn (fills fast) on or off;
 *                       disc: every discovery made; pause on or off; autobar 1 or 0 (the bar on selecting; off at the start in bot mode); msg: the message on screen away; play: the computer plays our side as well (for films);
 *                       seen: the whole map explored; time: RTSIGH_TIME's count starts again here; War Wind II: give K
 *                       puts a thing of kind K into the first selected unit's hands, hp N sets its life, but N the player's butanium,
 *                       unit N puts another unit of the first selected one's type on the free square x + 256 * y, hurt N takes N life
 *                       off every building of the player's that has more, harm N gives the first selected unit N harm as a blow, magic N gives the first selected unit N magic
 *                       skill above its type's and full mana. For reaching every
 *                       feature soon; not something a player can do.
 *   quit                ends the program
 * Lines starting with # and empty lines are skipped. The report starts with "@S " (main.c). */
#ifndef BOT_H
#define BOT_H
#include <stdio.h>
#include "../platform/plat.h"

typedef struct {
	FILE *in;
	int busy;                          /* frames left of the command under way */
	int phase;                         /* its frame now */
	char cmd[16];
	int a[4]; char b;                  /* its arguments */
	char text[64];
	char shot[512];                    /* write a picture here after this frame; "" none */
	int census;                        /* the next report lists everything of the player's */
	int look, lookX, lookY;            /* centre the view on this square before the frame */
	char set[8]; long setTo;           /* "set": what and to what; "" none */
	int quit;
	unsigned long frame;               /* frames run */
	int x, y;                          /* the mouse */
	char error[128];                   /* the last line not understood */
	unsigned char held[KEY_COUNT];            /* keys held down by "hold" until "release" (KEY_*) */
} Bot;

void botOpen(Bot *b, FILE *in);
/* The input for one frame; returns 1 if a report is due after it. Sets b->quit at the end of the
 * commands or on quit. */
int  botPoll(Bot *b, Input *in);
#endif
