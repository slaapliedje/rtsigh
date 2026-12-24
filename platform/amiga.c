/* The AmigaOS version of plat.h, written for the Vampire V4 and meant to run on any AmigaOS 3
 * with 8-bit screens: an Intuition screen in a mode from the display database (an RTG mode of
 * the surface's size if there is one), the picture copied into a graphics card screen's memory
 * or written with WriteChunkyPixels, the mouse and keys from IDCMP, the clock from timer.device's
 * E clock. The program runs on a stack of its own (a shell
 * gives 4 KB). Sound from a process of its own: on a 68080 straight to one of the V4's Arne channels,
 * elsewhere (or with RTSIGH_AHI set) through ahi.device.
 *
 * Without a keyboard or a monitor at hand it can be driven through files, looked for twice a
 * second: RAM:rtsigh-quit ends it, RAM:rtsigh-shot writes RAM:rtsigh-shot.png (if built with
 * RTSIGH_SHOT), RAM:rtsigh-click holding "X Y" or "X Y R" clicks there (surface pixels), and
 * RAM:rtsigh-key holding a raw key code in hex presses that key, and RAM:rtsigh-check has the screen
 * read back and compared with the picture just shown. Each file is deleted when done.
 * ENV:RTSIGH_MODE (hex) names the screen mode to use; RTSIGH_HOME the folder for saved games. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exec/memory.h>
#include <exec/tasks.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <devices/timer.h>
#include <devices/inputevent.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/displayinfo.h>
#include <graphics/modeid.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/timer.h>
#include <proto/keymap.h>
#include <proto/icon.h>
#include <workbench/startup.h>
#include <workbench/workbench.h>
#undef Input                            /* dos.library has an Input() of its own */
#define Input PlatInput
#include "plat.h"
#ifdef RTSIGH_SHOT
#include "../tools/png.h"
#endif

struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Library *KeymapBase;
static struct Library *CyberGfxBase;   /* cybergraphics.library, if there and wanted: the screen's memory itself (direct, below) */
static char nodirect[4];
struct Device *TimerBase;

#define STACK_SIZE (512 * 1024)

static struct Screen *scr;
static struct Window *win;
static int sw, sh;                     /* the screen's size */
static uint8_t *scaled;                /* a surface of another size, brought to the screen's */
static int mapX, mapY, mapW, mapH, srcW, srcH;   /* where the last surface went on the screen, and its size */
static uint8_t pal[768];
static int havePal, blackPen, vsync = 1, changed;
static uint32_t changedAt;
/* Two pictures of the screen: the engine's next one is written into the one not shown, which is then
 * shown at the next refresh together with its colours (a palette loaded before its picture is there
 * showed the old picture in the new colours for a moment). RTSIGH_SINGLE: one, as before. */
static struct ScreenBuffer *sbuf[2];
static struct RastPort brp[2];
static int back = -1;                  /* the picture written next; -1: the screen's own, alone */
static int clearN;                     /* pictures still to clear after the surface's place changed */
static int palPending;                 /* colours to load with the next picture */
static UWORD *noPointer;

static struct MsgPort *tport;
static struct timerequest *treq;
static int timerOpen, closing;
static struct EClockVal t0;            /* the E clock when the timer was opened */

static void closeAll(void)
{
	if (closing) return;
	closing = 1;
	platQuit();
	if (timerOpen) CloseDevice((struct IORequest *)treq);
	if (treq) DeleteIORequest((struct IORequest *)treq);
	if (tport) DeleteMsgPort(tport);
	timerOpen = 0; treq = NULL; tport = NULL;
}

static int timerInit(void)
{
	static int once;
	if (timerOpen) return 0;
	if (once) return -1;
	once = 1;
	atexit(closeAll);
	if (!(tport = CreateMsgPort())) return -1;
	if (!(treq = (struct timerequest *)CreateIORequest(tport, sizeof *treq))) return -1;
	if (OpenDevice((STRPTR)"timer.device", UNIT_MICROHZ, (struct IORequest *)treq, 0)) return -1;
	TimerBase = treq->tr_node.io_Device;
	timerOpen = 1;
	ReadEClock(&t0);
	return 0;
}

uint32_t platMillis(void)
{
	/* the E clock: some 700,000 ticks a second and never set, where the system's time can be
	 * (on the V4 it was seen to move in steps of 20 ms for a while) */
	struct EClockVal t;
	ULONG hz;
	if (timerInit()) return 0;
	hz = ReadEClock(&t);
	if (!hz) return 0;
	return (uint32_t)(((((uint64_t)t.ev_hi << 32) | t.ev_lo) - (((uint64_t)t0.ev_hi << 32) | t0.ev_lo)) * 1000u / hz);
}

void platSleep(uint32_t ms)
{
	if (!ms || timerInit()) return;
	treq->tr_node.io_Command = TR_ADDREQUEST;
	treq->tr_time.tv_secs = ms / 1000; treq->tr_time.tv_micro = (ms % 1000) * 1000;
	DoIO((struct IORequest *)treq);
}

/* The mode for a w x h picture of 256 colours: one of that very size before a larger one, a
 * graphics card's before the chipset's (whose 8-bit screens are slow to write to). */
static ULONG findMode(int w, int h, int *mw, int *mh)
{
	ULONG id = INVALID_ID, best = INVALID_ID;
	long bestScore = -1000000;
	char v[32];
	if (GetVar((STRPTR)"RTSIGH_MODE", (STRPTR)v, sizeof v, 0) > 0 && (best = strtoul(v, NULL, 16))) { *mw = w; *mh = h; return best; }
	best = INVALID_ID;
	while ((id = NextDisplayInfo(id)) != INVALID_ID) {
		struct DimensionInfo dim; struct DisplayInfo di;
		long dw, dh, score;
		if (ModeNotAvailable(id)) continue;
		if (!GetDisplayInfoData(NULL, (UBYTE *)&dim, sizeof dim, DTAG_DIMS, id) || !GetDisplayInfoData(NULL, (UBYTE *)&di, sizeof di, DTAG_DISP, id)) continue;
		if (dim.MaxDepth < 8) continue;
		dw = dim.Nominal.MaxX - dim.Nominal.MinX + 1; dh = dim.Nominal.MaxY - dim.Nominal.MinY + 1;
		if (dw < 320 || dh < 200) continue;
		score = (dw == w && dh == h ? 100000 : 0) + (di.PropertyFlags & DIPF_IS_FOREIGN ? 50000 : 0);
		score -= (dw < w ? 20 * (w - dw) : dw - w) + (dh < h ? 20 * (h - dh) : dh - h);   /* too small is worse than too large */
		if (score > bestScore) { bestScore = score; best = id; *mw = (int)dw; *mh = (int)dh; }
	}
	return best;
}

static void loadPalette(void)
{
	static ULONG table[2 + 768];
	int i;
	if (!scr || !havePal) return;
	table[0] = 256UL << 16;
	for (i = 0; i < 768; i++) table[1 + i] = (ULONG)pal[i] * 0x01010101UL;
	table[769] = 0;
	LoadRGB32(&scr->ViewPort, table);
	palPending = 0;
}

static void darkest(void)
{
	int i, dark = 1000;
	for (i = 0; i < 256; i++) {
		int sum = pal[i * 3] + pal[i * 3 + 1] + pal[i * 3 + 2];
		if (sum < dark) { dark = sum; blackPen = i; }
	}
}

static void buffersFree(void)
{
	int i;
	if (back < 0) return;
	for (i = 0; i < 50 && !ChangeScreenBuffer(scr, sbuf[0]); i++) WaitTOF();   /* the screen's own picture shown again */
	WaitTOF(); WaitTOF();
	for (i = 1; i >= 0; i--) if (sbuf[i]) { FreeScreenBuffer(scr, sbuf[i]); sbuf[i] = NULL; }
	back = -1;
}

int platInit(int w, int h, int scale, const char *title)
{
	ULONG id; int mw = w, mh = h;
	(void)scale;
	timerInit();
	if (!IntuitionBase) IntuitionBase = (struct IntuitionBase *)OpenLibrary((STRPTR)"intuition.library", 39);
	if (!GfxBase) GfxBase = (struct GfxBase *)OpenLibrary((STRPTR)"graphics.library", 40);   /* 40: WriteChunkyPixels */
	if (!KeymapBase) KeymapBase = OpenLibrary((STRPTR)"keymap.library", 37);
	if (!CyberGfxBase && GetVar((STRPTR)"RTSIGH_NODIRECT", (STRPTR)nodirect, sizeof nodirect, 0) < 0) CyberGfxBase = OpenLibrary((STRPTR)"cybergraphics.library", 40);
	if (!IntuitionBase || !GfxBase || !KeymapBase) { fprintf(stderr, "rtsigh: needs AmigaOS 3.1\n"); return -1; }
	if ((id = findMode(w, h, &mw, &mh)) == INVALID_ID) { fprintf(stderr, "rtsigh: no screen mode with 256 colours\n"); return -1; }
	scr = OpenScreenTags(NULL, SA_DisplayID, id, SA_Depth, 8, SA_Title, (ULONG)title, SA_ShowTitle, FALSE, SA_Quiet, TRUE,
	                     SA_Type, CUSTOMSCREEN, TAG_DONE);
	if (!scr) { fprintf(stderr, "rtsigh: cannot open a screen in mode %08lx\n", (unsigned long)id); return -1; }
	sw = scr->Width; sh = scr->Height;
	win = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)scr, WA_Left, 0, WA_Top, 0, WA_Width, sw, WA_Height, sh,
	                     WA_Flags, WFLG_ACTIVATE | WFLG_RMBTRAP | WFLG_BACKDROP | WFLG_BORDERLESS | WFLG_REPORTMOUSE,
	                     WA_IDCMP, IDCMP_RAWKEY | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE, TAG_DONE);
	if (!win) { fprintf(stderr, "rtsigh: cannot open a window\n"); platQuit(); return -1; }
	if (!(scaled = AllocVec((ULONG)sw * sh, MEMF_ANY))) { platQuit(); return -1; }
	mapX = mapY = 0; mapW = srcW = sw; mapH = srcH = sh;
	{
		char one[4];
		if (GetVar((STRPTR)"RTSIGH_SINGLE", (STRPTR)one, sizeof one, 0) < 0 &&
		    (sbuf[0] = AllocScreenBuffer(scr, NULL, SB_SCREEN_BITMAP)) && (sbuf[1] = AllocScreenBuffer(scr, NULL, SB_COPY_BITMAP))) {
			int i;
			for (i = 0; i < 2; i++) { InitRastPort(&brp[i]); brp[i].BitMap = sbuf[i]->sb_BitMap; }
			back = 1;
		} else {
			if (sbuf[0]) FreeScreenBuffer(scr, sbuf[0]);
			sbuf[0] = NULL;
		}
	}
	darkest();
	loadPalette();
	printf("rtsigh: screen %dx%d in mode %08lx\n", sw, sh, (unsigned long)id);
	return 0;
}

/* The pointer. On a 68080 (a V4: SAGA's pointer, 32 x 32 of 256 colours) the game's picture goes
 * straight into it: each pixel a word, palette index << 8 | opacity ($FF, or 0 with index 0 for
 * clear), written as longs (two pixels; byte and word writes do not all arrive), its colours in
 * the pointer's own palette ($DFF3A8 the entry, $DFF3AA its R8G8B8) from entry 4 up, so that the
 * system pointer's 1-3 are left alone. Intuition is given a blank pointer whose offset is the
 * picture's hotspot, so the sprite is placed where the picture wants it. The picture is written
 * again with each picture shown while our window is the active one (in case the driver puts its
 * own back). Elsewhere: a hidden pointer is a blank one, a shown one the system's. */
static uint8_t ptrSlot[256];
static int ptrOn, ptrSaga, ptrDirty, ptrBlankSet = -99, ptrHx, ptrHy;
static uint32_t ptrImg[512];                           /* the SAGA picture, two pixels a long */

static void ptrBlank(int hx, int hy)                   /* Intuition's pointer: nothing to see, its hotspot at hx, hy */
{
	if (!win) return;
	if (!noPointer) noPointer = (UWORD *)AllocVec(6 * sizeof(UWORD), MEMF_CHIP | MEMF_CLEAR);
	if (!noPointer || ptrBlankSet == hx * 64 + hy) return;
	SetPointer(win, noPointer, 1, 16, (WORD)-hx, (WORD)-hy);
	ptrBlankSet = hx * 64 + hy;
}

static void ptrColours(void)                           /* the picture's colours, as the palette shown has them */
{
	int i;
	for (i = 1; i < 256; i++)
		if (ptrSlot[i]) {
			*(volatile UWORD *)0xDFF3A8 = ptrSlot[i];
			*(volatile ULONG *)0xDFF3AA = (ULONG)pal[i * 3] << 16 | (ULONG)pal[i * 3 + 1] << 8 | pal[i * 3 + 2];
		}
}

static void ptrWrite(void)
{
	volatile ULONG *d = (volatile ULONG *)0xDFD000;
	int i;
	if (!ptrSaga || ptrOn != 1 || !win || IntuitionBase->ActiveWindow != win) return;
	/* All of it each time: the system's graphics driver writes its own pointer (the blank one)
	 * into the same image, colours and position when a screen buffer is shown, and may hide it
	 * by moving it off the screen. So this runs after the buffers are swapped. */
	for (i = 0; i < 512; i++) d[i] = ptrImg[i];
	ptrColours(); ptrDirty = 0;
	if (scr) {
		*(volatile UWORD *)0xDFF1D0 = (UWORD)(scr->MouseX - ptrHx + 16);
		*(volatile UWORD *)0xDFF1D2 = (UWORD)(scr->MouseY - ptrHy + 8);
	}
}

void platIcon(const uint8_t *px, int w, int h, const uint8_t *rgb) { (void)px; (void)w; (void)h; (void)rgb; }   /* the .info file is the icon here */

void platPointer(const uint8_t *px, int w, int h, int hx, int hy)
{
	int x, y, next = 4;
	ptrSaga = (SysBase->AttnFlags & (1U << 10)) != 0;   /* AFB_68080 */
	if (!px || w <= 0 || h <= 0) { ptrOn = 0; ptrBlank(0, 0); return; }
	if (!ptrSaga) {                                      /* the system's own */
		if (win && ptrOn != 2) { ClearPointer(win); ptrBlankSet = -99; }
		ptrOn = 2; return;
	}
	if (w > 32) w = 32;
	if (h > 32) h = 32;
	memset(ptrSlot, 0, sizeof ptrSlot);
	for (y = 0; y < 32; y++)
		for (x = 0; x < 32; x++) {
			uint8_t i = x < w && y < h ? px[y * w + x] : 0;
			UWORD v = 0;
			if (i) {
				if (!ptrSlot[i] && next < 256) ptrSlot[i] = (uint8_t)next++;
				v = ptrSlot[i] ? (UWORD)(ptrSlot[i] << 8 | 0xFF) : 0;
			}
			if (x & 1) ptrImg[(y * 32 + x) / 2] |= v;
			else ptrImg[(y * 32 + x) / 2] = (ULONG)v << 16;
		}
	ptrOn = 1; ptrDirty = 1; ptrHx = hx; ptrHy = hy;
	ptrBlank(hx, hy);                                    /* Intuition's pointer placed by the hotspot, drawing nothing */
	ptrWrite();
}

void platPalette(const uint8_t rgb[768])
{
	memcpy(pal, rgb, 768); havePal = 1;
	ptrDirty = 1;
	darkest();
	if (back < 0) loadPalette();
	else palPending = 1;                                 /* with the next picture */
}

#ifdef RTSIGH_SHOT
static void shot(const Surface *s, const char *path)
{
	uint8_t *rgba = malloc((size_t)s->w * s->h * 4);
	int i, y;
	if (!rgba) return;
	for (y = 0; y < s->h; y++)
		for (i = 0; i < s->w; i++) {
			const uint8_t *c = pal + 3 * s->px[y * s->pitch + i];
			uint8_t *o = rgba + ((size_t)y * s->w + i) * 4;
			o[0] = c[0]; o[1] = c[1]; o[2] = c[2]; o[3] = 255;
		}
	pngWriteRGBA(path, rgba, (unsigned)s->w, (unsigned)s->h);
	free(rgba);
}
#endif

static int trigger(const char *name)     /* is the file there? */
{
	BPTR l = Lock((STRPTR)name, ACCESS_READ);
	if (!l) return 0;
	UnLock(l);
	return 1;
}

/* A graphics card's screen is plain memory, a byte a pixel, and cybergraphics.library says where:
 * the picture is copied there, a tenth of the time WriteChunkyPixels takes for it (measured on
 * the V4: 9.7 ms). The library's calls by their offsets: no header for it comes with the
 * compiler. Not used with RTSIGH_NODIRECT set, on a chipset screen, or if the lock fails. */
#include <inline/macros.h>
#define CGX_ISCYBERGFX  0x80000008UL
#define CGX_ISLINEARMEM 0x80000009UL
#define CGX_DEPTH       0x80000007UL
#define CGX_BYTESPERROW 0x84001006UL
#define CGX_BASEADDRESS 0x84001007UL
static unsigned long directs;

static int direct(struct BitMap *bm, const uint8_t *src, int x, int y, int w, int h, int pitch)
{
	ULONG base = 0, bpr = 0;
	struct TagItem tags[3];
	APTR lock;
	int j;
	if (!CyberGfxBase) return 0;
	if (!LP2(0x60, ULONG, GetCyberMapAttr, struct BitMap *, bm, a0, ULONG, CGX_ISCYBERGFX, d0, , CyberGfxBase) ||
	    !LP2(0x60, ULONG, GetCyberMapAttr, struct BitMap *, bm, a0, ULONG, CGX_ISLINEARMEM, d0, , CyberGfxBase) ||
	    LP2(0x60, ULONG, GetCyberMapAttr, struct BitMap *, bm, a0, ULONG, CGX_DEPTH, d0, , CyberGfxBase) != 8) return 0;
	tags[0].ti_Tag = CGX_BASEADDRESS; tags[0].ti_Data = (ULONG)&base;
	tags[1].ti_Tag = CGX_BYTESPERROW; tags[1].ti_Data = (ULONG)&bpr;
	tags[2].ti_Tag = TAG_DONE; tags[2].ti_Data = 0;
	lock = LP2(0xa8, APTR, LockBitMapTagList, APTR, bm, a0, struct TagItem *, tags, a1, , CyberGfxBase);
	if (!lock) return 0;
	if (base && bpr >= (ULONG)sw)
		for (j = 0; j < h; j++) memcpy((uint8_t *)base + (size_t)(y + j) * bpr + x, src + (size_t)j * pitch, (size_t)w);
	LP1NR(0xae, UnLockBitMap, APTR, lock, a0, , CyberGfxBase);
	if (!base || bpr < (ULONG)sw) return 0;
	directs++;
	return 1;
}

static unsigned long shown, shownMs; static uint32_t shownFrom;   /* pictures put on the screen, the time that took, and when the first went */

void platPresent(const Surface *s)
{
	static int presents;
	const uint8_t *src = s->px;
	int x = 0, y = 0, w = s->w, h = s->h, pitch = s->pitch;
	struct RastPort *rp;
	if (!scr) return;
#ifdef RTSIGH_SHOT
	if (++presents % 16 == 0 && trigger("RAM:rtsigh-shot")) { shot(s, "RAM:rtsigh-shot.png"); DeleteFile((STRPTR)"RAM:rtsigh-shot"); }
#else
	++presents;
#endif
	if (w > sw || h > sh) {                             /* larger than the screen: brought down to it, nearest pixel */
		int dw = sw, dh = (int)((long)h * sw / w), i, j;
		if (dh > sh) { dh = sh; dw = (int)((long)w * sh / h); }
		for (j = 0; j < dh; j++) {
			const uint8_t *row = s->px + (size_t)((long)j * h / dh) * s->pitch;
			uint8_t *o = scaled + (size_t)j * dw;
			for (i = 0; i < dw; i++) o[i] = row[(long)i * w / dw];
		}
		src = scaled; w = dw; h = dh; pitch = dw;
	}
	x = (sw - w) / 2; y = (sh - h) / 2;                   /* smaller: in the middle, at its own size */
	if (x != mapX || y != mapY || w != mapW || h != mapH) clearN = back < 0 ? 1 : 2;
	mapX = x; mapY = y; mapW = w; mapH = h; srcW = s->w; srcH = s->h;
	rp = back < 0 ? &scr->RastPort : &brp[back];
	if (back >= 0 && changed && platMillis() - changedAt < 21) WaitTOF();   /* the last switch may not have happened yet: this buffer could still be on the screen */
	changed = 0;
	if (clearN) { SetRast(rp, (ULONG)blackPen); clearN--; }
	if (vsync && back < 0) WaitTOF();
	{
		uint32_t t = platMillis();
		if (!shown++) shownFrom = t;
		if (!direct(rp->BitMap, src, x, y, w, h, pitch))
			WriteChunkyPixels(rp, (ULONG)x, (ULONG)y, (ULONG)(x + w - 1), (ULONG)(y + h - 1), (UBYTE *)src, pitch);
		shownMs += platMillis() - t;
	}
	if (back >= 0) {                                     /* shown at the next refresh, its colours with it */
		int i;
		for (i = 0; i < 50 && !ChangeScreenBuffer(scr, sbuf[back]); i++) WaitTOF();
		if (palPending) { WaitTOF(); loadPalette(); }   /* the colours with the picture they belong to */
		else { changed = 1; changedAt = platMillis(); }   /* the next picture waits for the refresh only if it comes within one */
		rp = &brp[back];
		back ^= 1;
	}
	ptrWrite();                                          /* the game's pointer, after the swap that may have overwritten it */
	if (presents % 16 == 8 && trigger("RAM:rtsigh-check")) {   /* is the picture on the screen? Asked of the system, pixel by pixel */
		unsigned long bad = 0;
		int i, j;
		for (j = 0; j < h; j++)
			for (i = 0; i < w; i++) bad += ReadPixel(rp, x + i, y + j) != src[(size_t)j * pitch + i];
		printf("rtsigh: the screen read back: %lu of %lu pixels differ (%lu pictures copied into its memory so far)\n", bad, (unsigned long)w * h, directs);
		fflush(stdout);
		DeleteFile((STRPTR)"RAM:rtsigh-check");
	}
}

void platVsync(int on) { vsync = on; }
int platSmooth(int on) { (void)on; return 0; }      /* a screen of the picture's own size: nothing to even out */
void platFullscreen(int on) { (void)on; }               /* always the whole screen */
/* The sizes of the 256-colour screen modes, 640 x 480 and up: a graphics card's (the V4's SAGA
 * modes) if there are any, else the chipset's; one of each size. */
int platModes(short (*out)[2], int max)
{
	ULONG id = INVALID_ID;
	int n = 0, pass, i;
	if (!GfxBase) GfxBase = (struct GfxBase *)OpenLibrary((STRPTR)"graphics.library", 40);
	if (!GfxBase) return 0;
	for (pass = 0; pass < 2 && !n; pass++) {            /* 0: a card's modes; 1: any */
		id = INVALID_ID;
		while ((id = NextDisplayInfo(id)) != INVALID_ID && n < max) {
			struct DimensionInfo dim; struct DisplayInfo di;
			long dw, dh;
			if (ModeNotAvailable(id)) continue;
			if (!GetDisplayInfoData(NULL, (UBYTE *)&dim, sizeof dim, DTAG_DIMS, id) || !GetDisplayInfoData(NULL, (UBYTE *)&di, sizeof di, DTAG_DISP, id)) continue;
			if (dim.MaxDepth < 8 || (!pass && !(di.PropertyFlags & DIPF_IS_FOREIGN))) continue;
			dw = dim.Nominal.MaxX - dim.Nominal.MinX + 1; dh = dim.Nominal.MaxY - dim.Nominal.MinY + 1;
			if (dw < 640 || dh < 480 || dw > 32000 || dh > 32000) continue;
			for (i = 0; i < n && (out[i][0] != dw || out[i][1] != dh); i++) {}
			if (i == n) { out[n][0] = (short)dw; out[n][1] = (short)dh; n++; }
		}
	}
	return n;
}

int platResize(int w, int h, int scale) { (void)w; (void)h; (void)scale; return -1; }   /* the screen mode is chosen at the start */
int platDisplaySize(int *w, int *h) { (void)w; (void)h; return 0; }   /* the screen is opened at the play screen's size */
int platRoom(int *w, int *h) { (void)w; (void)h; return 0; }

static int keyIndex(int code)
{
	switch (code) {
	case 0x4F: return KEY_LEFT;
	case 0x4E: return KEY_RIGHT;
	case 0x4C: return KEY_UP;
	case 0x4D: return KEY_DOWN;
	case 0x45: return KEY_ESCAPE;
	case 0x41: return KEY_BACKSPACE;
	case 0x44: case 0x43: return KEY_RETURN;
	case 0x60: case 0x61: return KEY_SHIFT;
	case 0x63: return KEY_CTRL;
	case 0x64: case 0x65: return KEY_ALT;
	case 0x50: return KEY_F1;
	case 0x54: return KEY_F5;
	case 0x57: return KEY_F8;
	case 0x58: return KEY_F9;
	case 0x59: return KEY_F10;
	case 0x4B: return KEY_F11;
	case 0x6F: return KEY_F12;
	case 0x70: return KEY_HOME;
	case 0x71: return KEY_END;
	case 0x40: return KEY_SPACE;
	case 0x0C: case 0x5E: return KEY_PLUS;
	case 0x0B: case 0x4A: return KEY_MINUS;
	case 0x38: return KEY_LESS;
	case 0x39: return KEY_GREATER;
	case 0x1A: return KEY_LBRACKET;
	case 0x1B: return KEY_RBRACKET;
	case 0x6E: return KEY_PAUSE;
	case 0x42: return KEY_TAB;
	case 0x0A: return KEY_0;
	default: return code >= 0x01 && code <= 0x09 ? KEY_1 + code - 1 : -1;
	}
}

static void toSurface(Input *in, int x, int y)
{
	if (mapW < 1 || mapH < 1) return;
	x = (int)((long)(x - mapX) * srcW / mapW); y = (int)((long)(y - mapY) * srcH / mapH);
	in->mx = x < 0 ? 0 : x >= srcW ? srcW - 1 : x;
	in->my = y < 0 ? 0 : y >= srcH ? srcH - 1 : y;
	in->mouseIn = 1;
}

static void button(Input *in, unsigned bit, int down)
{
	if (down) { in->buttons |= bit; in->pressed |= bit; in->pmx = in->mx; in->pmy = in->my; }
	else { in->buttons &= ~bit; in->released |= bit; in->rmx = in->mx; in->rmy = in->my; }
}

static void key(Input *in, int code, int qual, APTR dead)
{
	struct InputEvent ie;
	char buf[8];
	int up = code & 0x80, k = keyIndex(code & 0x7f), n, i, repeat = qual & IEQUALIFIER_REPEAT;
	if (k >= 0) { in->key[k] = !up; if (!up && !repeat) in->hit[k] = 1; }
	if (up) return;
	memset(&ie, 0, sizeof ie);
	ie.ie_Class = IECLASS_RAWKEY; ie.ie_Code = (UWORD)code; ie.ie_EventAddress = dead;
	if (!repeat && MapRawKey(&ie, (STRPTR)buf, sizeof buf, NULL) == 1 && buf[0] >= 'a' && buf[0] <= 'z' && in->ntyped < (int)sizeof in->typed)
		in->typed[in->ntyped++] = buf[0];               /* the letter of the key, whatever is held with it */
	ie.ie_Qualifier = (UWORD)qual;
	if (!(qual & (IEQUALIFIER_CONTROL | IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)) && (n = MapRawKey(&ie, (STRPTR)buf, sizeof buf, NULL)) > 0)
		for (i = 0; i < n; i++)
			if ((unsigned char)buf[i] >= ' ' && (unsigned char)buf[i] < 127 && in->ntext < (int)sizeof in->text) in->text[in->ntext++] = buf[i];
}

/* The files that stand in for a keyboard and a mouse (see the top). */
static void remote(Input *in)
{
	static int pending;                                 /* a click's release, or a key's, owed at the next look */
	static unsigned pendingBit; static int pendingKey = -1;
	FILE *f;
	if (pending) { if (pendingKey >= 0) key(in, pendingKey | 0x80, 0, NULL); else button(in, pendingBit, 0); pending = 0; pendingKey = -1; return; }
	if (trigger("RAM:rtsigh-quit")) { DeleteFile((STRPTR)"RAM:rtsigh-quit"); in->quit = 1; }
	if ((f = fopen("RAM:rtsigh-click", "r"))) {
		int x = 0, y = 0; char b = 'L';
		if (fscanf(f, "%d %d %c", &x, &y, &b) >= 2) {
			in->mx = x; in->my = y; in->mouseIn = 1;
			pendingBit = b == 'R' || b == 'r' ? 2u : 1u; button(in, pendingBit, 1); pending = 1;
		}
		fclose(f); DeleteFile((STRPTR)"RAM:rtsigh-click");
	}
	if ((f = fopen("RAM:rtsigh-key", "r"))) {
		unsigned code = 0;
		if (fscanf(f, "%x", &code) == 1 && code < 0x80) { key(in, (int)code, 0, NULL); pendingKey = (int)code; pending = 1; }
		fclose(f); DeleteFile((STRPTR)"RAM:rtsigh-key");
	}
}

void platPoll(Input *in)
{
	static uint32_t looked;
	struct IntuiMessage *m;
	uint32_t now;
	if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) in->quit = 1;   /* Break from a shell */
	if (ptrSaga && ptrOn == 1 && scr && win && IntuitionBase->ActiveWindow == win) {   /* the pointer follows the mouse between pictures too */
		*(volatile UWORD *)0xDFF1D0 = (UWORD)(scr->MouseX - ptrHx + 16);
		*(volatile UWORD *)0xDFF1D2 = (UWORD)(scr->MouseY - ptrHy + 8);
	}
	if (win)
		while ((m = (struct IntuiMessage *)GetMsg(win->UserPort))) {
			switch (m->Class) {
			case IDCMP_MOUSEMOVE: toSurface(in, m->MouseX, m->MouseY); break;
			case IDCMP_MOUSEBUTTONS:
				toSurface(in, m->MouseX, m->MouseY);
				if (m->Code == SELECTDOWN || m->Code == SELECTUP) button(in, 1u, m->Code == SELECTDOWN);
				if (m->Code == MENUDOWN || m->Code == MENUUP) button(in, 2u, m->Code == MENUDOWN);
				break;
			case IDCMP_RAWKEY: key(in, m->Code, m->Qualifier, m->IAddress ? *(APTR *)m->IAddress : NULL); break;
			}
			ReplyMsg((struct Message *)m);
		}
	now = platMillis();
	if (now - looked >= 500) { looked = now; remote(in); }
}

void platQuit(void)
{
	platAudioClose();                                    /* if the engine left it open */
	if (shown) printf("rtsigh: %lu pictures in %lu ms, %lu ms of it writing them to the screen (%lu of them into its memory)\n", shown, (unsigned long)(platMillis() - shownFrom), shownMs, directs);
	shown = 0;                                           /* said once: this runs again at exit */
	if (scr) buffersFree();
	if (win) { ClearPointer(win); CloseWindow(win); win = NULL; }
	ptrBlankSet = -99; ptrOn = 0;
	if (scr) { CloseScreen(scr); scr = NULL; }
	if (scaled) { FreeVec(scaled); scaled = NULL; }
	if (noPointer) { FreeVec(noPointer); noPointer = NULL; }
	if (CyberGfxBase) { CloseLibrary(CyberGfxBase); CyberGfxBase = NULL; }
	if (KeymapBase) { CloseLibrary(KeymapBase); KeymapBase = NULL; }
	if (GfxBase) { CloseLibrary((struct Library *)GfxBase); GfxBase = NULL; }
	if (IntuitionBase) { CloseLibrary((struct Library *)IntuitionBase); IntuitionBase = NULL; }
}

void platMessage(const char *text) { (void)text; }      /* the Shell or the icon's window shows what was printed */
int  platAskFolder(const char *title, char *out, int size) { (void)title; (void)out; (void)size; return -1; }

void platSaveDir(char *out, int size)
{
	const char *home = getenv("RTSIGH_HOME");
	size_t n;
	if (size < 1) return;
	if (!home || !*home) home = "PROGDIR:";
	n = strlen(home);
	snprintf(out, (size_t)size, "%s%s", home, home[n - 1] == ':' || home[n - 1] == '/' ? "" : "/");
}

/* Sound through ahi.device (where Arne is not used): a process of its own keeps
 * two write requests in flight, mixing the next buffer while one plays, each linked to the one
 * before so they join without a gap. The device's request by its layout: no header for it comes
 * with the compiler. RTSIGH_NOSOUND set: no sound; RTSIGH_MUTE: played at volume 0 (to try the
 * path without noise); RTSIGH_AHIUNIT: that unit only, else the first of 0-3 that opens. */
struct AhiReq {
	struct IOStdReq std;
	UWORD version, pad;
	ULONG priv[2];
	ULONG type, frequency;
	LONG volume, position;               /* 16.16; position 0.5 = the middle */
	struct AhiReq *link;
};
#define AHI_S16S 3                       /* stereo, 16 bits, signed: the engine's mono on both sides (some
                                          * units' modes play a mono sound on the left only) */
#define SND_FRAMES 512                   /* a buffer: 23 ms at 22050 Hz */

static struct SignalSemaphore sndLock;
static void (*sndFill)(void *ctx, int16_t *out, int frames);
static void *sndCtx;
static int sndRate, sndUnit, sndUnitFixed, sndMute, sndOn;
static volatile int sndStop, sndUp, sndErr;
static volatile unsigned long sndBuffers;
static struct Task *sndMain;
static BYTE sndSig = -1;
static uint32_t sndFrom;

/* Arne directly (the V4's own sound, SAGA's channels 4-15 at $DFF400): one of channels 12-15
 * that nobody plays, two blocks of ARNE_FRAMES stereo frames, the next one queued while one plays
 * (a new pointer and length take effect when the playing block ends); the request flag, polled
 * every 5 ms, says a block has started, so the one before is filled and queued. No interrupt is
 * enabled; DMACON2 and INTREQ2 are written only with the channel's own bit (bit 13 is Ethernet's).
 * Measured on core 12846 (the vampire-v4-dev notes): length counts 2 frames, rate 3546895 /
 * period, the flag set as each block starts. Used when the CPU is a 68080 and RTSIGH_AHI is not set. */
#define ARNE_FRAMES 1024                 /* a block: 46 ms at 22050 Hz */
#define ARNE_RW(a) (*(volatile UWORD *)(a))
#define ARNE_RL(a) (*(volatile ULONG *)(a))
#define ARNE_CH(n) (0xDFF400UL + (ULONG)(n) * 0x10)
static int sndArne, arneCh;

static void arneFill(int16_t *b)
{
	int i;
	ObtainSemaphore(&sndLock);
	sndFill(sndCtx, b, ARNE_FRAMES);
	ReleaseSemaphore(&sndLock);
	for (i = ARNE_FRAMES - 1; i >= 0; i--) b[2 * i] = b[2 * i + 1] = b[i];   /* each sample to both sides, from the end back */
	sndBuffers++;
}

static int arneRun(void)                 /* 0: played until stopped; else could not start */
{
	struct MsgPort *port = CreateMsgPort();
	struct timerequest *tr = port ? (struct timerequest *)CreateIORequest(port, sizeof(struct timerequest)) : NULL;
	uint8_t *mem = (uint8_t *)AllocVec(2 * ARNE_FRAMES * 4 + 8, MEMF_ANY | MEMF_CLEAR);   /* AllocVec gives 4-byte alignment; stereo blocks want 8 */
	int16_t *buf[2];
	UWORD bit;
	int n, cur, i;
	buf[0] = mem ? (int16_t *)(void *)(mem + ((8 - ((ULONG)mem & 7)) & 7)) : NULL;
	buf[1] = mem ? buf[0] + ARNE_FRAMES * 2 : NULL;
	if (!tr || !mem || OpenDevice((STRPTR)"timer.device", UNIT_MICROHZ, (struct IORequest *)tr, 0)) {
		if (mem) FreeVec(mem);
		if (tr) DeleteIORequest((struct IORequest *)tr);
		if (port) DeleteMsgPort(port);
		return -1;
	}
	n = -1;
	Forbid();                                            /* a free channel, taken before anyone else looks */
	for (i = 15; i >= 12 && n < 0; i--) if (!(ARNE_RW(0xDFF202) & (1 << (i - 4)))) n = i;
	if (n >= 0) { arneCh = n; bit = (UWORD)(1 << (n - 4)); ARNE_RW(0xDFF296) = bit; }   /* its DMA off */
	Permit();
	if (n < 0) { CloseDevice((struct IORequest *)tr); DeleteIORequest((struct IORequest *)tr); DeleteMsgPort(port); FreeVec(mem); return -1; }
	bit = (UWORD)(1 << (n - 4));
	arneFill(buf[0]); arneFill(buf[1]);
	ARNE_RL(ARNE_CH(n)) = (ULONG)buf[0];
	ARNE_RL(ARNE_CH(n) + 4) = ARNE_FRAMES / 2;
	ARNE_RW(ARNE_CH(n) + 8) = sndMute ? 0 : 0xFFFF;      /* left << 8 | right */
	ARNE_RW(ARNE_CH(n) + 10) = 0x0005;                  /* 16-bit stereo, looping */
	ARNE_RW(ARNE_CH(n) + 12) = (UWORD)((3546895 + sndRate / 2) / sndRate);   /* the nearest period: 161, 22030 Hz for 22050 */
	ARNE_RW(0xDFF29C) = bit;                             /* a stale request cleared */
	ARNE_RW(0xDFF296) = (UWORD)(0x8000 | bit);           /* DMA on: block 0 starts */
	sndUp = 1;
	for (i = 0; i < 200 && !(ARNE_RW(0xDFF21E) & bit); i++) {   /* its start flagged (some 15 us) */
		tr->tr_node.io_Command = TR_ADDREQUEST; tr->tr_time.tv_secs = 0; tr->tr_time.tv_micro = 1000;
		DoIO((struct IORequest *)tr);
	}
	ARNE_RW(0xDFF29C) = bit;
	ARNE_RL(ARNE_CH(n)) = (ULONG)buf[1];                 /* block 1 queued */
	cur = 1;                                             /* the block queued, to start next */
	while (!sndStop) {
		tr->tr_node.io_Command = TR_ADDREQUEST; tr->tr_time.tv_secs = 0; tr->tr_time.tv_micro = 5000;
		DoIO((struct IORequest *)tr);
		if (!(ARNE_RW(0xDFF21E) & bit)) continue;
		ARNE_RW(0xDFF29C) = bit;                         /* block cur has started: the other has played */
		arneFill(buf[cur ^ 1]);
		ARNE_RL(ARNE_CH(n)) = (ULONG)buf[cur ^ 1];
		cur ^= 1;
	}
	ARNE_RW(0xDFF296) = bit;                             /* DMA off */
	ARNE_RW(ARNE_CH(n) + 8) = 0;
	tr->tr_node.io_Command = TR_ADDREQUEST; tr->tr_time.tv_secs = 0; tr->tr_time.tv_micro = 10000;
	DoIO((struct IORequest *)tr);                        /* the channel stops reading the buffers; its flag stops re-raising */
	ARNE_RW(0xDFF29C) = bit;
	CloseDevice((struct IORequest *)tr); DeleteIORequest((struct IORequest *)tr); DeleteMsgPort(port);
	FreeVec(mem);
	return 0;
}

static void sndTask(void)
{
	struct MsgPort *port = CreateMsgPort();
	struct AhiReq *req[2] = { NULL, NULL }, *link = NULL;
	int16_t *buf[2] = { NULL, NULL };
	int open = 0, cur = 0, u, arned = sndArne && !arneRun();   /* played through Arne: the AHI part is skipped */
	if (!arned) sndArne = 0;
	if (port && !arned) {
		req[0] = (struct AhiReq *)CreateIORequest(port, sizeof(struct AhiReq));
		req[1] = (struct AhiReq *)AllocVec(sizeof(struct AhiReq), MEMF_PUBLIC);
		buf[0] = (int16_t *)AllocVec(SND_FRAMES * 2 * sizeof(int16_t), MEMF_PUBLIC | MEMF_CLEAR);
		buf[1] = (int16_t *)AllocVec(SND_FRAMES * 2 * sizeof(int16_t), MEMF_PUBLIC | MEMF_CLEAR);
		if (req[0] && req[1] && buf[0] && buf[1])
			for (u = sndUnit; u <= (sndUnitFixed ? sndUnit : 3) && !open; u++) {
				req[0]->version = 4;
				sndErr = OpenDevice((STRPTR)"ahi.device", (ULONG)u, (struct IORequest *)req[0], 0);
				if (!sndErr) { open = 1; sndUnit = u; }
			}
	}
	if (!open && !sndErr && !arned) sndErr = -99;       /* no memory or no port */
	if (open) {
		CopyMem(req[0], req[1], sizeof(struct AhiReq));
		sndUp = 1;
		while (!sndStop) {
			struct AhiReq *r = req[cur];
			ObtainSemaphore(&sndLock);
			sndFill(sndCtx, buf[cur], SND_FRAMES);
			ReleaseSemaphore(&sndLock);
			{                                            /* each sample to both sides, from the end back */
				int16_t *b = buf[cur]; int i;
				for (i = SND_FRAMES - 1; i >= 0; i--) b[2 * i] = b[2 * i + 1] = b[i];
			}
			r->std.io_Message.mn_Node.ln_Pri = 0;
			r->std.io_Command = CMD_WRITE;
			r->std.io_Data = buf[cur];
			r->std.io_Length = SND_FRAMES * 2 * sizeof(int16_t);
			r->std.io_Offset = 0;
			r->type = AHI_S16S;
			r->frequency = (ULONG)sndRate;
			r->volume = sndMute ? 0 : 0x10000;
			r->position = 0x8000;
			r->link = link;
			SendIO((struct IORequest *)r);
			if (link) WaitIO((struct IORequest *)link);   /* the buffer before has played */
			link = r; cur ^= 1;
			sndBuffers++;
		}
		if (link) { AbortIO((struct IORequest *)link); WaitIO((struct IORequest *)link); }
		CloseDevice((struct IORequest *)req[0]);
	}
	if (req[1]) FreeVec(req[1]);
	if (req[0]) DeleteIORequest((struct IORequest *)req[0]);
	if (buf[0]) FreeVec(buf[0]);
	if (buf[1]) FreeVec(buf[1]);
	if (port) DeleteMsgPort(port);
	sndUp = 0;
	Forbid();                                            /* the main task may go once signalled: no switch until this one has ended */
	Signal(sndMain, 1UL << sndSig);
}

int platAudioOpen(int rate, void (*fill)(void *ctx, int16_t *out, int frames), void *ctx)
{
	char v[16];
	struct TagItem tags[5];
	int i;
	if (sndOn) return 0;
	if (GetVar((STRPTR)"RTSIGH_NOSOUND", (STRPTR)v, sizeof v, 0) >= 0) return -1;
	sndMute = GetVar((STRPTR)"RTSIGH_MUTE", (STRPTR)v, sizeof v, 0) >= 0;
	sndUnit = 0; sndUnitFixed = 0;
	sndArne = (SysBase->AttnFlags & (1U << 10)) && GetVar((STRPTR)"RTSIGH_AHI", (STRPTR)v, sizeof v, 0) < 0;   /* AFB_68080: a Vampire */
	if (GetVar((STRPTR)"RTSIGH_AHIUNIT", (STRPTR)v, sizeof v, 0) > 0) { sndUnit = atoi(v) & 3; sndUnitFixed = 1; }
	InitSemaphore(&sndLock);
	sndFill = fill; sndCtx = ctx; sndRate = rate; sndStop = 0; sndUp = 0; sndErr = 0; sndBuffers = 0;
	sndMain = FindTask(NULL);
	if ((sndSig = AllocSignal(-1)) < 0) return -1;
	tags[0].ti_Tag = NP_Entry; tags[0].ti_Data = (ULONG)sndTask;
	tags[1].ti_Tag = NP_Name; tags[1].ti_Data = (ULONG)"RTSigh sound";
	tags[2].ti_Tag = NP_Priority; tags[2].ti_Data = 1;   /* it sleeps while a buffer plays, and must not wait for a picture */
	tags[3].ti_Tag = NP_StackSize; tags[3].ti_Data = 32 * 1024;
	tags[4].ti_Tag = TAG_DONE; tags[4].ti_Data = 0;
	if (!CreateNewProc(tags)) { FreeSignal(sndSig); sndSig = -1; return -1; }
	for (i = 0; i < 100 && !sndUp; i++) {               /* until the device is open, or the process has given up */
		if (SetSignal(0, 0) & (1UL << sndSig)) break;
		Delay(1);
	}
	sndOn = 1;
	if (!sndUp) {
		int err = sndErr;
		platAudioClose();
		printf("rtsigh: no sound: ahi.device did not open (error %d)\n", err);
		return -1;
	}
	sndFrom = platMillis();
	return 0;
}

void platAudioLock(int lock)
{
	if (!sndOn) return;
	if (lock) ObtainSemaphore(&sndLock); else ReleaseSemaphore(&sndLock);
}

void platAudioClose(void)
{
	if (!sndOn) return;
	sndStop = 1;
	Wait(1UL << sndSig);                                 /* the process says when it is through */
	FreeSignal(sndSig); sndSig = -1;
	sndOn = 0;
	if (sndBuffers && sndArne) printf("rtsigh: sound: %lu buffers of %d samples at %d Hz in %lu ms, Arne channel %d%s\n", sndBuffers, ARNE_FRAMES, sndRate, (unsigned long)(platMillis() - sndFrom), arneCh, sndMute ? ", at volume 0" : "");
	else if (sndBuffers) printf("rtsigh: sound: %lu buffers of %d samples at %d Hz in %lu ms, AHI unit %d%s\n", sndBuffers, SND_FRAMES, sndRate, (unsigned long)(platMillis() - sndFrom), sndUnit, sndMute ? ", at volume 0" : "");
}
int  platTimerStart(void (*tick)(void *ctx, uint32_t now), void *ctx) { (void)tick; (void)ctx; return -1; }
void platTimerLock(int lock) { (void)lock; }
void platTimerStop(void) {}

/* The C library's own answer to Break is exit(), which must not happen on the swapped stack: Break
 * is taken in platPoll instead. */
void __chkabort(void) {}

/* The engine's main() on a stack of its own when the shell's is small. Only statics are touched
 * round StackSwap: locals live on the stack being swapped out. */
int rtsighMain(int argc, char **argv);
static struct StackSwapStruct swap;
static UBYTE *stackMem;
static int mainArgc, mainResult;
static char **mainArgv;

void platWorkbenchArgs(int *gameOut, int *editor)
{
	extern struct WBStartup *_WBenchMsg;
	struct WBStartup *wb = _WBenchMsg;
	struct Library *IconBase;
	int game = 0, k;
	*gameOut = *editor = 0;
	if (!wb || !(IconBase = OpenLibrary((CONST_STRPTR)"icon.library", 36))) return;
	for (k = wb->sm_NumArgs - 1; k >= 0 && !game; k--) {   /* the project first, then the program's own icon */
		struct DiskObject *d;
		BPTR old = CurrentDir(wb->sm_ArgList[k].wa_Lock);
		if ((d = GetDiskObject(wb->sm_ArgList[k].wa_Name))) {
			STRPTR v = FindToolType((CONST_STRPTR *)d->do_ToolTypes, (CONST_STRPTR)"GAME");
			if (v) game = atoi((const char *)v) == 2 ? 2 : atoi((const char *)v) == 1 ? 1 : 0;
			if (FindToolType((CONST_STRPTR *)d->do_ToolTypes, (CONST_STRPTR)"EDITOR")) *editor = 1;
			FreeDiskObject(d);
		}
		CurrentDir(old);
	}
	CloseLibrary(IconBase);
	*gameOut = game;
}

/* Started from a Workbench icon, libnix sends what rtsigh prints to this window: it opens on the
 * first line printed and closes when rtsigh ends (libnix's own default waits to be closed). */
const char *__stdiowin = "CON:0/12/640/120/RTSigh/AUTO/CLOSE";

static int finish(int argc, int rc)
{
	if (rc && argc == 0) {                  /* a failure after a Workbench start: let it be read */
		printf("\nPress Return, or close this window.\n");
		fflush(stdout);
		getchar();
	}
	return rc;
}

int main(int argc, char **argv)
{
	struct Task *task = FindTask(NULL);
	mainArgc = argc; mainArgv = argv;
	if ((ULONG)task->tc_SPUpper - (ULONG)task->tc_SPLower >= STACK_SIZE) return finish(argc, rtsighMain(argc, argv));
	if (!(stackMem = AllocVec(STACK_SIZE, MEMF_ANY))) { printf("rtsigh: no memory for its stack\n"); return finish(argc, 20); }
	swap.stk_Lower = stackMem; swap.stk_Upper = (ULONG)(stackMem + STACK_SIZE); swap.stk_Pointer = (APTR)(stackMem + STACK_SIZE);
	StackSwap(&swap);
	mainResult = rtsighMain(mainArgc, mainArgv);
	closeAll();
	StackSwap(&swap);
	FreeVec(stackMem);
	return finish(argc, mainResult);
}
