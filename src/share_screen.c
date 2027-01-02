/* SPDX-License-Identifier: GPL-3.0-only */
/* Share Games' screens (src/share_screen.h) */
#include <limits.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <time.h>

#include "app.h"
#include "aout_route.h"
#include "apps_screen.h"     /* is_apps: an app is no game to send */
#include "artbadge.h"
#include "bgm.h"
#include "captive.h"
#include "card2.h"
#include "card2_shelf.h"
#include "card2lib.h"
#include "ctl_channel.h"
#include "device/desk.h"
#include "devmode_screen.h"   /* dev_usb_cable_ask */
#include "ds/confirm.h"
#include "ds/mark.h"
#include "ds/page.h"
#include "ds/pixelmark.h"
#include "gamedel.h"
#include "hare.h"
#include "home.h"           /* home_art_key */
#include "hometoast.h"
#include "hotspot.h"
#include "httpd.h"
#include "i18n.h"
#include "keyhints.h"
#include "levels.h"
#include "handname.h"
#include "zypernet/launcher/ownradio.h"
#include "linkpanel.h"
#include "ownnet.h"
#include "panel.h"
#include "macfiles.h"
#include "menu_panel.h"    /* --sendto-fit: each row as drawn */
#include "platform.h"
#include "portinfo.h"
#include "posename.h"
#include "private.h"
#include "sendplan.h"
#include "share.h"
#include "share_screen.h"
#include "share_target.h"
#include "sharecable.h"
#include "shelfbuild.h"
#include "shots_screen.h"
#include "storage.h"            /* st_sum_*: the size of what goes */
#include "taskhold.h"
#include "textadd.h"
#include "theme.h"
#include "topbar.h"
#include "tween.h"
#include "ui.h"
#include "uisound.h"
#include "usbdrive_screen.h"   /* page_top */
#include "usbpower.h"
#include "wifi.h"
#include "xfer.h"
#include "zyperdraw.h"

/* A handheld's own network for Share Games: this, then its name. The code makes
 * the password (ownnet_pass) */
#define SHARE_SSID_PREFIX "ZyperOS-Share-"
/* "Going on from 753 MB", after the other one is back, stays this long */
#define SHARE_NOTE_MS 3000u
/* Rows of the page while games move, and of an offer, in sight: an offer's
 * Card row and the line that says where plain items land each take one's
 * room */
#define PROG_ROWS  4
#define OFFER_ROWS 4
#define OFFER_PORT_ROWS 2   /* of them, the room of the lines that say what a port is */
#define ALL_ROWS   (SHARE_GAMES + 8)

/* ---- what is kept between passes ----------------------------------------- */

/* A game picked to send: its key, as its own system has it, copied (the
 * shelf's entries move when a shelf is read again) */
typedef struct {
	char tag[CFG_STR], folder[CFG_STR], core[CFG_STR], exts[CFG_STR], roms[LIB_PATH];
	char file[LIB_PATH], name[LIB_NAME], title[LIB_NAME];
	unsigned dir;
	unsigned char card, sib;    /* game_entry's: its card, and which folder of its system's there */
	unsigned long long bytes;   /* its files and its art (SP_GAME_AND_ART) */
} pick;

static struct {
	bool on;
	pick p[SHARE_GAMES];
	int n;
	unsigned long long bytes;
} P;

/* How the games move, for the word under the heading */
typedef enum { WAY_WIFI, WAY_OWN, WAY_THEIRS, WAY_CABLE } share_way;

static struct {
	app *a;
	const char *shot;           /* --share KIND */
	bool radio, network;        /* at the last pass */
	char ssid[WIFI_SSID_MAX];   /* the Wi-Fi network this one is on */
	int pages;                  /* a page of Share Games' is up: nothing of its own opens over it */
	bool shelf_due;             /* a game came in: its shelf read again */
	/* The receiving end */
	bool recv_page;             /* Receive is open: it listens there too */
	bool hot;                   /* its own network was started (hotspot_start_named) */
	bool own;                   /* ...and is up */
	bool hot_failed;            /* ...or did not come up, or went */
	char code[OWNNET_CODE_LEN + 1];
	bool recv_bg;               /* games come behind the shelf: their end is a pop-up */
	/* Their end, kept as it is first seen: the engine keeps a share that
	 * is over SHARE_GONE_MS and no longer */
	bool recv_ended, recv_end_items;
	int recv_end_in;
	char recv_end_from[SHARE_NAME_MAX];
	/* Stopped from here (Stop After This Game, Cancel Now): its server
	 * stays for the sender to hear it, and the engine closes it */
	bool recv_own_end;
	bool recv_cancelled;        /* ...by Cancel Now, which the sender has not heard yet */
	bool recv_held;             /* the last pass saw SR_HELD */
	unsigned long long recv_done, rate_done;
	unsigned rate_at, recv_rate;
	/* The sending end */
	share_send_view sv;         /* as the last pass read it */
	bool send_bg;               /* games go behind the shelf */
	bool send_stop_here;        /* this one asked the send to stop: one that stopped otherwise was stopped there */
	bool send_items;            /* what goes is plain files and folders, not games (share_send_paths) */
	bool send_app;              /* ...for an app: it is under the pages, so nothing of it moves behind the shelf */
	const char *send_file;      /* --share-send FILE: paths to send from the home, a line each */
	const char *send_file_app;  /* --share-send-app NAME FILE: ...for the app of this name, a zero byte between them */
	/* Not Now, last heard: from where and when. The other one answers that
	 * address busy for SHARE_GONE_MS after it */
	char no_addr[SHARECABLE_ADDR_MAX];
	unsigned no_at;
	bool send_held;
	bool looked;                /* a scan began: the radio is put back at the end */
	bool joined;                /* on the other one's own network */
	share_way way;
	/* The USB-C cable between the two (src/sharecable.h) */
	bool cable_flow;            /* Send's pages are open: with Receive's, the ones that use it */
	bool to_page;               /* Send To is looking: it is told the cable's other end */
	char cable_other[SHARECABLE_ADDR_MAX];   /* the other handheld's address on it while it is up */
	char send_addr[SHARECABLE_ADDR_MAX];     /* where the games that go were sent */
	unsigned cable_ups;         /* how often it had come up when the engine was last told */
	int cable_st;               /* its state as last said in the log */
	bool recv_began;            /* an offer is in, or its games come */
	bool recv_cable;            /* ...and the cable was up as it came: held until its games end */
	bool recv_on_cable;         /* ...and it came over it */
	/* "Going on from": until when, and from where */
	unsigned note_until;
	unsigned long long note_from;
} G;

#ifdef ZYPEROS_DESK
/* Desk mode's network, for a check of both ends with no handheld
 * (tools/share-screens-check.py): with ZYPEROS_DESK_SHARE naming an address
 * ("127.0.0.1") this computer's loopback is the network the launcher is on:
 * its home listens there, and Send To asks that address alone (loopback_only
 * in src/share.c). This computer's own Wi-Fi is never touched. */
static const char *desk_net(void)
{
	const char *e = getenv("ZYPEROS_DESK_SHARE");

	return e && *e ? e : NULL;
}
#else
static const char *desk_net(void) { return NULL; }
#endif

static const char *self_name(void) { return handname(); }

static void bytes_text(unsigned long long n, char *out, size_t on)
{
	sys_menu_bytes(n, out, on);
}

static bool recv_moving(share_recv_stage s) { return s == SR_MOVING || s == SR_HELD; }
static bool send_moving(share_send_stage s) { return s == SS_MOVING || s == SS_HELD; }

/* ---- the receiving end's card -------------------------------------------- */

/* Every system this handheld has, the ones with no game yet too (the
 * home's list leaves those out): read from systems.cfg the first time an
 * offer needs it, with the folders the shelves read, as File Transfer reads
 * its own */
static systems_cfg g_sys;
static int g_sys_read;      /* 0 not yet, 1 read, -1 could not */

const systems_cfg *all_systems(void)
{
	char path[LIB_PATH];

	if (!g_sys_read) {
		snprintf(path, sizeof path, "%s/systems.cfg", P_ROOT);
		g_sys_read = cfg_load_systems(path, &g_sys) ? 1 : -1;
		if (g_sys_read > 0) shelf_folders_apply(&g_sys);
	}
	return g_sys_read > 0 ? &g_sys : NULL;
}

/* The system a folder of games is, by its own folder's name or one of its
 * EmulationStation names in any case, as the shelves read a second card
 * ("psx", "Roms/PS1"): the sender names the folder its game is in. NULL
 * for a name that is no system's. */
static const system_cfg *sys_of_folder(const char *folder)
{
	const systems_cfg *all = all_systems();
	int i, k;

	if (!all || !folder || !*folder) return NULL;
	for (i = 0; i < all->count; i++)
		if (all->systems[i].folder[0] && !strcmp(all->systems[i].folder, folder)) return &all->systems[i];
	for (i = 0; i < all->count; i++) {
		const system_cfg *s = &all->systems[i];
		char es[CFG_STR];

		if (!s->folder[0]) continue;
		if (!strcasecmp(s->folder, folder) || !strcasecmp(s->home, folder)) return s;
		for (k = 0; cfg_es_at(s, k, es, sizeof es); k++)
			if (!strcasecmp(es, folder)) return s;
	}
	return NULL;
}

/* The Ports shelf's own system, PortMaster's: never one a program of its own
 * runs (is_port has both) */
static bool ports_system(const system_cfg *s)
{
	return s && !strcmp(s->core, "port");
}

/* WHERE ANOTHER HANDHELD MAY PUT A GAME is this one's to say, never the
 * sender's. A system of games: none for a name that is no system's here,
 * none for a system a program of its own runs (its folder holds what the
 * launcher starts) or MP4's; and Ports on a handheld that runs them, by the
 * rule of its own below (port_file_ok). The same rule the sending end keeps
 * (share_can_send). */
static const system_cfg *games_system(const char *folder)
{
	const system_cfg *s = sys_of_folder(folder);

	if (!s || !s->folder[0] || is_mp4(s)) return NULL;
	if (is_port(s) && !(ports_system(s) && pm_can_install())) return NULL;
	return s;
}

/* A name some system lists as a BIOS file it reads (systems.cfg's disc and
 * type BIOS, the lists the sending end finds them by), exactly: never
 * another file under Bios, where a player's own programs are too (PICO-8's) */
static bool bios_name(const char *rel)
{
	const systems_cfg *all = all_systems();
	int i;

	if (!all || !rel || !*rel) return false;
	for (i = 0; i < all->count; i++) {
		const system_cfg *s = &all->systems[i];
		char names[CFG_STR * 2 + 2], *p, *save = NULL;

		snprintf(names, sizeof names, "%s,%s", s->disc_bios, s->type_bios);
		for (p = strtok_r(names, ",", &save); p; p = strtok_r(NULL, ",", &save))
			if (!strcmp(p, rel)) return true;
	}
	return false;
}

/* A name with no part that begins with a dot */
static bool no_dot_part(const char *rel)
{
	return rel[0] != '.' && !strstr(rel, "/.");
}

static const char *ext_of(const char *rel)
{
	const char *slash = strrchr(rel, '/'), *dot = strrchr(slash ? slash + 1 : rel, '.');

	return dot && dot[1] ? dot + 1 : NULL;
}

/* A file under a system's folder, `rest` below it. A finished cover or
 * video in .media, by those two kinds alone. A game's own file (`game`):
 * anywhere else that is no dot name and none of the lists the launcher
 * itself reads there (EmulationStation's gamelist.xml), since a disc's
 * tracks and a game kept as a folder are files of any kind beside the one
 * that starts it. A plain file: of a kind the system takes. */
static bool system_file_ok(const system_cfg *s, const char *rest, bool game)
{
	const char *base = strrchr(rest, '/'), *ext = ext_of(rest);
	int k;

	base = base ? base + 1 : rest;
	if (!*rest) return false;
	if (!strncmp(rest, ".media/", 7)) {
		const char *name = rest + 7;

		return *name && name[0] != '.' && !strchr(name, '/') && ext && (!strcmp(ext, "png") || !strcmp(ext, "mp4"));
	}
	if (!no_dot_part(rest) || !strcasecmp(base, "gamelist.xml")) return false;
	if (game) return true;
	if (!ext) return false;
	if (s->exts[0] && lib_ext_allowed(ext, s->exts)) return true;
	for (k = 0; k < s->ntakes; k++)
		if (s->takes[k].exts[0] && lib_ext_allowed(ext, s->takes[k].exts)) return true;
	return false;
}

/* pi_folder_free, asked once for the files of a folder that come one after
 * the other: some ports have a thousand */
static bool port_folder_free(const char *dir, const char *top, const char *script)
{
	static char last[LIB_PATH * 3];
	static unsigned at;
	static bool ok;
	char key[LIB_PATH * 3];

	if (snprintf(key, sizeof key, "%s\n%s\n%s", dir, top, script) >= (int)sizeof key) return false;
	if (strcmp(key, last) || plat_now_ms() - at > 500u) {
		ok = pi_folder_free(dir, top, script);
		snprintf(last, sizeof last, "%s", key);
		at = plat_now_ms();
	}
	return ok;
}

/* The file at `rest` of the Ports folder `dir`, of a port that starts by
 * `script`: that script at the top, its finished cover or video, or a file in
 * a folder no other port here runs from. Never a name that is PortMaster's,
 * which every port runs on, no hidden name at the top, and nothing of a
 * Mac's. In the port's folder a dot name is the port's. */
static bool port_file_ok(const char *dir, const char *rest, const char *script)
{
	const char *slash = strchr(rest, '/'), *ext = ext_of(rest), *base = strrchr(rest, '/');
	const size_t stem = strlen(script) > 3 ? strlen(script) - 3 : 0;
	char top[LIB_PATH];

	if (!stem || strcasecmp(script + stem, ".sh") || strchr(script, '/') || script[0] == '.' || strchr(script, '~') ||
	    pi_reserved(script)) return false;
	if (!strncmp(rest, ".media/", 7)) {
		const char *name = rest + 7;

		return !strncmp(name, script, stem) && (!strcmp(name + stem, ".png") || !strcmp(name + stem, ".mp4"));
	}
	if (!slash) return ext && !strcmp(rest, script);
	if (snprintf(top, sizeof top, "%.*s", (int)(slash - rest), rest) >= (int)sizeof top) return false;
	/* A card drops a name's last dots and spaces, and a FAT32 one has a
	 * short name for each long one: "PortMaster." and "PORTMA~1" are it too */
	if (!top[0] || top[0] == '.' || top[0] == ' ' || strchr(". ", top[strlen(top) - 1]) || strchr(top, '~') ||
	    pi_reserved(top) || macfile_name(base + 1) || !slash[1]) return false;
	return port_folder_free(dir, top, script);
}

/* share_recv_cfg's place_ok: whether a share may write the file at
 * `page_path` (File Transfer's page path), of a game that starts by `game`,
 * or (NULL) a plain file or a BIOS row's. A system's folder by the rule above, on either card; a BIOS
 * file by its name; a plain item in the player's music, books, films, menu
 * music or saves; anything under Received; and nothing else. */
static bool recv_place_ok(const char *page_path, const char *game)
{
	char folder[CFG_STR];
	const char *p = page_path, *slash, *root = P_ROMS, *under;

	if (!p) return false;
	if (!strncmp(p, "received/", 9)) return p[9] != '\0';
	if (!strncmp(p, "bios/", 5)) return !game && bios_name(p + 5);
	/* The player's own music, books, films, menu music and saves: files a
	 * player reads or a core reads as data, as File Transfer's page takes
	 * them. A plain item alone (no game brings one), no dot name in it;
	 * the engine never replaces what is there. */
	{
		static const char *const data[] = { "music/", "books/", "videos/", "bgm/", "saves/" };

		for (size_t i = 0; i < sizeof data / sizeof data[0]; i++) {
			size_t n = strlen(data[i]);

			if (!strncmp(p, data[i], n)) return !game && p[n] != '\0' && no_dot_part(p + n);
		}
	}
	if (!strncmp(p, "card2/", 6)) {
		/* The second card's games root, as recv_dest names it, then the
		 * system's folder there */
		char shown[LIB_PATH];
		size_t n;

		p += 6;
		root = card2_mount_path();
		under = p;
		card2_root_shown(card2_game_root(P_ROMS, 1), card2_mount_path(), shown, sizeof shown);
		n = strlen(shown);
		if (n) {
			if (strncmp(p, shown, n) || p[n] != '/') return false;
			p += n + 1;
		}
	} else if (!strncmp(p, "roms/", 5)) {
		p += 5;
		under = p;
	} else {
		return false;
	}
	slash = strchr(p, '/');
	if (!slash || slash == p || (size_t)(slash - p) >= sizeof folder) return false;
	snprintf(folder, sizeof folder, "%.*s", (int)(slash - p), p);
	{
		const system_cfg *s = games_system(folder);

		/* A port as a port alone, never as a plain file of the player's:
		 * the offer says it is a program */
		if (ports_system(s)) {
			char dir[LIB_PATH];

			return game && snprintf(dir, sizeof dir, "%s/%.*s", root, (int)(slash - under), under) < (int)sizeof dir &&
			       port_file_ok(dir, slash + 1, game);
		}
		return s && system_file_ok(s, slash + 1, game != NULL);
	}
}

static bool second_card_in(void)
{
	if (plat_card_slots() < 2) return false;
	card2_follow();
	return card2_now()->state == CARD2_MOUNTED;
}

/* share_recv_cfg's dest: where a system's games go on the card picked, as
 * File Transfer's page names the place. The System Card: the folder its
 * shelf reads. The Second Card: its games root there and the folder the
 * system's shelf reads on it (src/card2lib.h), the system's own name where
 * it has none yet. False for a folder no system of games has here. */
static bool recv_dest(const char *folder, int card, char *out, size_t n)
{
	const system_cfg *s = games_system(folder);

	/* No place for a folder that is no system of games here: the path is
	 * made of this handheld's own names, never of the sender's word */
	if (!s) return false;
	if (card == 1 && second_card_in()) {
		char shown[LIB_PATH];
		const char *f = card2_game_folder(s, 1, 0);

		card2_root_shown(card2_game_root(P_ROMS, 1), card2_mount_path(), shown, sizeof shown);
		if (shown[0]) return snprintf(out, n, "card2/%s/%s", shown, f) < (int)n;
		return snprintf(out, n, "card2/%s", f) < (int)n;
	}
	return snprintf(out, n, "roms/%s", s->folder) < (int)n;
}

static bool recv_free(int card, unsigned long long *bytes)
{
	struct statvfs v;

	if (statvfs(card == 1 && second_card_in() ? card2_mount_path() : P_ROMS, &v) != 0) return false;
	*bytes = (unsigned long long)v.f_bavail * (unsigned long long)v.f_frsize;
	return true;
}

/* A game is in: its shelf is read again on the home's next pass, as a file
 * File Transfer took behind the shelf puts its game there (share_shelf_due) */
static void recv_landed(const char *folder, const char *page_dir, const char *file)
{
	fprintf(stderr, "share: %s is in, at %s/%s\n", file, page_dir, folder);
	G.shelf_due = true;
}

/* A plain item is in (Files' Send to a Handheld): what shows its root is
 * read again as after File Transfer, the shelves for a game's or MP4's
 * file, the menu music's list for a song of its own. Received shows on no
 * shelf. */
static void recv_item_landed(const char *root, const char *page_dir, const char *name)
{
	fprintf(stderr, "share: %s is in, at %s\n", name[0] ? name : root, page_dir);
	if (!strcmp(root, "bgm")) bgm_rescan();
	else if (strcmp(root, "received") && strcmp(root, "saves")) G.shelf_due = true;
}

bool share_shelf_due(void)
{
	if (!G.shelf_due) return false;
	G.shelf_due = false;
	return true;
}

/* ---- the start and every pass -------------------------------------------- */

/* The clock src/share.c reads (CLOCK_MONOTONIC, in ms): share_recv_tick is
 * told the time on it, since it compares with times it took itself. The
 * launcher's own clock (plat_now_ms) starts elsewhere. */
static unsigned engine_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (unsigned)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000);
}

void share_start(app *a)
{
	share_recv_cfg cfg = {
		.roms = P_ROMS, .card = P_CARD, .shared = P_SHARED, .web = P_WEB,
		.dest = recv_dest, .free = recv_free, .landed = recv_landed, .item_landed = recv_item_landed,
		.place_ok = recv_place_ok,
	};

	G.a = a;
	G.sv.cur = -1;
	share_recv_init(&cfg);
}

/* A network this one is on, as Sync judges it (sync_tick): a Wi-Fi network
 * joined, or any other it has a way out on (a phone's tether, a wired link,
 * the Simulator's). Not a match's own network, which is the match's alone: the
 * shelf has one pass between a game and its match, and nothing takes games
 * there. `name` is the Wi-Fi network's, and empty on another. */
static bool on_network(char *name, size_t n)
{
	char ssid[WIFI_SSID_MAX] = "";

	if (n) name[0] = '\0';
	if (zn_own_radio()) return false;
	if (desk_net()) {
		snprintf(name, n, "%s", "Wi-Fi");
		return true;
	}
	if (menu_wifi(ssid, sizeof ssid) == WIFI_CONNECTED) {
		snprintf(name, n, "%s", ssid);
		return true;
	}
	return net_internet(NULL);
}

/* Its own network down, and the Wi-Fi it had back: a second or two
 * (hotspot_stop), said first by the caller */
static void own_stop(void)
{
	if (!G.hot) return;
	hotspot_stop();
	G.hot = G.own = G.hot_failed = false;
	G.code[0] = '\0';
}

/* The sender off the other one's own network, the saved ones back, and the
 * radio as a scan found it */
static void send_net_end(void)
{
	if (G.joined || G.looked) ownnet_join_end();
	G.joined = G.looked = false;
}

/* ---- the USB-C cable ------------------------------------------------------ */

/* One cable between the two handhelds is a third way beside a shared Wi-Fi
 * and the receiver's own network (src/sharecable.h): nothing to choose, each
 * end's port finds its job while Send's pages or Receive's page are open,
 * and for as long as games that began on it move. */
static sharecable g_cable;

static bool cable_can(void) { return !G.shot && sharecable_port_can(); }

/* Wanted while a page that uses it is open, and behind the shelf for as long
 * as games that began on it are offered or move: not past their end, which
 * waits for the home to say it and needs no cable */
static bool cable_want(void)
{
	if (G.shot) return false;
	if (G.cable_flow || G.recv_page) return true;
	if (G.way == WAY_CABLE && G.sv.stage != SS_IDLE && G.sv.stage < SS_DONE) return true;
	return G.recv_cable && share_recv_stage_now() < SR_DONE;
}

/* What Send To asks beside everyone on its network: the cable's other end
 * while it is up (a datagram to everyone does not leave on the cable), else
 * desk mode's stand-in */
static const char *look_also(void)
{
	return G.cable_other[0] ? G.cable_other : desk_net();
}

/* One pass of the cable, from share_tick: its end moved along, each change
 * said once in the log, and Send To told the other end's address as it
 * comes and goes. Games held halfway go on by themselves when it is back:
 * the engine asks the address it had, which a cable between the same two
 * ends gives again. */
static void cable_pass(void)
{
	static const char *const WORD[] = { "off", "waiting", "coming up", "up", "out" };
	char self[SHARECABLE_ADDR_MAX], other[SHARECABLE_ADDR_MAX];
	bool up;
	int st;

	if (!g_cable.ops) sharecable_use(&g_cable, &sharecable_port_ops);
	sharecable_tick(&g_cable, cable_want());
	st = (int)sharecable_now(&g_cable);
	up = sharecable_addrs(&g_cable, self, sizeof self, other, sizeof other);
	if (st != G.cable_st) {
		sharecable_end e = sharecable_end_now(&g_cable);

		G.cable_st = st;
		if (up)
			fprintf(stderr, "share: the cable is up: this one %s (it %s), the other one %s\n", self,
			        e == SHARECABLE_END_FED ? "is fed" : "gives the power", other);
		else
			fprintf(stderr, "share: the cable: %s%s\n", WORD[st],
			        st != SHARECABLE_COMING ? "" : e == SHARECABLE_END_FED ? ", as the end that is fed"
			        : ", as the end that gives the power");
	}
	if (up && sharecable_ups(&g_cable) == G.cable_ups && !strcmp(other, G.cable_other)) return;
	if (!up && !G.cable_other[0]) return;
	G.cable_ups = sharecable_ups(&g_cable);
	snprintf(G.cable_other, sizeof G.cable_other, "%s", up ? other : "");
	if (G.to_page) share_look(true, self_name(), look_also());
	/* The cable back with its ends the other way round gives each a new
	 * address: games that go over it go on to the new one from the byte
	 * kept (share_send_addr), and the end that takes them is told where its
	 * sender is now (share_recv_peer: its files need the share's token
	 * there, not the address) */
	if (up && G.way == WAY_CABLE && G.sv.stage != SS_IDLE && G.sv.stage < SS_DONE && strcmp(other, G.send_addr)) {
		fprintf(stderr, "share: the cable is back with the other one at %s, not %s: the games go there now\n",
		        other, G.send_addr);
		share_send_addr(other);
		snprintf(G.send_addr, sizeof G.send_addr, "%s", other);
	}
	if (up && G.recv_on_cable && share_recv_stage_now() > SR_LISTENING && strcmp(other, share_recv_addr())) {
		fprintf(stderr, "share: the cable is back with the one that sends at %s, not %s\n", other, share_recv_addr());
		share_recv_peer(other);
	}
}

/* The cable let go at once: a game starts, or the power goes */
static void cable_leave(void)
{
	G.cable_flow = G.recv_cable = G.recv_on_cable = false;
	if (g_cable.ops) sharecable_tick(&g_cable, false);
	G.cable_other[0] = '\0';
	if (G.cable_st != SHARECABLE_OFF) fprintf(stderr, "share: the cable: off\n");
	G.cable_st = SHARECABLE_OFF;
}

void share_end(void)
{
	own_stop();
	send_net_end();
	cable_leave();
}

bool share_busy(void)
{
	return !G.shot && (share_recv_serving() || G.sv.stage != SS_IDLE || G.hot);
}

/* Share Games has the radio for itself: its own network is up (or
 * starting), it is on another handheld's, or it scans for one. Developer
 * Mode's SSH over Wi-Fi and the handheld's name end meanwhile, as they do
 * on a match's network (zn_own_radio): that network's password
 * is four digits, which keeps a stranger's games out only as far as the yes
 * on the offer does - a transfer still needs Take Them, and the server
 * takes only what was taken - so nothing else of the handheld is on it. */
bool share_private_network(void)
{
	return G.hot || G.joined;
}

bool share_holds_radio(void)
{
	return share_private_network() || G.looked;
}

bool share_polls(void)
{
	return !G.shot && share_recv_serving();
}

static void progress_page(app *a, bool sender);
static bool offer_page(app *a);
static int recv_counts(int *games_in);
static int moving_pct(bool *sender, bool *held);
static bool rows_have_items(const share_row *rows, int n);
static void send_file_flow(app *a, const char *file, const char *app_name);

/* The bytes that are in of the rows that come: a game between two of its
 * files has a part in and none moving */
static unsigned long long rows_done(const share_row *rows, int n)
{
	unsigned long long done = 0;
	int i;

	for (i = 0; i < n; i++)
		if ((rows[i].kind == SG_NEW || rows[i].kind == SG_BIOS) && rows[i].state != SF_SKIPPED) done += rows[i].done;
	return done;
}

/* What the sender has sent by now, taken in. A game's files come one after
 * the other, each a connection of its own, and one step a drawn frame made
 * three frames of every small file: a port of 1,500 files took minutes. So
 * while files come and a page of Share Games' is up (the one that shows them
 * may have opened over the home), it goes on with the next one for a part of
 * the frame, and waits for it no longer than that. Over any other screen it
 * is one step a pass: a shelf that moves keeps its frame, and one that rests is
 * passed every few milliseconds (share_polls). */
#define TAKE_IN_MS 6
static void take_in(bool moving)
{
	unsigned from = engine_ms();

	for (;;) {
		struct pollfd next = { .fd = httpd_fd(), .events = POLLIN };
		bool did = hare_poll() != 0;

		if (!moving || !G.pages || engine_ms() - from >= TAKE_IN_MS) return;
		if (!did && (next.fd < 0 || poll(&next, 1, 1) < 0)) return;
	}
}

void share_tick(app *a, bool home)
{
	unsigned now = plat_now_ms();
	share_recv_stage rs;

	if (G.shot) return;
	G.radio = plat_has_wifi();
	G.network = on_network(G.ssid, sizeof G.ssid) || G.own;
	/* Its own network: the start moved along, and hostapd going noticed */
	if (G.hot) {
		hotspot_state hs = hotspot_poll();

		if (hs == HOTSPOT_UP) G.own = true;
		else if (hs == HOTSPOT_FAILED) {
			G.own = false;
			G.hot_failed = true;
		}
	}
	share_send_now(&G.sv);
	cable_pass();
	/* It listens while the home shows on a network, and on Receive's page;
	 * on the USB-C cable only on Receive's page, as on its own network;
	 * never while File Transfer has the server (one server a process), nor
	 * while this one sends. The second card's place is the server's to make
	 * as it starts for an offer (hare_start reads hare_set_card2 and lays
	 * File Transfer's roots again, card2 among them; hare_stop forgets it),
	 * so the server is told on every pass that waits for one, as File
	 * Transfer's open tells it: a path under card2 has no root otherwise.
	 * The roots share_recv_init laid at the start are the system card's. */
	rs = share_recv_stage_now();
	if (rs <= SR_LISTENING && !g_xs.on)
		hare_set_card2(plat_card_slots() > 1 ? plat_slot2_name() : NULL, NULL);
	share_recv_listen((((home || G.recv_page) && G.network) || (G.recv_page && G.cable_other[0])) && !g_xs.on &&
	                  G.sv.stage == SS_IDLE, self_name());
	/* The engine's own clock, which it reads itself between passes */
	share_recv_tick(engine_ms());
	if (share_recv_serving()) take_in(recv_moving(share_recv_stage_now()));
	rs = share_recv_stage_now();
	/* An offer that comes in with the cable up holds the cable until its
	 * session ends, the page open or not */
	if (rs > SR_LISTENING && !G.recv_began) {
		G.recv_cable = G.cable_other[0] != '\0';
		/* Over it when it came from the cable's other end (share_recv_addr) */
		G.recv_on_cable = G.recv_cable && !strcmp(share_recv_addr(), G.cable_other);
		if (G.recv_cable)
			fprintf(stderr, "share: an offer with the cable up%s: the cable is held until it ends\n",
			        G.recv_on_cable ? ", over it" : "");
	}
	G.recv_began = rs > SR_LISTENING;
	if (!G.recv_began) G.recv_cable = G.recv_on_cable = false;

	/* The receiving end's speed, from what came in two seconds and more;
	 * and where it goes on from after the other one was out of reach */
	if (recv_moving(rs)) {
		share_row rows[ALL_ROWS];
		unsigned long long take = 0, done;
		int n = share_recv_rows(NULL, 0, rows, ALL_ROWS, &take, NULL), i;

		done = rows_done(rows, n);
		if (!G.rate_at || done < G.rate_done) {
			G.rate_at = now ? now : 1;
			G.rate_done = done;
		} else if (now - G.rate_at >= 2000u) {
			G.recv_rate = (unsigned)((done - G.rate_done) * 1000ull / (now - G.rate_at));
			G.rate_at = now;
			G.rate_done = done;
		}
		G.recv_done = done;
		if (G.recv_held && rs == SR_MOVING) {
			for (i = 0; i < n; i++) if (rows[i].state == SF_MOVING) G.note_from = rows[i].done;
			G.note_until = now + SHARE_NOTE_MS;
		}
		G.recv_held = rs == SR_HELD;
	} else {
		G.rate_at = 0;
		G.recv_rate = 0;
		G.recv_held = false;
	}
	if (send_moving(G.sv.stage)) {
		if (G.send_held && G.sv.stage == SS_MOVING) {
			G.note_from = G.sv.cur >= 0 ? G.sv.rows[G.sv.cur].done : 0;
			G.note_until = now + SHARE_NOTE_MS;
		}
		G.send_held = G.sv.stage == SS_HELD;
	} else {
		G.send_held = false;
	}
	/* Auto Off waits while games move, as it waits for File Transfer's
	 * files (src/taskhold.h), and while this one asks another: said each
	 * pass it holds. Not for an offer that waits for its answer here:
	 * another handheld asking does not keep this one on. */
	if (recv_moving(rs) || send_moving(G.sv.stage) || G.sv.stage == SS_ASKING)
		task_note(TASK_TRANSFER, now);
	/* The top bar's mark and MENU's row follow how far they are */
	{
		static int shown = -1;
		bool sender = false, held = false;
		int pct = moving_pct(&sender, &held);

		if (pct != shown) {
			shown = pct;
			redraw_now();
		}
	}

	/* A session at its end that no page shows and that does not go on
	 * behind the shelf: closed, its server with it */
	if (rs <= SR_LISTENING) G.recv_own_end = G.recv_cancelled = false;
	/* Games that came behind the shelf, at their end: what the home will
	 * say of it is kept now, on whichever pass sees it first */
	if (rs == SR_DONE && G.recv_bg && !G.recv_ended) {
		static share_row rows[ALL_ROWS];
		int n;

		G.recv_ended = true;
		recv_counts(&G.recv_end_in);
		n = share_recv_rows(G.recv_end_from, sizeof G.recv_end_from, rows, ALL_ROWS, NULL, NULL);
		G.recv_end_items = rows_have_items(rows, n);
	}
	if (rs == SR_DONE && !G.pages && !G.recv_own_end && (!G.recv_bg || G.recv_ended)) {
		share_recv_close();
		rs = share_recv_stage_now();
	}
	if (!home || G.pages) return;
	/* On the home itself: another handheld's offer asked, and what moved
	 * behind the shelf said as it ends */
	/* --share-send, --share-send-app: the paths a file lists, sent from the
	 * home once */
	if (G.send_file) {
		const char *file = G.send_file, *app_name = G.send_file_app;
		bool shelf = g_ctl_shelf_pass;

		G.send_file = NULL;
		g_ctl_shelf_pass = false;
		send_file_flow(a, file, app_name);
		g_ctl_shelf_pass = shelf;
		return;
	}
	if (rs == SR_ASKING) {
		/* Its pages' passes are a screen's, not the shelf's: nothing else
		 * the home opens by itself (Sync's ask) comes over them */
		bool shelf = g_ctl_shelf_pass;

		g_ctl_shelf_pass = false;
		offer_page(a);
		g_ctl_shelf_pass = shelf;
		return;
	}
	/* A Cancel Now the sender is still to hear of keeps the network this one
	 * made until it has, or is out of reach: the engine says when */
	if (G.recv_bg && !recv_moving(rs) && !(G.hot && G.recv_cancelled)) {
		char line[160];
		int in = G.recv_ended ? G.recv_end_in : 0;

		G.recv_bg = G.recv_ended = false;
		if (G.hot) {
			/* The network it made ends now, and the session on it */
			if (share_recv_serving()) share_recv_close();
			wait_toast(a, TOASTART_WIFI_3, T(S_LINK_STOPPING_WAIT));
			own_stop();
		}
		if (in > 0) {
			snprintf(line, sizeof line, TN(G.recv_end_items ? S_SHARE_ITEMS_FROM : S_SHARE_GAMES_FROM, in), in,
			         G.recv_end_from);
			uisound_play(DS_SOUND_REWARD);
			hometoast_say(TOASTART_HANDHELD, TOAST_DONE, line, true);
			redraw_now();
		}
	}
	if (G.send_bg && G.sv.stage >= SS_DONE) {
		char line[160];
		bool sent = G.sv.stage == SS_DONE;

		G.send_bg = false;
		snprintf(line, sizeof line, T(S_SHARE_SENT_TO), G.sv.to);
		share_send_forget();
		share_send_now(&G.sv);
		send_net_end();
		if (sent) {
			uisound_play(DS_SOUND_REWARD);
			hometoast_say(TOASTART_HANDHELD, TOAST_DONE, line, true);
			redraw_now();
		}
	}
}

/* ---- MENU's row ---------------------------------------------------------- */

static char g_value[64];

/* `done` of `total` in percent, 0 to 100, whatever sizes the other one
 * names (no product of two of its numbers) */
static int pct_of(unsigned long long done, unsigned long long total)
{
	unsigned long long one = total / 100;

	if (!total) return 0;
	if (done >= total) return 100;
	return one ? (int)(done / one > 100 ? 100 : done / one) : (int)(done * 100 / total);
}

/* How far the games moving are, 0 to 100; -1 when none move */
static int moving_pct(bool *sender, bool *held)
{
	share_recv_stage rs = G.shot ? SR_OFF : share_recv_stage_now();

	if (send_moving(G.sv.stage)) {
		*sender = true;
		*held = G.sv.stage == SS_HELD;
		return pct_of(G.sv.done, G.sv.total);
	}
	if (recv_moving(rs)) {
		unsigned long long take = 0;

		share_recv_rows(NULL, 0, NULL, 0, &take, NULL);
		*sender = false;
		*held = rs == SR_HELD;
		return pct_of(G.recv_done, take);
	}
	return -1;
}

bool share_row_live(void)
{
	return G.radio || G.network || desk_net() != NULL || cable_can();
}

const char *share_row_value(void)
{
	bool sender = false, held = false;
	int pct;

	if (G.shot && !strncmp(G.shot, "value-", 6)) {
		const char *k = G.shot + 6;

		if (!strcmp(k, "waiting")) return T(S_SHARE_VALUE_WAITING);
		if (!strcmp(k, "needs-wifi") || !strcmp(k, "none")) return NULL;
		snprintf(g_value, sizeof g_value, T(!strcmp(k, "sending") ? S_SHARE_VALUE_SENDING : S_SHARE_VALUE_RECEIVING), 41);
		return g_value;
	}
	pct = moving_pct(&sender, &held);
	if (pct < 0) return NULL;
	if (held) return T(S_SHARE_VALUE_WAITING);
	snprintf(g_value, sizeof g_value, T(sender ? S_SHARE_VALUE_SENDING : S_SHARE_VALUE_RECEIVING), pct);
	return g_value;
}

const char *share_tile_value(void)
{
	bool sender = false, held = false;

	if (G.shot && !strcmp(G.shot, "value-sending")) return T(S_XFER_ROW_SENDING);
	if (G.shot && !strcmp(G.shot, "value-receiving")) return T(S_XFER_ROW_RECEIVING);
	if (G.shot) return share_row_value();
	if (moving_pct(&sender, &held) < 0) return NULL;
	return T(held ? S_SHARE_VALUE_WAITING : sender ? S_XFER_ROW_SENDING : S_XFER_ROW_RECEIVING);
}

void share_mark(status_marks *m)
{
	bool sender = false, held = false;
	int pct = moving_pct(&sender, &held);

	if (pct < 0 || G.pages) return;
	m->xfer = true;
	m->xfer_moving = !held;
	m->xfer_pct = pct > 100 ? 100 : pct;
}

/* ---- the pages' helpers --------------------------------------------------- */

typedef enum { PK_NONE, PK_A, PK_B, PK_UP, PK_DOWN, PK_LEFT, PK_RIGHT, PK_START, PK_X, PK_GONE } page_key;

/* One pass of a page's input: what was pressed; MENU, POWER and the idle
 * timer close it (PK_GONE). X comes where the page has something for it
 * (`has_x`: Send To's Details); elsewhere it says no, and Y on every page: no
 * press is silent (DESIGN.md 1). */
static page_key page_input_guarded(app *a, usbpower_guard *guard, bool has_x)
{
	plat_input_poll(&a->in);
	/* A question that came by itself: a button down as it appeared, or
	 * pressed in its first half second, is not its answer (ask_settle) */
	if (guard) ask_settle(a, guard);
	ui_sounds_follow();
	levels_keys(&a->in, BOOST_HIDE);
	if (a->in.quit_requested) { a->running = false; return PK_GONE; }
	if ((menu_leaving(a) && menu_closing()) || want_quit) return PK_GONE;
	if (a->in.pressed[IN_POWER] || idle_due(a)) {
		share_end();
		power_off(a);
		return PK_GONE;
	}
	if (a->in.pressed[IN_ACCEPT]) return PK_A;
	if (a->in.pressed[IN_BACK]) return PK_B;
	if (a->in.pressed[IN_START]) return PK_START;
	if (a->in.pressed[IN_X] && has_x) return PK_X;
	if (a->in.pressed[IN_X] || a->in.pressed[IN_Y]) uisound_play(DS_SOUND_DENY);
	if (in_repeat(&a->in, IN_UP)) return PK_UP;
	if (in_repeat(&a->in, IN_DOWN)) return PK_DOWN;
	if (in_repeat(&a->in, IN_LEFT)) return PK_LEFT;
	if (in_repeat(&a->in, IN_RIGHT)) return PK_RIGHT;
	return PK_NONE;
}

static page_key page_input(app *a)
{
	return page_input_guarded(a, NULL, false);
}

static void page_flush(app *a)
{
	plat_input_flush();
	memset(&a->in, 0, sizeof a->in);
}

static const char *legend1(const char *key, str_id word)
{
	key_hint h[1] = { { key, T(word) } };

	return keyhints_legend(h, 1);
}

/* A page of two handhelds that meet (src/linkpanel.h): a large line, the
 * lines under it, three dots while it waits, a code, and the key legend */
typedef struct {
	const char *big, *lines[LINKPANEL_LINES], *code, *legend;
	bool dots;
} lp_view;

static void lp_draw(app *a, const char *heading, const lp_view *v, float k, bool present)
{
	menu_row rows[LINKPANEL_ROWS];
	int n = 0, i;

	rows[n++] = (menu_row){ v->big, NULL, false };
	for (i = 0; i < LINKPANEL_LINES; i++) rows[n++] = (menu_row){ v->lines[i], NULL, false };
	rows[n++] = (menu_row){ v->dots ? "..." : NULL, NULL, false };
	rows[n++] = (menu_row){ v->code, NULL, false };
	rows[n++] = MENU_NOTE(v->legend ? v->legend : "");
	tick_tint(a);
	draw_shelf(a);
	ui_scrim_k(a->r, 0, k);
	panel_show(a, PANEL_LINK, heading, rows, n, 0, 0, a->tint, NULL, false, 0, NULL);
	if (!present) return;
	plat_draw_osd(a->r);
	plat_present();
}

/* One frame of a page before something that blocks: its own network's
 * stop, which brings the Wi-Fi back */
static void wifi_back_shown(app *a, const char *heading)
{
	lp_view v = { 0 };

	v.big = T(S_LINK_STOPPING);
	v.dots = true;
	lp_draw(a, heading, &v, 1.0f, true);
}

static void say(toastart_id art, toast_tone tone, const char *text)
{
	uisound_play(DS_SOUND_DENY);
	hometoast_sentences(art, tone, text, true);
}

/* What the other handheld answered, or that it did not */
static void said_by(toast_tone tone, const char *name, str_id what)
{
	hometoast_about(TOASTART_HANDHELD, tone, name, T(what), true);
}

static bool rows_have_items(const share_row *rows, int n);

/* "Games are moving already", or files where what moves is plain files and
 * folders: said when something of Share Games' is asked for meanwhile */
const char *share_busy_text(void)
{
	static share_row rows[ALL_ROWS];
	bool items = G.send_items && G.sv.stage != SS_IDLE;

	if (G.shot) return T(!strcmp(G.shot, "busy-items") ? S_SHARE_BUSY_SHARE_ITEMS : S_SHARE_BUSY_SHARE);
	if (G.sv.stage == SS_IDLE && share_recv_stage_now() > SR_LISTENING)
		items = rows_have_items(rows, share_recv_rows(NULL, 0, rows, ALL_ROWS, NULL, NULL));
	return T(items ? S_SHARE_BUSY_SHARE_ITEMS : S_SHARE_BUSY_SHARE);
}

/* "3 games · 1.2 GB", or "3 items" where they are plain files and folders */
static void games_size(int n, unsigned long long bytes, bool items, char *out, size_t on)
{
	char sz[24];

	bytes_text(bytes, sz, sizeof sz);
	snprintf(out, on, TN(items ? S_SHARE_ITEMS_SIZE : S_SHARE_GAMES_SIZE, n), n, sz);
}

/* A row that is a plain file or folder, no game's and no BIOS file's: the
 * engine gives those no folder (src/share.h) */
static bool row_is_item(const share_row *r) { return !r->folder[0]; }

static bool rows_have_items(const share_row *rows, int n)
{
	int i;

	for (i = 0; i < n; i++) if (row_is_item(&rows[i])) return true;
	return false;
}

/* Where a row lands, as a person reads its place (share_row's `place`, a
 * File Transfer page path of a folder): the root by its name on the page
 * and the folders under it, "ROMs / Game Boy Advance"; Received by the
 * folder's own name */
static void place_text(const char *place, char *out, size_t on)
{
	const char *slash = strchr(place, '/'), *label = NULL;
	char root[16];
	size_t o;
	int i;

	snprintf(root, sizeof root, "%.*s", slash ? (int)(slash - place) : (int)strlen(place), place);
	for (i = 0; i < xfer_root_count() && !label; i++)
		if (!strcmp(xfer_root_at(i)->name, root)) label = xfer_root_at(i)->label;
	if (!label) label = !strcmp(root, "received") ? "Received" : root;
	o = (size_t)snprintf(out, on, "%s", label);
	while (slash && slash[1] && o + 4 < on) {
		const char *next = strchr(slash + 1, '/');
		int len = next ? (int)(next - slash - 1) : (int)strlen(slash + 1);

		if (!text_addf(out, on, &o, " / %.*s", len, slash + 1)) break;
		slash = next;
	}
}

/* ---- the games' rows, on the offer and on the page while they move --------- */

/* The way as a word, `other` the other handheld's name: its network's on the
 * one that joined it */
static void way_text(share_way way, const char *other, char *out, size_t n)
{
	if (way == WAY_THEIRS) snprintf(out, n, T(S_SHARE_WAY_THEIRS), other);
	else snprintf(out, n, "%s", T(way == WAY_OWN ? S_SHARE_WAY_OWN : way == WAY_CABLE ? S_SHARE_WAY_CABLE
	                              : S_SHARE_WAY_WIFI));
}

static ui_glyph way_mark(share_way way)
{
	return way == WAY_CABLE ? UI_GLYPH_USB : UI_GLYPH_WIFI;
}

/* The other handheld, or this one, has it already, the same or another copy:
 * nothing of it moves, and it is counted in the quiet line, never a row */
static bool row_here(const share_row *r)
{
	return r->kind == SG_SAME || r->kind == SG_OTHER;
}

/* A row for what moves, and for what does not with a reason the player can
 * act on (No room, Not taken here, Stayed). A BIOS file the other one has is
 * neither a row nor counted. */
static bool row_shown(const share_row *r)
{
	return !row_here(r) && !(r->kind == SG_BIOS && r->state == SF_SKIPPED);
}

typedef struct {
	char name[SHARE_TITLE_MAX + 32], value[64];
} row_words;

/* `r` as a page's row: its system's art, its name, and at the right its size,
 * how far it is in, or why it does not move. A BIOS file goes by its system,
 * never by its file's name; a plain file or folder has no system and no art. */
static void row_build(const share_row *r, bool held, row_words *w, ds_page_row *out)
{
	const system_cfg *s = row_is_item(r) ? NULL : sys_of_folder(r->folder);
	const bool stays = r->kind == SG_NO_ROOM || r->kind == SG_REFUSED || r->state == SF_LEFT;

	if (r->kind == SG_BIOS) snprintf(w->name, sizeof w->name, T(S_SHARE_BIOS_OF), s ? s->name : r->folder);
	else snprintf(w->name, sizeof w->name, "%s", r->title);
	if (r->kind == SG_REFUSED) snprintf(w->value, sizeof w->value, "%s", T(S_SHARE_NOT_TAKEN));
	else if (r->kind == SG_NO_ROOM) snprintf(w->value, sizeof w->value, "%s", T(S_SHARE_NO_ROOM));
	else if (r->state == SF_LEFT) snprintf(w->value, sizeof w->value, "%s", T(S_SHARE_STAYED));
	else if (r->kind == SG_CHECKING) snprintf(w->value, sizeof w->value, "%s", T(S_SHARE_CHECKING));
	else bytes_text(r->state == SF_MOVING ? r->done : r->bytes, w->value, sizeof w->value);
	*out = (ds_page_row){
		.name = w->name, .value = w->value, .art = s ? home_art_key(s->tag) : NULL, .art_room = !row_is_item(r),
		.tick = r->state == SF_IN, .bar = -1, .warn = held, .dead = stays,
	};
	if (r->state == SF_MOVING && r->bytes)
		out->bar = (int)(DS_PAGE_ROW_BAR * (r->done > r->bytes ? r->bytes : r->done) / r->bytes);
}

/* The quiet line under the rows: how many more there are past the window,
 * and how many are on the other card already */
static void quiet_text(int hidden, int here, bool sender, char *out, size_t n)
{
	char more[64] = "", others[128] = "";

	if (hidden > 0) snprintf(more, sizeof more, TN(S_SHARE_AND_MORE, hidden), hidden);
	if (here > 0) snprintf(others, sizeof others, TN(sender ? S_SHARE_ALREADY_THERE_N : S_SHARE_ALREADY_HERE_N, here), here);
	snprintf(out, n, "%s%s%s", more, more[0] && others[0] ? " \xc2\xb7 " : "", others);
}

/* ---- the page while games move (both ends) -------------------------------- */

typedef enum { PG_MOVING, PG_HELD, PG_DONE, PG_STOPPED } prog_stage;

typedef struct {
	bool sender;
	prog_stage stage;
	char other[SHARE_NAME_MAX];
	share_row rows[ALL_ROWS];
	int nrows, cur;                    /* the row moving, -1 none */
	unsigned long long total, done;
	unsigned rate;
	share_way way;
	bool there;                        /* stopped, and not from here: the other one stopped it */
	bool items;                        /* plain files and folders among them: "items", not games */
	bool note;                         /* "Going on from" */
	unsigned long long note_from;
} prog_view;

/* The receiving end's rows as its page shows them: the games and the BIOS
 * files that come, those it has left out; how many games are in */
static int recv_counts(int *games_in)
{
	share_row rows[ALL_ROWS];
	int n = share_recv_rows(NULL, 0, rows, ALL_ROWS, NULL, NULL), i, in = 0, went = 0;

	for (i = 0; i < n; i++) {
		if (rows[i].kind != SG_NEW) continue;
		went++;
		if (rows[i].state == SF_IN) in++;
	}
	if (games_in) *games_in = in;
	return went;
}

static void prog_now(prog_view *v, bool sender)
{
	unsigned now = plat_now_ms();
	int i;

	memset(v, 0, sizeof *v);
	v->sender = sender;
	v->cur = -1;
	v->way = G.way;
	if (sender) {
		const share_send_view *s = &G.sv;

		snprintf(v->other, sizeof v->other, "%s", s->to);
		v->nrows = s->nrows < ALL_ROWS ? s->nrows : ALL_ROWS;
		memcpy(v->rows, s->rows, (size_t)v->nrows * sizeof v->rows[0]);
		v->cur = s->cur;
		v->total = s->total;
		v->done = s->done;
		v->rate = s->rate;
		v->stage = s->stage == SS_DONE ? PG_DONE : s->stage == SS_HELD ? PG_HELD
		         : s->stage >= SS_STOPPED ? PG_STOPPED : PG_MOVING;
		/* Stopped with no stop asked here: Stop After This Game or Cancel
		 * Now on the other one */
		v->there = s->stage == SS_STOPPED && !G.send_stop_here;
		v->items = G.send_items;
	} else {
		share_recv_stage rs = share_recv_stage_now();
		unsigned long long take = 0;

		v->nrows = share_recv_rows(v->other, sizeof v->other, v->rows, ALL_ROWS, &take, NULL);
		v->total = take;
		v->rate = G.recv_rate;
		for (i = 0; i < v->nrows; i++) if (v->rows[i].state == SF_MOVING) v->cur = i;
		/* What is in, of these rows: the pass's own sum (G.recv_done) is of
		 * the last pass that moved, short of what came after it at the end */
		v->done = rows_done(v->rows, v->nrows);
		v->stage = rs == SR_HELD ? PG_HELD : rs == SR_MOVING ? PG_MOVING : PG_DONE;
		v->way = G.recv_on_cable ? WAY_CABLE : G.own ? WAY_OWN : WAY_WIFI;
		v->items = rows_have_items(v->rows, v->nrows);
	}
	v->note = G.note_until && (int)(G.note_until - now) > 0 && v->stage == PG_MOVING;
	v->note_from = G.note_from;
}

/* The games that go (not the BIOS files, not the ones the other has), and
 * of them the ones in */
static int prog_games(const prog_view *v, int *in)
{
	int i, n = 0, k = 0;

	for (i = 0; i < v->nrows; i++) {
		if (v->rows[i].kind != SG_NEW) continue;
		n++;
		if (v->rows[i].state == SF_IN) k++;
	}
	*in = k;
	return n;
}

static void rate_text(unsigned rate, char *out, size_t n)
{
	char num[16];

	snprintf(num, sizeof num, "%u.%u", rate / 1000000u, rate % 1000000u / 100000u);
	snprintf(out, n, T(S_SHARE_RATE), num);
}

/* The page's heading: who it goes to or comes from, and at the end what
 * came of it */
static void prog_heading(const prog_view *v, char *out, size_t n)
{
	int in = 0, games = prog_games(v, &in);

	if (v->stage < PG_DONE) snprintf(out, n, T(v->sender ? S_SHARE_SENDING_TO : S_SHARE_FROM), v->other);
	else if (v->sender && v->stage == PG_DONE) snprintf(out, n, T(S_SHARE_SENT_TO), v->other);
	else if (v->sender && v->there) snprintf(out, n, T(S_SHARE_STOPPED_ON), v->other);
	else if (v->sender) snprintf(out, n, T(S_SHARE_STOPPED), in, games);
	else if (in) snprintf(out, n, TN(v->items ? S_SHARE_ITEMS_IN : S_SHARE_GAMES_IN, in), in);
	else snprintf(out, n, "%s", T(S_SHARE_NOTHING_CAME));
}

/* The window's first row, of `n` shown: the row before `at`, the one that
 * moves, first in it, so what is in goes by and what comes is in sight; at
 * the end the last ones */
static int prog_first(int n, int at)
{
	int from = at < 0 ? n - PROG_ROWS : at - 1;

	if (from > n - PROG_ROWS) from = n - PROG_ROWS;
	return from < 0 ? 0 : from;
}

/* The page, on the ground with Zyper beside its heading (src/ds/page.h):
 * the heading and what is under it; while they move, how much is in of how
 * much and the speed over a bar for them all; a row for each game that
 * moves, the window following the one on its way; the quiet line for the
 * rest; a line over the keys and B's hint */
static void prog_draw(app *a, const prog_view *v, unsigned now)
{
	const ds_theme *t = theme();
	ds_page_frame pf = page_top(a, v->stage == PG_DONE ? 1.0f : 0.0f);
	const bool end = v->stage >= PG_DONE, held = v->stage == PG_HELD;
	char head[160], sub[200], line[240], sz[24], way[96], quiet[200];
	int shown[ALL_ROWS], ns = 0, at = -1, here = 0, from, i, in = 0, y = pf.body.y;
	ui_glyph mark = UI_GLYPH_COUNT;

	for (i = 0; i < v->nrows; i++) {
		if (row_here(&v->rows[i])) here++;
		if (!row_shown(&v->rows[i])) continue;
		/* The one on its way, or the next one between two of them */
		if (i == v->cur || (at < 0 && v->cur < 0 && !end && v->rows[i].state == SF_WAIT)) at = ns;
		shown[ns++] = i;
	}
	bytes_text(v->done, sz, sizeof sz);
	way_text(v->way, v->other, way, sizeof way);
	prog_games(v, &in);
	prog_heading(v, head, sizeof head);
	if (end) {
		mark = UI_GLYPH_CHECK;
		if (v->stage == PG_STOPPED) snprintf(sub, sizeof sub, T(S_SHARE_REST_STAYED), sz);
		else if (in) games_size(in, v->done, v->items, sub, sizeof sub);
		else snprintf(sub, sizeof sub, "%s", sz);
	} else if (held) {
		mark = UI_GLYPH_CLOCK;
		snprintf(sub, sizeof sub, T(S_SHARE_WAITING_FOR), v->other);
	} else {
		unsigned long long rest = v->total > v->done ? v->total - v->done : 0;

		mark = way_mark(v->way);
		if (v->rate) {
			unsigned long long secs = rest / v->rate;
			int mins = (int)((secs + 30) / 60);

			/* The time left, then the way, one line of the language's own */
			if (secs < 50) snprintf(sub, sizeof sub, T(S_SHARE_TIME_LESS), way);
			else snprintf(sub, sizeof sub, TN(S_SHARE_TIME_MIN, mins < 1 ? 1 : mins), mins < 1 ? 1 : mins, way);
		} else {
			snprintf(sub, sizeof sub, "%s", way);
		}
	}
	ds_page_head(a->r, &pf, DS_HEAD_SUB, head, sub, mark, now);

	/* How much is in of how much, and the speed, over a bar for them all */
	if (!end) {
		const unsigned long long done = v->done > v->total ? v->total : v->done;
		const SDL_Rect track = { pf.x0 + DS_GRID_GAP, y + DS_LINE_MENU, pf.x1 - pf.x0 - 2 * DS_GRID_GAP, DS_FOCUS_BAR_H * 2 };
		TTF_Font *fm = ui_font(UI_F_MENU), *fs = ui_font(UI_F_META);
		char all[24], sum[64], rate[48];

		bytes_text(v->total, all, sizeof all);
		snprintf(sum, sizeof sum, T(S_SHARE_OF), sz, all);
		ui_text(a->r, fm, sum, track.x, ui_cap_y(fm, y + DS_LINE_MENU / 2), -1, UI_TEXT);
		if (v->rate && !held) {
			rate_text(v->rate, rate, sizeof rate);
			ui_text(a->r, fs, rate, track.x + track.w, ui_cap_y(fs, y + DS_LINE_MENU / 2), 1, UI_TEXT_SOFT);
		}
		ds_bar_in(a->r, &track, v->total ? (int)((unsigned long long)track.w * done / v->total) : 0,
		          ui_col(t->track, 255), ui_col(held ? t->warning : t->accent_ink, 255));
		y = track.y + track.h + DS_RELATED;
	}

	/* The rows, and the quiet line under them */
	from = prog_first(ns, at);
	for (i = from; i < ns && i < from + PROG_ROWS; i++, y += DS_PAGE_ROW) {
		row_words w;
		ds_page_row row;

		row_build(&v->rows[shown[i]], held, &w, &row);
		ds_page_row_draw(a->r, &pf, &row, y);
	}
	quiet_text(ns - i, here, v->sender, quiet, sizeof quiet);
	ds_page_quiet(a->r, &pf, quiet, UI_GLYPH_COUNT, NULL, y + DS_LINE_META / 2);

	/* The line over the keys */
	line[0] = '\0';
	if (v->note) {
		bytes_text(v->note_from, sz, sizeof sz);
		snprintf(line, sizeof line, T(S_SHARE_GOING_ON), sz);
	} else if (held) {
		snprintf(line, sizeof line, "%s", T(v->sender ? S_SHARE_HELD_SENDER : S_SHARE_HELD_RECEIVER));
	} else if (end && in) {
		/* Games are on their shelves; plain items are on the card, where
		 * each one's place is */
		if (v->sender) snprintf(line, sizeof line, "%s", T(in == 1 ? S_SHARE_STAY_HERE_ONE : v->items
		                                                   ? S_SHARE_STAY_HERE_ITEMS : S_SHARE_STAY_HERE));
		else if (v->items) snprintf(line, sizeof line, "%s", T(in == 1 ? S_SHARE_ITEM_HERE_ONE : S_SHARE_ITEMS_HERE));
		else snprintf(line, sizeof line, "%s", T(in == 1 ? S_SHARE_ON_SHELF_ONE : S_SHARE_ON_SHELVES));
	}
	if (line[0]) {
		ds_line_item it = { UI_GLYPH_COUNT, line, held ? DS_TONE_WARN : DS_TONE_INFO };

		ds_page_line(a->r, &pf, &it, 1);
	}
	{
		const char *K[1] = { "B" }, *W[1] = { T(S_KEYHINT_CLOSE) };

		ds_page_foot(a->r, &pf, K, W, 1, DS_PAGE_FOOT_GAP, DS_PAGE_FOOT_GAP_TIGHT);
	}
}

static prog_view g_prog;

static void prog_base(app *a, void *ctx)
{
	prog_draw(a, ctx, anim_now());
}

/* ---- B while games move, and a game's start (DESIGN.md 11.23) ------------ */

typedef struct {
	str_id name, says;
	ui_glyph mark;
} still_tile;

/* The question in tiles while games move: over the shelf, or over the page
 * that is up (g_base_page). The games keep moving all the while. Returns
 * the tile chosen, -1 for B (the first, which loses nothing), -2 when the
 * games ended while it was up and it has nothing left to ask about. */
static int still_show(app *a, const still_tile *tiles, int n, int sel, bool sender, bool items, const char *game,
                      str_id b_word)
{
	menu_row rows[7];
	int marks[4], i;
	char sub[SHARE_TITLE_MAX + 64];
	str_id says = tiles[sel].says;

	for (i = 0; i < n; i++) {
		str_id name = tiles[i].name;

		/* Plain files and folders: "This One" where a game's tile says
		 * "This Game", and File Transfer's own words for files */
		if (items && name == S_SHARE_TILE_STOP_AFTER) name = S_SHARE_TILE_STOP_AFTER_ITEM;
		if (items && name == S_SHARE_TILE_PLAY_AFTER) name = S_SHARE_TILE_PLAY_AFTER_ITEM;
		rows[i] = (menu_row){ T(name), NULL, true };
		marks[i] = tiles[i].mark;
	}
	if (items && says == S_SHARE_NOT_NOW_SAYS) says = S_XFER_NOT_NOW_SAYS;
	snprintf(sub, sizeof sub, T(sender ? S_SHARE_SENDING_GAME : S_SHARE_RECEIVING_GAME), game);
	rows[n] = MENU_NOTE(game[0] ? sub : NULL);
	rows[n + 1] = MENU_NOTE(T(says));
	rows[n + 2] = MENU_NOTE(tiles_hints(T(b_word)));
	tiles_show(a, PANEL_TILES, T(items ? S_XFER_STILL_MOVING : S_SHARE_STILL_MOVING), rows, n + 3, marks, n, sel);
	return 0;
}

static bool anything_moving(bool *sender, bool *items, char *game, size_t gn)
{
	share_recv_stage rs = share_recv_stage_now();

	game[0] = '\0';
	*items = false;
	if (send_moving(G.sv.stage)) {
		*sender = true;
		*items = G.send_items;
		if (G.sv.cur >= 0 && G.sv.cur < G.sv.nrows) snprintf(game, gn, "%s", G.sv.rows[G.sv.cur].title);
		return true;
	}
	if (recv_moving(rs)) {
		share_row rows[ALL_ROWS];
		int n = share_recv_rows(NULL, 0, rows, ALL_ROWS, NULL, NULL), i;

		*sender = false;
		*items = rows_have_items(rows, n);
		for (i = 0; i < n; i++) if (rows[i].state == SF_MOVING) snprintf(game, gn, "%s", rows[i].title);
		return true;
	}
	return false;
}

static int still_ask(app *a, const still_tile *tiles, int n, str_id b_word)
{
	int sel = 0, choice = -3, lv;
	float k;

	page_flush(a);
	lv = panel_open();
	while (choice == -3) {
		char game[SHARE_TITLE_MAX];
		bool sender = false, items = false;
		page_key pk = page_input(a);

		if (pk == PK_GONE) { choice = -1; break; }
		tick_theme(a);
		if (!anything_moving(&sender, &items, game, sizeof game)) { choice = -2; break; }
		if (pk == PK_B) { uisound_play(DS_SOUND_BACK); choice = -1; break; }
		if (pk == PK_LEFT || pk == PK_RIGHT) {
			moved_sound(a, pk == PK_LEFT ? IN_LEFT : IN_RIGHT);
			sel = (sel + (pk == PK_LEFT ? -1 : 1) + n) % n;
		}
		if (pk == PK_A) { uisound_play(DS_SOUND_ACCEPT); choice = sel; break; }
		if (!panel_frame(a, lv, &k)) continue;
		tick_tint(a);
		if (g_base_page) {
			g_base_page(a, g_base_ctx);
		} else {
			draw_shelf(a);
		}
		ui_scrim_k(a->r, 0, k);
		still_show(a, tiles, n, sel, sender, items, game, b_word);
#ifdef ZYPEROS_DESK
		desk_note_focus(T(items ? S_XFER_STILL_MOVING : S_SHARE_STILL_MOVING), sel, T(tiles[sel].name));
#endif
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	panel_close(a, lv, !a->running);
	page_flush(a);
	return choice;
}

/* The tiles of each end: the same three */
static const still_tile STILL_SEND[3] = {
	{ S_SHARE_TILE_KEEP_GOING, S_SHARE_KEEP_GOING_SAYS, UI_GLYPH_ARROWS },
	{ S_SHARE_TILE_STOP_AFTER, S_SHARE_STOP_AFTER_SAYS, UI_GLYPH_FINISH },
	{ S_SHARE_TILE_CANCEL_NOW, S_SHARE_CANCEL_NOW_SAYS_SENDER, UI_GLYPH_CANCEL },
};
/* For an app: it waits under the page, and there is no shelf to move behind */
static const still_tile STILL_APP[3] = {
	{ S_SHARE_TILE_KEEP_GOING, S_SHARE_KEEP_GOING_SAYS_APP, UI_GLYPH_ARROWS },
	{ S_SHARE_TILE_STOP_AFTER, S_SHARE_STOP_AFTER_SAYS, UI_GLYPH_FINISH },
	{ S_SHARE_TILE_CANCEL_NOW, S_SHARE_CANCEL_NOW_SAYS_SENDER, UI_GLYPH_CANCEL },
};
static const still_tile STILL_RECV[3] = {
	{ S_SHARE_TILE_KEEP_GOING, S_SHARE_KEEP_GOING_SAYS, UI_GLYPH_ARROWS },
	{ S_SHARE_TILE_STOP_AFTER, S_SHARE_STOP_AFTER_SAYS, UI_GLYPH_FINISH },
	{ S_SHARE_TILE_CANCEL_NOW, S_SHARE_CANCEL_NOW_SAYS, UI_GLYPH_CANCEL },
};
static const still_tile GAME_SEND[3] = {
	{ S_SHARE_TILE_NOT_NOW, S_SHARE_NOT_NOW_SAYS, UI_GLYPH_ARROWS },
	{ S_SHARE_TILE_PLAY_AFTER, S_SHARE_PLAY_AFTER_SAYS, UI_GLYPH_PLAY },
	{ S_SHARE_TILE_CANCEL_PLAY, S_SHARE_CANCEL_NOW_SAYS_SENDER, UI_GLYPH_CANCEL },
};
static const still_tile GAME_RECV[3] = {
	{ S_SHARE_TILE_NOT_NOW, S_SHARE_NOT_NOW_SAYS, UI_GLYPH_ARROWS },
	{ S_SHARE_TILE_PLAY_AFTER, S_SHARE_PLAY_AFTER_SAYS, UI_GLYPH_PLAY },
	{ S_SHARE_TILE_CANCEL_PLAY, S_SHARE_CANCEL_NOW_SAYS, UI_GLYPH_CANCEL },
};

/* Stop After This Game, or Cancel Now, asked of the send from here */
static void send_stop(bool now)
{
	G.send_stop_here = true;
	share_send_stop(now);
}

/* The sending end's stop, waited for: its thread says so (SS_STOPPED, or
 * the end it had reached), the page drawn on meanwhile by the caller */
static bool send_over(void)
{
	share_send_now(&G.sv);
	return G.sv.stage == SS_IDLE || G.sv.stage >= SS_DONE;
}

/* The receiving end's Cancel Now: the page keeps what it showed, the rows
 * not in marked as stayed. The part of the game on its way is deleted at
 * once and the sender told; the engine closes the session when it has
 * heard, or after SHARE_HELD_MS out of reach (share_recv_close). */
static void recv_cancel(prog_view *keep)
{
	int i;

	prog_now(keep, false);
	for (i = 0; i < keep->nrows; i++)
		if (keep->rows[i].state == SF_MOVING || keep->rows[i].state == SF_WAIT) keep->rows[i].state = SF_LEFT;
	keep->cur = -1;
	keep->stage = PG_DONE;
	G.recv_own_end = G.recv_cancelled = true;
	share_recv_close();
}

static void progress_page(app *a, bool sender)
{
	prog_view *v = &g_prog;
	/* An app's send has no shelf to move behind: the page stays to its end */
	const bool app_waits = sender && G.send_app;
	bool frozen = false, said = false, behind = false, leaving = false;
	int base;

	G.pages++;
	page_flush(a);
	prog_now(v, sender);
	base = panel_base();
	g_base_page = prog_base;
	g_base_ctx = v;
	while (!want_quit && a->running) {
		page_key pk = page_input(a);
		bool end;

		if (pk == PK_GONE && !app_waits) {
			/* MENU: back to the shelf, the games moving behind it */
			behind = v->stage < PG_DONE;
			break;
		}
		if (pk == PK_GONE) {
			/* For an app MENU asks what B asks; the power going stops the
			 * send, and the page leaves once its thread says it stopped */
			if (menu_closing()) {
				g_menu_closing = false;
				pk = PK_B;
			} else if (!leaving) {
				send_stop(true);
				leaving = true;
			}
		}
		tick_tint(a);
		tick_theme(a);
		if (!frozen) prog_now(v, sender);
		end = v->stage >= PG_DONE;
		if (end && leaving) break;
		/* From its end on the page shows its own copy of the rows and the
		 * totals: the engine forgets a share that is over by itself
		 * (SHARE_GONE_MS), and at once when it is closed */
		if (end) frozen = true;
		if (end && !said) {
			int in = 0;

			/* Heard once: the reward when games went or came, else a back */
			said = true;
			prog_games(v, &in);
			uisound_play(v->stage == PG_DONE && in ? DS_SOUND_REWARD : DS_SOUND_BACK);
		}
		if (end && (pk == PK_B || pk == PK_A)) {
			uisound_play(DS_SOUND_BACK);
			break;
		}
		if (!end && pk == PK_A) uisound_play(DS_SOUND_DENY);
		if (!end && pk == PK_B) {
			int c;

			uisound_play(DS_SOUND_ACCEPT);
			c = still_ask(a, app_waits ? STILL_APP : sender ? STILL_SEND : STILL_RECV, 3, S_KEYHINT_KEEP_GOING);
			if (!a->running) break;
			if (app_waits) g_menu_closing = false;   /* MENU over the question is its B */
			if (app_waits && (c == 0 || c == -1)) continue;
			if (c == 0 || c == -1) { behind = true; break; }
			if (sender && c == 1) send_stop(false);
			if (sender && c == 2) send_stop(true);
			if (!sender && c == 1) {
				G.recv_own_end = true;
				share_recv_stop_after();
			}
			if (!sender && c == 2) {
				recv_cancel(v);
				frozen = true;
			}
			continue;
		}
		prog_draw(a, v, anim_now());
		panel_leave_draw(a, 0);
#ifdef ZYPEROS_DESK
		{
			/* tools/desk's `state`: the page's heading, as a menu says its
			 * own, and the game on its way */
			char head[160];

			prog_heading(v, head, sizeof head);
			desk_note_focus(head, -1, v->cur >= 0 ? v->rows[v->cur].title : "");
		}
#endif
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	mm_close(base, anim_now(), 0, g_menu_closing);
	g_base_page = NULL;
	g_base_ctx = NULL;
	G.pages--;
	page_flush(a);
	if (!a->running) return;
	if (behind) {
		/* Behind the shelf: the top bar's mark says how far, and the end
		 * is a pop-up on the home (share_tick) */
		if (sender) G.send_bg = true;
		else G.recv_bg = true;
		return;
	}
	/* Seen to its end: forgotten, and the network it made or joined ends */
	if (sender) {
		share_send_forget();
		share_send_now(&G.sv);
		send_net_end();
	} else {
		/* Its end is on the page's own copy: the session is let go. One
		 * stopped from here stays for the sender to hear of it, and the
		 * engine closes it; unless the network it is on ends now. */
		if (share_recv_stage_now() == SR_DONE && (!G.recv_own_end || G.hot)) share_recv_close();
		if (G.hot) {
			if (share_recv_serving()) share_recv_close();
			wifi_back_shown(a, T(S_SHARE_RECEIVE));
			own_stop();
		}
	}
}

/* A game starts and no games come any more: the network Receive made for
 * them ends before the game, with the line that says the Wi-Fi comes back.
 * It ended only on the home's next pass, after the game: games that were in
 * but not yet said kept it up for the whole game, and Cancel and Play, which
 * says nothing on the home after, until the power went. */
static void own_end_before_game(app *a)
{
	if (!G.hot || recv_moving(share_recv_stage_now())) return;
	wait_toast(a, TOASTART_WIFI_3, T(S_LINK_STOPPING_WAIT));
	own_stop();
}

/* What comes ending before a game starts: the one on its way in (`game`), or,
 * cancelled, the sender told so. Either ends by itself, so B goes back to the
 * shelf with that still to come and no game started, as while this one sends.
 * False when it did. */
static bool recv_wait(app *a, const char *game, bool cancelled, bool items)
{
	const char *heading = T(items ? S_XFER_STILL_MOVING : S_SHARE_STILL_MOVING);
	char big[SHARE_TITLE_MAX + 64];
	int lv = panel_open();
	bool back = false;
	lp_view v = { 0 };
	float k;

	if (cancelled) snprintf(big, sizeof big, "%s", T(S_SHARE_STOPPING));
	else snprintf(big, sizeof big, T(S_SHARE_FINISHING), game);
	v.big = big;
	v.dots = true;
	G.pages++;
	for (;;) {
		page_key pk = page_input(a);
		share_recv_stage rs;

		if (pk == PK_GONE || pk == PK_B) {
			if (pk == PK_B) uisound_play(DS_SOUND_BACK);
			back = true;
			break;
		}
		if (pk == PK_A) uisound_play(DS_SOUND_DENY);
		tick_theme(a);
		rs = share_recv_stage_now();
		if (cancelled ? rs != SR_DONE : !recv_moving(rs)) break;
		if (!panel_frame(a, lv, &k)) continue;
		v.legend = legend1("B", S_KEYHINT_BACK_TO_SHELF);
		lp_draw(a, heading, &v, k, true);
#ifdef ZYPEROS_DESK
		desk_note_focus(heading, -1, big);
#endif
		ui_frame_rest(8);
	}
	G.pages--;
	panel_close(a, lv, !a->running);
	page_flush(a);
	return !back && a->running;
}

bool share_before_game(app *a)
{
	char game[SHARE_TITLE_MAX];
	bool sender = false, items = false;
	int c;

	if (G.shot) return true;
	/* Cancelled, B, and a game again before the sender heard of it */
	if (G.recv_cancelled && share_recv_stage_now() == SR_DONE && !recv_wait(a, "", true, G.recv_end_items)) return false;
	if (!anything_moving(&sender, &items, game, sizeof game)) {
		/* Nothing moves: the game starts, and nothing answers another
		 * handheld while it runs; an offer still on its way in is let go */
		if (share_recv_serving()) share_recv_close();
		own_end_before_game(a);
		share_recv_listen(false, NULL);
		cable_leave();
		return true;
	}
	G.pages++;
	c = sender ? still_ask(a, GAME_SEND, 3, S_KEYHINT_NOT_NOW) : still_ask(a, GAME_RECV, 3, S_KEYHINT_NOT_NOW);
	G.pages--;
	if (!a->running) return false;
	if (c == 0 || c == -1) return false;
	if (c != -2 && !sender) {
		/* Play after this game: nothing new starts, and this waits for the
		 * one on its way to be in. Cancel and play: its part deleted at
		 * once, and this waits for the sender to have heard it, as long as
		 * the engine does. Either way no session is left open under the
		 * game. */
		static prog_view keep;

		G.recv_own_end = true;
		if (c == 1) share_recv_stop_after();
		else recv_cancel(&keep);
		if (!recv_wait(a, game, c == 2, items)) return false;
		if (share_recv_serving()) share_recv_close();
		G.recv_bg = G.recv_ended = false;
	} else if (c != -2) {
		/* Play after this game: nothing new starts, and this waits for the
		 * one on its way, B going back with it still to end. Cancel and
		 * play: its part there deleted, which the sender's thread does
		 * before it says it stopped. */
		lp_view v = { 0 };
		char big[SHARE_TITLE_MAX + 64];
		int lv = panel_open();
		bool back = false;
		float k;

		send_stop(c == 2);
		G.pages++;
		while (!send_over()) {
			page_key pk = page_input(a);

			if (pk == PK_GONE || pk == PK_B) {
				if (pk == PK_B) uisound_play(DS_SOUND_BACK);
				back = true;
				break;
			}
			if (!panel_frame(a, lv, &k)) continue;
			tick_theme(a);
			snprintf(big, sizeof big, T(S_SHARE_FINISHING), game);
			v.big = big;
			v.dots = true;
			v.legend = legend1("B", S_KEYHINT_BACK_TO_SHELF);
			lp_draw(a, T(items ? S_XFER_STILL_MOVING : S_SHARE_STILL_MOVING), &v, k, true);
			ui_frame_rest(8);
		}
		G.pages--;
		panel_close(a, lv, !a->running);
		page_flush(a);
		if (back || !a->running) return false;
		share_send_forget();
		share_send_now(&G.sv);
		send_net_end();
		G.send_bg = false;
	}
	own_end_before_game(a);
	share_recv_listen(false, NULL);
	cable_leave();
	return true;
}

/* ---- the offer, a page of its own over the home --------------------------------------------- */

typedef struct {
	char from[SHARE_NAME_MAX];
	share_row rows[ALL_ROWS];
	int nrows;
	unsigned long long take, free;
	bool two;                 /* two cards: the Card row */
	int card;
	share_way way;            /* how it came, and how its games would */
} offer_view;

static void offer_now(offer_view *o)
{
	memset(o, 0, sizeof *o);
	o->nrows = share_recv_rows(o->from, sizeof o->from, o->rows, ALL_ROWS, &o->take, &o->free);
	o->two = second_card_in();
	o->card = share_recv_card_now();
	o->way = G.cable_other[0] && !strcmp(share_recv_addr(), G.cable_other) ? WAY_CABLE : G.own ? WAY_OWN : WAY_WIFI;
}

typedef struct {
	ds_page_row row[OFFER_ROWS];
	row_words words[OFFER_ROWS];
	int n;
	char head[96], sub[160], quiet[200], free[64], card[96], place[SHARE_PLACE_MAX * 2 + 16];
	char port[SHARE_TITLE_MAX];   /* the first port that comes, "" for none */
	int ports, comes;             /* how many come, and how many games and ports do */
	bool checking;
} offer_rows;

/* A port that comes, or would once its copy here is compared */
static bool row_port(const share_row *r)
{
	return !row_is_item(r) && (r->kind == SG_NEW || r->kind == SG_CHECKING) && ports_system(sys_of_folder(r->folder));
}

/* What the offer says of a port, two lines under the rows: it is a program,
 * and whom to take one from. Alone it is "This"; among games it has its
 * name, which is cut where the line is full and never the words after it. */
static void program_line(const offer_rows *b, int line, int w, char *out, size_t n)
{
	TTF_Font *f = ui_font(UI_F_META);
	const char *form = b->ports > 1 ? TN(S_SHARE_PROGRAMS, b->ports - 1) : T(S_SHARE_PROGRAM_NAMED);
	char name[LB_LINE];

	out[0] = '\0';
	if (!b->ports) return;
	if (line == 1) {
		snprintf(out, n, "%s", T(b->ports > 1 ? S_SHARE_PROGRAMS_FROM : S_SHARE_PROGRAM_FROM));
		return;
	}
	if (b->comes == 1) {
		snprintf(out, n, "%s", T(S_SHARE_PROGRAM));
		return;
	}
	if (b->ports > 1) snprintf(out, n, form, "", b->ports - 1);
	else snprintf(out, n, form, "");
	/* The line is measured whole: its parts beside each other come out a few
	 * pixels narrower than it does, and what is too wide is cut again */
	for (int room = w - ui_text_width(f, out), over; room > 0; room -= over) {
		ui_fit_text(f, b->port, name, sizeof name, room);
		if (b->ports > 1) snprintf(out, n, form, name, b->ports - 1);
		else snprintf(out, n, form, name);
		if ((over = ui_text_width(f, out) - w) <= 0) break;
	}
}

/* The offer as its page says it: a row for each game that comes and each
 * that stays with a reason, the ones here already counted, and the room.
 * No time under the heading: how fast they go is known once they do. */
static void offer_build(const offer_view *o, offer_rows *b)
{
	const bool items = rows_have_items(o->rows, o->nrows);
	const char *where = NULL;
	bool several = false;
	char take[24], room[24], way[96];
	int most = OFFER_ROWS - (o->two ? 1 : 0) - (items ? 1 : 0), total = 0, here = 0, i;

	memset(b, 0, sizeof *b);
	for (i = 0; i < o->nrows; i++) {
		const share_row *r = &o->rows[i];

		if (r->kind == SG_NEW || r->kind == SG_CHECKING) b->comes++;
		if (!row_port(r)) continue;
		if (!b->ports++) snprintf(b->port, sizeof b->port, "%s", r->title);
	}
	/* The two lines that say what a port is take the room of two rows */
	if (b->ports) most -= OFFER_PORT_ROWS;
	/* "Files from": an offer of plain files and folders has no game */
	snprintf(b->head, sizeof b->head, T(items ? S_SHARE_OFFER_FILES : S_SHARE_OFFER_HEADING), o->from);
	way_text(o->way, o->from, way, sizeof way);
	bytes_text(o->take, take, sizeof take);
	bytes_text(o->free, room, sizeof room);
	snprintf(b->sub, sizeof b->sub, T(S_SHARE_WAY_SIZE), way, take);
	/* The ports first: what is said of them is under the rows */
	for (int k = 0; k < 2 * o->nrows; k++) {
		const share_row *r = &o->rows[k % o->nrows];

		if (row_port(r) != (k < o->nrows)) continue;
		if (r->kind == SG_CHECKING) b->checking = true;
		if (row_here(r)) here++;
		if (row_shown(r)) {
			total++;
			if (b->n < most) {
				row_build(r, false, &b->words[b->n], &b->row[b->n]);
				b->n++;
			}
		}
		/* Where the items that come land: one place said, or several */
		if (!row_is_item(r) || r->kind == SG_REFUSED || !r->place[0]) continue;
		if (where && strcmp(where, r->place)) several = true;
		where = r->place;
	}
	quiet_text(total - b->n, here, false, b->quiet, sizeof b->quiet);
	/* The room is the card's: on the Card row where there are two */
	if (o->two) snprintf(b->card, sizeof b->card, T(S_SHARE_CARD_FREE), card2_card_name(o->card), room);
	else snprintf(b->free, sizeof b->free, T(S_SHARE_FREE_HERE), room);
	if (items && where) {
		char shown_place[SHARE_PLACE_MAX * 2];

		place_text(where, shown_place, sizeof shown_place);
		if (several) snprintf(b->place, sizeof b->place, "%s", T(S_SHARE_PLACE_SEVERAL));
		else snprintf(b->place, sizeof b->place, T(S_SHARE_PLACE_TO), shown_place);
	}
}

/* Where the page's parts are: the rows from the body's top, the quiet line,
 * the line that says where items land, the Card row; and from the foot up
 * the keys, the answers where a page's line over the keys is, and a rule */
typedef struct {
	int program[2];           /* what is said of a port, its lines' middles */
	int quiet, place, card;   /* the lines' middles, the Card row's top */
	int rows, rule, keys;     /* the foot of the last of them; the rule; the keys' top */
	ds_answers_lay ans;
} offer_lay;

static ds_answers offer_answers(int sel, float fill)
{
	return (ds_answers){ { T(S_SHARE_NOT_NOW), T(S_SHARE_TAKE_THEM) }, { DS_CONFIRM_B, 0 }, fill, sel == 2,
	                     sel == 2 ? 0 : sel, -1, 0.0f };
}

static void offer_place(const ds_page_frame *pf, const offer_rows *b, const ds_answers *ans, offer_lay *l)
{
	int y = pf->body.y + b->n * DS_PAGE_ROW;

	memset(l, 0, sizeof *l);
	if (b->ports) {
		const int step = DS_LINE_META + DS_RELATED;

		y += DS_RELATED;
		for (int k = 0; k < 2; k++, y += step) l->program[k] = y + step / 2;
	}
	l->quiet = y + DS_LINE_META / 2;
	y += DS_LINE_META;
	l->place = y + DS_LINE_META / 2;
	if (b->place[0]) y += DS_LINE_META;
	l->card = y;
	if (b->card[0]) y += DS_PAGE_ROW;
	l->rows = y;
	l->keys = pf->foot_y - DS_HINT_GLYPH / 2;
	ds_answers_layout(ans, (ZYPEROS_SCREEN_W - DS_PAGE_ANSWERS_W) / 2, l->keys - DS_PAGE_LINE_OVER - DS_MENU_ROW,
	                  DS_PAGE_ANSWERS_W, &l->ans);
	l->rule = l->ans.slab[0].y - DS_SECTION - DS_RULE;
}

/* The page (src/ds/page.h), Zyper beside its heading: `sel` 0 Not Now, 1
 * Take Them, 2 the Card row; `hints` off while it takes no button yet */
static void offer_draw(app *a, const offer_view *o, int sel, float fill, bool hints)
{
	static offer_rows b;
	const ds_answers ans = offer_answers(sel, fill);
	ds_page_frame pf = page_top(a, 0.0f);
	offer_lay l;
	int i;

	offer_build(o, &b);
	offer_place(&pf, &b, &ans, &l);
	ds_page_head(a->r, &pf, DS_HEAD_SUB, b.head, b.sub, way_mark(o->way), anim_now());
	for (i = 0; i < b.n; i++) ds_page_row_draw(a->r, &pf, &b.row[i], pf.body.y + i * DS_PAGE_ROW);
	for (i = 0; b.ports && i < 2; i++) {
		TTF_Font *f = ui_font(UI_F_META);
		const int x = pf.x0 + DS_GRID_GAP, w = pf.x1 - DS_GRID_GAP - x;
		char said[LB_LINE * 2], fit[LB_LINE];

		program_line(&b, i, w, said, sizeof said);
		ui_fit_text(f, said, fit, sizeof fit, w);
		ui_text(a->r, f, fit, x, ui_cap_y(f, l.program[i]), -1, UI_TEXT);
	}
	ds_page_quiet(a->r, &pf, b.quiet, UI_GLYPH_CARD, b.free, l.quiet);
	if (b.place[0]) ds_page_quiet(a->r, &pf, b.place, UI_GLYPH_COUNT, NULL, l.place);
	if (b.card[0]) {
		const ds_page_row card = { .name = T(S_CARD2_CARD), .value = b.card, .bar = -1, .turns = true, .focus = sel == 2 };

		ds_page_row_draw(a->r, &pf, &card, l.card);
	}
	ds_panel_rule(a->r, pf.x0 + DS_GRID_GAP, l.rule, pf.x1 - pf.x0 - 2 * DS_GRID_GAP, ui_col(theme()->edge, 255));
	ds_answers_draw(a->r, &ans, &l.ans);
	if (hints) {
		const char *K[3] = { KEYHINT_LEFT_RIGHT, "A", "B" };
		const char *W[3] = { T(S_KEYHINT_MOVE), T(S_KEYHINT_CHOOSE), T(S_SHARE_NOT_NOW) };

		ds_page_foot(a->r, &pf, K, W, 3, DS_PAGE_FOOT_GAP, DS_PAGE_FOOT_GAP_TIGHT);
	}
}

/* The card an offer starts on, on a handheld with two: the System Card
 * where it has the room, the Second Card where only that one has (File
 * Transfer's reserve kept free on either), and the System Card again where
 * neither has, so the rows say No room of the card the player knows */
static int offer_card(unsigned long long take)
{
	unsigned long long free0 = 0, free1 = 0, need = take + (unsigned long long)HARE_RESERVE;

	if (!recv_free(0, &free0) || !recv_free(1, &free1)) return 0;
	return need > free0 && need <= free1 ? 1 : 0;
}

/* Another handheld offers games: the question on a page of its own, the
 * cursor on Not Now (anyone on the Wi-Fi can ask). It comes by itself, so a
 * button held or just pressed as it appears is not its answer (DESIGN.md
 * 11.36). Left and Right between the answers; on a handheld with two cards
 * Up goes to the Card row over them, whose Left and Right pick the card, and
 * Down back. B is Not Now. */
static bool offer_page(app *a)
{
	static offer_view o;
	static offer_rows b;
	usbpower_guard guard;
	tween fill;
	int base, sel = 0, was = 0;   /* `was`: the answer the cursor left for the Card row */
	bool taken = false, carded = false;

	G.pages++;
	uisound_play(DS_SOUND_ACCEPT);
	tween_snap(&fill, 0.0f);
	base = panel_base();
	ask_guard_start(a, &guard);
	for (;;) {
		page_key pk = page_input_guarded(a, &guard, false);
		unsigned now = anim_now();

		if (pk == PK_GONE) { share_recv_no(); break; }
		tick_theme(a);
		/* The one that sends went, or stopped asking: the session it
		 * opened is closed with the question, its server with it */
		if (share_recv_stage_now() != SR_ASKING) {
			share_recv_close();
			break;
		}
		offer_now(&o);
		offer_build(&o, &b);
		/* Two cards: the one it starts on, once the offer is judged */
		if (o.two && !carded && !b.checking) {
			carded = true;
			if (offer_card(o.take) != o.card) {
				share_recv_card(!o.card);
				offer_now(&o);
				offer_build(&o, &b);
			}
		}
		/* The second card taken out with the cursor on its row */
		if (sel == 2 && !o.two) sel = was;
		if (pk == PK_B) { uisound_play(DS_SOUND_BACK); share_recv_no(); break; }
		if (sel == 2 && (pk == PK_LEFT || pk == PK_RIGHT || pk == PK_A)) {
			moved_sound(a, pk == PK_LEFT ? IN_LEFT : IN_RIGHT);
			share_recv_card(!o.card);
		} else if (pk == PK_LEFT || pk == PK_RIGHT) {
			int to = pk == PK_LEFT ? 0 : 1;

			step_sound(a, pk == PK_LEFT ? IN_LEFT : IN_RIGHT, sel, to);
			sel = to;
		} else if ((pk == PK_UP || pk == PK_DOWN) && o.two) {
			/* The Card row is over the answers: Up to it, Down back to the
			 * one the fill was left on */
			int to = pk == PK_UP ? 2 : sel == 2 ? was : sel;

			step_sound(a, pk == PK_UP ? IN_UP : IN_DOWN, sel, to);
			if (sel < 2) was = sel;
			sel = to;
		} else if (pk == PK_A && sel == 0) {
			uisound_play(DS_SOUND_BACK);
			share_recv_no();
			break;
		} else if (pk == PK_A) {
			/* Take Them: not while a copy here is still compared with
			 * the one offered, and not when nothing would come. The
			 * engine asks each place again as it takes: where one is no
			 * place any more it takes nothing and judges the rows again,
			 * which the next pass reads and draws (offer_now), so the
			 * question never keeps rows that are no longer the offer. */
			if (!b.checking && share_recv_take()) {
				uisound_play(DS_SOUND_ACCEPT);
				taken = true;
				break;
			}
			uisound_play(DS_SOUND_DENY);
		}
		if (sel < 2) tween_to(&fill, (float)sel, DS_MS_QUICK, now);
		if (tween_moving(&fill, now)) redraw_now();
		tick_tint(a);
		offer_draw(a, &o, sel, tween_at(&fill, now), g_tiles_hints);
		panel_leave_draw(a, 0);
#ifdef ZYPEROS_DESK
		/* For a check's walk: the question up and taking buttons
		 * (ask_settle), the answer under the cursor */
		if (g_tiles_hints)
			desk_note_focus(b.head, sel, sel == 2 ? T(S_CARD2_CARD) : T(sel ? S_SHARE_TAKE_THEM : S_SHARE_NOT_NOW));
#endif
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	g_tiles_hints = true;
	mm_close(base, anim_now(), 0, g_menu_closing);
	G.pages--;
	page_flush(a);
	if (taken && a->running) progress_page(a, false);
	return taken;
}

/* What ended behind the shelf with a menu over the home was never said
 * there (share_tick says it on the home alone), and is finished before a
 * page of Share Games' begins: the session closed, and the network it made
 * or joined ended. Receive opened on a session at its end said "Waiting for
 * games" and answered nobody, and made its own network a second time; Send
 * said games were still moving. */
static void ended_finish(app *a, const char *heading)
{
	share_recv_stage rs = share_recv_stage_now();

	if (G.recv_bg && !recv_moving(rs)) {
		G.recv_bg = G.recv_ended = false;
		if (share_recv_serving()) share_recv_close();
		if (G.hot) {
			wifi_back_shown(a, heading);
			own_stop();
		}
	}
	share_send_now(&G.sv);
	if (G.send_bg && G.sv.stage >= SS_DONE) {
		G.send_bg = false;
		share_send_forget();
		share_send_now(&G.sv);
		send_net_end();
	}
}

/* ---- Receive --------------------------------------------------------------- */

typedef struct {
	bool starting, own;
	const char *self, *ssid, *code;
	bool cable;                 /* the USB-C cable to the other one is up */
	bool bare;                  /* no network and none to make: the cable alone */
	bool cable_ssh;             /* a cable is a way too once SSH over USB is off */
} recv_view;

static void recv_draw(app *a, const recv_view *rv, float k)
{
	lp_view v = { 0 };
	char l1[160];
	int n = 0;

	v.legend = legend1("B", S_KEYHINT_STOP);
	v.dots = true;
	if (rv->starting) {
		v.big = T(S_SHARE_OWN_STARTING);
	} else if (rv->cable) {
		/* On the cable the sender needs no network's name and no code */
		snprintf(l1, sizeof l1, T(S_SHARE_THIS_ONE_CABLE), rv->self);
		v.big = T(S_SHARE_WAITING_FOR_GAMES);
		v.lines[0] = l1;
		v.lines[1] = T(S_SHARE_OTHER_SEND);
	} else if (rv->bare) {
		snprintf(l1, sizeof l1, T(S_SHARE_THIS_ONE), rv->self);
		v.big = T(S_SHARE_WAITING_FOR_GAMES);
		v.lines[0] = l1;
		v.lines[1] = T(S_SHARE_CABLE_PLUG);
		v.lines[2] = T(S_SHARE_OTHER_SEND);
	} else if (rv->own) {
		snprintf(l1, sizeof l1, T(S_SHARE_THIS_ONE), rv->self);
		v.big = T(S_SHARE_WAITING_FOR_GAMES);
		/* Its room holds the code and three things to say: what the cable
		 * needs (below) goes before why this one made a network */
		if (!rv->cable_ssh) v.lines[n++] = T(S_SHARE_OWN_MADE);
		v.lines[n++] = l1;
		v.lines[n++] = T(S_SHARE_OTHER_CODE);
		v.code = rv->code;
		private_mark();         /* the code lets anyone near on its network */
	} else {
		/* The network's name where it has one: a Wi-Fi network's, which
		 * tells where the player is */
		if (rv->ssid[0]) snprintf(l1, sizeof l1, T(S_SHARE_THIS_ONE_ON), rv->self, private_name(rv->ssid));
		else snprintf(l1, sizeof l1, T(S_SHARE_THIS_ONE_NET), rv->self);
		v.big = T(S_SHARE_WAITING_FOR_GAMES);
		v.lines[n++] = l1;
		v.lines[n++] = T(S_SHARE_OTHER_SEND);
	}
	/* Under what Wi-Fi needs, which goes on: what the cable needs first */
	if (n && rv->cable_ssh) v.lines[n] = T(S_SHARE_CABLE_SSH);
	lp_draw(a, T(S_SHARE_RECEIVE), &v, k, true);
}

/* Receive: it waits for another handheld's offer, on the Wi-Fi network it
 * is on; on none, it makes its own (my pick: Receive makes it) under this
 * handheld's name, with a four-digit code the other one types, as the Link
 * Cable's host does. Leaving stops that network and brings the Wi-Fi back.
 * And on a USB-C cable between the two, which comes up by itself while the
 * page is open (src/sharecable.h): the one way for a handheld with no
 * network and none to make, which asks about SSH over USB first where that
 * keeps the port. */
static void recv_page(app *a)
{
	const char *heading = T(S_SHARE_RECEIVE);
	char ssid[WIFI_SSID_MAX], pass[OWNNET_PASS_MAX];
	bool own = false, net, bare;
	int lv;
	float k;

	ended_finish(a, heading);
	if (g_xs.on) { say(TOASTART_HANDHELD, TOAST_WARNING, T(S_SHARE_BUSY_TRANSFER)); return; }
	if (G.sv.stage != SS_IDLE) { say(TOASTART_HANDHELD, TOAST_WARNING, share_busy_text()); return; }
	net = on_network(G.ssid, sizeof G.ssid);
	/* Neither a network nor a way to make one: the cable alone, where this
	 * handheld has its ends */
	bare = !net && !hotspot_available() && cable_can();
	if (bare && !dev_usb_cable_ask(a, NULL, NULL)) return;
	if (!net && !bare) {
		if (!hotspot_available()) { say(TOASTART_WIFI_0, TOAST_WARNING, T(S_SHARE_WIFI_FIRST)); return; }
		own = true;
		/* A network's name is 32 bytes at most: every handheld's name fits
		 * with the prefix today (the longest model is 11 letters), and one
		 * that would not is said in the log, never cut to another's name */
		if (snprintf(ssid, sizeof ssid, "%s%s", SHARE_SSID_PREFIX, self_name()) >= (int)sizeof ssid) {
			fprintf(stderr, "share: %s%s is too long for a network's name\n", SHARE_SSID_PREFIX, self_name());
			say(TOASTART_HOTSPOT, TOAST_FAILED, T(S_SHARE_OWN_FAILED));
			return;
		}
		if (!ownnet_code(G.code, sizeof G.code)) { say(TOASTART_HOTSPOT, TOAST_FAILED, T(S_SHARE_OWN_FAILED)); return; }
		ownnet_pass(G.code, pass, sizeof pass);
		/* One frame before the start, which stops the supplicant */
		{
			recv_view rv = { true, true, self_name(), "", G.code, false, false, false };

			draw_shelf(a);
			recv_draw(a, &rv, 1.0f);
		}
		if (!hotspot_start_named(ssid, pass)) {
			hotspot_stop();
			say(TOASTART_HOTSPOT, TOAST_FAILED, T(S_SHARE_OWN_FAILED));
			return;
		}
		G.hot = true;
		fprintf(stderr, "share: Receive makes its own network %s\n", ssid);
	}
	G.pages++;
	G.recv_page = true;
	page_flush(a);
	lv = panel_open();
	for (;;) {
		page_key pk = page_input(a);
		share_recv_stage rs;
		recv_view rv;

		if (pk == PK_GONE) break;
		tick_theme(a);
		if (own && G.hot_failed) {
			wifi_back_shown(a, heading);
			own_stop();
			say(TOASTART_HOTSPOT, TOAST_FAILED, T(S_SHARE_OWN_FAILED));
			break;
		}
		rs = share_recv_stage_now();
		if (rs == SR_ASKING) {
			bool taken;

			G.pages--;
			taken = offer_page(a);
			G.pages++;
			/* Taken, and seen to its end or left to go on behind the
			 * shelf: the page has done its part. Not Now: it waits on. */
			if (taken || !a->running) break;
			page_flush(a);
			continue;
		}
		if (pk == PK_B) { uisound_play(DS_SOUND_BACK); break; }
		if (pk == PK_A) uisound_play(DS_SOUND_DENY);
		if (!panel_frame(a, lv, &k)) continue;
		rv = (recv_view){ own && !G.own, own, self_name(), G.ssid, G.code, G.cable_other[0] != '\0', bare,
		                  cable_can() && dev_usb_keeps_cable() };
		recv_draw(a, &rv, k);
#ifdef ZYPEROS_DESK
		desk_note_focus(heading, 0, rv.starting ? "starting" : rv.cable ? "cable" : own ? "own" : "waiting");
#endif
		ui_frame_rest(8);
	}
	G.recv_page = false;
	G.pages--;
	/* Its own network ends with the page, unless games still come over it */
	if (G.hot && !G.recv_bg && a->running) {
		wifi_back_shown(a, heading);
		own_stop();
	}
	panel_close(a, lv, !a->running);
	page_flush(a);
}

/* ---- Send To --------------------------------------------------------------- */

/* The last part of a path, a slash at its end put aside: where it begins, and
 * how long it is */
static int path_name(const char *path, const char **name)
{
	size_t end = strlen(path), from;

	while (end > 1 && path[end - 1] == '/') end--;
	for (from = end; from > 0 && path[from - 1] != '/'; ) from--;
	*name = path + from;
	return (int)(end - from);
}

/* A handheld on the list (src/share_target.h) */
typedef share_target target;

typedef struct {
	target t[SHARE_NEAR * 2];
	int n, sel;
	int games;
	bool items;                    /* ...which are plain files and folders */
	unsigned long long bytes;
	bool late;                     /* it has looked long with nobody found (share_look_late) */
	bool sized;                    /* ...is known: plain items' is counted while the page is up */
	const char *const *count;      /* the paths still to be counted; NULL once the count began */
	const char *const *paths;      /* the plain items; NULL for the picked games (P) */
	unsigned long long each[SHARE_GAMES];   /* the size of each thing that goes... */
	int neach;                     /* ...of the first so many, as they are known */
	bool cable;                    /* this handheld can send over a USB-C cable too */
	bool cable_only;               /* ...and has no Wi-Fi to look on */
	bool cable_ssh;                /* ...and SSH over USB keeps the port from it */
	bool net_other;                /* the network it looks on is not Wi-Fi's */
	bool port;                     /* a port is among the picked games: its whole folder goes */
	bool app;                      /* an app asked: who asks and what goes, fitted to... */
	char app_list[LB_LINE];        /* ...the list's panel */
	char app_page[LB_LINE];        /* ...linkpanel.h's, looking and asking */
} to_view;

/* "Sending from Files: Trip, notes.txt and 1 more" in `w` units of **meta**: the
 * app, then the names of what it asks to send, as many whole ones as the line
 * takes, and how many are left. A name that no line takes whole even alone is
 * shortened as a name is everywhere (ui_fit_text), so the first one is always
 * said; and an app's name has half the line at most. */
static void app_sends(const char *app_name, const char *const *paths, int n, int w, char *out, size_t on)
{
	TTF_Font *f = ui_font(UI_F_META);
	char who[LB_LINE], names[LB_LINE] = "", what[LB_LINE + 64], line[2 * LB_LINE + 128], more[64];
	size_t at = 0;
	int k;

	ui_fit_text(f, app_name, who, sizeof who, w / 2);
	out[0] = '\0';
	for (k = 1; k <= n; k++) {
		const char *name;
		int len = path_name(paths[k - 1], &name);
		int put = snprintf(names + at, sizeof names - at, "%s%.*s", k > 1 ? T(S_SHELF_LIST_SEP) : "", len, name);

		if (put < 0 || (size_t)put >= sizeof names - at) break;
		at += (size_t)put;
		snprintf(line, sizeof line, T(S_SHARE_APP_SENDS), who, names);
		if (ui_text_width(f, line) > w) break;
		if (k < n) {
			snprintf(more, sizeof more, TN(S_SHARE_AND_N_MORE, n - k), n - k);
			snprintf(what, sizeof what, "%s %s", names, more);
			snprintf(line, sizeof line, T(S_SHARE_APP_SENDS), who, what);
			if (ui_text_width(f, line) > w) continue;
		}
		snprintf(out, on, "%s", line);
	}
	if (!out[0] && n > 0) {
		const char *name;
		char first[LIB_PATH * 2], cut[LB_LINE];
		int len = path_name(paths[0], &name);

		snprintf(first, sizeof first, "%.*s", len, name);
		more[0] = '\0';
		if (n > 1) snprintf(more, sizeof more, TN(S_SHARE_AND_N_MORE, n - 1), n - 1);
		snprintf(what, sizeof what, "%s%s", n > 1 ? " " : "", more);
		snprintf(line, sizeof line, T(S_SHARE_APP_SENDS), who, what);
		ui_fit_text(f, first, cut, sizeof cut, w - ui_text_width(f, line));
		snprintf(what, sizeof what, "%s%s%s", cut, n > 1 ? " " : "", more);
		snprintf(out, on, T(S_SHARE_APP_SENDS), who, what);
	}
}

/* The two of them, for the two panels the pages before a send have */
static void to_app(app *a, to_view *tv, const char *app_name, const char *const *paths, int n)
{
	tv->app = true;
	app_sends(app_name, paths, n, menu_std_width(a), tv->app_list, sizeof tv->app_list);
	app_sends(app_name, paths, n, linkpanel_line_w(), tv->app_page, sizeof tv->app_page);
}

/* The handhelds that answer on this network, then the networks handhelds
 * made of their own (a scan's), by the name each carries */
static void to_list(to_view *tv, const wifi_net *nets, int nn, const target *held)
{
	share_near near[SHARE_NEAR];
	int n = share_near_list(near, SHARE_NEAR), i;

	tv->n = 0;
	for (i = 0; i < n; i++) {
		target *t = &tv->t[tv->n++];

		memset(t, 0, sizeof *t);
		snprintf(t->name, sizeof t->name, "%s", near[i].name);
		snprintf(t->addr, sizeof t->addr, "%s", near[i].addr);
		/* The one that answered from the cable's other end */
		t->cable = G.cable_other[0] && !strcmp(near[i].addr, G.cable_other);
	}
	for (i = 0; i < nn && tv->n < SHARE_NEAR * 2; i++) {
		target *t = &tv->t[tv->n];
		const char *name = nets[i].ssid + strlen(SHARE_SSID_PREFIX);

		/* Any other network under the prefix is nobody's Receive page */
		if (strncmp(nets[i].ssid, SHARE_SSID_PREFIX, strlen(SHARE_SSID_PREFIX)) || !handname_ok(name)) continue;
		memset(t, 0, sizeof *t);
		snprintf(t->name, sizeof t->name, "%s", name);
		snprintf(t->ssid, sizeof t->ssid, "%s", nets[i].ssid);
		snprintf(t->bssid, sizeof t->bssid, "%s", nets[i].bssid);
		t->own = true;
		tv->n++;
	}
	/* The cursor goes with its handheld: one that came, went or was sorted
	 * over it does not put another under A */
	tv->sel = share_target_sel(tv->t, tv->n, tv->sel, held);
}

/* What goes counted from here on (st_sum_start), once */
static void to_count_begin(to_view *tv)
{
	if (!tv->count) return;
	st_sum_start(tv->count, tv->games);
	tv->count = NULL;
}

/* The size of plain items, each as it is counted (st_sum_item) and all of
 * them as the count ends (st_sum_now) */
static void to_sized(to_view *tv)
{
	if (tv->paths && !tv->count)
		while (tv->neach < tv->games && st_sum_item(tv->neach, &tv->each[tv->neach])) tv->neach++;
	if (tv->sized || tv->count || !st_sum_now(&tv->bytes)) return;
	tv->sized = true;
	fprintf(stderr, "share: what goes is %llu bytes\n", tv->bytes);
}

/* "3 items · 1.2 MB", and "3 items" until their size is counted */
static void to_count(const to_view *tv, char *out, size_t on)
{
	if (tv->sized) games_size(tv->games, tv->bytes, tv->items, out, on);
	else snprintf(out, on, TN(S_SHARE_ITEMS_N, tv->games), tv->games);
}

/* Send To's Details (X): a row for each thing that goes, a game by its title
 * and a file or a folder by its name, with its size at the right in **meta**
 * once it is counted. The count goes on while it is up. */
static int details_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	static char name[SHARE_GAMES][LIB_NAME], size[SHARE_GAMES][32];
	to_view *tv = ctx;
	int i;

	*heading = T(S_GAMES_DETAILS);
	to_sized(tv);
	for (i = 0; i < tv->games && i < max && i < SHARE_GAMES; i++) {
		char bytes[24];

		if (tv->paths) {
			const char *own;
			int len = path_name(tv->paths[i], &own);

			snprintf(name[i], sizeof name[i], "%.*s", len, own);
		} else {
			snprintf(name[i], sizeof name[i], "%s", P.p[i].title);
		}
		size[i][0] = '\0';
		if (i < tv->neach) {
			bytes_text(tv->each[i], bytes, sizeof bytes);
			menu_meta_value(bytes, size[i], sizeof size[i]);
		}
		rows[i] = (menu_row){ name[i], size[i][0] ? size[i] : NULL, true };
	}
	return i;
}

/* X closes it as B does; its rows are only read */
static menu_result details_key(app *a, void *ctx, in_button key, int sel)
{
	(void)a;
	(void)ctx;
	(void)sel;
	if (key != IN_X) return MENU_STAY;
	uisound_play(DS_SOUND_BACK);
	return MENU_DONE;
}

/* Over Send To, whose handhelds are asked nothing meanwhile and are as they
 * were when it closes (share_look_rest) */
static void to_details(app *a, to_view *tv)
{
	unsigned char sound[SHARE_GAMES];

	memset(sound, MENU_SND_NO_A, sizeof sound);
	to_count_begin(tv);
	share_look_rest(true);
	menu_run(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a), .sound = sound },
	         details_build, details_key, tv);
	share_look_rest(false);
}

/* Send To's keys: what it says of X, and B where it has nothing to choose */
static const char *to_legend(bool back)
{
	const key_hint h[2] = { { "X", T(S_GAMES_DETAILS) }, { "B", T(S_SHARE_HINT_BACK) } };

	return keyhints_legend(h, back ? 2 : 1);
}

static void to_draw(app *a, const to_view *tv, float k, bool present)
{
	char count[96];

	to_count(tv, count, sizeof count);
	if (!tv->n) {
		lp_view v = { 0 };
		int n = 0;

		v.big = T(S_SHARE_LOOKING);
		v.lines[n++] = T(tv->cable_only ? S_SHARE_CABLE_PLUG : S_SHARE_LOOKING_LINE1);
		v.lines[n++] = T(tv->cable_only ? S_SHARE_OTHER_RECEIVE
		                 : tv->net_other ? S_SHARE_LOOKING_LINE2_NET : S_SHARE_LOOKING_LINE2);
		/* A handheld with no Share Games never answers, on any way: it
		 * has no Receive to open either */
		if (tv->late) v.lines[n++] = T(S_SHARE_LOOKING_VERSION);
		/* On a cable the other one answers from its Receive page only, and
		 * not before SSH over USB gives the port back */
		if (tv->cable && !tv->cable_only)
			v.lines[n++] = T(tv->cable_ssh ? S_SHARE_CABLE_SSH : S_SHARE_LOOKING_CABLE);
		/* An app asked: who, and what goes, last on every page */
		if (tv->app) v.lines[n++] = tv->app_page;
		/* Never with an app's: a port goes as a picked game alone */
		else if (tv->port) v.lines[n++] = T(S_SHARE_PORT_WHOLE);
		v.dots = true;
		v.legend = to_legend(true);
		lp_draw(a, T(S_SHARE_SEND_TO), &v, k, present);
		return;
	}
	{
		menu_row rows[SHARE_NEAR * 2 + 5];
		char value[SHARE_NEAR * 2][96];
		int n = 0, i;

		/* The way to each at its right, its mark before its word */
		for (i = 0; i < tv->n; i++) {
			const share_way to = tv->t[i].own ? WAY_OWN : tv->t[i].cable ? WAY_CABLE : WAY_WIFI;
			char way[80];

			way_text(to, tv->t[i].name, way, sizeof way);
			menu_glyph_meta_value(way_mark(to), way, value[i], sizeof value[i]);
			rows[n++] = (menu_row){ tv->t[i].name, value[i], true };
		}
		rows[n++] = MENU_RULE;
		rows[n++] = MENU_WAIT(T(S_SHARE_LOOKING_MORE));
		if (tv->app) rows[n++] = MENU_QUIET(tv->app_list);
		rows[n++] = MENU_QUIET(count);
		if (!tv->app && tv->port) rows[n++] = MENU_QUIET(T(S_SHARE_PORT_WHOLE));
		rows[n++] = MENU_NOTE(to_legend(false));
		tick_tint(a);
		draw_shelf(a);
		ui_scrim_k(a->r, 0, k);
		/* More near than the panel holds: the handhelds scroll, and the size
		 * and the hint keep still under them (pin_foot) */
		menu_draw_styled(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a), .pin_foot = true },
		                 T(S_SHARE_SEND_TO), rows, n, tv->sel);
		if (!present) return;
		plat_draw_osd(a->r);
		plat_present();
	}
}

/* Send To: the handhelds near, looked for until one is chosen. False when
 * the player left with B. */
static bool to_page(app *a, to_view *tv, target *out)
{
	wifi_net nets[WIFI_MAX_NETS];
	int lv, nn = 0;
	unsigned scan_at = 0;
	bool scanning = false, picked = false, first = true;
	/* The handheld under the cursor as the list was last drawn: the cursor
	 * finds its row again in the list built since, and A asks that one,
	 * never a row the player has not seen under the cursor */
	target held;
	bool drawn = false, seen;
	unsigned alone = plat_now_ms();      /* since when nobody is on the list */
	float k;

	share_look(true, self_name(), look_also());
	G.to_page = true;
	G.pages++;
	page_flush(a);
	lv = panel_open();
	for (;;) {
		page_key pk = page_input_guarded(a, NULL, true);
		unsigned now = plat_now_ms();

		if (pk == PK_GONE) break;
		tick_theme(a);
		/* A handheld's own network: a scan, and one again three seconds
		 * after the last one's results, while the page is looked at. Not
		 * before the page's first frame: the first one can bring the radio
		 * up, which blocks. */
		if (!first && G.radio && !desk_net()) {
			if (!scanning && (!scan_at || now - scan_at >= OWNNET_RESCAN_MS)) {
				G.looked = true;
				scanning = ownnet_scan_start();
				scan_at = now ? now : 1;
			} else if (scanning && ownnet_scan_poll() != 0) {
				nn = wifi_scan_take_named(SHARE_SSID_PREFIX, nets, WIFI_MAX_NETS);
				if (nn < 0) nn = 0;
				scanning = false;
				scan_at = now ? now : 1;
			}
		}
		first = false;
		to_sized(tv);
		tv->cable_ssh = tv->cable && dev_usb_keeps_cable();
		to_list(tv, nets, nn, drawn ? &held : NULL);
		if (tv->n) alone = now;
		tv->late = share_look_late(alone, now);
		if (pk == PK_B) { uisound_play(DS_SOUND_BACK); break; }
		if (pk == PK_X) {
			uisound_play(DS_SOUND_ACCEPT);
			to_details(a, tv);
			/* Nobody was asked meanwhile: that time is no looking */
			alone += plat_now_ms() - now;
			continue;
		}
		if (tv->n && (pk == PK_UP || pk == PK_DOWN))
			tv->sel = list_step_heard(a, pk == PK_UP ? IN_UP : IN_DOWN, tv->n, tv->sel);
		if (pk == PK_A) {
			if (!drawn) {
				uisound_play(DS_SOUND_DENY);
			} else {
				uisound_play(DS_SOUND_ACCEPT);
				*out = held;
				picked = true;
				to_count_begin(tv);   /* chosen as the page came: counted all the same */
				break;
			}
		}
		if (!panel_frame(a, lv, &k)) continue;
		seen = g_pframe.panel.alpha > 0.0f;
		to_draw(a, tv, k, true);
		drawn = tv->n > 0;
		if (drawn) held = tv->t[tv->sel];
		/* What goes is counted from the first frame that shows the page (the
		 * one it opens with draws nothing of it yet), as Storage measures a
		 * card while its page is up: a large folder keeps nobody waiting
		 * with no page */
		if (seen) to_count_begin(tv);
#ifdef ZYPEROS_DESK
		desk_note_focus(T(S_SHARE_SEND_TO), tv->n ? tv->sel : -1, tv->n ? tv->t[tv->sel].name : "");
#endif
		ui_frame_rest(8);
	}
	G.to_page = false;
	share_look(false, NULL, NULL);
	G.pages--;
	panel_close(a, lv, !a->running);
	page_flush(a);
	return picked && a->running;
}

/* A waiting page of Send To: its large line, the lines under it, the dots
 * and B's word; one frame */
static void wait_draw(app *a, const char *big, const char *line, const char *line2, const char *line3, str_id b_word,
                      float k)
{
	lp_view v = { 0 };

	v.big = big;
	v.lines[0] = line;
	v.lines[1] = line2;
	v.lines[2] = line3;
	v.dots = true;
	v.legend = legend1("B", b_word);
	lp_draw(a, T(S_SHARE_SEND_TO), &v, k, true);
}

/* The other one's own network joined with the code its Receive page shows,
 * typed on the number pad; then the handheld on it, asked for by name.
 * True once it answers there, its address in `t`. */
static bool own_join(app *a, target *t)
{
	char title[96], typed[OWNNET_CODE_LEN + 4] = "", code[OWNNET_CODE_LEN + 1], pass[OWNNET_PASS_MAX], big[96];
	char ip[32];
	unsigned t0;
	int lv;
	bool joined = false, there = false, left = false;
	float k;

	snprintf(title, sizeof title, T(S_LINK_CODE_ASK), t->name);
	if (keyboard_prompt_digits(a, title, typed, (int)sizeof typed, OWNNET_CODE_LEN) != KB_ACCEPT || !a->running) {
		page_flush(a);
		return false;
	}
	page_flush(a);
	if (!ownnet_code_typed(typed, code, sizeof code)) {
		say(TOASTART_HANDHELD, TOAST_WARNING, T(S_LINK_FAIL_CODE));
		return false;
	}
	ownnet_pass(code, pass, sizeof pass);
	snprintf(big, sizeof big, T(S_SHARE_JOINING), t->name);
	G.pages++;
	page_flush(a);
	lv = panel_open();
	/* One frame before the join's start, which forks the supplicant's client */
	draw_shelf(a);
	wait_draw(a, big, NULL, NULL, NULL, S_KEYHINT_STOP, 1.0f);
	G.looked = true;
	if (!wifi_join_temp(t->ssid, t->bssid, pass)) {
		G.pages--;
		panel_close(a, lv, false);
		say(TOASTART_WIFI_0, TOAST_FAILED, T(S_SHARE_JOIN_FAILED));
		return false;
	}
	G.joined = true;
	t0 = plat_now_ms();
	while (!there) {
		page_key pk = page_input(a);
		share_near near[SHARE_NEAR];
		int n, i;

		if (pk == PK_GONE) { left = true; break; }
		if (pk == PK_B) { uisound_play(DS_SOUND_BACK); left = true; break; }
		tick_theme(a);
		if (!joined) {
			int r = ownnet_join_poll(ip, sizeof ip);

			/* An address on its network only: the last network's can
			 * still be on the adapter while the new lease comes */
			if (r > 0 && ownnet_same(ip, CAPTIVE_ADDR)) {
				joined = true;
				share_look(true, self_name(), CAPTIVE_ADDR);
			}
		} else {
			n = share_near_list(near, SHARE_NEAR);
			for (i = 0; i < n; i++)
				if (!strcmp(near[i].addr, CAPTIVE_ADDR)) {
					snprintf(t->addr, sizeof t->addr, "%s", near[i].addr);
					snprintf(t->name, sizeof t->name, "%s", near[i].name);
					there = true;
				}
		}
		/* A wrong code and a handheld gone look the same to the
		 * supplicant: given up after a while */
		if (!there && plat_now_ms() - t0 >= OWNNET_JOIN_MS) break;
		if (!panel_frame(a, lv, &k)) continue;
		wait_draw(a, big, NULL, NULL, NULL, S_KEYHINT_STOP, k);
#ifdef ZYPEROS_DESK
		desk_note_focus(T(S_SHARE_SEND_TO), -1, "joining");
#endif
		ui_frame_rest(8);
	}
	share_look(false, NULL, NULL);
	G.pages--;
	panel_close(a, lv, !a->running);
	page_flush(a);
	if (there) return true;
	send_net_end();
	if (!left && a->running) say(TOASTART_WIFI_0, TOAST_FAILED, T(S_SHARE_JOIN_FAILED));
	return false;
}

/* The BIOS files the picked games' systems read, found in this card's Bios
 * folder: they go along where the other one lacks them (my pick) */
#define BIOS_MAX 16
static char g_bios_rel[BIOS_MAX][CFG_STR], g_bios_abs[BIOS_MAX][LIB_PATH + CFG_STR], g_bios_folder[BIOS_MAX][CFG_STR];

static int bios_of(app *a, share_bios *out)
{
	int n = 0, i, k;

	for (i = 0; i < P.n; i++) {
		const system_cfg *s = NULL;
		char names[CFG_STR * 2 + 2], *p, *save = NULL;

		for (k = 0; k < a->sys.count; k++)
			if (!strcmp(a->sys.systems[k].tag, P.p[i].tag)) s = &a->sys.systems[k];
		if (!s || (!s->disc_bios[0] && !s->type_bios[0])) continue;
		snprintf(names, sizeof names, "%s%s%s", s->disc_bios, s->disc_bios[0] && s->type_bios[0] ? "," : "",
		         s->type_bios);
		for (p = strtok_r(names, ",", &save); p && n < BIOS_MAX; p = strtok_r(NULL, ",", &save)) {
			struct stat st;
			bool have = false;

			for (k = 0; k < n; k++) if (!strcmp(g_bios_rel[k], p)) have = true;
			if (have) continue;
			snprintf(g_bios_abs[n], sizeof g_bios_abs[n], "%s/Bios/%s", P_CARD, p);
			if (stat(g_bios_abs[n], &st) != 0 || !S_ISREG(st.st_mode)) continue;
			snprintf(g_bios_rel[n], sizeof g_bios_rel[n], "%s", p);
			snprintf(g_bios_folder[n], sizeof g_bios_folder[n], "%s", P.p[i].folder);
			out[n] = (share_bios){ g_bios_rel[n], g_bios_abs[n], g_bios_folder[n] };
			n++;
		}
	}
	return n;
}

/* A picked game's files, as Delete Game's plan lists them (src/sendplan.h) */
static bool pick_files(const pick *p, sp_list *out)
{
	char saves[LIB_PATH + 16], states[LIB_PATH + 16];
	gd_card card;
	gd_game g;

	snprintf(saves, sizeof saves, "%s/Saves", P_CARD);
	snprintf(states, sizeof states, "%s/.zyperos", P_SHARED);
	/* No backups: the installer's of a save are this card's and stay here */
	card = (gd_card){ p->roms, saves, states, NULL, 0, false };
	g = (gd_game){ p->folder, p->tag, p->core, p->exts, p->file, p->name, p->dir };
	return sp_list_make(&card, &g, SP_GAME_AND_ART, out);
}

/* What is sent: the games picked on the shelf, or plain files and folders
 * by their paths on this card (Files' Send to a Handheld) */
typedef struct {
	const char *const *paths;
	int npaths;
	const char *app;            /* the app that asked for it, by its name; NULL for the player's own */
	share_card2 card;           /* the second card the paths were judged on */
} send_what;

/* Why a send of paths did not begin, in a plain line */
static const char *refusal_text(share_refusal why, char *buf, size_t n)
{
	switch (why) {
	case SHN_BUSY:  return share_busy_text();
	case SHN_PLACE: return T(S_SHARE_NO_PLACE);
	case SHN_NAME:  return T(S_SHARE_NO_NAME);
	case SHN_TWICE: return T(S_SHARE_NO_TWICE);
	case SHN_MANY:
		snprintf(buf, n, T(S_SHARE_NO_MANY), SHARE_GAMES, SHARE_FILES);
		return buf;
	case SHN_EMPTY: return T(S_SHARE_NO_EMPTY);
	default:        return T(S_SHARE_NO_READ);
	}
}

/* The picked games, or the paths, offered to `t`: false when the send
 * could not begin, `said` then the line that says why */
static bool send_begin(app *a, const target *t, const send_what *w, char *said, size_t sn)
{
	static sp_list lists[SHARE_GAMES];
	share_game games[SHARE_GAMES];
	share_bios bios[BIOS_MAX];
	int n = 0, nb, files = 0, i;
	bool ok;

	snprintf(said, sn, "%s", T(S_SHARE_PICK_NOT_THIS));
	if (w->paths) {
		share_refusal why = SHN_NONE;
		char buf[160];

		ok = share_send_paths(self_name(), t->name, t->addr, w->paths, w->npaths, &w->card, &why);
		if (!ok) snprintf(said, sn, "%s", refusal_text(why, buf, sizeof buf));
	} else {
		for (i = 0; i < P.n; i++) {
			if (!pick_files(&P.p[i], &lists[n])) continue;
			games[n] = (share_game){ P.p[i].title, P.p[i].folder, P.p[i].tag, P.p[i].file, &lists[n] };
			files += lists[n++].n;
		}
		nb = bios_of(a, bios);
		ok = n > 0 && share_send(self_name(), t->name, t->addr, games, n, bios, nb);
		for (i = 0; i < n; i++) sp_free(&lists[i]);
		/* Ports of some thousand files each: fewer in one send */
		if (!ok && files > SHARE_FILES) refusal_text(SHN_MANY, said, sn);
	}
	if (ok) {
		G.send_stop_here = false;
		G.send_items = w->paths != NULL;
		G.send_app = w->app != NULL;
		G.way = t->own ? WAY_THEIRS : t->cable ? WAY_CABLE : WAY_WIFI;
		snprintf(G.send_addr, sizeof G.send_addr, "%s", t->addr);
	}
	share_send_now(&G.sv);
	return ok;
}

typedef enum { ASK_TAKEN, ASK_NO, ASK_LEFT } ask_end;

/* Asking: the other one's player has the question. Taken, the page while
 * they move opens; Not Now and no answer are said; B stops asking. */
static ask_end asking_page(app *a, const target *t, to_view *tv)
{
	char big[96], line[160], count[96];
	ask_end end = ASK_LEFT;
	bool stopping = false;
	int lv;
	float k;

	snprintf(big, sizeof big, T(S_SHARE_ASKING), t->name);
	snprintf(line, sizeof line, T(S_SHARE_ASKING_LINE), t->name);
	G.pages++;
	page_flush(a);
	lv = panel_open();
	for (;;) {
		page_key pk = page_input(a);
		share_send_stage st;

		if (!a->running) break;
		tick_theme(a);
		share_send_now(&G.sv);
		st = G.sv.stage;
		/* B, or MENU closing every screen: it stops asking, and the page
		 * stays until its thread says it stopped */
		if ((pk == PK_B || pk == PK_GONE) && !stopping) {
			if (pk == PK_B) uisound_play(DS_SOUND_BACK);
			send_stop(true);
			stopping = true;
		}
		if (stopping) {
			if (st == SS_IDLE || st >= SS_DONE) break;
		} else if (send_moving(st) || st == SS_DONE) {
			end = ASK_TAKEN;
			break;
		} else if (st >= SS_STOPPED || st == SS_IDLE) {
			end = ASK_NO;
			break;
		}
		if (pk == PK_A) uisound_play(DS_SOUND_DENY);
		if (panel_frame(a, lv, &k)) {
			to_sized(tv);
			to_count(tv, count, sizeof count);
			wait_draw(a, big, line, tv->app ? tv->app_page : count, tv->app ? count : NULL, S_KEYHINT_STOP, k);
#ifdef ZYPEROS_DESK
			desk_note_focus(T(S_SHARE_SEND_TO), -1, "asking");
#endif
		}
		ui_frame_rest(8);
	}
	G.pages--;
	panel_close(a, lv, !a->running);
	page_flush(a);
	if (end == ASK_NO && a->running) {
		str_id why;
		unsigned now = plat_now_ms();
		toast_tone tone = TOAST_FAILED;

		/* Not Now is said once. The other one then answers this address
		 * busy for SHARE_GONE_MS, and a try inside that time ends with no
		 * answer: said as what it is, busy for a moment. */
		if (G.sv.stage == SS_REFUSED) {
			snprintf(G.no_addr, sizeof G.no_addr, "%s", t->addr);
			G.no_at = now ? now : 1;
			why = S_SHARE_SAID_NOT_NOW;
			tone = TOAST_PLAIN;      /* an answer, and nothing that failed */
		} else if (G.sv.stage == SS_FAILED && G.sv.why == SFL_REFUSED) {
			/* It answered: never "no answer" */
			why = S_SHARE_REFUSED_VERSION;
		} else if (G.no_at && now - G.no_at < SHARE_GONE_MS && !strcmp(G.no_addr, t->addr)) {
			why = S_SHARE_BUSY_THERE;
		} else {
			why = S_SHARE_NO_ANSWER;
		}
		share_send_forget();
		share_send_now(&G.sv);
		said_by(tone, t->name, why);
	} else if (end == ASK_LEFT) {
		share_send_forget();
		share_send_now(&G.sv);
	}
	return end;
}

/* What came of a send for an app, from the page's own copy of its end. A page
 * that left before one (the launcher closing) has only the rows that are in
 * to go by: the bytes then count a part of a file. */
static share_app_end app_end(const prog_view *v)
{
	bool some = v->stage >= PG_DONE && v->done > 0, all = v->stage == PG_DONE;
	int i;

	for (i = 0; i < v->nrows; i++) {
		const share_row *r = &v->rows[i];

		if (r->state == SF_IN) some = true;
		if (r->kind == SG_NO_ROOM || r->kind == SG_REFUSED || r->state == SF_LEFT) all = false;
	}
	return !some ? SHARE_APP_NONE : all ? SHARE_APP_SENT : SHARE_APP_PART;
}

/* The picked games sent: Send To, the other one's own network joined where
 * it made one, the question on it waited for, then the page while they
 * move. True when they went (or go on behind the shelf): the picks are done
 * with. `end` is what came of it, for an app. */
static bool send_flow(app *a, send_what *w, share_app_end *end)
{
	to_view tv = { 0 };
	bool went = false;

	*end = SHARE_APP_REFUSED;
	ended_finish(a, T(S_SHARE_SEND_TO));
	if (g_xs.on) { say(TOASTART_HANDHELD, TOAST_WARNING, T(S_SHARE_BUSY_TRANSFER)); return false; }
	share_send_now(&G.sv);
	if (G.sv.stage != SS_IDLE || share_recv_stage_now() > SR_LISTENING) {
		say(TOASTART_HANDHELD, TOAST_WARNING, share_busy_text());
		return false;
	}
	tv.cable = cable_can();
	tv.net_other = on_network(G.ssid, sizeof G.ssid) && !G.ssid[0];
	tv.cable_only = tv.cable && !G.radio && !on_network(G.ssid, sizeof G.ssid);
	if (!G.radio && !on_network(G.ssid, sizeof G.ssid) && !tv.cable) {
		say(TOASTART_WIFI_0, TOAST_WARNING, T(S_SHARE_WIFI_FIRST));
		return false;
	}
	if (w->paths) {
		/* The engine's word on the paths first: one it refuses ends this
		 * with no page to choose on, and no folder read */
		share_refusal why = share_paths_judge(w->paths, w->npaths, &w->card);
		char buf[160];

		if (why) {
			say(TOASTART_HANDHELD, TOAST_WARNING, refusal_text(why, buf, sizeof buf));
			return false;
		}
		tv.items = true;
		tv.games = w->npaths;
		tv.count = tv.paths = w->paths;
		if (w->app) to_app(a, &tv, w->app, w->paths, w->npaths);
	} else {
		tv.games = P.n;
		tv.bytes = P.bytes;
		tv.sized = true;
		for (tv.neach = 0; tv.neach < P.n; tv.neach++) {
			tv.each[tv.neach] = P.p[tv.neach].bytes;
			if (!strcmp(P.p[tv.neach].core, "port")) tv.port = true;
		}
	}
	*end = SHARE_APP_NONE;
	if (tv.cable_only && !dev_usb_cable_ask(a, NULL, NULL)) return false;
	/* The cable is this flow's from here to its end, and the games' after
	 * it while they go over it (cable_want) */
	G.cable_flow = true;
	while (a->running && !went) {
		target t;
		char said[200];
		ask_end e;

		if (!to_page(a, &tv, &t)) break;
		if (t.own && !own_join(a, &t)) continue;
		if (!send_begin(a, &t, w, said, sizeof said)) {
			*end = SHARE_APP_REFUSED;
			send_net_end();
			say(TOASTART_HANDHELD, TOAST_FAILED, said);
			break;
		}
		e = asking_page(a, &t, &tv);
		if (e == ASK_TAKEN) {
			went = true;
			st_sum_stop();
			progress_page(a, true);
			*end = app_end(&g_prog);
		} else {
			/* Not Now, no answer or B: off its network, the list again */
			send_net_end();
		}
	}
	st_sum_stop();
	if (!went) send_net_end();
	G.cable_flow = G.send_app = false;
	return went;
}

/* ---- the shelf in pick mode ------------------------------------------------ */

bool share_picking(void) { return P.on; }

static int pick_find(const char *tag, const char *file, int card, int sib)
{
	int i;

	for (i = 0; i < P.n; i++)
		if (P.p[i].card == card && P.p[i].sib == sib && !strcmp(P.p[i].tag, tag) && !strcmp(P.p[i].file, file)) return i;
	return -1;
}

static void pick_clear(void)
{
	P.n = 0;
	P.bytes = 0;
}

static void pick_leave(void)
{
	P.on = false;
	pick_clear();
	redraw_now();
}

bool share_can_send(app *a, int owner, const game_entry *g)
{
	const system_cfg *s = &a->sys.systems[owner];

	if (!g || g->folder || is_mp4(s) || !s->folder[0] || (is_port(s) && !ports_system(s))) return false;
	/* Nor an app, on its own shelf or among the Recents: an app comes from
	 * the store, and its folder is no game's */
	if (is_apps(s)) return false;
	if (pm_is_entry(a, owner, g) || pm_is_offer(a, owner, g) || splore_is_entry(a, owner, g)) return false;
	return true;
}

/* Why the last game asked about is none that can go (pick_of) */
static enum { PICK_READS, PICK_PORT_UNKNOWN, PICK_MANY } pick_why;

/* The game as a pick: its key copied, its files and its art counted. False
 * for one whose files its plan refuses. */
static bool pick_of(app *a, int owner, const game_entry *g, pick *p)
{
	const system_cfg *s = &a->sys.systems[owner];
	sp_list l;
	int n;

	memset(p, 0, sizeof *p);
	snprintf(p->tag, sizeof p->tag, "%s", s->tag);
	snprintf(p->folder, sizeof p->folder, "%s", game_folder(s, g));
	snprintf(p->roms, sizeof p->roms, "%s", game_roms_root(s, g));
	snprintf(p->core, sizeof p->core, "%s", s->core);
	snprintf(p->exts, sizeof p->exts, "%s", s->exts);
	snprintf(p->file, sizeof p->file, "%s", g->file);
	snprintf(p->name, sizeof p->name, "%s", g->name);
	snprintf(p->title, sizeof p->title, "%s", g->title);
	p->dir = g->dir;
	p->card = g->card;
	p->sib = g->sib;
	pick_why = PICK_READS;
	if (!pick_files(p, &l)) {
		if (l.why == GD_PORT_UNKNOWN) pick_why = PICK_PORT_UNKNOWN;
		fprintf(stderr, "share: %s cannot go: %s\n", p->file, l.bad);
		return false;
	}
	p->bytes = l.bytes;
	n = l.n;
	sp_free(&l);
	/* More files than an offer holds: a port of some thousand */
	if (n > SHARE_FILES) pick_why = PICK_MANY;
	return n > 0 && n <= SHARE_FILES;
}

/* Why this one cannot be picked or sent, in the player's words: PortMaster
 * stays on its handheld; a game or a port that can be sent and whose files
 * could not be listed says why; anything else (a folder, what MP4 plays,
 * Splore's entry) has the plain line */
static const char *not_this_text(app *a, int owner, const game_entry *g)
{
	if (g && !g->folder && (pm_is_entry(a, owner, g) || pm_is_offer(a, owner, g))) return T(S_SHARE_PICK_PORTMASTER);
	if (share_can_send(a, owner, g)) {
		static char many[160];

		if (pick_why == PICK_MANY) return refusal_text(SHN_MANY, many, sizeof many);
		return T(pick_why == PICK_PORT_UNKNOWN ? S_SHARE_PICK_PORT_UNKNOWN : S_SHARE_PICK_NO_FILES);
	}
	return T(S_SHARE_PICK_NOT_THIS);
}

/* Y or A on a game: picked, or its pick taken off */
static void pick_toggle(app *a, int owner, const game_entry *g)
{
	const system_cfg *s = &a->sys.systems[owner];
	int at = share_can_send(a, owner, g) ? pick_find(s->tag, g->file, g->card, g->sib) : -1;
	char line[160];

	if (at >= 0) {
		P.bytes -= P.p[at].bytes;
		memmove(&P.p[at], &P.p[at + 1], (size_t)(P.n - at - 1) * sizeof P.p[0]);
		P.n--;
		uisound_play(DS_SOUND_BACK);
	} else if (!share_can_send(a, owner, g) || (P.n < SHARE_GAMES && !pick_of(a, owner, g, &P.p[P.n]))) {
		uisound_play(DS_SOUND_DENY);
		hometoast_sentences(TOASTART_HANDHELD, TOAST_WARNING, not_this_text(a, owner, g), true);
	} else if (P.n >= SHARE_GAMES) {
		snprintf(line, sizeof line, T(S_SHARE_PICK_FULL), SHARE_GAMES);
		uisound_play(DS_SOUND_DENY);
		hometoast_sentences(TOASTART_HANDHELD, TOAST_WARNING, line, true);
	} else {
		P.bytes += P.p[P.n].bytes;
		P.n++;
		uisound_play(DS_SOUND_ACCEPT);
	}
	redraw_now();
}

/* START: the picked games sent; none picked says no */
static void pick_send(app *a)
{
	share_app_end end;

	if (!P.n) {
		uisound_play(DS_SOUND_DENY);
		return;
	}
	uisound_play(DS_SOUND_ACCEPT);
	if (send_flow(a, &(send_what){ 0 }, &end)) pick_leave();
	redraw_now();
}

bool share_pick_keys(app *a)
{
	sysview *v = &a->view[a->sys_cursor];
	const game_entry *g;

	if (!P.on || v->list.count <= 0) return false;
	g = sv_game(v, v->cursor);
	if (a->in.pressed[IN_START] && !a->in.down[IN_MENU] && !a->in.down[IN_SELECT]) {
		pick_send(a);
		return true;
	}
	/* X is the game's details, as on every shelf, and no folder's (the
	 * shelf's own keys, after these) */
	if ((a->in.pressed[IN_Y] || a->in.pressed[IN_ACCEPT]) && !g->folder) {
		pick_toggle(a, shelf_owner(a, a->sys_cursor, v->cursor), g);
		return true;
	}
	return false;
}

bool share_pick_home_keys(app *a)
{
	if (!P.on) return false;
	if (a->in.pressed[IN_START] && !a->in.down[IN_MENU] && !a->in.down[IN_SELECT]) {
		pick_send(a);
		return true;
	}
	/* B leaves pick mode, asked first while games are picked: they were
	 * found one at a time, on as many shelves as it took */
	if (a->in.pressed[IN_BACK]) {
		uisound_play(DS_SOUND_BACK);
		if (P.n) {
			char words[256];

			cq_text(CQ_SHARE_LEAVE, words, sizeof words);
			if (!confirm_ask(a, CQ_SHARE_LEAVE, words)) {
				redraw_now();
				return true;
			}
		}
		pick_leave();
		return true;
	}
	/* MP4's shelves hold no game, nor does Album, nor Apps, whose keys are
	 * an app's own (src/apps_screen.h) */
	if (a->in.pressed[IN_ACCEPT] && (is_mp4(&a->sys.systems[a->sys_cursor]) || shots_shelf(a, a->sys_cursor) ||
	                                 is_apps(&a->sys.systems[a->sys_cursor]))) {
		uisound_play(DS_SOUND_DENY);
		return true;
	}
	return false;
}

void share_pick_follow(app *a, int owner, const char *file, int card, int sib, const game_entry *now)
{
	int at = P.on ? pick_find(a->sys.systems[owner].tag, file, card, sib) : -1;

	if (at < 0) return;
	P.bytes -= P.p[at].bytes;
	if (now && pick_of(a, owner, now, &P.p[at])) {
		P.bytes += P.p[at].bytes;
	} else {
		memmove(&P.p[at], &P.p[at + 1], (size_t)(P.n - at - 1) * sizeof P.p[0]);
		P.n--;
	}
	redraw_now();
}

int share_pick_badge(void *ctx, int i)
{
	app *a = ctx;
	sysview *v = &a->view[a->sys_cursor];
	const game_entry *g;
	int owner;

	if (!P.on || i < 0 || i >= v->list.count) return AB_NONE;
	/* A shot's made-up picks: the game under the cursor and the one after */
	if (G.shot) return P.n && (i == v->cursor || i == (v->cursor + 1) % v->list.count) ? AB_PICKED : AB_NONE;
	g = sv_game(v, i);
	if (g->folder) return AB_NONE;
	owner = shelf_owner(a, a->sys_cursor, i);
	return pick_find(a->sys.systems[owner].tag, g->file, g->card, g->sib) >= 0 ? AB_PICKED : AB_NONE;
}

/* A's word beside the focused game in pick mode: it ticks the game, or
 * takes the tick off; "" on what cannot be sent, where A says no and why; NULL
 * on a folder, which A opens as ever */
const char *share_pick_a_word(app *a)
{
	sysview *v = &a->view[a->sys_cursor];

	if (!P.on || v->list.count <= 0 || v->cursor < 0 || v->cursor >= v->list.count) return NULL;
	if (sv_game(v, v->cursor)->folder) return NULL;
	if (!share_can_send(a, shelf_owner(a, a->sys_cursor, v->cursor), sv_game(v, v->cursor))) return "";
	return T(share_pick_badge(a, v->cursor) == AB_PICKED ? S_SHARE_HINT_UNPICK : S_SHARE_HINT_PICK);
}

int share_pick_foot(app *a, key_hint *h, int max, bool a_here)
{
	const char *word = share_pick_a_word(a);
	int n = 0;

	if (max < 3) return 0;
	if (a_here && a->view[a->sys_cursor].list.count > 0 && (!word || *word))
		h[n++] = (key_hint){ "A", word ? word : T(S_GAMES_OPEN) };
	h[n++] = (key_hint){ "START", T(S_SHARE_HINT_SEND) };
	h[n++] = (key_hint){ "B", T(S_SHARE_HINT_BACK) };
	return n;
}

/* The pill: Send's mark and "3 picked · 412 MB" on a surface slab with an
 * edge ring, in the top bar between the clock and the battery. Drawn after
 * the bar, whose marks it stays clear of on both sides. */
void share_pick_draw(app *a)
{
	const ds_theme *t = theme();
	TTF_Font *f = page_font(PAGE_TOPBAR);
	const int h = DS_TOPBAR_PILL, mark = DS_TYPE_TOPBAR, pad = DS_GRID_GAP, gap = DS_HINT_GAP, ring = DS_BADGE_RING;
	const int mid = ZYPEROS_SCREEN_W / 2, right = g_corner_box.w ? g_corner_box.x : TOPBAR_RIGHT;
	char text[96], fit[LB_LINE], sz[24];
	SDL_Rect q;
	int at0 = 0, at1 = 0;
	float over, k;

	if (!P.on) return;
	if (P.n) {
		bytes_text(P.bytes, sz, sizeof sz);
		snprintf(text, sizeof text, TN(S_SHARE_PICK_COUNT, P.n), P.n, sz);
	} else {
		snprintf(text, sizeof text, "%s", T(S_SHARE_PICK_NONE));
	}
	ui_fit_text(f, text, fit, sizeof fit, 2 * (right - pad - mid) - 2 * pad - mark - gap);
	q.w = pad + mark + gap + ui_text_width(f, fit) + pad;
	q.h = h;
	q.x = mid - q.w / 2;
	q.y = TOPBAR_MID - h / 2;
	/* It goes as a toast comes over it, as the clock does */
	over = hometoast_over_bar(&at0, &at1);
	k = toast_aside(q.x - ring, q.x + q.w + ring, at0, at1, over);
	if (k <= 0.0f) return;
	const Uint8 alpha = (Uint8)lroundf(255.0f * k);
	ui_round_rect(a->r, &(SDL_Rect){ q.x - ring, q.y - ring, q.w + 2 * ring, q.h + 2 * ring }, h / 2 + ring,
	              ui_col(t->edge, alpha));
	ui_round_rect(a->r, &q, h / 2, ui_col(t->surface, alpha));
	ui_glyph_draw(a->r, UI_GLYPH_SEND, q.x + pad + mark / 2, TOPBAR_MID, mark, ui_col(t->text_soft, alpha));
	ui_text(a->r, f, fit, q.x + pad + mark + gap, ui_cap_y(f, TOPBAR_MID), -1, ui_col(t->text, alpha));
}

/* A game's details: Send To with that one game, the picks of the shelf's
 * pick mode put aside meanwhile */
void share_send_one(app *a, int owner, const game_entry *g)
{
	static pick kept[SHARE_GAMES];
	static pick one;
	unsigned long long kept_bytes = P.bytes;
	int kept_n = P.n;
	share_app_end end;

	if (!share_can_send(a, owner, g) || !pick_of(a, owner, g, &one)) {
		say(TOASTART_HANDHELD, TOAST_WARNING, not_this_text(a, owner, g));
		return;
	}
	memcpy(kept, P.p, sizeof kept);
	P.p[0] = one;
	P.n = 1;
	P.bytes = one.bytes;
	send_flow(a, &(send_what){ 0 }, &end);
	memcpy(P.p, kept, sizeof kept);
	P.n = kept_n;
	P.bytes = kept_bytes;
}

/* ---- plain files and folders (Files' Send to a Handheld) ------------------- */

bool share_send_paths_flow(app *a, const char *const *paths, int n)
{
	send_what w = { .paths = paths, .npaths = n };
	share_app_end end;

	if (!paths || n <= 0) return false;
	return send_flow(a, &w, &end);
}

/* The paths `file` holds, a zero byte between them, in memory of their own
 * (`*text`, the caller's to free) and each by its start in `paths`: how many,
 * 0 for a file that cannot be read whole, holds nothing or more than
 * SHARE_APP_PATHS, or has one that is not absolute. */
static int app_paths(const char *file, char **text, const char *paths[SHARE_APP_PATHS])
{
	/* No path the engine takes is as long as this */
	const size_t cap = (size_t)SHARE_APP_PATHS * PATH_MAX;
	FILE *f = fopen(file, "rb");
	size_t len, at;
	bool whole;
	int n = 0;

	*text = NULL;
	if (!f) return 0;
	if ((*text = malloc(cap + 1))) {
		len = fread(*text, 1, cap, f);
		whole = !ferror(f) && fgetc(f) == EOF;
	}
	fclose(f);
	if (!*text || !whole) return 0;
	(*text)[len] = '\0';
	for (at = 0; at < len; at += strlen(*text + at) + 1) {
		if (n == SHARE_APP_PATHS || (*text)[at] != '/') return 0;
		paths[n++] = *text + at;
	}
	return n;
}

share_app_end share_send_app_flow(app *a, const char *app_name, const char *file)
{
	const char *paths[SHARE_APP_PATHS];
	share_app_end end = SHARE_APP_REFUSED;
	char *text;
	int n = app_paths(file, &text, paths);

	if (n) {
		/* MENU on these pages closes them alone, not a menu of the app's */
		g_menu_closing = false;
		/* The loop was the app's: what is known of the radio and the network
		 * is from before it */
		share_tick(a, false);
		send_flow(a, &(send_what){ .paths = paths, .npaths = n, .app = app_name }, &end);
		g_menu_closing = false;
		/* The app has the loop again, as a game has: nothing answers another
		 * handheld, and the port is left as it was (share_before_game) */
		share_recv_listen(false, NULL);
		cable_leave();
	} else {
		fprintf(stderr, "share: what %s asks to send is no list of paths: refused\n", app_name);
	}
	free(text);
	return end;
}

void share_send_file_set(const char *file)
{
	G.send_file = file;
	G.send_file_app = NULL;
}

void share_send_app_set(const char *app_name, const char *file)
{
	G.send_file = file;
	G.send_file_app = app_name;
}

/* --share-send FILE: its lines, a path each, sent as share_send_paths_flow
 * sends them; --share-send-app NAME FILE: share_send_app_flow, its end said */
static void send_file_flow(app *a, const char *file, const char *app_name)
{
	static const char *const END[] = {
		[SHARE_APP_SENT] = "sent", [SHARE_APP_PART] = "part", [SHARE_APP_NONE] = "none", [SHARE_APP_REFUSED] = "refused",
	};
	static char line[SHARE_GAMES][LIB_PATH * 2];
	const char *paths[SHARE_GAMES];
	FILE *f;
	int n = 0;

	if (app_name) {
		fprintf(stderr, "share: --share-send-app: %s\n", END[share_send_app_flow(a, app_name, file)]);
		return;
	}
	if (!(f = fopen(file, "r"))) {
		fprintf(stderr, "share: --share-send: %s cannot be read\n", file);
		return;
	}
	while (n < SHARE_GAMES && fgets(line[n], sizeof line[n], f)) {
		line[n][strcspn(line[n], "\r\n")] = '\0';
		if (!line[n][0]) continue;
		paths[n] = line[n];
		n++;
	}
	fclose(f);
	fprintf(stderr, "share: --share-send: %d paths from %s\n", n, file);
	share_send_paths_flow(a, paths, n);
}

/* ---- the Share Games page -------------------------------------------------- */

static const int PAGE_MARKS[2] = { DS_PIXELMARK_SEND, DS_PIXELMARK_RECEIVE };

/* A mark and one word a tile, and under them one line for the tile in focus */
static void page_draw(app *a, int sel, float k)
{
	menu_row rows[5];

	rows[0] = (menu_row){ T(S_SHARE_SEND), NULL, true };
	rows[1] = (menu_row){ T(S_SHARE_RECEIVE), NULL, true };
	rows[2] = MENU_NOTE(NULL);
	rows[3] = MENU_NOTE(T(sel ? S_SHARE_RECEIVE_WAIT : S_SHARE_PICK_NONE));
	rows[4] = MENU_NOTE(tiles_hints(T(S_KEYHINT_CLOSE_TILES)));
	tick_tint(a);
	draw_shelf(a);
	ui_scrim_k(a->r, 0, k);
	tiles_show(a, PANEL_TILES, T(S_SHARE_ROW), rows, 5, PAGE_MARKS, 2, sel);
}

bool share_row_open(app *a)
{
	bool sender = false, held = false, pick = false;
	int lv, sel = 0;
	float k;

	if (!share_row_live()) {
		say(TOASTART_WIFI_0, TOAST_WARNING, T(S_SHARE_NEEDS_NET_WHY));
		return false;
	}
	/* Games move: A opens their page */
	if (moving_pct(&sender, &held) >= 0) {
		uisound_play(DS_SOUND_ACCEPT);
		if (sender) G.send_bg = false;
		else G.recv_bg = false;
		progress_page(a, sender);
		return false;
	}
	G.pages++;
	page_flush(a);
	lv = panel_open();
	for (;;) {
		page_key pk = page_input(a);

		if (pk == PK_GONE) break;
		if (pk == PK_B) { uisound_play(DS_SOUND_BACK); break; }
		if (pk == PK_LEFT || pk == PK_RIGHT) {
			int to = pk == PK_LEFT ? 0 : 1;

			step_sound(a, pk == PK_LEFT ? IN_LEFT : IN_RIGHT, sel, to);
			sel = to;
		}
		if (pk == PK_A && sel == 0) {
			/* Send: the shelf in pick mode, MENU closing for it */
			if (g_xs.on) { say(TOASTART_HANDHELD, TOAST_WARNING, T(S_SHARE_BUSY_TRANSFER)); continue; }
			uisound_play(DS_SOUND_ACCEPT);
			pick = true;
			break;
		}
		if (pk == PK_A) {
			uisound_play(DS_SOUND_ACCEPT);
			G.pages--;
			recv_page(a);
			G.pages++;
			if (!a->running || g_menu_closing) break;
			page_flush(a);
			continue;
		}
		if (!panel_frame(a, lv, &k)) continue;
		tick_theme(a);
		page_draw(a, sel, k);
#ifdef ZYPEROS_DESK
		desk_note_focus(T(S_SHARE_ROW), sel, T(sel ? S_SHARE_RECEIVE : S_SHARE_SEND));
#endif
		plat_draw_osd(a->r);
		plat_present();
		ui_frame_rest(8);
	}
	G.pages--;
	panel_close(a, lv, !a->running);
	page_flush(a);
	if (pick) P.on = true;
	return pick;
}

/* ---- shots ------------------------------------------------------------------ */

void share_shot_set(const char *kind)
{
	G.shot = kind;
	G.radio = G.network = strcmp(kind, "value-needs-wifi") != 0 && strcmp(kind, "needs-wifi") != 0;
	if (!strcmp(kind, "pick") || !strcmp(kind, "pick-none") || !strcmp(kind, "pick-full") ||
	    !strcmp(kind, "pick-not-this") || !strcmp(kind, "pick-port") || !strcmp(kind, "pick-no-files")) {
		P.on = true;
		if (strcmp(kind, "pick-none")) {
			P.n = 3;
			P.bytes = 412000000ull;
		}
	}
}

/* What an app asks to send, made up: two short names, then one that no line
 * takes, then two more: "Trip, notes.txt and 1 more" of the first three, "and
 * 3 more" of them all */
static const char *const SHOT_APP[] = {
	"/Trip", "/notes.txt",
	"/The summer by the sea, every picture of it, from the first morning on the ferry to the last evening on the pier",
	"/Albums", "/Manuals",
};

/* What Send To's Details lists in a shot, over the shelf: an app's three
 * things with the last not counted yet, or picked games, more than fit in
 * to-details-many */
static void shot_details(app *a, const char *k)
{
	static const char *const GAMES[] = { "Moss Knight", "Ember Vale", "Harbor Lights", "Lumen Drift" };
	static to_view tv;
	menu_row rows[SHARE_GAMES];
	const char *heading;
	int n, i;

	memset(&tv, 0, sizeof tv);
	if (!strcmp(k, "to-details-app")) {
		tv.paths = SHOT_APP;
		tv.games = 3;
		tv.neach = 2;
	} else {
		tv.games = tv.neach = !strcmp(k, "to-details-many") ? 20 : 3;
		for (i = 0; i < tv.games; i++) {
			if (i < 4) snprintf(P.p[i].title, sizeof P.p[i].title, "%s", GAMES[i]);
			else snprintf(P.p[i].title, sizeof P.p[i].title, "%s %d", GAMES[i % 4], i / 4 + 1);
		}
	}
	for (i = 0; i < tv.neach; i++) tv.each[i] = 12600000ull * (unsigned)(i * i + 1);
	n = details_build(&tv, rows, SHARE_GAMES, &heading);
	tick_tint(a);
	draw_shelf(a);
	ui_scrim(a->r, 0);
	panel_show(a, PANEL_MENU, heading, rows, n, 0, menu_std_width(a), MENU_ZYPEROS, NULL, false, 0, NULL);
}

static share_row shot_row(const char *title, const char *folder, share_game_kind kind, share_file_state state,
                          unsigned long long bytes, unsigned long long done)
{
	share_row r;

	memset(&r, 0, sizeof r);
	snprintf(r.title, sizeof r.title, "%s", title);
	snprintf(r.folder, sizeof r.folder, "%s", folder);
	r.kind = kind;
	r.state = state;
	r.bytes = bytes;
	r.done = done;
	return r;
}

/* A made-up send or receive, as far as `k` says: three games and a BIOS
 * file that move, and two games the other one has already */
static void shot_prog(prog_view *v, bool sender, const char *k)
{
	bool held = strstr(k, "held") != NULL, done = !strncmp(k, "sent", 4) || !strncmp(k, "received", 8);
	bool stopped = !strncmp(k, "stopped", 7), nothing = !strcmp(k, "nothing");
	bool one = !strcmp(k, "received-one") || !strcmp(k, "received-item-one"), items = strstr(k, "item") != NULL;
	int i;

	memset(v, 0, sizeof *v);
	v->sender = sender;
	snprintf(v->other, sizeof v->other, "%s", sender ? "Brick 0C11" : "Pixel 2 7F2A");
	v->way = strstr(k, "cable") ? WAY_CABLE : WAY_WIFI;
	v->rows[0] = shot_row("Lumen Drift", "Game Boy Advance", SG_SAME, SF_SKIPPED, 9400000ull, 0);
	v->rows[1] = shot_row("Moss Knight", "Game Boy Advance", SG_NEW, SF_IN, 12600000ull, 12600000ull);
	v->rows[2] = shot_row("Ember Vale", "PlayStation", SG_NEW, SF_MOVING, 1120000000ull, 753000000ull);
	v->rows[3] = shot_row("Sky Tide", "Game Boy Advance", SG_OTHER, SF_SKIPPED, 7800000ull, 0);
	v->rows[4] = shot_row("Harbor Lights", "SNES", SG_NEW, SF_WAIT, 3100000ull, 0);
	v->rows[5] = shot_row("scph5501.bin", "PlayStation", SG_BIOS, SF_WAIT, 524288ull, 0);
	v->nrows = 6;
	/* Plain files and folders: three items, each to its place */
	if (items) {
		v->items = true;
		v->rows[0] = shot_row("notes.txt", "", SG_SAME, SF_SKIPPED, 4000ull, 0);
		v->rows[1] = shot_row("Trip", "", SG_NEW, SF_IN, 12600000ull, 12600000ull);
		v->rows[2] = shot_row("Albums", "", SG_NEW, SF_MOVING, 1120000000ull, 753000000ull);
		v->rows[3] = shot_row("Moss Knight.gba", "", SG_OTHER, SF_SKIPPED, 7800000ull, 0);
		v->rows[4] = shot_row("Manuals", "", SG_NEW, SF_WAIT, 3100000ull, 0);
		v->rows[5] = shot_row("old.sh", "", SG_REFUSED, SF_SKIPPED, 524288ull, 0);
	}
	v->cur = 2;
	v->total = 12600000ull + 1120000000ull + 3100000ull + 524288ull;
	v->done = 12600000ull + 753000000ull;
	v->rate = 2900000u;
	v->stage = held ? PG_HELD : PG_MOVING;
	if (!strcmp(k, "sending-theirs")) v->way = WAY_THEIRS;
	/* sending-one: the other one has one of them already */
	if (!strcmp(k, "sending-one")) {
		v->rows[3].kind = SG_NEW;
		v->rows[3].state = SF_WAIT;
	}
	if (!strcmp(k, "sending-back")) {
		v->note = true;
		v->note_from = 753000000ull;
	}
	if (done || stopped || nothing) {
		v->cur = -1;
		v->stage = stopped ? PG_STOPPED : PG_DONE;
		v->there = !strcmp(k, "stopped-there");
		for (i = 0; i < v->nrows; i++) {
			share_row *r = &v->rows[i];

			if (r->kind != SG_NEW && r->kind != SG_BIOS) continue;
			if (nothing || (stopped && i > 1) || (one && i > 1)) r->state = SF_LEFT;
			else r->state = SF_IN;
			r->done = r->state == SF_IN ? r->bytes : 0;
		}
		v->done = 0;
		for (i = 0; i < v->nrows; i++) if (v->rows[i].state == SF_IN) v->done += v->rows[i].done;
		if (done && !one) v->done = v->total;
	}
}

static void shot_offer(offer_view *o, const char *k)
{
	memset(o, 0, sizeof *o);
	snprintf(o->from, sizeof o->from, "%s", "Pixel 2 7F2A");
	/* Three games that come and a BIOS file, one that is here already and
	 * one that is here in another copy */
	o->rows[0] = shot_row("Lumen Drift", "Game Boy Advance", SG_SAME, SF_WAIT, 9400000ull, 0);
	o->rows[1] = shot_row("Moss Knight", "Game Boy Advance", SG_NEW, SF_WAIT, 12600000ull, 0);
	o->rows[2] = shot_row("Ember Vale", "PlayStation", SG_NEW, SF_WAIT, 1120000000ull, 0);
	o->rows[3] = shot_row("Sky Tide", "Game Boy Advance", SG_OTHER, SF_WAIT, 7800000ull, 0);
	o->rows[4] = shot_row("Harbor Lights", "SNES", SG_NEW, SF_WAIT, 3100000ull, 0);
	o->rows[5] = shot_row("scph5501.bin", "PlayStation", SG_BIOS, SF_WAIT, 524288ull, 0);
	o->nrows = 6;
	o->take = 12600000ull + 1120000000ull + 3100000ull + 524288ull;
	o->free = 9800000000ull;
	/* offer-card: the cursor on Card, on the second one; offer-card-more:
	 * on Not Now, with more rows than fit; offer-files-card: plain items */
	if (!strncmp(k, "offer-card", 10) || !strcmp(k, "offer-files-card")) o->two = true;
	if (!strcmp(k, "offer-card")) {
		o->card = 1;
		o->free = 76800000000ull;
	}
	if (!strcmp(k, "offer-cable")) o->way = WAY_CABLE;
	/* Plain files and folders: to Received, or each to a folder of its own */
	if (!strncmp(k, "offer-files", 11)) {
		o->rows[0] = shot_row("Trip", "", SG_NEW, SF_WAIT, 12600000ull, 0);
		o->rows[1] = shot_row("notes.txt", "", SG_SAME, SF_WAIT, 4000ull, 0);
		o->rows[2] = shot_row("Manuals", "", SG_NEW, SF_WAIT, 3100000ull, 0);
		o->nrows = 3;
		snprintf(o->rows[0].place, sizeof o->rows[0].place, "received");
		snprintf(o->rows[1].place, sizeof o->rows[1].place, "received");
		snprintf(o->rows[2].place, sizeof o->rows[2].place, "%s",
		         !strcmp(k, "offer-files-several") ? "roms/Game Boy Advance" : "received");
		if (!strcmp(k, "offer-files-roms"))
			for (int i = 0; i < 3; i++) snprintf(o->rows[i].place, sizeof o->rows[i].place, "roms/Game Boy Advance");
		o->take = 15700000ull;
	}
	/* A port alone, one among games, two of them, and one whose name is
	 * longer than a line, with a Card row */
	if (!strncmp(k, "offer-port", 10)) {
		o->rows[0] = shot_row("Moss Knight", "Game Boy Advance", SG_NEW, SF_WAIT, 12600000ull, 0);
		o->rows[1] = shot_row("Paper Boats", "Ports", SG_NEW, SF_WAIT, 84000000ull, 0);
		o->rows[2] = shot_row("Cave Runner", "Ports", SG_NEW, SF_WAIT, 48000000ull, 0);
		o->nrows = !strcmp(k, "offer-ports") ? 3 : 2;
		if (!strcmp(k, "offer-port")) {
			o->rows[0] = o->rows[1];
			o->nrows = 1;
		}
		if (!strcmp(k, "offer-port-long")) {
			o->two = true;
			o->rows[1] = shot_row("The Lighthouse Keeper's Daughter and the Paper Boats of the Northern Harbor",
			                      "Ports", SG_NEW, SF_WAIT, 84000000ull, 0);
		}
		o->take = 0;
		for (int i = 0; i < o->nrows; i++) o->take += o->rows[i].bytes;
	}
	/* A port on a handheld that runs none, and a file under Bios that is no
	 * system's BIOS: no place here */
	if (!strcmp(k, "offer-refused")) {
		o->rows[2] = shot_row("Cave Runner", "Ports", SG_REFUSED, SF_WAIT, 48000000ull, 0);
		o->rows[5] = shot_row("pico8_64", "PICO-8", SG_REFUSED, SF_WAIT, 1900000ull, 0);
		o->take = 12600000ull + 3100000ull;
	}
	/* More rows than fit, one still compared and one without room */
	if (!strcmp(k, "offer-more") || !strcmp(k, "offer-card-more")) {
		o->rows[2].kind = SG_CHECKING;
		o->rows[4].kind = SG_NO_ROOM;
		o->rows[6] = shot_row("Pocket Comet", "Game Boy Advance", SG_NEW, SF_WAIT, 6100000ull, 0);
		o->rows[7] = shot_row("Tin Rocket", "SNES", SG_NEW, SF_WAIT, 2100000ull, 0);
		o->nrows = 8;
	}
	/* One game comes and one is here */
	if (!strcmp(k, "offer-one")) {
		o->nrows = 2;
		o->take = 12600000ull;
	}
}

/* A made-up offer's layout, for check-confirm (--confirm-fit): the offer
 * `kind`, on a handheld with two cards */
void share_shot_offer_lay(const char *kind, ds_answers_lay *ans, int *rows, int *rule, int *keys)
{
	static offer_view o;
	static offer_rows b;
	const ds_page_frame pf = ds_page_frame_of(true);
	const ds_answers words = offer_answers(0, 0.0f);
	offer_lay l;

	shot_offer(&o, kind);
	o.two = true;
	offer_build(&o, &b);
	offer_place(&pf, &b, &words, &l);
	*ans = l.ans;
	*rows = l.rows;
	*rule = l.rule;
	*keys = l.keys;
}

/* `n` made-up handhelds on Send To's list */
static void shot_near(to_view *tv, int n)
{
	static const char *const names[] = { "Brick 0C11", "R36S 1A2B", "Pixel 2 7F2A" };
	int i;

	tv->n = n < SHARE_NEAR * 2 ? n : SHARE_NEAR * 2;
	for (i = 0; i < tv->n; i++) snprintf(tv->t[i].name, sizeof tv->t[i].name, "%s", names[i % 3]);
}

static struct {
	bool seen[SHARE_NEAR * 2 + 5];
	int rows;       /* one past the last row drawn */
} g_fit;

static void fit_row(int row, int y, int h, int top, int bottom)
{
	if (row >= g_fit.rows) g_fit.rows = row + 1;
	if (y >= top && y + h <= bottom && y >= 0 && y + h <= ZYPEROS_SCREEN_H) g_fit.seen[row] = true;
}

/* --sendto-fit: Send To with 1 to as many handhelds as it lists, in every
 * language, the cursor walked down, round and back up. A line a list: at how
 * many of those places the cursor's row was not seen whole, and at how many a
 * row under the handhelds (the rule, the size, the key hints) was not. */
void share_fit_report(app *a)
{
	static const char *const what[] = { "games", "port", "app" };
	static const int near[] = { 1, 3, 4, 8, SHARE_NEAR * 2 };
	lang was = i18n_lang();
	int l, w, c;

	g_menu_row_seen = fit_row;
	for (l = 0; l < LANG_COUNT; l++) {
		i18n_set((lang)l);
		for (w = 0; w < 3; w++) {
			for (c = 0; c < (int)(sizeof near / sizeof near[0]); c++) {
				static to_view tv;
				int n = near[c], step, lost = 0, foot = 0, rows = 0;

				memset(&tv, 0, sizeof tv);
				tv.games = 3;
				tv.bytes = 1200000000ull;
				tv.sized = true;
				tv.port = w == 1;
				if (w == 2) {
					tv.items = true;
					to_app(a, &tv, "Files", SHOT_APP, 3);
				}
				shot_near(&tv, n);
				g_menu_epoch++;   /* a list not seen yet */
				/* down the list, round to its top, and back up it */
				for (step = 0; step <= 2 * n + 1; step++) {
					int i;

					tv.sel = step <= n ? step % n : (2 * n + 1 - step) % n;
					memset(&g_fit, 0, sizeof g_fit);
					to_draw(a, &tv, 1.0f, false);
					if (!g_fit.seen[tv.sel]) lost++;
					/* the rule, "looking for more", what goes, the
					 * size, a port's line and the hint */
					rows = n + 4 + (tv.app || tv.port);
					for (i = n; i < rows; i++)
						if (!g_fit.seen[i]) break;
					if (i < rows || g_fit.rows > rows) foot++;
				}
				fprintf(stderr, "sendto-fit: %s %s n=%d places=%d lost=%d foot=%d\n", lang_code((lang)l), what[w],
				        n, 2 * n + 2, lost, foot);
			}
		}
	}
	g_menu_row_seen = NULL;
	i18n_set(was);
}

bool share_shot(app *a, const char *k)
{
	static prog_view pv;
	static offer_view ov;
	char big[160], line[200], count[96];

	if (!k || !strncmp(k, "value-", 6)) return false;
	/* The shelf in pick mode: the pill over it (the badges and the foot
	 * are the shelf's own draw) */
	if (!strcmp(k, "pick") || !strcmp(k, "pick-none")) {
		share_pick_draw(a);
		return true;
	}
	if (!strcmp(k, "pick-full") || !strcmp(k, "pick-not-this") || !strcmp(k, "pick-port") || !strcmp(k, "pick-no-files")) {
		snprintf(line, sizeof line, T(S_SHARE_PICK_FULL), SHARE_GAMES);
		hometoast_sentences(TOASTART_HANDHELD, TOAST_WARNING,
		              !strcmp(k, "pick-full") ? line : !strcmp(k, "pick-port") ? T(S_SHARE_PICK_PORTMASTER) :
		              !strcmp(k, "pick-no-files") ? T(S_SHARE_PICK_NO_FILES) : T(S_SHARE_PICK_NOT_THIS), true);
		share_pick_draw(a);
		return true;
	}
	if (!strncmp(k, "popup-", 6)) {
		/* popup-from-one, popup-item-one: one game, one item */
		int n = strstr(k, "-one") ? 1 : 2;

		if (!strcmp(k, "popup-sent")) snprintf(line, sizeof line, T(S_SHARE_SENT_TO), "Brick 0C11");
		else if (strstr(k, "item")) snprintf(line, sizeof line, TN(S_SHARE_ITEMS_FROM, n), n, "Pixel 2 7F2A");
		else snprintf(line, sizeof line, TN(S_SHARE_GAMES_FROM, n), n, "Pixel 2 7F2A");
		hometoast_say(TOASTART_HANDHELD, TOAST_DONE, line, true);
		return true;
	}
	if (!strcmp(k, "page") || !strcmp(k, "page-receive")) {
		page_draw(a, !strcmp(k, "page-receive"), 1.0f);
		return true;
	}
	if (!strncmp(k, "to-details", 10)) {
		shot_details(a, k);
		return true;
	}
	if (!strncmp(k, "to-looking", 10) || !strncmp(k, "to-list", 7)) {
		to_view tv = { 0 };

		/* to-list-item-one, to-list-item-one-count: one plain file */
		tv.games = !strncmp(k, "to-list-item-one", 16) ? 1 : 3;
		tv.bytes = 1200000000ull;
		/* ...-count: the size of plain items not counted yet */
		tv.sized = !strstr(k, "-count");
		/* to-looking-cable: the third line, where a cable is a way too;
		 * to-looking-cable-only: with no Wi-Fi to look on */
		tv.cable = strstr(k, "cable") != NULL;
		tv.cable_only = !strcmp(k, "to-looking-cable-only");
		/* to-looking-cable-ssh: the same with SSH over USB on */
		tv.cable_ssh = !strcmp(k, "to-looking-cable-ssh");
		tv.net_other = !strcmp(k, "to-looking-net");
		/* ...-version: looked long with nobody found */
		tv.late = strstr(k, "-version") != NULL;
		/* to-list-items: plain files and folders to send */
		tv.items = !strncmp(k, "to-list-item", 12);
		/* to-list-app, to-looking-app: an app asked; the second with the
		 * most lines the page has */
		if (strstr(k, "-app")) {
			tv.items = true;
			tv.cable = !strncmp(k, "to-looking-app", 14);
			tv.games = tv.cable ? 5 : 3;
			to_app(a, &tv, "Files", SHOT_APP, tv.games);
		}
		/* to-list-port, to-looking-port: a port is picked; the second with
		 * the most lines the page has */
		if (strstr(k, "-port")) {
			tv.port = true;
			tv.cable = tv.late = !strncmp(k, "to-looking", 10);
		}
		/* to-list-near4: that many on the list; ...-last: the cursor on
		 * the last of them */
		if (!strncmp(k, "to-list", 7) && strstr(k, "-near")) {
			shot_near(&tv, atoi(strstr(k, "-near") + 5));
			if (strstr(k, "-last") && tv.n) tv.sel = tv.n - 1;
		} else if (!strncmp(k, "to-list", 7)) {
			snprintf(tv.t[0].name, sizeof tv.t[0].name, "%s", "Brick 0C11");
			snprintf(tv.t[1].name, sizeof tv.t[1].name, "%s", "R36S 1A2B");
			tv.t[1].own = true;
			tv.n = 2;
			/* to-list-cable: the one at the cable's other end */
			if (tv.cable) {
				tv.t[1].own = false;
				tv.t[1].cable = true;
			}
		}
		to_draw(a, &tv, 1.0f, false);
		return true;
	}
	if (!strcmp(k, "wifi-back")) {
		/* wifi_back_shown's one frame */
		lp_view v = { .big = T(S_LINK_STOPPING), .dots = true };

		lp_draw(a, T(S_SHARE_RECEIVE), &v, 1.0f, false);
		return true;
	}
	if (!strcmp(k, "to-joining") || !strncmp(k, "asking", 6) || !strcmp(k, "finishing") || !strcmp(k, "stopping")) {
		lp_view v = { 0 };

		v.dots = true;
		v.legend = legend1("B", S_KEYHINT_STOP);
		if (!strcmp(k, "to-joining")) {
			snprintf(big, sizeof big, T(S_SHARE_JOINING), "R36S 1A2B");
		} else if (!strncmp(k, "asking", 6)) {
			/* asking-one: one game */
			snprintf(big, sizeof big, T(S_SHARE_ASKING), "Brick 0C11");
			snprintf(line, sizeof line, T(S_SHARE_ASKING_LINE), "Brick 0C11");
			games_size(!strcmp(k, "asking-one") ? 1 : 3, 1200000000ull, !strcmp(k, "asking-app"), count, sizeof count);
			v.lines[0] = line;
			v.lines[1] = count;
			if (!strcmp(k, "asking-app")) {
				static to_view tv;

				to_app(a, &tv, "Files", SHOT_APP, 3);
				v.lines[1] = tv.app_page;
				v.lines[2] = count;
			}
		} else {
			snprintf(big, sizeof big, T(S_SHARE_FINISHING), "Ember Vale");
			v.legend = legend1("B", S_KEYHINT_BACK_TO_SHELF);
		}
		if (!strcmp(k, "stopping")) snprintf(big, sizeof big, "%s", T(S_SHARE_STOPPING));
		v.big = big;
		lp_draw(a, T(!strcmp(k, "finishing") || !strcmp(k, "stopping") ? S_SHARE_STILL_MOVING : S_SHARE_SEND_TO), &v,
		        1.0f, false);
		return true;
	}
	if (!strcmp(k, "receive") || !strcmp(k, "receive-own") || !strcmp(k, "receive-starting") ||
	    !strcmp(k, "receive-ssh") || !strcmp(k, "receive-own-ssh") ||
	    !strcmp(k, "receive-cable") || !strcmp(k, "receive-cable-wait") || !strcmp(k, "receive-net")) {
		lp_view v = { 0 };

		v.legend = legend1("B", S_KEYHINT_STOP);
		v.dots = true;
		v.big = T(S_SHARE_WAITING_FOR_GAMES);
		if (!strcmp(k, "receive-starting")) {
			v.big = T(S_SHARE_OWN_STARTING);
		} else if (!strncmp(k, "receive-own", 11)) {
			snprintf(line, sizeof line, T(S_SHARE_THIS_ONE), "Brick 0C11");
			/* ...-ssh: a cable too, once SSH over USB is off (recv_draw) */
			bool ssh = !strcmp(k, "receive-own-ssh");
			v.lines[0] = ssh ? line : T(S_SHARE_OWN_MADE);
			v.lines[1] = ssh ? T(S_SHARE_OTHER_CODE) : line;
			v.lines[2] = ssh ? T(S_SHARE_CABLE_SSH) : T(S_SHARE_OTHER_CODE);
			v.code = pose_code("4821");
			private_mark();
		} else if (!strcmp(k, "receive-net")) {
			snprintf(line, sizeof line, T(S_SHARE_THIS_ONE_NET), "Brick 0C11");
			v.lines[0] = line;
			v.lines[1] = T(S_SHARE_OTHER_SEND);
		} else if (!strcmp(k, "receive-cable")) {
			snprintf(line, sizeof line, T(S_SHARE_THIS_ONE_CABLE), "Pixel 2 7F2A");
			v.lines[0] = line;
			v.lines[1] = T(S_SHARE_OTHER_SEND);
		} else if (!strcmp(k, "receive-cable-wait")) {
			snprintf(line, sizeof line, T(S_SHARE_THIS_ONE), "R36S 1A2B");
			v.lines[0] = line;
			v.lines[1] = T(S_SHARE_CABLE_PLUG);
			v.lines[2] = T(S_SHARE_OTHER_SEND);
		} else {
			snprintf(line, sizeof line, T(S_SHARE_THIS_ONE_ON), "Brick 0C11", private_name(pose_name("Casa 5G")));
			v.lines[0] = line;
			v.lines[1] = T(S_SHARE_OTHER_SEND);
			if (!strcmp(k, "receive-ssh")) v.lines[2] = T(S_SHARE_CABLE_SSH);
		}
		lp_draw(a, T(S_SHARE_RECEIVE), &v, 1.0f, false);
		return true;
	}
	if (!strncmp(k, "offer", 5)) {
		shot_offer(&ov, k);
		offer_draw(a, &ov, !strcmp(k, "offer-card") ? 2 : 0, 0.0f, true);
		return true;
	}
	if (!strncmp(k, "still-", 6) || !strncmp(k, "before-game", 11)) {
		bool sender = strncmp(k, "still-receiving", 15) != 0;
		/* ...-keep, ...-not-now: the first tile; ...-cancel: the last */
		int at = strstr(k, "-keep") || strstr(k, "-not-now") ? 0 : strstr(k, "-cancel") ? 2 : 1;

		shot_prog(&pv, sender, !strcmp(k, "still-items") || !strcmp(k, "still-app") ? "sending-items" : sender ? "sending" : "receiving");
		if (!strncmp(k, "before-game", 11)) {
			bool items = !strcmp(k, "before-game-items");

			draw_shelf(a);
			ui_scrim(a->r, 0);
			/* The first tile where its line is the files' own */
			still_show(a, GAME_SEND, 3, items ? 0 : at, true, items, items ? "Trip" : "Ember Vale", S_KEYHINT_NOT_NOW);
		} else {
			prog_draw(a, &pv, anim_now());
			ui_scrim(a->r, 0);
			if (!strcmp(k, "still-items")) still_show(a, STILL_SEND, 3, 1, true, true, "Trip", S_KEYHINT_KEEP_GOING);
			else if (!strcmp(k, "still-app")) still_show(a, STILL_APP, 3, 0, true, true, "Trip", S_KEYHINT_KEEP_GOING);
			else if (sender) still_show(a, STILL_SEND, 3, at, true, false, "Ember Vale", S_KEYHINT_KEEP_GOING);
			else still_show(a, STILL_RECV, 3, at, false, false, "Ember Vale", S_KEYHINT_KEEP_GOING);
		}
		return true;
	}
	if (!strncmp(k, "sending", 7) || !strncmp(k, "sent", 4) || !strncmp(k, "stopped", 7)) {
		shot_prog(&pv, true, k);
		prog_draw(a, &pv, anim_now());
		return true;
	}
	if (!strncmp(k, "receiv", 6) || !strcmp(k, "nothing")) {
		shot_prog(&pv, false, k);
		prog_draw(a, &pv, anim_now());
		return true;
	}
	if (!strcmp(k, "no-many")) {
		char buf[160];

		draw_shelf(a);
		hometoast_sentences(TOASTART_HANDHELD, TOAST_WARNING, refusal_text(SHN_MANY, buf, sizeof buf), true);
		return true;
	}
	/* What a page says when it cannot */
	{
		static const struct { const char *kind; toastart_id art; toast_tone tone; str_id text; } SAID[] = {
			{ "needs-wifi", TOASTART_WIFI_0, TOAST_WARNING, S_SHARE_NEEDS_NET_WHY },
			{ "wifi-first", TOASTART_WIFI_0, TOAST_WARNING, S_SHARE_WIFI_FIRST },
			{ "busy-transfer", TOASTART_HANDHELD, TOAST_WARNING, S_SHARE_BUSY_TRANSFER },
			{ "busy", TOASTART_HANDHELD, TOAST_WARNING, S_SHARE_BUSY_SHARE },
			{ "busy-items", TOASTART_HANDHELD, TOAST_WARNING, S_SHARE_BUSY_SHARE_ITEMS },
			{ "own-failed", TOASTART_HOTSPOT, TOAST_FAILED, S_SHARE_OWN_FAILED },
			{ "join-failed", TOASTART_WIFI_0, TOAST_FAILED, S_SHARE_JOIN_FAILED },
			{ "bad-code", TOASTART_HANDHELD, TOAST_WARNING, S_LINK_FAIL_CODE },
			{ "said-no", TOASTART_NONE, TOAST_PLAIN, S_SHARE_SAID_NOT_NOW },
			{ "no-answer", TOASTART_NONE, TOAST_FAILED, S_SHARE_NO_ANSWER },
			{ "busy-there", TOASTART_NONE, TOAST_FAILED, S_SHARE_BUSY_THERE },
			{ "refused-version", TOASTART_NONE, TOAST_FAILED, S_SHARE_REFUSED_VERSION },
			{ "no-place", TOASTART_HANDHELD, TOAST_WARNING, S_SHARE_NO_PLACE },
			{ "no-name", TOASTART_HANDHELD, TOAST_WARNING, S_SHARE_NO_NAME },
			{ "no-twice", TOASTART_HANDHELD, TOAST_WARNING, S_SHARE_NO_TWICE },
			{ "no-empty", TOASTART_HANDHELD, TOAST_WARNING, S_SHARE_NO_EMPTY },
			{ "no-read", TOASTART_HANDHELD, TOAST_WARNING, S_SHARE_NO_READ },
		};
		size_t i;

		for (i = 0; i < sizeof SAID / sizeof SAID[0]; i++) {
			if (strcmp(k, SAID[i].kind)) continue;
			draw_shelf(a);
			/* none: the other handheld's answer, by its name */
			if (SAID[i].art) say(SAID[i].art, SAID[i].tone, T(SAID[i].text));
			else said_by(SAID[i].tone, "Brick 0C11", SAID[i].text);
			return true;
		}
	}
	return false;
}
