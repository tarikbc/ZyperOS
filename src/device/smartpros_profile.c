/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Smart Pro S (TG5050) as a profile (src/device/profile.h). An
 * Allwinner A523 (eight Cortex-A55, a Mali-G57) on a board of its own, in
 * the Smart Pro's body: TrimUI keeps its layout and its 4.96 in 720x1280
 * panel, mounted turned. Its own image (plastron's board/smartpros), its
 * kernel Allwinner's 5.15 for the A523 with its display on DRM, so its
 * platform layer and Diatom port are the GKD Pixel 2's KMS, GBM and EGL path
 * with its own parts (src/device/smartpros.c, diatom/port/smartpros.c).
 *
 * Facts from TrimUI's firmware 1.0.1 (20251218), its device tree and its
 * programs, unless a line says otherwise; nothing here is seen on a unit
 * yet. A feature is on when ZyperOS runs it on this board; the rest stays
 * off until a Smart Pro S has tried it. */
#include "profile.h"
#include "smartpros_input.h"
#include "smartpros_buttons.h"
#include "smartpros_gpio.h"

/* The A523's sensors as its device tree names their zones (plastron's
 * board/smartpros dts, TrimUI's names): the big cores, the little ones, the
 * GPU */
static const char *const smartpros_zones[] = {
	"cpub_thermal_zone", "cpul_thermal_zone", "gpu_thermal_zone", NULL
};

const device_profile device_profile_smartpros = {
	.id = "smartpros",
	.name = "TrimUI Smart Pro S",
	.short_name = "Smart Pro S",
	/* Allwinner's Linux 5.15 for the A523 (plastron/THIRD-PARTY.md) */
	.kernel = "Allwinner",
	.userdata = "smartpros",
	.boot_label = "SMARTSBOOT",
	.screen = {
		/* 720x1280 as it scans (TrimUI's tree: the panel's 720 x 1280
		 * on DSI1), mounted turned as the Smart Pro's, in the same body:
		 * 270, the Pixel 2's way (src/device/pixel2.c turns a portrait
		 * panel by -90). TrimUI's start script turns its DRM output a
		 * quarter (card0-DSI-1/rotate 1); which way is to see on a unit.
		 * The glass: 4.96 in at 16:9, the Smart Pro's */
		.panel_w = 720, .panel_h = 1280, .turn = 270,
		.active_w_mm = 109.8f, .active_h_mm = 61.8f,
		.aspect_w = 16, .aspect_h = 9,
		.still = false,
	},
	/* The Smart Pro's chords: no brightness keys, so MENU with a volume
	 * key, MENU seen when let go. L2 and R2 plain keys: together they are
	 * the battery on the lights, which stay off here until the gauge drives
	 * them (side_lights). Home on MENU+START held and on HOME, a key of its
	 * own, as on the Brick Pro (zyhome reads both); the left stick moves as
	 * the d-pad, which the pages say by L3 */
	.chords = {
		.bright = DEV_BRIGHT_MENU_VOL,
		.menu_on_release = true,
		.lr2_taps = false,
		.battery_chord = false,
		.home_chord = true,
		.home_key = true,
		.stick_dpad = true,
	},
	.input = SMARTPROS_INPUT,
	.sdl_pad = SMARTPROS_SDL_PAD,
	.buttons = smartpros_buttons,
	.n_buttons = (int)(sizeof smartpros_buttons / sizeof smartpros_buttons[0]),
	.model = &td_model_smartpros,
	/* Its AIC8800's Bluetooth: off until ZyperOS attaches it on a unit */
	.bluetooth = false,
	/* The GPU path, Diatom's GLES on the Mali-G57 (ARM's own driver, which
	 * the installer puts on the card) */
	.gpu_shaders = true,
	.gpu_frames = true,
	.coreopts = NULL,
	/* Two speakers on the codec's line out, one amplifier (TrimUI's tree:
	 * LINEOUTL and LINEOUTR, PH6) */
	.speaker_mono = false,
	/* The FN switch, PL11, as the Brick's side switch: mute (gpio-keys,
	 * SW_TABLET_MODE, plastron's board/smartpros dts) */
	.mute_switch = true,
	/* A PWM motor (pwm-vibrator, PWM0 channel 7): off until tried */
	.rumble = false,
	/* sppad's gain for each stick direction (tools/sppad.h), given by the
	 * calibration (src/device/sppad_sticks.c), as on the Smart Pro */
	.stick_gains = true,
	.player2 = false,
	.link_wifi = false,
	.link_cable = false,
	.usb_shared_port = false,
	.card_slots = 1,
	.screen_colors = false,
	/* Its LEDs (17 on the LED controller, TrimUI's tree): off until the
	 * gauge drives this kernel's LED driver */
	.side_lights = 0,
	.wifi = DEV_WIFI_BUILTIN,
	/* The GPIO lines its device tree names, for Developer Tools' GPIO page:
	 * the FN switch, the pads' and LEDs' power, the motor's line, the
	 * amplifier, the card, the panel and the AIC8800's (smartpros_gpio.h) */
	.gpio = SMARTPROS_GPIO,
	.n_gpio = (int)(sizeof SMARTPROS_GPIO / sizeof SMARTPROS_GPIO[0]),
	.thermal_zones = smartpros_zones,
	/* 3.40 V, the Smart Pro's: the same AXP2202 and a 4.2 V cell
	 * (TrimUI's tree: pmu_init_chgvol 4200), and TrimUI's U-Boot names a
	 * safe voltage of 3.4 V (charger0's pmu_safe_vol). Not measured */
	.batt_empty_mv = 3400,
};
