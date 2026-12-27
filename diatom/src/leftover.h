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
#include <stdlib.h>
#include <strings.h>

#define LEFTOVER_KEPT ".zyperos-kept"
#define LEFTOVER_KEPT_MAX 9999
#define LEFTOVER_ASKED 9   /* asked for one by one before a folder is read */

/* The nth name `name`'s data is kept under, hidden: .`name`.zyperos-kept,
 * then 2 to LEFTOVER_KEPT_MAX. It names the file the data belongs to, so that
 * it can be given back. False with errno when it is too long */
static inline int leftover_kept_name(char *out, size_t n, const char *name, int nth)
{
	char num[12] = "";

	if (nth > 1) snprintf(num, sizeof num, "%d", nth);
	if (snprintf(out, n, ".%s" LEFTOVER_KEPT "%s", name, num) < (int)n) return 1;
	errno = ENAMETOOLONG;
	return 0;
}

/* The number of such a name, 1 for the one without, with the name it belongs
 * to in `out`; 0 when `file` is none */
static inline int leftover_kept_nth(const char *file, char *out, size_t n)
{
	const char *at = NULL, *p;
	size_t len;
	int nth = 0;

	if (file[0] != '.') return 0;
	for (p = file + 1; (p = strstr(p, LEFTOVER_KEPT)); p++) at = p;
	if (!at) return 0;
	p = at + sizeof LEFTOVER_KEPT - 1;
	if (*p == '0') return 0;
	for (; *p >= '0' && *p <= '9' && nth <= LEFTOVER_KEPT_MAX; p++) nth = nth * 10 + (*p - '0');
	if (*p || nth == 1 || nth > LEFTOVER_KEPT_MAX) return 0;
	len = (size_t)(at - file) - 1;
	if (!len || len >= n) return 0;
	memcpy(out, file + 1, len);
	out[len] = '\0';
	return nth ? nth : 1;
}

/* Whether `file` is such a name, with the one it belongs to in `out` */
static inline int leftover_kept_of(const char *file, char *out, size_t n)
{
	return leftover_kept_nth(file, out, n) > 0;
}

/* The nth kept name of `name`'s, or, with `name` NULL, the nth of the numbered
 * form .<n>.zyperos-kept, which names no file */
static inline int leftover_nth_name(char *out, size_t n, const char *name, int nth)
{
	char num[12];

	if (name) return leftover_kept_name(out, n, name, nth);
	snprintf(num, sizeof num, "%d", nth);
	return leftover_kept_name(out, n, num, 1);
}

/* The number `file` takes of `name`'s kept names or (NULL) of the numbered
 * form, marked in `taken` */
static inline void leftover_mark(const char *file, const char *name, unsigned char *taken)
{
	char owner[NAME_MAX + 1], *end;
	int nth = leftover_kept_nth(file, owner, sizeof owner);
	long number;

	if (!nth) return;
	if (!name) {
		number = strtol(owner, &end, 10);
		if (nth != 1 || *end || number < 1 || number > LEFTOVER_KEPT_MAX) return;
		nth = (int)number;
	} else if (strcasecmp(owner, name)) return;
	taken[nth / 8] |= (unsigned char)(1 << nth % 8);
}

/* The numbers the folder at `dir` has kept names for, of `name`'s or (NULL) of
 * the numbered form, one bit each in `taken`. One reading of the folder: each
 * name asked for on its own is a walk through a FAT folder. -1 (errno) when it
 * cannot be read */
static inline int leftover_numbers(int dir, const char *name, unsigned char *taken)
{
	struct dirent *e;
	int fd = openat(dir, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC), err;
	DIR *d;

	if (fd < 0) return -1;
	if (!(d = fdopendir(fd))) {
		err = errno;
		close(fd);
		errno = err;
		return -1;
	}
	while ((errno = 0, e = readdir(d))) leftover_mark(e->d_name, name, taken);
	err = errno;
	closedir(d);
	errno = err;
	return err ? -1 : 0;
}

/* The first free kept name in the folder at `dir`, of `name`'s or (NULL) of
 * the numbered form, in `out`. The first few are asked for one by one; past
 * them the folder is read once, and only what it did not list is asked for.
 * 0 with errno: none left (EEXIST), too long (ENAMETOOLONG), or not known */
static inline int leftover_free_name(int dir, const char *name, char *out, size_t n)
{
	unsigned char taken[LEFTOVER_KEPT_MAX / 8 + 1] = { 0 };
	struct stat st;
	int i;

	for (i = 1; i <= LEFTOVER_KEPT_MAX; i++) {
		if (i == LEFTOVER_ASKED + 1 && leftover_numbers(dir, name, taken)) return 0;
		if (taken[i / 8] & 1 << i % 8) continue;
		if (!leftover_nth_name(out, n, name, i)) return 0;
		/* The answer, also where the reading's names differ in case */
		if (!fstatat(dir, out, &st, AT_SYMLINK_NOFOLLOW)) continue;
		return errno == ENOENT;
	}
	errno = EEXIST;
	return 0;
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

	if (fstatat(dir, left, &l, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT ? 0 : -1;
	/* No bytes of its own, so none to free */
	if (!S_ISREG(l.st_mode) || !l.st_size) return 0;
	if (fstatat(ndir, name, &n, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT ? 0 : -1;
	/* An empty `name` too: a card check keeps a twin's data under one of the
	 * two names and empties the other, and `left` may be the one */
	if (n.st_size && (l.st_size != n.st_size || l.st_mtime != n.st_mtime)) return 0;
	if (!leftover_free_name(ndir, name, kept, sizeof kept)) {
		/* A name too long for the suffix (a name's length is counted in
		 * bytes): the numbered form, which names no file, so only a person
		 * gives that one back */
		if (errno != ENAMETOOLONG || !leftover_free_name(ndir, NULL, kept, sizeof kept)) return -1;
	}
	return safemove_at(dir, left, ndir, kept) < 0 ? -1 : 1;
}

/* `name` in `dir` empty, as a card check leaves one of two names, and its
 * data kept beside it: the data takes the name back, in safemove's order.
 * 1 done, 0 nothing to do, -1 not known or not renamed */
static inline int leftover_return_at(int dir, const char *name)
{
	unsigned char taken[LEFTOVER_KEPT_MAX / 8 + 1] = { 0 };
	struct stat n, k;
	char kept[NAME_MAX + 1];
	int i;

	if (fstatat(dir, name, &n, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT ? 0 : -1;
	if (!S_ISREG(n.st_mode) || n.st_size) return 0;
	if (leftover_numbers(dir, name, taken)) return -1;
	for (i = 1; i <= LEFTOVER_KEPT_MAX; i++) {
		if (!(taken[i / 8] & 1 << i % 8)) continue;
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

/* Asked before `name` in `dir` is replaced or removed. Sparing moves one of
 * two names on one data aside and the other keeps it too: replacing or
 * removing that one gives the blocks back, and the kept file is left pointing
 * at them. So a name that may share its data with a kept name of its own is
 * spared itself, which frees nothing. The kept names are looked at from the
 * first to the first number not taken, where the other one would have gone.
 * 1: `name` is gone and nothing was freed. 0: no such pair, and `name` is as
 * it was. -1: not known, so do not replace or remove it. With 1 the name is
 * free for a moment: what takes it must be whole on the card first */
static inline int leftover_apart_at(int dir, const char *name)
{
	const char *owner = name;
	struct stat n, k;
	char kept[NAME_MAX + 1];
	int i;

	if (fstatat(dir, name, &n, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT ? 0 : -1;
	/* No bytes of its own, so none to free */
	if (!S_ISREG(n.st_mode) || !n.st_size) return 0;
	for (i = 1; i <= LEFTOVER_KEPT_MAX; i++) {
		if (!leftover_nth_name(kept, sizeof kept, owner, i)) {
			/* Too long from here on: the numbered form, from its first */
			if (errno != ENAMETOOLONG || !owner) return -1;
			owner = NULL;
			i = 0;
			continue;
		}
		if (fstatat(dir, kept, &k, AT_SYMLINK_NOFOLLOW)) return errno == ENOENT ? 0 : -1;
		if (S_ISREG(k.st_mode) && k.st_size == n.st_size && k.st_mtime == n.st_mtime)
			return leftover_spare_at(dir, name, dir, name);
	}
	return 0;
}

/* The hidden folder at the top of a card where kept files go when their own
 * folder is deleted: no sweep enters it, no list shows it */
#define LEFTOVER_TWINS ".zyperos-twins"

/* The next free .<n>.zyperos-kept in the open folder `twins` */
static inline int leftover_free_in(int twins, char *out, size_t n)
{
	return leftover_free_name(twins, NULL, out, n);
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
	/* Nor one that shares its data with a kept name of its own */
	if ((r = leftover_apart_at(dir, left))) return r < 0 ? -1 : 0;
	return unlinkat(dir, left, 0) && errno != ENOENT ? -1 : 0;
}
#endif
