/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_USBCABLE_SCREEN_H
#define ZYPEROS_USBCABLE_SCREEN_H

/* The USB cable's list with a computer on it (DESIGN.md 11.99), the one that
 * Quick Settings' USB Cable tile and MENU > USB File Transfer both open. Its
 * rules are src/usbcable.h's. */

#include <stdbool.h>

#include "app.h"
#include "panel.h"
#include "usbcable.h"

/* Whether there is a computer on the cable to choose for, and what the cable
 * does now. Cheap: the port is a few small reads (plat_usb_peer). */
bool usb_cable_here(void);
usbcable_choice usb_cable_now(void);
/* The same as the list's row for it looks (usbcable_face): Developer (SSH)
 * where the port does not charge and SSH has it */
usbcable_choice usb_cable_face_now(void);
/* --quick's word cable: a computer on it, for a host shot */
extern bool g_usb_cable_shot;
/* A choice's name, in the language that is on */
/* Whether a computer on the port charges the battery (its profile, no_charge):
 * where not, the cable that does nothing says Off for Charge Only */
bool usb_cable_charges(void);
const char *usb_cable_name(usbcable_choice c);

/* The list over the shelf, or over `over`'s backdrop with its power rule
 * (quick_over: the sheet at rest under the scrim), and what was chosen done.
 * B, MENU and the cable coming out choose nothing. Files on their way are
 * asked about before anything ends them, and a developer's SSH on the cable
 * before Flash Drive takes it. True when a screen of its own ran or the
 * handheld went off, so what stood under the list is no longer on the
 * screen; false when it can stay as it is. With files_only the list has
 * neither the Developer choice nor the SSH address. */
bool usb_cable_ask(app *a, const menu_style *over, bool files_only);

/* The panel at row `sel` for these facts, for the list and its host shot
 * (--usb-cable N); `ssh`: Developer Mode's SSH address on the cable, NULL none */
void usb_cable_draw(app *a, const usbcable_facts *f, const char *ssh, int sel);

#endif
