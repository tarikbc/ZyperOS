/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-sdk's run of libzyper itself (sdk/), with no window and no
 * handheld: SDL's dummy video driver and its own drawing, set here whatever
 * the environment says, so no run of this opens a window.
 *
 *   sdk-check FACTS_DIR SCRATCH_DIR HELLO_BUTTONS FONTS_DIR
 *
 * It opens an app as two handhelds from their facts files (sdk/facts/), and
 * holds: zy_open's refusal of a level the library does not have; the screen
 * in pixels and in units; each button's printed label and what the handheld
 * has; key presses through SDL as button events in their order, and the
 * state; the pad's own reports by their codes (the same code another button
 * on another handheld, a code that is the system's dropped), a d-pad that is
 * a hat, and a stick's dead middle and full push; PAUSE, RESUME and QUIT
 * from the signals, sent to itself, before a press that was waiting; the
 * folders from the environment and beside the program; a save read back, a
 * name that is no plain name refused, and a save that fails half way
 * leaving the file as it was; what the app is allowed; and the signals
 * given back at zy_close. Then the example, started with SIGTERM already
 * sent: it saves its count and leaves with status 0.
 *
 * And the system's look: the theme, its background and its accent from the
 * environment, the first of each as <zyper/tokens.h> has them; the language
 * and the app's own words with their fallbacks; each type role's size, the
 * same each time it is asked; a box of words that grows a line at a time as
 * words are added and as it narrows; a glyph drawn for every button of
 * every facts file, at rest and pressed, and the legend at the foot; the
 * question's answers by A and by B, the cursor going round, and a QUIT or a
 * PAUSE that comes while it is open kept as the app's next event; a frame
 * every 16 ms at the most where SDL's own drawing sets no pace; and
 * pictures (the env ZY_SHOT), of the open question and of the example on a
 * 4:3, a 16:9 and a 1:1 handheld, each the handheld's own size and no flat
 * color.
 *
 * And what a first real app found missing: a script for the buttons
 * (ZY_KEYS) read, refused line by line, given frame by frame, and drawing
 * the same frames twice; the queue between two reads at its limit; the
 * events that come while a question or the keyboard is open, each where it
 * belongs after it; the notice with one answer; the legend measured before
 * it is drawn; a key on the accent, the lift in both themes, a line, a
 * filled shape and a picture with round corners, each where it belongs and
 * nowhere else; the game title's role; two long lines sliding together;
 * the keyboard's pictures on a 1:1 screen; and a text the app refuses at
 * Done, with its line's picture on a 4:3 and a 1:1 screen.
 *
 * It links the static library, to reach the pad's reader without a pad
 * (sdk/src/internal.h's zy__input_report). */
#include <SDL.h>
#include <zyper/zyper.h>
#include <zyper/tokens.h>

#include "../sdk/src/internal.h"
/* The library's own words, by their numbers */
#include "../sdk/src/words.h"
/* The system's side of an app's wish for the motor: its record and its
 * reader's rules, portkeys's own */
#include "cardask.h"
#include "leftover.h"
#include "carddo.h"
#include "cardown.h"
#include "pkrumble.h"
/* The launcher's own lines of a text, for where one may break */
#include "linebreak.h"
/* The launcher's own rule for a size's number and unit */
#include "sizetext.h"
#include "zyrun.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <netinet/in.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <limits.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int fails;

#define OK(cond, ...) do { \
	if (cond) { printf("  ok   "); } else { printf("  FAIL "); fails++; } \
	printf(__VA_ARGS__); printf("\n"); \
} while (0)

/* The kernel's numbers (linux/input-event-codes.h) */
enum { EVK = 1, EVA = 3 };
enum { BTN_SOUTH_ = 304, BTN_EAST_ = 305, BTN_MODE_ = 316, BTN_THUMBL_ = 317, ABS_X_ = 0, ABS_Y_ = 1,
       ABS_HAT0X_ = 16, ABS_HAT0Y_ = 17 };

static void key(SDL_Scancode sc, bool down)
{
	SDL_Event e;

	memset(&e, 0, sizeof e);
	e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
	e.key.state = down ? SDL_PRESSED : SDL_RELEASED;
	e.key.keysym.scancode = sc;
	SDL_PushEvent(&e);
}

static bool next_is(zy_app *app, zy_event_type type, zy_button_id b)
{
	zy_event ev;

	return zy_poll(app, &ev) && ev.type == type && (type > ZY_EV_UP || ev.button == b);
}

static bool none(zy_app *app)
{
	zy_event ev;

	return !zy_poll(app, &ev) && ev.type == ZY_EV_NONE;
}

static void path_in(char *out, size_t n, const char *dir, const char *name)
{
	snprintf(out, n, "%s/%s", dir, name);
}

static bool file_is(const char *path, const char *text)
{
	char got[256];
	FILE *f = fopen(path, "rb");
	size_t n;

	if (!f) return false;
	n = fread(got, 1, sizeof got - 1, f);
	fclose(f);
	got[n] = '\0';
	return strcmp(got, text) == 0;
}

static void write_file(const char *path, const char *text)
{
	FILE *f = fopen(path, "wb");

	if (!f) { perror(path); exit(1); }
	fputs(text, f);
	fclose(f);
}

static void levels(void)
{
	zy_config cfg = { .api = ZY_API + 1 };

	printf("the level\n");
	OK(zy_level() == ZY_API, "the library says its level, %d", zy_level());
	OK(zy_open(&cfg) == NULL && strstr(zy_error(), "level") && strstr(zy_error(), "newer ZyperOS"),
	   "an app made for level %d is refused in words: %s", ZY_API + 1, zy_error());
	cfg.api = 0;
	OK(zy_open(&cfg) == NULL && *zy_error(), "and one that names no level: %s", zy_error());
	OK(zy_open(NULL) == NULL, "and no zy_config at all");
}

/* A 4:3 handheld with no stick, whose SELECT and START are printed SE and ST */
static void plain_handheld(const char *facts_dir, const char *scratch)
{
	zy_config cfg = { .api = 1, .title = "check" };
	char facts[600], app_dir[600], data_dir[600], path[700], big[4096];
	const zy_screen *s;
	struct sigaction sa;
	struct rlimit lim, was;
	zy_app *app;
	size_t n = 99;
	float x = 9, y = 9;

	printf("a handheld with no stick, from its facts\n");
	path_in(facts, sizeof facts, facts_dir, "pixel2.txt");
	path_in(app_dir, sizeof app_dir, scratch, "app");
	path_in(data_dir, sizeof data_dir, scratch, "data");
	mkdir(app_dir, 0755);
	mkdir(data_dir, 0755);
	path_in(path, sizeof path, app_dir, "zyper.manifest");
	write_file(path, "zyper-pack 1\nid check\nfolder No Such Folder Of The Check\n");
	setenv("ZY_FACTS", facts, 1);
	setenv("ZY_APP_DIR", app_dir, 1);
	setenv("ZY_DATA_DIR", data_dir, 1);
	unsetenv("ZY_CACHE_DIR");
	setenv("ZY_ALLOWED", "rumble internet", 1);

	app = zy_open(&cfg);
	OK(app != NULL, "zy_open: %s", app ? "open" : zy_error());
	if (!app) return;
	OK(zy_open(&cfg) == NULL, "a second app at once is refused");

	s = zy_screen_of(app);
	OK(s->w == 640 && s->h == 480, "the screen is 640 x 480 pixels, landscape (%d x %d)", s->w, s->h);
	OK(s->units_w == 1024 && s->units_h == 768 && s->scale == 0.625f,
	   "its canvas 1024 x 768 units at 0.625 pixels a unit (%d x %d at %g)", s->units_w, s->units_h, s->scale);
	OK(s->safe == 24 && s->aspect_w == 4 && s->aspect_h == 3, "24 units of safe room, 4:3");
	OK(zy_window(app) && zy_renderer(app), "a window and a renderer");

	OK(strcmp(zy_button_label(app, ZY_SELECT), "SE") == 0 && strcmp(zy_button_label(app, ZY_START), "ST") == 0 &&
	   strcmp(zy_button_label(app, ZY_A), "A") == 0, "SELECT and START as printed: SE and ST");
	OK(*zy_button_label(app, ZY_L3) == '\0' && !zy_has(app, ZY_HAS_L3) && !zy_has(app, ZY_HAS_LSTICK) &&
	   !zy_has(app, ZY_HAS_LSTICK | ZY_HAS_L2), "no L3 and no stick, and not both of a stick and L2");
	OK(zy_has(app, ZY_HAS_L2 | ZY_HAS_R2) && zy_has(app, ZY_HAS_RUMBLE) && zy_has(app, ZY_HAS_LIGHTS),
	   "L2 and R2, a motor, LEDs");
	OK(!zy_has(app, 1u << 30) && !zy_has(app, 0), "a bit of a later level is not had");
	OK(!zy_stick(app, ZY_STICK_LEFT, &x, &y) && x == 0 && y == 0, "zy_stick says no stick, and 0 and 0");

	printf("the keyboard as the buttons\n");
	OK(none(app), "nothing waiting at the start");
	key(SDL_SCANCODE_X, true);
	key(SDL_SCANCODE_LEFT, true);
	key(SDL_SCANCODE_X, false);
	key(SDL_SCANCODE_RETURN, true);
	OK(next_is(app, ZY_EV_DOWN, ZY_A), "X is A, down");
	OK(zy_button(app, ZY_LEFT) && !zy_button(app, ZY_A) && zy_button(app, ZY_START),
	   "the state is as of the last zy_poll: LEFT and START held, A let go");
	OK(next_is(app, ZY_EV_DOWN, ZY_LEFT) && next_is(app, ZY_EV_UP, ZY_A) && next_is(app, ZY_EV_DOWN, ZY_START),
	   "then LEFT down, A up, START down, in their order");
	OK(none(app), "and no more");
	key(SDL_SCANCODE_F7, true);
	key(SDL_SCANCODE_ESCAPE, true);
	key(SDL_SCANCODE_EQUALS, true);
	key(SDL_SCANCODE_F, true);   /* L3 has no key, and this handheld has no L3 */
	OK(none(app), "a key that is no button, MENU's and the volume's: nothing");
	key(SDL_SCANCODE_LEFT, false);
	key(SDL_SCANCODE_RETURN, false);
	key(SDL_SCANCODE_Z, true);
	key(SDL_SCANCODE_Z, false);
	OK(next_is(app, ZY_EV_UP, ZY_LEFT) && next_is(app, ZY_EV_UP, ZY_START) && next_is(app, ZY_EV_DOWN, ZY_B) &&
	   next_is(app, ZY_EV_UP, ZY_B) && none(app), "LEFT and START up, Z is B");

	printf("the pad's reports, by this handheld's codes\n");
	zy__input_report(app, EVK, BTN_SOUTH_, 1);
	zy__input_report(app, EVK, BTN_SOUTH_, 2);
	zy__input_report(app, EVK, BTN_MODE_, 1);
	zy__input_report(app, EVK, BTN_THUMBL_, 1);
	zy__input_report(app, EVK, BTN_SOUTH_, 0);
	OK(next_is(app, ZY_EV_DOWN, ZY_A) && next_is(app, ZY_EV_UP, ZY_A) && none(app),
	   "code 304 is A here; its repeat, MENU's code and a code it gives no button are dropped");

	printf("the app's life, from signals\n");
	key(SDL_SCANCODE_X, true);
	raise(SIGUSR1);
	OK(next_is(app, ZY_EV_PAUSE, ZY_A), "SIGUSR1 is ZY_EV_PAUSE, before the press that was waiting");
	OK(next_is(app, ZY_EV_DOWN, ZY_A), "then the press");
	raise(SIGCONT);
	OK(next_is(app, ZY_EV_RESUME, ZY_A) && !zy_button(app, ZY_A) && none(app),
	   "SIGCONT is ZY_EV_RESUME, and nothing is held after it");
	key(SDL_SCANCODE_X, false);
	OK(none(app), "the key let go after it is no news");
	raise(SIGTERM);
	raise(SIGUSR1);
	OK(next_is(app, ZY_EV_QUIT, ZY_A) && next_is(app, ZY_EV_PAUSE, ZY_A) && none(app),
	   "SIGTERM is ZY_EV_QUIT, and two signals come in their order");

	printf("\"the pause is taken\", said to the system by the library\n");
	{
		/* The app's pipe to the system as a handheld has it (ZY_PAUSED),
		 * read here as portkeys reads it */
		char dir[] = "/tmp/zy-paused-XXXXXX", pipe[64] = "";
		unsigned char got[16];
		ssize_t n;
		int rd = -1;

		if (mkdtemp(dir)) {
			snprintf(pipe, sizeof pipe, "%s/ask", dir);
			if (mkfifo(pipe, 0600) == 0) rd = open(pipe, O_RDONLY | O_NONBLOCK);
		}
		raise(SIGCONT);
		OK(rd >= 0 && next_is(app, ZY_EV_RESUME, ZY_A) && none(app), "a pipe made here for it, and the app running again");
		setenv("ZY_PAUSED", pipe, 1);
		raise(SIGUSR1);
		/* Nothing in the pipe reads 0 while no end is open for writing (the
		 * library opens its end at its first word) and -1 once one is */
		OK(next_is(app, ZY_EV_PAUSE, ZY_A) && read(rd, got, sizeof got) <= 0,
		   "the pause goes to the app, and nothing is said to the system while the app acts on it");
		OK(none(app) && read(rd, got, sizeof got) <= 0,
		   "nor when it has read its events once: its frame is not shown yet");
		zy_present(app);
		n = read(rd, got, sizeof got);
		OK(n == 4 && got[0] == ZY__PAUSED_MARK && !got[1] && !got[2] && !got[3],
		   "its next frame shown: one record, the mark and three zero bytes, and nothing of the app's own code wrote it");
		zy_present(app);
		OK(none(app) && none(app) && read(rd, got, sizeof got) < 0,
		   "said once for a pause: more frames and more turns of the loop say nothing more");
		raise(SIGCONT);
		OK(next_is(app, ZY_EV_RESUME, ZY_A), "the app runs again");
		raise(SIGUSR1);
		OK(next_is(app, ZY_EV_PAUSE, ZY_A) && none(app) && read(rd, got, sizeof got) < 0 && none(app) &&
		   (n = read(rd, got, sizeof got)) == 4 && got[0] == ZY__PAUSED_MARK,
		   "an app that shows no frame after a pause: said the second time it comes round its loop with no event, not the first");
		raise(SIGCONT);
		OK(next_is(app, ZY_EV_RESUME, ZY_A), "running again");
		raise(SIGUSR1);
		raise(SIGCONT);
		OK(next_is(app, ZY_EV_PAUSE, ZY_A) && next_is(app, ZY_EV_RESUME, ZY_A), "a pause and its resume, both read before a frame");
		zy_present(app);
		OK(none(app) && none(app) && read(rd, got, sizeof got) < 0,
		   "the resume ends the wait: nothing is said late, for a pause that is over");
		OK(app->rumble.pipe >= 0, "the library keeps its end of the pipe open for the run: it is not opened and closed for each word");
		/* A frame shown from inside the app's own handling of the pause
		 * ("Saving...", then the save) is not the sign that it is done */
		raise(SIGUSR1);
		OK(next_is(app, ZY_EV_PAUSE, ZY_A), "a pause, and the app shows a frame before it has read its events to the end");
		zy_present(app);
		OK(read(rd, got, sizeof got) <= 0, "that frame says nothing: the app may still be saving");
		OK(none(app) && read(rd, got, sizeof got) <= 0, "its events read to the end: not yet");
		zy_present(app);
		OK((n = read(rd, got, sizeof got)) == 4 && got[0] == ZY__PAUSED_MARK, "and the frame after that: said");
		raise(SIGCONT);
		OK(next_is(app, ZY_EV_RESUME, ZY_A) && none(app), "running again");
		/* A pause taken by one of the library's own screens is cut short by
		 * it and handed on: the app's own loop has not seen it and has
		 * saved nothing, so nothing is said before the app has */
		{
			const zy_question ask = { .heading = "Reset Count", .words = "Set the count back to 0?", .safe = "Cancel", .other = "Reset" };
			const char *const rows[] = { "Reset Count" };
			const zy_details_menu menu = { .heading = "Count", .rows = rows, .n = 1 };
			char text[16] = "";
			zy_typing typing = { .heading = "Your Name", .text = text, .room = sizeof text };
			int screen;

			for (screen = 0; screen < 3; screen++) {
				static const char *const NAME[] = { "a question", "Details", "the keyboard" };
				bool cut;

				raise(SIGUSR1);
				cut = screen == 0 ? zy_ask(app, &ask) == ZY_ANSWER_CUT :
				      screen == 1 ? zy_details(app, &menu) == ZY_DETAILS_CUT : !zy_type(app, &typing);
				zy_present(app);
				OK(cut && read(rd, got, sizeof got) <= 0,
				   "a pause with %s open: the screen is cut short, the app shows its frame, and NOTHING is said, as the app has not had the pause", NAME[screen]);
				OK(next_is(app, ZY_EV_PAUSE, ZY_A) && read(rd, got, sizeof got) <= 0 && none(app),
				   "the app's own loop takes the pause and reads its events to the end");
				zy_present(app);
				OK((n = read(rd, got, sizeof got)) == 4 && got[0] == ZY__PAUSED_MARK && read(rd, got, sizeof got) <= 0,
				   "and its next frame: said, once");
				raise(SIGCONT);
				OK(next_is(app, ZY_EV_RESUME, ZY_A) && none(app), "running again");
			}
		}
		/* The app was stopped at the 100 ms before it came this far, and
		 * runs again: the resume waits, and nothing is said for a pause
		 * that is over, which a second pause could take for its own */
		raise(SIGUSR1);
		OK(next_is(app, ZY_EV_PAUSE, ZY_A) && none(app), "a pause taken, and the app stopped by the system before its frame");
		raise(SIGCONT);
		raise(SIGUSR1);
		zy_present(app);
		OK(read(rd, got, sizeof got) <= 0, "running again with the resume and a second pause waiting: its frame says nothing late");
		OK(next_is(app, ZY_EV_RESUME, ZY_A) && next_is(app, ZY_EV_PAUSE, ZY_A) && read(rd, got, sizeof got) <= 0 && none(app),
		   "the app reads the resume and the second pause");
		zy_present(app);
		OK((n = read(rd, got, sizeof got)) == 4 && got[0] == ZY__PAUSED_MARK && read(rd, got, sizeof got) <= 0,
		   "and the word is said for that second pause, once");
		raise(SIGCONT);
		OK(next_is(app, ZY_EV_RESUME, ZY_A) && none(app), "running again");
		close(rd);
		raise(SIGUSR1);
		/* The app reads its events to the end before its frame, as in the
		 * rows above: only then is the word written, and meets the closed end */
		OK(next_is(app, ZY_EV_PAUSE, ZY_A) && none(app), "a pause with the system's end of the pipe gone, taken by the app");
		zy_present(app);
		OK(none(app) && app->rumble.pipe < 0, "the word finds nobody: no signal ends the app, it goes on, and the pipe is asked anew later");
		raise(SIGCONT);
		OK(next_is(app, ZY_EV_RESUME, ZY_A), "running again");
		unsetenv("ZY_PAUSED");
		raise(SIGUSR1);
		OK(next_is(app, ZY_EV_PAUSE, ZY_A), "a pause with no ZY_PAUSED (a computer, an older system)");
		zy_present(app);
		OK(none(app) && none(app) && app->rumble.pipe < 0, "nothing is opened and nothing said: the system stops the app after its 100 ms, as before");
		raise(SIGCONT);
		OK(next_is(app, ZY_EV_RESUME, ZY_A) && none(app), "and it runs again");
		if (pipe[0]) unlink(pipe);
		rmdir(dir);
	}

	printf("folders and saves\n");
	OK(zy_dir(app, ZY_DIR_APP) && strcmp(zy_dir(app, ZY_DIR_APP), app_dir) == 0, "ZY_DIR_APP is ZY_APP_DIR");
	OK(zy_dir(app, ZY_DIR_DATA) && strcmp(zy_dir(app, ZY_DIR_DATA), data_dir) == 0, "ZY_DIR_DATA is ZY_DATA_DIR");
	OK(zy_dir(app, ZY_DIR_CACHE) == NULL, "no ZY_CACHE_DIR: no cache");
	OK(zy_dir(app, ZY_DIR_CARD) == NULL, "a card folder that is not under /media: none");
	OK(zy_save(app, "state", "old bytes", 9), "zy_save");
	path_in(path, sizeof path, data_dir, "state");
	OK(file_is(path, "old bytes"), "the file is in the app's own folder");
	OK(zy_load(app, "state", big, sizeof big, &n) && n == 9 && memcmp(big, "old bytes", 9) == 0, "zy_load reads it back");
	n = 99;
	OK(!zy_load(app, "state", big, 4, &n) && n == 9, "a buffer too small: false, and the size");
	n = 99;
	OK(!zy_load(app, "none", big, sizeof big, &n) && n == 0, "no such file: false, and 0");
	OK(!zy_save(app, "../state", "x", 1) && !zy_save(app, "a/b", "x", 1) && !zy_save(app, "", "x", 1) &&
	   !zy_save(app, ".hidden", "x", 1) && !zy_save(app, "state.part", "x", 1) && !zy_save(app, "a b", "x", 1) &&
	   !zy_load(app, "../state", big, sizeof big, NULL), "a name that is no plain file name is refused");

	/* A save that fails half way: the file's size is held to 16 bytes, so
	 * the write of 4096 stops there. The file is the old bytes still, and
	 * the part beside it is gone. */
	memset(big, 'n', sizeof big);
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = 0;
	sa.sa_handler = SIG_IGN;
	sigaction(SIGXFSZ, &sa, NULL);
	getrlimit(RLIMIT_FSIZE, &was);
	lim = was;
	lim.rlim_cur = 16;
	setrlimit(RLIMIT_FSIZE, &lim);
	OK(!zy_save(app, "state", big, sizeof big) && strstr(zy_error(), "state"), "a save with no room fails: %s", zy_error());
	setrlimit(RLIMIT_FSIZE, &was);
	OK(file_is(path, "old bytes"), "and the file is what it was");
	path_in(path, sizeof path, data_dir, "state.part");
	OK(access(path, F_OK) != 0, "with no part of the new one left beside it");
	OK(zy_save(app, "state", big, sizeof big) && zy_load(app, "state", big, sizeof big, &n) && n == sizeof big,
	   "the same save with room is whole");
	OK(zy_save(app, "state", "", 0) && zy_load(app, "state", big, sizeof big, &n) && n == 0, "an empty save is an empty file");
	{
		/* A cut in a save's rename can leave the part's name and the file's
		 * name on the same bytes of a FAT card. A part with the file's own
		 * size and time is taken for that twin and left as it is: emptied
		 * or removed, it would free the bytes under the file */
		const struct timeval same[2] = { { 1700000000, 0 }, { 1700000000, 0 } };
		char file[900], twin[900], kept[900], kept2[900], got[8] = "";
		struct stat st;
		FILE *f;

		snprintf(file, sizeof file, "%s/state", data_dir);
		snprintf(twin, sizeof twin, "%s/state.part", data_dir);
		snprintf(kept, sizeof kept, "%s/.state.zyperos-kept", data_dir);
		snprintf(kept2, sizeof kept2, "%s/.state.zyperos-kept2", data_dir);
		zy_save(app, "state", "one", 3);
		if ((f = fopen(twin, "w"))) { fputs("two", f); fclose(f); }
		utimes(file, same);
		utimes(twin, same);
		OK(zy_save(app, "state", "new!", 4) && zy_load(app, "state", big, sizeof big, &n) && n == 4 && memcmp(big, "new!", 4) == 0 &&
		   (f = fopen(kept, "r")) && fread(got, 1, 3, f) == 3 && fclose(f) == 0 && memcmp(got, "two", 3) == 0 && access(twin, F_OK) != 0,
		   "a part with the file's own size and time may be its twin: it is renamed to the file's kept name (.state.zyperos-kept) with its bytes, never written over, and the new bytes are in the file");
		if ((f = fopen(twin, "w"))) { fputs("thr!", f); fclose(f); }
		utimes(file, same);
		utimes(twin, same);
		got[0] = '\0';
		OK(zy_save(app, "state", "more", 4) && (f = fopen(kept2, "r")) && fread(got, 1, 4, f) == 4 && fclose(f) == 0 && memcmp(got, "thr!", 4) == 0 &&
		   (f = fopen(kept, "r")) && fread(got, 1, 3, f) == 3 && fclose(f) == 0 && memcmp(got, "two", 3) == 0,
		   "a second one takes the next hidden name: the first kept part is not touched");
		if ((f = fopen(twin, "w"))) { fputs("longer than the file", f); fclose(f); }
		OK(zy_save(app, "state", "new2", 4) && access(twin, F_OK) != 0 && stat(kept2, &st) == 0 && st.st_size == 4 &&
		   zy_load(app, "state", big, sizeof big, &n) && n == 4 && memcmp(big, "new2", 4) == 0,
		   "a part of another size is no twin: the save writes over it as before, and nothing more is kept");
		/* The library's kept names are the system's own (src/leftover.h):
		 * the system's two functions say so of the files the library made */
		{
			char want[NAME_MAX + 1], owner[NAME_MAX + 1];

			OK(leftover_kept_name(want, sizeof want, "state", 1) && !strcmp(want, strrchr(kept, '/') + 1) &&
			   leftover_kept_name(want, sizeof want, "state", 2) && !strcmp(want, strrchr(kept2, '/') + 1),
			   "the two names the library kept parts under are the system's first and second kept names of that file");
			OK(leftover_kept_of(strrchr(kept, '/') + 1, owner, sizeof owner) && !strcmp(owner, "state") &&
			   leftover_kept_of(strrchr(kept2, '/') + 1, owner, sizeof owner) && !strcmp(owner, "state"),
			   "and the system's test for a kept name knows both, with the file they belong to");
		}
		/* An emptied file: what a card check leaves of two names on one data */
		unlink(kept);
		unlink(kept2);
		zy_save(app, "state", "", 0);
		OK(zy_load(app, "state", big, sizeof big, &n) && n == 0 && zy_error()[0] == '\0', "a file of 0 bytes with nothing kept is 0 bytes, and nothing is said: an app may save nothing");
		if ((f = fopen(twin, "w"))) { fputs("data", f); fclose(f); }
		OK(zy_load(app, "state", big, sizeof big, &n) && n == 4 && memcmp(big, "data", 4) == 0 && strstr(zy_error(), "state.part"),
		   "a file of 0 bytes with its part beside it, before any save: the part's bytes are given, true, and zy_error says where they came from");
		got[0] = '\0';
		OK(zy_save(app, "state", "", 0) && (f = fopen(kept, "r")) && fread(got, 1, 4, f) == 4 && fclose(f) == 0 && memcmp(got, "data", 4) == 0 && access(twin, F_OK) != 0,
		   "the next save keeps that part aside under the file's kept name: a card check may have left the bytes under it");
		OK(zy_load(app, "state", big, sizeof big, &n) && n == 4 && memcmp(big, "data", 4) == 0 && strstr(zy_error(), ".state.zyperos-kept"),
		   "an emptied file with kept bytes: zy_load gives the kept bytes, true, and zy_error says so");
		OK(!zy_load(app, "state", big, 2, &n) && n == 4, "kept bytes larger than the room: false, and their size");
		got[0] = '\0';
		OK(zy_save(app, "state", "good", 4) && zy_load(app, "state", big, sizeof big, &n) && n == 4 && memcmp(big, "good", 4) == 0 && zy_error()[0] == '\0' &&
		   (f = fopen(kept, "r")) && fread(got, 1, 4, f) == 4 && fclose(f) == 0 && memcmp(got, "data", 4) == 0,
		   "the next save writes a good file, which is read with nothing said, and the kept one is as it was");
		{
			char nth[900];
			int i, made = 0;

			for (i = 2; i <= 9; i++) {
				snprintf(nth, sizeof nth, "%s/.state.zyperos-kept%d", data_dir, i);
				if ((f = fopen(nth, "w"))) { fputs("k", f); fclose(f); made++; }
			}
			if ((f = fopen(twin, "w"))) { fputs("full", f); fclose(f); }
			utimes(file, same);
			utimes(twin, same);
			{
				char want[NAME_MAX + 1];

				OK(leftover_kept_name(want, sizeof want, "state", 9) && !strcmp(want, strrchr(nth, '/') + 1),
				   "the library's ninth kept name is the system's ninth");
			}
			{
				char tenth[900], want[NAME_MAX + 1], owner[NAME_MAX + 1];

				snprintf(tenth, sizeof tenth, "%s/.state.zyperos-kept10", data_dir);
				got[0] = '\0';
				OK(made == 8 && zy_save(app, "state", "more", 4) && (f = fopen(tenth, "r")) && fread(got, 1, 4, f) == 4 &&
				   fclose(f) == 0 && memcmp(got, "full", 4) == 0 && access(twin, F_OK) != 0 &&
				   leftover_kept_name(want, sizeof want, "state", 10) && !strcmp(want, strrchr(tenth, '/') + 1) &&
				   leftover_kept_of(want, owner, sizeof owner) && !strcmp(owner, "state"),
				   "nine kept names taken: the part goes under the tenth, which is the system's tenth name and one its test knows");
				unlink(tenth);
			}
			unlink(twin);
			for (i = 2; i <= 9; i++) {
				snprintf(nth, sizeof nth, "%s/.state.zyperos-kept%d", data_dir, i);
				unlink(nth);
			}
			unlink(kept);
		}
		zy_save(app, "state", "", 0);
	}
	{
		char path[900];

		OK(!zy_load(app, "none", big, sizeof big, &n) && n == 0 && zy_error()[0] == '\0', "no such file: false, 0, and zy_error is empty");
		snprintf(path, sizeof path, "%s/closed", data_dir);
		zy_save(app, "closed", "x", 1);
		chmod(path, 0);
		if (geteuid() != 0)
			OK(!zy_load(app, "closed", big, sizeof big, &n) && n == 0 && zy_error()[0] != '\0',
			   "a file that is there and does not open: false, 0, and zy_error says so");
		chmod(path, 0644);
		unlink(path);
		mkdir(path, 0755);
		OK(!zy_load(app, "closed", big, sizeof big, &n) && n == 0 && zy_error()[0] != '\0', "a folder under a file's name: the same");
		rmdir(path);
	}

	OK(zy_allowed(app, "rumble") && zy_allowed(app, "internet") && !zy_allowed(app, "lights") &&
	   !zy_allowed(app, "rum") && !zy_allowed(app, "rumble internet") && !zy_allowed(app, ""),
	   "ZY_ALLOWED: rumble and internet, not lights, and whole words alone");

	zy_close(app);
	sigaction(SIGUSR1, NULL, &sa);
	OK(sa.sa_handler == SIG_DFL, "zy_close gives the signals back");
}

/* One with two sticks, whose A cap sends the other handheld's B code */
static void sticks_handheld(const char *facts_dir, const char *scratch)
{
	zy_config cfg = { .api = 1 };
	char facts[600], hat[600];
	zy_app *app;
	float x, y;
	FILE *f;

	printf("a handheld with two sticks\n");
	path_in(facts, sizeof facts, facts_dir, "r36s.txt");
	setenv("ZY_FACTS", facts, 1);
	app = zy_open(&cfg);
	OK(app != NULL, "zy_open: %s", app ? "open" : zy_error());
	if (!app) return;
	OK(zy_has(app, ZY_HAS_LSTICK | ZY_HAS_RSTICK | ZY_HAS_L3 | ZY_HAS_R3) && !zy_has(app, ZY_HAS_RUMBLE),
	   "both sticks and their clicks, no motor");
	OK(strcmp(zy_button_label(app, ZY_SELECT), "SELECT") == 0 && strcmp(zy_button_label(app, ZY_L3), "L3") == 0,
	   "SELECT printed SELECT here, and L3");
	zy__input_report(app, EVK, BTN_EAST_, 1);
	zy__input_report(app, EVK, BTN_SOUTH_, 1);
	zy__input_report(app, EVK, BTN_THUMBL_, 1);
	OK(next_is(app, ZY_EV_DOWN, ZY_A) && next_is(app, ZY_EV_DOWN, ZY_B) && next_is(app, ZY_EV_DOWN, ZY_L3) && none(app),
	   "code 305 is A here and 304 is B, the other handheld's the other way round; 317 is L3");

	OK(zy_stick(app, ZY_STICK_LEFT, &x, &y) && x == 0 && y == 0, "a stick at rest before the pad says its range: 0 and 0");
	zy__input_range(app, ZY_STICK_LEFT, -1800, 1800, 32);
	zy__input_report(app, EVA, ABS_X_, 300);
	zy__input_report(app, EVA, ABS_Y_, -200);
	OK(zy_stick(app, ZY_STICK_LEFT, &x, &y) && x == 0 && y == 0, "a push inside its dead middle (384) is 0 and 0");
	zy__input_report(app, EVA, ABS_X_, 1800);
	zy__input_report(app, EVA, ABS_Y_, 0);
	OK(zy_stick(app, ZY_STICK_LEFT, &x, &y) && x == 1.0f && y == 0, "a full push right is 1 and 0 (%g, %g)", x, y);
	zy__input_report(app, EVA, ABS_X_, 0);
	zy__input_report(app, EVA, ABS_Y_, -1092);
	OK(zy_stick(app, ZY_STICK_LEFT, &x, &y) && x == 0 && y == -0.5f, "half the way up past the dead middle is -0.5 (%g)", y);
	zy__input_report(app, EVA, ABS_X_, 1800);
	zy__input_report(app, EVA, ABS_Y_, 1800);
	OK(zy_stick(app, ZY_STICK_LEFT, &x, &y) && x == 1.0f && y == 1.0f, "a corner is 1 and 1, never more");
	OK(zy_stick(app, ZY_STICK_RIGHT, &x, &y) && x == 0 && y == 0, "the other stick did not move");
	zy_close(app);

	/* No handheld in the tree has a hat for a d-pad today; the facts can say
	 * one, and the reader takes it */
	printf("a d-pad that is a hat\n");
	path_in(hat, sizeof hat, scratch, "hat.txt");
	f = fopen(hat, "w");
	if (!f) { perror(hat); exit(1); }
	fprintf(f, "zyper-facts 1\nscreen 320 240\naspect 4 3\nbutton a key 304 A\n"
	           "button left axis 16 -1 LEFT\nbutton right axis 16 1 RIGHT\n"
	           "button up axis 17 -1 UP\nbutton down axis 17 1 DOWN\na-key-of-a-later-level 1 2 3\n");
	fclose(f);
	setenv("ZY_FACTS", hat, 1);
	app = zy_open(&cfg);
	OK(app != NULL, "zy_open, a key it does not know read past: %s", app ? "open" : zy_error());
	if (!app) return;
	OK(zy_screen_of(app)->w == 320 && zy_screen_of(app)->units_w == 1024, "320 x 240 pixels is 1024 x 768 units too");
	OK(*zy_button_label(app, ZY_B) == '\0' && !zy_has(app, ZY_HAS_L2), "a button with no line is not had");
	zy__input_report(app, EVA, ABS_HAT0X_, -1);
	zy__input_report(app, EVA, ABS_HAT0Y_, 1);
	zy__input_report(app, EVA, ABS_HAT0X_, 1);
	zy__input_report(app, EVA, ABS_HAT0X_, 0);
	OK(next_is(app, ZY_EV_DOWN, ZY_LEFT) && next_is(app, ZY_EV_DOWN, ZY_DOWN) && next_is(app, ZY_EV_UP, ZY_LEFT) &&
	   next_is(app, ZY_EV_DOWN, ZY_RIGHT) && next_is(app, ZY_EV_UP, ZY_RIGHT) && none(app) && zy_button(app, ZY_DOWN),
	   "the hat's two axes are four buttons");
	zy_close(app);

	setenv("ZY_FACTS", "/no/such/facts.txt", 1);
	OK(zy_open(&cfg) == NULL && strstr(zy_error(), "/no/such/facts.txt"), "facts that are not there: %s", zy_error());
}

/* On a computer: no facts, and the folders beside the program */
static void computer(const char *scratch)
{
	zy_config cfg = { .api = 1 };
	char *base = SDL_GetBasePath(), want[700], manifest[700];
	zy_app *app;
	size_t n;

	printf("a computer, with nothing said\n");
	unsetenv("ZY_FACTS");
	unsetenv("ZY_APP_DIR");
	unsetenv("ZY_DATA_DIR");
	unsetenv("ZY_ALLOWED");
	(void)scratch;
	if (!base) { OK(false, "SDL does not say where the program is"); return; }
	n = strlen(base);
	while (n > 1 && base[n - 1] == '/') base[--n] = '\0';
	path_in(manifest, sizeof manifest, base, "zyper.manifest");
	write_file(manifest, "zyper-pack 1\nid check\nfolder Check Books\n");
	app = zy_open(&cfg);
	OK(app != NULL, "zy_open: %s", app ? "open" : zy_error());
	if (!app) return;
	OK(zy_screen_of(app)->units_w == 1024 && zy_screen_of(app)->aspect_w == 4 &&
	   strcmp(zy_button_label(app, ZY_START), "START") == 0 && zy_has(app, ZY_HAS_L3) && !zy_has(app, ZY_HAS_LSTICK),
	   "a 4:3 canvas, every button by its plain name, no stick");
	OK(strcmp(zy_dir(app, ZY_DIR_APP), base) == 0, "the pack is the program's folder");
	path_in(want, sizeof want, base, ".zyper/data");
	OK(strcmp(zy_dir(app, ZY_DIR_DATA), want) == 0 && access(want, W_OK) == 0,
	   "its own folder is .zyper/data beside it, made");
	path_in(want, sizeof want, base, ".zyper/cache");
	OK(zy_dir(app, ZY_DIR_CACHE) && strcmp(zy_dir(app, ZY_DIR_CACHE), want) == 0 && access(want, W_OK) == 0,
	   "its cache is .zyper/cache, made");
	{
		/* A pack's own read-only files are often in data/ beside the
		 * program: a save of a file's name there never meets it */
		char pack_data[700], pack_file[800];
		size_t got = 0;

		path_in(pack_data, sizeof pack_data, base, "data");
		path_in(pack_file, sizeof pack_file, base, "data/level.txt");
		mkdir(pack_data, 0755);
		write_file(pack_file, "the pack's");
		OK(zy_save(app, "level.txt", "a save", 6) && file_is(pack_file, "the pack's") &&
		   zy_load(app, "level.txt", want, sizeof want, &got) && got == 6,
		   "a save named as a file of the pack's own data/ is another file: the pack's is as it was");
		unlink(pack_file);
		rmdir(pack_data);
		path_in(pack_file, sizeof pack_file, base, ".zyper/data/level.txt");
		unlink(pack_file);
	}
	OK(zy_dir(app, ZY_DIR_CARD2) == NULL && zy_picked(app, 0) == NULL && !zy_pick_folder(app) &&
	   strstr(zy_error(), "picker"), "no second card, no picked folder, and no picker to ask for: %s", zy_error());
	path_in(want, sizeof want, base, "media/Check Books");
	OK(zy_dir(app, ZY_DIR_CARD) && strcmp(zy_dir(app, ZY_DIR_CARD), want) == 0 && access(want, W_OK) == 0,
	   "its manifest's folder is media/Check Books, made");
	OK(!zy_allowed(app, "rumble"), "nothing is allowed that ZY_ALLOWED does not say");
	zy_close(app);
	write_file(manifest, "zyper-pack 1\nid check\nasks card To show your files\nfolder Check Books\n");
	app = zy_open(&cfg);
	path_in(want, sizeof want, base, ".zyper/card");
	OK(app && zy_dir(app, ZY_DIR_CARD) && strcmp(zy_dir(app, ZY_DIR_CARD), want) == 0 && access(want, R_OK | X_OK) == 0 &&
	   (geteuid() == 0 || access(want, W_OK) != 0),
	   "a manifest that asks for the whole card: its stand-in, .zyper/card, made, and read only at its top as a card is");
	zy_close(app);
	unlink(manifest);
	SDL_free(base);
}

/* The example as a program of its own: SIGTERM sent before it can have set
 * anything up, held back until zy_open takes the signals, so QUIT is its
 * first event with no wait in this check. It saves its count and leaves. */
static void example(const char *hello, const char *scratch)
{
	char data_dir[600], app_dir[600], save[700];
	sigset_t hold;
	int status = -1;
	pid_t pid;

	printf("the example\n");
	path_in(data_dir, sizeof data_dir, scratch, "hello-data");
	path_in(app_dir, sizeof app_dir, scratch, "app");
	mkdir(data_dir, 0755);
	path_in(save, sizeof save, data_dir, "presses");
	write_file(save, "presses 41\n");
	setenv("ZY_APP_DIR", app_dir, 1);
	setenv("ZY_DATA_DIR", data_dir, 1);
	unsetenv("ZY_FACTS");
	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		sigemptyset(&hold);
		sigaddset(&hold, SIGTERM);
		sigprocmask(SIG_BLOCK, &hold, NULL);
		raise(SIGTERM);
		execl(hello, hello, (char *)NULL);
		_exit(127);
	}
	if (pid < 0 || waitpid(pid, &status, 0) != pid) { OK(false, "the example did not start"); return; }
	OK(WIFEXITED(status) && WEXITSTATUS(status) == 0, "told to leave, it leaves with status 0 (%s %d)",
	   WIFEXITED(status) ? "status" : "signal", WIFEXITED(status) ? WEXITSTATUS(status) : WTERMSIG(status));
	OK(file_is(save, "presses 41\n"), "with the count it loaded saved again");
	unlink(save);
	pid = fork();
	if (pid == 0) {
		sigemptyset(&hold);
		sigaddset(&hold, SIGTERM);
		sigprocmask(SIG_BLOCK, &hold, NULL);
		raise(SIGTERM);
		execl(hello, hello, (char *)NULL);
		_exit(127);
	}
	if (pid < 0 || waitpid(pid, &status, 0) != pid) { OK(false, "the example did not start"); return; }
	OK(WIFEXITED(status) && WEXITSTATUS(status) == 0 && file_is(save, "presses 0\n"),
	   "and with no save it starts at 0 and saves that");
}

/* ---- The system's look ---- */

static bool is_rgb(zy_color c, unsigned rgb)
{
	return c.r == (rgb >> 16 & 255) && c.g == (rgb >> 8 & 255) && c.b == (rgb & 255) && c.a == 255;
}

/* An app as the handheld of `facts` (a file's name in FACTS_DIR), with the
 * look the environment says now */
static zy_app *open_as(const char *facts_dir, const char *facts)
{
	zy_config cfg = { .api = 1 };
	char path[600];

	path_in(path, sizeof path, facts_dir, facts);
	setenv("ZY_FACTS", path, 1);
	return zy_open(&cfg);
}

static void clear(zy_app *app)
{
	const zy_color g = zy_theme_of(app)->ground;

	SDL_SetRenderDrawColor(zy_renderer(app), g.r, g.g, g.b, 255);
	SDL_RenderClear(zy_renderer(app));
}

/* How many pixels of the box (in units) are not the ground's color */
static int drawn(zy_app *app, int x, int y, int w, int h)
{
	const zy_color g = zy_theme_of(app)->ground;
	const zy_screen *s = zy_screen_of(app);
	SDL_Rect r = { zy_px(app, x), zy_px(app, y), zy_px(app, w), zy_px(app, h) };
	Uint32 *px;
	int i, n = 0;

	if (r.x < 0) r.x = 0;
	if (r.y < 0) r.y = 0;
	if (r.x + r.w > s->w) r.w = s->w - r.x;
	if (r.y + r.h > s->h) r.h = s->h - r.y;
	if (r.w <= 0 || r.h <= 0 || !(px = malloc((size_t)r.w * (size_t)r.h * 4))) return 0;
	if (SDL_RenderReadPixels(zy_renderer(app), &r, SDL_PIXELFORMAT_ARGB8888, px, r.w * 4) == 0)
		for (i = 0; i < r.w * r.h; i++)
			if ((px[i] & 0xffffff) != ((Uint32)g.r << 16 | (Uint32)g.g << 8 | g.b)) n++;
	free(px);
	return n;
}

static void theme_and_words(const char *facts_dir, const char *scratch)
{
	char app_dir[600], dir[700], path[800];
	const zy_theme *t;
	zy_app *app;

	printf("the theme, from the environment\n");
	path_in(app_dir, sizeof app_dir, scratch, "app");
	setenv("ZY_APP_DIR", app_dir, 1);
	unsetenv("ZY_THEME");
	unsetenv("ZY_TONE");
	unsetenv("ZY_ACCENT");
	unsetenv("ZY_LANG");
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	t = zy_theme_of(app);
	OK(!t->dark && is_rgb(t->ground, ZY_LIGHT_GROUND) && is_rgb(t->surface, ZY_LIGHT_SURFACE) &&
	   is_rgb(t->text, ZY_LIGHT_TEXT) && is_rgb(t->accent, ZY_ACCENT_LIME) && is_rgb(t->accent_ink, ZY_LIGHT_ACCENT_INK) &&
	   is_rgb(t->warning, ZY_LIGHT_WARNING) && is_rgb(t->raised, ZY_LIGHT_RAISED) && is_rgb(t->edge, ZY_LIGHT_EDGE),
	   "nothing said: the light theme as tokens.h has it, with the first accent");
	OK(t->scrim.a == ZY_LIGHT_SCRIM && t->scrim.r == t->ink.r && t->ink.a == 255, "its scrim is ink at %d of 255", ZY_LIGHT_SCRIM);
	OK(strcmp(zy_lang(app), "en") == 0, "and the language is en");
	OK(zy_px(app, 768) == 480 && zy_px(app, 8) == 5 && zy_units(app, 480) == 768 && zy_units(app, zy_px(app, 96)) == 96,
	   "768 units are the screen's 480 pixels, 8 units are 5, and back");
	OK(zy_ease(ZY_CURVE_OUT, 0) == 0 && zy_ease(ZY_CURVE_OUT, 1) == 1 && zy_ease(ZY_CURVE_OUT, 0.5f) > 0.9f &&
	   zy_ease(ZY_CURVE_IN, 0.5f) == 0.125f && zy_ease(ZY_CURVE_TURN, 0.5f) == 0.5f && zy_ease(ZY_CURVE_FADE, 0.25f) == 0.25f &&
	   zy_ease(ZY_CURVE_IN, 7) == 1 && zy_ease(ZY_CURVE_IN, -7) == 0,
	   "the curves: out is nearly there at half its time, in is an eighth, and neither leaves 0 to 1");
	zy_close(app);

	setenv("ZY_THEME", "dark", 1);
	setenv("ZY_ACCENT", "pink", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	t = zy_theme_of(app);
	OK(t->dark && is_rgb(t->ground, ZY_DARK_GROUND) && is_rgb(t->text, ZY_DARK_TEXT) && is_rgb(t->accent, ZY_ACCENT_PINK) &&
	   !is_rgb(t->accent_ink, ZY_DARK_ACCENT_INK) && t->scrim.a == ZY_DARK_SCRIM,
	   "ZY_THEME=dark ZY_ACCENT=pink: the dark theme, pink's fill and an ink of its own");
	zy_close(app);
	setenv("ZY_TONE", "deepblue", 1);
	setenv("ZY_ACCENT", "no-such-accent", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	t = zy_theme_of(app);
	OK(t->dark && is_rgb(t->ground, 0x0e1526) && !is_rgb(t->surface, ZY_DARK_SURFACE) && is_rgb(t->accent, ZY_ACCENT_LIME),
	   "ZY_TONE=deepblue: that ground and surfaces of its own; an accent it does not know is the first");
	zy_close(app);
	unsetenv("ZY_THEME");
	unsetenv("ZY_TONE");
	unsetenv("ZY_ACCENT");

	printf("the app's own words\n");
	path_in(dir, sizeof dir, app_dir, "i18n");
	mkdir(dir, 0755);
	path_in(path, sizeof path, dir, "en.txt");
	write_file(path, "# English\nhello = Hello\n  spaced   =   Kept as it is, inside   \nonly.english = Only English\n"
	                 "twice = first\ntwice = second\nno equals sign\n = no key\nempty =\n");
	path_in(path, sizeof path, dir, "pt.txt");
	write_file(path, "\xEF\xBB\xBFhello = Ol\xC3\xA1\r\n");
	setenv("ZY_LANG", "pt-BR", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(strcmp(zy_lang(app), "pt-BR") == 0, "ZY_LANG=pt-BR is the language");
	OK(strcmp(zy_tr(app, "hello"), "Ol\xC3\xA1") == 0, "a key of the language's file (pt-BR reads pt.txt, past its byte order mark and its CR)");
	OK(strcmp(zy_tr(app, "only.english"), "Only English") == 0, "a key it lacks falls back to en.txt");
	OK(strcmp(zy_tr(app, "No Such Key"), "No Such Key") == 0, "a key in neither is itself");
	OK(strcmp(zy_tr(app, "spaced"), "Kept as it is, inside") == 0 && strcmp(zy_tr(app, "twice"), "second") == 0 &&
	   strcmp(zy_tr(app, "empty"), "") == 0 && strcmp(zy_tr(app, "no equals sign"), "no equals sign") == 0,
	   "the room around a key and its text is not theirs; the last of a key written twice; a line with no = is none");
	zy_close(app);
	setenv("ZY_LANG", "de", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(strcmp(zy_tr(app, "hello"), "Hello") == 0, "a language with no file reads English's");
	zy_close(app);
	setenv("ZY_LANG", "../../etc", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(strcmp(zy_lang(app), "en") == 0, "a language that is no plain name is en");
	zy_close(app);
	unsetenv("ZY_LANG");
}

static void text(const char *facts_dir, const char *fonts)
{
	static const struct { zy_text_role role; const char *name; int size; } ROLE[] = {
		{ ZY_TEXT_TITLE, "title", ZY_TYPE_TITLE }, { ZY_TEXT_LABEL, "label", ZY_TYPE_LABEL },
		{ ZY_TEXT_MENU, "menu", ZY_TYPE_MENU }, { ZY_TEXT_META, "meta", ZY_TYPE_META },
		{ ZY_TEXT_SUPPORT, "support", ZY_TYPE_SUPPORT }, { ZY_TEXT_CHROME, "chrome", ZY_TYPE_CHROME },
	};
	const char *words = "Every button lights while you hold it and the count goes up by one";
	char grow[256] = "";
	zy_app *app;
	const zy_theme *t;
	int w, h, w2, h2, was = 0, i, lines = 0;
	size_t k;
	bool ok = true, grew = true;

	printf("text\n");
	setenv("ZY_FONTS", "/no/such/fonts", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	w = h = 9;
	OK(!zy_text_size(app, ZY_TEXT_MENU, "Words", &w, &h) && w == 0 && h == 0 && strstr(zy_error(), "/no/such/fonts") &&
	   zy_text(app, ZY_TEXT_MENU, 0, 0, zy_theme_of(app)->text, "Words") == 0,
	   "no typeface in ZY_FONTS: no size and nothing drawn, in words: %s", zy_error());
	zy_close(app);

	setenv("ZY_FONTS", fonts, 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	t = zy_theme_of(app);
	for (k = 0; k < sizeof ROLE / sizeof ROLE[0]; k++) {
		const bool sized = zy_text_size(app, ROLE[k].role, "Hello Buttons", &w, &h);
		const bool again = zy_text_size(app, ROLE[k].role, "Hello Buttons", &w2, &h2);

		clear(app);
		ok = sized && again && w > 0 && h == ROLE[k].size && w == w2 && h == h2 && (!was || w < was) &&
		     zy_text(app, ROLE[k].role, 24, 24, t->text, "Hello Buttons") == w && drawn(app, 24, 24, w, h) > 0 &&
		     zy_text_size(app, ROLE[k].role, "Hello Buttons and More", &w2, NULL) && w2 > w;
		OK(ok, "%s: \"Hello Buttons\" is %d units wide and %d tall, the same asked twice, narrower than the role before, and drawn", ROLE[k].name, w, h);
		was = w;
	}
	OK(zy_text_size(app, ZY_TEXT_MENU, "", &w, &h) && w == 0 && h == ZY_TYPE_MENU && zy_text(app, ZY_TEXT_MENU, 0, 0, t->text, "") == 0,
	   "an empty line is 0 wide and draws nothing");
	OK(zy_text_size(app, ZY_TEXT_MENU, "\xE6\x8A\xBC\xE3\x81\x97\xE3\x81\x9F\xE5\x9B\x9E\xE6\x95\xB0", &w, NULL) && w > 4 * ZY_TYPE_MENU,
	   "five Japanese characters are wider than four of the role's size: the system's face for them, and no box (%d)", w);

	printf("a box of words\n");
	OK(zy_text_box(app, ZY_TEXT_MENU, 0, 0, 900, ZY_TEXT_MEASURE, t->text, "One line") == ZY_LINE_MENU,
	   "a line that fits is one of the role's lines, %d units", ZY_LINE_MENU);
	was = 0;
	for (i = 0; words[i]; i++) {
		if (words[i] != ' ' && words[i + 1]) continue;
		memcpy(grow, words, (size_t)i + 1);
		grow[i + 1] = '\0';
		h = zy_text_box(app, ZY_TEXT_MENU, 0, 0, 360, ZY_TEXT_MEASURE, t->text, grow);
		if (h < was || h % ZY_LINE_MENU || h - was > ZY_LINE_MENU) grew = false;
		if (h > was) lines++;
		was = h;
	}
	OK(grew && lines >= 4 && was == lines * ZY_LINE_MENU,
	   "its height grows with the words, a line at a time and never back: %d lines, %d units, at 360 wide", lines, was);
	h = zy_text_box(app, ZY_TEXT_MENU, 0, 0, 720, ZY_TEXT_MEASURE, t->text, words);
	OK(h > 0 && h < was, "the same words at twice the width take fewer lines (%d units)", h);
	OK(zy_text_box(app, ZY_TEXT_MENU, 0, 0, 900, ZY_TEXT_MEASURE, t->text, "One\nTwo\n\nFour") == 4 * ZY_LINE_MENU,
	   "a new line in the words is a new line, an empty one too");
	h = zy_text_box(app, ZY_TEXT_MENU, 0, 0, 100, ZY_TEXT_MEASURE, t->text, "Supercalifragilistic");
	OK(h >= 2 * ZY_LINE_MENU, "a word wider than the box is broken, not cut (%d units)", h);
	clear(app);
	h2 = zy_text_box(app, ZY_TEXT_MENU, 24, 24, 360, ZY_TEXT_CENTER, t->text, words);
	OK(h2 == was && drawn(app, 24, 24, 360, h2 - ZY_LINE_MENU) > 0 && drawn(app, 24, 24 + h2 - ZY_LINE_MENU, 360, ZY_LINE_MENU) > 0 &&
	   drawn(app, 24, 24 + h2 + 8, 360, ZY_LINE_MENU) == 0,
	   "drawn, it is as tall as measured: its last line is there and nothing is under it");

	printf("shapes\n");
	clear(app);
	zy_fill_round(app, 100, 100, 200, 100, 28, t->text);
	OK(drawn(app, 150, 140, 10, 10) == zy_px(app, 10) * zy_px(app, 10) && drawn(app, 100, 100, 2, 2) == 0 &&
	   drawn(app, 96, 96, 4, 4) == 0 && drawn(app, 300, 100, 8, 100) == 0,
	   "a round box is solid in its middle, open at its corner, and nothing is outside it");
	clear(app);
	zy_ring(app, 400, 400, 100, 20, 0, 180, t->text);
	OK(drawn(app, 480, 380, 20, 40) > 0 && drawn(app, 300, 380, 18, 40) == 0 && drawn(app, 380, 380, 40, 40) == 0,
	   "half a ring is on its side of the circle alone, and empty in its middle");
	zy_close(app);
}

static void glyphs(const char *facts_dir)
{
	static const int MORE[] = { ZY_GLYPH_DPAD, ZY_GLYPH_LEFT_RIGHT, ZY_GLYPH_UP_DOWN };
	const zy_hint hints[] = { { ZY_A, "Open" }, { ZY_B, "Back" }, { ZY_GLYPH_DPAD, "Move" }, { ZY_L3, "Center" }, { ZY_START, "Pause" } };
	int handhelds = 0, total = 0, bad = 0, w, h, top, b, w2;
	struct dirent *e;
	DIR *d = opendir(facts_dir);
	zy_app *app;

	printf("button glyphs, by every handheld's facts\n");
	if (!d) { OK(false, "no folder %s", facts_dir); return; }
	while ((e = readdir(d))) {
		const size_t n = strlen(e->d_name);

		if (n < 5 || strcmp(e->d_name + n - 4, ".txt") != 0) continue;
		if (!(app = open_as(facts_dir, e->d_name))) { OK(false, "%s: %s", e->d_name, zy_error()); bad++; continue; }
		handhelds++;
		for (b = 0; b < ZY_BUTTONS + 3; b++) {
			const int id = b < ZY_BUTTONS ? b : MORE[b - ZY_BUTTONS];
			const bool has = b < ZY_BUTTONS ? *zy_button_label(app, (zy_button_id)b) != '\0' : *zy_button_label(app, ZY_LEFT) != '\0';
			int lit;

			if (zy_glyph_size(app, id, 64, &w, &h) != has) {
				printf("  FAIL %s: zy_glyph_size of button %d says %s\n", e->d_name, id, has ? "none" : "one it does not have");
				bad++;
				continue;
			}
			for (lit = 0; lit < 2; lit++) {
				clear(app);
				w2 = zy_glyph(app, id, 40, 40, 64, lit != 0);
				if (has ? (w2 != w || w < 64 || h < 64 || drawn(app, 40, 40, w, h) < 16) : (w2 != 0 || drawn(app, 0, 0, 400, 400) != 0)) {
					printf("  FAIL %s: button %d%s: %d x %d units, drew %d wide\n", e->d_name, id, lit ? ", pressed" : "", w, h, w2);
					bad++;
				}
			}
			if (has) total++;
		}
		/* The legend: a hint for a button it lacks is left out, and the
		 * rest are on the foot's row, clear of the screen over it */
		clear(app);
		top = zy_legend(app, hints, 5);
		/* One row on a 4:3 screen and wider; a narrower one may need two */
		w = 768 - ZY_FOOT_INSET - ZY_HINT_GLYPH / 2 - ZY_HINTS_ROW / 2;
		if ((top != w && (top != w - ZY_HINTS_ROW || zy_screen_of(app)->units_w >= 1024)) ||
		    drawn(app, 0, top, zy_screen_of(app)->units_w, 768 - top) < 64 ||
		    drawn(app, 0, 0, zy_screen_of(app)->units_w, top - 8) != 0) {
			printf("  FAIL %s: the legend's top is %d, and %d pixels are over it\n", e->d_name, top,
			       drawn(app, 0, 0, zy_screen_of(app)->units_w, top - 8));
			bad++;
		}
		zy_close(app);
	}
	closedir(d);
	OK(handhelds > 0 && !bad, "%d glyphs of %d handhelds, each at rest and pressed, in its box and nowhere else; a button "
	   "a handheld lacks draws nothing; each one's legend on its foot", total, handhelds);

	/* The same button, two pictures: a round key with a mark, and a word */
	if ((app = open_as(facts_dir, "brick.txt"))) {
		zy_glyph_size(app, ZY_START, 64, &w, &h);
		zy_close(app);
		if ((app = open_as(facts_dir, "r36s.txt"))) {
			zy_glyph_size(app, ZY_START, 64, &w2, NULL);
			OK(w == 64 && h == 64 && w2 > 64 && zy_glyph_size(app, ZY_UP, 64, &w, &h) && w == 80 && h == 80,
			   "START is a round key where its cap has a mark and a pill %d wide where it is a word; the d-pad is a quarter larger", w2);
			zy_close(app);
		}
	}
}

/* The app whose question is open with nobody pressing, and the frame it is
 * to reach before it is told to leave: by its frames and not by a time, so
 * a busy machine shows as many. The frame of its picture is one the panel
 * is open in on any machine: the panel opens by the clock, in ZY_MS_MOVE,
 * and zy_present shows a frame every 16 ms at the most where no panel sets
 * the pace, so this many frames are never sooner than that. */
static zy_app *asking;
#define FRAME_MS  16
#define ASK_FRAME (ZY_MS_MOVE / FRAME_MS + 4)

static void on_alarm(int sig)
{
	(void)sig;
	if (asking && asking->frames >= 9 + ASK_FRAME + 2) kill(getpid(), SIGTERM);
	else ualarm(20000, 0);
}

/* `bmp` is `w` x `h` pixels and has more than a few colors; the color at
 * (x, y) into *at where it is not NULL */
static bool picture_ok(const char *bmp, int w, int h, int x, int y, Uint32 *at)
{
	SDL_Surface *raw = SDL_LoadBMP(bmp), *s;
	Uint32 seen[16], *px;
	int n = 0, i, k;

	if (!raw) return false;
	s = SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_ARGB8888, 0);
	SDL_FreeSurface(raw);
	if (!s) return false;
	px = s->pixels;
	for (i = 0; i < s->w * s->h && n < 16; i++) {
		const Uint32 c = *(Uint32 *)(void *)((Uint8 *)px + (i / s->w) * s->pitch + (i % s->w) * 4) & 0xffffff;

		for (k = 0; k < n && seen[k] != c; k++) {}
		if (k == n) seen[n++] = c;
	}
	if (at && x < s->w && y < s->h) *at = *(Uint32 *)(void *)((Uint8 *)px + y * s->pitch + x * 4) & 0xffffff;
	k = s->w == w && s->h == h && n >= 16;
	SDL_FreeSurface(s);
	return k != 0;
}

static void question(const char *facts_dir, const char *scratch)
{
	const zy_question q = { "Reset Count", "Set the count of presses back to 0? This cannot be undone.", "Cancel", "Reset", true, false };
	const zy_question longer = { "Reset Everything This App Has Kept Since Its First Start", "Reset?",
	                             "Keep Everything as It Is Now", "Reset All of It for Good and Start Over", false, false };
	char shot[700], env[800];
	struct sigaction sa, was;
	Uint32 side = 0, corner = 0, t0;
	zy_app *app;
	zy_event ev;
	int frames;

	printf("the question with two answers\n");
	path_in(shot, sizeof shot, scratch, "ask.bmp");
	unlink(shot);
	/* The nine frames shown before the question are counted too */
	snprintf(env, sizeof env, "%s:%d", shot, 9 + ASK_FRAME);
	setenv("ZY_SHOT", env, 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	clear(app);
	zy_text(app, ZY_TEXT_TITLE, 24, 24, zy_theme_of(app)->text, "Under the question");
	/* SDL's own drawing has no panel to wait for, whatever it says of
	 * itself (on Linux it says it waits, and does not): zy_present keeps
	 * the time, or an app's loop runs free and a motion's frames with it */
	t0 = SDL_GetTicks();
	for (frames = 0; frames < 9; frames++) zy_present(app);
	OK(SDL_GetTicks() - t0 >= 8 * FRAME_MS, "with no panel to wait for, zy_present shows a frame every %d ms at the most: 9 frames in %u ms",
	   FRAME_MS, (unsigned)(SDL_GetTicks() - t0));
	clear(app);
	zy_text(app, ZY_TEXT_TITLE, 24, 24, zy_theme_of(app)->text, "Under the question");

	/* The first, with nobody pressing: it stays open until the system says
	 * to leave, here once it has shown its picture's frame */
	asking = app;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = 0;
	sa.sa_handler = on_alarm;
	sigaction(SIGALRM, &sa, &was);
	ualarm(20000, 0);
	OK(zy_ask(app, &q) == ZY_ANSWER_CUT, "told to leave while it is open, it ends cut short: no answer, not the safe one");
	ualarm(0, 0);
	sigaction(SIGALRM, &was, NULL);
	asking = NULL;
	OK(next_is(app, ZY_EV_QUIT, ZY_A) && none(app), "and ZY_EV_QUIT is the app's next event, not lost in it");
	frames = (int)app->frames;
	OK(frames >= 9 + ASK_FRAME, "it showed its own frames meanwhile (%d)", frames - 9);
	OK(picture_ok(shot, 640, 480, zy_px(app, (1024 - ZY_PANEL_W) / 2 + 16), 240, &side) && side == ZY_LIGHT_SURFACE,
	   "ZY_SHOT wrote frame %d of them, 640 x 480: the open panel's surface at its left side (%06x)", ASK_FRAME, (unsigned)side);
	OK(picture_ok(shot, 640, 480, 639, 479, &corner) && corner != ZY_LIGHT_GROUND && corner != ZY_LIGHT_SURFACE,
	   "and the scrim over the app's frame at a corner (%06x)", (unsigned)corner);
	clear(app);
	zy_text(app, ZY_TEXT_TITLE, 24, 24, zy_theme_of(app)->text, "Under the question");

	key(SDL_SCANCODE_Z, true);
	key(SDL_SCANCODE_Z, false);
	OK(zy_ask(app, &q) == ZY_ANSWER_SAFE, "B gives the safe answer");
	while (zy_poll(app, &ev)) {}
	OK(drawn(app, 24, 24, 400, 60) > 0 && drawn(app, 0, 300, 1024, 300) == 0,
	   "and the renderer holds the app's frame again, with no panel on it");
	key(SDL_SCANCODE_X, true);
	key(SDL_SCANCODE_X, false);
	OK(zy_ask(app, &q) == ZY_ANSWER_SAFE, "A takes the answer under the cursor, which starts on the safe one");
	while (zy_poll(app, &ev)) {}
	key(SDL_SCANCODE_RIGHT, true);
	key(SDL_SCANCODE_RIGHT, false);
	key(SDL_SCANCODE_X, true);
	key(SDL_SCANCODE_X, false);
	OK(zy_ask(app, &q) == ZY_ANSWER_OTHER, "Right, then A: the other answer");
	while (zy_poll(app, &ev)) {}
	key(SDL_SCANCODE_LEFT, true);
	key(SDL_SCANCODE_LEFT, false);
	key(SDL_SCANCODE_RIGHT, true);
	key(SDL_SCANCODE_RIGHT, false);
	key(SDL_SCANCODE_X, true);
	OK(zy_ask(app, &q) == ZY_ANSWER_SAFE, "Left goes round to the other, and Right back: the safe one");
	key(SDL_SCANCODE_X, false);
	while (zy_poll(app, &ev)) {}
	key(SDL_SCANCODE_RIGHT, true);
	key(SDL_SCANCODE_RIGHT, false);
	key(SDL_SCANCODE_Z, true);
	key(SDL_SCANCODE_Z, false);
	OK(zy_ask(app, &q) == ZY_ANSWER_SAFE, "B gives the safe answer with the cursor on the other too");
	while (zy_poll(app, &ev)) {}
	{
		/* A question whose two answers both do something: B never starts work */
		zy_question both = q;
		zy_question one = q;

		both.back = true;
		key(SDL_SCANCODE_Z, true);
		key(SDL_SCANCODE_Z, false);
		OK(zy_ask(app, &both) == ZY_ANSWER_BACK && ZY_ANSWER_BACK != ZY_ANSWER_SAFE && ZY_ANSWER_BACK != ZY_ANSWER_OTHER &&
		   ZY_ANSWER_BACK != ZY_ANSWER_CUT, "a question with `back`: B is neither answer, the panel leaves with ZY_ANSWER_BACK");
		while (zy_poll(app, &ev)) {}
		OK(drawn(app, 24, 24, 400, 60) > 0 && drawn(app, 0, 300, 1024, 300) == 0,
		   "and the renderer holds the app's frame again, with no panel on it");
		key(SDL_SCANCODE_RIGHT, true);
		key(SDL_SCANCODE_RIGHT, false);
		key(SDL_SCANCODE_Z, true);
		key(SDL_SCANCODE_Z, false);
		OK(zy_ask(app, &both) == ZY_ANSWER_BACK, "with the cursor on the other answer too: B takes neither");
		while (zy_poll(app, &ev)) {}
		key(SDL_SCANCODE_X, true);
		key(SDL_SCANCODE_X, false);
		OK(zy_ask(app, &both) == ZY_ANSWER_SAFE, "A still takes the answer under the cursor, which starts on the safe one");
		while (zy_poll(app, &ev)) {}
		key(SDL_SCANCODE_RIGHT, true);
		key(SDL_SCANCODE_RIGHT, false);
		key(SDL_SCANCODE_X, true);
		key(SDL_SCANCODE_X, false);
		OK(zy_ask(app, &both) == ZY_ANSWER_OTHER, "and Right, then A, the other");
		while (zy_poll(app, &ev)) {}
		{
			float gw = 0, gh = 0;

			OK(!zy__ask_safe_glyph(app, &both) &&
			   zy__ask_safe_glyph(app, &q) == zy__glyph_box(app, ZY_B, zy__pxf(app, ZY_CONFIRM_GLYPH), &gw, &gh),
			   "its safe answer's word carries no glyph, as B is not that answer's button; a question without `back` has B's as before");
		}
		one.other = NULL;
		one.back = true;
		key(SDL_SCANCODE_Z, true);
		key(SDL_SCANCODE_Z, false);
		OK(zy_ask(app, &one) == ZY_ANSWER_SAFE, "a notice takes no heed of `back`: B gives its one answer");
		while (zy_poll(app, &ev)) {}
	}

	key(SDL_SCANCODE_RIGHT, true);
	raise(SIGUSR1);
	OK(zy_ask(app, &q) == ZY_ANSWER_CUT, "a pause while it is open cuts it short");
	OK(next_is(app, ZY_EV_PAUSE, ZY_A), "and ZY_EV_PAUSE is the app's next event, so its save is not late");
	key(SDL_SCANCODE_RIGHT, false);
	while (zy_poll(app, &ev)) {}

	/* Answers too long for their halves stand one over the other, and Up
	 * and Down move between them */
	key(SDL_SCANCODE_DOWN, true);
	key(SDL_SCANCODE_DOWN, false);
	key(SDL_SCANCODE_X, true);
	key(SDL_SCANCODE_X, false);
	OK(zy_ask(app, &longer) == ZY_ANSWER_OTHER, "long answers stand one over the other: Down, then A, is the other");
	while (zy_poll(app, &ev)) {}
	OK(zy_ask(app, NULL) == ZY_ANSWER_CUT && zy_ask(NULL, &q) == ZY_ANSWER_CUT, "no question, or no app: not asked is not answered (ZY_ANSWER_CUT)");
	zy_close(app);
	unsetenv("ZY_SHOT");
}

/* The example's picture on three shapes of screen: started as in example(),
 * told to leave before it starts, it shows one frame, which ZY_SHOT writes */
static void pictures(const char *hello, const char *facts_dir, const char *scratch)
{
	static const struct { const char *facts, *what; int w, h; } SCREEN[] = {
		{ "pixel2.txt", "a 4:3 handheld", 640, 480 },
		{ "smartpro.txt", "a 16:9 one", 1280, 720 },
		{ "r36splus.txt", "the square one", 720, 720 },
	};
	char data_dir[600], facts[600], bmp[700], env[800], app_dir[600], *slash;
	sigset_t hold;
	size_t i;

	printf("the example's pictures\n");
	path_in(data_dir, sizeof data_dir, scratch, "hello-data");
	/* Its words are beside it, where sdk/Makefile put them */
	snprintf(app_dir, sizeof app_dir, "%s", hello);
	if ((slash = strrchr(app_dir, '/'))) *slash = '\0';
	else snprintf(app_dir, sizeof app_dir, ".");
	setenv("ZY_APP_DIR", app_dir, 1);
	setenv("ZY_DATA_DIR", data_dir, 1);
	for (i = 0; i < sizeof SCREEN / sizeof SCREEN[0]; i++) {
		int status = -1;
		pid_t pid;

		path_in(facts, sizeof facts, facts_dir, SCREEN[i].facts);
		snprintf(bmp, sizeof bmp, "%s/hello-%.*s.bmp", scratch, (int)strcspn(SCREEN[i].facts, "."), SCREEN[i].facts);
		snprintf(env, sizeof env, "%s:1", bmp);
		unlink(bmp);
		setenv("ZY_FACTS", facts, 1);
		setenv("ZY_SHOT", env, 1);
		fflush(stdout);
		pid = fork();
		if (pid == 0) {
			sigemptyset(&hold);
			sigaddset(&hold, SIGTERM);
			sigprocmask(SIG_BLOCK, &hold, NULL);
			raise(SIGTERM);
			execl(hello, hello, (char *)NULL);
			_exit(127);
		}
		if (pid < 0 || waitpid(pid, &status, 0) != pid) { OK(false, "the example did not start"); continue; }
		OK(WIFEXITED(status) && WEXITSTATUS(status) == 0 && picture_ok(bmp, SCREEN[i].w, SCREEN[i].h, 0, 0, NULL),
		   "%s: %d x %d pixels, and no flat color (%s)", SCREEN[i].what, SCREEN[i].w, SCREEN[i].h, bmp);
	}
	unsetenv("ZY_SHOT");
}

/* ---- What a file manager and a book reader need ---- */

/* zy_screen as it was before it grew: what an app built then was compiled
 * against */
struct screen_before {
	int   w, h;
	int   units_w, units_h;
	float scale;
	int   safe;
	int   aspect_w, aspect_h;
};

static void panel_size(const char *facts_dir)
{
	const struct screen_before *old;
	const zy_screen *s;
	zy_app *app;

	printf("the panel's size\n");
	OK(offsetof(zy_screen, w) == offsetof(struct screen_before, w) && offsetof(zy_screen, h) == offsetof(struct screen_before, h) &&
	   offsetof(zy_screen, units_w) == offsetof(struct screen_before, units_w) &&
	   offsetof(zy_screen, units_h) == offsetof(struct screen_before, units_h) &&
	   offsetof(zy_screen, scale) == offsetof(struct screen_before, scale) &&
	   offsetof(zy_screen, safe) == offsetof(struct screen_before, safe) &&
	   offsetof(zy_screen, aspect_w) == offsetof(struct screen_before, aspect_w) &&
	   offsetof(zy_screen, aspect_h) == offsetof(struct screen_before, aspect_h) &&
	   offsetof(zy_screen, mm_w) >= sizeof(struct screen_before),
	   "zy_screen grew at its end: every field it had is where it was, and the new ones are after them");
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	s = zy_screen_of(app);
	old = (const struct screen_before *)(const void *)s;
	OK(old->w == 640 && old->h == 480 && old->units_w == 1024 && old->units_h == 768 && old->scale == 0.625f &&
	   old->safe == 24 && old->aspect_w == 4 && old->aspect_h == 3,
	   "an app built against the struct as it was reads the same screen through the library's pointer");
	OK(s->mm_w > 48.7f && s->mm_w < 48.9f && s->mm_h > 36.5f && s->mm_h < 36.7f,
	   "the lit area from the facts: %.1f x %.1f mm", (double)s->mm_w, (double)s->mm_h);
	OK(zy_mm(app, 768) == s->mm_h && zy_mm(app, 0) == 0 && zy_mm(app, 21) > 0.99f && zy_mm(app, 21) < 1.01f && zy_mm(NULL, 5) == 0,
	   "zy_mm: the canvas's 768 units are the panel's height, and 21 units about a millimeter here (%.3f)", (double)zy_mm(app, 21));
	zy_close(app);
	unsetenv("ZY_FACTS");
	{
		zy_config cfg = { .api = 1 };

		if (!(app = zy_open(&cfg))) { OK(false, "zy_open: %s", zy_error()); return; }
		OK(zy_screen_of(app)->mm_w == 0 && zy_screen_of(app)->mm_h == 0 && zy_mm(app, 100) == 0,
		   "a computer does not know its panel: 0 mm, and zy_mm says 0");
		zy_close(app);
	}
}

/* The columns of the box (in pixels) that have ink: the first and the last
 * into *x0 and *x1; false for none */
static bool ink_span(zy_app *app, int x, int y, int w, int h, int *x0, int *x1)
{
	const zy_color g = zy_theme_of(app)->ground;
	const zy_screen *s = zy_screen_of(app);
	SDL_Rect r = { x, y, w, h };
	Uint32 *px;
	int i;

	*x0 = -1;
	*x1 = -1;
	if (r.x < 0) { r.w += r.x; r.x = 0; }
	if (r.y < 0) { r.h += r.y; r.y = 0; }
	if (r.x + r.w > s->w) r.w = s->w - r.x;
	if (r.y + r.h > s->h) r.h = s->h - r.y;
	if (r.w <= 0 || r.h <= 0 || !(px = malloc((size_t)r.w * (size_t)r.h * 4))) return false;
	if (SDL_RenderReadPixels(zy_renderer(app), &r, SDL_PIXELFORMAT_ARGB8888, px, r.w * 4) == 0)
		for (i = 0; i < r.w * r.h; i++) {
			if ((px[i] & 0xffffff) == ((Uint32)g.r << 16 | (Uint32)g.g << 8 | g.b)) continue;
			if (*x0 < 0 || i % r.w + r.x < *x0) *x0 = i % r.w + r.x;
			if (i % r.w + r.x > *x1) *x1 = i % r.w + r.x;
		}
	free(px);
	return *x0 >= 0;
}

/* Where a line may break in Chinese and Japanese is src/linebreak.c's rule,
 * so it is asked the same of every two characters here: its own lines of the
 * two, each one wide, are two where it breaks between them. */
static int one_each(void *ctx, const char *s)
{
	int n = 0;

	(void)ctx;
	for (; *s; s++) n += ((unsigned char)*s & 0xC0) != 0x80;
	return n;
}

static void line_marks(zy_font *font)
{
	/* Letters, then what closes, the small kana, and what opens */
	static const char *const C[] = {
		"\u6C34", "\u3042", "\u30A2", "\uFF21", "\U00020000", "a", "\u00E9", "7", "?", ")", "(", "\uAC00",
		"\u3001", "\u3002", "\uFF0C", "\uFF0E", "\uFF01", "\uFF1F", "\uFF1A", "\uFF1B", "\uFF09", "\u300D", "\u300F",
		"\u300B", "\u3009", "\u3011", "\u201D", "\u2019", "\u2026", "\u30FC", "\u00B7", "\u30FB",
		"\u3041", "\u3043", "\u3045", "\u3047", "\u3049", "\u3063", "\u3083", "\u3085", "\u3087", "\u308E",
		"\u30A1", "\u30A3", "\u30A5", "\u30A7", "\u30A9", "\u30C3", "\u30E3", "\u30E5", "\u30E7", "\u30EE", "\u30F5", "\u30F6",
		"\uFF08", "\u300C", "\u300E", "\u300A", "\u3008", "\u3010", "\u201C", "\u2018",
	};
	enum { N = sizeof C / sizeof C[0] };
	const char *water = "\u6C34\u6C34";
	char two[32], text[48], lines[2][LB_LINE], first[64] = "";
	int i, j, off = 0, breaks = 0, asked = 0;
	float wide = 0;

	for (j = 0; j < N; j++) {
		/* A letter no face has takes no room, so any line holds it */
		if (!zy_font_measure(font, C[j], ZY_TO_END, &wide) || wide < 1) continue;
		for (i = 0; i < N; i++) {
			/* A line that holds all but the last of them. Where it may
			 * not end there, it ends before the one that must go along. */
			const size_t head = strlen(water) + strlen(C[i]);
			float w = 0;
			size_t took;
			bool may;

			snprintf(two, sizeof two, "%s%s", C[i], C[j]);
			snprintf(text, sizeof text, "%s%s", water, two);
			may = lb_fill(two, 1, 2, one_each, NULL, lines) == 2;
			zy_font_measure(font, text, head, &w);
			took = zy_font_break(font, text, ZY_TO_END, w + 0.5f, NULL, NULL);
			asked++;
			breaks += may;
			if ((took == head) == may) continue;
			if (!off++) snprintf(first, sizeof first, ", the first %s before %s", C[i], C[j]);
		}
	}
	OK(!off && asked >= N * (N - 1) && breaks > 100 && breaks < asked, "a line breaks where the launcher's does, of %d pairs of letters and marks (%d break): %d differ%s",
	   asked, breaks, off, first);
}

static void line_marks_boxed(zy_app *app)
{
	/* Two characters wide. Each has three lines, and two where a mark that
	 * closes may start a line, or one that opens end it. */
	static const char *const T[] = { "\u6C34\u6C34\uFF1F\u6C34", "\u6C34\u6C34\u300D\u6C34", "\u6C34\u6C34\u3002\u6C34", "\u6C34\u300C\u6C34\u6C34" };
	int i, w = 0, n[4];

	zy_text_size(app, ZY_TEXT_META, "\u6C34\u6C34", &w, NULL);
	w++;
	for (i = 0; i < 4; i++) n[i] = zy_text_line_count(app, ZY_TEXT_META, w, T[i]);
	OK(n[0] == 3 && n[1] == 3 && n[2] == 3 && n[3] == 3 && zy_text_line_count(app, ZY_TEXT_META, w, "\u6C34\u6C34\u6C34\u6C34") == 2,
	   "in a box too, no line starts with a mark that closes or ends with one that opens: %d, %d, %d and %d lines", n[0], n[1], n[2], n[3]);
}

static const char PAGE[] =
	"The handheld was in the drawer for a year before anyone thought to charge it again. Its screen woke slowly, "
	"as old things do, and showed the last page somebody had been reading, a line from the middle of a book about "
	"rivers. There is a kind of patience in a small machine. It waits without minding, and when it is asked it "
	"goes on from where it stopped. The river in the book ran north for three hundred miles before it met the sea, "
	"and every town along it had a bridge, a mill and a story about the flood. People who live beside water learn "
	"to read it the way others read a clock. They know by its color what the hills did yesterday and by its sound "
	"what it will do tonight. A page is like that too. Its letters stand still, and yet the eye runs along them "
	"as over water, and what is left behind is not ink but the shape of what was said. ";

static unsigned char *whole_file(const char *path, size_t *n);

/* One letter of `s` into out, and s past it */
static bool letter(const char **s, char out[8])
{
	int n = 0;

	if (!**s) return false;
	do out[n++] = *(*s)++; while (n < 7 && (**s & 0xC0) == 0x80);
	out[n] = '\0';
	return true;
}

/* Every language the system speaks has a face here: each letter of the
 * library's own words is drawn, in a role's line and by zy_font. And a
 * file's name in Cyrillic, with the system in English. */
static void letters(const char *facts_dir)
{
	/* "\xd0\x9c..." is a file's name: Music.txt in Russian */
	const char *name = "\xD0\x9C\xD1\x83\xD0\xB7\xD1\x8B\xD0\xBA\xD0\xB0.txt";
	size_t l;
	int k;

	for (l = 0; l < sizeof ZY_WORD_LANG / sizeof ZY_WORD_LANG[0]; l++) {
		char one[8], lost[8] = "";
		int n = 0, bad = 0;
		zy_font *font;
		zy_app *app;

		setenv("ZY_LANG", ZY_WORD_LANG[l], 1);
		if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); continue; }
		font = zy_font_open(app, NULL, 24, 0);
		for (k = 0; k <= ZY_WORDS; k++) {
			const char *s = k < ZY_WORDS ? ZY_WORD[l][k] : name;

			while (letter(&s, one)) {
				float fw = 0;
				int w = 0;

				if (one[0] == ' ') continue;
				n++;
				if (zy_text_size(app, ZY_TEXT_MENU, one, &w, NULL) && w > 0 &&
				    font && zy_font_measure(font, one, ZY_TO_END, &fw) && fw > 0) continue;
				if (!bad++) snprintf(lost, sizeof lost, "%s", one);
			}
		}
		OK(n > 20 && !bad, "%s: %d letters of its words and of a file's name in Cyrillic, %d with no face%s%s",
		   ZY_WORD_LANG[l], n, bad, bad ? ", the first " : "", lost);
		zy_font_close(font);
		zy_close(app);
	}
	unsetenv("ZY_LANG");
}

static void fonts(const char *facts_dir, const char *fonts_dir, const char *scratch)
{
	enum { LINES = 64 };
	const char *words = "Hello Buttons", *cjk = "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E";
	char book[sizeof PAGE * 3], path[700], empty[600];
	size_t at[LINES], len[LINES], fit, took, n;
	zy_font *font, *bold, *italic, *file, *page;
	float w = 0, w2 = 0, drew, best = 1e9f, cold = 0, wide;
	int lines = 0, glyphs = 0, x0 = -1, x1 = -1, i, k;
	const zy_theme *t;
	zy_metrics m;
	zy_app *app;
	Uint64 tick;

	printf("a typeface of the app's own\n");
	setenv("ZY_APP_DIR", fonts_dir, 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	t = zy_theme_of(app);
	font = zy_font_open(app, NULL, 24, ZY_FONT_REGULAR);
	if (!font) { OK(false, "zy_font_open: %s", zy_error()); zy_close(app); return; }
	OK(zy_font_metrics(font, &m) && m.ascent > 12 && m.descent > 2 && m.line_gap >= 0 && m.ascent + m.descent < 2 * 24,
	   "the system's face at 24 units: %.1f over the baseline, %.1f under, %.1f between lines", (double)m.ascent,
	   (double)m.descent, (double)m.line_gap);
	OK(zy_font_measure(font, words, ZY_TO_END, &w) && w > 100 && zy_font_measure(font, words, strlen(words), &w2) && w == w2 &&
	   zy_font_measure(font, words, 5, &w2) && w2 < w && w2 > 0,
	   "\"%s\" is %.2f units wide, the same by its length and to its end, and its first five bytes are less", words, (double)w);
	clear(app);
	drew = zy_font_draw(font, 100, 200, t->text, words, ZY_TO_END);
	OK(drew == w && ink_span(app, 0, zy_px(app, 150), 640, zy_px(app, 80), &x0, &x1) && x0 >= zy_px(app, 100) - 1 &&
	   x0 <= zy_px(app, 100) + 3 && x1 <= zy_px(app, 100) + (int)(w * 0.625f + 0.5f) && x1 >= zy_px(app, 100) + (int)(w * 0.625f) - 4,
	   "drawn, it is as wide as measured: zy_font_draw says %.2f, and its ink is from pixel %d to %d of %d to %d", (double)drew,
	   x0, x1, zy_px(app, 100), zy_px(app, 100) + (int)(w * 0.625f + 0.5f));
	OK(zy_font_measure(font, "", ZY_TO_END, &w2) && w2 == 0 && zy_font_draw(font, 0, 0, t->text, "", 0) == 0 &&
	   !zy_font_measure(NULL, words, 3, &w2) && !zy_font_measure(font, NULL, 3, &w2) && zy_font_draw(NULL, 0, 0, t->text, words, 3) == 0 &&
	   !zy_font_metrics(NULL, &m),
	   "an empty line is 0 wide; no font or no string measures and draws nothing");
	OK(zy_font_measure(font, "a\nb", ZY_TO_END, &w2) && zy_font_measure(font, "ab", ZY_TO_END, &w) && w == w2,
	   "a new line in a line is not drawn and takes no room");
	bold = zy_font_open(app, NULL, 24, ZY_FONT_BOLD);
	italic = zy_font_open(app, NULL, 24, ZY_FONT_ITALIC);
	zy_font_measure(font, words, ZY_TO_END, &w);
	OK(bold && italic && zy_font_measure(bold, words, ZY_TO_END, &w2) && w2 > w,
	   "the system's bold is wider (%.2f), and its italic opens", (double)w2);
	clear(app);
	zy_font_draw(italic, 100, 200, t->text, "Italic", ZY_TO_END);
	OK(drawn(app, 100, 170, 200, 40) > 0, "and draws");

	/* A file of the pack, by its name there and by a whole path */
	file = zy_font_open(app, "title.ttf", 30, 0);
	snprintf(path, sizeof path, "%s/menu.ttf", fonts_dir);
	OK(file && zy_font_measure(file, words, ZY_TO_END, &w2) && w2 > w, "a font file of the pack opens at 30 units (%.2f wide)", (double)w2);
	zy_font_close(file);
	file = zy_font_open(app, path[0] == '/' ? path : "menu.ttf", 24, ZY_FONT_BOLD | ZY_FONT_ITALIC);
	OK(file && zy_font_measure(file, words, ZY_TO_END, &w2) && w2 >= w, "and a file with a style asked of it, made from its outlines");
	/* What the file lacks comes from the system's faces */
	clear(app);
	OK(file && zy_font_measure(file, cjk, ZY_TO_END, &w2) && w2 > 2 * 24 && zy_font_draw(file, 100, 200, t->text, cjk, ZY_TO_END) == w2 &&
	   drawn(app, 100, 170, 100, 40) > 0,
	   "three Japanese characters a Latin file lacks are drawn from the system's face for them (%.2f wide)", (double)w2);
	zy_font_close(file);
	OK(!zy_font_open(app, "../fonts/menu.ttf", 24, 0) && strstr(zy_error(), ".."), "a path with \"..\" is refused: %s", zy_error());
	OK(!zy_font_open(app, "no-such.ttf", 24, 0) && *zy_error(), "a file that is not there: %s", zy_error());
	OK(!zy_font_open(app, "OFL.txt", 24, 0) && *zy_error(), "a file that is no font: %s", zy_error());
	OK(!zy_font_open(app, NULL, 0, 0) && !zy_font_open(app, NULL, -3, 0) && !zy_font_open(NULL, NULL, 24, 0),
	   "a size of nothing, or no app: no font");

	printf("a line of a longer text\n");
	took = zy_font_break(font, "one two three", ZY_TO_END, 1000, &fit, &w2);
	OK(took == 13 && fit == 13 && zy_font_measure(font, "one two three", ZY_TO_END, &w) && w == w2, "a text that fits is one line, all of it");
	zy_font_measure(font, "one two", ZY_TO_END, &w);
	took = zy_font_break(font, "one two three", ZY_TO_END, w + 3, &fit, &w2);
	OK(took == 8 && fit == 7 && w2 == w, "broken at a space: \"one two\" is drawn, and the next line starts at \"three\"");
	took = zy_font_break(font, "one   two", ZY_TO_END, w - 20, &fit, NULL);
	OK(took == 6 && fit == 3, "every space of the break is the break's");
	took = zy_font_break(font, "one\ntwo", ZY_TO_END, 1000, &fit, NULL);
	OK(took == 4 && fit == 3, "a new line ends the line whatever fits");
	took = zy_font_break(font, "\n\nx", ZY_TO_END, 1000, &fit, NULL);
	OK(took == 1 && fit == 0, "an empty line is a line");
	took = zy_font_break(font, "Supercalifragilistic", ZY_TO_END, 60, &fit, &w2);
	OK(took > 0 && took < 20 && fit == took && w2 <= 60, "a word wider than the line is broken where it must be (%zu bytes, %.1f units)", took, (double)w2);
	took = zy_font_break(font, "W", ZY_TO_END, 1, &fit, NULL);
	OK(took == 1 && fit == 1, "and a line of some text is never empty");
	took = zy_font_break(font, cjk, ZY_TO_END, 2 * 24 + 6, &fit, NULL);
	OK(took == 6 && fit == 6, "Japanese breaks between two characters");
	line_marks(font);
	OK(zy_font_break(font, "", ZY_TO_END, 100, &fit, &w2) == 0 && fit == 0 && zy_font_break(NULL, "a", 1, 100, &fit, NULL) == 0,
	   "no text, no line");
	/* A string that is not ended: only its bytes are read */
	OK(zy_font_measure(font, "ab\xE6\x97", 4, &w2) && zy_font_measure(font, "ab", 2, &w) && w2 >= w,
	   "a character cut short by the string's length is read as one unknown, and nothing past the length");

	printf("a page of a book\n");
	/* A book's page as a reader sets it on the smallest of the screens:
	 * 13 pixels an em, 26 lines */
	snprintf(book, sizeof book, "%s%s%s", PAGE, PAGE, PAGE);
	page = zy_font_open(app, NULL, 21, 0);
	for (n = strlen(book), took = 0; page && took < n && lines < LINES; lines++) {
		const size_t line = zy_font_break(page, book + took, n - took, 1024 - 2 * 16, &fit, NULL);

		at[lines] = took;
		len[lines] = fit;
		for (k = 0; k < (int)fit; k++)
			if (book[took + (size_t)k] != ' ') glyphs++;
		took += line;
		/* As many lines as a page of 480 pixels holds at this size */
		if (lines == 25) { lines++; break; }
	}
	zy_font_metrics(page, &m);
	for (i = 0; i < 40; i++) {
		float ms;

		clear(app);
		SDL_RenderFlush(zy_renderer(app));
		tick = SDL_GetPerformanceCounter();
		for (k = 0; k < lines; k++)
			zy_font_draw(page, 16, 16 + m.ascent + (float)k * 28, t->text, book + at[k], len[k]);
		SDL_RenderFlush(zy_renderer(app));
		ms = (float)(SDL_GetPerformanceCounter() - tick) * 1000.0f / (float)SDL_GetPerformanceFrequency();
		if (!i) cold = ms;
		else if (ms < best) best = ms;
	}
	OK(lines == 26 && glyphs >= 1750 && drawn(app, 16, 16, 992, 740) > 5000,
	   "a page of 640 x 480: %d lines, %d glyphs, drawn", lines, glyphs);
	OK(best < 4.0f, "the page is drawn in %.2f ms by SDL's own drawing on this computer (under 4 ms; %.2f ms the first time, "
	   "its glyphs being drawn into the atlas)", (double)best, (double)cold);

	printf("a line too long for its place\n");
	clear(app);
	zy_font_measure(font, "A long name of a file.txt", ZY_TO_END, &wide);
	drew = zy_font_fit(font, 100, 200, wide + 10, t->text, "A long name of a file.txt", ZY_TO_END, ZY_FIT_ELLIPSIS);
	OK(drew == wide, "a line that fits its place is drawn whole (%.2f)", (double)drew);
	clear(app);
	drew = zy_font_fit(font, 100, 200, 150, t->text, "A long name of a file.txt", ZY_TO_END, ZY_FIT_ELLIPSIS);
	OK(drew > 75 && drew <= 150 && ink_span(app, 0, zy_px(app, 150), 640, zy_px(app, 80), &x0, &x1) && x0 >= zy_px(app, 100) - 1 &&
	   x1 < zy_px(app, 250), "cut with its sign: %.2f of 150 units, and no ink past the place (%d to %d)", (double)drew, x0, x1);
	clear(app);
	drew = zy_font_fit(font, 100, 200, 150, t->text, "A long name of a file.txt", ZY_TO_END, ZY_FIT_SLIDE);
	OK(drew == 150 && ink_span(app, 0, zy_px(app, 150), 640, zy_px(app, 80), &x0, &x1) && x0 >= zy_px(app, 100) - 1 && x1 < zy_px(app, 250),
	   "sliding, it starts at rest in its place and nothing of it is outside (%d to %d)", x0, x1);
	for (i = 0; i < ZY__SLIDES; i++) app->slide[i].since -= ZY_MS_SLIDE_HOLD + 600;
	clear(app);
	zy_font_fit(font, 100, 200, 150, t->text, "A long name of a file.txt", ZY_TO_END, ZY_FIT_SLIDE);
	k = drawn(app, 100, 150, 20, 80);
	OK(ink_span(app, 0, zy_px(app, 150), 640, zy_px(app, 80), &x0, &x1) && x0 >= zy_px(app, 100) - 1 && x1 < zy_px(app, 250),
	   "and after its hold it has moved, still inside (%d to %d)", x0, x1);
	clear(app);
	i = zy_text_fit(app, ZY_TEXT_MENU, 100, 200, 600, t->text, "Short", ZY_FIT_ELLIPSIS);
	OK(i > 0 && zy_text_size(app, ZY_TEXT_MENU, "Short", &k, NULL) && i == k, "zy_text_fit: a line that fits is zy_text's (%d units)", i);
	clear(app);
	i = zy_text_fit(app, ZY_TEXT_MENU, 100, 200, 300, t->text, "A very long name of a game that does not fit", ZY_FIT_ELLIPSIS);
	OK(i > 150 && i <= 300 && ink_span(app, 0, zy_px(app, 190), 640, zy_px(app, 70), &x0, &x1) && x1 < zy_px(app, 400) && x0 >= zy_px(app, 100) - 1,
	   "cut with its sign in a role: %d of 300 units, no ink past the place (%d to %d)", i, x0, x1);
	clear(app);
	i = zy_text_fit(app, ZY_TEXT_MENU, 100, 200, 300, t->text, "A very long name of a game that does not fit", ZY_FIT_SLIDE);
	OK(i == 300 && ink_span(app, 0, zy_px(app, 190), 640, zy_px(app, 70), &x0, &x1) && x1 < zy_px(app, 400) && x0 >= zy_px(app, 100) - 1,
	   "and sliding: the place's width, nothing outside it (%d to %d)", x0, x1);
	OK(zy_text_fit(app, ZY_TEXT_MENU, 0, 0, 0, t->text, "x", 0) == 0 && zy_text_fit(NULL, ZY_TEXT_MENU, 0, 0, 10, t->text, "x", 0) == 0 &&
	   zy_font_fit(NULL, 0, 0, 10, t->text, "x", 1, 0) == 0 && zy_font_fit(font, 0, 0, 0, t->text, "x", 1, 0) == 0,
	   "no place, no app or no font: nothing");

	/* What is still open goes with the app */
	zy_font_close(bold);
	zy_font_close(NULL);
	zy_close(app);

	/* With no system faces: a file still opens, and what it lacks is left out */
	path_in(empty, sizeof empty, scratch, "no-fonts");
	mkdir(empty, 0755);
	setenv("ZY_FONTS", empty, 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(!zy_font_open(app, NULL, 24, 0) && strstr(zy_error(), "ZY_FONTS"), "no system face in ZY_FONTS: %s", zy_error());
	file = zy_font_open(app, "menu.ttf", 24, 0);
	OK(file && zy_font_measure(file, words, ZY_TO_END, &w) && w > 100 && zy_font_measure(file, cjk, ZY_TO_END, &w2) && w2 == 0,
	   "a file of the pack still opens there, and a character no face has is left out");
	zy_close(app);

	/* Faces of the app's own behind the system's. The system's folder here has Lexend alone, so a Japanese
	 * line has no face; one of the pack's files behind it draws the line, a title too, and Latin stays Lexend's */
	path_in(empty, sizeof empty, scratch, "lexend-alone");
	mkdir(empty, 0755);
	for (i = 0; i < 2; i++) {
		static const char *const lexend[] = { "menu.ttf", "title.ttf" };
		unsigned char *bytes;
		FILE *out;

		path_in(path, sizeof path, fonts_dir, lexend[i]);
		bytes = whole_file(path, &n);
		path_in(path, sizeof path, empty, lexend[i]);
		if (bytes && (out = fopen(path, "wb"))) {
			fwrite(bytes, 1, n, out);
			fclose(out);
		}
		free(bytes);
	}
	setenv("ZY_FONTS", empty, 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(zy_text_size(app, ZY_TEXT_MENU, words, &x0, NULL) && x0 > 100 && zy_text_size(app, ZY_TEXT_MENU, cjk, &k, NULL) && k == 0,
	   "zy_text_behind: with Lexend alone a Japanese line has no face (%d units)", k);
	OK(!zy_text_behind(app, "no-such.otf") && *zy_error(), "zy_text_behind: a file that is not there: %s", zy_error());
	OK(!zy_text_behind(app, "OFL.txt") && *zy_error(), "zy_text_behind: a file that is no font: %s", zy_error());
	OK(!zy_text_behind(app, "../fonts/ja-menu.otf") && strstr(zy_error(), ".."), "zy_text_behind: a path with \"..\" is refused");
	OK(zy_text_size(app, ZY_TEXT_MENU, cjk, &k, NULL) && k == 0, "zy_text_behind: a file refused is behind nothing");
	OK(zy_text_behind(app, "ja-menu.otf"), "zy_text_behind: a face of the pack: %s", zy_error());
	OK(zy_text_size(app, ZY_TEXT_MENU, cjk, &k, NULL) && k > 2 * ZY_TYPE_MENU && zy_text(app, ZY_TEXT_MENU, 0, 0, t->text, cjk) == k,
	   "zy_text_behind: the line no system face has is drawn in the app's, a line measured before the call too (%d units)", k);
	OK(zy_text_size(app, ZY_TEXT_TITLE, cjk, &i, NULL) && i > k, "zy_text_behind: a title in it, thicker (%d units)", i);
	OK(zy_text_size(app, ZY_TEXT_MENU, words, &x1, NULL) && x1 == x0, "zy_text_behind: a line Lexend has whole stays Lexend's");
	OK(zy_text_behind(app, "ja-menu.otf") && zy_text_behind(app, "zh-menu.otf") && zy_text_behind(app, "ko-menu.ttf") &&
	   zy_text_behind(app, "ja-title.otf") && !zy_text_behind(app, "zh-title.otf") && strstr(zy_error(), "most"),
	   "zy_text_behind: a file given twice counts once, four are taken and a fifth is refused: %s", zy_error());
	OK(!zy_text_behind(NULL, "ja-menu.otf") && !zy_text_behind(app, NULL), "zy_text_behind: no app and no file are refused");
	zy_close(app);
	setenv("ZY_FONTS", fonts_dir, 1);
	unsetenv("ZY_APP_DIR");
}

static unsigned char *whole_file(const char *path, size_t *n)
{
	FILE *f = fopen(path, "rb");
	unsigned char *bytes = NULL;
	long size = 0;

	*n = 0;
	if (!f) return NULL;
	if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0 && (bytes = malloc((size_t)size)) &&
	    fread(bytes, 1, (size_t)size, f) == (size_t)size)
		*n = (size_t)size;
	fclose(f);
	if (!*n) { free(bytes); bytes = NULL; }
	return bytes;
}

/* The four pictures the checks open: the example's icon, a PNG of 256 x 256,
 * and three of 48 x 32, red at the left and blue at the right */
static const char *const SEEDS[] = { "sdk-check.baseline.jpg", "sdk-check.progressive.jpg", "sdk-check.bmp" };

/* A PNG's first bytes saying a size, and no picture after them */
static size_t png_header(unsigned char *out, unsigned w, unsigned h)
{
	static const unsigned char sign[] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n', 0, 0, 0, 13, 'I', 'H', 'D', 'R' };

	memcpy(out, sign, sizeof sign);
	out[16] = (unsigned char)(w >> 24); out[17] = (unsigned char)(w >> 16); out[18] = (unsigned char)(w >> 8); out[19] = (unsigned char)w;
	out[20] = (unsigned char)(h >> 24); out[21] = (unsigned char)(h >> 16); out[22] = (unsigned char)(h >> 8); out[23] = (unsigned char)h;
	out[24] = 8; out[25] = 2; out[26] = 0; out[27] = 0; out[28] = 0;
	memset(out + 29, 0, 4);
	/* Its pixels' part, empty: a reader looks as far as this for its size */
	memcpy(out + 33, "\0\0\0\0IDAT", 8);
	return 41;
}

static void images(const char *facts_dir, const char *icon, const char *tools, const char *scratch)
{
	unsigned char *bytes, *px, head[64];
	char path[PATH_MAX + 16], app_dir[700];
	zy_image *image, *small;
	const zy_theme *t;
	zy_app *app;
	size_t n, k;
	bool opaque;
	int w = 0, h = 0;

	printf("pictures\n");
	snprintf(app_dir, sizeof app_dir, "%s", tools);
	setenv("ZY_APP_DIR", app_dir, 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	t = zy_theme_of(app);
	bytes = whole_file(icon, &n);
	image = bytes ? zy_image_open(app, bytes, n, 0) : NULL;
	OK(image && zy_image_size(image, &w, &h) && w == 256 && h == 256, "a PNG opens as large as it is: %d x %d", w, h);
	small = bytes ? zy_image_open(app, bytes, n, 64) : NULL;
	OK(small && zy_image_size(small, &w, &h) && w == 64 && h == 64, "and with no side over 64 pixels: %d x %d", w, h);
	px = bytes ? zy__image_pixels(bytes, n, 64, &w, &h, &opaque) : NULL;
	OK(px && opaque && px[0] == 18 && px[1] == 22 && px[2] == 38 && px[3] == 255,
	   "made smaller, its plate's corner keeps its color: each pixel is the mean of its box");
	free(px);
	clear(app);
	zy_image_draw(image, 100, 100, 320, 320, ZY_IMAGE_NEAREST);
	OK(drawn(app, 100, 100, 320, 320) == (zy_px(app, 420) - zy_px(app, 100)) * (zy_px(app, 420) - zy_px(app, 100)) &&
	   drawn(app, 90, 90, 8, 340) == 0 && drawn(app, 424, 90, 8, 340) == 0,
	   "drawn, it fills its box and nothing else");
	clear(app);
	zy_image_draw(small, 100, 100, 320, 320, ZY_IMAGE_SMOOTH);
	zy_image_draw(small, 100, 100, 0, 320, 0);
	zy_image_draw(NULL, 0, 0, 10, 10, 0);
	OK(drawn(app, 100, 100, 320, 320) > 0 && !zy_image_size(NULL, &w, &h) && w == 0 && h == 0, "smooth too; no picture draws nothing and has no size");
	free(bytes);
	for (k = 0; k < sizeof SEEDS / sizeof SEEDS[0]; k++) {
		zy_image *file;
		int pw = 0, ph = 0;

		path_in(path, sizeof path, tools, SEEDS[k]);
		bytes = whole_file(path, &n);
		px = bytes ? zy__image_pixels(bytes, n, 0, &w, &h, &opaque) : NULL;
		OK(px && w == 48 && h == 32 && opaque && px[4 * (2 * 48 + 4)] > 170 && px[4 * (2 * 48 + 4) + 2] < 80 &&
		   px[4 * (2 * 48 + 44)] < 80 && px[4 * (2 * 48 + 44) + 2] > 170,
		   "%s: 48 x 32, red at its left and blue at its right", SEEDS[k]);
		free(px);
		px = bytes ? zy__image_pixels(bytes, n, 16, &w, &h, NULL) : NULL;
		OK(px && w == 16 && h == 11 && px[4 * 16 + 4] > 170 && px[4 * 16 + 4 * 14 + 2] > 170, "with no side over 16: %d x %d, the same colors", w, h);
		free(px);
		file = zy_image_open_file(app, SEEDS[k], 0);
		OK(file && zy_image_size(file, &w, &h) && w == 48 && h == 32 && zy_image_probe(app, SEEDS[k], &pw, &ph) && pw == 48 && ph == 32,
		   "from its file in the pack, and its header alone says %d x %d", pw, ph);
		zy_image_close(file);
		pw = ph = 7;
		OK(bytes && zy_image_probe_bytes(app, bytes, n, &pw, &ph) && pw == 48 && ph == 32 && zy_image_probe_bytes(app, bytes, n, NULL, NULL) &&
		   !zy_image_probe_bytes(app, bytes, 9, &pw, &ph) && pw == 0 && ph == 0,
		   "and so does the header of its bytes in memory, and nine bytes of it are no picture");
		/* Cut short anywhere: an answer, never a crash */
		{
			size_t cut, opened = 0;

			for (cut = 0; bytes && cut < n; cut += 7) {
				px = zy__image_pixels(bytes, cut, 0, &w, &h, NULL);
				if (px) opened++;
				free(px);
			}
			OK(bytes && opened < n / 7, "cut short at each seventh byte: refused %zu times of %zu, with a reason", n / 7 + 1 - opened, n / 7 + 1);
		}
		free(bytes);
	}
	OK(!zy_image_open(app, "not a picture at all, only words", 32, 0) && strstr(zy_error(), "not a PNG"), "bytes that are no picture: %s", zy_error());
	OK(!zy_image_open(app, NULL, 10, 0) && !zy_image_open(app, "x", 0, 0) && !zy_image_open(NULL, "x", 1, 0), "no bytes, or no app: no picture");
	OK(!zy_image_probe_bytes(app, "not a picture at all, only words", 32, &w, &h) && w == 0 && h == 0 && strstr(zy_error(), "not a PNG") &&
	   !zy_image_probe_bytes(app, NULL, 10, &w, &h) && !zy_image_probe_bytes(app, "x", 0, &w, &h) && !zy_image_probe_bytes(NULL, "x", 1, &w, &h),
	   "bytes that are no picture, no bytes or no app have no size either: %s", zy_error());
	n = png_header(head, 9000, 10);
	if (realpath(scratch, path)) {
		FILE *wide;

		snprintf(path + strlen(path), sizeof path - strlen(path), "/wide.png");
		if ((wide = fopen(path, "wb"))) {
			fwrite(head, 1, n, wide);
			fclose(wide);
		}
		OK(!zy_image_probe_bytes(app, head, n, &w, &h) && w == 0 && h == 0 && !zy_image_probe(app, path, &w, &h) && w == 0 && h == 0,
		   "a header that says 9000 pixels wide has no size, from bytes as from a file: over what is opened at all");
	}
	n = png_header(head, 64, 48);
	OK(zy_image_probe_bytes(app, head, n, &w, &h) && w == 64 && h == 48, "a header alone is enough for a size: %d x %d", w, h);
	n = png_header(head, 9000, 10);
	OK(!zy_image_open(app, head, n, 0) && strstr(zy_error(), "8192"), "a header that says 9000 pixels wide is refused before anything is decoded: %s", zy_error());
	n = png_header(head, 8192, 8000);
	OK(!zy_image_open(app, head, n, 0) && strstr(zy_error(), "megapixels"), "and one of 8192 x 8000: %s", zy_error());
	n = png_header(head, 64, 64);
	OK(!zy_image_open(app, head, n, 0) && strstr(zy_error(), "damaged"), "a header with no picture after it: %s", zy_error());
	OK(!zy_image_open_file(app, "no-such.png", 0) && !zy_image_open_file(app, "../x.png", 0) && !zy_image_probe(app, "no-such.png", &w, &h) &&
	   w == 0 && h == 0 && !zy_image_probe(app, "sdk-check.sh", &w, &h),
	   "a file that is not there, a path with \"..\" and a file that is no picture: none opens, and none has a size");
	/* A header that says 1 x 1 over data that inflates to 200 MB (the
	 * script made it): refused, with the decoder's memory held to what a
	 * picture of 1 x 1 can need */
	if (realpath(scratch, path)) {
		size_t allowed = 0, peak = 0, held = 1;

		snprintf(path + strlen(path), sizeof path - strlen(path), "/bomb.png");
		OK(zy_image_probe(app, path, &w, &h) && w == 1 && h == 1 && !zy_image_open_file(app, path, 0) && strstr(zy_error(), "more memory"),
		   "a PNG that says 1 x 1 and inflates to 200 MB is refused: %s", zy_error());
		zy__image_memory(&allowed, &peak, &held);
		OK(peak <= allowed && allowed < 8u * 1024 * 1024 && held == 0,
		   "and the decoder held %zu KB for it at the most, of the %zu KB its header allows, and holds none now", peak / 1024, allowed / 1024);
	} else {
		OK(false, "no path to %s", scratch);
	}
	(void)t;
	/* small is still open: it goes with the app */
	zy_image_close(image);
	zy_close(app);
	unsetenv("ZY_APP_DIR");
}

static void press(SDL_Scancode sc)
{
	key(sc, true);
	key(sc, false);
}

static void presses(SDL_Scancode sc, int n)
{
	while (n-- > 0) press(sc);
}

static void keyboard(const char *facts_dir, const char *scratch)
{
	/* `head`: a row of pixels in the panel's heading band, over its words.
	 * On the square screen the keyboard is in the system's canvas, 1024
	 * units across the 720 pixels, and in the screen's middle: its panel's
	 * top is 196 of those units down */
	static const struct { const char *facts, *theme, *what; int w, h; unsigned surface; int head; } SHOT[] = {
		{ "pixel2.txt", "light", "4:3, light", 640, 480, ZY_LIGHT_SURFACE, 69 },
		{ "pixel2.txt", "dark", "4:3, dark", 640, 480, ZY_DARK_SURFACE, 69 },
		{ "smartpro.txt", "light", "16:9, light", 1280, 720, ZY_LIGHT_SURFACE, 103 },
		{ "smartpro.txt", "dark", "16:9, dark", 1280, 720, ZY_DARK_SURFACE, 103 },
		{ "r36splus.txt", "light", "1:1, light", 720, 720, ZY_LIGHT_SURFACE, 148 },
		{ "r36splus.txt", "dark", "1:1, dark", 720, 720, ZY_DARK_SURFACE, 148 },
	};
	char text[32] = "kept", shot[700], env[800];
	zy_typing ty = { .heading = "Your Name", .text = text, .room = sizeof text };
	struct sigaction sa, was;
	zy_app *app;
	zy_event ev;
	size_t i;

	printf("the keyboard\n");
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	clear(app);
	zy_text(app, ZY_TEXT_TITLE, 24, 24, zy_theme_of(app)->text, "Under the keyboard");
	/* It opens on q. h is a row down and five keys right; i a row up and two more */
	press(SDL_SCANCODE_DOWN);
	presses(SDL_SCANCODE_RIGHT, 5);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_UP);
	presses(SDL_SCANCODE_RIGHT, 2);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &ty) && strcmp(text, "hi") == 0, "the d-pad and A type a word, and START is done: \"%s\"", text);
	while (zy_poll(app, &ev)) {}
	OK(drawn(app, 24, 24, 400, 60) > 0 && drawn(app, 0, 300, 1024, 300) == 0, "and the renderer holds the app's frame again, with no panel on it");
	ty.start = text;
	press(SDL_SCANCODE_Z);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &ty) && strcmp(text, "hq") == 0, "opened on a text, B deletes its last letter and A types after it: \"%s\"", text);
	while (zy_poll(app, &ev)) {}
	press(SDL_SCANCODE_Q);
	press(SDL_SCANCODE_Q);
	press(SDL_SCANCODE_S);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_S);
	press(SDL_SCANCODE_W);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &ty) && strcmp(text, "Qhqq") == 0,
	   "L1 walks the place back, X is the capitals and X again the letters, R1 walks on: \"%s\"", text);
	while (zy_poll(app, &ev)) {}
	press(SDL_SCANCODE_A);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_A);
	press(SDL_SCANCODE_LEFT);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &ty) && strcmp(text, "Qhqq!p") == 0, "Y is the symbols and back, and Left from the first key goes round to the last: \"%s\"", text);
	while (zy_poll(app, &ev)) {}
	/* Up from the letters' first row is the digits; up again the action
	 * row, on the key under where the cursor was: shift. Right twice is
	 * space, and right twice more is done */
	presses(SDL_SCANCODE_UP, 2);
	presses(SDL_SCANCODE_RIGHT, 2);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RIGHT);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RIGHT);
	press(SDL_SCANCODE_X);
	OK(zy_type(app, &ty) && strcmp(text, "Qhqq!p") == 0,
	   "the action row is reached round the top: its space types one, its delete takes it back, its done is done: \"%s\"", text);
	while (zy_poll(app, &ev)) {}

	/* Leaving without the text */
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RSHIFT);
	OK(!zy_type(app, &ty) && strcmp(text, "Qhqq!p") == 0, "SELECT leaves, and the text is as it was");
	while (zy_poll(app, &ev)) {}
	ty.start = NULL;
	press(SDL_SCANCODE_Z);
	OK(!zy_type(app, &ty) && strcmp(text, "Qhqq!p") == 0, "B on an empty field leaves too");
	while (zy_poll(app, &ev)) {}
	raise(SIGUSR1);
	OK(!zy_type(app, &ty) && next_is(app, ZY_EV_PAUSE, ZY_A), "a pause while it is open ends it, and ZY_EV_PAUSE is the app's next event");
	while (zy_poll(app, &ev)) {}
	press(SDL_SCANCODE_X);
	raise(SIGTERM);
	OK(!zy_type(app, &ty) && strcmp(text, "Qhqq!p") == 0 && next_is(app, ZY_EV_QUIT, ZY_A), "and so does being told to leave: ZY_EV_QUIT is next, and no text is given");
	while (zy_poll(app, &ev)) {}

	/* A name: the capitals for its first letter, and no sign a card refuses */
	ty.flags = ZY_TYPE_NAME;
	ty.start = "a/b:c\x01" "d";
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &ty) && strcmp(text, "abcd") == 0, "a name opens without the signs no card takes and without control characters: \"%s\"", text);
	while (zy_poll(app, &ev)) {}
	ty.start = NULL;
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_X);
	/* The symbols' third row, ninth key, is "/" */
	press(SDL_SCANCODE_A);
	press(SDL_SCANCODE_DOWN);
	presses(SDL_SCANCODE_RIGHT, 8);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RIGHT);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &ty) && strcmp(text, "Qq~") == 0, "an empty name opens on the capitals for one letter, and \"/\" types nothing in it: \"%s\"", text);
	while (zy_poll(app, &ev)) {}

	/* The app's own refused characters, the most characters, the suffix */
	ty.flags = 0;
	ty.refuse = "qw";
	ty.most = 3;
	ty.suffix = ".txt";
	ty.start = "aqbwcde";
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RIGHT);
	press(SDL_SCANCODE_X);
	presses(SDL_SCANCODE_Z, 1);
	presses(SDL_SCANCODE_RIGHT, 1);
	presses(SDL_SCANCODE_X, 3);
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &ty) && strcmp(text, "abe") == 0,
	   "characters the app refuses are left out of the start and not typed, no more than the most is kept or typed, and the "
	   "suffix is not in the text: \"%s\"", text);
	while (zy_poll(app, &ev)) {}
	ty.refuse = NULL;
	ty.most = 0;
	ty.suffix = NULL;
	ty.start = "caf\xC3\xA9";
	press(SDL_SCANCODE_Z);
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &ty) && strcmp(text, "caf") == 0, "a letter of two bytes in the start is deleted whole: \"%s\"", text);
	while (zy_poll(app, &ev)) {}
	{
		char two[2] = "x", four[4] = "";
		zy_typing tiny = { .heading = "T", .text = four, .room = sizeof four };

		presses(SDL_SCANCODE_X, 6);
		press(SDL_SCANCODE_RETURN);
		OK(zy_type(app, &tiny) && strcmp(four, "qqq") == 0, "no more is typed than the text has room for: \"%s\" in 4 bytes", four);
		while (zy_poll(app, &ev)) {}
		tiny.text = two;
		tiny.room = 1;
		OK(!zy_type(app, &tiny) && *zy_error() && !zy_type(app, NULL) && !zy_type(NULL, &ty), "no room, no zy_typing or no app: false, in words: %s", zy_error());
	}
	zy_close(app);

	/* Its picture on two shapes of screen in both themes: open with nobody
	 * pressing until its frame is shown, then told to leave */
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = 0;
	sa.sa_handler = on_alarm;
	for (i = 0; i < sizeof SHOT / sizeof SHOT[0]; i++) {
		Uint32 at = 0;
		zy_typing pic = { .heading = "Rename", .text = text, .room = sizeof text, .start = "Zyper", .flags = ZY_TYPE_NAME, .suffix = ".sav" };

		snprintf(shot, sizeof shot, "%s/keyboard-%s-%.*s.bmp", scratch, SHOT[i].theme, (int)strcspn(SHOT[i].facts, "."), SHOT[i].facts);
		unlink(shot);
		snprintf(env, sizeof env, "%s:%d", shot, ASK_FRAME);
		setenv("ZY_SHOT", env, 1);
		setenv("ZY_THEME", SHOT[i].theme, 1);
		setenv("ZY_BATTERY", "82", 1);
		setenv("ZY_TIME", "10:08", 1);
		if (!(app = open_as(facts_dir, SHOT[i].facts))) { OK(false, "zy_open: %s", zy_error()); continue; }
		clear(app);
		zy_statusbar(app);
		zy_text(app, ZY_TEXT_TITLE, ZY_MARGIN, 120, zy_theme_of(app)->text, "Under the keyboard");
		press(SDL_SCANCODE_DOWN);
		presses(SDL_SCANCODE_RIGHT, 4);
		asking = app;
		sigaction(SIGALRM, &sa, &was);
		ualarm(20000, 0);
		zy_type(app, &pic);
		ualarm(0, 0);
		sigaction(SIGALRM, &was, NULL);
		asking = NULL;
		while (zy_poll(app, &ev)) {}
		OK(picture_ok(shot, SHOT[i].w, SHOT[i].h, SHOT[i].w / 2, SHOT[i].head, &at) && at == SHOT[i].surface,
		   "its picture, %s: %d x %d, the panel's surface under its heading (%06x)", SHOT[i].what, SHOT[i].w, SHOT[i].h, (unsigned)at);
		if (SHOT[i].w == SHOT[i].h) {
			/* The whole keyboard at the system's canvas's unit, never keys
			 * squeezed to the screen: a panel 904 of 1024 units wide, so 42
			 * pixels of the 720 at each side of it are the screen under it */
			Uint32 out = 0, in = 0, far = 0;

			OK(picture_ok(shot, SHOT[i].w, SHOT[i].h, 20, SHOT[i].head, &out) && out != SHOT[i].surface &&
			   picture_ok(shot, SHOT[i].w, SHOT[i].h, 50, SHOT[i].head, &in) && in == SHOT[i].surface &&
			   picture_ok(shot, SHOT[i].w, SHOT[i].h, SHOT[i].w - 50, SHOT[i].head, &far) && far == SHOT[i].surface,
			   "and on that screen it is the system's keyboard whole, in the system's canvas: its panel from pixel 42 to 678 (%06x outside, %06x and %06x inside)",
			   (unsigned)out, (unsigned)in, (unsigned)far);
		}
		zy_close(app);
	}
	unsetenv("ZY_SHOT");
	unsetenv("ZY_THEME");
	unsetenv("ZY_BATTERY");
	unsetenv("ZY_TIME");
}

static void supply(const char *root, const char *name, const char *file, const char *text)
{
	char dir[700], path[800];

	snprintf(dir, sizeof dir, "%s/%s", root, name);
	mkdir(root, 0755);
	mkdir(dir, 0755);
	snprintf(path, sizeof path, "%s/%s", dir, file);
	write_file(path, text);
}

static void status(const char *facts_dir, const char *scratch)
{
	static const struct { const char *facts, *theme, *battery, *what; int w, h; } SHOT[] = {
		{ "pixel2.txt", "light", "82", "4:3, light", 640, 480 },
		{ "pixel2.txt", "dark", "37+", "4:3, dark, on a charger", 640, 480 },
		{ "smartpro.txt", "light", "100", "16:9, light", 1280, 720 },
		{ "smartpro.txt", "dark", "8", "16:9, dark, low", 1280, 720 },
	};
	char root[600], none[600], text[16] = "x", shot[700], env[800];
	bool charging = true;
	int percent = 7;
	zy_app *app;
	size_t i;

	printf("the battery and the clock\n");
	path_in(root, sizeof root, scratch, "supplies");
	path_in(none, sizeof none, scratch, "no-supplies");
	supply(root, "zz-battery", "type", "Battery\n");
	supply(root, "zz-battery", "capacity", "64\n");
	supply(root, "zz-battery", "status", "Discharging\n");
	supply(root, "pad", "type", "Battery\n");
	supply(root, "pad", "scope", "Device\n");
	supply(root, "pad", "capacity", "11\n");
	supply(root, "usb", "type", "USB\n");
	supply(root, "usb", "online", "0\n");
	OK(zy__battery_read(root, "", &percent, &charging) && percent == 64 && !charging,
	   "the first battery of the handheld's own under the supplies' folder, past a controller's: 64%%, no charger");
	supply(root, "bat0", "type", "Battery\n");
	supply(root, "bat0", "capacity", "250\n");
	supply(root, "bat0", "status", "Charging\n");
	OK(zy__battery_read(root, "", &percent, &charging) && percent == 100 && charging, "the first by name, its charge held to 100, charging as it says");
	OK(zy__battery_read(root, "zz-battery", &percent, &charging) && percent == 64 && !charging, "the one the facts name, where they name one");
	OK(zy__battery_read(root, "no-such", &percent, &charging) && percent == 100, "a name that is not there: the first again");
	supply(root, "usb", "online", "1\n");
	OK(zy__battery_read(root, "zz-battery", &percent, &charging) && percent == 64 && charging,
	   "a charger that is in, on a battery that does not say so: charging");
	OK(!zy__battery_read(none, "", &percent, &charging) && percent == 0 && !charging, "no such folder: no battery");
	zy__clock_text(22, 8, false, text, sizeof text);
	OK(strcmp(text, "22:08") == 0, "22:08 on a 24-hour clock");
	zy__clock_text(9, 5, false, text, sizeof text);
	OK(strcmp(text, "09:05") == 0, "09:05, with its 0");
	zy__clock_text(22, 8, true, text, sizeof text);
	OK(strcmp(text, "10:08") == 0, "10:08 on a 12-hour one, with no AM or PM");
	zy__clock_text(0, 30, true, text, sizeof text);
	OK(strcmp(text, "12:30") == 0, "and half past midnight is 12:30");

	unsetenv("ZY_BATTERY");
	unsetenv("ZY_TIME");
	unsetenv("ZY_CLOCK");
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	percent = 7;
	charging = true;
	{
		/* What this computer's own kernel says: most have no battery, and
		 * one that has (a laptop on Linux) is read as a handheld is */
		int own = 0;
		bool on = false;
		const bool has = zy__battery_read("/sys/class/power_supply", app->facts.battery, &own, &on);
		const bool said = zy_battery(app, &percent, &charging);

		OK(said == has && percent >= own - 1 && percent <= own + 1 && (has || !charging) && !zy_battery(NULL, &percent, NULL),
		   "%s", has ? "this computer has a battery, and zy_battery says what the kernel says of it"
		             : "a computer has no battery: zy_battery says none");
	}
	OK(zy_clock(app, text, sizeof text) && strlen(text) == 5 && text[2] == ':', "the time of day now, on a 24-hour clock: %s", text);
	setenv("ZY_TIME", "15:07", 1);
	setenv("ZY_CLOCK", "12", 1);
	OK(zy_clock(app, text, sizeof text) && strcmp(text, "3:07") == 0 && !zy_clock(app, NULL, 0) && !zy_clock(NULL, text, sizeof text) && !*text,
	   "ZY_CLOCK=12 writes it the player's way: 3:07");
	unsetenv("ZY_CLOCK");
	clear(app);
	/* Read as on a handheld with none, whatever this computer has */
	app->batt_there = false;
	app->batt_read = true;
	app->batt_ms = zy__ms(app);
	zy_statusbar(app);
	OK(drawn(app, ZY_MARGIN, 44, 120, 40) > 0 && drawn(app, 1024 - ZY_MARGIN - 120, 40, 120, 48) == 0 && drawn(app, 0, 96, 1024, 600) == 0,
	   "the status bar with no battery: the clock at the top left and nothing else");
	zy_close(app);
	setenv("ZY_BATTERY", "82+", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(zy_battery(app, &percent, &charging) && percent == 82 && charging && zy_battery(app, NULL, NULL), "ZY_BATTERY=82+ stands in for one on a charger");
	clear(app);
	zy_statusbar(app);
	OK(drawn(app, ZY_MARGIN, 44, 120, 40) > 0 && drawn(app, 1024 - ZY_MARGIN - 80, 46, 80, 36) > 0 &&
	   drawn(app, 1024 - ZY_MARGIN + 2, 0, ZY_MARGIN - 2, 120) == 0 && drawn(app, 0, 0, ZY_MARGIN - 2, 120) == 0 &&
	   drawn(app, 0, 96, 1024, 600) == 0 && drawn(app, 300, 0, 400, 96) == 0,
	   "the status bar: the clock from the left margin, the battery to the right one, and the row between them clear");
	zy_statusbar(NULL);
	zy_close(app);

	for (i = 0; i < sizeof SHOT / sizeof SHOT[0]; i++) {
		snprintf(shot, sizeof shot, "%s/status-%s-%.*s.bmp", scratch, SHOT[i].theme, (int)strcspn(SHOT[i].facts, "."), SHOT[i].facts);
		unlink(shot);
		snprintf(env, sizeof env, "%s:1", shot);
		setenv("ZY_SHOT", env, 1);
		setenv("ZY_THEME", SHOT[i].theme, 1);
		setenv("ZY_BATTERY", SHOT[i].battery, 1);
		setenv("ZY_TIME", "10:08", 1);
		if (!(app = open_as(facts_dir, SHOT[i].facts))) { OK(false, "zy_open: %s", zy_error()); continue; }
		clear(app);
		zy_statusbar(app);
		zy_text(app, ZY_TEXT_TITLE, ZY_MARGIN, 220, zy_theme_of(app)->text, "The status bar");
		zy_text_box(app, ZY_TEXT_META, ZY_MARGIN, 300, zy_screen_of(app)->units_w - 2 * ZY_MARGIN, ZY_TEXT_LEFT,
		            zy_theme_of(app)->text_soft, "The clock and the battery, where the system has them, and a pop-up line under them.");
		zy_popup(app, "Copied");
		app->popup_ms -= ZY_MS_QUICK;
		zy_present(app);
		OK(picture_ok(shot, SHOT[i].w, SHOT[i].h, 0, 0, NULL), "its picture, %s: %d x %d (%s)", SHOT[i].what, SHOT[i].w, SHOT[i].h, shot);
		zy_close(app);
	}
	unsetenv("ZY_SHOT");
	unsetenv("ZY_THEME");
	unsetenv("ZY_BATTERY");
	unsetenv("ZY_TIME");
}

static void motor_list_sound(const char *facts_dir, const char *sounds, const char *scratch)
{
	zy_scroll list = { .count = 10, .rows = 4 };
	zy_event down = { .type = ZY_EV_DOWN, .button = ZY_DOWN }, up = { .type = ZY_EV_DOWN, .button = ZY_UP };
	zy_event page = { .type = ZY_EV_DOWN, .button = ZY_R1 }, back = { .type = ZY_EV_DOWN, .button = ZY_L1 };
	zy_event other = { .type = ZY_EV_DOWN, .button = ZY_A };
	short mix[512];
	char path[700];
	zy_app *app;
	zy_event ev;
	int i, loud = 0;

	printf("the motor\n");
	unsetenv("ZY_ALLOWED");
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(zy_has(app, ZY_HAS_RUMBLE) && !zy_allowed(app, "rumble") && !zy_rumble(app, 1, 100),
	   "a handheld with a motor, an app the player did not allow it: zy_rumble does nothing and says false");
	zy_close(app);
	setenv("ZY_ALLOWED", "rumble", 1);
	if (!(app = open_as(facts_dir, "r36s.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(zy_allowed(app, "rumble") && !zy_has(app, ZY_HAS_RUMBLE) && !zy_rumble(app, 1, 100), "allowed, on a handheld with no motor: false");
	zy_close(app);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(!zy_rumble(app, 1, 100) && !zy_rumble(app, 0, 100) && !zy_rumble(app, 1, 0) && !zy_rumble(NULL, 1, 100) && !app->rumble.on,
	   "allowed, with a motor in the facts and no pad to run it on (this computer): false, and nothing left running");
	setenv("ZY_RUMBLE_LEVEL", "0", 1);
	OK(!zy_rumble(app, 1, 100), "and with the player's level at Off");
	unsetenv("ZY_RUMBLE_LEVEL");
	zy_close(app);

	/* The system's pipe (ZY_RUMBLE): what the library writes into it, read
	 * here as portkeys reads it and handed to portkeys's own rules */
	{
		unsigned char got[64];
		pk_rumble sys;
		pk_rumble_act act;
		ssize_t n;
		int rd, i, full = 0;

		printf("the motor, run by the system\n");
		OK(ZY__PAUSED_MARK == ZYRUN_PAUSED_MARK && ZY__PAUSED_MARK != ZY__RUMBLE_MARK,
		   "\"the pause is taken\" has one mark for the library and for the system, and it is not a wish's");
		OK(ZY__RUMBLE_RECORD == ZYRUN_RUMBLE_RECORD && ZY__RUMBLE_MARK == ZYRUN_RUMBLE_MARK &&
		   ZY__RUMBLE_MS_MOST == ZYRUN_RUMBLE_MS_MOST,
		   "a wish's record is one thing to the library and to the system: %d bytes, the mark, %d ms at the most",
		   ZY__RUMBLE_RECORD, ZY__RUMBLE_MS_MOST);
		snprintf(path, sizeof path, "%s/rumble-ask", scratch);
		unlink(path);
		if (mkfifo(path, 0600) != 0) { OK(false, "a pipe in %s: %s", scratch, strerror(errno)); return; }
		setenv("ZY_RUMBLE", path, 1);
		if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
		OK(!zy_rumble(app, 1, 100) && app->rumble.pipe < 0 && !app->rumble.on,
		   "the system's pipe with nobody reading it: false, nothing held to be running");
		rd = open(path, O_RDONLY | O_NONBLOCK);
		pk_rumble_init(&sys, 0);
		OK(rd >= 0 && zy_rumble(app, 0.5f, 250) && app->rumble.on && (n = read(rd, got, sizeof got)) == 4 &&
		   got[0] == 0x5a && got[1] == 50 && got[2] == 250 && got[3] == 0,
		   "with its reader there: true, and one record in the pipe, the mark, 50, 250 ms");
		pk_rumble_read(&sys, got, 4, 0);
		act = pk_rumble_step(&sys, 0, 65);
		OK(act.what == PK_RUMBLE_RUN && act.pct == 32 && act.ms == 250,
		   "which the system's reader takes for a run of 250 ms, at the wish times the level it read itself");
		setenv("ZY_RUMBLE_LEVEL", "0", 1);
		OK(zy_rumble(app, 2.0f, 60000) && read(rd, got, sizeof got) == 4 && got[1] == 100 && got[2] == 0x88 &&
		   got[3] == 0x13,
		   "over 1 and over 5 s are 100 and 5 s; the level the app was told (Off here) is not the library's to "
		   "go by: the system's own counts");
		unsetenv("ZY_RUMBLE_LEVEL");
		pk_rumble_read(&sys, got, 4, 100);
		act = pk_rumble_step(&sys, 100, 0);
		OK(act.what == PK_RUMBLE_STOP, "and with Rumble Off in the system's settings that wish stops the motor");
		OK(zy_rumble(app, 0.001f, 30) && read(rd, got, sizeof got) == 4 && got[1] == 1 && got[2] == 30,
		   "a strength above nothing is never written as nothing");
		OK(!zy_rumble(app, 0, 100) && !app->rumble.on && read(rd, got, sizeof got) == 4 && got[0] == 0x5a &&
		   got[1] == 0 && got[2] == 0 && got[3] == 0,
		   "a strength of 0 is a stop: false, and a wish of nothing in the pipe");
		OK(!zy_rumble(app, 1, 0) && read(rd, got, sizeof got) < 0, "and with nothing running it writes nothing");
		OK(zy_rumble(app, 1, 4000) && read(rd, got, sizeof got) == 4, "a run again");
		zy__rumble_stop(app);
		OK(!app->rumble.on && read(rd, got, sizeof got) == 4 && got[1] == 0 && got[2] == 0,
		   "the app paused or told to leave: its library writes the stop at once");
		/* The system not coming to the pipe: it fills, and then no wish is taken */
		for (i = 0; i < 200000 && zy_rumble(app, 1, 100); i++) full++;
		OK(i < 200000 && full >= 1024 && !zy_rumble(app, 1, 100),
		   "a pipe the system has not come to fills (%d wishes here), and then zy_rumble is false: never a wait", full);
		while ((n = read(rd, got, sizeof got)) > 0) {
			if (n % 4) break;
		}
		OK(n < 0 && zy_rumble(app, 1, 100) && read(rd, got, sizeof got) == 4, "read empty, it takes wishes again, whole");
		/* Its reader gone: no signal ends the app */
		close(rd);
		OK(!zy_rumble(app, 1, 100) && app->rumble.pipe < 0 && !zy_rumble(app, 1, 100),
		   "the pipe's reader gone: false, and the app is not ended by the write (no SIGPIPE reaches it)");
		rd = open(path, O_RDONLY | O_NONBLOCK);
		OK(rd >= 0 && zy_rumble(app, 1, 100) && read(rd, got, sizeof got) == 4,
		   "a reader there again: the pipe is opened anew at the next wish");
		zy_close(app);
		OK(read(rd, got, sizeof got) == 4 && got[1] == 0 && read(rd, got, sizeof got) == 0,
		   "zy_close: the stop, and the pipe closed (its reader finds its end)");
		close(rd);
		unlink(path);
		unsetenv("ZY_RUMBLE");
	}
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }

	printf("a list's cursor\n");
	OK(zy_scroll_press(app, &list, &down) && list.cursor == 1 && list.top == 0 && !zy_scroll_press(app, &list, &other),
	   "Down moves a row, and a button that is no move does nothing");
	for (i = 0; i < 5; i++) zy_scroll_press(app, &list, &down);
	OK(list.cursor == 6 && list.top == 3, "the window follows the cursor: row 6 with rows 3 to 6 in view");
	for (i = 0; i < 3; i++) zy_scroll_press(app, &list, &down);
	OK(list.cursor == 9 && zy_scroll_press(app, &list, &down) && list.cursor == 0 && list.top == 0, "a press on the last row goes round to the first");
	OK(zy_scroll_press(app, &list, &up) && list.cursor == 9 && list.top == 6, "and Up on the first to the last");
	list.cursor = 0;
	OK(zy_scroll_press(app, &list, &page) && list.cursor == 4 && zy_scroll_press(app, &list, &page) && list.cursor == 8 &&
	   zy_scroll_press(app, &list, &page) && list.cursor == 9 && zy_scroll_press(app, &list, &page) && list.cursor == 0 &&
	   zy_scroll_press(app, &list, &back) && list.cursor == 9,
	   "R1 and L1 go a window at a time, to the end where less is left, and round from the end");
	/* Held: it repeats after its wait, and stops at the end */
	list.cursor = 7;
	key(SDL_SCANCODE_DOWN, true);
	while (zy_poll(app, &ev)) zy_scroll_press(app, &list, &ev);
	OK(list.cursor == 8 && !zy_scroll_hold(app, &list) && list.cursor == 8, "a direction just pressed has not repeated yet");
	SDL_Delay(330);
	OK(zy_scroll_hold(app, &list) && list.cursor == 9, "held a third of a second, it repeats");
	SDL_Delay(120);
	OK(!zy_scroll_hold(app, &list) && list.cursor == 9, "and stops at the list's end while it is held");
	key(SDL_SCANCODE_DOWN, false);
	while (zy_poll(app, &ev)) zy_scroll_press(app, &list, &ev);
	SDL_Delay(100);
	OK(!zy_scroll_hold(app, &list) && list.held == 0, "let go, it is held no more");
	list.count = 3;
	OK(zy_scroll_hold(app, &list) && list.cursor == 2 && list.top == 0 && !zy_scroll_hold(NULL, &list) && !zy_scroll_press(app, NULL, &down),
	   "a list that got shorter has its cursor back inside it");

	printf("staying awake, and the pop-up line\n");
	zy_keep_awake(app, true);
	OK(app->awake, "zy_keep_awake keeps the wish");
	zy_keep_awake(app, false);
	zy_keep_awake(NULL, true);
	OK(!app->awake, "and its end");
	clear(app);
	zy_present(app);
	OK(drawn(app, 0, 0, 1024, 768) == 0, "with no pop-up, zy_present draws nothing of its own");
	zy_popup(app, "Copied");
	app->popup_ms -= ZY_MS_QUICK;
	clear(app);
	zy_present(app);
	OK(drawn(app, 400, 96, 224, 72) > 0 && drawn(app, 0, 0, 1024, 90) == 0 && drawn(app, 0, 180, 1024, 500) == 0 &&
	   drawn(app, 0, 96, 300, 72) == 0, "a pop-up line is drawn by zy_present: a pill at the top's middle, under the header");
	zy_popup(app, "The first of two lines of a pop-up that is too long for one line of the screen it is on");
	app->popup_ms -= ZY_MS_QUICK;
	clear(app);
	zy_present(app);
	OK(drawn(app, 100, 96 + 72, 824, 30) > 0 && drawn(app, 0, 96 + 120, 1024, 400) == 0, "a longer one stands on two lines");
	app->popup_ms -= ZY_MS_HOLD_LONG + ZY_MS_FADE_OUT;
	clear(app);
	zy_present(app);
	OK(drawn(app, 0, 0, 1024, 768) == 0 && !app->popup[0], "and after its hold and its fade it is gone");
	zy_popup(app, "Gone");
	zy_popup(app, NULL);
	zy_popup(NULL, "x");
	clear(app);
	zy_present(app);
	OK(drawn(app, 0, 0, 1024, 768) == 0, "NULL takes one away");

	printf("the system's sounds\n");
	unsetenv("ZY_SOUNDS");
	unsetenv("ZY_SOUND_LEVEL");
	zy_sound(app, ZY_SOUND_MOVE);
	OK(zy__sound_state() == 3 && zy__sound_mix(mix, 256) == 0, "with no ZY_SOUNDS there are none, and no output is opened");
	zy_close(app);
	path_in(path, sizeof path, scratch, "no-sounds");
	setenv("ZY_SOUNDS", path, 1);
	setenv("ZY_SOUND_LEVEL", "80", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	zy_sound(app, ZY_SOUND_MOVE);
	for (i = 0; i < 200 && zy__sound_state() == 1; i++) SDL_Delay(10);
	OK(zy__sound_state() == 3, "a folder with no sounds in it: none, said once, and the app goes on");
	zy_close(app);
	setenv("ZY_SOUNDS", sounds, 1);
	setenv("ZY_SOUND_LEVEL", "0", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	zy_sound(app, ZY_SOUND_MOVE);
	OK(zy__sound_state() == 3, "a level of 0 is silence, with nothing opened");
	zy_close(app);
	setenv("ZY_SOUND_LEVEL", "80", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	{
		const Uint32 t0 = SDL_GetTicks();
		Uint32 took;

		zy_sound(app, ZY_SOUND_REWARD);
		took = SDL_GetTicks() - t0;
		OK(took < 8, "the first zy_sound does not wait for the output to open (%u ms)", (unsigned)took);
	}
	for (i = 0; i < 300 && zy__sound_state() == 1; i++) SDL_Delay(10);
	OK(zy__sound_state() == 2, "the output opens on its own thread, with the voice's files read");
	zy_sound(app, ZY_SOUND_REWARD);
	zy_sound(app, ZY_SOUND_ACCEPT);
	zy_sound(app, (zy_sound_id)99);
	zy_sound(NULL, ZY_SOUND_MOVE);
	OK(zy__sound_mix(mix, 256) >= 1, "two sounds at once are mixed");
	for (i = 0; i < 512; i++)
		if (mix[i] > 200 || mix[i] < -200) loud++;
	OK(loud > 20, "and heard: %d of 512 samples are not silence", loud);
	zy_close(app);
	OK(zy__sound_state() == 0, "closed with the app");
	unsetenv("ZY_SOUNDS");
	unsetenv("ZY_SOUND_LEVEL");
	unsetenv("ZY_ALLOWED");
}

/* The card, the second card, the picked folders, the picker and staying
 * awake, as the box gives them: /media stood in for by a folder of the
 * check's (ZY_MEDIA_DIR). The second card is in when its place is on
 * another filesystem than its stage: /dev stands in for one, which is a
 * filesystem of its own on every computer this runs on. */
/* The next ZY_EV_SEND_DONE inside a second: 1 with it in *ev */
static int send_event(zy_app *app, zy_event *ev)
{
	const Uint32 t0 = SDL_GetTicks();

	while (SDL_GetTicks() - t0 < 1000) {
		while (zy_poll(app, ev))
			if (ev->type == ZY_EV_SEND_DONE) return 1;
		SDL_Delay(1);
	}
	return 0;
}

/* A send to another handheld, as the stand-in on a computer ends it (the
 * env ZY_SEND): what the library judges at once, and the one event */
static void sends(zy_app *app, const char *card, const char *card2)
{
	{
	char was[700], is[700], other[700];
	FILE *made;

	printf("this is there now\n");
	/* In a folder of the card: its top is no app's to write in */
	snprintf(was, sizeof was, "%s/Comics/Moved-from.txt", card);
	snprintf(is, sizeof is, "%s/Comics/Moved-to.txt", card);
	if ((made = fopen(is, "w"))) { fputs("x", made); fclose(made); }
	OK(zy_moved(app, was, is), "a move said right after it is made: taken (%s)", zy_error());
	snprintf(other, sizeof other, "%s/Songs/Moved-to.txt", card2);
	if ((made = fopen(other, "w"))) { fputs("x", made); fclose(made); }
	OK(zy_moved(app, was, other), "a move to the other card is one pair: taken");
	unlink(other);
	OK(!zy_moved(app, is, is) && strstr(zy_error(), "the same"), "the old place and the new one the same: not taken (%s)", zy_error());
	snprintf(other, sizeof other, "%s/Comics/Moved-nowhere.txt", card);
	OK(!zy_moved(app, was, other) && strstr(zy_error(), "new place"), "nothing at the new place: not taken (%s)", zy_error());
	snprintf(other, sizeof other, "%s/ZyperOS/zyperos.db", card);
	OK(!zy_moved(app, other, is) && strstr(zy_error(), "places of a card") && !zy_moved(app, is, other),
	   "a folder of the system's, as the old place or the new: not taken (%s)", zy_error());
	snprintf(other, sizeof other, "%s/Roms/Ports/run.sh", card);
	OK(!zy_moved(app, other, is), "a games root's ports, which an app reads and never writes: not taken");
	snprintf(other, sizeof other, "%s/Bios/a.bin", card);
	OK(!zy_moved(app, other, is), "nor a folder the system runs programs from");
	snprintf(other, sizeof other, "%s/Roms", card);
	OK(!zy_moved(app, other, is) && !zy_moved(app, was, other), "nor a games root itself, a name at a card's top that is ZyperOS's");
	snprintf(other, sizeof other, "%s/Roms/SNES", card);
	OK(!zy_moved(app, other, is) && !zy_moved(app, was, other), "nor what stands right in a games root, which is read only at its own top");
	snprintf(other, sizeof other, "%s/Songs/../Comics/Moved-to.txt", card);
	OK(!zy_moved(app, other, is), "nor a path with a step back");
	snprintf(other, sizeof other, "%s/.hidden/a", card);
	OK(!zy_moved(app, other, is), "nor a hidden name");
	snprintf(other, sizeof other, "%s-other/a", card);
	OK(!zy_moved(app, other, is) && !zy_moved(app, NULL, is) && !zy_moved(app, was, NULL) && !zy_moved(NULL, was, is),
	   "nor a place of no card, nor a call with a path or the app missing");
	unlink(is);
	}
	const char *one[1], *two[2], *many[ZY_SEND_MOST + 1];
	char on_card[700], on_card2[700], outside[700], back[700];
	zy_event ev;
	unsigned id;
	int i;

	printf("sent to another handheld\n");
	snprintf(on_card, sizeof on_card, "%s/Comics", card);
	snprintf(on_card2, sizeof on_card2, "%s/Songs/song.mp3", card2);
	{
		FILE *song = fopen(on_card2, "w");

		if (song) { fputs("la", song); fclose(song); }
	}
	snprintf(outside, sizeof outside, "%s-other/Comics", card);
	snprintf(back, sizeof back, "%s/Comics/../../run-app", card);
	one[0] = on_card;
	unsetenv("ZY_SEND");
	OK(!zy_send_can(app) && !zy_send(app, one, 1) && strstr(zy_error(), "sends nothing for an app") && !zy_send_can(NULL),
	   "with no word from the system nothing is sent: zy_send_can says no and zy_send asks nothing (%s)", zy_error());
	setenv("ZY_SEND", "part", 1);
	id = zy_send(app, one, 1);
	OK(zy_send_can(app) && id != 0, "with it, zy_send returns the request's number at once");
	OK(!zy_send(app, one, 1) && strstr(zy_error(), "still asked"), "one send at a time: a second one before the event says 0 (%s)", zy_error());
	memset(&ev, 0, sizeof ev);
	OK(send_event(app, &ev) && ev.id == id && ev.send == ZY_SEND_PART,
	   "ZY_EV_SEND_DONE comes on a later round with that number and the end the env says: %s", zy_send_result_text(ev.send));
	setenv("ZY_SEND", "sent", 1);
	two[0] = on_card;
	two[1] = on_card2;
	id = zy_send(app, two, 2);
	OK(id != 0 && send_event(app, &ev) && ev.id == id && ev.send == ZY_SEND_SENT, "a folder of the card and a file of the second card go as one send");
	one[0] = outside;
	id = zy_send(app, one, 1);
	OK(id != 0 && send_event(app, &ev) && ev.id == id && ev.send == ZY_SEND_REFUSED,
	   "a path beside the card, whose name only starts as the card's does, ends refused");
	one[0] = back;
	id = zy_send(app, one, 1);
	OK(id != 0 && send_event(app, &ev) && ev.send == ZY_SEND_REFUSED, "so does one that steps back out of the card");
	one[0] = card;
	id = zy_send(app, one, 1);
	OK(id != 0 && send_event(app, &ev) && ev.send == ZY_SEND_REFUSED, "and the card's own top, which is no file and no folder of it");
	/* What a handheld refuses, the stand-in refuses too: a wrong path shows
	 * on a computer and not first on a handheld */
	{
		static const char *const NO[] = { "Comics/no such file", ".hidden", "Comics/.cover", "ZyperOS", "Apps/other", "zyperos-logs.tar.gz",
		                                  "Save States", "Comics ", "Comics." };
		char bad[700];
		size_t k;
		int refused = 0;

		for (k = 0; k < sizeof NO / sizeof *NO; k++) {
			snprintf(bad, sizeof bad, "%s/%s", card, NO[k]);
			one[0] = bad;
			id = zy_send(app, one, 1);
			if (id != 0 && send_event(app, &ev) && ev.send == ZY_SEND_REFUSED) refused++;
			else printf("  (not refused: %s)\n", NO[k]);
		}
		OK(refused == (int)(sizeof NO / sizeof *NO),
		   "a name that is not there, a hidden name, the system's own folders, the saved logs' name, Save States, "
		   "a space or a dot at a name's end: %d of %d refused", refused, (int)(sizeof NO / sizeof *NO));
	}
	for (i = 0; i <= ZY_SEND_MOST; i++) many[i] = on_card;
	id = zy_send(app, many, ZY_SEND_MOST + 1);
	OK(id != 0 && send_event(app, &ev) && ev.send == ZY_SEND_REFUSED, "%d names, one over the most, end refused", ZY_SEND_MOST + 1);
	id = zy_send(app, many, ZY_SEND_MOST);
	OK(id != 0 && send_event(app, &ev) && ev.send == ZY_SEND_SENT, "%d names, the most, go", ZY_SEND_MOST);
	OK(!zy_send(app, many, 0) && !zy_send(app, NULL, 1) && !zy_send(NULL, many, 1) && !zy_poll(app, &ev),
	   "no name, no list and no app ask nothing, and no event comes");
	OK(strstr(zy_send_result_text(ZY_SEND_NONE), "nothing went") && strstr(zy_send_result_text((zy_send_result)9), "no such end"),
	   "an end has its words for a log");
	unsetenv("ZY_SEND");
}

static void card_and_picker(const char *facts_dir, const char *scratch)
{
	zy_config cfg = { .api = 1, .title = "check" };
	char facts[600], app_dir[600], data_dir[600], media[600], path[800], want[800], awake[700];
	unsigned long long total = 1, room = 1;
	struct stat st;
	zy_event ev;
	zy_app *app;
	pid_t child;
	int status = 0, i;

	printf("the card, the picker and staying awake\n");
	path_in(facts, sizeof facts, facts_dir, "pixel2.txt");
	path_in(app_dir, sizeof app_dir, scratch, "card-app");
	path_in(data_dir, sizeof data_dir, scratch, "card-data");
	path_in(media, sizeof media, scratch, "card-media");
	path_in(awake, sizeof awake, scratch, "awake");
	mkdir(app_dir, 0755);
	mkdir(data_dir, 0755);
	mkdir(media, 0755);
	unlink(awake);
	path_in(path, sizeof path, app_dir, "zyper.manifest");
	write_file(path, "zyper-pack 1\nid check\nasks card To show your files\nfolder Check Books\n");
	path_in(path, sizeof path, media, "Check Books");
	mkdir(path, 0755);
	path_in(path, sizeof path, media, "my comics");
	mkdir(path, 0755);
	path_in(path, sizeof path, media, "Fotos 2024");
	mkdir(path, 0755);
	path_in(path, sizeof path, media, "Card");
	rmdir(path);
	setenv("ZY_FACTS", facts, 1);
	setenv("ZY_APP_DIR", app_dir, 1);
	setenv("ZY_DATA_DIR", data_dir, 1);
	setenv("ZY_MEDIA_DIR", media, 1);
	setenv("ZY_ALLOWED", "rumble folder", 1);
	setenv("ZY_PICKED", "my comics/Gone/../Fotos 2024/", 1);
	unsetenv("ZY_PICKER");
	unsetenv("ZY_AWAKE");

	/* An app with one card folder and no card permission */
	app = zy_open(&cfg);
	if (!app) { OK(false, "zy_open: %s", zy_error()); return; }
	path_in(want, sizeof want, media, "Check Books");
	OK(zy_dir(app, ZY_DIR_CARD) && strcmp(zy_dir(app, ZY_DIR_CARD), want) == 0 && zy_dir(app, ZY_DIR_CARD2) == NULL,
	   "without the card permission the card is its manifest's folder, and there is no second card");
	OK(zy_card_room(app, ZY_DIR_CARD, &total, &room) && total > 0 && room <= total,
	   "the room of the card its folder is on: %llu MB, %llu free", total >> 20, room >> 20);
	total = room = 1;
	OK(!zy_card_room(app, ZY_DIR_CARD2, &total, &room) && total == 0 && room == 0 &&
	   !zy_card_room(app, ZY_DIR_DATA, &total, &room) && zy_card_room(app, ZY_DIR_CARD, NULL, NULL) &&
	   !zy_card_room(NULL, ZY_DIR_CARD, &total, &room),
	   "no room said for a card it has not, or for a folder that is no card");
	path_in(want, sizeof want, media, "my comics");
	path_in(path, sizeof path, media, "Fotos 2024");
	OK(zy_picked(app, 0) && strcmp(zy_picked(app, 0), want) == 0 && zy_picked(app, 1) &&
	   strcmp(zy_picked(app, 1), path) == 0 && zy_picked(app, 2) == NULL && zy_picked(app, -1) == NULL &&
	   zy_picked(NULL, 0) == NULL,
	   "the folders the player picked, in ZY_PICKED's order: one that is gone and a \"..\" are not among them");
	OK(!zy_pick_folder(app) && strstr(zy_error(), "picker") && zy_dir(app, ZY_DIR_DATA),
	   "zy_pick_folder where nothing shows a picker (no ZY_PICKER): false, and the app goes on");
	zy_close(app);

	/* The whole card, and the second card's place with none in it */
	setenv("ZY_ALLOWED", "card folder", 1);
	path_in(path, sizeof path, media, "Card");
	mkdir(path, 0755);
	path_in(path, sizeof path, media, ".cards");
	mkdir(path, 0755);
	path_in(path, sizeof path, media, ".cards/2");
	mkdir(path, 0755);
	path_in(path, sizeof path, media, "Card 2");
	unlink(path);
	if (symlink(".cards/2", path) != 0) OK(false, "the check's own link: %s", strerror(errno));
	app = zy_open(&cfg);
	if (!app) { OK(false, "zy_open: %s", zy_error()); return; }
	path_in(want, sizeof want, media, "Card");
	OK(zy_dir(app, ZY_DIR_CARD) && strcmp(zy_dir(app, ZY_DIR_CARD), want) == 0 && zy_allowed(app, "card"),
	   "with the card permission the card is the whole card, whatever folder the manifest names");
	OK(zy_dir(app, ZY_DIR_CARD2) == NULL && !zy_card_room(app, ZY_DIR_CARD2, &total, &room),
	   "the second card's place with no card on its stage: no second card");
	SDL_Delay(ZY__CARD2_MS + 20);
	OK(!zy_poll(app, &ev), "and no event while nothing changes");
	/* The card goes in */
	unlink(path);
	if (symlink("/dev", path) != 0) OK(false, "the check's own link: %s", strerror(errno));
	OK(!zy_poll(app, &ev) && zy_dir(app, ZY_DIR_CARD2) == NULL,
	   "the card is looked for twice a second at the most: nothing in the same half second");
	SDL_Delay(ZY__CARD2_MS + 20);
	OK(zy_poll(app, &ev) && ev.type == ZY_EV_CARD && zy_dir(app, ZY_DIR_CARD2) &&
	   strcmp(zy_dir(app, ZY_DIR_CARD2), path) == 0 && !zy_poll(app, &ev),
	   "the second card goes in: ZY_EV_CARD, once, and its place is the card");
	OK(zy_card_room(app, ZY_DIR_CARD2, &total, &room) && total > 0, "and it says its room");
	/* ...and comes out */
	unlink(path);
	if (symlink(".cards/2", path) != 0) OK(false, "the check's own link: %s", strerror(errno));
	OK(!zy_card_room(app, ZY_DIR_CARD2, &total, &room) && total == 0,
	   "pulled out: its room is not the stage's, even before the event says so");
	SDL_Delay(ZY__CARD2_MS + 20);
	OK(zy_poll(app, &ev) && ev.type == ZY_EV_CARD && zy_dir(app, ZY_DIR_CARD2) == NULL && !zy_poll(app, &ev),
	   "the second card comes out: ZY_EV_CARD, once, and no second card");
	zy_close(app);

	/* The card permission with no card in the box: its folder, as before */
	path_in(path, sizeof path, media, "Card");
	rmdir(path);
	app = zy_open(&cfg);
	path_in(want, sizeof want, media, "Check Books");
	OK(app && zy_dir(app, ZY_DIR_CARD) && strcmp(zy_dir(app, ZY_DIR_CARD), want) == 0 &&
	   zy_dir(app, ZY_DIR_CARD2) == NULL,
	   "allowed the card with none in the box: its folder, and no second card without the first");

	/* Staying awake: a file the system names, written as a frame is shown */
	if (!app) return;
	zy_keep_awake(app, true);
	zy_present(app);
	OK(stat(awake, &st) != 0, "zy_keep_awake where the system names no file: nothing is written");
	zy_keep_awake(app, false);
	setenv("ZY_AWAKE", awake, 1);
	zy_present(app);
	OK(stat(awake, &st) != 0, "a frame with no wish to stay awake writes nothing");
	zy_keep_awake(app, true);
	OK(stat(awake, &st) != 0, "the wish alone writes nothing: an app that shows no frame holds nothing");
	zy_present(app);
	OK(stat(awake, &st) == 0 && S_ISREG(st.st_mode), "the wish and a frame: the system's file is there");
	unlink(awake);
	for (i = 0; i < 5; i++) zy_present(app);
	OK(stat(awake, &st) != 0, "said again every 10 s at the most: five more frames write nothing");
	zy_keep_awake(app, true);
	zy_present(app);
	OK(stat(awake, &st) != 0, "the wish said twice is the same wish");
	zy_keep_awake(app, false);
	zy_keep_awake(app, true);
	zy_present(app);
	OK(stat(awake, &st) == 0, "ended and begun again: said at the next frame");
	unlink(awake);
	unsetenv("ZY_AWAKE");

	/* The picker: the request left in its own folder, and the app ended
	 * with the status the system waits for. In a child, since it ends. */
	setenv("ZY_PICKER", "1", 1);
	path_in(path, sizeof path, data_dir, ZY__PICK_FILE);
	unlink(path);
	fflush(stdout);
	child = fork();
	if (child == 0) {
		zy_pick_folder(app);
		_exit(3);
	}
	OK(child > 0 && waitpid(child, &status, 0) == child && WIFEXITED(status) &&
	   WEXITSTATUS(status) == ZY__PICK_STATUS && stat(path, &st) == 0 && S_ISREG(st.st_mode),
	   "zy_pick_folder where the system has a picker: its request in its own folder, and the app ended with %d",
	   ZY__PICK_STATUS);
	unlink(path);
	unsetenv("ZY_PICKER");
	zy_close(app);
	unsetenv("ZY_MEDIA_DIR");
	unsetenv("ZY_PICKED");
	unsetenv("ZY_ALLOWED");
}


/* ---- What a first real app found missing ---- */

/* An app as `facts` with the script `text` as its buttons (ZY_KEYS), its
 * shots into the scratch folder */
static zy_app *open_scripted(const char *facts_dir, const char *facts, const char *scratch, const char *text)
{
	char path[700];
	zy_app *app;

	path_in(path, sizeof path, scratch, "check.keys");
	write_file(path, text);
	setenv("ZY_KEYS", path, 1);
	setenv("ZY_SHOTS", scratch, 1);
	app = open_as(facts_dir, facts);
	unsetenv("ZY_KEYS");
	unsetenv("ZY_SHOTS");
	return app;
}

/* The color of the pixel at a place in units */
static Uint32 pixel(zy_app *app, int x, int y)
{
	const SDL_Rect r = { zy_px(app, x), zy_px(app, y), 1, 1 };
	Uint32 px = 0;

	SDL_RenderReadPixels(zy_renderer(app), &r, SDL_PIXELFORMAT_ARGB8888, &px, 4);
	return px & 0xffffff;
}

static Uint32 rgb_of(zy_color c)
{
	return (Uint32)c.r << 16 | (Uint32)c.g << 8 | c.b;
}

/* How many pixels of the box (in units) are the color `rgb` */
static int colored(zy_app *app, int x, int y, int w, int h, Uint32 rgb)
{
	SDL_Rect r = { zy_px(app, x), zy_px(app, y), zy_px(app, x + w) - zy_px(app, x), zy_px(app, y + h) - zy_px(app, y) };
	Uint32 *px;
	int i, n = 0;

	if (r.w <= 0 || r.h <= 0 || !(px = malloc((size_t)r.w * (size_t)r.h * 4))) return 0;
	if (SDL_RenderReadPixels(zy_renderer(app), &r, SDL_PIXELFORMAT_ARGB8888, px, r.w * 4) == 0)
		for (i = 0; i < r.w * r.h; i++)
			if ((px[i] & 0xffffff) == rgb) n++;
	free(px);
	return n;
}

/* The box's pixels as one number: two pictures of it are the same or not */
static Uint32 look_of(zy_app *app, int x, int y, int w, int h)
{
	SDL_Rect r = { zy_px(app, x), zy_px(app, y), zy_px(app, w), zy_px(app, h) };
	Uint32 *px, sum = 2166136261u;
	int i;

	if (r.w <= 0 || r.h <= 0 || !(px = malloc((size_t)r.w * (size_t)r.h * 4))) return 0;
	if (SDL_RenderReadPixels(zy_renderer(app), &r, SDL_PIXELFORMAT_ARGB8888, px, r.w * 4) == 0)
		for (i = 0; i < r.w * r.h; i++) sum = (sum ^ (px[i] & 0xffffff)) * 16777619u;
	free(px);
	return sum;
}

/* Where the color `rgb` is in a picture, from its first column to its last */
static bool color_span(const char *bmp, Uint32 rgb, int *x0, int *x1)
{
	SDL_Surface *raw = SDL_LoadBMP(bmp), *s;
	int x, y;

	*x0 = *x1 = -1;
	if (!raw) return false;
	s = SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_ARGB8888, 0);
	SDL_FreeSurface(raw);
	if (!s) return false;
	for (y = 0; y < s->h; y++) {
		for (x = 0; x < s->w; x++) {
			if ((*(Uint32 *)(void *)((Uint8 *)s->pixels + y * s->pitch + x * 4) & 0xffffff) != rgb) continue;
			if (*x0 < 0 || x < *x0) *x0 = x;
			if (x > *x1) *x1 = x;
		}
	}
	SDL_FreeSurface(s);
	return *x0 >= 0;
}

static bool same_files(const char *a, const char *b)
{
	FILE *fa = fopen(a, "rb"), *fb = fopen(b, "rb");
	bool same = fa && fb;
	int ca, cb;

	while (same) {
		ca = fgetc(fa);
		cb = fgetc(fb);
		if (ca != cb) same = false;
		if (ca == EOF || cb == EOF) break;
	}
	if (fa) fclose(fa);
	if (fb) fclose(fb);
	return same;
}

static const char LONG_NAME[] = "Sky Garden and the Long Way Round the Mountain of a Thousand Steps (Rev 1).gba";
static const char LONG_PATH[] = "From My Computer / Homebrew / Sent by a friend last winter / Keep these / 2026";

/* One frame of a page with two lines that slide, for the script's runs */
static void slide_page(zy_app *app)
{
	const zy_theme *t = zy_theme_of(app);

	clear(app);
	zy_text_fit(app, ZY_TEXT_GAME_TITLE, 64, 100, 600, t->text, LONG_NAME, ZY_FIT_SLIDE);
	zy_text_fit(app, ZY_TEXT_SUPPORT, 64, 200, 600, t->text_soft, LONG_PATH, ZY_FIT_SLIDE);
}

static void script(const char *facts_dir, const char *scratch)
{
	static const char *const BAD[][2] = {
		{ "5 A press\nA press\n", "line 2" },             /* no frame */
		{ "5 A press\n3 B press\n", "line 2" },           /* before the step over it */
		{ "5 A press\n\n# a note\n+1 Q press\n", "line 4" },
		{ "5 L3 press\n", "line 1" },                     /* a button this handheld lacks */
		{ "5 A press now\n", "line 1" },
		{ "5 A\n", "line 1" },
		{ "5 A hold\n", "line 1" },
		{ "5 shot a/b\n", "line 1" },
		{ "5 shot ../up\n", "line 1" },
		{ "5 shot\n", "line 1" },
		{ "0 A press\n", "line 1" },
		{ "+ A press\n", "line 1" },
		{ "5\n", "line 1" },
		{ "-3 A press\n", "line 1" },
	};
	static const char *const READ_ONLY[] = { "/System/Library/CoreServices", "/sys", "/proc/sys", "/usr" };
	static const char RUN[] = "# a run\n3 A press\n+2 DOWN down\n+0 X press\n+4 DOWN up\n10 shot one\n+1 quit\n";
	static const char WANT[] = " 3:dA 4:uA 5:dDOWN 5:dX 6:uX 9:uDOWN 11:Q";
	char path[700], other[700], why[200], log[400] = "", *burst;
	struct zy_step *steps = NULL;
	bool held = true, clock_ok = true;
	zy_app *app;
	zy_event ev;
	size_t i;
	int n = 0, refused = 0, lost = 0, got = 0, frame, run;

	printf("a script for the buttons (ZY_KEYS)\n");
	/* A computer's app, with none of the card's folders the checks before
	 * this one gave theirs */
	unsetenv("ZY_APP_DIR");
	unsetenv("ZY_DATA_DIR");
	unsetenv("ZY_CACHE_DIR");
	unsetenv("ZY_MEDIA_DIR");
	unsetenv("ZY_ALLOWED");
	unsetenv("ZY_PICKED");
	unsetenv("ZY_PICKER");
	unsetenv("ZY_AWAKE");
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(zy__keys_parse(app, "# a note\n\n3 a press\n+2 Down down\n+0 x PRESS   # held with it\n+4 down up\n10 shot one\n+1 quit\n",
	                  &steps, &n, why, sizeof why) && n == 8 &&
	   steps[0].frame == 3 && steps[0].what == ZY_STEP_DOWN && steps[0].button == ZY_A &&
	   steps[1].frame == 4 && steps[1].what == ZY_STEP_UP && steps[1].button == ZY_A &&
	   steps[2].frame == 5 && steps[2].button == ZY_DOWN && steps[3].frame == 5 && steps[3].button == ZY_X &&
	   steps[4].frame == 6 && steps[4].what == ZY_STEP_UP && steps[4].button == ZY_X &&
	   steps[5].frame == 9 && steps[5].what == ZY_STEP_UP && steps[5].button == ZY_DOWN &&
	   steps[6].frame == 10 && steps[6].what == ZY_STEP_SHOT && strcmp(steps[6].name, "one") == 0 &&
	   steps[7].frame == 11 && steps[7].what == ZY_STEP_QUIT,
	   "a script is read into steps: a frame or a wait, a button in any case with down, up or press, a shot, a quit (%d steps) %s", n, why);
	free(steps);
	for (i = 0; i < sizeof BAD / sizeof BAD[0]; i++) {
		if (!zy__keys_parse(app, BAD[i][0], &steps, &n, why, sizeof why) && strstr(why, BAD[i][1]) && !steps) refused++;
		else printf("  FAIL a line that is no step was taken, or its number not said: %s (%s)\n", BAD[i][0], why), fails++;
	}
	OK(refused == (int)(sizeof BAD / sizeof BAD[0]), "each of %d scripts with a line that is no step is refused, with the line's number: %s",
	   refused, why);
	path_in(path, sizeof path, scratch, "check.keys");
	write_file(path, RUN);
	OK(zy__keys_allowed(path, scratch, false, why, sizeof why), "on a computer a script is read from anywhere, its own pack too");
	OK(!zy__keys_allowed(path, NULL, true, why, sizeof why) && strstr(why, "read only"),
	   "on a handheld one in a folder that can be written is refused: %s", why);
	OK(!zy__on_handheld(), "and this computer is no handheld: the image's own facts are not here");
	for (i = 0; i < sizeof READ_ONLY / sizeof READ_ONLY[0]; i++) {
		struct statvfs v;

		if (statvfs(READ_ONLY[i], &v) != 0 || !(v.f_flag & ST_RDONLY)) continue;
		OK(zy__keys_allowed(READ_ONLY[i], "/nowhere", true, why, sizeof why), "and one on a file system that is read only is read there (%s)", READ_ONLY[i]);
		OK(!zy__keys_allowed(READ_ONLY[i], READ_ONLY[i], true, why, sizeof why) && strstr(why, "pack"),
		   "but not one in the app's own pack, read only as that is: %s", why);
		break;
	}
	if (i == sizeof READ_ONLY / sizeof READ_ONLY[0]) printf("  skipped: no read-only file system here to read a handheld's script from\n");
	zy_close(app);

	/* A run: each step at its frame, the clock by frames, the keyboard not read */
	path_in(other, sizeof other, scratch, "one.bmp");
	unlink(other);
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, RUN))) { OK(false, "zy_open with a script: %s", zy_error()); return; }
	for (frame = 1; frame <= 12; frame++) {
		if (zy_time(app) != (unsigned)((frame - 1) * 50 / 3)) clock_ok = false;
		if (frame == 2) key(SDL_SCANCODE_Z, true);
		while (zy_poll(app, &ev)) {
			const size_t at = strlen(log);

			if (ev.type == ZY_EV_QUIT) snprintf(log + at, sizeof log - at, " %d:Q", frame);
			else snprintf(log + at, sizeof log - at, " %d:%c%s", frame, ev.type == ZY_EV_DOWN ? 'd' : 'u',
			              ev.button == ZY_A ? "A" : ev.button == ZY_X ? "X" : ev.button == ZY_DOWN ? "DOWN" : "?");
		}
		if (zy_button(app, ZY_DOWN) != (frame >= 5 && frame < 9)) held = false;
		slide_page(app);
		zy_present(app);
	}
	OK(strcmp(log, WANT) == 0, "each step is given as its frame is made, in the script's order:%s", log);
	OK(held, "zy_button says what the script holds, for the frames it holds it");
	OK(clock_ok && zy_time(app) == 200, "zy_time counts the frames shown, 60 to the second: %u ms after 12", zy_time(app));
	OK(!zy_button(app, ZY_B), "the keyboard is not read while a script is the buttons");
	OK(picture_ok(other, 640, 480, 0, 0, NULL), "shot one: frame 10 as it was shown, one.bmp in ZY_SHOTS");
	zy_close(app);

	app = open_scripted(facts_dir, "pixel2.txt", scratch, "3 A press\n+1 A pres\n");
	OK(!app && strstr(zy_error(), "line 2") && strstr(zy_error(), "check.keys"),
	   "a script with a line that is no step: zy_open says NULL and the line: %s", zy_error());
	if (app) zy_close(app);

	/* More steps in one frame than the queue holds: none is lost */
	if ((burst = malloc(600 * 20 + 1))) {
		burst[0] = '\0';
		for (i = 0; i < 600; i++) strcat(burst, "2 A down\n2 A up\n");
		if ((app = open_scripted(facts_dir, "pixel2.txt", scratch, burst))) {
			zy_present(app);
			while (zy_poll(app, &ev)) {
				if (ev.type != (got % 2 ? ZY_EV_UP : ZY_EV_DOWN) || ev.button != ZY_A) lost++;
				got++;
			}
			OK(got == 1200 && !lost && !app->input.dropping,
			   "600 presses in one frame, more than the %d events that wait: all %d given in their order, none dropped", ZY_QUEUE, got);
			zy_close(app);
		} else {
			OK(false, "zy_open with 1200 steps: %s", zy_error());
		}
		free(burst);
	}

	/* The same script, the same frames: at frame 110 the lines are mid-slide
	 * and the pop-up line is fading out, twice */
	for (run = 0; run < 2; run++) {
		if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, "5 A press\n40 shot early\n110 shot moving\n+1 quit\n"))) {
			OK(false, "zy_open: %s", zy_error());
			return;
		}
		for (frame = 1; frame <= 115; frame++) {
			while (zy_poll(app, &ev))
				if (ev.type == ZY_EV_DOWN) zy_popup(app, "Copied");
			slide_page(app);
			zy_present(app);
			/* A machine that takes its time with a frame draws the same */
			if (run && frame % 16 == 0) SDL_Delay(23);
		}
		zy_close(app);
		for (i = 0; i < 2; i++) {
			path_in(path, sizeof path, scratch, i ? "moving.bmp" : "early.bmp");
			snprintf(other, sizeof other, "%s/run%d-%s.bmp", scratch, run, i ? "moving" : "early");
			rename(path, other);
		}
	}
	path_in(path, sizeof path, scratch, "run0-early.bmp");
	path_in(other, sizeof other, scratch, "run1-early.bmp");
	held = same_files(path, other);
	path_in(path, sizeof path, scratch, "run0-moving.bmp");
	path_in(other, sizeof other, scratch, "run1-moving.bmp");
	OK(held && same_files(path, other), "the same script draws the same frames, a run that waited 23 ms in some of them too: frames 40 and 110, byte for byte");
	path_in(other, sizeof other, scratch, "run0-early.bmp");
	OK(!same_files(path, other), "and those two frames are not one picture: the lines slid and the pop-up line went meanwhile");
}

/* The queue between two reads, and what a question does with the events
 * that come while it is open */
static void events(const char *facts_dir)
{
	const zy_question q = { "Reset Count", "Set the count back to 0?", "Cancel", "Reset", false, false };
	const zy_question note = { "Card Full", "There is no room on the card for this file.", "OK", NULL, false, false };
	char text[16] = "kept";
	zy_typing ty = { .heading = "Name", .text = text, .room = sizeof text };
	zy_event ev, last = { .type = ZY_EV_NONE, .button = ZY_A };
	unsigned t0;
	zy_app *app;
	int n = 0, i;
	bool said;

	printf("the events between two reads, and during a question\n");
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	t0 = zy_time(app);
	SDL_Delay(30);
	OK(zy_time(app) - t0 >= 25 && zy_time(app) < 60000, "with no script zy_time is the clock: %u ms later", zy_time(app) - t0);

	/* 300 presses that nobody read: 600 events for a queue of 256 */
	for (i = 0; i < 300; i++) press(SDL_SCANCODE_X);
	said = zy_poll(app, &ev) && app->input.dropping;
	for (n = 1; zy_poll(app, &ev); n++) last = ev;
	OK(n == ZY_QUEUE && ZY_QUEUE == 256 && last.type == ZY_EV_UP && last.button == ZY_A && !zy_button(app, ZY_A),
	   "%d button events wait between two reads: of 600 the newest %d are given, the last an A up, and zy_button is right", ZY_QUEUE, n);
	OK(said && !app->input.dropping, "the library says once that the oldest were dropped, and may say it again after the queue was read empty");

	/* The app saw LEFT go down; it comes up while the question is open */
	clear(app);
	key(SDL_SCANCODE_LEFT, true);
	OK(next_is(app, ZY_EV_DOWN, ZY_LEFT), "the app sees LEFT go down, and asks");
	key(SDL_SCANCODE_LEFT, false);
	press(SDL_SCANCODE_X);
	OK(zy_ask(app, &q) == ZY_ANSWER_SAFE, "LEFT comes up in the question, which is no move, and A takes the safe answer");
	OK(next_is(app, ZY_EV_UP, ZY_LEFT) && none(app), "after it LEFT comes up for the app, which saw it go down, and no press made in it is the app's");

	/* A goes down in the question and is still held as it closes */
	key(SDL_SCANCODE_X, true);
	OK(zy_ask(app, &q) == ZY_ANSWER_SAFE && none(app) && zy_button(app, ZY_A), "A held from inside the question: no event for the app, and zy_button says it is down");
	key(SDL_SCANCODE_X, false);
	OK(none(app) && !zy_button(app, ZY_A), "its release is not the app's either, which saw no press; zy_button says it is up");
	press(SDL_SCANCODE_X);
	OK(next_is(app, ZY_EV_DOWN, ZY_A) && next_is(app, ZY_EV_UP, ZY_A), "and the next press of A is the app's, down and up");

	/* What the system says meanwhile */
	zy__life_push(app, ZY_EV_CARD);
	OK(zy__modal_cut(app, ZY_EV_CARD) && zy_ask(app, &q) == ZY_ANSWER_CUT && next_is(app, ZY_EV_CARD, ZY_A) && none(app),
	   "the second card gone out while it is open: ZY_ANSWER_CUT, and ZY_EV_CARD is the app's next event");
	zy__life_push(app, ZY_EV_RESUME);
	press(SDL_SCANCODE_RIGHT);
	press(SDL_SCANCODE_X);
	OK(zy_ask(app, &q) == ZY_ANSWER_OTHER && next_is(app, ZY_EV_RESUME, ZY_A) && none(app),
	   "an event that is not the question's (ZY_EV_RESUME) is kept for the app, and the question goes on to its answer");
	zy__life_push(app, ZY_EV_CARD);
	OK(!zy_type(app, &ty) && strcmp(text, "kept") == 0 && next_is(app, ZY_EV_CARD, ZY_A) && none(app),
	   "the keyboard too: cut by the card going out, the text as it was, ZY_EV_CARD the app's next event");

	/* The notice: one answer */
	press(SDL_SCANCODE_RIGHT);
	press(SDL_SCANCODE_X);
	OK(zy_ask(app, &note) == ZY_ANSWER_SAFE && none(app), "a notice has one answer: Right moves nothing, and A gives it (ZY_ANSWER_SAFE)");
	press(SDL_SCANCODE_Z);
	OK(zy_ask(app, &note) == ZY_ANSWER_SAFE && none(app), "and so does B");
	raise(SIGUSR1);
	OK(zy_ask(app, &note) == ZY_ANSWER_CUT && next_is(app, ZY_EV_PAUSE, ZY_A), "a pause cuts a notice short as it does a question");
	while (zy_poll(app, &ev)) {}
	zy_close(app);
}

static void measures_and_parts(const char *facts_dir, const char *icon, const char *scratch)
{
	static const zy_hint HINTS[] = { { ZY_A, "Open" }, { ZY_B, "Back" }, { ZY_X, "Details" }, { ZY_Y, "Select" },
	                                 { ZY_START, "Options" }, { ZY_SELECT, "Search" } };
	const zy_question note = { "Card Full", "There is no room on the card for this file.", "OK", "", false, false };
	const float tri[] = { 100, 400, 200, 400, 150, 480 };
	float many[2 * 65];
	char shot[700];
	const zy_theme *t;
	zy_image *img;
	zy_app *app;
	zy_event ev;
	Uint32 ground, was[2], now[2];
	int top, m, w, h, gw, gh, x0 = 0, x1 = 0, i, frame;
	unsigned since[3];
	unsigned char *bytes;
	size_t size;

	printf("measures before drawing, and the parts a page needed\n");
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	t = zy_theme_of(app);
	ground = rgb_of(t->ground);

	/* The legend's height, with nothing drawn */
	clear(app);
	m = zy_legend_measure(app, HINTS, 6);
	OK(drawn(app, 0, 0, 1024, 768) == 0, "zy_legend_measure draws nothing");
	top = zy_legend(app, HINTS, 6);
	OK(m == top && m == 768 - ZY_FOOT_INSET - ZY_HINT_GLYPH / 2 - ZY_HINTS_ROW / 2 && drawn(app, 0, m, 1024, 768 - m) > 0 && drawn(app, 0, 0, 1024, m) == 0,
	   "and says the top zy_legend then draws from: %d units, one row of six hints on a 4:3 screen", m);
	OK(zy_legend_measure(app, HINTS, 0) == 768 && zy_legend_measure(NULL, HINTS, 6) == 0, "no hints: the screen's foot; no app: 0");

	/* A key on the accent's fill */
	clear(app);
	zy_fill_round(app, 100, 100, 304, 72, ZY_RADIUS_ROW, t->accent);
	w = zy_glyph_on_accent(app, ZY_A, 200, 116, 40);
	OK(zy_glyph_size(app, ZY_A, 40, &gw, &gh) && w == gw && colored(app, 200, 116, gw, gh, rgb_of(t->on_accent)) > 5,
	   "zy_glyph_on_accent: A in its box of %d x %d units, its ring and its letter in the color that is read on the accent", gw, gh);
	OK(colored(app, 116, 104, 80, 64, rgb_of(t->accent)) == (zy_px(app, 196) - zy_px(app, 116)) * (zy_px(app, 168) - zy_px(app, 104)) &&
	   colored(app, 244, 104, 144, 64, rgb_of(t->accent)) == (zy_px(app, 388) - zy_px(app, 244)) * (zy_px(app, 168) - zy_px(app, 104)) &&
	   colored(app, 200, 116, gw, gh, rgb_of(t->raised)) == 0,
	   "the fill around its box is untouched, and its key is the accent itself, not the raised slab of a key at rest");
	OK(zy_glyph_on_accent(app, ZY_L3, 200, 116, 40) == 0 && zy_glyph_on_accent(NULL, ZY_A, 0, 0, 40) == 0, "nothing for a button this handheld lacks, or no app");

	/* The lift, light: a soft shadow under the box, and no further than said */
	clear(app);
	zy_lift(app, 300, 200, 200, 120, ZY_RADIUS_CARD, ZY_LIFT_PANEL);
	OK(drawn(app, 320, 330, 160, 30) > 0 && pixel(app, 400, 336) != ground &&
	   (pixel(app, 400, 336) >> 16) < (ground >> 16) && (pixel(app, 400, 336) >> 16) > (pixel(app, 400, 260) >> 16) - 1,
	   "zy_lift in the light theme: a shadow of ink under the box, darker than the ground (%06x at its foot, %06x in its middle)",
	   (unsigned)pixel(app, 400, 336), (unsigned)pixel(app, 400, 260));
	OK(drawn(app, 0, 0, 300 - ZY_SHADOW_PANEL_BLUR - 2, 768) == 0 && drawn(app, 500 + ZY_SHADOW_PANEL_BLUR + 2, 0, 400, 768) == 0 &&
	   drawn(app, 0, 0, 1024, 200 + ZY_SHADOW_PANEL_Y - ZY_SHADOW_PANEL_BLUR - 2) == 0 &&
	   drawn(app, 0, 320 + ZY_SHADOW_PANEL_Y + ZY_SHADOW_PANEL_BLUR + 2, 1024, 300) == 0,
	   "it reaches its blur of %d units past the box and its drop of %d under it, and no further", ZY_SHADOW_PANEL_BLUR, ZY_SHADOW_PANEL_Y);
	zy__fail_clear();
	zy_lift(app, 300, 200, 200, 120, 0, 99);
	OK(strstr(zy_error(), "kind"), "a kind there is not: nothing, in words: %s", zy_error());

	/* Lines and filled shapes */
	clear(app);
	zy_line(app, 100, 100, 300, 100, 10, t->text);
	OK(pixel(app, 200, 100) == rgb_of(t->text) && pixel(app, 302, 100) != ground,
	   "zy_line: the color along it, and round the end of it");
	OK(drawn(app, 0, 0, 1024, 93) == 0 && drawn(app, 0, 107, 1024, 600) == 0 && drawn(app, 0, 0, 93, 768) == 0 && drawn(app, 307, 0, 700, 768) == 0,
	   "nothing further than half its width from it, at its sides and past its ends");
	clear(app);
	zy_line(app, 100, 200, 200, 300, 8, t->warning);
	zy_line(app, 500, 500, 500, 500, 20, t->text);
	OK(pixel(app, 150, 250) == rgb_of(t->warning) && pixel(app, 120, 280) == ground && pixel(app, 500, 500) == rgb_of(t->text) && pixel(app, 516, 500) == ground,
	   "a slanted one where it goes and nowhere beside it; one of no length is a dot");
	clear(app);
	zy_fill_poly(app, tri, 3, t->accent_ink);
	OK(pixel(app, 150, 430) == rgb_of(t->accent_ink) && pixel(app, 106, 470) == ground && pixel(app, 194, 470) == ground && pixel(app, 150, 392) == ground,
	   "zy_fill_poly: a triangle filled inside its corners, the ground outside them");
	for (i = 0; i < 65; i++) {
		many[2 * i] = 600 + 100 * SDL_cosf((float)i * 6.2831853f / 64);
		many[2 * i + 1] = 300 + 100 * SDL_sinf((float)i * 6.2831853f / 64);
	}
	zy__fail_clear();
	zy_fill_poly(app, many, 64, t->text);
	OK(!*zy_error() && pixel(app, 600, 300) == rgb_of(t->text) && pixel(app, 600, 215) == rgb_of(t->text) && pixel(app, 690, 215) == ground,
	   "64 corners make a disc of it");
	zy_fill_poly(app, many, 65, t->text);
	w = strstr(zy_error(), "corners") != NULL;
	zy__fail_clear();
	zy_fill_poly(app, tri, 2, t->text);
	OK(w && strstr(zy_error(), "corners"), "65 corners, or 2, are no shape: nothing, in words: %s", zy_error());

	/* A picture with round corners */
	bytes = whole_file(icon, &size);
	img = bytes ? zy_image_open(app, bytes, size, 0) : NULL;
	free(bytes);
	clear(app);
	if (img) {
		zy_image_draw(img, 600, 400, 128, 128, ZY_IMAGE_NEAREST);
		was[0] = pixel(app, 603, 403);
		was[1] = pixel(app, 664, 464);
		clear(app);
		zy_image_draw_round(img, 600, 400, 128, 128, 64, ZY_IMAGE_NEAREST);
		OK(was[0] != ground && pixel(app, 603, 403) == ground && pixel(app, 724, 524) == ground && pixel(app, 664, 464) == was[1] &&
		   pixel(app, 664, 404) != ground && drawn(app, 0, 0, 598, 768) == 0 && drawn(app, 730, 0, 290, 768) == 0,
		   "zy_image_draw_round: its corners cut to the ground, its middle the picture's own (%06x), nothing outside its box", (unsigned)was[1]);
		clear(app);
		zy_image_draw_round(img, 600, 400, 128, 128, 0, ZY_IMAGE_NEAREST);
		OK(pixel(app, 603, 403) == was[0] && pixel(app, 664, 464) == was[1], "with no radius it is zy_image_draw");
		zy_image_close(img);
	} else {
		OK(false, "the example's icon as a picture: %s", zy_error());
	}
	zy_image_draw_round(NULL, 0, 0, 10, 10, 4, 0);

	/* The strong weight at meta's size */
	clear(app);
	OK(zy_text_size(app, ZY_TEXT_GAME_TITLE, "Sky Garden", &w, &h) && h == ZY_TYPE_GAME_TITLE && ZY_TYPE_GAME_TITLE == ZY_TYPE_META &&
	   ZY_TYPE_GAME_TITLE_WEIGHT == 600 && zy_text_size(app, ZY_TEXT_META, "Sky Garden", &gw, NULL) && w > gw &&
	   zy_text(app, ZY_TEXT_GAME_TITLE, 100, 100, t->text, "Sky Garden") == w && drawn(app, 100, 100, w, h) > 0,
	   "ZY_TEXT_GAME_TITLE: meta's size in SemiBold, %d units wide where meta is %d", w, gw);
	zy_close(app);

	/* The square screen: the legend takes two rows, and says so before */
	if (!(app = open_as(facts_dir, "r36splus.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	clear(app);
	m = zy_legend_measure(app, HINTS, 6);
	top = zy_legend(app, HINTS, 6);
	OK(m == top && m == 768 - ZY_FOOT_INSET - ZY_HINT_GLYPH / 2 - ZY_HINTS_ROW - ZY_HINTS_ROW / 2 && drawn(app, 0, 0, 768, m) == 0,
	   "on a 1:1 screen the same six hints take two rows, and zy_legend_measure says their top: %d units", m);
	zy_close(app);

	/* The lift, dark: light added round the box */
	setenv("ZY_THEME", "dark", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	t = zy_theme_of(app);
	ground = rgb_of(t->ground);
	clear(app);
	zy_lift(app, 400, 300, 200, 150, ZY_RADIUS_CARD, ZY_LIFT_FOCUS);
	OK((pixel(app, 620, 375) >> 16) > (ground >> 16) && (pixel(app, 500, 375) >> 16) > (pixel(app, 620, 375) >> 16),
	   "zy_lift in the dark theme: light added round the box, most at its middle (%06x) and less beside it (%06x) on %06x",
	   (unsigned)pixel(app, 500, 375), (unsigned)pixel(app, 620, 375), (unsigned)ground);
	w = 200 * (ZY_GLOW_FOCUS_SPREAD - 100) / 200 + 2;
	h = 150 * (ZY_GLOW_FOCUS_SPREAD - 100) / 200 + 2;
	OK(drawn(app, 0, 0, 400 - w, 768) == 0 && drawn(app, 600 + w, 0, 1024 - 600 - w, 768) == 0 && drawn(app, 0, 0, 1024, 300 - h) == 0 &&
	   drawn(app, 0, 450 + h, 1024, 768 - 450 - h) == 0,
	   "it reaches %d units past the box's sides and %d over and under it, and no further", w - 2, h - 2);
	zy_close(app);
	unsetenv("ZY_THEME");

	/* Every long line of a focus slides: two that start together, and a
	 * third that comes later with a clock of its own */
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, "# no step: the clock by frames\n"))) { OK(false, "zy_open: %s", zy_error()); return; }
	t = zy_theme_of(app);
	was[0] = was[1] = now[0] = now[1] = 0;
	since[0] = since[1] = since[2] = 0;
	for (frame = 1; frame <= 190; frame++) {
		while (zy_poll(app, &ev)) {}
		clear(app);
		/* The name is not drawn for 20 frames near the end: it starts anew */
		if (frame < 150 || frame > 170) zy_text_fit(app, ZY_TEXT_GAME_TITLE, 64, 100, 600, t->text, LONG_NAME, ZY_FIT_SLIDE);
		zy_text_fit(app, ZY_TEXT_SUPPORT, 64, 200, 600, t->text_soft, LONG_PATH, ZY_FIT_SLIDE);
		if (frame >= 60) zy_text_fit(app, ZY_TEXT_META, 64, 300, 600, t->text_dim, LONG_NAME, ZY_FIT_SLIDE);
		if (frame == 10) {
			was[0] = look_of(app, 64, 90, 600, 60);
			was[1] = look_of(app, 64, 190, 600, 50);
		}
		if (frame == 140) {
			now[0] = look_of(app, 64, 90, 600, 60);
			now[1] = look_of(app, 64, 190, 600, 50);
			for (i = 0, m = 0; i < ZY__SLIDES; i++)
				if (app->slide[i].key && m < 3) since[m++] = app->slide[i].since;
		}
		zy_present(app);
	}
	OK(was[0] && was[1] && now[0] != was[0] && now[1] != was[1], "two long lines drawn with ZY_FIT_SLIDE both slide: each has moved after its hold");
	OK(m == 3 && since[0] == since[1] && since[2] > since[0] + 900,
	   "the two that began in one frame began together, and a third that came a second later has a clock of its own (%u, %u, %u ms)",
	   since[0], since[1], since[2]);
	for (i = 0, w = 0; i < ZY__SLIDES; i++)
		if (app->slide[i].key && app->slide[i].since > 2500) w++;
	OK(w == 1, "a line not drawn for 20 frames starts from its hold when it is back, and the others go on");
	zy_close(app);

	/* The notice's picture: its one answer as wide as the two would be */
	path_in(shot, sizeof shot, scratch, "notice.bmp");
	unlink(shot);
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, "30 shot notice\n+1 B press\n"))) { OK(false, "zy_open: %s", zy_error()); return; }
	clear(app);
	OK(zy_ask(app, &note) == ZY_ANSWER_SAFE && color_span(shot, ZY_LIGHT_ACCENT, &x0, &x1) &&
	   x1 - x0 >= zy_px(app, ZY_PANEL_W - 2 * ZY_CONFIRM_INSET) - 2 && x1 - x0 <= zy_px(app, ZY_PANEL_W - 2 * ZY_CONFIRM_INSET),
	   "a notice driven by a script: its one answer under the cursor, as wide as the two answers' row (pixels %d to %d), given by B", x0, x1);
	zy_close(app);
}

/* The app's word on a text at Done: the text `with` names is refused */
static int asked_done;
static char asked_text[64];

static const char *not_this(const char *text, void *with)
{
	const char *taken = with;

	asked_done++;
	snprintf(asked_text, sizeof asked_text, "%s", text);
	if (strcmp(text, "long") == 0)
		return "That name is taken by another file in this folder, and a line as long as this one is cut where the keys end, never drawn past them.";
	return strcmp(text, taken) == 0 ? "That name is taken." : NULL;
}

static void refused(const char *facts_dir, const char *scratch)
{
	static const struct { const char *facts, *what; int left, right; } SHOT[] = {
		/* The keys' width in pixels: 792 units in the middle of 1024, at
		 * 0.625 pixels a unit and at the square screen's 720 / 1024 */
		{ "pixel2.txt", "4:3", 72, 568 },
		{ "r36splus.txt", "1:1", 81, 639 },
	};
	char text[32] = "kept", shot[700], to[700];
	zy_typing ty = { .heading = "Name", .text = text, .room = sizeof text, .check = not_this, .with = "q" };
	zy_app *app;
	zy_event ev;
	size_t i;
	int x0, x1, y0, y1;

	printf("a text the app refuses at Done\n");
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	clear(app);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RETURN);
	press(SDL_SCANCODE_RIGHT);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &ty) && strcmp(text, "qw") == 0 && asked_done == 2 && strcmp(asked_text, "qw") == 0,
	   "the check is asked at each Done: \"q\" refused, the keyboard stays with the text, a letter more and \"%s\" is taken (%d asked)", text, asked_done);
	while (zy_poll(app, &ev)) {}
	snprintf(text, sizeof text, "kept");
	asked_done = 0;
	ty.start = "q";
	ty.suffix = ".txt";
	press(SDL_SCANCODE_RETURN);
	press(SDL_SCANCODE_RSHIFT);
	OK(!zy_type(app, &ty) && strcmp(text, "kept") == 0 && asked_done == 1 && strcmp(asked_text, "q") == 0,
	   "refused, then SELECT: left without it, the app's text as it was; the check saw the text without its suffix (\"%s\")", asked_text);
	while (zy_poll(app, &ev)) {}
	asked_done = 0;
	press(SDL_SCANCODE_RSHIFT);
	OK(!zy_type(app, &ty) && asked_done == 0, "a keyboard left with no Done asks the check nothing");
	while (zy_poll(app, &ev)) {}
	zy_close(app);

	/* Its picture, driven by a script: the line in the warning's color in
	 * the quiet line's place, inside the keys' width, and gone at the next
	 * press */
	setenv("ZY_BATTERY", "82", 1);
	setenv("ZY_TIME", "10:08", 1);
	for (i = 0; i < sizeof SHOT / sizeof SHOT[0]; i++) {
		zy_typing pic = { .heading = "Rename", .text = text, .room = sizeof text, .start = "Sky Garden", .flags = ZY_TYPE_NAME,
		                  .suffix = ".gba", .check = not_this, .with = "Sky Garden" };

		if (!(app = open_scripted(facts_dir, SHOT[i].facts, scratch, "20 START press\n+20 shot refused\n+1 LEFT press\n+10 shot typing-on\n+1 SELECT press\n"))) {
			OK(false, "zy_open: %s", zy_error());
			continue;
		}
		clear(app);
		zy_statusbar(app);
		zy_text(app, ZY_TEXT_TITLE, ZY_MARGIN, 120, zy_theme_of(app)->text, "Under the keyboard");
		OK(!zy_type(app, &pic), "driven by a script on a %s screen: Done refused, a step of the cursor, then left", SHOT[i].what);
		zy_close(app);
		path_in(shot, sizeof shot, scratch, "refused.bmp");
		snprintf(to, sizeof to, "%s/keyboard-refused-%.*s.bmp", scratch, (int)strcspn(SHOT[i].facts, "."), SHOT[i].facts);
		rename(shot, to);
		path_in(shot, sizeof shot, scratch, "typing-on.bmp");
		OK(color_span(to, ZY_LIGHT_WARNING, &x0, &x1) && x0 >= SHOT[i].left && x1 <= SHOT[i].right && x1 - x0 > 100 &&
		   !color_span(shot, ZY_LIGHT_WARNING, &y0, &y1),
		   "its picture: the line in the warning's color in the middle of the keys' width (pixels %d to %d of %d to %d), and gone at the next press",
		   x0, x1, SHOT[i].left, SHOT[i].right);
	}
	/* A line wider than the keys is cut at them */
	if ((app = open_scripted(facts_dir, "pixel2.txt", scratch, "20 START press\n+20 shot refused\n+1 SELECT press\n"))) {
		zy_typing pic = { .heading = "Rename", .text = text, .room = sizeof text, .start = "long", .check = not_this, .with = "" };

		clear(app);
		zy_type(app, &pic);
		zy_close(app);
		path_in(shot, sizeof shot, scratch, "refused.bmp");
		OK(color_span(shot, ZY_LIGHT_WARNING, &x0, &x1) && x0 >= SHOT[0].left && x1 <= SHOT[0].right && x1 - x0 > (SHOT[0].right - SHOT[0].left) * 3 / 4,
		   "a line wider than the keys is cut with its sign at their width, never drawn past them (pixels %d to %d)", x0, x1);
	}
	unsetenv("ZY_BATTERY");
	unsetenv("ZY_TIME");
}

/* ---- What the system changes on a card ---- */

/* The library's words for a request and the system's are one
 * (sdk/src/internal.h, src/cardask.h), and a result is one number in both */
_Static_assert(ZY__CARD_RECORD == CARDASK_RECORD && ZY__CARD_MARK == CARDASK_MARK && ZY__CARD_NAME_MAX == CARDASK_NAME_MAX &&
               ZY__CARD_A == CARDASK_A && ZY__CARD_A_ROOM == CARDASK_A_ROOM && ZY__CARD_B == CARDASK_B &&
               ZY__CARD_B_ROOM == CARDASK_B_ROOM && ZY__CARD_SAID == CARDASK_SAID && ZY__CARD_SAID_MARK == CARDASK_SAID_MARK &&
               ZY__CARD_REPLACE == CARDASK_REPLACE, "a request, in the library and in the system");
_Static_assert((int)ZY__CARD_MAKE == (int)CARDASK_MAKE && (int)ZY__CARD_RENAME == (int)CARDASK_RENAME &&
               (int)ZY__CARD_REMOVE == (int)CARDASK_REMOVE && (int)ZY__CARD_BIOS_PUT == (int)CARDASK_BIOS_PUT &&
               (int)ZY__CARD_BIOS_REMOVE == (int)CARDASK_BIOS_REMOVE, "its five kinds");
_Static_assert((int)ZY__CARD_MOVED_FROM == (int)CARDASK_MOVED_FROM && (int)ZY__CARD_MOVED == (int)CARDASK_MOVED &&
               ZY__CARD_PATH_MAX == CARDASK_SEND_PATH_MAX,
               "a move's two kinds and a path's most bytes in a record, in the library and in the system");
_Static_assert((int)ZY__CARD_SEND_PATH == (int)CARDASK_SEND_PATH && (int)ZY__CARD_SEND == (int)CARDASK_SEND &&
               (int)ZY__SEND_PART == (int)CARDASK_SEND_PART && (int)ZY__SEND_NONE == (int)CARDASK_SEND_NONE &&
               (int)ZY__SEND_REFUSED == (int)CARDASK_SEND_REFUSED && ZY_SEND_MOST == CARDASK_SEND_MOST,
               "a send's two kinds, its three other ends and its most paths, in the library and in the system");
_Static_assert((int)ZY_CARD_DONE == CARDASK_DONE && (int)ZY_CARD_OWN == CARDASK_OWN && (int)ZY_CARD_BAD_NAME == CARDASK_BAD_NAME &&
               (int)ZY_CARD_EXISTS == CARDASK_EXISTS && (int)ZY_CARD_NOT_THERE == CARDASK_NOT_THERE &&
               (int)ZY_CARD_NOT_EMPTY == CARDASK_NOT_EMPTY && (int)ZY_CARD_NOT_PLAIN == CARDASK_NOT_PLAIN &&
               (int)ZY_CARD_NOT_BIOS == CARDASK_NOT_BIOS && (int)ZY_CARD_TOO_LARGE == CARDASK_TOO_LARGE &&
               (int)ZY_CARD_NO_ROOM == CARDASK_NO_ROOM && (int)ZY_CARD_NO_SOURCE == CARDASK_NO_SOURCE &&
               (int)ZY_CARD_GONE == CARDASK_GONE && (int)ZY_CARD_BUSY == CARDASK_BUSY && (int)ZY_CARD_FAILED == CARDASK_FAILED &&
               (int)ZY_CARD_NOT_ALLOWED == CARDASK_RESULTS, "a result, in the library and in the system");

/* What became of the request `id`: no word of it in the round it was asked
 * in, and in the next one event, ZY_EV_CARD_DONE with its number */
static bool card_done(zy_app *app, unsigned id, zy_card_result want)
{
	zy_event ev;
	bool ok = id != 0;

	while (zy_poll(app, &ev))
		if (ev.type == ZY_EV_CARD_DONE) ok = false;
	if (!zy_poll(app, &ev) || ev.type != ZY_EV_CARD_DONE || ev.id != id || ev.result != want) {
		if (ok) printf("       request %u: type %d, id %u, %s (wanted: %s)\n", id, (int)ev.type, ev.id,
		               zy_card_result_text(ev.result), zy_card_result_text(want));
		ok = false;
	}
	while (zy_poll(app, &ev))
		if (ev.type == ZY_EV_CARD_DONE) ok = false;
	return ok;
}

/* A call that says 0 at once, and why */
static bool card_no(zy_app *app, unsigned id, zy_card_result why)
{
	zy_event ev;
	bool ok = id == 0 && zy_card_refused(app) == why && zy_error()[0];
	int round;

	/* ...and nothing was asked: no event comes of it */
	for (round = 0; round < 3; round++)
		while (zy_poll(app, &ev))
			if (ev.type == ZY_EV_CARD_DONE) ok = false;
	return ok;
}

static void wipe(const char *path)
{
	char cmd[900];

	snprintf(cmd, sizeof cmd, "rm -rf '%s'", path);
	if (system(cmd) != 0) printf("       %s is left\n", path);
}

/* Whether `dir` has an entry written exactly `name`, as the folder reads */
static bool spelled_at(const char *dir, const char *name)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	bool has = false;

	while (d && (e = readdir(d))) has = has || strcmp(e->d_name, name) == 0;
	if (d) closedir(d);
	return has;
}

static bool is_folder_at(const char *dir, const char *name)
{
	char path[900];
	struct stat st;

	path_in(path, sizeof path, dir, name);
	return lstat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static void card_changes(const char *facts_dir, const char *scratch)
{
	static const char *const NAMES[] = {
		"Comics", "My Photos", "fotos 2024", "a.b", "Roms 2", "ZyperOSS", "x~y", "REPORT~A", "Received", "com0", "Con2",
		"", "a/b", "a\\b", "a:b", "a*b", "a?b", "a\"b", "a<b", "a>b", "a|b", "a\nb", "a\x7f", " lead", "trail ", "dot.",
		"\xff", "\xc0\xaf", "\xed\xa0\x80", "DEVELO~1", "ZYPERO~1.NEX", "A~1", "EMUL~12",
		".hidden", ".", "..", "ZyperOS", "zyperos", "ZYPEROS.next", "zyperos.PREV", "ZyperOS.", "ZyperOS.x y", "TortOS",
		"Apps", "APPS", "Developer", "developer", "Emulators", "Bios", "BIOS", "Ports", "ports", "Roms", "roms", "Saves",
		"saves", "Music", "Audiobooks", "Videos", "Menu Music", "menu music", "Save States", "Cheats", "Collections",
		"Screenshots", "Licenses", "Borders", "Overlays", "System Volume Information", "Card", "Card 2", "card 2",
		"CON", "nul", "Com1", "LPT9", "aux", "PRN", "COM", "LPT10",
	};
	zy_config cfg = { .api = 1 };
	char *base = SDL_GetBasePath(), manifest[700], card[700], card2[700], path[900], from[900], log[200] = "";
	unsigned long long total = 0, room = 0;
	const char *name, *system_of;
	unsigned char rec[CARDASK_RECORD], said[CARDASK_SAID];
	struct cardask ask;
	struct zy_modal modal;
	bool on_card, ok;
	zy_event ev;
	zy_app *app;
	unsigned id, other;
	size_t i, n;
	int fd, ask_fd, said_fd, frame;

	printf("what the system changes on a card\n");
	if (!base) { OK(false, "SDL does not say where the program is"); return; }
	n = strlen(base);
	while (n > 1 && base[n - 1] == '/') base[--n] = '\0';
	path_in(manifest, sizeof manifest, base, "zyper.manifest");
	path_in(card, sizeof card, base, ".zyper/card");
	path_in(card2, sizeof card2, base, ".zyper/card2");
	wipe(card);
	wipe(card2);
	unsetenv("ZY_FACTS");
	unsetenv("ZY_APP_DIR");
	unsetenv("ZY_DATA_DIR");
	unsetenv("ZY_ALLOWED");
	unsetenv("ZY_MEDIA_DIR");
	unsetenv("ZY_CARD2");
	unsetenv("ZY_CARD_ROOM");
	unsetenv("ZY_CARD_ASK");
	unsetenv("ZY_CARD_SAID");

	/* The names: the library's own copy of the table against the system's */
	ok = true;
	for (i = 0; i < sizeof NAMES / sizeof NAMES[0]; i++) {
		const enum cardask_name is = cardask_name_new(NAMES[i]), there = cardask_name_there(NAMES[i]);
		const zy_card_result mine = zy__card_name_new(NAMES[i]), mine_there = zy__card_name_there(NAMES[i]);

		if (zy_card_own(NULL, NAMES[i]) == cardown_free(NAMES[i]) ||
		    (is == CARDASK_NAME_OK) != (mine == ZY_CARD_DONE) || (is == CARDASK_NAME_OWN) != (mine == ZY_CARD_OWN) ||
		    (there == CARDASK_NAME_OK) != (mine_there == ZY_CARD_DONE) || (there == CARDASK_NAME_OWN) != (mine_there == ZY_CARD_OWN)) {
			printf("       \"%s\": the library and the system do not say the same of it\n", NAMES[i]);
			ok = false;
		}
	}
	OK(ok && zy_card_own(NULL, NULL) && zy_card_own(NULL, "ZyperOS.next") && zy_card_own(NULL, "saves") &&
	   zy_card_own(NULL, ".x") && !zy_card_own(NULL, "Comics"),
	   "zy_card_own, and what the library takes as a name at a card's top: the system's own answer for each of %d names "
	   "(the one table in three cases, every sign no card takes, FAT's short names, Windows's)", (int)(sizeof NAMES / sizeof NAMES[0]));
	ok = cardask_bios_count() > 0;
	for (i = 0; zy_card_bios_list(NULL, (int)i, &name, &system_of, &on_card); i++)
		if (!cardask_bios_name((int)i) || strcmp(name, cardask_bios_name((int)i)) != 0 ||
		    strcmp(system_of, cardask_bios_system((int)i)) != 0 || on_card || cardask_bios(name) != (int)i)
			ok = false;
	OK(ok && (int)i == cardask_bios_count() && !zy_card_bios_list(NULL, (int)i, &name, &system_of, NULL) && !name &&
	   zy_card_bios_known(NULL, "SCPH5501.BIN", &system_of) && strcmp(system_of, "PlayStation") == 0 &&
	   zy_card_bios_known(NULL, "dc/DC_boot.bin", NULL) && !zy_card_bios_known(NULL, "pico8_64", &system_of) && !system_of &&
	   !zy_card_bios_known(NULL, "PICO-8/pico8_64", NULL) && !zy_card_bios_known(NULL, NULL, NULL),
	   "the BIOS names: the library's list is the system's, name for name and system for system (%d), known in any "
	   "case, and nothing else is one", (int)i);

	/* An app with one card folder has no card to ask about */
	write_file(manifest, "zyper-pack 1\nid check\nfolder Check Books\n");
	if (!(app = zy_open(&cfg))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(card_no(app, zy_card_top_make(app, ZY_DIR_CARD, "Comics"), ZY_CARD_NOT_ALLOWED) &&
	   card_no(app, zy_card_bios_remove(app, "scph5501.bin"), ZY_CARD_NOT_ALLOWED) && !is_folder_at(base, "media/Check Books/Comics"),
	   "an app with one card folder and no card permission: 0 at once, \"no card permission\": %s", zy_error());
	zy_close(app);

	/* The stand-in */
	write_file(manifest, "zyper-pack 1\nid check\nasks card To show your files\n");
	setenv("ZY_CARD_ROOM", "32000000000,1500000", 1);
	if (!(app = zy_open(&cfg))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(zy_dir(app, ZY_DIR_CARD) && strcmp(zy_dir(app, ZY_DIR_CARD), card) == 0 && !zy_dir(app, ZY_DIR_CARD2) &&
	   zy_card_room(app, ZY_DIR_CARD, &total, &room) && total == 32000000000ull && room == 1500000 &&
	   !zy_card_room(app, ZY_DIR_CARD2, &total, &room),
	   "on a computer the card is the stand-in .zyper/card, with no second card where there is no .zyper/card2; "
	   "ZY_CARD_ROOM says its room for a check");
	unsetenv("ZY_CARD_ROOM");

	id = zy_card_top_make(app, ZY_DIR_CARD, "Comics");
	other = zy_card_top_make(app, ZY_DIR_CARD, "Second");
	OK(id != 0 && other == 0 && zy_card_refused(app) == ZY_CARD_BUSY && strstr(zy_error(), "still at work"),
	   "zy_card_top_make returns at once with the request's number; a second call before its event: 0, busy");
	OK(card_done(app, id, ZY_CARD_DONE) && is_folder_at(card, "Comics") && !is_folder_at(card, "Second"),
	   "its result is an event on a later round of the loop, ZY_EV_CARD_DONE with that number: done, the folder is there");
	OK(card_done(app, zy_card_top_make(app, ZY_DIR_CARD, "comics"), ZY_CARD_EXISTS),
	   "the same name in another case: the name is taken");
	OK(card_no(app, zy_card_top_make(app, ZY_DIR_CARD, "ZyperOS.next"), ZY_CARD_OWN) && !is_folder_at(card, "ZyperOS.next") &&
	   card_no(app, zy_card_top_make(app, ZY_DIR_CARD, "Developer"), ZY_CARD_OWN) &&
	   card_no(app, zy_card_top_make(app, ZY_DIR_CARD, "roms"), ZY_CARD_OWN) &&
	   card_no(app, zy_card_top_make(app, ZY_DIR_CARD, ".keys"), ZY_CARD_OWN) && !is_folder_at(card, ".keys"),
	   "a name that is ZyperOS's: 0 at once from the library's own copy of the table, nothing asked, nothing made");
	OK(card_no(app, zy_card_top_make(app, ZY_DIR_CARD, "a:b"), ZY_CARD_BAD_NAME) &&
	   card_no(app, zy_card_top_make(app, ZY_DIR_CARD, "DEVELO~1"), ZY_CARD_BAD_NAME) &&
	   card_no(app, zy_card_top_make(app, ZY_DIR_CARD, ""), ZY_CARD_BAD_NAME) &&
	   card_no(app, zy_card_top_make(app, ZY_DIR_CARD, NULL), ZY_CARD_BAD_NAME),
	   "a name no card takes, a FAT short name, no name: 0 at once");
	OK(card_no(app, zy_card_top_make(app, ZY_DIR_CARD2, "Comics"), ZY_CARD_GONE) &&
	   card_no(app, zy_card_top_make(app, ZY_DIR_DATA, "Comics"), ZY_CARD_GONE),
	   "on a card the app has not now, or a folder that is no card: 0 at once");

	/* To its own name in other capitals: the new spelling is what the
	 * folder reads back, on a disk that takes the two as one name too */
	OK(card_done(app, zy_card_top_rename(app, ZY_DIR_CARD, "Comics", "COMICS"), ZY_CARD_DONE) && spelled_at(card, "COMICS") &&
	   !spelled_at(card, "Comics") && !spelled_at(card, ".zyper-aside") &&
	   card_done(app, zy_card_top_rename(app, ZY_DIR_CARD, "COMICS", "Comics"), ZY_CARD_DONE) && spelled_at(card, "Comics") &&
	   !spelled_at(card, "COMICS"),
	   "a rename to the name's own other capitals: the folder reads back the new spelling, and back again");
	OK(card_done(app, zy_card_top_rename(app, ZY_DIR_CARD, "Comics", "Books"), ZY_CARD_DONE) && is_folder_at(card, "Books") &&
	   !is_folder_at(card, "Comics"), "zy_card_top_rename: done");
	/* The check's own hand at the card's top, as whoever fills a card has
	 * one: the write bit for it, and the box's rules again after */
	chmod(card, 0755);
	path_in(path, sizeof path, card, "Saves");
	mkdir(path, 0755);
	path_in(path, sizeof path, card, "lnk");
	if (symlink("Books", path) != 0) OK(false, "the check's own link: %s", strerror(errno));
	zy__standin_modes(app);
	OK(card_no(app, zy_card_top_rename(app, ZY_DIR_CARD, "Saves", "Old"), ZY_CARD_OWN) &&
	   card_no(app, zy_card_top_rename(app, ZY_DIR_CARD, "Books", "Saves"), ZY_CARD_OWN) &&
	   card_no(app, zy_card_top_rename(app, ZY_DIR_CARD, "Books", "ZyperOS.next"), ZY_CARD_OWN) &&
	   card_no(app, zy_card_top_rename(app, ZY_DIR_CARD, "Books", "a/b"), ZY_CARD_BAD_NAME) && is_folder_at(card, "Books") &&
	   is_folder_at(card, "Saves"),
	   "one of the system's folders renamed, or a folder renamed to one of the system's names: 0 at once");
	OK(card_done(app, zy_card_top_rename(app, ZY_DIR_CARD, "Nothing", "x"), ZY_CARD_NOT_THERE) &&
	   card_done(app, zy_card_top_rename(app, ZY_DIR_CARD, "lnk", "lnk2"), ZY_CARD_NOT_PLAIN) &&
	   card_done(app, zy_card_top_make(app, ZY_DIR_CARD, "Other"), ZY_CARD_DONE) &&
	   card_done(app, zy_card_top_rename(app, ZY_DIR_CARD, "Other", "BOOKS"), ZY_CARD_EXISTS) && is_folder_at(card, "Other"),
	   "nothing there by that name, a link, and a name that is taken: each its result, nothing replaced");
	path_in(path, sizeof path, card, "Books/page");
	write_file(path, "a page");
	OK(card_done(app, zy_card_top_remove(app, ZY_DIR_CARD, "Books"), ZY_CARD_NOT_EMPTY) && file_is(path, "a page") &&
	   card_done(app, zy_card_top_remove(app, ZY_DIR_CARD, "Other"), ZY_CARD_DONE) && !is_folder_at(card, "Other") &&
	   card_done(app, zy_card_top_remove(app, ZY_DIR_CARD, "lnk"), ZY_CARD_NOT_PLAIN) &&
	   card_done(app, zy_card_top_remove(app, ZY_DIR_CARD, "Other"), ZY_CARD_NOT_THERE) &&
	   card_no(app, zy_card_top_remove(app, ZY_DIR_CARD, "Saves"), ZY_CARD_OWN) && is_folder_at(card, "Saves"),
	   "zy_card_top_remove: a folder with a file in it stays, an empty one goes, a link and the system's own never");

	/* Bios */
	chmod(card, 0755);
	path_in(path, sizeof path, card, "Downloads");
	mkdir(path, 0755);
	zy__standin_modes(app);
	path_in(from, sizeof from, card, "Downloads/ps1.bin");
	write_file(from, "a BIOS");
	OK(card_done(app, zy_card_bios_put(app, from, "SCPH5501.bin", false), ZY_CARD_DONE), "zy_card_bios_put: done");
	path_in(path, sizeof path, card, "Bios/scph5501.bin");
	ok = file_is(path, "a BIOS");
	write_file(from, "another");
	OK(ok && card_done(app, zy_card_bios_put(app, from, "scph5501.bin", false), ZY_CARD_EXISTS) && file_is(path, "a BIOS") &&
	   card_done(app, zy_card_bios_put(app, from, "scph5501.bin", true), ZY_CARD_DONE) && file_is(path, "another"),
	   "the file is in Bios under the name the list spells; put again it stays (the name is taken) unless `replace` says it goes");
	ok = false;
	for (i = 0; zy_card_bios_list(app, (int)i, &name, NULL, &on_card); i++)
		if (on_card != (strcmp(name, "scph5501.bin") == 0)) break;
		else ok = true;
	OK(ok && (int)i == cardask_bios_count(), "zy_card_bios_list says which of the names the card has: that one, and no other");
	OK(card_no(app, zy_card_bios_put(app, from, "pico8_64", true), ZY_CARD_NOT_BIOS) &&
	   card_no(app, zy_card_bios_put(app, from, "PICO-8/pico8_64", true), ZY_CARD_NOT_BIOS) &&
	   card_no(app, zy_card_bios_put(app, from, "ps1.bin", true), ZY_CARD_NOT_BIOS) &&
	   card_no(app, zy_card_bios_remove(app, "freej2me_plus-lr.jar"), ZY_CARD_NOT_BIOS),
	   "a name no system lists as its BIOS, a program's among them: 0 at once");
	path_in(path, sizeof path, card, "Downloads/../Downloads/ps1.bin");
	OK(card_no(app, zy_card_bios_put(app, "/etc/hosts", "scph5501.bin", true), ZY_CARD_NO_SOURCE) &&
	   card_no(app, zy_card_bios_put(app, path, "scph5501.bin", true), ZY_CARD_NO_SOURCE) &&
	   card_no(app, zy_card_bios_put(app, card, "scph5501.bin", true), ZY_CARD_NO_SOURCE) &&
	   card_no(app, zy_card_bios_put(app, NULL, "scph5501.bin", true), ZY_CARD_NO_SOURCE),
	   "a file to copy that is on none of the app's cards, or whose path steps up: 0 at once");
	path_in(path, sizeof path, card, "Downloads/link.bin");
	if (symlink("/etc/hosts", path) != 0) OK(false, "the check's own link: %s", strerror(errno));
	ok = card_done(app, zy_card_bios_put(app, path, "bios7.bin", false), ZY_CARD_NO_SOURCE);
	path_in(path, sizeof path, card, "Downloads/huge.bin");
	if ((fd = open(path, O_WRONLY | O_CREAT, 0644)) < 0 || ftruncate(fd, (off_t)CARDASK_BIOS_MOST + 1) != 0) ok = false;
	if (fd >= 0) close(fd);
	OK(ok && card_done(app, zy_card_bios_put(app, path, "bios7.bin", false), ZY_CARD_TOO_LARGE) &&
	   card_done(app, zy_card_bios_put(app, from, "dc/dc_boot.bin", false), ZY_CARD_DONE),
	   "a link is not read, a file of 64 MB and a byte is too large, and a name with a folder of its own has it made");
	unlink(path);
	path_in(path, sizeof path, card, "Bios/dc/dc_boot.bin");
	OK(file_is(path, "another") && card_done(app, zy_card_bios_remove(app, "DC/dc_boot.bin"), ZY_CARD_DONE) &&
	   access(path, F_OK) != 0 && card_done(app, zy_card_bios_remove(app, "dc/dc_boot.bin"), ZY_CARD_NOT_THERE),
	   "zy_card_bios_remove: done, and then nothing there by that name");

	/* A question or the keyboard is open: the answer waits for its end */
	id = zy_card_top_make(app, ZY_DIR_CARD, "While Asked");
	zy__modal_open(app, &modal);
	ok = id != 0;
	for (frame = 0; frame < 3; frame++)
		while (zy_poll(app, &ev))
			if (ev.type == ZY_EV_CARD_DONE) ok = false;
	zy__modal_close(app, &modal);
	OK(ok && zy_poll(app, &ev) && ev.type == ZY_EV_CARD_DONE && ev.id == id && ev.result == ZY_CARD_DONE,
	   "a result that comes while a question or the keyboard is open is the app's event once it has closed");
	zy_close(app);

	/* The second card of the stand-in: how it starts, and a script's lines */
	setenv("ZY_CARD2", "out", 1);
	if (!(app = zy_open(&cfg))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(!zy_dir(app, ZY_DIR_CARD2) && is_folder_at(base, ".zyper/card2") &&
	   card_no(app, zy_card_top_make(app, ZY_DIR_CARD2, "On Two"), ZY_CARD_GONE),
	   "ZY_CARD2=out: the stand-in has a second card, and it is out");
	zy_close(app);
	setenv("ZY_CARD2", "in", 1);
	if (!(app = zy_open(&cfg))) { OK(false, "zy_open: %s", zy_error()); return; }
	chmod(card2, 0755);
	path_in(from, sizeof from, card2, "Dumps");
	mkdir(from, 0755);
	zy__standin_modes(app);
	path_in(from, sizeof from, card2, "Dumps/arm7.bin");
	write_file(from, "from two");
	path_in(path, sizeof path, card, "Bios/bios7.bin");
	OK(zy_dir(app, ZY_DIR_CARD2) && strcmp(zy_dir(app, ZY_DIR_CARD2), card2) == 0 &&
	   card_done(app, zy_card_top_make(app, ZY_DIR_CARD2, "On Two"), ZY_CARD_DONE) && is_folder_at(card2, "On Two") &&
	   !is_folder_at(card, "On Two") && card_done(app, zy_card_bios_put(app, from, "bios7.bin", false), ZY_CARD_DONE) &&
	   file_is(path, "from two"),
	   "ZY_CARD2=in: .zyper/card2 is the second card, a folder is made at its own top, and a file of it goes into the "
	   "system card's Bios");
	zy_close(app);
	unsetenv("ZY_CARD2");
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, "2 card2 out\n+2 card2 in\n+1 card2 in\n+3 CARD2 OUT\n+1 quit\n"))) {
		OK(false, "zy_open with a script: %s", zy_error());
		return;
	}
	ok = zy_dir(app, ZY_DIR_CARD2) != NULL;
	for (frame = 1; frame <= 10; frame++) {
		while (zy_poll(app, &ev)) {
			const size_t at = strlen(log);

			if (ev.type == ZY_EV_CARD) snprintf(log + at, sizeof log - at, " %d:%s", frame, zy_dir(app, ZY_DIR_CARD2) ? "in" : "out");
			else snprintf(log + at, sizeof log - at, " %d:%s", frame, ev.type == ZY_EV_QUIT ? "Q" : "?");
		}
		zy_present(app);
	}
	OK(ok && strcmp(log, " 2:out 4:in 8:out 9:Q") == 0,
	   "a script's `card2 out` and `card2 in`: ZY_EV_CARD once each time the card moves, none for a card that is "
	   "where it is told to be:%s", log);
	zy_close(app);
	app = open_scripted(facts_dir, "pixel2.txt", scratch, "2 card2 sideways\n");
	OK(!app && strstr(zy_error(), "line 1"), "`card2` with neither in nor out is no step: %s", zy_error());
	if (app) zy_close(app);
	unlink(manifest);
	wipe(card);
	wipe(card2);

	/* Whoever starts the app on a computer and says its folders (`zyper
	 * run`) says where the stand-in is */
	path_in(path, sizeof path, scratch, "run-app");
	mkdir(path, 0755);
	setenv("ZY_APP_DIR", path, 1);
	path_in(path, sizeof path, scratch, "run-build");
	wipe(path);
	mkdir(path, 0755);
	setenv("ZY_CARDS_DIR", path, 1);
	path_in(from, sizeof from, scratch, "run-build/data");
	mkdir(from, 0755);
	setenv("ZY_DATA_DIR", from, 1);
	path_in(from, sizeof from, scratch, "run-media");
	mkdir(from, 0755);
	setenv("ZY_MEDIA_DIR", from, 1);
	setenv("ZY_ALLOWED", "card", 1);
	setenv("ZY_CARD2", "in", 1);
	path_in(card, sizeof card, scratch, "run-build/card");
	path_in(card2, sizeof card2, scratch, "run-build/card2");
	app = open_as(facts_dir, "pixel2.txt");
	OK(app && zy_dir(app, ZY_DIR_CARD) && strcmp(zy_dir(app, ZY_DIR_CARD), card) == 0 && zy_dir(app, ZY_DIR_CARD2) &&
	   strcmp(zy_dir(app, ZY_DIR_CARD2), card2) == 0 &&
	   card_done(app, zy_card_top_make(app, ZY_DIR_CARD, "Comics"), ZY_CARD_DONE) && is_folder_at(card, "Comics") &&
	   card_done(app, zy_card_top_make(app, ZY_DIR_CARD2, "Songs"), ZY_CARD_DONE) && is_folder_at(card2, "Songs"),
	   "started with its folders said and ZY_CARDS_DIR (`zyper run`): the stand-in is that folder's card and card2, "
	   "and a change is done there");
	if (app) sends(app, card, card2);
	if (app) zy_close(app);
	setenv("ZY_ALLOWED", "rumble", 1);
	app = open_as(facts_dir, "pixel2.txt");
	OK(app && !zy_dir(app, ZY_DIR_CARD) && card_no(app, zy_card_top_make(app, ZY_DIR_CARD, "More"), ZY_CARD_NOT_ALLOWED),
	   "and none for an app that was not allowed the card");
	if (app) zy_close(app);
	unsetenv("ZY_CARDS_DIR");
	unsetenv("ZY_CARD2");

	/* On a handheld: the two pipes. The check is the system here: it reads
	 * what the library wrote with the system's own reader, and answers. */
	path_in(path, sizeof path, scratch, "ask-app");
	mkdir(path, 0755);
	setenv("ZY_APP_DIR", path, 1);
	path_in(path, sizeof path, scratch, "ask-data");
	mkdir(path, 0755);
	setenv("ZY_DATA_DIR", path, 1);
	path_in(path, sizeof path, scratch, "ask-media");
	wipe(path);
	mkdir(path, 0755);
	setenv("ZY_MEDIA_DIR", path, 1);
	path_in(card, sizeof card, scratch, "ask-media/Card");
	mkdir(card, 0755);
	path_in(path, sizeof path, scratch, "ask-media/.cards");
	mkdir(path, 0755);
	path_in(path, sizeof path, scratch, "ask-media/.cards/ask");
	path_in(from, sizeof from, scratch, "ask-media/.cards/said");
	ask_fd = mkfifo(path, 0600) == 0 ? open(path, O_RDONLY | O_NONBLOCK) : -1;
	said_fd = mkfifo(from, 0600) == 0 ? open(from, O_RDWR | O_NONBLOCK) : -1;
	if (ask_fd < 0 || said_fd < 0) { OK(false, "the check's own pipes: %s", strerror(errno)); return; }
	setenv("ZY_ALLOWED", "card", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(card_no(app, zy_card_top_make(app, ZY_DIR_CARD, "Comics"), ZY_CARD_FAILED) && strstr(zy_error(), "ZY_CARD_ASK"),
	   "in a box with no pipes named: 0, and the words say what is missing");
	zy_close(app);
	setenv("ZY_CARD_ASK", path, 1);
	setenv("ZY_CARD_SAID", from, 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	id = zy_card_top_rename(app, ZY_DIR_CARD, "My Comics", "Comics");
	OK(id != 0 && read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec && cardask_read(rec, &ask) && ask.what == CARDASK_RENAME &&
	   ask.card == 0 && !ask.replace && ask.id == id && strcmp(ask.a, "My Comics") == 0 && strcmp(ask.b, "Comics") == 0 &&
	   read(ask_fd, rec, 1) < 0,
	   "on a handheld a request is one record in the pipe ZY_CARD_ASK names, and the system's own reader takes it: a rename");
	OK(!zy_poll(app, &ev) && !zy_poll(app, &ev) && zy_card_top_make(app, ZY_DIR_CARD, "More") == 0 &&
	   zy_card_refused(app) == ZY_CARD_BUSY && read(ask_fd, rec, 1) < 0,
	   "no event before the system answers, however many rounds go by, and no second request meanwhile");
	cardask_said(said, id + 7, CARDASK_DONE);
	ok = write(said_fd, said, sizeof said) == (ssize_t)sizeof said && !zy_poll(app, &ev);
	cardask_said(said, id, CARDASK_EXISTS);
	ok = ok && write(said_fd, said, 3) == 3 && !zy_poll(app, &ev) && write(said_fd, said + 3, 5) == 5;
	OK(ok && zy_poll(app, &ev) && ev.type == ZY_EV_CARD_DONE && ev.id == id && ev.result == ZY_CARD_EXISTS && !zy_poll(app, &ev),
	   "an answer for another number is none; the request's own, read in two pieces, is its event: the name is taken");
	path_in(path, sizeof path, card, "Downloads/Sega/saturn.bin");
	id = zy_card_bios_put(app, path, "Saturn_BIOS.bin", true);
	OK(id != 0 && read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec && cardask_read(rec, &ask) && ask.what == CARDASK_BIOS_PUT &&
	   ask.card == 0 && ask.replace && strcmp(ask.a, "saturn_bios.bin") == 0 && strcmp(ask.b, "Downloads/Sega/saturn.bin") == 0,
	   "a BIOS file put: its name as the list spells it, and the file to copy as a path under its card's top, never the "
	   "box's own path");
	cardask_said(said, id, CARDASK_NO_SOURCE);
	ok = write(said_fd, said, sizeof said) == (ssize_t)sizeof said;
	OK(ok && zy_poll(app, &ev) && ev.type == ZY_EV_CARD_DONE && ev.id == id && ev.result == ZY_CARD_NO_SOURCE,
	   "and the system's answer for it");
	{
		/* A send to another handheld, asked of the system on the same
		 * pipes: the list a path a record, then the request */
		static const struct { int said; zy_send_result end; const char *what; } ENDS[] = {
			{ CARDASK_DONE, ZY_SEND_SENT, "all were sent" }, { CARDASK_SEND_NONE, ZY_SEND_NONE, "none was" },
			{ CARDASK_SEND_REFUSED, ZY_SEND_REFUSED, "refused" }, { CARDASK_BUSY, ZY_SEND_REFUSED, "an answer that is no send's (busy): refused" },
			{ CARDASK_FAILED, ZY_SEND_REFUSED, "an answer that is no send's (failed): refused" },
		};
		char one[1200], two[1200];
		const char *list[2];
		unsigned sid;
		size_t k;
		FILE *f;

		path_in(one, sizeof one, card, "Trip");
		mkdir(one, 0755);
		path_in(one, sizeof one, card, "Trip/day one.jpg");
		if ((f = fopen(one, "w"))) { fputs("a picture", f); fclose(f); }
		path_in(two, sizeof two, card, "notes.txt");
		if ((f = fopen(two, "w"))) { fputs("notes", f); fclose(f); }
		list[0] = one;
		list[1] = two;
		unsetenv("ZY_SEND");
		OK(!zy_send_can(app) && zy_send(app, list, 2) == 0 && read(ask_fd, rec, 1) < 0,
		   "with no word from the system that it sends for an app: zy_send_can says no, and nothing is asked");
		setenv("ZY_SEND", "ask", 1);
		OK(zy_send_can(app), "ZY_SEND=ask in a box with the card's pipes: the system takes a send from this app");
		sid = zy_send(app, list, 2);
		ok = sid != 0 && read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec && cardask_read(rec, &ask) &&
		     ask.what == CARDASK_SEND_PATH && ask.card == 0 && strcmp(ask.a, "+") == 0 && strcmp(ask.b, one) == 0;
		id = ask.id;
		ok = ok && read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec && cardask_read(rec, &ask) &&
		     ask.what == CARDASK_SEND_PATH && ask.id == id && strcmp(ask.b, two) == 0;
		ok = ok && read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec && cardask_read(rec, &ask) &&
		     ask.what == CARDASK_SEND && ask.id == id && cardask_send_count(&ask) == 2 && !ask.b[0] && read(ask_fd, rec, 1) < 0;
		OK(ok, "a send is its list, one path a record as the app names it, and then the request with their count, all "
		       "with one number: the system's own reader takes each");
		OK(!zy_poll(app, &ev) && !zy_poll(app, &ev) && zy_send(app, list, 1) == 0 &&
		   zy_card_top_make(app, ZY_DIR_CARD, "More") == 0 && zy_card_refused(app) == ZY_CARD_BUSY && read(ask_fd, rec, 1) < 0,
		   "no event before the system answers; no second send and no change of the card meanwhile");
		cardask_said(said, id + 3, CARDASK_DONE);
		ok = write(said_fd, said, sizeof said) == (ssize_t)sizeof said && !zy_poll(app, &ev);
		cardask_said(said, id, CARDASK_SEND_PART);
		ok = ok && write(said_fd, said, sizeof said) == (ssize_t)sizeof said;
		OK(ok && zy_poll(app, &ev) && ev.type == ZY_EV_SEND_DONE && ev.id == sid && ev.send == ZY_SEND_PART && !zy_poll(app, &ev),
		   "an answer for another number is none; the request's own is the send's one event, with the number zy_send gave: some were sent");
		for (k = 0; k < sizeof ENDS / sizeof *ENDS; k++) {
			sid = zy_send(app, list, 1);
			ok = sid != 0 && read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec && cardask_read(rec, &ask) &&
			     ask.what == CARDASK_SEND_PATH;
			id = ask.id;
			ok = ok && read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec && cardask_read(rec, &ask) &&
			     ask.what == CARDASK_SEND && ask.id == id && cardask_send_count(&ask) == 1;
			cardask_said(said, id, ENDS[k].said);
			ok = ok && write(said_fd, said, sizeof said) == (ssize_t)sizeof said;
			OK(ok && zy_poll(app, &ev) && ev.type == ZY_EV_SEND_DONE && ev.id == sid && ev.send == ENDS[k].end && !zy_poll(app, &ev),
			   "the system's answer: %s", ENDS[k].what);
		}
		OK(zy_card_top_make(app, ZY_DIR_CARD, "After") != 0 && read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec &&
		   cardask_read(rec, &ask) && ask.what == CARDASK_MAKE,
		   "after a send's end the pipes take a change of the card again");
		cardask_said(said, ask.id, CARDASK_DONE);
		ok = write(said_fd, said, sizeof said) == (ssize_t)sizeof said;
		OK(ok && zy_poll(app, &ev) && ev.type == ZY_EV_CARD_DONE, "and its answer is a card's event, not a send's");
		{
			/* "This is there now": two records with one number, and no
			 * answer is waited for, also while a change of the card is at work */
			char was[700], is[700];

			path_in(was, sizeof was, card, "Moved-from.txt");
			path_in(is, sizeof is, card, "Moved-to.txt");
			if ((f = fopen(is, "w"))) { fputs("x", f); fclose(f); }
			ok = zy_moved(app, was, is) && read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec && cardask_read(rec, &ask) &&
			     ask.what == CARDASK_MOVED_FROM && ask.card == 0 && strcmp(ask.a, "+") == 0 && strcmp(ask.b, was) == 0;
			id = ask.id;
			ok = ok && read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec && cardask_read(rec, &ask) &&
			     ask.what == CARDASK_MOVED && ask.id == id && strcmp(ask.a, "f") == 0 && strcmp(ask.b, is) == 0 && read(ask_fd, rec, 1) < 0;
			OK(ok && !zy_poll(app, &ev), "a move said: where it was, then where it is and that it is a file, with one number; no event comes of it");
			unlink(is);
			mkdir(is, 0755);
			ok = zy_card_top_make(app, ZY_DIR_CARD, "While") != 0 && read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec &&
			     cardask_read(rec, &ask) && ask.what == CARDASK_MAKE;
			sid = ask.id;
			ok = ok && zy_moved(app, was, is) && read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec && cardask_read(rec, &ask) &&
			     ask.what == CARDASK_MOVED_FROM && ask.id != sid;
			id = ask.id;
			ok = ok && read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec && cardask_read(rec, &ask) &&
			     ask.what == CARDASK_MOVED && ask.id == id && strcmp(ask.a, "d") == 0;
			cardask_said(said, sid, CARDASK_DONE);
			ok = ok && write(said_fd, said, sizeof said) == (ssize_t)sizeof said;
			OK(ok && zy_poll(app, &ev) && ev.type == ZY_EV_CARD_DONE && !zy_poll(app, &ev),
			   "a folder's move says a folder; it is said while a change of the card is at work, with a number of its own, and the change's answer is still the change's");
			rmdir(is);
			path_in(is, sizeof is, card, "Moved-nowhere.txt");
			OK(!zy_moved(app, was, is) && read(ask_fd, rec, 1) < 0, "a move the library refuses is not said to the system at all");
			{
				/* A place where no app moves a thing: nothing is told, and
				 * the run's list stays whole. A place an app writes and the
				 * system cannot follow: the system is told that a move is
				 * missing. Something is at the new place each time. */
				char other[700];
				int told = 0;

				path_in(is, sizeof is, card, "Moved-to.txt");
				if ((f = fopen(is, "w"))) { fputs("x", f); fclose(f); }
				snprintf(other, sizeof other, "%s/loaded.bin", zy_dir(app, ZY_DIR_DATA));
				ok = !zy_moved(app, other, is) && read(ask_fd, rec, 1) < 0;
				path_in(other, sizeof other, card, "Emulators/core.so");
				ok = ok && !zy_moved(app, other, is) && read(ask_fd, rec, 1) < 0;
				path_in(other, sizeof other, card, "Roms/SNES");
				ok = ok && !zy_moved(app, other, is) && read(ask_fd, rec, 1) < 0;
				OK(ok, "a file brought from the app's own folder, one from a folder the app only reads, a system's folder in a games root: refused, "
				       "and nothing is told: the move never was, and the run stays whole");
				path_in(other, sizeof other, card, "Music/.trash/song.mp3");
				ok = !zy_moved(app, other, is);
				while (read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec)
					told += cardask_read(rec, &ask) && ask.what == CARDASK_MOVED_FROM && strcmp(ask.a, "!") == 0;
				OK(ok && told == 1, "a file moved out of a hidden folder, which an app can do and the system cannot follow: refused, and the system is told that a move is missing");
				unlink(is);
				OK(!zy_moved(app, other, is) && read(ask_fd, rec, 1) < 0, "the same with nothing at the new place: no move was made, nothing is told");
			}
			{
				/* The pipe full, with nobody reading: a move that was made
				 * cannot be said; the library tells the system that one is
				 * missing as soon as the pipe has room */
				int filled = 0, told = 0;

				path_in(is, sizeof is, card, "Moved-to.txt");
				if ((f = fopen(is, "w"))) { fputs("x", f); fclose(f); }
				unsigned t0 = SDL_GetTicks(), waited, rest;

				while (zy_moved(app, was, is) && filled < 200) filled++;
				waited = SDL_GetTicks() - t0;
				/* how many fit is the computer's pipe: 32 on Linux, 4 on a Mac */
				ok = filled >= 4 && filled < 200 && strstr(zy_error(), "did not take the move");
				/* The pipe stays full: 100 more calls wait for nothing, since
				 * the run's list is void from the first one that failed */
				t0 = SDL_GetTicks();
				for (told = 0; told < 100; told++) ok = ok && !zy_moved(app, was, is) && strstr(zy_error(), "none of this run's moves");
				rest = SDL_GetTicks() - t0;
				told = 0;
				OK(ok && waited >= 1500 && rest < 500, "a pipe that nobody reads: one wait in all (%u ms), and 100 more calls say false at once (%u ms)", waited, rest);
				while (read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec) {}
				OK(ok && !zy_poll(app, &ev), "a pipe that stays full: zy_moved says false after a short wait, and the app goes on (%d moves went in)", filled);
				while (read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec)
					told += cardask_read(rec, &ask) && ask.what == CARDASK_MOVED_FROM && strcmp(ask.a, "!") == 0;
				OK(told == 1, "and the next round tells the system, once, that a move is missing");
				unlink(is);
			}
		}
		path_in(one, sizeof one, card, ".hidden");
		if ((f = fopen(one, "w"))) { fputs("x", f); fclose(f); }
		sid = zy_send(app, list, 1);
		OK(sid != 0 && read(ask_fd, rec, 1) < 0 && (zy_poll(app, &ev) || zy_poll(app, &ev)) && ev.type == ZY_EV_SEND_DONE &&
		   ev.id == sid && ev.send == ZY_SEND_REFUSED,
		   "a path the system would refuse too (a hidden name) is refused here: nothing is asked of the system, and the event says refused");
		unsetenv("ZY_SEND");
	}
	memset(path, 'p', sizeof path);
	snprintf(path, sizeof path, "%s/", card);
	n = strlen(path);
	for (i = n; i < n + CARDASK_B_ROOM; i++) path[i] = i % 200 == 199 ? '/' : 'p';
	path[n + CARDASK_B_ROOM] = '\0';
	OK(card_no(app, zy_card_bios_put(app, path, "bios7.bin", false), ZY_CARD_NO_SOURCE) && read(ask_fd, rec, 1) < 0,
	   "a path that does not fit a request is refused whole, never cut: 0, and nothing in the pipe");
	OK(zy_card_top_remove(app, ZY_DIR_CARD, "Old") != 0 && read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec &&
	   cardask_read(rec, &ask) && ask.what == CARDASK_REMOVE && strcmp(ask.a, "Old") == 0 && !ask.b[0],
	   "and a folder to remove");
	zy_close(app);
	close(ask_fd);
	close(said_fd);
	unsetenv("ZY_CARD_ASK");
	unsetenv("ZY_CARD_SAID");
	unsetenv("ZY_MEDIA_DIR");
	unsetenv("ZY_ALLOWED");
	unsetenv("ZY_APP_DIR");
	unsetenv("ZY_DATA_DIR");
	SDL_free(base);
}

/* ---- A script on a screen that stands still ---- */

/* An app's loop as a real one is: a round reads every event, and then
 * draws and shows a frame, or does nothing and waits a moment of its own.
 * `shows` says which, by the round's number and whether an event came. */
struct still_run {
	char log[600];
	long rounds, shown;
	unsigned time_last;
	bool time_moves, step_on_time, quit;
};

static void still_loop(zy_app *app, struct still_run *run, bool (*shows)(long round, bool event), long most)
{
	zy_event ev;

	memset(run, 0, sizeof *run);
	run->time_moves = run->step_on_time = true;
	while (!run->quit && run->rounds < most) {
		const long before = app->frames;
		bool event = false;

		run->rounds++;
		/* Read until there is none, a call more than there are events */
		while (zy_poll(app, &ev)) {
			const size_t at = strlen(run->log);

			event = true;
			/* The frame being made is the one the script named */
			snprintf(run->log + at, sizeof run->log - at, " %ld:%s", app->frames + 1,
			         ev.type == ZY_EV_QUIT ? "Q" : ev.type == ZY_EV_DOWN ? "d" : ev.type == ZY_EV_UP ? "u" : "?");
			if (ev.type == ZY_EV_QUIT) run->quit = true;
		}
		/* However many calls the round made, it began one frame */
		if (app->frames - before > 1) run->step_on_time = false;
		if (run->rounds > 1 && zy_time(app) == run->time_last && !run->quit && app->frames == before) run->time_moves = false;
		run->time_last = zy_time(app);
		if (!run->quit && shows(run->rounds, event)) {
			slide_page(app);
			zy_present(app);
			run->shown++;
		}
	}
}

static bool shows_on_event(long round, bool event) { return round == 1 || event; }
static bool shows_always(long round, bool event) { (void)round; (void)event; return true; }
static bool shows_some(long round, bool event) { return event || round % 3 == 0; }

static void script_still(const char *facts_dir, const char *scratch)
{
	static const char RUN[] = "5 A press\n+115 shot page\n+5 quit\n";
	static const char WANT[] = " 5:d 6:u 125:Q";
	const zy_question q = { "Reset Count", "Set the count back to 0?", "Cancel", "Reset", true, false };
	struct still_run run;
	char page[700], kept[700], log[200] = "";
	zy_app *app;
	zy_event ev;
	long before, after;
	int i, answer;

	printf("a script on a screen that stands still\n");
	unsetenv("ZY_APP_DIR");
	unsetenv("ZY_DATA_DIR");
	path_in(page, sizeof page, scratch, "page.bmp");
	path_in(kept, sizeof kept, scratch, "page-still.bmp");

	/* An app that shows a frame only when an event came */
	unlink(page);
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, RUN))) { OK(false, "zy_open with a script: %s", zy_error()); return; }
	still_loop(app, &run, shows_on_event, 100000);
	OK(run.quit && run.rounds == 125 && strcmp(run.log, WANT) == 0,
	   "an app that shows a frame only after an event: the run ends, each step at the frame the script names, the quit "
	   "at frame 125 after %ld rounds of its loop:%s", run.rounds, run.log);
	OK(run.shown == 3 && app->frames == 124 && run.time_moves && zy_time(app) == (unsigned)(124 * 50 / 3),
	   "3 frames shown and 124 counted: a round that shows nothing is a frame, and zy_time moves in it (%u ms)", zy_time(app));
	OK(picture_ok(page, 640, 480, 0, 0, NULL), "the shot at frame 120, a round that showed nothing: the picture last shown, written");
	zy_close(app);
	rename(page, kept);

	/* One that shows every frame: as it ever was */
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, RUN))) { OK(false, "zy_open with a script: %s", zy_error()); return; }
	still_loop(app, &run, shows_always, 100000);
	OK(run.quit && run.rounds == 125 && run.shown == 124 && app->frames == 124 && strcmp(run.log, WANT) == 0,
	   "an app that shows every frame: 124 shown, 124 counted, the same steps at the same frames:%s", run.log);
	zy_close(app);
	/* The page slides, so frame 120 shown is not frame 6 shown again */
	OK(picture_ok(page, 640, 480, 0, 0, NULL) && !same_files(page, kept),
	   "its shot at frame 120 is that frame's own picture, not the still app's");
	for (i = 0; i < 2; i++) {
		char again[700];

		path_in(again, sizeof again, scratch, "page-again.bmp");
		if (i == 0) rename(kept, again);
		else {
			OK(same_files(page, again), "the still run a second time: its picture is the same, byte for byte");
			break;
		}
		if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, RUN))) { OK(false, "zy_open with a script: %s", zy_error()); return; }
		still_loop(app, &run, shows_on_event, 100000);
		zy_close(app);
	}

	/* A mixed one: an event's round and every third */
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, RUN))) { OK(false, "zy_open with a script: %s", zy_error()); return; }
	still_loop(app, &run, shows_some, 100000);
	OK(run.quit && run.rounds == 125 && app->frames == 124 && run.shown > 3 && run.shown < 124 && strcmp(run.log, WANT) == 0 &&
	   run.step_on_time && run.time_moves,
	   "one that shows some frames and not others (%ld of 124): the same count, the same steps at the same frames", run.shown);
	zy_close(app);

	/* A loop that asks for its events twice in a round, and one that asks
	 * a call more after the empty answer: once a round all the same */
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, "4 A down\n4 B down\n4 X down\n+3 quit\n"))) {
		OK(false, "zy_open with a script: %s", zy_error());
		return;
	}
	for (i = 1; i <= 6; i++) {
		int calls = 0;

		before = app->frames;
		while (zy_poll(app, &ev)) {
			const size_t at = strlen(log);

			calls++;
			snprintf(log + at, sizeof log - at, " %ld:%s", app->frames + 1, ev.type == ZY_EV_QUIT ? "Q" : "d");
		}
		if (app->frames != (i == 1 ? 0 : before + 1) || (i == 4 && calls != 3)) snprintf(log + strlen(log), 12, " !round%d", i);
	}
	OK(strcmp(log, " 4:d 4:d 4:d") == 0 && app->frames == 5,
	   "a round that reads three events with four calls is one frame, not four:%s, %ld counted after 6 rounds", log, app->frames);
	zy_close(app);

	/* A question opened in a round, after a draw, in place of that round's
	 * frame: the script's steps arrive in it, and the count goes on by one
	 * as the round ends */
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, "3 X press\n+20 RIGHT press\n+10 A press\n+30 B press\n+2 quit\n"))) {
		OK(false, "zy_open with a script: %s", zy_error());
		return;
	}
	log[0] = '\0';
	answer = -9;
	before = after = 0;
	for (i = 0; i < 400 && !strstr(log, "Q"); i++) {
		bool ask = false;

		while (zy_poll(app, &ev)) {
			const size_t at = strlen(log);

			if (ev.type == ZY_EV_DOWN && ev.button == ZY_X) ask = true;
			else if (ev.type == ZY_EV_DOWN || ev.type == ZY_EV_QUIT)
				snprintf(log + at, sizeof log - at, " %ld:%s", app->frames + 1, ev.type == ZY_EV_QUIT ? "Q" : "B");
		}
		if (ask) {
			clear(app);
			before = app->frames;
			answer = zy_ask(app, &q);
			after = app->frames;
		}
	}
	/* X at 3 opens it; RIGHT at 23 and A at 33 are pressed in it; B at 63
	 * and the quit at 65 are the app's own */
	OK(answer == ZY_ANSWER_OTHER && before == 2 && after > 33 && after < 60 && strcmp(log, " 63:B 65:Q") == 0,
	   "a question opened in a round in place of its frame: the script's RIGHT and A answer it (frames %ld to %ld shown "
	   "in it), and the steps after it reach the app at the frames the script names, no frame jumped and none counted "
	   "twice:%s", before + 1, after, log);
	zy_close(app);
}

/* ---- What two real apps found ---- */

/* Everything the library says on stderr from here to quiet_end, into a file
 * of the scratch folder: how many bytes it said */
static int quiet_fd = -1;

static void quiet_start(const char *file)
{
	fflush(stderr);
	quiet_fd = dup(2);
	if (!freopen(file, "w", stderr)) perror(file);
}

static long quiet_end(const char *file)
{
	struct stat st;

	fflush(stderr);
	if (quiet_fd >= 0) {
		dup2(quiet_fd, 2);
		close(quiet_fd);
		quiet_fd = -1;
	}
	return stat(file, &st) == 0 ? (long)st.st_size : -1;
}

/* The example started with a script, to its end: its status, with what it
 * said on stderr in `said` */
static int example_scripted(const char *hello, const char *scratch, const char *script, char *said, size_t room)
{
	char keys[700], err[700];
	int status = -1, fd;
	ssize_t n;
	pid_t pid;

	path_in(keys, sizeof keys, scratch, "child.keys");
	path_in(err, sizeof err, scratch, "child.err");
	write_file(keys, script);
	fflush(stdout);
	pid = fork();
	if (pid == 0) {
		setenv("ZY_KEYS", keys, 1);
		if ((fd = open(err, O_WRONLY | O_CREAT | O_TRUNC, 0644)) < 0 || dup2(fd, 2) < 0) _exit(126);
		execl(hello, hello, (char *)NULL);
		_exit(127);
	}
	said[0] = '\0';
	if (pid < 0 || waitpid(pid, &status, 0) != pid) return -1;
	if ((fd = open(err, O_RDONLY)) >= 0) {
		n = read(fd, said, room - 1);
		said[n > 0 ? n : 0] = '\0';
		close(fd);
	}
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* Every event of a round of an app's loop under a script, read into `log`
 * with the frame it came in */
static void events_logged(zy_app *app, char *log, size_t room)
{
	zy_event ev;

	while (zy_poll(app, &ev)) {
		const size_t at = strlen(log);
		const char *what = ev.type == ZY_EV_DOWN ? "down" : ev.type == ZY_EV_UP ? "up" : ev.type == ZY_EV_PAUSE ? "PAUSE" :
		                   ev.type == ZY_EV_RESUME ? "RESUME" : ev.type == ZY_EV_QUIT ? "QUIT" : "?";

		snprintf(log + at, room - at, " %ld:%s", app->frames + 1, what);
	}
}

/* ...and then a frame shown */
static void round_logged(zy_app *app, char *log, size_t room)
{
	events_logged(app, log, room);
	clear(app);
	zy_present(app);
}

static const char *taken_text;
static const char *take_it(const char *text, void *with)
{
	(void)with;
	taken_text = text;
	return NULL;
}

static void script_more(const char *facts_dir, const char *scratch, const char *hello)
{
	static const char *const BAD[] = {
		"3 until\n", "3 until two words x\n", "3 until copied 0\n", "3 until copied 9999999\n", "3 until a.b\n",
		"3 pause now\n", "3 resume 2\n", "3 type caf\xc3\xa9\n", "3 type a\tb\x01\n",
	};
	char log[400] = "", slow[400] = "", said[600], a[700], b[700], text[64];
	struct zy_step *steps;
	Uint32 t0, took;
	zy_typing typing;
	zy_app *app;
	zy_event ev;
	size_t i;
	int n, frame, rounds, status;
	bool ok;
	long at;
	unsigned time_at;

	printf("a script that waits for the app, pauses and types\n");
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	ok = zy__keys_parse(app, "5 until copied\n+1 until page-set 90 # a note\n+1 pause\n+2 resume\n+1 type New Name #1 \n+1 type\n",
	                    &steps, &n, said, sizeof said) && n == 6;
	OK(ok && steps[0].what == ZY_STEP_UNTIL && strcmp(steps[0].name, "copied") == 0 && steps[0].button == ZY__UNTIL_MOST &&
	   steps[0].line == 1 && steps[1].button == 90 && steps[1].frame == 6 && steps[2].what == ZY_STEP_PAUSE &&
	   steps[3].what == ZY_STEP_RESUME && steps[3].frame == 9 && steps[4].what == ZY_STEP_TYPE && steps[4].text_n == 11 &&
	   memcmp(steps[4].text, "New Name #1", 11) == 0 && steps[4].line == 5 && steps[5].what == ZY_STEP_TYPE && steps[5].text_n == 0,
	   "until NAME [MOST], pause, resume and type TEXT are steps: a wait of a minute where none is said, a text with its "
	   "own spaces and its #, and one of nothing: %s", said);
	free(steps);
	for (i = 0, ok = true; i < sizeof BAD / sizeof BAD[0]; i++)
		if (zy__keys_parse(app, BAD[i], &steps, &n, said, sizeof said) || !strstr(said, "line 1")) ok = false;
	OK(ok, "%d lines that are none of them refused with the line's number: %s", (int)(sizeof BAD / sizeof BAD[0]), said);
	zy_mark(app, "copied");
	zy_mark(app, NULL);
	zy_mark(NULL, "copied");
	OK(!app->script.on && !app->script.marks, "zy_mark does nothing without a script, and nothing for no name or no app");
	zy_close(app);

	/* A run with no window that a script drives waits for no panel */
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, "400 quit\n"))) { OK(false, "zy_open with a script: %s", zy_error()); return; }
	t0 = SDL_GetTicks();
	for (frame = 0; frame < 300; frame++) {
		clear(app);
		zy_present(app);
	}
	took = SDL_GetTicks() - t0;
	OK(app->headless && !app->paced && took < 300 * FRAME_MS / 2 && zy_time(app) == 5000,
	   "with no window and a script, zy_present waits for no panel: 300 frames in %u ms where a panel's pace is %d ms, "
	   "and zy_time says the 5000 ms they are", (unsigned)took, 300 * FRAME_MS);
	zy_close(app);

	/* until: the same frames whether the app's work was done before the
	 * step came or twenty rounds after it */
	for (rounds = 0; rounds < 2; rounds++) {
		char *into = rounds ? slow : log;
		const size_t room = rounds ? sizeof slow : sizeof log;
		int waited = 0;

		if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch,
		                          "3 A press\n+2 until copied 600\n+0 shot marked\n+2 B press\n+3 quit\n"))) {
			OK(false, "zy_open with a script: %s", zy_error());
			return;
		}
		at = -1;
		time_at = 0;
		ok = true;
		for (frame = 0; frame < 60 && !strstr(into, "QUIT"); frame++) {
			/* The work is done at once in the first run; in the second
			 * only after twenty rounds of the loop spent waiting */
			if ((!rounds && frame == 2) || (rounds && waited == 20)) zy_mark(app, "copied");
			if (app->script.waiting) {
				if (!waited) {
					at = app->frames;
					time_at = zy_time(app);
				}
				if (app->frames != at || zy_time(app) != time_at) ok = false;
				waited++;
			}
			round_logged(app, into, room);
		}
		if (!rounds) OK(waited == 0 && strcmp(log, " 3:down 4:up 7:down 8:up 10:QUIT") == 0,
		                "until: a mark that came before its step is taken at once, and the steps under it are at their frames:%s", log);
		else OK(waited > 20 && ok && at == 4 && strcmp(slow, log) == 0,
		        "a mark that comes later is waited for, %d rounds here with the frame and zy_time standing still, and "
		        "the steps under it are at the same frames:%s", waited, slow);
		zy_close(app);
		path_in(a, sizeof a, scratch, "marked.bmp");
		path_in(b, sizeof b, scratch, rounds ? "marked-late.bmp" : "marked-soon.bmp");
		rename(a, b);
	}
	path_in(a, sizeof a, scratch, "marked-soon.bmp");
	OK(same_files(a, b), "and its shot is the same picture, byte for byte, in the run that waited");

	/* A wait that is not answered ends the run, in words */
	status = example_scripted(hello, scratch, "# a copy that never ends\n2 until never 6\n+1 quit\n", said, sizeof said);
	OK(status == ZY__KEYS_STATUS && strstr(said, "child.keys line 2") && strstr(said, "\"never\"") && strstr(said, "6 frames"),
	   "a mark that does not come in its time ends the run with the status %d and the script's line (%d): %s", ZY__KEYS_STATUS,
	   status, said);
	status = example_scripted(hello, scratch, "2 A press\n+4 type nobody asked\n+1 quit\n", said, sizeof said);
	OK(status == ZY__KEYS_STATUS && strstr(said, "line 2") && strstr(said, "no keyboard"),
	   "and so does a text for a keyboard that is not open: %s", said);
	status = example_scripted(hello, scratch, "2 A press\n+4 quit\n", said, sizeof said);
	OK(status == 0, "a script with neither leaves as it did, with 0 (%d)", status);

	/* pause and resume: the two events, and the buttons read anew */
	log[0] = '\0';
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, "2 A down\n+2 pause\n+3 resume\n+2 quit\n"))) {
		OK(false, "zy_open with a script: %s", zy_error());
		return;
	}
	ok = true;
	for (frame = 0; frame < 12; frame++) {
		round_logged(app, log, sizeof log);
		if (app->frames == 3 && !zy_button(app, ZY_A)) ok = false;
		if (app->frames >= 7 && zy_button(app, ZY_A)) ok = false;
	}
	OK(ok && strcmp(log, " 2:down 4:PAUSE 7:RESUME 9:QUIT") == 0,
	   "pause and resume give ZY_EV_PAUSE and ZY_EV_RESUME at their frames, and a button held before reads up after, "
	   "as after MENU's menu:%s", log);
	zy_close(app);

	/* type: the field becomes the text, whatever was in it */
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch,
	                          "20 type New Name\n+2 START press\n+30 type a/b c:d\n+2 START press\n+30 type\n+1 A press\n+2 START press\n+30 quit\n"))) {
		OK(false, "zy_open with a script: %s", zy_error());
		return;
	}
	memset(&typing, 0, sizeof typing);
	typing.heading = "Rename";
	typing.text = text;
	typing.room = sizeof text;
	typing.start = "A Name Nobody Counted The Letters Of";
	typing.check = take_it;
	clear(app);
	ok = zy_type(app, &typing);
	OK(ok && strcmp(text, "New Name") == 0 && taken_text && app->frames >= 22,
	   "type TEXT in an open keyboard: the field of %d letters emptied and \"%s\" typed, with no count of what was there",
	   (int)strlen(typing.start), text);
	typing.flags = ZY_TYPE_NAME;
	typing.start = "x";
	while (zy_poll(app, &ev)) {}
	clear(app);
	ok = zy_type(app, &typing);
	OK(ok && strcmp(text, "ab cd") == 0, "a character the keyboard refuses is left out, as a press of its key leaves it: \"%s\" of a/b c:d", text);
	typing.start = "to go";
	while (zy_poll(app, &ev)) {}
	clear(app);
	ok = zy_type(app, &typing);
	OK(ok && strcmp(text, "q") == 0, "type with no text empties the field, and the keys go on from there: \"%s\"", text);
	zy_close(app);
}

/* The next ZY_EV_IMAGE, waited for by the clock and not by frames: its
 * number, or 0 where none came in ten seconds */
static unsigned image_event(zy_app *app)
{
	const Uint32 t0 = SDL_GetTicks();
	zy_event ev;

	while (SDL_GetTicks() - t0 < 10000) {
		while (zy_poll(app, &ev))
			if (ev.type == ZY_EV_IMAGE) return ev.id;
		SDL_Delay(1);
	}
	return 0;
}

static Uint32 image_sum(zy_app *app, zy_image *image, int w, int h)
{
	SDL_Rect r = { 0, 0, w < 64 ? w : 64, h < 64 ? h : 64 };
	static Uint32 px[64 * 64];
	Uint32 sum = 0;
	int i;

	if (!image) return 0;
	SDL_SetRenderDrawColor(zy_renderer(app), 0, 0, 0, 255);
	SDL_RenderClear(zy_renderer(app));
	zy_image_draw(image, 0, 0, zy_units(app, 64), zy_units(app, 64), ZY_IMAGE_NEAREST);
	if (SDL_RenderReadPixels(zy_renderer(app), &r, SDL_PIXELFORMAT_ARGB8888, px, r.w * 4) != 0) return 0;
	for (i = 0; i < r.w * r.h; i++) sum = sum * 31 + (px[i] & 0xffffff);
	return sum ? sum : 1;
}

static void pictures_started(const char *facts_dir, const char *icon, const char *tools, const char *scratch)
{
	char err[700], jpeg[PATH_MAX], path[700];
	size_t n = 0, held = 1, most = 0, peak = 0;
	unsigned char *bytes = whole_file(icon, &n);
	unsigned id, other, ids[9];
	int w = 0, h = 0, sw = 0, sh = 0, i;
	zy_image *image, *same;
	Uint32 sum, got;
	zy_event ev;
	zy_app *app;
	long said;
	bool ok;

	printf("a picture opened without a frame waiting for it\n");
	path_in(err, sizeof err, scratch, "started.err");
	path_in(path, sizeof path, tools, "sdk-check.progressive.jpg");
	/* A whole path, as an app makes one from zy_dir */
	if (!bytes || !realpath(path, jpeg)) { OK(false, "%s or %s is not there", icon, path); return; }
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	image = zy_image_open(app, bytes, n, 0);
	zy_image_size(image, &w, &h);
	sum = image_sum(app, image, w, h);
	zy_image_close(image);
	id = zy_image_start(app, bytes, n, 0);
	/* The bytes are the app's again at once: the library has its copy */
	memset(bytes, 0, n);
	/* A fast thread has it decoded before the first round, a slow one after */
	ok = id != 0 && image_event(app) == id;
	same = zy_image_take(app, id);
	OK(ok && same && zy_image_size(same, &sw, &sh) && sw == w && sh == h && (got = image_sum(app, same, sw, sh)) == sum && sum,
	   "zy_image_start returns with the picture's number, ZY_EV_IMAGE comes with it on a round after it, and "
	   "zy_image_take gives the picture zy_image_open gives: %d x %d, the same pixels", sw, sh);
	OK(!zy_image_take(app, id) && strstr(zy_error(), "taken") && !zy_image_take(app, id + 40) && !zy_image_take(NULL, id),
	   "taken once: a number that was taken, or was never given, is no picture");
	zy_image_close(same);
	free(bytes);
	id = zy_image_start_file(app, jpeg, 64);
	image = zy_image_open_file(app, jpeg, 64);
	ok = id != 0 && image && image_event(app) == id && (same = zy_image_take(app, id)) != NULL;
	OK(ok && zy_image_size(same, &sw, &sh) && zy_image_size(image, &w, &h) && sw == w && sh == h && sw <= 64 && sh <= 64 &&
	   image_sum(app, same, sw, sh) == image_sum(app, image, w, h),
	   "from a file, made no larger than asked, while the app's own thread opens the same file the first way: both the same picture");
	if (ok) zy_image_close(same);
	zy_image_close(image);

	/* What is refused is refused by its event */
	bytes = whole_file(icon, &n);
	quiet_start(err);
	id = bytes ? zy_image_start(app, bytes, n / 2, 0) : 0;
	ok = id != 0 && image_event(app) == id;
	ok = !zy_image_take(app, id) && zy_error()[0] && ok;
	snprintf(path, sizeof path, "%s", zy_error());
	other = zy_image_start(app, "not a picture at all", 20, 0);
	ok = other != 0 && image_event(app) == other && ok;
	ok = !zy_image_take(app, other) && strstr(zy_error(), "not a PNG") && ok;
	other = zy_image_start_file(app, "no-such-picture.png", 0);
	ok = other != 0 && image_event(app) == other && ok;
	ok = !zy_image_take(app, other) && strstr(zy_error(), "no picture at") && ok;
	said = quiet_end(err);
	OK(ok && said == 0, "a PNG cut in half, bytes that are no picture and a file that is not there: each comes as its event, "
	                    "and zy_image_take says NULL and why, with no word on stderr: %s", path);
	quiet_start(err);
	ok = zy_image_start(app, NULL, 10, 0) == 0 && zy_image_start(app, bytes, 0, 0) == 0 && zy_image_start(NULL, bytes, n, 0) == 0 &&
	     zy_image_start_file(app, "../up.png", 0) == 0 && zy_image_start_file(app, NULL, 0) == 0;
	quiet_end(err);
	OK(ok, "no bytes, no app or a path that steps up: 0 at once, and nothing started");

	/* A cancel, and no more than eight at once */
	for (i = 0; i < 9; i++) ids[i] = zy_image_start_file(app, jpeg, 0);
	ok = ids[7] != 0 && ids[8] == 0 && strstr(zy_error(), "8 pictures");
	zy_image_cancel(app, ids[0]);
	zy_image_cancel(app, ids[3]);
	zy_image_cancel(app, ids[3]);
	zy_image_cancel(app, 0);
	zy_image_cancel(NULL, ids[1]);
	for (i = 1; i < 8 && ok; i++) {
		if (i == 3) continue;
		/* In the order they were started, and none for the two cancelled */
		if (image_event(app) != ids[i] || !(image = zy_image_take(app, ids[i]))) ok = false;
		else zy_image_close(image);
	}
	for (i = 0; i < 20; i++) {
		SDL_Delay(1);
		if (zy_poll(app, &ev)) ok = false;
	}
	OK(ok && !zy_image_take(app, ids[0]) && !zy_image_take(app, ids[3]),
	   "eight may be started and not taken, and a ninth is refused at once; one cancelled, at work or waiting, has no "
	   "event and no picture, and the rest come in the order they were started");

	/* Told to leave while pictures are decoded: closed with no wait of the app's */
	for (i = 0; i < 4; i++) ids[i] = zy_image_start_file(app, jpeg, 0);
	raise(SIGTERM);
	ok = false;
	while (zy_poll(app, &ev))
		if (ev.type == ZY_EV_QUIT) ok = true;
	zy_close(app);
	zy__image_memory(&most, &peak, &held);
	OK(ok && ids[3] != 0 && held == 0, "a quit while pictures are decoded: zy_close ends the library's thread and frees what it had, taken or not");
	free(bytes);
}

/* An app as a reader is: it asks or types in place of a frame, and what it
 * does with the answer takes `work` rounds of its loop before it marks the
 * end. The rounds are logged with their frames, and the run's last picture
 * is its shot. */
static bool answered_then_worked(const char *facts_dir, const char *scratch, const char *script, bool keyboard, int work,
                                 char *log, size_t room, int *waited, const char *shot_as)
{
	const zy_question q = { "Remove Book", "Remove it from the shelf?", "Cancel", "Remove", true, false };
	char text[32] = "as it was", a[700], b[700];
	zy_typing typing;
	int rounds, left = -1;
	bool ok, said;
	zy_app *app;

	log[0] = '\0';
	*waited = 0;
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, script))) return false;
	memset(&typing, 0, sizeof typing);
	typing.heading = "Search";
	typing.text = text;
	typing.room = sizeof text;
	clear(app);
	/* The answer, with the `until` already written under its press */
	if (keyboard) said = zy_type(app, &typing) && strcmp(text, "the") == 0;
	else said = zy_ask(app, &q) == ZY_ANSWER_OTHER;
	ok = said && !app->script.waiting;
	snprintf(log, room, " back:%ld", app->frames);
	left = work;
	for (rounds = 0; rounds < 200 && !strstr(log, "QUIT"); rounds++) {
		if (left == 0) zy_mark(app, keyboard ? "found" : "removed");
		if (left >= 0) left--;
		if (app->script.waiting) (*waited)++;
		events_logged(app, log, room);
		/* A frame that moves by the library's clock: the time itself, and
		 * a line that slides by it. What the wait must not change. */
		clear(app);
		snprintf(a, sizeof a, "%u ms", zy_time(app));
		zy_text(app, ZY_TEXT_MENU, 40, 200, zy_theme_of(app)->text, a);
		zy_text_fit(app, ZY_TEXT_META, 40, 300, 200, zy_theme_of(app)->text,
		            "A line that is longer than its place and slides by the clock", ZY_FIT_SLIDE);
		zy_present(app);
	}
	zy_close(app);
	path_in(a, sizeof a, scratch, "after.bmp");
	path_in(b, sizeof b, scratch, shot_as);
	rename(a, b);
	return ok;
}

/* The next ZY_EV_LOOKUP inside `ms`: its number, or 0 where none came */
static unsigned lookup_event(zy_app *app, Uint32 ms)
{
	const Uint32 t0 = SDL_GetTicks();
	zy_event ev;

	while (SDL_GetTicks() - t0 < ms) {
		while (zy_poll(app, &ev))
			if (ev.type == ZY_EV_LOOKUP) return ev.id;
		SDL_Delay(1);
	}
	return 0;
}

/* The internet's part: the certificates file, and a name looked up on a
 * thread of the library's. Names in digits alone, so no network is asked. */
static void internet(const char *facts_dir, const char *scratch)
{
	zy_address found[ZY_LOOKUP_MOST];
	struct sockaddr_in in4;
	struct sockaddr_in6 in6;
	char file[600], label[80];
	unsigned id, more[4];
	zy_event ev;
	zy_app *app;
	FILE *f;
	int n, i;

	char *allowed = getenv("ZY_ALLOWED") ? strdup(getenv("ZY_ALLOWED")) : NULL;
	char wanted[600];

	printf("the internet\n");
	snprintf(file, sizeof file, "%s/ca-check.pem", scratch);
	if ((f = fopen(file, "w"))) { fputs("-----BEGIN CERTIFICATE-----\n", f); fclose(f); }
	setenv("ZY_ALLOWED", "rumble", 1);
	setenv("ZY_CA_FILE", file, 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(!zy_ca_file(app) && strstr(zy_error(), "not allowed the internet") && !zy_lookup_start(app, "127.0.0.1", 80) &&
	   strstr(zy_error(), "not allowed the internet"),
	   "without the internet permission there is no certificates file and no lookup: %s", zy_error());
	OK(zy_net(app) == ZY_NET_NOT_ALLOWED, "and the network's state is: not allowed");
	snprintf(wanted, sizeof wanted, "%s/net-wanted", scratch);
	unlink(wanted);
	setenv("ZY_NET_WANTED", wanted, 1);
	OK(!zy_net_wanted(app, true) && strstr(zy_error(), "not allowed the internet") && access(wanted, F_OK) != 0,
	   "and zy_net_wanted asks the system for nothing: %s", zy_error());
	zy_close(app);
	setenv("ZY_ALLOWED", "rumble internet", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(zy_ca_file(app) && strcmp(zy_ca_file(app), file) == 0, "zy_ca_file is the file the env ZY_CA_FILE names");
	setenv("ZY_CA_FILE", "/no/such/certificates.pem", 1);
	OK(!zy_ca_file(app) && strstr(zy_error(), "cannot be read"), "and none where that file cannot be read: %s", zy_error());
	setenv("ZY_CA_FILE", file, 1);
	/* 2018-06-01 and 2026-06-01, at noon UTC: a handheld never set, and one set */
	OK(!zy__clock_set_at(1527854400LL) && zy__clock_set_at(1780315200LL) && !zy_clock_set(NULL) &&
	   zy_clock_set(app) == zy__clock_set_at((long long)time(NULL)),
	   "zy_clock_set: a date of 2018 is one nobody set, a date of 2026 is set, and the call goes by now");

	/* The network's state, as the env says it here; its event when it changes */
	{
		Uint32 t0;
		bool came = false, early;

		setenv("ZY_NET_STATE", "off", 1);
		OK(zy_net(app) == ZY_NET_OFF && !zy_poll(app, &ev), "zy_net says Wi-Fi is off where the env ZY_NET_STATE says off, and no event comes for it");
		setenv("ZY_NET_STATE", "up", 1);
		early = zy_poll(app, &ev) && ev.type == ZY_EV_NET;
		for (t0 = SDL_GetTicks(); !came && SDL_GetTicks() - t0 < 5000; SDL_Delay(5))
			while (zy_poll(app, &ev)) came = came || ev.type == ZY_EV_NET;
		OK(!early && came && zy_net(app) == ZY_NET_UP, "the state changes: ZY_EV_NET comes within the second, not at once, and zy_net says up");
		setenv("ZY_NET_STATE", "down", 1);
		OK(zy_net(app) == ZY_NET_DOWN && !zy_poll(app, &ev), "an app that asked the new state itself gets no event for it");
		unsetenv("ZY_NET_STATE");
		OK(zy_net(app) >= ZY_NET_OFF && zy_net(app) <= ZY_NET_UP && zy_net(NULL) == ZY_NET_NOT_ALLOWED,
		   "with no word in the env the state is this computer's own (%d), and no app has none", (int)zy_net(app));
	}

	/* The app's wish for the network: a file that is there while it is on */
	OK(zy_net_wanted(app, true) && access(wanted, F_OK) == 0 && zy_net_wanted(app, true) && access(wanted, F_OK) == 0,
	   "zy_net_wanted: the file the env ZY_NET_WANTED names is there while the app wants the network");
	OK(zy_net_wanted(app, false) && access(wanted, F_OK) != 0 && zy_net_wanted(app, false), "and gone once it does not, said twice or once");
	if (symlink("nowhere", wanted) != 0) OK(false, "the check's own link: %s", strerror(errno));
	OK(!zy_net_wanted(app, true) && access(wanted, F_OK) != 0, "a link in its place is not followed");
	unlink(wanted);
	unsetenv("ZY_NET_WANTED");
	OK(!zy_net_wanted(app, true) && strstr(zy_error(), "ZY_NET_WANTED") && !zy_net_wanted(NULL, true),
	   "where the system names no file it says so, and no app has no wish: %s", zy_error());
	setenv("ZY_NET_WANTED", wanted, 1);
	zy_net_wanted(app, true);
	zy_close(app);
	OK(access(wanted, F_OK) != 0, "an app that closes takes its wish with it");
	unsetenv("ZY_NET_WANTED");
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }

	id = zy_lookup_start(app, "127.0.0.1", 8443);
	OK(id != 0, "zy_lookup_start returns at once with the lookup's number");
	OK(lookup_event(app, 10000) == id, "ZY_EV_LOOKUP comes with that number on a later round");
	memset(found, 0, sizeof found);
	n = zy_lookup_take(app, id, found, ZY_LOOKUP_MOST);
	memcpy(&in4, found[0].bytes, sizeof in4);
	OK(n == 1 && !found[0].v6 && found[0].len == sizeof in4 && in4.sin_family == AF_INET && ntohs(in4.sin_port) == 8443 &&
	   ntohl(in4.sin_addr.s_addr) == 0x7f000001u,
	   "zy_lookup_take gives 127.0.0.1 as a sockaddr_in with the port in it: %d address, %u bytes", n, found[0].len);
	OK(!zy_lookup_take(app, id, found, ZY_LOOKUP_MOST) && strstr(zy_error(), "no such lookup"), "a lookup is taken once: %s", zy_error());
	id = zy_lookup_start(app, "::1", 443);
	n = lookup_event(app, 10000) == id ? zy_lookup_take(app, id, found, ZY_LOOKUP_MOST) : -1;
	memcpy(&in6, found[0].bytes, sizeof in6);
	OK(n == 1 && found[0].v6 && found[0].len == sizeof in6 && in6.sin6_family == AF_INET6 && ntohs(in6.sin6_port) == 443 &&
	   in6.sin6_addr.s6_addr[15] == 1, "an IPv6 address comes as a sockaddr_in6, and says so: %d address, %u bytes", n, found[0].len);

	/* A name no resolver takes: a label of more than 63 characters */
	memset(label, 'x', 70);
	label[70] = 0;
	id = zy_lookup_start(app, label, 80);
	n = lookup_event(app, 30000) == id ? zy_lookup_take(app, id, found, ZY_LOOKUP_MOST) : -1;
	OK(id != 0 && n == 0 && strstr(zy_error(), "was not found"), "a name that is not found comes as its event all the same, and take says why: %s",
	   zy_error());

	/* Four at the most; one cancelled has no event and frees its place */
	for (i = 0; i < 4; i++) more[i] = zy_lookup_start(app, "127.0.0.1", 1000 + i);
	OK(more[0] && more[1] && more[2] && more[3] && !zy_lookup_start(app, "127.0.0.1", 1) && strstr(zy_error(), "take or cancel one first"),
	   "four lookups may be under way or not yet taken, and a fifth says no: %s", zy_error());
	for (i = 0; i < 4; i++) zy_lookup_cancel(app, more[i]);
	OK(lookup_event(app, 300) == 0 && !zy_lookup_take(app, more[0], found, 1), "a lookup that was cancelled has no event, and nothing to take");
	id = zy_lookup_start(app, "127.0.0.1", 9);
	OK(id != 0 && id != more[3] && lookup_event(app, 10000) == id && zy_lookup_take(app, id, found, 1) == 1,
	   "and its place is free at once: the next lookup starts, and is answered");
	OK(!zy_lookup_start(app, "", 80) && !zy_lookup_start(app, "example.org", 70000) && !zy_lookup_start(NULL, "example.org", 80) &&
	   !zy_poll(app, &ev), "no name, a port over 65535 and no app start nothing");
	/* Left under way as the app closes: nothing waits for them */
	for (i = 0; i < 3; i++) zy_lookup_start(app, "127.0.0.1", 2000 + i);
	zy_close(app);
	OK(true, "zy_close leaves the lookups that are under way");
	unsetenv("ZY_CA_FILE");
	remove(file);
	if (allowed) setenv("ZY_ALLOWED", allowed, 1);
	else unsetenv("ZY_ALLOWED");
	free(allowed);
}

/* The LEDs: what the library writes into the system's pipe (ZY_LIGHTS),
 * read here as portkeys reads it and handed to portkeys's own rule */
static void leds(const char *facts_dir, const char *scratch)
{
	char *allowed = getenv("ZY_ALLOWED") ? strdup(getenv("ZY_ALLOWED")) : NULL;
	unsigned char got[64];
	char path[600];
	const char *line;
	pk_lights sys;
	zy_app *app;
	ssize_t n;
	int rd;

	printf("the LEDs\n");
	OK(ZY__LIGHTS_RECORD == ZYRUN_LIGHTS_RECORD && ZY__LIGHTS_MARK == ZYRUN_LIGHTS_MARK &&
	   (int)ZY_LIGHT_DONE == ZYRUN_LIGHT_DONE && (int)ZY_LIGHT_CHEER == ZYRUN_LIGHT_CHEER,
	   "a sign's record is one thing to the library and to the system: %d bytes, the mark, the two signs", ZY__LIGHTS_RECORD);
	snprintf(path, sizeof path, "%s/lights-ask", scratch);
	remove(path);
	if (mkfifo(path, 0600) != 0 || (rd = open(path, O_RDONLY | O_NONBLOCK)) < 0) { OK(false, "a pipe at %s", path); return; }
	setenv("ZY_LIGHTS", path, 1);
	setenv("ZY_ALLOWED", "lights", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	pk_lights_init(&sys);
	OK(zy_has(app, ZY_HAS_LIGHTS) && zy_light_has(app, ZY_LIGHT_DONE) && zy_light_has(app, ZY_LIGHT_CHEER) &&
	   !zy_light_has(app, (zy_light_sign)0) && !zy_light_has(app, (zy_light_sign)3) && !zy_light_has(NULL, ZY_LIGHT_DONE),
	   "the Pixel 2's LEDs have the two signs its facts name, done and cheer, and no other");
	OK(zy_light(app, ZY_LIGHT_CHEER) && (n = read(rd, got, sizeof got)) == ZYRUN_LIGHTS_RECORD &&
	   got[0] == ZYRUN_LIGHTS_MARK && got[1] == ZYRUN_LIGHT_CHEER && !got[2] && !got[3] &&
	   (line = pk_lights_read(&sys, got, (size_t)n, 5000)) && strcmp(line, "cheer") == 0,
	   "zy_light writes one record, and the system's reader hands the LED program its own word for it: cheer");
	OK(zy_light(app, ZY_LIGHT_DONE) && (n = read(rd, got, sizeof got)) == ZYRUN_LIGHTS_RECORD &&
	   !pk_lights_read(&sys, got, (size_t)n, 5000 + PK_LIGHTS_GAP_MS - 1) &&
	   (line = pk_lights_read(&sys, got, (size_t)n, 5000 + PK_LIGHTS_GAP_MS)) && strcmp(line, "done") == 0 && sys.took == 2 &&
	   sys.dropped == 1,
	   "a second sign inside %d ms is dropped by the system, and one after it goes on: done", PK_LIGHTS_GAP_MS);
	{
		/* What is no sign: another mark, a sign that is none, bytes set that are 0, half a record */
		static const unsigned char junk[] = { 0x5a, 1, 0, 0, 0x4c, 9, 0, 0, 0x4c, 1, 7, 0 };
		static const unsigned char two[] = { 0x4c, 1, 0, 0, 0x4c, 2, 0, 0 };

		OK(!pk_lights_read(&sys, junk, sizeof junk, 90000) && !pk_lights_read(&sys, two, 6, 90000) &&
		   (line = pk_lights_read(&sys, two, sizeof two, 90000)) && strcmp(line, "cheer") == 0,
		   "the system drops what is no sign (the motor's mark, a sign that is none, half a record), and of two signs "
		   "read at once the last one counts");
	}
	OK(!zy_light(app, (zy_light_sign)7) && strstr(zy_error(), "no such sign") && read(rd, got, sizeof got) <= 0,
	   "a sign the handheld's LEDs have not is refused, and nothing is written: %s", zy_error());
	zy_close(app);
	setenv("ZY_ALLOWED", "rumble internet", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(!zy_light(app, ZY_LIGHT_DONE) && strstr(zy_error(), "not allowed the LEDs") && read(rd, got, sizeof got) <= 0,
	   "an app without the lights permission gives no sign, and nothing is written: %s", zy_error());
	zy_close(app);
	setenv("ZY_ALLOWED", "lights", 1);
	if (!(app = open_as(facts_dir, "g350.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(!zy_has(app, ZY_HAS_LIGHTS) && !zy_light_has(app, ZY_LIGHT_DONE) && !zy_light(app, ZY_LIGHT_DONE) &&
	   read(rd, got, sizeof got) <= 0, "a handheld with no LEDs (the G350) has no sign, allowed or not");
	zy_close(app);
	unsetenv("ZY_LIGHTS");
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(!zy_light(app, ZY_LIGHT_DONE) && strstr(zy_error(), "no LEDs are run here"),
	   "with no pipe from the system (a computer) the call says no: %s", zy_error());
	zy_close(app);
	close(rd);
	remove(path);
	if (allowed) setenv("ZY_ALLOWED", allowed, 1);
	else unsetenv("ZY_ALLOWED");
	free(allowed);
}

static void until_under_an_answer(const char *facts_dir, const char *scratch)
{
	static const char *const TYPED = "12 type the\n+0 START press\n+0 until found 600\n+2 shot after\n+2 B press\n+2 quit\n";
	static const char *const ASKED = "12 RIGHT press\n+4 A press\n+0 until removed 600\n+2 shot after\n+2 B press\n+2 quit\n";
	char soon[300], late[300], a[700], b[700], said[400];
	int waited_soon = 0, waited_late = 0, frame;
	bool ok_soon, ok_late, ok;
	zy_app *app;

	printf("an until right under an answer\n");
	ok_soon = answered_then_worked(facts_dir, scratch, TYPED, true, 0, soon, sizeof soon, &waited_soon, "typed-soon.bmp");
	ok_late = answered_then_worked(facts_dir, scratch, TYPED, true, 25, late, sizeof late, &waited_late, "typed-late.bmp");
	OK(ok_soon && ok_late && strstr(soon, "QUIT") && strstr(late, "QUIT") && waited_late >= 20 && strcmp(soon, late) == 0,
	   "type TEXT, Done and until with no frames between: the keyboard leaves by the script's clock and zy_type returns "
	   "with the text, the wait begins once the screen is the app's (%d rounds of it here), and the steps after it are at "
	   "the same frames as in a run that did not wait:%s", waited_late, late);
	path_in(a, sizeof a, scratch, "typed-soon.bmp");
	path_in(b, sizeof b, scratch, "typed-late.bmp");
	OK(same_files(a, b), "and its shot is the same picture, byte for byte");
	ok_soon = answered_then_worked(facts_dir, scratch, ASKED, false, 0, soon, sizeof soon, &waited_soon, "asked-soon.bmp");
	ok_late = answered_then_worked(facts_dir, scratch, ASKED, false, 25, late, sizeof late, &waited_late, "asked-late.bmp");
	path_in(a, sizeof a, scratch, "asked-soon.bmp");
	path_in(b, sizeof b, scratch, "asked-late.bmp");
	OK(ok_soon && ok_late && strstr(late, "QUIT") && waited_late >= 20 && strcmp(soon, late) == 0 && same_files(a, b),
	   "the same under a question's answer: zy_ask returns the answer, and the run that waited draws the frames of the "
	   "one that did not:%s", late);

	/* The release of a press is not held by the wait under it */
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, "3 A press\n+0 until copied 600\n+2 quit\n"))) {
		OK(false, "zy_open with a script: %s", zy_error());
		return;
	}
	said[0] = '\0';
	ok = true;
	for (frame = 0; frame < 40 && !strstr(said, "QUIT"); frame++) {
		if (frame == 20) zy_mark(app, "copied");
		round_logged(app, said, sizeof said);
		if (frame >= 6 && frame < 20 && (zy_button(app, ZY_A) || !app->script.waiting)) ok = false;
	}
	OK(ok && strcmp(said, " 3:down 3:up 5:QUIT") == 0,
	   "a press written over an until comes up in the round after the wait began, the frame standing, and once: nobody "
	   "holds a button through a wait:%s", said);
	zy_close(app);
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, "3 A down\n+0 until copied 600\n+1 A up\n+1 quit\n"))) {
		OK(false, "zy_open with a script: %s", zy_error());
		return;
	}
	said[0] = '\0';
	ok = true;
	for (frame = 0; frame < 40 && !strstr(said, "QUIT"); frame++) {
		if (frame == 20) zy_mark(app, "copied");
		round_logged(app, said, sizeof said);
		if (frame >= 6 && frame < 20 && !zy_button(app, ZY_A)) ok = false;
	}
	OK(ok && strcmp(said, " 3:down 4:up 5:QUIT") == 0, "and a button held on purpose stays down through it:%s", said);
	zy_close(app);
}

/* The frames a question's or the keyboard's leaving takes, at 60 a second */
#define FRAMES_OF(ms) (((ms) * 60 + 999) / 1000)

static void answers_kept(const char *facts_dir, const char *scratch)
{
	const zy_question q = { "Remove Book", "Remove it from the shelf?", "Cancel", "Remove", true, false };
	const int ask_frames = FRAMES_OF(ZY_MS_PRESS + ZY_MS_EXIT), type_frames = FRAMES_OF(ZY_MS_EXIT);
	char script[200], text[32];
	zy_typing typing;
	int k, answer, kept = 0, typed = 0;
	bool ok = true;
	zy_app *app;
	zy_event ev;

	printf("an answer is the player's from the press\n");
	for (k = 1; k <= ask_frames; k++) {
		/* To the other answer, A, and the system's word k frames after A */
		snprintf(script, sizeof script, "12 RIGHT press\n+4 A press\n+%d %s\n", k, k % 4 == 0 ? "pause" : "quit");
		if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, script))) { OK(false, "zy_open with a script: %s", zy_error()); return; }
		clear(app);
		answer = zy_ask(app, &q);
		if (answer == ZY_ANSWER_OTHER && zy_poll(app, &ev) && ev.type == (k % 4 == 0 ? ZY_EV_PAUSE : ZY_EV_QUIT)) kept++;
		else if (ok) {
			printf("       %d frames after A: answer %d, then event %d\n", k, answer, (int)ev.type);
			ok = false;
		}
		zy_close(app);
	}
	OK(ok && kept == ask_frames,
	   "a quit or a pause at each of the %d frames an answer presses in and the panel leaves: the answer taken stands, "
	   "and the event is the app's next (%d of %d)", ask_frames, kept, ask_frames);
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, "12 RIGHT press\n+4 quit\n+2 A press\n"))) { OK(false, "zy_open: %s", zy_error()); return; }
	clear(app);
	answer = zy_ask(app, &q);
	OK(answer == ZY_ANSWER_CUT && zy_poll(app, &ev) && ev.type == ZY_EV_QUIT,
	   "a quit before the press is no answer, with the cursor on the other one too (ZY_ANSWER_CUT)");
	zy_close(app);

	memset(&typing, 0, sizeof typing);
	typing.heading = "Search";
	typing.text = text;
	typing.room = sizeof text;
	ok = true;
	for (k = 1; k <= type_frames; k++) {
		snprintf(script, sizeof script, "12 type the\n+2 START press\n+%d %s\n", k, k % 3 == 0 ? "pause" : "quit");
		if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, script))) { OK(false, "zy_open with a script: %s", zy_error()); return; }
		snprintf(text, sizeof text, "as it was");
		clear(app);
		if (zy_type(app, &typing) && strcmp(text, "the") == 0 && zy_poll(app, &ev) &&
		    ev.type == (k % 3 == 0 ? ZY_EV_PAUSE : ZY_EV_QUIT))
			typed++;
		else if (ok) {
			printf("       %d frames after Done: \"%s\", then event %d\n", k, text, (int)ev.type);
			ok = false;
		}
		zy_close(app);
	}
	OK(ok && typed == type_frames,
	   "and at each of the %d frames the keyboard leaves after Done: the text is taken (%d of %d)", type_frames, typed, type_frames);
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, "12 type the\n+2 quit\n"))) { OK(false, "zy_open: %s", zy_error()); return; }
	snprintf(text, sizeof text, "as it was");
	clear(app);
	OK(!zy_type(app, &typing) && strcmp(text, "as it was") == 0 && zy_poll(app, &ev) && ev.type == ZY_EV_QUIT,
	   "a quit before Done leaves the text as it was");
	zy_close(app);
}

/* What the theme's ground gained at a place in units, the most of its
 * three channels */
static int gained(zy_app *app, int x, int y)
{
	const zy_color g = zy_theme_of(app)->ground;
	const Uint32 p = pixel(app, x, y);
	int r = (int)(p >> 16 & 255) - g.r, gr = (int)(p >> 8 & 255) - g.g, b = (int)(p & 255) - g.b;

	return r > gr ? (r > b ? r : b) : (gr > b ? gr : b);
}

static void drawing_more(const char *facts_dir)
{
	/* The launcher's own picture of a lifted card in the dark theme, a
	 * card of 256 x 328 units on its shelf (Highlight: Lift, its light in
	 * the accent, an ink shadow over it): what its ground gained at the
	 * middle of the card's top edge, of its sides and of its foot */
	enum { LAUNCHER_TOP = 10, LAUNCHER_SIDE = 5, LAUNCHER_FOOT = 4, MARGIN = 8 };
	static const struct { int kind, a, spread; const char *name; } KIND[] = {
		{ ZY_LIFT_FOCUS, ZY_GLOW_FOCUS_A, ZY_GLOW_FOCUS_SPREAD, "focus" },
		{ ZY_LIFT_FOCUS_SMALL, ZY_GLOW_FOCUS_SMALL_A, ZY_GLOW_FOCUS_SMALL_SPREAD, "focus-small" },
		{ ZY_LIFT_PANEL, ZY_GLOW_PANEL_A, ZY_GLOW_PANEL_SPREAD, "panel" },
	};
	const char *name = "A Folder Whose Name Is Longer Than Two Lines Of A Card Can Hold In Any Language";
	const zy_theme *t;
	char said[200] = "";
	int i, w = 256, h = 328, x, y, top = 0, side = 0, lines, tall, two;
	bool ok = true;
	zy_app *app;

	printf("the lift's light at a part's rim, and a text on a few lines\n");
	setenv("ZY_THEME", "dark", 1);
	if (!(app = open_as(facts_dir, "brick.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	t = zy_theme_of(app);
	x = (zy_screen_of(app)->units_w - w) / 2;
	y = (768 - h) / 2;
	for (i = 0; i < (int)(sizeof KIND / sizeof KIND[0]); i++) {
		/* The glow is the system's: all of its light at the box's middle,
		 * and the cube of what is left of the way to its reach elsewhere.
		 * At the middle of a side that is 1 - 1 / spread of the way. */
		const float left = 1.0f - 100.0f / (float)KIND[i].spread;
		const int want = (int)((float)KIND[i].a * left * left * left * (float)t->text_dim.g / 255.0f + 0.5f);
		int got_top, got_side;

		clear(app);
		zy_lift(app, x, y, w, h, ZY_RADIUS_CARD, KIND[i].kind);
		zy_fill_round(app, x, y, w, h, ZY_RADIUS_CARD, t->surface);
		got_top = gained(app, x + w / 2, y - 2);
		got_side = gained(app, x - 2, y + h / 2);
		snprintf(said + strlen(said), sizeof said - strlen(said), " %s %d and %d of %d", KIND[i].name, got_top, got_side, want);
		if (abs(got_top - want) > 2 || abs(got_side - want) > 2) ok = false;
		if (KIND[i].kind == ZY_LIFT_FOCUS) {
			top = got_top;
			side = got_side;
		}
	}
	OK(ok, "zy_lift in the dark theme: at the middle of a card's top and of its side, just off its rim, the ground gains "
	       "what the system's glow gives there from the tokens, to 2 levels:%s", said);
	OK(abs(top - LAUNCHER_TOP) <= MARGIN && abs(side - LAUNCHER_SIDE) <= MARGIN && side >= LAUNCHER_FOOT,
	   "and a card's lift is as strong at its rim as the launcher's own lifted card is in its picture, to %d levels: %d "
	   "over its top (the launcher's %d) and %d at its side (the launcher's %d, under its ink shadow)",
	   MARGIN, top, LAUNCHER_TOP, side, LAUNCHER_SIDE);
	zy_close(app);
	unsetenv("ZY_THEME");

	if (!(app = open_as(facts_dir, "brick.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	t = zy_theme_of(app);
	lines = zy_text_line_count(app, ZY_TEXT_META, 300, name);
	tall = zy_text_box(app, ZY_TEXT_META, 0, 0, 300, ZY_TEXT_MEASURE, t->text, name);
	OK(lines > 3 && tall == lines * ZY_LINE_META && zy_text_line_count(app, ZY_TEXT_META, 300, "One") == 1 &&
	   zy_text_line_count(app, ZY_TEXT_META, 300, "") == 0 && zy_text_line_count(app, ZY_TEXT_META, 0, name) == 0,
	   "zy_text_line_count says the lines a text takes in a width, the lines zy_text_box has for it: %d in 300 units", lines);
	line_marks_boxed(app);
	clear(app);
	two = zy_text_lines(app, ZY_TEXT_META, 100, 100, 300, 2, ZY_TEXT_MEASURE, t->text, name);
	OK(two == 2 * ZY_LINE_META && drawn(app, 0, 0, 1024, 768) == 0 &&
	   zy_text_lines(app, ZY_TEXT_META, 100, 100, 300, 0, 0, t->text, name) == 0 && drawn(app, 0, 0, 1024, 768) == 0,
	   "zy_text_lines measures two lines of it and draws nothing, and no lines asked are none");
	two = zy_text_lines(app, ZY_TEXT_META, 100, 100, 300, 2, 0, t->text, name);
	OK(two == 2 * ZY_LINE_META && drawn(app, 100, 100, 300, ZY_LINE_META) > 0 && drawn(app, 100, 100 + ZY_LINE_META, 300, ZY_LINE_META) > 0 &&
	   drawn(app, 0, 100 + 2 * ZY_LINE_META + 4, 1024, 400) == 0 && drawn(app, 402, 0, 600, 768) == 0 && drawn(app, 0, 0, 98, 768) == 0,
	   "drawn, it is two lines in its width and nothing under them");
	{
		/* The second line is cut with the sign: not the box's second line */
		const int cut = drawn(app, 100, 100 + ZY_LINE_META, 300, ZY_LINE_META);
		Uint32 first[2];
		int whole;

		first[0] = (Uint32)drawn(app, 100, 100, 300, ZY_LINE_META);
		clear(app);
		zy_text_box(app, ZY_TEXT_META, 100, 100, 300, 0, t->text, name);
		first[1] = (Uint32)drawn(app, 100, 100, 300, ZY_LINE_META);
		whole = drawn(app, 100, 100 + ZY_LINE_META, 300, ZY_LINE_META);
		OK(first[0] == first[1] && cut != whole && cut > 0,
		   "its first line is the box's own, and its last is cut with the sign where the text goes on (%d pixels of ink for the box's %d)",
		   cut, whole);
		clear(app);
		zy_text_lines(app, ZY_TEXT_META, 100, 100, 300, lines + 3, 0, t->text, name);
		first[0] = (Uint32)drawn(app, 100, 100, 300, lines * ZY_LINE_META);
		clear(app);
		zy_text_box(app, ZY_TEXT_META, 100, 100, 300, 0, t->text, name);
		OK(first[0] == (Uint32)drawn(app, 100, 100, 300, lines * ZY_LINE_META) &&
		   zy_text_lines(app, ZY_TEXT_META, 100, 100, 300, lines + 3, ZY_TEXT_MEASURE, t->text, name) == tall,
		   "with room for every line nothing is cut: the box's own picture and height");
	}

	/* Whether a line slides */
	clear(app);
	zy_text_fit(app, ZY_TEXT_META, 100, 100, 600, t->text, "Short", ZY_FIT_SLIDE);
	zy_text_fit(app, ZY_TEXT_META, 100, 200, 200, t->text, name, ZY_FIT_ELLIPSIS);
	ok = !zy_sliding(app);
	zy_present(app);
	ok = ok && !zy_sliding(app);
	clear(app);
	zy_text_fit(app, ZY_TEXT_META, 100, 100, 200, t->text, name, ZY_FIT_SLIDE);
	ok = ok && zy_sliding(app);
	zy_present(app);
	ok = ok && zy_sliding(app);
	clear(app);
	zy_present(app);
	OK(ok && !zy_sliding(app) && !zy_sliding(NULL),
	   "zy_sliding: false for a line that fits and for one that is cut, true from the frame a long line slides in, and "
	   "false again once a frame is shown without it");
	zy_close(app);
}

/* The words of a text file, as a book's file has them: each a place and a length */
struct word { int at, n; };

static void measured(const char *facts_dir, const char *words_file)
{
	enum { WORDS_MOST = 40000 };
	static struct word word[WORDS_MOST];
	static float at[1 << 16];
	size_t size = 0, i, from;
	unsigned char *text = whole_file(words_file, &size);
	unsigned long drawn_n = 0, asked = 0, asked_twice = 0;
	float w, one, sum = 0, by_run = 0, space, room = 600, pen = 0;
	int words = 0, calls = 0, k, lines_a = 1, lines_b = 1;
	Uint32 t0, word_ms, run_ms;
	bool ok = true, same = true;
	zy_font *font;
	zy_app *app;

	printf("many words measured\n");
	if (!text) { OK(false, "%s is not there", words_file); return; }
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	if (!(font = zy_font_open(app, NULL, 30, 0))) { OK(false, "zy_font_open: %s", zy_error()); return; }
	for (i = 0; i < size && words < WORDS_MOST;) {
		while (i < size && (text[i] == ' ' || text[i] == '\n' || text[i] == '\t' || text[i] == '\r')) i++;
		from = i;
		while (i < size && text[i] != ' ' && text[i] != '\n' && text[i] != '\t' && text[i] != '\r') i++;
		if (i > from && i - from < 200) {
			word[words].at = (int)from;
			word[words++].n = (int)(i - from);
		}
	}
	/* A reader's own way through a file: each word measured, and a space,
	 * and the line it comes to stand on */
	zy_font_measure(font, " ", 1, &space);
	t0 = SDL_GetTicks();
	for (k = 0; k < words; k++) {
		zy_font_measure(font, (const char *)text + word[k].at, (size_t)word[k].n, &w);
		zy_font_measure(font, " ", 1, &one);
		calls += 2;
		sum += w;
		if (pen > 0 && pen + w > room) {
			lines_a++;
			pen = 0;
		}
		pen += w + one;
	}
	word_ms = SDL_GetTicks() - t0;
	zy__font_counts(font, &drawn_n, &asked, NULL);
	OK(words > 3000 && drawn_n == 0,
	   "%d words of %s measured a word a call, as a reader lays a file out (%d calls, %d lines): no glyph is drawn for a measure",
	   words, words_file, calls, lines_a);
	for (k = 0; k < words; k++) {
		/* The words of plain letters: the face's own table has each pair */
		for (i = 0; i < (size_t)word[k].n && text[word[k].at + (int)i] < 0x80; i++) {}
		if (i == (size_t)word[k].n) zy_font_measure(font, (const char *)text + word[k].at, (size_t)word[k].n, &w);
	}
	zy__font_counts(font, &drawn_n, &asked_twice, NULL);
	for (k = 0; k < words; k++) {
		for (i = 0; i < (size_t)word[k].n && text[word[k].at + (int)i] < 0x80; i++) {}
		if (i == (size_t)word[k].n) zy_font_measure(font, (const char *)text + word[k].at, (size_t)word[k].n, &w);
	}
	zy__font_counts(font, &drawn_n, &asked, NULL);
	OK(asked > 0 && asked_twice == asked && asked < 128 * 128,
	   "and the face is asked for the kerning of two plain letters once: %lu pairs by the second pass, none more in a third", asked);
	/* The same in one call a word: every place in it, its last the width */
	t0 = SDL_GetTicks();
	pen = 0;
	for (k = 0; k < words; k++) {
		const size_t n = (size_t)word[k].n;

		if (zy_font_advances(font, (const char *)text + word[k].at, n, at, sizeof at / sizeof at[0]) != n + 1 || at[0] != 0) ok = false;
		zy_font_measure(font, (const char *)text + word[k].at, n, &w);
		if (at[n] != w) same = false;
		for (i = 1; i <= n; i++)
			if (at[i] < at[i - 1] - 8) ok = false;
		by_run += at[n];
		if (pen > 0 && pen + at[n] > room) {
			lines_b++;
			pen = 0;
		}
		pen += at[n] + space;
	}
	run_ms = SDL_GetTicks() - t0;
	OK(ok && same && by_run == sum && lines_b == lines_a,
	   "zy_font_advances gives every place in a word in one call, its last the width zy_font_measure says: the same %d lines",
	   lines_b);
	{
		/* A run of several words: each place the width of what is before
		 * it, and a character of several bytes one place */
		const char *run = "Na\xc3\xafve caf\xc3\xa9 To AVA";
		const size_t n = strlen(run);
		float part;

		ok = zy_font_advances(font, run, ZY_TO_END, at, sizeof at / sizeof at[0]) == n + 1;
		for (i = 0; i <= n; i++) {
			size_t start = i;

			while (start > 0 && start < n && ((unsigned char)run[start] & 0xC0) == 0x80) start--;
			zy_font_measure(font, run, start, &part);
			if (at[i] != part) ok = false;
		}
		OK(ok && zy_font_advances(font, run, ZY_TO_END, NULL, 0) == n + 1 && zy_font_advances(NULL, run, 3, at, 4) == 0 &&
		   zy_font_advances(font, run, ZY_TO_END, at, 3) == n + 1,
		   "in a run of words each byte has the width of what stands before its character, and with no room it only counts");
	}
	printf("       %d words: %u ms a word a call, %u ms with every place of each (this machine, now)\n", words, (unsigned)word_ms,
	       (unsigned)run_ms);
	{
		/* A face that was just opened: its first widths are the face's own
		 * numbers, asked once a letter, and nothing is drawn for them */
		enum { FIRST = 1000, FIRST_MS = 100 };
		zy_font *fresh = zy_font_open(app, NULL, 41, ZY_FONT_BOLD);
		Uint32 first_ms;

		t0 = SDL_GetTicks();
		for (k = 0; fresh && k < FIRST && k < words; k++)
			zy_font_measure(fresh, (const char *)text + word[k].at, (size_t)word[k].n, &w);
		first_ms = SDL_GetTicks() - t0;
		if (fresh) zy__font_counts(fresh, &drawn_n, &asked, NULL);
		OK(fresh && drawn_n == 0 && first_ms < FIRST_MS,
		   "the first %d measures of a face just opened draw no glyph and take %u ms here, under the %d ms they are held to",
		   FIRST, (unsigned)first_ms, FIRST_MS);
		zy_font_close(fresh);
	}
	{
		unsigned long before = 0, uploads = 0;

		clear(app);
		zy__font_counts(font, &drawn_n, &asked, &before);
		zy_font_draw(font, 10, 100, zy_theme_of(app)->text, "Drawn for the first time, a line of new letters", ZY_TO_END);
		zy__font_counts(font, &drawn_n, &asked, &uploads);
		OK(drawn_n == 15 && uploads == before + 1 && drawn(app, 0, 60, 1024, 60) > 0,
		   "a glyph is drawn into the face's atlas the first time it is drawn, and a line's new glyphs go to the GPU as "
		   "one piece: %lu glyphs, 1 upload", drawn_n);
		before = uploads;
		zy_font_draw(font, 10, 160, zy_theme_of(app)->text, "a line of letters, of fewer", ZY_TO_END);
		zy__font_counts(font, &drawn_n, &asked, &uploads);
		OK(drawn_n == 15 && uploads == before, "and none for a line whose letters are there");
	}
	zy_font_close(font);
	zy_close(app);
	free(text);
}

/* A page of a book: `n` bytes of text set in lines and drawn, as a reader
 * draws one. Its picture's sum. */
static Uint32 page_drawn(zy_app *app, zy_font *font, const char *text, size_t n)
{
	const zy_screen *s = zy_screen_of(app);
	static Uint32 px[1024 * 768];
	Uint32 sum = 0;
	float y = 40;
	int i;

	clear(app);
	while (n && y < 740) {
		size_t fit, took = zy_font_break(font, text, n, 940, &fit, NULL);

		zy_font_draw(font, 40, y, zy_theme_of(app)->text, text, fit);
		text += took;
		n -= took;
		y += 36;
	}
	if (s->w * s->h > (int)(sizeof px / sizeof px[0]) ||
	    SDL_RenderReadPixels(zy_renderer(app), NULL, SDL_PIXELFORMAT_ARGB8888, px, s->w * 4) != 0)
		return 0;
	for (i = 0; i < s->w * s->h; i++) sum = sum * 31 + (px[i] & 0xffffff);
	return sum ? sum : 1;
}

static void first_draw(const char *facts_dir, const char *scratch, const char *words_file)
{
	enum { PAGE = 2400, MOST = 8 };
	unsigned long drawn0 = 0, drawn1 = 0, asked = 0, up0 = 0, up1 = 0, plain_glyphs, total;
	size_t size = 0;
	unsigned char *all = whole_file(words_file, &size);
	char err[700], line[400] = "";
	const char *text;
	Uint32 plain, ready, again;
	int calls = 0, most = 0, most_up = 0;
	zy_font *font;
	long said;
	zy_app *app;
	bool more, ok = true;
	FILE *f;

	printf("a page's first draw in a face\n");
	path_in(err, sizeof err, scratch, "first.err");
	if (!all || size < 4000 + PAGE) { OK(false, "%s is not there", words_file); return; }
	text = (const char *)all + 4000;
	if (!(app = open_as(facts_dir, "brick.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }

	/* Nothing prepared: the page's frame makes every letter it shows */
	font = zy_font_open(app, NULL, 30, 0);
	setenv("ZY_DEBUG", "1", 1);
	quiet_start(err);
	plain = page_drawn(app, font, text, PAGE);
	zy_present(app);
	said = quiet_end(err);
	zy__font_counts(font, &plain_glyphs, &asked, &up0);
	if ((f = fopen(err, "r"))) {
		if (!fgets(line, sizeof line, f)) line[0] = '\0';
		fclose(f);
	}
	snprintf(err + strlen(err), sizeof err - strlen(err), "%s", "");
	{
		char want[64];

		snprintf(want, sizeof want, ": %lu glyphs and 0 lines drawn for the first time in ", plain_glyphs);
		OK(plain && plain_glyphs > 30 && up0 > 0 && said > 0 && strstr(line, "libzyper: frame ") && strstr(line, want) &&
		   strstr(line, "to the GPU in "),
		   "with nothing prepared a page draws right, and its frame makes each letter it shows for the first time: "
		   "%lu glyphs, which ZY_DEBUG says in one line with their time and the textures given to the GPU", plain_glyphs);
	}
	quiet_start(err);
	again = page_drawn(app, font, text, PAGE);
	zy_present(app);
	said = quiet_end(err);
	zy__font_counts(font, &drawn1, &asked, &up1);
	OK(again == plain && drawn1 == plain_glyphs && up1 == up0 && said == 0,
	   "drawn again it makes none and gives the GPU nothing, and a frame that made nothing has no such line");
	unsetenv("ZY_DEBUG");
	zy_font_close(font);

	/* Made ready before: a few letters a call, then a page that makes none */
	font = zy_font_open(app, NULL, 30, 0);
	do {
		zy__font_counts(font, &drawn0, &asked, &up0);
		more = zy_font_prepare(font, text, PAGE);
		zy__font_counts(font, &drawn1, &asked, &up1);
		calls++;
		if ((int)(drawn1 - drawn0) > most) most = (int)(drawn1 - drawn0);
		if ((int)(up1 - up0) > most_up) most_up = (int)(up1 - up0);
		/* A call that says more is left made its whole share */
		if (more && drawn1 - drawn0 != MOST) ok = false;
	} while (more && calls < 1000);
	total = drawn1;
	OK(ok && !more && most == MOST && most_up == 1 && total >= plain_glyphs && calls == (int)((total + MOST) / MOST) && calls > 4,
	   "zy_font_prepare makes a run's letters ready %d a call at the most, one piece of the atlas to the GPU a call, and "
	   "says true while more are left: %lu glyphs in %d calls", MOST, total, calls);
	zy__font_counts(font, &drawn0, &asked, &up0);
	ready = page_drawn(app, font, text, PAGE);
	zy__font_counts(font, &drawn1, &asked, &up1);
	OK(ready == plain && drawn1 == drawn0 && up1 == up0,
	   "the page drawn after it makes no glyph and gives the GPU nothing in its frame, and is the same picture, byte for byte");
	more = zy_font_prepare(font, text, PAGE);
	zy__font_counts(font, &drawn1, &asked, &up1);
	OK(!more && drawn1 == drawn0 && up1 == up0 && !zy_font_prepare(NULL, text, PAGE) && !zy_font_prepare(font, NULL, 4) &&
	   !zy_font_prepare(font, text, 0),
	   "called again for letters that are ready it says false at once and does nothing; and for no font or no text");
	zy_font_close(font);
	zy_close(app);
	free(all);
}

static void sizes_and_picker(const char *facts_dir, const char *scratch)
{
	static const struct { unsigned long long bytes; const char *en, *fr; } SIZE[] = {
		{ 0, "0 KB", "0 Ko" }, { 1, "1 KB", "1 Ko" }, { 1000, "1 KB", "1 Ko" }, { 1001, "2 KB", "2 Ko" },
		{ 212000, "212 KB", "212 Ko" }, { 999999, "1000 KB", "1000 Ko" }, { 1000000, "1 MB", "1 Mo" },
		{ 1499999, "1 MB", "1 Mo" }, { 1500000, "2 MB", "2 Mo" }, { 36900000, "37 MB", "37 Mo" },
		{ 999999999, "1000 MB", "1000 Mo" }, { 1000000000, "1.0 GB", "1,0 Go" }, { 1440000000, "1.4 GB", "1,4 Go" },
		{ 127900000000ull, "127.9 GB", "127,9 Go" }, { 999949999999ull, "999.9 GB", "999,9 Go" },
		{ 999950000000ull, "1.0 TB", "1,0 To" }, { 999999999999ull, "1.0 TB", "1,0 To" },
		{ 1000000000000ull, "1.0 TB", "1,0 To" }, { 1958505086976ull, "2.0 TB", "2,0 To" },
	};
	char out[40], small[4], data[700];
	size_t i;
	bool ok = true;
	zy_app *app;

	printf("a size in words, and whether there is a picker\n");
	unsetenv("ZY_LANG");
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	for (i = 0; i < sizeof SIZE / sizeof SIZE[0]; i++)
		if (!zy_size_text(app, SIZE[i].bytes, out, sizeof out) || strcmp(out, SIZE[i].en) != 0) {
			if (ok) printf("       %llu bytes: \"%s\" (wanted: %s)\n", SIZE[i].bytes, out, SIZE[i].en);
			ok = false;
		}
	OK(ok, "zy_size_text writes a size as the system does: whole kilobytes rounded up, whole megabytes, gigabytes and "
	       "from 1000 GB terabytes with one decimal (%d sizes, the last \"%s\")", (int)(sizeof SIZE / sizeof SIZE[0]), out);
	{
		/* The launcher's own rule (src/sizetext.h), size for size: every
		 * power of ten, the sizes either side of each step, and sizes
		 * between, to a card of 18 EB */
		static const char *const UNIT[] = { " KB", " MB", " GB", " TB" };
		unsigned long long v, step;
		int n = 0;

		for (ok = true, v = 0, step = 1; v < 18000000000000000000ull - step; v += step, n++) {
			char want[48], num[32];
			const enum sizetext_unit unit = sizetext(v, num, sizeof num);

			snprintf(want, sizeof want, "%s%s", num, UNIT[unit]);
			if (!zy_size_text(app, v, out, sizeof out) || strcmp(out, want) != 0) {
				if (ok) printf("       %llu bytes: \"%s\" (the launcher's rule: %s)\n", v, out, want);
				ok = false;
			}
			/* Close steps round each change of unit, wider between */
			if (v >= step * 2000) step *= 10;
			if (v % 1000 == 999 && v < 2000) step = 1;
		}
		for (v = 999; ok && v <= 1000000000000000ull; v *= 1000) {
			unsigned long long near;

			for (near = v - 600; near <= v + 600; near += 100) {
				char want[48], num[32];
				const enum sizetext_unit unit = sizetext(near, num, sizeof num);

				snprintf(want, sizeof want, "%s%s", num, UNIT[unit]);
				if (!zy_size_text(app, near, out, sizeof out) || strcmp(out, want) != 0) ok = false;
				n++;
			}
		}
		OK(ok && n > 100, "and it is the launcher's own rule (src/sizetext.h), number and unit, for %d sizes from 0 bytes to "
		                  "18 EB and round every step of the unit", n);
	}
	OK(!zy_size_text(app, 1440000000, small, sizeof small) && small[0] == '\0' && !zy_size_text(NULL, 1, out, sizeof out) &&
	   out[0] == '\0' && !zy_size_text(app, 1, NULL, 0),
	   "with no room for it, or no app: false and no half of a size");
	OK(!zy_can_pick(app) && !zy_can_pick(NULL), "zy_can_pick: no picker on a computer");
	zy_close(app);
	setenv("ZY_LANG", "fr", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	for (i = 0, ok = true; i < sizeof SIZE / sizeof SIZE[0]; i++)
		if (!zy_size_text(app, SIZE[i].bytes, out, sizeof out) || strcmp(out, SIZE[i].fr) != 0) ok = false;
	OK(ok, "in French it writes octets and a comma, the launcher's own words: \"%s\"", out);
	zy_close(app);
	setenv("ZY_LANG", "pt-BR", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(zy_size_text(app, 1440000000, out, sizeof out) && strcmp(out, "1,4 GB") == 0, "and in Portuguese a comma with GB: \"%s\"", out);
	zy_close(app);
	unsetenv("ZY_LANG");

	/* Where the system started the app and shows the picker */
	path_in(data, sizeof data, scratch, "pick-data");
	mkdir(data, 0755);
	setenv("ZY_APP_DIR", scratch, 1);
	setenv("ZY_DATA_DIR", data, 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	ok = !zy_can_pick(app);
	setenv("ZY_PICKER", "1", 1);
	OK(ok && zy_can_pick(app), "started by the system, false without ZY_PICKER and true with it: the row is offered only there");
	unsetenv("ZY_PICKER");
	zy_close(app);
	unsetenv("ZY_APP_DIR");
	unsetenv("ZY_DATA_DIR");
}

static void refusals_quiet(const char *scratch)
{
	char err[700], manifest[700], *base = SDL_GetBasePath();
	zy_config cfg = { .api = 1 };
	float two[4] = { 0, 0, 1, 1 };
	long said, loud, fault;
	zy_app *app;
	bool ok;

	printf("a refusal is an answer, and a fault is said\n");
	path_in(err, sizeof err, scratch, "refused.err");
	snprintf(manifest, sizeof manifest, "%szyper.manifest", base ? base : "./");
	write_file(manifest, "zyper-pack 1\nid check\nasks card To show your files\n");
	unsetenv("ZY_FACTS");
	unsetenv("ZY_DEBUG");
	if (!(app = zy_open(&cfg))) { OK(false, "zy_open: %s", zy_error()); return; }
	quiet_start(err);
	ok = zy_card_top_make(app, ZY_DIR_CARD, "ZyperOS") == 0 && strstr(zy_error(), "ZyperOS's") &&
	     zy_card_top_make(app, ZY_DIR_CARD, "a:b") == 0 && zy_card_top_make(app, ZY_DIR_CARD2, "Comics") == 0 &&
	     zy_card_bios_put(app, "/etc/hosts", "scph5501.bin", true) == 0 && zy_card_bios_remove(app, "no.bin") == 0 &&
	     !zy_image_open_file(app, "no-such-picture.png", 0) && strstr(zy_error(), "no picture") &&
	     !zy_image_open(app, "not a picture", 13, 0) && !zy_save(app, "../up", "x", 1) && strstr(zy_error(), "plain file name") &&
	     !zy_pick_folder(app) && !zy_font_open(app, "zyper.manifest", 20, 0) && !zy_image_open_art(app, "NO-SUCH");
	said = quiet_end(err);
	OK(ok && said == 0, "eleven calls refused for what they were asked (a name, a file, a card that is out, a picker that "
	                    "is not there): each says why in zy_error, and none says a word on stderr (%ld bytes)", said);
	setenv("ZY_DEBUG", "1", 1);
	quiet_start(err);
	zy_card_top_make(app, ZY_DIR_CARD, "ZyperOS");
	zy_image_open_file(app, "no-such-picture.png", 0);
	loud = quiet_end(err);
	setenv("ZY_DEBUG", "0", 1);
	quiet_start(err);
	zy_card_top_make(app, ZY_DIR_CARD, "ZyperOS");
	said = quiet_end(err);
	unsetenv("ZY_DEBUG");
	OK(loud > 40 && said == 0, "with ZY_DEBUG each is on stderr too (%ld bytes for two), and with ZY_DEBUG=0 none", loud);
	quiet_start(err);
	zy_fill_poly(app, two, 2, zy_theme_of(app)->text);
	zy_lift(app, 0, 0, 10, 10, 0, 99);
	fault = quiet_end(err);
	OK(fault > 40, "a fault is said with no switch: a call written wrong, in words on stderr (%ld bytes for two)", fault);
	zy_close(app);
	unlink(manifest);
	snprintf(manifest, sizeof manifest, "%s.zyper/card", base ? base : "./");
	wipe(manifest);
	SDL_free(base);
}

/* Whether a write is refused at `path` (a folder: a file made in it; a
 * file: opened for writing), for whoever is not root */
static bool kept_there(const char *path)
{
	char probe[900];
	struct stat st;
	int fd;

	if (geteuid() == 0) return true;
	if (stat(path, &st) != 0) return false;
	if (!S_ISDIR(st.st_mode)) {
		if ((fd = open(path, O_WRONLY)) >= 0) close(fd);
		return fd < 0 && errno == EACCES;
	}
	path_in(probe, sizeof probe, path, "probe");
	if ((fd = open(probe, O_WRONLY | O_CREAT, 0644)) >= 0) {
		close(fd);
		unlink(probe);
	}
	return fd < 0 && errno == EACCES;
}

static bool empty_folder(const char *dir, const char *name)
{
	char path[900];
	struct dirent *e;
	bool empty = true;
	DIR *list;

	path_in(path, sizeof path, dir, name);
	if (!(list = opendir(path))) return false;
	while ((e = readdir(list)) != NULL)
		if (strcmp(e->d_name, ".") != 0 && strcmp(e->d_name, "..") != 0) empty = false;
	closedir(list);
	return empty;
}

/* A card request to its end: its result, with every ZY_EV_CARD_PROGRESS on
 * the way counted and held to its rules */
static zy_card_result card_to_end(zy_app *app, unsigned id, int *progress, bool *ok)
{
	unsigned long long done = 0, total = 0, was = 0;
	unsigned last = zy_time(app);
	zy_event ev;
	int round;

	*progress = 0;
	for (round = 0; round < 2000; round++) {
		while (zy_poll(app, &ev)) {
			if (ev.type == ZY_EV_CARD_DONE) return ev.id == id ? ev.result : ZY_CARD_FAILED;
			if (ev.type != ZY_EV_CARD_PROGRESS) continue;
			(*progress)++;
			/* Its own number, further than the last, a few a second at the most */
			if (ev.id != id || !zy_card_progress(app, id, &done, &total) || done <= was || done > total ||
			    zy_time(app) - last < ZY__CARD_FAR_MS)
				*ok = false;
			was = done;
			last = zy_time(app);
		}
		clear(app);
		zy_present(app);
	}
	return ZY_CARD_FAILED;
}

static void card_names(const char *facts_dir, const char *scratch)
{
	static const char *const NAMES[] = {
		"Comics", "My Photos", "x~y", "com0", "", "a/b", "a:b", " lead", "dot.", "\xff", "DEVELO~1", "A~1", ".hidden", ".", "..",
		"ZyperOS", "zyperos", "ZYPEROS.next", "ZyperOS.", "ZyperOSS", "TortOS", "Apps", "APPS", "Developer", "Emulators",
		"emulators", "Bios", "BIOS", "Ports", "ports", "Roms", "roms", "Roms 2", "Saves", "Music", "Save States", "Screenshots",
		"System Volume Information", "Card", "Card 2", "CON", "nul", "LPT9", "COM",
	};
	static const char *const OPTIONAL[] = { "bios7.bin", "bios9.bin", "firmware.bin", "gba_bios.bin", "bios.min", "5200.rom",
	                                        "7800 BIOS (U).rom", "bios_CD_E.bin", "bios_CD_J.bin" };
	char *base = SDL_GetBasePath(), manifest[700], card[700], card2[700], path[900], from[900];
	const char *system_of = NULL, *name;
	int kinds[4] = { 0, 0, 0, 0 }, progress = 0, optional = 0, hidden = 0;
	unsigned long long done = 1, total = 1;
	unsigned id;
	bool ok = true, far_ok = true, on_card;
	struct stat st;
	zy_card_result r, made;
	zy_event ev;
	zy_app *app;
	size_t i;
	int fd;

	printf("a card's names looked at, its BIOS files, and how far a copy is\n");
	for (i = 0; i < sizeof NAMES / sizeof NAMES[0]; i++) {
		const enum zyrun_card_kind sys = zyrun_card_top(NAMES[i]);
		const zy_card_top got = zy_card_top_kind(NULL, NAMES[i]);
		const zy_card_top want = sys == ZYRUN_CARD_HIDDEN ? ZY_TOP_HIDDEN : sys == ZYRUN_CARD_KEPT ? ZY_TOP_KEPT :
		                         sys == ZYRUN_CARD_GAMES ? ZY_TOP_GAMES : ZY_TOP_OPEN;

		kinds[got]++;
		if (got != want || zy_card_own(NULL, NAMES[i]) != (got != ZY_TOP_OPEN || !cardown_free(NAMES[i]))) {
			if (ok) printf("       \"%s\": kind %d, the box's layer %d\n", NAMES[i], (int)got, (int)sys);
			ok = false;
		}
	}
	OK(ok && kinds[ZY_TOP_OPEN] && kinds[ZY_TOP_GAMES] && kinds[ZY_TOP_KEPT] && kinds[ZY_TOP_HIDDEN] &&
	   zy_card_top_kind(NULL, NULL) == ZY_TOP_HIDDEN,
	   "zy_card_top_kind is the layer the box gives a folder of that name, for each of %d names: %d open, %d a games "
	   "root, %d kept, %d hidden; and zy_card_own is every name that is not open, with the system's folders and Windows's names",
	   (int)(sizeof NAMES / sizeof NAMES[0]), kinds[ZY_TOP_OPEN], kinds[ZY_TOP_GAMES], kinds[ZY_TOP_KEPT], kinds[ZY_TOP_HIDDEN]);
	for (i = 0; (name = zy__card_hidden((int)i)) != NULL; i++)
		if (zyrun_card_top(name) != ZYRUN_CARD_HIDDEN) ok = false;
	hidden = (int)i;
	OK(zy_card_litter(NULL, "System Volume Information") && zy_card_litter(NULL, "SYSTEM VOLUME INFORMATION") &&
	   cardown_litter("system volume information") && zy_card_top_kind(NULL, "System Volume Information") == ZY_TOP_OPEN &&
	   zy_card_own(NULL, "System Volume Information") && !zy_card_litter(NULL, "Saves") && !zy_card_litter(NULL, "Comics") &&
	   !cardown_litter("Comics") && !zy_card_litter(NULL, ".Trashes") && zy_card_top_kind(NULL, ".Trashes") == ZY_TOP_HIDDEN &&
	   !zy_card_litter(NULL, NULL),
	   "zy_card_litter: the folder a computer leaves at a card's top is the table's (src/cardown.h), open to the box and "
	   "nobody's to take; a dot name is hidden by its dot");
	OK(ok && hidden >= 3 && zy__card_ports("ports") == zyrun_card_ports("ports") && zy__card_ports("PORTS") && !zy__card_ports("Port") &&
	   !zyrun_card_ports("Port"), "the %d names the stand-in makes empty are the box's hidden ones, and a games root's ports its ports", hidden);
	/* The folders of the systems whose games are programs: the box's own
	 * answer for each, and the reason an app can say */
	{
		static const char *const RUNS[] = { "J2ME", "j2me", "OpenBOR", "OPENBOR", "openbor" };
		static const char *const DATA[] = { "GBA", "TIC-80", "PICO-8", "Dreamcast", "J2ME2", "Java", "OpenBOR 2", "" };
		const char *in;

		for (i = 0, ok = true; i < sizeof RUNS / sizeof RUNS[0]; i++)
			if (zy_card_in_kind(NULL, "Roms", RUNS[i]) != ZY_IN_PROGRAMS || zy_card_in_kind(NULL, "roms", RUNS[i]) != ZY_IN_PROGRAMS ||
			    zy_card_in_kind(NULL, NULL, RUNS[i]) != ZY_IN_PROGRAMS || !zyrun_card_runs(RUNS[i]) ||
			    zy_card_top_kind(NULL, RUNS[i]) != ZY_TOP_KEPT || zyrun_card_top(RUNS[i]) != ZYRUN_CARD_KEPT ||
			    !zy_card_own(NULL, RUNS[i])) {
				printf("       \"%s\" is not a folder of programs to the library and to the box alike\n", RUNS[i]);
				ok = false;
			}
		for (i = 0; i < sizeof DATA / sizeof DATA[0]; i++)
			if (zy_card_in_kind(NULL, "Roms", DATA[i]) != ZY_IN_PLAIN || zyrun_card_runs(DATA[i])) ok = false;
		OK(ok, "zy_card_in_kind: the folder of a system whose games are programs (Java's, OpenBOR's) is ZY_IN_PROGRAMS in a "
		       "games root and at a card's top, in any case of its letters, where the box keeps it read only; a system "
		       "whose games are data is plain, and so is a name that only looks like one");
		OK(zy_card_in_kind(NULL, "Roms", "Ports") == ZY_IN_PORTS && zy_card_in_kind(NULL, NULL, "ports") == ZY_IN_PORTS &&
		   zy_card_in_kind(NULL, NULL, "Bios") == ZY_IN_PLAIN && zy_card_in_kind(NULL, NULL, "Emulators") == ZY_IN_PLAIN &&
		   zy_card_in_kind(NULL, "Roms", NULL) == ZY_IN_PLAIN && zy_card_in_kind(NULL, "Music", "J2ME") == ZY_IN_PLAIN,
		   "a games root's ports are ZY_IN_PORTS; Bios and Emulators are kept for no reason of this kind; a folder named "
		   "as such a system's in a folder of the player's is the player's");
		in = zyrun_card_runs_in("saves", 0);
		OK(zy_card_in_kind(NULL, "Saves", "openbor") == ZY_IN_PROGRAMS && zy_card_in_kind(NULL, "SAVES", "OpenBOR") == ZY_IN_PROGRAMS &&
		   zy_card_in_kind(NULL, "Saves", "GBA") == ZY_IN_PLAIN && zy_card_in_kind(NULL, "Music", "openbor") == ZY_IN_PLAIN &&
		   in && strcmp(in, "openbor") == 0 && !zyrun_card_runs_in("saves", 1) && !zyrun_card_runs_in("Music", 0) &&
		   zy__card_runs_in("Saves", 0) && strcmp(zy__card_runs_in("Saves", 0), in) == 0 && !zy__card_runs_in("Saves", 1),
		   "and what such a system loads from a folder of the player's (Saves/openbor) is ZY_IN_PROGRAMS there, the "
		   "box's own answer, and no other folder of Saves is");
	}

	/* The BIOS names a system runs without */
	for (i = 0, ok = true; i < sizeof OPTIONAL / sizeof OPTIONAL[0]; i++)
		if (!zy_card_bios_known(NULL, OPTIONAL[i], &system_of) || !zy_card_bios_optional(NULL, OPTIONAL[i]) ||
		    cardask_bios(OPTIONAL[i]) < 0)
			ok = false;
	for (i = 0; zy_card_bios_list(NULL, (int)i, &name, NULL, NULL); i++) optional += zy_card_bios_optional(NULL, name);
	OK(ok && optional == (int)(sizeof OPTIONAL / sizeof OPTIONAL[0]) && !zy_card_bios_optional(NULL, "scph5501.bin") &&
	   !zy_card_bios_optional(NULL, "disksys.rom") && !zy_card_bios_optional(NULL, "no.bin") && !zy_card_bios_optional(NULL, NULL) &&
	   zy_card_bios_known(NULL, "GBA_BIOS.BIN", &system_of) && strcmp(system_of, "Game Boy Advance") == 0,
	   "zy_card_bios_optional: the %d names a system runs without, each one the system's doer takes too, and none that a "
	   "system asks for; gba_bios.bin is the Game Boy Advance's", optional);

	/* The stand-in wears the box's rules */
	snprintf(manifest, sizeof manifest, "%szyper.manifest", base ? base : "./");
	snprintf(card, sizeof card, "%s.zyper/card", base ? base : "./");
	snprintf(card2, sizeof card2, "%s.zyper/card2", base ? base : "./");
	wipe(card);
	wipe(card2);
	snprintf(path, sizeof path, "%s.zyper", base ? base : "./");
	mkdir(path, 0755);
	mkdir(card, 0755);
	for (i = 0; i < 6; i++) {
		static const char *const MADE[] = { "Roms", "Roms/Game Boy", "Roms/Ports", "Bios", "Bios/dc", "Emulators" };

		path_in(path, sizeof path, card, MADE[i]);
		mkdir(path, 0755);
	}
	path_in(path, sizeof path, card, "Bios/dc/dc_boot.bin");
	write_file(path, "a BIOS that was there");
	path_in(path, sizeof path, card, "Roms/Ports/port.sh");
	write_file(path, "#!/bin/sh\n");
	path_in(path, sizeof path, card, "loose.txt");
	write_file(path, "a loose file at the top");
	write_file(manifest, "zyper-pack 1\nid check\nasks card To show your files\n");
	unsetenv("ZY_FACTS");
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, "100000 quit\n"))) { OK(false, "zy_open: %s", zy_error()); return; }
	ok = true;
	for (i = 0; (name = zy__card_hidden((int)i)) != NULL; i++) {
		path_in(path, sizeof path, card, name);
		if (!empty_folder(card, name) || !kept_there(path)) ok = false;
	}
	OK(ok, "the stand-in has each of the system's own names as an empty folder nothing is written in, as the box gives them");
	path_in(path, sizeof path, card, "Roms/Game Boy");
	path_in(from, sizeof from, card, "Roms/Ports/port.sh");
	OK(kept_there(card) && kept_there(path) == (geteuid() == 0) && access(path, W_OK) == 0 &&
	   (path_in(path, sizeof path, card, "Roms"), kept_there(path)) &&
	   (path_in(path, sizeof path, card, "Roms/Ports"), kept_there(path)) && kept_there(from) &&
	   (path_in(path, sizeof path, card, "Bios"), kept_there(path)) &&
	   (path_in(path, sizeof path, card, "Bios/dc"), kept_there(path)) &&
	   (path_in(path, sizeof path, card, "Bios/dc/dc_boot.bin"), kept_there(path)) &&
	   (path_in(path, sizeof path, card, "Emulators"), kept_there(path)) &&
	   (path_in(path, sizeof path, card, "loose.txt"), kept_there(path)) && file_is(path, "a loose file at the top"),
	   "and is read only where a card is while the app is open: its top and a loose file at it, Bios with what is in it, "
	   "Emulators, a games root's own top and its ports, by their modes (EACCES for the box's EROFS); a system's folder of "
	   "games is the app's");

	{
		/* The Bios folder as the card spells it, and where there is none
		 * yet as the system will make it */
		char want[900], other[900];
		const char *dir = zy_card_bios_dir(app);

		path_in(want, sizeof want, card, "Bios");
		ok = dir && strcmp(dir, want) == 0;
		chmod(card, 0755);
		path_in(other, sizeof other, card, "BIOS-moved");
		ok = rename(want, other) == 0 && ok;
		dir = zy_card_bios_dir(app);
		ok = dir && strcmp(dir, want) == 0 && access(dir, F_OK) != 0 && ok;
		path_in(want, sizeof want, card, "bios");
		ok = rename(other, want) == 0 && ok;
		zy__standin_modes(app);
		dir = zy_card_bios_dir(app);
		path_in(other, sizeof other, card, "Bios");
		/* On a card that holds two cases of a letter to be one name the
		 * folder is the one name; on one that tells them apart it is as
		 * it was renamed */
		OK(ok && dir && (strcmp(dir, want) == 0 || strcmp(dir, other) == 0) && access(dir, R_OK) == 0 && !zy_card_bios_dir(NULL),
		   "zy_card_bios_dir: the Bios folder's path as the card spells it, and where there is none yet the one the "
		   "system makes: no app writes its name (%s)", dir ? strrchr(dir, '/') + 1 : "none");
		chmod(card, 0755);
		rename(want, other);
		zy__standin_modes(app);
	}
	/* A name looked at, with nothing asked and nothing changed */
	ok = true;
	for (i = 0; i < sizeof NAMES / sizeof NAMES[0]; i++) {
		r = zy_card_top_check(app, ZY_DIR_CARD, NAMES[i]);
		id = zy_card_top_make(app, ZY_DIR_CARD, NAMES[i]);
		if (!id) {
			made = zy_card_refused(app);
		} else {
			made = ZY_CARD_FAILED;
			while (!zy_poll(app, &ev) || ev.type != ZY_EV_CARD_DONE) {}
			made = ev.result;
			if (made == ZY_CARD_DONE) {
				id = zy_card_top_remove(app, ZY_DIR_CARD, NAMES[i]);
				while (id && (!zy_poll(app, &ev) || ev.type != ZY_EV_CARD_DONE)) {}
			}
		}
		if (r != made) {
			if (ok) printf("       \"%s\": the look says %s, the request %s\n", NAMES[i], zy_card_result_text(r), zy_card_result_text(made));
			ok = false;
		}
	}
	OK(ok && zy_card_top_check(app, ZY_DIR_CARD, "Comics") == ZY_CARD_DONE && !is_folder_at(card, "Comics") &&
	   zy_card_top_check(app, ZY_DIR_CARD, "ROMS") == ZY_CARD_OWN && zy_card_top_check(app, ZY_DIR_CARD, "a:b") == ZY_CARD_BAD_NAME &&
	   zy_card_top_check(app, ZY_DIR_CARD2, "Comics") == ZY_CARD_GONE && zy_card_top_check(NULL, ZY_DIR_CARD, "Comics") == ZY_CARD_NOT_ALLOWED &&
	   zy_card_refused(app) != ZY_CARD_GONE,
	   "zy_card_top_check says of each of %d names what zy_card_top_make then says, with nothing made and nothing asked: "
	   "free, ZyperOS's, no name a card takes, no such card", (int)(sizeof NAMES / sizeof NAMES[0]));
	OK(card_done(app, zy_card_top_make(app, ZY_DIR_CARD, "Comics"), ZY_CARD_DONE) && zy_card_top_check(app, ZY_DIR_CARD, "comics") == ZY_CARD_EXISTS &&
	   (path_in(path, sizeof path, card, "Comics"), access(path, W_OK) == 0) && kept_there(card),
	   "a name that is taken in another case is taken; a folder made is the app's to write, and the top is read only again");
	chmod(card, 0755);
	path_in(path, sizeof path, card, "lnk");
	if (symlink("Comics", path) != 0) ok = false;
	zy__standin_modes(app);
	OK(zy_card_top_check_rename(app, ZY_DIR_CARD, "Comics", "COMICS") == ZY_CARD_DONE &&
	   zy_card_top_check_rename(app, ZY_DIR_CARD, "Comics", "Comics") == ZY_CARD_DONE &&
	   zy_card_top_check_rename(app, ZY_DIR_CARD, "Comics", "Roms") == ZY_CARD_OWN &&
	   zy_card_top_check_rename(app, ZY_DIR_CARD, "Comics", "a/b") == ZY_CARD_BAD_NAME &&
	   zy_card_top_check_rename(app, ZY_DIR_CARD, "Nothing", "x") == ZY_CARD_NOT_THERE &&
	   zy_card_top_check_rename(app, ZY_DIR_CARD, "lnk", "x") == ZY_CARD_NOT_PLAIN &&
	   zy_card_top_check_rename(app, ZY_DIR_CARD, "Bios", "Old") == ZY_CARD_OWN &&
	   zy_card_top_check_rename(app, ZY_DIR_CARD, "lnk", "comics") == ZY_CARD_NOT_PLAIN &&
	   card_done(app, zy_card_top_make(app, ZY_DIR_CARD, "Other"), ZY_CARD_DONE) &&
	   zy_card_top_check_rename(app, ZY_DIR_CARD, "Other", "comics") == ZY_CARD_EXISTS && is_folder_at(card, "Comics") &&
	   card_done(app, zy_card_top_rename(app, ZY_DIR_CARD, "Other", "comics"), ZY_CARD_EXISTS) &&
	   card_done(app, zy_card_top_rename(app, ZY_DIR_CARD, "Comics", "COMICS"), ZY_CARD_DONE) && is_folder_at(card, "COMICS"),
	   "zy_card_top_check_rename holds a rename to its own rule: the entry's own name in another case is free, another "
	   "entry's is taken, and what is not there, a link or the system's is said; the requests say the same");
	/* A look is no promise: the card changes, and the request's result counts */
	r = zy_card_top_check(app, ZY_DIR_CARD, "Later");
	chmod(card, 0755);
	path_in(path, sizeof path, card, "Later");
	mkdir(path, 0755);
	zy__standin_modes(app);
	OK(r == ZY_CARD_DONE && card_done(app, zy_card_top_make(app, ZY_DIR_CARD, "Later"), ZY_CARD_EXISTS),
	   "a look is no promise: a name that was free and is taken before the request has the request's result");

	/* A long copy says how far it is */
	path_in(path, sizeof path, card, "COMICS/big.bin");
	if ((fd = open(path, O_WRONLY | O_CREAT, 0644)) < 0 || ftruncate(fd, 9 * 1024 * 1024) != 0) far_ok = false;
	if (fd >= 0) close(fd);
	id = zy_card_bios_put(app, path, "gba_bios.bin", false);
	ok = id != 0 && zy_card_progress(app, id, &done, &total) && done == 0 && total == 9 * 1024 * 1024 &&
	     !zy_card_progress(app, id + 1, &done, &total) && total == 0;
	r = card_to_end(app, id, &progress, &far_ok);
	path_in(from, sizeof from, card, "Bios/gba_bios.bin");
	OK(ok && r == ZY_CARD_DONE && far_ok && progress >= 2 && progress <= 4 && !zy_card_progress(app, id, &done, &total) &&
	   zy_card_bios_list(app, 16, &name, NULL, &on_card) && strcmp(name, "gba_bios.bin") == 0 && on_card && kept_there(from),
	   "a BIOS file of 9 MB put: zy_card_progress says its bytes from the first round, ZY_EV_CARD_PROGRESS comes %d times "
	   "on the way, each further on and none sooner than %d ms after the last, and then it is done and in Bios, read only",
	   progress, ZY__CARD_FAR_MS);
	path_in(path, sizeof path, card, "COMICS/small.bin");
	write_file(path, "a BIOS of a few bytes");
	id = zy_card_bios_put(app, path, "bios.min", false);
	r = card_to_end(app, id, &progress, &far_ok);
	OK(r == ZY_CARD_DONE && progress == 0 && card_done(app, zy_card_bios_remove(app, "BIOS.MIN"), ZY_CARD_DONE) &&
	   (path_in(from, sizeof from, card, "Bios/dc/dc_boot.bin"), file_is(from, "a BIOS that was there")),
	   "a short copy is done on the next round with no word on the way, an optional name is removed as any is, and "
	   "what was in Bios is as it was");
	zy_close(app);
	path_in(path, sizeof path, card, "Bios/new-by-hand.bin");
	write_file(path, "x");
	OK(file_is(path, "x") && stat(card, &st) == 0 && (st.st_mode & S_IWUSR) && (geteuid() == 0 || !kept_there(card)), "once the app is closed every write bit is back: the stand-in is a folder like any other");
	unlink(manifest);
	wipe(card);
	SDL_free(base);
}

/* How far a copy is, on a handheld's pipe: the check is the system */
static void card_far(const char *facts_dir, const char *scratch)
{
	unsigned char rec[CARDASK_RECORD], said[CARDASK_SAID], far_rec[CARDASK_FAR];
	char path[900], from[900], card[700];
	unsigned long long done = 0, total = 0;
	uint32_t id2, d, t;
	int ask_fd, said_fd;
	struct cardask ask;
	unsigned id;
	zy_event ev;
	zy_app *app;
	bool ok;

	printf("how far a copy is, as the system says it\n");
	cardask_far(far_rec, 77, 1000, 5000);
	OK(CARDASK_FAR == ZY__CARD_FAR && CARDASK_FAR_MARK == ZY__CARD_FAR_MARK && CARDASK_FAR_MS == ZY__CARD_FAR_MS &&
	   CARDDO_PIECE == ZY__CARD_PIECE && cardask_far_read(far_rec, &id2, &d, &t) && id2 == 77 && d == 1000 && t == 5000 &&
	   (far_rec[0] = CARDASK_SAID_MARK, !cardask_far_read(far_rec, &id2, &d, &t)),
	   "the record, its mark, its pace and a copy's piece are one in the library and in the system, and the system reads back what it writes");
	path_in(path, sizeof path, scratch, "far-app");
	mkdir(path, 0755);
	setenv("ZY_APP_DIR", path, 1);
	path_in(path, sizeof path, scratch, "far-data");
	mkdir(path, 0755);
	setenv("ZY_DATA_DIR", path, 1);
	path_in(path, sizeof path, scratch, "far-media");
	wipe(path);
	mkdir(path, 0755);
	setenv("ZY_MEDIA_DIR", path, 1);
	path_in(card, sizeof card, scratch, "far-media/Card");
	mkdir(card, 0755);
	path_in(path, sizeof path, scratch, "far-media/.cards");
	mkdir(path, 0755);
	path_in(path, sizeof path, scratch, "far-media/.cards/ask");
	path_in(from, sizeof from, scratch, "far-media/.cards/said");
	ask_fd = mkfifo(path, 0600) == 0 ? open(path, O_RDONLY | O_NONBLOCK) : -1;
	said_fd = mkfifo(from, 0600) == 0 ? open(from, O_RDWR | O_NONBLOCK) : -1;
	if (ask_fd < 0 || said_fd < 0) { OK(false, "the check's own pipes: %s", strerror(errno)); return; }
	setenv("ZY_ALLOWED", "card", 1);
	setenv("ZY_CARD_ASK", path, 1);
	setenv("ZY_CARD_SAID", from, 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	path_in(path, sizeof path, card, "Downloads/dc_boot.bin");
	id = zy_card_bios_put(app, path, "dc/dc_boot.bin", true);
	ok = id != 0 && read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec && cardask_read(rec, &ask) && ask.what == CARDASK_BIOS_PUT;
	ok = ok && zy_card_progress(app, id, &done, &total) && done == 0 && total == 0 && !zy_poll(app, &ev);
	cardask_far(far_rec, id, 524288, 2097152);
	ok = ok && write(said_fd, far_rec, sizeof far_rec) == (ssize_t)sizeof far_rec;
	OK(ok && zy_poll(app, &ev) && ev.type == ZY_EV_CARD_PROGRESS && ev.id == id && zy_card_progress(app, id, &done, &total) &&
	   done == 524288 && total == 2097152 && !zy_poll(app, &ev),
	   "what the system says of a copy on its way is ZY_EV_CARD_PROGRESS with the request's number, and zy_card_progress its bytes");
	cardask_far(far_rec, id + 9, 1, 2);
	ok = write(said_fd, far_rec, sizeof far_rec) == (ssize_t)sizeof far_rec && !zy_poll(app, &ev);
	cardask_far(far_rec, id, 1048576, 2097152);
	ok = ok && write(said_fd, far_rec, 5) == 5 && !zy_poll(app, &ev) && write(said_fd, far_rec + 5, sizeof far_rec - 5) == (ssize_t)sizeof far_rec - 5;
	ok = ok && zy_poll(app, &ev) && ev.type == ZY_EV_CARD_PROGRESS && zy_card_progress(app, id, &done, &total) && done == 1048576;
	/* The last word of the way and the answer, read in one round */
	cardask_far(far_rec, id, 2097152, 2097152);
	cardask_said(said, id, CARDASK_DONE);
	ok = ok && write(said_fd, far_rec, sizeof far_rec) == (ssize_t)sizeof far_rec && write(said_fd, said, sizeof said) == (ssize_t)sizeof said;
	OK(ok && zy_poll(app, &ev) && ev.type == ZY_EV_CARD_PROGRESS && zy_poll(app, &ev) && ev.type == ZY_EV_CARD_DONE &&
	   ev.id == id && ev.result == ZY_CARD_DONE && !zy_card_progress(app, id, &done, &total) && done == 0 && !zy_poll(app, &ev),
	   "a word for another number is none, one read in two pieces is one, and after the answer there is no way to be on");
	id = zy_card_top_make(app, ZY_DIR_CARD, "Comics");
	cardask_far(far_rec, id, 1, 2);
	cardask_said(said, id, CARDASK_DONE);
	ok = id && read(ask_fd, rec, sizeof rec) == (ssize_t)sizeof rec && write(said_fd, far_rec, sizeof far_rec) == (ssize_t)sizeof far_rec &&
	     write(said_fd, "\x01\x02\x03", 3) == 3 && write(said_fd, said, sizeof said) == (ssize_t)sizeof said;
	OK(ok && zy_poll(app, &ev) && ev.type == ZY_EV_CARD_DONE && ev.id == id && !zy_poll(app, &ev),
	   "no such word for a request that copies nothing, and bytes that start no record are read past to the answer");
	zy_close(app);
	close(ask_fd);
	close(said_fd);
	unsetenv("ZY_CARD_ASK");
	unsetenv("ZY_CARD_SAID");
	unsetenv("ZY_MEDIA_DIR");
	unsetenv("ZY_ALLOWED");
	unsetenv("ZY_APP_DIR");
	unsetenv("ZY_DATA_DIR");
}

/* The pixels of a picture drawn at its own size on the theme's ground */
static Uint32 picture_sum(zy_app *app, zy_image *image)
{
	SDL_Rect r = { 0, 0, 128, 128 };
	static Uint32 px[128 * 128];
	Uint32 sum = 0;
	int i;

	SDL_SetRenderDrawColor(zy_renderer(app), 0, 0, 0, 255);
	SDL_RenderClear(zy_renderer(app));
	zy_image_draw(image, 0, 0, zy_units(app, 128), zy_units(app, 128), ZY_IMAGE_NEAREST);
	if (SDL_RenderReadPixels(zy_renderer(app), &r, SDL_PIXELFORMAT_ARGB8888, px, 128 * 4) != 0) return 0;
	for (i = 0; i < 128 * 128; i++) sum = sum * 31 + (px[i] & 0xffffff);
	return sum;
}

static void art(const char *facts_dir, const char *scratch, const char *art_dir)
{
	zy_config cfg = { .api = 1 };
	char *base = SDL_GetBasePath(), manifest[700], card[700], card2[700], path[900], err[700];
	char real[PATH_MAX];   /* realpath() writes up to PATH_MAX: glibc refuses a smaller one */
	Uint32 light = 0, dark = 1, other = 0;
	zy_image *image, *again;
	int w = 0, h = 0, keys = 0;
	const char *key;
	zy_app *app;
	long said;
	bool ok;

	printf("the system's art\n");
	path_in(err, sizeof err, scratch, "art.err");
	if (!realpath(art_dir, real)) { OK(false, "%s is not there", art_dir); return; }
	setenv("ZY_ART", art_dir, 1);
	if (!(app = open_as(facts_dir, "brick.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	image = zy_image_open_art(app, "GB");
	again = zy_image_open_art(app, "gb");
	OK(image && again && zy_image_size(image, &w, &h) && w == 128 && h == 128 && (light = picture_sum(app, image)) != 0 &&
	   picture_sum(app, again) == light,
	   "zy_image_open_art opens a design by its key, in any case of its letters, from the system's folder (ZY_ART): GB, %d x %d pixels", w, h);
	zy_image_close(again);
	again = zy_image_open_art(app, "ROMS");
	OK(again && (other = picture_sum(app, again)) != 0 && other != light, "a card folder's design is another picture: ROMS");
	zy_image_close(again);
	for (keys = 0, ok = true; (key = zy__art_key("gb")) && keys < 200; keys++) {
		static const char *const SOME[] = { "32X", "APPS", "BGM", "BIOS", "BOOKS", "FOLDER", "MUSIC", "PORTS", "PS1", "SAVES",
		                                    "SNES", "STATES", "VIDEOS", "WSC" };

		if (keys == (int)(sizeof SOME / sizeof SOME[0])) break;
		if (!(again = zy_image_open_art(app, SOME[keys]))) ok = false;
		zy_image_close(again);
	}
	OK(ok, "and so are %d more of its keys, a system's and a folder's", keys);
	quiet_start(err);
	ok = !zy_image_open_art(app, "NOPE") && strstr(zy_error(), "no design") && !zy_image_open_art(app, "../GB") &&
	     !zy_image_open_art(app, "") && !zy_image_open_art(app, NULL) && !zy_image_open_art(NULL, "GB");
	said = quiet_end(err);
	OK(ok && said == 0, "a key that is no design is refused in zy_error and opens no file: %s", zy_error());
	zy_image_close(image);
	zy_close(app);
	setenv("ZY_THEME", "dark", 1);
	if (!(app = open_as(facts_dir, "brick.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	image = zy_image_open_art(app, "GB");
	OK(image && (dark = picture_sum(app, image)) == light, "in the dark theme it is the same picture");
	zy_image_close(image);
	zy_close(app);
	unsetenv("ZY_THEME");
	path_in(path, sizeof path, scratch, "no-art-here");
	mkdir(path, 0755);
	setenv("ZY_ART", path, 1);
	if (!(app = open_as(facts_dir, "brick.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	quiet_start(err);
	ok = !zy_image_open_art(app, "GB") && strstr(zy_error(), "GB-still.png");
	said = quiet_end(err);
	OK(ok && said > 20, "a system whose folder has no such picture is a fault, and said: %s", zy_error());
	zy_close(app);
	setenv("ZY_ART", real, 1);

	/* Which design a folder of a card wears: on the stand-in */
	snprintf(manifest, sizeof manifest, "%szyper.manifest", base ? base : "./");
	snprintf(card, sizeof card, "%s.zyper/card", base ? base : "./");
	snprintf(card2, sizeof card2, "%s.zyper/card2", base ? base : "./");
	wipe(card);
	wipe(card2);
	write_file(manifest, "zyper-pack 1\nid check\nasks card To show your files\n");
	unsetenv("ZY_FACTS");
	setenv("ZY_CARD2", "in", 1);
	if (!(app = zy_open(&cfg))) { OK(false, "zy_open: %s", zy_error()); return; }
#define ART_IS(card_id, top, rel, want) \
	(snprintf(path, sizeof path, "%s/%s", top, rel), key = zy_card_art(app, card_id, path), \
	 (want) ? key != NULL && strcmp(key, (want) ? (want) : "") == 0 : key == NULL)
	OK(ART_IS(ZY_DIR_CARD, card, "Roms/Game Boy", "GB") && ART_IS(ZY_DIR_CARD, card, "Roms/gb", "GB") &&
	   ART_IS(ZY_DIR_CARD, card, "roms/GAME BOY/", "GB") && ART_IS(ZY_DIR_CARD, card, "Roms/psx", "PS1") &&
	   ART_IS(ZY_DIR_CARD, card, "Roms/PlayStation", "PS1") && ART_IS(ZY_DIR_CARD, card, "Roms/SNES", "SNES") &&
	   ART_IS(ZY_DIR_CARD, card, "Roms/Genesis", "GENESIS") && ART_IS(ZY_DIR_CARD, card, "Roms/megadrive", "GENESIS") &&
	   ART_IS(ZY_DIR_CARD, card, "Roms/Ports", "PORTS"),
	   "zy_card_art: a shelf's folder in the games root wears its system's design under its own name and under "
	   "EmulationStation's, in any case: Roms/Game Boy and Roms/gb are GB, Roms/megadrive is GENESIS");
	OK(ART_IS(ZY_DIR_CARD, card, "Roms", "ROMS") && ART_IS(ZY_DIR_CARD, card, "bios", "BIOS") && ART_IS(ZY_DIR_CARD, card, "Saves", "SAVES") &&
	   ART_IS(ZY_DIR_CARD, card, "Save States", "STATES") && ART_IS(ZY_DIR_CARD, card, "Music", "MUSIC") &&
	   ART_IS(ZY_DIR_CARD, card, "Audiobooks", "BOOKS") && ART_IS(ZY_DIR_CARD, card, "Videos", "VIDEOS") &&
	   ART_IS(ZY_DIR_CARD, card, "Menu Music", "BGM"),
	   "the card's own folders wear theirs: Roms, Bios, Saves, Save States, Music, Audiobooks, Videos, Menu Music");
	OK(ART_IS(ZY_DIR_CARD, card, "Save States/Game Boy", "GB") && ART_IS(ZY_DIR_CARD, card, "save states/gb", "GB") &&
	   ART_IS(ZY_DIR_CARD, card, "Save States/PlayStation", "PS1") && ART_IS(ZY_DIR_CARD, card, "Save States/Other", NULL) &&
	   ART_IS(ZY_DIR_CARD, card, "Save States/Game Boy/Slot 1", NULL) && ART_IS(ZY_DIR_CARD, card, "Saves/Game Boy", NULL) &&
	   ART_IS(ZY_DIR_CARD, card, "Bios/Game Boy", NULL) && ART_IS(ZY_DIR_CARD2, card2, "Save States/Game Boy", NULL),
	   "a system's folder wears the system's design in Save States too, as in the games root, and in no other of the "
	   "card's folders: Save States/Game Boy is GB");
	OK(ART_IS(ZY_DIR_CARD, card, "Comics", NULL) && ART_IS(ZY_DIR_CARD, card, "Game Boy", NULL) && ART_IS(ZY_DIR_CARD, card, "Roms/Homework", NULL) &&
	   ART_IS(ZY_DIR_CARD, card, "Roms/Game Boy/Hacks", NULL) && ART_IS(ZY_DIR_CARD, card, "Music/gb", NULL) &&
	   ART_IS(ZY_DIR_CARD, card, "Roms/..", NULL) && ART_IS(ZY_DIR_CARD, card, "", NULL) && zy_card_art(app, ZY_DIR_CARD, card) == NULL &&
	   zy_card_art(app, ZY_DIR_CARD, "/etc") == NULL && zy_card_art(app, ZY_DIR_CARD, NULL) == NULL &&
	   ART_IS(ZY_DIR_CARD, card2, "roms/gb", NULL) && zy_card_art(app, ZY_DIR_DATA, card) == NULL && zy_card_art(NULL, ZY_DIR_CARD, card) == NULL,
	   "NULL for any other folder, one deeper in, a path that is not under that card, and no card");
	ok = ART_IS(ZY_DIR_CARD2, card2, "gba", "GBA") && ART_IS(ZY_DIR_CARD2, card2, "Music", NULL) && ART_IS(ZY_DIR_CARD2, card2, "roms/gba", "GBA") &&
	     ART_IS(ZY_DIR_CARD2, card2, "ROMS", "ROMS");
	chmod(card2, 0755);
	path_in(path, sizeof path, card2, "roms");
	mkdir(path, 0755);
	zy__standin_modes(app);
	OK(ok && ART_IS(ZY_DIR_CARD2, card2, "gba", NULL) && ART_IS(ZY_DIR_CARD2, card2, "roms/gba", "GBA"),
	   "on the second card the games root is its top where it has no folder named roms, and that folder where it has one");
	zy_close(app);
	unsetenv("ZY_CARD2");
	unlink(manifest);
	wipe(card);
	wipe(card2);

	/* The same in the box's layout: the paths as the box gives them */
	path_in(path, sizeof path, scratch, "box-app");
	mkdir(path, 0755);
	setenv("ZY_APP_DIR", path, 1);
	path_in(path, sizeof path, scratch, "box-media");
	wipe(path);
	mkdir(path, 0755);
	setenv("ZY_MEDIA_DIR", path, 1);
	path_in(card, sizeof card, scratch, "box-media/Card");
	mkdir(card, 0755);
	setenv("ZY_ALLOWED", "card", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	image = zy_image_open_art(app, zy_card_art(app, ZY_DIR_CARD, (snprintf(path, sizeof path, "%s/Roms/Nintendo DS", card), path)));
	OK(ART_IS(ZY_DIR_CARD, card, "Roms/nds", "NDS") && ART_IS(ZY_DIR_CARD, card, "Bios", "BIOS") && ART_IS(ZY_DIR_CARD, card, "Photos", NULL) &&
	   zy_card_art(app, ZY_DIR_CARD, "/media/Card/Roms/nds") == NULL && image && zy_image_size(image, &w, &h) && w == 128,
	   "in a box (/media/Card as the box names it): the same answers for the box's own paths, and the design opened");
	zy_image_close(image);
	zy_close(app);
	setenv("ZY_ALLOWED", "folder", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	image = zy_image_open_art(app, "BOOKS");
	OK(ART_IS(ZY_DIR_CARD, card, "Roms/nds", NULL) && image != NULL,
	   "an app without the card permission has no card's folders to ask about, and the art all the same");
#undef ART_IS
	zy_image_close(image);
	zy_close(app);
	unsetenv("ZY_ALLOWED");
	unsetenv("ZY_APP_DIR");
	unsetenv("ZY_MEDIA_DIR");
	unsetenv("ZY_ART");
	(void)dark;
	SDL_free(base);
}

/* ---- The Details menu ---- */

/* How many pixels of a picture's box (in pixels) are the color `rgb`; -1
 * where the picture cannot be read */
static int bmp_colored(const char *bmp, int x, int y, int w, int h, Uint32 rgb)
{
	SDL_Surface *raw = SDL_LoadBMP(bmp), *s;
	int i, k, n = 0;

	if (!raw) return -1;
	s = SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_ARGB8888, 0);
	SDL_FreeSurface(raw);
	if (!s) return -1;
	for (k = y; k < y + h && k < s->h; k++)
		for (i = x; i < x + w && i < s->w; i++)
			if ((*(Uint32 *)(void *)((Uint8 *)s->pixels + k * s->pitch + i * 4) & 0xffffff) == rgb) n++;
	SDL_FreeSurface(s);
	return n;
}

/* zy_details over an empty frame, driven by `script`: what it returned, and
 * the app's next event after it into *next */
static int details_run(const char *facts_dir, const char *scratch, const zy_details_menu *menu, const char *script,
                    zy_event_type *next)
{
	zy_app *app = open_scripted(facts_dir, "pixel2.txt", scratch, script);
	zy_event ev;
	int got;

	if (next) *next = ZY_EV_NONE;
	if (!app) return -99;
	clear(app);
	got = zy_details(app, menu);
	if (next && zy_poll(app, &ev)) *next = ev.type;
	zy_close(app);
	return got;
}

static void details_menu(const char *facts_dir, const char *scratch)
{
	static const char *const ROWS[] = { "Rename", "Move to Folder" };
	static const char *const BLANK[] = { "One", "" };
	const zy_details_menu both = { .heading = "Sencha", .rows = ROWS, .n = 2, .flags = ZY_DETAILS_IS_FAVORITE | ZY_DETAILS_WITH_DELETE };
	const zy_details_menu bare = { .heading = "Sencha" };
	const zy_details_menu blank = { .heading = "Sencha", .rows = BLANK, .n = 2 };
	/* The panel on a 4:3 screen, in units: the system's menu panel with the
	 * heading's band, half a padding and four rows */
	const int pw = ZY_PANEL_W, ph = ZY_TYPE_LABEL + ZY_MENU_PAD + ZY_MENU_PAD / 2 + 4 * ZY_MENU_ROW + ZY_MENU_PAD;
	const int px = (1024 - pw) / 2, py = (768 - ph) / 2, rows_y = py + ZY_TYPE_LABEL + ZY_MENU_PAD + ZY_MENU_PAD / 2;
	const int leave = FRAMES_OF(ZY_MS_EXIT);
	char open[700], last[700], err[700], script[200];
	zy_event_type next;
	int k, kept = 0, fill, area;
	long frames;
	zy_app *app;

	printf("the Details menu\n");
	OK(details_run(facts_dir, scratch, &both, "12 A press\n", NULL) == 0,
	   "A takes the row under the cursor, which starts on the first: the app's own row 0");
	OK(details_run(facts_dir, scratch, &both, "12 DOWN press\n+4 A press\n", NULL) == 1, "Down, then A: the app's row 1");
	OK(details_run(facts_dir, scratch, &both, "12 DOWN press\n+4 DOWN press\n+4 A press\n", NULL) == ZY_DETAILS_FAVORITE,
	   "under the app's rows the system's own: Favorite (ZY_DETAILS_FAVORITE)");
	OK(details_run(facts_dir, scratch, &both, "12 UP press\n+4 A press\n", NULL) == ZY_DETAILS_DELETE,
	   "and Delete the last: Up from the first row goes round to it (ZY_DETAILS_DELETE)");
	OK(details_run(facts_dir, scratch, &both, "12 DOWN down\n+120 DOWN up\n+2 A press\n", NULL) == ZY_DETAILS_DELETE &&
	   details_run(facts_dir, scratch, &both, "12 DOWN down\n+120 DOWN up\n+2 DOWN press\n+4 A press\n", NULL) == 0,
	   "Down held stops at the last row, and the next press goes round to the first");
	OK(details_run(facts_dir, scratch, &both, "12 DOWN press\n+4 B press\n", NULL) == ZY_DETAILS_CLOSED &&
	   details_run(facts_dir, scratch, &both, "12 DOWN press\n+4 X press\n", NULL) == ZY_DETAILS_CLOSED,
	   "B closes it with nothing chosen, and so does X, the button that opened it (ZY_DETAILS_CLOSED)");
	OK(details_run(facts_dir, scratch, &both, "12 DOWN press\n+4 quit\n+2 A press\n", &next) == ZY_DETAILS_CUT && next == ZY_EV_QUIT,
	   "told to leave while it is open, it ends cut short, no row chosen (ZY_DETAILS_CUT), and ZY_EV_QUIT is the app's next event");
	OK(details_run(facts_dir, scratch, &both, "12 pause\n+4 resume\n", &next) == ZY_DETAILS_CUT && next == ZY_EV_PAUSE,
	   "a pause cuts it short too, and is the app's next event");
	for (k = 1; k <= leave; k++) {
		snprintf(script, sizeof script, "12 DOWN press\n+4 A press\n+%d %s\n", k, k % 3 == 0 ? "pause" : "quit");
		if (details_run(facts_dir, scratch, &both, script, &next) == 1 && next == (k % 3 == 0 ? ZY_EV_PAUSE : ZY_EV_QUIT)) kept++;
	}
	OK(kept == leave, "a quit or a pause at each of the %d frames the panel leaves after A: the row taken stands, and the "
	                  "event is the app's next (%d of %d)", leave, kept, leave);

	/* What is not a menu is not shown */
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, "600 quit\n"))) { OK(false, "zy_open: %s", zy_error()); return; }
	clear(app);
	frames = app->frames;
	OK(zy_details(app, &bare) == ZY_DETAILS_CLOSED && app->frames == frames,
	   "a menu with no row at all is not shown: ZY_DETAILS_CLOSED at once, with no frame of its own");
	path_in(err, sizeof err, scratch, "more.err");
	quiet_start(err);
	k = zy_details(app, &blank) == ZY_DETAILS_CUT && strstr(zy_error(), "no words") != NULL;
	snprintf(script, sizeof script, "%s", zy_error());
	k = k && zy_details(app, NULL) == ZY_DETAILS_CUT && zy_details(NULL, &both) == ZY_DETAILS_CUT;
	quiet_end(err);
	OK(k && app->frames == frames, "a row with no words, no menu or no app: not shown, ZY_DETAILS_CUT and why (%s)", script);
	zy_close(app);

	/* Its picture: the panel where the system's menu panel is, the fill on
	 * the row under the cursor, Delete in the warning's color until the
	 * cursor is on it */
	path_in(open, sizeof open, scratch, "more-open.bmp");
	path_in(last, sizeof last, scratch, "more-delete.bmp");
	unlink(open);
	unlink(last);
	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, "30 shot more-open\n+2 UP press\n+30 shot more-delete\n+2 B press\n"))) {
		OK(false, "zy_open: %s", zy_error());
		return;
	}
	clear(app);
	zy_text(app, ZY_TEXT_TITLE, 24, 24, zy_theme_of(app)->text, "Under the menu");
	OK(zy_details(app, &both) == ZY_DETAILS_CLOSED && drawn(app, 24, 24, 400, 60) > 0 && drawn(app, 0, 300, 1024, 300) == 0,
	   "closed, the renderer holds the app's frame again, with no panel on it");
	area = (zy_px(app, px + pw - ZY_MENU_PAD / 2) - zy_px(app, px + ZY_MENU_PAD / 2)) * (zy_px(app, rows_y + ZY_MENU_ROW) - zy_px(app, rows_y));
	fill = bmp_colored(open, zy_px(app, px + ZY_MENU_PAD / 2), zy_px(app, rows_y), zy_px(app, pw - ZY_MENU_PAD), zy_px(app, ZY_MENU_ROW),
	                   ZY_LIGHT_ACCENT);
	OK(picture_ok(open, 640, 480, 0, 0, NULL) && bmp_colored(open, zy_px(app, px + 8), zy_px(app, py + ph / 2), 1, 1, ZY_LIGHT_SURFACE) == 1 &&
	   bmp_colored(open, zy_px(app, px - 8), zy_px(app, py + ph / 2), 1, 1, ZY_LIGHT_SURFACE) == 0 &&
	   bmp_colored(open, 639, 479, 1, 1, ZY_LIGHT_GROUND) == 0,
	   "its picture: the system's menu panel, %d units wide and %d high in the screen's middle, over the scrim (%s)", pw, ph, open);
	OK(fill > area * 6 / 10 && fill <= area &&
	   bmp_colored(open, zy_px(app, px + ZY_MENU_PAD / 2), zy_px(app, rows_y + ZY_MENU_ROW), zy_px(app, pw - ZY_MENU_PAD),
	               zy_px(app, 3 * ZY_MENU_ROW), ZY_LIGHT_ACCENT) == 0,
	   "the accent's fill on the first row, half a padding in from the panel's sides, and on no other row (%d of %d pixels)", fill, area);
	OK(bmp_colored(open, zy_px(app, px + ZY_MENU_PAD), zy_px(app, rows_y + 3 * ZY_MENU_ROW), zy_px(app, pw / 2), zy_px(app, ZY_MENU_ROW),
	               ZY_LIGHT_WARNING) > 0 &&
	   bmp_colored(open, zy_px(app, px + ZY_MENU_PAD), zy_px(app, rows_y), zy_px(app, pw - 2 * ZY_MENU_PAD), zy_px(app, 3 * ZY_MENU_ROW),
	               ZY_LIGHT_WARNING) == 0,
	   "Delete, the last row, in the warning's color, and no other row");
	OK(bmp_colored(last, zy_px(app, px + ZY_MENU_PAD), zy_px(app, rows_y + 3 * ZY_MENU_ROW), zy_px(app, pw / 2), zy_px(app, ZY_MENU_ROW),
	               ZY_LIGHT_WARNING) == 0 &&
	   bmp_colored(last, zy_px(app, px + ZY_MENU_PAD / 2), zy_px(app, rows_y + 3 * ZY_MENU_ROW), zy_px(app, pw - ZY_MENU_PAD),
	               zy_px(app, ZY_MENU_ROW), ZY_LIGHT_ACCENT) > area * 6 / 10 &&
	   bmp_colored(last, zy_px(app, px + ZY_MENU_PAD), zy_px(app, rows_y + 3 * ZY_MENU_ROW), zy_px(app, pw / 2), zy_px(app, ZY_MENU_ROW),
	               ZY_LIGHT_ON_ACCENT) > 0,
	   "with the cursor on it, the fill is under it and its word is the color read on the accent (%s)", last);
	/* The two words the system has are the launcher's own, in the player's
	 * language: a game's Favorite row with its On and Off, and the answer
	 * that deletes a game */
	zy_close(app);
	setenv("ZY_LANG", "pt-BR", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(strcmp(zy__word(app, ZY_WORD_FAVORITE), "Favorito") == 0 && strcmp(zy__word(app, ZY_WORD_ON), "Ativado") == 0 &&
	   strcmp(zy__word(app, ZY_WORD_OFF), "Desativado") == 0 && strcmp(zy__word(app, ZY_WORD_DETAILS_DELETE), "Apagar") == 0,
	   "its Favorite, On, Off and Delete are the launcher's own words in the player's language: in Portuguese \"%s\", \"%s\", "
	   "\"%s\" and \"%s\"", zy__word(app, ZY_WORD_FAVORITE), zy__word(app, ZY_WORD_ON), zy__word(app, ZY_WORD_OFF),
	   zy__word(app, ZY_WORD_DETAILS_DELETE));
	/* And the word by X is the system's one word for it, given to the app
	 * for its legend */
	OK(strcmp(zy_details_word(app), "Detalhes") == 0 && strcmp(zy_details_word(NULL), "Details") == 0,
	   "the word by X is the launcher's own too, for an app's legend (zy_details_word): in Portuguese \"%s\"",
	   zy_details_word(app));
	zy_close(app);
	unsetenv("ZY_LANG");
}

/* The Details menu's panel as the system's menu panel is laid out, in units,
 * for `rows` rows and a note of `lines` lines (0 for none) on a screen
 * `units_w` wide: its box, its first row's top and the rows in sight. All
 * of it where it fits under the header's place and over the inset; else a
 * window of whole rows, the triangle's room over the note's rule, and the
 * panel's whole padding under it. */
struct more_box {
	int x, y, w, h, rows_y, vis, rule_y;
	bool window;
};

static struct more_box details_box_of(int units_w, int rows, int lines)
{
	const int pad = ZY_MENU_PAD, avail = 768 - 96 - ZY_INSET, top = ZY_TYPE_LABEL + pad + pad / 2;
	const int mark = ZY_MORE_H + ZY_RELATED;
	int foot = lines ? pad / 2 + ZY_RULE + pad / 6 + lines * ZY_LINE_META + pad / 6 : 0;
	struct more_box b;

	b.w = ZY_PANEL_W < units_w - 2 * ZY_INSET ? ZY_PANEL_W : units_w - 2 * ZY_INSET;
	b.vis = rows;
	b.h = top + rows * ZY_MENU_ROW + (foot ? foot + pad - pad * 5 / 12 : pad);
	b.window = b.h > avail;
	if (b.window) {
		if (foot) foot += mark;
		b.vis = (avail - top - foot - pad) / ZY_MENU_ROW;
		b.h = top + b.vis * ZY_MENU_ROW + foot + pad;
	}
	b.x = (units_w - b.w) / 2;
	b.y = (768 - b.h) / 2 < 96 ? 96 : (768 - b.h) / 2;
	b.rows_y = b.y + top;
	b.rule_y = b.rows_y + b.vis * ZY_MENU_ROW + (b.window ? mark : 0);
	return b;
}

/* How many pixels of a box of a picture, given in units, are `rgb` */
static int in_box(zy_app *app, const char *bmp, int x, int y, int w, int h, Uint32 rgb)
{
	return bmp_colored(bmp, zy_px(app, x), zy_px(app, y), zy_px(app, x + w) - zy_px(app, x), zy_px(app, y + h) - zy_px(app, y), rgb);
}

/* Whether the pixel of a picture at a place given in units is the
 * surface's color */
static bool surface_at(zy_app *app, const char *bmp, int x, int y)
{
	return bmp_colored(bmp, zy_px(app, x), zy_px(app, y), 1, 1, ZY_LIGHT_SURFACE) == 1;
}

/* Whether a picture has the panel where `b` says: its surface just inside
 * each side and the scrim just outside, in the light theme. Read where no
 * word and no fill is: off the middle of the top and the foot, and at the
 * heading's height at the sides. */
static bool panel_at(zy_app *app, const char *bmp, const struct more_box *b)
{
	const int cx = b->x + b->w / 2 - 60, hy = b->y + ZY_TYPE_LABEL, in = 8;

	return surface_at(app, bmp, cx, b->y + in) && !surface_at(app, bmp, cx, b->y - in) &&
	       surface_at(app, bmp, cx, b->y + b->h - in) && !surface_at(app, bmp, cx, b->y + b->h + in) &&
	       surface_at(app, bmp, b->x + in, hy) && !surface_at(app, bmp, b->x - in, hy) &&
	       surface_at(app, bmp, b->x + b->w - in, hy) && !surface_at(app, bmp, b->x + b->w + in, hy);
}

/* The row of the window the fill is on, from 0; -1 for none or for two */
static int fill_row(zy_app *app, const char *bmp, const struct more_box *b)
{
	int i, on = -1;

	for (i = 0; i < b->vis; i++) {
		const int n = in_box(app, bmp, b->x + ZY_MENU_PAD / 2 + 8, b->rows_y + i * ZY_MENU_ROW + 4, 16, ZY_MENU_ROW - 8, ZY_LIGHT_ACCENT);

		if (n > 0 && on >= 0) return -1;
		if (n > 0) on = i;
	}
	return on;
}

/* The triangles over and under the window: 1 for the one over it, 2 for
 * the one under it, 3 for both */
static int marks_of(zy_app *app, const char *bmp, const struct more_box *b)
{
	const int cx = b->x + b->w / 2;

	return (in_box(app, bmp, cx - ZY_MORE_W / 2, b->rows_y - ZY_RELATED - ZY_MORE_H, ZY_MORE_W, ZY_MORE_H, ZY_LIGHT_TEXT_DIM) > 0 ? 1 : 0) |
	       (in_box(app, bmp, cx - ZY_MORE_W / 2, b->rows_y + b->vis * ZY_MENU_ROW + ZY_RELATED, ZY_MORE_W, ZY_MORE_H, ZY_LIGHT_TEXT_DIM) > 0 ? 2 : 0);
}

/* A menu opened over an empty frame as the handheld of `facts`, by
 * `script`, which takes its pictures: the app still open, for their
 * measures, and what zy_details returned into *got */
static zy_app *details_shown(const char *facts_dir, const char *facts, const char *scratch, const zy_details_menu *menu,
                          const char *script, int *got)
{
	zy_app *app = open_scripted(facts_dir, facts, scratch, script);

	if (!app) return NULL;
	clear(app);
	*got = zy_details(app, menu);
	return app;
}

static void details_rows_and_note(const char *facts_dir, const char *scratch)
{
	static const struct { const char *facts, *what; } SCREEN[] = {
		{ "pixel2.txt", "4:3" }, { "smartpro.txt", "16:9" }, { "r36splus.txt", "1:1" },
	};
	static const char *const SIX[] = { "Extract Here", "Copy", "Move", "Rename", "Details", "Open With" };
	static const char *const SEVEN[] = { "One", "Two", "Three", "Four", "Five", "Six", "Seven" };
	static const char *const THREE[] = { "Rename", "Bookmark", "Details" };
	static const char *const VALUES[] = { NULL, "On", "" };
	static const char *const LONG[] = { "A Row Whose Words Are Much Longer Than the Room Its Value Leaves", "Details" };
	static const char *const LONG_VALUES[] = { "By Name", NULL };
	const char *const short_note = "ZyperOS keeps this folder.";
	const char *const german = "Java-Spiele lassen sich nur mit der Datei\xc3\xbc" "bertragung oder einem Kartenleser \xc3\xa4ndern.";
	const zy_details_menu one = { .heading = "notes.txt", .rows = SIX, .n = 1 };
	const zy_details_menu six = { .heading = "notes.txt", .rows = SIX, .n = 6 };
	const zy_details_menu eight = { .heading = "Holiday.zip", .rows = SIX, .n = 6, .flags = ZY_DETAILS_WITH_FAVORITE | ZY_DETAILS_WITH_DELETE };
	const zy_details_menu seven = { .heading = "Holiday.zip", .rows = SEVEN, .n = 7 };
	const zy_details_menu noted = { .heading = "Bios", .rows = SIX + 1, .n = 2, .note = short_note };
	const zy_details_menu noted3 = { .heading = "Java", .rows = SIX + 1, .n = 2, .note = german };
	const zy_details_menu noted8 = { .heading = "Holiday.zip", .rows = SIX, .n = 6, .flags = ZY_DETAILS_WITH_FAVORITE | ZY_DETAILS_WITH_DELETE,
	                              .note = short_note };
	const zy_details_menu only_note = { .heading = "Bios", .note = short_note };
	const zy_details_menu valued = { .heading = "Moby-Dick", .rows = THREE, .n = 3, .values = VALUES };
	const zy_details_menu long_row = { .heading = "Books", .rows = LONG, .n = 2, .values = LONG_VALUES };
	const struct { const zy_details_menu *menu; int rows; const char *name; } COUNT[] = { { &one, 1, "1" }, { &six, 6, "6" }, { &eight, 8, "8" } };
	char bmp[700], later[700], script[300], err[700], said[200], name[48];
	struct more_box b;
	size_t s, c;
	int got, ok, lines, vw, n, far;
	long frames;
	zy_app *app;

	printf("the Details menu's rows, its window and its note\n");
	/* 1, 6 and 8 rows on the three shapes of screen: the panel where the
	 * menu panel's rule puts it, the fill on the first row, and the
	 * triangles only where the rows are a window */
	for (c = 0; c < sizeof COUNT / sizeof COUNT[0]; c++) {
		ok = 0;
		said[0] = '\0';
		for (s = 0; s < sizeof SCREEN / sizeof SCREEN[0]; s++) {
			snprintf(script, sizeof script, "30 shot rows-%s-%d\n+2 B press\n", COUNT[c].name, (int)s);
			snprintf(name, sizeof name, "rows-%s-%d.bmp", COUNT[c].name, (int)s);
			path_in(bmp, sizeof bmp, scratch, name);
			unlink(bmp);
			if (!(app = details_shown(facts_dir, SCREEN[s].facts, scratch, COUNT[c].menu, script, &got))) continue;
			b = details_box_of(zy_screen_of(app)->units_w, COUNT[c].rows, 0);
			if (got == ZY_DETAILS_CLOSED && panel_at(app, bmp, &b) && fill_row(app, bmp, &b) == 0 &&
			    marks_of(app, bmp, &b) == (b.window ? 3 : 0) && b.y + b.h <= 768 - ZY_INSET && b.y >= 96)
				ok++;
			snprintf(said + strlen(said), sizeof said - strlen(said), " %s %d x %d with %d rows in sight", SCREEN[s].what, b.w, b.h, b.vis);
			zy_close(app);
		}
		OK(ok == 3 && (COUNT[c].rows > 6) == b.window,
		   "%d rows on a 4:3, a 16:9 and a 1:1 screen: the menu panel under the header's place and over the inset, the fill on the "
		   "first row, %s:%s", COUNT[c].rows, b.window ? "a window on the list with a triangle over it and one under it" :
		   "every row in sight and no triangle", said);
	}

	/* The window on 8 rows: it moves only when the cursor would leave it,
	 * and the list goes round in it */
	b = details_box_of(1024, 8, 0);
	OK(details_run(facts_dir, scratch, &eight, "12 UP press\n+4 A press\n", NULL) == ZY_DETAILS_DELETE &&
	   details_run(facts_dir, scratch, &eight, "12 DOWN press\n+4 DOWN press\n+4 DOWN press\n+4 DOWN press\n+4 DOWN press\n+4 DOWN press\n+4 A press\n", NULL) == ZY_DETAILS_FAVORITE &&
	   details_run(facts_dir, scratch, &eight, "12 DOWN down\n+200 DOWN up\n+2 A press\n", NULL) == ZY_DETAILS_DELETE &&
	   details_run(facts_dir, scratch, &eight, "12 DOWN down\n+200 DOWN up\n+2 DOWN press\n+4 A press\n", NULL) == 0,
	   "8 rows: Up from the first goes round to Delete, six presses of Down reach Favorite past the window's end, Down held "
	   "stops at Delete, and the next press goes round to the first row");
	if (!(app = details_shown(facts_dir, "pixel2.txt", scratch, &eight,
	                       "12 DOWN press\n+4 DOWN press\n+4 DOWN press\n+4 DOWN press\n+4 DOWN press\n+30 shot win-5\n+2 DOWN press\n+30 shot win-6\n"
	                       "+2 DOWN press\n+30 shot win-7\n+2 DOWN press\n+2 shot win-give\n+30 shot win-0\n+2 B press\n", &got))) {
		OK(false, "zy_open: %s", zy_error());
		return;
	}
	ok = 0;
	for (n = 0; n < 4; n++) {
		static const struct { const char *name; int row; } AT[] = { { "win-5.bmp", 5 }, { "win-6.bmp", 5 }, { "win-7.bmp", 5 }, { "win-0.bmp", 5 } };

		path_in(bmp, sizeof bmp, scratch, AT[n].name);
		if (fill_row(app, bmp, &b) == AT[n].row && marks_of(app, bmp, &b) == 3 && panel_at(app, bmp, &b)) ok++;
	}
	/* Delete under the cursor is in sight at the window's last row, in
	 * the color read on the accent; a row on, the seam and the first row
	 * have come round under it */
	path_in(bmp, sizeof bmp, scratch, "win-7.bmp");
	path_in(later, sizeof later, scratch, "win-0.bmp");
	far = in_box(app, later, b.x + ZY_MENU_PAD, b.rows_y + 4 * ZY_MENU_ROW + (ZY_MENU_ROW - ZY_RULE) / 2, b.w - 2 * ZY_MENU_PAD, ZY_RULE,
	             ZY_LIGHT_EDGE);
	path_in(err, sizeof err, scratch, "win-give.bmp");
	OK(ok == 4 && in_box(app, bmp, b.x + ZY_MENU_PAD, b.rows_y, b.w / 2, 6 * ZY_MENU_ROW, ZY_LIGHT_WARNING) == 0 &&
	   in_box(app, later, b.x + ZY_MENU_PAD, b.rows_y + 3 * ZY_MENU_ROW, b.w / 2, ZY_MENU_ROW, ZY_LIGHT_WARNING) > 0 &&
	   far > (zy_px(app, b.w - 2 * ZY_MENU_PAD) - 2) && !same_files(err, later) &&
	   in_box(app, err, b.x, b.rows_y - ZY_MENU_PAD / 2 + ZY_RULE, b.w, ZY_MENU_PAD / 2 - ZY_RULE - ZY_RELATED - ZY_MORE_H, ZY_LIGHT_TEXT_SOFT) == 0 &&
	   in_box(app, err, b.x, b.rows_y + b.vis * ZY_MENU_ROW + ZY_RELATED + ZY_MORE_H, b.w, ZY_MENU_PAD - ZY_RELATED - ZY_MORE_H - ZY_FRAME,
	          ZY_LIGHT_TEXT_SOFT) == 0,
	   "its window holds still while the cursor walks to its last row, then moves a row a press with the fill still at its "
	   "foot: past Delete the seam, the heading's rule across a row's middle, and the first row again; the rows give on the "
	   "way and nothing of one is drawn outside the window");
	zy_close(app);

	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, "600 quit\n"))) { OK(false, "zy_open: %s", zy_error()); return; }
	clear(app);
	frames = app->frames;
	path_in(err, sizeof err, scratch, "more.err");
	quiet_start(err);
	got = zy_details(app, &seven);
	quiet_end(err);
	OK(got == ZY_DETAILS_CUT && strstr(zy_error(), "7 rows") && app->frames == frames && ZY_DETAILS_ROWS == 6,
	   "7 rows of the app's own are one more than ZY_DETAILS_ROWS: not shown, ZY_DETAILS_CUT, and why (%s)", zy_error());
	OK(zy_details(app, &only_note) == ZY_DETAILS_CLOSED && app->frames == frames,
	   "a note with no row at all is no menu: not shown, ZY_DETAILS_CLOSED, as a menu with nothing in it");
	{
		char much[1200] = "";
		zy_details_menu full = noted8;

		while (strlen(much) < sizeof much - 60) strcat(much, "A note that goes on and on, past any sentence or two. ");
		full.note = much;
		quiet_start(err);
		got = zy_details(app, &full);
		quiet_end(err);
		OK(got == ZY_DETAILS_CUT && strstr(zy_error(), "no row in sight") && app->frames == frames,
		   "a note so long that no row would be in sight is refused whole, never cut: ZY_DETAILS_CUT, and why (%s)", zy_error());
	}
	zy_close(app);

	/* A note: under the rows' rule, in text-dim, as many lines as it has */
	if (!(app = details_shown(facts_dir, "pixel2.txt", scratch, &noted, "30 shot note-1\n+2 DOWN press\n+4 DOWN press\n+4 A press\n", &got))) {
		OK(false, "zy_open: %s", zy_error());
		return;
	}
	b = details_box_of(1024, 2, 1);
	path_in(bmp, sizeof bmp, scratch, "note-1.bmp");
	OK(got == 0 && panel_at(app, bmp, &b) && fill_row(app, bmp, &b) == 0 && marks_of(app, bmp, &b) == 0 &&
	   in_box(app, bmp, b.x + ZY_MENU_PAD, b.rule_y + ZY_MENU_PAD / 2, b.w - 2 * ZY_MENU_PAD, ZY_RULE, ZY_LIGHT_EDGE) > zy_px(app, b.w - 2 * ZY_MENU_PAD) - 2 &&
	   in_box(app, bmp, b.x + ZY_MENU_PAD, b.rule_y + ZY_MENU_PAD / 2 + ZY_RULE + ZY_MENU_PAD / 6, b.w - 2 * ZY_MENU_PAD, ZY_LINE_META, ZY_LIGHT_TEXT_DIM) > 0 &&
	   in_box(app, bmp, b.x + ZY_MENU_PAD, b.rule_y + ZY_MENU_PAD / 2 + ZY_RULE + ZY_MENU_PAD / 6 + ZY_LINE_META, b.w - 2 * ZY_MENU_PAD,
	          b.y + b.h - (b.rule_y + ZY_MENU_PAD / 2 + ZY_RULE + ZY_MENU_PAD / 6 + ZY_LINE_META) - ZY_FRAME, ZY_LIGHT_TEXT_DIM) == 0,
	   "a short note with two rows: a rule half a padding under the rows, the note's one line in text-dim under it, the "
	   "panel %d units higher for them, and the cursor never on it: Down twice from the first row is the first row again", b.h -
	   details_box_of(1024, 2, 0).h);
	zy_close(app);

	if (!(app = details_shown(facts_dir, "r36splus.txt", scratch, &noted3, "30 shot note-3\n+2 B press\n", &got))) { OK(false, "zy_open: %s", zy_error()); return; }
	lines = zy_text_line_count(app, ZY_TEXT_META, (768 - 2 * ZY_INSET) - 2 * ZY_MENU_PAD, german);
	b = details_box_of(768, 2, lines);
	path_in(bmp, sizeof bmp, scratch, "note-3.bmp");
	for (n = ok = 0; n < lines; n++)
		if (in_box(app, bmp, b.x + ZY_MENU_PAD, b.rule_y + ZY_MENU_PAD / 2 + ZY_RULE + ZY_MENU_PAD / 6 + n * ZY_LINE_META, b.w - 2 * ZY_MENU_PAD,
		           ZY_LINE_META, ZY_LIGHT_TEXT_DIM) > 0)
			ok++;
	OK(lines >= 3 && ok == lines && panel_at(app, bmp, &b) && b.y + b.h <= 768 - ZY_INSET &&
	   in_box(app, bmp, b.x + ZY_FRAME, b.rule_y + ZY_MENU_PAD / 2 + ZY_RULE, ZY_MENU_PAD - ZY_FRAME - 2, b.y + b.h - b.rule_y - ZY_MENU_PAD, ZY_LIGHT_TEXT_DIM) == 0,
	   "a note in German on the square screen: %d lines, each drawn, none cut and none outside the panel's padding, and the "
	   "panel grown to %d units for them", lines, b.h);
	zy_close(app);

	if (!(app = details_shown(facts_dir, "pixel2.txt", scratch, &noted8, "30 shot note-8\n+2 UP press\n+30 shot note-8-last\n+2 A press\n", &got))) {
		OK(false, "zy_open: %s", zy_error());
		return;
	}
	b = details_box_of(1024, 8, 1);
	path_in(bmp, sizeof bmp, scratch, "note-8.bmp");
	path_in(later, sizeof later, scratch, "note-8-last.bmp");
	OK(got == ZY_DETAILS_DELETE && b.window && b.vis < 6 && b.vis >= 1 && panel_at(app, bmp, &b) && marks_of(app, bmp, &b) == 3 &&
	   fill_row(app, bmp, &b) == 0 && fill_row(app, later, &b) == 0 && b.y + b.h <= 768 - ZY_INSET &&
	   in_box(app, bmp, b.x + ZY_MENU_PAD, b.rule_y + ZY_MENU_PAD / 2 + ZY_RULE + ZY_MENU_PAD / 6, b.w - 2 * ZY_MENU_PAD, ZY_LINE_META, ZY_LIGHT_TEXT_DIM) > 0 &&
	   in_box(app, later, b.x + ZY_MENU_PAD, b.rule_y + ZY_MENU_PAD / 2 + ZY_RULE + ZY_MENU_PAD / 6, b.w - 2 * ZY_MENU_PAD, ZY_LINE_META, ZY_LIGHT_TEXT_DIM) > 0,
	   "a note with 8 rows: the window is %d rows for it, the triangle under the window has its own room over the note's "
	   "rule, and the note stays where it is while the list goes round over it (Up: Delete)", b.vis);
	zy_close(app);

	/* A value on one row of the app's own, as Favorite has its On or Off */
	ok = 0;
	for (s = 0; s < sizeof SCREEN / sizeof SCREEN[0]; s++) {
		snprintf(script, sizeof script, "30 shot value-%d\n+2 DOWN press\n+30 shot value-on-%d\n+2 A press\n", (int)s, (int)s);
		if (!(app = details_shown(facts_dir, SCREEN[s].facts, scratch, &valued, script, &got))) continue;
		b = details_box_of(zy_screen_of(app)->units_w, 3, 0);
		zy_text_size(app, ZY_TEXT_MENU, "On", &vw, NULL);
		snprintf(name, sizeof name, "value-%d.bmp", (int)s);
		path_in(bmp, sizeof bmp, scratch, name);
		snprintf(name, sizeof name, "value-on-%d.bmp", (int)s);
		path_in(later, sizeof later, scratch, name);
		if (got == 1 && panel_at(app, bmp, &b) &&
		    in_box(app, bmp, b.x + b.w - ZY_MENU_PAD - vw, b.rows_y + ZY_MENU_ROW, vw, ZY_MENU_ROW, ZY_LIGHT_TEXT_DIM) > 0 &&
		    in_box(app, bmp, b.x + b.w / 2, b.rows_y, b.w / 2 - ZY_FRAME, ZY_MENU_ROW, ZY_LIGHT_TEXT_DIM) == 0 &&
		    in_box(app, bmp, b.x + b.w / 2, b.rows_y + 2 * ZY_MENU_ROW, b.w / 2 - ZY_FRAME, ZY_MENU_ROW, ZY_LIGHT_TEXT_DIM) == 0 &&
		    in_box(app, bmp, b.x + b.w - ZY_MENU_PAD - vw - ZY_MENU_ROW, b.rows_y + ZY_MENU_ROW, ZY_MENU_ROW, ZY_MENU_ROW, ZY_LIGHT_TEXT_DIM) == 0 &&
		    in_box(app, later, b.x + b.w - ZY_MENU_PAD - vw, b.rows_y + ZY_MENU_ROW, vw, ZY_MENU_ROW, ZY_LIGHT_ON_ACCENT) > 0 &&
		    in_box(app, later, b.x + b.w - ZY_MENU_PAD - vw, b.rows_y + ZY_MENU_ROW, vw, ZY_MENU_ROW, ZY_LIGHT_TEXT_DIM) == 0)
			ok++;
		zy_close(app);
	}
	OK(ok == 3, "a value on one row of the app's own and none on the others, on a 4:3, a 16:9 and a 1:1 screen: at the row's right "
	            "end in text-dim, a padding in, as Favorite's is, in the color read on the accent under the cursor, and taken as "
	            "any row (%d of 3)", ok);
	/* A row's words have the room its value leaves, and slide in it */
	if (!(app = details_shown(facts_dir, "pixel2.txt", scratch, &long_row, "30 shot long-a\n+200 shot long-b\n+2 DOWN press\n+30 shot long-off\n+2 B press\n", &got))) {
		OK(false, "zy_open: %s", zy_error());
		return;
	}
	b = details_box_of(1024, 2, 0);
	zy_text_size(app, ZY_TEXT_MENU, "By Name", &vw, NULL);
	path_in(bmp, sizeof bmp, scratch, "long-a.bmp");
	path_in(later, sizeof later, scratch, "long-b.bmp");
	path_in(err, sizeof err, scratch, "long-off.bmp");
	n = b.w - 2 * ZY_MENU_PAD - vw - ZY_MENU_ROW;   /* the words' room */
	OK(!same_files(bmp, later) &&
	   in_box(app, bmp, b.x + ZY_MENU_PAD + n + 2, b.rows_y + 4, ZY_MENU_ROW - 4, ZY_MENU_ROW - 8, ZY_LIGHT_ON_ACCENT) == 0 &&
	   in_box(app, later, b.x + ZY_MENU_PAD + n + 2, b.rows_y + 4, ZY_MENU_ROW - 4, ZY_MENU_ROW - 8, ZY_LIGHT_ON_ACCENT) == 0 &&
	   in_box(app, bmp, b.x + b.w - ZY_MENU_PAD - vw, b.rows_y, vw, ZY_MENU_ROW, ZY_LIGHT_ON_ACCENT) ==
	   in_box(app, later, b.x + b.w - ZY_MENU_PAD - vw, b.rows_y, vw, ZY_MENU_ROW, ZY_LIGHT_ON_ACCENT) &&
	   in_box(app, err, b.x + ZY_MENU_PAD + n + 2, b.rows_y + 4, ZY_MENU_ROW - 4, ZY_MENU_ROW - 8, ZY_LIGHT_TEXT_SOFT) == 0 &&
	   in_box(app, err, b.x + ZY_MENU_PAD, b.rows_y, n, ZY_MENU_ROW, ZY_LIGHT_TEXT_SOFT) > 0,
	   "words too long for the room a value leaves them: under the cursor they slide in that room (two pictures 200 frames "
	   "apart differ) and never over the row's height of air before the value, which stands still; off the cursor they are cut "
	   "there");
	zy_close(app);
}

/* ---- The keyboard on a line of a file ---- */

/* The keyboard open on `typing` on the 4:3 screen, with nobody pressing
 * until its frame is in `shot`, then told to leave: the app it was open in,
 * for the caller to measure the picture with and to close; NULL where it
 * did not open */
static zy_app *keyboard_shot(const char *facts_dir, const zy_typing *typing, const char *shot)
{
	struct sigaction sa, was;
	char env[800];
	zy_event ev;
	zy_app *app;

	unlink(shot);
	snprintf(env, sizeof env, "%s:%d", shot, ASK_FRAME);
	setenv("ZY_SHOT", env, 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) {
		unsetenv("ZY_SHOT");
		return NULL;
	}
	clear(app);
	zy_statusbar(app);
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = 0;
	sa.sa_handler = on_alarm;
	asking = app;
	sigaction(SIGALRM, &sa, &was);
	ualarm(20000, 0);
	zy_type(app, typing);
	ualarm(0, 0);
	sigaction(SIGALRM, &was, NULL);
	asking = NULL;
	while (zy_poll(app, &ev)) {}
	unsetenv("ZY_SHOT");
	return app;
}

/* A line of a text file (ZY_TYPE_LINE): every character of it kept, one no
 * key types too, each one step and one delete; a long line whole or refused,
 * never cut; L2 and R2 on it; and the lines of context. A plain text is typed
 * as it was before any of this, in the keyboard it had. */
static void keyboard_lines(const char *facts_dir, const char *scratch)
{
	/* "café", a tab, a Chinese letter, an emoji, and a setting's end */
	static const char MIXED[] = "caf\xC3\xA9\t\xE4\xB8\xAD\xF0\x9F\x8E\xAE=1";
	/* The panel with the lines of context, in units of the 4:3 screen: 96
	 * taller than the plain one, so in the screen's middle, from 20 down */
	enum { PANEL_X = 60, PANEL_Y = 20, GRID_X = 116, GRID_W = 792, ABOVE_Y = 156, FIELD_Y = 204, BELOW_Y = 276 };
	static char line[ZY_TYPE_LINE_ROOM], longer[ZY_TYPE_LINE_ROOM + 64], was[ZY_TYPE_LINE_ROOM];
	char text[700] = "kept", small[16] = "kept", shot[700];
	zy_typing ty = { .heading = "Line 3", .text = line, .room = sizeof line, .flags = ZY_TYPE_LINE };
	zy_typing plain = { .heading = "Name", .text = text, .room = sizeof text };
	zy_app *app;
	zy_event ev;
	Uint32 at = 0;
	size_t i;

	printf("the keyboard on a line of a file\n");
	setenv("ZY_THEME", "light", 1);
	if (!(app = open_as(facts_dir, "pixel2.txt"))) { OK(false, "zy_open: %s", zy_error()); return; }
	clear(app);

	ty.start = MIXED;
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &ty) && strcmp(line, MIXED) == 0,
	   "a line with an accent, a tab, a Chinese letter and an emoji comes back byte for byte: %d bytes of %d", (int)strlen(line), (int)strlen(MIXED));
	while (zy_poll(app, &ev)) {}
	plain.start = MIXED;
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &plain) && strcmp(text, "caf\xC3\xA9\xE4\xB8\xAD\xF0\x9F\x8E\xAE=1") == 0,
	   "a plain text opens without the tab, as it did, and with its letters of any writing");
	while (zy_poll(app, &ev)) {}

	/* The place is before the z; delete takes the emoji, the Chinese
	 * letter and the tab, a press each; then A types q there */
	ty.start = "a\t\xE4\xB8\xAD\xF0\x9F\x8E\xAEz";
	press(SDL_SCANCODE_Q);
	presses(SDL_SCANCODE_Z, 3);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &ty) && strcmp(line, "aqz") == 0, "delete takes an emoji, a Chinese letter and a tab, each in one press: \"%s\"", line);
	while (zy_poll(app, &ev)) {}
	ty.start = "x\ty";
	presses(SDL_SCANCODE_Q, 2);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &ty) && strcmp(line, "xq\ty") == 0, "L1 steps over a tab as over one character, and what is typed goes where the place is");
	while (zy_poll(app, &ev)) {}

	/* L2 and R2 on a line, and on no other text */
	ty.start = "abc";
	press(SDL_SCANCODE_E);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_R);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &ty) && strcmp(line, "qabcq") == 0, "on a line, L2 takes the place to its start and R2 to its end: \"%s\"", line);
	while (zy_poll(app, &ev)) {}
	plain.start = "abc";
	press(SDL_SCANCODE_E);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_R);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &plain) && strcmp(text, "abcqq") == 0,
	   "in a plain text L2 and R2 do nothing, as in the system's own keyboard: the place stays at the end: \"%s\"", text);
	while (zy_poll(app, &ev)) {}

	/* A long line: whole, and typed in at both ends */
	for (i = 0; i < 600; i++) longer[i] = (char)('a' + i % 26);
	longer[600] = '\0';
	ty.start = longer;
	press(SDL_SCANCODE_E);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_R);
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &ty) && strlen(line) == 602 && line[0] == 'q' && memcmp(line + 1, longer, 600) == 0 && line[601] == 'q',
	   "a line of 600 characters is whole, and typed in at its start and at its end: %d bytes", (int)strlen(line));
	while (zy_poll(app, &ev)) {}
	/* 512 characters of four bytes each are the most: they fit, and a
	 * letter more is not typed */
	for (i = 0; i < 512; i++) memcpy(longer + i * 4, "\xF0\x9F\x8E\xAE", 4);
	longer[2048] = '\0';
	press(SDL_SCANCODE_X);
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &ty) && strcmp(line, longer) == 0, "512 characters of four bytes each fit, and no letter more is typed: %d bytes", (int)strlen(line));
	while (zy_poll(app, &ev)) {}

	/* More than the room: refused whole, with nothing opened and nothing cut */
	memcpy(was, line, sizeof was);
	memset(longer, 'x', ZY_TYPE_LINE_ROOM + 10);
	longer[ZY_TYPE_LINE_ROOM + 10] = '\0';
	OK(!zy_type(app, &ty) && strcmp(line, was) == 0 && strstr(zy_error(), "room"),
	   "a line with more than the room is refused whole, and the text is as it was: %s", zy_error());
	ty.text = small;
	ty.room = sizeof small;
	ty.start = "twenty characters!!!";
	OK(!zy_type(app, &ty) && strcmp(small, "kept") == 0, "and so is one with more than the app's own room: never cut");
	ty.text = line;
	ty.room = sizeof line;
	/* A plain text is cut to its 511 bytes, as it was */
	for (i = 0; i < 600; i++) longer[i] = (char)('a' + i % 26);
	longer[600] = '\0';
	plain.start = longer;
	press(SDL_SCANCODE_RETURN);
	OK(zy_type(app, &plain) && strlen(text) == 511 && memcmp(text, longer, 511) == 0, "a plain text of 600 characters opens on its first 511, as it did");
	while (zy_poll(app, &ev)) {}
	plain.start = NULL;
	ty.start = "x";
	ty.flags = ZY_TYPE_LINE | ZY_TYPE_NAME;
	OK(!zy_type(app, &ty) && *zy_error(), "a line is no name: the two flags together are refused: %s", zy_error());
	ty.flags = ZY_TYPE_LINE;
	ty.suffix = ".txt";
	OK(!zy_type(app, &ty) && *zy_error(), "and a line has no suffix: %s", zy_error());
	ty.suffix = NULL;
	zy_close(app);

	/* The lines of context: the line over and the line under, dim, and
	 * the numbers; the panel is taller for them */
	ty.heading = "Line 14";
	ty.start = "music_volume = 80";
	ty.above = "smooth = false";
	ty.below = "sound_volume = 100";
	ty.number = 14;
	snprintf(shot, sizeof shot, "%s/keyboard-context.bmp", scratch);
	if (!(app = keyboard_shot(facts_dir, &ty, shot))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(picture_ok(shot, 640, 480, 320, 20, &at) && at == ZY_LIGHT_SURFACE,
	   "with lines of context the panel is taller, and in the screen's middle: its surface 20 pixels down (%06x)", (unsigned)at);
	OK(in_box(app, shot, GRID_X, ABOVE_Y, GRID_W, ZY_LINE_META, ZY_LIGHT_TEXT_DIM) > 0 &&
	   in_box(app, shot, GRID_X, BELOW_Y, GRID_W, ZY_LINE_META, ZY_LIGHT_TEXT_DIM) > 0,
	   "the line over the field and the line under it are there, dim");
	OK(in_box(app, shot, GRID_X + ZY_RULE, FIELD_Y + ZY_RULE, 80, 64 - 2 * ZY_RULE, ZY_LIGHT_TEXT_DIM) > 0,
	   "and the text's number stands dim before it in the field");
	zy_close(app);
	ty.below = NULL;
	ty.number = 0;
	if (!(app = keyboard_shot(facts_dir, &ty, shot))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(picture_ok(shot, 640, 480, 320, 20, &at) && at == ZY_LIGHT_SURFACE &&
	   in_box(app, shot, GRID_X, ABOVE_Y, GRID_W, ZY_LINE_META, ZY_LIGHT_TEXT_DIM) > 0 &&
	   in_box(app, shot, GRID_X, BELOW_Y, GRID_W, ZY_LINE_META, ZY_LIGHT_TEXT_DIM) == 0 &&
	   in_box(app, shot, GRID_X + ZY_RULE, FIELD_Y + ZY_RULE, 80, 64 - 2 * ZY_RULE, ZY_LIGHT_TEXT_DIM) == 0,
	   "a last line has the line over it and an empty row under it, and with no number none is drawn");
	zy_close(app);
	ty.above = NULL;
	if (!(app = keyboard_shot(facts_dir, &ty, shot))) { OK(false, "zy_open: %s", zy_error()); return; }
	OK(picture_ok(shot, 640, 480, 320, 20, &at) && at != ZY_LIGHT_SURFACE,
	   "with no line of context the panel is the plain keyboard's: the screen is 20 pixels down (%06x)", (unsigned)at);
	zy_close(app);
	/* An old caller's keyboard: the new fields zero and no flag. The same
	 * panel at the same place (its top 96 units down, as before), nothing
	 * dim in the field's left where a number would be, and the line under
	 * the keys without L2 and R2: as short as L1, R1, "Cursor", SELECT and
	 * "Cancel" are, so the 160 units at each end of the keys' width are
	 * the surface alone */
	{
		zy_typing old = { .heading = "Rename", .text = text, .room = sizeof text, .start = "Zyper" };
		enum { PLAIN_Y = 96, QUIET_Y = PLAIN_Y + 112 + 24 + 64 + 24 + 320 + 24 };

		if (!(app = keyboard_shot(facts_dir, &old, shot))) { OK(false, "zy_open: %s", zy_error()); return; }
		OK(surface_at(app, shot, PANEL_X + 452, PLAIN_Y + 6) && !surface_at(app, shot, PANEL_X + 452, PLAIN_Y - 8),
		   "an old caller's keyboard, the new fields zero: the same panel, its top where it was");
		OK(in_box(app, shot, GRID_X + ZY_RULE, PLAIN_Y + 136 + ZY_RULE, 16, 64 - 2 * ZY_RULE, ZY_LIGHT_TEXT_DIM) == 0 &&
		   in_box(app, shot, GRID_X, QUIET_Y, 160, ZY_LINE_META, ZY_LIGHT_TEXT_DIM) == 0 &&
		   in_box(app, shot, GRID_X + GRID_W - 160, QUIET_Y, 160, ZY_LINE_META, ZY_LIGHT_TEXT_DIM) == 0 &&
		   in_box(app, shot, GRID_X + 160, QUIET_Y, GRID_W - 320, ZY_LINE_META, ZY_LIGHT_TEXT_DIM) > 0,
		   "and in it no number before the text, and the line under the keys as short as it was: L1, R1 and SELECT");
		zy_close(app);
	}
	/* A letter no face of the system draws (an emoji) has a place in a
	 * line, so the field shows the mark there and the place is not an
	 * empty one. A plain text is drawn as it was: nothing for it. */
	{
		zy_typing emoji = { .heading = "Line 1", .text = line, .room = sizeof line, .flags = ZY_TYPE_LINE, .start = "\xF0\x9F\x8E\xAE" };
		enum { PLAIN_FIELD_Y = 96 + 136 };
		int marked = -1, plain_px = -1;

		if (!(app = keyboard_shot(facts_dir, &emoji, shot))) { OK(false, "zy_open: %s", zy_error()); return; }
		marked = in_box(app, shot, GRID_X + ZY_RULE + 8, PLAIN_FIELD_Y + ZY_RULE, 120, 64 - 2 * ZY_RULE, ZY_LIGHT_TEXT);
		zy_close(app);
		emoji.flags = 0;
		emoji.text = text;
		emoji.room = sizeof text;
		if (!(app = keyboard_shot(facts_dir, &emoji, shot))) { OK(false, "zy_open: %s", zy_error()); return; }
		plain_px = in_box(app, shot, GRID_X + ZY_RULE + 8, PLAIN_FIELD_Y + ZY_RULE, 120, 64 - 2 * ZY_RULE, ZY_LIGHT_TEXT);
		zy_close(app);
		OK(marked > 0 && plain_px == 0,
		   "a letter that no face draws has the mark in a line's field, so its place is not empty (%d pixels of text); a plain text is drawn as it was (%d)",
		   marked, plain_px);
	}
	(void)PANEL_Y;
	unsetenv("ZY_THEME");
}

/* The bottom sheet (zy_sheet_draw): the launcher's own (src/ds/bottom_menu.h,
 * make check-bottom-menu), from the same tokens, with its scroll bar */
static void bottom_sheet(const char *facts_dir, const char *scratch)
{
	static const struct { const char *facts, *what; } SCREEN[] = {
		{ "pixel2.txt", "4:3" }, { "smartpro.txt", "16:9" }, { "r36splus.txt", "1:1" },
	};
	static const zy_sheet_row ROW[] = { { .word = "Size" }, { .word = "Typeface", .value = "Lexend" }, { .word = "Line Space", .value = "Normal" },
		{ .word = "Margins", .value = "Normal" }, { .word = "Text Edges", .value = "Left" }, { .word = "Page", .value = "Dark" },
		{ .word = "Page Foot", .value = "Progress" } };
	const int rows_h = ZY_BOTTOM_ROWS * ZY_BOTTOM_ROW;
	const int head = ZY_BOTTOM_TOP + ZY_BOTTOM_TITLE + ZY_BOTTOM_ROWS_AT, high = head + rows_h + ZY_BOTTOM_FOOT;
	zy_sheet s = { .title = "Text", .rows = ROW, .n = 7 };
	char bmp[700], err[700];
	int i, k, ok = 0, bars = 0, x, y, w, h, was, rose;
	zy_event ev;
	zy_app *app;

	printf("the bottom sheet\n");
	for (i = 0; i < 3; i++) {
		int px, pw, py, row_y, mid, bar;

		if (!(app = open_scripted(facts_dir, SCREEN[i].facts, scratch, "2 shot sheet-0\n4 shot sheet-6\n6 shot sheet-six\n600 quit\n"))) continue;
		px = ZY_BOTTOM_SIDE;
		pw = zy_screen_of(app)->units_w - 2 * ZY_BOTTOM_SIDE;
		py = 768 - high;
		row_y = py + head;
		mid = px + pw / 2;
		bar = px + pw - ZY_BOTTOM_BAR_IN - ZY_BAR;
		for (k = 1; k <= 7; k++) {
			while (zy_poll(app, &ev))
				;
			s.n = k > 4 ? 6 : 7;
			s.cursor = k > 2 && k <= 4 ? 6 : 0;
			s.top = k > 4 ? 0 : s.top;
			clear(app);
			s.top = zy_sheet_draw(app, &s);
			zy_present(app);
		}
		/* At rest: the panel from the launcher's side to its other, its
		 * foot the screen's, the fill on the cursor's row alone */
		path_in(bmp, sizeof bmp, scratch, "sheet-0.bmp");
		if (surface_at(app, bmp, px + 8, 768 - 4) && surface_at(app, bmp, px + pw - 5, 768 - 4) && !surface_at(app, bmp, px - 4, 700) &&
		    surface_at(app, bmp, mid, py + 8) && !surface_at(app, bmp, mid, py - 4) &&
		    in_box(app, bmp, px + ZY_BOTTOM_FILL_IN, row_y, pw - 2 * ZY_BOTTOM_FILL_IN, ZY_BOTTOM_ROW, ZY_LIGHT_ACCENT) > 1000 &&
		    in_box(app, bmp, px, row_y + ZY_BOTTOM_ROW + 2, pw, rows_h - ZY_BOTTOM_ROW - 2, ZY_LIGHT_ACCENT) == 0)
			ok++;
		/* Seven rows, six in sight: the bar's thumb six sevenths long, at
		 * the top with the cursor on the first row and at the foot with it
		 * on the last, a mark on the side with more; six rows, neither */
		k = in_box(app, bmp, bar + 3, row_y + 8, 3, rows_h * 6 / 7 - 16, ZY_LIGHT_TEXT_DIM) > 0 &&
		    in_box(app, bmp, bar, row_y + rows_h * 6 / 7 + 4, ZY_BAR, rows_h / 7 - 4, ZY_LIGHT_TEXT_DIM) == 0 &&
		    in_box(app, bmp, bar + 3, row_y + rows_h * 6 / 7 + 8, 3, rows_h / 7 - 16, ZY_LIGHT_TRACK) > 0 &&
		    in_box(app, bmp, mid - 12, row_y + rows_h + ZY_BOTTOM_MORE_DOWN, ZY_MORE_W, ZY_MORE_H, ZY_LIGHT_TEXT_DIM) > 0;
		path_in(bmp, sizeof bmp, scratch, "sheet-6.bmp");
		k = k && in_box(app, bmp, bar, row_y, ZY_BAR, rows_h / 7 - 4, ZY_LIGHT_TEXT_DIM) == 0 &&
		    in_box(app, bmp, bar + 3, row_y + rows_h / 7 + 8, 3, rows_h * 6 / 7 - 16, ZY_LIGHT_TEXT_DIM) > 0 &&
		    in_box(app, bmp, px + ZY_BOTTOM_FILL_IN, row_y + 5 * ZY_BOTTOM_ROW, pw - 2 * ZY_BOTTOM_FILL_IN, ZY_BOTTOM_ROW, ZY_LIGHT_ACCENT) > 1000 &&
		    in_box(app, bmp, mid - 12, row_y + rows_h + ZY_BOTTOM_MORE_DOWN, ZY_MORE_W, ZY_MORE_H, ZY_LIGHT_TEXT_DIM) == 0;
		path_in(bmp, sizeof bmp, scratch, "sheet-six.bmp");
		k = k && in_box(app, bmp, bar, row_y, ZY_BAR, rows_h, ZY_LIGHT_TEXT_DIM) == 0 && in_box(app, bmp, bar, row_y, ZY_BAR, rows_h, ZY_LIGHT_TRACK) == 0;
		bars += k;
		zy_close(app);
	}
	OK(ok == 3, "on a 4:3, a 16:9 and a 1:1 screen the panel is the launcher's: %d units from both sides, its foot the screen's, %d high for "
	            "six rows, the fill on the cursor's row alone (%d of 3)", ZY_BOTTOM_SIDE, high, ok);
	OK(bars == 3, "a seventh row: the bar at the panel's right side, its thumb six sevenths of it, at the top and then at the foot, and the "
	              "mark on the side with more; six rows have neither (%d of 3)", bars);

	if (!(app = open_scripted(facts_dir, "pixel2.txt", scratch, "600 quit\n"))) { OK(false, "zy_open: %s", zy_error()); return; }
	s = (zy_sheet){ .title = "Text", .rows = ROW, .n = 7 };
	was = zy_sheet_draw(app, &s);
	for (s.top = was, k = 0; k < 6; k++) {
		s.cursor = k;
		if ((s.top = zy_sheet_draw(app, &s)) != 0) break;
	}
	s.cursor = 6;
	was = s.top = zy_sheet_draw(app, &s);
	s.cursor = 1;
	OK(k == 6 && was == 1 && zy_sheet_draw(app, &s) == 1 && (s.cursor = 0, zy_sheet_draw(app, &s)) == 0,
	   "the window holds still until the cursor leaves it, and then goes a row");
	s.top = 1;
	s.cursor = 3;
	OK(zy_sheet_row_box(app, &s, 3, &x, &y, &w, &h) && x == ZY_BOTTOM_SIDE + ZY_BOTTOM_PAD && w == 1024 - 2 * x &&
	   y == 768 - high + head + 2 * ZY_BOTTOM_ROW && h == ZY_BOTTOM_ROW && !zy_sheet_row_box(app, &s, 0, &x, &y, &w, &h) &&
	   zy_sheet_row_box(app, &s, 6, NULL, NULL, NULL, NULL), "a row in sight has its place, for a value the app draws, and one out of sight none");
	/* One reading of the clock for a frame's two calls: the row's place is
	 * the sheet's as it was drawn, whatever the time is by then */
	zy_present(app);
	s.at = zy_time(app);
	s.now = s.at + ZY_MS_MOVE / 3;
	zy_sheet_row_box(app, &s, 1, NULL, &was, NULL, NULL);
	for (k = 0; k < 4; k++) zy_present(app);
	zy_sheet_row_box(app, &s, 1, NULL, &y, NULL, NULL);
	OK(y == was && y > 768 - high + head && y < 768 - high + head + ZY_BOTTOM_RISE,
	   "a sheet told the frame's time stands where that time has it, though the clock has gone on (%d and %d)", was, y);
	s.now = 0;
	/* It rises to its place, and says it moves for that long alone */
	s.at = zy_time(app);
	rose = 1;
	was = 768 - high + ZY_BOTTOM_RISE + 1000;
	for (k = 0; k < FRAMES_OF(ZY_MS_MOVE) + 4; k++) {
		const unsigned since = zy_time(app) - s.at;

		zy_sheet_row_box(app, &s, 1, NULL, &y, NULL, NULL);
		if (k == 0 && y != 768 - high + head + ZY_BOTTOM_RISE) rose = 0;
		if (y > was || y < 768 - high + head) rose = 0;
		was = y;
		zy_sheet_draw(app, &s);
		zy_present(app);
		if (zy_sliding(app) != (since < ZY_MS_MOVE)) rose = 0;
		while (zy_poll(app, &ev))
			;
	}
	OK(rose && was == 768 - high + head, "it opens %d units under its place, only rises, and is there after %d ms; zy_sliding is true for that long",
	   ZY_BOTTOM_RISE, ZY_MS_MOVE);
	path_in(err, sizeof err, scratch, "sheet.err");
	quiet_start(err);
	s = (zy_sheet){ .title = "Text" };
	k = zy_sheet_draw(app, &s) == -1 && zy_sheet_draw(app, NULL) == -1 && zy_sheet_draw(NULL, &s) == -1;
	s = (zy_sheet){ .title = "Text", .rows = ROW, .n = 7, .cursor = 7 };
	k = k && zy_sheet_draw(app, &s) == -1 && strstr(zy_error(), "zy_sheet_draw") != NULL;
	quiet_end(err);
	OK(k, "no rows, no sheet, no app or a cursor on no row: nothing drawn, -1, and why (%s)", zy_error());
	zy_close(app);
}

int main(int argc, char **argv)
{
	if (argc != 10) {
		fprintf(stderr, "usage: sdk-check FACTS_DIR SCRATCH_DIR HELLO_BUTTONS FONTS_DIR ICON_PNG TOOLS_DIR SOUNDS_DIR ART_DIR WORDS_FILE\n");
		return 2;
	}
	/* A row is out when it is said, so a run that is cut short shows where */
	setvbuf(stdout, NULL, _IOLBF, 0);
	/* No window, whatever the environment says */
	setenv("SDL_VIDEODRIVER", "dummy", 1);
	setenv("SDL_RENDER_DRIVER", "software", 1);
	setenv("SDL_AUDIODRIVER", "dummy", 1);
	setenv("ZYPEROS_HEADLESS", "1", 1);
	unsetenv("ZY_SHOT");
	unsetenv("ZY_FONTS");
	unsetenv("ZY_BATTERY");
	unsetenv("ZY_BATTERY_ICON");
	unsetenv("ZY_TIME");
	unsetenv("ZY_CLOCK");
	unsetenv("ZY_SOUNDS");
	unsetenv("ZY_SOUND_LEVEL");
	unsetenv("ZY_RUMBLE_LEVEL");
	unsetenv("ZY_MEDIA_DIR");
	unsetenv("ZY_PICKED");
	unsetenv("ZY_PICKER");
	unsetenv("ZY_AWAKE");
	unsetenv("ZY_KEYS");
	unsetenv("ZY_SHOTS");
	unsetenv("ZY_THEME");
	unsetenv("ZY_CARD2");
	unsetenv("ZY_CARD_ROOM");
	unsetenv("ZY_CARD_ASK");
	unsetenv("ZY_CARD_SAID");
	unsetenv("ZY_ART");
	unsetenv("ZY_DEBUG");
	unsetenv("ZY_LANG");
	levels();
	plain_handheld(argv[1], argv[2]);
	sticks_handheld(argv[1], argv[2]);
	computer(argv[2]);
	example(argv[3], argv[2]);
	theme_and_words(argv[1], argv[2]);
	text(argv[1], argv[4]);
	glyphs(argv[1]);
	question(argv[1], argv[2]);
	pictures(argv[3], argv[1], argv[2]);
	panel_size(argv[1]);
	fonts(argv[1], argv[4], argv[2]);
	letters(argv[1]);
	images(argv[1], argv[5], argv[6], argv[2]);
	keyboard(argv[1], argv[2]);
	keyboard_lines(argv[1], argv[2]);
	status(argv[1], argv[2]);
	motor_list_sound(argv[1], argv[7], argv[2]);
	card_and_picker(argv[1], argv[2]);
	script(argv[1], argv[2]);
	events(argv[1]);
	measures_and_parts(argv[1], argv[5], argv[2]);
	refused(argv[1], argv[2]);
	card_changes(argv[1], argv[2]);
	script_still(argv[1], argv[2]);
	script_more(argv[1], argv[2], argv[3]);
	answers_kept(argv[1], argv[2]);
	until_under_an_answer(argv[1], argv[2]);
	internet(argv[1], argv[2]);
	leds(argv[1], argv[2]);
	drawing_more(argv[1]);
	measured(argv[1], argv[9]);
	pictures_started(argv[1], argv[5], argv[6], argv[2]);
	first_draw(argv[1], argv[2], argv[9]);
	sizes_and_picker(argv[1], argv[2]);
	refusals_quiet(argv[2]);
	card_names(argv[1], argv[2]);
	card_far(argv[1], argv[2]);
	art(argv[1], argv[2], argv[8]);
	details_menu(argv[1], argv[2]);
	details_rows_and_note(argv[1], argv[2]);
	bottom_sheet(argv[1], argv[2]);
	if (fails) printf("sdk: %d failed\n", fails);
	return fails ? 1 : 0;
}
