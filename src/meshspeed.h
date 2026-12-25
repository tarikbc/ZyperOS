/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MESHSPEED_H
#define ZYPEROS_MESHSPEED_H

#include <stdbool.h>
#include <stddef.h>

/* How fast File Transfer's connections were while the private network is up,
 * for the log: a slow page is the phone's own network, a relay or this
 * handheld, and only the kernel's numbers tell which. One line as a
 * connection closes, for one that carried something, with no address in it. */
#define MESHSPEED_MIN (16 * 1024)

typedef struct {
	unsigned long long out, in;   /* bytes that arrived there, and here */
	unsigned open_ms;
	unsigned busy_ms;             /* of it with something to send; 0 not known */
	unsigned rtt_us, least_us;    /* the round trip, and the shortest seen */
	unsigned again, packets;      /* sent again, of all sent */
	unsigned packet;              /* the most a packet carries, in bytes */
} meshspeed;

/* The kernel's numbers for a connected socket. False where it has none. */
bool meshspeed_read(int fd, meshspeed *s);
/* The line, "" for a connection that carried less than MESHSPEED_MIN */
void meshspeed_line(const meshspeed *s, bool mesh, char *out, size_t n);
#endif
