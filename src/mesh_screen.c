/* SPDX-License-Identifier: GPL-3.0-only */
/* Private Network's screens (src/mesh_screen.h) */
#include "mesh_screen.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "aout_route.h"
#include "app.h"
#include "confirmq.h"
#include "ds/flex.h"
#include "ds/layout.h"
#include "ds/page.h"
#include "hare.h"
#include "meshseal.h"
#include "taskhold.h"
#include "hotpanel.h"
#include "httpd.h"
#include "i18n.h"
#include "keyboard.h"
#include "levels.h"
#include "link.h"
#include "meshart.h"
#include "meshd.h"
#include "panel.h"
#include "platform.h"
#include "sysmenu_screen.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "usbdrive_screen.h"
#include "wifi.h"
#include "wipe.h"
#include "zyperdraw.h"
#include "device/desk.h"

/* Whose account a service is of, as its maker writes it: a name */
#define ACCOUNT "Nord"

static const char *g_shot_kind;

/* ---- the start and every pass --------------------------------------------- */

/* A network of any kind: Wi-Fi, a cable's, a phone's */
static bool online(void)
{
	return net_internet(NULL) || menu_wifi(NULL, 0) == WIFI_CONNECTED;
}

static void shot_network(const char *kind);

void mesh_start(void)
{
	meshd_init(link_self_name(), plat_system_has);
	httpd_on_close(meshd_note_closed);
	if (g_shot_kind) shot_network(g_shot_kind);
}

void mesh_tick(app *a, bool home)
{
	mesh_facts f = { 0 };

	static unsigned at;
	static uint32_t lan_ip;
	unsigned now = plat_now_ms();

	(void)a;
	/* On the shelf's own pass no game runs, however the last one ended */
	if (home) meshd_game_end();
	if (!battery_now(&f.battery, &f.charging)) f.battery = -1;
	f.network = online();
	/* The network's address once a second: another Wi-Fi is told by it */
	if (meshd_signed_in() && (!at || now - at >= 1000 || !lan_ip)) {
		lan_ip = meshd_lan_ip();
		at = now ? now : 1;
	}
	f.lan_ip = f.network ? lan_ip : 0;
	f.hot = g_heat.hot;
	/* The program reads the card, which the start needs */
	f.starting = !late_work_start_over();
	if (meshd_tick(&f, now)) redraw_now();
}

/* ---- the page ------------------------------------------------------------- */

typedef enum {
	MP_INTRO,   /* signed out: what it is, and A signs in */
	MP_NONET,   /* A there with no network */
	MP_CODE,    /* the code for a phone, waiting for the token */
	MP_WAIT,    /* a token given: joining */
	MP_DONE,    /* on the network, after a sign-in */
	MP_FAILED,
	MP_HOME     /* the network's devices */
} mesh_page_at;

typedef struct {
	app *a;
	const mesh_service *svc;
	mesh_page_at at;
	mesh_run run;
	mesh_status st;
	bool fresh;              /* this sign-in began signed out: Stop ends it */
	mesh_why refused;        /* why the last sign-in came to nothing */
	int sel, first;          /* the device in focus, the first one in view */
	int chosen;              /* the row of the details, -1 for none */
	float from;              /* the focus's glide, from this place */
	unsigned glide_at;
	char url[96], typed[64], pin[8];
	char seal[MESHSEAL_KEY + 1];   /* the code's own key (src/meshseal.h) */
	bool scanned;                  /* its page was heard: only sealed tokens now */
} mesh_view;

/* This handheld is the first of the devices drawn */
static int devices(const mesh_view *v) { return v->st.ndev + 1; }

/* This one's name on the network, or its own until the first join gives it */
static const char *own_name(const mesh_view *v) { return v->st.name[0] ? v->st.name : link_self_name(); }

static bool live(const mesh_view *v)
{
	return v->run == MR_RUN && (v->st.state == MS_UP || v->st.state == MS_KNOWN_ONLY);
}

/* The token ended, and a new sign-in brings the new devices */
static bool again(const mesh_view *v) { return v->run == MR_RUN && v->st.state == MS_KNOWN_ONLY; }

/* When a device was last met, as a value */
static const char *seen_words(const mesh_device *d, char *out, size_t n)
{
	long long ago = (long long)time(NULL) - d->seen;

	if (!d->seen) return T(S_MESH_NOT_SEEN);
	if (ago < 60) return T(S_SYNC_CONFLICT_SAVED_NOW);
	if (ago < 3600) snprintf(out, n, T(S_SYNC_CONFLICT_SAVED_MIN), (int)(ago / 60));
	else if (ago < 86400) snprintf(out, n, T(S_SYNC_CONFLICT_SAVED_HOURS), (int)(ago / 3600));
	else snprintf(out, n, T(S_SYNC_CONFLICT_SAVED_DAYS), (int)(ago / 86400));
	return out;
}

static const char *device_words(const mesh_view *v, int i, char *out, size_t n)
{
	if (!i) return T(S_MESH_THIS_ONE);
	if (!live(v)) return T(S_MESH_UNKNOWN);
	if (v->st.dev[i - 1].online) return T(S_MESH_ONLINE);
	return seen_words(&v->st.dev[i - 1], out, n);
}

static void failed_words(const mesh_view *v, char *out, size_t n)
{
	switch (v->st.why) {
	case MW_FULL:    snprintf(out, n, T(S_MESH_FULL), ACCOUNT); break;
	case MW_TUNNEL:  snprintf(out, n, "%s", T(S_MESH_TUNNEL)); break;
	case MW_OFFLINE:
	case MW_SERVICE: snprintf(out, n, T(S_MESH_SERVICE), ACCOUNT); break;
	default:         snprintf(out, n, "%s", T(S_MESH_ENDED)); break;
	}
}

/* ---- drawing it */

#define TILE_LIFT  (2 * DS_GRID)                  /* between two devices */
#define AWAY_ALPHA 102                            /* a device away: 40% */
#define STEP_DISC  (ui_font_line(UI_F_META) + DS_GRID)
#define CODE_CELL  8
#define DOT_BETWEEN "   \xc2\xb7   "
#define DOT        (3 * DS_GRID / 2)

/* A thing's cell in a tile: each as large as the others look */
static const int TILE_CELL[] = { [MA_HANDHELD] = 7, [MA_LAPTOP] = 6, [MA_PHONE] = 8, [MA_SERVER] = 8 };

/* A tree for the page's body (src/ds/flex.h) */
static int body(ds_flex *F, const ds_page_frame *pf, ds_dir dir, int gap)
{
	return ds_flex_begin(F, ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H,
	                     &(ds_box){ .dir = dir, .gap = gap,
	                                .pad = { pf->body.x, pf->body.y, ZYPEROS_SCREEN_W - pf->body.x - pf->body.w,
	                                         ZYPEROS_SCREEN_H - pf->body.y - pf->body.h } });
}

/* A sentence in the page's middle, the last of its lines (two at most) at
 * `cy`; where the first one is */
static int line_at(const mesh_view *v, const ds_page_frame *pf, const char *s, int cy, SDL_Color c)
{
	TTF_Font *f = ui_font(UI_F_META);
	char lines[2][LB_LINE];
	int i, n = ui_balance_lines(f, s, pf->x1 - pf->x0, 2, lines);

	for (i = n - 1; i >= 0; i--, cy -= ui_font_line(UI_F_META))
		ui_text(v->a->r, f, lines[i], ZYPEROS_SCREEN_W / 2, ui_cap_y(f, cy), 0, c);
	ui_fit_drawn(s);
	return cy + ui_font_line(UI_F_META);
}

/* The heading, its line under it, and three dots going round after that
 * line while the page waits (src/linkpanel.c's) */
static void head(const mesh_view *v, const ds_page_frame *pf, const char *title, const char *sub, bool waits,
                 unsigned now)
{
	static const float A[3] = { 1.0f, 0.6f, 0.3f };
	int i, x;

	ds_page_head(v->a->r, pf, *sub ? DS_HEAD_SUB : DS_HEAD_BALANCED, title, sub, UI_GLYPH_COUNT, now);
	if (!waits) return;
	x = pf->head_x + ui_text_width(ui_font(UI_F_META), sub) + 2 * DS_GRID;
	for (i = 0; i < 3 && x + DOT <= pf->x1; i++, x += DOT + DS_GRID)
		ui_round_rect(v->a->r, &(SDL_Rect){ x, DS_PAGE_SUB_Y - DOT / 2, DOT, DOT }, DOT / 2,
		              ui_col(theme()->accent_ink, (Uint8)(255.0f * A[(i - (int)(now / 300 % 3) + 3) % 3])));
}

static void foot(const mesh_view *v, const ds_page_frame *pf, const char *const *K, const char *const *W, int n)
{
	ds_page_foot(v->a->r, pf, K, W, n, DS_PAGE_FOOT_GAP, DS_PAGE_FOOT_GAP_TIGHT);
}

/* The picture's pages: the network with the ways moving or still, and up to
 * two lines under it */
static void picture(const mesh_view *v, const ds_page_frame *pf, bool moves, const char *l1, bool warn,
                    const char *l2, unsigned now)
{
	int y = pf->line_y;

	meshart_network(v->a->r, &(SDL_Rect){ pf->body.x, pf->body.y, pf->body.w, MESHART_NETWORK_H }, moves, now);
	if (l2) y = line_at(v, pf, l2, y, UI_TEXT_DIM) - ui_font_line(UI_F_META) - DS_GRID;
	if (l1) line_at(v, pf, l1, y, warn ? ui_col(theme()->warning, 255) : UI_TEXT_SOFT);
}

static void code_draw(const mesh_view *v, const ds_page_frame *pf)
{
	SDL_Renderer *r = v->a->r;
	TTF_Font *fm = ui_font(UI_F_META), *fn = ui_face_at(DS_TYPE_SUPPORT, true);
	const int side = hotpanel_code_side(v->url, CODE_CELL), top = pf->body.y, line_h = STEP_DISC;
	const int x = pf->x0 + side + 5 * DS_GRID, tx = x + STEP_DISC + 2 * DS_GRID;
	char text[3][160], lines[3][2][LB_LINE], line[192];
	int n[3], i, k, y, gap = side;

	snprintf(text[0], sizeof text[0], "%s", T(S_MESH_STEP_SCAN));
	snprintf(text[1], sizeof text[1], T(S_MESH_STEP_PASTE), ACCOUNT);
	snprintf(text[2], sizeof text[2], "%s", T(S_MESH_STEP_ON));
	hotpanel_code(r, pf->x0, top, CODE_CELL, v->url);
	/* The steps from the code's top to its foot, the same air between each
	 * two; a line is as tall as its number's disc, so the words' first line
	 * is always level with the number */
	for (i = 0; i < 3; i++) {
		n[i] = ui_balance_lines(fm, text[i], pf->x1 - tx, 2, lines[i]);
		if (n[i] < 1) n[i] = 1;
		if (n[i] > 1) ui_fit_drawn(text[i]);
		gap -= n[i] * line_h;
	}
	gap /= 2;
	for (i = 0, y = top; i < 3; y += n[i] * line_h + gap, i++) {
		snprintf(line, sizeof line, "%d", i + 1);
		ui_round_rect(r, &(SDL_Rect){ x, y, STEP_DISC, STEP_DISC }, STEP_DISC / 2, ui_col(theme()->raised, 255));
		if (fn) ui_text(r, fn, line, x + STEP_DISC / 2, ui_cap_y(fn, y + STEP_DISC / 2), 0, UI_TEXT);
		for (k = 0; k < n[i]; k++)
			ui_text(r, fm, lines[i][k], tx, ui_cap_y(fm, y + k * line_h + STEP_DISC / 2), -1, UI_TEXT_SOFT);
	}
	/* the other way in, from the same left edge */
	snprintf(line, sizeof line, T(S_MESH_COMPUTER), v->typed, v->pin);
	ui_text(r, fm, line, pf->x0, ui_cap_y(fm, top + side + 5 * DS_GRID), -1, UI_TEXT_DIM);
}

/* How many devices the page shows at once */
static int in_view(const ds_page_frame *pf)
{
	return (pf->body.w + TILE_LIFT) / (DS_MESH_TILE_W + TILE_LIFT);
}

/* The names' face, one for every device: **game-title**, or the smaller one
 * that has the longest of them in a tile `w` wide */
static TTF_Font *names_face(const mesh_view *v, int w)
{
	static const int PT[] = { DS_TYPE_GAME_TITLE, DS_TYPE_SUPPORT };
	TTF_Font *f = NULL;
	unsigned k;

	for (k = 0; k < sizeof PT / sizeof PT[0]; k++) {
		TTF_Font *next = ui_face_at(PT[k], true);
		int i, most;

		if (!next) continue;
		f = next;
		most = ui_text_width(f, own_name(v));
		for (i = 0; i < v->st.ndev; i++) {
			const int one = ui_text_width(f, v->st.dev[i].name);

			if (one > most) most = one;
		}
		if (most <= w) break;
	}
	return f ? f : ui_font(UI_F_META);
}

static void devices_draw(const mesh_view *v, const ds_page_frame *pf, unsigned now)
{
	static ds_flex F;
	SDL_Renderer *r = v->a->r;
	TTF_Font *fn, *fs = ui_face_at(DS_TYPE_SUPPORT, false);
	const int room = in_view(pf), n = devices(v), shown = n < room ? n : room;
	const float e = v->glide_at ? (float)(now - v->glide_at) / DS_MS_QUICK : 1.0f;
	int i, root, id[16], dx;
	SDL_Rect place[16], q, s;
	const int first = v->first > n - shown ? n - shown : v->first;
	float at = (float)v->sel;
	char fit[96], line[192];
	const char *cut = NULL, *addr;

	if (e < 1.0f) at = v->from + (at - v->from) * ds_out(e < 0.0f ? 0.0f : e);
	root = body(&F, pf, DS_ROW, TILE_LIFT);
	for (i = 0; i < room && i < 16; i++)
		id[i] = ds_flex_add(&F, root, &(ds_box){ .grow = 1, .h = DS_MESH_TILE_H, .self = DS_A_START });
	ds_flex_solve(&F);
	/* fewer than the page has room for stand in its middle, over their line */
	q = ds_flex_rect(&F, id[0]);
	dx = (room - shown) * (q.w + TILE_LIFT) / 2;
	for (i = 0; i < shown; i++) {
		place[i] = ds_flex_rect(&F, id[i]);
		place[i].x += dx;
		place[i].h = DS_MESH_TILE_H;
	}
	for (i = 0; i < shown; i++)
		ui_round_rect(r, &place[i], DS_RADIUS_CARD, ui_col(theme()->surface, 255));
	/* the focus under the pictures and the words, between two of them as it
	 * goes from one to the next */
	q = place[0];
	fn = names_face(v, q.w - 2 * DS_GRID);
	s = q;
	s.x = q.x + (int)((at - (float)first) * (float)(q.w + TILE_LIFT));
	if (s.x < q.x) s.x = q.x;
	if (s.x > q.x + (shown - 1) * (q.w + TILE_LIFT)) s.x = q.x + (shown - 1) * (q.w + TILE_LIFT);
	ui_round_rect(r, &s, DS_RADIUS_CARD, ui_col(theme()->accent, 255));
	for (i = 0; i < shown; i++) {
		const int d = first + i;
		const bool on = d == v->sel, away = d && (!live(v) || !v->st.dev[d - 1].online);
		const SDL_Color ink = on ? ui_col(theme()->on_accent, 255) : UI_TEXT;
		const meshart_thing t = d ? meshart_of(v->st.dev[d - 1].os) : MA_HANDHELD;
		const char *name = d ? v->st.dev[d - 1].name : own_name(v), *words;
		TTF_Font *f = fn;
		SDL_Rect art;
		int y;

		q = place[i];
		art = (SDL_Rect){ q.x, q.y + DS_GRID, q.w, DS_MESH_ART_H };
		meshart_draw(r, t, &art, TILE_CELL[t], away ? AWAY_ALPHA : 255);
		y = q.y + DS_MESH_ART_H + 2 * DS_GRID + ui_font_line(UI_F_META) / 2;
		/* a name too long for the smallest is whole on the line below */
		ui_fit_text(f, name, fit, sizeof fit, q.w - 2 * DS_GRID);
		if (on && strcmp(fit, name)) cut = name;
		ui_text(r, f, fit, q.x + q.w / 2, ui_cap_y(f, y), 0, ink);
		words = device_words(v, d, line, sizeof line);
		f = fs ? fs : ui_font(UI_F_META);
		ui_fit_text(f, words, fit, sizeof fit, q.w - 2 * DS_GRID);
		ui_text(r, f, fit, q.x + q.w / 2,
		        ui_cap_y(f, y + ui_font_line(UI_F_META) + DS_GRID), 0,
		        on ? ink : UI_TEXT_SOFT);
	}
	/* the address of the one in focus, and where it is among more than the
	 * page shows */
	addr = v->sel ? v->st.dev[v->sel - 1].addr : v->st.addr;
	snprintf(line, sizeof line, "%s%s%s", cut ? cut : "", cut && addr[0] ? DOT_BETWEEN : "", addr);
	if (n > room) snprintf(line + strlen(line), sizeof line - strlen(line), "%s%d/%d", DOT_BETWEEN, v->sel + 1, n);
	line_at(v, pf, line, q.y + DS_MESH_TILE_H + ui_font_line(UI_F_META), UI_TEXT_SOFT);
}

/* The line under Meshnet's heading */
static const char *home_words(const mesh_view *v)
{
	switch (v->run) {
	case MR_OFF:          return T(S_MENU_OFF);
	case MR_NO_NETWORK:   return T(S_MENU_NEEDS_WIFI);
	case MR_CLASH:        return T(S_MESH_VALUE_CLASH);
	case MR_WAIT_BATTERY: return T(S_SYNC_VALUE_BATTERY);
	case MR_WAIT_HEAT:    return T(S_SYNC_VALUE_HOT);
	default:              break;
	}
	if (live(v)) return T(S_SYNC_CONNECTED);
	return T(S_WIFI_CONNECTING);
}

static void view_draw(mesh_view *v, unsigned now)
{
	app *a = v->a;
	const char *name = v->svc->name;
	/* Zyper stops smiling at what went wrong, as on Flash Drive's page */
	const bool bad = v->at == MP_FAILED || (v->refused != MW_NONE && (v->at == MP_INTRO || v->at == MP_CODE));
	ds_page_frame pf = page_top(a, bad ? 0.0f : 1.0f);
	/* One left edge for the page, Zyper's own, and the same at the right:
	 * what stands under him begins where he does */
	const int edge = DS_PAGE_ZYPER_X - DS_PAGE_ZYPER_H / 2;
	char t[128], s[256], s2[256];

	pf.x0 = edge;
	pf.x1 = ZYPEROS_SCREEN_W - edge;
	pf.body.x = pf.x0;
	pf.body.w = pf.x1 - pf.x0;
	pf.body.y += 2 * DS_GRID;
	pf.body.h -= 2 * DS_GRID;
	switch (v->at) {
	case MP_INTRO: {
		const char *K[2] = { "A", "B" }, *W[2] = { T(S_RADL_KEY_SIGN_IN), T(S_DOWNLOADS_KEY_BACK) };

		head(v, &pf, T(S_MESH_INTRO_HEADING), "", false, now);
		snprintf(s, sizeof s, T(S_MESH_INTRO_ACCOUNT), ACCOUNT);
		if (v->refused == MW_REMOVED) snprintf(s, sizeof s, "%s", T(S_MESH_REMOVED));
		else if (v->refused == MW_TOKEN) snprintf(s, sizeof s, T(S_MESH_TOKEN_REFUSED), ACCOUNT);
		picture(v, &pf, true, s, v->refused != MW_NONE, NULL, now);
		foot(v, &pf, K, W, 2);
		break;
	}
	case MP_NONET: {
		const char *K[2] = { "A", "B" }, *W[2] = { T(S_MESH_OPEN_WIFI), T(S_DOWNLOADS_KEY_BACK) };

		head(v, &pf, T(S_MESH_NONET_HEADING), "", false, now);
		picture(v, &pf, false, T(S_MESH_NONET_LINE), false, NULL, now);
		foot(v, &pf, K, W, 2);
		break;
	}
	case MP_CODE: {
		const char *K[2] = { "Y", "B" }, *W[2] = { T(S_MESH_TYPE_IT), T(S_KEYHINT_STOP) };

		snprintf(t, sizeof t, T(S_MESH_SIGN_IN_TO), name);
		snprintf(s, sizeof s, T(S_MESH_TOKEN_REFUSED), ACCOUNT);
		if (v->refused == MW_TOKEN) ds_page_head(a->r, &pf, DS_HEAD_SUB_WARN, t, s, UI_GLYPH_COUNT, now);
		else head(v, &pf, t, T(S_MESH_WAITING), true, now);
		code_draw(v, &pf);
		foot(v, &pf, K, W, 2);
		break;
	}
	case MP_WAIT: {
		const char *K[1] = { "B" }, *W[1] = { T(S_KEYHINT_STOP) };
		const bool trying = v->st.why == MW_OFFLINE || v->st.why == MW_SERVICE, runs = v->run == MR_RUN;

		head(v, &pf, T(S_MESH_JOINING), "", false, now);
		snprintf(s, sizeof s, T(S_MESH_TRYING), ACCOUNT);
		/* what it waits for, in the row's words, and the ways still */
		if (!runs) snprintf(s, sizeof s, "%s", v->run == MR_CLASH ? T(S_MESH_CLASH) : home_words(v));
		picture(v, &pf, runs, trying || !runs ? s : NULL, true, NULL, now);
		foot(v, &pf, K, W, 1);
		break;
	}
	case MP_DONE: {
		const char *K[1] = { "A" }, *W[1] = { T(S_SCRAPER_DONE) };

		head(v, &pf, T(S_MESH_JOINED_HEADING), "", false, now);
		snprintf(s, sizeof s, T(S_MESH_JOINED_NAME), v->st.name);
		snprintf(s2, sizeof s2, T(S_MESH_JOINED_LATE), name);
		picture(v, &pf, true, s, false, s2, now);
		foot(v, &pf, K, W, 1);
		break;
	}
	case MP_FAILED: {
		const char *K[3] = { "A", "X", "B" };
		const char *W[3] = { T(S_UPDATE_TRY_AGAIN), T(S_GAMES_DETAILS), T(S_DOWNLOADS_KEY_BACK) };

		head(v, &pf, T(S_MESH_FAILED_HEADING), "", false, now);
		failed_words(v, s, sizeof s);
		picture(v, &pf, false, s, true, NULL, now);
		foot(v, &pf, K, W, 3);
		break;
	}
	case MP_HOME: {
		/* X opens the same details, and the foot names them once */
		const char *K[2] = { "A", "B" }, *W[2] = { T(S_GAMES_DETAILS), T(S_DOWNLOADS_KEY_BACK) };

		head(v, &pf, name, home_words(v), false, now);
		devices_draw(v, &pf, now);
		if (v->run == MR_CLASH) line_at(v, &pf, T(S_MESH_CLASH), pf.line_y, ui_col(theme()->warning, 255));
		else if (again(v)) line_at(v, &pf, T(S_MESH_AGAIN), pf.line_y, ui_col(theme()->warning, 255));
		foot(v, &pf, K, W, 2);
		break;
	}
	}
}

static void view_base(app *a, void *ctx)
{
	(void)a;
	view_draw(ctx, anim_now());
}

/* ---- a device's details, and this handheld's own with what ends its
 * sign-in. Where the page shows no devices X opens that alone. */

static int card_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	static char seen[64];
	const mesh_view *v = ctx;
	const mesh_device *d = v->sel ? &v->st.dev[v->sel - 1] : NULL;
	int n = 0;

	(void)max;
	*heading = v->at != MP_HOME ? v->svc->name : d ? d->name : own_name(v);
	if (v->at == MP_HOME) rows[n++] = (menu_row){ T(S_ABOUT_ADDRESS), d ? d->addr : v->st.addr, true };
	if (d) {
		rows[n++] = (menu_row){ T(S_MESH_LAST_SEEN),
		                        live(v) && d->online ? T(S_MEDIA_NOW) : seen_words(d, seen, sizeof seen), true };
		return n;
	}
	if (v->at == MP_HOME) {
		rows[n] = again(v) ? (menu_row){ T(S_RADL_KEY_SIGN_IN), NULL, true }
		                   : (menu_row){ meshd_on() ? T(S_KEYHINT_TURN_OFF) : T(S_KEYHINT_TURN_ON), NULL, true };
		n++;
	}
	rows[n++] = (menu_row){ T(S_DOWNLOADS_SIGN_OUT), NULL, true };
	return n;
}

static menu_result card_key(app *a, void *ctx, in_button key, int sel)
{
	mesh_view *v = ctx;

	(void)a;
	/* X closes it, the same button that opened it */
	if (key == IN_X) { uisound_play(DS_SOUND_BACK); return MENU_DONE; }
	if (key != IN_ACCEPT) return MENU_STAY;
	v->chosen = sel;
	return MENU_DONE;
}

/* ---- the sign-in */

static void token_given(mesh_view *v, const char *token);
static bool phone_token(const char *text, char *why, size_t n);

/* The page a phone opens is up (src/hare.h, hare_only_mesh) */
static mesh_view *g_code;
#define CODE_HOLD_MS (10 * 60 * 1000)

static void code_stop(void)
{
	if (!g_code) return;
	hare_stop();
	hare_only_mesh(false);
	hare_set_mesh(NULL, NULL);
	wipe(g_code->seal, sizeof g_code->seal);
	wipe(g_code->url, sizeof g_code->url);
	g_code = NULL;
}

/* How the sign-in goes, in the phone page's words */
static const char *code_state(void)
{
	switch (g_code ? g_code->at : MP_HOME) {
	case MP_CODE:   return g_code->refused == MW_TOKEN ? "refused" : "wait";
	case MP_WAIT:   return "joining";
	case MP_DONE:   return "up";
	default:        return "failed";
	}
}

/* The page's address on this network, as the code has it, its PIN with it,
 * and as it is typed */
static bool code_start(mesh_view *v)
{
	const uint32_t ip = meshd_lan_ip();
	char port[8] = "";

	if (!ip || !meshseal_key(v->seal)) return false;
	v->scanned = false;
	hare_only_mesh(true);
	hare_set_mesh(phone_token, code_state);
	g_code = v;
	if (!hare_start(P_ROMS, P_CARD, P_SHARED, P_WEB)) {
		fprintf(stderr, "mesh: no server for the sign-in's page\n");
		code_stop();
		return false;
	}
	if (hare_port() != 80) snprintf(port, sizeof port, ":%d", hare_port());
	snprintf(v->pin, sizeof v->pin, "%s", hare_pin());
	snprintf(v->typed, sizeof v->typed, "%u.%u.%u.%u%s/mesh", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255, port);
	snprintf(v->url, sizeof v->url, "http://%s#%s%s", v->typed, v->pin, v->seal);
	return true;
}

static void sign_in_start(mesh_view *v)
{
	v->fresh = !meshd_signed_in();
	v->refused = MW_NONE;   /* of an older token: this one is not given yet */
	if (!online()) {
		uisound_play(DS_SOUND_DENY);
		v->at = MP_NONET;
		return;
	}
	/* One server: File Transfer's, left up behind the screens, makes way,
	 * or the player keeps it and this page stays */
	if (!xs_make_way(v->a)) return;
	if (code_start(v)) {
		uisound_play(DS_SOUND_ACCEPT);
		v->at = MP_CODE;
	} else {
		uisound_play(DS_SOUND_DENY);
		v->at = MP_NONET;
	}
}

static void token_given(mesh_view *v, const char *token)
{
	v->refused = MW_NONE;
	meshd_sign_in(v->svc, token);
	v->at = MP_WAIT;
}

/* A phone's, on this thread (hare_poll) */
static bool phone_token(const char *text, char *why, size_t n)
{
	char token[MESH_TOKEN_LEN + 1] = "";
	/* from the scanned page it comes sealed; from an address typed by hand
	 * there is no key to seal it with, and that page says so */
	mesh_taken is = g_code ? meshseal_take(g_code->seal, &g_code->scanned, text, token, sizeof token) : MT_OLD;

	if (is == MT_TOKEN && g_code->at != MP_CODE) is = MT_OLD;
	if (is == MT_TOKEN) token_given(g_code, token);
	wipe(token, sizeof token);
	if (is == MT_TOKEN || is == MT_HELLO) return true;
	snprintf(why, n, "%s", is == MT_OLD ? T(S_MESH_TOKEN_OLD) : T(S_MESH_TOKEN_BAD));
	return false;
}

/* Y on the code's page: the token on the keyboard. False when POWER closed it. */
static bool type_it(mesh_view *v)
{
	char buf[256] = "", token[MESH_TOKEN_LEN + 1];
	kb_result k = keyboard_prompt(v->a, T(S_MESH_TOKEN), buf, sizeof buf);

	if (k == KB_ACCEPT && buf[0]) {
		if (meshrule_token(buf, token, sizeof token)) token_given(v, token);
		else result_message(v->a, T(S_MESH_TOKEN), T(S_MESH_TOKEN_BAD));
	}
	wipe(buf, sizeof buf);
	wipe(token, sizeof token);
	return k != KB_POWER;
}

static void sign_out(mesh_view *v)
{
	char q[256];

	cq_text(CQ_MESH_SIGN_OUT, q, sizeof q, v->svc->name);
	if (!confirm_ask(v->a, CQ_MESH_SIGN_OUT, q)) return;
	meshd_sign_out();
	v->at = MP_INTRO;
	v->refused = MW_NONE;
	result_message(v->a, v->svc->name, T(S_MESH_SIGNED_OUT));
}

/* The details open, and what was chosen in them */
static void card_open(mesh_view *v)
{
	const bool home = v->at == MP_HOME;

	uisound_play(DS_SOUND_ACCEPT);
	v->chosen = -1;
	menu_run(v->a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(v->a) }, card_build, card_key, v);
	if (!v->a->running || (home && v->sel) || v->chosen < 0) return;
	if (v->chosen == (home ? 2 : 0)) sign_out(v);
	else if (home && v->chosen == 1) {
		if (again(v)) sign_in_start(v);
		else meshd_set_on(!meshd_on());
	}
}

/* ---- the loop */

/* Signed out by the service: a phone with the page still open tries another
 * token */
static void ended(mesh_view *v, mesh_why why)
{
	v->at = g_code && why == MW_TOKEN ? MP_CODE : MP_INTRO;
	v->refused = why;
	uisound_play(DS_SOUND_DENY);
}

/* The engine's news, and the page that goes with it. True when it changed. */
static bool follow(mesh_view *v)
{
	const mesh_page_at was = v->at;
	mesh_status st;
	const mesh_run run = meshd_run();
	bool changed;
	int by;

	meshd_status(&st);
	changed = run != v->run || memcmp(&st, &v->st, sizeof st);
	/* The focus stays on its device, and the row moves under it */
	by = meshrule_stay(&v->st, &st, v->sel) - v->sel;
	v->sel += by;
	v->first += by;
	v->from += (float)by;
	if (v->first < 0) v->first = 0;
	v->run = run;
	v->st = st;
	switch (v->at) {
	case MP_CODE:
		if (!online()) v->at = MP_NONET;
		/* a token refused by an older word, and good after all */
		else if (v->refused == MW_TOKEN && live(v) && st.state == MS_UP) v->at = MP_DONE;
		break;
	case MP_WAIT:
		switch (meshrule_turn(meshd_signed_in(), run, &st)) {
		case MN_WAIT:
			break;
		case MN_UP:
			v->at = MP_DONE;
			uisound_play(DS_SOUND_ACCEPT);
			break;
		case MN_REFUSED:
			/* the token before had ended, and this one is no better: the
			 * devices known by then stay */
			v->at = g_code ? MP_CODE : MP_HOME;
			v->refused = MW_TOKEN;
			uisound_play(DS_SOUND_DENY);
			break;
		case MN_FAILED:
			v->at = MP_FAILED;
			break;
		case MN_ENDED:
			ended(v, st.why);
			break;
		}
		break;
	case MP_HOME:
	case MP_FAILED:
		if (!meshd_signed_in()) ended(v, st.why);
		else if (run == MR_RUN && st.state == MS_FAILED) v->at = MP_FAILED;
		else if (v->at == MP_FAILED) v->at = v->st.name[0] ? MP_HOME : MP_WAIT;
		break;
	default:
		break;
	}
	if (g_code && v->at != MP_CODE && v->at != MP_WAIT && v->at != MP_DONE && v->at != MP_FAILED) code_stop();
	return changed || v->at != was;
}

static void move(mesh_view *v, int by, unsigned now)
{
	const int n = devices(v), was = v->sel;
	ds_page_frame pf = ds_page_frame_of(true);
	const int room = in_view(&pf);

	v->sel += by;
	if (v->sel < 0) v->sel = 0;
	if (v->sel >= n) v->sel = n - 1;
	if (v->sel == was) return;
	uisound_play(DS_SOUND_MOVE);
	v->from = (float)was;
	v->glide_at = now ? now : 1;
	if (v->sel < v->first) v->first = v->sel;
	if (v->sel >= v->first + room) v->first = v->sel - room + 1;
}

/* A press; false when the page closes */
static bool pressed(mesh_view *v, unsigned now)
{
	app *a = v->a;
	const bool *p = a->in.pressed;
	/* What the foot names; another button is a press nothing acts on (11.4) */
	const bool acts = v->at != MP_CODE && v->at != MP_WAIT, more = v->at == MP_HOME || v->at == MP_FAILED;

	if ((p[IN_ACCEPT] && !acts) || (p[IN_X] && !more) || (p[IN_Y] && v->at != MP_CODE)) uisound_play(DS_SOUND_DENY);
	switch (v->at) {
	case MP_INTRO:
		if (p[IN_BACK]) return false;
		if (p[IN_ACCEPT]) sign_in_start(v);
		break;
	case MP_NONET:
		if (p[IN_BACK]) { uisound_play(DS_SOUND_BACK); v->at = v->fresh ? MP_INTRO : MP_HOME; }
		else if (p[IN_ACCEPT]) {
			uisound_play(DS_SOUND_ACCEPT);
			wifi_screen(a);
			if (a->running && online()) sign_in_start(v);
		}
		break;
	case MP_CODE:
		if (p[IN_BACK]) {
			uisound_play(DS_SOUND_BACK);
			v->at = v->fresh ? MP_INTRO : MP_HOME;
		} else if (p[IN_Y] && !type_it(v)) {
			power_off(a);
			return false;
		}
		break;
	case MP_WAIT:
		if (p[IN_BACK]) {
			uisound_play(DS_SOUND_BACK);
			if (v->fresh) meshd_sign_out();
			v->at = v->fresh ? MP_INTRO : MP_HOME;
		}
		break;
	case MP_DONE:
		if (p[IN_ACCEPT] || p[IN_BACK]) { uisound_play(DS_SOUND_ACCEPT); v->at = MP_HOME; }
		break;
	case MP_FAILED:
		if (p[IN_BACK]) return false;
		if (p[IN_ACCEPT]) { uisound_play(DS_SOUND_ACCEPT); meshd_retry(); }
		else if (p[IN_X]) card_open(v);
		break;
	case MP_HOME:
		if (p[IN_BACK]) return false;
		if (p[IN_LEFT]) move(v, -1, now);
		else if (p[IN_RIGHT]) move(v, 1, now);
		else if (p[IN_ACCEPT] || p[IN_X]) card_open(v);
		break;
	}
	return true;
}

static bool moves(const mesh_view *v, unsigned now)
{
	if (v->at == MP_WAIT) return v->run == MR_RUN;
	if (v->at != MP_HOME) return v->at != MP_NONET && v->at != MP_FAILED;
	return v->glide_at && now - v->glide_at < DS_MS_QUICK + 40;
}

void mesh_row_open(app *a)
{
	static mesh_view view;
	mesh_view *v = &view;
	const mesh_service *svc[4];
	bool dirty = true;
	int base;

	if (!meshd_services(svc, 4)) return;
	memset(v, 0, sizeof *v);
	v->a = a;
	v->svc = meshd_service() ? meshd_service() : svc[0];
	meshd_status(&v->st);
	v->run = meshd_run();
	v->refused = v->st.why;
	v->at = meshd_signed_in() ? MP_HOME : MP_INTRO;
	meshd_refresh();
	follow(v);
	base = panel_base();
	g_base_page = view_base;
	g_base_ctx = v;
	while (!want_quit && a->running) {
		unsigned now = anim_now();
		int b;

		plat_input_poll(&a->in);
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); break; }
		levels_keys(&a->in, BOOST_HIDE);
		for (b = 0; b < IN_COUNT; b++) if (a->in.pressed[b] || a->in.down[b]) dirty = true;
		if (a->in.pressed[IN_MENU]) { menu_leaving(a); break; }
		if (!pressed(v, now)) { uisound_play(DS_SOUND_BACK); break; }
		if (g_menu_closing || !a->running) break;
		tick_tint(a);
		tick_theme(a);
		if (g_code) {
			hare_poll();
			/* The player is at another screen, making the token: Auto Off
			 * waits for them, for a while (src/taskhold.h) */
			if (hare_quiet_ms() < CODE_HOLD_MS) task_note(TASK_TRANSFER, plat_now_ms());
		}
		if (follow(v)) dirty = true;
		if (!dirty && !moves(v, now)) { plat_input_wait(80); continue; }
		dirty = false;
		view_draw(v, anim_now());
		/* a panel closed onto the page is going: the next frame too */
		if (panel_leave_draw(a, 0)) dirty = true;
#ifdef ZYPEROS_DESK
		desk_note_focus(v->svc->name, -1, "");
#endif
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	code_stop();
	mm_close(base, anim_now(), 0, g_menu_closing);
	g_base_page = NULL;
	g_base_ctx = NULL;
}

/* ---- MENU's row ----------------------------------------------------------- */

bool mesh_row_here(void)
{
	const mesh_service *svc[1];

	return meshd_services(svc, 1) > 0;
}

const char *mesh_row_value(void)
{
	static char value[96];

	meshd_value(value, sizeof value);
	return value;
}

/* ---- the shots ------------------------------------------------------------ */

void mesh_shot_set(const char *kind) { g_shot_kind = kind; }

/* The network a shot shows: the addresses are the private range's own, and
 * the names a player's might be */
static void shot_network(const char *k)
{
	static const struct { const char *name, *os; int ago; } D[] = {
		{ "den-pc", "windows", 0 }, { "phone", "android", 0 }, { "home-server", "linux", 7200 },
		{ "old-laptop", "macos", -1 }, { "kitchen-tablet", "ios", 900 }, { "work-computer", "linux", 3 * 86400 },
	};
	mesh_status st = { .state = MS_UP };
	mesh_run run = MR_RUN;
	int i, n = !strcmp(k, "home-many") ? 6 : 3;

	snprintf(st.name, sizeof st.name, "pixel-2");
	snprintf(st.addr, sizeof st.addr, "100.64.0.7");
	for (i = 0; i < n; i++) {
		mesh_device *d = &st.dev[st.ndev++];

		snprintf(d->name, sizeof d->name, "%s", D[i].name);
		snprintf(d->os, sizeof d->os, "%s", D[i].os);
		snprintf(d->addr, sizeof d->addr, "100.64.0.%d", 11 + i);
		d->online = !D[i].ago;
		d->seen = D[i].ago < 0 ? 0 : (long long)time(NULL) - D[i].ago - 5;
	}
	if (!strcmp(k, "home-off") || !strcmp(k, "value-off")) run = MR_OFF;
	else if (!strcmp(k, "clash") || !strcmp(k, "value-clash")) run = MR_CLASH;
	else if (!strcmp(k, "value-needs-wifi") || !strcmp(k, "wait-network")) run = MR_NO_NETWORK;
	else if (!strcmp(k, "value-battery") || !strcmp(k, "wait-battery")) run = MR_WAIT_BATTERY;
	else if (!strcmp(k, "value-hot")) run = MR_WAIT_HEAT;
	else if (!strcmp(k, "again") || !strcmp(k, "value-again")) st.state = MS_KNOWN_ONLY;
	else if (!strcmp(k, "home-joining") || !strcmp(k, "value-connecting") || !strcmp(k, "wait")) st.state = MS_JOINING;
	else if (!strcmp(k, "home-first")) memset(&st, 0, sizeof st), st.state = MS_JOINING;
	else if (!strcmp(k, "wait-trying")) { st.state = MS_JOINING; st.why = MW_OFFLINE; }
	else if (!strncmp(k, "failed", 6) || !strcmp(k, "value-failed") || !strcmp(k, "card-failed")) {
		st.state = MS_FAILED;
		st.why = !strcmp(k, "failed-full") ? MW_FULL : !strcmp(k, "failed-tunnel") ? MW_TUNNEL
		       : !strcmp(k, "failed-service") ? MW_SERVICE : MW_NONE;
	} else if (!strncmp(k, "intro", 5) || !strncmp(k, "qr", 2) || !strcmp(k, "nonet") || !strcmp(k, "value-sign-in") ||
	           !strcmp(k, "signed-out") || !strcmp(k, "bad")) {
		memset(&st, 0, sizeof st);
		run = MR_SIGNED_OUT;
		st.why = !strcmp(k, "intro-removed") ? MW_REMOVED : !strcmp(k, "intro-refused") || !strcmp(k, "qr-refused") ? MW_TOKEN : MW_NONE;
	}
	meshd_shot(&meshsvc_meshnet, run, &st);
}

bool mesh_shot(app *a, const char *k)
{
	static mesh_view view;
	mesh_view *v = &view;
	static const struct { const char *k; mesh_page_at at; } AT[] = {
		{ "intro", MP_INTRO }, { "intro-removed", MP_INTRO }, { "intro-refused", MP_INTRO }, { "nonet", MP_NONET },
		{ "qr", MP_CODE }, { "qr-refused", MP_CODE }, { "wait", MP_WAIT }, { "wait-trying", MP_WAIT },
		{ "wait-network", MP_WAIT }, { "wait-battery", MP_WAIT }, { "done", MP_DONE },
		{ "failed", MP_FAILED }, { "failed-full", MP_FAILED }, { "failed-tunnel", MP_FAILED },
		{ "failed-service", MP_FAILED }, { "card-failed", MP_FAILED }, { "signed-out", MP_INTRO }, { "bad", MP_CODE },
	};
	size_t i;

	if (!k) return false;
	memset(v, 0, sizeof *v);
	v->a = a;
	v->svc = &meshsvc_meshnet;
	meshd_status(&v->st);
	v->run = meshd_run();
	v->refused = v->st.why;
	v->at = MP_HOME;
	for (i = 0; i < sizeof AT / sizeof *AT; i++) if (!strcmp(AT[i].k, k)) v->at = AT[i].at;
	snprintf(v->pin, sizeof v->pin, "4821");
	snprintf(v->typed, sizeof v->typed, "192.168.1.42/mesh");
	snprintf(v->url, sizeof v->url, "http://192.168.1.42/mesh#4821Ab3_-xyzAb3_-xyzAb3_-0");
	if (!strcmp(k, "home-many")) { v->sel = 5; v->first = 3; }
	if (!strcmp(k, "card")) v->sel = 3;
	view_draw(v, 0);
	if (!strcmp(k, "card") || !strcmp(k, "card-own") || !strcmp(k, "card-failed")) {
		menu_row rows[4];
		const char *heading = "";
		int n = card_build(v, rows, 4, &heading);

		ui_scrim(a->r, 0);
		menu_draw_styled(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a) }, heading, rows, n, 0);
	} else if (!strcmp(k, "signed-out")) {
		ui_scrim(a->r, 0);
		result_preview(a, v->svc->name, T(S_MESH_SIGNED_OUT));
	} else if (!strcmp(k, "bad")) {
		ui_scrim(a->r, 0);
		result_preview(a, T(S_MESH_TOKEN), T(S_MESH_TOKEN_BAD));
	}
	return true;
}
