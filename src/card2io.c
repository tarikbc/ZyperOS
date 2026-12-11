/* SPDX-License-Identifier: GPL-3.0-only */
/* See card2io.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "card2io.h"
#include "pathat.h"

#include <errno.h>
#include <fcntl.h>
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

int card2io_unlink(const char *path)
{
	const char *rel = card2io_rel(path);
	int root;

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

int card2io_rename(const char *from, const char *to)
{
	const char *rf = card2io_rel(from), *rt = card2io_rel(to);
	int root;

	if (!rf && !rt) return rename(from, to);
	if (!rf || !rt) {
		errno = EXDEV;
		return -1;
	}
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

bool card2io_place(const char *got, const char *part, const char *dest)
{
	if (!card2io_rel(dest) || card2io_rel(got)) return card2io_rename(got, dest) == 0;
	card2io_unlink(part);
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
