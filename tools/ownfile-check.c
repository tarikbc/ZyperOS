/* SPDX-License-Identifier: GPL-3.0-only */
/* A file of ZyperOS's own on the card against the system's copy
 * (src/ownfile.h), and a damaged one written again: what check-ownfile holds. Two folders of its own in a
 * temporary one stand for the card's ZyperOS and the image's. */
#include "../src/ownfile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define SIZE 584008           /* 1.1.2's Diatom on the Pixel 2: no whole number of steps */

static int fails;
static char top[256], card[300], sys_[300];
static unsigned char good[SIZE + 10];

static void put(const char *dir, const char *name, const void *p, size_t n)
{
	char path[600];
	FILE *f;

	snprintf(path, sizeof path, "%s/%s", dir, name);
	if (!(f = fopen(path, "wb")) || fwrite(p, 1, n, f) != n || fclose(f)) { perror(path); exit(1); }
}

static void drop(const char *name)
{
	char path[600];

	snprintf(path, sizeof path, "%s/%s", card, name);
	if (remove(path) != 0) perror(path);
}

static void want(const char *what, own_state state, long long at, const char *text)
{
	own_file f = ownfile_check(card, sys_, "diatom");
	char said[256];

	ownfile_say(&f, "diatom", said, sizeof said);
	if (f.state == state && (at < 0 || f.at == at) && strstr(said, text) && (*text || !said[0])) {
		printf("  ok   %s: %s\n", what, said[0] ? said : "(nothing said)");
		return;
	}
	printf("  FAIL %s: state %d at %lld, \"%s\"\n", what, (int)f.state, f.at, said);
	fails++;
}

/* The good file with `n` bytes from `at` on turned over (zeros: made 0) */
static void damaged(size_t at, size_t n, int zeros)
{
	static unsigned char b[SIZE];

	memcpy(b, good, SIZE);
	for (size_t i = at; i < at + n && i < SIZE; i++) b[i] = zeros ? 0 : (unsigned char)~b[i];
	put(card, "diatom", b, SIZE);
}

static int same_as(const char *name, const void *p, size_t n)
{
	static unsigned char b[SIZE + 20];
	char path[600];
	FILE *f;
	size_t got;

	snprintf(path, sizeof path, "%s/%s", card, name);
	if (!(f = fopen(path, "rb"))) return 0;
	got = fread(b, 1, sizeof b, f);
	fclose(f);
	return got == n && !memcmp(b, p, n);
}

static int there(const char *name)
{
	char path[600];

	snprintf(path, sizeof path, "%s/%s", card, name);
	return access(path, F_OK) == 0;
}

static void must(const char *what, int yes)
{
	printf("  %s %s\n", yes ? "ok  " : "FAIL", what);
	if (!yes) fails++;
}

/* The repair: what it does to the card, and what it refuses */
static void repairs(void)
{
	static unsigned char bad[SIZE];
	char why[200], path[600];

	memcpy(bad, good, SIZE);
	memset(bad + 65536, 0, 65536);
	put(card, "diatom", bad, SIZE);
	must("a damaged one written again", ownfile_repair(card, sys_, "diatom", why, sizeof why) && !why[0]);
	must("the system's in its place", same_as("diatom", good, SIZE));
	must("the damaged one kept beside it", same_as("diatom.damaged", bad, SIZE));
	must("nothing else left", !there("diatom.new"));
	must("a whole one refused", !ownfile_repair(card, sys_, "diatom", why, sizeof why));

	bad[5000] ^= 1;
	put(card, "diatom", bad, SIZE);
	must("damaged a second time: refused", !ownfile_repair(card, sys_, "diatom", why, sizeof why) &&
	     strstr(why, "before"));
	must("and left as it is", same_as("diatom", bad, SIZE) && !there("diatom.new"));
	drop("diatom.damaged");

	/* A folder where the new one would go: it cannot be written */
	snprintf(path, sizeof path, "%s/diatom.new", card);
	mkdir(path, 0755);
	must("no new one could be written: refused", !ownfile_repair(card, sys_, "diatom", why, sizeof why) &&
	     strstr(why, "could not be written"));
	must("and left as it is", same_as("diatom", bad, SIZE) && !there("diatom.damaged"));
	rmdir(path);

	put(card, "diatom", good, 70000);
	must("one cut short written again", ownfile_repair(card, sys_, "diatom", why, sizeof why) &&
	     same_as("diatom", good, SIZE) && same_as("diatom.damaged", good, 70000));
	drop("diatom.damaged");
	drop("diatom");
	must("one that is gone: refused", !ownfile_repair(card, sys_, "diatom", why, sizeof why) && !there("diatom"));

	/* Another build of it, somebody's own: a program with another header */
	memcpy(bad, good, SIZE);
	bad[40] ^= 0x11;
	bad[70000] ^= 1;
	put(card, "diatom", bad, SIZE);
	want("another build of it", OWN_OTHER, 40, "is another build than the system's");
	must("another build: refused", !ownfile_repair(card, sys_, "diatom", why, sizeof why) &&
	     same_as("diatom", bad, SIZE) && !there("diatom.damaged"));
	put(card, "diatom", good, SIZE);
}

int main(void)
{
	char path[600];

	snprintf(top, sizeof top, "%s/ownfile-XXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
	if (!mkdtemp(top)) { perror(top); return 1; }
	snprintf(card, sizeof card, "%s/card", top);
	snprintf(sys_, sizeof sys_, "%s/system", top);
	if (mkdir(card, 0755) || mkdir(sys_, 0755)) { perror(top); return 1; }
	for (size_t i = 0; i < sizeof good; i++) good[i] = (unsigned char)(1 + (i * 31 + i / 251) % 255);
	memcpy(good, "\177ELF", 4);
	put(sys_, "diatom", good, SIZE);
	put(sys_, "VERSION", "1.1.3\n", 6);
	put(card, "VERSION", "1.1.3\n", 6);

	put(card, "diatom", good, SIZE);
	want("the same", OWN_SAME, -1, "is the system's own");
	damaged(0, 1, 0);
	want("its first byte", OWN_DIFFERS, 0, "from byte 0 of 584008");
	damaged(300001, 1, 0);
	want("one in the middle", OWN_DIFFERS, 300001, "from byte 300001 of 584008");
	damaged(SIZE - 1, 1, 0);
	want("its last byte", OWN_DIFFERS, SIZE - 1, "from byte 584007 of 584008");
	damaged(65536, 65536, 1);
	want("a block of zeros", OWN_DIFFERS, 65536, "other bytes than the system's from byte 65536 of 584008");
	put(card, "diatom", good, SIZE / 2);
	want("cut short", OWN_DIFFERS, SIZE / 2, "damaged: 292004 bytes of 584008");
	put(card, "diatom", good, 131072);
	want("cut short at a step's end", OWN_DIFFERS, 131072, "damaged: 131072 bytes of 584008");
	put(card, "diatom", good, 0);
	want("empty", OWN_DIFFERS, 0, "damaged: 0 bytes of 584008");
	put(card, "diatom", good, SIZE + 10);
	want("longer", OWN_DIFFERS, SIZE, "damaged: 584018 bytes of 584008");
	drop("diatom");
	want("gone", OWN_UNREADABLE, 0, "cannot be read from the card at byte 0: No such file");
	snprintf(path, sizeof path, "%s/diatom", card);
	mkdir(path, 0755);
	want("a folder in its place", OWN_UNREADABLE, 0, "cannot be read from the card at byte 0: Is a directory");
	rmdir(path);

	damaged(0, 512, 1);
	want("its first sector lost", OWN_DIFFERS, 0, "damaged: other bytes than the system's from byte 0");
	repairs();
	damaged(1000, 1, 0);
	put(card, "VERSION", "1.1.4\n", 6);
	want("a card of another version", OWN_NO_COPY, -1, "");
	drop("VERSION");
	want("a card with no VERSION", OWN_NO_COPY, -1, "");
	put(card, "VERSION", "1.1.3", 5);
	want("no line's end in VERSION", OWN_DIFFERS, 1000, "from byte 1000 of");
	snprintf(path, sizeof path, "%s/diatom", sys_);
	remove(path);
	want("an image with no copy", OWN_NO_COPY, -1, "");

	drop("diatom");
	drop("VERSION");
	snprintf(path, sizeof path, "%s/VERSION", sys_);
	remove(path);
	rmdir(card); rmdir(sys_); rmdir(top);
	if (fails) printf("check-ownfile: %d FAILED\n", fails);
	else printf("check-ownfile: ok\n");
	return fails != 0;
}
