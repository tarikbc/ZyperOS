/* SPDX-License-Identifier: GPL-3.0-only */
/* The Bluetooth screen, minus the screen.
 *
 * State and row building only. This file must never include SDL: a build
 * function has to be callable with no renderer and no device, and
 * tools/menu-check.c links it directly to prove it. The first version of this
 * screen built its rows inside main.c, which meant nothing could check them.
 *
 * The half that needs a screen - bt_screen - stays in main.c, the same split
 * wifi_menu.h describes.
 */
#ifndef ZYPEROS_BT_MENU_H
#define ZYPEROS_BT_MENU_H

#include "bt.h"
#include "menu.h"

typedef struct {
	bt_device dev[BT_MAX];
	int       n;
	int       cursor;      /* index into dev, not into the built rows */
	int       top;         /* first device shown, for a list that scrolls */
	unsigned char id[BT_MAX];  /* which device each is, kept by its address (menu_ids_keep) */
	bt_state  state;
	bool      scanning;
	char      note[96];    /* what just happened; empty for the key legend */
	char      vals[BT_MAX][32];
} bt_ui;

/* Rows are: the on/off toggle, the devices, a rule, then a footer. `max` is
 * the size of `out`; the device list is truncated rather than overrunning it. */
int bt_menu_build(const bt_ui *u, menu_row *out, int max, int visible);

/* `n` devices in the list's place, read again every two seconds: `sel`, the
 * cursor (0 the toggle, then the devices), goes with its device, so A pairs
 * and X forgets the one the player chose. Its place, kept where the device
 * is gone; the toggle stays the toggle. */
int bt_menu_list(bt_ui *u, const bt_device *dev, int n, int sel);

/* The cursor `sel` in the list as it is: u->cursor, and u->top so that the
 * window of `visible` devices has it. The built row it is on, 0 the toggle,
 * which is drawn over every window. */
int bt_menu_place(bt_ui *u, int sel, int visible);

/* When the switch's new setting is saved. Built-in Bluetooth: before the
 * stack's start and whatever comes of it, for launch.sh to try again at the
 * next boot. A USB adapter's: once it has switched. Asked before the switch
 * (`done` false) and after it. */
bool bt_pref_now(bool usb, bool done, bool switched);

/* The footer text for the current cursor: what just happened if anything did,
 * otherwise what the buttons do HERE. A pairs a device that is only in range
 * and connects one already bonded, and X has nothing to forget until it is -
 * so a fixed legend would be wrong two rows out of three. */
const char *bt_menu_footer(const bt_ui *u);

#endif
