/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPERNET_PEER_TLS_H
#define ZYPERNET_PEER_TLS_H

/* What peer.c has for carry.c: how a connection between two handhelds is made,
 * and the first one of a match. */

#include <netinet/in.h>
#include <openssl/ssl.h>

/* A socket of this kind bound there, not blocking; -1 when it cannot be */
int peer_bound(int type, struct in_addr ip, unsigned port);
bool peer_local(struct in_addr a);
/* TLS for a connected socket, its handshake still to come. The socket stays the
 * caller's. NULL when it cannot be. */
SSL *peer_secure(bool host, int fd);
/* peer.h's own connection, and no longer peer.h's. NULL when there is none, or
 * with a byte of it read and not taken. */
SSL *peer_take(int *fd);

#endif
