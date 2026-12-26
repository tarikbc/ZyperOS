/* SPDX-License-Identifier: GPL-3.0-only */
/* The launcher's side of Board Tests (src/boardtest.h), over folders of its
 * own: what it reads of the helper's files, whole and broken, what it says to
 * the FIFO, the run's lock, the result kept on the card, and why a test cannot
 * start.
 *
 *     make check-board-test
 *
 * tools/board-test-run-check.py asks the launcher's question of real helpers
 * with it: `asks DIR` asks without a break until its input ends, then prints
 * how many times it asked and how many of those a test ran; `running DIR`
 * asks once, exit status 0 when one does. `keys FILE SUM` prints the questions
 * the launcher reads in the script of a test file with that SHA-256, a line
 * each. How long these may take is that check's to say.
 *
 * No SDL, no device, no helper. */
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../src/boardtest.h"
/* Bluetooth's header, which the launcher's screens have: a name of ours that
 * is one of its own fails this build */
#include "../src/bt.h"
#include "../src/cableid.h"

static int fails;

#define CHECK(cond, what) do {                                               \
		if (cond) printf("  ok   %s\n", what);                               \
		else { printf("  FAIL %s (line %d)\n", what, __LINE__); fails++; }   \
	} while (0)

static char top[] = "/tmp/boardtest-check.XXXXXX";
static char run[300], state[300], logs[300];

/* A name in the check's folder; four at a time */
static const char *at(const char *name)
{
	static char p[8][400];
	static int k;
	char *s = p[k = (k + 1) % 8];

	snprintf(s, sizeof p[0], "%s/%s", top, name);
	return s;
}

static void put_n(const char *path, const void *data, size_t n)
{
	FILE *f = fopen(path, "w");

	if (!f || fwrite(data, 1, n, f) != n || fclose(f)) {
		perror(path);
		exit(1);
	}
}

static void put(const char *path, const char *text) { put_n(path, text, strlen(text)); }

/* The file as one string, "(none)" when it is not there */
static const char *text_of(const char *path)
{
	static char buf[1 << 20];
	FILE *f = fopen(path, "r");
	size_t n;

	if (!f) return "(none)";
	n = fread(buf, 1, sizeof buf - 1, f);
	fclose(f);
	buf[n] = 0;
	return buf;
}

/* The SHA-256 of a text, as the helper's list has a file's */
static const char *sum_of(const char *text)
{
	static char hex[65];
	uint8_t d[32];
	int i;

	cableid_sha256(text, strlen(text), d);
	for (i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", d[i]);
	return hex;
}

#define SUM_63 "123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
#define SUM    "0" SUM_63

static void lists(void)
{
	const char *file = at("list");
	btest_test t[8];
	char big[4096];
	int n;

	printf("the list\n");
	put(file, "fits\ttest\t220\t220-lights-1\t300\t5\tWhich Light\tIt turns lights on.\t/c/Tests/a.zytest\t" SUM "\n"
	          "damaged\t\t0\t\t0\t0\tb.zytest\t\t/c/Tests/b.zytest\t\n");
	n = btest_list_read(file, t, 8);
	CHECK(n == 2 && !strcmp(t[0].fit, "fits") && t[0].item == 220 && !strcmp(t[0].id, "220-lights-1") &&
	      t[0].limit == 300 && t[0].lines == 5 && !strcmp(t[0].name, "Which Light") &&
	      !strcmp(t[0].says, "It turns lights on.") && !strcmp(t[0].path, "/c/Tests/a.zytest") &&
	      !strcmp(t[0].sum, SUM),
	      "a test's line, every field");
	CHECK(n == 2 && !strcmp(t[1].fit, "damaged") && !*t[1].id && !*t[1].says && !strcmp(t[1].name, "b.zytest") && !*t[1].sum,
	      "a damaged one, its empty fields where they are");
	CHECK(btest_list_read(file, t, 1) == 1, "no more than asked for");
	put(file, "");
	CHECK(btest_list_read(file, t, 8) == 0, "an empty file");
	CHECK(btest_list_read(at("nothing"), t, 8) == 0, "a missing file");
	put(file, "fits\ttest\t1\ta\t1\t1\tA\tS\t/a\t" SUM "\nfits\ttest\t2\tb\t1\t1\tB\tS\t/b\t" SUM);
	CHECK(btest_list_read(file, t, 8) == 1 && t[0].item == 1, "a line cut before its end does not count");
	snprintf(big, sizeof big, "fits\ttest\t1\ta\t1\t1\t%0100d\tS\t/a\t" SUM "\n"     /* a name too long */
	         "fits\ttest\t1\ta\t1\t1\tA\tS\t/a\t" SUM "\tmore\n"             /* a field too many */
	         "fits\ttest\t1\ta\t1\t1\tA\tS\t/a\n"                           /* one too few */
	         "fits\ttest\t1\ta\t1\t1\tA\tS\t/a\t\n"                         /* a test with no sum */
	         "fits\ttest\t1\ta\t1\t1\tA\tS\t/a\t" SUM "0\n"               /* a sum too long */
	         "fits\ttest\t1\ta\t1\t1\tA\tS\t/a\tG" SUM_63 "\n"           /* not a sum */
	         "fits\ttest\tx\ta\t1\t1\tA\tS\t/a\t" SUM "\n"                 /* not a number */
	         "something\n\n"
	         "old\ttest\t3\tc\t1\t1\tC\tS\t/c\t" SUM "\n", 0);
	put(file, big);
	CHECK(btest_list_read(file, t, 8) == 1 && t[0].item == 3, "a line it does not know is passed over");
}

static void statuses(void)
{
	const char *file = at("status");
	btest_status s;

	printf("the status\n");
	put(file, "seq 7\nstate ask\nstep 3 5\nwords What color?\nkey light\nanswer Red\nanswer Another Color\nanswer Not Sure\n");
	CHECK(btest_status_read(file, &s) && s.state == BTEST_ASK && s.seq == 7 && s.step == 3 && s.total == 5 &&
	      !strcmp(s.words, "What color?") && s.nanswers == 3 && !strcmp(s.answer[0], "Red") &&
	      !strcmp(s.answer[1], "Another Color") && !strcmp(s.answer[2], "Not Sure") && !*s.error,
	      "a question");
	{
		static const char *const words[] = { "starting", "step", "ask", "undo", "done", "stopped", "timeout", "failed", "refused" };
		char text[64];
		int i, good = 0;

		for (i = 0; i < 9; i++) {
			snprintf(text, sizeof text, "seq 1\nstate %s\n", words[i]);
			put(file, text);
			good += btest_status_read(file, &s) && s.state == (btest_state)i;
		}
		CHECK(good == 9, "each state");
	}
	put(file, "seq 1\nstate refused\nerror This needs a newer ZyperOS.\n");
	CHECK(btest_status_read(file, &s) && !strcmp(s.error, "This needs a newer ZyperOS.") && !s.step, "an error");
	put(file, "");
	CHECK(!btest_status_read(file, &s), "an empty file");
	CHECK(!btest_status_read(at("nothing"), &s), "a missing file");
	put(file, "seq 7\nstate ask\nanswer Red\nanswer Blu");
	CHECK(btest_status_read(file, &s) && s.nanswers == 1, "a line cut before its end does not count");
	put(file, "seq 7\nstate as");
	CHECK(!btest_status_read(file, &s) && !s.seq, "cut before its state: none");
	put(file, "seq 7\nmore of it\nstate step\nwords Look.\nlater 1 2\n");
	CHECK(btest_status_read(file, &s) && s.state == BTEST_STEP && !strcmp(s.words, "Look."), "a key it does not know");
	put(file, "seq 7\nstate dancing\n");
	CHECK(!btest_status_read(file, &s), "a state it does not know: none");
	put(file, "seq 1\nstate ask\nanswer 1\nanswer 2\nanswer 3\nanswer 4\nanswer 5\nanswer 6\nanswer 7\nanswer 8\n");
	CHECK(btest_status_read(file, &s) && s.nanswers == 7, "seven answers at most");
	unlink(file);
	if (mkfifo(file, 0600)) perror("mkfifo");
	CHECK(!btest_status_read(file, &s), "a FIFO is not waited on");
	unlink(file);
}

static void answers(void)
{
	const char *file = at("answers");
	btest_answer a[4];

	printf("the answers\n");
	put(file, "one\tRed\ntwo\tBlue\none\tGreen\nno tab\nthree\tNothing\nfour\tRe");
	CHECK(btest_answers_read(file, a, 4) == 3 && !strcmp(a[0].key, "one") && !strcmp(a[0].answer, "Green") &&
	      !strcmp(a[1].answer, "Blue") && !strcmp(a[2].key, "three"),
	      "one a key, the last counting, whole lines only");
	CHECK(btest_answers_read(file, a, 1) == 1 && !strcmp(a[0].answer, "Green"), "no more than asked for, and still the last");
	put(file, "");
	CHECK(btest_answers_read(file, a, 4) == 0, "an empty file");
	CHECK(btest_answers_read(at("nothing"), a, 4) == 0, "a missing file");
}

static void journals(void)
{
	static const struct { const char *word; btest_state end; } ends[] = {
		{ "done", BTEST_DONE }, { "stopped", BTEST_STOPPED }, { "timeout", BTEST_TIMEOUT }, { "failed", BTEST_FAILED },
	};
	const char *file = at("state/tests/running");
	static btest_journal j;
	char text[200];
	size_t i;

	printf("the journal\n");
	CHECK(!btest_journal_read(&j), "a missing one");
	mkdir(state, 0755);
	mkdir(at("state/tests"), 0755);
	put(file, "file /c/Tests/a.zytest\nid 220-lights-1\nitem 220\nname Which Light\nstep 4 5\n"
	          "answer one\tRed\nanswer one\tBlue\nanswer two\tNothing\n");
	CHECK(btest_journal_read(&j) && !strcmp(j.t.path, "/c/Tests/a.zytest") &&
	      !strcmp(j.t.id, "220-lights-1") && j.t.item == 220 && !strcmp(j.t.name, "Which Light") && j.end.step == 4 &&
	      j.end.total == 5 && j.n == 2 && !strcmp(j.a[0].answer, "Blue") && !strcmp(j.a[1].key, "two"), "a stopped test");
	CHECK(!j.ended, "with no end of its own");
	for (i = 0; i < sizeof ends / sizeof *ends; i++) {
		snprintf(text, sizeof text, "file /a\nid a\nitem 1\nname A\nanswer one\tRed\nended %s\n", ends[i].word);
		put(file, text);
		CHECK(btest_journal_read(&j) && j.ended && j.end.state == ends[i].end && j.n == 1, ends[i].word);
	}
	put(file, "file /a\nid a\nitem 1\nname A\nended step\n");
	CHECK(btest_journal_read(&j) && !j.ended, "a state that is no end is none");
	put(file, "file /a\nid a\nitem 1\nname A\nended done");
	CHECK(btest_journal_read(&j) && !j.ended, "nor one cut before its line's end");
	put(file, "file /a\nid a\nitem 1\nname A\nlater on\n");
	CHECK(btest_journal_read(&j) && !j.end.step && !j.end.total && !j.n, "no step before the first, and a key it does not know");
	put(file, "file /a\nid a\nitem 1\nname A\nstep 1 2\nanswer one\tRe");
	CHECK(btest_journal_read(&j) && j.end.step == 1 && !j.n, "a line cut before its end does not count");
	put(file, "file /a\nid a\nitem 1\nname A");
	CHECK(!btest_journal_read(&j), "cut before its header ends: none");
	put(file, "");
	CHECK(!btest_journal_read(&j), "an empty one");
	btest_journal_drop();
	CHECK(access(file, F_OK) != 0, "dropped");
	btest_journal_drop();
}

/* Whether the handheld is as it was: the helper's file restart, and the
 * status of this boot's last run */
static void put_back(void)
{
	static const char *const ends[] = { "done", "stopped", "timeout", "failed", "refused" };
	const char *file = at("run/status"), *restart = at("run/restart"), *unended = at("run/unended");
	char text[80];
	size_t i;

	printf("whether all is back\n");
	unlink(run);
	mkdir(run, 0700);
	unlink(file);
	unlink(restart);
	CHECK(btest_put_back(), "no status: a restart put it back, or nothing ran");
	for (i = 0; i < sizeof ends / sizeof *ends; i++) {
		snprintf(text, sizeof text, "seq 9\nstate %s\nerror it said something\n", ends[i]);
		put(file, text);
		CHECK(btest_put_back(), ends[i]);
		put(restart, "");
		CHECK(!btest_put_back(), "and not after a run that did not put all back");
		unlink(restart);
	}
	put(file, "seq 3\nstate step\nstep 1 2\nwords One\n");
	CHECK(!btest_put_back(), "a status with no end, and nothing running: the helper was killed");
	put(file, "seq 5\nstate undo\n");
	CHECK(!btest_put_back(), "killed in the undo too");
	unlink(file);
	put(restart, "");
	CHECK(!btest_put_back(), "with no status either, as before a run");
	CHECK(btest_ready() && !btest_put_back(), "and a run that is made ready does not take it away");
	unlink(restart);
	put(file, "seq 9\nstate done\n");
	put(unended, "");
	CHECK(!btest_put_back(), "a run that never ended, and none running: killed");
	unlink(file);
	CHECK(!btest_put_back(), "with no status too");
	unlink(unended);
	CHECK(BTEST_END_S == 3 + 5 + 20 + 5, "the launcher waits as long as the helper can take");
}

static void says(void)
{
	const char *fifo = at("run/say");
	char got[64];
	ssize_t n;
	int fd;

	printf("the FIFO\n");
	mkdir(run, 0700);
	CHECK(!btest_say_stop(), "no FIFO: false");
	put(fifo, "as it was");
	CHECK(!btest_say_stop() && !strcmp(text_of(fifo), "as it was"), "a file there is not written to");
	unlink(fifo);
	if (mkfifo(fifo, 0600)) perror("mkfifo");
	/* The alarm ends a check that waits for a reader */
	CHECK(!btest_say_stop() && !btest_say_again(1) && !btest_say_answer(1, 0), "nobody reading: false, at once");
	fd = open(fifo, O_RDONLY | O_NONBLOCK);
	CHECK(btest_say_answer(12, 6) && btest_say_again(13) && btest_say_stop(), "said to a reader");
	n = read(fd, got, sizeof got - 1);
	got[n < 0 ? 0 : n] = 0;
	CHECK(!strcmp(got, "answer 12 6\nagain 13\nstop\n"), "each a line");
	CHECK(!btest_say_answer(1, 7) && !btest_say_answer(1, -1) && !btest_say_answer(-1, 0), "no such answer is not said");
	close(fd);
	CHECK(!btest_say_stop(), "the reader gone: false");
	unlink(fifo);
}

/* A process that holds the lock as the helper does, until it is killed: a
 * process does not see a lock of its own */
static pid_t holder(const char *lock)
{
	struct flock whole = { .l_type = F_WRLCK, .l_whence = SEEK_SET };
	int ready[2], fd;
	pid_t pid;
	char c;

	if (pipe(ready) || (pid = fork()) < 0) {
		perror("holder");
		exit(1);
	}
	if (!pid) {
		fd = open(lock, O_RDWR);
		if (fd < 0 || fcntl(fd, F_SETLK, &whole) || write(ready[1], "", 1) != 1) _exit(1);
		for (;;) pause();
	}
	close(ready[1]);
	if (read(ready[0], &c, 1) != 1) {
		printf("  FAIL the lock's holder did not start\n");
		exit(1);
	}
	close(ready[0]);
	return pid;
}

static void locks(void)
{
	const char *status = at("run/status"), *lock = at("run/lock"), *unended = at("run/unended");
	struct stat st;
	pid_t other;

	printf("the run's folder and lock\n");
	unlink(at("state/tests/running"));
	rmdir(at("state/tests"));
	rmdir(state);
	rmdir(run);
	CHECK(!btest_running(), "no folder: no test runs");
	CHECK(btest_folder() && !stat(run, &st) && S_ISDIR(st.st_mode) && (st.st_mode & 0777) == 0700,
	      "the folder, shut to others");
	chmod(run, 0755);
	CHECK(btest_folder() && !stat(run, &st) && (st.st_mode & 0777) == 0700, "one that was open is shut");
	put(status, "seq 9\nstate done\n");
	put(lock, "");
	CHECK(!btest_running(), "a lock nobody holds");
	other = holder(lock);
	CHECK(btest_running(), "a held lock: a test runs");
	put(unended, "");
	CHECK(btest_put_back(), "a run ending now has said so, its mark not gone yet");
	unlink(unended);
	CHECK(!btest_ready() && !strcmp(text_of(status), "seq 9\nstate done\n"), "not ready then, its status left alone");
	kill(other, SIGKILL);
	waitpid(other, NULL, 0);
	CHECK(!btest_running(), "its holder killed: none runs");
	CHECK(btest_ready() && access(status, F_OK) != 0, "ready: the last run's status is gone");
	CHECK(!stat(state, &st) && S_ISDIR(st.st_mode), "and the state folder is there");
	CHECK(btest_ready(), "ready again with no status");
	mkdir(status, 0700);
	CHECK(!btest_ready(), "a status that cannot be removed: not ready");
	rmdir(status);
	unlink(lock);
	rmdir(run);
	put(run, "");
	CHECK(!btest_folder() && !btest_ready(), "a file where the folder goes: false");
	unlink(run);
}

/* A test file's script, for The Script, and the questions it asks */
static void scripts(void)
{
	static const char head[] = "zyperos-script 1\nkind test\nsays sign \xc3\xa9 end\nend 3\nsign key AAAA\n";
	static const char sh[] =
		"#!/bin/sh\n"
		"# ask nobody \"in a comment\"\n"
		"test() {\n"
		"\tstep 1 2 \"ask you what is lit\"; ask one \"Which?\" Red Blue\n"
		"\tif a=$(ask 'two' \"Lit?\" Yes No) && ask \"three\" \"And?\" A; then ask one \"Which, again?\" Red; fi\n"
		"\tfor l in 1 2; do ask \"led$l\" \"Lit?\" Yes; done\n"
		"\techo ask four; task five; ask_it six; ask Seven x; ask\n"
		"}\n";
	const char *file = at("one.test");
	char whole[sizeof head + sizeof sh], keys[4][33], *got;
	size_t len = 1;
	int n;

	printf("the script and its questions\n");
	snprintf(whole, sizeof whole, "%s%s", head, sh);
	put(file, whole);
	got = btest_script_read(file, sum_of(whole), &len);
	CHECK(got && len == strlen(sh) && !strcmp(got, sh), "the script, from after the signature");
	n = got ? btest_script_asks(got, keys, 4) : 0;
	CHECK(n == 3 && !strcmp(keys[0], "one") && !strcmp(keys[1], "two") && !strcmp(keys[2], "three"),
	      "its questions, each once, in the script's order");
	CHECK(got && btest_script_asks(got, keys, 2) == 2, "no more than there is room for");
	free(got);
	whole[strlen(whole) - 3] = 'x';
	put(file, whole);
	whole[strlen(whole) - 3] = 'p';
	CHECK(!btest_script_read(file, sum_of(whole), &len) && !len, "another file than the one listed: none");
	CHECK(!btest_script_read(file, "", &len), "with no sum: none");
	put(file, head);
	got = btest_script_read(file, sum_of(head), &len);
	CHECK(got && !len && !btest_script_asks(got, keys, 4), "an empty script");
	free(got);
	put(file, sh);
	CHECK(!btest_script_read(file, sum_of(sh), &len) && !len, "not a test file: none");
	unlink(file);
	CHECK(!btest_script_read(file, sum_of(sh), &len), "no file: none");
}

static void saves(void)
{
	const char *log = at("logs/" BTEST_LOG_NAME), *part = at("logs/" BTEST_LOG_NAME ".new"), *script = at("run/log");
	btest_test t = { .item = 220, .id = "220-lights-1", .name = "Which Light" };
	btest_status end = { .state = BTEST_DONE };
	btest_answer a[2] = { { "one", "Red" }, { "two", "Not Sure" } };
	static char was[1 << 20];
	const char *now;
	size_t i;

	printf("the result on the card\n");
	mkdir(logs, 0755);
	mkdir(run, 0700);
	put(script, "light one on\nlight one off");
	CHECK(btest_save(&t, &end, a, 2, false), "saved");
	CHECK(!strcmp(text_of(log), "=== Test 220: Which Light ===\nid 220-lights-1\nhandheld r36s\n"
	                            "board R36S clone: R36 Ultra\nZyperOS 1.1.3\nended done\n"
	                            "answer one: Red\nanswer two: Not Sure\nlog:\n  light one on\n  light one off\n\n"),
	      "the block, whole");
	snprintf(was, sizeof was, "%s", text_of(log));
	unlink(script);
	end = (btest_status){ .state = BTEST_FAILED, .step = 2, .total = 5, .error = "the script ended with 1" };
	CHECK(btest_save(&t, &end, a, 0, false), "saved again, with no script log");
	now = text_of(log);
	CHECK(!strncmp(now, was, strlen(was)) && strstr(now + strlen(was), "=== Test 220") == now + strlen(was),
	      "a block after the last");
	CHECK(strstr(now, "ended failed at step 2 of 5\nerror the script ended with 1\n\n"), "how it ended");
	snprintf(was, sizeof was, "%s", now);
	/* A folder where the new file goes: not even root can write it */
	mkdir(part, 0700);
	CHECK(!btest_save(&t, &end, a, 2, false) && !strcmp(text_of(log), was), "a card that does not take it: false, the old log whole");
	rmdir(part);
	end = (btest_status){ .step = 4, .total = 5 };
	CHECK(btest_save(&t, &end, a, 1, true) && strstr(text_of(log), "ended stopped early at step 4 of 5\nanswer one: Red\n"),
	      "a test found in the journal");
	put_n(script, "a\0b\n", 4);
	CHECK(btest_save(&t, &end, a, 0, true) && strstr(text_of(log), "log:\n  a?b\n"), "a NUL in the script's log");
	{
		/* A script that prints what looks like a block: more of it, saved
		 * often enough, than the log keeps */
		FILE *f = fopen(script, "w");
		const char *s, *line;
		int k, blocks = 0, others = 0;

		for (i = 0; f && i < 2000; i++) fputs("=== Test 9: x ===\nid 9-x\nended done\n", f);
		if (f) fclose(f);
		for (k = 0, i = 0; k < 8; k++) i += btest_save(&t, &end, a, 0, false);
		CHECK(i == 8, "saved after such a script");
		s = text_of(log);
		for (line = s; line; line = strchr(line, '\n'), line = line ? line + 1 : NULL) {
			if (strncmp(line, "=== ", 4)) continue;
			if (!strncmp(line, "=== Test 220: Which Light ===\n", 30)) blocks++;
			else others++;
		}
		CHECK(blocks > 1 && !others, "only a block's first line starts with ===");
		CHECK(!strncmp(s, "=== Test 220: ", 14), "the cut is at one of them");
		CHECK(strstr(s, "log:\n  === Test 9: x ===\n  id 9-x\n"), "the script's lines, each set in");
	}
	unlink(script);
	{
		/* A folder that takes the new file and cannot be opened to be
		 * flushed */
		if (geteuid()) {
			chmod(logs, 0300);
			CHECK(!btest_save(&t, &end, a, 0, false), "a log whose folder is not flushed is not kept");
			chmod(logs, 0755);
		}
	}
	{
		/* Far past what is kept: the oldest blocks go, whole */
		FILE *f = fopen(log, "w");

		for (i = 0; f && i < 3000; i++) fprintf(f, "=== Test %zu: Old ===\nlog:\n%0100d\n\n", i, 0);
		if (f) fclose(f);
		CHECK(btest_save(&t, &end, a, 0, false), "saved onto a long log");
		now = text_of(log);
		CHECK(strlen(now) < BTEST_LOG_KEEP + 1024 && !strncmp(now, "=== Test ", 9) && !strstr(now, "Test 0: Old") &&
		      strstr(now, "Test 2999: Old") && strstr(now, "Which Light"), "its end kept, from a block's first line");
	}
	unlink(log);
	if (mkfifo(log, 0600)) perror("mkfifo");
	CHECK(!btest_save(&t, &end, a, 0, false), "what is no file is not waited on, nor replaced");
	unlink(log);
}

static void blocked(void)
{
	str_id battery = btest_blocked(19, false, false, false), game = btest_blocked(80, false, true, false),
	       update = btest_blocked(80, false, false, true);

	printf("why a test cannot start\n");
	CHECK(battery != S_COUNT, "a low battery");
	CHECK(btest_blocked(19, true, false, false) == S_COUNT, "a low battery on the charger is none");
	CHECK(btest_blocked(20, false, false, false) == S_COUNT, "20% is none");
	CHECK(btest_blocked(-1, false, false, false) == S_COUNT, "a battery not known is none");
	CHECK(game != S_COUNT && update != S_COUNT && game != update && game != battery && update != battery,
	      "a game open, an update downloading, each with its own words");
}

/* For tools/board-test-run-check.py */
static int ask(const char *dir, bool once)
{
	struct pollfd in = { STDIN_FILENO, POLLIN, 0 };
	long asked = 0, ran = 0;

	btest_at.run = dir;
	if (once) return btest_running() ? 0 : 1;
	do {
		asked++;
		ran += btest_running();
	} while (poll(&in, 1, 0) == 0);
	printf("%ld %ld\n", asked, ran);
	return 0;
}

static int print_keys(const char *file, const char *sum)
{
	char keys[16][33], *script;
	size_t len;
	int i, n;

	script = btest_script_read(file, sum, &len);
	if (!script) return 1;
	n = btest_script_asks(script, keys, 16);
	for (i = 0; i < n; i++) puts(keys[i]);
	free(script);
	return 0;
}

int main(int argc, char **argv)
{
	char cmd[400];

	if (argc == 3 && !strcmp(argv[1], "asks")) return ask(argv[2], false);
	if (argc == 3 && !strcmp(argv[1], "running")) return ask(argv[2], true);
	if (argc == 4 && !strcmp(argv[1], "keys")) return print_keys(argv[2], argv[3]);
	/* Only ends a check that would hang */
	alarm(60);
	if (!mkdtemp(top)) {
		perror("mkdtemp");
		return 1;
	}
	snprintf(run, sizeof run, "%s/run", top);
	snprintf(state, sizeof state, "%s/state", top);
	snprintf(logs, sizeof logs, "%s/logs", top);
	btest_at = (btest_place){ run, state, logs, "r36s", "R36S clone: R36 Ultra", "1.1.3" };
	lists();
	statuses();
	answers();
	journals();
	says();
	locks();
	put_back();
	scripts();
	saves();
	blocked();
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", top);
	if (system(cmd) != 0) fails++;
	if (fails) printf("boardtest-model-check: %d failed\n", fails);
	return fails != 0;
}
