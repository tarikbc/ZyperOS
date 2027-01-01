/* SPDX-License-Identifier: GPL-3.0-only */
/* The USB port's two questions, apart from platform.h so src/usblink.c and
 * its check need no SDL. The device files answer them. */
#ifndef USBPEER_H
#define USBPEER_H

#include <stdbool.h>
#include <stddef.h>

#include "linksteps.h"
#include "usbpower.h"

/* What is on the other end of the USB port, for USB's charge-only rule
 * (src/usblink.h): the PHY tells a computer's port (SDP, CDP) from a wall
 * charger (DCP) by itself, with the link unbound. UNKNOWN on a device whose
 * link is not the launcher's to bind (the Brick), which then keeps its own. */
typedef enum {
	USB_PEER_UNKNOWN = -1,
	USB_PEER_NONE,       /* nothing, or a host cable (a DAC, an adapter) */
	USB_PEER_CHARGER,    /* power only */
	USB_PEER_COMPUTER    /* a data port: the question is asked */
} usb_peer;
usb_peer plat_usb_peer(void);   /* optional: USB_PEER_UNKNOWN */
/* The USB link to a computer (the gadget bound to the controller): op 1
 * binds it, 0 lets it go, 2 lets it go and binds it again (a fresh link, as
 * a new plug needs), -1 only asks. True when it is bound, or will be once
 * the work asked is done: it never waits on the controller (gadget.h), the
 * work goes on in the background and is said in the log. A device whose
 * link is always on says true. */
bool plat_usb_link(int op);   /* optional: true, always on */
/* Developer Mode as usblink has it (usblink_developer), told wherever it can
 * change: a board whose link has an owner of its own (linkowner.h) keeps a
 * computer's link bound by it while this is on, a game's replug too */
void plat_usb_developer(bool on);   /* optional: nothing */
/* Whether the controller says a computer configured the link: 1, 0, or -1
 * where it cannot tell (the TrimUI Brick's state says "configured" through
 * unplugs and chargers) */
int plat_usb_configured(void);   /* optional: -1 */
/* What the device can tell of the cable's link, for File Transfer's steps
 * (linksteps.h): the computer, the controller, usb0's carrier and the
 * computer's address there. While the computer has no address it is asked
 * for one (an ARP request, by sending it a datagram), at most once a second.
 * False on a device that cannot tell, which shows no steps. A few small
 * reads: the screen asks five times a second. */
bool plat_cable_sense(link_sense *out);   /* optional: false */
/* plastron's usbrole and the launcher (usbpower.h): its state now, and Power
 * It for a plug. False on a device without usbrole (the Brick). */
bool plat_usb_power(usb_power *out);   /* optional: false */
bool plat_usb_power_grant(unsigned plug);   /* optional: false */
/* MENU > USB Accessories for usbrole: true for Automatic (usbpower_mode) */
bool plat_usb_power_mode(bool automatic);   /* optional: false */
/* Demand-driven host mode toggle (ROLE=demand, usbpower_demand) */
bool plat_usb_host_demand(bool on);         /* optional: false */
/* The handheld has Wi-Fi of its own, even when its chip appears on the
 * same USB bus as an adapter. Hide the accessory switch on that board. */
bool plat_usb_internal_radio(void);         /* optional: built-in Wi-Fi in the profile */
/* The USB data lines terminate at an internal radio, with no external
 * data socket. A built-in radio alone does not imply this. */
bool plat_usb_radio_only(void);             /* optional: false */
/* A phone's USB tethering on the port (phonelink.h): true while a phone's
 * network interface is there, its name in `ifname` and its IPv4 address in
 * `ip` once the phone gave one (else ""). With `act`, for the plug the
 * player answered Phone, it is renamed, brought up and a lease asked for as
 * it comes, and the lease's client goes with it; without, it is only looked
 * at. False with none, and on a device whose port is never a host (the
 * Brick). */
bool plat_phone_link(bool act, char *ifname, size_t in, char *ip, size_t n);   /* optional: false */
/* The device the port powers is an iPhone (or an iPad), which shares its
 * network only with a computer it trusts */
bool plat_usb_iphone(void);   /* optional: false */
/* The image can pair with an iPhone (plastron's package/usbmuxd), so its
 * Personal Hotspot is a way online as a phone's USB tethering is */
bool plat_iphone_net(void);    /* optional: false */
/* Pair with the iPhone on the port (on), which asks it "Trust This
 * Computer?", or be done with it. Safe to ask again: what already runs is
 * left alone, and it starts once for each iPhone. */
void plat_iphone_pair(bool on);   /* optional: nothing */
/* The player's answer for the iPhone on the port, kept in memory while it
 * stays there, for the launcher that starts after a port: 1 to go online
 * through it, 0 not, -1 not asked at this plug. plat_iphone_pair(false)
 * forgets it. */
int plat_iphone_answered(void);        /* optional: -1 */
void plat_iphone_answer(bool yes);     /* optional: nothing */
/* The device the port powers is another ZyperOS handheld (phonelink.h's
 * phonelink_is_handheld): the Link Cable's other end, never asked about as
 * a phone */
bool plat_usb_handheld(void);   /* optional: false */
/* The Link Cable's joiner on the USB-C cable (src/link.h): while `on`, this
 * handheld's own cable address (plat_cable_addr, USB File Transfer's
 * gadget's, which a development image's Developer Mode binds at boot and
 * which stays on usb0 after any File Transfer) is taken off and not put
 * back, since should the other one's gadget have the same block (cableid.h:
 * about one pair in 16,256), a joiner with that address its own sends its
 * hello and its game's connection to itself. Off puts it back
 * where the gadget is bound. Nothing on a device with no such address. */
void plat_cable_join(bool on);   /* optional: nothing */

#endif
