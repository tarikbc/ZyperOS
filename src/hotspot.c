/* SPDX-License-Identifier: GPL-3.0-only */
/* Wi-Fi File Transfer's hotspot. See hotspot.h for what runs, and captive.h
 * for why every name a phone looks up answers with the handheld. */
#include <stdio.h>
#include <string.h>

#include "captive.h"
#include "captivedns.h"
#include "device/profile.h"   /* plat_system_has */
#include "fileio.h"
#include "hotspot.h"
#include "hotspotuse.h"
#include "monoclock.h"
#include "wipe.h"

static hotspot_state g_state = HOTSPOT_OFF;
static char g_ssid[40], g_pass[16], g_qr[160];
static int  g_phones = -1;

hotspot_state hotspot_now(void) { return g_state; }
const char *hotspot_ssid(void)     { return g_ssid; }
const char *hotspot_password(void) { return g_pass; }
const char *hotspot_qr_text(void)  { return g_qr; }
const char *hotspot_addr(void)     { return CAPTIVE_ADDR; }
int         hotspot_phones(void)   { return g_phones; }

#ifdef __linux__

#include <errno.h>
#include <fcntl.h>
#include <net/if.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "platform.h"   /* plat_has_wifi, plat_wifi_radio_on */
#include "hotend.h"
#include "spawn.h"      /* spawn_ended */
#include "wifi.h"
#include "wifinow.h"
#include "wdog.h"

#define HOSTAPD   "/usr/sbin/hostapd"
#define UDHCPD    "/usr/sbin/udhcpd"
#define WLAN      "wlan0"
#define DIR       "/tmp/zyperos-hotspot"
#define HOSTAPD_CONF DIR "/hostapd.conf"
#define UDHCPD_CONF  DIR "/udhcpd.conf"
#define CTRL_DIR  "/var/run/hostapd"     /* hostapd.conf's ctrl_interface */
#define CTRL_ME   DIR "/ctrl"            /* our end of its control socket */
#define WAS       DIR "/wifi"            /* whether Wi-Fi comes back at the end: hotspot_left's, and
                                         * launch.sh leaves the radio alone for it (wifi_lent) */

/* hostapd brings the driver up in AP mode in about a second; a driver that
 * cannot is usually refused at once, but one that hangs gets this long. */
#define START_MS  15000

static pid_t    g_hostapd, g_udhcpd;
static int      g_ctrl = -1;
static bool     g_own_dns = true;    /* a phone's network, so this file answers the DNS */
static bool     g_was_on;            /* the supplicant ran before us */
static bool     g_asked;             /* this start looked at the Wi-Fi: no turn of it was under way */
static bool     g_radio;             /* plat_wifi_radio_on was asked: its off is owed */
static long     g_ended[4];          /* children the last end's job ends, to be reaped after it */
static bool     g_named;             /* the caller's name and password (hotspot_start_named) */
static long     g_wifi_off;          /* the supplicant's stop, while it runs */
static int      g_step;              /* HOTSPOT_STEP_*, while it starts */
static unsigned g_t0, g_next_ask, g_step_t0;
static unsigned g_index;             /* the wlan0 that the access point runs on, by the kernel's number; 0 before one */
static char     g_bssid[32];         /* the first one's address, which is the network's */

static bool write_file(const char *path, const char *text);
static void was_note(void) { write_file(WAS, g_was_on ? "on\n" : "off\n"); }

/* A switch press during an access point changes what comes back at its
 * end. Before wifi_step takes the radio it still follows wifi_turn. */
bool hotspot_restore_wifi(bool on)
{
	if (!hotspot_in_use() || !g_asked) return false;
	g_was_on = on;
	was_note();
	return true;
}

/* A radio (the Pixel 2's adapter in, the Brick's chip, on or off) and the
 * system's hostapd */
bool hotspot_available(void)
{
	return plat_has_wifi() && plat_system_has("hostapd");
}

/* A program of the system's, as a child of this one, its output to `log`.
 * Every descriptor past the three is closed in the child: the launcher holds
 * the web server's listening socket, and hostapd keeping it would keep port
 * 80 taken after the screen closed, so the next transfer came up on 8080. */
static pid_t spawn(char *const argv[], const char *log)
{
	pid_t pid = fork();

	if (pid < 0) return 0;
	if (pid == 0) {
		int fd, null = open("/dev/null", O_RDONLY);
		int out = open(log, O_WRONLY | O_CREAT | O_TRUNC, 0600);

		if (null >= 0) dup2(null, 0);
		if (out >= 0) { dup2(out, 1); dup2(out, 2); }
		for (fd = 3; fd < 1024; fd++) close(fd);
		setsid();
		spawn_unblock();
		execv(argv[0], argv);
		_exit(127);
	}
	return pid;
}

static bool alive(pid_t pid)
{
	int st;

	return pid > 0 && waitpid(pid, &st, WNOHANG) == 0;
}

/* Whether the access point's wlan0 is out, or was: an adapter with a bad
 * contact, for however short a time, or a chip whose driver began again. The
 * kernel gives each new one a number that none had before. Neither server says
 * it. hostapd 2.11 lives on and answers state=ENABLED with nothing in the air
 * (EVENT_INTERFACE_DISABLED, ap/drv_callbacks.c), and can put its beacon on the
 * next wlan0 by the name; but that one has no address, and busybox's udhcpd
 * keeps a socket that is bound to the number that went. */
static bool adapter_went(void)
{
	return if_nametoindex(WLAN) != g_index;
}

/* Ended, and its number given back */
static bool ended(pid_t *pid)
{
	if (alive(*pid)) return false;
	*pid = 0;
	return true;
}

/* A hostapd or udhcpd left from a launcher that died with the screen open:
 * by the PID file this file wrote, and only if /proc says it is still that
 * program, since a PID can be reused. 0 for none. */
static pid_t stale(const char *pidfile, const char *comm)
{
	char buf[32] = "", path[64], name[32] = "";
	int fd = open(pidfile, O_RDONLY | O_CLOEXEC);
	pid_t pid;

	if (fd < 0) return 0;
	if (read(fd, buf, sizeof buf - 1) < 0) buf[0] = '\0';
	close(fd);
	unlink(pidfile);
	if ((pid = (pid_t)atoi(buf)) <= 0) return 0;
	snprintf(path, sizeof path, "/proc/%d/comm", (int)pid);
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) return 0;
	if (read(fd, name, sizeof name - 1) < 0) name[0] = '\0';
	close(fd);
	return strncmp(name, comm, strlen(comm)) ? 0 : pid;
}

static void reap_stale(const char *pidfile, const char *comm)
{
	const pid_t pid = stale(pidfile, comm);

	if (!pid) return;
	kill(pid, SIGKILL);
	fprintf(stderr, "hotspot: stopped a %s left running (%d)\n", comm, (int)pid);
}

static void write_pid(const char *pidfile, pid_t pid)
{
	FILE *f = fopen(pidfile, "we");

	if (!f) return;
	fprintf(f, "%d\n", (int)pid);
	fclose(f);
}

/* Readable by root only: the hostapd configuration holds the password. */
static bool write_file(const char *path, const char *text)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
	size_t n = strlen(text);
	bool ok;

	if (fd < 0) return false;
	ok = write(fd, text, n) == (ssize_t)n;
	close(fd);
	return ok;
}

/* One question to hostapd's control socket and its answer, waiting at most
 * 30 ms: hostapd answers in well under one, and this runs in a frame. */
static int ctrl_ask(const char *cmd, char *out, size_t cap)
{
	struct pollfd p;
	ssize_t got;

	if (g_ctrl < 0) {
		struct sockaddr_un me = { .sun_family = AF_UNIX }, it = { .sun_family = AF_UNIX };

		snprintf(me.sun_path, sizeof me.sun_path, "%s", CTRL_ME);
		snprintf(it.sun_path, sizeof it.sun_path, "%s/%s", CTRL_DIR, WLAN);
		g_ctrl = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
		if (g_ctrl < 0) return -1;
		unlink(CTRL_ME);
		if (bind(g_ctrl, (struct sockaddr *)&me, sizeof me) < 0 ||
		    connect(g_ctrl, (struct sockaddr *)&it, sizeof it) < 0) {
			close(g_ctrl);
			g_ctrl = -1;
			unlink(CTRL_ME);
			return -1;              /* not there yet: hostapd is starting */
		}
	}
	/* An answer to a question that timed out last time would be read as
	 * this one's: drop whatever is waiting first. */
	while (recv(g_ctrl, out, cap - 1, MSG_DONTWAIT) > 0) { }
	if (send(g_ctrl, cmd, strlen(cmd), 0) < 0) return -1;
	p.fd = g_ctrl;
	p.events = POLLIN;
	if (poll(&p, 1, 30) <= 0) return -1;
	got = recv(g_ctrl, out, cap - 1, MSG_DONTWAIT);
	if (got <= 0) return -1;
	out[got] = '\0';
	return (int)got;
}

static void ctrl_close(void)
{
	if (g_ctrl >= 0) close(g_ctrl);
	g_ctrl = -1;
	unlink(CTRL_ME);
}

/* The last line hostapd wrote, which on a failure is what failed. */
static void say_why(const char *what)
{
	char log[2048], *end, *line;

	file_head(DIR "/hostapd.log", log, sizeof log);
	end = log + strlen(log);
	while (end > log && (end[-1] == '\n' || end[-1] == ' ')) *--end = '\0';
	line = strrchr(log, '\n');
	fprintf(stderr, "hotspot: %s%s%s\n", what, log[0] ? ": " : "",
	        line ? line + 1 : log);
}

static void fail(const char *what)
{
	say_why(what);
	g_state = HOTSPOT_FAILED;
}

void hotspot_again(const char *ip)
{
	char arp[4096], mac[CAPTIVE_MAC], cmd[sizeof "DEAUTHENTICATE " + CAPTIVE_MAC];

	if (g_state != HOTSPOT_UP) return;
	file_head("/proc/net/arp", arp, sizeof arp);
	if (!captive_mac(arp, ip, WLAN, mac)) return;
	snprintf(cmd, sizeof cmd, "DEAUTHENTICATE %s", mac);
	if (ctrl_ask(cmd, arp, sizeof arp) < 0 || strncmp(arp, "OK", 2))
		fprintf(stderr, "hotspot: the phone stays on, it was to join again\n");
}

/* The access point is up: its address, DNS and DHCP for the phones. */
static void bring_up(void)
{
	static const uint8_t ip[4] = { 10, 42, 1, 1 };       /* CAPTIVE_ADDR */
	char *dhcp[] = { (char *)UDHCPD, (char *)"-f", (char *)UDHCPD_CONF, NULL };

	hotend_addr(WLAN, CAPTIVE_ADDR, true);
	g_state = HOTSPOT_UP;
	if (g_own_dns && !captivedns_open(ip, 53))
		fprintf(stderr, "hotspot: DNS on port 53: %s\n", strerror(errno));
	g_udhcpd = spawn(dhcp, DIR "/udhcpd.log");
	if (g_udhcpd <= 0) {
		fail("could not start udhcpd");
		return;
	}
	write_pid(DIR "/udhcpd.pid", g_udhcpd);
	fprintf(stderr, "hotspot: up as %s at %s after %u ms, hostapd %u of them (%ld)\n", g_ssid,
	        CAPTIVE_ADDR, now_ms32() - g_t0, now_ms32() - g_step_t0, (long)time(NULL));
}

/* "num_sta[0]=2" out of hostapd's STATUS, and whether it says ENABLED. */
static bool ask_status(void)
{
	char out[2048], *p;

	if (ctrl_ask("STATUS", out, sizeof out) <= 0) return false;
	if ((p = strstr(out, "num_sta[0]="))) g_phones = atoi(p + 11);
	return strstr(out, "state=ENABLED") != NULL;
}

static bool start(bool own_dns, const char *ssid, const char *pass);

bool hotspot_start(void) { return start(true, NULL, NULL); }

bool hotspot_start_named(const char *ssid, const char *pass)
{
	if (!ssid || !*ssid || strlen(ssid) > 32 || !pass || strlen(pass) < 8 || strlen(pass) >= sizeof g_pass)
		return false;
	return start(false, ssid, pass);
}

/* Given up before hostapd ran: said, and FAILED for the caller's
 * hotspot_stop. Not fail(): hostapd's log would be an older start's. */
static void give_up(const char *what)
{
	fprintf(stderr, "hotspot: %s\n", what);
	g_state = HOTSPOT_FAILED;
}

static void step_to(int step, unsigned now)
{
	g_step = step;
	g_step_t0 = now;
}

static void ap_begin(unsigned now);
static void radio_step(unsigned now);

/* What the last hotspot left: its children, whose numbers stayed theirs until
 * now, and by the PID files those of a launcher that died with it up */
static void reap_ended(void)
{
	size_t i;

	for (i = 0; i < sizeof g_ended / sizeof g_ended[0]; i++)
		if (spawn_ended(g_ended[i], NULL)) g_ended[i] = 0;
	reap_stale(DIR "/hostapd.pid", "hostapd");
	reap_stale(DIR "/udhcpd.pid", "udhcpd");
}

/* The supplicant off the adapter, which it owns while it runs; it goes for
 * the screen's time and comes back after (hotspot_stop). A turn of Wi-Fi's
 * under way ends first, the last hotspot's end too, and what it leaves is
 * what this one gives back. */
static void wifi_step(unsigned now)
{
	if (!g_asked) {
		const wifi_turn_state s = wifi_turn_now(NULL);

		if (wifi_turn_pid() || s == WIFI_TURN_UP || s == WIFI_TURN_DOWN) return;
		g_asked = true;
		reap_ended();
		g_was_on = wifi_to_be_on();
		was_note();
		g_wifi_off = g_was_on ? wifi_down_begin() : 0;
		if (g_wifi_off > 0) {
			fprintf(stderr, "hotspot: the Wi-Fi going off first\n");
			return;
		}
		/* Not running, or its stop could not be started: as wifi_down,
		 * which never said, the radio next */
	} else if (!spawn_ended(g_wifi_off, NULL)) {
		return;
	}
	g_wifi_off = 0;
	step_to(HOTSPOT_STEP_RADIO, now);
	radio_step(now);
}

/* The radio with no supplicant on it: a chip that went with the supplicant
 * (the Brick's) on again, an adapter as it was. Asked again each poll until
 * it answers, and hostapd the same poll it says it is on. */
static void radio_step(unsigned now)
{
	int on;

	/* Again (hotspot_return): both servers of the wlan0 that went are gone,
	 * each looked at, and the next one is there */
	if (g_index) {
		const bool ap = ended(&g_hostapd), dhcp = ended(&g_udhcpd);

		if (!ap || !dhcp || !if_nametoindex(WLAN)) return;
	}
	g_radio = true;
	on = plat_wifi_radio_on();
	if (on < 0) give_up("no radio to make the network on");
	else if (on > 0) ap_begin(now);
}

/* THE START, WITH NOTHING WAITED ON (2026-12-03). It was all done here,
 * in the frame that asked: the supplicant's stop, up to two seconds of its
 * script's own wait for it to go; on the Brick the chip's firmware, a second
 * or two more; and File Transfer then waited for hostapd's ENABLED in a
 * loop of its own, about 0.7 s and up to START_MS, all of it on one still
 * panel ("Starting the hotspot...") while nothing moved. Now hotspot_start
 * only begins: the supplicant's stop is a child (wifi_down_begin), and
 * hotspot_poll takes each step on as the one before it ends, the radio
 * (plat_wifi_radio_on, asked each poll) and then hostapd, as before. A
 * screen draws its loading bar meanwhile by hotspot_step. Every bound is the
 * one the waits had: the supplicant's script's own, the radio's
 * (plat_wifi_radio_on), START_MS for hostapd.
 *
 * With `ssid` NULL, File Transfer's and a browser guest's: the adapter's name and a
 * new password, made once the radio is on (the Brick's wlan0, whose address
 * the name is from, comes with it) */
static bool start(bool own_dns, const char *ssid, const char *pass)
{
	unsigned now = now_ms32();

	if (hotspot_in_use()) return false;
	if (g_state != HOTSPOT_OFF) hotspot_stop();
	if (!hotspot_available()) return false;
	g_own_dns = own_dns;
	mkdir(DIR, 0700);
	g_named = ssid != NULL;
	if (ssid) {
		/* The caller's: the name and the password as given, and the QR
		 * text for them, though nobody scans it */
		snprintf(g_ssid, sizeof g_ssid, "%s", ssid);
		snprintf(g_pass, sizeof g_pass, "%s", pass);
		captive_wifi_qr(g_qr, sizeof g_qr, g_ssid, g_pass);
	}
	g_phones = -1;
	g_index = 0;
	g_t0 = now;
	g_state = HOTSPOT_STARTING;

	fprintf(stderr, "hotspot: starting\n");
	g_asked = g_was_on = false;
	step_to(HOTSPOT_STEP_WIFI, now);
	wifi_step(now);
	if (g_state == HOTSPOT_FAILED) {
		hotspot_stop();
		return false;
	}
	return true;
}

/* The same network once more, whose adapter went (hotspot.h). The name, the
 * password and how Wi-Fi was found stay, and no supplicant comes between. What
 * is waited for is the adapter, in radio_step, so this is once for each time
 * that it comes: one that is there and does not do it is a failure as at first. */
bool hotspot_return(void)
{
	const unsigned now = now_ms32();

	if (g_state != HOTSPOT_FAILED || !g_index || !adapter_went()) return false;
	captivedns_close();
	ctrl_close();
	/* Not by TERM: hostapd puts an interface back by its name as it ends, and
	 * that is the next one's by then */
	if (g_hostapd > 0) kill(g_hostapd, SIGKILL);
	if (g_udhcpd > 0) kill(g_udhcpd, SIGKILL);
	g_phones = -1;
	g_t0 = now;
	g_state = HOTSPOT_STARTING;
	step_to(HOTSPOT_STEP_RADIO, now);
	return true;
}

/* The radio is on: the name, the password, the configurations, and hostapd */
static void ap_begin(unsigned now)
{
	uint8_t rnd[CAPTIVE_PASS_RANDOM];
	char mac[32], conf[1024], bssid[sizeof "bssid=\n" + sizeof mac] = "";
	const unsigned index = if_nametoindex(WLAN);
	const bool again = g_index != 0;
	/* -t: each line of its log with the time, so a phone's join can be laid
	 * beside the moment the code went up */
	char *ap[] = { (char *)HOSTAPD, (char *)"-t", (char *)HOSTAPD_CONF, NULL };
	int fd;
	ssize_t got = 0;

	if (!index) {
		give_up("the Wi-Fi adapter went away");
		return;
	}
	g_index = index;
	step_to(HOTSPOT_STEP_AP, now);
	file_head("/sys/class/net/" WLAN "/address", mac, sizeof mac);
	mac[strcspn(mac, "\n")] = '\0';
	/* Who joined asks for the network by its address too (wifi_join_temp). A
	 * driver that makes up a new one at each plug gets the first one back */
	if (!again) snprintf(g_bssid, sizeof g_bssid, "%s", mac);
	else if (strcmp(mac, g_bssid)) snprintf(bssid, sizeof bssid, "bssid=%s\n", g_bssid);
	/* A new password every time the screen opens, from the kernel's
	 * generator, which on a handheld that has just booted may still be
	 * gathering: urandom does not wait, and neither should this. */
	if (!g_named && !again && getrandom(rnd, sizeof rnd, GRND_NONBLOCK) != (ssize_t)sizeof rnd) {
		fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
		if (fd >= 0) { got = read(fd, rnd, sizeof rnd); close(fd); }
		if (got != (ssize_t)sizeof rnd) {
			give_up("no randomness for a password");
			return;
		}
	}
	if (!g_named && !again) {
		captive_ssid(g_ssid, sizeof g_ssid, mac);
		captive_password(g_pass, sizeof g_pass, rnd);
		wipe(rnd, sizeof rnd);
		captive_wifi_qr(g_qr, sizeof g_qr, g_ssid, g_pass);
	}

	/* One fixed channel, 6, the middle of the three that never overlap: a
	 * channel survey would cost seconds the player is watching, for a link
	 * that carries files across a room. No country: the world domain
	 * allows 6 everywhere. */
	snprintf(conf, sizeof conf,
	         "interface=" WLAN "\n"
	         "driver=nl80211\n"
	         "%s"
	         "ctrl_interface=" CTRL_DIR "\n"
	         "ssid=%s\n"
	         "utf8_ssid=1\n"
	         "hw_mode=g\n"
	         "channel=6\n"
	         "ieee80211n=1\n"
	         "wmm_enabled=1\n"
	         "auth_algs=1\n"
	         "wpa=2\n"
	         "wpa_key_mgmt=WPA-PSK\n"
	         "rsn_pairwise=CCMP\n"
	         "wpa_passphrase=%s\n"
	         "max_num_sta=8\n", bssid, g_ssid, g_pass);
	if (!write_file(HOSTAPD_CONF, conf)) {
		give_up("could not write " HOSTAPD_CONF);
		return;
	}
	wipe(conf, sizeof conf);
	/* The handheld as each phone's router as well as its DNS: a network
	 * with no router is one a phone may not bother checking, and checking
	 * is what opens the sign-in sheet. Nothing is routed anywhere. */
	if (!write_file(UDHCPD_CONF,
	           "interface " WLAN "\n"
	           "start " CAPTIVE_POOL_LO "\n"
	           "end " CAPTIVE_POOL_HI "\n"
	           "max_leases 51\n"
	           "option subnet 255.255.255.0\n"
	           "option router " CAPTIVE_ADDR "\n"
	           "option dns " CAPTIVE_ADDR "\n"
	           "option lease 3600\n"
	           "lease_file " DIR "/udhcpd.leases\n")) {
		give_up("could not write " UDHCPD_CONF);
		return;
	}

	g_hostapd = spawn(ap, DIR "/hostapd.log");
	if (g_hostapd <= 0) {
		give_up("could not start hostapd");
		return;
	}
	write_pid(DIR "/hostapd.pid", g_hostapd);
	g_next_ask = now + 200;
	fprintf(stderr, "hotspot: hostapd for %s, %u ms after the start was asked for\n", g_ssid,
	        now - g_t0);
}

int hotspot_step(unsigned *ms)
{
	if (ms) *ms = g_state == HOTSPOT_STARTING ? now_ms32() - g_step_t0 : 0;
	return g_step;
}

/* The servers first and the adapter after them: one that ended because its
 * wlan0 went is not taken for one that stopped by itself */
static bool still_up(void)
{
	const bool ap = ended(&g_hostapd), dhcp = g_state == HOTSPOT_UP && ended(&g_udhcpd);

	if (adapter_went()) give_up("the Wi-Fi adapter went away");
	/* A successful fork is not proof that the DHCP server ran.
	 * A failed exec or an early exit leaves clients without an address. */
	else if (dhcp) fail("udhcpd stopped");
	else if (ap) fail("hostapd stopped");
	return g_state != HOTSPOT_FAILED;
}

hotspot_state hotspot_poll(void)
{
	unsigned now = now_ms32();

	switch (g_state) {
	case HOTSPOT_STARTING:
		/* The steps before hostapd, each looked at and none waited on */
		if (g_step == HOTSPOT_STEP_WIFI) {
			wifi_step(now);
			break;
		}
		if (g_step == HOTSPOT_STEP_RADIO) {
			radio_step(now);
			break;
		}
		if (!still_up()) break;
		if ((int)(now - g_next_ask) >= 0) {
			g_next_ask = now + 250;
			if (ask_status()) { bring_up(); break; }
		}
		if (now - g_step_t0 > START_MS) fail("not up in time");
		break;
	case HOTSPOT_UP:
		if (!still_up()) break;
		captivedns_poll();
		if ((int)(now - g_next_ask) >= 0) {
			g_next_ask = now + 1000;
			ask_status();
		}
		break;
	default:
		break;
	}
	return g_state;
}

/* THE END, WITH NOTHING WAITED ON. The servers' moment to go, the radio's off
 * and the Wi-Fi's start were waited for here, seconds of a still screen, and
 * the last two have no end of their own. A program beside the launcher does
 * them (hotend.h), in the same order, and this only hands it what is up. */
void hotspot_stop(void)
{
	hotend h = { .script = wifi_script(), .iface = "" };
	size_t i, k = 0;

	/* A failed named start must not stop another service. */
	if (hotspot_in_use()) return;
	captivedns_close();
	ctrl_close();
	unlink(HOSTAPD_CONF);
	h.first[0] = g_wifi_off;
	h.udhcpd = g_udhcpd;
	h.hostapd = g_hostapd;
	h.wifi = g_was_on;
	/* A chip off again, a radio still coming on ended first */
	if (g_radio) h.off = plat_wifi_radio_leave(&h.first[1]);
	if (g_state != HOTSPOT_OFF && g_step == HOTSPOT_STEP_AP) h.iface = WLAN;
	if (h.first[0] || h.first[1] || h.udhcpd || h.hostapd || h.off || h.wifi || h.iface[0]) {
		/* A press on the switch meanwhile (the FN switch): the last word,
		 * and an Off's work is the end's, as this turn takes that one's
		 * place */
		if ((h.first[2] = wifi_turn_pid())) {
			h.wifi = wifi_to_be_on();
			if (!h.wifi) h.off = true;
		}
		fprintf(stderr, "hotspot: stopped%s\n", h.wifi ? ", Wi-Fi back on next" : "");
		if (!hotend_start(&h)) {
			fprintf(stderr, "hotspot: no program to end it: %s\n", strerror(errno));
			wdog_hold("the hotspot's end");
			hotend_run(&h, NULL);
			wdog_release();
		}
		/* Reaped at the next start: until then their numbers are theirs,
		 * so the job ends nobody else's program */
		for (i = 0; i < 4; i++) {
			const long pid = i < 2 ? h.first[i] : i == 2 ? h.udhcpd : h.hostapd;

			if (pid <= 0) continue;
			while (k < 4 && g_ended[k] && !spawn_ended(g_ended[k], NULL)) k++;
			if (k < 4) g_ended[k++] = pid;
		}
	}
	unlink(WAS);               /* the job's from here, which outlives this launcher */
	g_wifi_off = 0;
	g_hostapd = g_udhcpd = 0;
	g_radio = g_named = g_asked = g_was_on = false;
	g_step = HOTSPOT_STEP_WIFI;
	g_index = 0;
	g_state = HOTSPOT_OFF;
	g_phones = -1;
	memset(g_pass, 0, sizeof g_pass);
	memset(g_qr, 0, sizeof g_qr);
}

/* No press and no page is there to close it, so all of it is the job's, and the
 * radio goes off first: nothing here knows how far that launcher came */
void hotspot_left(void)
{
	hotend h = { .script = wifi_script(), .iface = WLAN, .off = true };
	char was[8];

	if (access(WAS, F_OK)) return;
	file_head(WAS, was, sizeof was);
	h.wifi = !strncmp(was, "on", 2);
	h.hostapd = stale(DIR "/hostapd.pid", "hostapd");
	h.udhcpd = stale(DIR "/udhcpd.pid", "udhcpd");
	unlink(HOSTAPD_CONF);
	fprintf(stderr, "hotspot: one left up by a launcher that died: ended%s\n", h.wifi ? ", Wi-Fi back on next" : "");
	if (!hotend_start(&h)) {
		fprintf(stderr, "hotspot: no program to end it: %s\n", strerror(errno));
		wdog_hold("the hotspot's end");
		hotend_run(&h, NULL);
		wdog_release();
	}
	unlink(WAS);
}

#else  /* the host build: no radio, no hotspot */

void          hotspot_again(const char *ip) { (void)ip; }
bool          hotspot_restore_wifi(bool on) { (void)on; return false; }
bool          hotspot_available(void) { return false; }
bool          hotspot_start(void)     { return false; }
bool          hotspot_start_named(const char *ssid, const char *pass) { (void)ssid; (void)pass; return false; }
bool          hotspot_return(void)    { return false; }
hotspot_state hotspot_poll(void)      { return g_state; }
void          hotspot_stop(void)      { g_state = HOTSPOT_OFF; }
void          hotspot_left(void)      { }
int           hotspot_step(unsigned *ms) { if (ms) *ms = 0; return HOTSPOT_STEP_WIFI; }

#endif
