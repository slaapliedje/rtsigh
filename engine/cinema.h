/* Playing a cinematic (engine/movie.c) on the screen, with its sound and the game's subtitles.
 * Seen in the game: with "Full Screen Cinematics" on, the picture fills the screen and no
 * subtitle shows; with it off the 320 x 240 picture stands at 160, 120 on black and the subtitle
 * is below it, in the font RES.001 250 in white, its lines centred on x 320, the first
 * with its capitals' tops at y 402, 20 a line. The subtitles: Data/VIDS.CAP names, for each
 * movie, runs of pictures and a text, RES.000 746 + that number. */
#ifndef CINEMA_H
#define CINEMA_H
#include "gfx.h"
#include "sound.h"
#include "../src/res.h"
#include "../src/d3gr.h"

typedef struct {
	char dir[1024];
	Res r1, text; int r1Ok, textOk;
	D3gr font; int fontOk;
	uint8_t ink[256];                  /* the font's colours on the cinematic's palette */
	uint8_t pal[768], cube[216];
} Cinema;

/* dir: the game's folder. r1 and text, when given, are its RES.001 and RES.000 already read (the
 * menus'): borrowed, not read again (War Wind II's RES.001 is 50 MB, 7 seconds on a V4). They must
 * outlive the Cinema. */
void cinemaOpen(Cinema *c, const char *dir, const Res *r1, const Res *text);
void cinemaClose(Cinema *c);
/* name: the file under Data/VIDS without ".AVI", as "TH/TH1MS". Plays to the end, or until
 * Escape, Return, Space or a mouse button. 1 played, 2 cut short, 0 not there or unreadable.
 * *quit is set when the window was closed. snd may be NULL. The palette is the cinematic's
 * afterwards: the caller sets its own again. */
int  cinemaPlay(Cinema *c, const char *name, Sound *snd, Surface *screen, int full, int subtitles, int *quit);
/* One picture of it as it would show (tests and --shot): 0 on success. */
int  cinemaStill(Cinema *c, const char *name, int frame, Surface *screen, int full, int subtitles);
#endif
