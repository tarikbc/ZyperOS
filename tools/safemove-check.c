/* SPDX-License-Identifier: GPL-3.0-only */
/* src/safemove.h: what it writes out, in what order, and what it answers when
 * the card refuses one of them. The writes are recorded in place of fsync(2),
 * each with whether the rename had happened by then. */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int recorded_fsync(int fd);
static void put(const char *path, const char *text);
#define SAFEMOVE_FSYNC(fd) recorded_fsync(fd)
static int checked_no_replace(int from_dir, const char *from, int to_dir, const char *to);
#define SAFEMOVE_NO_REPLACE checked_no_replace
/* A line of the list that a full card cuts short (a limit on the size cannot
 * play it: a Mac does not hold an appending write to one) */
static int short_line(int fd, const char *fmt, const char *line);
#define dprintf(fd, fmt, line) short_line(fd, fmt, line)
#include <dirent.h>
#include "../src/safemove.h"

static const char *g_shut;   /* a name the card does not open */
static int g_cut;            /* in a child: the power goes at this flush */
static int g_listed;         /* flushes of the list of renames */
static bool g_full;          /* ...which find the card full */

static void cut(void)
{
	if (g_cut && !--g_cut) _exit(0);
}

/* card2io.c's own flushes are the list's */
static int list_fsync(int fd)
{
	g_listed++;
	cut();
	if (g_full) {
		errno = ENOSPC;
		return -1;
	}
	return fsync(fd);
}

/* chmod would not do: root opens the file all the same */
static int checked_openat(int dir, const char *name, int flags, ...)
{
	va_list ap;
	mode_t mode;

	if (g_shut && !strcmp(name, g_shut)) {
		errno = EIO;
		return -1;
	}
	va_start(ap, flags);
	mode = flags & O_CREAT ? (mode_t)va_arg(ap, int) : 0;
	va_end(ap);
	return openat(dir, name, flags, mode);
}

/* The folders read, each counted */
static int g_reads;
static DIR *counted_fdopendir(int fd)
{
	g_reads++;
	return fdopendir(fd);
}

/* card2io.c too, so that its renames ask the same fsync */
#define fdopendir counted_fdopendir
#define openat checked_openat
#define fsync list_fsync
#include "../src/card2io.c"
#undef openat
#undef fsync
#undef fdopendir

static struct { ino_t ino; bool moved, held; } g_log[16];
static int g_n, g_fail, g_bad;
static const char *g_from;   /* the old name: gone once renamed */
static bool g_off;           /* the leftovers' moves are not recorded */
static bool g_no_flag;       /* a file system that does not know the flag */
static ino_t g_refused;      /* a file the card refuses to write out */
static int g_lets;           /* ...once it has let it be written this often */
static bool g_dies, g_dead;  /* ...and from then on it refuses every one */
static const char *g_take;   /* a name another file takes at its first write */

static int g_short = -1;     /* how much of the next line still fits, or -1 */

static int short_line(int fd, const char *fmt, const char *line)
{
	char b[3 * 4096];
	int n = snprintf(b, sizeof b, fmt, line);

	if (g_short >= 0 && g_short < n) {
		if (write(fd, b, (size_t)g_short) != g_short) abort();
		errno = ENOSPC;
		return -1;
	}
	return write(fd, b, (size_t)n) == n ? n : -1;
}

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

	cut();
	if (fstat(fd, &st)) abort();
	if (g_refused && st.st_ino == g_refused) {
		if (g_take) put(g_take, "other");
		g_take = NULL;
		if (g_lets) {
			g_lets--;
			return 0;
		}
		g_dead = g_dies;
	}
	if (g_dead || (g_refused && st.st_ino == g_refused)) {
		errno = EIO;
		return -1;
	}
	if (g_off) return 0;
	if (g_n >= 16) abort();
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

/* The list's lines still to be done: all of it but those marked with a NUL */
static bool live_lines(const char *path, char *got, size_t max)
{
	char b[512];
	size_t i = 0, len = 0, n;
	FILE *f = fopen(path, "r");

	got[0] = '\0';
	if (!f) return false;
	n = fread(b, 1, sizeof b - 1, f);
	fclose(f);
	while (i < n) {
		const char *end = memchr(b + i, '\n', n - i);
		size_t l = end ? (size_t)(end - b - i) + 1 : n - i;

		if (b[i] && len + l < max) {
			memcpy(got + len, b + i, l);
			len += l;
		}
		i += l;
	}
	got[len] = '\0';
	return true;
}

static bool live(const char *path, const char *text)
{
	char got[512];

	return live_lines(path, got, sizeof got) && !strcmp(got, text);
}

static long size_of_list(const char *path)
{
	struct stat st;

	return stat(path, &st) ? -1 : (long)st.st_size;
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
static void drops(void)
{
	CHECK(!mkdir("s", 0755));

	/* A plain leftover: another size, another time, no file, or empty */
	put("s/g", "whole"); put("s/g.part", "wh");
	CHECK(!card2io_drop("s/g.part", "s/g") && gone("s/g.part") && holds("s/g", "whole"));
	put("s/g.part", "other");
	struct timespec old[2] = { { 1000, 0 }, { 1000, 0 } };
	CHECK(!utimensat(AT_FDCWD, "s/g.part", old, 0));
	CHECK(!card2io_drop("s/g.part", "s/g") && gone("s/g.part"));
	put("s/h.part", "new");
	CHECK(!card2io_drop("s/h.part", "s/h") && gone("s/h.part"));
	twin("s/e", "s/e.part", "");
	CHECK(!card2io_drop("s/e.part", "s/e") && gone("s/e.part") && gone("s/.e.zyperos-kept"));
	CHECK(!card2io_drop("s/none.part", "s/g"));

	/* The twin is not removed: it goes where no sweep looks */
	twin("s/t", "s/t.part", "game");
	CHECK(!card2io_drop("s/t.part", "s/t") && gone("s/t.part"));
	CHECK(holds("s/.t.zyperos-kept", "game") && holds("s/t", "game"));
	/* A second one, the first still there */
	twin("s/t", "s/t.part", "game");
	CHECK(!card2io_drop("s/t.part", "s/t") && holds("s/.t.zyperos-kept2", "game"));

	/* A card check gives a twin's data to one of the two names and empties
	 * the other: the leftover may be the one that has it */
	put("s/r", "");
	put("s/r.part", "game");
	CHECK(!card2io_drop("s/r.part", "s/r") && holds("s/.r.zyperos-kept", "game"));
	/* After a Repair the name takes its data back; one that has bytes, or is
	 * gone, leaves the kept file where it is */
	CHECK(!mkdir("s/deep", 0755));
	put("s/deep/d", "");
	put("s/deep/.d.zyperos-kept2", "data");
	put("s/.gone.zyperos-kept", "data");
	CHECK(card2io_give_back("s") == 2);
	/* Before a folder is deleted, its kept files leave it for one hidden
	 * folder at the top of the card; an empty one has nothing to keep */
	CHECK(!mkdir("t", 0755) && !mkdir("t/g", 0755) && !mkdir("t/g/in", 0755));
	put("t/g/.a.zyperos-kept", "one");
	put("t/g/in/.b.zyperos-kept3", "two!");
	put("t/g/in/.c.zyperos-kept", "");
	put("t/g/in/c", "plain");
	CHECK(card2io_lift("t/g", "t") == 0);
	CHECK(gone("t/g/.a.zyperos-kept") && gone("t/g/in/.b.zyperos-kept3") && gone("t/g/in/.c.zyperos-kept"));
	CHECK(holds("t/g/in/c", "plain"));
	CHECK((holds("t/.zyperos-twins/.1.zyperos-kept", "one") && holds("t/.zyperos-twins/.2.zyperos-kept", "two!")) ||
	      (holds("t/.zyperos-twins/.2.zyperos-kept", "one") && holds("t/.zyperos-twins/.1.zyperos-kept", "two!")));
	put("t/g/.a.zyperos-kept", "three");
	CHECK(card2io_lift("t/g", "t") == 0 && holds("t/.zyperos-twins/.3.zyperos-kept", "three"));
	/* A kept folder leaves whole */
	CHECK(!mkdir("t/g/.Pack 2.zyperos-kept", 0755));
	put("t/g/.Pack 2.zyperos-kept/disc", "data");
	CHECK(card2io_lift("t/g", "t") == 0 && gone("t/g/.Pack 2.zyperos-kept"));
	CHECK(holds("t/.zyperos-twins/.4.zyperos-kept/disc", "data"));
	/* No place to move to: the folder keeps it, and the delete must stop */
	CHECK(!mkdir("u", 0755) && !mkdir("u/g", 0755));
	put("u/.zyperos-twins", "a file");
	put("u/g/.a.zyperos-kept", "one");
	CHECK(card2io_lift("u/g", "u") == -1 && holds("u/g/.a.zyperos-kept", "one"));
	CHECK(holds("s/r", "game") && gone("s/.r.zyperos-kept"));
	CHECK(holds("s/deep/d", "data") && gone("s/deep/.d.zyperos-kept2"));
	CHECK(holds("s/.gone.zyperos-kept", "data") && gone("s/gone"));
	CHECK(holds("s/t", "game") && holds("s/.t.zyperos-kept", "game"));

	/* Before a rename onto a name, only its twin is moved, across folders
	 * too: a file of its own stays */
	CHECK(!mkdir("s/b", 0755));
	twin("s/x", "s/b/x", "cover");
	CHECK(card2io_spare("s/b/x", "s/x") == 1 && gone("s/b/x") && holds("s/.x.zyperos-kept", "cover"));
	put("s/b/x", "older-one");
	CHECK(card2io_spare("s/b/x", "s/x") == 0 && holds("s/b/x", "older-one"));
	CHECK(card2io_spare("s/b/none", "s/x") == 0);

	/* A cover put onto the second card over its twin's file */
	CHECK(!mkdir("ram", 0755));
	card2io_mount("s");
	twin("s/c.png", "s/c.png.part", "old!");
	put("ram/got", "newer");
	CHECK(card2io_place("ram/got", "s/c.png.part", "s/c.png"));
	CHECK(holds("s/c.png", "newer") && holds("s/.c.png.zyperos-kept", "old!") && gone("s/c.png.part"));
	card2io_mount(NULL);
}

/* One of two names on one data is neither removed nor replaced: it is kept
 * too (card2io_apart). One pair a path */
static void aparts(void)
{
	int fd;

	CHECK(!mkdir("p", 0755));
	/* Deleted */
	twin("p/d", "p/.d.zyperos-kept", "game");
	CHECK(!card2io_unlink("p/d") && gone("p/d") && holds("p/.d.zyperos-kept", "game") &&
	      holds("p/.d.zyperos-kept2", "game"));
	put("p/n", "one name");
	CHECK(!card2io_unlink("p/n") && gone("p/n") && gone("p/.n.zyperos-kept"));
	/* Replaced */
	twin("p/r", "p/.r.zyperos-kept", "game");
	put("p/r.new", "newer");
	CHECK(!card2io_rename("p/r.new", "p/r") && holds("p/r", "newer") && holds("p/.r.zyperos-kept2", "game"));
	/* Its part was the twin: put aside, and the file then replaced */
	card2io_mount("p");
	twin("p/c", "p/c.part", "old!");
	put("got", "newer");
	CHECK(card2io_place("got", "p/c.part", "p/c") && holds("p/c", "newer"));
	CHECK(holds("p/.c.zyperos-kept", "old!") && holds("p/.c.zyperos-kept2", "old!"));
	card2io_mount(NULL);
	/* The end of a change of capitals leaves one name shared: deleted then */
	card2io_recase_list("p/list");
	CHECK(!card2io_recase_note("p/T.zyperos-rn"));
	twin("p/T", "p/T.zyperos-rn", "rom");
	card2io_recase_run();
	CHECK(!card2io_unlink("p/T") && holds("p/.T.zyperos-kept", "rom") && holds("p/.T.zyperos-kept2", "rom"));
	card2io_recase_list(NULL);
	/* In an opened folder, as Storage and File Transfer delete */
	twin("p/u", "p/.u.zyperos-kept", "game");
	fd = open("p", O_RDONLY | O_DIRECTORY);
	CHECK(fd >= 0 && !card2io_unlinkat(fd, "u", 0) && gone("p/u") && holds("p/.u.zyperos-kept2", "game"));
	if (fd >= 0) close(fd);
	/* A folder about to be deleted whole */
	CHECK(!mkdir("p/f", 0755) && !mkdir("p/f/in", 0755));
	twin("p/f/in/g", "p/f/in/.g.zyperos-kept", "game");
	CHECK(!card2io_lift("p/f", "p") && gone("p/f/in/g") && gone("p/f/in/.g.zyperos-kept"));
	CHECK(holds("p/.zyperos-twins/.1.zyperos-kept", "game") && holds("p/.zyperos-twins/.2.zyperos-kept", "game"));
}

/* A rename of many files cut after its last: every line's kept name follows,
 * and their folder is read once, not once a line */
static void once(void)
{
	char a[64], b[64], was[64], now[64];
	struct stat st;
	FILE *f;

	CHECK(!mkdir("o", 0755));
	card2io_recase_list("o/list");
	f = fopen("o/list", "w");
	CHECK(f != NULL);
	if (!f) return;
	for (int i = 0; i < 40; i++) {
		snprintf(a, sizeof a, "o/new%02d", i);
		snprintf(was, sizeof was, "o/.old%02d.zyperos-kept", i);
		twin(a, was, "rom!");
		CHECK(!stat(a, &st));
		fprintf(f, "\to/old%02d\t%s\t%lld\t%lld\n", i, a, (long long)st.st_size, (long long)st.st_mtime);
	}
	CHECK(!fclose(f));
	g_reads = 0;
	card2io_recase_run();
	CHECK(g_reads == 1);
	for (int i = 0; i < 40; i++) {
		snprintf(was, sizeof was, "o/.old%02d.zyperos-kept", i);
		snprintf(now, sizeof now, "o/.new%02d.zyperos-kept", i);
		snprintf(b, sizeof b, "o/new%02d", i);
		CHECK(gone(was) && holds(now, "rom!") && holds(b, "rom!"));
	}
	CHECK(gone("o/list"));
	card2io_recase_list(NULL);
}

/* The rename over a name that has moved aside fails: the old file goes back
 * to its name, at once or at the next start */
static void backs(void)
{
	CHECK(!mkdir("k", 0755));
	card2io_recase_list("k/list");
	twin("k/r", "k/.r.zyperos-kept", "old!");
	put("k/r.new", "newer");
	g_refused = ino("k/r.new");
	g_lets = 1;
	CHECK(card2io_rename("k/r.new", "k/r") && errno == EIO);
	CHECK(holds("k/r", "old!") && holds("k/r.new", "newer"));
	CHECK(holds("k/.r.zyperos-kept", "old!") && gone("k/.r.zyperos-kept2") && gone("k/list"));
	/* The card stays bad, so it cannot go back now: the next start */
	twin("k/s", "k/.s.zyperos-kept", "old!");
	put("k/s.new", "newer");
	g_refused = ino("k/s.new");
	g_lets = 1;
	g_dies = true;
	CHECK(card2io_rename("k/s.new", "k/s") && errno == EIO);
	CHECK(gone("k/s") && holds("k/.s.zyperos-kept2", "old!") && !gone("k/list"));
	g_refused = 0;
	g_dies = g_dead = false;
	card2io_recase_run();
	CHECK(holds("k/s", "old!") && holds("k/.s.zyperos-kept", "old!") && gone("k/.s.zyperos-kept2"));
	CHECK(gone("k/list"));
	/* Another file takes the name the old one was to move to: it is not the
	 * old one, and does not get its place */
	twin("k/u", "k/.u.zyperos-kept", "old!");
	put("k/u.new", "newer");
	g_refused = ino("k/u.new");
	g_lets = 1;
	g_take = "k/.u.zyperos-kept2";
	CHECK(card2io_rename("k/u.new", "k/u") && errno == EIO);
	CHECK(gone("k/u") && holds("k/.u.zyperos-kept2", "other") && holds("k/.u.zyperos-kept3", "old!"));
	g_refused = 0;
	card2io_recase_run();
	CHECK(gone("k/u") && holds("k/.u.zyperos-kept2", "other") && gone("k/list"));
	/* A name that would end a field or a line of the list: not replaced */
	twin("k/a\tb", "k/.a\tb.zyperos-kept", "old!");
	put("k/v.new", "newer");
	CHECK(card2io_rename("k/v.new", "k/a\tb") && errno == EINVAL);
	CHECK(holds("k/a\tb", "old!") && holds("k/v.new", "newer") && gone("k/list"));
	/* One that went through stays, also once the new file is deleted */
	twin("k/t", "k/.t.zyperos-kept", "old!");
	put("k/t.new", "newer");
	CHECK(!card2io_rename("k/t.new", "k/t") && holds("k/t", "newer") && gone("k/list"));
	CHECK(!card2io_unlink("k/t"));
	card2io_recase_run();
	CHECK(gone("k/t") && holds("k/.t.zyperos-kept2", "old!"));
	card2io_recase_list(NULL);
}

/* `path` with the time of `like`, as a cut leaves two names on one data */
static void same_time(const char *path, const char *like)
{
	struct stat st;

	CHECK(!stat(like, &st));
	struct timespec t[2] = { { st.st_mtime, 0 }, { st.st_mtime, 0 } };
	CHECK(!utimensat(AT_FDCWD, path, t, 0));
}

/* A rename takes along the kept names its file may share data with, so that
 * the new name is asked about them */
static char g_told[8][64];
static int g_ntold;

static void told(void *ctx, const char *path)
{
	(void)ctx;
	if (g_ntold < 8) snprintf(g_told[g_ntold++], sizeof g_told[0], "%s", path);
}

static bool was_told(const char *path)
{
	for (int i = 0; i < g_ntold; i++)
		if (!strcmp(g_told[i], path)) return true;
	return false;
}

/* A caller that moves more files than the one asks which of them a rename took
 * away by itself */
static void tells(void)
{
	CHECK(!mkdir("y", 0755));
	card2io_recase_list("y/list");
	card2io_tell(told, NULL);
	twin("y/A", "y/.A.zyperos-kept", "game");
	twin("y/A", "y/A.part", "game");
	put("y/A.tmp", "half a save");
	CHECK(!card2io_rename("y/A", "y/B"));
	CHECK(was_told("y/A.part") && was_told("y/.A.zyperos-kept") && !was_told("y/A.tmp") && !was_told("y/A"));
	/* A rename that does not happen takes no kept name */
	g_ntold = 0;
	twin("y/C", "y/.C.zyperos-kept", "save");
	g_refused = ino("y/C");
	CHECK(card2io_rename("y/C", "y/D"));
	g_refused = 0;
	CHECK(!g_ntold);
	card2io_tell(NULL, NULL);
	card2io_recase_list(NULL);
}

static void follows(void)
{
	CHECK(!mkdir("w", 0755) && !mkdir("w/n", 0755));
	card2io_recase_list("w/list");
	/* Kept aside already, to another folder */
	twin("w/A", "w/.A.zyperos-kept", "game");
	CHECK(!card2io_rename("w/A", "w/n/B") && holds("w/n/.B.zyperos-kept", "game") && gone("w/.A.zyperos-kept"));
	CHECK(gone("w/list"));
	CHECK(!card2io_unlink("w/n/B") && holds("w/n/.B.zyperos-kept", "game") && holds("w/n/.B.zyperos-kept2", "game"));
	/* A part nothing has looked at yet: the sweep would take it for stale */
	twin("w/C", "w/C.part", "save");
	CHECK(!card2io_rename("w/C", "w/D") && gone("w/C.part") && holds("w/.D.zyperos-kept", "save"));
	CHECK(holds("w/D", "save"));
	/* All of them go, and over a taken name too */
	twin("w/E", "w/.E.zyperos-kept", "two!");
	put("w/.E.zyperos-kept2", "two!");
	same_time("w/.E.zyperos-kept2", "w/E");
	put("w/F", "x");
	CHECK(!card2io_rename("w/E", "w/F") && holds("w/F", "two!"));
	CHECK(holds("w/.F.zyperos-kept", "two!") && holds("w/.F.zyperos-kept2", "two!"));
	CHECK(gone("w/.E.zyperos-kept") && gone("w/.E.zyperos-kept2"));
	/* A part of its own stays, and so does a kept file that is another's */
	put("w/G", "new game");
	put("w/G.part", "half");
	put("w/.G.zyperos-kept", "older");
	CHECK(!card2io_rename("w/G", "w/G2") && holds("w/G.part", "half") && holds("w/.G.zyperos-kept", "older"));
	/* A file staged beside it that only has the size and time is no twin of
	 * it, and stays where its writer left it */
	put("w/P", "old1");
	put("w/P.pick", "new1");
	same_time("w/P.pick", "w/P");
	CHECK(!card2io_rename("w/P", "w/P2") && holds("w/P.pick", "new1"));
	/* A change of capitals keeps its own way: a kept name is found by either */
	twin("w/Cap", "w/.Cap.zyperos-kept", "caps");
	CHECK(!card2io_rename("w/Cap", "w/cap") && holds("w/.Cap.zyperos-kept", "caps"));

	/* A cut at each step: the list's line has the next start finish. The card
	 * refuses from that step on. Before the rename, nothing moved */
	twin("w/H", "w/.H.zyperos-kept", "one!");
	g_refused = ino("w/H");
	g_dies = true;
	CHECK(card2io_rename("w/H", "w/H2") && holds("w/H", "one!") && gone("w/H2"));
	g_refused = 0;
	g_dies = g_dead = false;
	card2io_recase_run();
	CHECK(holds("w/H", "one!") && holds("w/.H.zyperos-kept", "one!") && gone("w/.H2.zyperos-kept") && gone("w/list"));
	/* After the rename, before the kept name moved */
	twin("w/I", "w/.I.zyperos-kept", "two!");
	g_refused = ino("w/.I.zyperos-kept");
	g_dies = true;
	CHECK(!card2io_rename("w/I", "w/J") && holds("w/J", "two!") && holds("w/.I.zyperos-kept", "two!"));
	CHECK(!gone("w/list"));
	g_refused = 0;
	g_dies = g_dead = false;
	card2io_recase_run();
	CHECK(holds("w/.J.zyperos-kept", "two!") && gone("w/.I.zyperos-kept") && gone("w/list"));
	/* Between two kept names */
	twin("w/K", "w/.K.zyperos-kept", "six!");
	put("w/.K.zyperos-kept2", "six!");
	same_time("w/.K.zyperos-kept2", "w/K");
	g_refused = ino("w/.K.zyperos-kept2");
	g_dies = true;
	CHECK(!card2io_rename("w/K", "w/Q") && holds("w/.Q.zyperos-kept", "six!") && holds("w/.K.zyperos-kept2", "six!"));
	g_refused = 0;
	g_dies = g_dead = false;
	card2io_recase_run();
	CHECK(holds("w/.Q.zyperos-kept2", "six!") && gone("w/.K.zyperos-kept2") && gone("w/list"));
	/* Inside the rename: both names are there */
	twin("w/L", "w/.L.zyperos-kept", "ten!");
	g_refused = ino("w/L");
	g_lets = 1;
	CHECK(card2io_rename("w/L", "w/M") && holds("w/M", "ten!"));
	g_refused = 0;
	put("w/L", "ten!");
	same_time("w/L", "w/M");
	card2io_recase_run();
	CHECK(gone("w/L") && holds("w/M", "ten!") && gone("w/.L.zyperos-kept"));
	CHECK(holds("w/.M.zyperos-kept", "ten!") && holds("w/.M.zyperos-kept2", "ten!") && gone("w/list"));
	/* A cut before a rename over another file leaves the line. A file of the
	 * same size and time under the new name is not the old one's twin, and
	 * both stay where they are */
	{
		char line[96];
		struct stat st;

		twin("w/R", "w/.R.zyperos-kept", "aaa!");
		put("w/S", "bbb!");
		same_time("w/S", "w/R");
		CHECK(!stat("w/R", &st));
		snprintf(line, sizeof line, "\tw/R\tw/S\t4\t%lld\n", (long long)st.st_mtime);
		put("w/list", line);
		card2io_recase_run();
		CHECK(holds("w/R", "aaa!") && holds("w/.R.zyperos-kept", "aaa!") && holds("w/S", "bbb!") && gone("w/list"));
	}
	/* Two spellings the card takes for one file (accented capitals, which
	 * strcasecmp does not fold), and a cut left the line: the file keeps its
	 * name. A second link stands for the other spelling */
	{
		char line[96];
		struct stat st;

		put("w/V", "one?");
		CHECK(!link("w/V", "w/X") && !stat("w/V", &st));
		snprintf(line, sizeof line, "\tw/V\tw/X\t4\t%lld\n", (long long)st.st_mtime);
		put("w/list", line);
		card2io_recase_run();
		CHECK(holds("w/V", "one?") && holds("w/X", "one?") && gone("w/.X.zyperos-kept") && gone("w/list"));
	}
	/* Where one of the two cannot be opened, whether they are one file is not
	 * known: nothing moves and the line stays for a later start */
	{
		char line[96];
		struct stat st;

		put("w/Y", "two?");
		CHECK(!link("w/Y", "w/Z") && !stat("w/Y", &st));
		snprintf(line, sizeof line, "\tw/Y\tw/Z\t4\t%lld\n", (long long)st.st_mtime);
		put("w/list", line);
		g_shut = "Z";
		card2io_recase_run();
		CHECK(!gone("w/list") && !gone("w/Y") && !gone("w/Z"));
		g_shut = NULL;
		card2io_recase_run();
		CHECK(holds("w/Y", "two?") && holds("w/Z", "two?") && gone("w/list"));
	}
	/* A replace of a file by itself moves nothing aside. A second link stands
	 * for the other spelling */
	{
		int d = open("w", O_RDONLY | O_DIRECTORY);

		twin("w/AA", "w/.BB.zyperos-kept", "same");
		CHECK(!link("w/AA", "w/BB"));
		CHECK(d >= 0 && card2io_replace_at(d, "AA", d, "BB", "w/BB") != SAFEMOVE_NOT);
		CHECK(gone("w/.BB.zyperos-kept2") && holds("w/BB", "same"));
		CHECK(!close(d));
	}
	/* A name seen free that a file takes before the rename: that file stays */
	{
		int d = open("w", O_RDONLY | O_DIRECTORY);

		put("w/NN", "new!");
		g_refused = ino("w/NN");
		g_lets = 100;
		g_take = "w/MM";
		CHECK(d >= 0 && card2io_replace_at(d, "NN", d, "MM", "w/MM") == SAFEMOVE_NOT && errno == EEXIST);
		CHECK(holds("w/MM", "other") && holds("w/NN", "new!"));
		g_refused = 0;
		g_take = NULL;
		g_lets = 0;
		CHECK(!close(d));
	}
	/* A kept name that moved and was not written out: the next start looks */
	twin("w/T", "w/.T.zyperos-kept", "uvw!");
	g_refused = ino("w/.T.zyperos-kept");
	g_lets = 1;
	CHECK(!card2io_rename("w/T", "w/U") && holds("w/.U.zyperos-kept", "uvw!") && !gone("w/list"));
	g_refused = 0;
	card2io_recase_run();
	CHECK(holds("w/.U.zyperos-kept", "uvw!") && gone("w/list"));
	card2io_recase_list(NULL);
}

/* A change of capitals goes through `<new name>.zyperos-rn`, written down
 * first: what a power cut left there takes its new name at the next start */
static void recases(void)
{
	CHECK(!mkdir("rc", 0755) && !mkdir("rc/GBA", 0755));
	card2io_recase_list("rc/list");
	/* Cut between the two renames */
	CHECK(!card2io_recase_note("rc/GBA/Zelda.gba.zyperos-rn"));
	put("rc/GBA/Zelda.gba.zyperos-rn", "rom");
	card2io_recase_run();
	CHECK(holds("rc/GBA/Zelda.gba", "rom") && gone("rc/GBA/Zelda.gba.zyperos-rn") && gone("rc/list"));
	/* A change that ran to its end leaves no line, a stuck one keeps its */
	CHECK(!card2io_recase_note("rc/GBA/A.zyperos-rn"));
	put("rc/GBA/A.zyperos-rn", "a");
	CHECK(!card2io_recase_note("rc/GBA/B.zyperos-rn"));
	card2io_recase_forget();
	CHECK(holds("rc/list", "rc/GBA/A.zyperos-rn\n") && holds("rc/GBA/A.zyperos-rn", "a"));
	card2io_recase_run();
	CHECK(holds("rc/GBA/A", "a") && gone("rc/list"));
	/* The name was made again meanwhile: both stay */
	CHECK(!card2io_recase_note("rc/GBA/A.zyperos-rn"));
	put("rc/GBA/A.zyperos-rn", "older");
	card2io_recase_run();
	CHECK(holds("rc/GBA/A", "a") && holds("rc/GBA/A.zyperos-rn", "older") && gone("rc/list"));
	/* A cut inside a rename leaves two names on one data: the second is kept
	 * aside, so that deleting what the player sees cannot take it too */
	CHECK(!card2io_recase_note("rc/GBA/T.zyperos-rn"));
	twin("rc/GBA/T", "rc/GBA/T.zyperos-rn", "rom");
	card2io_recase_run();
	CHECK(holds("rc/GBA/T", "rom") && gone("rc/GBA/T.zyperos-rn") && holds("rc/GBA/.T.zyperos-kept", "rom") &&
	      gone("rc/list"));
	/* Its card is not in: kept until the folder is there again */
	CHECK(!card2io_recase_note("rc/card/Roms/C.zyperos-rn"));
	card2io_recase_run();
	CHECK(holds("rc/list", "rc/card/Roms/C.zyperos-rn\n"));
	CHECK(!mkdir("rc/card", 0755) && !mkdir("rc/card/Roms", 0755));
	put("rc/card/Roms/C.zyperos-rn", "c");
	card2io_mount("rc/card");
	card2io_recase_run();
	CHECK(holds("rc/card/Roms/C", "c") && gone("rc/list"));
	card2io_mount(NULL);
	/* A line cut while it was written, and one that is no such name: dropped,
	 * nothing moved */
	put("rc/GBA/save", "s");
	put("rc/list", "rc/GBA/save\nrc/GBA/A.zyperos-rn");
	card2io_recase_run();
	CHECK(holds("rc/GBA/save", "s") && holds("rc/GBA/A.zyperos-rn", "older") && gone("rc/list"));
	/* Nowhere to write them down */
	card2io_recase_list(NULL);
	CHECK(!card2io_recase_note("rc/GBA/D.zyperos-rn") && gone("rc/list"));
	card2io_recase_run();
}

/* The states a start may find */
enum { OLD_ONLY, TWO_NAMES, NEW_EMPTY, NEW_ONLY, STATES };

/* `to` as a second name on `from`'s data: its bytes, size and time (a hard
 * link would be one file, which vfat's two names are not) */
static void second_name(const char *from, const char *to)
{
	struct stat st;

	CHECK(!stat(from, &st));
	put(to, "game");
	struct timespec t[2] = { { st.st_mtime, 0 }, { st.st_mtime, 0 } };
	CHECK(!utimensat(AT_FDCWD, to, t, 0));
}

/* A rename of a file with no kept name, the power gone at each flush in turn.
 * After the start each file has one ordinary name */
static void cuts(const char *from, const char *to, const char *kept, const char *kept2,
                 const char *old, int flushes)
{
	int n, state, status;

	for (state = 0; state < STATES; state++) {
		for (n = 1; n < 20; n++) {
			bool renamed;
			pid_t child;

			unlink(from);
			unlink(to);
			unlink(kept);
			unlink(kept2);
			unlink("w/list");
			put(from, "game");
			if (old) put(to, old);
			if (!(child = fork())) {
				g_cut = n;
				g_off = true;
				_exit(card2io_rename(from, to) ? 3 : 2);
			}
			CHECK(child > 0 && waitpid(child, &status, 0) == child && WIFEXITED(status));
			if (WEXITSTATUS(status)) break;
			renamed = gone(from);
			if (renamed && state == OLD_ONLY) {
				CHECK(!rename(to, from));
				if (old) put(to, old);
			} else if (renamed && state == TWO_NAMES) {
				second_name(to, from);
			} else if (renamed && state == NEW_EMPTY) {
				CHECK(!rename(to, from));
				put(to, "");
			}
			card2io_recase_run();
			CHECK(gone("w/list"));
			if (!renamed || state == OLD_ONLY) {
				CHECK(holds(from, "game") && (old ? holds(to, old) : gone(to)));
			} else if (state == NEW_EMPTY) {
				CHECK(holds(from, "game") && holds(to, ""));
			} else if (state == NEW_ONLY) {
				CHECK(holds(to, "game") && gone(from) && gone(kept));
			} else {
				CHECK(holds(to, "game") && gone(from) && holds(kept, "game"));
				/* and deleting it frees nothing the other name needs */
				CHECK(!card2io_unlink(to) && holds(kept, "game") && holds(kept2, "game"));
			}
		}
		CHECK(WEXITSTATUS(status) == 2 && n == flushes + 1);
	}
}

/* Several renames under one write of the list */
static void many_renames(void)
{
	const char *from[] = { "w/c/1", "w/c/2", "w/c/3" }, *to[] = { "w/c/x", "w/c/y", "w/c/z" };
	int i, status;
	pid_t child;

	card2io_recase_list("w/list");
	for (i = 0; i < 3; i++) put(from[i], "game");
	/* The list and its folder, once for all three */
	g_listed = 0;
	CHECK(!card2io_many(from, to, 3) && g_listed == 2);
	/* A start's finishing meanwhile (a second card that comes in) leaves them */
	card2io_recase_run();
	CHECK(!gone("w/list"));
	/* No flush of the list for a rename of theirs, nor for dropping them */
	g_listed = 0;
	for (i = 0; i < 3; i++) CHECK(!card2io_rename(from[i], to[i]));
	CHECK(g_listed == 0);
	card2io_many_done();
	CHECK(gone("w/list") && g_listed == 0);
	for (i = 0; i < 3; i++) CHECK(holds(to[i], "game") && gone(from[i]));

	/* The power gone inside the second of the three */
	for (i = 0; i < 3; i++) {
		unlink(to[i]);
		put(from[i], "game");
	}
	if (!(child = fork())) {
		g_off = true;
		if (card2io_many(from, to, 3) || card2io_rename(from[0], to[0])) _exit(3);
		g_cut = 2;   /* renamed, the file flushed once, not yet again */
		card2io_rename(from[1], to[1]);
		_exit(2);
	}
	CHECK(child > 0 && waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status));
	second_name(to[1], from[1]);
	card2io_recase_run();
	CHECK(gone("w/list") && holds(to[0], "game") && gone(from[0]));
	CHECK(holds(to[1], "game") && gone(from[1]) && holds("w/c/.y.zyperos-kept", "game"));
	CHECK(holds(from[2], "game") && gone(to[2]));
	CHECK(!unlink("w/c/.y.zyperos-kept"));

	/* A rename the card did not write out keeps its line past the batch's end */
	for (i = 0; i < 3; i++) {
		unlink(to[i]);
		put(from[i], "game");
	}
	CHECK(!card2io_many(from, to, 3));
	g_refused = ino(from[1]);
	g_lets = 1;
	CHECK(!card2io_rename(from[0], to[0]));
	CHECK(card2io_rename(from[1], to[1]) == SAFEMOVE_UNSYNCED);
	g_refused = 0;
	card2io_many_done();
	{
		char text[512];

		CHECK(live_lines("w/list", text, sizeof text));
		CHECK(strstr(text, "\tw/c/2\tw/c/y\t") && !strstr(text, "w/c/1") && !strstr(text, "w/c/3"));
	}
	card2io_recase_run();
	CHECK(gone("w/list"));

	/* No list to write: nothing is to be renamed */
	card2io_recase_list("w/none/list");
	CHECK(card2io_many(from, to, 3) == -1);
	card2io_recase_list(NULL);
}

/* A full system card: the list cannot take its line */
static void no_room(void)
{
	const char *from[] = { "w/nr/A" }, *to[] = { "w/nr/B" };
	int r, many, status;
	bool full, many_full;
	pid_t child;

	CHECK(!mkdir("w/nr", 0755));
	card2io_recase_list("w/nrlist");
	put("w/nr/A", "game");
	put("w/nr/other", "goes");

	g_full = true;
	r = card2io_rename("w/nr/A", "w/nr/B");
	full = card2io_list_full();
	many = card2io_many(from, to, 1);
	many_full = card2io_list_full();
	g_full = false;
	/* Refused, the file as it was, and why is known */
	CHECK(r && full && many == -1 && many_full && holds("w/nr/A", "game") && gone("w/nr/B"));

	/* A card that is full in the middle of a line */
	put("w/nrlist", "w/nr/none.zyperos-rn\n");
	g_short = 10;
	r = card2io_rename("w/nr/A", "w/nr/B");
	g_short = -1;
	/* Delete needs no line: the way out */
	many = card2io_unlink("w/nr/other");
	CHECK(r && !many && gone("w/nr/other") && holds("w/nr/A", "game"));
	CHECK(live("w/nrlist", "w/nr/none.zyperos-rn\n"));

	/* With room again the rename goes through, and its line can be read after
	 * the half one: the power gone inside it, one name is kept aside */
	if (!(child = fork())) {
		g_off = true;
		g_cut = 4;   /* renamed, the file flushed once, not yet again */
		card2io_rename("w/nr/A", "w/nr/B");
		_exit(2);
	}
	CHECK(child > 0 && waitpid(child, &status, 0) == child && WIFEXITED(status) && !WEXITSTATUS(status));
	second_name("w/nr/B", "w/nr/A");
	card2io_recase_run();
	CHECK(holds("w/nr/B", "game") && gone("w/nr/A") && holds("w/nr/.B.zyperos-kept", "game"));
	CHECK(!card2io_rename("w/nr/B", "w/nr/C") && !card2io_list_full() && holds("w/nr/C", "game"));

	/* Another reason is not a full card */
	card2io_recase_list("w/none/list");
	CHECK(card2io_rename("w/nr/C", "w/nr/D") && !card2io_list_full() && holds("w/nr/C", "game"));
	card2io_recase_list(NULL);
}

/* Both cards: the system one, and a second one under a mount of its own */
static void cut_renames(void)
{
	CHECK(!mkdir("w/c", 0755) && !mkdir("w/card", 0755) && !mkdir("w/card/m", 0755) &&
	      !mkdir("w/card/n", 0755));
	card2io_recase_list("w/list");
	/* The list and its folder, the file, the file again, its folder */
	cuts("w/c/A", "w/c/B", "w/c/.B.zyperos-kept", "w/c/.B.zyperos-kept2", NULL, 5);
	cuts("w/c/A", "w/c/B", "w/c/.B.zyperos-kept", "w/c/.B.zyperos-kept2", "old", 5);
	card2io_mount("w/card");
	cuts("w/card/m/A", "w/card/m/B", "w/card/m/.B.zyperos-kept", "w/card/m/.B.zyperos-kept2", NULL, 5);
	/* and the old folder, to another one */
	cuts("w/card/m/A", "w/card/n/B", "w/card/n/.B.zyperos-kept", "w/card/n/.B.zyperos-kept2", NULL, 6);
	card2io_mount(NULL);
	card2io_recase_list(NULL);
}

/* The list is a plain file of its own, as every file a card brings
 * (src/pathat.h): no link of its name is followed, and a FIFO holds nothing
 * up */
static void plain_list(void)
{
	CHECK(!mkdir("pl", 0755));
	put("pl/outside", "theirs");
	card2io_recase_list("pl/list");
	CHECK(!symlink("outside", "pl/list"));
	CHECK(card2io_recase_note("pl/x.zyperos-rn") == -1 && holds("pl/outside", "theirs"));
	alarm(10);
	CHECK(!unlink("pl/list") && !mkfifo("pl/list", 0644));
	CHECK(card2io_recase_note("pl/x.zyperos-rn") == -1);
	card2io_recase_run();
	CHECK(!unlink("pl/list"));
	/* A done line in what a link points at is not marked */
	put("pl/outside", "pl/done.zyperos-rn\n");
	CHECK(!symlink("outside", "pl/list"));
	card2io_recase_run();
	CHECK(holds("pl/outside", "pl/done.zyperos-rn\n") && live("pl/list", "pl/done.zyperos-rn\n"));
	CHECK(!unlink("pl/list"));
	alarm(0);
	card2io_recase_list(NULL);
}

/* The list is never written as a second file and renamed onto itself: a cut
 * in that rename leaves both names on one data (vfat), and then removing or
 * writing either frees or changes the other. A done line is marked where it
 * is */
static void in_place(void)
{
	static const char stays[] = "rl/none/.a.zyperos-kept\ta\t1\t1\n";
	char both[128];
	ino_t x;

	CHECK(!mkdir("rl", 0755));
	card2io_recase_list("rl/list");
	snprintf(both, sizeof both, "%srl/done.zyperos-rn\n", stays);
	put("rl/list", both);
	x = ino("rl/list");
	card2io_recase_run();
	CHECK(ino("rl/list") == x && live("rl/list", stays) && gone("rl/list.new"));
	/* Nor does the list grow while a line waits, one more for each rename
	 * after it */
	put("rl/list", stays);
	for (int i = 0; i < 3; i++) {
		CHECK(!card2io_recase_note("rl/done.zyperos-rn"));
		card2io_recase_forget();
	}
	CHECK(size_of_list("rl/list") == (long)strlen(stays));
	/* A line cut as it was written is cut off, so that none joins it */
	snprintf(both, sizeof both, "%srl/done.zyp", stays);
	put("rl/list", both);
	card2io_recase_run();
	CHECK(holds("rl/list", stays) && size_of_list("rl/list") == (long)strlen(stays));
	/* A pass with nothing done writes nothing: an ftruncate at the same length
	 * gives the list a new time, and its folder a write */
	{
		const struct timespec old[2] = { { 1, 0 }, { 1, 0 } };
		struct stat st;

		put("rl/list", stays);
		CHECK(!utimensat(AT_FDCWD, "rl/list", old, 0));
		card2io_recase_run();
		CHECK(!stat("rl/list", &st) && st.st_mtime == 1);
	}
	/* A full card stops a note half way: the list is as long as before, so
	 * the next line does not join half a one */
	put("rl/list", stays);
	g_short = 10;
	CHECK(card2io_recase_note("rl/a longer name than that.zyperos-rn") == -1);
	g_short = -1;
	CHECK(holds("rl/list", stays) && size_of_list("rl/list") == (long)strlen(stays));
	/* Cut after the last line was marked and before the list went */
	put("rl/list", "rl/done.zyperos-rn\n");
	card2io_recase_run();
	CHECK(gone("rl/list"));
	card2io_recase_list(NULL);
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

	g_from = NULL;
	g_fail = 0;
	g_n = 0;
	g_off = true;
	drops();
	recases();
	aparts();
	once();
	backs();
	follows();
	tells();
	many();
	cut_renames();
	many_renames();
	no_room();
	plain_list();
	in_place();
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
