/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_TOASTART_H
#define ZYPEROS_TOASTART_H

/* The drawings a toast carries (src/toast.h), from design/pixel/color by
 * design/tools/pixelart.py into src/toastart_pixels.h */

#include "toast.h"

typedef enum {
	TOASTART_NONE,
	TOASTART_HOT,
	TOASTART_BATTERY_LOW,
	TOASTART_TROPHY,
	TOASTART_FLOPPY,
	TOASTART_SPEED,
	TOASTART_DISK,
	TOASTART_LINK,
	TOASTART_LINK_LOST,
	TOASTART_STICK,
	TOASTART_WIFI_3,
	TOASTART_HANDHELD,
	TOASTART_PAD,
	TOASTART_CASSETTE,
	TOASTART_TV,
	TOASTART_CAMERA,
	TOASTART_CARD,
	TOASTART_CABLE,
	TOASTART_CHECK,
	TOASTART_SD,
	TOASTART_S_OK,
	TOASTART_S_NO,
	TOASTART_S_WARN,
	TOASTART_COUNT
} toastart_id;

/* The drawing, NULL for TOASTART_NONE. `gray` is the same one without its
 * colors: something not won yet, or off. */
const toast_art *toastart(toastart_id id, bool gray);

#endif
