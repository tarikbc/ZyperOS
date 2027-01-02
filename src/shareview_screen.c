/* SPDX-License-Identifier: GPL-3.0-only */
/* See shareview_screen.h. */
#include "shareview_screen.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <sys/stat.h>

#include "aout_route.h"
#include "capshare.h"
#include "codepage.h"
#include "confirmq.h"
#include "hometoast.h"
#include "quickart_tex.h"
#include "ds/tiles.h"
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif
#include "db.h"
#include "devmode_screen.h"
#include "device/profile.h"
#include "hare.h"
#include "hotspotuse.h"
#include "httpd.h"
#include "i18n.h"
#include "keyhints.h"
#include "levels.h"
#include "look.h"
#include "menukeys_screen.h"
#include "mp4c.h"
#include "multiplayer_local.h"
#include "zypernet/launcher/browser.h"
#include "zypernet/launcher/ownradio.h"
#include "panel.h"
#include "platform.h"
#include "posename.h"
#include "private.h"
#include "reccard.h"
#include "sharetie.h"
#include "record.h"
#include "recsign.h"
#include "screenshare.h"
#include "share_screen.h"
#include "localaddress.h"
#include "sharefront.h"
#include "shareidle.h"
#include "sharepanel.h"
#include "shareusb.h"
#define SHARESIGN_TV_HERE screenshare_tv_here()
#include "sharesign.h"
#include "sharetv.h"
#include "spawn.h"
#include "speakerquiet.h"
#include "sshlink.h"
#include "sysrec.h"
#include "sysrec_screen.h"
#include "taskhold.h"
#include "tvfind.h"
#include "ui.h"
#include "uisound.h"
#include "usblink.h"
#include "webtheme.h"
#include "zyperdraw.h"   /* idle_due */

static char g_bin[256], g_tv_bin[256], g_value[64];
/* A TV's page is on screen: it says what happens to that share itself */
static bool g_tv_page;
static void code_ended(screenshare_news what);
static bool code_page_here(void);
/* The look at the share is a game's own (screenshare_poll_game): Diatom has the
 * screen, and the launcher can draw nothing on it */
static bool g_over_game;
/* A share that nobody touches (alone_look): how far its end is, and Diatom's
 * word that no button came over a game */
static screenshare_alone g_alone;
static bool g_game_unused;
/* A recording that runs as a share would start (recording_first) */
static screenshare_first g_first;
/* A pop-up that waits for a lit panel (screenshare_leave), and its words */
static bool g_unsaid;
static str_id g_unsaid_words;
const char *g_shot_screenshare;

static bool shot_is(const char *kind) { return g_shot_screenshare && !strcmp(g_shot_screenshare, kind); }
/* A shot of a share to a TV that goes on */
static bool shot_tv(void) { return shot_is("tv-both") || shot_is("tv") || shot_is("tv-asking") || shot_is("tv-slow") || shot_is("tv-headset") || shot_is("tv-all") || shot_is("tv-nosound"); }
#define SHOT_TV pose_name("Living Room TV")

/* THE ONE ANSWER to whether this handheld can share to a TV: its image has
 * zycast (src/sharesign.h): the ones with zystream, while DEV_SHARE_TV is on
 * (src/device/build.h). Everything of a TV here hangs on it: the list of places
 * and the search behind it, a TV's page, the row's value, the pop-ups, the
 * looks at such a share, the quiet speaker and the kept choice for the sound.
 * Where it says no, a share is for a phone or a computer alone and nothing
 * says or does anything about a TV. tools/screenshare-tv-check.py fails for
 * a call or a word of a TV's that does not go by it. Asked of the card once:
 * no program comes onto it while the launcher runs. */
bool screenshare_tv_here(void)
{
	static int has = -1;

	/* A picture of a TV's page is made on a computer, which has none */
	if (g_shot_screenshare) return !strncmp(g_shot_screenshare, "where", 5) || !strncmp(g_shot_screenshare, "tv", 2);
	if (has < 0) has = sharesign_tv_in(P_ROOT);
	return has > 0;
}

/* How the share to a TV goes: off, with nothing asked, where there can be none */
static tv_state tv_now(void) { return screenshare_tv_here() ? sharetv_state() : TV_OFF; }

/* ---- src/screenshare.c's operations, the real ones ------------------------------ */

/* A program of its own, with one end of a pipe and nothing else of the
 * launcher's: it ends by that when the launcher is gone (src/screenshare.h) */
static long op_spawn(char *const argv[], int keep) { return spawn_detached_with(argv, NULL, NULL, keep); }

/* Close-on-exec at both ends, so that no program the launcher starts holds
 * the end that says that it lives. On Linux in the one call: another thread
 * may start a program between two. */
static bool op_pipe(int fd[2])
{
#ifdef __linux__
	return pipe2(fd, O_CLOEXEC) == 0;
#else
	if (pipe(fd) != 0) return false;
	fcntl(fd[0], F_SETFD, FD_CLOEXEC);
	fcntl(fd[1], F_SETFD, FD_CLOEXEC);
	return true;
#endif
}

/* The capture (src/zycap/): by the recorder's own function, on its socket and
 * with its card for a private screen, which is drawn here, on the thread that
 * draws. */
static bool op_capture(void)
{
	char bin[256];

	(void)sysrec_can();         /* where its socket and its card are; whether a recording is offered is another matter */
	snprintf(bin, sizeof bin, "%s/zycap", P_ROOT);
	if (access(bin, X_OK) != 0) {
		fprintf(stderr, "share: no %s\n", bin);
		return false;
	}
	reccard_ready(plat_renderer());
	if (sysrec_capture(P_ROOT)) return true;
	fprintf(stderr, "share: the capture did not start: %s\n", strerror(errno));
	return false;
}

static void op_close(int fd) { close(fd); }
static void op_signal(long pid, int sig) { if (pid > 1) kill((pid_t)pid, sig); }
static void op_sleep(unsigned ms) { SDL_Delay(ms); }

/* That pid lives and is a zystream or a zycast: a pid is given to another program in
 * time, and a signal must never reach one that is not ours */
static bool op_alive(long pid)
{
	if (pid <= 1 || (kill((pid_t)pid, 0) != 0 && errno != EPERM)) return false;
#ifdef __linux__
	{
		char path[48], name[32] = "";
		FILE *f;

		snprintf(path, sizeof path, "/proc/%ld/comm", pid);
		if (!(f = fopen(path, "r"))) return false;
		if (!fgets(name, sizeof name, f)) name[0] = '\0';
		fclose(f);
		return !strncmp(name, "zystream", 8) || !strncmp(name, "zycast", 6);
	}
#else
	return true;
#endif
}

/* Joined Wi-Fi only. Neither TV discovery nor a Wi-Fi share may use the
 * network the handheld creates for hotspot clients. */
static bool op_net_addr(char *addr, unsigned n)
{
	if (!n) return false;
	addr[0] = '\0';
	if (zn_own_network() || share_private_network()) return false;
	return webway_net_addr(addr, n);
}

/* Only browsers can use the computer's cable. Keep their route until stop:
 * neither a new plug nor a Wi-Fi change may move the running sender. */
typedef enum { WATCH_USB, WATCH_WIFI, WATCH_HOTSPOT, WATCH_WAYS } watch_way;
static webway g_via;            /* the way of the share that runs (webway.h) */
static bool   g_join_page;

static bool on_cable(void)   { return g_via.kind == WEBWAY_CABLE; }
static bool on_hotspot(void) { return webway_hot(&g_via); }

static bool hotspot_ok(void)
{
	/* Changing the radio must not interrupt a transfer, a game, a TV or
	 * a joined-network SSH session. An existing browser hotspot is shared. */
	return hotspot_available() && !zn_own_radio() && !share_holds_radio() &&
	       tv_now() == TV_OFF && zn_browser_way() != ZN_WAY_NETWORK &&
	       !(g_xs.on && !webway_hot(&g_xs.way) && !g_xs.cable && !g_xs.phone) &&
	       !(sshlink_running() == SSHLINK_NET && sshlink_sessions() > 0);
}

static bool op_browser_addr(char *addr, unsigned n)
{
	if (on_hotspot()) return g_via.hs == HOTSPOT_UP && sshlink_if_addr("wlan0", addr, n) && !strcmp(addr, hotspot_addr());
	if (!on_cable()) return op_net_addr(addr, n);
	return shareusb_address(plat_cable_addr(), addr, n) && plat_cable_link(NULL, 0);
}

static void browser_link_end(void)
{
	webway_close(&g_via);
	g_join_page = false;
}

static bool op_random(unsigned char *out, unsigned n)
{
	FILE *f = fopen("/dev/urandom", "rb");
	size_t got;

	if (!f) return false;
	got = fread(out, 1, n, f);
	fclose(f);
	return got == n;
}

static bool op_read(const char *path, char *out, unsigned n)
{
	FILE *f;
	size_t got;

	if (!n || !(f = fopen(path, "r"))) return false;
	got = fread(out, 1, n - 1, f);
	fclose(f);
	out[got] = '\0';
	return true;
}

/* Whole or not at all (written beside it and renamed), and the launcher's
 * alone to read: the door's file holds the key and the PIN */
static bool op_write(const char *path, const char *text)
{
	char part[128];
	const size_t n = strlen(text);
	int fd;
	bool ok;

	if (snprintf(part, sizeof part, "%s.part", path) >= (int)sizeof part) return false;
	unlink(part);
	fd = open(part, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
	if (fd < 0) return false;
	ok = write(fd, text, n) == (ssize_t)n;
	ok = close(fd) == 0 && ok;
	if (ok) ok = rename(part, path) == 0;
	if (!ok) unlink(part);
	return ok;
}

static void op_remove(const char *path) { unlink(path); }

/* That a share stopped, said where the player is: over a game by Diatom, in
 * the queue with the other pop-ups; on the home and in every menu, one over
 * a paused game too, by the launcher itself, at once. False when it could
 * not be shown. */
static bool stopped_say(const char *body)
{
	if (!g_over_game) return mk_say(TOASTART_TV, TOAST_PLAIN, T(S_SCREENSHARE_ROW), body);
	notice_queue_art(NQ_SET, 3000, TOASTART_TV, TOAST_PLAIN, T(S_SCREENSHARE_ROW), body);
	return true;
}

/* A TV's news. On its own page the page says it; anywhere else a pop-up
 * does, and the failure is seen with it: one that could not be shown waits
 * for the TV's page, which Share Screen's row then opens. A share that ended
 * with no failure of the TV's has no page to say so, so its pop-up comes
 * there too: also one with no picture to give, which never began. */
static void tv_notice(screenshare_news what, tv_why why)
{
	char body[128], addr[48];

	/* The TV fell too far behind to play on: its page says so while it is
	 * open, and a player in a game, who looks at the game, is told once */
	if (what == SCREENSHARE_TV_SLOW) {
		if (!g_tv_page) notice_queue_art(NQ_SET, 3000, TOASTART_TV, TOAST_PLAIN, T(S_SCREENSHARE_ROW), T(S_SCREENSHARE_TV_SLOW));
		return;
	}
	fprintf(stderr, "share: the TV %s (%d)\n", what == SCREENSHARE_TV_ON ? "shows the handheld" : "stopped", (int)why);
	if (g_tv_page && (what == SCREENSHARE_TV_ON || (why != TV_WHY_NONE && why != TV_WHY_NO_PICTURE))) return;
	/* With no name, here and below: a TV's is its owner's word, and Diatom
	 * draws a pop-up over a frame that no mark reaches (src/private.h) */
	if (what == SCREENSHARE_TV_ON) {
		notice_queue_art(NQ_SET, 3000, TOASTART_TV, TOAST_PLAIN, T(S_SCREENSHARE_ROW), T(S_SCREENSHARE_NEWS_TV_ON));
	} else {
		const bool no_wifi = why == TV_WHY_GONE && !op_net_addr(addr, sizeof addr);

		snprintf(body, sizeof body, "%s", T(why == TV_WHY_NO_PICTURE ? S_SCREENSHARE_NEWS_NO_PICTURE : no_wifi ? S_SCREENSHARE_NEWS_WIFI_GONE : S_SCREENSHARE_NEWS_TV_STOPPED));
		if (stopped_say(body)) sharetv_seen();
	}
}

static void op_notice(screenshare_news what, int count)
{
	static const str_id words[] = {
		[SCREENSHARE_JOINED] = S_SCREENSHARE_NEWS_JOINED, [SCREENSHARE_LEFT] = S_SCREENSHARE_NEWS_LEFT, [SCREENSHARE_STOPPED] = S_SCREENSHARE_NEWS_STOPPED,
		[SCREENSHARE_NO_PICTURE] = S_SCREENSHARE_NEWS_NO_PICTURE,
		[SCREENSHARE_SMALLER] = S_SCREENSHARE_NEWS_SMALLER, [SCREENSHARE_NEW_CODE] = S_SCREENSHARE_NEWS_NEW_CODE, [SCREENSHARE_PIN_OFF] = S_SCREENSHARE_NEWS_PIN_OFF,
	};

	if (what == SCREENSHARE_TV_ON || what == SCREENSHARE_TV_STOPPED || what == SCREENSHARE_TV_SLOW) {
		if (screenshare_tv_here()) tv_notice(what, (tv_why)count);
		return;
	}
	fprintf(stderr, "share: news %d, %d watching\n", (int)what, screenshare_viewers());
	/* The code's page says it itself while it is on screen: who watches, the picture, and the end */
	code_ended(what);
	/* The corner counts viewers, including over the code. Do not queue a
	 * second notice that can turn up after the viewer has gone. */
	if (what == SCREENSHARE_JOINED || what == SCREENSHARE_LEFT) {
		/* Use the same output the capture hears. UI Sounds Off, the mute
		 * switch and the selected voice apply just as they do to A and B. */
		uisound_play(what == SCREENSHARE_JOINED ? DS_SOUND_SHARE_JOIN : DS_SOUND_SHARE_LEAVE);
		if (g_over_game) uisound_release();
		return;
	}
	if (code_page_here() && what != SCREENSHARE_NEW_CODE) return;
	if (what == SCREENSHARE_STOPPED || what == SCREENSHARE_NO_PICTURE) stopped_say(T(words[what]));
	else notice_queue_art(NQ_SET, 3000, TOASTART_TV, TOAST_PLAIN, T(S_SCREENSHARE_ROW), T(words[what]));
}

static bool op_say(int fd, char what) { return sharetie_say(fd, what); }
static int op_hold(void) { return sharetie_hold(SHARETIE_PATH, TIE_HOME); }
static bool op_held(int fd) { return sharetie_held(fd); }

static const screenshare_ops g_ops = { op_spawn, op_capture, op_pipe, op_close, op_signal, op_alive, op_sleep, op_net_addr, op_random, op_read, op_write, op_remove, op_notice, op_say, op_hold, op_held };

/* A share that ended before a port, when its pop-up could not be drawn, or one
 * that went into the port: the launcher is gone over the port, so the word for
 * the next one is a small file. Read once as a launcher starts, and removed. */
#define SCREENSHARE_LEFT "/tmp/zyperos-share.left"

static void left_keep(const char *way)
{
	op_write(SCREENSHARE_LEFT, way);
}

static void left_take(void)
{
	char way[16];

	if (!op_read(SCREENSHARE_LEFT, way, sizeof way)) return;
	unlink(SCREENSHARE_LEFT);
	/* It went in and is not there any more: it ended meanwhile, and that is
	 * said. One that is there is taken back (screenshare_tick). */
	if (!strncmp(way, "into", 4) && !screenshare_pid_in(SCREENSHARE_STATE, "zystream")) {
		g_unsaid = true;
		g_unsaid_words = S_SCREENSHARE_NEWS_STOPPED;
	}
	if (strncmp(way, "port", 4)) return;
	g_unsaid = true;
	g_unsaid_words = S_SCREENSHARE_NEWS_PORT;
}

void screenshare_setup(void)
{
	static screenshare_places at;
	static screenshare_ops browser;
	static char sock[108];

	left_take();

	snprintf(sock, sizeof sock, "%s", plat_flag(CAP_SOCK));
	snprintf(g_bin, sizeof g_bin, "%s/zystream", P_ROOT);
	at = (screenshare_places){ g_bin, P_WEB, sock, plat_profile()->name, lang_code(i18n_lang()), WEBTHEME_FILE };
	browser = g_ops;
	browser.net_addr = op_browser_addr;
	screenshare_use(&browser, &at);
	hare_before_start(sharefront_let_go);
	/* With no zycast the TV's engine is not set up, and does nothing at all */
	if (!screenshare_tv_here()) return;
	snprintf(g_tv_bin, sizeof g_tv_bin, "%s/zycast", P_ROOT);
	sharetv_use(&g_ops, g_tv_bin, sock, "wlan0");
}

/* ---- where the sound plays while a TV shows the handheld ------------------- */

#define SOUND_KEY "sharetv.sound"   /* "tv", or "both": the handheld's speaker too */

static int g_tv_only = -1;          /* the kept choice; -1: not read yet */

static bool sound_tv_only(void)
{
	if (g_tv_only < 0) {
		char v[8];

		db_get_str(db_dev(), SOUND_KEY, v, sizeof v, "tv");
		g_tv_only = strcmp(v, "both") != 0;
	}
	return g_tv_only != 0;
}

/* The row has a choice where the handheld can be quiet (the device's word,
 * src/platform.h). Where that is not proven, the sound is on both: the row
 * is there all the same and says so, with nothing to change, so the page
 * never leaves the player to guess where the sound plays. */
static bool sound_quiet_here(void) { return plat_speaker_quiet_kind() != SPEAKER_QUIET_NOT_PROVEN; }
static bool sound_choice_here(void) { return g_shot_screenshare ? !shot_is("tv-both") : sound_quiet_here(); }

/* The row's value for the TV alone. Where headphones go silent with the
 * speaker it says so, or they would seem broken. */
static const char *sound_tv_word(void)
{
	const speaker_quiet_kind kind = !g_shot_screenshare ? plat_speaker_quiet_kind()
	                              : shot_is("tv-all") ? SPEAKER_QUIET_ALL : SPEAKER_QUIET_SPEAKER;

	return T(kind == SPEAKER_QUIET_ALL ? S_SCREENSHARE_TV_SOUND_TV_ALL : S_SCREENSHARE_TV_SOUND_TV);
}

static void screenshare_sound_apply(bool tv_only)
{
	g_tv_only = tv_only;
	db_set_str(db_dev(), SOUND_KEY, tv_only ? "tv" : "both");
}

/* The speaker is quiet for as long as a TV shows the handheld and the choice
 * is the TV alone, and not a moment longer: said at every look, so a TV that
 * went away, a stop, or the other choice all end it the same way. The device
 * itself also lets go when the share's program is gone (src/speakerquiet.h).
 * Over a game the level is Diatom's to write. */
static void sound_follow(void)
{
	if (!screenshare_tv_here()) return;     /* never asked for, so no look at a share either */
	plat_speaker_quiet(sharetv_state() == TV_ON && sound_quiet_here() && sound_tv_only(), !g_over_game);
}

void screenshare_sound_start(void)
{
	bool all;

	if (!screenshare_tv_here() || !spkquiet_kept(&all)) return;
	spkquiet_keep(false, all);
}

/* A Bluetooth headset has the sound: it never reaches where the share
 * listens, so the TV plays none. The page says so. */
static bool sound_on_headset(void)
{
	aout_state st = aout_now();

	return aout_resolve(&st) == AOUT_BT;
}

/* Both shares ended, and waited for. A failure of the TV's that was not shown
 * yet stays for its page: that share has ended. */
static void end_both(void)
{
	screenshare_stop();
	browser_link_end();
	if (!screenshare_tv_here()) return;
	if (sharetv_state() == TV_FAILED) sharetv_settle();
	else sharetv_stop();
}

static unsigned g_screenshare_session;
unsigned screenshare_radio_session(void)
{
	const tv_state tv = tv_now();

	return (g_screenshare_session << 2) | (screenshare_on() && !on_cable() ? 1u : 0u) |
	       (tv == TV_ON || tv == TV_ASKING ? 2u : 0u);
}

bool screenshare_uses_hotspot(void) { return screenshare_on() && on_hotspot(); }

void screenshare_stop_wifi(void)
{
	if (screenshare_on() && !on_cable()) {
		end_both();
		sharefront_end();
	} else if (screenshare_tv_here() && (tv_now() == TV_ON || tv_now() == TV_ASKING)) {
		sharetv_stop();
	}
	sound_follow();
}

/* The words for a share that ends, by whom it was to */
static str_id stopped_words(void) { return screenshare_on() || !screenshare_tv_here() ? S_SCREENSHARE_NEWS_STOPPED : S_SCREENSHARE_NEWS_TV_STOPPED; }

/* A share left alone (src/shareidle.h): the pop-up, and the end once a TV had
 * the time to show it */
static void alone_look(unsigned now, unsigned unused_ms)
{
	switch (screenshare_alone_step(&g_alone, screenshare_running(), mp4c_playing(), unused_ms, now)) {
	case SCREENSHARE_ALONE_SAY:
		fprintf(stderr, "share: no button for an hour and nothing plays, the share ends\n");
		stopped_say(T(stopped_words()));
		break;
	case SCREENSHARE_ALONE_END:
		end_both();
		break;
	case SCREENSHARE_ALONE_NOTHING:
		break;
	}
}

/* The address a person types: zyperos.local, and port 80 leading to the page
 * (src/sharefront.h). Both are only borrowed. File Transfer and every other
 * page of the launcher's own server (hare_start), and ZyperNet's, come before
 * a share on port 80; and they and SSH keep the name for themselves. */
static void address_look(unsigned now)
{
	const bool with_guest = zn_page_served();

	sharefront_look(&(sharefront_facts){
		/* On the hotspot the door is also what opens the phone's sign-in
		 * sheet: every name leads to the handheld there, and a phone that
		 * joins asks one of them on port 80. */
		.addr = screenshare_on() && !g_port_menu && webway_door(&g_via) ? screenshare_host() : NULL, .port = screenshare_port(),
		.name_held = g_xs.on || with_guest || dev_ssh_has_name(),
		.name_off = zn_own_radio() || share_holds_radio(),
		.door_held = g_xs.on || with_guest || httpd_running(),
		.sheet = webway_hot(&g_via) }, now);
	/* A browser uses the number first on Wi-Fi. The port-80 door, when
	 * open, serves both addresses. The QR link still targets the sender. */
	screenshare_known_as(on_cable() ? sharefront_name() : NULL, sharefront_open());
}

/* While somebody watches, the handheld does not turn itself off for being
 * idle: a film, or a game that plays itself, is watched with no button
 * pressed (src/taskhold.h, as a browser on File Transfer). An hour of that
 * with no button and nothing playing ends the share, and with it this. */
static void poll_at(unsigned now, unsigned unused_ms)
{
	screenshare_first_look(&g_first, record_runs());
	if (g_unsaid) {
		g_unsaid = false;
		stopped_say(T(g_unsaid_words));
	}
	webway_poll(&g_via);
	screenshare_tick(now);
	if (!screenshare_on() && !code_page_here()) browser_link_end();
	if (screenshare_tv_here()) sharetv_tick(now);
	if (recsign_refused()) screenshare_leave(SCREENSHARE_WAY_NO_SIGN);
	alone_look(now, unused_ms);
	address_look(now);
	sound_follow();
	if (screenshare_watched()) task_note(TASK_SCREENSHARE, now);
}

void screenshare_poll(app *a)
{
	const unsigned now = plat_now_ms();

	g_game_unused = false;      /* a game that ended first took it along */
	poll_at(now, idle_unused_ms(&a->idle, now));
}

void screenshare_game_unused(void) { g_game_unused = true; }

/* The buttons are Diatom's over a game, and so is the clock: it says when the
 * hour is over, and until then the handheld is in use */
void screenshare_poll_game(void)
{
	const unsigned unused_ms = g_game_unused ? SCREENSHARE_ALONE_MS : 0;

	g_game_unused = false;
	g_over_game = true;
	poll_at(plat_now_ms(), unused_ms);
	g_over_game = false;
}

bool screenshare_running(void)
{
	const tv_state tv = tv_now();

	return screenshare_on() || tv == TV_ASKING || tv == TV_ON;
}

bool screenshare_watched(void) { return screenshare_viewers() > 0 || tv_now() == TV_ON; }
bool screenshare_wifi_watched(void) { return (!on_cable() && screenshare_viewers() > 0) || tv_now() == TV_ON; }

bool screenshare_uses_network(void)
{
	const tv_state tv = tv_now();

	return (screenshare_on() && !on_cable() && !on_hotspot()) || tv == TV_ON || tv == TV_ASKING;
}

bool screenshare_uses_usb(void) { return on_cable() && screenshare_on(); }

/* ---- every way out (shareview_screen.h's screenshare_way) ------------------- */

/* What the pop-up says for `way`: a port, which cannot be shared, says why,
 * so that the player does not start the share again and wonder */
static str_id leave_words(screenshare_way way)
{
	if (way == SCREENSHARE_WAY_PORT) return S_SCREENSHARE_NEWS_PORT;
	return stopped_words();
}

/* A share to browsers goes on into a port where portkeys is there to hold it
 * and to put its sign up (src/sharetie.h) */
static bool g_into_port;

static bool port_takes(void)
{
	char bin[256];

	snprintf(bin, sizeof bin, "%s/portkeys", P_ROOT);
	/* portkeys can hold the sender's pipe, but cannot manage the USB role
	 * or keep the launcher's access point running. */
	return screenshare_on() && !on_cable() && !on_hotspot() && access(bin, X_OK) == 0;
}

void screenshare_leave(screenshare_way way)
{
	static const char *const name[] = {
		[SCREENSHARE_WAY_OFF] = "the handheld turns off", [SCREENSHARE_WAY_RESTART] = "the handheld restarts",
		[SCREENSHARE_WAY_DARK] = "the screen goes dark", [SCREENSHARE_WAY_LID] = "the lid shuts",
		[SCREENSHARE_WAY_DRIVE] = "the card goes to a computer", [SCREENSHARE_WAY_PORT] = "a port starts",
		[SCREENSHARE_WAY_NO_SIGN] = "the display takes no sign of it",
		[SCREENSHARE_WAY_NO_ANSWER] = "the capture does not answer",
	};
	/* Before the end, after which nothing is known of the share */
	const bool on = screenshare_running();
	const str_id words = leave_words(way);

	if (way == SCREENSHARE_WAY_PORT && port_takes()) {
		const bool tv = tv_now() == TV_ASKING || tv_now() == TV_ON;

		/* The loading page is still seen. What stands where the port cannot be
		 * shown is drawn now, by the last one who can. */
		g_into_port = true;
		reccard_port_ready(plat_renderer());
		if (screenshare_tv_here() && tv) {
			sharetv_stop_now();
			sound_follow();
			stopped_say(T(S_SCREENSHARE_NEWS_TV_STOPPED));
		}
		return;
	}
	/* Share Screen was never set up here, so the engine knows of no share
	 * and ends none. One that is there all the same is told to end by its
	 * own file, and not waited for. */
	if (!g_bin[0]) {
		sharesign_stop();
		return;
	}
	switch (way) {
	case SCREENSHARE_WAY_LID:
	case SCREENSHARE_WAY_PORT:
	case SCREENSHARE_WAY_NO_SIGN:
	case SCREENSHARE_WAY_NO_ANSWER:
		screenshare_stop_now();
		if (screenshare_tv_here() && sharetv_state() != TV_FAILED) sharetv_stop_now();
		break;
	case SCREENSHARE_WAY_OFF:
	case SCREENSHARE_WAY_RESTART:
	case SCREENSHARE_WAY_DARK:
	case SCREENSHARE_WAY_DRIVE:
		end_both();
		break;
	}
	browser_link_end();
	sharefront_end();
	sound_follow();                 /* the speaker back, where it was quiet for a TV */
	if (!on) return;
	fprintf(stderr, "share: ends, as %s\n", name[way]);
	if (way == SCREENSHARE_WAY_PORT) {
		/* On the port's loading page. If it could not be drawn there, the
		 * player still learns why the row says Off: the launcher that comes
		 * back after the port says it once (left_keep, left_take) */
		if (!stopped_say(T(words))) left_keep("port");
	} else if (way == SCREENSHARE_WAY_DARK || way == SCREENSHARE_WAY_LID || way == SCREENSHARE_WAY_NO_SIGN ||
	           way == SCREENSHARE_WAY_NO_ANSWER) {
		g_unsaid = true;
		g_unsaid_words = words;
	}
}

void screenshare_leave_finish(void)
{
	if (g_into_port && screenshare_on()) {
		if (screenshare_hand()) left_keep("into");
		else screenshare_stop_now();
	}
	g_into_port = false;
	sharefront_end();
	screenshare_settle();
	if (screenshare_tv_here()) sharetv_settle();
}

/* ---- MENU's row ----------------------------------------------------------- */

bool screenshare_row_here(void)
{
	static int has = -1;

	if (g_shot_screenshare) return true;
	/* In the in-game menu over a port, one that went into it, to look at and
	 * to stop. None starts there. */
	if (g_port_menu) {
		screenshare_tick(plat_now_ms());
		return screenshare_on();
	}
	if (has < 0) has = access(g_bin, X_OK) == 0;
	return has > 0;
}

bool screenshare_rests(void)
{
	const match_play *m = match_playing();

	return m && m->match != GM_MATCH_HERE && !screenshare_on() && tv_now() == TV_OFF;
}

/* Asked at every build of a menu's rows and at every key in it: the
 * network's address is read once a second at most, and not at all where the
 * row is not there */
bool screenshare_row_live(void)
{
	static unsigned at;
	static bool any, live;
	const unsigned now = plat_now_ms();
	char addr[48];

	if (g_shot_screenshare) return true;
	if (screenshare_on() || tv_now() != TV_OFF) return true;
	if (!screenshare_row_here() || screenshare_rests()) return false;
	if (!any || now - at >= 1000) {
		live = op_net_addr(addr, sizeof addr) || shareusb_available() || hotspot_ok();
		at = now;
		any = true;
	}
	return live;
}

const char *screenshare_row_tv(void)
{
	if (g_shot_screenshare) return shot_tv() ? SHOT_TV : NULL;
	return tv_now() == TV_ASKING || tv_now() == TV_ON ? sharetv_name() : NULL;
}

const char *screenshare_row_value(void)
{
	const int n = g_shot_screenshare ? (shot_is("watching") ? 2 : 0) : screenshare_viewers();
	const tv_state tv = tv_now();

	/* The TV that shows it, by its name; one that is still asked, with the word for that */
	if (g_shot_screenshare ? shot_tv() : tv == TV_ASKING || tv == TV_ON) {
		const char *name = private_name(g_shot_screenshare ? SHOT_TV : sharetv_name());

		if (!g_shot_screenshare && tv == TV_ASKING) snprintf(g_value, sizeof g_value, T(S_SCREENSHARE_TV_ASKING), name);
		else snprintf(g_value, sizeof g_value, "%s", name);
		return g_value;
	}
	if (g_shot_screenshare && screenshare_tv_here()) return T(S_MENU_OFF_TITLE);
	if (!g_shot_screenshare && !screenshare_on())
		return screenshare_row_live() || screenshare_rests() ? T(S_MENU_OFF_TITLE) : T(S_MENU_NOT_CONNECTED);
	if (n > 0) snprintf(g_value, sizeof g_value, TN(S_SCREENSHARE_VALUE_WATCHING, n), n);
	else snprintf(g_value, sizeof g_value, "%s", T(S_SCREENSHARE_VALUE_ON));
	return g_value;
}

/* ---- a page's pass ---------------------------------------------------------- */

/* What a page of Share Screen is over: the shelf (all NULL), or a paused game
 * with the in-game menu's backdrop and power rule */
typedef struct {
	void (*backdrop)(app *a, void *ctx, float scrim);
	menu_result (*on_power)(app *a, void *ctx);
	void *ctx;
	bool no_quit;       /* over Quick Settings: X is nothing here */
} page_over;

typedef enum {
	PASS_ON,            /* the page goes on */
	PASS_OFF,           /* the launcher ends or the handheld turns off: the page is closed */
	PASS_GAME_ENDS,     /* the power rule ran over a game: closed too, and the menu under it is done */
	PASS_QUIT,          /* X over a game: closed, and the in-game menu quits the game (screenshare_quit_asked) */
} page_pass;

/* The start of a pass: the buttons read, and what ends every page */
static bool g_quit_asked;       /* X was pressed on a page over a game */

bool screenshare_quit_asked(void)
{
	const bool asked = g_quit_asked;

	g_quit_asked = false;
	return asked;
}

static page_pass pass_begin(app *a, const page_over *o, int lv)
{
	plat_input_poll(&a->in);
	mp4_poll();
	aout_apply(false);
	if (a->in.quit_requested) {
		a->running = false;
		panel_close(a, lv, true);
		return PASS_OFF;
	}
	/* X over a paused game is Quit, as from any row and any page of the
	 * in-game menu (DESIGN.md 11.28): heard as A is, and done by that menu
	 * once every page of this one has closed. Y on the hotspot page
	 * switches between its network and browser codes. */
	if (g_quit_asked || (o->on_power && !o->no_quit && a->in.pressed[IN_X])) {
		if (!g_quit_asked) uisound_play(DS_SOUND_ACCEPT);
		g_quit_asked = true;
		panel_close(a, lv, true);
		return PASS_QUIT;
	}
	if (a->in.pressed[IN_X] || (a->in.pressed[IN_Y] && !(on_hotspot() && code_page_here() && screenshare_on())) || a->in.pressed[IN_SELECT]) uisound_play(DS_SOUND_DENY);
	if (a->in.pressed[IN_POWER] || idle_due(a)) {
		/* Over a game the power button ends the game, by its menu's rule */
		if (o->on_power) {
			o->on_power(a, o->ctx);
			panel_close(a, lv, true);
			return PASS_GAME_ENDS;
		}
		panel_close(a, lv, true);
		power_off(a);
		return PASS_OFF;
	}
	return PASS_ON;
}

/* What the page is over, drawn, with the scrim at `k` */
static void pass_under(app *a, const page_over *o, float k)
{
	if (o->backdrop) {
		o->backdrop(a, o->ctx, k);
		return;
	}
	tick_tint(a);
	tick_theme(a);
	draw_shelf(a);
	ui_scrim_k(a->r, 0, k);
}

static void pass_end(app *a)
{
	plat_draw_osd(a->r);
	plat_present();
	ui_frame_rest(8);
}

/* A new browser share always starts with a choice. Unavailable routes stay
 * in their rows, so a plug cannot move a different one under the cursor. */
static void ways_show(app *a, int sel, const bool ready[WATCH_WAYS], bool show)
{
	const bool privacy = sel == WATCH_WAYS;
	const key_hint keys[] = { { "B", T(S_REPORT_KEY_BACK) }, { "A", T(privacy ? S_KEYHINT_CHANGE : S_KEYHINT_CHOOSE) } };
	const char *const icons[] = { "cable", "wifi-3", "hotspot", "padlock" };
	const str_id label[] = { S_QUICKRADIO_USB_CABLE, S_MENU_WIFI, S_SYSMENU_HOTSPOT };
	const str_id hint[] = { S_SCREENSHARE_WAY_USB, S_SCREENSHARE_WAY_WIFI, S_SCREENSHARE_WAY_HOT };
	menu_row rows[WATCH_WAYS + 2];
	int marks[WATCH_WAYS + 1];

	for (int i = 0; i < WATCH_WAYS; i++) {
		const str_id off = i == WATCH_HOTSPOT ? S_KEYHINT_NOT_NOW : S_MENU_NOT_CONNECTED;
		rows[i] = (menu_row){ T(label[i]), T(ready[i] ? hint[i] : off), ready[i] };
		marks[i] = (QUICKART_MARK + quickart_at(icons[i])) | (ready[i] ? 0 : DS_LIST_DISABLED);
	}
	rows[WATCH_WAYS] = (menu_row){ T(S_SCREENSHARE_HIDE), T(show ? S_SCREENSHARE_HIDE_OFF : S_SCREENSHARE_HIDE_ON), true };
	marks[WATCH_WAYS] = (QUICKART_MARK + quickart_at(icons[WATCH_WAYS])) | (show ? DS_LIST_OFF : DS_LIST_ON);
	rows[WATCH_WAYS + 1] = MENU_NOTE(keyhints_legend(keys, privacy || ready[sel] ? 2 : 1));
	tiles_show(a, PANEL_LIST, T(S_SCREENSHARE_ROW), rows, WATCH_WAYS + 2, marks, WATCH_WAYS + 1, sel);
#ifdef ZYPEROS_DESK
	desk_note_focus(T(S_SCREENSHARE_ROW), sel, rows[sel].label);
#endif
}

typedef struct {
	const page_over *over;
	const bool *ready;
	bool power;
} privacy_ask;

static void privacy_under(app *a, void *ctx, float k)
{
	const privacy_ask *ask = ctx;

	pass_under(a, ask->over, 1);
	ways_show(a, WATCH_WAYS, ask->ready, false);
	ui_scrim_k(a->r, 1, k);
}

static menu_result privacy_power(app *a, void *ctx)
{
	privacy_ask *ask = ctx;

	ask->power = true;
	return ask->over->on_power(a, ask->over->ctx);
}

/* No saved preference. Only an explicit answer here can start one sender
 * with permission to show sensitive screens. A retry asks afresh. */
static page_pass choose_way(app *a, const page_over *o, watch_way *way, bool *show)
{
	int lv = panel_open(), sel = -1;
	bool ready[WATCH_WAYS] = { false };
	unsigned looked = 0;
	float k;

	*show = false;
	while (!want_quit && a->running) {
		const page_pass p = pass_begin(a, o, lv);
		const unsigned now = plat_now_ms();

		if (p != PASS_ON) return p;
		if (menu_leaving(a)) break;
		if (sel < 0 || now - looked >= 250 || a->in.pressed[IN_ACCEPT]) {
			char ip[48];

			looked = now;
			ready[WATCH_USB] = shareusb_available();
			ready[WATCH_WIFI] = op_net_addr(ip, sizeof ip);
			ready[WATCH_HOTSPOT] = hotspot_ok();
			if (sel < 0) {
				sel = WATCH_USB;
				for (int i = 0; i < WATCH_WAYS; i++) if (ready[i]) { sel = i; break; }
			}
		}
		if (in_repeat(&a->in, IN_DOWN)) sel = list_step_heard(a, IN_DOWN, WATCH_WAYS + 1, sel);
		if (in_repeat(&a->in, IN_UP)) sel = list_step_heard(a, IN_UP, WATCH_WAYS + 1, sel);
		if (sel == WATCH_WAYS && (a->in.pressed[IN_ACCEPT] || a->in.pressed[IN_LEFT] || a->in.pressed[IN_RIGHT])) {
			if (*show) {
				*show = false;
				uisound_play(DS_SOUND_ACCEPT);
			} else {
				privacy_ask ask = { o, ready, false };
				const menu_style style = { .backdrop = privacy_under, .on_power = o->on_power ? privacy_power : NULL };
				char question[1024];

				cq_text(CQ_SHARE_SHOW_ALL, question, sizeof question);
				*show = confirm_ask_over(a, CQ_SHARE_SHOW_ALL, question, &style, &ask);
				memset(&a->in, 0, sizeof a->in);
				if (ask.power || !a->running) {
					panel_close(a, lv, true);
					return ask.power ? PASS_GAME_ENDS : PASS_OFF;
				}
			}
			continue;
		} else if (a->in.pressed[IN_ACCEPT]) {
			if (ready[sel]) {
				*way = (watch_way)sel;
				uisound_play(DS_SOUND_ACCEPT);
				panel_close(a, lv, false);
				return PASS_ON;
			}
			uisound_play(DS_SOUND_DENY);
		}
		levels_keys(&a->in, BOOST_HIDE);
		screenshare_poll(a);
		if (!panel_frame(a, lv, &k)) continue;
		pass_under(a, o, k);
		ways_show(a, sel, ready, *show);
		pass_end(a);
	}
	panel_close(a, lv, !a->running);
	return PASS_QUIT;
}

/* ---- the code's page -------------------------------------------------------- */

static bool recording_first(void);

/* What the page shows: the share as it starts, on, and why there is none */
typedef enum { CODE_STARTS, CODE_USB, CODE_HOT, CODE_HOT_FAILED, CODE_HOT_GONE, CODE_ON, CODE_NO_WIFI, CODE_WIFI_GONE, CODE_USB_GONE, CODE_NO_START, CODE_NO_PICTURE, CODE_STOPPED } code_at;

/* The page is on screen and says itself why the share ended (op_notice) */
static bool g_code_page;
static code_at g_code_end = CODE_STOPPED;

static bool code_page_here(void) { return g_code_page; }
static void code_ended(screenshare_news what)
{
	char addr[48];

	if (what == SCREENSHARE_NO_PICTURE) g_code_end = CODE_NO_PICTURE;
	else if (what == SCREENSHARE_STOPPED && on_hotspot()) g_code_end = op_browser_addr(addr, sizeof addr) ? CODE_STOPPED : CODE_HOT_GONE;
	else if (what == SCREENSHARE_STOPPED && on_cable()) g_code_end = op_browser_addr(addr, sizeof addr) ? CODE_STOPPED : CODE_USB_GONE;
	else if (what == SCREENSHARE_STOPPED) g_code_end = op_net_addr(addr, sizeof addr) ? CODE_STOPPED : CODE_WIFI_GONE;
}

/* Private whole while it has a code: src/sharepanel.c marks its frame, and
 * the copy that leaves too, whose rows carry all of its text */
static void code_show(app *a, code_at at, const char *code, const char *address, const char *pin, int n, bool smaller)
{
	static char watching[48], computer[192], status[384];
	sharepanel p = { .look = SHAREPANEL_CODE };
	const bool starting = at == CODE_STARTS || at == CODE_USB || at == CODE_HOT;
	static char local[80];

	p.keys[p.nkeys++] = (key_hint){ "B", T(starting || at == CODE_ON ? S_KEYHINT_CLOSE : S_REPORT_KEY_BACK) };
	switch (at) {
	case CODE_HOT:
		p.sub = T(S_XFER_STARTING_HOTSPOT);
		break;
	case CODE_HOT_FAILED:
		p.sub = T(S_XFER_HOTSPOT_FAILED);
		break;
	case CODE_HOT_GONE:
		p.sub = T(S_XFER_HOTSPOT_STOPPED);
		break;
	case CODE_STARTS:
	case CODE_USB:
		p.sub = T(at == CODE_USB ? S_XFER_CONNECTING : S_MESH_GETTING_CODE);
		p.rows[p.n++] = (menu_row){ "", "", false };
		p.rows[p.n++] = (menu_row){ "PIN", "", false };
		p.note = at != CODE_USB ? T(S_SCREENSHARE_SCAN) : T(plat_usb_port()->cable_hint ? plat_usb_port()->cable_hint : S_QUICKRADIO_USB_CABLE);
		break;
	case CODE_ON:
		/* The waiting dots already show that no viewer has joined.
		 * Keep the privacy state visible without a scrolling sentence. */
		p.sub = on_cable() ? T(S_QUICKRADIO_USB_CABLE) : "";
		if (n > 0) {
			snprintf(watching, sizeof watching, TN(S_SCREENSHARE_VALUE_WATCHING, n), n);
			p.sub = watching;
			p.look |= SHAREPANEL_HERE;
		}
		snprintf(status, sizeof status, "%s%s%s %s", p.sub, *p.sub ? " · " : "", T(S_SCREENSHARE_HIDE),
		         T((screenshare_show_sensitive() || shot_is("watching-open")) ? S_MENU_OFF_TITLE : S_MENU_ON_TITLE));
		p.sub = status;
		p.rows[p.n++] = (menu_row){ code, address, false };
		if (g_shot_screenshare && !shot_is("code-long") && !on_cable()) {
			/* The shot has no responder. Supply both display lines together. */
			if (!on_hotspot()) p.rows[0].value = pose_name("192.168.1.45:81");
			p.more = pose_name("zyperos-2.local:81");
		}
		else if (!on_cable() && local_address(local, sizeof local, address)) p.more = local;
		if (pin[0]) p.rows[p.n++] = (menu_row){ "PIN", pin, false };
		else p.rows[p.n++] = (menu_row){ T(S_SCREENSHARE_NEWS_PIN_OFF), NULL, false };
		p.note = T(smaller ? S_SCREENSHARE_NEWS_SMALLER : pin[0] ? S_SCREENSHARE_SCAN : S_SCREENSHARE_SCAN_ONLY);
		if (on_cable() && pin[0] && !smaller) {
			snprintf(computer, sizeof computer, T(S_MULTIPLAYER_COMPUTER), address);
			p.note = computer;
		}
		if (on_hotspot()) {
			p.look |= SHAREPANEL_HIDE;
			p.keys[p.nkeys++] = (key_hint){ "Y", T(S_HOTPANEL_NETWORK) };
		}
		p.keys[p.nkeys++] = (key_hint){ "A", T(S_SCREENSHARE_STOP) };
		break;
	case CODE_NO_WIFI:
		p.sub = T(S_MENU_NOT_CONNECTED);
		p.note = T(S_SCREENSHARE_NEEDS_NET);
		break;
	case CODE_USB_GONE:
		p.sub = T(S_XFER_CABLE_UNPLUGGED);
		break;
	case CODE_WIFI_GONE:
		p.sub = T(S_SCREENSHARE_WIFI_GONE);
		p.note = T(S_SCREENSHARE_WIFI_GONE_LINE);
		break;
	case CODE_NO_START:
		p.sub = T(S_SCREENSHARE_NO_START);
		break;
	case CODE_NO_PICTURE:
		p.sub = T(S_SCREENSHARE_NEWS_NO_PICTURE);
		break;
	case CODE_STOPPED:
		p.sub = T(S_SCREENSHARE_NEWS_STOPPED);
		break;
	}
	if (tv_now() != TV_OFF) p.look |= SHAREPANEL_HIDE;
	if (!starting && at != CODE_ON) {
		p.look |= SHAREPANEL_GONE | SHAREPANEL_WARN;
		p.keys[p.nkeys++] = (key_hint){ "A", T(S_SCREENSHARE_KEY_SHARE) };
	}
	sharepanel_show(a, &p);
}

/* The Wi-Fi code joins the network, and the phone's sign-in sheet opens the
 * share's page by itself and asks for the PIN, so it stands here too. Y
 * switches to the browser code, whose key needs none. The default codepage
 * privacy covers credentials during the transition as well as while this page
 * is on screen. */
static void network_show(app *a, const char *qr, const char *ssid, const char *pass, const char *address, const char *pin)
{
	const key_hint keys[] = {
		{ "B", T(S_KEYHINT_CLOSE) }, { "Y", T(S_SCREENSHARE_ADDRESS) }, { "A", T(S_SCREENSHARE_STOP) }
	};
	char local[80];
	codepage p = { .title = T(S_SCREENSHARE_ROW), .sub = T(S_SYSMENU_HOTSPOT), .qr = qr,
	               .state = CODEPAGE_STILL, .legend = keyhints_legend(keys, 3) };

	p.part[p.n++] = (codepage_part){ CODEPAGE_NAME, T(S_HOTPANEL_NETWORK), ssid, NULL };
	p.part[p.n++] = (codepage_part){ CODEPAGE_NAME, T(S_PANEL_PASSWORD), pass, NULL };
	p.part[p.n++] = (codepage_part){ CODEPAGE_ADDRESS, T(S_SCREENSHARE_ADDRESS), address,
	                                 g_shot_screenshare ? pose_name("zyperos-2.local:81") :
	                                 local_address(local, sizeof local, address) ? local : NULL };
	if (pin[0]) p.part[p.n++] = (codepage_part){ CODEPAGE_CELLS, "PIN", pin, NULL };
	codepage_show(a, &p);
}

static void screenshare_show(app *a, code_at at)
{
	if (at == CODE_ON && on_hotspot() && g_join_page) {
		network_show(a, hotspot_qr_text(), hotspot_ssid(), hotspot_password(), screenshare_address(), screenshare_pin());
		return;
	}
	if (at != CODE_ON) code_show(a, at, "", "", "", 0, false);
	else code_show(a, at, screenshare_code(), screenshare_address(), screenshare_pin(), screenshare_viewers(), screenshare_smaller());
}

/* A share to a phone or a computer, started if none runs */
static code_at browsers_start(watch_way way, bool show)
{
	screenshare_fail why;
	char addr[48];

	/* An end that says no more than that it is one: never the last share's */
	g_code_end = CODE_STOPPED;
	if (screenshare_on()) return CODE_ON;
	if (way == WATCH_USB && !on_cable()) {
		if (!shareusb_available()) return CODE_USB_GONE;
		webway_open(&g_via, HOT_WATCH, WEBWAY_CABLE);
	}
	if (way == WATCH_HOTSPOT) {
		if (!on_hotspot()) {
			if (!hotspot_ok() || !webway_open(&g_via, HOT_WATCH, WEBWAY_HOTSPOT)) return CODE_HOT_FAILED;
			g_join_page = true;
		}
		webway_poll(&g_via);
		if (webway_starting(&g_via)) return CODE_HOT;
		if (!op_browser_addr(addr, sizeof addr)) {
			browser_link_end();
			return CODE_HOT_FAILED;
		}
	}
	/* As Multiplayer's page does, wait here for the gadget's asynchronous bind.
	 * There is no sender, capture or PIN while waiting. B releases the hold. */
	if (on_cable() && !op_browser_addr(addr, sizeof addr)) return CODE_USB;
	/* Invalidate a pending stop on every new sender attempt, even when
	 * the previous route disappeared and the new start fails. */
	if (!screenshare_on()) g_screenshare_session++;
	webtheme_write(WEBTHEME_FILE, theme()->accent, look_square());
	if ((why = screenshare_start_choice(false, show)) == SCREENSHARE_OK) return CODE_ON;
	uisound_play(DS_SOUND_DENY);
	if (on_hotspot()) {
		browser_link_end();
		return why == SCREENSHARE_NO_NET ? CODE_HOT_GONE : CODE_NO_START;
	}
	if (on_cable()) {
		browser_link_end();
		return why == SCREENSHARE_NO_NET ? CODE_USB_GONE : CODE_NO_START;
	}
	return why == SCREENSHARE_NO_NET ? CODE_NO_WIFI : CODE_NO_START;
}

/* The code's page, which starts the share where none runs, once it is seen
 * itself: until B (the share goes on) or A (it ends). What goes wrong stands
 * on it, and A there tries again. The power button and Auto Off end the share
 * with the page (power_off's screenshare_leave). True when the power rule ran
 * over a game. */
static bool screenshare_screen(app *a, const page_over *o, watch_way way, bool show)
{
	code_at at = screenshare_on() ? CODE_ON : CODE_STARTS;
	bool done = false;
	unsigned shown = 0;
	int lv;
	float k;

	g_code_end = CODE_STOPPED;
	sharepanel_fresh();
	lv = panel_open();
	g_code_page = true;
	while (!done && !want_quit && a->running) {
		const page_pass p = pass_begin(a, o, lv);

		if (p != PASS_ON) {
			g_code_page = false;
			if (!screenshare_on()) browser_link_end();
			return p == PASS_GAME_ENDS;
		}
		if (menu_leaving(a)) done = true;
		if (!done && at == CODE_ON && on_hotspot() && a->in.pressed[IN_Y]) {
			g_join_page = !g_join_page;
			uisound_play(DS_SOUND_ACCEPT);
		}
		if (!done && a->in.pressed[IN_ACCEPT]) {
			if (at == CODE_ON) {
				uisound_play(DS_SOUND_BACK);
				screenshare_stop();
				done = true;
			} else if (at != CODE_STARTS && at != CODE_USB && at != CODE_HOT && (screenshare_running() || !recording_first())) {
				const page_pass choice = choose_way(a, o, &way, &show);

				if (choice == PASS_GAME_ENDS || choice == PASS_OFF) {
					g_code_page = false;
					panel_close(a, lv, true);
					return choice == PASS_GAME_ENDS;
				}
				if (choice != PASS_ON) continue;
				at = CODE_STARTS;
				shown = 0;
			}
		}
		levels_keys(&a->in, BOOST_HIDE);
		if (!done && (at == CODE_USB || at == CODE_HOT || (at == CODE_STARTS && shown && plat_now_ms() - shown >= DS_MS_MOVE))) at = browsers_start(way, show);
		screenshare_poll(a);
		if (!done && at == CODE_ON && !screenshare_on()) {
			browser_link_end();
			uisound_play(DS_SOUND_DENY);
			at = g_code_end;
		}
		if (!panel_frame(a, lv, &k)) continue;
		pass_under(a, o, k);
		/* Stopped by A: the page as it was drawn last leaves */
		if (at != CODE_ON || screenshare_on()) screenshare_show(a, at);
		pass_end(a);
		if (!shown) shown = plat_now_ms();
	}
	g_code_page = false;
	if (!screenshare_on()) browser_link_end();
	panel_close(a, lv, false);
	return false;
}

/* One at a time: true while a recording runs, for a press that only says so.
 * The same press again ends the recording and the share goes on.
 *
 * The recording is kept, whole, and is in the Album: record_stop is what a
 * hold for its end does too, and nothing here throws one away. A game's own:
 * Diatom closes the file in its menu and answers with its name (SETREC end=1,
 * rec_ended_by_launcher in diatom/src/main.c), before the share starts. The
 * whole screen's: zyrec is told STOP, finishes the file by itself beside the
 * share, and sysrec_poll says "saved" once it is whole; the capture goes on
 * for the share. What a full or failing card cut short waits for the Album to
 * make it whole (src/albummend.h), as after every recording. */
static bool recording_first(void)
{
	switch (screenshare_first_press(&g_first, record_runs(), plat_now_ms())) {
	case SCREENSHARE_GO:
		break;
	case SCREENSHARE_END_IT:
		fprintf(stderr, "share: asked for again: the recording ends\n");
		record_stop();
		break;
	case SCREENSHARE_SAY:
		uisound_play(DS_SOUND_DENY);
		mk_say(TOASTART_TV, TOAST_WARNING, T(S_SCREENSHARE_ROW), T(S_SCREENSHARE_BUSY_RECORDING));
		return true;
	}
	return false;
}

/* ---- a TV's page -------------------------------------------------------------- */

enum { TV_ROW_SOUND, TV_ROW_PHONES, TV_ROW_STOP, TV_ROWS };

/* Which row the cursor's place is, and how many there are */
static int tv_row(int sel) { return sel; }
static int tv_rows(void) { return TV_ROWS; }

/* The line for a TV that shows the picture and plays no sound: it takes
 * none, or the capture has none to give */
static const char *tv_no_sound_line(void) { return T(S_SCREENSHARE_TV_NO_SOUND); }

/* No sound for this long before the page says so: a share's first moments
 * have none yet */
#define NO_SOUND_MS 3000

typedef struct {
	tv_state st;
	tv_why why;
	const char *name;
	bool slow, no_wifi, tv_only, headset, no_sound;
	int viewers, sel;
	unsigned every;
} tv_view;

static void tv_show(app *a, const tv_view *v)
{
	char sound[64], watching[48];
	sharepanel p = { .look = SHAREPANEL_TV, .sel = v->sel, .every = v->every };

	p.keys[p.nkeys++] = (key_hint){ "B", T(S_REPORT_KEY_BACK) };
	if (v->st == TV_FAILED) {
		str_id line = S_SCREENSHARE_TV_GONE, note = S_SCREENSHARE_TV_GONE_LINE;

		if (v->why == TV_WHY_CANNOT) {
			line = S_SCREENSHARE_TV_CANNOT;
			note = S_SCREENSHARE_TV_CANNOT_LINE;
		} else if (v->why == TV_WHY_TAKEN) {
			line = S_SCREENSHARE_TV_TAKEN;
		}
		p.sub = T(line);
		p.name = v->name;
		if (v->why == TV_WHY_GONE && v->no_wifi) {
			p.sub = T(S_SCREENSHARE_WIFI_GONE);
			p.name = NULL;
			note = S_SCREENSHARE_WIFI_GONE_LINE;
		}
		p.note = T(note);
		p.look |= SHAREPANEL_WARN | SHAREPANEL_GONE;
	} else if (v->st == TV_ON) {
		p.sub = T(S_SCREENSHARE_TV_SHOWS);
		p.name = v->name;
		if (v->slow) {
			p.sub = T(S_SCREENSHARE_TV_SLOW);
			p.name = NULL;
			p.look |= SHAREPANEL_WARN;
		}
		/* No sound at all on the TV is more to know than a slow one, and
		 * where the sound is instead more than that there is none */
		if (v->no_sound && tv_no_sound_line()) {
			p.sub = tv_no_sound_line();
			p.name = NULL;
			p.look |= SHAREPANEL_WARN;
		}
		if (v->headset) {
			p.sub = T(S_SCREENSHARE_TV_HEADSET);
			p.name = NULL;
			p.look |= SHAREPANEL_WARN;
		}
		p.look |= SHAREPANEL_LIVE;
		/* Between the two marks that say Left and Right change it; with
		 * nothing to change, the plain word for where it plays: on both */
		if (sound_choice_here()) {
			const char *where = v->tv_only ? sound_tv_word() : T(S_SCREENSHARE_TV_SOUND_BOTH);

			snprintf(sound, sizeof sound, "\u2039 %s \u203a", where);
			ui_fit_drawn(where);    /* drawn between its marks, said alone to the host's check */
		} else {
			snprintf(sound, sizeof sound, "%s", T(S_SCREENSHARE_TV_SOUND_BOTH));
		}
		if (v->viewers > 0) snprintf(watching, sizeof watching, TN(S_SCREENSHARE_VALUE_WATCHING, v->viewers), v->viewers);
		else snprintf(watching, sizeof watching, "%s", T(S_SCREENSHARE_TV_SHOW_CODE));
		p.rows[p.n++] = (menu_row){ T(S_SCREENSHARE_TV_SOUND), sound, true };
		p.rows[p.n++] = (menu_row){ T(S_SCREENSHARE_TV_PHONES), watching, true };
		p.rows[p.n++] = (menu_row){ T(S_SCREENSHARE_STOP), NULL, true };
		/* No key's word on a row that A does nothing on */
		if (tv_row(v->sel) != TV_ROW_SOUND || sound_choice_here())
			p.keys[p.nkeys++] = (key_hint){ "A", T(tv_row(v->sel) == TV_ROW_SOUND ? S_KEYHINT_CHANGE
			                                      : tv_row(v->sel) == TV_ROW_PHONES ? S_SCREENSHARE_TV_SHOW_CODE : S_SCREENSHARE_STOP) };
	} else {
		p.sub = T(S_SCREENSHARE_TV_ASKING);
		p.name = v->name;
		p.look |= SHAREPANEL_WAIT;
		p.keys[p.nkeys++] = (key_hint){ "A", T(S_SCREENSHARE_STOP) };
	}
	sharepanel_show(a, &p);
}

/* The page of the TV a share is to: asking it, on, or why it ended. B leaves
 * and the share goes on; a failure is seen once its page is left. True when
 * the power rule ran over a game. */
static bool tv_page(app *a, const page_over *o)
{
	tv_state was = sharetv_state();
	char addr[48];
	bool done = false;
	tv_view v = { .tv_only = sound_tv_only(), .no_wifi = !op_net_addr(addr, sizeof addr) };
	unsigned sound_at = plat_now_ms();     /* the TV had sound then, or nothing was to be had */
	int lv;
	float k;

	sharepanel_fresh();
	lv = panel_open();
	g_tv_page = true;
	while (!done && !want_quit && a->running) {
		const page_pass p = pass_begin(a, o, lv);

		if (p != PASS_ON) {
			g_tv_page = false;
			return p == PASS_GAME_ENDS;
		}
		if (menu_leaving(a)) {
			done = true;
		} else if (was == TV_ON) {
			const bool side = a->in.pressed[IN_LEFT] || a->in.pressed[IN_RIGHT];

			if (in_repeat(&a->in, IN_DOWN)) v.sel = list_step_heard(a, IN_DOWN, tv_rows(), v.sel);
			if (in_repeat(&a->in, IN_UP)) v.sel = list_step_heard(a, IN_UP, tv_rows(), v.sel);
			if (tv_row(v.sel) == TV_ROW_SOUND && !sound_choice_here()) {
				if (a->in.pressed[IN_ACCEPT]) uisound_play(DS_SOUND_DENY);
			} else if (tv_row(v.sel) == TV_ROW_SOUND && (side || a->in.pressed[IN_ACCEPT])) {
				moved_sound(a, a->in.pressed[IN_LEFT] ? IN_LEFT : a->in.pressed[IN_RIGHT] ? IN_RIGHT : IN_ACCEPT);
				v.tv_only = !v.tv_only;
				screenshare_sound_apply(v.tv_only);
			} else if (tv_row(v.sel) == TV_ROW_PHONES && a->in.pressed[IN_ACCEPT]) {
				/* Both at once: the TV goes on behind the code's screen, and
				 * what happens to it there is a pop-up's to say */
				uisound_play(DS_SOUND_ACCEPT);
				g_tv_page = false;
				watch_way way = WATCH_WIFI;
				bool show = false;
				const page_pass choice = screenshare_on() ? PASS_ON : choose_way(a, o, &way, &show);

				if (choice == PASS_OFF || choice == PASS_GAME_ENDS || (choice == PASS_ON && screenshare_screen(a, o, way, show))) {
					panel_close(a, lv, true);
					return choice != PASS_OFF;
				}
				g_tv_page = true;
				continue;
			}
		}
		if (!done && a->in.pressed[IN_ACCEPT] && (was == TV_ASKING || (was == TV_ON && tv_row(v.sel) == TV_ROW_STOP))) {
			uisound_play(DS_SOUND_BACK);
			sharetv_stop();
		}
		levels_keys(&a->in, BOOST_HIDE);
		screenshare_poll(a);
		v.st = sharetv_state();
		/* Stopped, or ended with no failure: the page as it was drawn last leaves */
		if (v.st == TV_OFF) break;
		if (v.st != was) {
			if (v.st == TV_ON) uisound_play(DS_SOUND_REWARD);
			if (v.st == TV_FAILED) {
				uisound_play(DS_SOUND_DENY);
				v.no_wifi = !op_net_addr(addr, sizeof addr);
			}
			was = v.st;
		}
		v.why = sharetv_why();
		v.name = private_name(sharetv_name());
		v.slow = sharetv_slow();
		v.headset = sound_on_headset();
		if (v.st != TV_ON || sharetv_sound()) sound_at = plat_now_ms();
		v.no_sound = plat_now_ms() - sound_at >= NO_SOUND_MS;
		v.viewers = screenshare_viewers();
		v.every = in_held_every(&a->in);
		if (!panel_frame(a, lv, &k)) continue;
		pass_under(a, o, k);
		tv_show(a, &v);
		pass_end(a);
	}
	g_tv_page = false;
	sharetv_seen();
	panel_close(a, lv, !a->running);
	return false;
}

/* ---- where to show it ----------------------------------------------------------- */

/* The search is said to go on this long while no TV has answered; one that
 * answers later still comes into the list */
#define LOOK_MS 1500

static void where_show(app *a, const tvfind_list *l, bool looking, int sel, unsigned every)
{
	sharepanel p = { .sub = T(S_SCREENSHARE_WHERE_SUB), .n = 1 + l->n, .sel = sel, .every = every };
	int i;

	static char watching[48];
	const bool on = !g_shot_screenshare && screenshare_on();

	/* A share to phones and computers that runs: its row says who watches, and A shows its code */
	if (on && screenshare_viewers() > 0) snprintf(watching, sizeof watching, TN(S_SCREENSHARE_VALUE_WATCHING, screenshare_viewers()), screenshare_viewers());
	else snprintf(watching, sizeof watching, "%s", T(S_SCREENSHARE_VALUE_ON));
	p.rows[0] = (menu_row){ T(S_SCREENSHARE_WHERE_PHONE), on ? watching : T(S_SCREENSHARE_WHERE_PHONE_LINE), true };
	/* Two TVs of one name are told apart by what they are */
	for (i = 0; i < l->n; i++)
		p.rows[1 + i] = (menu_row){ private_name(l->tv[i].name), tvfind_twin(l, i) && l->tv[i].model[0] ? private_name(l->tv[i].model) : T(S_SCREENSHARE_TV_LINE), true };
	if (looking) {
		p.look |= SHAREPANEL_WAIT;
		p.note = T(S_SCREENSHARE_TV_LOOKING);
	} else if (!l->n) {
		p.note = T(S_SCREENSHARE_TV_NONE);
		p.more = T(S_SCREENSHARE_TV_NONE_LINE);
	}
	p.keys[p.nkeys++] = (key_hint){ "B", T(S_REPORT_KEY_BACK) };
	p.keys[p.nkeys++] = (key_hint){ "A", T(on && sel == 0 ? S_SCREENSHARE_TV_SHOW_CODE : S_SCREENSHARE_KEY_SHARE) };
	sharepanel_show(a, &p);
}

_Static_assert(SHAREPANEL_ROWS == 1 + TVFIND_MAX, "every TV found has a row");

/* A share to the TV; what went wrong is said, and false. Its address is held
 * to the network the handheld is on at this moment. */
static bool tv_start(app *a, const cast_tv *tv)
{
	char addr[16], own[48];

	snprintf(addr, sizeof addr, "%d.%d.%d.%d", tv->addr[0], tv->addr[1], tv->addr[2], tv->addr[3]);
	if (tvfind_near(tv) && sharetv_start(tv->name, addr, tv->port, false)) {
		g_screenshare_session++;
		return true;
	}
	uisound_play(DS_SOUND_DENY);
	if (op_net_addr(own, sizeof own)) hometoast_sentences(TOASTART_SHARE_SCREEN, TOAST_FAILED, T(S_SCREENSHARE_SAID_NO_START), true);
	else say_needs_wifi();
	return false;
}

/* The list of places: a phone or a computer, and each TV the network has. A
 * starts the share and its own page follows. True when the power rule ran
 * over a game. */
static bool where_page(app *a, const page_over *o, bool show)
{
	const unsigned t0 = plat_now_ms();
	const bool reopened = screenshare_on();
	const bool search = tvfind_start("wlan0", t0);
	const tvfind_list *l = tvfind_found();
	bool done = false, picked = false;
	int lv, sel = 0;
	float k;

	sharepanel_fresh();
	lv = panel_open();
	while (!done && !want_quit && a->running) {
		const page_pass p = pass_begin(a, o, lv);
		const unsigned now = plat_now_ms();

		if (p != PASS_ON) {
			tvfind_stop();
			return p == PASS_GAME_ENDS;
		}
		/* A share lost while this list was open cannot grant a new
		 * session its old choice of connection. */
		if (reopened && !screenshare_on()) break;
		if (menu_leaving(a)) {
			done = true;
		} else {
			if (in_repeat(&a->in, IN_DOWN)) sel = list_step_heard(a, IN_DOWN, 1 + l->n, sel);
			if (in_repeat(&a->in, IN_UP)) sel = list_step_heard(a, IN_UP, 1 + l->n, sel);
			if (a->in.pressed[IN_ACCEPT]) {
				/* A recording can begin over this list too */
				if (!screenshare_running() && recording_first()) continue;
				uisound_play(DS_SOUND_ACCEPT);
				picked = !sel || tv_start(a, &l->tv[sel - 1]);
				if (picked) break;
				continue;
			}
		}
		/* After the press, so A is for the row that was on screen */
		tvfind_poll(now);
		levels_keys(&a->in, BOOST_HIDE);
		screenshare_poll(a);
		if (!panel_frame(a, lv, &k)) continue;
		pass_under(a, o, k);
		where_show(a, l, search && !l->n && now - t0 < LOOK_MS, sel, in_held_every(&a->in));
		pass_end(a);
	}
	/* A number alone: with no TV in the list, a report says whether one answered */
	fprintf(stderr, "share: the list of places is left, %d TVs found\n", l->n);
	tvfind_stop();
	panel_close(a, lv, !a->running);
	if (!picked) return false;
	return sel ? tv_page(a, o) : screenshare_screen(a, o, WATCH_WIFI, show);
}

/* ---- the row's A ------------------------------------------------------------------- */

static bool row_open(app *a, const page_over *at)
{
	const page_over o = *at;
	watch_way way = WATCH_WIFI;
	bool show = false;
	page_pass choice;

	if (tv_now() != TV_OFF) return tv_page(a, &o);
	if (screenshare_on()) {
		/* Reopening a running share must not change its route. */
		if (on_hotspot() || on_cable()) return screenshare_screen(a, &o, on_hotspot() ? WATCH_HOTSPOT : WATCH_USB, false);
		return screenshare_tv_here() ? where_page(a, &o, show) : screenshare_screen(a, &o, WATCH_WIFI, false);
	}
	choice = choose_way(a, &o, &way, &show);
	if (choice != PASS_ON) return choice == PASS_GAME_ENDS;
	if (recording_first()) return false;
	if (way == WATCH_WIFI && screenshare_tv_here()) return where_page(a, &o, show);
	return screenshare_screen(a, &o, way, show);
}

bool screenshare_row_open_over(app *a, void (*backdrop)(app *a, void *ctx, float scrim),
                         menu_result (*on_power)(app *a, void *ctx), void *ctx)
{
	return row_open(a, &(page_over){ backdrop, on_power, ctx, false });
}

bool screenshare_open_sheet(app *a, const menu_style *sheet)
{
	return row_open(a, &(page_over){ sheet->backdrop, sheet->on_power, NULL, true });
}

void screenshare_row_open(app *a) { screenshare_row_open_over(a, NULL, NULL, NULL); }

/* ---- the shots ------------------------------------------------------------------------ */

void screenshare_shot_draw(app *a)
{
	sharepanel_fresh();
	/* Match pass_under: a list opens over the shelf on its own layer. */
	if (shot_is("privacy-on") || shot_is("privacy-off") || shot_is("connections") ||
	    shot_is("connections-off") || shot_is("connections-wait")) ui_scrim(a->r, 0);
	if (shot_is("privacy-on") || shot_is("privacy-off")) {
		ways_show(a, WATCH_WAYS, (bool[]){ false, true, true }, shot_is("privacy-off"));
		return;
	}
	if (shot_is("connections")) {
		ways_show(a, WATCH_HOTSPOT, (bool[]){ true, true, true }, false);
		return;
	}
	if (shot_is("connections-off") || shot_is("connections-wait")) {
		ways_show(a, shot_is("connections-off") ? WATCH_WIFI : WATCH_USB, (bool[]){ false, true, false }, false);
		return;
	}
	if (shot_is("hotspot-address")) {
		g_via.kind = WEBWAY_HOTSPOT;
		code_show(a, CODE_ON, pose_name("http://10.42.1.1:81/#Zr8kQ2mXv7Lp4TnB"), pose_name("10.42.1.1:81"), pose_code("4071"), 0, false);
		g_via.kind = WEBWAY_WIFI;
		return;
	}
	if (shot_is("cable")) {
		g_via.kind = WEBWAY_CABLE;
		code_show(a, CODE_ON, pose_name("http://10.42.64.1:81/#Zr8kQ2mXv7Lp4TnB"), pose_name("10.42.64.1:81"), pose_code("4071"), 0, false);
		g_via.kind = WEBWAY_WIFI;
		return;
	}
	if (shot_is("hotspot")) {
		network_show(a, pose_name("WIFI:T:WPA;S:ZyperOS-7A2B;P:demo1234;;"), pose_name("ZyperOS-7A2B"),
		             pose_name("demo1234"), pose_name("10.42.1.1:81"), pose_code("4071"));
		return;
	}
	if (screenshare_tv_here() && !strncmp(g_shot_screenshare, "where", 5)) {
		static tvfind_list l;

		l.n = shot_is("where-none") || shot_is("where-looking") ? 0 : 2;
		snprintf(l.tv[0].name, sizeof l.tv[0].name, "%s", SHOT_TV);
		snprintf(l.tv[0].model, sizeof l.tv[0].model, "%s", pose_name("Bravia 4K"));
		snprintf(l.tv[1].name, sizeof l.tv[1].name, "%s", shot_is("where-twins") ? SHOT_TV : pose_name("Bedroom TV"));
		snprintf(l.tv[1].model, sizeof l.tv[1].model, "%s", pose_name("Streamer 4K"));
		where_show(a, &l, shot_is("where-looking"), 0, 0);
		return;
	}
	if (screenshare_tv_here()) {
		tv_show(a, &(tv_view){
			.st = shot_is("tv-asking") ? TV_ASKING : shot_tv() ? TV_ON : TV_FAILED,
			.why = shot_is("tv-cannot") ? TV_WHY_CANNOT : shot_is("tv-taken") ? TV_WHY_TAKEN : TV_WHY_GONE,
			.name = private_name(SHOT_TV), .slow = shot_is("tv-slow"), .headset = shot_is("tv-headset"), .no_sound = shot_is("tv-nosound"), .no_wifi = shot_is("tv-wifi"), .tv_only = true });
		return;
	}
	/* code-long: the longest address there is, with no name and port 80 taken; and each page with no code */
	code_show(a, shot_is("starts") ? CODE_STARTS : shot_is("no-wifi") ? CODE_NO_WIFI : shot_is("wifi-gone") ? CODE_WIFI_GONE
	          : shot_is("no-start") ? CODE_NO_START : shot_is("no-picture") ? CODE_NO_PICTURE : shot_is("stopped") ? CODE_STOPPED : CODE_ON,
	          pose_name(shot_is("code-long") ? "http://255.255.255.255:83/#Zr8kQ2mXv7Lp4TnB" : "http://192.168.1.45:81/#Zr8kQ2mXv7Lp4TnB"),
	          pose_name(shot_is("code-long") ? "255.255.255.255:83" : "zyperos.local"), shot_is("nopin") ? "" : pose_code("4071"),
	          shot_is("watching") || shot_is("watching-open") || shot_is("smaller") || shot_is("nopin") ? 2 : 0, shot_is("smaller"));
}
