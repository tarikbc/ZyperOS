/* SPDX-License-Identifier: GPL-3.0-only */
/* Sync's note of what is open, and its hold on it: src/synchold.h */
#include "synchold.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "syncfile.h"
#include "syncfolders.h"

/* ---- the note ------------------------------------------------------------ */

#define NOTE_MAGIC "ZYPEROS-SYNC-NOTE 1\n"

typedef struct {
	bool blank, good, open;
	unsigned long seq;
	synchold_names n;
} slot;

static unsigned sum_of(const char *b, size_t n)
{
	unsigned h = 2166136261u;

	while (n--) h = (h ^ (unsigned char)*b++) * 16777619u;
	return h;
}

static bool line_ok(const char *s) { return !strpbrk(s, "\r\n"); }

static bool slot_text(char *b, unsigned long seq, bool open, const synchold_names *n)
{
	int w;

	memset(b, 0, SYNCHOLD_SLOT);
	if (n && (!line_ok(n->a) || !line_ok(n->b) || !line_ok(n->c))) return false;
	w = snprintf(b, SYNCHOLD_SLOT, NOTE_MAGIC "%lu\n%s\n%s\n%s\n%s\n%lld\n", seq, open ? "open" : "shut",
	             n ? n->a : "", n ? n->b : "", n ? n->c : "", n ? n->at : 0ll);
	if (w < 0 || w + 12 > SYNCHOLD_SLOT) return false;
	snprintf(b + w, SYNCHOLD_SLOT - (size_t)w, "%08x\n", sum_of(b, (size_t)w));
	return true;
}

static bool word(const char **p, char *out, size_t n)
{
	const char *e = strchr(*p, '\n');

	if (!e || (size_t)(e - *p) >= n) return false;
	memcpy(out, *p, (size_t)(e - *p));
	out[e - *p] = '\0';
	*p = e + 1;
	return true;
}

static void slot_read(const char *raw, slot *s)
{
	char b[SYNCHOLD_SLOT + 1], w[32];
	const char *p = b;
	size_t i, body;

	memset(s, 0, sizeof *s);
	for (i = 0; i < SYNCHOLD_SLOT && !raw[i]; i++) { }
	if ((s->blank = i == SYNCHOLD_SLOT)) return;
	memcpy(b, raw, SYNCHOLD_SLOT);
	b[SYNCHOLD_SLOT] = '\0';
	if (strncmp(b, NOTE_MAGIC, strlen(NOTE_MAGIC))) return;
	p += strlen(NOTE_MAGIC);
	if (!word(&p, w, sizeof w)) return;
	s->seq = strtoul(w, NULL, 10);
	if (!word(&p, w, sizeof w)) return;
	s->open = !strcmp(w, "open");
	if (!word(&p, s->n.a, sizeof s->n.a) || !word(&p, s->n.b, sizeof s->n.b) || !word(&p, s->n.c, sizeof s->n.c) ||
	    !word(&p, w, sizeof w))
		return;
	s->n.at = strtoll(w, NULL, 10);
	body = (size_t)(p - b);
	s->good = word(&p, w, sizeof w) && strtoul(w, NULL, 16) == sum_of(b, body);
}

/* Both slots; false when the file is not two whole slots (errno ENOENT: it
 * is not there) */
static bool note_slots(int fd, slot s[2])
{
	char raw[SYNCHOLD_SLOT];
	int i;

	for (i = 0; i < 2; i++) {
		if (pread(fd, raw, sizeof raw, (off_t)i * SYNCHOLD_SLOT) != (ssize_t)sizeof raw) return false;
		slot_read(raw, &s[i]);
	}
	return true;
}

/* The newest slot that can be read, -1 none */
static int newest(const slot s[2])
{
	if (s[0].good && s[1].good) return s[1].seq > s[0].seq;
	return s[0].good ? 0 : s[1].good ? 1 : -1;
}

static bool dir_out(const char *path)
{
	char d[1200];
	char *slash;
	int fd;
	bool ok;

	if (snprintf(d, sizeof d, "%s", path) >= (int)sizeof d || !(slash = strrchr(d, '/'))) return false;
	*slash = '\0';
	if ((fd = open(d, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) < 0) return false;
	ok = !fsync(fd);
	close(fd);
	return ok;
}

bool synchold_make(const char *path)
{
	static const char zero[SYNCHOLD_SLOT * 2];
	int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
	bool ok;

	if (fd < 0) return errno == EEXIST;
	ok = write(fd, zero, sizeof zero) == (ssize_t)sizeof zero && !fsync(fd);
	ok = !close(fd) && ok;
	return dir_out(path) && ok;
}

static bool note_write(const char *path, bool open_, const synchold_names *n)
{
	char b[SYNCHOLD_SLOT];
	slot s[2];
	int fd, at;
	bool ok;

	if (!synchold_make(path) || (fd = open(path, O_RDWR | O_CLOEXEC)) < 0) return false;
	/* One too short, a card check's: as if both slots were empty */
	if (!note_slots(fd, s)) memset(s, 0, sizeof s);
	at = newest(s);
	ok = slot_text(b, (at < 0 ? 0 : s[at].seq) + 1, open_, n) &&
	     pwrite(fd, b, sizeof b, at == 0 ? SYNCHOLD_SLOT : 0) == (ssize_t)sizeof b;
	/* Shut with neither slot read before: the other one blank, or the next
	 * look would not know it again */
	if (ok && !open_ && at < 0) {
		memset(b, 0, sizeof b);
		ok = !fsync(fd) && pwrite(fd, b, sizeof b, SYNCHOLD_SLOT) == (ssize_t)sizeof b;
	}
	ok = ok && !fsync(fd);
	return !close(fd) && ok;
}

bool synchold_open(const char *path, const synchold_names *n)
{
#ifdef SYNCHOLD_CHECK_SLOW
	synchold_check_open();
#endif
	return note_write(path, true, n);
}
bool synchold_shut(const char *path) { return note_write(path, false, NULL); }

synchold_state synchold_read(const char *path, synchold_names *n)
{
	slot s[2];
	int fd = open(path, O_RDONLY | O_CLOEXEC), at;
	bool whole;

	memset(n, 0, sizeof *n);
	if (fd < 0) return errno == ENOENT ? SYNCHOLD_SHUT : SYNCHOLD_UNKNOWN;
	whole = note_slots(fd, s);
	close(fd);
	if (!whole) return SYNCHOLD_UNKNOWN;
	if ((at = newest(s)) >= 0 && s[at].open) {
		*n = s[at].n;
		return SYNCHOLD_OPEN;
	}
	/* Shut, or nothing yet: a slot that is there and says nothing may be
	 * the newer one */
	if ((!s[0].blank && !s[0].good) || (!s[1].blank && !s[1].good)) return SYNCHOLD_UNKNOWN;
	return SYNCHOLD_SHUT;
}

/* ---- the hold's lines ---------------------------------------------------- */

#define HOLD_MARK "// held: waits here for the other devices"
#define HOLD_END  "// held: end"
#define WAIT      "// waited for: "
#define ANY_CASE  "(?i)"

bool synchold_line(const char *rel, char *out, size_t n)
{
	size_t k = strlen(ANY_CASE);
	const char *c;
	bool dir = *rel && rel[strlen(rel) - 1] == '/';

	if (n) out[0] = '\0';
	for (c = rel; *c; c++)
		if ((unsigned char)*c < 0x20 || *c == 0x7f) return false;
	if (n < k + 2) return false;
	memcpy(out, ANY_CASE, k);
	out[k++] = '/';
	for (; *rel && k + 2 < n; rel++) {
		if (strchr("\\*?[]{}", *rel)) out[k++] = '\\';
		out[k++] = *rel;
	}
	/* All of it, or no line: a shorter one would be another file's */
	if (*rel || (dir && k + 1 >= n)) {
		out[0] = '\0';
		return false;
	}
	if (dir) out[k++] = '*';
	out[k] = '\0';
	return true;
}

/* The hold in `t`: where its first line starts and where the text goes on
 * after it; false when there is none */
static bool section(const char *t, const char **from, const char **in, const char **out, const char **after)
{
	const char *m = t ? strstr(t, HOLD_MARK "\n") : NULL, *e;

	if (!m || (m != t && m[-1] != '\n')) return false;
	*from = m;
	*in = m + strlen(HOLD_MARK "\n");
	if ((e = strstr(*in, HOLD_END "\n"))) {
		*out = e;
		*after = e + strlen(HOLD_END "\n");
	} else *out = *after = *in + strlen(*in);
	return true;
}

char *synchold_take(const char *t)
{
	const char *a, *b, *c, *d;

	return section(t, &a, &b, &c, &d) ? strndup(b, (size_t)(c - b)) : strdup("");
}

char *synchold_put(const char *t, const char *held)
{
	const char *a = "", *b, *c, *d = t ? t : "";
	size_t n = strlen(d) + strlen(held) + 128;
	char *out = malloc(n);
	int head = 0;

	if (!out) return NULL;
	if (section(t, &a, &b, &c, &d)) head = (int)(a - t);
	/* First of all the lines: Syncthing goes by the first that matches */
	snprintf(out, n, "%s%s%s%.*s%s", *held ? HOLD_MARK "\n" : "", held, *held ? HOLD_END "\n" : "", head,
	         t ? t : "", d);
	return out;
}

static const char *next_line(const char *p, char *out, size_t n)
{
	size_t l = strcspn(p, "\n");

	if (l >= n) out[0] = '\0';
	else {
		memcpy(out, p, l);
		out[l] = '\0';
	}
	return p[l] ? p + l + 1 : p + l;
}

#define LINE_MAX_ (SYNCHOLD_NAME * 2 + 32)

bool synchold_holds(const char *held, const char *rel)
{
	char l[LINE_MAX_];
	const char *p = held;

	while (p && *p) {
		const char *w;
		bool let;

		p = next_line(p, l, sizeof l);
		let = l[0] == '!';
		w = l + let;
		if (!strncmp(w, ANY_CASE, strlen(ANY_CASE))) w += strlen(ANY_CASE);
		if (w[0] == '/' && w[1] != '/' && !fnmatch(w + 1, rel, FNM_PATHNAME | FNM_CASEFOLD)) return !let;
	}
	return false;
}

bool synchold_any(const char *held)
{
	char l[LINE_MAX_];

	while (held && *held) {
		held = next_line(held, l, sizeof l);
		if (l[0] && l[0] != '!' && strncmp(l, "//", 2)) return true;
	}
	return false;
}

bool synchold_waits(const char *held, const char *rel)
{
	char l[LINE_MAX_], want[LINE_MAX_] = WAIT;
	const char *p = held;

	if (!synchold_line(rel, want + strlen(WAIT), sizeof want - strlen(WAIT))) return false;
	while (p && *p) {
		p = next_line(p, l, sizeof l);
		if (!strcasecmp(l, want)) return true;
	}
	return false;
}

char *synchold_add(char *held, const char *rel, bool wait)
{
	char pat[SYNCHOLD_NAME * 2 + 4], l[LINE_MAX_];
	size_t n = strlen(held) + sizeof pat + 32, k = 0;
	char *out = malloc(n);
	const char *p = held;

	if (!out) return held;
	if (!synchold_line(rel, pat, sizeof pat)) {
		fprintf(stderr, "sync: a name no line can be written for is not held\n");
		free(out);
		return held;
	}
	out[0] = '\0';
	/* Its own line, held or waited for, once; before the ones for a whole
	 * folder, so none of those lets it through */
	k += (size_t)snprintf(out, n, "%s%s\n", wait ? WAIT : "", pat);
	while (*p) {
		const char *at = p;

		p = next_line(p, l, sizeof l);
		if (!strcasecmp(l, pat) || (!strncmp(l, WAIT, strlen(WAIT)) && !strcasecmp(l + strlen(WAIT), pat))) continue;
		memcpy(out + k, at, (size_t)(p - at));
		k += (size_t)(p - at);
		out[k] = '\0';
	}
	free(held);
	return out;
}

/* Every line of `a` in `b` */
static bool lines_in(const char *a, const char *b)
{
	char l[LINE_MAX_], m[LINE_MAX_];

	while (*a) {
		const char *p = b;
		bool in = false;

		a = next_line(a, l, sizeof l);
		while (*p && !in) {
			p = next_line(p, m, sizeof m);
			in = !strcmp(l, m);
		}
		if (!in) return false;
	}
	return true;
}

char *synchold_keep(char *now, const char *was, const char *const *done, int n)
{
	size_t room = strlen(now) + strlen(was) + (size_t)n * (SYNCHOLD_NAME * 2 + 8) + 2, k;
	char *out = malloc(room), l[LINE_MAX_], pat[SYNCHOLD_NAME * 2 + 4], own[LINE_MAX_];
	bool folders = strstr(was, "/*.") != NULL;
	int i;

	if (!out) return now;
	k = (size_t)snprintf(out, room, "%s", now);
	for (i = 0; folders && i < n; i++) {
		if (!synchold_line(done[i], pat, sizeof pat)) continue;
		k += (size_t)snprintf(out + k, room - k, "!%s\n", pat);
	}
	while (*was) {
		const char *at = was;
		size_t len = strcspn(at, "\n");
		bool gone = false;

		was = next_line(was, l, sizeof l);
		for (i = 0; i < n && !gone; i++) {
			if (!synchold_line(done[i], pat, sizeof pat)) continue;
			snprintf(own, sizeof own, WAIT "%s", pat);
			gone = !strcasecmp(l, pat) || !strcasecmp(l, own);
		}
		/* From the text itself, so a line of any length stays whole */
		if (gone || !len || (l[0] && lines_in(l, out))) continue;
		memcpy(out + k, at, len);
		k += len;
		out[k++] = '\n';
		out[k] = '\0';
	}
	free(now);
	return out;
}

bool synchold_same(const char *a, const char *b) { return lines_in(a, b) && lines_in(b, a); }

/* ---- on the card --------------------------------------------------------- */

static bool ignore_path(const char *root, char *out, size_t n)
{
	return snprintf(out, n, "%s/.stignore", root) < (int)n;
}

char *synchold_load(const char *root)
{
	char p[1200], *t, *held;

	if (!ignore_path(root, p, sizeof p)) return strdup("");
	t = syncfile_read(p, 4u << 20, NULL);
	held = synchold_take(t);
	free(t);
	return held;
}

static bool ignore_out(const char *root, const char *text, const char *held)
{
	char p[1200], *all;
	bool ok = false;
	int fd;

	if (!ignore_path(root, p, sizeof p)) return false;
	if ((all = synchold_put(text, held))) ok = syncfile_write_if_changed(p, all, strlen(all)) >= 0;
	free(all);
	/* Its name too: a hold without its name on the card is none */
	if (ok && (fd = open(p, O_RDONLY | O_CLOEXEC)) >= 0) {
		ok = !fsync(fd);
		close(fd);
		ok = dir_out(p) && ok;
	}
	return ok;
}

bool synchold_save(const char *root, const char *held)
{
	char p[1200], *t;
	bool ok;

	if (!ignore_path(root, p, sizeof p)) return false;
	t = syncfile_read(p, 4u << 20, NULL);
#ifdef SYNCHOLD_CHECK_SLOW
	/* tools/synchold-check.c: time between the read and the write */
	synchold_check_slow();
#endif
	ok = ignore_out(root, t, held);
	free(t);
	return ok;
}

bool synchold_write(const char *root, const char *held, const char *lines) { return ignore_out(root, lines, held); }

/* Whether `text` has the line, by itself */
static bool has_line(const char *text, const char *line)
{
	size_t k = strlen(line);
	const char *s;

	for (s = text; s; s = strchr(s, '\n')) {
		if (*s == '\n') s++;
		if (!strncmp(s, line, k) && (!s[k] || s[k] == '\n' || s[k] == '\r')) return true;
	}
	return false;
}

bool synchold_more(const char *root, const char *const *lines)
{
	char p[1200], *t, *all;
	const char *const *l;
	size_t n, k = 0;
	bool ok = false;

	if (!ignore_path(root, p, sizeof p) || !(t = syncfile_read(p, 4u << 20, &n))) return true;
	for (l = lines; *l; l++)
		if (!has_line(t, *l)) k += strlen(*l) + 1;
	if (!k) {
		free(t);
		return true;
	}
#ifdef SYNCHOLD_CHECK_SLOW
	synchold_check_slow();
#endif
	n = strlen(t);
	if ((all = malloc(n + k + 2))) {
		memcpy(all, t, n + 1);
		if (n && t[n - 1] != '\n') all[n++] = '\n';
		for (l = lines; *l; l++)
			if (!has_line(t, *l)) {
				k = strlen(*l);
				memcpy(all + n, *l, k);
				n += k;
				all[n++] = '\n';
			}
		all[n] = '\0';
		ok = syncfile_write_if_changed(p, all, n) >= 0;
	}
	free(all);
	free(t);
	return ok;
}

/* There, a file and not empty; one the card can't say of is not */
static bool whole(const char *root, const char *rel)
{
	char p[SYNCHOLD_NAME * 2];
	struct stat st;

	return snprintf(p, sizeof p, "%s/%s", root, rel) < (int)sizeof p && !stat(p, &st) &&
	       (S_ISDIR(st.st_mode) || st.st_size > 0);
}

static bool is_dir(const char *p)
{
	struct stat st;

	return !stat(p, &st) && S_ISDIR(st.st_mode);
}

int synchold_files(const char *root, const char *const *rels, int n)
{
	char *held;
	int i, more = 0;

	if (!is_dir(root)) return 0;
	if (!(held = synchold_load(root))) return -1;
	for (i = 0; i < n; i++) {
		bool waited = synchold_waits(held, rels[i]);

		if (synchold_holds(held, rels[i]) || (!waited && whole(root, rels[i]))) continue;
		held = synchold_add(held, rels[i], false);
		more++;
	}
	if (more && !synchold_save(root, held)) more = -1;
	free(held);
	return more;
}

/* The name in a waited-for line, as synchold_line wrote it; false for any
 * other line */
static bool waited_name(const char *l, char *out, size_t n)
{
	static const char HEAD[] = WAIT ANY_CASE "/";
	size_t k = 0;

	if (strncmp(l, HEAD, sizeof HEAD - 1)) return false;
	for (l += sizeof HEAD - 1; *l && k + 1 < n; l++) {
		if (*l == '\\' && l[1]) l++;
		out[k++] = *l;
	}
	out[k] = '\0';
	return k && !*l;
}

bool synchold_next_in(const char **at, char *rel, size_t n, bool *wait)
{
	static const char HEAD[] = ANY_CASE "/";
	char l[LINE_MAX_];

	while (*at && **at) {
		const char *p = l;
		size_t k = 0, e;

		*at = next_line(*at, l, sizeof l);
		if ((*wait = !strncmp(p, WAIT, strlen(WAIT)))) p += strlen(WAIT);
		e = strlen(p);
		if (strncmp(p, HEAD, sizeof HEAD - 1) || e < sizeof HEAD + 2 || strcmp(p + e - 2, "/*")) continue;
		for (p += sizeof HEAD - 1; *p && p[1] && k + 1 < n; p++) {
			if (*p == '\\' && p[1]) p++;
			rel[k++] = *p;
		}
		rel[k] = '\0';
		if (k + 1 < n) return true;
	}
	return false;
}

int synchold_again(const char *root)
{
	char *was = synchold_load(root), *held = was ? strdup(was) : NULL;
	char l[LINE_MAX_], rel[SYNCHOLD_NAME], p[SYNCHOLD_NAME * 2];
	const char *at = was;
	int more = 0;

	while (held && *at) {
		struct stat st;

		at = next_line(at, l, sizeof l);
		if (!waited_name(l, rel, sizeof rel) || snprintf(p, sizeof p, "%s/%s", root, rel) >= (int)sizeof p ||
		    !stat(p, &st))
			continue;
		held = synchold_add(held, rel, false);
		more++;
	}
	if (!held || (more && !synchold_save(root, held))) more = -1;
	free(held);
	free(was);
	return more;
}

static bool ends_in(const char *name, const char *const *ends, int n)
{
	size_t l = strlen(name);
	int i;

	for (i = 0; i < n; i++)
		if (l > strlen(ends[i]) && !strcasecmp(name + l - strlen(ends[i]), ends[i])) return true;
	return false;
}

typedef struct { char *b; size_t n, cap; bool bad; } grow;

static void grow_add(grow *g, const char *a, const char *b)
{
	size_t need = strlen(a) + strlen(b) + 2;

	if (g->n + need > g->cap) {
		char *t = realloc(g->b, (g->cap + need) * 2);

		if (!t) { g->bad = true; return; }
		g->b = t;
		g->cap = (g->cap + need) * 2;
	}
	g->n += (size_t)snprintf(g->b + g->n, g->cap - g->n, "%s%s\n", a, b);
}

/* The ones there let through, in `sub` of `root` */
static void let_through(const char *root, const char *sub, const char *const *ends, int nends, int deep, grow *g)
{
	char p[SYNCHOLD_NAME * 2], rel[SYNCHOLD_NAME], pat[SYNCHOLD_NAME * 2 + 4];
	struct dirent *e;
	DIR *d;

	if (snprintf(p, sizeof p, "%s/%s", root, sub) >= (int)sizeof p || !(d = opendir(p))) return;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.' ||
		    snprintf(rel, sizeof rel, "%s%s%s", sub, *sub ? "/" : "", e->d_name) >= (int)sizeof rel ||
		    snprintf(p, sizeof p, "%s/%s", root, rel) >= (int)sizeof p)
			continue;
		if (deep) {
			if (is_dir(p)) let_through(root, rel, ends, nends, deep - 1, g);
		} else if (ends_in(e->d_name, ends, nends) && whole(root, rel)) {
			if (synchold_line(rel, pat, sizeof pat)) grow_add(g, "!", pat);
		}
	}
	closedir(d);
}

int synchold_all(const char *root, const char *const *ends, int nends, int deep)
{
	grow g = { 0 };
	char *held, *all;
	int i, r = -1;

	if (!is_dir(root)) return 0;
	if (!(held = synchold_load(root))) return -1;
	grow_add(&g, held, "");
	if (g.b && !*held) { g.n = 0; g.b[0] = '\0'; }
	else if (g.b) g.b[--g.n] = '\0';     /* its own last line's end is there */
	let_through(root, "", ends, nends, deep, &g);
	for (i = 0; i < nends; i++) grow_add(&g, deep ? ANY_CASE "/*/*" : ANY_CASE "/*", ends[i]);
	all = g.b;
	if (!g.bad && all && synchold_save(root, all)) r = nends;
	free(all);
	free(held);
	return r;
}

static void out_on_card(const char *p, int flags)
{
	int fd = open(p, O_RDONLY | O_CLOEXEC | flags);

	if (fd < 0) return;
#ifdef SYNCHOLD_CHECK_SLOW
	synchold_check_flushed++;
#endif
	fsync(fd);
	close(fd);
}

/* A core's folder: the empty files of `held` time held (`held`), or the new
 * ones flushed (`held` NULL). How many */
static int core_walk(const char *root, const char *sub, long long since, int deep, char **held)
{
	char p[SYNCHOLD_NAME * 2], rel[SYNCHOLD_NAME];
	struct dirent *e;
	struct stat st;
	int n = 0, own = 0;
	DIR *d;

	if (snprintf(p, sizeof p, "%s/%s", root, sub) >= (int)sizeof p || !(d = opendir(p))) return 0;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.' ||
		    snprintf(rel, sizeof rel, "%s%s%s", sub, *sub ? "/" : "", e->d_name) >= (int)sizeof rel ||
		    snprintf(p, sizeof p, "%s/%s", root, rel) >= (int)sizeof p || stat(p, &st))
			continue;
		if (S_ISDIR(st.st_mode)) {
			if (deep) n += core_walk(root, rel, since, deep - 1, held);
			continue;
		}
		if (!S_ISREG(st.st_mode) || (long long)st.st_mtime < since) continue;
		if (!held) out_on_card(p, 0);
		else if (st.st_size || synchold_holds(*held, rel)) continue;
		else *held = synchold_add(*held, rel, false);
		own++;
	}
	closedir(d);
	if (!held && n + own && snprintf(p, sizeof p, "%s/%s", root, sub) < (int)sizeof p) out_on_card(p, O_DIRECTORY);
	return n + own;
}

int synchold_empty(const char *root, long long since, int deep)
{
	char *held;
	int more;

	if (!is_dir(root)) return 0;
	if (!(held = synchold_load(root))) return -1;
	more = core_walk(root, "", since, deep, &held);
	if (more && !synchold_save(root, held)) more = -1;
	free(held);
	return more;
}

void synchold_sync_new(const char *root, long long since, int deep) { core_walk(root, "", since, deep, NULL); }

void synchold_sync(const char *root, const char *const *rels, int n, long long since)
{
	char p[SYNCHOLD_NAME * 2], last[SYNCHOLD_NAME * 2] = "";
	struct stat st;
	int i;

	for (i = 0; i < n; i++) {
		char *slash;

		if (snprintf(p, sizeof p, "%s/%s", root, rels[i]) >= (int)sizeof p) continue;
		if (!stat(p, &st) && (!since || (long long)st.st_mtime >= since)) out_on_card(p, 0);
		if ((slash = strrchr(p, '/'))) *slash = '\0';
		if (strcmp(p, last)) out_on_card(p, O_DIRECTORY);
		snprintf(last, sizeof last, "%s", p);
	}
}
