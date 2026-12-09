/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SNAPSHELF_H
#define ZYPEROS_SNAPSHELF_H

#include <stdbool.h>
#include <stdint.h>

/* When the shelf's focused cover turns into its video snap, and back.
 *
 * My picks in the Scraper lab, 2026-11-06 (DESIGN.md 11.19): after a
 * game has had the focus for SNAPS_WAIT_MS (hold-snap, 1 s; the bar under the
 * cover fills meanwhile), its snap plays; halfway there, at SNAPS_ASK_MS, it
 * is asked for held, so its first picture is ready when the bar is full
 * (2026-11-07). When that picture is there, the cover turns into it
 * over **turn** (300 ms),
 * widening to the snap's own shape; it loops. When the focus moves the snap
 * is gone at once - the card is already sliding away - and when a menu opens
 * over the shelf, or the screen goes dark, it goes back to the cover over
 * **quick** (120 ms). Either way the daemon is told to stop that same frame,
 * so nothing is decoded that nobody sees.
 *
 * Pure: the caller says what is focused and whether the shelf is in front,
 * this says what to ask the daemon for and how far the cover has turned.
 * tools/snapshelf-check.c holds the timing. */

typedef enum { SNS_IDLE, SNS_WAIT, SNS_ASKED, SNS_IN, SNS_PLAY, SNS_OUT } sns_phase;

typedef struct {
	sns_phase phase;
	char      key[1024];     /* the focused game's snap, "" for none */
	uint32_t  t;             /* when the phase began */
	float     from;          /* how far it had turned when it began to go back */
	/* The Video view's (DESIGN.md 11.57): no rest, the snap asked for the
	 * frame the focus comes, not held, its sound with it */
	bool      at_once;
	/* This frame, something is over the shelf: a page (X's details) or a
	 * menu. On the Video view (`at_once`) a snap turning in or playing
	 * then stays, held on its picture (asked for held: the daemon waits),
	 * rather than going and leaving the game's card to show through as
	 * the page comes; it plays on from there when the shelf is in front
	 * again. A move, the dark screen and a game still take it away. */
	bool      covered;
} snapshelf;

/* One frame. `path` is the focused game's snap file, or "" when it has none
 * (or snaps are off, or the console's are). `front` says the shelf is what
 * is on screen, still, lit and with nothing over it (and `covered` why not,
 * when it is a page or a menu). `picture` says the snap
 * asked for has its first picture. Returns the snap to ask the daemon for,
 * "" for none, puts in *hold whether it is asked for held (its first picture
 * only, while the bar still fills), and in *k how far the cover has turned
 * into it, 0 to 1, eased. */
const char *snapshelf_step(snapshelf *s, const char *path, bool front,
                           bool picture, uint32_t now, bool *hold, float *k);

/* Whether the cover is turning one way or the other: a frame is wanted. */
bool snapshelf_moving(const snapshelf *s);

/* WHICH FILE, AND WHEN TO LOOK AGAIN. The shelf works out the focused
 * game's snap file when the focus moves, not every frame (a stat or two).
 * It must also look again when the card's media changed under the same
 * focus: a Box Art run from a shelf, or MENU > Scraper, can bring the very
 * game's snap while the shelf keeps its focus under the page (2026-11-14,
 * on the Pixel 2: a video downloaded from A4 did not play by itself back on
 * the game list). A run says so with
 * snapshelf_media_changed; snapshelf_refocus compares where the file was
 * worked out with where the shelf is now, generation and all. Pure. */
typedef struct {
	int         sys, cursor;
	const char *file;        /* the game's file, relative to its system */
	unsigned    gen;         /* snapshelf_media_gen() when worked out */
} snapshelf_at;

void snapshelf_media_changed(void);
unsigned snapshelf_media_gen(void);
bool snapshelf_refocus(snapshelf_at was, snapshelf_at now);

#endif
