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

#define WALK_STEP (6 << 8)             /* the walk cycle moves on a frame every 6 px (seen) */

static void setFrame(Sim *s, Unit *u)
{
	static const uint8_t base[8] = { 0, 4, 8, 12, 16, 12, 8, 4 };
	Thing *t = &s->world->thing[u->thing];
	if (!u->animates) return;
	t->frame = (uint16_t)(base[u->facing] + (u->walked / WALK_STEP) % 4);
	t->mirror = u->facing > 4;
}

static int facingOf(int32_t dx, int32_t dy)
{
	/* 8 directions; a step is straight when one axis is under half the other */
	int sx = dx > 0 ? 1 : dx < 0 ? -1 : 0, sy = dy > 0 ? 1 : dy < 0 ? -1 : 0;
	int32_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
	if (ay * 2 < ax) sy = 0;
	if (ax * 2 < ay) sx = 0;
	static const int8_t map[3][3] = { { 7, 0, 1 }, { 6, -1, 2 }, { 5, 4, 3 } };   /* [sy+1][sx+1] */
	return map[sy + 1][sx + 1];
}

int simSpeedPerTick(const Sim *s, const Unit *u)
{
	/* Measured: speed 7 walks 49 px/s, speeds 9 and 10 both about 74 px/s, i.e. about 12.3 px/s
	 * per level above 3. The help: off-road at most 9, rock road +1 (at most 9), paved road +2 (at
	 * most 10), forest -1 except for the Eaggra. Provisional until more units are timed. */
	const World *w = s->world;
	int level = s->stats[u->type].speed, cap = 9;
	int gx = u->nx >= 0 ? u->nx : u->sx, gy = u->nx >= 0 ? u->ny : u->sy;     /* the square it walks into */
	uint8_t g = w->ground[gy * w->gw + gx];
	if (g & GROUND_PAVED) { level += 2; cap = 10; }
	else if (g & GROUND_ROCKROAD) level += 1;
	else if ((g & GROUND_FOREST) && !(u->type >= 32 && u->type <= 41)) level -= 1;   /* 32-41: Eaggra */
	if (level > cap) level = cap;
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
	s->occ = calloc((size_t)w->gw * w->gh, sizeof *s->occ);
	if (!s->unit || !s->occ) return -1;
	for (i = 0; i < w->nThing; i++) {
		Thing *th = &w->thing[i];
		Unit *u;
		if (th->kind != THING_UNIT) continue;
		u = &s->unit[s->nUnit++];
		u->thing = i; u->type = th->type; u->owner = th->owner;
		u->hp = s->stats[u->type].hp;
		u->x = th->x << 8; u->y = th->y << 8;
		u->sx = (int16_t)(th->x / WORLD_SQ); u->sy = (int16_t)(th->y / WORLD_SQ); u->nx = u->ny = -1;
		s->occ[u->sy * w->gw + u->sx] = (uint16_t)(s->nUnit);       /* 1 + index */
		u->swims = (w->ground[u->sy * w->gw + u->sx] & GROUND_WATER) != 0;
		/* Unit sprite sets (not creatures): 5 directions x 4 walk frames, N, NE, E, SE, S; the
		 * west side is the east side mirrored. Seen in the game: they start facing east. */
		u->animates = s->stats[u->type].group != 11 && th->set && th->set->count >= 20;
		u->facing = 2; u->walked = 2 * WALK_STEP;
		setFrame(s, u);
	}
	return 0;
}

void simFree(Sim *s) { free(s->unit); free(s->occ); memset(s, 0, sizeof *s); }

/* ---- paths: A* over squares, 8 directions, no cutting past blocked corners ---- */

static int canStand(const World *w, const Unit *u, int x, int y)
{
	if (x < 0 || y < 0 || x >= w->gw || y >= w->gh) return 0;
	if (u->swims) return (w->ground[y * w->gw + x] & GROUND_WATER) != 0;
	return !w->blocked[y * w->gw + x];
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
 * nearest to it. avoid: also go round units standing still. Returns the number of steps. */
/* A unit other than u standing still on (x, y)? */
static int standing(const Sim *s, const Unit *u, int x, int y)
{
	uint16_t o = s->occ[y * s->world->gw + x];
	return o && &s->unit[o - 1] != u && !s->unit[o - 1].npath;
}

static int findPath(const Sim *s, Unit *u, int sx, int sy, int tx, int ty, int avoid)
{
	const World *w = s->world;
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
			if (!canStand(w, u, nx, ny) || (avoid && standing(s, u, nx, ny))) continue;
			if (k >= 4 && (!canStand(w, u, nx, cy) || !canStand(w, u, cx, ny))) continue;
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

/* The k-th square of a square spiral around (0, 0): rings of growing radius. */
static void spiral(int k, int *dx, int *dy)
{
	int r = 0, side, pos;
	if (k == 0) { *dx = *dy = 0; return; }
	while ((2 * r + 1) * (2 * r + 1) <= k) r++;
	pos = k - (2 * r - 1) * (2 * r - 1);               /* 0 .. 8r-1 around ring r */
	side = pos / (2 * r); pos %= 2 * r;
	switch (side) {
	case 0: *dx = r; *dy = -r + 1 + pos; break;
	case 1: *dx = r - 1 - pos; *dy = r; break;
	case 2: *dx = -r; *dy = r - 1 - pos; break;
	default: *dx = -r + 1 + pos; *dy = -r; break;
	}
}

void simOrderMove(Sim *s, int owner, int tx, int ty)
{
	/* Each selected unit heads for a free square spiralling out from the target. A unit that
	 * can't get there stops at the nearest square it can reach; no two units end on the same
	 * square. */
	enum { MAXCLAIM = 256, MAXK = 31 * 31 };
	int16_t claim[MAXCLAIM][2]; int nclaim = 0, i, next = 0;
	for (i = 0; i < s->nUnit; i++) {
		Unit *u = &s->unit[i];
		int sx, sy, k, tries = 0;
		if (!u->selected || u->owner != owner) continue;
		sx = u->nx >= 0 ? u->nx : u->sx; sy = u->nx >= 0 ? u->ny : u->sy;   /* finish the step under way */
		u->npath = 0; u->wait = 0;
		for (k = next; k < MAXK && tries < 8; k++) {
			int gx, gy, ex, ey, c, dx, dy;
			spiral(k, &dx, &dy); gx = tx + dx; gy = ty + dy;
			if (!canStand(s->world, u, gx, gy)) continue;
			for (c = 0; c < nclaim && (claim[c][0] != gx || claim[c][1] != gy); c++) {}
			if (c < nclaim) continue;                       /* another unit's goal */
			tries++;
			findPath(s, u, sx, sy, gx, gy, 0);
			ex = u->npath ? u->path[0][0] : sx; ey = u->npath ? u->path[0][1] : sy;
			for (c = 0; c < nclaim && (claim[c][0] != ex || claim[c][1] != ey); c++) {}
			if (c == nclaim) {
				if (nclaim < MAXCLAIM) { claim[nclaim][0] = (int16_t)ex; claim[nclaim][1] = (int16_t)ey; nclaim++; }
				if (ex == gx && ey == gy && k == next) next = k + 1;   /* reached goals are used up in order */
				break;
			}
			u->npath = 0;                                   /* would end where another does */
		}
		if (u->nx >= 0) {                                   /* the step under way comes first */
			if (u->npath == SIM_MAXPATH) { memmove(u->path, u->path + 1, sizeof u->path[0] * (SIM_MAXPATH - 1)); u->npath--; }
			u->path[u->npath][0] = u->nx; u->path[u->npath][1] = u->ny; u->npath++;
		}
	}
}

/* ---- one step ---- */

#define WAIT_STEPS 15                  /* wait this long (0.5 s) for a walking unit to clear a square */

static void moveUnit(Sim *s, Unit *u)
{
	const World *w = s->world;
	uint16_t me = (uint16_t)(u - s->unit + 1);
	int left = simSpeedPerTick(s, u);
	while (left > 0 && u->npath) {
		int px = u->path[u->npath - 1][0], py = u->path[u->npath - 1][1];
		int32_t gx, gy, ddx, ddy, adx, ady, d;
		int f;
		if (u->nx < 0) {                                /* on its square: may it step into the next? */
			uint16_t o = s->occ[py * w->gw + px];
			if (o && o != me) {
				const Unit *other = &s->unit[o - 1];
				if (u->npath == 1 && !other->npath) { u->npath = 0; s->stops++; break; }   /* someone stands on the goal */
				if (other->npath && ++u->wait < WAIT_STEPS) { s->waits++; break; }   /* it is walking: wait */
				u->wait = 0; s->detours++;                                     /* go round */
				findPath(s, u, u->sx, u->sy, u->path[0][0], u->path[0][1], 1);
				break;
			}
			u->wait = 0;
			s->occ[py * w->gw + px] = me;
			u->nx = (int16_t)px; u->ny = (int16_t)py;
		}
		gx = (int32_t)px * WORLD_SQ << 8; gy = (int32_t)py * WORLD_SQ << 8;
		ddx = gx - u->x; ddy = gy - u->y; adx = abs(ddx); ady = abs(ddy);
		d = adx > ady ? adx : ady;                      /* squares are reached on both axes at once */
		f = facingOf(ddx, ddy);
		if (f >= 0) u->facing = (uint8_t)f;
		if (d <= left) {                                /* arrived: let go of the square behind */
			u->x = gx; u->y = gy; left -= d; u->walked += d; u->npath--;
			if (s->occ[u->sy * w->gw + u->sx] == me) s->occ[u->sy * w->gw + u->sx] = 0;
			u->sx = (int16_t)px; u->sy = (int16_t)py; u->nx = u->ny = -1;
			continue;
		}
		u->x += (int32_t)((int64_t)ddx * left / d);
		u->y += (int32_t)((int64_t)ddy * left / d);
		u->walked += left;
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
		setFrame(s, u);
	}
	s->tick++;
}
