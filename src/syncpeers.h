/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYNCPEERS_H
#define ZYPEROS_SYNCPEERS_H

/* Who Sync's folders are shared with, and what the launchers' datagrams may
 * change (src/syncd.h).
 *
 * A device Syncthing knows is not yet one Sync trusts. A handheld being
 * paired is added to Syncthing first, with no folder, so the other one's
 * Syncthing sees it ask under its own device ID (proved by TLS) and both can
 * show the six digits; a computer picked on the Wi-Fi is added so it can
 * ask there. Neither gets a folder until the player says so here: the code
 * confirmed (A, "Same: Pair"), the computer or phone accepted by name once
 * it has reached this one. Those IDs are kept (sync.trusted, in the
 * handheld's database), and the folders are shared with them, and with the
 * handhelds a trusted computer introduced (Syncthing's introducer), and with
 * nothing else.
 *
 * A pairing is done when Syncthing says so, over TLS: the other device
 * connected and sharing the folders back, which it does only once its own
 * player confirmed. The datagrams on the Wi-Fi are plain and anyone can
 * send them: they only find the handhelds and say that one asks (which is
 * then asked only once that device's own Syncthing has asked too); a "no"
 * is taken only from the address the pairing is with.
 *
 * No SDL and no system calls: tools/sync-check.c holds it. */

#include <stdbool.h>
#include <stddef.h>

/* The kept IDs, as the database keeps them: comma-separated */
#define SYNCPEERS_TRUST_MAX 1200

/* `id` trusted: in `trusted`, or introduced by one that is */
bool syncpeers_trusted(const char *trusted, const char *id, const char *introduced_by);
/* `id` added to or taken out of the list in `csv` (n bytes); true when it
 * changed */
bool syncpeers_trust_add(char *csv, size_t n, const char *id);
bool syncpeers_trust_del(char *csv, size_t n, const char *id);

/* ---- the launchers' datagrams -------------------------------------------- */

typedef enum { SB_BAD, SB_ASK, SB_HERE, SB_PAIR, SB_NO } syncbeacon_kind;

/* "ZSYNC1<TAB>word<TAB>device ID<TAB>name": its word, the ID (a device ID,
 * or it is none) and the name with any control character dropped. A word
 * this one does not take, or any other line, is SB_BAD. `msg` is changed. */
syncbeacon_kind syncbeacon_parse(char *msg, char *id, size_t in, char *name, size_t nn);

/* A "no" counts only from the address the pairing is with */
bool syncbeacon_from_peer(const char *from, const char *peer_addr);

#endif
