/* SPDX-License-Identifier: GPL-3.0-only */
/* ZyperNet on the device. See device.h. */
#include "device.h"

#include "../../app.h"
#include "../../hare.h"
#include "../../look.h"
#include "../../mdns.h"
#include "../../notice.h"
#include "../../noticeq.h"
#include "../../panel.h"
#include "../../private.h"
#include "../../share_screen.h"
#include "../../sharefront.h"
#include "../../shareusb.h"
#include "../../shareview_screen.h"
#include "../../sshlink.h"
#include "../../uisound.h"
#include "../../usbport.h"
#include "../../webtheme.h"
#include "../gameshare.h"
#include "../../ownnet.h"
#include "ownradio.h"

#ifdef ZYPEROS_DESK
#include <dirent.h>
#endif
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* The way last started on each network (ways.h's zn_way_of), on this handheld.
 * 1.1.2 and before kept it under another name: read once, and gone then. */
#define ZN_WAY_KEY     "mp.way"
#define ZN_WAY_KEY_OLD "p2.way"
#define ZN_WAYS_BUF 512                 /* 8 lines of a letter, 32 bytes and a break */
#define ZN_LOOK_MS  200

bool g_shot_seat;
static struct { zn_seat who; zn_browser_state st; } shot;

bool zn_shot_parse(const char *kind)
{
	static const struct { const char *kind; zn_seat who; zn_browser_state st; } KINDS[] = {
		{ "off",       ZN_SEAT_OFF,   ZN_BROWSER_OFF },
		{ "waiting",   ZN_SEAT_BROWSER, ZN_BROWSER_WAITING },
		{ "connected", ZN_SEAT_BROWSER, ZN_BROWSER_CONNECTED },
		{ "turns",     ZN_SEAT_SAME,  ZN_BROWSER_OFF },
		{ "usb",       ZN_SEAT_USB,   ZN_BROWSER_OFF },
	};
	size_t i;

	for (i = 0; i < sizeof KINDS / sizeof KINDS[0]; i++)
		if (!strcmp(kind, KINDS[i].kind)) {
			g_shot_seat = true;
			shot.who = KINDS[i].who;
			shot.st = KINDS[i].st;
			return true;
		}
	return false;
}

/* What the in-game menu's row says */
zn_browser_state zn_row_state(void)
{
	return g_shot_seat ? shot.st : zn_browser_now();
}

zn_seat zn_row_seat(void)
{
	return g_shot_seat ? shot.who : zn_seat_now();
}

void zn_row_step(void)
{
	multiplayer_hint_dismiss();
	if (zn_seat_now() == ZN_SEAT_BROWSER) {
		uisound_play(DS_SOUND_DENY);
		return;
	}
	/* Off, Take Turns, and the USB pad while one is plugged in */
	uisound_play((zn_usb_on() ? zn_usb_set(false) :
	              !zn_same_on() ? zn_same_set(true) :
	              plat_usb_pad() > 0 ? zn_usb_set(true) : zn_same_set(false)) ? DS_SOUND_MOVE : DS_SOUND_DENY);
}

/* The Wi-Fi network the handheld has joined: its name by Wi-Fi's look, asked
 * when a new address comes and taken from an answer to that question alone,
 * never while ZyperNet has a session, so it stays for the way back from the hotspot,
 * whose start took the network away; its address then; the way last started
 * there (ZN_WAY_KEY); and whether the hotspot took it away. */
static struct {
	char     name[WIFI_SSID_MAX], addr[48];
	zn_way  way;
	bool     joined, asking, returns;
	unsigned asked, looked;
} net = { .way = ZN_WAY_NETWORK };

static void ways_read(char *list, size_t n)
{
	list[0] = '\0';
	if (!db_dev() || db_get_str(db_dev(), ZN_WAY_KEY, list, n, "") ||
	    !db_get_str(db_dev(), ZN_WAY_KEY_OLD, list, n, "")) return;
	if (db_set_str(db_dev(), ZN_WAY_KEY, list)) db_del(db_dev(), ZN_WAY_KEY_OLD);
}

/* The network's name now, and the way last started on it */
static void net_read(void)
{
	const wifi_held *w = wifi_look_since(net.asked);
	char list[ZN_WAYS_BUF];

	if (!w) return;
	net.asking = false;
	net.name[0] = '\0';
	if (w->state == WIFI_CONNECTED && w->ssid[0]) snprintf(net.name, sizeof net.name, "%s", w->ssid);
	ways_read(list, sizeof list);
	net.way = zn_way_of(list, net.name);
}

void zn_way_look(void)
{
	const unsigned now = plat_now_ms();
	char ip[48];
	bool addr;

	if (zn_browser_way() != ZN_WAY_NONE || (!net.asking && net.looked && now - net.looked < ZN_LOOK_MS)) return;
	net.looked = now ? now : 1;
	addr = webway_net_addr(ip, sizeof ip);
	/* A new address is a network joined, or another one */
	if (addr && strcmp(ip, net.addr)) {
		net.asking = true;
		net.asked = wifi_now_ms();
		net.name[0] = '\0';
	}
	if (addr) net.returns = false;
	else if (!net.returns) {
		net.asking = false;
		net.name[0] = '\0';
	}
	snprintf(net.addr, sizeof net.addr, "%s", addr ? ip : "");
	if (net.asking) net_read();
	net.joined = addr && net.name[0];
}

zn_way zn_way_first(void)
{
	const bool adapter = hotspot_available() && !screenshare_uses_network();
	zn_way way;

	zn_way_look();
	way = zn_way_choose(zn_way_now(adapter, plat_usb_peer() == USB_PEER_COMPUTER, net.addr[0] != '\0'), net.way, adapter);
	return way == ZN_WAY_NONE && shareusb_available() ? ZN_WAY_CABLE : way;
}

/* Written only when that changes it, for a network that has a name */
void zn_way_keep(zn_way way)
{
	char list[ZN_WAYS_BUF], out[ZN_WAYS_BUF];

	net.returns = way == ZN_WAY_HOTSPOT && net.joined;
	if (!net.joined || !db_dev() || (way != ZN_WAY_NETWORK && way != ZN_WAY_HOTSPOT)) return;
	net.way = way;
	ways_read(list, sizeof list);
	if (zn_way_put(list, net.name, way, out, sizeof out) && strcmp(out, list))
		db_set_str(db_dev(), ZN_WAY_KEY, out);
}

const char *zn_way_net(void)
{
	return private_name(net.name);
}

bool zn_wifi_returns(void)
{
	return net.returns && !hotspot_in_use() && wifi_to_be_on();
}

/* ---- what the seats are done with (seats.h) -------------------------------- */

static bool on_resident(const char *line) { return plat_resident_line("%s", line); }

static bool on_answer(const char *prefix, char *out, unsigned n, unsigned ms)
{
	return plat_resident_sync_line(prefix, out, n, (int)ms);
}

/* The accent the handheld shows now and its corners (src/webtheme.h): the
 * friend's page is light or dark by the friend's own phone */
static bool on_theme(void)
{
	return webtheme_write(WEBTHEME_FILE, theme()->accent, look_square());
}

/* "Player 2" over "Joined the game" over the game, in the queue with the
 * other pop-ups: the player's own name over what happened *(the confusing
 * points of the Player 2 Row lab, 2026-12-10)*, and the row's name once it
 * stopped for all of them */
static void on_notice(zn_news what, int player)
{
	char head[48];

	if (what == ZN_STOPPED) {
		snprintf(head, sizeof head, "%s", T(S_MULTIPLAYER_ROW));
		fprintf(stderr, "multiplayer: said it stopped\n");
	} else {
		snprintf(head, sizeof head, T(S_MULTIPLAYER_PLAYER), player);
		fprintf(stderr, "multiplayer: player %d %s\n", player, what == ZN_JOINED ? "joined" : "left");
	}
	notice_queue_art(NQ_SET, 3000, TOASTART_PAD, what == ZN_JOINED ? TOAST_DONE : TOAST_PLAIN, head,
	                 T(what == ZN_STOPPED ? S_MULTIPLAYER_STOPPED : what == ZN_JOINED ? S_MULTIPLAYER_JOINED
	                                                                            : S_MULTIPLAYER_LEFT));
}

/* The page's words in the language the handheld is in, as hare's /i18n.js */
static const char *on_lang(void) { return lang_code(i18n_lang()); }

/* The share's guests, read from the file rather than mapped: a hundred
 * bytes ten times a second, and nothing held from one game to the next,
 * whose share is a new file. No file, its magic cleared, or another
 * session's, is no share. */
static int on_guests(const char *id)
{
	zn_share_head h;
	int fd = open(ZN_SHARE_PATH, O_RDONLY | O_CLOEXEC);
	ssize_t got;

	if (fd < 0) return -1;
	got = pread(fd, &h, sizeof h, 0);
	close(fd);
	if (got != (ssize_t)sizeof h || h.magic != ZN_SHARE_MAGIC || memcmp(h.id, id, sizeof h.id)) return -1;
	return (int)(h.guests & 0x7FFFFFFFu);
}

static void on_unshare(void) { unlink(ZN_SHARE_PATH); }

/* ---- what a way is done with (ways.h) ------------------------------------ */

static bool hot_start(zn_path *p)
{
	return !screenshare_uses_network() && webway_open(&p->web, HOT_ZYPERNET, WEBWAY_HOTSPOT);
}

static int hot_poll(zn_path *p)
{
	webway_poll(&p->web);
	return (int)p->web.hs;
}

static void way_stop(zn_path *p)  { webway_close(&p->web); }
static void cable_up(zn_path *p)  { webway_open(&p->web, HOT_ZYPERNET, WEBWAY_CABLE); }

/* The link's bind ends in hwput's child, and only a look at the cable sees
 * that end and hands usb0 to its bring-up (gadget.h's gadget_pump, then
 * after_bind). Nothing else looks at it while the code's page or the game is
 * up: a port that is a host by default, the R36S's, brought usb0 up only at the
 * next look, the session's stop, and took it down again at once. So the look is
 * made here, at each tick until the address is there. */
static bool cable_ready(void)
{
	char ip[16];

	return shareusb_address(plat_cable_addr(), ip, sizeof ip);
}

#ifdef ZYPEROS_DESK
/* A computer's check of two launchers has no port between them: the cable is
 * in while this file is there, and both ends meet on loopback */
static const char *desk_cable(void)
{
	const char *cable = getenv("ZYPEROS_DESK_PEER");
	return cable && *cable ? cable : NULL;
}
#endif

static bool peer_cable(zn_path *p, char *self, size_t sn, char *other, size_t on)
{
#ifdef ZYPEROS_DESK
	if (desk_cable()) {
		snprintf(self, sn, "127.0.0.1");
		snprintf(other, on, "127.0.0.1");
		return !access(desk_cable(), F_OK);
	}
#endif
	if (!p->cable.ops) sharecable_use(&p->cable, &sharecable_port_ops);
	sharecable_tick(&p->cable, true);
	return sharecable_addrs(&p->cable, self, (unsigned)sn, other, (unsigned)on);
}

static void peer_cable_end(zn_path *p)
{
	if (p->cable.ops) sharecable_tick(&p->cable, false);
}

static bool net_turning(void) { return wifi_turn_now(NULL) == WIFI_TURN_UP; }

/* ---- a network of two handhelds' own ------------------------------------- */

static struct { bool hosts, joins, hears; } own;

bool zn_own_network(void) { return own.hosts || own.joins; }
bool zn_own_radio(void)   { return zn_own_network() || own.hears; }

#ifdef ZYPEROS_DESK
/* A computer's check of two launchers has no radio: the networks in the air
 * are files in a folder, and both ends meet on loopback
 * (tools/zypernet/match-desk.py) */
static char desk_on[sizeof ((zn_own *)0)->ssid];     /* the one this launcher made or joined */
static bool desk_returns;      /* ...and it is waited for (own_return) */

static const char *desk_air(void)
{
	const char *air = getenv("ZYPEROS_DESK_AIR");
	return air && *air ? air : NULL;
}

static bool desk_file(const char *ssid, char *out, size_t n)
{
	return *ssid && snprintf(out, n, "%s/%s", desk_air(), ssid) < (int)n;
}

static bool desk_has(const char *name)
{
	char file[CFG_STR * 2];
	return desk_file(name, file, sizeof file) && !access(file, F_OK);
}

static bool desk_there(void) { return desk_has(desk_on); }

/* Loopback, or the addresses of two that each have a network namespace
 * (tools/zypernet/reach-check.py) */
static const char *desk_addr(bool host)
{
	const char *at = getenv(host ? "ZYPEROS_DESK_AIR_HOST" : "ZYPEROS_DESK_AIR_SELF");

	/* A guest that its Wi-Fi dropped, or with the host's network gone
	 * (tools/zypernet/holds-desk.py) */
	if (!host && (desk_has(".dropped") || (own.joins && !desk_there()))) return "";
	return at && *at ? at : "127.0.0.1";
}

static bool desk_make(void)
{
	char file[CFG_STR * 2];
	const int fd = desk_file(desk_on, file, sizeof file) ? open(file, O_CREAT | O_WRONLY | O_CLOEXEC, 0600) : -1;

	if (fd >= 0) close(fd);
	return fd >= 0;
}

static void desk_unmake(void)
{
	char file[CFG_STR * 2];
	if (desk_file(desk_on, file, sizeof file)) unlink(file);
}

/* The host's Wi-Fi adapter is out while ".unplugged" is there, and its network
 * with it. As the hotspot's: FAILED, and STARTING once it is waited for */
static int desk_poll(void)
{
	if (desk_has(".unplugged")) {
		desk_unmake();
		return desk_returns ? HOTSPOT_STARTING : HOTSPOT_FAILED;
	}
	if (desk_returns) desk_returns = !desk_make();
	return desk_there() ? HOTSPOT_UP : HOTSPOT_FAILED;
}
#else
static const char *desk_air(void) { return NULL; }
static const char *desk_addr(bool host) { (void)host; return ""; }
#endif

const char *zn_own_problem(void)
{
	if (share_holds_radio() || screenshare_running() ||
	    (sshlink_running() == SSHLINK_NET && sshlink_sessions() > 0)) return T(S_MULTIPLAYER_BUSY);
	return desk_air() || hotspot_available() ? NULL : T(S_MULTIPLAYER_NO_WIFI);
}

static bool own_start(const zn_own *net)
{
	own.hosts = true;       /* one that failed owes its end too */
#ifdef ZYPEROS_DESK
	if (desk_air()) {
		snprintf(desk_on, sizeof desk_on, "%s", net->ssid);
		return desk_make();
	}
#endif
	return hotspot_start_named(net->ssid, ZN_OWN_PASS);
}

static int own_poll(void)
{
#ifdef ZYPEROS_DESK
	if (desk_air()) return desk_poll();
#endif
	return (int)hotspot_poll();
}

static bool own_return(void)
{
#ifdef ZYPEROS_DESK
	if (desk_air()) return desk_returns = desk_has(".unplugged");
#endif
	return hotspot_return();
}

static void own_stop(void)
{
#ifdef ZYPEROS_DESK
	if (desk_air()) desk_unmake();
	desk_on[0] = '\0';
	desk_returns = false;
#endif
	if (!desk_air()) hotspot_stop();
	own.hosts = false;
}

static bool scan_start(void)
{
	own.hears = true;
	return desk_air() || ownnet_scan_start();
}

static int scan_poll(void) { return desk_air() ? 1 : ownnet_scan_poll(); }

_Static_assert(ZN_HEARD_MAX == WIFI_MAX_NETS, "every network of a scan");

static int scan_take(zn_own *out, int max)
{
	wifi_net nets[WIFI_MAX_NETS];
	int n = 0;

#ifdef ZYPEROS_DESK
	if (desk_air()) {
		DIR *d = opendir(desk_air());
		for (struct dirent *e; d && n < max && (e = readdir(d)); )
			if (e->d_name[0] != '.') snprintf(out[n++].ssid, sizeof out->ssid, "%.*s", (int)sizeof out->ssid - 1, e->d_name);
		if (d) closedir(d);
		for (int i = 0; i < n; i++) out[i].bssid[0] = '\0';
		return n;
	}
#endif
	const int heard = wifi_scan_take_named(ZN_OWN_PREFIX, nets, WIFI_MAX_NETS);
	char name[sizeof ((zn_host *)0)->name];
	for (int i = 0; i < heard && n < max; i++) {
		/* A phone's hotspot and Share Games' network begin so too */
		if (!zn_own_read(nets[i].ssid, name, sizeof name)) continue;
		snprintf(out[n].ssid, sizeof out->ssid, "%.*s", (int)sizeof out->ssid - 1, nets[i].ssid);
		snprintf(out[n++].bssid, sizeof out->bssid, "%s", nets[i].bssid);
	}
	return n;
}

static bool join_start(const zn_own *net)
{
	own.joins = true;
#ifdef ZYPEROS_DESK
	if (desk_air()) {
		snprintf(desk_on, sizeof desk_on, "%s", net->ssid);
		return desk_there();
	}
#endif
	return wifi_join_temp(net->ssid, net->bssid, ZN_OWN_PASS);
}

static int join_poll(char *addr, size_t n)
{
	if (!desk_air()) return ownnet_join_poll(addr, (unsigned)n);
	return snprintf(addr, n, "%s", desk_addr(false)) > 0;
}

/* The saved networks back, and the radio down again if the first scan found
 * it down */
static void join_end(void)
{
#ifdef ZYPEROS_DESK
	desk_on[0] = '\0';
#endif
	if (!desk_air()) ownnet_join_end();
	own.joins = own.hears = false;
}

static bool net_addr(char *addr, size_t n)
{
#ifdef ZYPEROS_DESK
	if (desk_air() && desk_there()) return snprintf(addr, n, "%s", desk_addr(own.hosts)) > 0;
#endif
	return webway_net_addr(addr, n);
}

/* Idle (mdns.h): Developer Mode's SSH can have the name already, on this link
 * or another, and takes it over when it starts */
static bool name_start(zn_path *p, const char *addr)
{
	p->name = mdns_take_idle_on(p->way == ZN_WAY_CABLE ? "usb0" : "wlan0", addr, p->way != ZN_WAY_CABLE);
	return p->name != 0;
}

static void name_stop(zn_path *p)
{
	mdns_drop_idle(p->name);
	p->name = 0;
}

const char *zn_path_name(const zn_path *p)
{
	return *p->self ? mdns_ready_name_on(p->way == ZN_WAY_CABLE ? "usb0" : "wlan0", p->self) : NULL;
}

static char g_program[CFG_STR * 2];
/* The adapter's plug on a port that waits to be told (usbpower_match_step) */
#define PORT_LOOK_MS 200u
static void own_waits(bool waits)
{
	static usbpower_match m;
	static unsigned looked;
	const unsigned now = plat_now_ms();
	const bool demand = plat_usb_port()->host_demand;
	usb_power p = { 0 };
	int told;

	if (waits && now - looked < PORT_LOOK_MS) return;
	looked = now;
	if (!plat_usb_power(&p)) p.known = false;
	told = usbpower_match_step(&m, &p, waits, demand, !usbport_free());
	if (told == USBPOWER_MATCH_NOTHING) return;
	fprintf(stderr, "multiplayer: %s\n", told == USBPOWER_MATCH_ON ? "the port powers the match's adapter when it is in again"
	                                                                : "the port is as it was before the match's wait");
	if (demand) plat_usb_host_demand(told == USBPOWER_MATCH_ON);
	else usb_auto_match(told == USBPOWER_MATCH_ON);
}

static zn_way_calls g_ways = {
	hot_start, hot_poll, way_stop, cable_up, way_stop, cable_ready, peer_cable, peer_cable_end,
	own_start, own_poll, own_return, own_stop, scan_start, scan_poll, scan_take, join_start, join_poll, join_end, ZN_HOTSPOT_ADDR,
	own_waits, net_addr, net_turning, name_start, mdns_poll, name_stop, NULL,
};
static zn_seat_calls g_seats = {
	on_resident, on_answer, on_theme, on_guests, on_unshare, on_notice, on_lang, plat_usb_pad, NULL, NULL,
};

/* ZyperNet beside the launcher on the card, the page in its res/web
 * (mk/payload.sh lays both out) */
void zn_setup(void)
{
	snprintf(g_program, sizeof g_program, "%s/zypernet", P_ROOT);
	g_seats.zypernet = g_program;
	g_seats.root = P_WEB;
	g_ways.cable_addr = plat_cable_addr();
	if (desk_air()) g_ways.own_addr = desk_addr(true);
	zn_calls = &g_seats;
	zn_ways_use(&g_ways);
	mp_sys.free_port = sharefront_let_go;
}
