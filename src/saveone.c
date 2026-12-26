/* SPDX-License-Identifier: GPL-3.0-only */
/* One save is one thing, whatever number of files it is (src/saveone.h) */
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

#include "psfo.h"
#include "saveone.h"
#include "syncfile.h"

#define MARK ".sync-conflict-"
#define MARK_LEN (sizeof MARK - 1 + 23)   /* and 20261211-143012-BRK0C11 */
#define SFO "PARAM.SFO"

/* The files the cores name after a game (what Delete Game takes,
 * src/gamedel.c): the folder, and the end of the name */
#define ENDS 6
typedef struct { const char *dir, *end; } part;
static const struct { const char *core; bool folder; part p[ENDS + 1]; } CORES[] = {
	{ "PSP", true, { { NULL, NULL } } },
	{ "fbneo", false, { { "", ".nv" }, { "", ".hi" }, { "", ".fs" }, { "", ".memcard" }, { NULL, NULL } } },
	{ "mame2003-plus", false,
	  { { "nvram", ".nv" }, { "hi", ".hi" }, { "cfg", ".cfg" }, { "diff", ".dif" }, { NULL, NULL } } },
	{ "reicast", false, { { "", ".eeprom" }, { "", ".nvmem" }, { "", ".nvmem2" }, { NULL, NULL } } },
	{ "openbor", false,
	  { { "Saves", ".sav" }, { "Saves", ".hi" }, { "Saves", ".scr" }, { "Saves", ".cfg" }, { "Saves", ".inp" },
	    { "Saves", ".controls" }, { NULL, NULL } } },
};
#define NCORES ((int)(sizeof CORES / sizeof CORES[0]))
#define PSP_DIR "SAVEDATA"

/* ---- names --------------------------------------------------------------- */

/* A file name of a save: not hidden, not Sync's own, one line of the note */
static bool name_ok(const char *s)
{
	size_t l = strlen(s);
	const unsigned char *c;

	if (!l || l >= SAVEONE_NAME || s[0] == '.' || (l > 12 && !strcmp(s + l - 12, ".zyperos-new"))) return false;
	for (c = (const unsigned char *)s; *c; c++)
		if (*c < 32 || *c == 127 || *c == '/') return false;
	return true;
}

/* A conflict copy's name without its mark into `own`, whose change won into
 * `won` ("" when the name does not say). False: it is no copy's name */
static bool unmark(const char *name, char *own, size_t n, char won[8])
{
	const char *m = strstr(name, MARK), *end;

	won[0] = '\0';
	if (!m || m == name) return false;
	end = strchr(m + 1, '.');
	/* the first dot after the mark's own is where the ending starts; a name
	 * with no ending has none */
	if (!end) end = m + strlen(m);
	if ((size_t)(end - m) == MARK_LEN) snprintf(won, 8, "%.7s", end - 7);
	return snprintf(own, n, "%.*s%s", (int)(m - name), name, end) < (int)n;
}

static bool ends_in(const char *s, const char *end)
{
	size_t l = strlen(s), e = strlen(end);

	return l > e && !strcasecmp(s + l - e, end);
}

bool saveone_of(const char *core, const char *rel, saveone *out)
{
	char dir[SAVEONE_REL], own[SAVEONE_NAME + 32], won[8];
	const char *name;
	int c, i;

	memset(out, 0, sizeof *out);
	if (!core || !rel || snprintf(dir, sizeof dir, "%s", rel) >= (int)sizeof dir) return false;
	for (c = 0; c < NCORES && strcmp(CORES[c].core, core); c++) { }
	if (c == NCORES) return false;
	name = strrchr(rel, '/');
	dir[name ? name - rel : 0] = '\0';
	name = name ? name + 1 : rel;
	if (!name_ok(name)) return false;
	if (!unmark(name, own, sizeof own, won)) snprintf(own, sizeof own, "%s", name);
	out->core = c;
	if (CORES[c].folder) {
		size_t l = strlen(PSP_DIR);

		if (strncasecmp(dir, PSP_DIR "/", l + 1) || !name_ok(dir + l + 1)) return false;
		return snprintf(out->name, sizeof out->name, "%s", dir + l + 1) < (int)sizeof out->name;
	}
	for (i = 0; CORES[c].p[i].end; i++) {
		if (strcasecmp(dir, CORES[c].p[i].dir) || !ends_in(own, CORES[c].p[i].end)) continue;
		snprintf(out->name, sizeof out->name, "%.*s", (int)(strlen(own) - strlen(CORES[c].p[i].end)), own);
		return name_ok(out->name);
	}
	return false;
}

bool saveone_named(const char *core, const char *name, saveone *out)
{
	int c;

	memset(out, 0, sizeof *out);
	for (c = 0; core && c < NCORES && strcmp(CORES[c].core, core); c++) { }
	if (!core || c == NCORES || !name || !name_ok(name)) return false;
	out->core = c;
	snprintf(out->name, sizeof out->name, "%s", name);
	return true;
}

const char *saveone_core(const saveone *s)
{
	return s->core < 0 || s->core >= NCORES ? "" : CORES[s->core].core;
}

const char *saveone_dir(const saveone *s, int i)
{
	static _Thread_local char dir[SAVEONE_REL];
	const part *p;
	int k, j;

	if (s->core < 0 || s->core >= NCORES || !name_ok(s->name)) return NULL;
	if (CORES[s->core].folder) {
		snprintf(dir, sizeof dir, PSP_DIR "/%s", s->name);
		return i ? NULL : dir;
	}
	/* each folder once */
	for (p = CORES[s->core].p, k = 0; p[k].end; k++) {
		for (j = 0; j < k && strcmp(p[j].dir, p[k].dir); j++) { }
		if (j == k && !i--) return p[k].dir;
	}
	return NULL;
}

bool saveone_older(const char *root, const saveone *s, const char *stamp, char *out, size_t n)
{
	size_t l = strlen(s->name);

	/* Room for the stamp in a name of 255 bytes, and no letter cut */
	if (l > 200) for (l = 200; l && ((unsigned char)s->name[l] & 0xc0) == 0x80; l--) { }
	return snprintf(out, n, "%s/.stversions/%.*s %s", root, (int)l, s->name, stamp) < (int)n;
}

static bool path_of(const char *root, const char *rel, char *out, size_t n)
{
	return snprintf(out, n, "%s/%s", root, rel) < (int)n;
}

/* `rel` into the folder it is in, below `root`, and its name */
static const char *dir_of(const char *root, const char *rel, char *dir, size_t n)
{
	const char *slash = strrchr(rel, '/');
	int l = slash ? snprintf(dir, n, "%s/%.*s", root, (int)(slash - rel), rel) : snprintf(dir, n, "%s", root);

	if (l >= (int)n) return NULL;
	return slash ? slash + 1 : rel;
}

/* A plain file; no link is followed */
static bool plain(const char *path, struct stat *st)
{
	return !lstat(path, st) && S_ISREG(st->st_mode);
}

/* ---- what is on the card -------------------------------------------------- */

static int by_rel(const void *a, const void *b) { return strcasecmp(a, b); }

/* The files of `s` in one folder of it (`sub`, below `root`), into `out`.
 * False when they do not fit or the folder can't be read */
static bool read_dir(const char *root, const char *sub, const saveone *s, saveone_files *out)
{
	char dir[1200], rel[SAVEONE_REL], own[SAVEONE_NAME + 32], won[8];
	struct dirent *e;
	struct stat st;
	saveone is;
	DIR *d;
	bool ok = true;

	if (!path_of(root, sub, dir, sizeof dir)) return false;
	if (!(d = opendir(dir))) return errno == ENOENT;
	while (ok && (errno = 0, e = readdir(d))) {
		char p[1800];
		bool copy;
		int i;

		if (snprintf(rel, sizeof rel, "%s%s%s", sub, *sub ? "/" : "", e->d_name) >= (int)sizeof rel ||
		    !saveone_of(CORES[s->core].core, rel, &is) || strcasecmp(is.name, s->name) ||
		    snprintf(p, sizeof p, "%s/%s", dir, e->d_name) >= (int)sizeof p || !plain(p, &st))
			continue;
		copy = unmark(e->d_name, own, sizeof own, won);
		if (copy && snprintf(rel, sizeof rel, "%s%s%s", sub, *sub ? "/" : "", own) >= (int)sizeof rel) continue;
		for (i = 0; i < out->n && strcasecmp(out->f[i].rel, rel); i++) { }
		if (i == SAVEONE_FILES) {
			ok = false;
			break;
		}
		if (i == out->n) {
			memset(&out->f[out->n++], 0, sizeof out->f[0]);
			snprintf(out->f[i].rel, sizeof out->f[i].rel, "%s", rel);
		}
		if (!copy) {
			/* the name as the card has it, not as a copy spells it */
			snprintf(out->f[i].rel, sizeof out->f[i].rel, "%s", rel);
			continue;
		}
		/* Two copies of one file: more than two versions, or one that was
		 * never decided. A copy that does not say whose change won */
		if (out->f[i].copy[0] || !won[0]) out->known = false;
		snprintf(out->f[i].copy, sizeof out->f[i].copy, "%s%s%s", sub, *sub ? "/" : "", e->d_name);
		snprintf(out->f[i].won, sizeof out->f[i].won, "%s", won);
	}
	if (errno) ok = false;
	closedir(d);
	return ok;
}

static bool read_files(const char *root, const saveone *s, saveone_files *out)
{
	const char *sub;
	int i;

	memset(out, 0, sizeof *out);
	out->known = true;
	if (!saveone_dir(s, 0)) return false;
	for (i = 0; (sub = saveone_dir(s, i)); i++)
		if (!read_dir(root, sub, s, out)) return false;
	qsort(out->f, (size_t)out->n, sizeof out->f[0], by_rel);
	return true;
}

bool saveone_read(const char *root, const saveone *s, const syncconfl_session *ses, int nses, saveone_files *out)
{
	char maker[2][8] = { "", "" }, p[1800], by[8];
	struct stat st;
	int i, v;

	if (!read_files(root, s, out)) return false;
	for (i = 0; i < out->n; i++) {
		if (!out->f[i].copy[0]) continue;
		out->copies++;
		/* The file is the one's whose change won, its copy the other's. The
		 * first winner is side 0; a second one is side 1; a third is a third
		 * handheld, and nothing says which files are one save */
		for (v = 0; v < 2 && out->side[v][0] && strcmp(out->side[v], out->f[i].won); v++) { }
		if (v == 2) out->known = false;
		else memcpy(out->side[v], out->f[i].won, sizeof out->side[v]);
		if (!path_of(root, out->f[i].rel, p, sizeof p) || !plain(p, &st)) out->known = false;
	}
	/* Who was playing when each copy was written: all of a version's are one
	 * handheld's, or it is no version */
	for (i = 0; out->known && i < out->n; i++) {
		if (!out->f[i].copy[0]) continue;
		v = !strcmp(out->side[0], out->f[i].won) ? 1 : 0;
		if (!path_of(root, out->f[i].copy, p, sizeof p) || !plain(p, &st)) out->known = false;
		else if (syncconfl_played_at(ses, nses, st.st_mtime, by)) {
			if ((maker[v][0] && strcmp(maker[v], by)) || (out->side[v][0] && strcmp(out->side[v], by)) ||
			    !strcmp(out->side[!v], by))
				out->known = false;
			snprintf(maker[v], sizeof maker[v], "%s", by);
		}
	}
	for (v = 0; v < 2; v++)
		if (!out->side[v][0]) memcpy(out->side[v], maker[v], sizeof out->side[v]);
	if (!out->copies) out->known = false;
	return true;
}

const char *saveone_in(const saveone_files *f, int i, int v)
{
	int winner;

	if (i < 0 || i >= f->n || !f->f[i].copy[0]) return i < 0 || i >= f->n ? "" : f->f[i].rel;
	winner = strcmp(f->side[0], f->f[i].won) ? 1 : 0;
	return v == winner ? f->f[i].rel : f->f[i].copy;
}

/* ---- one version taken ----------------------------------------------------- */

#define NOTE ".one-save.zyperos-new"
#define NOTE_HEAD "zyperos-one-save\t1\t"
#define NOTE_END "end\n"

/* A folder's names out on the card */
static bool dir_out(const char *dir)
{
	int fd = open(dir, O_RDONLY | O_DIRECTORY);
	bool ok;

	if (fd < 0) return errno == ENOENT;   /* nothing was put in it */
	ok = !fsync(fd);
	close(fd);
	return ok;
}

/* The note written whole before anything moves: written in place, and good
 * only with its last line there, so a note without it is none */
static bool note_write(const char *root, const char *text, size_t n)
{
	char p[1200];
	int fd;
	bool ok;

	if (!path_of(root, NOTE, p, sizeof p) || (fd = open(p, O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0644)) < 0)
		return false;
	ok = write(fd, text, n) == (ssize_t)n && !fsync(fd);
	if (close(fd)) ok = false;
	if (ok) ok = dir_out(root);
	if (!ok) unlink(p);
	return ok;
}

/* One file of the version: `keep` under `rel`'s name, the other one into the
 * older copies. Said again at a later start: a `keep` that is gone has its name
 * already */
static bool file_take(const char *root, const char *older, const char *rel, const char *keep)
{
	char dir[1200], kdir[1200], vdir[1200], p[1800];
	const char *file = dir_of(root, rel, dir, sizeof dir), *kfile = dir_of(root, keep, kdir, sizeof kdir);
	struct stat st;
	int l;

	if (!file || !kfile || strcmp(dir, kdir)) return false;
	l = (int)(file - rel);
	if (snprintf(vdir, sizeof vdir, "%s%s%.*s", older, l ? "/" : "", l ? l - 1 : 0, rel) >= (int)sizeof vdir ||
	    !path_of(root, keep, p, sizeof p))
		return false;
	if (strcmp(rel, keep) && lstat(p, &st)) {
		if (errno != ENOENT || !path_of(root, rel, p, sizeof p)) return false;
		/* and neither is there: deleted since, nothing to do */
		if (lstat(p, &st)) return errno == ENOENT;
		kfile = file;
	}
	/* Out on the card in the older copies first, then in the folder it was in */
	return syncconfl_resolve_into(dir, vdir, file, kfile) && dir_out(vdir) && dir_out(dir);
}

/* The note's lines done, each of them; then the note is gone */
static bool note_do(const char *root, char *text)
{
	char p[1200], older[1200], core[32], stamp[16], *line = text, *next, *tab;
	saveone s, is;
	bool ok = true;

	/* "zyperos-one-save<TAB>1<TAB><core><TAB><when>" */
	if (strncmp(line, NOTE_HEAD, sizeof NOTE_HEAD - 1) || !(next = strchr(line, '\n'))) return false;
	*next = '\0';
	if (!(tab = strchr(line + sizeof NOTE_HEAD - 1, '\t')) || strlen(tab + 1) != 15 || strspn(tab + 1, "0123456789-") != 15) return false;
	*tab = '\0';
	snprintf(core, sizeof core, "%s", line + sizeof NOTE_HEAD - 1);
	snprintf(stamp, sizeof stamp, "%s", tab + 1);
	memset(&s, 0, sizeof s);
	for (line = next + 1; strcmp(line, NOTE_END); line = next + 1) {
		if (!(next = strchr(line, '\n')) || !(tab = strchr(line, '\t'))) return false;
		*next = *tab = '\0';
		/* A name in it is one of this save's, or nothing is done with it */
		if (!saveone_of(core, line, &is) || (s.name[0] && strcmp(is.name, s.name)) || !saveone_of(core, tab + 1, &s) ||
		    strcasecmp(is.name, s.name)) {
			ok = false;
			continue;
		}
		s = is;
		ok &= saveone_older(root, &s, stamp, older, sizeof older) && file_take(root, older, line, tab + 1);
	}
	if (!ok || !path_of(root, NOTE, p, sizeof p)) return false;
	return !unlink(p) && dir_out(root);
}

bool saveone_take(const char *root, const saveone *s, const saveone_files *f, int v)
{
	saveone_files *now;
	char *text = NULL, stamp[32];
	time_t t = time(NULL);
	struct tm tm;
	size_t n = 0;
	FILE *m;
	int i;
	bool ok, same;

	if (!f->known || v < 0 || v > 1 || !saveone_end(root)) return false;
	/* As it was when the question was asked, or nothing moves */
	if (!(now = malloc(sizeof *now))) return false;
	same = read_files(root, s, now) && now->n == f->n;
	for (i = 0; same && i < f->n; i++) same = !strcmp(now->f[i].rel, f->f[i].rel) && !strcmp(now->f[i].copy, f->f[i].copy);
	free(now);
	if (!same || !(m = open_memstream(&text, &n))) return false;
	localtime_r(&t, &tm);
	strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &tm);
	fprintf(m, NOTE_HEAD "%s\t%s\n", CORES[s->core].core, stamp);
	for (i = 0; i < f->n; i++)
		if (f->f[i].copy[0]) fprintf(m, "%s\t%s\n", f->f[i].rel, saveone_in(f, i, v));
	fputs(NOTE_END, m);
	ok = !ferror(m);
	ok = !fclose(m) && ok && note_write(root, text, n) && note_do(root, text);
	free(text);
	return ok;
}

bool saveone_end(const char *root)
{
	char p[1200], *text;
	struct stat st;
	size_t n = 0;
	bool ok;

	if (!path_of(root, NOTE, p, sizeof p)) return false;
	if (lstat(p, &st)) return errno == ENOENT || errno == ENOTDIR;
	if (!S_ISREG(st.st_mode) || !(text = syncfile_read(p, 1u << 20, &n))) return false;
	/* Its last line not there: no note yet, and nothing had moved */
	if (n < sizeof NOTE_END || strlen(text) != n || strcmp(text + n - (sizeof NOTE_END - 1), NOTE_END) ||
	    text[n - sizeof NOTE_END] != '\n')
		ok = !unlink(p);
	else ok = note_do(root, text);
	free(text);
	return ok;
}

/* ---- whether a save is a whole one ----------------------------------------- */

/* The files a PARAM.SFO lists (SAVEDATA_FILE_LIST: a name in 13 bytes, a hash
 * in 16, 3 more), each asked for in `f`, there and not empty. False for one
 * that is not, or a PARAM.SFO that can't be read */
static bool sfo_list_there(const char *root, const char *sfo, const saveone_files *f)
{
	char p[1800], name[14];
	unsigned char *b;
	const unsigned char *e;
	size_t n = 0, len;
	bool ok, bad;
	int k;

	if (!path_of(root, sfo, p, sizeof p) || !(b = (unsigned char *)syncfile_read(p, 1u << 20, &n))) return false;
	e = psfo_find(b, n, "SAVEDATA_FILE_LIST", &len, &bad);
	ok = !bad;
	for (; e && ok && len >= 32 && *e; e += 32, len -= 32) {
		snprintf(name, sizeof name, "%.13s", (const char *)e);
		ok = false;
		for (k = 0; k < f->n && !ok; k++) {
			const char *slash = strrchr(f->f[k].rel, '/');
			struct stat st;

			ok = !strcasecmp(slash ? slash + 1 : f->f[k].rel, name) && path_of(root, f->f[k].rel, p, sizeof p) &&
			     plain(p, &st) && st.st_size > 0;
		}
	}
	free(b);
	return ok;
}

static bool later(const struct stat *a, const struct stat *b)
{
#ifdef __APPLE__
	const struct timespec *x = &a->st_mtimespec, *y = &b->st_mtimespec;
#else
	const struct timespec *x = &a->st_mtim, *y = &b->st_mtim;
#endif
	return x->tv_sec != y->tv_sec ? x->tv_sec > y->tv_sec : x->tv_nsec > y->tv_nsec;
}

saveone_look saveone_whole(const char *root, const saveone *s)
{
	saveone_files *f = malloc(sizeof *f);
	saveone_look is = SAVEONE_NONE;
	struct stat st, list = { 0 }, last = { 0 };
	const char *sfo = NULL;
	char p[1800];
	int i, others = 0;

	if (!f) return SAVEONE_NONE;
	if (!read_files(root, s, f)) f->n = 0;
	for (i = 0; i < f->n; i++) {
		const char *slash = strrchr(f->f[i].rel, '/');

		if (!path_of(root, f->f[i].rel, p, sizeof p) || !plain(p, &st)) continue;
		if (is == SAVEONE_NONE) is = SAVEONE_SEEMS;
		if (!st.st_size) is = SAVEONE_PART;
		if (CORES[s->core].folder && !strcasecmp(slash ? slash + 1 : f->f[i].rel, SFO)) {
			sfo = f->f[i].rel;
			list = st;
		} else if (!others++ || later(&st, &last)) last = st;
	}
	if (is == SAVEONE_SEEMS && CORES[s->core].folder &&
	    (!sfo || !sfo_list_there(root, sfo, f) || (others && later(&list, &last))))
		is = SAVEONE_PART;
	free(f);
	return is;
}
