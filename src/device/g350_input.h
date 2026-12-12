/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_G350_INPUT_H
#define ZYPEROS_G350_INPUT_H

/* The BatleXP G350's controls as our G350 device tree sends them (src/device/
 * devinput.h; plastron/buildroot/board/g350/dts, "retrogame_joypad" on
 * rocknix-singleadc-joypad): the A cap BTN_EAST and the B cap BTN_SOUTH (the
 * Pixel 2's the other way round); M, its MENU, BTN_MODE (gpio3 PC5); L2 and
 * R2 plain keys, BTN_TL2 and BTN_TR2; the sticks' clicks BTN_THUMBL and
 * BTN_THUMBR, L3 and R3. Its two sticks, four ADC axes of -1800..1800 with a
 * flat of 32: the left one (ABS_X, ABS_Y) the d-pad on the launcher's screens,
 * the right one (ABS_RX, ABS_RY) its own four (IN_RS_*), which the tutorial
 * answers and no screen moves with. The tree maps the analog mux channels
 * (<2 0 1 3>) and inverts ABS_X, ABS_Y and ABS_RX so both sticks report +
 * right and down as they come (stock rk3326-batlexp-linux.dtb, arkos4clone,
 * ROCKNIX). Their dead middle is 384, as on the R36S. Its profile and Diatom's
 * G350 port read this table. */
#include "devinput.h"
#include "evcode.h"

static const dev_code G350_KEYS[] = {
	{ EVC_BTN_DPAD_UP,    IN_UP },     { EVC_BTN_DPAD_DOWN,  IN_DOWN },
	{ EVC_BTN_DPAD_LEFT,  IN_LEFT },   { EVC_BTN_DPAD_RIGHT, IN_RIGHT },
	{ EVC_BTN_EAST,       IN_ACCEPT }, { EVC_BTN_SOUTH,      IN_BACK },
	{ EVC_BTN_NORTH,      IN_X },      { EVC_BTN_WEST,       IN_Y },
	{ EVC_BTN_TL,         IN_L1 },     { EVC_BTN_TR,         IN_R1 },
	{ EVC_BTN_TL2,        IN_L2 },     { EVC_BTN_TR2,        IN_R2 },
	{ EVC_BTN_THUMBL,     IN_L3 },     { EVC_BTN_THUMBR,     IN_R3 },
	{ EVC_BTN_SELECT,     IN_SELECT }, { EVC_BTN_START,      IN_START },
	{ EVC_BTN_MODE,       IN_MENU },
	{ EVC_KEY_VOLUMEUP,   IN_VOLUP },  { EVC_KEY_VOLUMEDOWN, IN_VOLDN },
	{ EVC_KEY_POWER,      IN_POWER },
};

#define G350_STICK_DEAD 384
#define G350_INPUT { DEV_KEYS(G350_KEYS), { \
	{ true, EVC_ABS_X,  EVC_ABS_Y,  IN_LEFT,    G350_STICK_DEAD }, \
	{ true, EVC_ABS_RX, EVC_ABS_RY, IN_RS_LEFT, G350_STICK_DEAD } } }
/* What Home reads on its image (tools/zyhome.c): the pad of the G350 and
 * of the handhelds its image carries, which is the G350's */
#define G350_IMAGE_INPUT G350_INPUT

/* retrogame_joypad as SDL knows it (devinput.h's dev_sdl_pad): BUS_HOST
 * (0x0019), vendor 0x484b, product 0x1101, revision 0x0100 (plastron's
 * board/g350/dts, matching ROCKNIX's rk3326-batlexp-g350.dts), and the
 * CRC-16 of "retrogame_joypad", 4d9b. SDL numbers its buttons by their codes:
 * BTN_SOUTH (the B cap) b0, BTN_EAST (the A cap) b1, NORTH, WEST, the four
 * shoulders, SELECT and START to b9, then MODE (M) and the sticks' clicks,
 * THUMBL and THUMBR, so the d-pad from b13; its A cap is b1. sd/g350/device.sh
 * exports the same for your PICO-8's script. */
#define G350_SDL_PAD { "19009b4d4b4800000111000000010000", "retrogame_joypad", "4d9b", 13, 1 }

#endif
