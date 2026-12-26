/* SPDX-License-Identifier: GPL-3.0-only */
/* The PSP's saves in Sync's hold: src/syncpsp.h */
#include "syncpsp.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "safemove.h"
#include "saveone.h"
#include "syncfile.h"
#include "syncolder.h"

#define DIR_ "SAVEDATA"
#define PATH_ (SYNCHOLD_NAME * 2)

/* `save` as src/saveone.h names it; false for a line that is no save's */
static bool named(const char *save, saveone *s)
{
	char name[SAVEONE_NAME];
	size_t l = strlen(save), d = strlen(DIR_) + 1;

	if (l < d + 2 || strncasecmp(save, DIR_ "/", d) || save[l - 1] != '/' || l - d > sizeof name) return false;
	snprintf(name, sizeof name, "%.*s", (int)(l - d - 1), save + d);
	return saveone_named("PSP", name, s);
}

/* A save's files in turn: its own, no conflict copy of one. NULL at the end */
static const char *next_file(DIR *d, const char *root, const char *save, struct stat *st)
{
	char p[PATH_];
	struct dirent *e;

	while ((e = readdir(d)))
		if (e->d_name[0] != '.' && !strstr(e->d_name, ".sync-conflict-") &&
		    snprintf(p, sizeof p, "%s/%s%s", root, save, e->d_name) < (int)sizeof p && !lstat(p, st) &&
		    S_ISREG(st->st_mode))
			return e->d_name;
	return NULL;
}

static DIR *open_save(const char *root, const char *save)
{
	char p[PATH_];

	return snprintf(p, sizeof p, "%s/%s", root, save) < (int)sizeof p ? opendir(p) : NULL;
}

/* How a save's files are now, in one number: their names, sizes and times,
 * in whatever order the folder has them. By that and not by the clock, which
 * can be another one at the next start. `whole`: PARAM.SFO is there and
 * no file is empty */
static unsigned long long is_now(const char *root, const char *save, bool *whole)
{
	unsigned long long all = 0;
	bool sfo = false, empty = false;
	struct stat st;
	const char *f;
	DIR *d = open_save(root, save);

	while (d && (f = next_file(d, root, save, &st))) {
#ifdef __APPLE__
		long long nano = st.st_mtimespec.tv_nsec;
#else
		long long nano = st.st_mtim.tv_nsec;
#endif
		unsigned long long h = 14695981039346656037ull, v[3] = { (unsigned long long)st.st_size,
			(unsigned long long)st.st_mtime, (unsigned long long)nano };
		const unsigned char *b = (const unsigned char *)v;
		size_t i;

		sfo |= !strcasecmp(f, "PARAM.SFO");
		empty |= !st.st_size;
		for (; *f; f++) h = (h ^ (unsigned char)*f) * 1099511628211ull;
		for (i = 0; i < sizeof v; i++) h = (h ^ b[i]) * 1099511628211ull;
		all += h;
	}
	if (d) closedir(d);
	*whole = sfo && !empty;
	return all;
}

static bool written_since(const char *root, const char *save, long long since)
{
	struct stat st;
	bool yes = false;
	DIR *d = open_save(root, save);

	while (d && !yes && next_file(d, root, save, &st)) yes = (long long)st.st_mtime >= since;
	if (d) closedir(d);
	return yes;
}

int syncpsp_hold(const char *root, long long since)
{
	char *held, save[SYNCHOLD_NAME];
	struct dirent *e;
	int more = 0;
	DIR *d = open_save(root, DIR_);

	if (!d) return 0;
	if (!(held = synchold_load(root))) {
		closedir(d);
		return -1;
	}
	while ((e = readdir(d))) {
		saveone s;

		if (e->d_name[0] == '.' || snprintf(save, sizeof save, DIR_ "/%s/", e->d_name) >= (int)sizeof save ||
		    !named(save, &s) || synchold_holds(held, save) || !written_since(root, save, since) ||
		    saveone_whole(root, &s) != SAVEONE_PART)
			continue;
		held = synchold_add(held, save, false);
		more++;
	}
	closedir(d);
	if (more && !synchold_save(root, held)) more = -1;
	free(held);
	return more;
}

static int dir_open(const char *p) { return open(p, O_RDONLY | O_DIRECTORY | O_CLOEXEC); }

/* `out`: "<root>/.stversions" and in it "<save> <what>/SAVEDATA/<save>" */
static bool older(const char *root, const saveone *s, const char *what, const char *save, char *out, size_t n)
{
	char v[PATH_], f[PATH_];

	return snprintf(v, sizeof v, "%s/.stversions", root) < (int)sizeof v && syncolder_folder(v, s->name, what, f, sizeof f) &&
	       snprintf(out, n, "%s/%.*s", f, (int)strlen(save) - 1, save) < (int)n;
}

/* "DATA~20261226-021500.BIN" is DATA.BIN's version: its own name */
static bool own_name(const char *ver, char *out, size_t n)
{
	const char *t = strrchr(ver, '~');

	return t && strlen(t) >= SYNCOLDER_STAMP && snprintf(out, n, "%.*s%s", (int)(t - ver), ver, t + SYNCOLDER_STAMP) < (int)n &&
	       syncolder_of(out, ver);
}

/* Every file of it into a folder of its own in the older copies
 * (src/syncolder.h), under another name until all are in it: an end
 * between two of them leaves one that the next try ends. Out on the card
 * before the hold's line goes: what is let go of is not there then. False,
 * and the rest of it held on, when one could not be moved. */
static bool aside(const char *root, const char *save, const saveone *s)
{
	char (*names)[256] = malloc(SYNCPSP_FILES * sizeof *names), p[PATH_], in[PATH_], ver[300];
	const time_t now = time(NULL);
	struct stat st;
	const char *f;
	DIR *d = open_save(root, save);
	bool ok = names != NULL;
	int n = 0, i, from = -1, to = -1;

	/* Listed first: a folder read while its files move can skip one */
	while (ok && d && (f = next_file(d, root, save, &st))) {
		if (n == SYNCPSP_FILES || strlen(f) >= sizeof names[0]) ok = false;
		else snprintf(names[n++], sizeof names[0], "%s", f);
	}
	if (d) closedir(d);
	ok = ok && older(root, s, "part", save, in, sizeof in);
	/* Nothing of it here, and nothing on its way there either */
	if (ok && !n && lstat(in, &st)) {
		free(names);
		return errno == ENOENT;
	}
	ok = ok && syncfile_mkdirs(in) && (to = dir_open(in)) >= 0 && snprintf(p, sizeof p, "%s/%s", root, save) < (int)sizeof p &&
	     (!n || (from = dir_open(p)) >= 0);
	for (i = 0; ok && i < n; i++) {
		int k, r = SAFEMOVE_NOT;

		/* A name taken already (two of one second): the next second */
		for (k = 0; k < 60; k++) {
			syncolder_name(names[i], now + k, ver, sizeof ver);
			r = safemove_new_at(from, names[i], to, ver);
			if (r != SAFEMOVE_NOT || errno != EEXIST) break;
		}
		ok = r == SAFEMOVE_DONE;
	}
	safemove_close(from);
	safemove_close(to);
	free(names);
	if (!ok || snprintf(in, sizeof in, "%s/.stversions", root) >= (int)sizeof in || !syncolder_folder(in, s->name, "part", p, sizeof p))
		return false;
	return syncolder_gathered(in, strrchr(p, '/') + 1, s->name);
}

/* What aside moved, back: the save that was to come in its place has not. The
 * newest of its folders there; its files get their names in it and then the
 * folder its place in one rename, so a part of that is never here. False when
 * there is none, or something else is in its place. */
static bool back(const char *root, const char *save, const saveone *s)
{
	char v[PATH_], none[PATH_], best[SYNCOLDER_STAMP] = "", in[PATH_], to[PATH_], own[256];
	const char *head;
	struct dirent *e;
	size_t l;
	bool ok = true, some = false;
	DIR *d;

	if (snprintf(v, sizeof v, "%s/.stversions", root) >= (int)sizeof v || !syncolder_folder(v, s->name, "", none, sizeof none))
		return false;
	head = strrchr(none, '/') + 1;
	l = strlen(head);
	if (!(d = opendir(v))) return false;
	while ((e = readdir(d))) {
		const char *stamp = e->d_name + l;

		if (strncmp(e->d_name, head, l) || strlen(stamp) != SYNCOLDER_STAMP - 1 || strspn(stamp, "0123456789-") != SYNCOLDER_STAMP - 1)
			continue;
		if (strcmp(stamp, best) > 0) snprintf(best, sizeof best, "%s", stamp);
	}
	closedir(d);
	if (!*best || !older(root, s, best, save, in, sizeof in) || !(d = opendir(in))) return false;
	while (ok && (e = readdir(d))) {
		if (e->d_name[0] == '.') continue;
		some = true;
		/* One that has its name already: begun at an earlier start */
		if (!own_name(e->d_name, own, sizeof own)) continue;
		ok = safemove_new_at(dirfd(d), e->d_name, dirfd(d), own) == SAFEMOVE_DONE;
		/* Its folder is another one now: read from its start */
		rewinddir(d);
	}
	closedir(d);
	return ok && some && snprintf(to, sizeof to, "%s/%.*s", root, (int)strlen(save) - 1, save) < (int)sizeof to &&
	       safe_rename(in, to) == SAFEMOVE_DONE;
}

int syncpsp_start(const char *root, syncpsp_marks *m)
{
	char *was = synchold_load(root), *held = was ? strdup(was) : NULL, save[SYNCHOLD_NAME];
	const char *at = was;
	int more = 0;
	bool wait, whole;

	m->n = 0;
	while (held && synchold_next_in(&at, save, sizeof save, &wait)) {
		saveone s;

		if (!named(save, &s)) continue;
		if (wait) {
			saveone_look is = saveone_whole(root, &s);

			if (is == SAVEONE_SEEMS) continue;
			/* None of it has come: this one's goes back to its
			 * place, as it was */
			if (is == SAVEONE_NONE) back(root, save, &s);
			held = synchold_add(held, save, false);
			more++;
		}
		if (m->n == SYNCPSP_MARKS) continue;   /* one more stays held: syncpsp_let looks at it again */
		snprintf(m->m[m->n].save, sizeof m->m[0].save, "%s", save);
		m->m[m->n++].is = is_now(root, save, &whole);
	}
	if (!held || (more && !synchold_save(root, held))) more = -1;
	free(held);
	free(was);
	return more;
}

int syncpsp_end(const char *root, long long since, const syncpsp_marks *m)
{
	char p[PATH_], *held;
	const char *done[SYNCPSP_MARKS];
	int i, n = 0;
	bool whole;

	if (snprintf(p, sizeof p, "%s/" DIR_, root) >= (int)sizeof p) return -1;
	synchold_sync_new(p, since, 1);
	for (i = 0; i < m->n; i++)
		if (is_now(root, m->m[i].save, &whole) != m->m[i].is && whole) done[n++] = m->m[i].save;
	if (!n) return 0;
	if (!(held = synchold_load(root))) return -1;
	held = synchold_keep(strdup(""), held, done, n);
	if (!synchold_save(root, held)) n = -1;
	free(held);
	return n;
}

/* The shared files are a whole save's, as far as their list says: what
 * saveone_whole asks of a card's, less what stands in PARAM.SFO */
static bool shared_whole(const syncpsp_file *f, int n)
{
	bool sfo = false;
	long long list = 0, last = 0;
	int i, others = 0;

	for (i = 0; i < n; i++) {
		if (f[i].size <= 0) return false;
		if (!strcasecmp(f[i].name, "PARAM.SFO")) sfo = true, list = f[i].mtime;
		else if (!others++ || f[i].mtime > last) last = f[i].mtime;
	}
	return sfo && !(others && list > last);
}

/* Every shared file is here, by size and time (Syncthing gives a file the
 * time it has; a card's are two seconds apart at worst) */
static bool all_here(const char *root, const char *save, const syncpsp_file *f, int n)
{
	char p[PATH_];
	struct stat st;
	int i;

	for (i = 0; i < n; i++) {
		long long off;

		if (snprintf(p, sizeof p, "%s/%s%s", root, save, f[i].name) >= (int)sizeof p || lstat(p, &st) ||
		    !S_ISREG(st.st_mode) || (long long)st.st_size != f[i].size)
			return false;
		off = (long long)st.st_mtime - f[i].mtime;
		if (off < -2 || off > 2) return false;
	}
	return true;
}

syncpsp_next syncpsp_let(const char *root, const char *save, bool wait, const syncpsp_file *f, int n, bool in, bool all)
{
	bool there = in && shared_whole(f, n);
	saveone_look is;
	saveone s;

	if (!named(save, &s)) return SYNCPSP_DONE;
	if (there && all_here(root, save, f, n)) return SYNCPSP_DONE;
	if (wait) return all && !there ? SYNCPSP_DONE : SYNCPSP_COMES;
	if ((is = saveone_whole(root, &s)) == SAVEONE_SEEMS) return SYNCPSP_DONE;
	if (there) return aside(root, save, &s) ? SYNCPSP_COMES : SYNCPSP_STAYS;
	return all && is == SAVEONE_NONE ? SYNCPSP_DONE : SYNCPSP_STAYS;
}
