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

#endif
