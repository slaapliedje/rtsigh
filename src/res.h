/* War Wind RES archives: a count, then count+1 little-endian offsets (the last is the file end). */
#ifndef RES_H
#define RES_H
#include <stdint.h>

typedef struct {
	uint8_t  *data;       /* whole archive in memory */
	uint32_t size;
	uint32_t count;
	uint32_t *offset;     /* count + 1 entries */
} Res;

int  resOpen(Res *r, const char *path);           /* 0 on success */
void resClose(Res *r);
const uint8_t *resEntry(const Res *r, uint32_t i, uint32_t *size);

static inline uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static inline uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
#endif
