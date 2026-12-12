/* SPDX-License-Identifier: GPL-3.0-only */
/* Favorites and Play Time across handhelds (src/synclists.h) */
#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "syncfile.h"
#include "synclists.h"

#define TAG_MAX  16
#define FILE_MAX 544

typedef struct {
	char tag[TAG_MAX], file[FILE_MAX];
	int on;
	long long at;
	bool local;          /* this handheld's own word */
} fav_rec;

typedef struct {
	fav_rec *v;
	int n, cap;
} fav_list;

static int fav_find(const fav_list *l, const char *tag, const char *file)
{
	int i;

	for (i = 0; i < l->n; i++)
		if (!strcmp(l->v[i].tag, tag) && !strcmp(l->v[i].file, file)) return i;
	return -1;
}

static fav_rec *fav_put(fav_list *l, const char *tag, const char *file)
{
	int i = fav_find(l, tag, file);

	if (i >= 0) return &l->v[i];
	if (l->n == l->cap) {
		int cap = l->cap ? l->cap * 2 : 64;
		fav_rec *v = realloc(l->v, (size_t)cap * sizeof *v);

		if (!v) return NULL;
		l->v = v;
		l->cap = cap;
	}
	memset(&l->v[l->n], 0, sizeof l->v[0]);
	snprintf(l->v[l->n].tag, TAG_MAX, "%s", tag);
	snprintf(l->v[l->n].file, FILE_MAX, "%s", file);
	return &l->v[l->n++];
}

/* ---- a set of strings: the sessions the others list --------------------- */

typedef struct {
	char **slot;
	size_t cap, n;
} str_set;

static uint32_t fnv(const char *s)
{
	uint32_t h = 2166136261u;

	for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
	return h;
}

static bool set_has(const str_set *s, const char *k)
{
	size_t i;

	if (!s->cap) return false;
	for (i = fnv(k) & (s->cap - 1); s->slot[i]; i = (i + 1) & (s->cap - 1))
		if (!strcmp(s->slot[i], k)) return true;
	return false;
}

static bool set_add(str_set *s, const char *k)
{
	size_t i;

	if ((s->n + 1) * 2 > s->cap) {
		str_set g = { NULL, s->cap ? s->cap * 2 : 256, 0 };

		if (!(g.slot = calloc(g.cap, sizeof *g.slot))) return false;
		for (i = 0; i < s->cap; i++)
			if (s->slot[i]) {
				size_t j = fnv(s->slot[i]) & (g.cap - 1);

				while (g.slot[j]) j = (j + 1) & (g.cap - 1);
				g.slot[j] = s->slot[i];
				g.n++;
			}
		free(s->slot);
		*s = g;
	}
	for (i = fnv(k) & (s->cap - 1); s->slot[i]; i = (i + 1) & (s->cap - 1))
		if (!strcmp(s->slot[i], k)) return true;
	if (!(s->slot[i] = strdup(k))) return false;
	s->n++;
	return true;
}

static void set_free(str_set *s)
{
	size_t i;

	for (i = 0; i < s->cap; i++) free(s->slot[i]);
	free(s->slot);
	memset(s, 0, sizeof *s);
}

/* ---- the files ---------------------------------------------------------- */

/* A line's tab-separated fields, in place; how many */
static int fields(char *line, char **f, int max)
{
	int n = 0;

	line[strcspn(line, "\r\n")] = '\0';
	while (n < max) {
		char *tab = strchr(line, '\t');

		f[n++] = line;
		if (!tab) break;
		*tab = '\0';
		line = tab + 1;
	}
	return n;
}

typedef struct {
	db *lib;
	fav_list *favs;
	str_set *theirs;          /* the sessions others list (keys as the database's) */
	synclists_result *res;
	bool own;
} read_ctx;

static void read_file(const char *path, read_ctx *c)
{
	FILE *f = fopen(path, "r");
	char line[2048], *fl[6];
	bool ours = false;

	if (!f) return;
	while (fgets(line, sizeof line, f)) {
		int n = fields(line, fl, 6);

		if (!ours) {
			/* A file that is not one of ours says nothing */
			if (n < 2 || strcmp(fl[0], "zyperos-lists") || strcmp(fl[1], "1")) break;
			ours = true;
			continue;
		}
		if (n == 5 && !strcmp(fl[0], "fav") && fl[1][0] && fl[2][0] && strlen(fl[1]) < TAG_MAX) {
			long long at = strtoll(fl[4], NULL, 10);
			int on = !strcmp(fl[3], "1");
			int i = fav_find(c->favs, fl[1], fl[2]);
			fav_rec *r;

			/* The newest word wins; on a tie, the one read first (this
			 * handheld's own is read first) */
			if (i >= 0 && c->favs->v[i].at >= at) continue;
			if (!(r = fav_put(c->favs, fl[1], fl[2]))) continue;
			r->on = on;
			r->at = at;
			r->local = c->own;
		} else if (n == 5 && !strcmp(fl[0], "sess") && !c->own && fl[1][0] && fl[2][0]) {
			char key[TAG_MAX + FILE_MAX + 64], val[64];

			if (snprintf(key, sizeof key, "sess.%s\t%s", fl[1], fl[2]) >= (int)sizeof key) continue;
			set_add(c->theirs, key);
			if (db_has(c->lib, key)) continue;
			snprintf(val, sizeof val, "%ld\t%s", strtol(fl[3], NULL, 10), fl[4]);
			if (db_set_str(c->lib, key, val)) c->res->sessions++;
		}
	}
	fclose(f);
}

/* The others' files: every .txt in the folder but this one's and
 * Syncthing's own copies (a conflict's, a temporary) */
static void read_others(const char *dir, const char *self_file, read_ctx *c)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	char path[1024];

	if (!d) return;
	while ((e = readdir(d))) {
		size_t l = strlen(e->d_name);

		if (e->d_name[0] == '.' || l < 5 || strcmp(e->d_name + l - 4, ".txt")) continue;
		if (!strcmp(e->d_name, self_file) || strstr(e->d_name, ".sync-conflict-")) continue;
		if (snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= (int)sizeof path) continue;
		read_file(path, c);
	}
	closedir(d);
}

/* ---- this handheld's database ------------------------------------------ */

typedef struct {
	char (*v)[TAG_MAX + FILE_MAX];
	int n, cap;
} pair_list;

static bool db_fav(const char *key, const char *value, void *ctx)
{
	pair_list *l = ctx;
	const char *pair = key + 4;

	(void)value;
	if (!strchr(pair, '\t')) return true;
	if (l->n == l->cap) {
		int cap = l->cap ? l->cap * 2 : 64;
		void *v = realloc(l->v, (size_t)cap * sizeof *l->v);

		if (!v) return false;
		l->v = v;
		l->cap = cap;
	}
	snprintf(l->v[l->n++], sizeof l->v[0], "%s", pair);
	return true;
}

typedef struct {
	char *buf;
	size_t n, cap;
} text;

static void put(text *t, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

#include <stdarg.h>
static void put(text *t, const char *fmt, ...)
{
	va_list ap;
	int need;

	va_start(ap, fmt);
	need = vsnprintf(NULL, 0, fmt, ap);
	va_end(ap);
	if (need < 0) return;
	if (t->n + (size_t)need + 1 > t->cap) {
		size_t cap = t->cap ? t->cap : 4096;
		char *b;

		while (t->n + (size_t)need + 1 > cap) cap *= 2;
		if (!(b = realloc(t->buf, cap))) return;
		t->buf = b;
		t->cap = cap;
	}
	va_start(ap, fmt);
	vsnprintf(t->buf + t->n, t->cap - t->n, fmt, ap);
	va_end(ap);
	t->n += (size_t)need;
}

typedef struct {
	const str_set *theirs;
	text *out;
} sess_ctx;

/* This handheld's own sessions: closed ones that no other lists */
static bool db_sess(const char *key, const char *value, void *ctx)
{
	sess_ctx *c = ctx;
	const char *tab = strchr(key, '\t'), *vt = strchr(value, '\t');

	if (!tab || !vt || !strcmp(vt + 1, "open") || set_has(c->theirs, key)) return true;
	put(c->out, "sess\t%.*s\t%s\t%ld\t%s\n", (int)(tab - key - 5), key + 5, tab + 1,
	    strtol(value, NULL, 10), vt + 1);
	return true;
}

bool synclists_merge(db *lib, const char *dir, const char *self, const char *name, long long now,
                     synclists_result *out)
{
	char self_file[64], path[1024];
	fav_list favs = { 0 };
	str_set theirs = { 0 };
	pair_list cur = { 0 };
	text t = { 0 };
	synclists_result res = { 0 };
	read_ctx c = { lib, &favs, &theirs, &res, true };
	bool ok = true;
	int i;

	if (!lib || !dir || !self || !self[0]) return false;
	snprintf(self_file, sizeof self_file, "%s.txt", self);
	if (snprintf(path, sizeof path, "%s/%s", dir, self_file) >= (int)sizeof path) return false;

	/* This one's last words first, then what the database says now: a
	 * difference is a change made here since, at `now` */
	read_file(path, &c);
	db_each_prefix(lib, "fav.", db_fav, &cur);
	for (i = 0; i < cur.n; i++) {
		char tag[TAG_MAX];
		const char *tab = strchr(cur.v[i], '\t');
		int k;

		if ((size_t)(tab - cur.v[i]) >= TAG_MAX) continue;
		snprintf(tag, sizeof tag, "%.*s", (int)(tab - cur.v[i]), cur.v[i]);
		k = fav_find(&favs, tag, tab + 1);
		if (k < 0 || !favs.v[k].on) {
			fav_rec *r = fav_put(&favs, tag, tab + 1);

			if (r) { r->on = 1; r->at = now; r->local = true; }
		}
	}
	for (i = 0; i < favs.n; i++) {
		char key[TAG_MAX + FILE_MAX + 8];
		bool have;

		snprintf(key, sizeof key, "fav.%s\t%s", favs.v[i].tag, favs.v[i].file);
		have = db_has(lib, key);
		if (favs.v[i].on && !have) { favs.v[i].on = 0; favs.v[i].at = now; }
	}

	/* The others: a newer word replaces this one's; their sessions added */
	c.own = false;
	read_others(dir, self_file, &c);
	for (i = 0; i < favs.n; i++) {
		char key[TAG_MAX + FILE_MAX + 8];
		bool have;

		if (favs.v[i].local) continue;
		snprintf(key, sizeof key, "fav.%s\t%s", favs.v[i].tag, favs.v[i].file);
		have = db_has(lib, key);
		if (favs.v[i].on && !have && db_set_str(lib, key, "1")) res.favs_on++;
		if (!favs.v[i].on && have && db_del(lib, key)) res.favs_off++;
	}

	/* This one's file: every game's last word, as it stands here now, and
	 * the sessions played here */
	put(&t, "zyperos-lists\t1\nname\t%s\n", name ? name : "");
	for (i = 0; i < favs.n; i++)
		put(&t, "fav\t%s\t%s\t%d\t%lld\n", favs.v[i].tag, favs.v[i].file, favs.v[i].on, favs.v[i].at);
	{
		sess_ctx sc = { &theirs, &t };

		db_each_prefix(lib, "sess.", db_sess, &sc);
	}
	if (t.buf) {
		int w = syncfile_write_if_changed(path, t.buf, t.n);

		if (w < 0) ok = false;
		res.wrote = w > 0;
	}

	free(t.buf);
	free(cur.v);
	free(favs.v);
	set_free(&theirs);
	if (out) *out = res;
	return ok;
}
