/* SPDX-License-Identifier: GPL-3.0-only */
#include "linked_screen.h"

#include "aout_route.h"
#include "ctl_channel.h"
#include "game_menu.h"
#include "hometoast.h"
#include "ingame_screen.h"
#include "levels.h"
#include "keyhints.h"
#include "mp4c.h"
#include "multiplayer_local.h"
#include "multiplayer_panel.h"
#include "multiplayer_screen.h"
#include "panel.h"
#include "platform.h"
#include "uisound.h"
#include "usbpower.h"
#include "zyperdraw.h"
#include "zypernet/launcher/browser.h"
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

static mp_room g_mine;       /* the room of the player's own game */
static struct {
	mp_room *room;           /* NULL: no linked game */
	bool starts, on, copy, told, left;
	bool breaks;             /* this game is asked to stand, for the link is broken */
	bool refused;            /* the game did not take the cable's new end */
	bool host, cable;
	char tag[CFG_STR], rom[LIB_PATH * 3], title[LIB_NAME], other[32];
} g;

bool linked_starts(const char *rom) { return g.starts && (!rom || !strcmp(rom, g.rom)); }
bool linked_on(void) { return g.on; }
bool linked_left(void) { return g.left; }

static void clear_input(app *a)
{
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}

static bool leaves(app *a) { return !a->running || want_quit || plat_run_power_pressed() || plat_resident_stop_asked(); }

/* ---- the cable, in and out ---------------------------------------------- */

/* This end goes to the core, which has read nothing from it yet */
static bool cable_in(app *a)
{
	mp_session *s = &g.room->session;
	char body[96];

	(void)mp_linked(s);
	if (!plat_resident_link(s->link)) {
		fprintf(stderr, "linked: the game did not take the cable\n");
		return false;
	}
	g.on = true;
	g.left = g.breaks = g.refused = false;
	g.host = s->host;
	g.cable = g.room->path.way == ZN_WAY_CABLE;
	snprintf(g.other, sizeof g.other, "%s", s->other);
	if (!g.copy) {
		/* What it brings when the two meet again */
		const game_entry *e = under_game(a);

		snprintf(g.tag, sizeof g.tag, "%s", g_ctl_game.tag);
		snprintf(g.rom, sizeof g.rom, "%s", g_ctl_game.path);
		snprintf(g.title, sizeof g.title, "%s", e ? e->title : g.tag);
	}
	zn_match_room(g.room);
	match_linked(true, !g.copy);
	snprintf(body, sizeof body, T(S_LINK_LINKED_WITH), g.other);
	notice_queue_art(NQ_SET, 3000, TOASTART_LINK, TOAST_PLAIN, T(S_MULTIPLAYER_ROW), body);
	if (!g.told) multiplayer_link_tip();     /* once: linked again, the two know */
	g.told = true;
	fprintf(stderr, "linked: with %s%s\n", g.other, g.copy ? ", a copy of its game" : "");
	return true;
}

static void cable_out(app *a)
{
	g.on = false;
	zn_match_way(NULL);
	multiplayer_room_close(a, g.room);
}

/* ---- the other one is gone: what next ------------------------------------
 *
 * Multiplayer's page with the two handhelds and what was between them, and two
 * answers, the selected one's line under them. Link Again is first, the cursor
 * is on it and B is it: the one that loses nothing. Keep Playing goes on alone,
 * as a Game Boy whose cable is pulled, which some games do not survive; a copy
 * of the other one's game is for the match alone, and has Quit there. X is Quit
 * from either, as in the in-game menu.
 *
 * The other player who ended the match is no lost link, and the page says that
 * one left. A copy has no question then: its match is over, as any other one. */
enum { LOST_AGAIN, LOST_ALONE, LOST_QUIT, LOST_ROWS };

#define LOST_SHOWN 2

static void lost_show(app *a, const int ids[LOST_SHOWN], int sel)
{
	static const char *const art[LOST_ROWS] = { "two-handhelds", "play-on", "quit" };
	static const str_id words[LOST_ROWS][2] = {
		{ S_LINK_AGAIN, S_LINK_AGAIN_LINE }, { S_LINK_ALONE, S_LINK_ALONE_LINE }, { S_GAMEMENU_QUIT, S_LINK_QUIT_LINE }
	};
	const key_hint keys[] = { { "A", T(S_KEYHINT_CHOOSE) }, { "B", T(S_LINK_AGAIN) }, { "X", T(S_GAMEMENU_QUIT) } };
	menu_row rows[MP_FIRST + LOST_SHOWN] = {0};

	/* No keys while the question takes none yet (ask_settle) */
	rows[MP_HEAD] = (menu_row){ T(g.left ? S_MULTIPLAYER_CLOSED : S_LINK_LOST), g_tiles_hints ? keyhints_legend(keys, 3) : "", false };
	rows[MP_ART].label = g.cable ? "cable" : "wireless";
	rows[MP_NOTE].label = T(words[ids[sel]][1]);
	for (int i = 0; i < LOST_SHOWN; i++)
		rows[MP_FIRST + i] = (menu_row){ T(words[ids[i]][0]), i || !g.cable ? art[ids[i]] : "link", true };
	panel_show(a, PANEL_MULTIPLAYER, T(S_MULTIPLAYER_ROW), rows, MP_FIRST + LOST_SHOWN, sel, 0,
	           MP_PAGE_LOST | MP_PAGE_WARN, NULL, false, 0, NULL);
#ifdef ZYPEROS_DESK
	desk_note_focus(T(g.left ? S_MULTIPLAYER_CLOSED : S_LINK_LOST), sel, T(words[ids[sel]][0]));
#endif
}

/* One of LOST_; LOST_QUIT for POWER and the launcher's own end too. `seen`: the
 * player has looked at the lost link already, as it was waited for. */
static int lost_ask(app *a, SDL_Texture *bg, bool seen)
{
	const int ids[LOST_SHOWN] = { LOST_AGAIN, g.copy ? LOST_QUIT : LOST_ALONE };
	const int lv = panel_open();
	int sel = 0, choice = -1;
	usbpower_guard guard;
	float k;

	if (!seen) multiplayer_panel_fresh();
	clear_input(a);
	ask_guard_start(a, &guard);     /* it comes by itself: a button held from the game answers nothing */
	while (choice < 0) {
		plat_input_poll(&a->in);
		levels_keys(&a->in, BOOST_HIDE);        /* never an answer */
		ask_settle(a, &guard);
		mp4_poll();
		ui_sounds_follow();
		if (a->in.quit_requested) a->running = false;
		if (a->in.pressed[IN_POWER] || idle_due(a)) plat_note_power_pressed();
		/* Its word can come after the end of its game's connection */
		g.left = g.left || mp_left(&g.room->session);
		if (leaves(a) || (g.left && g.copy)) { choice = LOST_QUIT; break; }
		const int v = in_repeat_axis(&a->in, IN_UP, IN_DOWN), h = in_repeat_axis(&a->in, IN_LEFT, IN_RIGHT);
		if (v || h) {
			const in_button b = v < 0 ? IN_UP : v > 0 ? IN_DOWN : h < 0 ? IN_LEFT : IN_RIGHT;

			moved_sound(a, b);
			sel = !sel;
		}
		if (a->in.pressed[IN_ACCEPT] || a->in.pressed[IN_X]) {
			uisound_play(DS_SOUND_ACCEPT);
			choice = a->in.pressed[IN_X] ? LOST_QUIT : ids[sel];
		} else if (a->in.pressed[IN_BACK]) {
			uisound_play(DS_SOUND_BACK);
			choice = LOST_AGAIN;
		}
		if (choice >= 0 || !panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		paused_backdrop(a, bg, k);
		lost_show(a, ids, sel);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	g_tiles_hints = true;
	panel_close(a, lv, false);
	clear_input(a);
	return choice;
}

/* Whether the game goes on, with a cable or without one */
static bool gone(app *a, SDL_Texture *bg, bool seen)
{
	fprintf(stderr, "linked: %s is gone\n", *g.other ? g.other : "the other one");
	g.on = false;
	match_linked(false, !g.copy);
	/* News for a player who waited with no button: Auto Off's time starts here */
	a->idle.started = false;
	for (;; seen = false) {
		const int next = lost_ask(a, bg, seen);

		if (next == LOST_QUIT) return false;
		cable_out(a);
		if (next == LOST_ALONE) {
			/* The core's own end is shut by now: this is its off */
			plat_resident_link(-1);
			return true;
		}
		if (multiplayer_again(a, bg, &(mp_again){ g.host, g.cable, g.tag, g.rom, g.title, g.other }, g.room) &&
		    cable_in(a)) return true;
		if (leaves(a)) return false;
		/* B on those pages: the question again */
	}
}

/* ---- a game held before its first frame ---------------------------------- */

static bool first_cable(app *a, SDL_Texture *bg)
{
	snprintf(g.other, sizeof g.other, "%s", g.room->session.other);
	g.host = g.room->session.host;
	g.cable = g.room->path.way == ZN_WAY_CABLE;
	switch (multiplayer_cable(a, bg, g.room)) {
	case CABLE_LEFT: return false;
	case CABLE_HERE: if (cable_in(a)) return true; break;
	case CABLE_GONE: break;
	}
	return !leaves(a) && gone(a, bg, false);
}

/* Over the paused frame, then the game goes on or ends */
static void over_game(app *a, bool (*ask)(app *a, SDL_Texture *bg))
{
	SDL_Texture *bg = load_paused(a->r);

	if (ask(a, bg) && !leaves(a)) game_go_on(a, bg);
	else if (!plat_resident_stop_asked()) gm_quit();
	if (bg) SDL_DestroyTexture(bg);
}

void linked_open(app *a)
{
	g.starts = false;
	/* Its own words for the two meeting again, however this first one goes */
	const game_entry *e = under_game(a);
	snprintf(g.tag, sizeof g.tag, "%s", g_ctl_game.tag);
	snprintf(g.title, sizeof g.title, "%s", e ? e->title : g.tag);
	over_game(a, first_cable);
}

void linked_start(app *a, mp_room *room, const char *rom)
{
	g_mine = *room;
	*room = MP_NO_ROOM;
	memset(&g, 0, sizeof g);
	g.room = &g_mine;
	g.starts = (size_t)snprintf(g.rom, sizeof g.rom, "%s", rom) < sizeof g.rom;
	zn_match_way(&g_mine.path);
	if (!g.starts || !ctl_open_path(a, g.rom, g_mine.session.profile->cable))
		hometoast_sentences(TOASTART_TWO_HANDHELDS, TOAST_FAILED, T(S_MULTIPLAYER_SAID_CONTENT), false);
	linked_end(a);
}

void linked_join(app *a, mp_room *room)
{
	g_mine = *room;
	*room = MP_NO_ROOM;
	memset(&g, 0, sizeof g);
	g.room = &g_mine;
	if (!cable_in(a)) linked_end(a);
}

bool linked_copy(app *a, SDL_Texture *bg, mp_room *room, const char *dir)
{
	const mp_session *s = &room->session;
	const char *name = s->profile->game;
	char was[sizeof s->dir + 32];

	memset(&g, 0, sizeof g);
	g.room = room;
	g.copy = true;
	snprintf(g.tag, sizeof g.tag, "%s", s->profile->tag);
	snprintf(g.title, sizeof g.title, "%s", s->title);
	snprintf(was, sizeof was, "%s/%s", s->dir, name);
	snprintf(g.rom, sizeof g.rom, "%s/%s", dir, name);
	/* The session's folder goes with the session, and the two may meet again */
	if (rename(was, g.rom)) return false;
	return first_cable(a, bg);
}

/* ---- held for the other one ----------------------------------------------
 *
 * Its menu is open, or its game is not in its two-player mode yet, or the link
 * between the two is broken. The page goes by itself as that one goes on, or is
 * there. The other game runs in the second, so this one's own menu can open over
 * the page, and over a broken link too. */
static void held_show(app *a, bool waits)
{
	const char *line = T(waits ? S_MULTIPLAYER_LINK_WAIT : S_LINK_HELD_LINE);
	char status[96];

	if (waits) snprintf(status, sizeof status, "%s", T(S_MULTIPLAYER_WAITING));
	else snprintf(status, sizeof status, T(S_LINK_HELD), g.other);
	multiplayer_panel_held(a, status, line, g.cable, !waits);
#ifdef ZYPEROS_DESK
	desk_note_focus(T(S_MULTIPLAYER_ROW), 0, line);
#endif
}

#ifdef ZYPEROS_DESK
void linked_shot(app *a, const char *kind, const char *other)
{
	const bool copy = !strcmp(kind, "lost-copy");

	g.left = !strncmp(kind, "left", 4);
	g.cable = !strcmp(kind, "lost-cable") || !strcmp(kind, "left-cable") || !strcmp(kind, "held-cable") || !strcmp(kind, "wait-cable");
	const int ids[LOST_SHOWN] = { LOST_AGAIN, copy ? LOST_QUIT : LOST_ALONE };

	snprintf(g.other, sizeof g.other, "%s", other);
	paused_backdrop(a, NULL, 1.0f);
	if (!strncmp(kind, "held", 4) || !strncmp(kind, "wait", 4)) held_show(a, *kind == 'w');
	else {
		multiplayer_panel_aged(1000);   /* the plug is out */
		lost_show(a, ids, copy || !strcmp(kind, "lost-alone"));
	}
}
#endif

/* How the link is now, its new end given to the game first. OVER: no more of it
 * comes, as that one left or did not come back in time. */
typedef enum { LINK_GOOD, LINK_BROKEN, LINK_OVER } link_state;
static link_state link_now(void)
{
	mp_session *s = &g.room->session;
	const bool away = mp_away(s);

	if (mp_linked(s) && !plat_resident_link(s->link)) {
		fprintf(stderr, "linked: the game did not take the cable again\n");
		g.refused = true;
	}
	if (s->stage == MP_ERROR || s->left || g.refused) return LINK_OVER;
	return away ? LINK_BROKEN : LINK_GOOD;
}

/* A game that needs the other one stands at its next byte by itself. One that
 * does not would play on alone, so it is held as the page is due. The link's end
 * is the core's to say (for=linklost). */
void linked_tick(void)
{
	if (!g.on) return;
	if (g_ctl_game.paused) g.breaks = false;        /* another pause took its place */
	if (link_now() == LINK_BROKEN && !g_ctl_game.paused && !g.breaks && mp_since(&g.room->session) >= HELD_SHOWS_MS)
		g.breaks = plat_resident_line("PAUSE");
}

static bool end_lives(int fd)
{
	char b;
	const ssize_t n = recv(fd, &b, 1, MSG_PEEK | MSG_DONTWAIT);

	return n > 0 || (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR));
}

static void link_show(app *a)
{
	multiplayer_panel_away(a, g.cable, mp_away_left(&g.room->session));
#ifdef ZYPEROS_DESK
	desk_note_focus(T(S_MULTIPLAYER_ROW), -1, T(S_LINK_LOST));
#endif
}

/* What the page says */
typedef enum { PAGE_NONE, PAGE_LINK, PAGE_MENU, PAGE_WAITS } held_page;
typedef enum { HELD_ON, HELD_MENU, HELD_QUIT, HELD_OVER } held_end;

/* `why`: what this game stands for while the link is good. One that was good
 * again just now lets it go on, or that one's word is a moment later. */
static held_page page_now(link_state link, held_page was, held_page why)
{
	const unsigned since = mp_since(&g.room->session);

	if (link == LINK_BROKEN) return since >= HELD_SHOWS_MS ? PAGE_LINK : was;
	return since >= HELD_STANDS_MS ? why : was;
}

static held_end held(app *a, SDL_Texture *bg, held_page why, bool asked, bool *seen)
{
	const int lv = panel_open();
	const unsigned at = plat_now_ms();
	held_end end = HELD_QUIT;
	held_page page = PAGE_NONE;
	usbpower_guard guard;
	float k;

	clear_input(a);
	ask_guard_start(a, &guard);
	while (!leaves(a)) {
		plat_input_poll(&a->in);
		/* Neither is an answer to the page, so each counts at once */
		levels_keys(&a->in, BOOST_HIDE);
		const bool menu = a->in.pressed[IN_MENU] && (asked || why == PAGE_WAITS);
		ask_settle(a, &guard);
		mp4_poll();
		ui_sounds_follow();
		if (a->in.quit_requested) a->running = false;
		const match_word word = plat_resident_match_word();
		const link_state link = link_now();
		if (word == MATCH_OVER) break;
		if (link == LINK_OVER) { end = HELD_OVER; break; }
		/* The core says so of a pause of its own. Of the one that was asked
		 * for here, and of an end that is gone, the link does. */
		if (word == MATCH_BACK || (asked && link == LINK_GOOD)) { end = HELD_ON; break; }
		if (why == PAGE_NONE && !asked && link == LINK_GOOD) {
			/* Another end is here, which the game can have from before
			 * this hold, or none is to come */
			if (end_lives(g.room->session.link) && plat_resident_link(g.room->session.link)) { end = HELD_ON; break; }
			if (plat_now_ms() - at >= HELD_SHOWS_MS) { end = HELD_OVER; break; }
		}
		if (menu) { end = HELD_MENU; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { plat_note_power_pressed(); break; }
		if (a->in.pressed[IN_X] && page != PAGE_NONE) { uisound_play(DS_SOUND_ACCEPT); break; }
		const held_page was = page;
		page = page_now(link, was, why);
		if (page == PAGE_NONE) {
			/* The game's picture stands, and the way comes again meanwhile */
			tick_theme(a);
			ui_frame_rest(8);
			continue;
		}
		if (page != was && page == PAGE_LINK) multiplayer_panel_fresh();        /* what was between them goes now */
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		paused_backdrop(a, bg, k);
		if (page == PAGE_LINK) link_show(a);
		else held_show(a, page == PAGE_WAITS);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	*seen = page == PAGE_LINK;
	g_tiles_hints = true;
	panel_close(a, lv, end == HELD_OVER);
	clear_input(a);
	return end;
}

bool linked_holds(const char *why)
{
	return g.on && (g.breaks || !strcmp(why, "link") || !strcmp(why, "linkwait") || !strcmp(why, "linklost"));
}

void linked_hold(app *a, const char *why)
{
	const bool link = !strcmp(why, "link"), waits = !strcmp(why, "linkwait");
	/* A pause of the core's own can cross the one that is asked for. Of a
	 * game at its transfer that makes this player's own, as MENU on its page
	 * does, and the other two stay the core's (diatom's menu_pause_inner). */
	const bool asked = g.breaks && !link && strcmp(why, "linklost");
	SDL_Texture *bg = load_paused(a->r);
	bool seen;

	g.breaks = false;
	const held_end end = held(a, bg, link ? PAGE_MENU : waits ? PAGE_WAITS : PAGE_NONE, asked, &seen);
	const bool on = (end == HELD_ON || (end == HELD_OVER && gone(a, bg, seen))) && !leaves(a);

	if (on) game_go_on(a, bg);
	if (bg) SDL_DestroyTexture(bg);
	/* PAUSE: this player's own menu from here, which holds the other game */
	if (end == HELD_MENU && plat_resident_line("PAUSE")) game_menu(a);
	else if (!on && !plat_resident_stop_asked() && !plat_resident_match_over()) gm_quit();
}

void linked_end(app *a)
{
	if (!g.room) return;
	match_linked(false, !g.copy);
	zn_match_way(NULL);
	if (!g.copy) multiplayer_room_close(a, g.room);
	memset(&g, 0, sizeof g);
}
