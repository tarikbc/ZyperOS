/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SMARTPROS_INPUT_H
#define ZYPEROS_SMARTPROS_INPUT_H

/* The TrimUI Smart Pro S's controls (src/device/devinput.h), which zyhome's
 * build reads (mk/cross.mk) and its profile includes. Every button and both
 * sticks come from its two halves, which sppad reads with this handheld's
 * board (tools/sppad_smartpros.c) and sends as one gamepad with the Brick
 * family's codes (src/device/brick_input.h), L3 and R3 as the Brick Pro's
 * (BTN_TRIGGER_HAPPY2, 3); HOME, VOL+ and VOL- are the LRADC's keys
 * (sunxi-keyboard: KEY_HOMEPAGE at 410 mV, KEY_VOLUMEUP at 646 mV,
 * KEY_VOLUMEDOWN at 900 mV, TrimUI's tree of firmware 1.0.1), POWER the
 * AXP2202's. The FN switch is no key: gpio-keys sends it as SW_TABLET_MODE
 * (plastron's board/smartpros dts), read as the mute switch. */
#include "brick_input.h"

static const dev_code SMARTPROS_KEYS[] = {
	BRICK_FAMILY_KEYS,
	{ EVC_BTN_TRIGGER_HAPPY2, IN_L3 }, { EVC_BTN_TRIGGER_HAPPY3, IN_R3 },
	{ EVC_KEY_HOMEPAGE, IN_HOME },
};

#define SMARTPROS_INPUT { DEV_KEYS(SMARTPROS_KEYS), { \
	{ true, EVC_ABS_X,  EVC_ABS_Y,  IN_LEFT,    0 }, \
	{ true, EVC_ABS_RX, EVC_ABS_RY, IN_RS_LEFT, 0 } } }

/* What Home reads on its image (tools/zyhome.c): sppad's, and the LRADC's
 * HOME */
#define SMARTPROS_IMAGE_INPUT SMARTPROS_INPUT

/* sppad's gamepad as SDL knows it (devinput.h's dev_sdl_pad), for your
 * PICO-8's mapping line (src/p8pad.h): "Smart Pro S Gamepad" on BUS_VIRTUAL
 * with no vendor, product or version (tools/sppad.c's open_pad), so SDL
 * makes the GUID of the name, "Smart Pro S" (its first eleven letters),
 * after the CRC-16 of all of it, 9969, as it makes the Smart Pro's. SDL
 * numbers the buttons in the order of their codes: BTN_SOUTH (the A cap) b0,
 * EAST, NORTH, WEST, the four shoulders, SELECT and START to b9, MODE (MENU)
 * b10, then the d-pad from b11 and L3, R3 after it. */
#define SMARTPROS_SDL_PAD { "06006999536d6172742050726f205300", "Smart Pro S Gamepad", "9969", 11, 0 }

#endif
