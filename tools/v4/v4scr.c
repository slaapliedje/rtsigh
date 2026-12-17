/* v4scr: look at and drive the Amiga's screen from a remote shell, for testing GUI programs
 * (the Installer, requesters) on a machine nobody is sitting at.
 *   v4scr shot FILE            the front screen as a PPM picture (P6, 8-bit RGB)
 *   v4scr click X Y [right|double]  move the pointer to X,Y on the front screen and click
 *   v4scr move X Y             only move the pointer
 *   v4scr key CODE             press and release a raw key (hex, e.g. 44 = Return, 45 = Esc)
 *   v4scr type TEXT            type text (letters, digits, space, : / . - _)
 *   v4scr screens              list the screens, front first
 * Build with ApolloCrossDev's GCC-6.50-Dev (its headers have cybergraphics):
 *   m68k-amigaos-gcc -O2 -m68060 -noixemul -Wall -o v4scr tools/v4/v4scr.c
 * shot reads the screen's own bitmap: a program that shows a frame buffer of its own (rtsigh does)
 * comes out in the wrong colours; use its own screenshot trigger for that. */
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#define CyberGfxBase v4scrCgx   /* our own name: libnix would open it at start under another name, and fail */
#include <proto/cybergraphics.h>
#include <cybergraphx/cybergraphics.h>
#include <intuition/intuitionbase.h>
#include <devices/input.h>
#include <devices/inputevent.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

struct IntuitionBase *IntuitionBase;
struct Library *CyberGfxBase;

static struct Screen *front(void)
{
	ULONG l = LockIBase(0);
	struct Screen *s = IntuitionBase->FirstScreen;
	UnlockIBase(l);
	return s;
}

static int shot(const char *file)
{
	struct Screen *s = front();
	int w = s->Width, h = s->Height, y, n = 16;
	UBYTE *buf;
	BPTR f;
	char head[40];
	if (!(CyberGfxBase = OpenLibrary((CONST_STRPTR)"cybergraphics.library", 41))) { printf("no cybergraphics.library\n"); return 20; }
	if (!(buf = AllocVec(w * 3 * n, MEMF_ANY))) return 20;
	if (!(f = Open((CONST_STRPTR)file, MODE_NEWFILE))) { FreeVec(buf); printf("can't write %s\n", file); return 20; }
	sprintf(head, "P6\n%d %d\n255\n", w, h);
	Write(f, head, strlen(head));
	for (y = 0; y < h; y += n) {
		int rows = h - y < n ? h - y : n;
		ReadPixelArray(buf, 0, 0, w * 3, &s->RastPort, 0, y, w, rows, RECTFMT_RGB);
		Write(f, buf, w * 3 * rows);
	}
	Close(f);
	FreeVec(buf);
	CloseLibrary(CyberGfxBase);
	printf("%dx%d %s\n", w, h, s->Title ? (char *)s->Title : "");
	return 0;
}

static struct MsgPort *port;
static struct IOStdReq *io;

static void send(struct InputEvent *ev)
{
	ev->ie_NextEvent = NULL;
	io->io_Command = IND_WRITEEVENT;
	io->io_Data = ev;
	io->io_Length = sizeof(*ev);
	DoIO((struct IORequest *)io);
}

static void moveTo(int x, int y)
{
	struct InputEvent ev;
	struct IEPointerPixel pp;
	memset(&ev, 0, sizeof ev);
	pp.iepp_Screen = front();
	pp.iepp_Position.X = x;
	pp.iepp_Position.Y = y;
	ev.ie_Class = IECLASS_NEWPOINTERPOS;
	ev.ie_SubClass = IESUBCLASS_PIXEL;
	ev.ie_Code = IECODE_NOBUTTON;
	ev.ie_EventAddress = &pp;
	send(&ev);
}

static void button(int right, int up)
{
	struct InputEvent ev;
	memset(&ev, 0, sizeof ev);
	ev.ie_Class = IECLASS_RAWMOUSE;
	ev.ie_Code = (right ? IECODE_RBUTTON : IECODE_LBUTTON) | (up ? IECODE_UP_PREFIX : 0);
	ev.ie_Qualifier = IEQUALIFIER_RELATIVEMOUSE | (up ? 0 : (right ? IEQUALIFIER_RBUTTON : IEQUALIFIER_LEFTBUTTON));
	send(&ev);
}

static void key(int code, int shift)
{
	struct InputEvent ev;
	memset(&ev, 0, sizeof ev);
	ev.ie_Class = IECLASS_RAWKEY;
	ev.ie_Qualifier = shift ? IEQUALIFIER_LSHIFT : 0;
	ev.ie_Code = code;
	send(&ev);
	ev.ie_Code = code | IECODE_UP_PREFIX;
	send(&ev);
}

/* US keymap raw codes */
static int rawOf(char c, int *shift)
{
	static const char *row1 = "1234567890-=", *row2 = "qwertyuiop", *row3 = "asdfghjkl", *row4 = "zxcvbnm,./";
	const char *p;
	*shift = 0;
	if (c >= 'A' && c <= 'Z') { *shift = 1; c += 32; }
	if (c == '_') { *shift = 1; c = '-'; }
	if (c == ':') { *shift = 1; return 0x29; }
	if (c == ' ') return 0x40;
	if ((p = strchr(row1, c))) return 0x01 + (p - row1);
	if ((p = strchr(row2, c))) return 0x10 + (p - row2);
	if ((p = strchr(row3, c))) return 0x20 + (p - row3);
	if ((p = strchr(row4, c))) return 0x31 + (p - row4);
	return -1;
}

int main(int argc, char **argv)
{
	int rc = 0;
	if (argc < 2) { printf("v4scr shot FILE | click X Y [right] | move X Y | key HEX | type TEXT | screens\n"); return 5; }
	if (!(IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 39))) return 20;
	if (!strcmp(argv[1], "shot") && argc > 2) rc = shot(argv[2]);
	else if (!strcmp(argv[1], "screens")) {
		ULONG l = LockIBase(0);
		struct Screen *s;
		for (s = IntuitionBase->FirstScreen; s; s = s->NextScreen)
			printf("%dx%d at %d,%d %s\n", s->Width, s->Height, s->LeftEdge, s->TopEdge, s->Title ? (char *)s->Title : "");
		UnlockIBase(l);
	} else {
		port = CreateMsgPort();
		io = (struct IOStdReq *)CreateIORequest(port, sizeof(*io));
		if (!io || OpenDevice((CONST_STRPTR)"input.device", 0, (struct IORequest *)io, 0)) { printf("no input.device\n"); return 20; }
		if (!strcmp(argv[1], "click") && argc > 3) {
			int right = argc > 4 && !strcmp(argv[4], "right"), twice = argc > 4 && !strcmp(argv[4], "double"), i;
			moveTo(atoi(argv[2]), atoi(argv[3]));
			Delay(5);
			for (i = 0; i <= twice; i++) {
				button(right, 0);
				Delay(3);
				button(right, 1);
				Delay(3);
			}
		} else if (!strcmp(argv[1], "move") && argc > 3) moveTo(atoi(argv[2]), atoi(argv[3]));
		else if (!strcmp(argv[1], "key") && argc > 2) key(strtol(argv[2], NULL, 16), 0);
		else if (!strcmp(argv[1], "type") && argc > 2) {
			const char *t;
			int i, sh, c;
			for (i = 2; i < argc; i++) {
				if (i > 2) key(0x40, 0);
				for (t = argv[i]; *t; t++) {
					if ((c = rawOf(*t, &sh)) < 0) { printf("can't type '%c'\n", *t); rc = 10; continue; }
					key(c, sh);
				}
			}
		} else { printf("unknown command\n"); rc = 5; }
		CloseDevice((struct IORequest *)io);
		DeleteIORequest((struct IORequest *)io);
		DeleteMsgPort(port);
	}
	CloseLibrary((struct Library *)IntuitionBase);
	return rc;
}
