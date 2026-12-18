/* Finding installed copies of the games, so no folder has to be named: the usual places of Steam,
 * GOG Galaxy, Heroic and Wine on Linux and Windows, the current folder and the program's own. */
#ifndef FINDGAME_H
#define FINDGAME_H

#define FIND_MAX 8
#define FIND_PATH 512

typedef struct { char dir[FIND_PATH]; int game; } FoundGame;   /* game: 1 War Wind, 2 War Wind II */

int findGameKind(const char *dir);                            /* 1 or 2 by the program in it, 0 neither */
int findGames(const char *argv0, FoundGame *out, int max);    /* how many found, each game once */
int findLast(const char *saveDir, char *out, int size);       /* the folder played last; 0 if it is still a game's */
void findRemember(const char *saveDir, const char *dir);
/* A folder the player pointed at for a game (1 or 2), kept in the save folder for the next starts. */
int  findChosen(const char *saveDir, int game, char *out, int size);   /* 0 if kept and still that game's */
void findChoose(const char *saveDir, int game, const char *dir);
/* The game's folder at or next to dir (dir itself, the folder above it, a folder inside it): its
 * kind and the folder in out, or 0. For a folder a player picked by hand. */
int  findNear(const char *dir, char *out, int size);

#endif
