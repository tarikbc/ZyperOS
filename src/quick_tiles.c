/* SPDX-License-Identifier: GPL-3.0-only */
/* Quick Settings' tiles that wait for nothing (src/quick.h): the song, the
 * levels, Night Mode, Rumble or Mute, LED Lights, Record Screen, Lock Screen,
 * Power Off, Appearance, Auto Off and Player 2. Each is a second door to a
 * value MENU already has: it reads and writes as the row does. */
#include "quick.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "aout_route.h"
#include "device/profile.h"
#include "fnswitch.h"
#include "game_menu.h"
#include "ingame_screen.h"
#include "levels.h"
#include "lights_screen.h"
#include "lightsdark.h"
#include "menukeys_screen.h"
#include "mp4c.h"
#include "nightmode.h"
#include "nowplaying_screen.h"
#include "osdbar.h"
#include "panel.h"
#include "platform.h"
#include "portmenu.h"
#include "powerask.h"
#include "record.h"
#include "rumble.h"
#include "sheetdoor.h"
#include "sys_menu.h"
#include "sysmenu_screen.h"
#include "theme.h"
#include "uisound.h"
#include "usbport.h"

static bool always(app *a, quick_where where)
{
	(void)a;
	(void)where;
	return true;
}

/* Auto Off is off in the menu over a port, which has no state to come back
 * to after it (port_menu_main): nothing for a tile to say there */
static bool not_over_port(app *a, quick_where where)
{
	(void)a;
	return where != QUICK_OVER_PORT;
}

/* The song's tile is MP4's door: only with something on the card to play,
 * asked of the library itself: a home with no games on it, and a shelf a
 * start came straight to, have not drawn the home's row. Over a port only
 * where MP4 is kept playing over it (your PICO-8), made ready as the sheet
 * first opens */
static bool song_has(app *a, quick_where where)
{
	if (where == QUICK_OVER_PORT && !port_mp4_ready(a)) return false;
	return g_mp4.ntracks > 0;
}

/* ---- the song ------------------------------------------------------- */

/* The title in `buf` and the artist in `line`, the place in the song as a
 * level of its length in seconds. On while it plays; unset with no song,
 * where the tile is MP4's door alone. */
static void song_state(app *a, quick_where where, quick_state *out)
{
	const mu_now *n = mp4c_now();

	(void)a;
	(void)where;
	if (!n || n->state == MU_OFF || n->state == MU_STOPPED || !n->title[0]) {
		out->phase = QUICK_UNSET;
		return;
	}
	/* What its press turns: a video that still opens is to play already */
	out->phase = mp4c_to_play() ? QUICK_ON : QUICK_OFF;
	snprintf(out->buf, sizeof out->buf, "%s", n->title);
	out->line = n->artist[0] ? n->artist : n->album[0] ? n->album : NULL;
	out->max = n->len > 0 ? (int)n->len : 0;
	out->level = out->max ? (int)mp4c_at_live() : 0;
	if (out->level > out->max) out->level = out->max;
	if (out->level < 0) out->level = 0;
}

static quick_result song_press(app *a, quick_where where)
{
	(void)a;
	(void)where;
	/* with nothing to play MP4 only denies, and the sheet stays */
	if (g_mp4.ntracks <= 0) return QUICK_DENIED;
	sheet_mp4();
	return QUICK_PAGE;
}

static quick_result song_second(app *a, quick_where where)
{
	const mu_now *n = mp4c_now();

	(void)a;
	(void)where;
	if (n && (n->state == MU_PLAYING || n->state == MU_PAUSED)) {
		mp4c_toggle();
		return QUICK_DONE;
	}
	/* Y on an idle Music tile starts the card's music, leaving books,
	 * videos and the saved play mode alone. Never replace a pending PLAY. */
	if (!plat_usb_port()->quick_usb || mp4c_waiting() || mp4c_lost()) return QUICK_DENIED;
	return mp4_play_all(false) ? QUICK_DONE : QUICK_DENIED;
}

const quick_tile quick_tile_song = {
	.id = QUICK_SONG, .kind = QUICK_KIND_SONG, .name = S_QUICK_MP4, .mark = "play",
	.has = song_has, .state = song_state, .press = song_press, .second = song_second,
};

/* ---- the two levels ------------------------------------------------- */

static void level_state(int kind, quick_state *out)
{
	osdbar_look l;

	if (!levels_look(kind, &l)) return;
	out->level = l.level;
	out->max = l.max;
	/* The side switch down: no boost, as the keys' pill has none then */
	if (kind == OSDBAR_VOLUME && plat_muted()) l.ncells = 0;
	out->bar = l;
	out->phase = l.level > 0 ? QUICK_ON : QUICK_OFF;
}

static void bright_state(app *a, quick_where where, quick_state *out)
{
	(void)a;
	(void)where;
	level_state(OSDBAR_BRIGHT, out);
}

static void volume_state(app *a, quick_where where, quick_state *out)
{
	(void)a;
	(void)where;
	level_state(OSDBAR_VOLUME, out);
}

static bool bright_step(app *a, int dir, bool held)
{
	(void)a;
	return levels_step(OSDBAR_BRIGHT, dir, held);
}

static bool volume_step(app *a, int dir, bool held)
{
	(void)a;
	return levels_step(OSDBAR_VOLUME, dir, held);
}

const quick_tile quick_tile_brightness = {
	.id = QUICK_BRIGHTNESS, .kind = QUICK_KIND_LEVEL, .name = S_QUICK_BRIGHTNESS, .mark = "sun",
	.has = always, .state = bright_state, .step = bright_step,
};

const quick_tile quick_tile_volume = {
	.id = QUICK_VOLUME, .kind = QUICK_KIND_LEVEL, .name = S_QUICK_VOLUME, .mark = "speaker",
	.has = always, .state = volume_state, .step = volume_step,
};

/* ---- Game Volume ---------------------------------------------------- */

/* While a song plays over a game and the two share the output: how loud the
 * game is under it, 0 for the music alone. It stands beside Volume, which
 * stays the output's and is the one with a boost. */
static bool gamevol_has(app *a, quick_where where)
{
	const bool port = where == QUICK_OVER_PORT && mix_pcm_enabled() && port_mp4_ready(a);
	return (where == QUICK_OVER_GAME || port) && aout_game_volume_here() && mp4c_playing();
}

void quick_gamevol_at(int level, quick_state *out)
{
	osdbar_look_plain(&out->bar, OSDBAR_VOLUME, level, MIX_LEVELS);
	out->level = out->bar.level;
	out->max = out->bar.max;
	out->phase = out->level > 0 ? QUICK_ON : QUICK_OFF;
	/* no step is lit at 0: the word stands in their place */
	out->line = out->level ? NULL : T(S_MENU_OFF_TITLE);
}

static void gamevol_state(app *a, quick_where where, quick_state *out)
{
	(void)a;
	(void)where;
	quick_gamevol_at(aout_game_volume(), out);
}

static bool gamevol_step(app *a, int dir, bool held)
{
	(void)a;
	(void)held;
	return aout_game_volume_set(aout_game_volume() + dir);
}

static const str_id GAMEVOL_SAYS[] = { S_MENU_OFF_TITLE, S_COUNT };

const quick_tile quick_tile_gamevol = {
	.id = QUICK_GAMEVOL, .kind = QUICK_KIND_LEVEL, .name = S_QUICK_GAME_VOLUME, .mark = "game-speaker",
	.says = GAMEVOL_SAYS, .beside = true, .has = gamevol_has, .state = gamevol_state, .step = gamevol_step,
};

/* ---- Night Mode ----------------------------------------------------- */

static bool night_has(app *a, quick_where where)
{
	(void)a;
	(void)where;
	return plat_night_here();
}

static void night_state(app *a, quick_where where, quick_state *out)
{
	(void)a;
	(void)where;
	/* the FN switch holds it on, whatever the setting says */
	out->phase = fns_night_held() || night_warm(night_held(), time(NULL)) ? QUICK_ON : QUICK_OFF;
	if (!fns_night_held() && night_held()->mode == NIGHT_HOURS) out->line = T(S_SYSMENU_NIGHT_BY_HOURS);
}

/* On and Off; By Hours turned off comes back as By Hours (night_turned,
 * src/nightmode.h) */
static quick_result night_pressed(app *a, quick_where where)
{
	(void)a;
	(void)where;
	/* a press cannot take from the switch what it holds */
	if (fns_night_held()) return QUICK_DENIED;
	night_press();
	return QUICK_DONE;
}

static void night_details(app *a, quick_where where)
{
	(void)where;
	night_page_open(a);
}

const quick_tile quick_tile_night = {
	.id = QUICK_NIGHT, .kind = QUICK_KIND_SWITCH, .name = S_SYSMENU_NIGHT_MODE, .mark = "night",
	.says = (const str_id[]){ S_SYSMENU_NIGHT_BY_HOURS, S_COUNT },
	.has = night_has, .state = night_state, .press = night_pressed, .details = night_details,
};

/* ---- Rumble --------------------------------------------------------- */

static bool rumble_has(app *a, quick_where where)
{
	(void)a;
	(void)where;
	return plat_has_rumble();
}

static rumble_level g_rumble;
static unsigned g_rumble_for;   /* quick_opened() as it was read; 0 for never */

static void rumble_state(app *a, quick_where where, quick_state *out)
{
	/* the setting is a read of the card's file: once for each time the
	 * sheet comes on the screen, and after a press */
	if (g_rumble_for != quick_opened()) {
		g_rumble = rumble_menu();
		g_rumble_for = quick_opened();
	}
	const rumble_level l = g_rumble;

	(void)a;
	(void)where;
	out->phase = l == RUMBLE_OFF ? QUICK_OFF : QUICK_ON;
	out->line = rumble_level_name(l);
	/* its levels as a meter: a step for each above Off */
	out->level = (int)l;
	out->max = RUMBLE_LEVELS - 1;
}

/* The next level, round, felt as the row's change is */
static quick_result rumble_press(app *a, quick_where where)
{
	const rumble_level was = rumble_menu();
	rumble_level l = rumble_level_step(was, +1);

	(void)a;
	(void)where;
	if (l == was) l = RUMBLE_OFF;
	rumble_menu_set(l);
	g_rumble = l;
	g_rumble_for = quick_opened();
	plat_rumble_buzz((float)rumble_level_pct(l) / 100.0f, RUMBLE_BUZZ_MS);
	return QUICK_DONE;
}

const quick_tile quick_tile_rumble = {
	.id = QUICK_RUMBLE, .kind = QUICK_KIND_VALUE, .name = S_SYSMENU_RUMBLE, .mark = "rumble",
	.says = (const str_id[]){ S_MENU_OFF_TITLE, S_RUMBLE_LOW, S_RUMBLE_MEDIUM, S_RUMBLE_FULL, S_COUNT },
	.has = rumble_has, .state = rumble_state, .press = rumble_press,
};

/* ---- Mute, in Rumble's place --------------------------------------- */

static bool mute_has(app *a, quick_where where)
{
	return plat_usb_port()->quick_usb && !rumble_has(a, where);
}

static void mute_state(app *a, quick_where where, quick_state *out)
{
	(void)a;
	(void)where;
	out->phase = plat_muted() || plat_volume_get() == 0 ? QUICK_ON : QUICK_OFF;
}

/* Use the same level as the Volume pill, so raising it with the keys also
 * unmutes. Restore only a level turned down here on this output: a headset
 * plugged in since then should not inherit the speaker's old level. */
static quick_result mute_press(app *a, quick_where where)
{
	static int saved;
	static aout_dest output;
	static char muted_sink[128];
	const aout_state state = aout_now();
	const aout_dest now = aout_actual(&state);
	const int level = plat_volume_get();
	const char *sink = now == AOUT_BT ? state.bt_sink : "";
	const bool same = output == now && !strcmp(muted_sink, sink);
	const int target = level > 0 ? 0 : saved && same ? saved : 1;

	(void)a;
	(void)where;
	if (level < 0 || plat_muted()) return QUICK_DENIED;
	plat_volume_nudge(target - level);
	if (plat_volume_get() != target) return QUICK_DENIED;
	saved = level;
	output = now;
	snprintf(muted_sink, sizeof muted_sink, "%s", sink);
	return QUICK_DONE;
}

const quick_tile quick_tile_mute = {
	.id = QUICK_MUTE, .kind = QUICK_KIND_SWITCH, .name = S_FNSWITCH_MUTE, .mark = "speaker-off",
	.has = mute_has, .state = mute_state, .press = mute_press,
};

/* ---- LED Lights ----------------------------------------------------- */

static bool lights_has(app *a, quick_where where)
{
	(void)a;
	(void)where;
	return side_lights_dark_can();
}

static void lights_state(app *a, quick_where where, quick_state *out)
{
	(void)a;
	(void)where;
	out->phase = side_lights_dark() ? QUICK_OFF : QUICK_ON;
}

static quick_result lights_press(app *a, quick_where where)
{
	(void)a;
	(void)where;
	return side_lights_dark_set(!side_lights_dark()) ? QUICK_DONE : QUICK_DENIED;
}

static void lights_details(app *a, quick_where where)
{
	(void)where;
	lights_screen(a);
}

const quick_tile quick_tile_lights = {
	.id = QUICK_LIGHTS, .kind = QUICK_KIND_SWITCH, .name = S_SYSMENU_SIDE_LIGHTS, .mark = "lights",
	.has = lights_has, .state = lights_state, .press = lights_press, .details = lights_details,
};

/* ---- Record Screen --------------------------------------------------- */

/* Where the screenshot's hold records, and nowhere else */
static bool record_has(app *a, quick_where where)
{
	long ms;

	(void)a;
	(void)where;
	return record_can_here() || record_now(&ms);
}

/* Its time in whole seconds, as the pill counts */
static void record_time(long secs, char *out, size_t n)
{
	if (secs >= 3600) snprintf(out, n, "%ld:%02ld:%02ld", secs / 3600, secs / 60 % 60, secs % 60);
	else snprintf(out, n, "%ld:%02ld", secs / 60, secs % 60);
}

static void record_state(app *a, quick_where where, quick_state *out)
{
	long ms;

	(void)a;
	(void)where;
	if (!record_now(&ms)) {
		out->line = T(S_MENU_OFF_TITLE);
		return;
	}
	out->phase = QUICK_ON;
	/* A Diatom from before it says how long: On */
	if (ms < 0) {
		out->line = T(S_MENU_ON_TITLE);
		return;
	}
	out->seconds = (int)(ms / 1000);
	record_time(ms / 1000, out->buf, sizeof out->buf);
	out->line = out->buf;
}

static int record_says(app *a)
{
	(void)a;
	return quick_word_w("0:00:00");
}

/* One that runs ends at the press, as at the screenshot's button */
static quick_result record_press(app *a, quick_where where)
{
	(void)a;
	(void)where;
	return record_pressed() ? QUICK_DONE : QUICK_LEAVE;
}

/* With the sheet gone: at once at home, with the game's or the port's first
 * frame over one (src/record_begin.c), so the sheet is not in the video */
static void record_after(app *a, quick_where where)
{
	(void)a;
	(void)where;
	(void)record_begin();
}

const quick_tile quick_tile_record = {
	.id = QUICK_RECORD, .kind = QUICK_KIND_ACTION, .name = S_QUICK_RECORD, .mark = "record",
	.says = (const str_id[]){ S_MENU_OFF_TITLE, S_MENU_ON_TITLE, S_COUNT }, .says_w = record_says,
	.has = record_has, .state = record_state, .press = record_press, .after = record_after,
};

/* ---- Lock Screen and Power Off -------------------------------------- */

static void no_state(app *a, quick_where where, quick_state *out)
{
	(void)a;
	(void)where;
	(void)out;
}

static quick_result lock_press(app *a, quick_where where)
{
	(void)a;
	(void)where;
	return QUICK_LEAVE;
}

/* With the sheet gone: the lock takes the screen at the next frame. Over a
 * port it is the port's own (port_lock), over the frame it stopped on: opened,
 * the menu is back, and POWER from it ends the port as POWER in its menu does */
static void lock_after(app *a, quick_where where)
{
	if (where != QUICK_OVER_PORT) {
		(void)mk_lock_now();
		return;
	}
	mk_lock_by_tile();
	if (port_lock(a) == PORT_MENU_POWER) sheet_power(a);
}

const quick_tile quick_tile_lock = {
	.id = QUICK_LOCK, .kind = QUICK_KIND_ACTION, .name = S_SYSMENU_MP4_LOCK, .mark = "padlock",
	.has = always, .state = no_state, .press = lock_press, .after = lock_after,
};

/* The question, the cursor on Cancel, and then POWER's own way off: no
 * second way to turn the handheld off */
static quick_result power_press(app *a, quick_where where)
{
	(void)where;
	/* true: the handheld went off, and is back only on a charger. The
	 * sheet is gone then with no motion, as a screen POWER closed. */
	return power_ask(a, quick_over(), NULL) ? QUICK_PAGE : QUICK_PANEL;
}

const quick_tile quick_tile_power = {
	.id = QUICK_POWER, .kind = QUICK_KIND_ACTION, .name = S_POWER_OFF, .mark = "power",
	.has = always, .state = no_state, .press = power_press,
};

/* ---- Appearance and Auto Off ---------------------------------------- */

static void appearance_state(app *a, quick_where where, quick_state *out)
{
	(void)a;
	(void)where;
	out->line = appearance_name(theme_appearance());
}

/* The row's own step: kept even when the theme it comes to is the one on */
static quick_result appearance_press(app *a, quick_where where)
{
	const appearance k = appearance_step(theme_appearance(), +1);
	const int was = theme_index();

	(void)where;
	theme_init(k);
	db_set_str(db_dev(), "appearance", appearance_id(k));
	boot_theme_changed();
	if (theme_index() != was) theme_changed(a);
	return QUICK_DONE;
}

const quick_tile quick_tile_appearance = {
	.id = QUICK_APPEARANCE, .kind = QUICK_KIND_VALUE, .name = S_SYSMENU_APPEARANCE, .mark = "appearance",
	.says = (const str_id[]){ S_THEME_LIGHT, S_THEME_DARK, S_THEME_AUTO, S_COUNT },
	.has = always, .state = appearance_state, .press = appearance_press,
};

static void auto_off_state(app *a, quick_where where, quick_state *out)
{
	(void)where;
	sys_menu_auto_off_label(a->auto_off, out->buf, sizeof out->buf);
	out->line = out->buf;
	out->phase = a->auto_off > 0 ? QUICK_ON : QUICK_OFF;
}

static int auto_off_says(app *a)
{
	char s[96];
	int at, w, most = 0;

	(void)a;
	for (at = 0; at < AUTO_OFF_COUNT; at++) {
		sys_menu_auto_off_label(AUTO_OFF[at], s, sizeof s);
		if ((w = quick_word_w(s)) > most) most = w;
	}
	return most;
}

/* The next time, round; counted from now, as the row's change is */
static quick_result auto_off_press(app *a, quick_where where)
{
	int at;

	(void)where;
	for (at = 0; at < AUTO_OFF_COUNT; at++)
		if (AUTO_OFF[at] == a->auto_off) break;
	at = at >= AUTO_OFF_COUNT - 1 ? 0 : at + 1;
	a->auto_off = AUTO_OFF[at];
	auto_off_save(a->auto_off);
	a->idle.since_ms = plat_now_ms();
	sheet_auto_off(a);
	return QUICK_DONE;
}

const quick_tile quick_tile_auto_off = {
	.id = QUICK_AUTO_OFF, .kind = QUICK_KIND_VALUE, .name = S_SYSMENU_AUTO_OFF, .mark = "clock",
	.says_w = auto_off_says,
	.has = not_over_port, .state = auto_off_state, .press = auto_off_press,
};

/* ---- Player 2 --------------------------------------------------------- */

static bool player2_has(app *a, quick_where where)
{
	return where == QUICK_OVER_GAME && gm_player2_here(a);
}

static void player2_state(app *a, quick_where where, quick_state *out)
{
	const p2_choice who = p2_row_choice();
	const p2_state st = p2_row_state();

	(void)a;
	(void)where;
	out->phase = who == P2_CHOICE_OFF ? QUICK_OFF : QUICK_ON;
	out->line = gm_player2_value(who, st, p2_row_link());
}

/* The longest that the row says of a friend's phone or of the cable, with
 * the state after it */
static int player2_slides(app *a)
{
	static const p2_link LINK[] = { P2_NETWORK, P2_CABLE };
	static const p2_state STATE[] = { P2_WAITING, P2_CONNECTED };
	int l, s, w, most = 0;

	(void)a;
	for (l = 0; l < 2; l++)
		for (s = 0; s < 2; s++)
			if ((w = quick_word_w(gm_player2_value(P2_CHOICE_PHONE, STATE[s], LINK[l]))) > most) most = w;
	return most;
}

/* The row's page over the game. X on it is Quit, as from the menu's row; left
 * with B, the sheet is there again. */
static quick_result player2_press(app *a, quick_where where)
{
	void *ctx;
	const menu_style *over = sheet_over(&ctx);

	(void)where;
	uisound_play(DS_SOUND_ACCEPT);
	return gm_player2_page(a, over, ctx) ? QUICK_PAGE : QUICK_PANEL;
}

const quick_tile quick_tile_player2 = {
	.id = QUICK_PLAYER2, .kind = QUICK_KIND_ACTION, .name = S_PLAYER2_ROW, .mark = "pad",
	.says = (const str_id[]){ S_MENU_OFF_TITLE, S_PLAYER2_SAME, S_PLAYER2_USB, S_COUNT },
	.slides_w = player2_slides,
	.has = player2_has, .state = player2_state, .press = player2_press,
};
