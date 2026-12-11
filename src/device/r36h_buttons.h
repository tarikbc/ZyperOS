/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36H_BUTTONS_H
#define ZYPEROS_R36H_BUTTONS_H

/* The R36H's controls as printed (src/device/profile.h). Its board is the
 * R36S's, so its keys send the R36S's codes (src/device/r36s_input.h), but
 * its case is its own: a landscape body with no FN key. The pin FN is on in
 * the R36S's tree (gpio2 PA4, BTN_MODE in ours; F5 in the stock trees of
 * boards HL-R36H-V20 2024-05-18 and HL-R36H-V21 2024-11-18, dArkOSen-R36S at
 * 28f5427f7ae953ee6e813618705baf569fef0f27, boot/dtb/r36s/) has no key on
 * it: a tester's unit and its photos show none, on the front or any edge.
 * So there is no IN_MENU here, and MENU is another key, as MENU > System >
 * Hotkeys says. Everything else is the R36S's buttons table but where the
 * case prints or shapes a key otherwise, said beside it. */

#include "profile.h"

static const dev_button r36h_buttons[] = {
	{ IN_UP,     "UP",     DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_DOWN,   "DOWN",   DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_LEFT,   "LEFT",   DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_RIGHT,  "RIGHT",  DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	/* A right, B bottom, X top, Y left, the letters on the caps */
	{ IN_ACCEPT, "A",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_BACK,   "B",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_X,      "X",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_Y,      "Y",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	/* On the top edge, side by side: L1 and R1 outside, L2 and R2 inside
	 * them */
	{ IN_L1,     "L1",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_R1,     "R1",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_L2,     "L2",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_R2,     "R2",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	/* The sticks, pressed: drawn as the stick, its name on it */
	{ IN_L3,     "L3",     DEV_CAP_STICK,    DEV_ICON_NONE, 0 },
	{ IN_R3,     "R3",     DEV_CAP_STICK,    DEV_ICON_NONE, 0 },
	/* Small blank keys in the front's top corners, nearly square, the words
	 * printed on the body beside them: the glyph is the word, and the
	 * closest cap a glyph has is the round blank key, as the R36S's */
	{ IN_SELECT, "SELECT", DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_START,  "START",  DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	/* Two pills on the top edge, - and + on them, not a rocker */
	{ IN_VOLUP,  "VOL+",   DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
	{ IN_VOLDN,  "VOL-",   DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
	/* A pill on the top edge, the power mark on it */
	{ IN_POWER,  "POWER",  DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
};

/* The RK3326's two sensors, as the R36S's (r36s_buttons.h): the same chip */
static const char *const r36h_zones[] = { "soc-thermal", "gpu-thermal", NULL };

#endif
