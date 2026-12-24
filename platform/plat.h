/* What the engine needs from a platform: a window or screen showing one 8-bit surface through a
 * 256-colour palette, the mouse and keys, and a clock. platform/sdl.c is the PC version; the V4
 * gets its own. */
#ifndef PLAT_H
#define PLAT_H
#include <stdint.h>
#include "../engine/gfx.h"

enum { KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_ESCAPE, KEY_F12, KEY_F5, KEY_F9, KEY_BACKSPACE, KEY_RETURN, KEY_SHIFT, KEY_CTRL, KEY_ALT, KEY_F1,
       KEY_HOME, KEY_END, KEY_SPACE, KEY_PLUS, KEY_MINUS, KEY_LESS, KEY_GREATER, KEY_LBRACKET, KEY_RBRACKET, KEY_F8, KEY_F10, KEY_F11,
       KEY_PAUSE, KEY_TAB,
       KEY_0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9, KEY_COUNT };

typedef struct {
	int quit;                          /* the window was closed */
	int mx, my;                        /* mouse, in surface pixels */
	int mouseIn;                       /* the mouse is over the window */
	unsigned buttons;                  /* bit 0 left, bit 1 right: held now */
	unsigned pressed, released;        /* went down / up since the engine last cleared them */
	int pmx, pmy, rmx, rmy;            /* where the last press and release happened */
	uint8_t key[KEY_COUNT];            /* held down */
	uint8_t hit[KEY_COUNT];            /* pressed since the engine last cleared them (a quick tap may be down and up between polls) */
	char typed[16]; int ntyped;        /* letters a-z pressed since the engine last cleared them */
	char text[32]; int ntext;          /* printable characters typed, as text (names) */
	int wheel;                         /* mouse wheel notches since the engine last cleared them: up positive */
} Input;

int      platInit(int w, int h, int scale, const char *title);   /* window = w, h times scale; 0 on success */
void     platIcon(const uint8_t *px, int w, int h, const uint8_t *rgb);   /* the window's icon: indices, 0 clear, into rgb */
void     platPalette(const uint8_t rgb[768]);         /* 8-bit RGB */
void     platPresent(const Surface *s);               /* a surface of any size, scaled into the window; the mouse is then in its pixels */
int      platSmooth(int on);                          /* pixels of one size at any window size, on or off; -1 asks: 1 when this system can */
void     platVsync(int on);                           /* show pictures in step with the display (on at first where it can be) */
void     platFullscreen(int on);                      /* the whole display, at its own resolution */
/* The play screen changes size while running: the window follows (w, h times scale, as platInit; the
 * whole display stays as it is). 0 done; -1 not on this system, the size then counts from the next
 * start. With w 0 it only answers. */
int      platResize(int w, int h, int scale);
/* The picture sizes this system has screen modes for, where it has a fixed set (an Amiga's screen
 * modes of 256 colours): up to max into out, their number returned; 0: any size goes (a window). */
int      platModes(short (*out)[2], int max);
int      platDisplaySize(int *w, int *h);             /* the display the window is on, in pixels; 0 when not known */
int      platRoom(int *w, int *h);                    /* the pixels a picture can fill as things are: the display when it has it all, else the room a window has on it; 0 when not known */
/* The mouse pointer: w x h palette indices (0 clear) in the colours of the palette shown, the
 * hotspot at hx, hy; NULL hides it. The platform keeps a copy and recolours it when the palette
 * changes. */
void     platPointer(const uint8_t *px, int w, int h, int hx, int hy);
void     platPoll(Input *in);
uint32_t platMillis(void);
void     platSleep(uint32_t ms);
void     platQuit(void);
/* A folder for saved games, ending in a separator (on the PC the user's data folder); "" if none. */
void     platSaveDir(char *out, int size);
/* A box with a message the player must see (a start that cannot go on), where the system has one. */
void     platMessage(const char *text);
/* The system's "choose a folder" window: 0 and the folder in out, -1 if cancelled or there is none. */
int      platAskFolder(const char *title, char *out, int size);
/* Sound: the platform calls fill from its own thread for `frames` mono 16-bit samples at `rate`
 * Hz; platAudioLock(1)/(0) keeps it out while the engine changes what is playing. 0 on success. */
int      platAudioOpen(int rate, void (*fill)(void *ctx, int16_t *out, int frames), void *ctx);
void     platAudioLock(int lock);
void     platAudioClose(void);
/* MIDI out: port is "client:port", part of a port's name, or NULL/"" for the first hardware
 * output found; 0 on success. platMidiSend takes one complete message. */
int      platMidiOpen(const char *port);
void     platMidiSend(const uint8_t *msg, int len);
void     platMidiClose(void);
const char *platMidiName(void);        /* the port opened, for messages */
/* A thread calling tick(ctx, platMillis()) about every millisecond; platTimerLock keeps it out. */
int      platTimerStart(void (*tick)(void *ctx, uint32_t now), void *ctx);
void     platTimerLock(int lock);
void     platTimerStop(void);
#if defined(__amigaos__) || defined(__AMIGA__)
/* Started from a project icon (War Wind, War Wind II, their editors): its GAME tooltype (1 or 2,
 * else 0) and whether it has EDITOR. */
void platWorkbenchArgs(int *game, int *editor);
#endif
#endif
