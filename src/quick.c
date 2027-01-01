/* SPDX-License-Identifier: GPL-3.0-only */
/* Quick Settings: the sheet's own loop (src/quick.h, DESIGN.md 11.99). It
 * asks the tiles' table what there is and what each shows, places them
 * (src/quick_layout.h), moves the cursor and the pages, and hands a press to
 * the tile under the cursor. What is on the screen is src/quick_draw.c's. */
#include "quick.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "aout_route.h"
#include "canvas.h"
#include "boost.h"
#include "design.h"
#include "hometoast.h"
#include "levels.h"
#include "nowplaying_screen.h"   /* mp4_up */
#include "osdbar.h"
#include "pace.h"
#include "panel.h"
#include "platform.h"
#include "device/desk.h"   /* desk_note_focus: tools/desk's `state` */
#include "quick_draw.h"
#include "status.h"
#include "sheetdoor.h"
#include "shelf_draw.h"   /* shot_phase */
#include "ui.h"
#include "uisound.h"
#include "usbcable_screen.h"
#include "usbdrive_screen.h"
#include "usbport.h"
#include "zyperdraw.h"

#define HAS_EVERY_MS 1000   /* how often a tile is asked whether it is there */

const quick_tile *const quick_tiles[QUICK_TILES] = {
	[QUICK_SONG]       = &quick_tile_song,
	[QUICK_BRIGHTNESS] = &quick_tile_brightness,
	[QUICK_VOLUME]     = &quick_tile_volume,
	[QUICK_GAMEVOL]    = &quick_tile_gamevol,
	[QUICK_CABLE]      = &quick_tile_cable,
	[QUICK_WIFI]       = &quick_tile_wifi,
	[QUICK_BLUETOOTH]  = &quick_tile_bluetooth,
	[QUICK_WIFI_INFO]  = &quick_tile_wifi_info,
	[QUICK_NIGHT]      = &quick_tile_night,
	[QUICK_RUMBLE]     = &quick_tile_rumble,
	[QUICK_MUTE]       = &quick_tile_mute,
	[QUICK_LIGHTS]     = &quick_tile_lights,
	[QUICK_RECORD]     = &quick_tile_record,
	[QUICK_NETWORK]    = &quick_tile_network,
	[QUICK_TRANSFER]   = &quick_tile_transfer,
	[QUICK_LOCK]       = &quick_tile_lock,
	[QUICK_POWER]      = &quick_tile_power,
	[QUICK_APPEARANCE] = &quick_tile_appearance,
	[QUICK_AUTO_OFF]   = &quick_tile_auto_off,
	[QUICK_SSH]        = &quick_tile_ssh,
	[QUICK_SHARE_GAMES] = &quick_tile_share_games,
	[QUICK_SHARE_SCREEN] = &quick_tile_share_screen,
	[QUICK_PLAYER2]    = &quick_tile_player2,
};

/* USB owns the transfer position on this layout. Keep its artwork,
 * measurements and input handlers local to the tile. */
static const quick_tile *tile_of(quick_id id)
{
	if (id == QUICK_TRANSFER && plat_usb_port()->quick_usb) return quick_connection_tile();
	return quick_tiles[id];
}

static quick_view V;
static bool g_open;         /* the sheet's loop runs */
static bool g_asked;        /* quick_ask: open at the home's next pass */
static bool g_fresh;        /* the places are new: all the frame shows is made in it */
static unsigned g_plan_key; /* the tiles there are and their widths, as placed */
static bool g_planned;
static unsigned g_warm_at;  /* quick_warm's next look */
static bool g_door;         /* SELECT opens the sheet: the home makes it ahead */
static unsigned g_opened = 1;   /* how often the sheet came on the screen; never 0 */
static quick_id g_last_tile = QUICK_TILES; /* last non-song selection, independent of page and hardware changes */
static int g_dir_from = -1; /* the place Left or Right went down on */

/* What the keys did this frame */
typedef enum {
	GO_ON,
	GO_UP,      /* the sheet goes up, in its motion */
	GO_BACK,    /* a tile's own page ran over it and was left: the sheet again */
	GO_GONE     /* a page ran over it: nothing of it is on the screen */
} quick_go;

static unsigned h_int(unsigned h, unsigned v)
{
	return (h ^ v) * 16777619u;
}

/* A picture's own states (quick_shot); NULL in every launcher a player starts */
static const quick_made *g_made;

/* A picture's radios, in place of the computer's: on as the top bar's marks
 * say, with the name the picture was given as a connected one has it */
static void made_state(const quick_tile *t, quick_state *st)
{
	const char *name = NULL;

	if (t->id == QUICK_GAMEVOL && g_made->split) quick_gamevol_at(g_made->game_volume, st);
	if (g_made->turning && (t->id == QUICK_WIFI || t->id == QUICK_BLUETOOTH)) {
		st->phase = QUICK_BUSY;
		st->line = T(g_made->turning > 0 ? S_QUICKRADIO_TURNING_ON : S_QUICKRADIO_TURNING_OFF);
	} else if (t->id == QUICK_WIFI && g_made->wifi == STATUS_WIFI_HOTSPOT) {
		st->phase = QUICK_ON;
		st->mark_step = STATUS_WIFI_HOTSPOT;
		st->line = T(S_SYSMENU_HOTSPOT);
	} else if (t->id == QUICK_WIFI && g_made->wifi >= 0) {
		st->phase = QUICK_ON;
		st->mark_step = g_made->wifi > 0 ? g_made->wifi : 0;
		st->line = g_made->wifi > 0 ? NULL : T(S_QUICKRADIO_NOT_CONNECTED);
		if (g_made->wifi > 0) name = g_made->net;
	} else if (t->id == QUICK_TRANSFER && g_made->usb && plat_usb_port()->quick_usb && !plat_usb_radio_only()) {
		st->phase = g_made->usb > 0 ? QUICK_ON : QUICK_OFF;
		st->line = T(g_made->usb > 0 ? S_QUICKUSB_ON : S_QUICKUSB_OFF);
	} else if (t->id == QUICK_SHARE_SCREEN && g_made->no_wifi) {
		st->line = T(S_MENU_NEEDS_WIFI);
	} else if (t->id == QUICK_BLUETOOTH && g_made->bt) {
		st->phase = QUICK_ON;
		st->line = T(S_MENU_ON_TITLE);
		name = g_made->headset;
	} else {
		return;
	}
	st->line_private = false;
	if (name && name[0]) quick_line_who(st, name);
}

static void state_of(app *a, quick_where where, const quick_tile *t, quick_state *st)
{
	memset(st, 0, sizeof *st);
	st->seconds = -1;
	t->state(a, where, st);
	if (g_made) made_state(t, st);
}

/* Whether the tile is there now, a picture's radio taken out with it */
static bool here(app *a, quick_where where, const quick_tile *t)
{
	if (g_made && g_made->no_wifi && (t->id == QUICK_WIFI || t->id == QUICK_WIFI_INFO)) return false;
	/* A picture can show a USB headset radio absent from the computer. */
	if (g_made && g_made->bt && where == QUICK_AT_HOME && plat_usb_port()->quick_usb) {
		if (t->id == QUICK_WIFI_INFO) return false;
		if (t->id == QUICK_BLUETOOTH) return true;
	}
	if (g_made && g_made->split && t->id == QUICK_GAMEVOL) return where == QUICK_OVER_GAME;
	return t->has(a, where);
}

/* MP4's track count includes films and books. Keep their original
 * MP4 shortcut, but give only a music library the first slot. */
static bool music_first(void)
{
	static unsigned checked;
	static bool music;

	if (!plat_usb_port()->quick_usb) return false;
	if (checked != g_mp4_gen + 1) {
		music = ml_count_kind(&g_mp4, ML_MUSIC) > 0;
		checked = g_mp4_gen + 1;
	}
	return music;
}

static const char *name_of(app *a, const quick_tile *t)
{
	const char *s = t->name_now ? t->name_now(a) : NULL;

	if (t->id == QUICK_SONG && music_first()) return T(S_MUSIC_MUSIC);
	if (g_made && g_made->no_wifi && t == &quick_tile_transfer) return T(S_QUICKRADIO_TRANSFER);

	return s && s[0] ? s : T(t->name);
}

/* The longest of the words a tile's state can say, by its lists */
static int listed_w(app *a, const quick_tile *t)
{
	int k, w, most = 0;

	for (k = 0; t->says && t->says[k] != S_COUNT; k++)
		if ((w = quick_word_w(T(t->says[k]))) > most) most = w;
	if (t->says_w && (w = t->says_w(a)) > most) most = w;
	if (t->kind == QUICK_KIND_SWITCH) {
		/* with no line of its own a wide switch says On or Off */
		if ((w = quick_word_w(T(S_MENU_ON_TITLE))) > most) most = w;
		if ((w = quick_word_w(T(S_MENU_OFF_TITLE))) > most) most = w;
	}
	/* a line that slides has a wide place, and none wider than that */
	if (t->slides_w) {
		const int room = quick_wide_say(canvas_w);

		if ((w = t->slides_w(a)) > room) w = room;
		if (w > most) most = w;
	}
	return most;
}

/* A line that the tile's lists do not hold, as it is now: its width, 0 for
 * none, for a listed one and for a name of a network or a headset, which
 * is no word (it slides in its room, as a game's name does) */
static int unlisted_w(app *a, const quick_tile *t, const quick_state *st)
{
	const int w = st->line && !st->line_private ? quick_word_w(st->line) : 0;

	if (t->slides_w && w <= t->slides_w(a)) return 0;
	return w > listed_w(a, t) ? w : 0;
}

/* What stands beside a tile's name, for its place: the switch or the meter,
 * and the longest word its state's line can be */
static void say_of(app *a, const quick_tile *t, const quick_state *st, quick_item *it)
{
	const int now = unlisted_w(a, t, st);

	it->gauge = st->phase != QUICK_UNSET && (t->kind == QUICK_KIND_SWITCH || (t->kind == QUICK_KIND_VALUE && st->max > 0));
	it->say_w = listed_w(a, t);
	if (now > it->say_w) it->say_w = now;
}

/* A tile as the layout takes it, measured in the language that is on */
static void item_of(app *a, const quick_tile *t, const quick_state *st, quick_item *it)
{
	*it = (quick_item){ .id = t->id, .level = t->kind == QUICK_KIND_LEVEL, .beside = t->beside,
	                      .song = t->kind == QUICK_KIND_SONG && (!plat_usb_port()->quick_usb || music_first()) };
	quick_measure(name_of(a, t), &it->name_w, &it->two_w);
	if (it->level) it->say_w = listed_w(a, t);
	else if (!it->song) say_of(a, t, st, it);
}

/* The tiles that are there now, in a new card's order, measured */
static int items_now(app *a, quick_where where, quick_item *items, unsigned *key)
{
	unsigned h = 2166136261u;
	int id, n = 0;

	h = h_int(h, (unsigned)canvas_w);
	h = h_int(h, (unsigned)canvas_h);
	for (id = 0; id < QUICK_TILES; id++) {
		const quick_tile *t = tile_of(id);
		quick_state st;
		quick_item *it;

		if (!t || t->hidden_first || !here(a, where, t)) continue;
		state_of(a, where, t, &st);
		it = &items[n++];
		item_of(a, t, &st, it);
		h = h_int(h, (unsigned)id);
		h = h_int(h, it->song);
		h = h_int(h, (unsigned)it->name_w);
		h = h_int(h, (unsigned)it->two_w);
		h = h_int(h, (unsigned)it->say_w);
		h = h_int(h, it->gauge);
	}
	*key = h;
	return n;
}

static void fill_snap(void)
{
	const quick_place *p = &V.plan.at[V.cur];

	tween_snap(&V.fx, (float)p->x);
	tween_snap(&V.fy, (float)p->y);
	tween_snap(&V.fw, (float)p->w);
	tween_snap(&V.fh, (float)p->h);
	V.was = -1;
}

/* The place of a tile; -1 for none */
static int place_with(quick_id id)
{
	int i;

	for (i = 0; i < V.plan.n; i++)
		if (V.plan.at[i].id == id) return i;
	return -1;
}

/* A song began or ended over the game: Volume's row is split with it, and
 * whole again, there and then. Asks what the launcher holds, so each pass can */
static bool split_changed(app *a, quick_where where)
{
	const quick_tile *t = quick_tiles[QUICK_GAMEVOL];

	return t && here(a, where, t) != (place_with(QUICK_GAMEVOL) >= 0);
}

static bool sheet_plan(const quick_item *items, int n, quick_plan *out)
{
	if (plat_usb_port()->quick_usb) return quick_usb_layout(canvas_w, canvas_h, items, n, out);
	return quick_layout(canvas_w, canvas_h, items, n, out);
}

/* A new sheet or illustration starts on the song, otherwise on USB.
 * Only a real opening consults the previous selection or a Files hint. */
static int opening_place(const quick_plan *plan)
{
	if (plan->usb && plan->n && plan->at[0].id != QUICK_SONG)
		for (int i = 0; i < plan->n; i++)
			if (plan->at[i].id == QUICK_TRANSFER) return i;
	return 0;
}

static int initial_focus(quick_where where)
{
	if (V.plan.usb) {
		if (where == QUICK_AT_HOME && hometoast_offers(TOASTART_CABLE, "SELECT") && usb_cable_here()) {
			const int files = place_with(QUICK_TRANSFER);
			if (files >= 0) return files;
		}
		if (V.plan.at[0].id != QUICK_SONG) {
			const int last = place_with(g_last_tile);
			if (last >= 0) return last;
		}
	}
	return opening_place(&V.plan);
}

static void remember_focus(void)
{
	const quick_id id = V.plan.at[V.cur].id;

	if (V.plan.usb && (id != QUICK_SONG || V.cur != 0)) g_last_tile = id;
}

/* The places, made again when the tiles there are or their widths changed
 * (a part put in, a longer word): the cursor stays on its tile if that is
 * still there, and goes from Game Volume to Volume if the mixer closes.
 * False with no tile at all. */
static bool plan_now(app *a, quick_where where)
{
	quick_item items[QUICK_TILES];
	quick_id on = g_planned && V.cur >= 0 && V.cur < V.plan.n ? V.plan.at[V.cur].id : QUICK_TILES;
	unsigned key;
	const int n = items_now(a, where, items, &key);
	int i;

	V.over_menu = g_made ? g_made->over_menu : sheet_over_menu();
	if (g_planned && key == g_plan_key && V.where == where) return V.plan.n > 0;
	/* The planner also returns its closest layout for an oversized name.
	 * Report the fault while leaving the available actions accessible. */
	if (!sheet_plan(items, n, &V.plan)) {
		const char *fault = quick_plan_fault(canvas_w, canvas_h, items, n, &V.plan);

		fprintf(stderr, "quick: %s (%d of %d controls)\n", fault ? fault : "layout failed", V.plan.n, n);
	}
	g_plan_key = key;
	g_planned = g_fresh = true;
	V.a = a;
	V.where = where;
	V.cur = opening_place(&V.plan);
	if (on == QUICK_GAMEVOL && place_with(on) < 0) on = QUICK_VOLUME;
	for (i = 0; i < V.plan.n; i++) {
		V.tile[i] = tile_of(V.plan.at[i].id);
		V.name[i] = name_of(a, V.tile[i]);
		if (V.plan.at[i].id == on) V.cur = i;
	}
	if (!V.plan.n) return false;
	fill_snap();
	tween_snap(&V.turn, (float)V.plan.at[V.cur].page);
	return true;
}

static void states_now(app *a, quick_where where)
{
	int i;

	for (i = 0; i < V.plan.n; i++) {
		state_of(a, where, V.tile[i], &V.st[i]);
		V.name[i] = name_of(a, V.tile[i]);
	}
}

/* The cursor to `place`: its fill glides there on the same page, and a
 * page's turn takes it along. A hold on the tile it leaves ends there. */
static void cursor_to(int place, int direction, unsigned now)
{
	const quick_place *p = &V.plan.at[place];

	if (place == V.cur) return;
	g_dir_from = -1;
	if (V.plan.at[V.cur].page == p->page) {
		V.was = V.cur;
		V.cur = place;
		tween_to(&V.fx, (float)p->x, DS_MS_QUICK, now);
		tween_to(&V.fy, (float)p->y, DS_MS_QUICK, now);
		tween_to(&V.fw, (float)p->w, DS_MS_QUICK, now);
		tween_to(&V.fh, (float)p->h, DS_MS_QUICK, now);
	} else {
		const int from = V.plan.at[V.cur].page;

		V.cur = place;
		fill_snap();
		tween_to(&V.turn, (float)p->page, DS_MS_MOVE, now);
		/* On wrap, slide across the seam by one page. Keep the
		 * destination canonical for the texture cache and the OSD. */
		if (direction) V.turn.from += (float)(p->page - from - direction);
	}
	if (g_open) remember_focus();
}

/* The tile on `page` nearest the cursor's height, at the side it comes in
 * from (`dx` +1: the left); -1 for no such page */
static int place_on(int page, int dx)
{
	const quick_place *c = &V.plan.at[V.cur];
	int i, best = -1;

	for (i = 0; i < V.plan.n; i++) {
		const quick_place *p = &V.plan.at[i];
		int d, bd;

		if (p->page != page) continue;
		if (best < 0) { best = i; continue; }
		d = p->y > c->y ? p->y - c->y : c->y - p->y;
		bd = V.plan.at[best].y > c->y ? V.plan.at[best].y - c->y : c->y - V.plan.at[best].y;
		if (d < bd || (d == bd && (dx > 0 ? p->x < V.plan.at[best].x : p->x > V.plan.at[best].x))) best = i;
	}
	return best;
}

/* The first tile of `page`, for L1 and R1 */
static int first_on(int page)
{
	int i;

	for (i = 0; i < V.plan.n; i++)
		if (V.plan.at[i].page == page) return i;
	return -1;
}

static int adjacent_page(int d)
{
	const int next = V.plan.at[V.cur].page + d;

	if (V.plan.usb && V.plan.pages > 1) return (next + V.plan.pages) % V.plan.pages;
	return next;
}

static void step(app *a, int dx, int dy, bool held, unsigned now)
{
	const quick_tile *t = V.tile[V.cur];
	int to;

	/* A level takes Left and Right itself, but only a press that went
	 * down on it: a hold that carried the cursor here from another tile
	 * stops here and changes nothing. */
	if (dx && !held) g_dir_from = V.cur;
	if (dx && t->step) {
		if (held && g_dir_from != V.cur) return;
		if (!t->step(a, dx, held) && !held) uisound_play(DS_SOUND_EDGE);
		return;
	}
	to = quick_step(&V.plan, V.cur, dx, dy);
	if (to < 0 && dx) to = place_on(adjacent_page(dx), dx);
	if (to < 0) {
		if (!held) uisound_play(DS_SOUND_EDGE);
		return;
	}
	cursor_to(to, dx, now);
	uisound_play(DS_SOUND_MOVE);
}

/* Before the level keys are read: Right held on a level's tile, where it went
 * down, is that level's own key held (levels_hold, src/levels.h), so the boost
 * past the top charges and opens there as under the key. And the level's bar
 * gone once its time is over, which the tile stands for and nothing else says
 * here (pill_is_tile): an empty boost closes then, as with the bar. */
static void level_held(const in_state *in)
{
	static bool bar;
	const quick_id id = V.plan.at[V.cur].id;
	const int kind_on = id == QUICK_BRIGHTNESS ? OSDBAR_BRIGHT : id == QUICK_VOLUME ? OSDBAR_VOLUME : 0;
	const bool was = bar;
	int kind = 0, level = 0;

	if (kind_on && in->down[IN_RIGHT] && g_dir_from == V.cur) levels_hold(kind_on);
	plat_osd_now(&kind, &level);
	bar = kind == OSDBAR_BRIGHT || kind == OSDBAR_VOLUME;
	if (was && !bar) levels_bar_gone();
}

static void page_turn(int d, unsigned now)
{
	const int to = first_on(adjacent_page(d));

	if (to < 0) {
		uisound_play(DS_SOUND_EDGE);
		return;
	}
	cursor_to(to, d, now);
	uisound_play(DS_SOUND_MOVE);
}

/* What a press answered, as the sheet's next move */
static quick_go answered(app *a, const quick_tile *t, quick_result res, unsigned now,
                         void (**after)(app *a, quick_where where))
{
	switch (res) {
	case QUICK_DONE:
		V.dip_at = now ? now : 1;
		uisound_play(DS_SOUND_ACCEPT);
		return GO_ON;
	case QUICK_ASK:
		if (!t->ask || !t->confirmed) break;
		do {
			quick_question q = { 0 };

			t->ask(a, V.where, &q);
			if (!q.text[0]) return answered(a, t, QUICK_DENIED, now, after);
			{
				const bool yes = confirm_ask_over(a, q.id, q.text, quick_over(), NULL);

				memset(&a->in, 0, sizeof a->in);
				if (!a->running || sheet_ends(a)) return GO_GONE;
				if (!yes) return GO_ON;
			}
			/* The services can change while a question is up. */
			res = t->confirmed(a, V.where);
		} while (res == QUICK_ASK);
		return answered(a, t, res, anim_now(), after);
	case QUICK_PAGE:
		return GO_GONE;
	case QUICK_PANEL:
		memset(&a->in, 0, sizeof a->in);
		return GO_ON;
	case QUICK_LEAVE:
		*after = t->after;
		uisound_play(DS_SOUND_ACCEPT);
		return GO_UP;
	case QUICK_DENIED:
		break;
	}
	uisound_play(DS_SOUND_DENY);
	return GO_ON;
}

static quick_go keys(app *a, unsigned now, void (**after)(app *a, quick_where where))
{
	in_state *in = &a->in;
	const quick_tile *t = V.tile[V.cur];
	int i;

	if (in->pressed[IN_BACK] || in->pressed[IN_SELECT] || in->pressed[IN_MENU]) {
		uisound_play(DS_SOUND_BACK);
		return GO_UP;
	}
	if (in->pressed[IN_L1]) page_turn(-1, now);
	if (in->pressed[IN_R1]) page_turn(+1, now);
	if (in_repeat_even(in, IN_UP)) step(a, 0, -1, !in->pressed[IN_UP], now);
	if (in_repeat_even(in, IN_DOWN)) step(a, 0, +1, !in->pressed[IN_DOWN], now);
	if (in_repeat(in, IN_LEFT)) step(a, -1, 0, !in->pressed[IN_LEFT], now);
	if (in_repeat(in, IN_RIGHT)) step(a, +1, 0, !in->pressed[IN_RIGHT], now);
	t = V.tile[V.cur];

	if (in->pressed[IN_ACCEPT]) {
		/* a tile at work takes no second press; a level has none */
		if (!t->press || V.st[V.cur].phase == QUICK_BUSY) {
			if (t->press) uisound_play(DS_SOUND_DENY);
			return GO_ON;
		}
		return answered(a, t, t->press(a, V.where), now, after);
	}
	if (in->pressed[IN_X]) {
		void (*page)(app *a, quick_where where) = quick_page_of(t, V.where);

		if (!page) {
			uisound_play(DS_SOUND_DENY);
			return GO_ON;
		}
		uisound_play(DS_SOUND_ACCEPT);
		page(a, V.where);
		return GO_BACK;
	}
	/* Y is the song's from every tile */
	if (in->pressed[IN_Y]) {
		for (i = 0; i < V.plan.n; i++)
			if (V.tile[i]->second) return answered(a, V.tile[i], V.tile[i]->second(a, V.where), now, after);
		uisound_play(DS_SOUND_DENY);
	}
	return GO_ON;
}

/* The sheet at rest as what stands behind a question over it */
static void over_backdrop(app *a, void *ctx, float scrim)
{
	(void)ctx;
	if (!g_open) {
		draw_shelf(a);
		ui_scrim_k(a->r, 0, scrim);
		return;
	}
	{
		/* at rest, also for a question asked while it came down */
		const float down = V.down;

		V.down = 1.0f;
		(void)quick_draw_ready(&V, 2, QUICK_MAKE_ALL);
		quick_draw_frame(&V, anim_now());
		V.down = down;
	}
	ui_scrim_k(a->r, V.where != QUICK_AT_HOME, scrim);
}

/* Whether the level the keys' pill shows has its tile on the page shown:
 * the tile is the pill then (DESIGN.md 11.6), and one level is not drawn
 * twice. The pill's time runs on, so one a press put up is on the home for
 * the rest of it when the sheet goes up. */
static bool pill_is_tile(void)
{
	const int shown = (int)lroundf(V.turn.to);
	int kind = 0, level = 0, i;
	quick_id id;

	plat_osd_now(&kind, &level);
	if (kind != OSDBAR_BRIGHT && kind != OSDBAR_VOLUME) return false;
	id = kind == OSDBAR_BRIGHT ? QUICK_BRIGHTNESS : QUICK_VOLUME;
	for (i = 0; i < V.plan.n; i++)
		if (V.plan.at[i].id == id && V.plan.at[i].page == shown) return true;
	return false;
}

static int g_look;          /* the theme the kept screen was drawn in */

/* The screen the sheet comes over, kept as one picture (sheet_under) */
static bool under_kept(void)
{
	g_look = theme_index();
	return quick_draw_open(&V, sheet_under);
}

/* POWER under a question over the sheet, or its yes: the way off of what the
 * sheet is over */
static menu_result over_power(app *a, void *ctx)
{
	(void)ctx;
	sheet_power(a);
	return MENU_DONE;
}

static const menu_style OVER = { .backdrop = over_backdrop, .on_power = over_power };

const menu_style *quick_over(void)
{
	return g_open ? &OVER : NULL;
}

bool quick_is_open(void)
{
	return g_open;
}

unsigned quick_opened(void)
{
	return g_opened;
}

void quick_door(bool open)
{
	g_door = open;
}

void quick_ask(void)
{
	g_asked = true;
}

bool quick_asked(void)
{
	const bool was = g_asked;

	g_asked = false;
	return was;
}

/* What the first frame of an opening shows, one texture a pass, in a pass
 * the player pressed nothing in; then a look once a second, for a state or
 * the clock's minute that changed. The other pages and tiles are made while
 * the sheet comes down, two a frame. */
bool quick_warm(app *a)
{
	static int run;     /* passes in a row with one more to make */
	const unsigned now = plat_now_ms();
	int b;

	if (!g_door || g_open || (int)(now - g_warm_at) < 0) return false;
	for (b = 0; b < IN_COUNT; b++)
		if (a->in.down[b] || a->in.pressed[b]) return false;
	/* A texture that will not make is not asked for pass after pass: at
	 * most this many in a second, which is more than a sheet has */
	if (plan_now(a, QUICK_AT_HOME) && ++run <= 2 * QUICK_TILES) {
		states_now(a, QUICK_AT_HOME);
		if (!quick_draw_ready(&V, 1, QUICK_MAKE_AHEAD)) return true;
	}
	run = 0;
	g_warm_at = now + HAS_EVERY_MS;
	return false;
}

void quick_scene(app *a, SDL_Rect stage, float down)
{
	static const struct { quick_id id; quick_phase phase; int level, max, step; } MADE[] = {
		{ QUICK_WIFI, QUICK_ON, 0, 0, 3 },      { QUICK_BLUETOOTH, QUICK_OFF, 0, 0, 0 },
		{ QUICK_BRIGHTNESS, QUICK_ON, 9, 11, 2 }, { QUICK_VOLUME, QUICK_ON, 12, 20, 2 },
		{ QUICK_NIGHT, QUICK_OFF, 0, 0, 0 },    { QUICK_RUMBLE, QUICK_ON, 2, 3, 0 },
		{ QUICK_LIGHTS, QUICK_ON, 0, 0, 0 },    { QUICK_LOCK, QUICK_OFF, 0, 0, 0 },
		{ QUICK_POWER, QUICK_OFF, 0, 0, 0 },
		{ QUICK_MUTE, QUICK_OFF, 0, 0, 0 },     { QUICK_TRANSFER, QUICK_OFF, 0, 0, 0 },
		{ QUICK_SHARE_SCREEN, QUICK_OFF, 0, 0, 0 },
	};
	enum { N = (int)(sizeof MADE / sizeof MADE[0]) };
	static quick_view S;
	static unsigned made_for;
	const bool usb = plat_usb_port()->quick_usb;
	const unsigned key = h_int(h_int(h_int(2166136261u, (unsigned)i18n_lang()), (unsigned)canvas_w), (unsigned)canvas_h);
	int i, k;

	if (g_open || stage.w <= 0 || stage.h <= 0) return;
	if (key != made_for || !S.plan.n) {
		quick_item items[N];
		int n = 0;

		for (k = 0; k < N; k++) {
			const quick_tile *t = tile_of(MADE[k].id);
			quick_state st = { .phase = MADE[k].phase, .max = MADE[k].max };

			if (!t) continue;
			if (usb) {
				if (t->id == QUICK_LIGHTS || t->id == (plat_has_rumble() ? QUICK_MUTE : QUICK_RUMBLE)) continue;
			} else if (t->id == QUICK_MUTE || t->id == QUICK_TRANSFER || t->id == QUICK_SHARE_SCREEN) continue;
			items[n] = (quick_item){ .id = t->id, .level = t->kind == QUICK_KIND_LEVEL };
			quick_measure(name_of(a, t), &items[n].name_w, &items[n].two_w);
			if (!items[n].level) {
				items[n].gauge = t->kind == QUICK_KIND_SWITCH || (t->kind == QUICK_KIND_VALUE && st.max > 0);
				if (t->kind == QUICK_KIND_SWITCH) {
					/* the made-up states say On and Off alone */
					const int on = quick_word_w(T(S_MENU_ON_TITLE)), off = quick_word_w(T(S_MENU_OFF_TITLE));

					items[n].say_w = on > off ? on : off;
				}
			}
			n++;
		}
		if (!sheet_plan(items, n, &S.plan)) fprintf(stderr, "quick: illustration layout failed\n");
		made_for = key;
	}
	if (!S.plan.n) return;
	S.a = a;
	S.where = QUICK_AT_HOME;
	S.cur = opening_place(&S.plan);
	S.was = -1;
	S.dip_at = 0;
	S.down = down < 0.0f ? 0.0f : down > 1.0f ? 1.0f : down;
	for (i = 0; i < S.plan.n; i++) {
		const quick_tile *t = tile_of(S.plan.at[i].id);

		S.tile[i] = t;
		S.name[i] = name_of(a, t);
		memset(&S.st[i], 0, sizeof S.st[i]);
		S.st[i].seconds = -1;
		for (k = 0; k < N; k++)
			if (MADE[k].id == t->id) {
				S.st[i].phase = MADE[k].phase;
				S.st[i].level = MADE[k].level;
				S.st[i].max = MADE[k].max;
				S.st[i].mark_step = MADE[k].step;
			}
	}
	tween_snap(&S.fx, (float)S.plan.at[S.cur].x);
	tween_snap(&S.fy, (float)S.plan.at[S.cur].y);
	tween_snap(&S.fw, (float)S.plan.at[S.cur].w);
	tween_snap(&S.fh, (float)S.plan.at[S.cur].h);
	tween_snap(&S.turn, 0.0f);
	quick_draw_scene(&S, stage, anim_now());
}

/* The place of the tile whose word is `w`; -1 for none */
static int place_of(const char *w)
{
	quick_id id = quick_id_parse(w);

	/* A picture of USB Cable shows the same tile the player would use. */
	if (id == QUICK_CABLE && V.plan.usb && usb_cable_here()) id = QUICK_TRANSFER;
	return place_with(id);
}

/* How many frames the sheet at rest is drawn in over eight seconds with the
 * cursor where it is, by the loop's own rule: a line that slides, or another
 * picture. `rest` of them come in the first second, before anything slides. */
static void paced_say(void)
{
	const int was = shot_phase;
	unsigned key = 0;
	int ms, frames = 0, rest = 0;

	for (ms = 0; ms < 8000; ms += 16) {
		unsigned k;

		shot_phase = ms;
		k = quick_draw_picture(&V, 0);
		if (ms && (k != key || quick_draw_slides(&V))) {
			frames++;
			rest += ms < 1000;
		}
		key = k;
	}
	shot_phase = was;
	fprintf(stderr, "quick-pace: on %s frames=%d rest=%d\n", quick_id_word(V.plan.at[V.cur].id), frames, rest);
}

static bool shot_now(app *a, int page, quick_where where, void (*under)(app *a), int down)
{
	unsigned now = anim_now();
	int at, i;

	if (!plan_now(a, where)) return false;
	if (page >= V.plan.pages) page = V.plan.pages - 1;
	if ((at = page > 0 ? first_on(page) : opening_place(&V.plan)) < 0) return false;
	V.cur = at;
	for (i = 0; g_made && g_made->level && i < V.plan.n; i++)
		if (V.plan.at[i].id == (g_made->level == OSDBAR_BRIGHT ? QUICK_BRIGHTNESS : QUICK_VOLUME)) V.cur = at = i;
	fill_snap();
	tween_snap(&V.turn, (float)V.plan.at[at].page);
	if (g_made && g_made->to) {
		const int from = place_of(g_made->from), to = place_of(g_made->to);

		if (from < 0 || to < 0 || V.plan.at[from].page != V.plan.at[to].page) return false;
		V.cur = from;
		fill_snap();
		tween_snap(&V.turn, (float)V.plan.at[from].page);
		now = 1000;
		cursor_to(to, 0, now);
		now += (unsigned)(DS_MS_QUICK * g_made->way / 100);
	}
	if (g_made && g_made->on) {
		if ((at = place_of(g_made->on)) < 0) return false;
		V.cur = at;
		fill_snap();
		tween_snap(&V.turn, (float)V.plan.at[at].page);
	}
	states_now(a, where);
	g_look = theme_index();
	if (!quick_draw_open(&V, under ? under : sheet_under)) return false;
	V.dip_at = 0;
	V.down = down > 0 && down < 100 ? (float)down / 100.0f : 1.0f;
	(void)quick_draw_ready(&V, 0, QUICK_MAKE_ALL);
	quick_draw_frame(&V, now);
	quick_draw_close();
	if (g_made && g_made->paced) paced_say();
	return true;
}

bool quick_shot(app *a, int page, const quick_made *made)
{
	bool ok;

	if (g_open) return false;
	g_made = made;
	ok = shot_now(a, page, made && made->game ? QUICK_OVER_GAME : QUICK_AT_HOME, made ? made->under : NULL,
	              made ? made->down : 0);
	g_made = NULL;
	/* the places a picture's states made are no handheld's */
	if (made) g_planned = false;
	return ok;
}

void quick_fit_report(app *a, bool red)
{
	static const char *const FORM[] = { "song", "wide", "small", "pill" };
	/* The handheld's own tiles, as a new card has them, and with no Wi-Fi;
	 * its tiles over a game; and every tile of the build, for a part that
	 * is put in later. The first and the last once more with a computer on
	 * the cable: USB Cable is there, and File Transfer is away. */
	static const struct { const char *name; quick_where where; bool own, no_wifi, cable; } CARD[] = {
		{ "own", QUICK_AT_HOME, true, false, false }, { "no-wifi", QUICK_AT_HOME, true, true, false },
		{ "game", QUICK_OVER_GAME, true, false, false }, { "build", QUICK_AT_HOME, false, false, false },
		{ "cable", QUICK_AT_HOME, true, false, true }, { "cable-build", QUICK_AT_HOME, false, false, true },
	};
	const lang was = i18n_lang();
	const bool usb = plat_usb_port()->quick_usb;
	int l, id, i, n, c;

	for (l = 0; l < LANG_COUNT; l++) {
		i18n_set((lang)l);
		for (c = 0; c < (int)(sizeof CARD / sizeof CARD[0]); c++) {
			quick_item items[QUICK_TILES];
			int loose[QUICK_TILES] = { 0 };
			quick_plan plan;
			const char *fault;
			bool ok;

			for (n = 0, id = 0; id < QUICK_TILES; id++) {
				const quick_tile *t = tile_of(id);
				quick_state st;

				if (!t || t->hidden_first) continue;
				if (usb) {
					if (id == QUICK_CABLE || id == QUICK_SSH) continue;
					/* A build with both radios, and one with Wi-Fi alone. */
					if (!CARD[c].own && id == (int)(CARD[c].cable ? QUICK_BLUETOOTH : QUICK_WIFI_INFO)) continue;
					if (id == (int)(plat_has_rumble() ? QUICK_MUTE : QUICK_RUMBLE)) continue;
				} else {
					if (id == QUICK_MUTE || id == QUICK_WIFI_INFO) continue;
					if (id == (int)(CARD[c].cable ? QUICK_TRANSFER : QUICK_CABLE)) continue;
				}
				if (CARD[c].own && id != (int)QUICK_CABLE && !t->has(a, CARD[c].where)) continue;
				if (CARD[c].no_wifi && (id == QUICK_WIFI || id == QUICK_WIFI_INFO)) continue;
				state_of(a, QUICK_AT_HOME, t, &st);
				item_of(a, t, &st, &items[n]);
				loose[id] = items[n].song || items[n].level ? 0 : unlisted_w(a, t, &st);
				if (red && !items[n].song && !items[n].level) {
					items[n].name_w += canvas_w;
					items[n].two_w += canvas_w;
				}
				n++;
			}
			if (!n) continue;
			ok = sheet_plan(items, n, &plan);
			fault = quick_plan_fault(canvas_w, canvas_h, items, n, &plan);
			fprintf(stderr, "quick-fit: %s card=%s plan tiles=%d placed=%d pages=%d ok=%d fault=%s\n",
			        lang_code((lang)l), CARD[c].name, n, plan.n, plan.pages, ok, fault ? fault : "none");
			for (i = 0; i < plan.n; i++) {
				const quick_place *p = &plan.at[i];
				const quick_item *it = NULL;
				int k;

				for (k = 0; k < n; k++)
					if (items[k].id == p->id) it = &items[k];
				if (!it) continue;
				/* `lost`: a switch in a wide place that is drawn as a small
				 * tile because its state's word has no room under its name,
				 * so the word is never said. `unlisted`: its line of now is
				 * longer than every word its tile lists. */
				fprintf(stderr, "quick-fit: %s card=%s tile %s form=%s w=%d name=%d two=%d say=%d gauge=%d lost=%d "
				        "unlisted=%d\n", lang_code((lang)l), CARD[c].name, quick_id_word(it->id), FORM[p->form], p->w,
				        it->name_w, it->two_w, it->say_w, it->gauge,
				        p->form == QUICK_FORM_SMALL && it->gauge && p->w >= QUICK_WIDE_W
				        && it->say_w > p->w - QUICK_WIDE_PAD, loose[it->id] > 0);
			}
		}
	}
	i18n_set(was);
}

void quick_forget(void)
{
	quick_draw_forget();
}

bool quick_open(app *a, quick_where where)
{
	void (*after)(app *a, quick_where where) = NULL;
	unsigned t0, has_at, last, up_at = 0;
	pace pc;
	int i;
	float up_from = 1.0f;
	bool power = false, gone = false;
	bool owed = false;   /* the pass before made a part of what is in sight */

	if (g_open) return false;
	/* before the places: a tile that reads once an opening is measured
	 * with what it shows */
	g_opened++;
	if (!plan_now(a, where)) return false;
	V.cur = initial_focus(where);
	fill_snap();
	tween_snap(&V.turn, (float)V.plan.at[V.cur].page);
	states_now(a, where);
	if (!under_kept()) return false;
	g_open = g_fresh = true;
	remember_focus();
	g_dir_from = -1;
	ram_idle_set(false);
	V.dip_at = 0;
	V.down = 0.0f;
	mq_reset(MQ_QUICK);
	/* The opening press is spent. The queue is read, not thrown away: POWER
	 * or a quit that came meanwhile must still act. */
	memset(&a->in, 0, sizeof a->in);
	uisound_play(DS_SOUND_ACCEPT);
	t0 = has_at = last = anim_now();
	pace_init(&pc, t0);

	for (;;) {
		unsigned now, key;
		bool moving, ready;

		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		tick_theme(a);
		dev_ssh_tick();
		now = anim_now();
		if (sheet_ends(a)) { gone = true; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power = true; gone = true; break; }
		/* The memory at its full clock before a press is acted on, as under a
		 * menu (src/menu_runner.c): a tile's page has a loop of its own */
		for (i = 0; i < IN_COUNT; i++)
			if (a->in.pressed[i] || a->in.down[i]) {
				ram_idle_set(false);
				break;
			}
		if (!up_at) level_held(&a->in);
		levels_keys(&a->in, BOOST_HIDE);

		if (!up_at) {
			const quick_go go = keys(a, now, &after);

			if (sheet_ends(a)) { gone = true; break; }
			/* MENU in a page or a question a tile opened closes every
			 * screen, and the sheet with them: the home's loop puts
			 * that word down */
			if (go == GO_GONE || menu_closing()) { gone = true; break; }
			if (go == GO_BACK) {
				/* B on a tile's page is one step back: the sheet, over
				 * the home as it is now */
				memset(&a->in, 0, sizeof a->in);
				g_opened++;
				if (where != QUICK_AT_HOME || !plan_now(a, where) || !under_kept()) {
					gone = true;
					break;
				}
				g_fresh = true;
				mq_reset(MQ_QUICK);
				now = last = has_at = anim_now();
			}
			if (go == GO_UP) {
				/* On a joint exit, replace the menu in the existing still
				 * before the first frame reveals the screen underneath. */
				if (a->in.pressed[IN_MENU] && !a->in.pressed[IN_BACK] &&
				    sheet_close_menu() && !under_kept()) break;
				up_at = now ? now : 1;
				up_from = V.down;
			}
		}
		/* A computer on the cable, said over the sheet as over a menu, with
		 * no button: its tile comes by itself */
		if (where == QUICK_AT_HOME) usb_computer_say(a, false);
		/* Appearance pressed, or Auto's hour: the home under the sheet is
		 * drawn again in the new theme, and all the frame shows with it */
		if (where == QUICK_AT_HOME && theme_index() != g_look) {
			if (!under_kept()) { gone = true; break; }
			g_fresh = true;
		}
		/* a part put in or taken out, once a second: its tile comes or goes */
		if (!up_at && (now - has_at >= HAS_EVERY_MS || split_changed(a, where))) {
			has_at = now;
			if (!plan_now(a, where)) { gone = true; break; }
		}
		states_now(a, where);
		/* the tape's reels turn while the song plays */
		for (i = 0; i < V.plan.n; i++)
			if (V.tile[i]->kind == QUICK_KIND_SONG && V.st[i].phase == QUICK_ON) V.played_ms += now - last;
		last = now;

		/* down in curtain, up in exit */
		if (up_at) {
			const float t = (float)(now - up_at) / (float)DS_MS_EXIT;

			if (t >= 1.0f) break;
			V.down = up_from * (1.0f - ds_in(t));
		} else {
			const float t = (float)(now - t0) / (float)DS_MS_CURTAIN;

			V.down = t >= 1.0f ? 1.0f : ds_out(t);
		}
		/* With new places, all that the frame shows is made in it; then
		 * two a frame, what is on the screen first: a press changes a
		 * page and the tile under the cursor, a level its two pills. */
		if (g_fresh) ready = quick_draw_ready(&V, 0, QUICK_MAKE_SIGHT) && quick_draw_ready(&V, 2, QUICK_MAKE_ALL);
		else ready = quick_draw_ready(&V, 2, QUICK_MAKE_ALL);
		g_fresh = false;
		/* A frame only when the picture changed or something moves
		 * (src/pace.h): a sheet left open costs what an open menu does */
		moving = up_at || V.down < 1.0f || !ready || owed || levels_moving() || tween_moving(&V.turn, now) ||
		         tween_moving(&V.fx, now) || tween_moving(&V.fy, now) || tween_moving(&V.fw, now) ||
		         tween_moving(&V.fh, now) || quick_draw_slides(&V);
		/* what the next pass makes is in no frame yet: one more follows it */
		owed = !ready;
		key = quick_draw_picture(&V, now);
		if (!pace_due(&pc, key, now, PACE_NEVER, moving || pace_busy(a))) {
			ram_idle_set(pace_ram_idle(&pc, now));
			/* a song's reels and a switch at work step by themselves */
			plat_input_wait(pace_rest(&pc, now, PACE_NEVER, 30));
			continue;
		}
		ram_idle_set(false);
		pace_drawn(&pc, key, now);
		quick_draw_frame(&V, now);
#ifdef ZYPEROS_DESK
		desk_note_focus(T(S_QUICK_NAME), V.cur, V.name[V.cur]);
#endif
		/* a frame without the pill still gets what is over every screen
		 * (plat_overlay_present, in the present) */
		if (!up_at && !pill_is_tile()) plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}

	g_open = false;
	quick_draw_close();
	memset(&a->in, 0, sizeof a->in);
	redraw_now();
	if (power) sheet_power(a);
	else if (after && a->running && !gone) after(a, where);
	return true;
}
