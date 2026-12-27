/* SPDX-License-Identifier: GPL-3.0-only
 * May this start show the last home before anything else has run? Every "no"
 * is a start as without zystart. gate_before() asks what can be known before
 * the games partition is mounted, and so before the home is drawn;
 * gate_card() asks the card right after its mount, before the launcher may
 * touch it. Both only read, and return the reason of a no, or NULL.
 * tools/zystart-check.sh asks each question alone. */
#ifndef ZYSTART_GATE_H
#define ZYSTART_GATE_H
#include <dirent.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "startword.h"

/* How the last start ended, from the power chip: 1 a power-off that the
 * system made, and POWER pressed since; 0 any other end (a freeze ended by
 * holding POWER, a panic, a watchdog, a flat battery) and any restart; -1 no
 * such word on this handheld */
static inline int ended_clean(int on, int off)
{
	if (on < 0 || off < 0) return -1;
	return on == 0x80 && off == 0x08;
}

/* root: the partition this start runs from; part: its number; line: the
 * kernel's; data: the games partition; on, off: the power chip's reasons */
struct before {
	int root;
	uint32_t part;
	const char *line;
	int data;
	int on, off;
};

/* The word is on the kernel's line as a whole word */
static int line_has(const char *line, const char *word)
{
	const size_t n = strlen(word);

	for (const char *p = line; p && (p = strstr(p, word)); p += n)
		if ((p == line || p[-1] == ' ') && (!p[n] || p[n] == ' ' || p[n] == '\n')) return 1;
	return 0;
}

static const char *gate_before(const struct before *q)
{
	struct word w;
	uint64_t end = 0, id = 0;
	uint8_t s[512];

	/* The player's word first (r36s-boot.txt's zy_start=plain) */
	if (line_has(q->line, "zyperos.start=plain")) return "the card asks for plain starts";
	if (pread(q->root, s, 96, 0) == 96) id = image_id(s, &end);
	if (!id || end > WORD_AT) return "the image covers the word's place";
	if (pread(q->root, &w, sizeof w, (off_t)WORD_AT) != (ssize_t)sizeof w || w.magic != WORD_MAGIC || w.sum != word_sum(&w))
		return "no word";
	if (w.image != id) return "the word is another image's";
	if (w.part != q->part) return "the word is the other slot's";
	if (!w.good) return w.late & WORD_CAME ? "the last home came late" :
		w.late >= WORD_LATE ? "three homes in a row came late: this image starts plain from now on" :
		w.fails >= WORD_FAILS ? "three fast starts failed: this image starts plain from now on" : "the last fast start failed";
	if (!q->line || strstr(q->line, "zyperos.trial=1")) return "this slot is on trial";
	if (strstr(q->line, "zyperos.once=1")) return "this slot starts for one time";
	if (strstr(q->line, "zycharge=1")) return "a charger's start";
	if (ended_clean(q->on, q->off) != 1) return "the last start did not end with a power-off";
	if (pread(q->data, s, sizeof s, 0) != (ssize_t)sizeof s || memcmp(s + 3, "EXFAT   ", 8)) return "no games partition";
	if (s[106] & 2) return "the card was not closed cleanly";
	return NULL;
}

static int is(const char *card, const char *f)
{
	char p[600];            /* a file's name here is up to 300 itself (rollback_asked) */
	struct stat st;

	snprintf(p, sizeof p, "%s/%s", card, f);
	return !stat(p, &st);
}

/* The same first n bytes, and the same size */
static int same_file(const char *a, const char *b, size_t n)
{
	static char x[4096], y[4096];
	struct stat s, t;
	ssize_t i;
	int f = open(a, O_RDONLY | O_CLOEXEC), g = open(b, O_RDONLY | O_CLOEXEC), r = 0;

	if (n > sizeof x) n = sizeof x;
	if (f >= 0 && g >= 0 && !fstat(f, &s) && !fstat(g, &t) && s.st_size == t.st_size) {
		i = pread(f, x, n, 0);
		r = i > 0 && pread(g, y, n, 0) == i && !memcmp(x, y, (size_t)i);
	}
	if (f >= 0) close(f);
	if (g >= 0) close(g);
	return r;
}

/* The line that the system's own stop leaves on the card (zyperos.init,
 * stop), whole: "stop at ... gone" and its line end. crashlog lets it go at
 * every start, so one that is there is the last start's. The power chip
 * cannot say this: POWER held through a freeze also ends in a power-off by
 * software (hwdog), and nothing else writes the line. No file, an empty one
 * and half a line are all no. */
static int stopped_well(const char *card)
{
	char p[300], b[256];
	ssize_t n;
	int f;

	snprintf(p, sizeof p, "%s/.plastron/shutdown.txt", card);
	if ((f = open(p, O_RDONLY | O_CLOEXEC)) < 0) return 0;
	n = read(f, b, sizeof b);
	close(f);
	return n > 8 && !memcmp(b, "stop at ", 8) && b[n - 1] == '\n' && !memchr(b, 0, (size_t)n);
}

/* The program's first page holds its build's own number (the linker's
 * --build-id, "GNU"): without one two builds of the same size could pass as
 * the same */
static int has_number(const char *file)
{
	static const char note[16] = { 4, 0, 0, 0, 20, 0, 0, 0, 3, 0, 0, 0, 'G', 'N', 'U', 0 };
	char b[4096];
	ssize_t n;
	int f = open(file, O_RDONLY | O_CLOEXEC);

	if (f < 0) return 0;
	n = pread(f, b, sizeof b, 0);
	close(f);
	for (ssize_t i = 0; i + 36 <= n; i += 4)
		if (!memcmp(b + i, note, sizeof note)) return 1;
	return 0;
}

/* Roll Back asked for by any handheld that this card was in */
static int rollback_asked(const char *card)
{
	char p[300], q[300];
	struct dirent *e;
	DIR *d;
	int back = 0;

	snprintf(p, sizeof p, "%s/.userdata", card);
	if (!(d = opendir(p))) return -1;
	while (!back && (e = readdir(d)))
		if (e->d_name[0] != '.' && snprintf(q, sizeof q, ".userdata/%s/update/rollback", e->d_name) < (int)sizeof q)
			back = is(card, q);
	closedir(d);
	return back;
}

/* card: the mounted games partition; seed: the image's own copy of its
 * ZyperOS folder; dev: the handheld's folder in .userdata. The update's
 * questions are update_pending's (zyperos.init), the files' card_whole's; a
 * version that differs, newer or older, is newer_seed's and Roll Back's to
 * look at. The launcher that runs is the image's: the card's must be the same
 * one (its size and its first page, where its build's own number is). */
static const char *gate_card(const char *card, const char *seed, const char *dev)
{
	char p[300], q[300];
	int back;

	if (!is(card, "ZyperOS")) return "no ZyperOS folder";
	if (!stopped_well(card)) return "the last start did not end with the system's own stop";
	if (is(card, "ZyperOS.next/.ready")) return "an update waits";
	if (is(card, "ZyperOS/.trial")) return "a version on trial";
	if (is(card, "ZyperOS.swap") || is(card, "ZyperOS.bad")) return "an update was cut short";
	if ((back = rollback_asked(card)) < 0) return "no settings folder";
	if (back) return "Roll Back was asked for";
	if (!is(card, "ZyperOS/launch.sh") || !is(card, "ZyperOS/systems.cfg")) return "ZyperOS's files are missing";
	snprintf(p, sizeof p, "%s/ZyperOS/VERSION", card);
	snprintf(q, sizeof q, "%s/VERSION", seed);
	if (!same_file(p, q, 64)) return "the card has another version";
	snprintf(p, sizeof p, "%s/ZyperOS/zyperos.elf", card);
	snprintf(q, sizeof q, "%s/zyperos.elf", seed);
	if (!has_number(q)) return "the image's launcher has no number of its build";
	if (!same_file(p, q, 4096)) return "the card has another launcher";
	snprintf(p, sizeof p, ".userdata/%s/zyperos.db", dev);
	if (!is(card, p)) return "no settings yet";
	return NULL;
}
#endif
