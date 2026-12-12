/* SPDX-License-Identifier: GPL-3.0-only */
/* Two saves of one game, and its older saves (src/syncconfl.h) */
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include "syncconfl.h"

/* "Moss Knight.srm" into its base and its extension (".srm", or "") */
static void split(const char *file, char *base, size_t bn, const char **ext)
{
	const char *dot = strrchr(file, '.');

	if (!dot || dot == file) dot = file + strlen(file);
	snprintf(base, bn, "%.*s", (int)(dot - file), file);
	*ext = dot;
}

static int newest_first(const void *a, const void *b)
{
	const syncconfl_file *x = a, *y = b;

	if (x->mtime != y->mtime) return x->mtime > y->mtime ? -1 : 1;
	return strcmp(x->name, y->name);
}

static bool fill(const char *dir, const char *name, syncconfl_file *f)
{
	char path[1200];
	struct stat st;

	if (snprintf(path, sizeof path, "%s/%s", dir, name) >= (int)sizeof path || stat(path, &st) ||
	    !S_ISREG(st.st_mode))
		return false;
	memset(f, 0, sizeof *f);
	snprintf(f->name, sizeof f->name, "%s", name);
	f->mtime = st.st_mtime;
	f->size = (long long)st.st_size;
	return true;
}

int syncconfl_find(const char *dir, const char *file, syncconfl_file *out, int max)
{
	char base[SYNCCONFL_NAME], head[SYNCCONFL_NAME + 32];
	const char *ext;
	DIR *d;
	struct dirent *e;
	int n = 0;

	split(file, base, sizeof base, &ext);
	snprintf(head, sizeof head, "%s.sync-conflict-", base);
	if (!(d = opendir(dir))) return 0;
	while ((e = readdir(d)) && n < max) {
		size_t hl = strlen(head), el = strlen(ext), l = strlen(e->d_name);
		const char *tag;

		/* <base>.sync-conflict-<date>-<time>-<device><ext> */
		if (l <= hl + el || strncmp(e->d_name, head, hl) || strcmp(e->d_name + l - el, ext)) continue;
		if (!fill(dir, e->d_name, &out[n])) continue;
		tag = e->d_name + hl;
		/* 20261211-143012-BRK0C11: the seven after the second dash */
		if (l - el - hl >= 23 && tag[8] == '-' && tag[15] == '-')
			snprintf(out[n].by, sizeof out[n].by, "%.7s", tag + 16);
		n++;
	}
	closedir(d);
	qsort(out, (size_t)n, sizeof *out, newest_first);
	return n;
}

bool syncconfl_pair(const char *dir, const char *file, syncconfl_file out[2])
{
	syncconfl_file c[SYNCCONFL_MAX];
	int n = syncconfl_find(dir, file, c, SYNCCONFL_MAX);

	if (n <= 0 || !fill(dir, file, &out[0])) return false;
	out[1] = c[0];
	if (out[1].mtime > out[0].mtime) {
		syncconfl_file t = out[0];

		out[0] = out[1];
		out[1] = t;
	}
	return true;
}

void syncconfl_version_name(const char *file, time_t t, char *out, size_t n)
{
	char base[SYNCCONFL_NAME], stamp[32];
	const char *ext;
	struct tm tm;

	split(file, base, sizeof base, &ext);
	localtime_r(&t, &tm);
	strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tm);
	snprintf(out, n, "%s~%s%s", base, stamp, ext);
}

/* `name` in `dir` into .stversions under its version name; a name taken
 * already (two copies of one second) gets the next second */
static bool to_versions(const char *dir, const char *file, const char *name, time_t t)
{
	char from[1200], vdir[1200], to[1800], vname[SYNCCONFL_NAME + 32];
	int k;

	if (snprintf(from, sizeof from, "%s/%s", dir, name) >= (int)sizeof from) return false;
	snprintf(vdir, sizeof vdir, "%s/.stversions", dir);
	if (mkdir(vdir, 0755) && errno != EEXIST) return false;
	for (k = 0; k < 60; k++) {
		struct stat st;

		syncconfl_version_name(file, t + k, vname, sizeof vname);
		if (snprintf(to, sizeof to, "%s/%s", vdir, vname) >= (int)sizeof to) return false;
		if (stat(to, &st)) break;
	}
	return rename(from, to) == 0;
}

bool syncconfl_resolve(const char *dir, const char *file, const char *keep)
{
	syncconfl_file c[SYNCCONFL_MAX], cur;
	int n = syncconfl_find(dir, file, c, SYNCCONFL_MAX), i;
	bool ok = true, have = fill(dir, file, &cur);
	char from[1200], to[1200];

	if (!keep || !strcmp(keep, file)) {
		for (i = 0; i < n; i++) ok &= to_versions(dir, file, c[i].name, c[i].mtime);
		return ok;
	}
	/* A conflict copy kept: the save as it was goes first, then the copy
	 * takes its name, then the rest */
	if (have) ok &= to_versions(dir, file, file, cur.mtime);
	if (snprintf(from, sizeof from, "%s/%s", dir, keep) >= (int)sizeof from ||
	    snprintf(to, sizeof to, "%s/%s", dir, file) >= (int)sizeof to || rename(from, to))
		return false;
	for (i = 0; i < n; i++)
		if (strcmp(c[i].name, keep)) ok &= to_versions(dir, file, c[i].name, c[i].mtime);
	return ok;
}

int syncconfl_versions(const char *dir, const char *file, syncconfl_file *out, int max)
{
	char vdir[1200], base[SYNCCONFL_NAME], head[SYNCCONFL_NAME + 2];
	const char *ext;
	DIR *d;
	struct dirent *e;
	int n = 0;

	split(file, base, sizeof base, &ext);
	snprintf(head, sizeof head, "%s~", base);
	snprintf(vdir, sizeof vdir, "%s/.stversions", dir);
	if (!(d = opendir(vdir))) return 0;
	while ((e = readdir(d)) && n < max) {
		size_t hl = strlen(head), el = strlen(ext), l = strlen(e->d_name);

		/* <base>~YYYYMMDD-HHMMSS<ext> */
		if (l != hl + 15 + el || strncmp(e->d_name, head, hl) || strcmp(e->d_name + l - el, ext)) continue;
		if (e->d_name[hl + 8] != '-') continue;
		if (fill(vdir, e->d_name, &out[n])) n++;
	}
	closedir(d);
	qsort(out, (size_t)n, sizeof *out, newest_first);
	return n;
}

bool syncconfl_put_back(const char *dir, const char *file, const char *version)
{
	char from[1800], to[1200], held[1800];
	syncconfl_file cur;
	struct stat st;

	if (snprintf(from, sizeof from, "%s/.stversions/%s", dir, version) >= (int)sizeof from || stat(from, &st))
		return false;
	/* The version out of the way under a name of its own first, so the
	 * save now can take its place in the older copies even at that second */
	if (snprintf(held, sizeof held, "%s/.stversions/.%s.zyperos-new", dir, version) >= (int)sizeof held ||
	    rename(from, held))
		return false;
	if (fill(dir, file, &cur) && !to_versions(dir, file, file, cur.mtime)) {
		rename(held, from);
		return false;
	}
	if (snprintf(to, sizeof to, "%s/%s", dir, file) >= (int)sizeof to || rename(held, to)) return false;
	/* Put back now: its time says so, and Syncthing sends it on as this
	 * handheld's newest change */
	utimes(to, NULL);
	return true;
}
