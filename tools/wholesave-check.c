/* SPDX-License-Identifier: GPL-3.0-only */
/* A save written over the one before (src/wholesave.h), the power gone at
 * every step of it, on scratch folders.
 *
 * The header's own calls to the system are this file's: each write, each
 * new length, each new name goes on a list, and an fsync says which of them are out.
 * A cut leaves what is out and any part of the rest, in any order: writes out and
 * others not, one cut in two at a sector, a length with zeros or with an
 * older file's bytes in it, a name with no file behind it. Such a card is made for real,
 * the next start's wholesave_mend runs on it, and the save has to be the one before
 * or the new one, all files of one of them; the new one alone once the
 * writer said that it is done. The next start is cut the same way.
 *
 * The card has a table of its places in use too, as FAT32 and exFAT: Linux
 * writes it at any fsync, but after the entry of the file that is synced. An
 * entry out before the table that has the file's new places is a save lost.
 *
 * Every fsync there is needed: with any one of them a lie, a save is lost
 * in some cut, or the run says so (the last rows).
 *
 *   wholesave-check [SEED]            the rows
 *   wholesave-check --mend ROOT       wholesave_mend on a folder, its answer
 *                                     (for cards made from a core's own calls) */
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

static int s_open(const char *p, int fl, ...);
static int s_close(int fd);
static ssize_t s_pwrite(int fd, const void *b, size_t n, off_t at);
static int s_ftruncate(int fd, off_t n);
static int s_fsync(int fd);
static int s_mkdir(const char *p, mode_t m);
static int s_statvfs(const char *p, struct statvfs *f);
static time_t s_time(time_t *t);
#define open s_open
#define close s_close
#define pwrite s_pwrite
#define ftruncate s_ftruncate
#define fsync s_fsync
#define mkdir s_mkdir
#define statvfs(p, f) s_statvfs(p, f)
#define time s_time
#include "../src/wholesave.h"
#undef open
#undef close
#undef pwrite
#undef ftruncate
#undef fsync
#undef mkdir
#undef statvfs
#undef time

#define PATHS 24
#define STEPS 400
#define FDS   256

enum { WRITE, LENGTH, NAME };
/* made, out: the moments it was made and was out on the card, as clock_ counts them */
typedef struct { int kind, path; off_t at; size_t n; unsigned char *b; int made, out; } step;
#define NOT_OUT (1 << 30)
static struct { char p[600]; bool dir; unsigned char *b; size_t n; bool there; time_t t; } base[PATHS];   /* what the card had before the list */
static int nbase;
static step steps[STEPS]; static int nsteps, clock_;
static int fd_path[FDS];
static bool watched; static char card[300];
static bool grown[PATHS]; static int ahead;     /* new places that the table on the card has not; entries that went out before it */
static int lie, syncs; static bool no_room; static time_t later;
/* A card that fails: `dead` answers no flush; the file whose name ends so has a bad place, so that its flush, or a write to it, is an error;
 * and full from the write number `full` on: nothing grows any more */
static bool dead; static const char *bad_flush, *bad_write; static int full; static bool full_now;
static bool ends(int fd, const char *with)
{
	char p[1100]; size_t l = strlen(with), n;

#ifdef F_GETPATH
	if (fcntl(fd, F_GETPATH, p)) return false;
#else
	char link[64]; ssize_t k; snprintf(link, sizeof link, "/proc/self/fd/%d", fd); k = readlink(link, p, sizeof p - 1); if (k < 0) return false; p[k] = 0;
#endif
	n = strlen(p); return n >= l && !strcmp(p + n - l, with);
}
static unsigned rnd = 1;
static unsigned roll(unsigned n) { rnd = rnd * 1103515245u + 12345u; return (rnd >> 8) % n; }

static int path_id(const char *p)
{
	int i;

	for (i = 0; i < nbase; i++) if (!strcmp(base[i].p, p)) return i;
	if (nbase == PATHS) { printf("too many paths\n"); exit(2); }
	memset(&base[nbase], 0, sizeof base[0]);
	snprintf(base[nbase].p, sizeof base[0].p, "%s", p);
	return nbase++;
}
static void put_step(int kind, int path, off_t at, const void *b, size_t n)
{
	step *s = &steps[nsteps++];

	if (nsteps == STEPS) { printf("too many steps\n"); exit(2); }
	*s = (step){ kind, path, at, n, NULL, clock_, NOT_OUT };
	if (b) { s->b = malloc(n + 1); memcpy(s->b, b, n); }
	clock_++;
}
static int s_open(const char *p, int fl, ...)
{
	struct stat st; bool new = watched && (fl & O_CREAT) && lstat(p, &st);
	int fd = open(p, fl, 0666);

	if (fd >= FDS) { printf("too many files\n"); exit(2); }
	if (fd >= 0) { fd_path[fd] = watched ? path_id(p) : -1; if (new) put_step(NAME, fd_path[fd], 0, NULL, 0); }
	return fd;
}
static int s_close(int fd) { fd_path[fd] = -1; return close(fd); }
static ssize_t s_pwrite(int fd, const void *b, size_t n, off_t at)
{
	struct stat now;

	if (full && !--full) full_now = no_room = true;
	if (full_now && !fstat(fd, &now) && at + (off_t)n > now.st_size) { errno = ENOSPC; return -1; }
	if (bad_write && ends(fd, bad_write)) { errno = EIO; return -1; }
	if (watched) {
		struct stat st;

		if (!fstat(fd, &st) && at + (off_t)n > st.st_size) grown[fd_path[fd]] = true;
		put_step(WRITE, fd_path[fd], at, b, n);
	}
	return pwrite(fd, b, n, at);
}
static int s_ftruncate(int fd, off_t n) { if (watched) put_step(LENGTH, fd_path[fd], n, NULL, 0); return ftruncate(fd, n); }
static int s_mkdir(const char *p, mode_t m)
{
	int r = mkdir(p, m);

	if (!r && watched) { base[path_id(p)].dir = true; put_step(NAME, path_id(p), 0, NULL, 0); }
	return r;
}
static int s_fsync(int fd)
{
	char dir[600], real_[1200]; struct stat st; int i;

	if (dead || (bad_flush && ends(fd, bad_flush))) { errno = EIO; return -1; }
	if (!watched) return 0;
	if (++syncs == lie) { clock_++; return 0; }
	if (fstat(fd, &st)) return -1;
	ahead += S_ISREG(st.st_mode) && grown[fd_path[fd]];
	memset(grown, 0, sizeof grown);
	for (i = 0; i < nsteps; i++) {
		step *s = &steps[i];

		if (s->out != NOT_OUT) continue;
		if (!S_ISDIR(st.st_mode)) { if (s->kind != NAME && s->path == fd_path[fd]) s->out = clock_; continue; }
		if (s->kind != NAME) continue;
		/* The folder alone that has the name in it */
		snprintf(dir, sizeof dir, "%s", base[s->path].p); *strrchr(dir, '/') = 0;
		snprintf(real_, sizeof real_, "%s", base[fd_path[fd]].p);
		{ struct stat a, b; if (!stat(dir, &a) && !stat(real_, &b) && a.st_ino == b.st_ino) s->out = clock_; }
	}
	clock_++;
	return 0;
}
static int s_statvfs(const char *p, struct statvfs *f) { int r = (statvfs)(p, f); if (no_room) f->f_bavail = 0; return r; }
static time_t s_time(time_t *t) { (void)t; return time(NULL) + later; }

/* ---- files ---- */
static void *slurp(const char *p, size_t *n)
{
	struct stat st; unsigned char *b; int fd = open(p, O_RDONLY);

	if (fd < 0) return NULL;
	fstat(fd, &st); b = malloc((size_t)st.st_size + 1); *n = (size_t)st.st_size;
	if (read(fd, b, *n) != (ssize_t)*n) { printf("cannot read %s\n", p); exit(2); }
	close(fd); return b;
}
static void aged(const char *p, time_t at) { struct timeval t[2] = { { at, 0 }, { at, 0 } }; if (utimes(p, t)) { printf("no time for %s\n", p); exit(2); } }
static void spill(const char *p, const void *b, size_t n)
{
	int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0666);

	if (fd < 0 || write(fd, b, n) != (ssize_t)n) { printf("cannot write %s\n", p); exit(2); }
	close(fd);
}
/* The names a card of this check can have, folders last */
static const char *const ALL[] = { WHOLESAVE_NAME, "SAVEDATA/GAME00/PARAM.SFO", "SAVEDATA/GAME00/DATA.BIN", "SAVEDATA/GAME00/ICON0.PNG",
	"SAVEDATA/OTHER01/DATA.BIN", "SAVEDATA/GAME00", "SAVEDATA/OTHER01", "SAVEDATA" };
#define ALL_N (int)(sizeof ALL / sizeof *ALL)
/* An empty card, with its SAVEDATA */
static void blank(const char *root, bool game)
{
	char p[700];

	for (int i = 0; i < ALL_N; i++) { snprintf(p, sizeof p, "%s/%s", root, ALL[i]); if (remove(p) && errno != ENOENT) { printf("%s stays\n", p); exit(2); } }
	mkdir(root, 0777); snprintf(p, sizeof p, "%s/SAVEDATA", root); if (mkdir(p, 0777)) { printf("no %s\n", p); exit(2); }
	if (game) { snprintf(p, sizeof p, "%s/SAVEDATA/GAME00", root); mkdir(p, 0777); }
}
static void twin(const char *from, const char *to)
{
	char a[700], b[700]; struct stat st;

	blank(to, false);
	for (int i = ALL_N - 2; i >= 0; i--) {
		snprintf(a, sizeof a, "%s/%s", from, ALL[i]); snprintf(b, sizeof b, "%s/%s", to, ALL[i]);
		if (stat(a, &st)) continue;
		if (S_ISDIR(st.st_mode)) mkdir(b, 0777); else { size_t n; void *d = slurp(a, &n); spill(b, d, n); aged(b, st.st_mtime); free(d); }
	}
}

/* ---- a save, old and new ---- */
#define N 3
static const char *const REL[N] = { "SAVEDATA/GAME00/PARAM.SFO", "SAVEDATA/GAME00/DATA.BIN", "SAVEDATA/GAME00/ICON0.PNG" };
typedef struct { const char *what; size_t was[N], is[N]; bool same2, before; } sort;   /* was 0: no such file; before: a longer save went first */
static const sort SORTS[] = {
	{ "the same lengths", { 4912, 40000, 9000 }, { 4912, 40000, 9000 }, false, true },
	{ "the picture as it was", { 4912, 40000, 9000 }, { 4912, 40000, 9000 }, true, true },
	{ "longer", { 4912, 20000, 700 }, { 4912, 60000, 9000 }, false, false },
	{ "shorter", { 4912, 60000, 9000 }, { 4000, 300, 700 }, false, true },
	/* the fifth: see the fsyncs that are not needed, below */
	{ "a file more", { 4912, 20000, 0 }, { 4912, 20000, 9000 }, false, true },
	{ "the first one of all", { 0, 0, 0 }, { 4912, 20000, 9000 }, false, false },
	{ "the first one of a game", { 0, 0, 0 }, { 4912, 20000, 9000 }, false, true },
};
#define SORTS_N (int)(sizeof SORTS / sizeof *SORTS)
static unsigned char *data[2][N];
static void fill(unsigned char *b, size_t n, unsigned seed) { for (size_t i = 0; i < n; i++) b[i] = (unsigned char)(seed * 37 + i * 7 + (i >> 9)); }
static void make(const sort *s)
{
	for (int i = 0; i < N; i++)
		for (int k = 0; k < 2; k++) {
			size_t n = k ? s->is[i] : s->was[i];

			free(data[k][i]); data[k][i] = malloc(n + 1); fill(data[k][i], n, k && !(s->same2 && i == 2) ? 91u + (unsigned)i : 5u + (unsigned)i);
		}
}
static bool save_steps(const char *root, wholesave *w, const sort *s, bool stop)
{
	wholesave_file f[N];

	for (int i = 0; i < N; i++) f[i] = (wholesave_file){ REL[i], data[1][i], s->is[i] };
	if (!wholesave_copy(w, root, f, N)) return false;
	if (stop) return true;
	if (!wholesave_count(w)) { }            /* as the cores do: a card that answers no flush is no reason to stop */
	if (wholesave_put(w)) return wholesave_done(w);
	wholesave_close(w);
	return false;
}
static int mend(const char *root) { return wholesave_mend(root, false); }
/* 0 the one before, 1 the new one, -1 neither */
static int which(const char *root, const sort *s)
{
	bool is[2] = { true, true };

	for (int i = 0; i < N; i++) {
		char p[600]; size_t n = 0; unsigned char *b;

		snprintf(p, sizeof p, "%s/%s", root, REL[i]); b = slurp(p, &n);
		for (int k = 0; k < 2; k++) {
			size_t want = k ? s->is[i] : s->was[i];

			/* No file of a first save: also when only its name came */
			if (!want) is[k] &= !b || !n; else is[k] &= b && n == want && !memcmp(b, data[k][i], n);
		}
		free(b);
	}
	return is[1] ? 1 : is[0] ? 0 : -1;
}

static void watch(const char *root, const sort *s)
{
	char p[600];

	for (int i = 0; i < nsteps; i++) free(steps[i].b);
	for (int i = 0; i < nbase; i++) free(base[i].b);
	nsteps = nbase = clock_ = syncs = 0; watched = true; memset(grown, 0, sizeof grown);
	for (int i = -1; i < N; i++) {
		struct stat st; int k;

		snprintf(p, sizeof p, "%s/%s", root, i < 0 ? WHOLESAVE_NAME : REL[i]); k = path_id(p);
		if ((base[k].there = !stat(p, &st))) { base[k].b = slurp(p, &base[k].n); base[k].t = st.st_mtime; }
	}
	snprintf(p, sizeof p, "%s/SAVEDATA/GAME00", root); { struct stat st; int k = path_id(p); base[k].dir = true; base[k].there = !stat(p, &st); }
	(void)s;
}
/* A file beside of a save long before this one, as it was in the middle of it: on
 * the places that a new one gets, a player having removed that one meanwhile */
static unsigned char *stale; static size_t stale_n;
/* A card as a cut after step `at` can leave it, in `to`: what is out by then, and of the rest what `way` says */
static void cut(const char *root, const char *to, int at, int way)
{
	size_t l = strlen(root); bool name[PATHS];

	blank(to, false);
	for (int i = 0; i < nbase; i++) name[i] = base[i].there;
	for (int i = 0; i < nsteps && steps[i].made < at; i++)
		if (steps[i].kind == NAME && (steps[i].out < at || way == 1 || (way > 1 && roll(2)))) name[steps[i].path] = true;
	for (int pass = 0; pass < 2; pass++)
	for (int i = 0; i < nbase; i++) {
		char p[600]; unsigned char *b; size_t n = base[i].n, room = base[i].n;

		if (base[i].dir != !pass || !name[i] || strlen(base[i].p) < l) continue;
		snprintf(p, sizeof p, "%s%s", to, base[i].p + l);
		if (base[i].dir) { if (strcmp(base[i].p, root) && strchr(base[i].p + l, '/')) mkdir(p, 0777); continue; }
		for (int k = 0; k < nsteps && steps[k].made < at; k++) if (steps[k].path == i && steps[k].kind == WRITE && (size_t)steps[k].at + steps[k].n > room) room = (size_t)steps[k].at + steps[k].n;
		for (int k = 0; k < nsteps && steps[k].made < at; k++) if (steps[k].path == i && steps[k].kind == LENGTH && (size_t)steps[k].at > room) room = (size_t)steps[k].at;
		/* A name in a folder that has none yet: nothing finds it */
		{ char up[600]; struct stat st; snprintf(up, sizeof up, "%s", p); *strrchr(up, '/') = 0; if (stat(up, &st)) continue; }
		b = calloc(1, room + 1); if (base[i].b) memcpy(b, base[i].b, base[i].n);
		/* Its time: the one before, until an entry with the new one is out; that can be before any of its bytes */
		time_t was = base[i].there ? base[i].t : s_time(NULL); bool touched = false;
		for (int k = 0; k < nsteps && steps[k].made < at; k++) {
			step *s = &steps[k]; bool out = s->out < at; int part = 0;

			if (s->path != i || s->kind == NAME) continue;
			touched |= out || way == 1 || (way > 1 && roll(2));
			if (!out) { if (way == 0) continue; if (way > 1) { part = (int)roll(5); if (part == 0) continue; } }
			if (s->kind == LENGTH) { if ((size_t)s->at > n) memset(b + n, 0, (size_t)s->at - n); n = (size_t)s->at; continue; }
			if ((size_t)s->at > n) memset(b + n, way > 1 && roll(2) ? 0xA5 : 0, (size_t)s->at - n);
			if (!i && !out && way > 1 && (size_t)s->at > n && n < stale_n && roll(2)) memcpy(b + n, stale + n, stale_n - n < (size_t)s->at - n ? stale_n - n : (size_t)s->at - n);
			size_t had = n;                     /* below it the file has its places, with what it had there */
			if ((size_t)s->at + s->n > n) n = (size_t)s->at + s->n;
			if (part == 1) memset(b + s->at, 0, s->n);                        /* its length alone */
			else if (part == 2) {                                             /* and what was on its places */
				memset(b + s->at, 0xA5, s->n);
				size_t from = had > (size_t)s->at ? had : (size_t)s->at, to = n < stale_n ? n : stale_n;

				if (!i && from < to) memcpy(b + from, stale + from, to - from);
			}
			else if (part == 3 && s->n > 512) memcpy(b + s->at, s->b, (1 + roll((unsigned)(s->n / 512))) * 512 > s->n ? s->n : 512);
			else memcpy(b + s->at, s->b, s->n);
		}
		spill(p, b, n); was = touched ? s_time(NULL) : was;
		aged(p, was < WHOLESAVE_FIRST && roll(2) ? WHOLESAVE_FIRST : was); free(b);   /* as FAT32 and exFAT have it, or as ext4 */
	}
}

static int bad, cuts;
static bool row(bool good, const char *fmt, const char *a, long n) { printf(good ? "  ok   " : "  FAIL "); printf(fmt, a, n); printf("\n"); bad += !good; return good; }

/* The save `s` cut at every step, WAYS times each; with `deep` the next start cut too. The number of cuts that lost it */
#define WAYS 12
/* The handheld's clock: the old save's time against it, how far it is from this computer's, and what it jumps by before the next start */
typedef struct { const char *what; long old, off, jump; } clock_sort;
#define DAY 86400L
#define YEAR (365 * DAY)
static const clock_sort CLOCKS[] = { { "a right clock", -2 * 3600, 0, 0 }, { "the old save an hour ahead", 3600, 0, 0 }, { "the old save a day ahead", DAY, 0, 60 },
	{ "a clock that starts eight years back", 8 * YEAR - DAY, -8 * YEAR, 0 }, { "that, and right again at the next start", 8 * YEAR - DAY, -8 * YEAR, 8 * YEAR },
	{ "a clock that starts in 1970", 57 * YEAR - DAY, -57 * YEAR, 0 }, { "that twice, on a card with no time before 1980", 300, -57 * YEAR, -200 },
	{ "eight years back at the next start", -DAY, 0, -8 * YEAR }, { "two starts of a clock with no battery", 300, -8 * YEAR, -200 } };
#define CLOCKS_N (int)(sizeof CLOCKS / sizeof *CLOCKS)
static const clock_sort *at_clock = &CLOCKS[0];
static int all_cuts(const sort *s, bool deep, bool *done_ok)
{
	char root[400], c1[400], c2[400]; wholesave w; int lost = 0, from[2] = { 0, 0 };

	snprintf(root, sizeof root, "%s/play", card); snprintf(c1, sizeof c1, "%s/cut", card); snprintf(c2, sizeof c2, "%s/again", card);
	watched = false; blank(root, false); ahead = 0;
	if (!stale) {   /* the same save, with neither its old bytes nor its new ones */
		sort x = SORTS[0]; char p[600];

		make(&x); for (int i = 0; i < N; i++) fill(data[1][i], x.is[i], 150);
		if (!save_steps(root, &w, &x, true) || !wholesave_count(&w)) return -1;
		wholesave_close(&w); snprintf(p, sizeof p, "%s/" WHOLESAVE_NAME, root); stale = slurp(p, &stale_n); blank(root, false);
	}
	make(s); later = at_clock->off;
	if (s->before) {   /* a longer save of another game went before: the file beside is there, and not empty */
		static unsigned char other[90000]; wholesave_file f = { "SAVEDATA/OTHER01/DATA.BIN", other, sizeof other };

		fill(other, sizeof other, 200);
		if (!wholesave_copy(&w, root, &f, 1) || !wholesave_count(&w) || !wholesave_put(&w) || !wholesave_done(&w)) return -1;
	}
	for (int i = 0; i < N; i++) if (s->was[i]) { char p[600]; snprintf(p, sizeof p, "%s/SAVEDATA/GAME00", root); mkdir(p, 0777); snprintf(p, sizeof p, "%s/%s", root, REL[i]); spill(p, data[0][i], s->was[i]); aged(p, s_time(NULL) + at_clock->old); }
	watch(root, s);
	if (!save_steps(root, &w, s, false)) return -1;
	watched = false;
	for (int at = 0; at <= clock_; at++) for (int way = 0; way < WAYS; way++) {
		static step kept[STEPS]; static __typeof__(base[0]) kept_base[PATHS]; int kn, kb, kc, r;
		later = at_clock->off; cut(root, c1, at, way); cuts++;
		if (deep && way % 4 == 3) {   /* the next start, cut too */
			memcpy(kept, steps, sizeof kept); memcpy(kept_base, base, sizeof base); kn = nsteps; kb = nbase; kc = clock_;
			memset(steps, 0, sizeof steps); memset(base, 0, sizeof base); nsteps = nbase = 0;
			twin(c1, c2); watch(c2, s); later = at_clock->off + at_clock->jump; mend(c2); watched = false;
			for (int a2 = 0; a2 <= clock_; a2++) {
				char c3[400];

				snprintf(c3, sizeof c3, "%s/third", card); cut(c2, c3, a2, a2 % 3 == 0 ? 0 : a2 % 3 == 1 ? 1 : 2); cuts++;
				mend(c3); r = which(c3, s); from[r > 0] += r >= 0;
				if (r < 0) lost++;
			}
			for (int i = 0; i < nsteps; i++) free(steps[i].b);
			for (int i = 0; i < nbase; i++) free(base[i].b);
			memcpy(steps, kept, sizeof kept); memcpy(base, kept_base, sizeof base); nsteps = kn; nbase = kb; clock_ = kc;
		}
		later = at_clock->off + at_clock->jump; mend(c1); r = which(c1, s);
		if (r < 0 || (at == clock_ && r != 1)) { lost++; if (at == clock_ && done_ok) *done_ok = false; }
		else from[r]++;
	}
	lost += ahead; later = 0;
	if (!lost && (!from[0] || !from[1])) return -2;   /* a run that saw one of the two alone looked at nothing */
	return lost;
}

int main(int argc, char **argv)
{
	char root[400], p[600]; wholesave w; int total = 0;

	if (argc == 3 && !strcmp(argv[1], "--mend")) { memset(fd_path, -1, sizeof fd_path); return mend(argv[2]) < 0; }
	/* Let check-run see each completed set of cuts as it finishes. */
	if (setvbuf(stdout, NULL, _IOLBF, 0) != 0) return 2;
	if (argc > 1) rnd = (unsigned)atoi(argv[1]) + 1;
	snprintf(card, sizeof card, "%s/wholesave.XXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
	if (!mkdtemp(card)) return 2;
	memset(fd_path, -1, sizeof fd_path);
	snprintf(root, sizeof root, "%s/play", card);
	for (int i = 0; i < SORTS_N; i++) {
		bool end = true; int was = cuts, lost = all_cuts(&SORTS[i], true, &end);

		row(!lost, "%s: a cut at every step, and one at the next start: the one before or the new one, whole (%ld cuts)", SORTS[i].what, cuts - was);
		if (lost) printf("         lost in %d\n", lost);
		row(end, "%s: said to be done, it is the new one", SORTS[i].what, 0);
	}
	/* The handheld's clock wrong, and the save before with a time from another one */
	for (int c = 1; c < CLOCKS_N; c++) for (int i = 0; i < SORTS_N; i += 3) {
		int was = cuts, lost; at_clock = &CLOCKS[c]; lost = all_cuts(&SORTS[i], true, NULL); at_clock = &CLOCKS[0];
		row(!lost, "%s: a cut at every step, the one before or the new one, whole (%ld cuts)", CLOCKS[c].what, cuts - was);
		if (lost) printf("         %s: lost in %d\n", SORTS[i].what, lost);
	}
	/* Each fsync a lie in turn: some cut has to lose the save, else that one is not needed */
	for (int i = 0; i < SORTS_N; i++) {
		int all, red = 0, idle = 0; char which_[80] = "";

		if (all_cuts(&SORTS[i], false, NULL)) { row(false, "%s: the run without a lie", SORTS[i].what, 0); continue; }
		all = syncs;
		for (int k = 1; k <= all; k++) {
			int l; lie = k; l = all_cuts(&SORTS[i], false, NULL); lie = 0;
			if (l > 0) red++; else { idle++; snprintf(which_ + strlen(which_), sizeof which_ - strlen(which_), " %d", k); }
		}
		total += red;
		/* The last one has a row of its own below. And where another fsync does the same here: a new file beside has its
		 * empty heads out first (no old save to lose), and the folder over the root, which this card has; a file that
		 * has not grown and is synced before one that has brings the table with it */
		bool ok = idle <= 1 + (SORTS[i].before ? 0 : 3) + (i == 4);
		bad += !ok;
		printf("  %s   %s: %d fsyncs, red without each of %d%s%s\n", ok ? "ok" : "FAIL", SORTS[i].what, all, red, idle ? "; no cut here needs number" : "", which_);
	}
	/* A full card, from each write on: no file grows any more, and what is there can be written over */
	for (int i = 0; i < SORTS_N; i++) {
		const sort *s = &SORTS[i]; int k, kept = 0, went = 0, lost = 0;

		for (k = 1; k < 60; k++) {
			bool ok, met; int r;

			make(s); blank(root, s->was[0]);
			for (int j = 0; j < N; j++) if (s->was[j]) { snprintf(p, sizeof p, "%s/%s", root, REL[j]); spill(p, data[0][j], s->was[j]); }
			full = k; ok = save_steps(root, &w, s, false); met = !full;
			r = which(root, s);
			if (ok) { if (r != 1) lost++; else went++; }
			else if (r == 0) kept++;
			else if (mend(root) >= 0) lost++;   /* stopped in the save's own files: it waits */
			full = 0; full_now = no_room = false;
			/* Room again. Where it was refused with nothing touched, the start has nothing to add */
			if (!ok) { int m = mend(root), now = which(root, s); if (now < 0 || (r < 0 && (m != 1 || now != 1))) lost++; }
			if (!save_steps(root, &w, s, false) || which(root, s) != 1) lost++;
			if (!met) break;
		}
		row(!lost && k > 3 && k < 60 && (went > 1 || kept), "%s: a card that is full from each of its writes on: the one before or the new one (%ld)", s->what, k - 1);
	}
	{
		const sort *s = &SORTS[2]; struct stat st;

		make(s); blank(root, true);
		for (int j = 0; j < N; j++) { snprintf(p, sizeof p, "%s/%s", root, REL[j]); spill(p, data[0][j], s->was[j]); }
		no_room = true; row(!save_steps(root, &w, s, false) && errno == ENOSPC && which(root, s) == 0, "%s: no room to grow: nothing touched", "a card nearly full", 0); no_room = false;
		snprintf(p, sizeof p, "%s/" WHOLESAVE_NAME, root); row(!stat(p, &st) && st.st_size <= WHOLESAVE_DATA, "%s: and the room it took is given back", "a card nearly full", 0);
	}
	/* The save changed later by who knows nothing of the copy, or taken from another handheld: it stays */
	for (int k = 0; k < 2; k++) {
		const sort *s = &SORTS[0]; struct timeval t[2]; int r;

		make(s); blank(root, true);
		for (int j = 0; j < N; j++) { snprintf(p, sizeof p, "%s/%s", root, REL[j]); spill(p, data[0][j], s->was[j]); }
		row(save_steps(root, &w, s, true) && wholesave_count(&w), "%s", "a save copied, and the power gone", 0); wholesave_close(&w);
		gettimeofday(&t[0], NULL); t[0].tv_sec += k ? 3600 : 2; t[1] = t[0]; snprintf(p, sizeof p, "%s/%s", root, REL[1]); utimes(p, t);
		r = mend(root);
		if (k) row(r == 0 && which(root, s) == 0 && mend(root) == 0 && which(root, s) == 0, "%s", "an hour later a file of it is written: that one stays, and the copy is dropped", 0);
		else row(r == 1 && which(root, s) == 1 && mend(root) == 0, "%s", "two seconds: it is the cut's own, and the save is made whole, once", 0);
	}
	for (int k = 0; k < 2; k++) {   /* and so by another clock: a day before the copy, on a handheld that is a day behind; or years on */
		const sort *s = &SORTS[0]; int r;

		make(s); blank(root, true);
		for (int j = 0; j < N; j++) { snprintf(p, sizeof p, "%s/%s", root, REL[j]); spill(p, data[0][j], s->was[j]); aged(p, time(NULL) + 9 * DAY); }
		if (!save_steps(root, &w, s, true) || !wholesave_count(&w)) bad++;
		wholesave_close(&w); aged(p, time(NULL) + (k ? YEAR : -DAY));
		r = mend(root); row(r == 0 && which(root, s) == 0, "%s", k ? "a file of it with a time of years on: that one stays" : "a file of it written since by a clock behind this one: that one stays", 0);
	}
	{   /* A card that answers no flush: each save goes, as before there was a copy, and one that the game deletes does not come back */
		int lost = 0; const sort *s = &SORTS[0]; struct stat st;

		make(s); blank(root, true); dead = true;
		for (int j = 0; j < N; j++) { snprintf(p, sizeof p, "%s/%s", root, REL[j]); spill(p, data[0][j], s->was[j]); }
		for (int k = 0; k < 6; k++) {
			for (int j = 0; j < N; j++) fill(data[1][j], s->is[j], 100u + (unsigned)(k * 5 + j));
			if (!save_steps(root, &w, s, false) || which(root, s) != 1) { lost++; wholesave_close(&w); }
			if (k % 2 && mend(root) < 0) lost++;
		}
		for (int j = 0; j < N; j++) { snprintf(p, sizeof p, "%s/%s", root, REL[j]); unlink(p); }
		for (int k = 0; k < 2; k++) if (mend(root)) lost++;
		row(!lost && stat(p, &st), "%s", "a card that answers no flush: six saves and three starts, each save goes, and a deleted one stays away", 0); dead = false;
	}
	/* One save that cannot be finished: its game hears it, and no other game is stopped, also after a start */
	for (int k = 0; k < 4; k++) {
		static const char *const WHAT[] = { "a file that the card does not flush", "a file that the card does not write", "a folder with the name of a file", "a copy that waits, and a folder in its way at the next start" };
		static unsigned char other[30000]; wholesave_file f = { "SAVEDATA/OTHER01/DATA.BIN", other, sizeof other }; const sort *s = &SORTS[0]; int lost = 0, told = 0; size_t n; unsigned char *b;

		make(s); blank(root, true);
		for (int j = 0; j < N; j++) { snprintf(p, sizeof p, "%s/%s", root, REL[j]); spill(p, data[0][j], s->was[j]); }
		if (k == 0) bad_flush = REL[1];
		if (k == 1) bad_write = REL[1];
		snprintf(p, sizeof p, "%s/%s", root, REL[1]);
		if (k == 2) { unlink(p); mkdir(p, 0777); }
		if (k == 3) { if (!save_steps(root, &w, s, true) || !wholesave_count(&w)) lost++; wholesave_close(&w); unlink(p); mkdir(p, 0777); if (mend(root) >= 0) lost++; }
		else {
			for (int j = 0; j < 3; j++) { if (!save_steps(root, &w, s, false)) told++; wholesave_close(&w); }   /* the player tries again, too */
			if (told != 3) lost++;
			/* The copy of the last try is there for the next start, where a byte was written */
			if (k == 0) { spill(p, data[0][1], s->was[1]); if (mend(root) != -1 || which(root, s) != 1) lost++; }
			if (k == 2) { snprintf(p, sizeof p, "%s/%s", root, REL[0]); b = slurp(p, &n); if (!b || n != s->was[0] || memcmp(b, data[0][0], n) || mend(root)) lost++; free(b); }
		}
		for (int j = 0; j < 4; j++) {
			fill(other, sizeof other, 40u + (unsigned)j);
			if (!wholesave_copy(&w, root, &f, 1)) { lost++; continue; }
			if (!wholesave_count(&w) || w.fd < 0 || !wholesave_put(&w) || !wholesave_done(&w)) lost++;
			wholesave_close(&w); snprintf(p, sizeof p, "%s/%s", root, f.rel); b = slurp(p, &n);
			if (!b || n != sizeof other || memcmp(b, other, n)) lost++;
			free(b); if (j == 1 && mend(root) < 0) lost++;
		}
		row(!lost, "%s: that save is said to have failed, and those of another game go, also after a start", WHAT[k], 0);
		bad_flush = bad_write = NULL; snprintf(p, sizeof p, "%s/%s", root, REL[1]); rmdir(p);
	}
	{   /* The same on a full card: the one that waits for room is not given up for another game's, and is put once there is room */
		static unsigned char other[2][3000]; wholesave_file f = { "SAVEDATA/OTHER01/DATA.BIN", other[1], sizeof other[1] }; const sort *s = &SORTS[2]; int lost = 0; size_t n; unsigned char *b;

		fill(other[0], sizeof other[0], 7); fill(other[1], sizeof other[1], 8);
		make(s); blank(root, true); snprintf(p, sizeof p, "%s/SAVEDATA/OTHER01", root); mkdir(p, 0777); snprintf(p, sizeof p, "%s/%s", root, f.rel); spill(p, other[0], sizeof other[0]);
		for (int j = 0; j < N; j++) { snprintf(p, sizeof p, "%s/%s", root, REL[j]); spill(p, data[0][j], s->was[j]); }
		if (!save_steps(root, &w, s, true) || !wholesave_count(&w)) lost++;
		full_now = no_room = true; if (wholesave_put(&w) || errno != ENOSPC) lost++;
		wholesave_close(&w);
		if (mend(root) != -1) lost++;
		if (!wholesave_copy(&w, root, &f, 1) || w.fd >= 0) lost++;
		snprintf(p, sizeof p, "%s/%s", root, f.rel); b = slurp(p, &n); if (!b || n != sizeof other[1] || memcmp(b, other[1], n)) lost++; free(b);
		full_now = no_room = false; if (mend(root) != 1 || which(root, s) != 1) lost++;
		row(!lost, "%s", "a save that waits for room: another game's goes over its own places, and the one that waits goes once there is room", 0);
	}
	for (int k = 0; k < 3; k++) {   /* No copy can be made: the save goes as before there was one */
		const sort *s = &SORTS[k == 2 ? 0 : 2]; bool ok;

		make(s); blank(root, true);
		for (int j = 0; j < N; j++) { snprintf(p, sizeof p, "%s/%s", root, REL[j]); spill(p, data[0][j], s->was[j]); }
		snprintf(p, sizeof p, "%s/" WHOLESAVE_NAME, root);
		if (k == 0) bad_write = WHOLESAVE_NAME; else if (k == 1) mkdir(p, 0777); else full_now = no_room = true;
		ok = save_steps(root, &w, s, false) && which(root, s) == 1;
		row(ok, "%s: the save goes, as before there was one", k == 0 ? "a bad place in the file beside" : k == 1 ? "a folder with the name of the file beside" : "a full card, and a save that does not grow", 0);
		wholesave_close(&w); bad_write = NULL; full_now = no_room = false; rmdir(p);
	}
	{   /* Once done, the copy is no save's any more: the last fsync is for this */
		const sort *s = &SORTS[0]; char to[400]; int r[2], last = 0;

		for (int k = 0; k < 2; k++) {
			make(s); watched = false; blank(root, true);
			for (int j = 0; j < N; j++) { snprintf(p, sizeof p, "%s/%s", root, REL[j]); spill(p, data[0][j], s->was[j]); }
			watch(root, s); lie = k ? last : 0; if (!save_steps(root, &w, s, false)) bad++;
			watched = false; lie = 0; last = syncs; snprintf(to, sizeof to, "%s/cut", card); cut(root, to, clock_, 0);
			snprintf(p, sizeof p, "%s/%s", to, REL[1]); spill(p, "another handheld's", 18);
			r[k] = mend(to); { size_t n; unsigned char *b = slurp(p, &n); if (r[k] || n != 18) r[k] = 1; free(b); }
		}
		row(!r[0] && r[1], "%s", "a save that came from another handheld after it was done stays, and by the last fsync alone", 0);
	}
	{   /* The same save once more: none of its files is written */
		const sort *s = &SORTS[0]; struct timeval t[2] = { { 1000000000, 0 }, { 1000000000, 0 } }; struct stat st; bool ok;

		make(s); blank(root, true);
		for (int j = 0; j < N; j++) { snprintf(p, sizeof p, "%s/%s", root, REL[j]); spill(p, data[1][j], s->is[j]); utimes(p, t); }
		ok = save_steps(root, &w, s, false) && w.fd < 0 && which(root, s) == 1;
		for (int j = 0; j < N; j++) { snprintf(p, sizeof p, "%s/%s", root, REL[j]); ok &= !stat(p, &st) && st.st_mtime == 1000000000; }
		row(ok, "%s", "the same save once more: none of its files is written", 0);
	}
	{   /* A head from a card names nothing outside */
		static const char *const OUT[] = { "../x", "/x", "a/../../x", "a//x", "", ".", "a/." }; int took = 0; wholesave_file f = { NULL, "x", 1 };

		for (size_t i = 0; i < sizeof OUT / sizeof *OUT; i++) { f.rel = OUT[i]; if (wholesave_copy(&w, root, &f, 1)) { took++; wholesave_close(&w); } }
		row(!took, "%s", "no name outside the folder is taken", 0);
	}
	for (int i = 0; i < 4; i++) { static const char *const D[] = { "play", "cut", "again", "third" }; snprintf(p, sizeof p, "%s/%s", card, D[i]); blank(p, false);
		strcat(p, "/SAVEDATA"); rmdir(p); *strrchr(p, '/') = 0; rmdir(p); }
	rmdir(card);
	(void)total;
	if (bad) printf("wholesave-check: %d failed\n", bad); else printf("wholesave-check: all ok, %d cuts\n", cuts);
	return bad != 0;
}
