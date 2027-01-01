/* SPDX-License-Identifier: GPL-3.0-only */
/* The launcher's level keys and the boost past the top. See src/levels.h. */
#include "levels.h"

#include "boost.h"
#include "db.h"
#include "eq.h"
#include "mp4c.h"
#include "mixsession.h"
#include "rumble.h"
#include "uisound.h"

#include <stdio.h>
#include <stdlib.h>

/* One bar per level: [0] the volume, [1] the brightness */
static struct {
	bool ready;
	bool frozen;          /* a shot: the level as it was set */
	boost_bar bar[2];
	bool up_was[2];       /* the key going up was down last frame */
	int held;             /* the level whose tile Right is held on (levels_hold) */
	int where;            /* the volume's place, last frame */
	int value_told;          /* the gain last given to MP4 and the file */
	bool game;            /* a game paused under the screens (levels_game_paused) */
	bool bluetooth;       /* the red cells move the headset, never the samples */
} L = { .value_told = -1 };

static const char *const KEEP[2] = { "volume_boost", "brightness_boost" };
/* The cells past each top: the brightness's every handheld's, the volume's
 * the profile's where it has fewer (plat_boost_vol_cells, the R36S's four) */
static int cells_of(int k)
{
	int n;

	if (k != 0) return BOOST_BRIGHT_CELLS;
	n = plat_boost_vol_cells();
	return n > 0 && n < BOOST_VOL_CELLS ? n : BOOST_VOL_CELLS;
}

static int k_of(int kind) { return kind == OSDBAR_VOLUME ? 0 : kind == OSDBAR_BRIGHT ? 1 : -1; }
static int kind_of(int k) { return k == 0 ? OSDBAR_VOLUME : OSDBAR_BRIGHT; }
static int device_level(int k) { return k == 0 ? plat_volume_get() : plat_brightness_get(); }
static int device_max(int k) { return k == 0 ? PLAT_VOL_MAX : PLAT_BRIGHT_MAX; }
/* Only local outputs use software gain.
 * Bluetooth uses its own control and always sends zero to the DSP. */
static int volume_value(void)
{
	const boost_bar *b = &L.bar[0];
	if (L.bluetooth || !b->open) return 0;
	return boost_db(b);
}

/* The boost's effect, wherever it goes: the volume's gain to MP4 and to the
 * file a port's plugin reads (each told only when it changes), the
 * brightness's lift to the display's table */
static void levels_apply(int k)
{
	if (k == 0) {
		const int db = volume_value();

		mp4c_gain(db);
		eq_share_gain(db);
		L.value_told = db;
	} else {
		plat_brightness_lift(boost_lift(&L.bar[1]));
	}
}

static void levels_keep(int k)
{
	/* A Bluetooth override belongs to this connection. In particular it
	 * must not turn into a software boost on the speaker at next boot. */
	db_set_int(db_dev(), KEEP[k], L.bar[k].open && (k || !L.bluetooth) ? L.bar[k].cells : 0);
}

/* The level as the device has it now: another path may have moved it (a
 * route change, a game handing it back), and one under the top closes the
 * boost */
static void levels_sync(int k)
{
	const int lv = device_level(k);
	boost_bar *b = &L.bar[k];

	if (L.frozen || lv < 0 || lv == b->level) return;
	if (b->open && lv < b->max) {
		boost_set_level(b, lv);
		levels_apply(k);
		levels_keep(k);
	} else {
		boost_set_level(b, lv);
	}
}

void levels_init(void)
{
	int k;

	for (k = 0; k < 2; k++) {
		int lv = device_level(k);

		const int kept = k == 0 && L.bluetooth ? 0 : db_get_int(db_dev(), KEEP[k], 0);
		boost_init(&L.bar[k], lv < 0 ? device_max(k) : lv, device_max(k), cells_of(k), kept);
		if (k == 0 && L.bluetooth)
			boost_volume_route(&L.bar[k], L.bluetooth, cells_of(k));
		levels_apply(k);
	}
	L.where = BOOST_HIDE;
	L.ready = true;
}

static void levels_ensure(void)
{
	if (!L.ready) levels_init();
}

/* The motor's tap (src/boost.h's boost_tap: a step landing on the top, the
 * boost opening), as the hold pills' (plat_osd_hold_done): the arm-tap at
 * MENU > Sound > Rumble's level, none with no motor or with Rumble off */
static void levels_tap(int k, int did)
{
	const int pct = rumble_level_pct(rumble_menu());
	const bool felt = pct > 0 && plat_rumble_buzz((float)pct / 100.0f, DS_MS_ARM_TAP);

	fprintf(stderr, "levels: the %s %s, %s\n", k == 0 ? "volume" : "brightness",
	        (did & BOOST_OPENED) ? "boost open" : "at its top",
	        felt ? "the motor's tap" : pct > 0 ? "no motor" : "Rumble off");
}

/* What a press or the clock did, done: the level by the device's own nudge
 * (which keeps it, shows the bar and says it on the side lights, as every
 * level press always has), the boost's effect, the motor's tap at the top
 * and as it opens, and a volume step's pop at the level it reached, the
 * boost's gain with it where what plays takes it (src/boost.h), in the
 * voice of MENU > UI Sounds, beside what plays (src/uisound.h) */
static void levels_act(int k, int dir, int did, unsigned now)
{
	(void)now;
	if ((did & BOOST_LEVEL) || !(did & BOOST_GAIN)) {
		/* a step, or a press at an end that moved nothing, as before */
		if (k == 0) plat_volume_nudge(dir);
		else plat_brightness_nudge(dir);
	} else {
		plat_osd_show(kind_of(k), L.bar[k].level, L.bar[k].max);
	}
	if (did & BOOST_GAIN) {
		levels_apply(k);
		levels_keep(k);
	}
	if (boost_tap(did)) levels_tap(k, did);
	if (boost_pops(kind_of(k), &L.bar[k], did))
		uisound_pop(L.bluetooth ? 0 : boost_pop_db(&L.bar[k], L.where));
}

/* Where the volume's keys are, as the boost takes it: a menu's place (the
 * home, a shelf, a menu: BOOST_HIDE) is MP4's while MP4 is heard behind it -
 * playing, or asked to, the menu music quiet for it (src/bgm.h), as L2 and
 * R2 are MP4's there then - and the game's while a game is paused under it
 * (the in-game menu and what it opens, the Reset Game question, a port's
 * menu). The boost on what plays, or goes on playing, is the same wherever
 * the keys are pressed: the bar shows its cells, a hold or three presses
 * open it, a press down empties a cell before the level moves, and each cell
 * reaches MP4 and the ports' file, and the game at RESUME. On Bluetooth,
 * the red bar extends the output control even at Home.
 * On local outputs the menu music is never boosted (2026-11-20, on 1.1.0-rc.3:
 * something playing with the software boost keeps that boost in reach
 * from the home). MP4's lock screen
 * stays FILL. */
static int levels_where(int where)
{
	return where == BOOST_HIDE && (L.bluetooth || L.game || mp4c_heard()) ? BOOST_OPEN : where;
}

void levels_game_paused(bool on) { L.game = on; }

/* Java Sound opens its own lines beside Diatom. They use the shared
 * gain just as MP4 uses the GAIN message. Only the worker applies it. */
void levels_game_boost(int kind, int boost)
{
	if (k_of(kind) != 0) return;
	if (L.bluetooth || boost < 0) boost = 0;
	int value = (boost > cells_of(0) ? cells_of(0) : boost) * BOOST_DB_CELL;
	mp4c_gain(value);
	if (mix_pcm_enabled()) eq_share_gain(value);
}

bool levels_keys(in_state *in, int where)
{
	static const in_button UP[2] = { IN_VOLUP, IN_BRIGHTUP }, DN[2] = { IN_VOLDN, IN_BRIGHTDN };
	const unsigned now = plat_now_ms();
	bool acted = false;
	int k;

	levels_ensure();
	where = levels_where(where);
	L.where = where;
	for (k = 0; k < 2; k++) {
		boost_bar *b = &L.bar[k];
		const int wh = k == 0 ? where : BOOST_OPEN;
		const bool up = in->down[UP[k]] || L.held == kind_of(k);
		int did;

		if (k == 1 && where == BOOST_FILL) break;
		levels_sync(k);
		if (in_repeat(in, UP[k])) {
			levels_act(k, +1, boost_key(b, +1, !in->pressed[UP[k]], wh, now), now);
			acted = true;
		}
		if (in_repeat(in, DN[k])) {
			levels_act(k, -1, boost_key(b, -1, !in->pressed[DN[k]], wh, now), now);
			acted = true;
		}
		if (L.up_was[k] && !up) boost_release(b, now);
		L.up_was[k] = up;
		did = boost_tick(b, up, wh, now);
		if (did) levels_act(k, +1, did & ~BOOST_LEVEL, now);
	}
	L.held = 0;
	/* A port started later reads the gain from the file; MP4, started
	 * again, has to be told again (both only on a change) */
	if (L.value_told != volume_value()) levels_apply(0);
	else mp4c_gain(L.value_told);
	return acted;
}

void levels_hold(int kind)
{
	L.held = kind;
}

bool levels_step(int kind, int dir, bool held)
{
	const int k = k_of(kind);
	const unsigned now = plat_now_ms();
	int did;

	if (k < 0 || !dir) return false;
	levels_ensure();
	levels_sync(k);
	dir = dir > 0 ? +1 : -1;
	did = boost_key(&L.bar[k], dir, held, k == 0 ? L.where : BOOST_OPEN, now);
	levels_act(k, dir, did, now);
	if (k == 0 && L.value_told != volume_value()) levels_apply(0);
	/* let go before the next pass, it is a let-go all the same */
	if (dir > 0) L.up_was[k] = true;
	/* a press on the top that charges the boost moved it, with no word for it */
	return (did & (BOOST_LEVEL | BOOST_GAIN)) != 0 ||
	       (dir > 0 && !L.bar[k].open && L.bar[k].taps > 0 && L.bar[k].tap_at == now);
}

bool levels_look(int kind, osdbar_look *out)
{
	const int k = k_of(kind);

	if (k < 0) return false;
	levels_ensure();
	levels_sync(k);
	boost_look(&L.bar[k], kind, k == 0 ? L.where : BOOST_OPEN, plat_now_ms(), out);
	return true;
}

bool levels_moving(void)
{
	const unsigned now = plat_now_ms();

	if (!L.ready) return false;
	return boost_moving(&L.bar[0], now) || boost_moving(&L.bar[1], now);
}

void levels_bar_gone(void)
{
	int k;

	if (!L.ready) return;
	for (k = 0; k < 2; k++) {
		const bool was = L.bar[k].open;

		boost_bar_gone(&L.bar[k]);
		if (was && !L.bar[k].open) {
			levels_apply(k);
			levels_keep(k);
		}
	}
}

void levels_output_changed(void)
{
	if (!L.ready || L.bluetooth || !L.bar[0].open) return;
	boost_shut(&L.bar[0]);
	levels_apply(0);
	levels_keep(0);
	fprintf(stderr, "levels: the output changed, so the volume boost is closed\n");
}

bool levels_bluetooth(bool active, bool fresh)
{
	if (active == L.bluetooth && !fresh) return false;
	L.bluetooth = active;
	if (L.ready) {
		boost_volume_route(&L.bar[0], active, cells_of(0));
		levels_apply(0);
		levels_keep(0);
	}
	return true;
}

bool levels_on_bluetooth(void) { return L.bluetooth; }

void levels_from_game(int kind, int level, int boost)
{
	const int k = k_of(kind);
	boost_bar *b;

	if (k < 0) return;
	levels_ensure();
	b = &L.bar[k];
	if (level < 0) return;
	if (level > b->max) level = b->max;
	if (level == b->max && boost > 0) {
		if (!b->open || b->cells != boost) boost_open_at(b, boost);
	} else {
		boost_set_level(b, level);
		if (b->open) boost_shut(b);
	}
	b->level = level;
	levels_apply(k);
	levels_keep(k);
}

int levels_boost(int kind)
{
	const int k = k_of(kind);

	if (k < 0) return 0;
	levels_ensure();
	return L.bar[k].open ? L.bar[k].cells : 0;
}

void levels_shot(int kind, int level, int cells)
{
	const int k = k_of(kind);

	if (k < 0) return;
	levels_ensure();
	L.frozen = true;
	L.where = BOOST_OPEN;
	boost_init(&L.bar[k], level, L.bar[k].max, cells_of(k), cells);
}
