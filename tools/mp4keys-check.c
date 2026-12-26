/* SPDX-License-Identifier: GPL-3.0-only */
/* MP4's settings under its own name (src/mp4keys.h): a handheld's database
 * from 1.0.6, MP4's settings under "muse.", moved to "mp4." at the first
 * start of 1.1.0 - each value kept, once, nothing reset. The old names are
 * written out here as 1.0.6 wrote them (src/main.c, src/shelfbuild.c,
 * src/nowplaying_looks.c before the rename), not taken from the header. */
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../src/db.h"
#include "../src/mp4keys.h"

static int fails, checks;
static char dir[] = "/tmp/mp4keys-check-XXXXXX";
static char DEV[sizeof dir + sizeof "/device.db"];

static void ck(int cond, const char *what)
{
	checks++;
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

static int is(db *d, const char *key, const char *want)
{
	char v[64];

	db_get_str(d, key, v, sizeof v, "(none)");
	return !strcmp(v, want);
}

static bool count(const char *key, const char *value, void *ctx)
{
	(void)key, (void)value;
	++*(int *)ctx;
	return true;
}

/* How many settings are left under the old name */
static int old_left(db *d)
{
	int n = 0;

	db_each_prefix(d, "muse.", count, &n);
	return n;
}

/* The database gone, with its journal, for the next case's new handheld */
static void wipe(void)
{
	static const char *const tail[] = { "", "-wal", "-shm", "-journal" };
	char p[sizeof DEV + 8];
	size_t i;

	for (i = 0; i < sizeof tail / sizeof tail[0]; i++) {
		snprintf(p, sizeof p, "%s%s", DEV, tail[i]);
		unlink(p);
	}
}

/* A new start: the database closed and opened again, as the launcher does */
static db *restart(db *d)
{
	if (d) db_close(d);
	return db_open(DEV, DB_DEVICE);
}

/* What 1.0.6 left on a handheld whose player chose each of them */
static void old_settings(db *d)
{
	db_set_str(d, "muse.mode", "shuffle");
	db_set_str(d, "muse.show", "music");
	db_set_str(d, "muse.show_all_once", "1");
	db_set_str(d, "muse.look", "vinyl");
	/* A book's and a video's places are not under MP4's old name, and
	 * stay where they are */
	db_set_str(d, "book./mnt/SDCARD/Audiobooks/Dune", "4:1834.5");
	db_set_str(d, "video./mnt/SDCARD/Videos/Trip.mp4", "61.0");
}

static void upgrade(void)
{
	db *d;
	int n;

	printf("a 1.0.6 handheld's MP4 settings, at 1.1.0's first start:\n");
	d = restart(NULL);
	old_settings(d);
	d = restart(d);
	n = mp4keys_migrate(d);
	ck(n == 4, "the four moved");
	ck(is(d, "mp4.mode", "shuffle"), "the mode, shuffle, under mp4.mode");
	ck(is(d, "mp4.show", "music"), "Show, Music, under mp4.show");
	ck(is(d, "mp4.show_all_once", "1"), "Show's one-time All, done, under mp4.show_all_once");
	ck(is(d, "mp4.look", "vinyl"), "the Player Look, Vinyl, under mp4.look");
	ck(old_left(d) == 0, "nothing left under muse.");
	ck(is(d, "book./mnt/SDCARD/Audiobooks/Dune", "4:1834.5"), "a book's place kept as it was");
	ck(is(d, "video./mnt/SDCARD/Videos/Trip.mp4", "61.0"), "a video's place kept as it was");
	/* What the shelf does at its start (src/shelfbuild.c): Show set to All
	 * once, on a handheld with no mark. The mark came over, so Show stays
	 * on the player's Music. */
	ck(db_has(d, "mp4.show_all_once"), "the one-time All finds its mark, so Show is not reset to All");

	printf("the start after, and the one after that:\n");
	d = restart(d);
	ck(mp4keys_migrate(d) == 0, "a second start moves nothing");
	d = restart(d);
	ck(mp4keys_migrate(d) == 0, "nor a third");
	ck(is(d, "mp4.mode", "shuffle") && is(d, "mp4.show", "music") && is(d, "mp4.show_all_once", "1") &&
	   is(d, "mp4.look", "vinyl"), "each value as the player left it");
	db_close(d);
	wipe();
}

static void step_back(void)
{
	db *d;

	printf("a step back to 1.0.6 and forward again:\n");
	d = restart(NULL);
	old_settings(d);
	ck(mp4keys_migrate(d) == 4, "1.1.0's first start moved them");
	db_set_str(d, "mp4.show", "videos");
	/* 1.0.6's start: no muse.show_all_once, so it sets Show to All and
	 * writes its mark, under the old names */
	db_set_str(d, "muse.show", "all");
	db_set_str(d, "muse.show_all_once", "1");
	d = restart(d);
	ck(mp4keys_migrate(d) == 0, "forward again: nothing moved over what is there");
	ck(is(d, "mp4.show", "videos"), "the player's Show, Videos, kept over 1.0.6's All");
	ck(is(d, "mp4.show_all_once", "1"), "the mark kept");
	ck(old_left(d) == 0, "the old ones gone");
	db_close(d);
	wipe();
}

static void fresh(void)
{
	db *d;

	printf("a new handheld, and no database:\n");
	d = restart(NULL);
	ck(mp4keys_migrate(d) == 0, "nothing to move");
	ck(!db_has(d, "mp4.mode") && !db_has(d, "mp4.show") && !db_has(d, "mp4.look"),
	   "nothing made under mp4.");
	ck(mp4keys_migrate(NULL) == 0, "no database: nothing, and no crash");
	db_close(d);
	wipe();
}

static void many(void)
{
	char k[32], v[32];
	db *d;
	int i, ok = 1;

	printf("more than one pass's worth:\n");
	d = restart(NULL);
	for (i = 0; i < 70; i++) {
		snprintf(k, sizeof k, "muse.k%02d", i);
		snprintf(v, sizeof v, "%d", i);
		db_set_str(d, k, v);
	}
	ck(mp4keys_migrate(d) == 70, "all 70 moved");
	for (i = 0; i < 70; i++) {
		snprintf(k, sizeof k, "mp4.k%02d", i);
		snprintf(v, sizeof v, "%d", i);
		ok &= is(d, k, v);
	}
	ck(ok, "each with its value");
	ck(old_left(d) == 0, "none left");
	db_close(d);
	wipe();
}

/* A shipped default under either name would be seeded by the open, before
 * the move, and win over the player's own value as "the new one there" */
static void defaults(void)
{
	const db_default *t;
	size_t n, i;
	int s, clean = 1;

	printf("the shipped defaults:\n");
	for (s = DB_DEVICE; s <= DB_LIBRARY; s++) {
		t = db_defaults((db_scope)s, &n);
		for (i = 0; t && i < n; i++)
			if (!strncmp(t[i].key, "muse.", 5) || !strncmp(t[i].key, MP4KEYS_NEW, strlen(MP4KEYS_NEW)))
				clean = 0;
	}
	ck(clean, "none under muse. or mp4.");
}

/* MP4's shelf tag, MUSE until 1.1.1 (src/mp4keys.h, mp4keys_tag_migrate):
 * the settings keyed by it and a card's .last */
static void tag(void)
{
	char last[sizeof dir + 16], buf[128];
	db *d;
	FILE *f;
	size_t n;

	printf("the shelf's tag, MUSE to MP4:\n");
	d = restart(NULL);
	db_set_str(d, "sort.MUSE", "artist");
	db_set_str(d, "view.MUSE", "grid");
	db_set_str(d, "favfirst.MUSE", "1");
	db_set_str(d, "pak.MUSE.Song.mp3", "x");
	db_set_str(d, "fav.MUSE\tAlbum/Song.mp3", "1");
	db_set_str(d, "view.MP4", "list");          /* the new one there already */
	db_set_str(d, "screens.MUSE", "old");
	db_set_str(d, "sort.MUSEUM", "name");        /* another shelf's, like it */
	db_set_str(d, "core.PS1.MUSE", "pcsx");      /* MUSE not the second part */
	db_set_str(d, "museum.x", "1");
	ck(mp4keys_tag_migrate(d) == 5, "five moved (sort, favfirst, pak, fav, screens)");
	ck(is(d, "sort.MP4", "artist") && is(d, "favfirst.MP4", "1") && is(d, "pak.MP4.Song.mp3", "x") &&
	   is(d, "fav.MP4\tAlbum/Song.mp3", "1") && is(d, "screens.MP4", "old"), "each with its value");
	ck(is(d, "view.MP4", "list") && !db_has(d, "view.MUSE"), "an MP4 one there stays, the old one goes");
	ck(is(d, "sort.MUSEUM", "name") && is(d, "core.PS1.MUSE", "pcsx") && is(d, "museum.x", "1"),
	   "keys only like it left alone");
	ck(!db_has(d, "sort.MUSE") && !db_has(d, "fav.MUSE\tAlbum/Song.mp3"), "none left under MUSE");
	ck(mp4keys_tag_migrate(d) == 0, "a second start: nothing");
	ck(mp4keys_tag_migrate(NULL) == 0, "no database: nothing, and no crash");
	db_close(d);
	wipe();

	snprintf(last, sizeof last, "%s/.last", dir);
	f = fopen(last, "w");
	fputs("MUSE\nAlbum/Song.mp3\n\n", f);
	fclose(f);
	ck(mp4keys_last_migrate(last), "a .last on MUSE written again");
	f = fopen(last, "r");
	n = fread(buf, 1, sizeof buf - 1, f);
	fclose(f);
	buf[n] = '\0';
	ck(!strcmp(buf, "MP4\nAlbum/Song.mp3\n\n"), "MP4, the rest as it was");
	ck(!mp4keys_last_migrate(last), "a second start: not again");
	f = fopen(last, "w");
	fputs("MUSEUM\nx\n", f);
	fclose(f);
	ck(!mp4keys_last_migrate(last), "another shelf's .last left alone");
	unlink(last);
	ck(!mp4keys_last_migrate(last), "no .last: nothing");
}

/* What mp4keys_tag_migrate leaves of these rows, asked of the whole table:
 * the keys with the old tag for their second part, the new one there kept.
 * In plain SQL, on a table of its own; now_mp4() is a key's new name or
 * NULL, byte by byte, as a file's name may be no UTF-8 */
static const char WANT[] =
	"ATTACH ':memory:' AS w;"
	"CREATE TABLE w.s AS SELECT key, value FROM settings;"
	"CREATE TEMP TABLE m AS SELECT key AS old, now_mp4(key) AS new FROM w.s"
	" WHERE key GLOB '*.MUSE*' AND now_mp4(key) IS NOT NULL;"
	"DELETE FROM w.s WHERE key IN (SELECT old FROM temp.m WHERE new IN (SELECT key FROM w.s));"
	"UPDATE w.s SET key=(SELECT new FROM temp.m WHERE old=key) WHERE key IN (SELECT old FROM temp.m);";

static void now_mp4(sqlite3_context *c, int n, sqlite3_value **v)
{
	const char *key = (const char *)sqlite3_value_text(v[0]), *dot = key ? strchr(key, '.') : NULL;
	char to[128];

	(void)n;
	if (!dot || strlen(key) >= 96 || strncmp(dot, ".MUSE", 5) || (dot[5] && dot[5] != '.' && dot[5] != '\t')) return;
	snprintf(to, sizeof to, "%.*sMP4%s", (int)(dot + 1 - key), key, dot + 5);
	sqlite3_result_text(c, to, -1, SQLITE_TRANSIENT);
}

static int count_sql(sqlite3 *h, const char *sql)
{
	sqlite3_stmt *st = NULL;
	int n = -1;

	if (sqlite3_prepare_v2(h, sql, -1, &st, NULL) == SQLITE_OK && sqlite3_step(st) == SQLITE_ROW)
		n = sqlite3_column_int(st, 0);
	else printf("       %s\n", sqlite3_errmsg(h));
	sqlite3_finalize(st);
	return n;
}

/* The move against WANT, row for row, and the pages it looked at */
static long tag_as_before(db *d, int moves, const char *what)
{
	sqlite3 *h = NULL;
	long looks;
	int left;

	ck(sqlite3_open(DEV, &h) == SQLITE_OK &&
	   sqlite3_create_function(h, "now_mp4", 1, SQLITE_UTF8, NULL, now_mp4, NULL, NULL) == SQLITE_OK &&
	   sqlite3_exec(h, WANT, NULL, NULL, NULL) == SQLITE_OK, "the rows wanted");
	looks = db_looks(d);
	ck(mp4keys_tag_migrate(d) == moves, "as many moved");
	looks = db_looks(d) - looks;
	left = count_sql(h, "SELECT (SELECT count(*) FROM (SELECT key,value FROM w.s EXCEPT SELECT key,value FROM main.settings))"
	                    " + (SELECT count(*) FROM (SELECT key,value FROM main.settings EXCEPT SELECT key,value FROM w.s));");
	ck(left == 0, what);
	sqlite3_close(h);
	return looks;
}

static void history(db *d)
{
	char k[128];
	int i;

	for (i = 0; i < 20000; i++) {
		snprintf(k, sizeof k, "sess.%d.%d.SFC\tA game with a name of its own, %d (USA).zip", 1700001000 + i, i * 7, i % 300);
		db_set_str(d, k, "300\tquit");
	}
}

/* Pages: the history's index alone is some 500, and what a handheld's
 * settings have for first parts is a few steps each */
#define FEW 200

/* Every start asks both databases for the old tag, and a card's holds its
 * whole history: the answer does not come from reading that */
static void tag_long(void)
{
	static const char *const some[] = {
		"sort.MUSE", "fav.MUSE\tAlbum/Song.mp3", "fav.MUSE\tCaf\xe9/\xff.mp3", "pak.MUSE.a.b.MUSE.mp3",
		".MUSE", ".MUSE.x", "a-b.MUSE", "a.MUSE", "a", "a!", "zz.MUSE", "zz", "\x7f.MUSE", "\xe9t\xe9.MUSE",
		"\xb4.MUSE", "x\xb4\xb4.MUSE", "\xc3.MUSE", "sess/.MUSE",
		/* only like it */
		"MUSE", "MUSE.sort", "x..MUSE", "sort.MUSEUM", "sort.MUS", "sort.muse", "sort.MUSF", "core.PS1.MUSE",
		"sort.xMUSE", "sess.1.2.MUSE\tSong.mp3",
		"pak.MUSE.a name of ninety-six bytes and more is left where it is, as it was before, whatever it holds.mp3",
	};
	char k[128];
	db *d;
	long looks;
	int i;

	printf("the shelf's tag, in a card's long history:\n");
	d = restart(NULL);
	db_begin(d);
	history(d);
	for (i = 0; i < 40; i++) {
		snprintf(k, sizeof k, "fav.MUSE\tMore than a pass/%02d.mp3", i);
		db_set_str(d, k, "1");
	}
	for (i = 0; i < (int)(sizeof some / sizeof some[0]); i++) db_set_str(d, some[i], i % 2 ? "one" : "two");
	db_set_str(d, "a.MP4", "the player's");
	db_commit(d);
	d = restart(d);
	tag_as_before(d, 40 + 14, "the same rows as when every key was read");
	ck(is(d, "a.MP4", "the player's") && !db_has(d, "a.MUSE"), "the MP4 one kept among them");
	d = restart(d);
	tag_as_before(d, 0, "a second start changes nothing");
	db_close(d);
	wipe();

	/* The families a card has, and a history: what finding nothing costs */
	d = restart(NULL);
	db_begin(d);
	history(d);
	db_set_str(d, "fav.SFC\tOne.zip", "1");
	db_set_str(d, "turbo.SFC", "1");
	db_set_str(d, "sort.MP4", "artist");
	db_commit(d);
	d = restart(d);
	looks = tag_as_before(d, 0, "none there: nothing changes");
	ck(looks > 0 && looks < FEW, "and the history is not read to say so");
	if (looks >= FEW) printf("       %ld pages\n", looks);
	db_close(d);
	wipe();
	d = restart(NULL);
	tag_as_before(d, 0, "a new database: nothing, and nothing made");
	db_close(d);
	wipe();
}

int main(void)
{
	if (!mkdtemp(dir)) { perror("mkdtemp"); return 1; }
	snprintf(DEV, sizeof DEV, "%s/device.db", dir);
	upgrade();
	step_back();
	fresh();
	many();
	defaults();
	tag();
	tag_long();
	rmdir(dir);
	printf("mp4keys: %d of %d checks pass\n", checks - fails, checks);
	return fails ? 1 : 0;
}
