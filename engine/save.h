/* Saved games: our own format (the original's .SAV is not read). A save holds what is needed to go
 * on exactly where it was left: the map's name and the campaign (mission, clan, Hall of Heroes),
 * and, when saved during play, the whole state of the simulation, the computer players, the fog
 * and the end conditions. Loading starts the map as usual, then puts the saved state over it, so
 * nothing static (sprites, tables from WW.EXE) is stored; a save only loads into the same build
 * of the engine with the same game data (sizes are checked). */
#ifndef SAVE_H
#define SAVE_H
#include <stddef.h>
#include "world.h"
#include "sim.h"
#include "fog.h"
#include "ai.h"
#include "victory.h"
#include "hall.h"

enum { SAVE_PLAYING, SAVE_HALL };      /* where the game was: in a mission, or in the Hall before one */

typedef struct {
	int stage;
	char map[1024];                    /* NETWORK/... or SCENARIO/LEVELS.DAT:slot, or a map of one's own by its full path */
	int slot;                          /* a campaign mission, -1 none */
	long carried;                      /* influence carried into the next mission, -1 none */
	char clan[64];
	int viewX, viewY;
	int heroesIn;                      /* the Hall's chosen heroes are on the map */
	int carry2;                        /* War Wind II: the map was reached by a win (the choosing screen comes again if it is played again) */
	/* a scenario's setup: its file, the player's slot, and with setup set who plays each slot and its race */
	char tag[16];
	int player, setup;
	int who[9], race[9];
} SaveInfo;

/* 0 on success. ghost: the main loop's memory of units seen, ghostSize bytes. */
int saveWrite(const char *path, const SaveInfo *info, const Hall *hall, const World *w, const Sim *s,
              const Fog *f, const Ai *ai, const Victory *v, const void *ghost, size_t ghostSize);
int saveReadInfo(const char *path, SaveInfo *info, Hall *hall);
/* After the saved map has been started as usual: its saved state over it. */
int saveReadState(const char *path, World *w, Sim *s, Fog *f, Ai *ai, Victory *v, void *ghost, size_t ghostSize);
#endif
