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

#define PM_MAGIC     "ZPM2"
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

/* What was at a pair's `to` when the go was said: a go said again at a later
 * start means that file or folder, and another one that has come to the
 * place since is not it. 'f' a file with its size and time, 'd' a folder, 0
 * nothing (a link is nothing). */
typedef struct { char kind; long long size, time; } pm_was;

static pm_was was_at(const char *path)
{
	const char *rel;
	const int r = root_of(path, &rel);
	pm_was w = { 0 };
	struct stat st;
	int fd;

	if (r < 0 || (fd = at_root(g_root[r])) < 0) return w;
	if (at_lstat(fd, rel, &st) == 0) {
		if (S_ISDIR(st.st_mode)) w.kind = 'd';
		else if (S_ISREG(st.st_mode)) w = (pm_was){ 'f', (long long)st.st_size, (long long)st.st_mtime };
	}
	close(fd);
	return w;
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
 * (pm_moved's: the card has it). `owe` is the listeners a told go has still
 * to be said to, by name: a listener takes the goes in their order, each
 * once, so one that could not write a go is not told a later one before it
 * (a later go's `from` can be an earlier one's `to`), and one that took a go
 * is never told it again. A go of the call's own is owed to them all. */
typedef struct { bool own; int first, n, tries; char **owe; int nowe; } pm_go;
typedef struct {
	char  **from, **to;
	pm_was *was;
	int     n, cap;
	pm_go  *go;
	int     ngo, capgo;
	bool    bad;               /* no memory: what was read is not all of it */
} pm_note;

static void go_free(pm_go *g)
{
	int i;

	for (i = 0; i < g->nowe; i++) free(g->owe[i]);
	free(g->owe);
	g->owe = NULL;
	g->nowe = 0;
}

static void note_free(pm_note *m)
{
	int i;

	for (i = 0; i < m->n; i++) { free(m->from[i]); free(m->to[i]); }
	for (i = 0; i < m->ngo; i++) go_free(&m->go[i]);
	free(m->from);
	free(m->to);
	free(m->was);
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

static bool go_owes(pm_go *g, const char *name)
{
	char **more = realloc(g->owe, (size_t)(g->nowe + 1) * sizeof *more);

	if (!more) return false;
	g->owe = more;
	if (!(g->owe[g->nowe] = strdup(name))) return false;
	g->nowe++;
	return true;
}

static bool go_owed(const pm_go *g, const char *name)
{
	int i;

	for (i = 0; i < g->nowe; i++)
		if (!strcmp(g->owe[i], name)) return true;
	return false;
}

static void go_paid(pm_go *g, const char *name)
{
	int i;

	for (i = 0; i < g->nowe; i++)
		if (!strcmp(g->owe[i], name)) {
			free(g->owe[i]);
			g->owe[i] = g->owe[--g->nowe];
			return;
		}
}

static bool note_pair(pm_note *m, const char *from, const char *to, pm_was was)
{
	if (!m->ngo) return false;
	if (m->n == m->cap) {
		const int cap = m->cap ? m->cap * 2 : 16;
		char **f = realloc(m->from, (size_t)cap * sizeof *f), **t;
		pm_was *w;

		if (!f) return false;
		m->from = f;
		if (!(t = realloc(m->to, (size_t)cap * sizeof *t))) return false;
		m->to = t;
		if (!(w = realloc(m->was, (size_t)cap * sizeof *w))) return false;
		m->was = w;
		m->cap = cap;
	}
	if (!(m->from[m->n] = strdup(from))) return false;
	if (!(m->to[m->n] = strdup(to))) { free(m->from[m->n]); return false; }
	m->was[m->n] = was;
	m->n++;
	m->go[m->ngo - 1].n++;
	return true;
}

/* The note as the card has it. A go whose "end" is not there was never
 * written whole, so nothing of it had begun: it and what is after it are
 * not read. A note with a line the call does not write (a pair that is no
 * pair, a go of no pairs, a count of starts it cannot have) was written by
 * other hands, and none of it is followed. */
static void note_read(pm_note *m)
{
	static char line[PM_PATH * 2 + 16];
	bool open = false, forged = false;
	int whole_n = 0, whole_go = 0;
	FILE *f;

	memset(m, 0, sizeof *m);
	if (!g_note[0] || !(f = fopen(g_note, "r"))) return;
	if (!fgets(line, sizeof line, f) || strcmp(line, PM_MAGIC "\n")) { fclose(f); return; }
	while (fgets(line, sizeof line, f)) {
		const size_t len = strlen(line);
		char *tab;

		if (!len || line[len - 1] != '\n') break;      /* cut, or longer than two paths */
		line[len - 1] = '\0';
		tab = strchr(line, '\t');
		if (tab) *tab++ = '\0';
		if (!open) {
			/* "move" or "moved", and how many starts have said it */
			const int tries = tab ? atoi(tab) : -1;

			if ((strcmp(line, "move") && strcmp(line, "moved")) || tries < 0 || tries > PM_TRIES) { forged = true; break; }
			if (!note_go(m, !strcmp(line, "move"), tries)) { m->bad = true; break; }
			open = true;
			continue;
		}
		if (!tab) {
			if (strcmp(line, "end") || !m->go[m->ngo - 1].n) { forged = true; break; }
			open = false;
			whole_n = m->n;
			whole_go = m->ngo;
			continue;
		}
		if (!strcmp(line, "owe")) {
			if (m->go[m->ngo - 1].nowe >= PM_LISTENERS || !tab[0]) { forged = true; break; }
			if (!go_owes(&m->go[m->ngo - 1], tab)) { m->bad = true; break; }
			continue;
		}
		{
			/* from, to, and what was at `to`: its kind, size and time */
			pm_was was = { 0 };
			char *more = strchr(tab, '\t');

			if (more) {
				*more++ = '\0';
				if (sscanf(more, "%c\t%lld\t%lld", &was.kind, &was.size, &was.time) != 3 ||
				    (was.kind != 'f' && was.kind != 'd')) { forged = true; break; }
			}
			if (!pair_ok(&(pm_pair){ line, tab }) || m->n >= PM_MAX * 8) { forged = true; break; }
			if (!note_pair(m, line, tab, was)) { m->bad = true; break; }
		}
	}
	fclose(f);
	if (forged) {
		fprintf(stderr, "paths: %s is no note of a go, and nothing of it is followed\n", g_note);
		whole_n = whole_go = 0;
	}
	/* What came after the last whole go goes */
	while (m->n > whole_n) { m->n--; free(m->from[m->n]); free(m->to[m->n]); }
	while (m->ngo > whole_go) go_free(&m->go[--m->ngo]);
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
		for (i = 0; i < m->go[g].nowe; i++) fprintf(f, "owe\t%s\n", m->go[g].owe[i]);
		for (i = 0; i < m->go[g].n; i++) {
			const int k = m->go[g].first + i;

			if (m->was[k].kind) fprintf(f, "%s\t%s\t%c\t%lld\t%lld\n", m->from[k], m->to[k], m->was[k].kind, m->was[k].size, m->was[k].time);
			else fprintf(f, "%s\t%s\n", m->from[k], m->to[k]);
		}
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

/* Go `g` taken out of the note, the goes after it a place up */
static void note_drop(pm_note *m, int g)
{
	go_free(&m->go[g]);
	memmove(&m->go[g], &m->go[g + 1], (size_t)(m->ngo - g - 1) * sizeof *m->go);
	m->ngo--;
}

/* ---- a go said ---------------------------------------------------------------------- */

static int listener(const char *name)
{
	int i;

	for (i = 0; i < g_nl; i++)
		if (!strcmp(g_l[i]->name, name)) return i;
	return -1;
}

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
 * link followed anywhere on the way (src/pathat.h), and the two folders
 * written out, as the lists are. A rename that was made and could not be
 * written out is a rename. */
static bool put(const char *from, const char *to)
{
	const char *fr, *tr, *leaf;
	const int a = root_of(from, &fr), b = root_of(to, &tr);
	bool ok = false;
	int fd, dir;

	if (a < 0 || a != b || (fd = at_root(g_root[a])) < 0) return false;
	if ((dir = at_parent(fd, tr, true, &leaf)) >= 0) {
		ok = at_rename(fd, fr, tr) >= 0;
		if (ok) fsync(dir);
		close(dir);
		if (ok && (dir = at_parent(fd, fr, false, &leaf)) >= 0) { fsync(dir); close(dir); }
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
		/* A pair whose `to` is not what it was when the go was said (gone,
		 * or another file there since) is left out */
		for (i = 0; i < g->n; i++) {
			const pm_was now = was_at(m->to[g->first + i]), then = m->was[g->first + i];

			if (now.kind && (!then.kind || (now.kind == then.kind && (now.kind == 'd' || (now.size == then.size && now.time == then.time)))))
				out[n++] = (pm_pair){ m->from[g->first + i], m->to[g->first + i] };
		}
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

/* The goes of `m` said, each to the listeners it is owed to, in order. A
 * listener that cannot write a go is told no later go (`held`): it takes
 * them in their order at a later start. True when the note changed. */
static bool note_say(pm_note *m)
{
	bool held[PM_LISTENERS] = { false }, changed = false;
	int g, i;

	for (g = 0; g < m->ngo; g++) {
		pm_go *go = &m->go[g];
		pm_pair *p = calloc((size_t)go->n + 1, sizeof *p);
		bool failed = false;
		int n;

		if (!p) return changed;
		n = go_pairs(m, go, p);
		if (go->own) {
			/* All of them, or the go is kept for them all */
			for (i = 0; i < g_nl; i++) failed = failed || held[i];
			if (!failed) failed = !say(p, n);
			if (failed) for (i = 0; i < g_nl; i++) held[i] = true;
		} else {
			/* One that is not here any more is owed nothing */
			for (i = go->nowe - 1; i >= 0; i--)
				if (listener(go->owe[i]) < 0) { go_paid(go, go->owe[i]); changed = true; }
			/* The others in the order they were named in */
			for (i = 0; i < g_nl; i++) {
				if (held[i] || !go_owed(go, g_l[i]->name)) continue;
				if (!n || g_l[i]->moved(p, n)) { go_paid(go, g_l[i]->name); changed = true; continue; }
				fprintf(stderr, "paths: %s could not be written for %s and %d more\n", g_l[i]->name, p[0].from, n - 1);
				held[i] = failed = true;
			}
			for (i = 0; i < go->nowe; i++) {
				const int l = listener(go->owe[i]);

				if (l >= 0) held[l] = true;
			}
		}
		free(p);
		if (go->own ? !failed : !go->nowe) {
			note_drop(m, g--);
			changed = true;
		} else if (failed && ++go->tries >= PM_TRIES) {
			/* A store that will never be written again (its card is gone)
			 * does not hold the note for ever, or the goes after it */
			fprintf(stderr, "paths: the go of %d, %s first, is given up after %d starts\n", go->n,
			        m->from[go->first], PM_TRIES);
			note_drop(m, g--);
			memset(held, 0, sizeof held);
			for (i = 0; i <= g; i++) {
				int k;

				for (k = 0; k < g_nl; k++)
					if (m->go[i].own || go_owed(&m->go[i], g_l[k]->name)) held[k] = true;
			}
			changed = true;
		} else if (failed) {
			changed = true;
		}
	}
	return changed;
}

bool pm_recover(void)
{
	pm_note m;
	bool none;

	note_read(&m);
	if (!m.ngo) {
		const bool bad = m.bad;

		note_free(&m);
		/* A file that is no note of a whole go: nothing had begun */
		if (!bad && g_note[0] && access(g_note, F_OK) == 0) unlink(g_note);
		return !bad;
	}
	/* With no memory to read it whole the note stays as it is, and nothing
	 * of it is said: a part of it written back would lose the rest */
	if (m.bad) { note_free(&m); return false; }
	fprintf(stderr, "paths: %d go%s not finished, %s first\n", m.ngo, m.ngo == 1 ? "" : "es", m.from[m.go[0].first]);
	if (note_say(&m)) note_write(&m);
	none = !m.ngo;
	note_free(&m);
	return none;
}

int pm_owed(void)
{
	pm_note m;
	int n;

	note_read(&m);
	n = m.bad ? 1 : m.ngo;
	note_free(&m);
	return n;
}

int pm_moved(const pm_pair *p, int n)
{
	pm_note m;
	pm_pair *q;
	bool noted;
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

	/* The go after what is written down already, owed to every listener,
	 * and whole on the card before one of them is told: a power cut between
	 * two of them is finished at the next start. Then all that is written
	 * down is said, this go last, each listener in the goes' order. */
	note_read(&m);
	noted = !m.bad && note_go(&m, false, 0);
	for (i = 0; i < g_nl && noted; i++) noted = go_owes(&m.go[m.ngo - 1], g_l[i]->name);
	for (i = 0; i < k && noted; i++) noted = note_pair(&m, q[i].from, q[i].to, was_at(q[i].to));
	if (noted) noted = note_write(&m);
	if (cut()) { note_free(&m); free(q); return -2; }
	if (noted) {
		if (note_say(&m)) note_write(&m);
	} else {
		/* With no note the listeners are told all the same: a power cut
		 * alone would leave them behind */
		say(q, k);
	}
	note_free(&m);
	free(q);
	return k;
}

int pm_move(const pm_pair *p, int n)
{
	pm_note m;
	pm_pair *q, *back;
	bool noted;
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
	memset(&m, 0, sizeof m);
	noted = note_go(&m, true, 0);
	for (i = 0; i < k && noted; i++) noted = note_pair(&m, q[i].from, q[i].to, (pm_was){ 0 });
	if (noted) noted = note_write(&m);
	note_free(&m);
	if (!noted) { free(q); return 0; }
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
			unlink(g_note);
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
	if (say(back, k)) unlink(g_note);
	free(q);
	return 0;
}

bool pm_in(const char *const *gone, int n, const char *path)
{
	int i;

	for (i = 0; i < n; i++)
		if (under(gone[i], path)) return true;
	return false;
}

int pm_removed(const char *const *path, int n)
{
	const char **gone;
	int i, k = 0;

	if (n <= 0) return 0;
	if (n > PM_MAX) return -1;
	for (i = 0; i < n; i++)
		if (!path[i] || strlen(path[i]) >= PM_PATH || root_of(path[i], NULL) < 0) return -1;
	if (!(gone = calloc((size_t)n, sizeof *gone))) return -1;
	for (i = 0; i < n; i++)
		if (!there(path[i])) gone[k++] = path[i];
	for (i = 0; i < g_nl && k; i++)
		if (g_l[i]->removed && !g_l[i]->removed(gone, k))
			fprintf(stderr, "paths: %s could not be written for %s, which is gone\n", g_l[i]->name, gone[0]);
	free(gone);
	return k;
}
