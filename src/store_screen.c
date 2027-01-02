/* SPDX-License-Identifier: GPL-3.0-only */
/* The store's front (src/store_screen.h, DESIGN.md 11.103): its tabs, its
 * list and the app under the cursor, and what the store's two screens
 * share. */
#include "store_screen.h"

#include "aout_route.h"
#include "apps_screen.h"
#include "confirmq.h"
#include "design.h"
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif
#include "device/profile.h"
#include "ds/flex.h"
#include "ds/focus.h"
#include "ds/layout.h"
#include "ds/mark.h"
#include "ds/tabs.h"
#include "gamelist.h"
#include "games.h"         /* games_frame: the shelf's line and keys */
#include "home.h"
#include "keyhints_draw.h"
#include "levels.h"
#include "linebreak.h"
#include "listbox.h"
#include "look.h"
#include "panel.h"
#include "sheetdoor.h"
#include "store_art.h"
#include "shelf_draw.h"    /* g_songpop, g_bootpop */
#include "store_pic.h"
#include "sysupdate.h"     /* su_size */
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "usbdrive_screen.h"  /* power_follow */
#include "zyperdraw.h"   /* idle_due */
#include "zyapp.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

int shot_store_net = -1;

/* ---- what the two screens share ------------------------------------------------ */

static struct {
	int opens;                 /* the store's screens that are up: the front, a page from the shelf */
	stm_list list;
	bool list_asked;           /* a read of the kept list is on its way */
	bool list_read;            /* ...and one came back */
	unsigned reads;            /* how many did */
	stm_set set;
	unsigned gen_list, gen_apps;
	/* How the last look for a new list ended (STM_ST_NONE: none ended
	 * while the store was open), and whether one is asked for */
	stm_state refreshed;
	bool refreshing;
	bool no_store;             /* zystore said this system has no store, or the image has no zystore */
	/* The installed app whose texts were read */
	char texts_id[ZYPACK_ID_MAX + 1];
	char *about, *news;
	unsigned long long pack;
	bool texts_asked, texts_there;
} S;

const stm_set *store_set(void)
{
	return &S.set;
}

bool store_net(bool *metered)
{
	if (shot_store_net >= 0) {
		if (metered) *metered = false;
		return shot_store_net != 0;
	}
	return net_internet(metered);
}

void store_size(unsigned long long bytes, char *out, size_t n)
{
	su_size(bytes, out, n);
}

static void rebuild(void)
{
	const appneeds has = plat_app_needs();
	const app_item *inst = NULL;
	int ninst = apps_items(&inst);

	stm_set_free(&S.set);
	stm_set_build(&S.set, &S.list, inst, ninst, ZYAPP_API, has.word, has.n, apps_first_list());
}

static void list_ask(void)
{
	stw_req q = { .kind = STW_LIST };

	if (S.list_asked) return;
	S.list_asked = true;
	stw_ask(&q);
}

static void texts_drop(void)
{
	free(S.about);
	free(S.news);
	S.about = S.news = NULL;
	S.pack = 0;
	S.texts_id[0] = '\0';
	S.texts_asked = S.texts_there = false;
}

bool store_texts(const char *id, const char **about, const char **news, unsigned long long *pack)
{
	if (strcmp(S.texts_id, id)) {
		stw_req q = { .kind = STW_TEXTS };

		texts_drop();
		snprintf(S.texts_id, sizeof S.texts_id, "%s", id);
		snprintf(q.id, sizeof q.id, "%s", id);
		S.texts_asked = true;
		stw_ask(&q);
	}
	if (!S.texts_there) return false;
	*about = S.about;
	*news = S.news;
	*pack = S.pack;
	return true;
}

void store_begin(app *a)
{
	(void)a;
	if (S.opens++ > 0) return;
	store_art_begin();
	S.gen_list = stq_gen_list();
	S.gen_apps = stq_gen_apps();
	{
		/* How a look ended while no store was up is not this one's news */
		stm_status look;

		stq_take_look(&look);
	}
	S.refreshed = STM_ST_NONE;
	S.refreshing = false;
	S.no_store = !stq_shot() && !stq_there();
	S.list_read = false;
	rebuild();
	list_ask();
}

void store_end(app *a)
{
	(void)a;
	if (--S.opens > 0) return;
	S.opens = 0;
	store_art_end();
	stm_set_free(&S.set);
	stm_list_free(&S.list);
	S.list_read = false;
	texts_drop();
}

static void refresh_ask(void)
{
	if (S.no_store) return;
	S.refreshing = true;
	stq_ask(STM_CMD_REFRESH, NULL, NULL);
}

unsigned store_reads(void)
{
	return S.reads;
}

bool store_pump(app *a)
{
	const stm_status *st;
	bool changed = false;
	int made = 0;
	stw_req q;

	stq_tick();
	if (store_art_tick(a)) changed = true;
	st = stq_status(false);
	if (st->state == STM_ST_NOSTORE) S.no_store = true;
	/* A look for a new list ended: how, and the kept one read again. How
	 * is what that copy left at its end (stq_take_look), never the status
	 * file as it is by now: the next copy, a look for a row's pictures
	 * started in the pass the list's ended, writes its word over it, and
	 * a system with no store, a list for a newer ZyperOS and a refused
	 * one were then never said */
	if (S.gen_list != stq_gen_list()) {
		stm_status look;

		S.gen_list = stq_gen_list();
		if (stq_take_look(&look)) {
			S.refreshed = look.state;
			if (look.state == STM_ST_NOSTORE) S.no_store = true;
		}
		S.refreshing = false;
		list_ask();
		changed = true;
	}
	/* The last look had no network, and one came: it is asked again now */
	if (!S.refreshing && stq_look_again()) refresh_ask();
	/* An app came or went, or the store says something new of one: the
	 * shelf read again (it is under this screen), and the set from it */
	if (S.gen_apps != stq_gen_apps()) {
		S.gen_apps = stq_gen_apps();
		if (apps_has()) refresh_apps_shelf(a);
		rebuild();
		/* an app's texts come with its pack: asked for again when drawn */
		texts_drop();
		changed = true;
	}
	/* What the thread made: a texture is made on the frame, so two
	 * pictures a pass at most; a list and an app's texts cost nothing */
	while (made < 2 && stw_take(&q)) {
		switch (q.kind) {
		case STW_LIST:
			if (S.list.have != q.list.have || S.list.mtime != q.list.mtime || S.list.size != q.list.size)
				store_art_list_new();
			S.reads++;
			stm_list_free(&S.list);
			S.list = q.list;
			S.list_asked = false;
			S.list_read = true;
			if (!S.list.have && S.list.res != APPCAT_NONE)
				fprintf(stderr, "store: the kept list is not read: %s\n", S.list.why);
			rebuild();
			break;
		case STW_TEXTS:
			if (S.texts_asked && !strcmp(S.texts_id, q.id)) {
				S.about = q.about;
				S.news = q.news;
				S.pack = q.pack_bytes;
				S.texts_there = true;
			} else {
				free(q.about);
				free(q.news);
			}
			break;
		default:
			made += store_art_put(a, &q);
			break;
		}
		changed = true;
	}
	return changed;
}

/* How long the loop rests at the most with nothing to draw, as the menus'
 * does: what the thread made and what zystore wrote is looked at that often */
#define STORE_REST_MS 80

/* What zystore says that a screen shows: how far a download is, how one
 * ended, and whether a copy runs */
unsigned store_key(void)
{
	unsigned h = 5381u;
	const stm_status *st = stq_status(false);
	const unsigned long long n[] = { (unsigned long long)st->seq, st->done, st->total, st->need };

	h = pace_int(pace_int(pace_int(h, (int)st->state), (int)st->cmd), (int)stq_alive());
	h = pace_str(pace_str(h, st->id), st->message);
	for (size_t i = 0; i < sizeof n / sizeof n[0]; i++)
		h = pace_int(pace_int(h, (int)(unsigned)n[i]), (int)(unsigned)(n[i] >> 32));
	return pace_int(pace_int(h, st->files_done), st->files_total);
}

bool store_draws(app *a, pace *p, unsigned key)
{
	static bool was;
	const unsigned now = plat_now_ms();
	/* Not pace_busy: a cover the home asked for ahead of A waits for the
	 * shelf to take it, and nothing here does */
	bool busy = plat_osd_until() != REDRAW_NEVER || g_songpop.on || g_bootpop.on;

	for (int b = 0; b < IN_COUNT && !busy; b++) busy = a->in.pressed[b] || a->in.down[b];
	power_follow();                    /* as in the menus' loop */
	key = pace_rows(NULL, NULL, 0, -1, 1.0f, a->tint) * 33u ^ key;
	/* The one frame without what has just gone */
	if (was && !busy) redraw_now();
	was = busy;
	if (!pace_due(p, key, now, g_redraw_at, busy)) {
		ram_idle_set(pace_ram_idle(p, now));
		plat_input_wait(pace_rest(p, now, g_redraw_at, STORE_REST_MS));
		return false;
	}
	ram_idle_set(false);
	g_redraw_at = REDRAW_NEVER;
	pace_drawn(p, key, now);
	return true;
}

bool store_list_stale(void)
{
	char path[APPS_PATH * 2];
	struct stat sb;
	long long now = 0, size = 0;

	/* One look at the file's time and size, at the moment a yes is about
	 * to be asked or given: never in a frame's own path */
	if (stm_list_path(P_CARD, ZYAPP_API, path, sizeof path) && lstat(path, &sb) == 0 && S_ISREG(sb.st_mode)) {
		now = (long long)sb.st_mtime;
		size = (long long)sb.st_size;
	}
	return S.list_read && (now != S.list.mtime || size != S.list.size);
}

void store_list_reload(app *a, void (*draw)(app *a))
{
	unsigned t0 = plat_now_ms();

	S.list_read = false;
	list_ask();
	/* The frames go on until it is in: a card that does not answer in 2 s
	 * leaves the list as it was, and what is asked next says so itself */
	while (!S.list_read && plat_now_ms() - t0 < 2000 && a->running) {
		store_pump(a);
		plat_input_poll(&a->in);
		levels_keys(&a->in, BOOST_HIDE);
		if (a->in.quit_requested) a->running = false;
		if (S.list_read) break;
		if (draw) draw(a);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	S.list_read = true;
	memset(&a->in, 0, sizeof a->in);
}

void store_apps_changed(app *a)
{
	if (apps_has()) refresh_apps_shelf(a);
	rebuild();
}

void store_stage(const stm_app *ap, stm_stage *g)
{
	const stm_status *st = stq_status(false);
	/* Asked for here and not ended: it waits its turn, or its copy runs */
	const bool queued = stq_queued(ap->id);
	/* It waits for the network: kept here to go on, and not asked to go on.
	 * One that waits its turn or has not said its first word is no such
	 * wait (the button said Paused, and "Waits for Wi-Fi" under it, from A
	 * until zystore's first word). A shot has no launcher's memory of what
	 * waits: the status file's own word for a download cut by the network
	 * stands for it */
	bool waits = (!queued && stq_waits(ap->id)) || (stq_shot() && !strcmp(st->id, ap->id) &&
	                                                (st->state == STM_ST_OFFLINE || st->state == STM_ST_PAUSED));

	stm_stage_of(ap, st, stq_alive(), waits, g);
	/* Asked for, and the status is not this try's yet (a look for pictures
	 * is ending first, or its copy has not said a word): the ring, at
	 * nothing, or where the bytes of the try before it stopped */
	if (g->act < STM_ACT_BUSY && queued) {
		const bool kept = !strcmp(st->id, ap->id) && (st->cmd == STM_CMD_INSTALL || st->cmd == STM_CMD_UPDATE) &&
		                  (st->state == STM_ST_OFFLINE || st->state == STM_ST_PAUSED);

		g->act = STM_ACT_BUSY;
		if (!kept) {
			g->frac = 0;
			g->percent = 0;
		}
		g->said = STM_SAID_NONE;
	}
}

ds_pixel store_ask_art(unsigned bit)
{
	return bit == ZYAPP_RUMBLE ? DS_PIXEL_RUMBLE : bit == ZYAPP_LIGHTS ? DS_PIXEL_LIGHTS
	     : bit == ZYAPP_INTERNET ? DS_PIXEL_INTERNET : bit == ZYAPP_CARD ? DS_PIXEL_CARD : DS_PIXEL_FOLDER;
}

void store_ask_name(unsigned bit, const char *folder, char name[STORE_ASK_NAME])
{
	if (bit == ZYAPP_FOLDER) snprintf(name, STORE_ASK_NAME, T(S_APPS_ASK_FOLDER), folder ? folder : "");
	else snprintf(name, STORE_ASK_NAME, "%s", bit == ZYAPP_RUMBLE ? T(S_SYSMENU_RUMBLE)
	              : bit == ZYAPP_LIGHTS ? T(S_APPS_ASK_LIGHTS)
	              : bit == ZYAPP_CARD ? T(S_APPS_ASK_CARD) : T(S_APPS_ASK_INTERNET));
}

int store_ask_rows(const stm_app *ap, unsigned only, ds_ask_row rows[STM_ASKS],
                   char names[STM_ASKS][STORE_ASK_NAME], bool tags)
{
	stm_ask all[STM_ASKS], asks[STM_ASKS];
	int n = stm_asks_only(all, stm_asks(ap, all), only, asks);

	for (int i = 0; i < n; i++) {
		store_ask_name(asks[i].bit, asks[i].folder, names[i]);
		rows[i] = (ds_ask_row){ store_ask_art(asks[i].bit), names[i], asks[i].reason,
		                        tags && asks[i].added ? T(S_STORE_ADDED) : NULL, false };
	}
	return n;
}

/* ---- the front -------------------------------------------------------------------- */

typedef enum {
	SF_LIST,           /* the tabs and their lists */
	SF_LOADING,        /* no list yet: it is being fetched */
	SF_OFFLINE,        /* no list and no network */
	SF_NO_STORE,
	SF_NEEDS_SYSTEM,
	SF_REFUSED,
	SF_FAILED,
	SF_NONE_YET,       /* the catalog answered: it has no list yet */
	SF_CLOSED,         /* a handheld that starts no apps yet: a page of its own (closed_run) */
} front_state;

static struct {
	ds_tabs tabs;
	int cur[STM_TABS];
	char cur_id[STM_TABS][ZYPACK_ID_MAX + 1];
	gl_motion lm;
	unsigned moved_at;         /* the cursor moved: the box beside the list changes in quick */
	char art_for[ZYPACK_ID_MAX + 1];
	int art_tab;
	unsigned art_reads;        /* the reads of the list by then: a look for it ended since */
	bool tab_set;              /* the tab it opened on is found, or the player turned one */
	int forced;                /* a shot's state, -1 for none */
	int said;                  /* the state whose picture is up, and since when: */
	unsigned said_at;          /* what moves on it starts at its first step */
} F = { .forced = -1 };

static const char *tab_name(int i)
{
	static const str_id NAME[STM_TABS] = { S_STORE_TAB_GAMES, S_APPS_TITLE, S_STORE_TAB_TOOLS, S_STORE_TAB_INSTALLED };

	return T(NAME[i >= 0 && i < STM_TABS ? i : 0]);
}

static front_state front_state_of(void)
{
	const stm_status *st = stq_status(false);

	if (F.forced >= 0) return (front_state)F.forced;
	if (S.no_store) return SF_NO_STORE;
	if (S.list.have) return SF_LIST;
	/* No list to show. One is on its way, from the card or the catalog */
	if (!S.list_read || S.list_asked) return SF_LOADING;
	if (S.refreshing || (st->cmd == STM_CMD_REFRESH && st->state == STM_ST_REFRESHING && stq_alive())) return SF_LOADING;
	if (S.refreshed == STM_ST_NEEDS_SYSTEM || S.list.res == APPCAT_NEWER) return SF_NEEDS_SYSTEM;
	if (S.refreshed == STM_ST_REFUSED) return SF_REFUSED;
	/* The catalog was reached and has no list for this system yet: nothing
	 * is wrong with the network, and the page does not say so. As a
	 * refused list's, the look's own answer comes before what the network
	 * is by now */
	if (S.refreshed == STM_ST_NONE_YET) return SF_NONE_YET;
	if (S.refreshed == STM_ST_OFFLINE || !store_net(NULL)) return SF_OFFLINE;
	return SF_FAILED;
}

static const stm_app *front_app(int tab, int i)
{
	return i >= 0 && i < S.set.ntab[tab] ? &S.set.app[S.set.tab[tab][i]] : NULL;
}

/* The cursor of each tab kept on its app when the set is built again, and
 * inside its list */
static void front_settle(void)
{
	for (int t = 0; t < STM_TABS; t++) {
		int n = S.set.ntab[t], at = -1;

		for (int i = 0; i < n && at < 0 && F.cur_id[t][0]; i++)
			if (!strcmp(front_app(t, i)->id, F.cur_id[t])) at = i;
		if (at >= 0) F.cur[t] = at;
		if (F.cur[t] >= n) F.cur[t] = n - 1;
		if (F.cur[t] < 0) F.cur[t] = 0;
		snprintf(F.cur_id[t], sizeof F.cur_id[t], "%s", n > 0 ? front_app(t, F.cur[t])->id : "");
	}
}

static void front_moved(unsigned now)
{
	int t = F.tabs.at;

	F.moved_at = now ? now : 1;
	snprintf(F.cur_id[t], sizeof F.cur_id[t], "%s", S.set.ntab[t] > 0 ? front_app(t, F.cur[t])->id : "");
}

/* zystore asked for the pictures of the app under the cursor and the four
 * either side of it, the cursor's first, when the cursor is on another app,
 * and after a look for the list: a new one, or a network that came */
static void front_art(void)
{
	const stm_app *want[STQ_ART_APPS];
	int t = F.tabs.at, n = S.set.ntab[t], k = 0;
	const stm_app *cur = front_app(t, F.cur[t]);

	if (!cur || (F.art_tab == t && F.art_reads == S.reads && !strcmp(F.art_for, cur->id))) return;
	F.art_tab = t;
	F.art_reads = S.reads;
	snprintf(F.art_for, sizeof F.art_for, "%s", cur->id);
	want[k++] = cur;
	for (int d = 1; d <= 4; d++) {
		if (F.cur[t] + d < n) want[k++] = front_app(t, F.cur[t] + d);
		if (F.cur[t] - d >= 0) want[k++] = front_app(t, F.cur[t] - d);
	}
	store_art_want(want, k);
}

static const char *app_name(const stm_app *ap) { return ap->rec ? ap->rec->name : ap->inst->name; }
static const char *app_what(const stm_app *ap) { return ap->rec ? ap->rec->what : ap->inst->what; }
static const char *app_by(const stm_app *ap)   { return ap->rec ? ap->rec->by : ap->inst->by; }

/* The word at a row's end and beside the list, and its color: a state, or
 * nothing */
static const char *state_word(const stm_app *ap, const stm_stage *g, char *buf, size_t n, SDL_Color *c)
{
	const ds_theme *th = theme();

	*c = ui_col(th->accent_ink, 255);
	if (g->act == STM_ACT_PAUSED) { *c = ui_col(th->warning, 255); return T(S_STORE_PAUSED); }
	if (g->act == STM_ACT_CHECK || g->act == STM_ACT_INSTALL) return T(S_STORE_CHECKING);
	if (g->act == STM_ACT_BUSY) { snprintf(buf, n, "%d%%", g->percent); return buf; }
	if (ap->kind == STM_STOPPED) { *c = ui_col(th->warning, 255); return T(S_APPS_STOPPED); }
	if (ap->kind == STM_BROKEN) { *c = ui_col(th->warning, 255); return T(S_APPS_BROKEN); }
	if (ap->kind == STM_UPDATE) return T(S_APPS_UPDATE);
	return NULL;
}

/* One row of the list, the List view's (src/gamelist.c): its icon where a
 * game has its small card, its name in meta, and at its end its state in
 * support, or a tick on an app that is installed */
static void front_row(app *a, const gl_boxes *b, const stm_app *ap, int y, int dx, float op, bool focus,
                      bool on_fill, bool on_installed, unsigned phase)
{
	SDL_Renderer *r = a->r;
	TTF_Font *f = ui_font(UI_F_META), *fs = page_font(PAGE_ACTION);
	const int cy = y + GL_ROW_H / 2, x0 = b->list.x + dx;
	const int nx = x0 + DS_STORE_ICON + DS_GRID * 2 + (focus && look_focus() == LOOK_FOCUS_NONE ? 12 : 0);
	int end = x0 + b->list.w - DS_INSET, room;
	SDL_Color ink = focus ? (on_fill ? ui_col(theme()->on_accent, 255) : UI_TEXT) : UI_TEXT_SOFT;
	SDL_Color sc;
	const char *name = app_name(ap), *word;
	char pct[8];
	stm_stage g;

	store_icon_draw(a, ap, (SDL_Rect){ x0, cy - DS_STORE_ICON / 2, DS_STORE_ICON, DS_STORE_ICON });
	store_stage(ap, &g);
	word = state_word(ap, &g, pct, sizeof pct, &sc);
	if (word) {
		int ww = g.act == STM_ACT_BUSY ? ui_text_tabular_width(fs, word) : ui_text_width(fs, word);

		/* A state too long for the row beside this name is said beside
		 * the list only */
		if (nx + ui_text_width(f, name) + DS_GRID * 2 + ww <= end) {
			if (focus && on_fill) sc = ui_col(theme()->on_accent, 255);
			if (g.act == STM_ACT_BUSY) ui_text_tabular(r, fs, word, end, ui_cap_y(fs, cy), 1, ui_fade(sc, op));
			else ui_text(r, fs, word, end, ui_cap_y(fs, cy), 1, ui_fade(sc, op));
			end -= ww + DS_GRID * 2;
		}
	} else if (stm_row_of(ap, &g, on_installed) == STM_ROW_TICK) {
		const int ts = DS_HINT_GLYPH - 4;

		ui_glyph_draw(r, UI_GLYPH_CHECK, end - ts / 2, cy, ts,
		              ui_fade(focus && on_fill ? ui_col(theme()->on_accent, 255) : UI_TEXT_DIM, op));
		end -= ts + DS_GRID * 2;
	}
	room = end - nx;
	if (focus && ui_text_width(f, name) > room) {
		ui_text_marquee(r, f, name, nx, ui_cap_y(f, cy), room, phase, ink);
		redraw_now();
	} else {
		char fit[LB_LINE];

		ui_fit_text(f, name, fit, sizeof fit, room);
		ui_text(r, f, fit, nx, ui_cap_y(f, cy), -1, ui_fade(ink, op));
	}
}

/* The app under the cursor, in the List view's box at the right: one
 * picture across the box, its name, what it is and who made it, its line,
 * and at the foot A's hint and its size or its state. Laid out by rules:
 * the picture gives up height first. `op`: how far a change of the cursor
 * has come. */
static void front_box(app *a, const stm_app *ap, SDL_Rect box, float op)
{
	static ds_flex L;
	SDL_Renderer *r = a->r;
	TTF_Font *ft = ui_font(UI_F_TITLE), *fg = page_font(PAGE_GAME_TITLE), *fs = page_font(PAGE_ACTION);
	const char *name = app_name(ap), *line = ap->rec ? ap->rec->line : "";
	char kind[2][LB_LINE], lines[3][LB_LINE], both[ZYPACK_TEXT(ZYPACK_WHAT_CHARS) + ZYPACK_TEXT(ZYPACK_BY_CHARS) + 8];
	int nkind = 1, nlines, i;
	SDL_Rect pic, nm, kd, ln, ft_r;
	stm_stage g;

	/* "Puzzle game · kaori" on one line; on two where it is wider than
	 * the box, what it is and then who made it */
	snprintf(both, sizeof both, "%s%s%s", app_what(ap), app_what(ap)[0] && app_by(ap)[0] ? " \xc2\xb7 " : "", app_by(ap));
	if (ui_text_width(fs, both) <= box.w || !app_what(ap)[0] || !app_by(ap)[0]) {
		ui_fit_text(fs, both, kind[0], LB_LINE, box.w);
	} else {
		ui_fit_text(fs, app_what(ap), kind[0], LB_LINE, box.w);
		ui_fit_text(fs, app_by(ap), kind[1], LB_LINE, box.w);
		nkind = 2;
	}
	nlines = *line ? ui_fill_lines(fs, line, box.w, 3, lines) : 0;
	if (nlines < 0) nlines = 0;
	{
		const int root = ds_flex_begin(&L, box.w, box.h, &(ds_box){ .dir = DS_COL });
		/* A picture is 4:3: whole where the box has the room, never over
		 * store-pic-h on a box as low as the 4:3 canvas's */
		const int want = box.h > GL_ROWS * GL_ROW_H ? box.w * 3 / 4 : DS_STORE_PIC_H;
		const int p = ds_flex_add(&L, root, &(ds_box){ .h = want, .shrink = 1, .min_h = DS_STORE_PIC_MIN });
		int n, k, l, f;

		ds_flex_add(&L, root, &(ds_box){ .h = DS_GRID * 2 });
		n = ds_flex_add(&L, root, &(ds_box){ .h = DS_LINE_TITLE });
		k = ds_flex_add(&L, root, &(ds_box){ .h = nkind * DS_LINE_SUPPORT });
		ds_flex_add(&L, root, &(ds_box){ .h = DS_RELATED });
		l = ds_flex_add(&L, root, &(ds_box){ .h = nlines * DS_LINE_SUPPORT });
		/* The words keep foot-gap over A's hint, as content keeps it over
		 * the keys: the picture gives up that much, never the gap. (Two
		 * lines of an app's line stood 4 units over the hint on the 4:3
		 * canvas, where the picture had taken all the room it could.) */
		ds_flex_add(&L, root, &(ds_box){ .h = DS_FOOT_GAP, .grow = 1 });
		f = ds_flex_add(&L, root, &(ds_box){ .h = DS_HINT_GLYPH_FOCUS });
		ds_flex_solve(&L);
		pic = ds_flex_rect(&L, p);
		nm = ds_flex_rect(&L, n);
		kd = ds_flex_rect(&L, k);
		ln = ds_flex_rect(&L, l);
		ft_r = ds_flex_rect(&L, f);
	}
	pic.x += box.x; pic.y += box.y;
	nm.x += box.x; nm.y += box.y;
	kd.x += box.x; kd.y += box.y;
	ln.x += box.x; ln.y += box.y;
	ft_r.x += box.x; ft_r.y += box.y;

	/* The picture on the focus's lift; until it is there, and for an app
	 * with none, a plate with its icon in the middle */
	{
		SDL_Texture *t = store_shot(a, ap, 1, pic.w, pic.h);

		ui_lift_focus(r, &pic, false, 1);
		if (t) {
			SDL_SetTextureAlphaMod(t, (Uint8)(255 * (0.3f + 0.7f * op)));
			SDL_RenderCopy(r, t, NULL, &pic);
			SDL_SetTextureAlphaMod(t, 255);
		} else {
			int side = DS_STORE_PLATE_ICON < pic.h - DS_GRID * 2 ? DS_STORE_PLATE_ICON : pic.h - DS_GRID * 2;

			store_plate(r, pic, DS_RADIUS_CARD);
			store_icon_draw(a, ap, (SDL_Rect){ pic.x + (pic.w - side) / 2, pic.y + (pic.h - side) / 2, side, side });
		}
	}
	/* Its name in title; in game-title where title is wider than the box;
	 * a name wider still slides, as a game's does */
	{
		TTF_Font *f = ui_text_width(ft, name) <= nm.w ? ft : fg;
		const int cy = nm.y + nm.h / 2;

		if (ui_text_width(f, name) > nm.w) {
			ui_text_marquee(r, f, name, nm.x, ui_cap_y(f, cy), nm.w, title_phase(a), UI_TEXT);
			redraw_now();
		} else {
			ui_text(r, f, name, nm.x, ui_cap_y(f, cy), -1, ui_fade(UI_TEXT, 0.3f + 0.7f * op));
		}
	}
	for (i = 0; i < nkind; i++)
		ui_text(r, fs, kind[i], kd.x, ui_cap_y(fs, kd.y + i * DS_LINE_SUPPORT + DS_LINE_SUPPORT / 2), -1,
		        ui_fade(UI_TEXT_DIM, 0.3f + 0.7f * op));
	for (i = 0; i < nlines; i++)
		ui_text(r, fs, lines[i], ln.x, ui_cap_y(fs, ln.y + i * DS_LINE_SUPPORT + DS_LINE_SUPPORT / 2), -1,
		        ui_fade(UI_TEXT_SOFT, 0.3f + 0.7f * op));
	/* A's hint at the left; at the right its size, On the shelf, or its
	 * state in the state's color */
	{
		const int cy = ft_r.y + ft_r.h / 2;
		char buf[24];
		SDL_Color c = UI_TEXT_DIM;
		const char *word;

		store_stage(ap, &g);
		word = state_word(ap, &g, buf, sizeof buf, &c);
		if (!word) {
			c = UI_TEXT_DIM;
			if (ap->inst) word = T(S_STORE_ON_SHELF);
			else if (ap->rec) { store_size((unsigned long long)ap->rec->size, buf, sizeof buf); word = buf; }
		}
		/* A opens the app's page. The word Details is X's, everywhere, and
		 * X is named with the keys at the page's foot. */
		page_hint(r, "A", T(S_GAMES_OPEN), ft_r.x, cy, true, false);
		if (word) ui_text_tabular(r, fs, word, ft_r.x + ft_r.w, ui_cap_y(fs, cy), 1, c);
	}
}

/* A state with no list to show, said in full in the page's middle, as
 * Nothing installed yet is: its picture (src/store_pic.h), under it its
 * sentence balanced in menu, and under that in meta what this handheld can
 * do. The picture stands over the words and the whole is one piece in the
 * middle, as Zyper stands over the line of a resume that loads (DESIGN.md
 * 11.73) and of a battery too low to start (11.24). */
static void front_say(app *a, store_pic pic, const char *text, const char *more, bool soft, unsigned t)
{
	SDL_Renderer *r = a->r;
	TTF_Font *fm = ui_font(UI_F_MENU), *fs = ui_font(UI_F_META);
	const shelf_frame sf = games_frame();
	const int w = sf.sys.w, cx = ZYPEROS_SCREEN_W / 2, art = store_pic_height(pic);
	unsigned next;
	char lines[4][LB_LINE], sub[3][LB_LINE];
	int n = ui_balance_lines(fm, text, w, 4, lines), m = more && *more ? ui_balance_lines(fs, more, w, 3, sub) : 0;
	int h, y, i;

	if (n < 0) n = 0;
	if (m < 0) m = 0;
	h = (art ? art + DS_SECTION : 0) + n * DS_LINE_MENU + (m ? DS_SECTION + m * DS_LINE_META : 0);
	y = sf.sys.y + sf.sys.h + (sf.keys.y - (sf.sys.y + sf.sys.h) - h) / 2;
	if (art) {
		store_pic_draw(a, pic, cx, y, t);
		if (store_pic_moves(pic, t, &next)) redraw_at(plat_now_ms() + next);
		y += art + DS_SECTION;
	}
	if (n > 1) ui_fit_drawn(text);     /* drawn in lines, said whole to the host's check */
	for (i = 0; i < n; i++)
		ui_text(r, fm, lines[i], cx, ui_cap_y(fm, y + i * DS_LINE_MENU + DS_LINE_MENU / 2), 0, soft ? UI_TEXT_SOFT : UI_TEXT);
	y += n * DS_LINE_MENU + DS_SECTION;
	if (m > 1) ui_fit_drawn(more);
	for (i = 0; i < m; i++)
		ui_text(r, fs, sub[i], cx, ui_cap_y(fs, y + i * DS_LINE_META + DS_LINE_META / 2), 0, UI_TEXT_DIM);
}

static const char *connect_words(void)
{
	return plat_profile()->wifi == DEV_WIFI_BUILTIN ? T(S_DOWNLOADS_NO_NET_BUILTIN) : T(S_DOWNLOADS_NO_NET_ADAPTER);
}

/* Whether X has Details for `ap`, as on its page: an app that is on the card
 * and is not being changed. `open`: its panel has Open too, since A on its
 * page is Update and the version on the card still opens. */
static bool front_details(const stm_app *ap, bool *open)
{
	stm_stage g;

	if (!ap || !ap->inst) return false;
	store_stage(ap, &g);
	if (open) *open = ap->kind == STM_UPDATE && g.act == STM_ACT_UPDATE;
	return g.act < STM_ACT_BUSY;
}

static void front_draw(app *a, unsigned now)
{
	SDL_Renderer *r = a->r;
	const shelf_frame sf = games_frame();
	const gl_boxes b = gl_boxes_for(sf.sys, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H);
	const int cy = sf.sys.y + sf.sys.h / 2, t = F.tabs.at, n = S.set.ntab[t];
	const front_state state = front_state_of();
	TTF_Font *fs = page_font(PAGE_ACTION);
	const float p = ds_tabs_p(&F.tabs, now);
	key_hint foot[3];
	int nf = 0;
	unsigned say_t;

	/* A state's picture counts its time from the pass the state came up */
	if (F.said != (int)state || !F.said_at) {
		F.said = (int)state;
		F.said_at = now ? now : 1;
	}
	say_t = now - F.said_at;
	draw_background(a);
	draw_status(a);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	if (p < 1.0f) redraw_now();

	/* The tabs where a shelf has its heading (src/ds/tabs.h), L1 and R1 at
	 * the row's ends and the place at the right, where a shelf counts */
	if (state == SF_LIST) {
		char count[40];
		int names_r = 0, zr = sf.sys.x + sf.sys.w, bar_cx, bw;

		snprintf(count, sizeof count, "%d / %d", n ? F.cur[t] + 1 : 0, n);
		if (n > 0) {
			int cw = ui_text_tabular_width(fs, count);

			ui_text_tabular(r, fs, count, zr, ui_cap_y(fs, cy), 1, UI_TEXT_DIM);
			zr -= cw + DS_SECTION;
		}
		bw = ds_tabs_draw(r, &F.tabs, p, sf.sys.x + (zr - sf.sys.x) / 2, cy, sf.sys.x, zr, names_r, &bar_cx);
		ds_tabs_bar(r, bar_cx, b.list.y - DS_GRID * 2, bw);
	}

	switch (state) {
	case SF_LIST:
		if (n <= 0) {
			if (t == STM_TAB_INSTALLED) front_say(a, STORE_PIC_NONE_INSTALLED, T(S_STORE_NONE_INSTALLED), NULL, true, say_t);
			else front_say(a, STORE_PIC_EMPTY, T(S_STORE_NONE_HERE), NULL, true, say_t);
			break;
		}
		{
			const ds_focus_marks mk = ds_focus_marks_of(DS_FOCUS_COVER);
			const int dx = p < 1.0f ? (int)(F.tabs.dir * DS_TAB_MOVE_IN * (1.0f - p)) : 0;
			const int px = b.list.x - DS_INSET, pw = b.list.w + DS_INSET;
			float top, plate, op;
			int first, i;

			gl_motion_follow(&F.lm, F.cur[t], n, in_held_every(&a->in), now);
			gl_motion_at(&F.lm, now, &top, &plate);
			if (gl_moving(&F.lm, now)) redraw_now();
			SDL_RenderSetClipRect(r, &(SDL_Rect){ 0, b.list.y, b.media.x - DS_GRID * 2, b.rows * GL_ROW_H });
			/* The focus, as Highlight marks a row of the List view */
			if (mk.focus != LOOK_FOCUS_NONE) {
				SDL_Rect pl = { px + dx, b.list.y + (int)lroundf((plate - top) * GL_ROW_H), pw, GL_ROW_H };

				if (mk.focus == LOOK_FOCUS_BORDER)
					ds_focus_ring_in(r, (SDL_FRect){ (float)pl.x, (float)pl.y, (float)pl.w, (float)pl.h }, DS_RADIUS_ROW, 255);
				else if (mk.focus == LOOK_FOCUS_LIFT) {
					ui_lift_focus(r, &pl, false, 1);
					ui_round_rect(r, &pl, DS_RADIUS_ROW, ui_col(theme()->surface, 255));
				} else
					ui_round_rect(r, &pl, DS_RADIUS_ROW, ui_col(theme()->accent, 255));
			}
			first = (int)floorf(top);
			for (i = first; i <= first + b.rows && i < n; i++) {
				if (i < 0) continue;
				front_row(a, &b, front_app(t, i), b.list.y + (int)lroundf((i - top) * GL_ROW_H), dx, p,
				          i == F.cur[t], mk.focus == LOOK_FOCUS_BAR, t == STM_TAB_INSTALLED, now - F.moved_at);
			}
			SDL_RenderSetClipRect(r, NULL);
			if (top > 0.01f)
				ds_more(r, px + pw / 2.0f, b.list.y - 10 - DS_MORE_H / 2.0f, true, UI_TEXT_DIM);
			if (top + b.rows < n - 0.01f)
				ds_more(r, px + pw / 2.0f, b.list.y + b.rows * GL_ROW_H + 10 - DS_MORE_H / 2.0f, false, UI_TEXT_DIM);
			/* The box beside the list changes with the cursor in quick */
			op = F.moved_at ? (float)(now - F.moved_at) / (float)DS_MS_QUICK : 1.0f;
			if (op < 1.0f) redraw_now();
			op = op >= 1.0f ? 1.0f : ds_out(op);
			if (p < 1.0f) op = p;
			front_box(a, front_app(t, F.cur[t]), b.media, op);
		}
		break;
	case SF_LOADING:
		front_say(a, STORE_PIC_LOADING, T(S_STORE_LOADING), NULL, true, say_t);
		break;
	case SF_OFFLINE:
		front_say(a, STORE_PIC_OFFLINE, T(S_STORE_OFFLINE), connect_words(), false, say_t);
		break;
	case SF_NO_STORE:
		front_say(a, STORE_PIC_NO_STORE, T(S_STORE_NO_STORE), NULL, false, say_t);
		break;
	case SF_NEEDS_SYSTEM:
		front_say(a, STORE_PIC_NEEDS_SYSTEM, T(S_STORE_NEEDS_SYSTEM), NULL, false, say_t);
		break;
	case SF_REFUSED:
		front_say(a, STORE_PIC_REFUSED, T(S_STORE_REFUSED), NULL, false, say_t);
		break;
	case SF_FAILED:
		front_say(a, STORE_PIC_FAILED, T(S_STORE_FAILED), NULL, false, say_t);
		break;
	case SF_NONE_YET:
		front_say(a, STORE_PIC_EMPTY, T(S_STORE_NONE_HERE), NULL, false, say_t);
		break;
	case SF_CLOSED:
		front_say(a, STORE_PIC_CLOSED, T(S_APPS_CLOSED), NULL, false, say_t);
		break;
	}

	foot[nf++] = (key_hint){ "B", T(S_GAMES_BACK) };
	if (state == SF_OFFLINE || state == SF_REFUSED || state == SF_FAILED || state == SF_NONE_YET)
		foot[nf++] = (key_hint){ "A", T(S_UPDATE_TRY_AGAIN) };
	/* X is Details, as on every list, where the app has any: on the card */
	if (state == SF_LIST && front_details(front_app(t, F.cur[t]), NULL)) foot[nf++] = (key_hint){ "X", T(S_GAMES_DETAILS) };
	keyhints_draw(r, foot, nf, sf.keys.x, sf.keys.x + sf.keys.w, sf.keys.y + sf.keys.h / 2, KEYHINTS_SPREAD, true, 255);
#ifdef ZYPEROS_DESK
	{
		/* tools/desk's `state`: the tab as the screen, the app under the
		 * cursor; a state with no list by its word */
		static const char *const WORD[] = { "", "loading", "offline", "nostore", "needs-system", "refused", "failed", "none-yet", "closed" };
		const stm_app *ap = state == SF_LIST ? front_app(t, F.cur[t]) : NULL;
		char screen[64];

		snprintf(screen, sizeof screen, "store %s", state == SF_LIST ? tab_name(t) : WORD[state]);
		desk_note_focus(screen, F.cur[t], ap ? app_name(ap) : "");
	}
#endif
}

static void front_under(app *a)
{
	front_draw(a, anim_now());
}

/* The list as Details' backdrop */
static void front_backdrop(app *a, void *ctx, float k)
{
	(void)ctx;
	front_draw(a, anim_now());
	ui_scrim_k(a->r, 0, k);
}

/* X on the app under the cursor: Details over the list, the panel its page's X
 * opens (src/store_page.c). An app that is not on the card has nothing more
 * than its page, which is A's: deny. */
static void front_more(app *a)
{
	const stm_app *ap = front_app(F.tabs.at, F.cur[F.tabs.at]);
	char id[ZYPACK_ID_MAX + 1];
	menu_style st = { .backdrop = front_backdrop };
	apps_more_did did;
	bool open;

	if (!front_details(ap, &open)) {
		uisound_play(DS_SOUND_DENY);
		return;
	}
	snprintf(id, sizeof id, "%s", ap->id);      /* the list is built again under the panel */
	did = apps_more_over(a, id, open, &st);
	if (!a->running) return;
	if (did == APPS_MORE_OPEN) apps_open_id(a, id);
	if (did == APPS_MORE_REMOVED) store_apps_changed(a);
	front_settle();
	gl_reset(&F.lm, F.cur[F.tabs.at], S.set.ntab[F.tabs.at]);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}

static void front_turn(app *a, int dir, unsigned now)
{
	F.tab_set = true;
	/* The four stand as one group, every one in sight, and L1 and R1 go
	 * on round its ends */
	if (!ds_tabs_turn(&F.tabs, dir, now)) {
		F.tabs.from = F.tabs.at;
		F.tabs.at = dir > 0 ? 0 : F.tabs.count - 1;
		F.tabs.dir = dir;
		F.tabs.t0 = now ? now : 1;
	}
	moved_sound(a, dir > 0 ? IN_RIGHT : IN_LEFT);
	gl_reset(&F.lm, F.cur[F.tabs.at], S.set.ntab[F.tabs.at]);
	front_moved(now);
}

static void front_init(void)
{
	memset(&F, 0, sizeof F);
	F.forced = -1;
	F.tabs = (ds_tabs){ 0, 0, 0, 0, STM_TABS, tab_name, true };
	F.art_tab = -1;
}

/* The first tab that has something, where the player has not turned one:
 * once, as the list comes up, so no newer list moves the screen under them */
static void front_first_tab(void)
{
	if (F.tab_set) return;
	for (int t = 0; t < STM_TABS && !F.tab_set; t++)
		if (S.set.ntab[t] > 0) {
			F.tabs.at = F.tabs.from = t;
			F.tab_set = true;
		}
}

/* The front, until B */
static void front_run(app *a)
{
	int waits = 0;
	pace pc;

	store_begin(a);
	front_init();
	pace_init(&pc, plat_now_ms());
	fprintf(stderr, "store: opened%s\n", S.no_store ? ": this system has no zystore" : "");
	/* The kept list at once, and a look for a new one beside it */
	refresh_ask();
	gl_reset(&F.lm, 0, 0);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	while (!want_quit && a->running) {
		unsigned now;
		front_state state;
		int t, n;

		if (store_pump(a)) redraw_now();
		front_settle();
		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); break; }
		{
			const select_end end = page_select(a, NULL);

			if (end == SELECT_RESUME) break;    /* the shelf is wanted (sheet_shelf) */
			if (end || select_waits()) redraw_now();   /* the frame it keeps is drawn now */
		}
		if (!a->running) break;             /* POWER there */
		levels_keys(&a->in, BOOST_HIDE);
		now = anim_now();
		state = front_state_of();
		if (state == SF_LIST) front_first_tab();
		t = F.tabs.at;
		n = S.set.ntab[t];
		if (a->in.pressed[IN_BACK] || a->in.pressed[IN_MENU]) {
			uisound_play(DS_SOUND_BACK);
			break;
		}
		if (state == SF_LIST) {
			const bool up = in_repeat(&a->in, IN_UP), down = !up && in_repeat(&a->in, IN_DOWN);

			if (a->in.pressed[IN_L1]) front_turn(a, -1, now);
			else if (a->in.pressed[IN_R1]) front_turn(a, +1, now);
			else if (n > 0 && (up || down)) {
				int to = list_step_heard(a, up ? IN_UP : IN_DOWN, n, F.cur[t]);

				if (to != F.cur[t]) {
					F.cur[t] = to;
					front_moved(now);
				}
			} else if (a->in.pressed[IN_X]) {
				front_more(a);
				if (!a->running) break;
				redraw_now();
				continue;
			} else if (a->in.pressed[IN_ACCEPT] && n > 0) {
				/* A "Open": the app's page */
				char id[ZYPACK_ID_MAX + 1];

				uisound_play(DS_SOUND_ACCEPT);
				snprintf(id, sizeof id, "%s", front_app(t, F.cur[t])->id);
				store_page_under(front_under);
				store_page_run(a, id, false);
				if (!a->running) break;
				/* MENU on the page closes the store too: one press out,
				 * as MENU is on the store's own list */
				if (store_page_left_by_menu()) break;
				/* the page may have removed it, or installed it */
				front_settle();
				gl_reset(&F.lm, F.cur[F.tabs.at], S.set.ntab[F.tabs.at]);
				plat_input_flush();
				memset(&a->in, 0, sizeof a->in);
				redraw_now();
				continue;
			} else if (a->in.pressed[IN_ACCEPT] || a->in.pressed[IN_Y]) {
				uisound_play(DS_SOUND_DENY);
			}
			front_art();
		} else if (a->in.pressed[IN_ACCEPT]) {
			if (state == SF_OFFLINE || state == SF_REFUSED || state == SF_FAILED || state == SF_NONE_YET) {
				uisound_play(DS_SOUND_ACCEPT);
				S.refreshed = STM_ST_NONE;
				refresh_ask();
			} else {
				uisound_play(DS_SOUND_DENY);
			}
		} else if (a->in.pressed[IN_X] || a->in.pressed[IN_Y] || a->in.pressed[IN_L1] || a->in.pressed[IN_R1]) {
			/* No list: these have nothing to act on, and say so */
			uisound_play(DS_SOUND_DENY);
		}

		tick_tint(a);
		tick_theme(a);
		/* the state as it is now: A on Try Again changed it above */
		if (!store_draws(a, &pc, pace_int(store_key(), (int)front_state_of()))) continue;
		front_draw(a, now);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(16);
	}
	for (int i = 0; i < S.set.ninst; i++) waits += S.set.inst[i].state == APPSTATE_UPDATE;
	stq_store_left(waits > 0);
	store_end(a);
	fprintf(stderr, "store: closed\n");
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}

/* The page of a handheld that starts no apps yet, until B or MENU. The
 * store is not begun for it: no list is read or asked for, no zystore is
 * started, and nothing on it opens anything. */
static void store_closed_run(app *a)
{
	pace pc;

	front_init();
	pace_init(&pc, plat_now_ms());
	F.forced = SF_CLOSED;
	fprintf(stderr, "apps: the page that says this handheld starts none yet\n");
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	while (!want_quit && a->running) {
		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); break; }
		{
			const select_end end = page_select(a, NULL);

			if (end == SELECT_RESUME) break;    /* the shelf is wanted (sheet_shelf) */
			if (end || select_waits()) redraw_now();   /* the frame it keeps is drawn now */
		}
		if (!a->running) break;             /* POWER there */
		levels_keys(&a->in, BOOST_HIDE);
		if (a->in.pressed[IN_BACK] || a->in.pressed[IN_MENU]) {
			uisound_play(DS_SOUND_BACK);
			break;
		}
		if (a->in.pressed[IN_ACCEPT] || a->in.pressed[IN_X] || a->in.pressed[IN_Y] ||
		    a->in.pressed[IN_L1] || a->in.pressed[IN_R1])
			uisound_play(DS_SOUND_DENY);
		tick_tint(a);
		tick_theme(a);
		if (!store_draws(a, &pc, 0)) continue;
		front_draw(a, anim_now());
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(16);
	}
	F.forced = -1;
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}

void store_open(app *a)
{
	if (apps_closed()) store_closed_run(a);
	else if (apps_store_has()) front_run(a);
}

/* ---- from the Apps shelf ---------------------------------------------------------- */

bool store_has_page(const app_item *it)
{
	return it && apps_store_has() && !it->from_card && !it->broken;
}

void store_page_open(app *a, const char *id, bool update)
{
	bool there;

	if (!apps_store_has()) return;
	uisound_play(DS_SOUND_ACCEPT);
	store_begin(a);
	/* An app that is not on the card is in the kept list alone, which the
	 * thread is still reading */
	if (stm_set_find(&S.set, id) < 0) store_list_reload(a, draw_shelf);
	there = stm_set_find(&S.set, id) >= 0;
	if (there) {
		store_page_under(draw_shelf);
		store_page_run(a, id, update);
	}
	store_end(a);
	/* No list kept yet, or one without it: the front looks for a new one,
	 * and says what it lacks (no Wi-Fi, no answer) */
	if (!there && a->running) front_run(a);
}

void store_app_open(app *a, const char *id)
{
	const app_item *it = NULL;
	int i, n = apps_items(&it);

	for (i = 0; i < n; i++)
		if (!strcmp(it[i].id, id)) {
			apps_open_id(a, id);
			return;
		}
	store_page_open(a, id, false);
}

/* Stopped App's words for `it` (11.105): "ZyperOS stopped Moss Quest.", the
 * catalog's own reason, then what the player can do. True when the list has
 * a version past the stop: its Update gets that one. */
static bool stopped_text(const app_item *it, char *q, size_t n)
{
	char first[512], rest[256];
	int at = stm_set_find(&S.set, it->id);
	const stm_app *ap = at >= 0 ? &S.set.app[at] : NULL;
	bool safe = ap && ap->kind == STM_STOPPED && ap->safe;

	snprintf(first, sizeof first, T(S_STORE_STOPPED_ASK), it->name);
	if (it->state_text[0]) {
		char both[sizeof first];

		snprintf(both, sizeof both, T(S_PANEL_JOIN), first, it->state_text);
		snprintf(first, sizeof first, "%s", both);
	}
	if (safe) snprintf(rest, sizeof rest, T(S_STORE_STOPPED_SAFE), ap->rec->version);
	else snprintf(rest, sizeof rest, "%s", T(S_STORE_NO_SAFE_VERSION));
	snprintf(q, n, T(S_PANEL_JOIN), first, rest);
	return safe;
}

void store_stopped_preview(app *a, const app_item *it)
{
	char q[1024];
	bool safe;

	app_item kept;

	if (!it) return;
	kept = *it;        /* the shelf's own may be read again while the list is read */
	stq_shot_mode();
	store_begin(a);
	for (int i = 0; i < 8; i++) store_pump(a);
	safe = stopped_text(&kept, q, sizeof q);
	{
		/* each sentence said drawn, for the host's check of what a shot shows */
		char one[512];

		snprintf(one, sizeof one, T(S_STORE_STOPPED_ASK), kept.name);
		ui_fit_drawn(one);
		ui_fit_drawn(T(safe ? S_STORE_STOPPED_SAFE : S_STORE_NO_SAFE_VERSION));
	}
	draw_shelf(a);
	ui_scrim(a->r, 0);
	confirm_preview(a, safe ? CQ_APP_STOPPED : CQ_APP_STOPPED_NONE, q);
}

bool store_stopped_ask(app *a, const app_item *it)
{
	char q[1024], id[ZYPACK_ID_MAX + 1];
	app_item kept;
	bool safe;
	int answer;

	if (!it || it->state != APPSTATE_STOPPED || !apps_store_has()) return false;
	kept = *it;        /* the shelf's own may be read again under the question */
	snprintf(id, sizeof id, "%s", it->id);
	/* Whether the list has a version past the stop: the kept list, read on
	 * the store's thread as ever. The shelf goes on being drawn until it
	 * is in, a frame or two; a card that does not answer in 2 s has no
	 * list to offer a version from. */
	store_begin(a);
	for (unsigned t0 = plat_now_ms(); !S.list_read && plat_now_ms() - t0 < 2000 && a->running;) {
		store_pump(a);
		plat_input_poll(&a->in);
		levels_keys(&a->in, BOOST_HIDE);
		if (a->in.quit_requested) a->running = false;
		draw_shelf(a);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	store_pump(a);
	safe = stopped_text(&kept, q, sizeof q);
	uisound_play(DS_SOUND_DENY);
	answer = confirm_ask_ex(a, safe ? CQ_APP_STOPPED : CQ_APP_STOPPED_NONE, q, NULL, NULL, NULL);
	if (answer == CQ_RIGHT && a->running) {
		if (safe) {
			store_page_under(draw_shelf);
			store_page_run(a, id, true);
		} else if (apps_remove_ask(a, id)) {
			refresh_apps_shelf(a);
		}
	}
	store_end(a);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return true;
}

/* ---- host shots --------------------------------------------------------------------- */

/* Everything a shot's card holds read now: the list, the pictures (made on
 * the frame in a shot), each as many passes as its textures take */
static void settle(app *a)
{
	for (int i = 0; i < 64; i++) store_pump(a);
}

void store_front_preview(app *a, const char *word, int at)
{
	static const char *const TAB[STM_TABS] = { "games", "apps", "tools", "installed" };
	static const char *const STATE[] = { "", "loading", "offline", "nostore", "needs-system", "refused", "failed", "none-yet", "closed" };
	const unsigned now = anim_now();

	stq_shot_mode();
	if (!S.opens) {
		store_begin(a);
		front_init();
	}
	settle(a);
	for (int t = 0; t < STM_TABS; t++)
		if (word && !strcmp(word, TAB[t])) F.tabs.at = F.tabs.from = t;
	for (int s = 1; s < (int)(sizeof STATE / sizeof STATE[0]); s++)
		if (word && !strcmp(word, STATE[s])) F.forced = s;
	F.cur[F.tabs.at] = at;
	F.cur_id[F.tabs.at][0] = '\0';
	front_settle();
	gl_reset(&F.lm, F.cur[F.tabs.at], S.set.ntab[F.tabs.at]);
	F.moved_at = 0;
	/* twice: the first pass asks for the pictures it draws, the second has them */
	front_draw(a, now);
	settle(a);
	/* A state, and a tab with nothing: `at` milliseconds into what moves
	 * on its picture, where a list has its cursor's row */
	if (F.forced >= 0 || S.set.ntab[F.tabs.at] <= 0) F.said_at = now - (unsigned)at;
	front_draw(a, now);
}
