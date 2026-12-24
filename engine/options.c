#include <stdio.h>
#include <string.h>
#include "options.h"

/* The names WW.EXE stores them under; ours after them. */
static const char *const name[OPT_COUNT] = {
	"Game Speed", "Opponent Difficulty", "Screen Scroll Speed", "Cinematic Subtitles",
	"Enemy Health Bars", "Show Tips", "Full Screen Cinematics",
	"Sound FX Status", "Sound FX Volume", "Music Volume", "Music Status", "Music Selection", "MIDI Music", "Smooth Fog",
	"Screen Width", "Screen Height", "VSync", "Fullscreen", "Fix Computer Players", "Command Strip", "Computers Fight Each Other", "Own Computer Players", "Even Pixels",
};
/* WW.EXE's defaults (the tips' default is assumed); smooth fog on, as before the option existed;
 * the selection's commands in the bottom bar, as newer games do (off: the original's right click). */
static const int deflt[OPT_COUNT] = { 3, 2, 1, 0, 0, 1, 1, 1, 64, 64, 1, 0, 0, 1, 640, 480, 1, 0, 0, 1, 0, 0, 1 };

void optionsDefault(Options *o) { memcpy(o->v, deflt, sizeof o->v); o->midiPort[0] = 0; }
int  optionsMax(int k) { return k <= OPT_SCROLL ? 5 : k == OPT_SFXVOL || k == OPT_MUSICVOL ? 64 : k == OPT_TRACK ? 9 : k == OPT_WIDTH ? 7680 : k == OPT_HEIGHT ? 4320 : 1; }
int  optionsMin(int k) { return k == OPT_WIDTH ? 640 : k == OPT_HEIGHT ? 480 : 0; }

int optionsLoad(Options *o, const char *path)
{
	char line[128];
	FILE *f;
	optionsDefault(o);
	if (!path || !(f = fopen(path, "r"))) return -1;
	while (fgets(line, sizeof line, f)) {
		char *eq = strchr(line, '=');
		int k, v;
		if (!eq) continue;
		*eq = 0;
		if (!strcmp(line, "MIDI Port")) { char *e = eq + 1 + strcspn(eq + 1, "\r\n"); *e = 0; snprintf(o->midiPort, sizeof o->midiPort, "%s", eq + 1); continue; }
		if (sscanf(eq + 1, "%d", &v) != 1) continue;
		for (k = 0; k < OPT_COUNT; k++)
			if (!strcmp(line, name[k]) && v >= optionsMin(k) && v <= optionsMax(k)) o->v[k] = v;
	}
	fclose(f);
	return 0;
}

int optionsSave(const Options *o, const char *path)
{
	FILE *f;
	int k;
	if (!path || !(f = fopen(path, "w"))) return -1;
	for (k = 0; k < OPT_COUNT; k++) fprintf(f, "%s=%d\n", name[k], o->v[k]);
	fprintf(f, "MIDI Port=%s\n", o->midiPort);
	return fclose(f) ? -1 : 0;
}

/* The hit chance before modifiers: the human's units and everyone else's get their own table,
 * by Opponent Difficulty 0-5. WW.EXE: the default (2) gives both the help's 70 %; WARWIND2.EXE
 * (0x4c3be0 and 0x4c3bc8): 65 at the default. */
int optionsHitChance(const Options *o, int game, int human)
{
	static const int mine[6] = { 90, 80, 70, 70, 60, 55 }, theirs[6] = { 55, 65, 70, 70, 80, 90 };
	static const int mine2[6] = { 90, 78, 65, 65, 60, 55 }, theirs2[6] = { 55, 65, 65, 65, 80, 90 };
	int d = o ? o->v[OPT_DIFFICULTY] : 2;
	if (game == 2) return human ? mine2[d] : theirs2[d];
	return human ? mine[d] : theirs[d];
}

/* War Wind: the damage a unit takes changes by a percentage by Opponent Difficulty, one table
 * for the human's units and one for everyone else's (WW.EXE 0x4b6daa and 0x4b6db6, used at
 * 0x45c793; 0 at the default and in a network game). War Wind II has none. */
int optionsHarm(const Options *o, int game, int human)
{
	static const int mine[6] = { -10, -10, 0, 0, 10, 15 }, theirs[6] = { 10, 0, 0, -10, -10, -10 };
	int d = o ? o->v[OPT_DIFFICULTY] : 2;
	if (game == 2) return 0;
	return human ? mine[d] : theirs[d];
}
