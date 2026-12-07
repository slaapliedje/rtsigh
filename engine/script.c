#include "script.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* WW.EXE's code section and the setup routine's parts (docs/formats.md) */
#define CODE_FILE   0x400
#define CODE_ADDR   0x410000
#define CODE_SIZE   0x90c00
#define ROUTINE     0x46060c   /* the setup routine */
#define COMMON_END  0x460688   /* the end of its common start */
#define ROUTINE_END 0x4682d3    /* the routine's common exit: a mission's part ends with a jump there */
#define CASE_TABLE  0x4604e0    /* the routine's jump table, one entry per mission number - 1 */
#define CASES       0x4b
#define HUMAN_BYTE  0x4b342c    /* the player at the machine */
#define CALL_SIDE   0x457920
#define CALL_GROUP  0x45ec2c
#define CALL_NODE   0x45e500
#define CALL_TRIG   0x4603dc
#define CALL_SQUAD  0x42b314
#define CALL_FLAG   0x424204
#define CALL_ALLOC  0x41056c
#define CALL_AT     0x423e58    /* the object of a class on a square */
#define CALL_ADD    0x45ea50    /* adds an object to the list kept at an address */
#define STACK_SLOTS 256
#define SIDE_LEADER 0x544091    /* + 0x101 * side: the side's leader (a word) */
#define OBJ_X_DWORD 0x5044a2    /* + 0x7c * object: its x in the high word */
#define OBJ_Y_DWORD 0x5044a4

typedef struct {
	const uint8_t *code;
	ScriptVal r[8];                      /* eax ecx edx ebx esp ebp esi edi */
	ScriptVal mem[STACK_SLOTS];          /* the stack, by (offset + 4 * STACK_SLOTS / 2) / 4 */
	int esp;                             /* bytes below the start */
	MissionScript *s;
} Run;

enum { EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI };
#define SV_ADDR 100                      /* a stack address (lea), v = its offset from the start */

static ScriptVal V(int t, int32_t v) { ScriptVal x; x.t = (uint8_t)t; x.v = v; return x; }
static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static ScriptVal *slot(Run *r, int off)          /* the stack word at esp-relative byte offset off */
{
	int a = r->esp + off, k;
	if (a & 3) return NULL;
	k = a / 4 + STACK_SLOTS / 2;
	return k >= 0 && k < STACK_SLOTS ? &r->mem[k] : NULL;
}

/* An operand from a ModRM byte: a register, or memory [base + disp] (index registers are kept
 * apart: a memory operand with an index is never one we follow). Returns its length after the
 * ModRM byte. */
typedef struct { int isReg, reg, base, index, disp, abs; } Opd;
static int modrm(const uint8_t *p, Opd *o)
{
	int mod = p[0] >> 6, rm = p[0] & 7, n = 1;
	memset(o, 0, sizeof *o); o->base = o->index = -1;
	if (mod == 3) { o->isReg = 1; o->reg = rm; return 1; }
	if (rm == 4) {                                    /* SIB */
		int sib = p[1], base = sib & 7, idx = sib >> 3 & 7;
		n = 2;
		if (idx != 4) o->index = idx;
		if (base == 5 && mod == 0) { o->disp = (int32_t)rd32(p + n); n += 4; o->abs = 1; }
		else o->base = base;
	} else if (rm == 5 && mod == 0) { o->disp = (int32_t)rd32(p + 1); o->abs = 1; return 5; }
	else o->base = rm;
	if (mod == 1) { o->disp = (int8_t)p[n]; n += 1; }
	else if (mod == 2) { o->disp = (int32_t)rd32(p + n); n += 4; }
	return n;
}

static int isStack(const Opd *o) { return !o->isReg && o->base == ESP && o->index < 0 && !o->abs; }

static ScriptVal readOpd(Run *r, const Opd *o)
{
	if (o->isReg) return o->reg == ESP ? V(SV_ADDR, r->esp) : r->r[o->reg];
	if (isStack(o)) { ScriptVal *v = slot(r, o->disp); return v ? *v : V(SV_UNKNOWN, 0); }
	if (o->abs && o->index < 0 && o->disp >= SIDE_LEADER && (o->disp - SIDE_LEADER) % 0x101 == 0) return V(SV_LEADER, (o->disp - SIDE_LEADER) / 0x101);
	if (o->index >= 0 && r->r[o->index].t == SV_LEADER && (o->disp == OBJ_X_DWORD || o->disp == OBJ_Y_DWORD))
		return V(o->disp == OBJ_X_DWORD ? SV_LEADER_X : SV_LEADER_Y, r->r[o->index].v);
	if (o->base >= 0 && o->index < 0 && (o->disp == 4 || o->disp == 0) && r->r[o->base].t == SV_GROUP) return r->r[o->base];   /* walking a group list, or reading its element */
	return V(SV_UNKNOWN, 0);
}

static void writeOpd(Run *r, const Opd *o, ScriptVal v)
{
	MissionScript *s = r->s;
	if (o->isReg) { r->r[o->reg] = v; return; }
	if (isStack(o)) { ScriptVal *d = slot(r, o->disp); if (d) *d = v; return; }
	if (o->base < 0 || o->index >= 0) return;
	{
		ScriptVal b = r->r[o->base];
		if (b.t == SV_POINT && o->disp == 0 && v.t == SV_GROUP) r->r[o->base] = v;   /* a group's elements copied into a new list: a copy of the group */
		else if (b.t == SV_NODE && o->disp == 8) s->node[b.v].next = v.t == SV_NODE ? v.v : -1;
		else if (b.t == SV_GROUP && o->disp == 4 && v.t == SV_GROUP && v.v != b.v) {
			int g = b.v, n = 0;
			while (s->group[g].next >= 0 && n++ < SCRIPT_GROUPS) g = s->group[g].next;
			if (g != v.v) s->group[g].next = v.v;
		} else if (b.t == SV_ADDR && o->disp == 0) {     /* through a stack address made by lea */
			ScriptVal *d = slot(r, b.v - r->esp);
			if (d) *d = v;
		}
	}
}

static int addOp(MissionScript *s, int op, int a, int b, int c, int d, int e, int f)
{
	ScriptOp *o;
	if (s->nOp >= SCRIPT_OPS) return -1;
	o = &s->op[s->nOp++];
	o->op = op; o->a = a; o->b = b; o->c = c; o->d = d; o->e = e; o->f = f;
	return 0;
}

static int intOf(ScriptVal v) { return v.t == SV_INT ? v.v : v.t == SV_HUMAN ? -2 : -1; }

static void call(Run *r, uint32_t target)
{
	MissionScript *s = r->s;
	ScriptVal st[3], res = V(SV_UNKNOWN, 0);
	int i, nst = target == CALL_GROUP ? 3 : target == CALL_TRIG ? 2 : 0;
	for (i = 0; i < nst; i++) { ScriptVal *v = slot(r, 4 * i); st[i] = v ? *v : V(SV_UNKNOWN, 0); }
	switch (target) {
	case CALL_NODE:
		if (s->nNode < SCRIPT_NODES) {
			ScriptNode *n = &s->node[s->nNode];
			n->val = r->r[EAX]; n->kind = intOf(r->r[EDX]); n->next = -1;
			res = V(SV_NODE, s->nNode++);
		}
		break;
	case CALL_GROUP:
		if (s->nGroup < SCRIPT_GROUPS) {
			ScriptGroup *g = &s->group[s->nGroup];
			g->owner = intOf(r->r[EDX]); g->cls = intOf(r->r[EAX]); g->type = intOf(r->r[EBX]);
			g->x0 = intOf(r->r[ECX]); g->y0 = intOf(st[0]); g->x1 = intOf(st[1]); g->y1 = intOf(st[2]);
			g->next = -1;
			res = V(SV_GROUP, s->nGroup++);
		}
		break;
	case CALL_AT:                                       /* a group of the one square, whoever owns it */
		if (s->nGroup < SCRIPT_GROUPS && r->r[EDX].t == SV_INT && r->r[EBX].t == SV_INT) {
			ScriptGroup *g = &s->group[s->nGroup];
			g->owner = -1; g->cls = intOf(r->r[EAX]); g->type = -1;
			g->x0 = g->x1 = r->r[EDX].v; g->y0 = g->y1 = r->r[EBX].v; g->next = -1;
			res = V(SV_GROUP, s->nGroup++);
		}
		break;
	case CALL_ADD:
		if (r->r[EAX].t == SV_ADDR && r->r[EDX].t == SV_GROUP) {
			ScriptVal *d = slot(r, r->r[EAX].v - r->esp);
			if (d && d->t == SV_GROUP && d->v != r->r[EDX].v) {
				int g = d->v, n = 0;
				while (s->group[g].next >= 0 && n++ < SCRIPT_GROUPS) g = s->group[g].next;
				s->group[g].next = r->r[EDX].v;
			} else if (d) *d = r->r[EDX];
		}
		break;
	case CALL_ALLOC:                                    /* a point (two words), filled in after */
		if (s->nPoint < SCRIPT_NODES) { s->point[s->nPoint].x = s->point[s->nPoint].y = -1; res = V(SV_POINT, s->nPoint++); }
		break;
	case CALL_SIDE:
		if (s->nSide < SCRIPT_SIDES) {
			s->side[s->nSide].side = intOf(r->r[EAX]); s->side[s->nSide].mode = intOf(r->r[EDX]);
			s->side[s->nSide].flags = intOf(r->r[EBX]); s->nSide++;
		}
		break;
	case CALL_TRIG:
		addOp(s, SOP_TRIGGER, intOf(r->r[EAX]), intOf(r->r[EDX]), r->r[EBX].t == SV_NODE ? r->r[EBX].v : -1,
		      r->r[ECX].t == SV_GROUP ? r->r[ECX].v : -1, intOf(st[0]), intOf(st[1]));
		break;
	case CALL_SQUAD:
		if (r->r[EAX].t == SV_GROUP) addOp(s, SOP_SQUAD, r->r[EAX].v, 0, 0, 0, 0, 0);
		break;
	case CALL_FLAG:                                     /* inside a loop over a group kept on the stack */
		if (r->r[EDX].t == SV_INT && r->r[EBX].t == SV_INT && (r->r[EBX].v == 1 || r->r[EBX].v == 2)) {
			int g = -1, k;
			for (k = (r->esp) / 4 + STACK_SLOTS / 2; k >= 0 && k < STACK_SLOTS; k++)
				if (r->mem[k].t == SV_GROUP) { g = r->mem[k].v; break; }
			if (!(s->nOp && s->op[s->nOp - 1].op == SOP_FLAG && s->op[s->nOp - 1].a == g &&
			      s->op[s->nOp - 1].b == r->r[EDX].v && s->op[s->nOp - 1].c == r->r[EBX].v))
				addOp(s, SOP_FLAG, g, r->r[EDX].v, r->r[EBX].v, 0, 0, 0);
		}
		break;
	}
	r->esp += 4 * nst;                                  /* the callee takes its stack arguments */
	r->r[EAX] = res;
}

/* Steps through code from `pc` until the mission's part ends. */
static void run(Run *r, uint32_t pc, uint32_t stop)
{
	int steps = 0;
	while (pc >= CODE_ADDR && pc < stop && pc + 16 < CODE_ADDR + CODE_SIZE && steps++ < 20000) {
		const uint8_t *p = r->code + (pc - CODE_ADDR);
		int n = 1, op16 = 0;
		Opd o;
		if (p[0] == 0x66) { op16 = 1; p++; n++; }
		if (p[0] == 0x2e) { p++; n++; }
		switch (p[0]) {
		case 0x89: n += modrm(p + 1, &o);
			{ Opd src; memset(&src, 0, sizeof src); src.isReg = 1; src.reg = p[1] >> 3 & 7;
			  if (!op16 || o.isReg) writeOpd(r, &o, readOpd(r, &src)); }
			if (!op16 || o.isReg) {}
			else if (!o.isReg && o.base >= 0 && r->r[o.base].t == SV_POINT && r->r[p[1] >> 3 & 7].t == SV_INT) {
				ScriptPoint *q = &r->s->point[r->r[o.base].v];
				if (o.disp == 0) q->x = (int16_t)r->r[p[1] >> 3 & 7].v; else if (o.disp == 2) q->y = (int16_t)r->r[p[1] >> 3 & 7].v;
			}
			break;
		case 0x8b: n += modrm(p + 1, &o);
			{ ScriptVal v = readOpd(r, &o); r->r[p[1] >> 3 & 7] = op16 && v.t != SV_LEADER ? V(SV_UNKNOWN, 0) : v; }
			break;
		case 0x8a: n += modrm(p + 1, &o); r->r[p[1] >> 3 & 3] = V(SV_UNKNOWN, 0); break;
		case 0x8d: n += modrm(p + 1, &o);
			r->r[p[1] >> 3 & 7] = isStack(&o) ? V(SV_ADDR, r->esp + o.disp) : V(SV_UNKNOWN, 0); break;
		case 0x31: case 0x01: case 0x29: case 0x09: case 0x21:
			n += modrm(p + 1, &o);
			if (o.isReg && r->r[o.reg].t >= SV_LEADER && p[0] != 0x31) {}       /* index arithmetic on a leader: kept */
			else if (o.isReg) r->r[o.reg] = p[0] == 0x31 && o.reg == (p[1] >> 3 & 7) ? V(SV_INT, 0) : V(SV_UNKNOWN, 0);
			break;
		case 0x00: case 0x85: case 0x39: case 0x3b: case 0x38: case 0x3a: case 0x84: n += modrm(p + 1, &o); break;
		case 0x6b: n += modrm(p + 1, &o) + 1; r->r[p[1] >> 3 & 7] = V(SV_UNKNOWN, 0); break;
		case 0x69: n += modrm(p + 1, &o) + 4; r->r[p[1] >> 3 & 7] = V(SV_UNKNOWN, 0); break;
		case 0x83: case 0x80: case 0xc1: case 0xc6: {
			int ext = p[1] >> 3 & 7;
			int8_t imm;
			n += modrm(p + 1, &o);
			imm = (int8_t)r->code[pc - CODE_ADDR + (uint32_t)n];
			n += 1;
			if (p[0] == 0x83 && o.isReg && o.reg == ESP && (ext == 0 || ext == 5)) r->esp += ext == 0 ? imm : -imm;
			else if (o.isReg && r->r[o.reg].t >= SV_LEADER && p[0] == 0xc1) {}  /* shifts of a leader index or position: kept */
			else if (o.isReg && ext != 7 && p[0] != 0x80) r->r[o.reg] = V(SV_UNKNOWN, 0);
			break; }
		case 0x81: case 0xc7: {
			int ext = p[1] >> 3 & 7, isz = op16 ? 2 : 4, imm;
			n += modrm(p + 1, &o);
			{
				const uint8_t *ip = r->code + (pc - CODE_ADDR) + n;
				imm = op16 ? (int16_t)(ip[0] | ip[1] << 8) : (int32_t)rd32(ip);
			}
			n += isz;
			if (p[0] == 0xc7 && op16 && !o.isReg && o.base >= 0 && r->r[o.base].t == SV_POINT) {
				ScriptPoint *q = &r->s->point[r->r[o.base].v];
				if (o.disp == 0) q->x = (int16_t)imm; else if (o.disp == 2) q->y = (int16_t)imm;
			} else if (p[0] == 0xc7 && !op16) writeOpd(r, &o, V(SV_INT, imm));
			else if (p[0] == 0x81 && o.isReg && o.reg == ESP && (ext == 0 || ext == 5)) r->esp += ext == 0 ? imm : -imm;
			else if (o.isReg && ext != 7) r->r[o.reg] = V(SV_UNKNOWN, 0);
			break; }
		case 0xa0: { uint32_t a = rd32(p + 1); n += 4; r->r[EAX] = a == HUMAN_BYTE ? V(SV_HUMAN, 0) : V(SV_UNKNOWN, 0); break; }
		case 0xa1: n += 4; r->r[EAX] = V(SV_UNKNOWN, 0); break;
		case 0xa2: case 0xa3: n += 4; break;
		case 0x25: case 0x05: case 0x2d: case 0x0d: n += op16 ? 2 : 4; r->r[EAX] = V(SV_UNKNOWN, 0); break;
		case 0x3d: n += op16 ? 2 : 4; break;
		case 0x6a: r->esp -= 4; { ScriptVal *d = slot(r, 0); if (d) *d = V(SV_INT, (int8_t)p[1]); } n += 1; break;
		case 0x68: r->esp -= 4; { ScriptVal *d = slot(r, 0); if (d) *d = V(SV_INT, (int32_t)rd32(p + 1)); } n += 4; break;
		case 0xe8: { uint32_t t = pc + (uint32_t)n + 4 + rd32(p + 1); n += 4; call(r, t); break; }
		case 0x74: case 0x75: case 0x72: case 0x73: case 0x76: case 0x77: case 0x7c: case 0x7d: case 0x7e: case 0x7f: n += 1; break;
		case 0xeb: n += 1; break;
		case 0xe9: if (pc + 5 + rd32(p + 1) == ROUTINE_END) return; n += 4; break;
		case 0x0f: n += 5; if (p[1] < 0x80 || p[1] > 0x8f) return; break;
		case 0xc3: return;
		case 0xff: n += modrm(p + 1, &o); if ((p[1] >> 3 & 7) == 4) return; break;
		default:
			if (p[0] >= 0xb8 && p[0] <= 0xbf) { r->r[p[0] - 0xb8] = V(SV_INT, op16 ? (int16_t)(p[1] | p[2] << 8) : (int32_t)rd32(p + 1)); n += op16 ? 2 : 4; }
			else if (p[0] >= 0xb0 && p[0] <= 0xb7) { r->r[(p[0] - 0xb0) & 3] = V(SV_UNKNOWN, 0); n += 1; }
			else if (p[0] >= 0x50 && p[0] <= 0x57) { ScriptVal v = r->r[p[0] - 0x50]; r->esp -= 4; { ScriptVal *d = slot(r, 0); if (d) *d = v; } }
			else if (p[0] >= 0x58 && p[0] <= 0x5f) { r->esp += 4; }
			else if (p[0] >= 0x40 && p[0] <= 0x4f) { r->r[p[0] & 7] = V(SV_UNKNOWN, 0); }
			else if (p[0] == 0x90) {}
			else { if (getenv("SCRIPT_DEBUG")) fprintf(stderr, "script: stops at %#x (%02x %02x)\n", pc, p[0], p[1]); return; }   /* something this reader does not know: stop there */
		}
		pc += (uint32_t)n;
	}
}

int ww1ScriptRead(const char *exePath, int mission, MissionScript *out)
{
	FILE *f;
	uint8_t *code;
	uint32_t table[CASES], start, stop = ROUTINE_END;
	Run *r;
	int i;
	memset(out, 0, sizeof *out);
	out->mission = mission;
	if (mission < 1 || mission > CASES || !exePath || !(f = fopen(exePath, "rb"))) return -1;
	code = malloc(CODE_SIZE); r = calloc(1, sizeof *r);
	if (!code || !r || fseek(f, CODE_FILE, SEEK_SET) || fread(code, 1, CODE_SIZE, f) != CODE_SIZE) { fclose(f); free(code); free(r); return -1; }
	fclose(f);
	for (i = 0; i < CASES; i++) table[i] = rd32(code + (CASE_TABLE - CODE_ADDR) + 4 * i);
	start = table[mission - 1];
	if (start == ROUTINE_END || start < CODE_ADDR || start >= CODE_ADDR + CODE_SIZE) { free(code); free(r); return -1; }
	for (i = 0; i < CASES; i++) if (table[i] > start && table[i] < stop) stop = table[i];
	r->code = code; r->s = out;
	run(r, ROUTINE, COMMON_END);                        /* what every mission starts with */
	memset(r, 0, sizeof *r); r->code = code; r->s = out;
	run(r, start, stop);
	free(code); free(r);
	return out->nOp || out->nSide ? 0 : -1;
}
