/* SPDX-License-Identifier: GPL-3.0-only */
/* The launcher's reader of Diatom's answers (src/resident.c), the device
 * stubbed, against a made-up Diatom on a socket of its own: a forked child
 * that says READY and answers each command it is sent with lines it was
 * given. What it holds: plat_resident_sync_line, which the in-game menu's
 * Player 2 page waits on for SETPLAYER2's answer, takes the line it asked
 * for and notes the picture on the way; and a game that ended meanwhile (an
 * EXIT before the answer: px2-open's quit, a crash) is not eaten, but left
 * for the wait loop, whose plat_resident_wait then says the game is over.
 * A crash's EXIT lets the socket go, so the launcher starts a new resident.
 * A start whose load fails after its LOADING: the ERROR stops the loading
 * picture's drawing (plat_resident_load_over) as a RUNNING does. And the pid
 * file a resident the launcher started again is written to
 * (plat_resident_note_pid). No SDL window: SDL_GetTicks only. */
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../src/device.h"
#include "../src/diatompid.h"
#include "../src/i18n.h"
#include "../src/osdbar.h"
#include "../src/platform.h"

static int failures;

/* Paths and spawn/i18n that plat_resident_restart reads; unused by the
 * socket tests below, but linked because resident.c holds the restart. */
const char *P_ROOT = "/tmp";
const char *P_CARD = "/tmp";
lang i18n_lang(void) { return LANG_EN; }
const char *lang_code(lang l) { (void)l; return "en"; }
/* The Diatom plat_resident_restart starts, for the checks of its start */
static long (*new_diatom)(char *const argv[]);
long plat_spawn_detached_pid(char *const argv[], const char *const envkv[],
                             const char *workdir)
{
	(void)envkv; (void)workdir;
	return new_diatom ? new_diatom(argv) : -1;
}

/* What plat_resident_sync_line is given to wait for an answer the fake Diatom sends: it returns
 * as soon as the answer comes, so this is only how long a broken reader keeps the check. 1000 ms
 * were too few once make check ran four at a time on a loaded Mac (2026-11-24). */
#define SYNC_MS 30000

#define CHECK(c, what) do { if (!(c)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, what); failures++; } \
                            else printf("  ok   %s\n", what); } while (0)

/* ---- the device, stubbed: resident.c's other neighbours ------------------ */

void device_display_release(void) {}
/* The profile the launcher wears: its glass, for RUN's panel_h_um */
static const device_profile worn = { .id = "desktop", .screen = { .active_h_mm = 48.8f } };
const device_profile *plat_profile(void) { return &worn; }
void device_display_take(void) {}
unsigned device_game_wait(unsigned ms) { return ms; }
void device_levels_forget(void) {}
static bool power_now;        /* POWER, pressed once */
bool device_power_pressed(void)
{
	bool was = power_now;

	power_now = false;
	return was;
}
/* POWER's hold (src/powerhold.h): none under way, and no click with music */
int plat_power_hold(void) { return -1; }
bool plat_power_clicked(void) { return false; }
bool plat_display_changed(void) { return false; }
bool plat_power_by_music(void) { return false; }
int  plat_brightness_get(void) { return -1; }
void plat_brightness_set(int level) { (void)level; }
int  plat_coreopt_count(const char *tag) { return !strcmp(tag, "N64"); }
const char *plat_coreopt(const char *tag, int i)
{
	(void)tag; (void)i;
	return "parallel-n64-framerate=fullspeed";
}
void plat_coreopts_invalidate(void) {}
bool plat_mute_poll(bool own_volume) { (void)own_volume; return false; }
/* The FN switch (src/fnswitch.h): none here */
bool fns_poll(bool own_volume) { (void)own_volume; return false; }
bool fns_ffwd_held(void) { return false; }
bool plat_muted(void) { return false; }
bool plat_speaker_quiet_on(void) { return false; }
void plat_set_power_pressed(bool on) { (void)on; }
/* When the pause's MENU was let go (PAUSED up=), as the menu over it is told */
static uint64_t pause_from = 1;
void plat_input_from(uint64_t us) { pause_from = us; }
void plat_side_lights_say(const char *line) { (void)line; }
bool plat_terminating(void) { return false; }
const char *plat_turbo_map(const char *tag) { (void)tag; return NULL; }
int  plat_volume_get(void) { return -1; }
void plat_volume_set_pct(int pct) { (void)pct; }
/* The boost past the top (src/levels.c): the volume's cells the launcher
 * keeps, which a pause or an end takes back from the game, and each step of
 * a running game's said to MP4 (levels_game_boost), in the order it came,
 * with how many had come when the pause or the end took the levels back */
static int kept_vol_boost;
static int game_boosts[32], n_game_boosts, boosts_at_take = -1;
int  levels_boost(int kind) { return kind == OSDBAR_VOLUME ? kept_vol_boost : 0; }
static bool bluetooth;
static int bluetooth_level;
bool levels_on_bluetooth(void) { return bluetooth; }
void levels_from_game(int kind, int level, int boost)
{
	if (kind != OSDBAR_VOLUME) return;
	if (bluetooth) bluetooth_level = level;
	kept_vol_boost = boost;
	if (boosts_at_take < 0) boosts_at_take = n_game_boosts;
}
void levels_game_boost(int kind, int boost)
{
	if (kind == OSDBAR_VOLUME && n_game_boosts < (int)(sizeof game_boosts / sizeof game_boosts[0]))
		game_boosts[n_game_boosts++] = boost;
}

static bool boosts_were(const int *want, int n)
{
	if (n_game_boosts != n) return false;
	for (int i = 0; i < n; i++)
		if (game_boosts[i] != want[i]) return false;
	return true;
}
int  side_lights_level_line(char *out, size_t cap, bool volume, int val, int max)
{
	(void)volume; (void)val; (void)max;
	if (cap) out[0] = '\0';
	return 0;
}

/* The clock, and one a check turns itself, so no row counts on how fast this
 * computer is (the way out below) */
static bool own_clock;
static unsigned own_ms;

unsigned plat_now_ms(void)
{
	struct timespec t;

	if (own_clock) return own_ms;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

/* What the on_stick callback heard: R2's turns, not the answers */
static int refused_calls;
static char refused_said[64];

static void heard_refused(int what, const char *p)
{
	if (what != PLAT_QUICK_RESUME_REFUSED) return;
	refused_calls++;
	snprintf(refused_said, sizeof refused_said, "%s", p);
}

static int stick_calls;
static bool stick_last;

static void heard_stick(bool on)
{
	stick_calls++;
	stick_last = on;
}

/* What the on_hotkey callback heard: a shot taken (path NULL, its shutter)
 * and a shot written (its path), in the order they came */
static char hotkeys_heard[256];

/* And the on_quick callback: the game's own save, which nobody asked for */
static char quick_heard[256];

static void heard_quick(int what, const char *path)
{
	size_t n = strlen(quick_heard);

	snprintf(quick_heard + n, sizeof quick_heard - n, "%s%s:%s", n ? " " : "",
	         what == PLAT_QUICK_SRM_FAILED ? "srm" : what == PLAT_QUICK_SRM_LOST ? "lost" :
	         what == PLAT_QUICK_SAVE_FAILED ? "state" : "other", path ? path : "");
}

static void heard_hotkey(const char *key, const char *path)
{
	size_t n = strlen(hotkeys_heard);

	snprintf(hotkeys_heard + n, sizeof hotkeys_heard - n, "%s%s:%s", n ? " " : "", key,
	         path ? "file" : "taken");
}

/* ---- a Diatom of its own ------------------------------------------------- */

/* What it says to the Nth command line it reads, after READY */
static const char *const ANSWERS[] = {
	/* SETPLAYER2 on=1: a picture first, a state the core refused (REFUSED,
	 * as a game starts), its first frame on the panel (SHOWN), then the
	 * answer */
	"PREVIEW\tpath=/tmp/resident-check.png\nREFUSED\tpath=/tmp/Game One.auto.state\nSHOWN\n"
	"PLAYER2\ton=1\tbuttons=0x01FD\tplayers=2\n",
	/* SETPLAYER2 on=1 again: the game ended first */
	"EXIT\treason=user\tstate=none\n",
	/* the third: nothing at all */
	"",
	/* SETSTICK from the Controls tab: its answer; then RESUME, and R2 turns
	 * the d-pad back in the game, whose first frame came (SHOWN), before
	 * MENU pauses it again */
	"STICK\ton=1\n",
	"SHOWN\nSTICK\ton=0\nREFUSED\tpath=/tmp/Game Two.auto.state\nRUNNING\nPAUSED\n",
	/* SETSTICK again, its answer taken by a paused reader on its way to the
	 * line it waits for, said after it; then RESUME and R2's turn */
	"STICK\ton=0\nNOPE\tthere\n",
	"STICK\ton=1\nPAUSED\n",
	/* RESUME, and the core crashes as the game ends: the EXIT comes from
	 * the signal handler, and the socket stays open while it finishes */
	"EXIT\treason=crash\tsignal=SIGSEGV\n",
};

static void fake_diatom(int listener)
{
	char buf[512];
	size_t used = 0;
	int c = accept(listener, NULL, NULL), k = 0;

	if (c < 0) _exit(1);
	if (write(c, "READY\tproto=14\tstate=idle\n", 26) != 26) _exit(1);
	for (;;) {
		ssize_t n = read(c, buf + used, sizeof buf - used - 1);
		char *nl;

		if (n <= 0) _exit(0);
		used += (size_t)n;
		while ((nl = memchr(buf, '\n', used))) {
			size_t len = (size_t)(nl - buf) + 1;

			if (k < (int)(sizeof ANSWERS / sizeof ANSWERS[0])) {
				const char *a = ANSWERS[k++];

				if (*a && write(c, a, strlen(a)) != (ssize_t)strlen(a)) _exit(1);
			}
			memmove(buf, buf + len, used - len);
			used -= len;
		}
	}
}

/* A Diatom with a game going on, MP4's music behind it: what it says at
 * each RESUME it is sent, its LEVEL lines as its frames go (diatom/src/main.c,
 * levels_tick: said again in its first frames, then at each change) */
#define VOL_LEVEL(b) "LEVEL\tkind=volume\tindex=20\tcount=21\tboost=" #b "\n"
static const char *const GAME_ANSWERS[] = {
	/* the launcher keeps none: its levels said again, then VOL+ held a
	 * second on the top, a press, VOL- twice, and three presses, then MENU */
	VOL_LEVEL(0) "LEVEL\tkind=brightness\tindex=11\tcount=12\tboost=0\n"
	VOL_LEVEL(1) VOL_LEVEL(2) VOL_LEVEL(1) VOL_LEVEL(0) VOL_LEVEL(1) "PAUSED\n",
	/* the menu filled it to three: the first frame's line is from before
	 * its SETLEVEL, with the one it had; then SETLEVEL's, a press, the end */
	VOL_LEVEL(1) VOL_LEVEL(3) VOL_LEVEL(4) "EXIT\treason=user\n",
	/* two screenshots: each said as it is taken (its shutter), the first's
	 * file once written, between them; then MENU */
	"HOTKEY\tkey=shot\nSHOT\tpath=/tmp/Screenshots/SNES/Game 2026-11-20 21.40.05.png\n"
	"HOTKEY\tkey=shot\nPAUSED\n",
	/* the game's own save, which the card did not take: in play, a state's
	 * failure after it, and as a game ends, with the state it leaves; then MENU. RUNNING first, as a
	 * game says it: an ERROR before it is a game that did not start */
	"RUNNING\n"
	"ERROR\tcode=srm_failed\tended=0\tmsg=/tmp/Saves/GB/Game One.srm\n"
	"ERROR\tcode=save_failed\tmsg=/tmp/Game One.2.state\n"
	"ERROR\tcode=srm_failed\tended=1\tmsg=/tmp/Saves/GB/Game One.srm\n"
	"ERROR\tcode=state_failed\tmsg=/tmp/Game One.auto.state\nPAUSED\n",
	/* each pause Diatom says what it is for (PAUSE_FOR below), one a RESUME */
	"PAUSED\tfor=quit\n", "PAUSED\tfor=reset\n", "PAUSED\tfor=lock\n", "PAUSED\tfor=link\n",
	"PAUSED\tfor=linklost\n", "PAUSED\tfor=abcdefghijklmno\trumble=1\n",
	"PAUSED\tfor=abcdefghijklmnop\n",
	/* MENU's own, which says when it was let go; and one that says no time */
	"PAUSED\tup=172800123456\n", "PAUSED\n",
	/* the launcher's own PAUSE, for the lid: a RESUME, then nothing until it */
	"",
};
/* What each of those pauses is for, as plat_resident_paused_for gives it:
 * every reason diatom/src/main.c sets in g_pause_for (16 bytes), the longest
 * it can hold (15), and one longer, which is MENU's rather than cut short */
static const char *const PAUSE_FOR[] = {
	"quit", "reset", "lock", "link", "linklost", "abcdefghijklmno", "",
};

/* The lid, shut from the game's first tick on (src/lidrun.c asks likewise) */
static int g_lid_asked;
static void lid_shuts(void)
{
	if (plat_resident_pause_for("lid")) g_lid_asked++;
}

static void fake_game(int listener)
{
	char buf[512];
	size_t used = 0;
	int c = accept(listener, NULL, NULL), k = 0;

	if (c < 0) _exit(1);
	if (write(c, "READY\tproto=14\tstate=idle\n", 26) != 26) _exit(1);
	for (;;) {
		ssize_t n = read(c, buf + used, sizeof buf - used - 1);
		char *nl;

		if (n <= 0) _exit(0);
		used += (size_t)n;
		while ((nl = memchr(buf, '\n', used))) {
			size_t len = (size_t)(nl - buf) + 1;

			if (!strncmp(buf, "SETLEVEL\tkind=volume\tindex=3\tcount=21\tboost=0\tbluetooth=1\n", len)) {
				/* First the previous game's full bar, then its unboosted
				 * top, then SETLEVEL's own answer on an 11-position port. */
				const char *reply = VOL_LEVEL(6) VOL_LEVEL(0)
				    "LEVEL\tkind=volume\tindex=2\tcount=11\tboost=0\n";
				if (write(c, reply, strlen(reply)) != (ssize_t)strlen(reply)) _exit(1);
			}
			if (!strncmp(buf, "SETLEVEL\tkind=volume\tindex=7\tcount=21\tboost=0\tbluetooth=0\n", len)) {
				const char *reply = VOL_LEVEL(20) "LEVEL\tkind=volume\tindex=7\tcount=21\tboost=0\n";
				if (write(c, reply, strlen(reply)) != (ssize_t)strlen(reply)) _exit(1);
			}
			/* The lid's save flush, answered once the SRAM is written */
			if (!strncmp(buf, "FLUSH", 5)) {
				if (write(c, "FLUSHED\n", 8) != 8) _exit(1);
			}
			/* ...its state, with a level said before the answer; and one
			 * that cannot be written */
			if (!strncmp(buf, "SAVE\t", 5)) {
				const char *a = strstr(buf, "full.state") && strstr(buf, "full.state") < nl
				    ? "ERROR\tcode=save_failed\tmsg=/tmp/full.state\n"
				    : VOL_LEVEL(2) "SAVED\tpath=/tmp/lid.state\n";

				if (write(c, a, strlen(a)) != (ssize_t)strlen(a)) _exit(1);
			}
			if (!strncmp(buf, "PAUSE\n", 6) && write(c, "PAUSED\n", 7) != 7) _exit(1);
			if (!strncmp(buf, "RESUME", 6) && k < (int)(sizeof GAME_ANSWERS / sizeof GAME_ANSWERS[0])) {
				const char *a = GAME_ANSWERS[k++];

				if (write(c, a, strlen(a)) != (ssize_t)strlen(a)) _exit(1);
			}
			memmove(buf, buf + len, used - len);
			used -= len;
		}
	}
}

/* POWER in a game: STOP, and what Diatom does before its EXIT. `writes`: it
 * says that it is writing to the card (WRITING on=1), and that it is done once
 * the check says so; `ends`: then its EXIT, or it hangs. Each line is said to
 * the check too (way_said), after it is on the socket: the check turns the
 * clock only from there on. */
static int way_said[2] = { -1, -1 }, way_go[2] = { -1, -1 };

static void fake_way_out(int listener, bool writes, bool ends)
{
	char buf[256], x;
	int c = accept(listener, NULL, NULL);
	size_t used = 0;

	if (c < 0) _exit(1);
	if (write(c, "READY\tproto=14\tstate=idle\n", 26) != 26) _exit(1);
	for (;;) {
		ssize_t n = read(c, buf + used, sizeof buf - used - 1);

		if (n <= 0) _exit(0);
		buf[used += (size_t)n] = '\0';
		if (strstr(buf, "STOP\n")) break;
	}
	if (writes && write(c, "WRITING\ton=1\n", 13) != 13) _exit(1);
	if (write(way_said[1], "w", 1) != 1) _exit(1);
	if (writes) {
		if (read(way_go[0], &x, 1) != 1) _exit(0);
		if (write(c, "WRITING\ton=0\n", 13) != 13) _exit(1);
		if (ends && write(c, "EXIT\treason=user\n", 17) != 17) _exit(1);
		if (write(way_said[1], "d", 1) != 1) _exit(1);
	}
	while (read(c, buf, sizeof buf) > 0) {}
	_exit(0);
}

/* The wait loop's own pass: a second goes by at each, once the line said
 * before it has been read. `way_writes_s`: how long the writing takes */
static int way_writes_s, way_passes;
static char way_at;           /* 0 STOP is on its way, 'w' writing, 'g' told to end, 'd' done */
static bool way_press;        /* POWER is not pressed yet */
static bool way_fresh;        /* said since the last pass: read at the next */

static void way_tick(void)
{
	struct pollfd p = { way_said[0], POLLIN, 0 };
	char x;

	/* Pressed in the game: a press from before the wait is stale to it */
	if (way_press) {
		way_press = false;
		power_now = true;
	}
	if (way_fresh) {
		way_fresh = false;
		return;
	}
	if ((way_at == 0 || way_at == 'g') && poll(&p, 1, 0) > 0 && read(way_said[0], &x, 1) == 1) {
		way_at = x;
		way_passes = 0;
		way_fresh = true;
		return;
	}
	if (way_at == 0 || way_at == 'g') return;
	own_ms += 1000;
	way_passes++;
	if (way_at == 'w' && way_writes_s && way_passes == way_writes_s) {
		way_at = 'g';
		if (write(way_go[1], "g", 1) != 1) _exit(1);
	}
}

/* A game that POWER ends: what the wait loop says of it */
static int way_out(bool writes, bool ends, int writes_s)
{
	char path[64];
	struct sockaddr_un a;
	int listener, r;
	pid_t pid;

	snprintf(path, sizeof path, "/tmp/zyperos-resident-check-way-%d.sock", (int)getpid());
	unlink(path);
	listener = socket(AF_UNIX, SOCK_STREAM, 0);
	memset(&a, 0, sizeof a);
	a.sun_family = AF_UNIX;
	snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
	if (listener < 0 || bind(listener, (struct sockaddr *)&a, sizeof a) != 0 || listen(listener, 1) != 0 ||
	    pipe(way_said) != 0 || pipe(way_go) != 0) {
		printf("FAIL: no socket at %s\n", path);
		exit(1);
	}
	if ((pid = fork()) == 0) fake_way_out(listener, writes, ends);
	close(listener);
	setenv("ZYPEROS_DIATOM_SOCKET", path, 1);
	way_at = 0;
	way_passes = 0;
	way_fresh = false;
	way_writes_s = writes_s;
	own_ms = plat_now_ms();
	CHECK(plat_resident_line("RESUME"), "a game runs");
	own_clock = true;
	plat_resident_on_tick(way_tick);
	way_press = true;
	r = plat_resident_wait();
	plat_resident_on_tick(NULL);
	own_clock = false;
	kill(pid, SIGKILL);
	waitpid(pid, NULL, 0);
	unlink(path);
	close(way_said[0]); close(way_said[1]); close(way_go[0]); close(way_go[1]);
	return r;
}

/* A Diatom asked for its options: a list longer than a line goes on in
 * OPTMORE lines after its OPTION line's more= (diatom/src/options.c), the
 * last option's too, and here they come a moment after it, as a loaded
 * device may send them; then the answer to the next line asked */
static void fake_options(int listener)
{
	static const char *const first =
		"OPTIONS\tcount=2\n"
		"OPTION\tkey=gambatte_gb_colorization\tvalue=internal\tdefault=disabled\t"
		"values=disabled|auto|GBC|SGB|internal|custom\tdesc=GB Colorization\n"
		"OPTION\tkey=gambatte_gb_palette_twb64_1\tvalue=TWB64 001 - Aqours Blue\t"
		"default=TWB64 001 - Aqours Blue\tvalues=TWB64 001 - Aqours Blue\tdesc=TWB64 Pack 1\tmore=2\n";
	static const char *const rest =
		"OPTMORE\tkey=gambatte_gb_palette_twb64_1\tvalues=TWB64 002 - Anime Expo Ver.\n"
		"OPTMORE\tkey=gambatte_gb_palette_twb64_1\tvalues=TWB64 100 - Precure Marble Raspberry\n"
		"NOPE\tthere\n";
	char buf[512];
	int c = accept(listener, NULL, NULL);

	if (c < 0) _exit(1);
	if (write(c, "READY\tproto=14\tstate=idle\n", 26) != 26) _exit(1);
	if (read(c, buf, sizeof buf) <= 0) _exit(1);         /* OPTIONS */
	if (write(c, first, strlen(first)) != (ssize_t)strlen(first)) _exit(1);
	{
		struct timespec later = { 0, 300 * 1000000L };

		nanosleep(&later, NULL);
	}
	if (write(c, rest, strlen(rest)) != (ssize_t)strlen(rest)) _exit(1);
	while (read(c, buf, sizeof buf) > 0) {}
	_exit(0);
}

static char options_got[1024];
static int options_lines;

static void option_line(const char *line, void *ctx)
{
	(void)ctx;
	options_lines++;
	strncat(options_got, line, sizeof options_got - strlen(options_got) - 2);
	strcat(options_got, "\n");
}

/* What the fake below says to a STEP line (a check's own, no command of
 * Diatom's): nothing, unless a check sets it before the fork */
static const char *refusing_later = "";
static const char *want_rate;
/* It dies right after its answer to a RUN, as a crash does (_exit) */
static bool refusing_dies;
/* Its READY: a Diatom from before SHOWN, unless a check says otherwise */
static const char *refusing_ready = "READY\tproto=14\tstate=idle\n";

/* A Diatom whose core would not load: it answers a RUN with the ERROR its
 * real one sends (diatom/src/corefail.h), a STEP with refusing_later, and
 * any other line with nothing */
static void fake_refusing(int listener, const char *error)
{
	bool pak = false;
	const char *rate = "";
	char buf[1024];
	size_t used = 0;
	int c = accept(listener, NULL, NULL);

	if (c < 0) _exit(1);
	if (write(c, refusing_ready, strlen(refusing_ready)) != (ssize_t)strlen(refusing_ready)) _exit(1);
	for (;;) {
		ssize_t n = read(c, buf + used, sizeof buf - used - 1);
		char *nl;

		if (n <= 0) _exit(0);
		used += (size_t)n;
		while ((nl = memchr(buf, '\n', used))) {
			size_t len = (size_t)(nl - buf) + 1;

			if (want_rate && !strncmp(buf, "SETOPT\t", 7)) {
				*nl = 0;
				if (!strcmp(buf, "SETOPT\tkey=parallel-n64-pak1\tvalue=memory")) pak = true;
				if (!strcmp(buf, "SETOPT\tkey=parallel-n64-framerate\tvalue=original")) rate = "original";
				if (!strcmp(buf, "SETOPT\tkey=parallel-n64-framerate\tvalue=fullspeed")) rate = "fullspeed";
			}
			if (!strncmp(buf, "RUN\t", 4)) {
				if (want_rate && (!pak || strcmp(rate, want_rate))) _exit(1);
				if (write(c, error, strlen(error)) != (ssize_t)strlen(error)) _exit(1);
				if (refusing_dies) _exit(0);
			} else if (!strncmp(buf, "STEP\n", 5)) {
				if (*refusing_later &&
				    write(c, refusing_later, strlen(refusing_later)) != (ssize_t)strlen(refusing_later))
					_exit(1);
			}
			memmove(buf, buf + len, used - len);
			used -= len;
		}
	}
}

/* The loading picture's drawing (src/loadstate.c's loadstate_answer), as the
 * launcher's: how often it began, and, when it asks the fake Diatom for a
 * line first (`loading_asks`), how many of its steps it took before
 * plat_resident_load_over said the load had ended, at most LOADING_STEPS.
 * A step is 1 ms here; on a Pixel 2 the whole drawing is 170 to 340 ms. */
#define LOADING_STEPS SYNC_MS
static int loading_began, loading_steps;
static bool loading_asks, loading_stopped;

static void drew_loading(const char *path, int w, int h, unsigned seq, const char *stage)
{
	(void)path; (void)w; (void)h; (void)seq; (void)stage;
	loading_began++;
	loading_steps = 0;
	loading_stopped = false;
	if (loading_asks) plat_resident_line("STEP");
	while (loading_steps < LOADING_STEPS) {
		if ((loading_stopped = plat_resident_load_over())) return;
		loading_steps++;
		usleep(1000);
	}
}

/* A game sent to a Diatom that answers with `error`, and what the launcher read: mode 0 waits
 * and takes the reason, 1 waits and leaves it, 2 only sends and takes, 3 waits once Diatom is
 * gone and a line sent to it has failed, 4 waits once Diatom is gone */
static int refused_by(const char *error, plat_start_error *e, bool *got, int mode)
{
	char path[64];
	struct sockaddr_un a;
	int listener, r;
	pid_t pid;
	plat_game_run run;

	snprintf(path, sizeof path, "/tmp/zyperos-resident-check-refusing-%d.sock", (int)getpid());
	unlink(path);
	listener = socket(AF_UNIX, SOCK_STREAM, 0);
	memset(&a, 0, sizeof a);
	a.sun_family = AF_UNIX;
	snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
	if (listener < 0 || bind(listener, (struct sockaddr *)&a, sizeof a) != 0 || listen(listener, 1) != 0) {
		printf("FAIL: no socket at %s\n", path);
		failures++;
		return -1;
	}
	if ((pid = fork()) == 0) fake_refusing(listener, error);
	close(listener);
	setenv("ZYPEROS_DIATOM_SOCKET", path, 1);
	memset(&run, 0, sizeof run);
	run.tag = "SNES";
	run.core = "/mnt/SDCARD/ZyperOS/cores/bsnes_libretro.so";
	run.rom = "/mnt/SDCARD/Roms/SNES/Game.sfc";
	if (want_rate) {
		run.tag = "N64";
		run.core = "/tmp/parallel_n64_libretro.so";
		run.rom = "/tmp/test.z64";
		if (!strcmp(want_rate, "original")) {
			run.option_key = "parallel-n64-framerate";
			run.option_value = "original";
		}
		plat_resident_opt("parallel-n64-pak1", "memory");
	}
	if (!plat_resident_send(&run)) { printf("FAIL: the game was not sent\n"); failures++; r = -1; }
	else {
		if (mode >= 3) {
			waitpid(pid, NULL, 0);
			pid = -1;
		}
		if (mode == 3) {
			plat_resident_quiet(true);
			plat_resident_quiet(false);
		}
		r = mode == 2 ? -2 : plat_resident_wait();
	}
	*got = mode == 1 ? false : plat_resident_start_error(e);
	if (pid > 0) {
		kill(pid, SIGTERM);
		waitpid(pid, NULL, 0);
	}
	unlink(path);
	return r;
}

/* A Diatom that takes 300 ms to answer, as a cold one does, and one that is
 * gone at once. Reaped by the system, not here: a child's end is not a zombie
 * that still counts as there (SIGCHLD ignored). */
static long slow_diatom(char *const argv[])
{
	pid_t pid = fork();

	if (pid == 0) {
		struct sockaddr_un a;
		int l = socket(AF_UNIX, SOCK_STREAM, 0);

		usleep(300 * 1000);
		memset(&a, 0, sizeof a);
		a.sun_family = AF_UNIX;
		snprintf(a.sun_path, sizeof a.sun_path, "%s", argv[2]);
		if (l < 0 || bind(l, (struct sockaddr *)&a, sizeof a) != 0 || listen(l, 1) != 0) _exit(1);
		fake_diatom(l);
	}
	return pid;
}

static long dying_diatom(char *const argv[])
{
	pid_t pid = fork();

	(void)argv;
	if (pid == 0) _exit(1);
	return pid;
}

/* plat_resident_start, and a game asked for right after a restart */
static void check_start(void)
{
	char root[64], elf[80], path[80], pidfile[80];
	const char *was_root = P_ROOT;
	unsigned t0, waited;
	FILE *f;

	snprintf(root, sizeof root, "/tmp/zyperos-resident-start-%d", (int)getpid());
	snprintf(elf, sizeof elf, "%s/diatom", root);
	snprintf(path, sizeof path, "%s/d.sock", root);
	snprintf(pidfile, sizeof pidfile, "%s/d.pid", root);
	mkdir(root, 0755);
	if ((f = fopen(elf, "w"))) fclose(f);
	chmod(elf, 0755);
	setenv("ZYPEROS_DIATOM_SOCKET", path, 1);
	setenv("ZYPEROS_DIATOM_PIDFILE", pidfile, 1);
	signal(SIGCHLD, SIG_IGN);
	P_ROOT = root;

	printf("a new Diatom started for a game:\n");
	new_diatom = slow_diatom;
	CHECK(plat_resident_start(), "one that takes 300 ms to answer is waited for");
	plat_resident_restart();
	CHECK(plat_resident_await(0, &waited) && waited >= 100,
	      "a game asked for right after a restart waits for it too, and starts no other");
	new_diatom = dying_diatom;
	t0 = plat_now_ms();
	CHECK(!plat_resident_start(), "one that is gone at once is not");
	new_diatom = NULL;
	CHECK(!plat_resident_start() && plat_now_ms() - t0 < 5000, "nor is one that could not start");

	signal(SIGCHLD, SIG_DFL);
	P_ROOT = was_root;
	unsetenv("ZYPEROS_DIATOM_PIDFILE");
	unlink(elf); unlink(path); unlink(pidfile); rmdir(root);
}

/* ---- the process in the pid file (src/diatompid.h) ------------------------ */

/* One process of a /proc of the check's own */
static void put_proc(const char *proc, long pid, const char *name, char state, long parent,
                     long long ticks, const char *cmd, size_t cmdlen)
{
	char path[160];
	FILE *f;

	snprintf(path, sizeof path, "%s/%ld", proc, pid);
	mkdir(path, 0755);
	snprintf(path, sizeof path, "%s/%ld/stat", proc, pid);
	if ((f = fopen(path, "w"))) {
		fprintf(f, "%ld (%s) %c %ld 5 5 0 -1 4194304 1 0 0 0 3 4 0 0 20 0 1 0 %lld 1 2 3\n",
		        pid, name, state, parent, ticks);
		fclose(f);
	}
	snprintf(path, sizeof path, "%s/%ld/cmdline", proc, pid);
	if ((f = fopen(path, "w"))) { fwrite(cmd, 1, cmdlen, f); fclose(f); }
}

#define SCRIPT 900
#define SH_CMD  "/bin/sh\0/mnt/SDCARD/ZyperOS/launch.sh"
#define DIA_CMD "/mnt/SDCARD/ZyperOS/diatom\0--socket\0/tmp/diatom.sock"
#define PUT(pid, name, state, parent, ms, cmd) \
	put_proc(proc, pid, name, state, parent, (100000 - (ms)) * hz / 1000, cmd, sizeof cmd)

static void check_pid_is(void)
{
	static const long there[] = { SCRIPT, 1907, 1908, 1909, 1910, 1911, 1912, 1913, 1914, 1915, 1 };
	static const char *const files[] = { "stat", "cmdline" };
	const long long hz = sysconf(_SC_CLK_TCK);
	char proc[64], path[160];
	unsigned age = 0, i, j;
	FILE *f;

	snprintf(proc, sizeof proc, "/tmp/zyperos-resident-proc-%d", (int)getpid());
	mkdir(proc, 0755);
	snprintf(path, sizeof path, "%s/uptime", proc);
	if ((f = fopen(path, "w"))) { fprintf(f, "100.00 350.12\n"); fclose(f); }
	PUT(1, "init", 'S', 0, 100000, "init");
	PUT(SCRIPT, "launch.sh", 'S', 1, 90000, SH_CMD);
	PUT(1907, "diatom", 'S', SCRIPT, 2500, DIA_CMD);
	PUT(1908, "launch.sh", 'D', SCRIPT, 400, SH_CMD);
	PUT(1909, "launch.sh", 'S', 77, 400, SH_CMD);
	PUT(1910, "sleep", 'S', SCRIPT, 400, "sleep\0" "8");
	PUT(1911, "launch.sh", 'Z', SCRIPT, 400, "");
	PUT(1912, "init", 'S', 1, 400, "init");
	PUT(1913, "Web (a) b", 'S', SCRIPT, 400, "web");
	put_proc(proc, 1914, "diatom", 'D', SCRIPT, (100000 - 400) * hz / 1000, "", 0);
	put_proc(proc, 1915, "diatom", 'Z', SCRIPT, (100000 - 400) * hz / 1000, "", 0);

	printf("the process in the pid file:\n");
	CHECK(diatom_pid_is(proc, 1907, SCRIPT, &age), "a Diatom");
	CHECK(age >= 2480 && age <= 2520, "and its age, from its fork");
	CHECK(diatom_pid_is(proc, 1907, 1, NULL), "whoever started it");
	CHECK(diatom_pid_is(proc, 1908, SCRIPT, &age),
	      "one launch.sh has just started, still a copy of launch.sh until its file is read");
	CHECK(age >= 380 && age <= 420, "and its age");
	CHECK(diatom_pid_is(proc, 1914, SCRIPT, NULL), "and in its exec, named diatom, its command line not there yet");
	CHECK(!diatom_pid_is(proc, 1915, SCRIPT, NULL), "not one that has ended");
	CHECK(!diatom_pid_is(proc, 1909, SCRIPT, &age) && age == UINT_MAX,
	      "not another launch.sh's child: a number some other process has by now");
	CHECK(!diatom_pid_is(proc, 1910, SCRIPT, NULL), "nor a child of launch.sh's that is a program of its own");
	CHECK(!diatom_pid_is(proc, 1911, SCRIPT, NULL), "nor a copy that has ended");
	CHECK(!diatom_pid_is(proc, SCRIPT, SCRIPT, NULL), "nor launch.sh itself");
	CHECK(!diatom_pid_is(proc, 1912, 1, NULL), "nor anything for a launcher whose launch.sh is gone (init its parent)");
	CHECK(!diatom_pid_is(proc, 1913, SCRIPT, NULL), "nor one whose name has spaces and brackets");
	CHECK(!diatom_pid_is(proc, 1999, SCRIPT, NULL) && !diatom_pid_is(proc, 0, SCRIPT, NULL) &&
	      !diatom_pid_is(proc, -1, SCRIPT, NULL), "nor a process that is gone, or no number");
	unlink(path);
	CHECK(diatom_pid_is(proc, 1908, SCRIPT, &age) && age == UINT_MAX, "with no clock to read: there, its age not known");

	for (i = 0; i < sizeof there / sizeof *there; i++) {
		for (j = 0; j < 2; j++) {
			snprintf(path, sizeof path, "%s/%ld/%s", proc, there[i], files[j]);
			unlink(path);
		}
		snprintf(path, sizeof path, "%s/%ld", proc, there[i]);
		rmdir(path);
	}
	rmdir(proc);
}

#ifdef __linux__
/* launch.sh's Diatom, for real: this check is launch.sh, its first child the
 * Diatom, a copy of the check for `exec_ms` and then a program named diatom
 * (this one again, --fake-diatom), and its second the launcher. What an exec
 * that waits for the card does to the process list is just that: the copy
 * stays, under the script's name. */
static void named_diatom(const char *sock)
{
	struct sockaddr_un a;
	char buf[256];
	int c, l = socket(AF_UNIX, SOCK_STREAM, 0);

	memset(&a, 0, sizeof a);
	a.sun_family = AF_UNIX;
	snprintf(a.sun_path, sizeof a.sun_path, "%s", sock);
	if (l < 0 || bind(l, (struct sockaddr *)&a, sizeof a) != 0 || listen(l, 1) != 0) _exit(1);
	while ((c = accept(l, NULL, NULL)) >= 0) {
		if (write(c, "READY\tproto=14\tstate=idle\n", 26) != 26) _exit(1);
		while (read(c, buf, sizeof buf) > 0) { }
		close(c);
	}
	_exit(1);
}

static int others_started;
static long count_start(char *const argv[]) { others_started++; return slow_diatom(argv); }

static pid_t copy_then_diatom(const char *elf, const char *sock, unsigned exec_ms)
{
	pid_t pid = fork();

	if (pid == 0) {
		usleep(exec_ms * 1000);
		execl(elf, elf, "--fake-diatom", sock, (char *)NULL);
		_exit(127);
	}
	return pid;
}

/* The launcher's half: `restart` ends whatever is there and starts another;
 * else a game asks for the resident, as game_resident does. Its exit code:
 * bit 0 answered, bit 1 another was started, bit 2 within 1.5 s */
static int as_launcher(bool restart)
{
	int st = 0;
	pid_t pid;

	fflush(stdout);
	if ((pid = fork()) == 0) {
		unsigned waited = 0, t0 = plat_now_ms();
		bool up;

		signal(SIGCHLD, SIG_IGN);
		new_diatom = count_start;
		up = restart ? plat_resident_start() : plat_resident_await(1000, &waited);
		_exit((up ? 1 : 0) | (others_started ? 2 : 0) | (plat_now_ms() - t0 < 1500 ? 4 : 0));
	}
	waitpid(pid, &st, 0);
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

static bool is_there(pid_t pid) { return waitpid(pid, NULL, WNOHANG) == 0; }
static void end(pid_t pid) { kill(pid, SIGKILL); waitpid(pid, NULL, 0); }

static void check_one_diatom(void)
{
	char root[64], elf[80], sock[80], pidfile[80], self[256];
	const char *was_root = P_ROOT;
	ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
	pid_t pid;
	int r;

	snprintf(root, sizeof root, "/tmp/zyperos-resident-one-%d", (int)getpid());
	snprintf(elf, sizeof elf, "%s/diatom", root);
	snprintf(sock, sizeof sock, "%s/d.sock", root);
	snprintf(pidfile, sizeof pidfile, "%s/d.pid", root);
	self[n > 0 ? n : 0] = '\0';
	mkdir(root, 0755);
	if (symlink(self, elf) != 0) { printf("  FAIL no %s\n", elf); failures++; return; }
	setenv("ZYPEROS_DIATOM_SOCKET", sock, 1);
	setenv("ZYPEROS_DIATOM_PIDFILE", pidfile, 1);
	P_ROOT = root;

	printf("a game right after launch.sh started Diatom, on a card that is slow to read it:\n");
	pid = copy_then_diatom(elf, sock, 2000);
	plat_resident_note_pid(pid);
	r = as_launcher(false);
	CHECK((r & 1) && !(r & 2), "the one that is on its way is waited for");
	CHECK(is_there(pid), "and is still there");
	end(pid);
	unlink(sock);

	printf("a restart in that moment (MENU > Language, a game it refused):\n");
	pid = copy_then_diatom(elf, sock, 60000);
	plat_resident_note_pid(pid);
	r = as_launcher(true);
	CHECK((r & 3) == 3, "another is started, and answers");
	CHECK(!is_there(pid), "and the first has ended: never two");
	unlink(sock);

	printf("a pid file that names another process by now:\n");
	if ((pid = fork()) == 0) { execlp("sleep", "sleep", "60", (char *)NULL); _exit(127); }
	usleep(300 * 1000);
	plat_resident_note_pid(pid);
	r = as_launcher(false);
	CHECK(!(r & 1) && (r & 4), "a game does not wait for it");
	r = as_launcher(true);
	CHECK((r & 3) == 3 && is_there(pid), "and a restart leaves it alone");
	end(pid);

	P_ROOT = was_root;
	unsetenv("ZYPEROS_DIATOM_PIDFILE");
	unlink(elf); unlink(sock); unlink(pidfile); rmdir(root);
}
#endif

int main(int argc, char **argv)
{
	char path[64], out[256];
	struct sockaddr_un a;
	int listener;
	pid_t pid;
	unsigned t0;

#ifdef __linux__
	if (argc == 3 && !strcmp(argv[1], "--fake-diatom")) named_diatom(argv[2]);
#endif
	(void)argc; (void)argv;
	snprintf(path, sizeof path, "/tmp/zyperos-resident-check-%d.sock", (int)getpid());
	unlink(path);
	listener = socket(AF_UNIX, SOCK_STREAM, 0);
	memset(&a, 0, sizeof a);
	a.sun_family = AF_UNIX;
	snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
	if (listener < 0 || bind(listener, (struct sockaddr *)&a, sizeof a) != 0 || listen(listener, 1) != 0) {
		printf("FAIL: no socket at %s\n", path);
		return 1;
	}
	if ((pid = fork()) == 0) fake_diatom(listener);
	close(listener);
	setenv("ZYPEROS_DIATOM_SOCKET", path, 1);

	printf("Diatom's answer to SETPLAYER2, read while paused:\n");
	CHECK(plat_resident_line("SETPLAYER2\ton=1\tbuttons=0x01FD\tplayers=2"), "the line goes");
	CHECK(plat_resident_sync_line("PLAYER2\t", out, sizeof out, SYNC_MS) &&
	      !strcmp(out, "PLAYER2\ton=1\tbuttons=0x01FD\tplayers=2"), "the answer is the line asked for");
	CHECK(!strcmp(plat_resident_last_preview(), "/tmp/resident-check.png"),
	      "and the picture on the way is noted, as the other readers note it");
	CHECK(plat_resident_refused(out, sizeof out) && !strcmp(out, "/tmp/Game One.auto.state"),
	      "and a resume the core refused, on the way, is kept for the launcher");
	CHECK(!plat_resident_refused(out, sizeof out), "  ...given once");
	CHECK(plat_resident_shown() && !plat_resident_shown(),
	      "and the game's first frame on the panel (SHOWN), once too");

	printf("a game that ended before the answer:\n");
	CHECK(plat_resident_line("SETPLAYER2\ton=1\tbuttons=0x01FD\tplayers=2"), "the line goes");
	t0 = plat_now_ms();
	CHECK(!plat_resident_sync_line("PLAYER2\t", out, sizeof out, SYNC_MS), "no answer is taken past its EXIT");
	/* Against the time it was given, not the time it should take: a reader
	 * that waits it out takes all 30 s, one that stops at the EXIT takes the
	 * time of a line on a socket, and no load closes that gap. It was under
	 * 500 ms of 1000 (2026-11-24). */
	CHECK(plat_now_ms() - t0 < SYNC_MS / 2, "and it does not wait out its time for one");
	CHECK(plat_resident_wait() == RES_EXIT, "the EXIT is left for the wait loop, which ends the game");
	CHECK(plat_resident_left_none(), "and it says that the game left no state (state=none)");

	printf("nothing at all:\n");
	CHECK(plat_resident_line("SETPLAYER2\ton=0"), "the line goes");
	t0 = plat_now_ms();
	CHECK(!plat_resident_sync_line("PLAYER2\t", out, sizeof out, 150), "no answer");
	CHECK(plat_now_ms() - t0 >= 140, "after the time it was given");

	printf("the Controls tab's SETSTICK, and R2's turn in the game:\n");
	plat_resident_on_stick(heard_stick);
	CHECK(plat_resident_set_stick("toggle-stick"), "the line goes");
	CHECK(plat_resident_line("RESUME"), "and RESUME");
	CHECK(plat_resident_wait() == RES_PAUSED, "the game is paused again");
	CHECK(stick_calls == 1 && !stick_last,
	      "the answer reached no callback (no pop-up); R2's turn back did");
	CHECK(!plat_resident_shown(), "a SHOWN from before the pause says nothing of the panel after it");
	plat_resident_on_quick(heard_refused);
	CHECK(plat_resident_set_stick("toggle"), "SETSTICK again");
	/* Its answer before the line waited for, so the reader has read past it
	 * when it returns: a wait of 200 ms for a line never sent left it
	 * unread when the fake Diatom answered later than that, on a loaded Mac
	 * (2026-11-24), and the wait loop then heard it as R2's turn */
	CHECK(plat_resident_sync_line("NOPE\t", out, sizeof out, SYNC_MS) && !strcmp(out, "NOPE\tthere"),
	      "a paused reader takes its answer on the way to the line it waits for");
	CHECK(plat_resident_line("RESUME"), "RESUME");
	CHECK(plat_resident_wait() == RES_PAUSED, "paused again");
	CHECK(stick_calls == 2 && stick_last, "and still R2's turn alone is heard");
	CHECK(refused_calls == 1 && !strcmp(refused_said, "/tmp/Game Two.auto.state"),
	      "a REFUSED in the game is said over it, once");
	CHECK(plat_resident_refused(out, sizeof out) && !strcmp(out, "/tmp/Game Two.auto.state"),
	      "and kept by the wait loop too, never taken as a line");
	plat_resident_on_quick(NULL);
	plat_resident_on_stick(NULL);

	printf("a game whose emulator crashed on the way out:\n");
	CHECK(plat_resident_line("RESUME"), "RESUME");
	CHECK(plat_resident_wait() == RES_EXIT, "its EXIT ends the game");
	CHECK(plat_resident_crashed(), "and says it crashed");
	CHECK(!plat_resident_ready(),
	      "its socket, still open, is not a resident that answers (respawn_resident starts one)");

	kill(pid, SIGTERM);
	waitpid(pid, NULL, 0);
	unlink(path);

	/* MP4's music behind a running game: each step of the game's volume
	 * boost reaches MP4 as its line is read, not at the pause or the end;
	 * a line from before Diatom took the launcher's cells never does */
	printf("MP4 behind a running game, its volume boost:\n");
	snprintf(path, sizeof path, "/tmp/zyperos-resident-check-game-%d.sock", (int)getpid());
	unlink(path);
	listener = socket(AF_UNIX, SOCK_STREAM, 0);
	memset(&a, 0, sizeof a);
	a.sun_family = AF_UNIX;
	snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
	if (listener < 0 || bind(listener, (struct sockaddr *)&a, sizeof a) != 0 || listen(listener, 1) != 0) {
		printf("FAIL: no socket at %s\n", path);
		return 1;
	}
	if ((pid = fork()) == 0) fake_game(listener);
	close(listener);
	setenv("ZYPEROS_DIATOM_SOCKET", path, 1);
	{
		static const int first[] = { 0, 1, 2, 1, 0, 1 }, second[] = { 3, 4 };

		kept_vol_boost = 0;
		n_game_boosts = 0;
		boosts_at_take = -1;
		CHECK(plat_resident_ready(), "the resident is there");
		/* The lid's save flush: FLUSH sent, FLUSHED taken, and nothing of
		 * the game's own lines disturbed */
		CHECK(plat_resident_flush(500), "the lid's save flush is answered");
		CHECK(plat_resident_line("RESUME"), "RESUME");
		CHECK(plat_resident_wait() == RES_PAUSED, "the game plays, then MENU pauses it");
		CHECK(boosts_were(first, 6),
		      "MP4 told each step as it came: 0, then the hold's 1, a press's 2, VOL- to 1 and 0, three presses' 1");
		CHECK(boosts_at_take == 6, "  ...every one before the pause took the levels back");
		CHECK(kept_vol_boost == 1, "and the pause hands the launcher the game's cells");

		kept_vol_boost = 3;          /* the menu's VOL+ filled two more */
		n_game_boosts = 0;
		boosts_at_take = -1;
		CHECK(plat_resident_line("RESUME"), "RESUME after the menu");
		CHECK(plat_resident_wait() == RES_EXIT, "the game plays on and ends");
		CHECK(boosts_were(second, 2),
		      "the first frame's line from before SETLEVEL (1) is never told; SETLEVEL's 3 and a press's 4 are");
		CHECK(boosts_at_take == 2 && kept_vol_boost == 4, "  ...before the end hands the 4 back");
		bluetooth = true;
		n_game_boosts = 0;
		CHECK(plat_resident_set_volume(3, 21, 0) && plat_resident_line("PAUSE") &&
		      plat_resident_wait() == RES_PAUSED && bluetooth_level == 4 &&
		      !kept_vol_boost && n_game_boosts == 1,
		      "only the headset's requested rung and cells survive the previous game's replies");
		bluetooth = false;
		n_game_boosts = 0;
		CHECK(plat_resident_set_volume(7, 21, 0) && plat_resident_line("PAUSE") &&
		      plat_resident_wait() == RES_PAUSED && !kept_vol_boost &&
		      n_game_boosts == 1 && game_boosts[0] == 0,
		      "leaving Bluetooth rejects twenty old headset steps before the codec reply");
	}
	/* The Screenshot hotkey (DESIGN.md 11.61): the launcher hears each shot
	 * as Diatom takes it, for its shutter, and again when its file is said */
	printf("two screenshots in a running game:\n");
	plat_resident_on_hotkey(heard_hotkey);
	CHECK(plat_resident_line("RESUME"), "RESUME");
	CHECK(plat_resident_wait() == RES_PAUSED, "the game plays, then MENU pauses it");
	CHECK(!strcmp(hotkeys_heard, "shot:taken shot:file shot:taken"),
	      "each shot is heard as it is taken (its shutter, once), and the first again as its file is said");
	if (strcmp(hotkeys_heard, "shot:taken shot:file shot:taken")) printf("         heard: %s\n", hotkeys_heard);
	plat_resident_on_hotkey(NULL);
	printf("the game's own save, which the card did not take:\n");
	plat_resident_on_quick(heard_quick);
	CHECK(plat_resident_line("RESUME") && plat_resident_wait() == RES_PAUSED, "the game goes on, then MENU pauses it");
	CHECK(!strcmp(quick_heard, "srm:/tmp/Saves/GB/Game One.srm state:/tmp/Game One.2.state "
	                           "lost:/tmp/Saves/GB/Game One.srm lost:/tmp/Game One.auto.state"),
	      "heard as it is in play and as the game ends, apart from a slot's, and the state it leaves");
	if (!quick_heard[0]) printf("         heard nothing\n");
	plat_resident_on_quick(NULL);
	/* What a pause is for decides what the launcher opens over it
	 * (launch_screen.c): "linklost" read as "linklos" opened the in-game
	 * menu on a pulled cable, not the Link Lost question (DESIGN.md 11.72) */
	printf("what each pause is for, read whole:\n");
	for (size_t i = 0; i < sizeof PAUSE_FOR / sizeof PAUSE_FOR[0]; i++) {
		char what[64];

		snprintf(what, sizeof what, "PAUSED for=%s%s", PAUSE_FOR[i][0] ? PAUSE_FOR[i] : "(longer)",
		         PAUSE_FOR[i][0] ? "" : ": MENU's, never cut short");
		CHECK(plat_resident_line("RESUME") && plat_resident_wait() == RES_PAUSED &&
		      !strcmp(plat_resident_paused_for(), PAUSE_FOR[i]), what);
		if (strcmp(plat_resident_paused_for(), PAUSE_FOR[i]))
			printf("         read: \"%s\"\n", plat_resident_paused_for());
	}
	/* The presses the menu over it opens with begin there (plat_input_open);
	 * with no time said none does, and never at an earlier pause's */
	printf("when each pause's MENU was let go:\n");
	CHECK(plat_resident_line("RESUME") && plat_resident_wait() == RES_PAUSED && pause_from == 172800123456u,
	      "PAUSED up= is the time it says, whole");
	CHECK(plat_resident_line("RESUME") && plat_resident_wait() == RES_PAUSED && pause_from == 0,
	      "PAUSED with none is 0, not the last one's");
	/* The lid shut over the game: the launcher's own PAUSE, whose PAUSED names
	 * no reason; the save and the state, each answered, the level said on the
	 * way kept for the next wait; and a state that could not be written said */
	plat_resident_on_tick(lid_shuts);
	g_lid_asked = 0;
	CHECK(plat_resident_line("RESUME") && plat_resident_wait() == RES_PAUSED &&
	      !strcmp(plat_resident_paused_for(), "lid"), "the lid's pause is read as the lid's");
	CHECK(g_lid_asked == 1, "  ...asked once, not at every tick");
	n_game_boosts = 0;
	CHECK(plat_resident_save("/tmp/lid.state", 2000), "the paused game's state is written, a level said before it");
	CHECK(!plat_resident_save("/tmp/full.state", 2000), "a state that cannot be written is no success");
	CHECK(plat_resident_flush(2000), "and the save after both is still answered");
	CHECK(!plat_resident_save("", 2000), "no path: nothing asked");
	plat_resident_on_tick(NULL);
	kill(pid, SIGTERM);
	waitpid(pid, NULL, 0);
	unlink(path);

	/* POWER in a game, and a card that is slow to take its state: a state
	 * of 18 MB can take a slow card 10 s, and Diatom is not ended while it
	 * says that it writes. One that hangs is, 5 s after STOP, or after the
	 * last it wrote */
	printf("POWER in a game, on a card that is slow to take its state:\n");
	{
		int r = way_out(true, true, 12);

		CHECK(r == RES_EXIT && way_at == 'g',
		      "Diatom writes for 12 s and is let finish: its EXIT ends the game");
		r = way_out(false, false, 0);
		CHECK(r == RES_DEAD && way_passes >= 5 && way_passes <= 6, "one that hangs and says nothing is ended after 5 s, as ever");
		r = way_out(true, false, 12);
		CHECK(r == RES_DEAD && way_at == 'd' && way_passes >= 5 && way_passes <= 6,
		      "one that hangs once it has written is ended 5 s after that");
		r = way_out(true, true, 0);
		CHECK(r == RES_DEAD && way_at == 'w' && way_passes >= 30 && way_passes <= 31,
		      "and one that says it writes and never ends is ended after 30 s");
	}

	{
		plat_start_error e;
		bool got;
		want_rate = "original";
		CHECK(refused_by("RUNNING\nEXIT\treason=user\n", &e, &got, 0) == RES_EXIT,
		      "N64: game timing wins and the Controller Pak arrives before RUN");
		want_rate = "fullspeed";
		CHECK(refused_by("RUNNING\nEXIT\treason=user\n", &e, &got, 0) == RES_EXIT,
		      "N64: next game keeps the shelf timing and its Pak");
		want_rate = NULL;
	}

	/* A core that would not load: Diatom's ERROR before RUNNING says why, and
	 * the launcher keeps it for the shelf (src/startfail.h) instead of falling
	 * back to a second Diatom that fails the same way */
	printf("a game whose core would not load:\n");
	{
		plat_start_error e;
		bool got;
		int r;

		memset(&e, 0, sizeof e);
		r = refused_by("ERROR\tcode=core_load\tmsg=/mnt/SDCARD/ZyperOS/cores/bsnes_libretro.so\twhy=library"
		               "\tname=libfoo.so.2\tversion=\n", &e, &got, 0);
		CHECK(r == RES_DEAD, "the game never started: the wait says dead");
		CHECK(got, "and the reason is there to take");
		CHECK(!strcmp(e.code, "core_load") && !strcmp(e.why, "library") && !strcmp(e.name, "libfoo.so.2") &&
		      !strcmp(e.core, "/mnt/SDCARD/ZyperOS/cores/bsnes_libretro.so") && e.version[0] == '\0',
		      "why, the library and the core's path, read from the line");
		{
			plat_start_error again;

			CHECK(!plat_resident_start_error(&again), "taken once");
		}
		memset(&e, 0, sizeof e);
		r = refused_by("ERROR\tcode=core_load\tmsg=/c/x_libretro.so\twhy=version\tname=libstdc++.so.6"
		               "\tversion=GLIBCXX_3.4.30\n", &e, &got, 0);
		CHECK(r == RES_DEAD && got && !strcmp(e.why, "version") && !strcmp(e.name, "libstdc++.so.6") &&
		      !strcmp(e.version, "GLIBCXX_3.4.30"), "a library too old: its file and the version");
		memset(&e, 0, sizeof e);
		r = refused_by("ERROR\tcode=core_missing\tmsg=no core given\n", &e, &got, 0);
		CHECK(r == RES_DEAD && !got, "another refusal is the log's: nothing to take");
		r = refused_by("ERROR\tcode=rom_unreadable\tmsg=core refused the rom\n", &e, &got, 0);
		CHECK(r == RES_DEAD && got && !strcmp(e.code, "rom_unreadable") && e.why[0] == '\0',
		      "a game its core refused: there to take, no why (the launcher looks for firmware)");
		r = refused_by("ERROR\tcode=rom_unreadable\tmsg=the zip is damaged\twhy=damaged\n", &e, &got, 0);
		CHECK(r == RES_DEAD && got && !strcmp(e.code, "rom_unreadable") && !strcmp(e.why, "damaged"),
		      "a game whose zip is damaged: there to take");
		r = refused_by("ERROR\tcode=core_load\tmsg=/c/y_libretro.so\twhy=machine\tname=\tversion=\n", &e, &got, 0);
		CHECK(r == RES_DEAD && got && !strcmp(e.why, "machine") && e.name[0] == '\0', "another machine: no name");
		/* A crash while a game's Vulkan start was not proven: its next starts
		 * draw with OpenGL ES (src/vkstart.h) */
		r = refused_by("ERROR\tcode=crash\tmsg=SIGSEGV\tdraw=vulkan\n", &e, &got, 0);
		CHECK(r == RES_DEAD && plat_resident_vulkan_crashed(), "a crash in a Vulkan start is told as one");
		r = refused_by("ERROR\tcode=crash\tmsg=SIGSEGV\n", &e, &got, 0);
		CHECK(r == RES_DEAD && !plat_resident_vulkan_crashed(), "any other crash is not, nor the last game's kept");
		r = refused_by("EXIT\treason=crash\tsignal=SIGSEGV\tdraw=vulkan\n", &e, &got, 0);
		CHECK(r == RES_EXIT && plat_resident_crashed() && plat_resident_vulkan_crashed(),
		      "nor is a crash after RUNNING, before the core's first frame, missed");
		/* a game sent again forgets what was not taken */
		r = refused_by("ERROR\tcode=core_load\tmsg=/c/z_libretro.so\twhy=other\tname=\tversion=\n", &e, &got, 1);
		CHECK(r == RES_DEAD, "a refusal, left untaken");
		r = refused_by("", &e, &got, 2);
		CHECK(!got, "a new game starts with nothing left over from the last");
		CHECK(!strcmp(plat_resident_error(), ""), "and no refusal's code");
	}

	/* An ERROR that answers another line is no refusal: the wait goes on to
	 * what comes next, here the core's own */
	{
		plat_start_error e;
		bool got;
		int r = refused_by("ERROR\tcode=bad_pop\tmsg=/x/move.wav\nERROR\tcode=bad_option\tmsg=y\n"
		                   "ERROR\tcode=core_missing\tmsg=no core given\n", &e, &got, 0);

		CHECK(r == RES_DEAD && !strcmp(plat_resident_error(), "core_missing"),
		      "a bad menu sound and a bad option before RUNNING: not what ends the start");
	}

	/* A core that dies as its game loads: Diatom's last line, then its end
	 * of the socket closed. The launcher still sends the levels then, and
	 * draws the loading picture: a send that failed, and the end of the
	 * file seen by plat_resident_load_over, threw away the line that said
	 * why, so the shelf never asked about the player's core settings. */
	printf("a core that dies as its game loads:\n");
	{
		plat_start_error e;
		bool got;
		int r;

		r = refused_by("ERROR\tcode=crash\tmsg=SIGSEGV\n", &e, &got, 0);
		CHECK(r == RES_DEAD && !plat_resident_ready(),
		      "its connection is let go while it still ends, so a new Diatom is started");
		refusing_dies = true;
		r = refused_by("ERROR\tcode=crash\tmsg=SIGSEGV\n", &e, &got, 3);
		CHECK(r == RES_DEAD && !strcmp(plat_resident_error(), "crash"),
		      "its last line is read after a send to it failed");
		r = refused_by("RUNNING\nEXIT\treason=crash\tsignal=SIGSEGV\n", &e, &got, 3);
		CHECK(r == RES_EXIT && plat_resident_started() && plat_resident_crashed(),
		      "a game that ran and died is over, not one that never started");
		plat_resident_on_loading(drew_loading);
		r = refused_by("LOADING\tpath=/tmp/loading.dtld\tw=640\th=480\tseq=9\tstage=load\n"
		               "ERROR\tcode=crash\tmsg=SIGSEGV\n", &e, &got, 4);
		plat_resident_on_loading(NULL);
		CHECK(r == RES_DEAD && !strcmp(plat_resident_error(), "crash"),
		      "and after the loading picture saw the socket's end");
		refusing_dies = false;
	}

	/* A launcher and a Diatom of two versions, as a folder whose copy was
	 * cut short has: a recording's hold ends with the game either way */
	printf("the game's first frame, from a Diatom that says it and one that does not:\n");
	{
		plat_start_error e;
		bool got;

		refused_by("RUNNING\nEXIT\treason=user\n", &e, &got, 0);
		CHECK(plat_resident_shown(), "one from before SHOWN: its RUNNING is taken for it");
		refused_by("ERROR\tcode=core_missing\tmsg=no core given\n", &e, &got, 0);
		CHECK(!plat_resident_shown(), "  ...and a game that never ran showed nothing");
		refusing_ready = "READY\tproto=14\tstate=idle\tshown=1\n";
		refused_by("RUNNING\nEXIT\treason=user\n", &e, &got, 0);
		CHECK(!plat_resident_shown(), "one that says shown=1: RUNNING alone is not its first frame");
		CHECK(!plat_resident_begins(), "and one that does not say begins=1 is not asked to begin a recording");
		refused_by("RUNNING\nSHOWN\nEXIT\treason=user\n", &e, &got, 0);
		CHECK(plat_resident_shown(), "  ...its SHOWN is");
		refusing_ready = "READY\tproto=14\tstate=idle\tshown=1\tbegins=1\n";
		refused_by("RUNNING\nEXIT\treason=user\n", &e, &got, 0);
		CHECK(plat_resident_begins(), "one that says begins=1 is");
		refusing_ready = "READY\tproto=14\tstate=idle\n";
	}

	/* A load that failed after its LOADING (src/loadstate.h): the ERROR ends
	 * the drawing of its picture as a RUNNING does, at once, nothing drawn
	 * for a game that never started. It was drawn in full first, 170 to 340
	 * ms on a Pixel 2, as plat_resident_load_over looked for RUNNING and
	 * EXIT alone. */
	printf("a start whose load failed after it asked for its picture:\n");
	{
		plat_start_error e;
		bool got;
		int r;

		plat_resident_on_loading(drew_loading);
		loading_began = 0;
		loading_asks = false;
		r = refused_by("LOADING\tpath=/tmp/loading.dtld\tw=640\th=480\tseq=7\tstage=load\n"
		               "ERROR\tcode=core_load\tmsg=/c/x_libretro.so\twhy=library\tname=libfoo.so.2\tversion=\n",
		               &e, &got, 0);
		CHECK(r == RES_DEAD && got && !strcmp(e.why, "library"), "the game never started, and why is kept");
		CHECK(loading_began == 0, "LOADING, its ERROR behind it: the picture is not begun (none made)");

		/* The ERROR comes while it draws: the fake says it to the line the
		 * drawing sends, so it comes after the drawing began */
		loading_began = 0;
		loading_asks = true;
		refusing_later = "ERROR\tcode=core_load\tmsg=/c/x_libretro.so\twhy=library\tname=\tversion=\n";
		r = refused_by("LOADING\tpath=/tmp/loading.dtld\tw=640\th=480\tseq=8\tstage=load\n", &e, &got, 0);
		refusing_later = "";
		loading_asks = false;
		CHECK(loading_began == 1, "LOADING alone: the picture is begun");
		CHECK(loading_stopped && loading_steps < LOADING_STEPS,
		      "an ERROR while it draws stops it at its next step, not at its end");
		if (!loading_stopped) printf("         it took all %d steps\n", loading_steps);
		CHECK(r == RES_DEAD, "and the wait loop still reads the ERROR: the game never started");
		plat_resident_on_loading(NULL);
	}

	/* Core Settings' list (src/coreopts_page.c): the last option's
	 * OPTMORE lines are waited for and handed over with the rest */
	printf("a core's options, a long list carried on:\n");
	snprintf(path, sizeof path, "/tmp/zyperos-resident-check-opts-%d.sock", (int)getpid());
	unlink(path);
	listener = socket(AF_UNIX, SOCK_STREAM, 0);
	memset(&a, 0, sizeof a);
	a.sun_family = AF_UNIX;
	snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
	if (listener < 0 || bind(listener, (struct sockaddr *)&a, sizeof a) != 0 || listen(listener, 1) != 0) {
		printf("FAIL: no socket at %s\n", path);
		return 1;
	}
	if ((pid = fork()) == 0) fake_options(listener);
	close(listener);
	setenv("ZYPEROS_DIATOM_SOCKET", path, 1);
	CHECK(plat_resident_options(option_line, NULL, SYNC_MS) && options_lines == 4,
	      "both OPTION lines and the two OPTMORE lines after the last, which came later");
	CHECK(strstr(options_got, "OPTMORE\tkey=gambatte_gb_palette_twb64_1\tvalues=TWB64 100 - Precure Marble Raspberry\n") != NULL,
	      "  ...the last one too");
	CHECK(plat_resident_sync_line("NOPE\t", out, sizeof out, SYNC_MS) && !strcmp(out, "NOPE\tthere"),
	      "and the next answer is the next line, none of the list's left behind");
	kill(pid, SIGTERM);
	waitpid(pid, NULL, 0);
	unlink(path);

	/* The pid file a resident the launcher started again goes in, where
	 * launch.sh looks before it starts one of its own */
	printf("The pid file, for a resident started again:\n");
	{
		char pf[96], tmp[112], got[32] = "";
		FILE *f;

		CHECK(!strcmp((unsetenv("ZYPEROS_DIATOM_PIDFILE"), plat_resident_pidfile()), "/tmp/diatom.pid"),
		      "launch.sh's own file, /tmp/diatom.pid, unless a check names another");
		snprintf(pf, sizeof pf, "/tmp/zyperos-resident-check-%d.pid", (int)getpid());
		snprintf(tmp, sizeof tmp, "%s.new", pf);
		setenv("ZYPEROS_DIATOM_PIDFILE", pf, 1);
		if ((f = fopen(pf, "w"))) { fputs("853\n", f); fclose(f); }   /* the one that crashed */
		CHECK(plat_resident_note_pid(1907), "the new pid written");
		if ((f = fopen(pf, "r"))) { if (!fgets(got, sizeof got, f)) got[0] = '\0'; fclose(f); }
		CHECK(!strcmp(got, "1907\n"), "  ...over the crashed one's, as launch.sh writes its own (\"1907\\n\")");
		CHECK(access(tmp, F_OK) != 0, "  ...through a file renamed over it, none left behind");
		CHECK(!plat_resident_note_pid(0) && !plat_resident_note_pid(-1), "no pid, nothing written");
		if ((f = fopen(pf, "r"))) { if (!fgets(got, sizeof got, f)) got[0] = '\0'; fclose(f); }
		CHECK(!strcmp(got, "1907\n"), "  ...the file as it was");
		setenv("ZYPEROS_DIATOM_PIDFILE", "/nonexistent-dir/diatom.pid", 1);
		CHECK(!plat_resident_note_pid(1907), "a folder that is not there: false, for the log to say");
		unsetenv("ZYPEROS_DIATOM_PIDFILE");
		unlink(pf);
	}

	check_start();
	check_pid_is();
#ifdef __linux__
	check_one_diatom();
#else
	printf("  skipped: launch.sh's own Diatom in the process list, its /proc is Linux's\n");
#endif

	if (failures) { printf("%d resident check(s) failed\n", failures); return 1; }
	printf("ok: the resident's answers\n");
	return 0;
}
