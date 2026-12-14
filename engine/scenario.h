/* A War Wind 1 multiplayer scenario (Data/NETWORK/TAGnn.WSC, an INI-style text): which map it
 * plays and each player's starting resources and race. The engine finds the scenario whose
 * MapPath names the map it loads; campaign maps have none. See docs/formats.md. */
#ifndef SCENARIO_H
#define SCENARIO_H

typedef struct {
	char title[64];
	char description[600];
	char tag[16];                      /* its file in Data/NETWORK, as named there */
	char author[64];
	char name[9][32];                  /* [1..8], the slots' names */
	long resources[9];                 /* [1..8] */
	long influence[9];                 /* [1..8], [Influences] */
	int race[9];                       /* 0-3, 4 the map's own choice */
	int type[9];                       /* 0 closed, 1 human, 2 computer, 3 either */
	int production[9];                 /* 0 balanced, 1 warriors, 2 stealth, 3 magic */
	int stance[9];                     /* 0 passive, 1 defensive, 2 active, 3 aggressive */
	int alliance[9];                   /* bit p-1: player p on this one's side */
	int victory;                       /* 0 destroy leaders, 1 all units, 2 hunt items, 3 player 1 exits, 4 anyone exits */
	int duration;                      /* minutes, 0 none */
	int gameType;                      /* War Wind II: 0 Build Your Forces, 1 Battle Royal, 2 Team Up, 3 Computer Opponent, 4 Rabbit */
} Scenario;

/* dir: the War Wind folder; map: as given to worldLoadWW1. 1 if a scenario was found. */
int scenarioFind(const char *dir, const char *map, Scenario *sc);   /* of several on one map: the one numbered like the map, else the first by name */
/* The scenario in the file at path (a map of one's own keeps it beside its .LVL, with the same
 * name). 1 if read. */
int scenarioReadPath(const char *path, Scenario *sc);
/* Writes sc as War Wind's own scenario files are written (sections, keys and order as in
 * Data/NETWORK, CR LF lines), naming mapPath (as War Wind has it: DATA\NETWORK\NAME.LVL). 0, -1. */
int scenarioWrite(const char *path, const Scenario *sc, const char *mapPath);
/* The scenario in Data/NETWORK/<tag>. 1 if read. */
int scenarioRead(const char *dir, const char *tag, Scenario *sc);
/* Every scenario in Data/NETWORK, sorted by title: up to max titles, maps ("NETWORK/LEVELnn.LVL")
 * and file names. */
int scenarioList(const char *dir, char (*title)[64], char (*map)[32], char (*tag)[16], int max);
/* War Wind II: the scenario a map in DATA/NETWORK is (its own header: title, description, game
 * type, each slot's type; race 4 for every slot), and every such map sorted by title. */
int scenarioRead2(const char *dir, const char *file, Scenario *sc);
int scenarioRead2Path(const char *path, Scenario *sc);          /* the same for a map named by its path */
int scenarioList2(const char *dir, char (*title)[64], char (*map)[32], char (*tag)[16], int max);
#endif
