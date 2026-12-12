/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYNCCONFL_H
#define ZYPEROS_SYNCCONFL_H

/* Two saves of one game, and a game's older saves (DESIGN.md 11.80; my
 * picks in the Sync lab: Ask at the Start, Thinning Out, 30 Days).
 *
 * Two handhelds that played one game while they could not reach each other
 * both changed its save. Syncthing keeps both: the newer by the file's time
 * keeps the name ("Moss Knight.srm"), the other is renamed
 * "Moss Knight.sync-conflict-20261211-143012-BRK0C11.srm" and goes to every
 * device. The next start of that game here asks which one to play: both,
 * newer first, each with where and how long it was played. The one picked
 * keeps the name; the other goes into the folder's older copies
 * (.stversions, named as Syncthing's versioning names them,
 * "Moss Knight~20261211-143012.srm"), so it is never lost: the game's
 * Older Saves list it, and A puts one back.
 *
 * POSIX only, no SDL: tools/sync-check.c holds it on a scratch folder. */

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

#define SYNCCONFL_MAX  10      /* Syncthing's maxConflicts */
#define SYNCCONFL_NAME 600

typedef struct {
	char name[SYNCCONFL_NAME];  /* in the folder: "Moss Knight.srm", a conflict's or a version's */
	time_t mtime;
	long long size;
	char by[8];                 /* the device that made it, its first seven characters (or "") */
} syncconfl_file;

/* The conflict copies of `file` ("Moss Knight.srm") in `dir`, newest
 * first; how many (at most SYNCCONFL_MAX). The copy's name gives who made
 * the copy, which `by` is set from until the caller knows better
 * (Syncthing's own record of who changed it, /rest/db/file). */
int syncconfl_find(const char *dir, const char *file, syncconfl_file *out, int max);

/* Both, newer first, for the question: the save as it is and its newest
 * conflict copy. False when `file` has no conflict copy. */
bool syncconfl_pair(const char *dir, const char *file, syncconfl_file out[2]);

/* The player's pick: `keep` (the file's own name, or one of its conflict
 * copies' names) becomes `file`; every other copy goes into .stversions
 * under Syncthing's version name, at its own time. False when a rename
 * failed (nothing is ever deleted). */
bool syncconfl_resolve(const char *dir, const char *file, const char *keep);

/* `file`'s older copies in `dir`/.stversions, newest first; how many */
int syncconfl_versions(const char *dir, const char *file, syncconfl_file *out, int max);

/* Put back an older copy (a name syncconfl_versions gave): the save now
 * goes into the older copies first, so nothing is lost either way */
bool syncconfl_put_back(const char *dir, const char *file, const char *version);

/* The version's name for `file` at `t` ("Moss Knight~20261211-143012.srm") */
void syncconfl_version_name(const char *file, time_t t, char *out, size_t n);

#endif
