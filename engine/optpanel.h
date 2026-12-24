/* The game options panel, WW.EXE's layout: over the race menu (with the menu's art) and over a
 * game (with the race's art). The caller loads the art and the strings, then opens, steps and
 * draws it. */
#ifndef OPTPANEL_H
#define OPTPANEL_H
#include "gfx.h"
#include "options.h"
#include "../platform/plat.h"
#include "../src/d3gr.h"

typedef struct {
	Options *opt;                      /* what it changes */
	Options was;                       /* as it was when opened: Back restores it */
	const char *path;                  /* where Accept saves them; NULL or empty: not saved */
	int x;                             /* the panel's left edge (328 over the menu, 144 in play); top 59 */
	const D3gr *tiles, *kit, *font;    /* box pieces (RES.001 201, or 197 + race), kit (RES.004 14, or 10 + race), labels */
	char label[7][40], off[8], on[8];  /* RES.000 strings (optPanelLabel, 643, 644) */
	int more;                          /* ours: 0 the game's page, 1-3 our Display, Graphics and Play pages, turned by the word
	                                      between Accept and Back (Tab: to Display and back) */
	int sound;                         /* the sound panel instead: */
	char volume[2][24], track[10][32]; /* RES.000 641-642, 645-654 */
	int ntrack;                        /* the tracks listed: 10 (War Wind II: 9) */
	int open, held, repeat;
	int sfx;                           /* the effect of a button pressed this step (WW.EXE's, set on each button at 0x46ff30); the caller plays and clears it */
} OptPanel;

extern const unsigned short optPanelLabel[7];
extern int optPanelNextStart;          /* the screen's size counts from the next start only (said under it); else at once */
void optPanelSizeList(const short (*size)[2], int n);   /* just these sizes (a system with a fixed set of screen modes) */
void optPanelHide(int opt);            /* an option this system has no use for: not shown */
void optPanelGame(int game);           /* 1 War Wind, 2 War Wind II: which options the page of ours shows */
void optPanelSizes(int dw, int dh);    /* the screen sizes offered, for a display of dw x dh (0, 0: not known) */
void optPanelOpen(OptPanel *p);       /* set sound (and its strings) first for the sound panel */
int  optPanelStep(OptPanel *p, Input *in);   /* 1 when it took the input (clicks inside it, keys) */
void optPanelDraw(const OptPanel *p, Surface *out, const Input *in);
/* The seeded box every WW.EXE box is built of (16 x 16 pieces around bw x bh inner pieces). */
void optPanelBox(const D3gr *tiles, Surface *out, int x0, int y0, int bw, int bh);
#endif
