/* SPDX-License-Identifier: GPL-3.0-only */
/* A game's battery save written back to the card (src/save.c), the file
 * itself compared: this is save.c as Diatom has it, with a core of plain
 * memory and a card that can fill up or stop at any step.
 *
 *   - a file that is not there, one shorter than the core's save RAM and one
 *     as long: what is written is the RAM, no byte more;
 *   - one that is longer (PicoDrive's Sega CD save with its RAM cartridge,
 *     72 KB, on a core that keeps 8): the RAM, and the rest as it was, after
 *     a save in play, after the way out, and after a second game;
 *   - a game that saves nothing writes nothing, whatever the file's length;
 *   - a core that says another size once its game runs (mGBA finds a GBA
 *     game's save type then, Genesis Plus GX counts what the game used): the
 *     RAM it gave at the start, none of the old file inside it;
 *   - a card that fills up at any byte: the old file, whole, and no other;
 *   - a card that was full as the game saved, and is not any more: the save
 *     is written with no other save made, in play and on the way out, once;
 *   - the player hears of a save the card did not take: once until it takes
 *     one, at once for a file not read whole, and at the game's end for one
 *     that was never written, not for one written after all;
 *   - a file that is not read whole: moved aside, all of it, as the new save
 *     takes its name, one moved before stays too; and one that won't open is
 *     not written over, the save waiting until it does;
 *   - a folder the card can't look into: no reason to take the game's save for
 *     none, there or in the other folder, as it starts and as it saves; the
 *     player hears of it, nothing is written, and once the card answers the
 *     save is, all that was there kept;
 *   - a battery the core has only once its game runs, with a file there from
 *     before: saved, the old file whole beside it;
 *   - the menu opened right after the game saved: written then, with no frame
 *     and no second gone by, and one the card refused tried again;
 *   - a write nobody asked for, before the game has saved: the RAM as it was
 *     loaded, never memory not filled yet;
 *   - a card that takes the bytes and then fails to write them out: the old
 *     file whole, and the save tried again;
 *   - a rename the card fails to write out: the save tried again;
 *   - a whole save that has not got its name, and no file
 *     under the name: the next start has it; a short one, or beside a file
 *     that is there, is not taken;
 *   - how long a save took, in the log: the first in play, one far slower than
 *     those before it, and the one on the way out, not every one of them;
 *   - what is left beside a save: a start removes nothing of it, it never
 *     is the save, and never stops a save from having data of its own;
 *   - stopped at any step: the old file whole, or the new one whole,
 *     and the next game saves as ever.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* The card: room for `room` bytes more (-1: any), and the power gone at step
 * `cut` (-1: never), a step being a write (half its bytes there), a sync or
 * a rename, before it or after it */
static long room = -1, cut = -1, step;
static int renames, fulls;   /* saves in place; writes a full card refused */
static bool nosync;          /* the card fails as it writes a file out... */
static int syncs;            /* ...after this many more that go well */
static int nosyncs;
static int slow;             /* a save's rename takes this many ms... */
static int gone;             /* ...and all of them so far, on the card's clock */
static bool norename;        /* it renames nothing */
static time_t later;
static long bad = -1;        /* the byte of a file the card can't read (-1: none) */
static bool shut;            /* files there can't be opened to be read */
static bool blind;           /* nothing in the folder can be looked at or opened */
static bool wakes;           /* ...till the first file that is opened */

static void power(void)
{
	if (cut >= 0 && step++ == cut) _exit(99);
}

static ssize_t card_write(int fd, const void *d, size_t n)
{
	size_t half = n / 2;

	power();
	if (room >= 0 && (long)n > room) {
		ssize_t w = write(fd, d, (size_t)room);

		/* As a full card does it: what fits, and nothing the next time */
		room = 0;
		__atomic_add_fetch(&fulls, 1, __ATOMIC_SEQ_CST);
		if (w > 0) return w;
		errno = ENOSPC;
		return -1;
	}
	if (cut >= 0) {
		if (write(fd, d, half) != (ssize_t)half) return -1;
		power();
		if (write(fd, (const char *)d + half, n - half) != (ssize_t)(n - half)) return -1;
	} else if (write(fd, d, n) != (ssize_t)n) return -1;
	if (room >= 0) room -= (long)n;
	return (ssize_t)n;
}

static int card_fsync(int fd)
{
	power();
	if (__atomic_load_n(&nosync, __ATOMIC_SEQ_CST) && syncs-- <= 0) {
		__atomic_add_fetch(&nosyncs, 1, __ATOMIC_SEQ_CST);
		errno = EIO;
		return -1;
	}
	/* Counted, not done: the power goes with the process here (power), which
	 * leaves the files as they are, and a computer's own disk takes its time */
	(void)fd;
	return 0;
}

static int card_renameat(int da, const char *a, int db, const char *b)
{
	int r;

	power();
	if (norename) { errno = EIO; return -1; }
	r = renameat(da, a, db, b);
	power();
	/* Before it is counted: a test that saw the rename may change `slow`,
	 * and this save has had its own */
	__atomic_add_fetch(&gone, __atomic_load_n(&slow, __ATOMIC_SEQ_CST), __ATOMIC_SEQ_CST);
	__atomic_add_fetch(&renames, 1, __ATOMIC_SEQ_CST);
	return r;
}

static FILE *card_fopen(const char *path, const char *how)
{
	if (wakes) blind = false;
	if (blind || (shut && access(path, F_OK) == 0)) { errno = EIO; return NULL; }
	return fopen(path, how);
}

static int card_open(const char *path, int how, mode_t mode)
{
	if (blind || (shut && (how & O_ACCMODE) == O_RDONLY)) { errno = EIO; return -1; }
	return open(path, how, mode);
}

static int card_stat(const char *path, struct stat *st)
{
	if (blind) { errno = EIO; return -1; }
	return stat(path, st);
}

static int card_lstat(const char *path, struct stat *st)
{
	if (blind) { errno = EIO; return -1; }
	return lstat(path, st);
}

static int card_access(const char *path, int how)
{
	if (blind) { errno = EIO; return -1; }
	return access(path, how);
}

/* A stream gives up at the byte */
static size_t card_read(void *d, size_t one, size_t n, FILE *f)
{
	long at = ftell(f);

	if (bad >= 0 && at + (long)(one * n) > bad) n = at < bad ? (size_t)(bad - at) / one : 0;
	return n ? fread(d, one, n, f) : 0;
}

/* New memory with something in it, as it has on a handheld */
static bool nomem, nothread;
static void *full_malloc(size_t n)
{
	void *p = nomem ? NULL : malloc(n);

	if (p) memset(p, 0xee, n);
	return p;
}

static int card_clock(clockid_t c, struct timespec *t)
{
	int r = clock_gettime(c, t);

	t->tv_nsec += __atomic_load_n(&gone, __ATOMIC_SEQ_CST) % 1000 * 1000000L;
	t->tv_sec += later + __atomic_load_n(&gone, __ATOMIC_SEQ_CST) / 1000 + t->tv_nsec / 1000000000L;
	t->tv_nsec %= 1000000000L;
	return r;
}

static int new_thread(pthread_t *t, const pthread_attr_t *a, void *(*f)(void *), void *arg)
{
	return nothread ? EAGAIN : pthread_create(t, a, f, arg);
}

#define pthread_create new_thread
#define write         card_write
#define fsync         card_fsync
#define renameat      card_renameat
#define fopen         card_fopen
#define fread         card_read
#define open(p, how, ...) card_open(p, how, 0644)
#define stat(p, st)   card_stat(p, st)
#define lstat(p, st)  card_lstat(p, st)
#define access        card_access
#define malloc        full_malloc
#define clock_gettime card_clock
#include "../src/save.c"
#undef write
#undef pthread_create
#undef fsync
#undef renameat
#undef fopen
#undef fread
#undef open
#undef stat
#undef lstat
#undef access
#undef malloc
#undef clock_gettime

#include "savealone.h"
#define BIG RAM_MAX

static char dir[] = "/tmp/diatom-savetail-XXXXXX", srm[600], tmp[620];

static uint8_t old_at(size_t i) { return (uint8_t)(i * 7 + i / 256 + 3); }

static void put(size_t n)
{
	FILE *f = fopen(srm, "wb");
	size_t i;

	for (i = 0; i < n; i++) fputc(old_at(i), f);
	fclose(f);
	/* A time of its own, as a file from before has: one second and one length
	 * are taken for one data (leftover.h) */
	{ static time_t at = 1600000000;
	  struct timespec t[2] = { { .tv_sec = at }, { .tv_sec = at } };
	  at += 60;
	  utimensat(AT_FDCWD, srm, t, 0); }
}

static size_t get(uint8_t *b)
{
	FILE *f = fopen(srm, "rb");
	size_t n;

	if (!f) return 0;
	n = fread(b, 1, BIG + 100, f);
	fclose(f);
	return n;
}

static bool found_before;    /* diatom_save_find was called by itself */
static void start(size_t n)
{
	static diatom_core c;

	c.get_memory_data = core_data;
	c.get_memory_size = core_size;
	ram_n = ram_then = n;
	running = false;
	memset(ram, 0xff, sizeof ram);
	if (!found_before) diatom_save_find(dir, "/roms/Game.chd");
	diatom_save_init(&c, dir, "/roms/Game.chd");
	running = true;
}

/* The game saves `v` over a part of its RAM; what the RAM is then, kept */
static uint8_t want[BIG + 100];
static void game_saves(uint8_t v)
{
	memset(ram + ram_n / 4, v, ram_n / 2);
	memcpy(want, ram, ram_n);
}

/* Play on until the writer has written, the second between two writes over */
static bool play_on(void)
{
	int was = __atomic_load_n(&renames, __ATOMIC_SEQ_CST), i;

	later += 5;
	for (i = 0; i < 16; i++) diatom_save_tick();
	for (i = 0; i < 2000 && __atomic_load_n(&renames, __ATOMIC_SEQ_CST) == was; i++) usleep(1000);
	return i < 2000;
}

/* The file is the RAM, and then the old file from there to its end */
static bool is_saved(size_t n, size_t file_n)
{
	static uint8_t b[BIG + 200];
	size_t total = file_n > n ? file_n : n, i;

	if (get(b) != total || memcmp(b, want, n)) return false;
	for (i = n; i < total; i++) if (b[i] != old_at(i)) return false;
	return true;
}

static bool is_old(size_t file_n)
{
	static uint8_t b[BIG + 200];
	size_t i;

	if (get(b) != file_n) return false;
	for (i = 0; i < file_n; i++) if (b[i] != old_at(i)) return false;
	return true;
}

static void both_ways(const char *what, size_t n, size_t file_n)
{
	int was;

	unlink(srm);
	if (file_n) put(file_n);
	start(n);
	was = renames;
	diatom_save_shutdown();
	check(renames == was && (file_n ? is_old(file_n) : access(srm, F_OK) != 0),
	      "%s: a game that saves nothing writes nothing", what);

	start(n);
	game_saves(0xa1);
	check(play_on() && is_saved(n, file_n), "%s: saved in play", what);
	game_saves(0xa2);
	diatom_save_shutdown();
	check(is_saved(n, file_n), "%s: saved on the way out", what);

	start(n);
	check(!memcmp(ram, want, n), "%s: the next game has it", what);
	game_saves(0xa3);
	diatom_save_shutdown();
	check(is_saved(n, file_n), "%s: and saves as the first did", what);
}

static void full_card(size_t n, size_t file_n)
{
	size_t total = file_n > n ? file_n : n;
	size_t at[] = { 0, 1, n / 2, n - 1, n, n + 1, total - 1 };
	unsigned i;
	bool in_play = true, out = true;

	for (i = 0; i < sizeof at / sizeof *at; i++) {
		if (at[i] >= total) continue;
		put(file_n);
		start(n);
		game_saves(0xb1);
		room = (long)at[i];
		later += 5;
		{ int k; for (k = 0; k < 16; k++) diatom_save_tick(); }
		/* The writer is done with it once it is stopped */
		diatom_save_shutdown();
		if (!is_old(file_n) || access(tmp, F_OK) == 0) in_play = false;
		put(file_n);
		start(n);
		game_saves(0xb2);
		room = (long)at[i];
		diatom_save_shutdown();
		if (!is_old(file_n) || access(tmp, F_OK) == 0) out = false;
		room = -1;
	}
	check(in_play, "a full card in play, a file of %zu on a core's %zu: the old one whole", file_n, n);
	check(out, "and on the way out");
}

/* Play on, `secs` going by, until the writer has met a full card */
static bool refused(int secs)
{
	int was = __atomic_load_n(&fulls, __ATOMIC_SEQ_CST), i;

	later += secs;
	for (i = 0; i < 16; i++) diatom_save_tick();
	for (i = 0; i < 300 && __atomic_load_n(&fulls, __ATOMIC_SEQ_CST) == was; i++) usleep(1000);
	/* and is waiting again */
	usleep(20000);
	return i < 300;
}

static void room_again(size_t n, size_t file_n)
{
	int was, said;

	put(file_n);
	start(n);
	game_saves(0xe1);
	room = 0;
	said = errors;
	check(!diatom_save_failed(), "nothing to say as the game starts");
	check(refused(5) && is_old(file_n), "a full card as the game saves, a file of %zu on a core's %zu", file_n, n);
	{ const char *p = diatom_save_failed(); check(p && !strcmp(p, srm), "the player hears of it"); }
	check(!refused(2), "not tried again at every look");
	check(refused(20), "tried again after a while, still full");
	check(refused(20) && errors == said + 1, "and said in the log once: %d", errors - said);
	check(!diatom_save_failed(), "once, not at every try");
	room = -1;
	later += 15;
	check(play_on() && is_saved(n, file_n), "room again: the save is written, the game having saved no more");
	said = errors;
	game_saves(0xe4);
	room = 0;
	check(refused(5) && errors == said + 1, "full again after that: said again");
	check(diatom_save_failed() != NULL, "to the player too");
	room = -1;
	later += 15;
	check(play_on() && is_saved(n, file_n), "and written again");
	was = renames;
	later += 60;
	{ int k; for (k = 0; k < 64; k++) diatom_save_tick(); }
	usleep(50000);
	diatom_save_shutdown();
	check(renames == was && is_saved(n, file_n), "and once");

	put(file_n);
	start(n);
	game_saves(0xe2);
	room = 0;
	check(refused(5), "a full card as the game saves");
	room = -1;
	diatom_save_shutdown();
	check(is_saved(n, file_n), "room again as it is left: written on the way out");
	check(!diatom_save_failed(), "and nothing to say of it");

	/* The next game starts with nothing left over from one never written */
	put(file_n);
	start(n);
	game_saves(0xe3);
	room = 0;
	refused(5);
	diatom_save_failed();
	diatom_save_shutdown();
	check(diatom_save_failed() && !diatom_save_failed(), "full to the end: said as the game ends, though it was in play");
	room = -1;
	put(file_n);
	start(n);
	was = renames;
	later += 60;
	{ int k; for (k = 0; k < 64; k++) diatom_save_tick(); }
	usleep(50000);
	diatom_save_shutdown();
	check(renames == was && is_old(file_n), "full to the end: the next game writes nothing it did not save");
}

/* The write goes well and the fsync does not: what the card has of the new
 * file is not known, so it is not a save */
static void not_written_out(size_t n, size_t file_n)
{
	int was, i;

	put(file_n);
	start(n);
	game_saves(0xe5);
	__atomic_store_n(&nosync, true, __ATOMIC_SEQ_CST);
	was = nosyncs;
	later += 5;
	for (i = 0; i < 16; i++) diatom_save_tick();
	for (i = 0; i < 2000 && __atomic_load_n(&nosyncs, __ATOMIC_SEQ_CST) == was; i++) usleep(1000);
	usleep(20000);
	check(i < 2000 && is_old(file_n) && access(tmp, F_OK) != 0,
	      "a save the card fails to write out, a file of %zu on a core's %zu: the old one whole", file_n, n);
	__atomic_store_n(&nosync, false, __ATOMIC_SEQ_CST);
	later += 15;
	check(play_on() && is_saved(n, file_n), "and it is written once the card can, the game having saved no more");
	{
		static uint8_t before[BIG + 100];

		memcpy(before, want, n);
		game_saves(0xe6);
		nosync = true;
		diatom_save_shutdown();
		nosync = false;
		memcpy(want, before, n);
	}
	check(is_saved(n, file_n) && access(tmp, F_OK) != 0, "on the way out: the save before it whole");
}

/* The save is written and renamed, and `good` syncs later the card fails: the
 * rename may not be on it, so the save is written again */
static void not_renamed_out(size_t n, int good)
{
	int was, i;

	put(n);
	start(n);
	game_saves(0xe7);
	syncs = good;
	was = nosyncs;
	__atomic_store_n(&nosync, true, __ATOMIC_SEQ_CST);
	later += 5;
	for (i = 0; i < 16; i++) diatom_save_tick();
	for (i = 0; i < 2000 && __atomic_load_n(&nosyncs, __ATOMIC_SEQ_CST) == was; i++) usleep(1000);
	usleep(20000);
	check(i < 2000 && (is_old(n) || is_saved(n, n)), "the card fails at sync %d of a save: the old one or the new one, whole", good + 1);
	__atomic_store_n(&nosync, false, __ATOMIC_SEQ_CST);
	syncs = 0;
	later += 15;
	check(play_on() && is_saved(n, n), "and the save is written again");
	diatom_save_shutdown();
}

static void put_tmp(size_t n)
{
	put(n);
	rename(srm, tmp);
}

/* The old file beside the save, every byte of it */
static bool kept(const char *end, size_t file_n)
{
	static uint8_t b[BIG + 200];
	char path[640];
	FILE *f;
	size_t i, n;

	snprintf(path, sizeof path, "%s%s", srm, end);
	if (!(f = fopen(path, "rb"))) return false;
	n = fread(b, 1, sizeof b, f);
	fclose(f);
	if (n != file_n) return false;
	for (i = 0; i < n; i++) if (b[i] != old_at(i)) return false;
	return true;
}

static void unkeep(void)
{
	char path[640];

	snprintf(path, sizeof path, "%s.unread", srm);
	unlink(path);
	snprintf(path, sizeof path, "%s.unread2", srm);
	unlink(path);
	snprintf(path, sizeof path, "%s/.Game.srm.unread-newer", dir);
	unlink(path);
	/* and what may have been a save's own data (leftover.h): two files of
	 * one second and one length here are taken for that */
	snprintf(path, sizeof path, "%s/.Game.srm.zyperos-kept", dir);
	unlink(path);
	{ int i; size_t at = strlen(path);
	  for (i = 2; i <= 9; i++) { snprintf(path + at, sizeof path - at, "%d", i); unlink(path); }
	  for (i = 1; i <= 9; i++) { snprintf(path, sizeof path, "%s/.%d.zyperos-kept", dir, i); unlink(path); } }
}

/* The game played on, the card's time to try again gone by each time */
static void tries(int n)
{
	int k;

	for (; n > 0; n--) {
		later += 15;
		for (k = 0; k < 16; k++) diatom_save_tick();
		usleep(20000);
	}
}

/* A second name on the save's data, as a cut rename leaves it on FAT and
 * exFAT. A copy of its size and time here, the names being what is looked at:
 * a link is one file to rename(2) */
static void twin(const char *to)
{
	static uint8_t b[BIG + 200];
	struct stat st;
	struct timespec t[2];
	size_t n = get(b);
	FILE *f = fopen(to, "wb");

	fwrite(b, 1, n, f);
	fclose(f);
	stat(srm, &st);
	t[0].tv_sec = t[1].tv_sec = st.st_mtime;
	t[0].tv_nsec = t[1].tv_nsec = 0;
	utimensat(AT_FDCWD, srm, t, 0);
	utimensat(AT_FDCWD, to, t, 0);
}

/* The hidden name's file is the old one, and goes with the test */
static bool aside_is_old(size_t file_n)
{
	static uint8_t b[BIG + 200];
	char path[640];
	size_t i, n = 0;
	FILE *f;

	snprintf(path, sizeof path, "%s/.Game.srm.zyperos-kept", dir);
	if ((f = fopen(path, "rb"))) {
		n = fread(b, 1, sizeof b, f);
		fclose(f);
		unlink(path);
	}
	if (n != file_n) return false;
	for (i = 0; i < n; i++) if (b[i] != old_at(i)) return false;
	return true;
}

static bool tmp_is(const uint8_t *d, size_t n)
{
	static uint8_t b[BIG + 200];
	FILE *f = fopen(tmp, "rb");
	size_t got;

	if (!f) return false;
	got = fread(b, 1, sizeof b, f);
	fclose(f);
	return got == n && !memcmp(b, d, n);
}

/* The power went between a save's writing and its rename */
static void left_beside(size_t n, size_t file_n)
{
	static uint8_t b[BIG + 200];
	size_t i;

	unlink(srm);
	put_tmp(file_n);
	start(n);
	for (i = 0; i < n && ram[i] == old_at(i); i++) ;
	check(i == n && is_old(file_n) && access(tmp, F_OK) != 0,
	      "a whole save of %zu with no name yet, on a core's %zu: the game has it, and it has its name", file_n, n);
	game_saves(0xe8);
	diatom_save_shutdown();
	check(is_saved(n, file_n) && kept(".unread", file_n),
	      "and saves, with that one beside it: its length is all that says it is whole");
	unkeep();

	unlink(srm);
	put_tmp(file_n);
	norename = true;
	start(n);
	norename = false;
	for (i = 0; i < n && ram[i] == old_at(i); i++) ;
	check(i == n, "a card that will not rename it: the game has it all the same");
	game_saves(0xed);
	diatom_save_shutdown();
	check(is_saved(n, file_n) && kept(".unread", file_n), "and its next save does not write over it");
	unkeep();

	unlink(srm);
	unlink(tmp);
	put_tmp(n - 1);
	start(n);
	check(ram[0] == 0xff && access(srm, F_OK) != 0 && kept(".unread", n - 1) && diatom_save_failed(),
	      "a short one: not taken, kept, and the player hears of it");
	game_saves(0xe9);
	diatom_save_shutdown();
	check(is_saved(n, 0), "and the game saves");
	unkeep();

	/* The card takes no name twice: what it has of the save stays whole */
	unlink(srm);
	start(n);
	game_saves(0xee);
	norename = true;
	tries(1);
	{ static uint8_t was[BIG + 100]; bool whole;
	  memcpy(was, want, n);
	  game_saves(0xef);
	  room = 0;
	  tries(2);
	  whole = tmp_is(was, n) && access(srm, F_OK) != 0;
	  room = -1;
	  tries(1);
	  check(whole && tmp_is(was, n), "a first save with no name yet is the only one: never written over");
	}
	norename = false;
	diatom_save_shutdown();
	check(is_saved(n, 0) && access(tmp, F_OK) != 0, "and the last one is in its place once the card takes it");

	put_tmp(n);
	put(n);
	memset(b, 0x5a, n);
	{ FILE *f = fopen(tmp, "wb"); fwrite(b, 1, n, f); fclose(f); }
	{ struct timespec t[2] = { { .tv_sec = 1700000000 }, { .tv_sec = 1700000000 } }; utimensat(AT_FDCWD, srm, t, 0); }
	start(n);
	check(ram[0] == old_at(0) && is_old(n) && access(tmp, F_OK) != 0,
	      "one beside a save that is there: the save is the save");
	{ char p[640]; struct stat st;
	  snprintf(p, sizeof p, "%s/.Game.srm.unread-newer", dir);
	  check(stat(p, &st) == 0 && (size_t)st.st_size == n, "and the other, maybe the newer, under a hidden name");
	}
	diatom_save_shutdown();

	/* The power gone in the rename itself, both names on the one data:
	 * writing over the .tmp, or removing it, would take the save's */
	unkeep();
	unlink(srm);
	put(n);
	twin(tmp);
	start(n);
	game_saves(0xeb);
	diatom_save_shutdown();
	check(is_saved(n, n) && access(tmp, F_OK) != 0 && aside_is_old(n),
	      "one that may be the save's own data: not written over and not removed, a hidden name on it");

	/* The newer one a cut left, before another takes its place: it may be the
	 * data of the save, of the .tmp or of an unread one, each in turn */
	{
		const char *const of[] = { "%s/Game.srm", "%s/Game.srm.tmp", "%s/Game.srm.unread" };
		const char *const as[] = { "%s/.Game.srm.zyperos-kept", "%s/.Game.srm.tmp.zyperos-kept",
		                           "%s/.Game.srm.unread.zyperos-kept" };
		int k;

		for (k = 0; k < 3; k++) {
			char newer[640], other[640], kept_as[640];
			struct timespec t[2] = { { .tv_sec = 1600000000 + k * 1000 }, { .tv_sec = 1600000000 + k * 1000 } };

			unkeep();
			unlink(srm);
			put_tmp(n);
			put(n);
			snprintf(newer, sizeof newer, "%s/.Game.srm.unread-newer", dir);
			snprintf(other, sizeof other, of[k], dir);
			snprintf(kept_as, sizeof kept_as, as[k], dir);
			if (k == 2) { rename(srm, other); put(n); }
			{ FILE *f = fopen(newer, "wb"); size_t i; for (i = 0; i < n; i++) fputc(0x5e, f); fclose(f); }
			utimensat(AT_FDCWD, other, t, 0);
			utimensat(AT_FDCWD, newer, t, 0);
			if (k != 0) { t[0].tv_sec = t[1].tv_sec = 1500000000; utimensat(AT_FDCWD, srm, t, 0); }
			start(n);
			diatom_save_shutdown();
			{ FILE *f = fopen(kept_as, "rb"); check(f && fgetc(f) == 0x5e && access(newer, F_OK) == 0,
			      k == 0 ? "the newer one before, maybe the save's own data: aside, not replaced" :
			      k == 1 ? "or the .tmp's" : "or one moved aside's"); if (f) fclose(f); }
			unlink(kept_as);
		}
		unkeep();
		unlink(srm);
	}

	/* Kept beside a save, and under the name an earlier version gave it:
	 * nothing asks for either while the save has its data */
	{
		char kept_as[640], before[640];

		snprintf(kept_as, sizeof kept_as, "%s/.Game.srm.zyperos-kept", dir);
		snprintf(before, sizeof before, "%s/.Game.srm.tmp.zyperos-kept", dir);
		unlink(srm);
		put(n);
		twin(before);
		put_tmp(n);
		diatom_save_find(dir, "/roms/Game.chd");
		start(n);
		game_saves(0xec);
		diatom_save_shutdown();
		check(is_saved(n, n) && access(before, F_OK) == 0, "a hidden one of an earlier version stays as it is");
		unlink(before);

		/* A card check gives the data to one of two names and empties the
		 * other: the save has it back before the core loads the game */
		unkeep();
		put(n);
		rename(srm, kept_as);
		fclose(fopen(srm, "wb"));
		diatom_save_find(dir, "/roms/Game.chd");
		check(is_old(n) && access(kept_as, F_OK) != 0, "an empty save has its data back, kept beside it");
		fclose(fopen(kept_as, "wb"));
		diatom_save_find(dir, "/roms/Game.chd");
		check(is_old(n), "and one that has data is not asked");
		unlink(kept_as);
		unlink(srm);
	}

	unlink(srm);
	put_tmp(n);
	put(0);
	start(n);
	check(ram[0] == old_at(0) && is_old(n) && access(tmp, F_OK) != 0, "one beside an empty file: taken");
	diatom_save_shutdown();

	/* A first save ever whose rename the card refuses stays beside it */
	unlink(srm);
	start(n);
	game_saves(0xea);
	norename = true;
	diatom_save_shutdown();
	norename = false;
	check(access(srm, F_OK) != 0, "a first save the card gives no name to");
	start(n);
	check(!memcmp(ram, want, n) && is_saved(n, 0), "is there at the next start");
	diatom_save_shutdown();
}

static bool beside(const char *end);

/* The hidden name a file of the save's own data gets */
static bool kept_there(void)
{
	char path[640];

	snprintf(path, sizeof path, "%s/.Game.srm.zyperos-kept", dir);
	return access(path, F_OK) == 0;
}

static bool nth_is_old(int i, size_t n)
{
	static uint8_t b[BIG + 200];
	char path[640];
	size_t k, got = 0;
	FILE *f;

	snprintf(path, sizeof path, i > 1 ? "%s/.Game.srm.zyperos-kept%d" : "%s/.Game.srm.zyperos-kept", dir, i);
	if (!(f = fopen(path, "rb"))) return false;
	got = fread(b, 1, sizeof b, f);
	fclose(f);
	for (k = 0; k < got; k++) if (b[k] != old_at(k)) return false;
	return got == n;
}

/* The power gone as the old file went aside: the save and one moved aside on
 * one data, seen only until the next save takes the save's name */
/* The file itself: the save's (0), or the ith hidden one's */
static ino_t node(int i)
{
	struct stat st;
	char path[640];

	snprintf(path, sizeof path, i > 1 ? "%s/.Game.srm.zyperos-kept%d" : "%s/.Game.srm.zyperos-kept", dir, i);
	return stat(i ? path : srm, &st) ? 0 : st.st_ino;
}

static void aside_twin(size_t n)
{
	char un[640], other[640];
	struct stat a, b;
	ino_t old;
	int k;

	snprintf(un, sizeof un, "%s.unread", srm);
	snprintf(other, sizeof other, "%s.unread2", srm);
	check(diatom_save_aside_of("Game.srm.unread", srm) == 1 && diatom_save_aside_of("Game.srm.unread42", srm) == 42 &&
	      !diatom_save_aside_of("Game.srm.unread1", srm) && !diatom_save_aside_of("Game.srm.unread02", srm) &&
	      !diatom_save_aside_of("Game.srm.unread100", srm) && !diatom_save_aside_of("Game.srm", srm) &&
	      !diatom_save_aside_of("Game 2.srm.unread", srm), "the names of those moved aside, and no other");
	/* the first of them, and one with none before it */
	for (k = 0; k < 2; k++) {
		unkeep();
		put(n);
		twin(k ? other : un);
		put_tmp(n / 2);
		put(n);
		twin(k ? other : un);
		old = node(0);
		start(n);
		check(kept_there() && !beside(k ? ".unread2" : ".unread"),
		      k ? "or a later one, the first gone" : "one moved aside that may be the save's own data: under a hidden name");
		check(is_old(n) && nth_is_old(2, n) && node(1) != old && node(2) == old && node(0) != old,
		      "and the save has data of its own at once, with nothing saved: another writer may replace it");
		game_saves(0x71);
		diatom_save_shutdown();
		check(is_saved(n, n) && kept_there(), "before the next save takes the name");
		check(nth_is_old(1, n) && nth_is_old(2, n), "and the save's own half is kept with it");
	}
	unkeep();
	/* the game started in between, and nothing saved */
	put(n);
	twin(tmp);
	stat(srm, &a);
	start(n);
	diatom_save_shutdown();
	stat(srm, &b);
	check(b.st_mtime == a.st_mtime, "the save's time is its own: the resume point made with it still fits");
	old = node(0);
	start(n);
	diatom_save_shutdown();
	check(node(0) == old && nth_is_old(2, n) && !nth_is_old(3, n), "and the next start, with no pair left, writes nothing");
	/* two power cuts, each with a pair, and nothing saved in between */
	unkeep();
	put(n);
	stat(srm, &a);
	for (k = 0; k < 2; k++) {
		twin(tmp);
		start(n);
		diatom_save_shutdown();
	}
	stat(srm, &b);
	check(is_old(n) && b.st_mtime == a.st_mtime, "nor do two of them move it: %ld s", (long)(b.st_mtime - a.st_mtime));
	/* a pair a start before left standing, and one hidden name removed since */
	unkeep();
	put(n);
	twin(tmp);
	snprintf(un, sizeof un, "%s/.Game.srm.zyperos-kept2", dir);
	rename(tmp, un);
	snprintf(un, sizeof un, "%s.unread", srm);
	old = node(0);
	start(n);
	check(node(0) != old && node(1) == old && is_old(n) && nth_is_old(2, n), "a pair from a start before, with a number missing: the same");
	diatom_save_shutdown();
	start(n);
	game_saves(0x72);
	diatom_save_shutdown();
	check(is_saved(n, n) && nth_is_old(1, n) && nth_is_old(2, n), "a game played in between without a save: the same");
	unkeep();
	/* a card with no room for the new one: the old one keeps its name */
	put(n);
	twin(un);
	old = node(0);
	room = 0;
	start(n);
	game_saves(0x73);
	tries(1);
	check(is_old(n) && node(0) == old && !nth_is_old(2, n), "a full card: the save has its name still");
	room = -1;
	diatom_save_shutdown();
	unkeep();
	/* the power gone at each step of it */
	{
		bool end = false, there = true, same = true;
		int s;

		for (s = 0; s < 60 && !end; s++) {
			int st = 0;
			pid_t p;

			unkeep();
			put(n);
			twin(un);
			stat(srm, &a);
			fflush(stdout);
			if (!(p = fork())) {
				cut = s;
				step = 0;
				start(n);
				_exit(0);
			}
			waitpid(p, &st, 0);
			end = WEXITSTATUS(st) == 0;
			start(n);
			diatom_save_shutdown();
			if (!is_old(n) || node(0) == node(1) || node(0) == node(2)) there = false;
			if (stat(srm, &b) || b.st_mtime != a.st_mtime) same = false;
		}
		check(same, "and with its own time");
		check(there && end && s > 5, "stopped at each of %d steps of it: the next start has the save", s);
		unkeep();
	}
	/* and a state's, or a clock's */
	{
		static const char now[] = "the state now";
		char one[8] = "";
		FILE *f;

		put(n);
		twin(tmp);
		check(diatom_write_atomic(srm, now, sizeof now) && nth_is_old(1, n) && nth_is_old(2, n) &&
		      access(tmp, F_OK) != 0 && (f = fopen(srm, "rb")) && fread(one, 1, 3, f) == 3 && !fclose(f) && !strcmp(one, "the"),
		      "any file written this way: both halves kept, and the new one in its place");
		unkeep();
	}
	/* one that is not */
	put(n);
	rename(srm, un);
	put(n);
	{ struct timespec t[2] = { { .tv_sec = 1700000000 }, { .tv_sec = 1700000000 } }; utimensat(AT_FDCWD, un, t, 0); }
	start(n);
	diatom_save_shutdown();
	check(beside(".unread") && !kept_there(), "one that is not stays as it is");
	unkeep();
	unlink(srm);
}

/* A newer one beside the save, that can't be hidden */
static void newer_stays(size_t n)
{
	char newer[640];

	snprintf(newer, sizeof newer, "%s/.Game.srm.unread-newer", dir);
	put_tmp(n);
	put(n);
	{ struct timespec t[2] = { { .tv_sec = 1700000000 }, { .tv_sec = 1700000000 } }; utimensat(AT_FDCWD, srm, t, 0); }
	norename = true;
	start(n);
	norename = false;
	check(is_old(n) && access(tmp, F_OK) == 0, "a card that will not hide the newer one: it stays");
	diatom_save_shutdown();
	start(n * 2);
	check(access(tmp, F_OK) != 0 && access(newer, F_OK) == 0, "and one as long as the save, on a core with more: hidden, not removed");
	diatom_save_shutdown();
	unkeep();
	unlink(srm);

	fclose(fopen(srm, "wb"));
	start(n);
	check(diatom_save_failed() != NULL, "a save with nothing in it, and nothing beside it: the player hears of it");
	diatom_save_shutdown();
	unlink(srm);
}

static void fill_of(const char *path, uint8_t v, size_t n, time_t at)
{
	struct timespec t[2] = { { .tv_sec = at }, { .tv_sec = at } };
	FILE *f = fopen(path, "wb");

	while (n--) fputc(v, f);
	fclose(f);
	utimensat(AT_FDCWD, path, t, 0);
}

static bool all_of(const char *path, uint8_t v, size_t n)
{
	FILE *f = fopen(path, "rb");
	size_t i = 0;
	int c;

	while (f && (c = fgetc(f)) == v) i++;
	if (f) fclose(f);
	return f && i == n;
}

/* A game started on what a cut left, and ended with no save made */
static void left_beside_start(size_t n)
{
	char newer[640], own[640], hidden[640];
	struct stat a, b, was;

	snprintf(newer, sizeof newer, "%s/.Game.srm.unread-newer", dir);
	snprintf(own, sizeof own, "%s/.Game.srm.zyperos-kept", dir);
	snprintf(hidden, sizeof hidden, "%s/.1.zyperos-kept", dir);

	put(n);
	fill_of(tmp, 0x71, n / 2, 1700000000);
	start(n);
	diatom_save_shutdown();
	check(is_old(n) && access(tmp, F_OK) && all_of(hidden, 0x71, n / 2) && !diatom_save_failed(),
	      "a part beside the save, and no save made: its bytes hidden, not removed");
	{ char empty[640]; snprintf(empty, sizeof empty, "%s.unread", srm); unkeep(); put(n); fill_of(empty, 0, 0, 1500000000); }
	fill_of(tmp, 0x75, n / 2, 1700000000);
	start(n);
	diatom_save_shutdown();
	check(is_old(n) && access(tmp, F_OK) && all_of(hidden, 0x75, n / 2), "nor with an empty one kept beside them");
	unlink(srm);
	start(n);
	check(ram[0] == 0xff && !diatom_save_failed(), "the save deleted then: the part is no save, and nothing to hear");
	diatom_save_shutdown();
	unkeep();

	put(n);
	fill_of(newer, 0x72, n, 1500000000);
	fill_of(tmp, 0x73, n, 1700000000);
	start(n);
	diatom_save_shutdown();
	check(is_old(n) && access(tmp, F_OK) && all_of(newer, 0x73, n) && all_of(hidden, 0x72, n),
	      "a newer one beside the save, and one from before: both hidden, neither removed");
	unlink(srm);
	start(n);
	check(ram[0] == 0xff && all_of(newer, 0x73, n), "the save deleted then: neither comes back in its place");
	diatom_save_shutdown();
	unkeep();

	/* The save and a hidden one on one data, and the copy that was to part
	 * them cut in its writing */
	put(n);
	link(srm, own);
	fill_of(tmp, 0x74, n / 2, 1700000000);
	stat(srm, &was);
	start(n);
	diatom_save_shutdown();
	check(!stat(srm, &a) && !stat(own, &b) && a.st_ino != b.st_ino && is_old(n) && a.st_mtime == was.st_mtime &&
	      all_of(hidden, 0x74, n / 2), "a save and a hidden one on one data, and a part: data of its own at the start all the same");
	unkeep();
	unlink(srm);
	unlink(tmp);
}

/* A part of a first save, and a battery that comes late: a cut at no step
 * gives the part the save's name */
static void late_part(size_t n)
{
	bool never = true, end = false;
	size_t part = n / 2 + n / 8;
	int s;

	for (s = 0; s < 40 && !end; s++) {
		int st = 0;
		pid_t p;

		unkeep();
		unlink(srm);
		put_tmp(part);
		fflush(stdout);
		if (!(p = fork())) {
			cut = s;
			step = 0;
			start(0);
			ram_n = ram_then = n;
			game_saves(0x38);
			{ int k; for (k = 0; k < LATE_EVERY + 16; k++) diatom_save_tick(); }
			diatom_save_shutdown();
			_exit(0);
		}
		waitpid(p, &st, 0);
		if (is_old(part)) never = false;
		end = WEXITSTATUS(st) == 0;
	}
	check(never && end && s > 3, "a part, and a battery that comes late: the save's name is never on it, at %d steps", s);
	unkeep();
	unlink(srm);
	unlink(tmp);
}

/* A clock written whole whose name was still to come */
static uint8_t clock_ram[8];
static void *clock_data(unsigned id) { return id == RETRO_MEMORY_RTC ? clock_ram : core_data(id); }
static size_t clock_size(unsigned id) { return id == RETRO_MEMORY_RTC ? sizeof clock_ram : core_size(id); }
static void clock_info(struct retro_system_info *i) { memset(i, 0, sizeof *i); i->library_name = "Stand-in"; }
static void clock_named(size_t n)
{
	static diatom_core c;
	char rtc[640], part[660];
	int k;

	c.get_memory_data = clock_data;
	c.get_memory_size = clock_size;
	c.get_system_info = clock_info;
	snprintf(rtc, sizeof rtc, "%s/Game.rtc", dir);
	snprintf(part, sizeof part, "%s.tmp", rtc);
	for (k = 0; k < 2; k++) {
		FILE *f = fopen(part, "wb");

		fwrite("the time", 1, 8, f);
		fclose(f);
		if (k) { f = fopen(rtc, "wb"); fwrite("its time", 1, 8, f); fclose(f); }
		memset(clock_ram, 0, sizeof clock_ram);
		ram_n = ram_then = n;
		diatom_save_find(dir, "/roms/Game.chd");
		diatom_save_init(&c, dir, "/roms/Game.chd");
		check(!memcmp(clock_ram, k ? "its time" : "the time", 8), k ? "one that has a clock keeps it" :
		      "a clock with no name yet, and none under it: the game has it");
		diatom_save_shutdown();
		unlink(rtc);
		unlink(part);
	}
	unlink(srm);
}

static bool beside(const char *end)
{
	char path[640];

	snprintf(path, sizeof path, "%s%s", srm, end);
	return access(path, F_OK) == 0;
}

/* The save is the RAM, whatever of the old end is after it */
static bool has_save(size_t n)
{
	static uint8_t b[BIG + 200];

	return get(b) >= n && !memcmp(b, want, n);
}

static void bad_spot(size_t n, size_t file_n, long at)
{
	put(file_n);
	bad = at;
	start(n);
	check(diatom_save_failed() && !diatom_save_failed(), "a file not read whole: the player hears of it, once");
	diatom_save_shutdown();
	check(!diatom_save_failed(), "and not again as a game that saved nothing ends");
	check(is_old(file_n) && !beside(".unread"),
	      "byte %ld of %zu not read, on a core's %zu: a game that saves nothing leaves the file", at, file_n, n);

	start(n);
	game_saves(0xf1);
	room = 0;
	refused(5);
	check(is_old(file_n) && !beside(".unread"), "nor is it touched by a save the card has no room for");
	room = -1;
	later += 15;
	/* two saves in place: the old file's, and the game's */
	check(play_on() && (usleep(50000), has_save(n)), "a save in play is written");
	bad = -1;
	check(kept(".unread", file_n), "and all of the old file is beside it");
	game_saves(0xf2);
	diatom_save_shutdown();
	check(has_save(n) && kept(".unread", file_n) && !beside(".unread2"), "the next save is an ordinary one");

	put(file_n);
	bad = at;
	start(n);
	game_saves(0xf3);
	diatom_save_shutdown();
	bad = -1;
	check(has_save(n) && kept(".unread", file_n) && kept(".unread2", file_n),
	      "a second time, on the way out: the one kept before stays too");
	unkeep();
}

static void wont_open(size_t n)
{
	put(n);
	shut = true;
	start(n);
	game_saves(0xf5);
	later += 5;
	{ int k; for (k = 0; k < 16; k++) diatom_save_tick(); }
	usleep(50000);
	check(is_old(n) && !beside(".unread"), "a file that won't open: nothing is written over it");
	shut = false;
	later += 15;
	check(play_on() && (usleep(50000), has_save(n)) && kept(".unread", n),
	      "it opens again: the save is written, and all of the old file is beside it");
	diatom_save_shutdown();
	unkeep();
	put(n);
	shut = true;
	start(n);
	game_saves(0xf6);
	diatom_save_shutdown();
	shut = false;
	check(is_old(n) && !beside(".unread"), "nor on the way out");
	unlink(srm);
	start(n);
	game_saves(0xf7);
	diatom_save_shutdown();
	check(has_save(n) && !beside(".unread"), "no file at all is none to keep");
}

/* A folder the card can't look into, and later can */
static void blind_folder(size_t n)
{
	char other[640];
	bool told, kept_it;

	/* Which folder the launcher takes the game's save to be in */
	snprintf(other, sizeof other, "%s/Other.srm", dir);
	unlink(srm);
	unlink(tmp);
	check(!diatom_save_there(srm, other), "no save in a folder the card can look into: not there");
	snprintf(other, sizeof other, "%s/Game.srm/Game.srm", dir);
	put(n);
	check(!diatom_save_there(other, NULL), "nor one in a folder that is a file");
	blind = true;
	check(diatom_save_there(srm, other), "a folder the card can't look into: the save is taken to be there");
	blind = false;

	/* As the game starts */
	blind = true;
	start(n);
	told = diatom_save_failed() != NULL;
	game_saves(0xa1);
	tries(1);
	blind = false;
	check(told && is_old(n) && access(tmp, F_OK), "it can't as the game starts: the player hears of it, and nothing is written");
	tries(1);
	kept_it = kept(".unread", n);
	check(has_save(n) && kept_it, "it can again: the save is written, and all of the old one is beside it");
	diatom_save_shutdown();
	unkeep();

	/* As it saves, and to the end */
	put(n);
	start(n);
	check(!diatom_save_failed(), "a folder that can be looked into: nothing to hear");
	game_saves(0xa2);
	blind = true;
	tries(1);
	check(diatom_save_failed() != NULL, "it can't as the game saves: the player hears of it");
	diatom_save_shutdown();
	blind = false;
	check(is_old(n) && access(tmp, F_OK) && diatom_save_failed(), "nor as it ends: the old one is there, whole, and the player hears of the save");
	put(n);
	start(n);
	game_saves(0xa3);
	blind = true;
	tries(1);
	blind = false;
	diatom_save_shutdown();
	check(is_saved(n, n) && !diatom_save_failed(), "it can again before the end: the save is written");

	/* No save there at all: one that could not be asked for is none to keep */
	unkeep();
	unlink(srm);
	blind = true;
	start(n);
	blind = false;
	game_saves(0xa4);
	diatom_save_shutdown();
	check(has_save(n) && !beside(".unread") && !diatom_save_failed(), "a game with no save, not known as it started: it saves");

	/* The save's name free, and its .tmp all there is of it */
	unlink(srm);
	put_tmp(n);
	blind = true;
	diatom_save_find(dir, "/roms/Game.chd");
	blind = false;
	start(n);
	diatom_save_shutdown();
	check(is_old(n), "a save with its name still to come, not known at first: the game's");
	unlink(srm);
	put_tmp(n);
	blind = true;
	start(n);
	told = diatom_save_failed() != NULL;
	blind = false;
	game_saves(0xa5);
	diatom_save_shutdown();
	kept_it = kept(".unread", n) || kept(".unread2", n);
	check(told && has_save(n) && kept_it, "nor as the game started: told, its save written, and that one beside it");
	unkeep();

	/* Not known as the name is asked for, and known as the game starts: the
	 * core loads the game between the two */
	unlink(srm);
	put_tmp(n);
	blind = true;
	diatom_save_find(dir, "/roms/Game.chd");
	blind = false;
	found_before = true;
	start(n);
	found_before = false;
	check(ram[0] == old_at(0) && is_old(n) && access(tmp, F_OK), "a card that fails once and then answers: the game has the save whose name was still to come");
	game_saves(0xa7);
	diatom_save_shutdown();
	kept_it = kept(".unread", n);
	check(has_save(n) && kept_it, "and saves, that one beside it");
	unkeep();

	/* A battery that comes late, its file not seen as the game started */
	put(n);
	blind = true;
	start(0);
	ram_n = ram_then = n;
	game_saves(0xa6);
	{ int k; for (k = 0; k < LATE_EVERY + 16; k++) diatom_save_tick(); }
	usleep(20000);
	blind = false;
	diatom_save_shutdown();
	kept_it = kept(".unread", n);
	check(has_save(n) && kept_it, "a battery that comes late, over a file it could not see: that file beside the save");
	unkeep();
	unlink(srm);

	/* A save with its name still to come that the card says nothing of till
	 * the game has started: with a battery that comes late, and with one
	 * whose file is the first the card does answer for */
	put_tmp(n);
	blind = true;
	start(0);
	blind = false;
	ram_n = ram_then = n;
	game_saves(0xa8);
	{ int k; for (k = 0; k < LATE_EVERY + 16; k++) diatom_save_tick(); }
	told = diatom_save_failed() != NULL;
	usleep(20000);
	diatom_save_shutdown();
	kept_it = kept(".unread", n);
	check(told && has_save(n) && kept_it, "a battery that comes late, and a save it never saw, its name still to come: told, and that one beside the save");
	unkeep();
	unlink(srm);
	put_tmp(n);
	blind = wakes = true;
	start(n);
	blind = wakes = false;
	told = diatom_save_failed() != NULL;
	game_saves(0xa9);
	diatom_save_shutdown();
	kept_it = kept(".unread", n);
	check(told && has_save(n) && kept_it, "the card answers from the save's opening on: told, and that one beside the save");
	unkeep();
	unlink(srm);
}

/* What a write asked for too early puts on the card */
static void stray_write(size_t n, size_t file_n)
{
	put(file_n);
	start(n);
	pthread_mutex_lock(&g_mx);
	g_pending = true;
	pthread_cond_signal(&g_cv);
	pthread_mutex_unlock(&g_mx);
	{ int was = renames, i; for (i = 0; i < 2000 && __atomic_load_n(&renames, __ATOMIC_SEQ_CST) == was; i++) usleep(1000); }
	check(is_old(file_n), "a write nobody asked for as the game starts, a file of %zu: the file is as it was", file_n);
	diatom_save_shutdown();
	check(is_old(file_n), "and after it");
}

/* The same for a battery the core has only once its game runs (late_look):
 * the writer's copy, before the first look hands it one */
static void stray_late(size_t n)
{
	unlink(srm);
	start(0);
	ram_n = ram_then = n;
	memset(ram, 0x33, n);
	late_look();
	check(g_staging && !memcmp(g_staging, ram, n), "a battery that comes late: the writer's copy is the RAM too");
	diatom_save_shutdown();
}

/* A battery that comes once the game runs, with something under the save's
 * name, or beside it, that the core took no chip from */
static void late_beside(size_t n, size_t file_n)
{
	static uint8_t b[BIG + 200];

	put(file_n);
	start(0);
	ram_n = ram_then = n;
	game_saves(0x34);
	later += 5;
	{ int k; for (k = 0; k < LATE_EVERY + 16; k++) diatom_save_tick(); }
	check(!!diatom_save_failed() == (file_n > 0) && !diatom_save_failed(),
	      file_n ? "a battery that comes late, a file there from before: the player hears of it, once" :
	               "a battery that comes late, an empty file there: nothing to hear");
	diatom_save_shutdown();
	check(is_saved(n, 0) && (file_n ? kept(".unread", file_n) : !beside(".unread")),
	      "a battery that comes late, a file of %zu there from before: saved, %s", file_n,
	      file_n ? "all of the old file beside it" : "nothing to keep of an empty one");
	unkeep();

	unlink(srm);
	put_tmp(n);
	diatom_save_find(dir, "/roms/Game.chd");
	check(is_old(n), "a save with no name yet has it before the core loads the game, which may read it itself");
	unlink(srm);
	put_tmp(n / 2 + n / 8);
	diatom_save_find(dir, "/roms/Game.chd");
	check(access(srm, F_OK) != 0 && access(tmp, F_OK) == 0, "but not a part of one, its length no chip's");
	start(0);
	ram_n = ram_then = n;
	game_saves(0x37);
	{ int k; for (k = 0; k < LATE_EVERY + 16; k++) diatom_save_tick(); }
	check(diatom_save_failed() != NULL, "which the player hears of as the battery comes");
	diatom_save_shutdown();
	check(is_saved(n, 0) && kept(".unread", n / 2 + n / 8), "and it is kept beside the new one");
	unkeep();
	unlink(srm);
	put_tmp(n);
	start(0);
	ram_n = ram_then = n;
	game_saves(0x35);
	{ int k; for (k = 0; k < LATE_EVERY + 16; k++) diatom_save_tick(); }
	diatom_save_shutdown();
	check(is_saved(n, 0) && kept(".unread", n), "and one the core takes no chip from: kept beside the new one too");
	unkeep();

	/* The core's own file, made since the game started */
	unlink(srm);
	start(0);
	put(n);
	ram_n = ram_then = n;
	game_saves(0x36);
	{ int k; for (k = 0; k < LATE_EVERY + 16; k++) diatom_save_tick(); }
	diatom_save_shutdown();
	check(get(b) == n && is_old(n) && !beside(".unread"), "one that came since the game started: left as it is");
	check(diatom_save_failed() == NULL, "said in play, not at the end");
}

/* No memory for the writer's copies, or for the end of a longer file, or no
 * thread: the game is saved as it ends, and the player hears of it */
static void no_writer(size_t n, size_t file_n)
{
	int how, was;

	for (how = 0; how < 2; how++) {
		put(file_n);
		nomem = how == 0;
		nothread = how == 1;
		start(n);
		nomem = nothread = false;
		was = renames;
		check(diatom_save_failed() && !diatom_save_failed(), "no %s, a file of %zu on a core's %zu: said, once",
		      how ? "thread" : "memory", file_n, n);
		tries(2);
		diatom_save_pause();
		diatom_save_shutdown();
		check(renames == was && is_old(file_n), "a game that saves nothing writes nothing");
		nomem = how == 0;
		nothread = how == 1;
		start(n);
		nomem = nothread = false;
		diatom_save_failed();
		game_saves(0xf1);
		tries(1);
		diatom_save_shutdown();
		check(how == 0 && file_n > n ? is_saved(n, 0) && kept(".unread", file_n) : is_saved(n, file_n),
		      "one that saves is written as it ends, and all of the old file is there");
		check(!diatom_save_failed(), "with nothing more to say");
		unkeep();
	}
}

/* A game that changes its battery RAM all the time, as NES games do, on a full
 * card: tried every ten seconds, not every one */
static void busy_full(size_t n)
{
	int was, i;

	put(n);
	start(n);
	game_saves(0x10);
	room = 0;
	refused(5);
	was = fulls;
	for (i = 1; i < 9; i++) {
		int k;

		game_saves((uint8_t)(0x10 + i));
		later += 1;
		for (k = 0; k < 16; k++) diatom_save_tick();
		usleep(2000);
	}
	usleep(20000);
	check(fulls == was, "a full card and a game that writes its RAM all the time: not tried every second");
	later += 3;
	check(refused(0), "but after ten");
	room = -1;
	diatom_save_shutdown();
	check(is_saved(n, n), "and written once there is room");
}

/* MENU a moment after the game saved, and no frame after it: the save is on
 * the card with the menu up. No time goes by here (later). */
static void menu_opens(size_t n, size_t file_n)
{
	int was, i;

	put(file_n);
	start(n);
	was = renames;
	diatom_save_pause();
	usleep(20000);
	check(renames == was && is_old(file_n), "MENU in a game that has not saved: nothing is written");
	game_saves(0xeb);
	diatom_save_pause();
	for (i = 0; i < 2000 && __atomic_load_n(&renames, __ATOMIC_SEQ_CST) == was; i++) usleep(1000);
	check(is_saved(n, file_n), "MENU right after the game saved: written, the menu up");
	usleep(20000);
	game_saves(0xec);
	room = 0;
	was = fulls;
	diatom_save_pause();
	for (i = 0; i < 2000 && __atomic_load_n(&fulls, __ATOMIC_SEQ_CST) == was; i++) usleep(1000);
	usleep(20000);
	room = -1;
	was = renames;
	diatom_save_pause();
	for (i = 0; i < 2000 && __atomic_load_n(&renames, __ATOMIC_SEQ_CST) == was; i++) usleep(1000);
	check(is_saved(n, file_n), "a save a full card refused is tried again at the next MENU, not 10 s later");
	diatom_save_shutdown();
}

static void power_cut(size_t n, size_t file_n, long at)
{
	int olds = 0, news = 0, betweens = 0, s;
	/* what the core gets of it, and how long the new one is */
	size_t got = at >= 0 && (size_t)at < file_n ? (size_t)at : file_n;
	bool whole = true, after = true;

	for (s = 0; s < 40; s++) {
		int st = 0;
		pid_t p;

		put(file_n);
		unlink(tmp);
		unkeep();
		fflush(stdout);
		if (!(p = fork())) {
			cut = s;
			step = 0;
			bad = at;
			start(n);
			game_saves(0xc1);
			diatom_save_shutdown();
			_exit(0);
		}
		waitpid(p, &st, 0);
		memset(ram, 0, sizeof ram);
		{ size_t i; for (i = 0; i < n; i++) ram[i] = i < got ? old_at(i) : 0xff; }
		ram_n = n;
		game_saves(0xc1);
		if (is_old(file_n)) {
			olds++;
			bad = at;
		} else if (is_saved(n, got) && (at < 0 || kept(".unread", file_n))) news++;
		else if (at >= 0 && access(srm, F_OK) != 0 && kept(".unread", file_n)) {
			/* The old one aside, the new one with no name yet: the next
			 * start has it */
			betweens++;
			start(n);
			if (memcmp(ram, want, n) || !is_saved(n, got)) whole = false;
			diatom_save_shutdown();
		} else whole = false;
		/* The next game, on what the cut left there */
		start(n);
		game_saves(0xc2);
		diatom_save_shutdown();
		bad = -1;
		if (!is_saved(n, got) || access(tmp, F_OK) == 0) after = false;
		/* After it, or before it, the new save the cut left no name */
		if (at >= 0 && !kept(".unread", file_n) && !kept(".unread2", file_n)) after = false;
		if (WEXITSTATUS(st) == 0) break;
	}
	check(whole && olds > 3 && news > 0 && (at < 0 || betweens > 0),
	      "stopped at each of %d steps, a file of %zu on a core's %zu%s: whole each time, "
	      "the old one %d times, the new one %d, one beside the other %d", s, file_n, n,
	      at < 0 ? "" : ", a byte of it not read", olds, news, betweens);
	check(after, "and the next game saves over what it left");
}

/* How long saves take, in the log: a game's first in play, then only one that
 * took twice the longest before it, and the one on the way out */
static bool save_takes(int ms, uint8_t v)
{
	__atomic_store_n(&slow, ms, __ATOMIC_SEQ_CST);
	game_saves(v);
	return play_on();
}

/* The line comes after the rename: waited for, and it is the only one since
 * there were `was`, of a save of at least `ms`. A line of an earlier save is
 * there before it, as the writer does one save at a time */
static bool one_line(int was, int ms)
{
	const char *in;
	int i;

	for (i = 0; i < 2000 && __atomic_load_n(&timed, __ATOMIC_SEQ_CST) == was; i++) usleep(1000);
	if (__atomic_load_n(&timed, __ATOMIC_SEQ_CST) != was + 1) return false;
	in = strstr(last_timed, "save: 8192 bytes written in ");
	return in && atof(strstr(in, " in ") + 4) >= ms;
}

static void how_long(size_t n)
{
	int i, k, was;
	bool all = true;

	for (i = 0; i < 2; i++) {
		put(n);
		start(n);
		was = timed;
		check(save_takes(400, 0x31) && one_line(was, 400),
		      "game %d: its first save in play says the bytes and the card's time: %s", i + 1, last_timed);
		check(!strstr(last_timed, "Game"), "and not the game's name");
		was = timed;
		for (k = 0; k < 5; k++) all = save_takes(400, (uint8_t)(0x40 + k)) && all;
		check(save_takes(3000, 0x51) && all && one_line(was, 3000),
		      "five more as long say nothing, and one that took far longer does: %s", last_timed);
		was = timed;
		all = save_takes(400, 0x52);
		game_saves(0x53);
		/* The writer is done with it once it is stopped */
		diatom_save_shutdown();
		check(all && timed == was + 1 && strstr(last_timed, "save: flushed 8192 bytes in "),
		      "a quick one after it does not, and the way out does: %s", last_timed);
	}
	__atomic_store_n(&slow, 0, __ATOMIC_SEQ_CST);
}

int main(void)
{
	setvbuf(stdout, NULL, _IOLBF, 0);
	if (!mkdtemp(dir)) { perror(dir); return 2; }
	snprintf(srm, sizeof srm, "%s/Game.srm", dir);
	snprintf(tmp, sizeof tmp, "%s.tmp", srm);

	printf("a battery save on the card:\n");
	both_ways("no file yet", 0x2000, 0);
	both_ways("a shorter file", 0x2000, 0x800);
	both_ways("a file as long", 0x2000, 0x2000);
	both_ways("a longer one (Sega CD, 72 KB on 8)", 0x2000, 0x12000);
	both_ways("one byte longer", 0x2000, 0x2001);
	both_ways("a Game Boy .sav with its clock at the end", 0x8000, 0x8030);

	/* mGBA: 128 KB asked for at load, 512 bytes once it knows the save */
	unlink(srm);
	put(0x10010);
	start(0x10000);
	ram_then = 0x200;
	game_saves(0xd1);
	check(play_on() && is_saved(0x10000, 0x10010), "a core that says less once its game runs: "
	      "all it gave at the start, then the rest of the file");
	ram_then = 0;
	game_saves(0xd2);
	diatom_save_shutdown();
	check(is_saved(0x10000, 0x10010), "and on the way out, when it says none");

	full_card(0x2000, 0x2000);
	full_card(0x2000, 0x12000);
	room_again(0x2000, 0x2000);
	room_again(0x2000, 0x12000);
	not_written_out(0x2000, 0x2000);
	not_written_out(0x2000, 0x12000);
	{ int k; for (k = 1; k < 3; k++) not_renamed_out(0x2000, k); }
	left_beside(0x2000, 0x2000);
	left_beside(0x2000, 0x12000);
	aside_twin(0x2000);
	newer_stays(0x2000);
	left_beside_start(0x2000);
	late_part(0x200);
	clock_named(0x2000);
	bad_spot(0x2000, 0x12000, 0x9000);
	bad_spot(0x2000, 0x2000, 0x100);
	wont_open(0x2000);
	blind_folder(0x2000);
	stray_write(0x2000, 0x2000);
	stray_write(0x2000, 0x12000);
	stray_late(0x200);
	late_beside(0x200, 0);
	late_beside(0x200, 0x200);
	late_beside(0x200, 0x90);
	late_beside(0x200, 0x2000);
	no_writer(0x2000, 0x2000);
	no_writer(0x2000, 0x12000);
	busy_full(0x2000);
	menu_opens(0x2000, 0x2000);
	menu_opens(0x2000, 0x12000);
	how_long(0x2000);
	power_cut(0x2000, 0x2000, -1);
	power_cut(0x2000, 0x12000, -1);
	power_cut(0x2000, 0x2000, 0x100);
	power_cut(0x2000, 0x12000, 0x9000);
	unkeep();

	unlink(srm);
	unlink(tmp);
	rmdir(dir);
	if (fails) { printf("\n%d battery save check(s) failed\n", fails); return 1; }
	printf("\nok: a save is the core's bytes, and never less of the file than there was\n");
	return 0;
}
