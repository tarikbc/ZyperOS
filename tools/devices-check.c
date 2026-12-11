/* SPDX-License-Identifier: GPL-3.0-only */
/* The device profiles (src/device/profile.h): every profile filled in, every
 * control it has printed with something, no control twice, and today's
 * answers for the GKD Pixel 2, the TrimUI Brick, the R36S and the host's `desktop`,
 * which the launcher's pixels depend on (docs/building.md,
 * Devices). The chip's temperature
 * from the zones a profile names, on a sysfs made in a scratch folder. Then
 * the choice of a profile by its id, as --device makes it on the host. Built
 * with all three profiles, as the host build is. No SDL. */
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "../src/canvas.h"
#include "../src/device/profile.h"
#include "../src/sidelights.h"
#include "../src/ds/button.h"
#include "../src/thermal.h"
#include "device/build.h"

static int fails, checks;

static void ck(int cond, const char *what)
{
	checks++;
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

static bool near(float a, float b) { return a - b < 0.01f && b - a < 0.01f; }

/* Whether the canvas is made for a panel of this shape as it is: at least
 * the 4:3 block and at most CANVAS_W_MAX x CANVAS_H_MAX (src/canvasfit.h),
 * from a 1:1 panel to a 2:1 one, 4:3, 16:9 and 3:2 among them */
static bool canvas_takes(int aw, int ah)
{
	return aw > 0 && ah > 0 && (long)CANVAS_H_MAX * aw >= (long)CANVAS_W * ah &&
	       (long)CANVAS_H * aw <= (long)CANVAS_W_MAX * ah;
}

static void whole(const device_profile *p)
{
	char what[128];
	int i, j;

	snprintf(what, sizeof what, "%s: named, its folders and its controls", p->id ? p->id : "?");
	ck(p->id && *p->id && p->name && *p->name && p->userdata && *p->userdata &&
	   p->boot_label && *p->boot_label && p->buttons && p->n_buttons > 0, what);
	snprintf(what, sizeof what, "%s: About thanks who made its kernel", p->id);
	ck(p->kernel && *p->kernel, what);
	/* The model as another handheld names it (the Link Cable's names):
	 * within src/link.h's LINK_MODEL_MAX (14) and printable, or the link
	 * names it ZyperOS */
	snprintf(what, sizeof what, "%s: a short name for the other handheld, 14 bytes at most", p->id);
	ck(p->short_name && *p->short_name && strlen(p->short_name) <= 14 && !strchr(p->short_name, '\t'), what);
	/* The canvas follows the panel's shape (src/canvas.h), so a shape is
	 * right when the canvas is made for it as it is, not held to its
	 * narrowest or widest */
	snprintf(what, sizeof what, "%s: a screen of a shape the canvas is made for (1:1 to 2:1)", p->id);
	ck(canvas_takes(p->screen.aspect_w, p->screen.aspect_h), what);
	snprintf(what, sizeof what, "%s: the panel's own pixels are its aspect", p->id);
	ck((p->screen.turn % 180 ? p->screen.panel_h * p->screen.aspect_h == p->screen.panel_w * p->screen.aspect_w
	                         : p->screen.panel_w * p->screen.aspect_h == p->screen.panel_h * p->screen.aspect_w),
	   what);
	snprintf(what, sizeof what, "%s: a panel and a turn of 0, 90, 180 or 270", p->id);
	ck(p->screen.panel_w > 0 && p->screen.panel_h > 0 && p->screen.turn % 90 == 0 &&
	   p->screen.turn >= 0 && p->screen.turn < 360, what);
	snprintf(what, sizeof what, "%s: the glass's size in millimetres", p->id);
	ck(p->screen.active_w_mm > 0 && p->screen.active_h_mm > 0, what);
	for (i = 0; i < p->n_buttons; i++) {
		const dev_button *b = &p->buttons[i];

		snprintf(what, sizeof what, "%s: button %d printed with something", p->id, i);
		ck(b->label && *b->label, what);
		snprintf(what, sizeof what, "%s: button %d a launcher button", p->id, i);
		ck(b->id >= 0 && b->id < IN_COUNT, what);
		for (j = i + 1; j < p->n_buttons; j++) {
			snprintf(what, sizeof what, "%s: button %d not listed twice", p->id, b->id);
			ck(p->buttons[j].id != b->id, what);
		}
	}
}

static bool label_is(const device_profile *p, in_button b, const char *label)
{
	const dev_button *k = dev_button_of(p, b);

	return k && !strcmp(k->label, label);
}

static void pixel2(void)
{
	const device_profile *p = &device_profile_pixel2;
	const dev_button *menu = dev_button_of(p, IN_MENU);

	ck(!strcmp(p->id, "pixel2") && !strcmp(p->userdata, "pixel2") &&
	   !strcmp(p->boot_label, "PX2BOOT"), "pixel2: its id, folder and boot label");
	ck(p->screen.panel_w == 480 && p->screen.panel_h == 640 && p->screen.turn == 270,
	   "pixel2: a 480x640 panel, turned a quarter (pixel2.c's -90)");
	ck(near(p->screen.active_w_mm, 48.8f) && near(p->screen.active_h_mm, 36.6f),
	   "pixel2: 48.8 x 36.6 mm of glass");
	ck(p->screen.still, "pixel2: a still of the panel can be saved");
	ck(p->chords.bright == DEV_BRIGHT_MENU_VOL && p->chords.menu_on_release &&
	   p->chords.lr2_taps && p->chords.home_chord && p->chords.battery_chord,
	   "pixel2: brightness on MENU+VOL, MENU on release, L2/R2 taps, Home, battery");
	ck(p->model == &td_model_pixel2 && !p->model_borrowed && !p->bluetooth && p->gpu_shaders && p->gpu_frames &&
	   p->speaker_mono && p->player2 && p->link_wifi && p->link_cable && p->usb_shared_port &&
	   p->wifi == DEV_WIFI_ADAPTER,
	   "pixel2: its own model, no Bluetooth, GPU shaders and frames, one speaker, Player 2, the Link Cable on "
	   "Wi-Fi and the USB cable, a shared port, adapter Wi-Fi");
	ck(!strcmp(p->short_name, "Pixel 2"), "pixel2: a Pixel 2 to the other handheld (\"Pixel 2 7F2A\")");
	ck(menu && !strcmp(menu->label, "MENU") && menu->cap == DEV_CAP_ROUND && menu->icon == DEV_ICON_DOTS,
	   "pixel2: MENU is the round key with three dots");
	ck(!dev_button_of(p, IN_BRIGHTUP) && !dev_button_of(p, IN_BRIGHTDN),
	   "pixel2: no brightness keys of its own");
	ck(label_is(p, IN_ACCEPT, "A") && label_is(p, IN_VOLUP, "VOL+") && label_is(p, IN_L2, "L2"),
	   "pixel2: A, VOL+ and L2 as printed");
	ck(p->batt_empty_mv == 3450,
	   "pixel2: its battery empty under 3.45 V under load, 50 mV over its 3.40 V design minimum (src/battempty.h)");
	ck(p->side_lights == LIGHTS_ALL, "pixel2: its four side lights show every part of LED Lights");
}

static void brick(void)
{
	const device_profile *p = &device_profile_brick;
	const dev_button *menu = dev_button_of(p, IN_MENU);

	ck(!strcmp(p->id, "brick") && !strcmp(p->userdata, "brick") &&
	   !strcmp(p->boot_label, "BRICKBOOT"), "brick: its id, folder and boot label");
	ck(p->screen.panel_w == 1024 && p->screen.panel_h == 768 && p->screen.turn == 0,
	   "brick: a 1024x768 panel, not turned");
	ck(near(p->screen.active_w_mm, 65.0f) && near(p->screen.active_h_mm, 48.8f),
	   "brick: 65.0 x 48.8 mm of glass");
	ck(p->chords.bright == DEV_BRIGHT_KEYS && !p->chords.menu_on_release &&
	   p->chords.lr2_taps && p->chords.home_chord && p->chords.battery_chord,
	   "brick: brightness on its own keys, Home, and L2+R2 the battery on its LEDs (plastron's gauge)");
	ck(p->model == &td_model_brick && !p->model_borrowed && p->bluetooth && p->gpu_shaders && p->gpu_frames &&
	   !p->speaker_mono && p->player2 && p->link_wifi && !p->link_cable && !p->usb_shared_port &&
	   p->wifi == DEV_WIFI_BUILTIN,
	   "brick: its own model, Bluetooth, GPU shaders and frames (from 1.1.0), two speakers, Player 2 and "
	   "the Link Cable over Wi-Fi (1.1.1), not on the USB cable, built-in Wi-Fi");
	ck(!strcmp(p->short_name, "Brick"), "brick: a Brick to the other handheld (\"Brick 0C11\")");
	ck(p->screen_colors, "brick: Screen Colors, on its display's own gamma table");
	ck(p->mute_switch, "brick: its side mute switch");
	ck(p->side_lights == LIGHTS_ALL, "brick: its LEDs, as four lights, show every part of LED Lights");
	{
		/* Its core options: some, and the Pixel 2's rumble, as its motor
		 * runs (src/device/brick_coreopts.c): both N64 cores' Rumble Pak
		 * and PrBoom's rumble */
		const dev_default *d = p->coreopts;
		bool any = false;
		int rumble = 0;

		for (; d && d->key; d++) {
			any = true;
			if ((strstr(d->key, "pak1") && !strcmp(d->value, "rumble")) ||
			    (strstr(d->key, "prboom-rumble") && !strcmp(d->value, "enabled")))
				rumble++;
		}
		ck(any && rumble == 3, "brick: its own core options, the N64's Rumble Pak and Doom's rumble in them");
	}
	ck(p->rumble, "brick: a motor games run (PH3, felt by two testers)");
	ck(menu && !strcmp(menu->label, "MENU") && menu->icon == DEV_ICON_NONE,
	   "brick: MENU is the word (no vendor mark as an icon)");
	ck(label_is(p, IN_BRIGHTDN, "F1") && label_is(p, IN_BRIGHTUP, "F2"),
	   "brick: F1 and F2 are the brightness keys");
	ck(p->batt_empty_mv == 3400,
	   "brick: its battery empty under 3.40 V under load, a careful guess until its cutoff is measured");
}

/* The Smart Pro: the Brick's board with a 16:9 panel, brightness on
 * MENU+VOL, its own drawing */
static void smartpro(void)
{
	const device_profile *p = &device_profile_smartpro;
	const dev_button *menu = dev_button_of(p, IN_MENU);

	ck(!strcmp(p->id, "smartpro") && !strcmp(p->userdata, "smartpro") &&
	   !strcmp(p->boot_label, "SMARTBOOT") && strlen(p->boot_label) <= 11,
	   "smartpro: its id, folder and boot label (a FAT label, 11 at most)");
	ck(p->screen.panel_w == 720 && p->screen.panel_h == 1280 && p->screen.turn % 180 == 90 &&
	   p->screen.aspect_w == 16 && p->screen.aspect_h == 9,
	   "smartpro: a 720x1280 panel, turned a quarter, 16:9");
	ck(near(p->screen.active_w_mm, 109.8f) && near(p->screen.active_h_mm, 61.8f),
	   "smartpro: 109.8 x 61.8 mm of glass");
	ck(p->chords.bright == DEV_BRIGHT_MENU_VOL && p->chords.menu_on_release &&
	   p->chords.lr2_taps && p->chords.home_chord && p->chords.battery_chord,
	   "smartpro: brightness on MENU+VOL, MENU on release, Home, L2+R2 the battery on its LEDs (plastron's gauge)");
	ck(p->model == &td_model_smartpro && !p->model_borrowed && p->bluetooth && p->gpu_shaders && p->gpu_frames &&
	   !p->speaker_mono && p->player2 && p->link_wifi && !p->link_cable && !p->usb_shared_port &&
	   p->wifi == DEV_WIFI_BUILTIN,
	   "smartpro: its own drawing, the Brick's board's answers, the GPU path, Player 2 and the Link Cable "
	   "over Wi-Fi as the Brick's");
	ck(!p->mute_switch, "smartpro: no mute switch (the Brick's side switch is not on it)");
	ck(dev_button_of(p, IN_SELECT)->icon == DEV_ICON_SQUARE && dev_button_of(p, IN_START)->icon == DEV_ICON_PLAY,
	   "smartpro: SELECT's square and START's triangle, as printed");
	ck(p->coreopts == device_profile_brick.coreopts && p->screen_colors && p->rumble,
	   "smartpro: the Brick's core options and Screen Colors, and its motor (PH3, felt by a tester)");
	ck(menu && !strcmp(menu->label, "MENU") && menu->icon == DEV_ICON_NONE,
	   "smartpro: MENU is the word (no vendor mark as an icon)");
	ck(!dev_button_of(p, IN_BRIGHTUP) && !dev_button_of(p, IN_BRIGHTDN),
	   "smartpro: no brightness keys of its own");
	ck(label_is(p, IN_ACCEPT, "A") && label_is(p, IN_VOLDN, "VOL-") && label_is(p, IN_R2, "R2") &&
	   label_is(p, IN_SELECT, "SELECT") && label_is(p, IN_START, "START"),
	   "smartpro: A, VOL-, R2, SELECT and START as printed");
	ck(p->side_lights == LIGHTS_ALL, "smartpro: its LEDs, as four lights, show every part of LED Lights");
	ck(p->batt_empty_mv == 3400, "smartpro: the Brick's 3.40 V, the same chip and cell, until measured");
}

/* The R36S: a start for volunteers (docs/devices/r36s.md), its facts from
 * ROCKNIX's device tree and photos of a real one */
static void r36s(void)
{
	const device_profile *p = &device_profile_r36s;
	const dev_button *menu = dev_button_of(p, IN_MENU);

	ck(!strcmp(p->id, "r36s") && !strcmp(p->userdata, "r36s") && !strcmp(p->boot_label, "R36SBOOT"),
	   "r36s: its id, folder and boot label");
	ck(p->screen.panel_w == 640 && p->screen.panel_h == 480 && p->screen.turn == 0,
	   "r36s: a 640x480 panel, not turned");
	ck(near(p->screen.active_w_mm, 70.0f) && near(p->screen.active_h_mm, 52.5f), "r36s: 3.5 in of glass at 4:3");
	ck(p->chords.bright == DEV_BRIGHT_MENU_VOL && p->chords.menu_on_release && !p->chords.lr2_taps &&
	   p->chords.home_chord && !p->chords.battery_chord,
	   "r36s: brightness on FN+VOL, FN on release, Home, one light that cannot flash four levels so L2/R2 plain keys");
	ck(p->side_lights == ((1u << LP_BAR) | (1u << LP_LOW) | (1u << LP_DONE) | (1u << LP_CHEER)),
	   "r36s: its one light, red or green, shows the charging, the low battery, files and covers and the "
	   "sparkle; not Battery Level's four steps or the volume's eight");
	ck(menu && !strcmp(menu->label, "FN") && menu->cap == DEV_CAP_ROUND && menu->icon == DEV_ICON_NONE,
	   "r36s: MENU is the round key printed FN");
	ck(!dev_button_of(p, IN_BRIGHTUP) && !dev_button_of(p, IN_BRIGHTDN), "r36s: no brightness keys of its own");
	ck(p->model == &td_model_r36s && !p->model_borrowed && !p->bluetooth && !p->rumble && p->speaker_mono &&
	   p->player2 && p->wifi == DEV_WIFI_ADAPTER, "r36s: its own model, no Bluetooth, no motor, one speaker, "
	   "Player 2 (the hotspot on an adapter, or a computer on the held port), Wi-Fi only on an adapter");
	{
		bool rumble = false, any = false;
		int i;

		for (i = 0; p->coreopts && p->coreopts[i].key; i++) {
			any = true;
			if (strstr(p->coreopts[i].key, "pak1") || strstr(p->coreopts[i].key, "rumble")) rumble = true;
		}
		ck(any && !rumble, "r36s: the Pixel 2's core options (the same chip and GPU), no rumble in them");
	}
	ck(p->batt_empty_mv == 0, "r36s: no voltage rule until its cutoff is measured");
	ck(!strcmp(dev_menu_word(p), "FN") && !strcmp(dev_menu_word(&device_profile_pixel2), "MENU") &&
	   !strcmp(dev_menu_word(&device_profile_brick), "MENU") && !strcmp(dev_menu_word(NULL), "MENU"),
	   "the MENU key's word: FN on the R36S, MENU on the others and with no profile");
}

/* The R36S Plus: the R36S's board with a 1:1 panel, which the R36S's image
 * carries (config/handhelds). Its profile is the R36S's but its names, its
 * screen and its 3D drawing (none yet: never the R36S's), so a change to the
 * R36S's board is the Plus's too, or this says where they part. */
static void r36splus(void)
{
	const device_profile *p = &device_profile_r36splus, *r = &device_profile_r36s;
	bool keys = p->n_buttons == r->n_buttons && p->input.n_keys == r->input.n_keys;
	int i;

	ck(!strcmp(p->id, "r36splus") && !strcmp(p->name, "R36S Plus") && !strcmp(p->short_name, "R36S Plus"),
	   "r36splus: its id and names");
	ck(p->screen.panel_w == 720 && p->screen.panel_h == 720 && p->screen.turn == 0 && p->screen.aspect_w == 1 &&
	   p->screen.aspect_h == 1 && near(p->screen.active_w_mm, 71.8f) && near(p->screen.active_h_mm, 71.8f) &&
	   p->screen.still,
	   "r36splus: a 720x720 panel, not turned, 4.0 in of glass at 1:1");
	ck(p->model == &td_model_r36splus && !p->model_borrowed && p->model->art == TD_ART_R36SPLUS,
	   "r36splus: its own 3D drawing (r36splus_model.c), not the R36S's");
	ck(!strcmp(p->kernel, r->kernel) &&
	   !strcmp(p->userdata, r->userdata) && !strcmp(p->boot_label, r->boot_label),
	   "r36splus: the R36S's kernel, card folder and boot label: the R36S's image");
	for (i = 0; keys && i < p->n_buttons; i++)
		keys = p->buttons[i].id == r->buttons[i].id && !strcmp(p->buttons[i].label, r->buttons[i].label) &&
		       p->buttons[i].cap == r->buttons[i].cap && p->buttons[i].icon == r->buttons[i].icon;
	for (i = 0; keys && i < p->input.n_keys; i++)
		keys = !memcmp(&p->input.keys[i], &r->input.keys[i], sizeof p->input.keys[i]);
	ck(keys && !memcmp(p->input.stick, r->input.stick, sizeof p->input.stick) &&
	   !memcmp(&p->chords, &r->chords, sizeof p->chords) && !strcmp(p->sdl_pad.guid, r->sdl_pad.guid) &&
	   !strcmp(p->sdl_pad.name, r->sdl_pad.name) && p->sdl_pad.dpad == r->sdl_pad.dpad &&
	   p->sdl_pad.a == r->sdl_pad.a,
	   "r36splus: the R36S's keys, sticks, chords and pad: the same pins");
	for (i = 0; p->thermal_zones[i] && r->thermal_zones[i]; i++)
		if (strcmp(p->thermal_zones[i], r->thermal_zones[i])) break;
	ck(!p->thermal_zones[i] && !r->thermal_zones[i] && p->coreopts == r->coreopts &&
	   p->bluetooth == r->bluetooth && p->gpu_shaders == r->gpu_shaders && p->gpu_frames == r->gpu_frames &&
	   p->speaker_mono == r->speaker_mono && p->boost_vol_cells == r->boost_vol_cells &&
	   p->mute_switch == r->mute_switch && p->rumble == r->rumble && p->stick_gains == r->stick_gains &&
	   p->player2 == r->player2 && p->link_wifi == r->link_wifi && p->link_cable == r->link_cable &&
	   p->usb_shared_port == r->usb_shared_port && p->no_charge_limit == r->no_charge_limit &&
	   p->screen_colors == r->screen_colors && p->side_lights == r->side_lights &&
	   p->batt_empty_mv == r->batt_empty_mv,
	   "r36splus: the R36S's chip, sound, power, light, USB and sensors: the same board");
	/* Its own: Wi-Fi inside (a Realtek chip on its board), where the R36S
	 * has none and takes an adapter */
	ck(p->wifi == DEV_WIFI_BUILTIN && r->wifi == DEV_WIFI_ADAPTER,
	   "r36splus: Wi-Fi inside (DEV_WIFI_BUILTIN), the R36S's from an adapter");
}

/* The BatleXP G350 (docs/devices/g350.md): RK3326, 640x480 landscape panel,
 * M (MENU) cap, PWM0 rumble, dual sticks, external charger IC (dc-charger)
 * with no charge limit, and single USB-C port in device mode */
static void g350(void)
{
	const device_profile *p = &device_profile_g350;
	const dev_button *menu = dev_button_of(p, IN_MENU);

	ck(!strcmp(p->id, "g350") && !strcmp(p->userdata, "g350") && !strcmp(p->boot_label, "G350BOOT"),
	   "g350: its id, folder and boot label");
	ck(p->screen.panel_w == 640 && p->screen.panel_h == 480 && p->screen.turn == 0,
	   "g350: a 640x480 panel, not turned");
	ck(near(p->screen.active_w_mm, 70.0f) && near(p->screen.active_h_mm, 52.5f), "g350: 3.5 in of glass at 4:3");
	ck(p->chords.bright == DEV_BRIGHT_MENU_VOL && p->chords.menu_on_release && !p->chords.lr2_taps &&
	   p->chords.home_chord && !p->chords.battery_chord && p->chords.stick_dpad,
	   "g350: brightness on M+VOL, M on release, Home, left stick as d-pad, L2/R2 plain keys");
	ck(p->side_lights == 0, "g350: no side LEDs, so MENU hides LED Lights");
	ck(menu && !strcmp(menu->label, "M") && menu->cap == DEV_CAP_ROUND && menu->icon == DEV_ICON_NONE,
	   "g350: MENU is the round key printed M");
	ck(!dev_button_of(p, IN_BRIGHTUP) && !dev_button_of(p, IN_BRIGHTDN), "g350: no brightness keys of its own");
	ck(p->model == &td_model_g350 && !p->model_borrowed && !p->bluetooth && p->rumble && p->speaker_mono &&
	   p->stick_gains && p->no_charge_limit && !p->player2 && !p->link_wifi && !p->link_cable &&
	   p->wifi == DEV_WIFI_NONE,
	   "g350: its own model, PWM0 rumble, stick gains, mono speaker, external charger IC (no charge limit), "
	   "no Bluetooth or Wi-Fi/host features in ROLE=device");
	{
		bool rumble = false, any = false;
		int i;

		for (i = 0; p->coreopts && p->coreopts[i].key; i++) {
			any = true;
			if (strstr(p->coreopts[i].key, "pak1") || strstr(p->coreopts[i].key, "rumble")) rumble = true;
		}
		ck(any && rumble, "g350: RK3326 core options with N64/PrBoom rumble enabled");
	}
	ck(p->batt_empty_mv == 0, "g350: no voltage rule until its cutoff is measured");
	ck(!strcmp(dev_menu_word(p), "M"), "g350: MENU key's word is M");
}

static void desktop(void)
{
	const device_profile *p = &device_profile_desktop, *b = &device_profile_brick;

	ck(!strcmp(p->id, "desktop") && !strcmp(p->userdata, "brick"),
	   "desktop: its id, and the Brick's folder the host has always used");
	{
		/* The Brick's chords but its LEDs': a host has no gauge, so its
		 * L2 and R2 stay plain keys and MENU has no LED Lights */
		dev_chords c = b->chords;

		c.lr2_taps = false;
		c.battery_chord = false;
		ck(!memcmp(&p->chords, &c, sizeof p->chords) && !p->chords.lr2_taps && !p->chords.battery_chord,
		   "desktop: the Brick's chords, but for the battery on its LEDs");
	}
	ck(p->model == &td_model_pixel2 && p->model_borrowed && p->bluetooth && p->gpu_shaders && p->gpu_frames &&
	   !p->speaker_mono && !p->player2 && !p->usb_shared_port && p->wifi == DEV_WIFI_BUILTIN,
	   "desktop: today's host answers (the Pixel 2's art, borrowed, shaders and GPU frames, the Brick's rest)");
	ck(p->batt_empty_mv == 0, "desktop: no empty voltage, the host's test level alone");
}

/* The constant questions the launcher asks the platform, answered from the
 * profile in force */
static void answers(void)
{
	char what[96];
	const device_profile *at;
	int i;

	/* every linked one: each handheld in config/handhelds, and the host */
	for (i = 0; (at = plat_profile_at(i)); i++) {
		const device_profile *p;

		ck(plat_profile_select(at->id), "a profile to answer from");
		p = plat_profile();
		snprintf(what, sizeof what, "%s: the platform answers from its profile", at->id);
		ck(plat_has_bluetooth() == p->bluetooth && plat_gpu_shaders() == p->gpu_shaders &&
		   plat_gpu_frames() == p->gpu_frames &&
		   plat_speaker_mono() == p->speaker_mono && plat_boost_vol_cells() == p->boost_vol_cells &&
		   plat_player2() == p->player2 &&
		   plat_link_wifi() == p->link_wifi && plat_link_cable() == p->link_cable &&
		   plat_has_mute_switch() == p->mute_switch &&
		   plat_brightness_on_volume() == (p->chords.bright == DEV_BRIGHT_MENU_VOL) &&
		   plat_battery_lights() == p->chords.battery_chord &&
		   plat_side_light_parts() == p->side_lights, what);
	}
	plat_profile_select("desktop");
}

/* The tutorial's handheld: each device's own beside its lessons, whatever
 * its chords; the desktop's borrowed one only with the Pixel 2's chords
 * (--fn-volume), not with the Brick's F1 and F2 it teaches */
static void tutorial(void)
{
	const device_profile *px = &device_profile_pixel2, *br = &device_profile_brick;
	const device_profile *dk = &device_profile_desktop;
	const dev_chords fn = dev_chords_fn_volume(dk->chords);

	ck(dev_tutorial_model(px, &px->chords) == &td_model_pixel2, "pixel2: the tutorial draws its model");
	ck(dev_tutorial_model(br, &br->chords) == &td_model_brick && dev_tutorial_model(br, &fn) == &td_model_brick,
	   "brick: the tutorial draws its own model, with its chords or the Pixel 2's");
	ck(!dev_tutorial_model(dk, &dk->chords), "desktop: none beside F1 and F2");
	ck(dev_tutorial_model(&device_profile_smartpro, &device_profile_smartpro.chords) == &td_model_smartpro,
	   "smartpro: the tutorial draws its own model, though its chords are the Pixel 2's");
	ck(dev_tutorial_model(dk, &fn) == &td_model_pixel2, "desktop: the Pixel 2's with --fn-volume");
}

/* Where a button is, for the design system: each model's places; none for
 * a key it has not */
static void places(void)
{
	const device_profile *px = &device_profile_pixel2, *br = &device_profile_brick;
	td_face f = TD_FACE_TOP;
	float x = 0.0f, z = 0.0f;

	ck(dev_button_place(px, IN_ACCEPT, &f, &x, &z) && f == TD_FACE_FRONT && x == 23.6f && z == -21.5f,
	   "pixel2: A on the front at (23.6, -21.5)");
	ck(dev_button_place(px, IN_MENU, &f, &x, &z) && f == TD_FACE_RIGHT && x == -1.54f && z == 17.13f,
	   "pixel2: MENU on the right side at (-1.54, 17.13)");
	ck(dev_button_place(px, IN_UP, &f, &x, &z) && f == TD_FACE_FRONT && x == -16.9f && z == -21.0f,
	   "pixel2: up is the d-pad's place");
	ck(dev_button_place(px, IN_L2, &f, &x, &z) && f == TD_FACE_TOP && x == -12.6f,
	   "pixel2: L2 on the top edge, left of the middle");
	f = TD_FACE_TOP; x = z = 7.0f;
	ck(!dev_button_place(px, IN_BRIGHTUP, &f, &x, &z) && f == TD_FACE_TOP && x == 7.0f && z == 7.0f,
	   "pixel2: no brightness key, and nothing set");
	ck(!dev_button_place(px, IN_NONE, &f, &x, &z) && !dev_button_place(px, IN_COUNT, &f, &x, &z),
	   "no place for no button");
	ck(dev_button_place(br, IN_ACCEPT, &f, &x, &z) && f == TD_FACE_FRONT && x == 27.3f && z == -17.15f,
	   "brick: A on the front at (27.3, -17.15)");
	ck(dev_button_place(br, IN_MENU, &f, &x, &z) && f == TD_FACE_FRONT && x == -10.5f && z == -46.45f,
	   "brick: MENU on the front, the bottom row's left");
	ck(dev_button_place(br, IN_BRIGHTUP, &f, &x, &z) && f == TD_FACE_FRONT && x == 5.0f,
	   "brick: brightness up is F2");
	ck(dev_button_place(br, IN_R1, &f, &x, &z) && f == TD_FACE_LEDGE && x == 27.85f,
	   "brick: R1 on the back ledge, right of the middle");
}

/* What the system has: the image's has line where it has one, whatever the
 * files say; the program's file on an image without one (none on the host) */
static void system_has(void)
{
	char dir[] = "/tmp/zyperos-sysfile-XXXXXX", path[64];
	FILE *f;

	if (!mkdtemp(dir)) { ck(0, "a scratch folder"); return; }
	snprintf(path, sizeof path, "%s/system", dir);
	setenv("ZYPEROS_SYSTEM_FILE", path, 1);
	if ((f = fopen(path, "w"))) {
		fputs("version 1.0.6\nupdate 1\ndevice pixel2\ntable mbr\npart-boot 1\nhas usbdrive hostapd\n", f);
		fclose(f);
	}
	ck(plat_system_has("usbdrive") && plat_system_has("hostapd"), "the image says usbdrive and hostapd: both");
	ck(!plat_system_has("teleporter") && !plat_system_has("") && !plat_system_has(NULL),
	   "and nothing it does not name");
	/* A usbdrive that holds a port that is a host by default after the
	 * launcher (File Transfer's Web Portal or Flash Drive, usb_xfer_ask): only where
	 * the image names it, never from usbdrive alone or from the files */
	ck(!plat_system_has("usbdrive-hold"), "an image whose usbdrive has another handheld's facts: a hold read");
	if ((f = fopen(path, "w"))) {
		fputs("version 1.1.1\nupdate 1\ndevice r36s\nhas usbdrive usbdrive-hold\n", f);
		fclose(f);
	}
	ck(plat_system_has("usbdrive") && plat_system_has("usbdrive-hold"), "usbdrive and its hold: not both read");
	if ((f = fopen(path, "w"))) { fputs("version 1.0.6\ndevice brick\nhas\n", f); fclose(f); }
	ck(!plat_system_has("usbdrive") && !plat_system_has("hostapd"), "an empty has line: none");
	if ((f = fopen(path, "w"))) { fputs("version 1.0.5\nupdate 1\ndevice pixel2\nhashes x\n", f); fclose(f); }
	ck(!plat_system_has("usbdrive"), "an image from before the line: the files, none here");
	ck(!plat_system_has("usbdrive-hold"), "an image from before the line: a hold read");
	unlink(path);
	ck(!plat_system_has("usbdrive"), "no system file: the files, none here");
	unsetenv("ZYPEROS_SYSTEM_FILE");
	rmdir(dir);
}

/* Whether `z` is the two zone types `a` and `b`, in that order, and no more */
static bool zones_are(const char *const *z, const char *a, const char *b)
{
	return z && z[0] && !strcmp(z[0], a) && z[1] && !strcmp(z[1], b) && !z[2];
}

/* One thermal zone under `root`, as the kernel shows it: its folder, its
 * type and, unless NULL, its temperature in mC. Each path made is kept in
 * `made`, so the scratch folder goes again in the reverse order. */
static char made[48][128];
static int nmade;

static void made_dir(const char *path)
{
	if (nmade < (int)(sizeof made / sizeof made[0]) && mkdir(path, 0700) == 0)
		snprintf(made[nmade++], sizeof made[0], "%s", path);
}

static void made_file(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (!f) return;
	fputs(text, f);
	fclose(f);
	if (nmade < (int)(sizeof made / sizeof made[0]))
		snprintf(made[nmade++], sizeof made[0], "%s", path);
}

static void zone(const char *root, int i, const char *type, const char *temp)
{
	char path[128];

	snprintf(path, sizeof path, "%s/sys", root);
	made_dir(path);
	snprintf(path, sizeof path, "%s/sys/class", root);
	made_dir(path);
	snprintf(path, sizeof path, "%s/sys/class/thermal", root);
	made_dir(path);
	snprintf(path, sizeof path, "%s/sys/class/thermal/thermal_zone%d", root, i);
	made_dir(path);
	snprintf(path, sizeof path, "%s/sys/class/thermal/thermal_zone%d/type", root, i);
	made_file(path, type);
	if (!temp) return;
	snprintf(path, sizeof path, "%s/sys/class/thermal/thermal_zone%d/temp", root, i);
	made_file(path, temp);
}

/* The chip's temperature (src/thermal.h): the zones a profile names, found by
 * their type wherever the kernel numbered them, the hottest of them in whole
 * degrees; a zone of another type, or with no reading, left out; -1 for none */
static void thermal(void)
{
	static const char *const battery[] = { "battery", NULL };
	static const char *const unknown[] = { "tsadc", "cpu-thermal", NULL };
	static const char *const none[] = { NULL };
	const char *const *px = device_profile_pixel2.thermal_zones;
	const char *const *br = device_profile_brick.thermal_zones;
	char root[] = "/tmp/zyperos-thermal-XXXXXX", other[] = "/tmp/zyperos-thermal-XXXXXX";

	ck(zones_are(px, "soc-thermal", "gpu-thermal"),
	   "pixel2: its chip's zones, px30.dtsi's soc-thermal and gpu-thermal");
	ck(zones_are(br, "cpu_thermal_zone", "gpu_thermal_zone"),
	   "brick: its chip's zones, its device tree's cpu_thermal_zone and gpu_thermal_zone");
	ck(!device_profile_desktop.thermal_zones, "desktop: no zones, the computer's chip is not watched");
	if (!mkdtemp(root) || !mkdtemp(other)) { ck(0, "two scratch folders"); return; }

	/* Both devices' zones on one sysfs, numbered with a gap, a hotter zone
	 * of a type neither names among them */
	zone(root, 0, "soc-thermal\n", "61500\n");
	zone(root, 1, "gpu-thermal\n", "72900\n");
	zone(root, 2, "battery\n", "99000\n");
	zone(root, 4, "cpu_thermal_zone\n", "48000\n");
	zone(root, 5, "gpu_thermal_zone\n", "51999\n");
	zone(root, 6, "ddr_thermal_zone\n", "90000\n");
	ck(thermal_max_c(px, root) == 72, "pixel2: the hotter of its two zones, in whole degrees");
	ck(thermal_max_c(br, root) == 51, "brick: the hotter of its two, past a gap in the numbers, not the DDR's");
	ck(thermal_max_c(battery, root) == 99, "a zone by its type alone");
	ck(thermal_max_c(unknown, root) == -1, "types no zone has: -1");
	ck(thermal_max_c(none, root) == -1 && thermal_max_c(NULL, root) == -1, "no types: -1");

	/* A zone with no temperature, and one under 0 C, are no reading */
	zone(other, 0, "soc-thermal\n", NULL);
	zone(other, 1, "gpu-thermal\n", "40000\n");
	zone(other, 2, "cpu_thermal_zone\n", "-5000\n");
	ck(thermal_max_c(px, other) == 40, "pixel2: a zone with no reading left out");
	ck(thermal_max_c(br, other) == -1, "brick: one zone under 0 C and the other not there: -1");

	while (nmade > 0) remove(made[--nmade]);
	rmdir(other);
	rmdir(root);
	ck(thermal_max_c(px, root) == -1, "no thermal zones at all: -1");
}

/* Each device's build and card (src/device/build.h): its own id, the
 * shared aarch64 baseline, its Diatom port, its partitions and helpers */
/* The pad as SDL knows it, for your PICO-8's mapping line (src/p8pad.h):
 * each named one a GUID of 32 hex digits whose bus is the pad's and whose
 * second word is the name's checksum, and the d-pad after A to START (and
 * after MENU and the front keys, as SDL counts the Brick's pad); none where
 * the handheld plays no PICO-8 of the player's */
static bool hex_of(const char *s, size_t n)
{
	size_t i;

	if (!s || strlen(s) != n) return false;
	for (i = 0; i < n; i++)
		if (!strchr("0123456789abcdef", s[i])) return false;
	return true;
}

/* SDL's CRC-16 of a pad's name (its SDL_crc16: CRC-16/ARC), as its GUID
 * and a mapping line's crc: field carry it */
static unsigned sdl_crc16(const char *s)
{
	unsigned crc = 0;
	int k;

	for (; *s; s++) {
		crc ^= (unsigned char)*s;
		for (k = 0; k < 8; k++) crc = crc & 1 ? (crc >> 1) ^ 0xA001u : crc >> 1;
	}
	return crc & 0xFFFFu;
}

/* SDL's number for `code` on the pad of `in`: SDL counts a joystick's keys
 * from BTN_JOYSTICK up, in the order of their codes; the volume keys and
 * POWER, under it, are other input devices. -1 for a code the table lacks */
static int sdl_button_of(const dev_input *in, int code)
{
	int i, n = 0, has = 0;

	for (i = 0; i < in->n_keys; i++) {
		if (in->keys[i].code < 0x120) continue;
		if (in->keys[i].code < code) n++;
		if (in->keys[i].code == code) has = 1;
	}
	return has ? n : -1;
}

static void sdl_pads(void)
{
	const dev_sdl_pad *px = &device_profile_pixel2.sdl_pad, *br = &device_profile_brick.sdl_pad,
	                  *sp = &device_profile_smartpro.sdl_pad, *r3 = &device_profile_r36s.sdl_pad,
	                  *g3 = &device_profile_g350.sdl_pad;
	const device_profile *each[] = { &device_profile_pixel2, &device_profile_brick, &device_profile_smartpro,
	                                 &device_profile_r36s, &device_profile_g350 };
	size_t i;

	for (i = 0; i < sizeof each / sizeof each[0]; i++) {
		const dev_sdl_pad *p = &each[i]->sdl_pad;
		const dev_input *in = &each[i]->input;
		char what[160], crc[8];

		snprintf(what, sizeof what, "%s: its pad's GUID, 32 hex digits, its second word the name's checksum",
		         each[i]->id);
		ck(hex_of(p->guid, 32) && hex_of(p->crc, 4) && p->name && *p->name &&
		   !strncmp(p->guid + 4, p->crc + 2, 2) && !strncmp(p->guid + 6, p->crc, 2), what);
		snprintf(crc, sizeof crc, "%04x", p->name ? sdl_crc16(p->name) : 0u);
		snprintf(what, sizeof what, "%s: its checksum is SDL's CRC-16 of the name", each[i]->id);
		ck(p->crc && !strcmp(p->crc, crc), what);
		/* Where SDL puts the d-pad and the A cap, by the table's own codes */
		snprintf(what, sizeof what, "%s: its d-pad from b%d and its A cap b%d, as SDL counts its codes",
		         each[i]->id, p->dpad, p->a);
		ck(p->dpad == sdl_button_of(in, 0x220) && (p->a == 0 || p->a == 1) &&
		   p->a == sdl_button_of(in, dev_code_of(in, IN_ACCEPT)) &&
		   1 - p->a == sdl_button_of(in, dev_code_of(in, IN_BACK)), what);
	}
	ck(!strcmp(px->name, "gkd_pixel2_joypad") && px->dpad == 10 && !strncmp(px->guid, "1900", 4),
	   "pixel2: gkd_pixel2_joypad on the host bus, its d-pad from b10");
	ck(!strcmp(br->name, "Brick Gamepad") && br->dpad == 13 && !strncmp(br->guid, "1900", 4) &&
	   !strncmp(br->guid + 8, "427269636b2047616d6570", 22),
	   "brick: Brick Gamepad on the host bus, named in its GUID (no vendor), its d-pad from b13");
	ck(!strcmp(sp->name, "Smart Pro Gamepad") && sp->dpad == 11 && !strncmp(sp->guid, "0600", 4) &&
	   !strncmp(sp->guid + 8, "536d6172742050726f2047", 22),
	   "smartpro: sppad's Smart Pro Gamepad on the virtual bus, named in its GUID (no vendor), its d-pad from b11");
	ck(!strcmp(r3->name, "r36s_Gamepad") && r3->dpad == 13 && r3->a == 1 && !strncmp(r3->guid, "1900", 4) &&
	   !strncmp(r3->guid + 8, "0100000088110000880100", 22),
	   "r36s: r36s_Gamepad on the host bus, its tree's vendor 1, product 0x1188 and version 0x188, "
	   "its A cap b1 and its d-pad from b13");
	ck(!strcmp(g3->name, "retrogame_joypad") && g3->dpad == 13 && g3->a == 1 && !strncmp(g3->guid, "1900", 4) &&
	   !strncmp(g3->guid + 8, "4b48000001110000000100", 22),
	   "g350: retrogame_joypad on the host bus, vendor 0x484b, product 0x1101 and version 0x0100, "
	   "its A cap b1 and its d-pad from b13");
}

/* A panel's landscape size, "WxH", after what `want` holds, a space between */
static void demo_panel(char *want, size_t n, const device_profile *p)
{
	const bool side = p->screen.turn == 90 || p->screen.turn == 270;
	const size_t at = strlen(want);

	snprintf(want + at, n - at, "%s%dx%d", at ? " " : "", side ? p->screen.panel_h : p->screen.panel_w,
	         side ? p->screen.panel_w : p->screen.panel_h);
}

static void builds(void)
{
	const dev_build *px = &device_build_pixel2, *br = &device_build_brick;

	ck(!strcmp(px->id, device_profile_pixel2.id) && !strcmp(br->id, device_profile_brick.id),
	   "each build is its profile's device");
	ck(!strcmp(px->arch, "aarch64") && !strcmp(px->mcpu, "cortex-a53") && !strcmp(px->cpu, "cortex-a35"),
	   "pixel2: aarch64, built for the A53 baseline, an A35 inside");
	ck(!strcmp(br->arch, "aarch64") && !strcmp(br->mcpu, "cortex-a53") && !strcmp(br->cpu, "cortex-a53"),
	   "brick: aarch64, the same baseline, an A53 inside");
	ck(!strcmp(px->diatom_port, "pixel2") && !strcmp(br->diatom_port, "brick"), "each its own Diatom port");
	ck(!strcmp(px->table, "mbr") && px->part_boot == 1 && px->part_root_a == 2 && px->part_root_b == 4 &&
	   px->part_games == 3, "pixel2: MBR, boot 1, roots 2 and 4, games 3");
	ck(!strcmp(br->table, "gpt") && br->part_boot == 1 && br->part_root_a == 2 && br->part_root_b == 4 &&
	   br->part_games == 5, "brick: GPT, boot 1, roots 2 and 4 (the Pixel 2's numbers), state 3, games 5");
	ck(px->helpers == (DEV_HELPER_PORTKEYS | DEV_HELPER_ZYHOME | DEV_HELPER_UPDATE | DEV_HELPER_P2D |
	                   DEV_HELPER_PORTS | DEV_HELPER_P8FX),
	   "pixel2: portkeys, zyhome, System Update, Player 2, ports, your PICO-8's shader library");
	ck(br->helpers == (DEV_HELPER_PORTKEYS | DEV_HELPER_ZYHOME | DEV_HELPER_UPDATE | DEV_HELPER_BTPLAYER | DEV_HELPER_BTALSA |
	                   DEV_HELPER_P2D | DEV_HELPER_PORTS | DEV_HELPER_P8FX),
	   "brick: portkeys, zyhome, System Update, btplayer, Bluetooth sound, Player 2, ports, your PICO-8's shader library");
	/* Home is MENU+START where zyhome runs, and only there: the profile's
	 * chord and the build's helper say the same on every handheld */
	{
		const struct { const device_profile *p; const dev_build *b; } dev[] = {
			{ &device_profile_pixel2, &device_build_pixel2 }, { &device_profile_brick, &device_build_brick },
			{ &device_profile_smartpro, &device_build_smartpro }, { &device_profile_r36s, &device_build_r36s },
			{ &device_profile_g350, &device_build_g350 },
		};
		int i, same = 0;

		for (i = 0; i < (int)(sizeof dev / sizeof dev[0]); i++)
			same += dev[i].p->chords.home_chord == ((dev[i].b->helpers & DEV_HELPER_ZYHOME) != 0);
		ck(same == (int)(sizeof dev / sizeof dev[0]), "every handheld: Home's chord where its payload has zyhome");
	}
	ck(!strcmp(px->backend, "pixel2") && !strcmp(br->backend, "brick"), "pixel2 and brick: each its own platform layer");

	/* The Smart Pro: the Brick's chip, platform layer, Diatom port and card
	 * layout, and sppad for its serial halves */
	const dev_build *sp = &device_build_smartpro;
	ck(!strcmp(sp->id, device_profile_smartpro.id), "smartpro: the build is its profile's device");
	ck(!strcmp(sp->arch, "aarch64") && !strcmp(sp->mcpu, "cortex-a53") && !strcmp(sp->cpu, "cortex-a53"),
	   "smartpro: aarch64, the A53 baseline, an A53 inside");
	ck(!strcmp(sp->backend, "brick") && !strcmp(sp->diatom_port, "brick"),
	   "smartpro: the Brick's platform layer and Diatom port");
	ck(!strcmp(sp->table, "gpt") && sp->part_boot == 1 && sp->part_root_a == 2 && sp->part_root_b == 4 &&
	   sp->part_games == 5, "smartpro: the Brick's card layout");
	ck(sp->helpers == (DEV_HELPER_PORTKEYS | DEV_HELPER_ZYHOME | DEV_HELPER_UPDATE | DEV_HELPER_BTPLAYER |
	                   DEV_HELPER_BTALSA | DEV_HELPER_SPPAD | DEV_HELPER_P2D | DEV_HELPER_PORTS | DEV_HELPER_P8FX),
	   "smartpro: the Brick's helpers (ports, PICO-8's library, Home, portkeys, Player 2's p2d), and sppad");

	/* A device's card folder is its id: mk/cross.mk names the build's
	 * .userdata folder by it (ZYPEROS_DEVICE_ID) for a platform layer two
	 * devices share */
	ck(!strcmp(device_profile_pixel2.userdata, px->id) && !strcmp(device_profile_brick.userdata, br->id) &&
	   !strcmp(device_profile_smartpro.userdata, sp->id) && !strcmp(device_profile_r36s.userdata, "r36s") &&
	   !strcmp(device_profile_g350.userdata, "g350"),
	   "each device's .userdata folder is its id");
	{
		const dev_build *r = &device_build_r36s;

		ck(!strcmp(r->id, device_profile_r36s.id) && !strcmp(r->arch, "aarch64") &&
		   !strcmp(r->mcpu, "cortex-a53") && !strcmp(r->cpu, "cortex-a35") && !strcmp(r->backend, "r36s") &&
		   !strcmp(r->diatom_port, "r36s"),
		   "r36s: the Pixel 2's chip and baseline, its own platform layer and Diatom port");
		ck(!strcmp(r->table, px->table) && r->part_boot == px->part_boot && r->part_root_a == px->part_root_a &&
		   r->part_root_b == px->part_root_b && r->part_games == px->part_games, "r36s: the Pixel 2's card");
		ck(r->helpers == px->helpers,
		   "r36s: the Pixel 2's helpers: portkeys, zyhome, System Update, Player 2, ports, your PICO-8's "
		   "shader library");
	}
	{
		const dev_build *g = &device_build_g350;

		ck(!strcmp(g->id, device_profile_g350.id) && !strcmp(g->arch, "aarch64") &&
		   !strcmp(g->mcpu, "cortex-a53") && !strcmp(g->cpu, "cortex-a35") && !strcmp(g->backend, "g350") &&
		   !strcmp(g->diatom_port, "g350"),
		   "g350: the Pixel 2's chip and baseline, its own platform layer and Diatom port");
		ck(!strcmp(g->table, px->table) && g->part_boot == px->part_boot && g->part_root_a == px->part_root_a &&
		   g->part_root_b == px->part_root_b && g->part_games == px->part_games, "g350: the Pixel 2's card");
		ck(g->helpers == px->helpers,
		   "g350: the Pixel 2's helpers: portkeys, zyhome, System Update, Player 2, ports, your PICO-8's "
		   "shader library");
	}
	/* The Shader list's pictures each payload carries: the panel's
	 * landscape size, which the launcher reads them by (the Pixel 2 and
	 * the Smart Pro turned, the R36S and the G350 as they scan), then each panel of the
	 * handhelds its image carries (src/device/handhelds.h's ZY_CARRIED_BY:
	 * the R36S Plus's 720x720 on the R36S's); the 1024x768 ones where none
	 * is said, the Brick's */
	(void)br;
#define DEMO_PANEL(id) demo_panel(want, sizeof want, &device_profile_##id);
#define DEMO_ROW(id) { \
		char want[64] = "", what[160]; \
		DEMO_PANEL(id) ZY_CARRIED_BY_##id(DEMO_PANEL) \
		snprintf(what, sizeof what, "%s: the Shader list's pictures for its image's panels, %s", #id, want); \
		ck(device_build_##id.shaderdemo ? !strcmp(device_build_##id.shaderdemo, want) : \
		   !strcmp(want, "1024x768"), what); \
	}
	ZY_IMAGES(DEMO_ROW)
#undef DEMO_ROW
#undef DEMO_PANEL
}

/* A button as `p` prints it (src/ds/button.h): its glyph's shape, mark and
 * word */
static bool key_is(const device_profile *p, const char *name, ds_key_shape shape, ds_key_mark mark,
                   const char *text)
{
	ds_key k;

	ds_keys_set(p ? p->buttons : NULL, p ? p->n_buttons : 0);
	k = ds_key_of(name);
	ds_keys_set(NULL, 0);
	return k.shape == shape && k.mark == mark && !strcmp(k.text, text);
}

/* The buttons' look: the Pixel 2's as its keys are printed, the host's as
 * the Pixel 2's (its shots always showed them), the Brick's own */
static void menu_look(void)
{
	const device_profile *px = &device_profile_pixel2, *br = &device_profile_brick,
	                     *dt = &device_profile_desktop;

	ck(key_is(px, "MENU", DS_KEY_FACE, DS_KEY_MARK_DOTS, "MENU"), "pixel2: MENU is its three-dot key");
	ck(key_is(px, "SELECT", DS_KEY_FACE, DS_KEY_MARK_NONE, "SE") &&
	   key_is(px, "START", DS_KEY_FACE, DS_KEY_MARK_NONE, "ST"),
	   "pixel2: SELECT and START are round keys printed SE and ST (tools/build-pixel2-model.py)");
	ck(key_is(px, "A", DS_KEY_FACE, DS_KEY_MARK_NONE, "A") && key_is(px, "L1", DS_KEY_PILL, DS_KEY_MARK_NONE, "L1"),
	   "pixel2: A is a face, L1 a pill");
	ck(key_is(dt, "MENU", DS_KEY_FACE, DS_KEY_MARK_DOTS, "MENU") &&
	   key_is(dt, "SELECT", DS_KEY_FACE, DS_KEY_MARK_NONE, "SE") &&
	   key_is(dt, "START", DS_KEY_FACE, DS_KEY_MARK_NONE, "ST"),
	   "desktop: the Pixel 2's MENU, SELECT and START");
	ck(key_is(dt, "F1", DS_KEY_PILL, DS_KEY_MARK_NONE, "F1"), "desktop: the Brick's F1, a pill");
	ck(key_is(br, "MENU", DS_KEY_PILL, DS_KEY_MARK_NONE, "MENU"), "brick: MENU is the word on its key");
	ck(key_is(br, "SELECT", DS_KEY_FACE, DS_KEY_MARK_SQUARE, "SELECT"), "brick: SELECT is round, a square on it");
	ck(key_is(br, "START", DS_KEY_FACE, DS_KEY_MARK_PLAY, "START"), "brick: START is round, a play triangle on it");
	ck(key_is(br, "POWER", DS_KEY_PILL, DS_KEY_MARK_NONE, "POWER"), "brick: POWER's word in a pill");
	ck(key_is(br, "F2", DS_KEY_PILL, DS_KEY_MARK_NONE, "F2"), "brick: F2 a pill");
	ck(key_is(&device_profile_smartpro, "MENU", DS_KEY_PILL, DS_KEY_MARK_NONE, "MENU") &&
	   key_is(&device_profile_smartpro, "SELECT", DS_KEY_FACE, DS_KEY_MARK_SQUARE, "SELECT") &&
	   key_is(&device_profile_smartpro, "START", DS_KEY_FACE, DS_KEY_MARK_PLAY, "START") &&
	   key_is(&device_profile_smartpro, "A", DS_KEY_FACE, DS_KEY_MARK_NONE, "A"),
	   "smartpro: MENU its word in a pill, SELECT's square and START's triangle as the Brick's, A a face");
	ck(key_is(NULL, "MENU", DS_KEY_FACE, DS_KEY_MARK_DOTS, "MENU") &&
	   key_is(NULL, "SELECT", DS_KEY_PILL, DS_KEY_MARK_NONE, "SELECT") &&
	   key_is(NULL, "Y", DS_KEY_FACE, DS_KEY_MARK_NONE, "Y"), "no table: the glyphs the launcher always drew");
	ck(key_is(br, "< >", DS_KEY_DPAD_LR, DS_KEY_MARK_NONE, "< >") &&
	   key_is(px, "^ v", DS_KEY_DPAD_UD, DS_KEY_MARK_NONE, "^ v"), "the d-pad's hints are the d-pad");
	ck(key_is(br, "PIN", DS_KEY_PILL, DS_KEY_MARK_NONE, "PIN"), "a name no button has: a pill with its word");
	{
		/* A stick's cap, for the handhelds that have them (the Smart Pro's
		 * and the Brick Pro's L3 and R3), and a round key with a word */
		static const dev_button sticks[] = {
			{ IN_L1, "L3", DEV_CAP_STICK, DEV_ICON_NONE, 0 },
			{ IN_R1, "R3", DEV_CAP_ROUND, DEV_ICON_STICK, 0 },
			{ IN_START, "HOME", DEV_CAP_ROUND, DEV_ICON_NONE, 0 },
		};
		ds_key k;

		ds_keys_set(sticks, 3);
		k = ds_key_of("L1");
		ck(k.shape == DS_KEY_STICK && !strcmp(k.text, "L3"), "a stick's cap is the stick, its word on it");
		k = ds_key_of("R1");
		ck(k.shape == DS_KEY_STICK && !strcmp(k.text, "R3"), "a stick mark makes the stick too");
		k = ds_key_of("START");
		ck(k.shape == DS_KEY_PILL && !strcmp(k.text, "HOME"), "a round key with a word is a pill");
		ds_keys_set(NULL, 0);
	}
	ck(ds_key_id("F1") == IN_BRIGHTDN && ds_key_id("F2") == IN_BRIGHTUP && ds_key_id("PIN") == IN_NONE,
	   "the ids' names");
	/* A chord by what it does: each handheld's own buttons */
	ck(!strcmp(dev_role_keys(&device_profile_pixel2.chords, DEV_ROLE_BRIGHTNESS), "MENU+VOL") &&
	   !strcmp(dev_role_keys(&device_profile_brick.chords, DEV_ROLE_BRIGHTNESS), "F1/F2") &&
	   !strcmp(dev_role_keys(&device_profile_desktop.chords, DEV_ROLE_BRIGHTNESS), "F1/F2") &&
	   !strcmp(dev_role_keys(&device_profile_smartpro.chords, DEV_ROLE_BRIGHTNESS), "MENU+VOL"),
	   "brightness: MENU+VOL on the Pixel 2 and the Smart Pro, F1/F2 on the Brick and the host");
	ck(!strcmp(dev_role_keys(&device_profile_smartpro.chords, DEV_ROLE_HOME), "MENU+START"),
	   "smartpro: Home on MENU+START (zyhome in its payload)");
	ck(!strcmp(dev_role_keys(&device_profile_pixel2.chords, DEV_ROLE_HOME), "MENU+START") &&
	   !strcmp(dev_role_keys(&device_profile_brick.chords, DEV_ROLE_HOME), "MENU+START"),
	   "home: MENU+START on the Pixel 2 and the Brick");
	ck(!strcmp(dev_role_keys(&device_profile_pixel2.chords, DEV_ROLE_BATTERY), "L2+R2") &&
	   !strcmp(dev_role_keys(&device_profile_brick.chords, DEV_ROLE_BATTERY), "L2+R2") &&
	   !strcmp(dev_role_keys(&device_profile_smartpro.chords, DEV_ROLE_BATTERY), "L2+R2") &&
	   !dev_role_keys(&device_profile_desktop.chords, DEV_ROLE_BATTERY), "battery: L2+R2 where it has lights");
	ck(!dev_role_keys(NULL, DEV_ROLE_BRIGHTNESS), "no chords: no buttons");
	/* About's kernel thanks: ROCKNIX's on the Pixel 2 and on the host's shots,
	 * Allwinner's on the Brick, each named by its short name */
	ck(!strcmp(device_profile_pixel2.kernel, "ROCKNIX"), "pixel2: ROCKNIX's kernel");
	ck(!strcmp(device_profile_desktop.kernel, "ROCKNIX"), "desktop: the Pixel 2's kernel thanks");
	ck(!strcmp(device_profile_brick.kernel, "Allwinner"), "brick: Allwinner's kernel");
	ck(!strcmp(device_profile_smartpro.kernel, "Allwinner"), "smartpro: Allwinner's kernel");
	ck(!strcmp(device_profile_g350.kernel, "ROCKNIX") && !strcmp(device_profile_g350.short_name, "G350"),
	   "g350: ROCKNIX's kernel, \"The G350 kernel\"");
}

static void choosing(void)
{
	ck(plat_profile() == &device_profile_desktop, "the host starts as desktop");
	ck(plat_profile_select("pixel2") && plat_profile() == &device_profile_pixel2,
	   "--device pixel2 takes the Pixel 2's profile");
	ck(!plat_profile_select("gameboy") && plat_profile() == &device_profile_pixel2,
	   "an unknown id is refused and changes nothing");
	ck(plat_profile_select("brick") && plat_profile() == &device_profile_brick,
	   "--device brick takes the Brick's");
	ck(plat_profile_select("smartpro") && plat_profile() == &device_profile_smartpro,
	   "--device smartpro takes the Smart Pro's");
	ck(plat_profile_select("desktop") && plat_profile() == &device_profile_desktop, "and back");
	ck(!dev_button_of(plat_profile(), IN_NONE), "no button for IN_NONE");
	ck(!plat_system_has("teleporter") && !plat_system_has(NULL),
	   "a part the system cannot have is never had");
	{
		/* config/handhelds' ids in its order (src/device/handhelds.h), then
		 * the host's */
#define ZY_ID(id) #id ", "
		static const char want[] = ZY_HANDHELDS(ZY_ID) "desktop";
#undef ZY_ID
		char ids[sizeof want + 16];

		plat_profile_ids(ids, sizeof ids);
		ck(!strcmp(ids, want), "the linked ids, for --device's error");
		plat_profile_ids(ids, 9);
		ck(!strcmp(ids, "pixel2, "), "and cut to the room there is");
	}
}

/* The canvas (src/canvas.h): at least 1024 x 768, the panel's shape on the
 * 8-unit grid; a 4:3 handheld's is the 1024 x 768 every screen was made in */
static void canvas(void)
{
	static const struct { int aw, ah, w, h; } shapes[] = {
		{ 4, 3, 1024, 768 }, { 16, 9, 1368, 768 }, { 3, 2, 1152, 768 }, { 1, 1, 1024, 1024 },
		{ 5, 3, 1280, 768 }, { 16, 10, 1232, 768 }, { 5, 4, 1024, 816 }, { 0, 0, 1024, 768 },
		{ 4, 0, 1024, 768 }, { 1, 4, 1024, CANVAS_H_MAX }, { 4, 1, CANVAS_W_MAX, 768 },
	};
	size_t i;
	char what[96];

	for (i = 0; i < sizeof shapes / sizeof shapes[0]; i++) {
		device_profile p = { 0 };

		p.screen.aspect_w = shapes[i].aw;
		p.screen.aspect_h = shapes[i].ah;
		canvas_init(&p);
		snprintf(what, sizeof what, "canvas: %d:%d is %dx%d units (got %dx%d)", shapes[i].aw, shapes[i].ah,
		         shapes[i].w, shapes[i].h, canvas_w, canvas_h);
		ck(canvas_w == shapes[i].w && canvas_h == shapes[i].h && canvas_w % 8 == 0 && canvas_h % 8 == 0 &&
		   canvas_w_for(shapes[i].aw, shapes[i].ah) == canvas_w, what);
	}
	/* The shapes a profile may have: what the canvas is made for, no more */
	{
		static const struct { int aw, ah; bool ok; } takes[] = {
			{ 4, 3, true }, { 16, 9, true }, { 3, 2, true }, { 1, 1, true }, { 2, 1, true },
			{ 16, 10, true }, { 5, 3, true }, { 5, 4, true }, { 21, 9, false }, { 3, 4, false }, { 0, 0, false },
			{ 4, 0, false },
		};

		for (i = 0; i < sizeof takes / sizeof takes[0]; i++) {
			snprintf(what, sizeof what, "canvas: a %d:%d panel is %s", takes[i].aw, takes[i].ah,
			         takes[i].ok ? "one it is made for" : "not one it is made for");
			ck(canvas_takes(takes[i].aw, takes[i].ah) == takes[i].ok, what);
		}
	}
	canvas_init(&device_profile_pixel2);
	ck(canvas_w == 1024 && canvas_h == 768 && !canvas_wide() && canvas_col_x() == 0 && canvas_row_y() == 0,
	   "canvas: the Pixel 2's is 1024 x 768, as it was");
	canvas_init(&device_profile_brick);
	ck(canvas_w == 1024 && canvas_h == 768 && !canvas_wide(), "canvas: the Brick's is 1024 x 768, as it was");
	canvas_init(&device_profile_r36s);
	ck(canvas_w == 1024 && canvas_h == 768, "canvas: the R36S's is 1024 x 768, as it was");
	canvas_init(&device_profile_desktop);
	ck(canvas_w == 1024 && canvas_h == 768, "canvas: the host's desktop is 1024 x 768");
	canvas_init(&device_profile_smartpro);
	ck(canvas_w == 1368 && canvas_h == 768 && canvas_wide() && canvas_col_x() == 172 && canvas_row_y() == 0,
	   "canvas: the Smart Pro's is 1368 x 768, its 4:3 block at 172, 0");
	canvas_init(&device_profile_r36splus);
	ck(canvas_w == 1024 && canvas_h == 1024 && !canvas_wide() && canvas_col_x() == 0 && canvas_row_y() == 128,
	   "canvas: the R36S Plus's is 1024 x 1024, its 4:3 block at 0, 128");
	canvas_init(NULL);
	ck(canvas_w == 1024 && canvas_h == 768, "canvas: no profile is 4:3");
}

int main(void)
{
	{
		/* every linked profile whole: each handheld in config/handhelds,
		 * and the host's */
		const device_profile *at;
		int i, n = 0;

		for (i = 0; (at = plat_profile_at(i)); i++, n++) whole(at);
#define ZY_COUNT(id) + 1
		ck(n == 0 ZY_HANDHELDS(ZY_COUNT) + 1, "every handheld in config/handhelds is linked, and the host");
#undef ZY_COUNT
	}
	pixel2();
	brick();
	smartpro();
	r36s();
	r36splus();
	g350();
	desktop();
	answers();
	tutorial();
	places();
	system_has();
	thermal();
	sdl_pads();
	builds();
	menu_look();
	choosing();
	canvas();
	if (fails) {
		printf("devices: %d of %d checks failed\n", fails, checks);
		return 1;
	}
	printf("devices: %d checks passed\n", checks);
	return 0;
}
