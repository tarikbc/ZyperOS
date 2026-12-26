/* SPDX-License-Identifier: GPL-3.0-only */
/* Files under a root, reached without following a link anywhere on the way.
 *
 * The second card (src/card2.h) can be ext4, so it can hold symbolic links,
 * made on a computer or by another firmware, and a link can point anywhere:
 * at the system card, at the system's own files. A check of the path first
 * (lstat) and its use after is a race: the link can be put in between. So
 * every write, rename and delete on a card that can hold links goes through
 * here: each folder on the way is opened from the one before with
 * O_NOFOLLOW | O_DIRECTORY, the file at the end is opened with O_NOFOLLOW
 * (and O_EXCL for a new one), and a rename or a delete names the file in its
 * opened folder (renameat, unlinkat), which never follows a link. What is
 * already open stays inside the root whatever is renamed or replaced after.
 *
 * `rel` is a path under the root, '/' between its parts; "", "." and "/"
 * parts are skipped and ".." is refused (EPERM). A link met on the way is
 * refused (ELOOP), a part that is not a folder too (ENOTDIR). Each call
 * returns -1 with errno set on a refusal or a failure. */
#ifndef PATHAT_H
#define PATHAT_H

#include <stdbool.h>
#include <sys/stat.h>
#include <sys/types.h>

/* The root itself, a folder (the card's mount, which the system made):
 * its descriptor, O_DIRECTORY | O_CLOEXEC */
int at_root(const char *root);

/* A folder under the root, opened part by part with no link followed; with
 * `make`, a missing part is made (mode 0755) and then opened the same way */
int at_dir(int root_fd, const char *rel, bool make);

/* The folder that holds `rel`'s last part, opened as at_dir does, and that
 * part's name (a pointer into rel). "" (the root itself) has no parent:
 * EINVAL. */
int at_parent(int root_fd, const char *rel, bool make, const char **leaf);

/* The file at `rel`: open(2)'s flags and mode, always with O_NOFOLLOW and
 * O_CLOEXEC (O_CREAT | O_EXCL for a file that must be new). Only a plain
 * file: a device node, a FIFO or a socket under the name is refused
 * (EINVAL), opened without waiting (O_NONBLOCK, taken off again after) */
int at_open(int root_fd, const char *rel, int flags, mode_t mode);

/* lstat of `rel`: a link is described, never followed */
int at_lstat(int root_fd, const char *rel, struct stat *st);

/* Deletes a file (or, with AT_REMOVEDIR, an empty folder) at `rel`: a link
 * there is deleted itself, never what it points at */
int at_unlink(int root_fd, const char *rel, int flags);

/* Renames `from` to `to`, both under the same root, written out before it
 * answers: 0 done, -1 not renamed, 1 renamed and not written out, errno for
 * the last two (src/safemove.h) */
int at_rename(int root_fd, const char *from, const char *to);
/* The same for a name that must be free: -1 with EEXIST where something has
 * it */
int at_rename_new(int root_fd, const char *from, const char *to);

/* Whether a path string is under `root` with no link on the way: at_root +
 * at_lstat, for a caller that only reads (a listing). A caller that writes
 * or deletes uses the calls above. */
bool at_inside(const char *root, const char *rel);

#endif
