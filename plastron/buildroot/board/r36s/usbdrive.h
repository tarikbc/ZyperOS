/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * The R36S's facts for plastron's usbdrive (package/usbdrive/src/device.h
 * includes this file alone; usbdrive.mk names it for ZYDEV_ID r36s).
 *
 * Its games partition is the card's third (datapart, as on the Pixel 2) and
 * its gadget is the Pixel 2's px2 (board/px2's S40usbgadget makes it on this
 * image too). Its panel scans 640x480 landscape, so ZyperOS's pictures are
 * not turned. Its OTG port is a USB host by default (etc/default/usbrole,
 * ROLE=host): usbdrive holds it for the computer as File Transfer does, and
 * the port reads no power coming in (the PHY's B-valid and the RK817 follow
 * the DC side: docs/devices/r36s.md, "What the port can tell"), so the
 * cable's end is the gadget's bus suspended (hostport.h). Its joypad sends
 * BTN_EAST for the A cap, BTN_SOUTH for the B cap and BTN_MODE for FN
 * (ZyperOS's src/device/r36s_input.h).
 */
#define DEV_PART       "/dev/mmcblk0p3"
#define DEV_PART_STAT  "/sys/class/block/mmcblk0p3/stat"
#define DEV_GADGET     "/sys/kernel/config/usb_gadget/px2"
#define DEV_VBUS_IN    NULL
#define DEV_INQUIRY    "ZyperOS R36S card"
#define DEV_TURNED     false
#define DEV_PORT_HOLD  "/run/usbrole/device"
#define DEV_KEY_A      BTN_EAST
#define DEV_KEY_B      BTN_SOUTH
#define DEV_KEY_FN     BTN_MODE
