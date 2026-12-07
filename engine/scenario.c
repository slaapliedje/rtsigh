#include "scenario.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char *base(const char *p)          /* file name after the last / or \ */
{
	const char *b = p;
	for (; *p; p++) if (*p == '/' || *p == '\\') b = p + 1;
	return b;
}

static int parse(FILE *f, const char *want, Scenario *sc)
{
	char line[256], section[32] = "";
	int match = 0, i;
	memset(sc, 0, sizeof *sc);
	for (i = 0; i < 9; i++) sc->race[i] = 4;
	while (fgets(line, sizeof line, f)) {
		char *e = line + strlen(line);
		int n;
		while (e > line && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ')) *--e = 0;
		if (line[0] == '[') { snprintf(section, sizeof section, "%.30s", line); continue; }
		if (!strncasecmp(line, "MapPath=", 8)) match = !strcasecmp(base(line + 8), want);
		else if (!strncasecmp(line, "Title=", 6)) snprintf(sc->title, sizeof sc->title, "%.63s", line + 6);
		else if (sscanf(line, "Player%d=", &n) == 1 && n >= 1 && n <= 8 && !strcasecmp(section, "[Resources]"))
			sc->resources[n] = atol(strchr(line, '=') + 1);
		else if (sscanf(line, "Player%d=", &n) == 1 && n >= 1 && n <= 8 && !strcasecmp(section, "[Influences]"))
			sc->influence[n] = atol(strchr(line, '=') + 1);
		else if (sscanf(line, "Player%d=", &n) == 1 && n >= 1 && n <= 8 && !strcasecmp(section, "[Alliances]"))
			sc->alliance[n] = atoi(strchr(line, '=') + 1);
		else if (!strncasecmp(line, "Victory=", 8)) sc->victory = atoi(line + 8);
		else if (!strncasecmp(line, "Duration=", 9)) sc->duration = atoi(line + 9);
		else if (sscanf(line, "Race%d=", &n) == 1 && n >= 1 && n <= 8) sc->race[n] = atoi(strchr(line, '=') + 1);
		else if (sscanf(line, "Type%d=", &n) == 1 && n >= 1 && n <= 8) sc->type[n] = atoi(strchr(line, '=') + 1);
		else if (sscanf(line, "Production%d=", &n) == 1 && n >= 1 && n <= 8) sc->production[n] = atoi(strchr(line, '=') + 1);
		else if (sscanf(line, "Stance%d=", &n) == 1 && n >= 1 && n <= 8) sc->stance[n] = atoi(strchr(line, '=') + 1);
	}
	return match;
}

int scenarioFind(const char *dir, const char *map, Scenario *sc)
{
	char path[1024]; DIR *d; struct dirent *e; int found = 0;
	const char *want = base(map);
	if (strchr(map, ':')) return 0;                       /* an archive entry: a campaign map */
	snprintf(path, sizeof path, "%s/Data/NETWORK", dir);
	if (!(d = opendir(path))) return 0;
	while (!found && (e = readdir(d))) {
		size_t n = strlen(e->d_name);
		FILE *f;
		if (n < 4 || strcasecmp(e->d_name + n - 4, ".WSC")) continue;
		snprintf(path, sizeof path, "%s/Data/NETWORK/%s", dir, e->d_name);
		if (!(f = fopen(path, "rb"))) continue;
		found = parse(f, want, sc);
		fclose(f);
	}
	closedir(d);
	return found;
}
