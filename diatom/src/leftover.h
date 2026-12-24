/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/leftover.h, which is where it is changed: a leftover that may be its file's data
 * by the same rule in the launcher and in Diatom. Copy it back here whole;
 * tools/check-copies.py compares. */
#ifndef ZYPEROS_LEFTOVER_H
#define ZYPEROS_LEFTOVER_H
/* A leftover (a part, a temporary) removed only when it cannot be its file's
 * own data. On FAT and exFAT a rename that the power cut off can leave both
 * names on one data, and removing either of them, or writing over it, then
 * frees the other's. Every sweep of leftovers on a card asks here.
 *
 * Renaming one of the two names frees nothing, so a twin is renamed aside and
 * never removed. Only the card's own check and Repair separate two names. */
#include "safemove.h"

#include <dirent.h>
#include <limits.h>

#define LEFTOVER_KEPT ".zyperos-kept"

/* The nth name `name`'s data is kept under, hidden: .`name`.zyperos-kept,
 * then 2 to 9. It names the file the data belongs to, so that it can be given
 * back. False with errno when it is too long */
static inline int leftover_kept_name(char *out, size_t n, const char *name, int nth)
{
	char digit[2] = { nth > 1 ? (char)('0' + nth) : '\0', '\0' };

	if (snprintf(out, n, ".%s" LEFTOVER_KEPT "%s", name, digit) < (int)n) return 1;
	errno = ENAMETOOLONG;
	return 0;
}

/* Whether `file` is such a name, with the one it belongs to in `out` */
static inline int leftover_kept_of(const char *file, char *out, size_t n)
{
	const char *at = NULL, *p;
	size_t len;

	if (file[0] != '.') return 0;
	for (p = file + 1; (p = strstr(p, LEFTOVER_KEPT)); p++) at = p;
	if (!at) return 0;
	p = at + sizeof LEFTOVER_KEPT - 1;
	if (p[0] && (p[0] < '2' || p[0] > '9' || p[1])) return 0;
	len = (size_t)(at - file) - 1;
	if (!len || len >= n) return 0;
	memcpy(out, file + 1, len);
	out[len] = '\0';
	return 1;
}

/* `left` in the folder `dir`, and `name` in the folder `ndir` (names, not
 * paths). 1: `left` had `name`'s size and time, so it may be the same data,
 * or `name` is empty, and it is renamed to a kept name of `name`'s in `ndir`,
 * which no sweep removes. 0: it is not `name`'s twin, or is not there, and is
 * as it was. -1: not known, and it stays. Asked before a file is renamed onto
 * `left` */
static inline int leftover_spare_at(int dir, const char *left, int ndir, const char *name)
{
	struct stat l, n;
	char kept[NAME_MAX + 1];
	int i;

	if (fstatat(dir, left, &l, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT ? 0 : -1;
	/* No bytes of its own, so none to free */
	if (!S_ISREG(l.st_mode) || !l.st_size) return 0;
	if (fstatat(ndir, name, &n, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT ? 0 : -1;
	/* An empty `name` too: a card check keeps a twin's data under one of the
	 * two names and empties the other, and `left` may be the one */
	if (n.st_size && (l.st_size != n.st_size || l.st_mtime != n.st_mtime)) return 0;
	for (i = 1; i <= 9; i++) {
		if (!leftover_kept_name(kept, sizeof kept, name, i)) return -1;
		if (!fstatat(ndir, kept, &n, AT_SYMLINK_NOFOLLOW)) continue;
		if (errno != ENOENT) return -1;
		return safemove_at(dir, left, ndir, kept) < 0 ? -1 : 1;
	}
	errno = EEXIST;
	return -1;
}

/* `name` in `dir` empty, as a card check leaves one of two names, and its
 * data kept beside it: the data takes the name back, in safemove's order.
 * 1 done, 0 nothing to do, -1 not known or not renamed */
static inline int leftover_return_at(int dir, const char *name)
{
	struct stat n, k;
	char kept[NAME_MAX + 1];
	int i;

	if (fstatat(dir, name, &n, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT ? 0 : -1;
	if (!S_ISREG(n.st_mode) || n.st_size) return 0;
	for (i = 1; i <= 9; i++) {
		if (!leftover_kept_name(kept, sizeof kept, name, i)) return 0;
		if (fstatat(dir, kept, &k, AT_SYMLINK_NOFOLLOW)) {
			if (errno == ENOENT) continue;
			return -1;
		}
		if (S_ISREG(k.st_mode) && k.st_size)
			return safemove_at(dir, kept, dir, name) < 0 ? -1 : 1;
	}
	return 0;
}

/* The hidden folder at the top of a card where kept files go when their own
 * folder is deleted: no sweep enters it, no list shows it */
#define LEFTOVER_TWINS ".zyperos-twins"

/* The next free .<n>.zyperos-kept in the open folder `twins` */
static inline int leftover_free_in(int twins, char *out, size_t n)
{
	struct stat st;
	char num[8];
	int i;

	for (i = 1; i <= 999; i++) {
		snprintf(num, sizeof num, "%d", i);
		if (!leftover_kept_name(out, n, num, 1)) return 0;
		if (!fstatat(twins, out, &st, AT_SYMLINK_NOFOLLOW)) continue;
		return errno == ENOENT;
	}
	errno = EEXIST;
	return 0;
}

static inline int leftover_lift_in(int top, int dir, int *twins, int depth)
{
	char to[NAME_MAX + 1], owner[NAME_MAX + 1];
	struct dirent *e;
	int fd = openat(dir, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC), r = 0;
	DIR *d;

	if (fd < 0) return -1;
	if (!(d = fdopendir(fd))) {
		close(fd);
		return -1;
	}
	while (!r) {
		struct stat st;
		int kept;

		errno = 0;
		if (!(e = readdir(d))) {
			if (errno) r = -1;
			break;
		}
		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		if (fstatat(fd, e->d_name, &st, AT_SYMLINK_NOFOLLOW)) {
			if (errno != ENOENT) r = -1;
			continue;
		}
		kept = leftover_kept_of(e->d_name, owner, sizeof owner);
		/* A kept folder moves whole, as a kept file does */
		if (S_ISDIR(st.st_mode) && !kept) {
			int sub = openat(fd, e->d_name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);

			if (sub < 0 || depth <= 0) r = -1;
			else r = leftover_lift_in(top, sub, twins, depth - 1);
			if (sub >= 0) close(sub);
			continue;
		}
		if (!kept || (!S_ISREG(st.st_mode) && !S_ISDIR(st.st_mode))) continue;
		if (S_ISREG(st.st_mode) && !st.st_size) {
			if (unlinkat(fd, e->d_name, 0) && errno != ENOENT) r = -1;
			continue;
		}
		if (*twins < 0) {
			if (mkdirat(top, LEFTOVER_TWINS, 0755) ? errno != EEXIST : fsync(top)) {
				r = -1;
				break;
			}
			*twins = openat(top, LEFTOVER_TWINS, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
		}
		if (*twins < 0 || !leftover_free_in(*twins, to, sizeof to) ||
		    safemove_at(fd, e->d_name, *twins, to) < 0)
			r = -1;
		else
			rewinddir(d);   /* the folder has changed under the listing */
	}
	closedir(d);
	return r;
}

/* Asked before the folder `dir` is deleted whole, `top` the top folder of the
 * card it is on (both open). A kept file may share its clusters with a name
 * the delete frees; deleting both names leaves the card read-only, so each
 * one is first renamed into LEFTOVER_TWINS. 0 done. -1: one could not be
 * moved, and the folder must not be deleted */
static inline int leftover_lift_at(int top, int dir)
{
	int twins = -1, r = leftover_lift_in(top, dir, &twins, 32);

	if (twins >= 0) close(twins);
	return r;
}

/* `left`, a leftover of `name` (a part, a temporary), gone before it is
 * written over: removed, or kept aside when it may be `name`'s own data.
 * 0: `left` is free. -1: it stays where it is, and is not to be written */
static inline int leftover_drop_at(int dir, const char *left, int ndir, const char *name)
{
	int r = leftover_spare_at(dir, left, ndir, name);

	if (r) return r < 0 ? -1 : 0;
	return unlinkat(dir, left, 0) && errno != ENOENT ? -1 : 0;
}
#endif
