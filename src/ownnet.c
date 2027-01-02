/* SPDX-License-Identifier: GPL-3.0-only */
/* Another handheld's own network, looked for and joined (src/ownnet.h) */
#include "ownnet.h"
#include "fileio.h"
#include "hotspotuse.h"

#include "platform.h"
#include "wdog.h"
#include "wifi.h"
#include "wifinow.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* How the first scan found Wi-Fi, from then to the end: ownnet_left's, and
 * launch.sh leaves the radio alone for it (wifi_lent) */
#ifndef OWNNET_WAS
#define OWNNET_WAS "/tmp/zyperos-ownnet"
#endif

static void was_note(bool off)
{
	FILE *f = fopen(OWNNET_WAS, "we");

	if (!f) return;
	fputs(off ? "off\n" : "on\n", f);
	fclose(f);
}

/* The radio as it was before the first scan: a scan brings the supplicant
 * up, and the end puts it back down if it was */
static bool g_radio_known, g_radio_was_off;
static bool g_radio_raised;      /* a scan has brought Wi-Fi up: with none yet, nothing to put down */

/* A scan asked for while a hotspot's end or a press on the switch is at work:
 * it needs the radio as that leaves it, and the picture goes on meanwhile */
static bool g_scan_owed;

static bool scan_begin(void)
{
	/* Check here as well as at entry. A queued scan can outlast the menu
	 * that requested it. A refusal must not owe a later wifi_down(). */
	if (hotspot_in_use()) return false;
	g_radio_raised = true;
	return wifi_up() && wifi_scan_start();
}

bool ownnet_scan_start(void)
{
	if (hotspot_in_use()) return false;
	if (!g_radio_known) {
		g_radio_was_off = !wifi_to_be_on();
		g_radio_known = true;
		was_note(g_radio_was_off);
	}
	g_scan_owed = wifi_turn_pid() != 0;
	return g_scan_owed || scan_begin();
}

int ownnet_scan_poll(void)
{
	if (g_scan_owed) {
		if (wifi_turn_pid()) return 0;
		g_scan_owed = false;
		return scan_begin() ? 0 : OWNNET_SCAN_REFUSED;
	}
	return wifi_scan_poll();
}

int ownnet_join_poll(char *addr, unsigned n)
{
	static unsigned at;
	unsigned now = plat_now_ms();

	if (at && now - at < 500u) return 0;
	at = now ? now : 1;
	return wifi_join_temp_poll(addr, (int)n);
}

void ownnet_join_end(void)
{
	wifi_join_temp_end();
	if (g_radio_raised && g_radio_was_off) {
		/* It waits for a turn under way too, with no end of its own (wdog.h) */
		wdog_hold("Wi-Fi");
		wifi_down();
		wdog_release();
	}
	if (g_radio_known) unlink(OWNNET_WAS);
	g_radio_known = g_radio_was_off = g_radio_raised = g_scan_owed = false;
}

void ownnet_left(void)
{
	char was[8];

	if (access(OWNNET_WAS, F_OK)) return;
	file_head(OWNNET_WAS, was, sizeof was);
	unlink(OWNNET_WAS);
	if (!strncmp(was, "off", 3)) wifi_turn(false);
	else wifi_join_temp_left();
}
