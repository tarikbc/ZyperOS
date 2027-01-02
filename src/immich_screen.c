/* SPDX-License-Identifier: GPL-3.0-only */
/* Immich's screens. See src/immich_screen.h. */
#include "immich_screen.h"

#include "album_screen.h"
#include "aout_route.h"
#include "codepage.h"
#include "confirmq.h"
#include "device/desk.h"
#include "ds/layout.h"
#include "ds/mark.h"
#include "ds/page.h"
#include "hometoast.h"
#include "home.h"
#include "i18n.h"
#include "farvid.h"
#include "immichd.h"
#include "keyboard.h"
#include "levels.h"
#include "handname.h"
#include "mesh_screen.h"
#include "meshd.h"
#include "panel.h"
#include "pixelart.h"
#include "platform.h"
#include "posename.h"
#include "private.h"
#include "shelfbuild.h"
#include "spritetex.h"
#include "taskhold.h"
#include "theme.h"
#include "ui.h"
#include "uisound.h"
#include "usbdrive_screen.h"
#include "wifi.h"
#include "zyperdraw.h"

#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define NAME "Immich"
/* The albums the list can show to tick */
#define PICK_MAX 256

const char *shot_immich;
static bool g_network;

/* ---- the start and every pass ------------------------------------------- */

/* The devices of the player's private network, for the search (immf_where):
 * those that are on before those that are said to be off, since what is said
 * of them is old at times. On its way up it has none yet, or not all. */
static bool private_devices(unsigned *ip, int max, int *n, int *known, bool *settled)
{
	static mesh_status s;          /* 7 KB; one search at a time */

	*n = *known = 0;
	meshd_status(&s);
	*settled = s.state == MS_UP || s.state == MS_KNOWN_ONLY;
	if (meshd_run() != MR_RUN || (!*settled && s.state != MS_JOINING)) return false;
	*known = s.ndev;
	for (int on = 1; on >= 0; on--)
		for (int i = 0; i < s.ndev && *n < max; i++) {
			struct in_addr in;

			if (s.dev[i].online == on && inet_pton(AF_INET, s.dev[i].addr, &in) == 1) ip[(*n)++] = ntohl(in.s_addr);
		}
	return true;
}

/* One is on, or on its way up */
static bool network_on(void)
{
	mesh_status s;

	meshd_status(&s);
	return meshd_run() == MR_RUN && (s.state == MS_UP || s.state == MS_KNOWN_ONLY || s.state == MS_JOINING);
}

static bool private_named(const char *name, char *addr, size_t n)
{
	return mesh_device_named(name, addr, n, NULL) == MD_FOUND;
}

void immich_start(app *a)
{
	immichd_system sys[128];
	const char *f;
	int n = 0;

	for (int i = 0; i < a->sys.count && n < 128; i++)
		for (int k = 0; n < 128 && (f = lib_shelf_folder(a->sys.systems[i].home, a->sys.systems[i].folder, k, NULL)); k++)
			if (f[0]) sys[n++] = (immichd_system){ f, a->sys.systems[i].name };
	immichd_private_network(&(immichd_private){ mesh_carries, private_named, mesh_network, private_devices });
	immichd_init(handname(), sys, n);
	if (!shot_immich) farvid_init();
	if (shot_immich) {
		const char *k = shot_immich;

		/* "settings-busy", "row-busy", "tab-library-busy": the state is the last part */
		if (!strncmp(k, "settings-", 9)) k += 9;
		else if (!strncmp(k, "row-", 4)) k += 4;
		else if (!strncmp(k, "tab-library-", 12)) k += 12;
		immichd_shot(k);
		g_network = strcmp(k, "needs-wifi") != 0;
	}
}

/* The Wi-Fi it is on, "" for none */
static const char *wifi_name(char *out, int n)
{
	if (menu_wifi(out, n) != WIFI_CONNECTED) *out = '\0';
#ifdef ZYPEROS_DESK
	if (getenv("ZYPEROS_DESK_IMMICH_NET")) snprintf(out, (size_t)n, "Desk");
#endif
	return out;
}

/* While a page is up: a job of its own ends when the network changes */
static void wifi_tell(void)
{
	char wifi[IMMICHD_WIFI_MAX];

	if (!shot_immich) immichd_wifi(wifi_name(wifi, sizeof wifi));
}

void immich_tick(app *a, bool home)
{
	immichd_facts f;
	bool metered = false, charging = false;
	int pct = -1, moved;

	(void)a;
	/* What a handheld with no account pays: this */
	if (!immichd_on() || shot_immich) return;
	if (!battery_now(&pct, &charging)) pct = -1;   /* no reading is no low battery */
	/* Never by itself over a phone's own data */
	f.network = net_internet(&metered) || menu_wifi(NULL, 0) == WIFI_CONNECTED;
	if (metered) f.network = false;
#ifdef ZYPEROS_DESK
	/* tools/immich-walk-check.py: a network while this file is there */
	if (getenv("ZYPEROS_DESK_IMMICH_NET")) f.network = access(getenv("ZYPEROS_DESK_IMMICH_NET"), F_OK) == 0;
#endif
	wifi_name(f.wifi, sizeof f.wifi);
	f.charging = charging;
	f.battery = pct;
	if (immichd_tick(&f, home)) redraw_now();
	/* A first backup takes longer than Auto Off waits */
	if (immichd_moving(&moved)) task_note(TASK_IMMICH, plat_now_ms());
}

/* Whether there is a way to a server now, asked by the pages */
static bool online(void)
{
	if (shot_immich) return g_network;
#ifdef ZYPEROS_DESK
	if (getenv("ZYPEROS_DESK_IMMICH_NET")) return access(getenv("ZYPEROS_DESK_IMMICH_NET"), F_OK) == 0;
#endif
	return net_internet(NULL) || menu_wifi(NULL, 0) == WIFI_CONNECTED;
}

/* ---- MENU's row ---------------------------------------------------------- */

/* A radio to find a network with, or a network already */
static bool net_here(void)
{
	return plat_has_wifi() || online();
}

/* A connected account's settings open with no radio and no network too: the
 * backup is turned off and the account let go of there */
bool immich_row_live(void)
{
	return net_here() || immichd_on();
}

const char *immich_row_value(void)
{
	int done, total;

	if (!net_here()) return T(S_MENU_NEEDS_WIFI);
	if (!immichd_on()) return NULL;
	if (immichd_status(&done, &total) == IMMICHD_SIGN_IN) return T(S_SYSMENU_SIGN_IN_AGAIN);
	return immichd_backup() ? T(S_MENU_ON_TITLE) : T(S_IMMICH_ST_OFF);
}

void immich_status_words(char *out, size_t n, ui_glyph *mark)
{
	int done, total;
	immichd_state s = immichd_status(&done, &total);

	*out = '\0';
	*mark = s == IMMICHD_DONE || s == IMMICHD_SEEN ? UI_GLYPH_CLOUD_OK : s == IMMICHD_BUSY ? UI_GLYPH_CLOUD_UP : UI_GLYPH_CLOUD_OFF;
	switch (s) {
	case IMMICHD_OFF: break;
	case IMMICHD_DONE: snprintf(out, n, "%s", T(S_IMMICH_ST_DONE)); break;
	case IMMICHD_SEEN: {
		char when[64];

		album_when_words(immichd_seen_when(), when, sizeof when);
		snprintf(out, n, T(S_IMMICH_ST_SEEN), when);
		break;
	}
	/* Nobody knows, so nothing is said */
	case IMMICHD_UNSEEN: break;
	case IMMICHD_GONE: snprintf(out, n, TN(S_IMMICH_ST_GONE, total), total); break;
	case IMMICHD_BUSY: snprintf(out, n, T(S_IMMICH_ST_BUSY), done < total ? done + 1 : total, total); break;
	case IMMICHD_NO_NETWORK: snprintf(out, n, TN(S_IMMICH_ST_WIFI, total), total); break;
	case IMMICHD_BATTERY: snprintf(out, n, TN(S_IMMICH_ST_BATTERY, total), total); break;
	case IMMICHD_SCREEN: snprintf(out, n, TN(S_IMMICH_ST_SCREEN, total), total); break;
	case IMMICHD_AWAY:
		if (immichd_by_mesh()) snprintf(out, n, TN(S_IMMICH_ST_MESH, total), total);
		else snprintf(out, n, TN(S_IMMICH_ST_HOME, total), total);
		break;
	case IMMICHD_OTHER_NET: snprintf(out, n, "%s", T(S_IMMICH_ST_NET)); break;
	case IMMICHD_NO_SERVER: snprintf(out, n, TN(S_IMMICH_ST_SERVER, total), total); break;
	case IMMICHD_SIGN_IN: snprintf(out, n, "%s", T(S_SYSMENU_SIGN_IN_AGAIN)); break;
	case IMMICHD_OTHER_CARD: snprintf(out, n, "%s", T(S_IMMICH_ST_OTHER)); break;
	case IMMICHD_NEW_CARD: snprintf(out, n, "%s", T(S_IMMICH_ST_NEW)); break;
	case IMMICHD_NOT_TAKEN: snprintf(out, n, TN(S_IMMICH_ST_NOT_TAKEN, total), total); break;
	case IMMICHD_CARD: snprintf(out, n, "%s", T(S_IMMICH_ST_CARD)); break;
	}
}

/* ---- the pages ------------------------------------------------------------- */

static void home_message(app *a);

bool immich_net_question(app *a)
{
	char url[IMM_URL_MAX], at[IMM_URL_MAX], q[512];

	if (!immichd_net_ask()) return false;
	immichd_url(url, sizeof url);
	imm_url_short(url, at, sizeof at);
	cq_text(CQ_IMMICH_NET, q, sizeof q, private_name(at));
	/* Another network again while it was asked: that one has its own question */
	if (confirm_ask(a, CQ_IMMICH_NET, q)) immichd_net_yes();
	return true;
}

typedef enum { P_INTRO, P_NEED, P_FIND, P_WAIT, P_SHOW, P_ASK_ALBUMS, P_PICK, P_BACKUP, P_DONE, P_FAIL } page_no;
enum { SPR_ALL, SPR_SOME, SPR_NONE, SPR_SERVER, SPR_ADDRESS, SPR_SEND, SPR_KEEP, SPR_N };

#define DEVS 12
typedef struct {
	app *a;
	page_no page;
	unsigned at;                   /* when it came: a mark's dots start there */
	int sel;
	/* It was connected as this opened: What to Show Here is the whole of
	 * it, from the settings' Photos Here */
	bool was_on;
	char url[IMM_URL_MAX], typed[IMM_URL_MAX], email[128];
	char found[3][IMM_URL_MAX];
	int nfound;
	/* No server found: the private network's devices, those that are on first */
	struct { char name[64], typed[IMM_URL_MAX]; bool on; } dev[DEVS];
	int ndev;
	bool looking;
	immichd_job why;               /* P_FAIL's */
	char name[IMM_NAME_MAX];
	long photos;
	imm_album *alb;
	bool *tick;
	int nalb, top;
	immichd_show show;             /* chosen, and kept after P_BACKUP's answer */
	int fill_from;                 /* the list's fill, gliding from this y */
	unsigned fill_at;
	SDL_Texture *spr[SPR_N];
} pages;

/* The devices a server can be on, by the names the player gave them, for when
 * the search found none: a server at another port is one of them. A name that
 * is no name in an address, or is there twice, goes by its number. */
static void devices_take(pages *p, const mesh_status *s)
{
	p->ndev = 0;
	for (int on = 1; on >= 0; on--)
		for (int i = 0; i < s->ndev && p->ndev < DEVS; i++) {
			const mesh_device *d = &s->dev[i];
			char end[100], name[200], addr[16];

			if (d->online != on || !d->addr[0] || !strcmp(d->os, "ios") || !strcmp(d->os, "android")) continue;
			mesh_name_end(end, sizeof end);
			snprintf(name, sizeof name, "%s%s%s", d->name, d->net[0] ? "." : end, d->net);
			if (strspn(d->name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-") != strlen(d->name) ||
			    mesh_device_named(name, addr, sizeof addr, NULL) != MD_FOUND) snprintf(name, sizeof name, "%s", d->addr);
			p->dev[p->ndev].on = on;
			snprintf(p->dev[p->ndev].name, sizeof p->dev->name, "%s", d->name[0] ? d->name : d->addr);
			snprintf(p->dev[p->ndev++].typed, sizeof p->dev->typed, "%s:%d", name, IMM_PORT);
		}
}

/* The tiles of the search's page: the servers found, two at most, or the
 * devices; and Another Address */
static int find_tiles(const pages *p) { return (p->nfound ? p->nfound < 2 ? p->nfound : 2 : p->ndev) + 1; }

static void go(pages *p, page_no to)
{
	p->page = to;
	p->sel = 0;
	p->at = anim_now();
	p->fill_from = -1;
}

/* A line in the largest of these faces it fits in, cut past the smallest */
static void line_fit(SDL_Renderer *r, const char *s, int x, int cy, int room, int size, int least, int align, SDL_Color c)
{
	TTF_Font *f = ui_face_at(size, false);
	char fit[256];

	while (size > least && ui_text_width(f, s) > room) f = ui_face_at(size -= 3, false);
	ui_fit_text(f, s, fit, sizeof fit, room);
	ui_text(r, f, fit, x, ui_cap_y(f, cy), align, c);
}

/* Three dots at most, one after another, while something is waited for */
static void waiting_text(const pages *p, const char *s, char *out, size_t n)
{
	int dots = shot_immich ? 3 : (int)((anim_now() - p->at) / 400 % 4);

	snprintf(out, n, "%s%.*s", s, dots, "...");
}

static void body_line(pages *p, const ds_page_frame *pf, int i, ui_glyph g, const char *s)
{
	SDL_Renderer *r = p->a->r;
	int d = DS_IMMICH_LINE_MARK, x = pf->x0 + 40, cy = DS_IMMICH_LINES_Y + i * DS_IMMICH_LINE_H;

	ui_glyph_draw(r, g, x + d / 2, cy, d, ui_col(theme()->accent_ink, 255));
	line_fit(r, s, x + d + 22, cy, pf->x1 - x - d - 22, 37, 28, -1, UI_TEXT_SOFT);
}

typedef struct { const char *name, *sub; int spr; } tile;

static void sprite_draw(pages *p, int which, const SDL_Rect *room)
{
	static const struct { const char *const *rows; int w, h; } S[SPR_N] = {
		[SPR_ALL] = { PIXEL_THINGS_IMMICH_PHOTOS_ALL, PIXEL_THINGS_IMMICH_PHOTOS_ALL_W, PIXEL_THINGS_IMMICH_PHOTOS_ALL_H },
		[SPR_SOME] = { PIXEL_THINGS_IMMICH_PHOTOS_SOME, PIXEL_THINGS_IMMICH_PHOTOS_SOME_W, PIXEL_THINGS_IMMICH_PHOTOS_SOME_H },
		[SPR_NONE] = { PIXEL_THINGS_IMMICH_PHOTOS_NONE, PIXEL_THINGS_IMMICH_PHOTOS_NONE_W, PIXEL_THINGS_IMMICH_PHOTOS_NONE_H },
		[SPR_SERVER] = { PIXEL_THINGS_IMMICH_SERVER, PIXEL_THINGS_IMMICH_SERVER_W, PIXEL_THINGS_IMMICH_SERVER_H },
		[SPR_ADDRESS] = { PIXEL_THINGS_IMMICH_ADDRESS, PIXEL_THINGS_IMMICH_ADDRESS_W, PIXEL_THINGS_IMMICH_ADDRESS_H },
		[SPR_SEND] = { PIXEL_THINGS_IMMICH_SEND, PIXEL_THINGS_IMMICH_SEND_W, PIXEL_THINGS_IMMICH_SEND_H },
		[SPR_KEEP] = { PIXEL_THINGS_IMMICH_KEEP, PIXEL_THINGS_IMMICH_KEEP_W, PIXEL_THINGS_IMMICH_KEEP_H },
	};

	if (!p->spr[which]) p->spr[which] = sprite_texture(p->a->r, S[which].rows, S[which].w, S[which].h);
	sprite_draw_in(p->a->r, p->spr[which], S[which].w, S[which].h, 5, room);
}

/* Tiles side by side from inset to inset, the one under the cursor filled.
 * Three at most are seen, those around the one that is chosen, with its place
 * among all of them where there are more */
static void tiles_draw(pages *p, const ds_page_frame *pf, const tile *t, int all)
{
	SDL_Renderer *r = p->a->r;
	const ds_theme *th = theme();
	const int n = all < 3 ? all : 3, last = all - n, from = p->sel - 1 < 0 ? 0 : p->sel - 1 > last ? last : p->sel - 1;
	int gap = DS_IMMICH_TILE_GAP, w = (pf->x1 - pf->x0 - gap * (n - 1)) / n;

	if (all > n) {
		char place[24];

		snprintf(place, sizeof place, "%d / %d", p->sel + 1, all);
		line_fit(r, place, pf->x1, DS_IMMICH_TILES_Y - 34, 160, 28, 22, 1, UI_TEXT_SOFT);
	}
	t += from;
	for (int i = 0; i < n; i++) {
		SDL_Rect q = { pf->x0 + i * (w + gap), DS_IMMICH_TILES_Y, w, DS_IMMICH_TILE_H };
		SDL_Rect art = { q.x, q.y + 22, q.w, DS_IMMICH_ART_H };
		bool on = from + i == p->sel;

		if (on) {
			ui_round_rect(r, &q, DS_RADIUS_CARD, ui_col(th->accent, 255));
		} else {
			ui_round_rect(r, &q, DS_RADIUS_CARD, ui_col(th->edge, 255));
			ui_round_rect(r, &(SDL_Rect){ q.x + 3, q.y + 3, q.w - 6, q.h - 6 }, DS_RADIUS_CARD - 3, ui_col(th->surface, 255));
		}
		sprite_draw(p, t[i].spr, &art);
		line_fit(r, t[i].name, q.x + 24, q.y + 186, q.w - 48, 37, 25, -1, on ? ui_col(th->on_accent, 255) : UI_TEXT);
		line_fit(r, t[i].sub, q.x + 24, q.y + 230, q.w - 48, 28, 22, -1, on ? ui_col(th->on_accent, 255) : UI_TEXT_SOFT);
	}
}

/* The albums, each with its tick, and Done under them */
static int rows_seen(const ds_page_frame *pf)
{
	return (pf->line_y - pf->body_y + 20) / DS_IMMICH_ROW_H;
}

static void pick_draw(pages *p, const ds_page_frame *pf, unsigned now)
{
	SDL_Renderer *r = p->a->r;
	const ds_theme *th = theme();
	int h = DS_IMMICH_ROW_H, x0 = pf->x0 + 24, x1 = pf->x1 - 24, seen = rows_seen(pf), fy;
	float e = p->fill_from >= 0 && now - p->fill_at < DS_MS_QUICK ? ds_out((float)(now - p->fill_at) / DS_MS_QUICK) : 1;

	fy = pf->body_y + (p->sel - p->top) * h;
	if (e < 1) fy = p->fill_from + (int)((float)(fy - p->fill_from) * e);
	ui_round_rect(r, &(SDL_Rect){ x0, fy, x1 - x0, h }, DS_RADIUS_ROW, ui_col(th->accent, 255));
	for (int i = p->top; i <= p->nalb && i < p->top + seen; i++) {
		int cy = pf->body_y + (i - p->top) * h + h / 2;
		bool on = i == p->sel;
		SDL_Color c = on ? ui_col(th->on_accent, 255) : UI_TEXT_SOFT;

		line_fit(r, i < p->nalb ? p->alb[i].name : T(S_KEYBOARD_DONE), x0 + 24, cy, x1 - x0 - 110, 37, 31, -1, c);
		if (i < p->nalb) ds_switch(r, x1 - 44, cy, 32, UI_GLYPH_CHECK, p->tick[i]);
	}
}

static int ticked(const pages *p)
{
	int n = 0;

	for (int i = 0; i < p->nalb; i++) n += p->tick[i];
	return n;
}

static void account_line(pages *p, char *out, size_t n)
{
	char at[IMM_URL_MAX];

	if (p->photos >= 0) {
		int k = snprintf(out, n, "%s \xc2\xb7 ", p->name);

		snprintf(out + k, n - (size_t)k, TN(S_IMMICH_PHOTOS, (int)p->photos), (int)p->photos);
		return;
	}
	imm_url_short(p->url, at, sizeof at);
	snprintf(out, n, "%s \xc2\xb7 %s", p->name, at);
}

/* What it takes, for a player with no server, and the guide's section */
#define GUIDE "zyperos.com/immich"   /* site/_redirects */
static void need_draw(app *a, unsigned now)
{
	codepage p = { .title = T(S_MESH_NEED_HEADING), .sub = T(S_IMMICH_NEED_LINE), .qr = "https://" GUIDE, .open = true };
	char line[192];

	snprintf(line, sizeof line, T(S_MESH_COMPUTER_LINK), "");
	p.part[p.n++] = (codepage_part){ CODEPAGE_STEP, NULL, T(S_IMMICH_NEED_SERVER), NULL };
	p.part[p.n++] = (codepage_part){ CODEPAGE_STEP, NULL, T(S_IMMICH_NEED_ACCOUNT), NULL };
	p.part[p.n++] = (codepage_part){ CODEPAGE_STEP, NULL, T(S_IMMICH_NEED_THEN), NULL };
	p.part[p.n++] = (codepage_part){ CODEPAGE_LINK, line, GUIDE, NULL };
	p.legend = keyhints_legend((key_hint[]){ { "B", T(S_GAMES_BACK) } }, 1);
	codepage_draw(a, &p, now);
}

/* It has the server's name and says that device is not connected now */
static bool device_off(const char *url)
{
	char host[IMM_URL_MAX], addr[16];
	bool online = true;

	return imm_url_mesh(url, host, sizeof host) && mesh_device_named(host, addr, sizeof addr, &online) == MD_FOUND && !online;
}

static void page_draw(pages *p)
{
	app *a = p->a;
	unsigned now = anim_now();
	ds_page_frame pf;
	const char *head = NAME, *sub = NULL, *line = NULL, *K[3] = { "B" }, *W[3] = { T(S_GAMES_BACK) };
	char words[512], at[3][IMM_URL_MAX], key[160], keyline[256], stat[160], note[256];
	int nk = 1;
	ui_glyph g;

	/* A server's address, an account, the names of its albums: all but the
	 * first page and the one for a player with no server, which have none */
	if (p->page != P_INTRO && p->page != P_NEED) private_mark();
	if (p->page == P_NEED) {
		need_draw(a, now);
		return;
	}
	pf = codepage_ground(a);
	switch (p->page) {
	case P_INTRO:
		sub = T(S_IMMICH_INTRO_SUB);
		body_line(p, &pf, 0, UI_GLYPH_CLOUD_UP, T(S_IMMICH_INTRO_BACKUP));
		body_line(p, &pf, 1, UI_GLYPH_PICTURE, T(S_IMMICH_INTRO_PHOTOS));
		body_line(p, &pf, 2, UI_GLYPH_KEY, T(S_IMMICH_INTRO_ONCE));
		line = T(S_IMMICH_INTRO_OFF);
		K[nk] = "Y", W[nk++] = T(S_MESH_NEED_HEADING);
		K[nk] = "A", W[nk++] = T(S_KEYHINT_CONNECT);
		break;
	case P_NEED:
		break;
	case P_FIND:
		if (p->looking && !p->nfound) {
			waiting_text(p, T(S_IMMICH_LOOKING), words, sizeof words);
			sub = words;
			line = T(S_IMMICH_LOOKING_LINE);
		} else {
			tile t[DEVS + 1];
			int n = 0;

			/* Those that answered so far, while the others have their time */
			sub = T(p->nfound ? S_IMMICH_FOUND : S_IMMICH_NONE_HERE);
			if (p->looking) {
				waiting_text(p, sub, words, sizeof words);
				sub = words;
			}
			for (int i = 0; i < p->nfound && i < 2; i++) {
				imm_url_short(p->found[i], at[i], sizeof at[i]);
				t[n++] = (tile){ at[i], T(S_IMMICH_FOUND_HERE), SPR_SERVER };
			}
			for (int i = 0; !p->nfound && i < p->ndev; i++)
				t[n++] = (tile){ p->dev[i].name, T(p->dev[i].on ? S_MESH_ROW : S_ABOUT_NOT_CONNECTED), SPR_SERVER };
			t[n++] = (tile){ T(S_IMMICH_ANOTHER), T(S_IMMICH_ANOTHER_SUB), SPR_ADDRESS };
			tiles_draw(p, &pf, t, n);
			line = T(S_IMMICH_GREETING);
			if (!p->nfound) {
				snprintf(note, sizeof note, T(S_IMMICH_NONE_HERE_LINE), IMM_PORT);
				line = p->ndev ? T(S_IMMICH_NONE_HERE_PORT) : note;
			}
			K[nk] = "A", W[nk++] = T(S_KEYHINT_CHOOSE);
		}
		break;
	case P_WAIT:
		waiting_text(p, T(S_PANEL_SIGNING_IN), words, sizeof words);
		sub = words;
		line = T(S_IMMICH_SIGNING_LINE);
		W[0] = T(S_KEYHINT_STOP);
		break;
	case P_ASK_ALBUMS:
		head = T(S_IMMICH_PICK);
		waiting_text(p, T(S_ALBUM_READING), words, sizeof words);
		sub = words;
		break;
	case P_SHOW: {
		const tile t[3] = { { T(S_IMMICH_ALL), T(S_IMMICH_ALL_SUB), SPR_ALL }, { T(S_IMMICH_SOME), T(S_IMMICH_SOME_SUB), SPR_SOME },
		                    { T(S_IMMICH_NONE), T(S_IMMICH_NONE_SUB), SPR_NONE } };

		head = T(S_IMMICH_SHOW);
		account_line(p, words, sizeof words);
		sub = words;
		tiles_draw(p, &pf, t, 3);
		line = T(S_IMMICH_SHOW_LINE);
		K[nk] = "A", W[nk++] = T(S_KEYHINT_CHOOSE);
		break;
	}
	case P_PICK:
		head = T(S_IMMICH_PICK);
		if (p->nalb) {
			snprintf(words, sizeof words, "%d / %d", ticked(p), p->nalb);
			sub = words;
			pick_draw(p, &pf, now);
			if (p->sel < p->nalb) K[nk] = "START", W[nk++] = T(S_KEYBOARD_DONE);
			K[nk] = "A", W[nk++] = p->sel < p->nalb ? T(S_KEYHINT_CHOOSE) : T(S_KEYBOARD_DONE);
		} else {
			sub = T(S_IMMICH_PICK_NONE);
		}
		break;
	case P_BACKUP: {
		int files = immichd_to_send();
		const tile t[2] = { { T(S_IMMICH_SEND), files > 0 ? words : T(S_IMMICH_SEND_AFTER), SPR_SEND }, { T(S_IMMICH_NOT_NOW), T(S_IMMICH_NOT_NOW_SUB), SPR_KEEP } };

		head = T(S_IMMICH_BACK_UP);
		snprintf(words, sizeof words, T(S_IMMICH_SEND_NOW), files);
		sub = T(S_IMMICH_SEND_WHERE);
		tiles_draw(p, &pf, t, 2);
		line = T(S_IMMICH_SHOW_LINE);
		K[nk] = "A", W[nk++] = T(S_KEYHINT_CHOOSE);
		break;
	}
	case P_DONE:
		head = T(S_IMMICH_CONNECTED);
		imm_url_short(p->url, at[0], sizeof at[0]);
		snprintf(words, sizeof words, "%s \xc2\xb7 %s", p->name, at[0]);
		sub = words;
		immich_status_words(stat, sizeof stat, &g);
		body_line(p, &pf, 0, UI_GLYPH_CLOUD_UP, stat[0] ? stat : T(immichd_backup() ? S_IMMICH_BACK_UP : S_IMMICH_ST_OFF));
		body_line(p, &pf, 1, UI_GLYPH_PICTURE, T(immichd_shows() == IMMICHD_ALL ? S_IMMICH_SHOWS_ALL : immichd_shows() == IMMICHD_SOME ? S_IMMICH_SHOWS_SOME : S_IMMICH_SHOWS_NONE));
		immichd_key_name(key, sizeof key);
		snprintf(keyline, sizeof keyline, T(S_IMMICH_KEY_NAME), key);
		body_line(p, &pf, 2, UI_GLYPH_KEY, keyline);
		line = T(S_IMMICH_KEY_LINE);
		K[0] = "A", W[0] = T(S_KEYBOARD_DONE);
		break;
	case P_FAIL: {
		static const struct { immichd_job why; str_id head, todo; ui_glyph g; } F[] = {
			{ IMMICHD_J_NO_ANSWER, S_IMMICH_NO_ANSWER, S_IMMICH_NO_ANSWER_DO, UI_GLYPH_CLOUD_OFF },
			{ IMMICHD_J_WRONG, S_IMMICH_WRONG, S_IMMICH_WRONG_DO, UI_GLYPH_KEY },
			{ IMMICHD_J_OLD, S_IMMICH_OLD, S_IMMICH_OLD_DO, UI_GLYPH_CLOUD_OFF },
			{ IMMICHD_J_BAD_LOCK, S_IMMICH_LOCK, S_IMMICH_LOCK_DO, UI_GLYPH_KEY },
			{ IMMICHD_J_NOT_IMMICH, S_IMMICH_NOT_IMMICH, S_IMMICH_NO_ANSWER_DO, UI_GLYPH_CLOUD_OFF },
			{ IMMICHD_J_REFUSED, S_IMMICH_REFUSED, S_IMMICH_REFUSED_DO, UI_GLYPH_CLOUD_OFF },
		};
		size_t i = 0;

		while (i < sizeof F / sizeof *F - 1 && F[i].why != p->why) i++;
		head = T(F[i].head);
		imm_url_short(p->url, at[0], sizeof at[0]);
		sub = at[0];
		if (p->why == IMMICHD_J_OLD) {
			char v[24];

			immichd_server_version(v, sizeof v);
			snprintf(words, sizeof words, T(F[i].todo), v[0] ? v : "1");
		} else {
			snprintf(words, sizeof words, "%s", T(p->why == IMMICHD_J_NO_ANSWER && device_off(p->url) ? S_IMMICH_MESH_DEV_OFF : F[i].todo));
		}
		body_line(p, &pf, 0, F[i].g, words);
		line = T(S_IMMICH_NOTHING_CHANGED);
		K[nk] = "A", W[nk++] = T(S_UPDATE_TRY_AGAIN);
		break;
	}
	}
	codepage_head(a, head, sub, p->page == P_FAIL ? CODEPAGE_WARN : CODEPAGE_STILL, now);
	if (line) line_fit(a->r, line, ZYPEROS_SCREEN_W / 2, pf.line_y, pf.x1 - pf.x0, 28, 24, 0, UI_TEXT_SOFT);
	ds_page_foot(a->r, &pf, K, W, nk, DS_PAGE_FOOT_GAP, DS_PAGE_FOOT_GAP_TIGHT);
}

static void page_base(app *a, void *ctx)
{
	(void)a;
	page_draw(ctx);
}

/* ---- what a press does ------------------------------------------------------- */

static void wipe(char *s, size_t n)
{
	volatile char *v = s;

	while (n--) *v++ = 0;
}

/* The server's address typed: false when it was left */
/* A word that is the name of a device on the player's private network is that
 * device, and is kept with its end, which no name server is asked for */
static void private_word(pages *p)
{
	char word[IMM_URL_MAX], addr[16], end[100];
	mesh_found f;

	if (!imm_url_word(p->url, word, sizeof word)) return;
	f = mesh_device_named(word, addr, sizeof addr, NULL);
	mesh_name_end(end, sizeof end);
	if (f == MD_FOUND || f == MD_NO_ADDRESS || f == MD_TWO) imm_url_end(p->url, sizeof p->url, end);
}

static bool type_address(pages *p)
{
	app *a = p->a;

	for (;;) {
		kb_result k;

		kb_placeholder_next("photos.example.com");
		k = keyboard_prompt(a, T(S_IMMICH_ADDRESS), p->typed, (int)sizeof p->typed);
		if (k == KB_POWER) { power_off(a); return false; }
		if (k != KB_ACCEPT || !a->running) return false;
		if (imm_url(p->typed, p->url, sizeof p->url)) {
			private_word(p);
			return true;
		}
		uisound_play(DS_SOUND_DENY);
		hometoast_sentences(TOASTART_SERVER, TOAST_WARNING, T(imm_url_open(p->typed) ? S_IMMICH_OPEN_NET : S_IMMICH_ADDRESS_BAD), true);
		if (!a->running || g_menu_closing) return false;
	}
}

/* The email and the password, on one keyboard, and the sign-in begun: false
 * when they were left */
static bool type_account(pages *p)
{
	char pass[128] = "", wifi[IMMICHD_WIFI_MAX];
	kb_field f[2] = {
		{ .title = T(S_IMMICH_EMAIL), .buf = p->email, .cap = (int)sizeof p->email },
		{ .title = T(S_PANEL_PASSWORD), .buf = pass, .cap = (int)sizeof pass, .secret = true,
		  .hint = imm_url_plain(p->url) && !imm_iface(p->url) ? T(S_IMMICH_NO_LOCK) : NULL },
	};
	kb_result k;
	bool go_on;

	k = keyboard_prompt_fields(p->a, f, 2);
	go_on = k == KB_ACCEPT && p->a->running && p->email[0] && pass[0];
	if (go_on) immichd_sign_in(p->url, p->email, pass, wifi_name(wifi, sizeof wifi));
	wipe(pass, sizeof pass);
	if (k == KB_POWER) power_off(p->a);
	return go_on;
}

static void look_for_it(pages *p)
{
	go(p, P_FIND);
	p->looking = true;
	p->nfound = p->ndev = 0;
	meshd_need();
	immichd_find();
}

/* Why the private network does not reach the server */
static str_id why_not(const char *url)
{
	char host[IMM_URL_MAX], addr[16];
	struct in_addr in;

	if (!imm_url_mesh(url, host, sizeof host) || inet_pton(AF_INET, host, &in) == 1) return S_IMMICH_WHY_MESH;
	switch (mesh_device_named(host, addr, sizeof addr, NULL)) {
	case MD_NO_NETWORK: return S_IMMICH_MESH_NO_NET;
	case MD_UNKNOWN:    return S_IMMICH_MESH_UNKNOWN;
	case MD_NO_ADDRESS: return S_IMMICH_MESH_WAITS;
	case MD_TWO:        return S_IMMICH_MESH_TWO;
	case MD_FOUND:      break;
	}
	return S_IMMICH_WHY_MESH;
}

/* Whether a password may be typed for the server now; false, and why said.
 * One with no lock is used only on the Wi-Fi it is signed in on: on a network
 * with no name it would connect, and never be used. One inside the private
 * network is reached there alone. */
static bool way_there(pages *p)
{
	char wifi[IMMICHD_WIFI_MAX];
	const bool mesh = imm_iface(p->url) != NULL;

	if (mesh ? immichd_carried(p->url) : !imm_url_plain(p->url) || wifi_name(wifi, sizeof wifi)[0]) return true;
	uisound_play(DS_SOUND_DENY);
	if (mesh) hometoast_sentences(TOASTART_PADLOCK, TOAST_WARNING, T(why_not(p->url)), true);
	else say_needs_wifi();
	return false;
}

/* The keyboard, then the sign-in; left, back to what the search found */
static void ask_account(pages *p)
{
	if (!way_there(p)) {
		go(p, p->nfound || p->ndev ? P_FIND : P_INTRO);
		return;
	}
	if (type_account(p)) go(p, P_WAIT);
	else if (p->nfound || p->ndev) go(p, P_FIND);
	else go(p, P_INTRO);
}

static void ask_address(pages *p)
{
	if (type_address(p)) ask_account(p);
	else if (p->nfound || p->ndev) go(p, P_FIND);
	else go(p, P_INTRO);
}

static bool albums_take(pages *p)
{
	if (!p->alb && (!(p->alb = calloc(PICK_MAX, sizeof *p->alb)) || !(p->tick = calloc(PICK_MAX, sizeof *p->tick)))) return false;
	p->nalb = immichd_albums(p->alb, PICK_MAX);
	if (p->nalb < 0) { p->nalb = 0; return false; }
	for (int i = 0; i < p->nalb; i++) p->tick[i] = p->was_on && immichd_chosen(p->alb[i].id);
	return true;
}

/* What shows is chosen, and with a new account whether its backup is on:
 * kept, and with a new account the account too */
static bool keep(pages *p, immichd_show s, bool backup)
{
	char (*id)[IMM_ID_MAX] = calloc(PICK_MAX, sizeof *id);
	int n = 0;

	if (!id) return false;
	for (int i = 0; s == IMMICHD_SOME && i < p->nalb; i++)
		if (p->tick[i]) memcpy(id[n++], p->alb[i].id, IMM_ID_MAX);
	if (p->was_on) immichd_set_shows(s, (const char (*)[IMM_ID_MAX])id, n);
	else immichd_connect(s, (const char (*)[IMM_ID_MAX])id, n, backup);
	free(id);
	return true;
}

/* What shows is chosen; false when that was all, and the pages close. An
 * account that is new here is asked about its backup first: nothing of the
 * card is sent before that answer. */
static bool chosen(pages *p, immichd_show s)
{
	if (!p->was_on && immichd_to_send() >= 0) {
		p->show = s;
		go(p, P_BACKUP);
		return true;
	}
	keep(p, s, false);
	if (p->was_on) return false;
	go(p, P_DONE);
	return true;
}

/* The tile beside it, of `n` */
static void tile_step(pages *p, int side, int n)
{
	in_state *in = &p->a->in;
	int to = p->sel + side;

	if (to < 0 || to >= n) {
		if (in->pressed[IN_LEFT] || in->pressed[IN_RIGHT]) uisound_play(DS_SOUND_EDGE);
		return;
	}
	step_sound(p->a, side < 0 ? IN_LEFT : IN_RIGHT, p->sel, to);
	p->sel = to;
}

static void pick_step(pages *p, in_button b)
{
	ds_page_frame pf = ds_page_frame_of(true);
	int to = list_step_heard(p->a, b, p->nalb + 1, p->sel), seen = rows_seen(&pf);

	if (to == p->sel) return;
	p->fill_from = pf.body_y + (p->sel - p->top) * DS_IMMICH_ROW_H;
	p->fill_at = anim_now();
	p->sel = to;
	if (to < p->top) p->top = to;
	if (to >= p->top + seen) p->top = to - seen + 1;
}

/* This pass's keys; false when the pages close */
static bool page_keys(pages *p)
{
	app *a = p->a;
	in_state *in = &a->in;
	bool ok = in->pressed[IN_ACCEPT], back = in->pressed[IN_BACK];
	int side = in_repeat(in, IN_LEFT) ? -1 : in_repeat(in, IN_RIGHT) ? 1 : 0, ud;

	/* X does nothing on these pages, nor does Y but on the first: said, as anywhere */
	if (in->pressed[IN_X] || (in->pressed[IN_Y] && p->page != P_INTRO)) {
		uisound_play(DS_SOUND_DENY);
		return true;
	}
	if (back && p->page != P_DONE) uisound_play(DS_SOUND_BACK);
	switch (p->page) {
	case P_INTRO:
		if (back) return false;
		if (in->pressed[IN_Y]) {
			uisound_play(DS_SOUND_ACCEPT);
			go(p, P_NEED);
			return true;
		}
		if (!ok) return true;
		if (!online()) {
			uisound_play(DS_SOUND_DENY);
			say_needs_wifi();
			return true;
		}
		uisound_play(DS_SOUND_ACCEPT);
		look_for_it(p);
		return true;
	case P_NEED:
		if (back) go(p, P_INTRO);
		else if (ok) uisound_play(DS_SOUND_DENY);
		return true;
	case P_FIND: {
		const int n = find_tiles(p);

		if (back) { go(p, P_INTRO); return true; }
		if (p->looking && !p->nfound) return true;
		if (side) {
			tile_step(p, side, n);
		} else if (ok) {
			uisound_play(DS_SOUND_ACCEPT);
			if (!p->nfound && p->sel < p->ndev) snprintf(p->typed, sizeof p->typed, "%s", p->dev[p->sel].typed);
			if (!p->nfound || p->sel == n - 1) { ask_address(p); return true; }
			snprintf(p->url, sizeof p->url, "%s", p->found[p->sel]);
			ask_account(p);
		}
		return true;
	}
	case P_WAIT:
	case P_ASK_ALBUMS:
		if (back) immichd_job_stop();
		return true;
	case P_SHOW:
		if (back) {
			if (p->was_on) return false;
			/* Not wanted after all: the key it made goes again */
			immichd_forget();
			go(p, P_INTRO);
			return true;
		}
		if (side) {
			tile_step(p, side, 3);
		} else if (ok) {
			uisound_play(DS_SOUND_ACCEPT);
			if (p->sel == 1) {
				if (p->was_on && immichd_away()) { home_message(a); return true; }
				if (p->was_on) { immichd_albums_ask(); go(p, P_ASK_ALBUMS); }
				else { albums_take(p); go(p, P_PICK); }
				p->top = 0;
				return true;
			}
			return chosen(p, p->sel == 0 ? IMMICHD_ALL : IMMICHD_NONE);
		}
		return true;
	case P_PICK:
		if (back) { go(p, P_SHOW); p->sel = 1; return true; }
		if ((ud = in_repeat_axis(in, IN_UP, IN_DOWN))) {
			if (p->nalb) pick_step(p, ud < 0 ? IN_UP : IN_DOWN);
		} else if ((ok && p->sel == p->nalb) || in->pressed[IN_START]) {
			/* None ticked is None, which has a tile of its own */
			if (!ticked(p)) { uisound_play(DS_SOUND_DENY); return true; }
			uisound_play(DS_SOUND_ACCEPT);
			return chosen(p, IMMICHD_SOME);
		} else if (ok) {
			p->tick[p->sel] = !p->tick[p->sel];
			uisound_play(DS_SOUND_ACCEPT);
		}
		return true;
	case P_BACKUP:
		if (back) {
			/* To what was chosen, as it was left */
			go(p, p->show == IMMICHD_SOME ? P_PICK : P_SHOW);
			p->sel = p->show == IMMICHD_SOME ? p->nalb : (int)p->show;
		} else if (side) {
			tile_step(p, side, 2);
		} else if (ok) {
			uisound_play(DS_SOUND_ACCEPT);
			keep(p, p->show, p->sel == 0);
			go(p, P_DONE);
		}
		return true;
	case P_DONE:
		if (!ok && !back) return true;
		uisound_play(DS_SOUND_ACCEPT);
		return false;
	case P_FAIL:
		if (back) { go(p, P_INTRO); return true; }
		if (!ok) return true;
		uisound_play(DS_SOUND_ACCEPT);
		/* From where it went wrong, with what was typed */
		if (p->why == IMMICHD_J_WRONG || p->why == IMMICHD_J_REFUSED) ask_account(p);
		else if (p->typed[0]) ask_address(p);
		else look_for_it(p);
		return true;
	}
	return true;
}

/* What came by itself: the search's end, the sign-in's */
static void page_news(pages *p)
{
	if (p->page == P_FIND && p->looking) {
		const int had = p->nfound;

		p->nfound = immichd_found(p->found, 3, &p->looking);
		/* One more: Another Address, which it may be on, moves on */
		if (had && had < 2 && p->sel == had) p->sel = p->nfound < 2 ? p->nfound : 2;
		/* With a private network on, the page says what was asked first */
		if (!p->looking && !p->nfound) {
			static mesh_status s;

			if (!network_on()) { ask_address(p); return; }
			meshd_status(&s);
			devices_take(p, &s);
		}
	} else if (p->page == P_WAIT) {
		immichd_job j = immichd_job_now();

		if (j == IMMICHD_J_WORKING) return;
		if (j == IMMICHD_J_DONE) {
			immichd_signed(p->name, sizeof p->name, &p->photos);
			uisound_play(DS_SOUND_ACCEPT);
			go(p, P_SHOW);
			if (immichd_on()) p->sel = (int)immichd_shows();
		} else if (j == IMMICHD_J_STOPPED) {
			go(p, P_INTRO);
		} else if (!immichd_carried(p->url)) {
			/* The private network went under it, which is what to say */
			go(p, p->nfound || p->ndev ? P_FIND : P_INTRO);
			way_there(p);
		} else {
			uisound_play(DS_SOUND_DENY);
			go(p, P_FAIL);
			p->why = j;
		}
	} else if (p->page == P_ASK_ALBUMS) {
		immichd_job j = immichd_job_now();

		if (j == IMMICHD_J_WORKING) return;
		if (j == IMMICHD_J_DONE && albums_take(p)) {
			go(p, P_PICK);
			return;
		}
		go(p, P_SHOW);
		p->sel = 1;
		if (j == IMMICHD_J_STOPPED) return;
		uisound_play(DS_SOUND_DENY);
		hometoast_about(TOASTART_SERVER, TOAST_FAILED, T(S_IMMICH_NO_REPLY), T(S_IMMICH_NO_ANSWER_DO), true);
	}
}

#ifdef ZYPEROS_DESK
static void page_note(const pages *p)
{
	static const char *const WORD[P_FAIL + 1] = { "Immich", "Immich Need", "Immich Find", "Immich Signing In", "Immich Show", "Immich Albums", "Immich Pick", "Immich Back Up", "Immich Connected", "Immich Failed" };
	static const char *const SHOW[] = { "all", "some", "none" };
	char at[IMM_URL_MAX] = "";

	if (p->page == P_FIND && p->sel < p->nfound) imm_url_short(p->found[p->sel], at, sizeof at);
	desk_note_focus(p->page == P_FIND && p->looking && !p->nfound ? "Immich Looking" : WORD[p->page], p->sel,
	                p->page == P_SHOW ? SHOW[p->sel] : p->page == P_BACKUP ? p->sel ? "not now" : "back up" : p->page == P_PICK ? p->sel < p->nalb ? p->alb[p->sel].name : "Done"
	                : p->page == P_FIND ? at[0] ? at : p->looking && !p->nfound ? "" : !p->nfound && p->sel < p->ndev ? p->dev[p->sel].name : "another" : "");
}
#endif

/* The pages from `at` until they close */
static void pages_run(app *a, page_no at)
{
	pages *p = calloc(1, sizeof *p);
	void (*was_page)(app *, void *) = g_base_page;
	void *was_ctx = g_base_ctx;
	bool going = true;
	int base;

	if (!p) return;
	p->a = a;
	p->photos = -1;
	p->was_on = at == P_SHOW;
	if (immichd_on()) {
		immichd_url(p->url, sizeof p->url);
		immichd_name(p->name, sizeof p->name);
	}
	go(p, at);
	if (at == P_SHOW) p->sel = (int)immichd_shows();
	base = panel_base();
	g_base_page = page_base;
	g_base_ctx = p;
	/* Signed out by the server: the keyboard at once, for the same one */
	if (at == P_WAIT) going = way_there(p) && type_account(p);
	while (going && !want_quit && a->running) {
		plat_input_poll(&a->in);
		wifi_tell();
		mp4_poll();
		aout_apply(false);
		if (a->in.quit_requested) { a->running = false; break; }
		if (plat_display_changed()) { display_handoff(a); break; }
		if (a->in.pressed[IN_POWER] || idle_due(a)) { power_off(a); break; }
		/* From the search for the server to the last choice an account is being
		 * connected, and its key is not kept yet; not so for what one that is
		 * connected shows, from its settings */
		page_select(a, &(select_page){ .stay = !p->was_on && p->page != P_INTRO && p->page != P_NEED && p->page != P_DONE && p->page != P_FAIL });
		levels_keys(&a->in, BOOST_HIDE);
		if (menu_leaving(a) && menu_closing()) break;
		if (!page_keys(p)) break;
		if (g_menu_closing || !a->running) break;
		page_news(p);
		if (g_menu_closing || !a->running) break;
		tick_tint(a);
		tick_theme(a);
		page_draw(p);
#ifdef ZYPEROS_DESK
		page_note(p);
#endif
		panel_leave_draw(a, 0);
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(16);
	}
	/* However it was left (B, MENU, POWER, a launcher that ends): a key made
	 * and not kept goes again. Nothing where there is none, as when these
	 * are the settings' pages of an account that is connected. */
	immichd_forget();
	mm_close(base, anim_now(), 0, g_menu_closing);
	g_base_page = was_page;
	g_base_ctx = was_ctx;
	for (int i = 0; i < SPR_N; i++)
		if (p->spr[i]) SDL_DestroyTexture(p->spr[i]);
	free(p->alb);
	free(p->tick);
	free(p);
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}

/* ---- the settings --------------------------------------------------------------- */

enum { ROW_ACCOUNT, ROW_BACKUP, ROW_STATUS, ROW_NOW, ROW_SHOW, ROW_OFF, SET_ROWS };
typedef struct {
	unsigned char sound[SET_ROWS];
	char name[IMM_NAME_MAX], status[160];
} settings;

static bool signed_out(void)
{
	int done, total;

	return immichd_status(&done, &total) == IMMICHD_SIGN_IN;
}

static int set_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	static const str_id SHOW[] = { S_IMMICH_ALL, S_IMMICH_SOME, S_IMMICH_NONE };
	settings *s = ctx;
	ui_glyph g;

	(void)max;
	*heading = NAME;
	/* Disconnect's end: nothing is left to set */
	if (!immichd_on()) return 0;
	immichd_name(s->name, sizeof s->name);
	immich_status_words(s->status, sizeof s->status, &g);
	memset(s->sound, 0, sizeof s->sound);
	s->sound[ROW_ACCOUNT] = signed_out() ? 0 : MENU_SND_NO_A;
	s->sound[ROW_BACKUP] = MENU_SND_RING;
	s->sound[ROW_STATUS] = 0;
	rows[ROW_ACCOUNT] = (menu_row){ T(S_SYSMENU_SS_ACCOUNT), signed_out() ? T(S_SYSMENU_SIGN_IN_AGAIN) : private_name(s->name), true };
	rows[ROW_BACKUP] = (menu_row){ T(S_IMMICH_BACK_UP), immichd_backup() ? T(S_MENU_ON_TITLE) : T(S_MENU_OFF_TITLE), true };
	rows[ROW_STATUS] = (menu_row){ T(S_SYSMENU_STATUS), s->status[0] ? s->status : T(immichd_backup() ? S_MENU_ON_TITLE : S_MENU_OFF_TITLE), true };
	rows[ROW_NOW] = (menu_row){ T(S_IMMICH_BACK_UP_NOW), NULL, immichd_backup() };
	rows[ROW_SHOW] = (menu_row){ T(S_IMMICH_PHOTOS_HERE), T(SHOW[immichd_shows()]), true };
	rows[ROW_OFF] = (menu_row){ T(S_KEYHINT_DISCONNECT), NULL, true };
	return SET_ROWS;
}

/* The key taken off the server while a toast says so, then what came of it */
static void disconnect(app *a)
{
	char key[160], said[360];

	immichd_key_name(key, sizeof key);
	immichd_disconnect();
	while (immichd_job_now() == IMMICHD_J_WORKING && a->running && !want_quit) {
		wifi_tell();
		wait_toast(a, TOASTART_SERVER, T(S_IMMICH_DISCONNECTING));
		plat_input_poll(&a->in);
		levels_keys(&a->in, BOOST_HIDE);
		ui_frame_rest(50);
	}
	if (immichd_job_now() == IMMICHD_J_NO_ANSWER) {
		snprintf(said, sizeof said, T(S_IMMICH_KEY_LEFT), private_name(key));
		hometoast_say(TOASTART_KEY, TOAST_WARNING, said, true);
	} else {
		uisound_play(DS_SOUND_ACCEPT);
		hometoast_sentences(TOASTART_SERVER, TOAST_PLAIN, T(S_IMMICH_DISCONNECTED), true);
	}
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}

/* On another network than an account with no lock is kept to: why nothing
 * goes, and where it does */
static void home_message(app *a)
{
	char home[IMMICHD_WIFI_MAX], said[360];

	if (immich_net_question(a)) return;
	if (immichd_by_mesh()) { hometoast_sentences(TOASTART_PADLOCK, TOAST_WARNING, T(S_IMMICH_WHY_MESH), true); return; }
	immichd_home(home, sizeof home);
	snprintf(said, sizeof said, T(S_IMMICH_WHY_HOME), home[0] ? private_name(home) : "-");
	hometoast_say(TOASTART_WIFI_0, TOAST_WARNING, said, true);
}

/* The card waits for the player's yes */
static bool asks_card(void)
{
	int d, t;
	const immichd_state s = immichd_status(&d, &t);

	return s == IMMICHD_OTHER_CARD || s == IMMICHD_NEW_CARD;
}

/* What was backed up and is not in Immich any more: sent again on the
 * player's yes, but for what is in its trash, which only Immich gives back */
static void gone_open(app *a)
{
	int trash, n = immichd_gone(&trash);
	char q[256];

	if (n > trash) {
		cq_text(CQ_IMMICH_GONE, q, sizeof q, n - trash);
		if (confirm_ask(a, CQ_IMMICH_GONE, q)) immichd_send_gone();
		return;
	}
	snprintf(q, sizeof q, TN(S_IMMICH_GONE_TRASH, trash), trash);
	hometoast_sentences(TOASTART_TRASH, TOAST_PLAIN, q, true);
}

/* A on Status: what can be done about it, or why it is so */
static void status_open(app *a)
{
	char q[256], name[IMM_NAME_MAX];
	int d, t;
	const immichd_state s = immichd_status(&d, &t);
	const cq_id ask = s == IMMICHD_NEW_CARD ? CQ_IMMICH_NEW_CARD : CQ_IMMICH_CARD;

	switch (s) {
	case IMMICHD_OTHER_CARD:
	case IMMICHD_NEW_CARD:
		immichd_name(name, sizeof name);
		cq_text(ask, q, sizeof q, private_name(name));
		if (confirm_ask(a, ask, q)) immichd_take_card();
		break;
	case IMMICHD_SIGN_IN: pages_run(a, P_WAIT); break;
	case IMMICHD_NOT_TAKEN: hometoast_sentences(TOASTART_CAMERA, TOAST_FAILED, T(S_IMMICH_WHY_NOT_TAKEN), true); break;
	case IMMICHD_AWAY:
	case IMMICHD_OTHER_NET: home_message(a); break;
	case IMMICHD_NO_SERVER: hometoast_sentences(TOASTART_SERVER, TOAST_FAILED, T(S_IMMICH_WHY_SERVER), true); break;
	case IMMICHD_GONE: gone_open(a); break;
	default: uisound_play(DS_SOUND_DENY); break;
	}
}

static menu_result set_key(app *a, void *ctx, in_button key, int sel)
{
	(void)ctx;
	if (sel == ROW_BACKUP && (key == IN_LEFT || key == IN_RIGHT || key == IN_ACCEPT)) {
		immichd_set_backup(!immichd_backup());
		return MENU_CHANGED;
	}
	if (key != IN_ACCEPT) return MENU_STAY;
	switch (sel) {
	case ROW_ACCOUNT:
		if (signed_out()) pages_run(a, P_WAIT);
		break;
	case ROW_STATUS: status_open(a); break;
	case ROW_NOW:
		if (!immichd_backup()) return MENU_STAY;
		if (!online()) { uisound_play(DS_SOUND_DENY); say_needs_wifi(); break; }
		if (immichd_away()) { uisound_play(DS_SOUND_DENY); home_message(a); break; }
		/* A card that is not backed up before the player says so: asked here too */
		if (asks_card()) { status_open(a); break; }
		immichd_now();
		break;
	case ROW_SHOW: pages_run(a, P_SHOW); break;
	case ROW_OFF: {
		char q[256];

		cq_text(CQ_IMMICH_DISCONNECT, q, sizeof q);
		if (!confirm_ask(a, CQ_IMMICH_DISCONNECT, q)) break;
		disconnect(a);
		return MENU_DONE;
	}
	default: break;
	}
	return MENU_CHANGED;
}

static void row_open(app *a)
{
	static settings s;

	if (!immich_row_live()) {
		uisound_play(DS_SOUND_DENY);
		say_needs_wifi();
		return;
	}
	if (!immichd_on()) {
		pages_run(a, P_INTRO);
		if (!immichd_on() || g_menu_closing || !a->running) return;
	}
	memset(&s, 0, sizeof s);
	immichd_hold(true);
	menu_run(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a), .sound = s.sound }, set_build, set_key, &s);
}

void immich_row_open(app *a)
{
	bool was = immichd_on() && immichd_shows() != IMMICHD_NONE;

	row_open(a);
	/* Album comes to the home with the server's photos, and goes with them
	 * from a card that has no picture. Album's own page sees to it itself. */
	if (!g_base_page && a->running && was != (immichd_on() && immichd_shows() != IMMICHD_NONE)) refresh_shots_shelf(a);
}

/* ---- shots ------------------------------------------------------------------------ */

bool immich_shot(app *a, const char *k)
{
	static pages p;
	static const struct { const char *kind; page_no page; immichd_job why; } PAGE[] = {
		{ "intro", P_INTRO, 0 }, { "need", P_NEED, 0 }, { "looking", P_FIND, 0 }, { "found", P_FIND, 0 }, { "none-here", P_FIND, 0 }, { "none-here-one", P_FIND, 0 }, { "none-here-many", P_FIND, 0 }, { "keyboard", P_FIND, 0 }, { "keyboard-address", P_FIND, 0 }, { "signing", P_WAIT, 0 }, { "show", P_SHOW, 0 }, { "show-one", P_SHOW, 0 },
		{ "pick", P_PICK, 0 }, { "pick-none", P_PICK, 0 }, { "backup", P_BACKUP, 0 }, { "backup-none", P_BACKUP, 0 }, { "connected", P_DONE, 0 }, { "fail-no-answer", P_FAIL, IMMICHD_J_NO_ANSWER },
		{ "fail-wrong", P_FAIL, IMMICHD_J_WRONG }, { "fail-old", P_FAIL, IMMICHD_J_OLD }, { "fail-lock", P_FAIL, IMMICHD_J_BAD_LOCK },
		{ "fail-not-immich", P_FAIL, IMMICHD_J_NOT_IMMICH }, { "fail-refused", P_FAIL, IMMICHD_J_REFUSED },
	};

	if (!strncmp(k, "row-", 4) || !strncmp(k, "tab-", 4)) return false;
	/* What it says, each as its screen does */
	if (!strncmp(k, "said-", 5)) {
		static const struct { const char *kind; toastart_id art; toast_tone tone; str_id id; } S[] = {
			{ "address", TOASTART_SERVER, TOAST_WARNING, S_IMMICH_ADDRESS_BAD },
			{ "open-net", TOASTART_SERVER, TOAST_WARNING, S_IMMICH_OPEN_NET },
			{ "mesh", TOASTART_PADLOCK, TOAST_WARNING, S_IMMICH_WHY_MESH },
			{ "mesh-unknown", TOASTART_PADLOCK, TOAST_WARNING, S_IMMICH_MESH_UNKNOWN },
			{ "mesh-no-net", TOASTART_PADLOCK, TOAST_WARNING, S_IMMICH_MESH_NO_NET },
			{ "mesh-waits", TOASTART_PADLOCK, TOAST_WARNING, S_IMMICH_MESH_WAITS },
			{ "mesh-two", TOASTART_PADLOCK, TOAST_WARNING, S_IMMICH_MESH_TWO },
			{ "not-taken", TOASTART_CAMERA, TOAST_FAILED, S_IMMICH_WHY_NOT_TAKEN },
			{ "no-server", TOASTART_SERVER, TOAST_FAILED, S_IMMICH_WHY_SERVER },
			{ "home", TOASTART_WIFI_0, TOAST_WARNING, S_IMMICH_WHY_HOME },
			{ "key-left", TOASTART_KEY, TOAST_WARNING, S_IMMICH_KEY_LEFT },
			{ "not-saved", TOASTART_CAMERA, TOAST_FAILED, S_IMMICH_NOT_SAVED },
			{ "disconnecting", TOASTART_SERVER, TOAST_PLAIN, S_IMMICH_DISCONNECTING },
			{ "disconnected", TOASTART_SERVER, TOAST_PLAIN, S_IMMICH_DISCONNECTED },
			{ "saved", TOASTART_CAMERA, TOAST_DONE, S_IMMICH_SAVED },
		};

		for (size_t i = 0; i < sizeof S / sizeof *S; i++) {
			char key[160], said[400];

			if (strcmp(k + 5, S[i].kind)) continue;
			if (S[i].id == S_IMMICH_WHY_HOME) immichd_home(key, sizeof key);
			else immichd_key_name(key, sizeof key);
			snprintf(said, sizeof said, T(S[i].id), private_name(key));
			hometoast_sentences(S[i].art, S[i].tone, said, true);
			draw_shelf(a);
		}
		return true;
	}
	if (!strncmp(k, "settings", 8)) {
		static settings s;
		menu_row rows[SET_ROWS];
		const char *heading;
		int n = set_build(&s, rows, SET_ROWS, &heading);

		draw_shelf(a);
		ui_scrim(a->r, 0);
		menu_draw(a, heading, rows, n, ROW_STATUS, menu_std_width(a), MENU_ZYPEROS);
		return true;
	}
	for (size_t i = 0; i < sizeof PAGE / sizeof *PAGE; i++) {
		if (strcmp(k, PAGE[i].kind)) continue;
		if (!p.a) {
			p.a = a;
			go(&p, PAGE[i].page);
			p.why = PAGE[i].why;
			immichd_url(p.url, sizeof p.url);
			immichd_signed(p.name, sizeof p.name, &p.photos);
			p.nfound = immichd_found(p.found, 3, &p.looking);
			p.looking = !strcmp(k, "looking");
			if (p.looking || !strncmp(k, "none-here", 9)) p.nfound = 0;
			if (!strncmp(k, "none-here-", 10)) {
				const char *const NAME_[] = { pose_name("den-pc"), pose_name("home-server"), pose_name("laptop"), pose_name("nas") };

				p.ndev = !strcmp(k, "none-here-one") ? 1 : 4;
				for (int j = 0; j < p.ndev; j++) {
					snprintf(p.dev[j].name, sizeof p.dev[j].name, "%s", NAME_[j]);
					p.dev[j].on = j < 3;
				}
			}
			albums_take(&p);
			if (!strcmp(k, "pick-none")) p.nalb = 0;
			for (int j = 0; j < p.nalb; j++) p.tick[j] = j < 2;
			p.sel = PAGE[i].page == P_PICK && p.nalb ? 1 : 0;
		}
		page_draw(&p);
		if (!strcmp(k, "keyboard")) {
			kb_placeholder_next(T(S_IMMICH_NO_LOCK));
			ui_scrim(a->r, 0);
			kb_preview(a->r, T(S_PANEL_PASSWORD), "", 0, 2, 4);
		} else if (!strcmp(k, "keyboard-address")) {
			kb_placeholder_next("photos.example.com");
			ui_scrim(a->r, 0);
			kb_preview(a->r, T(S_IMMICH_ADDRESS), "", 0, 0, 0);
		}
		return true;
	}
	return false;
}
