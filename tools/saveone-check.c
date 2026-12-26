/* SPDX-License-Identifier: GPL-3.0-only */
/* One save is one thing (src/saveone.h), on scratch folders: which files are
 * one save, two handhelds' versions told apart, one of them taken with the
 * program ended before each rename, and what a save that is no whole one
 * looks like.
 *
 * src/saveone.c and src/syncconfl.c are built with rename and unlink as this
 * file's (mk/checks/check-saveone.mk), and src/safemove.h's move with a step
 * before it (tools/saveone-step.h), which end the program before the one that
 * is asked for. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../src/saveone.h"

#undef rename
#undef unlink
extern int rename(const char *, const char *);
extern int unlink(const char *);
int step_rename(const char *a, const char *b);
int step_unlink(const char *a);

#define ENDED 77
static int end_at = -1, step;

void before_step(void)
{
	if (step++ == end_at) _exit(ENDED);
}

int step_rename(const char *a, const char *b)
{
	before_step();
	return rename(a, b);
}

int step_unlink(const char *a)
{
	before_step();
	return unlink(a);
}

static int bad, seen;
#define CHECK(c, ...) do { seen++; if (!(c)) { bad++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); putchar('\n'); } } while (0)

static char top[200], root[300];
static int nroot;

static void fresh(void)
{
	snprintf(root, sizeof root, "%s/%d", top, nroot++);
	mkdir(root, 0755);
}

static void put_n(const char *rel, const void *b, size_t n, long t)
{
	char p[1200], *s;
	struct timeval tv[2] = { { t, 0 }, { t, 0 } };
	FILE *f;

	snprintf(p, sizeof p, "%s/%s", root, rel);
	for (s = p + strlen(root) + 1; (s = strchr(s, '/')); *s++ = '/') { *s = '\0'; mkdir(p, 0755); }
	if (!(f = fopen(p, "wb")) || fwrite(b, 1, n, f) != n || fclose(f)) { perror(p); exit(2); }
	utimes(p, tv);
}
static void put(const char *rel, const char *text, long t) { put_n(rel, text, strlen(text), t); }

/* The first word of a file, "" when it is not there */
static const char *word(const char *rel)
{
	static char b[64];
	char p[1200];
	FILE *f;

	b[0] = '\0';
	snprintf(p, sizeof p, "%s/%s", root, rel);
	if ((f = fopen(p, "rb"))) { if (fscanf(f, "%63s", b) != 1) b[0] = '\0'; fclose(f); }
	return b;
}

/* How many files under `sub` begin with `w` ("" any) */
static int count(const char *sub, const char *w)
{
	char p[1200], rel[1100];
	struct dirent *e;
	struct stat st;
	int n = 0;
	DIR *d;

	snprintf(p, sizeof p, "%s/%s", root, sub);
	if (!(d = opendir(p))) return 0;
	while ((e = readdir(d))) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		if (snprintf(rel, sizeof rel, "%s/%s", sub, e->d_name) >= (int)sizeof rel ||
		    snprintf(p, sizeof p, "%s/%s", root, rel) >= (int)sizeof p) {
			fprintf(stderr, "saveone-check: a path does not fit: %s/%s\n", sub, e->d_name);
			exit(2);
		}
		if (stat(p, &st)) continue;
		if (S_ISDIR(st.st_mode)) n += count(rel, w);
		else if (!*w || !strcmp(word(rel), w)) n++;
	}
	closedir(d);
	return n;
}

#define A "AAAAAAA"
#define B "BBBBBBB"
#define C "CCCCCCC"
#define X(won) ".sync-conflict-20261225-120000-" won
#define D "SAVEDATA/ULUS10041DATA00/"

/* Two handhelds' saves of one PSP game: PARAM.SFO went A's way, the data and
 * a second file B's. A copy beside each */
static void psp_mixed(void)
{
	fresh();
	put(D "PARAM.SFO", "a.sfo", 1000);
	put(D "PARAM" X(A) ".SFO", "b.sfo", 900);
	put(D "DATA.BIN", "b.data", 1100);
	put(D "DATA" X(B) ".BIN", "a.data", 1001);
	put(D "SECOND", "b.second", 1101);
	put(D "SECOND" X(B), "a.second", 1002);
	put(D "ICON0.PNG", "icon", 500);
	put("SAVEDATA/ULUS10041DATA01/DATA.BIN", "other.data", 700);
	put("SAVEDATA/ULUS10041DATA01/DATA" X(B) ".BIN", "other.copy", 600);
}

/* The save is `v`'s ('a' or 'b') in every file */
static bool all_of(char v)
{
	char w[3][16];
	int i;
	static const char *const F[] = { D "PARAM.SFO", D "DATA.BIN", D "SECOND" };
	static const char *const E[] = { "sfo", "data", "second" };

	for (i = 0; i < 3; i++) {
		snprintf(w[i], sizeof w[i], "%c.%s", v, E[i]);
		if (strcmp(word(F[i]), w[i])) return false;
	}
	return true;
}

static void names(void)
{
	static const struct { const char *core, *rel, *name; } R[] = {
		{ "PSP", "SAVEDATA/ULUS10041DATA00/PARAM.SFO", "ULUS10041DATA00" },
		{ "PSP", "SAVEDATA/ULUS10041DATA00/PARAM" X(A) ".SFO", "ULUS10041DATA00" },
		{ "PSP", "SAVEDATA/PARAM.SFO", NULL }, { "PSP", "GAME/X/EBOOT.PBP", NULL },
		{ "PSP", "SAVEDATA/A/B/DATA.BIN", NULL }, { "PSP", "SAVEDATA/../DATA.BIN", NULL },
		{ "PSP", "SAVEDATA/A/.hidden", NULL }, { "PSP", "SAVEDATA/A/x.zyperos-new", NULL },
		{ "PSP", "SAVEDATA/A/two\nlines", NULL }, { "PSP", "SAVEDATA/A/a\ttab", NULL },
		{ "fbneo", "sf2.nv", "sf2" }, { "fbneo", "sf2ce" X(B) ".fs", "sf2ce" }, { "fbneo", "sf2.txt", NULL },
		{ "fbneo", "sub/sf2.nv", NULL }, { "mame2003-plus", "hi/pacman.hi", "pacman" },
		{ "mame2003-plus", "nvram/pacman.hi", NULL }, { "mame2003-plus", "pacman.nv", NULL },
		{ "reicast", "ikaruga.zip.nvmem", "ikaruga.zip" }, { "reicast", "vmu_save_A1.bin", NULL },
		{ "openbor", "Saves/Beats of Rage.sav", "Beats of Rage" }, { "gba", "x.srm", NULL },
	};
	size_t i;
	saveone s;

	for (i = 0; i < sizeof R / sizeof R[0]; i++) {
		bool ok = saveone_of(R[i].core, R[i].rel, &s);

		CHECK(ok == !!R[i].name && (!ok || !strcmp(s.name, R[i].name)), "%s: %s is %s", R[i].core, R[i].rel,
		      ok ? s.name : "no save's");
	}
}

/* Reads the save again and takes `v`, with the program ended before step `at`
 * (-1: never). True when it was ended */
static bool take(const saveone *s, char v, int at)
{
	pid_t pid = fork();
	int st;

	if (!pid) {
		saveone_files f;
		int k;

		if (!saveone_read(root, s, NULL, 0, &f) || !f.known) _exit(3);
		k = strcmp(f.side[0], v == 'a' ? A : B) ? 1 : 0;
		/* counted from here: ending an earlier one took steps too */
		step = 0;
		end_at = at;
		_exit(saveone_take(root, s, &f, k) ? 0 : 4);
	}
	waitpid(pid, &st, 0);
	CHECK(WIFEXITED(st) && (WEXITSTATUS(st) == 0 || WEXITSTATUS(st) == ENDED), "taking %c, end %d: status %x", v, at, st);
	return WIFEXITED(st) && WEXITSTATUS(st) == ENDED;
}

static void versions(void)
{
	saveone s;
	saveone_files f;
	char p[1200];
	int i, at, mixed = 0, ends = 0;
	const char *v;

	saveone_of("PSP", D "DATA.BIN", &s);
	psp_mixed();
	CHECK(!all_of('a') && !all_of('b'), "the start of it: both versions there");
	CHECK(saveone_read(root, &s, NULL, 0, &f) && f.known && f.n == 4 && f.copies == 3, "two versions: %d files, %d copies, %s",
	      f.n, f.copies, f.known ? "known" : "not known");
	for (i = 0; i < f.n; i++) {
		int a = strcmp(f.side[0], A) ? 1 : 0;

		CHECK(!f.f[i].copy[0] || (word(saveone_in(&f, i, a))[0] == 'a' && word(saveone_in(&f, i, !a))[0] == 'b'),
		      "%s: each in its own version", f.f[i].rel);
	}
	/* Each version taken, the program ended before each step of it */
	for (v = "ab"; *v; v++) {
		char other[3][16];

		snprintf(other[0], 16, "%c.sfo", *v == 'a' ? 'b' : 'a');
		snprintf(other[1], 16, "%c.data", *v == 'a' ? 'b' : 'a');
		snprintf(other[2], 16, "%c.second", *v == 'a' ? 'b' : 'a');
		for (at = 0;; at++) {
			bool ended;

			psp_mixed();
			ended = take(&s, *v, at);
			if (ended && !all_of('a') && !all_of('b')) mixed++;
			ends += ended;
			CHECK(saveone_end(root), "%c, end %d: ended at the next start", *v, at);
			CHECK(all_of(*v), "%c, end %d: whole after it (%s)", *v, at, word(D "PARAM.SFO"));
			for (i = 0; i < 3; i++)
				CHECK(count(".stversions", other[i]) == 1, "%c, end %d: %s in the older copies", *v, at,
				      other[i]);
			CHECK(!strcmp(word(D "ICON0.PNG"), "icon") && count("SAVEDATA/ULUS10041DATA01", "") == 2,
			      "%c, end %d: the picture and the other save as they were", *v, at);
			snprintf(p, sizeof p, "%s/.one-save.zyperos-new", root);
			CHECK(access(p, F_OK), "%c, end %d: no note left", *v, at);
			CHECK(saveone_read(root, &s, NULL, 0, &f) && !f.copies, "%c, end %d: no question left", *v, at);
			if (!ended) break;
		}
	}
	/* Some of those ends were between two files, or nothing was held here */
	CHECK(ends >= 10 && mixed >= 4, "end %d times, %d of them between two files", ends, mixed);
}

/* A note without its last line: nothing had moved */
static void note(void)
{
	static const char N[] = "zyperos-one-save\t1\tPSP\t20261225-120000\n" D "DATA.BIN\t" D "DATA" X(B) ".BIN\nend\n";
	static const char OUT[] = "zyperos-one-save\t1\tPSP\t20261225-120000\n../x.bin\t../y.bin\nend\n";
	size_t l;

	for (l = 0; l < sizeof N - 1; l++) {
		psp_mixed();
		put_n(".one-save.zyperos-new", N, l, 1);
		CHECK(saveone_end(root) && !strcmp(word(D "DATA.BIN"), "b.data") && !count(".stversions", ""),
		      "a note of %zu bytes of %zu moves nothing", l, sizeof N - 1);
	}
	psp_mixed();
	put(".one-save.zyperos-new", N, 1);
	CHECK(saveone_end(root) && !strcmp(word(D "DATA.BIN"), "a.data"), "a whole one does");
	psp_mixed();
	put("../x.bin", "out", 1);
	put("../y.bin", "out", 1);
	put(".one-save.zyperos-new", OUT, 1);
	CHECK(!saveone_end(root) && !strcmp(word("../y.bin"), "out"), "a path out of the folder is not touched");
}

/* What is not known is not moved */
static void not_known(void)
{
	const syncconfl_session by3[] = { { B, 890, 20 }, { C, 995, 20 } }, by2[] = { { B, 890, 20 }, { A, 995, 20 } };
	saveone s;
	saveone_files f;

	saveone_of("PSP", D "DATA.BIN", &s);
	psp_mixed();
	CHECK(saveone_read(root, &s, by2, 2, &f) && f.known, "the two that played it");
	CHECK(saveone_read(root, &s, by3, 2, &f) && !f.known && !saveone_take(root, &s, &f, 0), "a copy made by a third");
	put(D "THIRD.BIN", "c", 1);
	put(D "THIRD" X(C) ".BIN", "?", 1);
	CHECK(saveone_read(root, &s, NULL, 0, &f) && !f.known, "a third one's change won");
	psp_mixed();
	put(D "DATA.sync-conflict-20261224-110000-" B ".BIN", "older", 800);
	CHECK(saveone_read(root, &s, NULL, 0, &f) && !f.known, "two copies of one file");
	psp_mixed();
	put(D "FOURTH" X(A) ".BIN", "b.fourth", 800);
	CHECK(saveone_read(root, &s, NULL, 0, &f) && !f.known, "a copy with no file under its name");
	psp_mixed();
	put(D "FIFTH.BIN", "x", 1);
	put(D "FIFTH.sync-conflict-2026.BIN", "y", 1);
	CHECK(saveone_read(root, &s, NULL, 0, &f) && !f.known, "a copy that does not say whose change won");
	/* Changed between the question and its answer */
	psp_mixed();
	CHECK(saveone_read(root, &s, NULL, 0, &f) && f.known, "asked");
	put(D "LATE.BIN", "late", 1200);
	CHECK(!saveone_take(root, &s, &f, 0) && !count(".stversions", ""), "changed since: nothing moved");
	fresh();
	CHECK(saveone_read(root, &s, NULL, 0, &f) && !f.n && !f.known, "no such save");
}

/* The other cores' groups */
static void groups(void)
{
	saveone s;
	saveone_files f;

	fresh();
	put("nvram/pacman.nv", "a", 10);
	put("nvram/pacman" X(A) ".nv", "b", 9);
	put("hi/pacman.hi", "b", 10);
	put("hi/pacman" X(B) ".hi", "a", 9);
	put("hi/pacmanjr.hi", "jr", 9);
	put("hi/pacmanjr" X(B) ".hi", "jr2", 9);
	saveone_of("mame2003-plus", "hi/pacman.hi", &s);
	CHECK(saveone_read(root, &s, NULL, 0, &f) && f.known && f.n == 2, "MAME's two folders, one save: %d", f.n);
	CHECK(saveone_take(root, &s, &f, strcmp(f.side[0], B) ? 1 : 0) && !strcmp(word("nvram/pacman.nv"), "b") &&
	      !strcmp(word("hi/pacman.hi"), "b") && count(".stversions", "a") == 2, "taken as one");
	CHECK(count("hi", "") == 3, "the game with a longer name as it was");
	fresh();
	put("sf2.fs", "a", 10);
	put("sf2" X(A) ".fs", "b", 9);
	saveone_of("fbneo", "sf2.fs", &s);
	CHECK(saveone_read(root, &s, NULL, 0, &f) && f.known && saveone_take(root, &s, &f, 1) && !strcmp(word("sf2.fs"), "b") &&
	      count(".stversions", "a") == 1, "one in the folder itself");
}

static size_t le(unsigned char *b, unsigned v, int n) { for (int i = 0; i < n; i++) b[i] = (unsigned char)(v >> 8 * i); return (size_t)n; }

/* A PARAM.SFO that lists `files` */
static size_t sfo(unsigned char *b, const char *const *files, int n)
{
	static const char KEYS[] = "SAVEDATA_FILE_LIST";
	size_t keys = 36, data = keys + 20;
	int i;

	memset(b, 0, 4096);
	memcpy(b, "\0PSF\1\1\0", 8);
	le(b + 8, (unsigned)keys, 4), le(b + 12, (unsigned)data, 4), le(b + 16, 1, 4);
	le(b + 20 + 4, 32 * 99, 4), le(b + 20 + 8, 32 * 99, 4);
	memcpy(b + keys, KEYS, sizeof KEYS);
	for (i = 0; i < n; i++) memcpy(b + data + 32 * i, files[i], strlen(files[i]));
	return data + 32 * 99;
}

static void part(void)
{
	static const char *const ONE[] = { "DATA.BIN" }, *const TWO[] = { "DATA.BIN", "MORE.BIN" };
	unsigned char b[4096];
	saveone s;
	size_t n;

	saveone_of("PSP", D "DATA.BIN", &s);
	fresh();
	CHECK(saveone_whole(root, &s) == SAVEONE_NONE, "none");
	n = sfo(b, ONE, 1);
	put_n(D "PARAM.SFO", b, n, 1000);
	CHECK(saveone_whole(root, &s) == SAVEONE_PART, "its data not there at all");
	put(D "DATA.BIN", "data", 1000);
	CHECK(saveone_whole(root, &s) == SAVEONE_SEEMS, "a whole one");
	put(D "DATA.BIN", "data", 900);
	CHECK(saveone_whole(root, &s) == SAVEONE_PART, "a new list beside an older save's data");
	put(D "DATA.BIN", "", 1001);
	CHECK(saveone_whole(root, &s) == SAVEONE_PART, "its data empty");
	put(D "DATA.BIN", "data", 1001);
	n = sfo(b, TWO, 2);
	put_n(D "PARAM.SFO", b, n, 1000);
	CHECK(saveone_whole(root, &s) == SAVEONE_PART, "a listed file not there");
	put(D "MORE.BIN", "more", 700);
	CHECK(saveone_whole(root, &s) == SAVEONE_SEEMS, "a listed file from an earlier save is as it should be");
	put_n(D "PARAM.SFO", b, 200, 1000);
	CHECK(saveone_whole(root, &s) == SAVEONE_PART, "PARAM.SFO too short");
	put_n(D "PARAM.SFO", "\0PSF\1\1\0\0\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff", 20, 1000);
	CHECK(saveone_whole(root, &s) == SAVEONE_PART, "PARAM.SFO with nothing right in it");
	fresh();
	put("sf2.nv", "nv", 10);
	put("sf2.hi", "", 10);
	saveone_of("fbneo", "sf2.nv", &s);
	CHECK(saveone_whole(root, &s) == SAVEONE_PART, "an arcade game's file empty");
}

int main(void)
{
	snprintf(top, sizeof top, "%s/saveone-XXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
	if (!mkdtemp(top)) { perror(top); return 2; }
	names();
	versions();
	note();
	not_known();
	groups();
	part();
	printf("saveone-check: %d checks, %d failed\n", seen, bad);
	return bad ? 1 : 0;
}
