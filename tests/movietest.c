/* movietest FILE.AVI... : decodes every picture of each movie and prints a line for it.
 * movietest -d FRAME OUT.ppm FILE.AVI : writes one picture, to compare with another decoder. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../engine/movie.h"

int main(int argc, char **argv)
{
	static Movie m;
	int a = 1, dump = -1, bad = 0;
	const char *out = NULL;
	if (argc > 3 && !strcmp(argv[1], "-d")) { dump = atoi(argv[2]); out = argv[3]; a = 4; }
	for (; a < argc; a++) {
		int f, r = 0;
		unsigned long sum = 0; size_t i;
		if (movieOpen(&m, argv[a])) { printf("%s: cannot read\n", argv[a]); bad++; continue; }
		for (f = 0; f < m.frames && !r; f++) {
			r = movieSeek(&m, f);
			if (f == dump && out) {
				FILE *o = fopen(out, "wb");
				if (o) { fprintf(o, "P6\n%d %d\n255\n", m.w, m.h); fwrite(m.rgb, 3, (size_t)m.w * (size_t)m.h, o); fclose(o); }
			}
		}
		for (i = 0; i < (size_t)m.w * (size_t)m.h * 3; i++) sum = sum * 31 + m.rgb[i];
		printf("%s: %dx%d, %d pictures at %d us, sound %d samples at %d Hz (%.1f s against %.1f s)%s, last picture %08lx\n", argv[a], m.w, m.h, m.frames, m.usPerFrame,
		       m.pcmLen, m.pcmRate, m.pcmRate ? (double)m.pcmLen / m.pcmRate : 0.0, m.frames * (m.usPerFrame / 1e6), r ? " BAD DATA" : "", sum & 0xffffffffUL);
		if (r) bad++;
		movieClose(&m);
	}
	return bad != 0;
}
