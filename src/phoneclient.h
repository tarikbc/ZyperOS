/* SPDX-License-Identifier: GPL-3.0-only */
/* A phone's network interface (phonelink.h) once it is there: how it comes
 * up, the DHCP client that asks the phone for an address, and both gone with
 * it. The files of plastron and the kernel alone, so every handheld whose
 * port is a host does it the same (src/device/usbhost.c,
 * src/device/rg35xxsp.c), and tools/phoneclient-check.c runs it on
 * stand-ins.
 *
 * The order of the links, the phone before Wi-Fi, is plastron's DHCP script's
 * (/usr/share/udhcpc/default.script's link_rank). */
#ifndef PHONECLIENT_H
#define PHONECLIENT_H

#include <stdbool.h>

/* `ifname`, still down, given the phone's name (PHONELINK_IF); true when it
 * has it. Everything about a phone's network goes by that name, SSH's rule
 * for the cable among it, so one that did not get it is not brought up. */
bool phoneclient_name(const char *ifname);

/* The phone's link is up: it has a carrier. The kernel lists a route over a
 * link that is down as any other, and does not take it. */
bool phoneclient_linked(void);

/* `ifname`, named and still down, made ready to come up. A route over it
 * counts only while the link has its carrier: a phone may keep its interface
 * when it stops sharing, and what the launcher does about that
 * (phoneclient_gone) waits while a port has the screen, so the kernel itself
 * goes over to Wi-Fi. And no IPv6: the ranks, the name
 * servers and SSH's rules are IPv4's. */
void phoneclient_prepare(const char *ifname);

/* A client for `ifname`, if it has none. The interface's index tells the
 * phone's network now from the one before a replug, whose client may not have
 * noticed yet that it went: that one is ended, as it can get this one no
 * address. A link that went down takes its name servers with it, and one that
 * came back asks for its lease again, which brings them. Asked twice a second
 * at most: a few small reads. */
void phoneclient_follow(const char *ifname);

/* The phone's network is gone: its client ended, and its name server taken
 * out of /etc/resolv.conf, which the client, ended by SIGTERM or stopped by
 * the interface going, leaves there (gone-links says what that did). Asked
 * for a phone that went under a port or a game too, whose launcher is another
 * one now, so the files say whether there is anything to do. */
void phoneclient_gone(void);

#endif
