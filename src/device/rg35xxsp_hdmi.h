/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RG35XXSP_HDMI_H
#define ZYPEROS_RG35XXSP_HDMI_H

/* The RG35XX SP's mini-HDMI port, and which display the picture is on.
 *
 * The H700's display engine has two pipes: mixer0 into tcon-lcd0 and the
 * panel (connector DSI-1, ROCKNIX's 0155 names the RGB panel so), mixer1
 * into tcon-tv0 and the DesignWare HDMI controller (HDMI-A-1), both on the
 * display card (card1; card0 is panfrost). The kernel has had the HDMI half
 * since plastron's 0002 patch.
 *
 * Every program that draws here - SDL's KMSDRM in the launcher, Diatom
 * (diatom/port/pixel2.c, kms_find), the launcher's displayback - takes the
 * FIRST CONNECTED connector. So the picture is moved between the panel and a
 * TV in one place, the kernel: with a TV on the port the panel's connector is
 * forced off through its sysfs status, and the TV is the only connected
 * display there is; without one the panel's is forced on again, as it has no
 * hotplug pin to be detected by. device.sh's device_display does that before
 * Diatom and the launcher start (sd/rg35xxsp/device.sh); this file only
 * notices a TV coming or going and tells the launcher, which hands over
 * (plat_display_changed, src/platform.h) so that both start again on the
 * other display.
 *
 * The kernel says when: a hotplug on the DRM card is a uevent on the
 * kobject netlink (SUBSYSTEM=drm, HOTPLUG=1), after the connector's status
 * in sysfs has been updated. The socket is polled with the input, so a TV
 * plugged in wakes the shelf. No udev in this image (plastron's
 * libudev-zero is for SDL alone), and none is needed for one message.
 *
 * rg35xxsp_hdmi_uevent_is_hotplug is pure, for tools/outmode-check.c. */
#include <stdbool.h>
#include <stddef.h>

/* A kobject uevent, as the kernel sends it on NETLINK_KOBJECT_UEVENT:
 * "ACTION@DEVPATH" and then KEY=VALUE strings, each ending in a NUL. True
 * for a DRM hotplug: SUBSYSTEM=drm with HOTPLUG=1. A message from udevd
 * ("libudev" header) is never one: only the kernel's group is joined. */
bool rg35xxsp_hdmi_uevent_is_hotplug(const char *buf, size_t len);

/* The connectors' sysfs folders, found once (rg35xxsp_hdmi_open): the
 * HDMI port's (card1-HDMI-A-1) and the panel's (card1-DSI-1), each "" if
 * the card has none. */
typedef struct {
	char hdmi[320];
	char panel[320];
	char card[32];           /* the DRM primary node of both connectors */
	int  uevent_fd;          /* -1 until opened */
} rg35xxsp_hdmi;

/* Finds both connectors under /sys/class/drm and opens the uevent socket.
 * False when the card has no HDMI connector (a kernel without the HDMI
 * half): then nothing here ever says a TV came. */
bool rg35xxsp_hdmi_open(rg35xxsp_hdmi *h);
/* The HDMI port's status as the kernel last detected it: true for
 * "connected" */
bool rg35xxsp_hdmi_tv_plugged(const rg35xxsp_hdmi *h);
/* The panel forced off (its status reads "disconnected"): the picture of
 * this start is on the TV */
bool rg35xxsp_hdmi_panel_off(const rg35xxsp_hdmi *h);
/* Every queued uevent read; true if one was a DRM hotplug. Never blocks. */
bool rg35xxsp_hdmi_hotplug_seen(rg35xxsp_hdmi *h);

#endif
