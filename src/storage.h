/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_STORAGE_H
#define ZYPEROS_STORAGE_H

/* MENU > Storage's numbers (DESIGN.md 11.32): how the card is used, part by
 * part, as iPhone Storage shows a phone. src/storage_page.c draws them; this
 * file measures them. No SDL, so tools/storage-check.c links it.
 *
 * ALLOCATED BYTES. A file is the clusters it holds (st_blocks), not its
 * length: on a 128 GB exFAT card a cluster is 128 KB, so eight thousand
 * covers of 40 KB take a gigabyte, and the parts add up to what the card
 * says is used. What nothing here measures - the filesystem's own tables,
 * a folder no system names - is Other: used less everything measured, so
 * the bar always comes to the whole card.
 *
 * THE CARD IS WALKED ON A THREAD, at the lowest CPU and I/O priority there
 * is, only while the page is open (st_refresh starts it, st_stop ends it),
 * and never while a game runs: the page is the only thing that starts it.
 *
 * A CACHE MAKES IT FAST. Every folder walked is kept with its mtime and its
 * own files' bytes (ZYPEROS_SHARED/storage.cache, written whole and renamed
 * into place), and each game's bytes with the folders they were counted
 * in. A refresh stats the folders and lists again only those whose mtime
 * moved (a folder listed within ST_RACY_S of a change is listed again, as
 * the change and the listing can share a timestamp), so the page opens at
 * once with the last numbers and they move to the new ones as the walk
 * reports. A change the folders' times do not show - files changed on a
 * computer that kept them - shows as Other moving; when it moves more
 * than ST_UNEXPLAINED, the walk lists everything again.
 *
 * A GAME'S BYTES ARE WHAT DELETE GAME GIVES BACK: src/gamedel.h's own plan
 * for it, summed, so the two can never disagree about which files are the
 * game's. gd_plan_make is not reentrant: nothing may call it while the walk
 * runs (st_stop first). */

#include "config.h"

#include <stdbool.h>
#include <stddef.h>

#define ST_MAX_SYS     96
#define ST_MAX_FOLDERS 160
#define ST_FOLDER      96
#define ST2_UNREAD     24             /* the second card's unread folders' names kept */
#define ST_RACY_S      2
#define ST_UNEXPLAINED (64ull * 1000 * 1000)
/* A recommendation is shown when it gives back at least this */
#define ST_REC_MIN     (10ull * 1000 * 1000)
/* Old save states: not written for this long, by a game not played for as
 * long or no longer on the card */
#define ST_OLD_S       (365L * 24 * 3600)

/* The bar's parts, in its order (DESIGN.md 11.32) */
typedef enum {
	STC_GAMES, STC_SAVES, STC_ART, STC_MEDIA, STC_ZYPEROS, STC_OTHER, STC_COUNT
} st_cat;

/* A system: its folders' bytes. One whose shelf shows several folders
 * (src/library.h) has them all in its one row, by its own. */
typedef struct {
	char folder[ST_FOLDER];          /* Roms/<folder> */
	unsigned long long games;        /* Roms/<folder>, all but .media */
	unsigned long long covers;       /* its .media, all but video */
	unsigned long long snaps;        /* its .media's video snaps */
	unsigned long long states;       /* its states folder */
	unsigned long long saves;        /* what its games have in Saves/ */
	unsigned long long unused_art;   /* .media of games not on the card */
	int unused_covers, unused_snaps;
	unsigned long long old_states;   /* ST_OLD_S's states */
	int old_state_games;
	/* The copies DSperate unpacked its zipped games to, in .dsperate at
	 * its top and in each folder of games (src/dscache.h): within games */
	unsigned long long ds_copies;
	int games_sized;                 /* its games with a size */
	/* On the second card (st2_*): `folder` is where it is under the card
	 * ("roms/psx"), `system` the system card's folder of its system (its
	 * name and its sprite), and `count` its games, by the library's rule */
	char system[ST_FOLDER];
	int count;
} st_sys;

typedef struct {
	unsigned long long total;        /* the card: the device, else the filesystem */
	unsigned long long free;         /* what can still be written */
	unsigned long long partitions;   /* the system's partitions, beside the filesystem */
	unsigned long long music, videos, books, bgm, bios, zyperos, emulators;
	unsigned long long saves, states;/* Saves/ and the states folder, whole */
	int nmusic, nvideos, nbooks, nbgm;
	st_sys sys[ST_MAX_SYS];
	int nsys;
	unsigned long long cat[STC_COUNT];
	unsigned long long unused_art, old_states, ds_copies;
	int unused_covers, unused_snaps, old_state_games;
	/* The second card's Games on Both Cards: its copies of the games the
	 * system card has too, their bytes and how many */
	unsigned long long both;
	int both_games;
	/* The second card's folders that cannot be read (its filesystem
	 * damaged: the kernel answers EIO), as card2lib's listing found them
	 * (src/card2lib.h): the games root's own name, or a system's folder's
	 * under it ("gba"). How many in all, and the first ST2_UNREAD names. */
	int unread_n;
	char unread[ST2_UNREAD][ST_FOLDER];
	bool measured;                   /* from a finished walk, now or cached */
	bool walking;                    /* a walk is under way */
	unsigned gen;                    /* moves with every change */
	/* The walk's progress, for the first one: the system it is in, and its
	 * games sized of how many */
	char at[ST_FOLDER];
	int at_done, at_total;
} st_card;

/* A game, as the walk is told of it (copied) */
typedef struct {
	const char *folder, *tag, *core, *exts, *file, *name;
	bool hooked;          /* its shelf's games are folders (ScummVM's) */
	long last_played;     /* unix time, 0 for never (stats_lookup) */
	unsigned dir;         /* the folder of games it is in (game_entry.dir) */
} st_game_in;

/* What a game's bytes are, by part */
typedef struct {
	unsigned long long bytes, games, saves, states, art;
} st_game_size;

/* Where the card's folders are */
typedef struct {
	const char *card;     /* the card's root: Music/, Videos/... */
	const char *roms;     /* Roms/ */
	const char *shared;   /* .userdata/shared: the states and the cache */
	const char *root;     /* ZyperOS/ */
	/* The card is a filesystem of its own (the handheld's), so Other is the
	 * card's and a jump in it means something changed unseen; a host's
	 * scratch folder shares a disk with everything else */
	bool own_fs;
} st_paths;

/* The systems the walk measures, by folder (systems.cfg's, MP4's none), and
 * which of them is the Ports shelf's (core "port"), NULL for none */
typedef struct {
	const char *folders[ST_MAX_FOLDERS];
	/* The own folder of the system a folder is another of (src/library.h),
	 * whose row has its numbers; NULL for a system's own */
	const char *system[ST_MAX_FOLDERS];
	int n;
	const char *ports;
} st_systems;

/* A folder on the Ports shelf that no port's script on it names: a port
 * whose script is gone (its port.json says what it was) or a folder of
 * nothing's. PortMaster's own is never one. */
#define ST_ORPHANS 64
typedef struct {
	char folder[ST_FOLDER];
	char title[ST_FOLDER];            /* its port.json's attr.title, "" for none */
	unsigned long long bytes;
} st_orphan;

/* What a media folder holds, item by item, for its page, read as MP4's
 * shelf reads the folder (src/mp4lib.h): in Music and Audiobooks an album
 * or a book - a folder in an artist's or an author's, a folder at the top
 * with no folder inside or with tracks of its own, or a track at the top;
 * in Videos a film at the top or a folder of them (a series), whole. What
 * none of them is - a cover beside the albums, a playlist, a hidden file -
 * is the rest of the folder's bytes. */
typedef enum { STM_MUSIC, STM_VIDEOS, STM_BOOKS, STM_KINDS } st_media_kind;
typedef struct {
	char rel[2 * ST_FOLDER + 2];      /* under its root: "Artist/Album", "Film.mp4" */
	char name[ST_FOLDER];             /* "Album", "Film" */
	char parent[ST_FOLDER];           /* "Artist", "" at the top */
	unsigned long long bytes;
	int count;                        /* its songs or videos */
	bool folder;
} st_media;

/* A copy of a media folder's items as the last walk found them, malloc'd
 * (free it): how many. The walk finds them with the roots' sizes, before
 * the systems, from the cache as well, so a page opened at once has them. */
int st_media_items(st_media_kind k, st_media **out);

/* Delete one, with the walk stopped: a file or folder under the root, by
 * the path the walk gave, never a link, never out of it. The bytes given
 * back, 0 when it is refused; the item and its bytes leave the numbers at
 * once, before the next walk says so. */
unsigned long long st_delete_media(const st_paths *p, st_media_kind k, const char *rel);

/* The root folder of a kind under the card: "Music", "Videos", "Audiobooks" */
const char *st_media_root(st_media_kind k);

/* A Storage list's order, which X steps through (2026-11-08: X changes
 * the order: by size, A to Z or last played). Size is the largest first; A to Z by name, case not counting;
 * Last Played the newest first, then what was never played (or cannot say:
 * MP4 keeps no record of what was played) by size. Every order falls back
 * to the others and at last to the row's place, so a list never reshuffles
 * between two draws of the same numbers (src/sort.h's rule). */
typedef enum { ST_SORT_SIZE, ST_SORT_AZ, ST_SORT_LAST, ST_SORTS } st_sort;
typedef struct {
	int kind, index;                  /* the page's own: which row it is */
	unsigned long long bytes;
	bool sized;                       /* its bytes are known; an unsized row is after */
	const char *title;
	long last;                        /* last played, unix time; 0 never or unknown */
} st_item;

/* Put `n` rows in `mode`'s order; false when there was no memory, and
 * nothing moved */
bool st_sort_items(st_item *v, int n, st_sort mode);

/* Which row it is, whatever place a list read again gives it: its kind and
 * what names it on the card (a folder, or a file's path; NULL for a kind there
 * is one of). The place in the list it came from is no name: a game deleted moves
 * every one after it. */
typedef struct {
	int kind;
	unsigned id;
} st_key;

st_key st_key_of(int kind, const char *name);

/* Where `want` is among `n` rows made again, the first row's key at `first`
 * and each next `stride` bytes on; `sel` in the list, or its last row, when it
 * is not there any more. 0 for no rows. */
int st_key_at(const st_key *first, size_t stride, int n, st_key want, int sel);

/* The order after `mode`: Size, A to Z, Last Played and round, Last Played
 * left out of a list that has no such time (`has_last` false) */
st_sort st_sort_next(st_sort mode, bool has_last);

/* The Ports shelf's orphans, as the last walk found them: how many */
int st_orphans(st_orphan *out, int max);

/* Delete an orphan's folder, with the walk stopped: only a folder at the top
 * of the Ports shelf's, not a link, not PortMaster's, that no port on the
 * shelf names at this moment. The bytes given back; 0 when it is refused. */
unsigned long long st_delete_port_folder(const st_paths *p, const st_systems *s,
                                         const st_game_in *games, int n, const char *folder);

/* Start a refresh on the thread: the cache read first if nothing is in hand,
 * then the walk. A walk under way is left to go on. Everything is copied. */
void st_refresh(const st_paths *p, const st_systems *s, const st_game_in *games, int n,
                long now);
/* Ask the walk to end and wait for it: what it finished is kept, and
 * written to the cache. Nothing when none runs. */
void st_stop(void);
/* The numbers as they are now (a copy) */
void st_snapshot(st_card *out);
/* A game's bytes, when the walk has them */
bool st_game(const char *folder, const char *file, st_game_size *out);
/* Forget everything in memory (a check's fresh start) */
void st_reset(void);

/* The same, on this thread, to the end: for the check and the host shots */
void st_measure_now(const st_paths *p, const st_systems *s, const st_game_in *games, int n,
                    long now, bool use_cache);

/* The recommendations' work, on the caller's thread with the walk stopped.
 * Each lists its folders again and holds each file to its rule again at the
 * moment it deletes it, so nothing the cache got wrong goes. The bytes
 * given back, and how many files (or games' states) went. */
unsigned long long st_delete_unused_art(const st_paths *p, const st_systems *s,
                                        const st_game_in *games, int n, int *files);
unsigned long long st_delete_old_states(const st_paths *p, const st_systems *s,
                                        const st_game_in *games, int n, long now, int *games_out);
/* The DS copies' delete: in each system's .dsperate, at its top and in each
 * folder of games, the unpacked games, their tags and what an unpacking
 * stopped halfway left (<name>.nds, .nds.tag, .nds.part), and the folder once
 * it is empty. Nothing else, never a link, never out of Roms/: saves and
 * states are not in reach. A game unpacks again the next time it starts. */
unsigned long long st_delete_ds_copies(const st_paths *p, const st_systems *s, int *files);

/* The bar's parts and the recommendations' sums from the rest of :
 * Other is what is used less everything measured. For a shot's stand-in
 * card too. */
void st_totals(st_card *c);

/* The card's size as it is sold: 128 GB for a device of 127.9 GB, the next
 * size cards come in (powers of two to 512 GB, then 1, 1.5, 2 and 4 TB) when
 * the device is within a tenth under it, else itself */
unsigned long long st_nominal(unsigned long long total);

/* How many folders the last refresh listed: the check's proof that a
 * folder whose time did not move is not read again */
int st_listed(void);

/* ---- the second card ---------------------------------------------------------
 *
 * On a handheld with a second card slot (src/card2.h), MENU > Storage has a
 * tab for each card (DESIGN.md 11.32). The second card is measured as the
 * system card is - the same walk with the same rules, on a thread of its own
 * at the lowest priority, only while its tab is open - with a memory and a
 * cache of its own: ZYPEROS_SHARED/storage-<serial>.cache, by its
 * filesystem's serial, so a card put back finds its own numbers and never
 * another card's. Its systems are where the library reads them
 * (src/card2lib.h's listing: roms/, Roms/ or the card's top, a system's
 * own folder or its EmulationStation names), whether or not its games are
 * in the library. Its parts: its games, their art (.media beside them), its
 * Music, Videos and Audiobooks when it has them, and Other, everything else
 * used on it (its other partitions too). Saves and states are the system
 * card's, always. */

typedef struct {
	const char *card;     /* where it is mounted: card2_mount_path() */
	const char *serial;   /* its filesystem's serial, which names its cache */
	const char *shared;   /* the system card's .userdata/shared: the cache */
	const char *sys_card; /* the system card: its Saves/, held out of a delete */
	const char *sys_roms; /* the system card's Roms/: which games it has too */
	bool own_fs;
} st2_paths;

/* The cache's file name for a serial, "storage-1A2B-3C4D.cache": its
 * letters, digits and dashes alone; false for a serial with none */
bool st2_cache_name(const char *serial, char *out, size_t n);

/* As st_refresh, st_stop, st_snapshot, st_reset and st_measure_now, for
 * the second card: `cfg` is the systems the library knows (copied), each
 * with the folder its shelf reads on the system card (shelf_folders_apply).
 * One card is walked at a time: a refresh of one stops the other's walk,
 * which keeps what it finished, as the plans a walk makes are not
 * reentrant (gd_plan_make). */
void st2_refresh(const st2_paths *p, const systems_cfg *cfg);
void st2_stop(void);
void st2_snapshot(st_card *out);
void st2_reset(void);
void st2_measure_now(const st2_paths *p, const systems_cfg *cfg, bool use_cache);
/* How many folders the second card's last refresh listed (st_listed's) */
int st2_listed(void);
/* How many of the second card's walks have ended, counted from the
 * launcher's start (a walk asked to stop is not counted): what the second
 * card's tab waits for after a repair, to say what is left unread. Its
 * snapshot (st2_snapshot) is that walk's when this moves. */
unsigned st2_walks(void);

/* Games on Both Cards: the second card's copy of each game the system card
 * has too, read again from both cards at this moment, deleted as Delete
 * Game deletes a game (src/gamedel.h's plan, so a disc set's tracks and its
 * art beside it go with it, and a file another game on the second card
 * shares stays) but ONLY what is on the second card: never the system
 * card's copy, never a save or a state. With the walks stopped. The bytes
 * given back, and how many games' copies went. */
unsigned long long st2_delete_both(const st2_paths *p, const systems_cfg *cfg, int *games);

/* A media suffix of a cover or a video snap, or of what a fetch stopped
 * halfway left (src/gamedel.c's list): its length in `name`, 0 for none.
 * `video` says which kind. */
size_t st_media_suffix(const char *name, bool *video);

#endif
