/* SPDX-License-Identifier: GPL-3.0-only */
/* The older copies this handheld makes itself stay as long as Two Saves says,
 * 30 days (src/syncconfl.c): the save not picked, every other copy, a resume
 * the start refused, and the save that a put back took the place of; each
 * beside versions that were there before, with Syncthing's own thinning out
 * run over them at one minute to 29 days. A minute past the 30 days they go,
 * and a copy an earlier ZyperOS made is found and put back as before. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "../src/syncconfl.h"
#include "../src/syncfolders.h"

static int bad, seen;
#define CHECK(c, ...) do { seen++; if (!(c)) { bad++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); putchar('\n'); } } while (0)

static char top[200], dir[300], vdir[400];
static int ndir;

static void put(const char *d, const char *name, const char *text, time_t t)
{
	char p[1200];
	struct timeval tv[2] = { { t, 0 }, { t, 0 } };
	FILE *f;

	snprintf(p, sizeof p, "%s/%s", d, name);
	if (!(f = fopen(p, "w")) || fputs(text, f) < 0 || fclose(f)) { perror(p); exit(2); }
	utimes(p, tv);
}

static bool has(const char *d, const char *name, const char *text)
{
	char p[1200], b[64] = "";
	FILE *f;

	snprintf(p, sizeof p, "%s/%s", d, name);
	if (!(f = fopen(p, "r"))) return false;
	if (!fgets(b, sizeof b, f)) b[0] = '\0';
	fclose(f);
	return !strcmp(b, text);
}

/* The older copies with these bytes (NULL: any); the last one's name */
static char found[SYNCCONFL_NAME];
static int older(const char *text)
{
	struct dirent *e;
	int n = 0;
	DIR *d = opendir(vdir);

	while (d && (e = readdir(d)))
		if (e->d_name[0] != '.' && (!text || has(vdir, e->d_name, text))) {
			snprintf(found, sizeof found, "%s", e->d_name);
			n++;
		}
	if (d) closedir(d);
	return n;
}

/* A version that was there before: Syncthing's, or an earlier ZyperOS's,
 * `ago` seconds old */
static void version(const char *file, const char *text, long ago)
{
	const char *dot = strrchr(file, '.');
	time_t t = time(NULL) - ago;
	struct tm tm;
	char stamp[32], name[SYNCCONFL_NAME];

	localtime_r(&t, &tm);
	strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tm);
	snprintf(name, sizeof name, "%.*s~%s%s", (int)(dot - file), file, stamp, dot);
	put(vdir, name, text, 1000);
}

static void fresh(void)
{
	snprintf(dir, sizeof dir, "%s/%d", top, ndir++);
	snprintf(vdir, sizeof vdir, "%s/.stversions", dir);
	mkdir(dir, 0755);
	mkdir(vdir, 0755);
}

/* ---- Syncthing's Staggered File Versioning ------------------------------- */

/* Syncthing 2.2.0, lib/versioner: the time is what follows a name's last "~"
 * up to its ending, and the name without it is the file it is a version of
 * (util.go, UntagFilename). Of one file's versions, the oldest first, one
 * past the 30 days goes, then one nearer to the last that stayed than its own
 * age allows: 30 seconds in the first hour, an hour in the first day, a day
 * after that (staggered.go, toRemove). */
typedef struct { char of[SYNCCONFL_NAME], name[SYNCCONFL_NAME]; long long t; } tagged;

static int by_file(const void *a, const void *b)
{
	const tagged *x = a, *y = b;
	int c = strcmp(x->of, y->of);

	return c ? c : (x->t > y->t) - (x->t < y->t);
}

static void thin(long after)
{
	static tagged v[100];
	long long now = (long long)time(NULL) + after, last = 0;
	struct dirent *e;
	int n = 0, i;
	bool have = false;
	DIR *d = opendir(vdir);

	while (d && n < 100 && (e = readdir(d))) {
		const char *m = strrchr(e->d_name, '~');
		struct tm tm = { 0 };

		if (!m || sscanf(m, "~%4d%2d%2d-%2d%2d%2d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min, &tm.tm_sec) != 6)
			continue;
		tm.tm_year -= 1900, tm.tm_mon--;
		snprintf(v[n].of, sizeof v[n].of, "%.*s%s", (int)(m - e->d_name), e->d_name, m + 16);
		snprintf(v[n].name, sizeof v[n].name, "%s", e->d_name);
		v[n++].t = (long long)mktime(&tm);
	}
	if (d) closedir(d);
	qsort(v, (size_t)n, sizeof v[0], by_file);
	for (i = 0; i < n; i++) {
		long long age = now - v[i].t, step = age < 3600 ? 30 : age < 86400 ? 3600 : 86400;
		char p[1200];

		if (!i || strcmp(v[i].of, v[i - 1].of)) have = false;
		if (age <= SYNCFOLDERS_KEEP_S && !(have && v[i].t - last < step)) {
			have = true;
			last = v[i].t;
			continue;
		}
		snprintf(p, sizeof p, "%s/%s", vdir, v[i].name);
		if (unlink(p)) { perror(p); exit(2); }
	}
}

static const long AFTER[] = { 60, 3000, 2 * 3600, 2 * 86400, 29 * 86400 };
#define TIMES (int)(sizeof AFTER / sizeof AFTER[0])

/* Every one of `want` once in the older copies, at each of those times */
static void stay(const char *what, const char *const *want)
{
	int i, k;

	for (i = 0; i < TIMES; i++) {
		thin(AFTER[i]);
		for (k = 0; want[k]; k++)
			CHECK(older(want[k]) == 1, "%s: \"%s\" there %ld seconds later: %d", what, want[k], AFTER[i], older(want[k]));
	}
	thin(SYNCFOLDERS_KEEP_S + 60);
	CHECK(!older(NULL), "%s: none past the 30 days: %d", what, older(NULL));
}

/* ---- the cases ------------------------------------------------------------ */

#define F "Moss Knight.srm"
#define C1 "Moss Knight.sync-conflict-20261211-143012-PX27F2A.srm"
#define C2 "Moss Knight.sync-conflict-20261212-090000-BRK0C11.srm"

static void rule(void)
{
	/* The rule itself, or nothing is held here */
	fresh();
	version(F, "first", 600);
	version(F, "second", 0);
	thin(60);
	CHECK(older(NULL) == 2, "ten minutes apart, a minute later: both");
	thin(2 * 3600);
	CHECK(older("first") == 1 && !older("second"), "two hours later: the older one alone");
}

static void two_saves(void)
{
	static const char *const PICK[] = { "mine", "last good", NULL }, *const THREE[] = { "theirs", "third", "last good", NULL };

	/* The other one picked: this one's save into the older copies, ten
	 * minutes after Syncthing put a version there */
	fresh();
	put(dir, F, "mine", 2000);
	put(dir, C1, "theirs", 1900);
	version(F, "last good", 600);
	CHECK(syncconfl_resolve(dir, F, C1) && has(dir, F, "theirs"), "theirs picked");
	stay("the save not picked", PICK);

	/* Mine kept, two copies of it go at one moment */
	fresh();
	put(dir, F, "mine", 2000);
	put(dir, C1, "theirs", 1900);
	put(dir, C2, "third", 1800);
	version(F, "last good", 5 * 3600);
	CHECK(syncconfl_resolve(dir, F, F) && has(dir, F, "mine"), "mine kept");
	stay("two not picked", THREE);
}

static void set_aside(void)
{
	static const char *const RACE[] = { "race", "race before", NULL };

	fresh();
	put(dir, "Race.zip.auto.state", "race", 2000);
	version("Race.zip.auto.state", "race before", 1200);
	CHECK(syncconfl_set_aside(dir, vdir, "Race.zip.auto.state"), "a refused resume set aside");
	stay("a refused resume", RACE);

	/* The longest name a card takes, as before */
	{
		char name[256];

		fresh();
		memset(name, 'n', sizeof name);
		memcpy(name + 233, ".state", 7);
		put(dir, name, "long", 2000);
		CHECK(syncconfl_set_aside(dir, vdir, name) && older("long") == 1, "a name of 239 letters set aside");
	}
}

static void put_back(void)
{
	static const char *const KEPT[] = { "mine", NULL };
	syncconfl_file v[SYNCCONFL_MAX];
	int n;

	/* What a pick left, found under its game and put back */
	fresh();
	put(dir, F, "mine", 2000);
	put(dir, C1, "theirs", 1900);
	put(dir, "Moss Knight II.srm", "the other game", 1900);
	CHECK(syncconfl_resolve(dir, F, C1), "theirs picked");
	version("Moss Knight II.srm", "the other game's", 60);
	n = syncconfl_versions(dir, F, v, SYNCCONFL_MAX);
	CHECK(n == 1 && has(vdir, v[0].name, "mine"), "found under its own game: %d", n);
	CHECK(n == 1 && syncconfl_put_back(dir, F, v[0].name) && has(dir, F, "mine") && older("theirs") == 1 && !older("mine"),
	      "put back, and the one that was there kept");

	/* One an earlier ZyperOS or Syncthing made */
	fresh();
	put(dir, F, "mine", 2000);
	version(F, "from before", 600);
	n = syncconfl_versions(dir, F, v, SYNCCONFL_MAX);
	CHECK(n == 1 && syncconfl_put_back(dir, F, v[0].name) && has(dir, F, "from before"), "an earlier one put back: %d", n);
	version(F, "last good", 300);
	thin(2 * 3600);
	CHECK(older("last good") == 1, "the last good one");
	stay("the save put back over", KEPT);
}

int main(void)
{
	setenv("TZ", "UTC", 1);
	tzset();
	snprintf(top, sizeof top, "%s/syncolder-XXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
	if (!mkdtemp(top)) { perror(top); return 2; }
	rule();
	two_saves();
	set_aside();
	put_back();
	printf("syncolder-check: %d checks, %d failed\n", seen, bad);
	return bad ? 1 : 0;
}
