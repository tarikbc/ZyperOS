/* SPDX-License-Identifier: GPL-3.0-only */
/* The Anbernic RG35XX Plus profile: carried on the RG35XX SP image with the
 * same H700 board, 640x480 panel, controls, codec and RTL8821CS Wi-Fi, and
 * no clamshell lid switch. Temporarily borrows td_model_rg35xxsp until its
 * own 3D drawing is added. */
#include "profile.h"
#include "pwron_chips.h"
#include "try_rec.h"
#include "rg35xxsp_input.h"
#include "rg35xxsp_buttons.h"
#include "rg35xxsp_gpio.h"

extern const dev_default dev_coreopts_rg35xxsp[];

const device_profile device_profile_rg35xxplus = {
	.id = "rg35xxplus",
	.name = "Anbernic RG35XX Plus",
	.short_name = "RG35XX Plus",
	.kernel = "ROCKNIX",
	.userdata = "rg35xxsp",
	.boot_label = "RG35XXSP",
	.screen = {
		.panel_w = 640, .panel_h = 480, .turn = 0,
		.active_w_mm = 70.0f, .active_h_mm = 52.5f,
		.aspect_w = 4, .aspect_h = 3,
		.separate_kms = true,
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
	.model = &td_model_rg35xxsp,
	.model_borrowed = true,
	.bluetooth = false,
	.gpu_shaders = true,
	.gpu_frames = true,
	.coreopts = dev_coreopts_rg35xxsp,
	.speaker_mono = true,
	.speaker_quiet = SPEAKER_QUIET_NOT_PROVEN,
	.fn_switch = false,
	.card_slots = 2,
	.slot2_name = "TF2",
	.gpio = RG35XXSP_GPIO,
	.n_gpio = (int)(sizeof RG35XXSP_GPIO / sizeof RG35XXSP_GPIO[0]),
	.usb_5v = "usb0-vbus",
	.rumble = true,
	.player2 = true,
	.link_wifi = true,
	.link_cable = false,
	.usb_shared_port = false,
	.screen_colors = true,
	.wifi = DEV_WIFI_BUILTIN,
	.pwron = &PWRON_AXP717,
	.thermal_zones = rg35xxsp_zones,
	.batt_empty_mv = 0,
	.rec_systems = try_rec,
	.lid = DEV_LID_NONE,
	.lid_off_s = 0,
};
