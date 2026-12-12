/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYNCFILE_H
#define ZYPEROS_SYNCFILE_H

/* Sync's few file moves on the card, each whole or not at all: a file
 * beside the target, synced, then renamed over it, so a power cut leaves
 * the old file or the new one and never half of one; and Syncthing sees one
 * change, never a file growing. POSIX only (tools/sync-check.c). */

#include <stdbool.h>
#include <stddef.h>

/* `n` bytes of `text` as `path`, only when the file does not hold exactly
 * that already: 1 written, 0 already so, -1 failed (errno) */
int syncfile_write_if_changed(const char *path, const char *text, size_t n);

/* `from`'s bytes as `to` (made whole beside it, then renamed), its
 * modification time kept; `from` is left as it was. False when `from`
 * cannot be read or `to` written. */
bool syncfile_copy(const char *from, const char *to);

/* A whole file into a new buffer (its end a NUL), NULL when it cannot be
 * read or is larger than `max`; its size into `n` */
char *syncfile_read(const char *path, size_t max, size_t *n);

/* Every folder of `path` made, as mkdir -p would (0755) */
bool syncfile_mkdirs(const char *path);

#endif
