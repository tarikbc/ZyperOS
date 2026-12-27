/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CARD2IO_H
#define ZYPEROS_CARD2IO_H

/* A game's files opened, written, renamed and deleted on the card they are
 * on: the second card's through src/pathat.h, any other as it always was.
 *
 * The second card can be ext4 from another system (src/card2.h), so it can
 * hold a link that points at the system card, or a FIFO or a device node
 * under a game's, a cover's or a list's name. Every open (a read too),
 * write, rename and delete the launcher makes of a path a game's card gives
 * (game_roms_root: its game files, its covers and videos, its achievement
 * set, EmulationStation's lists, a disc sheet) goes through these calls. A
 * path under the second card's mount is reached from the mount's
 * descriptor, each folder opened from the one before with no link
 * followed, and only a plain file opens (at_open), without waiting on a
 * FIFO. Any other path is the plain call, so a handheld with one slot opens
 * everything as before.
 *
 * The mount is said once at start, before any thread starts
 * (card2io_mount), on a handheld with a second slot alone. No SDL: the
 * small checks link this with src/pathat.c alone. */

#include <dirent.h>
#include <stdbool.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/types.h>

/* The second card's mount (card2_mount_path), NULL or "" for none */
void card2io_mount(const char *mount);

/* The part of `path` under the second card's mount ("" for the mount
 * itself), or NULL when `path` is not on it */
const char *card2io_rel(const char *path);

/* open(2); on the second card at_open: no link on the way or at the end,
 * and only a plain file */
int card2io_open(const char *path, int flags, mode_t mode);

/* fopen(3) the same way, for "r", "w" and "a", each with "+" and "b" */
FILE *card2io_fopen(const char *path, const char *mode);

/* A new file to write, on either card: NULL (EEXIST) where anything has the
 * name, a link or a FIFO too. For a temporary name, once card2io_drop has
 * freed it. */
FILE *card2io_fopen_new(const char *path);

/* opendir(3); on the second card at_dir: no link on the way, the folder
 * itself none either */
DIR *card2io_opendir(const char *path);

/* stat(2); on the second card lstat at the end of folders opened with no
 * link followed: a link there is described as a link, never followed */
int card2io_stat(const char *path, struct stat *st);

/* lstat(2); on the second card at the end of folders opened with no link
 * followed too */
int card2io_lstat(const char *path, struct stat *st);

/* access(2); on the second card whether it is there with no link on the
 * way or at the end (a link there: ELOOP) */
int card2io_access(const char *path, int mode);

/* unlink(2), rmdir(2) and mkdir(2); on the second card in the folder
 * opened with no link followed, so a link at the end is deleted itself */
int card2io_unlink(const char *path);
int card2io_rmdir(const char *path);
int card2io_mkdir(const char *path, mode_t mode);

/* rename(2), both paths on the second card or both off it (EXDEV when
 * one is) */
int card2io_rename(const char *from, const char *to);

/* A file renamed onto `left`, or written over it, must not free another
 * name's data (src/leftover.h). On either card:
 * card2io_drop, before `left`, a leftover of `name`, is written: it is
 * removed, or kept aside when it may be `name`'s own data. 0: `left` is
 * free. -1: it stays, and is not to be written.
 * card2io_spare, before a rename onto a `left` that is kept otherwise: only a
 * `name`'s twin is moved aside (leftover_spare_at: 1, 0 or -1).
 * card2io_apart, before `path` itself is replaced or removed: 1 where it may
 * share its data with a kept name of its own and has moved aside, so that the
 * name is free; 0 as it was; -1 not known, and not to be replaced. card2io's
 * renames and unlink ask it themselves */
int card2io_drop(const char *left, const char *name);
int card2io_spare(const char *left, const char *name);
int card2io_apart(const char *path);
/* As unlinkat, and as card2io_unlink for a file */
int card2io_unlinkat(int dir, const char *name, int flags);
/* Before `from` in `fdir` is renamed over `name` in `dir`: `name` is moved
 * aside where it shares, `from` written out first. 0 go on, -1 do not */
int card2io_replacing(int fdir, const char *from, int dir, const char *name);

/* A file copied from `from` to `to`, made new at `to` (O_EXCL), each on
 * its own card: false, with nothing left at `to`, when it cannot be.
 * A download, made on the system card, goes onto the second card so. */
bool card2io_copy(const char *from, const char *to);

/* A file made off the second card (a download curl wrote by its path, in
 * RAM) put at `dest`: renamed when the two are on one card; for `dest` on
 * the second card, copied to `part` beside it (made new) and renamed over
 * it, and `got` removed. False with `dest` as it was. */
bool card2io_place(const char *got, const char *part, const char *dest);

/* Where a download for `dest` is written: `dest` itself, or `ram` when
 * `dest` is on the second card (curl opens by a path and follows a link),
 * for card2io_place to bring it in */
const char *card2io_landing(const char *dest, const char *ram);

/* For a name nobody's file may be lost from. On either card, and each written
 * out before it answers (src/safemove.h):
 * card2io_rename_new: card2io_rename for a `to` that must be free, -1 with
 * EEXIST where something has it. 0 done, 1 renamed and not written out.
 * card2io_rename_out: the same over what `to` has, for a caller that knows it.
 * card2io_place_new: card2io_place for the same. 1 done, 0 where something
 * has the name, -1 not done or not written out.
 * card2io_aside: `path` renamed to a hidden .<name>.zyperos-kept beside it,
 * that path in `out`. 0, or -1 with `path` as it was. */
int card2io_rename_new(const char *from, const char *to);
int card2io_rename_out(const char *from, const char *to);
int card2io_place_new(const char *got, const char *part, const char *dest);
int card2io_aside(const char *path, char *out, size_t n);

#endif
