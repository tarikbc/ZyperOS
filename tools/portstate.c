/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* portstate: a port's save states, from outside the port.
 *
 *     portstate run [--resume STATE] [--states DIR] [--saves DIR]... --sock PATH --work DIR -- /bin/bash SCRIPT [ARGS]
 *
 * launch.sh starts it where it started the port's script. It starts the
 * script as the first process of a process number space and a clock space of
 * its own, so that CRIU can make the whole tree again (the script, a tee, the
 * game) beside one that still runs, and after a restart, under the numbers it
 * had. It ends with the script's exit status.
 *
 * Two sides talk to it, a line in and a line out each:
 *
 *   the launcher and portkeys, on the socket: can, save PATH, load PATH, goon
 *   the port's SDL2 (plastron's patch), on two pipes it finds in
 *   ZY_STATE_FDS=R,W: can, letgo DIR, goon. It reads them where it presents a
 *   frame, lets go of the display, GL, the pad and the sound, and sits in a
 *   read until it is told to go on. By itself it says "ready PID" once per
 *   process: that one has presented a frame.
 *
 * A state is the folder CRIU writes, with what the port's SDL2 wrote beside
 * it, as one signed file (diatom/src/procfile.h): a state is a program, so
 * one that this card did not sign never reaches CRIU.
 *
 * A program cannot be told of SIGSTOP, so nobody stops the helper: the
 * first process of the tree that plays is in SOCK.pid, a session and a group
 * of its own, and the in-game menu stops that group. */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/prctl.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <linux/loop.h>

#include "leftover.h"
#include "procfile.h"
#include "procstates.h"

/* Older kernel headers do not name this call; its number is the same everywhere */
#ifndef SYS_clone3
#define SYS_clone3 435
#endif
#ifndef CLONE_NEWTIME
#define CLONE_NEWTIME 0x00000080
#endif

/* A port answers at its next frame; one that takes this long loads, or hangs */
#define ANSWER_MS  4000
/* What letting go and taking back may take: GL objects read back, 160 MB of
 * textures written to the card (12 s measured on the Pixel 2) */
#define LETGO_MS   30000
/* A tree that does not end by itself after TERM is ended */
#define TERM_MS    3000
#define NO_GROUPS  "--manage-cgroups=ignore"
/* In the work folder beside CRIU's images */
#define F_LINKS    "links"     /* what the tree's ways out were, for new ones to go in their places */
#define F_KEYS     "keys"      /* gptokeyb's folder, command line and environment */
#define F_PORT     "port"      /* the script the state is of */
#define F_FILES    "files"     /* the files open for writing only, each with its size */
#define CORE_NAME  "port"
#define F_MOUNTS   "mounts"    /* what the script mounted, to make again after a restart */
#define F_ROOTS    "roots"     /* the folders in which the port's own files were looked for */
#define F_SAVES    "saves"     /* the port's own files in this state: "N<tab>PATH"; file N is pfile.N */
#define MAX_TREE   256
/* The port's own files: how many are looked at, how many and how much go into one state */
#define TAIL       56          /* a state's last bytes, which say which state a note belongs to */
#define MAX_SEEN   20000
#define MAX_SAVES  4096
#define SAVES_MAX  (64u << 20)
#define MAX_MOUNTS 256

extern char **environ;

typedef struct {
	pid_t root;      /* the tree's first process, as numbered here; 0 for none */
	int   to, from;  /* the pipes to its SDL2 */
	pid_t drawer;    /* the process that said "ready" last, as numbered here: a port can be two
	                  * programs one after the other, a selector and then the game */
	bool  loaded;    /* made from a state: it presented frames before, and says no "ready" */
	bool  gone;      /* it has let go and waits */
	int   owed;      /* an answer that did not come in time is still on its way: OWED_* */
	char  lost[32];  /* the CODE of a "lost" that nobody was told yet: the next "goon" gets it */
	bool  drew;      /* a process of it said "ready" once */
	bool  go;        /* the socket said "goon" while its "letgo" was still without an answer */
} port;

/* The answer owed is to a plain ask, to "letgo", or to "goon" */
enum { OWED_NONE, OWED_PLAIN, OWED_LETGO, OWED_BACK };
#define NO_PORT ((port){ 0, -1, -1, 0, false, false, OWED_NONE, "", false, false })

static port  g_cur, g_old;        /* the one that runs; the one kept during a load */
static bool  g_loaded;            /* g_cur is a state's, not yet told to go on */
static const char *g_work, *g_sock, *g_script;
static char  g_work_old[1024], g_work_new[1024], g_pidfile[1024];
static char  g_keep[1024];        /* the port's files as they were before a load changed them */
/* The files that the tree holds open for writing only, at the last save: its logs */
static char  g_wronly[32][1024];
static int   g_wronly_n;
static pid_t g_keys;              /* gptokeyb, once the helper had to start it */
static char *g_keys_line;         /* its folder, command line and environment */
static size_t g_keys_n;
static char  g_note[64];          /* why a resume did not load, for the first that asks */
static int   g_sig = -1;
static bool  g_lost_both;

static void leave(int code);

static double now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static void say(const char *fmt, ...)
{
	char    buf[1024];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	fprintf(stderr, "portstate: %s\n", buf);
}

/* ---- the tree ------------------------------------------------------- */

/* `root` and every process under it, by the parents /proc names: no kernel
 * option needed. The count; `root` first. */
static int tree(pid_t root, pid_t *out, int max)
{
	static struct { pid_t pid, parent; } all[4096];
	struct dirent *e;
	DIR *d = opendir("/proc");
	int  n = 0, k = 0, i, j;

	if (!d || root <= 0) { if (d) closedir(d); return 0; }
	while ((e = readdir(d)) && n < 4096) {
		char  path[64], line[512], *p;
		FILE *f;
		int   pid = atoi(e->d_name), parent;

		if (pid <= 0) continue;
		snprintf(path, sizeof path, "/proc/%d/stat", pid);
		if (!(f = fopen(path, "re"))) continue;
		/* The name may have spaces and brackets: the fields start after the last ")" */
		if (fgets(line, sizeof line, f) && (p = strrchr(line, ')')) &&
		    sscanf(p + 1, " %*c %d", &parent) == 1) {
			all[n].pid = pid;
			all[n++].parent = parent;
		}
		fclose(f);
	}
	closedir(d);
	out[k++] = root;
	for (i = 0; i < k; i++)
		for (j = 0; j < n && k < max; j++)
			if (all[j].parent == out[i]) out[k++] = all[j].pid;
	return k;
}

static void tree_signal(pid_t root, int sig)
{
	pid_t p[MAX_TREE];
	int   n = tree(root, p, MAX_TREE), i;

	for (i = 0; i < n; i++) kill(p[i], sig);
}

/* The menu stops the group that plays while it is up. The processes of the
 * tree that are stopped, into `out`; then all of them go on, for an ask. */
static int stopped_take(pid_t root, pid_t *out)
{
	pid_t all[MAX_TREE];
	int   n = tree(root, all, MAX_TREE), k = 0, i;

	for (i = 0; i < n; i++) {
		char  path[64], line[512], *p, state = 0;
		FILE *f;

		snprintf(path, sizeof path, "/proc/%d/stat", (int)all[i]);
		if (!(f = fopen(path, "re"))) continue;
		if (fgets(line, sizeof line, f) && (p = strrchr(line, ')'))) sscanf(p + 1, " %c", &state);
		fclose(f);
		if (state == 'T') out[k++] = all[i];
	}
	for (i = 0; i < n; i++) kill(all[i], SIGCONT);
	return k;
}

/* Stopped again, as the menu left them: the port did not let go */
static void stopped_again(const pid_t *p, int n)
{
	while (n-- > 0) kill(p[n], SIGSTOP);
}

/* The first process of a number space takes the others with it */
static void port_end(port *p)
{
	if (p->root > 0) {
		double end = now_ms() + TERM_MS;
		bool   gone = false;

		kill(p->root, SIGKILL);
		tree_signal(p->root, SIGKILL);
		/* Until it is gone: it is the first process of its number space, so
		 * its end is the end of all in it. Whoever starts next must not find
		 * the display still held by a program that is on its way out. */
		while (!gone && now_ms() < end) {
			pid_t r = waitpid(p->root, NULL, WNOHANG);

			gone = r == p->root || (r < 0 && errno == ECHILD && kill(p->root, 0) != 0);
			if (!gone) usleep(5000);
		}
		if (!gone) say("the port (process %d) was still there %d ms after it was ended", (int)p->root, TERM_MS);
	}
	if (p->to >= 0) close(p->to);
	if (p->from >= 0) close(p->from);
	p->root = 0;
	p->to = p->from = -1;
}

static void pid_note(void)
{
	char  tmp[1100];
	FILE *f;

	snprintf(tmp, sizeof tmp, "%s.tmp", g_pidfile);
	if (!(f = fopen(tmp, "we"))) return;
	fprintf(f, "%d\n", (int)g_cur.root);
	if (fclose(f) != 0 || rename(tmp, g_pidfile) != 0) unlink(tmp);
}

/* The process of the tree that has the number `inner` in the tree's own
 * number space, as numbered here: the last of its NSpid line */
static pid_t outer_pid(pid_t root, pid_t inner)
{
	pid_t p[MAX_TREE];
	int   n = tree(root, p, MAX_TREE), i;

	for (i = 0; i < n; i++) {
		char  path[64], line[256];
		FILE *f;
		int   last = 0;

		snprintf(path, sizeof path, "/proc/%d/status", (int)p[i]);
		if (!(f = fopen(path, "re"))) continue;
		while (fgets(line, sizeof line, f))
			if (!strncmp(line, "NSpid:", 6)) {
				char *w = strrchr(line, '\t');

				last = atoi(w ? w + 1 : line + 6);
				break;
			}
		fclose(f);
		if (last == inner) return p[i];
	}
	return 0;
}

/* It has presented a frame, and the process that did is still there */
/* "starting" is for a port that never drew a frame, also not before it was
 * saved: the caller may then give an older state to the next start. One
 * whose first program ended and whose next did not draw yet is asked, and
 * gives no answer. */
static bool port_ready(const port *p)
{
	return p->loaded || p->drew;
}

/* Whether a device is still held anywhere in the tree: CRIU refuses one, and
 * a driver's thread that stayed may not stop for it at all. Each goes to the
 * log by its name. */
static bool tree_holds(pid_t root)
{
	static const char *const dev[] = { "/dev/dri", "/dev/snd", "/dev/input", "/dev/uinput", "/dev/mali",
	                                   "/dev/pvr", "/dev/fb", "dmabuf", "sync_file", NULL };
	pid_t p[MAX_TREE];
	int   n = tree(root, p, MAX_TREE), i, k, bad = 0;

	for (i = 0; i < n; i++) {
		char path[300], link[400], line[600];
		struct dirent *e;
		ssize_t len;
		FILE *f;
		DIR  *d;

		snprintf(path, sizeof path, "/proc/%d/fd", (int)p[i]);
		if ((d = opendir(path))) {
			while ((e = readdir(d))) {
				if (e->d_name[0] == '.' || (len = readlinkat(dirfd(d), e->d_name, link, sizeof link - 1)) <= 0)
					continue;
				link[len] = '\0';
				for (k = 0; dev[k]; k++)
					if (strstr(link, dev[k])) {
						say("process %d holds %s (fd %s)", (int)p[i], link, e->d_name);
						bad++;
						break;
					}
			}
			closedir(d);
		}
		snprintf(path, sizeof path, "/proc/%d/maps", (int)p[i]);
		if ((f = fopen(path, "re"))) {
			while (fgets(line, sizeof line, f)) {
				line[strcspn(line, "\n")] = '\0';
				for (k = 0; dev[k]; k++)
					if (strstr(line, dev[k])) break;
				/* dmix's shared memory */
				if (dev[k] || strstr(line, "/SYSV")) {
					say("process %d maps %s", (int)p[i], strchr(line, '/') ? strchr(line, '/') : line);
					bad++;
				}
			}
			fclose(f);
		}
	}
	return bad > 0;
}

static size_t tree_resident(pid_t root)
{
	pid_t  p[MAX_TREE];
	int    n = tree(root, p, MAX_TREE), i;
	size_t sum = 0;

	for (i = 0; i < n; i++) {
		char  path[64];
		long  size, res;
		FILE *f;

		snprintf(path, sizeof path, "/proc/%d/statm", (int)p[i]);
		if (!(f = fopen(path, "re"))) continue;
		if (fscanf(f, "%ld %ld", &size, &res) == 2) sum += (size_t)res * (size_t)sysconf(_SC_PAGESIZE);
		fclose(f);
	}
	return sum;
}

/* ---- files open for writing only ------------------------------------ */

/* CRIU does not look at the size of a file that was open for writing only:
 * the script that starts a port makes its log new at each start, so the log
 * is never the size it was. Then the helper looks. Each such file of the
 * tree goes to the state with its size, but not the helper's own output and
 * errors, which a loaded tree gets from the helper again, and not a file
 * that has no name any more, which is in the images whole. */
static bool files_note(pid_t root)
{
	pid_t p[MAX_TREE];
	int   n = tree(root, p, MAX_TREE), i;
	struct stat own[2], st, at;
	bool  have[2] = { fstat(1, &own[0]) == 0, fstat(2, &own[1]) == 0 }, ok = true;
	char  path[1100];
	FILE *out;

	snprintf(path, sizeof path, "%s/" F_FILES, g_work);
	if (!(out = fopen(path, "we"))) return false;
	g_wronly_n = 0;
	for (i = 0; i < n; i++) {
		struct dirent *e;
		DIR *d;

		snprintf(path, sizeof path, "/proc/%d/fd", (int)p[i]);
		if (!(d = opendir(path))) continue;
		while ((e = readdir(d))) {
			char     link[1024], line[128];
			unsigned flags = 0;
			ssize_t  len;
			FILE    *f;

			if (e->d_name[0] == '.') continue;
			snprintf(path, sizeof path, "/proc/%d/fdinfo/%s", (int)p[i], e->d_name);
			if (!(f = fopen(path, "re"))) continue;
			while (fgets(line, sizeof line, f))
				if (sscanf(line, "flags: %o", &flags) == 1) break;
			fclose(f);
			if ((flags & O_ACCMODE) != O_WRONLY) continue;
			if (fstatat(dirfd(d), e->d_name, &st, 0) != 0 || !S_ISREG(st.st_mode)) continue;
			if ((have[0] && st.st_dev == own[0].st_dev && st.st_ino == own[0].st_ino) ||
			    (have[1] && st.st_dev == own[1].st_dev && st.st_ino == own[1].st_ino)) continue;
			if ((len = readlinkat(dirfd(d), e->d_name, link, sizeof link - 1)) <= 0) continue;
			link[len] = '\0';
			if (stat(link, &at) != 0 || at.st_dev != st.st_dev || at.st_ino != st.st_ino) continue;
			if (strchr(link, '\n')) { say("a file open for writing has a line end in its name"); ok = false; continue; }
			if (fprintf(out, "%lld %s\n", (long long)st.st_size, link) < 0) ok = false;
			if (g_wronly_n < 32) snprintf(g_wronly[g_wronly_n++], sizeof g_wronly[0], "%s", link);
		}
		closedir(d);
	}
	return fclose(out) == 0 && ok;
}

/* A text of the port, which nothing reads back: a .txt or a .log under the
 * folder the port's script is in */
static bool file_is_log(const char *path)
{
	char   dir[1024];
	size_t n, len = strlen(path);
	const char *s = strrchr(g_script, '/');

	snprintf(dir, sizeof dir, "%.*s", s ? (int)(s - g_script + 1) : 0, g_script);
	n = strlen(dir);
	if (n == 0 || strncmp(path, dir, n) != 0 || len < 5) return false;
	return !strcmp(path + len - 4, ".txt") || !strcmp(path + len - 4, ".log");
}

/* Each file the state's tree had open for writing only is the size it was,
 * or it is a log. NULL, or the CODE; the log names the file. */
static const char *files_check(const char *work)
{
	char  path[1100], line[1200];
	const char *no = NULL;
	FILE *f;

	snprintf(path, sizeof path, "%s/" F_FILES, work);
	if (!(f = fopen(path, "re"))) { say("the state has no list of files"); return "damaged"; }
	while (fgets(line, sizeof line, f)) {
		struct stat st;
		long long   size;
		char       *name = strchr(line, ' ');

		line[strcspn(line, "\n")] = '\0';
		if (!name || sscanf(line, "%lld", &size) != 1) { no = "damaged"; break; }
		name++;
		if (stat(name, &st) == 0 && (long long)st.st_size == size) continue;
		if (file_is_log(name)) continue;
		say("%s is not as the state left it (%lld bytes then)", name, size);
		no = "failed";
	}
	fclose(f);
	return no;
}

/* ---- what the script mounted ---------------------------------------- */

/* A port's script may mount things before the game starts: a runtime's
 * squashfs through a loop device, a folder of the card bound into $HOME. The
 * tree's files are on them, and after a restart they are not there. So a
 * state says what was mounted since the helper started, and the helper makes
 * it again before a tree is made from the state. */
typedef struct {
	int      id;
	unsigned maj, min;
	bool     ro;
	char     root[512], at[512], type[32], src[512];
} mnt;

static int g_base[MAX_MOUNTS], g_base_n;   /* the mounts that were there at the start */
static char g_made[MAX_MOUNTS][512];       /* the ones the helper made, to take away again */
static int  g_made_n;

/* mountinfo writes a space, a tab, a line end and a "\" as \ooo */
static void mnt_plain(char *t)
{
	char *o = t;

	for (; *t; t++) {
		if (t[0] == '\\' && t[1] >= '0' && t[1] <= '3' && t[2] >= '0' && t[2] <= '7' && t[3] >= '0' && t[3] <= '7') {
			*o++ = (char)(((t[1] - '0') << 6) | ((t[2] - '0') << 3) | (t[3] - '0'));
			t += 3;
		} else *o++ = *t;
	}
	*o = '\0';
}

static int mounts_now(mnt *m, int max)
{
	char  line[2400], opts[256];
	int   n = 0, parent;
	FILE *f = fopen("/proc/self/mountinfo", "re");

	if (!f) return -1;
	while (n < max && fgets(line, sizeof line, f)) {
		char *sep = strstr(line, " - ");

		memset(&m[n], 0, sizeof m[n]);
		if (!sep || sscanf(line, "%d %d %u:%u %511s %511s %255s", &m[n].id, &parent, &m[n].maj, &m[n].min,
		                   m[n].root, m[n].at, opts) != 7 ||
		    sscanf(sep + 3, "%31s %511s", m[n].type, m[n].src) != 2) continue;
		m[n].ro = !strncmp(opts, "ro", 2) && (opts[2] == ',' || !opts[2]);
		mnt_plain(m[n].root);
		mnt_plain(m[n].at);
		mnt_plain(m[n].src);
		n++;
	}
	fclose(f);
	return n;
}

static void mounts_base(void)
{
	static mnt m[MAX_MOUNTS];
	int n = mounts_now(m, MAX_MOUNTS), i;

	for (g_base_n = 0, i = 0; i < n; i++) g_base[g_base_n++] = m[i].id;
}

static bool mount_is_base(int id)
{
	int i;

	for (i = 0; i < g_base_n; i++)
		if (g_base[i] == id) return true;
	return false;
}

/* The file a loop device shows, when it shows the whole of it */
static bool loop_file(const char *dev, char *file, size_t n)
{
	char path[1100], off[32] = "";
	const char *name = strrchr(dev, '/');
	FILE *f;
	bool  ok;

	snprintf(path, sizeof path, "/sys/block/%s/loop/offset", name ? name + 1 : dev);
	if (!(f = fopen(path, "re"))) return false;
	ok = fgets(off, sizeof off, f) && atoll(off) == 0;
	fclose(f);
	if (!ok) return false;
	snprintf(path, sizeof path, "/sys/block/%s/loop/backing_file", name ? name + 1 : dev);
	if (!(f = fopen(path, "re"))) return false;
	ok = fgets(file, (int)n, f) != NULL;
	fclose(f);
	if (ok) file[strcspn(file, "\n")] = '\0';
	return ok && file[0] == '/';
}

static bool has_tab(const char *t) { return strchr(t, '\t') || strchr(t, '\n'); }

/* What mount `i` is: 'l', a loop device that shows the whole of the file
 * `from`; 'b', a part of something that is mounted elsewhere, at `from`;
 * 'o', what the helper cannot make again. */
static char mount_kind(const mnt *m, int n, int i, char *from, size_t len_from)
{
	int j, best = -1;

	from[0] = '\0';
	if (has_tab(m[i].at)) return 'o';
	if (!strncmp(m[i].src, "/dev/loop", 9))
		return !strcmp(m[i].root, "/") && loop_file(m[i].src, from, len_from) && !has_tab(from) ? 'l' : 'o';
	/* The mount whose own root is the longest start of this one's */
	for (j = 0; j < n; j++) {
		size_t len = strlen(m[j].root);

		if (j == i || m[j].maj != m[i].maj || m[j].min != m[i].min) continue;
		if (strcmp(m[j].root, "/") && (strncmp(m[i].root, m[j].root, len) || (m[i].root[len] && m[i].root[len] != '/')))
			continue;
		if (best < 0 || len > strlen(m[best].root)) best = j;
	}
	if (best < 0) return 'o';
	snprintf(from, len_from, "%s%s", strcmp(m[best].at, "/") ? m[best].at : "",
	         m[i].root + (strcmp(m[best].root, "/") ? strlen(m[best].root) : 0));
	if (!from[0]) snprintf(from, len_from, "/");
	return has_tab(from) ? 'o' : 'b';
}

/* One line for each mount that came since the start, in the order they came,
 * with tabs between:
 *   loop TYPE ro|rw FILE AT     bind ro|rw FROM AT
 * to `out`, when there is one. False: a mount is there that no restart can
 * make again, so no state is made that could not come back. */
static bool mounts_list(FILE *out)
{
	static mnt m[MAX_MOUNTS];
	char from[1100];
	int  n = mounts_now(m, MAX_MOUNTS), i;
	bool ok = n >= 0;

	for (i = 0; i < n; i++) {
		if (mount_is_base(m[i].id)) continue;
		switch (mount_kind(m, n, i, from, sizeof from)) {
		case 'l':
			if (out && fprintf(out, "loop\t%s\t%s\t%s\t%s\n", m[i].type, m[i].ro ? "ro" : "rw", from, m[i].at) < 0) ok = false;
			break;
		case 'b':
			if (out && fprintf(out, "bind\t%s\t%s\t%s\n", m[i].ro ? "ro" : "rw", from, m[i].at) < 0) ok = false;
			break;
		default:
			say("%s (%s) is mounted and no restart can make it again", m[i].at, m[i].type);
			ok = false;
		}
	}
	return ok;
}

static bool mounts_note(void)
{
	char  path[1100];
	FILE *out;
	bool  ok;

	snprintf(path, sizeof path, "%s/" F_MOUNTS, g_work);
	if (!(out = fopen(path, "we"))) return false;
	ok = mounts_list(out);
	return fclose(out) == 0 && ok;
}

static void mounts_undo(void)
{
	while (g_made_n > 0) umount2(g_made[--g_made_n], MNT_DETACH);
}

static bool mount_loop(const char *type, bool ro, const char *file, const char *at)
{
	struct loop_info64 info = { .lo_flags = LO_FLAGS_AUTOCLEAR | (ro ? LO_FLAGS_READ_ONLY : 0) };
	char dev[64];
	int  ctl = open("/dev/loop-control", O_RDWR | O_CLOEXEC), num, fd = -1, lo = -1;
	bool ok = false;

	if (ctl < 0) return false;
	num = ioctl(ctl, LOOP_CTL_GET_FREE);
	close(ctl);
	if (num < 0) return false;
	snprintf(dev, sizeof dev, "/dev/loop%d", num);
	fd = open(file, (ro ? O_RDONLY : O_RDWR) | O_CLOEXEC);
	lo = open(dev, (ro ? O_RDONLY : O_RDWR) | O_CLOEXEC);
	if (fd >= 0 && lo >= 0 && ioctl(lo, LOOP_SET_FD, fd) == 0) {
		/* It frees itself with the last close: here, or at the unmount */
		ok = ioctl(lo, LOOP_SET_STATUS64, &info) == 0 && mount(dev, at, type, ro ? MS_RDONLY : 0, NULL) == 0;
		if (!ok) ioctl(lo, LOOP_CLR_FD, 0);
	}
	if (fd >= 0) close(fd);
	if (lo >= 0) close(lo);
	return ok;
}

/* What the state's script had mounted and is not there now, made again.
 * NULL, or the CODE; then nothing of it is left. */
static const char *mounts_make(const char *work)
{
	static mnt m[MAX_MOUNTS];
	char  path[1100], line[2400], from[1100];
	int   n = mounts_now(m, MAX_MOUNTS), i, at;
	const char *no = NULL;
	FILE *f;

	snprintf(path, sizeof path, "%s/" F_MOUNTS, work);
	if (!(f = fopen(path, "re"))) { say("the state has no list of mounts"); return "damaged"; }
	while (!no && fgets(line, sizeof line, f)) {
		char *v[5] = { 0 }, *t = line;
		int   k = 0;
		bool  ro, ok;

		line[strcspn(line, "\n")] = '\0';
		for (v[k++] = t; k < 5 && (t = strchr(t, '\t')); v[k++] = t) *t++ = '\0';
		if (k < 3) { no = "damaged"; break; }
		/* What is on top at that place now. The port that runs may have it:
		 * then it must be the same thing, and nothing goes over another */
		for (at = -1, i = 0; i < n; i++)
			if (!strcmp(m[i].at, v[k - 1])) at = i;
		if (at >= 0 && !mount_is_base(m[at].id)) {
			char kind = mount_kind(m, n, at, from, sizeof from);

			if (kind == (v[0][0] == 'l' ? 'l' : 'b') && k >= 4 && !strcmp(from, v[k - 2])) continue;
			say("%s has %s mounted, not %s as in the state", v[k - 1], from[0] ? from : m[at].type, k >= 4 ? v[k - 2] : "?");
			no = "failed";
			break;
		}
		if (g_made_n == MAX_MOUNTS) { no = "failed"; break; }
		if (!strcmp(v[0], "loop") && k == 5) {
			ro = !strcmp(v[2], "ro");
			ok = mount_loop(v[1], ro, v[3], v[4]);
		} else if (!strcmp(v[0], "bind") && k == 4) {
			ro = !strcmp(v[1], "ro");
			ok = mount(v[2], v[3], NULL, MS_BIND, NULL) == 0;
			if (ok && ro && mount(NULL, v[3], NULL, MS_BIND | MS_REMOUNT | MS_RDONLY, NULL) != 0) {
				umount2(v[3], MNT_DETACH);
				ok = false;
			}
		} else {
			say("%s was mounted (%s) and cannot be made again", v[k - 1], v[1]);
			no = "failed";
			break;
		}
		if (!ok) {
			say("%s could not be mounted again: %s", v[k - 1], strerror(errno));
			no = "failed";
			break;
		}
		snprintf(g_made[g_made_n++], sizeof g_made[0], "%s", v[k - 1]);
	}
	fclose(f);
	if (no) mounts_undo();
	return no;
}

/* ---- gptokeyb ------------------------------------------------------- */

/* gptokeyb holds uinput, which CRIU cannot save. So the tree's own is ended
 * before the first save, and the helper starts it again, outside the tree,
 * with the folder, command line and environment it had; a state carries
 * them, for the load that has no script to start it. */
static char *slurp(const char *path, size_t *n)
{
	size_t cap = 1 << 16, len = 0;
	char  *b = malloc(cap);
	ssize_t r;
	int    fd = open(path, O_RDONLY | O_CLOEXEC);

	if (fd < 0 || !b) { if (fd >= 0) close(fd); free(b); return NULL; }
	while ((r = read(fd, b + len, cap - len - 1)) > 0) {
		len += (size_t)r;
		if (cap - len < 2 && !(b = realloc(b, cap *= 2))) { close(fd); return NULL; }
	}
	close(fd);
	b[len] = '\0';
	*n = len;
	return b;
}

static pid_t keys_find(pid_t root)
{
	pid_t p[MAX_TREE];
	int   n = tree(root, p, MAX_TREE), i;

	for (i = 1; i < n; i++) {
		char  path[64], name[32] = "";
		FILE *f;

		snprintf(path, sizeof path, "/proc/%d/comm", (int)p[i]);
		if ((f = fopen(path, "re"))) {
			if (!fgets(name, sizeof name, f)) name[0] = '\0';
			fclose(f);
		}
		if (!strncmp(name, "gptokeyb", 8)) return p[i];
	}
	return 0;
}

/* The line: the folder, a NUL, the arguments each with its NUL, one more
 * NUL, the environment each with its NUL */
static bool keys_read(pid_t pid)
{
	char   path[64], cwd[1024], *args, *env, *b;
	size_t na = 0, ne = 0, nc;
	ssize_t r;

	snprintf(path, sizeof path, "/proc/%d/cwd", (int)pid);
	if ((r = readlink(path, cwd, sizeof cwd - 1)) <= 0) return false;
	cwd[r] = '\0';
	nc = (size_t)r + 1;
	snprintf(path, sizeof path, "/proc/%d/cmdline", (int)pid);
	args = slurp(path, &na);
	snprintf(path, sizeof path, "/proc/%d/environ", (int)pid);
	env = slurp(path, &ne);
	if (!args || !na || !env || !(b = malloc(nc + na + 1 + ne + 1))) { free(args); free(env); return false; }
	memcpy(b, cwd, nc);
	memcpy(b + nc, args, na);
	b[nc + na] = '\0';
	memcpy(b + nc + na + 1, env, ne);
	b[nc + na + 1 + ne] = '\0';
	free(args);
	free(env);
	free(g_keys_line);
	g_keys_line = b;
	g_keys_n = nc + na + 1 + ne;
	return true;
}

static void keys_stop(pid_t pid, bool ours)
{
	int i;

	if (pid <= 0) return;
	kill(pid, SIGTERM);
	kill(pid, SIGCONT);
	for (i = 0; i < 100; i++) {
		if (ours ? waitpid(pid, NULL, WNOHANG) == pid : kill(pid, 0) != 0) return;
		/* A parent that is stopped does not collect it: gone is enough */
		if (!ours) {
			char  path[64], st = 0;
			FILE *f;

			snprintf(path, sizeof path, "/proc/%d/stat", (int)pid);
			if (!(f = fopen(path, "re"))) return;
			if (fscanf(f, "%*d %*[^)]) %c", &st) != 1) st = 0;
			fclose(f);
			if (st == 'Z') return;
		}
		usleep(20000);
	}
	kill(pid, SIGKILL);
	if (ours) waitpid(pid, NULL, 0);
}

static void keys_start(void)
{
	char *av[64], *ev[512], *p, *end;
	int   na = 0, ne = 0;
	pid_t pid;

	if (!g_keys_line || g_keys > 0) return;
	end = g_keys_line + g_keys_n;
	for (p = g_keys_line + strlen(g_keys_line) + 1; p < end && *p && na < 63; p += strlen(p) + 1) av[na++] = p;
	av[na] = NULL;
	for (p++; p < end && *p && ne < 511; p += strlen(p) + 1) ev[ne++] = p;
	ev[ne] = NULL;
	if (!na) return;
	if ((pid = fork()) == 0) {
		sigset_t none;

		sigemptyset(&none);
		sigprocmask(SIG_SETMASK, &none, NULL);
		if (chdir(g_keys_line) != 0) _exit(126);
		execve(av[0], av, ev);
		execvpe(av[0], av, ev);
		_exit(127);
	}
	if (pid > 0) g_keys = pid;
	else say("gptokeyb could not be started: %s", strerror(errno));
}

static bool keys_file(bool write)
{
	char path[1100];
	FILE *f;

	snprintf(path, sizeof path, "%s/" F_KEYS, g_work);
	if (write) {
		if (!g_keys_line) return true;
		if (!(f = fopen(path, "we"))) return false;
		fwrite(g_keys_line, 1, g_keys_n, f);
		return fclose(f) == 0;
	}
	free(g_keys_line);
	g_keys_line = slurp(path, &g_keys_n);
	if (g_keys_line && !g_keys_n) { free(g_keys_line); g_keys_line = NULL; }
	return true;
}

/* ---- the port's SDL2 ------------------------------------------------ */

/* A line from the port, without its end. 1; 0 when none came in `ms`; -1
 * when the port's side is closed. "ready" is taken here and is no answer. */
static int gate_line(port *p, char *out, size_t n, int ms)
{
	double end = now_ms() + ms;
	size_t k = 0;

	for (;;) {
		struct pollfd pf = { p->from, POLLIN, 0 };
		int  left = (int)(end - now_ms()), r;
		char c;

		if (left < 0) left = 0;
		r = poll(&pf, 1, left);
		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) return 0;
		if (read(p->from, &c, 1) != 1) return -1;
		if (c != '\n') { if (k + 1 < n) out[k++] = c; continue; }
		out[k] = '\0';
		if (strncmp(out, "ready", 5) != 0) return 1;
		p->drawer = outer_pid(p->root, atoi(out + 5));
		p->drew = true;
		k = 0;
	}
}

/* The CODE of "no CODE words" or "lost CODE words"; the words go to the log */
static const char *code_of(const char *ans, char *code, size_t n)
{
	const char *p = strchr(ans, ' ');
	size_t k;

	if (!p) return "failed";
	p++;
	k = strcspn(p, " ");
	if (!k || k >= n) return "failed";
	memcpy(code, p, k);
	code[k] = '\0';
	if (p[k]) say("the port says: %s", p);
	return code;
}

/* The answers still owed, as far as they come in `ms`: 1 when none is owed
 * any more, 0, -1 for a port that is gone. The port that says late that it
 * let go waits like any other for the socket's "goon": the menu may still
 * have the display. A late "lost" is kept for that "goon" too. */
static int gate_settle(port *p, int ms)
{
	char ans[256];
	int  r;

	while (p->owed != OWED_NONE) {
		if ((r = gate_line(p, ans, sizeof ans, ms)) <= 0) return r;
		if (p->owed == OWED_LETGO && !strncmp(ans, "gone", 4)) {
			if (p->go) {
				/* The caller has said "goon" for this already, and has its
				 * display no more: nobody else would tell the port */
				p->go = false;
				if (p->to < 0 || dprintf(p->to, "goon\n") < 0) return -1;
				p->owed = OWED_BACK;
				continue;
			}
			p->gone = true;
		}
		if (p->owed == OWED_BACK && strcmp(ans, "back") != 0) {
			char code[32];

			snprintf(p->lost, sizeof p->lost, "%s", code_of(ans, code, sizeof code));
			say("the port did not take its devices back: %s", p->lost);
		}
		p->owed = OWED_NONE;
	}
	return 1;
}

/* An ask and its answer: 1, 0 for none in `ms`, -1 for a port that is gone.
 * After none the answer is still on its way, and nothing new is asked until
 * it came. */
static int gate_ask(port *p, const char *ask, char *ans, size_t n, int ms)
{
	int r;

	if (p->to < 0) return -1;
	if ((r = gate_settle(p, 0)) <= 0) return r;
	if (dprintf(p->to, "%s\n", ask) < 0) return -1;
	p->go = false;
	if ((r = gate_line(p, ans, n, ms)) == 0)
		p->owed = !strncmp(ask, "letgo", 5) ? OWED_LETGO : !strcmp(ask, "goon") ? OWED_BACK : OWED_PLAIN;
	return r;
}

/* ---- the start ------------------------------------------------------ */

static bool pipes_new(int *port_r, int *port_w, port *p)
{
	int rq[2], an[2];

	if (pipe(rq)) return false;
	if (pipe(an)) { close(rq[0]); close(rq[1]); return false; }
	fcntl(rq[1], F_SETFD, FD_CLOEXEC);
	fcntl(an[0], F_SETFD, FD_CLOEXEC);
	*port_r = rq[0];
	*port_w = an[1];
	p->to = rq[1];
	p->from = an[0];
	return true;
}

/* A child that is the first process of a number space and a clock space of
 * its own; of a number space alone on a kernel from before clock spaces
 * (5.6), where the clock of a loaded port is put right another way. */
static pid_t first_process(void)
{
	struct { uint64_t flags, pidfd, child_tid, parent_tid, exit_signal, stack, stack_size, tls; } a;
	pid_t pid;

	memset(&a, 0, sizeof a);
	a.flags = CLONE_NEWPID | CLONE_NEWTIME;
	a.exit_signal = SIGCHLD;
	pid = (pid_t)syscall(SYS_clone3, &a, sizeof a);
	if (pid >= 0 || (errno != ENOSYS && errno != EINVAL)) return pid;
	return (pid_t)syscall(SYS_clone, (unsigned long)(CLONE_NEWPID | SIGCHLD), 0UL, 0UL, 0UL, 0UL);
}

static bool port_start(char **cmd)
{
	int   r, w;
	char  fds[32];
	pid_t pid;

	if (!pipes_new(&r, &w, &g_cur)) return false;
	snprintf(fds, sizeof fds, "%d,%d", r, w);
	if ((pid = first_process()) < 0) {
		say("no process number space: %s", strerror(errno));
		close(r);
		close(w);
		return false;
	}
	if (!pid) {
		sigset_t none;

		sigemptyset(&none);
		sigprocmask(SIG_SETMASK, &none, NULL);
		/* The helper is gone: so is the port. launch.sh's kill reaches it so */
		prctl(PR_SET_PDEATHSIG, SIGKILL);
		setsid();
		/* No mounts of its own here: the port has its namespace from portroot,
		 * which the helper runs in too, so CRIU leaves the mounts alone. And
		 * /proc stays the system's, which CRIU reads: a script's pidof still
		 * says rightly whether a program runs. */
		setenv("ZY_STATE_FDS", fds, 1);
		/* Mono's shared area is a file in /dev/shm no load finds again */
		setenv("MONO_DISABLE_SHARED_AREA", "1", 1);
		execv(cmd[0], cmd);
		dprintf(2, "portstate: %s: %s\n", cmd[0], strerror(errno));
		_exit(127);
	}
	close(r);
	close(w);
	g_cur.root = pid;
	pid_note();
	return true;
}

/* ---- CRIU ----------------------------------------------------------- */

/* CRIU, run to its end: 0 when it worked. Its words are in `log` in `dir`;
 * its errors go on to this log. */
static int criu(char *const av[], const char *dir, const char *log)
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t at;
	sigset_t none;
	char  path[1100], line[512];
	pid_t pid;
	int   st = -1, rc;
	FILE *f;

	sigemptyset(&none);
	posix_spawnattr_init(&at);
	posix_spawnattr_setsigmask(&at, &none);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK);
	posix_spawn_file_actions_init(&fa);
	rc = posix_spawn(&pid, av[0], &fa, &at, av, environ);
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&at);
	if (rc) {
		say("%s: %s", av[0], strerror(rc));
		return -1;
	}
	while (waitpid(pid, &st, 0) < 0)
		if (errno != EINTR) return -1;
	rc = WIFEXITED(st) ? WEXITSTATUS(st) : -1;
	if (rc) {
		snprintf(path, sizeof path, "%s/%s", dir, log);
		if ((f = fopen(path, "re"))) {
			while (fgets(line, sizeof line, f)) {
				line[strcspn(line, "\n")] = '\0';
				if (strstr(line, "Error")) say("criu: %s", line);
			}
			fclose(f);
		}
	}
	return rc;
}

static bool link_of(int fd, char *out, size_t n)
{
	char    path[64];
	ssize_t r;

	snprintf(path, sizeof path, "/proc/self/fd/%d", fd);
	if ((r = readlink(path, out, n - 1)) <= 0) return false;
	out[r] = '\0';
	return true;
}

/* The tree's ways out, as they are named now: the helper's own input, output
 * and errors, which every process of the tree got, and the two pipes */
static bool links_write(const port *p)
{
	char  path[1100], link[1024];
	int   fds[5] = { 0, 1, 2, p->to, p->from }, i;
	FILE *f;
	bool  ok = true;

	snprintf(path, sizeof path, "%s/" F_LINKS, g_work);
	if (!(f = fopen(path, "we"))) return false;
	for (i = 0; i < 5 && ok; i++) {
		if (!link_of(fds[i], link, sizeof link)) strcpy(link, "/dev/null");
		ok = fprintf(f, "%s\n", link) > 0;
	}
	return fclose(f) == 0 && ok;
}

static bool dump(port *p)
{
	char pid[16];

	snprintf(pid, sizeof pid, "%d", (int)p->root);
	/* Left stopped: what is beside the images is of the same moment */
	return criu((char *[]){ (char *)procstates_criu(), "dump", "-t", pid, "-D", (char *)g_work, "-o", "dump.log",
	                        "--leave-stopped", NO_GROUPS, NULL }, g_work, "dump.log") == 0;
}

/* The state in the work folder made a tree again, on new pipes, let go as
 * it was saved. False: nothing was made. */
static bool restore(port *p)
{
	char  link[5][1024], arg[5][1100], path[1100], *av[32];
	int   fds[5], r = -1, w = -1, i, j, n = 0;
	pid_t pid = 0;
	FILE *f;

	snprintf(path, sizeof path, "%s/" F_LINKS, g_work);
	if (!(f = fopen(path, "re"))) return false;
	for (i = 0; i < 5; i++) {
		if (!fgets(link[i], sizeof link[i], f)) break;
		link[i][strcspn(link[i], "\n")] = '\0';
	}
	fclose(f);
	p->to = p->from = -1;
	if (i < 5 || !pipes_new(&r, &w, p)) return false;
	fds[0] = 0; fds[1] = 1; fds[2] = 2; fds[3] = r; fds[4] = w;
	snprintf(path, sizeof path, "%s/pid", g_work);
	unlink(path);
	av[n++] = (char *)procstates_criu();
	av[n++] = "restore"; av[n++] = "-D"; av[n++] = (char *)g_work; av[n++] = "-o"; av[n++] = "restore.log";
	av[n++] = "--restore-detached"; av[n++] = "--restore-sibling"; av[n++] = "--pidfile"; av[n++] = path;
	av[n++] = NO_GROUPS;
	for (i = 0; i < 5; i++) {
		/* One name once: the output and the errors are often one pipe. And
		 * what every system has needs no hand */
		for (j = 0; j < i && strcmp(link[i], link[j]); j++) {}
		if (j < i || !strcmp(link[i], "/dev/null")) continue;
		/* A pipe by its own name, a file by its path without the first "/" */
		snprintf(arg[i], sizeof arg[i], "fd[%d]:%s", fds[i], link[i] + (link[i][0] == '/'));
		av[n++] = "--inherit-fd";
		av[n++] = arg[i];
	}
	av[n] = NULL;
	if (criu(av, g_work, "restore.log") == 0 && (f = fopen(path, "re"))) {
		if (fscanf(f, "%d", &pid) != 1) pid = 0;
		fclose(f);
	}
	close(r);
	close(w);
	if (pid <= 0) {
		close(p->to);
		close(p->from);
		p->to = p->from = -1;
		return false;
	}
	p->root = pid;
	p->loaded = p->gone = true;
	return true;
}

/* ---- the store ------------------------------------------------------ */

/* This system's build, which a state is of: CRIU makes a program again only
 * over the libraries it had */
static const char *system_build(void)
{
	static char v[32];
	const char *e = getenv("PORTSTATE_SYSTEM");
	char  line[256];
	FILE *f;

	if (v[0]) return v;
	if (e && e[0]) { snprintf(v, sizeof v, "%.31s", e); return v; }
	if ((f = fopen("/etc/os-release", "re"))) {
		while (fgets(line, sizeof line, f))
			if (!strncmp(line, "VERSION_ID=", 11)) {
				char *p = line + 11;

				p[strcspn(p, "\n")] = '\0';
				if (*p == '"') { p++; p[strcspn(p, "\"")] = '\0'; }
				/* The state's version field holds 31 characters */
				snprintf(v, sizeof v, "%.31s", p);
			}
		fclose(f);
	}
	if (!v[0]) strcpy(v, "?");
	return v;
}

static bool key_get(uint8_t key[SK_KEY])
{
	if (sk_key(getenv("DIATOM_STATE_KEY"), key)) return true;
	say("no key for this card's states (DIATOM_STATE_KEY)");
	return false;
}

static void parent_of(const char *path, char *dir, size_t n)
{
	const char *s = strrchr(path, '/');

	if (!s) snprintf(dir, n, ".");
	else snprintf(dir, n, "%.*s", s == path ? 1 : (int)(s - path), path);
}

static const char *base_of(const char *path)
{
	const char *s = strrchr(path, '/');

	return s ? s + 1 : path;
}

/* On FAT and exFAT a rename that the power cut off can leave two names on
 * one data: writing over one of them, or removing it, then takes the
 * other's data (src/leftover.h). So every file the helper writes beside
 * another and renames over it goes through these two.
 *
 * `beside` (in `path`'s folder) free to be written: gone, or kept aside when
 * it may be `path`'s own data. False: it stays, and is not to be written. */
static bool beside_clear(const char *beside, const char *path)
{
	char dir[1024];
	int  d, r;

	parent_of(path, dir, sizeof dir);
	if ((d = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) < 0) return false;
	r = leftover_drop_at(d, base_of(beside), d, base_of(path));
	close(d);
	if (r != 0) say("%s is left as it is: it may hold the data of %s", beside, path);
	return r == 0;
}

/* `beside`, whole on the card, into `path`'s place, written out. 0; 1 when
 * it is renamed and that is not on the card yet; -1 when `path` is as it was. */
static int beside_into(const char *beside, const char *path)
{
	char dir[1024];
	int  d, r;

	parent_of(path, dir, sizeof dir);
	if ((d = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) < 0) return -1;
	r = leftover_apart_at(d, base_of(path));
	close(d);
	if (r < 0) { say("%s cannot be replaced: it is not known whether it shares its data", path); return -1; }
	r = safe_rename(beside, path);
	return r == SAFEMOVE_DONE ? 0 : r == SAFEMOVE_NOT ? -1 : 1;
}

static bool text_file(const char *work, const char *name, char *text, size_t n, bool write)
{
	char  path[1100];
	FILE *f;
	bool  ok;

	snprintf(path, sizeof path, "%s/%s", work, name);
	if (!(f = fopen(path, write ? "we" : "re"))) return false;
	if (write) ok = fputs(text, f) >= 0;
	else {
		ok = fgets(text, (int)n, f) != NULL;
		if (ok) text[strcspn(text, "\n")] = '\0';
	}
	return fclose(f) == 0 && ok;
}

static size_t folder_bytes(const char *dir)
{
	struct dirent *e;
	struct stat st;
	size_t sum = 0;
	DIR *d = opendir(dir);

	if (!d) return 0;
	while ((e = readdir(d)))
		if (!fstatat(dirfd(d), e->d_name, &st, 0) && S_ISREG(st.st_mode)) sum += (size_t)st.st_size;
	closedir(d);
	return sum;
}

static size_t memory_free(void)
{
	char   line[128];
	size_t kb = 0;
	FILE  *f = fopen("/proc/meminfo", "re");

	if (!f) return (size_t)-1;
	while (fgets(line, sizeof line, f))
		if (sscanf(line, "MemAvailable: %zu", &kb) == 1) break;
	fclose(f);
	return kb * 1024;
}

/* What a power cut in a save left in `dir`: the script's own
 * "NAME.SLOT.state.tmp", as large as a state */
static void tmp_clean(const char *dir)
{
	const char *name = strrchr(g_script, '/');
	char   found[64][256];
	struct dirent *e;
	size_t k;
	int    n_found = 0, i;
	DIR   *d = opendir(dir);

	if (!d) return;
	name = name ? name + 1 : g_script;
	k = strlen(name);
	/* Listed first: the folder is not changed while it is read */
	while ((e = readdir(d)) && n_found < 64) {
		size_t n = strlen(e->d_name);

		if (n < k + 11 || n >= sizeof found[0] || strncmp(e->d_name, name, k) || e->d_name[k] != '.' ||
		    strcmp(e->d_name + n - 10, ".state.tmp") != 0) continue;
		strcpy(found[n_found++], e->d_name);
	}
	for (i = 0; i < n_found; i++) {
		char state[256];

		/* Its state's name: the power may have gone inside the rename, and
		 * then this name can be that state's own data */
		snprintf(state, sizeof state, "%.*s", (int)strlen(found[i]) - 4, found[i]);
		if (leftover_drop_at(dirfd(d), found[i], dirfd(d), state) == 0)
			say("%s/%s, what a save that was cut left, is out of the way", dir, found[i]);
	}
	closedir(d);
}

/* The work folder as the state at `path`: written beside, synced, renamed,
 * and the folder's names synced, so "saved" is true after a power cut */
static uint64_t g_play_sec, g_play_nr;   /* what the caller notes with this save; 0 for none */

static bool state_write(const char *path, size_t *bytes)
{
	uint8_t mark[SF_SAVEMARK] = { 'D', 'S', 'R', 'M' }, key[SK_KEY];
	char    tmp[1300];
	struct stat st;
	size_t  raw;
	int     i;

	/* The caller's two numbers in the mark, which the state's signature
	 * covers: bytes 8 to 15 and 16 to 23, the low byte first */
	_Static_assert(SF_SAVEMARK >= 24, "the save mark holds two numbers after its name");
	for (i = 0; i < 8; i++) {
		mark[8 + i] = (uint8_t)(g_play_sec >> (8 * i));
		mark[16 + i] = (uint8_t)(g_play_nr >> (8 * i));
	}
	snprintf(tmp, sizeof tmp, "%s.tmp", path);
	if (!beside_clear(tmp, path)) return false;
	if (!key_get(key) || !pf_write(tmp, g_work, CORE_NAME, system_build(), mark, key, &raw)) {
		unlink(tmp);
		return false;
	}
	if ((i = beside_into(tmp, path)) < 0) {
		unlink(tmp);
		return false;
	}
	/* From here the state at `path` is the new one, and the one before is gone */
	if (i > 0) say("%s is saved, but its new name was not written out: %s", path, strerror(errno));
	*bytes = stat(path, &st) ? 0 : (size_t)st.st_size;
	return true;
}

/* The state at `path` into the work folder. NULL, or the CODE why not. */
static const char *state_read(const char *path, const char *work)
{
	uint8_t key[SK_KEY];
	char    name[64] = "", version[32] = "", script[1024] = "";
	sf_error e;

	if (!key_get(key)) return "failed";
	if (!pf_folder_new(work)) { say("no folder %s: %s", work, strerror(errno)); return "failed"; }
	e = pf_read(path, work, key, name, version);
	if (e == SF_FOREIGN) return "foreign";
	if (e != SF_OK) { say("%s: %s", path, sf_error_text(e)); return "damaged"; }
	if (strcmp(name, CORE_NAME) != 0) { say("%s is a state of %s, not of a port", path, name); return "damaged"; }
	if (strcmp(version, system_build()) != 0) {
		say("%s is of system %s; this is %s", path, version, system_build());
		return "system";
	}
	if (!text_file(work, F_PORT, script, sizeof script, false) || strcmp(script, g_script) != 0) {
		say("%s is a state of %s, not of %s", path, script, g_script);
		return "damaged";
	}
	if (memory_free() < folder_bytes(work)) return "memory";
	return NULL;
}

/* The script is on the list of ports that were tried with states */
static bool listed(void)
{
	const char *list = getenv("PORTSTATE_LIST"), *name = strrchr(g_script, '/');
	char  line[512];
	bool  hit = false;
	FILE *f;

	name = name ? name + 1 : g_script;
	if (!list || !list[0] || !(f = fopen(list, "re"))) return false;
	while (!hit && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = '\0';
		hit = line[0] && line[0] != '#' && !strcmp(line, name);
	}
	fclose(f);
	return hit;
}

/* ---- the port's own save files -------------------------------------- */

/* A state is the game's memory. The files that the game wrote must be of
 * the same moment, or a load leaves newer save files beside an older game.
 * So each state carries the files that changed since the port started, from
 * the port's own folders ("roots"): no logs, no states, 64 MB at most. A
 * load puts them back, each written beside and renamed. Nothing is ever
 * deleted. */
static char g_roots[8][1024];
static int  g_roots_n;
static bool g_roots_late;          /* no root was named: the game's folder at its first frame */
typedef struct { uint64_t name; int64_t size, sec, nsec; } seen;
static seen *g_seen;               /* the files as they were at the start, sorted by name */
static int   g_seen_n;
static bool  g_seen_ok;
static char *g_last_list;          /* the last state saved here: its files, its folder, its last bytes */
static char  g_last_dir[1024];
static char  g_last_tail[TAIL * 2 + 1];

static uint64_t sum64(uint64_t h, const void *data, size_t n)
{
	const unsigned char *p = data;

	while (n--) h = (h ^ *p++) * 1099511628211ull;
	return h;
}
#define SUM0 14695981039346656037ull

static bool file_sum(const char *path, uint64_t *sum, int64_t *size)
{
	static unsigned char buf[65536];
	int     fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t r;

	*sum = SUM0;
	*size = 0;
	if (fd < 0) return false;
	while ((r = read(fd, buf, sizeof buf)) > 0) { *sum = sum64(*sum, buf, (size_t)r); *size += r; }
	close(fd);
	return r == 0;
}

/* No *.log, no state of ours, nothing half written by us. A *.txt stays:
 * a port can keep its saves in one. The log that a port's script writes is
 * left out another way: it is open for writing only (saves_one). */
static bool save_skip(const char *name)
{
	size_t n = strlen(name);

	return (n > 4 && !strcmp(name + n - 4, ".log")) || strstr(name, ".state") || (n > 6 && !strcmp(name + n - 6, ".zytmp"));
}

typedef bool (*save_fn)(const char *path, const struct stat *st, void *ctx);

static bool saves_walk(const char *dir, int depth, save_fn fn, void *ctx)
{
	struct dirent *e;
	DIR  *d = opendir(dir);
	bool  ok = true;

	if (!d) return true;
	while (ok && (e = readdir(d))) {
		char path[1400];
		struct stat st;

		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
		if (snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= (int)sizeof path || lstat(path, &st) != 0) continue;
		if (S_ISDIR(st.st_mode)) { if (depth < 12) ok = saves_walk(path, depth + 1, fn, ctx); }
		else if (S_ISREG(st.st_mode) && !save_skip(e->d_name)) ok = fn(path, &st, ctx);
	}
	closedir(d);
	return ok;
}

static int seen_cmp(const void *a, const void *b)
{
	uint64_t x = ((const seen *)a)->name, y = ((const seen *)b)->name;

	return x < y ? -1 : x > y;
}

static bool seen_add(const char *path, const struct stat *st, void *ctx)
{
	(void)ctx;
	if (g_seen_n == MAX_SEEN) return false;
	g_seen[g_seen_n++] = (seen){ sum64(SUM0, path, strlen(path)), st->st_size, st->st_mtim.tv_sec, st->st_mtim.tv_nsec };
	return true;
}

/* The roots' files as they are now: what differs from this at a save was
 * written by the port */
static void seen_take(void)
{
	int i;

	g_seen_ok = false;
	g_seen_n = 0;
	if (!g_roots_n || (!g_seen && !(g_seen = malloc(MAX_SEEN * sizeof *g_seen)))) return;
	for (i = 0; i < g_roots_n; i++)
		if (!saves_walk(g_roots[i], 0, seen_add, NULL)) {
			say("%s has more than %d files: this port's save files cannot be followed, so it has no states", g_roots[i], MAX_SEEN);
			return;
		}
	qsort(g_seen, (size_t)g_seen_n, sizeof *g_seen, seen_cmp);
	g_seen_ok = true;
}

static seen *seen_find(const char *path)
{
	seen key = { sum64(SUM0, path, strlen(path)), 0, 0, 0 };

	return g_seen_n ? bsearch(&key, g_seen, (size_t)g_seen_n, sizeof *g_seen, seen_cmp) : NULL;
}

/* With no root named by the caller: the folder the game runs in, when it is
 * one folder below the script's. Looked up once, at the game's first frame. */
static void roots_late(void)
{
	char link[64], cwd[1024], dir[1024];
	ssize_t n;
	size_t  k;

	if (!g_roots_late || g_cur.drawer <= 0) return;
	g_roots_late = false;
	snprintf(link, sizeof link, "/proc/%d/cwd", (int)g_cur.drawer);
	if ((n = readlink(link, cwd, sizeof cwd - 1)) <= 0) return;
	cwd[n] = '\0';
	parent_of(g_script, dir, sizeof dir);
	k = strlen(dir);
	if (!strncmp(cwd, dir, k) && cwd[k] == '/' && cwd[k + 1]) cwd[k + 1 + strcspn(cwd + k + 1, "/")] = '\0';
	else {
		/* Elsewhere: that folder itself, when it is a folder of the game's and not a whole card */
		int deep = 0;
		const char *c;

		for (c = cwd; *c; c++) deep += *c == '/';
		if (deep < 3 || !strcmp(cwd, dir)) {
			say("the game runs in %s, not in a folder of its own: its save files cannot be followed, so it has no states", cwd);
			return;
		}
	}
	snprintf(g_roots[0], sizeof g_roots[0], "%s", cwd);
	g_roots_n = 1;
	seen_take();
}

static bool in_roots(const char *path)
{
	int i;

	if (strstr(path, "/../") || path[0] != '/') return false;
	for (i = 0; i < g_roots_n; i++) {
		size_t k = strlen(g_roots[i]);

		if (!strncmp(path, g_roots[i], k) && path[k] == '/') return true;
	}
	if (!g_roots_n) {
		/* A resume before any root is known: only below the script's folder */
		char   dir[1024];
		size_t k;

		parent_of(g_script, dir, sizeof dir);
		k = strlen(dir);
		return !strncmp(path, dir, k) && path[k] == '/';
	}
	return false;
}

static bool copy_file(const char *from, const char *to, bool sync)
{
	static char buf[65536];
	int     in = open(from, O_RDONLY | O_CLOEXEC), out;
	ssize_t r = -1;
	bool    ok;

	if (in < 0) return false;
	if ((out = open(to, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644)) < 0) { close(in); return false; }
	while ((r = read(in, buf, sizeof buf)) > 0)
		if (write(out, buf, (size_t)r) != r) { r = -1; break; }
	ok = r == 0 && (!sync || fsync(out) == 0);
	close(in);
	return close(out) == 0 && ok;
}

typedef struct { FILE *list; const char *work; int n; uint64_t bytes; bool copy, fault; } saves_ctx;

static bool saves_one(const char *path, const struct stat *st, void *ctx)
{
	saves_ctx *c = ctx;
	seen *was = seen_find(path);
	char  to[1100];
	int   i;

	for (i = 0; i < g_wronly_n; i++) if (!strcmp(path, g_wronly[i])) return true;
	if (was && was->size == st->st_size && was->sec == st->st_mtim.tv_sec && was->nsec == st->st_mtim.tv_nsec) return true;
	c->bytes += (uint64_t)st->st_size;
	if (c->n == MAX_SAVES || c->bytes > SAVES_MAX || has_tab(path)) { c->fault = true; return false; }
	if (c->copy) {
		snprintf(to, sizeof to, "%s/pfile.%d", c->work, c->n);
		if (!copy_file(path, to, false)) { say("%s could not be copied into the state: %s", path, strerror(errno)); c->fault = true; return false; }
		fprintf(c->list, "%d\t%s\n", c->n, path);
	}
	c->n++;
	return true;
}

/* The bytes of the files the port wrote so far; -1 when they cannot go into a state */
static int64_t saves_bytes(void)
{
	saves_ctx c = { NULL, NULL, 0, 0, false, false };
	int i;

	if (!g_seen_ok) return -1;
	for (i = 0; i < g_roots_n && !c.fault; i++) saves_walk(g_roots[i], 0, saves_one, &c);
	if (c.fault) say("the port wrote more than %u MB or %d files: too much for a state", SAVES_MAX >> 20, MAX_SAVES);
	return c.fault ? -1 : (int64_t)c.bytes;
}

/* Those files into the work folder, with their list. The tree is stopped. */
static bool saves_note(const char *work)
{
	saves_ctx c = { NULL, work, 0, 0, true, false };
	char path[1100];
	int  i;

	if (!g_seen_ok) return false;
	snprintf(path, sizeof path, "%s/" F_SAVES, work);
	if (!(c.list = fopen(path, "we"))) return false;
	for (i = 0; i < g_roots_n && !c.fault; i++) saves_walk(g_roots[i], 0, saves_one, &c);
	if (fclose(c.list) != 0) c.fault = true;
	snprintf(path, sizeof path, "%s/" F_ROOTS, work);
	if (!c.fault && (c.list = fopen(path, "we"))) {
		for (i = 0; i < g_roots_n; i++) fprintf(c.list, "%s\n", g_roots[i]);
		if (fclose(c.list) != 0) c.fault = true;
	} else c.fault = true;
	snprintf(path, sizeof path, "%s/" F_SAVES, work);
	if (!c.fault) {
		free(g_last_list);
		g_last_list = slurp(path, &(size_t){ 0 });
	}
	return !c.fault;
}

/* A resume where the caller named no folder: the folders the state was
 * saved with, each one only when it is below the script's folder or is a
 * folder of at least three parts, as roots_late takes them */
static void roots_from(const char *work)
{
	char path[1100], dir[1024], *text, *at;

	if (g_roots_n) return;
	snprintf(path, sizeof path, "%s/" F_ROOTS, work);
	if (!(text = slurp(path, &(size_t){ 0 }))) return;
	parent_of(g_script, dir, sizeof dir);
	for (at = text; *at && g_roots_n < 8; ) {
		char *nl = strchr(at, '\n'), *c;
		int   deep = 0;

		if (nl) *nl = '\0';
		for (c = at; *c; c++) deep += *c == '/';
		if (at[0] == '/' && !strstr(at, "/..") && deep >= 3 && strcmp(at, dir) != 0)
			snprintf(g_roots[g_roots_n++], sizeof g_roots[0], "%s", at);
		if (!nl) break;
		at = nl + 1;
	}
	free(text);
	g_roots_late = false;
	seen_take();
}

/* Each line of a list of the port's files: its number, its path */
static char *saves_next(char *at, int *num, char **path)
{
	char *nl, *tab;

	if (!at || !*at) return NULL;
	if ((nl = strchr(at, '\n'))) *nl = '\0';
	if (!(tab = strchr(at, '\t'))) return NULL;
	*num = atoi(at);
	*path = tab + 1;
	return nl ? nl + 1 : at + strlen(at);
}

/* The state's files in their places: each written beside, on the card,
 * then renamed, so a power cut leaves the old file or the new one, whole.
 * NULL, or the CODE. */
static const char *saves_back(const char *work)
{
	char list[1100], *text, *at, *path;
	const char *no = NULL;
	int  num;

	snprintf(list, sizeof list, "%s/" F_SAVES, work);
	if (!(text = slurp(list, &(size_t){ 0 }))) { say("the state has no list of the port's files"); return "damaged"; }
	for (at = text; !no && (at = saves_next(at, &num, &path)); ) {
		char from[1100], tmp[1500], dir[1024], *slash;
		seen *was;

		if (!in_roots(path)) { say("the state names %s, which is not in the port's folders", path); no = "damaged"; break; }
		snprintf(from, sizeof from, "%s/pfile.%d", work, num);
		snprintf(tmp, sizeof tmp, "%s.zytmp", path);
		/* Its folders, should the port have made them itself */
		parent_of(path, dir, sizeof dir);
		for (slash = dir + 1; (slash = strchr(slash, '/')); slash++) { *slash = '\0'; mkdir(dir, 0755); *slash = '/'; }
		mkdir(dir, 0755);
		if (!beside_clear(tmp, path)) no = "failed";
		else if (!copy_file(from, tmp, true) || beside_into(tmp, path) < 0) {
			say("%s could not be put back: %s", path, strerror(errno));
			unlink(tmp);
			no = "failed";
		}
		/* From now it is one of the files that every later state carries */
		if ((was = seen_find(path))) was->size = -1;
	}
	free(text);
	return no;
}

/* Before a load changes one of the port's files: those files as they are
 * now, on the card and flushed, in a folder that outlasts a power cut. Its
 * last file, "whole", says that the copy is complete. False, and nothing
 * has changed. */
static bool keep_make(const char *work)
{
	char  list[1100], to[1100], *text, *at, *path;
	FILE *out;
	bool  ok = true;
	int   num, k = 0, fd;

	snprintf(list, sizeof list, "%s/" F_SAVES, work);
	if (!(text = slurp(list, &(size_t){ 0 }))) return false;
	snprintf(list, sizeof list, "%s/" F_SAVES, g_keep);
	if (!pf_folder_new(g_keep) || !(out = fopen(list, "we"))) { free(text); return false; }
	for (at = text; ok && (at = saves_next(at, &num, &path)); ) {
		struct stat st;

		/* A file that is not there now has nothing to keep; a load never deletes */
		if (lstat(path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
		snprintf(to, sizeof to, "%s/pfile.%d", g_keep, k);
		ok = copy_file(path, to, true) && fprintf(out, "%d\t%s\n", k, path) > 0;
		k++;
	}
	free(text);
	ok = fflush(out) == 0 && fsync(fileno(out)) == 0 && ok;
	if (fclose(out) != 0) ok = false;
	snprintf(to, sizeof to, "%s/" F_ROOTS, g_keep);
	if (ok && (out = fopen(to, "we"))) {
		for (num = 0; num < g_roots_n; num++) fprintf(out, "%s\n", g_roots[num]);
		ok = fflush(out) == 0 && fsync(fileno(out)) == 0;
		if (fclose(out) != 0) ok = false;
	} else ok = false;
	snprintf(to, sizeof to, "%s/whole", g_keep);
	if (ok && (fd = open(to, O_WRONLY | O_CREAT | O_CLOEXEC, 0644)) >= 0) {
		ok = fsync(fd) == 0;
		close(fd);
	} else ok = false;
	ok = ok && pf_dir_sync(g_keep);
	if (!ok) { say("the port's files could not be kept before the load: %s", strerror(errno)); pf_folder_drop(g_keep); }
	return ok;
}

/* The kept files in their places again, when a copy is there and whole.
 * False when one could not be put back; the copy then stays. */
static bool keep_back(void)
{
	char whole[1100];

	snprintf(whole, sizeof whole, "%s/whole", g_keep);
	if (access(whole, F_OK) != 0) { pf_folder_drop(g_keep); return true; }
	if (saves_back(g_keep)) return false;
	pf_folder_drop(g_keep);
	return true;
}

/* Before a resume: nothing was saved since, so no file may be newer than
 * what the state knows. With the note that was written as the port ended,
 * the files must be as the port left them; without it (a power cut), as
 * the state's own copies. NULL, or "newer". */
/* The one note of a port's files: NAME.left.states in the states' folder */
static void note_path(const char *dir, char *out, size_t n)
{
	snprintf(out, n, "%s/%s.left.states", dir, base_of(g_script));
}

/* A state's last bytes, in hex: the name a note knows its state by. The
 * launcher gives a state another file name after the save. */
static bool state_tail(const char *state, char hex[TAIL * 2 + 1])
{
	unsigned char raw[TAIL];
	struct stat st;
	int  fd = open(state, O_RDONLY | O_CLOEXEC), i;
	bool ok;

	if (fd < 0) return false;
	ok = fstat(fd, &st) == 0 && st.st_size >= TAIL && pread(fd, raw, TAIL, st.st_size - TAIL) == TAIL;
	close(fd);
	for (i = 0; ok && i < TAIL; i++) snprintf(hex + 2 * i, 3, "%02x", raw[i]);
	return ok;
}

static const char *saves_same(const char *state, const char *work)
{
	char note[1300], dir[1024], list[1100], tail[TAIL * 2 + 1], *text, *at, *path;
	const char *no = NULL;
	int  num;

	parent_of(state, dir, sizeof dir);
	note_path(dir, note, sizeof note);
	text = slurp(note, &(size_t){ 0 });
	/* The note is this state's only when its first line is this state's last bytes */
	if (text && (!state_tail(state, tail) || strncmp(text, tail, TAIL * 2) != 0 || text[TAIL * 2] != '\n')) {
		free(text);
		text = NULL;
	}
	if (text) {
		for (at = text + TAIL * 2 + 1; !no && *at; ) {
			char *nl = strchr(at, '\n'), *end;
			long long size = strtoll(at, &end, 10);
			uint64_t sum = strtoull(end, &end, 16), now;
			int64_t now_size;

			if (nl) *nl = '\0';
			if (*end != '\t') break;
			path = end + 1;
			if (!file_sum(path, &now, &now_size) || now_size != size || now != sum) {
				say("%s was changed since the port ended: the state is older than the port's files", path);
				no = "newer";
			}
			if (!nl) break;
			at = nl + 1;
		}
		free(text);
		return no;
	}
	snprintf(list, sizeof list, "%s/" F_SAVES, work);
	if (!(text = slurp(list, &(size_t){ 0 }))) return "damaged";
	for (at = text; !no && (at = saves_next(at, &num, &path)); ) {
		char from[1100];
		uint64_t a, b;
		int64_t  na, nb;

		snprintf(from, sizeof from, "%s/pfile.%d", work, num);
		if (!file_sum(from, &a, &na) || !file_sum(path, &b, &nb) || na != nb || a != b) {
			say("%s is not as in the state, and nothing says the port left it so: the state is older than the port's files", path);
			no = "newer";
		}
	}
	free(text);
	return no;
}

/* As the port has ended: how it left the files of the last state saved
 * here, beside that state. A resume reads it (saves_same). */
static void saves_left(void)
{
	char note[1300], tmp[1400], tail[TAIL * 2 + 1], *at, *path;
	FILE *f;
	int   num;

	if (!g_last_tail[0] || !g_last_list) return;
	note_path(g_last_dir, note, sizeof note);
	snprintf(tmp, sizeof tmp, "%s.tmp", note);
	/* Once: the helper's end can be asked for twice */
	memcpy(tail, g_last_tail, sizeof tail);
	g_last_tail[0] = '\0';
	if (!beside_clear(tmp, note) || !(f = fopen(tmp, "we"))) return;
	fprintf(f, "%s\n", tail);
	for (at = g_last_list; (at = saves_next(at, &num, &path)); ) {
		uint64_t sum;
		int64_t  size;

		if (file_sum(path, &sum, &size)) fprintf(f, "%lld\t%llx\t%s\n", (long long)size, (unsigned long long)sum, path);
	}
	if (fflush(f) != 0 || fsync(fileno(f)) != 0) { fclose(f); unlink(tmp); return; }
	if (fclose(f) != 0 || beside_into(tmp, note) < 0) unlink(tmp);
}

/* The note says how the port left the files of an older state: gone before
 * a new state is written */
static void note_drop(const char *dir)
{
	char note[1300];
	int  d, r;

	note_path(dir, note, sizeof note);
	if ((d = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) < 0) return;
	/* Not removed when it may share its data with another name: it is then
	 * moved aside, and a note that stays is only read for its own state */
	r = leftover_apart_at(d, base_of(note));
	if (r == 0) unlinkat(d, base_of(note), 0);
	close(d);
}

/* ---- what the socket asks ------------------------------------------- */

/* A process of the tree runs the program `name` */
static bool tree_runs(pid_t root, const char *name)
{
	pid_t p[MAX_TREE];
	int   n = tree(root, p, MAX_TREE), i;

	for (i = 0; i < n; i++) {
		char  path[64], comm[32] = "";
		FILE *f;

		snprintf(path, sizeof path, "/proc/%d/comm", (int)p[i]);
		if (!(f = fopen(path, "re"))) continue;
		if (fgets(comm, sizeof comm, f)) comm[strcspn(comm, "\n")] = '\0';
		fclose(f);
		if (!strcmp(comm, name)) return true;
	}
	return false;
}

static const char *can(char *code, size_t n)
{
	char ans[256];
	int  r;

	if (!listed()) return "notlisted";
	if (!mounts_list(NULL)) return "failed";
	/* A 32-bit port whose OpenGL ES a second program draws (gl32, where the
	 * GPU driver is 64-bit only): the two share memory and that program
	 * holds the driver's context, which no state can carry. Not saved. */
	if (tree_runs(g_cur.root, "gl32-server")) return "gl";
	roots_late();
	if (g_cur.drew && !g_seen_ok) return "failed";
	if (g_cur.gone) return NULL;           /* it waits, let go: a save or a load is what it can */
	if (!port_ready(&g_cur)) return "starting";
	tree_signal(g_cur.root, SIGCONT);
	r = gate_ask(&g_cur, "can", ans, sizeof ans, ANSWER_MS);
	if (r == 0) return "noanswer";
	if (r < 0) return "failed";
	if (!strcmp(ans, "yes")) return NULL;
	return code_of(ans, code, n);
}

/* The port lets go into `dir` and nothing of a device is left in its tree.
 * NULL, or the CODE; then it is as it was. */
static const char *let_go(port *p, const char *dir, char *code, size_t n)
{
	char ask[1100], ans[256];
	int  r;

	if (p->gone) return NULL;
	tree_signal(p->root, SIGCONT);
	snprintf(ask, sizeof ask, "letgo %s", dir);
	r = gate_ask(p, ask, ans, sizeof ans, LETGO_MS);
	if (r == 0) return "noanswer";
	if (r < 0) return "failed";
	if (strncmp(ans, "gone", 4) != 0) return code_of(ans, code, n);
	p->gone = true;
	return NULL;
}

/* The port takes its devices back. NULL, or the CODE of "lost". */
static const char *go_on(port *p, char *code, size_t n)
{
	char ans[256];
	int  r;

	/* A "letgo" or a "goon" whose answer is still on its way: what the port
	 * does now is known only after it came */
	if (!p->gone && (p->owed == OWED_LETGO || p->owed == OWED_BACK)) {
		tree_signal(p->root, SIGCONT);
		if ((r = gate_settle(p, LETGO_MS)) == 0) {
			/* Should it let go after all, later: it goes on at once (gate_settle) */
			if (p->owed == OWED_LETGO) p->go = true;
			return "noanswer";
		}
		if (r < 0) return "failed";
	}
	if (!p->gone) {
		if (!p->lost[0]) return NULL;
		snprintf(code, n, "%s", p->lost);
		p->lost[0] = '\0';
		return code;
	}
	tree_signal(p->root, SIGCONT);
	r = gate_ask(p, "goon", ans, sizeof ans, LETGO_MS);
	p->gone = false;
	if (r == 0) return "noanswer";
	if (r < 0) return "failed";
	if (!strcmp(ans, "back")) return NULL;
	return code_of(ans, code, n);
}

/* The same after something failed, where the socket's answer is that
 * failure: a port that then lost its devices says so at the next "goon" */
static void go_on_after(port *p)
{
	char code[32];
	const char *lost = go_on(p, code, sizeof code);

	if (!lost) return;
	say("the port did not take its devices back: %s", lost);
	snprintf(p->lost, sizeof p->lost, "%s", lost);
}

/* After "gone" only the socket's "goon" lets the port go on, also when the
 * save then fails: the menu may have the display. The work folder stays
 * until then, since the port reads its own files there as it takes its
 * devices back. */
static void do_save(const char *path, char *out, size_t n)
{
	char   code[32], dir[1024];
	const char *no = NULL;
	struct statvfs vfs;
	size_t need, bytes = 0;
	double t0 = now_ms();
	pid_t  keys, stopped[MAX_TREE];
	int64_t own;
	int    n_stopped;
	bool   ok;

	if (g_loaded || g_old.root) { snprintf(out, n, "no failed"); return; }
	n_stopped = g_cur.gone ? 0 : stopped_take(g_cur.root, stopped);
	parent_of(path, dir, sizeof dir);
	tmp_clean(dir);
	/* The images and the state are on the card at once */
	need = 2 * tree_resident(g_cur.root) + (16u << 20);
	if ((no = can(code, sizeof code))) ;
	else if ((own = saves_bytes()) < 0) no = "failed";
	else if (need += 2 * (size_t)own, !statvfs(dir, &vfs) && (uint64_t)vfs.f_bavail * vfs.f_frsize < need) no = "full";
	else if (!g_cur.gone && !pf_folder_new(g_work)) {
		say("no folder %s: %s", g_work, strerror(errno));
		no = "failed";
	} else no = let_go(&g_cur, g_work, code, sizeof code);
	if (no) {
		if (!g_cur.gone) stopped_again(stopped, n_stopped);
		snprintf(out, n, "no %s", no);
		return;
	}
	if ((keys = keys_find(g_cur.root))) {
		if (keys_read(keys)) keys_stop(keys, false);
		else say("gptokeyb's command line could not be read");
	}
	if (tree_holds(g_cur.root)) { snprintf(out, n, "no held"); return; }
	ok = links_write(&g_cur) && keys_file(true) && text_file(g_work, F_PORT, (char *)g_script, 0, true) &&
	     files_note(g_cur.root) && mounts_note() && dump(&g_cur);
	/* The port's own files of this same moment, while its tree still stands stopped */
	ok = ok && saves_note(g_work);
	/* It goes on, to its read of the pipe: it waits there, let go, for "goon" */
	tree_signal(g_cur.root, SIGCONT);
	g_last_tail[0] = '\0';
	if (ok) note_drop(dir);
	ok = ok && state_write(path, &bytes);
	if (ok) {
		/* Its last bytes now: the launcher gives the file another name after this answer */
		snprintf(g_last_dir, sizeof g_last_dir, "%s", dir);
		if (!state_tail(path, g_last_tail)) g_last_tail[0] = '\0';
		snprintf(out, n, "saved %.0f %zu", now_ms() - t0, bytes);
	} else snprintf(out, n, "no failed");
}

/* The work folder of the port that ran before a load, in its place again:
 * what its SDL2 wrote there as it let go is what it reads as it goes on */
static void work_back(void)
{
	pf_folder_drop(g_work_new);
	if (access(g_work_old, F_OK) != 0) return;
	pf_folder_drop(g_work);
	rename(g_work_old, g_work);
}

static void do_load(const char *path, char *out, size_t n)
{
	char   code[32];
	const char *no;
	double t0 = now_ms();
	port   made = NO_PORT;
	pid_t  stopped[MAX_TREE];
	int    n_stopped;

	if (g_loaded || g_old.root) { snprintf(out, n, "no failed"); return; }
	if (!listed()) { snprintf(out, n, "no notlisted"); return; }
	/* Unpacked and checked beside, before the port that runs is touched */
	g_made_n = 0;
	if (!(no = state_read(path, g_work_new))) no = mounts_make(g_work_new);
	if (no) { mounts_undo(); pf_folder_drop(g_work_new); snprintf(out, n, "no %s", no); return; }
	/* The one that runs lets go too, for the devices to be free. Its SDL2
	 * knows one folder, the work folder, at a save and at a load */
	pf_folder_drop(g_work_old);
	/* A port that is let go already (a save came before, with no "goon")
	 * keeps its work folder: what it reads as it goes on is in it */
	if (!g_cur.gone && !pf_folder_new(g_work)) { mounts_undo(); pf_folder_drop(g_work_new); snprintf(out, n, "no failed"); return; }
	n_stopped = g_cur.gone ? 0 : stopped_take(g_cur.root, stopped);
	if ((no = let_go(&g_cur, g_work, code, sizeof code))) {
		if (!g_cur.gone) stopped_again(stopped, n_stopped);
		mounts_undo();
		pf_folder_drop(g_work_new);
		snprintf(out, n, "no %s", no);
		return;
	}
	tree_signal(g_cur.root, SIGSTOP);
	/* Now that nothing of the old port runs: the state's files in their
	 * places, then the check of the files it had open. What the files were
	 * is kept first, and goes back when the load fails. */
	if (!keep_make(g_work_new)) no = "failed";
	else if ((no = saves_back(g_work_new)) || (no = files_check(g_work_new)) || rename(g_work, g_work_old) != 0 ||
	         rename(g_work_new, g_work) != 0 || !restore(&made)) {
		/* The port's files as they were, before it can go on */
		if (!keep_back()) say("the port's files are still the state's; their copy stays in %s", g_keep);
		no = "failed";
	}
	if (no) {
		/* The folders back; the port waits, let go, for "goon" */
		mounts_undo();
		work_back();
		snprintf(out, n, "no failed");
		return;
	}
	g_old = g_cur;
	g_cur = made;
	g_loaded = true;
	snprintf(out, n, "loaded %.0f", now_ms() - t0);
}

/* The old port again, after a state that could not take its devices back */
static void old_back(void)
{
	port_end(&g_cur);
	g_cur = g_old;
	g_old = NO_PORT;
	g_loaded = false;
	work_back();
}

static void do_goon(char *out, size_t n)
{
	char code[32], code2[32];
	const char *lost;

	if (g_loaded) {
		pid_t keys = keys_find(g_old.root);

		/* The state's gptokeyb in the place of the old one's */
		if (keys) keys_stop(keys, false);
		if (g_keys > 0) { keys_stop(g_keys, true); g_keys = 0; }
		keys_file(false);
		keys_start();
		if ((lost = go_on(&g_cur, code, sizeof code))) {
			const char *again;

			if (g_keys > 0) { keys_stop(g_keys, true); g_keys = 0; }
			old_back();
			if (!keep_back()) say("the port's files are still the state's; their copy stays in %s", g_keep);
			/* The old one's own gptokeyb was ended above: the helper's now */
			again = go_on(&g_cur, code2, sizeof code2);
			if (again) snprintf(out, n, "lost %s\nlost %s", lost, again);
			else snprintf(out, n, "lost %s\nback", lost);
			pf_folder_drop(g_work);
			/* Neither took its devices back: no port is left */
			g_lost_both = again != NULL;
			return;
		}
		port_end(&g_old);
		g_loaded = false;
		pf_folder_drop(g_work);
		pf_folder_drop(g_work_old);
		pf_folder_drop(g_keep);
		/* The group that plays, named before the menu is told */
		pid_note();
		snprintf(out, n, "back");
		return;
	}
	keys_start();
	if ((lost = go_on(&g_cur, code, sizeof code))) snprintf(out, n, "lost %s", lost);
	else snprintf(out, n, "back");
	/* Not while an answer is on its way: the port may still write there */
	if (!g_cur.owed) pf_folder_drop(g_work);
}

static void answer(char *ask, char *out, size_t n)
{
	char code[32];
	const char *no;

	if (!strcmp(ask, "can")) {
		pid_t stopped[MAX_TREE];
		int   n_stopped = g_cur.gone ? 0 : stopped_take(g_cur.root, stopped);

		if ((no = can(code, sizeof code))) snprintf(out, n, "no %s", no);
		else snprintf(out, n, "yes");
		stopped_again(stopped, n_stopped);
	} else if (!strncmp(ask, "save ", 5) && ask[5]) {
		/* "save PATH", or "save PATH<tab>SEC NR": two numbers that go into
		 * the state with it. A path has no tab, so an older caller's line
		 * reads as before. */
		char *tab = strchr(ask + 5, '\t');

		g_play_sec = g_play_nr = 0;
		if (tab) {
			char *end;

			*tab = '\0';
			errno = 0;
			g_play_sec = strtoull(tab + 1, &end, 10);
			if (tab[1] < '0' || tab[1] > '9' || *end != ' ' || end[1] < '0' || end[1] > '9' || errno) { snprintf(out, n, "no failed"); return; }
			g_play_nr = strtoull(end + 1, &end, 10);
			if (*end || errno || !g_play_nr || tab == ask + 5) { snprintf(out, n, "no failed"); return; }
		}
		do_save(ask + 5, out, n);
	}
	else if (!strncmp(ask, "load ", 5) && ask[5]) do_load(ask + 5, out, n);
	else if (!strcmp(ask, "goon")) do_goon(out, n);
	else if (!strcmp(ask, "why")) {
		/* Why a resume started the port anew; asked once */
		snprintf(out, n, "%s", g_note[0] ? g_note : "none");
		g_note[0] = '\0';
	} else snprintf(out, n, "no failed");
}

/* ---- run ------------------------------------------------------------ */

static int exit_code(int st)
{
	return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + (WIFSIGNALED(st) ? WTERMSIG(st) : 0);
}

static void leave(int code)
{
	if (g_keys > 0) keys_stop(g_keys, true);
	port_end(&g_old);
	port_end(&g_cur);
	saves_left();
	/* A state's port that never went on: the files as they were before its load */
	if (g_loaded && g_keep[0]) keep_back();
	if (g_work) { pf_folder_drop(g_work); pf_folder_drop(g_work_old); pf_folder_drop(g_work_new); }
	if (g_sock) unlink(g_sock);
	unlink(g_pidfile);
	exit(code);
}

/* The children that ended. The port's own end is the helper's. */
static void reap(void)
{
	pid_t pid;
	int   st;

	while ((pid = waitpid(-1, &st, WNOHANG)) > 0) {
		if (pid == g_keys) g_keys = 0;
		else if (pid == g_cur.root) {
			g_cur.root = 0;
			if (g_loaded && g_old.root) {
				say("the loaded port ended before it went on; the one before goes on");
				old_back();
				if (!keep_back()) say("the port's files are still the state's; their copy stays in %s", g_keep);
				keys_start();
				go_on_after(&g_cur);
			} else leave(exit_code(st));
		} else if (pid == g_old.root) g_old.root = 0;
	}
}

static void ended(int sig)
{
	double end = now_ms() + TERM_MS;

	tree_signal(g_cur.root, sig);
	tree_signal(g_cur.root, SIGCONT);
	while (now_ms() < end) {
		int st;

		if (waitpid(g_cur.root, &st, WNOHANG) == g_cur.root) { g_cur.root = 0; leave(exit_code(st)); }
		usleep(20000);
	}
	leave(128 + sig);
}

static int resume(const char *state)
{
	const char *no = state_read(state, g_work);
	char  code[32];
	bool  kept = false;

	g_made_n = 0;
	if (!no) no = mounts_make(g_work);
	if (!no) roots_from(g_work);
	if (!no) no = saves_same(state, g_work);
	if (!no && !keep_make(g_work)) no = "failed";
	else if (!no) {
		no = saves_back(g_work);
		/* After the mounts and the port's files: a file can be on something that the script mounted */
		if (!no) no = files_check(g_work);
		if (!no && !restore(&g_cur)) no = "failed";
		kept = true;
	}
	if (no) mounts_undo();
	if (!no) {
		keys_file(false);
		keys_start();
		if ((no = go_on(&g_cur, code, sizeof code))) {
			if (g_keys > 0) { keys_stop(g_keys, true); g_keys = 0; }
			port_end(&g_cur);
			mounts_undo();
		} else pid_note();   /* the group that plays, named only after "back" */
	}
	/* The port that starts anew in the place of the state must find its files as they were */
	if (kept && no && !keep_back()) say("the port's files are still the state's; their copy stays in %s", g_keep);
	if (!no) pf_folder_drop(g_keep);
	pf_folder_drop(g_work);
	if (!no) return 0;
	snprintf(g_note, sizeof g_note, "started %s", no);
	say("%s was not loaded (%s); the port starts", state, no);
	return -1;
}

static int serve(const char *path)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);

	if (fd < 0 || strlen(path) >= sizeof a.sun_path) return -1;
	strcpy(a.sun_path, path);
	unlink(path);
	if (bind(fd, (struct sockaddr *)&a, sizeof a) || listen(fd, 4)) { close(fd); return -1; }
	return fd;
}

static int run(int argc, char **argv)
{
	const char *state = NULL, *states = NULL;
	char   line[1200], out[256];
	size_t len = 0;
	int    i, lfd, cfd = -1;
	sigset_t set;

	for (i = 0; i < argc && strcmp(argv[i], "--"); i++) {
		if (!strcmp(argv[i], "--resume") && i + 1 < argc) state = argv[++i];
		else if (!strcmp(argv[i], "--sock") && i + 1 < argc) g_sock = argv[++i];
		else if (!strcmp(argv[i], "--work") && i + 1 < argc) g_work = argv[++i];
		else if (!strcmp(argv[i], "--states") && i + 1 < argc) states = argv[++i];
		else if (!strcmp(argv[i], "--saves") && i + 1 < argc && g_roots_n < 8) {
			/* A folder in which this port keeps its own files; may be given more than once */
			snprintf(g_roots[g_roots_n], sizeof g_roots[0], "%s", argv[++i]);
			while (strlen(g_roots[g_roots_n]) > 1 && g_roots[g_roots_n][strlen(g_roots[g_roots_n]) - 1] == '/')
				g_roots[g_roots_n][strlen(g_roots[g_roots_n]) - 1] = '\0';
			g_roots_n++;
		}
		else return 2;
	}
	if (!g_sock || !g_work || i + 1 >= argc) return 2;
	argv += i + 1;
	g_script = argv[1] ? argv[1] : argv[0];
	snprintf(g_work_old, sizeof g_work_old, "%s.old", g_work);
	snprintf(g_work_new, sizeof g_work_new, "%s.new", g_work);
	snprintf(g_pidfile, sizeof g_pidfile, "%s.pid", g_sock);
	g_cur = g_old = NO_PORT;
	mounts_base();
	/* The folder of this script's states, when the caller names it; else the
	 * one of the state to resume, and later the one of each save */
	if (states) tmp_clean(states);
	else if (state) { parent_of(state, line, sizeof line); tmp_clean(line); }

	sigemptyset(&set);
	sigaddset(&set, SIGCHLD);
	sigaddset(&set, SIGTERM);
	sigaddset(&set, SIGINT);
	sigaddset(&set, SIGHUP);
	sigaddset(&set, SIGCONT);
	sigprocmask(SIG_BLOCK, &set, NULL);
	signal(SIGPIPE, SIG_IGN);
	g_sig = signalfd(-1, &set, SFD_CLOEXEC);
	if (!getenv("MESA_SHADER_CACHE_DIR") && getenv("USERDATA_PATH")) {
		/* With no folder for it Mesa may hand out no compiled shader, and
		 * then the port's GL cannot be read back */
		snprintf(line, sizeof line, "%s/port.shaders", getenv("USERDATA_PATH"));
		setenv("MESA_SHADER_CACHE_DIR", line, 1);
	}
	snprintf(g_keep, sizeof g_keep, "%s.keep", g_work);
	snprintf(line, sizeof line, "%s/whole", g_keep);
	if (access(line, F_OK) == 0) {
		/* The power went in the middle of a load: the files it had changed, back first */
		say("a load was cut; the port's files go back as they were before it");
		if (!g_roots_n) roots_from(g_keep);
		if (!keep_back()) {
			say("they could not be put back; their copy stays in %s", g_keep);
			snprintf(g_note, sizeof g_note, "started failed");
			state = NULL;
		}
	} else pf_folder_drop(g_keep);
	/* Before the port runs, and before a resume puts the state's files back */
	if (g_roots_n) seen_take();
	else g_roots_late = true;
	if ((lfd = serve(g_sock)) < 0) say("no socket at %s: %s; the port has no states", g_sock, strerror(errno));
	if ((!state || resume(state)) && !port_start(argv)) {
		/* No number space here: the port as it always started */
		execv(argv[0], argv);
		return 127;
	}

	for (;;) {
		struct pollfd pf[4] = { { g_sig, POLLIN, 0 }, { cfd >= 0 ? cfd : lfd, POLLIN, 0 },
		                        { g_cur.gone && !g_cur.owed ? -1 : g_cur.from, POLLIN, 0 } };

		if (poll(pf, 3, -1) < 0) continue;
		if (pf[0].revents) {
			struct signalfd_siginfo si;

			while (read(g_sig, &si, sizeof si) == sizeof si) {
				if (si.ssi_signo == SIGCHLD) reap();
				else if (si.ssi_signo == SIGCONT) tree_signal(g_cur.root, SIGCONT);
				else ended((int)si.ssi_signo);
				/* One at a time: the descriptor blocks when it is empty */
				break;
			}
		}
		if ((pf[2].revents & POLLIN) && g_cur.owed) {
			/* A late answer: a port that let go after all waits for "goon" */
			if (gate_settle(&g_cur, 0) < 0) { close(g_cur.from); g_cur.from = -1; }
		} else if (pf[2].revents & POLLIN) {
			char said[256];

			/* Its "ready" is taken inside; anything else was not asked for */
			if (gate_line(&g_cur, said, sizeof said, 0) > 0) say("the port said \"%s\" unasked", said);
		} else if (pf[2].revents) {
			/* The port closed its side: no SDL2 of ours in it */
			close(g_cur.from);
			g_cur.from = -1;
		}
		if (!pf[1].revents) continue;
		if (cfd < 0) {
			cfd = accept4(lfd, NULL, NULL, SOCK_CLOEXEC);
			len = 0;
			continue;
		}
		{
			ssize_t r = read(cfd, line + len, sizeof line - 1 - len);
			char   *nl;

			if (r <= 0) { close(cfd); cfd = -1; continue; }
			len += (size_t)r;
			line[len] = '\0';
			while ((nl = strchr(line, '\n'))) {
				*nl = '\0';
				answer(line, out, sizeof out);
				dprintf(cfd, "%s\n", out);
				if (g_lost_both) leave(1);
				len -= (size_t)(nl + 1 - line);
				memmove(line, nl + 1, len + 1);
			}
			if (len >= sizeof line - 1) len = 0;
		}
	}
}

int main(int argc, char **argv)
{
	if (argc > 2 && !strcmp(argv[1], "run")) return run(argc - 2, argv + 2);
	fprintf(stderr, "portstate run [--resume STATE] [--states DIR] [--saves DIR]... --sock PATH --work DIR -- /bin/bash SCRIPT [ARGS]\n");
	return 2;
}
