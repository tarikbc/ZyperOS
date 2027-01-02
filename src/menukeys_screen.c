/* SPDX-License-Identifier: GPL-3.0-only */
/* See menukeys_screen.h, and src/menukeys.h for the rules. */
#include "menukeys_screen.h"

#include "aout_route.h"
#include "clock_saver.h"
#include "canvas.h"
#include "ctl_channel.h"   /* g_ctl_game: a game paused under the screen */
#include "ctl.h"      /* the MENU Button's word for Home's chord */
#include "db.h"
#include "dlq.h"
#include "ds/button.h"
#include "framegrab.h"
#include "inmodel.h"
#include "menubutton.h"
#include "tour.h"
#include "tourdevice.h"
#include "design.h"
#include "i18n.h"
#include "ingame_screen.h"
#include "levels.h"
#include "boost.h"
#include "mp4c.h"
#include "mp4lock.h"
#include "notice.h"
#include "nowplaying_screen.h"
#include "osdbar.h"   /* Hold to Unlock on the settings pill */
#include "panel.h"
#include "platform.h"
#include "private.h"
#include "record.h"
#include "shareview_screen.h"   /* a share left on under the lock */
#include "shotname.h"
#include "hometoast.h"
#include "shots_screen.h"
#include "sysrec_screen.h"
#include "ui.h"
#include "uisound.h"
#include "xfer_screen.h"   /* xs_moving */
#include "zyperdraw.h"
#include "safemove.h"

#include <SDL_image.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define MK_DB_KEY  "menukeys"
/* The folder of the launcher's own shots, under Screenshots/ beside the
 * systems' (src/shotname.h), and the "game" its names begin with */
#define MK_SHOT_FOLDER SHOT_LAUNCHER_DIR
/* The notice, as long as a game's screenshot notice is up (main.c, on_hotkey) */
#define MK_NOTICE_MS 1500
#define MK_NOTICE_LONG_MS 4000

static mk_table g_mk;
/* The player's MENU Button (src/menubutton.h), for the profile in force */
static mb_choice g_mb;
static app *g_app;
static bool g_cap, g_locked, g_tour, g_tour_record;
static int g_caught = -1;
static unsigned g_unlocks, g_tour_locks, g_tour_shots, g_own_menus;
/* This unit has no MENU key (mb_no_key), as kept in MB_NO_KEY_DB */
static bool g_no_key;
/* The board's device tree says so too (MB_NO_KEY_TREE) */
static bool g_tree_no_key;

/* src/hotkeys.h's keys as the handheld's buttons, its one table */
int mk_key_of(in_button b) { return hk_key_of(b); }
in_button mk_in_of(int key) { return hk_button(key); }

const mk_table *mk_now(void) { return &g_mk; }

void mk_put(const mk_table *t)
{
	char s[96];

	g_mk = *t;
	mk_store(t, s, sizeof s);
	if (s[0]) db_set_str(db_dev(), MK_DB_KEY, s);
	else db_del(db_dev(), MK_DB_KEY);
}

/* ---- MENU Button (src/menubutton.h) ---------------------------------------- */

mb_choice mk_menu_button(void) { return g_mb; }

const char *mk_menu_word(void) { return mb_menu_word(plat_profile(), mb_shown(plat_profile(), g_mb)); }

bool mk_menu_held(void) { return mb_held(mb_shown(plat_profile(), g_mb)); }

/* The glyph, handheld drawing and instructions all use the same key. */
static void menu_button_show(void)
{
	const in_button shown = mb_stand_in(mb_shown(plat_profile(), g_mb));
	const in_info *in = shown != IN_NONE ? in_info_of(shown) : NULL;

	ds_keys_menu_as(shown);
	tourdev_menu_key(in ? (td_key)in->key : TD_MENU);
	tour_menu_word(mk_menu_word());
	tour_menu_held(mk_menu_held());
}

/* Everything that reads it told: the buttons (the engine), what shows it,
 * and Home's chord's file (tools/zyhome.c), which has no database */
static void menu_button_apply(void)
{
	plat_menu_as(mb_stand_in(g_mb));
	menu_button_show();
	if (!ctl_menu_write(ctl_dir(), mb_word(g_mb)))
		fprintf(stderr, "menubutton: cannot leave %s/%s for Home's chord\n", ctl_dir(), CTL_MENU_NAME);
	fprintf(stderr, "menubutton: %s\n", mb_word(g_mb));
}

void mk_wear_menu_button(mb_choice c)
{
	if (!mb_offered(plat_profile(), c)) return;
	g_mb = c;
	menu_button_apply();
}

/* g_mb kept as the database has it (mb_store) */
static void menu_button_keep(void)
{
	char s[16];

	mb_store(plat_profile(), g_mb, s, sizeof s);
	if (s[0]) db_set_str(db_dev(), MB_DB_KEY, s);
	else db_del(db_dev(), MB_DB_KEY);
}

void mk_set_menu_button(mb_choice c)
{
	if (!mb_offered(plat_profile(), c)) return;
	g_mb = c;
	menu_button_keep();
	menu_button_apply();
}

/* Whether this unit has no MENU key, kept */
static void no_key_put(bool none)
{
	g_no_key = none;
	mb_no_key(none);
	if (none) db_set_int(db_dev(), MB_NO_KEY_DB, 1);
	else if (g_tree_no_key) db_set_int(db_dev(), MB_NO_KEY_DB, 0);   /* the tree's word no more */
	else db_del(db_dev(), MB_NO_KEY_DB);
}

void mk_no_menu_key(mb_choice c)
{
	if (c == MB_OWN || !mb_offered(plat_profile(), c)) return;
	no_key_put(true);
	fprintf(stderr, "menubutton: this unit has no MENU key\n");
	mk_set_menu_button(c);
}

bool mk_no_key(void) { return g_no_key; }

unsigned mk_own_menus(void) { return g_own_menus; }

/* The handheld's own MENU key went down: a unit said to have none has one.
 * The button chosen without it stays the MENU Button, as one picked in
 * Hotkeys beside the key. A selected stick stays visible. Inside
 * the poll that read it, so the buttons are left as they are (the stand-in
 * is the same one). */
static void own_menu(void)
{
	g_own_menus++;
	if (!g_no_key) return;
	no_key_put(false);
	menu_button_keep();
	menu_button_show();
	fprintf(stderr, "menubutton: its MENU key was pressed, so it has one\n");
}

void mk_capture(bool on)
{
	g_cap = on;
	g_caught = -1;
}

int mk_caught(void) { return g_caught; }

unsigned mk_unlocks(void) { return g_unlocks; }

bool mk_locked(void) { return g_locked; }

void mk_tour(bool on)
{
	g_tour = on;
	g_tour_record = false;
}

void mk_tour_record(bool on) { g_tour_record = on; }

unsigned mk_tour_locks(void) { return g_tour_locks; }

unsigned mk_tour_shots(void) { return g_tour_shots; }

/* ---- the screenshot -------------------------------------------------------- */

/* What the writer thread says: 0 nothing, 1 written, 2 failed */
static SDL_atomic_t g_saved;
static char g_saved_path[600];
static bool g_writing;
/* The last one said (note), for a paused game to say it once more over itself
 * (mk_note_follows) */
static struct { bool follows; toast_tone tone; char head[96], words[160], picture[600]; } g_note;
/* The chord held: a recording of the whole system (src/sysrec_screen.h). The
 * press's frame waits for what the press was */
static struct {
	bool         waits;
	in_button    b;
	Uint32       from;
	SDL_Surface *frame;       /* read back, and neither written nor dropped */
	bool         drop;        /* it was a hold before the frame was there */
} g_hold;

typedef struct {
	SDL_Surface *s;
	char path[600];
} shot_job;

static int mkdirs(const char *dir)
{
	char p[600], *s;

	snprintf(p, sizeof p, "%s", dir);
	for (s = p + 1; *s; s++) {
		if (*s != '/') continue;
		*s = 0;
		if (mkdir(p, 0755) && errno != EEXIST) return -1;
		*s = '/';
	}
	return mkdir(p, 0755) && errno != EEXIST ? -1 : 0;
}

bool mk_dirs(const char *dir) { return !mkdirs(dir); }

bool mk_shot_dir(char *to, size_t n)
{
	return (size_t)snprintf(to, n, "%s/%s/%s", P_CARD, SHOT_DIR, MK_SHOT_FOLDER) < n && !mkdirs(to);
}

/* Off the frame's thread: a PNG of 1024 x 768 takes a few hundred ms on the
 * Pixel 2. Written beside its name and renamed into place, so the
 * Album never reads half of one. */
static int shot_write(void *arg)
{
	shot_job *j = arg;
	char tmp[620];
	bool ok;

	snprintf(tmp, sizeof tmp, "%s.part", j->path);
	ok = IMG_SavePNG(j->s, tmp) == 0 && safe_rename(tmp, j->path) == 0;
	if (!ok) {
		fprintf(stderr, "screenshot: %s not written: %s\n", j->path, SDL_GetError());
		unlink(tmp);
	} else {
		fprintf(stderr, "screenshot: %s\n", j->path);
	}
	SDL_FreeSurface(j->s);
	SDL_free(j);
	SDL_AtomicSet(&g_saved, ok ? 1 : 2);
	return 0;
}

/* The frame, read back as it was presented (plat_grab_next): its file named
 * as the hotkey names a game's, "ZyperOS 2026-11-22 10.04.31.png", in
 * Screenshots/ZyperOS, and the shutter heard at once */
static void shot_give(SDL_Surface *frame)
{
	char dir[512], name[128];
	time_t now = time(NULL);
	struct tm tm;
	shot_job *j;
	SDL_Thread *th;
	long when;

	if (!frame) {
		uisound_play(DS_SOUND_DENY);
		g_writing = false;
		return;
	}
	localtime_r(&now, &tm);
	when = shot_secs(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
	if (when < 0 || !shot_file_name(MK_SHOT_FOLDER, when, name, sizeof name) || !mk_shot_dir(dir, sizeof dir) ||
	    !(j = SDL_malloc(sizeof *j))) {
		fprintf(stderr, "screenshot: no file for it in %s\n", dir);
		SDL_FreeSurface(frame);
		uisound_play(DS_SOUND_DENY);
		g_writing = false;
		return;
	}
	j->s = frame;
	snprintf(j->path, sizeof j->path, "%s/%s", dir, name);
	snprintf(g_saved_path, sizeof g_saved_path, "%s", j->path);
	{
		const uis_cue c = uisound_shot(uisound_setting());

		if (c.level > 0.0f) uisound_cue(c);
	}
	SDL_AtomicSet(&g_saved, 0);
	if (!(th = SDL_CreateThread(shot_write, "screenshot", j))) shot_write(j);
	else SDL_DetachThread(th);
	/* A screen that draws only when something changes draws to say it */
	redraw_at(plat_now_ms() + 100);
}

static void shot_grabbed(SDL_Surface *frame)
{
	if (g_hold.drop) {
		g_hold.drop = g_writing = false;
		SDL_FreeSurface(frame);
	} else if (g_hold.waits && frame) {
		g_hold.frame = frame;
	} else {
		g_hold.waits = false;
		shot_give(frame);
	}
}

/* The next frame presented, read back (plat_grab_next, one at a time):
 * the screenshot's, Quick Settings' (mk_frame_ask), or
 * more of them when their presses come in the same frame, each with a copy
 * of its own */
static bool g_grab_shot, g_grab_sheet;
/* The screenshot's frame had a secret in it, so its notice does, which has
 * the picture small (src/private.h) */
static bool g_shot_secret;

/* Quick Settings', until it takes it: kept as a texture (plat_keep_next), or
 * read back where it could not be */
static SDL_Texture *g_sheet_frame;
static SDL_Surface *g_sheet_read;
static bool g_sheet_framed, g_sheet_secret;

static void sheet_framed(void)
{
	g_sheet_framed = true;
	g_sheet_secret = private_marked();
	/* The page that asked looks for it at its next pass, which a still page
	 * would wait with */
	redraw_now();
}

static void grabbed(SDL_Surface *frame)
{
	const bool shot = g_grab_shot, sheet = g_grab_sheet;
	const frame_grab g = frame_grab_share(frame, shot, false, sheet);

	g_grab_shot = g_grab_sheet = false;
	if (sheet) {
		g_sheet_read = g.sheet;
		sheet_framed();
	}
	if (shot) {
		g_shot_secret = private_marked();
		shot_grabbed(g.shot);
	}
}

static void grab(bool *who)
{
	*who = true;
	plat_grab_next(grabbed);
	/* The frame it reads is the next one presented */
	redraw_now();
}

static void kept(SDL_Texture *frame)
{
	if (!frame) {
		grab(&g_grab_sheet);     /* read back, this same frame */
		return;
	}
	g_sheet_frame = frame;
	sheet_framed();
}

void mk_frame_ask(void)
{
	mk_frame_drop();
	plat_keep_next(kept);
	/* The frame it keeps is the next one presented */
	redraw_now();
}

bool mk_frame_there(void) { return g_sheet_framed; }

SDL_Texture *mk_frame_take(SDL_Renderer *r, bool *secret)
{
	SDL_Texture *f = g_sheet_frame;

	if (!f && g_sheet_read) f = SDL_CreateTextureFromSurface(r, g_sheet_read);
	*secret = g_sheet_secret;
	g_sheet_frame = NULL;
	mk_frame_drop();
	return f;
}

void mk_frame_drop(void)
{
	plat_keep_next(NULL);
	g_grab_sheet = g_sheet_framed = false;
	if (g_sheet_frame) SDL_DestroyTexture(g_sheet_frame);
	if (g_sheet_read) SDL_FreeSurface(g_sheet_read);
	g_sheet_frame = NULL;
	g_sheet_read = NULL;
}

static void shoot(in_button b)
{
	/* While a recording runs the button is its end, and never a screenshot */
	if (record_pressed()) return;
	if (g_writing) return;           /* one at a time */
	g_writing = true;
	/* The last one's word is not this one's */
	SDL_AtomicSet(&g_saved, 0);
	/* Not in the tutorial, whose lesson is the press */
	if ((sysrec_can() || record_games()) && !g_tour) {
		g_hold.waits = true;
		g_hold.b = b;
		g_hold.from = plat_now_ms();
		plat_menu_again();
		redraw_at(g_hold.from + DS_MS_HOLD_RECORD);
	}
	grab(&g_grab_shot);
}

/* Each poll while the chord may still be a hold: let go is a screenshot, of
 * the frame it was pressed on; held on is a recording's start */
static void hold_look(void)
{
	SDL_Surface *s = g_hold.frame;

	if (!plat_menu_holds(g_hold.b) || g_locked) {
		g_hold.waits = false;
		g_hold.frame = NULL;
		if (s) shot_give(s);
	} else if (plat_now_ms() - g_hold.from >= DS_MS_HOLD_RECORD) {
		g_hold.waits = false;
		g_hold.frame = NULL;
		if (s) {
			SDL_FreeSurface(s);
			g_writing = false;
		} else {
			g_hold.drop = true;
		}
		sysrec_held();
	} else {
		plat_menu_again();
	}
}

/* `quiet` for one that answers a press; what a recording's end says comes as
 * the hold that ended it does */
static void note(toast_tone tone, const char *head, const char *body, const char *picture, unsigned ms, bool quiet, bool secret)
{
	char where[160] = "";

	if (!body && (!picture || !shot_where(picture, where, sizeof where)))
		snprintf(where, sizeof where, "%s/%s", SHOT_DIR, MK_SHOT_FOLDER);
	g_note.follows = false;
	g_note.tone = tone;
	snprintf(g_note.head, sizeof g_note.head, "%s", head);
	snprintf(g_note.words, sizeof g_note.words, "%s", body ? body : where);
	snprintf(g_note.picture, sizeof g_note.picture, "%s", picture ? picture : "");
	/* A name in it stays out of the log, which players send with a report */
	if (secret) fprintf(stderr, "notice: %s\n", head);
	else        fprintf(stderr, "notice: %s / %s\n", head, g_note.words);
	hometoast_show(&(notice){ .head = g_note.head, .body = g_note.words, .art = TOASTART_CAMERA, .tone = tone,
	                          .picture = picture, .quiet = quiet, .secret = secret }, NULL, NULL, ms);
}

void mk_note(toast_tone tone, const char *head, const char *body, const char *picture)
{
	note(tone, head, body, picture, MK_NOTICE_MS, true, false);
}

void mk_note_follows(void) { g_note.follows = g_ctl_game.paused; }

void mk_note_resume(void)
{
	/* Said over the game, and not on this side's next screen as well */
	if (g_note.follows && hometoast_drop(g_note.head, g_note.words))
		popup_picture(g_note.tone, g_note.head, g_note.words, g_note.picture[0] ? g_note.picture : NULL);
	g_note.follows = false;
}

void mk_note_long(toast_tone tone, const char *head, const char *body, const char *picture)
{
	note(tone, head, body, picture, MK_NOTICE_LONG_MS, false, false);
}

/* "Screenshot saved" over Screenshots/ZyperOS, the picture small beside them,
 * as a game's (DESIGN.md 11.7) */
static void note_saved(void)
{
	note(TOAST_PLAIN, T(S_HOTKEYS_SHOT_SAVED), NULL, g_saved_path, MK_NOTICE_MS, true, g_shot_secret);
}

void mk_rescue(bool game)
{
	/* As its row in Hotkeys says them: MENU Button, Hold SELECT */
	const char *said = T(S_HOTKEYS_MENU_BUTTON_HOLD);

	if (!mb_offered(plat_profile(), MB_SELECT)) return;
	unlink(plat_flag(CTL_MENU_FLAG));   /* heard late: not again at the next start */
	fprintf(stderr, "menubutton: START+SELECT held\n");
	/* Already so (the tutorial's answer, or Hotkeys'): only said, and a unit
	 * with a MENU key is not marked as one with none */
	if (g_mb != MB_SELECT) {
		mk_no_menu_key(MB_SELECT);
		/* The game's MENU too, with no wait for its next start: paused under
		 * the launcher's menu or not, and nothing to a Diatom with no game */
		plat_resident_line("SETMENU\tmenu=%s", mb_word(MB_SELECT));
	}
	uisound_play(DS_SOUND_REWARD);
	if (game) {
		popup_say(TOASTART_PAD, T(S_HOTKEYS_MENU_BUTTON), said);
		uisound_release();
		return;
	}
	if (!g_app) return;
	hometoast_show(&(notice){ .head = T(S_HOTKEYS_MENU_BUTTON), .body = said, .art = TOASTART_PAD,
	                          .quiet = true },
	               NULL, NULL, DS_MS_HOLD_LONG);
}

bool mk_say(toastart_id art, toast_tone tone, const char *head, const char *body)
{
	if (!plat_renderer()) return false;
	hometoast_show(&(notice){ .head = head, .body = body, .art = art, .tone = tone }, NULL, NULL, DS_MS_HOLD_LONG);
	return true;
}

bool mk_say_into(SDL_Renderer *r)
{
	return hometoast_into(r);
}

void mk_card_full(void)
{
	hometoast_sentences(TOASTART_SD, TOAST_WARNING, T(S_MESH_CARD_FULL), false);
}

void mk_overlay(SDL_Renderer *r)
{
	Uint32 now = plat_now_ms();
	int said = g_writing ? SDL_AtomicGet(&g_saved) : 0;

	if (g_writing) {
		if (said == 1) {
			/* ...and in Album's group, read again on the shelf's next
			 * pass (main.c) */
			shots_taken();
			note_saved();
			g_writing = false;
		} else if (said == 2) {
			uisound_play(DS_SOUND_DENY);
			g_writing = false;
		} else {
			redraw_at(now + 100);    /* looked at again until it is written */
		}
	}
	/* A setting the player changed is not kept: the page it was changed on
	 * shows the old one again, with no word of why */
	if (db_full_said(plat_presses() > 0)) mk_card_full();
	hometoast_draw(r);
}

/* ---- the lock -------------------------------------------------------------- */

/* One lock all across the system (src/menukeys_screen.h). Who locked it and
 * over what, which the log says and which decides Auto Off: MENU+L2 on a
 * screen of the launcher's (the handheld off), over a game Diatom paused or
 * a program of its own portkeys stopped (the caller's, which stops it
 * first), or MP4's own keys; over a live picture, its own rule (mk_live) */
typedef enum { LOCK_SCREEN, LOCK_GAME, LOCK_PORT, LOCK_MP4 } lock_over;

static const char *const LOCK_BY[] = {
	[LOCK_SCREEN] = "MENU's chord",
	[LOCK_GAME]   = "MENU's chord, over a game",
	[LOCK_PORT]   = "MENU's chord, over a port",
	[LOCK_MP4]    = "MP4's keys",
};
/* ...or POWER clicked with music playing (src/powerhold.h): the next lock is
 * its, for the log */
static const char *const LOCK_BY_POWER[] = {
	[LOCK_SCREEN] = "POWER with music playing",
	[LOCK_GAME]   = "POWER with music playing, over a game",
	[LOCK_PORT]   = "POWER with music playing, over a port",
	[LOCK_MP4]    = "POWER with music playing",
};
/* ...or a tile of Quick Settings' (mk_lock_now) */
static const char *const LOCK_BY_TILE[] = {
	[LOCK_SCREEN] = "Quick Settings",
	[LOCK_GAME]   = "Quick Settings, over a game",
	[LOCK_PORT]   = "Quick Settings, over a port",
	[LOCK_MP4]    = "Quick Settings",
};
static const char *const *g_lock_by = LOCK_BY;

void mk_lock_by_power(void) { g_lock_by = LOCK_BY_POWER; }
void mk_lock_by_tile(void) { g_lock_by = LOCK_BY_TILE; }

/* ...or the lid shut with music playing (src/lid.h): the lock opens as the
 * lid does */
static bool g_by_lid;

/* Music playing, as POWER's rule has it (src/powerhold.h): MP4 playing a song,
 * a book or a video, not paused. A video is no exception: the lock keeps its
 * picture in sight and its sound going */
static bool music_plays(void)
{
	return mp4c_playing();
}

/* The hold has one timer and one completion tap. The clock draws its own
 * ring. Video shows the standard pill, which also opens over the returning
 * screen. Keep the 20 steps available to the platform in either case. */
static int unlock_pill(const mp4lock *l, bool *shown)
{
	const int held = mp4lock_held_ms(l);
	int lit, kind;

	if (held < 0) {
		/* Not a volume bar that came over it meanwhile */
		plat_osd_now(&kind, &lit);
		if (*shown && kind == OSDBAR_UNLOCK) plat_osd_fade();
		*shown = false;
		return -1;
	}
	lit = osdbar_hold_lit((uint32_t)held, mp4lock_hold(l));
	plat_osd_show(OSDBAR_UNLOCK, lit, OSDBAR_HOLD_STEPS);
	*shown = true;
	return lit;
}

/* The launcher's screen is over a paused game, or over a program portkeys
 * stopped for it: what turning off means there is that screen's own rule */
static bool over_paused(void) { return g_ctl_game.paused || g_port_menu; }

/* The lock's rest: the downloads step in it, and files moving take the short
 * one a File Transfer's own page has */
static unsigned lock_rest(bool game, unsigned ms)
{
	if (game) return ms;
	return dlq_wait(xs_moving() && ms > 4 ? 4 : ms);
}

/* Locked until opened: false then, true when Auto Off came instead, or
 * POWER held with music playing (src/powerhold.h), which on a screen of the
 * launcher's turns the handheld off here (over a paused game that screen's
 * own rule does, lock_left), over a live picture is its own rule (MP4's), and
 * over a game or a program of its own is the caller's, which stops it first.
 * The landscape replaces the previous screen. A live video alone stays
 * visible under a constant veil, with the reminder during every wake. */
static bool lock_run(app *a, lock_over over, const mk_live *live)
{
	mp4lock l = { 0 };
	bool idle = false, dark = false, first = true, pill = false;
	bool video_was = false, shown = false, power_was = false;
	const bool game = over == LOCK_GAME || over == LOCK_PORT;
	const bool by_lid = g_by_lid;
	int drawn_k = -1, seg = -1;
	Uint32 osd_due = UINT32_MAX;

	g_locked = true;
	fprintf(stderr, "lock: locked (%s)\n", by_lid ? "the lid shut with music playing" : g_lock_by[over]);
	g_lock_by = LOCK_BY;
	g_by_lid = false;
	if (live) live->hold(true);
	else mp4c_video_show(false);
	l.hold_ms = g_mk.hold_ms;
	mp4lock_engage(&l, plat_now_ms(), a->in.down[MP4_UNLOCK_A] && a->in.down[MP4_UNLOCK_B]);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	plat_menu_pill(false);
	while (!want_quit && a->running) {
		bool awake, video, moving = false, changed = false, vol = false;

		plat_input_poll(&a->in);
		if (plat_display_changed()) {
			/* A game underneath must save and end first (game_lock). */
			if (over != LOCK_GAME && over != LOCK_PORT) {
				if (mp4_up()) mp4_display_changed(a);
				else display_handoff(a);
			}
			break;
		}
		if (live) {
			moving = live->poll();
		} else {
			mp4_poll();
			aout_apply(false);
		}
		if (a->in.quit_requested) { a->running = false; break; }
		/* What goes on behind the screens goes on behind the lock, its
		 * light on or off: a dark pass draws nothing, so tick_theme, which
		 * steps it as a screen draws, never comes. The downloads' step is
		 * in the waits below (dlq_wait). A game has them wait. */
		if (!game) tick_behind(a);
		if (by_lid && !plat_lid_shut()) break;
		/* Auto Off as on MP4's lock: no button, so the lock is not in its
		 * way; and POWER held with music playing, the press music's as it
		 * went down (src/powerhold.h), which gets through it as Auto Off
		 * does. */
		if (a->in.pressed[IN_POWER] && plat_power_by_music())
			fprintf(stderr, "lock: POWER held with music playing: turning off\n");
		if (idle_due(a) || (a->in.pressed[IN_POWER] && plat_power_by_music())) {
			idle = true;
			break;
		}
		/* POWER with music lights it and says how to turn off (mp4lock.h):
		 * music as POWER's rule reads it in this process (MP4's state, or
		 * over your PICO-8 the shared file's cut) */
		l.music = plat_music_plays();
		if (a->in.power_tap) mp4lock_power(&l, plat_now_ms());
		if (plat_lid_opened()) mp4lock_wake(&l, plat_now_ms());
		if (mp4lock_step(&l, plat_now_ms(), a->in.down, a->in.pressed)) {
			/* Opened: the pill full, the padlock opening and the motor's
			 * tap, held and faded over what comes back */
			plat_osd_show(OSDBAR_UNLOCK, OSDBAR_HOLD_STEPS, OSDBAR_HOLD_STEPS);
			break;
		}
		seg = unlock_pill(&l, &pill);
		/* The volume keys get through, with their bar (mp4lock_passes) */
		if (levels_keys(&a->in, BOOST_FILL)) vol = true;
		video = live && mp4c_video_page();
		awake = mp4lock_awake(&l);
		/* Inside a shut lid all of it is dark, a video too, until POWER
		 * lights the panel (src/lid.h) */
		if (plat_lid_shut()) {
			awake = !plat_lid_dark();
			moving = false;
		}
		if (live) changed = live->changed(a, moving || awake);
		if (!moving && !awake) {
			/* Dark: nothing drawn, a present would be work for nobody */
			if (!dark) {
				plat_backlight(false, "lock dark");
				dark = true;
				screenshare_leave(SCREENSHARE_WAY_DARK);    /* no sign of it in the dark: no share */
			}
			shown = false;
			osd_due = UINT32_MAX;
			SDL_Delay(lock_rest(game, 30));
			continue;
		}
		/* The clock has its own cadence. A video only needs a frame for a
		 * new picture, a change in visibility, or a settings bar step. */
		if (first || changed || vol || video != video_was || awake != shown || power_was != mp4lock_power_hint(&l) ||
		    mp4lock_moving(&l) || lock_panel_moving() || (!video && clock_saver_step(l.now)) ||
		    (osd_due != UINT32_MAX && (int)(plat_now_ms() - osd_due) >= 0) || seg != drawn_k) {
			tick_theme(a);
			if (video) live->draw(a);
			lock_panel(a, &l, mp4c_now(), video, awake);
			/* Only the clock owns its progress ring. The shared hold state
			 * still supplies the completion tap and the open mark on return. */
			int kind, level;
			plat_osd_now(&kind, &level);
			if (video || kind != OSDBAR_UNLOCK) plat_draw_osd(a->r);
			osd_due = plat_osd_until();
			plat_present();
			first = false;
			drawn_k = seg;
			/* The light after the frame, so it comes on to the lock
			 * screen rather than to whatever the panel held last; and at
			 * the lowest rung, since a press in a pocket or in the dark is
			 * what wakes it (2026-11-09). Unlocking puts the level back. */
			if (dark) { plat_backlight_dim(true); plat_backlight(true, "lock wake"); dark = false; }
		}
		shown = awake;
		video_was = video;
		power_was = mp4lock_power_hint(&l);
		SDL_Delay(lock_rest(game, 8));
	}
	if (live) live->hold(false);
	lock_panel_end();
	plat_menu_pill(true);
	plat_backlight_dim(false);
	plat_backlight(true, idle ? "lock auto off" : "unlock");
	/* with the hold it took, which check-menukeys reads */
	if (idle) fprintf(stderr, "lock: gone for Auto Off or POWER\n");
	else      fprintf(stderr, "lock: unlocked (Hold to Unlock %u ms)\n", l.hold_ms);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	g_locked = false;
	if (!idle) g_unlocks++;
	redraw_now();
	/* Off last, the light on for its animation: it ends dark, and nothing
	 * after it lights the panel again. Over a paused game or program the
	 * press goes on to the screen the lock was over (lock_left), whose rule
	 * stops what is under it first. */
	if (idle && !(over == LOCK_SCREEN && over_paused())) {
		if (live) live->power(a);
		else if (over == LOCK_SCREEN) power_off(a);
	}
	return idle;
}

/* Quick Settings queues the lock for the next input poll, or before
 * a paused program resumes if its menu leaves first. */
static bool g_lock_waits;

/* The lock on a screen of the launcher's is gone. `off`: over a paused game
 * the screen under it reads POWER in this same poll, as if pressed there, so
 * its own rule stops the game and closes it, whichever screen it is. */
static void lock_left(in_state *st, bool off)
{
	if (st != &g_app->in) memset(st, 0, sizeof *st);
	if (off && over_paused()) st->pressed[IN_POWER] = true;
}

static void lock_ask(in_state *st)
{
	g_lock_waits = false;
	lock_left(st, lock_run(g_app, LOCK_SCREEN, mp4_live()));
}

bool mk_lock_take(void)
{
	bool waiting = g_lock_waits;

	g_lock_waits = false;
	return waiting;
}

bool mk_lock_now(void)
{
	if (g_locked || g_lock_waits || g_tour || !g_app) return false;
	g_lock_by = LOCK_BY_TILE;
	g_lock_waits = true;
	plat_menu_again();
	return true;
}

void mk_lock_live(app *a, const mk_live *live)
{
	(void)lock_run(a, LOCK_MP4, live);
}

bool mk_lock_game(app *a)
{
	return lock_run(a, LOCK_GAME, NULL);
}

bool mk_lock_port(app *a)
{
	return lock_run(a, LOCK_PORT, NULL);
}

void mk_lock_shot(app *a, float k)
{
	mp4lock l = { 0 };

	mp4lock_engage(&l, 1000, false);
	if (k > 0) {
		l.holding = true;
		l.held_from = 1000;
		l.key[0].down = l.key[1].down = true;
		l.now = 1000 + (unsigned)(k * mp4lock_hold(&l));
	}
	lock_panel(a, &l, NULL, false, true);
	lock_panel_end();
}

void mk_notice_shot(app *a)
{
	snprintf(g_saved_path, sizeof g_saved_path, "%s", "tools/fixtures/screenshot.png");
	note_saved();
	hometoast_shot(a->r);
}

/* ---- the hooks ------------------------------------------------------------- */

static bool take(in_button b)
{
	int k = mk_key_of(b);

	if (g_cap) {
		if (!mk_key_ok(k)) return false;
		g_caught = k;
		return true;
	}
	return mk_act_on(&g_mk, k) >= 0;
}

static void run(in_state *st, in_button b)
{
	int act;

	if (g_hold.waits) hold_look();
	if (g_locked || !g_app) return;
	if (g_lock_waits) { lock_ask(st); return; }
	if (b == IN_NONE || g_cap) return;
	act = mk_act_on(&g_mk, mk_key_of(b));
	if (act == MK_SHOT) {
		if (!g_tour_record || record_runs()) shoot(b);
		/* and for the tutorial, MENU pressed with it (mk_tour_shots) */
		if (g_tour) g_tour_shots++;
	} else if (act == MK_LOCK && g_tour) {
		/* the tutorial's: its lesson locks a stand-in, never the handheld */
		g_tour_locks++;
	} else if (act == MK_LOCK) {
		lock_ask(st);
	}
}

/* POWER clicked with music playing, on a screen of the launcher's
 * (src/powerhold.h): MENU+L2's lock, over whatever MENU+L2 locks over there;
 * under the lock already, nothing (the lock reads it itself) */
static void power_click(in_state *st)
{
	if (g_locked || !g_app) return;
	mk_lock_by_power();
	lock_ask(st);
}

void mk_lock_by_lid(in_state *st)
{
	if (g_locked || !g_app) return;
	g_by_lid = true;
	lock_ask(st);
}

/* The one Screenshot, once (mk_merge_shot): Every Game's Screenshot of
 * before, SELECT and a key, made MENU's where it can be. A system's or a
 * game's own were the same action, which hk_load now passes over. */
#define MK_MERGED_KEY "menukeys.shot_merged"

static void merge_shot(void)
{
	char hk[256] = "", why[200];
	mk_table t = g_mk;

	if (db_get_int(db_dev(), MK_MERGED_KEY, 0)) return;
	db_get_str(db_lib(), "hotkeys", hk, sizeof hk, "");
	if (mk_merge_shot(&t, hk_stored_shot(hk), why, sizeof why)) mk_put(&t);
	if (why[0]) fprintf(stderr, "menukeys: %s\n", why);
	db_set_int(db_dev(), MK_MERGED_KEY, 1);
}

/* The chords' keys and Hold to Unlock, as kept */
static void table_read(void)
{
	char s[96] = "";

	db_get_str(db_dev(), MK_DB_KEY, s, sizeof s, "");
	if (!mk_load(s, &g_mk)) fprintf(stderr, "menukeys: '%s' not read, ZyperOS's own\n", s);
}

/* The MENU Button, as kept: a word this handheld does not offer (a card moved
 * from one with sticks) is its first choice */
static void menu_button_read(void)
{
	char s[96] = "";

	db_get_str(db_dev(), MB_DB_KEY, s, sizeof s, "");
	g_tree_no_key = !access(plat_flag(MB_NO_KEY_TREE), F_OK);
	g_no_key = db_get_int(db_dev(), MB_NO_KEY_DB, g_tree_no_key) != 0;
	mb_no_key(g_no_key);
	g_mb = mb_parse(plat_profile(), s);
}

void mk_init_port(void)
{
	table_read();
	menu_button_read();
	plat_menu_as(mb_stand_in(g_mb));
	menu_button_show();
}

void mk_init(app *a)
{
	g_app = a;
	table_read();
	merge_shot();
	plat_set_menu_keys(take, run);
	menu_button_read();
	plat_in_own_menu(own_menu);
	/* Known by the tree alone: kept, its button too, as when the player
	 * says it, for a port and a game, which read the database's word */
	if (g_no_key && db_get_int(db_dev(), MB_NO_KEY_DB, 0) == 0) mk_no_menu_key(g_mb);
	else menu_button_apply();
	/* START+SELECT held while no launcher ran (CTL_MENU_FLAG) */
	if (!unlink(plat_flag(CTL_MENU_FLAG)) && mb_offered(plat_profile(), MB_SELECT)) mk_no_menu_key(MB_SELECT);
	/* POWER while music plays: a click locks, a hold turns off */
	plat_power_on_music(music_plays, power_click);
}
