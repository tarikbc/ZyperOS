/* SPDX-License-Identifier: GPL-3.0-only */
/* The tests in a folder of the card, one line each for the launcher
 * (boardtest.h has the line). Anything can be in that folder, so only plain
 * files are opened, none larger than the most a test can be is read, and no
 * byte of a name or a header that would end a field or a line is written. */
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "boardtest.h"

#define SUFFIX ".zytest"

/* The sizes are the launcher's: a longer path is not listed, as a cut one
 * would name no file, and a longer file name is cut where it is the name */
typedef struct {
	const char *fit, *kind;
	int item, limit, lines;
	char id[41], name[65], says[201], path[256], sum[65];   /* sum: "" for a file not read */
} entry;

/* A test is NAME.zytest. A dot file is not one: a Mac leaves ._NAME.zytest
 * beside each file it copies to a card. A name with a control character, or
 * not UTF-8, cannot be a field */
static int wanted(const struct dirent *e)
{
	size_t n = strlen(e->d_name);

	return e->d_name[0] != '.' && n >= sizeof SUFFIX - 1 && !strcmp(e->d_name + n - (sizeof SUFFIX - 1), SUFFIX) &&
	       zt_text_ok(e->d_name, n);
}

/* The test in e->path into e. It stays damaged, under its file's name, unless
 * all of it passes what a run asks of it. One too large to be a test is not
 * read */
static void look(entry *e, const char *file, bool large, const char *keys, const zt_here *here)
{
	static const char *const fits[] = {
		[ZT_FITS] = "fits", [ZT_OTHER_HANDHELD] = "other", [ZT_OLD_ZYPEROS] = "old",
		[ZT_NEW_ZYPEROS] = "new", [ZT_ENDED] = "ended", [ZT_IS_FIX] = "fix",
	};
	char err[BT_ERROR_MAX + 1], *data;
	size_t len, n = strlen(file), i;
	zt_header h;

	e->fit = "damaged";
	e->kind = "";
	/* Cut between two characters, not inside one */
	if (n >= sizeof e->name)
		for (n = sizeof e->name - 1; ((unsigned char)file[n] & 0xc0) == 0x80; n--)
			;
	memcpy(e->name, file, n);

	data = large ? NULL : bt_read_test(e->path, &len, err, sizeof err);
	if (data && zt_sum(data, len, e->sum) && zt_parse(data, len, &h, err, sizeof err) &&
	    zt_verify(data, &h, keys, err, sizeof err) && zt_script_ok(data, len, &h)) {
		e->fit = fits[zt_fits(&h, here)];
		e->kind = h.kind == ZT_FIX ? "fix" : "test";
		e->item = h.item;
		e->limit = h.limit;
		for (i = h.header_len; i < len; i++)
			e->lines += data[i] == '\n' || i == len - 1;
		strcpy(e->id, h.id);
		strcpy(e->name, h.name);
		strcpy(e->says, h.says);
	}
	free(data);
}

/* The highest item first, then by name; two of one name by their files */
static int order(const void *a, const void *b)
{
	const entry *x = a, *y = b;
	int c;

	if (x->item != y->item) return y->item - x->item;
	c = strcmp(x->name, y->name);
	return c ? c : strcmp(x->path, y->path);
}

/* The folder's tests in *list, *n of them. A folder that is not there has
 * none. False with errno set */
static bool gather(const char *dir, const char *keys, const zt_here *here, entry **list, size_t *n)
{
	struct dirent **names;
	int count, i, err = 0;
	size_t k;

	*list = NULL;
	*n = 0;
	/* By name, so that of one test under two names the same one is listed
	 * each time */
	count = scandir(dir, &names, wanted, alphasort);
	if (count < 0) return errno == ENOENT || errno == ENOTDIR;
	if (count && !(*list = calloc((size_t)count, sizeof **list))) err = errno;
	for (i = 0; !err && i < count; i++) {
		entry *e = *list + *n;
		struct stat st;
		bool large;

		if (snprintf(e->path, sizeof e->path, "%s/%s", dir, names[i]->d_name) >= (int)sizeof e->path) continue;
		/* A link, a FIFO or a folder is no test, and none is opened. What
		 * cannot be looked at is read all the same, and is damaged */
		large = false;
		if (!lstat(e->path, &st)) {
			if (!S_ISREG(st.st_mode)) continue;
			large = st.st_size > ZT_HEADER_MAX + ZT_SCRIPT_MAX;
		} else if (errno == ENOENT) {
			continue;
		}
		look(e, names[i]->d_name, large, keys, here);
		for (k = 0; k < *n && !(*e->id && !strcmp(e->id, (*list)[k].id)); k++)
			;
		if (k == *n) (*n)++;
		else memset(e, 0, sizeof *e);
	}
	if (*n) qsort(*list, *n, sizeof **list, order);
	for (i = 0; i < count; i++) free(names[i]);
	free(names);
	errno = err;
	return !err;
}

/* Replaced whole, so the launcher never reads a part of it */
static bool put(const char *out, const entry *list, size_t n)
{
	char tmp[PATH_MAX];
	bool ok;
	size_t i;
	FILE *f;
	int err;

	if (snprintf(tmp, sizeof tmp, "%s.new", out) >= (int)sizeof tmp) {
		errno = ENAMETOOLONG;
		return false;
	}
	f = fopen(tmp, "we");
	if (!f) return false;
	for (i = 0; i < n; i++) {
		const entry *e = list + i;

		fprintf(f, "%s\t%s\t%d\t%s\t%d\t%d\t%s\t%s\t%s\t%s\n", e->fit, e->kind, e->item, e->id, e->limit,
		        e->lines, e->name, e->says, e->path, e->sum);
	}
	ok = !ferror(f) && !fflush(f);
	err = errno;
	if (fclose(f) && ok) {
		ok = false;
		err = errno;
	}
	if (ok && rename(tmp, out)) {
		ok = false;
		err = errno;
	}
	if (!ok) {
		unlink(tmp);
		errno = err;
	}
	return ok;
}

bool bt_list(const char *dir, const char *out, const char *keys, const zt_here *here)
{
	entry *list;
	size_t n;
	bool ok = gather(dir, keys, here, &list, &n) && put(out, list, n);

	if (!ok) perror("zyperos-tests: list");
	free(list);
	return ok;
}
