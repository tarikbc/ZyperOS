/* SPDX-License-Identifier: GPL-3.0-only */
/* The display a picture goes on, off the device:
 *
 *     make check-outmode
 *
 * src/outmode.h's mode rule, as the launcher (SDL's modes) and
 * Diatom (the connector's DRM modes) both call them, on the lists a panel and
 * TVs give; and the RG35XX SP's HDMI port (src/device/rg35xxsp_hdmi.c, linked
 * as it is): the kernel's hotplug uevent told from every other one, and the
 * two connectors found in a stub /sys/class/drm with the card names the unit
 * has (card0 panfrost with none, card1-DSI-1 and card1-HDMI-A-1). */
#include "../src/outmode.h"
#include "../src/device/rg35xxsp_hdmi.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static int fails;

static void ok(bool cond, const char *what)
{
	printf("  %s %s\n", cond ? "ok  " : "FAIL", what);
	if (!cond) fails++;
}

#define N(a) ((int)(sizeof a / sizeof a[0]))

static void picks(void)
{
	/* The SP's panel: one mode, taken */
	outmode panel[] = { { 640, 480, 60, true, false } };
	/* A 1080p set: its preferred first, as EDID lists it */
	outmode hd[] = { { 1920, 1080, 60, true, false }, { 1920, 1080, 50, false, false },
	                 { 1280, 720, 60, false, false }, { 720, 480, 60, false, false } };
	/* A 4K set prefers 2160p: the biggest inside 1080p60 instead, at 60 Hz
	 * over 50 and 30 between the three 1080p ones, never the interlaced */
	outmode uhd[] = { { 3840, 2160, 30, true, false }, { 1920, 1080, 30, false, false },
	                  { 1920, 1080, 50, false, false }, { 1920, 1080, 60, false, true },
	                  { 1920, 1080, 60, false, false }, { 1280, 720, 60, false, false } };
	/* A 1080p120 monitor's preferred is over the rate: its 60 */
	outmode fast[] = { { 1920, 1080, 120, true, false }, { 1920, 1080, 60, false, false } };
	/* Nothing inside the cap: its preferred, a picture over none */
	outmode only4k[] = { { 3840, 2160, 60, false, false }, { 3840, 2160, 30, true, false } };
	/* No preferred flag (SDL's list when the desktop mode is not in it) */
	outmode nopref[] = { { 1024, 768, 60, false, false }, { 1280, 720, 60, false, false },
	                     { 1280, 1024, 75, false, false } };

	ok(outmode_pick(panel, N(panel)) == 0, "the panel's one mode");
	ok(outmode_pick(hd, N(hd)) == 0, "a 1080p set's preferred 1920x1080@60");
	ok(outmode_pick(uhd, N(uhd)) == 4, "a 4K set: 1920x1080@60, progressive, not its 2160p");
	ok(outmode_pick(fast, N(fast)) == 1, "a 120 Hz monitor: its 1080p at 60");
	ok(outmode_pick(only4k, N(only4k)) == 1, "nothing inside the cap: the preferred mode");
	ok(outmode_pick(nopref, N(nopref)) == 1,
	   "no preferred: the biggest inside, 1280x720 (1280x1024 is at 75 Hz)");
	ok(outmode_pick(NULL, 0) == -1, "an empty list: none");
}

static void uevents(void)
{
	static const char hot[] = "change@/devices/platform/soc/6000000.hdmi/drm/card1\0ACTION=change\0"
	                          "DEVPATH=/devices/platform/display-engine/drm/card1\0SUBSYSTEM=drm\0"
	                          "HOTPLUG=1\0DEVNAME=dri/card1\0DEVTYPE=drm_minor\0SEQNUM=2077";
	static const char batt[] = "change@/devices/platform/axp717/power_supply/battery\0ACTION=change\0"
	                           "SUBSYSTEM=power_supply\0POWER_SUPPLY_CAPACITY=80";
	static const char lease[] = "change@/devices/virtual/drm/card1\0ACTION=change\0SUBSYSTEM=drm\0"
	                            "LEASE=1";
	static const char udevd[] = "libudev\0\xfe\xed\xca\xfe" "SUBSYSTEM=drm\0HOTPLUG=1";

	ok(rg35xxsp_hdmi_uevent_is_hotplug(hot, sizeof hot), "a DRM hotplug is one");
	ok(!rg35xxsp_hdmi_uevent_is_hotplug(batt, sizeof batt), "the battery's change is not");
	ok(!rg35xxsp_hdmi_uevent_is_hotplug(lease, sizeof lease), "a DRM change without HOTPLUG=1 is not");
	ok(!rg35xxsp_hdmi_uevent_is_hotplug(udevd, sizeof udevd), "udevd's copy is not");
	ok(!rg35xxsp_hdmi_uevent_is_hotplug("SUBSYSTEM=drm", 4), "a message cut short is not");
}

#define SYS "build-native/outmode-sys"

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (f) { fputs(text, f); fclose(f); }
}

static void connectors(void)
{
	rg35xxsp_hdmi h;

	mkdir("build-native", 0755);
	mkdir(SYS, 0755);
	mkdir(SYS "/card0", 0755);                 /* panfrost: no connectors */
	mkdir(SYS "/card1", 0755);
	mkdir(SYS "/card1-DSI-1", 0755);
	mkdir(SYS "/card1-HDMI-A-1", 0755);
	mkdir(SYS "/renderD128", 0755);
	put(SYS "/card1-DSI-1/status", "connected\n");
	put(SYS "/card1-HDMI-A-1/status", "disconnected\n");

	ok(rg35xxsp_hdmi_open(&h), "the HDMI connector is found");
	ok(!strcmp(h.hdmi, SYS "/card1-HDMI-A-1"), "  it is card1-HDMI-A-1");
	ok(!strcmp(h.panel, SYS "/card1-DSI-1"), "  and the panel card1-DSI-1, on its card");
	ok(!strcmp(h.card, "/dev/dri/card1"), "the primary DRM card, not the GPU");
	ok(!rg35xxsp_hdmi_tv_plugged(&h) && !rg35xxsp_hdmi_panel_off(&h), "nothing on the port: the panel");
	put(SYS "/card1-HDMI-A-1/status", "connected\n");
	put(SYS "/card1-DSI-1/status", "disconnected\n");
	ok(rg35xxsp_hdmi_tv_plugged(&h) && rg35xxsp_hdmi_panel_off(&h), "a TV, the panel forced off: the TV");
	put(SYS "/card1-HDMI-A-1/status", "disconnected\n");
	ok(!rg35xxsp_hdmi_tv_plugged(&h) && rg35xxsp_hdmi_panel_off(&h),
	   "TV gone before the launcher starts: cable and selected output disagree");
	put(SYS "/card1-HDMI-A-1/status", "unknown\n");
	ok(!rg35xxsp_hdmi_tv_plugged(&h), "\"unknown\" is not a TV");
}

int main(void)
{
	puts("outmode: the mode a display is driven at");
	picks();
	puts("rg35xxsp hdmi: the kernel's hotplug");
	uevents();
	puts("rg35xxsp hdmi: the connectors in sysfs");
	connectors();
	if (fails) { printf("outmode: %d failed\n", fails); return 1; }
	puts("ok: the picture's display and its mode");
	return 0;
}
