/* What Diatom holds once a game is over, one line in the log a game.
 *
 * Diatom keeps each core open after its game (core.c), on every handheld and
 * whatever memory is left, so what that costs is read where people play:
 *
 *   diatom: memory after the game: own 71 MB, 3 MB of it in swap; 5 core(s) open; 655 of 988 MB available
 *
 * "own" is what only this process holds, RssAnon and VmSwap of
 * /proc/self/status: the kernel cannot drop it, as it can a core's code.
 * Written after the game's freed memory went back (heap.h). A kernel that
 * does not say one of them (or a computer without /proc) gets no line.
 */
#ifndef DIATOM_MEMLINE_H
#define DIATOM_MEMLINE_H

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

/* The kB after `key` at the start of a line of `text`, -1 without one */
static inline long memline_kb(const char *text, const char *key)
{
	size_t k = strlen(key);
	long v;

	for (const char *p = text; p; p = strchr(p, '\n')) {
		if (*p == '\n') p++;
		if (!strncmp(p, key, k)) return sscanf(p + k, " %ld", &v) == 1 ? v : -1;
	}
	return -1;
}

/* The line in `out`, false (and "") when a number is not there */
static inline bool memline_say(const char *status, const char *meminfo, int cores,
                               char *out, size_t n)
{
	long anon = memline_kb(status, "RssAnon:"), swap = memline_kb(status, "VmSwap:");
	long all = memline_kb(meminfo, "MemTotal:"), avail = memline_kb(meminfo, "MemAvailable:");

	if (n) out[0] = 0;
	if (anon < 0 || swap < 0 || all < 0 || avail < 0) return false;
	snprintf(out, n, "own %ld MB, %ld MB of it in swap; %d core(s) open; %ld of %ld MB available",
	         (anon + swap) / 1024, swap / 1024, cores, avail / 1024, all / 1024);
	return true;
}

static inline void memline_read(const char *path, char *out, size_t n)
{
	FILE *f = fopen(path, "re");
	size_t k = f ? fread(out, 1, n - 1, f) : 0;

	out[k] = 0;
	if (f) fclose(f);
}

static inline void memline_log(int cores)
{
	char status[4096], meminfo[4096], line[160];

	memline_read("/proc/self/status", status, sizeof status);
	memline_read("/proc/meminfo", meminfo, sizeof meminfo);
	if (memline_say(status, meminfo, cores, line, sizeof line))
		fprintf(stderr, "diatom: memory after the game: %s\n", line);
}

#endif
