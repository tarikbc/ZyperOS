/* SPDX-License-Identifier: GPL-3.0-or-later */
/* See luns.h. */
#include "luns.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define P_MAX (PATH_MAX + 64)

static int put(const char *path, const char *text)
{
	int fd = open(path, O_WRONLY | O_CLOEXEC), ok;

	if (fd < 0) return -1;
	ok = write(fd, text, strlen(text)) == (ssize_t)strlen(text) ? 0 : -1;
	close(fd);
	return ok;
}

/* An attribute's first line; "" when it cannot be read */
static void get(const char *path, char *out, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got = -1;

	if (fd >= 0) {
		got = read(fd, out, n - 1);
		close(fd);
	}
	out[got > 0 ? got : 0] = '\0';
	out[strcspn(out, "\n")] = '\0';
}

static void fn_path(char *out, const char *g)
{
	snprintf(out, P_MAX, "%s/functions/mass_storage.0", g);
}

static void link_path(char *out, const char *g)
{
	snprintf(out, P_MAX, "%s/configs/c.1/mass_storage.0", g);
}

/* lun.K's folder, or its attribute ATTR */
static void lun_path(char *out, const char *g, int k, const char *attr)
{
	snprintf(out, P_MAX, "%s/functions/mass_storage.0/lun.%d%s%s", g, k, attr ? "/" : "", attr ? attr : "");
}

static bool exists(const char *path)
{
	struct stat st;

	return lstat(path, &st) == 0;
}

/* A LUN's attributes, then its file: false when one would not take (the
 * file not set then). Each one counts: a drive with another inquiry is one
 * ZyperOS Installer would not know (inquiry.h) */
static bool lun_set(const char *g, int k, const luns_drive *d)
{
	static const char *const ATTR[4] = { "removable", "ro", "nofua", "inquiry_string" };
	const char *val[4] = { "1", "0", "0", d->inquiry };
	char p[P_MAX];

	for (int i = 0; i < 4; i++) {
		lun_path(p, g, k, ATTR[i]);
		if (put(p, val[i])) return false;
	}
	lun_path(p, g, k, "file");
	return put(p, d->file) == 0;
}

int luns_on(const char *g, const luns_drive *d, int n)
{
	char fn[P_MAX], p[P_MAX];
	int k, took = 0;

	if (n < 1 || n > LUNS_MAX) return 0;
	fn_path(fn, g);
	if (mkdir(fn, 0755) && errno != EEXIST) return 0;
	for (k = 0; k < n; k++) {
		lun_path(p, g, k, NULL);
		/* lun.0 came with the function; the others are made, before the
		 * function is in a configuration */
		if (k > 0 && mkdir(p, 0755) && errno != EEXIST) break;
		if (!lun_set(g, k, &d[k])) {
			/* Taken out again before the link; one that would not go
			 * would show the computer a drive with nothing in it, so then
			 * nothing is exported */
			if (k > 0) {
				lun_path(p, g, k, NULL);
				if (rmdir(p)) return 0;
			}
			break;
		}
		took++;
	}
	if (!took) return 0;
	link_path(p, g);
	if (symlink(fn, p) && errno != EEXIST) return 0;
	return took;
}

bool luns_off(const char *g)
{
	char fn[P_MAX], p[P_MAX];
	bool whole = true;
	int k;

	for (k = 0; k < LUNS_MAX; k++) {
		lun_path(p, g, k, "file");
		if (exists(p) && put(p, "\n")) whole = false;
	}
	link_path(p, g);
	if (exists(p) && unlink(p)) whole = false;
	for (k = LUNS_MAX - 1; k > 0; k--) {
		lun_path(p, g, k, NULL);
		if (exists(p) && rmdir(p)) whole = false;
	}
	fn_path(fn, g);
	if (exists(fn) && rmdir(fn)) whole = false;
	return whole;
}

bool luns_any_file(const char *g, int n)
{
	char p[P_MAX], file[PATH_MAX];

	for (int k = 0; k < n && k < LUNS_MAX; k++) {
		lun_path(p, g, k, "file");
		get(p, file, sizeof file);
		if (file[0]) return true;
	}
	return false;
}

void luns_eject(const char *g, int n)
{
	char p[P_MAX];

	for (int k = 0; k < n && k < LUNS_MAX; k++) {
		lun_path(p, g, k, "forced_eject");
		put(p, "1");
	}
}
