/* SPDX-License-Identifier: GPL-3.0-only */
/* Zyper's pop-up while a start reads the card again, on the home and the
 * games shelf (DESIGN.md 11.79): its life and its words, the drawing being
 * src/shelf_draw.c's (libpop_draw), on the song pop-up's slab (11.22).
 *
 * A start shows the saved library at once (src/savedlib.h) and reads the card
 * again behind it (lib_check, src/shelfbuild.h); Rescan Folder and File
 * Transfer read it again the same way (lib_read_again, src/xfer_screen.h). A
 * start's read, which nobody asked for, shows nothing while it reads, however
 * long it takes. A read the player asked for (Rescan Folder, closing File
 * Transfer) comes up at once with "Updating the library" in **label** under
 * the games it has found so far in **meta**, the count growing as the card is
 * read.
 *
 * At its end the shelves are built again and the pop-up says what changed, a
 * fact a line: the new games, or the games gone when none came, under the
 * systems that came ("4307 new games" under "4 new systems"), else the games
 * gone beside new ones, else "On the shelves now". It comes in from nothing
 * when it was not up, in place when it was. A read nobody asked for says its
 * end only when games came or went, never "No new games"; a read the player
 * asked for always says its end, "No new games" under "The card is as the
 * shelves show it" when nothing changed. Held **hold-short** from the end,
 * then out over **fade-out**. A read whose answer is nobody's (the card read
 * again meanwhile: a game deleted) puts the pop-up away over **fade-out**. A
 * read begun while the last one's words are still up takes the slab where it
 * is.
 *
 * In over **quick** on **out**, sliding down LIBPOP_RISE as it fades up, as
 * the song's; again when it comes back after another screen had the display
 * or the song pop-up had its place (libpop_again). The end's words change it
 * in place, with no second slide.
 *
 * Pure: no SDL, the caller's milliseconds, so tools/libpop-check.c holds it. */
#ifndef ZYPEROS_LIBPOP_H
#define ZYPEROS_LIBPOP_H

#include <stdbool.h>
#include <stddef.h>

#include "songpop.h"

#define LIBPOP_RISE SONGPOP_RISE

typedef enum {
	LIBPOP_NONE,        /* nothing up */
	LIBPOP_READING,     /* "Updating the library" and the games found so far */
	LIBPOP_RESULT       /* what changed */
} libpop_show;

typedef struct {
	bool     reading;   /* the read is under way */
	unsigned began;     /* when it began */
	bool     asked;     /* the player asked for it: up at once, its end said;
	                     * else it shows nothing while it reads */
	int      found;     /* the most games it has said it found */
	bool     seen;      /* its state has been up */
	bool     result;    /* its end is being said */
	bool     fading;    /* put away with nothing to say */
	unsigned ended;     /* when it ended */
	int      added, gone, systems;
	unsigned shown_at;  /* when the slab began to come in, or in again */
	unsigned serial;    /* one more as it comes up and as its end is said:
	                     * for the caller's Zyper, who hops at each */
	bool     on;        /* the slab is up, or due to be */
} libpop;

/* A read began at `now`: nothing up while it reads for a start's, up at once
 * for one the player `asked` for. Over the last read's words still up, it takes the
 * slab where it is. */
void libpop_begin(libpop *p, unsigned now, bool asked);
/* The read under way is one the player asked for too (Rescan Folder while
 * the start's runs): up at once, and its end said */
void libpop_ask(libpop *p);
/* The games it has found so far; the count only grows */
void libpop_found(libpop *p, int games);
/* It ended at `now`: `known` false when its answer is nobody's, else the
 * games new on the card, the games gone and the systems new on the home */
void libpop_end(libpop *p, bool known, int added, int gone, int systems, unsigned now);
/* What is up at `now`, its opacity, 0 to 1, and how far above its place it
 * still is, in units. LIBPOP_NONE when nothing is, and from then it is off
 * until the next begin. */
libpop_show libpop_at(libpop *p, unsigned now, float *alpha, float *rise);
/* Back after being away (another screen had the display, or the song's
 * pop-up its place): it comes in again from `now` */
void libpop_again(libpop *p, unsigned now);
/* When the read's state comes up if it is still going: the redraw clock's,
 * so the frame that shows it is drawn. Only a read the player asked for
 * comes up while it reads; UINT_MAX when none is due. */
unsigned libpop_due(const libpop *p);
/* The two lines of `what`, in the language that is on: the small one over
 * the slab's (`head`, meta) and the large one (`body`, label) */
void libpop_words(const libpop *p, libpop_show what, char *head, size_t hn, char *body, size_t bn);

#endif
