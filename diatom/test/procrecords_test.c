/* make check-procrecords: a Java game's records put back by a load
 * (src/procrecords.h), with the power cut before each step that changes the
 * card. After the next start's pr_finish the folder holds the old records or
 * the state's, whole, never some of each. And with the cut inside each rename,
 * so that both names are on one data (a hard link here), as FAT and exFAT can
 * leave them: then nothing may delete or write over either. */
#include <dirent.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

/* The step before which the power goes; the child that puts ends there */
static int g_left = -1;
static void step(void) { if (g_left >= 0 && g_left-- == 0) _exit(9); }
/* The rename that the cut leaves with both names */
static int g_twin = -1;
/* A name that shares its data with another one in its folder that is not a
 * hidden one is deleted or written over: on a card that takes the other's */
static bool g_harm;
static void alone(int at, const char *name)
{
	struct stat st, o;
	struct dirent *e;
	const char *leaf = strrchr(name, '/');
	char up[2048];
	DIR *d;

	if (fstatat(at, name, &st, AT_SYMLINK_NOFOLLOW) || !S_ISREG(st.st_mode) || st.st_nlink < 2) return;
	snprintf(up, sizeof up, "%.*s", leaf ? (int)(leaf - name) : 1, leaf ? name : ".");
	if (!(d = fdopendir(openat(at, up, O_RDONLY | O_DIRECTORY)))) return;
	while ((e = readdir(d)))
		if (e->d_name[0] != '.' && strcmp(e->d_name, leaf ? leaf + 1 : name) &&
		    !fstatat(dirfd(d), e->d_name, &o, 0) && o.st_ino == st.st_ino)
			g_harm = true;
	closedir(d);
}
static int cut_renameat(int da, const char *a, int db, const char *b)
{
	step();
	alone(db, b);
	if (g_twin >= 0 && g_twin-- == 0) {
		unlinkat(db, b, 0);
		_exit(linkat(da, a, db, b, 0) ? 2 : 9);
	}
	return renameat(da, a, db, b);
}
static int cut_unlinkat(int d, const char *a, int f) { step(); alone(d, a); return unlinkat(d, a, f); }
static int cut_unlink(const char *a) { step(); alone(AT_FDCWD, a); return unlink(a); }
static FILE *cut_fopen(const char *a, const char *m) { if (*m == 'w') alone(AT_FDCWD, a); return fopen(a, m); }
#include "../src/procfile.h"
static bool cut_copy(const char *a, const char *b, bool s) { step(); alone(AT_FDCWD, b); return pf_copy(a, b, s); }
#define renameat cut_renameat
#define unlinkat cut_unlinkat
#define unlink   cut_unlink
#define fopen    cut_fopen
#define pf_copy  cut_copy
#include "../src/procrecords.c"
#undef renameat
#undef unlinkat
#undef unlink
#undef fopen
#undef pf_copy

static int failures;
#define CHECK(c, what) do { if (c) printf("  ok   %s\n", what); \
	else { printf("  FAIL %s\n", what); failures++; } } while (0)

static char top[] = "/tmp/procrecords-XXXXXX", work[300], dir[300], note[300];

static void put(const char *d, const char *name, const char *text)
{
	char  p[700];
	FILE *f;

	snprintf(p, sizeof p, "%s/%s", d, name);
	if (!(f = fopen(p, "w"))) exit(2);
	fputs(text, f);
	fclose(f);
}

static int files(const char *d)
{
	struct dirent *e;
	DIR *x = opendir(d);
	int  n = 0;

	if (!x) return 0;
	while ((e = readdir(x))) n += e->d_name[0] != '.';
	closedir(x);
	return n;
}

static bool is(const char *name, const char *text)
{
	char  p[700], s[64] = "";
	FILE *f;

	snprintf(p, sizeof p, "%s/%s", dir, name);
	if (!(f = fopen(p, "r"))) return false;
	if (!fgets(s, sizeof s, f)) s[0] = '\0';
	fclose(f);
	return !strcmp(s, text);
}

/* The card's: an index, what it lists, and one the state has not */
static void old_ones(void)
{
	struct dirent *e;
	DIR *d;

	pf_folder_new(dir);
	put(dir, "a.rms", "new index");
	put(dir, "a.1", "new one");
	put(dir, "a.2", "new two");
	unlink(note);
	/* and what the row before kept aside beside the note */
	if (!(d = opendir(top))) return;
	while ((e = readdir(d)))
		if (strstr(e->d_name, LEFTOVER_KEPT)) unlinkat(dirfd(d), e->d_name, 0);
	closedir(d);
}
static bool olds(void) { return files(dir) == 3 && is("a.rms", "new index") && is("a.1", "new one") && is("a.2", "new two"); }
static bool states(void) { return files(dir) == 3 && is("a.rms", "old index") && is("a.1", "old one") && is("b.1", "old b"); }

int main(void)
{
	bool ok = true, some_old = false, some_new = false;
	int  n, st;

	if (!mkdtemp(top)) return 1;
	snprintf(work, sizeof work, "%s/work", top);
	snprintf(dir, sizeof dir, "%s/rms", top);
	snprintf(note, sizeof note, "%s/key.records", top);
	pf_folder_new(work);
	put(work, "pages-1.img", "no record");
	put(work, PF_RECORD_PREFIX "a.rms", "old index");
	put(work, PF_RECORD_PREFIX "a.1", "old one");
	put(work, PF_RECORD_PREFIX "b.1", "old b");

	CHECK(pr_finish(note), "nothing was cut off: nothing to do");
	old_ones();
	CHECK(pr_put(work, dir, note) && states() && access(note, F_OK) != 0, "the state's records in their places, and no other");
	pf_folder_drop(dir);
	CHECK(pr_put(work, dir, note) && states(), "a game with no folder yet gets one");

	for (n = 0; n < 60; n++) {
		pid_t p;

		old_ones();
		fflush(stdout);
		if (!(p = fork())) {
			g_left = n;
			_exit(pr_put(work, dir, note) ? 0 : 1);
		}
		waitpid(p, &st, 0);
		if (!WIFEXITED(st) || (WEXITSTATUS(st) != 9 && WEXITSTATUS(st) != 0)) ok = false;
		if (!pr_finish(note) || access(note, F_OK) == 0) ok = false;
		/* The new ones no note speaks for go at the next load */
		drop_new(dir);
		if (olds()) some_old = true;
		else if (states()) some_new = true;
		else { ok = false; printf("  cut before step %d: records of both\n", n); }
		if (WEXITSTATUS(st) == 0) break;
	}
	printf("  (%d steps)\n", n);
	CHECK(ok && n > 5 && n < 60, "cut before any step, finished at the next start: the card's or the state's, whole");
	CHECK(some_old && some_new, "and both were seen");

	/* Cut inside each rename, then loaded again, and cut inside each of the
	 * renames of the start after it */
	for (ok = true, n = 0; ok && n < 60; n++) {
		int k = -1, done = 0;

		for (; ok && k < 20; k++) {
			pid_t p;

			old_ones();
			fflush(stdout);
			if (!(p = fork())) { g_twin = n; _exit(pr_put(work, dir, note) ? (g_harm ? 8 : 0) : 1); }
			waitpid(p, &st, 0);
			done = WIFEXITED(st) && WEXITSTATUS(st) == 0;
			if (!done && !(WIFEXITED(st) && WEXITSTATUS(st) == 9)) ok = false;
			if (k >= 0) {
				if (!(p = fork())) { g_twin = k; _exit(pr_finish(note) ? (g_harm ? 8 : 0) : 1); }
				waitpid(p, &st, 0);
				if (!WIFEXITED(st) || (WEXITSTATUS(st) != 9 && WEXITSTATUS(st) != 0)) ok = false;
			}
			g_harm = false;
			if (!pr_finish(note) || access(note, F_OK) == 0 || !(states() || olds())) ok = false;
			if (!pr_put(work, dir, note) || !states() || g_harm) ok = false;
			if (!ok) printf("  both names left by rename %d, then %d: %s\n", n, k, g_harm ? "one was deleted" : "not whole");
			if (done || (k >= 0 && WEXITSTATUS(st) == 0)) break;
		}
		if (done) break;
	}
	CHECK(ok && n > 3 && n < 60, "both names left on one data by any rename: neither is deleted, and all is whole");

	/* A card check after such a cut: the data under the new name, the record
	 * empty; and the same of the note */
	{
		char t[400];

		old_ones();
		put(dir, "a.1" RECSUM_NEW, "old one");
		put(dir, "b.1" RECSUM_NEW, "old b");
		note_write(note, work, dir);
		put(dir, "a.rms", "old index");
		put(dir, "a.1", "");
		CHECK(pr_finish(note) && states(), "a card check emptied a record: its data comes back from the new name");
		old_ones();
		put(dir, "a.rms" RECSUM_NEW, "old index");
		put(dir, "a.1" RECSUM_NEW, "old one");
		put(dir, "b.1" RECSUM_NEW, "old b");
		note_write(note, work, dir);
		snprintf(t, sizeof t, "%s.tmp", note);
		rename(note, t);
		put(top, strrchr(note, '/') + 1, "");
		CHECK(pr_finish(note) && states() && access(note, F_OK) != 0, "and the note's from its own");
		/* The same with the data already aside, under its hidden name */
		old_ones();
		put(dir, "a.rms", "old index");
		put(dir, "a.1", "old one");
		put(dir, "b.1" RECSUM_NEW, "old b");
		note_write(note, work, dir);
		snprintf(t, sizeof t, "%s/.%s" LEFTOVER_KEPT, top, strrchr(note, '/') + 1);
		rename(note, t);
		put(top, strrchr(note, '/') + 1, "");
		put(dir, ".a.1" LEFTOVER_KEPT, "old one");
		put(dir, "a.1", "");
		CHECK(pr_finish(note) && states() && access(note, F_OK) != 0, "and both from where they were kept aside");
		/* Kept long ago: not for a record that is empty by right */
		old_ones();
		put(dir, "a.1", "");
		put(dir, ".a.1" LEFTOVER_KEPT, "long ago");
		CHECK(pr_put(work, dir, note) && states(), "an old kept file is not given to a record that was empty");
		/* nor where the new name has the data */
		old_ones();
		put(dir, "a.1" RECSUM_NEW, "old one");
		put(dir, "b.1" RECSUM_NEW, "old b");
		note_write(note, work, dir);
		put(dir, "a.rms", "old index");
		put(dir, "a.1", "");
		put(dir, ".a.1" LEFTOVER_KEPT, "long ago");
		CHECK(pr_finish(note) && states(), "nor to one whose data is under the new name");
	}

	/* The finishing cut too, at each of its steps */
	for (ok = true, n = 0; n < 60; n++) {
		pid_t p;

		old_ones();
		put(dir, "a.rms" RECSUM_NEW, "old index");
		put(dir, "a.1" RECSUM_NEW, "old one");
		put(dir, "b.1" RECSUM_NEW, "old b");
		note_write(note, work, dir);
		fflush(stdout);
		if (!(p = fork())) { g_left = n; _exit(pr_finish(note) ? 0 : 1); }
		waitpid(p, &st, 0);
		if (!pr_finish(note) || !states()) ok = false;
		if (WIFEXITED(st) && WEXITSTATUS(st) == 0) break;
	}
	CHECK(ok && n > 3, "the finishing cut off as well, and finished");

	/* Cut off, then played in a ZyperOS that does not know the note: a file
	 * written, a file made, or a file of the state's deleted */
	for (ok = true, n = 0; n < 60; n++) {
		int k, done = 0;

		for (k = 0; k < 3; k++) {
			char  p1[700];
			bool  noted;
			pid_t p;

			old_ones();
			fflush(stdout);
			if (!(p = fork())) { g_left = n; _exit(pr_put(work, dir, note) ? 0 : 1); }
			waitpid(p, &st, 0);
			done = WIFEXITED(st) && WEXITSTATUS(st) == 0;
			noted = access(note, F_OK) == 0;
			if (k == 0) put(dir, "a.1", "played on");
			if (k == 1) put(dir, "c.1", "played on");
			if (k == 2) {
				snprintf(p1, sizeof p1, "%s/a.1", dir);
				unlink(p1);
				snprintf(p1, sizeof p1, "%s/a.1" RECSUM_NEW, dir);
				unlink(p1);
			}
			if (!pr_finish(note) || access(note, F_OK) == 0) ok = false;
			if (k == 0 && !is("a.1", "played on")) ok = false;
			if (k == 1 && !is("c.1", "played on")) ok = false;
			snprintf(p1, sizeof p1, "%s/a.1", dir);
			if (k == 2 && access(p1, F_OK) == 0) ok = false;
			snprintf(p1, sizeof p1, "%s/a.rms" RECSUM_NEW, dir);
			if (noted && access(p1, F_OK) == 0) ok = false;
			if (!ok) { printf("  cut before step %d, change %d: the state's went over what was played\n", n, k); break; }
		}
		if (!ok || done) break;
	}
	CHECK(ok && n > 5 && n < 60, "cut before any step, then played without the note: what was played stays");
	unlink(note);

	/* The game deleted after the cut: nothing to finish, and no other game's
	 * load waits for it */
	old_ones();
	note_write(note, work, dir);
	pf_folder_drop(dir);
	CHECK(pr_finish(note) && access(note, F_OK) != 0, "the game's folder gone after the cut: the load is given up");
	/* A record that cannot be read: nothing is known, so nothing is done */
	if (geteuid()) {
		char p1[700];

		old_ones();
		put(dir, "a.rms" RECSUM_NEW, "old index");
		put(dir, "a.1" RECSUM_NEW, "old one");
		put(dir, "b.1" RECSUM_NEW, "old b");
		note_write(note, work, dir);
		snprintf(p1, sizeof p1, "%s/a.2", dir);
		chmod(p1, 0);
		CHECK(!pr_finish(note) && access(note, F_OK) == 0 && is("a.1", "new one"), "a record that cannot be read: the note stays");
		chmod(p1, 0644);
		CHECK(pr_finish(note) && states(), "and the next start finishes the load");
	}

	/* A state of a game that had no record yet */
	{
		char none[300];

		snprintf(none, sizeof none, "%s/none", top);
		pf_folder_new(none);
		pf_folder_drop(dir);
		CHECK(pr_put(none, dir, note) && access(note, F_OK) != 0, "a state with no records, and no folder: loaded");
		old_ones();
		CHECK(pr_put(none, dir, note) && files(dir) == 0, "and with records there, none is left");
		pf_folder_drop(none);
	}

	/* Two games cut off, a record of the first cannot be read: only its own
	 * load waits */
	if (geteuid()) {
		char key[300], dir2[300], note2[400], p[400], t[500];
		FILE *f;

		snprintf(key, sizeof key, "%s/key", top);
		snprintf(dir2, sizeof dir2, "%s/rms2", top);
		CHECK(pr_note(key, dir, p, sizeof p) && pr_note(key, dir2, note2, sizeof note2) && strcmp(p, note2),
		      "each game has a note of its own");
		old_ones();
		note_write(p, work, dir);
		pf_folder_new(dir2);
		put(dir2, "a.1", "new one");
		note_write(note2, work, dir2);
		snprintf(t, sizeof t, "%s.tmp", note2);
		if ((f = fopen(t, "w"))) fclose(f);
		snprintf(t, sizeof t, "%s/a.1", dir);
		chmod(t, 0);
		CHECK(pr_finish_all(key) == 1 && access(p, F_OK) == 0 && access(note2, F_OK) != 0,
		      "a game whose record cannot be read keeps its note, the other's load is finished");
		CHECK(pr_put(work, dir2, note2), "and the other game loads");
		CHECK(!pr_put(work, dir, p), "the first does not");
		chmod(t, 0644);
		CHECK(pr_finish_all(key) == 0 && access(p, F_OK) != 0, "until it can be read");
		snprintf(t, sizeof t, "%s.tmp", note2);
		unlink(t);
		pf_folder_drop(dir2);
	}

	/* A card that takes no new file */
	old_ones();
	if (geteuid()) {
		chmod(dir, 0555);
		CHECK(!pr_put(work, dir, note) && access(note, F_OK) != 0, "a folder that takes nothing: refused");
		chmod(dir, 0755);
		CHECK(olds(), "and the card's as they were");
	}
	pf_folder_drop(work);
	pf_folder_drop(dir);
	unlink(note);
	rmdir(top);
	if (failures) { printf("\n%d procrecords check(s) failed\n", failures); return 1; }
	printf("ok: a Java game's records are put back whole or not at all\n");
	return 0;
}
