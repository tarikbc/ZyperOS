/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_DEVMODE_SCREEN_H
#define ZYPEROS_DEVMODE_SCREEN_H

/* MENU > Developer Mode's page and its SSH on a release image (src/devmode.h,
 * DESIGN.md 11.36): the keys it reads, its rows, and the SSH it keeps up.
 * The code is src/devmode_screen.c. */
#include "app.h"
#include "linebreak.h"
#include "panel.h"

/* What main.c uses of it; each is described where it is defined */
/* The Developer page's rows: SSH over Wi-Fi, Developer Mode, a rule, up to
 * four full-width lines, the legend */
/* SSH over USB's row under it, on every handheld: `usb` 0 or 1, its value;
 * -1 for no row. No Developer
 * Mode row: About's hold turns it off (Tarik, 2026-12-19) */
#define DEV_ROWS     9
#define DEV_LINES    4
#define DEV_LINE     96
#define DEV_ROW_WIFI 0
#define DEV_ROW_USB  1
int dev_rows(menu_row rows[DEV_ROWS], char lines[DEV_LINES][DEV_LINE], bool over_wifi, int usb,
             bool wifi, bool up, const char *ip, const char *name, const char *pw, int nkeys,
             const char *ssh);
/* SSH over USB, as this handheld has it: a port that is a USB host by default
 * kept for a computer (devmode_usb), any other port's cable (devmode_cable).
 * dev_usb_set keeps the choice and follows it at once: off, the link and the
 * port are let go and SSH on the cable ends; File Transfer over the cable
 * keeps its own until it closes. */
bool dev_usb_on(void);
void dev_usb_set(bool on);
/* Quick Settings' SSH tile: both ways at once. On while either is; off turns
 * both off. On turns both on, but leaves SSH over USB off while something
 * else is in a port it would take the power from (the R36S's Wi-Fi adapter,
 * which SSH over Wi-Fi needs). */
bool dev_ssh_any(void);
/* False when SSH over USB was asked for with it and stays off for that */
bool dev_ssh_set_all(bool on);
/* That port empty now, with SSH on over Wi-Fi alone and no radio left for
 * it (the adapter was what came out): SSH over USB is the player's to turn
 * on, and the tile has its name. It is never turned on by itself: it takes the
 * port's power from the adapter that goes in next. */
bool dev_ssh_usb_waits(void);
/* The launcher's start, and Developer Mode turned on or off: the link and
 * the port as the setting says */
void dev_usb_apply(void);
void dev_wifi_say(void);
void dev_usb_say(void);
void dev_usb_later_say(void);
void dev_mode_say(bool on);
/* No Wi-Fi radio seen while SSH over USB is on: the port is a computer's and
 * gives an adapter no 5 V, so one in it cannot show, and turning the switch
 * off is the way to it. False on a port that is no host by default, and where
 * a radio is (of the board's own, say). MENU's Wi-Fi row and the empty home
 * say it. */
bool dev_usb_keeps_wifi_off(void);
/* SSH over USB in the way of a cable to another handheld (Share Games,
 * Multiplayer, the Link Cable): on a port that is a host by default the
 * switch keeps it a computer's (usbport_keep), with no 5 V out, so the other
 * handheld waits for a power that never comes. Any other port goes on with
 * the switch on: usbrole makes it a host for the plug that wants power, the
 * gadget's link put aside first, and the end that is fed has the link the
 * cable needs. */
bool dev_usb_keeps_cable(void);
/* Asked where that cable is the way the player chose, or the only one left,
 * over the shelf or over `over`'s page. True to go on: nothing was in the
 * way, or the switch is off now, as if turned off in Quick Settings; the page
 * then meets the cable as the port says it is a host again. False: left on,
 * and the player goes back. */
bool dev_usb_cable_ask(app *a, const menu_style *over, void *ctx);
/* --port-kept: true for a shot */
extern bool g_dev_port_kept_shot;
/* What to give ssh, zyperos.local or the cable's address while there is no
 * name, while Developer Mode's SSH runs on the cable, for
 * the plug's toast, the USB cable's list and its Flash Drive question; NULL otherwise */
const char *dev_ssh_cable_host(void);
/* SSH here has zyperos.local, Developer Mode's or a development image's: its
 * to start and stop, on its own link */
bool dev_ssh_has_name(void);

#endif
