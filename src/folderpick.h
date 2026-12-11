/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_FOLDERPICK_H
#define ZYPEROS_FOLDERPICK_H

/* Which folder a system's shelf reads on a card, by EmulationStation's names
 * (config/systems.cfg, es lines): the one rule for both cards. A shelf reads
 * ONE folder of a card's games root: the system's own (systems.cfg's) while
 * it has a game, and otherwise the one of its EmulationStation names with the
 * most games, the first listed on a tie (lib_folder_pick). The system card's
 * root is Roms/ (src/shelfbuild.c); a second card's is wherever it keeps its
 * games (card2_games_root, src/card2lib.h).
 *
 * No SDL and no shelf: the second card's listing runs it on its own thread,
 * and tools/card2lib-check.c links it with src/library.c and src/config.c. */

#include "config.h"
#include "library.h"

#include <stdbool.h>
#include <stddef.h>

/* A games root's folders, read once for a choice: one listing of about forty
 * entries */
typedef struct {
	char (*name)[LIB_NAME];
	int  n;
	bool read;
	int  err;      /* why the root could not be read whole: an errno, or 0 */
} roms_dirs;

/* The folders of a root a choice could not read (lib_read_fault: a damaged
 * card's EIO), by their names as the card spells them, each once */
typedef struct {
	char (*name)[LIB_NAME];
	int  n;
} roms_unread;

void roms_unread_add(roms_unread *u, const char *name);
void roms_unread_free(roms_unread *u);

void roms_dirs_read(const char *root, roms_dirs *d);
void roms_dirs_free(roms_dirs *d);
/* The folder of that name in the root, as the card spells it, in any case:
 * exFAT and FAT take any case, an ext4 card or a host may not */
const char *roms_dirs_find(const roms_dirs *d, const char *name);

/* Which folder of `root` the system whose own folder is `home` and whose
 * EmulationStation names are `es` reads, into `folder` (`fn` bytes), with
 * its listing in `out` (lib_scan_listing). The losers are named in the log
 * as "<log>: <tag> does not read <shown>/<folder>", `shown` being how the
 * log names the root ("Roms"). `tag` is for the log only. A folder it reads
 * that the card cannot (lib_read_fault) has no games for the choice and is
 * named in `unread` when given (the second card's listing says them). */
void lib_folder_choose(const char *root, const char *log, const char *shown,
                       const char *tag, const char *home, const char *es,
                       const char *exts, const roms_dirs *d,
                       char *folder, size_t fn, game_list *out, roms_unread *unread);
/* The same, each folder it reads saying how far it has got as it goes
 * (lib_scan_listing_seen): the start's read again counting with it */
void lib_folder_choose_seen(const char *root, const char *log, const char *shown,
                            const char *tag, const char *home, const char *es,
                            const char *exts, const roms_dirs *d,
                            char *folder, size_t fn, game_list *out, roms_unread *unread,
                            lib_seen_fn seen, void *ctx);

#endif
