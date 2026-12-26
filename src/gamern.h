/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_GAMERN_H
#define ZYPEROS_GAMERN_H

/* Rename, from a game's details page (DESIGN.md 11.41): the game's file, or
 * its folder for a game that is one, and everything the launcher, Diatom and
 * the cores find by its name - its saves, its states and Auto, its cover,
 * its video snap and Before's cover, its cached achievement set, the
 * installer's backups of its saves and states (gd_backups), a zipped
 * DS game's unpacked copy and its tag (src/dscache.h), the
 * EmulationStation pictures and video named after it and its gamelist.xml
 * entry (src/esmedia.h) - and its rows in the card's library database:
 * details, favorite, play sessions, Pak and where its cover came from.
 *
 * THE RULE IS DELETE GAME'S (src/gamedel.h): every path is built from the
 * game's own key the way the launcher and the cores build it, and a file
 * another game builds too (a save two systems' games share, a cover a .cue
 * and a .chd of one name share) is COPIED to the new name, so that game
 * keeps its own. Nothing is found by a pattern.
 *
 * WITH SYNC ON (gd_card.keep_saves: which of them it shares) ITS SAVES, STATES AND
 * CHEATS STAY, as Delete Game leaves them: to another device a file renamed
 * here is one deleted and one new, and the game can still have its old name
 * there. The new name gets copies, all of them whole on the card before the
 * game's own file moves. Where the new name has a save already:
 *   the same bytes        nothing to do
 *   one a rename left     a rename back: this game's own from before, which
 *                         nobody played since (a mark in the library says so,
 *                         by its bytes): into the older copies, and this one
 *                         takes its place in one step
 *   the other way round   that one was played since and this one not: it stays
 *   any other             the name is taken, and nothing is touched
 * So it is where this game has none and the new name does: only one a rename
 * of this game left, or a state beside the same save, is known to be its own.
 *
 * NOTHING IS WRITTEN OVER. A new name that another game on the shelf has,
 * or that any of the paths would take from a file already there, is
 * refused before anything moves (GR_TAKEN). A change of case alone is a
 * rename on a card that ignores case, done through a name of its own.
 *
 * What keeps its name: an arcade set, whose name is the game for FinalBurn
 * Neo, MAME and Flycast; a BIOS set; a port, whose script and folders
 * PortMaster knows by name (GR_KEEPS_NAME). Rename on those changes only
 * the name ZyperOS shows (gr_shown_set): the player's name in the library
 * (db_user_title), which every screen shows before a downloaded title and
 * the file's name (lib_display_title), and no file is touched.
 *
 * No SDL: tools/gamern-check.c links this with src/gamedel.c,
 * src/esmedia.c, src/library.c, src/db.c, src/favorites.c, src/stats.c,
 * src/portinfo.c and src/syncconfl.c. */

#include <stdbool.h>
#include <stddef.h>

#include "esmedia.h"
#include "gamedel.h"

/* A name as typed on the keyboard: its spaces at either end dropped, into
 * `out`. False for one no card can take or no core would find: empty, a
 * dot first or last, a / \ : * ? " < > | or a control character, broken
 * UTF-8, or longer than GR_NAME_MAX bytes. */
#define GR_NAME_MAX 160
bool gr_name_ok(const char *typed, char *out, size_t n);

/* Whether a game on this shelf can be renamed at all: GR_KEEPS_NAME's.
 * `dir` is game_entry.dir: the folders of games in front of its own part. */
bool gr_renames(const char *core, const char *file, unsigned dir);

/* Whether Rename on this game names only what ZyperOS shows: a game on the
 * card (a file, its own part whole) that gr_renames refuses */
bool gr_shown_only(const char *core, const char *file, unsigned dir);

/* A shown name as typed: white space collapsed and its ends dropped
 * (title_text), into `out`. Any character a title can have, : and / too;
 * empty is the name back. A name longer than `out` keeps its whole
 * characters that fit, as a title does. False for broken UTF-8. */
bool gr_shown_ok(const char *typed, char *out, size_t n);

typedef enum {
	GR_OK,
	GR_BAD_NAME,     /* gr_name_ok said no */
	GR_SAME,         /* the name it has */
	GR_TAKEN,        /* another game, or a file one of the paths would take */
	GR_KEEPS_NAME,   /* an arcade set, a BIOS set, a port */
	GR_GONE,         /* the game's own file is not on the card */
	GR_TOO_MANY,     /* more paths than a plan holds; a path too long; a
	                  * folder of its backups that can't be read */
	GR_NOT_SAVED     /* gr_shown_set: the library would not take it */
} gr_why;

/* The name shown for game `file` of Roms/`folder`, whose file keeps its
 * name `name` (gr_shown_only), set to `typed` in the library (db_lib()).
 * Empty, or the name it shows with no name of the player's (the stored
 * title, else lib_title of `name`), clears the player's name: that one is
 * shown again. GR_OK when it changed; GR_SAME when it is the name it has;
 * GR_BAD_NAME (gr_shown_ok); GR_NOT_SAVED. */
gr_why gr_shown_set(const char *folder, const char *file, const char *name, const char *typed);
/* The name it shows with no name of the player's, which an empty field
 * gives back: the stored title, else lib_title of `name` */
void gr_shown_plain(const char *folder, const char *file, const char *name, char *out, size_t n);

#define GR_MAX 96
#define GR_ES  24

/* A step with Sync on, made before the game's own file moves */
typedef enum {
	GR_CARRY_NO,       /* no such step: moved or copied after it */
	GR_CARRY_COPY,     /* `from` copied to `to`, which nothing has */
	GR_CARRY_OVER,     /* the same over `to`, with a copy of that one kept */
	GR_CARRY_THERE     /* `to` stays as it is */
} gr_carry;

/* What the library then says of a file left under the old name */
typedef enum {
	GR_LEFT_NO,        /* nothing: a picture, a clock */
	GR_LEFT_SAME,      /* the new name has the same bytes */
	GR_LEFT_BEFORE     /* the new name has what came after it */
} gr_left;

typedef struct {
	/* Each move, the game first: from, to, and whether it is a copy (a
	 * file another game shares, which it keeps) */
	char          from[GR_MAX][GD_PATH], to[GR_MAX][GD_PATH];
	unsigned char copy[GR_MAX];
	unsigned char carry[GR_MAX];     /* gr_carry */
	unsigned char left[GR_MAX];      /* gr_left */
	char          saves[GD_PATH], states[GD_PATH];   /* the roots, for the older copies */
	/* The step this one stays with: what is beside a save, and the older of
	 * a game's two saves, never take the new name alone. 0 for none */
	unsigned char after[GR_MAX];
	int           n;
	/* The game's new launch path and name */
	char          new_file[LIB_PATH], new_name[LIB_NAME];
	gr_why        why;
	char          bad[GD_PATH];      /* the path refused, for the log */
	/* gamelist.xml's entry, which follows: its pictures as they move */
	char          es_rel[GR_ES][ES_PATH], es_to[GR_ES][ES_PATH];
	int           nes;
	char          roms[GD_PATH], folder[LIB_NAME], file[LIB_PATH], name[LIB_NAME];
	/* A zipped DS game's unpacked copy's tag, which names its zip: its
	 * move's index, 0 for none (src/dscache.h) */
	int           ds_tag;
} gr_plan;

/* The plan for naming game `g` `typed`. False, with `why`, when it is
 * refused; nothing has moved then. `others` excludes the game itself. */
bool gr_plan_make(const gd_card *card, const gd_game *g, const gd_other *others, int nothers,
                  const char *typed, gr_plan *p);

typedef struct {
	bool game_moved;      /* the game's own file or folder has its new name */
	bool full;            /* refused: the system card is full (src/card2io.h) */
	int  moved, copied;   /* the rest */
	int  failed;          /* paths still under the old name only */
	int  unsynced;        /* paths under the new name, not written out */
	bool es_list;         /* gamelist.xml's entry followed */
} gr_done;

/* gd_card.keep_saves, from Sync's own switch and its groups (src/syncd.h) */
unsigned gr_synced(bool on, unsigned groups);

/* Run a plan: the copies of what stays with Sync on, then the game, and if
 * either cannot be (a full card, one turned read-only) nothing is changed:
 * what the copies replaced is back */
void gr_plan_run(const gr_plan *p, gr_done *d);

/* Its rows in the card's library database (db_lib()) after the files: the
 * games table's (its title emptied, db_game_move), its favorite, its play
 * sessions, its Pak and where its covers came from. How many rows moved. */
int gr_follow(const char *folder, const char *tag, const char *file, const char *name,
              const char *new_file, const char *new_name);

#endif
