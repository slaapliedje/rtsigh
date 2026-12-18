#define _DEFAULT_SOURCE                    /* realpath */
#include "findgame.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#if !defined(__amigaos__) && !defined(__AMIGA__)
#include <dirent.h>
#define CAN_LIST 1
#else
#include <proto/dos.h>
#endif
#ifdef _WIN32
#include <windows.h>
#endif

static int exists(const char *dir, const char *name)
{
	char p[FIND_PATH + 32]; FILE *f;
	snprintf(p, sizeof p, "%s/%s", dir, name);
	if (!(f = fopen(p, "rb"))) return 0;
	fclose(f);
	return 1;
}

int findGameKind(const char *dir)
{
	if (!dir || !*dir) return 0;
	if (exists(dir, "WW.EXE") || exists(dir, "ww.exe") || exists(dir, "Ww.exe")) return 1;
	if (exists(dir, "WARWIND2.EXE") || exists(dir, "warwind2.exe") || exists(dir, "WarWind2.exe")) return 2;
	return 0;
}

typedef struct { FoundGame *out; int max, n; } List;

static void add(List *l, const char *dir)
{
	int k = findGameKind(dir), i;
	if (!k || l->n >= l->max || strlen(dir) >= FIND_PATH) return;
	for (i = 0; i < l->n; i++) if (l->out[i].game == k) return;   /* each game once: the first place found */
	snprintf(l->out[l->n].dir, FIND_PATH, "%s", dir);
	l->out[l->n].game = k;
	l->n++;
}

/* Every folder in dir whose name begins "War Wind" (case ignored): stores name them differently. */
static void addUnder(List *l, const char *dir)
{
#ifdef CAN_LIST
	DIR *d = opendir(dir);
	struct dirent *e;
	char p[FIND_PATH];
	if (!d) return;
	while ((e = readdir(d))) {
		const char *a = e->d_name, *b = "war wind";
		while (*b && tolower((unsigned char)*a) == *b) a++, b++;
		if (*b) continue;
		if ((size_t)snprintf(p, sizeof p, "%s/%s", dir, e->d_name) < sizeof p) add(l, p);
	}
	closedir(d);
#else
	char p[FIND_PATH];
	snprintf(p, sizeof p, "%s/War Wind", dir); add(l, p);
	snprintf(p, sizeof p, "%s/War Wind II Human Onslaught", dir); add(l, p);
	snprintf(p, sizeof p, "%s/War Wind II - Human Onslaught", dir); add(l, p);
#endif
}

/* The value of each "key" "value" pair in a text file (Steam's libraryfolders.vdf, Heroic's
 * installed.json): handed to fn, with \\ read as \. */
static void eachValue(List *l, const char *file, const char *key, void (*fn)(List *, const char *))
{
	FILE *f = fopen(file, "rb");
	char line[2048], v[FIND_PATH];
	size_t kn = strlen(key);
	if (!f) return;
	while (fgets(line, sizeof line, f)) {
		char *p = strstr(line, key); size_t n = 0;
		if (!p || p == line || p[-1] != '"' || p[kn] != '"') continue;
		p += kn + 1;
		while (*p && *p != '"') p++;                   /* the separator: spaces, tabs or a colon */
		if (*p++ != '"') continue;
		while (*p && *p != '"' && n + 1 < sizeof v) {
			if (*p == '\\' && p[1]) p++;
			v[n++] = *p++;
		}
		v[n] = 0;
		if (n) fn(l, v);
	}
	fclose(f);
}

static void steamLibrary(List *l, const char *lib)
{
	char p[FIND_PATH];
	if ((size_t)snprintf(p, sizeof p, "%s/steamapps/common", lib) < sizeof p) addUnder(l, p);
}

static void steam(List *l, const char *root)
{
	char p[FIND_PATH];
	steamLibrary(l, root);
	if ((size_t)snprintf(p, sizeof p, "%s/steamapps/libraryfolders.vdf", root) < sizeof p)
		eachValue(l, p, "path", steamLibrary);                 /* the other libraries */
}

static void plain(List *l, const char *dir) { add(l, dir); }

#if defined(__APPLE__) && defined(CAN_LIST)
/* Windows bottles (CrossOver, Whisky): each bottle's GOG and Steam folders. */
static void bottles(List *l, const char *dir)
{
	static const char *const in[] = { "drive_c/GOG Games", "drive_c/Program Files (x86)/GOG Galaxy/Games", "drive_c/Program Files/GOG Galaxy/Games" };
	DIR *d = opendir(dir);
	struct dirent *e;
	char p[FIND_PATH];
	unsigned i;
	if (!d) return;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.') continue;
		for (i = 0; i < sizeof in / sizeof *in; i++)
			if ((size_t)snprintf(p, sizeof p, "%s/%s/%s", dir, e->d_name, in[i]) < sizeof p) addUnder(l, p);
		if ((size_t)snprintf(p, sizeof p, "%s/%s/drive_c/Program Files (x86)/Steam", dir, e->d_name) < sizeof p) steam(l, p);
	}
	closedir(d);
}
#endif

int findGames(const char *argv0, FoundGame *out, int max)
{
	List l; char p[FIND_PATH];
	l.out = out; l.max = max; l.n = 0;
	add(&l, ".");
	if (argv0 && strlen(argv0) < sizeof p) {              /* the program's own folder */
		char *s;
		strcpy(p, argv0);
		s = strrchr(p, '/');
#ifdef _WIN32
		{ char *t = strrchr(p, '\\'); if (t && (!s || t > s)) s = t; }
#endif
		if (s) { *s = 0; add(&l, p); addUnder(&l, p); }
#ifdef __APPLE__
		{                                                /* in RTSigh.app/Contents/MacOS: the app's own Resources, and the folder the app is in */
			char *app = strstr(p, ".app/Contents/MacOS");
			char q[FIND_PATH];
			if (app && (size_t)snprintf(q, sizeof q, "%.*s.app/Contents/Resources", (int)(app - p), p) < sizeof q) { add(&l, q); addUnder(&l, q); }
			if (app) {
				*app = 0;
				if ((s = strrchr(p, '/'))) { *s = 0; add(&l, p); addUnder(&l, p); }
				else addUnder(&l, ".");                     /* started as "War Wind.app/Contents/MacOS/warwind" from the app's folder */
			}
		}
#endif
	}
#ifdef _WIN32
	{
		static const char *const gog[] = { "SOFTWARE\\WOW6432Node\\GOG.com\\Games\\1455545518", "SOFTWARE\\WOW6432Node\\GOG.com\\Games\\1441098222",
		                                   "SOFTWARE\\GOG.com\\Games\\1455545518", "SOFTWARE\\GOG.com\\Games\\1441098222" };
		char v[FIND_PATH]; DWORD n; int i;
		n = sizeof v;
		if (RegGetValueA(HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamPath", RRF_RT_REG_SZ, NULL, v, &n) == ERROR_SUCCESS) steam(&l, v);
		for (i = 0; i < 4; i++) {
			n = sizeof v;
			if (RegGetValueA(HKEY_LOCAL_MACHINE, gog[i], "path", RRF_RT_REG_SZ, NULL, v, &n) == ERROR_SUCCESS) add(&l, v);
		}
		steam(&l, "C:/Program Files (x86)/Steam");
		steam(&l, "C:/Program Files/Steam");
		addUnder(&l, "C:/GOG Games");
		addUnder(&l, "C:/Program Files (x86)/GOG Galaxy/Games");
		addUnder(&l, "C:/Program Files (x86)/GOG.com");
	}
#elif defined(CAN_LIST)
	{
		const char *home = getenv("HOME");
		static const char *const steams[] = { ".local/share/Steam", ".steam/steam", ".steam/root",
		                                      ".var/app/com.valvesoftware.Steam/.local/share/Steam" };
		static const char *const heroic[] = { ".config/heroic/gog_store/installed.json",
		                                      ".var/app/com.heroicgameslauncher.hgl/config/heroic/gog_store/installed.json" };
		static const char *const dirs[] = { "Games/Heroic", "Games", "GOG Games", ".wine/drive_c/GOG Games",
		                                    ".wine/drive_c/Program Files (x86)/GOG Galaxy/Games"
#ifdef __APPLE__
		                                    , "Applications", "Documents", "Desktop", "Downloads", "Library/Application Support/GOG.com/Galaxy/Applications"
#endif
		                                  };
		unsigned i;
		if (home && *home) {
			for (i = 0; i < sizeof steams / sizeof *steams; i++)
				if ((size_t)snprintf(p, sizeof p, "%s/%s", home, steams[i]) < sizeof p) steam(&l, p);
			for (i = 0; i < sizeof heroic / sizeof *heroic; i++)
				if ((size_t)snprintf(p, sizeof p, "%s/%s", home, heroic[i]) < sizeof p) eachValue(&l, p, "install_path", plain);
			for (i = 0; i < sizeof dirs / sizeof *dirs; i++)
				if ((size_t)snprintf(p, sizeof p, "%s/%s", home, dirs[i]) < sizeof p) addUnder(&l, p);
#ifdef __APPLE__
			if ((size_t)snprintf(p, sizeof p, "%s/Library/Application Support/Steam", home) < sizeof p) steam(&l, p);
			if ((size_t)snprintf(p, sizeof p, "%s/Library/Application Support/CrossOver/Bottles", home) < sizeof p) bottles(&l, p);
			if ((size_t)snprintf(p, sizeof p, "%s/Library/Containers/com.isaacmarovitz.Whisky/Bottles", home) < sizeof p) bottles(&l, p);
#endif
		}
#ifdef __APPLE__
		addUnder(&l, "/Applications");
#endif
	}
#else
	{                                                     /* the program's own drawer, and WarWind and WarWind2 in it: where the installer puts them */
		BPTR d = GetProgramDir();
		if (d && NameFromLock(d, (STRPTR)p, sizeof p - 16)) {
			char q[FIND_PATH + 16];
			size_t n = strlen(p);
			const char *sep = n && p[n - 1] == ':' ? "" : "/";
			if (*sep) add(&l, p);                         /* the engine joins folder and file with "/": no bare volumes */
			snprintf(q, sizeof q, "%s%sWarWind", p, sep); add(&l, q);
			snprintf(q, sizeof q, "%s%sWarWind2", p, sep); add(&l, q);
		}
	}
	add(&l, "Games:WarWind");                             /* the engine joins folder and file with "/": no bare volumes */
	add(&l, "Games:WarWind2");
	(void)steam;
#endif
	(void)plain;
	return l.n;
}

/* The folder last played, kept in the save folder, so a start with no folder plays it again. */
int findLast(const char *saveDir, char *out, int size)
{
	char p[FIND_PATH + 32]; FILE *f; size_t n;
	snprintf(p, sizeof p, "%slast-game.txt", saveDir);
	if (!(f = fopen(p, "rb"))) return -1;
	n = fread(out, 1, (size_t)size - 1, f);
	fclose(f);
	while (n && (out[n - 1] == '\n' || out[n - 1] == '\r')) n--;
	out[n] = 0;
	return findGameKind(out) ? 0 : -1;
}

void findRemember(const char *saveDir, const char *dir)
{
	char p[FIND_PATH + 32], full[FIND_PATH]; FILE *f;
	const char *d = dir;
#ifdef _WIN32
	if (_fullpath(full, dir, sizeof full)) d = full;
#elif defined(CAN_LIST)
	{ char *r = realpath(dir, NULL); if (r && strlen(r) < sizeof full) { strcpy(full, r); d = full; } free(r); }
#else
	(void)full;
#endif
	snprintf(p, sizeof p, "%slast-game.txt", saveDir);
	if ((f = fopen(p, "wb"))) { fprintf(f, "%s\n", d); fclose(f); }
}

int findChosen(const char *saveDir, int game, char *out, int size)
{
	char p[FIND_PATH + 32]; FILE *f; size_t n;
	snprintf(p, sizeof p, "%sgame%d-folder.txt", saveDir, game);
	if (!(f = fopen(p, "rb"))) return -1;
	n = fread(out, 1, (size_t)size - 1, f);
	fclose(f);
	while (n && (out[n - 1] == '\n' || out[n - 1] == '\r')) n--;
	out[n] = 0;
	return findGameKind(out) == game ? 0 : -1;
}

void findChoose(const char *saveDir, int game, const char *dir)
{
	char p[FIND_PATH + 32]; FILE *f;
	snprintf(p, sizeof p, "%sgame%d-folder.txt", saveDir, game);
	if ((f = fopen(p, "wb"))) { fprintf(f, "%s\n", dir); fclose(f); }
}

int findNear(const char *dir, char *out, int size)
{
	static const char *const in[] = { "", "/..", "/War Wind", "/War Wind II - Human Onslaught", "/War Wind II", "/WarWind", "/WarWind2" };
	size_t i; int k;
	for (i = 0; i < sizeof in / sizeof in[0]; i++) {
		if ((int)snprintf(out, (size_t)size, "%s%s", dir, in[i]) >= size) continue;
		if ((k = findGameKind(out))) return k;
	}
	return 0;
}
