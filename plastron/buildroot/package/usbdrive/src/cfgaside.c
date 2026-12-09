/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * The gadget's configurations other than c.1, set aside while the card is
 * the computer's (cfgaside.h).
 */
#include "cfgaside.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define P_MAX (PATH_MAX + 64)

/* GADGET/configs/NAME, or GADGET/configs/NAME/REST; false when it does not fit */
static bool cfg_path(char *out, const char *gadget, const char *name, const char *rest)
{
	int n = snprintf(out, P_MAX, "%s/configs/%s%s%s", gadget, name, rest[0] ? "/" : "", rest);

	return n > 0 && n < P_MAX;
}

static void read_small(const char *path, char *out, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got = -1;

	if (fd >= 0) {
		got = read(fd, out, n - 1);
		close(fd);
	}
	out[got > 0 ? got : 0] = '\0';
	out[strcspn(out, "\n")] = '\0';
}

static int write_small(const char *path, const char *text)
{
	int fd = open(path, O_WRONLY | O_CLOEXEC), ok;

	if (fd < 0) return -1;
	ok = write(fd, text, strlen(text)) == (ssize_t)strlen(text) ? 0 : -1;
	close(fd);
	return ok;
}

/* A configuration made again from what was kept; what is already there
 * stays (a rollback of one only partly taken out) */
static int make_again(const char *gadget, const cfg_kept *k)
{
	char p[P_MAX], target[P_MAX];
	int bad = 0;

	if (!cfg_path(p, gadget, k->name, "") || (mkdir(p, 0755) && errno != EEXIST)) return -1;
	if (k->max_power[0] && (!cfg_path(p, gadget, k->name, "MaxPower") || write_small(p, k->max_power)))
		bad = 1;
	if (k->attributes[0] && (!cfg_path(p, gadget, k->name, "bmAttributes") || write_small(p, k->attributes)))
		bad = 1;
	if (k->has_label) {
		if (!cfg_path(p, gadget, k->name, "strings/0x409") || (mkdir(p, 0755) && errno != EEXIST) ||
		    !cfg_path(p, gadget, k->name, "strings/0x409/configuration") || write_small(p, k->label))
			bad = 1;
	}
	for (int i = 0; i < k->nfuncs; i++) {
		int n = snprintf(target, sizeof target, "%s/functions/%s", gadget, k->funcs[i]);

		if (n <= 0 || n >= (int)sizeof target || !cfg_path(p, gadget, k->name, k->funcs[i]) ||
		    (symlink(target, p) && errno != EEXIST))
			bad = 1;
	}
	return bad ? -1 : 0;
}

/* One configuration kept in *k, then taken out: nothing changes until all
 * of it is read, and a step that fails makes it again */
static int set_aside_one(const char *gadget, const char *name, cfg_kept *k)
{
	char p[P_MAX], target[P_MAX], links[CFG_FUNCS_MAX][256];
	int nlinks = 0;
	struct stat st;
	struct dirent *e;
	DIR *d;

	memset(k, 0, sizeof *k);
	if (snprintf(k->name, sizeof k->name, "%s", name) >= (int)sizeof k->name) return -1;
	if (cfg_path(p, gadget, name, "MaxPower")) read_small(p, k->max_power, sizeof k->max_power);
	if (cfg_path(p, gadget, name, "bmAttributes")) read_small(p, k->attributes, sizeof k->attributes);
	if (cfg_path(p, gadget, name, "strings/0x409") && stat(p, &st) == 0 && S_ISDIR(st.st_mode)) {
		k->has_label = true;
		if (cfg_path(p, gadget, name, "strings/0x409/configuration")) read_small(p, k->label, sizeof k->label);
	}
	/* Its functions: every link in it, by the function each one names */
	if (!cfg_path(p, gadget, name, "") || !(d = opendir(p))) return -1;
	while ((e = readdir(d))) {
		const char *base;
		ssize_t n;

		if (!cfg_path(p, gadget, name, e->d_name) || lstat(p, &st) || !S_ISLNK(st.st_mode)) continue;
		n = readlink(p, target, sizeof target - 1);
		if (nlinks == CFG_FUNCS_MAX || n <= 0 ||
		    snprintf(links[nlinks], sizeof links[0], "%s", e->d_name) >= (int)sizeof links[0]) {
			closedir(d);
			return -1;
		}
		target[n] = '\0';
		base = strrchr(target, '/');
		base = base ? base + 1 : target;
		if (snprintf(k->funcs[k->nfuncs], sizeof k->funcs[0], "%s", base) >= (int)sizeof k->funcs[0]) {
			closedir(d);
			return -1;
		}
		k->nfuncs++;
		nlinks++;
	}
	closedir(d);
	/* Taken out: the links, its 0x409, then the configuration */
	for (int i = 0; i < nlinks; i++)
		if (!cfg_path(p, gadget, name, links[i]) || unlink(p)) goto back;
	if (k->has_label && (!cfg_path(p, gadget, name, "strings/0x409") || rmdir(p))) goto back;
	if (!cfg_path(p, gadget, name, "") || rmdir(p)) goto back;
	return 0;
back:
	make_again(gadget, k);
	return -1;
}

/* c.2 before c.3: made again in the gadget's own order */
static int by_number(const void *a, const void *b)
{
	const char *x = strrchr(a, '.'), *y = strrchr(b, '.');
	long nx = x ? strtol(x + 1, NULL, 10) : 0, ny = y ? strtol(y + 1, NULL, 10) : 0;

	return nx != ny ? (nx < ny ? -1 : 1) : strcmp(a, b);
}

int cfg_aside(const char *gadget, cfg_aside_t *a)
{
	char p[P_MAX], names[CFG_ASIDE_MAX][32];
	int n = 0;
	struct stat st;
	struct dirent *e;
	DIR *d;

	a->n = 0;
	if (snprintf(p, sizeof p, "%s/configs", gadget) >= (int)sizeof p || !(d = opendir(p))) return -1;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.' || !strcmp(e->d_name, "c.1")) continue;
		if (!cfg_path(p, gadget, e->d_name, "") || stat(p, &st) || !S_ISDIR(st.st_mode)) continue;
		if (n == CFG_ASIDE_MAX || snprintf(names[n], sizeof names[0], "%s", e->d_name) >= (int)sizeof names[0]) {
			closedir(d);
			return -1;
		}
		n++;
	}
	closedir(d);
	qsort(names, (size_t)n, sizeof names[0], by_number);
	for (int i = 0; i < n; i++) {
		if (set_aside_one(gadget, names[i], &a->c[a->n])) {
			cfg_back(gadget, a);
			return -1;
		}
		a->n++;
	}
	return 0;
}

int cfg_back(const char *gadget, cfg_aside_t *a)
{
	int bad = 0;

	for (int i = 0; i < a->n; i++)
		if (make_again(gadget, &a->c[i])) bad = 1;
	a->n = 0;
	return bad ? -1 : 0;
}
