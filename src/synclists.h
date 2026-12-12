/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYNCLISTS_H
#define ZYPEROS_SYNCLISTS_H

/* Favorites and Play Time across a player's handhelds (DESIGN.md 11.80; my
 * pick in the Sync lab: Everything). Both are rows of library.db (fav.,
 * sess.; src/favorites.h, src/stats.h), a live SQLite file: synced whole, two
 * handhelds' changes would meet as one file against another and one would
 * be lost. So each handheld writes what it has as a small text file of its
 * own in Sync's lists folder (<card>/.userdata/shared/sync/lists/<its
 * device's first seven characters>.txt), which only it ever writes, and
 * reads the others' into its own database. Recents follow Play Time: they
 * are made from the sessions.
 *
 *   zyperos-lists<TAB>1
 *   name<TAB>Pixel 2 7F2A
 *   fav<TAB><tag><TAB><file><TAB><1 or 0><TAB><unix time of the change>
 *   sess<TAB><start>.<clock>.<tag><TAB><file><TAB><seconds><TAB><how it ended>
 *
 * A favorite is a game's last word: on or off, and when, the newest of all
 * the handhelds' winning (a removal is kept as a 0, so it travels too). A
 * session is a fact: each handheld lists the ones it played itself (closed
 * ones; an open one is a game still running or lost), and every handheld
 * adds the ones it does not have. A row read from another handheld is never
 * written back into this one's file as its own.
 *
 * One pass, synclists_merge, at each of Sync's edges (a game's end, before
 * one starts, the lists folder changed): the others read, this one's
 * database brought up to them, and this one's file written again only when
 * its text changes, so nothing syncs for nothing.
 *
 * No SDL: tools/sync-check.c runs it on a scratch library database. */

#include <stdbool.h>

#include "db.h"

typedef struct {
	int favs_on, favs_off;      /* favorites the others turned on and off here */
	int sessions;               /* sessions the others played, added here */
	bool wrote;                 /* this one's file written (its text changed) */
} synclists_result;

/* `dir` the lists folder, `self` this handheld's seven characters, `name`
 * its name (for whoever reads the file), `now` the unix time. False only
 * when this one's file could not be written. */
bool synclists_merge(db *lib, const char *dir, const char *self, const char *name, long long now,
                     synclists_result *out);

#endif
