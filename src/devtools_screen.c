/* SPDX-License-Identifier: GPL-3.0-only */
/* MENU > About > Developer Tools: src/devtools_screen.h, its rules
 * src/devtools.h, DESIGN.md 11.77.
 *
 * Its first screen is a menu with tabs, one a group, as MENU's are: the
 * group's pages as rows, each with a line that says what it holds. A page is
 * a panel of its own, as wide as a panel gets, its heading the page's name
 * and the group's count beside it, and under the heading the page's body
 * (src/devtools_page.h: each page in a file of its own): its readout, its
 * rows of 37-unit words, 48 units a row, so a 640 x 480
 * screen shows a page at a glance, and its keys at the foot. This file is
 * the shell: the list, the heading and its count, L1/R1 through the group,
 * Y's snapshot, B, MENU, POWER and the redraw clock. English only, as the
 * kits' Hardware Check is (src/device/brick_kit.c): no string here is in
 * res/strings. */
#include "devtools_screen.h"

#include "devmode.h"        /* DEVMODE_KEYS_DIR: the card's Developer folder */
#include "devtools_page.h"
#include "keyhints_draw.h"
#include "levels.h"
#include "menu_panel.h"
#include "pace.h"
#include "panel.h"
#include "uisound.h"
#include "zyperdraw.h"      /* idle_due */

#include <SDL.h>
#include <SDL_image.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Each page's file, by its dt_page (src/devtools.h) */
static const dt_page_ops *const OPS[DT_PAGES] = {
	[DT_BUTTONS] = &devtools_buttons_ops,
	[DT_GPIO]    = &devtools_gpio_ops,
};

static struct {
	dt_group  groups[DT_GROUPS];
	int       ngroups;
	menu_tabs tabs;
	int       list_sel[DT_GROUPS];
	/* the group's pages, and the one open */
	dt_page   pages[DT_PAGES];
	int       npages, at;
	unsigned  now;
	bool      shot;
	/* the snapshot's line, for a moment */
	char      saved[200];
	unsigned  saved_at;
	bool      writing;
} g_dt;

static dt_page page_on(void) { return g_dt.pages[g_dt.at]; }

static const dt_page_ops *ops(void) { return OPS[page_on()]; }

/* ---- what the pages draw with (devtools_page.h) --------------------------------- */

unsigned dt_now(void) { return g_dt.now; }
void dt_set_now(unsigned now) { g_dt.now = now; }
bool dt_shooting(void) { return g_dt.shot; }

SDL_Color dt_col(ds_rgb c) { return ui_col(c, 255); }

bool dt_fits(TTF_Font *f, const char *s, int room)
{
	if (ui_text_width(f, s) <= room) return true;
	fprintf(stderr, "devtools: cut: %s\n", s);
	return false;
}

void dt_row_draw(app *a, int x, int y, int w, const dt_row *row, bool sel)
{
	TTF_Font *f = ui_font(UI_F_META);
	const ds_theme *t = theme();
	const int mid = y + DT_ROW_H / 2;
	SDL_Color lc = dt_col(row->dim ? t->text_dim : t->text_soft), vc = dt_col(row->dim ? t->text_dim : t->text);
	int vw = 0;

	if (sel) {
		ui_round_rect(a->r, &(SDL_Rect){ x, y, w, DT_ROW_H }, DS_RADIUS_ROW, dt_col(t->accent));
		lc = vc = dt_col(t->on_accent);
	}
	if (row->v && *row->v) {
		vw = ui_text_tabular_width(f, row->v);
		ui_text_tabular(a->r, f, row->v, x + w - DT_ROW_IN, ui_cap_y(f, mid), 1, vc);
	}
	if (row->l && *row->l) {
		/* never under the value: a label that runs long is shortened with
		 * the ellipsis rule (ui_fit_text), and the shots say so (dt_fits) */
		const int room = w - 2 * DT_ROW_IN - (vw ? vw + DT_ROW_IN : 0);
		char fit[160];

		dt_fits(f, row->l, room);
		ui_fit_text(f, row->l, fit, sizeof fit, room);
		ui_text(a->r, f, fit, x + DT_ROW_IN, ui_cap_y(f, mid), -1, lc);
	}
}

void dt_line_draw(app *a, int x, int y, const char *s, ds_rgb c, int anchor)
{
	ui_text(a->r, ui_font(UI_F_META), s, x, ui_line_y(UI_F_META, y), anchor, dt_col(c));
}

void dt_foot(app *a, const SDL_Rect *r, const key_hint *h, int n)
{
	keyhints_draw(a->r, h, n, r->x, r->x + r->w, r->y + r->h - KEYHINTS_ROW / 2,
	              KEYHINTS_CENTER, true, 255);
}

int dt_content_bottom(const SDL_Rect *r)
{
	return r->y + r->h - KEYHINTS_ROW - 2 * DS_GRID;
}

/* ---- a page ---------------------------------------------------------------------- */

/* The height of a page's body: what a panel with no rows has under its
 * heading (menu_draw_caption's), less the pad under the body */
static int body_h(void)
{
	const int pad = menu_pad();

	return MENU_AVAIL_H - (ui_font_line(UI_F_LABEL) + pad + pad / 2) - pad;
}

/* The body: the page's, and the snapshot's line over its foot a moment */
static void body(app *a, const SDL_Rect *r)
{
	ops()->body(a, r);
	if (g_dt.saved[0] && g_dt.now - g_dt.saved_at < DS_MS_HOLD_LONG) {
		TTF_Font *f = ui_font(UI_F_META);
		const int y = dt_content_bottom(r) - DT_ROW_H;
		const int w = ui_text_width(f, g_dt.saved) + 2 * DT_ROW_IN;
		SDL_Rect q = { r->x + (r->w - w) / 2, y, w, DT_ROW_H };

		ui_round_rect(a->r, &q, DS_RADIUS_ROW, dt_col(theme()->raised));
		ui_text(a->r, f, g_dt.saved, q.x + DT_ROW_IN, ui_cap_y(f, y + DT_ROW_H / 2), -1, dt_col(theme()->text));
	}
}

void dt_page_draw(app *a)
{
	char count[16];

	snprintf(count, sizeof count, "%d / %d", g_dt.at + 1, g_dt.npages);
	g_menu_header = body;
	g_menu_header_h = body_h();
	menu_draw_caption(a, devtools_page_name(page_on()), NULL, 0, -1, menu_most_w(), MENU_ZYPEROS, NULL,
	                  false, 0, count);
	g_menu_header = NULL;
	g_menu_header_h = 0;
}

static void page_enter(void)
{
	g_dt.saved[0] = 0;
	ops()->enter();
}

/* ---- the snapshot (Y) ------------------------------------------------------------ */

static char g_snap_png[600];

static int mkdir_p(const char *dir)
{
	return mkdir(dir, 0755) == 0 || errno == EEXIST ? 0 : -1;
}

/* The page's values as text: the handheld, the version, then the page's */
static void snap_text(FILE *f)
{
	fprintf(f, "%s, Developer Tools: %s\n", plat_profile()->name, devtools_page_name(page_on()));
	fprintf(f, "ZyperOS %s\n\n", ZYPEROS_VERSION);
	ops()->snap(f);
}

static int snap_write(void *arg)
{
	SDL_Surface *s = arg;
	char tmp[620];

	snprintf(tmp, sizeof tmp, "%s.part", g_snap_png);
	if (IMG_SavePNG(s, tmp) == 0 && rename(tmp, g_snap_png) == 0) {
		fprintf(stderr, "devtools: snapshot %s\n", g_snap_png);
	} else {
		fprintf(stderr, "devtools: %s not written: %s\n", g_snap_png, SDL_GetError());
		unlink(tmp);
	}
	SDL_FreeSurface(s);
	g_dt.writing = false;
	return 0;
}

/* The frame, read back as it was presented, written beside the text off the
 * frame's thread, as the Screenshot hotkey's is (src/menukeys_screen.c) */
static void snap_grabbed(SDL_Surface *frame)
{
	SDL_Thread *th;

	if (!frame) {
		g_dt.writing = false;
		return;
	}
	if (!(th = SDL_CreateThread(snap_write, "devtools-snap", frame))) snap_write(frame);
	else SDL_DetachThread(th);
}

/* Y: the text now, its picture the next frame, in the card's Developer
 * folder, "<page>-<yyyymmdd>-<hhmmss>" */
static void snapshot(void)
{
	char dir[512], txt[600], when[32], stem[80];
	time_t now = time(NULL);
	struct tm tm;
	FILE *f;

	if (g_dt.writing) return;
	localtime_r(&now, &tm);
	strftime(when, sizeof when, "%Y%m%d-%H%M%S", &tm);
	snprintf(stem, sizeof stem, "%s-%s", devtools_page_id(page_on()), when);
	snprintf(dir, sizeof dir, "%s/%s", P_CARD, DEVMODE_KEYS_DIR);
	snprintf(txt, sizeof txt, "%s/%s.txt", dir, stem);
	if (mkdir_p(dir) || !(f = fopen(txt, "w"))) {
		fprintf(stderr, "devtools: no snapshot: %s not writable\n", dir);
		uisound_play(DS_SOUND_DENY);
		return;
	}
	snap_text(f);
	if (fclose(f) != 0) {
		uisound_play(DS_SOUND_DENY);
		return;
	}
	fprintf(stderr, "devtools: snapshot %s\n", txt);
	snprintf(g_snap_png, sizeof g_snap_png, "%s/%s.png", dir, stem);
	g_dt.writing = true;
	plat_grab_next(snap_grabbed);
	redraw_now();
	snprintf(g_dt.saved, sizeof g_dt.saved, "Saved %s/%s", DEVMODE_KEYS_DIR, stem);
	g_dt.saved_at = plat_now_ms();
	uisound_play(DS_SOUND_SHUTTER);
}

/* ---- the pages' loop -------------------------------------------------------------- */

static void page_turn(app *a, int dir)
{
	ops()->leave();
	g_dt.at = (g_dt.at + dir + g_dt.npages) % g_dt.npages;
	page_enter();
	moved_sound(a, dir > 0 ? IN_R1 : IN_L1);
}

/* The pages of the group, from page `at`, until B; the page it was left on */
static int pages_run(app *a, dt_group grp, int at)
{
	int lv = panel_open();
	bool power = false;
	pace pc;
	float k;

	g_dt.npages = devtools_group_pages(grp, g_dt.pages);
	g_dt.at = at < g_dt.npages ? at : 0;
	page_enter();
	pace_init(&pc, plat_now_ms());
	while (!want_quit && a->running) {
		const unsigned now = plat_now_ms();
		unsigned key;
		bool busy;
		int b;

		g_dt.now = now;
		plat_input_poll(&a->in);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) {
			power = true;
			break;
		}
		/* B closes what the page has open first (a line's facts); MENU
		 * leaves from anywhere */
		if (a->in.pressed[IN_BACK] && !a->in.pressed[IN_MENU] && ops()->back(a)) {
			plat_input_flush();
			memset(&a->in, 0, sizeof a->in);
		} else if (menu_leaving(a)) {
			break;
		}
		levels_keys(&a->in, BOOST_HIDE);
		if (a->in.pressed[IN_L1] || a->in.pressed[IN_R1]) {
			if (g_dt.npages > 1) page_turn(a, a->in.pressed[IN_R1] ? 1 : -1);
			else uisound_play(DS_SOUND_EDGE);
		}
		if (a->in.pressed[IN_Y]) snapshot();
		ops()->keys(a);
		if (ops()->wants_run()) {
			if (ops()->run(a, lv)) {
				power = true;
				break;
			}
			if (!a->running || want_quit) break;
			pace_init(&pc, plat_now_ms());
			continue;
		}
		key = ops()->tick(now);
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		busy = pace_busy(a);
		for (b = 0; b < IN_COUNT && !busy; b++) busy = a->in.held[b];
		key = pace_int(pace_int(key, (int)page_on()), g_dt.saved[0]);
		if (g_dt.saved[0] && now - g_dt.saved_at <= DS_MS_HOLD_LONG) redraw_at(g_dt.saved_at + DS_MS_HOLD_LONG + 1);
		if (!pace_due(&pc, key, now, g_redraw_at, busy)) {
			plat_input_wait(pace_rest(&pc, now, g_redraw_at, DS_MS_DEV_READ));
			continue;
		}
		g_redraw_at = REDRAW_NEVER;
		pace_drawn(&pc, key, now);
		draw_shelf(a);
		ui_scrim_k(a->r, 0, k);
		dt_page_draw(a);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	ops()->leave();
	if (power) {
		power_off(a);
		return g_dt.at;
	}
	panel_close(a, lv, false);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
	return g_dt.at;
}

/* ---- the groups' list ----------------------------------------------------------------- */

static const char *tab_name(int i) { return devtools_group_name(g_dt.groups[i]); }

static dt_group group_on(void) { return g_dt.groups[g_dt.tabs.at]; }

static int list_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	static char lines[DT_PAGES][64];
	dt_page pages[DT_PAGES];
	int n = devtools_group_pages(group_on(), pages), i;

	(void)ctx;
	*heading = "Developer Tools";
	for (i = 0; i < n && i < max; i++) {
		OPS[pages[i]]->line(lines[i], sizeof lines[i]);
		rows[i] = (menu_row){ devtools_page_name(pages[i]), lines[i], true };
	}
	return n;
}

static menu_result list_key(app *a, void *ctx, in_button key, int sel)
{
	(void)ctx;
	if (key == IN_L1 || key == IN_R1) {
		if (g_dt.ngroups < 2) {
			uisound_play(DS_SOUND_EDGE);
			return MENU_STAY;
		}
		g_dt.list_sel[g_dt.tabs.at] = sel;
		tabs_turn(&g_dt.tabs, key == IN_R1 ? +1 : -1);
		menu_cursor_to(g_dt.list_sel[g_dt.tabs.at]);
		moved_sound(a, key);
		redraw_now();
		return MENU_STAY;
	}
	if (key == IN_ACCEPT) {
		g_dt.list_sel[g_dt.tabs.at] = pages_run(a, group_on(), sel);
		menu_cursor_to(g_dt.list_sel[g_dt.tabs.at]);
	}
	return MENU_STAY;
}

static void tools_init(void)
{
	memset(&g_dt, 0, sizeof g_dt);
	g_dt.ngroups = devtools_groups(g_dt.groups);
	g_dt.tabs = (menu_tabs){ .count = g_dt.ngroups, .name = tab_name };
}

static menu_style list_style(void)
{
	menu_style st;

	memset(&st, 0, sizeof st);
	/* as wide as a page, so a page's name and its line sit on one row */
	st.fixed_w = menu_most_w();
	st.accent = MENU_ZYPEROS;
	st.tabs = &g_dt.tabs;
	return st;
}

void devtools_screen(app *a)
{
	menu_style st;

	tools_init();
	if (!g_dt.ngroups) return;
	fprintf(stderr, "devtools: open\n");
	st = list_style();
	menu_run(a, &st, list_build, list_key, NULL);
}

/* ---- the shots ----------------------------------------------------------------------- */

bool devtools_shot(app *a, const char *what)
{
	bool drawn = false;
	int p, i;

	tools_init();
	g_dt.shot = true;
	if (!strcmp(what, "list")) {
		menu_style st = list_style();
		menu_row rows[DT_PAGES];
		const char *heading;
		int n = list_build(NULL, rows, DT_PAGES, &heading);

		menu_draw_styled(a, &st, heading, rows, n, 0);
		drawn = true;
	}
	/* Each page answers for its own names: its id, and its states */
	for (p = 0; p < DT_PAGES && !drawn; p++) {
		g_dt.npages = devtools_group_pages(devtools_page_group((dt_page)p), g_dt.pages);
		for (i = 0; i < g_dt.npages; i++)
			if (g_dt.pages[i] == (dt_page)p) g_dt.at = i;
		drawn = OPS[p]->shot(a, what);
	}
	g_dt.shot = false;
	return drawn;
}
