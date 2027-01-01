/* SPDX-License-Identifier: GPL-3.0-only */
/* R36 Ultra. clone-ultrav1 and clone-ultrav2 both reverse the
 * left stick in the driver. They use SDIO for the RK915 instead of
 * a second slot. Keep the square screen and the thermal limit of the
 * 720x720 profile in r36s_profile.c for cards with older boot scripts.
 * The three centre keys are pills, as on the Ultra X. */
#include "r36_family.h"
#include "r36ultrax_buttons.h"
#include "r36s_input.h"
#include "r36_clone_gpio.h"

const device_profile device_profile_r36ultra = {
	.id = "r36ultra",
	.board_models = (const char *const[]){ "R36S clone: R36 Ultra V1", "R36S clone: R36 Ultra V2", NULL },
	.name = "R36 Ultra",
	.short_name = "R36 Ultra",
	.boot_label = "R36SBOOT",
	R36_FAMILY_PROFILE,
	.no_charge_limit = true,
	.screen = {
		.panel_w = 720, .panel_h = 720, .turn = 0,
		.active_w_mm = 71.8f, .active_h_mm = 71.8f,
		.aspect_w = 1, .aspect_h = 1,
		.still = true,
	},
	.input = R36S_INPUT,
	.sdl_pad = R36S_SDL_PAD,
	.buttons = r36ultrax_buttons,
	.n_buttons = (int)(sizeof r36ultrax_buttons / sizeof r36ultrax_buttons[0]),
	.model = &td_model_r36ultra,
	.gpu_shaders = true,
	.player2 = true,
	.link_wifi = true,
	.link_cable = true,
	.tile_switches = { .wifi = true, .bluetooth = true },
	.usb_port = { .quick_usb = true, .pads = true, .host_default = true, .udc_peer = true, .cable_hint = S_XFER_CABLE_A_TO_C, .no_charge = true },
	.card_slots = 1,
	.wifi = DEV_WIFI_BUILTIN,
	.pwron = &PWRON_RK817,
	.gpio = R36ULTRA_GPIO,
	.n_gpio = (int)(sizeof R36ULTRA_GPIO / sizeof R36ULTRA_GPIO[0]),
};
