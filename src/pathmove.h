/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PATHMOVE_H
#define ZYPEROS_PATHMOVE_H

#include <stdbool.h>
#include <stddef.h>

/* "This path is now that path": the one way the system says that a file or
 * a folder of a card has moved, to everything that keeps its path.
 *
 * A thing on a card is known by its path: a playlist's line, a favorite, the
 * record of what was played, a kept place, what Album Art remembers. When
 * the path changes and they are not told, each goes on naming a place that
 * is empty: a playlist loses its songs. So whoever moves something says so
 * here, once, and each store that keeps paths listens (pm_listen).
 *
 * THE FORM. A pair is a file or a folder at `from` that is at `to` now; a
 * folder takes all that is in it. Both are whole paths from /, with no slash
 * at the end, so a pair names its card by itself and may cross from one card
 * to the other. Names are whole: "Music/Doolittle 2" is not in
 * "Music/Doolittle". One go has up to PM_MAX pairs in their order, folded
 * by whoever says them: a chain or a swap is one `from` and one last place.
 * The first pair that holds a path is the one that moves it, so a file that
 * has its own pair comes before the folder it was in.
 *
 * THE RULES a listener keeps:
 *   - It gets the whole go in one call: it reads its store once, changes
 *     every path at or under a `from` (pm_path), and writes it once.
 *   - Told twice is told once: after the first time nothing is at `from`.
 *     The call tells a listener each go once, and in the goes' order: one
 *     that could not write a go is told no later go before it, since a
 *     later go's `from` can be an earlier one's `to`.
 *   - The pairs of one go are all at once: {A to B, B to A} is a swap, and
 *     each path is moved by the first pair that holds it as it was BEFORE
 *     the go.
 *   - Nothing is written over. Where the store has something of its own at
 *     `to`, that stays and wins, and what it had at `from` stays there.
 *   - A path it does not know changes nothing, and is no error.
 *   - It says false only when its store could not be written.
 *
 * WHAT THE CALL DOES. A pair whose `to` is not on the card when the go is
 * said (pm_moved) is left out before any listener sees it. The go is written down
 * first, in one note (pm_note_at), so a power cut between two listeners is
 * finished at the next start (pm_recover). A go that a listener could not
 * write is kept for that listener, with every go after it, and it takes them
 * in their order as soon as it can write: at the next go, or at a start.
 * So "A to B" kept and then "B to C" is A to C for the listener that was
 * owed, and a delete (pm_removed) waits its turn behind a move of the same
 * place. What the listeners took of a go is written down before the next go
 * is said to anybody. A kept go is asked again at every start of the
 * launcher for as long as the listener's store is there; it is given up,
 * with a line in the log, only for a listener that says its store is lost
 * (`lost`), after PM_TRIES starts.
 *
 * WHAT IS LEFT OPEN, known and kept so for 1.1.3: a listener's own write
 * and the note's write of "this listener took it" are two writes. A power
 * cut in the few milliseconds between them says that one go to that one
 * listener again at the next start. For a plain go that changes nothing; a
 * go with a swap or a chain in it is then swapped back, or carried a step
 * too far, in that one store. The same for a listener of several files (the
 * playlists) that wrote some and then met a write error: it answers no, and
 * the files it wrote hear that go again. Closing both needs each store to
 * write the go's number together with its own change.
 *
 * pm_move is for a move the system makes itself: the same, with the renames
 * inside, for all of it or none. The note, then the listeners, then each
 * rename; a listener that cannot write or a card that refuses turns the
 * listeners back and leaves every file where it was. After a power cut the
 * first pair decides: where it is, the others follow, the listeners with
 * them.
 *
 * Pure: files and strings, no SDL, no database. tools/pathmove-check.c
 * holds it, the power cuts too. */

#define PM_MAX   4096
#define PM_PATH  2048             /* a whole path */
#define PM_TRIES 5                /* the launcher's starts after which a go is given up for a listener whose store is lost */

typedef struct { const char *from, *to; } pm_pair;

/* Named by its fields, { .name = ..., .moved = ... }: the ones a listener
 * leaves out are NULL. */
typedef struct {
	const char *name;             /* for the log, and the note: one name a listener */
	bool (*moved)(const pm_pair *p, int n);
	/* Files or folders that are gone from the card (pm_removed): what the
	 * store keeps for a path at or under one of them (pm_in) goes with it,
	 * so that another file that comes to the path later does not find it.
	 * NULL for a store that keeps what it has: a playlist keeps the line
	 * of a song it does not find, and what Album Art remembers of an album
	 * is good for the album if it comes back. False only when the store
	 * could not be written. */
	bool (*removed)(const char *const *path, int n);
	/* True when the store cannot come back: its card is out for good. A go
	 * kept for a listener is asked again at every start for as long as its
	 * store is there; only for one that says so here is it given up, after
	 * PM_TRIES starts. NULL: never lost (a file of the system card, the
	 * database). */
	bool (*lost)(void);
} pm_listener;

/* One more listener, told after those before it: at the start, before any
 * go. `l` must stay. */
void pm_listen(const pm_listener *l);
/* Where the note is kept: a file of the system card, in a folder that is
 * there. Before any go; with none, a go is said and not written down. */
void pm_note_at(const char *file);
/* One more card, by the folder it is mounted at: a pair's two paths are
 * each on a card, under its top, with no part that is empty, "." or "..".
 * A pair that is not so is no pair (pm_moved says -1, pm_move 0). The note
 * is a file of a card, which other hands can write: a note with such a pair
 * is not followed at all, and the call's own renames follow no link
 * (src/pathat.h), so nothing a card says moves a file that is not on a
 * card. NULL forgets them all (the check's). */
void pm_root(const char *root);

/* `path` at or under one of the go's `from`s, as the same path at or under
 * its `to`, into `out`: the first pair that holds it. False for a path no
 * pair holds, and for one that does not fit. */
bool pm_path(const pm_pair *p, int n, const char *path, char *out, size_t size);

/* The card has these moves already. How many pairs were said (their `to` on
 * the card), also when a listener could not write: the go is then kept for
 * that listener (pm_owed). -1 only for a go that is not one, of which
 * nothing was said: more than PM_MAX, or a pair that is no pair. */
int pm_moved(const pm_pair *p, int n);
/* How many goes are written down still: said to some listeners, and owed to
 * one that could not write */
int pm_owed(void);

/* These files or folders are gone from the card for good: a delete, not a
 * move. Whole paths as a pair's are; one that is still on the card is left
 * out. How many were said; -1 for a list that is not one (more than PM_MAX,
 * a path that is no path of a card), of which nothing was said. Written
 * down and said in the same order as the moves: a listener that is owed a
 * move hears the delete after it. */
int pm_removed(const char *const *path, int n);
/* Whether `path` is one of `gone` or in one of them */
bool pm_in(const char *const *gone, int n, const char *path);

/* The system's own move. Each pair whose `from` is on the card goes to its
 * `to`; the first pair's must be. How many were moved; 0 when nothing
 * changed: the first is not there, a `to` is, a `to` is inside its `from`,
 * a go is still written down, a listener could not write or the card
 * refused. */
int pm_move(const pm_pair *p, int n);

/* What is written down, said again and finished. True when nothing is
 * written down after it. With nothing written down it is one look for the
 * note's file. */
bool pm_recover(void);

#ifdef PATHMOVE_CHECK
/* tools/pathmove-check.c's power cut: the call stops as it is at its
 * `pm_cut`-th step (0 never) and returns -2, the card left so */
extern int pm_cut;
#endif

#endif
