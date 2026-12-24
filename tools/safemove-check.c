/* SPDX-License-Identifier: GPL-3.0-only */
/* src/safemove.h: what it writes out, in what order, and what it answers when
 * the card refuses one of them. The writes are recorded in place of fsync(2),
 * each with whether the rename had happened by then. And src/leftover.h: a
 * leftover that may be its file's own data is never removed. */
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

static int recorded_fsync(int fd);
#define SAFEMOVE_FSYNC(fd) recorded_fsync(fd)
static int checked_no_replace(int from_dir, const char *from, int to_dir, const char *to);
#define SAFEMOVE_NO_REPLACE checked_no_replace
#include "../src/leftover.h"

static struct { ino_t ino; bool moved, held; } g_log[16];
static int g_n, g_fail, g_bad;
static const char *g_from;   /* the old name: gone once renamed */
static bool g_off;           /* the leftovers' moves are not recorded */
static bool g_no_flag;       /* a file system that does not know the flag */

static int checked_no_replace(int from_dir, const char *from, int to_dir, const char *to)
{
	if (g_no_flag) {
		errno = EINVAL;
		return -1;
	}
	return safemove_no_replace(from_dir, from, to_dir, to);
}

static ino_t g_old;          /* the file a rename replaces */

static bool held(ino_t ino)
{
	struct stat st;
	int fd;

	for (fd = 3; fd < 64; fd++)
		if (!fstat(fd, &st) && st.st_ino == ino) return true;
	return false;
}

static int recorded_fsync(int fd)
{
	struct stat st;

	if (g_off) return 0;
	if (g_n >= 16 || fstat(fd, &st)) abort();
	g_log[g_n].ino = st.st_ino;
	g_log[g_n].moved = g_from && access(g_from, F_OK) != 0;
	g_log[g_n].held = g_old && held(g_old);
	if (++g_n == g_fail) {
		errno = EIO;
		return -1;
	}
	return 0;
}

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "safemove-check:%d: %s\n", __LINE__, #x); g_bad++; } } while (0)

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (!f || fputs(text, f) < 0 || fclose(f)) abort();
}

static bool holds(const char *path, const char *text)
{
	char b[64] = "";
	FILE *f = fopen(path, "r");

	if (!f) return false;
	if (!fgets(b, sizeof b, f)) b[0] = '\0';
	fclose(f);
	return !strcmp(b, text);
}

static ino_t ino(const char *path)
{
	struct stat st;

	if (lstat(path, &st)) abort();
	return st.st_ino;
}

static void start(const char *from, int fail)
{
	g_n = 0;
	g_fail = fail;
	g_from = from;
	errno = 0;
}

/* `copy` with `name`'s bytes, size and time: what a cut in a rename leaves on
 * FAT, two names on one data */
static void twin(const char *name, const char *copy, const char *data)
{
	struct stat st;

	put(name, data);
	put(copy, data);
	CHECK(!stat(name, &st));
	struct timespec t[2] = { { st.st_mtime, 0 }, { st.st_mtime, 0 } };
	CHECK(!utimensat(AT_FDCWD, name, t, 0) && !utimensat(AT_FDCWD, copy, t, 0));
}

static bool gone(const char *path) { return access(path, F_OK) != 0; }

static int folder(const char *path)
{
	int fd = open(path, O_RDONLY | O_DIRECTORY);

	if (fd < 0) abort();
	return fd;
}

/* The nth twin of `name`, left as name.part, spared */
static void spared(int dir, const char *path, const char *part, const char *name, int times)
{
	char leaf[NAME_MAX + 8];
	int i;

	snprintf(leaf, sizeof leaf, "%s.part", name);
	for (i = 0; i < times; i++) {
		twin(path, part, "game");
		CHECK(leftover_spare_at(dir, leaf, dir, name) == 1 && gone(part));
	}
}

static void fill(const char *name, int to)
{
	char p[NAME_MAX + 8];
	int i;

	for (i = 1; i <= to; i++) {
		snprintf(p, sizeof p, i > 1 ? "%s%d" : "%s", name, i);
		put(p, "k");
	}
}

/* Kept names past nine, for a long name, and taken apart */
static void many(void)
{
	char name[260], path[270], part[280], kept[300], owner[NAME_MAX + 1];
	int m;

	CHECK(!mkdir("m", 0755));
	m = folder("m");

	spared(m, "m/g", "m/g.part", "g", 10);
	CHECK(holds("m/.g.zyperos-kept9", "game") && holds("m/.g.zyperos-kept10", "game"));
	CHECK(leftover_kept_of(".g.zyperos-kept10", owner, sizeof owner) && !strcmp(owner, "g"));
	spared(m, "m/g", "m/g.part", "g", 90);
	CHECK(holds("m/.g.zyperos-kept100", "game"));
	/* The lowest free one is taken */
	CHECK(!unlink("m/.g.zyperos-kept5"));
	spared(m, "m/g", "m/g.part", "g", 1);
	CHECK(holds("m/.g.zyperos-kept5", "game") && gone("m/.g.zyperos-kept101"));

	/* What is a kept name */
	CHECK(leftover_kept_of(".g.zyperos-kept9999", owner, sizeof owner));
	CHECK(!leftover_kept_of(".g.zyperos-kept1", owner, sizeof owner));
	CHECK(!leftover_kept_of(".g.zyperos-kept0", owner, sizeof owner));
	CHECK(!leftover_kept_of(".g.zyperos-kept010", owner, sizeof owner));
	CHECK(!leftover_kept_of(".g.zyperos-kept10000", owner, sizeof owner));
	CHECK(!leftover_kept_of(".g.zyperos-kept2x", owner, sizeof owner));

	/* Data past the first numbers goes back to its emptied file */
	put("m/q", "");
	put("m/.q.zyperos-kept15", "data");
	CHECK(leftover_return_at(m, "q") == 1 && holds("m/q", "data") && gone("m/.q.zyperos-kept15"));

	/* A name too long for the suffix takes the numbered form */
	memset(name, 'n', 244);
	name[244] = 0;
	snprintf(path, sizeof path, "m/%s", name);
	snprintf(part, sizeof part, "m/%s.part", name);
	spared(m, path, part, name, 1);
	CHECK(holds("m/.1.zyperos-kept", "game") && holds(path, "game"));
	CHECK(leftover_apart_at(m, name) == 1 && gone(path) && holds("m/.2.zyperos-kept", "game"));
	/* One that fits with one digit and not with two */
	memset(name, 'o', 240);
	name[240] = 0;
	snprintf(path, sizeof path, "m/%s", name);
	snprintf(part, sizeof part, "m/%s.part", name);
	spared(m, path, part, name, 10);
	snprintf(kept, sizeof kept, "m/.%s.zyperos-kept9", name);
	CHECK(holds(kept, "game") && holds("m/.3.zyperos-kept", "game"));

	/* The last number, then none */
	CHECK(!mkdir("m/all", 0755));
	int all = folder("m/all");
	fill("m/all/.z.zyperos-kept", 9998);
	spared(all, "m/all/z", "m/all/z.part", "z", 1);
	CHECK(holds("m/all/.z.zyperos-kept9999", "game"));
	twin("m/all/z", "m/all/z.part", "game");
	CHECK(leftover_spare_at(all, "z.part", all, "z") == -1 && errno == EEXIST && holds("m/all/z.part", "game"));
	close(all);

	/* A pair, one spared, the name taken apart before it is replaced: the
	 * data stays under both kept names */
	spared(m, "m/p", "m/p.part", "p", 1);
	CHECK(leftover_apart_at(m, "p") == 1 && gone("m/p"));
	CHECK(holds("m/.p.zyperos-kept", "game") && holds("m/.p.zyperos-kept2", "game"));
	put("m/p", "newer save");
	CHECK(leftover_apart_at(m, "p") == 0 && holds("m/p", "newer save"));
	CHECK(leftover_apart_at(m, "none") == 0);
	/* A leftover that shares with a kept name of its own is not removed */
	twin("m/w.part", "m/.w.part.zyperos-kept", "part");
	CHECK(!leftover_drop_at(m, "w.part", m, "w") && gone("m/w.part") && holds("m/.w.part.zyperos-kept2", "part"));
	close(m);
}

/* A leftover is removed only when it cannot be its file's own data */
static void leftovers(void)
{
	int s, deep, b, top, g;

	CHECK(!mkdir("s", 0755));
	s = folder("s");

	/* A plain leftover: another size, another time, no file, or empty */
	put("s/g", "whole"); put("s/g.part", "wh");
	CHECK(!leftover_drop_at(s, "g.part", s, "g") && gone("s/g.part") && holds("s/g", "whole"));
	put("s/g.part", "other");
	struct timespec old[2] = { { 1000, 0 }, { 1000, 0 } };
	CHECK(!utimensat(AT_FDCWD, "s/g.part", old, 0));
	CHECK(!leftover_drop_at(s, "g.part", s, "g") && gone("s/g.part"));
	put("s/h.part", "new");
	CHECK(!leftover_drop_at(s, "h.part", s, "h") && gone("s/h.part"));
	twin("s/e", "s/e.part", "");
	CHECK(!leftover_drop_at(s, "e.part", s, "e") && gone("s/e.part") && gone("s/.e.zyperos-kept"));
	CHECK(!leftover_drop_at(s, "none.part", s, "g"));

	/* Asking moves nothing */
	twin("s/q", "s/q.new", "data");
	{
		int fd = open("s", O_RDONLY | O_DIRECTORY);

		CHECK(leftover_twin_at(fd, "q.new", fd, "q") == 1 && holds("s/q.new", "data") && holds("s/q", "data"));
		CHECK(!leftover_twin_at(fd, "none", fd, "q") && !leftover_twin_at(fd, "g", fd, "q"));
		/* Whether they share their data: two names on one, written
		 * again; two files with other bytes */
		CHECK(!unlink("s/q.new") && !link("s/q", "s/q.new"));
		put("s/q", "data\n");
		CHECK(leftover_shares_at(fd, "q.new", "q") == 1 && leftover_shares_at(fd, "q", "q.new") == 1);
		CHECK(!unlink("s/q.new"));
		put("s/q.new", "data");
		put("s/q", "date");
		CHECK(leftover_shares_at(fd, "q.new", "q") == 0);
		/* Where blocks cannot be asked: the bytes from the start */
		{
			int a = openat(fd, "q.new", O_RDONLY), b = openat(fd, "q", O_RDONLY);

			CHECK(leftover_same_start(a, b, 3) == 1 && leftover_same_start(a, b, 4) == 0);
			close(a);
			close(b);
		}
		put("s/q", "");
		CHECK(leftover_shares_at(fd, "q.new", "q") == 1);   /* emptied by a card check */
		CHECK(leftover_shares_at(fd, "q", "q.new") == 0);   /* no bytes to free */
		CHECK(leftover_shares_at(fd, "none", "q") == 0 && leftover_shares_at(fd, "q.new", "none") == 0);
		close(fd);
	}

	/* The twin is not removed: it goes where no sweep looks */
	twin("s/t", "s/t.part", "game");
	CHECK(!leftover_drop_at(s, "t.part", s, "t") && gone("s/t.part"));
	CHECK(holds("s/.t.zyperos-kept", "game") && holds("s/t", "game"));
	/* A second one, the first still there */
	twin("s/t", "s/t.part", "game");
	CHECK(!leftover_drop_at(s, "t.part", s, "t") && holds("s/.t.zyperos-kept2", "game"));

	/* A card check gives a twin's data to one of the two names and empties
	 * the other: the leftover may be the one that has it */
	put("s/r", "");
	put("s/r.part", "game");
	CHECK(!leftover_drop_at(s, "r.part", s, "r") && holds("s/.r.zyperos-kept", "game"));
	/* After a Repair the name takes its data back; one that has bytes, or is
	 * gone, leaves the kept file where it is */
	CHECK(leftover_return_at(s, "r") == 1 && holds("s/r", "game") && gone("s/.r.zyperos-kept"));
	CHECK(!mkdir("s/deep", 0755));
	deep = folder("s/deep");
	put("s/deep/d", "");
	put("s/deep/.d.zyperos-kept2", "data");
	CHECK(leftover_return_at(deep, "d") == 1 && holds("s/deep/d", "data") && gone("s/deep/.d.zyperos-kept2"));
	put("s/.gone.zyperos-kept", "data");
	CHECK(!leftover_return_at(s, "gone") && holds("s/.gone.zyperos-kept", "data") && gone("s/gone"));
	CHECK(!leftover_return_at(s, "t") && holds("s/t", "game") && holds("s/.t.zyperos-kept", "game"));

	/* Before a rename onto a name, only its twin is moved, across folders
	 * too: a file of its own stays */
	CHECK(!mkdir("s/b", 0755));
	b = folder("s/b");
	twin("s/x", "s/b/x", "cover");
	CHECK(leftover_spare_at(b, "x", s, "x") == 1 && gone("s/b/x") && holds("s/.x.zyperos-kept", "cover"));
	put("s/b/x", "older-one");
	CHECK(leftover_spare_at(b, "x", s, "x") == 0 && holds("s/b/x", "older-one"));
	CHECK(leftover_spare_at(b, "none", s, "x") == 0);

	/* Before a folder is deleted, its kept files leave it for one hidden
	 * folder at the top of the card; an empty one has nothing to keep */
	CHECK(!mkdir("t", 0755) && !mkdir("t/g", 0755) && !mkdir("t/g/in", 0755));
	top = folder("t");
	g = folder("t/g");
	put("t/g/.a.zyperos-kept", "one");
	put("t/g/in/.b.zyperos-kept3", "two!");
	put("t/g/in/.c.zyperos-kept", "");
	put("t/g/in/c", "plain");
	CHECK(leftover_lift_at(top, g) == 0);
	CHECK(gone("t/g/.a.zyperos-kept") && gone("t/g/in/.b.zyperos-kept3") && gone("t/g/in/.c.zyperos-kept"));
	CHECK(holds("t/g/in/c", "plain"));
	CHECK((holds("t/.zyperos-twins/.1.zyperos-kept", "one") && holds("t/.zyperos-twins/.2.zyperos-kept", "two!")) ||
	      (holds("t/.zyperos-twins/.2.zyperos-kept", "one") && holds("t/.zyperos-twins/.1.zyperos-kept", "two!")));
	put("t/g/.a.zyperos-kept", "three");
	CHECK(leftover_lift_at(top, g) == 0 && holds("t/.zyperos-twins/.3.zyperos-kept", "three"));
	/* A kept folder leaves whole */
	CHECK(!mkdir("t/g/.Pack 2.zyperos-kept", 0755));
	put("t/g/.Pack 2.zyperos-kept/disc", "data");
	CHECK(leftover_lift_at(top, g) == 0 && gone("t/g/.Pack 2.zyperos-kept"));
	CHECK(holds("t/.zyperos-twins/.4.zyperos-kept/disc", "data"));
	close(top);
	close(g);
	/* No place to move to: the folder keeps it, and the delete must stop */
	CHECK(!mkdir("u", 0755) && !mkdir("u/g", 0755));
	put("u/.zyperos-twins", "a file");
	put("u/g/.a.zyperos-kept", "one");
	top = folder("u");
	g = folder("u/g");
	CHECK(leftover_lift_at(top, g) == -1 && holds("u/g/.a.zyperos-kept", "one"));
	close(top);
	close(g);
	close(b);
	close(deep);
	close(s);
}

int main(void)
{
	char dir[] = "/tmp/safemove-check.XXXXXX";
	ino_t x, a, b;
	int i, df, dt;

	if (!mkdtemp(dir) || chdir(dir) || mkdir("a", 0755) || mkdir("b", 0755)) abort();
	a = ino("a");
	b = ino("b");

	/* Two folders: the file, the rename, the file again, the new folder,
	 * the old one */
	put("a/x", "data");
	x = ino("a/x");
	start("a/x", 0);
	CHECK(safe_rename("a/x", "b/y") == SAFEMOVE_DONE);
	CHECK(holds("b/y", "data") && access("a/x", F_OK) != 0);
	CHECK(g_n == 4);
	CHECK(g_log[0].ino == x && !g_log[0].moved);
	CHECK(g_log[1].ino == x && g_log[1].moved);
	CHECK(g_log[2].ino == b && g_log[2].moved);
	CHECK(g_log[3].ino == a && g_log[3].moved);

	/* One folder: written once, after the file */
	put("a/x", "data");
	x = ino("a/x");
	start("a/x", 0);
	CHECK(safe_rename("a/x", "a/z") == SAFEMOVE_DONE);
	CHECK(g_n == 3 && g_log[1].ino == x && g_log[2].ino == a && g_log[2].moved);

	/* The card refuses one: before the rename nothing moves; after it the
	 * answer says so, and nothing more is written */
	for (i = 1; i <= 4; i++) {
		unlink("b/y");
		put("a/x", "data");
		start("a/x", i);
		CHECK(safe_rename("a/x", "b/y") == (i == 1 ? SAFEMOVE_NOT : SAFEMOVE_UNSYNCED));
		CHECK(errno == EIO);
		CHECK(g_n == i);
		CHECK(holds(i == 1 ? "a/x" : "b/y", "data"));
		unlink("a/x");
	}

	/* Over a file that is there: held open until the last folder is
	 * written, so its place on the card is not given back before the new
	 * name is there, and closed after. The same where a flush fails */
	put("b/y", "old");
	g_old = ino("b/y");
	put("a/x", "new");
	start("a/x", 0);
	CHECK(safe_rename("a/x", "b/y") == SAFEMOVE_DONE && holds("b/y", "new") && g_n == 4);
	CHECK(g_log[1].held && g_log[2].held && g_log[3].held && !held(g_old));
	put("b/y", "old");
	g_old = ino("b/y");
	put("a/x", "new");
	start("a/x", 3);
	CHECK(safe_rename("a/x", "b/y") == SAFEMOVE_UNSYNCED && g_log[2].held && !held(g_old));
	/* A rename that fails closes it too (a folder has the name) */
	CHECK(!mkdir("b/z", 0755));
	g_old = ino("b/z");
	put("a/x", "new");
	start("a/x", 0);
	CHECK(safe_rename("a/x", "b/z") == SAFEMOVE_NOT && !held(g_old));
	g_old = 0;
	/* No descriptor left to hold it with: not renamed. Two folders and the
	 * new file take the three there are */
	{
		struct rlimit all, few;
		int next = dup(0), r, err;

		close(next);
		CHECK(!getrlimit(RLIMIT_NOFILE, &all));
		few = all;
		few.rlim_cur = (rlim_t)next + 3;
		put("b/y", "old");
		put("a/x", "new");
		start("a/x", 0);
		CHECK(!setrlimit(RLIMIT_NOFILE, &few));
		r = safe_rename("a/x", "b/y");
		err = errno;
		CHECK(!setrlimit(RLIMIT_NOFILE, &all));
		CHECK(r == SAFEMOVE_NOT && err == EMFILE && holds("b/y", "old") && holds("a/x", "new"));
		unlink("a/x");
	}

	/* A folder moves the same way */
	CHECK(!mkdir("a/d", 0755));
	put("a/d/f", "data");
	x = ino("a/d");
	start("a/d", 0);
	CHECK(safe_rename("a/d", "b/d") == SAFEMOVE_DONE && holds("b/d/f", "data"));
	CHECK(g_n == 4 && g_log[0].ino == x && g_log[1].ino == x && g_log[1].moved);

	/* A link has no bytes of its own, and its target is not opened */
	CHECK(!symlink("/nowhere", "a/l"));
	start("a/l", 0);
	CHECK(safe_rename("a/l", "b/l") == SAFEMOVE_DONE);
	CHECK(g_n == 2 && g_log[0].ino == b && g_log[1].ino == a);

	/* A name that must be free: what has it stays, a file or an empty
	 * folder, which rename(2) would replace */
	put("a/n", "new");
	put("b/taken", "old");
	CHECK(!mkdir("a/nd", 0755) && !mkdir("b/empty", 0755));
	{
		int df = open("a", O_RDONLY | O_DIRECTORY), dt = open("b", O_RDONLY | O_DIRECTORY);

		if (df < 0 || dt < 0) abort();
		start("a/n", 0);
		CHECK(safemove_new_at(df, "n", dt, "taken") == SAFEMOVE_NOT && errno == EEXIST);
		CHECK(holds("a/n", "new") && holds("b/taken", "old"));
		start("a/nd", 0);
		CHECK(safemove_new_at(df, "nd", dt, "empty") == SAFEMOVE_NOT && errno == EEXIST);
		CHECK(!access("a/nd", F_OK) && !access("b/empty", F_OK));
		start("a/n", 0);
		CHECK(safemove_new_at(df, "n", dt, "free") == SAFEMOVE_DONE && holds("b/free", "new"));
		CHECK(g_n == 4);
		close(df);
		close(dt);
	}
	CHECK(!rmdir("a/nd") && !rmdir("b/empty") && !unlink("b/taken") && !unlink("b/free"));

	/* The same where the file system has no such call: looked, then
	 * renamed */
	g_no_flag = true;
	put("a/n", "new");
	put("b/taken", "old");
	{
		int df = open("a", O_RDONLY | O_DIRECTORY), dt = open("b", O_RDONLY | O_DIRECTORY);

		if (df < 0 || dt < 0) abort();
		start("a/n", 0);
		CHECK(safemove_new_at(df, "n", dt, "taken") == SAFEMOVE_NOT && errno == EEXIST);
		CHECK(holds("a/n", "new") && holds("b/taken", "old"));
		start("a/n", 0);
		CHECK(safemove_new_at(df, "n", dt, "free") == SAFEMOVE_DONE && holds("b/free", "new"));
		close(df);
		close(dt);
	}
	g_no_flag = false;
	CHECK(!unlink("b/taken") && !unlink("b/free"));

	/* A file its caller has just written out is not written out again
	 * before the rename */
	put("a/x", "data");
	x = ino("a/x");
	{
		int df = open("a", O_RDONLY | O_DIRECTORY);

		if (df < 0) abort();
		start("a/x", 0);
		CHECK(safemove_synced_at(df, "x", df, "v") == SAFEMOVE_DONE && holds("a/v", "data"));
		CHECK(g_n == 2 && g_log[0].ino == x && g_log[0].moved && g_log[1].ino == a && g_log[1].moved);
		close(df);
	}
	CHECK(!unlink("a/v"));

	/* Nothing to move */
	start("a/none", 0);
	CHECK(safe_rename("a/none", "b/none") == SAFEMOVE_NOT && errno == ENOENT && g_n == 0);

	/* By opened folders, the same one opened twice (src/pathat.c) */
	put("a/x", "data");
	df = open("a", O_RDONLY | O_DIRECTORY);
	dt = open("a", O_RDONLY | O_DIRECTORY);
	if (df < 0 || dt < 0) abort();
	start("a/x", 0);
	CHECK(safemove_at(df, "x", dt, "w") == SAFEMOVE_DONE && g_n == 3);

	/* A new folder: its name written out with the folder it is in */
	start(NULL, 0);
	CHECK(safemove_mkdirat(df, "new", 0755) == 0 && g_n == 1 && g_log[0].ino == a);
	start(NULL, 0);
	CHECK(safemove_mkdirat(df, "new", 0755) == -1 && errno == EEXIST && g_n == 0);
	start(NULL, 1);
	CHECK(safemove_mkdirat(df, "newer", 0755) == -1 && errno == EIO);
	close(df);
	close(dt);

	g_off = true;
	leftovers();
	many();
	if (chdir("/tmp")) abort();
	{
		char cmd[sizeof dir + 16];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
		if (system(cmd)) abort();
	}
	if (g_bad) return 1;
	puts("safemove-check: ok");
	return 0;
}
