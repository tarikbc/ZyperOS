/* SPDX-License-Identifier: GPL-3.0-only */
/* What a script's run leaves when it cannot end as it should, for
 * tools/board-test-run-check.py: the sweep of a killed run's programs
 * (boardtest/jail.c) at the moments that a whole run meets once in a hundred,
 * and the journal (boardtest/journal.c) on a card that does not flush.
 *
 *   again N, loop N        N sweeps, each with a program that starts itself
 *                          again without end, or a shell that starts sleep
 *   thread, born, reused   one sweep; each is said where it is made
 *   journal DIR            a folder of the card whose flush fails
 *
 * A line for each thing held, "ok WHAT" or "FAIL WHAT". */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../boardtest/boardtest.h"

static int fails;

static void held(bool good, const char *what, const char *why)
{
	printf("%s %s%s%s\n", good ? "ok" : "FAIL", what, good || !*why ? "" : ": ", good ? "" : why);
	fails += !good;
}

void bt_log(bt_run *r, const char *text)
{
	(void)r;
	(void)!write(2, text, strlen(text));
}

void bt_path(const bt_run *r, const char *name, char out[BT_PATH_MAX])
{
	snprintf(out, BT_PATH_MAX, "%s/%s", r->dir, name);
}

/* ---- the journal ---- */

static int folder_flush;                       /* which one fails; 0: none */

static int some_fsync(int fd)
{
	struct stat st;

	if (!fstat(fd, &st) && S_ISDIR(st.st_mode) && folder_flush && !--folder_flush) {
		errno = EIO;
		return -1;
	}
	return fsync(fd);
}

#define fsync some_fsync
#include "../boardtest/journal.c"
#undef fsync

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (!f || fputs(text, f) < 0 || fclose(f)) abort();
}

static const char *get(const char *path)
{
	static char text[4096];
	FILE *f = fopen(path, "r");

	if (!f) return "none";
	text[fread(text, 1, sizeof text - 1, f)] = 0;
	fclose(f);
	for (char *p = text; (p = strchr(p, '\n')); p++) *p = ' ';
	return text;
}

static void journal(const char *dir)
{
	static bt_run r;
	static zt_header h = { .item = 220, .id = "new", .name = "New" };
	char state[300], path[400], tmp[400], tests[400];
	bt_opts o = { .file = "/a.zytest", .state = state };

	snprintf(state, sizeof state, "%s/state", dir);
	snprintf(tests, sizeof tests, "%s/tests", state);
	snprintf(path, sizeof path, "%s/tests/running", state);
	snprintf(tmp, sizeof tmp, "%s/tests/running.new", state);
	snprintf(r.dir, sizeof r.dir, "%s", dir);
	r.o = &o;
	r.h = &h;
	if (mkdir(state, 0700) || mkdir(tests, 0700)) abort();
	bt_path(&r, "answers", tmp);
	put(tmp, "");
	snprintf(tmp, sizeof tmp, "%s/tests/running.new", state);

	put(path, "earlier\n");
	folder_flush = 1;
	held(!journal_write(&r), "a card that does not flush takes no journal", "");
	held(!strcmp(get(path), "earlier "), "the earlier one is as it was", get(path));
	held(access(tmp, F_OK), "and nothing is beside it", "");
	put(path, "earlier\n");
	folder_flush = 2;
	held(!journal_write(&r), "nor one that stops to flush once it is there", "");
	held(!strstr(get(path), "id new"), "and the refused test's is not left", get(path));
	folder_flush = 0;
	held(journal_write(&r) && strstr(get(path), "id new"), "a good card takes it", get(path));
	r.step = r.total = 1;
	folder_flush = 1;
	held(!journal_write(&r) && strstr(get(path), "id new"), "a flush that fails later leaves the running test's", get(path));
}

#ifdef __linux__
#include <pthread.h>
#include <sys/ptrace.h>

static char mark[64];
static bool reuse, birth;
static pid_t made, session;

static struct dirent *some_readdir(DIR *d);
static long some_ptrace(int what, pid_t pid, void *data);

#define readdir some_readdir
#define ptrace(what, pid, a, b) some_ptrace(what, pid, b)
#include "../boardtest/jail.c"
#undef readdir
#undef ptrace

static void *asleep(void *arg)
{
	for (;;) pause();
	return arg;
}

static void to_quiet(int sig)
{
	char *argv[] = { "left", "quiet", NULL }, *env[] = { NULL };

	(void)sig;
	execve("/proc/self/exe", argv, env);
	_exit(1);
}

/* One word of a process's /proc file is there */
static bool in_file(pid_t pid, const char *name, const char *word)
{
	char path[64], text[4096];
	ssize_t n;
	int fd;

	snprintf(path, sizeof path, "/proc/%d/%s", (int)pid, name);
	fd = open(path, O_RDONLY);
	if (fd < 0) return false;
	n = read(fd, text, sizeof text);
	close(fd);
	return n > 0 && memmem(text, (size_t)n, word, strlen(word));
}

/* A program as a killed run leaves it: nobody's child here, in a session of
 * its own, with the mark; it has started when this returns */
static void leave(const char *const *argv)
{
	char *env[] = { mark, "PATH=/usr/bin:/bin", NULL };
	int p[2];
	pid_t pid;

	if (pipe(p)) abort();
	pid = fork();
	if (!pid) {
		setsid();
		pid = fork();
		if (pid) {
			(void)!write(p[1], &pid, sizeof pid);
			_exit(0);
		}
		close(p[0]);
		close(p[1]);
		execve(argv[0], (char *const *)argv, env);
		_exit(1);
	}
	session = pid;
	if (read(p[0], &made, sizeof made) != sizeof made || waitpid(pid, NULL, 0) != pid) abort();
	close(p[0]);
	close(p[1]);
	/* Its first thread may have ended by now, and has none then */
	while (!in_file(made, "environ", mark) && !in_file(made, "status", "State:\tZ")) usleep(100);
}

/* Kills what is left of the session; how many there were. One that is ending
 * (PF_EXITING, linux/sched.h) runs nothing of its own any more, but is no
 * zombie yet for a moment; its other threads, if it has some, may run still */
static int still_there(void)
{
	DIR *d = opendir("/proc");
	struct dirent *e;
	int n = 0;

	while ((e = readdir(d))) {
		char path[300], text[1024], *p;
		int sid = 0, threads = 0;
		unsigned flags = 0;
		FILE *f;

		if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
		snprintf(path, sizeof path, "/proc/%s/stat", e->d_name);
		if (!(f = fopen(path, "r"))) continue;
		text[fread(text, 1, sizeof text - 1, f)] = 0;
		fclose(f);
		p = strrchr(text, ')');
		if (!p || sscanf(p + 1, " %*c %*d %*d %d %*d %*d %u %*u %*u %*u %*u %*u %*u %*d %*d %*d %*d %d", &sid, &flags,
		                 &threads) != 3 || sid != session)
			continue;
		if (flags & 4 && threads < 2) continue;
		n++;
		kill(atoi(e->d_name), SIGKILL);
	}
	closedir(d);
	return n;
}

static const char *const again[] = { "/proc/self/exe", "again", NULL };
static const char *const sleeper[] = { "/bin/sleep", "1000", NULL };

/* One born from a leftover when the pass has gone by its number: here, as
 * the pass finds no more names */
static struct dirent *some_readdir(DIR *d)
{
	struct dirent *e = readdir(d);

	if (!e && birth) {
		birth = false;
		leave(sleeper);
	}
	return e;
}

/* A number that is another program's by the time it is traced: the same
 * process, which has become a program without the mark */
static long some_ptrace(int what, pid_t pid, void *data)
{
	if (what == PTRACE_SEIZE && reuse) {
		reuse = false;
		kill(pid, SIGUSR1);
		while (!in_file(pid, "cmdline", "quiet")) usleep(100);
	}
	return ptrace(what, pid, NULL, data);
}

/* dead: once its first thread has ended */
static void sweeps(const char *what, const char *const *argv, int n, bool dead)
{
	int i, left = 0, refused = 0;
	char err[BT_ERROR_MAX + 1] = "", why[300];

	for (i = 0; i < n; i++) {
		leave(argv);
		while (dead && !in_file(made, "status", "State:\tZ")) usleep(100);
		if (!jail_sweep(mark, err, sizeof err)) refused++;
		if (still_there()) left++;
	}
	snprintf(why, sizeof why, "%d of %d sweeps left one, %d said they could not: %s", left, n, refused, err);
	held(!left && !refused, what, why);
}

static int linux_main(int argc, char **argv)
{
	static const char *const loop[] = { "/bin/sh", "-c", "while :; do /bin/sleep 0.0005; done", NULL };
	static const char *const threads[] = { "/proc/self/exe", "threads", NULL };
	static const char *const turn[] = { "/proc/self/exe", "turn", NULL };
	const char *kind = argv[1];
	char err[BT_ERROR_MAX + 1] = "";
	int n = argc > 2 ? atoi(argv[2]) : 1;

	/* What the leftovers themselves are */
	if (!strcmp(kind, "again") && argc == 2) {
		execve("/proc/self/exe", argv, environ);
		return 1;
	}
	if (!strcmp(kind, "quiet")) asleep(NULL);
	if (!strcmp(kind, "turn")) {
		signal(SIGUSR1, to_quiet);
		asleep(NULL);
	}
	if (!strcmp(kind, "threads")) {
		pthread_t t;

		if (pthread_create(&t, NULL, asleep, NULL)) return 1;
		pthread_exit(NULL);
	}

	snprintf(mark, sizeof mark, "ZT_SOCK=/none/%d/sock", (int)getpid());
	if (!strcmp(kind, "again")) {
		sweeps("a program that starts itself again without end", again, n, false);
	} else if (!strcmp(kind, "loop")) {
		sweeps("a shell that starts a program without end", loop, n, false);
	} else if (!strcmp(kind, "thread")) {
		sweeps("a program whose first thread has ended", threads, n, true);
	} else if (!strcmp(kind, "born")) {
		birth = true;
		held(jail_sweep(mark, err, sizeof err) && !birth && !still_there(), "one born behind the pass", err);
	} else if (!strcmp(kind, "reused")) {
		leave(turn);
		/* Until it waits for the signal */
		while (!in_file(made, "status", "SigCgt:\t0000000000000200")) usleep(100);
		reuse = true;
		held(jail_sweep(mark, err, sizeof err) && !reuse, "a number that is another program's when it is traced", err);
		held(in_file(made, "status", "TracerPid:\t0\n"), "that program is not traced any more", "");
		/* It has started, so it sleeps in the end if it was let go; when it
		 * was killed or is stopped, the check's own limit ends this */
		while (!in_file(made, "status", "State:\tS") && in_file(made, "cmdline", "quiet")) usleep(100);
		held(in_file(made, "cmdline", "quiet"), "and goes on", "");
		still_there();
	} else {
		return 2;
	}
	return fails ? 1 : 0;
}
#endif

int main(int argc, char **argv)
{
	if (argc < 2) return 2;
	setvbuf(stdout, NULL, _IOLBF, 0);
	if (!strcmp(argv[1], "journal") && argc == 3) {
		journal(argv[2]);
		return fails ? 1 : 0;
	}
#ifdef __linux__
	return linux_main(argc, argv);
#else
	return 2;
#endif
}
