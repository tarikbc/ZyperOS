/* SPDX-License-Identifier: GPL-3.0-only */
/* RX6H. clone-rx6h turns only the right stick and marks the
 * missing FN key. The driver still declares BTN_MODE to SDL, just
 * as on the R36H. Its input table omits that key and menubutton.h
 * supplies MENU on R3. One TF-GAME slot on the bottom edge. */
#include "r36_family.h"
#include "r36_family_buttons.h"
#include "r36h_input.h"
#include "r36_clone_gpio.h"

const device_profile device_profile_rx6h = {
	.id = "rx6h",
	.board_models = (const char *const[]){ "R36S clone: RX6H", NULL },
	.name = "RX6H",
	.short_name = "RX6H",
	.boot_label = "R36SBOOT",
	R36_FAMILY_PROFILE,
	.no_charge_limit = true,
	.screen = {
		.panel_w = 640, .panel_h = 480, .turn = 0,
		.active_w_mm = 70.0f, .active_h_mm = 52.5f,
		.aspect_w = 4, .aspect_h = 3,
		.still = true,
	},
	.input = R36H_INPUT,
	.sdl_pad = R36H_SDL_PAD,
	.buttons = rx6h_buttons,
	.n_buttons = (int)(sizeof rx6h_buttons / sizeof rx6h_buttons[0]),
	.model = &td_model_rx6h,
	.gpu_shaders = true,
	.player2 = true,
	.link_wifi = true,
	.link_cable = true,
	.tile_switches = { .wifi = true, .bluetooth = true },
	.usb_port = { .quick_usb = true, .pads = true, .host_default = true, .udc_peer = true, .cable_hint = S_XFER_CABLE_A_TO_C, .no_charge = true },
	.card_slots = 1,
	.usb_bluetooth = true,
	.wifi = DEV_WIFI_ADAPTER,
	.pwron = &PWRON_RK817,
	.gpio = RX6H_GPIO,
	.n_gpio = (int)(sizeof RX6H_GPIO / sizeof RX6H_GPIO[0]),
};
