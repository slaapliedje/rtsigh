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

int scenarioList(const char *dir, char (*title)[64], char (*map)[32], int max)
{
	char path[1024], line[256]; DIR *d; struct dirent *e; int n = 0, i, j;
	snprintf(path, sizeof path, "%s/Data/NETWORK", dir);
	if (!(d = opendir(path))) return 0;
	while (n < max && (e = readdir(d))) {
		size_t len = strlen(e->d_name);
		FILE *f;
		if (len < 4 || strcasecmp(e->d_name + len - 4, ".WSC")) continue;
		snprintf(path, sizeof path, "%s/Data/NETWORK/%s", dir, e->d_name);
		if (!(f = fopen(path, "rb"))) continue;
		title[n][0] = map[n][0] = 0;
		while (fgets(line, sizeof line, f)) {
			char *t = line + strlen(line);
			while (t > line && (t[-1] == '\n' || t[-1] == '\r' || t[-1] == ' ')) *--t = 0;
			if (!strncasecmp(line, "Title=", 6)) snprintf(title[n], 64, "%.63s", line + 6);
			else if (!strncasecmp(line, "MapPath=", 8)) snprintf(map[n], 32, "NETWORK/%.20s", base(line + 8));
		}
		fclose(f);
		if (title[n][0] && map[n][0]) n++;
	}
	closedir(d);
	for (i = 1; i < n; i++)                               /* by title */
		for (j = i; j > 0 && strcasecmp(title[j - 1], title[j]) > 0; j--) {
			char t[64], m[32];
			memcpy(t, title[j], 64); memcpy(title[j], title[j - 1], 64); memcpy(title[j - 1], t, 64);
			memcpy(m, map[j], 32); memcpy(map[j], map[j - 1], 32); memcpy(map[j - 1], m, 32);
		}
	return n;
}
