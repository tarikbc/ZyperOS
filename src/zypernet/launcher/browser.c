/* SPDX-License-Identifier: GPL-3.0-only */
/* A friend's browser in the game that runs. See browser.h. */
#include "browser.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../webtheme.h"
#include "../door.h"
#include "../gameshare.h"

/* How often the share's guests are read: a join is said within a tenth of
 * a second (a leave after LEAVE_GRACE_MS), and a game's tick is ten a
 * second anyway */
#define GUESTS_MS 100
/* Diatom answers SETGUEST from its pause in a frame */
#define ANSWER_MS 500
/* A guest's link can drop for a moment and come back by itself: the page
 * tries again every 2 s, and ZyperNet frees a silent page's place after 5 s. On
 * the first test with an iPhone (2026-11-13) the handheld said "Player 2
 * left" and "Player 2 joined" one after the other, over a game nobody had
 * left; such a drop, most likely as the iPhone set up its sign-in sheet, is
 * what reads so (the log's "back after" line says how long one lasted). So
 * a guest is said to have left only when it has been gone this long, and
 * one back sooner was never said to go. */
#define LEAVE_GRACE_MS 5000

static struct {
	mp_session s;         /* MP_IDLE while off, MP_ERROR once it failed */
	zn_path  path;
	int      players;     /* as Diatom answered */
	bool     said_on;     /* Diatom took SETGUEST on=1, and was not told off */
	bool     over;        /* the game is over (zn_game_over) */
	unsigned guests;      /* the guests as said: a bit goes LEAVE_GRACE_MS after the share's */
	unsigned gone_at[ZN_SHARE_GUESTS];   /* when the share's bit went, 0 while it is there */
	unsigned guests_at;
} g = { .s = { .fd = -1, .stage = MP_IDLE }, .path = { .way = ZN_WAY_NONE } };

/* The key, the PIN and its wrong ones on the network (door_line), from one
 * start to the next in a game, "" before its first one there and after the
 * game. In memory alone, and never in a log. */
static char g_door[DOOR_LINE];
static unsigned g_radio;

bool zn_guest_answer(const char *line, const char *id, bool *on, unsigned *buttons, int *players)
{
	const char *p;
	bool said = false, ours = false;

	if (!line || strncmp(line, "GUEST\t", 6)) return false;
	for (p = line + 6; *p; ) {
		size_t len = strcspn(p, "\t");

		if (len > 3 && !strncmp(p, "on=", 3)) {
			if (on) *on = p[3] == '1';
			said = true;
		} else if (len == 3 + MP_ID && !strncmp(p, "id=", 3)) {
			ours = !strncmp(p + 3, id, MP_ID);
		} else if (len > 8 && !strncmp(p, "buttons=", 8)) {
			if (buttons) *buttons = (unsigned)strtoul(p + 8, NULL, 0);
		} else if (len > 8 && !strncmp(p, "players=", 8)) {
			if (players) *players = atoi(p + 8);
		}
		p += len;
		if (*p) p++;
	}
	return said && ours;
}

/* ---- the guests ---------------------------------------------------------- */

/* The guests' bits that are a player of this system's: port k+1 is bit k,
 * for the players - 1 guests */
static unsigned guest_mask(void)
{
	return g.players > 1 ? (1u << (g.players - 1)) - 1u : 0u;
}

/* No guests, and none on their way out: said by nobody */
static void guests_clear(void)
{
	g.guests = 0;
	memset(g.gone_at, 0, sizeof g.gone_at);
}

/* A notice for every guest who came, at once, and for every one who went
 * once they have been gone LEAVE_GRACE_MS; one back before that was never
 * gone */
static void guests_now(unsigned bits, unsigned now_ms)
{
	unsigned k;

	bits &= guest_mask();
	for (k = 0; k < ZN_SHARE_GUESTS; k++) {
		unsigned b = 1u << k;

		if (bits & b) {
			/* Back: in the log, so a test can see how long a link that
			 * came back was gone, and whether the grace is long enough */
			if (g.gone_at[k])
				fprintf(stderr, "multiplayer: player %u back after %u ms\n", k + 2, now_ms - g.gone_at[k]);
			g.gone_at[k] = 0;
			if (!(g.guests & b)) {
				g.guests |= b;
				g_radio++;
				if (k == 0) zn_joined();
				if (zn_calls->notice) zn_calls->notice(ZN_JOINED, (int)k + 2);
			}
		} else if (g.guests & b) {
			if (!g.gone_at[k]) {
				g.gone_at[k] = now_ms ? now_ms : 1;
			} else if (now_ms - g.gone_at[k] >= LEAVE_GRACE_MS) {
				g.gone_at[k] = 0;
				g.guests &= ~b;
				if (zn_calls->notice) zn_calls->notice(ZN_LEFT, (int)k + 2);
			}
		}
	}
}

/* ---- on and off ---------------------------------------------------------- */

static bool on_now(void)
{
	return g.s.stage == MP_WAIT || g.s.stage == MP_SCAN || g.s.stage == MP_LOBBY;
}

static void tell_off(void)
{
	char line[48];

	if (!g.said_on) return;
	snprintf(line, sizeof line, "SETGUEST\tid=%s\ton=0", g.s.id);
	zn_calls->resident(line);
	g.said_on = false;
}

/* What stops at once, from the tick or a start that failed: the guests are
 * gone, ZyperNet is told to go (not waited for), and Diatom stops sharing the
 * game. The hotspot goes once it has gone, so its guests still hear that it
 * stopped. From the tick, during the game, one notice says it stopped (its
 * guests with it); a start that failed is said by the page it was started
 * from. */
static void fail_now(const char *why, bool tell)
{
	fprintf(stderr, "multiplayer: %s\n", why);
	guests_clear();
	if (tell && zn_calls->notice) zn_calls->notice(ZN_STOPPED, 0);
	mp_leave(&g.s);
	tell_off();
	g.s.stage = MP_ERROR;
	g.s.error = MP_NETWORK;
	if (g.path.way == ZN_WAY_HOTSPOT && !g.s.pid) zn_path_close(&g.path);
}

/* ZyperNet on the way's address. The ID stays the session's: the share has it
 * already. */
static bool serve(bool tell)
{
	char id[MP_ID + 1];
	const mp_stream to = {
		.exe = zn_calls->zypernet, .web = zn_calls->root, .lang = zn_calls->lang ? zn_calls->lang() : "en",
		.theme = WEBTHEME_FILE, .share = ZN_SHARE_PATH, .self = g.path.self, .id = id, .door = g_door, .way = g.path.way,
	};

	memcpy(id, g.s.id, sizeof id);
	if (!mp_begin_stream(&g.s, &to)) {
		fail_now("ZyperNet did not start", tell);
		return false;
	}
	fprintf(stderr, "multiplayer: ZyperNet on %s\n", g.path.self);
	return true;
}

static bool failed_start(void)
{
	g.s.stage = MP_ERROR;
	g.s.error = MP_NETWORK;
	return false;
}

/* `held`: the way is there already and comes over, else it is opened */
static bool start(const zn_seats *s, zn_way way, zn_path *held)
{
	char line[96], ans[128], mine[32];
	bool on = false, answered;
	unsigned buttons;
	int players;

	if (!zn_calls || !s || way == ZN_WAY_NONE) return false;
	if (on_now()) return true;
	g_radio++;
	zn_browser_stop();                 /* what a failure left */
	zn_seat_clear();
	if (!mp_new_id(g.s.id)) {
		fprintf(stderr, "multiplayer: no random bytes\n");
		return failed_start();
	}
	buttons = s->buttons;
	players = s->players;
	snprintf(line, sizeof line, "SETGUEST\tid=%s\ton=1\tbuttons=0x%04X\tplayers=%d", g.s.id, s->buttons, s->players);
	/* Refused outside a game, and said so: Diatom answers GUEST at once */
	if (!zn_calls->resident(line)) {
		fprintf(stderr, "multiplayer: no game to ask\n");
		return failed_start();
	}
	/* Diatom answers every SETGUEST, the on=0 of a stop or a failure too, and
	 * nothing reads its lines while the game is paused under the page or the
	 * in-game menu. Such an answer still waits ahead of this start's, and read
	 * as this one's it said that the game did not take it, while Diatom went
	 * on to share every frame with nobody. The ID tells them apart. */
	snprintf(mine, sizeof mine, "GUEST\tid=%s\t", g.s.id);
	answered = zn_calls->answer(mine, ans, sizeof ans, ANSWER_MS) &&
	           zn_guest_answer(ans, g.s.id, &on, &buttons, &players);
	/* An N64 game needs its own mask whole, or there is no analog pad */
	if (s->buttons == ZN_SHARE_N64 && answered && on && (buttons != ZN_SHARE_N64 || players != 2))
		answered = false;
	g.said_on = answered && on;
	if (!g.said_on) {
		/* No answer in time is no answer: a Diatom that takes it late
		 * would share the game's frames with nobody until the game ended,
		 * so it is told off as well */
		fprintf(stderr, "multiplayer: the game did not %s\n", answered ? "take it" : "answer");
		if (!answered) {
			g.said_on = true;
			tell_off();
		}
		return failed_start();
	}
	/* What Diatom made of it: its players size the guests' bits */
	g.players = players >= 2 && players <= ZN_SHARE_PLAYERS_MAX ? players : s->players;
	/* Before ZyperNet, which serves it; a page with none keeps its own look */
	if (!zn_calls->theme()) fprintf(stderr, "multiplayer: no theme file; the page keeps its own\n");
	guests_clear();
	g.guests_at = mp_sys.now();
	g.s.stage = MP_WAIT;
	g.s.host = g.s.phone = g.s.streamed = true;
	g.s.way = way;
	if (held) {
		g.path = *held;
		*held = (zn_path){ .way = ZN_WAY_NONE };
	} else if (!zn_path_open(&g.path, way, false, g.guests_at)) {
		fail_now(g.path.why, false);
		return false;
	}
	return g.path.state != ZN_PATH_UP || serve(false);
}

bool zn_browser_start(const char *core, zn_way way)
{
	return start(zn_seats_of(core), way, NULL);
}

bool zn_browser_start_match(const char *tag, const char *core, zn_path *held)
{
	const bool ok = start(zn_match_seats(tag, core), held->way, held);

	zn_path_close(held);
	return ok;
}

/* The game ended under it: nothing more is said, the guests go quietly,
 * and the launcher's zn_browser_stop at the game's end does the rest */
static void game_ended(const char *why)
{
	if (why) fprintf(stderr, "multiplayer: %s\n", why);
	g.over = true;
	guests_clear();
}

static zn_path *g_match;
static mp_session *g_match_with;

void zn_match_way(zn_path *p) { g_match = p; g_match_with = NULL; }
void zn_match_room(mp_room *room) { g_match = &room->path; g_match_with = &room->session; }
zn_way zn_player_way(void) { return g_match ? g_match->way : zn_browser_way(); }

/* A match that plays is held while its way is gone (carry.h), so the way comes
 * again, and its ZyperNet hears of each change before it would miss a word of
 * the other one's. A session that has no match yet, or one that ends with its
 * connection, ends with its way. */
static void match_tick(unsigned now_ms)
{
	const bool was = g_match->state == ZN_PATH_LOST;

	if (zn_path_tick(g_match, now_ms) == ZN_PATH_LOST) {
		if (!was) fprintf(stderr, "multiplayer: %s\n", g_match->why);
		if (g_match_with && g_match_with->carried && zn_path_again(g_match, now_ms))
			fprintf(stderr, "multiplayer: the match waits for it\n");
	}
	if (g_match_with) mp_tell_way(g_match_with, g_match->state == ZN_PATH_UP ? g_match->self : NULL, g_match->other);
}

void zn_tick(unsigned now_ms)
{
	int status = 0, bits;

	if (!zn_calls) return;
	if (g_match) match_tick(now_ms);
	zn_seat_tick(now_ms);
	/* On a failed hotspot ZyperNet still tells its guests. Do not wait for it
	 * in a frame, and do not let the hotspot outlive it. */
	if (g.s.stage == MP_ERROR && g.path.way == ZN_WAY_HOTSPOT && mp_gone(&g.s, &status)) zn_path_close(&g.path);
	if (g.over || !on_now()) return;
	switch (zn_path_tick(&g.path, now_ms)) {
	case ZN_PATH_NONE:
	case ZN_PATH_COMING: return;
	case ZN_PATH_LOST:   fail_now(g.path.why, true); return;
	case ZN_PATH_UP:     break;
	}
	if (!g.s.pid && !serve(true)) return;
	mp_poll(&g.s);
	if (g.s.stage == MP_ERROR) { fail_now("ZyperNet said that it cannot go on", true); return; }
	/* ZyperNet gone. With 0 it saw the share go, which is the game ending (Diatom
	 * takes the share away only then): nothing to say. Otherwise it crashed,
	 * or both its ports were taken, or no share came in five seconds, which a
	 * restart would not mend either: it fails, and says so */
	if (mp_gone(&g.s, &status)) {
		mp_poll(&g.s);
		if (status == 0) game_ended("ZyperNet ended with the game");
		else fail_now("ZyperNet ended with an error", true);
		return;
	}
	if (now_ms - g.guests_at >= GUESTS_MS) {
		g.guests_at = now_ms;
		bits = zn_calls->guests(g.s.id);
		if (bits < 0) { game_ended("the game's share went"); return; }
		guests_now((unsigned)bits, now_ms);
		if (g.guests && g.s.stage == MP_SCAN) {
			g.s.stage = MP_LOBBY;
			g.s.counting = false;
		} else if (!g.guests && g.s.stage == MP_LOBBY) g.s.stage = MP_SCAN;
	}
}

void zn_game_over(void)
{
	memset(g_door, 0, sizeof g_door);
	memset(g.s.door, 0, sizeof g.s.door);
	memset(g.s.url, 0, sizeof g.s.url);
	memset(g.s.pin, 0, sizeof g.s.pin);
	zn_seat_game_over();
	if (g.s.stage != MP_IDLE) game_ended(NULL);
}

void zn_browser_stop(void)
{
	if (!zn_calls) return;
	/* Diatom removes it as the game ends, unless it was killed first. Before
	 * ZyperNet's SIGTERM: it tells its guests the game ended when the share is
	 * gone, and only that it was turned off while it is there. */
	if (g.over) zn_calls->unshare();
	mp_end(&g.s);
	/* A wrong PIN's count that came with the end goes on too */
	if (!g.over && g.s.door[0]) memcpy(g_door, g.s.door, sizeof g_door);
	tell_off();
	zn_path_close(&g.path);
	if (g.s.stage != MP_IDLE) fprintf(stderr, "multiplayer: the browser is off\n");
	g.s = (mp_session){ .fd = -1, .stage = MP_IDLE };
	g.players = 0;
	g.over = false;
	guests_clear();
}

void zn_browser_theme(void)
{
	if (zn_calls && !g.over && on_now()) zn_calls->theme();
}

bool zn_page_served(void)
{
	const zn_browser_state st = zn_browser_now();

	return st == ZN_BROWSER_WAITING || st == ZN_BROWSER_CONNECTED ||
	       (g_match && !g_match->peer && g_match->state != ZN_PATH_LOST);
}

/* ---- what the row and the page say --------------------------------------- */

zn_browser_state zn_browser_now(void)
{
	switch (g.s.stage) {
	case MP_IDLE:  return ZN_BROWSER_OFF;
	case MP_ERROR: return ZN_BROWSER_FAILED;
	case MP_LOBBY: return ZN_BROWSER_CONNECTED;
	default:       return ZN_BROWSER_WAITING;
	}
}

zn_way zn_browser_way(void)        { return g.s.stage == MP_IDLE ? ZN_WAY_NONE : g.path.way; }
bool zn_browser_coming(void)       { return on_now() && !g.over && g.path.state == ZN_PATH_COMING; }
mp_session *zn_browser_session(void) { return &g.s; }
const zn_path *zn_browser_path(void) { return &g.path; }
unsigned zn_browser_guests(void)   { return g.guests; }
int zn_browser_players(void)       { return g.players; }
unsigned zn_browser_radio(void)    { return g_radio; }

bool zn_browser_waits_for_one(zn_seat now, zn_browser_state st)
{
	return now == ZN_SEAT_BROWSER && st == ZN_BROWSER_WAITING;
}
