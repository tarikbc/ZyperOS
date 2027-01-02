/* SPDX-License-Identifier: GPL-3.0-only */
/* The ways to the other player. See ways.h. */
#include "ways.h"
#include "../../ownnet.h"

#include <stdio.h>
#include <string.h>

zn_way zn_way_now(bool adapter_in, bool computer_on_cable, bool net_joined)
{
	if (computer_on_cable) return ZN_WAY_CABLE;
	if (net_joined) return ZN_WAY_NETWORK;
	return adapter_in ? ZN_WAY_HOTSPOT : ZN_WAY_NONE;
}

zn_way zn_way_choose(zn_way now, zn_way last, bool adapter_in)
{
	return now == ZN_WAY_NETWORK && last == ZN_WAY_HOTSPOT && adapter_in ? ZN_WAY_HOTSPOT : now;
}

/* The line for `net` in `list`: where it starts, NULL for none. A line is
 * its way's letter, the name and a line break (the last one may have none). */
static const char *way_line(const char *list, const char *net, size_t nl)
{
	const char *p = list;

	while (p && *p) {
		size_t len = strcspn(p, "\n");

		if (len == nl + 1 && !memcmp(p + 1, net, nl)) return p;
		p += len;
		if (*p) p++;
	}
	return NULL;
}

zn_way zn_way_of(const char *list, const char *net)
{
	const char *l;

	if (!net || !*net || strchr(net, '\n')) return ZN_WAY_NETWORK;
	l = way_line(list, net, strlen(net));
	return l && *l == 'h' ? ZN_WAY_HOTSPOT : ZN_WAY_NETWORK;
}

bool zn_way_put(const char *list, const char *net, zn_way way, char *out, size_t n)
{
	const char *p = list;
	size_t nl, at;
	int kept = 1;

	if (!net || !*net || strchr(net, '\n') || !out) return false;
	nl = strlen(net);
	if (nl + 3 > n) return false;
	out[0] = way == ZN_WAY_HOTSPOT ? 'h' : 'n';
	memcpy(out + 1, net, nl);
	out[nl + 1] = '\n';
	at = nl + 2;
	/* The others as they were, but this network's old line, newest first,
	 * up to ZN_WAYS_MAX in all and as many as fit */
	while (p && *p && kept < ZN_WAYS_MAX) {
		size_t len = strcspn(p, "\n");

		if (len > 1 && (p[0] == 'h' || p[0] == 'n') && !(len == nl + 1 && !memcmp(p + 1, net, nl))) {
			if (at + len + 2 > n) break;
			memcpy(out + at, p, len);
			out[at + len] = '\n';
			at += len + 1;
			kept++;
		}
		p += len;
		if (*p) p++;
	}
	out[at] = '\0';
	return true;
}

/* ---- the one that is held ----------------------------------------------- */

/* zyperos.local asked again while it would not start: the cable's link comes
 * up a moment after it is bound. On the network the address was there, so
 * nothing later would mend it, and the page shows the address. */
#define NAME_AGAIN_MS 1000
/* The network's address, looked at (getifaddrs, no fork) four times a second
 * while the Wi-Fi joins again and once a second after */
#define JOIN_LOOK_MS 250
#define NET_LOOK_MS  1000
/* The Wi-Fi's join after the hotspot, at most: the supplicant finds the network
 * again and DHCP answers, which takes a few seconds; as long as another
 * handheld's own network gets (OWNNET_JOIN_MS) */
#define JOIN_MS 30000
/* A scan for the networks of waiting handhelds again, this long after the last
 * one's end, and another handheld's network joined with an address, at most */
#define SCAN_MS OWNNET_RESCAN_MS
#define OWN_MS  OWNNET_JOIN_MS

static const zn_way_calls *g_calls;

void zn_ways_use(const zn_way_calls *calls) { g_calls = calls; }

static zn_path_state lost(zn_path *p, const char *why)
{
	p->why = why;
	return p->state = ZN_PATH_LOST;
}

static void name(zn_path *p, const char *addr, unsigned now)
{
	p->name_at = now;
	p->named = !p->peer && g_calls->name_start(p, addr);
}

static zn_path_state up(zn_path *p, const char *addr)
{
	snprintf(p->self, sizeof p->self, "%s", addr);
	return p->state = ZN_PATH_UP;
}

static zn_path_state cable_tick(zn_path *p, unsigned now)
{
	char self[sizeof p->self], other[sizeof p->other];

	if (p->peer) {
		if (g_calls->peer_cable(p, self, sizeof self, other, sizeof other)) {
			memcpy(p->other, other, sizeof other);
			return up(p, self);
		}
		return p->state == ZN_PATH_UP ? lost(p, "the other handheld left the cable") : p->state;
	}
	if (p->named) g_calls->name_poll(now);
	else if (now - p->name_at >= NAME_AGAIN_MS) name(p, g_calls->cable_addr, now);
	/* A program binds the cable's address once, at its start, and the link
	 * was only asked for its bind: its network (usb0 up, the address) comes
	 * once the bind has ended, off the main thread (gadget.h). Started before,
	 * it cannot bind it ("Cannot assign requested address"), a computer on the
	 * cable or not (my R36S on 1.1.1-rc.10). */
	return p->state == ZN_PATH_COMING && g_calls->cable_ready() ? up(p, g_calls->cable_addr) : p->state;
}

static zn_path_state hotspot_tick(zn_path *p)
{
	const int hs = g_calls->hotspot_poll(p);

	if (p->state == ZN_PATH_COMING) {
		if (hs == HOTSPOT_STARTING) return p->state;
		if (hs != HOTSPOT_UP) return lost(p, "the hotspot did not come up");
		name(p, ZN_HOTSPOT_ADDR, 0);
		return up(p, ZN_HOTSPOT_ADDR);
	}
	return hs == HOTSPOT_UP ? p->state : lost(p, "the hotspot went away");
}

/* The address is in the host's network, and not one that the network before
 * left on the adapter while the new one is asked for */
static bool in_own(const char *addr)
{
	const char *dot = strrchr(g_calls->own_addr, '.');

	return !strncmp(addr, g_calls->own_addr, (size_t)(dot - g_calls->own_addr) + 1);
}

static zn_path_state own_up(zn_path *p, const char *addr)
{
	p->waits = false;
	g_calls->own_waits(false);
	return up(p, addr);
}

static zn_path_state own_tick(zn_path *p, unsigned now)
{
	char ip[sizeof p->self];

	if (p->waits) g_calls->own_waits(true);
	if (p->host) {
		const int hs = g_calls->own_poll();
		if (p->state == ZN_PATH_COMING && hs == HOTSPOT_STARTING) return p->state;
		if (hs != HOTSPOT_UP) return lost(p, "the handheld's own network went away");
		return p->state == ZN_PATH_COMING ? own_up(p, g_calls->own_addr) : p->state;
	}
	if (p->state == ZN_PATH_COMING) {
		if (g_calls->join_poll(ip, sizeof ip) > 0 && in_own(ip)) {
			snprintf(p->other, sizeof p->other, "%s", g_calls->own_addr);
			p->looked = now;
			return own_up(p, ip);
		}
		return now - p->since >= OWN_MS ? lost(p, "the other handheld's network did not join") : p->state;
	}
	if (now - p->looked < NET_LOOK_MS) return p->state;
	p->looked = now;
	return g_calls->net_addr(ip, sizeof ip) && !strcmp(ip, p->self) ? p->state : lost(p, "the other handheld's network went away");
}

static zn_path_state net_tick(zn_path *p, unsigned now)
{
	char ip[sizeof p->self];

	if (p->state == ZN_PATH_COMING) {
		if (now - p->looked < JOIN_LOOK_MS) return p->state;
		p->looked = now;
		if (g_calls->net_addr(ip, sizeof ip)) {
			name(p, ip, now);
			return up(p, ip);
		}
		/* The join's time is the join's: from the supplicant's start, not
		 * from the hotspot's end before it */
		if (g_calls->net_turning()) p->since = now;
		return now - p->since >= JOIN_MS ? lost(p, "the network did not come back") : p->state;
	}
	if (now - p->looked >= NET_LOOK_MS) {
		p->looked = now;
		if (!g_calls->net_addr(ip, sizeof ip)) return lost(p, "the network went away");
		if (strcmp(ip, p->self)) return lost(p, "the network gave another address");
	}
	if (p->named) g_calls->name_poll(now);
	return p->state;
}

zn_path_state zn_path_tick(zn_path *p, unsigned now)
{
	if (p->state != ZN_PATH_COMING && p->state != ZN_PATH_UP) return p->state;
	switch (p->way) {
	case ZN_WAY_HOTSPOT: {
		const zn_path_state s = hotspot_tick(p);

		if (p->named) g_calls->name_poll(now);
		return s;
	}
	case ZN_WAY_CABLE:   return cable_tick(p, now);
	case ZN_WAY_NETWORK: return net_tick(p, now);
	case ZN_WAY_OWN:     return own_tick(p, now);
	case ZN_WAY_NONE:    break;
	}
	return p->state;
}

bool zn_path_again(zn_path *p, unsigned now)
{
	/* The cable's two ends find each other in the ticks, as at first
	 * (sharecable.h: out, it waits for the next plug). The guest's Wi-Fi stays
	 * asked for the host's network alone until the join's end, and the system
	 * takes its address away at a drop and asks for one at the next join
	 * (wifi-dhcp). The host's own network begins again under the same name as
	 * soon as its adapter is there, and ends here if it failed by itself. */
	if (p->state != ZN_PATH_LOST || !p->peer) return false;
	if (p->way != ZN_WAY_CABLE && p->way != ZN_WAY_OWN) return false;
	if (p->way == ZN_WAY_OWN && p->host && !g_calls->own_return()) return false;
	p->waits = p->way == ZN_WAY_OWN;
	p->state = ZN_PATH_COMING;
	p->since = now;
	return true;
}

bool zn_path_open(zn_path *p, zn_way way, bool peer, unsigned now)
{
	char ip[sizeof p->self];

	*p = (zn_path){ .way = way, .state = ZN_PATH_COMING, .peer = peer, .since = now, .looked = now };
	switch (way) {
	case ZN_WAY_HOTSPOT:
		p->held = true;
		if (!g_calls->hotspot_start(p)) lost(p, "the hotspot did not start");
		break;
	case ZN_WAY_CABLE:
		p->held = true;
		if (peer) break;      /* the two ends find each other in the ticks */
		g_calls->cable_up(p);
		if (!g_calls->cable_addr || !*g_calls->cable_addr) {
			lost(p, "the cable has no address here");
			break;
		}
		name(p, g_calls->cable_addr, now);
		if (g_calls->cable_ready()) up(p, g_calls->cable_addr);
		break;
	case ZN_WAY_NETWORK:
		/* The radio as it is: no hotspot and no cable's link, the internet
		 * up. Back from the hotspot, the supplicant joins the network again
		 * (zn_path_tick). */
		if (g_calls->net_addr(ip, sizeof ip)) {
			name(p, ip, now);
			up(p, ip);
		}
		break;
	case ZN_WAY_OWN:      /* zn_path_own's */
	case ZN_WAY_NONE:
		lost(p, "no way");
		break;
	}
	return p->state != ZN_PATH_LOST;
}

void zn_path_look(zn_path *p, zn_near *n, unsigned now)
{
	zn_own heard[ZN_HEARD_MAX];

	if (p->scanning) {
		const int r = g_calls->scan_poll();
		if (!r) return;
		if (r > 0) zn_near_heard(n, heard, g_calls->scan_take(heard, ZN_HEARD_MAX));
		p->scanning = false;
		p->scan_at = now;
	} else if (!p->heard || now - p->scan_at >= SCAN_MS) {
		p->heard = true;      /* even one that did not begin owes the end */
		p->scanning = g_calls->scan_start();
		p->scan_at = now;
	}
}

bool zn_path_own(zn_path *p, const zn_own *net, bool host, unsigned now)
{
	const bool heard = p->heard;

	*p = (zn_path){ .way = ZN_WAY_OWN, .state = ZN_PATH_COMING, .peer = true, .host = host, .held = true,
	                .heard = heard, .since = now };
	if (!(host ? g_calls->own_start(net) : g_calls->join_start(net)))
		lost(p, host ? "the handheld's own network did not start" : "the other handheld's network would not join");
	return p->state != ZN_PATH_LOST;
}

void zn_path_close(zn_path *p)
{
	if (p->named) g_calls->name_stop(p);
	if (p->waits) g_calls->own_waits(false);
	/* A scan's end is the join's: a guest that heard and joined owes one */
	if (p->heard || (p->held && p->way == ZN_WAY_OWN && !p->host)) g_calls->join_end();
	if (p->held) {
		if (p->way == ZN_WAY_OWN) { if (p->host) g_calls->own_stop(); }
		else if (p->way == ZN_WAY_HOTSPOT) g_calls->hotspot_stop(p);
		else if (p->peer) g_calls->peer_cable_end(p);
		else g_calls->cable_down(p);
	}
	*p = (zn_path){ .way = ZN_WAY_NONE };
}
