/* Minimal PNG writer for the inspection tools (8-bit RGBA). */
#ifndef PNG_WRITE_H
#define PNG_WRITE_H
#include <stdint.h>
int pngWriteRGBA(const char *path, const uint8_t *rgba, unsigned w, unsigned h);
#endif
