/* The icon inside a Windows program (WW.EXE, WARWIND2.EXE): its largest RT_ICON image, read from
 * the PE file's resources. Pixels are palette indices with 0 meaning clear: the icon's own colour
 * i is i + 1 here. */
#ifndef PEICON_H
#define PEICON_H
#include <stdint.h>

typedef struct {
	int w, h, colours;                 /* colours: palette entries used, clear included */
	uint8_t px[64 * 64];               /* w * h */
	uint8_t rgb[257 * 3];              /* entry 0 unused (clear) */
} PeIcon;

int peIconRead(const char *exePath, PeIcon *ic);   /* 0 on success */
#endif
