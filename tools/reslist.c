/* reslist FILE: list entries of a War Wind RES archive with a guess at their kind. */
#include "../src/res.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
	Res r; uint32_t i, sz;
	if (argc < 2 || resOpen(&r, argv[1])) { fprintf(stderr, "usage: reslist RESFILE\n"); return 1; }
	for (i = 0; i < r.count; i++) {
		const uint8_t *e = resEntry(&r, i, &sz);
		if (sz >= 26 && !memcmp(e, "D3GR", 4))
			printf("%4u D3GR flags %04x frames %4u %8u bytes\n", i, le32(e + 4), le16(e + 24), sz);
		else if (sz >= 4 && !memcmp(e, "RIFF", 4)) printf("%4u WAV %8u bytes\n", i, sz);
		else printf("%4u ? %02x%02x%02x%02x %8u bytes\n", i, sz > 0 ? e[0] : 0, sz > 1 ? e[1] : 0, sz > 2 ? e[2] : 0, sz > 3 ? e[3] : 0, sz);
	}
	resClose(&r);
	return 0;
}
