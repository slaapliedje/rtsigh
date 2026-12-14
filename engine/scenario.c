#include "scenario.h"
#include <dirent.h>
#include <stdint.h>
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
	char line[1024], section[32] = "";
	int match = !want, i;
	memset(sc, 0, sizeof *sc);
	for (i = 0; i < 9; i++) sc->race[i] = 4;
	while (fgets(line, sizeof line, f)) {
		char *e = line + strlen(line);
		int n;
		while (e > line && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ')) *--e = 0;
		if (line[0] == '[') { snprintf(section, sizeof section, "%.30s", line); continue; }
		if (!strncasecmp(line, "MapPath=", 8)) { if (want) match = !strcasecmp(base(line + 8), want); }
		else if (!strncasecmp(line, "Description=", 12)) snprintf(sc->description, sizeof sc->description, "%.590s", line + 12);
		else if (!strncasecmp(line, "Title=", 6)) snprintf(sc->title, sizeof sc->title, "%.63s", line + 6);
		else if (!strncasecmp(line, "Author=", 7)) snprintf(sc->author, sizeof sc->author, "%.63s", line + 7);
		else if (!strncasecmp(line, "GameType=", 9)) sc->gameType = atoi(line + 9);
		else if (sscanf(line, "Name%d=", &n) == 1 && n >= 1 && n <= 8) snprintf(sc->name[n], sizeof sc->name[n], "%.31s", strchr(line, '=') + 1);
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

static int number(const char *name)     /* the digits in a file name: LEVEL82.LVL and TAG82.WSC both 82 */
{
	int n = -1;
	for (; *name && *name != '.'; name++) if (*name >= '0' && *name <= '9') n = (n < 0 ? 0 : n * 10) + *name - '0';
	return n;
}

int scenarioRead(const char *dir, const char *tag, Scenario *sc)
{
	char path[1024]; FILE *f; int ok;
	snprintf(path, sizeof path, "%s/Data/NETWORK/%s", dir, tag);
	if (!(f = fopen(path, "rb"))) return 0;
	ok = parse(f, NULL, sc);
	fclose(f);
	snprintf(sc->tag, sizeof sc->tag, "%.15s", tag);
	return ok && sc->title[0];
}

int scenarioReadPath(const char *path, Scenario *sc)
{
	FILE *f = fopen(path, "rb");
	int ok;
	if (!f) return 0;
	ok = parse(f, NULL, sc);
	fclose(f);
	snprintf(sc->tag, sizeof sc->tag, "%.15s", base(path));
	return ok;
}

int scenarioWrite(const char *path, const Scenario *sc, const char *mapPath)
{
	static const char *const key[3] = { "Alliances", "Resources", "Influences" };   /* the shipped files' order */
	FILE *f = fopen(path, "wb");
	int i, k;
	if (!f) return -1;
	fprintf(f, "[General]\r\nGameType=%d\r\nAuthor=%s\r\nTitle=%s\r\nDescription=%s\r\nVictory=%d\r\nDuration=%d\r\nMapPath=%s\r\n\r\n[Players]\r\n",
	        sc->gameType, sc->author, sc->title, sc->description, sc->victory, sc->duration, mapPath);
	for (i = 1; i <= 8; i++) fprintf(f, "Name%d=%s\r\n", i, sc->name[i]);
	for (i = 1; i <= 8; i++) fprintf(f, "Type%d=%d\r\n", i, sc->type[i]);
	for (i = 1; i <= 8; i++) fprintf(f, "Race%d=%d\r\n", i, sc->race[i]);
	for (k = 0; k < 3; k++) {
		fprintf(f, "\r\n[%s]\r\n", key[k]);
		for (i = 1; i <= 8; i++) fprintf(f, "Player%d=%ld\r\n", i, k == 0 ? (long)sc->alliance[i] : k == 1 ? sc->resources[i] : sc->influence[i]);
	}
	fprintf(f, "\r\n[AI]\r\n");
	for (i = 1; i <= 8; i++) fprintf(f, "Production%d=%d\r\n", i, sc->production[i]);
	for (i = 1; i <= 8; i++) fprintf(f, "Stance%d=%d\r\n", i, sc->stance[i]);
	return fclose(f) ? -1 : 0;
}

int scenarioFind(const char *dir, const char *map, Scenario *sc)
{
	char path[1024], best[16] = ""; DIR *d; struct dirent *e;
	const char *want = base(map);
	Scenario t;
	if (map[0] == '/' || map[0] == '\\' || (map[0] && map[1] == ':' && (map[2] == '\\' || map[2] == '/'))) {
		/* a map of one's own: the scenario beside it, with its name (ours), else a game's for a map of that name */
		size_t n = strlen(map);
		if (n > 4 && n < sizeof path) {
			snprintf(path, sizeof path, "%.*s.WSC", (int)(n - 4), map);
			if (scenarioReadPath(path, sc)) return 1;
		}
	} else if (strchr(map, ':')) return 0;                /* an archive entry: a campaign map */
	snprintf(path, sizeof path, "%s/Data/NETWORK", dir);
	if (!(d = opendir(path))) return 0;
	while ((e = readdir(d))) {
		size_t n = strlen(e->d_name);
		FILE *f; int m;
		if (n < 4 || n > 15 || strcasecmp(e->d_name + n - 4, ".WSC")) continue;
		snprintf(path, sizeof path, "%s/Data/NETWORK/%s", dir, e->d_name);
		if (!(f = fopen(path, "rb"))) continue;
		m = parse(f, want, &t);
		fclose(f);
		if (!m) continue;
		if (number(e->d_name) == number(want)) { snprintf(best, sizeof best, "%.15s", e->d_name); break; }
		if (!best[0] || strcasecmp(e->d_name, best) < 0) snprintf(best, sizeof best, "%.15s", e->d_name);
	}
	closedir(d);
	return best[0] ? scenarioRead(dir, best, sc) : 0;
}

int scenarioList(const char *dir, char (*title)[64], char (*map)[32], char (*tag)[16], int max)
{
	char path[1024], line[1024]; DIR *d; struct dirent *e; int n = 0, i, j;
	snprintf(path, sizeof path, "%s/Data/NETWORK", dir);
	if (!(d = opendir(path))) return 0;
	while (n < max && (e = readdir(d))) {
		size_t len = strlen(e->d_name);
		FILE *f;
		if (len < 4 || len > 15 || strcasecmp(e->d_name + len - 4, ".WSC")) continue;
		snprintf(path, sizeof path, "%s/Data/NETWORK/%s", dir, e->d_name);
		if (!(f = fopen(path, "rb"))) continue;
		title[n][0] = map[n][0] = 0; snprintf(tag[n], 16, "%.15s", e->d_name);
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
			char t[64], m[32], g[16];
			memcpy(g, tag[j], 16); memcpy(tag[j], tag[j - 1], 16); memcpy(tag[j - 1], g, 16);
			memcpy(t, title[j], 64); memcpy(title[j], title[j - 1], 64); memcpy(title[j - 1], t, 64);
			memcpy(m, map[j], 32); memcpy(map[j], map[j - 1], 32); memcpy(map[j - 1], m, 32);
		}
	return n;
}

/* War Wind II: the map's own header (docs/formats.md, "War Wind II levels"): title at 0x0a,
 * description at 0x4a, the game type at 0x14a and a type byte a slot at 0x17a. */
int scenarioRead2(const char *dir, const char *file, Scenario *sc)
{
	char path[1024];
	snprintf(path, sizeof path, "%s/DATA/NETWORK/%s", dir, file);
	return scenarioRead2Path(path, sc);
}

int scenarioRead2Path(const char *path, Scenario *sc)
{
	uint8_t h[0x182]; FILE *f; int p; size_t n;
	const char *file = base(path);
	memset(sc, 0, sizeof *sc);
	if (!(f = fopen(path, "rb"))) return 0;
	n = fread(h, 1, sizeof h, f); fclose(f);
	if (n != sizeof h || memcmp(h, "WARMAP", 6)) return 0;
	memcpy(sc->title, h + 0x0a, 63); sc->title[63] = 0;
	memcpy(sc->description, h + 0x4a, 255); sc->description[255] = 0;
	snprintf(sc->tag, sizeof sc->tag, "%.15s", file);
	sc->gameType = h[0x14a] | h[0x14b] << 8;
	for (p = 1; p <= 8; p++) { sc->type[p] = h[0x179 + p] <= 3 ? h[0x179 + p] : 0; sc->race[p] = 4; }
	if (!sc->title[0] && path != file) snprintf(sc->title, sizeof sc->title, "%.59s", file);   /* a map of one's own with no title: its file's name (ours) */
	return sc->title[0] != 0;
}

int scenarioList2(const char *dir, char (*title)[64], char (*map)[32], char (*tag)[16], int max)
{
	char path[1024]; DIR *d; struct dirent *e; int n = 0, i, j; Scenario sc;
	snprintf(path, sizeof path, "%s/DATA/NETWORK", dir);
	if (!(d = opendir(path))) return 0;
	while (n < max && (e = readdir(d))) {
		size_t len = strlen(e->d_name);
		if (len < 5 || len > 15 || strcasecmp(e->d_name + len - 4, ".LVL") || !scenarioRead2(dir, e->d_name, &sc)) continue;
		snprintf(title[n], 64, "%s", sc.title); snprintf(tag[n], 16, "%.15s", e->d_name); snprintf(map[n], 32, "NETWORK/%.20s", e->d_name);
		n++;
	}
	closedir(d);
	for (i = 1; i < n; i++)
		for (j = i; j > 0 && strcasecmp(title[j - 1], title[j]) > 0; j--) {
			char t[64], m[32], g[16];
			memcpy(g, tag[j], 16); memcpy(tag[j], tag[j - 1], 16); memcpy(tag[j - 1], g, 16);
			memcpy(t, title[j], 64); memcpy(title[j], title[j - 1], 64); memcpy(title[j - 1], t, 64);
			memcpy(m, map[j], 32); memcpy(map[j], map[j - 1], 32); memcpy(map[j - 1], m, 32);
		}
	return n;
}
