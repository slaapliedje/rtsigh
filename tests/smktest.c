/* Decodes every Smacker film in a folder, every picture and the sound, and checks the sound is as
 * long as the pictures. Usage: smktest DIR (War Wind II's DATA/VIDS/CINE). */
#include "../engine/smacker.h"
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

int main(int argc, char **argv)
{
	DIR *d; struct dirent *e; int n = 0, bad = 0;
	if (argc < 2 || !(d = opendir(argv[1]))) { fprintf(stderr, "usage: smktest DIR\n"); return 2; }
	while ((e = readdir(d))) {
		static Smk s;
		char path[2048]; size_t l = strlen(e->d_name); long used[256] = { 0 }; int k, colours = 0;
		double secs, heard;
		if (l < 5 || strcasecmp(e->d_name + l - 4, ".SMK")) continue;
		snprintf(path, sizeof path, "%s/%s", argv[1], e->d_name);
		n++;
		if (smkOpen(&s, path)) { printf("FAIL %s: cannot open\n", e->d_name); bad++; continue; }
		{
			int q, ok = 1;
			for (q = 1; q <= 4 && ok; q++) {                /* a quarter, half, three quarters and the end: many end on black, some cut through it */
				int c = 0;
				memset(used, 0, sizeof used);
				if (smkSeek(&s, q == 4 ? s.frames - 1 : s.frames * q / 4)) { ok = 0; break; }
				for (k = 0; k < s.w * s.h; k++) used[s.pic[k]]++;
				for (k = 0; k < 256; k++) c += used[k] > 0;
				if (c > colours) colours = c;
			}
			if (!ok) { printf("FAIL %s: bad picture data\n", e->d_name); bad++; smkClose(&s); continue; }
		}
		secs = (double)s.frames * s.usPerFrame / 1e6; heard = s.pcmRate ? (double)s.pcmLen / s.pcmRate : 0;
		if (!s.pcmRate || heard < secs - 0.5 || heard > secs + 0.5 || colours < 2) {
			printf("FAIL %s: %d pictures (%.1f s), sound %.1f s, at most %d colours in a picture\n", e->d_name, s.frames, secs, heard, colours); bad++;
		} else printf("ok   %s: %dx%d, %d pictures, %.1f s, sound %.1f s\n", e->d_name, s.w, s.h, s.frames, secs, heard);
		smkClose(&s);
	}
	closedir(d);
	printf("%d films, %d failed\n", n, bad);
	return bad || !n;
}
