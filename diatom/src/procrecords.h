/* A Java game's records put back as a state has them (procstate.h), all of
 * them or none, whenever the power goes.
 *
 * A game's records are several files that belong together, an index and what
 * it lists. The state's are written beside the card's first (RECSUM_NEW), and
 * with all of them on the card a note is, at a place of its own, that says
 * which folder and which files: from there on the state's records are the
 * game's. What is left, the old ones gone and the new ones in their places,
 * is done from the note, and again from it at the next start when it was cut
 * off, before the game reads a record. */
#ifndef DIATOM_PROCRECORDS_H
#define DIATOM_PROCRECORDS_H

#include <stdbool.h>

/* The records in the work folder `work` (PF_RECORD_PREFIX) into `dir`, and
 * no other file left there. `note` is the note's path. False with the card's
 * as they were, unless a rename failed on a card that fails. */
bool pr_put(const char *work, const char *dir, const char *note);

/* What a cut-off pr_put had left to do, if anything. False: there is some
 * and it could not be done. */
bool pr_finish(const char *note);

#endif
