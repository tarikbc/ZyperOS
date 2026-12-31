/* SPDX-License-Identifier: GPL-3.0-only */
/* Collections on the card. See src/collect.h. */
#include "collect.h"
#include "search.h"

#include "atomic.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
	char name[COLL_NAME];
	/* Its file's own name in Collections/, as the card has it: "RPGs.TXT"
	 * is read and written as that, on a card whose file names keep case */
	char file[COLL_NAME + 8];
	char **line;          /* as read, its line end dropped */
	int n, cap;
	/* Its filter's words, folded; those left out after the others */
	char *term[COLL_TERMS];
	int nterm, nwant;
} coll;

static coll g_coll[COLL_MAX];
static int g_n;
static coll g_draft;            /* coll_draft's, only its filter's words */
static char g_card[512];

static void coll_drop(coll *c)
{
	for (int k = 0; k < c->n; k++) free(c->line[k]);
	free(c->line);
	for (int k = 0; k < c->nterm; k++) free(c->term[k]);
	memset(c, 0, sizeof *c);
}

void coll_free(void)
{
	for (int i = 0; i < g_n; i++) coll_drop(&g_coll[i]);
	g_n = 0;
}

static bool push_line(coll *c, const char *s, size_t len)
{
	char *copy;

	if (c->n == c->cap) {
		int cap = c->cap ? c->cap * 2 : 16;
		char **more = realloc(c->line, (size_t)cap * sizeof *more);

		if (!more) return false;
		c->line = more;
		c->cap = cap;
	}
	if (!(copy = malloc(len + 1))) return false;
	memcpy(copy, s, len);
	copy[len] = '\0';
	c->line[c->n++] = copy;
	return true;
}

static void dir_path(char *out, size_t n)
{
	snprintf(out, n, "%s/%s", g_card, COLL_DIR);
}

/* Collection c's file: its own name, or <name>.txt for one this makes */
static bool file_path(const coll *c, char *out, size_t n)
{
	if (c->file[0]) return snprintf(out, n, "%s/%s/%s", g_card, COLL_DIR, c->file) < (int)n;
	return snprintf(out, n, "%s/%s/%s.txt", g_card, COLL_DIR, c->name) < (int)n;
}

static int by_name(const void *pa, const void *pb)
{
	const coll *a = pa, *b = pb;
	int c = strcasecmp(a->name, b->name);

	return c ? c : strcmp(a->name, b->name);
}

/* A .txt the card holds, by its stem; a dot file (macOS's ._ shadows) is
 * none */
static bool list_name(const char *d_name, char *stem, size_t n)
{
	size_t len = strlen(d_name);

	if (d_name[0] == '.' || len <= 4 || strcasecmp(d_name + len - 4, ".txt")) return false;
	if (len - 4 >= n) return false;
	snprintf(stem, n, "%.*s", (int)(len - 4), d_name);
	return true;
}

static void read_filter(coll *c);
static bool read_list(coll *c, const char *path)
{
	FILE *f = fopen(path, "rb");
	char *buf = NULL;
	size_t cap = 0;
	ssize_t got;
	bool first = true;

	if (!f) return false;
	while ((got = getline(&buf, &cap, f)) >= 0) {
		const char *s = buf;
		size_t len = (size_t)got;

		/* A list saved with a BOM by a text editor */
		if (first && len >= 3 && !memcmp(s, "\xEF\xBB\xBF", 3)) { s += 3; len -= 3; }
		first = false;
		while (len && (s[len - 1] == '\n' || s[len - 1] == '\r')) len--;
		if (!push_line(c, s, len)) break;
	}
	read_filter(c);
	free(buf);
	fclose(f);
	/* A last empty line is the file's own end, not a line of its own */
	while (c->n && !c->line[c->n - 1][0]) free(c->line[--c->n]);
	return true;
}

void coll_load(const char *card)
{
	char dir[600], path[800], stem[COLL_NAME];
	struct dirent *e;
	DIR *d;

	coll_free();
	snprintf(g_card, sizeof g_card, "%s", card ? card : "");
	dir_path(dir, sizeof dir);
	if (!(d = opendir(dir))) return;
	while ((e = readdir(d)) && g_n < COLL_MAX) {
		coll *c = &g_coll[g_n];

		if (!list_name(e->d_name, stem, sizeof stem)) continue;
		memset(c, 0, sizeof *c);
		snprintf(c->name, sizeof c->name, "%s", stem);
		/* list_name held its stem to COLL_NAME, so it fits with ".txt" */
		memcpy(c->file, e->d_name, strlen(stem) + 5);
		if (!file_path(c, path, sizeof path) || !read_list(c, path)) {
			coll_drop(c);
			continue;
		}
		g_n++;
	}
	closedir(d);
	qsort(g_coll, (size_t)g_n, sizeof *g_coll, by_name);
}

int coll_count(void)
{
	return g_n;
}

const char *coll_name(int i)
{
	return i >= 0 && i < g_n ? g_coll[i].name : "";
}

int coll_find(const char *name)
{
	for (int i = 0; name && i < g_n; i++)
		if (!strcasecmp(g_coll[i].name, name)) return i;
	return -1;
}

int coll_lines(int i)
{
	return i >= 0 && i < g_n ? g_coll[i].n : 0;
}

bool coll_parse(const char *line, char *folder, size_t fn, char *file, size_t n)
{
	char buf[COLL_LINE];
	const char *p, *slash;
	size_t len;

	if (!line) return false;
	while (*line == ' ' || *line == '\t') line++;
	if (!*line || *line == '#') return false;
	if ((len = strlen(line)) >= sizeof buf) return false;
	memcpy(buf, line, len + 1);
	while (len && (buf[len - 1] == ' ' || buf[len - 1] == '\t')) buf[--len] = '\0';
	for (char *q = buf; *q; q++)
		if (*q == '\\') *q = '/';
	p = buf;
	if (!strncmp(p, "/Roms/", 6)) p += 6;
	else if (!strncmp(p, "Roms/", 5)) p += 5;
	else if ((slash = strstr(p, "/Roms/"))) p = slash + 6;
	while (*p == '/') p++;
	if (!(slash = strchr(p, '/')) || slash == p || !slash[1]) return false;
	if ((size_t)(slash - p) >= fn || strlen(slash + 1) >= n) return false;
	snprintf(folder, fn, "%.*s", (int)(slash - p), p);
	snprintf(file, n, "%s", slash + 1);
	return true;
}

void coll_line_for(const char *folder, const char *file, char *out, size_t n)
{
	snprintf(out, n, "/Roms/%s/%s", folder ? folder : "", file ? file : "");
}

bool coll_game(int i, int k, char *folder, size_t fn, char *file, size_t n)
{
	if (i < 0 || i >= g_n || k < 0 || k >= g_coll[i].n) return false;
	return coll_parse(g_coll[i].line[k], folder, fn, file, n);
}

/* Whether `s` is the note `key`, its value into *value: "#home: X" is "X",
 * "#home" is "" */
static bool is_note(const char *s, const char *key, const char **value)
{
	size_t len = strlen(key);

	while (*s == ' ' || *s == '\t') s++;
	if (*s++ != '#') return false;
	while (*s == ' ' || *s == '\t') s++;
	if (strncasecmp(s, key, len)) return false;
	s += len;
	while (*s == ' ' || *s == '\t') s++;
	if (*s && *s++ != ':') return false;        /* "#home games of mine": a note */
	while (*s == ' ' || *s == '\t') s++;
	*value = s;
	return true;
}

/* The first note `key` of c, its line's place, or -1 */
static int note_at(const coll *c, const char *key, const char **value)
{
	for (int k = 0; k < c->n; k++)
		if (is_note(c->line[k], key, value)) return k;
	return -1;
}

/* The filter's next word, folded, into out, `*v` past it; `*no` when it is
 * one to leave out. False at the end. */
static bool next_term(const char **v, char *out, size_t n, bool *no)
{
	char word[COLL_FILTER];

	while (**v) {
		size_t len = strcspn(*v, ",");
		const char *w = *v;

		*v += len;
		if (**v) (*v)++;
		while (len && (*w == ' ' || *w == '\t')) { w++; len--; }
		*no = len && *w == '-';
		snprintf(word, sizeof word, "%.*s", (int)len, w);
		sr_fold(word, out, n);
		if (out[0]) return true;
	}
	return false;
}

int coll_filter_words(const char *filter)
{
	char t[COLL_FILTER];
	bool no;
	int n = 0;

	while (filter && next_term(&filter, t, sizeof t, &no)) n += !no;
	return n;
}

/* `v` as c's filter, NULL for none */
static void take_filter(coll *c, const char *v)
{
	const char *at;
	char t[COLL_FILTER];
	bool no;

	for (int k = 0; k < c->nterm; k++) free(c->term[k]);
	c->nterm = c->nwant = 0;
	if (!v) return;
	for (int out = 0; out < 2; out++)
		for (at = v; c->nterm < COLL_TERMS && next_term(&at, t, sizeof t, &no); )
			if (no == !!out && (c->term[c->nterm] = strdup(t))) {
				c->nterm++;
				c->nwant += !out;
			}
}

/* c's filter read again from its lines */
static void read_filter(coll *c)
{
	const char *v;

	take_filter(c, note_at(c, "match", &v) >= 0 ? v : NULL);
}

void coll_draft(const char *filter)
{
	take_filter(&g_draft, filter);
}

bool coll_home(int i, char *out, size_t n)
{
	const char *v;
	size_t len;

	if (i < 0 || i >= g_n || note_at(&g_coll[i], "home", &v) < 0) return false;
	if (!out || !n) return true;
	snprintf(out, n, "%s", *v ? v : coll_name(i));
	len = strlen(out);
	while (len && (out[len - 1] == ' ' || out[len - 1] == '\t')) out[--len] = '\0';
	return true;
}

void coll_home_tag(int i, char *out, size_t n)
{
	unsigned h = 2166136261u;
	char t[8];

	for (const unsigned char *p = (const unsigned char *)coll_name(i); *p; p++)
		h = (h ^ (unsigned)tolower(*p)) * 16777619u;
	t[0] = COLL_PIN_TAG;
	for (int k = 1; k < 7; k++, h /= 32) t[k] = "ABCDEFGHJKMNPQRSTUVWXYZ023456789"[h % 32];
	t[7] = '\0';
	snprintf(out, n, "%s", t);
}

bool coll_picture(int i, char *out, size_t n)
{
	int len;

	if (i < 0 || i >= g_n) return false;
	len = snprintf(out, n, "%s/%s/%s.png", g_card, COLL_DIR, g_coll[i].name);
	return len > 0 && (size_t)len < n;
}

const char *coll_filter(int i)
{
	const char *v;

	return i >= 0 && i < g_n && note_at(&g_coll[i], "match", &v) >= 0 ? v : "";
}

/* `want` in `in` from a word's start, both folded */
static bool holds(const char *in, const char *want)
{
	for (const char *p = in; (p = strstr(p, want)); p++)
		if (p == in || p[-1] == ' ') return true;
	return false;
}

bool coll_matches(int i, const char *title, const char *name)
{
	const coll *c;
	bool in = false;

	if (i != COLL_DRAFT && (i < 0 || i >= g_n)) return false;
	c = i == COLL_DRAFT ? &g_draft : &g_coll[i];
	for (int k = 0; !in && k < c->nwant; k++) in = holds(title, c->term[k]) || holds(name, c->term[k]);
	for (int k = c->nwant; in && k < c->nterm; k++) in = !holds(title, c->term[k]) && !holds(name, c->term[k]);
	return in;
}

/* A line that names a game: on the list, or "#without:" one the filter's */
static bool line_game(const char *line, bool *without, char *folder, size_t fn, char *file, size_t n)
{
	const char *v;

	*without = is_note(line, "without", &v);
	return coll_parse(*without ? v : line, folder, fn, file, n);
}

bool coll_without(int i, const char *folder, const char *file)
{
	char f[COLL_LINE], p[COLL_LINE];
	bool without;

	if (i < 0 || i >= g_n || !folder || !file) return false;
	for (int k = 0; k < g_coll[i].n; k++)
		if (line_game(g_coll[i].line[k], &without, f, sizeof f, p, sizeof p) && without &&
		    !strcasecmp(f, folder) && !strcmp(p, file))
			return true;
	return false;
}

int coll_games(int i)
{
	char folder[COLL_LINE], file[COLL_LINE];
	int count = 0;

	for (int k = 0; k < coll_lines(i); k++)
		count += coll_game(i, k, folder, sizeof folder, file, sizeof file);
	return count;
}

/* Line k of c names this game: its folder in any case, as a card's file
 * names are; its path as it is */
static bool line_is(const coll *c, int k, const char *folder, const char *file)
{
	char f[COLL_LINE], p[COLL_LINE];

	return coll_parse(c->line[k], f, sizeof f, p, sizeof p) &&
	       !strcasecmp(f, folder) && !strcmp(p, file);
}

bool coll_has(int i, const char *folder, const char *file)
{
	if (i < 0 || i >= g_n || !folder || !file) return false;
	for (int k = 0; k < g_coll[i].n; k++)
		if (line_is(&g_coll[i], k, folder, file)) return true;
	return false;
}

static bool write_list(const coll *c)
{
	char dir[600], path[800];
	FILE *f;

	dir_path(dir, sizeof dir);
	if (mkdir(dir, 0755) != 0 && errno != EEXIST) return false;
	if (!file_path(c, path, sizeof path) || !(f = atomic_open(path, 0644))) return false;
	for (int k = 0; k < c->n; k++)
		if (fprintf(f, "%s\n", c->line[k]) < 0) { atomic_abort(f, path); return false; }
	return atomic_commit(f, path);
}

bool coll_add(int i, const char *folder, const char *file)
{
	char line[COLL_LINE];
	coll *c;

	if (i < 0 || i >= g_n || !folder || !*folder || !file || !*file) return false;
	c = &g_coll[i];
	if (coll_has(i, folder, file)) return true;
	if (c->n >= COLL_LINES) return false;
	coll_line_for(folder, file, line, sizeof line);
	if (strlen(line) >= sizeof line - 1 || !push_line(c, line, strlen(line))) return false;
	if (write_list(c)) return true;
	free(c->line[--c->n]);
	return false;
}

/* The lines naming the game taken out of c, in memory, its "#without" ones
 * too when `both`; how many */
static int drop_game(coll *c, const char *folder, const char *file, bool both)
{
	char f[COLL_LINE], p[COLL_LINE];
	int k, w = 0, gone = 0;
	bool without;

	for (k = 0; k < c->n; k++) {
		if (line_game(c->line[k], &without, f, sizeof f, p, sizeof p) && (both || !without) &&
		    !strcasecmp(f, folder) && !strcmp(p, file)) { free(c->line[k]); gone++; continue; }
		c->line[w++] = c->line[k];
	}
	c->n = w;
	return gone;
}

bool coll_remove(int i, const char *folder, const char *file)
{
	if (i < 0 || i >= g_n || !folder || !file) return false;
	if (!drop_game(&g_coll[i], folder, file, false)) return true;
	return write_list(&g_coll[i]);
}

/* `name` with the spaces at its ends dropped, into out */
static void trimmed(const char *name, char *out, size_t n)
{
	size_t len;

	while (*name == ' ' || *name == '\t') name++;
	snprintf(out, n, "%s", name);
	len = strlen(out);
	while (len && (out[len - 1] == ' ' || out[len - 1] == '\t')) out[--len] = '\0';
}

coll_name_err coll_name_check(const char *name, int self)
{
	char t[COLL_NAME * 2];
	int at;

	if (!name) return COLL_NAME_EMPTY;
	trimmed(name, t, sizeof t);
	if (!t[0]) return COLL_NAME_EMPTY;
	if (strlen(t) >= COLL_NAME) return COLL_NAME_LONG;
	/* A dot first hides the file on the card (and ._ is macOS's own) */
	if (t[0] == '.') return COLL_NAME_BAD;
	for (const unsigned char *p = (const unsigned char *)t; *p; p++)
		if (*p < 0x20 || *p == 0x7f || strchr("/\\:*?\"<>|", *p)) return COLL_NAME_BAD;
	/* A dot last is dropped by Windows and by exFAT's tools */
	if (t[strlen(t) - 1] == '.') return COLL_NAME_BAD;
	at = coll_find(t);
	if (at >= 0 && at != self) return COLL_NAME_TAKEN;
	return COLL_NAME_OK;
}

/* Collection named `name` after a change of its place in the order */
static int index_of(const char *name)
{
	for (int i = 0; i < g_n; i++)
		if (!strcmp(g_coll[i].name, name)) return i;
	return -1;
}

/* A collection named `name` with these lines, its file written */
static int create(const char *name, const char *const *line, int n)
{
	/* The name checked first (coll_name_check), so it fits a name's field */
	char t[COLL_NAME];
	coll *c;
	bool ok = true;

	if (g_n >= COLL_MAX || coll_name_check(name, -1) != COLL_NAME_OK) return -1;
	trimmed(name, t, sizeof t);
	c = &g_coll[g_n];
	memset(c, 0, sizeof *c);
	snprintf(c->name, sizeof c->name, "%s", t);
	for (int k = 0; ok && k < n; k++) ok = push_line(c, line[k], strlen(line[k]));
	if (!ok || !write_list(c)) {
		coll_drop(c);
		return -1;
	}
	read_filter(c);
	g_n++;
	qsort(g_coll, (size_t)g_n, sizeof *g_coll, by_name);
	return index_of(t);
}

int coll_create(const char *name, const char *folder, const char *file)
{
	char line[COLL_LINE];
	const char *one = line;

	if (!folder || !*folder || !file || !*file) return -1;
	coll_line_for(folder, file, line, sizeof line);
	return create(name, &one, 1);
}

int coll_create_filter(const char *name, const char *filter, bool home)
{
	char match[COLL_FILTER + 16];
	const char *line[2] = { match, "#home" };

	if (!coll_filter_words(filter) || strlen(filter) >= COLL_FILTER) return -1;
	snprintf(match, sizeof match, "#match: %s", filter);
	return create(name, line, home ? 2 : 1);
}

bool coll_set(int i, const char *filter, bool home)
{
	char match[COLL_FILTER + 16];
	const char *put[2], *v;
	char was[COLL_LINE + 16] = "";
	coll *c, next;
	int n = 0;
	bool ok = true;

	if (i < 0 || i >= g_n || !filter || strlen(filter) >= COLL_FILTER) return false;
	c = &g_coll[i];
	next = *c;
	next.line = NULL;
	next.n = next.cap = next.nterm = next.nwant = 0;
	snprintf(match, sizeof match, "#match: %s", filter);
	if (filter[0]) put[n++] = match;
	/* A name of its own there ("#home: X") stays as it was written, and is
	 * kept while the collection is off the home ("#home-off: X") */
	if (note_at(c, "home", &v) >= 0 ? *v : note_at(c, "home-off", &v) >= 0)
		snprintf(was, sizeof was, home ? "#home: %s" : "#home-off: %s", v);
	if (was[0]) put[n++] = was;
	else if (home) put[n++] = "#home";
	for (int k = 0; ok && k < n; k++) ok = push_line(&next, put[k], strlen(put[k]));
	for (int k = 0; ok && k < c->n; k++)
		if (!is_note(c->line[k], "match", &v) && !is_note(c->line[k], "home", &v) &&
		    !is_note(c->line[k], "home-off", &v))
			ok = push_line(&next, c->line[k], strlen(c->line[k]));
	if (!ok || !write_list(&next)) {
		coll_drop(&next);
		return false;
	}
	coll_drop(c);
	*c = next;
	read_filter(c);
	return true;
}

bool coll_leave_out(int i, const char *folder, const char *file)
{
	char path[COLL_LINE], line[COLL_LINE + 16];
	coll *c;

	if (i < 0 || i >= g_n || !folder || !*folder || !file || !*file) return false;
	if (coll_without(i, folder, file)) return true;
	c = &g_coll[i];
	if (c->n >= COLL_LINES) return false;
	coll_line_for(folder, file, path, sizeof path);
	snprintf(line, sizeof line, "#without: %s", path);
	if (strlen(path) >= sizeof path - 1 || !push_line(c, line, strlen(line))) return false;
	if (write_list(c)) return true;
	free(c->line[--c->n]);
	return false;
}

int coll_rename(int i, const char *name)
{
	char t[COLL_NAME], from[800], to[800];
	struct stat its, there;
	coll renamed;

	if (i < 0 || i >= g_n || coll_name_check(name, i) != COLL_NAME_OK) return -1;
	trimmed(name, t, sizeof t);
	if (!strcmp(t, g_coll[i].name)) return i;
	/* Its new file is <name>.txt, whatever its old one's extension was */
	memset(&renamed, 0, sizeof renamed);
	memcpy(renamed.name, t, sizeof renamed.name);
	if (!file_path(&g_coll[i], from, sizeof from) || !file_path(&renamed, to, sizeof to)) return -1;
	if (rename(from, to) != 0) return -1;
	/* Its picture goes with it, but never over another that has the new name
	 * already: both stay, and the collection wears the one of its name. The
	 * same file under both names is its own, in other case. One the card did
	 * not rename stays too, and the collection wears Collections' */
	if (coll_picture(i, from, sizeof from) && stat(from, &its) == 0 &&
	    snprintf(to, sizeof to, "%s/%s/%s.png", g_card, COLL_DIR, t) < (int)sizeof to) {
		if (lstat(to, &there) == 0 && (there.st_dev != its.st_dev || there.st_ino != its.st_ino))
			fprintf(stderr, "coll: %s.png is there already, and %s.png stays\n", t, g_coll[i].name);
		else if (rename(from, to) != 0)
			fprintf(stderr, "coll: the picture of %s stays: %s\n", t, strerror(errno));
	}
	memcpy(g_coll[i].name, t, sizeof g_coll[i].name);
	g_coll[i].file[0] = '\0';
	qsort(g_coll, (size_t)g_n, sizeof *g_coll, by_name);
	return index_of(t);
}

bool coll_delete(int i)
{
	char path[800];

	if (i < 0 || i >= g_n || !file_path(&g_coll[i], path, sizeof path)) return false;
	if (unlink(path) != 0 && errno != ENOENT) return false;
	coll_drop(&g_coll[i]);
	memmove(&g_coll[i], &g_coll[i + 1], (size_t)(g_n - i - 1) * sizeof *g_coll);
	g_n--;
	memset(&g_coll[g_n], 0, sizeof g_coll[g_n]);
	return true;
}

int coll_follow(const char *folder, const char *file, const char *new_file)
{
	char f[COLL_LINE], p[COLL_LINE], line[COLL_LINE + 16];
	size_t at;
	int changed = 0;
	bool failed = false, without;

	if (!folder || !file || !new_file || !strcmp(file, new_file)) return 0;
	for (int i = 0; i < g_n; i++) {
		coll *c = &g_coll[i];
		bool any = false;
		char **was = c->n ? calloc((size_t)c->n, sizeof *was) : NULL;

		for (int k = 0; k < c->n; k++) {
			char *copy;

			if (!line_game(c->line[k], &without, f, sizeof f, p, sizeof p) ||
			    strcasecmp(f, folder) || strcmp(p, file))
				continue;
			at = without ? (size_t)snprintf(line, sizeof line, "#without: ") : 0;
			coll_line_for(f, new_file, line + at, sizeof line - at);
			if (!was || !(copy = strdup(line))) { failed = true; continue; }
			was[k] = c->line[k];
			c->line[k] = copy;
			any = true;
		}
		bool wrote = any && write_list(c);

		/* A list the card did not take keeps its lines here too, so that
		 * the same call can write them later */
		for (int k = 0; was && k < c->n; k++) {
			if (!was[k]) continue;
			if (wrote) free(was[k]);
			else { free(c->line[k]); c->line[k] = was[k]; }
		}
		free(was);
		if (wrote) changed++;
		else if (any) failed = true;
	}
	return failed ? -1 : changed;
}

int coll_forget(const char *folder, const char *file)
{
	int changed = 0;

	if (!folder || !file) return 0;
	for (int i = 0; i < g_n; i++)
		if (drop_game(&g_coll[i], folder, file, true) && write_list(&g_coll[i])) changed++;
	return changed;
}
