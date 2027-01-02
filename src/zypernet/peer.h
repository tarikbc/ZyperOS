/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPERNET_PEER_H
#define ZYPERNET_PEER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The version of what two handhelds say to each other, from the search on */
#define ZN_WIRE '6'

/* Native broker. Takes ownership of an already connected socket. With
 * `confirm` the TLS channel code is compared on both screens before any game
 * data, for a connection that somebody else carries. With NULL the two are on
 * one network or one cable: TLS hides what they say from the rest of it, and
 * one that says nothing for 5 s is not waited for, until peer_setup.
 * Keep the launcher's pipe open until the end of the session. */
bool peer_pair(bool host, int fd, bool (*confirm)(unsigned code));
/* Both know who the other one is: what follows has the time of a large game
 * and of a slow card. */
void peer_setup(void);
/* Wait for local input or a remote cancellation during a question.
 * The deadline is in milliseconds on CLOCK_MONOTONIC. */
bool peer_wait_answer(int64_t end);
int peer_attach(int listener);
/* The games come now. From here on a player who leaves says so to the other
 * one, and peer_close returns once that word is there, whatever ended this
 * side: its game, its launcher, or peer_leave, which a signal handler may call.
 * So the launcher can take the network away as soon as this program is gone. */
bool peer_match(void);
bool peer_leave(void);      /* false before peer_match: nobody is there to be told */
int peer_leaving(void);     /* readable once it was called, for another wait than these */
bool peer_left(void);       /* the other one's word is here */
/* Both launchers are ready to go on: this one has said so. */
bool peer_both(void);
/* The cable between two Game Boys, for as long as both are there (heard.h).
 * `local` is this program's end of the game's own, and what is said there goes
 * through. With -1 the two games have a connection of their own beside this
 * one, `games`, and its end is the match's. False when the link broke. */
bool peer_link(int local, int games);
/* Where the other one is, for a second connection to it */
struct sockaddr_in;
bool peer_address(struct sockaddr_in *out);

/* Developer tool, one session per process. Host binds ip, guest connects to
 * ip. Numeric IPv4 only. A host may pass port zero. stderr gets LISTENING
 * and the actual port. Supply separate PEM identities and the other player's
 * exact certificate, exchanged out of band. Use unencrypted test keys only.
 * The tool ignores SIGPIPE. A failed transfer ends the session. */
bool peer_open(bool host, const char *ip, unsigned port, const char *cert,
               const char *key, const char *peer_cert);
bool peer_send(const void *data, size_t len);
bool peer_recv(void *data, size_t len);
bool peer_readable(size_t bytes); /* next input or disconnect */
bool peer_play(void); /* after both players finish the setup prompts */
void peer_close(void);

#endif
