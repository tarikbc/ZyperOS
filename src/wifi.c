/* SPDX-License-Identifier: GPL-3.0-only */
/* WiFi over the stock wpa_supplicant. See wifi.h for the position: none of
 * this is ZyperOS's own networking, it is a client of firmware that already
 * works.
 *
 * Everything runs through fork/execv rather than popen, and that is not
 * fastidiousness. An SSID is 32 arbitrary octets chosen by whoever owns the
 * access point, it arrives here from the air, and this process is root. A
 * network named `"; rm -rf / #` handed to a shell is a remote command
 * execution from anyone standing near the device. execv passes arguments as
 * a vector and never parses them, which removes the whole class rather than
 * escaping around it -- and it fixes the ordinary bugs too, since SSIDs with
 * spaces and quotes in them are common and legal.
 *
 * The passphrase still reaches wpa_cli as an argument, so it is briefly
 * visible in /proc/<pid>/cmdline. Closing that means speaking the control
 * protocol over its unix socket directly instead of shelling out at all.
 * Worth doing if this device ever runs anything untrusted; today the only
 * processes on it are the launcher, the emulator and plastron's own services,
 * and anything that could read that cmdline is already root.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "spawn.h"
#include "wifi.h"

/* ---- a scan's results, read (pure: every build, and the check) ------------ */

int wifi_band(int mhz)
{
	if (mhz >= 2412 && mhz <= 2484) return WIFI_24;
	if (mhz >= 4900 && mhz < 5925) return WIFI_5;
	if (mhz >= 5925 && mhz <= 7125) return WIFI_6;
	return 0;
}

/* GET_CAPABILITY freq omits disabled channels. Mode A can include 6 GHz.
 * NO_IR and DFS constrain initiating radiation, not hearing an existing AP. */
bool wifi_freq_list(const char *caps, int band, char *out, size_t cap)
{
	size_t used = 0;
	if (!caps || !out || !cap || (band != WIFI_24 && band != WIFI_5)) return false;
	out[0] = 0;
	for (const char *p = caps; *p; ) {
		int mhz, end = 0;
		const char *next = strchr(p, '\n');
		if (*p == ' ' && sscanf(p, " %*u = %4d MHz%n", &mhz, &end) == 1 &&
		    end && wifi_band(mhz) == band) {
			int n = snprintf(out + used, cap - used, "%s%d", used ? " " : "", mhz);
			if (n < 0 || (size_t)n >= cap - used) return false;
			used += (size_t)n;
		}
		if (!next) break;
		p = next + 1;
	}
	return used != 0;
}

int wifi_list_bands(const char *freqs)
{
	int bands = 0;

	for (const char *p = freqs; p && *p; p += strcspn(p, " \n"), p += strspn(p, " \n"))
		bands |= wifi_band(atoi(p));
	return bands;
}

bool wifi_bssid_ok(const char *s)
{
	int i;

	if (!s || strlen(s) != 17) return false;
	for (i = 0; i < 17; i++) {
		char c = s[i];

		if (i % 3 == 2) {
			if (c != ':') return false;
		} else if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
			return false;
		}
	}
	return true;
}

/* Split out so the blocking and non-blocking entry points share one parser
 * rather than drifting apart, and the Link Cable's take reads the same
 * lines. Destroys `buf`. */
int wifi_scan_parse(char *buf, char known[][WIFI_SSID_MAX], int nknown,
                    const char *prefix, wifi_net *out, int max)
{
	size_t plen = prefix ? strlen(prefix) : 0;
	char *line, *save;
	int n = 0, i;

	for (line = strtok_r(buf, "\n", &save); line;
	     line = strtok_r(NULL, "\n", &save)) {
		char *f[5], *p = line;
		int col = 0;
		wifi_net e;

		if (!strncmp(line, "bssid", 5)) continue; /* header */
		/* bssid \t freq \t signal \t flags \t ssid, and the ssid is last
		 * because it may itself contain anything except a tab. */
		while (col < 5) {
			f[col++] = p;
			p = strchr(p, '\t');
			if (!p) break;
			*p++ = '\0';
		}
		if (col < 5) continue;                    /* hidden: no ssid column */
		if (!f[4][0]) continue;
		if (prefix && strncmp(f[4], prefix, plen)) continue;

		memset(&e, 0, sizeof e);
		snprintf(e.ssid, sizeof e.ssid, "%s", f[4]);
		if (wifi_bssid_ok(f[0])) snprintf(e.bssid, sizeof e.bssid, "%s", f[0]);
		e.signal = atoi(f[2]);
		if (strlen(f[1]) == 4 && strspn(f[1], "0123456789") == 4)
			e.mhz = atoi(f[1]);
		e.bands = wifi_band(e.mhz);
		e.secured = strstr(f[3], "WPA") || strstr(f[3], "WEP") || strstr(f[3], "RSN");
		for (i = 0; i < nknown; i++)
			if (!strcmp(known[i], e.ssid)) { e.known = true; break; }

		if (prefix) {
			/* One row per radio. A Link Cable host is one handheld's
			 * hotspot, one radio; two radios under its name are two
			 * handhelds whose addresses end alike, and each is a host of
			 * its own. The same radio twice (a scan that heard it on
			 * two passes) is one row. */
			for (i = 0; i < n; i++)
				if (e.bssid[0] ? !strcmp(out[i].bssid, e.bssid)
				               : !out[i].bssid[0] && !strcmp(out[i].ssid, e.ssid)) break;
		} else {
			/* One row per SSID. An access point with two radios answers
			 * twice and a mesh answers once per node; showing the same
			 * name three times would be a list of hardware, not a list
			 * of networks. STATUS tells which radio actually won. */
			for (i = 0; i < n; i++)
				if (!strcmp(out[i].ssid, e.ssid)) break;
		}
		if (i < n) {
			/* An open namesake must never change a protected join into
			 * an open one, in either scan order. Keep the record whole. */
			if (!prefix && e.secured != out[i].secured) {
				if (e.secured) out[i] = e;
			} else {
				int bands = e.bands | out[i].bands;
				if (e.signal > out[i].signal) out[i] = e;
				out[i].bands = bands;
			}
			continue;
		}
		if (n < max) out[n++] = e;
	}

	/* Strongest first. n is at most WIFI_MAX_NETS, so an insertion sort is
	 * the right amount of machinery. */
	for (i = 1; i < n; i++) {
		wifi_net t = out[i];
		int j = i - 1;
		while (j >= 0 && out[j].signal < t.signal) { out[j + 1] = out[j]; j--; }
		out[j + 1] = t;
	}
	return n;
}

/* One `key=value` line's value out of wpa_cli's status, "" with none */
static void status_value(const char *text, const char *key, char *out, size_t cap)
{
	size_t klen = strlen(key);
	const char *p = text;

	out[0] = '\0';
	while (p && *p) {
		if (!strncmp(p, key, klen) && p[klen] == '=') {
			const char *v = p + klen + 1, *e = strchr(v, '\n');
			size_t n = e ? (size_t)(e - v) : strlen(v);

			if (n >= cap) n = cap - 1;
			memcpy(out, v, n);
			out[n] = '\0';
			return;
		}
		p = strchr(p, '\n');
		if (p) p++;
	}
}

bool wifi_rejoin_parse(const char *status, char *scan, char *nets, wifi_limit_fn limit)
{
	char state[64], addr[64], known[WIFI_MAX_NETS][WIFI_SSID_MAX], id[WIFI_MAX_NETS][16], *line, *save;
	wifi_net heard[WIFI_MAX_NETS];
	int nknown = 0, n, i, k;

	if (!status) return false;
	status_value(status, "wpa_state", state, sizeof state);
	status_value(status, "ip_address", addr, sizeof addr);
	/* Joined with no address yet, and the joining steps themselves: the
	 * way back is under way (wifi_status calls these Connecting, but for
	 * SCANNING and DISCONNECTED, which it calls Idle) */
	if (!strcmp(state, "COMPLETED")) return !addr[0];
	if (!strcmp(state, "ASSOCIATING") || !strcmp(state, "ASSOCIATED") || !strcmp(state, "AUTHENTICATING") ||
	    !strcmp(state, "4WAY_HANDSHAKE") || !strcmp(state, "GROUP_HANDSHAKE"))
		return true;
	if (strcmp(state, "SCANNING") && strcmp(state, "DISCONNECTED")) return false;
	/* Scanning after a drop: back only to a network it holds, turned on,
	 * that its scan still hears */
	for (line = nets ? strtok_r(nets, "\n", &save) : NULL; line; line = strtok_r(NULL, "\n", &save)) {
		char *ssid = strchr(line, '\t'), *end;

		if (!ssid || !strncmp(line, "network id", 10)) continue;
		if (strstr(line, "[DISABLED]") || strstr(line, "[TEMP-DISABLED]")) continue;
		end = strchr(++ssid, '\t');
		if (end) *end = '\0';
		if (!ssid[0] || nknown >= WIFI_MAX_NETS) continue;
		snprintf(id[nknown], sizeof id[0], "%.*s", (int)strcspn(line, "\t"), line);
		snprintf(known[nknown++], WIFI_SSID_MAX, "%s", ssid);
	}
	if (!nknown || !scan) return false;
	n = wifi_scan_parse(scan, known, nknown, NULL, heard, WIFI_MAX_NETS);
	/* One kept to a band is still in the scan on the other, and the
	 * supplicant never joins it there: no way back */
	for (i = 0; i < n; i++)
		for (k = 0; heard[i].known && k < nknown; k++) {
			int only = strcmp(known[k], heard[i].ssid) ? -1 : limit ? limit(id[k]) : 0;

			if (!only || (only > 0 && (!heard[i].bands || (only & heard[i].bands)))) return true;
		}
	return false;
}

#ifdef __linux__

#include <unistd.h>
#include <errno.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>

#ifndef WPA_CLI
#define WPA_CLI  "/usr/sbin/wpa_cli"
#endif
#ifndef WPA_SOCK
#define WPA_SOCK "/var/run/wpa_supplicant"   /* wpa_supplicant's own default */
#endif
#define WLAN     "wlan0"

/* wpa_cli with the socket and interface always supplied, because forgetting
 * either makes it talk to a default path that does not exist here and fail in
 * a way that looks like "no wifi" rather than "wrong arguments". */
static int wpa(char *out, size_t cap, const char *a, const char *b,
               const char *c, const char *d)
{
	char *argv[10];
	int n = 0;

	argv[n++] = (char *)WPA_CLI;
	argv[n++] = (char *)"-p";
	argv[n++] = (char *)WPA_SOCK;
	argv[n++] = (char *)"-i";
	argv[n++] = (char *)WLAN;
	if (a) argv[n++] = (char *)a;
	if (b) argv[n++] = (char *)b;
	if (c) argv[n++] = (char *)c;
	if (d) argv[n++] = (char *)d;
	argv[n] = NULL;
	return spawn_capture(argv, out, cap, 0);
}

static bool wpa_ok(const char *a, const char *b, const char *c, const char *d)
{
	char out[128];
	return wpa(out, sizeof out, a, b, c, d) == 0 && strncmp(out, "OK", 2) == 0;
}

bool wifi_dual_band(void)
{
	char caps[8192], freqs[1024];
	return wpa(caps, sizeof caps, "get_capability", "freq", NULL, NULL) == 0 &&
	       wifi_freq_list(caps, WIFI_24, freqs, sizeof freqs) &&
	       wifi_freq_list(caps, WIFI_5, freqs, sizeof freqs);
}

/* One value out of `key=value` output. */
static bool kv(const char *text, const char *key, char *out, int cap)
{
	size_t klen = strlen(key);
	const char *p = text;

	while (p && *p) {
		if (!strncmp(p, key, klen) && p[klen] == '=') {
			const char *v = p + klen + 1;
			const char *e = strchr(v, '\n');
			int n = e ? (int)(e - v) : (int)strlen(v);
			if (n >= cap) n = cap - 1;
			memcpy(out, v, (size_t)n);
			out[n] = '\0';
			return true;
		}
		p = strchr(p, '\n');
		if (p) p++;
	}
	return false;
}

#define SAID_MAX (16 * 1024)   /* 80 kernel lines and the firmware's, with room */
bool wifi_up(void)
{
	char out[128], *said;
	int i;

	if (wpa(out, sizeof out, "ping", NULL, NULL, NULL) == 0 &&
	    strstr(out, "PONG")) return true;

	/* What the script says goes to the log if Wi-Fi does not come up: why,
	 * as far as the system can tell (the Brick's names its chip driver's
	 * kernel lines and its firmware files' sums), all a player with no
	 * network has to send. A longer answer is cut at SAID_MAX */
	said = malloc(SAID_MAX);
	{
		char *argv[] = { (char *)"/etc/init.d/wpa_supplicant",
		                 (char *)"start", NULL };
		spawn_capture(argv, said, said ? SAID_MAX : 0, 0);
	}
	/* The stock start_service retries `ifconfig wlan0 up` five times with
	 * usleep 500000 between, so the socket is not there the instant this
	 * returns. Wait for the socket rather than for a guessed duration. */
	for (i = 0; i < 20; i++) {
		sleep(1);
		if (wpa(out, sizeof out, "ping", NULL, NULL, NULL) == 0 &&
		    strstr(out, "PONG")) { free(said); return true; }
	}
	fprintf(stderr, "wifi: Wi-Fi On did not come up\n");
	if (said && said[0]) fprintf(stderr, "%s%s", said, said[strlen(said) - 1] == '\n' ? "" : "\n");
	free(said);
	return false;
}

void wifi_down(void)
{
	char *argv[] = { (char *)"/etc/init.d/wpa_supplicant",
	                 (char *)"stop", NULL };
	spawn_capture(argv, NULL, 0, 0);
}

long wifi_down_begin(void)
{
	char *argv[] = { (char *)"/etc/init.d/wpa_supplicant",
	                 (char *)"stop", NULL };
	return spawn_child(argv);
}

/* Saved networks, so the list can say which ones are already known. */
static int known_ssids(char list[][WIFI_SSID_MAX], int max)
{
	char out[4096];
	char *line, *save;
	int n = 0;

	if (wpa(out, sizeof out, "list_networks", NULL, NULL, NULL) != 0) return 0;
	for (line = strtok_r(out, "\n", &save); line;
	     line = strtok_r(NULL, "\n", &save)) {
		char *tab = strchr(line, '\t');
		char *end;
		if (!tab) continue;                       /* the header has no tabs */
		if (!strncmp(line, "network id", 10)) continue;
		end = strchr(++tab, '\t');
		if (end) *end = '\0';
		if (n < max) snprintf(list[n++], WIFI_SSID_MAX, "%s", tab);
	}
	return n;
}

/* The networks the supplicant already holds, with no scan and no radio time.
 * Instant, so a screen has something to show while a scan runs. Signal is 0 and
 * meaningless until the scan lands - a saved network is not necessarily in
 * range, and this deliberately does not pretend to know. */
int wifi_known(wifi_net *out, int max)
{
	char list[WIFI_MAX_NETS][WIFI_SSID_MAX];
	int n, i, k = 0;

	n = known_ssids(list, WIFI_MAX_NETS);
	for (i = 0; i < n && k < max; i++) {
		memset(&out[k], 0, sizeof out[k]);
		/* Bounded read, not just a bounded write. known_ssids terminates
		 * every row, but the compiler cannot see that and assumes the copy
		 * could run the whole 24 x 33 array. */
		snprintf(out[k].ssid, sizeof out[k].ssid, "%.*s",
		         (int)(WIFI_SSID_MAX - 1), list[i]);
		out[k].known = true;
		out[k].secured = true;    /* a saved network needed a key, or did not */
		k++;
	}
	return k;
}

/* Subscribe before SCAN. Counting rows cannot distinguish a completed
 * dual-band scan from a cached list followed by late 5 GHz results.
 * Use a Linux autobound datagram socket so there is no client pathname
 * to leave behind. One scan belongs to the foreground screen. */
static char g_scan[8192];
static int scan_fd = -1;
static enum { ATTACHING, REQUESTED, SCANNING } scan_phase;
static struct timespec scan_end;

/* A control request and the scan it starts are separate operations.
 * Match wpa_supplicant 2.11's wpa_ctrl_request and the event-capable
 * nl80211 driver's scan watchdog. Neither timeout means results are ready. */
static void scan_deadline(void)
{
	clock_gettime(CLOCK_MONOTONIC, &scan_end);
	scan_end.tv_sec += scan_phase == SCANNING ? 30 : 10;
}

static void detach(int *fd)
{
	if (*fd < 0) return;
	if (send(*fd, "DETACH", 6, MSG_DONTWAIT) != 6 && errno != ECONNREFUSED && errno != ENOTCONN)
		perror("wifi: detach from events");
	close(*fd);
	*fd = -1;
}

/* A socket that asked for the supplicant's events, -1 without one */
static int attach(void)
{
	const struct sockaddr_un local = { .sun_family = AF_UNIX };
	const struct sockaddr_un remote = { .sun_family = AF_UNIX, .sun_path = WPA_SOCK "/" WLAN };
	int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);

	if (fd < 0 ||
	    bind(fd, (const struct sockaddr *)&local, offsetof(struct sockaddr_un, sun_path)) < 0 ||
	    connect(fd, (const struct sockaddr *)&remote, sizeof remote) < 0 ||
	    send(fd, "ATTACH", 6, 0) != 6) {
		perror("wifi: subscribe to events");
		if (fd >= 0) close(fd);
		return -1;
	}
	return fd;
}

void wifi_scan_cancel(void) { detach(&scan_fd); }

/* The joined network, watched beside the scans: it can drop, or roam to the
 * other band, with no scan of ours */
static int watch_fd = -1;

void wifi_watch_stop(void) { detach(&watch_fd); }

void wifi_watch_start(void)
{
	wifi_watch_stop();
	watch_fd = attach();
}

bool wifi_watch_changed(void)
{
	bool changed = false;
	char msg[512];
	ssize_t n;

	if (watch_fd < 0) return false;
	while ((n = recv(watch_fd, msg, sizeof msg - 1, 0)) > 0) {
		msg[n] = '\0';
		if (msg[0] == '<' && (strstr(msg, ">CTRL-EVENT-CONNECTED") || strstr(msg, ">CTRL-EVENT-DISCONNECTED") ||
		                      strstr(msg, ">CTRL-EVENT-TERMINATING"))) changed = true;
	}
	if (n < 0 && errno == EAGAIN) return changed;
	wifi_watch_stop();
	return true;
}

bool wifi_scan_start(void)
{
	wifi_scan_cancel();
	g_scan[0] = '\0';
	if ((scan_fd = attach()) < 0) return false;
	scan_phase = ATTACHING;
	scan_deadline();
	return true;
}

static int scan_remaining(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	long ms = (scan_end.tv_sec - now.tv_sec) * 1000 + (scan_end.tv_nsec - now.tv_nsec) / 1000000;
	return ms > 0 ? (int)ms : 0;
}

int wifi_scan_poll(void)
{
	if (scan_fd < 0) return -1;
	/* A result can already be queued when a modal closes. Drain the socket
	 * before declaring a timeout, including on the blocking caller's wake. */
	for (;;) {
		char msg[512];
		ssize_t n = recv(scan_fd, msg, sizeof msg - 1, 0);
		if (n < 0 && errno == EAGAIN) {
			if (scan_remaining()) return 0;
			break;
		}
		if (n <= 0) break;
		msg[n] = '\0';
		if (msg[0] == '<') {
			const char *event = strchr(msg, '>');
			if (!event) continue;
			event++;
			/* The supplicant's own scan, refused by the driver and
			 * tried again: ours is answered by the next one */
			if (strstr(event, "CTRL-EVENT-SCAN-FAILED") == event && strstr(event, "retry=1"))
				continue;
			if (strstr(event, "CTRL-EVENT-TERMINATING") == event ||
			    strstr(event, "CTRL-EVENT-INTERFACE-DISABLED") == event ||
			    strstr(event, "CTRL-EVENT-SCAN-FAILED") == event) break;
			if (scan_phase != SCANNING || strstr(event, "CTRL-EVENT-SCAN-RESULTS") != event)
				continue;
			wifi_scan_cancel();
			if (wpa(g_scan, sizeof g_scan, "scan_results", NULL, NULL, NULL) == 0 &&
			    !strncmp(g_scan, "bssid", 5)) return 1;
			g_scan[0] = '\0';
			fprintf(stderr, "wifi: cannot read scan results\n");
			return -1;
		}
		if (scan_phase == ATTACHING && !strcmp(msg, "OK\n")) {
			if (send(scan_fd, "SCAN", 4, 0) != 4) break;
			scan_phase = REQUESTED;
			scan_deadline();
		} else if (scan_phase == REQUESTED &&
		           (!strcmp(msg, "OK\n") || !strcmp(msg, "FAIL-BUSY\n"))) {
			/* An in-progress scan publishes the same completion event. */
			scan_phase = SCANNING;
			scan_deadline();
		} else break;
	}
	fprintf(stderr, "wifi: scan %s\n", scan_remaining() ? "failed" : "timed out");
	wifi_scan_cancel();
	return -1;
}

/* The id wpa_supplicant already has for this SSID, or -1. */
static int saved_id(const char *ssid, char *out_id, size_t cap)
{
	char out[4096];
	char *line, *save;

	if (wpa(out, sizeof out, "list_networks", NULL, NULL, NULL) != 0) return -1;
	for (line = strtok_r(out, "\n", &save); line;
	     line = strtok_r(NULL, "\n", &save)) {
		char *tab = strchr(line, '\t'), *end;
		if (!tab || !strncmp(line, "network id", 10)) continue;
		*tab = '\0';
		end = strchr(++tab, '\t');
		if (end) *end = '\0';
		if (strcmp(tab, ssid)) continue;
		snprintf(out_id, cap, "%.15s", line);
		return 0;
	}
	return -1;
}

/* The bands a saved network is kept to, 0 for any */
static int saved_limit(const char *id)
{
	char out[1024];

	if (wpa(out, sizeof out, "get_network", id, "freq_list", NULL) != 0) return 0;
	return wifi_list_bands(out);
}

int wifi_scan_take(wifi_net *out, int max)
{
	char known[WIFI_MAX_NETS][WIFI_SSID_MAX];
	char id[16];
	int nknown, n, i;

	if (!g_scan[0]) return 0;           /* radio up, nothing heard */
	nknown = known_ssids(known, WIFI_MAX_NETS);
	n = wifi_scan_parse(g_scan, known, nknown, NULL, out, max);
	for (i = 0; i < n; i++)
		if (out[i].known && saved_id(out[i].ssid, id, sizeof id) == 0) out[i].only = saved_limit(id);
	return n;
}

int wifi_scan_take_named(const char *prefix, wifi_net *out, int max)
{
	if (!g_scan[0]) return 0;
	return wifi_scan_parse(g_scan, NULL, 0, prefix ? prefix : "", out, max);
}

/* The blocking form, kept for the --wifi diagnostic where standing still is
 * exactly what is wanted. Built on the same three calls so there is one scan
 * implementation rather than two that can disagree. */
int wifi_scan(wifi_net *out, int max)
{
	if (!wifi_scan_start()) return -1;
	int state;
	while ((state = wifi_scan_poll()) == 0) {
		struct pollfd fd = { .fd = scan_fd, .events = POLLIN };
		if (poll(&fd, 1, scan_remaining()) < 0 && errno != EINTR) {
			wifi_scan_cancel();
			return -1;
		}
	}
	if (state < 0) return -1;
	return wifi_scan_take(out, max);
}

/* The address. ZyperOS starts no DHCP client of its own: the system's
 * wpa_cli in action mode owns wlan0's (plastron's /usr/lib/zyperos/wifi-dhcp,
 * which /etc/init.d/wpa_supplicant starts with the supplicant). It asks for a
 * lease on each join, the supplicant's own CONNECTED, and lets it go on each
 * drop, so a join here, a rejoin by the supplicant itself or the Link
 * Cable's join all get an address with nothing asked from this file. It used
 * to be asked from here and from launch.sh as each saw a join, and at a
 * Smart Pro's start (2026-11-30) both saw the same one in the same
 * millisecond: two clients on wlan0, each with a lease. */

/* The supplicant's control socket for wlan0. It is there while wpa_supplicant
 * runs and goes with it: wifi_down stops the service, and the socket is
 * removed. Asking for it is one stat, where asking wpa_cli is a fork out of
 * a 119 MB process that then fails - which, with the radio off on the Brick
 * (plat_has_wifi is always true there), the shelf's status corner did every
 * two seconds. */
static bool wpa_running(void)
{
	return access(WPA_SOCK "/" WLAN, F_OK) == 0;
}

void wifi_turn(bool on)
{
	char *argv[] = { (char *)"/etc/init.d/wpa_supplicant",
	                 (char *)(on ? "start" : "stop"), NULL };

	if (on == wpa_running()) return;
	if (spawn_detached(argv, NULL, NULL) < 0)
		fprintf(stderr, "wifi: could not %s the service\n", on ? "start" : "stop");
}

static wifi_state status_read(char *ssid, int ssid_cap, char *ip, int ip_cap,
                              int *mhz, const char *expected_id)
{
	char out[2048], state[64], val[32];

	if (mhz) *mhz = 0;
	if (ssid && ssid_cap) ssid[0] = '\0';
	if (ip && ip_cap) ip[0] = '\0';

	if (!wpa_running()) return WIFI_OFF;
	if (wpa(out, sizeof out, "status", NULL, NULL, NULL) != 0) return WIFI_OFF;
	if (!kv(out, "wpa_state", state, sizeof state)) return WIFI_OFF;

	if (ssid && ssid_cap) kv(out, "ssid", ssid, ssid_cap);
	if (ip && ip_cap) kv(out, "ip_address", ip, ip_cap);

	/* COMPLETED is associated, which is not the same as usable.
	 *
	 * wpa_supplicant rejoins a saved network on its own at startup, so the
	 * state reaches COMPLETED before the DHCP client has a lease - and
	 * reporting that as CONNECTED put the SSID in the menu and lit up every
	 * row that needs the network. Over The Hare then opened and said "Wi-Fi
	 * went away", which is the one thing that had not happened. An
	 * association with no address is still connecting. */
	if (!strcmp(state, "COMPLETED")) {
		char addr[64];

		if (expected_id && (!kv(out, "id", val, sizeof val) || strcmp(val, expected_id)))
			return WIFI_CONNECTING;
		if (mhz && kv(out, "freq", val, sizeof val)) *mhz = atoi(val);
		if (kv(out, "ip_address", addr, sizeof addr) && addr[0])
			return WIFI_CONNECTED;
		return WIFI_CONNECTING;
	}
	if (!strcmp(state, "SCANNING") || !strcmp(state, "DISCONNECTED") ||
	    !strcmp(state, "INACTIVE"))   return WIFI_IDLE;
	return WIFI_CONNECTING;
}

wifi_state wifi_status(char *ssid, int ssid_cap, char *ip, int ip_cap)
{
	return status_read(ssid, ssid_cap, ip, ip_cap, NULL, NULL);
}

wifi_state wifi_association(char *ssid, int cap, int *mhz)
{
	return status_read(ssid, cap, NULL, 0, mhz, NULL);
}

bool wifi_rejoining(void)
{
	char status[2048], scan[8192], nets[4096];

	if (!wpa_running()) return false;
	if (wpa(status, sizeof status, "status", NULL, NULL, NULL) != 0) return false;
	if (wpa(scan, sizeof scan, "scan_results", NULL, NULL, NULL) != 0) scan[0] = '\0';
	if (wpa(nets, sizeof nets, "list_networks", NULL, NULL, NULL) != 0) nets[0] = '\0';
	return wifi_rejoin_parse(status, scan, nets, saved_limit);
}

bool wifi_signal_poll(char *out, int cap)
{
	if (!out || cap <= 0) return false;
	out[0] = '\0';
	return wpa_running() &&
	       wpa(out, (size_t)cap, "signal_poll", NULL, NULL, NULL) == 0;
}

static bool join(const char *ssid, const char *psk, const wifi_net *net, int band)
{
	char out[256], id[16], quoted[WIFI_SSID_MAX + 4], qpsk[80];
	char freqs[1024] = "0", prior[1024] = "0", caps[8192];
	bool reused = false, changed = false;
	int i;

	if (!ssid || !*ssid) return false;
	if (!wifi_up()) return false;
	if (band && (wpa(caps, sizeof caps, "get_capability", "freq", NULL, NULL) != 0 ||
	             !wifi_freq_list(caps, band, freqs, sizeof freqs))) return false;

	/* An already-saved network is joined by its id. Creating a second entry
	 * for it and handing that entry no passphrase produced a key_mgmt=NONE
	 * config - an OPEN network - pointed at a WPA2 access point, which cannot
	 * associate. That is what "connect to a saved network" did until
	 * 2026-08-29, and it failed every time. */
	if (psk && *psk) {
		/* A new passphrase for a known SSID replaces the old entry rather
		 * than sitting beside it, or the stale one competes to associate. */
		if (saved_id(ssid, id, sizeof id) == 0 &&
		    !wpa_ok("remove_network", id, NULL, NULL)) return false;
	} else if (saved_id(ssid, id, sizeof id) == 0) {
		reused = true;
	} else if (net && net->known) {
		/* The supplicant or dongle changed since the scan. Never turn
		 * an unavailable saved credential into a new open network. */
		return false;
	}

	if (!reused && wpa(out, sizeof out, "add_network", NULL, NULL, NULL) != 0)
		return false;
	if (!reused)
	{	/* the id is the last line, and there may be a status line above it */
		char *nl = strrchr(out, '\n');
		char *v = out;
		while (nl && (nl == out || nl[1] == '\0')) { *nl = '\0'; nl = strrchr(out, '\n'); }
		if (nl) v = nl + 1;
		snprintf(id, sizeof id, "%.15s", v);
	}
	if (!id[0] || id[0] < '0' || id[0] > '9') return false;

	/* wpa_supplicant wants the value quoted INSIDE the argument: the quotes
	 * are part of the config syntax, not shell quoting, and execv would never
	 * have stripped them anyway. */
	if (!reused) {
		snprintf(quoted, sizeof quoted, "\"%s\"", ssid);
		if (!wpa_ok("set_network", id, "ssid", quoted)) goto fail;

		if (psk && *psk) {
			snprintf(qpsk, sizeof qpsk, "\"%s\"", psk);
			if (!wpa_ok("set_network", id, "psk", qpsk)) goto fail;
		} else {
			/* Genuinely open, and only because the scan said so. */
			if (!wpa_ok("set_network", id, "key_mgmt", "NONE")) goto fail;
		}
	}

	if (net && reused && net->secured && net->bands) {
		if (wpa(out, sizeof out, "get_network", id, "key_mgmt", NULL) != 0 ||
		    !strncmp(out, "FAIL", 4) || !strncmp(out, "NONE", 4)) goto fail;
	}
	if (net && reused) {
		if (wpa(prior, sizeof prior, "get_network", id, "freq_list", NULL) != 0)
			goto fail;
		prior[strcspn(prior, "\n")] = 0;
		if (!strcmp(prior, "FAIL") || !prior[0]) strcpy(prior, "0");
		if (strspn(prior, "0123456789 ") != strlen(prior)) goto fail;
	}
	if (net && strcmp(prior, freqs)) {
		if (!wpa_ok("set_network", id, "freq_list", freqs)) goto fail;
		changed = true;
	}
	if (!wpa_ok("enable_network", id, NULL, NULL)) goto fail;
	if (!wpa_ok("select_network", id, NULL, NULL)) goto fail;
	if (changed && reused && !wpa_ok("reassociate", NULL, NULL, NULL)) goto fail;

	/* Association is not instant and a wrong passphrase looks exactly like a
	 * slow one until the supplicant gives up, so this waits rather than
	 * reporting a success the moment the command was accepted. CONNECTED is
	 * with the address the join's DHCP client got (see wifi_status). */
	for (i = 0; i < 20; i++) {
		sleep(1);
		int mhz;
		if (status_read(NULL, 0, NULL, 0, &mhz, id) == WIFI_CONNECTED &&
		    (!band || wifi_band(mhz) == band)) break;
	}
	if (i == 20) goto fail;

	/* Only now is the credential worth keeping. Saving before association
	 * would fill the config with passwords that never worked.
	 * A card that cannot be written keeps the join: the player is online
	 * until the next start, and the log says why not after it. */
	if (!wpa_ok("save_config", NULL, NULL, NULL))
		fprintf(stderr, "wifi: joined, but the network could not be saved\n");
	return true;

fail:
	/* select_network disables every OTHER network, so a failed attempt used
	 * to leave the whole saved list switched off - one bad try and the device
	 * never rejoined anything again, silently, with wpa_state sitting at
	 * INACTIVE and the saved entry marked [DISABLED]. Put them back. */
	if (changed && reused && !wpa_ok("set_network", id, "freq_list", prior))
		fprintf(stderr, "wifi: restoring the earlier frequency list failed\n");
	if (!reused && !wpa_ok("remove_network", id, NULL, NULL))
		fprintf(stderr, "wifi: removing the failed join failed\n");
	if (!wpa_ok("enable_network", "all", NULL, NULL))
		fprintf(stderr, "wifi: restoring saved networks failed\n");
	return false;
}

bool wifi_connect(const char *ssid, const char *psk) { return join(ssid, psk, NULL, WIFI_AUTO); }

bool wifi_join_network(const wifi_net *net, const char *psk, int band)
{
	if (!net || (net->secured && !net->known && (!psk || !*psk))) return false;
	if (band && net->bands && !(net->bands & band)) return false;
	return join(net->ssid, psk, net, band);
}

bool wifi_forget(const char *ssid)
{
	char out[4096];
	char *line, *save;
	bool hit = false;

	if (wpa(out, sizeof out, "list_networks", NULL, NULL, NULL) != 0) return false;
	for (line = strtok_r(out, "\n", &save); line;
	     line = strtok_r(NULL, "\n", &save)) {
		char *tab = strchr(line, '\t');
		char *end, id[16];
		if (!tab || !strncmp(line, "network id", 10)) continue;
		*tab = '\0';
		snprintf(id, sizeof id, "%.15s", line);
		end = strchr(++tab, '\t');
		if (end) *end = '\0';
		if (strcmp(tab, ssid)) continue;
		if (wpa_ok("remove_network", id, NULL, NULL)) hit = true;
	}
	if (hit) {
		char tmp[128];
		wpa(tmp, sizeof tmp, "save_config", NULL, NULL, NULL);
	}
	return hit;
}

bool wifi_remember(const char *ssid, const char *key_mgmt, const char *psk)
{
	char out[256], id[16], quoted[WIFI_SSID_MAX + 4];
	char *nl, *v;

	if (!ssid || !*ssid || saved_id(ssid, id, sizeof id) == 0) return false;
	if (wpa(out, sizeof out, "add_network", NULL, NULL, NULL) != 0) return false;
	/* the id is the last line, as wifi_connect reads it */
	v = out;
	nl = strrchr(out, '\n');
	while (nl && (nl == out || nl[1] == '\0')) { *nl = '\0'; nl = strrchr(out, '\n'); }
	if (nl) v = nl + 1;
	snprintf(id, sizeof id, "%.15s", v);
	if (!id[0] || id[0] < '0' || id[0] > '9') return false;
	snprintf(quoted, sizeof quoted, "\"%s\"", ssid);
	/* As the other handheld's file has it: a passphrase in its quotes or
	 * 64 hex digits, and its key management; enabled, never selected, so
	 * the network joined now stays joined */
	if (!wpa_ok("set_network", id, "ssid", quoted) ||
	    (psk && *psk && !wpa_ok("set_network", id, "psk", psk)) ||
	    (key_mgmt && *key_mgmt && !wpa_ok("set_network", id, "key_mgmt", key_mgmt)) ||
	    !wpa_ok("enable_network", id, NULL, NULL)) {
		wpa_ok("remove_network", id, NULL, NULL);
		return false;
	}
	wpa(out, sizeof out, "save_config", NULL, NULL, NULL);
	return true;
}

/* ---- a network for a while (the Link Cable) -------------------------------- */

static char g_temp_id[16];
static bool g_temp_was_off;

bool wifi_join_temp(const char *ssid, const char *bssid, const char *psk)
{
	char out[256], quoted[WIFI_SSID_MAX + 4], qpsk[80];
	char *nl, *v;

	if (!ssid || !*ssid || g_temp_id[0]) return false;
	if (bssid && *bssid && !wifi_bssid_ok(bssid)) return false;
	g_temp_was_off = !wpa_running();
	if (!wifi_up()) return false;
	if (wpa(out, sizeof out, "add_network", NULL, NULL, NULL) != 0) return false;
	/* the id is the last line, and there may be a status line above it */
	nl = strrchr(out, '\n');
	while (nl && (nl == out || nl[1] == '\0')) { *nl = '\0'; nl = strrchr(out, '\n'); }
	v = nl ? nl + 1 : out;
	if (*v < '0' || *v > '9') return false;
	snprintf(g_temp_id, sizeof g_temp_id, "%.15s", v);
	snprintf(quoted, sizeof quoted, "\"%s\"", ssid);
	if (!wpa_ok("set_network", g_temp_id, "ssid", quoted)) goto fail;
	if (psk && *psk) {
		snprintf(qpsk, sizeof qpsk, "\"%s\"", psk);
		if (!wpa_ok("set_network", g_temp_id, "psk", qpsk)) goto fail;
	} else if (!wpa_ok("set_network", g_temp_id, "key_mgmt", "NONE")) {
		goto fail;
	}
	/* That radio alone: a network block with a `bssid` associates only
	 * with it (wpa_supplicant.conf's own field), so two hosts under one
	 * name are each reachable */
	if (bssid && *bssid && !wpa_ok("set_network", g_temp_id, "bssid", bssid)) goto fail;
	/* select_network disables every other network in the running
	 * supplicant (not in its file, which is never saved here):
	 * wifi_join_temp_end enables them again */
	if (!wpa_ok("select_network", g_temp_id, NULL, NULL)) goto fail;
	return true;

fail:
	wpa(out, sizeof out, "remove_network", g_temp_id, NULL, NULL);
	wpa(out, sizeof out, "enable_network", "all", NULL, NULL);
	g_temp_id[0] = '\0';
	return false;
}

int wifi_join_temp_poll(char *ip, int n)
{
	char addr[32] = "";

	if (!g_temp_id[0]) return -1;
	/* Joined, with the address its DHCP server gave: the system's client
	 * let the last network's go at the drop select_network made, and asked
	 * this one's at the join (wifi_status) */
	if (wifi_status(NULL, 0, addr, sizeof addr) != WIFI_CONNECTED) return 0;
	if (!addr[0] || !strncmp(addr, "169.254.", 8)) return 0;
	if (ip && n > 0) snprintf(ip, (size_t)n, "%s", addr);
	return 1;
}

void wifi_join_temp_end(void)
{
	char out[256];

	if (!g_temp_id[0]) return;
	wpa(out, sizeof out, "remove_network", g_temp_id, NULL, NULL);
	wpa(out, sizeof out, "enable_network", "all", NULL, NULL);
	g_temp_id[0] = '\0';
	if (g_temp_was_off) {
		wifi_down();
		return;
	}
	/* Back to a saved network, as the supplicant picks one; the system's
	 * DHCP client asks it for a lease as it joins */
	wpa(out, sizeof out, "reassociate", NULL, NULL, NULL);
}

#else  /* host build: no radio, and the shelf still has to run */

bool wifi_dual_band(void) { return false; }
bool wifi_join_network(const wifi_net *net, const char *psk, int band)
{
	(void)net; (void)psk; (void)band; return false;
}
wifi_state wifi_association(char *ssid, int cap, int *mhz)
{
	if (mhz) *mhz = 0;
	return wifi_status(ssid, cap, NULL, 0);
}

bool wifi_up(void) { return false; }
void wifi_down(void) { }
long wifi_down_begin(void) { return -1; }
void wifi_turn(bool on) { (void)on; }
int wifi_scan(wifi_net *out, int max) { (void)out; (void)max; return -1; }
int wifi_known(wifi_net *out, int max) { (void)out; (void)max; return 0; }
void wifi_scan_cancel(void) { }
void wifi_watch_start(void) { }
void wifi_watch_stop(void) { }
bool wifi_watch_changed(void) { return false; }
bool wifi_scan_start(void) { return false; }
int wifi_scan_poll(void) { return -1; }
int wifi_scan_take(wifi_net *out, int max) { (void)out; (void)max; return 0; }
int wifi_scan_take_named(const char *prefix, wifi_net *out, int max)
{
	(void)prefix; (void)out; (void)max; return 0;
}
bool wifi_connect(const char *ssid, const char *psk)
{
	(void)ssid; (void)psk; return false;
}
wifi_state wifi_status(char *ssid, int ssid_cap, char *ip, int ip_cap)
{
	if (ssid && ssid_cap) ssid[0] = '\0';
	if (ip && ip_cap) ip[0] = '\0';
	return WIFI_OFF;
}
bool wifi_rejoining(void) { return false; }
bool wifi_forget(const char *ssid) { (void)ssid; return false; }
bool wifi_remember(const char *ssid, const char *key_mgmt, const char *psk)
{
	(void)ssid; (void)key_mgmt; (void)psk; return false;
}
bool wifi_join_temp(const char *ssid, const char *bssid, const char *psk)
{
	(void)ssid; (void)bssid; (void)psk; return false;
}
int  wifi_join_temp_poll(char *ip, int n) { (void)ip; (void)n; return -1; }
void wifi_join_temp_end(void) { }
bool wifi_signal_poll(char *out, int cap)
{
	if (out && cap > 0) out[0] = '\0';
	return false;
}

#endif
