/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_DESKCABLE_H
#define ZYPEROS_DESKCABLE_H

/* Desk mode's stand-in USB cable, for a computer to open USB File Transfer
 * as a Pixel 2 does: ZYPEROS_DESK_CABLE names a folder that stands in for
 * the handheld's files, and the platform's cable calls (src/device/brick.c's,
 * the host build's device file) come here. In the folder:
 *
 *   radio                internal for a board without an external data socket
 *   peer                 computer, charger or none (the port's PHY)
 *   udc/fake.udc/state   the controller's state ("configured" ...)
 *   udc/fake.udc/soft_connect
 *   gadget/UDC           the gadget's UDC: "fake.udc" when bound
 *   net/usb0/carrier     1 once the computer opened its network
 *   address              1 once it answers at its address
 *   own                  0 until usb0 has the handheld's own address (no
 *                        file: it has it), which the network thread gives it
 *   answers              1: the computer answers an ARP request
 *   radio                none: no Wi-Fi adapter seen (no file: there is one)
 *
 * And for a worn profile whose port is a host by default (the R36S's,
 * src/usbport.h), usbport's folders, so its hold and its peer run as on the
 * handheld with a stand-in usbrole beside it (tools/usbmode-check.py):
 *
 *   usbrole/state        usbrole's observed power and capability
 *   usbrole/host         requested accessory power (on/off)
 *   usbrole/device       the launcher's hold, usbrole's request
 *   usb_role/<sw>/role   the role switch: host, or device once usbrole took the hold
 *   bus/                 the USB bus's devices: none, the port free for a cable
 *
 * There the `peer` file is not read: the port's peer is the controller's
 * state in udc/ while the port is held, and nothing is known while it is
 * not, as on the R36S.
 *
 * ZYPEROS_DESK_CABLE_DELAY_MS makes each controller write that slow (hwput's
 * child waits it out first). The writes are hwput's and the link gadget.h's,
 * the device's own code: only the files are not. Host only (mk/native.mk). */

#include <stdbool.h>
#include <stddef.h>

#include "../linksteps.h"
#include "../usbpeer.h"

/* Whether ZYPEROS_DESK_CABLE names a folder; its first call also points
 * usbport's folders into it (usbport_set_dirs) */
bool     deskcable_on(void);
bool deskcable_power(usb_power *out);
bool deskcable_demand(bool on);
bool deskcable_mode(bool automatic);
bool     deskcable_link(char *addr, size_t n);
usb_peer deskcable_peer(void);
bool     deskcable_usb_link(int op);
int      deskcable_configured(void);
bool     deskcable_sense(link_sense *o);
void     deskcable_reconnect(void);
bool     deskcable_no_radio(void);
/* Whether usb0 has the handheld's own address */
bool     deskcable_own_addr(void);

#endif
