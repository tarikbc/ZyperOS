/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SAVEONE_H
#define ZYPEROS_SAVEONE_H

/* One save is one thing, whatever number of files it is.
 *
 * Most games have one battery save, <game>.srm. Some cores keep a save of
 * their own in several files, in a folder of their own in Saves/:
 *
 *   PSP             SAVEDATA/<save>/ : every file in that folder (PARAM.SFO,
 *                   the game's data, the pictures the PSP's menu shows)
 *   fbneo           <game>.nv .hi .fs .memcard
 *   mame2003-plus   nvram/<game>.nv, hi/<game>.hi, cfg/<game>.cfg, diff/<game>.dif
 *   reicast         <game's file>.eeprom .nvmem .nvmem2 (an arcade board's)
 *   openbor         Saves/<game>.sav .hi .scr .cfg .inp .controls
 *
 * Syncthing knows files; this knows which of them are one save, which copies
 * belong to which of the two versions, and takes one version as a whole.
 *
 * What is not known is not moved: a file no save here has (a Dreamcast's
 * memory cards, which every game shares), a third version, two copies of one
 * file, a copy whose name does not say whose change won.
 *
 * A version is taken with one rename a file or more. What is to be done is
 * written down first, in one file that Sync's folders ignore, and saveone_end
 * does what is left of it: the save is one version or the other, as a whole.
 * saveone_take and saveone_end are for Two Saves, which does not call them
 * yet; what the launcher asks today is saveone_whole (src/syncpsp.h).
 *
 * `root` is the core's folder, which is the root of a Syncthing folder
 * (<card>/Saves/PSP); every `rel` is a path in it.
 *
 * POSIX only, no SDL: tools/saveone-check.c holds it on scratch folders. */

#include <stdbool.h>
#include <stddef.h>

#include "syncconfl.h"

#define SAVEONE_NAME  256
#define SAVEONE_REL   (2 * SAVEONE_NAME + 64)
#define SAVEONE_FILES 48      /* a PSP's save has six files or so */

typedef struct {
	int core;                 /* which of the list above */
	char name[SAVEONE_NAME];  /* the save's folder on a PSP, else the game's */
} saveone;

/* The save that `rel`, a file in the folder of `core` ("PSP", "fbneo"), is a
 * part of, by its name or by a conflict copy's. False when it is no known
 * save's, or a path that leaves the folder. */
bool saveone_of(const char *core, const char *rel, saveone *out);

/* The save called `name` in the folder of `core`, there or not: a PSP save's
 * folder, or for the other cores the game's file without its ending. False
 * for a core or a name that is none. */
bool saveone_named(const char *core, const char *name, saveone *out);

/* The core's folder name, and the `i`-th folder below it that a save's files
 * lie in ("" the core's own), NULL after the last */
const char *saveone_core(const saveone *s);
const char *saveone_dir(const saveone *s, int i);

/* The folder in the older copies that a save's other version goes to:
 * <root>/.stversions/<save> <stamp>. One for each time, so each stays its 30
 * days (src/syncolder.h).
 * False when it does not fit. */
bool saveone_older(const char *root, const saveone *s, const char *stamp, char *out, size_t n);

/* A save's files as they are on the card */
typedef struct {
	int n;
	struct {
		char rel[SAVEONE_REL];    /* the file under its own name */
		char copy[SAVEONE_REL];   /* its conflict copy ("" none) */
		char won[8];              /* whose change won against the copy */
	} f[SAVEONE_FILES];
	int copies;                   /* files with a copy */
	bool known;                   /* two versions, and each file's place in them */
	char side[2][8];              /* a version's handheld, its first seven ("" not known) */
} saveone_files;

/* What `s` has in `root`. False when it could not be read, or has more files
 * than fit. `ses`/`nses`: who played the game, and when (syncconfl_sessions);
 * two copies made by two handhelds are never one version. */
bool saveone_read(const char *root, const saveone *s, const syncconfl_session *ses, int nses, saveone_files *out);

/* The name the file `i` has in version `v` (0 or 1): its own, or its conflict
 * copy's. A file with no copy is in both. */
const char *saveone_in(const saveone_files *f, int i, int v);

/* The save becomes version `v`, whole; the other one's files go into the
 * folder's older copies (saveone_older, by the time it is). False when it
 * is not known, or was changed since it was read (nothing moved then), or a
 * rename failed (saveone_end tries the rest again). */
bool saveone_take(const char *root, const saveone *s, const saveone_files *f, int v);

/* What is left of a saveone_take in `root`, done. True when nothing is left
 * to do. To be called before Syncthing looks at the folder and before a game
 * starts. */
bool saveone_end(const char *root);

/* Whether a save is a whole one, by what the card can tell without the
 * game's key:
 *
 *   PART   a file of it is empty; or, on a PSP, PARAM.SFO is not there or
 *          can't be read, a file it lists is not there, or it is newer than
 *          every other file (PPSSPP writes it first, then the data)
 *   NONE   there is no such save
 *   SEEMS  none of that. What a data file has in it is not looked at. */
typedef enum { SAVEONE_NONE, SAVEONE_SEEMS, SAVEONE_PART } saveone_look;
saveone_look saveone_whole(const char *root, const saveone *s);

#endif
