/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPERNET_GAMEWIRE_H
#define ZYPERNET_GAMEWIRE_H

/* On a USB cable two Game Boys have a connection of their own: each transfer
 * between them waits for the other one's byte, and through two programs and
 * their TLS a byte takes three times as long. It is between the same two
 * addresses as the match's (carry.h), and opens with a key that was said there.
 *
 * The host opens a door and says an offer: its port and the key. The guest
 * connects there and says the key, and the host says in the match's connection
 * that it is in. Both are done again on each new connection of the match, as
 * what was on the last one may be lost: the two cores make a transfer that had
 * no answer again (mk/patches/gambatte-link.patch). Nothing here waits: one turn
 * of carry.c's loop at a time. */

#include <netinet/in.h>
#include <poll.h>
#include <stdbool.h>
#include <stdint.h>

enum { GAMEWIRE_OFFER = 2 + 16, GAMEWIRE_POLLS = 2 };

/* The host's: a door at `own` for the one at `other`. False when it cannot be. */
bool gamewire_open(struct in_addr own, struct in_addr other, uint8_t offer[GAMEWIRE_OFFER]);
/* The guest's, from `own` to the host at `other` */
bool gamewire_take(struct in_addr own, struct in_addr other, const uint8_t offer[GAMEWIRE_OFFER]);
void gamewire_polls(struct pollfd p[GAMEWIRE_POLLS]);
/* True once the one at the door said the key. The guest hears that from the host. */
bool gamewire_turn(const struct pollfd p[GAMEWIRE_POLLS]);
/* The connection, ready for a game, which is the caller's from now on; -1 for none */
int gamewire_done(void);
void gamewire_close(void);

#endif
