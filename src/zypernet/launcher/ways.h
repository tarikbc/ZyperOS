/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPERNET_WAYS_H
#define ZYPERNET_WAYS_H

/* The ways to the other player, and the one that a session holds: the Wi-Fi
 * network that the handheld has joined, its own hotspot, a network that one of
 * two handhelds makes for the other one, or the USB cable. One
 * place opens it, watches it and lets it go, for a browser and for another
 * handheld.
 *
 * No SDL and no system call here. What is done goes through zn_way_calls, which
 * device.c fills with the real ones and tools/zypernet/seats-check.c with
 * fakes that write down the order they were asked in. */

#include <stdbool.h>
#include <stddef.h>

#include "../../sharecable.h"
#include "../../webway.h"
#include "near.h"
#include "session.h"

/* ---- which one ---------------------------------------------------------- */

/* How a browser can reach the handheld now: the cable when a computer is on
 * it, else the network (`net_joined`: it has an address there), else the
 * hotspot when an adapter is in, else none. The Pixel 2 has one port, so the
 * cable and the radio are never both, and a computer that is there is the one
 * the player means. */
zn_way zn_way_now(bool adapter_in, bool computer_on_cable, bool net_joined);

/* On a joined network, the way that the player took there last (`last`): the
 * hotspot when that is it and an adapter can make it, for a network that keeps
 * phones apart; else `now`, zn_way_now's */
zn_way zn_way_choose(zn_way now, zn_way last, bool adapter_in);

/* The way last taken on each network, as the settings keep it: a line for
 * each, newest first, "n" (the network) or "h" (the hotspot) and the network's
 * name as the supplicant says it (no line breaks in it), at most ZN_WAYS_MAX,
 * the oldest out first */
#define ZN_WAYS_MAX 8
/* The way last taken on `net` by `list`: the network for one it does not have */
zn_way zn_way_of(const char *list, const char *net);
/* `list` with `net`'s way `way`, first, into `out`: false (and `out` left
 * alone) for a name that cannot be kept (none, a line break in it) */
bool zn_way_put(const char *list, const char *net, zn_way way, char *out, size_t n);

/* ---- the one that is held ----------------------------------------------- */

/* The handheld on its own hotspot (src/captive.h). On the cable it has the
 * device's own address there, on the network the one it was given. */
#define ZN_HOTSPOT_ADDR "10.42.1.1"

typedef enum {
	ZN_PATH_NONE,
	ZN_PATH_COMING,   /* no address on it yet */
	ZN_PATH_UP,       /* `self` is there: a program can bind it */
	ZN_PATH_LOST,     /* it did not come, or went (`why`, for the log) */
} zn_path_state;

/* One way from its start to its end. It can move from one owner to the next
 * with its state, as a match's does across the end of the game before it. */
typedef struct {
	zn_way way;
	zn_path_state state;
	bool peer;        /* to another handheld: no page, so no name */
	char self[48], other[16];   /* `other`: a peer's on the cable, and the host's on its own network */
	bool host;        /* ZN_WAY_OWN: the network is this handheld's */
	bool waits;       /* ZN_WAY_OWN: it was up, went, and comes again (zn_path_again) */
	bool heard, scanning;   /* a scan was begun: the Wi-Fi is owed its end. One runs now. */
	unsigned scan_at;
	const char *why;
	bool named;       /* zyperos.local is there */
	bool held;        /* the hotspot or the cable's link is owed its end */
	unsigned since;   /* the network's join began */
	unsigned looked, name_at;
	/* device.c's */
	webway web;
	sharecable cable;
	unsigned name;
} zn_path;

/* One session and the way it is on: what has it ends both */
typedef struct {
	mp_session session;
	zn_path path;
} mp_room;
#define MP_NO_ROOM ((mp_room){ .session = { .fd = -1, .link = -1, .stage = MP_IDLE }, .path = { .way = ZN_WAY_NONE } })

typedef struct {
	/* The hotspot, which answers a phone's DNS questions; its poll (a
	 * hotspot_state); and its end, which brings the Wi-Fi back */
	bool (*hotspot_start)(zn_path *p);
	int  (*hotspot_poll)(zn_path *p);
	void (*hotspot_stop)(zn_path *p);
	/* The cable's link to a computer, and as it was after */
	void (*cable_up)(zn_path *p);
	void (*cable_down)(zn_path *p);
	/* Whether a program can bind cable_addr now: a look at the cable, which
	 * moves the link's work on (gadget.h: a bind that ended hands usb0 to its
	 * bring-up, off the main thread), then the address on its interface. Asked
	 * at every tick until it says yes. */
	bool (*cable_ready)(void);
	/* The cable to another handheld (src/sharecable.h), moved along: true
	 * with both ends' addresses; and its end */
	bool (*peer_cable)(zn_path *p, char *self, size_t sn, char *other, size_t on);
	void (*peer_cable_end)(zn_path *p);
	/* A network of this handheld's own for the other one: its start, its poll
	 * (a hotspot_state), the same one again after its adapter went
	 * (hotspot_return), and its end, which brings the Wi-Fi back */
	bool (*own_start)(const zn_own *net);
	int  (*own_poll)(void);
	bool (*own_return)(void);
	void (*own_stop)(void);
	/* The guest's part: a Wi-Fi scan for such networks, its poll (1 once it
	 * is over, 0, and below it when it failed) and what it heard; one of them
	 * joined, its poll (1 with this end's address) and, after a scan too, the
	 * Wi-Fi as it was before. `own_addr`: the host's address there. */
	bool (*scan_start)(void);
	int  (*scan_poll)(void);
	int  (*scan_take)(zn_own *out, int max);
	bool (*join_start)(const zn_own *net);
	int  (*join_poll)(char *addr, size_t n);
	void (*join_end)(void);
	const char *own_addr;
	/* Either part's Wi-Fi adapter on a USB port that gives power only when it
	 * is told to (src/usbpower.h, usbpower_match_step): true at each pass while
	 * the network is waited for, false once it is up and at its end */
	void (*own_waits)(bool waits);
	/* The network's address, never the hotspot's own; false while there is
	 * none. No fork (asked a few times a second at most). */
	bool (*net_addr)(char *addr, size_t n);
	/* The handheld's Wi-Fi is being turned on, the hotspot's end giving it
	 * back too: no network can be joined yet */
	bool (*net_turning)(void);
	/* zyperos.local at `addr` (src/mdns.h), probed for first where another
	 * ZyperOS may have it; false when it could not start. Its end leaves a
	 * name alone that was there before. */
	bool (*name_start)(zn_path *p, const char *addr);
	void (*name_poll)(unsigned now);
	void (*name_stop)(zn_path *p);
	/* The handheld's own address on the cable (plat_cable_addr) */
	const char *cable_addr;
} zn_way_calls;

void zn_ways_use(const zn_way_calls *calls);

/* The way asked for, or there already. False when it cannot be, with `why`;
 * close it then too. Takes as long as the hotspot's start, up to two seconds. */
bool zn_path_open(zn_path *p, zn_way way, bool peer, unsigned now);
/* Each pass of the owner's loop. Nothing waits. The hotspot's start, the
 * cable's address, and the network's, which the Wi-Fi may still join again
 * after the hotspot (30 seconds at most); then whether it is still there. On
 * the network another address is a loss too: the program is bound to the old
 * one, and a page cannot follow it. A computer's cable pulled out is none: the
 * page comes back by itself when it is in again. */
zn_path_state zn_path_tick(zn_path *p, unsigned now);
/* A way to another handheld that was up and went, for a match that is held
 * until it is back: it comes again, from here on in zn_path_tick, as it came
 * the first time, with the address that it has then. What was begun for it
 * stays begun. False for one that cannot come again: a network of this
 * handheld's own that failed with its adapter in, and every way to a page. */
bool zn_path_again(zn_path *p, unsigned now);
/* A guest's Wireless, which has picked nobody yet, asked each pass: the
 * networks of hosts that wait go into the list, a scan every few seconds. `p`
 * is on no way until the pick (zn_path_own), and owes the scan's end. */
void zn_path_look(zn_path *p, zn_near *n, unsigned now);
/* This handheld's own network (`host`), or from the look the picked
 * handheld's. False when it cannot be; close it then too. */
bool zn_path_own(zn_path *p, const zn_own *net, bool host, unsigned now);
/* Let go. A second call does nothing. */
void zn_path_close(zn_path *p);

#endif
