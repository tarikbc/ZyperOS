/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPERNET_RADIO_H
#define ZYPERNET_RADIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* One radio packet per local SOCK_SEQPACKET message. TLS adds its size
 * as a big-endian u16. Only the broker chooses a profile and seats after
 * pairing and the game's lobby agreement. No protocol mixing, discovery,
 * addresses or forwarding between rooms in the data plane. */
typedef struct {
	unsigned seats;
	size_t min, max;
	bool (*valid)(const uint8_t *packet, size_t size, unsigned from, unsigned to);
} zn_radio_profile;

enum { ZN_DS_VERSION = 3, ZN_DS_HEADER = 16, ZN_DS_MAX = ZN_DS_HEADER + 2048 };
extern const zn_radio_profile zn_ds_radio;
/* Linux normal-class latency hint for the one-shot DS broker only.
 * The protocol and all deadlines are identical without it. */
bool zn_radio_short_slice(void);

#endif
