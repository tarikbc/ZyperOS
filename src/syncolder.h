/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYNCOLDER_H
#define ZYPEROS_SYNCOLDER_H

/* What ZyperOS itself puts into a shared folder's older copies (.stversions),
 * beside what Syncthing puts there: kept the 30 days the pages say.
 *
 * Syncthing's Staggered File Versioning (lib/versioner in 2.2.0) goes by the
 * time after a name's last "~", and by the name without it, which is the file
 * the version is of. Of one file's versions it removes each that is nearer to
 * the one before it than 30 seconds in its first hour, an hour in its first
 * day and a day after that, and each older than 30 days. So a copy put beside
 * an earlier version under the usual name can be gone in the hour, and one
 * named by the file's own old time at once. A copy of ours is the only version
 * of its name, and has the time it goes there:
 *
 *   one file      "Moss Knight~20261226-013000~20261226-013000.srm", beside
 *                 the game's other versions. To Syncthing a version of
 *                 "Moss Knight~20261226-013000.srm": put back from its own
 *                 page it lies beside the save, never over it.
 *   a save of     a folder, "ULUS10041DATA00 20261226-013000", with the files
 *   many files    in it by their paths, each named as Syncthing names one.
 *
 * Nothing here replaces a file, and each move is out on the card before it is
 * said to be done (src/safemove.h). POSIX only, no SDL. */

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

/* "20261226-013000" and its end: Syncthing's time in a name, local */
#define SYNCOLDER_STAMP 16

void syncolder_stamp(time_t t, char out[SYNCOLDER_STAMP]);
/* `file` as Syncthing names a version of it at `t`: "Moss Knight~<t>.srm" */
void syncolder_name(const char *file, time_t t, char *out, size_t n);
/* Whether `version` is an older copy of `file`, a name with no folder: by one
 * time (Syncthing's, and ours up to 1.1.2) or by two. In any case of letters. */
bool syncolder_of(const char *file, const char *version);

/* `name` in `dir` into the older copies in `vdir`, as one of `file`, under a
 * name nothing has: two of one second are a second apart. False, with the
 * file still there (or, when the card did not write the move out, in `vdir`)
 * when it could not be done. A name with no room for the second time on this
 * card has one, as Syncthing writes it, and Syncthing's thinning out then
 * holds for it; the files with a conflict copy always have the room, as the
 * mark in a conflict copy's name is longer. */
bool syncolder_aside(const char *dir, const char *name, const char *vdir, const char *file);

/* The folder of `save` at the time `stamp`: "<vdir>/<save> <stamp>"; a long
 * name is cut. False when it does not fit in `out`. */
bool syncolder_folder(const char *vdir, const char *save, const char *stamp, char *out, size_t n);
/* `part`, a folder in `vdir` with all of a save's files in it, becomes that of
 * `save` now, by one rename and under a name nothing has. So a folder with a
 * time in its name is a whole one. */
bool syncolder_gathered(const char *vdir, const char *part, const char *save);

#endif
