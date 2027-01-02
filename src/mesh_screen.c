/* SPDX-License-Identifier: GPL-3.0-only */
/* Private Network's screens (src/mesh_screen.h) */
#include "mesh_screen.h"
#include "codepage.h"

#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "aout_route.h"
#include "app.h"
#include "confirmq.h"
#include "ds/flex.h"
#include "ds/layout.h"
#include "ds/page.h"
#include "hare.h"
#include "hometoast.h"
#include "meshseal.h"
#include "taskhold.h"
#include "httpd.h"
#include "i18n.h"
#include "keyboard.h"
#include "levels.h"
#include "handname.h"
#include "zypernet/launcher/ownradio.h"
#include "meshart.h"
#include "localaddress.h"
#include "share_screen.h"
#include "webway.h"
#include "meshd.h"
#include "panel.h"
#include "platform.h"
#include "posename.h"
#include "private.h"
#include "sysmenu_screen.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "usbdrive_screen.h"
#include "wifi.h"
#include "wipe.h"
#include "zyperdraw.h"
#include "device/desk.h"

static const char *g_shot_kind;

/* ---- the start and every pass --------------------------------------------- */

#ifdef ZYPEROS_DESK
/* A host's desk build has no network of its own: a file in its place, there or
 * not, which a check makes and takes away (tools/mesh-walk-check.py). What it
 * says is the address of a second network there. The host's own networks count
 * for nothing: it may be in a private network itself */
static const char *desk_net(void)
{
	const char *path = getenv("ZYPEROS_DESK_NET");

	return path && *path ? path : NULL;
}

static bool desk_range_taken(void)
{
	FILE *f = fopen(desk_net(), "r");
	char text[INET_ADDRSTRLEN] = "";
	struct in_addr ip;

	if (!f) return false;
	if (!fgets(text, sizeof text, f)) text[0] = 0;
	fclose(f);
	return inet_pton(AF_INET, text, &ip) == 1 && meshrule_shared(ntohl(ip.s_addr));
}
#endif

/* A network of any kind: Wi-Fi, a cable's, a phone's */
static bool online(void)
{
#ifdef ZYPEROS_DESK
	if (desk_net()) return access(desk_net(), F_OK) == 0;
#endif
	return net_internet(NULL) || menu_wifi(NULL, 0) == WIFI_CONNECTED;
}

static void shot_network(const char *kind);

void mesh_start(void)
{
	meshd_init(handname(), plat_system_has);
	httpd_on_close(meshd_note_closed);
	if (g_shot_kind) shot_network(g_shot_kind);
}

void mesh_tick(app *a, bool home)
{
	mesh_facts f = { 0 };

	static unsigned at;
	static uint32_t lan_ip;
	static bool taken;
	unsigned now = plat_now_ms();

	(void)a;
	/* On the shelf's own pass no game runs, however the last one ended */
	if (home) meshd_game_end();
	if (!battery_now(&f.battery, &f.charging)) f.battery = -1;
	/* Signed out it goes nowhere, and asking can cost a program's start; a
	 * match's own network is the match's alone */
	f.network = meshd_signed_in() && !zn_own_radio() && online();
	/* The networks' addresses once a second: another Wi-Fi is told by them */
	if (meshd_signed_in() && (!at || now - at >= 1000 || !lan_ip)) {
		lan_ip = meshd_lan_ip();
		taken = meshd_range_taken();
#ifdef ZYPEROS_DESK
		if (desk_net()) {
			lan_ip = 0xC0A8012A;   /* 192.168.1.42 */
			taken = desk_range_taken();
		}
#endif
		at = now ? now : 1;
	}
	f.lan_ip = f.network ? lan_ip : 0;
	f.range_taken = f.network && taken;
	f.hot = g_heat.hot;
	/* The program reads the card, which the start needs */
	f.starting = !late_work_start_over();
	if (meshd_tick(&f, now)) redraw_now();
}

/* ---- the page ------------------------------------------------------------- */

typedef enum {
	MP_PICK,    /* signed out, and the image has more than one service: which */
	MP_NEED,    /* for a player with neither: what it takes */
	MP_INTRO,   /* signed out: what it is, and A signs in */
	MP_NONET,   /* A there with no network */
	MP_CODE,    /* the code for a phone, waiting for it */
	MP_OTHER,   /* the ways in with no phone, at a service with a page of its own */
	MP_WAIT,    /* a token given: joining */
	MP_DONE,    /* on the network, after a sign-in */
	MP_FAILED,
	MP_ENDED,   /* the sign-in ran out, and nothing connects */
	MP_HOME     /* the network's devices */
} mesh_page_at;

typedef struct {
	app *a;
	const mesh_service *svc;
	const mesh_service *have[4];
	int nhave;
	mesh_page_at at;
	mesh_run run;
	mesh_status st;
	bool fresh;              /* this sign-in began signed out: Stop ends it */
	mesh_why refused;        /* why the last sign-in came to nothing */
	int pick;                /* the tile in focus on a page that asks which */
	bool keyed;              /* this sign-in is by an auth key, not by the code */
	unsigned code_at;        /* when this sign-in's first link came, 0 before */
	char server[160];        /* the player's own, "" for the service's */
	int sel, first;          /* the device in focus, the first one in view */
	int chosen;              /* the row of the details, -1 for none */
	float from;              /* the focus's glide, from this place */
	unsigned glide_at;
	char url[192], typed[64], pin[8], local[96];
	unsigned name_claim, name_seen;
	char seal[MESHSEAL_KEY + 1];   /* the code's own key (src/meshseal.h) */
	bool scanned;                  /* its page was heard: only sealed tokens now */
} mesh_view;

/* This handheld is the first of the devices drawn */
static int devices(const mesh_view *v) { return v->st.ndev + 1; }

/* This one's name on the network, or its own until the first join gives it */
static const char *own_name(const mesh_view *v)
{
	/* Private, unlike in Sync: a service can make it from the account's
	 * name */
	return private_name(v->st.name[0] ? v->st.name : handname());
}

static const char *dev_name(const mesh_device *d)
{
	return private_name(d->name);
}

static bool live(const mesh_view *v)
{
	return v->run == MR_RUN && (v->st.state == MS_UP || v->st.state == MS_KNOWN_ONLY);
}

/* Whose word it is, in a sentence: the service, by its account's name, or the
 * player's own server by its address */
static const char *whose(const mesh_view *v)
{
	const char *host = strstr(v->server, "://");

	return host ? private_name(host + 3) : v->svc->account;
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
	case MW_FULL:    snprintf(out, n, T(S_MESH_FULL), whose(v)); break;
	case MW_TUNNEL:  snprintf(out, n, "%s", T(S_MESH_TUNNEL)); break;
	case MW_CARD:    snprintf(out, n, "%s", T(S_MESH_CARD_FULL)); break;
	case MW_OFFLINE:
	case MW_SERVICE: snprintf(out, n, T(S_MESH_SERVICE), whose(v)); break;
	default:         snprintf(out, n, "%s", T(S_MESH_ENDED)); break;
	}
}

/* ---- drawing it */

#define TILE_LIFT  (2 * DS_GRID)                  /* between two devices */
#define AWAY_ALPHA 102                            /* a device away: 40% */
#define DOT_BETWEEN "   \xc2\xb7   "

/* A thing's cell in a tile: each as large as the others look */
static const int TILE_CELL[] = { [MA_HANDHELD] = 7, [MA_LAPTOP] = 6, [MA_PHONE] = 8, [MA_SERVER] = 8, [MA_KEY] = 8 };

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

/* The code's page (src/codepage.h): the steps, and under them the other way
 * in, or why there is no code yet */
static void code_draw(const mesh_view *v, unsigned now)
{
	const char *at = strstr(v->url, "://");
	const bool silent = v->svc->by_link && !at && v->st.why == MW_OFFLINE;
	char title[128], sub[256], line[192] = "";
	codepage p = { .title = title, .sub = sub, .state = CODEPAGE_WAITS, .qr = v->url };

	snprintf(title, sizeof title, T(S_MESH_SIGN_IN_TO), v->svc->name);
	snprintf(sub, sizeof sub, "%s", T(v->url[0] ? S_MESH_WAITING : S_MESH_GETTING_CODE));
	if (v->refused == MW_TOKEN) {
		snprintf(sub, sizeof sub, T(v->svc->s_refused), whose(v));
		p.state = CODEPAGE_WARN;
	}
	p.part[p.n++] = (codepage_part){ CODEPAGE_STEP, NULL, T(v->svc->by_link ? S_MESH_STEP_PHONE : S_MESH_STEP_SCAN), NULL };
	p.part[p.n++] = (codepage_part){ CODEPAGE_STEP, NULL,
	                                 T(!v->svc->by_link ? S_MESH_STEP_PASTE : v->server[0] ? S_MESH_STEP_THERE : S_MESH_STEP_CONNECT), NULL };
	p.part[p.n++] = (codepage_part){ CODEPAGE_STEP, NULL, T(S_MESH_STEP_ON), NULL };
	if (at && v->svc->by_link) {
		snprintf(line, sizeof line, T(S_MESH_COMPUTER_LINK), "");
		p.part[p.n++] = (codepage_part){ CODEPAGE_LINK, line, at + 3, NULL };
	} else if (!v->svc->by_link || silent) {
		if (silent) snprintf(line, sizeof line, T(S_MESH_TRYING), whose(v));
		else snprintf(line, sizeof line, T(S_MESH_COMPUTER), v->typed, v->pin);
		p.part[p.n++] = (codepage_part){ CODEPAGE_WORDS, NULL, line, NULL };
		if (!v->svc->by_link && v->local[0])
			p.part[p.n++] = (codepage_part){ CODEPAGE_WORDS, NULL, v->local, NULL };
		if (silent) p.warn = p.n;
	}
	p.legend = keyhints_legend((key_hint[]){ { "Y", T(v->svc->by_link ? S_MESH_OTHER_WAYS : S_MESH_TYPE_IT) },
	                                         { "B", T(S_KEYHINT_STOP) } }, 2);
	private_mark();         /* the page whole, before its code is there too */
	codepage_draw(v->a, &p, now);
}

/* What it takes, for a player with neither service, and the guide's page */
#define GUIDE "zyperos.com/private-network"   /* site/_redirects */
static void need_draw(const mesh_view *v, unsigned now)
{
	codepage p = { .title = T(S_MESH_NEED_HEADING), .sub = T(S_MESH_NEED_PRICES), .qr = "https://" GUIDE, .open = true };
	char line[192];

	snprintf(line, sizeof line, T(S_MESH_COMPUTER_LINK), "");
	p.part[p.n++] = (codepage_part){ CODEPAGE_STEP, NULL, T(S_MESH_NEED_ACCOUNT), NULL };
	p.part[p.n++] = (codepage_part){ CODEPAGE_STEP, NULL, T(S_MESH_NEED_APP), NULL };
	p.part[p.n++] = (codepage_part){ CODEPAGE_STEP, NULL, T(S_MESH_NEED_THEN), NULL };
	p.part[p.n++] = (codepage_part){ CODEPAGE_LINK, line, GUIDE, NULL };
	p.legend = keyhints_legend((key_hint[]){ { "B", T(S_DOWNLOADS_KEY_BACK) } }, 1);
	codepage_draw(v->a, &p, now);
}

/* Two or three things to choose from, as the devices are drawn: a picture, a
 * name, a line under it */
typedef struct {
	const char *name, *under;
	meshart_thing pic;
} choice;

static int choices(const mesh_view *v, choice *c, int max)
{
	static char by[4][64];
	int i, n = 0;

	if (v->at == MP_OTHER) {
		c[n++] = (choice){ T(S_MESH_AUTH_KEY), T(S_MESH_AUTH_KEY_HOW), MA_KEY };
		c[n++] = (choice){ T(S_MESH_OWN_SERVER), "Headscale", MA_SERVER };
		return n;
	}
	for (i = 0; i < v->nhave && i < max && i < 4; i++) {
		snprintf(by[i], sizeof by[i], T(S_MESH_BY), v->have[i]->maker);
		c[n++] = (choice){ v->have[i]->name, by[i], meshart_of(v->have[i]->pic) };
	}
	return n;
}

static void choices_draw(const mesh_view *v, const ds_page_frame *pf, unsigned now)
{
	SDL_Renderer *r = v->a->r;
	TTF_Font *fn = ui_face_at(DS_TYPE_GAME_TITLE, true), *fs = ui_face_at(DS_TYPE_SUPPORT, false);
	choice c[4];
	const int n = choices(v, c, 4), w = (pf->body.w - 2 * TILE_LIFT) / 3;
	const int x0 = pf->body.x + (pf->body.w - n * w - (n - 1) * TILE_LIFT) / 2, y0 = pf->body.y;
	const float e = v->glide_at ? (float)(now - v->glide_at) / DS_MS_QUICK : 1.0f;
	float at = (float)v->pick;
	char fit[96];
	int i;

	if (!fn) fn = ui_font(UI_F_META);
	if (!fs) fs = ui_font(UI_F_META);
	for (i = 0; i < n; i++)
		if (ui_text_width(fn, c[i].name) > w - 2 * DS_GRID && ui_face_at(DS_TYPE_SUPPORT, true)) fn = ui_face_at(DS_TYPE_SUPPORT, true);
	if (e < 1.0f) at = v->from + (at - v->from) * ds_out(e < 0.0f ? 0.0f : e);
	for (i = 0; i < n; i++)
		ui_round_rect(r, &(SDL_Rect){ x0 + i * (w + TILE_LIFT), y0, w, DS_MESH_TILE_H }, DS_RADIUS_CARD, ui_col(theme()->surface, 255));
	ui_round_rect(r, &(SDL_Rect){ x0 + (int)(at * (float)(w + TILE_LIFT)), y0, w, DS_MESH_TILE_H }, DS_RADIUS_CARD, ui_col(theme()->accent, 255));
	for (i = 0; i < n; i++) {
		const SDL_Color ink = i == v->pick ? ui_col(theme()->on_accent, 255) : UI_TEXT;
		const SDL_Rect art = { x0 + i * (w + TILE_LIFT), y0 + DS_GRID, w, DS_MESH_ART_H };
		const int y = y0 + DS_MESH_ART_H + 2 * DS_GRID + ui_font_line(UI_F_META) / 2;

		meshart_draw(r, c[i].pic, &art, TILE_CELL[c[i].pic], 255);
		ui_fit_text(fn, c[i].name, fit, sizeof fit, w - 2 * DS_GRID);
		ui_text(r, fn, fit, art.x + w / 2, ui_cap_y(fn, y), 0, ink);
		ui_fit_text(fs, c[i].under, fit, sizeof fit, w - 2 * DS_GRID);
		ui_text(r, fs, fit, art.x + w / 2, ui_cap_y(fs, y + ui_font_line(UI_F_META) + DS_GRID), 0,
		        i == v->pick ? ink : UI_TEXT_SOFT);
	}
	/* what it is for, over the keys */
	if (v->at == MP_PICK) line_at(v, pf, T(S_MESH_FOR), pf->line_y, UI_TEXT_SOFT);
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
			const int one = ui_text_width(f, dev_name(&v->st.dev[i]));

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
		const char *name = d ? dev_name(&v->st.dev[d - 1]) : own_name(v), *words;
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
	addr = private_name(v->sel ? v->st.dev[v->sel - 1].addr : v->st.addr);
	snprintf(line, sizeof line, "%s%s%s", cut ? cut : "", cut && addr[0] ? DOT_BETWEEN : "", addr);
	if (n > room) snprintf(line + strlen(line), sizeof line - strlen(line), "%s%d/%d", DOT_BETWEEN, v->sel + 1, n);
	line_at(v, pf, line, q.y + DS_MESH_TILE_H + ui_font_line(UI_F_META), UI_TEXT_SOFT);
}

/* The line under the service's heading */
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
	ds_page_frame pf;
	char s[256], s2[256];

	switch (v->at) {
	case MP_CODE:
		code_draw(v, now);
		break;
	case MP_PICK: {
		const char *K[3] = { "A", "Y", "B" };
		const char *W[3] = { T(S_KEYHINT_CHOOSE), T(S_MESH_NEITHER), T(S_DOWNLOADS_KEY_BACK) };

		pf = codepage_page(a, T(S_MESH_ROW), T(S_MESH_WHICH), CODEPAGE_STILL, now);
		choices_draw(v, &pf, now);
		foot(v, &pf, K, W, 3);
		break;
	}
	case MP_NEED:
		need_draw(v, now);
		break;
	case MP_OTHER: {
		const char *K[2] = { "A", "B" }, *W[2] = { T(S_KEYHINT_CHOOSE), T(S_DOWNLOADS_KEY_BACK) };

		pf = codepage_page(a, T(S_MESH_OTHER_HEADING), "", CODEPAGE_STILL, now);
		choices_draw(v, &pf, now);
		foot(v, &pf, K, W, 2);
		break;
	}
	case MP_INTRO: {
		const char *K[2] = { "A", "B" }, *W[2] = { T(S_RADL_KEY_SIGN_IN), T(S_DOWNLOADS_KEY_BACK) };

		pf = codepage_page(a, T(S_MESH_INTRO_HEADING), "", v->refused != MW_NONE ? CODEPAGE_WARN : CODEPAGE_STILL, now);
		snprintf(s, sizeof s, T(S_MESH_INTRO_ACCOUNT), v->svc->account);
		if (v->refused == MW_REMOVED) snprintf(s, sizeof s, T(S_MESH_REMOVED), v->svc->account);
		else if (v->refused == MW_TOKEN) snprintf(s, sizeof s, T(v->svc->s_refused), whose(v));
		picture(v, &pf, true, s, v->refused != MW_NONE, NULL, now);
		foot(v, &pf, K, W, 2);
		break;
	}
	case MP_NONET: {
		const char *K[2] = { "A", "B" }, *W[2] = { T(S_MESH_OPEN_WIFI), T(S_DOWNLOADS_KEY_BACK) };

		pf = codepage_page(a, T(S_MESH_NONET_HEADING), "", CODEPAGE_STILL, now);
		picture(v, &pf, false, T(S_MESH_NONET_LINE), false, NULL, now);
		foot(v, &pf, K, W, 2);
		break;
	}
	case MP_WAIT: {
		const bool runs = v->run == MR_RUN, approve = v->st.why == MW_APPROVE;
		/* the sign-in is done, and only the network's owner is waited for */
		const char *K[1] = { "B" }, *W[1] = { T(approve ? S_DOWNLOADS_KEY_BACK : S_KEYHINT_STOP) };
		const bool trying = v->st.why == MW_OFFLINE || v->st.why == MW_SERVICE || approve;

		pf = codepage_page(a, T(S_MESH_JOINING), "", CODEPAGE_STILL, now);
		snprintf(s, sizeof s, T(approve ? S_MESH_APPROVE : S_MESH_TRYING), whose(v));
		/* what it waits for, in the row's words, and the ways still */
		if (!runs) snprintf(s, sizeof s, "%s", v->run == MR_CLASH ? T(S_MESH_CLASH) : home_words(v));
		picture(v, &pf, runs, trying || !runs ? s : NULL, true, NULL, now);
		foot(v, &pf, K, W, 1);
		break;
	}
	case MP_DONE: {
		const char *K[1] = { "A" }, *W[1] = { T(S_SCRAPER_DONE) };

		pf = codepage_page(a, T(S_MESH_JOINED_HEADING), "", CODEPAGE_STILL, now);
		snprintf(s, sizeof s, T(S_MESH_JOINED_NAME), own_name(v));
		snprintf(s2, sizeof s2, T(S_MESH_JOINED_NEXT), name);
		picture(v, &pf, true, s, false, s2, now);
		foot(v, &pf, K, W, 1);
		break;
	}
	case MP_FAILED: {
		const char *K[3] = { "A", "X", "B" };
		const char *W[3] = { T(S_UPDATE_TRY_AGAIN), T(S_GAMES_DETAILS), T(S_DOWNLOADS_KEY_BACK) };

		pf = codepage_page(a, T(S_MESH_FAILED_HEADING), "", CODEPAGE_WARN, now);
		failed_words(v, s, sizeof s);
		picture(v, &pf, false, s, true, NULL, now);
		foot(v, &pf, K, W, 3);
		break;
	}
	case MP_ENDED: {
		const char *K[3] = { "A", "X", "B" };
		const char *W[3] = { T(S_RADL_KEY_SIGN_IN), T(S_GAMES_DETAILS), T(S_DOWNLOADS_KEY_BACK) };

		snprintf(s, sizeof s, T(S_MESH_ENDED_BY), whose(v));
		/* a server's address needs the page's whole width */
		pf = codepage_page(a, T(S_MESH_ENDED_HEADING), v->server[0] ? "" : s, CODEPAGE_STILL, now);
		picture(v, &pf, false, v->server[0] ? s : T(S_MESH_ENDED_WHY), false, NULL, now);
		foot(v, &pf, K, W, 3);
		break;
	}
	case MP_HOME: {
		/* A opens the same details, and the foot names them once */
		const char *K[2] = { "X", "B" }, *W[2] = { T(S_GAMES_DETAILS), T(S_DOWNLOADS_KEY_BACK) };

		pf = codepage_page(a, name, home_words(v), CODEPAGE_STILL, now);
		devices_draw(v, &pf, now);
		if (v->run == MR_CLASH) line_at(v, &pf, T(S_MESH_CLASH), pf.line_y, ui_col(theme()->warning, 255));
		else if (again(v)) line_at(v, &pf, T(S_MESH_AGAIN), pf.line_y, ui_col(theme()->warning, 255));
		else if (v->run == MR_RUN && (v->st.why == MW_APPROVE || v->st.why == MW_OFFLINE || v->st.why == MW_SERVICE)) {
			snprintf(s, sizeof s, T(v->st.why == MW_APPROVE ? S_MESH_APPROVE : S_MESH_TRYING), whose(v));
			line_at(v, &pf, s, pf.line_y, ui_col(theme()->warning, 255));
		}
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

/* This handheld's rows before the ones that do something */
static int card_told(const mesh_view *v)
{
	return v->at != MP_HOME ? 0 : v->st.account[0] ? 2 : 1;
}

static int card_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	static char seen[64];
	const mesh_view *v = ctx;
	const mesh_device *d = v->sel ? &v->st.dev[v->sel - 1] : NULL;
	int n = 0;

	(void)max;
	*heading = v->at != MP_HOME ? v->svc->name : d ? dev_name(d) : own_name(v);
	if (v->at == MP_HOME) rows[n++] = (menu_row){ T(S_ABOUT_ADDRESS), private_name(d ? d->addr : v->st.addr), true };
	if (d) {
		rows[n++] = (menu_row){ T(S_MESH_LAST_SEEN),
		                        live(v) && d->online ? T(S_MEDIA_NOW) : seen_words(d, seen, sizeof seen), true };
		return n;
	}
	if (card_told(v) == 2) rows[n++] = (menu_row){ T(S_SYSMENU_SS_ACCOUNT), private_name(v->st.account), true };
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

/* A sign-in by link that is not wanted after all */
static void phone_stop(mesh_view *v)
{
	meshd_cancel();
	wipe(v->url, sizeof v->url);
}

/* The page before this sign-in */
static mesh_page_at page_before(mesh_view *v)
{
	if (!v->fresh) return MP_HOME;
	/* The first page speaks of the service's own server, and A there asks it */
	v->server[0] = '\0';
	return MP_INTRO;
}

static void token_given(mesh_view *v, const char *token);
static bool phone_token(const char *text, char *why, size_t n);

/* The page a phone opens is up (src/hare.h, hare_only_mesh) */
static mesh_view *g_code;
#define CODE_HOLD_MS (10 * 60 * 1000)

static void code_stop(void)
{
	if (!g_code) return;
	mdns_drop_idle(g_code->name_claim);
	g_code->name_claim = g_code->name_seen = 0;
	g_code->local[0] = 0;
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
	if (v->at != MP_OTHER) v->fresh = !meshd_signed_in();
	v->refused = MW_NONE;   /* of an older token: this one is not given yet */
	if (!online()) {
		uisound_play(DS_SOUND_DENY);
		v->at = MP_NONET;
		return;
	}
	if (v->svc->by_link) {
		uisound_play(DS_SOUND_ACCEPT);
		wipe(v->url, sizeof v->url);
		v->keyed = false;
		v->code_at = 0;
		meshd_sign_in(v->svc, NULL, v->server);
		v->at = MP_CODE;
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
	v->keyed = v->svc->by_link;
	meshd_sign_in(v->svc, token, v->server);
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

/* Never give a phone's tether, a game network or another interface
 * the local name. Take an idle responder only for this page's Wi-Fi. */
static void code_name(mesh_view *v, unsigned now)
{
	char wifi[48];

	if (v->name_seen && now - v->name_seen < 1000) {
		if (v->local[0]) local_address(v->local, sizeof v->local, v->typed);
		return;
	}
	v->name_seen = now ? now : 1;
	v->local[0] = 0;
	if (zn_own_radio() || share_holds_radio() || !webway_net_addr(wifi, sizeof wifi) ||
	    strlen(wifi) != strcspn(v->typed, ":/") || strncmp(wifi, v->typed, strlen(wifi))) {
		mdns_drop_idle(v->name_claim);
		v->name_claim = 0;
		return;
	}
	const unsigned claim = mdns_take_idle(wifi);
	if (claim) v->name_claim = claim;
	local_address(v->local, sizeof v->local, v->typed);
}

/* A step of the page a phone opens */
static void code_serve(app *a)
{
	(void)a;
	if (!g_code) return;
	const unsigned now = plat_now_ms();

	if (g_code->name_claim) mdns_poll(now);
	code_name(g_code, now);
	hare_poll();
	/* The player is at another screen, making the token: Auto Off waits
	 * for them, for a while (src/taskhold.h) */
	if (hare_quiet_ms() < CODE_HOLD_MS) task_note(TASK_TRANSFER, plat_now_ms());
}

/* The token, or the auth key, on the keyboard. False when POWER closed it. */
static bool type_it(mesh_view *v)
{
	char buf[256] = "", token[160];
	kb_result k = keyboard_prompt_secret(v->a, T(v->svc->s_token), buf, sizeof buf);

	if (k == KB_ACCEPT && buf[0]) {
		if (v->svc->token(buf, token, sizeof token)) token_given(v, token);
		else hometoast_sentences(TOASTART_KEY, TOAST_WARNING, T(v->svc->s_bad), true);
	}
	wipe(buf, sizeof buf);
	wipe(token, sizeof token);
	return k != KB_POWER;
}

/* The player's own server on the keyboard, and the code of its page; with
 * nothing typed, the service's own again. False when POWER closed it. */
static bool server_typed(mesh_view *v)
{
	char buf[256], server[sizeof v->server];
	kb_result k;

	snprintf(buf, sizeof buf, "%s", v->server);
	kb_placeholder_next("vpn.example.com");
	k = keyboard_prompt(v->a, T(S_MESH_SERVER_ADDRESS), buf, sizeof buf);
	if (k == KB_ACCEPT) {
		if (!buf[0] || meshrule_server(buf, server, sizeof server)) {
			snprintf(v->server, sizeof v->server, "%s", buf[0] ? server : "");
			sign_in_start(v);
		} else {
			hometoast_sentences(TOASTART_SERVER, TOAST_WARNING, T(S_MESH_SERVER_BAD), true);
		}
	}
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
	v->server[0] = '\0';
	hometoast_sentences(TOASTART_NETWORK, TOAST_PLAIN, T(S_MESH_SIGNED_OUT), true);
}

/* The details open, and what was chosen in them */
static void card_open(mesh_view *v)
{
	const bool home = v->at == MP_HOME;
	int act;

	uisound_play(DS_SOUND_ACCEPT);
	v->chosen = -1;
	menu_run(v->a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(v->a) }, card_build, card_key, v);
	if (!v->a->running || (home && v->sel) || v->chosen < 0) return;
	act = v->chosen - card_told(v);
	if (act == (home ? 1 : 0)) sign_out(v);
	else if (home && !act) {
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
	/* a reason names the server it is of; with none the page is the first */
	if (why == MW_NONE) v->server[0] = '\0';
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
	if (meshrule_server_said(&v->st, &st)) snprintf(v->server, sizeof v->server, "%s", st.server);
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
	case MP_OTHER:
		if (v->svc->by_link) {
			if (!online()) {
				phone_stop(v);
				v->at = MP_NONET;
				break;
			}
			switch (meshrule_turn(meshd_signed_in(), run, &st)) {
			case MN_UP:     v->at = MP_DONE; uisound_play(DS_SOUND_ACCEPT); break;
			case MN_FAILED: v->at = MP_FAILED; break;
			case MN_ENDED:  ended(v, st.why); break;
			default:
				/* it may not run now, and the wait says why */
				if (run != MR_RUN) v->at = v->at == MP_CODE ? MP_WAIT : v->at;
				else if (st.state == MS_LINK) {
					snprintf(v->url, sizeof v->url, "%s", st.link);
					if (!v->code_at) v->code_at = plat_now_ms() | 1;
				}
				/* the phone is through: the code has done its work */
				else if (v->url[0] && st.state == MS_JOINING) v->at = MP_WAIT;
				break;
			}
			break;
		}
		if (!online()) v->at = MP_NONET;
		/* a token refused by an older word, and good after all */
		else if (v->refused == MW_TOKEN && live(v) && st.state == MS_UP) v->at = MP_DONE;
		break;
	case MP_WAIT:
		switch (meshrule_turn(meshd_signed_in(), run, &st)) {
		case MN_WAIT:
			/* a page that let the first phone go has another code, and so
			 * has a program that had to start again */
			if (run == MR_RUN && st.state == MS_LINK && !v->keyed) {
				snprintf(v->url, sizeof v->url, "%s", st.link);
				v->at = MP_CODE;
			}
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
	case MP_ENDED:
		if (!meshd_signed_in()) ended(v, st.why);
		else if (run == MR_RUN && st.state == MS_ENDED) v->at = MP_ENDED;
		/* one whose page was left while it could not run */
		else if (run == MR_RUN && st.state == MS_LINK && v->at == MP_HOME) v->at = MP_CODE;
		else if (v->at == MP_ENDED) v->at = run == MR_RUN && st.state != MS_LINK ? MP_HOME : MP_ENDED;
		else if (run == MR_RUN && st.state == MS_FAILED) v->at = MP_FAILED;
		else if (v->at == MP_FAILED) v->at = v->st.name[0] ? MP_HOME : MP_WAIT;
		break;
	default:
		break;
	}
	if (g_code && v->at != MP_CODE && v->at != MP_WAIT && v->at != MP_DONE && v->at != MP_FAILED) code_stop();
	return changed || v->at != was;
}

/* The same under what SELECT opens (page_select's step). The page's news is
 * followed there too, so the phone hears how its token went, and the server
 * closes as it would in sight. Nobody is at the screen to read the PIN, so a
 * run of wrong ones is somebody else guessing: it ends, as File Transfer does
 * behind the shelf, and so does one nobody asked for a while. */
#define CODE_WRONG_MAX 10
static void code_under(app *a)
{
	bool guessed;

	if (!g_code) return;
	code_serve(a);
	follow(g_code);
	if (!g_code) return;
	guessed = hare_wrong_pins() >= CODE_WRONG_MAX;
	if (!guessed && hare_quiet_ms() < CODE_HOLD_MS) return;
	fprintf(stderr, "mesh: the sign-in's page closed under another screen (%s)\n",
	        guessed ? "wrong PINs" : "nobody asked");
	mesh_code_end();
}

void mesh_code_end(void)
{
	if (!g_code) return;
	/* the token still to come: where B goes from the code */
	if (g_code->at == MP_CODE) g_code->at = g_code->fresh ? MP_INTRO : MP_HOME;
	code_stop();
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

/* Left and Right between a page's choices */
static void choose(mesh_view *v, int by, unsigned now)
{
	choice c[4];
	const int n = choices(v, c, 4), was = v->pick;

	v->pick += by;
	if (v->pick < 0) v->pick = 0;
	if (v->pick >= n) v->pick = n - 1;
	if (v->pick == was) return;
	uisound_play(DS_SOUND_MOVE);
	v->from = (float)was;
	v->glide_at = now ? now : 1;
}

/* A press; false when the page closes */
static bool pressed(mesh_view *v, unsigned now)
{
	app *a = v->a;
	const bool *p = a->in.pressed;
	/* What the foot names; another button is a press nothing acts on (11.4) */
	const bool acts = v->at != MP_CODE && v->at != MP_WAIT && v->at != MP_NEED, more = v->at == MP_HOME || v->at == MP_FAILED || v->at == MP_ENDED;

	if ((p[IN_ACCEPT] && !acts) || (p[IN_X] && !more) || (p[IN_Y] && v->at != MP_CODE && v->at != MP_PICK)) uisound_play(DS_SOUND_DENY);
	switch (v->at) {
	case MP_PICK:
	case MP_OTHER:
		if (p[IN_BACK]) {
			if (v->at == MP_PICK) return false;
			uisound_play(DS_SOUND_BACK);
			v->at = MP_CODE;
		} else if (p[IN_LEFT]) choose(v, -1, now);
		else if (p[IN_RIGHT]) choose(v, 1, now);
		else if (p[IN_ACCEPT]) {
			uisound_play(DS_SOUND_ACCEPT);
			if (v->at == MP_PICK) {
				v->svc = v->have[v->pick];
				v->at = MP_INTRO;
			} else if (!(v->pick ? server_typed(v) : type_it(v))) {
				power_off(a);
				return false;
			}
		} else if (p[IN_Y] && v->at == MP_PICK) {
			uisound_play(DS_SOUND_ACCEPT);
			v->at = MP_NEED;
		}
		break;
	case MP_NEED:
		if (p[IN_BACK]) { uisound_play(DS_SOUND_BACK); v->at = MP_PICK; }
		break;
	case MP_INTRO:
		if (p[IN_BACK]) {
			if (v->nhave < 2) return false;
			uisound_play(DS_SOUND_BACK);
			v->refused = MW_NONE;
			v->server[0] = '\0';   /* of the service that is left */
			v->at = MP_PICK;
		}
		if (p[IN_ACCEPT]) sign_in_start(v);
		break;
	case MP_NONET:
		if (p[IN_BACK]) { uisound_play(DS_SOUND_BACK); v->at = page_before(v); }
		else if (p[IN_ACCEPT]) {
			uisound_play(DS_SOUND_ACCEPT);
			wifi_screen(a);
			if (a->running && online()) sign_in_start(v);
		}
		break;
	case MP_CODE:
		if (p[IN_BACK]) {
			uisound_play(DS_SOUND_BACK);
			if (v->svc->by_link) phone_stop(v);
			v->at = page_before(v);
		} else if (p[IN_Y] && v->svc->by_link) {
			uisound_play(DS_SOUND_ACCEPT);
			v->pick = 0;
			v->glide_at = 0;
			v->at = MP_OTHER;
		} else if (p[IN_Y] && !type_it(v)) {
			power_off(a);
			return false;
		}
		break;
	case MP_WAIT:
		if (p[IN_BACK]) {
			uisound_play(DS_SOUND_BACK);
			if (v->st.why == MW_APPROVE) return false;
			if (v->svc->by_link) phone_stop(v);
			else if (v->fresh) meshd_sign_out();
			v->at = page_before(v);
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
	case MP_ENDED:
		if (p[IN_BACK]) return false;
		if (p[IN_ACCEPT]) sign_in_start(v);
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
	if (v->at != MP_HOME && v->at != MP_PICK && v->at != MP_OTHER)
		return v->at != MP_NEED && v->at != MP_NONET && v->at != MP_FAILED && v->at != MP_ENDED;
	return v->glide_at && now - v->glide_at < DS_MS_QUICK + 40;
}

void mesh_row_open(app *a)
{
	static mesh_view view;
	mesh_view *v = &view;
	bool dirty = true;
	int base;

	memset(v, 0, sizeof *v);
	v->nhave = meshd_services(v->have, 4);
	if (!v->nhave) return;
	v->a = a;
	v->svc = meshd_service() ? meshd_service() : v->have[0];
	meshd_status(&v->st);
	/* the one signed in at, which follow() takes only when it is news */
	snprintf(v->server, sizeof v->server, "%s", v->st.server);
	v->run = meshd_run();
	v->refused = v->st.why;
	v->at = meshd_signed_in() ? MP_HOME : v->nhave > 1 && v->refused == MW_NONE ? MP_PICK : MP_INTRO;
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
		if (page_select(a, &(select_page){ .step = code_under })) dirty = true;
		levels_keys(&a->in, BOOST_HIDE);
		for (b = 0; b < IN_COUNT; b++) if (a->in.pressed[b] || a->in.down[b]) dirty = true;
		if (a->in.pressed[IN_MENU]) { menu_leaving(a); break; }
		if (!pressed(v, now)) { uisound_play(DS_SOUND_BACK); break; }
		if (g_menu_closing || !a->running) break;
		tick_tint(a);
		tick_theme(a);
		code_serve(a);
		if (!g_code && v->at == MP_CODE && v->code_at && plat_now_ms() - v->code_at < CODE_HOLD_MS) {
			/* and while they sign in at the service's own page */
			task_note(TASK_TRANSFER, plat_now_ms());
		}
		if (follow(v)) dirty = true;
		if (!dirty && !moves(v, now)) { plat_input_wait(80); continue; }
		dirty = false;
		view_draw(v, anim_now());
		/* a panel closed onto the page is going: the next frame too */
		if (panel_leave_draw(a, 0)) dirty = true;
#ifdef ZYPEROS_DESK
		{
			static const char *const PAGE[] = { "pick", "need", "intro", "nonet", "code", "other", "wait", "done", "failed", "ended", "home" };

			desk_note_focus(v->svc->name, v->at == MP_PICK || v->at == MP_OTHER ? v->pick : v->at == MP_HOME ? v->sel : -1, PAGE[v->at]);
		}
#endif
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	code_stop();
	/* the link goes with its page, and with the wait in its place while the
	 * program may not run */
	if (v->svc->by_link && (v->at == MP_CODE || v->at == MP_OTHER || (v->at == MP_WAIT && !v->keyed && v->st.state == MS_LINK)))
		phone_stop(v);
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

/* A kind that begins with ts- is Tailscale's, any other Meshnet's */
static const mesh_service *shot_service(const char **k)
{
	if (strncmp(*k, "ts-", 3)) return &meshsvc_meshnet;
	*k += 3;
	return &meshsvc_tailscale;
}

/* The network a shot shows: the addresses are the private range's own, and
 * the names a player's might be */
static void shot_network(const char *k)
{
	const struct { const char *name, *os; int ago; } D[] = {
		{ pose_name("den-pc"), "windows", 0 }, { pose_name("phone"), "android", 0 },
		{ pose_name("home-server"), "linux", 7200 },
		{ pose_name("old-laptop"), "macos", -1 }, { pose_name("kitchen-tablet"), "ios", 900 },
		{ pose_name("work-computer"), "linux", 3 * 86400 },
	};
	mesh_status st = { .state = MS_UP };
	mesh_run run = MR_RUN;
	const mesh_service *svc = shot_service(&k);
	int i, n = !strcmp(k, "home-many") ? 6 : 3;

	snprintf(st.name, sizeof st.name, "%s", pose_name("pixel-2"));
	snprintf(st.addr, sizeof st.addr, "%s", pose_name("100.64.0.7"));
	snprintf(st.account, sizeof st.account, "%s", pose_name("ana@example.com"));
	for (i = 0; i < n; i++) {
		mesh_device *d = &st.dev[st.ndev++];

		snprintf(d->name, sizeof d->name, "%s", D[i].name);
		snprintf(d->os, sizeof d->os, "%s", D[i].os);
		snprintf(d->addr, sizeof d->addr, "%s%d", pose_name("100.64.0."), 11 + i);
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
	else if (!strcmp(k, "wait-approve") || !strcmp(k, "home-approve")) { st.state = MS_JOINING; st.why = MW_APPROVE; }
	else if (!strncmp(k, "ended", 5)) st.state = MS_ENDED;
	else if (!strncmp(k, "qr", 2) && svc->by_link && strcmp(k, "qr-getting") && strcmp(k, "qr-silent")) {
		st.state = MS_LINK;
		snprintf(st.link, sizeof st.link, "%s", pose_name(!strcmp(k, "qr-own") ? "https://vpn.example.com/register/Ab3xyzAb3xyzAb3xyzAb3xyz"
		                                                                      : "https://login.tailscale.com/a/1a2b3c4d5e6f"));
	} else if (!strcmp(k, "qr-getting")) st.state = MS_JOINING;
	else if (!strcmp(k, "qr-silent")) { st.state = MS_JOINING; st.why = MW_OFFLINE; }
	else if (!strcmp(k, "wait-trying") || !strcmp(k, "home-trying")) { st.state = MS_JOINING; st.why = MW_OFFLINE; }
	else if (!strncmp(k, "failed", 6) || !strcmp(k, "value-failed") || !strcmp(k, "card-failed")) {
		st.state = MS_FAILED;
		st.why = !strcmp(k, "failed-full") ? MW_FULL : !strcmp(k, "failed-tunnel") ? MW_TUNNEL : !strcmp(k, "failed-card") ? MW_CARD
		       : !strcmp(k, "failed-service") ? MW_SERVICE : MW_NONE;
	} else if (!strncmp(k, "intro", 5) || !strncmp(k, "qr", 2) || !strcmp(k, "nonet") || !strcmp(k, "value-sign-in") ||
	           !strcmp(k, "signed-out") || !strcmp(k, "bad") || !strcmp(k, "pick") || !strcmp(k, "need") || !strcmp(k, "other") || !strcmp(k, "server-bad")) {
		memset(&st, 0, sizeof st);
		run = MR_SIGNED_OUT;
		st.why = !strcmp(k, "intro-removed") ? MW_REMOVED : !strcmp(k, "intro-refused") || !strcmp(k, "qr-refused") ? MW_TOKEN : MW_NONE;
	}
	if (strstr(k, "-own")) snprintf(st.server, sizeof st.server, "https://%s", pose_name("vpn.example.com"));
	meshd_shot(svc, run, &st);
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
		{ "failed-service", MP_FAILED }, { "signed-out", MP_INTRO }, { "bad", MP_CODE },
		{ "pick", MP_PICK }, { "need", MP_NEED }, { "other", MP_OTHER }, { "server-bad", MP_OTHER }, { "qr-getting", MP_CODE },
		{ "qr-own", MP_CODE }, { "qr-silent", MP_CODE }, { "wait-approve", MP_WAIT }, { "ended", MP_ENDED }, { "ended-own", MP_ENDED },
		{ "card-failed", MP_FAILED },
	};
	size_t i;

	if (!k) return false;
	memset(v, 0, sizeof *v);
	v->a = a;
	v->svc = shot_service(&k);
	v->have[v->nhave++] = &meshsvc_tailscale;
	v->have[v->nhave++] = &meshsvc_meshnet;
	meshd_status(&v->st);
	snprintf(v->server, sizeof v->server, "%s", v->st.server);
	v->run = meshd_run();
	v->refused = v->st.why;
	v->at = MP_HOME;
	for (i = 0; i < sizeof AT / sizeof *AT; i++) if (!strcmp(AT[i].k, k)) v->at = AT[i].at;
	snprintf(v->pin, sizeof v->pin, "%s", pose_code("4821"));
	snprintf(v->typed, sizeof v->typed, "%s", pose_name("192.168.1.42/mesh"));
	if (!v->svc->by_link) snprintf(v->local, sizeof v->local, "%s", pose_name("zyperos-2.local/mesh"));
	snprintf(v->url, sizeof v->url, "%s", v->svc->by_link ? v->st.link : pose_name("http://192.168.1.42/mesh#4821Ab3_-xyzAb3_-xyzAb3_-0"));
	if (!strcmp(k, "home-many")) { v->sel = 5; v->first = 3; }
	if (!strcmp(k, "card")) v->sel = 3;
	view_draw(v, 0);
	if (!strcmp(k, "card") || !strcmp(k, "card-own") || !strcmp(k, "card-failed")) {
		menu_row rows[5];
		const char *heading = "";
		int n = card_build(v, rows, 4, &heading);

		ui_scrim(a->r, 0);
		menu_draw_styled(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a) }, heading, rows, n, 0);
	} else if (!strcmp(k, "signed-out")) {
		hometoast_sentences(TOASTART_NETWORK, TOAST_PLAIN, T(S_MESH_SIGNED_OUT), true);
	} else if (!strcmp(k, "bad")) {
		hometoast_sentences(TOASTART_KEY, TOAST_WARNING, T(v->svc->s_bad), true);
	} else if (!strcmp(k, "type") || !strcmp(k, "server-type")) {
		ui_scrim(a->r, 0);
		kb_preview(a->r, T(k[0] == 't' ? v->svc->s_token : S_MESH_SERVER_ADDRESS), "", 0, 0, 0);
	} else if (!strcmp(k, "server-bad")) {
		hometoast_sentences(TOASTART_SERVER, TOAST_WARNING, T(S_MESH_SERVER_BAD), true);
	}
	return true;
}
