/* SPDX-License-Identifier: GPL-3.0-only */
/* Why the port that ran last closed. See src/portclosed.h. */
#include "portclosed.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>

#include "portwhy.h"

bool port_ran_read(const char *file, port_ran *r)
{
	FILE *f = fopen(file, "r");
	bool ok;
	char *nl = NULL;

	memset(r, 0, sizeof *r);
	if (!f) return false;
	ok = fscanf(f, "%ld %d", &r->seconds, &r->status) == 2 && fgetc(f) == '\n' &&
	     fgets(r->path, sizeof r->path, f) && (nl = strchr(r->path, '\n'));
	fclose(f);
	if (nl) *nl = 0;
	return ok && r->path[0] == '/' && r->seconds >= 0;
}

/* A runtime's file, NAME.squashfs; or one with its version after the name,
 * as Weston's (weston_pkg_0.2.squashfs), which its script starts by no name */
static bool runtime_there(const char *libs, const char *name)
{
	static const char END[] = ".squashfs";
	DIR *d = opendir(libs);
	const size_t n = strlen(name), z = sizeof END - 1;
	struct dirent *e;
	bool there = false;

	if (!d) return false;
	while (!there && (e = readdir(d))) {
		size_t len = strlen(e->d_name);

		there = len >= n + z && !strncmp(e->d_name, name, n) && !strcmp(e->d_name + len - z, END) &&
		        (len == n + z || e->d_name[n] == '_');
	}
	closedir(d);
	return there;
}

/* The log a line at a time: it is as long as two megabytes. A line longer
 * than `l` is none of those portwhy_line knows, and is passed over whole */
static bool read_log(const char *log, portwhy *w)
{
	char l[4096];
	FILE *f = fopen(log, "r");
	bool cut = false;

	if (!f) return false;
	while (fgets(l, sizeof l, f)) {
		size_t n = strcspn(l, "\n");
		bool whole = l[n] == '\n' || n < sizeof l - 1;

		if (whole && !cut) portwhy_line(w, l, n);
		cut = !whole;
	}
	fclose(f);
	return true;
}

cq_id port_closed_why(const port_ran *r, const char *log, const char *libs, char *name, int n)
{
	portwhy w = { 0 };
	portwhy_cause cause;

	snprintf(name, (size_t)n, "%s", "");
	if (!read_log(log, &w)) return CQ_COUNT;
	cause = portwhy_say(&w, r->seconds);
	if (cause == PORTWHY_NONE) return CQ_COUNT;
	snprintf(name, (size_t)n, "%s", w.name);
	switch (cause) {
	case PORTWHY_NONE:        break;
	case PORTWHY_LIBRARY:     return CQ_WHY_LIBRARY;
	case PORTWHY_BAD_LIBRARY: return CQ_WHY_BAD_LIBRARY;
	case PORTWHY_OLD_PORT:    return CQ_WHY_OLD_PORT;
	case PORTWHY_OLD_SYSTEM:  return CQ_WHY_OLD_SYSTEM;
	case PORTWHY_RUNTIME:     return runtime_there(libs, w.name) ? CQ_WHY_BAD_RUNTIME : CQ_COUNT;
	case PORTWHY_BAD_RUNTIME: return CQ_WHY_BAD_RUNTIME;
	case PORTWHY_PROGRAM:     return CQ_WHY_PROGRAM;
	case PORTWHY_RETROARCH:   return CQ_WHY_RETROARCH;
	case PORTWHY_PORTMASTER:  return CQ_WHY_PORTMASTER;
	case PORTWHY_MEMORY:      return CQ_WHY_MEMORY;
	case PORTWHY_FILES:       return CQ_WHY_FILES;
	case PORTWHY_CRASH:       return CQ_WHY_CRASH;
	}
	return CQ_COUNT;
}
