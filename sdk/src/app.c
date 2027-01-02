/* SPDX-License-Identifier: MIT */
/* Opening and closing an app, and its screen. */
#include "internal.h"

#include <SDL.h>

#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Where a handheld's image keeps the facts of the handheld it is, for an
 * app the system started without saying (ZY_FACTS) */
#define FACTS_DEFAULT "/usr/share/zyperos/sdk/facts/default.txt"

/* The canvas's height in units, on every handheld, and the room to keep
 * from each edge */
#define UNITS_H 768
#define SAFE    24

/* Each thread's own: a picture decoded on the library's thread (image.c)
 * says what is wrong with it there, and the app's zy_error is not touched
 * until the app takes that picture */
static _Thread_local char error[256];
static zy_app *open_app;

void zy__fail(const char *format, ...)
{
	va_list ap;

	va_start(ap, format);
	vsnprintf(error, sizeof error, format, ap);
	va_end(ap);
	fprintf(stderr, "libzyper: %s\n", error);
}

void zy__refuse(const char *format, ...)
{
	/* Asked each time: a refusal is rare, and whoever looks for one may
	 * turn the switch on while the app runs under a debugger */
	const char *debug = getenv("ZY_DEBUG");
	va_list ap;

	va_start(ap, format);
	vsnprintf(error, sizeof error, format, ap);
	va_end(ap);
	if (debug && *debug && strcmp(debug, "0") != 0) fprintf(stderr, "libzyper: %s\n", error);
}

void zy__fail_clear(void)
{
	error[0] = '\0';
}

const char *zy_error(void)
{
	return error;
}

int zy_level(void)
{
	return ZY_API;
}

bool zy__on_handheld(void)
{
	return access(FACTS_DEFAULT, F_OK) == 0;
}

unsigned zy__ms(zy_app *app)
{
	/* With a script the clock is the frames counted, 60 to the second: what
	 * is drawn depends on the script alone, not on how long a frame took */
	if (app->script.on) return (unsigned)(app->frames * 50 / 3);
	return SDL_GetTicks() - app->t0;
}

unsigned zy_time(zy_app *app)
{
	return app ? zy__ms(app) : 0;
}

bool zy__clock_set_at(long long seconds)
{
	const time_t t = (time_t)seconds;
	struct tm tm;

	return localtime_r(&t, &tm) && tm.tm_year + 1900 >= ZY_CLOCK_SET_YEAR;
}

bool zy_clock_set(zy_app *app)
{
	return app && zy__clock_set_at((long long)time(NULL));
}

zy_screen zy__canvas_system(zy_app *app)
{
	enum { LEAST_W = 1024 };
	const zy_screen was = app->screen;

	if (was.units_w < LEAST_W) {
		app->screen.scale = (float)was.w / (float)LEAST_W;
		app->screen.units_w = LEAST_W;
		app->screen.units_h = (int)((float)was.h / app->screen.scale);
	}
	return was;
}

void zy__life_push(zy_app *app, zy_event_type type)
{
	if (app->life_count == ZY_LIFE) {
		app->life_head = (app->life_head + 1) % ZY_LIFE;
		app->life_count--;
	}
	app->life[(app->life_head + app->life_count) % ZY_LIFE] = type;
	app->life_count++;
}

void zy__life_unpoll(zy_app *app, zy_event_type type)
{
	/* Full: the newest waiting gives its place, as a push drops the oldest */
	if (app->life_count == ZY_LIFE) app->life_count--;
	app->life_head = (app->life_head + ZY_LIFE - 1) % ZY_LIFE;
	app->life[app->life_head] = type;
	app->life_count++;
}

static bool facts_open(zy_app *app)
{
	const char *path = getenv("ZY_FACTS");
	FILE *there;

	zy__facts_plain(&app->facts);
	if (path && *path) return zy__facts_read(&app->facts, path);
	/* Not said: the image's own handheld, where this is a handheld */
	there = fopen(FACTS_DEFAULT, "r");
	if (!there) return true;
	fclose(there);
	return zy__facts_read(&app->facts, FACTS_DEFAULT);
}

/* The window: the whole display where the display is the handheld's panel,
 * and a window of the panel's pixels where the display has room around one
 * (a computer's) */
static bool screen_open(zy_app *app, const char *title)
{
	const struct zy_facts *f = &app->facts;
	Uint32 flags = 0;
	SDL_DisplayMode mode;
	SDL_RendererInfo info;
	bool whole = true;
	int w, h;

	const char *driver = SDL_GetCurrentVideoDriver();

	if (SDL_GetDesktopDisplayMode(0, &mode) == 0 && mode.w > f->screen_w && mode.h > f->screen_h)
		whole = false;
	/* No display at all (SDL's dummy driver, on a machine that only checks
	 * or takes pictures): there is no panel to fill, and the picture is
	 * the handheld's own pixels whatever size that driver says it has */
	app->headless = driver && strcmp(driver, "dummy") == 0;
	if (app->headless) whole = false;
	if (whole) flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
	if (app->flags & ZY_OWN_GL) {
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
		flags |= SDL_WINDOW_OPENGL;
	}
	app->window = SDL_CreateWindow(title ? title : "", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
	                               f->screen_w, f->screen_h, flags);
	if (!app->window) {
		zy__fail("no window: %s", SDL_GetError());
		return false;
	}
	if (whole) SDL_ShowCursor(SDL_DISABLE);
	if (app->flags & ZY_OWN_GL) {
		SDL_GL_GetDrawableSize(app->window, &w, &h);
	} else {
		/* OpenGL ES 2, the driver every handheld's GPU has, unless the
		 * environment names another (SDL_RENDER_DRIVER); a computer with
		 * no such driver gets the one SDL picks. SDL 2 takes the name as
		 * a wish and picks another by itself. SDL 2 on top of SDL 3
		 * (sdl2-compat, Homebrew's sdl2) takes it as the only one, and
		 * a Mac has no OpenGL ES 2: so the name is taken back */
		SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER, "opengles2", SDL_HINT_DEFAULT);
		app->renderer = SDL_CreateRenderer(app->window, -1,
		                                   SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
		if (!app->renderer) {
			SDL_SetHintWithPriority(SDL_HINT_RENDER_DRIVER, NULL, SDL_HINT_DEFAULT);
			app->renderer = SDL_CreateRenderer(app->window, -1,
			                                   SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
		}
		/* No GPU at all (a build machine): SDL's own drawing */
		if (!app->renderer) app->renderer = SDL_CreateRenderer(app->window, -1, SDL_RENDERER_SOFTWARE);
		if (!app->renderer) {
			zy__fail("no renderer: %s", SDL_GetError());
			return false;
		}
		/* A GPU's renderer that says it waits for the panel does. SDL's
		 * own drawing says so too where it was asked to (SDL 2.30 on Linux
		 * sets the flag) and shows 30 frames in 3 ms: it has no panel to
		 * wait for, so its word is not taken and zy_present keeps time */
		app->paced = SDL_GetRendererInfo(app->renderer, &info) == 0 &&
		             (info.flags & SDL_RENDERER_PRESENTVSYNC) != 0 &&
		             (info.flags & SDL_RENDERER_SOFTWARE) == 0;
		if (SDL_GetRendererOutputSize(app->renderer, &w, &h) != 0) {
			zy__fail("the renderer does not say its size: %s", SDL_GetError());
			return false;
		}
	}
	if (w <= 0 || h <= 0) {
		zy__fail("a screen of %d x %d pixels", w, h);
		return false;
	}
	if ((w < h) != (f->screen_w < f->screen_h))
		fprintf(stderr, "libzyper: the screen is %d x %d where the handheld's is %d x %d: "
		                "whoever started the app did not turn the picture\n",
		        w, h, f->screen_w, f->screen_h);
	app->screen.w = w;
	app->screen.h = h;
	app->screen.units_h = UNITS_H;
	app->screen.scale = (float)h / (float)UNITS_H;
	/* As many whole units as the width has, so no unit is off the panel */
	app->screen.units_w = (int)((long)w * UNITS_H / h);
	app->screen.safe = SAFE;
	app->screen.aspect_w = f->aspect_w;
	app->screen.aspect_h = f->aspect_h;
	app->screen.mm_w = f->mm_w;
	app->screen.mm_h = f->mm_h;
	return true;
}

zy_app *zy_open(const zy_config *config)
{
	zy_app *app;

	zy__fail_clear();
	if (!config) {
		zy__fail("zy_open: no zy_config");
		return NULL;
	}
	if (config->api > ZY_API) {
		zy__fail("zy_open: this app is made for API level %d and this libzyper has level %d: "
		         "it needs a newer ZyperOS", config->api, ZY_API);
		return NULL;
	}
	if (config->api < 1) {
		zy__fail("zy_open: zy_config's api is %d: set it to ZY_API, the level the app is made for",
		         config->api);
		return NULL;
	}
	if (open_app) {
		zy__fail("zy_open: an app is open already");
		return NULL;
	}
	app = calloc(1, sizeof *app);
	if (!app) {
		zy__fail("zy_open: no memory");
		return NULL;
	}
	app->api = config->api;
	app->flags = config->flags;
	app->input.fd = -1;
	app->rumble.fd = -1;
	app->rumble.pipe = -1;
	app->rumble.effect = -1;
	if (!facts_open(app)) {
		free(app);
		return NULL;
	}
	/* The system's signals are this library's, before SDL can take SIGTERM
	 * and SIGINT for its own quit event */
	if (!zy__life_open()) {
		free(app);
		return NULL;
	}
	SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
	if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
		zy__fail("no screen: %s", SDL_GetError());
		zy__life_close();
		free(app);
		return NULL;
	}
	open_app = app;
	app->t0 = SDL_GetTicks();
	if (!screen_open(app, config->title) || !zy__dirs_open(app) || !zy__keys_open(app)) {
		zy_close(app);
		return NULL;
	}
#if SDL_VERSION_ATLEAST(2, 0, 18)
	/* A run with no window that a script drives has no panel and nobody
	 * watching: its renderer is not to wait for one either (SDL's own
	 * drawing keeps a panel's pace by itself where it was asked to) */
	if (app->headless && app->script.on && app->renderer) SDL_RenderSetVSync(app->renderer, 0);
#endif
	zy__input_open(app);
	zy__card_open(app);
	zy__look_open(app);
	zy__shot_open(app);
	return app;
}

void zy_close(zy_app *app)
{
	if (!app || app != open_app) return;
	/* The motor first: nothing runs on after the app */
	zy__rumble_close(app);
	zy__sound_close(app);
	zy__net_close(app);
	zy__lights_close(app);
	/* The lines drawn, the typefaces' glyphs and the pictures are the
	 * renderer's textures: gone before it is */
	zy__fonts_close(app);
	zy__images_close(app);
	zy__text_close(app);
	zy__look_close(app);
	zy__input_close(app);
	zy__card_close(app);
	zy__dirs_close(app);
	zy__keys_close(app);
	if (app->renderer) SDL_DestroyRenderer(app->renderer);
	if (app->window) SDL_DestroyWindow(app->window);
	SDL_QuitSubSystem(SDL_INIT_VIDEO);
	zy__life_close();
	open_app = NULL;
	free(app);
}

const zy_screen *zy_screen_of(zy_app *app)
{
	return app ? &app->screen : NULL;
}

float zy_mm(zy_app *app, float units)
{
	/* The canvas is as high as the panel: UNITS_H units are its height */
	return app && app->screen.mm_h > 0 ? units * app->screen.mm_h / (float)UNITS_H : 0.0f;
}

void zy_keep_awake(zy_app *app, bool on)
{
	if (!app) return;
	/* Said at the next frame, and from then on at every ZY__AWAKE_MS */
	if (on && !app->awake) app->awake_said = false;
	app->awake = on;
}

void zy__awake_tick(zy_app *app)
{
	/* Where the system listens: a file it names, whose time it reads
	 * (zyrun's ZY_AWAKE, the box's own /tmp). No other place is written. */
	const char *file = getenv("ZY_AWAKE");
	const Uint32 now = SDL_GetTicks();
	int fd;

	if (!app->awake || !file || !*file) return;
	if (app->awake_said && (Uint32)(now - app->awake_ms) < ZY__AWAKE_MS) return;
	app->awake_said = true;
	app->awake_ms = now;
	fd = open(file, O_WRONLY | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0644);
	if (fd < 0) return;
	futimens(fd, NULL);
	close(fd);
}

struct SDL_Window *zy_window(zy_app *app)
{
	return app ? app->window : NULL;
}

struct SDL_Renderer *zy_renderer(zy_app *app)
{
	return app ? app->renderer : NULL;
}

void zy__cost_say(zy_app *app, bool shown)
{
	const char *debug;
	double hz;

	if (!app->cost.glyphs && !app->cost.lines && !app->cost.uploads) return;
	debug = getenv("ZY_DEBUG");
	if (debug && *debug && strcmp(debug, "0") != 0) {
		hz = (double)SDL_GetPerformanceFrequency() / 1000.0;
		/* A frame that drew letters for the first time, or gave the GPU a
		 * texture, is a frame that may have been long: by how much */
		if (shown) fprintf(stderr, "libzyper: frame %ld: ", app->frames);
		else fprintf(stderr, "libzyper: a round with no frame, after frame %ld: ", app->frames);
		fprintf(stderr, "%d glyphs and %d lines drawn for the first time in %.2f ms, %d textures or pieces of one to the GPU in %.2f ms\n",
		        app->cost.glyphs, app->cost.lines, (double)app->cost.drawing / hz, app->cost.uploads,
		        (double)app->cost.uploading / hz);
	}
	memset(&app->cost, 0, sizeof app->cost);
}

void zy__frame_unshown(zy_app *app)
{
	app->drained = false;
	/* A round an `until` waits in is no frame of the script */
	if (!zy__keys_counts(app)) return;
	app->frames++;
	/* Its picture is the one last shown */
	zy__shot_frame(app, true);
	zy__keys_frame(app, true);
}

void zy__pace(zy_app *app)
{
	/* 60 frames a second by the clock, so an app's loop is the same loop
	 * where no panel sets its pace */
	const Uint32 now = SDL_GetTicks(), due = app->frame_ms + 16;

	if ((Sint32)(due - now) > 0 && (Sint32)(due - now) <= 16) SDL_Delay(due - now);
	app->frame_ms = SDL_GetTicks();
}

bool zy_sliding(zy_app *app)
{
	return app && (app->slid || app->slide_drawn);
}

void zy_present(zy_app *app)
{
	bool counts;

	if (!app) return;
	/* A round an `until` waits in is shown and is no frame of the script:
	 * its clock stands until the app has marked what it waits for */
	counts = zy__keys_counts(app);
	if (counts) app->frames++;
	/* This round of the app's loop is the frame it shows */
	app->drained = false;
	/* Whether a line slid in it: zy_sliding's answer until the next one */
	app->slid = app->slide_drawn;
	app->slide_drawn = false;
	/* A frame shown is the app at work: what holds Auto Off */
	zy__awake_tick(app);
	if (!app->renderer) {
		if (counts) zy__keys_frame(app, false);
		SDL_GL_SwapWindow(app->window);
		zy__paused_shown(app);
		return;
	}
	/* The pop-up line is the frame's last layer, and in its picture */
	zy__popup_draw(app);
	if (counts) {
		zy__shot_frame(app, false);
		zy__keys_frame(app, false);
	}
	zy__keys_keep(app);
	zy__cost_say(app, true);
	SDL_RenderPresent(app->renderer);
	/* The frame after a pause is on the screen: the system is told that
	 * the pause is taken, before the pace's wait */
	zy__paused_shown(app);
	/* A renderer that cannot wait for a panel (SDL's own drawing, on a
	 * machine with no GPU) is held to a panel's pace by the clock. Not in
	 * a run with no window that a script drives: its time is the frames
	 * counted, nobody watches it, and the clock on the wall is nobody's.
	 * While its `until` waits for the app's own work, which does take
	 * time, the pace is kept, so the wait is no spin. */
	if (!app->paced && !(app->headless && app->script.on && !app->script.waiting)) zy__pace(app);
}
