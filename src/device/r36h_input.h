/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36H_INPUT_H
#define ZYPEROS_R36H_INPUT_H

/* The R36H's controls as its board sends them: the R36S's (r36s_input.h,
 * the same tree on the same pins) but FN's code, BTN_MODE, which no key on
 * its case sends. The tree still has the pin (gpio2 PA4, F5 in its stock
 * trees, dArkOSen-R36S at 28f5427f, boot/dtb/r36s/HL-R36H-*), but nothing
 * presses it, so no button is MENU here (src/device/r36h_buttons.h). Its
 * sticks are the R36S's, on the same ADC. tools/devices-check.c holds this
 * to the R36S's table but that row. */
#include "devinput.h"
#include "evcode.h"

static const dev_code R36H_KEYS[] = {
	{ EVC_BTN_DPAD_UP,    IN_UP },     { EVC_BTN_DPAD_DOWN,  IN_DOWN },
	{ EVC_BTN_DPAD_LEFT,  IN_LEFT },   { EVC_BTN_DPAD_RIGHT, IN_RIGHT },
	{ EVC_BTN_EAST,       IN_ACCEPT }, { EVC_BTN_SOUTH,      IN_BACK },
	{ EVC_BTN_NORTH,      IN_X },      { EVC_BTN_WEST,       IN_Y },
	{ EVC_BTN_TL,         IN_L1 },     { EVC_BTN_TR,         IN_R1 },
	{ EVC_BTN_TL2,        IN_L2 },     { EVC_BTN_TR2,        IN_R2 },
	{ EVC_BTN_THUMBL,     IN_L3 },     { EVC_BTN_THUMBR,     IN_R3 },
	{ EVC_BTN_SELECT,     IN_SELECT }, { EVC_BTN_START,      IN_START },
	{ EVC_KEY_VOLUMEUP,   IN_VOLUP },  { EVC_KEY_VOLUMEDOWN, IN_VOLDN },
	{ EVC_KEY_POWER,      IN_POWER },
};

/* The R36S's dead middle (r36s_input.h's R36S_STICK_DEAD) */
#define R36H_STICK_DEAD 384
#define R36H_INPUT { DEV_KEYS(R36H_KEYS), { \
	{ true, EVC_ABS_X,  EVC_ABS_Y,  IN_LEFT,    R36H_STICK_DEAD }, \
	{ true, EVC_ABS_RX, EVC_ABS_RY, IN_RS_LEFT, R36H_STICK_DEAD } } }

/* r36s_Gamepad as SDL knows it: the R36S's (r36s_input.h's R36S_SDL_PAD),
 * the same tree, whose keys SDL numbers by the codes it declares, BTN_MODE
 * among them though nothing presses it here */
#define R36H_SDL_PAD { "19003982010000008811000088010000", "r36s_Gamepad", "8239", 13, 1 }

#endif
