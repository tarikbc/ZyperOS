/* SPDX-License-Identifier: GPL-3.0-only */
/* The launcher's side of ZyperNet for a browser in the game that runs
 * (src/zypernet/launcher: seats.c, browser.c, ways.c and session.c), on fakes.
 * Every process, protocol line and way goes through a table of calls, so the
 * fakes below write each down as it is asked, and the checks read the order
 * back: what goes to Diatom, the hotspot and the cable, ZyperNet's command
 * line, what it says and its end, and the notices as the share's guests
 * change. ZyperNet's own end of its line is a real socket, held here. No SDL,
 * no Diatom, no network. */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../../src/hotspot.h"
#include "../../src/zypernet/door.h"
#include "../../src/zypernet/launcher/browser.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

/* ---- the fakes ---------------------------------------------------------- */

#define LOG_MAX 64
static char     g_log[LOG_MAX][320];
static int      g_nlog;
static unsigned g_clock = 1000;
static int      g_hs = HOTSPOT_STARTING;     /* what hotspot_poll says */
static bool     g_hs_in;                     /* its adapter is in, when it fails */
static int      g_guests;                    /* the share's bits, -1 for no share */
static const char *g_answer = "GUEST\ton=1\tbuttons=0x01FD\tplayers=2";
/* The session's ID, as SETGUEST on=1 had it last, and as ZyperNet was started
 * with. The log leaves it out. `g_other`: an older session's. */
static char     g_id[MP_ID + 1], g_program_id[MP_ID + 1];
static const char g_other[] = "fedcba9876543210";
static unsigned g_ids;                       /* how many were made up */
static bool     g_random_ok = true;
/* Diatom's answers not read yet, oldest first, as its socket holds them: each
 * SETGUEST it is sent puts its answer, with its ID, behind the others. On=1's
 * is g_answer (NULL: a Diatom that answers no SETGUEST at all), on=0's
 * "GUEST on=0". g_diatom_on is whether Diatom shares the game now. */
#define QUEUE_MAX 8
static char     g_queue[QUEUE_MAX][96];
static int      g_queued;
static bool     g_diatom_on;
/* SETSAME's answer: 1 a Diatom that takes it while no guest has port 1,
 * 0 one that refuses it, -1 one that never answers (from before it) */
static int      g_same_ans = 1;
/* The pads on the USB port, as plat_usb_pad says them: 1, 0 for none */
static int      g_fake_pad;
static bool     g_resident_ok = true;
static bool     g_hotspot_ok = true;
static bool     g_name_ok = true;
/* The name on the hotspot, which its DNS answers for too: counted, and no
 * part of the order */
static int      g_hot_name;
/* The cable's address on its interface, up (cable_ready says so), and how
 * many times it was asked: each ask is a look at the cable, which moves the
 * link's work on (gadget.h) */
static bool     g_cable_ready = true;
static int      g_ready_asks;
static bool     g_spawn_fails;
static bool     g_alive;                     /* ZyperNet is running */
static int      g_zn = -1;                   /* its end of its line to the launcher */
static bool     g_ignores_term;              /* ...and a TERM does not end it */
static int      g_exit = 1;                  /* its status when it ends by itself */
static unsigned g_kill_at, g_term_at;
static int      g_freed, g_spawned;          /* port 80 asked free, and starts */
/* The Wi-Fi network the handheld has joined: its address there ("" while it
 * has none), and how many times it was looked at */
#define NET_ADDR "192.168.1.73"
static char     g_net[48] = NET_ADDR;
static int      g_net_looks;
/* The PINs that ZyperNet makes, one after another. g_port is the port it says. */
#define KEY "0123456789abcdef0123456789abcdef"
static int      g_pins, g_port = 80;
static bool     g_mute, g_deaf;              /* it says nothing but its session yet, and it takes no line */
static bool     g_silent;                    /* ...nor its session */
static char     g_told[96];                  /* the door that it was given, as it says it back */

static void say(const char *fmt, ...)
{
	va_list ap;

	if (g_nlog >= LOG_MAX) return;
	va_start(ap, fmt);
	vsnprintf(g_log[g_nlog++], sizeof g_log[0], fmt, ap);
	va_end(ap);
}

/* `line` with its ID cut out (into `id`), which is at `mark` */
static void cut_id(char *line, const char *mark, char id[MP_ID + 1])
{
	char *at = strstr(line, mark);

	id[0] = '\0';
	if (!at || strlen(at) < strlen(mark) + MP_ID) return;
	snprintf(id, MP_ID + 1, "%s", at + strlen(mark));
	memmove(at, at + strlen(mark) + MP_ID, strlen(at) - strlen(mark) - MP_ID + 1);
}

/* An answer behind the others, a GUEST one with the ID of its session */
static void queue(const char *answer, const char *id)
{
	if (g_queued >= QUEUE_MAX) return;
	if (strncmp(answer, "GUEST\t", 6)) snprintf(g_queue[g_queued++], sizeof g_queue[0], "%s", answer);
	else snprintf(g_queue[g_queued++], sizeof g_queue[0], "GUEST\tid=%s\t%s", id, answer + 6);
}

static bool f_resident(const char *line)
{
	char plain[200], id[MP_ID + 1];

	snprintf(plain, sizeof plain, "%s", line);
	cut_id(plain, "\tid=", id);
	say("resident %s", plain);
	if (!g_resident_ok) return false;
	if (!strncmp(line, "SETGUEST\t", 9)) {
		const bool on = strstr(line, "\ton=1") != NULL;
		const char *a = !g_answer ? NULL : on ? g_answer : "GUEST\ton=0";

		/* The off is of the session that is on */
		CHECK(strlen(id) == MP_ID && (on ? strcmp(id, g_id) != 0 : !strcmp(id, g_id)));
		snprintf(g_id, sizeof g_id, "%s", id);
		if (g_answer) g_diatom_on = on && strstr(g_answer, "\ton=1") != NULL;
		if (a) queue(a, id);
	}
	if (!strncmp(line, "SETSAME\t", 8) && g_same_ans >= 0)
		queue(strstr(line, "\ton=1") && g_same_ans == 1 && !g_diatom_on ? "SAME\ton=1" : "SAME\ton=0", NULL);
	/* SETUSB2, by the same answers: Diatom takes it with no pad plugged in
	 * too, and refuses it only while a guest has port 1 */
	if (!strncmp(line, "SETUSB2\t", 8) && g_same_ans >= 0)
		queue(strstr(line, "\ton=1") && g_same_ans == 1 && !g_diatom_on ? "USB2\ton=1" : "USB2\ton=0", NULL);
	return true;
}

/* The oldest answer waiting that starts with `prefix`, the ones before it
 * read and gone, as plat_resident_sync_line reads them. With ms 0 (only what
 * is waiting already) it is written down only when there was one. */
static bool f_answer(const char *prefix, char *out, unsigned n, unsigned ms)
{
	char plain[96], id[MP_ID + 1];
	int k;

	if (ms) {
		snprintf(plain, sizeof plain, "%s", prefix);
		cut_id(plain, "id=", id);
		if (!strncmp(plain, "GUEST\t", 6)) CHECK(!strcmp(id, g_id) && !strcmp(plain, "GUEST\t\t"));
		say("answer %.*s", (int)strcspn(plain, "\t"), plain);
	}
	for (k = 0; k < g_queued && strncmp(g_queue[k], prefix, strlen(prefix)); k++) ;
	if (k == g_queued) {
		g_queued = 0;
		return false;
	}
	if (!ms) say("waiting %s", g_queue[k]);
	snprintf(out, n, "%s", g_queue[k]);
	g_queued -= k + 1;
	memmove(g_queue, g_queue + k + 1, (size_t)g_queued * sizeof g_queue[0]);
	return true;
}

static bool f_theme(void)                 { say("theme"); return true; }
static bool f_hotspot_start(zn_path *p)   { (void)p; say("hotspot_start"); return g_hotspot_ok; }
static int      g_hs_polls;
static int  f_hotspot_poll(zn_path *p)    { (void)p; g_hs_polls++; return g_hs; }
static void f_hotspot_stop(zn_path *p)    { (void)p; say("hotspot_stop"); }
static void f_cable_up(zn_path *p)        { (void)p; say("cable_up"); }
static void f_cable_down(zn_path *p)      { (void)p; say("cable_down"); }
static bool f_cable_ready(void)           { g_ready_asks++; return g_cable_ready; }
static void f_name_poll(unsigned now)     { (void)now; }
/* The other handheld on the cable: both ends' addresses, or not there */
static bool g_peer;
static bool f_peer_cable(zn_path *p, char *self, size_t sn, char *other, size_t on)
{
	(void)p;
	snprintf(self, sn, "10.43.0.1");
	snprintf(other, on, "10.43.0.2");
	return g_peer;
}
static void f_peer_cable_end(zn_path *p)  { (void)p; say("peer_cable_end"); }

/* The networks of waiting handhelds: what the next scan hears, how far it
 * and a join are, and the address that a join has */
static zn_own   g_air[ZN_NEAR_MAX + 2];
static int      g_airs, g_scan, g_scans, g_join;
static const char *g_join_addr;
static bool f_own_start(const zn_own *n)  { say("own_start %s", n->ssid); return g_hotspot_ok; }
static int  f_own_poll(void)              { return g_hs; }
/* Its adapter went, or the network failed with it in (g_hs_in) */
static bool f_own_return(void)
{
	if (g_hs_in) return false;
	say("own_return");
	g_hs = HOTSPOT_STARTING;
	return true;
}
static void f_own_stop(void)              { say("own_stop"); }
/* Whether its adapter's port is told that it is waited for, as it changes, and
 * the looks at it as the network comes up and ends */
static bool g_waits;
static unsigned g_wait_ups;
static void f_own_waits(bool waits)
{
	if (waits != g_waits) say("own_waits %d", waits);
	g_waits = waits;
	if (!waits) g_wait_ups++;
}
static bool f_scan_start(void)            { g_scans++; return g_scan != -2; }
static int  f_scan_poll(void)             { return g_scan; }
static int  f_scan_take(zn_own *out, int max)
{
	const int n = g_airs < max ? g_airs : max;
	memcpy(out, g_air, (size_t)n * sizeof *out);
	return n;
}
static bool f_join_start(const zn_own *n) { say("join %s %s", n->ssid, n->bssid); return g_hotspot_ok; }
static int  f_join_poll(char *a, size_t n){ snprintf(a, n, "%s", g_join_addr); return g_join; }
static void f_join_end(void)              { say("join_end"); }

static const char *g_cable_addr = "10.42.0.1";

static bool f_name_start(zn_path *p, const char *addr)
{
	if (p->way == ZN_WAY_HOTSPOT) {
		CHECK(!strcmp(addr, ZN_HOTSPOT_ADDR));
		g_hot_name += g_name_ok;
	} else if (p->way == ZN_WAY_CABLE) {
		CHECK(!strcmp(addr, g_cable_addr));
		say("mdns_start");
	} else say("net_mdns %s", addr);
	return g_name_ok;
}

static void f_name_stop(zn_path *p)
{
	if (p->way == ZN_WAY_HOTSPOT) g_hot_name--;
	else say("mdns_stop");
}

static void zn_says(const char *fmt, ...)
{
	char line[128];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(line, sizeof line - 1, fmt, ap);
	va_end(ap);
	line[n++] = '\n';
	if (g_zn >= 0) CHECK(write(g_zn, line, (size_t)n) == n);
}

static void zn_hangs_up(void)
{
	if (g_zn >= 0) close(g_zn);
	g_zn = -1;
}

static const char *zn_pin(void)
{
	static const char *const pins[] = { "4071", "5182", "6293" };

	return pins[g_pins++ % 3];
}

/* Its first lines, as src/zypernet/broker.c has them. With --again the door
 * comes after the launcher's line (zn_hears). */
static long f_spawn(char *const argv[], int *fd)
{
	char line[400] = "spawn";
	bool open = false, again = false;
	int i, pair[2];

	for (i = 0; argv[i]; i++) {
		open |= !strcmp(argv[i], "--open");
		again |= !strcmp(argv[i], "--again");
		strncat(line, " ", sizeof line - strlen(line) - 1);
		strncat(line, argv[i], sizeof line - strlen(line) - 1);
	}
	cut_id(line, " --session ", g_program_id);
	CHECK(!strcmp(g_program_id, g_id));
	say("%s", line);
	g_spawned++;
	CHECK(g_freed == g_spawned);
	*fd = -1;
	if (g_spawn_fails) return -1;
	zn_hangs_up();
	CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, pair));
	CHECK(!fcntl(pair[0], F_SETFL, O_NONBLOCK) && !fcntl(pair[1], F_SETFL, O_NONBLOCK));
#ifdef SO_NOSIGPIPE
	{
		const int one = 1;

		setsockopt(pair[0], SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
	}
#endif
	*fd = pair[0];
	g_zn = pair[1];
	g_alive = true;
	if (g_deaf) zn_hangs_up();
	if (!g_silent) zn_says("SESSION %s", g_program_id);
	if (!g_mute && !g_silent) {
		zn_says("PORT %d", g_port);
		if (open) zn_says("OPEN");
		else if (!again) zn_says("DOOR " KEY " %s 0", zn_pin());
	}
	return 4242;
}

/* The door of the session before, which the launcher gives back: a PIN that
 * had DOOR_MAX is made new */
static void zn_hears(void)
{
	char line[128];
	ssize_t n = g_zn < 0 ? 0 : read(g_zn, line, sizeof line - 1);

	if (n <= 0) return;
	line[n] = '\0';
	CHECK(n == 5 + DOOR_LINE && !strncmp(line, "DOOR " KEY " ", 6 + DOOR_KEY) && line[n - 1] == '\n');
	snprintf(g_told, sizeof g_told, "%.*s", (int)n - 1, line);
	if (line[n - 2] == '0' + DOOR_MAX) zn_says("DOOR " KEY " %s 0", zn_pin());
	else zn_says("%s", g_told);
}

static void f_signal(long pid, int sig)
{
	say("signal %ld %s", pid, sig == SIGTERM ? "TERM" : sig == SIGKILL ? "KILL" : "?");
	if (sig == SIGTERM) g_term_at = g_clock;
	if (sig == SIGKILL) g_kill_at = g_clock;
	if (sig == SIGKILL || !g_ignores_term) {
		g_alive = false;
		zn_hangs_up();
	}
	g_exit = sig == SIGTERM ? 0 : -1;
}

static bool f_ended(long pid, int *status)
{
	(void)pid;
	if (status) *status = g_exit;
	return !g_alive;
}

static unsigned f_now(void)          { return g_clock; }
static void     f_sleep(unsigned ms) { g_clock += ms; }
static void     f_free_port(void)    { g_freed++; }
static bool     f_random(void *out, size_t n)
{
	if (!g_random_ok) return false;
	memset(out, 0, n);
	*(unsigned char *)out = (unsigned char)++g_ids;
	return true;
}
static int      f_guests(const char *id)
{
	CHECK(!strcmp(id, g_id));
	return g_guests;
}
static void     f_unshare(void)      { say("unshare"); }
static void     f_notice(zn_news what, int player)
{
	if (what == ZN_STOPPED) say("notice stopped");
	else say("notice %d %s", player, what == ZN_JOINED ? "joined" : "left");
}
static const char *f_lang(void)      { return "pt-BR"; }
static bool f_net_addr(char *addr, size_t n)
{
	g_net_looks++;
	snprintf(addr, n, "%s", g_net);
	return g_net[0] != '\0';
}
static bool g_turning;      /* the Wi-Fi on its way on */
static bool f_net_turning(void) { return g_turning; }
static int f_usb_pad(void) { return g_fake_pad; }

static const zn_seat_calls SEATS = {
	f_resident, f_answer, f_theme, f_guests, f_unshare, f_notice, f_lang, f_usb_pad,
	"/card/ZyperOS/zypernet", "/card/ZyperOS/res/web",
};
static zn_way_calls WAYS = {
	.hotspot_start = f_hotspot_start, .hotspot_poll = f_hotspot_poll, .hotspot_stop = f_hotspot_stop,
	.cable_up = f_cable_up, .cable_down = f_cable_down, .cable_ready = f_cable_ready,
	.peer_cable = f_peer_cable, .peer_cable_end = f_peer_cable_end,
	.own_start = f_own_start, .own_poll = f_own_poll, .own_return = f_own_return, .own_stop = f_own_stop, .own_addr = ZN_HOTSPOT_ADDR,
	.own_waits = f_own_waits,
	.scan_start = f_scan_start, .scan_poll = f_scan_poll, .scan_take = f_scan_take,
	.join_start = f_join_start, .join_poll = f_join_poll, .join_end = f_join_end,
	.net_addr = f_net_addr, .net_turning = f_net_turning,
	.name_start = f_name_start, .name_poll = f_name_poll, .name_stop = f_name_stop,
};

static void cable_at(const char *addr)
{
	g_cable_addr = WAYS.cable_addr = addr;
}

/* What the page shows of the session: its code, address, port and PIN */
static const char *code(void) { return zn_browser_session()->url; }
static const char *addr(void) { return code()[0] ? zn_browser_session()->ip : ""; }
static int port(void)         { return code()[0] ? (int)zn_browser_session()->port : 0; }
static const char *pin(void)  { return zn_browser_session()->pin; }

/* A fresh start for each case: everything off, the fakes as they begin */
static void fresh(void)
{
	g_waits = false;
	g_wait_ups = 0;
	zn_browser_stop();
	CHECK(g_hot_name == 0);
	g_nlog = 0;
	g_hs = HOTSPOT_STARTING;
	g_hs_in = false;
	g_guests = 0;
	g_answer = "GUEST\ton=1\tbuttons=0x01FD\tplayers=2";
	g_queued = 0;
	g_diatom_on = false;
	g_same_ans = 1;
	g_fake_pad = 0;
	g_resident_ok = g_hotspot_ok = g_name_ok = g_cable_ready = g_random_ok = true;
	g_ready_asks = 0;
	g_spawn_fails = g_alive = g_ignores_term = false;
	zn_hangs_up();
	g_exit = 1;
	g_kill_at = g_term_at = 0;
	/* ...and a new game: no PIN made yet */
	zn_game_over();
	snprintf(g_net, sizeof g_net, "%s", NET_ADDR);
	g_net_looks = g_pins = 0;
	g_told[0] = '\0';
	g_port = 80;
	g_mute = g_deaf = g_silent = false;
	g_turning = false;
}

/* The log from line `from` is exactly `want`, NULL ended */
static bool log_is(int from, const char *const *want)
{
	int i;

	for (i = 0; want[i]; i++)
		if (from + i >= g_nlog || strcmp(g_log[from + i], want[i])) {
			printf("  expected line %d \"%s\", got \"%s\"\n", from + i, want[i],
			       from + i < g_nlog ? g_log[from + i] : "(nothing)");
			return false;
		}
	if (from + i != g_nlog) {
		printf("  expected %d lines, got %d; the next: \"%s\"\n", from + i, g_nlog, g_log[from + i]);
		return false;
	}
	return true;
}

/* The ticks of `ms` milliseconds, 100 apart, as a game's are */
static void ticks(unsigned ms)
{
	unsigned t;

	for (t = 0; t < ms; t += 100) {
		g_clock += 100;
		zn_hears();
		zn_tick(g_clock);
	}
}

#define SET_ON  "resident SETGUEST\ton=1\tbuttons=0x01FD\tplayers=2"
#define SET_OFF "resident SETGUEST\ton=0"
#define ZN(addr) "spawn /card/ZyperOS/zypernet --browser --bind " addr " --share /tmp/zyperos-guest" \
                 " --web /card/ZyperOS/res/web --lang pt-BR --theme /tmp/zyperos-webtheme.css"
#define ZN_HOT   ZN("10.42.1.1") " --open 1"
#define ZN_USB   ZN("10.42.0.1") " --open 1"
#define ZN_NET   ZN(NET_ADDR)
#define ZN_AGAIN ZN(NET_ADDR) " --again 1"
#define NET_CODE "http://" NET_ADDR "/play/#" KEY

/* ---- the checks --------------------------------------------------------- */

/* The system table: the NES's core, with its buttons and two players,
 * and the Super Nintendo's three cores, with its buttons; and N64 with analog
 * controls. */
static void offered_on_its_systems(void)
{
	const zn_seats *s = zn_seats_of("fceumm"), *t = zn_seats_of("snes9x2010"), *u = zn_seats_of("snes9x"),
	                *b = zn_seats_of("snes9x_beehive");

	CHECK(zn_browser_offered("fceumm", true));
	CHECK(zn_browser_offered("snes9x2010", true) && zn_browser_offered("snes9x", true) && zn_browser_offered("snes9x_beehive", true));
	CHECK(!zn_browser_offered("mgba", true) && !zn_browser_offered("genesis_plus_gx", true) && !zn_browser_offered("mednafen_pce_fast", true));
	CHECK(!zn_browser_offered("", true) && !zn_browser_offered(NULL, true) && !zn_browser_offered("fceumm2", true) && !zn_browser_offered("snes9x2005", true));
	/* ...and on a device that has it: not the Brick, which never ran it */
	CHECK(!zn_browser_offered("fceumm", false) && !zn_browser_offered("snes9x2010", false));
	CHECK(s && s->buttons == 0x01FDu && s->players == 2);
	CHECK(t && t->buttons == 0x0FFFu && t->players == 2);
	CHECK(u && u->buttons == 0x0FFFu && u->players == 2);
	CHECK(b && b->buttons == 0x0FFFu && b->players == 2);
	CHECK(zn_usb_offered("N64") && !zn_same_offered("N64"));
	CHECK(!zn_usb_offered("GBA") && !zn_usb_offered(NULL));
	CHECK(zn_browser_offered("parallel_n64", true) && zn_browser_offered("mupen64plus_next", true) &&
	      zn_browser_offered("arq_n64", true) && !zn_browser_offered("parallel_n64", false));
	/* Nothing starts on a core it is not offered on, or with no link */
	fresh();
	CHECK(!zn_browser_start("mgba", ZN_WAY_HOTSPOT) && zn_browser_now() == ZN_BROWSER_OFF && g_nlog == 0);
	CHECK(!zn_browser_start("fceumm", ZN_WAY_NONE) && zn_browser_now() == ZN_BROWSER_OFF && g_nlog == 0);
}

/* A shelf of config/systems.cfg with one core in the table has them all there,
 * alike: a game's Core row moves it from one to the next, and its friend's
 * phone must not go with the core. (Snes9x Beehive joined the SNES's shelf with
 * no row, and Fetch on it said that a friend can play with no way to.) */
static void offered_on_the_whole_shelf(void)
{
	char line[512];
	FILE *f = fopen("config/systems.cfg", "r");
	int shelves = 0;

	CHECK(f != NULL);
	while (f && fgets(line, sizeof line, f)) {
		const char *core[16], *name = line + 4;
		const zn_seats *first = NULL;
		char *p = line;
		int field, n = 0, i;

		if (strncmp(line, "sys|", 4)) continue;
		for (field = 0; field < 3 && p; field++)
			if ((p = strchr(p, '|')) != NULL) *p++ = '\0';
		if (!p) continue;
		p[strcspn(p, "|\n")] = '\0';
		for (p = strtok(p, ","); p; p = strtok(NULL, ",")) {
			CHECK(n < 16);
			if (n < 16) core[n++] = p;
		}
		for (i = 0; i < n && !first; i++) first = zn_seats_of(core[i]);
		if (!first) continue;
		shelves++;
		for (i = 0; i < n; i++) {
			const zn_seats *s = zn_seats_of(core[i]);

			if (!s) printf("  %s: %s has a row in seats.c's SYSTEMS and %s has none\n",
			               name, first->core, core[i]);
			CHECK(s != NULL);
			CHECK(!s || (s->buttons == first->buttons && s->players == first->players));
		}
	}
	if (f) fclose(f);
	/* NES, Super Nintendo and N64. */
	CHECK(shelves == 3);
}

/* Take Turns' systems (seats.h): exactly the lab's list, by the system's
 * tag, and every system in config/systems.cfg is one of the two, so a
 * system added later is decided, not left out by a count */
static void same_systems(void)
{
	static const char *const yes[] = {
		"NES", "SFC", "MD", "SMS", "SG1000", "PCE", "A2600", "A7800", "COLECO", "NEOGEO",
		"ARCADE", "MAME", "PS1", "SATURN", "SEGACD", "32X", "3DO", "NEOCD", "MSX2", "VECTREX",
		"A5200", "TIC80", NULL,
	};
	/* One controller (two players over the Link Cable, or none), the N64
	 * and the Dreamcast's three (later, after a test each), and programs of
	 * their own */
	static const char *const no[] = {
		"GB", "GBC", "GBA", "GG", "LYNX", "NGP", "NGPC", "WS", "WSC", "VB", "PKMINI", "NDS",
		"PSP", "GW", "N64", "DC", "NAOMI", "AW", "J2ME", "DOOM", "SCUMMVM", "PICO8", "OPENBOR",
		"PRT", NULL,
	};
	char line[512];
	FILE *f;
	int i, seen = 0;

	for (i = 0; yes[i]; i++) {
		if (!zn_same_offered(yes[i])) printf("  Same Buttons not offered on %s\n", yes[i]);
		CHECK(zn_same_offered(yes[i]));
	}
	for (i = 0; no[i]; i++) {
		if (zn_same_offered(no[i])) printf("  Same Buttons offered on %s\n", no[i]);
		CHECK(!zn_same_offered(no[i]));
	}
	CHECK(!zn_same_offered("") && !zn_same_offered(NULL) && !zn_same_offered("nes"));
	/* Every system the shelf has is one or the other */
	f = fopen("config/systems.cfg", "r");
	CHECK(f != NULL);
	while (f && fgets(line, sizeof line, f)) {
		char *p = line, *tag;
		int field, k;
		bool listed = false;

		if (strncmp(line, "sys|", 4)) continue;
		for (field = 0; field < 4 && p; field++) p = strchr(p, '|') ? strchr(p, '|') + 1 : NULL;
		if (!p) continue;
		tag = p;
		tag[strcspn(tag, "|\n")] = '\0';
		for (k = 0; yes[k]; k++) listed |= !strcmp(yes[k], tag);
		for (k = 0; no[k]; k++) listed |= !strcmp(no[k], tag);
		if (!listed) printf("  system %s is in neither list: decide Same Buttons for it\n", tag);
		CHECK(listed);
		seen++;
	}
	if (f) fclose(f);
	CHECK(seen >= 40);
}

/* Same Buttons on and off: SETSAME and its SAME answer, an old answer read
 * away first, refused or unanswered said, the phone winning, this play only */
static void same_buttons(void)
{
	static const char *const on[] = { "resident SETSAME\ton=1", "answer SAME", NULL };
	static const char *const off[] = { "resident SETSAME\ton=0", "answer SAME", NULL };
	static const char *const stale[] = { "waiting SAME\ton=0", "resident SETSAME\ton=1",
	                                     "answer SAME", NULL };
	static const char *const silent[] = { "resident SETSAME\ton=1", "answer SAME",
	                                      "resident SETSAME\ton=0", NULL };
	static const char *const phone[] = { "resident SETSAME\ton=0", "answer SAME", SET_ON,
	                                     "answer GUEST", "theme", "hotspot_start", NULL };
	bool v = true;
	int n;

	CHECK(zn_same_answer("SAME\ton=1", &v) && v);
	CHECK(zn_same_answer("SAME\ton=0", &v) && !v);
	CHECK(!zn_same_answer("SETSAME\ton=1", &v) && !zn_same_answer("SAME", &v));
	CHECK(!zn_same_answer("SAMEX\ton=1", &v) && !zn_same_answer(NULL, &v));

	fresh();
	CHECK(!zn_same_on() && zn_seat_now() == ZN_SEAT_OFF);
	CHECK(zn_same_set(true) && log_is(0, on));
	CHECK(zn_same_on() && zn_seat_now() == ZN_SEAT_SAME);
	n = g_nlog;
	CHECK(zn_same_set(false) && log_is(n, off));
	CHECK(!zn_same_on() && zn_seat_now() == ZN_SEAT_OFF);

	/* An answer nothing read is read away, not taken for this one's */
	fresh();
	queue("SAME\ton=0", NULL);
	CHECK(zn_same_set(true) && log_is(0, stale) && zn_same_on());

	/* A Diatom that refuses it, and one that never answers (told off) */
	fresh();
	g_same_ans = 0;
	CHECK(!zn_same_set(true) && !zn_same_on() && log_is(0, on));
	fresh();
	g_same_ans = -1;
	CHECK(!zn_same_set(true) && !zn_same_on() && log_is(0, silent));

	/* The phone wins: Same Buttons said off before Diatom shares the game */
	fresh();
	CHECK(zn_same_set(true));
	n = g_nlog;
	CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT) && log_is(n, phone));
	CHECK(!zn_same_on() && zn_seat_now() == ZN_SEAT_BROWSER);
	/* ...and while a phone can join, Same Buttons is refused, nothing sent */
	n = g_nlog;
	CHECK(!zn_same_set(true) && g_nlog == n && !zn_same_on());
	g_hs = HOTSPOT_UP;
	ticks(200);
	CHECK(!zn_same_set(true) && !zn_same_on());
	/* The phone stopped: off, and Same Buttons does not come back */
	zn_browser_stop();
	CHECK(zn_seat_now() == ZN_SEAT_OFF && !zn_same_on());
	/* ...and it can be turned on again */
	CHECK(zn_same_set(true) && zn_same_on());

	/* This play only: the game's end takes it */
	zn_game_over();
	CHECK(!zn_same_on() && zn_seat_now() == ZN_SEAT_OFF);
}

/* The controller on the USB port as player 2: SETUSB2 and its USB2 answer by
 * Same Buttons' rules, each of the two taking port 1 from the other, taken
 * with none plugged in too, the phone winning, this play only; and while it
 * is on, a controller pulled out and plugged in again said over the game */
static void usb_controller(void)
{
	static const char *const on[] = { "resident SETUSB2\ton=1", "answer USB2", NULL };
	static const char *const off[] = { "resident SETUSB2\ton=0", "answer USB2", NULL };
	static const char *const silent[] = { "resident SETUSB2\ton=1", "answer USB2",
	                                      "resident SETUSB2\ton=0", NULL };
	static const char *const phone[] = { "resident SETUSB2\ton=0", "answer USB2", SET_ON,
	                                     "answer GUEST", "theme", "hotspot_start", NULL };
	static const char *const left[] = { "notice 2 left", NULL };
	static const char *const joined[] = { "notice 2 joined", NULL };
	int n;

	fresh();
	g_fake_pad = 1;
	CHECK(!zn_usb_on() && zn_seat_now() == ZN_SEAT_OFF);
	CHECK(zn_usb_set(true) && log_is(0, on));
	CHECK(zn_usb_on() && zn_seat_now() == ZN_SEAT_USB);
	n = g_nlog;
	CHECK(zn_usb_set(false) && log_is(n, off));
	CHECK(!zn_usb_on() && zn_seat_now() == ZN_SEAT_OFF);

	/* One owner of port 1: each on is the other off, with no second line */
	fresh();
	g_fake_pad = 1;
	CHECK(zn_same_set(true) && zn_usb_set(true));
	CHECK(zn_usb_on() && !zn_same_on() && zn_seat_now() == ZN_SEAT_USB);
	CHECK(zn_same_set(true) && zn_same_on() && !zn_usb_on() && zn_seat_now() == ZN_SEAT_SAME);

	/* A Diatom that refuses it, and one that never answers (told off) */
	fresh();
	g_same_ans = 0;
	CHECK(!zn_usb_set(true) && !zn_usb_on() && log_is(0, on));
	fresh();
	g_same_ans = -1;
	CHECK(!zn_usb_set(true) && !zn_usb_on() && log_is(0, silent));

	/* Pulled out, it stays the choice and the game says so; plugged in
	 * again, that too. Nothing is said of what was there as it started,
	 * nor twice */
	fresh();
	g_fake_pad = 1;
	CHECK(zn_usb_set(true));
	n = g_nlog;
	ticks(2000);
	CHECK(g_nlog == n);
	g_fake_pad = 0;
	ticks(1000);
	CHECK(log_is(n, left) && zn_usb_on() && zn_seat_now() == ZN_SEAT_USB);
	n = g_nlog;
	ticks(2000);
	CHECK(g_nlog == n);
	g_fake_pad = 1;
	ticks(1000);
	CHECK(log_is(n, joined) && zn_usb_on());
	/* Off: nothing more is said of the plug */
	CHECK(zn_usb_set(false));
	n = g_nlog;
	g_fake_pad = 0;
	ticks(2000);
	CHECK(g_nlog == n);
	/* Taken with none plugged in: it waits, and the first one in is said */
	CHECK(zn_usb_set(true) && zn_usb_on());
	n = g_nlog;
	g_fake_pad = 1;
	ticks(1000);
	CHECK(log_is(n, joined));

	/* The phone wins: the controller is player 1's again before Diatom
	 * shares the game, and it is refused while a phone can join */
	fresh();
	g_fake_pad = 1;
	CHECK(zn_usb_set(true));
	n = g_nlog;
	CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT) && log_is(n, phone));
	CHECK(!zn_usb_on() && zn_seat_now() == ZN_SEAT_BROWSER);
	n = g_nlog;
	CHECK(!zn_usb_set(true) && g_nlog == n && !zn_usb_on());
	zn_browser_stop();
	CHECK(zn_seat_now() == ZN_SEAT_OFF && !zn_usb_on());
	CHECK(zn_usb_set(true) && zn_usb_on());

	/* This play only: the game's end takes it */
	zn_game_over();
	CHECK(!zn_usb_on() && zn_seat_now() == ZN_SEAT_OFF);

	/* The default is src/outpad.h's one line: player 1, so no RUN key, on a
	 * system with a second controller too */
	CHECK(!zn_usb_run_key("FC")[0] && !zn_usb_on());
	CHECK(!zn_usb_run_key("GB")[0] && !zn_usb_on());

	/* What is said as the game goes on: the row's words at each change, and
	 * the controller back as player 1 when the phone took player 2 */
	CHECK(zn_seat_said(ZN_SEAT_OFF, ZN_SEAT_USB) == ZN_SAY_ROW && zn_seat_said(ZN_SEAT_USB, ZN_SEAT_OFF) == ZN_SAY_ROW);
	CHECK(zn_seat_said(ZN_SEAT_SAME, ZN_SEAT_USB) == ZN_SAY_ROW && zn_seat_said(ZN_SEAT_USB, ZN_SEAT_USB) == ZN_SAY_NOTHING);
	CHECK(zn_seat_said(ZN_SEAT_USB, ZN_SEAT_BROWSER) == ZN_SAY_USB_OFF);
	CHECK(!zn_browser_waits_for_one(ZN_SEAT_USB, ZN_BROWSER_OFF));
}

/* What is said over the game as it goes on after the menu: the pop-up at
 * each change of Same Buttons, Same Buttons Off when the phone took it, and
 * the notice while the phone waits for a friend */
static void same_said(void)
{
	const zn_seat OFF = ZN_SEAT_OFF, SAME = ZN_SEAT_SAME, PHONE = ZN_SEAT_BROWSER;

	CHECK(zn_seat_said(OFF, OFF) == ZN_SAY_NOTHING && zn_seat_said(SAME, SAME) == ZN_SAY_NOTHING);
	CHECK(zn_seat_said(PHONE, PHONE) == ZN_SAY_NOTHING);
	CHECK(zn_seat_said(OFF, SAME) == ZN_SAY_ROW && zn_seat_said(SAME, OFF) == ZN_SAY_ROW);
	CHECK(zn_seat_said(PHONE, OFF) == ZN_SAY_ROW && zn_seat_said(PHONE, SAME) == ZN_SAY_ROW);
	CHECK(zn_seat_said(SAME, PHONE) == ZN_SAY_SAME_OFF);
	CHECK(zn_seat_said(OFF, PHONE) == ZN_SAY_NOTHING);
	CHECK(zn_browser_waits_for_one(PHONE, ZN_BROWSER_WAITING));
	CHECK(!zn_browser_waits_for_one(PHONE, ZN_BROWSER_CONNECTED) && !zn_browser_waits_for_one(SAME, ZN_BROWSER_OFF));
	CHECK(!zn_browser_waits_for_one(OFF, ZN_BROWSER_FAILED));
}

/* The cable when a computer is on it, then the Wi-Fi network the handheld
 * has joined, then the hotspot when only an adapter is; on a network, the
 * handheld's own Wi-Fi when that is the way chosen there and an adapter can
 * make it */
static void link_choice(void)
{
	CHECK(zn_way_now(true, false, false) == ZN_WAY_HOTSPOT);
	CHECK(zn_way_now(false, true, false) == ZN_WAY_CABLE);
	CHECK(zn_way_now(true, true, false) == ZN_WAY_CABLE);
	CHECK(zn_way_now(false, false, false) == ZN_WAY_NONE);
	CHECK(zn_way_now(true, false, true) == ZN_WAY_NETWORK);
	CHECK(zn_way_now(false, false, true) == ZN_WAY_NETWORK);
	CHECK(zn_way_now(true, true, true) == ZN_WAY_CABLE);
	CHECK(zn_way_now(false, true, true) == ZN_WAY_CABLE);

	CHECK(zn_way_choose(ZN_WAY_NETWORK, ZN_WAY_HOTSPOT, true) == ZN_WAY_HOTSPOT);
	CHECK(zn_way_choose(ZN_WAY_NETWORK, ZN_WAY_HOTSPOT, false) == ZN_WAY_NETWORK);
	CHECK(zn_way_choose(ZN_WAY_NETWORK, ZN_WAY_NETWORK, true) == ZN_WAY_NETWORK);
	CHECK(zn_way_choose(ZN_WAY_CABLE, ZN_WAY_HOTSPOT, true) == ZN_WAY_CABLE);
	CHECK(zn_way_choose(ZN_WAY_HOTSPOT, ZN_WAY_NETWORK, true) == ZN_WAY_HOTSPOT);
	CHECK(zn_way_choose(ZN_WAY_NONE, ZN_WAY_HOTSPOT, true) == ZN_WAY_NONE);
}

/* The way last started on each network (db_dev's mp.way): newest first, its
 * old line gone, at most 8, a name that is another's start its own, and a
 * name it cannot keep left out */
static void ways_kept(void)
{
	char a[512], b[512];
	int i, lines;

	CHECK(zn_way_of("", "MyHome") == ZN_WAY_NETWORK && zn_way_of(NULL, "MyHome") == ZN_WAY_NETWORK);
	CHECK(zn_way_of("hMyHome\n", "") == ZN_WAY_NETWORK && zn_way_of("hMyHome\n", NULL) == ZN_WAY_NETWORK);
	CHECK(zn_way_put("", "MyHome", ZN_WAY_HOTSPOT, a, sizeof a) && !strcmp(a, "hMyHome\n"));
	CHECK(zn_way_of(a, "MyHome") == ZN_WAY_HOTSPOT);
	CHECK(zn_way_of(a, "MyHom") == ZN_WAY_NETWORK && zn_way_of(a, "MyHome2") == ZN_WAY_NETWORK);
	CHECK(zn_way_put(a, "Cafe", ZN_WAY_NETWORK, b, sizeof b) && !strcmp(b, "nCafe\nhMyHome\n"));
	CHECK(zn_way_put(b, "MyHome", ZN_WAY_NETWORK, a, sizeof a) && !strcmp(a, "nMyHome\nnCafe\n"));
	CHECK(zn_way_of(a, "MyHome") == ZN_WAY_NETWORK && zn_way_of(a, "Cafe") == ZN_WAY_NETWORK);
	/* "My" and "hMyHome" are names of their own, not MyHome's line */
	CHECK(zn_way_put(a, "My", ZN_WAY_HOTSPOT, b, sizeof b) && zn_way_of(b, "My") == ZN_WAY_HOTSPOT);
	CHECK(zn_way_of(b, "MyHome") == ZN_WAY_NETWORK);
	CHECK(zn_way_put(b, "hMyHome", ZN_WAY_HOTSPOT, a, sizeof a) && zn_way_of(a, "MyHome") == ZN_WAY_NETWORK);
	CHECK(zn_way_of(a, "hMyHome") == ZN_WAY_HOTSPOT);
	/* Ten networks: the eight newest kept */
	a[0] = '\0';
	for (i = 0; i < 10; i++) {
		char net[16];

		snprintf(net, sizeof net, "Net%d", i);
		CHECK(zn_way_put(a, net, ZN_WAY_HOTSPOT, b, sizeof b));
		memcpy(a, b, sizeof a);
	}
	for (i = 0, lines = 0; a[i]; i++) lines += a[i] == '\n';
	CHECK(lines == ZN_WAYS_MAX);
	CHECK(zn_way_of(a, "Net9") == ZN_WAY_HOTSPOT && zn_way_of(a, "Net2") == ZN_WAY_HOTSPOT);
	CHECK(zn_way_of(a, "Net1") == ZN_WAY_NETWORK && zn_way_of(a, "Net0") == ZN_WAY_NETWORK);
	/* No name, or a line break in it: false, `out` as it was */
	strcpy(b, "x");
	CHECK(!zn_way_put(a, "", ZN_WAY_HOTSPOT, b, sizeof b) && !zn_way_put(a, NULL, ZN_WAY_HOTSPOT, b, sizeof b));
	CHECK(!zn_way_put(a, "A\nB", ZN_WAY_HOTSPOT, b, sizeof b) && !strcmp(b, "x"));
	CHECK(zn_way_of("hA\nB\n", "A\nB") == ZN_WAY_NETWORK);
	/* Short of room: the new line, and as many others as fit whole */
	CHECK(zn_way_put(a, "MyHome", ZN_WAY_HOTSPOT, b, 12) && !strcmp(b, "hMyHome\n"));
	CHECK(!zn_way_put(a, "MyHome", ZN_WAY_HOTSPOT, b, 8));
	/* Eight names of 32 bytes, the most a network's name has, fit 512 */
	a[0] = '\0';
	for (i = 0; i < 9; i++) {
		char net[33];

		snprintf(net, sizeof net, "%d-network-name-of-32-bytes-xxxxx", i);
		CHECK(strlen(net) == 32 && zn_way_put(a, net, ZN_WAY_HOTSPOT, b, sizeof b));
		memcpy(a, b, sizeof a);
	}
	for (i = 0, lines = 0; a[i]; i++) lines += a[i] == '\n';
	CHECK(lines == ZN_WAYS_MAX && zn_way_of(a, "1-network-name-of-32-bytes-xxxxx") == ZN_WAY_HOTSPOT);
	CHECK(zn_way_of(a, "0-network-name-of-32-bytes-xxxxx") == ZN_WAY_NETWORK);
}

/* The code's address by the link it is on, the same for every player: by
 * number, so that no name has to be found first. There is none before ZyperNet
 * serves the page, and its port is in it when that is not 80. */
static void join_urls(void)
{
	fresh();
	CHECK(!strcmp(code(), "") && !strcmp(addr(), "") && !port());
	CHECK(zn_browser_way() == ZN_WAY_NONE);
	CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT) && zn_browser_way() == ZN_WAY_HOTSPOT);
	CHECK(!strcmp(code(), "") && !strcmp(addr(), ""));
	g_hs = HOTSPOT_UP;
	g_mute = true;
	ticks(200);                               /* started, and not listening yet */
	CHECK(!strcmp(code(), "") && !strcmp(addr(), "") && !port());
	zn_says("PORT 80");
	ticks(100);                               /* who may play is not said yet */
	CHECK(!strcmp(code(), "") && !strcmp(addr(), "") && !port());
	zn_says("OPEN");
	ticks(100);
	CHECK(!strcmp(code(), "http://10.42.1.1/play/") && !strcmp(addr(), "10.42.1.1"));
	CHECK(port() == 80 && !strcmp(pin(), ""));
	g_mute = false;
	zn_browser_stop();
	CHECK(!strcmp(code(), "") && !strcmp(addr(), "") && !port());
	/* Another program has port 80 */
	g_port = 56396;
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	ticks(100);
	CHECK(!strcmp(code(), "http://10.42.0.1:56396/play/") && port() == 56396);
	CHECK(!strcmp(addr(), "10.42.0.1") && zn_browser_way() == ZN_WAY_CABLE && !strcmp(pin(), ""));
	zn_browser_stop();
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK));
	ticks(100);
	CHECK(!strcmp(code(), "http://" NET_ADDR ":56396/play/#" KEY) && !strcmp(addr(), NET_ADDR));
	zn_browser_stop();
	CHECK(!strcmp(code(), "") && zn_browser_players() == 0);
}

/* Diatom's answer, by its pairs, and only this session's */
static void answers(void)
{
	static const char id[] = "0123456789abcdef";
	bool on = false;
	unsigned b = 0;
	int n = 0;

	CHECK(zn_guest_answer("GUEST\tid=0123456789abcdef\ton=1\tbuttons=0x01FD\tplayers=2", id, &on, &b, &n));
	CHECK(on && b == 0x01FDu && n == 2);
	CHECK(zn_guest_answer("GUEST\tplayers=3\ton=1\tbuttons=0x0FFF\tid=0123456789abcdef", id, &on, &b, &n));
	CHECK(on && b == 0x0FFFu && n == 3);
	b = 7; n = 7;
	CHECK(zn_guest_answer("GUEST\tid=0123456789abcdef\ton=0", id, &on, &b, &n) && !on && b == 7 && n == 7);
	CHECK(zn_guest_answer("GUEST\tid=0123456789abcdef\ton=1", id, &on, NULL, NULL) && on);
	CHECK(!zn_guest_answer("SETGUEST\tid=0123456789abcdef\ton=1", id, &on, NULL, NULL));
	CHECK(!zn_guest_answer("GUESTS\tid=0123456789abcdef\ton=1", id, &on, NULL, NULL));
	CHECK(!zn_guest_answer("GUEST", id, &on, NULL, NULL));
	CHECK(!zn_guest_answer("GUEST\tid=0123456789abcdef\tbuttons=0x01FD", id, &on, NULL, NULL));
	CHECK(!zn_guest_answer(NULL, id, &on, NULL, NULL));
	/* Another session's, one with a longer name, one with none */
	CHECK(!zn_guest_answer("GUEST\tid=fedcba9876543210\ton=1", id, &on, NULL, NULL));
	CHECK(!zn_guest_answer("GUEST\tid=0123456789abcdef0\ton=1", id, &on, NULL, NULL));
	CHECK(!zn_guest_answer("GUEST\tid=\ton=1", id, &on, NULL, NULL));
	CHECK(!zn_guest_answer("GUEST\ton=1", id, &on, NULL, NULL));
}

/* A session's ID goes with everything of it, and nothing of another one is
 * taken for its own (the fakes check that the ID is the same in Diatom's
 * lines, in ZyperNet's start and in the question about the guests) */
static void sessions_apart(void)
{
	char first[MP_ID + 1];
	int at;

	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	ticks(100);
	CHECK(!strcmp(zn_browser_session()->id, g_id) && !strcmp(code(), "http://10.42.0.1/play/"));
	snprintf(first, sizeof first, "%s", g_id);
	zn_browser_stop();
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE) && strcmp(first, g_id));
	zn_browser_stop();
	/* An older start's yes that comes ahead of this one's no */
	fresh();
	queue(g_answer, g_other);
	g_answer = "GUEST\ton=0";
	CHECK(!zn_browser_start("fceumm", ZN_WAY_CABLE) && zn_browser_now() == ZN_BROWSER_FAILED);
	CHECK(g_nlog == 2);
	/* ...and its no, ahead of this one's yes */
	fresh();
	queue("GUEST\ton=0", g_other);
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE) && zn_browser_now() == ZN_BROWSER_WAITING);
	zn_browser_stop();
	/* Alone, it is no answer in time */
	fresh();
	g_answer = NULL;
	queue("GUEST\ton=1\tbuttons=0x01FD\tplayers=2", g_other);
	CHECK(!zn_browser_start("fceumm", ZN_WAY_CABLE) && zn_browser_now() == ZN_BROWSER_FAILED);
	/* A program that does not say this session first is not this session's */
	for (int k = 0; k < 2; k++) {
		static const char *const want[] = { "notice stopped", "signal 4242 TERM", SET_OFF, NULL };

		fresh();
		g_silent = true;
		CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
		at = g_nlog;
		if (k) zn_says("SESSION %s", g_other);
		else zn_says("PORT 80");
		ticks(100);
		CHECK(log_is(at, want) && zn_browser_now() == ZN_BROWSER_FAILED && !code()[0]);
		zn_browser_stop();
	}
	/* No random bytes: no session, and nothing asked of anybody */
	fresh();
	g_random_ok = false;
	CHECK(!zn_browser_start("fceumm", ZN_WAY_CABLE) && zn_browser_now() == ZN_BROWSER_FAILED);
	CHECK(g_nlog == 0);
	zn_browser_stop();
	CHECK(g_nlog == 0);
}

/* On the hotspot: Diatom first, with the row's buttons and players, then the
 * theme, then the hotspot; ZyperNet only once the hotspot is up */
static void start_order_hotspot(void)
{
	static const char *const want[] = { SET_ON, "answer GUEST", "theme", "hotspot_start", NULL };
	static const char *const then[] = { ZN_HOT, NULL };

	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT));
	CHECK(log_is(0, want));
	CHECK(zn_browser_now() == ZN_BROWSER_WAITING && zn_browser_coming() && zn_browser_players() == 2);
	ticks(500);                               /* hostapd still coming up */
	CHECK(g_nlog == 4 && zn_browser_coming());
	g_hs = HOTSPOT_UP;
	ticks(100);
	CHECK(log_is(4, then));
	CHECK(!zn_browser_coming() && zn_browser_now() == ZN_BROWSER_WAITING);
	ticks(1000);                              /* and only once */
	CHECK(g_nlog == 5);
	/* A start while on does nothing */
	CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT) && g_nlog == 5);
}

/* A Super Nintendo game: its buttons asked of Diatom, and ZyperNet as for
 * every other (what the picture needs is in the share) */
static void start_snes(void)
{
	static const char *const want[] = { "resident SETGUEST\ton=1\tbuttons=0x0FFF\tplayers=2", "answer GUEST",
	                                    "theme", "hotspot_start", NULL };
	static const char *const then[] = { ZN_HOT, NULL };

	for (int k = 0; k < 2; k++) {
		fresh();
		g_answer = "GUEST\ton=1\tbuttons=0x0FFF\tplayers=2";
		CHECK(zn_browser_start(k ? "snes9x" : "snes9x2010", ZN_WAY_HOTSPOT));
		CHECK(log_is(0, want));
		g_hs = HOTSPOT_UP;
		ticks(100);
		CHECK(log_is(4, then));
		CHECK(zn_browser_now() == ZN_BROWSER_WAITING && zn_browser_players() == 2);
	}
	fresh();
}

/* On the cable: Diatom, the theme, the link, zyperos.local and ZyperNet at
 * once when the cable's address is there already */
static void start_order_cable(void)
{
	static const char *const want[] = { SET_ON, "answer GUEST", "theme", "cable_up",
	                                    "mdns_start", ZN_USB, NULL };

	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	CHECK(log_is(0, want));
	CHECK(!zn_browser_coming() && zn_browser_now() == ZN_BROWSER_WAITING);
	/* ZyperNet on the device's own cable address: the Brick's is 10.55.0.2
	 * (plat_cable_addr), never the Pixel 2's */
	{
		static const char *const brick[] = { SET_ON, "answer GUEST", "theme", "cable_up", "mdns_start",
		                                     ZN("10.55.0.2") " --open 1", NULL };
		cable_at("10.55.0.2");
		fresh();
		CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
		CHECK(log_is(0, brick));
		ticks(100);
		CHECK(!strcmp(code(), "http://10.55.0.2/play/"));
		/* and no address at all is no ZyperNet: a failed start, nothing bound */
		cable_at(NULL);
		fresh();
		CHECK(!zn_browser_start("fceumm", ZN_WAY_CABLE) && zn_browser_now() == ZN_BROWSER_FAILED);
		CHECK(g_nlog == 0 || strncmp(g_log[g_nlog - 1], "spawn", 5));
		zn_browser_stop();
		cable_at("10.42.0.1");
	}
	/* zyperos.local that did not start yet (the link not up) is asked again
	 * a second later, and not every tick */
	fresh();
	g_name_ok = false;
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	ticks(500);
	CHECK(!strcmp(code(), "http://10.42.0.1/play/"));
	CHECK(g_nlog == 6);
	g_name_ok = true;
	ticks(600);
	CHECK(g_nlog == 7 && !strcmp(g_log[6], "mdns_start"));
	CHECK(!strcmp(code(), "http://10.42.0.1/play/"));
	ticks(2000);
	CHECK(g_nlog == 7);
}

/* On the cable before its address is there. The link's network comes up a
 * moment after its bind, off the main thread, and only once something looks
 * at the cable (gadget.h: the bind's end is seen at a look, which hands usb0
 * to its bring-up). ZyperNet binds the address once, at its start: started at
 * once, it failed with "Cannot assign requested address" and the launcher said
 * it stopped, a computer on the cable or not (my R36S, 1.1.1-rc.10). So it
 * waits, waiting with the cable's line (not the hotspot's "starting"), a
 * look at the cable at every tick, and comes once the address is there. */
static void cable_waits_for_its_address(void)
{
	static const char *const want[] = { SET_ON, "answer GUEST", "theme", "cable_up", "mdns_start", NULL };
	static const char *const then[] = { ZN_USB, NULL };
	int asks;

	fresh();
	g_cable_ready = false;
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	CHECK(log_is(0, want));
	CHECK(zn_browser_now() == ZN_BROWSER_WAITING && zn_browser_way() == ZN_WAY_CABLE && zn_browser_coming());
	CHECK(!strcmp(code(), ""));
	/* Not there for half a second: no ZyperNet, and the cable looked at in
	 * every tick, so the link's work goes on during the game too */
	asks = g_ready_asks;
	ticks(500);
	CHECK(g_nlog == 5 && zn_browser_now() == ZN_BROWSER_WAITING);
	CHECK(g_ready_asks - asks == 5);
	/* There: ZyperNet on it at the next tick, and only once, no more looks */
	g_cable_ready = true;
	ticks(100);
	CHECK(log_is(5, then) && zn_browser_now() == ZN_BROWSER_WAITING);
	CHECK(!strcmp(code(), "http://10.42.0.1/play/"));
	asks = g_ready_asks;
	ticks(1000);
	CHECK(g_nlog == 6 && g_ready_asks == asks);
	/* A guest in on it, and the stop ends that ZyperNet */
	g_guests = 1;
	ticks(200);
	CHECK(zn_browser_now() == ZN_BROWSER_CONNECTED && !strcmp(g_log[g_nlog - 1], "notice 2 joined"));
	{
		static const char *const w[] = { "signal 4242 TERM", SET_OFF, "mdns_stop", "cable_down", NULL };
		int at = g_nlog;

		zn_browser_stop();
		CHECK(log_is(at, w));
	}

	/* Stopped before the address came: no ZyperNet to end, none after
	 * it, and the next start's is its own, once */
	fresh();
	g_cable_ready = false;
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	ticks(300);
	zn_browser_stop();
	{
		static const char *const w[] = { SET_OFF, "mdns_stop", "cable_down", NULL };
		CHECK(log_is(5, w) && zn_browser_now() == ZN_BROWSER_OFF);
	}
	g_cable_ready = true;
	ticks(500);
	CHECK(g_nlog == 8);
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	ticks(500);
	{
		static const char *const w[] = { SET_ON, "answer GUEST", "theme",
		                                 "cable_up", "mdns_start", ZN_USB, NULL };
		CHECK(log_is(8, w));
	}

	/* The game over before the address came: no ZyperNet after it */
	fresh();
	g_cable_ready = false;
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	ticks(200);
	zn_game_over();
	g_cable_ready = true;
	ticks(500);
	CHECK(g_nlog == 5);
	zn_browser_stop();
	{
		static const char *const w[] = { "unshare", SET_OFF, "mdns_stop", "cable_down", NULL };
		CHECK(log_is(5, w));
	}

	/* ZyperNet that will not start once the address is there: the tick's
	 * failure, said once over the game (the page may be closed by then) */
	fresh();
	g_cable_ready = false;
	g_spawn_fails = true;
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	ticks(200);
	g_cable_ready = true;
	ticks(100);
	{
		static const char *const w[] = { ZN_USB, "notice stopped", SET_OFF, NULL };
		CHECK(log_is(5, w) && zn_browser_now() == ZN_BROWSER_FAILED);
	}
	ticks(500);
	CHECK(g_nlog == 8);
	zn_browser_stop();
	{
		static const char *const w[] = { "mdns_stop", "cable_down", NULL };
		CHECK(log_is(8, w) && zn_browser_now() == ZN_BROWSER_OFF);
	}
}

/* Refused by Diatom (it is no game), or not answered: nothing else starts,
 * it says it failed, its link is none (nothing to close), and a Diatom that
 * did not answer in time is told off, in case it takes it late */
static void refused(void)
{
	static const char *const want[] = { SET_ON, "answer GUEST", NULL };
	static const char *const late[] = { SET_ON, "answer GUEST", SET_OFF, NULL };

	fresh();
	g_answer = "GUEST\ton=0";
	CHECK(!zn_browser_start("fceumm", ZN_WAY_HOTSPOT));
	CHECK(log_is(0, want) && zn_browser_now() == ZN_BROWSER_FAILED);
	CHECK(zn_browser_way() == ZN_WAY_NONE && !strcmp(code(), ""));
	zn_browser_stop();
	CHECK(g_nlog == 2 && zn_browser_now() == ZN_BROWSER_OFF);
	/* No answer in time */
	fresh();
	g_answer = NULL;
	CHECK(!zn_browser_start("fceumm", ZN_WAY_CABLE) && zn_browser_now() == ZN_BROWSER_FAILED);
	CHECK(log_is(0, late) && zn_browser_way() == ZN_WAY_NONE);
	zn_browser_stop();
	CHECK(g_nlog == 3);
	/* An answer that does not say on or off is none either */
	fresh();
	g_answer = "GUEST\tbuttons=0x01FD";
	CHECK(!zn_browser_start("fceumm", ZN_WAY_HOTSPOT));
	CHECK(log_is(0, late));
	/* No Diatom to send it to: nothing else is asked */
	fresh();
	g_resident_ok = false;
	CHECK(!zn_browser_start("fceumm", ZN_WAY_HOTSPOT) && zn_browser_now() == ZN_BROWSER_FAILED);
	CHECK(g_nlog == 1 && !strcmp(g_log[0], SET_ON) && zn_browser_way() == ZN_WAY_NONE);
	/* The hotspot that will not start: Diatom turned off again at once, and
	 * and the failed hotspot released before the page closes */
	fresh();
	g_hotspot_ok = false;
	CHECK(!zn_browser_start("fceumm", ZN_WAY_HOTSPOT) && zn_browser_now() == ZN_BROWSER_FAILED);
	CHECK(zn_browser_way() == ZN_WAY_NONE);
	zn_browser_stop();
	{
		static const char *const w[] = { SET_ON, "answer GUEST", "theme", "hotspot_start",
		                                 SET_OFF, "hotspot_stop", NULL };
		CHECK(log_is(0, w));
	}
	/* ZyperNet that will not start on the cable: said by the page, no notice */
	fresh();
	g_spawn_fails = true;
	CHECK(!zn_browser_start("fceumm", ZN_WAY_CABLE) && zn_browser_now() == ZN_BROWSER_FAILED);
	CHECK(zn_browser_way() == ZN_WAY_CABLE);
	zn_browser_stop();
	{
		static const char *const w[] = { SET_ON, "answer GUEST", "theme", "cable_up",
		                                 "mdns_start", ZN_USB, SET_OFF, "mdns_stop",
		                                 "cable_down", NULL };
		CHECK(log_is(0, w));
	}
}

/* However the game ends - Quit, a crash or Diatom gone, the power button,
 * the battery, a new game - the launcher says the game is over and calls
 * zn_browser_stop, which removes the share's file first (a Diatom killed before it
 * could leaves it, and ZyperNet tells its guests the game ended by the share
 * gone), then undoes the start in the reverse order; a second stop does
 * nothing. The page's stop, with the game going on, leaves the share to
 * Diatom. */
static void stop_after_any_end(void)
{
	/* Up on the hotspot with ZyperNet */
	{
		static const char *const want[] = { "unshare", "signal 4242 TERM", SET_OFF,
		                                    "hotspot_stop", NULL };
		int at;

		fresh();
		CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT));
		g_hs = HOTSPOT_UP;
		ticks(100);
		at = g_nlog;
		zn_game_over();
		zn_browser_stop();
		CHECK(log_is(at, want));
		CHECK(zn_browser_now() == ZN_BROWSER_OFF && zn_browser_way() == ZN_WAY_NONE && !zn_browser_coming());
		at = g_nlog;
		zn_game_over();
		zn_browser_stop();
		CHECK(g_nlog == at);
	}
	/* Stopped from the page, the game going on */
	{
		static const char *const want[] = { "signal 4242 TERM", SET_OFF, "hotspot_stop", NULL };
		int at;

		fresh();
		CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT));
		g_hs = HOTSPOT_UP;
		ticks(100);
		at = g_nlog;
		zn_browser_stop();
		CHECK(log_is(at, want));
	}
	/* Ended while the hotspot was still coming up: no ZyperNet to stop */
	{
		static const char *const want[] = { "unshare", SET_OFF, "hotspot_stop", NULL };
		int at;

		fresh();
		CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT));
		ticks(300);
		at = g_nlog;
		zn_game_over();
		zn_browser_stop();
		CHECK(log_is(at, want));
	}
	/* ZyperNet ended by itself with 0 first (Diatom dropped the share as the game
	 * ended): the game's end, so the tick says nothing and sends nothing */
	{
		static const char *const want[] = { "unshare", SET_OFF, "hotspot_stop", NULL };
		int at;

		fresh();
		CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT));
		g_hs = HOTSPOT_UP;
		g_guests = 1;
		ticks(200);
		at = g_nlog;
		g_alive = false;
		g_exit = 0;
		ticks(1000);
		CHECK(g_nlog == at);
		zn_game_over();
		zn_browser_stop();
		CHECK(log_is(at, want) && zn_browser_now() == ZN_BROWSER_OFF);
	}
	/* ZyperNet that does not go on SIGTERM gets SIGKILL a second later */
	{
		static const char *const want[] = { "unshare", "signal 4242 TERM", "signal 4242 KILL",
		                                    SET_OFF, "mdns_stop", "cable_down", NULL };
		int at;

		fresh();
		CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
		g_ignores_term = true;
		at = g_nlog;
		zn_game_over();
		zn_browser_stop();
		CHECK(log_is(at, want));
		CHECK(g_kill_at - g_term_at >= 1000 && g_kill_at - g_term_at < 1100);
	}
	/* On the cable, a guest in */
	{
		static const char *const want[] = { "unshare", "signal 4242 TERM", SET_OFF, "mdns_stop",
		                                    "cable_down", NULL };
		int at;

		fresh();
		CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
		g_guests = 1;
		ticks(200);
		at = g_nlog;
		zn_game_over();
		zn_browser_stop();
		CHECK(log_is(at, want));
		at = g_nlog;
		zn_browser_stop();
		CHECK(g_nlog == at);
	}
	/* Nothing on: nothing, the share's file included */
	fresh();
	zn_game_over();
	zn_browser_stop();
	CHECK(g_nlog == 0);
}

/* The game's end says nothing: once the launcher says the game is over, the
 * ticks that still come (a wait panel's on the way to the shelf) neither
 * tell a guest's leaving nor touch Diatom; and the share gone during the
 * game (Diatom ending it) is the same */
static void game_end_is_quiet(void)
{
	int at;

	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	g_guests = 1;
	ticks(200);
	CHECK(zn_browser_now() == ZN_BROWSER_CONNECTED);
	at = g_nlog;
	zn_game_over();
	g_guests = -1;
	g_alive = false;
	ticks(1000);
	CHECK(g_nlog == at && zn_browser_guests() == 0);
	zn_browser_theme();
	CHECK(g_nlog == at);
	/* The share gone before the launcher heard the game end */
	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	g_guests = 1;
	ticks(200);
	at = g_nlog;
	g_guests = -1;
	ticks(1000);
	CHECK(g_nlog == at && zn_browser_guests() == 0);
	zn_browser_stop();
	{
		static const char *const want[] = { "unshare", "signal 4242 TERM", SET_OFF, "mdns_stop",
		                                    "cable_down", NULL };
		CHECK(log_is(at, want));
	}
}

/* A notice when a guest's bit comes and when it goes, by player; bits past
 * the system's players are no player's */
static void guest_notices(void)
{
	static const char *const joined[] = { "notice 2 joined", NULL };
	static const char *const left[] = { "notice 2 left", NULL };
	int at;

	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	at = g_nlog;
	ticks(300);
	CHECK(g_nlog == at && zn_browser_now() == ZN_BROWSER_WAITING && zn_browser_guests() == 0);
	g_guests = 1;
	ticks(200);
	CHECK(log_is(at, joined) && zn_browser_now() == ZN_BROWSER_CONNECTED && zn_browser_guests() == 1);
	at = g_nlog;
	ticks(1000);
	CHECK(g_nlog == at);
	g_guests = 1 | 2;                         /* player 3: not on the NES */
	ticks(200);
	CHECK(g_nlog == at && zn_browser_guests() == 1);
	/* Gone: said after 5 s of it, and the row says connected until then */
	g_guests = 0;
	ticks(200);
	CHECK(g_nlog == at && zn_browser_now() == ZN_BROWSER_CONNECTED && zn_browser_guests() == 1);
	ticks(4600);
	CHECK(g_nlog == at && zn_browser_guests() == 1);
	ticks(300);
	CHECK(log_is(at, left) && zn_browser_now() == ZN_BROWSER_WAITING && zn_browser_guests() == 0);
	/* ZyperNet crashed with a guest in: one notice that the session stopped (its
	 * guest with it), Diatom off, and it failed */
	g_guests = 1;
	ticks(200);
	at = g_nlog;
	g_alive = false;
	g_exit = -1;
	ticks(100);
	{
		static const char *const want[] = { "notice stopped", SET_OFF, NULL };
		CHECK(log_is(at, want) && zn_browser_now() == ZN_BROWSER_FAILED && zn_browser_guests() == 0);
	}
	at = g_nlog;
	ticks(1000);                              /* and nothing more from the tick */
	CHECK(g_nlog == at);
	zn_browser_stop();
}

/* A guest's link that drops and comes back by itself (the page tries again
 * every 2 s): nothing said, the row connected throughout. An iPhone's did
 * right after it joined, and the handheld said "left" and "joined" over a
 * game nobody had left. A guest on the way out when the session stops, or the
 * game ends, is not said to go either. */
static void blip_says_nothing(void)
{
	static const char *const joined[] = { "notice 2 joined", NULL };
	int at;

	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	at = g_nlog;
	g_guests = 1;
	ticks(200);
	CHECK(log_is(at, joined));
	at = g_nlog;
	g_guests = 0;                             /* the link drops */
	ticks(2300);
	CHECK(g_nlog == at && zn_browser_guests() == 1 && zn_browser_now() == ZN_BROWSER_CONNECTED);
	g_guests = 1;                             /* and the page is back */
	ticks(200);
	CHECK(g_nlog == at && zn_browser_guests() == 1);
	ticks(6000);                              /* and stays: still nothing */
	CHECK(g_nlog == at);
	g_guests = 0;                             /* gone again, then stopped */
	ticks(1000);
	zn_browser_stop();
	{
		int i;
		bool said_left = false;

		for (i = at; i < g_nlog; i++)
			if (!strcmp(g_log[i], "notice 2 left")) said_left = true;
		CHECK(!said_left);
	}
	/* On the way out, then stopped and started again: the new start owes
	 * nobody a "left", and its first guest is said to join */
	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	g_guests = 1;
	ticks(200);
	g_guests = 0;
	ticks(1000);
	zn_browser_stop();
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	at = g_nlog;
	ticks(6000);
	CHECK(g_nlog == at && zn_browser_guests() == 0 && zn_browser_now() == ZN_BROWSER_WAITING);
	g_guests = 1;
	ticks(200);
	CHECK(log_is(at, joined) && zn_browser_guests() == 1);
	zn_browser_stop();
	/* Across the clock's wrap (a uint of milliseconds, 49 days): gone just
	 * before it, said gone 5 s later, just after it */
	fresh();
	g_clock = 0xFFFFF000u;                    /* 4 s before the wrap */
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	g_guests = 1;
	ticks(200);
	at = g_nlog;
	g_guests = 0;
	ticks(4500);                              /* past the wrap, 4.5 s gone */
	CHECK(g_nlog == at && zn_browser_guests() == 1 && g_clock < 0x1000u);
	ticks(800);
	{
		static const char *const left[] = { "notice 2 left", NULL };
		CHECK(log_is(at, left) && zn_browser_guests() == 0);
	}
	zn_browser_stop();
	/* The game ends while a guest is on the way out: nothing said */
	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	g_guests = 1;
	ticks(200);
	at = g_nlog;
	g_guests = 0;
	ticks(1000);
	zn_game_over();
	ticks(6000);
	{
		int i;
		bool said_left = false;

		for (i = at; i < g_nlog; i++)
			if (!strcmp(g_log[i], "notice 2 left")) said_left = true;
		CHECK(!said_left);
	}
	zn_browser_stop();
}

/* The hotspot that failed to come up, or went: ZN_BROWSER_FAILED, a notice that it
 * stopped, Diatom off at once, ZyperNet stopped without waiting, and the
 * hotspot released as soon as it has gone, when its guests were told */
static void hotspot_failures(void)
{
	int at;

	/* Share Screen may keep the hotspot: after a failed spawn or an exited
	 * child it is released at once, with nothing left to wait for. */
	for (int crash = 0; crash <= 1; crash++) {
		fresh();
		CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT));
		g_hs = HOTSPOT_UP;
		g_spawn_fails = !crash;
		ticks(100);
		if (crash) {
			g_alive = false;
			g_exit = -1;
			ticks(100);
		}
		CHECK(zn_browser_now() == ZN_BROWSER_FAILED && zn_browser_way() == ZN_WAY_NONE);
		CHECK(g_nlog && !strcmp(g_log[g_nlog - 1], "hotspot_stop"));
		at = g_nlog;
		zn_browser_stop();
		CHECK(g_nlog == at);
	}

	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT));
	at = g_nlog;
	g_hs = HOTSPOT_FAILED;
	ticks(100);
	{
		static const char *const want[] = { "notice stopped", SET_OFF, "hotspot_stop", NULL };
		CHECK(log_is(at, want) && zn_browser_now() == ZN_BROWSER_FAILED && !zn_browser_coming());
		CHECK(zn_browser_way() == ZN_WAY_NONE);
	}
	at = g_nlog;
	zn_browser_stop();
	CHECK(g_nlog == at);
	/* Up with ZyperNet, then hostapd gone */
	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT));
	g_hs = HOTSPOT_UP;
	ticks(100);
	at = g_nlog;
	g_hs = HOTSPOT_FAILED;
	ticks(100);
	{
		static const char *const want[] = { "notice stopped", "signal 4242 TERM", SET_OFF, NULL };
		CHECK(log_is(at, want) && zn_browser_now() == ZN_BROWSER_FAILED);
	}
	at = g_nlog;
	ticks(100);
	CHECK(g_nlog == at + 1 && !strcmp(g_log[at], "hotspot_stop"));
	zn_browser_stop();
	CHECK(g_nlog == at + 1);
	/* A start after a failure stops what was left first, and reads away
	 * Diatom's answer to the failure's on=0 */
	fresh();
	g_hotspot_ok = false;
	CHECK(!zn_browser_start("fceumm", ZN_WAY_HOTSPOT));
	g_hotspot_ok = true;
	at = g_nlog;
	CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT));
	{
		static const char *const want[] = { SET_ON,
		                                    "answer GUEST", "theme", "hotspot_start", NULL };
		CHECK(log_is(at, want));
	}
	zn_browser_stop();
}

/* A start after a stop or a failure takes Diatom's answer to its own on=1.
 * The stop's or the failure's on=0 was answered while nothing read Diatom's
 * lines (the game paused under the page, or the in-game menu), so that
 * GUEST on=0 waits ahead of the new one: read as this start's answer, the
 * start failed and played the deny sound while Diatom went on sharing every
 * frame with nobody. */
static void restart_reads_its_own_answer(void)
{
	static const char *const again_hot[] = { SET_ON, "answer GUEST",
	                                         "theme", "hotspot_start", NULL };
	int at;

	/* The page's A, A again: start, stop, start */
	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT));
	g_hs = HOTSPOT_UP;
	ticks(100);
	zn_browser_stop();
	CHECK(!g_diatom_on && g_queued == 1);
	at = g_nlog;
	CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT));
	CHECK(log_is(at, again_hot));
	CHECK(zn_browser_now() == ZN_BROWSER_WAITING && g_diatom_on && g_queued == 0);
	zn_browser_stop();
	CHECK(!g_diatom_on);
	/* The hotspot that did not come up (the tick's failure), then A */
	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT));
	g_hs = HOTSPOT_FAILED;
	ticks(100);
	CHECK(zn_browser_now() == ZN_BROWSER_FAILED && !g_diatom_on && g_queued == 1);
	g_hs = HOTSPOT_STARTING;
	at = g_nlog;
	CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT));
	{
		static const char *const want[] = { SET_ON,
		                                    "answer GUEST", "theme", "hotspot_start", NULL };
		CHECK(log_is(at, want));
	}
	CHECK(zn_browser_now() == ZN_BROWSER_WAITING && g_diatom_on);
	/* ZyperNet that did not start on the cable, then A */
	fresh();
	g_spawn_fails = true;
	CHECK(!zn_browser_start("fceumm", ZN_WAY_CABLE) && !g_diatom_on && g_queued == 1);
	g_spawn_fails = false;
	at = g_nlog;
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	{
		static const char *const want[] = { "mdns_stop", "cable_down", SET_ON,
		                                    "answer GUEST", "theme", "cable_up", "mdns_start",
		                                    ZN_USB, NULL };
		CHECK(log_is(at, want));
	}
	CHECK(zn_browser_now() == ZN_BROWSER_WAITING && g_diatom_on);
	/* More than one waiting: a Diatom that answered a start's on=1 only
	 * after its time, and then the on=0 that start sent it. Every one is
	 * read away, and the next start is what Diatom says to it. */
	fresh();
	g_answer = NULL;
	CHECK(!zn_browser_start("fceumm", ZN_WAY_CABLE));
	g_answer = "GUEST\ton=1\tbuttons=0x01FD\tplayers=2";
	queue(g_answer, g_id);
	queue("GUEST\ton=0", g_id);
	at = g_nlog;
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE) && g_diatom_on && g_queued == 0);
	CHECK(at < g_nlog && !strcmp(g_log[at], SET_ON));
	zn_browser_stop();
	/* Nothing waiting: nothing read, the start as it always was */
	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT) && g_nlog == 4 && !strcmp(g_log[0], SET_ON));
	zn_browser_stop();
}

/* ---- on the Wi-Fi network the handheld has joined ---------------------- */

/* Diatom, the theme, then the name on the network's address and ZyperNet
 * there with its door, at once when the handheld has the address: no
 * hotspot, no cable's link, and the radio left as it is by the stop */
static void start_order_network(void)
{
	static const char *const want[] = { SET_ON, "answer GUEST", "theme", "net_mdns " NET_ADDR,
	                                    ZN_NET, NULL };
	static const char *const joined[] = { "notice 2 joined", NULL };
	static const char *const stop[] = { "signal 4242 TERM", SET_OFF, "mdns_stop", NULL };

	int looks;

	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK));
	CHECK(log_is(0, want));
	CHECK(zn_browser_now() == ZN_BROWSER_WAITING && zn_browser_way() == ZN_WAY_NETWORK);
	CHECK(!zn_browser_coming());
	ticks(100);
	CHECK(!strcmp(pin(), "4071") && g_pins == 1);
	CHECK(!strcmp(code(), NET_CODE) && !strcmp(addr(), NET_ADDR));
	/* A guest comes; the address looked at once a second, the same each
	 * time, says nothing */
	looks = g_net_looks;
	g_guests = 1;
	ticks(3000);
	CHECK(log_is(5, joined) && zn_browser_now() == ZN_BROWSER_CONNECTED);
	CHECK(g_net_looks - looks == 3);
	zn_browser_stop();
	CHECK(log_is(6, stop));
	CHECK(zn_browser_now() == ZN_BROWSER_OFF && zn_browser_way() == ZN_WAY_NONE);
	CHECK(!strcmp(code(), "") && !strcmp(code(), ""));
	/* ZyperNet that will not start: a failed start, the share told off */
	fresh();
	g_spawn_fails = true;
	CHECK(!zn_browser_start("fceumm", ZN_WAY_NETWORK) && zn_browser_now() == ZN_BROWSER_FAILED);
	{
		static const char *const w[] = { SET_ON, "answer GUEST", "theme", "net_mdns " NET_ADDR,
		                                 ZN_NET, SET_OFF, NULL };
		CHECK(log_is(0, w));
	}
	zn_browser_stop();
	CHECK(g_nlog == 7 && !strcmp(g_log[6], "mdns_stop"));
	/* A name that would not start: ZyperNet all the same, the name not asked
	 * again (wlan0 had its address: nothing later mends it), and nothing
	 * to take away at the stop */
	fresh();
	g_name_ok = false;
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK) && log_is(0, want));
	ticks(3000);
	CHECK(g_nlog == 5 && zn_browser_now() == ZN_BROWSER_WAITING);
	zn_browser_stop();
	{
		static const char *const w[] = { "signal 4242 TERM", SET_OFF, NULL };
		CHECK(log_is(5, w));
	}
}

/* The door is the game's: ZyperNet makes it at the first start on the network,
 * and the launcher gives the same one to the next start (a friend's page that
 * comes back plays again by itself). It is never said on the hotspot, and is
 * gone with the game, a session on or not: the next game has a new one. */
static void door_is_the_games(void)
{
	fresh();
	CHECK(!strcmp(pin(), "") && !strcmp(code(), ""));
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK) && !strcmp(g_log[g_nlog - 1], ZN_NET));
	ticks(100);
	CHECK(!strcmp(pin(), "4071") && !strcmp(code(), NET_CODE));
	zn_browser_stop();
	CHECK(!strcmp(pin(), "") && !strcmp(code(), ""));
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK) && !strcmp(g_log[g_nlog - 1], ZN_AGAIN));
	ticks(100);
	CHECK(!strcmp(pin(), "4071") && !strcmp(code(), NET_CODE) && g_pins == 1);
	zn_browser_stop();
	/* The hotspot in the same game asks for nothing, and keeps the door */
	CHECK(zn_browser_start("fceumm", ZN_WAY_HOTSPOT));
	g_hs = HOTSPOT_UP;
	ticks(200);
	CHECK(!strcmp(g_log[g_nlog - 1], ZN_HOT) && !strcmp(code(), "http://10.42.1.1/play/"));
	CHECK(!strcmp(pin(), ""));
	zn_browser_stop();
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK) && !strcmp(g_log[g_nlog - 1], ZN_AGAIN));
	ticks(100);
	CHECK(!strcmp(pin(), "4071"));
	zn_browser_stop();
	/* Over with no session: gone, and the next game's is another */
	zn_game_over();
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK) && !strcmp(g_log[g_nlog - 1], ZN_NET));
	ticks(100);
	CHECK(!strcmp(pin(), "5182") && g_pins == 2);
	/* Over with it on: gone at once, before the stop, and nothing that
	 * ZyperNet still says brings it back */
	zn_game_over();
	CHECK(!strcmp(pin(), ""));
	zn_says("DOOR " KEY " 5182 1");
	zn_browser_stop();
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK) && !strcmp(g_log[g_nlog - 1], ZN_NET));
	zn_browser_stop();
	/* Stopped before it said its door: no page had it, so a new one next */
	fresh();
	g_mute = true;
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK));
	ticks(300);
	CHECK(!strcmp(pin(), "") && !strcmp(code(), "") && zn_browser_now() == ZN_BROWSER_WAITING);
	zn_browser_stop();
	g_mute = false;
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK) && !strcmp(g_log[g_nlog - 1], ZN_NET));
	ticks(100);
	CHECK(!strcmp(pin(), "4071"));
	zn_browser_stop();
	/* It takes no line: a failed start, never one with another door */
	g_deaf = true;
	CHECK(!zn_browser_start("fceumm", ZN_WAY_NETWORK) && zn_browser_now() == ZN_BROWSER_FAILED);
	zn_browser_stop();
	CHECK(!g_alive);
}

/* The count of wrong PINs lasts as long as the PIN. A stop and a start after
 * wrong ones goes on from it, its last one too, which comes with the end. At
 * DOOR_MAX the PIN goes from the page and the code stays, and the next start
 * has a new PIN. */
static void pin_count_lasts(void)
{
	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK));
	ticks(100);
	zn_says("WRONG 2");
	ticks(100);
	CHECK(!strcmp(pin(), "4071"));
	zn_says("WRONG 3");
	zn_browser_stop();
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK) && !strcmp(g_log[g_nlog - 1], ZN_AGAIN));
	ticks(100);
	CHECK(!strcmp(g_told, "DOOR " KEY " 4071 3"));
	CHECK(!strcmp(pin(), "4071") && g_pins == 1);
	zn_says("WRONG 4");
	ticks(100);
	CHECK(!strcmp(pin(), "4071"));
	zn_says("WRONG 5");
	ticks(100);
	CHECK(DOOR_MAX == 5 && !strcmp(pin(), "") && !strcmp(code(), NET_CODE));
	zn_browser_stop();
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK) && !strcmp(g_log[g_nlog - 1], ZN_AGAIN));
	ticks(100);
	CHECK(!strcmp(pin(), "5182") && g_pins == 2 && !strcmp(code(), NET_CODE));
	/* A clean stop and start: the new PIN kept */
	zn_browser_stop();
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK));
	ticks(100);
	CHECK(!strcmp(pin(), "5182") && g_pins == 2);
	zn_browser_stop();
}

/* Back from the handheld's own Wi-Fi the network has no address yet: ZyperNet
 * once it has, the address looked at four times a second, not every tick,
 * and "Starting" meanwhile (zn_browser_coming); the failure after 30 s, said once
 * over the game, and none of the 30 while the hotspot's end still gives the
 * Wi-Fi back; a stop or the game's end first, and no ZyperNet after them */
static void network_joins(void)
{
	static const char *const begun[] = { SET_ON, "answer GUEST", "theme", NULL };
	static const char *const there[] = { "net_mdns " NET_ADDR, ZN_NET, NULL };
	static const char *const gone[] = { "notice stopped", SET_OFF, NULL };
	int looks;

	fresh();
	g_net[0] = '\0';
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK));
	CHECK(log_is(0, begun));
	CHECK(zn_browser_coming() && zn_browser_now() == ZN_BROWSER_WAITING && zn_browser_way() == ZN_WAY_NETWORK);
	CHECK(!strcmp(code(), "") && !strcmp(pin(), ""));
	looks = g_net_looks;
	ticks(3000);
	CHECK(g_nlog == 3 && zn_browser_coming() && g_net_looks - looks == 10);
	snprintf(g_net, sizeof g_net, "%s", NET_ADDR);
	ticks(300);
	CHECK(log_is(3, there) && !zn_browser_coming() && zn_browser_now() == ZN_BROWSER_WAITING);
	CHECK(!strcmp(code(), NET_CODE) && !strcmp(pin(), "4071"));
	zn_browser_stop();

	/* Never back */
	fresh();
	g_net[0] = '\0';
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK));
	ticks(29700);
	CHECK(g_nlog == 3 && zn_browser_now() == ZN_BROWSER_WAITING && zn_browser_coming());
	ticks(600);
	CHECK(log_is(3, gone) && zn_browser_now() == ZN_BROWSER_FAILED && !zn_browser_coming());
	CHECK(zn_browser_way() == ZN_WAY_NETWORK);
	ticks(5000);
	CHECK(g_nlog == 5);
	zn_browser_stop();
	CHECK(g_nlog == 5 && zn_browser_now() == ZN_BROWSER_OFF);

	/* The hotspot's end first, longer than a join has */
	fresh();
	g_net[0] = '\0';
	g_turning = true;
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK));
	ticks(40000);
	CHECK(g_nlog == 3 && zn_browser_coming());
	g_turning = false;
	ticks(29000);
	CHECK(g_nlog == 3 && zn_browser_coming());
	ticks(1300);
	CHECK(log_is(3, gone) && zn_browser_now() == ZN_BROWSER_FAILED);
	zn_browser_stop();

	/* Stopped while it joins, then the address: nothing after the stop */
	fresh();
	g_net[0] = '\0';
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK));
	ticks(500);
	zn_browser_stop();
	CHECK(g_nlog == 4 && !strcmp(g_log[3], SET_OFF) && !zn_browser_coming());
	snprintf(g_net, sizeof g_net, "%s", NET_ADDR);
	ticks(1000);
	CHECK(g_nlog == 4);

	/* The game over while it joins: no ZyperNet after it */
	fresh();
	g_net[0] = '\0';
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK));
	ticks(500);
	zn_game_over();
	snprintf(g_net, sizeof g_net, "%s", NET_ADDR);
	ticks(1000);
	CHECK(g_nlog == 3 && !zn_browser_coming());
	zn_browser_stop();
	{
		static const char *const w[] = { "unshare", SET_OFF, NULL };
		CHECK(log_is(3, w));
	}
}

/* The network's address gone, or another one (DHCP gave a new lease): ZyperNet
 * is bound to the old one and a friend's page cannot follow, so it fails,
 * said once over the game, ZyperNet told to go and Diatom off at once; the
 * stop takes the name away and leaves the Wi-Fi as it is */
static void network_failures(void)
{
	static const char *const want[] = { "notice stopped", "signal 4242 TERM", SET_OFF, NULL };
	static const char *const stop[] = { "mdns_stop", NULL };
	int at;

	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK));
	g_guests = 1;
	ticks(200);
	at = g_nlog;
	g_net[0] = '\0';
	ticks(1000);
	CHECK(log_is(at, want) && zn_browser_now() == ZN_BROWSER_FAILED && zn_browser_guests() == 0);
	ticks(3000);
	CHECK(g_nlog == at + 3);
	at = g_nlog;
	zn_browser_stop();
	CHECK(log_is(at, stop) && zn_browser_now() == ZN_BROWSER_OFF);

	fresh();
	CHECK(zn_browser_start("fceumm", ZN_WAY_NETWORK));
	ticks(200);
	at = g_nlog;
	snprintf(g_net, sizeof g_net, "%s", "192.168.1.80");
	ticks(1000);
	CHECK(log_is(at, want) && zn_browser_now() == ZN_BROWSER_FAILED);
	at = g_nlog;
	zn_browser_stop();
	CHECK(log_is(at, stop));
}

/* What the launcher said of the way since the last look */
static bool told(int fd, const char *want)
{
	char line[128];
	const ssize_t n = recv(fd, line, sizeof line - 1, MSG_DONTWAIT);

	line[n > 0 ? n : 0] = '\0';
	if (strcmp(line, want)) fprintf(stderr, "told \"%s\", not \"%s\"\n", line, want);
	return !strcmp(line, want);
}

/* The cable out of a match that plays, and in again: the way comes back, with
 * whatever addresses it has then, and the match's ZyperNet hears of each change
 * once. One that has not begun, and a relay's, end as the way does. */
static void held_way(void)
{
	static mp_room room;
	int fd[2];

	for (int begun = 0; begun < 2; begun++) {
		fresh();
		memset(&room, 0, sizeof room);
		CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, fd) && !fcntl(fd[0], F_SETFL, O_NONBLOCK));
		g_peer = true;
		CHECK(zn_path_open(&room.path, ZN_WAY_CABLE, true, g_clock));
		CHECK(zn_path_tick(&room.path, g_clock) == ZN_PATH_UP);
		room.session.stage = MP_READY;
		room.session.fd = fd[0];
		room.session.link = -1;
		zn_match_room(&room);
		zn_tick(g_clock);
		CHECK(told(fd[1], ""));
		if (begun) CHECK(write(fd[1], "BACK\n", 5) == 5);
		zn_tick(g_clock + 10);
		zn_tick(g_clock + 20);
		CHECK(told(fd[1], begun ? "WAY 10.43.0.1 10.43.0.2\n" : ""));
		g_peer = false;
		for (int i = 0; i < 3; i++) zn_tick(g_clock + 30 + 10 * i);
		CHECK(told(fd[1], begun ? "WAY\n" : "") && room.path.state == (begun ? ZN_PATH_COMING : ZN_PATH_LOST));
		zn_tick(g_clock + 90000);
		CHECK(told(fd[1], ""));
		g_peer = true;
		for (int i = 0; i < 3; i++) zn_tick(g_clock + 90010 + 10 * i);
		CHECK(told(fd[1], begun ? "WAY 10.43.0.1 10.43.0.2\n" : "") && room.path.state == (begun ? ZN_PATH_UP : ZN_PATH_LOST));
		CHECK(g_nlog == 0);
		if (begun) {
			/* What the match says of it, and a line that says no time */
			CHECK(write(fd[1], "AWAY 120\n", 9) == 9 && mp_away(&room.session) && mp_away_left(&room.session) == 120);
			g_clock += 30500;
			CHECK(mp_away_left(&room.session) == 90);
			g_clock += 90000;
			CHECK(mp_away_left(&room.session) == 0 && mp_away(&room.session));
			CHECK(write(fd[1], "BACK\n", 5) == 5 && !mp_away(&room.session) && room.session.stage == MP_READY);
			CHECK(write(fd[1], "AWAY soon\n", 10) == 10 && !mp_away(&room.session) && room.session.stage == MP_ERROR);
		}
		zn_match_way(NULL);
		zn_path_close(&room.path);
		if (room.session.fd >= 0) close(fd[0]);
		close(fd[1]);
	}
}

/* The way to another handheld: the same ones, with no name, since no page is
 * served; on the cable its own link, which has both addresses or is gone */
static void other_handheld(void)
{
	zn_path p;

	fresh();
	g_peer = false;
	CHECK(zn_path_open(&p, ZN_WAY_CABLE, true, g_clock) && p.state == ZN_PATH_COMING && g_nlog == 0);
	CHECK(zn_path_tick(&p, g_clock + 60000) == ZN_PATH_COMING && !g_ready_asks);
	g_peer = true;
	CHECK(zn_path_tick(&p, g_clock + 60100) == ZN_PATH_UP && !strcmp(p.self, "10.43.0.1") && !strcmp(p.other, "10.43.0.2"));
	g_peer = false;
	CHECK(zn_path_tick(&p, g_clock + 60200) == ZN_PATH_LOST && zn_path_tick(&p, g_clock + 60300) == ZN_PATH_LOST);
	zn_path_close(&p);
	CHECK(g_nlog == 1 && !strcmp(g_log[0], "peer_cable_end") && p.way == ZN_WAY_NONE);
	zn_path_close(&p);
	CHECK(g_nlog == 1);

	fresh();
	CHECK(zn_path_open(&p, ZN_WAY_HOTSPOT, true, g_clock) && p.state == ZN_PATH_COMING);
	g_hs = HOTSPOT_UP;
	CHECK(zn_path_tick(&p, g_clock) == ZN_PATH_UP && !strcmp(p.self, ZN_HOTSPOT_ADDR) && !p.named && !g_hot_name);
	/* In its match ZyperNet's tick moves it along, with no browser on: the
	 * hotspot answers a phone only so */
	g_hs_polls = 0;
	zn_tick(g_clock);
	CHECK(!g_hs_polls);
	zn_match_way(&p);
	zn_tick(g_clock);
	zn_tick(g_clock + 100);
	CHECK(g_hs_polls == 2 && p.state == ZN_PATH_UP && !zn_page_served());
	g_hs = HOTSPOT_FAILED;
	zn_tick(g_clock + 200);
	zn_tick(g_clock + 300);
	CHECK(g_hs_polls == 3 && p.state == ZN_PATH_LOST);
	zn_match_way(NULL);
	zn_path_close(&p);
	{
		static const char *const want[] = { "hotspot_start", "hotspot_stop", NULL };
		CHECK(log_is(0, want));
	}

	/* A DS game's browser: the page is there from the way's start, so a
	 * share leaves it port 80 and the name */
	fresh();
	CHECK(zn_path_open(&p, ZN_WAY_HOTSPOT, false, g_clock) && !zn_page_served());
	zn_match_way(&p);
	CHECK(zn_page_served());
	g_hs = HOTSPOT_UP;
	zn_tick(g_clock);
	CHECK(p.state == ZN_PATH_UP && p.named && zn_page_served());
	g_hs = HOTSPOT_FAILED;
	zn_tick(g_clock + 100);
	CHECK(p.state == ZN_PATH_LOST && !zn_page_served());
	zn_match_way(NULL);
	zn_path_close(&p);

	fresh();
	CHECK(zn_path_open(&p, ZN_WAY_NETWORK, true, g_clock) && p.state == ZN_PATH_UP && !strcmp(p.self, NET_ADDR));
	zn_path_close(&p);
	CHECK(g_nlog == 0);
}

/* A handheld's own network by its name alone: what goes in comes out, and a
 * network of another kind is none */
static void own_names(void)
{
	static const char *const bad[] = { "ZyperOS-4268", "ZyperOS-Link-Pixel 2 7F2A", "ZyperOS-Share-Pixel 2 7F2A", "MyHome",
	                                   "ZyperOS-GB-", "ZyperOS-PSP-Pixel 2 7F2A", "ZyperOS-GB", "ZyperOS-GB-Caf\xc3\xa9", "" };
	static const char *const tags[] = { "NES", "SFC", "N64", "GB", "GBC", "GBA", "NDS" };
	zn_own o;
	char name[24];

	for (unsigned i = 0; i < sizeof tags / sizeof *tags; i++) {
		/* The longest name there is (handname.h's HANDNAME_MODEL_MAX) */
		CHECK(zn_own_name(mp_system(tags[i]), "RG35XX SP Pro2 7F2A", &o) && strlen(o.ssid) <= 32 && !*o.bssid);
		CHECK(zn_own_read(o.ssid, name, sizeof name) == mp_system(tags[i]) && !strcmp(name, "RG35XX SP Pro2 7F2A"));
	}
	CHECK(!zn_own_name(NULL, "a", &o) && !zn_own_name(mp_system("GB"), "", &o) && !zn_own_name(mp_system("GB"), "a\tb", &o));
	CHECK(!zn_own_name(mp_system("GB"), "a name of twenty-four by", &o));
	for (unsigned i = 0; i < sizeof bad / sizeof *bad; i++) CHECK(!zn_own_read(bad[i], name, sizeof name));
	CHECK(strlen(ZN_OWN_PASS) >= 8 && strlen(ZN_OWN_PASS) <= 15);    /* WPA2's least, hotspot_start_named's most */
}

static zn_own air(const char *tag, const char *name, const char *bssid)
{
	zn_own o;
	CHECK(zn_own_name(mp_system(tag), name, &o));
	snprintf(o.bssid, sizeof o.bssid, "%s", bssid);
	return o;
}

/* A guest's Wi-Fi drops the host's network, and the system takes its address
 * away: it is joined again for as long as the match waits, with the same address
 * or another one. The host's own network that went is gone. */
static void held_radio(void)
{
	static const char *const again[] = { "10.42.1.20", "10.42.1.21" };
	static mp_room room;
	const zn_own net = air("NES", "A 0001", "02:00:00:00:00:01");
	char want[64];
	int fd[2];

	for (int i = 0; i < 2; i++) {
		fresh();
		memset(&room, 0, sizeof room);
		CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, fd) && !fcntl(fd[0], F_SETFL, O_NONBLOCK));
		g_join = 1;
		g_join_addr = again[0];
		snprintf(g_net, sizeof g_net, "%s", again[0]);
		CHECK(zn_path_own(&room.path, &net, false, g_clock) && zn_path_tick(&room.path, g_clock) == ZN_PATH_UP);
		room.session.stage = MP_READY;
		room.session.fd = fd[0];
		room.session.link = -1;
		zn_match_room(&room);
		CHECK(write(fd[1], "BACK\n", 5) == 5);
		zn_tick(g_clock + 10);
		zn_tick(g_clock + 20);
		CHECK(told(fd[1], "WAY 10.42.1.20 " ZN_HOTSPOT_ADDR "\n"));
		g_join = 0;
		g_join_addr = "";
		g_net[0] = '\0';
		zn_tick(g_clock + 1100);
		CHECK(told(fd[1], "WAY\n") && room.path.state == ZN_PATH_COMING);
		/* Longer than one join may take, and it is looked for still */
		for (unsigned ms = 1200; ms < 100000; ms += 100) zn_tick(g_clock + ms);
		CHECK(told(fd[1], "") && room.path.state == ZN_PATH_COMING);
		g_join = 1;
		g_join_addr = again[i];
		snprintf(g_net, sizeof g_net, "%s", again[i]);
		for (unsigned ms = 100000; ms < 103000; ms += 100) zn_tick(g_clock + ms);
		snprintf(want, sizeof want, "WAY %s " ZN_HOTSPOT_ADDR "\n", again[i]);
		CHECK(told(fd[1], want) && room.path.state == ZN_PATH_UP);
		zn_match_way(NULL);
		zn_path_close(&room.path);
		close(fd[0]);
		close(fd[1]);
		/* One join from its start to the match's end */
		static const char *const all[] = { "join ZyperOS-NES-A 0001 02:00:00:00:00:01", "own_waits 1", "own_waits 0", "join_end", NULL };
		CHECK(log_is(0, all) && g_wait_ups == 2);
	}
}

/* The host's own network, whose Wi-Fi adapter lost contact: the same one again,
 * however long the adapter is out, and the match is told of both */
static void held_own(void)
{
	static mp_room room;
	const zn_own net = air("NES", "A 0001", "02:00:00:00:00:01");
	int fd[2];

	fresh();
	memset(&room, 0, sizeof room);
	CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, fd) && !fcntl(fd[0], F_SETFL, O_NONBLOCK));
	g_hs = HOTSPOT_UP;
	CHECK(zn_path_own(&room.path, &net, true, g_clock) && zn_path_tick(&room.path, g_clock) == ZN_PATH_UP && !zn_path_again(&room.path, g_clock));
	room.session.stage = MP_READY;
	room.session.fd = fd[0];
	room.session.link = -1;
	zn_match_room(&room);
	CHECK(write(fd[1], "BACK\n", 5) == 5);
	zn_tick(g_clock + 10);
	zn_tick(g_clock + 20);
	CHECK(told(fd[1], "WAY " ZN_HOTSPOT_ADDR " -\n"));
	for (unsigned i = 0, at = g_clock; i < 2; i++, at += 120000) {
		g_hs = HOTSPOT_FAILED;
		zn_tick(at + 30);
		CHECK(told(fd[1], "WAY\n") && room.path.state == ZN_PATH_COMING);
		for (unsigned ms = 40; ms < 110000; ms += 100) zn_tick(at + ms);
		CHECK(told(fd[1], "") && room.path.state == ZN_PATH_COMING);
		g_hs = HOTSPOT_UP;
		zn_tick(at + 110000);
		zn_tick(at + 110010);
		CHECK(told(fd[1], "WAY " ZN_HOTSPOT_ADDR " -\n") && room.path.state == ZN_PATH_UP);
	}
	/* One that failed with its adapter in has no second try */
	g_hs = HOTSPOT_FAILED;
	g_hs_in = true;
	for (unsigned ms = 0; ms < 1000; ms += 100) zn_tick(g_clock + 240000 + ms);
	CHECK(told(fd[1], "WAY\n") && room.path.state == ZN_PATH_LOST);
	zn_match_way(NULL);
	zn_path_close(&room.path);
	close(fd[0]);
	close(fd[1]);
	static const char *const all[] = { "own_start ZyperOS-NES-A 0001", "own_return", "own_waits 1", "own_waits 0",
	                                   "own_return", "own_waits 1", "own_waits 0", "own_stop", NULL };
	CHECK(log_is(0, all) && g_wait_ups == 3);
	/* The match over while it waits: the port is as it was */
	fresh();
	g_hs_in = false;
	g_hs = HOTSPOT_UP;
	CHECK(zn_path_own(&room.path, &net, true, g_clock) && zn_path_tick(&room.path, g_clock) == ZN_PATH_UP);
	g_hs = HOTSPOT_FAILED;
	CHECK(zn_path_tick(&room.path, g_clock) == ZN_PATH_LOST && zn_path_again(&room.path, g_clock));
	zn_path_tick(&room.path, g_clock + 10);
	CHECK(g_waits);
	zn_path_close(&room.path);
	CHECK(!g_waits);
}

/* A row stays while its handheld waits, and the cursor goes with it */
static void near_list(void)
{
	zn_near n = {0};
	zn_own heard[ZN_HEARD_MAX];

	heard[0] = air("GBA", "C 0003", "02:00:00:00:00:01");
	heard[1] = air("GBA", "C 0003", "02:00:00:00:00:02");     /* two handhelds under one name */
	heard[2] = heard[0];
	heard[3] = air("NES", "A 0001", "02:00:00:00:00:03");
	snprintf(heard[4].ssid, sizeof heard[4].ssid, "ZyperOS-4268");
	zn_near_heard(&n, heard, 5);
	CHECK(n.count == 3 && n.selected == 0 && n.host[0].profile == mp_system("GBA") && !strcmp(n.host[0].name, "C 0003"));
	CHECK(!zn_near_same(&n.host[0], &n.host[1]) && n.host[2].profile == mp_system("NES") && !strcmp(n.host[2].name, "A 0001"));
	/* The first one goes, the cursor stays on its handheld */
	n.selected = 2;
	heard[0] = n.host[2].own;
	heard[1] = n.host[1].own;
	zn_near_heard(&n, heard, 2);
	CHECK(n.count == 2 && n.selected == 1 && !strcmp(n.host[1].own.bssid, "02:00:00:00:00:03"));
	/* The scan hears them in another order, and the rows stay; a new one is last */
	heard[2] = air("GB", "B 0002", "02:00:00:00:00:04");
	zn_near_heard(&n, heard, 3);
	CHECK(n.count == 3 && n.selected == 1 && !strcmp(n.host[0].own.bssid, "02:00:00:00:00:02") && !strcmp(n.host[2].name, "B 0002"));
	/* The one under the cursor goes: the next one, or the last */
	n.selected = 2;
	zn_near_heard(&n, heard, 2);
	CHECK(n.count == 2 && n.selected == 1);
	zn_near_heard(&n, heard, 0);
	CHECK(!n.count && !n.selected);
	for (int i = 0; i <= ZN_NEAR_MAX; i++) {
		char name[12];
		snprintf(name, sizeof name, "D %04d", i);
		heard[i] = air("GB", name, "");
	}
	zn_near_heard(&n, heard, ZN_NEAR_MAX + 1);
	CHECK(n.count == ZN_NEAR_MAX && !strcmp(n.host[7].name, "D 0007"));
	/* As many networks as a scan gives, each name as long as one can be, and
	 * those of the list last: not one row is another handheld's */
	n.selected = 7;
	for (int i = 0; i < ZN_HEARD_MAX - ZN_NEAR_MAX; i++) {
		snprintf(heard[i].ssid, sizeof heard[i].ssid, "ZyperOS-GB-Nobody in the list %02d", i);
		CHECK(strlen(heard[i].ssid) == 32);
	}
	for (int i = 0; i < ZN_NEAR_MAX; i++) heard[ZN_HEARD_MAX - 1 - i] = n.host[i].own;
	zn_near_heard(&n, heard, ZN_HEARD_MAX);
	CHECK(n.count == ZN_NEAR_MAX && n.selected == 7 && !strcmp(n.host[0].name, "D 0000") && !strcmp(n.host[7].name, "D 0007"));
	/* One goes, and a row is free for one of the others */
	heard[ZN_HEARD_MAX - 1] = heard[0];
	zn_near_heard(&n, heard, ZN_HEARD_MAX);
	CHECK(n.count == ZN_NEAR_MAX && n.selected == 6 && !strcmp(n.host[6].name, "D 0007") &&
	      !strcmp(n.host[7].name, "Nobody in the list 00"));
}

/* Wireless between two handhelds: each one's own network, and the Wi-Fi as it
 * was after it */
static void own_network(void)
{
	zn_path p = {0};
	zn_near n = {0};
	zn_own net = air("GB", "A 0001", "");
	unsigned t;

	/* The host's: up, and gone is lost */
	fresh();
	CHECK(zn_path_own(&p, &net, true, g_clock) && p.state == ZN_PATH_COMING && p.peer);
	CHECK(zn_path_tick(&p, g_clock + 60000) == ZN_PATH_COMING);
	g_hs = HOTSPOT_UP;
	CHECK(zn_path_tick(&p, g_clock) == ZN_PATH_UP && !strcmp(p.self, ZN_HOTSPOT_ADDR) && !*p.other && !p.named);
	CHECK(zn_path_tick(&p, g_clock + 100) == ZN_PATH_UP);
	g_hs = HOTSPOT_FAILED;
	CHECK(zn_path_tick(&p, g_clock + 200) == ZN_PATH_LOST);
	zn_path_close(&p);
	zn_path_close(&p);
	{
		static const char *const want[] = { "own_start ZyperOS-GB-A 0001", "own_stop", NULL };
		CHECK(log_is(0, want));
	}
	fresh();
	g_hotspot_ok = false;
	p = (zn_path){0};
	CHECK(!zn_path_own(&p, &net, true, g_clock));
	zn_path_close(&p);
	CHECK(g_nlog == 2 && !strcmp(g_log[1], "own_stop"));

	/* A guest looks: a scan at once and another one 3 s after its end, and
	 * the network that it has joined stays as it is */
	fresh();
	g_scans = 0;
	g_scan = 0;
	t = g_clock;
	p = (zn_path){ .way = ZN_WAY_NONE };
	zn_path_look(&p, &n, t);
	zn_path_look(&p, &n, t + 2000);
	CHECK(g_scans == 1 && !n.count);
	g_air[0] = air("SFC", "B 0002", "02:00:00:00:00:02");
	g_airs = g_scan = 1;
	zn_path_look(&p, &n, t + 2100);
	CHECK(n.count == 1 && n.host[0].profile == mp_system("SFC"));
	zn_path_look(&p, &n, t + 5000);
	CHECK(g_scans == 1);
	zn_path_look(&p, &n, t + 5100);
	g_scan = -1;
	zn_path_look(&p, &n, t + 5200);
	CHECK(g_scans == 2 && n.count == 1);     /* one that failed heard nothing, and takes nobody off */
	CHECK(!g_nlog && !p.state && !*p.self && !*p.other);

	/* It picks that one: its network, an address on it and no other one's */
	net = n.host[0].own;
	g_join = 0;
	g_join_addr = "";
	t = g_clock + 91000;
	CHECK(zn_path_own(&p, &net, false, t) && p.state == ZN_PATH_COMING && p.peer);
	CHECK(zn_path_tick(&p, t + 1000) == ZN_PATH_COMING);
	g_join = 1;
	g_join_addr = NET_ADDR;
	CHECK(zn_path_tick(&p, t + 2000) == ZN_PATH_COMING);
	g_join_addr = "10.42.1.20";
	snprintf(g_net, sizeof g_net, "10.42.1.20");
	CHECK(zn_path_tick(&p, t + 3000) == ZN_PATH_UP && !strcmp(p.self, "10.42.1.20") && !strcmp(p.other, ZN_HOTSPOT_ADDR));
	CHECK(zn_path_tick(&p, t + 5000) == ZN_PATH_UP);
	g_net[0] = '\0';
	CHECK(zn_path_tick(&p, t + 7000) == ZN_PATH_LOST);
	zn_path_close(&p);
	zn_path_close(&p);
	{
		static const char *const want[] = { "join ZyperOS-SFC-B 0002 02:00:00:00:00:02", "join_end", NULL };
		CHECK(log_is(0, want));      /* one end for the scans and the join */
	}

	/* A network that does not join, one that would not be asked, and a guest
	 * that looked alone: the Wi-Fi back each time */
	for (int i = 0; i < 3; i++) {
		fresh();
		g_join = 0;
		g_scan = 1;
		p = (zn_path){ .way = ZN_WAY_NONE };
		zn_path_look(&p, &n, g_clock);
		if (i < 2) {
			g_hotspot_ok = !i;
			CHECK(zn_path_own(&p, &net, false, g_clock) == !i);
			if (!i) CHECK(zn_path_tick(&p, g_clock + 29999) == ZN_PATH_COMING && zn_path_tick(&p, g_clock + 30000) == ZN_PATH_LOST);
		}
		zn_path_close(&p);
		CHECK(!strcmp(g_log[g_nlog - 1], "join_end") && g_nlog == (i < 2 ? 2 : 1));
	}
}

/* The theme file once more when the theme changes, only while it is on */
static void theme_follows(void)
{
	fresh();
	zn_browser_theme();
	CHECK(g_nlog == 0);
	CHECK(zn_browser_start("fceumm", ZN_WAY_CABLE));
	g_nlog = 0;
	zn_browser_theme();
	CHECK(g_nlog == 1 && !strcmp(g_log[0], "theme"));
	zn_browser_stop();
	g_nlog = 0;
	zn_browser_theme();
	CHECK(g_nlog == 0);
}

/* "A friend can play": only Fetch's own file, by its name and then by the
 * cartridge's, and no other game's start looks into its file */
static void hint_only_fetch(void)
{
	char name[ZN_HINT_NAME + 1] = "FETCH                ";

	CHECK(zn_hint_named("SFC", "Fetch.sfc") && zn_hint_named("SFC", "Free Games/Fetch (World).SFC"));
	CHECK(zn_hint_named("SFC", "ZyperOS - fetch v2.sfc"));
	CHECK(!zn_hint_named("SFC", "Another Game.sfc") && !zn_hint_named("SFC", "Fetch/Another Game.sfc"));
	CHECK(!zn_hint_named("SFC", "Fetch.zip") && !zn_hint_named("SFC", "Fetch") && !zn_hint_named("SFC", "a.fetch"));
	CHECK(!zn_hint_named("NES", "Fetch.sfc") && !zn_hint_named(NULL, "Fetch.sfc") && !zn_hint_named("SFC", NULL));
	CHECK(zn_hint_is(name));
	name[5] = 'E';
	CHECK(!zn_hint_is(name) && !zn_hint_is("ANOTHER GAME         "));
	/* Only where Multiplayer has Phone or Computer: on the core it runs
	 * on and on this device, or the pop-up says what nobody can do. Same
	 * Buttons alone is no friend's phone */
	CHECK(zn_hint_for("SFC", "Fetch.sfc", "snes9x2010", true) && zn_hint_for("SFC", "Fetch.sfc", "snes9x", true));
	CHECK(zn_hint_for("SFC", "Fetch.sfc", "snes9x_beehive", true));
	CHECK(!zn_hint_for("SFC", "Fetch.sfc", "snes9x2005", true) && !zn_hint_for("SFC", "Fetch.sfc", NULL, true));
	CHECK(!zn_hint_for("SFC", "Fetch.sfc", "snes9x2010", false));
	CHECK(!zn_hint_for("SFC", "Another Game.sfc", "snes9x2010", true));
}

/* The page and its row go back to the game on a new player 2 only. */
static void menu_joins(void)
{
	unsigned opened;
	const zn_way ways[] = { ZN_WAY_CABLE, ZN_WAY_NETWORK, ZN_WAY_HOTSPOT };

	for (unsigned i = 0; i < sizeof ways / sizeof ways[0]; i++) {
		fresh();
		opened = zn_joins();
		CHECK(zn_browser_start("fceumm", ways[i]));
		g_hs = HOTSPOT_UP;
		g_guests = 2;       /* no player 2 */
		ticks(500);
		CHECK(zn_joins() == opened);
		g_guests = 1;
		ticks(500);
		CHECK(zn_joins() == opened + 1);
		/* Reopened: a guest who is there is no join, nor is a short blip */
		opened = zn_joins();
		ticks(500);
		g_guests = 0;
		ticks(500);
		g_guests = 1;
		ticks(500);
		CHECK(zn_joins() == opened);
		/* Gone for good, then back on the same start: a join */
		g_guests = 0;
		ticks(6000);
		CHECK(zn_browser_now() == ZN_BROWSER_WAITING && zn_joins() == opened);
		g_guests = 1;
		ticks(500);
		CHECK(zn_browser_now() == ZN_BROWSER_CONNECTED && zn_joins() == opened + 1);
		zn_browser_stop();
		CHECK(zn_joins() == opened + 1);
	}

	fresh();
	opened = zn_joins();
	g_spawn_fails = true;
	CHECK(!zn_browser_start("fceumm", ZN_WAY_CABLE) && zn_joins() == opened);
	fresh();
	g_fake_pad = 1;
	CHECK(zn_same_set(true) && zn_joins() == opened);
	g_same_ans = 0;
	CHECK(!zn_usb_set(true) && zn_joins() == opened);
	g_same_ans = 1;
	CHECK(zn_usb_set(true) && zn_joins() == opened + 1);
	opened = zn_joins();
	g_fake_pad = 0;
	ticks(1000);
	g_fake_pad = 1;
	ticks(1000);
	CHECK(zn_joins() == opened + 1);
	opened = zn_joins();
	CHECK(zn_usb_set(false) && zn_joins() == opened);
	g_fake_pad = 0;
	CHECK(zn_usb_set(true) && zn_joins() == opened);
}

/* A match's start, as the page does it: the way is held before, and goes over */
static bool match(const char *tag, const char *core, zn_way way)
{
	zn_path held;

	CHECK(zn_path_open(&held, way, false, g_clock));
	const bool ok = zn_browser_start_match(tag, core, &held);
	CHECK(held.way == ZN_WAY_NONE && !held.held && !held.named);
	return ok;
}

/* Only a deliberately linked handheld core gets two ports. The existing
 * page must never give a normal mGBA cartridge a second controller. */
static void local_profiles(void)
{
	static const char *const tags[] = { "NES", "SFC", "GB", "GBC", "GBA", "N64" };
	static const char *const cores[] = { "fceumm", "snes9x2010", "mgba_zypernet", "mgba_zypernet", "mgba_zypernet", "parallel_n64" };
	static const unsigned masks[] = { 0x01fd, 0x0fff, 0x01fd, 0x01fd, 0x0dfd, 0xfdfb };
	for (unsigned i = 0; i < sizeof masks / sizeof masks[0]; i++) {
		char answer[80], asked[100];
		fresh();
		snprintf(answer, sizeof answer, "GUEST\ton=1\tbuttons=0x%04X\tplayers=2", masks[i]);
		snprintf(asked, sizeof asked, "resident SET%s", answer);
		g_answer = answer;
		CHECK(match(tags[i], cores[i], ZN_WAY_HOTSPOT));
		CHECK(!strcmp(g_log[0], "hotspot_start") && !strcmp(g_log[1], asked) && zn_browser_players() == 2);
		g_hs = HOTSPOT_UP;
		ticks(100);
		CHECK(!strcmp(g_log[4], ZN_HOT));
		zn_game_over();
		zn_browser_stop();
	}
	fresh();
	CHECK(!zn_seats_of("mgba_zypernet") && !zn_seats_of("mgba"));
	/* A core that plays no such match: no session, and the way let go */
	static const struct { const char *tag, *core; } none[] = {
		{ "N64", "fceumm" }, { "GB", "mgba" }, { "GBA", "gpsp" }, { "GBC", "gambatte" }, { "NES", "mgba_zypernet" },
	};
	for (unsigned i = 0; i < sizeof none / sizeof none[0]; i++) {
		static const char *const want[] = { "net_mdns " NET_ADDR, "mdns_stop", NULL };

		fresh();
		CHECK(!match(none[i].tag, none[i].core, ZN_WAY_NETWORK) && log_is(0, want));
		CHECK(zn_browser_now() == ZN_BROWSER_OFF);
	}
	fresh();
	g_answer = "GUEST\ton=1\tbuttons=0x0DFB\tplayers=2";
	CHECK(!zn_browser_start("parallel_n64", ZN_WAY_HOTSPOT) && zn_browser_now() == ZN_BROWSER_FAILED);
	CHECK(!strcmp(g_log[2], "resident SETGUEST\ton=0"));
}

int main(void)
{
	/* The sessions' lines are the launcher's log; the check says only what failed */
	if (!freopen("/dev/null", "w", stderr)) return 1;
	zn_calls = &SEATS;
	cable_at("10.42.0.1");
	zn_ways_use(&WAYS);
	mp_sys = (mp_system_calls){ f_spawn, f_signal, f_ended, f_now, f_sleep, f_random, f_free_port };
	local_profiles();
	offered_on_its_systems();
	offered_on_the_whole_shelf();
	link_choice();
	join_urls();
	answers();
	sessions_apart();
	start_order_hotspot();
	start_snes();
	start_order_cable();
	cable_waits_for_its_address();
	refused();
	stop_after_any_end();
	game_end_is_quiet();
	guest_notices();
	menu_joins();
	blip_says_nothing();
	hotspot_failures();
	restart_reads_its_own_answer();
	theme_follows();
	ways_kept();
	start_order_network();
	door_is_the_games();
	pin_count_lasts();
	network_joins();
	network_failures();
	held_way();
	held_radio();
	held_own();
	other_handheld();
	own_names();
	near_list();
	own_network();
	same_systems();
	same_buttons();
	usb_controller();
	same_said();
	hint_only_fetch();
	if (fails) { printf("seats: %d failed\n", fails); return 1; }
	printf("seats: ok\n");
	return 0;
}
