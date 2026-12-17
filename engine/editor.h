/* The map editor (ours; docs/editor.md): a screen inside RTSigh that opens a map, lets the
 * terrain and the ground be painted, and saves the game's own level file in the player's own
 * folder. Its look is ours: the game's map view, its font, and a plain panel. */
#ifndef EDITOR_H
#define EDITOR_H
#include "gfx.h"
#include "view.h"
#include "world.h"
#include "scenario.h"
#include "../src/level.h"
#include "../platform/plat.h"

#define EDITOR_MAPS 160
enum { EDITOR_STAY, EDITOR_LEAVE, EDITOR_TRY };   /* TRY: saved; play savePath, then open the editor on it again */
enum { ED_LIST, ED_MAP, ED_PLAYERS };
enum { TOOL_TERRAIN, TOOL_GROUND, TOOL_OBJECT, TOOL_ERASE, TOOL_COUNT };
#define EDITOR_KINDS 640

/* What the Objects tool puts down: an object of each class and type found on the game's maps */
typedef struct { LevelTemplate t; char name[40]; } EditorKind;

typedef struct {
	char dir[1024];                    /* the game's folder */
	char own[1024];                    /* the player's maps folder, ending in a separator */
	int two;                           /* War Wind II */
	int screen;
	/* the list of maps to open */
	char label[EDITOR_MAPS][64], path[EDITOR_MAPS][1024]; uint8_t mine[EDITOR_MAPS];
	int nMaps, sel, top;
	char title[64][64], titleMap[64][32]; int nTitles;   /* War Wind: the scenario files' titles of the network maps */
	/* the map open */
	Level lev; World world; int open;
	View view;
	char name[64];                     /* shown */
	char savePath[1024];               /* where Save writes */
	int changed;                       /* not saved since the last change */
	int stale; uint32_t staleSince;    /* the bytes changed since the world was made from them */
	int tool, brush;                   /* brush: squares (or cells) a side, 1-4 */
	int choice[TOOL_COUNT];
	int fresh;                         /* a press that began on the map: the stroke goes on while held */
	int lastX, lastY;                  /* where the stroke was last painted, map pixels */
	int warned;                        /* Escape with changes not saved: said once */
	int8_t water[32];                  /* War Wind: base tile b is water (1), land (0), not on the map (-1): from the map's own squares */
	char line[160]; uint32_t lineUntil;
	int palChanged;                    /* the palette to show is world.palette */
	uint8_t black, panel, edge, mark, wet, shore, bad;   /* colours of the panel and marks, picked from the world's palette */
	World look; int lookOk;            /* the world the list is drawn with (the first map), for its palette and font, */
	D3gr listFont; int listFontOk;     /* or, quicker, the font from the menus' archive and their palette */
	uint8_t listPal[768];
	EditorKind *kind; int nKinds, kindsTried;   /* gathered when the Objects tool is first used */
	unsigned owner;                    /* the owner the Objects tool gives, as the file stores it */
	Scenario sc; int scOk;             /* War Wind: the players' set-up, from the scenario file beside the map (or the game's for it) */
	int setupChanged;                  /* War Wind: the scenario differs from the file */
	int team[9];                       /* War Wind: the players' sides as the page shows them, 0 none, 1-4 A-D */
} Editor;

/* The list; 0, -1 no maps. r1 and pal, when given, are the menus' RES.001 and palette: the list
 * is drawn with them instead of loading a map for its font and palette (a whole RES.001: half a
 * minute on a V4). */
int  editorOpen(Editor *e, const char *dir, int two, const char *own, const Res *r1, const uint8_t *pal);
int  editorStep(Editor *e, Input *in);
int  editorOpenPath(Editor *e, const char *path);                   /* the map at path, from the list; 0, -1 not there */
void editorDraw(Editor *e, Surface *out, const Input *in);
const uint8_t *editorPalette(const Editor *e);
void editorClose(Editor *e);
#endif
