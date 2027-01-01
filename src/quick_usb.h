/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_QUICK_USB_H
#define ZYPEROS_QUICK_USB_H

#include "quick.h"
#include "usbpower.h"

/* Read the same live policy in Settings and Quick Settings. */
usbpower_control usb_accessories_read(usb_power *power);
bool usb_accessories_set(app *a, bool on, const menu_style *over);
void usb_auto_message(app *a);
void quick_usb_preview(app *a, const char *pose);

#endif
