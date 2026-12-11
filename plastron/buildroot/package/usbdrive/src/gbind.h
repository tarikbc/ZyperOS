/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef USBDRIVE_GBIND_H
#define USBDRIVE_GBIND_H

#include <stdbool.h>

/* The gadget bound to its controller, or let go, for the drive's export.
 *
 * Where the board's USB controller has one owner (plastron's usbrole with
 * LINK_GADGET in its defaults: the TrimUI Brick's, the Smart Pro's), that
 * program alone writes the gadget's UDC file: two writers following the
 * cable's power on their own clocks met inside each other's writes
 * (2026-12-05). There this asks it, through its folder (`owner`, the
 * launcher's src/linkowner.h has the files): "on" or "off", "<verb> <plug>
 * <id>" in linkreq, written whole, and waits for its state line (link) to
 * name the id as done, woken by the line's rename, never by a clock. The
 * gadget's configuration is edited only once it says the unbind is done.
 *
 * With no owner (NULL: the Pixel 2, the R36S), the UDC file written here, as
 * before. `say` logs a line (its fmt takes one %s). */
bool gb_bind(const char *gadget, const char *udc, const char *owner, bool on,
             void (*say)(const char *fmt, const char *arg));

#endif
