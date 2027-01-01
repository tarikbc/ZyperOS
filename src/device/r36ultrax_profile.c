/* SPDX-License-Identifier: GPL-3.0-only */
/* The R36 Ultra X as a profile (src/device/profile.h): a clone of the R36S's
 * board (GRC802-MB V1.1-20260305) with a 4.5 in 1024x768 screen and Wi-Fi
 * inside, in a case of its own with two grips on its back, so the R36S's
 * image carries it (config/handhelds: "r36ultrax r36s"). It boots the clone
 * boards' tree with its board's overlay (plastron's
 * board/r36s/overlays/clone-ultrax.dts), where every part has the R36S's
 * name on other pins. Its card line is zy_clone=ultrax, and that board is
 * this handheld alone, so the line also names this profile on the kernel's
 * (boot-prelude.cmd).
 *
 * So what is not a pin is the R36S's here (src/device/r36s_profile.c says
 * why each is so) but its names, its screen, its keys as its case has them
 * (r36ultrax_buttons.h), its one card slot, its Wi-Fi, its GPIO lines and
 * its drawing (r36ultrax_model.c), and tools/devices-check.c holds the rest
 * to the R36S's. Tried on one unit, with its overlay on a card of 1.1.2: the
 * screen, the sound, every button but FN, both sticks, the Wi-Fi and the
 * charging; with this profile, none yet (docs/devices/r36s.md, "The R36
 * Ultra X"). */
#include "profile.h"
#include "r36ultrax_buttons.h"
#include "r36ultrax_input.h"
#include "r36ultrax_gpio.h"
#include "pwron_chips.h"
#include "../i18n_ids.h"   /* S_XFER_CABLE_A_TO_C */
#include "r36s_levels.h"     /* R36S_BOOST_VOL_CELLS */
#include "../sidelights.h"   /* LP_BAR ... */

/* The R36S's core options (src/device/r36s_coreopts.c), in its image */
extern const dev_default dev_coreopts_r36s[];

const device_profile device_profile_r36ultrax = {
	.id = "r36ultrax",
	.name = "R36 Ultra X",
	.short_name = "R36 Ultra X",
	.kernel = "ROCKNIX",
	.userdata = "r36s",
	.boot_label = "R36SBOOT",
	.screen = {
		/* 1024x768 as it scans. Its glass: 4.5 in at 4:3 by its listings,
		 * 91.4 x 68.6 mm by the diagonal; its stock tree's 153 x 85 mm is
		 * another panel's */
		.panel_w = 1024, .panel_h = 768, .turn = 0,
		.active_w_mm = 91.4f, .active_h_mm = 68.6f,
		.aspect_w = 4, .aspect_h = 3,
		.still = true,
	},
	.chords = {
		.bright = DEV_BRIGHT_MENU_VOL,
		.menu_on_release = true,
		.lr2_taps = false,
		.home_chord = true,
		.battery_chord = false,
		.stick_dpad = true,
	},
	.input = R36ULTRAX_INPUT,
	.sdl_pad = R36ULTRAX_SDL_PAD,
	.buttons = r36ultrax_buttons,
	.n_buttons = (int)(sizeof r36ultrax_buttons / sizeof r36ultrax_buttons[0]),
	.model = &td_model_r36ultrax,
	.bluetooth = false,
	.tile_switches = { .wifi = true, .bluetooth = true },
	.gpu_shaders = true,
	.gpu_frames = true,
	.coreopts = dev_coreopts_r36s,
	/* Two speakers on its back, on one amplifier with one line. Whether
	 * each plays a side of its own no unit has said, so they are taken for
	 * one, as the R36S's */
	.speaker_mono = true,
	.boost_vol_cells = R36S_BOOST_VOL_CELLS,
	/* A motor's line in its stock tree (gpio0 PB7) that our tree does not
	 * drive: that tree and arkos4clone's give it opposite levels, and no
	 * unit has said which is right (docs/devices/r36s.md) */
	.rumble = false,
	.stick_gains = true,
	.player2 = true,
	.link_wifi = true,
	.link_cable = true,
	/* DC and OTG, each a USB-C port of its own on its bottom edge, the
	 * headphone jack between them */
	.usb_shared_port = true,
	/* The R36S's OTG port and its policy (r36s_profile.c says why): the
	 * R36S's image holds it a host (its usbrole's ROLE=host) */
	.usb_port = { .quick_usb = true, .pads = true, .host_default = true, .udc_peer = true, .cable_hint = S_XFER_CABLE_A_TO_C, .no_charge = true },
	/* One card slot, on its right side: the lines the R36S has TF2 on are
	 * its Wi-Fi chip's here (its overlay's sdio) */
	.card_slots = 1,
	.no_charge_limit = true,
	.screen_colors = true,
	.side_lights = (1u << LP_BAR) | (1u << LP_LOW) | (1u << LP_DONE) | (1u << LP_CHEER),
	.one_light = true,
	/* Wi-Fi inside: a Rockchip RK915 on its sdio, the R36 Ultra's
	 * (docs/devices/r36s.md, "Built-in Wi-Fi"). Its words say "connect in
	 * MENU", not "plug in an adapter" (emptyhome.c, dl_screen.c) */
	.wifi = DEV_WIFI_BUILTIN,
	.pwron = &PWRON_RK817,
	.thermal_zones = r36ultrax_zones,
	/* 85 C, the tree's: nobody measured its heat */
	.throttle = DEV_THROTTLE_PX30(85),
	.batt_empty_mv = 0,
	.gpio = R36ULTRAX_GPIO,
	.n_gpio = (int)(sizeof R36ULTRAX_GPIO / sizeof R36ULTRAX_GPIO[0]),
	/* The port's 5 V: a GPIO 5 V switch, the controller's vbus-supply (the
	 * clone tree's) */
	.usb_5v = "vcc_host",
	.lid = DEV_LID_NONE,    /* no lid */
	.lid_off_s = 0,
};
