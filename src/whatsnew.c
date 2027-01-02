/* SPDX-License-Identifier: GPL-3.0-only */
/* MENU > Help > What's New. See whatsnew.h. */
#include "whatsnew.h"

#include "album_screen.h"
#include "design.h"
#include "ds/layout.h"
#include "homesys_screen.h"
#include "hometoast.h"
#include "i18n.h"
#include "immich_screen.h"
#include "linebreak.h"
#include "menu.h"
#include "menukeys.h"
#include "menukeys_screen.h"
#include "mesh_screen.h"
#include "meshart.h"
#include "panel.h"
#include "pixelart.h"
#include "platform.h"
#include "quick.h"
#include "recpill.h"
#include "siteicons.h"
#include "spritetex.h"
#include "sys_menu.h"
#include "sysmenu_screen.h"
#include "sysrec_screen.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "usbport.h"
#include "zyperdraw.h"

#include <SDL_image.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the table: all a release changes -------------------------------------- */

#define NEWS_VERSION "1.1.3"
/* A row for each new thing a player can open, turn on or feel in a game.
 * Repairs, new handhelds and small settings are in the release's notes. */
#define NEWS_MAX 32

typedef struct {
	const char *key;                         /* its name for --whatsnew, and of its words' string */
	str_id name;                             /* the thing's own name, as its own screen writes it */
	const char *plain;                       /* ...or a name that no language changes; NULL: `name` */
	void (*say)(char *out, size_t n);        /* what it is and where, in NEWS_LINES lines */
	void (*art)(app *a, const SDL_Rect *r);  /* its picture, in the middle of `r` */
	bool (*has)(void);                       /* this handheld and this image have it; NULL: all do */
	void (*open)(app *a);                    /* A, which always shows something. NULL: it lives in a game or a list */
	unsigned char sound;                     /* MENU_SND_OWN: what A opens plays the sound */
} news;

/* MP4, for the things that are in it */
static void player_none(void)
{
	hometoast_sentences(TOASTART_CASSETTE, TOAST_WARNING, T(S_WHATSNEW_PLAYER_NONE), true);
}

static void player_go(app *a)
{
	/* A card with nothing to play has no page of MP4's: it says so */
	if (g_mp4.ntracks > 0) {
		mp4_open(a, NULL, NULL);
		return;
	}
	uisound_play(DS_SOUND_DENY);
	player_none();
}

/* The two pictures most things have: a shelf's own still, whole, and an icon
 * of zyperos.com's */
static void still_art(app *a, SDL_Texture **t, const char *key, const SDL_Rect *r)
{
	const int side = 128;    /* the stills' size (design/systems/system-icons) */
	const SDL_Rect at = { r->x + (r->w - side) / 2, r->y + (r->h - side) / 2, side, side };
	char path[1024];

	if (!*t) {
		snprintf(path, sizeof path, "%s/system-icons/%s-still.png", P_ROOT, key);
		*t = IMG_LoadTexture(a->r, path);
	}
	if (*t) SDL_RenderCopy(a->r, *t, NULL, &at);
}

static unsigned icon_rgb(const siteicon *s, char letter)
{
	int i = 0;

	while (s->color[i].letter && s->color[i].letter != letter) i++;
	return s->color[i].rgb;
}

static void icon_art(app *a, const siteicon *s, const SDL_Rect *r)
{
	float sx = 1.0f, sy = 1.0f, c, x0, y0;
	int x, y, to;

	/* Every cell the same whole number of the screen's pixels */
	SDL_RenderGetScale(a->r, &sx, &sy);
	if (sx <= 0.0f) sx = 1.0f;
	c = fmaxf(1.0f, roundf(DS_NEWS_CELL * sx)) / sx;
	x0 = roundf(((float)r->x + ((float)r->w - SITEICON_CELLS * c) / 2) * sx) / sx;
	y0 = roundf(((float)r->y + ((float)r->h - SITEICON_CELLS * c) / 2) * sx) / sx;
	for (y = 0; y < SITEICON_CELLS; y++)
		for (x = 0; x < SITEICON_CELLS; x = to) {
			const char l = s->rows[y][x];

			/* one rectangle for a run of one color */
			for (to = x + 1; to < SITEICON_CELLS && s->rows[y][to] == l; to++) ;
			if (l != '.') {
				const unsigned k = icon_rgb(s, l);

				SDL_SetRenderDrawColor(a->r, (Uint8)(k >> 16), (Uint8)(k >> 8), (Uint8)k, 255);
				SDL_RenderFillRectF(a->r, &(SDL_FRect){ x0 + (float)x * c, y0 + (float)y * c, (float)(to - x) * c, c });
			}
		}
}

/* record: a video of any screen. The two buttons are the hotkeys' own */
static void record_say(char *out, size_t n)
{
	char chord[32];

	mk_chord(mk_now(), MK_SHOT, chord, sizeof chord);
	snprintf(out, n, T(S_WHATSNEW_RECORD_LINE), chord);
}

/* This handheld, with the recording's own pill at its corner, twelve seconds in */
static void record_art(app *a, const SDL_Rect *r)
{
	const float less = 0.75f;    /* the pill beside a handheld this small */
	const recpill_look look = { .secs = 12, .lit = true };
	const int cell = 6, side = 18 * cell, high = 22 * cell;    /* 16 x 20 cells and the outline */
	const SDL_Rect it = { r->x + (r->w - side) / 2 - 8, r->y + (r->h - high) / 2 + 6, side, high };
	float sx = 1.0f, sy = 1.0f;
	SDL_Surface *s;
	SDL_Texture *t;
	int w, h;

	meshart_draw(a->r, MA_HANDHELD, &it, cell, 255);
	SDL_RenderGetScale(a->r, &sx, &sy);
	if (sx <= 0.0f) sx = 1.0f;
	recpill_size(sx * less, &look, 0, &w, &h);
	if (!(s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888))) return;
	recpill_render(s->pixels, w, h, s->pitch / 4, sx * less, &look, NULL, 0, 0, theme());
	if ((t = SDL_CreateTextureFromSurface(a->r, s))) {
		const float pw = (float)w / sx, ph = (float)h / sx;

		SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
		SDL_RenderCopyF(a->r, t, NULL, &(SDL_FRect){ (float)(it.x + it.w + 24) - pw, (float)it.y - 12, pw, ph });
		SDL_DestroyTexture(t);
	}
	SDL_FreeSurface(s);
}

/* quick: Quick Settings, which SELECT opens. It comes down over the home, so
 * every menu closes first, and the home opens it at its next pass */
static void quick_say(char *out, size_t n) { snprintf(out, n, "%s", T(S_WHATSNEW_QUICK_LINE)); }

static void quick_art(app *a, const SDL_Rect *r)
{
	ui_glyph_draw(a->r, UI_GLYPH_GRID, r->x + r->w / 2, r->y + r->h / 2, DS_NEWS_MARK, ui_col(theme()->accent_ink, 255));
}

static void quick_go(app *a)
{
	(void)a;
	quick_ask();
	g_menu_closing = true;
}

/* mp4: the music player */
static void mp4_say(char *out, size_t n)
{
	/* with nothing to play the sheet has no song's tile, and A there is another */
	snprintf(out, n, "%s", T(g_mp4.ntracks > 0 ? S_WHATSNEW_MP4_LINE : S_WHATSNEW_MP4_NONE_LINE));
}

static void mp4_art(app *a, const SDL_Rect *r)
{
	static SDL_Texture *t;

	still_art(a, &t, "MP4", r);
}

/* shows: series in MP4's videos, by its own names for them */
static void shows_say(char *out, size_t n)
{
	snprintf(out, n, T(S_WHATSNEW_SHOWS_LINE), T(S_MP4_VID_CONTINUE), T(S_SYSMENU_MP4_VIDEOS));
}

static void shows_art(app *a, const SDL_Rect *r)
{
	ui_glyph_draw(a->r, UI_GLYPH_PLAY, r->x + r->w / 2, r->y + r->h / 2, DS_NEWS_MARK, ui_col(theme()->accent_ink, 255));
}

/* album: Album, with the home's own picture of it */
static void album_say(char *out, size_t n) { snprintf(out, n, "%s", T(S_WHATSNEW_ALBUM_LINE)); }

static void album_art(app *a, const SDL_Rect *r)
{
	static SDL_Texture *t;

	still_art(a, &t, "SCREENSHOTS", r);
}

/* psp: PSP games on Vulkan. Each game has it by itself, so there is nothing
 * to open from here */
static void psp_say(char *out, size_t n) { snprintf(out, n, "%s", T(S_WHATSNEW_PSP_LINE)); }

static void psp_art(app *a, const SDL_Rect *r)
{
	static SDL_Texture *t;

	still_art(a, &t, "PSP", r);
}

static bool psp_has(void)
{
	const char *v = plat_coreopt_default("PSP", "ppsspp_backend");

	return v && !strcmp(v, "vulkan");
}

/* allgames: the shelf is off until the player turns it on, so A opens the
 * page that does */
static void allgames_say(char *out, size_t n)
{
	snprintf(out, n, T(S_WHATSNEW_ALLGAMES_LINE), T(S_SYSMENU_TAB_DISPLAY), T(S_SYSMENU_HOME_SYSTEMS));
}

static void allgames_art(app *a, const SDL_Rect *r)
{
	static SDL_Texture *t;

	still_art(a, &t, "ALLGAMES", r);
}

/* search: Search Games, at its row of MENU: a game picked in it starts once
 * MENU has closed, so it is MENU's to open */
static void search_say(char *out, size_t n) { snprintf(out, n, T(S_WHATSNEW_SEARCH_LINE), T(S_SYSMENU_TAB_GAMES)); }

static void search_art(app *a, const SDL_Rect *r) { icon_art(a, &SITEICON_MAGNIFIER, r); }

static void search_go(app *a) { (void)a; sys_menu_to_row(PM_SEARCH); }

/* cover: a screenshot as a game's cover, a row of a game's Details */
static void cover_say(char *out, size_t n) { snprintf(out, n, "%s", T(S_WHATSNEW_COVER_LINE)); }

static void cover_art(app *a, const SDL_Rect *r) { icon_art(a, &SITEICON_BOXART, r); }

/* saver: the page of what the handheld does when it is put down, the screensaver first */
static void saver_say(char *out, size_t n)
{
	snprintf(out, n, T(S_WHATSNEW_SAVER_LINE), T(S_ALBUM_NAME), T(S_SYSMENU_TAB_DISPLAY));
}

static void saver_art(app *a, const SDL_Rect *r) { icon_art(a, &SITEICON_CLOCK, r); }

static void saver_go(app *a) { (void)a; sys_menu_to_row(PM_SAVER); }

/* share: Share Games, this handheld, a way, and a friend's */
static void share_say(char *out, size_t n) { snprintf(out, n, T(S_WHATSNEW_SHARE_LINE), T(S_SYSMENU_TAB_CONNECTIONS)); }

static void share_art(app *a, const SDL_Rect *r)
{
	/* 16 cells of 4, with an outline, and the way between */
	const int w = 18 * 4, cy = r->y + r->h / 2;
	const SDL_Rect from = { r->x, r->y, w, r->h }, to = { r->x + r->w - w, r->y, w, r->h };
	const SDL_Rect way = { from.x + w + 6, cy - 3, to.x - from.x - w - 12, 6 };

	meshart_draw(a->r, MA_HANDHELD, &from, 4, 255);
	ui_round_rect(a->r, &way, way.h / 2, ui_col(theme()->accent_ink, 255));
	meshart_draw(a->r, MA_HANDHELD, &to, 4, 255);
}

static void share_go(app *a) { (void)a; sys_menu_to_row(PM_SHARE); }

/* network: Private Network, this handheld, a way, and the computer at home */
static void network_say(char *out, size_t n)
{
	snprintf(out, n, T(S_WHATSNEW_NETWORK_LINE), T(S_SYSMENU_TAB_CONNECTIONS));
}

static void network_art(app *a, const SDL_Rect *r)
{
	const int cy = r->y + r->h / 2;
	/* 16 cells of 4 and 20 of 3, each with its outline, and the way between */
	const SDL_Rect here = { r->x, r->y, 18 * 4, r->h }, home = { r->x + r->w - 22 * 3, r->y, 22 * 3, r->h };
	const SDL_Rect way = { here.x + here.w + 6, cy - 3, home.x - here.x - here.w - 12, 6 };

	meshart_draw(a->r, MA_HANDHELD, &here, 4, 255);
	ui_round_rect(a->r, &way, way.h / 2, ui_col(theme()->accent_ink, 255));
	meshart_draw(a->r, MA_SERVER, &home, 3, 255);
}

/* A USB port that powers what is plugged into it, a phone as well as a pad */
static bool usb_has(void) { return plat_usb_port()->pads; }

/* pads: a USB controller or keyboard. It works as it goes in */
static void pads_say(char *out, size_t n) { snprintf(out, n, "%s", T(S_WHATSNEW_PADS_LINE)); }

static void pads_art(app *a, const SDL_Rect *r) { icon_art(a, &SITEICON_PAD, r); }

/* phonenet: a phone's internet. The handheld asks by itself as the phone
 * comes: A goes to the port's row of MENU, and to Wi-Fi where the port has none */
static void phonenet_say(char *out, size_t n) { snprintf(out, n, "%s", T(S_WHATSNEW_PHONENET_LINE)); }

static void phonenet_art(app *a, const SDL_Rect *r) { icon_art(a, &SITEICON_CABLE, r); }

static void phonenet_go(app *a)
{
	char text[256];

	if (sys_menu_to_row(PM_USB) || sys_menu_to_row(PM_WIFI)) return;
	/* MENU has neither row: what to do, said again */
	phonenet_say(text, sizeof text);
	hometoast_about(TOASTART_PHONE, TOAST_PLAIN, T(S_WHATSNEW_PHONENET), text, true);
}

/* guest: a friend's phone as player 2. A row of a game's own menu, so
 * there is nothing to open from here */
static void guest_say(char *out, size_t n) { snprintf(out, n, "%s", T(S_WHATSNEW_GUEST_LINE)); }

static void guest_art(app *a, const SDL_Rect *r) { meshart_draw(a->r, MA_PHONE, r, 8, 255); }

/* immich: the player's own photo server, with the picture its own page has */
static void immich_say(char *out, size_t n) { snprintf(out, n, T(S_WHATSNEW_IMMICH_LINE), T(S_SYSMENU_TAB_CONNECTIONS)); }

static void immich_art(app *a, const SDL_Rect *r)
{
	static SDL_Texture *t;

	if (!t) t = sprite_texture(a->r, PIXEL_THINGS_IMMICH_SEND, PIXEL_THINGS_IMMICH_SEND_W, PIXEL_THINGS_IMMICH_SEND_H);
	sprite_draw_in(a->r, t, PIXEL_THINGS_IMMICH_SEND_W, PIXEL_THINGS_IMMICH_SEND_H, 5, r);
}

/* help: MENU's Help tab, at its first row */
static void help_say(char *out, size_t n) { snprintf(out, n, T(S_WHATSNEW_HELP_LINE), T(S_REPORT_ROW)); }

static void help_art(app *a, const SDL_Rect *r)
{
	draw_zyper(a->r, r->x + r->w / 2.0f, r->y + r->h / 2.0f, DS_NEWS_MARK, 0, 0, 0, 255);
}

static void help_go(app *a) { (void)a; sys_menu_to_row(PM_CONTROLS); }

/* power: Power Button's Turn On, where the power chip has times to pick */
static void power_say(char *out, size_t n) { snprintf(out, n, T(S_WHATSNEW_POWER_LINE), T(S_SYSMENU_TAB_SYSTEM)); }

static void power_art(app *a, const SDL_Rect *r) { icon_art(a, &SITEICON_POWER, r); }

static bool power_has(void) { return plat_pwron_count() > 1; }

/* In the order they are shown, the strongest first, the last with no `say` */
static const news NEWS[] = {
	/* record */
	{ "record", S_WHATSNEW_RECORD, NULL, record_say, record_art, sysrec_can, album_screen, 0 },
	/* quick */
	{ "quick", S_QUICK_NAME, NULL, quick_say, quick_art, NULL, quick_go, MENU_SND_OWN },
	/* mp4 */
	{ "mp4", 0, "MP4", mp4_say, mp4_art, NULL, player_go, MENU_SND_OWN },
	/* shows */
	{ "shows", S_MP4_VID_SHOWS, NULL, shows_say, shows_art, NULL, player_go, MENU_SND_OWN },
	/* album */
	{ "album", S_ALBUM_NAME, NULL, album_say, album_art, NULL, album_screen, 0 },
	/* psp */
	{ "psp", S_WHATSNEW_PSP, NULL, psp_say, psp_art, psp_has, NULL, 0 },
	/* search */
	{ "search", S_SYSMENU_SEARCH, NULL, search_say, search_art, NULL, search_go, 0 },
	/* share */
	{ "share", S_SHARE_ROW, NULL, share_say, share_art, NULL, share_go, 0 },
	/* allgames */
	{ "allgames", S_HOME_ALL_GAMES, NULL, allgames_say, allgames_art, NULL, homesys_screen, 0 },
	/* cover */
	{ "cover", S_MEDIA_SHOTS_ROW, NULL, cover_say, cover_art, NULL, NULL, 0 },
	/* pads */
	{ "pads", S_WHATSNEW_PADS, NULL, pads_say, pads_art, usb_has, NULL, 0 },
	/* saver */
	{ "saver", S_SYSMENU_SCREENSAVER, NULL, saver_say, saver_art, NULL, saver_go, 0 },
	/* network */
	{ "network", S_MESH_ROW, NULL, network_say, network_art, mesh_row_here, mesh_row_open, 0 },
	/* phonenet */
	{ "phonenet", S_WHATSNEW_PHONENET, NULL, phonenet_say, phonenet_art, usb_has, phonenet_go, 0 },
	/* guest */
	{ "guest", S_MULTIPLAYER_SECOND, NULL, guest_say, guest_art, plat_guests, NULL, 0 },
	/* immich */
	{ "immich", 0, "Immich", immich_say, immich_art, NULL, immich_row_open, 0 },
	/* help */
	{ "help", S_SYSMENU_TAB_HELP, NULL, help_say, help_art, NULL, help_go, 0 },
	/* power */
	{ "power", S_SYSMENU_POWER_BUTTON, NULL, power_say, power_art, power_has, power_page, 0 },
	{ 0 }
};

/* ---- the page ---------------------------------------------------------------- */

/* As many as stand beside the picture (DS_NEWS_ART_W wide) */
#define NEWS_LINES 3
/* The panel's rows left to the picture and the words */
#define NEWS_FOOT 2

/* A host shot shows every thing, whatever this computer has */
static bool g_all;
/* Each row's sound: A is refused where there is nothing to open */
static unsigned char g_sound[NEWS_MAX];

/* Whether this handheld has the thing at `i`. Asked once a run: MENU asks on
 * every pass, and an answer can be a file read */
static bool news_has(int i)
{
	static signed char kept[NEWS_MAX];       /* 0: not asked yet */

#ifdef ZYPEROS_DESK
	/* Every row, for the check that presses A on each */
	if (getenv("ZYPEROS_NEWS_ALL")) return true;
#endif
	if (g_all || !NEWS[i].has) return true;
	if (!kept[i]) kept[i] = NEWS[i].has() ? 1 : -1;
	return kept[i] > 0;
}

/* The things this handheld has, in the table's order; how many */
static int news_shown(const news *out[NEWS_MAX])
{
	int i, n = 0;

	for (i = 0; NEWS[i].say && n < NEWS_MAX; i++)
		if (news_has(i)) out[n++] = &NEWS[i];
	return n;
}

bool whatsnew_here(void)
{
	int i;

	for (i = 0; NEWS[i].say && i < NEWS_MAX; i++)
		if (news_has(i)) return true;
	return false;
}

static int news_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	static char head[96];
	const news *it[NEWS_MAX];
	int i, n = news_shown(it);

	(void)ctx;
	snprintf(head, sizeof head, T(S_WHATSNEW_HEADING), "ZyperOS " NEWS_VERSION);
	*heading = head;
	/* No arrow (2026-12-26): the words say where a thing is. An empty value,
	 * so the names stand at the left as rows of a menu do */
	for (i = 0; i < n && i < max; i++) {
		rows[i] = (menu_row){ it[i]->plain ? it[i]->plain : T(it[i]->name), "", true };
		g_sound[i] = it[i]->open ? it[i]->sound : MENU_SND_NO_A;
	}
	return i;
}

/* The picture and the words of the thing under the cursor, in what the rows
 * leave of the panel: into the panel's own pass, so they open and close with
 * it */
static void news_side(app *a, const menu_side *at)
{
	const news *it[NEWS_MAX];
	const int n = news_shown(it), right = at->panel.x + at->panel.w - menu_pad();
	const int top = at->content_y + at->rows_h + DS_NEWS_RULE_GAP;
	const SDL_Rect rule = { at->content_x, top, right - at->content_x, DS_NEWS_RULE_H };
	SDL_Rect art = { at->content_x, top + DS_NEWS_RULE_H, DS_NEWS_ART_W, 0 };
	char text[512], lines[NEWS_LINES][LB_LINE];
	TTF_Font *f = ui_font(UI_F_META);
	int i, k, x, y;

	if (at->stage == MENU_SIDE_OVER || at->sel < 0 || at->sel >= n) return;
	art.h = at->panel.y + at->panel.h - art.y;
	SDL_SetRenderDrawColor(a->r, theme()->edge.r, theme()->edge.g, theme()->edge.b, 255);
	SDL_RenderFillRect(a->r, &rule);
	it[at->sel]->art(a, &art);

	it[at->sel]->say(text, sizeof text);
	x = art.x + art.w + DS_NEWS_ART_GAP;
	k = ui_fill_lines(f, text, right - x, NEWS_LINES, lines);
	y = art.y + (art.h - k * DS_LINE_META) / 2;
	for (i = 0; i < k; i++)
		ui_text(a->r, f, lines[i], x, ui_line_y(UI_F_META, y + i * DS_LINE_META), -1, UI_TEXT_SOFT);
	/* drawn in lines, so said whole to the host's check */
	if (k > 1) ui_fit_drawn(text);
}

static menu_result news_key(app *a, void *ctx, in_button key, int sel)
{
	const news *it[NEWS_MAX];
	const int n = news_shown(it);

	(void)ctx;
	if (key == IN_ACCEPT && sel >= 0 && sel < n && it[sel]->open) it[sel]->open(a);
	/* A thing that is a row of MENU: this page closes, and MENU goes to it */
	return sys_menu_account_pending() ? MENU_DONE : MENU_STAY;
}

static menu_style news_style(app *a)
{
	/* MENU's width, and no less than its longest words need beside the
	 * picture: MENU is as wide as its rows, which a language and a handheld
	 * with fewer of them make narrower */
	const int least = DS_NEWS_ART_W + DS_NEWS_ART_GAP + DS_NEWS_TEXT_MIN, w = menu_std_width(a);

	return (menu_style){ .fixed_w = w > least ? w : least, .accent = MENU_ZYPEROS,
	                     .sound = g_sound, .side = news_side, .side_foot = NEWS_FOOT };
}

void whatsnew_screen(app *a)
{
	menu_style st = news_style(a);

	menu_run(a, &st, news_build, news_key, NULL);
}

bool whatsnew_shot(app *a, const char *key)
{
	menu_style st = news_style(a);
	menu_row rows[NEWS_MAX];
	const char *heading = NULL;
	const news *it[NEWS_MAX];
	const char *words = strchr(key, ':');
	const size_t len = words ? (size_t)(words - key) : strlen(key);
	const int tracks = g_mp4.ntracks;
	int n, at;

	/* A on a card with no music: the toast, over the page */
	if (!strcmp(key, "mp4:none")) player_none();
	/* the row itself as a card with no music has it */
	if (!strcmp(key, "mp4:empty") || !strcmp(key, "mp4:none")) g_mp4.ntracks = 0;
	g_all = true;
	n = news_build(NULL, rows, NEWS_MAX, &heading);
	news_shown(it);
	for (at = 0; at < n && (strncmp(it[at]->key, key, len) || it[at]->key[len]); at++) ;
	if (at < n) menu_draw_styled(a, &st, heading, rows, n, at);
	g_all = false;
	g_mp4.ntracks = tracks;
	return at < n;
}
