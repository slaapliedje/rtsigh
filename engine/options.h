/* The player's settings, kept between runs in a small text file in the user's data folder. The
 * first seven are the original's game options (WW.EXE keeps them in the registry under these
 * names, with these defaults); the rest are ours, each off or on independently, so the
 * original's look stays available. */
#ifndef OPTIONS_H
#define OPTIONS_H

enum { OPT_SPEED, OPT_DIFFICULTY, OPT_SCROLL,      /* sliders, 0-5 */
       OPT_SUBTITLES, OPT_HEALTH, OPT_TIPS, OPT_CINEMA,   /* off/on, in the original's panel order */
       OPT_SFX,                                     /* effects on/off */
       OPT_SFXVOL, OPT_MUSICVOL,                    /* 0-64 */
       OPT_MUSIC, OPT_TRACK,                        /* music on/off; the track played in play (0-9) */
       OPT_MIDI,                                    /* ours: the MIDI files to a MIDI port instead of the recordings */
       OPT_SMOOTHFOG,                               /* ours: the smooth fog (off: the original's) */
       OPT_WIDTH, OPT_HEIGHT,                       /* ours: the play screen's size (640 x 480: the original's) */
       OPT_VSYNC, OPT_FULLSCREEN,                   /* ours: pictures in step with the display; the whole display */
       OPT_AIFIX,                                   /* ours: War Wind II's computer players without the game's slips (docs/formats.md) */
       OPT_AUTOBAR,                                 /* ours: the selection's commands in the bottom bar (the original: a bar beside the unit, on a right click) */
       OPT_AIBRAWL,                                 /* ours: computer sides and creatures pick fights with each other too (the original: only where a person's units are involved) */
       OPT_AIOWN,                                   /* ours: War Wind's computer opponents on single maps by RTSigh's own design (off: the original's, engine/ai1.c, docs/computer-ww1.md) */
       OPT_EVENPIX,                                 /* ours: pixels of one size at any window size (platSmooth) */
       OPT_COUNT };

typedef struct { int v[OPT_COUNT]; char midiPort[64]; } Options;   /* midiPort: "client:port", part of a name, or empty for the first */

void optionsDefault(Options *o);
int  optionsLoad(Options *o, const char *path);        /* 0 read; else the defaults stay */
int  optionsSave(const Options *o, const char *path);  /* 0 written */
int  optionsMax(int k);                                /* 5 for the sliders, 64 the volumes, 11 the track, 1 the rest */
int  optionsMin(int k);                                /* 0, but 640 and 480 for the screen's size */
int  optionsHitChance(const Options *o, int game, int human);   /* game 1 or 2 */
int  optionsHarm(const Options *o, int game, int human);        /* % more damage a unit of that side takes (War Wind; 0 for War Wind II) */
#endif
