#include "icons.h"
#include "findgame.h"
#include "../src/res.h"
#include "../src/d3gr.h"
#include "../src/amigaicon.h"
#include <stdio.h>
#include <string.h>
#if defined(__amigaos__) || defined(__AMIGA__)
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/icon.h>
#include <workbench/workbench.h>
#endif

typedef struct { int w, h; uint8_t px[96 * 96]; } Pic;   /* indices into the game's palette */

/* Frame 0 of RES entry `entry` into p at x, y (its own clear pixels left as they were). */
static int put(Pic *p, const Res *r, int entry, int x, int y)
{
	const uint8_t *d;
	uint32_t n;
	D3gr g;
	int i, j;
	if (!(d = resEntry(r, (uint32_t)entry, &n)) || d3grParse(&g, d, n)) return -1;
	if (!g.count || !g.frame[0].pixels) { d3grFree(&g); return -1; }
	for (j = 0; j < g.frame[0].h; j++)
		for (i = 0; i < g.frame[0].w; i++) {
			uint8_t c = g.frame[0].pixels[j * g.frame[0].w + i];
			if (c && x + i >= 0 && x + i < p->w && y + j >= 0 && y + j < p->h) p->px[(y + j) * p->w + x + i] = c;
		}
	d3grFree(&g);
	return 0;
}

static int size(const Res *r, int entry, int *w, int *h)
{
	const uint8_t *d;
	uint32_t n;
	D3gr g;
	if (!(d = resEntry(r, (uint32_t)entry, &n)) || d3grParse(&g, d, n) || !g.count) return -1;
	*w = g.frame[0].w; *h = g.frame[0].h;
	d3grFree(&g);
	return 0;
}

static const char *launchTool;                          /* ICON_LAUNCH, ICON_EDIT: the program they start */

int iconMake(int which, const char *dir, int game, const char *path)
{
	static Pic p;
	static uint8_t out[96 * 96];
	uint8_t map[256], rgb[256 * 3], sel[256 * 3];
	const uint8_t *pd;
	uint32_t pn;
	char rp[600];
	Res r;
	D3gr pal;
	int i, n = 1, w, h, err = 0;
	int pic = which == ICON_EDIT ? (game == 2 ? ICON_DRAWER2 : ICON_DRAWER1) : which == ICON_LAUNCH ? ICON_PROGRAM : which;
	snprintf(rp, sizeof rp, game == 2 ? "%s/DATA/RES.001" : "%s/Data/RES.001", dir);
	if (resOpen(&r, rp)) return -1;
	if (!(pd = resEntry(&r, 0, &pn)) || d3grParse(&pal, pd, pn) || !pal.palette) { resClose(&r); return -1; }
	memset(&p, 0, sizeof p);
	if (pic == ICON_DRAWER1 && game == 1) {             /* the banners, two by two */
		int bw = 0, bh = 0, k;
		for (k = 0; k < 4; k++) { if (size(&r, 203 + k, &w, &h)) err = 1; else { if (w > bw) bw = w; if (h > bh) bh = h; } }
		p.w = bw * 2 + 2; p.h = bh * 2 + 2;
		for (k = 0; k < 4 && !err; k++) err = put(&p, &r, 203 + k, (k & 1) * (bw + 2), (k >> 1) * (bh + 2)) != 0;
	} else {
		int e = pic == ICON_DRAWER2 && game == 2 ? 798 : pic == ICON_PROGRAM ? (game == 2 ? 784 : 274) : -1;
		if (e < 0 || size(&r, e, &p.w, &p.h)) err = 1;
		else err = put(&p, &r, e, 0, 0) != 0;
	}
	if (!err && (p.w > 96 || p.h > 96 || p.w < 1)) err = 1;
	if (!err) {                                         /* the colours used, compacted; 0 is clear */
		memset(map, 0, sizeof map); memset(rgb, 0, sizeof rgb);
		for (i = 0; i < p.w * p.h; i++) {
			uint8_t c = p.px[i];
			if (c && !map[c]) { if (n == 256) { err = 1; break; } map[c] = (uint8_t)n;
				for (w = 0; w < 3; w++) { uint8_t v = pal.palette[3 * c + w] & 63; rgb[3 * n + w] = (uint8_t)(v << 2 | v >> 4); }   /* 6-bit VGA values */
				n++; }
			out[i] = c ? map[c] : 0;
		}
		for (i = 0; i < n * 3; i++) sel[i] = (uint8_t)(rgb[i] * 13 / 10 > 255 ? 255 : rgb[i] * 13 / 10 + 12);   /* selected: brighter */
	}
	if (!err && (which == ICON_LAUNCH || which == ICON_EDIT)) {
		static const char *const tt[4][3] = { { "GAME=1", NULL }, { "GAME=2", NULL }, { "GAME=1", "EDITOR", NULL }, { "GAME=2", "EDITOR", NULL } };
		err = amigaIconWriteFull(path, AMIGAICON_PROJECT, out, p.w, p.h, rgb, sel, n < 2 ? 2 : n, 400000,
		                         launchTool ? launchTool : "rtsigh", tt[(which == ICON_EDIT) * 2 + (game == 2)]) != 0;
	} else if (!err) err = amigaIconWrite(path, which == ICON_PROGRAM ? AMIGAICON_TOOL : AMIGAICON_DRAWER, out, p.w, p.h, rgb, sel, n < 2 ? 2 : n, 400000) != 0;
	d3grFree(&pal);
	resClose(&r);
	return err ? -1 : 0;
}

/* A game drawer gets the Workbench's own drawer icon, as any drawer made on the Amiga does
 * (the play and editor icons are the ones drawn from the game). 0 on success. */
static int drawerIcon(const char *dir)
{
#if defined(__amigaos__) || defined(__AMIGA__)
	struct Library *IconBase = OpenLibrary((CONST_STRPTR)"icon.library", 36);
	struct DiskObject *d;
	int r = -1;
	if (!IconBase) return -1;
	if ((d = GetDefDiskObject(WBDRAWER))) { r = PutDiskObject((CONST_STRPTR)dir, d) ? 0 : -1; FreeDiskObject(d); }
	CloseLibrary(IconBase);
	return r;
#else
	(void)dir;
	return -1;
#endif
}

static int have(const char *path)
{
	FILE *f = fopen(path, "rb");
	if (!f) return 0;
	fclose(f);
	return 1;
}

/* A game folder whose icon can be written: a full name (Volume:path), not the volume itself. */
static int named(const char *d, size_t *len)
{
	size_t l = strlen(d);
	while (l && d[l - 1] == '/') l--;
	*len = l;
	return l && strchr(d, ':') && d[l - 1] != ':';
}

void iconsMakeMissing(const char *argv0, const char *dir)
{
	static FoundGame found[FIND_MAX], c[FIND_MAX * 3];
	char path[FIND_PATH + 16];
	int n = findGames(argv0, found, FIND_MAX), nc = 0, k, j, made = 0;
	size_t l;
	if (dir && named(dir, &l) && (k = findGameKind(dir)) != 0) { snprintf(c[nc].dir, FIND_PATH, "%.*s", (int)l, dir); c[nc++].game = k; }
	for (k = 0; k < n; k++)
		if (named(found[k].dir, &l)) { snprintf(c[nc].dir, FIND_PATH, "%.*s", (int)l, found[k].dir); c[nc++].game = found[k].game; }
	for (k = 0, n = nc; k < n; k++) {                    /* the other game beside it: Games:WarWind, Games:WarWind2 */
		static const char *const names[] = { "WarWind", "WarWind2", "War Wind", "War Wind II", "WarWindII" };
		char parent[FIND_PATH], *s;
		unsigned i;
		snprintf(parent, sizeof parent, "%.500s", c[k].dir);
		if ((s = strrchr(parent, '/')) != NULL) s[1] = 0;
		else if ((s = strrchr(parent, ':')) != NULL) s[1] = 0;
		else continue;
		for (i = 0; i < sizeof names / sizeof *names && nc < FIND_MAX * 3; i++) {
			snprintf(c[nc].dir, FIND_PATH, "%.400s%s", parent, names[i]);
			if ((c[nc].game = findGameKind(c[nc].dir)) != 0) nc++;
		}
	}
	for (k = 0; k < nc; k++) {
		for (j = 0; j < k && strcmp(c[j].dir, c[k].dir); j++) {}
		if (j < k) continue;                            /* found twice */
		snprintf(path, sizeof path, "%.500s.info", c[k].dir);
		if (!have(path) && !drawerIcon(c[k].dir)) made++;
	}
#if defined(__amigaos__) || defined(__AMIGA__)
	{                                                   /* for each game, beside the program: an icon to play it and one to edit its maps */
		static const char *const title[] = { "", "War Wind", "War Wind II", "", "War Wind Editor", "War Wind II Editor" };
		char pd[FIND_PATH], file[FIND_PATH + 32], tool[FIND_PATH + 16];
		BPTR lock = GetProgramDir();
		int g;
		if (lock && NameFromLock(lock, (STRPTR)pd, sizeof pd)) {
			size_t pl = strlen(pd);
			const char *sep = pl && pd[pl - 1] == ':' ? "" : "/";
			const char *base = argv0 && argv0[0] ? argv0 + strlen(argv0) : NULL;
			while (base && base > argv0 && base[-1] != '/' && base[-1] != ':') base--;
			snprintf(tool, sizeof tool, "%s", base && *base ? base : "rtsigh");   /* found in the icon's own drawer */
			launchTool = tool;
			for (g = 1; g <= 5; g++) {
				int game = g > 3 ? g - 3 : g;
				if (g == 3) continue;
				for (k = 0; k < nc && c[k].game != game; k++) {}
				if (k == nc) continue;                  /* that game isn't here */
				snprintf(file, sizeof file, "%s%s%s", pd, sep, title[g]);
				snprintf(path, sizeof path, "%s.info", file);
				if (have(path)) continue;
				if (!have(file)) {                      /* the project the icon belongs to */
					FILE *f = fopen(file, "w");
					if (f) { fprintf(f, g > 3 ? "Double-click this icon to edit %s maps with RTSigh.\n" : "Double-click this icon to play %s with RTSigh.\n", title[game]); fclose(f); }
				}
				if (!iconMake(g > 3 ? ICON_EDIT : ICON_LAUNCH, c[k].dir, game, path)) made++;
			}
			launchTool = NULL;
		}
	}
#endif
	if (made) printf("rtsigh: %d icon%s made\n", made, made == 1 ? "" : "s");
}
