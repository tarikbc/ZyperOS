/* SPDX-License-Identifier: GPL-3.0-only */
/* See sysrec_screen.h. */
#include "sysrec_screen.h"

#include "albummend.h"
#include "app.h"
#include "capshare.h"
#include "i18n.h"
#include "menukeys_screen.h"
#include "panel.h"
#include "platform.h"
#include "reccard.h"
#include "record.h"
#include "recproto.h"
#include "recsign.h"
#include "recsys.h"
#include "shotname.h"
#include "shots_screen.h"
#include "shareview_screen.h"
#define SHARESIGN_TV_HERE screenshare_tv_here()
#include "sharesign.h"
#include "sysrec.h"
#include "uisound.h"
#include "wdog.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define LOOK_MS 250
/* The longest an end is waited for before the card goes to a computer */
#define GONE_MS 10000
/* What is asked for; zycap takes fewer where the GPU is full (src/zycap/pace.h) */
#define FPS     30

static sysrec g_now;
static Uint32 g_due;
static int64_t g_said;                /* that the screen is shared, sharesign_first's */

bool sysrec_can(void)
{
	static int can = -1;
	static char sock[108], door[108], card[128];
	char cap[512], rec[512];

	if (can < 0) {
		snprintf(cap, sizeof cap, "%s/zycap", P_ROOT);
		snprintf(rec, sizeof rec, "%s/zyrec", P_ROOT);
		can = recsys_screen() && access(cap, X_OK) == 0 && access(rec, X_OK) == 0;
		snprintf(sock, sizeof sock, "%s", plat_flag(CAP_SOCK));
		snprintf(door, sizeof door, "%s", plat_flag(SYSREC_DOOR));
		snprintf(card, sizeof card, "%s", plat_flag(CAP_CARD));
		sysrec_at(sock, door, card);
	}
	return can;
}

bool sysrec_runs(void) { return g_now.state == SYSREC_ON; }
long sysrec_ms(void) { return sysrec_runs() ? g_now.ms : 0; }

/* "Screenshots/ZyperOS/ZyperOS 2026-12-26 20.04.31.mp4", its folder made; a
 * game's, by its `base` */
static bool file_name(const char *base, char *to, size_t n)
{
	const char *slash = base ? strrchr(base, '/') : NULL;
	char dir[1024], name[400];
	time_t t = time(NULL);
	struct tm tm;
	size_t k;
	long when;
	bool fits;

	localtime_r(&t, &tm);
	when = shot_secs(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
	if (when < 0) return false;
	if (slash) {
		if ((size_t)snprintf(dir, sizeof dir, "%.*s", (int)(slash - base), base) >= sizeof dir || !mk_dirs(dir)) return false;
	} else if (!mk_shot_dir(dir, sizeof dir)) {
		return false;
	}
	/* A recording's is a shot's, but for its end (shot_parse); the first second
	 * from now that no other has */
	do {
		if (!shot_file_name(slash ? slash + 1 : SHOT_LAUNCHER_DIR, when++, name, sizeof name)) return false;
		k = strlen(name);
		memcpy(name + k - 3, "mp4", 3);
		fits = (size_t)snprintf(to, n, "%s/%s", dir, name) < n;
	} while (fits && recp_taken(to));
	return fits;
}

/* On the screen that is up, or over the game that has it */
static void say(bool over, toast_tone tone, const char *head, const char *body, const char *picture)
{
	if (!over) {
		if (!picture) uisound_play(DS_SOUND_DENY);      /* a video that did not come */
		mk_note(tone, head, body, picture);
		mk_note_follows();
	} else {
		popup_picture(tone, head, body, picture);
	}
}

static void failed(bool over, const char *path)
{
	const char *base = path ? strrchr(path, '/') : NULL;
	char name[256];
	size_t k;

	snprintf(name, sizeof name, "%s", base ? base + 1 : "");
	k = strlen(name);
	if (k > SHOT_TAIL_LEN) name[k - SHOT_TAIL_LEN] = '\0';
	say(over, TOAST_FAILED, T(S_HOTKEYS_REC_FAILED), name[0] ? name : T(S_ALBUM_CHECK_CARD), NULL);
}

static void held(bool over, const char *base)
{
	char path[1100];

	if (!sysrec_can()) return;
	if (sysrec_runs()) {
		fprintf(stderr, "sysrec: held while one runs: it ends\n");
		sysrec_stop();
		return;
	}
	if (sharesign_first(&g_said, plat_now_ms())) {
		record_shared(over);
		return;
	}
	reccard_ready(plat_renderer());
	if (!file_name(base, path, sizeof path) || !sysrec_start(P_ROOT, path, FPS)) {
		failed(over, NULL);
		return;
	}
	fprintf(stderr, "sysrec: %s\n", path);
	g_now.state = SYSREC_ON;
	g_due = 0;
	/* The card and the encoder are this one's: a cut one being made whole
	 * stops, and goes on some seconds after its end (src/latework.h) */
	late_work_recorded();
	albmend_stop();
}

void sysrec_held(void)
{
	/* The game's own, in its menu: that is the one that runs */
	if (record_games()) record_stop();
	else held(false, NULL);
}
void sysrec_held_over(const char *base) { held(true, base); }

void sysrec_off(void)
{
	if (sysrec_runs()) sysrec_stop();
}

void sysrec_gone(void)
{
	const Uint32 t0 = plat_now_ms();

	if (!sysrec_runs()) return;
	sysrec_stop();
	while (sysrec_runs() && plat_now_ms() - t0 < GONE_MS) {
		wdog_feed();
		SDL_Delay(50);
		sysrec_look(&g_now);
	}
	fprintf(stderr, "sysrec: %s: %s\n", g_now.path, sysrec_runs() ? "still not on the card" : "ended before the card goes");
}

static void poll(bool over)
{
	const Uint32 now = plat_now_ms();

	if (!sysrec_can() || (g_due && (Sint32)(now - g_due) < 0)) return;
	g_due = now + LOOK_MS ? now + LOOK_MS : 1;
	sysrec_look(&g_now);
	late_work_recorded();
	/* On the pill, which the video has not: Diatom has it here, recsign on a
	 * screen of the launcher's */
	if (over && sysrec_fewer(&g_now, g_now.ms)) record_half_over();
	if (g_now.state != SYSREC_ENDED) return;
	fprintf(stderr, "sysrec: %s: %s, %ld ms%s%s%s\n", g_now.path, g_now.saved ? "saved" : g_now.cut ? "cut short" : "not saved", g_now.ms,
	        g_now.big ? ", its file at 4 GB" : g_now.full ? ", the card is full" : "", g_now.why[0] ? ": " : "", g_now.why);
	if (g_now.saved) {
		say(over, g_now.big || g_now.full ? TOAST_WARNING : TOAST_PLAIN, T(S_HOTKEYS_REC_SAVED), g_now.big ? T(S_HOTKEYS_REC_BIG) : g_now.full ? T(S_HOTKEYS_REC_FULL) : NULL, g_now.path);
		shots_taken();
	} else if (g_now.cut) {
		/* The home's count finds what there is of it, has it made whole and
		 * says so (sysrec_kept) */
		shots_taken();
		say(over, TOAST_WARNING, T(S_HOTKEYS_REC_CUT), T(S_HOTKEYS_REC_CUT_LINE), NULL);
	} else if (g_now.full) {
		say(over, TOAST_FAILED, T(S_HOTKEYS_REC_FAILED), T(S_HOTKEYS_REC_FULL), NULL);
	} else {
		failed(over, g_now.path);
	}
	if (!over) redraw_now();
}

void sysrec_kept(void)
{
	static int seen;
	char rel[600], path[1100], game[256];
	const char *base;
	long when;

	/* After the home stood for a while, and never behind a game (src/latework.h) */
	if (late_work_may()) albmend_go(P_CARD);
	if (albmend_full(rel, sizeof rel)) mk_note_long(TOAST_WARNING, T(S_ALBUM_MEND_FULL), T(S_ALBUM_MEND_DO), NULL);
	if (!albmend_next(&seen, rel, sizeof rel)) return;
	/* Of more at once the first is said, and the home counts them all */
	seen = albmend_count();
	shots_changed();
	base = strrchr(rel, '/');
	base = base ? base + 1 : rel;
	if (*base == '.') {
		/* Given up (src/albummend.h): Album has it as what it is */
		snprintf(path, sizeof path, "%.*s", (int)(strlen(base) - sizeof RECP_PART), base + 1);
		if (shot_parse(path, game, sizeof game, &when)) mk_note_long(TOAST_FAILED, T(S_ALBUM_BROKEN), game, "");
		return;
	}
	if (!shot_parse(base, game, sizeof game, &when)) return;
	snprintf(path, sizeof path, "%s/%s", P_CARD, rel);
	fprintf(stderr, "sysrec: %s: cut short, and made whole\n", path);
	mk_note_long(TOAST_PLAIN, T(S_HOTKEYS_REC_KEPT), game, path);
}

void sysrec_poll(void)
{
	poll(false);
	/* The pill at every poll: its dot and its words move between two looks.
	 * With no recording offered here too: a share's is the same pill */
	recsign_tick(&g_now);
}

void sysrec_poll_port(void)
{
	const Uint32 now = plat_now_ms();

	if (sysrec_can() && (!g_due || (Sint32)(now - g_due) >= 0)) {
		g_due = now + LOOK_MS ? now + LOOK_MS : 1;
		sysrec_watch();
		sysrec_look(&g_now);
	}
	/* As in sysrec_poll: with no recording offered here too, a share's sign */
	recsign_tick(&g_now);
}

void sysrec_poll_over(void) { poll(true); }
