/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LIBRARY_H
#define ZYPEROS_LIBRARY_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <strings.h>

#include "db.h"

#define LIB_NAME 256
#define LIB_PATH 544

typedef struct {
	char name[LIB_NAME];  /* unchanged filename stem: art and file identity */
	char title[LIB_NAME]; /* stored catalog title, else cleaned filename */
	char file[LIB_PATH];  /* launch path relative to Roms/<folder>: a filename,
	                       * or "<folder>/<disc>" for a disc-folder game */
	/* The ROM's mtime, for the recently-added sort order, and
	 * LIB_ADDED_UNKNOWN until that order asks for it (lib_added).
	 *
	 * The scan stat'ed every file for it, every boot, whatever order the
	 * shelves were in: 266 ms of the Pixel 2's boot with the page cache
	 * dropped and 93 ms with it warm, for 6002 entries (2026-11-05), for a
	 * key only Recently Added reads. */
	long added;
	/* Sort keys, filled by sort_apply just before a sort that needs them and
	 * meaningless otherwise. They live here rather than in a parallel array
	 * so the entries can be moved by qsort with their keys attached - which
	 * is the whole reason the keys are precomputed. */
	long play_secs;
	long last_played;
	/* The folder the game is in on its shelf: the length of `file`'s
	 * leading folders that are only a place to keep it ("Rom Hacks" of
	 * "Rom Hacks/Gaia.gba", "RPGs" of "RPGs/Xenogears/Disc 1.cue"), 0 for
	 * a game at the top of Roms/<folder>. A disc set's own folder is the
	 * game's, never counted here (src/shelfdir.h). */
	unsigned short dir;
	/* A folder on a shelf (src/shelfdir.h), not a game: how many games are
	 * in it at every depth; 0 for a game. The scan makes none: a shelf
	 * shows them, built from the games' `dir`s. */
	int folder;
	/* The length of `title` before what lib_titles_apart put after it to
	 * tell it from a game of the same title, 0 when it put nothing */
	unsigned short apart;
	/* The card it is on (src/card2lib.h, DESIGN.md "A second card"): 0 the
	 * system card, whose Roms/ every scan reads, or 1 a second card, whose
	 * games join the shelf from its own listing. Where its files are, and so
	 * every path that acts on it, follows (game_roms_root). */
	unsigned char card;
	/* Which of its system's folders on that card it is in: 0 the one its
	 * shelf reads as its own, else a sibling, the folder of one of its
	 * EmulationStation names, by that name's place on the es line counted
	 * from 1 (Arcade's cps2 is 5; "THE FOLDERS OF ONE SHELF" below). `file`
	 * is relative to that folder, and game_folder (src/card2_shelf.h) is
	 * the one that names it. */
	unsigned char sib;
} game_entry;

/* How many of the left-out names a scan keeps for the log. */
#define LIB_SKIPS_SHOWN 3

typedef struct {
	game_entry *items;
	int count;
	bool scanned;
	/* What the scan left out: files of a type this system does not take, and
	 * folders with nothing in them to launch. Counted, with the first few by
	 * name, so the log can answer "I copied it and it is not on the shelf" -
	 * which it could not, since a skip was silent. Dot entries and .media
	 * are not counted: nobody put those there expecting a game. */
	int skipped;
	char skipped_eg[LIB_SKIPS_SHOWN][LIB_NAME];
	/* Why its folder could not be read, its listing's errno (opendir,
	 * readdir), 0 when it was: lib_read_fault says which of them are the
	 * card's own fault, as a damaged exFAT's EIO */
	int err;
} game_list;

/* Whether a listing's error is the card failing to read a folder that is
 * there (EIO, a damaged card's; EACCES; anything else), rather than the
 * folder not there (ENOENT), not a folder (ENOTDIR), a link (ELOOP, on the
 * second card) or memory running out (ENOMEM) */
bool lib_read_fault(int err);

/* Scan Roms/<folder> for files whose extension appears in exts (a comma or
 * space separated list, without dots; empty means take everything). */
/* Whether `ext` (no dot; NULL for a name with none) is one of `list`'s, by
 * that rule and in any case: "SFC" is in "nes,sfc" and in "nes sfc". An empty
 * or NULL list allows everything. The shelf and Box Art both ask this, so the
 * two cannot disagree about which files are games. */
bool lib_ext_allowed(const char *ext, const char *list);
/* Whether a filename is a disc image rather than a cartridge. */
bool lib_is_disc(const char *name);
/* Whether a shelf's games are folders launched by a hook file (ScummVM's),
 * from its extension list. */
bool lib_shelf_hooked(const char *exts);
/* Whether a shelf's games are scripts (Ports'): its folders are the scripts'
 * data, never folders to look into, from its extension list. */
bool lib_shelf_scripts(const char *exts);
/* Whether a folder in a system's folder is one EmulationStation keeps its art
 * in (images, videos, media, boxart, snaps, wheel, box3d...), in any case:
 * never a folder of games on the shelf, and never counted as left out */
bool lib_es_media_dir(const char *name);
/* How deep folders in folders are read on a shelf: deeper than anyone sorts
 * games, and an end to a host's link that leads back up (the card has none) */
#define LIB_DEPTH 8

bool lib_scan(const char *roms_root, const char *folder, const char *exts,
              game_list *out);
/* lib_scan in its two halves, for the saved library (src/savedlib.h): the
 * listing, which is everything read off the card - the games' files and
 * names, in the folder's order, and what was left out - and the finish, the
 * titles from the database and the shelf's order. A listing kept from an
 * earlier scan and finished is what lib_scan would have made of the same
 * folder. lib_scan_listing's answer is lib_scan's. */
bool lib_scan_listing(const char *roms_root, const char *folder, const char *exts,
                      game_list *out);
/* The same, saying as it goes how many games it has found in the folder so
 * far: `seen(n, ctx)` each time that number grows, from the thread the read
 * runs on, so a screen can count with it while the card is read (the start's
 * read again, DESIGN.md 11.79). The top of the folder is counted as its
 * directory is read, a game a file the shelf takes, so a folder of thousands
 * counts up while it is read and not only once it has been; the folders in it
 * as each is gone through. The last number said can be a little over the
 * listing's count, by the discs a playlist beside them hides (the listing's
 * count is the answer). `seen` NULL is lib_scan_listing. */
typedef void (*lib_seen_fn)(int games, void *ctx);
bool lib_scan_listing_seen(const char *roms_root, const char *folder, const char *exts,
                           game_list *out, lib_seen_fn seen, void *ctx);
void lib_scan_finish(const char *folder, game_list *l);
/* A finished list's games added to another's (a second card's games to a
 * shelf, src/card2lib.h), `more` emptied, and the two told apart and put in
 * the shelf's order as one (lib_titles_apart, by name). False with no
 * memory, which leaves `l` as it was. */
bool lib_list_join(game_list *l, game_list *more);
/* A listing's fingerprint: its files, names and left-out count, in any
 * order; a second card's games in it (game_entry.card) and a sibling
 * folder's (game_entry.sib) not counted: each is another listing's */
uint64_t lib_listing_digest(const game_list *l);
/* The same of the games of one folder of a joined shelf, `sib` which
 * (game_entry.sib), `skipped` what its scan left out */
uint64_t lib_folder_digest(const game_list *l, int sib, int skipped);
/* Out of `more`, the games the lists of `before` have already: the same
 * launch path in any case, as the card's exFAT opens them. How many. */
int lib_drop_doubles(game_list *more, const game_list *const *before, int n);

/* An entry's added time before Recently Added has asked for it */
#define LIB_ADDED_UNKNOWN (-1L)
/* The added time of the entry whose launch path is `file` in Roms/<folder>,
 * in the folder `dir` bytes of it name (game_entry.dir): the mtime of its
 * first path part past that, which is the file itself for a loose game and
 * the game's own folder for a disc set (copying a disc into it touches the
 * folder). 0 when it cannot be read, which sorts to the bottom of that
 * order, where "not known when this arrived" belongs. */
long lib_added(const char *roms_root, const char *folder, const char *file,
               unsigned dir);
void lib_free(game_list *l);

/* The display title for a ROM's name: everything up to the first bracketed
 * group that follows a space, so "Contra (USA)" reads as "Contra". Exposed
 * because the play-time screen shows names too and had been printing the
 * cataloging with them - the rule belongs in one place, not two.
 *
 * Give it a name with no extension. `out` should take LIB_NAME bytes. */
void lib_title(const char *name, char *out, size_t n);

/* Resolve a display title by the unchanged folder/file key. Does not reorder
 * entries or change the launch path, stem, stats, or disc-folder grouping.
 * The first there is: the player's own name (db_user_title, Rename on a game
 * whose file keeps its name), under Game Names' File Name (lib_names_set) the
 * file's whole name, `name` as the scan keeps it; the stored title (MENU >
 * Downloads' Names and Details, else what es_import took from a
 * gamelist.xml); a Doom game's own name (wadnames.h); the file's name tidied
 * (lib_title). */
void lib_display_title(db *d, const char *folder, const char *file,
                       const char *name, char *out, size_t n);

/* MENU > Display > Game Names (DESIGN.md 11.71, 2026-11-23, asked for on
 * the Discord): Short, as it ships, each game by its downloaded title or its
 * file's name less the brackets (lib_title); or File Name (`file` true),
 * each game by its file's whole name, every bracket in it, less the
 * extension ("Final Fantasy VII (USA) (Disc 1)", "Legend of Zelda, The -
 * Link's Awakening (USA, Europe) (Rev 2)"); a game in a folder of its own
 * by its folder's, `name` as the scan keeps it. File Name is over a
 * downloaded title: the brackets are what the player asked to see, and a
 * download has none. A player's own name for a game whose file keeps its
 * name (Rename on an arcade set, #463) is over both: it is what the player
 * typed, as a renamed file's name is, so its lookup goes before this one.
 * Read by every title made after it is set: the shelf re-titles its games
 * (refresh_game_titles). */
void lib_names_set(bool file);
bool lib_names_file(void);

/* A game's file as its details page shows it (DESIGN.md 11.69), with the
 * brackets lib_title leaves out: its launch path `file` less the folders its
 * shelf only keeps it in (game_entry.dir) and less the extension, as Rename
 * has the name, so "Final Fantasy VII (USA) (Disc 1)", or a disc set's in a
 * folder of its own, the folder and the file it starts by, "FF7/Final
 * Fantasy VII (USA) (Disc 1)": whichever of the two has the brackets. On a
 * hooked shelf (ScummVM's) a game in a folder is the folder alone,
 * "Soltys": the file in it is only what the core is handed. Pure. `out`
 * should take LIB_PATH + 1. */
void lib_file_shown(const char *file, unsigned dir, bool hooked, char *out, size_t n);
/* How many discs the game whose launch path is `file` in Roms/<folder> has,
 * for its details' Discs fact: the disc images its .m3u names, or a disc
 * set's in a folder of its own as the scan counts them (a sheet's tracks not
 * counted); 1 for every other game, and for any game on a hooked shelf.
 * Reads the .m3u or the set's folder, and nothing for a loose game. */
int lib_discs(const char *roms_root, const char *folder, const char *file,
              unsigned dir, bool hooked);
/* The entry's title worked out again (lib_display_title), true when it
 * changed. lib_titles_apart's mark after it is kept while the title under
 * it stays the same: lib_titles_apart works out the marks again. */
bool lib_refresh_title(db *d, const char *folder, game_entry *entry);

/* GAMES OF ONE TITLE TOLD APART (2026-11-23, drmoze on the Discord: "2
 * copies of each game appear in the menu"). Two dumps of one game, "Bonk's
 * Adventure (USA)" and "PC Genjin (Japan)", get one name from a download
 * (ScreenScraper's for the game, the US one), or one name from their files
 * (lib_title cuts the brackets), and stood on the shelf as the same game
 * twice. My pick: each keeps its name, and where two games of `l`
 * show the same title (in any case), each gets what tells it from the
 * other, from its file:
 *
 *   - its region, when each has one and no two the same: "Bonk's
 *     Adventure (USA)", "Bonk's Adventure (Japan)";
 *   - else its region with the brackets the others do not all have
 *     (revision, disc, version, a hack's): "Zelda (USA)", "Zelda (USA)
 *     (Rev 1)", when those differ;
 *   - else its file, "Bonk's Adventure · Bonk's Adventure (USA).zip"
 *     (Bonk's Adventure (USA).pce beside it).
 *     Its extension alone where its title is its file's name already
 *     ("Bonk (USA) · zip").
 *
 * The brackets as the file has them, in title_text's rules. A game with
 * nothing else to tell it by keeps its bare title. Again on a list it has
 * marked, it takes off its marks first (game_entry.apart), so it can run
 * after any title changes. Folders on a shelf (game_entry.folder) are not
 * games and are left alone. Pure: no I/O. */
void lib_titles_apart(game_list *l);

/* The titles of `all` (and their marks) onto the same games' copies in
 * `list`, a shelf's folder (src/shelfdir.h): matched by file, folders left
 * alone. True when any changed. */
bool lib_titles_copy(game_list *list, const game_list *all);

/* A digest of `l`'s titles in order, to see whether a refresh changed any */
uint64_t lib_titles_digest(const game_list *l);

/* Shared by scans and every sort. Equal display names retain deterministic
 * file order; separate dumps never become one entry. UTF-8 stays bytewise,
 * with the existing ASCII case-insensitive order, not locale collation. */
static inline int lib_name_cmp(const game_entry *a, const game_entry *b)
{
	int c = strcasecmp(a->title[0] ? a->title : a->name,
	                   b->title[0] ? b->title : b->name);
	if (!c) c = strcasecmp(a->name, b->name);
	return c ? c : strcmp(a->file, b->file);
}

/* The folder a system's shelf reads when it is not the one systems.cfg names
 * (`home`): an EmulationStation name of the system's (its es line), chosen
 * by the shelf's scan (src/shelfbuild.c, shelf_folder_choose). Keyed on the
 * home folder, which is one system's alone. lib_folder_set with `folder`
 * the home itself, or NULL, forgets it; lib_folder_get answers the folder
 * in use for `home`, `home` itself when none; lib_folder_home the home of a
 * folder in use, a sibling's too (lib_sib_set below), the folder itself when
 * it is no other system's. Safe from
 * any thread: Box Art and ScreenScraper ask on theirs. */
void lib_folder_set(const char *home, const char *folder);
const char *lib_folder_get(const char *home, char *out, size_t n);
const char *lib_folder_home(const char *folder, char *out, size_t n);
/* A folder the second card's shelf of a system reads (src/card2lib.h: its
 * EmulationStation name there, "gba" for "Game Boy Advance"): lib_folder_home
 * answers the system's `home` for it too, after the system card's folders,
 * so its covers' collection and its ScreenScraper system are its system's
 * (MENU > Downloads, a game's Cover and Video page). `home` NULL forgets
 * every one: the library's second card listing changed. */
void lib_folder_also(const char *home, const char *folder);
void lib_folder_reset(void);
/* THE FOLDERS OF ONE SHELF. A card another system filled can keep one
 * system's games in several folders (Knulli's cps1, cps2 and cps3 are all
 * Arcade's), and one shelf shows them all: the folder it reads as its own
 * (lib_folder_get) and its siblings, every other folder of its
 * EmulationStation names with a game in it. Each game says which one it is
 * in (game_entry.sib), and everything kept for a game goes by that folder's
 * name, as it did while the folder was the shelf's own.
 *
 * The system card's, by the system's home folder, set as the shelves are
 * built and safe from any thread, as the rest of this table. lib_sibs_clear:
 * the system has none until lib_sib_set names each one, `sib` its number and
 * `folder` its name as the card spells it. lib_sib_folder: that name, NULL
 * for a number never named; the string stays, so a game listed before a
 * sibling went still says where it was. lib_shelf_folder: the system's `k`th
 * folder from 0, `folder` itself and then its siblings in the es line's
 * order, its number into `sib` (NULL: not asked); NULL past the last. */
#define LIB_SIBS 16
/* Room for every folder the shelves of one card can read: each system's own
 * (CFG_MAX_SYSTEMS) and the EmulationStation names of them all (83 today) */
#define LIB_SHELF_FOLDERS 160
void lib_sibs_clear(const char *home);
void lib_sib_set(const char *home, int sib, const char *folder);
const char *lib_sib_folder(const char *home, int sib);
const char *lib_shelf_folder(const char *home, const char *folder, int k, int *sib);
/* Whether `name` is one of those, in any case, as the card opens it */
bool lib_shelf_has(const char *home, const char *folder, const char *name);
/* Which folder a shelf with EmulationStation names reads, by the games each
 * holds: -1 for its own (`home_games` of them) while that has any, else the
 * index into `games` of the folder with the most, the first on a tie; -1 too
 * when none has any. Pure, for tools/esmedia-check.c. */
int lib_folder_pick(int home_games, const int *games, int n);

/* WHICH COPY. A game two folders of a shelf have under the same launch path
 * is one game, listed from one of them. What the player has of it can be in
 * one folder alone: its save states are, by the folder's name, and so is a
 * battery save Sync keeps in its system's folder of Saves/ (src/syncd.h). So
 * the copy with a state or such a save is the one listed, wherever its
 * folder comes: the folders' order follows how many games each has, and with
 * the order alone a few games copied onto the card could change the copy
 * under the player, whose game then had no save. With none of them, or in
 * more than one, the first folder's, as the order has it.
 *
 * lib_saves_at: where the states' folders and Saves/ are, said once before
 * the first shelf is read, and none until then (the order alone). */
void lib_saves_at(const char *states, const char *saves);
/* The name a game's states go by: its launch file's, or on a hooked shelf
 * (its games are folders) and for a PSN game's EBOOT.PBP its folder's */
const char *lib_state_base(const char *file, const char *name, bool hooked);
/* What a folder's listing lost to the rule above: to a folder before it, and
 * to one after it that has the game's save */
typedef struct { int before, after; } lib_left;
/* The listings of one shelf's folders on one card, in their order, each less
 * the games another of them is listed with; `left` one for each. */
void lib_drop_copies(game_list *const *lists, const char *const *folders, int n, const char *exts,
                     lib_left *left);
/* The same for one folder read alone (a download's run, a count): `l` is the
 * listing of folders[at], `folders` the shelf's under `root`. The others are
 * read as far as the rule asks. */
void lib_folder_apart(game_list *l, const char *root, const char *const *folders, int n, int at,
                      const char *exts);

/* Restore selection after a title sort. The owner is part of the identity on
 * Favorites, where two systems can have the same file name. */
int lib_find_entry(const game_list *list, const int *owners,
                   int owner, const char *file);

#endif
