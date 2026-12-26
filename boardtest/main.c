/* SPDX-License-Identifier: GPL-3.0-only */
/* zyperos-tests: Board Tests' program.
 *
 *   zyperos-tests run FILE --sum HEX --keys DIR --run DIR --handheld H
 *                 --board B --version V --today N --state DIR --card DIR...
 *   zyperos-tests list DIR --out FILE --keys DIR --handheld H --board B
 *                 --version V --today N
 *
 * run: runs the signed test in FILE (zytest.h) as root. --sum: the SHA-256 the
 * list gave of the whole file, so that what runs is what the player read, and
 * not another signed test put there since; --keys: the public keys;
 * --run: its folder in RAM (boardtest.h says what is in it); --handheld,
 * --board, --version and --today (20270120, 0 when the clock is not known to
 * be right): what the test must fit; --state: the card's folder for what
 * outlives a run (it is there already); --card: where a card is mounted, once
 * for each, read-only for the script (jail.c).
 *
 * list: the tests of DIR into --out, a line each (boardtest.h). --today and
 * the others say what they are held to. Exit status: 0 written, 1 not.
 *
 * Exit status of run: 0 done, 10 stopped, 11 out of time, 12 the script failed, 13
 * refused (nothing ran), 14 refused as the file is not --sum's any more, or
 * cannot be read, 2 used wrongly.
 *
 * Under the name of one of the script's words (ask.c) it is that word. */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardtest.h"

static int usage(void)
{
	fprintf(stderr, "usage: zyperos-tests run FILE --sum HEX --keys DIR --run DIR --handheld H "
	                "--board B --version V --today N --state DIR --card DIR...\n"
	                "       zyperos-tests list DIR --out FILE --keys DIR --handheld H --board B "
	                "--version V --today N\n");
	return 2;
}

/* What a test is held to, which both commands take: the value of option k
 * into keys or here, today as its text. False for any other */
static bool common(const char *k, const char *v, const char **keys, zt_here *here, const char **today)
{
	if (!strcmp(k, "--keys")) *keys = v;
	else if (!strcmp(k, "--handheld")) here->handheld = v;
	else if (!strcmp(k, "--board")) here->board = v;
	else if (!strcmp(k, "--version")) here->version = v;
	else if (!strcmp(k, "--today")) *today = v;
	else return false;
	return true;
}

/* All of them given, and today's number into here */
static bool complete(const char *keys, zt_here *here, const char *today)
{
	size_t day = 0;

	if (!keys || !here->handheld || !here->board || !here->version || !today) return false;
	if (strcmp(today, "0") && !zt_number(today, 99991231, &day)) return false;
	here->today = (int)day;
	return true;
}

static int run(int argc, char **argv, const char *self)
{
	bt_opts o = { .self = self };
	const char *today = NULL;
	int i;

	if (argc < 3) return usage();
	o.file = argv[2];
	for (i = 3; i + 1 < argc; i += 2) {
		const char *k = argv[i], *v = argv[i + 1];

		if (common(k, v, &o.keys, &o.here, &today)) continue;
		if (!strcmp(k, "--run")) o.run = v;
		else if (!strcmp(k, "--sum")) o.sum = v;
		else if (!strcmp(k, "--state")) o.state = v;
		else if (!strcmp(k, "--card") && o.ncard < BT_CARDS) o.card[o.ncard++] = v;
		else return usage();
	}
	if (!o.sum || strspn(o.sum, "0123456789abcdef") != 64 || o.sum[64]) return usage();
	if (i != argc || !complete(o.keys, &o.here, today) || !o.run || !o.state || !o.ncard) return usage();
	return bt_run_test(&o);
}

static int list(int argc, char **argv)
{
	const char *dir, *out = NULL, *keys = NULL, *today = NULL;
	zt_here here = { 0 };
	int i;

	if (argc < 3) return usage();
	dir = argv[2];
	for (i = 3; i + 1 < argc; i += 2) {
		const char *k = argv[i], *v = argv[i + 1];

		if (common(k, v, &keys, &here, &today)) continue;
		if (!strcmp(k, "--out")) out = v;
		else return usage();
	}
	/* The folder is in each line's path */
	if (i != argc || !complete(keys, &here, today) || !out || !zt_text_ok(dir, strlen(dir))) return usage();
	return bt_list(dir, out, keys, &here) ? 0 : 1;
}

int main(int argc, char **argv)
{
	const char *name = argc > 0 ? strrchr(argv[0], '/') : NULL;
	char self[PATH_MAX];
	int i;

	if (argc < 1) return usage();
	name = name ? name + 1 : argv[0];
	for (i = 0; bt_words[i]; i++)
		if (!strcmp(name, bt_words[i])) {
			argv[0] = (char *)bt_words[i];
			return bt_word_main(argc, argv);
		}
	if (argc >= 2 && !strcmp(argv[1], "list")) return list(argc, argv);
	if (argc < 2 || strcmp(argv[1], "run")) return usage();
	/* The script's words link to it. macOS has no /proc: there it is started
	 * by its path */
	if (!realpath("/proc/self/exe", self) && !realpath(argv[0], self)) {
		perror("zyperos-tests: its own path");
		return BT_REFUSED;
	}
	return run(argc, argv, self);
}
