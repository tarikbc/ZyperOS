/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef MP4D_INDEX_H
#define MP4D_INDEX_H

#include <stdbool.h>

/* The music index's run (src/mp4index.h): every song under <card>/Music read
 * for its tags, once, into <card>/Music/.media/index.tsv.
 *
 * ON A THREAD OF ITS OWN, BEHIND EVERYTHING. ARTIST and LENGTH read one
 * folder's headers on the socket's thread, a few milliseconds a track; a
 * whole card is minutes of that, and a command, a track's end or the bars
 * must never wait on it. So the run has its thread, at idle priority for the
 * processor and the card both (src/storage.c's walk_behind), and playing a
 * song costs it nothing but time.
 *
 * Two passes. The first lists the songs as the launcher's scan finds them
 * (Music/<artist>/<album>/<tracks> and Music/<name>/<tracks>, src/mp4lib.h)
 * and keeps the line of every one whose size and time are still the file's.
 * The second reads the others. The file is written again every
 * INDEX_SAVE_MS of reading, so a daemon stopped halfway has lost little,
 * and at the end only when something changed: a card that did not change
 * costs its listing and no write.
 *
 * Told through the main thread (`wake`), which sends what index_take gives. */

/* A minute. The file was written again every 200 songs read, the whole of it
 * each time: a first run over fifty thousand songs wrote 9 MB two hundred
 * and fifty times, 2 GB to the card for a file of 10 MB. */
#define INDEX_SAVE_MS 60000

/* Start a run over `card`, for the asker's number `asker`. One at a time: a
 * run under way for the same card goes on, as this asker's from here (its
 * number said from the next word on), and one for another card is stopped
 * first.
 *
 * The number is the asker's own for each run it asks for, and every word of
 * the run says it. The last word of a run is said again to each new
 * connection (index_take's `all`), so a launcher that has just started hears
 * the end of a run an earlier launcher asked for; by the number it knows
 * that end is not the end of the run it asks for itself. */
void index_start(const char *card, unsigned asker, void (*wake)(void));
/* Stop the run and wait for its thread; nothing when none runs */
void index_stop(void);

typedef struct {
	int  done, n;      /* songs read of the songs to read */
	int  songs;        /* songs in the index so far */
	bool end;          /* the run is over */
	bool changed;      /* ...and it wrote the file */
	unsigned run;      /* whose run: the number it was asked for with */
} index_status;

/* What there is to say since the last take, or always with `all`; false
 * when that is nothing (no run was ever started, or nothing moved) */
bool index_take(index_status *st, bool all);

#endif
