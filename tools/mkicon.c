/* mkicon: RTSigh's own Amiga icons (no game art): a whirlwind on a dark sky, as a drawer icon for
 * the release archive's folder and a tool icon for the program.
 *   mkicon OUT.info drawer|tool|install
 * install: a project icon for the Installer script (default tool Installer, its tool types). */
#include "../src/amigaicon.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 48
#define H 48

int main(int argc, char **argv)
{
	/* 1 frame, 2 sky, 3 sky low, 4-7 the wind from dark to light */
	static const uint8_t rgb[8 * 3] = { 0,0,0, 20,22,30, 34,48,84, 52,70,110, 90,120,150, 140,170,190, 190,210,225, 240,245,250 };
	static const uint8_t sel[8 * 3] = { 0,0,0, 20,22,30, 60,80,130, 80,104,150, 130,160,190, 175,200,215, 215,230,240, 255,255,255 };
	uint8_t px[W * H];
	int x, y, k, tool;
	static const char *const installTypes[] = { "APPNAME=RTSigh", "MINUSER=AVERAGE", "DEFUSER=AVERAGE", NULL };
	if (argc != 3 || (strcmp(argv[2], "drawer") && strcmp(argv[2], "tool") && strcmp(argv[2], "install"))) { fprintf(stderr, "usage: mkicon OUT.info drawer|tool|install\n"); return 2; }
	tool = !strcmp(argv[2], "tool");
	for (y = 0; y < H; y++)
		for (x = 0; x < W; x++) {
			int edge = x == 0 || y == 0 || x == W - 1 || y == H - 1;
			if ((x < 2 || x > W - 3) && (y < 2 || y > H - 3)) px[y * W + x] = 0;   /* rounded corners */
			else px[y * W + x] = edge ? 1 : (y > H * 2 / 3 ? 3 : 2);
		}
	/* the funnel: rings stacked from a wide top to a narrow foot, swaying a little */
	for (k = 0; k < 26; k++) {
		double t = k / 25.0, cy = 8 + t * 32, rx = 17 - t * 14, ry = 2.2 - t * 1.2, cx = W / 2 + sin(t * 3.4) * 4;
		int s;
		for (s = 0; s < 64; s++) {
			double a = s * 6.2831853 / 64;
			int px_ = (int)lround(cx + cos(a) * rx), py = (int)lround(cy + sin(a) * ry);
			int c = 4 + (int)((1 - t) * 2.5) + (sin(a) > 0);
			if (c > 7) c = 7;
			if (px_ > 1 && px_ < W - 2 && py > 1 && py < H - 2) px[py * W + px_] = (uint8_t)c;
		}
	}
	for (x = 6; x < W - 6; x++) if ((x * 7) % 5 < 3) px[(H - 6) * W + x] = 4;   /* dust at the foot */
	if (getenv("MKICON_PPM")) {                       /* a picture of it, to look at */
		FILE *f = fopen(getenv("MKICON_PPM"), "wb");
		if (f) { fprintf(f, "P6 %d %d 255\n", W, H); for (k = 0; k < W * H; k++) fwrite(&rgb[px[k] * 3], 3, 1, f); fclose(f); }
	}
	if (!strcmp(argv[2], "install") ? amigaIconWriteFull(argv[1], AMIGAICON_PROJECT, px, W, H, rgb, sel, 8, 0, "Installer", installTypes)
	    : amigaIconWrite(argv[1], tool ? AMIGAICON_TOOL : AMIGAICON_DRAWER, px, W, H, rgb, sel, 8, 400000)) { fprintf(stderr, "mkicon: cannot write %s\n", argv[1]); return 1; }
	return 0;
}
