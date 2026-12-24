/* A Java game's records put back as a state has them (procstate.h), all of
 * them or none, whenever the power goes.
 *
 * A game's records are several files that belong together, an index and what
 * it lists. The state's are written beside the card's first (RECSUM_NEW), and
 * with all of them on the card a note is, at a place of its own, that says
 * which folder and which files: from there on the state's records are the
 * game's. What is left, the old ones gone and the new ones in their places,
 * is done from the note, and again from it at the next start when it was cut
 * off, before the game reads a record.
 *
 * The note also has a sum of each file, as it was and as the state has it. A
 * ZyperOS from before the note may have run the game in between, and then its
 * records are newer than the state's: they stay, and the load is given up. So
 * it is when the folder is gone. A record that cannot be read says nothing:
 * the note stays.
 *
 * On FAT and exFAT a cut inside a rename can leave both names on one data, and
 * what deletes or writes over one of them takes it from the other. So a new
 * one goes to its place only where that does not hold it already, and one
 * that is left goes by leftover.h's rule. Each folder has a note of its own, so one such game stops
 * no other game's loads. */
#ifndef DIATOM_PROCRECORDS_H
#define DIATOM_PROCRECORDS_H

#include <stdbool.h>
#include <stddef.h>

/* Where the note of the records folder `dir` is: beside `key`, the path of
 * this card's key for its states */
bool pr_note(const char *key, const char *dir, char *out, size_t n);

/* The records in the work folder `work` (PF_RECORD_PREFIX) into `dir`, and
 * no other file left there. `note` is the note's path. False with the card's
 * as they were, unless a rename failed on a card that fails. */
bool pr_put(const char *work, const char *dir, const char *note);

/* What a cut-off pr_put had left to do, if anything. False: there is some
 * and it could not be done. */
bool pr_finish(const char *note);

/* pr_finish for every note there is beside `key`, each by itself. How many
 * could not be done. */
int pr_finish_all(const char *key);

#endif
