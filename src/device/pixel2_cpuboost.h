/* SPDX-License-Identifier: GPL-3.0-only */
/* CPU Boost on the GKD Pixel 2 (src/cpuboost.h): the PX30S table's two steps
 * over 1296 MHz, 1416 and 1512 at 1.15 V, which plastron's device tree marks
 * turbo-mode, so cpufreq keeps them out of reach until its boost is on.
 *
 * Only where the CPU runs on that table. plastron's px30s-tables moves a
 * PX30S's CPU to BL31's clock and to the PX30S table, and in the live tree
 * cpu@0's operating-points-v2 is then that table's phandle. A Pixel 2 with an
 * RK3326 keeps the CRU's clock and the RK3326 table, whose own turbo step,
 * 1416 MHz at 1.35 V, boost would reach as well: there CPU Boost is not
 * offered and boost is never written. And only where the kernel has the
 * steps (scaling_boost_frequencies): a system from before them has none.
 *
 * Every path is under `root`: "" on the handheld, a folder of stand-in files
 * in tools/cpuboost-check.c. */
#ifndef PIXEL2_CPUBOOST_H
#define PIXEL2_CPUBOOST_H

#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define PX2_CB_DT      "/sys/firmware/devicetree/base"
#define PX2_CB_CPUFREQ "/sys/devices/system/cpu/cpufreq"

/* The first bytes of root+path, a string; false when it cannot be read */
static inline bool px2_cb_read(const char *root, const char *path, char *buf, size_t n)
{
	char f[512];
	ssize_t got;
	int fd;

	snprintf(f, sizeof f, "%s%s", root, path);
	fd = open(f, O_RDONLY | O_CLOEXEC);
	if (fd < 0) return false;
	got = read(fd, buf, n - 1);
	close(fd);
	if (got < 0) return false;
	buf[got] = '\0';
	return true;
}

/* A phandle as the live tree has it: one big-endian cell */
static inline bool px2_cb_cell(const char *root, const char *path, uint32_t *v)
{
	unsigned char b[8];
	char f[512];
	int fd;

	snprintf(f, sizeof f, "%s%s", root, path);
	fd = open(f, O_RDONLY | O_CLOEXEC);
	if (fd < 0) return false;
	if (read(fd, b, 4) != 4) {
		close(fd);
		return false;
	}
	close(fd);
	*v = (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3];
	return true;
}

/* Whether this Pixel 2 has CPU Boost: its CPU on the PX30S table, and the
 * kernel with steps kept for boost */
static inline bool px2_cpuboost_here(const char *root)
{
	uint32_t opp, px30s;
	char buf[128];

	if (!px2_cb_cell(root, PX2_CB_DT "/cpus/cpu@0/operating-points-v2", &opp) ||
	    !px2_cb_cell(root, PX2_CB_DT "/px30s-cpu0-opp-table/phandle", &px30s) || opp != px30s)
		return false;
	if (!px2_cb_read(root, PX2_CB_CPUFREQ "/policy0/scaling_boost_frequencies", buf, sizeof buf))
		return false;
	return strpbrk(buf, "123456789") != NULL;
}

/* `text` into root+path, a file that is there already, in one write */
static inline bool px2_cb_write(const char *root, const char *path, const char *text)
{
	char f[512];
	size_t n = strlen(text);
	bool ok;
	int fd;

	snprintf(f, sizeof f, "%s%s", root, path);
	fd = open(f, O_WRONLY | O_TRUNC | O_CLOEXEC);
	if (fd < 0) return false;
	ok = write(fd, text, n) == (ssize_t)n;
	return close(fd) == 0 && ok;
}

/* Boost on or off, and then the CPU's ceiling at the top that gives:
 * cpuinfo_max_freq into scaling_max_freq, as a game's full power profile
 * puts it (Diatom's PX2_POWER). The kernel keeps scaling_max_freq as a
 * ceiling of its own beside boost's, and a start that copied ZyperOS's
 * folder puts back the one it read, 1296 MHz, which would hold the boost
 * steps out until a game's profile. False, and nothing more written, where
 * this Pixel 2 has no CPU Boost or a write failed. */
static inline bool px2_cpuboost_set(const char *root, bool on)
{
	char top[32];

	if (!px2_cpuboost_here(root)) return false;
	if (!px2_cb_write(root, PX2_CB_CPUFREQ "/boost", on ? "1\n" : "0\n")) return false;
	if (!px2_cb_read(root, PX2_CB_CPUFREQ "/policy0/cpuinfo_max_freq", top, sizeof top) ||
	    !strpbrk(top, "123456789"))
		return false;
	return px2_cb_write(root, PX2_CB_CPUFREQ "/policy0/scaling_max_freq", top);
}

#endif
