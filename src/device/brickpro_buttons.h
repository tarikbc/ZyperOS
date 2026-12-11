/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_BRICKPRO_BUTTONS_H
#define ZYPEROS_BRICKPRO_BUTTONS_H

/* The TrimUI Brick Pro's controls as printed (src/device/profile.h), for
 * its profile: the Brick's (src/device/brick_buttons.h), the same caps and
 * marks (MENU shows TrimUI's mark, so it is its word; SELECT a square,
 * START a play triangle; F1 and F2 the two lit pills, brightness), and
 * three more: the two sticks, pressed (L3, R3), and HOME, a pill on the
 * left side under the volume keys, its word on it (TrimUI's views). */

#include "profile.h"

static const dev_button brickpro_buttons[] = {
	{ IN_UP,       "UP",     DEV_CAP_DPAD,     DEV_ICON_NONE,   0 },
	{ IN_DOWN,     "DOWN",   DEV_CAP_DPAD,     DEV_ICON_NONE,   0 },
	{ IN_LEFT,     "LEFT",   DEV_CAP_DPAD,     DEV_ICON_NONE,   0 },
	{ IN_RIGHT,    "RIGHT",  DEV_CAP_DPAD,     DEV_ICON_NONE,   0 },
	{ IN_ACCEPT,   "A",      DEV_CAP_ROUND,    DEV_ICON_NONE,   0 },
	{ IN_BACK,     "B",      DEV_CAP_ROUND,    DEV_ICON_NONE,   0 },
	{ IN_X,        "X",      DEV_CAP_ROUND,    DEV_ICON_NONE,   0 },
	{ IN_Y,        "Y",      DEV_CAP_ROUND,    DEV_ICON_NONE,   0 },
	{ IN_L1,       "L1",     DEV_CAP_SHOULDER, DEV_ICON_NONE,   0 },
	{ IN_R1,       "R1",     DEV_CAP_SHOULDER, DEV_ICON_NONE,   0 },
	{ IN_L2,       "L2",     DEV_CAP_SHOULDER, DEV_ICON_NONE,   0 },
	{ IN_R2,       "R2",     DEV_CAP_SHOULDER, DEV_ICON_NONE,   0 },
	/* The sticks, pressed: drawn as the stick, its name on it */
	{ IN_L3,       "L3",     DEV_CAP_STICK,    DEV_ICON_NONE,   0 },
	{ IN_R3,       "R3",     DEV_CAP_STICK,    DEV_ICON_NONE,   0 },
	{ IN_SELECT,   "SELECT", DEV_CAP_ROUND,    DEV_ICON_SQUARE, 0 },
	{ IN_START,    "START",  DEV_CAP_ROUND,    DEV_ICON_PLAY,   0 },
	{ IN_MENU,     "MENU",   DEV_CAP_ROUND,    DEV_ICON_NONE,   0 },
	{ IN_BRIGHTDN, "F1",     DEV_CAP_PILL,     DEV_ICON_NONE,   0 },
	{ IN_BRIGHTUP, "F2",     DEV_CAP_PILL,     DEV_ICON_NONE,   0 },
	{ IN_VOLUP,    "VOL+",   DEV_CAP_PILL,     DEV_ICON_NONE,   0 },
	{ IN_VOLDN,    "VOL-",   DEV_CAP_PILL,     DEV_ICON_NONE,   0 },
	/* A pill as the volume keys, "HOME" printed on it */
	{ IN_HOME,     "HOME",   DEV_CAP_PILL,     DEV_ICON_NONE,   0 },
	{ IN_POWER,    "POWER",  DEV_CAP_ROUND,    DEV_ICON_NONE,   0 },
};

#endif
