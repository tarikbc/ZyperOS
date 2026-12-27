/* SPDX-License-Identifier: GPL-3.0-only
 * launch.sh's process, which lives from the start to the power-off: this
 * launcher's parent, except for the one that the image's first program
 * started (package/zystart), whose parent ends with it. That one's number is
 * in /dev/early.pid, and launch.sh leaves its own when it takes it over.
 * Before that the parent is all there is (start_parent_wait). */
#ifndef STARTPARENT_H
#define STARTPARENT_H
#include <stdio.h>
#include <sys/types.h>
#include <unistd.h>

static inline long start_number(const char *path)
{
	FILE *f = fopen(path, "re");
	long n = 0;

	if (!f) return 0;
	if (fscanf(f, "%ld", &n) != 1) n = 0;
	fclose(f);
	return n;
}

/* Before a program is handed over that outlives this launcher: launch.sh's
 * number is there soon after the home, and this waits for it, 3 s at most.
 * Nothing to wait for in any other launcher */
static inline void start_parent_wait(void)
{
	if (start_number("/dev/early.pid") != (long)getpid()) return;
	for (int i = 0; i < 300 && start_number("/dev/early.done") <= 1; i++) usleep(10000);
}

static inline pid_t start_parent(void)
{
	long n = start_number("/dev/early.pid") == (long)getpid() ? start_number("/dev/early.done") : 0;

	return n > 1 ? (pid_t)n : getppid();
}
#endif
