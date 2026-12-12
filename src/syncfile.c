/* SPDX-License-Identifier: GPL-3.0-only */
/* Sync's whole-file writes on the card (src/syncfile.h) */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include "syncfile.h"

char *syncfile_read(const char *path, size_t max, size_t *n)
{
	FILE *f = fopen(path, "rb");
	char *b;
	long len;

	if (n) *n = 0;
	if (!f) return NULL;
	if (fseek(f, 0, SEEK_END) || (len = ftell(f)) < 0 || (size_t)len > max || fseek(f, 0, SEEK_SET)) {
		fclose(f);
		return NULL;
	}
	if (!(b = malloc((size_t)len + 1))) {
		fclose(f);
		return NULL;
	}
	if (fread(b, 1, (size_t)len, f) != (size_t)len) {
		free(b);
		fclose(f);
		return NULL;
	}
	fclose(f);
	b[len] = '\0';
	if (n) *n = (size_t)len;
	return b;
}

/* `n` bytes into `tmp`, synced, then renamed to `path` */
static bool write_whole(const char *path, const char *tmp, const char *b, size_t n)
{
	int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	size_t done = 0;

	if (fd < 0) return false;
	while (done < n) {
		ssize_t w = write(fd, b + done, n - done);

		if (w < 0 && errno == EINTR) continue;
		if (w <= 0) {
			close(fd);
			unlink(tmp);
			return false;
		}
		done += (size_t)w;
	}
	if (fsync(fd) || close(fd)) {
		unlink(tmp);
		return false;
	}
	if (rename(tmp, path)) {
		unlink(tmp);
		return false;
	}
	return true;
}

int syncfile_write_if_changed(const char *path, const char *text, size_t n)
{
	char tmp[1100];
	size_t had = 0;
	char *old = syncfile_read(path, 64u << 20, &had);
	bool same = old && had == n && !memcmp(old, text, n);

	free(old);
	if (same) return 0;
	/* A name every one of Sync's folders ignores (src/syncfolders.h's
	 * SYNCFOLDERS_IGNORE), so Syncthing never sends a half-written one */
	if (snprintf(tmp, sizeof tmp, "%s.zyperos-new", path) >= (int)sizeof tmp) {
		errno = ENAMETOOLONG;
		return -1;
	}
	return write_whole(path, tmp, text, n) ? 1 : -1;
}

bool syncfile_copy(const char *from, const char *to)
{
	char tmp[1100];
	struct stat st;
	size_t n;
	char *b;
	bool ok;

	if (stat(from, &st) || !(b = syncfile_read(from, (size_t)st.st_size, &n))) return false;
	if (snprintf(tmp, sizeof tmp, "%s.zyperos-new", to) >= (int)sizeof tmp) {
		free(b);
		return false;
	}
	ok = write_whole(to, tmp, b, n);
	free(b);
	if (ok) {
		/* The save's own time, so the copy is as old as what it copies
		 * (Syncthing and Older Saves go by it) */
		struct timeval tv[2] = { { st.st_atime, 0 }, { st.st_mtime, 0 } };

		utimes(to, tv);
	}
	return ok;
}

bool syncfile_mkdirs(const char *path)
{
	char p[1024];
	size_t i;

	if (!path || !path[0] || snprintf(p, sizeof p, "%s", path) >= (int)sizeof p) return false;
	for (i = 1; p[i]; i++) {
		if (p[i] != '/') continue;
		p[i] = '\0';
		if (mkdir(p, 0755) && errno != EEXIST) return false;
		p[i] = '/';
	}
	return !mkdir(p, 0755) || errno == EEXIST;
}
