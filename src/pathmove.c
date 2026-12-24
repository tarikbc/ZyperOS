/* SPDX-License-Identifier: GPL-3.0-only */
/* "This path is now that path": see pathmove.h. */
#include "pathmove.h"

#include "atomic.h"
#include "pathat.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define PM_MAGIC     "ZPM1"
#define PM_LISTENERS 32

#ifdef PATHMOVE_CHECK
int pm_cut;
static int g_step;
/* True at the step the check cuts the power at */
static bool cut(void) { return pm_cut && ++g_step == pm_cut; }
#else
static bool cut(void) { return false; }
#endif

static const pm_listener *g_l[PM_LISTENERS];
static int                g_nl;
static char               g_note[PM_PATH];

void pm_listen(const pm_listener *l)
{
	if (l && g_nl < PM_LISTENERS) g_l[g_nl++] = l;
}

void pm_note_at(const char *file)
{
	snprintf(g_note, sizeof g_note, "%s", file ? file : "");
}

#define PM_ROOTS 4
static char g_root[PM_ROOTS][PM_PATH];
static int  g_nroot;

void pm_root(const char *root)
{
	if (!root) { g_nroot = 0; return; }
	if (g_nroot < PM_ROOTS && root[0] == '/' && strlen(root) < PM_PATH) snprintf(g_root[g_nroot++], PM_PATH, "%s", root);
}

/* The card `path` is on and its path from that card's top (not the top
 * itself), or -1: a path of no card, or one with a part that is empty, "."
 * or "..". What the note says is read from a card that other hands can
 * write, and the call renames what a go names: no path gets out of a card
 * by its spelling. */
static int root_of(const char *path, const char **rel)
{
	const char *part;
	int i;

	for (i = 0; i < g_nroot; i++) {
		const size_t rl = strlen(g_root[i]);

		if (strncmp(path, g_root[i], rl) || path[rl] != '/' || !path[rl + 1]) continue;
		for (part = path + rl + 1; ; part = strchr(part, '/') + 1) {
			const size_t len = strcspn(part, "/");

			if (!len || (len == 1 && part[0] == '.') || (len == 2 && part[0] == '.' && part[1] == '.')) return -1;
			if (!part[len]) break;
		}
		if (rel) *rel = path + rl + 1;
		return i;
	}
	return -1;
}

/* Whether `path` is `from` or in it */
static bool under(const char *from, const char *path)
{
	const size_t fl = strlen(from);

	return fl && !strncmp(path, from, fl) && (!path[fl] || path[fl] == '/');
}

bool pm_path(const pm_pair *p, int n, const char *path, char *out, size_t size)
{
	int i, w;

	for (i = 0; i < n; i++) {
		if (!under(p[i].from, path)) continue;
		w = snprintf(out, size, "%s%s", p[i].to, path + strlen(p[i].from));
		return w > 0 && (size_t)w < size;
	}
	return false;
}

/* Whether the card has it: looked at with no link followed on the way
 * (src/pathat.h), since a second card can hold links */
static bool there(const char *path)
{
	const char *rel;
	const int r = root_of(path, &rel);
	struct stat st;
	bool is;
	int fd;

	if (r < 0 || (fd = at_root(g_root[r])) < 0) return false;
	is = at_lstat(fd, rel, &st) == 0;
	close(fd);
	return is;
}

/* A pair a go can have: two paths of the cards, each spelled plainly */
static bool pair_ok(const pm_pair *p)
{
	return p->from && p->to && strlen(p->from) < PM_PATH && strlen(p->to) < PM_PATH && strcmp(p->from, p->to) &&
	       !strpbrk(p->from, "\t\n") && !strpbrk(p->to, "\t\n") && root_of(p->from, NULL) >= 0 &&
	       root_of(p->to, NULL) >= 0;
}

/* ---- what is written down ----------------------------------------------------------- */

/* The goes, in order. A go is `own` (pm_move's: its renames are the call's,
 * and it is finished or taken back by where its first pair is) or told
 * (pm_moved's: the card has it). */
typedef struct { bool own; int first, n, tries; } pm_go;
typedef struct {
	char  **from, **to;
	int     n, cap;
	pm_go  *go;
	int     ngo, capgo;
	bool    bad;               /* no memory: what was read is not all of it */
} pm_note;

static void note_free(pm_note *m)
{
	int i;

	for (i = 0; i < m->n; i++) { free(m->from[i]); free(m->to[i]); }
	free(m->from);
	free(m->to);
	free(m->go);
	memset(m, 0, sizeof *m);
}

static bool note_go(pm_note *m, bool own, int tries)
{
	if (m->ngo == m->capgo) {
		const int cap = m->capgo ? m->capgo * 2 : 4;
		pm_go *g = realloc(m->go, (size_t)cap * sizeof *g);

		if (!g) return false;
		m->go = g;
		m->capgo = cap;
	}
	m->go[m->ngo++] = (pm_go){ .own = own, .first = m->n, .n = 0, .tries = tries };
	return true;
}

static bool note_pair(pm_note *m, const char *from, const char *to)
{
	if (!m->ngo) return false;
	if (m->n == m->cap) {
		const int cap = m->cap ? m->cap * 2 : 16;
		char **f = realloc(m->from, (size_t)cap * sizeof *f), **t;

		if (!f) return false;
		m->from = f;
		if (!(t = realloc(m->to, (size_t)cap * sizeof *t))) return false;
		m->to = t;
		m->cap = cap;
	}
	if (!(m->from[m->n] = strdup(from))) return false;
	if (!(m->to[m->n] = strdup(to))) { free(m->from[m->n]); return false; }
	m->n++;
	m->go[m->ngo - 1].n++;
	return true;
}

/* The note as the card has it. A go whose "end" is not there was never
 * written whole, so nothing of it had begun: it and what is after it are
 * not read. */
static void note_read(pm_note *m)
{
	char *line = NULL;
	size_t cap = 0;
	ssize_t len;
	bool open = false, forged = false;
	int whole_n = 0, whole_go = 0;
	FILE *f;

	memset(m, 0, sizeof *m);
	if (!g_note[0] || !(f = fopen(g_note, "r"))) return;
	if ((len = getline(&line, &cap, f)) < 0 || strcmp(line, PM_MAGIC "\n")) { free(line); fclose(f); return; }
	while ((len = getline(&line, &cap, f)) > 0) {
		char *tab;

		if (line[len - 1] != '\n') break;               /* cut */
		line[len - 1] = '\0';
		if (!open) {
			/* "move" or "moved", and how many starts have said it */
			char *tries = strchr(line, '\t');

			if (tries) *tries++ = '\0';
			if (strcmp(line, "move") && strcmp(line, "moved")) break;
			if (!note_go(m, !strcmp(line, "move"), tries ? atoi(tries) : 0)) { m->bad = true; break; }
			open = true;
			continue;
		}
		if (!strcmp(line, "end")) {
			/* A go of no pairs is no go: the file is not a note of ours */
			if (!m->go[m->ngo - 1].n) { forged = true; break; }
			open = false;
			whole_n = m->n;
			whole_go = m->ngo;
			continue;
		}
		if (!(tab = strchr(line, '\t'))) break;
		*tab++ = '\0';
		/* A pair the call would not take is not one it wrote: the card's
		 * file was written by other hands, and none of it is followed */
		if (!pair_ok(&(pm_pair){ line, tab }) || m->n >= PM_MAX * 8) { forged = true; break; }
		if (!note_pair(m, line, tab)) { m->bad = true; break; }
	}
	free(line);
	fclose(f);
	if (forged) {
		fprintf(stderr, "paths: %s is no note of a go, and nothing of it is followed\n", g_note);
		whole_n = whole_go = 0;
	}
	/* What came after the last whole go goes */
	while (m->n > whole_n) { m->n--; free(m->from[m->n]); free(m->to[m->n]); }
	m->ngo = whole_go;
}

/* Whole on the card before anything changes: the file, and the folder that
 * names it. With no goes, the note taken away. */
static bool note_write(const pm_note *m)
{
	char dir[PM_PATH], *slash;
	FILE *f;
	int g, i, fd;

	if (!g_note[0]) return false;
	if (!m->ngo) return unlink(g_note) == 0 || errno == ENOENT;
	if (!(f = atomic_open(g_note, 0644))) return false;
	fputs(PM_MAGIC "\n", f);
	for (g = 0; g < m->ngo; g++) {
		fprintf(f, "%s\t%d\n", m->go[g].own ? "move" : "moved", m->go[g].tries);
		for (i = 0; i < m->go[g].n; i++) fprintf(f, "%s\t%s\n", m->from[m->go[g].first + i], m->to[m->go[g].first + i]);
		fputs("end\n", f);
	}
	if (ferror(f)) { atomic_abort(f, g_note); return false; }
	if (!atomic_commit(f, g_note)) return false;
	snprintf(dir, sizeof dir, "%s", g_note);
	if ((slash = strrchr(dir, '/'))) {
		*slash = '\0';
		if ((fd = open(dir, O_RDONLY)) >= 0) { fsync(fd); close(fd); }
	}
	return true;
}

/* ---- a go said ---------------------------------------------------------------------- */

/* Every listener told. False when one could not write. */
static bool say(const pm_pair *p, int n)
{
	bool ok = true;
	int i;

	if (!n) return true;
	for (i = 0; i < g_nl; i++)
		if (!g_l[i]->moved(p, n)) {
			fprintf(stderr, "paths: %s could not be written for %s and %d more\n", g_l[i]->name, p[0].from, n - 1);
			ok = false;
		}
	return ok;
}

/* `from` to `to` on the same card, the folders above `to` made, with no
 * link followed anywhere on the way (src/pathat.h) */
static bool put(const char *from, const char *to)
{
	const char *fr, *tr, *leaf;
	const int a = root_of(from, &fr), b = root_of(to, &tr);
	bool ok = false;
	int fd, dir;

	if (a < 0 || a != b || (fd = at_root(g_root[a])) < 0) return false;
	if ((dir = at_parent(fd, tr, true, &leaf)) >= 0) {
		close(dir);
		ok = at_rename(fd, fr, tr) == 0;
	}
	close(fd);
	return ok;
}

/* A folder made for a move that was taken back, if it is left empty */
static void unmake(const char *to)
{
	char b[PM_PATH], *slash;
	const char *rel;
	int r, fd;

	snprintf(b, sizeof b, "%s", to);
	if (!(slash = strrchr(b, '/'))) return;
	*slash = '\0';
	if ((r = root_of(b, &rel)) < 0 || (fd = at_root(g_root[r])) < 0) return;
	at_unlink(fd, rel, AT_REMOVEDIR);
	close(fd);
}

/* One go that is written down, as the card is: the pairs a listener is to
 * hear, into `out` (room for the go's n). For a told go, each pair whose
 * `to` is there. For one of the call's own, the first pair decides: at its
 * `to`, each other pair that is still at its `from` is moved after it and
 * the listeners hear the go; at its `from`, each other pair is moved back
 * and they hear it turned round. Neither place or both: other hands changed
 * the card since, there is nothing to follow, and nobody hears of it. */
static int go_pairs(const pm_note *m, const pm_go *g, pm_pair *out)
{
	const char *f0, *t0;
	bool moved;
	int i, n = 0;

	if (g->n <= 0) return 0;
	f0 = m->from[g->first];
	t0 = m->to[g->first];
	if (!g->own) {
		for (i = 0; i < g->n; i++)
			if (there(m->to[g->first + i])) out[n++] = (pm_pair){ m->from[g->first + i], m->to[g->first + i] };
		return n;
	}
	if (there(f0) == there(t0)) return 0;
	moved = there(t0);
	for (i = 0; i < g->n; i++) {
		const char *f = m->from[g->first + i], *t = m->to[g->first + i];
		const char *a = moved ? f : t, *b = moved ? t : f;

		if (i && there(a) && !there(b)) {
			put(a, b);
			if (!moved) unmake(a);
		}
		out[n++] = (pm_pair){ a, b };
	}
	if (!moved) unmake(t0);
	return n;
}

bool pm_recover(void)
{
	pm_note m, left = { 0 };
	bool whole = true;
	int g, i;

	note_read(&m);
	if (!m.ngo) {
		note_free(&m);
		/* A file that is no note of a whole go: nothing had begun */
		if (g_note[0] && there(g_note)) unlink(g_note);
		return true;
	}
	for (g = 0; g < m.ngo && whole; g++) {
		pm_pair *p = calloc((size_t)m.go[g].n + 1, sizeof *p);
		int n;

		if (!p) { whole = false; break; }
		if (m.go[g].n <= 0) { free(p); continue; }
		fprintf(stderr, "paths: a go of %d was not finished, %s first\n", m.go[g].n, m.from[m.go[g].first]);
		n = go_pairs(&m, &m.go[g], p);
		if (!say(p, n)) {
			/* Kept as it is, for the next start: PM_TRIES of them. A store
			 * that will never be written again (its card is gone) does not
			 * hold the note for ever, or make each start say the go again. */
			if (m.go[g].tries + 1 >= PM_TRIES) {
				fprintf(stderr, "paths: the go of %d, %s first, is given up after %d starts\n", m.go[g].n,
				        m.from[m.go[g].first], PM_TRIES);
				free(p);
				continue;
			}
			whole = note_go(&left, m.go[g].own, m.go[g].tries + 1);
			for (i = 0; i < m.go[g].n && whole; i++)
				whole = note_pair(&left, m.from[m.go[g].first + i], m.to[m.go[g].first + i]);
		}
		free(p);
	}
	/* With no memory to say which goes are left, the note stays as it is:
	 * all of it is said again, which changes nothing where it was heard */
	whole = whole && note_write(&left) && !left.ngo;
	note_free(&left);
	note_free(&m);
	return whole;
}

/* The go written down after what is there already. False when it could not
 * be. */
static bool note_add(bool own, const pm_pair *p, int n)
{
	pm_note m;
	bool ok;
	int i;

	note_read(&m);
	ok = !m.bad && note_go(&m, own, 0);
	for (i = 0; i < n && ok; i++) ok = note_pair(&m, p[i].from, p[i].to);
	if (ok) ok = note_write(&m);
	note_free(&m);
	return ok;
}

/* The last go written down, taken out: it is done */
static void note_done(void)
{
	pm_note m;

	note_read(&m);
	if (m.ngo) {
		m.ngo--;
		note_write(&m);
		m.ngo++;
	}
	note_free(&m);
}

int pm_moved(const pm_pair *p, int n)
{
	pm_pair *q;
	bool ok;
	int i, k = 0;

#ifdef PATHMOVE_CHECK
	g_step = 0;
#endif
	if (n <= 0) return 0;
	if (n > PM_MAX) return -1;
	for (i = 0; i < n; i++)
		if (!pair_ok(&p[i])) return -1;
	if (!(q = calloc((size_t)n, sizeof *q))) return -1;
	for (i = 0; i < n; i++)
		if (there(p[i].to)) q[k++] = p[i];
	if (!k) { free(q); return 0; }
	/* What is still written down is said first: the goes keep their order */
	pm_recover();
	/* With no note the listeners are told all the same: a power cut alone
	 * would leave them behind */
	ok = note_add(false, q, k);
	if (cut()) { free(q); return -2; }
	if (say(q, k)) {
		if (ok) note_done();
	} else {
		k = -1;
	}
	free(q);
	return k;
}

int pm_move(const pm_pair *p, int n)
{
	pm_pair *q, *back;
	int i, k = 0, done = 0;

#ifdef PATHMOVE_CHECK
	g_step = 0;
#endif
	if (n <= 0 || n > PM_MAX) return 0;
	for (i = 0; i < n; i++) {
		const size_t fl = pair_ok(&p[i]) ? strlen(p[i].from) : 0;

		if (!fl) return 0;
		/* A rename is on one card */
		if (root_of(p[i].from, NULL) != root_of(p[i].to, NULL)) return 0;
		/* Into itself, on a card that does not tell capitals apart too */
		if (!strncasecmp(p[i].to, p[i].from, fl) && (!p[i].to[fl] || p[i].to[fl] == '/')) return 0;
		if (there(p[i].to)) return 0;
	}
	if (!there(p[0].from)) return 0;
	/* One at a time: while a go is still written down there is no other */
	if (!pm_recover()) return 0;
	if (!(q = calloc((size_t)n * 2, sizeof *q))) return 0;
	back = q + n;
	for (i = 0; i < n; i++)
		if (there(p[i].from)) { q[k] = p[i]; back[k++] = (pm_pair){ p[i].to, p[i].from }; }
	if (!note_add(true, q, k)) { free(q); return 0; }
	if (cut()) { free(q); return -2; }

	for (i = 0; i < g_nl; i++) {
		if (!g_l[i]->moved(q, k)) {
			fprintf(stderr, "paths: %s stays: %s could not be written\n", q[0].from, g_l[i]->name);
			break;
		}
		if (cut()) { free(q); return -2; }
	}
	if (i == g_nl) {
		for (done = 0; done < k; done++) {
			if (!put(q[done].from, q[done].to)) {
				fprintf(stderr, "paths: %s stays: the card would not move it to %s\n", q[done].from, q[done].to);
				break;
			}
			if (cut()) { free(q); return -2; }
		}
		if (done == k) {
			note_done();
			free(q);
			return k;
		}
		/* What moved goes back, the last first */
		while (done-- > 0) { put(q[done].to, q[done].from); unmake(q[done].to); }
	}
	/* Turned back: every listener, the ones not asked yet too (a path they
	 * do not know changes nothing). One that will not be written keeps the
	 * go written down: the next start turns it back, the first pair being
	 * where it was. */
	unmake(q[0].to);
	if (say(back, k)) note_done();
	free(q);
	return 0;
}
