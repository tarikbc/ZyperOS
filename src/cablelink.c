/* SPDX-License-Identifier: GPL-3.0-only */
/* One USB-C cable between two handhelds, each end's part (src/cablelink.h) */
#include "cablelink.h"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

#include "cableid.h"
#include "db.h"
#include "platform.h"
#include "usblink.h"

void cablelink_look(cable_look *out)
{
	memset(out, 0, sizeof *out);
	out->known = plat_usb_power(&out->power) && out->power.known;
	out->peer = plat_usb_peer();
}

bool cablelink_host_up(void)
{
	usblink_for_transfer();
	usblink_skip_ask();
	return plat_usb_link(-1);
}

void cablelink_host_down(void) { usblink_after_transfer(db_dev()); }

bool cablelink_host_addr(char *own, unsigned on, char *other, unsigned pn)
{
	const cable_id *id = plat_cable_id();
	struct ifaddrs *all, *p;
	bool there = false;

	if (on) own[0] = '\0';
	if (pn) other[0] = '\0';
	if (!id || !id->addr[0] || !id->peer[0] || getifaddrs(&all) != 0) return false;
	for (p = all; p && !there; p = p->ifa_next) {
		char addr[INET_ADDRSTRLEN];

		if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET) continue;
		if (!inet_ntop(AF_INET, &((struct sockaddr_in *)(void *)p->ifa_addr)->sin_addr, addr, sizeof addr))
			continue;
		there = !strcmp(addr, id->addr);
	}
	freeifaddrs(all);
	if (!there) return false;
	snprintf(own, on, "%s", id->addr);
	snprintf(other, pn, "%s", id->peer);
	return true;
}

bool cablelink_join_start(const char *who)
{
	usb_power p;
	bool ok;

	if (!plat_usb_power(&p) || !p.known) {
		fprintf(stderr, "%s: no usbrole state: the port cannot be the host for the cable\n", who);
		return false;
	}
	if (p.host) {
		ok = true;
	} else if (!p.plug || !p.ask) {
		fprintf(stderr, "%s: the port may not be the host (plug %u ask=%d vbus=%d): "
		        "power comes in, or nothing wants it\n", who, p.plug, p.ask, p.vbus);
		return false;
	} else {
		fprintf(stderr, "%s: the port the host for plug %u, for the cable\n", who, p.plug);
		ok = plat_usb_power_grant(p.plug);
	}
	/* This one's own cable address (USB File Transfer's, Developer Mode's)
	 * goes while it joins: should the host's cable network be the same
	 * block as its own, nothing sent to the other one ever leaves it */
	if (ok) plat_cable_join(true);
	return ok;
}

int cablelink_join_poll(const char *who, char *addr, unsigned n, char *host, unsigned hn,
                        cablelink_stand_in stand_in)
{
	static unsigned at;
	static char said[64];
	unsigned now = plat_now_ms();
	char ifn[16] = "", ip[32] = "", line[64];
	usb_power p = { 0 };
	bool net;

	if (at && now - at < 500u) return 0;
	at = now ? now : 1;
	if (stand_in) return stand_in(addr, n, host, hn);
	if (plat_usb_power(&p) && p.known && !p.host && !(p.plug && p.ask)) {
		fprintf(stderr, "%s: the port no longer gives power (plug %u ask=%d pin=%d vbus=%d)\n", who, p.plug, p.ask,
		        p.pin, p.vbus);
		said[0] = '\0';
		return -1;
	}
	net = plat_phone_link(true, ifn, sizeof ifn, ip, sizeof ip);
	snprintf(line, sizeof line, "%s %s %s", p.known && p.host ? "host" : "asked", net ? ifn : "-",
	         ip[0] ? ip : "-");
	if (strcmp(line, said)) {
		snprintf(said, sizeof said, "%s", line);
		fprintf(stderr, "%s: the cable: the port %s, the other's network %s, this end's address %s\n", who,
		        p.known && p.host ? "the host" : "asked to be the host", net ? ifn : "not seen yet",
		        ip[0] ? ip : "none yet");
	}
	if (!net || !ip[0]) return 0;
	/* The lease's own address and its other end, from the interface: the
	 * address alone can be the last network's while the new lease comes */
	if (!cableid_if_peer(ifn, addr, n, host, hn)) return 0;
	return 1;
}

void cablelink_join_end(void) { plat_cable_join(false); }

bool cablelink_out(const char *who, bool host)
{
	static unsigned at;
	static bool was;
	unsigned now = plat_now_ms();
	usb_power p = { 0 };
	bool known;

	if (at && now - at < 200u) return was;
	at = now ? now : 1;
	known = plat_usb_power(&p) && p.known;
	if (host) {
		was = known && !p.vbus;
		if (was)
			fprintf(stderr, "%s: no power comes in on the port any more (plug %u vbus=%d)\n", who, p.plug, p.vbus);
	} else if (known && !p.host && !(p.plug && p.ask)) {
		fprintf(stderr, "%s: the port no longer gives power (plug %u ask=%d pin=%d vbus=%d)\n", who, p.plug, p.ask,
		        p.pin, p.vbus);
		was = true;
	} else {
		char ifn[16] = "", ip[32] = "";

		/* With no address it is another one than was joined: the plug was
		 * out and in again between two looks, and what had the first one's
		 * address has lost it */
		was = !plat_phone_link(false, ifn, sizeof ifn, ip, sizeof ip) || !ip[0];
		if (was) fprintf(stderr, "%s: the other's network on the cable went\n", who);
	}
	return was;
}
