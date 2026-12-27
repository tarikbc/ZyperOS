/* SPDX-License-Identifier: GPL-3.0-only
 * What one start keeps for the next one's first picture, behind the system
 * image, in the image's own partition: read before the games partition is
 * mounted. Each system slot has its own. The first program and the launcher
 * both hold these forms.
 *
 * The word lets the first program show the last home at once. It reads the
 * word and asks the rest (its gate.h); the launcher writes it once for an
 * image, when a start of it has proved itself. */
#ifndef STARTWORD_H
#define STARTWORD_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#define WORD_MAGIC 0x3157595au   /* "ZYW1" */
/* The room, in blocks of 4096 from the partition's start. An image that
 * reaches into it has none: every start of it is a plain one */
#define ROOM_AT(block) ((int64_t)(block) * 4096)
#define ROOM_WORD 120016
#define ROOM_PAGES 120017        /* the library's pages that a start reads */
#define ROOM_COLORS 120018       /* the panel's color table */
#define ROOM_HEAD 120019         /* whose room it is */
#define ROOM_SHADERS 120064      /* the launcher's shaders, as the driver keeps them */
#define ROOM_SHADERS_END 120400
#define ROOM_HOME 120400         /* the last home: settings, shelves, cursor */
#define ROOM_ICONS(k) (120420 + 5120 * (k))   /* the icons' pixels, two places */
#define WORD_AT ((uint64_t)ROOM_AT(ROOM_WORD))
#define WORD_FAILS 3             /* a third failed fast start of an image ends them for it */
#define WORD_LATE 3              /* and so do three homes in a row that came, but late */
#define WORD_CAME 0x100u         /* in late: the home came after the word was taken, no launcher has proved it yet */
/* image: image_id's; part: the partition's number, so one slot never speaks
 * for the other; good: 0 once a fast start had no home in time; fails: how
 * often none came at all, in the image's whole life; late: how many came
 * late, one after the other. Until this field an image wrote 0 there */
struct word { uint32_t magic, sum; uint64_t image; uint32_t part, good, fails, late; };

static inline uint32_t word_sum(const struct word *w)
{
	const uint8_t *b = (const uint8_t *)w;
	uint32_t s = 2166136261u;

	for (size_t i = 8; i < sizeof *w; i++) s = (s ^ b[i]) * 16777619u;
	return s;
}

/* The image's own name, from its squashfs superblock's 96 bytes (when it was
 * made, its size, where each table is); *end, where the image ends in the
 * partition. 0: not a squashfs */
static inline uint64_t image_id(const uint8_t b[96], uint64_t *end)
{
	uint64_t h = 14695981039346656037ull;

	*end = 0;
	if (memcmp(b, "hsqs", 4)) return 0;
	memcpy(end, b + 40, 8);
	for (size_t i = 0; i < 96; i++) h = (h ^ b[i]) * 1099511628211ull;
	return h;
}

/* The first program's two changes. No home in time: the next start is a plain
 * one, and this one counts as failed until its home comes. Asked again after
 * a late home, when the launcher ended by itself: it stays a failed one. One
 * that its launcher had proved already counts as both, a late one and a failed
 * one: its home came late, and then it fell. That is meant to be so */
static inline void word_taken(struct word *w)
{
	if (w->good || !(w->late & WORD_CAME)) w->fails++;
	w->good = 0;
	w->late &= ~WORD_CAME;
	w->sum = word_sum(w);
}

/* The home came after all; false: nothing to write, for the launcher has
 * proved this start already */
static inline int word_came(struct word *w)
{
	if (w->magic != WORD_MAGIC || w->sum != word_sum(w) || w->good || w->late >= WORD_LATE) return 0;
	w->late |= WORD_CAME;
	w->sum = word_sum(w);
	return 1;
}

/* What is to be written after a start that proved itself, over what is there;
 * false: nothing. A late home is counted with the late ones and no more with
 * the failed ones, by this start's own launcher or the next one's. fast: this
 * was a fast start, so a word that is still good says that its home came in
 * time: the late ones before it are forgotten. died: the start before this
 * one ended in the kernel before its home. The first program takes the word
 * back when no home comes, but not when the kernel goes down under it: this
 * start does, and the next that proves itself gives it again. A kernel that
 * goes down later than its first 10 s, or a power cut, is not died: after a
 * late home such a start is a late one, for its home did come */
static inline int word_give(const struct word *was, uint64_t image, uint32_t part, int died, int fast, struct word *now)
{
	int same = was->magic == WORD_MAGIC && was->sum == word_sum(was) && was->image == image && was->part == part;
	uint32_t fails = same ? was->fails : 0, late = same ? was->late & ~WORD_CAME : 0;
	int good = same && was->good, came = same && !good && (fast || (was->late & WORD_CAME));

	if (!image) return 0;
	if (died) {
		if (!good && !came) return 0;
		fails += good;
		good = 0;
	} else if (good) {
		if (!fast || !late) return 0;
		late = 0;
	} else {
		if (came) {
			if (fails) fails--;
			late++;
		}
		good = fails < WORD_FAILS && late < WORD_LATE;
		if (!good && !came) return 0;
	}
	memset(now, 0, sizeof *now);
	now->magic = WORD_MAGIC;
	now->image = image;
	now->part = part;
	now->good = good;
	now->fails = fails;
	now->late = late;
	now->sum = word_sum(now);
	return 1;
}

/* The record at ROOM_COLORS (src/device/pixel2.c, screen_first_keep). sum:
 * FNV-1a of all after it. from, until: the nights it holds in, UTC; lut:
 * without the night's warmth and with it, a table for each color */
#define COLORS_MAGIC 0x3143595au
struct room_colors {
	uint32_t magic, sum;
	int32_t saturation, always, nights, warm;
	int64_t from[3], until[3];
	uint8_t lut[2][3][256];
};

/* The head at ROOM_HOME (src/shelf_draw.c, home_first_keep); icons: the
 * shelves' whose pictures the first program reads */
#define HOME_MAGIC 0x3248595au
#define HOME_SIZE 65536
struct room_home {
	uint32_t magic, sum, rows, text;
	int32_t plain, cursor, icons[8];
	char version[40];
};

/* The head at each ROOM_ICONS (src/home.c, home_pack_*). turn: the higher
 * one is in use; at, pose: bytes from the head */
#define ICONS_MAGIC 0x3553595au
#define ICONS_MOST 48
struct room_icon { int32_t id; uint32_t at, words, size, sum, pose, cell, atlas; };
struct room_icons { uint32_t magic, assets, table, n, turn, again, spare[2]; char version[48]; };

/* Whose room it is. System Update writes another image over the partition and
 * leaves the room as it was, so what lies there is the image's before: its
 * version may be the same and its drawings others. The first launcher of an
 * image empties the room, then puts the image's name on it. The name comes
 * last and on its own: a power cut before it leaves the other name there, and
 * the next start empties the room again. */
#define ROOM_MAGIC 0x3152595au   /* "ZYR1" */
struct room { uint32_t magic, part; uint64_t image, check; };

static inline int room_take(int fd, uint64_t image, uint32_t part)
{
	static const int first[] = { ROOM_WORD, ROOM_PAGES, ROOM_COLORS, ROOM_SHADERS, ROOM_HOME, ROOM_ICONS(0), ROOM_ICONS(1) };
	const struct room want = { ROOM_MAGIC, part, image, ~image };
	union { struct room r; char b[4096]; } h;

	if (!image) return 0;
	if (pread(fd, &h, sizeof h, ROOM_AT(ROOM_HEAD)) == (ssize_t)sizeof h && !memcmp(&h.r, &want, sizeof want)) return 1;
	memset(&h, 0, sizeof h);
	for (size_t i = 0; i < sizeof first / sizeof *first; i++)
		if (pwrite(fd, &h, sizeof h, ROOM_AT(first[i])) != (ssize_t)sizeof h) return 0;
	if (fsync(fd)) return 0;
	h.r = want;
	return pwrite(fd, &h, sizeof h, ROOM_AT(ROOM_HEAD)) == (ssize_t)sizeof h && !fsync(fd);
}
#endif
