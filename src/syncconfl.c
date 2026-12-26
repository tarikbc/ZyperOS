/* SPDX-License-Identifier: GPL-3.0-only */
/* Two saves of one game, and its older saves (src/syncconfl.h) */
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

#include "atomic.h"
#include "resumesave.h"
#include "syncconfl.h"
#include "safemove.h"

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

		/* <base>.sync-conflict-<date>-<time>-<device><ext>, the base in the
		 * case Sync shares it in, which may not be this handheld's spelling
		 * of the game (src/synccase.h) */
		if (l <= hl + el || strncasecmp(e->d_name, head, hl) || strcasecmp(e->d_name + l - el, ext)) continue;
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

/* `vdir` and the folders above it that are not there yet */
static bool mkdirs(const char *vdir)
{
	char p[1200];
	size_t i;

	if (snprintf(p, sizeof p, "%s", vdir) >= (int)sizeof p) return false;
	for (i = 1; p[i]; i++)
		if (p[i] == '/') {
			p[i] = '\0';
			if (mkdir(p, 0755) && errno != EEXIST) return false;
			p[i] = '/';
		}
	return !mkdir(p, 0755) || errno == EEXIST;
}

/* `name` in `dir` into `vdir` under its version name for `file` at `t`, as
 * Syncthing's versioning names one it puts there (the time it goes there);
 * a name taken already (two copies of one second) gets the next second */
static bool to_versions_in(const char *dir, const char *vdir, const char *file, const char *name, time_t t)
{
	char from[1200], to[1800], vname[SYNCCONFL_NAME + 32];
	int k;

	if (snprintf(from, sizeof from, "%s/%s", dir, name) >= (int)sizeof from) return false;
	if (!mkdirs(vdir)) return false;
	for (k = 0; k < 60; k++) {
		struct stat st;

		syncconfl_version_name(file, t + k, vname, sizeof vname);
		if (snprintf(to, sizeof to, "%s/%s", vdir, vname) >= (int)sizeof to) return false;
		if (stat(to, &st)) break;
	}
	return rename(from, to) == 0;
}

static bool to_versions(const char *dir, const char *file, const char *name, time_t t)
{
	char vdir[1200];

	snprintf(vdir, sizeof vdir, "%s/.stversions", dir);
	return to_versions_in(dir, vdir, file, name, t);
}

/* The name `file` has in `dir` on the card (its case may not be the
 * caller's: src/synccase.h), else `fallback` */
static void card_name(const char *dir, const char *file, const char *fallback, char *out, size_t n)
{
	char p[1200], real[1200];
	const char *slash;

	snprintf(out, n, "%s", fallback);
	if (snprintf(p, sizeof p, "%s/%s", dir, file) >= (int)sizeof p || !atomic_card_path(p, real, sizeof real)) {
		struct stat st;

		if (!stat(p, &st)) snprintf(out, n, "%s", file);
		return;
	}
	slash = strrchr(real, '/');
	snprintf(out, n, "%s", slash ? slash + 1 : real);
}

/* A conflict copy's name less its mark: the name as Sync shares it */
static void shared_name(const char *copy, char *out, size_t n)
{
	const char *m = strstr(copy, ".sync-conflict-");
	size_t l;

	snprintf(out, n, "%s", copy);
	if (!m || (l = strlen(m)) < 15 + 17 + 7) return;
	snprintf(out, n, "%.*s%s", (int)(m - copy), copy, m + 15 + 16 + 7);
}

bool syncconfl_resolve_into(const char *dir, const char *vdir, const char *file, const char *keep)
{
	syncconfl_file c[SYNCCONFL_MAX], cur;
	int n = syncconfl_find(dir, file, c, SYNCCONFL_MAX), i;
	bool ok = true, have = fill(dir, file, &cur);
	char from[1200], to[1200], name[SYNCCONFL_NAME], shared[SYNCCONFL_NAME];
	time_t now = time(NULL);

	/* Nothing kept: the file and every copy of it into the older copies */
	if (!keep) {
		if (have) ok &= to_versions_in(dir, vdir, file, file, now);
		for (i = 0; i < n; i++) ok &= to_versions_in(dir, vdir, file, c[i].name, now);
		return ok;
	}
	if (!strcmp(keep, file)) {
		for (i = 0; i < n; i++) ok &= to_versions_in(dir, vdir, file, c[i].name, now);
		return ok;
	}
	/* A conflict copy kept: the save as it was goes first, then the copy
	 * takes its name, as the card has it (else as Sync shares it: never
	 * renamed to another case), then the rest */
	shared_name(keep, shared, sizeof shared);
	card_name(dir, file, shared, name, sizeof name);
	if (have) ok &= to_versions_in(dir, vdir, file, file, now);
	/* and a save under that name still there (a disk that tells case
	 * apart): the older copies too, never written over */
	if (strcmp(name, file) && fill(dir, name, &cur)) ok &= to_versions_in(dir, vdir, name, name, now);
	if (snprintf(from, sizeof from, "%s/%s", dir, keep) >= (int)sizeof from ||
	    snprintf(to, sizeof to, "%s/%s", dir, name) >= (int)sizeof to || rename(from, to))
		return false;
	for (i = 0; i < n; i++)
		if (strcmp(c[i].name, keep)) ok &= to_versions_in(dir, vdir, file, c[i].name, now);
	return ok;
}

bool syncconfl_resolve(const char *dir, const char *file, const char *keep)
{
	char vdir[1200];

	snprintf(vdir, sizeof vdir, "%s/.stversions", dir);
	return syncconfl_resolve_into(dir, vdir, file, keep ? keep : file);
}

bool syncconfl_set_aside(const char *dir, const char *vdir, const char *file)
{
	syncconfl_file cur;

	return fill(dir, file, &cur) && to_versions_in(dir, vdir, file, file, time(NULL));
}

bool syncconfl_older(const char *vdir, const char *name, const char *file)
{
	int at = open(vdir, O_RDONLY | O_DIRECTORY | O_CLOEXEC), k, r = SAFEMOVE_NOT;
	char vname[SYNCCONFL_NAME + 32];
	time_t now = time(NULL);

	if (at < 0) return false;
	for (k = 0; k < 60; k++) {
		syncconfl_version_name(file, now + k, vname, sizeof vname);
		if ((r = safemove_new_at(at, name, at, vname)) != SAFEMOVE_NOT || errno != EEXIST) break;
	}
	close(at);
	return r == SAFEMOVE_DONE;
}

/* ---- who played a version ------------------------------------------------ */

/* Seven base32 characters, as a device's short ID is */
static bool short_ok(const char *s, size_t n)
{
	size_t i;

	if (n != 7) return false;
	for (i = 0; i < 7; i++)
		if (!((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= '2' && s[i] <= '7'))) return false;
	return true;
}

int syncconfl_sessions(const char *lists_dir, const char *skip, const char *tag, const char *file,
                       syncconfl_session *out, int max)
{
	char want[700], path[1200], line[2048];
	DIR *d;
	struct dirent *e;
	int n = 0;

	if (!lists_dir || !tag || !file || !(d = opendir(lists_dir))) return 0;
	/* "sess<TAB><start>.<clock>.<tag><TAB><file><TAB><seconds><TAB>..." */
	snprintf(want, sizeof want, ".%s\t%s\t", tag, file);
	while ((e = readdir(d)) && n < max) {
		size_t l = strlen(e->d_name);
		FILE *f;

		if (l != 11 || strcmp(e->d_name + 7, ".txt") || !short_ok(e->d_name, 7)) continue;
		if (skip && !strncmp(e->d_name, skip, 7)) continue;
		if (snprintf(path, sizeof path, "%s/%s", lists_dir, e->d_name) >= (int)sizeof path ||
		    !(f = fopen(path, "r")))
			continue;
		while (n < max && fgets(line, sizeof line, f)) {
			char *p, *end;
			long long start;

			if (strncmp(line, "sess\t", 5) || !(p = strstr(line + 5, want))) continue;
			start = strtoll(line + 5, &end, 10);
			if (end == line + 5 || *end != '.') continue;
			memset(&out[n], 0, sizeof out[n]);
			snprintf(out[n].by, sizeof out[n].by, "%.7s", e->d_name);
			out[n].start = start;
			out[n].seconds = strtol(p + strlen(want), NULL, 10);
			n++;
		}
		fclose(f);
	}
	closedir(d);
	return n;
}

bool syncconfl_played_at(const syncconfl_session *s, int n, time_t t, char by[8])
{
	int i;

	by[0] = '\0';
	for (i = 0; i < n; i++) {
		if ((long long)t < s[i].start - SYNCCONFL_WINDOW_S ||
		    (long long)t > s[i].start + s[i].seconds + SYNCCONFL_WINDOW_S)
			continue;
		/* Two handhelds playing it at that moment: not known which */
		if (by[0] && strcmp(by, s[i].by)) {
			by[0] = '\0';
			return false;
		}
		snprintf(by, 8, "%s", s[i].by);
	}
	return by[0] != '\0';
}

/* ---- a game's versions --------------------------------------------------- */

/* `file` in `dir` as it is and its conflict copies: the file first */
static int with_copies(const char *dir, const char *file, syncconfl_file *out, int max, int *copies)
{
	int n = 0;

	*copies = 0;
	if (!dir || !file || !*file) return 0;
	if (fill(dir, file, &out[0])) n = 1;
	*copies = syncconfl_find(dir, file, out + n, max - n);
	return n + *copies;
}

static bool same_file(const syncconfl_file *a, const syncconfl_file *b)
{
	return a->size == b->size && a->mtime == b->mtime;
}

static int version_order(const void *a, const void *b)
{
	const syncconfl_version *x = a, *y = b;

	if (x->resumes != y->resumes) return x->resumes ? -1 : 1;
	if (x->when != y->when) return x->when > y->when ? -1 : 1;
	return 0;
}

int syncconfl_game_versions(const syncconfl_game *g, const syncconfl_session *s, int ns,
                            syncconfl_version *out, int max)
{
	syncconfl_file *sv, *tv, *bv;
	syncconfl_version *all = NULL;
	bool *used = NULL;
	char sp[1200], tp[1200], none[1300];
	int nsv, ntv = 0, nbv = 0, cs, ct = 0, cb, nall = 0, n = 0, i, k;

	if (!g || max <= 0 || !(sv = calloc(3 * (SYNCCONFL_MAX + 1), sizeof *sv))) return 0;
	tv = sv + SYNCCONFL_MAX + 1;
	bv = tv + SYNCCONFL_MAX + 1;
	nsv = with_copies(g->sdir, g->sfile, sv, SYNCCONFL_MAX + 1, &cs);
	if (g->tfile) {
		ntv = with_copies(g->tdir, g->tfile, tv, SYNCCONFL_MAX + 1, &ct);
		nbv = with_copies(g->tdir, g->bfile, bv, SYNCCONFL_MAX + 1, &cb);
	}
	if ((!cs && !ct) || !(all = calloc((size_t)(nsv + ntv), sizeof *all)) ||
	    !(used = calloc((size_t)nsv + 1, sizeof *used))) {
		free(all);
		free(sv);
		return 0;
	}
	/* A path that is no file: a state's mark that says it had no save */
	snprintf(none, sizeof none, "%s/.zyperos-no-such-save", g->sdir);
	/* Each state, with the save it was made with and its picture */
	for (i = 0; i < ntv; i++) {
		syncconfl_version *v = &all[nall];
		long best = SYNCCONFL_WINDOW_S + 1;

		/* The same file as one before it (two copies of one version) */
		for (k = 0; k < i && !same_file(&tv[k], &tv[i]); k++) { }
		if (k < i) continue;
		snprintf(tp, sizeof tp, "%s/%s", g->tdir, tv[i].name);
		snprintf(v->state, sizeof v->state, "%s", tv[i].name);
		v->when = tv[i].mtime;
		for (k = 0; k < nsv && !v->save[0]; k++) {
			snprintf(sp, sizeof sp, "%s/%s", g->sdir, sv[k].name);
			if (rsv_made_with(tp, sp)) {
				snprintf(v->save, sizeof v->save, "%s", sv[k].name);
				used[k] = true;
			}
		}
		/* No save of its own here: it goes on only when it had none, or it
		 * is from before the mark (it goes on with whatever save is here) */
		v->resumes = v->save[0] || rsv_made_with(tp, none) ||
		             (!rsv_save_changed(tp, none) && !rsv_made_with(tp, none));
		for (k = 0; k < nbv; k++) {
			long d = labs((long)(bv[k].mtime - tv[i].mtime));

			if (d < best) {
				best = d;
				snprintf(v->bmp, sizeof v->bmp, "%s", bv[k].name);
			}
		}
		syncconfl_played_at(s, ns, v->when, v->by);
		nall++;
	}
	/* Each save no state was made with, alone */
	for (i = 0; i < nsv; i++) {
		syncconfl_version *v = &all[nall];

		if (used[i]) continue;
		for (k = 0; k < i && !same_file(&sv[k], &sv[i]); k++) { }
		if (k < i) continue;
		snprintf(v->save, sizeof v->save, "%s", sv[i].name);
		v->when = sv[i].mtime;
		syncconfl_played_at(s, ns, v->when, v->by);
		nall++;
	}
	qsort(all, (size_t)nall, sizeof *all, version_order);
	/* Each handheld's first (its newest, the one that goes on before one
	 * that starts from a save); one not known counts alone */
	for (i = 0; i < nall && n < max; i++) {
		for (k = 0; k < n && !(all[i].by[0] && !strcmp(out[k].by, all[i].by)); k++) { }
		if (k < n) continue;
		out[n++] = all[i];
	}
	free(used);
	free(all);
	free(sv);
	return n;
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

		/* <base>~YYYYMMDD-HHMMSS<ext>, the base in any case */
		if (l != hl + 15 + el || strncasecmp(e->d_name, head, hl) || strcasecmp(e->d_name + l - el, ext)) continue;
		if (e->d_name[hl + 8] != '-') continue;
		if (fill(vdir, e->d_name, &out[n])) n++;
	}
	closedir(d);
	qsort(out, (size_t)n, sizeof *out, newest_first);
	return n;
}

bool syncconfl_put_back(const char *dir, const char *file, const char *version)
{
	char from[1800], to[1200], held[1800], name[SYNCCONFL_NAME];
	syncconfl_file cur;
	struct stat st;

	if (snprintf(from, sizeof from, "%s/.stversions/%s", dir, version) >= (int)sizeof from || stat(from, &st))
		return false;
	/* Back under the name the save has on the card */
	card_name(dir, file, file, name, sizeof name);
	/* The version out of the way under a name of its own first, so the
	 * save now can take its place in the older copies even at that second */
	if (snprintf(held, sizeof held, "%s/.stversions/.%s.zyperos-new", dir, version) >= (int)sizeof held ||
	    rename(from, held))
		return false;
	if (fill(dir, file, &cur) && !to_versions(dir, file, file, time(NULL))) {
		rename(held, from);
		return false;
	}
	if (snprintf(to, sizeof to, "%s/%s", dir, name) >= (int)sizeof to || rename(held, to)) return false;
	/* Put back now: its time says so, and Syncthing sends it on as this
	 * handheld's newest change */
	utimes(to, NULL);
	return true;
}
