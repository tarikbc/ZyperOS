/* SPDX-License-Identifier: GPL-3.0-only */
/* Kinhank K36. clone-k36p1 and clone-k36p4 both reverse all four
 * stick axes in the joypad driver. The three centre keys are pills.
 * Both overlays keep SDIO available for TF2 on the 2TF board.
 * See docs/devices/r36s.md, "The K36 and the R36 Ultra". */
#include "r36_family.h"
#include "r36ultrax_buttons.h"
#include "r36s_input.h"
#include "r36_clone_gpio.h"

const device_profile device_profile_k36 = {
	.id = "k36",
	.board_models = (const char *const[]){ "R36S clone: K36 Panel 1", "R36S clone: K36 Panel 4", NULL },
	.name = "K36",
	.short_name = "K36",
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
	.buttons = r36ultrax_buttons,
	.n_buttons = (int)(sizeof r36ultrax_buttons / sizeof r36ultrax_buttons[0]),
	.model = &td_model_k36,
	.gpu_shaders = true,
	.player2 = true,
	.link_wifi = true,
	.link_cable = true,
	.tile_switches = { .wifi = true, .bluetooth = true },
	.usb_port = { .quick_usb = true, .pads = true, .host_default = true, .udc_peer = true, .cable_hint = S_XFER_CABLE_A_TO_C, .no_charge = true },
	.card_slots = 2,
	.slot2_name = "TF2",
	.usb_bluetooth = true,
	.wifi = DEV_WIFI_ADAPTER,
	.pwron = &PWRON_RK817,
	.gpio = K36_GPIO,
	.n_gpio = (int)(sizeof K36_GPIO / sizeof K36_GPIO[0]),
};
