/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_FOLDERPICK_H
#define ZYPEROS_FOLDERPICK_H

/* Which folders a system's shelf reads on a card, by EmulationStation's names
 * (config/systems.cfg, es lines): the one rule for both cards. A shelf has
 * one folder of a card's games root as its own: the system's (systems.cfg's)
 * while it has a game, and otherwise the one of its EmulationStation names
 * with the most games, the first listed on a tie (lib_folder_pick). Every
 * other of those folders with a game in it is a sibling, whose games join the
 * same shelf after its own, in the es line's order (src/library.h, "The
 * folders of one shelf"): a card from Knulli has Arcade's games in cps1, cps2
 * and cps3. The system card's root is Roms/ (src/shelfbuild.c); a second
 * card's is wherever it keeps its games (card2_games_root, src/card2lib.h).
 *
 * No SDL and no shelf: the second card's listing runs it on its own thread,
 * and tools/card2lib-check.c links it with src/library.c and src/config.c. */

#include "config.h"
#include "library.h"
#include "savedlib.h"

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

/* A sibling folder's listing: its number (game_entry.sib, which each of its
 * games has too), its name as the card spells it, and its games, less those
 * another of the folders is listed with (src/library.h, "Which copy") */
typedef struct {
	int       sib;
	char      folder[LIB_NAME];
	game_list list;
} sib_list;

typedef struct {
	sib_list *of;
	int       n;
} sib_lists;

/* One more, taking `list` (emptied) and marking its games with `sib`; false
 * with no memory, which frees them */
bool sib_lists_add(sib_lists *s, int sib, const char *folder, game_list *list);
void sib_lists_free(sib_lists *s);

/* Which folder of `root` the system whose own folder is `home` and whose
 * EmulationStation names are `es` reads as its own, into `folder` (`fn`
 * bytes), with its listing in `out` (lib_scan_listing), and its siblings'
 * into `sibs` (empty for none). A game two of the folders have under the same
 * launch path is listed once: the copy with a state or a save of its own, and
 * else the shelf's own folder's first and then the es line's order
 * (src/library.h, "Which copy"). The own folder's listing can so be empty
 * while its siblings' are not. Each sibling is named in the log as "<log>: <tag> reads
 * <shown>/<folder> too", and what it had twice, `shown` being how the log
 * names the root ("Roms"). `tag` is for the log only. A folder it reads that
 * the card cannot (lib_read_fault) has no games for the choice and is named
 * in `unread` when given (the second card's listing says them). */
void lib_folder_choose(const char *root, const char *log, const char *shown,
                       const char *tag, const char *home, const char *es,
                       const char *exts, const roms_dirs *d,
                       char *folder, size_t fn, game_list *out, sib_lists *sibs,
                       roms_unread *unread);
/* The same, each folder it reads saying how far it has got as it goes
 * (lib_scan_listing_seen): the start's read again counting with it */
void lib_folder_choose_seen(const char *root, const char *log, const char *shown,
                            const char *tag, const char *home, const char *es,
                            const char *exts, const roms_dirs *d,
                            char *folder, size_t fn, game_list *out, sib_lists *sibs,
                            roms_unread *unread, lib_seen_fn seen, void *ctx);

/* The same folders from the saved library, for a start that reads nothing
 * off the card. lib_folder_saved: the own folder of a system that has no
 * listing under the name it goes by, the first of its EmulationStation names
 * in the file (a shelf's own is written before its siblings), its name into
 * `folder` and its listing into `out`; false when the file has none.
 * lib_sibs_saved: the siblings of a system whose own folder is `own`, each of
 * its EmulationStation names the file has besides. Both take the listings
 * out of `saved`. */
bool lib_folder_saved(saved_lib *saved, const char *es, const char *exts,
                      char *folder, size_t fn, game_list *out);
void lib_sibs_saved(saved_lib *saved, const char *es, const char *exts, const char *own,
                    sib_lists *sibs);

#endif
