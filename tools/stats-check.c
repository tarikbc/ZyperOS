/* Play time: does it record what happened, and does it stay off the launch?
 *
 * The second half is the one worth a check. "Launch does no I/O" is a claim
 * about a path nobody watches, and the way it stops being true is one
 * reasonable-looking write at a time - so it is asserted here rather than
 * remembered. The rest is arithmetic that a power cut is allowed to interrupt
 * at any point, which is exactly the sort of thing a test can enumerate and a
 * person cannot.
 *
 * Time is passed in, the way idle_check takes it, so a checkpoint interval and
 * a clock wrap can be driven directly instead of waited for.
 *
 * Links src/stats.c and src/db.c and NOT SDL.
 */
#include "../src/db.h"
#include "../src/stats.h"

#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int fails;
static void ck(int cond, const char *what)
{
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

/* This run's databases: the process id in the name, so two runs at once (two
 * worktrees, or make -j) never share or delete each other's. Set in main. */
static char DEV[64], LIB[64];

static void scrub(void)
{
	const char *base[] = { DEV, LIB };
	const char *suf[] = { "", "-wal", "-shm" };
	char p[160];
	unsigned i, j;
	db_shutdown();
	for (i = 0; i < 2; i++)
		for (j = 0; j < 3; j++) {
			snprintf(p, sizeof p, "%s%s", base[i], suf[j]);
			unlink(p);
		}
	db_init(DEV, LIB, NULL);
}

static bool count_cb(const char *k, const char *v, void *ctx)
{
	(void)k; (void)v; (*(int *)ctx)++; return true;
}
static int rows(void)
{
	int n = 0;
	db_each_prefix(db_lib(), "sess.", count_cb, &n);
	return n;
}

static bool grab(const char *k, const char *v, void *ctx)
{
	(void)k;
	snprintf(ctx, 64, "%s", v);
	return false;                       /* the first is enough */
}
static const char *only_value(void)
{
	static char v[64];
	v[0] = '\0';
	db_each_prefix(db_lib(), "sess.", grab, v);
	return v;
}

/* THE property. A launch that touches storage is the failure this design
 * exists to prevent, and it would be invisible in every other test here. */
static void launch_writes_nothing(void)
{
	printf("a launch writes nothing at all:\n");
	scrub();
	ck(rows() == 0, "the store starts empty");
	stats_begin("NES", "Contra (USA).zip", 1000);
	ck(rows() == 0, "stats_begin wrote no row");
	stats_tick(1100);
	ck(rows() == 0, "and neither did the first tick");
	stats_tick(1000 + STATS_MARK_MS - 1);
	ck(rows() == 0, "nor a tick just before the marker is due");
}

static void a_short_session_leaves_no_marker(void)
{
	printf("backing straight out of a game:\n");
	scrub();
	stats_begin("NES", "Contra (USA).zip", 1000);
	stats_tick(2000);
	ck(rows() == 0, "nothing written during a two-second visit");
	stats_end(NULL, 3000);
	ck(rows() == 1, "but the session itself is still recorded");
	ck(!strcmp(only_value(), "2\tquit"), "two seconds, quit");
}

static void a_long_session_marks_and_checkpoints(void)
{
	printf("a session long enough to be worth recovering:\n");
	scrub();
	stats_begin("GBA", "Sigma Star Saga.zip", 0);
	stats_tick(STATS_MARK_MS);
	ck(rows() == 1, "the marker lands once the session is worth it");
	ck(!strcmp(only_value(), "5\topen"), "and says it is still open");

	stats_tick(STATS_MARK_MS + 1000);
	ck(!strcmp(only_value(), "5\topen"), "a tick before the interval changes nothing");

	stats_tick(STATS_MARK_MS + STATS_CKPT_MS);
	ck(!strcmp(only_value(), "65\topen"), "the checkpoint moves it forward");
	ck(rows() == 1, "and updates the row rather than adding one");

	stats_end("quit", 120000);
	ck(rows() == 1, "the end still updates the same row");
	ck(!strcmp(only_value(), "120\tquit"), "with the final length and reason");
}

static void a_power_cut_is_recovered_at_the_checkpoint(void)
{
	printf("a session the device never saw end:\n");
	scrub();
	stats_begin("SNES", "Super Metroid.zip", 0);
	stats_tick(STATS_MARK_MS);
	stats_tick(STATS_MARK_MS + STATS_CKPT_MS);      /* 65s on the card */
	/* and then the battery goes. No stats_end, ever. */

	db_shutdown();
	db_init(DEV, LIB, NULL);                        /* next boot */
	ck(!strcmp(only_value(), "65\topen"), "it is still marked open");
	stats_recover();
	ck(!strcmp(only_value(), "65\tlost"),
	   "recovery closes it at the last checkpoint, and says it was lost");
	ck(rows() == 1, "without inventing a second row");

	stats_recover();
	ck(!strcmp(only_value(), "65\tlost"), "and running recovery twice is a no-op");
}

/* What stats_recover did when it read every session, written out here: the
 * rows it must leave, for whatever the history holds */
typedef struct { char *text; size_t n, max; } dump;

static void dump_add(dump *o, const char *k, const char *v)
{
	size_t need = strlen(k) + strlen(v) + 3;

	if (o->n + need > o->max && !(o->text = realloc(o->text, o->max = (o->max + need) * 2))) exit(2);
	o->n += (size_t)snprintf(o->text + o->n, o->max - o->n, "%s=%s\n", k, v);
}

static bool as_it_is(const char *k, const char *v, void *ctx)
{
	dump_add(ctx, k, v);
	return true;
}

static bool as_recovered(const char *k, const char *v, void *ctx)
{
	const char *tab = strchr(v, '\t');
	char lost[96];

	if (!tab || strcmp(tab + 1, "open")) return as_it_is(k, v, ctx);
	snprintf(lost, sizeof lost, "%.*s\tlost", (int)(tab - v), v);
	dump_add(ctx, k, lost);
	return true;
}

/* stats_recover against that, row for row; the pages it looked at */
static long recovered_as_before(const char *what)
{
	dump want = { NULL, 0, 0 }, got = { NULL, 0, 0 };
	long looks;

	db_each_prefix(db_lib(), "sess.", as_recovered, &want);
	looks = db_looks(db_lib());
	stats_recover();
	looks = db_looks(db_lib()) - looks;
	db_each_prefix(db_lib(), "sess.", as_it_is, &got);
	ck(want.n == got.n && (!want.n || !strcmp(want.text, got.text)), what);
	free(want.text);
	free(got.text);
	return looks;
}

static void a_long_history_is_not_read_for_it(void)
{
	/* What is open, and what only looks like it */
	static const char *const odd[][2] = {
		{ "sess.12.5.SNES\tBefore the clock was set.zip", "65\topen" },
		{ "sess.1700000900.7.PRT\tStardew Valley.sh",      "0\topen" },
		{ "sess.1700000901.7.GB\topen",                    "9\tquit" },
		{ "sess.1700000902.7.GB\tNo tab.gb",               "open" },
		{ "sess.1700000903.7.GB\tTwo tabs.gb",             "9\tx\topen" },
		{ "sess.1700000904.7.GB\tReopen.gb",               "9\treopen" },
		{ "sess.1700000905.7.GB\tUpper.gb",                "9\tOPEN" },
		{ "sess.1700000906.7.GB\tAfter.gb",                "9\topen " },
		{ "sess.1700000907.7.GB\tEmpty.gb",                "" },
		{ "sess.1700000908.7.GB\tNo seconds.gb",           "\topen" },
		{ "sess.1700000909.7.GBA\tCaf\xe9 \xff.gba",       "31\topen" },
	};
	char k[128], v[32], was[64];
	long looks;
	int i;

	printf("the start after a cut, with a long history:\n");
	scrub();
	db_begin(db_lib());
	for (i = 0; i < 4000; i++) {
		snprintf(k, sizeof k, "sess.%d.%d.SFC\tA game with a name of its own, %d (USA).zip", 1700001000 + i, i * 7, i % 300);
		snprintf(v, sizeof v, "%d\t%s", i, i % 9 ? "quit" : "lost");
		db_set_str(db_lib(), k, v);
	}
	for (i = 0; i < (int)(sizeof odd / sizeof odd[0]); i++) db_set_str(db_lib(), odd[i][0], odd[i][1]);
	db_set_str(db_lib(), "sessions", "5\topen");       /* the prefix's neighbors */
	db_set_str(db_lib(), "sess", "5\topen");
	db_set_str(db_lib(), "sess/x", "5\topen");
	db_commit(db_lib());
	db_shutdown();
	db_init(DEV, LIB, NULL);
	looks = recovered_as_before("the same rows as when every session was read");
	db_get_str(db_lib(), odd[0][0], was, sizeof was, "");
	ck(!strcmp(was, "65\tlost"), "one from before the clock was set is closed too");
	db_get_str(db_lib(), "sess/x", was, sizeof was, "");
	ck(!strcmp(was, "5\topen"), "a key that is no session left alone");
	/* The table alone is some 100 pages; four rows written are a few each */
	ck(looks > 0 && looks < 80, "it did not read the history for them");
	if (looks >= 80) printf("       %ld pages\n", looks);

	looks = recovered_as_before("a start with none open changes nothing");
	ck(looks > 0 && looks < 8, "and looks at a handful of pages");
	if (looks >= 8) printf("       %ld pages\n", looks);

	stats_begin("GBA", "Sigma Star Saga.zip", 0);
	stats_tick(STATS_MARK_MS);
	recovered_as_before("a session cut after it is found as well");

	scrub();
	recovered_as_before("a new card: nothing, and nothing made");
	ck(rows() == 0, "no row");
}

/* A card whose database could not take the index: read as before */
static void no_index_reads_them_all(void)
{
	sqlite3 *h = NULL;

	printf("a card without the index:\n");
	scrub();
	stats_begin("SNES", "Super Metroid.zip", 0);
	stats_tick(STATS_MARK_MS);
	ck(sqlite3_open(LIB, &h) == SQLITE_OK &&
	   sqlite3_exec(h, "DROP INDEX sess_open;", NULL, NULL, NULL) == SQLITE_OK, "the index was there, and is gone");
	sqlite3_close(h);
	stats_recover();
	ck(!strcmp(only_value(), "5\tlost"), "the open session is found all the same");
}

static void the_clock_wrapping_is_not_a_49_day_session(void)
{
	printf("the millisecond clock wrapping:\n");
	scrub();
	/* SDL_GetTicks is 32-bit and wraps after ~49 days of uptime. Signed
	 * arithmetic here would turn a 10-second session into a colossal one. */
	stats_begin("GB", "Link's Awakening.zip", 0xFFFFF000u);
	stats_end("quit", 0xFFFFF000u + 10000u);        /* wraps past zero */
	ck(!strcmp(only_value(), "10\tquit"), "ten seconds, not forty-nine days");
}

static void two_systems_can_hold_the_same_filename(void)
{
	printf("the same file on two shelves is two games:\n");
	scrub();
	stats_begin("GB", "Tetris.zip", 0);   stats_end("quit", 60000);
	stats_begin("GBC", "Tetris.zip", 0);  stats_end("quit", 30000);
	ck(stats_summarize(STATS_ALL, false, time(NULL)) == 2,
	   "two distinct games");
}

static void summarize_folds_and_ranks(void)
{
	const char *tag, *file;
	long secs;
	int launches;

	printf("summarizing:\n");
	scrub();
	/* Contra twice, Metroid once and longer. The two Contra runs start in
	 * the same wall-clock second on purpose - back to back with no sleep is
	 * exactly how the key collision was found. */
	stats_begin("NES", "Contra.zip", 0);       stats_end("quit", 60000);
	stats_begin("NES", "Contra.zip", 1);       stats_end("quit", 120001);
	stats_begin("SNES", "Metroid.zip", 0);     stats_end("quit", 600000);

	ck(stats_summarize(STATS_ALL, false, time(NULL)) == 2, "two games");
	ck(stats_total_seconds() == 60 + 120 + 600, "total is every session");
	ck(stats_total_launches() == 3, "three launches");

	ck(stats_at(0, &tag, &file, &secs, &launches), "the first row reads");
	ck(!strcmp(file, "Metroid.zip"), "most played first");
	ck(secs == 600 && launches == 1, "with its own total and count");

	ck(stats_at(1, &tag, &file, &secs, &launches), "the second row reads");
	ck(!strcmp(file, "Contra.zip") && secs == 180 && launches == 2,
	   "and the two Contra sessions folded into one row");

	ck(!stats_at(2, NULL, NULL, NULL, NULL), "and there is no third");
}

/* A session at a chosen moment in the past.
 *
 * stats_begin reads the clock itself, and correctly so - a launch does no I/O
 * and has nothing to ask - which leaves a window test no way to place a
 * session anywhere but now. So it writes the row it wants to see. This is the
 * only code outside stats.c that knows the key format, and if the two ever
 * disagree, the tests below stop folding anything and say so loudly. */
static void seed(long start, const char *tag, const char *file,
                 long secs, const char *state)
{
	static unsigned uniq;
	char k[STATS_TAG_MAX + STATS_FILE_MAX + 56], v[64];

	snprintf(k, sizeof k, "sess.%ld.%u.%s\t%s", start, ++uniq, tag, file);
	snprintf(v, sizeof v, "%ld\t%s", secs, state);
	db_set_str(db_lib(), k, v);
}

/* The boundaries are asked of stats_window_start rather than computed here,
 * because a check that recomputes them with the same arithmetic proves only
 * that the arithmetic was copied correctly. What is asserted is the PROPERTY:
 * a second before a boundary is outside the window and a second after is
 * inside it. That holds in any timezone, which a hardcoded date would not. */
/* An instant on the local clock, which main sets to a zone with daylight
 * saving time so the edges below are the same wherever the check runs */
static long local_at(int y, int mon, int d, int h, int mi)
{
	struct tm tm = { 0 };

	tm.tm_year = y - 1900; tm.tm_mon = mon - 1; tm.tm_mday = d;
	tm.tm_hour = h; tm.tm_min = mi; tm.tm_isdst = -1;
	return (long)mktime(&tm);
}

/* The same clock time `days` calendar days before, as a person counts them:
 * across a clock change that is not days * 86400 seconds */
static long days_before(long now, int days)
{
	time_t t = (time_t)now;
	struct tm tm = *localtime(&t);

	tm.tm_mday -= days;
	tm.tm_isdst = -1;
	return (long)mktime(&tm);
}

/* When the windows and "ago" are checked: now, and the edges that broke or
 * could. Checked at the real clock alone, the result was the date's: the
 * week assertion below failed on Thursday 2026-10-01, and "3d ago" read "4d
 * ago" just after midnight for three days after the clocks went forward. */
static int instants(long *at)
{
	int n = 0;

	at[n++] = (long)time(NULL);
	at[n++] = local_at(2026, 10, 1, 12, 0);   /* a Thursday; its week began in September */
	at[n++] = local_at(2026, 3, 9, 0, 30);    /* the days after the clocks went forward */
	at[n++] = local_at(2026, 3, 10, 0, 30);
	at[n++] = local_at(2026, 3, 11, 0, 30);
	at[n++] = local_at(2026, 11, 2, 0, 30);   /* the day after they went back */
	at[n++] = local_at(2027, 1, 1, 0, 10);    /* a new year */
	at[n++] = local_at(2027, 3, 1, 0, 5);     /* the day after a February */
	return n;
}

static void windows_at(long now)
{
	int w;

	ck(stats_window_start(STATS_ALL, now) == 0, "all time starts at zero");
	ck(stats_window_start(STATS_TODAY, now) >= stats_window_start(STATS_WEEK, now),
	   "today starts no earlier than this week");
	/* Not "this week starts no earlier than this month": weeks straddle
	 * months and years, so on the first days of a month the week began in
	 * the last one. That assertion failed on Thursday 2026-10-01, whose week
	 * began on Sunday 27 September (now one of the instants). What is always
	 * true is that the week began less than seven days before today: six days
	 * and an hour at most, across a clock change. */
	ck(stats_window_start(STATS_TODAY, now) - stats_window_start(STATS_WEEK, now)
	       < 7L * 24 * 3600,
	   "this week began less than seven days before today");
	ck(stats_window_start(STATS_MONTH, now) >= stats_window_start(STATS_YEAR, now),
	   "this month starts no earlier than this year");
	ck(stats_window_start(STATS_YEAR, now) <= now, "this year has begun");

	for (w = STATS_YEAR; w <= STATS_TODAY; w++) {
		long edge = stats_window_start(w, now);

		scrub();
		seed(edge - 1, "NES", "Before.zip", 100, "quit");
		seed(edge,     "NES", "On.zip",     200, "quit");
		seed(now,      "NES", "After.zip",  300, "quit");
		ck(stats_summarize(w, false, now) == 2,
		   stats_window_name(w));
		ck(stats_total_seconds() == 500,
		   "the session before the boundary is not counted");
		ck(stats_summarize(STATS_ALL, false, now) == 3,
		   "and all time still has all three");
	}
}

static void windows_cut_on_a_boundary(void)
{
	long at[16];
	int i, n = instants(at);

	printf("what each window includes:\n");
	for (i = 0; i < n; i++) windows_at(at[i]);
}

static void folding_by_system(void)
{
	const char *tag, *file;
	long secs, now = (long)time(NULL);
	int launches;

	printf("by system rather than by game:\n");
	scrub();
	seed(now, "NES", "Contra.zip",  600, "quit");
	seed(now, "NES", "Metroid.zip", 300, "quit");
	seed(now, "GB",  "Tetris.zip",  100, "quit");

	ck(stats_summarize(STATS_ALL, true, now) == 2, "three games, two systems");
	ck(stats_at(0, &tag, &file, &secs, &launches), "the first row reads");
	ck(!strcmp(tag, "NES"), "the busiest system first");
	ck(secs == 900 && launches == 2, "both its games folded into it");
	ck(!*file, "and a system row names no file");
	ck(stats_summarize(STATS_ALL, false, now) == 3, "by game it is three again");
}

/* Recents' rows (stats_recent): each game once, by its last start, newest
 * first, at most as many as asked; and the newest kept when there are more
 * games than that, not the first ones read */
static void recent_games(void)
{
	stats_recent_row r[3];
	long now = (long)time(NULL);
	int n;

	printf("the games played last:\n");
	scrub();
	ck(stats_recent(r, 3) == 0, "none played, none");
	seed(now - 5000, "NES", "Contra.zip", 900, "quit");
	seed(now - 4000, "SNES", "Metroid.zip", 60, "quit");
	seed(now - 3000, "GB", "Tetris.zip", 30, "lost");
	seed(now - 2000, "NES", "Contra.zip", 10, "quit");
	seed(now - 1000, "GBA", "Golden Sun.zip", 20, "quit");
	seed(now - 1500, "GBC", "Tetris.zip", 20, "quit");
	n = stats_recent(r, 3);
	ck(n == 3, "three asked, three given");
	ck(n == 3 && !strcmp(r[0].tag, "GBA") && r[0].last == now - 1000, "the newest first");
	ck(n == 3 && !strcmp(r[1].tag, "GBC") && !strcmp(r[1].file, "Tetris.zip"),
	   "a file of the same name on another system is another game");
	ck(n == 3 && !strcmp(r[2].tag, "NES") && r[2].last == now - 2000,
	   "a game played twice is one row, at its last start");
	ck(stats_recent(r, 0) == 0 && stats_recent(NULL, 3) == 0, "nothing asked, nothing given");
	scrub();
}

static void the_extras(void)
{
	long now = (long)time(NULL), longest = 0, last = 0;
	int lost = 0;

	printf("longest, last played and lost:\n");
	scrub();
	seed(now - 200000, "NES", "Contra.zip", 900, "quit");
	seed(now - 100000, "NES", "Contra.zip", 300, "lost");
	seed(now -  50000, "NES", "Contra.zip", 120, "quit");

	ck(stats_summarize(STATS_ALL, false, now) == 1, "one game");
	ck(stats_extra(0, &longest, &last, &lost), "its extras read");
	ck(longest == 900, "the longest single session, not the total");
	ck(last == now - 50000, "last played is the most recent start");
	ck(lost == 1 && stats_total_lost() == 1, "one session never reached exit");

	/* A row still marked open is a session this boot has not recovered. It
	 * counts as lost for the same reason stats_recover will call it that. */
	scrub();
	seed(now, "NES", "Contra.zip", 60, "open");
	ck(stats_summarize(STATS_ALL, false, now) == 1, "an open row still folds");
	ck(stats_total_lost() == 1, "and counts as lost");
}

static void how_long_ago(void)
{
	long at[16];
	char b[16];
	int i, n = instants(at);

	printf("how long ago it reads:\n");
	for (i = 0; i < n; i++) {
		long now = at[i];

		stats_ago(0, now, b, sizeof b);   ck(!strcmp(b, "never"), "never played");
		stats_ago(now, now, b, sizeof b); ck(!strcmp(b, "today"), "today");
		stats_ago(days_before(now, 1), now, b, sizeof b);
		ck(!strcmp(b, "yesterday"), "yesterday");
		stats_ago(days_before(now, 3), now, b, sizeof b);
		ck(!strcmp(b, "3d ago"), "a few days");
		stats_ago(days_before(now, 21), now, b, sizeof b);
		ck(!strcmp(b, "3w ago"), "a few weeks");
	}
}

/* A program of its own (stats.h): the launcher hands the session over with
 * the program and exits, launch.sh's --port-played closes it as the program
 * ends. Its row is "open" from the hand-over, a power cut's marker; the time
 * is the monotonic clock's, passed in here so it can be placed */
static char NOTE[64];

static bool note_there(void)
{
	return access(NOTE, F_OK) == 0;
}

static void a_program_of_its_own(void)
{
	stats_recent_row r[2];
	long now = (long)time(NULL), secs = 0, last = 0;
	FILE *f;

	printf("a program of its own (your PICO-8, OpenBOR, a port):\n");
	scrub();
	unlink(NOTE);
	ck(!stats_handed_back(NOTE, 1000), "nothing handed over, nothing to close");
	ck(stats_hand_over("PICO8", "celeste.p8", NOTE, now, 5000), "handed over");
	ck(note_there(), "the note is in /tmp");
	ck(rows() == 1 && !strcmp(only_value(), "0\topen"),
	   "its row at once, open at 0 s: a power cut over it still leaves the game on Recents");
	ck(stats_recent(r, 2) == 1 && !strcmp(r[0].tag, "PICO8") && !strcmp(r[0].file, "celeste.p8") &&
	   r[0].last == now, "and it is the game played last, from its start");
	ck(stats_handed_back(NOTE, 5000 + 125400), "closed as it ends");
	ck(!note_there(), "the note gone");
	ck(rows() == 1 && !strcmp(only_value(), "125\tquit"), "the same row, 125 s, quit");
	ck(!stats_handed_back(NOTE, 999999), "closed once: a second close finds nothing");
	ck(stats_summarize(STATS_ALL, false, now) == 1 && stats_lookup("PICO8", "celeste.p8", &secs, &last) &&
	   secs == 125 && last == now, "Played and the play time have it");

	printf("  two in one second, a clock gone back, a power cut:\n");
	ck(stats_hand_over("PICO8", "celeste.p8", NOTE, now, 6000), "the same cart again in the same second");
	ck(stats_handed_back(NOTE, 66000), "closed");
	ck(rows() == 2, "two rows, not one written over: the monotonic clock keeps the keys apart");
	ck(stats_summarize(STATS_ALL, false, now) == 1 && stats_lookup("PICO8", "celeste.p8", &secs, NULL) &&
	   secs == 185, "185 s in all");
	scrub();
	ck(stats_hand_over("OPENBOR", "Beats of Rage.pak", NOTE, now, 90000), "OpenBOR handed over");
	ck(stats_handed_back(NOTE, 1000), "closed with a clock that went back");
	ck(!strcmp(only_value(), "0\tquit"), "nothing honest to claim, so 0 s");
	scrub();
	ck(stats_hand_over("PRT", "Stardew Valley.sh", NOTE, now, 1000), "a port handed over");
	db_shutdown();                                  /* the power goes */
	db_init(DEV, LIB, NULL);
	unlink(NOTE);                                   /* /tmp with it */
	stats_recover();
	ck(rows() == 1 && !strcmp(only_value(), "0\tlost"), "the next start calls it lost, on Recents still");

	printf("  notes that are no note:\n");
	scrub();
	ck(!stats_hand_over("PICO8", "a\tb.p8", NOTE, now, 1) && !note_there() && rows() == 0,
	   "a file with a tab: nothing handed over");
	ck(!stats_hand_over("", "x.p8", NOTE, now, 1) && !stats_hand_over("PICO8", "", NOTE, now, 1),
	   "no tag or no file: nothing");
	f = fopen(NOTE, "w");
	if (f) { fputs("garbage\n", f); fclose(f); }
	ck(!stats_handed_back(NOTE, 1) && !note_there() && rows() == 0, "a note cut short: removed, nothing written");
	f = fopen(NOTE, "w");
	if (f) { fprintf(f, "%ld\t5\t5\tPICO8\t\n", now); fclose(f); }
	ck(!stats_handed_back(NOTE, 6000) && rows() == 0, "a note with no file: nothing written");
	f = fopen(NOTE, "w");
	if (f) { fprintf(f, "%ld\t7\t-5000\tPICO8\tceleste.p8\n", now); fclose(f); }
	ck(stats_handed_back(NOTE, 1000) && rows() == 1 && !strcmp(only_value(), "6\tquit"),
	   "a start before the clock's zero (a check's, on a computer just started): the difference");
	scrub();
}

/* stats_recent as it was when it read every session, oldest key first,
 * written out here: the games Recents had to have */
static stats_recent_row was_rows[60];
static int was_n;

static bool was_fold(const char *key, const char *value, void *ctx)
{
	const char *rest = key + strlen("sess."), *dot = strchr(rest, '.'), *tab;
	stats_recent_row row;
	int i, oldest = -1;

	(void)value, (void)ctx;
	if (!dot) return true;
	row.last = strtol(rest, NULL, 10);
	if (!(dot = strchr(dot + 1, '.')) || !(tab = strchr(dot + 1, '\t'))) return true;
	if ((size_t)(tab - dot - 1) >= STATS_TAG_MAX || !tab[1]) return true;
	snprintf(row.tag, sizeof row.tag, "%.*s", (int)(tab - dot - 1), dot + 1);
	snprintf(row.file, sizeof row.file, "%s", tab + 1);
	for (i = 0; i < was_n; i++) {
		if (!strcmp(was_rows[i].tag, row.tag) && !strcmp(was_rows[i].file, row.file)) {
			if (row.last > was_rows[i].last) was_rows[i].last = row.last;
			return true;
		}
		if (oldest < 0 || was_rows[i].last < was_rows[oldest].last) oldest = i;
	}
	if (was_n < 60) i = was_n++;
	else if (row.last > was_rows[oldest].last) i = oldest;
	else return true;
	was_rows[i] = row;
	return true;
}

static int was_order(const void *a, const void *b)
{
	const stats_recent_row *x = a, *y = b;

	if (x->last != y->last) return x->last < y->last ? 1 : -1;
	return strcmp(x->file, y->file);
}

/* stats_recent for `max` against that; the pages it looked at */
static long recent_as_before(int max, const char *what)
{
	stats_recent_row now[60];
	long looks;
	int i, n, want, same;

	was_n = 0;
	db_each_prefix(db_lib(), "sess.", was_fold, NULL);
	qsort(was_rows, (size_t)was_n, sizeof was_rows[0], was_order);
	want = was_n < max ? was_n : max;
	looks = db_looks(db_lib());
	n = stats_recent(now, max);
	looks = db_looks(db_lib()) - looks;
	for (i = 0, same = n == want; same && i < n; i++)
		same = now[i].last == was_rows[i].last && !strcmp(now[i].tag, was_rows[i].tag) &&
		       !strcmp(now[i].file, was_rows[i].file);
	ck(same, what);
	if (!same) printf("       %d games, %d wanted, not the same from place %d on\n", n, want, i);
	return looks;
}

/* Every start builds Recents. It wants the newest, which are the last keys */
static void recents_stop_when_they_have_them(void)
{
	/* A clock never set, before and after it was: the starts have fewer
	 * digits, and their keys stand before, among and after the others */
	static const long unset[] = { 3, 45, 170, 1699, 170005, 86400, 946684805, 999999999 };
	char k[128], f[48];
	long looks, all;
	int i;

	printf("the games played last, in a long history:\n");
	scrub();
	db_begin(db_lib());
	for (i = 0; i < 4000; i++) {
		/* 400 games, the newer sessions of ever fewer of them, so the
		 * 60th is well back */
		snprintf(k, sizeof k, "sess.%d.%d.%s\tA game with a name of its own, %d (USA).zip", 1700001000 + i * 3, i * 7,
		         i % 5 ? "SFC" : "GBA", (i * 31) % (400 - i / 12));
		db_set_str(db_lib(), k, "300\tquit");
	}
	db_commit(db_lib());
	db_shutdown();
	db_init(DEV, LIB, NULL);
	all = recent_as_before(60, "the 60 it had when every session was read");
	looks = recent_as_before(20, "and the first 20 of them");
	ck(looks > 0 && looks < 12 && all < 30, "it stops when it has them");
	if (looks >= 12 || all >= 30) printf("       %ld pages for 20, %ld for 60\n", looks, all);

	printf("  from before the clock was set:\n");
	for (i = 0; i < (int)(sizeof unset / sizeof unset[0]); i++) {
		snprintf(f, sizeof f, "Unset %d.gb", i);
		seed(unset[i], "GB", f, 5, "quit");
		seed(unset[i] + 1, "SFC", "A game with a name of its own, 7 (USA).zip", 5, "quit");
	}
	recent_as_before(60, "none of them pushes a newer one out, or ends the walk");
	recent_as_before(20, "nor among the first 20");
	scrub();
	for (i = 0; i < (int)(sizeof unset / sizeof unset[0]); i++) {
		snprintf(f, sizeof f, "Unset %d.gb", i);
		seed(unset[i], "GB", f, 5, "quit");
	}
	seed(1700000000, "GB", "Set.gb", 5, "quit");
	seed(1000000000, "GB", "First of ten digits.gb", 5, "quit");
	recent_as_before(60, "a card with little else: all of them, by when");
	recent_as_before(3, "and three asked are the three newest");
	recent_as_before(5, "or five");

	printf("  a session cut, one in the same second, a new card:\n");
	stats_begin("GBA", "Sigma Star Saga.zip", 0);
	stats_tick(STATS_MARK_MS);
	recent_as_before(60, "the one still open is on it");
	stats_recover();
	recent_as_before(60, "and once it is called lost");
	scrub();
	for (i = 0; i < 30; i++) {
		snprintf(f, sizeof f, "Same %02d.gb", (i * 7) % 30);
		seed(1700000000, "GB", f, 5, "quit");
	}
	{
		stats_recent_row a[30], b[30];

		ck(stats_recent(a, 30) == 30 && stats_recent(b, 12) == 12 && !strcmp(b[11].file, "Same 11.gb") &&
		   !strcmp(a[11].file, "Same 11.gb"), "in one second: by name, and fewer asked are the first of more");
	}
	scrub();
	recent_as_before(60, "a new card: none");
	db_set_str(db_lib(), "sess.nonsense", "1\tquit");
	db_set_str(db_lib(), "sess.17.x", "1\tquit");
	db_set_str(db_lib(), "sess.1700000000.5.GB\t", "1\tquit");
	recent_as_before(60, "rows that are no session: none");
	scrub();
}

/* When, as Recents and Screenshots say it: the day, and the clock for today
 * and yesterday */
static void when_it_was(void)
{
	long at[16];
	char b[32], want[32];
	int i, n = instants(at);

	printf("when it was played, as Recents says it:\n");
	stats_when(0, at[0], true, b, sizeof b);
	ck(!strcmp(b, "never"), "never");
	for (i = 0; i < n; i++) {
		long now = at[i], then;
		time_t t;
		struct tm tm;

		t = (time_t)now;
		tm = *localtime(&t);
		tm.tm_hour = 9; tm.tm_min = 5; tm.tm_sec = 0; tm.tm_isdst = -1;
		then = (long)mktime(&tm);
		if (then > now) then = now;
		t = (time_t)then;
		tm = *localtime(&t);
		stats_when(then, now, true, b, sizeof b);
		snprintf(want, sizeof want, "today %02d:%02d", tm.tm_hour, tm.tm_min);
		ck(!strcmp(b, want), "today, the clock 24-hour");
		stats_when(then, now, false, b, sizeof b);
		snprintf(want, sizeof want, "today %d:%02d %s", tm.tm_hour % 12 ? tm.tm_hour % 12 : 12, tm.tm_min,
		         tm.tm_hour < 12 ? "AM" : "PM");
		ck(!strcmp(b, want), "today, 12-hour, no leading zero");
		then = days_before(now, 1);
		t = (time_t)then;
		tm = *localtime(&t);
		stats_when(then, now, true, b, sizeof b);
		snprintf(want, sizeof want, "yesterday %02d:%02d", tm.tm_hour, tm.tm_min);
		ck(!strcmp(b, want), "yesterday with its clock");
		stats_when(days_before(now, 3), now, true, b, sizeof b);
		ck(!strcmp(b, "3d ago"), "past yesterday the day alone");
	}
}

static void formatting(void)
{
	char b[16];
	printf("how a duration reads:\n");
	stats_format(0, b, sizeof b);     ck(!strcmp(b, "never"), "nothing played");
	stats_format(45, b, sizeof b);    ck(!strcmp(b, "45s"), "under a minute");
	stats_format(432, b, sizeof b);   ck(!strcmp(b, "7m 12s"), "minutes and seconds");
	stats_format(45296, b, sizeof b); ck(!strcmp(b, "12h 34m"), "hours and minutes");
}

int main(void)
{
	/* A zone with daylight saving time, so the clock-change edges are real
	 * wherever this runs; without the zone's data the C library falls back
	 * to UTC and the edges are ordinary days, which still passes */
	setenv("TZ", "America/New_York", 1);
	tzset();
	snprintf(DEV, sizeof DEV, "/tmp/zyperos-stats-%ld-dev.db", (long)getpid());
	snprintf(LIB, sizeof LIB, "/tmp/zyperos-stats-%ld-lib.db", (long)getpid());
	snprintf(NOTE, sizeof NOTE, "/tmp/zyperos-stats-%ld-note", (long)getpid());
	launch_writes_nothing();
	a_short_session_leaves_no_marker();
	a_long_session_marks_and_checkpoints();
	a_power_cut_is_recovered_at_the_checkpoint();
	a_long_history_is_not_read_for_it();
	no_index_reads_them_all();
	the_clock_wrapping_is_not_a_49_day_session();
	two_systems_can_hold_the_same_filename();
	summarize_folds_and_ranks();
	windows_cut_on_a_boundary();
	folding_by_system();
	the_extras();
	recent_games();
	recents_stop_when_they_have_them();
	a_program_of_its_own();
	formatting();
	how_long_ago();
	when_it_was();
	db_shutdown();
	scrub();
	db_shutdown();
	unlink(NOTE);

	if (fails) { printf("\n%d FAILED\n", fails); return 1; }
	printf("\nok: play time is recorded, and a launch still writes nothing\n");
	return 0;
}
