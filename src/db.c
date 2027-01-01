/* SPDX-License-Identifier: GPL-3.0-only */
/* See db.h. No SDL and no platform header, deliberately, so the check can link
 * it without a window - the same reason atomic.c is kept clean. */
#include <sqlite3.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "brightseed.h"
#include "db.h"
#include "textadd.h"
#include "titletext.h"
#include "wipe.h"
#include "fnswitch.h"   /* FNS_KEY, for the boot env */

/* get and has: the two asked for hundreds of times at a start, prepared once
 * (0.3 ms each time on a Cortex-A35). Used under the connection's own mutex. */
/* The settings as they were at the open, sorted by key: a start asks for some
 * two hundred of them and walks them all four times, and one read of the
 * table answers every one. The first write ends it (kept_end), so what it
 * says is never older than the table; the memory stays until the close, for a
 * walk of another thread that is still on it. */
typedef struct { const char *key, *value; } kept_row;
struct db {
	sqlite3 *h;
	bool immutable;               /* WAY_READ cannot see changes in the WAL */
	sqlite3_stmt *get, *has;
	kept_row *kept;
	size_t kept_n, kept_bytes;
	char *kept_text;
	int kept_on;                  /* atomic */
	int open_set;                 /* atomic: a setting is in the open transaction */
};

/* Only for a start (db_init_beside): a handle opened any other way always asks
 * the table, which another handle or program may write */
static bool g_keep;
static int g_first_lacks;

static bool kept_is(const db *d) { return d && __atomic_load_n(&d->kept_on, __ATOMIC_ACQUIRE); }
static void kept_end(db *d) { if (d) __atomic_store_n(&d->kept_on, 0, __ATOMIC_RELEASE); }
bool db_sees_wal(const db *d) { return d && d->h && !d->immutable; }
bool db_in_memory(const db *d) { return kept_is(d); }

/* The first row whose key is not before `key` */
static size_t kept_from(const db *d, const char *key)
{
	size_t lo = 0, hi = d->kept_n;

	while (lo < hi) {
		size_t mid = lo + (hi - lo) / 2;

		if (strcmp(d->kept[mid].key, key) < 0) lo = mid + 1;
		else hi = mid;
	}
	return lo;
}

/* What the first home is drawn with before the databases are there
 * (db_first_rows); in order of key */
static const char *const START_KEYS[] = { "appearance", "battery_icon", "clock", "home", "home.zoom", "language",
	"look.accent", "look.corners", "look.dark", "look.focus", "look.folders", "look.light", "look.zyper",
	"night.from", "night.mode", "night.until", "night.warmth", "timezone" };
/* A key that the first home asks for and is not kept: said once each */
static void first_lacks(const char *key)
{
	static const char *said[32];
	int n = __atomic_load_n(&g_first_lacks, __ATOMIC_ACQUIRE);

	for (size_t i = 0; i < sizeof START_KEYS / sizeof *START_KEYS; i++)
		if (!strcmp(START_KEYS[i], key)) return;
	for (int i = 0; i < n && i < 32; i++)
		if (said[i] && !strcmp(said[i], key)) return;
	n = __atomic_fetch_add(&g_first_lacks, 1, __ATOMIC_ACQ_REL);
	if (n < 32) said[n] = strdup(key);
	fprintf(stderr, "first home: \"%s\" is asked for and not in START_KEYS\n", key);
}

static const kept_row *kept_find(const db *d, const char *key)
{
	size_t i = kept_from(d, key);

	if (!d->h) first_lacks(key);
	return i < d->kept_n && !strcmp(d->kept[i].key, key) ? &d->kept[i] : NULL;
}

static int kept_cmp(const void *a, const void *b)
{
	return strcmp(((const kept_row *)a)->key, ((const kept_row *)b)->key);
}

/* --- the defaults, compiled in ------------------------------------------
 * Shipped in the binary rather than as a .db in the payload, so there is no
 * second artifact to drift from this code and a deleted database self-heals
 * into a working one. These values are what config/zyperos.cfg shipped. */
static const db_default device_defaults[] = {
	/* A RUNG, 0..PLAT_VOL_MAX, which is what a nudge stores. config/zyperos.cfg
	 * shipped 40 percent and the launcher converted; keeping the percentage
	 * here would put two units under one key, and 15 percent would then be
	 * indistinguishable from rung 15. (40 * 20 + 50) / 100 = 8. */
	{ "volume",     "8"  },
	/* A rung too, of the device's own ladder: src/brightseed.h, which the
	 * Brick's and Smart Pro's splash lights a card's first start at */
	{ "brightness", BRIGHT_SEED_WORD },
	{ "audioout",   "auto" },  /* auto | speaker - see src/audioout.h */
	{ "channels",   "auto" },  /* auto | stereo | mono | left | right - ditto */
	{ "home",       "spotlight" }, /* home layout, independent of Appearance */
	/* bars | percentage | time | both: the corner's battery; the charge in
	 * the cell on a new card (2026-12-11; bars before, which a card that
	 * has it keeps, as seeding writes only what is absent) */
	{ "battery_icon", "percentage" },
	{ "autooff",    "120" },   /* seconds without input, 0 is off */
	{ "wifi",       "0"  },    /* what THIS device was last doing, not the */
	{ "bluetooth",  "0"  },    /* shipped default - seeding merges the two */
	/* TOUR_DONE_KEY (src/tour.h): 0 until the tutorial has been seen on this
	 * handheld, so it shows once - and once after the upgrade that brings
	 * it, as nothing before set it - and `--set tour.done=1` can skip it */
	{ "tour.done",  "0"  },
	/* The in-game menu's On-Screen Stats (src/game_menu.h, HUD_KEY):
	 * the line over every game, off until the player turns it on */
	{ "hud", "0" },
	/* ...and its page's (src/hudmenu.h): what it shows and how, each a
	 * word, as the page keeps them */
	{ "hud_items",      "fps,speed" },
	{ "hud_corner",     "tl" },
	{ "hud_edge",       "normal" },
	{ "hud_background", "pill" },
	{ "hud_opacity",    "100" },
	{ "hud_color",      "theme" },
	{ "hud_size",       "normal" },
	/* MENU > Language (src/i18n.h): a language's code, English until the
	 * first start's step or the menu says otherwise */
	{ "language",   "en" },
	/* MENU > Game Language on the Nintendo DS shelf (src/dslang.h): "auto",
	 * or one of the language words it lists */
	{ "ds_language", "auto" },
};

static const db_default library_defaults[] = {
	{ "timezone",       "America/New_York" },
	/* Date & Time's Auto (src/autozone.h): on, every card's from 1.0.5. A
	 * card from before that has the key already is switched on once by
	 * autozone_migrate, at its first start of 1.0.5. */
	{ "timezone.auto",  "1" },
	{ "startup_system", "NES" },

	/* Turbo, per system tag. `x:a~3,y:b~3` says X is a turbo A and Y a turbo
	 * B, three frames pressed and three released - about ten presses a second
	 * at 60 Hz.
	 *
	 * Listed only where BOTH of those are spare. X is the north button and Y
	 * is the west one; a two-button console uses south and east and leaves
	 * them both. A three-button Genesis takes west for its A - measured
	 * 2026-09-06 with Streets of Rage 2 - so it has one free button where
	 * turbo needs two, and SNES uses all four. MD and SFC are absent for that
	 * reason and not by oversight. */
	{ "turbo.NES",  "x:a~3,y:b~3" },
	{ "turbo.SMS",  "x:a~3,y:b~3" },
	{ "turbo.SG1000", "x:a~3,y:b~3" },
	{ "turbo.PCE",  "x:a~3,y:b~3" },
	{ "turbo.GB",   "x:a~3,y:b~3" },
	{ "turbo.GBC",  "x:a~3,y:b~3" },
	{ "turbo.NGP",  "x:a~3,y:b~3" },
	{ "turbo.NGPC", "x:a~3,y:b~3" },
	{ "turbo.GBA",  "x:a~3,y:b~3" },
	{ "turbo.GG",   "x:a~3,y:b~3" },

	/* No core options: a game's are the device's and every device's
	 * defaults, given at run time under the player's own rows
	 * (src/coreopts.h), so a "coreopt." row here is only ever the player's.
	 * 1.0.5 seeded them here; coreopts_migrate takes those out once. */
};

const db_default *db_defaults(db_scope scope, size_t *count)
{
	if (scope == DB_DEVICE) {
		*count = sizeof device_defaults / sizeof *device_defaults;
		return device_defaults;
	}
	*count = sizeof library_defaults / sizeof *library_defaults;
	return library_defaults;
}

/* --- schema --------------------------------------------------------------
 * WAL and synchronous=NORMAL for both. NORMAL leaves the same ~33 s writeback
 * window an unsynced write has, which is the right trade for a volume level:
 * losing the last nudge to a power cut costs nothing, and FULL costs 5x per
 * write to prevent it. Measured on the card, 2026-09-05. */
static const char SCHEMA[] =
	"PRAGMA journal_mode=WAL;"
	"PRAGMA synchronous=NORMAL;"
	"CREATE TABLE IF NOT EXISTS settings("
	"  key TEXT PRIMARY KEY NOT NULL,"
	"  value TEXT NOT NULL"
	");";

/* The card's games, one row each. Library scope only - a handheld has no
 * business holding a synopsis for a card that is not in it. See db.h. */
static const char GAMES_SCHEMA[] =
	"CREATE TABLE IF NOT EXISTS games("
	"  folder TEXT NOT NULL,"
	"  file TEXT NOT NULL,"
	"  year TEXT,"
	"  publisher TEXT,"
	"  developer TEXT,"
	"  players TEXT,"
	"  genres TEXT,"
	"  esrb TEXT,"
	"  note TEXT,"
	"  synopsis TEXT,"
	"  scraped INTEGER,"
	"  title TEXT NOT NULL DEFAULT '',"
	"  renamed INTEGER,"
	"  es TEXT,"
	"  PRIMARY KEY(folder, file)"
	");";

/* The titles alone, for db_titles_load (DB_TITLES_SQL), which every start
 * runs once a folder. A row holds its game's synopsis, so the rows of a
 * library with details are nearly the whole file, and SQLite went through
 * each one for its title: 2049 pages, 8.4 MB, for the 38 folders of a Pixel
 * 2's library of 8589 games, which is every page that database has, read off
 * the card in pieces before the first frame. From this index alone the same
 * titles are 81 pages, 0.3 MB (2026-12-22, a copy of that card's file).
 * Only the rows with a title, as the query asks. After the title column
 * (games_schema): a card from before the column has none to index. A card
 * from before the index gets it at its next open, which reads the table
 * once, as every start did; an older ZyperOS on that card keeps it current
 * without knowing it, as SQLite does for any index. */
static const char GAMES_TITLES_INDEX[] =
	"CREATE INDEX IF NOT EXISTS games_titles ON games(folder, file, title) WHERE title<>'';";

/* The play sessions still open (stats.h), for stats_recover, which every
 * start runs: nearly always none, and finding that out read every session
 * there is, 57 pages on a card with 1215 of them. This index holds the open
 * ones alone, one page. Library scope, where the sessions are. A card from before it
 * gets it at its next open, which reads the table once; an older ZyperOS on
 * that card keeps it current without knowing it. No reason to refuse a
 * database: without it db_each_open_session reads them all. */
#define SESS_OPEN "key>='sess.' AND key<'sess/' AND substr(value,-5)='\topen'"
static const char SESS_OPEN_INDEX[] =
	"CREATE INDEX IF NOT EXISTS sess_open ON settings(key) WHERE " SESS_OPEN ";";

/* The names the player gave games whose file keeps its name (Rename on an
 * arcade set or a port, db.h's db_user_title). A table of its own and not a
 * column of games: a row there is a game the library has details on, which
 * es_import, the details page and db_game_set's INSERT OR REPLACE all read
 * it as, and a name typed on a game with no details is not one. */
static const char USER_TITLES_SCHEMA[] =
	"CREATE TABLE IF NOT EXISTS user_titles("
	"  folder TEXT NOT NULL,"
	"  file TEXT NOT NULL,"
	"  title TEXT NOT NULL,"
	"  PRIMARY KEY(folder, file)"
	");";

/* ScreenScraper's "we do not know this game" and when it said so, per card
 * as the games are (db.h, db_ss_miss_set). Its own table, so no games row
 * stands for a game with nothing in it. */
static const char SS_MISS_SCHEMA[] =
	"CREATE TABLE IF NOT EXISTS ss_miss("
	"  folder TEXT NOT NULL,"
	"  file TEXT NOT NULL,"
	"  at INTEGER NOT NULL,"
	"  PRIMARY KEY(folder, file)"
	");";

static bool run(db *d, const char *sql)
{
	char *err = NULL;
	int rc = sqlite3_exec(d->h, sql, NULL, NULL, &err);
	if (err) sqlite3_free(err);
	return rc == SQLITE_OK;
}

/* Existing cards predate title and renamed. Inspect the columns rather than
 * ignoring an ALTER error: an unreadable or locked schema must not look like
 * an upgrade. ALTER adds a column without replacing rows, keys, settings or
 * timestamps.
 *
 * renamed (db.h, db_game_title_fill): 1 on a row Rename moved (db_game_move),
 * 0 on one written since it came (db_game_set), and NULL on a row from before
 * it, which nothing on the card can tell either way: an import and a Rename
 * left the same row.
 *
 * es (db.h, db_es_titles_load): the title gamelist.xml gave the row when
 * es_import wrote it, NULL on every other row. db_game_set's INSERT OR
 * REPLACE leaves it NULL (a scrape's row is the scrape's), and Rename
 * empties it with the title. NULL on a row from before it too: an import's
 * and a scrape's rows were the same, so those keep their title as before. */
static bool games_schema(db *d)
{
	sqlite3_stmt *st = NULL;
	bool has_title = false, has_renamed = false, has_es = false;
	int rc;

	if (!run(d, GAMES_SCHEMA) || !run(d, SS_MISS_SCHEMA) || !run(d, USER_TITLES_SCHEMA)) return false;
	if (sqlite3_prepare_v2(d->h, "PRAGMA table_info(games);", -1, &st, NULL) != SQLITE_OK)
		return false;
	while ((rc = sqlite3_step(st)) == SQLITE_ROW) {
		const char *name = (const char *)sqlite3_column_text(st, 1);
		if (name && !strcmp(name, "title")) has_title = true;
		if (name && !strcmp(name, "renamed")) has_renamed = true;
		if (name && !strcmp(name, "es")) has_es = true;
	}
	sqlite3_finalize(st);
	return rc == SQLITE_DONE &&
	       (has_title || run(d, "ALTER TABLE games ADD COLUMN title TEXT NOT NULL DEFAULT '';")) &&
	       (has_renamed || run(d, "ALTER TABLE games ADD COLUMN renamed INTEGER;")) &&
	       (has_es || run(d, "ALTER TABLE games ADD COLUMN es TEXT;")) &&
	       run(d, GAMES_TITLES_INDEX);
}

/* A database SQLite cannot read where it starts - not a database at all, or
 * damaged in its header or schema - is set aside under another name, with its
 * -wal and -shm, and a new one is made in its place. A power cut while the
 * card was being written can leave it so (2026-11-15, a Pixel 2 forced off
 * after a freeze), and without this the launcher came up on the shipped
 * defaults at every start from then on, the tutorial included, and nothing
 * set was ever remembered again, as the broken file stayed where it was. Set
 * aside and not deleted, so it can still be looked at or recovered; a later
 * one replaces it. Only for those two errors: a file that is busy, locked or
 * on a card that will not answer is left alone and the start goes on as
 * before. */
static bool unreadable(int code)
{
	return code == SQLITE_NOTADB || code == SQLITE_CORRUPT;
}

static void set_aside(const char *path)
{
	static const char *const suffix[] = { "", "-wal", "-shm" };
	char from[1100], to[1100];
	size_t i;

	for (i = 0; i < sizeof suffix / sizeof *suffix; i++) {
		snprintf(from, sizeof from, "%s%s", path, suffix[i]);
		snprintf(to, sizeof to, "%s.broken%s", path, suffix[i]);
		if (rename(from, to) != 0) unlink(to);
	}
}

/* The first line of the file NAME beside the database at PATH, its line end
 * taken off; empty when there is none */
static void beside(const char *path, const char *name, char *out, size_t n)
{
	const char *slash = strrchr(path, '/');
	char file[1100];
	FILE *f;

	out[0] = '\0';
	if (slash) snprintf(file, sizeof file, "%.*s/%s", (int)(slash - path), path, name);
	else snprintf(file, sizeof file, "%s", name);
	if (!(f = fopen(file, "r"))) return;
	if (!fgets(out, (int)n, f)) out[0] = '\0';
	fclose(f);
	out[strcspn(out, "\r\n")] = '\0';
}

/* What a set-aside device database still says, though it cannot be read:
 * that this handheld was in use, so the tutorial is not shown again; its
 * language, which the launcher keeps beside it on the card too (src/i18n.h,
 * LANG_FILE: "language", its code and a line end), so the start after is in
 * it and not in English; and its Appearance, which the launcher notes beside
 * it for the boot screen ("boot-theme", src/boottheme.h's line:
 * zytheme=light|dark|auto-FROM-UNTIL first), Auto with its Night Hours, so a
 * new database is not taken for a 1.0.5 card's (appearance.auto_106,
 * src/nightkeep.h). The rest is back to the shipped defaults. */
static void carry_over(db *d, const char *path)
{
	char code[32], line[160];
	const char *t;
	size_t i, n;

	db_set_str(d, "tour.done", "1");
	beside(path, "language", code, sizeof code);
	n = strlen(code);
	for (i = 0; i < n; i++)
		if (!((code[i] >= 'a' && code[i] <= 'z') || (code[i] >= 'A' && code[i] <= 'Z') || code[i] == '-'))
			break;
	if (n >= 2 && i == n) db_set_str(d, "language", code);
	beside(path, "boot-theme", line, sizeof line);
	if (strncmp(line, "zytheme=", 8)) return;
	t = line + 8;
	n = strcspn(t, " ");
	if ((n == 5 && !strncmp(t, "light", 5)) || (n == 4 && !strncmp(t, "dark", 4)))
		db_set_str(d, "appearance", n == 5 ? "light" : "dark");
	else if (n >= 4 && !strncmp(t, "auto", 4) && (n == 4 || t[4] == '-')) {
		int from, until, used = 0;

		db_set_str(d, "appearance", "auto");
		/* 1.1.0's: its hours too, the night.from and night.until it had */
		if (n > 4 && sscanf(t + 4, "-%d-%d%n", &from, &until, &used) == 2 && (size_t)used == n - 4 &&
		    from >= 0 && from < 24 * 60 && until >= 0 && until < 24 * 60) {
			db_set_int(d, "night.from", from);
			db_set_int(d, "night.until", until);
		}
	}
}

/* How a database is opened. WAL keeps its index in a file of its own beside
 * the database (-shm, 32 KB), and a card with no room for it refuses the open
 * whole: the launcher came up on the shipped defaults, in another zone and
 * language, with every setting on the card (2026-12-27, a full card).
 *
 * WAY_ALONE: SQLite's exclusive locking mode, which keeps that index in
 * memory. It reads the -wal too, and writes again as soon as there is room.
 * Another program is refused the file meanwhile (the menu over a port, with
 * portkeys beside it), and takes WAY_READ.
 * WAY_READ: for a file another one has alone, and a card that gives no -wal
 * either (read only, or no room for its name): the file as it is, never written. It does not see a -wal, so it
 * comes last. */
typedef enum { WAY_SHARED, WAY_ALONE, WAY_READ } open_way;
static db *open_once(const char *path, db_scope scope, open_way way, int *code);

/* The card gives no room, or takes no write, or another program has the file
 * alone for that reason: what is on it can still be read */
static bool no_room(int code)
{
	return code == SQLITE_FULL || code == SQLITE_IOERR || code == SQLITE_CANTOPEN || code == SQLITE_READONLY ||
	       code == SQLITE_BUSY;
}

db *db_open(const char *path, db_scope scope)
{
	int code = SQLITE_OK;
	db *d;

	if (!path || !*path) return NULL;
	if ((d = open_once(path, scope, WAY_SHARED, &code))) return d;
	if (no_room(code)) {
		const int first = code;

		if ((d = open_once(path, scope, WAY_ALONE, &code)))
			fprintf(stderr, "settings: %s opened alone (%s): the card is full?\n", path, sqlite3_errstr(first));
		else if ((d = open_once(path, scope, WAY_READ, &code)))
			fprintf(stderr, "settings: %s opened to read only (%s): nothing set now is kept\n", path, sqlite3_errstr(first));
		return d;
	}
	if (!unreadable(code)) return NULL;
	set_aside(path);
	fprintf(stderr, "settings: %s could not be read (%s); set aside as %s.broken, "
	        "a new one made\n", path, sqlite3_errstr(code), path);
	d = open_once(path, scope, WAY_SHARED, &code);
	if (d && scope == DB_DEVICE) carry_over(d, path);
	return d;
}

/* Every setting in one read. Without the memory for it, or with a value no C
 * string can hold, each is asked of the table as before. */
static void kept_read(db *d)
{
	sqlite3_stmt *st = NULL;
	size_t n = 0, room = 0, used = 0, size = 0, i;
	size_t *at = NULL;
	char *text = NULL;
	bool ok = false;
	int rc;

	if (sqlite3_prepare_v2(d->h, "SELECT key,value FROM settings;", -1, &st, NULL) != SQLITE_OK) return;
	while ((rc = sqlite3_step(st)) == SQLITE_ROW) {
		const char *k = (const char *)sqlite3_column_text(st, 0), *v = (const char *)sqlite3_column_text(st, 1);
		size_t kn, vn;

		if (!k || !v) goto out;
		kn = (size_t)sqlite3_column_bytes(st, 0) + 1;
		vn = (size_t)sqlite3_column_bytes(st, 1) + 1;
		if (strlen(k) + 1 != kn || strlen(v) + 1 != vn) goto out;
		if (n == room) {
			size_t *more = realloc(at, (room = room ? room * 2 : 512) * sizeof *at);

			if (!more) goto out;
			at = more;
		}
		if (used + kn + vn > size) {
			size_t want = (used + kn + vn) * 2 + 16384;
			char *more = malloc(want);

			if (!more) goto out;
			if (used) memcpy(more, text, used);
			if (text) wipe(text, size);
			free(text);
			text = more;
			size = want;
		}
		at[n++] = used;
		memcpy(text + used, k, kn);
		memcpy(text + used + kn, v, vn);
		used += kn + vn;
	}
	if (rc != SQLITE_DONE || !(d->kept = malloc((n ? n : 1) * sizeof *d->kept))) goto out;
	for (i = 0; i < n; i++) {
		d->kept[i].key = text + at[i];
		d->kept[i].value = d->kept[i].key + strlen(d->kept[i].key) + 1;
	}
	qsort(d->kept, n, sizeof *d->kept, kept_cmp);
	d->kept_n = n;
	d->kept_text = text;
	d->kept_bytes = size;
	__atomic_store_n(&d->kept_on, 1, __ATOMIC_RELEASE);
	ok = true;
out:
	sqlite3_finalize(st);
	free(at);
	if (!ok && text) {
		wipe(text, size);
		free(text);
	}
}

/* `path` as SQLite's own address of a file that nothing writes. False: too long */
static bool read_only_uri(const char *path, char *out, size_t n)
{
	size_t at = 0;

	if (!text_addf(out, n, &at, "file:")) return false;
	for (; *path; path++) {
		const bool plain = *path != '%' && *path != '?' && *path != '#';

		if (!text_addf(out, n, &at, plain ? "%c" : "%%%02X", (unsigned char)*path)) return false;
	}
	return text_addf(out, n, &at, "?immutable=1");
}

/* The settings can be read. With no room a table that is not there can't be
 * made, and one that is needs nothing made */
static bool has_settings(db *d) { return run(d, "SELECT value FROM settings LIMIT 1;"); }

static db *open_once(const char *path, db_scope scope, open_way way, int *code)
{
	db *d;
	const db_default *def;
	size_t n, i;
	char uri[1200];

	if (way == WAY_READ && !read_only_uri(path, uri, sizeof uri)) return NULL;
	if (!(d = calloc(1, sizeof *d))) return NULL;

	/* Serialized, whatever the library's default: the start's scan thread
	 * (main.c, scan_thread) reads both databases while the main thread reads
	 * the settings. The device's SQLite is serialized already; macOS's is
	 * multi-thread, where one connection on two threads at once corrupts
	 * the heap, and a host shot crashed in db_get_str that way (2026-11-07). */
	if ((*code = sqlite3_open_v2(way == WAY_READ ? uri : path, &d->h,
	                             (way == WAY_SHARED ? SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE
	                              : way == WAY_ALONE ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READONLY | SQLITE_OPEN_URI) |
	                             SQLITE_OPEN_FULLMUTEX, NULL)) != SQLITE_OK) {
		if (d->h) sqlite3_close(d->h);
		free(d);
		return NULL;
	}
	d->immutable = way == WAY_READ;
	if (way != WAY_SHARED) {
		/* Before the first read, which is what opens the index */
		if ((way == WAY_ALONE && !run(d, "PRAGMA locking_mode=EXCLUSIVE;")) || !has_settings(d)) {
			*code = sqlite3_errcode(d->h);
			db_close(d);
			return NULL;
		}
		if (way == WAY_ALONE) {
			run(d, SCHEMA);
			if (scope == DB_DEVICE) run(d, "PRAGMA secure_delete=ON;");
			if (scope == DB_LIBRARY) games_schema(d);
		}
	/* The device's: a key or a token that is taken out is not left in the
	 * file, where SQLite would only call its place free */
	} else if (!run(d, SCHEMA) || (scope == DB_DEVICE && !run(d, "PRAGMA secure_delete=ON;")) || (scope == DB_LIBRARY && !games_schema(d))) {
		*code = sqlite3_errcode(d->h);
		db_close(d);
		return NULL;
	}

	if (scope == DB_LIBRARY) run(d, SESS_OPEN_INDEX);

	/* The device database holds the RetroAchievements session token, so it
	 * asks for 0600. Sidecars included: a -wal holding the same pages at 0644
	 * would be the same secret in a different file. After the schema and not
	 * before, because journal_mode=WAL is what creates them.
	 *
	 * ON THE CARD THIS ACHIEVES NOTHING. /mnt/SDCARD is exfat mounted
	 * fmask=0022; exfat has no Unix permissions, so everything on it reads
	 * back 0755 whatever was asked for. Measured 2026-09-06.
	 *
	 * So do not delete this as dead, and do not trust it as protection. It is
	 * honored on ext4, on a development host, and on any card that is not
	 * exfat. */
	if (scope == DB_DEVICE) {
		char side[1100];
		chmod(path, 0600);
		snprintf(side, sizeof side, "%s-wal", path); chmod(side, 0600);
		snprintf(side, sizeof side, "%s-shm", path); chmod(side, 0600);
	}

	if (g_keep) kept_read(d);
	/* Seed only what is absent, so a default never overwrites a choice. That
	 * is the bug the old zyperos.cfg had until 2026-08: it was applied over
	 * the top of levels.cfg at every boot, putting the config ahead of the
	 * player. */
	def = db_defaults(scope, &n);
	for (i = 0; i < n; i++)
		if (!db_has(d, def[i].key))
			db_set_str(d, def[i].key, def[i].value);

	return d;
}

void db_close(db *d)
{
	if (!d) return;
	sqlite3_finalize(d->get);
	sqlite3_finalize(d->has);
	if (d->h) sqlite3_close(d->h);
	if (d->kept_text) wipe(d->kept_text, d->kept_bytes);
	free(d->kept_text);
	free(d->kept);
	free(d);
}

/* *st for `sql`, prepared at its first use, with `key` bound; NULL and the
 * mutex left when it cannot be. ask_end gives it back. */
static sqlite3_stmt *ask(db *d, sqlite3_stmt **st, const char *sql, const char *key)
{
	sqlite3_mutex_enter(sqlite3_db_mutex(d->h));
	if ((*st || sqlite3_prepare_v2(d->h, sql, -1, st, NULL) == SQLITE_OK) &&
	    sqlite3_bind_text(*st, 1, key, -1, SQLITE_STATIC) == SQLITE_OK) return *st;
	sqlite3_mutex_leave(sqlite3_db_mutex(d->h));
	return NULL;
}

static void ask_end(db *d, sqlite3_stmt *st)
{
	sqlite3_reset(st);
	sqlite3_clear_bindings(st);
	sqlite3_mutex_leave(sqlite3_db_mutex(d->h));
}

bool db_get_account(db *d, const char *user_key, char *user, size_t un,
                    const char *secret_key, char *secret, size_t sn)
{
	/* Longer than any value that fits, so an over-long one arrives long
	 * enough to be seen to be over-long. */
	char u[257], s[257];
	bool ok;

	db_get_str(d, user_key, u, sizeof u, "");
	db_get_str(d, secret_key, s, sizeof s, "");
	ok = un < sizeof u && sn < sizeof s && strlen(u) < un && strlen(s) < sn;
	wipe(user, un);
	wipe(secret, sn);
	if (ok) {
		memcpy(user, u, strlen(u) + 1);
		memcpy(secret, s, strlen(s) + 1);
	}
	wipe(u, sizeof u);
	wipe(s, sizeof s);
	return ok;
}

bool db_get_str(db *d, const char *key, char *out, size_t n, const char *fallback)
{
	sqlite3_stmt *st = NULL;
	const unsigned char *v;
	bool got = false;

	if (out && n) out[0] = '\0';
	if (kept_is(d) && key && out && n) {
		const kept_row *r = kept_find(d, key);

		if (r) snprintf(out, n, "%s", r->value);
		got = r != NULL;
	} else if (d && key && out && n && (st = ask(d, &d->get, "SELECT value FROM settings WHERE key=?;", key))) {
		if (sqlite3_step(st) == SQLITE_ROW && (v = sqlite3_column_text(st, 0))) {
			snprintf(out, n, "%s", (const char *)v);
			got = true;
		}
		ask_end(d, st);
	}
	if (!got && out && n) snprintf(out, n, "%s", fallback ? fallback : "");
	return got;
}

int db_get_int(db *d, const char *key, int fallback)
{
	char buf[64];
	char *end;
	long v;

	if (!db_get_str(d, key, buf, sizeof buf, NULL) || !buf[0]) return fallback;
	v = strtol(buf, &end, 10);
	/* A value that is not a number is not a zero. Saying so beats silently
	 * turning a typo into a setting. */
	if (end == buf || *end) return fallback;
	return (int)v;
}

bool db_has(db *d, const char *key)
{
	sqlite3_stmt *st = NULL;
	bool found = false;

	if (!d || !key) return false;
	if (kept_is(d)) return kept_find(d, key) != NULL;
	if (!(st = ask(d, &d->has, "SELECT 1 FROM settings WHERE key=?;", key))) return false;
	found = sqlite3_step(st) == SQLITE_ROW;
	ask_end(d, st);
	return found;
}

/* Less than this free on the card: a write that failed there found no room,
 * whatever SQLite calls it (a full card is a disk I/O error to it too, where
 * the -wal or the -shm has no place) */
#define CARD_ROOM (1024ull * 1024)

enum { FULL_NOT, FULL_SAY, FULL_SAID };
static int g_full;                    /* atomic */

static bool card_has_room(db *d)
{
	const char *path = sqlite3_db_filename(d->h, "main");
	struct statvfs v;

	return !path || statvfs(path, &v) != 0 || (unsigned long long)v.f_bavail * v.f_frsize >= CARD_ROOM;
}

static void full_turn(int from, int to)
{
	__atomic_compare_exchange_n(&g_full, &from, to, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

bool db_full_said(bool player)
{
	if (__atomic_load_n(&g_full, __ATOMIC_ACQUIRE) != FULL_SAY) return false;
	full_turn(FULL_SAY, player ? FULL_SAID : FULL_NOT);
	return player;
}

/* How the write of a setting ended, `rc` SQLite's */
static bool wrote(db *d, int rc)
{
	if (rc != SQLITE_DONE) {
		if (rc == SQLITE_FULL || (no_room(rc) && !card_has_room(d))) full_turn(FULL_NOT, FULL_SAY);
		return false;
	}
	/* Within a transaction it is not on the card before the commit */
	if (!sqlite3_get_autocommit(d->h)) __atomic_store_n(&d->open_set, 1, __ATOMIC_RELEASE);
	else if (__atomic_load_n(&g_full, __ATOMIC_ACQUIRE) == FULL_SAID && card_has_room(d)) full_turn(FULL_SAID, FULL_NOT);
	return true;
}

bool db_set_str(db *d, const char *key, const char *val)
{
	sqlite3_stmt *st = NULL;
	int rc;

	if (!d || !key || !val) return false;
	kept_end(d);
	/* INSERT OR REPLACE rather than UPSERT: 3.12.2 predates ON CONFLICT,
	 * and the device is the oldest sqlite this has to run against. */
	if ((rc = sqlite3_prepare_v2(d->h, "INSERT OR REPLACE INTO settings(key,value) VALUES(?,?);",
	                             -1, &st, NULL)) != SQLITE_OK)
		return wrote(d, rc);
	sqlite3_bind_text(st, 1, key, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 2, val, -1, SQLITE_TRANSIENT);
	rc = sqlite3_step(st);
	sqlite3_finalize(st);
	return wrote(d, rc);
}

bool db_set_int(db *d, const char *key, int val)
{
	char buf[32];
	snprintf(buf, sizeof buf, "%d", val);
	return db_set_str(d, key, buf);
}

bool db_del(db *d, const char *key)
{
	sqlite3_stmt *st = NULL;
	int rc;

	if (!d || !key) return false;
	kept_end(d);
	if ((rc = sqlite3_prepare_v2(d->h, "DELETE FROM settings WHERE key IN (?1,'" DB_LEFT_ROW "'||?1);", -1, &st, NULL)) != SQLITE_OK)
		return wrote(d, rc);
	sqlite3_bind_text(st, 1, key, -1, SQLITE_TRANSIENT);
	rc = sqlite3_step(st);
	sqlite3_finalize(st);
	return wrote(d, rc);
}

long db_changes(db *d)
{
	return d && d->h ? (long)sqlite3_total_changes(d->h) : 0;
}

long db_looks(db *d)
{
	int hit = 0, miss = 0, top;

	if (!d || !d->h) return 0;
	sqlite3_db_status(d->h, SQLITE_DBSTATUS_CACHE_HIT, &hit, &top, 0);
	sqlite3_db_status(d->h, SQLITE_DBSTATUS_CACHE_MISS, &miss, &top, 0);
	return (long)hit + miss;
}

/* --- the games table ------------------------------------------------------ */

static void col_str(sqlite3_stmt *st, int i, char *out, size_t n)
{
	const unsigned char *v = sqlite3_column_text(st, i);
	snprintf(out, n, "%s", v ? (const char *)v : "");
}

bool db_game_get(db *d, const char *folder, const char *file, game_meta *out)
{
	sqlite3_stmt *st = NULL;
	bool got = false;

	if (out) memset(out, 0, sizeof *out);
	if (!d || !folder || !file || !out) return false;
	if (sqlite3_prepare_v2(d->h,
	               "SELECT year,publisher,developer,players,genres,esrb,note,synopsis,title"
	               " FROM games WHERE folder=? AND file=?;", -1, &st, NULL) != SQLITE_OK)
		return false;
	sqlite3_bind_text(st, 1, folder, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 2, file, -1, SQLITE_TRANSIENT);
	if (sqlite3_step(st) == SQLITE_ROW) {
		col_str(st, 0, out->year,      sizeof out->year);
		col_str(st, 1, out->publisher, sizeof out->publisher);
		col_str(st, 2, out->developer, sizeof out->developer);
		col_str(st, 3, out->players,   sizeof out->players);
		col_str(st, 4, out->genres,    sizeof out->genres);
		col_str(st, 5, out->esrb,      sizeof out->esrb);
		col_str(st, 6, out->note,      sizeof out->note);
		col_str(st, 7, out->synopsis,  sizeof out->synopsis);
		title_text((const char *)sqlite3_column_text(st, 8), out->title, sizeof out->title);
		got = true;
	}
	sqlite3_finalize(st);
	return got;
}

bool db_game_title(db *d, const char *folder, const char *file, char *out, size_t n)
{
	sqlite3_stmt *st = NULL;

	if (!out || !n) return false;
	out[0] = '\0';
	if (!d || !folder || !file) return false;
	if (sqlite3_prepare_v2(d->h, "SELECT title FROM games WHERE folder=? AND file=?;",
	                       -1, &st, NULL) != SQLITE_OK) return false;
	sqlite3_bind_text(st, 1, folder, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 2, file, -1, SQLITE_TRANSIENT);
	if (sqlite3_step(st) == SQLITE_ROW)
		title_text((const char *)sqlite3_column_text(st, 0), out, n);
	sqlite3_finalize(st);
	return out[0] != '\0';
}

static int title_row_cmp(const void *a, const void *b)
{
	return strcmp(((const db_title_row *)a)->file, ((const db_title_row *)b)->file);
}

/* A folder's (file, title) rows from `sql`, which takes the folder */
static bool titles_load(db *d, const char *sql, const char *folder, db_titles *out)
{
	sqlite3_stmt *st = NULL;
	int cap = 0;

	if (!out) return false;
	memset(out, 0, sizeof *out);
	if (!d || !folder) return false;
	if (sqlite3_prepare_v2(d->h, sql, -1, &st, NULL) != SQLITE_OK) return false;
	sqlite3_bind_text(st, 1, folder, -1, SQLITE_TRANSIENT);
	while (sqlite3_step(st) == SQLITE_ROW) {
		const char *file = (const char *)sqlite3_column_text(st, 0);
		const char *title = (const char *)sqlite3_column_text(st, 1);
		size_t lf, lt;
		char *both;

		if (!file || !title) continue;
		if (out->n == cap) {
			int bigger = cap ? cap * 2 : 256;
			db_title_row *rows = realloc(out->rows, (size_t)bigger * sizeof *rows);

			if (!rows) break;
			out->rows = rows;
			cap = bigger;
		}
		/* The file and its title in one block: one allocation a row */
		lf = strlen(file);
		lt = strlen(title);
		if (!(both = malloc(lf + lt + 2))) break;
		memcpy(both, file, lf + 1);
		memcpy(both + lf + 1, title, lt + 1);
		out->rows[out->n].file = both;
		out->rows[out->n].title = both + lf + 1;
		out->n++;
	}
	sqlite3_finalize(st);
	/* As strcmp orders them, which is how db_titles_find looks: SQLite's
	 * BINARY order is the same, but the search should not lean on it */
	if (out->n > 1) qsort(out->rows, (size_t)out->n, sizeof *out->rows, title_row_cmp);
	return true;
}

bool db_titles_load(db *d, const char *folder, db_titles *out)
{
	/* An empty title is no title (db_game_title's false), so it is not kept */
	return titles_load(d, DB_TITLES_SQL, folder, out);
}

bool db_es_titles_load(db *d, const char *folder, db_titles *out)
{
	/* Still gamelist.xml's: nothing wrote another title over it */
	return titles_load(d, "SELECT file, title FROM games WHERE folder=? AND title<>'' AND es=title;",
	                   folder, out);
}

bool db_game_es_set(db *d, const char *folder, const char *file, const char *title)
{
	sqlite3_stmt *st = NULL;
	char t[GAME_TITLE_MAX];
	bool ok;

	if (!d || !folder || !file) return false;
	title_text(title, t, sizeof t);
	if (!t[0] || sqlite3_prepare_v2(d->h, "UPDATE games SET es=?1 WHERE folder=?2 AND file=?3 AND title=?1;",
	                                -1, &st, NULL) != SQLITE_OK)
		return false;
	sqlite3_bind_text(st, 1, t, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 2, folder, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 3, file, -1, SQLITE_TRANSIENT);
	ok = sqlite3_step(st) == SQLITE_DONE && sqlite3_changes(d->h) > 0;
	sqlite3_finalize(st);
	return ok;
}

/* --- the player's own names (db.h, db_user_title) ------------------------ */

bool db_user_titles_load(db *d, const char *folder, db_titles *out)
{
	return titles_load(d, "SELECT file, title FROM user_titles WHERE folder=? AND title<>'';",
	                   folder, out);
}

bool db_user_title(db *d, const char *folder, const char *file, char *out, size_t n)
{
	sqlite3_stmt *st = NULL;

	if (!out || !n) return false;
	out[0] = '\0';
	if (!d || !folder || !file) return false;
	if (sqlite3_prepare_v2(d->h, "SELECT title FROM user_titles WHERE folder=? AND file=?;",
	                       -1, &st, NULL) != SQLITE_OK) return false;
	sqlite3_bind_text(st, 1, folder, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 2, file, -1, SQLITE_TRANSIENT);
	if (sqlite3_step(st) == SQLITE_ROW)
		title_text((const char *)sqlite3_column_text(st, 0), out, n);
	sqlite3_finalize(st);
	return out[0] != '\0';
}

/* The player's name of `file` gone, as a statement on (folder, file) */
static bool user_title_drop(db *d, const char *folder, const char *file)
{
	sqlite3_stmt *st = NULL;
	bool ok;

	if (sqlite3_prepare_v2(d->h, "DELETE FROM user_titles WHERE folder=? AND file=?;", -1, &st,
	                       NULL) != SQLITE_OK)
		return false;
	sqlite3_bind_text(st, 1, folder, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 2, file, -1, SQLITE_TRANSIENT);
	ok = sqlite3_step(st) == SQLITE_DONE;
	sqlite3_finalize(st);
	return ok;
}

bool db_user_title_set(db *d, const char *folder, const char *file, const char *title)
{
	sqlite3_stmt *st = NULL;
	char t[GAME_TITLE_MAX];
	bool ok;

	if (!d || !folder || !file) return false;
	title_text(title, t, sizeof t);
	if (!t[0]) return user_title_drop(d, folder, file);
	/* INSERT OR REPLACE, as db_game_set: the device's sqlite predates
	 * ON CONFLICT */
	if (sqlite3_prepare_v2(d->h, "INSERT OR REPLACE INTO user_titles(folder,file,title) VALUES(?,?,?);",
	                       -1, &st, NULL) != SQLITE_OK)
		return false;
	sqlite3_bind_text(st, 1, folder, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 2, file, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 3, t, -1, SQLITE_TRANSIENT);
	ok = sqlite3_step(st) == SQLITE_DONE;
	sqlite3_finalize(st);
	return ok;
}

const char *db_titles_find(const db_titles *t, const char *file)
{
	int lo = 0, hi = t ? t->n - 1 : -1;

	while (lo <= hi) {
		int mid = lo + (hi - lo) / 2, c = strcmp(file, t->rows[mid].file);

		if (!c) return t->rows[mid].title;
		if (c < 0) hi = mid - 1;
		else lo = mid + 1;
	}
	return NULL;
}

void db_titles_free(db_titles *t)
{
	if (!t) return;
	for (int i = 0; i < t->n; i++) free((void *)t->rows[i].file);
	free(t->rows);
	memset(t, 0, sizeof *t);
}

/* --- ScreenScraper's misses (db.h) ----------------------------------------- */

bool db_ss_miss_set(db *d, const char *folder, const char *file, long long at)
{
	sqlite3_stmt *st = NULL;
	bool ok;

	if (!d || !folder || !file) return false;
	if (sqlite3_prepare_v2(d->h, "INSERT OR REPLACE INTO ss_miss(folder, file, at) VALUES(?,?,?);",
	                       -1, &st, NULL) != SQLITE_OK) return false;
	sqlite3_bind_text(st, 1, folder, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 2, file, -1, SQLITE_TRANSIENT);
	sqlite3_bind_int64(st, 3, at);
	ok = sqlite3_step(st) == SQLITE_DONE;
	sqlite3_finalize(st);
	return ok;
}

bool db_ss_miss_clear(db *d, const char *folder, const char *file)
{
	sqlite3_stmt *st = NULL;
	bool ok;

	if (!d || !folder || !file) return false;
	if (sqlite3_prepare_v2(d->h, "DELETE FROM ss_miss WHERE folder=? AND file=?;",
	                       -1, &st, NULL) != SQLITE_OK) return false;
	sqlite3_bind_text(st, 1, folder, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 2, file, -1, SQLITE_TRANSIENT);
	ok = sqlite3_step(st) == SQLITE_DONE;
	sqlite3_finalize(st);
	return ok;
}

bool db_ss_misses_load(db *d, const char *folder, long long from, long long to, db_titles *out)
{
	sqlite3_stmt *st = NULL;
	int cap = 0;

	if (!out) return false;
	memset(out, 0, sizeof *out);
	if (!d || !folder) return false;
	if (sqlite3_prepare_v2(d->h, "SELECT file FROM ss_miss WHERE folder=? AND at>=? AND at<=?;",
	                       -1, &st, NULL) != SQLITE_OK) return false;
	sqlite3_bind_text(st, 1, folder, -1, SQLITE_TRANSIENT);
	sqlite3_bind_int64(st, 2, from);
	sqlite3_bind_int64(st, 3, to);
	while (sqlite3_step(st) == SQLITE_ROW) {
		const char *file = (const char *)sqlite3_column_text(st, 0);
		size_t lf;
		char *both;

		if (!file) continue;
		if (out->n == cap) {
			int bigger = cap ? cap * 2 : 64;
			db_title_row *rows = realloc(out->rows, (size_t)bigger * sizeof *rows);

			if (!rows) break;
			out->rows = rows;
			cap = bigger;
		}
		/* As a titles row, the file and an empty title in one block, so
		 * db_titles_find and db_titles_free serve it */
		lf = strlen(file);
		if (!(both = malloc(lf + 2))) break;
		memcpy(both, file, lf + 1);
		both[lf + 1] = '\0';
		out->rows[out->n].file = both;
		out->rows[out->n].title = both + lf + 1;
		out->n++;
	}
	sqlite3_finalize(st);
	if (out->n > 1) qsort(out->rows, (size_t)out->n, sizeof *out->rows, title_row_cmp);
	return true;
}

bool db_game_set(db *d, const char *folder, const char *file, const game_meta *m)
{
	sqlite3_stmt *st = NULL;
	bool ok;
	char title[GAME_TITLE_MAX];

	if (!d || !folder || !file || !m) return false;
	/* INSERT OR REPLACE for the same reason db_set_str uses it: the device
	 * ships sqlite 3.12.2, which predates ON CONFLICT. */
	if (sqlite3_prepare_v2(d->h,
	               "INSERT OR REPLACE INTO games(folder,file,year,publisher,developer,"
	               "players,genres,esrb,note,synopsis,scraped,title,renamed)"
	               " VALUES(?,?,?,?,?,?,?,?,?,?,?,COALESCE(NULLIF(?,''),"
	               " (SELECT title FROM games WHERE folder=?13 AND file=?14),''),"
	               " CASE WHEN EXISTS(SELECT 1 FROM games WHERE folder=?13 AND file=?14)"
	               " THEN (SELECT renamed FROM games WHERE folder=?13 AND file=?14) ELSE 0 END);",
	               -1, &st, NULL) != SQLITE_OK)
		return false;
	sqlite3_bind_text(st,  1, folder,        -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st,  2, file,          -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st,  3, m->year,       -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st,  4, m->publisher,  -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st,  5, m->developer,  -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st,  6, m->players,    -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st,  7, m->genres,     -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st,  8, m->esrb,       -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st,  9, m->note,       -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 10, m->synopsis,   -1, SQLITE_TRANSIENT);
	/* The row's renamed mark goes with it, as its title does: a scrape over a
	 * game Rename moved is still a game the player named. */
	/* When, so a re-scrape can skip what it already has and a stale row can be
	 * told from one that was never written. Not in game_meta: nothing on a
	 * screen asks for it. */
	sqlite3_bind_int(st, 11, (int)time(NULL));
	title_text(m->title, title, sizeof title);
	sqlite3_bind_text(st, 12, title, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 13, folder, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 14, file, -1, SQLITE_TRANSIENT);
	ok = sqlite3_step(st) == SQLITE_DONE;
	sqlite3_finalize(st);
	return ok;
}

bool db_game_del(db *d, const char *folder, const char *file)
{
	sqlite3_stmt *st = NULL;
	bool ok;

	if (!d || !folder || !file ||
	    sqlite3_prepare_v2(d->h, "DELETE FROM games WHERE folder=? AND file=?;", -1, &st,
	                       NULL) != SQLITE_OK)
		return false;
	sqlite3_bind_text(st, 1, folder, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 2, file, -1, SQLITE_TRANSIENT);
	ok = sqlite3_step(st) == SQLITE_DONE && sqlite3_changes(d->h) > 0;
	sqlite3_finalize(st);
	/* and the player's name for it, which a game of that file later is not */
	user_title_drop(d, folder, file);
	return ok;
}

bool db_game_move(db *d, const char *folder, const char *from, const char *to)
{
	sqlite3_stmt *st = NULL;
	bool ok;

	if (!d || !folder || !from || !to ||
	    sqlite3_prepare_v2(d->h, "UPDATE OR REPLACE games SET file=?, title='', renamed=1, es=NULL WHERE folder=? AND file=?;",
	                       -1, &st, NULL) != SQLITE_OK)
		return false;
	sqlite3_bind_text(st, 1, to, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 2, folder, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 3, from, -1, SQLITE_TRANSIENT);
	ok = sqlite3_step(st) == SQLITE_DONE && sqlite3_changes(d->h) > 0;
	sqlite3_finalize(st);
	/* A file renamed shows its new name: no player's name, under either */
	user_title_drop(d, folder, from);
	user_title_drop(d, folder, to);
	return ok;
}

bool db_game_title_fill(db *d, const char *folder, const char *file, const char *title,
                        bool keeps_name)
{
	sqlite3_stmt *st = NULL;
	char t[GAME_TITLE_MAX];
	bool ok;

	if (!d || !folder || !file) return false;
	title_text(title, t, sizeof t);
	if (!t[0] || sqlite3_prepare_v2(d->h,
	               "UPDATE games SET title=? WHERE folder=? AND file=? AND title=''"
	               " AND (renamed=0 OR (renamed IS NULL AND ?));", -1, &st, NULL) != SQLITE_OK)
		return false;
	sqlite3_bind_text(st, 1, t, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 2, folder, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 3, file, -1, SQLITE_TRANSIENT);
	sqlite3_bind_int(st, 4, keeps_name);
	ok = sqlite3_step(st) == SQLITE_DONE && sqlite3_changes(d->h) > 0;
	sqlite3_finalize(st);
	return ok;
}

bool db_key_move(db *d, const char *from, const char *to)
{
	sqlite3_stmt *st = NULL;
	bool ok;

	kept_end(d);
	if (!d || !from || !to ||
	    sqlite3_prepare_v2(d->h, "UPDATE OR REPLACE settings SET key=? WHERE key=?;", -1, &st,
	                       NULL) != SQLITE_OK)
		return false;
	sqlite3_bind_text(st, 1, to, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 2, from, -1, SQLITE_TRANSIENT);
	ok = sqlite3_step(st) == SQLITE_DONE && sqlite3_changes(d->h) > 0;
	sqlite3_finalize(st);
	return ok;
}

bool db_key_copy(db *d, const char *from, const char *to)
{
	sqlite3_stmt *st = NULL;
	bool ok;

	if (!d || !from || !to ||
	    sqlite3_prepare_v2(d->h, "INSERT OR REPLACE INTO settings(key,value) SELECT ?,value FROM settings "
	                       "WHERE key=?;", -1, &st, NULL) != SQLITE_OK)
		return false;
	sqlite3_bind_text(st, 1, to, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 2, from, -1, SQLITE_TRANSIENT);
	ok = sqlite3_step(st) == SQLITE_DONE && sqlite3_changes(d->h) > 0;
	sqlite3_finalize(st);
	return ok;
}

bool db_begin(db *d)
{
	return d && run(d, "BEGIN;");
}

bool db_commit(db *d)
{
	int rc;

	if (!d) return false;
	rc = sqlite3_exec(d->h, "COMMIT;", NULL, NULL, NULL);
	/* A card's games alone say it on their own pages */
	if (__atomic_exchange_n(&d->open_set, 0, __ATOMIC_ACQ_REL)) wrote(d, rc == SQLITE_OK ? SQLITE_DONE : rc);
	return rc == SQLITE_OK;
}

bool db_rollback(db *d)
{
	if (!d || (!sqlite3_get_autocommit(d->h) && !run(d, "ROLLBACK;"))) return false;
	__atomic_store_n(&d->open_set, 0, __ATOMIC_RELEASE);
	return true;
}

bool db_begin_kept(db *d)
{
	/* Not to be changed within a transaction: with one of another thread's
	 * open this is already refused */
	if (!d || !run(d, "PRAGMA synchronous=FULL;")) return false;
	if (db_begin(d)) return true;
	run(d, "PRAGMA synchronous=NORMAL;");
	return false;
}

bool db_commit_kept(db *d, bool ok)
{
	ok = ok && db_commit(d);
	if (d && !ok) run(d, "ROLLBACK;");
	if (d) run(d, "PRAGMA synchronous=NORMAL;");
	return ok;
}

void db_wipe_old(db *d)
{
	if (d) run(d, "PRAGMA wal_checkpoint(TRUNCATE);");
}

void db_game_files(db *d, const char *folder, void (*fn)(const char *file, void *ctx), void *ctx)
{
	sqlite3_stmt *st = NULL;

	if (!d || !folder || !fn) return;
	if (sqlite3_prepare_v2(d->h, "SELECT file FROM games WHERE folder=?1 "
	                             "UNION SELECT file FROM user_titles WHERE folder=?1 "
	                             "UNION SELECT file FROM ss_miss WHERE folder=?1;",
	                       -1, &st, NULL) != SQLITE_OK)
		return;
	sqlite3_bind_text(st, 1, folder, -1, SQLITE_TRANSIENT);
	while (sqlite3_step(st) == SQLITE_ROW) {
		const unsigned char *f = sqlite3_column_text(st, 0);

		if (f) fn((const char *)f, ctx);
	}
	sqlite3_finalize(st);
}

void db_game_relocate(db *d, const char *folder, const char *from, const char *to_folder,
                      const char *to)
{
	static const char *const SQL[] = {
		"UPDATE OR REPLACE games SET folder=?1, file=?2 WHERE folder=?3 AND file=?4;",
		"UPDATE OR REPLACE user_titles SET folder=?1, file=?2 WHERE folder=?3 AND file=?4;",
		"UPDATE OR REPLACE ss_miss SET folder=?1, file=?2 WHERE folder=?3 AND file=?4;",
	};

	if (!d || !folder || !from || !to_folder || !to) return;
	for (size_t i = 0; i < sizeof SQL / sizeof SQL[0]; i++) {
		sqlite3_stmt *st = NULL;

		if (sqlite3_prepare_v2(d->h, SQL[i], -1, &st, NULL) != SQLITE_OK) continue;
		sqlite3_bind_text(st, 1, to_folder, -1, SQLITE_TRANSIENT);
		sqlite3_bind_text(st, 2, to, -1, SQLITE_TRANSIENT);
		sqlite3_bind_text(st, 3, folder, -1, SQLITE_TRANSIENT);
		sqlite3_bind_text(st, 4, from, -1, SQLITE_TRANSIENT);
		sqlite3_step(st);
		sqlite3_finalize(st);
	}
}

void db_game_return(db *d, const char *folder, const char *file, const char *to_folder)
{
	static const char *const SQL[] = {
		"UPDATE OR IGNORE games SET folder=?1 WHERE folder=?2 AND file=?3;",
		"UPDATE OR IGNORE user_titles SET folder=?1 WHERE folder=?2 AND file=?3;",
		"UPDATE OR IGNORE ss_miss SET folder=?1 WHERE folder=?2 AND file=?3;",
		"DELETE FROM games WHERE folder=?2 AND file=?3;",
		"DELETE FROM user_titles WHERE folder=?2 AND file=?3;",
		"DELETE FROM ss_miss WHERE folder=?2 AND file=?3;",
	};

	if (!d || !folder || !file || !to_folder || !strcmp(folder, to_folder)) return;
	for (size_t i = 0; i < sizeof SQL / sizeof SQL[0]; i++) {
		sqlite3_stmt *st = NULL;

		if (sqlite3_prepare_v2(d->h, SQL[i], -1, &st, NULL) != SQLITE_OK) continue;
		/* ?1 is in the first three alone, and its number stays */
		sqlite3_bind_text(st, 1, to_folder, -1, SQLITE_TRANSIENT);
		sqlite3_bind_text(st, 2, folder, -1, SQLITE_TRANSIENT);
		sqlite3_bind_text(st, 3, file, -1, SQLITE_TRANSIENT);
		sqlite3_step(st);
		sqlite3_finalize(st);
	}
}

#define ASIDE "aside."

/* "aside.<key>\x1f<why>", or NULL without memory */
static char *aside_key(const char *why, const char *key)
{
	size_t n = strlen(ASIDE) + strlen(key) + 1 + strlen(why) + 1;
	char *k = malloc(n);

	if (k) snprintf(k, n, ASIDE "%s\x1f%s", key, why);
	return k;
}

bool db_aside(db *d, const char *why, const char *key)
{
	char *k = why && key ? aside_key(why, key) : NULL;
	bool ok = k && db_key_move(d, key, k);

	free(k);
	return ok;
}

bool db_aside_put(db *d, const char *why, const char *key)
{
	char *k = why && key ? aside_key(why, key) : NULL;
	bool ok = k && db_set_str(d, k, "1");

	free(k);
	return ok;
}

bool db_aside_has(db *d, const char *key)
{
	char *lo = key ? aside_key("", key) : NULL, *hi = lo ? strdup(lo) : NULL;
	sqlite3_stmt *st = NULL;
	bool found = false;

	/* A range of its own: db_each_prefix takes a short prefix only */
	if (d && hi &&
	    sqlite3_prepare_v2(d->h, "SELECT 1 FROM settings WHERE key>=? AND key<? LIMIT 1;", -1, &st,
	                       NULL) == SQLITE_OK) {
		hi[strlen(hi) - 1]++;
		sqlite3_bind_text(st, 1, lo, -1, SQLITE_TRANSIENT);
		sqlite3_bind_text(st, 2, hi, -1, SQLITE_TRANSIENT);
		found = sqlite3_step(st) == SQLITE_ROW;
		sqlite3_finalize(st);
	}
	free(lo);
	free(hi);
	return found;
}

typedef struct aside_row {
	struct aside_row *next;
	char *key, *value;
} aside_row;

typedef struct {
	const char *why;
	aside_row *head;
} aside_ctx;

static bool an_aside(const char *key, const char *value, void *ctx)
{
	aside_ctx *c = ctx;
	const char *end = strrchr(key, '\x1f');
	aside_row *r;
	size_t n;

	if (!end || strcmp(end + 1, c->why)) return true;
	if (!(r = calloc(1, sizeof *r))) return false;
	n = (size_t)(end - key) - strlen(ASIDE);
	if (!(r->key = malloc(n + 1)) || !(r->value = strdup(value))) {
		free(r->key);
		free(r);
		return false;
	}
	memcpy(r->key, key + strlen(ASIDE), n);
	r->key[n] = '\0';
	r->next = c->head;
	c->head = r;
	return true;
}

void db_aside_each(db *d, const char *why, void (*fn)(const char *key, const char *value, void *ctx),
                   void *ctx)
{
	aside_ctx c = { why, NULL };
	aside_row *r;

	if (!why || !fn) return;
	/* Read first, then told: the listing does not see its own writes */
	db_each_prefix(d, ASIDE, an_aside, &c);
	while ((r = c.head)) {
		c.head = r->next;
		fn(r->key, r->value, ctx);
		free(r->key);
		free(r->value);
		free(r);
	}
}

bool db_aside_back(db *d, const char *why, const char *key, const char *to)
{
	char *k = why && key ? aside_key(why, key) : NULL;
	sqlite3_stmt *st = NULL;
	bool moved = false;

	if (!d || !k) {
		free(k);
		return false;
	}
	if (to && sqlite3_prepare_v2(d->h, "UPDATE OR IGNORE settings SET key=? WHERE key=?;", -1, &st,
	                             NULL) == SQLITE_OK) {
		sqlite3_bind_text(st, 1, to, -1, SQLITE_TRANSIENT);
		sqlite3_bind_text(st, 2, k, -1, SQLITE_TRANSIENT);
		moved = sqlite3_step(st) == SQLITE_DONE && sqlite3_changes(d->h) > 0;
		sqlite3_finalize(st);
	}
	if (!moved) db_del(d, k);
	free(k);
	return moved;
}

static bool read_prefix(db *d, const char *prefix, db_each_fn fn, void *ctx, bool live)
{
	sqlite3_stmt *st = NULL;
	const unsigned char *k, *v;
	char hi[256];
	size_t n;
	int rc;

	if (!d || !prefix || !fn) return false;
	/* A range rather than LIKE: no escaping question for keys that contain
	 * the wildcards, and it uses the primary key index. The upper bound is
	 * the prefix with its last byte incremented, which is the next key that
	 * cannot share it. */
	n = strlen(prefix);
	if (!n || n + 1 >= sizeof hi) return false;
	memcpy(hi, prefix, n + 1);
	hi[n - 1]++;

	if (!live && kept_is(d)) {
		size_t i;

		for (i = kept_from(d, prefix); i < d->kept_n && strcmp(d->kept[i].key, hi) < 0; i++)
			if (!fn(d->kept[i].key, d->kept[i].value, ctx)) return false;
		return true;
	}
	if (!d->h || sqlite3_prepare_v2(d->h, "SELECT key,value FROM settings "
	                     "WHERE key >= ? AND key < ? ORDER BY key;",
	               -1, &st, NULL) != SQLITE_OK)
		return false;
	rc = sqlite3_bind_text(st, 1, prefix, -1, SQLITE_TRANSIENT);
	if (rc == SQLITE_OK) rc = sqlite3_bind_text(st, 2, hi, -1, SQLITE_TRANSIENT);
	if (rc == SQLITE_OK) {
		while ((rc = sqlite3_step(st)) == SQLITE_ROW) {
			k = sqlite3_column_text(st, 0);
			v = sqlite3_column_text(st, 1);
			if (!k || !v || !fn((const char *)k, (const char *)v, ctx)) break;
		}
	}
	return sqlite3_finalize(st) == SQLITE_OK && rc == SQLITE_DONE;
}

void db_each_prefix(db *d, const char *prefix, db_each_fn fn, void *ctx)
{
	read_prefix(d, prefix, fn, ctx, false);
}

void db_each_key_down(db *d, const char *prefix, bool (*fn)(const char *key, void *ctx), void *ctx)
{
	sqlite3_stmt *st = NULL;
	const unsigned char *k;
	char hi[256];
	size_t n;

	if (!d || !prefix || !fn) return;
	n = strlen(prefix);
	if (!n || n + 1 >= sizeof hi) return;
	memcpy(hi, prefix, n + 1);
	hi[n - 1]++;                    /* as db_each_prefix */
	if (sqlite3_prepare_v2(d->h, "SELECT key FROM settings WHERE key >= ? AND key < ? ORDER BY key DESC;",
	                       -1, &st, NULL) != SQLITE_OK)
		return;
	sqlite3_bind_text(st, 1, prefix, -1, SQLITE_TRANSIENT);
	sqlite3_bind_text(st, 2, hi, -1, SQLITE_TRANSIENT);
	while (sqlite3_step(st) == SQLITE_ROW)
		if (!fn((k = sqlite3_column_text(st, 0)) ? (const char *)k : "", ctx)) break;
	sqlite3_finalize(st);
}

/* The first key at or past `from`, copied over `*key` (grown as it needs);
 * false for none, or when the read or the memory failed */
static bool key_from(sqlite3_stmt *st, const char *from, size_t n, char **key)
{
	const char *k;
	char *to;
	bool got = false;

	sqlite3_bind_text(st, 1, from, (int)n, SQLITE_TRANSIENT);
	if (sqlite3_step(st) == SQLITE_ROW && (k = (const char *)sqlite3_column_text(st, 0)) &&
	    /* two more than the key: what the walk writes after it */
	    (to = realloc(*key, strlen(k) + 2))) {
		strcpy(to, k);
		*key = to;
		got = true;
	}
	sqlite3_reset(st);
	return got;
}

void db_each_second(db *d, const char *second, db_each_fn fn, void *ctx)
{
	sqlite3_stmt *next = NULL, *st = NULL;
	const unsigned char *k, *v;
	char *key = NULL, *dot, *lo, *hi;
	size_t n;
	bool more = true;

	if (!d || !second || !*second || !fn) return;
	if (sqlite3_prepare_v2(d->h, "SELECT key FROM settings WHERE key >= ? ORDER BY key LIMIT 1;",
	                       -1, &next, NULL) != SQLITE_OK ||
	    sqlite3_prepare_v2(d->h, "SELECT key,value FROM settings "
	                       "WHERE key >= ? AND key < ? ORDER BY key;", -1, &st, NULL) != SQLITE_OK) {
		sqlite3_finalize(next);
		return;
	}
	/* From one first part to the next: "sess." and all its rows are one step,
	 * two looks down the primary key's index. Bytes and not characters, as
	 * the index orders them: a file's name may be no UTF-8. */
	more = key_from(next, "", 0, &key);
	while (more) {
		if (!(dot = strchr(key, '.'))) {
			/* No second part: on to the next key there is */
			n = strlen(key);
			key[n++] = '\1';
			more = key_from(next, key, n, &key);
			continue;
		}
		dot[1] = '\0';
		lo = sqlite3_mprintf("%s%s", key, second);
		hi = sqlite3_mprintf("%s%s", key, second);
		if (!lo || !hi) {
			sqlite3_free(lo);
			sqlite3_free(hi);
			break;
		}
		hi[strlen(hi) - 1]++;
		sqlite3_bind_text(st, 1, lo, -1, sqlite3_free);
		sqlite3_bind_text(st, 2, hi, -1, sqlite3_free);
		while (more && sqlite3_step(st) == SQLITE_ROW) {
			k = sqlite3_column_text(st, 0);
			v = sqlite3_column_text(st, 1);
			more = fn(k ? (const char *)k : "", v ? (const char *)v : "", ctx);
		}
		sqlite3_reset(st);
		/* Past every key of this first part: the byte after the dot's */
		*dot = '.' + 1;
		more = more && key_from(next, key, strlen(key), &key);
	}
	sqlite3_finalize(next);
	sqlite3_finalize(st);
	free(key);
}

void db_each_open_session(db *d, db_each_fn fn, void *ctx)
{
	sqlite3_stmt *st = NULL;
	const unsigned char *k, *v;
	bool given = false;
	int rc;

	if (!d || !fn) return;
	/* By name, so it is this index or an error */
	rc = sqlite3_prepare_v2(d->h, "SELECT key,value FROM settings INDEXED BY sess_open WHERE " SESS_OPEN
	                        " ORDER BY key;", -1, &st, NULL);
	while (rc == SQLITE_OK && (rc = sqlite3_step(st)) == SQLITE_ROW) {
		k = sqlite3_column_text(st, 0);
		v = sqlite3_column_text(st, 1);
		given = true;
		rc = fn(k ? (const char *)k : "", v ? (const char *)v : "", ctx) ? SQLITE_OK : SQLITE_DONE;
	}
	sqlite3_finalize(st);
	/* No such index (a card that could not be written when it was opened),
	 * or one that cannot be read: every session is, as before it */
	if (rc != SQLITE_DONE && !given) db_each_prefix(d, "sess.", fn, ctx);
}

bool db_any_glob(db *d, const char *glob)
{
	sqlite3_stmt *st = NULL;
	bool any;

	if (kept_is(d) && glob) {
		size_t i;

		for (i = 0; i < d->kept_n; i++)
			if (!sqlite3_strglob(glob, d->kept[i].key)) return true;
		return false;
	}
	if (!d || !glob || sqlite3_prepare_v2(d->h, "SELECT 1 FROM settings WHERE key GLOB ? LIMIT 1;", -1, &st, NULL) != SQLITE_OK)
		return false;
	sqlite3_bind_text(st, 1, glob, -1, SQLITE_TRANSIENT);
	any = sqlite3_step(st) == SQLITE_ROW;
	sqlite3_finalize(st);
	return any;
}

/* Whether a key's VALUE is a credential, by the name it was given.
 *
 * A convention rather than a list, so a key added next year is covered by
 * having been named honestly rather than by somebody remembering this
 * function. Three exist today: ra.token, ss.password and sgdb.key. */
static bool secret_key(const char *k)
{
	size_t n = k ? strlen(k) : 0;
	const char *suffix[] = { ".token", ".password", ".key" };
	size_t i, m;

	for (i = 0; i < sizeof suffix / sizeof suffix[0]; i++) {
		m = strlen(suffix[i]);
		if (n >= m && strcmp(k + n - m, suffix[i]) == 0) return true;
	}
	return false;
}

void db_dump(db *d, FILE *out)
{
	sqlite3_stmt *st = NULL;
	const unsigned char *k, *v;

	if (!d || !out) return;
	if (sqlite3_prepare_v2(d->h, "SELECT key,value FROM settings ORDER BY key;",
	               -1, &st, NULL) != SQLITE_OK) {
		fprintf(out, "  (cannot read settings)\n");
		return;
	}
	while (sqlite3_step(st) == SQLITE_ROW) {
		k = sqlite3_column_text(st, 0);
		v = sqlite3_column_text(st, 1);
		/* Headset addresses are part of the key itself. */
		if (k && !strncmp((const char *)k, "btvolume.", 9)) {
			fprintf(out, "  btvolume.[headset] %s\n", v ? (const char *)v : "");
			continue;
		}
		/* THE SECRETS ARE COUNTED, NOT PRINTED. This tool exists because
		 * there is no sqlite3 on the device, so it is run over adb and its
		 * output lands in a terminal, a log, a paste or a screen share. It
		 * printed ra.token from the day the account arrived and would have
		 * printed ss.password from today - and unlike a token, that one is
		 * the credential itself and is reusable.
		 *
		 * A length is still worth having: it is what tells "nothing stored"
		 * apart from "stored, and something is wrong with it". */
		if (secret_key(k ? (const char *)k : "")) {
			fprintf(out, "  %-16s [hidden, %d characters]\n",
			        (const char *)k, v ? (int)strlen((const char *)v) : 0);
			continue;
		}
		fprintf(out, "  %-16s %s\n", k ? (const char *)k : "?",
		        v ? (const char *)v : "");
	}
	sqlite3_finalize(st);
}

/* --- the two open handles ------------------------------------------------ */
static db *g_dev, *g_lib;
static char g_boot_env[1024];
static char g_library_path[1024];

/* A folder change in the port menu can live only in the WAL. Never
 * infer "no overrides" from an immutable snapshot, a failed open or a
 * partial query. A fresh reader must not create a missing database. */
bool db_library_prefix_current(const char *prefix, db_each_fn fn, void *ctx)
{
	db reader = { 0 };
	bool ok;

	if (g_lib && !g_lib->immutable) return read_prefix(g_lib, prefix, fn, ctx, true);
	if (!g_library_path[0]) return false;
	/* WAL mode may need to create its shared-memory index after the
	 * previous connection closed. Omit CREATE for the database itself. */
	ok = sqlite3_open_v2(g_library_path, &reader.h, SQLITE_OPEN_READWRITE | SQLITE_OPEN_FULLMUTEX, NULL) == SQLITE_OK
	     && read_prefix(&reader, prefix, fn, ctx, true);
	if (!ok && reader.h && sqlite3_errcode(reader.h) != SQLITE_OK)
		fprintf(stderr, "settings: current library query failed (%d): %s\n",
		        sqlite3_extended_errcode(reader.h), sqlite3_errmsg(reader.h));
	if (reader.h) sqlite3_close(reader.h);
	return ok;
}

static void remember_library(const char *path)
{
	if (path && strlen(path) < sizeof g_library_path) strcpy(g_library_path, path);
}

struct lib_open { const char *path; };
static int lib_open_run(void *u)
{
	g_lib = db_open(((struct lib_open *)u)->path, DB_LIBRARY);
	return 0;
}

bool db_init_beside(const char *device_path, const char *library_path, const char *boot_env_path,
                    void *(*begin)(int (*fn)(void *), void *ctx), void (*join)(void *thread))
{
	struct lib_open lib = { library_path };
	void *t;

	db_shutdown();
	remember_library(library_path);
	g_keep = true;
	t = begin(lib_open_run, &lib);
	g_dev = db_open(device_path, DB_DEVICE);
	if (t) join(t);
	else lib_open_run(&lib);
	g_keep = false;
	snprintf(g_boot_env, sizeof g_boot_env, "%s", boot_env_path ? boot_env_path : "");
	return g_dev && g_lib;
}

/* The settings a start's first home is drawn with, before the databases are
 * there (START_KEYS, written by the last run): "key\0value\0", in order of
 * key. Read only; db_first_end before the databases are opened. */
size_t db_first_rows(char *out, size_t cap)
{
	size_t n = 0;

	for (size_t i = 0; i < sizeof START_KEYS / sizeof *START_KEYS; i++) {
		char v[256];
		size_t k = strlen(START_KEYS[i]) + 1, l;

		if (!db_get_str(!strcmp(START_KEYS[i], "timezone") ? g_lib : g_dev, START_KEYS[i], v, sizeof v, "")) continue;
		l = strlen(v) + 1;
		if (n + k + l > cap) return 0;
		memcpy(out + n, START_KEYS[i], k);
		memcpy(out + n + k, v, l);
		n += k + l;
	}
	return n;
}

bool db_first_begin(const char *rows, size_t n)
{
	db *d = g_dev || g_lib || !n || rows[n - 1] ? NULL : calloc(1, sizeof *d);

	if (!d) return false;
	d->kept_text = malloc(n);
	d->kept = malloc(sizeof *d->kept * (sizeof START_KEYS / sizeof *START_KEYS));
	if (!d->kept_text || !d->kept) { db_close(d); return false; }
	memcpy(d->kept_text, rows, n);
	d->kept_bytes = n;
	for (size_t at = 0; at < n && d->kept_n < sizeof START_KEYS / sizeof *START_KEYS;) {
		const char *k = d->kept_text + at, *v = k + strlen(k) + 1;

		if (v >= d->kept_text + n) break;
		d->kept[d->kept_n++] = (kept_row){ k, v };
		at = (size_t)(v - d->kept_text) + strlen(v) + 1;
	}
	d->kept_on = 1;
	g_dev = g_lib = d;
	return true;
}

int db_first_end(void)
{
	db *d = g_dev;

	g_dev = g_lib = NULL;
	db_close(d);
	return __atomic_load_n(&g_first_lacks, __ATOMIC_ACQUIRE);
}

void db_kept_end(void)
{
	kept_end(g_dev);
	kept_end(g_lib);
}

/* The port menu owns the library. Holding its handle here can prevent
 * menu writes, or keep pointing at an old file after a card change.
 * Open it only for a complete read of the current folder rules. */
bool db_init_follower(const char *device_path, const char *library_path)
{
	db_shutdown();
	remember_library(library_path);
	g_dev = db_open(device_path, DB_DEVICE);
	return g_dev != NULL;
}

bool db_init(const char *device_path, const char *library_path,
             const char *boot_env_path)
{
	db_shutdown();
	remember_library(library_path);
	g_dev = db_open(device_path, DB_DEVICE);
	g_lib = db_open(library_path, DB_LIBRARY);
	snprintf(g_boot_env, sizeof g_boot_env, "%s", boot_env_path ? boot_env_path : "");
	return g_dev && g_lib;
}

void db_shutdown(void)
{
	db_close(g_dev); g_dev = NULL;
	db_close(g_lib); g_lib = NULL;
	g_library_path[0] = '\0';
	g_boot_env[0] = '\0';
}

db *db_dev(void) { return g_dev; }
db *db_lib(void) { return g_lib; }

long db_reads(db *d)
{
	int hit = 0, miss = 0, most = 0;

	if (!d) return 0;
	sqlite3_db_status(d->h, SQLITE_DBSTATUS_CACHE_HIT, &hit, &most, 0);
	sqlite3_db_status(d->h, SQLITE_DBSTATUS_CACHE_MISS, &miss, &most, 0);
	return (long)hit + miss;
}

/* --- boot.env, see db.h -------------------------------------------------- */
bool db_write_boot_env(void)
{
	static char last[512];
	char body[512];
	char tmp[1100];
	char fns[16];
	FILE *f;
	int n;

	if (!g_dev || !g_lib || !g_boot_env[0]) return false;
	/* MENU > System > FN Switch's job as kept, "" for none kept: a device
	 * file whose switch holds Wi-Fi off brings no Wi-Fi up at the start
	 * (sd/brick/device.sh; src/fnswitch.h). One word of a-z, quoted */
	db_get_str(g_dev, FNS_KEY, fns, sizeof fns, "");
	for (n = 0; fns[n]; n++)
		if (fns[n] < 'a' || fns[n] > 'z') { fns[0] = '\0'; break; }

	/* Shell-read (launch.sh's boot_env, which reads these lines as they are
	 * and no longer sources them), so every value is quoted and nothing is
	 * computed here.
	 * The launcher already resolved "the player's choice, else the shipped
	 * default" by seeding, which is why launch.sh needs no fallback for
	 * either. */
	n = snprintf(body, sizeof body,
	             "# Written by ZyperOS from the settings database. Derived, not\n"
	             "# authoritative: delete it and the next settings change\n"
	             "# rewrites it. Read by launch.sh before zyperos.elf runs.\n"
	             "WIFI='%d'\n"
	             "BLUETOOTH='%d'\n"
	             "FNSWITCH='%s'\n",
	             db_get_int(g_dev, "wifi", 0) ? 1 : 0,
	             db_get_int(g_dev, "bluetooth", 0) ? 1 : 0, fns);
	if (n < 0 || n >= (int)sizeof body) return false;

	/* NOTHING TO DO IF NOTHING CHANGED, and this is not an optimization for
	 * its own sake. Writing a file that has not changed put a replacement on
	 * paths the database was meant to take it off (the volume rocker used to
	 * call this): measured at 3.03 ms median and 9.27 ms at the tail, against a
	 * 16.7 ms frame. */
	/* Unless it is not there. The memo is about avoiding a rewrite, not about
	 * refusing to create the file: this thing's whole license to be a cache is
	 * that deleting it costs nothing, and skipping here would make a deleted
	 * boot.env stay deleted until some unrelated setting moved. */
	{
		struct stat sb;
		if (!strcmp(body, last) && stat(g_boot_env, &sb) == 0) return true;
	}
	/* And the first write of a start, which every start makes, compares with
	 * the file there: the same, and it stays as it is. Each rewrite is a new
	 * file and a rename in the folder that holds the two databases, and a
	 * power cut soon after one (a start ends in a freeze, the player holds
	 * POWER) can leave that folder for the next start's card check to repair
	 * (2026-11-15). */
	if (!last[0]) {
		char was[sizeof body];
		size_t got = 0;

		if ((f = fopen(g_boot_env, "r"))) {
			got = fread(was, 1, sizeof was - 1, f);
			fclose(f);
		}
		was[got] = '\0';
		if (got && !strcmp(was, body)) {
			snprintf(last, sizeof last, "%s", body);
			return true;
		}
	}

	/* Written to a temporary and renamed, but NOT fsynced. rename is what
	 * makes it atomic on a filesystem that keeps order, so launch.sh never
	 * reads half a file there; exFAT after a power cut can still give it
	 * junk, which launch.sh's boot_env passes over. The fsync
	 * would only add durability, and this file is derived - losing it to a
	 * power cut costs one boot at the shipped defaults and the next settings
	 * change rewrites it. That is the whole reason it is allowed to be a
	 * cache. */
	snprintf(tmp, sizeof tmp, "%s.new", g_boot_env);
	if (!(f = fopen(tmp, "w"))) return false;
	if (fputs(body, f) == EOF) { fclose(f); unlink(tmp); return false; }
	if (fclose(f) != 0) { unlink(tmp); return false; }
	if (rename(tmp, g_boot_env) != 0) { unlink(tmp); return false; }

	snprintf(last, sizeof last, "%s", body);
	return true;
}
