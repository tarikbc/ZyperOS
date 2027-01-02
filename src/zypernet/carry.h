/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPERNET_CARRY_H
#define ZYPERNET_CARRY_H

/* A match, for as long as both players want it, over as many connections as
 * that takes. A plug that moves and a radio out of range end a connection and
 * not a match: each game waits for the other one's next word, and this program
 * keeps the game's end open meanwhile, finds the other handheld again and goes
 * on at the byte where the two were.
 *
 * What one end says to the other goes in numbered messages. Each end keeps what
 * it sent until the other one has said that it has it, and both say how many
 * they have in each message. A new connection begins with that number, and with
 * what the other one lacks. So nothing of a match is lost, comes twice or comes
 * in another order, and no state of a game ever crosses.
 *
 * Only the other player comes back. The two take a secret out of the match's
 * first TLS connection, which is never said on any: on a new one each proves that it
 * has it, over that connection's own channel binding (RFC 9266), so no other
 * handheld, and none between the two, can have the seat or a byte of the match.
 * Whoever cannot prove it is let go and the wait goes on.
 *
 * A new connection carries the match once it is steady: some questions in a row
 * had their answer, on both ends. So a plug that only touches does not start
 * and stop the two games.
 *
 * Two Game Boys on a cable have a connection of their own beside this one
 * (gamewire.h). It is a new one after each break, and the match goes on once it is
 * there: their cores make a transfer that had no answer again.
 *
 * It ends when a player ends it: the game closes its end, or the launcher does,
 * and the other one is told in the connection. An end that no word came from is
 * away, and its player can leave at any moment; after two minutes with no
 * steady connection the match is over.
 *
 * From the launcher, on stdin: "WAY own other" when the two can reach each other, by
 * these addresses ("-" for one that is not known: a host on its own network),
 * and "WAY" when they cannot, as the cable is out. Until the first one the
 * match has the addresses it began with. To it: "BACK" as the match begins,
 * before which no such line may come, then "AWAY" with the seconds that the wait
 * has, and "BACK", in turn. */

#include <netinet/in.h>
#include <stdbool.h>

#include "radio.h"

typedef struct {
	bool host;
	int local;                       /* the game's end here, this program's from now on */
	/* The two games have a connection of their own: each new one, as it is
	 * there. NULL for the others, and `local` is not used with it. */
	bool (*give)(int fd);
	const zn_radio_profile *radio;   /* it speaks in whole packets; NULL for a stream */
	unsigned seat;                   /* of a radio's */
	bool returns;                    /* the two can find each other again: false through a relay */
	struct in_addr own, other;       /* in network order; `other` 0 for any on the network */
	unsigned port;
} carry_match;

/* LEFT: the other player ended it, and said so. OVER: this one did, or the
 * launcher (peer_leave too), and the other one was told where it could be
 * heard. BROKE: the two could not go on, or did not meet again in time. */
typedef enum { CARRY_LEFT, CARRY_OVER, CARRY_BROKE } carry_end;

/* With peer.h's connection, which this takes over, once both ends are ready
 * (peer_match) */
carry_end carry(const carry_match *match);

#endif
