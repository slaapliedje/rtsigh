/* A War Wind 1 multiplayer scenario (Data/NETWORK/TAGnn.WSC, an INI-style text): which map it
 * plays and each player's starting resources and race. The engine finds the scenario whose
 * MapPath names the map it loads; campaign maps have none. See docs/formats.md. */
#ifndef SCENARIO_H
#define SCENARIO_H

typedef struct {
	char title[64];
	long resources[9];                 /* [1..8] */
	int race[9];                       /* 0-3, 4 the map's own choice */
} Scenario;

/* dir: the War Wind folder; map: as given to worldLoadWW1. 1 if a scenario was found. */
int scenarioFind(const char *dir, const char *map, Scenario *sc);
#endif
