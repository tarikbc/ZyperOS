/* SPDX-License-Identifier: GPL-3.0-only */
/* What a script cannot do by mistake: write to the player's cards, or leave
 * a program behind.
 *
 * The cards. The script has mounts of its own, in which each card is
 * read-only: the card's folder, every mount under it, and every other place
 * the same card is mounted at. This is against mistakes (an `rm -rf` of the
 * wrong folder, a file written beside a save), not against a script that
 * means harm: it is root, so it can mount the card for writing again, write
 * to the card's device, or go through /proc/PID/root of a program outside.
 * Against that there is the signature, by someone who has read the script.
 *
 * The programs. The helper is a subreaper: a program whose parent has ended
 * becomes its child, in whatever group or session it is, and it ends its
 * children until it has none. A helper that is killed itself cannot, so its
 * script's shell is killed with it (PR_SET_PDEATHSIG, run.c), and the next
 * run ends the rest by the ZT_SOCK in their environment. A program that was
 * started with another environment is not found by that one.
 *
 * Linux alone has these. Elsewhere there is only the check's build, which
 * leaves the cards out by ZT_NO_JAIL and has no such program in its cases. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardtest.h"

/* Never in a handheld's build: the check's cards are plain folders */
static bool no_jail(void)
{
#ifdef ZT_HOST
	const char *no = getenv("ZT_NO_JAIL");

	return no && !strcmp(no, "1");
#else
	return false;
#endif
}

#ifdef __linux__
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <sched.h>
#include <signal.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/ptrace.h>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define DEBUGFS       "/sys/kernel/debug"
#define DEBUGFS_TYPE  0x64626720         /* DEBUGFS_MAGIC, linux/magic.h */
#define GONE_MS       5000               /* a killed program has this long to end */

/* ---- the mounts ---- */

typedef struct {
	int id;
	char dev[24];                      /* its filesystem's major:minor */
	bool debugfs;
	char *point;
} mnt;

/* A path as mountinfo writes it: a space, a tab, a newline and a backslash
 * are \ and three octal digits */
static void unescape(char *s)
{
	char *out = s;

	for (; *s; out++) {
		if (s[0] == '\\' && s[1] >= '0' && s[1] <= '3' && s[2] >= '0' && s[2] <= '7' && s[3] >= '0' && s[3] <= '7') {
			*out = (char)((s[1] - '0') << 6 | (s[2] - '0') << 3 | (s[3] - '0'));
			s += 4;
		} else {
			*out = *s++;
		}
	}
	*out = 0;
}

static void free_mounts(mnt *list, int n)
{
	while (n > 0) free(list[--n].point);
	free(list);
}

/* This process's mounts (proc(5), mountinfo); -1 with errno set */
static int read_mounts(mnt **out)
{
	FILE *f = fopen("/proc/self/mountinfo", "re");
	char *text = NULL;
	mnt *list = NULL;
	size_t cap = 0;
	int n = 0, err = 0;

	if (!f) return -1;
	while (!err && getline(&text, &cap, f) > 0) {
		mnt m = { 0 }, *more;
		char *point, *end, *type;
		int at = 0;

		if (sscanf(text, "%d %*d %23s %*s %n", &m.id, m.dev, &at) != 2 || !at ||
		    !(end = strchr(point = text + at, ' ')) || !(type = strstr(end, " - "))) {
			err = EINVAL;
			break;
		}
		*end = 0;
		unescape(point);
		m.debugfs = !strncmp(type + 3, "debugfs ", 8);
		m.point = strdup(point);
		more = m.point ? realloc(list, (size_t)(n + 1) * sizeof *list) : NULL;
		if (!more) {
			free(m.point);
			err = ENOMEM;
			break;
		}
		list = more;
		list[n++] = m;
	}
	if (!err && ferror(f)) err = errno;
	free(text);
	fclose(f);
	if (err) {
		free_mounts(list, n);
		errno = err;
		return -1;
	}
	*out = list;
	return n;
}

/* Whether m is what its path leads to: 0 when another mount is over it, so
 * that nothing reaches it, -1 with errno set when that is not known */
static int in_view(const mnt *m)
{
	int fd = open(m->point, O_PATH | O_CLOEXEC), id = -1;
	char path[64], text[128];
	FILE *f;

	if (fd < 0) return errno == ENOENT || errno == ENOTDIR ? 0 : -1;
	snprintf(path, sizeof path, "/proc/self/fdinfo/%d", fd);
	f = fopen(path, "re");
	while (f && id < 0 && fgets(text, sizeof text, f))
		if (sscanf(text, "mnt_id: %d", &id) != 1) id = -1;
	if (f) fclose(f);
	close(fd);
	if (id < 0) {
		errno = EINVAL;
		return -1;
	}
	return id == m->id;
}

/* The mount at point read-only, in these mounts alone: its filesystem, which
 * others have too, stays as it is. The other options are said again, as the
 * kernel takes off the ones that are not; an atime it keeps by itself */
static bool make_read_only(const char *point)
{
	static const struct { unsigned long st, ms; } keep[] = {
		{ ST_NOSUID, MS_NOSUID }, { ST_NODEV, MS_NODEV }, { ST_NOEXEC, MS_NOEXEC },
		{ ST_NOATIME, MS_NOATIME }, { ST_NODIRATIME, MS_NODIRATIME }, { ST_RELATIME, MS_RELATIME },
	};
	unsigned long flags = MS_REMOUNT | MS_BIND | MS_RDONLY;
	struct statvfs v;
	size_t i;

	if (statvfs(point, &v)) return false;
	for (i = 0; i < sizeof keep / sizeof *keep; i++)
		if (v.f_flag & keep[i].st) flags |= keep[i].ms;
	return !mount(NULL, point, NULL, flags, NULL);
}

/* Mounts of this process's own: nothing done to them goes out */
static bool own_mounts(char *err, size_t errn)
{
	if (!unshare(CLONE_NEWNS) && !mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL)) return true;
	snprintf(err, errn, "mounts of its own: %s", strerror(errno));
	return false;
}

/* No debugfs in these mounts, however often it is there. What is mounted on
 * it (tracefs) goes with it */
static bool drop_debugfs(char *err, size_t errn)
{
	bool found;

	do {
		mnt *list = NULL;
		int n = read_mounts(&list), i, seen = 0;

		found = false;
		for (i = 0; i < n && !found && seen >= 0; i++) {
			if (!list[i].debugfs) continue;
			seen = in_view(&list[i]);
			if (seen > 0) {
				found = true;
				if (umount2(list[i].point, MNT_DETACH)) seen = -1;
			}
		}
		if (n < 0 || seen < 0) {
			snprintf(err, errn, "debugfs away from the script: %s", strerror(errno));
			free_mounts(list, n);
			return false;
		}
		free_mounts(list, n);
	} while (found);
	return true;
}

static bool under(const char *point, const char *card)
{
	size_t n = strlen(card);

	return !strncmp(point, card, n) && (!point[n] || point[n] == '/');
}

static bool read_only_cards(const char *const *cards, int n, char *err, size_t errn)
{
	char *real[BT_CARDS] = { 0 };
	const char *dev[BT_CARDS] = { 0 };
	mnt *list = NULL;
	int nlist = read_mounts(&list), i, c;
	bool ok = nlist >= 0;

	if (!ok) snprintf(err, errn, "the mounts: %s", strerror(errno));
	for (c = 0; ok && c < n; c++) {
		real[c] = realpath(cards[c], NULL);
		if (!real[c]) {
			snprintf(err, errn, "the card %.90s: %s", cards[c], strerror(errno));
			ok = false;
		}
		for (i = 0; ok && !dev[c] && i < nlist; i++)
			if (!strcmp(list[i].point, real[c]) && in_view(&list[i]) == 1) dev[c] = list[i].dev;
		if (ok && !dev[c]) {
			snprintf(err, errn, "no card is mounted at %.110s", cards[c]);
			ok = false;
		}
	}
	for (i = 0; ok && i < nlist; i++) {
		bool of_card = false;
		int seen;

		for (c = 0; c < n; c++)
			if (under(list[i].point, real[c]) || !strcmp(list[i].dev, dev[c])) of_card = true;
		if (!of_card) continue;
		seen = in_view(&list[i]);
		if (seen < 0 || (seen && !make_read_only(list[i].point))) {
			snprintf(err, errn, "%.90s read-only: %s", list[i].point, strerror(errno));
			ok = false;
		}
	}
	for (c = 0; c < n; c++) free(real[c]);
	free_mounts(list, nlist);
	return ok;
}

bool jail_enter(const char *const *cards, int n, char *err, size_t errn)
{
	return no_jail() || (own_mounts(err, errn) && drop_debugfs(err, errn) && read_only_cards(cards, n, err, errn));
}

/* lines.c asks debugfs who has a pin. An image without it mounted gets it
 * here, for this program alone: gone when it ends. Read-only is the mount's,
 * not asked for as it is made: up to 5.x that would change the one debugfs
 * that every other program has */
static bool see_debugfs(void)
{
	struct statfs s;

	if (statfs(DEBUGFS, &s)) return false;
	if ((unsigned long)s.f_type != DEBUGFS_TYPE &&
	    mount("debugfs", DEBUGFS, "debugfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL))
		return false;
	return make_read_only(DEBUGFS);
}

bool jail_start(bt_run *r, char *err, size_t errn)
{
	char text[128];

	if (prctl(PR_SET_CHILD_SUBREAPER, 1, 0, 0, 0)) {
		snprintf(err, errn, "the script's programs: %s", strerror(errno));
		return false;
	}
	if (no_jail()) return true;
	if (!own_mounts(err, errn)) return false;
	/* A kernel may have none: a script that asks for no GPIO line needs
	 * none, and one that does is told by lines.c */
	if (!see_debugfs()) {
		snprintf(text, sizeof text, "no debugfs: %s\n", strerror(errno));
		bt_log(r, text);
	}
	return true;
}

/* ---- the programs ---- */

static long long now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

/* Waits for a SIGCHLD, which is blocked, so that one from before the wait is
 * there still; false when due has passed */
static bool wait_chld(long long due)
{
	long long left = due - now_ms();
	struct timespec t = { (time_t)(left / 1000), (long)(left % 1000) * 1000000L };
	sigset_t chld;

	if (left <= 0) return false;
	sigemptyset(&chld);
	sigaddset(&chld, SIGCHLD);
	return sigtimedwait(&chld, NULL, &t) >= 0 || errno == EAGAIN || errno == EINTR;
}

/* Waits for the next child, or traced program, to end: 1 when one has, 0
 * when there is none, -1 when none has by due */
static int next_end(long long due)
{
	for (;;) {
		int status;
		pid_t pid = waitpid(-1, &status, WNOHANG | __WALL);

		if (pid < 0) return errno == ECHILD ? 0 : -1;
		if (now_ms() >= due) return -1;
		/* Else a traced one's stop, on its way to its end */
		if (pid > 0 && (WIFEXITED(status) || WIFSIGNALED(status))) return 1;
		if (!pid && !wait_chld(due)) return -1;
	}
}

/* The next process of /proc but this one; 0 at the end */
static pid_t next_pid(DIR *proc)
{
	struct dirent *e;

	while ((e = readdir(proc))) {
		pid_t pid = isdigit((unsigned char)e->d_name[0]) ? (pid_t)atoi(e->d_name) : 0;

		if (pid && pid != getpid()) return pid;
	}
	return 0;
}

/* -1 when it has gone */
static pid_t parent_of(pid_t pid)
{
	char path[64], text[512], *p;
	int parent = -1;
	size_t n;
	FILE *f;

	snprintf(path, sizeof path, "/proc/%d/stat", (int)pid);
	f = fopen(path, "re");
	if (!f) return -1;
	n = fread(text, 1, sizeof text - 1, f);
	fclose(f);
	text[n] = 0;
	/* The name before it is in (), and may have a ) of its own */
	p = strrchr(text, ')');
	if (!p || sscanf(p + 1, " %*c %d", &parent) != 1) return -1;
	return parent;
}

/* ---- whose program a process is ----
 *
 * A leftover may be starting a program just as it is looked at, and
 * /proc/PID/environ is then empty for a moment, as it is for a process that
 * has no environment at all. What tells them apart is in /proc/PID/stat, by
 * the order an exec has had from 4.9 to 7.0 (exec_mmap in fs/exec.c, then
 * create_elf_tables and what follows it in fs/binfmt_elf.c):
 *
 *   the new memory is there, with one page or more; all else is 0
 *   env_start is set, and env_end with it (4.9 leaves that 0 until the end)
 *   env_end is set
 *   end_code is set
 *
 * So the environment is all there once end_code is not 0, and before that
 * nothing is known. With no memory a process is the kernel's own, or has
 * ended. */

enum { NOT_OURS, OURS, NOT_KNOWN, ENDED };

/* One look at a process, or at one thread of it, by its folder of /proc */
static int look(const char *dir, const char *mark, int *threads)
{
	unsigned long long vsize = 0, end_code = 0, env_start = 0, env_end = 0, got = 0;
	char path[96], text[2048], *p, *word, *rest = NULL;
	bool found = false;
	struct stat st;
	size_t cap = 0;
	ssize_t len;
	int field;
	FILE *f;

	snprintf(path, sizeof path, "%s/stat", dir);
	f = fopen(path, "re");
	if (!f) return errno == ENOENT || errno == ESRCH ? NOT_OURS : NOT_KNOWN;
	text[fread(text, 1, sizeof text - 1, f)] = 0;
	fclose(f);
	/* It went while it was read */
	p = strrchr(text, ')');
	if (!p) return NOT_KNOWN;
	for (field = 3, word = strtok_r(p + 1, " \n", &rest); word; field++, word = strtok_r(NULL, " \n", &rest)) {
		if (field == 20) *threads = atoi(word);
		else if (field == 23) vsize = strtoull(word, NULL, 10);
		else if (field == 27) end_code = strtoull(word, NULL, 10);
		else if (field == 50) env_start = strtoull(word, NULL, 10);
		else if (field == 51) env_end = strtoull(word, NULL, 10);
	}
	if (field <= 51) return NOT_KNOWN;
	if (!vsize) return ENDED;

	snprintf(path, sizeof path, "%s/environ", dir);
	f = fopen(path, "re");
	if (!f) {
		/* Root reads every other. For the check's plain user, another
		 * user's process is not the script's */
		if ((errno == EACCES || errno == EPERM) && geteuid() && (stat(dir, &st) || st.st_uid != geteuid())) return NOT_OURS;
		return NOT_KNOWN;
	}
	p = NULL;
	while (!found && (len = getdelim(&p, &cap, 0, f)) > 0) {
		got += (unsigned long long)len;
		found = !strcmp(p, mark);
	}
	free(p);
	fclose(f);
	if (found) return OURS;
	if (!end_code) return NOT_KNOWN;
	/* All of it was read, and none of it is the mark. Less than all is an
	 * error, or memory that an exec let go in the middle */
	return got == (env_end > env_start ? env_end - env_start : 0) ? NOT_OURS : NOT_KNOWN;
}

/* The thread of a process that has the mark in its environment: the process
 * itself, or another when its first thread alone has ended. 0 when it has
 * none, -1 when that is not known by due */
static pid_t marked(pid_t pid, const char *mark, long long due)
{
	char dir[64], task[80];

	snprintf(dir, sizeof dir, "/proc/%d", (int)pid);
	for (;;) {
		int threads = 0, none = 0, is = look(dir, mark, &threads);

		if (is == OURS) return pid;
		if (is == NOT_OURS) return 0;
		if (is == ENDED && threads < 2) return 0;
		if (is == ENDED) {
			struct dirent *e;
			DIR *d;

			snprintf(task, sizeof task, "%s/task", dir);
			d = opendir(task);
			while (d && (e = readdir(d))) {
				pid_t tid = (pid_t)atoi(e->d_name);

				if (!tid) continue;
				snprintf(task, sizeof task, "%s/task/%d", dir, (int)tid);
				is = look(task, mark, &none);
				if (is == OURS || is == NOT_OURS) break;
			}
			if (d) closedir(d);
			/* Its threads have one environment: the first that has
			 * not ended says it. One that went is asked again */
			if (d && e && is == OURS) return (pid_t)atoi(strrchr(task, '/') + 1);
			if (d && e && !access(task, F_OK)) return 0;
		}
		/* An exec is on its way, or an end: it is known when that is done,
		 * and nothing tells of it but another look */
		if (now_ms() >= due) return -1;
		sched_yield();
	}
}

/* The number the last process or thread was given, -1 when it cannot be read */
static pid_t last_number(void)
{
	FILE *f = fopen("/proc/loadavg", "re");
	int last = -1;

	if (!f) return -1;
	if (fscanf(f, "%*s %*s %*s %*s %d", &last) != 1) last = -1;
	fclose(f);
	return last;
}

static void block_chld(sigset_t *old)
{
	sigset_t chld;

	sigemptyset(&chld);
	sigaddset(&chld, SIGCHLD);
	sigprocmask(SIG_BLOCK, &chld, old);
}

bool jail_reap(void)
{
	long long due = now_ms() + GONE_MS;
	sigset_t old;
	int got;

	block_chld(&old);
	/* Each one that ends may give this program its own children */
	do {
		DIR *proc = opendir("/proc");
		pid_t pid;

		if (!proc) {
			got = -1;
			break;
		}
		while ((pid = next_pid(proc)))
			if (parent_of(pid) == getpid()) kill(pid, SIGKILL);
		closedir(proc);
	} while ((got = next_end(due)) > 0);
	sigprocmask(SIG_SETMASK, &old, NULL);
	return got == 0;
}

/* Lets a traced program go on as it was: it has to stop for that, for a
 * moment. False when it does not by due */
static bool untrace(pid_t tid, long long due)
{
	ptrace(PTRACE_INTERRUPT, tid, NULL, NULL);
	for (;;) {
		int status;
		pid_t pid = waitpid(tid, &status, WNOHANG | __WALL);

		if (pid < 0) return errno == ECHILD;
		if (pid && !WIFSTOPPED(status)) return true;
		if (pid) {
			/* A signal that it stopped for instead is its own */
			long sig = status >> 16 == PTRACE_EVENT_STOP ? 0 : WSTOPSIG(status);

			return !ptrace(PTRACE_DETACH, tid, NULL, (void *)sig);
		}
		if (!wait_chld(due)) return false;
	}
}

/* Traces and kills a process when it has the mark. 0 when it has not, 1 when
 * it had, -1 with err. The processes are nobody's children here, and
 * pidfd_open(2) is not in 4.9: a tracer is told of the end of what it traces
 * as a parent is (PTRACE_SEIZE does not stop it) */
static int end_marked(pid_t pid, const char *mark, long long due, char *err, size_t errn)
{
	pid_t tid = marked(pid, mark, due), now;
	int why = 0;

	if (!tid) return 0;
	if (tid > 0 && ptrace(PTRACE_SEIZE, tid, NULL, NULL)) why = errno;
	/* Traced, its number stays its own. Before that it may have ended, and
	 * the number may be another program's by now */
	now = tid > 0 ? marked(pid, mark, due) : -1;
	if (now < 0) {
		snprintf(err, errn, "whether a program (%d) is the last test's is not known", (int)pid);
		return -1;
	}
	if (!now) {
		if (why || untrace(tid, due)) return 1;
		snprintf(err, errn, "a program (%d) that is not the last test's is not let go", (int)pid);
		return -1;
	}
	kill(pid, SIGKILL);
	if (!why) return 1;
	snprintf(err, errn, "a program of the last test (%d) cannot be waited for: %s", (int)pid, strerror(why));
	return -1;
}

/* One pass over /proc that finds none is not enough: a leftover whose turn is
 * still to come can start another under a number that the pass has gone by,
 * and end before its own turn. But every process that is born has a number
 * after the last one given (kernel/pid.c), so the numbers given meanwhile are
 * looked at too, then those given while that was done, until none was. Every
 * process that is there at that moment was then looked at while it lived: one
 * from before the pass in the pass, and any other after its birth. One whose
 * number is given and that is not in /proc yet has its parent still in fork,
 * and that has an earlier number of these, or was there in the pass: it was
 * found itself. When the numbers begin again at the lowest, so does the pass;
 * they do not go all the way round within one. */
bool jail_sweep(const char *mark, char *err, size_t errn)
{
	long long due = now_ms() + GONE_MS;
	int found, got = 0;
	sigset_t old;

	block_chld(&old);
	do {
		pid_t from = last_number(), to = from, pid;
		DIR *proc = opendir("/proc");
		int one = 0;

		found = 0;
		if (!proc || from < 0) {
			snprintf(err, errn, "/proc: %s", strerror(errno));
			if (proc) closedir(proc);
			got = -1;
			break;
		}
		while (one >= 0 && (pid = next_pid(proc))) {
			one = end_marked(pid, mark, due, err, errn);
			if (one > 0) found = 1;
		}
		closedir(proc);
		while (one >= 0 && !found && (to = last_number()) > from) {
			for (pid = from + 1; one >= 0 && pid <= to; pid++) {
				if (pid == getpid()) continue;
				one = end_marked(pid, mark, due, err, errn);
				if (one > 0) found = 1;
			}
			from = to;
		}
		if (one < 0) {
			got = -1;
			break;
		}
		if (to < from) found = 1;
		while ((got = next_end(due)) > 0)
			;
		if (!got && found && now_ms() >= due) got = -1;
		if (got < 0) snprintf(err, errn, "a program of the last test does not end");
	} while (!got && found);
	sigprocmask(SIG_SETMASK, &old, NULL);
	return !got;
}

#else

bool jail_enter(const char *const *cards, int n, char *err, size_t errn)
{
	(void)cards;
	(void)n;
	if (no_jail()) return true;
	snprintf(err, errn, "a read-only card needs Linux");
	return false;
}

bool jail_start(bt_run *r, char *err, size_t errn)
{
	(void)r;
	(void)err;
	(void)errn;
	return true;
}

bool jail_reap(void)
{
	return true;
}

bool jail_sweep(const char *mark, char *err, size_t errn)
{
	(void)mark;
	(void)err;
	(void)errn;
	return true;
}

#endif
