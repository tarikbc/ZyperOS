/* SPDX-License-Identifier: GPL-3.0-only */
/* The R36XX boots the genuine R36S tree. board-r36xx powers
 * the RTL8188ETV from LDO9 and leaves the pins unchanged. As on the
 * R36S Plus, the radio shares the OTG bus. The image keeps its host
 * policy. Cable use remains unconfirmed (docs/devices/r36s.md). */
#include "r36_family.h"
#include "r36_family_buttons.h"
#include "r36s_input.h"
#include "r36s_gpio.h"

const device_profile device_profile_r36xx = {
	.id = "r36xx",
	.board_models = (const char *const[]){ "GameConsole R36XX", NULL },
	.name = "R36XX",
	.short_name = "R36XX",
	.boot_label = "R36SBOOT",
	R36_FAMILY_PROFILE,
	.no_charge_limit = true,
	.screen = {
		.panel_w = 640, .panel_h = 480, .turn = 0,
		.active_w_mm = 70.0f, .active_h_mm = 52.5f,
		.aspect_w = 4, .aspect_h = 3,
		.still = true,
	},
	.input = R36S_INPUT,
	.sdl_pad = R36S_SDL_PAD,
	.buttons = r36xx_buttons,
	.n_buttons = (int)(sizeof r36xx_buttons / sizeof r36xx_buttons[0]),
	.model = &td_model_r36xx,
	.gpu_shaders = true,
	.player2 = true,
	.link_wifi = true,
	.link_cable = true,
	.tile_switches = { .wifi = true, .bluetooth = true },
	.usb_port = { .quick_usb = true, .pads = true, .host_default = true, .udc_peer = true, .cable_hint = S_XFER_CABLE_A_TO_C, .no_charge = true },
	.card_slots = 2,
	.slot2_name = "TF2",
	.wifi = DEV_WIFI_BUILTIN,
	.pwron = &PWRON_RK817,
	.gpio = R36S_GPIO,
	.n_gpio = (int)(sizeof R36S_GPIO / sizeof R36S_GPIO[0]),
};
