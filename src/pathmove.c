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
#define PM_NOTE_MAX  (PM_MAX * 8)   /* the pairs one note holds, kept goes and all */

#ifdef PATHMOVE_CHECK
int pm_cut;
static int g_step;
/* True at the step the check cuts the power at, and from then on */
static bool cut(void) { return pm_cut && ++g_step >= pm_cut; }
static bool cut_now(void) { return pm_cut && g_step >= pm_cut; }
#else
static bool cut(void) { return false; }
static bool cut_now(void) { return false; }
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

static void roots_close(void);

void pm_root(const char *root)
{
	roots_close();
	if (!root) { g_nroot = 0; return; }
	if (g_nroot < PM_ROOTS && root[0] == '/' && strlen(root) < PM_PATH) snprintf(g_root[g_nroot++], PM_PATH, "%s", root);
}

/* A card's top, open for the length of one call of this file: a go of four
 * thousand pairs looks at the card twice for each, and opened the top anew
 * for every look */
static int g_rfd[PM_ROOTS];        /* the descriptor + 1; 0 not open */

static int root_fd(int r)
{
	if (!g_rfd[r]) g_rfd[r] = at_root(g_root[r]) + 1;
	return g_rfd[r] - 1;
}

static void roots_close(void)
{
	int i;

	for (i = 0; i < PM_ROOTS; i++) {
		if (g_rfd[i] > 0) close(g_rfd[i] - 1);
		g_rfd[i] = 0;
	}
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

	if (r < 0 || (fd = root_fd(r)) < 0) return false;
	is = at_lstat(fd, rel, &st) == 0;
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

/* The goes, in order. A go is told (pm_moved's: the card has it), gone
 * (pm_removed's: its paths are deleted) or the call's own (pm_move's: its
 * renames are the call's). `owe` is the listeners a go has still to be said
 * to, by name: a listener takes the goes in their order, each once, so one
 * that could not write a go is told no later go before it (a later go's
 * `from` can be an earlier one's `to`, and a delete can be of a place an
 * earlier go moved something from), and one that took a go is never told it
 * again. A go of the call's own is in the note only across a power cut: the
 * next start finishes it or takes it back, by where its first pair is, and
 * from then on it is a told go of the pairs that were so decided. */
typedef enum { GO_TOLD, GO_OWN, GO_GONE } go_kind;
static const char *const GO_WORD[] = { "moved", "move", "gone" };
typedef struct { go_kind kind; int first, n, tries; char **owe; int nowe; } pm_go;
typedef struct {
	char  **from, **to;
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
	free(m->go);
	memset(m, 0, sizeof *m);
}

static bool note_go(pm_note *m, go_kind kind, int tries)
{
	if (m->ngo == m->capgo) {
		const int cap = m->capgo ? m->capgo * 2 : 4;
		pm_go *g = realloc(m->go, (size_t)cap * sizeof *g);

		if (!g) return false;
		m->go = g;
		m->capgo = cap;
	}
	m->go[m->ngo++] = (pm_go){ .kind = kind, .first = m->n, .n = 0, .tries = tries };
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

/* A path a "gone" go can have: one of a card, spelled plainly */
static bool gone_ok(const char *path)
{
	return path && strlen(path) < PM_PATH && !strpbrk(path, "\t\n") && root_of(path, NULL) >= 0;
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
			/* The go's kind, and how many starts have said it */
			const int tries = tab ? atoi(tab) : -1;
			int kind;

			for (kind = 0; kind < 3; kind++)
				if (!strcmp(line, GO_WORD[kind])) break;
			if (kind == 3 || tries < 0 || tries > PM_TRIES) { forged = true; break; }
			if (!note_go(m, (go_kind)kind, tries)) { m->bad = true; break; }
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
		/* A pair; for what is gone, its path twice */
		if (m->n >= PM_NOTE_MAX ||
		    !(m->go[m->ngo - 1].kind == GO_GONE ? gone_ok(line) && !strcmp(line, tab) : pair_ok(&(pm_pair){ line, tab }))) {
			forged = true;
			break;
		}
		if (!note_pair(m, line, tab)) { m->bad = true; break; }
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
		fprintf(f, "%s\t%d\n", GO_WORD[m->go[g].kind], m->go[g].tries);
		for (i = 0; i < m->go[g].nowe; i++) fprintf(f, "owe\t%s\n", m->go[g].owe[i]);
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

/* The folder that holds `path`, written out */
static void sync_parent(const char *path)
{
	const char *rel, *leaf;
	const int r = root_of(path, &rel);
	int fd, dir;

	if (r < 0 || (fd = root_fd(r)) < 0) return;
	if ((dir = at_parent(fd, rel, false, &leaf)) >= 0) { fsync(dir); close(dir); }
}

/* Whether two paths are in one folder */
static bool same_parent(const char *a, const char *b)
{
	const char *sa = strrchr(a, '/'), *sb = strrchr(b, '/');

	return sa && sb && sa - a == sb - b && !strncmp(a, b, (size_t)(sa - a));
}

/* `from` to `to` on the same card, the folders above `to` made, with no
 * link followed anywhere on the way (src/pathat.h). With `sync` the two
 * folders are written out, as the lists are; a go of many renames writes
 * each folder out once at its end (puts_sync). A rename that was made and
 * could not be written out is a rename. */
static bool put(const char *from, const char *to, bool sync)
{
	const char *fr, *tr, *leaf;
	const int a = root_of(from, &fr), b = root_of(to, &tr);
	bool ok = false;
	int fd, dir;

	if (a < 0 || a != b || (fd = root_fd(a)) < 0) return false;
	if ((dir = at_parent(fd, tr, true, &leaf)) >= 0) {
		close(dir);
		ok = at_rename(fd, fr, tr) >= 0;
	}
	if (ok && sync) { sync_parent(to); sync_parent(from); }
	return ok;
}

/* The folders of `k` renames written out, each once where the renames that
 * follow one another are of the same two folders: sixty-four loose songs
 * into Singles are two folders, not a hundred and twenty-eight */
static void puts_sync(const pm_pair *q, int k)
{
	int i;

	for (i = 0; i < k; i++) {
		if (i && same_parent(q[i].to, q[i - 1].to) && same_parent(q[i].from, q[i - 1].from)) continue;
		sync_parent(q[i].to);
		sync_parent(q[i].from);
	}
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
	if ((r = root_of(b, &rel)) < 0 || (fd = root_fd(r)) < 0) return;
	at_unlink(fd, rel, AT_REMOVEDIR);
}

/* A go of the call's own that a power cut stopped, settled as the card is,
 * and made a told go of what was so decided: the first pair at its `to`,
 * each other pair still at its `from` is moved after it, and the listeners
 * are to hear the go; at its `from`, each other pair is moved back, and they
 * are to hear it turned round (the pairs' ends are changed over). Owed to
 * every listener. False when the first pair is at neither place or both:
 * other hands changed the card since, and there is nothing to follow. */
static bool own_settle(pm_note *m, pm_go *g)
{
	const char *f0 = m->from[g->first], *t0 = m->to[g->first];
	bool moved;
	int i;

	if (there(f0) == there(t0)) return false;
	moved = there(t0);
	for (i = 0; i < g->n; i++) {
		char **f = &m->from[g->first + i], **t = &m->to[g->first + i];
		const char *a = moved ? *f : *t, *b = moved ? *t : *f;

		if (i && there(a) && !there(b)) {
			put(a, b, true);
			if (!moved) unmake(a);
		}
		if (!moved) { char *x = *f; *f = *t; *t = x; }
	}
	if (!moved) unmake(m->from[g->first]);
	g->kind = GO_TOLD;
	for (i = 0; i < g_nl; i++)
		if (!go_owes(g, g_l[i]->name)) return false;
	return true;
}

static int by_from(const void *a, const void *b)
{
	return strcmp(((const pm_pair *)a)->from, ((const pm_pair *)b)->from);
}

/* Whether no pair of the go ends where another begins: none of its `to`s is
 * a `from` of it, in one, or over one. Such a go said twice is said once;
 * one with a swap or a chain in it is not (the swap is swapped back). */
static bool go_plain(const pm_pair *p, int n)
{
	pm_pair *by = malloc((size_t)(n ? n : 1) * sizeof *by), key;
	char up[PM_PATH];
	bool plain = true;
	int i;

	if (!by) return false;
	memcpy(by, p, (size_t)n * sizeof *by);
	qsort(by, (size_t)n, sizeof *by, by_from);
	for (i = 0; i < n && plain; i++) {
		char *slash;
		int lo = 0, hi = n;

		/* A `from` that is this `to` or a folder it is in */
		snprintf(up, sizeof up, "%s", p[i].to);
		for (;;) {
			key.from = up;
			if (bsearch(&key, by, (size_t)n, sizeof *by, by_from)) { plain = false; break; }
			if (!(slash = strrchr(up, '/')) || slash == up) break;
			*slash = '\0';
		}
		/* A `from` in this `to`: the first one after "<to>/" by name */
		snprintf(up, sizeof up, "%s/", p[i].to);
		while (lo < hi) {
			const int mid = (lo + hi) / 2;

			if (strcmp(by[mid].from, up) < 0) lo = mid + 1; else hi = mid;
		}
		if (lo < n && !strncmp(by[lo].from, up, strlen(up))) plain = false;
	}
	free(by);
	return plain;
}

/* The goes of `m` said, each to the listeners it is owed to, in order. A
 * listener that cannot write a go is told no later go (`held`): it takes
 * them in their order at a later time. What a go's listeners took is
 * written down before the next go is said to anybody; for a go with a swap
 * or a chain in it, after each listener, since that go said twice is not
 * said once. A pass ends where the note cannot be written: what is not
 * written down as taken must not be followed by a later go. `start` is the
 * launcher's start, which counts for a listener whose store is lost. */
static void note_say(pm_note *m, bool start)
{
	bool held[PM_LISTENERS] = { false };
	int g, i;

	for (g = 0; g < m->ngo; g++) {
		pm_go *go = &m->go[g];
		pm_pair *p;
		const char **gone;
		bool failed = false, changed = false, plain = true;
		int n = go->n;

		if (go->kind == GO_OWN) {
			/* Nobody is told a later go before this one is settled */
			for (i = 0; i < g_nl; i++) failed = failed || held[i];
			if (failed) { for (i = 0; i < g_nl; i++) held[i] = true; continue; }
			if (!own_settle(m, go)) {
				note_drop(m, g--);
				if (!note_write(m)) return;
				continue;
			}
			changed = true;
		}
		if (!(p = calloc((size_t)n + 1, sizeof *p)) || !(gone = calloc((size_t)n + 1, sizeof *gone))) { free(p); return; }
		for (i = 0; i < n; i++) {
			p[i] = (pm_pair){ m->from[go->first + i], m->to[go->first + i] };
			gone[i] = p[i].from;
		}
		if (go->kind == GO_TOLD) plain = go_plain(p, n);
		/* One that is not here any more is owed nothing */
		for (i = go->nowe - 1; i >= 0; i--)
			if (listener(go->owe[i]) < 0) { go_paid(go, go->owe[i]); changed = true; }
		/* The others in the order they were named in */
		for (i = 0; i < g_nl; i++) {
			bool took;

			if (held[i] || !go_owed(go, g_l[i]->name)) continue;
			took = go->kind == GO_GONE ? !g_l[i]->removed || g_l[i]->removed(gone, n) : g_l[i]->moved(p, n);
			if (!took) {
				fprintf(stderr, "paths: %s could not be written for %s and %d more\n", g_l[i]->name, p[0].from, n - 1);
				held[i] = failed = true;
				continue;
			}
			go_paid(go, g_l[i]->name);
			changed = true;
			if (!plain) {
				if (!note_write(m)) { free(p); free(gone); return; }
				changed = false;
				if (cut()) { free(p); free(gone); return; }
			}
		}
		for (i = 0; i < g_nl; i++)
			if (go_owed(go, g_l[i]->name)) held[i] = true;
		free(p);
		free(gone);
		if (!go->nowe) {
			note_drop(m, g--);
			changed = true;
		} else if (failed && start) {
			/* A go is given up only for a listener that says its store is
			 * lost (its card is out for good), after PM_TRIES starts: that
			 * one does not hold the note for ever. A store that is there
			 * and cannot be written is asked again at every start. */
			go->tries = go->tries < PM_TRIES ? go->tries + 1 : PM_TRIES;
			changed = true;
			for (i = go->nowe - 1; i >= 0 && go->tries >= PM_TRIES; i--) {
				const int l = listener(go->owe[i]);

				if (l < 0 || !g_l[l]->lost || !g_l[l]->lost()) continue;
				fprintf(stderr, "paths: the go of %d, %s first, is given up for %s after %d starts: its store is lost\n",
				        go->n, m->from[go->first], g_l[l]->name, PM_TRIES);
				go_paid(go, g_l[l]->name);
			}
			if (!go->nowe) note_drop(m, g--);
		}
		if (changed && !note_write(m)) return;
		if (cut()) return;
	}
}

static bool recover_(bool start)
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
	if (start) fprintf(stderr, "paths: %d go%s not finished, %s first\n", m.ngo, m.ngo == 1 ? "" : "es", m.from[m.go[0].first]);
	note_say(&m, start);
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

/* A go after what is written down already, owed to the listeners that hear
 * its kind, and whole on the card before one of them is told: a power cut
 * between two of them is finished at the next start. Then all that is
 * written down is said, this go last, each listener in the goes' order.
 * `from` and `to` are the go's `k` pairs (for what is gone, the path twice).
 * False when the note could not be written: nothing was said. */
static bool go_noted(go_kind kind, const char *const *from, const char *const *to, int k)
{
	pm_note m;
	bool noted;
	int i;

	note_read(&m);
	noted = !m.bad && m.n + k <= PM_NOTE_MAX && note_go(&m, kind, 0);
	for (i = 0; i < g_nl && noted; i++)
		if (kind != GO_GONE || g_l[i]->removed) noted = go_owes(&m.go[m.ngo - 1], g_l[i]->name);
	for (i = 0; i < k && noted; i++) noted = note_pair(&m, from[i], to[i]);
	if (noted) noted = note_write(&m);
	if (noted && !cut()) note_say(&m, false);
	note_free(&m);
	return noted;
}

/* The note could not be written (the card is full, or would not give it):
 * the go is said all the same, since a power cut alone would leave the
 * listeners behind, and at once to each that is owed nothing. One that is
 * owed an earlier go cannot take this one before it: it is not told, and
 * the log says so. */
static void say_unnoted(go_kind kind, const pm_pair *q, const char *const *gone, int k)
{
	pm_note was;
	int g, i;

	note_read(&was);
	for (i = 0; i < g_nl; i++) {
		if (kind == GO_GONE && !g_l[i]->removed) continue;
		for (g = 0; g < was.ngo; g++)
			if (was.go[g].kind == GO_OWN || go_owed(&was.go[g], g_l[i]->name)) break;
		if (g < was.ngo) fprintf(stderr, "paths: %s is not told of %s: the note could not be written\n", g_l[i]->name, gone[0]);
		else if (!(kind == GO_GONE ? g_l[i]->removed(gone, k) : g_l[i]->moved(q, k)))
			fprintf(stderr, "paths: %s could not be written for %s\n", g_l[i]->name, gone[0]);
	}
	note_free(&was);
}

static int moved_(const pm_pair *p, int n)
{
	const char **from, **to;
	pm_pair *q;
	int i, k = 0;

#ifdef PATHMOVE_CHECK
	g_step = 0;
#endif
	if (n <= 0) return 0;
	if (n > PM_MAX) return -1;
	for (i = 0; i < n; i++)
		if (!pair_ok(&p[i])) return -1;
	if (!(q = calloc((size_t)n, sizeof *q)) || !(from = calloc((size_t)n * 2, sizeof *from))) { free(q); return -1; }
	to = from + n;
	for (i = 0; i < n; i++)
		if (there(p[i].to)) { q[k] = p[i]; from[k] = p[i].from; to[k++] = p[i].to; }
	if (k && !go_noted(GO_TOLD, from, to, k) && !cut_now()) say_unnoted(GO_TOLD, q, from, k);
	free(from);
	free(q);
	return cut_now() ? -2 : k;
}

static int move_(const pm_pair *p, int n)
{
	pm_note m;
	pm_pair *q;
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
	/* One at a time: while a go is still written down there is no other.
	 * What is written down is said again first, which is no start. */
	if (!recover_(false)) return 0;
	if (!(q = calloc((size_t)n, sizeof *q))) return 0;
	for (i = 0; i < n; i++)
		if (there(p[i].from)) q[k++] = p[i];
	memset(&m, 0, sizeof m);
	noted = note_go(&m, GO_OWN, 0);
	for (i = 0; i < k && noted; i++) noted = note_pair(&m, q[i].from, q[i].to);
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
			if (!put(q[done].from, q[done].to, false)) {
				fprintf(stderr, "paths: %s stays: the card would not move it to %s\n", q[done].from, q[done].to);
				break;
			}
			if (cut()) { free(q); return -2; }
		}
		if (done == k) {
			/* Written out before the note goes: with the note there, a
			 * power cut is settled by where the first pair is */
			puts_sync(q, k);
			unlink(g_note);
			free(q);
			return k;
		}
		/* What moved goes back, the last first */
		while (done-- > 0) { put(q[done].to, q[done].from, true); unmake(q[done].to); }
	}
	/* Turned back: the go is settled as the card is, its first pair being
	 * where it was, which makes it a told go turned round, said to every
	 * listener, the ones not asked yet too (a path they do not know changes
	 * nothing). One that will not be written is owed it as it was said:
	 * whatever is done with the folder after, it hears this first. */
	unmake(q[0].to);
	recover_(false);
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

static int removed_(const char *const *path, int n)
{
	const char **gone;
	int i, k = 0;

#ifdef PATHMOVE_CHECK
	g_step = 0;
#endif
	if (n <= 0) return 0;
	if (n > PM_MAX) return -1;
	for (i = 0; i < n; i++)
		if (!gone_ok(path[i])) return -1;
	if (!(gone = calloc((size_t)n, sizeof *gone))) return -1;
	/* Gone is what the card says is not there; a card that would not be
	 * read says nothing */
	for (i = 0; i < n; i++) {
		const char *rel;
		const int r = root_of(path[i], &rel);
		const int fd = root_fd(r);
		struct stat st;

		if (fd >= 0 && at_lstat(fd, rel, &st) != 0 && errno == ENOENT) gone[k++] = path[i];
	}
	/* In the listeners' order with the moves: one that is owed a go takes
	 * this after it. A place that is gone can be one an earlier go moved a
	 * file from, or to. */
	for (i = 0; i < g_nl; i++)
		if (g_l[i]->removed) break;
	if (k && i < g_nl && !go_noted(GO_GONE, gone, gone, k)) say_unnoted(GO_GONE, NULL, gone, k);
	free(gone);
	return k;
}

bool pm_recover(void)
{
	const bool r = recover_(true);

	roots_close();
	return r;
}

int pm_moved(const pm_pair *p, int n)
{
	const int r = moved_(p, n);

	roots_close();
	return r;
}

int pm_move(const pm_pair *p, int n)
{
	const int r = move_(p, n);

	roots_close();
	return r;
}

int pm_removed(const char *const *path, int n)
{
	const int r = removed_(path, n);

	roots_close();
	return r;
}
