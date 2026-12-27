/* SPDX-License-Identifier: GPL-3.0-only
 * The room behind the system image (src/startword.h) when the power goes in
 * the middle of taking it: whatever was written last, whole or half, no
 * launcher ever finds another image's records under its own image's name. */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

/* The power goes after `left` more writes; the last of them reaches the card
 * in part: its first `torn` bytes, or (torn < 0) all but its first -torn */
static int left = -1, torn, off;
static ssize_t cut_pwrite(int fd, const void *b, size_t n, off_t at)
{
	if (off) return (ssize_t)n;             /* the program does not know */
	if (left < 0 || left-- > 0) return pwrite(fd, b, n, at);
	off = 1;
	if (torn > 0) pwrite(fd, b, (size_t)torn, at);
	else if (torn < 0) pwrite(fd, (const char *)b - torn, n - (size_t)-torn, at - torn);
	return (ssize_t)n;
}
#define pwrite cut_pwrite
#include "../src/startword.h"
#undef pwrite

static const int rec[] = { ROOM_WORD, ROOM_PAGES, ROOM_COLORS, ROOM_SHADERS, ROOM_HOME, ROOM_ICONS(0), ROOM_ICONS(1) };
#define RECS (sizeof rec / sizeof *rec)
static int asked, red;
static void is(const char *what, long got, long want)
{
	asked++;
	if (got == want) return;
	red++;
	printf("RED %s: %ld, not %ld\n", what, got, want);
}

static void fill(int fd, char c)
{
	char b[4096];

	memset(b, c, sizeof b);
	for (size_t i = 0; i < RECS; i++)
		if (pwrite(fd, b, sizeof b, ROOM_AT(rec[i])) != (ssize_t)sizeof b) exit(2);
}

/* How many records have a first byte that is not 0 (each form's magic) */
static int there(int fd)
{
	char c;
	int n = 0;

	for (size_t i = 0; i < RECS; i++) n += pread(fd, &c, 1, ROOM_AT(rec[i])) == 1 && c;
	return n;
}

static int named(int fd, uint64_t image, uint32_t part)
{
	struct room r;

	return pread(fd, &r, sizeof r, ROOM_AT(ROOM_HEAD)) == (ssize_t)sizeof r && r.magic == ROOM_MAGIC && r.image == image &&
	       r.check == ~image && r.part == part;
}

int main(void)
{
	static const int tears[] = { 0, 8, 12, 20, 512, 2048, -4, -16, -512 };
	char path[] = "/tmp/startroom-XXXXXX";
	int fd = mkstemp(path);

	if (fd < 0) return 2;
	unlink(path);
	fill(fd, 'x');
	is("an empty card's room is taken", room_take(fd, 11, 4), 1);
	is("nothing is left in it", there(fd), 0);
	fill(fd, 'a');
	is("the same image keeps it", room_take(fd, 11, 4), 1);
	is("with all its records", there(fd), RECS);
	is("no image, no room", room_take(fd, 0, 4), 0);
	is("and nothing touched", there(fd), RECS);
	is("the other slot's name is another's", room_take(fd, 11, 2), 1);
	is("so it is emptied", there(fd), 0);
	for (int w = 0; w < (int)RECS + 1; w++)
		for (size_t t = 0; t < sizeof tears / sizeof *tears; t++) {
			char what[80];

			left = -1; off = 0;
			room_take(fd, 11, 4);
			fill(fd, 'a');
			left = w; torn = tears[t];
			room_take(fd, 22, 4);           /* the update's first start, cut */
			left = -1; off = 0;
			snprintf(what, sizeof what, "cut at write %d, torn %d: the new name over old records", w, torn);
			is(what, named(fd, 22, 4) && there(fd), 0);
			snprintf(what, sizeof what, "cut at write %d, torn %d: the next start takes it", w, torn);
			is(what, room_take(fd, 22, 4) && named(fd, 22, 4) && !there(fd), 1);
		}
	printf("startroom: %d asked, %d red\n", asked, red);
	return red != 0;
}
