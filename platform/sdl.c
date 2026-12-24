/* The PC platform layer on SDL2: a resizable window, the surface shown scaled into it. Alt +
 * Enter switches between the window and the whole display. */
#include "plat.h"
#include <SDL.h>
#include <string.h>
#include <stdio.h>
#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#endif

static SDL_AudioDeviceID audioDev;

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static uint32_t pal[256];
static uint32_t *argb;
static int W, H, full, resized;
/* Even pixels at any window size (ours): where the window is not a whole number of times the
 * picture, plain nearest scaling makes some pixels wider than others. The picture is then first
 * enlarged a whole number of times with hard edges, and that is fitted to the window smoothly:
 * pixels stay sharp, with a thin blend only along their edges. At a whole multiple nothing
 * changes. RTSIGH_HARD=1 in the environment keeps plain nearest scaling. */
static SDL_Texture *mid; static int midK, hard = -1, even = 1;
int platSmooth(int on) { if (on >= 0) even = on; return 1; }

int platInit(int w, int h, int scale, const char *title)
{
	SDL_Rect use;
	SDL_SetHint("SDL_WINDOWS_DPI_AWARENESS", "permonitorv2");   /* Windows: real pixels, not stretched by the desktop's scaling */
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER)) return -1;
	SDL_InitSubSystem(SDL_INIT_AUDIO);                 /* optional: no sound is not an error */
	W = w; H = h;
	/* The window must fit the desktop, title bar included (ours: 40 pixels kept for it): a smaller
	 * scale where it would not, down to 1. A small screen (a virtual machine's) cut the edges off. */
	if (SDL_GetDisplayUsableBounds(0, &use) == 0)
		while (scale > 1 && (w * scale > use.w || h * scale > use.h - 40)) scale--;
	win = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w * scale, h * scale, SDL_WINDOW_RESIZABLE);
	if (!win) return -1;
	ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC);
	if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
	if (!ren) return -1;
	SDL_RenderSetLogicalSize(ren, w, h);
	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
	tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
	argb = SDL_malloc((size_t)w * h * 4);
	return tex && argb ? 0 : -1;
}

static uint8_t ptrPx[64 * 64];
static int ptrW, ptrH, ptrX, ptrY, ptrOn = -1, ptrScale;   /* ptrOn -1: the system's arrow (nothing set yet) */
static SDL_Cursor *ptrCursor;

static void pointerMake(void)                          /* the game's picture as the cursor, as large as the window shows its pixels */
{
	SDL_Surface *c;
	int w = 0, h = 0, sc, x, y;
	if (ptrOn < 0) return;
	if (!ptrOn) { SDL_ShowCursor(SDL_DISABLE); return; }
	if (win && W > 0 && H > 0) SDL_GetWindowSize(win, &w, &h);
	sc = W > 0 && w / W < h / H ? w / W : H > 0 ? h / H : 1;
	if (sc < 1) sc = 1;
	if (sc > 4) sc = 4;
	c = SDL_CreateRGBSurfaceWithFormat(0, ptrW * sc, ptrH * sc, 32, SDL_PIXELFORMAT_ARGB8888);
	if (!c) return;
	for (y = 0; y < ptrH * sc; y++)
		for (x = 0; x < ptrW * sc; x++) {
			uint8_t i = ptrPx[(y / sc) * ptrW + x / sc];
			((uint32_t *)((uint8_t *)c->pixels + y * c->pitch))[x] = i ? pal[i] : 0;
		}
	if (ptrCursor) SDL_FreeCursor(ptrCursor);
	ptrCursor = SDL_CreateColorCursor(c, ptrX * sc, ptrY * sc);
	SDL_FreeSurface(c);
	ptrScale = sc;
	if (ptrCursor) { SDL_SetCursor(ptrCursor); SDL_ShowCursor(SDL_ENABLE); }
}

void platIcon(const uint8_t *px, int w, int h, const uint8_t *rgb)
{
	SDL_Surface *s;
	int i;
	if (!win || !px || w < 1 || h < 1) return;
	s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
	if (!s) return;
	for (i = 0; i < w * h; i++) {
		const uint8_t *c = rgb + 3 * px[i];
		((uint32_t *)((uint8_t *)s->pixels + (i / w) * s->pitch))[i % w] = px[i] ? 0xff000000u | (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2] : 0;
	}
	SDL_SetWindowIcon(win, s);
	SDL_FreeSurface(s);
}

void platPointer(const uint8_t *px, int w, int h, int hx, int hy)
{
	if (!px || w <= 0 || h <= 0 || w > 64 || h > 64) { ptrOn = 0; pointerMake(); return; }
	memcpy(ptrPx, px, (size_t)w * (size_t)h);
	ptrW = w; ptrH = h; ptrX = hx; ptrY = hy; ptrOn = 1;
	pointerMake();
}

void platPalette(const uint8_t rgb[768])
{
	int i, same = 1;
	for (i = 0; i < 256; i++) {
		uint32_t c = 0xff000000u | (uint32_t)rgb[i * 3] << 16 | (uint32_t)rgb[i * 3 + 1] << 8 | rgb[i * 3 + 2];
		if (c != pal[i]) same = 0;
		pal[i] = c;
	}
	if (!same && ptrOn > 0) pointerMake();               /* its colours are the palette's */
}

void platVsync(int on) { if (ren) SDL_RenderSetVSync(ren, on ? 1 : 0); }

void platFullscreen(int on)
{
	full = on ? 1 : 0;
	if (win) SDL_SetWindowFullscreen(win, full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
}

int platResize(int w, int h, int scale)
{
	SDL_Rect use;
	if (!w || !win) return 0;                           /* nothing to do: a question, or no window (a bot's engine) */
	if (full) return 0;                                 /* the whole display: the picture is scaled into it as it is */
	if (SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(win) < 0 ? 0 : SDL_GetWindowDisplayIndex(win), &use) == 0)
		while (scale > 1 && (w * scale > use.w || h * scale > use.h - 40)) scale--;
	SDL_SetWindowSize(win, w * scale, h * scale);
	SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
	return 0;
}

int platModes(short (*out)[2], int max) { (void)out; (void)max; return 0; }   /* a window takes any size */

int platDisplaySize(int *w, int *h)
{
	SDL_DisplayMode m;
	int d = win ? SDL_GetWindowDisplayIndex(win) : 0;
	if (!SDL_WasInit(SDL_INIT_VIDEO) || SDL_GetDesktopDisplayMode(d < 0 ? 0 : d, &m) || m.w < 1 || m.h < 1) return 0;
	*w = m.w; *h = m.h;
	return 1;
}

int platRoom(int *w, int *h)
{
	SDL_Rect use;
	int d = win ? SDL_GetWindowDisplayIndex(win) : 0;
	if (full || !win) return platDisplaySize(w, h);
	if (SDL_GetDisplayUsableBounds(d < 0 ? 0 : d, &use) || use.w < 1 || use.h < 41) return 0;
	*w = use.w; *h = use.h - 40;                        /* as platResize keeps for the title bar */
	return 1;
}

void platPresent(const Surface *s)
{
	int x, y;
	if (s->w != W || s->h != H) {                       /* another size (the play screen may be larger than the menus') */
		SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, s->w, s->h);
		uint32_t *a = SDL_malloc((size_t)s->w * (size_t)s->h * 4);
		if (!t || !a) { if (t) SDL_DestroyTexture(t); SDL_free(a); return; }
		SDL_DestroyTexture(tex); SDL_free(argb);
		tex = t; argb = a; W = s->w; H = s->h;
		if (mid) { SDL_DestroyTexture(mid); mid = NULL; }
		SDL_RenderSetLogicalSize(ren, W, H);
		resized = 1;
		if (ptrOn > 0) pointerMake();
	}
	for (y = 0; y < H; y++)
		for (x = 0; x < W; x++) argb[y * W + x] = pal[s->px[y * s->pitch + x]];
	SDL_UpdateTexture(tex, NULL, argb, W * 4);
	SDL_RenderClear(ren);
	{
		int ow = 0, oh = 0, k = 0;
		if (hard < 0) { const char *e = SDL_getenv("RTSIGH_HARD"); hard = (e && *e && *e != '0') || !SDL_RenderTargetSupported(ren); }
		if (!hard && even && SDL_GetRendererOutputSize(ren, &ow, &oh) == 0 && ow > 0 && oh > 0) {
			int fit = ow * H < oh * W;                      /* the width binds */
			int num = fit ? ow : oh, den = fit ? W : H;
			if (num > den && num % den) {                   /* enlarged, and not a whole number of times */
				SDL_RendererInfo ri;
				k = num / den + 1;
				if (SDL_GetRendererInfo(ren, &ri) == 0 && ri.max_texture_width > 0)
					while (k > 1 && (W * k > ri.max_texture_width || H * k > ri.max_texture_height)) k--;
				if (k < 2) k = 0;
			}
		}
		if (k && (!mid || midK != k)) {
			if (mid) SDL_DestroyTexture(mid);
			mid = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, W * k, H * k);
			midK = k;
			if (mid) SDL_SetTextureScaleMode(mid, SDL_ScaleModeLinear);
		}
		if (k && mid && SDL_SetRenderTarget(ren, mid) == 0) {
			SDL_RenderCopy(ren, tex, NULL, NULL);
			SDL_SetRenderTarget(ren, NULL);
			SDL_RenderCopy(ren, mid, NULL, NULL);
		}
		else SDL_RenderCopy(ren, tex, NULL, NULL);
	}
	SDL_RenderPresent(ren);
}

static int keyIndex(SDL_Keycode k)
{
	switch (k) {
	case SDLK_LEFT: return KEY_LEFT;
	case SDLK_RIGHT: return KEY_RIGHT;
	case SDLK_UP: return KEY_UP;
	case SDLK_DOWN: return KEY_DOWN;
	case SDLK_ESCAPE: return KEY_ESCAPE;
	case SDLK_F12: return KEY_F12;
	case SDLK_F5: return KEY_F5;
	case SDLK_F9: return KEY_F9;
	case SDLK_BACKSPACE: return KEY_BACKSPACE;
	case SDLK_RETURN: case SDLK_KP_ENTER: return KEY_RETURN;
	case SDLK_LSHIFT: case SDLK_RSHIFT: return KEY_SHIFT;
	case SDLK_LCTRL: case SDLK_RCTRL: return KEY_CTRL;
	case SDLK_LALT: case SDLK_RALT: return KEY_ALT;
	case SDLK_F1: return KEY_F1;
	case SDLK_HOME: return KEY_HOME;
	case SDLK_END: return KEY_END;
	case SDLK_SPACE: return KEY_SPACE;
	case SDLK_PLUS: case SDLK_EQUALS: case SDLK_KP_PLUS: return KEY_PLUS;
	case SDLK_MINUS: case SDLK_KP_MINUS: return KEY_MINUS;
	case SDLK_COMMA: case SDLK_LESS: return KEY_LESS;
	case SDLK_PERIOD: case SDLK_GREATER: return KEY_GREATER;
	case SDLK_LEFTBRACKET: return KEY_LBRACKET;
	case SDLK_RIGHTBRACKET: return KEY_RBRACKET;
	case SDLK_F8: return KEY_F8;
	case SDLK_F10: return KEY_F10;
	case SDLK_F11: return KEY_F11;
	case SDLK_PAUSE: return KEY_PAUSE;
	case SDLK_TAB: return KEY_TAB;
	default: return k >= SDLK_0 && k <= SDLK_9 ? KEY_0 + (int)(k - SDLK_0) : -1;
	}
}

void platPoll(Input *in)
{
	static uint8_t upLate[sizeof in->key];   /* keys let go while their press was still unread (the game clears hit when it reads) */
	SDL_Event e; int k;
	for (k = 0; k < (int)sizeof in->key; k++) if (upLate[k] && !in->hit[k]) { in->key[k] = 0; upLate[k] = 0; }
	while (SDL_PollEvent(&e)) {
		switch (e.type) {
		case SDL_QUIT: in->quit = 1; break;
		case SDL_KEYDOWN: case SDL_KEYUP:
			if (e.key.keysym.sym == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT)) { if (e.type == SDL_KEYDOWN && !e.key.repeat) platFullscreen(!full); break; }
			if ((k = keyIndex(e.key.keysym.sym)) >= 0) {
				if (e.type == SDL_KEYDOWN) { in->key[k] = 1; upLate[k] = 0; if (!e.key.repeat) in->hit[k] = 1; }
				else if (in->hit[k]) upLate[k] = 1;          /* let go before the game saw it down: it stays down until it has */
				else in->key[k] = 0;
			}
			if (e.type == SDL_KEYDOWN && !e.key.repeat && e.key.keysym.sym >= SDLK_a && e.key.keysym.sym <= SDLK_z && in->ntyped < (int)sizeof in->typed)
				in->typed[in->ntyped++] = (char)e.key.keysym.sym;
			break;
		case SDL_TEXTINPUT: {
			const char *t = e.text.text;
			for (; *t; t++) if ((unsigned char)*t >= ' ' && (unsigned char)*t < 127 && in->ntext < (int)sizeof in->text) in->text[in->ntext++] = *t;
			break;
		}
		case SDL_MOUSEMOTION: in->mx = e.motion.x; in->my = e.motion.y; in->mouseIn = 1; break;
		case SDL_MOUSEWHEEL: in->wheel += e.wheel.y; break;
		case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: {
			unsigned bit = e.button.button == SDL_BUTTON_LEFT ? 1u : e.button.button == SDL_BUTTON_RIGHT ? 2u : 0u;
			in->mx = e.button.x; in->my = e.button.y;
			if (e.type == SDL_MOUSEBUTTONDOWN) { in->buttons |= bit; in->pressed |= bit; in->pmx = in->mx; in->pmy = in->my; }
			else { in->buttons &= ~bit; in->released |= bit; in->rmx = in->mx; in->rmy = in->my; }
			break;
		}
		case SDL_WINDOWEVENT:
			if (e.window.event == SDL_WINDOWEVENT_LEAVE) in->mouseIn = 0;
			if (e.window.event == SDL_WINDOWEVENT_ENTER) in->mouseIn = 1;
			if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED && ptrOn > 0) pointerMake();   /* the pointer as large as the pixels now */
			break;
		}
	}
	if (resized) {                                      /* the surface shown changed size: the mouse in its pixels, before it next moves */
		int wx, wy; float lx, ly;
		SDL_GetMouseState(&wx, &wy);
		SDL_RenderWindowToLogical(ren, wx, wy, &lx, &ly);
		in->mx = (int)lx; in->my = (int)ly;
		resized = 0;
	}
}

uint32_t platMillis(void) { return SDL_GetTicks(); }
void platSleep(uint32_t ms) { SDL_Delay(ms); }

void platQuit(void)
{
	if (ptrCursor) SDL_FreeCursor(ptrCursor);
	ptrCursor = NULL;
	SDL_free(argb);
	if (tex) SDL_DestroyTexture(tex);
	if (ren) SDL_DestroyRenderer(ren);
	if (win) SDL_DestroyWindow(win);
	if (audioDev) SDL_CloseAudioDevice(audioDev);
	audioDev = 0;
	SDL_Quit();
}

void platSaveDir(char *out, int size)
{
	char *p;
	const char *home = SDL_getenv("RTSIGH_HOME");        /* another folder (the bots use one of their own) */
	if (home && *home) { SDL_snprintf(out, (size_t)size, "%s/", home); return; }
	p = SDL_GetPrefPath("RTSigh", "rtsigh");           /* e.g. ~/.local/share/RTSigh/rtsigh/ */
	if (!p) { if (size > 0) out[0] = 0; return; }
	SDL_snprintf(out, (size_t)size, "%s", p);
	SDL_free(p);
}

#ifdef _WIN32
/* The Windows program has no console of its own (no black window behind the game). Started from a
 * command prompt it writes to that prompt; redirected output (a pipe, a file) is left alone. */
__attribute__((constructor)) static void winConsole(void)
{
	HANDLE o = GetStdHandle(STD_OUTPUT_HANDLE), e = GetStdHandle(STD_ERROR_HANDLE);
	int needOut = !o || o == INVALID_HANDLE_VALUE, needErr = !e || e == INVALID_HANDLE_VALUE;
	if ((needOut || needErr) && AttachConsole(ATTACH_PARENT_PROCESS)) {
		if (needOut) freopen("CONOUT$", "w", stdout);
		if (needErr) freopen("CONOUT$", "w", stderr);
	}
}
#endif

static int headless(void)
{
	const char *d = SDL_getenv("SDL_VIDEODRIVER");
	return d && (!strcmp(d, "dummy") || !strcmp(d, "offscreen"));
}

void platMessage(const char *text)
{
	if (!headless()) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "RTSigh", text, NULL);
}

#ifdef _WIN32
int platAskFolder(const char *title, char *out, int size)
{
	BROWSEINFOA bi; LPITEMIDLIST id; char p[MAX_PATH];
	if (headless()) return -1;
	CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
	memset(&bi, 0, sizeof bi);
	bi.lpszTitle = title;
	bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_NONEWFOLDERBUTTON | BIF_EDITBOX;   /* the box: a path can be pasted */
	if (!(id = SHBrowseForFolderA(&bi))) return -1;
	p[0] = 0;
	SHGetPathFromIDListA(id, p);
	CoTaskMemFree(id);
	if (!p[0] || (int)strlen(p) >= size) return -1;
	strcpy(out, p);
	return 0;
}
#else
/* The Mac's own chooser through osascript; on Linux zenity or kdialog, whichever is installed. */
static int askWith(const char *cmd, char *out, int size)
{
	FILE *f = popen(cmd, "r"); size_t n;
	if (!f) return -1;
	n = fread(out, 1, (size_t)size - 1, f);
	out[n] = 0;
	if (pclose(f) != 0) return -1;
	while (n && (out[n - 1] == '\n' || out[n - 1] == '\r')) out[--n] = 0;
	return n ? 0 : -1;
}

int platAskFolder(const char *title, char *out, int size)
{
	char cmd[700], t[300]; size_t i, k = 0;
	if (headless() || size < 2) return -1;
	for (i = 0; title[i] && k + 1 < sizeof t; i++)       /* the title goes inside quotes: keep it plain */
		if (title[i] != '"' && title[i] != '\'' && title[i] != '\\' && title[i] != '$' && title[i] != '`') t[k++] = title[i];
	t[k] = 0;
#ifdef __APPLE__
	snprintf(cmd, sizeof cmd, "osascript -e 'POSIX path of (choose folder with prompt \"%s\")' 2>/dev/null", t);
	return askWith(cmd, out, size);
#else
	snprintf(cmd, sizeof cmd, "zenity --file-selection --directory --title=\"%s\" 2>/dev/null", t);
	if (!askWith(cmd, out, size)) return 0;
	snprintf(cmd, sizeof cmd, "kdialog --title \"%s\" --getexistingdirectory \"$HOME\" 2>/dev/null", t);
	return askWith(cmd, out, size);
#endif
}
#endif

static void (*audioFill)(void *, int16_t *, int);
static void *audioCtx;

static void audioCallback(void *u, Uint8 *stream, int len)
{
	(void)u;
	audioFill(audioCtx, (int16_t *)stream, len / 2);
}

int platAudioOpen(int rate, void (*fill)(void *ctx, int16_t *out, int frames), void *ctx)
{
	SDL_AudioSpec want, got;
	if (audioDev) return 0;
	SDL_zero(want);
	want.freq = rate; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 1024;
	want.callback = audioCallback;
	audioFill = fill; audioCtx = ctx;
	audioDev = SDL_OpenAudioDevice(NULL, 0, &want, &got, 0);
	if (!audioDev) return -1;
	SDL_PauseAudioDevice(audioDev, 0);
	return 0;
}

void platAudioLock(int lock) { if (audioDev) { if (lock) SDL_LockAudioDevice(audioDev); else SDL_UnlockAudioDevice(audioDev); } }
void platAudioClose(void) { if (audioDev) SDL_CloseAudioDevice(audioDev); audioDev = 0; }

static SDL_Thread *timerThread;
static SDL_mutex *timerMutex;
static volatile int timerRun;
static void (*timerTick)(void *, uint32_t);
static void *timerCtx;

static int timerLoop(void *u)
{
	(void)u;
	while (timerRun) {
		SDL_LockMutex(timerMutex);
		timerTick(timerCtx, SDL_GetTicks());
		SDL_UnlockMutex(timerMutex);
		SDL_Delay(1);
	}
	return 0;
}

int platTimerStart(void (*tick)(void *ctx, uint32_t now), void *ctx)
{
	if (timerThread) return 0;
	if (!(timerMutex = SDL_CreateMutex())) return -1;
	timerTick = tick; timerCtx = ctx; timerRun = 1;
	if (!(timerThread = SDL_CreateThread(timerLoop, "rtsigh-timer", NULL))) { timerRun = 0; return -1; }
	SDL_SetThreadPriority(SDL_THREAD_PRIORITY_HIGH);
	return 0;
}

void platTimerLock(int lock) { if (timerMutex) { if (lock) SDL_LockMutex(timerMutex); else SDL_UnlockMutex(timerMutex); } }

void platTimerStop(void)
{
	if (!timerThread) return;
	timerRun = 0; SDL_WaitThread(timerThread, NULL); timerThread = NULL;
	SDL_DestroyMutex(timerMutex); timerMutex = NULL;
}
