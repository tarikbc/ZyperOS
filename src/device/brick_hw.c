/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Brick's facts for the log pack's hardware report
 * (src/hwreport.h): which of its six panels the kernel found (plastron's
 * kernel patch 0012 says it in the kernel's log), its inputs, the PowerVR
 * driver's own line and the GL it gave the launcher, its Wi-Fi chip, how
 * many of its closed files are on the card (plastron's lists of them, which
 * its start checks too), and the start's marks. On the host, the build's
 * desktop, what the host has. */
#include "hwfacts.h"
#ifdef ZYPEROS_KIT_BUILD
#include "../kit.h"
#endif

#include <dirent.h>
#include <string.h>
#include <sys/stat.h>

#ifdef __linux__
/* The closed files: each of the image's lists (plastron's board/brick/
 * closed-files.txt: size, name on the card, sum and URL a line) against the
 * boot partition's closed/. A line is read whole, however long its URL, and
 * only its size and name count (ZyperOS's check-brick-closed) */
static void closed_count(hw_facts *f)
{
	static const char *const lists[] = { "/usr/share/zyperos/closed/pvr-ge8300.list",
	                                     "/usr/share/zyperos/closed/xr829-firmware.list" };
	char line[512], name[128], path[200];
	long size;
	struct stat st;
	size_t i;

	f->closed_present = f->closed_total = 0;
	for (i = 0; i < sizeof lists / sizeof lists[0]; i++) {
		FILE *l = fopen(lists[i], "r");

		while (l && fgets(line, sizeof line, l)) {
			int c;

			/* Longer still: the rest is this line's, not one of its own */
			if (!strchr(line, '\n'))
				while ((c = fgetc(l)) != EOF && c != '\n') {}
			if (sscanf(line, "%ld %127s", &size, name) != 2) continue;
			f->closed_total++;
			snprintf(path, sizeof path, "/boot/closed/%s", name);
			if (!stat(path, &st) && st.st_size == size) f->closed_present++;
		}
		if (l) fclose(l);
	}
}

#endif

#ifdef __linux__
/* The LEDs on the A133's LED controller (its device tree's ledc, 23 of
 * them, CONFIG_LEDS_SUNXI), as /sys/class/leds names them: how many, then
 * their names in the kernel's order, as many as fit */
static void leds_read(hw_facts *f)
{
	DIR *d = opendir("/sys/class/leds");
	struct dirent *e;
	char names[256] = "";
	size_t at = 0;
	int n = 0;

	while (d && (e = readdir(d))) {
		int k;

		if (e->d_name[0] == '.') continue;
		n++;
		k = snprintf(names + at, sizeof names - at, "%s%s", at ? " " : "", e->d_name);
		if (k > 0) at += (size_t)k < sizeof names - at ? (size_t)k : sizeof names - at - 1;
	}
	if (d) closedir(d);
	snprintf(f->leds, sizeof f->leds, "%d%s%.200s", n, n ? ": " : " (none)", names);
}

/* The rumble motor's rail: the AXP2202's BLDO3, which TrimUI's own kernel
 * takes for its motor (its LED driver's regulator_get "axp2202-bldo3"). Its
 * microvolts and state, read only: a later change sets a strength on it only
 * at or under what the boot left (the Brick parity plan's item 14) */
static void motor_rail_read(hw_facts *f)
{
	DIR *d = opendir("/sys/class/regulator");
	struct dirent *e;

	while (d && (e = readdir(d))) {
		char path[300], name[64] = "", uv[24] = "", state[24] = "";

		if (e->d_name[0] == '.') continue;
		snprintf(path, sizeof path, "/sys/class/regulator/%s/name", e->d_name);
		hwf_text(path, name, sizeof name);
		name[strcspn(name, "\n")] = 0;
		if (strcmp(name, "axp2202-bldo3")) continue;
		snprintf(path, sizeof path, "/sys/class/regulator/%s/microvolts", e->d_name);
		hwf_text(path, uv, sizeof uv);
		uv[strcspn(uv, "\n")] = 0;
		snprintf(path, sizeof path, "/sys/class/regulator/%s/state", e->d_name);
		hwf_text(path, state, sizeof state);
		state[strcspn(state, "\n")] = 0;
		snprintf(f->motor_rail, sizeof f->motor_rail, "%s, %s uV, %s", name,
		         uv[0] ? uv : "-", state[0] ? state : "-");
		break;
	}
	if (d) closedir(d);
}
#endif

void plat_hw_facts(hw_facts *f)
{
	memset(f, 0, sizeof *f);
	f->closed_total = -1;
	hwf_common(f);
#ifdef __linux__
	static char klog[1 << 18];   /* the kernel's whole buffer (LOG_BUF_SHIFT 18) */
	char line[160];

	hwf_klog(klog, sizeof klog);
	if (hw_klog_line(klog, "brick panel: ", line, sizeof line))
		snprintf(f->panel, sizeof f->panel, "%s", line + strlen("brick panel: "));
	if (hw_klog_line(klog, "PVR_K:", line, sizeof line))
		snprintf(f->gpu_kernel, sizeof f->gpu_kernel, "%s", line);
	closed_count(f);
	leds_read(f);
	motor_rail_read(f);
#endif
#ifdef ZYPEROS_KIT_BUILD
	kit_hw_facts(f);   /* a test kit's own (src/device/brick_kit.c) */
#endif
}

/* ---- the LEDs' 5 V, for Hardware Check's walk (plat_lights_power) ---------
 *
 * TrimUI's own kernel (the Smart Pro's, read) requests GPIO 107 (PD11) as
 * "led_5v" in its LED driver's probe and drives it high, and low at suspend
 * and shutdown; ours, Allwinner's driver as Creality published it, drives
 * nothing there, and no node of our device tree uses the pin. So the walk
 * powers the LEDs itself: PD11 an output, high in one step so it is never
 * high unasked, exported first where it is not; at its end back to the
 * state it found (src/ledwalk.h's kw_power_end), never low on the Smart Pro,
 * where the same pin is the two controllers' 5 V. As the kits' Hardware
 * Check did it, every step logged. */
#define LED5V_GPIO 107

#ifdef __linux__
#include "../ledwalk.h"
#include "profile.h"

#include <unistd.h>

static char g_led5v_was[32];   /* PD11 as the walk found it; "" when not turned on */

static void led5v_state(char *out, size_t n)
{
	char path[64], dir[16] = "", val[16] = "";
	FILE *f;

	snprintf(path, sizeof path, "/sys/class/gpio/gpio%d/direction", LED5V_GPIO);
	if (access(path, F_OK) != 0) {
		snprintf(out, n, "not exported");
		return;
	}
	if ((f = fopen(path, "r"))) {
		if (fgets(dir, sizeof dir, f)) dir[strcspn(dir, "\n")] = 0;
		fclose(f);
	}
	snprintf(path, sizeof path, "/sys/class/gpio/gpio%d/value", LED5V_GPIO);
	if ((f = fopen(path, "r"))) {
		if (fgets(val, sizeof val, f)) val[strcspn(val, "\n")] = 0;
		fclose(f);
	}
	snprintf(out, n, "%s, %s", dir[0] ? dir : "-", val[0] ? val : "-");
}

static bool led5v_put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");
	bool ok;

	if (!f) return false;
	ok = fputs(text, f) >= 0;
	if (fclose(f) != 0) ok = false;
	return ok;
}

/* Whether PD11 is the lights' 5 V here: the profile's GPIO table says so
 * (the Brick's and the Smart Pro's, led_power_gpio). Where it powers
 * something else alone, the lights need nothing from the walk */
static bool led5v_ours(void)
{
	const device_profile *p = plat_profile();
	int i;

	for (i = 0; i < p->n_gpio; i++)
		if (p->gpio[i].number == LED5V_GPIO) return p->gpio[i].group == DEV_GPIO_LIGHTS;
	return false;
}

bool plat_lights_power(bool on)
{
	char path[64], n[8], after[32];
	const char *to;
	bool ok, unexport = false;

	if (!led5v_ours()) return true;

	snprintf(n, sizeof n, "%d", LED5V_GPIO);
	snprintf(path, sizeof path, "/sys/class/gpio/gpio%d/direction", LED5V_GPIO);
	if (on) {
		led5v_state(g_led5v_was, sizeof g_led5v_was);
		if (access(path, F_OK) != 0) led5v_put("/sys/class/gpio/export", n);
		to = "high";
	} else if (!(to = kw_power_end(g_led5v_was, !strcmp(plat_profile()->id, "smartpro"), &unexport))) {
		return true;   /* not turned on by the walk: nothing to put back */
	}
	ok = led5v_put(path, to);
	if (unexport) led5v_put("/sys/class/gpio/unexport", n);
	led5v_state(after, sizeof after);
	fprintf(stderr, "lights: 5 V %s: gpio%d (PD11) was %s, now %s%s\n", on ? "on" : "back as it was",
	        LED5V_GPIO, on ? g_led5v_was : "as the walk found it", after, ok ? "" : ": refused");
	if (!on) g_led5v_was[0] = 0;
	return ok;
}
#endif
