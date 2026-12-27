/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_GAMEDEL_H
#define ZYPEROS_GAMEDEL_H

/* Delete Game, from a game's details page (DESIGN.md 11.31): the game's
 * files, its saves, its states, its cover and video, its cached achievement
 * set and its rows in the card's library database, and nothing else.
 *
 * THE RULE IS THE KEY. Every path is built from the game's own key - its
 * system's folder and tag, its launch path and its name - the way the
 * launcher, Diatom and the cores build the same paths when they write them.
 * Nothing is found by a pattern, a wildcard or a listing of a folder, so a
 * file that only looks like this game's ("Tetris (World) (Rev 1).gb" beside
 * "Tetris (World).gb") is never in reach. The one listing is the game's own
 * folder, for a game that IS a folder (a multi-disc set, a ScummVM game),
 * which the shelf shows as one game and File Transfer already deletes whole.
 * The one other is for the installer's backups of a save or a state (below,
 * gd_backups): a name matched whole, the file's own name and an ending.
 *
 * A FILE ANOTHER GAME SHARES STAYS. Saves are flat in Saves/ and named after
 * the ROM's stem alone, so "Tetris (World).gb" and "Tetris (World).gbc" on
 * two shelves write the same .srm; a .cue and a .chd of one name share a
 * cover; two .cue sheets can name one .bin. Each path is held against every
 * other game on the card's shelves, and the ones another game builds too are
 * left where they are.
 *
 * NOTHING LEAVES THE GAME'S FOLDERS. A path is refused, and with it the whole
 * delete, if it would land outside Roms/<console>/, Saves/ or the console's
 * states folder: a sheet that names "../" or an absolute path, a folder that
 * is a link to somewhere else. Lexically first, then by realpath, since a
 * host or an ext4 card can have links where the exFAT card cannot.
 *
 * No SDL: tools/gamedel-check.c links this, src/library.c, src/db.c,
 * src/favorites.c and src/stats.c with a card made up of small files. */

#include <stdbool.h>
#include <stddef.h>

#define GD_PATH 1200
/* Paths in one plan. A disc set's sheet can name 99 tracks; the rest is
 * about forty (saves, states, media, the set) */
#define GD_MAX  192

/* What Sync shares, in gd_card.keep_saves */
#define GD_SYNC_SAVES  1u
#define GD_SYNC_STATES 2u
#define GD_SYNC_CHEATS 4u

/* The card's three roots */
typedef struct {
	const char *roms;     /* Roms/ */
	const char *saves;    /* Saves/ */
	const char *states;   /* .userdata/shared/.zyperos, a folder per console */
	/* Cheats/, a folder per console (src/cheats.h); NULL leaves a game's
	 * cheat files where they are */
	const char *cheats;
	/* Sync on (DESIGN.md 11.83, my pick: Only the Game): its saves, states
	 * and cheats stay, here and on the other devices, for when it comes back.
	 * Delete Game asks whether it is 0; Rename which of them Sync shares
	 * (GD_SYNC_*, gr_synced in src/gamern.h): those stay under the old name
	 * too, and the new one gets copies */
	unsigned keep_saves;
	/* The installer's backups of its saves and states too (gd_backups): one
	 * look into Saves/, the console's folder of it and its states folder.
	 * Rename asks for them. Delete Game will once an installer that writes them
	 * is out: until then a .bak there is one the player made. Storage's walk of
	 * every game leaves them out, as it would read Saves/ once a game. */
	bool backups;
} gd_card;

/* The game, as its OWN system has it: on Favorites, its owner's */
typedef struct {
	const char *folder;   /* Roms/<folder> */
	const char *tag;
	const char *core;     /* the core that runs it now */
	const char *exts;     /* the shelf's extension list */
	const char *file;     /* the launch path: "x.gb", or "<dir>/<disc>" */
	const char *name;     /* the stem: art, achievements, identity */
	/* The folder of games it is kept in on its shelf: the length of `file`'s
	 * leading folders that are not the game's (game_entry.dir, 1.0.5), 0 at
	 * the top. Never in the plan: a folder of games is no game's. */
	unsigned    dir;
} gd_game;

/* Every other game on the card's shelves, for what they share */
typedef struct {
	const char *folder;
	const char *file;
	const char *name;
	bool        hooked;   /* its shelf's games are folders (ScummVM's) */
	unsigned    dir;      /* game_entry.dir */
} gd_other;

typedef enum {
	GD_FILE,        /* one file */
	GD_BESIDE,      /* one beside a battery save, which may be the save's own data */
	GD_TREE,        /* a folder and everything in it: the game's own */
	GD_EMPTY_DIR    /* a folder, only when nothing is left in it */
} gd_kind;

typedef enum {
	GD_OK,
	GD_BIOS,        /* a BIOS set other games need: neogeo.zip, pgm.zip */
	GD_OUTSIDE,     /* a path would leave the game's folders */
	GD_TOO_MANY,    /* more paths than a plan holds; a path too long; a
	                 * folder of its backups that can't be read */
	GD_RUNTIME,     /* PortMaster itself, which every port runs on: its plan
	                 * is made, for its size, but it is never run */
	GD_PORT_UNKNOWN /* a port nothing names its folder for (src/portinfo.h):
	                 * its script alone in the plan, and refused */
} gd_why;

typedef struct {
	char          path[GD_MAX][GD_PATH];
	unsigned char kind[GD_MAX];
	int           n;
	int           kept;           /* paths another game shares, left */
	gd_why        why;
	char          bad[GD_PATH];   /* the path refused, for the log */
	char          top[GD_PATH];   /* the card's top folder, above Roms */
} gd_plan;

/* A BIOS set: an arcade .zip or .7z whose name is one the cores read as the
 * board rather than a game (neogeo, pgm, naomi, awbios...). It can sit on a
 * shelf, since FinalBurn Neo also looks beside the game, and is never
 * deleted from there. */
bool gd_is_bios(const char *file);

/* What the states folder calls a game: its launch file's base, or on a
 * hooked shelf (its games are folders) or for a PSP game's EBOOT.PBP the
 * folder's name, as persist_base in main.c has it. MENU > Storage
 * asks it of each game, to know whose old states are whose (src/storage.h). */
const char *gd_state_base(const char *file, const char *name, bool hooked);

/* The installer's backups of a save or a state: what a change there took
 * the place of, kept beside it as <file>.bak, then .bak2, .bak3...
 * (installer/src-tauri/src/cardsaves.rs, migcopy.rs), which the handheld
 * never reads. A restore there swaps a file with one of them, so the
 * endings need not run unbroken: the folder is read. Each entry of `dir`
 * that is one of `names` (any case, as the card has it) with such an ending
 * is given to `got` with the index of its name. How many, or -1 when `dir`
 * can't be read (0 when it isn't there). */
int gd_backups(const char *dir, const char *const *names, int n,
               void (*got)(void *ctx, int which, const char *entry), void *ctx);

/* Whether a shelf's games can be deleted here at all: every shelf's. A port
 * is a script, the folders it runs from and PortMaster's shared libraries;
 * its port.json, or its script's GAMEDIR, says which folders are its own
 * (src/portinfo.h), and a port nothing says that for is refused
 * (GD_PORT_UNKNOWN), as PortMaster itself always is (GD_RUNTIME). */
bool gd_shelf_deletes(const char *core);

/* The plan: every path this game's delete would take, the game's own files
 * first. False, with `why` saying so, when it is refused; nothing is
 * deleted then. `others` excludes the game itself. */
bool gd_plan_make(const gd_card *card, const gd_game *g,
                  const gd_other *others, int nothers, gd_plan *p);

/* What became of each path of a plan */
enum { GD_NOT_THERE, GD_WENT, GD_STAYED };

typedef struct {
	unsigned char went[GD_MAX]; /* each plan path's: GD_WENT, GD_STAYED... */
	int  files;                 /* files deleted */
	int  folders;               /* folders deleted */
	int  failed;                /* paths that are still there */
	bool game_gone;             /* the game's own files went */
	unsigned long long bytes;   /* the room given back */
} gd_done;

/* Run a plan. The game's own files go first, and if they cannot (a card
 * that turned read-only) nothing else is touched: saves without their game
 * are worth more than a game without its saves. */
void gd_plan_run(const gd_plan *p, gd_done *out);

/* Its rows in the card's library database (db_lib()): the games table's
 * details and title, the favorite, and every play session, which are its
 * play time and the facts the shelf sorts by. How many rows went. Earned
 * achievements stay: they are the player's, kept by the RetroAchievements
 * game rather than by the file. */
int gd_forget(const char *folder, const char *tag, const char *file);
/* The same, its favorite and its play time kept with `keep_play` (Sync on:
 * the other devices keep them, and they would come back from them), and
 * which of its cheats are on with `keep_cheats` (Sync on: a switch taken
 * away here is off on the other devices too, src/syncgroups.h) */
int gd_forget_with(const char *folder, const char *tag, const char *file, bool keep_play, bool keep_cheats);

/* Where a shelf's cursor goes when entry `at` of `count` is taken off it:
 * the next game, which is now at `at`, or the one before at the end. -1
 * when the shelf is left empty. */
static inline int gd_cursor_after(int count, int at)
{
	if (count <= 1) return -1;
	if (at < 0) at = 0;
	return at < count - 1 ? at : count - 2;
}

#endif
