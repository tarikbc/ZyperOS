/* SPDX-License-Identifier: GPL-3.0-only */
/* One launcher's Wi-Fi for two handhelds' own network, for
 * tools/radioback-check.py: the real hotspot, join and their ends, with no
 * screen. What it has come to is said on stdout, and "end" on stdin is Stop. */
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "../src/hotend.h"
#include "../src/hotspot.h"
#include "../src/ownnet.h"
#include "../src/platform.h"
#include "../src/wdog.h"
#include "../src/wifi.h"
#include "../src/wifinow.h"

unsigned plat_now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}
bool plat_has_wifi(void) { return true; }
bool plat_system_has(const char *what) { (void)what; return true; }
int  plat_wifi_radio_on(void) { return 1; }
bool plat_wifi_radio_leave(long *coming) { (void)coming; return false; }
void wdog_hold(const char *why) { (void)why; }
void wdog_release(void) { }

static void nap(void) { usleep(20 * 1000); }

static void say(const char *what)
{
	puts(what);
	fflush(stdout);
}

/* Until it is told to, or its launcher is killed */
static void stop(void)
{
	char line[16];

	if (!fgets(line, sizeof line, stdin)) _exit(3);
}

static void settled(void)
{
	while (wifi_turn_pid()) nap();
}

static int guest(const char *ssid)
{
	char ip[64];
	int got;

	if (!ownnet_scan_start()) { say("no scan"); ownnet_join_end(); return 1; }
	while (!(got = ownnet_scan_poll())) nap();
	say(got > 0 ? "scanned" : "no scan");
	stop();
	if (!wifi_join_temp(ssid, NULL, "zyperos-players")) { say("no join"); ownnet_join_end(); return 1; }
	say("joins");
	/* Sync brings a network of another handheld's meanwhile */
	say(wifi_remember("Sync's", NULL, "\"a password\"") ? "saved" : "not saved");
	(void)ownnet_join_poll(ip, sizeof ip);
	stop();
	ownnet_join_end();
	settled();
	return 0;
}

static int host(const char *ssid)
{
	hotspot_state s = HOTSPOT_FAILED;

	if (hotspot_start_named(ssid, "zyperos-players"))
		while ((s = hotspot_poll()) == HOTSPOT_STARTING) nap();
	say(s == HOTSPOT_UP ? "up" : "failed");
	stop();
	hotspot_stop();
	say("stopped");
	settled();
	return 0;
}

/* A match's host (src/zypernet/launcher/ways.c): a network whose adapter goes
 * is waited for, until the match is over */
static int match(const char *ssid)
{
	static const char *const SAYS[] = { "off", "starting", "up", "failed" };
	struct pollfd over = { .fd = STDIN_FILENO, .events = POLLIN };
	hotspot_state was = HOTSPOT_OFF;

	if (!hotspot_start_named(ssid, "zyperos-players")) return 1;
	for (; !poll(&over, 1, 20); ) {
		const hotspot_state s = hotspot_poll();

		if (s != was) say(SAYS[s]);
		was = s;
		if (s == HOTSPOT_FAILED && !hotspot_return()) break;
	}
	stop();
	hotspot_stop();
	settled();
	return 0;
}

int main(int argc, char *argv[])
{
	if (argc > 1 && !strcmp(argv[1], HOTEND_ARG)) return hotend_main(argc, argv);
	if (argc > 2 && !strcmp(argv[1], "guest")) return guest(argv[2]);
	if (argc > 2 && !strcmp(argv[1], "host")) return host(argv[2]);
	if (argc > 2 && !strcmp(argv[1], "match")) return match(argv[2]);
	if (argc == 2 && !strcmp(argv[1], "next")) {
		/* As main.c's start */
		hotspot_left();
		ownnet_left();
		settled();
		return 0;
	}
	return 2;
}
