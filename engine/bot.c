#include "bot.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

void botOpen(Bot *b, FILE *in)
{
	memset(b, 0, sizeof *b);
	b->in = in;
	b->x = 320; b->y = 240;
}

static int keyCode(const char *name)
{
	static const char *const names[KEY_COUNT] = { "left", "right", "up", "down", "esc", "f12", "f5", "f9", "backspace", "return", "shift", "ctrl", "alt", "f1",
	                                             "home", "end", "space", "plus", "minus", "less", "greater", "lbracket", "rbracket", "f8", "f10", "f11", "pause", "tab",
	                                             "0", "1", "2", "3", "4", "5", "6", "7", "8", "9" };
	int k;
	for (k = 0; k < KEY_COUNT; k++) if (!strcmp(name, names[k])) return k;
	return -1;
}

static void press(Input *in, int x, int y, unsigned bit)
{
	in->buttons |= bit; in->pressed |= bit; in->pmx = x; in->pmy = y;
}

static void release(Input *in, int x, int y, unsigned bit)
{
	in->buttons &= ~bit; in->released |= bit; in->rmx = x; in->rmy = y;
}

/* Reads the next command; 0 at the end of the input. */
static int next(Bot *b)
{
	char line[256];
	while (fgets(line, sizeof line, b->in)) {
		char *p = line, *e;
		int n;
		while (*p == ' ' || *p == '\t') p++;
		if (*p == '#' || *p == '\n' || !*p) continue;
		if ((e = strchr(p, '\n'))) *e = 0;
		memset(b->a, 0, sizeof b->a); b->b = 'L'; b->text[0] = 0;
		if (sscanf(p, "%15s%n", b->cmd, &n) != 1) continue;
		p += n; while (*p == ' ') p++;
		if (!strcmp(b->cmd, "move")) { if (sscanf(p, "%d %d", &b->a[0], &b->a[1]) != 2) goto bad; b->busy = 1; }
		else if (!strcmp(b->cmd, "click")) { char c = 'L'; if (sscanf(p, "%d %d %c", &b->a[0], &b->a[1], &c) < 2) goto bad; b->b = (char)toupper((unsigned char)c); b->busy = 2; }
		else if (!strcmp(b->cmd, "down") || !strcmp(b->cmd, "up")) { char c = 'L'; sscanf(p, " %c", &c); b->b = (char)toupper((unsigned char)c); b->busy = 1; }
		else if (!strcmp(b->cmd, "drag")) { if (sscanf(p, "%d %d %d %d", &b->a[0], &b->a[1], &b->a[2], &b->a[3]) != 4) goto bad; b->busy = 4; }
		else if (!strcmp(b->cmd, "key")) { snprintf(b->text, sizeof b->text, "%s", p); b->busy = 1; }
		else if (!strcmp(b->cmd, "hold") || !strcmp(b->cmd, "release")) { int k = keyCode(p); if (k < 0 || k >= (int)sizeof b->held) goto bad; b->held[k] = b->cmd[0] == 'h'; b->busy = 1; }
		else if (!strcmp(b->cmd, "type")) { snprintf(b->text, sizeof b->text, "%s", p); b->busy = 1; }
		else if (!strcmp(b->cmd, "wait")) { b->a[0] = atoi(p); b->busy = b->a[0] > 0 ? b->a[0] : 1; }
		else if (!strcmp(b->cmd, "shot")) { snprintf(b->shot, sizeof b->shot, "%s", p); b->busy = 1; }
		else if (!strcmp(b->cmd, "report")) b->busy = 1;
		else if (!strcmp(b->cmd, "census")) { b->census = 1; b->busy = 1; }
		else if (!strcmp(b->cmd, "set")) { if (sscanf(p, "%7s %ld", b->set, &b->setTo) != 2) { b->set[0] = 0; goto bad; } b->busy = 1; }
		else if (!strcmp(b->cmd, "look")) { if (sscanf(p, "%d %d", &b->lookX, &b->lookY) != 2) goto bad; b->look = 1; b->busy = 1; }
		else if (!strcmp(b->cmd, "quit")) return 0;
		else goto bad;
		b->phase = 0;
		return 1;
	bad:
		snprintf(b->error, sizeof b->error, "%.120s", line);
		b->busy = 1; snprintf(b->cmd, sizeof b->cmd, "report");
		b->phase = 0;
		return 1;
	}
	return 0;
}

int botPoll(Bot *b, Input *in)
{
	unsigned bit;
	b->frame++;
	in->mouseIn = 1;
	memset(in->key, 0, sizeof in->key);   /* a key is held for its one frame only, but those held with "hold" */
	{ int k; for (k = 0; k < KEY_COUNT && k < (int)sizeof b->held; k++) if (b->held[k]) in->key[k] = 1; }
	if (!b->busy && !next(b)) { b->quit = 1; in->quit = 1; return 1; }
	bit = b->b == 'R' ? 2u : 1u;
	if (!strcmp(b->cmd, "move")) { b->x = b->a[0]; b->y = b->a[1]; }
	else if (!strcmp(b->cmd, "click")) {
		b->x = b->a[0]; b->y = b->a[1];
		if (b->phase == 0) press(in, b->x, b->y, bit); else release(in, b->x, b->y, bit);
	} else if (!strcmp(b->cmd, "down")) press(in, b->x, b->y, bit);
	else if (!strcmp(b->cmd, "up")) release(in, b->x, b->y, bit);
	else if (!strcmp(b->cmd, "drag")) {
		if (b->phase == 0) { b->x = b->a[0]; b->y = b->a[1]; press(in, b->x, b->y, 1); }
		else if (b->phase < 3) { b->x = b->a[0] + (b->a[2] - b->a[0]) * b->phase / 2; b->y = b->a[1] + (b->a[3] - b->a[1]) * b->phase / 2; }
		else { b->x = b->a[2]; b->y = b->a[3]; release(in, b->x, b->y, 1); }
	} else if (!strcmp(b->cmd, "key")) {
		int k = keyCode(b->text);
		if (k >= 0) in->hit[k] = in->key[k] = 1;
		else if (b->text[0] && !b->text[1] && in->ntyped < (int)sizeof in->typed) in->typed[in->ntyped++] = (char)tolower((unsigned char)b->text[0]);
	} else if (!strcmp(b->cmd, "type")) {
		const char *t = b->text;
		for (; *t && in->ntext < (int)sizeof in->text; t++) in->text[in->ntext++] = *t;
	}
	in->mx = b->x; in->my = b->y;
	b->phase++;
	return --b->busy == 0;
}
