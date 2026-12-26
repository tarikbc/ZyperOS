/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Brick's test kit (src/kit.h; docs/building.md, "Test kits"):
 * linked only into a kit, never into a release. What kit 1.0.7-kit.1's
 * tester runs, from the Brick parity plan:
 *
 *   - Hardware Check, which was Y on About ZyperOS here, is a page of
 *     Developer Tools on every handheld now (src/devtools_hwcheck.c): the
 *     motor's buzz through Rumble's own (plat_rumble_buzz), the lights' walk
 *     (src/ledwalk.h) with the Brick's LEDs' 5 V from its device file
 *     (src/device/brick_hw.c, plat_lights_power).
 *   - The AXP2202's registers in the log pack's hardware report
 *     (kit_hw_facts, after src/device/brick_hw.c's own facts), read only,
 *     from its regmap file in debugfs, which the image does not mount:
 *     mounted read-only for the read and unmounted after when it was not
 *     there before. Nothing in debugfs or the PMIC is written. Beside them
 *     the LEDs' facts (hc_led_facts), read only too.
 *   - Diatom's present times in its log (diatom/port/brick.c's gl_init):
 *     the file seeded with "auto" at the launcher's start where there is
 *     none, in this handheld's own settings folder (.userdata/brick, or
 *     .userdata/smartpro on a Smart Pro, which runs this kit too;
 *     diatom/port/present_file.h). "auto" forces no path; any file turns
 *     the times on.
 *
 * The GPU path's shaders and consoles are on in a kit too, in the Brick's
 * profile (src/device/brick_profile.c).
 *
 * English only, with no strings in res/strings: a kit's facts are for its
 * tester and leave with the kit, so they stay out of the translations and
 * their checks (tools/i18n.py reads S_ IDs, and this file has none). */
#include "../kit.h"
#include "../ledwalk.h"
#include "hwfacts.h"
#include "../hwreport.h"
#include "platform.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/mount.h>
#endif

/* The LEDs' 5 V: PD11, port D (3) x 32 + 11, TrimUI's "led_5v" */
#define HC_LED5V     107
#define DEBUGFS      "/sys/kernel/debug"

typedef struct {
	/* The LED devices' names, and the LEDs among them (src/ledwalk.h) */
	char    names[KW_NAMES][KW_NAME];
	int     nnames;
	kw_led  leds[KW_LEDS];
	int     nleds;
} hc_page;

#ifdef __linux__
/* Every read below is the facts' (kit_hw_facts), the Linux build's alone */
static void hc_get(const char *path, char *out, size_t n)
{
	FILE *f = fopen(path, "r");

	out[0] = 0;
	if (f) {
		if (!fgets(out, (int)n, f)) out[0] = 0;
		fclose(f);
	}
	out[strcspn(out, "\n")] = 0;
}

/* GPIO `g`'s sysfs state into out: "out, 1", or "not exported" */
static void hc_gpio_state(int g, char *out, size_t n)
{
	char path[64], dir[16], val[16];

	snprintf(path, sizeof path, "/sys/class/gpio/gpio%d/direction", g);
	if (access(path, F_OK) != 0) {
		snprintf(out, n, "not exported");
		return;
	}
	hc_get(path, dir, sizeof dir);
	snprintf(path, sizeof path, "/sys/class/gpio/gpio%d/value", g);
	hc_get(path, val, sizeof val);
	snprintf(out, n, "%s, %s", dir[0] ? dir : "-", val[0] ? val : "-");
}

/* The LED devices' names, in readdir's order, and the LEDs among them */
static void hc_leds_read(hc_page *pg)
{
	DIR *d = opendir("/sys/class/leds");
	struct dirent *e;

	pg->nnames = 0;
	while (d && (e = readdir(d)) && pg->nnames < KW_NAMES)
		if (e->d_name[0] != '.') snprintf(pg->names[pg->nnames++], KW_NAME, "%.47s", e->d_name);
	if (d) closedir(d);
	pg->nleds = kw_group((const char (*)[KW_NAME])pg->names, pg->nnames, pg->leds, KW_LEDS);
}

/* An LED device's file as a number, -1 where unread */
static int hc_led_num(const char *name, const char *file)
{
	char path[128], v[16];

	snprintf(path, sizeof path, "/sys/class/leds/%s/%s", name, file);
	hc_get(path, v, sizeof v);
	return v[0] ? atoi(v) : -1;
}

/* A debugfs file's text, its lines joined with a space, into out */
static void hc_dbg_text(const char *path, char *out, size_t n)
{
	char *p;

	hwf_text(path, out, n);
	while ((p = strchr(out, '\n'))) {
		if (!p[1]) { *p = 0; break; }
		*p = ' ';
	}
}

/* The first line of `path` with `needle` in it, trimmed, into out; "" for none */
static void hc_line_with(const char *path, const char *needle, char *out, size_t n)
{
	FILE *f = fopen(path, "r");
	char l[256];

	out[0] = 0;
	while (f && fgets(l, sizeof l, f)) {
		char *s = l;

		if (!strstr(l, needle)) continue;
		while (*s == ' ' || *s == '\t') s++;
		s[strcspn(s, "\n")] = 0;
		snprintf(out, n, "%s", s);
		break;
	}
	if (f) fclose(f);
}

/* debugfs mounted read-only where it is not; true when it is there, and
 * `here` when this mounted it (hc_debugfs_close unmounts it then) */
static bool hc_debugfs_open(bool *here)
{
	*here = false;
#ifdef __linux__
	if (access(DEBUGFS "/regmap", F_OK) == 0 || access(DEBUGFS "/gpio", F_OK) == 0) return true;
	if (mount("debugfs", DEBUGFS, "debugfs", MS_RDONLY, NULL) != 0) return false;
	*here = true;
	return true;
#else
	return false;
#endif
}

static void hc_debugfs_close(bool here)
{
#ifdef __linux__
	if (here) umount2(DEBUGFS, MNT_DETACH);
#else
	(void)here;
#endif
}

/* How many lines of the kernel's log have `needle` */
static int hc_klog_count(const char *klog, const char *needle)
{
	const char *p = klog;
	int n = 0;

	while ((p = strstr(p, needle))) {
		n++;
		p += strlen(needle);
	}
	return n;
}

/* The lights' facts, a line each, into out, all read only: the LEDs and the
 * levels the kernel holds for them, the 5 V pin, TrimUI's led_anim class if
 * this kernel has one (ours has not), and with debugfs up the LED
 * controller's own files (its hwversion is a register: a version and not
 * r0p0 says its clock is on), the pin in gpiolib's list and pinctrl's, and
 * the LED driver's errors in the kernel's log */
static void hc_led_facts(hc_page *pg, char *out, size_t n, bool debugfs)
{
	static char klog[1 << 18];
	char v[512], w[160];
	size_t at = 0;
	int i, lo = -1, hi = -1;
	DIR *d;
	struct dirent *e;

#define LINE(...) do { \
		int k_ = snprintf(out + at, n - at, __VA_ARGS__); \
		if (k_ > 0) at += (size_t)k_ < n - at ? (size_t)k_ : n - at - 1; \
	} while (0)
	if (!n) return;
	out[0] = 0;
	hc_leds_read(pg);
	for (i = 0; i < pg->nnames; i++) {
		int m = hc_led_num(pg->names[i], "max_brightness");

		if (lo < 0 || m < lo) lo = m;
		if (m > hi) hi = m;
	}
	if (!pg->nnames) LINE("LEDs: none in /sys/class/leds\n");
	else if (lo == hi) LINE("LEDs: %d (%d devices, max_brightness %d)\n", pg->nleds, pg->nnames, hi);
	else LINE("LEDs: %d (%d devices, max_brightness %d to %d)\n", pg->nleds, pg->nnames, lo, hi);
	if (pg->nleds) {
		LINE("Held:");
		for (i = 0; i < pg->nleds; i++) {
			int c;

			LINE(" %s", pg->leds[i].num >= 0 ? "" : pg->leds[i].stem);
			if (pg->leds[i].num >= 0) LINE("%d", pg->leds[i].num);
			for (c = 0; c < pg->leds[i].nch; c++)
				LINE("%s%d", c ? "/" : ":", hc_led_num(pg->names[pg->leds[i].ch[c]], "brightness"));
		}
		LINE("\n");
	}
	hc_gpio_state(HC_LED5V, w, sizeof w);
	LINE("5 V pin: gpio%d (PD11) %s\n", HC_LED5V, w);
	if ((d = opendir("/sys/class/led_anim"))) {
		LINE("led_anim:");
		while ((e = readdir(d)))
			if (e->d_name[0] != '.') LINE(" %s", e->d_name);
		closedir(d);
		hc_get("/sys/class/led_anim/max_scale", w, sizeof w);
		if (w[0]) LINE("; max_scale %s", w);
		hc_get("/sys/class/led_anim/led_enable", w, sizeof w);
		if (w[0]) LINE("; led_enable %s", w);
		LINE("\n");
	} else {
		LINE("led_anim: none\n");
	}
	if (debugfs) {
		hc_get(DEBUGFS "/sunxi_leds/hwversion", v, sizeof v);
		hc_get(DEBUGFS "/sunxi_leds/output_mode", w, sizeof w);
		LINE("Controller: hwversion %s, output_mode %s\n", v[0] ? v : "-", w[0] ? w : "-");
		hc_dbg_text(DEBUGFS "/sunxi_leds/data", v, sizeof v);
		LINE("Controller data: %s\n", v[0] ? v : "-");
		snprintf(w, sizeof w, "gpio-%d ", HC_LED5V);
		hc_line_with(DEBUGFS "/gpio", w, v, sizeof v);
		LINE("gpiolib: %s\n", v[0] ? v : "gpio 107 not requested");
		v[0] = 0;
		if ((d = opendir(DEBUGFS "/pinctrl"))) {
			while (!v[0] && (e = readdir(d))) {
				char path[300];

				if (e->d_name[0] == '.') continue;
				snprintf(path, sizeof path, DEBUGFS "/pinctrl/%s/pinmux-pins", e->d_name);
				hc_line_with(path, "(PD11)", v, sizeof v);
			}
			closedir(d);
		}
		LINE("pinctrl: %s\n", v[0] ? v : "PD11 not listed");
	}
	hw_klog_text(klog, sizeof klog);
	LINE("Kernel log: %d \"led xfer timeout\", %d \"fifo overflow\", %d \"drop this operation\"\n",
	     hc_klog_count(klog, "led xfer timeout"), hc_klog_count(klog, "fifo overflow"),
	     hc_klog_count(klog, "drop this operation"));
#undef LINE
}

#endif

void kit_hw_facts(hw_facts *f)
{
#ifdef __linux__
	static hc_page pg;
	bool here, dbg = hc_debugfs_open(&here);
	char path[300];
	DIR *d;
	struct dirent *e;

	/* Its I2C address is 0x34 (the device tree's pmu@34), so its regmap's
	 * folder ends in "-0034" */
	snprintf(path, sizeof path, "%s/regmap", DEBUGFS);
	if (dbg && (d = opendir(path))) {
		while ((e = readdir(d))) {
			size_t l = strlen(e->d_name);

			if (l < 5 || strcmp(e->d_name + l - 5, "-0034")) continue;
			snprintf(path, sizeof path, "%s/regmap/%s/registers", DEBUGFS, e->d_name);
			hwf_text(path, f->pmic_regs, sizeof f->pmic_regs);
			break;
		}
		closedir(d);
	}
	hc_led_facts(&pg, f->led_facts, sizeof f->led_facts, dbg);
	hc_debugfs_close(here);
#else
	(void)f;
#endif
}

#ifdef __linux__
/* Diatom's present-time file, where its Brick port reads it: this
 * handheld's settings folder (diatom/port/present_file.h) */
#include "../../diatom/port/present_file.h"

/* At the launcher's start, before main: a card whose userdata folder is
 * there and has no such file gets one, once */
__attribute__((constructor)) static void kit_present_seed(void)
{
	char dir[512], file[600];
	FILE *f;

	present_file_paths(dir, sizeof dir, file, sizeof file);
	if (access(dir, F_OK) != 0 || access(file, F_OK) == 0) return;
	if (!(f = fopen(file, "w"))) return;
	fputs("auto\n", f);
	if (fclose(f) == 0)
		fprintf(stderr, "kit: %s seeded with \"auto\": Diatom's present times on\n", file);
}
#endif
