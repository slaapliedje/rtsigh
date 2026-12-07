/* The player's settings, kept between runs in a small text file in the user's data folder. The
 * first seven are the original's game options (WW.EXE keeps them in the registry under these
 * names, with these defaults); the rest are ours, each off or on independently, so the
 * original's look stays available. */
#ifndef OPTIONS_H
#define OPTIONS_H

enum { OPT_SPEED, OPT_DIFFICULTY, OPT_SCROLL,      /* sliders, 0-5 */
       OPT_SUBTITLES, OPT_HEALTH, OPT_TIPS, OPT_CINEMA,   /* off/on, in the original's panel order */
       OPT_SMOOTHFOG,                               /* ours: the smooth fog (off: the original's) */
       OPT_COUNT };

typedef struct { int v[OPT_COUNT]; } Options;

void optionsDefault(Options *o);
int  optionsLoad(Options *o, const char *path);        /* 0 read; else the defaults stay */
int  optionsSave(const Options *o, const char *path);  /* 0 written */
int  optionsMax(int k);                                /* 5 for the sliders, 1 for the rest */
int  optionsHitChance(const Options *o, int human);    /* the base chance to hit (WW.EXE, by difficulty) */
#endif
