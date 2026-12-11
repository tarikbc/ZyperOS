/* SPDX-License-Identifier: GPL-3.0-or-later */
/* usbdrive's luns.c on a gadget made in a folder, with configfs's and
 * f_mass_storage's rules for mkdir, rmdir, symlink and unlink played by
 * fakes (luns.c is built with -Dmkdir=fake_mkdir -Drmdir=fake_rmdir
 * -Dsymlink=fake_symlink -Dunlink=fake_unlink):
 *   - mass_storage.0 made comes with lun.0 and its attributes (a default
 *     group); lun.0 cannot be removed (EPERM), the function only with no
 *     other LUN in it (ENOTEMPTY) and out of every configuration (EBUSY);
 *   - lun.N made only while the function is in no configuration (EBUSY,
 *     fsg_lun_make); removed while it is, the whole gadget goes
 *     (fsg_lun_drop unregisters it), which is counted here as a failure.
 * Then the drive's two LUNs made and removed in order, the export's end
 * only once both drives are ejected (luns_any_file, through drive.c's own
 * rule), and B taking both drives' media away. */
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/drive.h"
#include "../src/inquiry.h"
#include "../src/luns.h"

int fake_mkdir(const char *path, mode_t mode);
int fake_rmdir(const char *path);
int fake_symlink(const char *target, const char *path);
int fake_unlink(const char *path);

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("  FAIL "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static char G[PATH_MAX];          /* the stand-in gadget */
static char said[32][128];        /* what was done to the tree, in order */
static int nsaid;
static int busy, dropped;         /* a LUN made while linked; removed while linked */
static int refuse;                /* -1 none, or the LUN whose file the kernel will not open */

#define FN "functions/mass_storage.0"
#define LINK "configs/c.1/mass_storage.0"
#define P_MAX (PATH_MAX + 64)

static void note(const char *fmt, const char *path)
{
	const char *rel = !strncmp(path, G, strlen(G)) ? path + strlen(G) + 1 : path;

	if (nsaid < 32) snprintf(said[nsaid++], sizeof said[0], fmt, rel);
}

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

static const char *at(const char *rel)
{
	static char p[4][P_MAX];
	static int k;

	k = (k + 1) % 4;
	snprintf(p[k], sizeof p[k], "%s/%s", G, rel);
	return p[k];
}

static const char *attr(int lun, const char *name)
{
	static char v[4][PATH_MAX];
	static int k;
	char rel[128];

	k = (k + 1) % 4;
	snprintf(rel, sizeof rel, FN "/lun.%d/%s", lun, name);
	get(at(rel), v[k], sizeof v[k]);
	return v[k];
}

static bool there(const char *rel)
{
	struct stat st;

	return lstat(at(rel), &st) == 0;
}

static bool linked(void)
{
	struct stat st;

	return lstat(at(LINK), &st) == 0 && S_ISLNK(st.st_mode);
}

static const char *const ATTRS[] = { "file", "ro", "removable", "nofua", "cdrom", "inquiry_string",
                                     "forced_eject" };
#define NATTRS ((int)(sizeof ATTRS / sizeof ATTRS[0]))

/* A LUN's attributes, as f_mass_storage makes them: removable, read-write,
 * no file. The file of the LUN being refused is a folder, which an open
 * for writing refuses as the kernel refuses a device it cannot open. */
static void lun_attrs(const char *dir, int n)
{
	static const char *const V[NATTRS] = { "", "0", "1", "0", "0", "", "" };
	char p[P_MAX];

	for (int i = 0; i < NATTRS; i++) {
		snprintf(p, sizeof p, "%s/%s", dir, ATTRS[i]);
		if (i == 0 && n == refuse) mkdir(p, 0755);
		else put(p, V[i]);
	}
}

static void lun_gone(const char *dir)
{
	char p[P_MAX];

	for (int i = 0; i < NATTRS; i++) {
		snprintf(p, sizeof p, "%s/%s", dir, ATTRS[i]);
		if (rmdir(p)) unlink(p);
	}
	rmdir(dir);
}

static const char *base(const char *path)
{
	const char *s = strrchr(path, '/');

	return s ? s + 1 : path;
}

int fake_mkdir(const char *path, mode_t mode)
{
	char p[P_MAX];

	note("mkdir %s", path);
	if (!strncmp(base(path), "mass_storage.", 13)) {
		if (mkdir(path, mode)) return -1;
		snprintf(p, sizeof p, "%s/lun.0", path);
		mkdir(p, 0755);
		lun_attrs(p, 0);
		return 0;
	}
	if (!strncmp(base(path), "lun.", 4)) {
		int n = atoi(base(path) + 4);

		if (n == 0) { errno = EEXIST; return -1; }
		if (linked()) { busy++; errno = EBUSY; return -1; }
		if (mkdir(path, mode)) return -1;
		lun_attrs(path, n);
		return 0;
	}
	return mkdir(path, mode);
}

int fake_rmdir(const char *path)
{
	char p[P_MAX];
	DIR *d;
	struct dirent *e;

	note("rmdir %s", path);
	if (!strncmp(base(path), "lun.", 4)) {
		if (atoi(base(path) + 4) == 0) { errno = EPERM; return -1; }
		if (linked()) dropped++;
		lun_gone(path);
		return 0;
	}
	if (!strncmp(base(path), "mass_storage.", 13)) {
		if (linked()) { errno = EBUSY; return -1; }
		if ((d = opendir(path))) {
			while ((e = readdir(d)))
				if (!strncmp(e->d_name, "lun.", 4) && strcmp(e->d_name, "lun.0")) {
					closedir(d);
					errno = ENOTEMPTY;
					return -1;
				}
			closedir(d);
		}
		snprintf(p, sizeof p, "%s/lun.0", path);
		lun_gone(p);
		return rmdir(path);
	}
	return rmdir(path);
}

int fake_symlink(const char *target, const char *path)
{
	note("link %s", path);
	return symlink(target, path);
}

int fake_unlink(const char *path)
{
	note("unlink %s", path);
	return unlink(path);
}

static void fresh(void)
{
	char cmd[P_MAX + 16];

	snprintf(cmd, sizeof cmd, "rm -rf '%s'", G);
	if (system(cmd)) { /* made again below either way */ }
	mkdir(G, 0755);
	mkdir(at("functions"), 0755);
	mkdir(at("configs"), 0755);
	mkdir(at("configs/c.1"), 0755);
	nsaid = busy = dropped = 0;
	refuse = -1;
}

/* What was done since `from`, against `want` (NULL-ended) */
static void done(const char *what, int from, const char *const *want)
{
	int i = 0;

	for (; want[i]; i++)
		CHECK(from + i < nsaid && !strcmp(said[from + i], want[i]), "%s: step %d is \"%s\", not \"%s\"", what,
		      i + 1, from + i < nsaid ? said[from + i] : "(none)", want[i]);
	CHECK(from + i == nsaid, "%s: %d steps, not %d", what, nsaid - from, i);
}

/* The refused LUN's file as the kernel has it after the refusal: empty,
 * and an empty write (luns_off's) taken */
static void unrefuse(int lun)
{
	char rel[64];

	snprintf(rel, sizeof rel, FN "/lun.%d/file", lun);
	if (!rmdir(at(rel))) put(at(rel), "");
}

static void eject(int lun)
{
	char rel[64];

	/* the computer's START STOP UNIT: the kernel closes the LUN's file */
	snprintf(rel, sizeof rel, FN "/lun.%d/file", lun);
	put(at(rel), "");
}

int main(int argc, char **argv)
{
	const luns_drive both[2] = { { "/dev/mmcblk0p3", INQUIRY }, { "/dev/mmcblk1p1", INQUIRY_SECOND } };
	drv_wait w;
	int k;

	if (argc < 2) {
		fprintf(stderr, "usage: luns-check DIR\n");
		return 2;
	}
	snprintf(G, sizeof G, "%s", argv[1]);

	printf("the stand-in plays configfs's rules\n");
	fresh();
	fake_mkdir(at(FN), 0755);
	fake_symlink(at(FN), at(LINK));
	CHECK(fake_mkdir(at(FN "/lun.1"), 0755) && errno == EBUSY && busy == 1, "a LUN made while linked was let be");
	fake_unlink(at(LINK));
	fake_mkdir(at(FN "/lun.1"), 0755);
	CHECK(fake_rmdir(at(FN)) && errno == ENOTEMPTY, "the function removed with lun.1 in it");
	fake_symlink(at(FN), at(LINK));
	fake_rmdir(at(FN "/lun.1"));
	CHECK(dropped == 1, "lun.1 removed while linked was not counted");
	CHECK(fake_rmdir(at(FN "/lun.0")) && errno == EPERM, "lun.0 removed");

	printf("one drive: the games partition, as before\n");
	fresh();
	CHECK(luns_on(G, both, 1) == 1, "one drive did not take");
	done("one drive made", 0, (const char *const[]){ "mkdir " FN, "link " LINK, NULL });
	CHECK(!strcmp(attr(0, "file"), "/dev/mmcblk0p3"), "lun.0's file is \"%s\"", attr(0, "file"));
	CHECK(!strcmp(attr(0, "inquiry_string"), INQUIRY), "lun.0's inquiry is \"%s\"", attr(0, "inquiry_string"));
	CHECK(!strcmp(attr(0, "removable"), "1") && !strcmp(attr(0, "ro"), "0") && !strcmp(attr(0, "nofua"), "0"),
	      "lun.0 not removable, read-write, FUA honored");
	CHECK(!there(FN "/lun.1"), "a second LUN with no second card");
	memset(&w, 0, sizeof w);
	CHECK(drv_wait_bus(&w, false, luns_any_file(G, 1), true, false, 1000) == DRV_STAY, "one drive in: ended");
	eject(0);
	CHECK(drv_wait_bus(&w, false, luns_any_file(G, 1), true, false, 2000) == DRV_EJECTED, "one drive ejected: not ended");
	k = nsaid;
	CHECK(luns_off(G), "one drive's function did not come down whole");
	done("one drive removed", k, (const char *const[]){ "unlink " LINK, "rmdir " FN, NULL });
	CHECK(!there(FN) && !there(LINK), "something of the drive left");

	printf("two drives: the second card as lun.1, made and removed in order\n");
	fresh();
	CHECK(luns_on(G, both, 2) == 2, "two drives did not take");
	done("two drives made", 0, (const char *const[]){ "mkdir " FN, "mkdir " FN "/lun.1", "link " LINK, NULL });
	CHECK(!busy, "lun.1 made after the function was linked (fsg_lun_make: EBUSY)");
	CHECK(!strcmp(attr(0, "file"), "/dev/mmcblk0p3") && !strcmp(attr(0, "inquiry_string"), INQUIRY),
	      "lun.0 is \"%s\" \"%s\"", attr(0, "file"), attr(0, "inquiry_string"));
	CHECK(!strcmp(attr(1, "file"), "/dev/mmcblk1p1"), "lun.1's file is \"%s\"", attr(1, "file"));
	CHECK(!strcmp(attr(1, "inquiry_string"), INQUIRY_SECOND), "lun.1's inquiry is \"%s\"", attr(1, "inquiry_string"));
	CHECK(!strcmp(attr(1, "removable"), "1") && !strcmp(attr(1, "ro"), "0") && !strcmp(attr(1, "nofua"), "0"),
	      "lun.1 not removable, read-write, FUA honored");
	/* The computer ejects the system card's drive first: the second is
	 * still its own, so the export goes on; then the second */
	memset(&w, 0, sizeof w);
	CHECK(drv_wait_bus(&w, false, luns_any_file(G, 2), true, false, 1000) == DRV_STAY, "both in: ended");
	eject(0);
	CHECK(luns_any_file(G, 2), "lun.1 still in, read as none");
	CHECK(drv_wait_bus(&w, false, luns_any_file(G, 2), true, false, 2000) == DRV_STAY,
	      "ended with the second card's drive still on the computer");
	eject(1);
	CHECK(drv_wait_bus(&w, false, luns_any_file(G, 2), true, false, 3000) == DRV_EJECTED,
	      "both ejected: not ended");
	/* The other way round */
	put(at(FN "/lun.0/file"), "/dev/mmcblk0p3");
	put(at(FN "/lun.1/file"), "/dev/mmcblk1p1");
	memset(&w, 0, sizeof w);
	drv_wait_step(&w, true, luns_any_file(G, 2), true, false, 1000);
	eject(1);
	CHECK(drv_wait_step(&w, true, luns_any_file(G, 2), true, false, 2000) == DRV_STAY,
	      "ended with the system card's drive still on the computer");
	eject(0);
	CHECK(drv_wait_step(&w, true, luns_any_file(G, 2), true, false, 3000) == DRV_EJECTED, "both ejected: not ended");
	/* B: both drives' media taken away */
	luns_eject(G, 2);
	CHECK(!strcmp(attr(0, "forced_eject"), "1") && !strcmp(attr(1, "forced_eject"), "1"),
	      "B took away \"%s\" and \"%s\": not both drives", attr(0, "forced_eject"), attr(1, "forced_eject"));
	put(at(FN "/lun.0/file"), "/dev/mmcblk0p3");
	put(at(FN "/lun.1/file"), "/dev/mmcblk1p1");
	k = nsaid;
	CHECK(luns_off(G), "two drives' function did not come down whole");
	done("two drives removed", k,
	     (const char *const[]){ "unlink " LINK, "rmdir " FN "/lun.1", "rmdir " FN, NULL });
	CHECK(!dropped, "lun.1 removed while the function was linked (fsg_lun_drop takes the gadget down)");
	CHECK(!there(FN) && !there(LINK), "something of the drives left");

	printf("a second card the kernel will not open: the system card alone\n");
	fresh();
	refuse = 1;
	CHECK(luns_on(G, both, 2) == 1, "lun.1's refusal not said");
	done("lun.1 refused", 0,
	     (const char *const[]){ "mkdir " FN, "mkdir " FN "/lun.1", "rmdir " FN "/lun.1", "link " LINK, NULL });
	CHECK(!there(FN "/lun.1") && !strcmp(attr(0, "file"), "/dev/mmcblk0p3"), "lun.1 left, or lun.0 without its file");
	CHECK(!dropped && !busy, "lun.1 refused out of order");
	CHECK(luns_off(G), "the function did not come down whole");

	printf("the games partition refused: nothing exported\n");
	fresh();
	refuse = 0;
	CHECK(luns_on(G, both, 2) == 0, "exported with lun.0 refused");
	CHECK(!there(LINK) && !there(FN "/lun.1"), "linked, or lun.1 made, with lun.0 refused");
	unrefuse(0);
	CHECK(luns_off(G), "the half-made function did not come down whole");
	CHECK(!there(FN), "the function left");
	fresh();
	CHECK(luns_on(G, both, 0) == 0 && luns_on(G, both, LUNS_MAX + 1) == 0 && !there(FN),
	      "made with no drive, or with more than LUNS_MAX");

	if (fails) {
		printf("luns-check: %d failed\n", fails);
		return 1;
	}
	printf("luns-check: all passed\n");
	return 0;
}
