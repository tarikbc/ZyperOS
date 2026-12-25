/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SAVEDLIB_H
#define ZYPEROS_SAVEDLIB_H

/* The saved library: each console folder's listing as the card last had it
 * (lib_scan_listing - the games' files and names, and what was left out), so
 * a start can put the shelves up without reading the card first, and read it
 * after (src/shelfbuild.h, lib_check). Titles and the shelves' order are not
 * in it: they come from the database at every start, as they always did.
 * Each game's added time is (Recently Added's), so no start reads it off
 * the card again.
 *
 * A system whose shelf shows several folders (src/library.h, "The folders of
 * one shelf") has a listing for each, the shelf's own folder's before its
 * siblings': a start that knows none of them tells the own by that.
 *
 * One file in .userdata/<device>, text, one line per game. It is a cache and
 * nothing more: a missing, unreadable or foreign file (another version wrote
 * it) is no saved library, and the start reads the card as it always did. */

#include "library.h"

#include <stdbool.h>

typedef struct {
	char      folder[LIB_NAME];
	char      exts[LIB_NAME];
	game_list list;           /* a listing: no titles, the folder's order */
	bool      taken;          /* moved out by savedlib_take */
} saved_shelf;

typedef struct {
	saved_shelf *shelves;
	int          count;
} saved_lib;

/* Read `path` into `out`, true when it was a saved library `version` wrote.
 * False leaves `out` empty. */
bool savedlib_load(const char *path, const char *version, saved_lib *out);

/* Move the listing saved for `folder` with `exts` into `out` (lib_free'd
 * first), true when there was one. A folder saved with other extensions is
 * another listing, and not taken. */
bool savedlib_take(saved_lib *s, const char *folder, const char *exts, game_list *out);

/* The added times `s` has for the games of `l` in its folder `sib`
 * (game_entry.sib) that have none yet (LIB_ADDED_UNKNOWN), matched by file in
 * its shelf of `folder` and `exts`: a listing read off the card again keeps
 * the times the file had, so only its new games need lib_added. A second
 * card's games (game_entry.card) are left alone, as the file has none of
 * them. How many it filled. */
int savedlib_fill_added(const saved_lib *s, const char *folder, const char *exts, int sib,
                        game_list *l);
/* Shelves no one took: folders the systems no longer have */
int savedlib_untaken(const saved_lib *s);

void savedlib_free(saved_lib *s);

/* One folder's listing, for savedlib_write: the games of `list` in it, a
 * shelf's own folder's (`sib` 0) or a sibling's (game_entry.sib), and what
 * its scan left out, from `left` (its `skipped` and `skipped_eg` alone) or,
 * when NULL, from `list` */
typedef struct {
	const char      *folder;
	const char      *exts;
	const game_list *list;
	int              sib;
	const game_list *left;
} savedlib_row;

/* Write `n` listings to `path` for `version`, whole or not at all */
bool savedlib_write(const char *path, const char *version, const savedlib_row *rows, int n);

#endif
