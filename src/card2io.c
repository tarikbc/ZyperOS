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

int card2io_replacing(int fdir, const char *from, int dir, const char *name)
{
	struct stat f, t;
	int fd, r;

	if (fstatat(dir, name, &t, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT ? 0 : -1;
	if (fstatat(fdir, from, &f, AT_SYMLINK_NOFOLLOW)) return -1;
	/* The same file under other capitals frees nothing */
	if (!S_ISREG(t.st_mode) || (f.st_dev == t.st_dev && f.st_ino == t.st_ino)) return 0;
	/* The name is free from the move to the rename: what takes it is whole
	 * on the card before that */
	if (S_ISREG(f.st_mode)) {
		if ((fd = openat(fdir, from, O_RDONLY | O_NOFOLLOW | O_CLOEXEC)) < 0) return -1;
		r = fsync(fd);
		if (done(fd, r)) return -1;
	}
	return leftover_apart_at(dir, name) < 0 ? -1 : 0;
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
	r = mkdirat(dir, leaf, mode);
	return done(dir, r);
}

static int replace_apart(const char *from, const char *to)
{
	const char *lf, *lt;
	int df, dt, r;

	if (!in_folder(from) || !in_folder(to)) return 0;
	if ((dt = parent_fd(to, &lt)) < 0) return errno == ENOENT ? 0 : -1;
	if ((df = parent_fd(from, &lf)) < 0) return done(dt, -1);
	r = card2io_replacing(df, lf, dt, lt);
	done(df, 0);
	return done(dt, r);
}

int card2io_rename(const char *from, const char *to)
{
	const char *rf = card2io_rel(from), *rt = card2io_rel(to);
	int root;

	if (!rf != !rt) {
		errno = EXDEV;
		return -1;
	}
	if (replace_apart(from, to)) return -1;
	if (!rf) return rename(from, to);
	if ((root = root_open()) < 0) return -1;
	return done(root, at_rename(root, rf, rt));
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

bool card2io_place(const char *got, const char *part, const char *dest)
{
	if (!card2io_rel(dest) || card2io_rel(got)) return card2io_rename(got, dest) == 0;
	if (card2io_drop(part, dest)) return false;
	if (!card2io_copy(got, part)) return false;
	if (card2io_rename(part, dest) != 0) {
		card2io_unlink(part);
		return false;
	}
	unlink(got);
	return true;
}

const char *card2io_landing(const char *dest, const char *ram)
{
	return card2io_rel(dest) ? ram : dest;
}

static int rename_out(const char *from, const char *to, bool fresh)
{
	const char *lf, *lt;
	struct stat st;
	int df, dt, r, err;

	if (!card2io_rel(from) != !card2io_rel(to)) {
		errno = EXDEV;
		return -1;
	}
	if ((df = parent_fd(from, &lf)) < 0) return -1;
	if ((dt = parent_fd(to, &lt)) < 0) return done(df, -1);
	r = fresh ? 0 : card2io_replacing(df, lf, dt, lt);
	/* Moved aside there, its name is free, and nobody else's is renamed over */
	if (!r && !fresh) fresh = fstatat(dt, lt, &st, AT_SYMLINK_NOFOLLOW) && errno == ENOENT;
	if (!r) r = fresh ? safemove_new_at(df, lf, dt, lt) : safemove_at(df, lf, dt, lt);
	err = errno;
	close(dt);
	close(df);
	errno = err;
	return r;
}

int card2io_rename_new(const char *from, const char *to)
{
	return rename_out(from, to, true);
}

int card2io_rename_out(const char *from, const char *to)
{
	return rename_out(from, to, false);
}

int card2io_place_new(const char *got, const char *part, const char *dest)
{
	bool over = card2io_rel(dest) && !card2io_rel(got);
	int r;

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
