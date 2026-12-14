/* wwicon: Amiga icons.
 *   wwicon --art program|drawer1|drawer2 GAMEDIR 1|2 OUT.info
 *     the icons rtsigh makes on the Amiga, from the game's own pictures (engine/icons.c)
 *   wwicon EXE OUT.info tool|drawer [SCALE]: from a Windows program's own icon
 * The program's largest icon (WW.EXE, WARWIND2.EXE: 32 x 32, 16 colours), SCALE times as large
 * (default 2, pixels kept sharp); a tool icon has a stack of 400000 (what rtsigh needs). */
#include "../src/peicon.h"
#include "../src/amigaicon.h"
#include "../engine/icons.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
	static PeIcon ic;
	static uint8_t big[256 * 256];
	int sc = argc > 4 ? atoi(argv[4]) : 2, x, y, tool;
	if (argc == 6 && !strcmp(argv[1], "--art")) {
		int which = !strcmp(argv[2], "program") ? ICON_PROGRAM : !strcmp(argv[2], "drawer1") ? ICON_DRAWER1 : !strcmp(argv[2], "drawer2") ? ICON_DRAWER2 : -1;
		if (which < 0 || iconMake(which, argv[3], atoi(argv[4]), argv[5])) { fprintf(stderr, "wwicon: cannot make %s from %s\n", argv[5], argv[3]); return 1; }
		printf("wwicon: %s\n", argv[5]);
		return 0;
	}
	if (argc < 4 || (strcmp(argv[3], "tool") && strcmp(argv[3], "drawer"))) { fprintf(stderr, "usage: wwicon EXE OUT.info tool|drawer [SCALE]\n"); return 2; }
	tool = !strcmp(argv[3], "tool");
	if (peIconRead(argv[1], &ic)) { fprintf(stderr, "wwicon: no icon in %s\n", argv[1]); return 1; }
	if (sc < 1) sc = 1;
	while (ic.w * sc > 256 || ic.h * sc > 256) sc--;
	for (y = 0; y < ic.h * sc; y++)
		for (x = 0; x < ic.w * sc; x++) big[y * ic.w * sc + x] = ic.px[(y / sc) * ic.w + x / sc];
	if (amigaIconWrite(argv[2], tool ? AMIGAICON_TOOL : AMIGAICON_DRAWER, big, ic.w * sc, ic.h * sc, ic.rgb, NULL, ic.colours, 400000)) { fprintf(stderr, "wwicon: cannot write %s\n", argv[2]); return 1; }
	printf("wwicon: %s, %dx%d in %d colours\n", argv[2], ic.w * sc, ic.h * sc, ic.colours);
	return 0;
}
