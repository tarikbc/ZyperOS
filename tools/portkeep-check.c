/* SPDX-License-Identifier: GPL-3.0-only */
/* check-portkeep: no way of playing a port, and no power cut, loses the play
 * that is on the card (src/portkeep.h). Every row of starts, loads and ends
 * up to a length is played against files, and every one again with the power
 * cut after each single step on the card, and once more with a second cut
 * while the next start puts the first one right.
 *
 * A state here is a line: how much play it has, whether hours of play are in
 * it (H), and whether it can be read (! when not: what was saved cannot be
 * loaded, and nobody knows until it is tried). What must hold at every start:
 * a state that can be read has the hours in it, and the player can get to it.
 * And at every delete: never the newest state, never the player's own. The
 * same again with a card that is full, where all goes that may.
 *
 * And with each rename and each delete failing, once alone and with all after
 * it, a note that is not written among them. And with the note lost at each start: which one Undo Load offers is not
 * known then, but nothing goes; where each state says its play itself, all is
 * as if the note were there.
 *
 * And with the power cut inside each rename, so that both names are on one
 * data, as FAT and exFAT can leave them: a hard link here. There a delete or a
 * write over one of the two takes the other's data, so neither may happen, and
 * no start may leave two such names where one of them is looked at. */
#include <setjmp.h>
#include <stdlib.h>

static int  steps, cut_at;
static long now_s = 1000;
static jmp_buf power;
static void step(void)
{
	if (++steps == cut_at) longjmp(power, 1);
}
#define KEEP_STEP()  step()
static void goes(const char *path);
#define KEEP_DROPS(path) goes(path)
#define KEEP_CLOCK() now_s
/* The rename that fails, by its number, and all after it when `fail_on` */
static int renames, fail_at;
static int fail_on;
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
/* The rename that the power cut off with both names there, by its number */
static int moves, twin_at;
static void replaced(const char *path);
static int moved(const char *from, const char *to)
{
	replaced(to);
	if (++moves == twin_at) {
		unlink(to);
		if (link(from, to) != 0) { perror(to); exit(2); }
		longjmp(power, 1);
	}
	return rename(from, to);
}
static int failing(void)
{
	renames++;
	if (!fail_at || (fail_on ? renames < fail_at : renames != fail_at)) return 0;
	errno = ENOSPC;
	return 1;
}
#define KEEP_RENAME(from, to) (failing() ? -1 : moved(from, to))
/* The cuts are made here, so nothing has to be on a card */
static int no_fsync(int fd)
{
	return fd < 0 ? -1 : 0;
}
#define fsync(fd) no_fsync(fd)
#include "portkeep.h"

static char dir[] = "/tmp/zyperos-portkeep-XXXXXX", stem[256], game[256];
static int  fails, runs, cuts;
static const char *const ALL[] = { "auto", "undo", "now", "base", "kept", "kept2", "kept3", "1" };
#define NALL 8

static void clear(void)
{
	char p[KEEP_PATH];
	struct dirent *e;
	DIR *d = opendir(dir);

	while (d && (e = readdir(d)))
		if (e->d_name[0] != '.' || strstr(e->d_name, LEFTOVER_KEPT)) {
			snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
			unlink(p);
		}
	if (d) closedir(d);
}

/* Another name on the data of `path` that is not a hidden one: its own name */
static const char *other_name(const char *path)
{
	static char name[NAME_MAX + 1];
	const char *own = strrchr(path, '/') + 1;
	struct stat st, o;
	struct dirent *e;
	char p[KEEP_PATH];
	DIR *d;

	if (stat(path, &st) || st.st_nlink < 2 || !(d = opendir(dir))) return NULL;
	name[0] = '\0';
	while (!name[0] && (e = readdir(d))) {
		snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
		if (e->d_name[0] != '.' && strcmp(e->d_name, own) && !stat(p, &o) && o.st_ino == st.st_ino)
			snprintf(name, sizeof name, "%s", e->d_name);
	}
	closedir(d);
	return name[0] ? name : NULL;
}

/* What a state holds. Its end is its own, as a real one's signature is */
typedef struct { int hours, whole; } held;
static bool carried;             /* it says its play itself, as well as the note */
static void goes(const char *path);
static void put(const char *path, held h, keep_info is)
{
	static int n;
	struct timeval at[2] = { { 0, 0 }, { 0, 0 } };
	char  tmp[KEEP_PATH + 8];
	FILE *f;

	/* As the helper: written beside its place, over what a cut left there */
	snprintf(tmp, sizeof tmp, "%s.tmp", path);
	goes(tmp);
	if (!(f = fopen(tmp, "w"))) { perror(tmp); exit(2); }
	fprintf(f, "%c%c %d", h.hours ? 'H' : 'm', h.whole ? '.' : '!', ++n);
	/* What the helper is given with the save, at its end */
	if (carried && keep_known(is)) {
		unsigned char b[KEEP_SAYS] = "DSRM";
		int i;

		for (i = 0; i < 8; i++) {
			b[8 + i] = (unsigned long long)is.sec >> 8 * i & 255;
			b[16 + i] = (unsigned long long)is.nr >> 8 * i & 255;
		}
		fwrite(b, sizeof b, 1, f);
	}
	fclose(f);
	/* No two at one time: two states of one size and time are taken for one */
	at[0].tv_sec = at[1].tv_sec = 1000000 + 10 * n;
	utimes(tmp, at);
	moved(tmp, path);
}
static held get(const char *name)
{
	char  p[KEEP_PATH], c[3] = "";
	held  h = { 0, 0 };
	FILE *f = fopen(keep_path(stem, name, p), "r");

	if (f && fread(c, 1, 2, f) == 2) h = (held){ c[0] == 'H', c[1] == '.' };
	if (f) fclose(f);
	return h;
}

/* What is deleted: never the newest. NOW is the game that plays on, and BASE
 * goes when what was made from it was played from. A NOW that found no place
 * is a state like the others while room is made for the next one, or at a
 * start: it is the one that is kept then, so it can be the newest */
static const char *wrong;
static bool now_counts;
static int begin(void)
{
	int r;

	now_counts = true;
	r = keep_begin(stem, game);
	now_counts = false;
	return r;
}
static bool room(char out[KEEP_PATH])
{
	bool ok;

	now_counts = true;
	ok = keep_now(stem, game, out) != NULL;
	now_counts = false;
	return ok;
}
/* Its data is another name's too, a hidden one's among them */
static void replaced(const char *path)
{
	struct stat st;

	if (!lstat(path, &st) && st.st_size && st.st_nlink > 1)
		wrong = "one of two names on one data was deleted or written over";
}
static void goes(const char *path)
{
	char p[KEEP_PATH];
	long nr;
	int  i;

	replaced(path);
	if (strstr(path, ".tmp")) return;
	if (!keep_there(path) || !strcmp(path, keep_path(stem, "now", p)) || !strcmp(path, keep_path(stem, "base", p))) return;
	if ((nr = keep_of(stem, path).nr) == LONG_MAX) { wrong = "a state the note says nothing of went"; return; }
	for (i = 0; i < NALL - 1; i++) {
		keep_path(stem, ALL[i], p);
		if ((now_counts || strcmp(ALL[i], "now")) && keep_there(p) && keep_of(stem, p).nr > nr) return;
	}
	keep_used(stem, p);
	if (strcmp(path, p)) wrong = "the newest state went";
}

/* What a player can do in one start. Each start ends in one of three ways */
enum { RESUME = 1, SLOT = 2, UNDO = 4, AUTO = 8, UNDO2 = 16, LOST = 32, SILENT = 64 };
enum { END_SAVED, END_BROKEN, END_NOT, ENDS };
static const int ACTS[] = { 0, RESUME, RESUME | SLOT, SLOT, UNDO, RESUME | UNDO, SLOT | UNDO, UNDO | UNDO2,
	RESUME | SLOT | UNDO, RESUME | SLOT | UNDO | UNDO2, AUTO, RESUME | SLOT | AUTO, SLOT | LOST, UNDO | LOST,
	RESUME | SLOT | SILENT, UNDO | SILENT };
#define NACTS (int)(sizeof ACTS / sizeof ACTS[0])

static void load(held *g, const char *name, int how)
{
	char p[KEEP_PATH];
	held to;

	if (!name || !keep_there(keep_path(stem, name, p))) return;
	to = get(name);
	if (!room(p)) return;             /* no save, no load */
	put(p, *g, keep_coming(stem));
	keep_saved(stem);
	if (!to.whole) {                 /* "no damaged" */
		keep_went(stem, game, 0);
		keep_damaged(stem, game, name);
		return;
	}
	keep_loading(game, name);
	if (how == 1) *g = to;
	keep_went(stem, game, how);
	now_s += 5;
}

static void play(int act, int end)
{
	const int how = act & LOST ? 0 : act & SILENT ? -1 : 1;
	char p[KEEP_PATH];
	held g = { 0, 1 };
	const bool ready = begin() == 1, resumed = ready && (act & RESUME) && get("auto").whole;

	if (resumed) g = get("auto");
	keep_drawn(stem, game, resumed);
	now_s += 60;
	if (act & SLOT) load(&g, "1", how);
	if (act & AUTO) load(&g, "auto", how);
	if (act & UNDO) load(&g, keep_undo(stem, game), how);
	if (act & UNDO2) load(&g, keep_undo(stem, game), how);
	if (end == END_NOT || !room(p)) return;
	put(p, (held){ g.hours, end == END_SAVED }, keep_coming(stem));
	keep_saved(stem);
	keep_ended(stem, game);
}

/* Two names on one data that the next start has left where they are */
static const char *twins_left(void)
{
	static char say[NAME_MAX * 2 + 32];
	struct dirent *e;
	const char *o = NULL;
	char p[KEEP_PATH];
	DIR *d = opendir(dir);

	while (d && !o && (e = readdir(d))) {
		snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
		if (e->d_name[0] != '.' && (o = other_name(p)))
			snprintf(say, sizeof say, "%s and %s are left on one data", e->d_name, o);
	}
	if (d) closedir(d);
	return o ? say : NULL;
}

static int fail;                 /* the rename that fails in the row, from 1 */
static int lost;                 /* the start before which the note goes, from 1 */

/* As the player finds it at the next start */
static const char *found(void)
{
	bool any = false;
	const char *u, *was = NULL;
	char p[KEEP_PATH];
	int  i;

	for (i = 0; i < NALL - 1; i++) any = any || (get(ALL[i]).hours && get(ALL[i]).whole);
	if (!any) return "the hours are gone";
	if (!keep_there(keep_path(stem, "1", p))) return "the player's own save went";
	if ((lost || fail) && !carried) return NULL;
	if (get("now").hours) return "a state is left where nobody looks";
	if (get("auto").hours && get("auto").whole) return NULL;
	/* Auto cannot be read: what it was made from comes up at the first frame */
	keep_begin(stem, game);
	keep_drawn(stem, game, false);
	/* And one of Undo Load's that cannot be says so as it is tried, and the
	 * next one comes up */
	while ((u = keep_undo(stem, game)) && !get(u).whole && u != was) {
		keep_damaged(stem, game, u);
		was = u;
	}
	if (u && get(u).hours) return NULL;
	return "the hours are there, but the player cannot get to them";
}

static void hours(void)
{
	char p[KEEP_PATH];

	clear();
	now_s = 1000;
	put(keep_path(stem, "auto", p), (held){ 1, 1 }, (keep_info){ 36000, 1 });
	keep_play_note(stem, p, (keep_info){ 36000, 0 });
	put(keep_path(stem, "1", p), (held){ 0, 1 }, (keep_info){ LONG_MAX, LONG_MAX });
}

static void forget(void)
{
	char p[KEEP_PATH];

	snprintf(p, sizeof p, "%s.played.states", stem);
	unlink(p);
}

/* A full card: all that may go, before the next start */
static bool full;
static int  made, made_moves;    /* renames in the last row, and the saves' with them */
static int  next_moves, next_steps;   /* in the start after it */
static int  twin, twin2;         /* the rename cut off in the row, and in the start after it */

static void row(const int *act, const int *end, int n, int cut, int again)
{
	volatile int i = 0;
	const char *bad;
	const int failed = fail_at;
	int j;

	runs++;
	hours();
	wrong = NULL;
	steps = renames = moves = 0;
	now_counts = false;      /* a cut left it as it was */
	cut_at = cut;
	twin_at = twin;
	if (!setjmp(power)) {
		for (; i < n; i++) {
			if (lost == i + 1) forget();
			play(act[i], end[i]);
			while (full && keep_clean(stem, game, NULL)) {}
		}
	} else cuts++;
	unlink(game);
	made = renames;
	made_moves = moves;
	fail_at = 0;             /* the card is well again at the next start */
	steps = moves = 0;
	now_counts = false;
	cut_at = again;
	twin_at = twin2;
	if (!setjmp(power)) begin();
	else {
		unlink(game);
		cut_at = twin_at = 0;
		begin();
	}
	cut_at = twin_at = 0;
	next_moves = moves;
	next_steps = steps;
	bad = twins_left();
	if (!bad) bad = found();
	if (wrong) bad = wrong;
	if (!bad) return;
	if (++fails > 12) return;
	printf("  FAIL %s%s: cut %d, then %d, rename %d%s, note %d, two names %d, then %d;", bad,
	       full ? ", the card full" : "", cut, again, failed, fail_on ? " on" : "", lost, twin, twin2);
	for (j = 0; j < n; j++) printf(" [%d end %d]", act[j], end[j]);
	for (j = 0; j < NALL; j++) {
		held h = get(ALL[j]);
		char p[KEEP_PATH];

		if (keep_there(keep_path(stem, ALL[j], p)))
			printf(" %s=%c%c%ld", ALL[j], h.hours ? 'H' : 'm', h.whole ? '.' : '!', keep_play(stem, p));
	}
	printf("\n");
}

/* A line each SAY rows while a length is played: one length is minutes on a
 * slow computer, and a check that says nothing past its limit is stopped as
 * one that hangs (tools/check-run.py) */
#define SAY 1000
static void say(int n)
{
	static int at = SAY;

	if (runs < at) return;
	printf("  %s rows of %d start%s: %d played so far\n", fails ? "FAIL" : "ok  ", n, n == 1 ? "" : "s", runs);
	at = runs - runs % SAY + SAY;
}

static int every = 1;            /* of the rows of two and more, one in so many */
static void all(int n, int cuts_too)
{
	int act[4], end[4], code, i, total = 1;

	for (i = 0; i < n; i++) total *= NACTS * ENDS;
	for (code = 0; code < total; code++) {
		int c = code, k, last, broken = 0;

		const int cut_too = cuts_too > 1 && every > 1 && code % 6 ? 1 : cuts_too;

		if (n > 1 && code % every) continue;
		for (i = 0; i < n; i++) {
			act[i] = ACTS[c % NACTS];
			c /= NACTS;
			end[i] = c % ENDS;
			c /= ENDS;
			broken += end[i] == END_BROKEN;
		}
		/* One save that cannot be read is what a second copy is for */
		if (broken > 1) continue;
		row(act, end, n, 0, 0);
		say(n);
		if (!cut_too) continue;
		last = made;
		for (fail_on = 0; fail_on < 2; fail_on++)
			for (k = 1; k <= last; k++) {
				for (carried = false;; carried = true) {
					fail = fail_at = k;
					row(act, end, n, 0, 0);
					if (carried) break;
				}
				carried = false;
			}
		fail = fail_at = fail_on = 0;
		for (lost = 1; lost <= n; lost++) {
			row(act, end, n, 0, 0);
			/* Known all the same */
			carried = true;
			row(act, end, n, 0, 0);
			carried = false;
		}
		lost = 0;
		/* Both names left by the cut, and again in the start after it */
		row(act, end, n, 0, 0);
		last = made_moves;
		for (twin = 1; twin <= last; twin++) {
			int m, more, cuts2;

			row(act, end, n, 0, 0);
			more = next_moves;
			cuts2 = next_steps;
			for (twin2 = 1; cut_too > 1 && twin2 <= more; twin2++) row(act, end, n, 0, 0);
			twin2 = 0;
			for (m = 1; cut_too > 1 && m <= cuts2; m++) row(act, end, n, 0, m);
		}
		twin = 0;
		hours();
		steps = cut_at = 0;
		for (i = 0; i < n; i++) {
			play(act[i], end[i]);
			while (full && keep_clean(stem, game, NULL)) {}
		}
		last = steps;
		for (k = 1; k <= last; k++) {
			row(act, end, n, k, 0);
			if (cut_too > 1) {
				int m, more = steps;

				for (m = 1; m <= more; m++) row(act, end, n, k, m);
			}
		}
	}
}

/* Undo Load's cannot be loaded, on a card that takes no note: the next one
 * comes up, and it does not come back in this start */
static void damaged(void)
{
	const keep_info none = { LONG_MAX, LONG_MAX };
	const char *a, *b;
	char p[KEEP_PATH];
	bool ok;

	clear();
	cut_at = 0;
	keep_begin(stem, game);
	put(keep_path(stem, "kept", p), (held){ 1, 1 }, none);
	put(keep_path(stem, "kept2", p), (held){ 1, 0 }, none);
	fail_at = fail_on = 1;
	renames = 0;
	a = keep_undo(stem, game);
	if (a) keep_damaged(stem, game, a);
	b = keep_undo(stem, game);
	ok = a && b && strcmp(a, b);
	if (b) keep_damaged(stem, game, b);
	ok = ok && !keep_undo(stem, game);
	fail_at = fail_on = 0;
	keep_begin(stem, game);
	ok = ok && keep_undo(stem, game);
	printf("  %s one that cannot be loaded is passed over until the next start, on a full card too\n", ok ? "ok  " : "FAIL");
	if (!ok) fails++;
	clear();
}

/* Two states of one size and one time, their ends different: neither goes */
static void alike(void)
{
	static const char *const TWO[] = { "undo", "kept" };
	struct timeval at[2] = { { 1000000, 0 }, { 1000000, 0 } };
	char p[KEEP_PATH];
	bool ok;
	int  i;

	clear();
	cut_at = twin_at = 0;
	for (i = 0; i < 2; i++) {
		FILE *f = fopen(keep_path(stem, TWO[i], p), "w");

		if (!f) exit(2);
		fprintf(f, "H. %099d", i);
		fclose(f);
		utimes(p, at);
	}
	keep_begin(stem, game);
	ok = keep_there(keep_path(stem, "undo", p)) && keep_there(keep_path(stem, "kept", p));
	printf("  %s two states of one size and one time are two\n", ok ? "ok  " : "FAIL");
	if (!ok) fails++;
	clear();
}

/* After a card check: Auto is empty, and an old file is kept aside for it. Its
 * data is where the check left it, never the old one */
static void emptied(void)
{
	static const char *const AT[] = { "auto.state.tmp", "now.state" };
	struct timeval at[2] = { { 1000000, 0 }, { 1000000, 0 } };
	char p[KEEP_PATH], a[KEEP_PATH];
	held h;
	bool ok = true;
	int  i;

	for (i = 0; i < 2; i++) {
		FILE *f;

		clear();
		cut_at = twin_at = 0;
		snprintf(p, sizeof p, "%s/.Port.sh.auto.state" LEFTOVER_KEPT, dir);
		if (!(f = fopen(p, "w"))) exit(2);
		fputs("m. long ago", f);
		fclose(f);
		snprintf(p, sizeof p, "%s.%s", stem, AT[i]);
		put(p, (held){ 1, 1 }, (keep_info){ LONG_MAX, LONG_MAX });
		utimes(p, at);
		if (!(f = fopen(keep_path(stem, "auto", a), "w"))) exit(2);
		fclose(f);
		utimes(a, at);
		keep_begin(stem, game);
		h = get("auto");
		ok = ok && h.hours && h.whole;
	}
	printf("  %s a card check emptied Auto: its own data comes back, not an old one\n", ok ? "ok  " : "FAIL");
	if (!ok) fails++;
	clear();
}

/* The port ends and "saved" was said, but there is no file: the game from
 * before is there at the next start, and the player can get to it. Resumed,
 * it is Auto, to be picked by hand; left behind by a start from the
 * beginning, it is Undo Load's */
static void no_file(void)
{
	char p[KEEP_PATH];
	bool ok = true;
	int  resumed;

	for (resumed = 0; resumed < 2; resumed++) {
		const char *u;

		hours();
		steps = cut_at = twin_at = fail_at = 0;
		wrong = NULL;
		ok = ok && begin() == 1;
		keep_drawn(stem, game, resumed);
		now_s += 60;
		ok = ok && room(p);
		keep_saved(stem);
		ok = ok && !keep_ended(stem, game);       /* the player is told */
		unlink(game);
		ok = ok && begin() == 0;                  /* never by itself */
		keep_drawn(stem, game, false);
		u = keep_undo(stem, game);
		ok = ok && (resumed ? get("auto").hours && get("auto").whole : u && get(u).hours && get(u).whole) && !wrong;
	}
	unlink(game);
	printf("  %s \"saved\" with no file: the game from before is there at the next start\n", ok ? "ok  " : "FAIL");
	if (!ok) fails++;
	clear();
}

int main(int argc, char **argv)
{
	setvbuf(stdout, NULL, _IOLBF, 0);
	const int longest = argc > 1 ? atoi(argv[1]) : 2;
	int n;

	/* All of them, and the second cut in each, only when a length is
	 * given: that is minutes */
	if (argc < 2) every = 23;
	if (!mkdtemp(dir)) { perror(dir); return 2; }
	/* What portkeep.h says of each repair, thousands of times */
	if (!freopen("/dev/null", "w", stderr)) return 2;
	snprintf(stem, sizeof stem, "%s/Port.sh", dir);
	snprintf(game, sizeof game, "%s/game", dir);
	for (n = 1; n <= longest; n++) {
		/* The second cut too, for rows of two only when a length is given:
		 * that is minutes */
		for (full = false;; full = true) {
			all(n, n == 1 || (n == 2 && argc > 1) ? 2 : 1);
			if (full) break;
		}
		full = false;
		printf("  %s %s of %d start%s, %d so far, %d with the power cut\n", fails ? "FAIL" : "ok  ",
		       n > 1 && every > 1 ? "one row in 23" : "every row", n,
		       n == 1 ? "" : "s", runs, cuts);
	}
	damaged();
	alike();
	emptied();
	no_file();
	rmdir(dir);
	if (fails) { printf("%d of %d lost play\n", fails, runs); return 1; }
	printf("ok: hours of play outlive every start, load, end and power cut tried\n");
	return 0;
}
