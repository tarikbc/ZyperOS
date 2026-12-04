/* SPDX-License-Identifier: GPL-3.0-only */
/* The R36S: the GKD Pixel 2's device file (src/device/pixel2.c), whose RK3326,
 * RK817, Panfrost and DRM handover it shares, with what tells the two apart
 * (docs/devices/r36s.md, "The hardware"):
 *
 * - its folder on the card, .userdata/r36s;
 * - its keys and its two sticks, its profile's table (src/device/
 *   r36s_input.h): the A cap BTN_EAST and the B cap BTN_SOUTH (the Pixel 2's
 *   the other way round), FN BTN_MODE, L2 and R2 plain keys (it has no
 *   light that can flash four levels for them), the left stick the d-pad, the right
 *   one its own four, their clicks L3 and R3;
 * - no headphone jack read (RK_JACK 0): the jack's line (gpio2 PC6) reads
 *   high with headphones in and with none, at the start and through plugs in
 *   and out, its interrupt never counted (my R36S-V21 on test.8 and
 *   test.9, 2026-12-01; R36S-V12 read it the same, 2026-11-26), and the
 *   stock firmware reads no jack either. A switch that never moves would
 *   only say "no headphones" with headphones in, so there is none: no
 *   headphones in the status bar, the speaker's volume window. The output
 *   stays held at HP (plastron's board/r36s etc/default/jackswitch), which
 *   plays the speaker and the headphones both (docs/devices/r36s.md,
 *   "Sound");
 * - its charger: the DC port, which its stock device tree watches on a GPIO
 *   of its own (the BSP charger's dc_det_gpio, gpio0 PB3, high with a
 *   charger in) and the RK817's plug-in bit does not follow. plastron's tree
 *   makes that line a gpio-charger, dc-charger, whose online is the cable
 *   (RK_DC_ONLINE): for the status bar's charging, the charging screen and
 *   the power-off onto it (docs/devices/r36s.md, "Charging");
 * - its levels (RK_LEVELS_H, src/device/r36s_levels.h): the volume's windows
 *   for a speaker on the headphone output through an amplifier of its own,
 *   the top where distortion began on my V21; its profile's four boost
 *   cells come from there too.
 *
 * Its panel scans 640x480 as it is seen, so pixel2.c's turn, which follows
 * the panel's mode, is none here. Nothing in this file was run on an R36S
 * yet: the key codes are the device tree's, not measured (evtest on a real
 * one says; docs/devices/r36s.md, "For a tester"). */
#define RK_ID            "r36s"
#define RK_DC_ONLINE     "/sys/class/power_supply/dc-charger/online"
#define RK_LEVELS_H      "r36s_levels.h"
#define RK_JACK          0

#include "pixel2.c"

/* ---- the OTG port (src/usbport.h) ----------------------------------------
 *
 * A USB host by default, as ArkOS, dArkOSRE-R36 and ArkOS4Clone have it: a
 * USB Wi-Fi adapter (the R36S has no Wi-Fi of its own) works on a plain
 * USB-C to USB-A adapter with no question and no setting, and it charges from
 * its DC port. USB pads and drives would need USB HID and usb-storage, which
 * its kernel, the Pixel 2's (board/px2/linux.config), leaves out on both.
 * Its board agrees: the OTG port's CC lines say "source" (test.2 fed a Mac
 * that took the sink side) and nothing reads an ID pin. plastron's usbrole
 * holds it a host (board/r36s's etc/default/usbrole, ROLE=host) and makes it
 * a computer's device only while File Transfer over the cable or the Link
 * Cable holds it.
 *
 * While it is held, a computer is what the computer did to the gadget, the
 * controller's state (usbport_udc_peer, src/udcpeer.h): its PHY's otg-port
 * is off in every tree it has and its RK817 reads no power there (test.3,
 * 2026-11-28). Each change is said in the log with the kernel's clock, to
 * read beside its lines (sd/r36s/device.sh).
 *
 * And File Transfer says which cable: a USB-A to USB-C one from the computer,
 * whose A end always gives power and never asks a C port's CC lines (a USB-C
 * to USB-C cable meets the R36S's "source" and the Mac waits as a sink). */
#include "usbport.h"

const usb_port *plat_usb_port(void)
{
	static const usb_port port = { true, usbport_udc_peer, S_XFER_CABLE_A_TO_C };

	return &port;
}
