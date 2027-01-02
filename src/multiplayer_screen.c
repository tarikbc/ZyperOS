/* SPDX-License-Identifier: GPL-3.0-only */
#include "multiplayer_screen.h"
#include "hometoast.h"
#include "multiplayer_panel.h"
#include "captive.h"
#include "codepage.h"
#include "usbport.h"
#include "aout_route.h"
#include "card2_shelf.h"
#include "ctl_channel.h"
#include "devmode_screen.h"
#include "ds/pixelmark.h"
#include "keyhints.h"
#include "shareusb.h"
#include "game_menu.h"
#include "mp4c.h"
#include "multiplayer_flow.h"
#include "linked_screen.h"
#include "multiplayer_local.h"
#include "panel.h"
#include "platform.h"
#include "posename.h"
#include "private.h"
#include "share_screen.h"
#include "sharecable.h"
#include "sys_menu.h"
#include "uisound.h"
#include "webway.h"
#include "wipe.h"
#include "hotspotuse.h"
#include "ingame_screen.h"
#include "quickart.h"
#include "quickart_tex.h"
#include "levels.h"
#include "handname.h"
#include "shareview_screen.h"
#include "sshlink.h"
#include "sharetv.h"
#include "zyperdraw.h"
#include "zypernet/launcher/device.h"
#include "zypernet/launcher/page.h"
#ifdef ZYPEROS_DESK
#include "device/desk.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

const char *multiplayer_preview;

/* What is under these pages: the paused game's picture and its menu, or the
 * shelf, with nothing set. */
typedef struct { SDL_Texture *bg; const menu_style *style; void *ctx; } mp_under;

/* Two consoles of their own that find each other by radio: the browser then
 * runs the second one, where a shared console sends it the picture. */
static bool by_radio(const mp_session *s)
{
	return s->profile && s->profile->transport == MP_RADIO;
}

static void flush_buttons(app *a)
{
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}

/* The page never draws or waits on a network operation. The same panel
 * levels, motions, input clock and button sounds as Share Games. */
static bool input(app *a, bool *power, bool transferring)
{
	plat_input_poll(&a->in);
	mp4_poll();
	ui_sounds_follow();
	levels_keys(&a->in, BOOST_HIDE);
	if (a->in.quit_requested) a->running = false;
	if (!a->running || want_quit || (g_in_game_menu && plat_resident_stop_asked())) return false;
	if (a->in.pressed[IN_POWER] || (transferring ? idle_due_home(a) : idle_due(a))) {
		*power = true;
		return false;
	}
	if (menu_leaving(a)) return false;
	return true;
}

static void backdrop(app *a, float k)
{
	tick_tint(a);
	draw_shelf(a);
	ui_scrim_k(a->r, 0, k);
}

static void over(app *a, SDL_Texture *bg, float k)
{
	if (bg || g_in_game_menu || g_ctl_game.paused) paused_backdrop(a, bg, k);
	else backdrop(a, k);
}

static void show(app *a)
{
	plat_draw_osd(a->r);
	plat_present();
	ui_frame_rest(8);
}

/* The two handhelds in the system's pixel art carry the role, and the
 * cable's data direction never changes who controls player one. */
static int ways(bool phone)
{
	return phone ? 3 : 2 + MP_INTERNET_ROOM;
}

/* `line`: what a match does to the games that are there. The press that
 * follows a connection is the host's last one. */
static void choices(app *a, SDL_Texture *bg, bool connection, bool host, bool phone, const char *line, int sel, float k)
{
	static const int roles[] = { DS_PIXELMARK_SEND, DS_PIXELMARK_RECEIVE };
	enum { WAYS_MAX = 3, NOTES_MAX = 3 };   /* `line`, the way's own and the keys */
	menu_row rows[WAYS_MAX + NOTES_MAX];
	over(a, bg, k);
	if (connection) {
		const int marks[] = { QUICKART_MARK + quickart_at("wifi-3"), QUICKART_MARK + quickart_at("cable"),
		                      QUICKART_MARK + quickart_at(phone ? "hotspot" : "globe") };
		const int count = ways(phone);
		int n = count;
		rows[0] = (menu_row){ T(phone ? S_MENU_WIFI : S_MULTIPLAYER_WIRELESS), phone ? T(S_MULTIPLAYER_TRUSTED) : NULL, true };
		rows[1] = (menu_row){ T(S_QUICKRADIO_USB_CABLE), phone ? T(S_MULTIPLAYER_WEB_CABLE) : NULL, true };
		rows[2] = phone ? (menu_row){ T(S_SYSMENU_HOTSPOT), T(S_SCREENSHARE_WAY_HOT), true }
		                : (menu_row){ T(S_MULTIPLAYER_INTERNET), T(S_MULTIPLAYER_PRIVATE), true };
		const char *note = rows[sel].value;
		for (int i = 0; i < count; i++) rows[i].value = NULL;
		if (line) rows[n++] = MENU_NOTE(line);
		if (note || line) rows[n++] = MENU_NOTE(note ? note : "");
		rows[n++] = MENU_NOTE(list_hints(T(S_KEYHINT_CLOSE)));
		tiles_show(a, PANEL_LIST, T(phone ? S_MULTIPLAYER_PHONE : host ? S_LINK_HOST : S_LINK_JOIN), rows, n, marks, count, sel);
	} else {
		rows[0] = (menu_row){ T(S_LINK_HOST), NULL, true };
		rows[1] = (menu_row){ T(S_LINK_JOIN), NULL, true };
		rows[2] = MENU_NOTE(T(sel ? S_MULTIPLAYER_JOIN : S_MULTIPLAYER_HOST));
		rows[3] = MENU_NOTE(line ? line : T(S_MULTIPLAYER_GAMES));
		rows[4] = MENU_NOTE(tiles_hints(T(S_KEYHINT_CLOSE_TILES)));
		tiles_show(a, PANEL_TILES, T(S_MULTIPLAYER_ROW), rows, 5, roles, 2, sel);
	}
#ifdef ZYPEROS_DESK
	desk_note_focus(T(S_MULTIPLAYER_ROW), sel, rows[sel].label);
	desk_note_line(line);
#endif
}

static int choose(app *a, SDL_Texture *bg, bool connection, bool host, bool phone, const char *line, int sel, bool *power)
{
	int lv = panel_open(), result = -1;
	bool shown = false;
	float k;

	flush_buttons(a);
	while (input(a, power, false)) {
		const in_button up = connection ? IN_UP : IN_LEFT;
		const in_button down = connection ? IN_DOWN : IN_RIGHT;
		int d = in_repeat_axis(&a->in, up, down);
		if (d) {
			const int count = connection ? ways(phone) : 2;
			int next = sel + d;
			if (connection && a->in.pressed[d < 0 ? up : down]) next = (next + count) % count;
			if (next < 0 || next >= count) next = sel;
			step_sound(a, d < 0 ? up : down, sel, next);
			sel = next;
		}
		if (shown && a->in.pressed[IN_ACCEPT]) {
			uisound_play(DS_SOUND_ACCEPT);
			result = sel;
			break;
		}
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		choices(a, bg, connection, host, phone, line, sel, k);
		show(a);
		shown = snap_shown() == lv;
	}
	panel_close(a, lv, !a->running);
	return result;
}

static const char *failure(mp_error err)
{
	switch (err) {
	case MP_INCOMPATIBLE: return T(S_MULTIPLAYER_CORE);
	case MP_VERSION: return T(S_MULTIPLAYER_VERSION);
	case MP_NETWORK: return T(S_MULTIPLAYER_FAILED);
	case MP_NO_OWN: return T(S_MULTIPLAYER_NO_OWN);
	case MP_CONTENT: return T(S_MULTIPLAYER_CONTENT);
	case MP_DECLINED: return T(S_MULTIPLAYER_CLOSED);
	default: return T(S_SYNC_START_FAILED);
	}
}

/* The game that a match between two handhelds finds here. `over`: it runs,
 * held under the page. `own`: its system, where each player has their own save
 * in a match (zn_own_saves), NULL for none. `here`: a Game Boy's on the core
 * with the cable, where it goes on as it is. On another core, and on a DS, it
 * starts again from its save. */
typedef struct { bool over; const mp_profile *own; bool here; } mp_solo;

/* How the page reaches the other device, beside the session itself. */
typedef struct {
	bool waits;        /* the link is not up yet */
	bool hot;          /* it is the handheld's own hotspot... */
	bool network;      /* ...whose network the phone joins first */
	bool cable, numeric;
	bool playing;      /* the game already runs with this player in it */
	mp_solo solo;      /* what a match does to the game that is here */
	const char *name;  /* the handheld's ready name on it, NULL for none. To another handheld its own
	                    * name, as that one's list has it */
	const char *joins; /* the Wi-Fi network that comes back after the hotspot */
	/* Two handhelds over Wi-Fi */
	const zn_near *near;  /* a guest that has picked nobody yet: who it can join */
	const char *picked, *kind;   /* the one it picked, and match_kind's words for it */
	bool own;             /* the host's own network, for this match */
} mp_way;

/* The hotspot's network and its password, or a shot's */
static menu_row hot_network(void)
{
#ifdef ZYPEROS_DESK
	if (multiplayer_preview) return (menu_row){ pose_name("ZyperOS-4268"), pose_name("10249376"), false };
#endif
	return (menu_row){ hotspot_ssid(), hotspot_password(), false };
}

static const char *hot_code(void)
{
#ifdef ZYPEROS_DESK
	static char code[160];
	if (multiplayer_preview) {
		captive_wifi_qr(code, sizeof code, hot_network().label, hot_network().value);
		return code;
	}
#endif
	return hotspot_qr_text();
}

/* The browser joins through File Transfer's real code page. The fragment
 * authenticates the WebSocket and never belongs on the address line.
 * On a Wi-Fi network that leads to zyperos.com the code is the page there,
 * which sends a phone that needs no secure page on to the handheld's. Our own
 * hotspot has no internet and a computer on the cable needs none: there the
 * code is the handheld's page, until a phone asks for the other one. The
 * address with its PIN stays under each of them. */
static void phone_code(app *a, const mp_session *s, const mp_way *w)
{
	char address[64];
	const bool pin = s->pin[0] != 0;
	/* On the handheld's own network and on the cable there is no PIN, and the
	 * address alone opens the page. On Wi-Fi with none left, after too many
	 * wrong ones, only the code does, and the page says how to get another. */
	const bool typed = pin || w->hot || w->cable;
	mp_address(s, w->numeric ? NULL : w->name, address, sizeof address);
	key_hint keys[2];
	int n = 0;
	codepage page = { .title = T(S_MULTIPLAYER_PHONE), .state = CODEPAGE_WAITS,
	                  .sub = T(w->network ? S_MESH_WAITING : s->asked ? S_MULTIPLAYER_WEB_IPHONE : pin ? S_MULTIPLAYER_WEB_SCAN : S_MESH_STEP_PHONE),
	                  .qr = w->network ? hot_code() : mp_code(s) };
	if (w->network) {
		const menu_row net = hot_network();
		page.part[page.n++] = (codepage_part){ CODEPAGE_NAME, T(S_HOTPANEL_NETWORK), net.label, NULL };
		page.part[page.n++] = (codepage_part){ CODEPAGE_NAME, T(S_PANEL_PASSWORD), net.value, NULL };
		page.part[page.n++] = (codepage_part){ CODEPAGE_WORDS, NULL, T(S_MESH_STEP_PHONE), NULL };
		keys[n++] = (key_hint){ "A", T(S_KEYHINT_CONNECT) };
	} else {
		const codepage_part at = { CODEPAGE_ADDRESS, T(S_SCREENSHARE_ADDRESS), address, NULL };
		const codepage_part note = { CODEPAGE_WORDS, NULL, T(S_MULTIPLAYER_TRUSTED), NULL };
		if (!pin && w->cable) page.sub = T(S_HARE_WAITING);
		/* The address to the tile's top and the note to its foot, the PIN
		 * between them. With none the two are one group, its words first
		 * (hotfit_group). */
		if (pin) {
			page.part[page.n++] = at;
			page.part[page.n++] = (codepage_part){ CODEPAGE_CELLS, T(S_MULTIPLAYER_PIN), s->pin, NULL };
		}
		if (s->asked) page.part[page.n++] = (codepage_part){ CODEPAGE_WORDS, NULL, T(S_MULTIPLAYER_WEB_FIRST), NULL };
		if (!typed) page.part[page.n++] = (codepage_part){ CODEPAGE_WORDS, NULL, T(S_MULTIPLAYER_PIN_OVER), NULL };
		page.part[page.n++] = note;
		if (!pin && typed) page.part[page.n++] = at;
		if (typed && w->name) keys[n++] = (key_hint){ "Y", w->numeric ? w->name : T(S_MULTIPLAYER_IP) };
	}
	keys[n++] = (key_hint){ "B", T(S_KEYHINT_STOP) };
	page.legend = keyhints_legend(keys, n);
	codepage_show(a, &page);
}

/* The game that is here can be this handheld's in a match with that host: a
 * Game Boy's with any other one's, and a DS's with a DS */
static bool brings(const mp_solo *g, const mp_profile *with)
{
	return g->own && (!with || g->own == with || (g->own->cable && with->cable));
}

/* What a match between two handhelds does to the games and the saves there
 * are. `with`: the host's system, NULL while a guest knows none. */
static const char *match_kind(const mp_solo *g, const mp_profile *with)
{
	if (brings(g, with)) return T(g->here ? S_MULTIPLAYER_OWN_SAVES : S_MULTIPLAYER_OWN_AGAIN);
	if (with && with->cable) return T(S_MULTIPLAYER_OWN_COPY);
	/* A DS host's game is looked for on this card, and plays from its own save */
	const bool temporary = with && !zn_own_saves(with);
	if (g->over) return T(temporary ? S_MULTIPLAYER_CLOSES : S_MULTIPLAYER_CLOSES_FIRST);
	return T(temporary ? S_MULTIPLAYER_MATCH : S_MULTIPLAYER_EITHER);
}

/* The same once the two have met: of this session */
static const char *session_kind(const mp_solo *g, const mp_session *s)
{
	if (!zn_own_saves(s->profile)) return match_kind(g, s->profile);
	/* A guest that is still looking for the game among its own */
	if (s->own == MP_COPY && s->stage == MP_CHECK) return NULL;
	if (s->own == MP_COPY) return T(g->over ? S_MULTIPLAYER_CLOSES : S_MULTIPLAYER_MATCH);
	return T(s->own == MP_OWN && brings(g, s->profile) && !g->here ? S_MULTIPLAYER_OWN_AGAIN : S_MULTIPLAYER_OWN_SAVES);
}

static void status(app *a, SDL_Texture *bg, const mp_session *s, const mp_way *w, float k)
{
	const bool hot = w->hot, radio = by_radio(s);
	menu_row rows[MP_FIRST + 2 * ZN_NEAR_MAX] = {0};     /* two for each handheld of the list (multiplayer_panel.h) */
	const char *heading = T(S_MULTIPLAYER_ROW), *sub = NULL, *one = NULL, *two = NULL;
	const char *art = s->internet ? "globe" : "wifi-3";
	const char *code = NULL, *game = NULL, *tag = s->profile ? s->profile->tag : NULL;
	unsigned look = s->phone ? MP_PAGE_PHONE : 0;
	key_hint keys[2];
	char size[48], all[48], countdown[160], path[384], step[192], joins[160], with[96];
	int n = 0, used = MP_FIRST;

	over(a, bg, k);
	if (s->stage == MP_SCAN) { phone_code(a, s, w); return; }
	/* Connections opens Join directly. Use the actual translated tab and
	 * row names, including the physical MENU glyph on each handheld. */
	if (s->stage == MP_WAIT && s->host && !s->phone && (!w->waits || w->cable)) {
		char menu[160];
		snprintf(menu, sizeof menu, "MENU > %s > %s", T(S_SYSMENU_TAB_CONNECTIONS), T(S_MULTIPLAYER_ROW));
		snprintf(path, sizeof path, T(S_MULTIPLAYER_OTHER), menu);
		const char *dest = T(s->internet ? S_MULTIPLAYER_INTERNET : w->cable ? S_QUICKRADIO_USB_CABLE : S_MULTIPLAYER_WIRELESS);
		snprintf(step, sizeof step, T(S_MULTIPLAYER_NEXT), dest);
		rows[MP_GUEST] = (menu_row){ path, step, false };
	}
	const bool list = w->near && w->near->count && s->stage < MP_ERROR;
	if (list) {
		heading = T(S_MULTIPLAYER_WIRELESS);
		sub = T(S_LINK_PICK);
		one = match_kind(&w->solo, w->near->host[w->near->selected].profile);
		look = MP_PAGE_ROOMS | MP_PAGE_WAIT;
		for (unsigned i = 0; i < w->near->count && i < ZN_NEAR_MAX; i++) {
			const zn_host *h = &w->near->host[i];
			const int owner = sys_at_tag(a, h->profile->tag);
			rows[used++] = (menu_row){ h->name, NULL, true };
			/* It says its game once it is joined */
			rows[used++] = (menu_row){ h->profile->tag, owner >= 0 ? a->sys.systems[owner].name : h->profile->tag, false };
		}
		keys[n++] = (key_hint){ "A", T(S_LINK_JOIN) };
	} else if (w->picked && s->stage == MP_WAIT) {
		snprintf(with, sizeof with, T(S_LINK_JOINING), w->picked);
		sub = with;
		look |= MP_PAGE_WAIT;
		one = w->kind;
	} else if (w->waits && w->own) {
		sub = T(S_LINK_STARTING);
		look |= MP_PAGE_WAIT;
		game = w->name, tag = NULL;
	} else if (w->waits && w->joins) {
		snprintf(joins, sizeof joins, T(S_MULTIPLAYER_JOINING), w->joins);
		sub = *w->joins ? joins : T(S_MULTIPLAYER_NETWORK);
		look |= MP_PAGE_WAIT;
	} else if (w->waits) {
		sub = T(hot ? S_XFER_STARTING_HOTSPOT : s->phone ? S_MULTIPLAYER_WEB_CABLE : S_MULTIPLAYER_CABLE);
		art = hot ? "hotspot" : "cable";
		look |= MP_PAGE_WAIT;
	} else switch (s->stage) {
	case MP_SCAN: break;
	case MP_WAIT:
		look |= MP_PAGE_WAIT;
		if (s->phone) {
			sub = T(S_SHARE_CHECKING);
			game = s->title;
			art = "chip";
		} else if (s->host && s->internet && *s->code) {
			heading = T(S_MULTIPLAYER_INVITE);
			sub = T(S_MULTIPLAYER_TELL);
			code = s->code;
			look |= MP_PAGE_PRIVATE;
		} else if (s->host) {
			sub = T(S_MULTIPLAYER_WAITS);
			game = w->name, tag = NULL;
			if (w->cable) art = "cable";
		} else {
			sub = T(S_MULTIPLAYER_LOOKING);
			if (w->cable) art = "cable";
			one = T(S_MULTIPLAYER_JOIN_WAIT);
		}
		if (s->version) two = T(S_MULTIPLAYER_VERSION);
		break;
	case MP_PAIR:
		sub = T(S_MULTIPLAYER_PAIR);
		code = s->code;
		art = "padlock";
		look |= MP_PAGE_LIVE | MP_PAGE_PRIVATE;
		one = match_kind(&w->solo, s->host ? s->profile : NULL);
		if (s->internet) two = T(S_MULTIPLAYER_LAG);
		keys[n++] = (key_hint){ "A", T(S_SYNC_HINT_SAME) };
		break;
	case MP_SEND:
		sub = T(S_MULTIPLAYER_SEND);
		sys_menu_bytes(s->bytes, size, sizeof size);
		game = s->title;
		art = "share-games";
		look |= MP_PAGE_LIVE;
		one = size;
		two = T(S_MULTIPLAYER_WEB_COPY);
		keys[n++] = (key_hint){ "A", T(S_SHARE_SEND) };
		break;
	case MP_LOBBY:
	case MP_START:
		sub = T(s->stage == MP_LOBBY ? S_MULTIPLAYER_LOBBY : S_MULTIPLAYER_STARTING);
		game = s->title;
		art = radio || !(hot || w->cable) ? "wifi-3" : hot ? "hotspot" : "cable";
		look |= MP_PAGE_LIVE;
		if (radio) one = T(S_MULTIPLAYER_RADIO);
		if (w->playing) keys[n++] = (key_hint){ "A", T(S_MULTIPLAYER_PROCEED) };
		else if (s->stage == MP_LOBBY) {
			unsigned elapsed = mp_elapsed(s, plat_now_ms());
			if (elapsed >= DS_MS_HOLD_DEMO) elapsed = DS_MS_HOLD_DEMO - 1;
			snprintf(countdown, sizeof countdown, T(S_MULTIPLAYER_START_IN), (int)((DS_MS_HOLD_DEMO - elapsed + 999) / 1000));
			two = countdown;
			look |= MP_PAGE_COUNT | (elapsed << MP_TIME_SHIFT);
			keys[n++] = (key_hint){ "A", T(S_KEYHINT_START) };
		} else look |= MP_PAGE_WAIT;
		break;
	case MP_CHECK:
	case MP_TRANSFER:
	case MP_READY:
	case MP_CABLED:
		sub = T(s->stage == MP_CHECK ? S_SHARE_CHECKING : s->stage == MP_TRANSFER ? S_MULTIPLAYER_TRANSFER : S_MULTIPLAYER_STARTING);
		if (!s->phone && s->stage == MP_CHECK && *s->other) {
			snprintf(with, sizeof with, T(S_MULTIPLAYER_WITH), s->other);
			sub = with;
		}
		look |= MP_PAGE_WAIT | MP_PAGE_LIVE;
		art = s->stage >= MP_READY ? radio ? "wifi-3" : "check" : "transfer";
		game = s->title;
		if (radio && s->stage == MP_READY) one = T(S_MULTIPLAYER_RADIO);
		else one = s->phone && !radio ? T(S_MULTIPLAYER_TEMPORARY) : session_kind(&w->solo, s);
		if (!s->phone && s->stage == MP_TRANSFER) {
			sys_menu_bytes(s->copied, size, sizeof size);
			sys_menu_bytes(s->bytes, all, sizeof all);
			snprintf(with, sizeof with, T(S_SHARE_OF), size, all);
			two = with;
			look |= MP_PAGE_BAR | (unsigned)((uint64_t)MP_BAR_FULL * s->copied / s->bytes) << MP_TIME_SHIFT;
		}
		break;
	case MP_IDLE:   /* nothing could start */
	case MP_ERROR:
		sub = failure(s->error);
		art = "link-lost";
		look |= MP_PAGE_WARN;
		one = T(S_MULTIPLAYER_TEMPORARY);
		break;
	}
	keys[n++] = (key_hint){ "B", T(s->stage >= MP_ERROR ? S_KEYHINT_CLOSE : s->stage == MP_LOBBY && !w->playing ? S_PANEL_CANCEL : S_KEYHINT_STOP) };
	rows[MP_HEAD] = (menu_row){ sub, keyhints_legend(keys, n), false };
	rows[MP_GAME] = (menu_row){ game, tag, false };
	rows[MP_NOTE] = (menu_row){ one, two, false };
	rows[MP_ART] = (menu_row){ art, code, false };
	panel_show(a, PANEL_MULTIPLAYER, heading, rows, used, list ? (int)w->near->selected : 0, 0, look, NULL, false, 0, NULL);
#ifdef ZYPEROS_DESK
	desk_note_focus(heading, list ? (int)w->near->selected : -1, sub);
	desk_note_line(one);
#endif
}

/* Connections > Join has no selected cartridge. Give the helper only
 * eligible local games. No path comes from the remote player. */
static bool library_index(void *ctx, int fd)
{
	app *a = ctx;
	int copy = dup(fd);
	if (copy < 0) return false;
	FILE *out = fdopen(copy, "w");
	if (!out) { close(copy); return false; }
	bool ok = true;
	for (int i = 0; i < a->sys.count && ok; i++) {
		const system_cfg *s = &a->sys.systems[i];
		if (!mp_system(s->tag)) continue;
		sysview *v = &a->view[i];
		for (int j = 0; j < sys_games(v)->count; j++) {
			const game_entry *g = sys_game(v, j);
			if (!mp_supported(s->tag, g->file) || strpbrk(g->file, "\t\r\n")) continue;
			const char *root = game_roms_root(s, g), *folder = game_folder(s, g);
			if (!root || *root != '/' || !folder || strpbrk(folder, "\t\r\n")) continue;
			if (fprintf(out, "%s\t%s/%s/%s\n", s->tag, root, folder, g->file) < 0) {
				ok = false;
				break;
			}
		}
	}
	return fclose(out) == 0 && ok;
}

/* Only one room owns a live broker and its network. A solo game stays paused
 * through setup. Its clean STOP transfers play, never a second connection, a
 * second copy of the cartridge or a second prompt. */
void multiplayer_room_close(app *a, mp_room *room)
{
	mp_end(&room->session);
	/* The saved networks back on the guest's Wi-Fi: programs to wait for */
	if (room->path.way == ZN_WAY_OWN && !room->path.host) wait_toast(a, TOASTART_WIFI_3, T(S_LINK_STOPPING_WAIT));
	zn_path_close(&room->path);
	*room = MP_NO_ROOM;
}

/* A session as it is asked for: this handheld's game, none for a guest that
 * brings none, and how the other one is reached */
typedef struct {
	bool host;
	const char *tag, *rom;
	const game_entry *game;    /* the host's, on the shelf */
	mp_solo solo;
	const mp_route *route;
	const char *back;          /* the one that a guest joins by itself once it is there */
} mp_plan;

static bool game_path(const system_cfg *s, const game_entry *g, char *out, size_t n)
{
	const int len = snprintf(out, n, "%s/%s/%s", game_roms_root(s, g), game_folder(s, g), g->file);
	return len > 0 && (size_t)len < n;
}

/* The game of this system that is at `rom`, a path of library_index's or the
 * page's own game */
static const game_entry *game_at(app *a, const char *tag, const char *rom)
{
	const int i = sys_at_tag(a, tag);
	char at[LIB_PATH * 3];

	for (int j = 0; i >= 0 && j < sys_games(&a->view[i])->count; j++) {
		const game_entry *g = sys_game(&a->view[i], j);
		if (game_path(&a->sys.systems[i], g, at, sizeof at) && !strcmp(at, rom)) return g;
	}
	return NULL;
}

/* Why there is no match: a start that failed, or what is in its way */
static void no_match(toast_tone tone, const char *why)
{
	hometoast_sentences(TOASTART_TWO_HANDHELDS, tone, why, true);
}

/* Why there is none after all with a handheld that was there. No press is
 * answered by it: the wait as the room closes goes before it, not in its place. */
static void none_after_all(toast_tone tone, const char *why)
{
	hometoast_sentences(TOASTART_TWO_HANDHELDS, tone, why, false);
}

/* A USB controller is wanted, and none is plugged in */
static void no_usb_pad(void)
{
	hometoast_sentences(TOASTART_PAD, TOAST_WARNING, T(S_MULTIPLAYER_SAID_USB), true);
}

/* Nothing of this handheld's is held under the page, or all of it is over: the
 * match, or for two Game Boys the player's own game. */
static void room_start(app *a, mp_room *room, const game_entry *game, const char *rom)
{
	const mp_session *s = &room->session;
	char found[LIB_PATH * 3];

	if (s->own > MP_OWN) rom = mp_found(s, found, sizeof found) ? found : NULL;
	/* A DS guest's own game, whose save it plays from */
	if (by_radio(s) && !s->host) game = s->own == MP_COPY || !rom ? NULL : game_at(a, s->profile->tag, rom);
	if (s->own != MP_COPY && (!rom || (by_radio(s) && !game)))
		none_after_all(TOAST_FAILED, T(S_MULTIPLAYER_SAID_CONTENT));
	else if (!s->profile->cable || s->own == MP_COPY) multiplayer_wireless(a, room, game);
	else linked_start(a, room, rom);
}

static void fresh_draw(app *a, SDL_Texture *bg, bool restart, mp_action mode,
                       const char *title, const char *tag, float k);

/* Why this way cannot be taken, NULL when it can: a browser's (`phone`), or
 * another handheld's. Nothing starts before the player has chosen it. */
static const char *link_error(zn_way way, bool phone)
{
	char ip[16];
	if (share_busy() || g_xs.on) return g_xs.on ? T(S_SHARE_BUSY_TRANSFER) : share_busy_text();
	if (way == ZN_WAY_CABLE) {
		if (phone ? !shareusb_available() : !sharecable_port_can()) return T(S_MULTIPLAYER_NO_USB);
	} else if (way == ZN_WAY_HOTSPOT) {
		if (share_holds_radio() || screenshare_running() ||
		    (sshlink_running() == SSHLINK_NET && sshlink_sessions() > 0)) return T(S_MULTIPLAYER_BUSY);
		if (!hotspot_available()) return T(S_XFER_SAID_HOTSPOT_FAILED);
	} else if (way == ZN_WAY_OWN) return zn_own_problem();
	else if (!webway_net_addr(ip, sizeof ip)) return T(S_MULTIPLAYER_SAID_NETWORK);
	return NULL;
}

/* The code page's keys: Y for the address by number or by name, and on the
 * hotspot A, or a phone that joined it, for the page's own code. */
static void code_keys(app *a, const mp_session *s, mp_way *w, bool shown)
{
	if (s->stage != MP_SCAN) return;
	if (w->network) {
		if (hotspot_phones() <= 0 && !(shown && a->in.pressed[IN_ACCEPT])) return;
		w->network = false;
		uisound_play(DS_SOUND_ACCEPT);
	} else if (shown && w->name && a->in.pressed[IN_Y] && (s->pin[0] || w->hot || w->cable)) {
		w->numeric = !w->numeric;
		uisound_play(DS_SOUND_MOVE);
	}
}

/* Two handhelds over Wireless, beside the session itself. The host makes a
 * network of its own for the match, whatever Wi-Fi either of them is on, and
 * the guest looks for such networks until it has picked one. */
typedef struct {
	bool on, looks;
	char picked[24];
	const char *kind;          /* match_kind's words for that one */
	zn_near near;
} wireless_way;

static mp_session session_new(bool host, const mp_route *route)
{
	return (mp_session){ .host = host, .fd = -1, .phone = route->web != NULL, .internet = route->relay != NULL };
}

static bool host_own(zn_path *path, const char *tag)
{
	zn_own net;
	return zn_own_name(mp_system(tag), handname(), &net) && zn_path_own(path, &net, true, plat_now_ms());
}

/* The handheld under the cursor: its network is joined */
static void guest_pick(wireless_way *air, zn_path *path, const mp_plan *plan)
{
	const zn_host h = air->near.host[air->near.selected];
	zn_path_own(path, &h.own, false, plat_now_ms());    /* a failure is the page's to say */
	air->looks = false;
	air->kind = match_kind(&plan->solo, h.profile);
	snprintf(air->picked, sizeof air->picked, "%s", h.name);
}

/* `keep`: the room goes there, at MP_READY with a game to end first and at
 * MP_CABLED with the game that is here in it. Without it the match is over as
 * this returns. */
static bool session(app *a, const mp_under *under, mp_room *keep, const mp_plan *plan, bool *power)
{
	const mp_route *route = plan->route;
	const bool host = plan->host;
	const char *tag = plan->tag;
	SDL_Texture *bg = under->bg;
	mp_session s = session_new(host, route);
	const bool phone = s.phone;
	zn_path path = { .way = ZN_WAY_NONE };
	wireless_way air = { .on = route->way == ZN_WAY_OWN, .looks = route->way == ZN_WAY_OWN && !host };
	bool launched = false, started = false, shown = false, listed = false;
	const char *back = plan->back;
	float k;
	int lv = panel_open();
	mp_consent consent = { .needed = phone && keep != NULL };

	mp_way w = { .hot = route->way == ZN_WAY_HOTSPOT, .cable = route->way == ZN_WAY_CABLE,
	             .network = phone && route->way == ZN_WAY_HOTSPOT, .solo = plan->solo,
	             .name = phone ? NULL : route->name };
	if (!(air.looks || (air.on ? host_own(&path, tag) : zn_path_open(&path, route->way, !phone, plat_now_ms())))) {
		zn_path_close(&path);
		panel_close(a, lv, true);
		no_match(TOAST_FAILED, T(w.hot ? S_XFER_SAID_HOTSPOT_FAILED : air.on ? S_MULTIPLAYER_NO_OWN : S_MULTIPLAYER_NO_USB));
		return false;
	}
	zn_match_way(&path);
	multiplayer_panel_fresh();
	flush_buttons(a);
	while (input(a, power, s.stage == MP_TRANSFER)) {
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);          /* the way with it (zn_tick) */
		mp_stage before = s.stage;
		const zn_host cursor = listed ? air.near.host[air.near.selected] : (zn_host){0};
		if (air.looks) zn_path_look(&path, &air.near, plat_now_ms());
		const zn_path_state way = path.state;
		if (way == ZN_PATH_LOST) {
			s.stage = MP_ERROR;
			s.error = air.on && host && !started ? MP_NO_OWN : MP_NETWORK;
		} else if (way == ZN_PATH_UP && !started) {
			started = true;
			if (mp_begin_indexed(&s, P_ROOT, host, tag, plan->rom, path.self, path.other, library_index, a, route) && host) {
				snprintf(s.title, sizeof s.title, "%s", route->label);
				if (phone && route->way == ZN_WAY_NETWORK) mp_page_ask(s.dir);
			}
		}
		mp_poll(&s);
		for (unsigned i = 0; air.looks && back && i < air.near.count; i++)
			if (air.near.host[i].profile->cable && !strcmp(air.near.host[i].name, back)) {
				air.near.selected = i;
				guest_pick(&air, &path, plan);
				back = NULL;
			}
		if (s.stage > MP_SCAN) mp_page_end();
		else if (mp_page_there()) s.there = true;
		if (s.again[0]) {
			if (w.hot) hotspot_again(s.again);
			s.again[0] = 0;
		}
		/* Only a live peer can reach this question. Keep processing link
		 * loss and cancellation while the player reads it. Never apply
		 * the same A press to the Send prompt that follows. */
		if (mp_ask_restart(&consent, s.stage, shown, a->in.pressed[IN_ACCEPT])) {
			if (!consent.needed) uisound_play(DS_SOUND_ACCEPT);
			fresh_draw(a, bg, true, MP_WEB, route->label, tag, k);
			show(a);
			shown = consent.needed && snap_shown() == lv;
			continue;
		}
		if (phone) {
			w.name = zn_path_name(&path);
			code_keys(a, &s, &w, shown && before == MP_SCAN);
		}
		if (listed && air.near.count && s.stage < MP_ERROR) {
			const int count = (int)air.near.count, sel = (int)air.near.selected;
			const int step = in_repeat_axis(&a->in, IN_UP, IN_DOWN);
			if (step) {
				int next = sel + step;
				if (a->in.pressed[step < 0 ? IN_UP : IN_DOWN]) next = (next + count) % count;
				else if (next < 0 || next >= count) next = sel;
				step_sound(a, step < 0 ? IN_UP : IN_DOWN, sel, next);
				air.near.selected = (unsigned)next;
			} else if (shown && a->in.pressed[IN_ACCEPT] && zn_near_same(&cursor, &air.near.host[sel])) {
				guest_pick(&air, &path, plan);
				uisound_play(DS_SOUND_ACCEPT);
			}
		}
		/* Only a fresh press on a question the player saw can accept it.
		 * Comparing codes never accepts the following game transfer. */
		if (shown && before == s.stage && a->in.pressed[IN_ACCEPT] &&
		    (s.stage == MP_PAIR || s.stage == MP_SEND)) {
			if (mp_accept(&s)) uisound_play(DS_SOUND_ACCEPT);
		}
		/* Input has already handled B, POWER and HOME. Start timing only
		 * after the verified lobby, never on a transfer or pairing prompt. */
		if (mp_countdown(&s, plat_now_ms(), shown && before == MP_LOBBY, a->in.pressed[IN_ACCEPT]))
			uisound_play(DS_SOUND_ACCEPT);
		w.waits = path.state == ZN_PATH_COMING;
		w.joins = !air.on && route->way == ZN_WAY_NETWORK ? zn_way_net() : NULL;
		if (air.on) {
			w.near = air.looks ? &air.near : NULL;
			w.picked = *air.picked ? air.picked : NULL;
			w.kind = air.kind;
			w.own = path.way == ZN_WAY_OWN;
		}
		listed = air.looks && air.near.count;
		status(a, bg, &s, &w, k);
		show(a);
		shown = snap_shown() == lv;
		if (s.stage == MP_READY || s.stage == MP_CABLED) {
			/* Even a malformed broker sequence cannot stop a solo game
			 * without explicit consent and a verified session. */
			if (consent.needed) break;
			/* Two Game Boys, and the game under this page is one of
			 * them: it goes on, with the cable */
			if (keep && plan->solo.here && s.profile->cable && s.own == MP_OWN) {
				if (!s.up) mp_up(&s);
				if (s.stage != MP_CABLED) continue;
			} else {
				mp_poll(&s);
				if (s.stage != MP_READY) continue;
			}
			launched = true;
			break;
		}
	}
	mp_page_end();
	mp_room room = { .session = s, .path = path };
	if (launched && !keep) {
		/* The page stays as it is until the match's first frame is over
		 * it. With a solo game there, the game stops under it first
		 * (multiplayer_next). */
		zn_match_way(&room.path);
		room_start(a, &room, plan->game, plan->rom);
	}
	zn_match_way(NULL);
	if (launched && keep) *keep = room;  /* move the open session across STOP */
	else multiplayer_room_close(a, &room);
	panel_close(a, lv, !a->running || launched);
	return launched;
}

/* The rows of a browser's ways */
static const zn_way WAYS[] = { ZN_WAY_NETWORK, ZN_WAY_CABLE, ZN_WAY_HOTSPOT };

/* How the browser reaches this handheld, asked again until the way can be
 * taken: 0 Wi-Fi, 1 the cable, 2 the hotspot, -1 for back. It opens on the
 * way that is there now (zn_way_first). `line`: as choices has it. */
static int browser_way(app *a, const mp_under *under, const char *line, bool *power)
{
	static const int at[] = { [ZN_WAY_HOTSPOT] = 2, [ZN_WAY_CABLE] = 1, [ZN_WAY_NETWORK] = 0, [ZN_WAY_NONE] = 0 };
	int way = at[zn_way_first()];
	while ((way = choose(a, under->bg, true, true, true, line, way, power)) >= 0) {
		const char *why = link_error(WAYS[way], true);
		/* Wi-Fi on its way back from the hotspot is waited for on the page */
		if (!why || (way == 0 && zn_wifi_returns() && !share_busy() && !g_xs.on)) break;
		no_match(TOAST_WARNING, why);
	}
	return way;
}

/* Whether this game can be one of a match's own, and whether it is on the core
 * with the cable: the one that runs, or the one it would start on */
static mp_solo solo_here(const system_cfg *sys, const game_entry *g, bool over)
{
	const mp_profile *p = g && mp_supported(sys->tag, g->file) ? mp_system(sys->tag) : NULL;
	char own[CFG_STR];
	const char *runs = over ? g_ctl_game.core : g && core_game_get(sys, g->file, own, sizeof own) ? own : sys ? sys->core : "";

	return (mp_solo){ .over = over, .own = zn_own_saves(p) ? p : NULL, .here = p && p->cable && !strcmp(runs, p->cable) };
}

static bool handhelds(app *a, const mp_under *under, mp_room *keep, const system_cfg *system, const game_entry *game, bool phone)
{
	/* Wireless, USB Cable, and the Internet Room over the joined network */
	static const zn_way between[] = { ZN_WAY_OWN, ZN_WAY_CABLE, ZN_WAY_NETWORK };
	SDL_Texture *bg = under->bg;
	char rom[LIB_PATH * 3];
	bool launched = false, power = false;
	int role = game ? 0 : 1, way = 0;
	const char *tag = game ? system->tag : NULL;
	const mp_solo solo = solo_here(system, game, keep != NULL);
	if (game && (!game_path(system, game, rom, sizeof rom) || !mp_supported(tag, game->file))) return false;
	if (share_busy() || g_xs.on) {
		no_match(TOAST_WARNING, g_xs.on ? T(S_SHARE_BUSY_TRANSFER) : share_busy_text());
		return false;
	}
	/* Connections opens Join directly so a guest needs no library entry. */
	bool select_role = game && !phone;
	while (a->running && !g_menu_closing && !want_quit) {
		if (select_role) {
			role = choose(a, bg, false, true, false, solo.own ? T(S_MULTIPLAYER_OWN_SAVES) : NULL, role, &power);
			if (role < 0) break;
		}
		select_role = false;
		if (phone) {
			way = browser_way(a, under, match_kind(&solo, mp_system(tag)), &power);
			if (way < 0) break;
			zn_way_keep(WAYS[way]);
		} else {
			const int pick = choose(a, bg, true, !role, false, match_kind(&solo, role ? NULL : mp_system(tag)), way, &power);
			if (pick < 0) {
				if (!game || power) break;
				select_role = true;
				continue;
			}
			way = pick;
			const char *reason = link_error(between[way], false);
			if (reason) {
				no_match(TOAST_WARNING, reason);
				continue;
			}
		}
		/* SSH over USB keeps the port from the other handheld */
		if (way == 1 && !phone && !dev_usb_cable_ask(a, under->style, under->ctx)) {
			if (plat_run_power_pressed()) break;
			continue;
		}
		char endpoint[22] = {0}, invite[9] = {0};
		/* A guest brings its own game where each player has one in the match */
		const bool mine = game && (!role || solo.own);
		mp_route route = { .label = mine ? game->title : NULL, .name = handname(), .direct = !role && way == 1 && !phone,
		                   .web = phone ? P_WEB : NULL, .lang = lang_code(i18n_lang()),
		                   .way = phone ? WAYS[way] : between[way] };
		if (!phone && way == 2) {
			/* No public service or automatic outgoing connections. A private
			 * server may be preconfigured for the two test devices. */
			const char *preset = getenv("ZYPERNET_RELAY");
			if (preset && *preset) route.relay = preset;
			else {
				if (keyboard_prompt(a, T(S_MULTIPLAYER_SERVER), endpoint, sizeof endpoint) != KB_ACCEPT ||
				    !*endpoint || !a->running || g_menu_closing) continue;
				route.relay = endpoint;
			}
			if (role) {
				if (keyboard_prompt_digits(a, T(S_MULTIPLAYER_INVITE), invite, sizeof invite, 8) != KB_ACCEPT ||
				    !a->running || g_menu_closing) continue;
				route.invite = invite;
			}
		}
		const mp_plan plan = { .host = !role, .tag = mine ? tag : NULL, .rom = mine ? rom : NULL,
		                       .game = role ? NULL : game, .solo = solo, .route = &route };
		launched = session(a, under, keep, &plan, &power);
		wipe(invite, sizeof invite);
		if (launched || power || keep) break;
	}
	if (plat_run_power_pressed()) power = true;
	flush_buttons(a);
	if (a->running && power) {
		if (keep) plat_note_power_pressed();
		else power_off(a);
	}
	return launched;
}

cable_end multiplayer_cable(app *a, SDL_Texture *bg, mp_room *room)
{
	mp_session *s = &room->session;
	const mp_way w = { .cable = room->path.way == ZN_WAY_CABLE };
	const int lv = panel_open();
	bool power = false;
	float k;

	flush_buttons(a);
	mp_poll(s);
	mp_up(s);
	while (s->stage == MP_READY && input(a, &power, false)) {
		mp_poll(s);
		if (s->stage != MP_READY || !panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		status(a, bg, s, &w, k);
		show(a);
	}
	panel_close(a, lv, s->stage == MP_CABLED);
	flush_buttons(a);
	g_menu_closing = false;
	if (power) plat_note_power_pressed();
	return s->stage == MP_CABLED ? CABLE_HERE : s->stage == MP_READY ? CABLE_LEFT : CABLE_GONE;
}

bool multiplayer_again(app *a, SDL_Texture *bg, const mp_again *to, mp_room *room)
{
	const mp_under under = { .bg = bg };
	const mp_route route = { .label = to->title, .name = handname(), .lang = lang_code(i18n_lang()),
	                         .way = to->cable ? ZN_WAY_CABLE : ZN_WAY_OWN, .direct = to->host && to->cable };
	const mp_plan plan = { .host = to->host, .tag = to->tag, .rom = to->rom, .solo = { true, mp_system(to->tag), true },
	                       .route = &route, .back = to->host ? NULL : to->other };
	const char *reason = link_error(route.way, false);
	bool power = false, there = false;

	if (reason) no_match(TOAST_WARNING, reason);
	else there = session(a, &under, room, &plan, &power);
	/* Another host was picked, and it plays something else */
	if (there && room->session.stage != MP_CABLED) {
		multiplayer_room_close(a, room);
		there = false;
	}
	flush_buttons(a);
	g_menu_closing = false;
	if (power) plat_note_power_pressed();
	return there;
}

/* A multiplayer action on an existing game cannot replace the core under
 * it. Keep the full game identity until normal STOP/EXIT returns the display
 * and commits the old game's saves. Never use a moved shelf cursor. */
static struct {
	mp_action mode;
	mp_room room;
	zn_path path;   /* the way of a browser in that match */
	char tag[CFG_STR];
	game_entry game;
} next_game;

/* One game with two controllers, on a console that has them: every system
 * that is not two linked consoles. */
static bool shared_console(const char *tag)
{
	const mp_profile *p = mp_system(tag);
	return !p || p->transport == MP_SHARED;
}

static bool wireless(const char *tag)
{
	const mp_profile *p = mp_system(tag);
	return p && p->transport == MP_RADIO;
}

/* The first question is what the players have: a row for each of them that
 * this game can use, in one order on every system. */
enum { HUB_ROWS = 4 };

/* A computer's own port says nothing of the handheld that a shot draws */
static bool pads_here(void)
{
	return multiplayer_preview ? plat_profile()->usb_port.pads : plat_usb_pad() >= 0;
}

static int hub_rows(const char *tag, const char *core, bool session, mp_action out[HUB_ROWS])
{
	int n = 0;

	if (session) out[n++] = MP_HANDHELDS;
	if (session || zn_browser_offered(core, plat_guests() || multiplayer_preview)) out[n++] = MP_WEB;
	if (session ? !wireless(tag) : zn_usb_offered(tag) && pads_here()) out[n++] = MP_PAD;
	if (zn_same_offered(tag)) out[n++] = MP_PASS;
	return n;
}

/* The one that plays player 2 in this game now, MP_BACK for nobody */
static mp_action playing_now(void)
{
	switch (zn_row_seat()) {
	case ZN_SEAT_BROWSER: return MP_WEB;
	case ZN_SEAT_USB:   return MP_PAD;
	case ZN_SEAT_SAME:  return MP_PASS;
	case ZN_SEAT_OFF:   break;
	}
	return MP_BACK;
}

static const char *const HUB_MARKS[] = {
	[MP_HANDHELDS] = "two-handhelds", [MP_WEB] = "share-screen", [MP_PAD] = "pad", [MP_PASS] = "take-turns"
};

static menu_row hub_row(mp_action action, const char *tag)
{
	const bool together = shared_console(tag);
	const mp_profile *p = mp_system(tag);
	const bool cable = p && p->cable;      /* each plays a game of their own: the console's own cable */

	switch (action) {
	case MP_HANDHELDS: return (menu_row){ T(S_MULTIPLAYER_TWO), T(together ? S_MULTIPLAYER_SAME : cable ? S_MULTIPLAYER_CABLE_GAME : S_MULTIPLAYER_PAIRED), true };
	case MP_WEB:       return (menu_row){ T(S_MULTIPLAYER_PHONE), T(wireless(tag) ? S_MULTIPLAYER_REMOTE_DS : S_MULTIPLAYER_BROWSER), true };
	case MP_PAD:       return (menu_row){ T(S_MULTIPLAYER_CONTROLLER), T(together ? S_MULTIPLAYER_USB_HOW : S_MULTIPLAYER_SPLIT), true };
	default:           return (menu_row){ T(S_MULTIPLAYER_TURNS), T(S_MULTIPLAYER_TURNS_HOW), true };
	}
}

static void hub_draw(app *a, SDL_Texture *bg, const char *tag, const mp_action *act, int n, int sel, float k)
{
	menu_row rows[HUB_ROWS + 2];
	int marks[HUB_ROWS];
	const mp_action on = playing_now();
	char note[160];

	for (int i = 0; i < n; i++) {
		rows[i] = hub_row(act[i], tag);
		marks[i] = QUICKART_MARK + quickart_at(HUB_MARKS[act[i]]);
	}
	/* The one that plays says so in the note's place */
	snprintf(note, sizeof note, "%s", act[sel] != on ? rows[sel].value :
	         on == MP_WEB ? gm_multiplayer_value(zn_row_seat(), zn_row_state()) : T(S_MENU_ON_TITLE));
	for (int i = 0; i < n; i++) rows[i].value = NULL;
	rows[n] = MENU_NOTE(note);
	rows[n + 1] = MENU_NOTE(list_hints(T(S_KEYHINT_CLOSE)));
	over(a, bg, k);
	tiles_show(a, PANEL_LIST, T(S_MULTIPLAYER_ROW), rows, n + 2, marks, n, sel);
#ifdef ZYPEROS_DESK
	desk_note_focus(T(S_MULTIPLAYER_ROW), sel, rows[sel].label);
#endif
}

static mp_action hub(app *a, SDL_Texture *bg, const char *tag, const mp_action *act, int n, int *at, bool *power)
{
	int lv = panel_open();
	mp_action picked = MP_BACK;
	float k;

	if (g_in_game_menu) multiplayer_hint_dismiss();
	zn_way_look();   /* the network's own way is known by the next page */
	flush_buttons(a);
	while (input(a, power, false)) {
		if (g_in_game_menu && a->in.pressed[IN_X]) {
			uisound_play(DS_SOUND_ACCEPT);
			fprintf(stderr, "multiplayer: X on the page, Quit\n");
			picked = MP_QUIT;
			break;
		}
		int step = in_repeat_axis(&a->in, IN_UP, IN_DOWN);
		if (step) {
			in_button b = step < 0 ? IN_UP : IN_DOWN;
			int j = *at + step;
			if ((j < 0 || j >= n) && !a->in.pressed[b]) uisound_play(DS_SOUND_EDGE);
			else {
				*at = (j + n) % n;
				moved_sound(a, b);
			}
		}
		if (snap_shown() == lv && a->in.pressed[IN_ACCEPT]) {
			picked = act[*at];
			uisound_play(DS_SOUND_ACCEPT);
			break;
		}
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		zn_way_look();
		hub_draw(a, bg, tag, act, n, *at, k);
		show(a);
	}
	panel_close(a, lv, !a->running);
	return picked;
}

static void side_draw(app *a, SDL_Texture *bg, mp_action mode, unsigned look, const char *title, const char *tag,
                      const char *sub, const char *one, const char *two, const key_hint *keys, float k)
{
	menu_row rows[MP_FIRST] = {0};

	look |= mode == MP_HANDHELDS ? 0 : mode == MP_WEB ? MP_PAGE_PHONE : MP_PAGE_SINGLE;
	rows[MP_HEAD] = (menu_row){ sub, keyhints_legend(keys, 2), false };
	rows[MP_GAME] = (menu_row){ title, tag, false };
	rows[MP_ART].label = mode == MP_PASS ? "take-turns" : "pad";
	rows[MP_NOTE] = (menu_row){ one, two, false };
	over(a, bg, k);
	panel_show(a, PANEL_MULTIPLAYER, T(S_MULTIPLAYER_ROW), rows, MP_FIRST, 0, 0, look, NULL, false, 0, NULL);
#ifdef ZYPEROS_DESK
	desk_note_focus(T(S_MULTIPLAYER_ROW), -1, sub);
#endif
}

static void fresh_draw(app *a, SDL_Texture *bg, bool restart, mp_action mode,
                       const char *title, const char *tag, float k)
{
	const key_hint h[] = { { "A", T(restart ? S_MULTIPLAYER_PROCEED : S_KEYHINT_START) }, { "B", T(S_PANEL_CANCEL) } };
	/* A DS plays from the player's own save with a browser too */
	if (wireless(tag)) {
		side_draw(a, bg, mode, 0, title, tag, T(S_MULTIPLAYER_PHONE), T(S_MULTIPLAYER_OWN_AGAIN), NULL, h, k);
		return;
	}
	side_draw(a, bg, mode, 0, title, tag, T(restart ? S_MULTIPLAYER_RESTART : S_MULTIPLAYER_FRESH),
	          T(restart ? S_MULTIPLAYER_SOLO : S_MULTIPLAYER_GAMES), T(S_MULTIPLAYER_TEMPORARY), h, k);
}

/* The controller or the turns, in the game that runs. */
static void side_playing(app *a, SDL_Texture *bg, mp_action mode, const char *title, const char *tag, bool in, float k)
{
	const key_hint h[] = { { "A", T(S_MULTIPLAYER_PROCEED) }, { "B", T(S_KEYHINT_STOP) } };
	const menu_row row = hub_row(mode, tag);
	side_draw(a, bg, mode, in ? MP_PAGE_LIVE : MP_PAGE_WARN, title, tag, in ? row.label : T(S_MULTIPLAYER_USB_NONE),
	          row.value, NULL, h, k);
}

static bool fresh(app *a, SDL_Texture *bg, bool restart, mp_action mode, const system_cfg *s, const game_entry *g, bool *power)
{
	int lv = panel_open();
	bool ok = false, shown = false;
	float k;

	flush_buttons(a);
	while (input(a, power, false)) {
		if (shown && a->in.pressed[IN_ACCEPT]) {
			uisound_play(DS_SOUND_ACCEPT);
			ok = true;
			break;
		}
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		fresh_draw(a, bg, restart, mode, g->title, s->tag, k);
		show(a);
		shown = snap_shown() == lv;
	}
	panel_close(a, lv, !a->running);
	return ok;
}

static bool installed(const char *root, const char *name, int mode)
{
	char file[LIB_PATH * 2];
	int n = snprintf(file, sizeof file, "%s/%s", root, name);
	return n > 0 && (size_t)n < sizeof file && access(file, mode) == 0;
}

/* The resident must remain the owner of the solo game. Check resources
 * here without loading another core, creating a save or changing a port. */
static const char *resources(const system_cfg *sys, mp_action action)
{
	const mp_profile *p = mp_system(sys->tag);
	bool radio = p && p->transport == MP_RADIO;
	if (action == MP_PAD && plat_usb_pad() <= 0) return T(S_MULTIPLAYER_SAID_USB);
	if (!p || !core_ready(sys, action == MP_HANDHELDS ? zn_match_core(p) : p->core) || !plat_resident_temporary() ||
	    ((action == MP_HANDHELDS || action == MP_WEB || radio) && !installed(P_ROOT, "zypernet", X_OK)) ||
	    (radio ? !plat_resident_radio() : action == MP_HANDHELDS && !plat_resident_match()))
		return T(S_MULTIPLAYER_UNAVAILABLE);
	if (action == MP_WEB) {
		if (!installed(P_WEB, "play/index.html", R_OK)) return T(S_MULTIPLAYER_UNAVAILABLE);
		if (radio) {
			if (!installed(P_WEB, "ds/ds.js", R_OK) || !installed(P_WEB, "ds/ds.wasm", R_OK))
				return T(S_MULTIPLAYER_UNAVAILABLE);
		} else if (!plat_guests()) return T(S_MULTIPLAYER_UNAVAILABLE);
	}
	if (zn_browser_way() != ZN_WAY_NONE) return T(S_MULTIPLAYER_BUSY);
	return NULL;
}

/* A browser cannot come into a match before its core runs. Hold the way
 * that was taken (a real USB data link too) across the question and the
 * save. The match takes it over. */
static bool way_is_up(zn_path *p)
{
	return zn_path_tick(p, plat_now_ms()) == ZN_PATH_UP;
}

static bool prepare_way(app *a, SDL_Texture *bg, zn_path *p, bool *power)
{
	if (way_is_up(p)) return true;
	int lv = panel_open();
	mp_session s = { .host = true, .phone = true, .fd = -1 };
	bool ready = false;
	float k;
	flush_buttons(a);
	while (input(a, power, false)) {
		if (!panel_frame(a, lv, &k)) continue;
		if ((ready = way_is_up(p))) break;
		if (p->state == ZN_PATH_LOST) { s.stage = MP_ERROR; s.error = MP_NETWORK; }
		status(a, bg, &s, &(mp_way){ .waits = p->state == ZN_PATH_COMING, .hot = p->way == ZN_WAY_HOTSPOT,
		       .cable = p->way == ZN_WAY_CABLE, .joins = p->way == ZN_WAY_NETWORK ? zn_way_net() : NULL }, k);
		show(a);
	}
	panel_close(a, lv, !a->running);
	return ready;
}

/* A browser in a game of this handheld: ZyperNet streams the game's picture,
 * so no copy leaves and there is nothing to agree to. browser.c owns the
 * session, over the game and its menus, and the page is the same as a DS
 * guest's. Until the browser plays, true then. A player who already does is
 * shown with no countdown. B ends it. MENU over a game leaves it on: the game
 * goes on and the friend can still come in. */
static bool stream(app *a, SDL_Texture *bg, const system_cfg *sys, const game_entry *g, bool match, bool *power)
{
	mp_session *s = zn_browser_session();
	const zn_way way = zn_browser_way();
	mp_way w = { .network = way == ZN_WAY_HOTSPOT, .hot = way == ZN_WAY_HOTSPOT, .cable = way == ZN_WAY_CABLE,
	             .playing = s->stage == MP_LOBBY };
	int lv = panel_open();
	bool shown = false, go = false;
	float k;

	multiplayer_panel_fresh();
	flush_buttons(a);
	while (input(a, power, false) && !(match && plat_resident_stop_asked())) {
		if (!panel_frame(a, lv, &k)) continue;
		const mp_stage before = s->stage;
		tick_theme(a);   /* zn_tick is in it */
		/* The program's start makes the session new */
		s->profile = mp_system(sys->tag);
		snprintf(s->title, sizeof s->title, "%s", g->title);
		w.waits = zn_browser_coming();
		w.joins = way == ZN_WAY_NETWORK ? zn_way_net() : NULL;
		w.name = zn_path_name(zn_browser_path());
		if (s->stage != MP_LOBBY) w.playing = false;
		code_keys(a, s, &w, shown && before == MP_SCAN);
		const bool seen = shown && before == MP_LOBBY, press = a->in.pressed[IN_ACCEPT];
		if (w.playing ? seen && press : mp_counted(s, plat_now_ms(), seen, press)) {
			uisound_play(DS_SOUND_ACCEPT);
			go = true;
			break;
		}
		status(a, bg, s, &w, k);
		show(a);
		shown = snap_shown() == lv;
	}
	const bool stop = !go && !match && (a->in.pressed[IN_BACK] || zn_browser_now() == ZN_BROWSER_FAILED);
	if (stop) zn_browser_stop();
	panel_close(a, lv, !a->running || match);
	flush_buttons(a);
	return go;
}

bool multiplayer_stream(app *a, const system_cfg *s, const game_entry *g, const char *core, zn_path *ready)
{
	bool power = false;

	/* A start that fails is the page's to say */
	zn_browser_start_match(s->tag, core, ready);
	const bool joined = stream(a, NULL, s, g, true, &power);
	if (power) plat_note_power_pressed();
	return joined;
}

/* The controller or the turns while they are on: A goes on with the game,
 * B gives player 2 back. */
static bool side_page(app *a, SDL_Texture *bg, mp_action mode, const char *title, const char *tag, bool *power)
{
	int lv = panel_open();
	bool shown = false, go = false;
	float k;

	flush_buttons(a);
	while (input(a, power, false)) {
		const unsigned joins = zn_joins();
		if (shown && a->in.pressed[IN_ACCEPT]) {
			uisound_play(DS_SOUND_ACCEPT);
			go = true;
			break;
		}
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		if ((go = zn_joins() != joins)) break;   /* plugged in again */
		side_playing(a, bg, mode, title, tag, mode == MP_PASS || plat_usb_pad() > 0, k);
		show(a);
		shown = snap_shown() == lv;
	}
	const bool stop = !go && a->in.pressed[IN_BACK];
	if (stop && mode == MP_PAD) zn_usb_set(false);
	else if (stop) zn_same_set(false);
	panel_close(a, lv, !a->running);
	flush_buttons(a);
	return go;
}

/* A second player in the game that runs, which is never closed for it: the
 * menus close and it goes on as soon as they play. */
static void together(app *a, const mp_under *under, const system_cfg *sys, const game_entry *g, mp_action mode, bool *power)
{
	const mp_action on = playing_now();
	const char *problem = NULL;
	bool go = false;

	if (mode == MP_WEB) {
		if (on != MP_WEB && !zn_browser_offered(sys->core, plat_guests())) problem = T(S_MULTIPLAYER_UNAVAILABLE);
		else if (on != MP_WEB) {
			int way = browser_way(a, under, NULL, power);
			if (way < 0) return;
			zn_way_keep(WAYS[way]);
			zn_browser_start(sys->core, WAYS[way]);   /* a failure is the page's to say */
		}
		if (!problem) go = stream(a, under->bg, sys, g, false, power);
	} else if (on == mode) go = side_page(a, under->bg, mode, g->title, sys->tag, power);
	else if (on == MP_WEB) problem = T(S_MULTIPLAYER_BUSY);
	else if (mode == MP_PAD && plat_usb_pad() == 0) no_usb_pad();
	else if (mode == MP_PAD && plat_usb_pad() < 0) problem = T(S_MULTIPLAYER_UNAVAILABLE);
	else if (!(go = mode == MP_PAD ? zn_usb_set(true) : zn_same_set(true))) problem = T(S_MULTIPLAYER_UNAVAILABLE);
	if (problem) no_match(TOAST_WARNING, problem);
	if (go) g_menu_closing = true;
}

/* A match whose second screen goes to a browser starts the game on another
 * core, or afresh. Its way is chosen, up and held before the question, and
 * is the one the match then takes. */
static bool browser_match(app *a, const mp_under *under, const system_cfg *sys, const game_entry *g, bool restart, zn_path *way, bool *power)
{
	const char *problem = NULL;
	int pick = browser_way(a, under, NULL, power);

	if (pick < 0) return false;
	zn_way_keep(WAYS[pick]);
	if (!zn_path_open(way, WAYS[pick], false, plat_now_ms())) problem = T(pick == 2 ? S_XFER_SAID_HOTSPOT_FAILED : S_MULTIPLAYER_NO_USB);
	else if (prepare_way(a, under->bg, way, power) && fresh(a, under->bg, restart, MP_WEB, sys, g, power)) {
		if (restart) problem = resources(sys, MP_WEB);
		if (!problem && !way_is_up(way)) problem = T(S_MULTIPLAYER_SAID_FAILED);
		if (!problem) return true;
	}
	zn_path_close(way);
	if (problem) no_match(TOAST_FAILED, problem);
	return false;
}

mp_action multiplayer_ingame(app *a, SDL_Texture *bg, const menu_style *style, void *ctx, const system_cfg *sys,
                             const game_entry *g)
{
	const mp_under under = { bg, style, ctx };
	mp_action act[HUB_ROWS];
	const int n = hub_rows(sys->tag, sys->core, mp_supported(sys->tag, g->file), act);
	bool power = false, ready = false;
	int at = 0;

	for (int i = 0; i < n; i++)
		if (act[i] == playing_now()) at = i;
	mp_action mode = hub(a, bg, sys->tag, act, n, &at, &power);
	if (power) { plat_note_power_pressed(); return MP_QUIT; }
	if (mode == MP_BACK || mode == MP_QUIT) return mode;
	/* A second player on a shared console never closes the game. */
	if (shared_console(sys->tag) && mode != MP_HANDHELDS) {
		together(a, &under, sys, g, mode, &power);
		if (power) { plat_note_power_pressed(); return MP_QUIT; }
		return MP_BACK;
	}
	const char *problem = resources(sys, mode);
	if (problem) no_match(TOAST_WARNING, problem);
	else if (mode == MP_HANDHELDS || wireless(sys->tag))
		ready = handhelds(a, &under, &next_game.room, sys, g, mode == MP_WEB);
	else if (mode == MP_WEB) ready = browser_match(a, &under, sys, g, true, &next_game.path, &power);
	else if (fresh(a, bg, true, mode, sys, g, &power)) {
		problem = resources(sys, mode);
		if (problem) no_match(TOAST_WARNING, problem);
		ready = !problem;
	}
	if (power) plat_note_power_pressed();
	if (!ready) return power || plat_run_power_pressed() ? MP_QUIT : MP_BACK;
	if (mode == MP_HANDHELDS && next_game.room.session.stage == MP_CABLED) {
		/* Its cable is here, and the game goes on as the menu closes */
		linked_join(a, &next_game.room);
		g_menu_closing = true;
		return MP_BACK;
	}
	next_game.game = *g;
	snprintf(next_game.tag, sizeof next_game.tag, "%s", sys->tag);
	next_game.mode = mode;
	return MP_QUIT;
}

static bool open_mode(app *a, const system_cfg *s, const game_entry *g, mp_action action, zn_path *ready)
{
	if (action == MP_HANDHELDS || (action == MP_WEB && wireless(s->tag)))
		return handhelds(a, &(mp_under){0}, NULL, s, g, action == MP_WEB);
	return multiplayer_local(a, s, g, action == MP_WEB ? MP_PHONE : action == MP_PAD ? MP_USB : MP_TURNS, ready);
}

bool multiplayer_next(void)
{
	return next_game.mode != MP_BACK && next_game.room.session.stage == MP_READY;
}

void multiplayer_after_game(app *a, bool clean_stop)
{
	mp_action mode = next_game.mode;
	next_game.mode = MP_BACK;
	if (mode == MP_BACK) return;
	mp_room *room = &next_game.room;
	bool connected = room->session.stage == MP_READY;
	if (!clean_stop || !a->running || want_quit || plat_run_power_pressed()) goto done;
	int owner = sys_at_tag(a, next_game.tag);
	if (owner < 0) goto done;
	const system_cfg *s = &a->sys.systems[owner];
	if (strcmp(s->tag, next_game.tag) || card2_shelf_deny(&next_game.game)) goto done;
	g_menu_closing = false;
	if (connected) {
		mp_poll(&room->session);
		char rom[LIB_PATH * 3];
		if (room->session.stage == MP_READY && game_path(s, &next_game.game, rom, sizeof rom))
			room_start(a, room, &next_game.game, rom);
		else none_after_all(TOAST_PLAIN, T(S_MULTIPLAYER_CLOSED));
	} else if (mode == MP_WEB && !way_is_up(&next_game.path))
		no_match(TOAST_FAILED, T(S_MULTIPLAYER_SAID_FAILED));
	else open_mode(a, s, &next_game.game, mode, mode == MP_WEB ? &next_game.path : NULL);
done:
	zn_path_close(&next_game.path);
	if (connected) {
		multiplayer_room_close(a, room);
		/* POWER in the match, as in the session that starts one from
		 * the shelf */
		if (a->running && !want_quit && plat_run_power_pressed()) {
			power_off(a);
			return;
		}
		present_ground(a);   /* launch_on left the shelf to the match */
	}
}

bool multiplayer_page(app *a, const system_cfg *system, const game_entry *game)
{
	const mp_under shelf = {0};
	mp_action act[HUB_ROWS];
	bool power = false;
	int at = 0;

	if (!game) return handhelds(a, &shelf, NULL, NULL, NULL, false);
	const int n = hub_rows(system->tag, system->core, true, act);
	while (a->running && !want_quit && !g_menu_closing && !power) {
		mp_action mode = hub(a, NULL, system->tag, act, n, &at, &power);
		zn_path way = {0};
		if (mode == MP_BACK) break;
		if (mode == MP_WEB && !wireless(system->tag)) {
			if (!browser_match(a, &shelf, system, game, false, &way, &power)) continue;
		} else if (mode != MP_HANDHELDS && !wireless(system->tag)) {
			if (mode == MP_PAD && plat_usb_pad() <= 0) {
				no_usb_pad();
				continue;
			}
			if (!fresh(a, NULL, false, mode, system, game, &power)) continue;
		}
		const bool launched = open_mode(a, system, game, mode, &way);
		zn_path_close(&way);
		if (launched) return true;
	}
	flush_buttons(a);
	if (a->running && power) power_off(a);
	return false;
}

void multiplayer_shot(app *a, const char *kind)
{
	/* long-: with the longest name that a handheld has */
	const bool longest = !strncmp(kind, "long-", 5);
	const char *model = longest ? "R36H Pro Max" : plat_profile()->short_name;
	if (longest) kind += 5;
	mp_session s = { .host = true, .profile = mp_system("NDS"), .title = "Sky Racers", .bytes = 4194304 };
	snprintf(s.code, sizeof s.code, "%.4s %.4s", pose_code("4268"), pose_code("1093"));
	/* What the pages say when there is no match, over the shelf */
	static const struct { const char *kind; str_id why; } results[] = {
		{ "sync",        S_MULTIPLAYER_SYNC },
		{ "no-usb",      S_MULTIPLAYER_NO_USB },
		{ "busy",        S_MULTIPLAYER_BUSY },
		{ "unavailable", S_MULTIPLAYER_UNAVAILABLE },
		{ "no-wifi",     S_MULTIPLAYER_NO_WIFI },
		{ "link-lost",   S_LINK_SAID_LOST },
	};
	if (!strcmp(kind, "no-pad")) { draw_shelf(a); no_usb_pad(); return; }
	for (size_t i = 0; i < sizeof results / sizeof *results; i++)
		if (!strcmp(kind, results[i].kind)) {
			const bool over = results[i].why == S_MULTIPLAYER_SYNC || results[i].why == S_LINK_SAID_LOST;

			draw_shelf(a);
			no_match(over ? TOAST_FAILED : TOAST_WARNING, T(results[i].why));
			return;
		}
	if (!strcmp(kind, "server")) {
		backdrop(a, 1);
		kb_preview(a->r, T(S_MULTIPLAYER_SERVER), "", 0, 0, 0);
		return;
	}
	if (!strncmp(kind, "hub", 3)) {
		const char *tag = strstr(kind, "n64") ? "N64" : strstr(kind, "ds") ? "NDS" : strstr(kind, "md") ? "MD" : strstr(kind, "gba") ? "GBA" : strstr(kind, "gb") ? "GBC" : "NES";
		const mp_action want = strstr(kind, "phone") ? MP_WEB : strstr(kind, "pad") ? MP_PAD :
		                       strstr(kind, "turns") ? MP_PASS : MP_HANDHELDS;
		mp_action act[HUB_ROWS];
		int n = hub_rows(tag, "", mp_system(tag) != NULL, act), item = 0;
		for (int i = 0; i < n; i++)
			if (act[i] == want) item = i;
		hub_draw(a, NULL, tag, act, n, item, 1);
		return;
	}
	/* gb- and gb-again-: a Game Boy's game on the core with the cable, and on the other one */
	const mp_solo mine = { .own = strncmp(kind, "gb-", 3) ? NULL : mp_system("GB"), .here = strncmp(kind, "gb-again-", 9) != 0, .over = !strcmp(kind, "closes") };
	const char *way = mine.own ? strrchr(kind, '-') + 1 : kind;
	if (!strcmp(way, "host") || !strcmp(way, "join")) {
		choices(a, NULL, false, true, false, mine.own ? T(S_MULTIPLAYER_OWN_SAVES) : NULL, !strcmp(way, "join"), 1);
		return;
	}
	if (!strcmp(way, "wifi") || !strcmp(way, "usb") || !strcmp(way, "closes")) {
		choices(a, NULL, true, true, false, match_kind(&mine, mp_system(mine.own ? "GB" : "NES")), !strcmp(way, "usb"), 1);
		return;
	}
	char self[32], other[32];
	handname_make(model, "7F2A", self, sizeof self);
	handname_make(model, "0C11", other, sizeof other);
#ifdef ZYPEROS_DESK
	if (!strcmp(kind, "held")) { multiplayer_held_shot(a); return; }
	if (!strncmp(kind, "away", 4)) { multiplayer_away_shot(a, !strcmp(kind, "away-cable")); return; }
	if (!strncmp(kind, "linked-", 7)) { linked_shot(a, kind + 7, other); return; }
#endif
	if (!strncmp(kind, "restart", 7) || !strcmp(kind, "fresh")) {
		mp_action action = strstr(kind, "pad") ? MP_PAD : MP_WEB;
		fresh_draw(a, NULL, strcmp(kind, "fresh") != 0, action, s.title, action == MP_PAD ? "GBA" : "NDS", 1);
		return;
	}
	if (!strcmp(kind, "webcable")) { choices(a, NULL, true, true, true, NULL, 1, 1); return; }
	if (!strcmp(way, "guest")) { choices(a, NULL, true, false, false, match_kind(&mine, NULL), 0, 1); return; }
	if (!strcmp(kind, "webway")) { choices(a, NULL, true, true, true, NULL, 0, 1); return; }
	zn_near near = {0};
	if (!strcmp(way, "rooms") || !strcmp(kind, "full") || !strcmp(kind, "crowd")) {
		static const struct { const char *tag, *tail; } hosts[] = { { "NDS", "0C11" }, { "GBA", "7F2A" }, { "SFC", "B3E4" }, { "GB", "91D0" } };
		near.count = !strcmp(kind, "crowd") ? ZN_NEAR_MAX : !strcmp(kind, "full") ? 4 : mine.own ? 1 : 3;
		near.selected = near.count >= 4 ? near.count - 1 : 0;
		for (unsigned i = 0; i < near.count; i++) {
			near.host[i].profile = mp_system(mine.own ? "GB" : hosts[i % 4].tag);
			handname_make(model, hosts[i % 4].tail, near.host[i].name, sizeof near.host[i].name);
		}
	}
	if (!strcmp(kind, "lobby")) s.stage = MP_LOBBY;
	if (!strcmp(kind, "online")) { s.stage = MP_LOBBY; s.internet = true; }
	if (!strcmp(kind, "invite")) s.internet = true;
	if (!strcmp(kind, "internet-pair")) { s.stage = MP_PAIR; s.internet = true; }
	if (mine.own) { s.profile = mp_system("GB"); strcpy(s.title, "River Run"); }
	if (!strcmp(way, "joined") || !strcmp(kind, "transfer")) {
		s.stage = *way == 'j' ? MP_CHECK : MP_TRANSFER;
		s.host = false;
		s.copied = s.bytes / 8 * 3;
		strcpy(s.other, other);
	}
	if (!strcmp(kind, "closed")) { s.stage = MP_ERROR; s.error = MP_DECLINED; }
	if (!strcmp(kind, "content")) { s.stage = MP_ERROR; s.error = MP_CONTENT; }
	if (!strcmp(kind, "core")) { s.stage = MP_ERROR; s.error = MP_INCOMPATIBLE; }
	if (!strcmp(way, "ready")) s.stage = MP_READY;
	if (!strcmp(kind, "ready")) s.profile = mp_system("NES");
	if (!strcmp(kind, "no-own")) { s.stage = MP_ERROR; s.error = MP_NO_OWN; }
	if (!strcmp(kind, "version")) { s.stage = MP_ERROR; s.error = MP_VERSION; }
	if (!strcmp(kind, "older")) s.version = true;
	if (!strcmp(kind, "lost")) { s.stage = MP_ERROR; s.error = MP_NETWORK; }
	if (!strcmp(kind, "looking") || !strcmp(kind, "joining")) s.host = false;
	mp_way w = { .waits = !strcmp(kind, "cable") || !strcmp(kind, "own"), .cable = !strcmp(kind, "cable"), .own = !strcmp(kind, "own"),
	             .name = self, .near = near.count || !strcmp(kind, "looking") ? &near : NULL, .solo = mine,
	             .picked = !strcmp(kind, "joining") ? other : NULL };
	if (w.picked) w.kind = match_kind(&mine, mp_system("NES"));
	if (!strcmp(kind, "no-network")) w.waits = true, w.joins = "";
	const bool pinless = !strcmp(kind, "pinless");
	if (pinless || !strcmp(kind, "scan") || !strcmp(kind, "manual") || !strcmp(kind, "iphone")) {
		w.name = "zyperos.local";
		s.phone = true; s.stage = MP_SCAN;
		s.asked = !strcmp(kind, "iphone");
		s.there = true;
		s.port = 80;
		w.numeric = !strcmp(kind, "manual");
		snprintf(s.ip, sizeof s.ip, "%.15s", pose_name("192.168.1.42"));
		snprintf(s.url, sizeof s.url, "%s", pose_name("http://192.168.1.42/play/#0123456789abcdef0123456789abcdef"));
		snprintf(s.secure, sizeof s.secure, "%s", pose_name(MP_PAGE "AQYAwKgBKgBQ3EwBI0VniavN7wEjRWeJq83vASNFZ4mrze8BI0VniavN7wEjRWeJq83vASNFZ4mrze8"));
		if (!pinless) snprintf(s.pin, sizeof s.pin, "%.4s", pose_code("4071"));
	}
	/* ds- and n64-: a browser on each way, step by step, where the game's
	 * picture goes to it and where it runs the second DS */
	const bool ds = !strncmp(kind, "ds-", 3);
	if (ds || !strncmp(kind, "n64-", 4)) {
		const char *step = strchr(kind, '-') + 1;

		s.phone = true;
		s.stage = MP_SCAN;
		s.port = 80;
		w.name = "zyperos.local";
		if (!ds) s.profile = mp_system("N64");
		w.cable = !strncmp(step, "cable", 5);
		w.hot = !strncmp(step, "hot", 3);
		w.network = !strcmp(step, "hotspot");
		w.numeric = !strcmp(step, "number");
		w.waits = strstr(step, "-wait") != NULL;
		if (w.waits) s.stage = MP_WAIT;
		if (strstr(step, "joined") || strstr(step, "playing")) s.stage = MP_LOBBY;
		w.playing = strstr(step, "playing") != NULL;
		if (!strcmp(step, "returns")) { s.stage = MP_WAIT; w.waits = true; w.joins = private_name(pose_name("MyHome")); }
		if (!strcmp(step, "lost")) { s.stage = MP_ERROR; s.error = MP_NETWORK; }
		/* A PIN on Wi-Fi alone (src/zypernet/door.h) */
		snprintf(s.ip, sizeof s.ip, "%.15s", w.hot ? pose_name(ZN_HOTSPOT_ADDR) : w.cable ? plat_cable_addr() : pose_name("192.168.1.42"));
		snprintf(s.url, sizeof s.url, "%s", w.hot ? pose_name("http://10.42.1.1/play/") : w.cable ? pose_name("http://10.42.7.1/play/") :
		         pose_name("http://192.168.1.42/play/#0123456789abcdef0123456789abcdef"));
		if (!w.hot && !w.cable) snprintf(s.pin, sizeof s.pin, "%.4s", pose_code("4071"));
	}
	if (!strcmp(kind, "playing-turns") || !strcmp(kind, "playing-pad") || !strcmp(kind, "playing-nopad")) {
		side_playing(a, NULL, strstr(kind, "turns") ? MP_PASS : MP_PAD, s.title, "NES", !strstr(kind, "nopad"), 1);
		return;
	}
	if (!strcmp(kind, "webready")) { s.phone = true; s.stage = MP_LOBBY; }
	if (!strcmp(kind, "websend")) { s.phone = true; s.stage = MP_SEND; }
	if (s.stage == MP_LOBBY) { s.counting = true; s.since = plat_now_ms() - 1240u; }
	status(a, NULL, &s, &w, 1);
}
