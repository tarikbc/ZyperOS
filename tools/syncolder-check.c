/* SPDX-License-Identifier: GPL-3.0-only */
/* The older copies this handheld makes itself stay as long as Two Saves says,
 * 30 days (src/syncolder.c, src/syncconfl.c): the save not picked, every
 * other copy, a resume the start refused, the save that a put back took the
 * place of, and a save of many files; each beside versions that were there
 * before, with Syncthing's own thinning out (tools/syncthin.h) run over them
 * at one minute to 29 days. A minute past the 30 days they go. None takes
 * another's name, nor the place of a save that could not be kept, and a copy
 * an earlier ZyperOS made is found and put back as before.
 *
 * "syncolder-check files DIR" makes one such folder and ends, for a run of
 * Syncthing itself over it. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "../src/syncconfl.h"
#include "../src/syncolder.h"
/* syncconfl.c here, so that a save can come while one is put back: right
 * after the save there went to the older copies */
static bool aside_and_come(const char *d, const char *name, const char *to, const char *file);
#define syncolder_aside aside_and_come
#include "../src/syncconfl.c"
#undef syncolder_aside
#include "syncthin.h"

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

/* The older copies with these bytes (NULL: any), at any depth */
static int count_in(const char *d, const char *text)
{
	struct dirent *e;
	struct stat st;
	char p[1200];
	int n = 0;
	DIR *o = opendir(d);

	while (o && (e = readdir(o))) {
		if (e->d_name[0] == '.' || snprintf(p, sizeof p, "%s/%s", d, e->d_name) >= (int)sizeof p || lstat(p, &st)) continue;
		if (S_ISDIR(st.st_mode)) n += count_in(p, text);
		else n += !text || has(d, e->d_name, text);
	}
	if (o) closedir(o);
	return n;
}
static int older(const char *text) { return count_in(vdir, text); }

/* A version that was there before: Syncthing's, or an earlier ZyperOS's,
 * `ago` seconds old */
static void version(const char *file, const char *text, long ago)
{
	char name[SYNCCONFL_NAME];

	syncolder_name(file, time(NULL) - ago, name, sizeof name);
	put(vdir, name, text, 1000);
}

static void in(const char *d)
{
	snprintf(dir, sizeof dir, "%s", d);
	snprintf(vdir, sizeof vdir, "%s/.stversions", dir);
	mkdir(dir, 0755);
	mkdir(vdir, 0755);
}

static void fresh(void)
{
	char d[300];

	snprintf(d, sizeof d, "%s/%d", top, ndir++);
	in(d);
}

/* Every one of `want` once in the older copies, at each of those times */
static void stay(const char *what, const char *const *want)
{
	int i, k;

	for (i = 0; i < SYNCTHIN_TIMES; i++) {
		syncthin(dir, SYNCTHIN_AT[i]);
		for (k = 0; want[k]; k++)
			CHECK(older(want[k]) == 1, "%s: \"%s\" there %ld seconds later: %d", what, want[k], SYNCTHIN_AT[i], older(want[k]));
	}
	syncthin(dir, SYNCFOLDERS_KEEP_S + 60);
	CHECK(!older(NULL), "%s: none past the 30 days: %d", what, older(NULL));
}

static int comes;    /* this many saves come, one after each older copy made */

static bool aside_and_come(const char *d, const char *name, const char *to, const char *file)
{
	char text[32];
	const bool ok = syncolder_aside(d, name, to, file);

	if (ok && comes > 0) {
		snprintf(text, sizeof text, "came %d", comes--);
		put(d, name, text, 2500);
	}
	return ok;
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
	syncthin(dir, 60);
	CHECK(older(NULL) == 2, "ten minutes apart, a minute later: both");
	syncthin(dir, 2 * 3600);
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
}

/* A name of `n` letters with its ending */
static const char *long_name(int n)
{
	static char name[300];

	memset(name, 'n', (size_t)n - 4);
	memcpy(name + n - 4, ".srm", 5);
	return name;
}

/* What the name of 255 a card takes leaves room for */
static void long_names(void)
{
	static const struct { int len; bool two, once; } L[] = {
		{ 223, true, false }, { 224, false, true }, { 239, false, true }, { 240, false, false },
	};
	char copy[300];
	size_t i;

	for (i = 0; i < sizeof L / sizeof L[0]; i++) {
		const char *name = long_name(L[i].len);
		syncconfl_file v[4];
		bool ok;
		int n;

		fresh();
		put(dir, name, "long", 2000);
		version(L[i].len < 240 ? name : "x.srm", "near", 300);
		ok = syncconfl_set_aside(dir, vdir, name);
		n = syncconfl_versions(dir, name, v, 4);
		CHECK(ok == (L[i].two || L[i].once) && older("long") == ok && has(dir, name, "long") == !ok && older("near") == 1,
		      "a name of %d: %s", L[i].len, ok ? "set aside" : "still there");
		CHECK(!ok || n == 2, "a name of %d: found: %d", L[i].len, n);
		syncthin(dir, 2 * 3600);
		CHECK(older("long") == L[i].two, "a name of %d, two hours later: %d", L[i].len, older("long"));
	}
	/* The longest that has a conflict copy has the room */
	fresh();
	put(dir, long_name(216), "mine", 2000);
	version(long_name(216), "near", 300);
	snprintf(copy, sizeof copy, "%.212s.sync-conflict-20261211-143012-PX27F2A.srm", long_name(216));
	put(dir, copy, "theirs", 1900);
	CHECK(syncconfl_resolve(dir, long_name(216), copy) && has(dir, long_name(216), "theirs"), "the longest name with a copy, picked");
	syncthin(dir, 29 * 86400);
	CHECK(older("mine") == 1 && older("near") == 1, "and kept");
}

/* Nothing is replaced, and nothing goes over a save that was not kept */
static void nothing_over(void)
{
	char once[SYNCCONFL_NAME], twice[SYNCCONFL_NAME], p[600];
	time_t now = time(NULL);
	int i, n = 0;

	fresh();
	put(dir, F, "mine", 2000);
	for (i = -1; i < 6; i++) {
		syncolder_name(F, now + i, once, sizeof once);
		syncolder_name(once, now + i, twice, sizeof twice);
		put(vdir, twice, "there before", 1000);
		n++;
	}
	CHECK(syncconfl_set_aside(dir, vdir, F) && older("mine") == 1 && older("there before") == n,
	      "names of those seconds taken: %d of %d still there", older("there before"), n);

	/* No older copies can be made: a file is in their folder's place */
	snprintf(dir, sizeof dir, "%s/%d", top, ndir++);
	mkdir(dir, 0755);
	put(dir, ".stversions", "a file", 1000);
	put(dir, F, "mine", 2000);
	put(dir, C1, "theirs", 1900);
	CHECK(!syncconfl_resolve(dir, F, C1) && has(dir, F, "mine") && has(dir, C1, "theirs"),
	      "nowhere to keep it: both saves as they were");
	CHECK(!syncconfl_resolve(dir, F, F) && has(dir, C1, "theirs"), "nor the copy gone");
	snprintf(p, sizeof p, "%s/none", dir);
	CHECK(!syncolder_aside(p, F, vdir, F), "no such folder");
}

static void names(void)
{
	static const struct { const char *file, *version; bool is; } N[] = {
		{ F, "Moss Knight~20261226-013000.srm", true }, { F, "moss knight~20261226-013000.SRM", true },
		{ F, "Moss Knight~20261226-013000~20261226-013000.srm", true }, { F, "Moss Knight.srm", false },
		{ F, "Moss Knight II~20261226-013000.srm", false }, { F, "Moss Knight~20261226-013000.rtc", false },
		{ F, "Moss Knight~20261226-01300.srm", false }, { F, "Moss Knight~2026122x-013000.srm", false },
		{ F, "Moss Knight~20261226-013000~x0261226-013000.srm", false }, { F, "Moss Knight~20261226-0130001.srm", false },
		{ "SECOND", "SECOND~20261226-013000", true }, { "SECOND", "SECOND~20261226-013000~20261226-013000", true },
	};
	size_t i;

	for (i = 0; i < sizeof N / sizeof N[0]; i++)
		CHECK(syncolder_of(N[i].file, N[i].version) == N[i].is, "%s: %s", N[i].file, N[i].version);
}

/* A save of many files, gathered in one folder */
#define PSP "ULUS10041DATA00"
static void gather(const char *a, const char *b)
{
	char p[700], name[300];
	time_t now = time(NULL);

	snprintf(p, sizeof p, "%s/" PSP " part", vdir);
	mkdir(p, 0755);
	snprintf(p, sizeof p, "%s/" PSP " part/SAVEDATA", vdir);
	mkdir(p, 0755);
	snprintf(p, sizeof p, "%s/" PSP " part/SAVEDATA/" PSP, vdir);
	mkdir(p, 0755);
	syncolder_name("PARAM.SFO", now, name, sizeof name);
	put(p, name, a, 1000);
	syncolder_name("SECOND", now, name, sizeof name);
	put(p, name, b, 1000);
}
static void many_files(void)
{
	static const char *const ALL[] = { "sfo", "data", "sfo 2", "data 2", "near", NULL };
	char p[700], out[700];

	fresh();
	snprintf(p, sizeof p, "%s/SAVEDATA", vdir);
	mkdir(p, 0755);
	snprintf(p, sizeof p, "%s/SAVEDATA/" PSP, vdir);
	mkdir(p, 0755);
	version("SAVEDATA/" PSP "/PARAM.SFO", "near", 300);
	gather("sfo", "data");
	CHECK(syncolder_gathered(vdir, PSP " part", PSP), "a save's folder");
	gather("sfo 2", "data 2");
	CHECK(syncolder_gathered(vdir, PSP " part", PSP) && older(NULL) == 5, "another in that second: %d files", older(NULL));
	CHECK(!syncolder_gathered(vdir, PSP " part", PSP), "none there");
	stay("a save of many files", ALL);
	CHECK(syncolder_folder("v", PSP, "20261226-013000", out, sizeof out) && !strcmp(out, "v/" PSP " 20261226-013000"), "%s", out);
	CHECK(!syncolder_folder("v", PSP, "20261226-013000", out, 20), "no room for it");
}

static void put_back(void)
{
	static const char *const KEPT[] = { "mine", NULL };
	syncconfl_file v[SYNCCONFL_MAX];
	int n, k;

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
	syncthin(dir, 2 * 3600);
	CHECK(older("last good") == 1, "the last good one");
	stay("the save put back over", KEPT);

	/* A newer save comes from another handheld meanwhile: kept as well */
	for (k = 1; k <= 2; k++) {
		fresh();
		put(dir, F, "mine", 2000);
		version(F, "from before", 600);
		n = syncconfl_versions(dir, F, v, SYNCCONFL_MAX);
		comes = k;
		CHECK(n == 1 && syncconfl_put_back(dir, F, v[0].name) && has(dir, F, "from before"), "put back while %d came", k);
		CHECK(older("mine") == 1 && older("came 1") == 1 && older("came 2") == (k == 2) && !comes,
		      "%d came meanwhile, each kept: %d older copies", k, older(NULL));
	}
	/* They do not stop coming: the last one stays, and each is kept */
	fresh();
	put(dir, F, "mine", 2000);
	version(F, "from before", 600);
	n = syncconfl_versions(dir, F, v, SYNCCONFL_MAX);
	comes = 100;
	CHECK(n == 1 && !syncconfl_put_back(dir, F, v[0].name) && older("mine") == 1 && older("from before") == 1 && older("came 100") == 1,
	      "saves that do not stop: not put back, all kept: %d", older(NULL));
	comes = 0;
}

/* The folder for Syncthing itself: all of it by its bytes */
static int files(const char *d)
{
	char p[700];

	in(d);
	put(dir, F, "mine", 2000);
	put(dir, C1, "theirs", 1900);
	version(F, "last good", 600);
	/* What the rule takes, or it did not run: the newer of two */
	version("Rule.srm", "stays", 600);
	version("Rule.srm", "goes", 0);
	put(dir, "Race.zip.auto.state", "race", 2000);
	version("Race.zip.auto.state", "race before", 1200);
	snprintf(p, sizeof p, "%s/SAVEDATA", vdir);
	mkdir(p, 0755);
	snprintf(p, sizeof p, "%s/SAVEDATA/" PSP, vdir);
	mkdir(p, 0755);
	version("SAVEDATA/" PSP "/PARAM.SFO", "sfo before", 300);
	gather("sfo", "data");
	return syncconfl_resolve(dir, F, C1) && syncconfl_set_aside(dir, vdir, "Race.zip.auto.state") &&
	       syncolder_gathered(vdir, PSP " part", PSP) ? 0 : 1;
}

int main(int argc, char **argv)
{
	setenv("TZ", "UTC", 1);
	tzset();
	if (argc == 3 && !strcmp(argv[1], "files")) return files(argv[2]);
	snprintf(top, sizeof top, "%s/syncolder-XXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
	if (!mkdtemp(top)) { perror(top); return 2; }
	rule();
	two_saves();
	set_aside();
	long_names();
	nothing_over();
	names();
	many_files();
	put_back();
	printf("syncolder-check: %d checks, %d failed\n", seen, bad);
	return bad ? 1 : 0;
}
