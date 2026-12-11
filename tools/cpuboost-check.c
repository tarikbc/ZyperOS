/* SPDX-License-Identifier: GPL-3.0-only */
/* CPU Boost on the GKD Pixel 2 (src/device/pixel2_cpuboost.h), on stand-in
 * folders of the files it reads and writes (make check-cpu-boost):
 *
 *   a PX30S whose kernel has the steps: offered; On writes boost 1 and then
 *   the top the kernel gives (cpuinfo_max_freq) as the ceiling; Off writes
 *   boost 0 and that top again;
 *   a Pixel 2 with an RK3326 (cpu@0 on the RK3326 table, which has a turbo
 *   step of its own, 1416 MHz at 1.35 V): not offered, and nothing written,
 *   On or Off;
 *   a PX30S on a system from before the steps (no boost frequencies), and a
 *   tree with no such files at all: not offered, nothing written.
 *
 *     cc -std=c11 -D_DEFAULT_SOURCE -Isrc -o cpuboost-check tools/cpuboost-check.c
 */
#include "device/pixel2_cpuboost.h"

#include <errno.h>
#include <stdlib.h>
#include <sys/stat.h>

static int fails;

static void ck(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

/* mkdir -p of the folder above root+path */
static void mkparents(const char *root, const char *path)
{
	char f[512], *s;

	snprintf(f, sizeof f, "%s%s", root, path);
	for (s = f + 1; (s = strchr(s, '/')); s++) {
		*s = '\0';
		mkdir(f, 0755);
		*s = '/';
	}
}

static void put(const char *root, const char *path, const void *data, size_t n)
{
	char f[512];
	FILE *o;

	mkparents(root, path);
	snprintf(f, sizeof f, "%s%s", root, path);
	o = fopen(f, "wb");
	if (!o) { perror(f); exit(2); }
	fwrite(data, 1, n, o);
	fclose(o);
}

static void puts_(const char *root, const char *path, const char *text) { put(root, path, text, strlen(text)); }

static void cell(const char *root, const char *path, unsigned v)
{
	unsigned char b[4] = { v >> 24, v >> 16, v >> 8, v };

	put(root, path, b, 4);
}

static bool is(const char *root, const char *path, const char *want)
{
	char buf[64];

	return px2_cb_read(root, path, buf, sizeof buf) && !strcmp(buf, want);
}

/* A Pixel 2's tree as its kernel shows it: cpu@0 on the table whose phandle
 * is `opp`, the PX30S table's phandle 0x7b, these boost frequencies */
static void unit(const char *root, unsigned opp, const char *boost_freqs, const char *top)
{
	cell(root, PX2_CB_DT "/cpus/cpu@0/operating-points-v2", opp);
	cell(root, PX2_CB_DT "/px30s-cpu0-opp-table/phandle", 0x7b);
	cell(root, PX2_CB_DT "/gkd-pixel2-cpu0-opp-table/phandle", 0x50);
	puts_(root, PX2_CB_CPUFREQ "/policy0/scaling_boost_frequencies", boost_freqs);
	puts_(root, PX2_CB_CPUFREQ "/policy0/cpuinfo_max_freq", top);
	puts_(root, PX2_CB_CPUFREQ "/policy0/scaling_max_freq", "1296000\n");
	puts_(root, PX2_CB_CPUFREQ "/boost", "0\n");
}

int main(void)
{
	char base[] = "/tmp/cpuboost-check.XXXXXX", root[600];

	if (!mkdtemp(base)) { perror("mkdtemp"); return 2; }

	printf("a PX30S with the steps:\n");
	snprintf(root, sizeof root, "%s/px30s", base);
	unit(root, 0x7b, "1416000 1512000 \n", "1296000\n");
	ck(px2_cpuboost_here(root), "CPU Boost is offered");
	/* The kernel's top with boost on, as it reads once boost is written */
	puts_(root, PX2_CB_CPUFREQ "/policy0/cpuinfo_max_freq", "1512000\n");
	ck(px2_cpuboost_set(root, true), "On is set");
	ck(is(root, PX2_CB_CPUFREQ "/boost", "1\n"), "boost 1");
	ck(is(root, PX2_CB_CPUFREQ "/policy0/scaling_max_freq", "1512000\n"),
	   "the ceiling at the top boost gives, 1512 MHz, not the 1296 a start may leave");
	puts_(root, PX2_CB_CPUFREQ "/policy0/cpuinfo_max_freq", "1296000\n");
	ck(px2_cpuboost_set(root, false), "Off is set");
	ck(is(root, PX2_CB_CPUFREQ "/boost", "0\n"), "boost 0");
	ck(is(root, PX2_CB_CPUFREQ "/policy0/scaling_max_freq", "1296000\n"), "the ceiling back at 1296 MHz");

	printf("a Pixel 2 with an RK3326 (the CRU, the RK3326 table and its own turbo step):\n");
	snprintf(root, sizeof root, "%s/rk3326", base);
	unit(root, 0x50, "1416000 \n", "1296000\n");
	ck(!px2_cpuboost_here(root), "CPU Boost is not offered");
	ck(!px2_cpuboost_set(root, true), "On sets nothing");
	ck(is(root, PX2_CB_CPUFREQ "/boost", "0\n"), "boost stays 0: 1416 MHz at 1.35 V stays out of reach");
	ck(is(root, PX2_CB_CPUFREQ "/policy0/scaling_max_freq", "1296000\n"), "the ceiling stays as it was");
	ck(!px2_cpuboost_set(root, false), "Off sets nothing either");
	ck(is(root, PX2_CB_CPUFREQ "/boost", "0\n"), "boost still 0");

	printf("a PX30S on a system from before the steps:\n");
	snprintf(root, sizeof root, "%s/old", base);
	unit(root, 0x7b, "\n", "1296000\n");
	ck(!px2_cpuboost_here(root), "CPU Boost is not offered");
	ck(!px2_cpuboost_set(root, true) && is(root, PX2_CB_CPUFREQ "/boost", "0\n"), "and On writes nothing");

	printf("no such files (another handheld's tree):\n");
	snprintf(root, sizeof root, "%s/none", base);
	mkdir(root, 0755);
	ck(!px2_cpuboost_here(root), "CPU Boost is not offered");
	ck(!px2_cpuboost_set(root, true), "and On sets nothing");

	{
		char cmd[700];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", base);
		if (system(cmd) != 0) fprintf(stderr, "could not remove %s\n", base);
	}
	if (fails) { printf("\n%d CPU Boost check(s) failed\n", fails); return 1; }
	printf("\nok: CPU Boost is offered and set only on a PX30S whose kernel has the steps\n");
	return 0;
}
