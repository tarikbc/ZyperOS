/* SPDX-License-Identifier: GPL-3.0-only */
/* See pathat.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "pathat.h"
#include "safemove.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>     /* renameat */
#include <string.h>
#include <unistd.h>

#define AT_DIR_FLAGS (O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)

int at_root(const char *root)
{
	return open(root, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
}

/* The next part of a path: its start and length, *p moved past it; 0 at
 * the end. "" and "." parts are skipped. */
static size_t next_part(const char **p, const char **part)
{
	for (;;) {
		const char *s = *p, *e;
		size_t n;

		while (*s == '/') s++;
		if (!*s) {
			*p = s;
			return 0;
		}
		e = strchr(s, '/');
		n = e ? (size_t)(e - s) : strlen(s);
		*p = s + n;
		if (n == 1 && s[0] == '.') continue;
		*part = s;
		return n;
	}
}

/* One part opened as a folder from `dir`, made first with `make` */
static int step(int dir, const char *name, bool make)
{
	int fd = openat(dir, name, AT_DIR_FLAGS);

	if (fd < 0 && errno == ENOENT && make) {
		if (mkdirat(dir, name, 0755) < 0 && errno != EEXIST) return -1;
		fd = openat(dir, name, AT_DIR_FLAGS);
	}
	/* O_NOFOLLOW on the last part gives ELOOP for a link; some systems
	 * give ENOTDIR with O_DIRECTORY first: a link is said the same way */
	if (fd < 0 && errno == ENOTDIR) {
		struct stat st;

		if (!fstatat(dir, name, &st, AT_SYMLINK_NOFOLLOW) && S_ISLNK(st.st_mode)) errno = ELOOP;
	}
	/* O_DIRECTORY opens only a folder (a FIFO or a node is ENOTDIR before
	 * anything is opened); the folder is looked at all the same */
	if (fd >= 0) {
		struct stat st;

		if (fstat(fd, &st) < 0 || !S_ISDIR(st.st_mode)) {
			close(fd);
			errno = ENOTDIR;
			return -1;
		}
	}
	return fd;
}

/* Walks `n` bytes of rel's parts from root_fd: a new descriptor of the
 * folder reached (a duplicate of root_fd for none) */
static int walk(int root_fd, const char *rel, size_t n, bool make)
{
	char name[256];
	const char *p = rel, *part = NULL, *end = rel + n;
	size_t len;
	int dir = fcntl(root_fd, F_DUPFD_CLOEXEC, 0);

	while (dir >= 0 && p < end && (len = next_part(&p, &part))) {
		int next;

		if (part >= end) break;
		if (len == 2 && part[0] == '.' && part[1] == '.') {
			close(dir);
			errno = EPERM;
			return -1;
		}
		if (len >= sizeof name) {
			close(dir);
			errno = ENAMETOOLONG;
			return -1;
		}
		memcpy(name, part, len);
		name[len] = 0;
		next = step(dir, name, make);
		close(dir);
		dir = next;
	}
	return dir;
}

int at_dir(int root_fd, const char *rel, bool make)
{
	return walk(root_fd, rel, strlen(rel), make);
}

int at_parent(int root_fd, const char *rel, bool make, const char **leaf)
{
	const char *p = rel, *part = NULL, *last = NULL;
	size_t len, last_len = 0;

	while ((len = next_part(&p, &part))) {
		last = part;
		last_len = len;
	}
	if (!last) {
		errno = EINVAL;
		return -1;
	}
	if (last_len == 2 && last[0] == '.' && last[1] == '.') {
		errno = EPERM;
		return -1;
	}
	if (last[last_len]) {
		/* a trailing '/' after the last part: the name ends there */
		errno = EINVAL;
		return -1;
	}
	*leaf = last;
	return walk(root_fd, rel, (size_t)(last - rel), make);
}

int at_open(int root_fd, const char *rel, int flags, mode_t mode)
{
	const char *leaf;
	int dir = at_parent(root_fd, rel, false, &leaf), fd, err;
	struct stat st;

	if (dir < 0) return -1;
	/* O_NONBLOCK: a FIFO under a game's name would hold the open for
	 * ever; whatever it is, it is looked at before it is used */
	fd = openat(dir, leaf, flags | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK, mode);
	err = errno;
	close(dir);
	if (fd < 0) {
		errno = err;
		return -1;
	}
	/* only a plain file: never a device node (a block device with the
	 * system card's numbers would be the system card, raw), a FIFO or a
	 * socket, which a card from another system can hold */
	if (fstat(fd, &st) < 0 || !S_ISREG(st.st_mode)) {
		close(fd);
		errno = EINVAL;
		return -1;
	}
	if (!(flags & O_NONBLOCK)) {
		int fl = fcntl(fd, F_GETFL);

		if (fl < 0 || fcntl(fd, F_SETFL, fl & ~O_NONBLOCK) < 0) {
			err = errno;
			close(fd);
			errno = err;
			return -1;
		}
	}
	return fd;
}

int at_lstat(int root_fd, const char *rel, struct stat *st)
{
	const char *leaf;
	int dir, r, err;

	if (!*rel || !strcmp(rel, "/") || !strcmp(rel, ".")) return fstat(root_fd, st);
	dir = at_parent(root_fd, rel, false, &leaf);
	if (dir < 0) return -1;
	r = fstatat(dir, leaf, st, AT_SYMLINK_NOFOLLOW);
	err = errno;
	close(dir);
	errno = err;
	return r;
}

int at_unlink(int root_fd, const char *rel, int flags)
{
	const char *leaf;
	int dir = at_parent(root_fd, rel, false, &leaf), r, err;

	if (dir < 0) return -1;
	r = unlinkat(dir, leaf, flags);
	err = errno;
	close(dir);
	errno = err;
	return r;
}

static int rename_in(int root_fd, const char *from, const char *to,
                     int (*move)(int, const char *, int, const char *))
{
	const char *lf, *lt;
	int df = at_parent(root_fd, from, false, &lf), dt, r, err;

	if (df < 0) return -1;
	dt = at_parent(root_fd, to, false, &lt);
	if (dt < 0) {
		err = errno;
		close(df);
		errno = err;
		return -1;
	}
	r = move(df, lf, dt, lt);
	err = errno;
	close(df);
	close(dt);
	errno = err;
	return r;
}

int at_rename(int root_fd, const char *from, const char *to)
{
	return rename_in(root_fd, from, to, safemove_at);
}

int at_rename_new(int root_fd, const char *from, const char *to)
{
	return rename_in(root_fd, from, to, safemove_new_at);
}

bool at_inside(const char *root, const char *rel)
{
	struct stat st;
	int fd = at_root(root);
	bool ok;

	if (fd < 0) return false;
	ok = !at_lstat(fd, rel, &st) && !S_ISLNK(st.st_mode);
	close(fd);
	return ok;
}
