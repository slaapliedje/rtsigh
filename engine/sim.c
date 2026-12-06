#include "sim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* War Wind 1's unit table inside WW.EXE: 71 records of 32 bytes (docs/formats.md). */
#define EXE_DATA_FILE 0x91000
#define EXE_DATA_VA   0x4b0000
#define EXE_UNITS_VA  0x4b3c38
#define EXE_UNIT_SIZE 32
#define EXE_UNITS     71

static int loadStats(Sim *s, const char *exe)
{
	FILE *f; uint8_t buf[EXE_UNITS * EXE_UNIT_SIZE]; int t;
	if (!exe || !(f = fopen(exe, "rb"))) return -1;
	if (fseek(f, EXE_DATA_FILE + EXE_UNITS_VA - EXE_DATA_VA, SEEK_SET) || fread(buf, 1, sizeof buf, f) != sizeof buf) {
		fclose(f); return -1;
	}
	fclose(f);
	for (t = 0; t < EXE_UNITS; t++)                     /* every record names a game sprite: +21 = 0x8001 */
		if (buf[t * EXE_UNIT_SIZE + 21] != 0x01 || buf[t * EXE_UNIT_SIZE + 22] != 0x80) return -2;
	for (t = 0; t < EXE_UNITS; t++) {
		const uint8_t *r = buf + t * EXE_UNIT_SIZE;
		UnitStats *u = &s->stats[t];
		u->group = r[0];
		u->hp = (uint16_t)(r[1] | r[2] << 8);
		u->speed = r[3]; u->armour = r[4]; u->melee = r[5]; u->ranged = r[8];
		u->delay = r[10]; u->range = r[13]; u->sight = r[15];
		u->price = (uint16_t)(r[23] | r[24] << 8);
		u->known = 1;
	}
	return 0;
}

int simSpeedPerTick(const Sim *s, const Unit *u)
{
	/* Measured: speed 7 walks 49 px/s, speeds 9 and 10 both about 74 px/s, i.e. about 12.3 px/s
	 * per level above 3, with 10 no faster than 9 off-road. Provisional until more units are timed. */
	int level = s->stats[u->type].speed;
	if (level > 9) level = 9;
	if (level < 4) level = 4;
	return (level - 3) * 105;                           /* 12.3 px/s * 256 / 30 steps */
}

int simInit(Sim *s, World *w, const char *exe)
{
	int i, n = 0, t;
	memset(s, 0, sizeof *s);
	s->world = w;
	for (t = 0; t < 256; t++) { s->stats[t].hp = 50; s->stats[t].speed = 7; s->stats[t].range = 1; }
	if (exe && loadStats(s, exe)) fprintf(stderr, "rtsigh: no unit table in %s, using placeholder stats\n", exe);
	for (i = 0; i < w->nThing; i++) if (w->thing[i].kind == THING_UNIT) n++;
	s->unit = calloc((size_t)(n ? n : 1), sizeof *s->unit);
	if (!s->unit) return -1;
	for (i = 0; i < w->nThing; i++) {
		Thing *th = &w->thing[i];
		Unit *u;
		if (th->kind != THING_UNIT) continue;
		u = &s->unit[s->nUnit++];
		u->thing = i; u->type = th->type; u->owner = th->owner;
		u->hp = s->stats[u->type].hp;
		u->x = th->x << 8; u->y = th->y << 8;
	}
	return 0;
}

void simFree(Sim *s) { free(s->unit); memset(s, 0, sizeof *s); }

/* ---- paths: A* over squares, 8 directions, no cutting past blocked corners ---- */

static int isFree(const World *w, int x, int y)
{
	return x >= 0 && y >= 0 && x < w->gw && y < w->gh && !w->blocked[y * w->gw + x];
}

typedef struct { int32_t *g; int32_t *from; uint8_t *state; int32_t *heap; int nheap; int32_t *f; } Search;
static Search S;                                        /* reused between searches */

static void heapPush(int node)
{
	int i = S.nheap++;
	while (i > 0) {
		int p = (i - 1) / 2;
		if (S.f[S.heap[p]] <= S.f[node]) break;
		S.heap[i] = S.heap[p]; i = p;
	}
	S.heap[i] = node;
}

static int heapPop(void)
{
	int top = S.heap[0], last = S.heap[--S.nheap], i = 0;
	for (;;) {
		int c = 2 * i + 1;
		if (c >= S.nheap) break;
		if (c + 1 < S.nheap && S.f[S.heap[c + 1]] < S.f[S.heap[c]]) c++;
		if (S.f[last] <= S.f[S.heap[c]]) break;
		S.heap[i] = S.heap[c]; i = c;
	}
	if (S.nheap) S.heap[i] = last;
	return top;
}

static int dist(int ax, int ay, int bx, int by)          /* octile: straight 10, diagonal 14 */
{
	int dx = abs(ax - bx), dy = abs(ay - by);
	return dx > dy ? 10 * (dx - dy) + 14 * dy : 10 * (dy - dx) + 14 * dx;
}

/* Fills u->path from (sx, sy) to (tx, ty); if the goal can't be reached, to the reachable square
 * nearest to it. Returns the number of steps. */
static int findPath(const World *w, Unit *u, int sx, int sy, int tx, int ty)
{
	static const int dx[8] = { 1, -1, 0, 0, 1, 1, -1, -1 }, dy[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
	int n = w->gw * w->gh, best, bestH, k, budget = 20000;
	if (!S.g) {
		S.g = malloc(sizeof *S.g * (size_t)n); S.from = malloc(sizeof *S.from * (size_t)n);
		S.f = malloc(sizeof *S.f * (size_t)n); S.heap = malloc(sizeof *S.heap * (size_t)n);
		S.state = malloc((size_t)n);
		if (!S.g || !S.from || !S.f || !S.heap || !S.state) return 0;
	}
	memset(S.state, 0, (size_t)n);
	S.nheap = 0;
	best = sy * w->gw + sx; bestH = dist(sx, sy, tx, ty);
	S.g[best] = 0; S.f[best] = bestH; S.from[best] = -1; S.state[best] = 1;
	heapPush(best);
	while (S.nheap && budget--) {
		int cur = heapPop(), cx = cur % w->gw, cy = cur / w->gw, h;
		if (S.state[cur] == 2) continue;
		S.state[cur] = 2;
		h = dist(cx, cy, tx, ty);
		if (h < bestH) { bestH = h; best = cur; }
		if (!h) break;
		for (k = 0; k < 8; k++) {
			int nx = cx + dx[k], ny = cy + dy[k], nb, g;
			if (!isFree(w, nx, ny)) continue;
			if (k >= 4 && (!isFree(w, nx, cy) || !isFree(w, cx, ny))) continue;
			nb = ny * w->gw + nx;
			g = S.g[cur] + (k < 4 ? 10 : 14);
			if (S.state[nb] && g >= S.g[nb]) continue;
			S.g[nb] = g; S.f[nb] = g + dist(nx, ny, tx, ty); S.from[nb] = cur; S.state[nb] = 1;
			heapPush(nb);
		}
	}
	u->npath = 0;
	for (k = best; k >= 0 && S.from[k] >= 0; k = S.from[k]) {        /* walks back: last step first */
		if (u->npath == SIM_MAXPATH) { memmove(u->path, u->path + 1, sizeof u->path[0] * (SIM_MAXPATH - 1)); u->npath--; }
		u->path[u->npath][0] = (int16_t)(k % w->gw); u->path[u->npath][1] = (int16_t)(k / w->gw);
		u->npath++;
	}
	return u->npath;
}

/* ---- orders ---- */

void simOrderMove(Sim *s, int owner, int tx, int ty)
{
	/* Each selected unit gets its own goal: free squares spiralling out from the target. A unit
	 * that can't get there stops at the nearest square it can reach; no two units end on the same
	 * square. */
	static const int ring[][2] = { {0,0},{1,0},{0,1},{-1,0},{0,-1},{1,1},{-1,1},{-1,-1},{1,-1},
		{2,0},{0,2},{-2,0},{0,-2},{2,1},{1,2},{-1,2},{-2,1},{-2,-1},{-1,-2},{1,-2},{2,-1},
		{2,2},{-2,2},{-2,-2},{2,-2},{3,0},{0,3},{-3,0},{0,-3},{3,1},{1,3},{-1,3},{-3,1},{-3,-1},
		{-1,-3},{1,-3},{3,-1},{3,2},{2,3},{-2,3},{-3,2},{-3,-2},{-2,-3},{2,-3},{3,-2} };
	enum { NRING = sizeof ring / sizeof *ring, MAXCLAIM = 256 };
	int16_t claim[MAXCLAIM][2]; int nclaim = 0, i, r = 0;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		int sx, sy, tries;
		if (!u->selected || u->owner != owner) continue;
		sx = (u->x >> 8) / WORLD_SQ; sy = (u->y >> 8) / WORLD_SQ;
		if (u->npath) { sx = u->path[u->npath - 1][0]; sy = u->path[u->npath - 1][1]; }   /* finish the step under way */
		for (tries = 0; tries < 8 && r < NRING; tries++) {
			int gx, gy, ex, ey, c;
			do { gx = tx + ring[r][0]; gy = ty + ring[r][1]; r++; } while (r < NRING && !isFree(s->world, gx, gy));
			findPath(s->world, u, sx, sy, gx, gy);
			ex = u->npath ? u->path[0][0] : sx; ey = u->npath ? u->path[0][1] : sy;
			for (c = 0; c < nclaim && (claim[c][0] != ex || claim[c][1] != ey); c++) {}
			if (c == nclaim) {
				if (nclaim < MAXCLAIM) { claim[nclaim][0] = (int16_t)ex; claim[nclaim][1] = (int16_t)ey; nclaim++; }
				break;
			}
			u->npath = 0;                               /* taken: try the next goal */
		}
		if (!u->npath && ((u->x >> 8) != sx * WORLD_SQ || (u->y >> 8) != sy * WORLD_SQ)) {
			u->path[0][0] = (int16_t)sx; u->path[0][1] = (int16_t)sy; u->npath = 1;
		}
	}
}

/* ---- one step ---- */

static void moveUnit(Sim *s, Unit *u)
{
	int left = simSpeedPerTick(s, u);
	while (left > 0 && u->npath) {
		int32_t gx = (int32_t)u->path[u->npath - 1][0] * WORLD_SQ << 8;
		int32_t gy = (int32_t)u->path[u->npath - 1][1] * WORLD_SQ << 8;
		int32_t ddx = gx - u->x, ddy = gy - u->y, adx = abs(ddx), ady = abs(ddy);
		int32_t d = adx > ady ? adx : ady;              /* squares are reached on both axes at once */
		if (d <= left) { u->x = gx; u->y = gy; left -= d; u->npath--; continue; }
		u->x += (int32_t)((int64_t)ddx * left / d);
		u->y += (int32_t)((int64_t)ddy * left / d);
		left = 0;
	}
}

void simStep(Sim *s)
{
	int i;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		Thing *t = &s->world->thing[u->thing];
		moveUnit(s, u);
		t->x = u->x >> 8; t->y = u->y >> 8;
	}
	s->tick++;
}
