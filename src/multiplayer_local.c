/* SPDX-License-Identifier: GPL-3.0-only */
/* A fresh match, on this handheld or with another one. The resident owns the
 * screen between RESUME and PAUSED/EXIT. Of a single-player session only the
 * battery save of a DS's own game is used (own_save). */
#include "multiplayer_local.h"
#include "hometoast.h"
#include "multiplayer_panel.h"
#include "multiplayer_screen.h"
#include "aout_route.h"
#include "bgm.h"
#include "card2_shelf.h"
#include "ctl_channel.h"
#include "dlq.h"
#include "dsv.h"
#include "levels.h"
#include "linked_screen.h"
#include "ingame_screen.h"
#include "launch_screen.h"
#include "lidrun.h"
#include "menukeys_screen.h"
#include "mp4c.h"
#include "osdbar.h"
#include "panel.h"
#include "platform.h"
#include "shelfbuild.h"
#include "stats.h"
#include "sync_screen.h"
#include "syncd.h"
#include "zypernet/launcher/browser.h"
#include "zypernet/launcher/device.h"
#include "rmtree.h"
#include "uisound.h"
#include "zyperdraw.h"
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static void clear_input(app *a)
{
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}

/* The two players meet in the game: in a DS's own wireless lobby, in a Game
 * Boy's two-player mode. Wait for the first visible frame and a free overlay.
 * Keep the request here, not in the queue, so stopping behind an alert cannot
 * leak a tip into the next game. */
static enum { TIP_NONE, TIP_RADIO, TIP_LINK } tip;

void multiplayer_link_tip(void) { tip = TIP_LINK; }

void multiplayer_local_tick(void)
{
	if (!tip || !g_ctl_game.on || g_ctl_game.paused || g_ctl_game.stopping ||
	    plat_resident_stop_asked() || !plat_resident_has_picture()) return;
	if (g_nq.n || (int32_t)(plat_now_ms() - g_nq.busy_until) < 0) return;
	notice_queue_art(NQ_SET, 4000, tip == TIP_LINK ? TOASTART_LINK : TOASTART_WIFI_3, TOAST_PLAIN,
	                 T(S_MULTIPLAYER_ROW), T(tip == TIP_LINK ? S_MULTIPLAYER_LINK_TIP : S_MULTIPLAYER_RADIO_TIP));
	tip = TIP_NONE;
}

static match_play g_play;
static bool g_playing;

const match_play *match_playing(void)
{
	return g_playing ? &g_play : NULL;
}

bool match_temporary(void) { return g_playing && !g_play.own_saves; }

void match_linked(bool on, bool own)
{
	if (own) {
		g_play = (match_play){ .sys = -1, .match = GM_MATCH_LINKED, .own_saves = true };
		g_playing = on;
	} else if (g_playing) g_play.match = on ? GM_MATCH_LINKED : GM_MATCH_HERE;
	if (!on) tip = TIP_NONE;
}

void multiplayer_match_tick(void)
{
	linked_tick();
	/* Every menu and page over the match goes, at once and at each pass, as
	 * one that has one of its own over it takes the word back as it opens:
	 * as px2-open's quit closes them (g_ctl_close_menu), and with nothing
	 * sent, for the game has ended. match() says why. */
	if (g_playing && g_play.match != GM_MATCH_HERE && g_ctl_game.paused && plat_resident_match_over())
		g_ctl_close_menu = g_menu_closing = true;
}

/* This game waits: the other handheld's menu is open, or the link between the
 * two is broken (`away`), for `left` seconds more at most */
static void held_panel(app *a, SDL_Texture *bg, bool cable, bool away, unsigned left, float k)
{
	paused_backdrop(a, bg, k);
	/* a match says no name of the other handheld's */
	if (away) multiplayer_panel_away(a, cable, left);
	else multiplayer_panel_held(a, T(S_MULTIPLAYER_HELD), T(S_LINK_HELD_LINE), cable, true);
#ifdef ZYPEROS_DESK
	desk_note_focus(T(S_MULTIPLAYER_ROW), -1, T(away ? S_LINK_LOST : S_MULTIPLAYER_HELD));
#endif
}

#ifdef ZYPEROS_DESK
void multiplayer_held_shot(app *a)
{
	held_panel(a, NULL, false, false, 0, 1.0f);
}

void multiplayer_away_shot(app *a, bool cable)
{
	multiplayer_panel_aged(1000);   /* the plug is out */
	held_panel(a, NULL, cable, true, 105, 1.0f);
}

void multiplayer_match_shot(int sys, const game_entry *game, gm_match match)
{
	g_play = (match_play){ .sys = sys, .game = game, .match = match };
	g_playing = true;
}
#endif

/* A DS's radio has no word for a menu: with a link that is good, a game that
 * stands for longer than any answer takes (HELD_STANDS_MS) is one whose player
 * has the menu open. */
/* What the page says now, from what it said */
typedef enum { PAGE_NONE, PAGE_HELD, PAGE_AWAY } held_page;
static held_page page_now(mp_session *pair, held_page was)
{
	if (mp_away(pair)) return mp_since(pair) >= HELD_SHOWS_MS ? PAGE_AWAY : was;
	/* A link that is back is the page's end, or the other player has the menu open */
	if (plat_resident_other_menu()) return PAGE_HELD;
	return mp_since(pair) >= HELD_STANDS_MS && (was == PAGE_NONE || pair->profile->transport == MP_RADIO) ? PAGE_HELD : was;
}

/* Over the game while the other handheld's menu is open or the link is broken,
 * until the two go on. MENU opens this one's own menu, and from there this
 * player says when it goes on; X is Quit, as in a linked game. Nobody asked
 * for the page, so a button that the game had does nothing on it. */
typedef enum { HELD_ON, HELD_MENU, HELD_QUIT } held_end;

static held_end held_match(app *a, SDL_Texture *bg, mp_session *pair)
{
	const int lv = panel_open();
	const bool cable = zn_player_way() == ZN_WAY_CABLE;
	held_end end = HELD_QUIT;
	held_page page = PAGE_NONE;
	usbpower_guard guard;
	float k;

	clear_input(a);
	ask_guard_start(a, &guard);
	while (a->running && !want_quit && !plat_resident_stop_asked()) {
		plat_input_poll(&a->in);
		/* Neither is an answer to the page, so each counts at once */
		levels_keys(&a->in, BOOST_HIDE);
		const bool menu = a->in.pressed[IN_MENU];
		ask_settle(a, &guard);
		mp4_poll();
		ui_sounds_follow();
		const match_word word = plat_resident_match_word();
		if (word == MATCH_BACK) { end = HELD_ON; break; }
		if (word == MATCH_OVER) {
			/* News for a player who waited with no button: Auto Off's time
			 * starts there, and does not end with the wait */
			a->idle.started = false;
			break;
		}
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { plat_note_power_pressed(); break; }
		if (menu) { end = HELD_MENU; break; }
		if (a->in.pressed[IN_X] && page != PAGE_NONE) { uisound_play(DS_SOUND_ACCEPT); break; }
		const held_page was = page;
		page = page_now(pair, was);
		if (page == PAGE_NONE) {
			/* The game's picture stands, and the way comes again meanwhile */
			tick_theme(a);
			ui_frame_rest(8);
			continue;
		}
		if (page != was && page == PAGE_AWAY) multiplayer_panel_fresh();        /* what was between them goes now */
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		held_panel(a, bg, cable, page == PAGE_AWAY, mp_away_left(pair), k);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	g_tiles_hints = true;
	panel_close(a, lv, true);
	clear_input(a);
	return end;
}

static void held_over_game(app *a, mp_session *pair)
{
	SDL_Texture *bg = load_paused(a->r);
	const held_end end = held_match(a, bg, pair);

	if (end == HELD_ON) game_go_on(a, bg);
	if (bg) SDL_DestroyTexture(bg);
	/* Once MENU is pressed here, this player's menu holds the two games as
	 * the other one's does */
	if (end == HELD_MENU && plat_resident_line("PAUSE")) game_menu(a);
	else if (end != HELD_ON && !plat_resident_match_over()) gm_quit();
}

/* The match's first frame: what asked for it stays on the panel until then */
static bool resume_match(void)
{
	int vol = plat_volume_get(), bri = plat_brightness_get();
	uisound_release();
	plat_resident_line("SETMUTE\ton=%d", plat_muted() ? 1 : 0);
	plat_resident_line("SETSPEAKERQUIET\ton=%d", plat_speaker_quiet_on() ? 1 : 0);
	if (!plat_resident_line("RESUME")) return false;
	if (vol >= 0) plat_resident_line("SETLEVEL\tkind=volume\tindex=%d\tcount=%d\tboost=%d",
	                                vol, PLAT_VOL_MAX + 1, levels_boost(OSDBAR_VOLUME));
	if (bri >= 0) plat_resident_line("SETLEVEL\tkind=brightness\tindex=%d\tcount=%d\tboost=%d",
	                                bri, PLAT_BRIGHT_MAX + 1, levels_boost(OSDBAR_BRIGHT));
	return true;
}

static bool setup(app *a, const system_cfg *s, const game_entry *g, const mp_profile *p, mp_local_mode mode, zn_path *ready)
{
	switch (mode) {
	case MP_PHONE: return multiplayer_stream(a, s, g, p->core, ready);
	case MP_USB:   return plat_usb_pad() > 0 && zn_usb_set(true) && plat_usb_pad() > 0;
	case MP_TURNS: return zn_same_set(true);
	case MP_WIRELESS: return true;
	}
	return false;
}

/* This one's game says that the other one is gone: by its player, or the link */
static const char *gone(mp_session *pair) { return T(mp_left(pair) ? S_MULTIPLAYER_CLOSED : S_LINK_SAID_LOST); }

/* Why there is no match, or no more: for a message, NULL for none */
static const char *ended(int result, mp_session *pair)
{
	if (result == RES_EXIT) {
		if (plat_resident_crashed()) return T(S_MULTIPLAYER_SAID_CONTENT);
		if (!pair) return NULL;
		if (linked_left()) return T(S_MULTIPLAYER_CLOSED);
		return plat_resident_linklost() ? gone(pair) : plat_resident_differs() ? T(S_MULTIPLAYER_SYNC) : NULL;
	}
	if (result != RES_DEAD) return NULL;
	const char *code = pair ? plat_resident_error() : "";
	if (!strcmp(code, "left")) return NULL;
	if (!strcmp(code, "linklost")) return gone(pair);
	return T(!strcmp(code, "differs") ? S_MULTIPLAYER_SAID_CORE : S_MULTIPLAYER_SAID_CONTENT);
}

/* The player's own DS game in a match. Each DS is a whole console, so it plays
 * from its player's save as it does alone, and what a start does for that save
 * (launch_on, src/launch_screen.c) is done for this one: a DraStic save taken
 * over, two saves of Sync's asked about, and Sync still while the game has it. */
typedef struct {
	game_entry game;       /* a copy: a question can move the shelves */
	char tag[CFG_STR], folder[CFG_STR], saves[CFG_STR * 2 + 256];
	bool held;             /* Sync waits for this game */
} own_save;

/* False when the match is not to start; the player knows why */
static bool own_find(app *a, const game_entry *g, const char *tag, own_save *o)
{
	char flat[LIB_PATH];
	int at;

	*o = (own_save){ .game = *g };
	snprintf(o->tag, sizeof o->tag, "%s", tag);
	snprintf(flat, sizeof flat, "%s/Saves", P_CARD);
	dsv_import(flat, o->game.file);
	if ((at = sys_at_tag(a, tag)) < 0 || !sync_before_entry(a, at, &o->game) || (at = sys_at_tag(a, tag)) < 0) return false;
	snprintf(o->folder, sizeof o->folder, "%s", game_folder(&a->sys.systems[at], &o->game));
	sync_entry_dir(a, at, &o->game, o->saves, sizeof o->saves);
	return true;
}

/* The match's file under the name of the player's own in `dir`, as that name
 * is the save's */
static bool own_link(const own_save *o, const char *dir, const char *rom, char *out, size_t n)
{
	const char *slash = strrchr(o->game.file, '/'), *name = slash ? slash + 1 : o->game.file;
	const char *dot = strrchr(name, '.');
	const int stem = dot ? (int)(dot - name) : (int)strlen(name);
	const int k = snprintf(out, n, "%s/%.*s%s", dir, stem, name, strrchr(rom, '.'));

	return k > 0 && (size_t)k < n && !symlink(rom, out);
}

/* From here on nothing but the game writes its save, until own_over */
static bool own_hold(app *a, int at, own_save *o)
{
	sync_entry_note(a, at, &o->game);
	o->held = true;
	sync_game_begin(a);
	(void)srm_lost_take();
	return sync_stands(false);      /* a match has no state */
}

static void own_over(own_save *o)
{
	if (!o->held) return;
	o->held = false;
	stats_end(NULL, plat_now_ms());
	syncd_game_end(o->folder);
}

/* `pair`: with the other handheld of this session, by the DS's radio or with
 * the same game on both; NULL for a match on this one alone */
static bool match(app *a, const system_cfg *s, const game_entry *g, mp_local_mode mode, zn_path *ready, mp_room *room)
{
	const mp_session *pair = room ? &room->session : NULL;
	const mp_profile *p = pair ? pair->profile : mp_system(s->tag);
	const bool radio = pair && p && p->transport == MP_RADIO, cable = pair && p && p->cable, dual = g_game_dual;
	char core[1024], rom[LIB_PATH * 2], dir[] = "/tmp/zypernet-local.XXXXXX", keys[1600], map[320], pause[sizeof dir + 16];
	mp_launch run;
	int rn, cn, sys, lent = -1;
	bool played = false, stopping = false;
	const char *error = T(S_MULTIPLAYER_SAID_CONTENT);
	bool pad = false;        /* it is that no USB controller is plugged in */
	const char *about = NULL;        /* the game that did not start, by its name */
	bool left = false;       /* ...that the other player went: an event, no fault of anything */
	unsigned waited;
	const bool own = radio && g;
	own_save mine = { .held = false };

	const bool n64 = p && !strcmp(p->tag, "N64");
	if (!p || (!pair && (p->transport == MP_RADIO || !mp_supported(s->tag, g->file))) ||
	    (mode == MP_TURNS && (p->transport != MP_SHARED || n64)) ||
	    (mode == MP_PHONE && !plat_guests())) goto failed;
	if (mode == MP_USB && plat_usb_pad() <= 0) { error = T(S_MULTIPLAYER_SAID_USB); pad = true; goto failed; }
	/* A tab or a line break must not introduce another RUN key. */
	if (pair) {
		if (!mp_command(pair, P_ROOT, &run)) goto failed;
		cn = snprintf(core, sizeof core, "%s", run.core);
		rn = snprintf(rom, sizeof rom, "%s", run.game);
	} else {
		cn = snprintf(core, sizeof core, "%s/cores/%s", P_ROOT, p->library);
		rn = snprintf(rom, sizeof rom, "%s/%s/%s", game_roms_root(s, g), game_folder(s, g), g->file);
	}
	if (cn <= 0 || (size_t)cn >= sizeof core || rn <= 0 || (size_t)rn >= sizeof rom ||
	    strpbrk(rom, "\t\r\n") || strpbrk(core, "\t\r\n")) goto failed;
	if (!plat_resident_await(1000, &waited) && !plat_resident_start()) goto failed;
	/* An older resident ignores unknown RUN fields. Do not start a match
	 * unless this one explicitly supports temporary save isolation. */
	if (!plat_resident_temporary() || (pair && !cable && !(radio ? plat_resident_radio() : plat_resident_match()))) { error = T(S_MULTIPLAYER_SAID_CORE); goto failed; }
	if (own) {
		if (!plat_resident_battery()) { error = T(S_MULTIPLAYER_SAID_CORE); goto failed; }
		if (!own_find(a, g, p->tag, &mine)) { error = NULL; goto failed; }
		g = &mine.game;
		if (strpbrk(mine.saves, "\t\r\n") || strpbrk(g->file, "\t\r\n")) goto failed;
	}
	if (!mkdtemp(dir)) goto failed;

	/* What the menus over it are about: the game's system here, or for one
	 * that has no game of it, and so no shelf, the system alone */
	sys = sys_at_tag(a, p->tag);
	if (sys < 0) sys = lent = sys_lend(a, p->tag);
	if (sys < 0) goto done;
	s = &a->sys.systems[sys];
	g_play = (match_play){ .sys = sys, .game = g, .match = radio ? GM_MATCH_RADIO : pair ? GM_MATCH_LINKED : GM_MATCH_HERE,
	                       .own_battery = own };
	g_playing = true;
	g_game_dual = radio;
	gm_mem_reset();

	/* No resume, exit state, card frame, achievements, cheats or quick slot.
	 * Diatom scopes both the cartridge and the core's own saves to dir, but
	 * for the battery save of the player's own game. */
	multiplayer_quick_clear();
	if (own) {
		char name[sizeof rom];

		if (!own_link(&mine, dir, rom, name, sizeof name)) goto done;
		rn = snprintf(rom, sizeof rom, "%s", name);
	}
	if (radio)
		snprintf(keys, sizeof keys, "paused=1\ttemporary=1\tscreens=2\tradio=%s\tseat=%d\tsaves=%s%s%s",
		         run.socket, pair->host ? 0 : 1, dir, own ? "\tbattery=" : "", own ? mine.saves : "");
	else if (pair && !cable)
		snprintf(keys, sizeof keys, "paused=1\ttemporary=1\tmatch=%s\tsystem=%s\tseat=%d\tsaves=%s",
		         run.socket, p->system, pair->host ? 0 : 1, dir);
	else if (cable)          /* loadhold: how long its wait for the other game is before the page that says so */
		snprintf(keys, sizeof keys, "paused=1\ttemporary=1\tloadhold=%d\tsaves=%s", DS_MS_HOLD_LOAD, dir);
	else snprintf(keys, sizeof keys, "paused=1\ttemporary=1\tsaves=%s", dir);
	/* The player's look and buttons, as in any game of the system */
	game_match_keys(s, g ? g->file : "", keys, sizeof keys, map, sizeof map);
	plat_resident_run_keys(keys);
	plat_resident_map(map);
	/* The frame that a pause stops at, for what is drawn over it: in the
	 * match's own folder, gone with it */
	snprintf(pause, sizeof pause, "%s/pause.bmp", dir);
	if (own && !own_hold(a, sys, &mine)) { about = mine.game.title; error = T(S_LAUNCH_COULDNT_START); goto done; }
	uisound_release();
	bgm_hold(BGM_HOLD_GAME, true);
	aout_before_launch();
	plat_resident_quiet(aout_game_quiet(mp4c_playing()));
	if (!plat_resident_send(&(plat_game_run){ .tag = p->tag, .core = core, .rom = rom, .preview = pause })) {
		plat_resident_run_keys("");
		goto done;
	}
	g_ctl_game = (ctl_game_state){ .on = true, .since = (long)time(NULL) };
	snprintf(g_ctl_game.tag, sizeof g_ctl_game.tag, "%s", p->tag);
	snprintf(g_ctl_game.core, sizeof g_ctl_game.core, "%s", cable ? p->cable : p->core);
	snprintf(g_ctl_game.name, sizeof g_ctl_game.name, "%s", s->name);
	memcpy(g_ctl_game.path, rom, (size_t)rn + 1);
	screen_shader_apply();
	game_look_send(a, sys);
	dlq_game(true);
	game_idle_say(a);
	/* For paused=1 PAUSE terminates the startup commands. Without it
	 * Diatom still waits for setup and never hands the screen back. */
	if (!plat_resident_line("PAUSE")) {
		stopping = true;
		plat_resident_line("STOP");
	} else error = NULL;
	int result;
	while ((result = plat_resident_wait()) == RES_PAUSED) {
		const char *why = plat_resident_paused_for();
		/* The game had the screen since the last panel: none is there to
		 * leave before this one comes */
		g_snap->ok = false;
		g_ctl_game.paused = true;
		levels_game_paused(true);
		if (stopping || !a->running || want_quit || plat_run_power_pressed() || !strcmp(why, "quit")) {
			stopping = true;
			if (!plat_resident_stop_asked()) gm_quit();
		} else if (!played && cable) {
			/* Its first frame waits for the cable, as the other one's does */
			SDL_Texture *bg = load_paused(a->r);

			played = linked_copy(a, bg, room, dir) && resume_match();
			stopping = !played;
			if (stopping && !plat_resident_stop_asked()) gm_quit();
			if (bg) SDL_DestroyTexture(bg);
		} else if (!played) {
			bool go = pair || setup(a, s, g, p, mode, ready);
			if (!go && mode != MP_PHONE) error = T(mode == MP_USB ? S_MULTIPLAYER_SAID_USB : S_MULTIPLAYER_SAID_FAILED);
			pad = !go && mode == MP_USB;
			/* Over before it began: the other handheld is gone */
			if (!pair || !plat_resident_match_over()) {
				played = go && !plat_resident_stop_asked() && resume_match();
				if (played && radio && !strcmp(p->tag, "NDS")) tip = TIP_RADIO;
				if (played && own) stats_begin(p->tag, g->file, plat_now_ms());
				stopping = !played;
				if (stopping && !plat_resident_stop_asked()) gm_quit();
			}
		}
		/* From here as over every game (src/launch_screen.c) */
		else if (!strcmp(why, "lock")) game_lock(a);
		else if (!strcmp(why, "power")) { mk_lock_by_power(); game_lock(a); }
		else if (!strcmp(why, "quick")) game_sheet(a);
		else if (!strcmp(why, "lid")) game_lid(a);
		else if (cable && linked_holds(why)) linked_hold(a, why);
		else if (pair && !strcmp(why, "link")) held_over_game(a, &room->session);
		else game_menu(a);
		levels_game_paused(false);
		g_ctl_game.paused = false;
	}
	tip = TIP_NONE;
	const char *last = ended(result, room ? &room->session : NULL);
	if (cable) linked_end(a);
	if (last) { error = last; pad = false; left = last == T(S_MULTIPLAYER_CLOSED); }
	if (!pair) {
		zn_game_over();
		zn_browser_stop();
	}
	dlq_game(false);
	g_ctl_game = (ctl_game_state){0};
	g_ctl_close_menu = g_menu_closing = false;
	screen_shader_apply();
done:
	own_over(&mine);
	g_playing = false;
	g_game_dual = dual;
	sys_lent_back(a, lent);
	aout_on_shelf();
	bgm_hold(BGM_HOLD_GAME, false);
	if (!rm_tree(dir)) perror("multiplayer: temporary save directory");
	present_ground(a);
	clear_input(a);
	if (plat_run_power_pressed()) {
		if (!pair && a->running && !want_quit) power_off(a);
		return played;
	}
failed:
	if (!error || !a->running || want_quit) return played;
	/* Of a match with another handheld it answers no press, so the wait
	 * for the guest's own Wi-Fi goes before it and not in its place */
	if (about) hometoast_about(TOASTART_CARD, TOAST_FAILED, about, error, !pair);
	else
		hometoast_sentences(pad ? TOASTART_PAD : TOASTART_TWO_HANDHELDS,
		                    pad ? TOAST_WARNING : left ? TOAST_PLAIN : TOAST_FAILED, error, !pair);
	return played;
}

bool multiplayer_local(app *a, const system_cfg *s, const game_entry *g, mp_local_mode mode, zn_path *ready)
{
	return mode != MP_WIRELESS && match(a, s, g, mode, ready, NULL);
}

bool multiplayer_wireless(app *a, mp_room *room, const game_entry *game)
{
	const mp_session *s = &room->session;
	const bool saves = zn_own_saves(s->profile);

	if (!s->host && (!saves || s->own == MP_COPY)) game = NULL;
	zn_match_room(room);
	const bool played = match(a, NULL, game, MP_WIRELESS, NULL, room);
	zn_match_way(NULL);
	/* As after any game that was played from its save (src/launch_screen.c) */
	if (game && saves) {
		const bool lost = srm_lost_take();

		if (played) refresh_recents_shelf(a);
		if (lost) srm_lost_say();
	}
	return played;
}
