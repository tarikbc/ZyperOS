/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYNCPSP_H
#define ZYPEROS_SYNCPSP_H

/* The PSP's saves in Sync's hold (src/synchold.h).
 *
 * A PSP save is a folder of files, <card>/Saves/PSP/SAVEDATA/<save>/, and
 * PPSSPP writes them in place, one after another: one save, whole once all
 * of them are written (src/saveone.h's saveone_whole). After a game that did
 * not end as usual, one that is not (SAVEONE_PART) is held as a whole, all its
 * files by one line, "SAVEDATA/<save>/" to synchold_line, until
 *
 *   the game writes it again, and ends: it goes as any save, or
 *   another device's whole one is there to be had: this one's files go into
 *   a folder of their own in the older copies, kept 30 days, and that one is
 *   waited for, as a whole too. Not come yet as a game starts, this one's
 *   go back to their place and are held again.
 *
 * With neither it stays as it is.
 *
 * `root` is <card>/Saves/PSP. POSIX only, no SDL: tools/synchold-check.c. */

#include <stdbool.h>

#include "synchold.h"

#define SYNCPSP_FILES 48
#define SYNCPSP_MARKS 16

/* The saves held as a game starts, and how each was then */
typedef struct {
	int n;
	struct { char save[SYNCHOLD_NAME]; unsigned long long is; } m[SYNCPSP_MARKS];
} syncpsp_marks;

/* A file of a save as the devices share it: its name in the save's folder */
typedef struct {
	char name[256];
	long long size, mtime;
} syncpsp_file;

typedef enum {
	SYNCPSP_STAYS,   /* held on */
	SYNCPSP_COMES,   /* the shared one comes: waited for */
	SYNCPSP_DONE,    /* nothing of it to hold or to wait for */
} syncpsp_next;

/* After a game that did not end as usual: each save with a file written
 * since `since` (0: every save) that is no whole one, held. As synchold_files */
int syncpsp_hold(const char *root, long long since);
/* A PSP game starts: a save waited for that is not whole yet, held again (this
 * one's back in its place when nothing of the other one has come), so
 * that both are there after it; and what is held noted in `m`. As synchold_files */
int syncpsp_start(const char *root, syncpsp_marks *m);
/* It ended: the files it wrote since `since` out on the card, then the held
 * saves it wrote again let go of. As synchold_files, those let go of */
int syncpsp_end(const char *root, long long since, const syncpsp_marks *m);
/* What becomes of `save` ("SAVEDATA/<save>/"), held or (`wait`) waited for,
 * with the `n` files the devices share of it: `in`, a device's list is in,
 * `all`, every one's. COMES: this one's files are in the older copies, out
 * on the card. */
syncpsp_next syncpsp_let(const char *root, const char *save, bool wait, const syncpsp_file *f, int n, bool in, bool all);

#endif
