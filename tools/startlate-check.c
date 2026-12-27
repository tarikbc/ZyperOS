/* SPDX-License-Identifier: GPL-3.0-only
 * What the start's first program does with the word of a start whose home
 * comes late or never (plastron's package/zystart: word_back, word_late,
 * word_watch, launcher_rest, as they are), with a launcher that is only a
 * child with a list of what it does. tools/zystart-check.sh cuts them out.
 * The stand-in waits for the word to be taken, never for a time of its own
 * alone: a slow machine makes each start longer, not another one. */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "startword.h"

#define HOLD_MS 3000
#define PLAIN 2
#define IMAGE 79
static int is_way(int w) { (void)w; return 0; }
static int there(const char *f) { return access(f, F_OK) == 0; }
/* Two looks that a real start only seldom gets wrong, made certain: blind, the
 * main thread does not see the home before it has seen the launcher's end;
 * held, the watch does not see it before launcher_rest is over */
static pthread_t main_one;
static pid_t the_launcher;
static int blind, held;
static int home_shown(void)
{
	if (!there("early.shown")) return 0;
	if (pthread_equal(pthread_self(), main_one)) return !blind || kill(the_launcher, 0);
	return !__atomic_load_n(&held, __ATOMIC_ACQUIRE);
}
static int room_open(int how) { return open("room", how & ~O_DSYNC); }
static void seed_new(void) { }
static void pages_learn(void) { if (!home_shown()) close(open("early-pages", O_CREAT | O_WRONLY, 0600)); }
static void shaders_keep(void) { }
static void say(const char *f, ...)
{
	va_list a;
	FILE *o = fopen("said", "a");

	va_start(a, f);
	if (o) vfprintf(o, f, a), fputc('\n', o), fclose(o);
	va_end(a);
}
#include "rest.part.h"

static struct word word(void)
{
	struct word w = { 0 };
	int fd = open("room", O_RDONLY);

	if (fd < 0 || pread(fd, &w, sizeof w, (off_t)WORD_AT) != (ssize_t)sizeof w) _exit(2);
	close(fd);
	return w;
}

static void word_put(struct word w)
{
	int fd = open("room", O_RDWR);

	w.sum = word_sum(&w);
	if (fd < 0 || pwrite(fd, &w, sizeof w, (off_t)WORD_AT) != (ssize_t)sizeof w) _exit(2);
	close(fd);
}

static void make(const char *f) { close(open(f, O_CREAT | O_WRONLY, 0600)); }

/* T: wait until the word is taken; C: until the late home is noted, for some
 * seconds at most, which is a red one;
 * a digit: so many times 0.3 s; h: the home; g: into a game, as start_early_mark
 * does it; o: a power-off is asked for; u: USB Drive is; p: this launcher
 * proves the start. For start(): B in front, blind; W, held */
static void launcher(const char *does)
{
	for (; *does; does++) {
		if (*does == 'u') make("zyperos_usbdrive");
		if (*does == 'T') for (int i = 0; i < 6000 && word().good; i++) usleep(5000);
		if (*does == 'C') for (int i = 0; i < 600 && !(word().late & WORD_CAME); i++) usleep(5000);
		if (*does >= '1' && *does <= '9') usleep((unsigned)(*does - '0') * 300000);
		if (*does == 'g') make("early.game");
		if (strchr("gh", *does)) make("early.shown");
		if (*does == 'o') make("zyperos_poweroff");
		if (*does == 'p') {
			struct word was = word(), now;

			if (word_give(&was, IMAGE, 2, 0, 1, &now)) word_put(now);
		}
	}
	_exit(0);
}

/* The word after this start, and what the next one's launcher makes of it */
static const char *start(const char *does)
{
	static char s[80];
	struct word w = { WORD_MAGIC, 0, IMAGE, 2, 1, 0, 0 }, n;
	pthread_t t;
	pid_t l;
	size_t k;

	make("room");
	if (truncate("room", (off_t)WORD_AT + 4096)) _exit(2);
	word_put(w);
	main_one = pthread_self();
	if ((blind = *does == 'B') || (held = *does == 'W')) does++;
	if (!(l = fork())) launcher(does);
	the_launcher = l;
	if (pthread_create(&t, NULL, word_watch, NULL)) _exit(2);
	launcher_rest(l);
	/* The watch ends at a home; its last word is part of this start */
	__atomic_store_n(&held, 0, __ATOMIC_RELEASE);
	if (there("early.shown")) pthread_join(t, NULL);
	w = word();
	k = (size_t)snprintf(s, sizeof s, "%s %u/%u%s", w.good ? "good" : "taken", w.fails, w.late & ~WORD_CAME, w.late & WORD_CAME ? " came" : "");
	if (word_give(&w, IMAGE, 2, 0, 0, &n)) w = n;
	snprintf(s + k, sizeof s - k, ", then %s %u/%u%s", w.good ? "fast" : "plain", w.fails, w.late, there("early-pages") ? ", pages before the home" : "");
	return s;
}

int main(int argc, char **argv)
{
	/* failed / late. The first program waits 2.5 s, and asked for the
	 * home until 3 s: 1 behind T is the home before that, 5 after it */
	static const struct { const char *what, *does, *want; } row[] = {
		{ "in time, then the launcher falls", "1h1", "good 0/0, then fast 0/0" },
		{ "in time, a game, then the launcher falls", "1g1", "taken 1/0, then fast 1/0" },
		{ "never, and the launcher falls early", "1", "taken 1/0, then fast 1/0" },
		{ "never, and the launcher falls late", "T5", "taken 1/0, then fast 1/0" },
		{ "a little late, then the launcher falls", "T1hC2", "taken 1/0, then fast 1/0" },
		{ "late, then the launcher falls", "T5hC2", "taken 1/0, then fast 1/0" },
		{ "late, and the launcher falls at once", "T5h", "taken 1/0, then fast 1/0" },
		{ "late, and the watch looks after the end", "WT5h", "taken 1/0, then fast 1/0" },
		{ "late, seen only after the end", "BT5hC", "taken 1/0, then fast 1/0" },
		{ "in time, a game, seen only after the end", "B1g", "taken 1/0, then fast 1/0" },
		{ "late, then USB Drive is asked for", "T5hC1u", "taken 1/0 came, then fast 0/1" },
		{ "late, a game, then the launcher falls", "T5gC2", "taken 1/0, then fast 1/0" },
		{ "late, and it stays", "T5hC2o", "taken 1/0 came, then fast 0/1" },
		{ "late, a game, and it stays", "T5gC2o", "taken 1/0 came, then fast 0/1" },
		{ "late, proved, then a power-off", "T5hC1po", "good 0/1, then fast 0/1" },
		{ "late, proved, then the launcher falls", "T5hC1p1", "taken 1/1, then fast 1/1" },
	};
	enum { N = sizeof row / sizeof *row };
	pid_t c[N];
	int red = 0;

	if (argc < 2 || chdir(argv[1])) return 2;
	for (int i = 0; i < N; i++) {
		char d[16];

		if ((c[i] = fork())) continue;
		snprintf(d, sizeof d, "%d", i);
		if (mkdir(d, 0700) || chdir(d)) _exit(2);
		const char *got = start(row[i].does);

		if (!strcmp(got, row[i].want)) _exit(0);
		printf("RED %s: \"%s\", not \"%s\"\n", row[i].what, got, row[i].want);
		fflush(stdout);
		_exit(1);
	}
	for (int i = 0; i < N; i++) {
		int st = 1;

		waitpid(c[i], &st, 0);
		red += st != 0;
	}
	printf("startlate: %d asked, %d red\n", N, red);
	return red != 0;
}
