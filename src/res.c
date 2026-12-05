#include "res.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int resOpen(Res *r, const char *path)
{
	FILE *f = fopen(path, "rb");
	uint32_t i;
	memset(r, 0, sizeof *r);
	if (!f) return -1;
	fseek(f, 0, SEEK_END); r->size = (uint32_t)ftell(f); fseek(f, 0, SEEK_SET);
	r->data = malloc(r->size);
	if (!r->data || fread(r->data, 1, r->size, f) != r->size) { fclose(f); resClose(r); return -2; }
	fclose(f);
	r->count = le32(r->data);
	if (r->count == 0 || 4 + (r->count + 1) * 4 > r->size) { resClose(r); return -3; }
	r->offset = malloc((r->count + 1) * sizeof(uint32_t));
	for (i = 0; i <= r->count; i++) r->offset[i] = le32(r->data + 4 + i * 4);
	r->offset[r->count] = r->size;            /* last entry runs to the end of the file */
	for (i = 0; i < r->count; i++)
		if (r->offset[i] > r->offset[i + 1] || r->offset[i + 1] > r->size) { resClose(r); return -4; }
	return 0;
}

void resClose(Res *r) { free(r->data); free(r->offset); memset(r, 0, sizeof *r); }

const uint8_t *resEntry(const Res *r, uint32_t i, uint32_t *size)
{
	if (i >= r->count) return NULL;
	*size = r->offset[i + 1] - r->offset[i];
	return r->data + r->offset[i];
}
