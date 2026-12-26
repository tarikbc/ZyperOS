/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-reportcard
 *
 * Report a Bug's logs on the card (src/reportcard.c), on scratch cards: the
 * pack in ZyperOS/logs with its link; a full card and a card taken out
 * before or in the middle of a save, which keep what was there and make
 * nothing; and the pack an older version left at the card's top, or an
 * update in ZyperOS.prev, moved, or gone when the one in the folder is
 * newer, and half a pack a power cut left at the top gone, with every other file there as it was, on this card and on the
 * second. */
#include "../src/reportcard.h"

#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>

static int failures;
#define CHECK(cond, what) do { if (!(cond)) { printf("  FAIL: %s (line %d)\n", what, __LINE__); failures++; } } while (0)

#define LINK "https://zyperos.com/board/r?h=pixel2&v=1.1.3&r=K1W"

static char top[256], card[300], user[340];

static const char *at(const char *rel)
{
	static char p[4][512];
	static int k;

	k = (k + 1) % 4;
	snprintf(p[k], sizeof p[k], "%s/%s", card, rel);
	return p[k];
}

static void put(const char *path, const char *text, long when)
{
	struct timeval tv[2] = { { when, 0 }, { when, 0 } };
	FILE *f = fopen(path, "wb");

	if (!f || fputs(text, f) < 0 || fclose(f) != 0) {
		perror(path);
		exit(1);
	}
	if (when) utimes(path, tv);
}

static const char *text(const char *path)
{
	static char buf[256];
	FILE *f = fopen(path, "rb");
	size_t n;

	if (!f) return "(none)";
	n = fread(buf, 1, sizeof buf - 1, f);
	buf[n] = '\0';
	fclose(f);
	return buf;
}

static bool there(const char *path)
{
	struct stat st;

	return lstat(path, &st) == 0;
}

/* A card of its own for each case: ZyperOS's folder and the handheld's */
static void fresh(const char *name)
{
	snprintf(card, sizeof card, "%s/%s", top, name);
	snprintf(user, sizeof user, "%s/.userdata", card);
	mkdir(card, 0755);
	mkdir(at("ZyperOS"), 0755);
	mkdir(user, 0755);
}

#define PACK "ZyperOS/logs/zyperos-logs.tar.gz"
#define OLD  "zyperos-logs.tar.gz"
#define PREV "ZyperOS.prev/logs/zyperos-logs.tar.gz"

static void saved(const char *from)
{
	char link[200] = "";
	long bytes = 0;
	long long when = 0;

	fresh("saved");
	CHECK(!reportcard_info(card, user, NULL, 0, NULL, NULL), "none on a new card");
	CHECK(!reportcard_remove(card, user), "nothing to remove on a new card");
	CHECK(reportcard_keep(card, user, from, LINK), "saved");
	CHECK(!strcmp(text(at(PACK)), "the pack"), "whole, in ZyperOS/logs");
	CHECK(!there(at(OLD)), "none at the card's top");
	CHECK(!there(at(PACK ".new")), "no temporary left");
	CHECK(reportcard_info(card, user, link, sizeof link, &bytes, &when) && bytes == 8 && when > 0 && !strcmp(link, LINK),
	      "its size, time and link");
	put(at(PACK), "an older pack", 0);
	CHECK(reportcard_keep(card, user, from, LINK) && !strcmp(text(at(PACK)), "the pack"), "replaced by the next");
	CHECK(reportcard_remove(card, user) && !there(at(PACK)) && !there(at(".userdata/report-logs.txt")),
	      "both gone once sent");
}

/* A write that finds no room: the file's size held under the pack's */
static void full(const char *big)
{
	struct rlimit was, small;

	fresh("full");
	mkdir(at("ZyperOS/logs"), 0755);
	put(at(PACK), "from before", 0);
	getrlimit(RLIMIT_FSIZE, &was);
	small = was;
	small.rlim_cur = 4096;
	signal(SIGXFSZ, SIG_IGN);
	setrlimit(RLIMIT_FSIZE, &small);
	CHECK(!reportcard_keep(card, user, big, LINK), "a full card: not saved");
	setrlimit(RLIMIT_FSIZE, &was);
	CHECK(!strcmp(text(at(PACK)), "from before"), "the pack from before as it was");
	CHECK(!there(at(PACK ".new")), "no half pack left");
	CHECK(!there(at(".userdata/report-logs.txt")), "and no link for a pack that is not there");
}

/* No card in: its place is an empty folder, and stays one */
static void none(const char *from)
{
	snprintf(card, sizeof card, "%s/none", top);
	snprintf(user, sizeof user, "%s/.userdata", card);
	mkdir(card, 0755);
	CHECK(!reportcard_keep(card, user, from, LINK), "no card: not saved");
	CHECK(!reportcard_info(card, user, NULL, 0, NULL, NULL), "no card: none there");
	CHECK(reportcard_tidy(card, user) == 0, "no card: nothing to move");
	CHECK(rmdir(card) == 0, "and nothing made where the card goes");
}

static void *feed(void *arg)
{
	int fd = open(arg, O_WRONLY);
	char away[320];

	if (fd < 0) return NULL;
	if (write(fd, "half", 4) != 4) failures++;
	/* the save has its temporary open once it reads: the card goes now */
	while (!there(at(PACK ".new"))) usleep(1000);
	snprintf(away, sizeof away, "%s-out", card);
	if (rename(card, away) != 0) failures++;
	if (write(fd, "rest", 4) != 4) failures++;
	close(fd);
	return NULL;
}

/* The card taken out while the pack is copied */
static void pulled(void)
{
	char fifo[320];
	pthread_t t;

	fresh("pulled");
	snprintf(fifo, sizeof fifo, "%s/fifo", top);
	if (mkfifo(fifo, 0600) != 0 || pthread_create(&t, NULL, feed, fifo) != 0) {
		CHECK(false, "the feed starts");
		return;
	}
	CHECK(!reportcard_keep(card, user, fifo, LINK), "taken out in the middle: not saved");
	pthread_join(t, NULL);
	CHECK(!there(card), "and nothing made where the card was");
}

static void tidy(void)
{
	char other[340];

	/* The player's own files at the top, and what stays there */
	static const char *const MINE[] = { "zyperos-no-start.txt", "zyperos-logs.tar.gz.bak", "zyperos-logs-2.tar.gz",
	                                    "zyperos-logs (1).tar.gz", "zyperos-logs.tar.gz.part", "logs.tar.gz" };

	fresh("tidy");
	CHECK(reportcard_tidy(card, user) == 0 && !there(at("ZyperOS/logs")), "nothing old: nothing done, no folder made");

	put(at(OLD), "old", 1000);
	for (size_t i = 0; i < sizeof MINE / sizeof MINE[0]; i++) put(at(MINE[i]), MINE[i], 1000);
	snprintf(other, sizeof other, "%s/second", top);
	mkdir(other, 0755);
	snprintf(other, sizeof other, "%s/second/" OLD, top);
	put(other, "the second card's", 1000);
	CHECK(reportcard_tidy(card, user) == 1, "one at the top");
	CHECK(!there(at(OLD)) && !strcmp(text(at(PACK)), "old"), "moved to the folder");
	for (size_t i = 0; i < sizeof MINE / sizeof MINE[0]; i++)
		CHECK(!strcmp(text(at(MINE[i])), MINE[i]), "every other file at the top as it was");
	CHECK(!strcmp(text(other), "the second card's"), "and the second card's too");
	CHECK(reportcard_tidy(card, user) == 0, "once");

	put(at(PACK), "newer", 2000);
	put(at(OLD), "old", 1000);
	CHECK(reportcard_tidy(card, user) == 1 && !there(at(OLD)) && !strcmp(text(at(PACK)), "newer"),
	      "an old one goes where the folder's is newer");

	/* Rolled back, a report there, and forward again */
	put(at(OLD), "newest", 3000);
	CHECK(reportcard_tidy(card, user) == 1 && !there(at(OLD)) && !strcmp(text(at(PACK)), "newest"),
	      "one newer than the folder's takes its place");

	put(at(OLD), "", 4000);
	CHECK(reportcard_tidy(card, user) == 1 && !there(at(OLD)) && !strcmp(text(at(PACK)), "newest"),
	      "an empty one never replaces a pack");

	unlink(at(OLD));
	mkdir(at(OLD), 0755);
	CHECK(reportcard_tidy(card, user) == 0 && there(at(OLD)), "a folder of that name is not ours");

	/* Half a pack from a power cut, never taken for one; not a folder */
	fresh("half");
	put(at(OLD ".new"), "half", 5000);
	CHECK(reportcard_tidy(card, user) == 1 && !there(at(OLD ".new")) && !there(at(PACK)), "half a pack goes, and is no pack");
	put(at(OLD ".new"), "half", 5000);
	put(at(OLD), "old", 1000);
	CHECK(reportcard_tidy(card, user) == 2 && !there(at(OLD ".new")) && !strcmp(text(at(PACK)), "old"),
	      "with the whole one beside it, that one is kept");
	put(at(PACK ".new"), "half", 5000);
	CHECK(reportcard_tidy(card, user) == 1 && !there(at(PACK ".new")) && !strcmp(text(at(PACK)), "old"),
	      "half a pack in the folder goes too, and the whole one stays");
	mkdir(at(OLD ".new"), 0755);
	CHECK(reportcard_tidy(card, user) == 0 && there(at(OLD ".new")), "a folder of that name is not ours");

	/* An update: ZyperOS set aside, a new one in its place */
	fresh("update");
	mkdir(at("ZyperOS.prev"), 0755);
	mkdir(at("ZyperOS.prev/logs"), 0755);
	put(at(PREV), "from before the update", 1000);
	CHECK(reportcard_tidy(card, user) == 1 && !there(at(PREV)) && !strcmp(text(at(PACK)), "from before the update"),
	      "an update keeps the logs");
	put(at(PREV), "older", 500);
	put(at(OLD), "oldest", 400);
	CHECK(reportcard_tidy(card, user) == 2 && !there(at(PREV)) && !there(at(OLD)) &&
	      !strcmp(text(at(PACK)), "from before the update"), "the newest of the three stays");

	/* A Roll Back waits for the restart: the pack it put at the top stays
	 * there, though the folder has a newer one, and moves once nothing goes
	 * back any more. Half a pack goes all the same */
	fresh("back");
	mkdir(at("ZyperOS/logs"), 0755);
	mkdir(at(".userdata/update"), 0755);
	put(at(".userdata/update/rollback"), "1.1.2", 0);
	put(at(OLD), "for the version before", 1000);
	put(at(OLD ".new"), "half", 1000);
	CHECK(reportcard_tidy(card, user) == 1 && !strcmp(text(at(OLD)), "for the version before") && !there(at(PACK)) &&
	      !there(at(OLD ".new")), "a step back waits: the pack at the top stays");
	put(at(PACK), "newer", 2000);
	CHECK(reportcard_tidy(card, user) == 0 && there(at(OLD)) && there(at(PACK)), "and stays beside a newer one in the folder");
	unlink(at(PACK));
	unlink(at(".userdata/update/rollback"));
	CHECK(reportcard_tidy(card, user) == 1 && !there(at(OLD)) && !strcmp(text(at(PACK)), "for the version before"),
	      "none waits any more: it moves to the folder");

	/* No folder can be made (a full card): the old one is left whole */
	fresh("stuck");
	put(at(OLD), "old", 1000);
	put(at("ZyperOS/logs"), "a file in its way", 0);
	reportcard_tidy(card, user);
	CHECK(!strcmp(text(at(OLD)), "old"), "one that cannot move stays as it is");

	/* The folder there, and the move itself refused (a folder of the pack's
	 * name in it) */
	fresh("refused");
	mkdir(at("ZyperOS/logs"), 0755);
	mkdir(at(PACK), 0755);
	put(at(OLD), "old", 1000);
	reportcard_tidy(card, user);
	CHECK(!strcmp(text(at(OLD)), "old") && there(at(PACK)), "one whose move is refused stays too");
}

int main(void)
{
	const char *t = getenv("TMPDIR");
	char small[320], big[320], cmd[400];
	FILE *f;

	snprintf(top, sizeof top, "%s/reportcard.XXXXXX", t && *t ? t : "/tmp");
	if (!mkdtemp(top)) {
		perror(top);
		return 1;
	}
	snprintf(small, sizeof small, "%s/pack", top);
	put(small, "the pack", 0);
	snprintf(big, sizeof big, "%s/big", top);
	if (!(f = fopen(big, "wb"))) return 1;
	for (int i = 0; i < 100000; i++) fputc('x', f);
	fclose(f);

	saved(small);
	full(big);
	none(small);
	pulled();
	tidy();

	snprintf(cmd, sizeof cmd, "rm -rf '%s'", top);
	if (system(cmd) != 0) failures++;
	if (failures) printf("check-reportcard: %d failed\n", failures);
	else printf("check-reportcard: ok\n");
	return failures != 0;
}
