/* SPDX-License-Identifier: GPL-3.0-only */
/* The Anbernic RG35XX SP as a profile (src/device/profile.h): its glass is
 * 3.5 in at 640x480, 70 x 52.5 mm, scanned as it is seen (no turn), and it
 * has no touch and no HDMI. Its chip is Allwinner's H700, a quad Cortex-A53
 * with a Mali-G31 under Panfrost, which is the Pixel 2's GPU and driver.
 *
 * Its controls are its joypad's and its own two keys (src/device/
 * rg35xxsp_input.h): A, B, X, Y, the d-pad, L1/L2/R1/R2, SELECT, START,
 * MENU, VOL+ and VOL-, and POWER. It has no sticks, so no L3 or R3, and no
 * brightness keys of its own: brightness is MENU with a volume key, as on
 * the Pixel 2. Its drawing (src/device/rg35xxsp_model.c) is the open
 * clamshell, measured from published photos until a unit is measured. */
#include "profile.h"
#include "pwron_chips.h"
#include "try_rec.h"
#include "rg35xxsp_input.h"
#include "rg35xxsp_buttons.h"
#include "rg35xxsp_gpio.h"

/* Its core options (src/device/rg35xxsp_coreopts.c), linked in its build alone */
extern const dev_default dev_coreopts_rg35xxsp[];

const device_profile device_profile_rg35xxsp = {
	.id = "rg35xxsp",
	.name = "Anbernic RG35XX SP",
	/* As another handheld names it down the Link Cable (src/link.h's
	 * LINK_MODEL_MAX) */
	.short_name = "RG35XX SP",
	/* Linux 7.2.0 with ROCKNIX's H700 patch stack (plastron's
	 * board/rg35xxsp/patches/linux) */
	.kernel = "ROCKNIX",
	.userdata = "rg35xxsp",
	.boot_label = "RG35XXSP",
	.screen = {
		/* 640x480 as it scans. Its glass: 3.5 in at 4:3. Both panel
		 * descriptors the kernel loads (anbernic,rg35xx-plus-panel and
		 * anbernic,rg35xx-sp-v2-panel) say 70 x 53 mm in whole mm: 70
		 * wide at 4:3 is 52.5 high, the R36S's size. Not yet measured on
		 * a unit's lit area. No touch, no HDMI. */
		.panel_w = 640, .panel_h = 480, .turn = 0,
		.active_w_mm = 70.0f, .active_h_mm = 52.5f,
		.aspect_w = 4, .aspect_h = 3,
		.separate_kms = true, /* display engine and Panfrost register independently */
		.still = true,
	},
	.chords = {
		.bright = DEV_BRIGHT_MENU_VOL,
		.menu_on_release = false,
		.lr2_taps = false,
		.home_chord = true,
		.battery_chord = false,
		.stick_dpad = false,
	},
	.input = RG35XXSP_INPUT,
	.buttons = rg35xxsp_buttons,
	.n_buttons = (int)(sizeof rg35xxsp_buttons / sizeof rg35xxsp_buttons[0]),
	/* The open clamshell, from the maker's pictures until a unit is
	 * measured (src/device/rg35xxsp_model.c) */
	.model = &td_model_rg35xxsp,
	/* The RTL8821CS is on the board (plastron's kernel and firmware); no
	 * Bluetooth radio is built */
	.bluetooth = false,
	/* The H700's Mali-G31 under Panfrost: the Pixel 2's GPU and driver,
	 * so its old screens' GPU pass and its GPU frames */
	.gpu_shaders = true,
	.gpu_frames = true,
	.coreopts = dev_coreopts_rg35xxsp,
	.speaker_mono = true,   /* one speaker */
	/* Its device file cuts nothing for a TV yet (src/device/rg35xxsp.c) */
	.speaker_quiet = SPEAKER_QUIET_NOT_PROVEN,
	.fn_switch = false,     /* no side switch */
	/* Two card slots on the SP; TF2 holds games beside the system card
	 * (board/rg35xxsp's /etc/default/cardslot) */
	.card_slots = 2,
	.slot2_name = "TF2",
	.gpio = RG35XXSP_GPIO,
	.n_gpio = (int)(sizeof RG35XXSP_GPIO / sizeof RG35XXSP_GPIO[0]),
	/* The port's 5 V: a GPIO 5 V switch (PI16) off the AXP717's boost,
	 * the USB PHY's usb0_vbus-supply (patch 0152-rg35xx-2024-enable-usb-otg) */
	.usb_5v = "usb0-vbus",
	/* The joypad's motor is on PWM channel 2 and the pad is its
	 * FF_RUMBLE device (plastron's dts: pwms "enable"; the kernel builds
	 * the single-ADC joypad driver). Nobody has felt it on a unit yet */
	.rumble = true,
	/* NES Player 2 on its own radio's hotspot (hostapd on its RTL8821CS, the
	 * network Wi-Fi File Transfer makes) and on the USB cable to a computer,
	 * with p2d in its payload. No unit has played it yet
	 * (docs/devices/rg35xxsp.md, "Player 2 and the Link Cable") */
	.player2 = true,
	/* The Link Cable over its own Wi-Fi, the same hotspot as Player 2's.
	 * Not on the USB cable: usbrole never makes its port the host
	 * (board/rg35xxsp's /etc/default/usbrole, ROLE=device) */
	.link_wifi = true,
	.link_cable = false,
	/* Its USB-C is the port to a computer and its charger; the Wi-Fi radio
	 * is built in, so no adapter shares the port and nothing is unplugged
	 * for the cable (the Pixel 2's and R36S's shared port is not this) */
	.usb_shared_port = false,
	/* The LCD timing controller's gamma table (kernel patch 0164), not
	 * seen on a unit yet */
	.screen_colors = true,
	.wifi = DEV_WIFI_BUILTIN,
	.pwron = &PWRON_AXP717,
	.thermal_zones = rg35xxsp_zones,
	/* None until a real SP's cutoff is measured: the level's rule alone */
	.batt_empty_mv = 0,
	.rec_systems = try_rec,
	/* A clamshell: the switch (gpio-keys-lid, PE7), and the sleep behind it.
	 * Its owners' tests of it are in docs/devices/rg35xxsp.md. A file named
	 * lid-off.txt on the card turns the sleep off (sd/rg35xxsp/device.sh). */
	.lid = DEV_LID_SLEEPS,
	.lid_off_s = 5 * 60,
};
