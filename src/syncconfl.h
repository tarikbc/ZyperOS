/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYNCCONFL_H
#define ZYPEROS_SYNCCONFL_H

/* Two saves of one game, and a game's older saves (DESIGN.md 11.83; my
 * picks: Ask at the Start, Thinning Out, 30 Days).
 *
 * Two handhelds that played one game while they could not reach each other
 * both changed its save. Syncthing keeps both: the newer by the file's time
 * keeps the name ("Moss Knight.srm"), the other is renamed
 * "Moss Knight.sync-conflict-20261211-143012-BRK0C11.srm" and goes to every
 * device. The seven characters in that name are NOT the copy's maker: they
 * are the device that changed the file that WON, the one under the game's
 * own name now (Syncthing 2.2.0, lib/model/folder_sendrecv.go, performFinish:
 * moveForConflict(name, file.ModifiedBy) with `file` the incoming winner),
 * and the date is when the copy was made, on whichever device made it (a
 * computer in the middle makes them too). Each file is decided alone, by
 * its own time: the save can go one way and the auto state the other.
 *
 * So the question at the next start is asked of versions, not of names: each
 * auto state with the battery save it was made with (the save mark Diatom
 * ends a state with, src/resumesave.h) and its picture, and each save no
 * state was made with alone; each by the handheld that was playing the game
 * when it was written (its Play Time session, src/synclists.h), and when.
 * The one picked takes the game's own names, its save, its state and its
 * picture together; every other copy goes into the folder's older copies
 * (.stversions at the root of its Syncthing folder, under a name of its own
 * with the time it goes there: src/syncolder.h), which Syncthing does not
 * sync and keeps 30 days.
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
 * first; how many (at most SYNCCONFL_MAX). `by` is the seven characters in
 * the copy's name: the device whose change WON against it, not its maker. */
int syncconfl_find(const char *dir, const char *file, syncconfl_file *out, int max);

/* Both, newer first, for the question: the save as it is and its newest
 * conflict copy. False when `file` has no conflict copy. */
bool syncconfl_pair(const char *dir, const char *file, syncconfl_file out[2]);

/* The player's pick: `keep` (the file's own name, or one of its conflict
 * copies' names) becomes `file`; every other copy goes into `dir`'s
 * .stversions (src/syncolder.h). False when a rename failed (nothing is ever
 * deleted, and no copy takes the file's name while the file has it). */
bool syncconfl_resolve(const char *dir, const char *file, const char *keep);
/* The same with the older copies in `vdir`: the root .stversions of the
 * Syncthing folder `dir` is in, and `dir`'s path below it (the states'
 * folder is .zyperos, a system's states one folder down). `keep` NULL:
 * the file and every copy of it go there. */
bool syncconfl_resolve_into(const char *dir, const char *vdir, const char *file, const char *keep);

/* `file` in `dir` into the older copies in `vdir`, as src/syncolder.h puts
 * one there (a resume the launcher does not hand Diatom: the state Diatom
 * writes as the game ends would go over it) */
bool syncconfl_set_aside(const char *dir, const char *vdir, const char *file);

/* `name`, a file already in the older copies' folder `vdir`, becomes one of
 * `file`'s there, under a version name nothing has, written out on the card */
bool syncconfl_older(const char *vdir, const char *name, const char *file);

/* Two times of one moment on two cards: FAT keeps even seconds; the window
 * ZyperOS's Syncthing folders use (modTimeWindowS) */
#define SYNCCONFL_WINDOW_S 2

/* ---- who played a version ------------------------------------------------ */

typedef struct {
	char by[8];             /* the handheld, its first seven characters */
	long long start;        /* the unix time its session began */
	long seconds;           /* and how long it ran */
} syncconfl_session;

/* A game's sessions as each handheld lists its own in Sync's lists folder
 * (src/synclists.h: <dir>/<its seven>.txt, its "sess" lines of `tag` and
 * `file`), but `skip`'s file (this handheld's, which its own database holds
 * fresher); how many, at most `max` */
int syncconfl_sessions(const char *lists_dir, const char *skip, const char *tag, const char *file,
                       syncconfl_session *out, int max);

/* The handheld that was playing the game at `t`: the one whose session held
 * it, from its start to its end, SYNCCONFL_WINDOW_S either side (a state
 * and a save are written in the session, on its handheld's clock). False,
 * and `by` "", when none did, or sessions of two handhelds did. */
bool syncconfl_played_at(const syncconfl_session *s, int n, time_t t, char by[8]);

/* ---- a game's versions --------------------------------------------------- */

typedef struct {
	char state[SYNCCONFL_NAME];   /* its auto state in the states' folder, by its name there ("" none) */
	char save[SYNCCONFL_NAME];    /* the battery save that state was made with ("" none) */
	char bmp[SYNCCONFL_NAME];     /* the state's picture ("" none) */
	time_t when;                  /* when it was left: its state's time, else its save's */
	bool resumes;                 /* Continue goes on from its state: its own save is here (or it
	                               * is from before the save mark) */
	char by[8];                   /* the handheld that played it ("" not known) */
} syncconfl_version;

typedef struct {
	const char *sdir, *sfile;     /* the saves' folder, the save's own name ("Moss Knight.srm") */
	const char *tdir, *tfile;     /* the states' folder, the auto state's own name (NULL: none) */
	const char *bfile;            /* the auto state's picture's own name */
} syncconfl_game;

/* When `g` has a conflict copy of its save or its auto state: its versions,
 * each handheld's newest one, those that go on from a state before those
 * that start from a save, newer first; how many (at most `max`). The files
 * of one version that are the same as another's (two copies of one file,
 * made on two devices) count once. 0: no conflict copy. */
int syncconfl_game_versions(const syncconfl_game *g, const syncconfl_session *s, int ns,
                            syncconfl_version *out, int max);

/* `file`'s older copies in `dir`/.stversions, newest first; how many */
int syncconfl_versions(const char *dir, const char *file, syncconfl_file *out, int max);

/* Put back an older copy (a name syncconfl_versions gave): the save now
 * goes into the older copies first, so nothing is lost either way */
bool syncconfl_put_back(const char *dir, const char *file, const char *version);

/* Syncthing's name for a version of `file` at `t` ("Moss Knight~20261211-143012.srm") */
void syncconfl_version_name(const char *file, time_t t, char *out, size_t n);

#endif
