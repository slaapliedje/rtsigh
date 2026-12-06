#include "ww1exe.h"
#include <stdio.h>

#define DATA_FILE 0x91000                  /* the data section: file offset, address */
#define DATA_VA   0x4b0000
#define UNITS_VA  0x4b3c38

int ww1ExeUnits(const char *path, uint8_t out[WW1_UNIT_TYPES * WW1_UNIT_SIZE])
{
	FILE *f; int t;
	if (!path || !(f = fopen(path, "rb"))) return -1;
	if (fseek(f, DATA_FILE + UNITS_VA - DATA_VA, SEEK_SET) ||
	    fread(out, 1, WW1_UNIT_TYPES * WW1_UNIT_SIZE, f) != WW1_UNIT_TYPES * WW1_UNIT_SIZE) { fclose(f); return -1; }
	fclose(f);
	for (t = 0; t < WW1_UNIT_TYPES; t++)       /* every record names a game sprite: +21 = 0x8001 */
		if (out[t * WW1_UNIT_SIZE + 21] != 0x01 || out[t * WW1_UNIT_SIZE + 22] != 0x80) return -2;
	return 0;
}
