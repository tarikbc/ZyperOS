/* SPDX-License-Identifier: GPL-3.0-only */
#include "diatompid.h"

#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* What /proc says of one process */
typedef struct {
	char name[32], state;
	long parent;
	unsigned long long start;   /* its fork, in clock ticks since the boot */
} proc_stat;

/* A file of /proc's, NUL-terminated; its length, or -1 */
static int read_file(const char *path, char *buf, size_t cap)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC), n;

	if (fd < 0) return -1;
	n = (int)read(fd, buf, cap - 1);
	close(fd);
	buf[n > 0 ? n : 0] = '\0';
	return n;
}

/* The name is in brackets and may have spaces and brackets of its own: it
 * ends at the last one. The parent is field 4, the start field 22. */
static bool stat_of(const char *proc, long pid, proc_stat *st)
{
	char path[256], buf[1024], *open_at, *close_at;

	snprintf(path, sizeof path, "%s/%ld/stat", proc, pid);
	if (read_file(path, buf, sizeof buf) <= 0) return false;
	open_at = strchr(buf, '(');
	close_at = strrchr(buf, ')');
	if (!open_at || !close_at || close_at < open_at) return false;
	*close_at = '\0';
	snprintf(st->name, sizeof st->name, "%s", open_at + 1);
	return sscanf(close_at + 1, " %c %ld %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %*s %llu",
	              &st->state, &st->parent, &st->start) == 3;
}

/* By its name, which an exec gives it before its command line can be read;
 * or by the name it has until then, its parent's */
static bool is_by_name(const char *proc, long pid, long script)
{
	proc_stat st, parent;

	if (!stat_of(proc, pid, &st) || st.state == 'Z' || st.state == 'X') return false;
	if (!strcmp(st.name, "diatom")) return true;
	return script > 1 && st.parent == script && stat_of(proc, script, &parent) && !strcmp(st.name, parent.name);
}

static unsigned age_of(const char *proc, long pid)
{
	const long hz = sysconf(_SC_CLK_TCK);
	char path[256], buf[64];
	proc_stat st;
	double up, age;

	snprintf(path, sizeof path, "%s/uptime", proc);
	if (hz <= 0 || !stat_of(proc, pid, &st) || read_file(path, buf, sizeof buf) <= 0 ||
	    sscanf(buf, "%lf", &up) != 1) return UINT_MAX;
	age = (up - (double)st.start / (double)hz) * 1000.0;
	return age <= 0 ? 0 : age >= (double)UINT_MAX ? UINT_MAX : (unsigned)age;
}

bool diatom_pid_is(const char *proc, long pid, long script, unsigned *age_ms)
{
	char path[256], cmd[256];
	bool is;

	if (age_ms) *age_ms = UINT_MAX;
	if (pid <= 0) return false;
	/* The name first: a copy whose exec ends between the two looks is found
	 * by the second */
	snprintf(path, sizeof path, "%s/%ld/cmdline", proc, pid);
	is = is_by_name(proc, pid, script) || (read_file(path, cmd, sizeof cmd) > 0 && strstr(cmd, "diatom"));
	if (is && age_ms) *age_ms = age_of(proc, pid);
	return is;
}
