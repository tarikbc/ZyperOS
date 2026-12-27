/* SPDX-License-Identifier: GPL-3.0-only */
/* See card2io.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "card2io.h"
#include "leftover.h"
#include "pathat.h"
#include "safemove.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Written once at start, before any thread; read only after */
static char   g_mount[256];
static size_t g_mount_n;

void card2io_mount(const char *mount)
{
	size_t n = mount ? strlen(mount) : 0;

	while (n > 1 && mount[n - 1] == '/') n--;
	if (n == 0 || n >= sizeof g_mount) {
		g_mount[0] = '\0';
		g_mount_n = 0;
		return;
	}
	memcpy(g_mount, mount, n);
	g_mount[n] = '\0';
	g_mount_n = n;
}

const char *card2io_rel(const char *path)
{
	if (!g_mount_n || !path || strncmp(path, g_mount, g_mount_n)) return NULL;
	if (path[g_mount_n] == '/') return path + g_mount_n + 1;
	return path[g_mount_n] ? NULL : path + g_mount_n;
}

/* The mount's descriptor, closed by the caller with done() */
static int root_open(void)
{
	return at_root(g_mount);
}

/* Closes the root and hands back r with the errno the call left */
static int done(int root, int r)
{
	int err = errno;

	close(root);
	errno = err;
	return r;
}

int card2io_open(const char *path, int flags, mode_t mode)
{
	const char *rel = card2io_rel(path);
	int root;

	if (!rel) return open(path, flags, mode);
	if ((root = root_open()) < 0) return -1;
	return done(root, at_open(root, rel, flags, mode));
}

FILE *card2io_fopen_new(const char *path)
{
	int fd = card2io_open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666), err;
	FILE *f;

	if (fd < 0) return NULL;
	if (!(f = fdopen(fd, "wb"))) {
		err = errno;
		close(fd);
		errno = err;
	}
	return f;
}

FILE *card2io_fopen(const char *path, const char *mode)
{
	int flags, fd;
	FILE *f;

	if (!card2io_rel(path)) return fopen(path, mode);
	switch (mode[0]) {
	case 'r': flags = O_RDONLY; break;
	case 'w': flags = O_WRONLY | O_CREAT | O_TRUNC; break;
	case 'a': flags = O_WRONLY | O_CREAT | O_APPEND; break;
	default: errno = EINVAL; return NULL;
	}
	if (strchr(mode, '+')) flags = (flags & ~(O_RDONLY | O_WRONLY)) | O_RDWR;
	if ((fd = card2io_open(path, flags, 0666)) < 0) return NULL;
	if (!(f = fdopen(fd, mode))) {
		int err = errno;

		close(fd);
		errno = err;
	}
	return f;
}

DIR *card2io_opendir(const char *path)
{
	const char *rel = card2io_rel(path);
	int root, fd;
	DIR *d;

	if (!rel) return opendir(path);
	if ((root = root_open()) < 0) return NULL;
	if ((fd = done(root, at_dir(root, rel, false))) < 0) return NULL;
	if (!(d = fdopendir(fd))) {
		int err = errno;

		close(fd);
		errno = err;
	}
	return d;
}

int card2io_stat(const char *path, struct stat *st)
{
	const char *rel = card2io_rel(path);
	int root;

	if (!rel) return stat(path, st);
	if ((root = root_open()) < 0) return -1;
	return done(root, at_lstat(root, rel, st));
}

int card2io_lstat(const char *path, struct stat *st)
{
	const char *rel = card2io_rel(path);
	int root;

	if (!rel) return lstat(path, st);
	if ((root = root_open()) < 0) return -1;
	return done(root, at_lstat(root, rel, st));
}

int card2io_access(const char *path, int mode)
{
	struct stat st;

	if (!card2io_rel(path)) return access(path, mode);
	if (card2io_lstat(path, &st) != 0) return -1;
	if (S_ISLNK(st.st_mode)) {
		errno = ELOOP;
		return -1;
	}
	return 0;
}

static int parent_fd(const char *path, const char **leaf);

/* A path with a folder that parent_fd can open */
static bool in_folder(const char *path)
{
	const char *slash = strrchr(path, '/');

	return slash && slash != path;
}

/* One of two names on one data is never removed or replaced: freeing it
 * would free the kept one's (leftover_apart_at) */
int card2io_unlinkat(int dir, const char *name, int flags)
{
	int r;

	if (!flags && (r = leftover_apart_at(dir, name))) return r < 0 ? -1 : 0;
	return unlinkat(dir, name, flags);
}

int card2io_unlink(const char *path)
{
	const char *rel = card2io_rel(path);
	int root, r;

	if (in_folder(path) && (r = card2io_apart(path))) return r < 0 ? -1 : 0;
	if (!rel) return unlink(path);
	if ((root = root_open()) < 0) return -1;
	return done(root, at_unlink(root, rel, 0));
}

int card2io_rmdir(const char *path)
{
	const char *rel = card2io_rel(path);
	int root;

	if (!rel) return rmdir(path);
	if ((root = root_open()) < 0) return -1;
	return done(root, at_unlink(root, rel, AT_REMOVEDIR));
}

int card2io_mkdir(const char *path, mode_t mode)
{
	const char *rel = card2io_rel(path), *leaf;
	int root, dir, r;

	if (!rel) return mkdir(path, mode);
	if ((root = root_open()) < 0) return -1;
	if ((dir = done(root, at_parent(root, rel, false, &leaf))) < 0) return -1;
	r = safemove_mkdirat(dir, leaf, mode);
	return done(dir, r);
}

/* card2io_move_at on two paths */
static int move_paths(const char *from, const char *to, bool replace)
{
	const char *lf, *lt;
	int df, dt, r;

	if ((df = parent_fd(from, &lf)) < 0) return SAFEMOVE_NOT;
	if ((dt = parent_fd(to, &lt)) < 0) return done(df, SAFEMOVE_NOT);
	r = card2io_move_at(df, lf, from, dt, lt, to, replace);
	done(dt, 0);
	return done(df, r);
}

int card2io_rename(const char *from, const char *to)
{
	const char *rf = card2io_rel(from), *rt = card2io_rel(to);
	int root;

	if (!rf != !rt) {
		errno = EXDEV;
		return -1;
	}
	if (in_folder(from) && in_folder(to)) return move_paths(from, to, true);
	if (!rf) return safe_rename(from, to);
	if ((root = root_open()) < 0) return -1;
	return done(root, at_rename(root, rf, rt));
}

/* As card2io_rename, but never over a taken name (EEXIST) */
int card2io_rename_new(const char *from, const char *to)
{
	const char *rf = card2io_rel(from), *rt = card2io_rel(to), *lf, *lt;
	int df, dt, root, r = -1, err;

	if (!rf == !rt && in_folder(from) && in_folder(to)) return move_paths(from, to, false);
	if (rf && rt) {
		if ((root = root_open()) < 0) return -1;
		return done(root, at_rename_new(root, rf, rt));
	}
	if (rf || rt) {
		errno = EXDEV;
		return -1;
	}
	if ((df = safemove_folder(from, &lf)) < 0) return -1;
	if ((dt = safemove_folder(to, &lt)) >= 0) r = safemove_new_at(df, lf, dt, lt);
	err = errno;
	close(df);
	if (dt >= 0) close(dt);
	errno = err;
	return r;
}

/* ---- a change of capitals (card2io.h) ------------------------------------ */

#define RECASE ".zyperos-rn"

static char g_recase[PATH_MAX];
/* Held around each writing of the list, and from a line's writing to the
 * rename it is about */
static pthread_mutex_t g_list = PTHREAD_MUTEX_INITIALIZER;
/* The lines card2io_many wrote for this thread, a newline between them */
static _Thread_local char *t_many;
/* How many such writes are open (g_list): their renames are still to be made,
 * so a start's finishing leaves the moves' lines */
static int g_many;
/* card2io_list_full's answer */
static _Thread_local bool t_full;

/* `line`, where it is one of the lines of `set`, or NULL */
static char *listed(char *set, const char *line)
{
	size_t n = strlen(line);

	while (set) {
		if (!strncmp(set, line, n) && (!set[n] || set[n] == '\n')) return set;
		if ((set = strchr(set, '\n'))) set++;
	}
	return NULL;
}

void card2io_recase_list(const char *path)
{
	snprintf(g_recase, sizeof g_recase, "%s", path ? path : "");
}

/* The list is opened as every file a card brings (src/pathat.h): no link
 * followed, a plain file only */
static FILE *list_open(const char *path, int flags, const char *mode)
{
	int fd = open(path, flags | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC, 0666);
	struct stat st;
	FILE *f;

	if (fd < 0) return NULL;
	if (!fstat(fd, &st)) {
		if (!S_ISREG(st.st_mode)) errno = EINVAL;
		else if ((f = fdopen(fd, mode))) return f;
	}
	done(fd, 0);
	return NULL;
}

static int list_note(const char *line)
{
	const char *leaf;
	struct stat st;
	bool ok;
	FILE *f;
	int dir, err;

	if (!*g_recase) return 0;
	if (!(f = list_open(g_recase, O_WRONLY | O_CREAT | O_APPEND, "a"))) {
		t_full = errno == ENOSPC || errno == EDQUOT;
		return -1;
	}
	if (fstat(fileno(f), &st)) {
		err = errno;
		fclose(f);
		errno = err;
		return -1;
	}
	/* dprintf: a write cut short leaves nothing for fclose to add later */
	ok = dprintf(fileno(f), "%s\n", line) > 0 && !fsync(fileno(f));
	err = errno;
	/* The list's own name, when this made it */
	if (ok && (dir = safemove_folder(g_recase, &leaf)) >= 0) {
		ok = !fsync(dir);
		err = errno;
		close(dir);
	}
	/* A note that failed leaves the list as long as it was: half a line would
	 * take the next one with it */
	if (!ok) (void)!ftruncate(fileno(f), st.st_size);
	if (fclose(f) && ok) {
		ok = false;
		err = errno;
	}
	t_full = !ok && (err == ENOSPC || err == EDQUOT);
	errno = err;
	return ok ? 0 : -1;
}

int card2io_recase_note(const char *via)
{
	int r;

	pthread_mutex_lock(&g_list);
	r = list_note(via);
	pthread_mutex_unlock(&g_list);
	return r;
}

/* Whether `name` in `dir` still has the size and time a file had */
static bool is_like(const struct stat *st, long long size, long long mtime)
{
	return S_ISREG(st->st_mode) && (long long)st->st_size == size && (long long)st->st_mtime == mtime;
}

/* A line with tabs: a kept name, the name in its folder that it was moved
 * from for a rename over that one, and the size and time the file had. The
 * name still free: the rename failed or was cut, and `finish` gives the file
 * back, unless what has the kept name by then is not that file.
 * A start's pass calls this, or card2io_rename_new, with g_list held. That
 * does not lock it again only while the `from` is a kept name or a capitals'
 * second name, which take no line (takes_line) */
static bool back_stays(const char *line, bool finish)
{
	char kept[PATH_MAX], folder[PATH_MAX], name[PATH_MAX], leaf[NAME_MAX + 1], *slash;
	long long size, mtime;
	const char *tab = strchr(line, '\t'), *end = strchr(tab + 1, '\t');
	struct stat st, k;

	if ((size_t)(tab - line) >= sizeof kept || !end || (size_t)(end - tab - 1) >= sizeof leaf ||
	    sscanf(end, "\t%lld\t%lld", &size, &mtime) != 2) return false;
	memcpy(kept, line, (size_t)(tab - line));
	kept[tab - line] = '\0';
	memcpy(leaf, tab + 1, (size_t)(end - tab - 1));
	leaf[end - tab - 1] = '\0';
	memcpy(folder, kept, (size_t)(tab - line) + 1);
	if (strchr(leaf, '/') || !(slash = strrchr(folder, '/'))) return false;
	*slash = '\0';
	if (snprintf(name, sizeof name, "%s/%s", folder, leaf) >= (int)sizeof name) return false;
	if (card2io_lstat(folder, &st)) return true;   /* its card is not in */
	if (card2io_lstat(kept, &k)) return errno != ENOENT;
	/* The rename was made, or a file made since has the name */
	if (!card2io_lstat(name, &st)) return false;
	if (errno != ENOENT || !finish) return true;
	return is_like(&k, size, mtime) && card2io_rename_new(kept, name) < 0;
}

/* Whether `a` in `da` and `b` in `db` are one file (capitals the card takes
 * for one name): 1, 0, or -1 (errno) when a name cannot be opened. Both are
 * held open for the two numbers: vfat and exFAT number a file as they read it
 * in, find one in use again by its place in the folder (fat_iget, exfat_iget),
 * and may give another number once it has been let go */
static int one_file(int da, const char *a, int db, const char *b)
{
	struct stat x, y;
	int fa = openat(da, a, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC), fb, r = -1;

	if (fa < 0) return -1;
	if ((fb = openat(db, b, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC)) < 0) return done(fa, -1);
	if (!fstat(fa, &x) && !fstat(fb, &y)) r = x.st_ino == y.st_ino && x.st_dev == y.st_dev;
	done(fb, 0);
	return done(fa, r);
}

/* Whether `a` in `da` and `b` in `db`, of one size, start and end alike: two
 * names on one data do, and two files that only share size and time do not. 1, 0, or
 * -1 (errno) when that is not known */
static int alike(int da, const char *a, int db, const char *b, off_t size)
{
	char x[4096], y[4096];
	size_t n = size < (off_t)sizeof x ? (size_t)size : sizeof x;
	int fa = openat(da, a, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC), fb, r = -1;

	if (fa < 0) return -1;
	if ((fb = openat(db, b, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC)) < 0) return done(fa, -1);
	if (pread(fa, x, n, 0) == (ssize_t)n && pread(fb, y, n, 0) == (ssize_t)n) {
		r = !memcmp(x, y, n);
		if (r && pread(fa, x, n, size - (off_t)n) == (ssize_t)n && pread(fb, y, n, size - (off_t)n) == (ssize_t)n)
			r = !memcmp(x, y, n);
		else if (r)
			r = -1;
	}
	done(fb, 0);
	return done(fa, r);
}

static _Thread_local void (*t_told)(void *ctx, const char *path);
static _Thread_local void *t_ctx;

void card2io_tell(void (*fn)(void *ctx, const char *path), void *ctx)
{
	t_told = fn;
	t_ctx = ctx;
}

/* `name`, beside the file at `path`, was renamed away */
static void tell(const char *path, const char *name)
{
	const char *slash = strrchr(path, '/');
	char old[PATH_MAX];

	if (t_told && slash &&
	    snprintf(old, sizeof old, "%.*s/%s", (int)(slash - path), path, name) < (int)sizeof old)
		t_told(t_ctx, old);
}

/* The kept names of the folders a start's pass has read, so that the lines of
 * one folder read it once (g_list). Each folder stays open: vfat and exFAT
 * number one in use the same each time it is found. A kept name the pass makes
 * is added; one that has gone is found gone when it is asked for */
typedef struct { DIR *d; dev_t dev; ino_t ino; char **name; size_t n, cap; } kept_dir;
static kept_dir g_read[16];
static int g_nread;
static bool g_passing;

static void kept_forget(void)
{
	while (g_nread) {
		kept_dir *k = &g_read[--g_nread];

		while (k->n) free(k->name[--k->n]);
		free(k->name);
		closedir(k->d);
	}
}

static bool kept_add(kept_dir *k, const char *name)
{
	if (k->n == k->cap) {
		size_t cap = k->cap ? 2 * k->cap : 64;
		char **p = realloc(k->name, cap * sizeof *p);

		if (!p) return false;
		k->name = p;
		k->cap = cap;
	}
	return (k->name[k->n] = strdup(name)) && ++k->n;
}

/* The folder at `dir` among those read, or NULL */
static kept_dir *kept_known(int dir)
{
	struct stat st;

	if (!g_nread || fstat(dir, &st)) return NULL;
	for (int i = 0; i < g_nread; i++)
		if (g_read[i].dev == st.st_dev && g_read[i].ino == st.st_ino) return &g_read[i];
	return NULL;
}

/* leftover_numbers, from the folder as this pass read it */
static int numbers(int dir, const char *name, unsigned char *taken)
{
	kept_dir *k = g_passing ? kept_known(dir) : NULL;
	char owner[NAME_MAX + 1];
	struct dirent *e;
	struct stat st;
	int fd, err;

	if (!k && g_passing && g_nread < (int)(sizeof g_read / sizeof g_read[0])) {
		k = &g_read[g_nread];
		memset(k, 0, sizeof *k);
		fd = openat(dir, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
		if (fd < 0) return -1;
		if (fstat(fd, &st) || !(k->d = fdopendir(fd))) return done(fd, -1);
		k->dev = st.st_dev;
		k->ino = st.st_ino;
		g_nread++;
		while ((errno = 0, e = readdir(k->d)))
			if (leftover_kept_of(e->d_name, owner, sizeof owner) && !kept_add(k, e->d_name)) break;
		if ((err = errno)) {
			kept_forget();
			errno = err;
			return -1;
		}
	}
	if (!k) return leftover_numbers(dir, name, taken);
	for (size_t i = 0; i < k->n; i++) leftover_mark(k->name[i], name, taken);
	return 0;
}

/* The kept names of `from`'s own numbering (`numbered`: of the .<n> form) that
 * hold the file of that size and time, to kept names of `to`'s. False when one
 * could not go */
static bool kept_move(int fdir, const char *from, const char *path, bool numbered, int tdir, const char *to,
                      long long size, long long mtime)
{
	unsigned char taken[LEFTOVER_KEPT_MAX / 8 + 1] = { 0 };
	char kept[NAME_MAX + 1], next[NAME_MAX + 1];
	kept_dir *read;
	struct stat k;
	bool all = true;
	int i, r;

	if (numbers(fdir, numbered ? NULL : from, taken)) return false;
	for (i = 1; i <= LEFTOVER_KEPT_MAX; i++) {
		if (!(taken[i / 8] & 1 << i % 8) ||
		    !leftover_nth_name(kept, sizeof kept, numbered ? NULL : from, i)) continue;
		if (fstatat(fdir, kept, &k, AT_SYMLINK_NOFOLLOW)) {
			if (errno != ENOENT) return false;
			continue;
		}
		if (!is_like(&k, size, mtime)) continue;
		if (!leftover_free_name(tdir, to, next, sizeof next) &&
		    (errno != ENAMETOOLONG || !leftover_free_name(tdir, NULL, next, sizeof next))) return false;
		if ((r = safemove_new_at(fdir, kept, tdir, next)) == SAFEMOVE_NOT) return false;
		tell(path, kept);
		if ((read = kept_known(tdir)) && !kept_add(read, next)) kept_forget();
		/* Moved and not written out: a cut could put it back */
		if (r != SAFEMOVE_DONE) all = false;
	}
	return all;
}

/* What was `from` in `fdir` is `to` in `tdir`: the kept names of `from`'s that
 * may share its data follow. Both names there is a cut inside the rename, and
 * `from` is kept aside. Whether nothing is left to do */
static bool kept_follow(int fdir, const char *from, const char *path, int tdir, const char *to,
                        long long size, long long mtime)
{
	char name[NAME_MAX + 1];
	struct stat f, t;
	int r;

	/* Not renamed: they are still `from`'s */
	if (fstatat(tdir, to, &t, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT;
	if (!is_like(&t, size, mtime)) return true;
	if (!fstatat(fdir, from, &f, AT_SYMLINK_NOFOLLOW)) {
		/* One file under two spellings the card takes for one (accents): it
		 * keeps its name, and its kept names are found by either */
		if (!is_like(&f, size, mtime)) return true;
		if ((r = one_file(fdir, from, tdir, to))) return r > 0;
		/* Not on one data: the rename never ran */
		if ((r = alike(fdir, from, tdir, to, (off_t)size)) <= 0) return !r;
		r = leftover_spare_at(fdir, from, tdir, to);
		kept_forget();   /* a kept name this did not add */
		if (r < 0) return false;
	} else if (errno != ENOENT) return false;
	/* A name short enough for the suffix has its own; one that is not, past
	 * some number, the numbered form */
	if (leftover_nth_name(name, sizeof name, from, 1) && !kept_move(fdir, from, path, false, tdir, to, size, mtime))
		return false;
	return leftover_nth_name(name, sizeof name, from, LEFTOVER_KEPT_MAX) ||
	       kept_move(fdir, from, path, true, tdir, to, size, mtime);
}

/* A line that begins with a tab: a rename from the first path to the second,
 * of a file of that size and time, that kept names have to follow. `finish`
 * sees to it; the call that wrote it drops it itself */
static bool move_stays(const char *line, bool finish)
{
	char from[PATH_MAX], to[PATH_MAX];
	const char *lf, *lt, *a = line + 1, *b = strchr(a, '\t'), *c = b ? strchr(b + 1, '\t') : NULL;
	long long size, mtime;
	int df, dt;
	bool left;

	if (!c || (size_t)(b - a) >= sizeof from || (size_t)(c - b - 1) >= sizeof to ||
	    sscanf(c, "\t%lld\t%lld", &size, &mtime) != 2) return false;
	if (!finish || g_many) return true;
	memcpy(from, a, (size_t)(b - a));
	from[b - a] = '\0';
	memcpy(to, b + 1, (size_t)(c - b - 1));
	to[c - b - 1] = '\0';
	/* A folder that is not there now: its card is not in */
	if ((df = parent_fd(from, &lf)) < 0) return true;
	if ((dt = parent_fd(to, &lt)) < 0) {
		close(df);
		return true;
	}
	left = !kept_follow(df, lf, from, dt, lt, size, mtime);
	close(df);
	close(dt);
	return left;
}

/* Whether `via`'s line is still wanted; `finish` gives it its new name */
static bool recase_stays(const char *via, bool finish)
{
	char folder[PATH_MAX], name[PATH_MAX], *slash;
	size_t n = strlen(via), s = sizeof RECASE - 1;
	struct stat st;
	int err;

	if (*via == '\t') return move_stays(via, finish);
	if (strchr(via, '\t')) return back_stays(via, finish);
	if (n <= s || n >= sizeof folder || strcmp(via + n - s, RECASE)) return false;
	memcpy(folder, via, n + 1);
	if (!(slash = strrchr(folder, '/'))) return false;
	*slash = '\0';
	if (card2io_lstat(folder, &st)) return true;   /* its card is not in */
	if (card2io_lstat(via, &st)) return errno != ENOENT;
	if (!finish) return true;
	snprintf(name, sizeof name, "%.*s", (int)(n - s), via);
	if (card2io_rename_new(via, name) >= 0) return false;
	if (errno != EEXIST) return true;
	/* Taken: by a file made since, and both stay, or by the same data after a
	 * cut inside one of the two renames. Then the second name is kept aside
	 * (src/leftover.h). A folder's two cannot be told apart */
	err = card2io_spare(via, name);
	kept_forget();   /* a kept name it may have made */
	return err < 0;
}

/* The start's pass over the list; with `finish` false no name is given back,
 * and the lines of `drop`, this run's own, go. A line that is done gets a NUL
 * for its first byte, which no line begins with. What is done after the last
 * line that waits is cut off, and with none waiting the list is removed. It is
 * never written as a second file renamed onto it (src/leftover.h) */
static void list_read(bool finish, char *drop)
{
	char line[2 * PATH_MAX + 64];
	bool marked = false, unread;
	long at = 0, kept = 0, next = 0;   /* kept: the end of the last line that waits */
	FILE *f;

	if (!*g_recase || !(f = list_open(g_recase, O_RDWR, "r+"))) return;
	g_passing = finish;
	for (; fgets(line, sizeof line, f); at = next) {
		size_t n = strlen(line);

		next = ftell(f);
		/* No newline: cut as it was written, before anything was renamed.
		 * Cut off with the rest, so that no later line joins it */
		if (feof(f)) break;
		if (!n) continue;   /* done before */
		line[n - 1] = '\0';
		if (((drop && listed(drop, line)) || !recase_stays(line, finish)) &&
		    pwrite(fileno(f), "", 1, at) == 1) marked = true;
		else kept = next;
	}
	g_passing = false;
	kept_forget();
	unread = ferror(f);
	if (!unread && kept) {
		/* Only where something changed. A cut can take back a mark or the new
		 * end: the next pass makes them */
		if (kept < next) (void)!ftruncate(fileno(f), kept);
		if (marked) (void)!fsync(fileno(f));
	}
	fclose(f);
	if (!unread && !kept) unlink(g_recase);
}

static void recase_read(bool finish)
{
	pthread_mutex_lock(&g_list);
	list_read(finish, NULL);
	pthread_mutex_unlock(&g_list);
}

void card2io_recase_forget(void)
{
	recase_read(false);
}

void card2io_recase_run(void)
{
	recase_read(true);
}

/* Whether `name` in `dir` may have to move aside before a rename over it: it
 * has a first kept name beside it. The name it would move to in `kept`, as
 * leftover_spare_at picks it. 1, 0, or -1 (errno) when that is not known */
static int has_kept(int dir, const char *name)
{
	char first[NAME_MAX + 1];
	struct stat st;

	if (!leftover_nth_name(first, sizeof first, name, 1) &&
	    (errno != ENAMETOOLONG || !leftover_nth_name(first, sizeof first, NULL, 1))) return -1;
	if (fstatat(dir, first, &st, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT ? 0 : -1;
	return 1;
}

static int may_move(int dir, const char *name, char *kept, size_t n)
{
	int r = has_kept(dir, name);

	if (r <= 0) return r;
	if (!leftover_free_name(dir, name, kept, n) &&
	    (errno != ENAMETOOLONG || !leftover_free_name(dir, NULL, kept, n))) return -1;
	return 1;
}

/* card2io_replace_at with the list's lock held */
static int replace_locked(int fdir, const char *from, int dir, const char *name, const char *path)
{
	char kept[NAME_MAX + 1], line[PATH_MAX + NAME_MAX + 3];
	const char *slash = strrchr(path, '/');
	struct stat f, t, k;
	int fd, r, moved = 0, err;

	/* A name seen free is taken only while it is: File Transfer or Sync can
	 * put a file there meanwhile */
	if (fstatat(dir, name, &t, AT_SYMLINK_NOFOLLOW))
		return errno == ENOENT ? safemove_new_at(fdir, from, dir, name) : SAFEMOVE_NOT;
	if (fstatat(fdir, from, &f, AT_SYMLINK_NOFOLLOW)) return SAFEMOVE_NOT;
	if (!S_ISREG(t.st_mode)) return safemove_at(fdir, from, dir, name);
	/* The same file under other capitals frees nothing */
	if (S_ISREG(f.st_mode) && (r = one_file(fdir, from, dir, name)))
		return r > 0 ? safemove_at(fdir, from, dir, name) : SAFEMOVE_NOT;
	if ((r = may_move(dir, name, kept, sizeof kept)) <= 0)
		return r ? SAFEMOVE_NOT : safemove_at(fdir, from, dir, name);
	/* Its line is one kept path and one name, tab between */
	if (strpbrk(path, "\t\n")) {
		errno = EINVAL;
		return SAFEMOVE_NOT;
	}
	/* The name is free from the move to the rename: what takes it is whole
	 * on the card before that */
	if (S_ISREG(f.st_mode)) {
		if ((fd = openat(fdir, from, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC)) < 0) return SAFEMOVE_NOT;
		r = SAFEMOVE_FSYNC(fd);
		if (done(fd, r)) return SAFEMOVE_NOT;
	}
	if (snprintf(line, sizeof line, "%.*s/%s\t%s\t%lld\t%lld", (int)(slash - path), path, kept, name,
	             (long long)t.st_size, (long long)t.st_mtime) >= (int)sizeof line) {
		errno = ENAMETOOLONG;
		return SAFEMOVE_NOT;
	}
	r = SAFEMOVE_NOT;
	/* Written down before the move, for a cut from here to the rename */
	if (!list_note(line) && (moved = leftover_apart_at(dir, name)) >= 0)
	{
		/* Looked at again: moved aside or gone, the name is free */
		bool fresh = moved > 0 || (fstatat(dir, name, &k, AT_SYMLINK_NOFOLLOW) && errno == ENOENT);

		r = fresh ? safemove_new_at(fdir, from, dir, name) : safemove_at(fdir, from, dir, name);
	}
	err = errno;
	/* The rename failed: the old file takes its name back. Where that fails
	 * too, the name stays free and the line has the next start do it */
	if (r == SAFEMOVE_NOT && moved > 0) {
		/* Not where it was picked to go: what has that name stays there */
		if (fstatat(dir, kept, &k, AT_SYMLINK_NOFOLLOW) || !is_like(&k, t.st_size, t.st_mtime))
			fprintf(stderr, "card: %s stays under a kept name\n", path);
		else if (safemove_new_at(dir, kept, dir, name) == SAFEMOVE_NOT)
			fprintf(stderr, "card: %s is under its kept name until the next start: %s\n", path, strerror(errno));
	}
	/* A rename not written out may be lost in a cut, so its line stays */
	if (r != SAFEMOVE_UNSYNCED) list_read(false, NULL);
	errno = err;
	return r;
}

int card2io_replace_at(int fdir, const char *from, int dir, const char *name, const char *path)
{
	int r, err;

	t_full = false;
	/* Held from the pick of the kept name, so that no other replace takes it */
	pthread_mutex_lock(&g_list);
	r = replace_locked(fdir, from, dir, name, path);
	err = errno;
	pthread_mutex_unlock(&g_list);
	errno = err;
	return r;
}

/* The second names a writer gives a file's data before its own: a cut inside
 * that rename leaves them on the file's data */
static const char *const OWN_LEFT[] = { ".part", ".tmp", ".new", ".zyperos-new", ".pick", ".swap", ".sgdb", ".snap" };

/* The leftover `left` of `name`'s, kept aside when it is on `name`'s own data:
 * 1, or 0 when it is not, or -1 when that is not known or it could not be moved */
static int judge(int dir, const char *left, const char *name, const struct stat *f)
{
	struct stat l;
	int r;

	if (fstatat(dir, left, &l, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT ? 0 : -1;
	if (!S_ISREG(l.st_mode) || l.st_size != f->st_size || l.st_mtime != f->st_mtime) return 0;
	if ((r = alike(dir, left, dir, name, f->st_size)) <= 0) return r;
	return leftover_spare_at(dir, left, dir, name);
}

/* The list's line for a rename of the file `f` is */
static bool move_line(char *line, size_t n, const char *from, const char *to, const struct stat *f)
{
	if (snprintf(line, n, "\t%s\t%s\t%lld\t%lld", from, to, (long long)f->st_size, (long long)f->st_mtime) < (int)n)
		return true;
	errno = ENAMETOOLONG;
	return false;
}

/* Whether a rename of `from` to `to` is one a line is for: a file with bytes,
 * which a cut inside the rename can leave under both names, and not a kept
 * one */
static bool takes_line(const char *from, const char *to, const struct stat *f)
{
	size_t s = sizeof RECASE - 1, n = strlen(from), m = strlen(to);
	char owner[NAME_MAX + 1];
	const char *leaf = strrchr(from, '/');

	leaf = leaf ? leaf + 1 : from;
	return S_ISREG(f->st_mode) && f->st_size && !leftover_kept_of(leaf, owner, sizeof owner) &&
	       (n <= s || strcmp(from + n - s, RECASE)) && (m <= s || strcmp(to + m - s, RECASE));
}

/* Whether the rename is written down: takes_line, and not a change of
 * capitals, which is one name to the card */
static bool written_down(int fdir, const char *from, int tdir, const char *to, const struct stat *f)
{
	struct stat a, b;

	if (!takes_line(from, to, f)) return false;
	return strcasecmp(from, to) || fstat(fdir, &a) || fstat(tdir, &b) || a.st_ino != b.st_ino || a.st_dev != b.st_dev;
}

int card2io_many(const char *const *from, const char *const *to, int n)
{
	char line[2 * PATH_MAX + 64], *set = NULL;
	struct stat f, t;
	size_t len = 0;
	FILE *s;
	bool ok = true;
	int i, err;

	t_full = false;
	if (!(s = open_memstream(&set, &len))) return -1;
	for (i = 0; ok && i < n; i++) {
		/* A `to` that is taken, or not known to be free: that rename, if it
		 * is made, writes its own line. A line that waited here would read
		 * as a rename cut short */
		if (strpbrk(from[i], "\t\n") || strpbrk(to[i], "\t\n") || card2io_lstat(from[i], &f) ||
		    !card2io_lstat(to[i], &t) || errno != ENOENT || !takes_line(from[i], to[i], &f)) continue;
		ok = move_line(line, sizeof line, from[i], to[i], &f) && fprintf(s, "%s%s", ftell(s) ? "\n" : "", line) > 0;
	}
	err = errno;
	if (fclose(s) && ok) {
		ok = false;
		err = errno;
	}
	if (ok && len) {
		pthread_mutex_lock(&g_list);
		ok = !list_note(set);
		err = errno;
		if (ok) g_many++;
		pthread_mutex_unlock(&g_list);
		if (ok) t_many = set;
	}
	if (t_many != set) free(set);
	errno = err;
	return ok ? 0 : -1;
}

bool card2io_list_full(void)
{
	return t_full;
}

void card2io_many_done(void)
{
	int err = errno;

	if (t_many) {
		pthread_mutex_lock(&g_list);
		g_many--;
		list_read(false, t_many);
		pthread_mutex_unlock(&g_list);
		free(t_many);
		t_many = NULL;
	}
	errno = err;
}

int card2io_move_at(int fdir, const char *from, const char *from_path, int tdir, const char *to,
                    const char *to_path, bool replace)
{
	char line[2 * PATH_MAX + 64], left[NAME_MAX + 16], *mine;
	bool whole;
	struct stat f;
	size_t i;
	int r, err, kept;

	t_full = false;
	if (fstatat(fdir, from, &f, AT_SYMLINK_NOFOLLOW) || !written_down(fdir, from, tdir, to, &f))
		return replace ? card2io_replace_at(fdir, from, tdir, to, to_path) : safemove_new_at(fdir, from, tdir, to);
	/* Judged while the file has its name: after the rename nothing would know
	 * whose a leftover is */
	for (i = 0; i < sizeof OWN_LEFT / sizeof OWN_LEFT[0]; i++)
		if (snprintf(left, sizeof left, "%s%s", from, OWN_LEFT[i]) <= NAME_MAX) {
			if ((r = judge(fdir, left, from, &f)) < 0) return SAFEMOVE_NOT;
			if (r) tell(from_path, left);
		}
	/* Whether there are kept names to follow. The line is written either way:
	 * a cut inside the rename leaves two names on one data, with kept ones or
	 * none */
	if ((kept = has_kept(fdir, from)) < 0) return SAFEMOVE_NOT;
	/* A line cannot hold such a path, and vfat and exFAT, where a cut leaves
	 * two names on one data, take no such name */
	if (strpbrk(from_path, "\t\n") || strpbrk(to_path, "\t\n"))
		return replace ? card2io_replace_at(fdir, from, tdir, to, to_path) : safemove_new_at(fdir, from, tdir, to);
	if (!move_line(line, sizeof line, from_path, to_path, &f)) return SAFEMOVE_NOT;
	pthread_mutex_lock(&g_list);
	r = SAFEMOVE_NOT;
	/* Written down first, here or by card2io_many: a cut at any step from
	 * here, the next start finishes */
	if ((mine = listed(t_many, line)) || !list_note(line)) {
		r = replace ? replace_locked(fdir, from, tdir, to, to_path) : safemove_new_at(fdir, from, tdir, to);
		err = errno;
		/* Nothing renamed, or everything followed. A rename not written out
		 * may be lost in a cut: the next start looks */
		whole = r == SAFEMOVE_NOT || (r == SAFEMOVE_DONE && (!kept ||
		        kept_follow(fdir, from, from_path, tdir, to, (long long)f.st_size, (long long)f.st_mtime)));
		/* card2io_many's go together at the end; one that must stay is no
		 * longer among them */
		if (mine) {
			if (!whole) *mine = '-';
		} else if (whole) list_read(false, line);
		errno = err;
	}
	err = errno;
	pthread_mutex_unlock(&g_list);
	errno = err;
	return r;
}

bool card2io_copy(const char *from, const char *to)
{
	char buf[64 * 1024];
	int in = card2io_open(from, O_RDONLY, 0), out;
	bool ok = in >= 0;
	ssize_t n;

	if (!ok) return false;
	if ((out = card2io_open(to, O_WRONLY | O_CREAT | O_EXCL, 0644)) < 0) {
		close(in);
		return false;
	}
	while (ok && (n = read(in, buf, sizeof buf)) != 0) {
		const char *p = buf;

		if (n < 0) {
			ok = errno == EINTR;
			continue;
		}
		while (ok && n > 0) {
			ssize_t w = write(out, p, (size_t)n);

			if (w < 0) {
				ok = errno == EINTR;
				continue;
			}
			p += w;
			n -= w;
		}
	}
	close(in);
	if (close(out) != 0) ok = false;
	if (!ok) card2io_unlink(to);
	return ok;
}

/* The folder `path` is in, open, and its name in it; on the second card with
 * no link followed */
static int parent_fd(const char *path, const char **leaf)
{
	const char *slash = strrchr(path, '/'), *rel = card2io_rel(path);
	char dir[PATH_MAX];
	int root, fd;

	if (rel) {
		if ((root = root_open()) < 0) return -1;
		fd = at_parent(root, rel, false, leaf);
		done(root, 0);
		return fd;
	}
	if (!slash || slash == path || (size_t)(slash - path) >= sizeof dir) {
		errno = EINVAL;
		return -1;
	}
	memcpy(dir, path, (size_t)(slash - path));
	dir[slash - path] = '\0';
	*leaf = slash + 1;
	return at_root(dir);
}

/* One of src/leftover.h's answers for `left` beside `name`, each in its folder */
static int beside(int (*ask)(int, const char *, int, const char *), const char *left, const char *name)
{
	const char *leaf, *other;
	int dir, ndir, r, err;

	if ((dir = parent_fd(left, &leaf)) < 0) return errno == ENOENT ? 0 : -1;
	if ((ndir = parent_fd(name, &other)) < 0) return done(dir, -1);
	r = ask(dir, leaf, ndir, other);
	err = errno;
	close(ndir);
	close(dir);
	errno = err;
	return r;
}

int card2io_spare(const char *left, const char *name) { return beside(leftover_spare_at, left, name); }
int card2io_drop(const char *left, const char *name) { return beside(leftover_drop_at, left, name); }

int card2io_apart(const char *path)
{
	const char *leaf;
	int dir = parent_fd(path, &leaf);

	if (dir < 0) return errno == ENOENT ? 0 : -1;
	return done(dir, leftover_apart_at(dir, leaf));
}

/* One folder for card2io_give_back, its descriptor closed here. No link is
 * followed */
static int give_back_in(int dir, int depth)
{
	DIR *d = fdopendir(dir);
	struct dirent *e;
	char name[NAME_MAX + 1];
	int n = 0;

	if (!d) {
		close(dir);
		return 0;
	}
	while ((e = readdir(d))) {
		struct stat st;
		int sub;

		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		if (leftover_kept_of(e->d_name, name, sizeof name)) {
			if (leftover_return_at(dirfd(d), name) == 1) n++;
			continue;
		}
		if (depth <= 0 || (e->d_type != DT_DIR && e->d_type != DT_UNKNOWN)) continue;
		if (e->d_type == DT_UNKNOWN &&
		    (fstatat(dirfd(d), e->d_name, &st, AT_SYMLINK_NOFOLLOW) || !S_ISDIR(st.st_mode)))
			continue;
		sub = openat(dirfd(d), e->d_name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
		if (sub >= 0) n += give_back_in(sub, depth - 1);
	}
	closedir(d);
	return n;
}

int card2io_give_back(const char *root)
{
	int dir = at_root(root);

	return dir < 0 ? 0 : give_back_in(dir, 32);
}

/* Every file under `dir` that shares its data with a kept name of its own,
 * moved aside, so that deleting the folder frees none of it */
static int apart_under(int dir, int depth)
{
	char owner[NAME_MAX + 1];
	struct dirent *e;
	struct stat st;
	int fd = openat(dir, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC), sub, r = 0, err;
	bool kept = false;
	DIR *d;

	if (fd < 0) return -1;
	if (!(d = fdopendir(fd))) return done(fd, -1);
	/* A folder with no kept name has no file to move aside: one reading, not
	 * a lookup for each file */
	while (!kept && (errno = 0, e = readdir(d))) kept = leftover_kept_of(e->d_name, owner, sizeof owner);
	if (!kept && errno) r = -1;
	rewinddir(d);
	while (!r && (errno = 0, e = readdir(d))) {
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..") ||
		    leftover_kept_of(e->d_name, owner, sizeof owner)) continue;
		if (fstatat(dir, e->d_name, &st, AT_SYMLINK_NOFOLLOW)) r = errno == ENOENT ? 0 : -1;
		else if (S_ISDIR(st.st_mode)) {
			if (!depth || (sub = openat(dir, e->d_name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)) < 0) r = -1;
			else r = done(sub, apart_under(sub, depth - 1));
		} else if (kept && leftover_apart_at(dir, e->d_name) < 0) r = -1;
	}
	if (!r && errno) r = -1;
	err = errno;
	closedir(d);
	errno = err;
	return r;
}

int card2io_lift_at(int top, int dir)
{
	return apart_under(dir, 32) ? -1 : leftover_lift_at(top, dir);
}

int card2io_lift(const char *folder, const char *top)
{
	const char *rel = card2io_rel(folder);
	int up, dir, r = -1;

	if (rel) {
		if ((up = root_open()) < 0) return -1;
		dir = at_open(up, rel, O_RDONLY | O_DIRECTORY, 0);
	} else {
		if ((up = open(top, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) < 0) return -1;
		dir = open(folder, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
	}
	if (dir >= 0) {
		r = card2io_lift_at(up, dir);
		close(dir);
	}
	close(up);
	return r;
}

bool card2io_place(const char *got, const char *part, const char *dest)
{
	int r;

	if (!card2io_rel(dest) || card2io_rel(got)) return card2io_rename(got, dest) == 0;
	if (card2io_drop(part, dest)) return false;
	if (!card2io_copy(got, part)) return false;
	if ((r = card2io_rename(part, dest)) < 0) {
		card2io_unlink(part);
		return false;
	}
	unlink(got);
	return !r;
}

const char *card2io_landing(const char *dest, const char *ram)
{
	return card2io_rel(dest) ? ram : dest;
}

int card2io_rename_out(const char *from, const char *to)
{
	const char *rf = card2io_rel(from), *rt = card2io_rel(to);

	if (!rf != !rt) {
		errno = EXDEV;
		return -1;
	}
	if (in_folder(from) && in_folder(to)) return move_paths(from, to, true);
	return card2io_rename(from, to);
}

int card2io_place_new(const char *got, const char *part, const char *dest)
{
	bool over = card2io_rel(dest) && !card2io_rel(got);
	int r;

	/* card2io_list_full then answers for this call alone, also where it fails
	 * before a rename */
	t_full = false;
	if (over && (card2io_drop(part, dest) || !card2io_copy(got, part))) return -1;
	r = card2io_rename_new(over ? part : got, dest);
	if (r == SAFEMOVE_NOT) {
		r = errno == EEXIST ? 0 : -1;
		if (over) card2io_unlink(part);
		return r;
	}
	if (over) unlink(got);
	return r == SAFEMOVE_DONE ? 1 : -1;
}

int card2io_aside(const char *path, char *out, size_t n)
{
	const char *leaf;
	char kept[NAME_MAX + 1];
	int dir = parent_fd(path, &leaf);

	if (dir < 0) return -1;
	/* src/leftover.h's names for what no sweep looks at */
	if (!leftover_free_name(dir, leaf, kept, sizeof kept) &&
	    (errno != ENAMETOOLONG || !leftover_free_name(dir, NULL, kept, sizeof kept)))
		return done(dir, -1);
	if (snprintf(out, n, "%.*s%s", (int)(strlen(path) - strlen(leaf)), path, kept) >= (int)n) {
		errno = ENAMETOOLONG;
		return done(dir, -1);
	}
	return done(dir, safemove_new_at(dir, leaf, dir, kept) < 0 ? -1 : 0);
}
