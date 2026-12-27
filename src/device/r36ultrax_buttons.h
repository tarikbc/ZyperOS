/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36ULTRAX_BUTTONS_H
#define ZYPEROS_R36ULTRAX_BUTTONS_H

/* The R36 Ultra X's controls as printed (src/device/profile.h), from photos
 * of a clear green one: the R36S's keys and words, but SELECT, START and FN
 * are pills, FN under and between the other two, and its MENU. */

#include "profile.h"

static const dev_button r36ultrax_buttons[] = {
	{ IN_UP,     "UP",     DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_DOWN,   "DOWN",   DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_LEFT,   "LEFT",   DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	{ IN_RIGHT,  "RIGHT",  DEV_CAP_DPAD,     DEV_ICON_NONE, 0 },
	/* A right, B bottom, X top, Y left, the letters on the caps */
	{ IN_ACCEPT, "A",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_BACK,   "B",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_X,      "X",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	{ IN_Y,      "Y",      DEV_CAP_ROUND,    DEV_ICON_NONE, 0 },
	/* In one row on the back, L1 and R1 outside, the names moulded on them */
	{ IN_L1,     "L1",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_R1,     "R1",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_L2,     "L2",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	{ IN_R2,     "R2",     DEV_CAP_SHOULDER, DEV_ICON_NONE, 0 },
	/* The sticks, pressed: drawn as the stick, its name on it */
	{ IN_L3,     "L3",     DEV_CAP_STICK,    DEV_ICON_NONE, 0 },
	{ IN_R3,     "R3",     DEV_CAP_STICK,    DEV_ICON_NONE, 0 },
	{ IN_SELECT, "SELECT", DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
	{ IN_START,  "START",  DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
	{ IN_MENU,   "FN",     DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
	/* One part with two ends, a dial on the left side: up and down */
	{ IN_VOLUP,  "VOL+",   DEV_CAP_ROCKER,   DEV_ICON_NONE, 0 },
	{ IN_VOLDN,  "VOL-",   DEV_CAP_ROCKER,   DEV_ICON_NONE, 0 },
	{ IN_POWER,  "POWER",  DEV_CAP_PILL,     DEV_ICON_NONE, 0 },
};

/* The RK3326's two sensors, as the R36S's (r36s_buttons.h): the same chip */
static const char *const r36ultrax_zones[] = { "soc-thermal", "gpu-thermal", NULL };

#endif
