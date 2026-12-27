/* SPDX-License-Identifier: GPL-3.0-only */
/* A game whose emulator stopped, recorded where it stopped (src/gamestall.h),
 * on this computer, against a /proc of its own:
 *
 *   - the signs: a loop that comes round, a thread that uses the CPU or a
 *     card that is read is a game that runs; none of the three for
 *     GAMESTALL_MS is a stop, though the sound's own thread plays on, said
 *     once; a loop that comes round after it said so, with how long it
 *     stood, and a second stop said again, GAMESTALL_MOST at most; what
 *     cannot be read is no sign;
 *   - the CPU time read past a name with spaces and parentheses in it,
 *     utime and stime added, the sound's threads left out;
 *   - on Linux, the same against a real process, stuck with a busy thread
 *     that has the sound's name;
 *   - the record: each thread, its state, where it waits and its kernel
 *     stack, then "w" into sysrq-trigger, the file it went to written out.
 *
 *   build-native/gamestall-check */
#include <fcntl.h>
#ifdef __linux__
#include <pthread.h>
#include <signal.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <time.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/gamestall.h"

static int failures, checks;

#define CHECK(c, ...) do { \
	checks++; \
	if (!(c)) { \
		failures++; \
		fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
		fprintf(stderr, __VA_ARGS__); \
		fputc('\n', stderr); \
	} \
} while (0)

static char root[256];

static void put(const char *rel, const char *text)
{
	char path[512];
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", root, rel);
	f = fopen(path, "w");
	if (!f) return;
	fputs(text, f);
	fclose(f);
}

static void dir(const char *rel)
{
	char path[512];

	snprintf(path, sizeof path, "%s/%s", root, rel);
	mkdir(path, 0755);
}

/* A thread's stat: its name, its state and its CPU time where the kernel
 * puts them (fields 2, 3, 14 and 15) */
static void task(int pid, int tid, const char *comm, char state, unsigned ut, unsigned st,
                 const char *wchan, const char *stack)
{
	char rel[128], text[512];

	snprintf(rel, sizeof rel, "%d/task/%d", pid, tid);
	dir(rel);
	snprintf(text, sizeof text, "%d (%s) %c 1 1 1 0 -1 4194560 100 0 0 0 %u %u 0 0 20 0 3 0\n", tid, comm, state,
	         ut, st);
	snprintf(rel, sizeof rel, "%d/task/%d/stat", pid, tid);
	put(rel, text);
	snprintf(rel, sizeof rel, "%d/task/%d/comm", pid, tid);
	snprintf(text, sizeof text, "%s\n", comm);
	put(rel, text);
	snprintf(rel, sizeof rel, "%d/task/%d/wchan", pid, tid);
	put(rel, wchan);
	snprintf(rel, sizeof rel, "%d/task/%d/stack", pid, tid);
	put(rel, stack);
}

/* A Diatom of its own under `root`: pid 77, its main thread, SDL's sound
 * thread, Bluetooth's, and one of a core's; its CPU time in the clock's
 * hundredths, what it read of the card, and the turns of its loop */
typedef struct {
	unsigned main, sound, bt, core, read, turns;
	bool     no_io, no_turns;
} life;

static void live(const life *l)
{
	char text[512], path[512];
	unsigned word[2] = { 77, l->turns };
	FILE *f;

	dir("77");
	dir("77/task");
	task(77, 77, "diatom", 'D', l->main, 0, "pvr_fence_wait", "");
	task(77, 78, "SDLAudioP2", 'S', l->sound, 0, "0", "");
	task(77, 79, "pcm-io", 'S', l->bt, 0, "0", "");
	task(77, 80, "core (gpu)", 'S', 0, l->core, "0", "");
	snprintf(text, sizeof text, "77 (diatom) S 1 77 77 0 -1 4194560 2000 0 0 0 %u %u 0 0 20 0 4 0 100\n",
	         l->main + l->sound + l->bt, l->core);
	put("77/stat", text);
	snprintf(text, sizeof text, "rchar: %u\nwchar: %u\nsyscr: 1\nsyscw: 1\nread_bytes: %u\nwrite_bytes: 0\n"
	         "cancelled_write_bytes: 0\n", 5000 + l->bt, l->bt * 3, l->read);
	if (!l->no_io) put("77/io", text);
	snprintf(path, sizeof path, "%s/turns", root);
	if (l->no_turns || !(f = fopen(path, "wb"))) return;
	fwrite(word, sizeof word, 1, f);
	fclose(f);
}

/* `secs` looks a second apart from *now on, each after what `one` adds in
 * a second; how often it said stuck and went on, and when first */
typedef struct { int stuck, on; unsigned first; } heard;

static heard looks(gamestall *g, life *l, life one, unsigned *now, unsigned secs)
{
	heard h = { 0, 0, 0 };
	char turns[512];
	unsigned i;

	snprintf(turns, sizeof turns, "%s/turns", root);
	for (i = 0; i < secs; i++) {
		gamestall_word w;

		l->main += one.main;
		l->sound += one.sound;
		l->bt += one.bt;
		l->core += one.core;
		l->read += one.read;
		l->turns += one.turns;
		live(l);
		*now += 1000;
		w = gamestall_look(g, root, turns, 77, *now);
		if (w == GAMESTALL_STUCK && !h.stuck++) h.first = i + 1;
		if (w == GAMESTALL_WENT_ON) h.on++;
	}
	return h;
}

static const life PLAYS  = { .main = 40, .sound = 2, .turns = 60 };
static const life SOUND  = { .sound = 2 };                /* stuck, its sound thread lives */

static void the_signs(void)
{
	gamestall g;
	life l = { 0 };
	unsigned now = 0;
	heard h;

	/* Stuck, and the sound thread lives on: the Brick's looping sound */
	gamestall_begin(&g);
	h = looks(&g, &l, PLAYS, &now, 30);
	CHECK(!h.stuck && !h.on, "a game that plays: nothing said");
	h = looks(&g, &l, SOUND, &now, 12);
	CHECK(h.stuck == 1 && h.first >= 10 && h.first <= 12,
	      "stuck with a sound thread that lives: said once, after 10 s (said %d, at %u)", h.stuck, h.first);
	h = looks(&g, &l, SOUND, &now, 300);
	CHECK(!h.stuck && !h.on, "...and not again while it stays so");

	/* The same over Bluetooth, whose thread writes to a pipe too */
	l = (life){ 0 };
	gamestall_begin(&g);
	looks(&g, &l, PLAYS, &now, 5);
	h = looks(&g, &l, (life){ .sound = 2, .bt = 4 }, &now, 12);
	CHECK(h.stuck == 1, "stuck with its sound going to Bluetooth: said (%d)", h.stuck);

	/* A driver's wait that wakes now and then to look again */
	l = (life){ 0 };
	gamestall_begin(&g);
	looks(&g, &l, PLAYS, &now, 5);
	h.stuck = 0;
	for (int i = 0; i < 4; i++) h.stuck += looks(&g, &l, (life){ .sound = 2 }, &now, 3).stuck + (l.main++, 0);
	CHECK(h.stuck == 1, "stuck in a wait that wakes now and then, a hundredth of a second in 3 s: said (%d)", h.stuck);

	/* A false alarm: said, and then the loop comes round */
	l = (life){ 0 };
	gamestall_begin(&g);
	looks(&g, &l, PLAYS, &now, 5);
	looks(&g, &l, SOUND, &now, 25);
	h = looks(&g, &l, PLAYS, &now, 5);
	CHECK(h.on == 1 && !h.stuck, "it goes on after all: said once (%d)", h.on);
	CHECK(g.stood >= 25000 && g.stood <= 26000, "...with how long it stood, %u ms", g.stood);
	h = looks(&g, &l, SOUND, &now, 12);
	CHECK(h.stuck == 1, "and stuck again after that: said again (%d)", h.stuck);
	for (int i = h.stuck = 0; i < 9; i++) {
		h.stuck += looks(&g, &l, PLAYS, &now, 2).stuck;
		h.stuck += looks(&g, &l, SOUND, &now, 12).stuck;
	}
	CHECK(h.stuck == GAMESTALL_MOST - 2, "%d records a game at most, got %d", GAMESTALL_MOST, h.stuck + 2);

	/* What must never count */
	l = (life){ 0 };
	gamestall_begin(&g);
	looks(&g, &l, PLAYS, &now, 5);
	h = looks(&g, &l, (life){ .sound = 2, .read = 4096 }, &now, 40);
	CHECK(!h.stuck && !h.on, "a slow load inside a frame, the card read all along: not said");
	h = looks(&g, &l, (life){ .main = 95, .sound = 2 }, &now, 90);
	CHECK(!h.stuck, "shaders built for 90 s by the main thread: not said");
	h = looks(&g, &l, (life){ .core = 95, .sound = 2 }, &now, 90);
	CHECK(!h.stuck, "...or by a thread of the core's while it waits: not said");
	h = looks(&g, &l, (life){ .turns = 30 }, &now, 90);
	CHECK(!h.stuck && !h.on, "a loop that comes round with next to no CPU time (a still picture): not said");

	/* The count another Diatom left, one that crashed: not this one's */
	put("turns", "");
	{
		char path[512];
		unsigned word[2] = { 76, 5 }, n = 9;
		FILE *f;

		snprintf(path, sizeof path, "%s/turns", root);
		if ((f = fopen(path, "wb"))) {
			fwrite(word, sizeof word, 1, f);
			fclose(f);
		}
		CHECK(!gamestall_turns(path, 77, &n) && n == 9, "the count of another process: not read");
		CHECK(gamestall_turns(path, 76, &n) && n == 5, "...and its own is");
	}

	/* What cannot be told is no sign: no counter, no count of the reads */
	l = (life){ .no_turns = true };
	put("turns", "");
	gamestall_begin(&g);
	h = looks(&g, &l, (life){ .main = 40, .sound = 2 }, &now, 20);
	CHECK(!h.stuck, "no counter: CPU time is a game that runs");
	h = looks(&g, &l, SOUND, &now, 12);
	CHECK(h.stuck == 1, "...and none but the sound's is a stop (%d)", h.stuck);
	h = looks(&g, &l, (life){ .main = 40, .sound = 2 }, &now, 2);
	CHECK(h.on == 1, "...and CPU time again is one that went on (%d)", h.on);
}

#ifdef __linux__
/* A real process as the kernel shows it: its main thread waits for good, and
 * a thread with the name SDL gives its sound's goes on using the CPU */
static void *sound_thread(void *busy)
{
	prctl(PR_SET_NAME, "SDLAudioP2", 0, 0, 0);
	while (*(volatile int *)busy) { }
	return NULL;
}

static void nap(unsigned ms)
{
	struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000L };

	nanosleep(&t, NULL);
}

static void a_real_one(void)
{
	static int busy = 1;
	gamestall g;
	char turns[512];
	unsigned long long before = 0, after = 0, bytes = 0;
	unsigned now = 1000, i, at = 0;
	int stuck = 0;
	pid_t pid = fork();

	if (!pid) {
		pthread_t t;

		if (pthread_create(&t, NULL, sound_thread, &busy)) _exit(1);
		for (;;) pause();
	}
	CHECK(pid > 0, "a process of its own");
	if (pid <= 0) return;
	snprintf(turns, sizeof turns, "%s/turns", root);
	{
		unsigned word[2] = { (unsigned)pid, 77 };
		FILE *f = fopen(turns, "wb");

		if (f) {
			fwrite(word, sizeof word, 1, f);
			fclose(f);
		}
	}
	nap(200);
	CHECK(gamestall_work("/proc", pid, &before, &bytes), "its threads read");
	gamestall_begin(&g);
	/* The looks' clock is this check's, the CPU time the kernel's: the
	 * sound thread uses about 5 hundredths between two of them */
	for (i = 0; i < 14; i++, now += 1000) {
		if (gamestall_look(&g, "/proc", turns, pid, now) == GAMESTALL_STUCK && !stuck++) at = i;
		nap(50);
	}
	CHECK(stuck == 1 && at >= 10 && at <= 12, "a real process, stuck, its sound thread busy: said (%d, at %u)", stuck, at);
	CHECK(gamestall_work("/proc", pid, &after, &bytes) && after - before <= GAMESTALL_IDLE,
	      "...its CPU time without the sound's: %llu", after - before);
	kill(pid, SIGKILL);
	waitpid(pid, NULL, 0);
}
#endif

int main(void)
{
	unsigned long long ticks = 0, bytes = 0;
	int fd;
	char log[512], text[8192];
	FILE *f;
	size_t n;

	/* /proc of its own */
	snprintf(root, sizeof root, "/tmp/zyperos-gamestall-check-XXXXXX");
	if (!mkdtemp(root)) return 2;
	dir("42");
	dir("42/task");
	task(42, 43, "gpu (a) x", 'S', 1234, 567, "0", "");
	CHECK(gamestall_work(root, 42, &ticks, &bytes) && ticks == 1801 && !bytes,
	      "utime and stime past the name, and no count of the reads, got %llu", ticks);
	task(42, 45, "SDLAudioP2", 'S', 900, 100, "0", "");
	CHECK(gamestall_work(root, 42, &ticks, &bytes) && ticks == 1801, "the sound's thread left out, got %llu", ticks);
	put("42/io", "rchar: 9\nwchar: 8\nsyscr: 7\nsyscw: 6\nread_bytes: 4096\nwrite_bytes: 512\ncancelled_write_bytes: 3\n");
	CHECK(gamestall_work(root, 42, &ticks, &bytes) && bytes == 4608, "read from the card and written to it, got %llu", bytes);
	CHECK(!gamestall_work(root, 43, &ticks, &bytes), "no such process: not read");
	CHECK(!gamestall_work(root, 0, &ticks, &bytes), "no pid: not read");

	task(42, 42, "diatom", 'D', 1000, 200, "pvr_fence_wait",
	     "[<0>] __switch_to+0x9c/0xd8\n[<0>] pvr_fence_wait+0x80/0x110 [pvrsrvkm]\n");
	task(42, 44, "audio", 'S', 50, 10, "0", "[<0>] snd_pcm_lib_write1+0x2f0/0x3a8\n");
	put("sysrq-trigger", "");
	snprintf(log, sizeof log, "%s/zyperos.log", root);
	fd = open(log, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	gamestall_record(root, 42, fd);
	close(fd);
	f = fopen(log, "r");
	n = f ? fread(text, 1, sizeof text - 1, f) : 0;
	if (f) fclose(f);
	text[n] = '\0';
	CHECK(strstr(text, "game: Diatom (pid 42) stands still while its game runs: for 10 s"),
	      "the record says what it is: %s", text);
	CHECK(strstr(text, "thread 42 (diatom), state D, waiting in pvr_fence_wait"),
	      "the main thread, its state and where it waits");
	CHECK(strstr(text, "game:     [<0>] pvr_fence_wait+0x80/0x110 [pvrsrvkm]"), "its kernel stack, line by line");
	CHECK(strstr(text, "thread 44 (audio), state S, waiting in -"), "a thread with no wchan: a dash");
	CHECK(strstr(text, "snd_pcm_lib_write1"), "every thread's stack");
	snprintf(log, sizeof log, "%s/sysrq-trigger", root);
	f = fopen(log, "r");
	n = f ? fread(text, 1, sizeof text - 1, f) : 0;
	if (f) fclose(f);
	text[n] = '\0';
	CHECK(!strcmp(text, "w"), "sysrq w for the kernel's blocked tasks, got \"%s\"", text);

	the_signs();
#ifdef __linux__
	a_real_one();
#else
	printf("  skipped: a real process as the kernel shows it, its /proc is Linux's\n");
#endif

	{
		char cmd[300];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", root);
		if (system(cmd)) { }
	}
	if (failures) {
		fprintf(stderr, "gamestall-check: %d of %d failed\n", failures, checks);
		return 1;
	}
	printf("gamestall-check: %d checks passed\n", checks);
	return 0;
}
