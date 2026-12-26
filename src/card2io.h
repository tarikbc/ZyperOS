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
 * one is), written out before it answers: 0 done, -1 not renamed, 1 renamed
 * and not written out, errno for the last two (src/safemove.h). A caller
 * that puts something back does so for -1 alone. */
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
/* card2io_apart, before `path` itself is replaced or removed: 1 where it may
 * share its data with a kept name of its own and has moved aside, so that the
 * name is free; 0 as it was; -1 not known, and not to be replaced. card2io's
 * rename, unlink and lift ask it themselves */
int card2io_apart(const char *path);
/* As unlinkat, and as card2io_unlink for a file */
int card2io_unlinkat(int dir, const char *name, int flags);
/* `fn` is told, by its whole path, each name that this thread's renames take
 * away besides the one asked for: a kept one that went along, a leftover kept
 * aside. For a caller that moves such files itself. NULL to stop */
void card2io_tell(void (*fn)(void *ctx, const char *path), void *ctx);
/* The one rename of a file of the player's: `from` in `fdir` to `to` in `tdir`,
 * over what has that name (`replace`) or never, as safemove_at answers; the
 * paths are where the two are, for the start's list. Kept names that may share
 * the file's data follow it, and a part beside it is judged first. A file
 * with bytes is written down in the start's list first, so that after a cut at
 * any step the next start leaves no two names on its data (vfat may leave an
 * empty file under the new name). card2io_rename goes through it */
int card2io_move_at(int fdir, const char *from, const char *from_path, int tdir, const char *to,
                    const char *to_path, bool replace);
/* Before several renames of this thread's (Rename Game, a move of a game's
 * files), with the paths card2io_move_at gets: their lines in one write of the
 * list, so the card is not flushed for it once a file. -1 (errno): the list
 * could not be written, and nothing is to be renamed. card2io_many_done, on
 * the same thread, drops the lines of the renames that are whole */
int card2io_many(const char *const *from, const char *const *to, int n);
void card2io_many_done(void);
/* Whether this thread's last rename was refused because the list had no room
 * for its line: the system card, which holds it, is full. Deleting needs no
 * line */
bool card2io_list_full(void);
/* `from` in `fdir` renamed over `name` in `dir`, as safemove_at answers;
 * `path` is where `name` is. A `name` that shares is moved aside first, and
 * takes its name back when the rename fails: at once, or at the next start
 * (card2io_recase_run) */
int card2io_replace_at(int fdir, const char *from, int dir, const char *name, const char *path);
/* leftover_lift_at, once every file in the folder that shares with a kept
 * name of its own has been moved aside */
int card2io_lift_at(int top, int dir);
/* After a Repair: every file under `root` that was emptied takes back the
 * data kept beside it (leftover_return_at). How many did */
int card2io_give_back(const char *root);
/* Before `folder` is deleted whole, on the card whose top is `top` (not read
 * for a second card's path): leftover_lift_at. 0, or -1 and it stays */
int card2io_lift(const char *folder, const char *top);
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

/* A change of capitals on a card that ignores them goes through a second
 * name, `<new name>.zyperos-rn` (a rename onto other capitals of the same name
 * does nothing on vfat and exFAT). That second name is written down in the
 * list at `path` (NULL: nowhere) before the first rename, so a power cut
 * between the two is finished at the next start. */
void card2io_recase_list(const char *path);
/* Writes `via` down. 0, or -1 (errno): the change must not start then */
int card2io_recase_note(const char *via);
/* After a change: drops the lines whose second name is gone */
void card2io_recase_forget(void);
/* At a start, and when the second card comes in: each second name still there
 * takes its new name if that is free. A card that is not in keeps its lines. */
void card2io_recase_run(void);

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
