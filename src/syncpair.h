/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYNCPAIR_H
#define ZYPEROS_SYNCPAIR_H

/* Sync's pairing of two handhelds (DESIGN.md 11.80, my pick in the Sync
 * lab: Compare a Code). Each handheld is a Syncthing device, known to the
 * other by its device ID: 56 letters and digits of base32, the SHA-256 of
 * its certificate with four check characters, written in eight groups of
 * seven ("MFZWI3D-BONSGYC-..."). Nobody reads that. When one handheld asks
 * to pair with another, both show the same six digits, made from the two
 * IDs alone: the same pair gives the same digits on both, whichever asked,
 * and any other device gives others (one in a million alike). The player
 * presses A on each if they match, which proves each one added the other
 * and not a third device answering in its place.
 *
 * No SDL and no system calls: tools/syncpair-check.c holds it. */

#include <stdbool.h>
#include <stddef.h>

/* A device ID as Syncthing writes it in its config and its REST answers,
 * its groups' dashes or none, either case */
#define SYNCPAIR_ID_LEN   56
/* "482 913" and its end */
#define SYNCPAIR_CODE_MAX 8
/* The first seven characters, as Syncthing names a device in a conflict
 * copy's name (".sync-conflict-20261211-143012-BRK0C11") and in its logs */
#define SYNCPAIR_SHORT_MAX 8

/* `id` as 56 capitals and digits 2 to 7, no dashes, into `out` (at least
 * SYNCPAIR_ID_LEN + 1). False for anything else: a length that is not 56
 * once the dashes are out, a character outside base32. */
bool syncpair_id_norm(const char *id, char *out, size_t n);

/* The six digits for the pair `a` and `b`, "482 913", into `out` (at least
 * SYNCPAIR_CODE_MAX): the first eight bytes of
 * SHA-256("ZyperOS Sync pair\n" lower "\n" higher), the two IDs normalized
 * and in order, read as a big-endian number, modulo a million, written
 * with a space after the third digit. False when either ID is no ID or the
 * two are one device. */
bool syncpair_code(const char *a, const char *b, char *out, size_t n);

/* The ID's first seven characters, normalized (SYNCPAIR_SHORT_MAX) */
bool syncpair_short(const char *id, char *out, size_t n);

/* Whether two IDs are the same device, written either way */
bool syncpair_same(const char *a, const char *b);

#endif
