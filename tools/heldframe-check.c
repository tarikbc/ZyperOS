/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-heldframe: the launcher's frames while a game still holds the
 * display (display_lost, src/device/pixel2.c and src/device/rg35xxsp.c).
 *
 * plat_present holds such a frame back. SDL sends what was drawn on only at
 * a present, a change of target or a flush, and a held frame has none of the
 * first two: SDL kept every frame's vertices, in a buffer that doubled for
 * as long as the shelf moved. The driver runs what it was given at a buffer
 * swap or a glFlush, and kept every draw the same way. And with no flip to wait for, the frames came
 * as fast as the CPU drew them.
 *
 * plat_present is cut out of each device file as it is (the make rule) and
 * run here on SDL's software renderer, SDL's allocations counted, with the
 * real src/displayback.c asking a stand-in display on a clock that moves only
 * when displayback.c waits.
 *
 *   SDL_VIDEODRIVER=dummy build-native/heldframe/pixel2-check */
#include "displayback.h"

#include <SDL.h>
#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The driver told to run what it was given: glFlush, counted. The software
 * renderer has no driver, so its lookup is answered here. */
static int flushes;
static void t_glflush(void) { flushes++; }
static void *t_lookup(const char *name) { return strcmp(name, "glFlush") ? NULL : (void *)t_glflush; }
#define SDL_GL_GetProcAddress t_lookup
#include "heldframe.h"

static int fails;

#define CHECK(cond, ...) do { \
	bool ok_ = (cond); \
	printf("%s", ok_ ? "  ok   " : "  FAIL "); printf(__VA_ARGS__); printf("\n"); \
	if (!ok_) fails++; \
} while (0)

/* SDL's largest single buffer */
static size_t largest;
static void *t_malloc(size_t n) { if (n > largest) largest = n; return malloc(n); }
static void *t_calloc(size_t n, size_t z) { if (n * z > largest) largest = n * z; return calloc(n, z); }
static void *t_realloc(void *p, size_t n) { if (n > largest) largest = n; return realloc(p, n); }

/* The display: somebody else's until free_at */
static unsigned now_ms, free_at;
static unsigned fake_now(void) { return now_ms; }
static void fake_sleep(unsigned ms) { now_ms += ms; }
static int fake_ioctl(int fd, unsigned long request, void *arg)
{
	(void)fd; (void)request; (void)arg;
	if (now_ms >= free_at) return 0;
	errno = EBUSY;
	return -1;
}

/* What is around the cut code */
typedef struct { SDL_Texture *tex; SDL_Rect src, dst; SDL_Color bg; } plat_under;
static struct { bool on; SDL_Texture *tex; SDL_Rect src, dst; SDL_Color bg; } under;
static SDL_Renderer *ren;
static SDL_Texture  *screen_tex;
static bool          video_shown = true, display_lost, g_port_menu;
static Uint32        display_lost_at;
static int           shown;
static void wdog_feed(void) { }
static void plat_grab_frame(SDL_Renderer *r, const plat_under *u) { (void)r; (void)u; }
static void plat_overlay_present(SDL_Renderer *r) { (void)r; }
static void take_from_splash(void) { }
static void signal_splash(int sig) { (void)sig; }
static bool take_back(unsigned max_ms, int *err) { return displayback_master(3, max_ms, err) >= 0; }
static void show_screen(void)
{
	SDL_SetRenderTarget(ren, NULL);
	SDL_RenderCopy(ren, screen_tex, NULL, NULL);
	SDL_RenderPresent(ren);
	SDL_SetRenderTarget(ren, screen_tex);
	shown++;
}

#include HELD_PART

/* A shelf's worth of drawing, and its present */
static void frame(int n)
{
	SDL_FRect r = { 0, 0, 8, 8 };
	int i;

	for (i = 0; i < 300; i++) {
		r.x = (float)((i * 7 + n) % 300);
		r.y = (float)(i % 200);
		SDL_SetRenderDrawColor(ren, (Uint8)i, (Uint8)n, 90, 255);
		SDL_RenderFillRectF(ren, &r);
	}
	plat_present();
}

int main(void)
{
	SDL_Window *win;
	size_t usual;
	unsigned t0;
	int i;

	printf("check-heldframe (%s):\n", HELD_FILE);
	displayback_ioctl = fake_ioctl;
	displayback_now_ms = fake_now;
	displayback_sleep_ms = fake_sleep;
	SDL_SetMemoryFunctions(t_malloc, t_calloc, t_realloc, free);
	SDL_SetHint(SDL_HINT_RENDER_BATCHING, "1");
	if (SDL_Init(SDL_INIT_VIDEO) != 0 ||
	    !(win = SDL_CreateWindow("held", 0, 0, 320, 240, SDL_WINDOW_HIDDEN)) ||
	    !(ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE | SDL_RENDERER_TARGETTEXTURE)) ||
	    !(screen_tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, 320, 240))) {
		printf("  FAIL SDL: %s\n", SDL_GetError());
		return 1;
	}
	SDL_SetRenderTarget(ren, screen_tex);

	largest = 0;
	for (i = 0; i < 20; i++) frame(i);
	usual = largest;
	CHECK(shown == 20 && now_ms == 0, "the display ours: 20 frames, all shown, none waited for");

	display_lost = true;
	free_at = 1000000;
	largest = 0;
	shown = 0;
	for (i = 0; i < 600; i++) frame(i);
	CHECK(shown == 0, "a game holds the display: 600 frames, none shown");
	CHECK(flushes == 600, "the driver is told to run each of them (%d)", flushes);
	CHECK(largest <= usual * 2 + 65536, "SDL keeps no frame's drawing (largest buffer %zu KB)", largest / 1024);
	CHECK(now_ms >= 600 * 16 && now_ms <= 600 * 17, "a held frame takes a frame's time (%u ms for 600)", now_ms);

	t0 = now_ms;
	free_at = now_ms + 5;
	frame(0);
	CHECK(shown == 1 && !display_lost, "the display let go in a frame's wait: that frame is shown");
	CHECK(now_ms - t0 <= 8, "and soon after (%u ms, the display free at 5)", now_ms - t0);
	t0 = now_ms;
	for (i = 0; i < 20; i++) frame(i);
	CHECK(shown == 21 && now_ms == t0, "the frames after it are shown and wait for nothing");

	SDL_Quit();
	if (fails) printf("check-heldframe: %d failed\n", fails);
	return fails != 0;
}
