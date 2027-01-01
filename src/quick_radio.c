/* SPDX-License-Identifier: GPL-3.0-only */
/* Quick Settings' tiles for the radios and what runs over them (quick.h has
 * the table): Wi-Fi, Bluetooth, USB Cable, File Transfer, SSH, Private
 * Network, Share Games, Share Screen. Each reads and writes what its row in MENU does.
 *
 * Each lists every word its line can say (`says`), and each word is short
 * enough for a wide tile's room beside the longest name in any language: a
 * longer one would move the tile when it comes, and take the network's name
 * off it for good. The long reason of a failure is the page's.
 *
 * What a tile shows is kept here and read again a few times a second, not
 * each frame: Bluetooth's state is two small files in memory, SSH's switch a
 * row of the card's database. */
#include "quick.h"

#include "bt_run.h"
#include "bt_screen.h"
#include "btjob.h"
#include "btlook.h"
#include "db.h"
#include "devmode.h"
#include "devmode_screen.h"
#include "hotspotuse.h"
#include "link.h"
#include "p2.h"
#include "mesh_screen.h"
#include "meshd.h"
#include "panel.h"
#include "platform.h"
#include "share_screen.h"
#include "sheetdoor.h"
#include "shareview_screen.h"
#include "sshlink.h"
#include "usblink.h"
#include "screenshare.h"
#include "status.h"
#include "uisound.h"
#include "usbcable_screen.h"
#include "usbport.h"
#include "wifi.h"
#include "wifinow.h"
#include "xfer_screen.h"

#include <net/if.h>
#include <stdio.h>
#include <string.h>

/* Whether what was read at `*at` is `every` ms old, or never was read; then
 * it is now's */
static bool due(unsigned *at, unsigned every)
{
	const unsigned now = plat_now_ms();

	if (*at && now - *at < every) return false;
	*at = now ? now : 1;
	return true;
}

#define FAILED_MS 4000u        /* a failure's line, as long as a page's note */

/* ---- Wi-Fi ----------------------------------------------------------- */

/* A radio now: the adapter in, where it is one */
static bool radio_here(void)
{
	static unsigned at;
	static bool here;

	if (due(&at, 1000)) here = plat_has_wifi();
	return here;
}

/* SSH over USB first (dev_usb_keeps_wifi_off), read with the radio */
static bool ssh_first(void)
{
	static unsigned at;
	static bool first;

	if (due(&at, 1000)) first = dev_usb_keeps_wifi_off();
	return first;
}

/* No sheet action in the separate port menu. The USB row explains
 * why an adapter cannot be used while SSH owns the port. */
static bool wifi_has(app *a, quick_where where)
{
	(void)a;
	return where != QUICK_OVER_PORT && (radio_here() || ssh_first());
}

static struct {
	unsigned        at, failed;    /* read at; failed: when it was first shown */
	wifi_turn_state now;
	bool            mine;          /* the turn asked for here, its end not seen yet */
} g_wifi;

static void wifi_read(void)
{
	str_id why;

	if (!due(&g_wifi.at, 200)) return;
	g_wifi.now = wifi_turn_now(&why);
	if (g_wifi.now == WIFI_TURN_UP || g_wifi.now == WIFI_TURN_DOWN) {
		g_wifi.failed = 0;
		return;
	}
	if (g_wifi.now == WIFI_TURN_FAILED) {
		/* One that did not go off needs no line: the tile says it is on */
		g_wifi.failed = why == S_WIFI_DID_NOT_COME_UP ? g_wifi.at : 0;
		/* As the Wi-Fi page: one that did not come up is not asked for
		 * again at the next start */
		if (g_wifi.mine && why == S_WIFI_DID_NOT_COME_UP) wifi_pref_save(false);
		wifi_turn_told();
	} else if (g_wifi.failed && g_wifi.at - g_wifi.failed >= FAILED_MS) {
		g_wifi.failed = 0;
	}
	g_wifi.mine = false;
}

static void wifi_tile_state(app *a, quick_where where, quick_state *out)
{
	const wifi_held *w;
	int dbm;

	(void)a; (void)where;
	out->mark_step = 3;
	if (hotspot_now() == HOTSPOT_STARTING) {
		out->phase = QUICK_BUSY;
		out->line = T(S_QUICKRADIO_TURNING_ON);
		return;
	}
	if (hotspot_now() == HOTSPOT_UP) {
		out->phase = QUICK_ON;
		out->mark_step = STATUS_WIFI_HOTSPOT;
		out->line = T(S_SYSMENU_HOTSPOT);
		return;
	}
	if (ssh_first()) {
		out->phase = QUICK_OFF;
		out->line = T(S_SYSMENU_WIFI_SSH_USB_FIRST);
		return;
	}
	wifi_read();
	if (g_wifi.failed) {
		out->phase = QUICK_FAILED;
		out->line = T(S_QUICKRADIO_COULD_NOT_START);
		return;
	}
	if (g_wifi.now == WIFI_TURN_UP || g_wifi.now == WIFI_TURN_DOWN) {
		out->phase = QUICK_BUSY;
		out->line = T(g_wifi.now == WIFI_TURN_UP ? S_QUICKRADIO_TURNING_ON : S_QUICKRADIO_TURNING_OFF);
		return;
	}
	w = wifi_look();
	out->phase = QUICK_ON;
	switch (w->state) {
	case WIFI_OFF:
		out->phase = QUICK_OFF;
		out->line = T(S_MENU_OFF_TITLE);
		break;
	case WIFI_IDLE:
		out->mark_step = 0;
		out->line = T(S_QUICKRADIO_NOT_CONNECTED);
		break;
	case WIFI_CONNECTING: out->line = T(S_SYSMENU_WIFI_CONNECTING); break;
	case WIFI_CONNECTED:
		quick_line_who(out, w->ssid);
		if (status_rssi_dbm(w->signal, &dbm)) out->mark_step = status_wifi_steps(dbm);
		break;
	}
}

/* MENU's words for SSH over USB are longer than a tile's: they have a wide
 * place while they are said, and slide there under the cursor */
static int wifi_slides(app *a)
{
	(void)a;
	return ssh_first() ? quick_word_w(T(S_SYSMENU_WIFI_SSH_USB_FIRST)) : 0;
}

static unsigned wifi_adapter_id(void)
{
#ifdef ZYPEROS_DESK
	return 1;
#else
	return if_nametoindex("wlan0");
#endif
}

/* Capture all affected owners at the question and again before the stop.
 * The high bit distinguishes a host from a guest even for the same owner. */
enum {
	WU_PLAYER = 1, WU_LINK = 2, WU_FILES = 4, WU_WATCH = 8, WU_SSH = 16, WU_HOST = 32
};
typedef struct {
	unsigned owners, adapter, player, guests, link, files, watch, ssh;
	quick_where where;
	bool switches;
} wifi_prompt;
static wifi_prompt wifi_asked;

static wifi_prompt wifi_snapshot(unsigned users)
{
	return (wifi_prompt){
		.owners = users, .adapter = wifi_adapter_id(),
		.player = users & WU_PLAYER ? p2_radio_session() : 0,
		.guests = users & WU_PLAYER ? p2_guests() : 0,
		.link = users & WU_LINK ? link_radio_session() : 0,
		.files = users & WU_FILES ? xs_radio_session() : 0,
		.watch = users & WU_WATCH ? screenshare_radio_session() : 0,
		.ssh = users & WU_SSH ? sshlink_radio_session() : 0
	};
}

static unsigned wifi_used(void)
{
	const p2_link p = p2_link_on();
	unsigned users = 0;

	if (hotspot_now() == HOTSPOT_UP) {
		users = WU_HOST;
		if (hotspot_held(HOT_FILES)) users |= WU_FILES;
		if (hotspot_held(HOT_PLAYER) && p == P2_HOTSPOT) users |= WU_PLAYER;
		if (hotspot_held(HOT_WATCH)) users |= WU_WATCH;
		if (link_private_network() && link_medium_now() == LINK_WIFI && link_role_now() == LINK_ROLE_SERVER)
			users |= WU_LINK;
		return users;
	}
	if (p == P2_NETWORK) users |= WU_PLAYER;
	if (link_private_network() && link_medium_now() == LINK_WIFI && link_role_now() == LINK_ROLE_CLIENT)
		users |= WU_LINK;
	if (g_xs.on && !g_xs.cable && !g_xs.phone && !webway_hot(&g_xs.way)) users |= WU_FILES;
	if (sshlink_running() == SSHLINK_NET && sshlink_sessions() > 0) users |= WU_SSH;
	if (screenshare_uses_network()) users |= WU_WATCH;
	return users;
}

/* No switch during a scan, a change of radio owner, or a named game
 * transfer. The page which owns that transfer also owns its cancellation. */
static bool wifi_busy(unsigned users)
{
	const hotspot_state hs = hotspot_now();
	const wifi_turn_state turn = wifi_turn_now(NULL);

	if (!plat_has_wifi() || dev_usb_keeps_wifi_off() || wifi_scanning() || share_holds_radio() ||
	    (link_holds_radio() && !(users & WU_LINK)) ||
	    hs == HOTSPOT_STARTING || hs == HOTSPOT_FAILED ||
	    turn == WIFI_TURN_UP || turn == WIFI_TURN_DOWN) return true;
	if ((users & WU_LINK) && (link_state_now() != LINK_LINKED || (users & ~WU_HOST) != WU_LINK)) return true;
	if ((users & WU_PLAYER) && (p2_starting() || p2_joining())) return true;
	if ((users & WU_FILES) && xs_moving()) return true;
	if (users & WU_HOST) {
		if ((p2_link_on() == P2_HOTSPOT) != !!(users & WU_PLAYER) || p2_link_on() == P2_NETWORK) return true;
		if (screenshare_uses_hotspot() != !!(users & WU_WATCH) || screenshare_uses_network()) return true;
		if (g_xs.on && !g_xs.cable && !g_xs.phone && !(users & WU_FILES)) return true;
		if (sshlink_running() == SSHLINK_NET && sshlink_sessions()) return true;
		if (users == WU_HOST || hs != HOTSPOT_UP) return true;
		if (hotspot_held(HOT_PLAYER) && !(users & WU_PLAYER)) return true;
		if ((users & WU_FILES) && (!g_xs.on || !webway_hot(&g_xs.way))) return true;
		if ((users & WU_WATCH) && !screenshare_on()) return true;
		return false;
	}
	return hotspot_in_use() || p2_link_on() == P2_HOTSPOT || screenshare_uses_hotspot() ||
	       (g_xs.on && webway_hot(&g_xs.way)) || (users && turn != WIFI_TURN_ON);
}

/* The preference first, as the page: launch.sh reads it at the next start */
static quick_result wifi_switch(bool on)
{
	wifi_pref_save(on);
	wifi_turn(on);
	g_wifi.at = g_wifi.failed = 0;
	g_wifi.mine = true;
	return QUICK_DONE;
}

/* The Wi-Fi page, or the switch to turn off first, as MENU's row */
static void wifi_details(app *a, quick_where where)
{
	(void)where;
	if (ssh_first()) dev_screen_at(a, DEV_ROW_USB);
	else wifi_screen(a);
}

static quick_result wifi_press(app *a, quick_where where)
{
	unsigned users;

	wifi_asked = (wifi_prompt){ 0 };
	if (where == QUICK_OVER_PORT) return QUICK_DENIED;
	if (dev_usb_keeps_wifi_off()) {
		if (where != QUICK_AT_HOME) return QUICK_DENIED;
		wifi_details(a, where);
		return QUICK_PAGE;
	}
	users = wifi_used();
	if (wifi_busy(users)) return QUICK_DENIED;
	/* At Home, A still opens Details on page-only devices. Hotspots
	 * have no supplicant page. A paused game cannot open Details. */
	if (!(users & WU_HOST) && where == QUICK_AT_HOME && !plat_tile_switches_wifi()) {
		wifi_details(a, where);
		return QUICK_PAGE;
	}
	if (users) return QUICK_ASK;
	if (!plat_tile_switches_wifi()) return QUICK_DENIED;
	switch (wifi_turn_now(NULL)) {
	case WIFI_TURN_UP:
	case WIFI_TURN_DOWN: return QUICK_DENIED;
	case WIFI_TURN_ON:   return wifi_switch(false);
	case WIFI_TURN_OFF:
	case WIFI_TURN_FAILED: break;
	}
	return wifi_switch(true);
}

static void wifi_ask(app *a, quick_where where, quick_question *out)
{
	static const struct { unsigned owner; cq_id wifi, hot; str_id label; } questions[] = {
		{ WU_PLAYER, CQ_WIFI_OFF_PLAYER, CQ_HOT_OFF_PLAYER, S_PLAYER2_ROW },
		{ WU_LINK,   CQ_WIFI_OFF_LINK,   CQ_HOT_OFF_LINK, S_LINK_ROW },
		{ WU_FILES,  CQ_WIFI_OFF_XFER,   CQ_HOT_OFF_XFER, S_QUICKRADIO_TRANSFER },
		{ WU_SSH,    CQ_WIFI_OFF_SSH,    CQ_WIFI_OFF_SSH, S_QUICKRADIO_SSH },
		{ WU_WATCH,  CQ_WIFI_OFF_SHARE,  CQ_HOT_OFF_SHARE, S_SCREENSHARE_ROW },
	};
	const unsigned users = wifi_used();
	const bool switches = plat_tile_switches_wifi();
	const bool stop_only = !(users & WU_HOST) && !switches;
	char names[384] = "";
	size_t used = 0;

	(void)a;
	wifi_asked = (wifi_prompt){ 0 };
	if (!users || wifi_busy(users) || (stop_only && where != QUICK_OVER_GAME)) return;
	for (size_t i = 0; i < sizeof questions / sizeof *questions; i++) {
		const cq_id id = users & WU_HOST ? questions[i].hot : questions[i].wifi;

		if (!(users & questions[i].owner)) continue;
		if (stop_only) {
			const int k = snprintf(names + used, sizeof names - used, "%s%s", used ? ", " : "", T(questions[i].label));

			if (k < 0 || (size_t)k >= sizeof names - used) return;
			used += (size_t)k;
			continue;
		}
		if (!out->text[0]) {
			out->id = id;
			cq_text(id, out->text, sizeof out->text);
		} else {
			char before[sizeof out->text];
			int n;

			snprintf(before, sizeof before, "%s", out->text);
			n = snprintf(out->text, sizeof out->text, T(S_PANEL_JOIN), before, T(cq_of(id)->text2));
			if (n < 0 || (size_t)n >= sizeof out->text) {
				out->text[0] = 0;
				return;
			}
		}
	}
	if (stop_only && used) {
		out->id = CQ_WIFI_STOP_USERS;
		cq_text(out->id, out->text, sizeof out->text, names);
	}
	if (out->text[0]) {
		wifi_asked = wifi_snapshot(users);
		wifi_asked.where = where;
		wifi_asked.switches = switches;
		if (!wifi_asked.adapter) out->text[0] = 0;
	}
}

static quick_result wifi_confirmed(app *a, quick_where where)
{
	const unsigned users = wifi_used();
	const wifi_prompt asked = wifi_asked, now = wifi_snapshot(users);

	wifi_asked = (wifi_prompt){ 0 };
	if (!asked.owners || !users || where == QUICK_OVER_PORT || wifi_busy(users) ||
	    asked.where != where || asked.switches != plat_tile_switches_wifi() ||
	    !asked.adapter || now.adapter != asked.adapter) return QUICK_DENIED;
	if (now.owners != asked.owners || now.player != asked.player || now.guests != asked.guests ||
	    now.link != asked.link || now.files != asked.files || now.watch != asked.watch || now.ssh != asked.ssh)
		return QUICK_ASK;
	/* File Transfer keeps its own full stop procedure and its moving-file
	 * question. Never stop another owner if that procedure cannot complete. */
	if ((users & WU_FILES) && (xs_moving() || !xs_make_way(a))) return QUICK_DENIED;
	if (users & WU_WATCH) screenshare_stop_wifi();
	if (users & WU_PLAYER) p2_stop();
	if (users & WU_LINK) link_stop();
	/* The last hotspot owner restores the previous Wi-Fi preference.
	 * Turning off a joined network is a separate, persistent switch. */
	g_wifi.at = g_wifi.failed = 0;
	if (users & WU_HOST) return QUICK_DONE;
	if (users & WU_SSH) sshlink_stop();
	return asked.switches ? wifi_switch(false) : QUICK_DONE;
}

const quick_tile quick_tile_wifi = {
	.id = QUICK_WIFI, .kind = QUICK_KIND_SWITCH, .name = S_MENU_WIFI, .mark = "wifi",
	.says = (const str_id[]){ S_MENU_OFF_TITLE, S_SYSMENU_HOTSPOT, S_QUICKRADIO_NOT_CONNECTED, S_SYSMENU_WIFI_CONNECTING,
	                          S_QUICKRADIO_TURNING_ON, S_QUICKRADIO_TURNING_OFF, S_QUICKRADIO_COULD_NOT_START,
	                          S_COUNT },
	.slides_w = wifi_slides,
	.has = wifi_has, .state = wifi_tile_state, .press = wifi_press, .ask = wifi_ask,
	.confirmed = wifi_confirmed, .details = wifi_details,
};

/* ---- Bluetooth ------------------------------------------------------- */

#define BT_READ_MS   200u
#define BT_LOOK_MS   5000u     /* the headset's name, by BlueZ (btlook.h) */

static struct {
	unsigned      at, failed;      /* read at; failed: when it was first shown */
	bt_turn_state now;
	const char   *headset;         /* the connected one's name, btlook's */
} g_bt;

static void bt_read(void)
{
	const char *why;
	int i;

	if (!due(&g_bt.at, BT_READ_MS)) return;
	bt_follow();
	g_bt.now = bt_turn_now(&why);
	if (g_bt.now == BT_TURN_FAILED) {
		/* Told here, and kept on the tile as long as the page keeps it.
		 * One that did not go off needs no line: it is still on */
		g_bt.failed = why && !strcmp(why, T(S_BT_NOT_OFF)) ? 0 : g_bt.at;
		btjob_told();
		g_bt.now = bt_turn_now(NULL);
	} else if (g_bt.failed && (g_bt.now == BT_TURN_UP || g_bt.now == BT_TURN_DOWN ||
	                           g_bt.at - g_bt.failed >= FAILED_MS)) {
		g_bt.failed = 0;
	}
	g_bt.headset = NULL;
	if (g_bt.now != BT_TURN_ON) return;
	{
		const bt_look *l = btlook_now(g_bt.at, BT_LOOK_MS, false);

		for (i = 0; i < l->n && !g_bt.headset; i++)
			if (l->dev[i].connected) g_bt.headset = l->dev[i].name;
	}
}

/* A port's menu is a second launcher, and the page's jobs are the first's */
static bool bt_has(app *a, quick_where where)
{
	(void)a;
	if (!plat_has_bluetooth() || where == QUICK_OVER_PORT) return false;
	return plat_tile_switches_bt() || where == QUICK_AT_HOME;
}

static void bt_tile_state(app *a, quick_where where, quick_state *out)
{
	(void)a; (void)where;
	bt_read();
	if (g_bt.failed) {
		out->phase = QUICK_FAILED;
		out->line = T(S_QUICKRADIO_COULD_NOT_START);
		return;
	}
	switch (g_bt.now) {
	case BT_TURN_UP:
		out->phase = QUICK_BUSY;
		out->line = T(S_QUICKRADIO_TURNING_ON);
		break;
	case BT_TURN_DOWN:
		out->phase = QUICK_BUSY;
		out->line = T(S_QUICKRADIO_TURNING_OFF);
		break;
	case BT_TURN_ON:
		out->phase = QUICK_ON;
		if (g_bt.headset) {
			quick_line_who(out, g_bt.headset);
		} else {
			out->line = T(S_MENU_ON_TITLE);
		}
		break;
	case BT_TURN_OFF:
	case BT_TURN_FAILED:
		out->phase = QUICK_OFF;
		out->line = T(S_MENU_OFF_TITLE);
		break;
	}
}

static quick_result bt_press(app *a, quick_where where)
{
	(void)where;
	if (!plat_tile_switches_bt()) {
		bt_screen(a);
		g_bt.at = 0;
		return QUICK_PAGE;
	}
	/* What it is this moment, not what the tile read last. And a headset's
	 * job of its own runs to its end first: bt_turn begins none beside it */
	if (btjob_look().running) return QUICK_DENIED;
	switch (bt_turn_now(NULL)) {
	case BT_TURN_UP:
	case BT_TURN_DOWN:   return QUICK_DENIED;
	case BT_TURN_ON:     bt_turn(false); break;
	case BT_TURN_OFF:
	case BT_TURN_FAILED: bt_turn(true); break;
	}
	g_bt.at = g_bt.failed = 0;
	return QUICK_DONE;
}

static void bt_details(app *a, quick_where where)
{
	(void)where;
	bt_screen(a);
	g_bt.at = 0;
}

const quick_tile quick_tile_bluetooth = {
	.id = QUICK_BLUETOOTH, .kind = QUICK_KIND_SWITCH, .name = S_QUICKRADIO_BLUETOOTH, .mark = "bluetooth",
	.says = (const str_id[]){ S_MENU_OFF_TITLE, S_MENU_ON_TITLE, S_QUICKRADIO_TURNING_ON, S_QUICKRADIO_TURNING_OFF,
	                          S_QUICKRADIO_COULD_NOT_START, S_COUNT },
	.has = bt_has, .state = bt_tile_state, .press = bt_press, .details = bt_details,
};

/* A radio without a Bluetooth controller keeps a second way to its
 * network details, while A on Wi-Fi itself switches the radio. */
static bool wifi_info_has(app *a, quick_where where)
{
	return where == QUICK_AT_HOME && plat_usb_port()->quick_usb && wifi_has(a, where) && !bt_has(a, where);
}

static void wifi_info_state(app *a, quick_where where, quick_state *out)
{
	(void)a; (void)where;
	out->line = T(S_GAMES_DETAILS);
	out->phase = QUICK_ON;
}

static quick_result wifi_info_press(app *a, quick_where where)
{
	wifi_details(a, where);
	return QUICK_PAGE;
}

const quick_tile quick_tile_wifi_info = {
	.id = QUICK_WIFI_INFO, .kind = QUICK_KIND_ACTION, .name = S_HOTPANEL_NETWORK, .mark = "network",
	.says = (const str_id[]){ S_GAMES_DETAILS, S_COUNT },
	.has = wifi_info_has, .state = wifi_info_state, .press = wifi_info_press,
};

/* ---- USB Cable ------------------------------------------------------- */

/* While a computer is on the cable this tile stands beside the song, and File
 * Transfer's is away. Which of the two it is, is settled as the sheet comes
 * on the screen and stands until it comes again: a cable put in or pulled
 * out under an open sheet changes what a tile says, never where one is. */
static bool cable_tile(void)
{
	static unsigned opened;
	static bool tile;

	if (!quick_is_open() || opened != quick_opened()) {
		opened = quick_opened();
		tile = usb_cable_here();
	}
	return tile;
}

static bool cable_has(app *a, quick_where where)
{
	(void)a;
	return where == QUICK_AT_HOME && !plat_usb_port()->quick_usb && cable_tile();
}

static struct {
	unsigned        at;
	bool            here;
	usbcable_choice now;
} g_cable;

static void cable_state(app *a, quick_where where, quick_state *out)
{
	(void)a; (void)where;
	if (due(&g_cable.at, 200)) {
		g_cable.here = usb_cable_here();
		g_cable.now = usb_cable_face_now();
	}
	out->phase = g_cable.here && g_cable.now != USBCABLE_CHARGE ? QUICK_ON : QUICK_OFF;
	/* Developer (SSH), the list's row, is too long for a tile */
	out->line = !g_cable.here ? T(S_XFER_STEP_UNPLUGGED)
	          : g_cable.now == USBCABLE_SHARE ? T(S_MENU_ON_TITLE)
	          : g_cable.now == USBCABLE_DEV ? T(S_QUICKRADIO_SSH) : usb_cable_name(g_cable.now);
}

static quick_result cable_press(app *a, quick_where where)
{
	(void)where;
	g_cable.at = 0;
	if (!usb_cable_here()) return QUICK_DENIED;
	return usb_cable_ask(a, quick_over(), false) ? QUICK_PAGE : QUICK_PANEL;
}

const quick_tile quick_tile_cable = {
	.id = QUICK_CABLE, .kind = QUICK_KIND_ACTION, .name = S_QUICKRADIO_USB_CABLE, .mark = "cable",
	.says = (const str_id[]){ S_XFER_MODE_CHARGE, S_XFER_MODE_PORTAL, S_QUICKRADIO_SSH, S_XFER_STEP_UNPLUGGED, S_MENU_ON_TITLE,
	                          S_MENU_OFF_TITLE, S_COUNT },
	.has = cable_has, .state = cable_state, .press = cable_press,
};

/* ---- File Transfer --------------------------------------------------- */

/* A game's start closes File Transfer, so over one there is nothing to open */
static bool xfer_has(app *a, quick_where where)
{
	(void)a;
	return where == QUICK_AT_HOME && !cable_tile();
}

static const char *xfer_name(app *a)
{
	(void)a;
	if (xs_row_cable()) return T(S_SYSMENU_XFER_CABLE);
	return T(radio_here() ? S_SYSMENU_XFER_WIFI : S_QUICKRADIO_TRANSFER);
}

static void xfer_state(app *a, quick_where where, quick_state *out)
{
	(void)a; (void)where;
	out->line = xs_row_value();
	out->phase = out->line ? QUICK_ON : QUICK_OFF;
}

/* It starts on its page, which says why when it does not: the tile has no
 * line for that. With a computer put on the cable since the sheet opened,
 * the cable's list, after the sheet has gone. */
static quick_result xfer_press(app *a, quick_where where)
{
	(void)a; (void)where;
	return QUICK_LEAVE;
}

static void xfer_after(app *a, quick_where where)
{
	(void)where;
	if (usb_cable_here()) (void)usb_cable_ask(a, NULL, false);
	else xfer_screen(a);
}

static void xfer_details(app *a, quick_where where)
{
	(void)where;
	xfer_screen(a);
}

const quick_tile quick_tile_transfer = {
	.id = QUICK_TRANSFER, .kind = QUICK_KIND_ACTION, .name = S_SYSMENU_XFER_WIFI, .name_now = xfer_name,
	.mark = "transfer",
	.says = (const str_id[]){ S_XFER_ROW_ON, S_XFER_ROW_RECEIVING, S_XFER_ROW_SENDING, S_XFER_ROW_CLOSING, S_COUNT },
	.has = xfer_has, .state = xfer_state, .press = xfer_press, .after = xfer_after,
	.details = xfer_details,
};

/* ---- SSH ------------------------------------------------------------- */

static struct {
	unsigned at;
	bool     unlocked, on, wifi;   /* Developer Mode, its SSH either way, over Wi-Fi */
	bool     usb;                  /* A turns SSH over USB on (dev_ssh_usb_waits) */
} g_ssh;

static void ssh_read(void)
{
	if (!due(&g_ssh.at, 1000)) return;
	g_ssh.unlocked = devmode_unlocked(db_dev());
	g_ssh.on = dev_ssh_any();
	g_ssh.wifi = devmode_wifi(db_dev());
	g_ssh.usb = dev_ssh_usb_waits();
}

/* Not over a port: its SSH is portkeys' (dev_ssh_tick), which this one
 * cannot tell of. Not on a development image, whose own dropbear runs from
 * boot whatever is said here. */
static bool ssh_has(app *a, quick_where where)
{
	(void)a;
	if (plat_usb_port()->quick_usb) return false;
	ssh_read();
	return g_ssh.unlocked && where != QUICK_OVER_PORT && !usblink_dev_image();
}

static const char *ssh_name(app *a)
{
	(void)a;
	ssh_read();
	return g_ssh.usb ? T(S_DEVMODE_USB) : NULL;
}

static void ssh_state(app *a, quick_where where, quick_state *out)
{
	(void)a; (void)where;
	ssh_read();
	/* On over Wi-Fi with no Wi-Fi, and A turns SSH over USB on: an off
	 * switch, under the name of what it turns on (ssh_name) */
	out->phase = g_ssh.on && !g_ssh.usb ? QUICK_ON : QUICK_OFF;
	if (out->phase == QUICK_OFF) {
		out->line = T(S_MENU_OFF_TITLE);
	} else if (g_dv.up && g_dv.ip[0]) {
		char way[sizeof out->buf];

		snprintf(way, sizeof way, "ssh root@%s", g_dv.ip);
		quick_line_who(out, way);
	} else if (!g_dv.radio && !dev_usb_on()) {
		out->line = T(S_MENU_NEEDS_WIFI);
	} else if (sshlink_failed()) {
		/* Tried again in a while (dev_ssh_tick) */
		out->phase = QUICK_FAILED;
		out->line = T(S_QUICKRADIO_COULD_NOT_START);
	} else {
		/* Needs a key, or waits for the network */
		out->line = g_ssh.wifi && g_dv.radio && sshlink_needs_key() ? T(S_QUICKRADIO_NO_KEY) : T(S_QUICKRADIO_NOT_CONNECTED);
	}
}

static quick_result ssh_press(app *a, quick_where where)
{
	bool all = true;

	(void)where;
	if (!devmode_unlocked(db_dev())) return QUICK_DENIED;
	if (dev_ssh_usb_waits()) dev_usb_set(true);
	else all = dev_ssh_set_all(!dev_ssh_any());   /* both ways, off is off */
	g_ssh.at = 0;
	if (all) return QUICK_DONE;
	/* What is in the port keeps SSH over USB off: said now, or a computer's
	 * cable put in its place finds no SSH and no reason */
	uisound_play(DS_SOUND_ACCEPT);
	result_message_over(a, T(S_DEVMODE_USB), T(S_DEVMODE_USB_LATER), quick_over(), NULL);
	return QUICK_PANEL;
}

static void ssh_details(app *a, quick_where where)
{
	(void)where;
	dev_screen(a);
	g_ssh.at = 0;
}

const quick_tile quick_tile_ssh = {
	.id = QUICK_SSH, .kind = QUICK_KIND_SWITCH, .name = S_QUICKRADIO_SSH, .name_now = ssh_name, .mark = "ssh",
	.says = (const str_id[]){ S_MENU_OFF_TITLE, S_MENU_NEEDS_WIFI, S_QUICKRADIO_NO_KEY, S_QUICKRADIO_NOT_CONNECTED,
	                          S_QUICKRADIO_COULD_NOT_START, S_COUNT },
	.has = ssh_has, .state = ssh_state, .press = ssh_press, .details = ssh_details,
};

/* ---- Private Network ------------------------------------------------- */

static struct {
	unsigned   at;
	mesh_run   run;
	mesh_state state;
} g_mesh;

static void mesh_read(void)
{
	static mesh_status st;

	if (!due(&g_mesh.at, 200)) return;
	g_mesh.run = meshd_run();
	meshd_status(&st);
	g_mesh.state = st.state;
}

/* Only signed in: before that its page is where to begin. Not over a game or
 * a port, where it rests (meshd_game_begin). */
static bool mesh_has(app *a, quick_where where)
{
	(void)a;
	mesh_read();
	return where == QUICK_AT_HOME && g_mesh.run != MR_NO_ENGINE && g_mesh.run != MR_SIGNED_OUT;
}

/* The sign-in ended: on and off do nothing, its page signs in again */
static bool mesh_again(void)
{
	return g_mesh.run == MR_RUN && (g_mesh.state == MS_KNOWN_ONLY || g_mesh.state == MS_ENDED ||
	                                g_mesh.state == MS_NEED_TOKEN || g_mesh.state == MS_LINK);
}

static void mesh_tile_state(app *a, quick_where where, quick_state *out)
{
	(void)a; (void)where;
	mesh_read();
	out->phase = QUICK_ON;
	/* What holds it back (another Wi-Fi, the battery, the heat) its page says */
	out->line = T(S_QUICKRADIO_NOT_CONNECTED);
	if (g_mesh.run == MR_OFF) {
		out->phase = QUICK_OFF;
		out->line = T(S_MENU_OFF_TITLE);
	} else if (g_mesh.run == MR_NO_NETWORK) {
		out->line = T(S_MENU_NEEDS_WIFI);
	} else if (mesh_again()) {
		out->phase = QUICK_UNSET;
		out->line = T(S_SYSMENU_SIGN_IN);
	} else if (g_mesh.run == MR_RUN && g_mesh.state == MS_FAILED) {
		out->phase = QUICK_FAILED;
	} else if (g_mesh.run == MR_RUN || g_mesh.run == MR_GAME) {
		out->line = T(g_mesh.run == MR_RUN && g_mesh.state == MS_UP ? S_SYNC_CONNECTED : S_SYSMENU_WIFI_CONNECTING);
	}
}

static quick_result mesh_press(app *a, quick_where where)
{
	(void)where;
	g_mesh.at = 0;
	mesh_read();
	g_mesh.at = 0;
	if (mesh_again()) {
		uisound_play(DS_SOUND_ACCEPT);
		mesh_row_open(a);
		return QUICK_PAGE;
	}
	meshd_set_on(!meshd_on());
	return QUICK_DONE;
}

static void mesh_details(app *a, quick_where where)
{
	(void)where;
	mesh_row_open(a);
	g_mesh.at = 0;
}

const quick_tile quick_tile_network = {
	.id = QUICK_NETWORK, .kind = QUICK_KIND_SWITCH, .name = S_MESH_ROW, .mark = "network",
	.says = (const str_id[]){ S_MENU_OFF_TITLE, S_MENU_NEEDS_WIFI, S_QUICKRADIO_NOT_CONNECTED, S_SYSMENU_WIFI_CONNECTING,
	                          S_SYNC_CONNECTED, S_SYSMENU_SIGN_IN, S_COUNT },
	.has = mesh_has, .state = mesh_tile_state, .press = mesh_press, .details = mesh_details,
};

/* ---- Share Games ----------------------------------------------------- */

/* Where its page can do something: a radio or a network, or a port that two
 * handhelds' cable works on (share_row_live). Not over a game: nothing is
 * sent or taken there, and its page is the home's. */
static bool games_has(app *a, quick_where where)
{
	(void)a;
	return where == QUICK_AT_HOME && share_row_live();
}

static void games_state(app *a, quick_where where, quick_state *out)
{
	(void)a; (void)where;
	out->line = share_tile_value();
	out->phase = out->line ? QUICK_ON : QUICK_OFF;
}

static quick_result games_press(app *a, quick_where where)
{
	(void)a; (void)where;
	return QUICK_LEAVE;
}

/* The row's own page, after the sheet has gone, as MENU opens it over the
 * shelf. Send picks games on the shelf, so what the sheet was over closes,
 * as MENU does for its row. */
static void games_after(app *a, quick_where where)
{
	(void)where;
	if (share_row_open(a)) sheet_shelf();
}

const quick_tile quick_tile_share_games = {
	.id = QUICK_SHARE_GAMES, .kind = QUICK_KIND_ACTION, .name = S_SHARE_ROW, .mark = "share-games",
	.says = (const str_id[]){ S_XFER_ROW_SENDING, S_XFER_ROW_RECEIVING, S_SHARE_VALUE_WAITING, S_COUNT },
	.has = games_has, .state = games_state, .press = games_press, .after = games_after,
};

/* ---- Share Screen ---------------------------------------------------- */

/* Over a port only while a share that went into it runs, to look at and to
 * stop, as the in-game menu's row has it (screenshare_row_here) */
static bool share_has(app *a, quick_where where)
{
	(void)a; (void)where;
	return screenshare_row_here();
}

static void share_state(app *a, quick_where where, quick_state *out)
{
	const char *tv = screenshare_row_tv();

	(void)a; (void)where;
	out->phase = tv || screenshare_running() ? QUICK_ON : QUICK_OFF;
	/* A TV's name is no word of the tile's: it slides in its room, and is never in a
	 * recording's or a share's picture */
	if (tv) quick_line_who(out, tv);
	else out->line = screenshare_row_live() ? screenshare_row_value() : T(S_QUICKRADIO_NOT_CONNECTED);
}

#define SHARE_MOST 4   /* the most that watch at once (S_SCREENSHARE_VALUE_WATCHING) */

static int share_says(app *a)
{
	char s[64];
	int n, w, most = 0;

	(void)a;
	for (n = 1; n <= SHARE_MOST; n++) {
		snprintf(s, sizeof s, TN(S_SCREENSHARE_VALUE_WATCHING, n), n);
		if ((w = quick_word_w(s)) > most) most = w;
	}
	return most;
}

/* The row's own page, over the sheet: it starts a share, and stops one that
 * runs. Left with B, the sheet is there again. */
static quick_result share_press(app *a, quick_where where)
{
	(void)where;
	uisound_play(DS_SOUND_ACCEPT);
	return screenshare_open_sheet(a, quick_over()) ? QUICK_PAGE : QUICK_PANEL;
}

const quick_tile quick_tile_share_screen = {
	.id = QUICK_SHARE_SCREEN, .kind = QUICK_KIND_ACTION, .name = S_SCREENSHARE_ROW, .mark = "share-screen",
	.says = (const str_id[]){ S_MENU_OFF_TITLE, S_QUICKRADIO_NOT_CONNECTED, S_SCREENSHARE_VALUE_ON, S_COUNT },
	.says_w = share_says,
	.has = share_has, .state = share_state, .press = share_press,
};
