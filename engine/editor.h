/* The map editor (ours; docs/editor.md): a screen inside RTSigh that opens a map, lets the
 * terrain and the ground be painted, and saves the game's own level file in the player's own
 * folder. Its look is ours: the game's map view, its font, and a plain panel. */
#ifndef EDITOR_H
#define EDITOR_H
#include "gfx.h"
#include "view.h"
#include "world.h"
#include "../src/level.h"
#include "../platform/plat.h"

#define EDITOR_MAPS 160
enum { EDITOR_STAY, EDITOR_LEAVE };
enum { ED_LIST, ED_MAP };
enum { TOOL_TERRAIN, TOOL_GROUND, TOOL_COUNT };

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
	uint8_t black, panel, edge, mark, wet, shore;   /* colours of the panel and marks, picked from the world's palette */
	World look; int lookOk;            /* the world the list is drawn with (the first map), for its palette and font */
} Editor;

int  editorOpen(Editor *e, const char *dir, int two, const char *own);   /* the list; 0, -1 no maps */
int  editorStep(Editor *e, Input *in);
void editorDraw(Editor *e, Surface *out, const Input *in);
const uint8_t *editorPalette(const Editor *e);
void editorClose(Editor *e);
#endif
