/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_TOOLS_SYNCTHIN_H
#define ZYPEROS_TOOLS_SYNCTHIN_H

/* Syncthing's Staggered File Versioning over a folder's .stversions, for the
 * checks: what is still there `after` seconds from now (2.2.0, lib/versioner).
 * The time is what follows a name's last "~" up to its ending, and the path
 * without it is the file it is a version of (util.go, UntagFilename). Of one
 * file's versions, the oldest first, one past the 30 days goes, then one
 * nearer to the last that stayed than its own age allows: 30 seconds in the
 * first hour, an hour in the first day, a day after that (staggered.go,
 * toRemove). A name with no time is left alone. */

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "../src/syncfolders.h"

#define SYNCTHIN_MAX 200
typedef struct { char of[1200], path[1200]; long long t; } syncthin_ver;

static void syncthin_walk(const char *dir, syncthin_ver *v, int *n)
{
	char p[1200];
	struct dirent *e;
	struct stat st;
	DIR *d = opendir(dir);

	while (d && (e = readdir(d))) {
		const char *m = strrchr(e->d_name, '~');
		struct tm tm = { .tm_isdst = -1 };

		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		if (snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= (int)sizeof p || lstat(p, &st)) continue;
		if (S_ISDIR(st.st_mode)) { syncthin_walk(p, v, n); continue; }
		if (*n == SYNCTHIN_MAX || !m || strlen(m) < 16 ||
		    sscanf(m, "~%4d%2d%2d-%2d%2d%2d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min, &tm.tm_sec) != 6)
			continue;
		tm.tm_year -= 1900;
		tm.tm_mon--;
		if (snprintf(v[*n].of, sizeof v[0].of, "%s/%.*s%s", dir, (int)(m - e->d_name), e->d_name, m + 16) >= (int)sizeof v[0].of)
			continue;
		memcpy(v[*n].path, p, sizeof p);
		v[(*n)++].t = (long long)mktime(&tm);
	}
	if (d) closedir(d);
}

static int syncthin_order(const void *a, const void *b)
{
	const syncthin_ver *x = a, *y = b;
	int c = strcmp(x->of, y->of);

	return c ? c : (x->t > y->t) - (x->t < y->t);
}

/* How many it removed under `root`/.stversions */
static int syncthin(const char *root, long after)
{
	syncthin_ver *v = calloc(SYNCTHIN_MAX, sizeof *v);
	long long now = (long long)time(NULL) + after, last = 0;
	char top[1200];
	int n = 0, i, gone = 0;
	bool have = false;

	if (!v) return -1;
	snprintf(top, sizeof top, "%s/.stversions", root);
	syncthin_walk(top, v, &n);
	qsort(v, (size_t)n, sizeof *v, syncthin_order);
	for (i = 0; i < n; i++) {
		long long age = now - v[i].t, step = age < 3600 ? 30 : age < 86400 ? 3600 : 86400;

		if (!i || strcmp(v[i].of, v[i - 1].of)) have = false;
		if (age <= SYNCFOLDERS_KEEP_S && !(have && v[i].t - last < step)) {
			have = true;
			last = v[i].t;
		} else
			gone += !unlink(v[i].path);
	}
	free(v);
	return gone;
}

/* A minute to 29 days */
static const long SYNCTHIN_AT[] = { 60, 3000, 2 * 3600, 2 * 86400, 29 * 86400 };
#define SYNCTHIN_TIMES (int)(sizeof SYNCTHIN_AT / sizeof *SYNCTHIN_AT)

#endif
