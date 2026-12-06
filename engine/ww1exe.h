/* War Wind 1's data tables inside WW.EXE (docs/formats.md): plain data, found by searching the
 * data section for known prices and sprite numbers; no code is read. Only the GOG build's
 * layout is known. */
#ifndef WW1EXE_H
#define WW1EXE_H
#include <stdint.h>

#define WW1_UNIT_TYPES 71
#define WW1_UNIT_SIZE  32

/* Reads the unit table (71 records of 32 bytes) from the WW.EXE at `path` into `out`. Returns 0,
 * or -1 if the file can't be read, -2 if the records don't look right (another build). */
int ww1ExeUnits(const char *path, uint8_t out[WW1_UNIT_TYPES * WW1_UNIT_SIZE]);
#endif
