/* SPDX-License-Identifier: GPL-3.0-only */
/* Where Quick Settings opens from (src/sheetdoor.h) */
#include "sheetdoor.h"

#include <string.h>

#include "ctl_channel.h"
#include "menukeys_screen.h"     /* mk_frame_* */
#include "nowplaying_screen.h"   /* mp4_up */
#include "platform.h"
#include "private.h"
#include "record.h"
#include "uisound.h"

static sheet_fn g_open;
static bool g_games;

/* The sheet that is up */
static struct {
	bool up, gone, close_menu;
	bool over_menu;              /* distinct from the backdrop and POWER owner */
	bool mp4;                    /* its Song tile was pressed */
	bool shelf;                  /* the shelf is wanted: sheet_shelf */
	const menu_style *over;
	void *ctx;
	SDL_Texture *frame;          /* the page it came over */
	bool secret;                 /* ...which had one */
} g_sheet;
/* A page's SELECT, which waits for the page's frame: the menu it is of, and
 * the presses there had been */
static struct {
	bool on;
	bool menu;                   /* MENU asked, not SELECT */
	const menu_style *page;
	unsigned presses;
} g_ask;
static sheet_asks g_asks;            /* a sheet over MP4, of MP4's own screens */
static bool g_framed;                /* the frame there is for the sheet that opens now */

void sheet_door(sheet_fn open, bool games)
{
	g_open = open;
	g_games = games;
}

bool sheet_opens(sheet_where w)
{
	return g_open && (w == SHEET_HOME || g_games);
}

sheet_where sheet_place(void)
{
	return g_port_menu ? SHEET_PORT : g_ctl_game.paused ? SHEET_GAME : SHEET_HOME;
}

const menu_style *sheet_over(void **ctx)
{
	if (ctx) *ctx = g_sheet.ctx;
	return g_sheet.over;
}

void sheet_power(app *a)
{
	g_sheet.gone = true;
	if (g_sheet.over && g_sheet.over->on_power) g_sheet.over->on_power(a, g_sheet.ctx);
	else if (mp4_up()) mp4_power(a);
	else panel_power(a);
}

void sheet_mp4(void)
{
	g_sheet.mp4 = true;
	/* MP4 says its own as it opens */
	if (mp4_up()) uisound_play(DS_SOUND_ACCEPT);
}

void sheet_shelf(void) { g_sheet.shelf = true; }

/* Of MP4's own screens alone: a close that ended MP4 is no other page's */
sheet_asks sheet_mp4_asks(void) { return mp4_up() ? g_asks : SHEET_ASKS_NOTHING; }

void sheet_mp4_now(void) { g_asks = SHEET_ASKS_NOTHING; }

void sheet_auto_off(const app *a)
{
	if (sheet_place() == SHEET_GAME) game_idle_say(a);
}

bool sheet_over_menu(void)
{
	return g_sheet.up && g_sheet.over_menu;
}

bool sheet_close_menu(void)
{
	if (!sheet_over_menu()) return false;
	g_sheet.close_menu = true;
	return true;
}

void sheet_under(app *a)
{
	/* When closing both, reveal the original backdrop on the way up. */
	if (g_sheet.frame && !g_sheet.close_menu) {
		if (g_sheet.secret) private_mark();
		SDL_RenderCopy(a->r, g_sheet.frame, NULL, NULL);
	} else if (g_sheet.over && g_sheet.over->backdrop) {
		g_sheet.over->backdrop(a, g_sheet.ctx, 0.0f);
	} else {
		draw_shelf(a);
	}
}

static void ask_drop(void)
{
	g_ask.on = g_framed = false;
	mk_frame_drop();
}

bool sheet_menu_press(const app *a, const menu_style *page)
{
	/* The sheet asked for by the MENU before this one still waits for the
	 * page's frame: this one is what MENU is on it, both closed */
	if (g_ask.on && g_ask.menu && page == g_ask.page && plat_presses() == g_ask.presses + 1) return false;
	/* inengine only emits a press on release when no shortcut took it. */
	return a->in.pressed[IN_MENU] && page && page->quick_menu && !a->in.pressed[IN_BACK] &&
	       !g_menu_closing && !g_sheet.up && sheet_opens(sheet_place());
}

bool select_now(app *a, bool shelf, const menu_style *page)
{
	bool power;

	/* The press was one page's, and so is the picture: gone with any press
	 * since, that page's way out too, on the shelf, and in another menu */
	if (g_ask.on) {
		if (shelf || page != g_ask.page || plat_presses() != g_ask.presses) {
			ask_drop();
		} else if (mk_frame_there()) {
			g_ask.on = false;
			g_framed = true;
			return true;
		}
	}
	if (!a->in.pressed[IN_SELECT] && !sheet_menu_press(a, page)) return false;
	if (shelf || !sheet_opens(sheet_place())) return true;
	/* On a page the sheet opened there is nothing to open: it is up */
	if (g_sheet.up) {
		uisound_play(DS_SOUND_DENY);
		return false;
	}
	g_ask.on = true;
	g_ask.menu = a->in.pressed[IN_MENU];
	g_ask.page = page;
	g_ask.presses = plat_presses();
	mk_frame_ask();
	/* What came with it is not the page's any more, or the frame that is
	 * kept is of another; POWER is the handheld's */
	power = a->in.pressed[IN_POWER];
	memset(a->in.pressed, 0, sizeof a->in.pressed);
	a->in.pressed[IN_POWER] = power;
	return false;
}

bool select_waits(void) { return g_ask.on; }

bool sheet_ends(app *a)
{
	if (a->in.quit_requested) a->running = false;
	return g_sheet.gone || !a->running || want_quit || g_ctl_close_menu ||
	       (sheet_place() != SHEET_HOME && plat_run_power_pressed());
}

static select_end sheet_run(app *a, const menu_style *over, void *ctx, bool over_menu)
{
	const sheet_where w = sheet_place();
	panel_under was;
	bool rec, gone, mp4, shelf, close_menu, now = false;
	const bool menu = g_framed && g_ask.menu;

	/* From a page that the sheet opened: it is up already */
	if (g_sheet.up || !sheet_opens(w)) return SELECT_BACK;
	g_sheet.up = true;
	g_sheet.over_menu = over_menu;
	g_sheet.gone = g_sheet.mp4 = g_sheet.shelf = g_sheet.close_menu = false;
	g_sheet.over = over;
	g_sheet.ctx = ctx;
	if (g_framed && mk_frame_there()) {
		g_sheet.frame = mk_frame_take(a->r, &g_sheet.secret);
		if (g_sheet.frame) SDL_SetTextureBlendMode(g_sheet.frame, SDL_BLENDMODE_NONE);
	}
	/* None that another page asked for stays for the next sheet */
	ask_drop();
	was = panel_over_begin(over, ctx);
	/* What was pressed before is not the sheet's, nor its presses the
	 * caller's; since the MENU that opened it, it is */
	plat_input_open(menu);
	memset(&a->in, 0, sizeof a->in);
	g_open(a, w);
	rec = record_waits();
	gone = sheet_ends(a);
	mp4 = g_sheet.mp4 && !gone;
	shelf = g_sheet.shelf && w == SHEET_HOME;
	close_menu = g_sheet.close_menu;
	if (g_sheet.frame) SDL_DestroyTexture(g_sheet.frame);
	g_sheet.frame = NULL;
	g_sheet.secret = false;
	g_sheet.up = false;
	g_sheet.over = NULL;
	g_sheet.ctx = NULL;
	/* The Song tile: MP4 as the sheet has closed, so SELECT in MP4 opens it
	 * again. Over MP4 it is MP4's Now Playing, which its own screen opens */
	if (mp4 && mp4_up()) {
		now = true;
		g_asks = SHEET_ASKS_NOW;
	} else if (mp4) {
		g_asks = SHEET_ASKS_NOTHING;
		gone = mp4_open(a, over, ctx) || sheet_ends(a);
		rec |= g_asks == SHEET_ASKS_CLOSE;
		shelf = g_asks == SHEET_ASKS_CLOSE && w == SHEET_HOME;
		g_asks = SHEET_ASKS_NOTHING;
	}
	/* A recording waits for the game or the port that MP4 is over, or the
	 * shelf is wanted under it */
	rec = rec && w != SHEET_HOME;
	if ((shelf || rec) && mp4_up()) g_asks = SHEET_ASKS_CLOSE;
	panel_over_end(was);
	/* A tile's own page can close without requesting the sheet's MENU
	 * action. Only an explicit close on the sheet propagates. */
	g_menu_closing = false;
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	if (gone) return SELECT_GONE;
	return now || shelf || rec || close_menu ? SELECT_RESUME : SELECT_BACK;
}

/* The game shortcut needs the paused frame and its power rule, but
 * game_sheet has no open menu. Only page_select can bring a menu here. */
select_end sheet_open(app *a, const menu_style *over, void *ctx)
{
	return sheet_run(a, over, ctx, false);
}

select_end select_open(app *a, const menu_style *over, void *ctx)
{
	if (sheet_opens(sheet_place())) return sheet_run(a, over, ctx, over != NULL);
	return mp4_open(a, over, ctx) ? SELECT_GONE : SELECT_BACK;
}
