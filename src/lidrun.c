/* SPDX-License-Identifier: GPL-3.0-only */
/* See lidrun.h, and lid.h for what a shut lid does. */
#include "lidrun.h"

#include "bgm.h"
#include "db.h"
#include "device/profile.h"
#include "lid.h"
#include "link.h"
#include "link_screen.h"
#include "menukeys_screen.h"
#include "platform.h"
#include "stats.h"
#include "usblink.h"
#include "wdog.h"
#include "zyperdraw.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A game asked to pause that has not in this long is asleep as it is */
#define LID_PAUSE_MS 5000u

static dev_lid     g_mode;
static const char *g_fake;            /* ZYPEROS_LID_FAKE's folder */
static lid_state   g_lid;
static bool      (*g_save)(void *ctx);
static void       *g_save_ctx;
static bool        g_held;            /* game_lid has the game */
static bool        g_asked;           /* the running game was asked to pause */
static unsigned    g_asked_at;
static bool        g_loose;           /* shut over a game that did not pause */
static bool        g_unsaved;         /* ...and nothing of it saved yet */
static bool        g_unproven;        /* the game's save or its state not on the card */
static bool        g_kept;            /* ...asked once more, and still not: not off yet */
static unsigned    g_off_s;           /* the profile's lid_off_s */
static bool        g_resting;         /* shut with nothing to do, since g_rest_at */
static unsigned    g_rest_at;         /* lid_clock_s */
static bool        g_stay_up;         /* lid_stay_up */
static unsigned    g_away_at;         /* the shut time told to stats_away up to here */

void lid_on_save(bool (*save)(void *ctx), void *ctx)
{
	g_save = save;
	g_save_ctx = ctx;
}

/* ---- the switch, the sleep and the battery, for lid_sleep_run ---------------- */

static int lid_read(void *ctx)
{
	char path[256];
	FILE *f;
	int c;

	(void)ctx;
	if (!g_fake) return plat_lid_event();
	snprintf(path, sizeof path, "%s/lid", g_fake);
	if (!(f = fopen(path, "r"))) return LID_NO_LID;
	c = fgetc(f);
	fclose(f);
	return c == '1' ? LID_CLOSED : LID_OPEN;
}

static void lid_down(void *ctx, unsigned s, lid_slept *r)
{
	static const lid_way way = { lid_read, NULL, NULL };
	char path[256];

	if (!g_fake) { plat_lid_suspend(s, r); return; }
	snprintf(path, sizeof path, "%s/power", g_fake);
	lid_suspend(path, &way, ctx, r);
}

static bool lid_battery(void *ctx, int *pct, bool *charging)
{
	(void)ctx;
	return plat_battery(pct, charging);
}

static bool lid_limited(void *ctx) { (void)ctx; return charge_limit_now() != 0; }

static unsigned lid_off_s(void *ctx) { (void)ctx; return g_kept ? LID_OFF_UNSAVED_S : g_off_s; }

static unsigned lid_clock_s(void *ctx) { (void)ctx; return lid_boot_ms() / 1000u; }

/* Each wake said: what the kernel counted, how long, and what came between */
static void lid_woke(void *ctx, const lid_slept *r)
{
	(void)ctx;
	wdog_feed();
	if (r->opened)
		fprintf(stderr, "lid: open again before the sleep\n");
	else if (r->power && !r->slept)
		fprintf(stderr, "lid: no sleep: POWER on the way down\n");
	else if (r->due)
		fprintf(stderr, "lid: the clock's time over on the way down, after %d wakeups\n", r->races);
	else if (r->holder[0])
		fprintf(stderr, "lid: no sleep: %s holds the handheld awake; dark, asked again in %u s\n",
		        r->holder, LID_RETRY_MS / 1000u);
	else if (!r->slept)
		fprintf(stderr, "lid: no sleep: %s (errno %d), %d wakeups on the way down; dark, asked again in %u s\n",
		        strerror(r->err), r->err, r->races, LID_RETRY_MS / 1000u);
	else
		fprintf(stderr, "lid: awake after %u.%u s asleep, the kernel's count %d to %d, %d wakeups on the "
		        "way down%s\n", r->ms / 1000u, r->ms % 1000u / 100u, r->count_before, r->count_after,
		        r->races, r->power ? ", woken by POWER" : "");
}

static const lid_ops OPS = { lid_read, lid_down, lid_battery, lid_limited, lid_off_s, lid_clock_s, lid_woke };

/* ---- the frame ---------------------------------------------------------------- */

/* What keeps a shut handheld awake: music, a game linked to another handheld
 * (its Wi-Fi goes in a sleep, and the other's game with it), and what Auto Off waits for (File
 * Transfer among it while something moves or somebody is connected, not for
 * being on); the charging screen, which turns the handheld off as the charger
 * goes; and on the cable, a computer's link in Developer Mode, as the shelf's dark
 * screen keeps it (src/main.c, CHARGE_DARK) */
static bool lid_stay(void)
{
	return plat_music_plays() || long_task_busy() || g_stay_up || link_desk_holds_idle() ||
	       link_state_now() == LINK_LINKED ||
	       (on_charger() && (usblink_dev_image() || usblink_developer(db_dev())));
}

void lid_stay_up(bool on) { g_stay_up = on; }

/* A key that the shut lid covers: the face. The shoulders, the volume keys and
 * POWER are where a hand or a bag reaches them */
static bool lid_covered_key(const in_state *st)
{
	static const in_button face[] = { IN_LEFT, IN_RIGHT, IN_UP, IN_DOWN, IN_ACCEPT, IN_BACK,
	                                  IN_X, IN_Y, IN_START, IN_SELECT };
	size_t i;

	for (i = 0; i < sizeof face / sizeof face[0]; i++) if (st->pressed[face[i]]) return true;
	return false;
}

/* The running game's save and state, its frame's as the lid shuts */
static void lid_save_game(void)
{
	g_unsaved = g_unproven = false;
	if (!g_save) return;
	wdog_feed();
	g_unproven = !g_save(g_save_ctx);
	if (!g_unproven) g_kept = false;
	wdog_feed();
}

/* Shut, only the volume keys and a done hold of POWER go on to the screen */
static void lid_swallow(in_state *st)
{
	const bool off = st->pressed[IN_POWER], up = st->pressed[IN_VOLUP], down = st->pressed[IN_VOLDN];
	const bool held_up = st->down[IN_VOLUP], held_down = st->down[IN_VOLDN];

	memset(st->pressed, 0, sizeof st->pressed);
	memset(st->down, 0, sizeof st->down);
	memset(st->held, 0, sizeof st->held);
	st->presses = 0;
	st->power_tap = false;
	st->pressed[IN_POWER] = off;
	st->pressed[IN_VOLUP] = up;
	st->pressed[IN_VOLDN] = down;
	st->down[IN_VOLUP] = held_up;
	st->down[IN_VOLDN] = held_down;
}

static void lid_shut(in_state *st)
{
	const bool music = plat_music_plays();

	fprintf(stderr, "lid: shut: the screen dark%s%s\n", g_save && !g_loose ? ", the game saved" : "",
	        music ? ", the music plays on" : "");
	plat_lid_set(true, true);
	plat_backlight(false, "lid shut");
	bgm_hold(BGM_HOLD_LID, true);
	g_away_at = plat_now_ms();
	g_resting = g_kept = false;
	if (g_loose) g_unsaved = g_unproven = true;
	else lid_save_game();
	/* The one lock, which draws nothing while it is dark; a game held for
	 * the lid is in a loop that draws nothing either */
	if (music && !g_held) mk_lock_by_lid(st);
}

static void lid_open(in_state *st)
{
	const bool quit = st->quit_requested;

	fprintf(stderr, "lid: opened: the screen on%s\n",
	        g_unsaved ? "; the game never paused, and nothing of it was saved" : "");
	g_unsaved = g_unproven = false;
	plat_lid_set(false, false);
	bgm_hold(BGM_HOLD_LID, false);
	/* What was pressed inside a bag is nobody's */
	plat_input_flush();
	memset(st, 0, sizeof *st);
	st->quit_requested = quit;
	redraw_now();
	plat_backlight(true, "lid opened");
}

static void lid_sleep(in_state *st)
{
	lid_end end;

	fprintf(stderr, "lid: to sleep\n");
	if (!g_resting) { g_resting = true; g_rest_at = lid_clock_s(NULL); }
	end = lid_sleep_run(&OPS, NULL, &g_rest_at);
	lid_ended(&g_lid, end, plat_now_ms());
	switch (end) {
	case LID_END_POWER:
		plat_lid_set(true, false);
		plat_backlight(true, "POWER, the lid shut");
		break;
	case LID_END_LOW:
	case LID_END_LONG:
		if (end == LID_END_LOW) fprintf(stderr, "lid: the battery at %d%% or under: turning off\n", LID_LOW_PCT);
		else fprintf(stderr, "lid: %u min with nothing to do: turning off\n", lid_off_s(NULL) / 60);
		/* The last chance of a game that would not pause, or whose save
		 * or state was refused */
		if (g_unproven) {
			fprintf(stderr, "lid: the game is not saved yet: asked once more\n");
			lid_save_game();
		}
		if (g_unproven && end == LID_END_LONG && !g_kept) {
			fprintf(stderr, "lid: its save or its state is not on the card: kept asleep, not off, "
			        "for up to %d h\n", LID_OFF_UNSAVED_S / 3600);
			g_kept = true;
			break;               /* the next frame sleeps on */
		}
		plat_power_turn_off(st);
		break;
	case LID_END_OPENED:         /* the next frame sees it open */
	case LID_END_REFUSED:
		break;
	}
}

static void lid_run(in_state *st)
{
	lid_now n = { .lid = lid_read(NULL), .now = plat_now_ms() };

	if (g_mode != DEV_LID_SLEEPS) return;
	if (g_lid.shut) {
		n.power = plat_power_clicked();
		n.stay = lid_stay();
		if (n.stay) g_resting = false;
		n.key = lid_covered_key(st);
		/* None of it is time played, over the game or over its menu */
		stats_away(n.now - g_away_at);
		g_away_at = n.now;
		/* It paused after all, later than LID_PAUSE_MS */
		if (g_unsaved && g_held && !g_loose && n.lid == LID_CLOSED) {
			fprintf(stderr, "lid: the game paused, %u ms after it was asked\n", n.now - g_asked_at);
			lid_save_game();
		}
	}
	switch (lid_frame(&g_lid, &n)) {
	case LID_ACT_SHUT:  lid_shut(st); break;
	case LID_ACT_SLEEP: lid_sleep(st); break;
	case LID_ACT_OPEN:  lid_open(st); break;
	case LID_ACT_WRONG:
		fprintf(stderr, "lid: keys inside it pressed for %u s, and the switch says shut: the switch "
		        "is wrong, and not listened to until it reads open\n", LID_WRONG_MS / 1000u);
		lid_open(st);
		break;
	case LID_ACT_LIGHT:
		plat_lid_set(true, false);
		plat_backlight(true, "POWER, the lid shut");
		break;
	case LID_ACT_DARK:
		plat_lid_set(true, true);
		plat_backlight(false, "lid shut");
		break;
	case LID_ACT_NONE:
		break;
	}
	if (g_lid.shut) lid_swallow(st);
}

/* ---- over a running game ------------------------------------------------------ */

void lid_game_held(bool on)
{
	g_held = on;
	g_asked = false;
}

void lid_game_tick(void)
{
	in_state none;

	if (g_mode == DEV_LID_NONE) return;
	if (g_mode != DEV_LID_SLEEPS) { lid_read(NULL); return; }
	memset(&none, 0, sizeof none);
	if (lid_read(NULL) != LID_CLOSED || g_lid.wrong) {
		g_asked = false;
		if (g_lid.shut || g_lid.wrong) lid_run(&none);
		return;
	}
	/* Still loading: paused at its first frames, once it has them */
	if (!plat_resident_started()) return;
	if (!g_asked) {
		if (!plat_resident_pause_for("lid")) return;
		fprintf(stderr, "lid: shut over the game: asked to pause\n");
		g_asked = true;
		g_asked_at = plat_now_ms();
		return;
	}
	if (plat_now_ms() - g_asked_at < LID_PAUSE_MS) return;
	/* A game that answers nothing cannot be saved either; the handheld must
	 * not stay awake in the bag for it */
	if (!g_lid.shut)
		fprintf(stderr, "lid: the game did not pause in %u s: asleep as it is, nothing saved\n",
		        LID_PAUSE_MS / 1000u);
	g_held = g_loose = true;     /* no lock over a game that still runs */
	lid_run(&none);
	g_held = g_loose = false;
	if (none.pressed[IN_POWER]) {
		plat_note_power_pressed();
		plat_resident_line("STOP");
	}
}

void lid_init(app *a)
{
	const char *want = getenv("ZYPEROS_LID"), *off;

	(void)a;
	g_mode = plat_profile()->lid;
	g_fake = getenv("ZYPEROS_LID_FAKE");
	if (g_fake && !*g_fake) g_fake = NULL;
	if (g_fake) g_mode = DEV_LID_SLEEPS;
	g_off_s = plat_profile()->lid_off_s > 0 ? (unsigned)plat_profile()->lid_off_s : 5 * 60;
	if (g_fake && (off = getenv("ZYPEROS_LID_OFF_S")) && atoi(off) > 0) g_off_s = (unsigned)atoi(off);
	if (g_mode == DEV_LID_NONE) return;
	if (want && !strcmp(want, "sleep")) g_mode = DEV_LID_SLEEPS;
	else if (want && !strcmp(want, "watch")) g_mode = DEV_LID_WATCHED;
	fprintf(stderr, "lid: %s\n", g_mode == DEV_LID_SLEEPS ? "shut, the handheld sleeps"
	                                                      : "watched only: shut, nothing sleeps");
	plat_on_lid(lid_run);
}
