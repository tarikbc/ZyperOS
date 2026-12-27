/* SPDX-License-Identifier: GPL-3.0-only
 * The order in which a launcher readies its image's first fast start
 * (src/startearly.c, its functions as they are, on a made-up card): the
 * icons' pixels first, the word after them. A fast start before the pixels
 * drew the home with a dash for an icon that came late. */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "startword.h"

static bool early_was;
#include "startearly.part.h"      /* tools/zystart-check.sh cuts it out */

static int asked, red;
static void is(const char *what, long got, long want)
{
	asked++;
	if (got == want) return;
	red++;
	printf("RED %s: %ld, not %ld\n", what, got, want);
}

static void put(const char *f, const char *t)
{
	FILE *o = fopen(f, "w");

	if (!o || fputs(t, o) < 0 || fclose(o)) exit(2);
}

static struct word word(void)
{
	struct word w = { 0 };
	int fd = open("vda2", O_RDONLY);

	if (fd < 0 || pread(fd, &w, sizeof w, (off_t)WORD_AT) != (ssize_t)sizeof w) exit(2);
	close(fd);
	return w;
}

/* An image of its own by its date, nothing written behind it */
static void card(unsigned char date)
{
	unsigned char sb[96] = { 'h', 's', 'q', 's', date };
	int fd = open("vda2", O_RDWR | O_CREAT | O_TRUNC, 0600);

	sb[41] = 0x10;           /* its end: 4 KB */
	if (fd < 0 || ftruncate(fd, (off_t)536870912) || pwrite(fd, sb, sizeof sb, 0) != (ssize_t)sizeof sb) exit(2);
	close(fd);
}

int main(void)
{
	put("start-room", "1");
	put("cmdline", "console=ttyS2 root=vda2 zyperos.slot=a\n");
	card(1);
	is("a new image's plain start has a word to give", start_word_due(), 1);
	is("asked before the pixels, it waits", start_word_give(false), 0);
	is("and no word is there", word().good, 0);
	is("a power cut now: the next start is to give it still", start_word_due(), 1);
	start_icons_over();
	is("after the pixels it is given", start_word_give(false), 1);
	is("a good one", word().magic == WORD_MAGIC && word().good, 1);
	is("nothing is due then", start_word_due(), 0);

	/* The start before went down in the kernel: taken back at once */
	__atomic_store_n(&icons_over, 0, __ATOMIC_RELEASE);
	is("a start after a dead one does not wait", start_word_give(true), 1);
	is("the word is taken back", word().magic == WORD_MAGIC && !word().good, 1);
	is("it failed once, so it is due again", start_word_due(), 1);
	start_icons_over();
	for (int i = 0; i < WORD_FAILS - 1; i++) { start_word_give(false); start_word_give(true); }
	is("after its last failure nothing is due", start_word_due(), 0);
	is("and none is given", start_word_give(false) && !word().good, 1);

	/* The launcher of a fast start whose word is gone: its home came late */
	card(3);
	is("a new image gets its word", start_word_give(false) && word().good, 1);
	early_was = true;
	for (unsigned i = 1; i <= WORD_LATE; i++) {
		struct word w = word();
		int fd = open("vda2", O_RDWR);

		word_taken(&w);
		if (fd < 0 || pwrite(fd, &w, sizeof w, (off_t)WORD_AT) != (ssize_t)sizeof w) exit(2);
		close(fd);
		start_word_give(false);
		is("a late home counts as late, not as failed", word().late * 10 + word().fails, i * 10);
		is("the third in a row ends them", word().good, i < WORD_LATE);
		if (i == 1) {
			start_word_give(false);
			is("a home in time forgets it", word().good && !word().late, 1);
			w.good = 1; w.fails = 0; w.late = 1; w.sum = word_sum(&w);
			if ((fd = open("vda2", O_RDWR)) < 0 || pwrite(fd, &w, sizeof w, (off_t)WORD_AT) != (ssize_t)sizeof w) exit(2);
			close(fd);
		}
	}
	early_was = false;
	is("nothing is due then", start_word_due(), 0);

	put("cmdline", "root=vda2 zyperos.slot=a zyperos.trial=1\n");
	card(2);
	is("nothing is due on a slot on trial", start_word_due(), 0);
	is("and none is given there", start_word_give(false) && !word().good, 1);
	put("cmdline", "root=vda2 zycharge=1\n");
	is("nor at a charger's start", start_word_due(), 0);
	put("cmdline", "root=vda2\n");
	is("a plain start of the same image has it", start_word_due(), 1);
	unlink("start-room");
	is("an image that keeps no room has nothing due", start_word_due(), 0);
	printf("starticons: %d asked, %d red\n", asked, red);
	return red != 0;
}
