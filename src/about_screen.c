/* SPDX-License-Identifier: GPL-3.0-only */
#include "about_screen.h"
#include "hkstore.h"
#include "ds/mark.h"   /* ds_bar_in */

#include "about.h"
#include "albumkeys_screen.h"
#include "aout_route.h"
#include "codepage.h"
#include "app.h"
#include "device/desk.h"   /* desk_note_focus: tools/desk's `state` */
#include "devmode.h"
#include "devmode_screen.h"
#include "hotpanel.h"   /* hotpanel_code_side */
#include "private.h"
#include "lastboot.h"
#include "ingame_screen.h"
#include "levels.h"
#include "menu_panel.h"
#include "nowplaying_screen.h"
#include "panel.h"
#include "keyhints.h"
#include "report_screen.h"
#include "uisound.h"
#include "usblink.h"
#include "zyperdraw.h"

#include <SDL.h>
#include <SDL_image.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>
#include <unistd.h>

/* ---------- About --------------------------------------------------------- */

/* Zyper's photo on The name's page, at the body's right, the story wrapped
 * in the column left of it (2026-11-06: a photo of him in
 * that section). zyper.png, beside the launcher on the card (design/brand/zyper-photo.png): 300 x 400
 * with radius.card's corners already cut, and no camera data. */
#define ABOUT_PHOTO_W 300
#define ABOUT_PHOTO_H 400
#define ABOUT_PHOTO_GAP 40
/* ---- the last two pages: a thank-you and the Discord, and the tip ----
 *
 * 2026-11-28: a warm thank-you to everyone who supports ZyperOS, the
 * Discord, and a tip to help it keep going, honest that a tip is optional,
 * one time and unlocks nothing (as zyperos.com/tip says). A handheld cannot
 * open a link, so each has its QR code for a phone, one code a page, so a
 * phone's scanner never picks the wrong one: Thank You has the Discord's,
 * Support ZyperOS the tip's. The tile and the column beside it are every
 * page's with a code (src/codepage.h): the page's words, and at the tile's
 * foot the code's name over its address, to type. The tile is as large as the
 * panel leaves beside the longer address, whole units a module from the longer
 * address's code; both pages one tile, one place, and the panel is as tall on
 * both. */
#define SUPPORT_DISCORD_QR   "https://discord.gg/Ust8sE22Tm"
#define SUPPORT_DISCORD      "discord.gg/Ust8sE22Tm"
#define SUPPORT_TIP_QR       "https://zyperos.com/tip/"
#define SUPPORT_TIP          ABOUT_TIP_ADDRESS
#define SUPPORT_GAP          (4 * DS_GRID)   /* the tile to its column */
#define SUPPORT_LEAST        (40 * DS_GRID)  /* the tile, whatever the words are, and the column */
#define SUPPORT_COLUMN       (40 * DS_GRID)
#define SUPPORT_QUIET        3               /* modules of light round a code, on this low panel */
#define SUPPORT_OVER         DS_GRID         /* the tile into the panel's own air, at both ends together */

static struct {
	int w, side, tall;       /* the panel's width it is for; the tile; the panel under its heading */
	unsigned age;            /* the faces and the language it is for (ui_text_memo_age) */
} g_sup;
static int g_sup_page;     /* 0 the Discord's, 1 the tip's (support_header) */
static int g_sup_dx;       /* how far to the side it is as the tabs turn */

/* The page's code and what stands beside it */
static codepage support_page(int page)
{
	return (codepage){ .qr = page ? SUPPORT_TIP_QR : SUPPORT_DISCORD_QR, .open = true, .quiet = SUPPORT_QUIET, .n = 2, .part = {
		{ CODEPAGE_WORDS, NULL, T(page ? S_ABOUT_SUPPORT_TIP_NOTE : S_ABOUT_SUPPORT_THANKS), NULL },
		{ CODEPAGE_ADDRESS, T(page ? S_ABOUT_SUPPORT_TIP : S_ABOUT_SUPPORT_DISCORD), page ? SUPPORT_TIP : SUPPORT_DISCORD, NULL } } };
}

/* The tile, for a content width `w` and the `room` under the heading; once a
 * width, a room and a language. It is as large as the panel is tall and as leaves both pages' columns
 * whole in **meta**, no larger than its two codes need, each a whole number of
 * units a module. */
static void support_layout(int w, int room)
{
	const int need[2] = { hotpanel_code_modules(SUPPORT_DISCORD_QR) + 2 * SUPPORT_QUIET,
	                      hotpanel_code_modules(SUPPORT_TIP_QR) + 2 * SUPPORT_QUIET };
	int most = w - SUPPORT_GAP - SUPPORT_COLUMN, k;

	if (w == g_sup.w && room == g_sup.tall && ui_text_memo_age() == g_sup.age) return;
	g_sup.w = w;
	g_sup.tall = room;
	g_sup.age = ui_text_memo_age();
	if (most > room + SUPPORT_OVER) most = room + SUPPORT_OVER;
	for (;; most = g_sup.side - 1) {
		bool fits = true;

		for (k = 0, g_sup.side = 0; k < 2; k++)
			if (most / need[k] * need[k] > g_sup.side) g_sup.side = most / need[k] * need[k];
		for (k = 0; k < 2; k++) {
			static hotfit_column c;
			const codepage p = support_page(k);

			codepage_column_of(&p, w - g_sup.side - SUPPORT_GAP, room, &c);
			fits = fits && c.whole && c.size != HOT_SUPPORT;
		}
		if (fits || g_sup.side < SUPPORT_LEAST) break;
	}
}

static void support_header(app *a, const SDL_Rect *r)
{
	const codepage p = support_page(g_sup_page);
	/* in the middle of the panel, which is as tall as the other pages */
	const int x = r->x + g_sup_dx, y = r->y + (g_sup.tall - g_sup.side) / 2;

	codepage_tile(a->r, &p, x, y, g_sup.side);
	codepage_column(a->r, &p, x + g_sup.side + SUPPORT_GAP, r->y, g_sup.w - g_sup.side - SUPPORT_GAP, g_sup.tall, anim_now());
}

static int thanks_width(const char *text) { return ui_text_width(ui_font(UI_F_MENU), text); }

/* The story laid out for the panel, and the thanks (src/about_thanks.c);
 * once, when About opens: neither changes while it is open */
void about_pages(app *a, about_view *v)
{
	const device_profile *d = plat_profile();
	char path[CFG_STR * 2];
	int wrap = menu_std_width(a);

	/* No photo (a host shot's card, say) is the story at the full width */
	snprintf(path, sizeof path, "%s/zyper.png", P_ROOT);
	if (!v->photo && (v->photo = IMG_LoadTexture(a->r, path)))
		SDL_SetTextureBlendMode(v->photo, SDL_BLENDMODE_BLEND);
	if (v->photo) wrap -= ABOUT_PHOTO_W + ABOUT_PHOTO_GAP;
	/* Laid out once, not twice: it holds still and is walked by hand */
	v->nstory = syn_layout(T(S_ABOUT_STORY), wrap, v->story_lines, v->story, &v->story_loop);
	if (v->story_loop > 0) v->nstory = v->story_loop - SYN_LOOP_GAP;
	v->story_loop = 0;
	/* The Thanks page, whose kernel row is the handheld's (the profile's
	 * `kernel`, beside its short name) */
	snprintf(v->kernel, sizeof v->kernel, T(S_ABOUT_THANKS_KERNEL), d->short_name);
	about_thanks_build(&v->thanks, d->kernel, v->kernel, menu_std_width(a), menu_most_w(), menu_row_h(),
	                   thanks_width);
	/* Once: its rows do not change, and every text of them is more than the
	 * text memo holds (ui.c) */
	v->thanks_w = menu_measure(v->thanks.rows, v->thanks.n, T(S_ABOUT_THANKS));
}

/* One width for every page, grown only if a value needs it */
int about_width(app *a, const about_view *v)
{
	int w = menu_std_width(a), m;

	if ((m = menu_measure(v->details, v->ndetails, T(S_ABOUT_HEADING))) > w) w = m;
	if ((m = menu_measure(v->system, v->nsystem, T(S_ABOUT_HEADING))) > w) w = m;
	return v->thanks_w > w ? v->thanks_w : w;
}

/* The first page's fifth row, only when there is something to say: Developer
 * Mode is on, or its hold is under way (devmode.h) */
void about_refresh(about_view *v, unsigned now)
{
	int pct;
	bool charging;

	const wifi_held *w = wifi_look();

	/* The address as Wi-Fi's look has it, which asks every two seconds and
	 * is never waited for */
	snprintf(v->addr, sizeof v->addr, "%s", w->state == WIFI_CONNECTED
	         ? (w->ip[0] ? private_name(w->ip) : T(S_ABOUT_NO_ADDRESS_YET)) : T(S_ABOUT_NOT_CONNECTED));
	if (!v->primed || now - v->refreshed >= 2000) {
		/* The panel the kernel found, as the start marked it: once, as
		 * it is the same until the next start (src/about.h) */
		if (!v->primed)
			v->has_panel = about_panel_read(plat_flag(ABOUT_BOOT_MARKS), v->panel, sizeof v->panel);
		v->primed = true;
		v->refreshed = now;
		about_read(&v->info, P_CARD, plat_battery_info_path());
		/* The card and the settings asked here, not in every frame */
		v->report = lastboot_about(v->restart, sizeof v->restart);
		v->test = g_up_test && up_have();
		v->dev = devmode_unlocked(db_dev());
		v->ndetails = about_detail_rows(&v->info, v->details, &v->values);
		/* After the six, on a handheld built with more than one panel
		 * (2026-12-07, the line its start shows, in About too) */
		if (v->has_panel)
			v->details[v->ndetails++] = (menu_row){ T(S_ABOUT_PANEL),
			                                        v->panel[0] ? v->panel : T(S_ABOUT_UNKNOWN), false };
	}
	/* Use the shared cable cache, so About follows charger changes as the
	 * status corner does instead of waiting for the storage refresh. */
	if (!battery_now(&pct, &charging))
		snprintf(v->batt, sizeof v->batt, "%s", T(S_ABOUT_UNKNOWN));
	else if (charging)
		snprintf(v->batt, sizeof v->batt, T(S_ABOUT_BATTERY_CHARGING), pct);
	else
		snprintf(v->batt, sizeof v->batt, "%d%%", pct);
	snprintf(v->ver, sizeof v->ver, "%s", ZYPEROS_VERSION);
	snprintf(v->up, sizeof v->up, T(S_ABOUT_UPTIME), now / 3600000, (now / 60000) % 60);
	v->system[0] = (menu_row){ T(S_ABOUT_VERSION), v->ver, false };
	v->system[1] = (menu_row){ T(S_ABOUT_ADDRESS), v->addr, false };
	v->system[2] = (menu_row){ T(S_ABOUT_BATTERY), v->batt, false };
	v->system[3] = (menu_row){ T(S_ABOUT_AWAKE_FOR), v->up, false };
	v->nsystem = 4;
	/* The last restart ZyperOS made, for LASTBOOT_KEEP_DAYS after it was
	 * said, so its code is still here once Zyper's bubble has gone
	 * (src/lastboot.h, DESIGN.md 11.70) */
	v->hold_row = -1;
	if (v->report)
		v->system[v->nsystem++] = (menu_row){ T(S_LASTBOOT_ROW), v->restart, false };
	/* On the Test channel, said where the version is (docs/updates.md,
	 * "Channels"), as Developer Mode is below */
	if (v->test)
		v->system[v->nsystem++] = (menu_row){ T(S_UPDATE_CHANNEL), T(S_UPDATE_CHANNEL_TEST), false };
	if (devmode_hold_permille(&v->hold, now) > 0) {
		/* The row comes with the hold (or stays, to turn it off), its bar
		 * drawn over its value (about_draw) */
		v->hold_row = v->nsystem;
		v->system[v->nsystem++] = (menu_row){ T(S_SYSMENU_DEVELOPER), NULL, false };
	} else if (v->dev) {
		v->system[v->nsystem++] = (menu_row){ T(S_SYSMENU_DEVELOPER), T(S_MENU_ON_TITLE), false };
	}
	/* While Last Restart shows, the page's one hint, a note after its rows:
	 * A opens Report a Bug, whose link has the code (11.70). The page holds
	 * five rows and the hint. With more (the Test channel's, Developer
	 * Mode's) it walks, and the hint is then its foot, under a rule, so it
	 * stays on the screen while the rows go by. No rule over it on a page
	 * that fits: a foot takes the room of the fifth row. */
	if (v->report) {
		const key_hint hh[] = { { "A", T(S_REPORT_ROW) } };

		if (v->nsystem > ABOUT_SYSTEM_FIT) v->system[v->nsystem++] = MENU_RULE;
		v->system[v->nsystem++] = MENU_NOTE(keyhints_legend(hh, 1));
	}
}

/* The pages' names on the tab row (DESIGN.md 11.3) */
static const char *about_tab_name(int page)
{
	switch (page) {
	case 1:  return T(S_REPORT_HANDHELD);
	case 2:  return T(S_ABOUT_THE_NAME);
	case 3:  return T(S_ABOUT_THANKS);
	case 4:  return "Discord";
	case 5:  return T(S_ABOUT_SUPPORT_TIP);
	default: return "ZyperOS";
	}
}

ds_tabs about_tabs(int page)
{
	return (ds_tabs){ page, page, 0, 0, ABOUT_PAGES, about_tab_name, false };
}

void about_draw(app *a, const about_view *v)
{
	const int page = v->tabs.at;
	const menu_row *rows = v->system;
	int n = v->nsystem;

	int loop_at = 0;

	switch (page) {
	case 1: rows = v->details; n = v->ndetails; break;
	case 2:
		rows = v->story; n = v->nstory; loop_at = v->story_loop;
		break;
	case 3: rows = v->thanks.rows; n = v->thanks.n; break;
	case 4:
	case 5: rows = NULL; n = 0; break;
	}
	/* The panel draws posed into a pass of its own while it opens; the
	 * photo comes once it is at rest, rather than unscaled over it */
	bool rest = g_pframe.panel.scale == 1.0f && g_pframe.panel.alpha == 1.0f;

	/* A page's picture comes in with its rows as the tabs turn */
	float turn = ds_tabs_p(&v->tabs, anim_now());
	int turn_dx = (int)(v->tabs.dir * DS_TAB_MOVE_IN * (1.0f - turn));

	/* Every page with rows holds still where Up and Down have put it. The
	 * span is this page's: none unless it is taller than the panel, which
	 * is when the draw measures it. */
	g_menu_scroll_hold = page < ABOUT_WALKED ? v->scroll[page] : -1;
	g_menu_scroll_span = 0;
	if (page >= 4) {
		int w = v->width < menu_most_w() ? v->width : menu_most_w();
		int pad = menu_pad();
		/* all the panel has under its heading (menu_notes_fit's room) */
		int room = MENU_AVAIL_H - (ui_font_line(UI_F_LABEL) + pad + pad / 2) - pad;

		/* as tall as the pages with rows, which are whole rows, so the
		 * panel holds still as the tabs turn */
		room = room / menu_row_h() * menu_row_h();
		support_layout(w, room);
		g_menu_header_h = room;
		g_menu_header = support_header;
		g_sup_page = page - 4;
		g_sup_dx = turn_dx;
	}
	g_menu_tabs = &v->tabs;
	menu_draw_ex(a, about_tab_name(page), rows, n, -1, v->width, MENU_ZYPEROS, NULL, false, loop_at);
	g_menu_tabs = NULL;
	g_menu_header = NULL;
	g_menu_header_h = 0;
	g_menu_scroll_hold = -1;
	/* Developer Mode's hold, as the one bar every hold in the system is
	 * (UI_BAR_H), in the last row's value column once the panel is at rest:
	 * where that row is, the page walked as far as it is, and only while
	 * the row is in the panel */
	{
		int pm = page == 0 ? devmode_hold_permille(&v->hold, plat_now_ms()) : 0;

		if (pm > 0 && rest && g_menu_body.h > 0 && v->hold_row >= 0) {
			int pitch = menu_row_h();
			int sc = v->scroll[0] < g_menu_scroll_span ? v->scroll[0] : g_menu_scroll_span;
			int x0 = g_menu_body.x + g_menu_body.w * 62 / 100;   /* clear of the longest label */
			SDL_Rect bar = { x0, g_menu_body.y + v->hold_row * pitch + pitch / 2 - sc - UI_BAR_H / 2,
			                 g_menu_body.x + g_menu_body.w - x0, UI_BAR_H };

			/* in accent-ink, as every other hold fills (it filled in text
			 * until 1.0.6) */
			if (bar.y >= g_menu_body.y && bar.y + bar.h <= g_menu_body.y + g_menu_body.h)
				ds_bar_in(a->r, &bar, bar.w * pm / 1000, ui_col(theme()->track, 255),
				          ui_col(theme()->accent_ink, 255));
		}
	}
	if (page == 2 && v->photo && rest && g_menu_body.h > 0) {
		/* At the body's right, middle of its height, smaller only if the
		 * body is shorter than the photo */
		int h = g_menu_body.h < ABOUT_PHOTO_H ? g_menu_body.h : ABOUT_PHOTO_H;
		int w = h * ABOUT_PHOTO_W / ABOUT_PHOTO_H;
		SDL_Rect r = { g_menu_body.x + g_menu_body.w - w + turn_dx,
		               g_menu_body.y + (g_menu_body.h - h) / 2, w, h };

		SDL_SetTextureAlphaMod(v->photo, (Uint8)(255.0f * turn + 0.5f));
		SDL_RenderCopy(a->r, v->photo, NULL, &r);
	}
}

/* A panel whose pages are its tabs, About's and Controls': L1 and R1 go round
 * them as they do MENU's (DESIGN.md 11.3), and Left and Right too, as no row
 * there has a use for them */
static void pages_turn(app *a, ds_tabs *t)
{
	int key;

	if (a->in.pressed[IN_L1]) key = IN_L1;
	else if (a->in.pressed[IN_R1]) key = IN_R1;
	else if (in_repeat(&a->in, IN_LEFT)) key = IN_LEFT;
	else if (in_repeat(&a->in, IN_RIGHT)) key = IN_RIGHT;
	else return;
	tabs_turn(t, key == IN_R1 || key == IN_RIGHT ? +1 : -1);
	moved_sound(a, key);
}

void about_screen(app *a)
{
	about_view v = { 0 };
	int drawn = -1;             /* the page the scroll's span was last measured on */
	bool done = false;
	int lv = panel_open();
	float k;

	v.tabs = about_tabs(0);
	while (!done && !want_quit && a->running) {
		unsigned now = plat_now_ms();
		int page = v.tabs.at;
		bool refresh = !v.primed || now - v.refreshed >= 2000;
		int rows_was = v.nsystem;
		about_refresh(&v, now);
		if (!v.nstory) about_pages(a, &v);
		/* Every page keeps one width. Grow only if their values need it,
		 * as the shared menu renderer does, instead of clipping a value.
		 * A row that comes (Developer Mode) is measured too. */
		if (refresh || v.nsystem != rows_was) v.width = about_width(a, &v);
		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; return; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); return; }
		if (menu_leaving(a)) done = true;
		page_select(a, NULL);
		/* The first page's hint, while Last Restart shows: A opens Report a
		 * Bug, and B there comes back here */
		if (page == 0 && v.report && a->in.pressed[IN_ACCEPT]) {
			uisound_play(DS_SOUND_ACCEPT);
			fprintf(stderr, "about: A opened Report a Bug\n");
			report_screen(a);
			if (!a->running) return;
			fprintf(stderr, "about: back from Report a Bug\n");
			continue;
		}
		pages_turn(a, &v.tabs);
		page = v.tabs.at;
		/* Developer Mode's switch (devmode.h): L2 and R2 held together for
		 * five seconds, on the first page, turns it on, and the same hold
		 * turns it off again (Tarik, 2026-12-19: its page has no switch of
		 * its own). Another page, or letting go of either, starts again.
		 * What the hand holds (in_state's `held`), on every handheld alike:
		 * the Pixel 2's L2 and R2 are taps let go, and held all the same.
		 * A development image's Developer Mode is MENU's switch: no hold. */
		if (page != 0 || usblink_dev_image()) {
			devmode_hold_reset(&v.hold);
		} else if (devmode_hold_step(&v.hold,
		                             a->in.held[IN_L2] && a->in.held[IN_R2],
		                             plat_now_ms())) {
			bool on = !devmode_unlocked(db_dev());

			devmode_set(db_dev(), on);
			/* off: the port kept for SSH over USB let go, its SSH ends at
			 * the next look (dev_ssh_tick) */
			dev_usb_apply();
			fprintf(stderr, "devmode: %s\n", on ? "on" : "off");
			uisound_play(DS_SOUND_ACCEPT);
			dev_mode_say(on);
			v.refreshed = 0;                  /* the row, at once */
		}
		/* Every page with rows, taller than the panel: Up and Down walk
		 * it a line at a time, held they repeat, and it stops at the top
		 * and at the bottom. No page moves by itself. The span is the
		 * page's own, from its last draw, so a page just turned to is
		 * walked from its next; a page that fits has none, and Up and Down
		 * do nothing there. */
		if (page < ABOUT_WALKED && drawn == page && g_menu_scroll_line > 0) {
			int *sc = &v.scroll[page], lim = g_menu_scroll_span, was;

			/* a row gone (Developer Mode's hold let go) is a shorter page */
			if (*sc > lim) *sc = lim;
			/* the hold's row comes in at the foot of a full first page:
			 * the page goes to its foot while the hold is under way, so
			 * the bar is seen filling */
			if (page == 0 && devmode_hold_permille(&v.hold, now) > 0) *sc = lim;
			was = *sc;
			if (lim > 0 && in_repeat(&a->in, IN_UP)) {
				*sc = was > g_menu_scroll_line ? was - g_menu_scroll_line : 0;
				step_sound(a, IN_UP, was, *sc);
			}
			if (lim > 0 && in_repeat(&a->in, IN_DOWN)) {
				was = *sc;
				*sc = was + g_menu_scroll_line < lim ? was + g_menu_scroll_line : lim;
				step_sound(a, IN_DOWN, was, *sc);
			}
		}
		levels_keys(&a->in, BOOST_HIDE);

		if (!panel_frame(a, lv, &k)) continue;
		tick_tint(a);
		tick_theme(a);
		draw_shelf(a);
		ui_scrim_k(a->r, 0, k);
		about_draw(a, &v);
		drawn = page;
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	panel_close(a, lv, false);
	if (v.photo) SDL_DestroyTexture(v.photo);
	about_thanks_free(&v.thanks);
}

/* MENU > Controls: what every button does, a page per place. Read-only like
 * About, and paged with left and right the way Play Time changes its window -
 * the whole list at once is thirty rows nobody reads. */
static const char *controls_tab_name(int page) { return ctl_page_name((ctl_page)page); }

ds_tabs controls_tabs(int page)
{
	return (ds_tabs){ page, page, 0, 0, CTL_PAGES, controls_tab_name, false };
}

void controls_draw(app *a, const ds_tabs *tabs)
{
	menu_row rows[CTL_MAX_ROWS];
	char keys[CTL_MAX_ROWS][CTL_KEYS_MAX];
	int n = ctl_rows((ctl_page)tabs->at, rows);

	/* the button column in the handheld's own glyphs (DESIGN.md 11.9) */
	ctl_glyph_rows(rows, n, keys);
	g_menu_tabs = tabs;
	menu_draw_ex(a, tabs->name(tabs->at), rows, n, -1, menu_std_width(a), MENU_ZYPEROS, NULL, false, 0);
	g_menu_tabs = NULL;
}

void controls_screen(app *a) { controls_screen_at(a, CTL_SHELF); }

/* Album's page has the buttons its Shortcuts gave it */
static void controls_album_keys(void)
{
	abk_keys k;

	album_keys_load(&k);
	ctl_set_album((const char *const[]){ abk_name(k.key[ABK_OUT]), abk_name(k.key[ABK_IN]) },
	              (const char *const[]){ abk_name(k.key[ABK_PREV]), abk_name(k.key[ABK_NEXT]) },
	              abk_of(&k, IN_START) < 0);
}

void controls_screen_at(app *a, ctl_page page)
{
	ds_tabs tabs = controls_tabs(page);
	bool done = false;
	int lv = panel_open();
	float k;

	ctl_set_chords(&plat_profile()->chords);
	controls_album_keys();
	{
		/* Every Game's hotkeys, as MENU > System > Hotkeys sets them */
		hk_table hk;

		hks_get(HKS_EVERY, NULL, NULL, &hk);
		ctl_set_hotkeys(&hk);
	}

	while (!done && !want_quit && a->running) {
		plat_input_poll(&a->in);
		ui_sounds_follow();
		mp4_screen_poll();
		if (a->in.quit_requested) { a->running = false; return; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) {
			/* From MP4's MENU, over a paused game: as MP4 does it */
			if (mp4_up()) mp4_power(a);
			else power_off(a);
			return;
		}
		if (menu_leaving(a)) done = true;
		/* SELECT opens MP4 here as it does on every other menu screen -
		 * which is one of the things this page exists to tell you. */
		page_select(a, NULL);

		pages_turn(a, &tabs);
		levels_keys(&a->in, BOOST_HIDE);

		if (!panel_frame(a, lv, &k)) continue;
		tick_tint(a);
		tick_theme(a);
		draw_shelf(a);
		ui_scrim_k(a->r, 0, k);
		controls_draw(a, &tabs);
#ifdef ZYPEROS_DESK
		desk_note_focus(T(S_SYSMENU_CONTROLS), tabs.at, tabs.name(tabs.at));
#endif
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	panel_close(a, lv, false);
}
