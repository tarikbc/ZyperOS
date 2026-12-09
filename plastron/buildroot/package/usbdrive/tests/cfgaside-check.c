/* SPDX-License-Identifier: GPL-3.0-or-later */
/* usbdrive's cfgaside.c on a gadget made in a folder, its mkdir and rmdir
 * those of configfs (fake_mkdir, fake_rmdir; cfgaside.c is built with
 * -Dmkdir=fake_mkdir -Drmdir=fake_rmdir): a configuration made gets its
 * MaxPower, bmAttributes and strings group, a strings/0x409 its
 * configuration file; a configuration is removed with them, and not while
 * a function's link or a strings/0x409 is in it.
 *
 * The case it is for (2026-12-03): USB Drive on a GKD Pixel 2 left
 * S40usbgadget's c.2 "Fed by a handheld" (NCM, 450 mA) beside the drive in
 * c.1, a Mac set configuration 2, got no drive, and usbrole held the input
 * to 450 mA. The drive must be the gadget's one configuration, and c.2 come
 * back as it was. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/cfgaside.h"

int fake_mkdir(const char *path, mode_t mode);
int fake_rmdir(const char *path);

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("  FAIL "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (f) { fputs(text, f); fclose(f); }
}

static void get(const char *path, char *out, size_t n)
{
	FILE *f = fopen(path, "r");

	out[0] = '\0';
	if (f) { if (!fgets(out, (int)n, f)) out[0] = '\0'; fclose(f); }
	out[strcspn(out, "\n")] = '\0';
}

/* The name of PATH's parent folder */
static const char *parent_name(const char *path, char *buf, size_t n)
{
	char *s;

	snprintf(buf, n, "%s", path);
	if ((s = strrchr(buf, '/'))) *s = '\0';
	return (s = strrchr(buf, '/')) ? s + 1 : buf;
}

int fake_mkdir(const char *path, mode_t mode)
{
	char buf[PATH_MAX], sub[PATH_MAX + 32];
	const char *up;

	if (mkdir(path, mode)) return -1;
	up = parent_name(path, buf, sizeof buf);
	if (!strcmp(up, "configs")) {           /* a configuration: its attributes and strings group */
		snprintf(sub, sizeof sub, "%s/MaxPower", path);
		put(sub, "2\n");
		snprintf(sub, sizeof sub, "%s/bmAttributes", path);
		put(sub, "0x80\n");
		snprintf(sub, sizeof sub, "%s/strings", path);
		mkdir(sub, 0755);
	} else if (!strcmp(up, "strings")) {    /* a language: its configuration string */
		snprintf(sub, sizeof sub, "%s/configuration", path);
		put(sub, "\n");
	}
	return 0;
}

int fake_rmdir(const char *path)
{
	char buf[PATH_MAX], sub[PATH_MAX + 300];
	const char *up = parent_name(path, buf, sizeof buf);
	struct dirent *e;
	struct stat st;
	DIR *d;

	if (!strcmp(up, "strings")) {
		snprintf(sub, sizeof sub, "%s/configuration", path);
		unlink(sub);
		return rmdir(path);
	}
	if (strcmp(up, "configs")) return rmdir(path);
	/* configfs: not while a link or a strings/<lang> is in it */
	if (!(d = opendir(path))) return -1;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.') continue;
		snprintf(sub, sizeof sub, "%s/%s", path, e->d_name);
		if (lstat(sub, &st)) continue;
		if (S_ISLNK(st.st_mode) || (S_ISDIR(st.st_mode) && strcmp(e->d_name, "strings"))) {
			closedir(d);
			errno = ENOTEMPTY;
			return -1;
		}
	}
	closedir(d);
	snprintf(sub, sizeof sub, "%s/strings", path);
	if (rmdir(sub) && errno != ENOENT) return -1;   /* not empty: a language still there */
	snprintf(sub, sizeof sub, "%s/MaxPower", path);
	unlink(sub);
	snprintf(sub, sizeof sub, "%s/bmAttributes", path);
	unlink(sub);
	return rmdir(path);
}

/* A configuration as S40usbgadget (or usbdrive) makes it */
static void make_cfg(const char *g, const char *name, const char *label, const char *power, const char *func)
{
	char p[PATH_MAX + 64], t[PATH_MAX + 64];

	snprintf(p, sizeof p, "%s/configs/%s", g, name);
	fake_mkdir(p, 0755);
	snprintf(p, sizeof p, "%s/configs/%s/strings/0x409", g, name);
	fake_mkdir(p, 0755);
	snprintf(p, sizeof p, "%s/configs/%s/strings/0x409/configuration", g, name);
	put(p, label);
	if (power) {
		snprintf(p, sizeof p, "%s/configs/%s/MaxPower", g, name);
		put(p, power);
	}
	snprintf(t, sizeof t, "%s/functions/%s", g, func);
	snprintf(p, sizeof p, "%s/configs/%s/%s", g, name, func);
	CHECK(symlink(t, p) == 0, "the test's %s link in %s not made", func, name);
}

static int exists(const char *g, const char *rest)
{
	char p[PATH_MAX + 64];
	struct stat st;

	snprintf(p, sizeof p, "%s/%s", g, rest);
	return lstat(p, &st) == 0;
}

static int configs(const char *g)
{
	char p[PATH_MAX + 16];
	struct dirent *e;
	int n = 0;
	DIR *d;

	snprintf(p, sizeof p, "%s/configs", g);
	if (!(d = opendir(p))) return -1;
	while ((e = readdir(d))) n += e->d_name[0] != '.';
	closedir(d);
	return n;
}

/* c.2 as S40usbgadget made it: "Fed by a handheld", 450, ncm.usb0 */
static void check_fed_cfg(const char *g, const char *when)
{
	char p[PATH_MAX + 64], v[PATH_MAX], want[PATH_MAX + 32];
	ssize_t n;

	snprintf(p, sizeof p, "%s/configs/c.2/strings/0x409/configuration", g);
	get(p, v, sizeof v);
	CHECK(!strcmp(v, "Fed by a handheld"), "%s: c.2's string '%s'", when, v);
	snprintf(p, sizeof p, "%s/configs/c.2/MaxPower", g);
	get(p, v, sizeof v);
	CHECK(!strcmp(v, "450"), "%s: c.2's MaxPower '%s', want 450", when, v);
	snprintf(p, sizeof p, "%s/configs/c.2/bmAttributes", g);
	get(p, v, sizeof v);
	CHECK(!strcmp(v, "0x80"), "%s: c.2's bmAttributes '%s'", when, v);
	snprintf(p, sizeof p, "%s/configs/c.2/ncm.usb0", g);
	n = readlink(p, v, sizeof v - 1);
	v[n > 0 ? n : 0] = '\0';
	snprintf(want, sizeof want, "%s/functions/ncm.usb0", g);
	CHECK(!strcmp(v, want), "%s: c.2's link to ncm.usb0 is '%s'", when, v);
}

static void gadget(char *g, size_t n, const char *base, const char *name)
{
	char p[PATH_MAX + 64];

	snprintf(g, n, "%s/%s", base, name);
	mkdir(g, 0755);
	snprintf(p, sizeof p, "%s/configs", g);
	mkdir(p, 0755);
	snprintf(p, sizeof p, "%s/functions", g);
	mkdir(p, 0755);
	snprintf(p, sizeof p, "%s/functions/ncm.usb0", g);
	mkdir(p, 0755);
	snprintf(p, sizeof p, "%s/functions/mass_storage.0", g);
	mkdir(p, 0755);
}

int main(int argc, char **argv)
{
	char base[PATH_MAX], g[PATH_MAX + 64], v[256], p[PATH_MAX + 128];
	cfg_aside_t a;

	if (argc < 2) return 2;
	snprintf(base, sizeof base, "%s", argv[1]);

	/* 1. The Pixel 2 in USB Drive: c.1 the drive, c.2 the fed one beside it */
	gadget(g, sizeof g, base, "px2");
	make_cfg(g, "c.1", "Mass Storage", NULL, "mass_storage.0");
	make_cfg(g, "c.2", "Fed by a handheld", "450\n", "ncm.usb0");
	CHECK(cfg_aside(g, &a) == 0, "the Pixel 2's c.2 was not set aside");
	CHECK(configs(g) == 1 && exists(g, "configs/c.1") && !exists(g, "configs/c.2"),
	      "while the card is the computer's, the gadget has %d configurations (want c.1 alone)", configs(g));
	CHECK(exists(g, "configs/c.1/mass_storage.0"), "c.1 lost the drive");
	snprintf(p, sizeof p, "%s/configs/c.1/strings/0x409/configuration", g);
	get(p, v, sizeof v);
	CHECK(!strcmp(v, "Mass Storage"), "c.1's string changed: '%s'", v);
	CHECK(a.n == 1 && !strcmp(a.c[0].name, "c.2") && a.c[0].nfuncs == 1 && !strcmp(a.c[0].funcs[0], "ncm.usb0"),
	      "what was kept: %d configurations, '%s', %d functions", a.n, a.n ? a.c[0].name : "", a.n ? a.c[0].nfuncs : 0);
	CHECK(cfg_back(g, &a) == 0 && a.n == 0, "c.2 did not come back whole");
	CHECK(configs(g) == 2, "after the drive, %d configurations (want 2)", configs(g));
	check_fed_cfg(g, "after the drive");
	CHECK(cfg_back(g, &a) == 0 && configs(g) == 2, "a second cfg_back changed something");

	/* 2. The Brick: c.1 alone, nothing to set aside */
	gadget(g, sizeof g, base, "brick");
	make_cfg(g, "c.1", "Mass Storage", NULL, "mass_storage.0");
	CHECK(cfg_aside(g, &a) == 0 && a.n == 0 && configs(g) == 1, "the Brick's gadget: %d set aside", a.n);
	CHECK(cfg_back(g, &a) == 0 && configs(g) == 1, "the Brick's gadget changed after");

	/* 3. One that will not go (something configfs keeps it for): no drive
	 * beside it, and every configuration as it was */
	gadget(g, sizeof g, base, "stuck");
	make_cfg(g, "c.1", "Mass Storage", NULL, "mass_storage.0");
	make_cfg(g, "c.2", "Fed by a handheld", "450\n", "ncm.usb0");
	make_cfg(g, "c.3", "Other", "100\n", "ncm.usb0");
	snprintf(p, sizeof p, "%s/configs/c.3/held", g);
	mkdir(p, 0755);
	CHECK(cfg_aside(g, &a) == -1, "a configuration that did not go was taken as set aside");
	CHECK(a.n == 0 && configs(g) == 3, "after a failed set-aside: %d kept, %d configurations (want 0, 3)", a.n, configs(g));
	check_fed_cfg(g, "after a failed set-aside");
	CHECK(exists(g, "configs/c.3/ncm.usb0") && exists(g, "configs/c.3/strings/0x409"),
	      "c.3 not made again after it would not go");

	/* 4. No gadget: no drive */
	snprintf(p, sizeof p, "%s/none", base);
	CHECK(cfg_aside(p, &a) == -1, "no gadget at all, and the drive would be offered");

	if (!fails)
		printf("  ok   cfgaside: while the card is the computer's the drive (c.1) is the gadget's one "
		       "configuration (the Pixel 2's c.2, \"Fed by a handheld\", set aside), c.2 back after with its "
		       "string, MaxPower 450, bmAttributes and link; the Brick's c.1 alone untouched; one that will not "
		       "go leaves every configuration as it was and no drive\n");
	return fails != 0;
}
