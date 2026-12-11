/* SPDX-License-Identifier: GPL-3.0-only */
/* Developer Tools' Network page (DESIGN.md 11.77): the cable and Wi-Fi side
 * by side, then the USB gadget's state, the cable's addresses, the name
 * zyperos.local answers on, SSH, and on A a check of the internet, one
 * fetch of zyperos.com on a thread of its own, its time or its failure.
 * The cheap reads twice a second; Wi-Fi's, the supplicant's, every two. */
#include "devtools_page.h"

#include "app.h"            /* net_internet */
#include "cableid.h"
#include "mdns.h"
#include "net.h"
#include "panel.h"
#include "sshlink.h"
#include "uisound.h"
#include "wifi.h"

#include <dirent.h>
#include <string.h>

#define NW_URL       "https://zyperos.com/"
#define NW_TIMEOUT_S 8
#define NW_WIFI_MS   2000
#define NW_ROWS      12

static struct {
	char     cable[48], peer[48];
	char     gadget[48];
	char     ssid[64], ip[64], signal[48];
	wifi_state ws;
	bool     way_out;
	unsigned read_at, wifi_at;
	dt_row   rows[NW_ROWS];
	char     v[NW_ROWS][96];
	int      nrows, sel, top;
	/* the check: its thread, done, its ms (-1 failed) */
	SDL_Thread  *th;
	SDL_atomic_t done, ms;
	bool         ran;
	unsigned     t0;
} g_nw;

static int check(void *unused)
{
	static char body[2048];
	const unsigned t0 = SDL_GetTicks();
	long got;

	(void)unused;
	got = net_get_buf(NW_URL, NULL, 0, body, sizeof body, NW_TIMEOUT_S);
	SDL_AtomicSet(&g_nw.ms, got >= 0 ? (int)(SDL_GetTicks() - t0) : -1);
	fprintf(stderr, "devtools: internet: %s, %u ms\n", got >= 0 ? "answered" : "no answer", SDL_GetTicks() - t0);
	SDL_AtomicSet(&g_nw.done, 1);
	return 0;
}

static bool checking(void) { return g_nw.th && !SDL_AtomicGet(&g_nw.done); }

static void read_all(unsigned now)
{
	char path[512];
	DIR *d;
	struct dirent *e;
	int n = 0;

	if (!sshlink_if_addr("usb0", g_nw.cable, sizeof g_nw.cable)) g_nw.cable[0] = '\0';
	{
		char own[48];

		if (!cableid_if_peer("usb0", own, sizeof own, g_nw.peer, sizeof g_nw.peer)) g_nw.peer[0] = '\0';
	}
	g_nw.gadget[0] = '\0';
	if ((d = opendir(dt_path("/sys/class/udc", path, sizeof path)))) {
		while ((e = readdir(d))) {
			char abs[200];

			if (e->d_name[0] == '.') continue;
			snprintf(abs, sizeof abs, "/sys/class/udc/%s/state", e->d_name);
			if (dt_read(abs, g_nw.gadget, sizeof g_nw.gadget)) break;
		}
		closedir(d);
	}
	if (plat_has_wifi() && (!g_nw.wifi_at || now - g_nw.wifi_at >= NW_WIFI_MS)) {
		g_nw.ws = wifi_status(g_nw.ssid, sizeof g_nw.ssid, g_nw.ip, sizeof g_nw.ip);
		if (g_nw.ws != WIFI_CONNECTED || !wifi_signal_poll(g_nw.signal, sizeof g_nw.signal)) g_nw.signal[0] = '\0';
		g_nw.wifi_at = now ? now : 1;
	}
	g_nw.way_out = net_internet(NULL);
#define ROW(label, ...) do { snprintf(g_nw.v[n], sizeof g_nw.v[n], __VA_ARGS__); \
		g_nw.rows[n] = (dt_row){ (label), g_nw.v[n], false }; n++; } while (0)
	ROW("USB Gadget", "%s", g_nw.gadget[0] ? g_nw.gadget : "None");
	ROW("Cable Address", "%s", g_nw.cable[0] ? g_nw.cable : "Not Up");
	if (g_nw.peer[0]) ROW("Computer", "%s", g_nw.peer);
	ROW("zyperos.local", "%s", mdns_ready() ? (mdns_name()[0] ? mdns_name() : "Answers") : "Not Answering");
	ROW("SSH", "%s", sshlink_on() ? "Listening" : "Off");
	if (sshlink_on()) ROW("SSH Sessions", "%d", sshlink_sessions());
	ROW("A Way Out", "%s", g_nw.way_out ? "Yes" : "No Route");
	if (checking()) ROW("Internet", "Checking\xe2\x80\xa6");
	else if (g_nw.ran && SDL_AtomicGet(&g_nw.ms) < 0) ROW("Internet", "No Answer");
	else if (g_nw.ran) ROW("Internet", "zyperos.com \xc2\xb7 %d ms", SDL_AtomicGet(&g_nw.ms));
	else ROW("Internet", "A Checks");
#undef ROW
	g_nw.nrows = n;
}

/* A tile of the readout: its name over two lines */
static void tile(app *a, int x, int y, int w, const char *name, const char *l1, const char *l2)
{
	const ds_theme *t = theme();
	const int h = 3 * ui_font_line(UI_F_META) + 4 * DS_GRID;

	ui_round_rect(a->r, &(SDL_Rect){ x, y, w, h }, DS_RADIUS_CARD, dt_col(t->raised));
	dt_line_draw(a, x + DT_ROW_IN, y + DS_GRID, name, t->text, -1);
	dt_fits(ui_font(UI_F_META), l1, w - 2 * DT_ROW_IN);
	dt_line_draw(a, x + DT_ROW_IN, y + DS_GRID + ui_font_line(UI_F_META) + DS_GRID / 2, l1, t->text_soft, -1);
	dt_line_draw(a, x + DT_ROW_IN, y + DS_GRID + 2 * ui_font_line(UI_F_META) + DS_GRID, l2, t->text_dim, -1);
}

static void body(app *a, const SDL_Rect *r)
{
	SDL_Rect ro, rw;
	const int th = 3 * ui_font_line(UI_F_META) + 4 * DS_GRID;
	char l1[96], l2[96];

	dt_split(r, DT_READOUT_W, th + 2 * DS_GRID, &ro, &rw);
	{
		const bool wide = dt_wide(r);
		const int tw = wide ? ro.w : (ro.w - 3 * DS_GRID) / 2;

		snprintf(l1, sizeof l1, "%s", g_nw.cable[0] ? g_nw.cable : "Not up");
		snprintf(l2, sizeof l2, "%s", g_nw.peer[0] ? g_nw.peer : (g_nw.gadget[0] ? g_nw.gadget : "No gadget"));
		tile(a, ro.x, ro.y, tw, "Cable \xc2\xb7 usb0", l1, l2);
		if (!plat_has_wifi()) {
			snprintf(l1, sizeof l1, "No radio here");
			l2[0] = '\0';
		} else if (g_nw.ws == WIFI_CONNECTED) {
			snprintf(l1, sizeof l1, "%s%s%s", g_nw.ssid, g_nw.signal[0] ? " \xc2\xb7 " : "", g_nw.signal);
			snprintf(l2, sizeof l2, "%s", g_nw.ip);
		} else {
			snprintf(l1, sizeof l1, "%s", g_nw.ws == WIFI_OFF ? "Off" : g_nw.ws == WIFI_IDLE ? "Not connected" : "Connecting");
			l2[0] = '\0';
		}
		if (wide) tile(a, ro.x, ro.y + th + 2 * DS_GRID, tw, "Wi-Fi", l1, l2);
		else tile(a, ro.x + tw + 3 * DS_GRID, ro.y, tw, "Wi-Fi", l1, l2);
	}
	g_nw.top = dt_list(a, &rw, g_nw.rows, g_nw.nrows, g_nw.sel, g_nw.top);
	dt_foot(a, r, (key_hint[]){ { "A", "Check Internet" }, { "Y", "Snapshot" }, { "L1/R1", "Page" },
	                            { "B", "Back" } }, 4);
}

static void enter(void)
{
	g_nw.sel = g_nw.top = 0;
	g_nw.wifi_at = 0;
	read_all(plat_now_ms());
	g_nw.read_at = plat_now_ms();
}

static void leave(void)
{
	/* a fetch under way ends by its own timeout; nobody waits for it */
	if (g_nw.th && SDL_AtomicGet(&g_nw.done)) {
		SDL_WaitThread(g_nw.th, NULL);
		g_nw.th = NULL;
	}
}

static void keys(app *a)
{
	if (g_nw.nrows && in_repeat(&a->in, IN_UP)) g_nw.sel = list_step_heard(a, IN_UP, g_nw.nrows, g_nw.sel);
	if (g_nw.nrows && in_repeat(&a->in, IN_DOWN)) g_nw.sel = list_step_heard(a, IN_DOWN, g_nw.nrows, g_nw.sel);
	if (!a->in.pressed[IN_ACCEPT]) return;
	if (checking()) {
		uisound_play(DS_SOUND_DENY);
		return;
	}
	if (g_nw.th) SDL_WaitThread(g_nw.th, NULL);
	SDL_AtomicSet(&g_nw.done, 0);
	g_nw.ran = true;
	if (!(g_nw.th = SDL_CreateThread(check, "devtools-net", NULL))) {
		SDL_AtomicSet(&g_nw.ms, -1);
		SDL_AtomicSet(&g_nw.done, 1);
	}
	uisound_play(DS_SOUND_ACCEPT);
}

static bool back(app *a) { (void)a; return false; }

static void snap(FILE *f)
{
	int i;

	fprintf(f, "Wi-Fi: %s %s %s %s\n", plat_has_wifi() ? (g_nw.ws == WIFI_CONNECTED ? "connected" : "not connected")
	                                                   : "no radio", g_nw.ssid, g_nw.ip, g_nw.signal);
	for (i = 0; i < g_nw.nrows; i++) fprintf(f, "%s: %s\n", g_nw.rows[i].l, g_nw.rows[i].v);
}

static void line(char *out, size_t n)
{
	char addr[48];

	if (sshlink_if_addr("usb0", addr, sizeof addr)) snprintf(out, n, "usb0 %s", addr);
	else snprintf(out, n, "%s", net_internet(NULL) ? "Online" : "Offline");
}

static unsigned tick(unsigned now)
{
	unsigned key = 0;
	int i;

	if (now - g_nw.read_at >= DS_MS_DEV_READ || (g_nw.th && SDL_AtomicGet(&g_nw.done) && g_nw.read_at < now)) {
		read_all(now);
		g_nw.read_at = now;
	}
	redraw_at(checking() ? now + 100 : g_nw.read_at + DS_MS_DEV_READ);
	for (i = 0; i < g_nw.nrows; i++) key = key * 33u + (unsigned)strlen(g_nw.v[i]) + (unsigned)g_nw.v[i][0];
	return key + (unsigned)g_nw.sel * 7u;
}

static bool no_run(void) { return false; }

static bool shot(app *a, const char *what)
{
	if (strcmp(what, "network")) return false;
	enter();
	dt_page_draw(a);
	return true;
}

const dt_page_ops devtools_network_ops = {
	.enter = enter, .leave = leave, .keys = keys, .back = back, .body = body, .snap = snap,
	.line = line, .tick = tick, .wants_run = no_run, .run = NULL, .shot = shot,
};
