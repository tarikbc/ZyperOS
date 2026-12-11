/* SPDX-License-Identifier: GPL-3.0-only */
/* The BatleXP G350 as a profile (src/device/profile.h): the RK3326 with its
 * Mali-G31 and RK817 PMIC/codec/charger, a 3.5 in 640x480 landscape panel
 * (ST7703 default or NV3051D on rev 1, scan-out not turned), two analog
 * sticks, a PWM0 rumble motor, a single top USB-C DC/OTG port, a 3.5 mm
 * headphone jack, a single mono speaker on the RK817 Class-D SPKO output,
 * and no built-in radio.
 *
 * M is the launcher's MENU, a circular button with "M" printed on the cap:
 * seen when let go (as on the Pixel 2 and R36S), and brightness is M with a
 * volume key. SELECT and START are pill buttons with their words printed
 * below them. The G350 has no side LEDs (only a top power/charging status
 * indicator), so MENU hides Side Lights (side_lights = 0) and L2 and R2 are
 * plain keys. Its left stick moves as the d-pad does on the launcher's
 * screens, its right stick does nothing there, and in a game Diatom gives the
 * core both sticks, both clicks, and the rumble motor. */
#include "profile.h"
#include "g350_input.h"
#include "g350_gpio.h"

/* Its core options (src/device/g350_coreopts.c), linked in its build alone */
extern const dev_default dev_coreopts_g350[];

static const dev_button g350_buttons[] = {
	{ IN_UP,     "UP",     DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_DOWN,   "DOWN",   DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_LEFT,   "LEFT",   DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_RIGHT,  "RIGHT",  DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_ACCEPT, "A",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_BACK,   "B",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_X,      "X",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_Y,      "Y",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_L1,     "L1",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_R1,     "R1",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_L2,     "L2",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_R2,     "R2",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	/* The sticks, pressed: drawn as the stick, its name on it */
	{ IN_L3,     "L3",     DEV_CAP_STICK,    DEV_ICON_NONE, 0 },
	{ IN_R3,     "R3",     DEV_CAP_STICK,    DEV_ICON_NONE, 0 },
	/* Pill caps with SELECT and START printed below them */
	{ IN_SELECT, "SELECT", DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
	{ IN_START,  "START",  DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
	/* Round cap with "M" printed on it */
	{ IN_MENU,   "M",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_VOLUP,  "VOL+",   DEV_CAP_ROCKER,   DEV_ICON_NONE, 0 },
	{ IN_VOLDN,  "VOL-",   DEV_CAP_ROCKER,   DEV_ICON_NONE, 0 },
	{ IN_POWER,  "POWER",  DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
};

/* The RK3326's two thermal sensors as px30.dtsi names their zones */
static const char *const g350_zones[] = { "soc-thermal", "gpu-thermal", NULL };

const device_profile device_profile_g350 = {
	.id = "g350",
	.name = "BatleXP G350",
	.short_name = "G350",
	/* ROCKNIX's RK3326 patches and BatleXP G350 device tree, plus stock
	 * G350 panel overlays */
	.kernel = "ROCKNIX",
	.userdata = "g350",
	.boot_label = "G350BOOT",
	.screen = {
		/* 640x480 landscape as it scans. Its glass: 3.5 in at 4:3. */
		.panel_w = 640, .panel_h = 480, .turn = 0,
		.active_w_mm = 70.0f, .active_h_mm = 52.5f,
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
	.input = G350_INPUT,
	.sdl_pad = G350_SDL_PAD,
	.buttons = g350_buttons,
	.n_buttons = (int)(sizeof g350_buttons / sizeof g350_buttons[0]),
	.model = &td_model_g350,
	.bluetooth = false,
	.gpu_shaders = true,
	.gpu_frames = true,
	.coreopts = dev_coreopts_g350,
	.speaker_mono = true,
	/* PWM0 rumble motor on GPIO0_B7, driven through rocknix-singleadc-joypad
	 * FF_RUMBLE as on the GKD Pixel 2 (verified on hardware 2026-12-07) */
	.rumble = true,
	/* rocknix-singleadc-joypad with per-direction stick gains in sysfs
	 * (calibrated across all 8 directions on hardware 2026-12-07) */
	.stick_gains = true,
	/* Untried on a G350 and the single top USB-C port is held in ROLE=device
	 * (PHY ID pin grounded on PCB, proven 2026-12-07), so no USB host mode
	 * for a Wi-Fi adapter or host-side Link Cable yet */
	.player2 = false,
	.link_wifi = false,
	.link_cable = false,
	/* Single top USB-C port shared for charging and computer connection
	 * (answers zyperos.local over the cable, src/shelf_draw.c) */
	.usb_shared_port = true,
	/* Two card slots: TF1/INT (sdmmc, mmc0, the system card) and TF2/EXT
	 * (sdio, mmc1), each with its own card-detect pin (TF2's gpio3 PB6, the
	 * R36S's rk3326-gameconsole-r3xs.dtsi, which its tree includes; its
	 * ZyperOS tree pins the aliases so TF2 is mmcblk1; docs/devices/g350.md).
	 * Its case prints TF2/EXT; a notice names it TF2, as on the R36S. Not
	 * yet tried with a card in TF2. plastron's cardslot mounts it
	 * (board/g350's /etc/default/cardslot) */
	.card_slots = 2,
	.slot2_name = "TF2",
	/* No Charge Limit: proven on real hardware (2026-12-07) that charging
	 * goes through an external charger IC (dc-charger/online=1 while
	 * rk817-charger/online=0 and in=0 V), so RK817's charge-control
	 * threshold cannot stop charging (same hardware pattern as R36S). */
	.no_charge_limit = true,
	/* PX30 VOP-B gamma LUT added in board/g350/dts, as on Pixel 2 and R36S
	 * (untried on hardware) */
	.screen_colors = true,
	/* No side LEDs on the G350: hide MENU > Side Lights */
	.side_lights = 0,
	/* No built-in radio; single USB-C port is held in ROLE=device */
	.wifi = DEV_WIFI_NONE,
	.thermal_zones = g350_zones,
	/* None until a real G350's battery cutoff is measured under load */
	.batt_empty_mv = 0,
	.gpio = G350_GPIO,
	.n_gpio = (int)(sizeof G350_GPIO / sizeof G350_GPIO[0]),
	/* The port's 5 V: its rk817's, the controller's vbus-supply (rk3326-batlexp-g350-zyperos.dts) */
	.usb_5v = "otg_switch",
};
