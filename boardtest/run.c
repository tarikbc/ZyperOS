/* SPDX-License-Identifier: GPL-3.0-only */
/* One run of a signed test. The file is read once into memory and checked
 * there; the script is written from those bytes to the run's folder in RAM
 * and run as root, `script test` and then, however that ended, `script undo`.
 *
 * Everything the run waits for comes to one poll(2): the script's end and
 * the signals (a pipe their handler writes to), its output, its commands
 * (ask.c), the launcher's lines, the deadline and, while an LED is held on,
 * its next write (lines.c). The lines are let go after the undo.
 *
 * Each part starts with the cards read-only, and what it left is ended before
 * the run goes on (jail.c). A run that is killed outright ends nothing: its
 * script's shell is killed with it, no undo runs, and its journal says so on
 * the card (journal.c). The next run ends and lets go what is left of it. */
#include <errno.h>
#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif

#include "boardtest.h"

#define LOG_MAX   (64u << 10)
#define PIPE_MAX  (64u << 10)        /* what a pipe holds */

/* ---- small things ---- */

bool bt_write(int fd, const void *data, size_t n)
{
	const char *p = data;

	while (n) {
		ssize_t w = write(fd, p, n);

		if (w < 0 && errno == EINTR) continue;
		if (w < 0) return false;
		p += w;
		n -= (size_t)w;
	}
	return true;
}

void bt_path(const bt_run *r, const char *name, char out[BT_PATH_MAX])
{
	snprintf(out, BT_PATH_MAX, "%s/%s", r->dir, name);
}

static long long now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

/* A new file of the run's folder, which was emptied of the last run's */
static bool new_file(const bt_run *r, const char *name, int mode, const void *data, size_t n)
{
	char path[BT_PATH_MAX];
	int fd, err;
	bool ok;

	bt_path(r, name, path);
	fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, mode);
	if (fd < 0) return false;
	/* The mode whatever the umask is */
	ok = bt_write(fd, data, n) && !fchmod(fd, (mode_t)mode);
	err = errno;
	if (close(fd)) return false;
	errno = err;
	return ok;
}

/* ---- the status ---- */

static bool write_status(const bt_run *r)
{
	char path[BT_PATH_MAX], tmp[BT_PATH_MAX];
	bool ask = !strcmp(r->state, "ask"), ok;
	FILE *f;
	int i;

	bt_path(r, "status", path);
	bt_path(r, "status.new", tmp);
	f = fopen(tmp, "we");
	if (!f) return false;
	fprintf(f, "seq %d\nstate %s\n", r->seq, r->state);
	if (r->step) fprintf(f, "step %d %d\n", r->step, r->total);
	if (ask) {
		fprintf(f, "words %s\nkey %s\n", r->question, r->key);
		for (i = 0; i < r->nanswers; i++) fprintf(f, "answer %s\n", r->answer[i]);
	} else if (!strcmp(r->state, "step")) {
		fprintf(f, "words %s\n", r->words);
	}
	if (r->error[0]) fprintf(f, "error %s\n", r->error);
	ok = !ferror(f);
	if (fclose(f)) ok = false;
	return ok && !rename(tmp, path);
}

void bt_state(bt_run *r, const char *state)
{
	r->state = state;
	r->seq++;
	/* With no status the player sees nothing of the test: it cannot go on */
	if (!write_status(r)) bt_fail(r, "the status file: %s", strerror(errno));
}

void bt_finish(bt_run *r, bt_end end)
{
	if (r->end == BT_RUNNING) r->end = end;
}

/* ---- the log ---- */

static void log_put(bt_run *r, const char *text, size_t n)
{
	if (n > LOG_MAX - r->log_len) n = LOG_MAX - r->log_len;
	if (!n) return;
	r->log_len += n;
	if (bt_write(r->log, text, n)) return;
	/* Not through bt_fail, which logs */
	if (!r->error[0]) snprintf(r->error, sizeof r->error, "the log: %s", strerror(errno));
	bt_finish(r, BT_FAILED);
}

/* What the script has printed up to now: no more than a pipe holds, so a
 * program that prints without end does not keep the run here. Past LOG_MAX
 * it is read and dropped, so the script is not held up */
static void log_read(bt_run *r)
{
	char buf[4096];
	size_t left = PIPE_MAX;
	ssize_t n;

	while (left && (n = read(r->log_out, buf, sizeof buf)) > 0) {
		log_put(r, buf, (size_t)n);
		left -= (size_t)n < left ? (size_t)n : left;
	}
}

void bt_log(bt_run *r, const char *text)
{
	/* Before the run has one: the last run's lines are let go */
	if (r->log < 0) {
		fputs(text, stderr);
		return;
	}
	log_read(r);
	log_put(r, text, strlen(text));
}

void bt_fail(bt_run *r, const char *fmt, ...)
{
	char what[BT_ERROR_MAX + 1];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(what, sizeof what, fmt, ap);
	va_end(ap);
	fprintf(stderr, "zyperos-tests: %s\n", what);
	if (r->log >= 0) {
		bt_log(r, what);
		bt_log(r, "\n");
	}
	/* A test that is done but for its undo is not well done */
	if (r->end == BT_RUNNING || r->end == BT_DONE) r->end = BT_FAILED;
	if (!r->error[0]) memcpy(r->error, what, sizeof what);
	if (r->putting_back) bt_need_restart(r);
}

/* A file of the run's folder that says something by being there: made empty,
 * so it is never there in part. False with errno set */
static bool mark(const bt_run *r, const char *name)
{
	char path[BT_PATH_MAX];
	int fd;

	bt_path(r, name, path);
	fd = open(path, O_WRONLY | O_CREAT | O_CLOEXEC, 0600);
	return fd >= 0 && !close(fd);
}

static bool unmark(const bt_run *r, const char *name)
{
	char path[BT_PATH_MAX];

	bt_path(r, name, path);
	return !unlink(path) || errno == ENOENT;
}

void bt_need_restart(bt_run *r)
{
	if (mark(r, "restart")) return;
	/* Not through bt_fail, which comes here */
	fprintf(stderr, "zyperos-tests: the note that a restart is needed: %s\n", strerror(errno));
	r->restart_lost = true;
}

/* ---- the signals ---- */

static int wake[2] = { -1, -1 };
static volatile sig_atomic_t told_to_end;

static void on_signal(int sig)
{
	int err = errno;

	if (sig != SIGCHLD) told_to_end = 1;
	/* Full means a wake is waiting there already */
	(void)!write(wake[1], "", 1);
	errno = err;
}

static bool cloexec(int fd, bool nonblock)
{
	return !fcntl(fd, F_SETFD, FD_CLOEXEC) && (!nonblock || !fcntl(fd, F_SETFL, O_NONBLOCK));
}

static bool catch_signals(void)
{
	static const int sigs[] = { SIGCHLD, SIGTERM, SIGINT, SIGHUP };
	struct sigaction sa;
	sigset_t none;
	size_t i;

	if (pipe(wake) || !cloexec(wake[0], true) || !cloexec(wake[1], true)) return false;
	memset(&sa, 0, sizeof sa);
	sa.sa_handler = on_signal;
	sa.sa_flags = SA_RESTART;
	for (i = 0; i < sizeof sigs / sizeof *sigs; i++)
		if (sigaction(sigs[i], &sa, NULL)) return false;
	/* A command that was ended before its reply is no reason to end */
	sa.sa_handler = SIG_IGN;
	if (sigaction(SIGPIPE, &sa, NULL)) return false;
	sigemptyset(&none);
	return !sigprocmask(SIG_SETMASK, &none, NULL);
}

/* ---- the script ---- */

/* In the script's own process, from the fork to its first line. Every
 * signal is blocked here. On ready it says a NUL when it has the protection,
 * or why not, and waits there for the word to go on */
static void script_process(const bt_run *r, const char *part, pid_t helper, int ready)
{
	char err[BT_ERROR_MAX + 1] = "", go;
	char script[BT_PATH_MAX], path[sizeof r->dir + 64], sock[sizeof r->dir + 16];
	char *argv[] = { "/bin/sh", script, (char *)part, NULL };
	char *env[] = { path, "HOME=/tmp", sock, NULL };
	struct sigaction dfl;
	struct rlimit lim;
	sigset_t none;
	int null, sig, fd, maxfd;

	bt_path(r, "script", script);
	snprintf(path, sizeof path, "PATH=%s/bin:/usr/sbin:/usr/bin:/sbin:/bin", r->dir);
	snprintf(sock, sizeof sock, "ZT_SOCK=%s/sock", r->dir);

#ifdef __linux__
	/* Killed with the helper, whatever ends that: a script that nobody
	 * stops or undoes does not go on. The rest it started is ended by the
	 * next run (jail_sweep) */
	if (prctl(PR_SET_PDEATHSIG, SIGKILL)) _exit(127);
#endif
	if (getppid() != helper) _exit(127);
	setpgid(0, 0);
	if (!jail_enter(r->o->card, r->o->ncard, err, sizeof err)) {
		(void)!write(ready, err, strlen(err));
		_exit(127);
	}
	/* Its group is there before the helper's first kill, as that comes after
	 * this word. Nothing to read is a helper that lets it go without a start */
	if (!bt_write(ready, "", 1) || read(ready, &go, 1) != 1) _exit(127);
	null = open("/dev/null", O_RDONLY | O_CLOEXEC);
	if (null < 0 || dup2(null, 0) < 0 || dup2(r->log_in, 1) < 0 || dup2(r->log_in, 2) < 0 || chdir("/")) _exit(127);

	/* The script has these three and nothing else of the helper's or of who
	 * started it (spawn.c does the same, and says why by number) */
	maxfd = getrlimit(RLIMIT_NOFILE, &lim) == 0 && lim.rlim_cur != RLIM_INFINITY &&
	        lim.rlim_cur < 65536 ? (int)lim.rlim_cur : 65536;
	for (fd = 3; fd < maxfd; fd++) close(fd);

	/* An ignored signal stays ignored across exec. Only then unblocked: a
	 * TERM that came since the fork ends this process, as it must, and does
	 * not go to the helper's handler */
	memset(&dfl, 0, sizeof dfl);
	dfl.sa_handler = SIG_DFL;
	for (sig = 1; sig < NSIG; sig++)
		if (sig != SIGKILL && sig != SIGSTOP) sigaction(sig, &dfl, NULL);
	sigemptyset(&none);
	sigprocmask(SIG_SETMASK, &none, NULL);
	execve(argv[0], argv, env);
	_exit(127);
}

/* What the script's process says on ready, to its NUL or its end: true for
 * the NUL alone */
static bool script_ready(int ready, char *err, size_t errn)
{
	size_t got = 0;
	ssize_t n;

	while (got < errn - 1) {
		n = read(ready, err + got, errn - 1 - got);
		if (n < 0 && errno == EINTR) continue;
		if (n <= 0) break;
		got += (size_t)n;
		if (!err[got - 1]) return got == 1;
	}
	err[got] = 0;
	if (!got) snprintf(err, errn, "the script's process ended before its start");
	return false;
}

/* Starts a part of the script. Its journal is on the card before the test
 * part's first line. -1 with err: not a line of it ran */
static pid_t script_start(bt_run *r, const char *part, char *err, size_t errn)
{
	pid_t pid, helper = getpid();
	sigset_t all, old;
	int ready[2];
	bool ok;

	if (socketpair(AF_UNIX, SOCK_STREAM, 0, ready)) {
		snprintf(err, errn, "%s", strerror(errno));
		return -1;
	}
	sigfillset(&all);
	sigprocmask(SIG_SETMASK, &all, &old);
	pid = fork();
	if (pid == 0) {
		close(ready[0]);
		script_process(r, part, helper, ready[1]);
	}
	if (pid < 0) snprintf(err, errn, "%s", strerror(errno));
	sigprocmask(SIG_SETMASK, &old, NULL);
	close(ready[1]);
	ok = pid > 0 && script_ready(ready[0], err, errn);
	if (ok && !r->undoing && !journal_write(r)) {
		snprintf(err, errn, "the journal on the card: %s", strerror(errno));
		ok = false;
	}
	/* One that has gone meanwhile is seen as an end like any other */
	if (ok) (void)!write(ready[0], "", 1);
	close(ready[0]);
	if (ok || pid < 0) return pid;
	while (waitpid(pid, NULL, 0) < 0 && errno == EINTR)
		;
	return -1;
}

/* It has ended, and is still there to be waited for: its number, which is
 * its group's, is nobody else's until then */
static bool script_ended(pid_t pid)
{
	siginfo_t si;

	memset(&si, 0, sizeof si);
	return waitid(P_PID, (id_t)pid, &si, WEXITED | WNOHANG | WNOWAIT) || si.si_pid == pid;
}

/* Waits for whatever comes first and sees to all of it but the script's end */
static void wait_and_serve(bt_run *r, long long due)
{
	enum { WAKE, SAY, LOG, SERVE, FDS };
	struct pollfd p[FDS] = {
		[WAKE] = { wake[0], POLLIN, 0 },
		[SAY] = { r->say, POLLIN, 0 },
		[LOG] = { r->log_out, POLLIN, 0 },
		[SERVE] = { r->conn >= 0 ? r->conn : r->sock, POLLIN, 0 },
	};
	long long now = now_ms(), again = lines_tick(now), left;
	char drop[64];

	if (again >= 0 && (due < 0 || again < due)) due = again;
	left = due < 0 ? -1 : due - now;
	if (due >= 0 && left < 0) left = 0;
	if (poll(p, FDS, (int)left) < 0) {
		if (errno != EINTR) bt_fail(r, "waiting: %s", strerror(errno));
		return;
	}
	if (p[WAKE].revents)
		while (read(wake[0], drop, sizeof drop) > 0)
			;
	if (told_to_end) bt_finish(r, BT_STOPPED);
	if (p[LOG].revents) log_read(r);
	if (p[SAY].revents) bt_hear(r);
	/* The launcher's line may have ended the connection that was polled: the
	 * socket itself is then looked at in the next round */
	if (p[SERVE].revents && p[SERVE].fd == (r->conn >= 0 ? r->conn : r->sock)) bt_serve(r);
}

/* Sees one part of the script, which has started, to its end: true when it
 * ended by itself, with 0. The test part is told to end once the run has a
 * reason to (r->end) or its time is over, and killed BT_TERM_S later; the undo
 * is only killed */
static bool script_run(bt_run *r, pid_t pid, int seconds)
{
	bool undo = r->undoing, term = false, killed = false;
	const char *who = undo ? "the undo" : "the script";
	long long due = now_ms() + seconds * 1000LL;
	int status = 0;

	while (!script_ended(pid)) {
		wait_and_serve(r, due);
		if (!undo && !term) {
			if (r->end == BT_RUNNING && now_ms() >= due && !script_ended(pid)) bt_finish(r, BT_TIMEOUT);
			if (r->end == BT_RUNNING) continue;
			r->undoing = true;
			bt_serve_hold(r);
			bt_state(r, "undo");
			kill(-pid, SIGTERM);
			term = true;
			due = now_ms() + BT_TERM_S * 1000LL;
		} else if (!killed && now_ms() >= due) {
			kill(-pid, SIGKILL);
			killed = true;
			due = -1;
		}
	}
	/* What it left in its group. It fails when there is nothing but the
	 * script itself, ended */
	kill(-pid, SIGKILL);
	while (waitpid(pid, &status, 0) < 0)
		if (errno != EINTR) {
			bt_fail(r, "%s: %s", who, strerror(errno));
			return false;
		}
	/* And what had left its group, before anything else is done */
	if (!jail_reap()) {
		bt_fail(r, "%s left a program that does not end", who);
		bt_need_restart(r);
	}
	log_read(r);
	bt_serve_hold(r);
	bt_serve_drop(r);
	if (term) return false;
	if (killed) bt_fail(r, "%s did not end in %d seconds", who, seconds);
	else if (WIFSIGNALED(status)) bt_fail(r, "%s was ended by signal %d", who, WTERMSIG(status));
	else if (WEXITSTATUS(status)) bt_fail(r, "%s ended with %d", who, WEXITSTATUS(status));
	else return true;
	return false;
}

/* ---- the run ---- */

/* The run's folder, made when it is not there: this user's own, and shut to
 * others, as its files are run as root */
static bool open_folder(bt_run *r, char *err, size_t errn)
{
	struct stat st;
	char *real;

	if (mkdir(r->o->run, 0700) && errno != EEXIST) goto failed;
	real = realpath(r->o->run, NULL);
	if (!real) goto failed;
	if (strlen(real) >= sizeof r->dir) {
		free(real);
		snprintf(err, errn, "the run's folder has too long a path");
		return false;
	}
	strcpy(r->dir, real);
	free(real);
	if (stat(r->dir, &st)) goto failed;
	if (!S_ISDIR(st.st_mode) || st.st_uid != geteuid()) {
		snprintf(err, errn, "the run's folder is not a folder of this user");
		return false;
	}
	if (chmod(r->dir, 0700)) goto failed;
	return true;
failed:
	snprintf(err, errn, "the run's folder: %s", strerror(errno));
	return false;
}

/* The last run's files, by name, never what else a wrong --run would hold.
 * Not held, which is lines.c's */
static bool empty_folder(const bt_run *r)
{
	static const char *const files[] = {
		"status", "status.new", "answers", "log", "script", "say", "sock"
	};
	char path[BT_PATH_MAX];
	struct dirent *e;
	size_t i;
	bool ok = true;
	DIR *d;
	int fd;

	for (i = 0; i < sizeof files / sizeof *files; i++) {
		bt_path(r, files[i], path);
		if (unlink(path) && errno != ENOENT) return false;
	}
	bt_path(r, "bin", path);
	/* The folder itself, never one that a link put there names */
	fd = open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
	if (fd < 0) return errno == ENOENT;
	d = fdopendir(fd);
	if (!d) {
		close(fd);
		return false;
	}
	while (ok && (e = readdir(d)))
		if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) ok = !unlinkat(dirfd(d), e->d_name, 0);
	closedir(d);
	return ok && !rmdir(path);
}

/* The whole file, once: every check, the script and all after come from
 * these bytes, whatever happens to the card. NULL with err set */
char *bt_read_test(const char *file, size_t *len, char *err, size_t errn)
{
	const size_t max = ZT_HEADER_MAX + ZT_SCRIPT_MAX;
	/* Not held up by a FIFO of that name */
	int fd = open(file, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
	char *data = NULL;
	struct stat st;
	ssize_t n = 1;

	*len = 0;
	if (fd < 0 || fstat(fd, &st)) {
		snprintf(err, errn, "the test's file: %s", strerror(errno));
	} else if (!S_ISREG(st.st_mode)) {
		snprintf(err, errn, "the test is not a file");
	} else if (!(data = malloc(max + 1))) {
		snprintf(err, errn, "the test's file: %s", strerror(errno));
	} else {
		while (*len <= max && (n = read(fd, data + *len, max + 1 - *len)) != 0) {
			if (n < 0 && errno == EINTR) continue;
			if (n < 0) break;
			*len += (size_t)n;
		}
		if (n < 0) snprintf(err, errn, "the test's file: %s", strerror(errno));
		else if (*len > max) snprintf(err, errn, "the test's file is too long");
		if (n < 0 || *len > max) {
			free(data);
			data = NULL;
		}
	}
	if (fd >= 0) close(fd);
	return data;
}

/* The bytes are the ones the launcher listed and showed. Not told by the id:
 * two signed files may have one */
static bool same_file(const bt_run *r, const char *data, size_t len, char *err, size_t errn)
{
	char sum[65];

	if (!zt_sum(data, len, sum)) snprintf(err, errn, "the test's file: its SHA-256 could not be made");
	else if (strcmp(sum, r->o->sum)) snprintf(err, errn, "the test's file is not the one that was read");
	else return true;
	return false;
}

static bool check_test(const bt_run *r, const char *data, size_t len, zt_header *h, char *err, size_t errn)
{
	static const char *const why[] = {
		[ZT_OTHER_HANDHELD] = "This test is for another handheld.",
		[ZT_OLD_ZYPEROS] = "This needs a newer ZyperOS.",
		[ZT_NEW_ZYPEROS] = "This test is for an older ZyperOS.",
		[ZT_ENDED] = "This test has ended.",
		[ZT_IS_FIX] = "This needs a newer ZyperOS.",
	};
	zt_fit fit;

	if (!zt_parse(data, len, h, err, errn) || !zt_verify(data, h, r->o->keys, err, errn)) return false;
	if (!zt_script_ok(data, len, h)) {
		snprintf(err, errn, "the script is not the one the header names");
		return false;
	}
	fit = zt_fits(h, &r->o->here);
	if (fit != ZT_FITS) snprintf(err, errn, "%s", why[fit]);
	return fit == ZT_FITS;
}

static bool make_say(bt_run *r)
{
	char path[BT_PATH_MAX];

	bt_path(r, "say", path);
	if (mkfifo(path, 0600)) return false;
	r->say = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	/* Held open for writing too, for the whole run: with no writer the FIFO
	 * would be at its end, and poll would return at once, between two of the
	 * launcher's lines */
	return r->say >= 0 && open(path, O_WRONLY | O_CLOEXEC) >= 0;
}

static bool make_sock(bt_run *r)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };

	bt_path(r, "sock", a.sun_path);
	r->sock = socket(AF_UNIX, SOCK_STREAM, 0);
	return r->sock >= 0 && cloexec(r->sock, true) && !bind(r->sock, (struct sockaddr *)&a, sizeof a) &&
	       !listen(r->sock, 16);
}

static bool make_log(bt_run *r)
{
	char path[BT_PATH_MAX];
	int p[2];

	bt_path(r, "log", path);
	r->log = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
	if (r->log < 0 || pipe(p)) return false;
	r->log_out = p[0];
	r->log_in = p[1];
	return cloexec(r->log_out, true) && cloexec(r->log_in, false);
}

static bool make_words(const bt_run *r)
{
	char dir[BT_PATH_MAX], path[BT_PATH_MAX + 32];
	int i;

	bt_path(r, "bin", dir);
	if (mkdir(dir, 0700)) return false;
	for (i = 0; bt_words[i]; i++) {
		snprintf(path, sizeof path, "%s/%s", dir, bt_words[i]);
		if (symlink(r->o->self, path)) return false;
	}
	return true;
}

static bool set_up(bt_run *r, const char *script, size_t size, char *err, size_t errn)
{
	if (new_file(r, "script", 0700, script, size) && new_file(r, "answers", 0600, "", 0) &&
	    make_log(r) && make_words(r) && make_sock(r) && make_say(r)) {
		lines_say_stuck();
		return jail_start(r, err, errn);
	}
	snprintf(err, errn, "the run's folder: %s", strerror(errno));
	return false;
}

/* The lock is this run's, so the last one has ended. If it was killed, its
 * undo never ran, and its script's programs and the lines it held may be
 * there still */
static bool clear_last_run(bt_run *r, char *err, size_t errn)
{
	char env[sizeof r->dir + 16], unended[BT_PATH_MAX];

	/* First, so that a run refused below says it too */
	bt_path(r, "unended", unended);
	if (!access(unended, F_OK)) {
		bt_need_restart(r);
		if (r->restart_lost || !unmark(r, "unended")) {
			snprintf(err, errn, "the note of a killed test: %s", strerror(errno));
			return false;
		}
	}
	snprintf(env, sizeof env, "ZT_SOCK=%s/sock", r->dir);
	/* The signals first: the sweep waits for one */
	if (!catch_signals()) {
		snprintf(err, errn, "the signals: %s", strerror(errno));
		return false;
	}
	if (!jail_sweep(env, err, errn) || !lines_recover(err, errn)) return false;
	if (empty_folder(r)) return true;
	snprintf(err, errn, "the last run's files: %s", strerror(errno));
	return false;
}

/* Nothing ran. end: BT_REFUSED, or BT_CHANGED */
static int refused(bt_run *r, bt_end end, const char *err)
{
	r->end = end;
	snprintf(r->error, sizeof r->error, "%s", err);
	fprintf(stderr, "error %s\n", err);
	r->state = "refused";
	r->seq++;
	if (!write_status(r)) fprintf(stderr, "zyperos-tests: the status file: %s\n", strerror(errno));
	return end;
}

static const char *end_word(const bt_run *r)
{
	return r->end == BT_DONE ? "done" : r->end == BT_STOPPED ? "stopped" : r->end == BT_TIMEOUT ? "timeout" : "failed";
}

int bt_run_test(const bt_opts *o)
{
	static bt_run run;
	static zt_header h;
	struct flock whole = { .l_type = F_WRLCK, .l_whence = SEEK_SET };
	bt_run *r = &run;
	char err[BT_ERROR_MAX + 1] = "", path[BT_PATH_MAX];
	size_t len;
	char *data;
	bool ready;
	pid_t pid;
	int lock;

	r->o = o;
	r->h = &h;
	r->conn = r->say = r->sock = r->log = r->log_in = r->log_out = -1;
	r->end = BT_RUNNING;
	r->state = "starting";
	lines_start(r);
	if (!open_folder(r, err, sizeof err)) {
		fprintf(stderr, "error %s\n", err);
		return BT_REFUSED;
	}
	/* Held until this program ends, whatever ends it. A record lock, so that
	 * the launcher can ask about it without taking it, which would refuse a
	 * run that started just then. It is this process's, not the script's,
	 * and it goes with the first close of any descriptor of the file: this
	 * is the one open. The folder is the other run's until then: its status
	 * is not written over to say so */
	bt_path(r, "lock", path);
	lock = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
	if (lock < 0 || fcntl(lock, F_SETLK, &whole)) {
		if (lock >= 0 && (errno == EACCES || errno == EAGAIN)) fprintf(stderr, "error busy\n");
		else fprintf(stderr, "error the run's lock: %s\n", strerror(errno));
		return BT_REFUSED;
	}
	/* Before anything of the last run's is ended or taken away */
	data = bt_read_test(o->file, &len, err, sizeof err);
	if (!data || !same_file(r, data, len, err, sizeof err)) {
		free(data);
		return refused(r, BT_CHANGED, err);
	}
	if (!clear_last_run(r, err, sizeof err)) {
		free(data);
		return refused(r, BT_REFUSED, err);
	}
	ready = check_test(r, data, len, &h, err, sizeof err) &&
	        set_up(r, data + h.header_len, h.size, err, sizeof err);
	free(data);
	if (ready) {
		r->seq++;
		ready = write_status(r);
		if (!ready) snprintf(err, sizeof err, "the status file: %s", strerror(errno));
	}
	if (!ready) return refused(r, BT_REFUSED, err);

	/* No protection or no journal, no test */
	if (!mark(r, "unended")) {
		snprintf(err, sizeof err, "the run's folder: %s", strerror(errno));
		return refused(r, BT_REFUSED, err);
	}
	pid = script_start(r, "test", err, sizeof err);
	if (pid < 0) {
		/* Not a line of it ran */
		if (!unmark(r, "unended")) fprintf(stderr, "zyperos-tests: the run's folder: %s\n", strerror(errno));
		return refused(r, BT_REFUSED, err);
	}
	if (script_run(r, pid, h.limit)) bt_finish(r, BT_DONE);
	/* The end of every run that began, however it went */
	if (!r->undoing) {
		r->undoing = true;
		bt_state(r, "undo");
	}
	r->putting_back = true;
	pid = script_start(r, "undo", err, sizeof err);
	if (pid < 0) bt_fail(r, "the undo did not start: %s", err);
	else script_run(r, pid, ZT_UNDO_S);
	lines_release();
	r->putting_back = false;
	/* Left when the restart could not be noted: the next run tries again */
	if (!r->restart_lost && !unmark(r, "unended")) bt_fail(r, "the run's folder: %s", strerror(errno));
	/* On the card before the player sees it: from here on the answers wait
	 * there for the player's yes or no, whatever ends the launcher */
	r->ended = end_word(r);
	if (!journal_write(r)) bt_fail(r, "the journal on the card: %s", strerror(errno));
	bt_state(r, end_word(r));
	return r->end;
}
