/* SPDX-License-Identifier: GPL-3.0-only */
/* zyperos-tests: Board Tests' program.
 *
 *   zyperos-tests run FILE --keys DIR --run DIR --handheld H --board B
 *                 --version V --today N --state DIR --card DIR...
 *
 * runs the signed test in FILE (zytest.h) as root. --keys: the public keys;
 * --run: its folder in RAM (boardtest.h says what is in it); --handheld,
 * --board, --version and --today (20270120, 0 when the clock is not known to
 * be right): what the test must fit; --state: the card's folder for what
 * outlives a run (it is there already); --card: where a card is mounted, once
 * for each, read-only for the script (jail.c).
 *
 * Exit status: 0 done, 10 stopped, 11 out of time, 12 the script failed, 13
 * refused (nothing ran), 2 used wrongly.
 *
 * Under the name of one of the script's words (ask.c) it is that word. */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "boardtest.h"

static int usage(void)
{
	fprintf(stderr, "usage: zyperos-tests run FILE --keys DIR --run DIR --handheld H --board B "
	                "--version V --today N --state DIR --card DIR...\n");
	return 2;
}

static int run(int argc, char **argv, const char *self)
{
	bt_opts o = { .self = self };
	const char *today = NULL;
	size_t day = 0;
	int i;

	if (argc < 3) return usage();
	o.file = argv[2];
	for (i = 3; i + 1 < argc; i += 2) {
		const char *k = argv[i], *v = argv[i + 1];

		if (!strcmp(k, "--keys")) o.keys = v;
		else if (!strcmp(k, "--run")) o.run = v;
		else if (!strcmp(k, "--handheld")) o.here.handheld = v;
		else if (!strcmp(k, "--board")) o.here.board = v;
		else if (!strcmp(k, "--version")) o.here.version = v;
		else if (!strcmp(k, "--today")) today = v;
		else if (!strcmp(k, "--state")) o.state = v;
		else if (!strcmp(k, "--card") && o.ncard < BT_CARDS) o.card[o.ncard++] = v;
		else return usage();
	}
	if (i != argc || !o.keys || !o.run || !o.here.handheld || !o.here.board || !o.here.version || !today ||
	    !o.state || !o.ncard)
		return usage();
	if (strcmp(today, "0") && !zt_number(today, 99991231, &day)) return usage();
	o.here.today = (int)day;
	return bt_run_test(&o);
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
	if (argc < 2 || strcmp(argv[1], "run")) return usage();
	/* The script's words link to it. macOS has no /proc: there it is started
	 * by its path */
	if (!realpath("/proc/self/exe", self) && !realpath(argv[0], self)) {
		perror("zyperos-tests: its own path");
		return BT_REFUSED;
	}
	return run(argc, argv, self);
}
