/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYNCHOLD_H
#define ZYPEROS_SYNCHOLD_H

/* The files of a game that did not end as usual wait on this handheld until
 * Sync has the other devices' lists.
 *
 * Syncthing looks at every folder as it starts, and what it finds is what it
 * shares. Sync knows which files were still open as the handheld went off,
 * and says of those that they wait, before that first look:
 *
 *   the note   one small file, written in place and out to the card before
 *              Diatom has the game, and again once the game's files are out
 *              on the card. Still open at the next start: that game did not
 *              end as usual. Two slots, each write in the one that is not the
 *              newest, so the one before it is there until a write is whole;
 *              a slot that says nothing means a game was open, not which.
 *   the hold   lines at the top of a folder's .stignore: Syncthing leaves
 *              alone what they match. Taken away with the file still not
 *              there, Syncthing 2.2.0 gives the file an empty version
 *              (lib/model/folder.go, scanSubdirsDeletedAndIgnored), so the
 *              other device's copy comes.
 *   the wait   a comment line beside them: a file let go of and still to
 *              come. A game started before it came has its own held first,
 *              so the two are kept side by side.
 *
 * What the player deletes is a delete on every device, as always.
 *
 * POSIX only, no SDL: tools/synchold-check.c holds it on scratch folders. */

#include <stdbool.h>
#include <stddef.h>

#define SYNCHOLD_NAME 1100
#define SYNCHOLD_SLOT 4096     /* one page, one write */

/* What a note names: a game (its Roms folder, its save's stem, its states'
 * base), or a rename (the folder's root, the name it has, the name to come) */
typedef struct {
	char a[SYNCHOLD_NAME], b[SYNCHOLD_NAME], c[SYNCHOLD_NAME];
	long long at;   /* when it was opened, unix seconds */
} synchold_names;

typedef enum {
	SYNCHOLD_SHUT,      /* nothing was open */
	SYNCHOLD_OPEN,      /* what it names was */
	SYNCHOLD_UNKNOWN,   /* something was: it does not say what */
} synchold_state;

/* The note's file made, both slots, so that opening it later writes in place
 * and nothing else; one that is there is left as it is */
bool synchold_make(const char *path);
/* Each written out to the card before it returns; false when it could not be */
bool synchold_open(const char *path, const synchold_names *n);
bool synchold_shut(const char *path);
synchold_state synchold_read(const char *path, synchold_names *n);

/* `rel`, a path in the folder, as a line that matches it alone, in any case:
 * Sync may share a file in another device's spelling (src/synccase.h), and
 * the note has the game's own. False, and `out` empty, for a name with a
 * control character: a name is one line, or it is not written. With a "/" at
 * its end, which no file's name has: every file in that folder. */
bool synchold_line(const char *rel, char *out, size_t n);
/* The hold in a .stignore's text, its lines alone; "" none. The caller frees. */
char *synchold_take(const char *stignore);
/* The text with `held` as its hold ("" none), the rest of it as it was */
char *synchold_put(const char *stignore, const char *held);
/* Whether the hold matches `rel`; whether it waits for it */
bool synchold_holds(const char *held, const char *rel);
bool synchold_waits(const char *held, const char *rel);
/* Whether it holds anything at all: a file only waited for is let go of */
bool synchold_any(const char *held);
/* `held` with a line for `rel` more, held or waited for (the other one of
 * the two gone); `held` is freed */
char *synchold_add(char *held, const char *rel, bool wait);
/* The next line of a hold for every file in a folder, held or waited for:
 * the folder with its "/" into `rel`. `*at` starts as the hold. */
bool synchold_next_in(const char **at, char *rel, size_t n, bool *wait);
/* `now` with the lines of `was` still to be decided after its own: all but
 * those of the `n` names in `done`, which a line for a whole folder left in
 * lets through; `now` is freed */
char *synchold_keep(char *now, const char *was, const char *const *done, int n);
/* Whether two holds have the same lines, in any order */
bool synchold_same(const char *a, const char *b);

/* A folder's hold on the card, and written there: out on the card, its name
 * too, before it returns */
char *synchold_load(const char *root);
bool synchold_save(const char *root, const char *held);
/* The same with `lines` as all the rest of the file */
bool synchold_write(const char *root, const char *held, const char *lines);
/* Those of `lines` (NULL after the last) that it has not got, at its end: a
 * folder that Syncthing had before Sync knew of them. One with no .stignore
 * yet is left. */
bool synchold_more(const char *root, const char *const *lines);

#ifdef SYNCHOLD_CHECK_SLOW
/* tools/synchold-check.c: time in a write, the clock put on, files flushed */
void synchold_check_slow(void);
void synchold_check_open(void);
extern long long synchold_check_clock;
extern int synchold_check_flushed;
#endif

/* The files of `rels` in `root` that are not there, are empty, or that the
 * card can't say of, held; and one that was waited for, there or not. How
 * many it holds more, -1 when it could not be written */
int synchold_files(const char *root, const char *const *rels, int n);
/* Every file waited for in `root` that is not there, held again; as
 * synchold_files */
int synchold_again(const char *root);
/* Every file not there that ends in one of `ends`, `deep` folders down (0 or
 * 1): what is there and not empty is let through by name */
int synchold_all(const char *root, const char *const *ends, int nends, int deep);

/* A core's own folder, `deep` folders down: every file empty since `since`
 * (0: every empty one) held. A core writes in place, so its file always has its name; one that
 * was empty before the game is as it should be. As synchold_files */
int synchold_empty(const char *root, long long since, int deep);
/* Its files written since `since` out on the card, and their folders */
void synchold_sync_new(const char *root, long long since, int deep);

/* The files, and the folders they are in, out on the card: the ones written
 * since `since` (unix seconds; 0: all), and each folder whatever its files
 * say: a rename gives a file its name and leaves its time. One that is not
 * there is none */
void synchold_sync(const char *root, const char *const *rels, int n, long long since);

#endif
