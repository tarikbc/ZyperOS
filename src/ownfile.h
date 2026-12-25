/* SPDX-License-Identifier: GPL-3.0-only */
/* Is a file of ZyperOS's own on the card still what the system put there?
 *
 * Diatom, the program that runs the games, is a file on the card's games
 * partition (ZyperOS/diatom), copied there from the system's image at a new
 * card's first start and never read again but to run. A card that gives back
 * other bytes than were written to it kept its size and lost its inside: a
 * signal ended Diatom before its first line, every game went straight back to
 * the shelf, and the log said "diatom exited -1" and nothing of why (the
 * Board's 377, an R36S clone on 1.1.2).
 *
 * The system's image keeps its own copy (/usr/share/zyperos/card/ZyperOS,
 * plastron's zyperos package), read-only, so the two can be compared, and a
 * damaged one written again from it. Only where both are of one version: a
 * card can have a newer ZyperOS than its image, copied on by hand or by File
 * Transfer. And never over a build of somebody's own, a newer core put in
 * place of ZyperOS's under its name: that one is a program with a header of
 * its own (OWN_OTHER), while a card loses whole sectors, the header's with
 * them, or keeps the header and loses what follows. */
#ifndef ZYPEROS_OWNFILE_H
#define ZYPEROS_OWNFILE_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
	OWN_SAME,         /* byte for byte the system's */
	OWN_DIFFERS,      /* damaged: other bytes, or fewer, in the same build */
	OWN_OTHER,        /* another build of it, put there by hand */
	OWN_UNREADABLE,   /* the card would not give it, or it is gone */
	OWN_NO_COPY       /* nothing to compare with: another version, or an image with no copy */
} own_state;

typedef struct {
	own_state state;
	long long at;            /* OWN_DIFFERS and OWN_OTHER: the first byte that differs; OWN_UNREADABLE: where
	                          * reading stopped */
	long long size, want;    /* the card's file's size and the system's, -1 unknown */
	int       err;           /* OWN_UNREADABLE: errno */
} own_file;

/* Where the system keeps its copy of the card's ZyperOS folder;
 * $ZYPEROS_SYSTEM_COPY for a check. */
const char *ownfile_system(void);

/* `name` ("diatom", "cores/mgba_libretro.so") under `root`, the card's
 * ZyperOS folder, against `system`'s. Reads both files whole when they agree:
 * for a program that has just died, never for a start. */
own_file ownfile_check(const char *root, const char *system, const char *name);

/* The system's copy in the damaged one's place, for OWN_DIFFERS alone. The
 * new one is written beside it (NAME.new) and read back from the card before
 * anything is moved, then the damaged one stays as NAME.damaged and keeps its
 * bad places to itself. Once for a file: one that is damaged again with its
 * NAME.damaged still there is on a card that will not keep it, and is left.
 * False with the reason in `why`, and then the card is as it was. */
bool ownfile_repair(const char *root, const char *system, const char *name, char *why, size_t n);

/* `f` as the log says it, "" for OWN_NO_COPY:
 *   ZyperOS/diatom on the card is damaged: other bytes than the system's from byte 65536 of 584008
 *   ZyperOS/diatom on the card is damaged: 292004 bytes of 584008
 *   ZyperOS/cores/x_libretro.so on the card is another build than the system's
 *   ZyperOS/diatom cannot be read from the card at byte 65536: Input/output error
 *   ZyperOS/diatom on the card is the system's own */
void ownfile_say(const own_file *f, const char *name, char *out, size_t n);

#endif
