/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-rootswitch: the Brick's initramfs (plastron's brick-rootswitch).
 * How it reads the kernel's line (src/cmdline.h): the slot's root partition
 * the boot script names, and a developer's root update. And that update's
 * write (src/rootwrite.h), on a slow stand-in card with a stand-in watchdog,
 * a pipe whose bytes are the pets: the watchdog petted before every chunk
 * written and every chunk read back, so the longest stretch without a pet
 * is one chunk's, not the whole copy's; each write on the card before its
 * call returns (O_DSYNC); and the magic close's "V" once the root is
 * written and checked, never after a failed one. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "cmdline.h"

/* The stand-in card, before rootwrite.h, which takes these in place of the
 * card's own */
#define ROOTWRITE_CHECK
static ssize_t card_read(int fd, void *to, size_t n, off_t at);
static ssize_t card_write(int fd, const void *from, size_t n, off_t at);
static int card_drop_cache(int fd);
#include "rootwrite.h"

static int fails, checks;

static void ck(int cond, const char *what)
{
	checks++;
	if (!cond) {
		fails++;
		printf("  FAIL %s\n", what);
	}
}

/* The slow card: each chunk's write takes WRITE_MS and each read READ_MS, so
 * the copy of a root of a few dozen chunks lasts about half a second, which
 * stands in for a real card's minute; a quarter of it stands in for the
 * watchdog's 16 s. The root partition is in memory: what is written there
 * and read back never waits on this computer's own disk, so the times are
 * the stand-in's and nothing else's */
#define WRITE_MS 12
#define READ_MS 3
#define CHUNKS 24
#define TAIL 12345

static struct {
	int slow;            /* the card's pace on */
	int update;          /* the update's file, to tell its reads from the root's */
	unsigned char *card; /* the root partition */
	off_t card_size;
	int dog;             /* the stand-in watchdog's read end, the pets; -1 none */
	int dropped;         /* the page cache dropped before the read back */
	off_t corrupt_at;    /* a read back that differs there, -1 none */
	double start, end;   /* the copy's */
	double last;         /* the last pet seen */
	double longest;      /* the longest stretch seen without a pet */
	long pets, magic;    /* bytes the watchdog got, and of them "V"s */
	int last_byte;
	long pets_at_write, pets_at_read;   /* the count at the chunk before */
	long writes, unpetted_writes, buffered_writes;
	long root_reads, unpetted_reads, reads_before_drop;
} g;

static double now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

/* The pets the watchdog got since the last look, timed now */
static void dog_look(void)
{
	unsigned char b[256];
	ssize_t n, i;
	double t;

	if (g.dog < 0)
		return;
	t = now();
	while ((n = read(g.dog, b, sizeof b)) > 0) {
		for (i = 0; i < n; i++) {
			if (b[i] == 'V')
				g.magic++;
			g.pets++;
			g.last_byte = b[i];
		}
		if (t - g.last > g.longest)
			g.longest = t - g.last;
		g.last = t;
	}
}

static void pace(int ms)
{
	if (g.slow)
		usleep(ms * 1000);
}

static ssize_t card_read(int fd, void *to, size_t n, off_t at)
{
	ssize_t r;

	dog_look();
	if (fd != g.update) {
		g.root_reads++;
		if (!g.dropped)
			g.reads_before_drop++;
		if (g.pets == g.pets_at_read)
			g.unpetted_reads++;
		g.pets_at_read = g.pets;
	}
	pace(READ_MS);
	if (fd == g.update)
		return pread(fd, to, n, at);
	if (at < 0 || at > g.card_size)
		return -1;
	r = (ssize_t)(g.card_size - at < (off_t)n ? g.card_size - at : (off_t)n);
	memcpy(to, g.card + at, (size_t)r);
	if (r > 0 && g.corrupt_at >= at && g.corrupt_at < at + r)
		((unsigned char *)to)[g.corrupt_at - at] ^= 0xff;
	return r;
}

static ssize_t card_write(int fd, const void *from, size_t n, off_t at)
{
	int flags = fcntl(fd, F_GETFL);

	dog_look();
	g.writes++;
	if (flags < 0 || !(flags & O_DSYNC))
		g.buffered_writes++;
	if (g.pets == g.pets_at_write)
		g.unpetted_writes++;
	g.pets_at_write = g.pets;
	pace(WRITE_MS);
	if (fd == g.update || at < 0 || at + (off_t)n > g.card_size)
		return -1;
	memcpy(g.card + at, from, n);
	return (ssize_t)n;
}

static int card_drop_cache(int fd)
{
	(void)fd;
	g.dropped = 1;
	return 0;
}

/* A root of CHUNKS chunks and a tail over a partition of zeros 3 chunks
 * bigger (in memory; its file only for write_root's open and fsync):
 * write_root's answer, with the stand-in watchdog or none, a slow card or
 * not, a read back that differs at corrupt_at (-1 none); same says whether
 * the partition then holds the root */
static int run(const char *dir, int slow, int with_dog, off_t corrupt_at, int *same)
{
	char update_path[512], root_path[512];
	static unsigned char a[CHUNK];
	off_t length = (off_t)CHUNKS * CHUNK + TAIL, at;
	int fds[2] = { -1, -1 }, update, root, rc, i;

	snprintf(update_path, sizeof update_path, "%s/root-update.squashfs", dir);
	snprintf(root_path, sizeof root_path, "%s/root-partition", dir);
	update = open(update_path, O_RDWR | O_CREAT | O_TRUNC, 0644);
	root = open(root_path, O_RDWR | O_CREAT | O_TRUNC, 0644);
	if (update < 0 || root < 0)
		return -2;
	for (at = 0; at < length; at += CHUNK) {
		size_t n = length - at < CHUNK ? length - at : CHUNK;

		for (i = 0; i < (int)n; i++)
			a[i] = (unsigned char)((at / CHUNK) * 31 + i * 7);
		if (pwrite(update, a, n, at) != (ssize_t)n)
			return -2;
	}
	if (ftruncate(root, length + 3 * CHUNK) != 0)
		return -2;
	close(root);
	if (with_dog && (pipe(fds) != 0 || fcntl(fds[0], F_SETFL, O_NONBLOCK) != 0))
		return -2;

	memset(&g, 0, sizeof g);
	g.card_size = length + 3 * CHUNK;
	g.card = calloc(1, (size_t)g.card_size);
	if (!g.card)
		return -2;
	g.slow = slow;
	g.update = update;
	g.dog = fds[0];
	g.corrupt_at = corrupt_at;
	g.start = g.last = now();
	rc = write_root(update, length, root_path, fds[1]);
	g.end = now();
	if (with_dog) {
		close(fds[1]);
		dog_look();
		if (g.end - g.last > g.longest)
			g.longest = g.end - g.last;
		close(fds[0]);
	}

	*same = 1;
	for (at = 0; at < length; at += CHUNK) {
		size_t n = length - at < CHUNK ? length - at : CHUNK;

		if (pread(update, a, n, at) != (ssize_t)n || memcmp(a, g.card + at, n) != 0)
			*same = 0;
	}
	free(g.card);
	g.card = NULL;
	close(update);
	unlink(update_path);
	unlink(root_path);
	return rc;
}

static void update_checks(const char *dir)
{
	char what[256];
	double copy;
	int same, rc;
	long chunks = CHUNKS + 1;

	printf("a root update of %d chunks and a tail, on a slow card, with the watchdog\n", CHUNKS);
	rc = run(dir, 1, 1, -1, &same);
	copy = g.end - g.start;
	ck(rc == 0 && same, "written and read back: the root partition holds it");
	ck(g.writes == chunks && g.root_reads == chunks, "every chunk written once and read back once");
	snprintf(what, sizeof what, "a pet before every chunk written (%ld of %ld with none since the chunk before)",
		 g.unpetted_writes, g.writes);
	ck(g.unpetted_writes == 0, what);
	snprintf(what, sizeof what, "a pet before every chunk read back (%ld of %ld with none since the chunk before)",
		 g.unpetted_reads, g.root_reads);
	ck(g.unpetted_reads == 0, what);
	snprintf(what, sizeof what, "the longest stretch without a pet under a quarter of the copy (%.0f ms of %.0f ms)",
		 g.longest * 1000, copy * 1000);
	ck(g.longest < copy / 4, what);
	printf("  the longest stretch without a pet: %.0f ms of the copy's %.0f ms (%ld pets)\n",
	       g.longest * 1000, copy * 1000, g.pets);
	snprintf(what, sizeof what, "each write on the card before it returns, O_DSYNC (%ld of %ld buffered)",
		 g.buffered_writes, g.writes);
	ck(g.buffered_writes == 0, what);
	ck(g.reads_before_drop == 0, "read back after the page cache is dropped");
	ck(g.magic == 1 && g.last_byte == 'V', "handed on last: the magic close's V, once");

	printf("a root update whose read back differs\n");
	rc = run(dir, 0, 1, (off_t)7 * CHUNK + 4321, &same);
	ck(rc != 0, "the update failed");
	ck(g.pets > 0, "petted while it worked");
	ck(g.magic == 0, "nothing handed on, no V: the watchdog keeps running");

	printf("a root update with no watchdog\n");
	rc = run(dir, 0, 0, -1, &same);
	ck(rc == 0 && same, "written and read back all the same");
}

int main(void)
{
	char dev[32];
	char longer[200];
	char dir[256];
	const char *tmp = getenv("TMPDIR");

	ck(root_from_cmdline("console=ttyS0 rdinit=/rdinit zyperos.root=/dev/mmcblk0p4 zyperos.slot=b",
	                     dev, sizeof dev) && !strcmp(dev, "/dev/mmcblk0p4"), "slot b's root, partition 4");
	ck(root_from_cmdline("zyperos.root=/dev/mmcblk0p2\n", dev, sizeof dev) && !strcmp(dev, "/dev/mmcblk0p2"),
	   "slot a's root, first on the line, a newline after");
	ck(!root_from_cmdline("console=ttyS0 rdinit=/rdinit cma=64M", dev, sizeof dev),
	   "no zyperos.root=: the name lookup");
	ck(!root_from_cmdline("xzyperos.root=/dev/mmcblk0p4", dev, sizeof dev),
	   "only a word of its own");
	ck(!root_from_cmdline("zyperos.root=mmcblk0p4", dev, sizeof dev) &&
	   !root_from_cmdline("zyperos.root=/dev/ zyperos.slot=a", dev, sizeof dev) &&
	   !root_from_cmdline("zyperos.root= zyperos.slot=a", dev, sizeof dev),
	   "not a device: the name lookup");
	memset(longer, 'a', sizeof longer);
	memcpy(longer, "zyperos.root=/dev/", 18);
	longer[sizeof longer - 1] = 0;
	ck(!root_from_cmdline(longer, dev, sizeof dev), "a device longer than the buffer: the name lookup");
	ck(update_from_cmdline("cma=64M bootscr=1 rootupdate=1 zyperos.root=/dev/mmcblk0p2"),
	   "rootupdate=1 between words");
	ck(update_from_cmdline("bootscr=1 rootupdate=1"), "rootupdate=1 last");
	ck(!update_from_cmdline("bootscr=1 rootupdate=10") && !update_from_cmdline("bootscr=1 xrootupdate=1") &&
	   !update_from_cmdline("bootscr=1"), "no update unless the word is rootupdate=1");

	snprintf(dir, sizeof dir, "%s/rootswitch-check.XXXXXX", tmp && *tmp ? tmp : "/tmp");
	if (!mkdtemp(dir)) {
		printf("rootswitch: no scratch folder (%s)\n", strerror(errno));
		return 1;
	}
	update_checks(dir);
	rmdir(dir);

	if (fails) {
		printf("rootswitch: %d of %d checks failed\n", fails, checks);
		return 1;
	}
	printf("rootswitch: %d checks passed\n", checks);
	return 0;
}
