/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * A USB port that is a host by default (the R36S's: ZyperOS's src/usbport.h,
 * plastron's usbrole with ROLE=host), as usbdrive keeps it while the card is
 * the computer's, and what says its cable came out.
 *
 * The hold. usbrole makes such a port a computer's USB device only while
 * the process whose id is in its request (/run/usbrole/device) lives, and a
 * host again, its 5 V on, once no computer's session is on it. ZyperOS's
 * File Transfer holds it; Flash Drive's way in from there hands that hold to
 * launch.sh as the launcher leaves (its usbport_hand_over), and launch.sh
 * becomes usbdrive in place (exec), so the port stays a device all the way.
 * usbdrive writes the request again with its own id as it starts, and lets
 * it go once the drive is unbound at the end, as File Transfer's close does
 * (the link off first, then the hold).
 *
 * The cable. Such a port reads no power coming in, and while it is a device
 * its controller's B session is the driver's override (dwc2's role switch,
 * drd.c's dwc2_ovr_bvalid), so a cable pulled out never ends the session:
 * the gadget controller's state stays "configured". dwc2 sets that state to
 * "configured" (the computer's SET_CONFIGURATION, composite.c) and to "not
 * attached" (dwc2_hsotg_disconnect: a bus reset, the session's end, an
 * unbind, a role change), never to "suspended" or "addressed". What a pull
 * does is leave the bus idle, and 3 ms later the controller's suspend
 * interrupt tells the gadget (core_intr.c's dwc2_handle_usb_suspend_intr,
 * once a computer has given it an address), which keeps it in its
 * "suspended" (composite_suspend: the gadget device's attribute, under the
 * controller's device, gadget.N/suspended). A computer that suspends the bus
 * (asleep) sets it too. Rockchip's controller has no power-down mode
 * (dwc2_set_rk_params), and with none a computer that wakes the bus again
 * is not passed on to the gadget, so only a bus reset or an unbind sets it
 * back to 0.
 */
#ifndef USBDRIVE_HOSTPORT_H
#define USBDRIVE_HOSTPORT_H

#include <stdbool.h>

/* usbrole's request `request`, held for process `pid`: written beside and
 * renamed, so usbrole reads it whole, root's alone. False when it could not
 * be written. */
bool hostport_hold(const char *request, long pid);

/* The request removed */
void hostport_let_go(const char *request);

/* The gadget's "suspended" on gadget controller `udc` of `udc_class`
 * (/sys/class/udc): 1 its bus suspended, 0 not, -1 unreadable (no gadget
 * bound, or no such attribute) */
int hostport_suspended(const char *udc_class, const char *udc);

#endif
