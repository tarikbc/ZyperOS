/* SPDX-License-Identifier: GPL-3.0-only */
/* One store for settings, replacing fourteen files that had drifted into
 * three different scopes and four different formats.
 *
 * TWO databases, not one, and the split is the one the files already had. It
 * is load-bearing and each half of it is reasoned in the code this replaces:
 *
 *   DB_DEVICE   per handheld. ra's session token lives here, and "a card moved
 *               to another device should not carry one with it". So do the
 *               levels, the display modes and the Wi-Fi preference, which
 *               describe a screen and a speaker rather than a library.
 *   DB_LIBRARY  per card, shared between handhelds. Favorites "travel with the
 *               saves they belong next to", cheevos because "what a player has
 *               earned belongs to them, not to the card it was earned on", and
 *               play time for the same reason.
 *
 * Flattening those into one file would silently move a session token between
 * devices, which is the one thing the old layout was careful about.
 *
 * Measured on the card, 2026-09-05, against what this replaces: a settings
 * write through atomic_open/atomic_commit costs 3.03 ms median with a 9.27 ms
 * tail, and every volume nudge pays it while a game is running. The same write
 * here is 0.48 ms with a 0.59 ms tail.
 */
#ifndef ZYPEROS_DB_H
#define ZYPEROS_DB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

typedef struct db db;

typedef enum { DB_DEVICE, DB_LIBRARY } db_scope;

/* Opens, creates the schema if absent, and seeds any key the compiled-in
 * defaults for this scope declare and the file does not already hold. A
 * deleted database therefore comes back as a fresh one with shipped defaults
 * rather than as a failure - there is no .db in the payload to drift from
 * this code - and so does one SQLite cannot read (not a database, or damaged
 * in its header or schema), which is set aside as PATH.broken first. NULL if
 * it cannot be opened. */
db *db_open(const char *path, db_scope scope);
void db_close(db *d);

/* A missing key is not an error: every getter takes what to say instead. That
 * is what makes adding a setting a one-line change rather than a migration. */
bool db_get_str(db *d, const char *key, char *out, size_t n, const char *fallback);

/* An account from two keys, whole or not at all: a user name and its secret,
 * a token or a password, for RetroAchievements and ScreenScraper. A value too
 * long for its buffer is REFUSED, not stored short: half a token or half a
 * password still looks like one, reads as signed in, and then every request
 * comes back refused, which looks like a wrong account rather than a cut one.
 * Both come out empty then, and the answer is false. The copies read on the
 * way are wiped whatever the answer: the caller's buffers are the one place
 * the secret is kept. Buffers of 256 bytes at most. */
bool db_get_account(db *d, const char *user_key, char *user, size_t un,
                    const char *secret_key, char *secret, size_t sn);
int  db_get_int(db *d, const char *key, int fallback);
bool db_has(db *d, const char *key);

bool db_set_str(db *d, const char *key, const char *val);
bool db_set_int(db *d, const char *key, int val);
bool db_del(db *d, const char *key);
/* Every row this connection has written, deleted or changed since it
 * opened (sqlite3_total_changes): check-hover-sweep's proof that a list's
 * cursor wrote nothing. 0 for none. */
long db_changes(db *d);
/* Every page this connection has looked at since it opened, in memory or on
 * the card: check-stats' and check-mp4keys' proof that a start's question
 * does not go through the whole table. 0 for none. */
long db_looks(db *d);

/* Every key under a prefix, in key order, until the callback returns false.
 *
 * What replaced six of the config files is a namespace rather than a table per
 * file: "display.NES", "turbo.GB", "coreopt.GBC.mgba_gb_model". One table, one
 * enumeration primitive, and row-level writes - which is also how display.cfg's
 * most careful behavior became free. That file was rewritten whole on every
 * change, so it had to read back and preserve the modes of systems whose ROMs
 * were off the card; miss that and taking a card out, changing one setting and
 * putting it back would silently erase a choice. A row write cannot touch
 * another row, so there is nothing to preserve. */
typedef bool (*db_each_fn)(const char *key, const char *value, void *ctx);
void db_each_prefix(db *d, const char *prefix, db_each_fn fn, void *ctx);
/* Every key under a prefix, the last one first, without the values: from the
 * primary key's index alone, for a walk that wants the newest and stops. */
void db_each_key_down(db *d, const char *prefix, bool (*fn)(const char *key, void *ctx), void *ctx);
/* Every key whose second part begins with `second`, whatever the first is
 * (a setting keyed by a shelf's tag: sort.MUSE, fav.MUSE<tab><file>), in key
 * order, as db_each_prefix. The second part begins after the key's first
 * dot. It steps from one first part to the next, a dozen on a card, and
 * reads none of the rows between: a start asks this of both databases. */
void db_each_second(db *d, const char *second, db_each_fn fn, void *ctx);
/* Every play session whose value ends in a tab and "open" (stats.h), in key
 * order, as db_each_prefix: from an index of those alone. */
void db_each_open_session(db *d, db_each_fn fn, void *ctx);
/* Whether any key matches SQLite's GLOB `glob` (case kept; *, ? and [...] its
 * wildcards): the keys alone are read, never a value */
bool db_any_glob(db *d, const char *glob);
/* Whether the settings are in memory still, as a start has them until its
 * first write: a question of all the keys costs no read of the card then */
bool db_in_memory(const db *d);

/* --- what a scrape knows about one game -----------------------------------
 * A TABLE, not more settings rows. The settings namespace above is key/value
 * and `--dump` prints the whole of it; 1,708 synopses are neither settings nor
 * something anyone wants in a dump.
 *
 * DB_LIBRARY only. This describes the card's games, the way favorites and play
 * time do, rather than the handheld. Keyed on the ROM's folder and file name,
 * because that is what a game IS here - the tag keys per-system choices, and
 * this is per game.
 *
 * Every field is stored even though the screen shows two of them. Measured
 * 2026-09-15 over 78 real replies: a synopsis averages 670 characters and the
 * whole card is 1.7 MB of text, while re-scraping 1,708 games to add a column
 * later is an hour on one thread. Storing it is the cheap side of that trade
 * by a wide margin.
 *
 * The synopsis cap is 4 KB against a longest-seen 2,221 characters. A longer
 * one is truncated rather than refused: half a synopsis still reads. */
#define GAME_SYNOPSIS_MAX 4096
#define GAME_TITLE_MAX 256

typedef struct {
	char title[GAME_TITLE_MAX]; /* display only; folder/file remain the key */
	char year[8];              /* "1991" - the first four of any date form */
	char publisher[96];
	char developer[96];
	char players[8];
	char genres[128];          /* comma separated, English names */
	char esrb[16];
	char note[8];              /* the source's own score, out of 20 */
	char synopsis[GAME_SYNOPSIS_MAX];
} game_meta;

/* False when there is no row. `out` is zeroed either way, so a screen can draw
 * from it without asking twice. */
bool db_game_get(db *d, const char *folder, const char *file, game_meta *out);
/* A title-only read avoids loading synopses during a shelf scan. Empty or
 * absent titles return false. Empty titles in db_game_set preserve a known
 * title, including when an older --meta importer supplies only prose. */
bool db_game_title(db *d, const char *folder, const char *file, char *out, size_t n);

/* Every stored title of a folder's games at once, for a shelf scan: one query
 * a folder where the scan asked db_game_title once a game, compiling, running
 * and throwing away a statement each time. On the Pixel 2's card of 4708
 * titles that was 334 ms of every boot with the card's pages cached and 408
 * without, and the folder's query is 13 (2026-11-05). A row's title is the
 * column as stored; title_text it as db_game_title does, and an empty result
 * is no title. db_titles_load leaves `out` empty when it cannot read, which a
 * scan takes as no titles, as it took db_game_title's false. */
/* db_titles_load's query, which the games table's index games_titles holds
 * whole (db.c, games_schema): tools/db-check.c asks SQLite for its plan */
#define DB_TITLES_SQL "SELECT file, title FROM games WHERE folder=? AND title<>'';"
typedef struct { const char *file, *title; } db_title_row;
typedef struct { db_title_row *rows; int n; } db_titles;
bool db_titles_load(db *d, const char *folder, db_titles *out);
/* The stored title of `file`, or NULL */
const char *db_titles_find(const db_titles *t, const char *file);
/* A folder's rows whose title is still the one gamelist.xml gave them
 * (es_import, src/esmedia.h): nothing since wrote over it, a scrape, Rename
 * or a download of names. Those follow gamelist.xml when it changes. As
 * db_titles_load. */
bool db_es_titles_load(db *d, const char *folder, db_titles *out);
/* The row's title marked as gamelist.xml's, where the row's title is
 * `title` (title_text'd as stored): after es_import's db_game_set or
 * db_game_title_fill. False when the row has another title or none. */
bool db_game_es_set(db *d, const char *folder, const char *file, const char *title);
void db_titles_free(db_titles *t);

/* The player's own name for a game whose file keeps its name (Rename on an
 * arcade set, a BIOS set or a port, src/gamern.h): what the shelves and
 * every screen show before the title above. Its own table, so a download of
 * names (db_game_set) never writes over it and a game with no details has
 * no games row for it. Read as db_game_title reads (title_text, empty is
 * none). db_user_title_set with an empty or NULL title clears it; it goes
 * with db_game_del and with a db_game_move of either file. Library scope. */
bool db_user_title(db *d, const char *folder, const char *file, char *out, size_t n);
bool db_user_title_set(db *d, const char *folder, const char *file, const char *title);
/* A folder's player's names at once, for a shelf scan, as db_titles_load */
bool db_user_titles_load(db *d, const char *folder, db_titles *out);
bool db_game_set(db *d, const char *folder, const char *file, const game_meta *m);

/* ScreenScraper's "we do not know this game" (src/ssrun.h, SS_UNKNOWN) and
 * when it said so, `at` in seconds, so a run leaves the game alone for a
 * while: a console of games it does not know cost every run two seconds a
 * game, each counted against the account's day of unknown games (HTTP 431),
 * and the names pass asked about the same covered games again on every run.
 * A later answer about the game clears it; a renamed file is a new key and
 * is asked again. Library scope, as the games are. */
bool db_ss_miss_set(db *d, const char *folder, const char *file, long long at);
bool db_ss_miss_clear(db *d, const char *folder, const char *file);
/* A folder's misses said between `from` and `to`, as titles rows with an
 * empty title: db_titles_find finds one, db_titles_free frees them */
bool db_ss_misses_load(db *d, const char *folder, long long from, long long to,
                       db_titles *out);
/* A game's row gone, details and title with it, and the player's name for
 * it: the game was deleted from the card (src/gamedel.h). True when there
 * was a games row. */
bool db_game_del(db *d, const char *folder, const char *file);
/* A game's row following its file to `to` (Rename, src/gamern.h), its title
 * emptied so the new name is what the shelf shows: what a scrape found stays
 * with it, and a scrape names it again. A player's name under either file
 * goes too. True when there was a games row. */
bool db_game_move(db *d, const char *folder, const char *from, const char *to);
/* `title` into a row that has none, where no Rename emptied it: a row
 * db_game_set wrote and db_game_move never moved. A row from before the
 * library kept that mark is an import's or a Rename's, and nothing on the
 * card tells which; it takes the title only where `keeps_name` says the
 * game's file cannot have been renamed (an arcade set, a BIOS set, a port:
 * src/gamern.h's gr_shown_only). Every other column stays. True when the
 * title went in. Library scope. */
bool db_game_title_fill(db *d, const char *folder, const char *file, const char *title,
                        bool keeps_name);
/* A setting's key changed, its value kept, over any setting `to` was. True
 * when there was one. */
bool db_key_move(db *d, const char *from, const char *to);
/* Many writes as one transaction, for an import of a few thousand rows: one
 * commit where there would be one each. False when it could not begin, and
 * then each write commits on its own, as without it. */
bool db_begin(db *d);
bool db_commit(db *d);
/* The same, and on the card before db_commit_kept is back: for the few rows
 * that a file's place depends on; `ok` false, or a card that does not take
 * them, and none of them is. An fsync, so never for a setting. False
 * while another thread has a transaction open: db_commit_kept is then not to
 * be called, which would end that one. */
bool db_begin_kept(db *d);
bool db_commit_kept(db *d, bool ok);

/* Inspectable without being editable. Nothing on the device can read a
 * database - there is no sqlite3 binary - and losing the ability to SEE what a
 * setting is would be a real loss where losing the ability to edit it is not.
 * Reached from the launcher as --dump. */
void db_dump(db *d, FILE *out);

/* What db_open would seed, for a scope. Exposed so a check can assert that the
 * defaults and the code that reads them agree on every key, which is the thing
 * that rots first once these stop being files anyone looks at. */
typedef struct { const char *key; const char *value; } db_default;
const db_default *db_defaults(db_scope scope, size_t *count);

/* --- the two open handles -------------------------------------------------
 * Paths are passed in rather than read from platform.h, so this file stays
 * SDL-free and the check can link it without a window. */
bool db_init(const char *device_path, const char *library_path,
             const char *boot_env_path);
/* The same, the card's database opened on a thread of its own beside the
 * handheld's: `begin` starts it (NULL: opened here), `join` waits for it. */
bool db_init_beside(const char *device_path, const char *library_path, const char *boot_env_path,
                    void *(*begin)(int (*fn)(void *), void *ctx), void (*join)(void *thread));
/* The settings read whole at the open answer until the first write; from here
 * on the table alone does. Once the start is over: another program (a port's
 * helper, tools/pkset.c) may write them too. */
void db_kept_end(void);
size_t db_first_rows(char *out, size_t cap);
bool db_first_begin(const char *rows, size_t n);
/* How many keys were asked for that START_KEYS lacks: the picture then shows a
 * default in place of the player's choice. Each is said in the log once */
int db_first_end(void);
void db_shutdown(void);
db  *db_dev(void);      /* per handheld  */
db  *db_lib(void);      /* per card      */

/* The pages `d` has read so far, from SQLite's cache or from the card
 * (sqlite3_db_status's cache hits and misses): what a screen's frames cost
 * the database, which desk mode's `stats` says (tools/desk), so a check
 * holds a screen that draws every frame to reading nothing while it does */
long db_reads(db *d);

/* --- boot.env -------------------------------------------------------------
 * launch.sh needs two values before zyperos.elf exists: whether each radio
 * should come up. It is POSIX shell with busybox sed, and there is no sqlite3 binary
 * on the device, so it cannot read a database.
 *
 * So the launcher exports what the shell needs. The database stays
 * authoritative and this file is derived - deleting it costs nothing but a
 * boot at the shipped defaults, and the next settings change rewrites it.
 *
 * It is also FASTER than what it replaces. launch.sh used to run six seds
 * across four files, each one a fork; this is a single `.` of one file.
 *
 * Rewritten whenever either changes, not at shutdown: a handheld is
 * switched off by holding a button or by running the battery flat, and neither
 * is a chance to save anything. */
bool db_write_boot_env(void);

#endif
