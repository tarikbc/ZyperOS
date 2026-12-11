/* SPDX-License-Identifier: GPL-3.0-or-later */
/* usbdrive's second.c: the second card borrowed from cardslot for the
 * drive's second LUN. Its state file read as cardslot writes it
 * (package/cardslot/src/cardslot.h), which states can lend the card, the
 * hold's answer, the LUN's device, a card still mounted; and on a stand-in
 * FIFO and state file in a folder, the words written (hold, release, never
 * without a reader, never into a plain file) and the hold followed to its
 * answer from a stand-in cardslot, another process that reads the word and
 * writes its state as cardslot does (state.new, then a rename). */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../src/second.h"
#include "cardslot.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("  FAIL "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static char dir[PATH_MAX], state[PATH_MAX + 16], ctl[PATH_MAX + 16];

/* The state as cardslot writes it: whole, beside, then renamed */
static void write_state(const char *text)
{
	char tmp[PATH_MAX + 32];
	FILE *f;

	snprintf(tmp, sizeof tmp, "%s.new", state);
	if (!(f = fopen(tmp, "w"))) return;
	fputs(text, f);
	fclose(f);
	rename(tmp, state);
}

/* What waits on the FIFO's read end, "" for nothing */
static void drain(int fd, char *out, size_t n)
{
	ssize_t k = read(fd, out, n - 1);

	out[k > 0 ? k : 0] = '\0';
}

/* A stand-in cardslot: waits for one request on `rd`, then writes `answer`
 * (NULL: none) as its next state. The request it read is its exit status:
 * 1 "hold\n", 2 anything else, 3 nothing. */
static pid_t cardslot(int rd, const char *answer)
{
	pid_t pid = fork();

	if (pid == 0) {
		struct pollfd p = { rd, POLLIN, 0 };
		char word[32];

		alarm(10);
		if (poll(&p, 1, -1) != 1) _exit(3);
		drain(rd, word, sizeof word);
		if (answer) write_state(answer);
		_exit(!strcmp(word, CS_REQ_HOLD "\n") ? 1 : word[0] ? 2 : 3);
	}
	return pid;
}

static int ended(pid_t pid)
{
	int st = 0;

	waitpid(pid, &st, 0);
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

int main(int argc, char **argv)
{
	sc_state s, held;
	char out[128], word[32], path[PATH_MAX + 32];
	int rd, fd;
	pid_t pid;

	if (argc < 2) {
		fprintf(stderr, "usage: second-check DIR\n");
		return 2;
	}
	signal(SIGPIPE, SIG_IGN);
	/* a hold that never ends is a failure, not a check that never ends */
	alarm(30);

	printf("cardslot's state file, as usbdrive reads it\n");
	CHECK(sc_parse("seq 12\nstate mounted\nslot TF2\ndisk mmcblk1\ndev /dev/mmcblk1p1\nfs exfat\nkind exFAT\n"
	               "label GAMES\nserial 1A2B-3C4D\nsize 255869321216\nmount /mnt/SDCARD2\nchecked 0\n", &s),
	      "a whole state not read");
	CHECK(s.seq == 12 && !strcmp(s.state, CS_STATE_MOUNTED) && !strcmp(s.disk, "mmcblk1") &&
	      !strcmp(s.dev, "/dev/mmcblk1p1") && !strcmp(s.label, "GAMES") && !s.refused[0],
	      "read as seq %lu, %s, %s, %s, %s", s.seq, s.state, s.disk, s.dev, s.label);
	CHECK(sc_parse("state mounted\nrefused hold busy\nlabel \n", &s) && !strcmp(s.refused, "hold busy") &&
	      !s.label[0], "a refusal or an empty label read as \"%s\" \"%s\"", s.refused, s.label);
	CHECK(!sc_parse("seq 3\ndev /dev/mmcblk1p1\n", &s) && !s.there, "a state with no state line taken");
	CHECK(!sc_parse("", &s) && !sc_parse(NULL, &s), "nothing taken as a state");
	/* A label cut at the field's size on a character's start */
	{
		char text[160] = "state mounted\nlabel ";
		size_t n = strlen(text);

		/* 32 é, 64 bytes: the 63 that fit end inside the last one */
		for (int i = 0; i < 32; i++) n += (size_t)sprintf(text + n, "\xc3\xa9");
		strcat(text, "\n");
		sc_parse(text, &s);
		CHECK(strlen(s.label) == 62 && (unsigned char)s.label[61] == 0xa9, "a label cut inside a character (%zu bytes)",
		      strlen(s.label));
	}

	printf("which states lend the card, and the hold's answer\n");
	{
		static const struct { const char *word; bool lend; } W[] = {
			{ CS_STATE_MOUNTED, true }, { CS_STATE_EJECTED, true }, { CS_STATE_UNREADABLE, true },
			{ CS_STATE_FAILED, true }, { CS_STATE_ABSENT, false }, { CS_STATE_READING, false },
			{ CS_STATE_CHECKING, false }, { CS_STATE_HELD, false }, { "sleeping", false },
		};

		for (size_t i = 0; i < sizeof W / sizeof W[0]; i++) {
			char text[64];

			snprintf(text, sizeof text, "seq 1\nstate %s\n", W[i].word);
			sc_parse(text, &s);
			CHECK(sc_lendable(&s) == W[i].lend, "%s: lent %d", W[i].word, sc_lendable(&s));
		}
		sc_parse(NULL, &s);
		CHECK(!sc_lendable(&s), "no state file (one slot) lends a card");
	}
	sc_parse("seq 7\nstate mounted\n", &s);
	CHECK(sc_hold_answer(&s, 7) == SC_WAIT, "the state the hold was asked on taken as its answer");
	sc_parse("seq 8\nstate held\ndev /dev/mmcblk1p1\n", &s);
	CHECK(sc_hold_answer(&s, 7) == SC_HELD, "held not taken");
	sc_parse("seq 8\nstate mounted\nrefused hold busy\n", &s);
	CHECK(sc_hold_answer(&s, 7) == SC_NO, "a refusal taken as held");
	sc_parse("seq 8\nstate absent\n", &s);
	CHECK(sc_hold_answer(&s, 7) == SC_NO, "the card pulled out taken as held");
	sc_parse("seq 1\nstate reading\n", &s);
	CHECK(sc_hold_answer(&s, 7) == SC_NO, "cardslot started again taken as held");
	sc_parse(NULL, &s);
	CHECK(sc_hold_answer(&s, 7) == SC_NO, "no state file waited on");

	printf("the LUN's device, and a card still mounted\n");
	sc_parse("state held\ndisk mmcblk1\ndev /dev/mmcblk1p2\n", &s);
	CHECK(sc_lun_file(&s, out, sizeof out) && !strcmp(out, "/dev/mmcblk1p2"), "the partition: \"%s\"", out);
	sc_parse("state held\ndisk mmcblk1\ndev \n", &s);
	CHECK(sc_lun_file(&s, out, sizeof out) && !strcmp(out, "/dev/mmcblk1"), "no partition chosen: \"%s\"", out);
	sc_parse("state held\n", &s);
	CHECK(!sc_lun_file(&s, out, sizeof out), "a LUN with no device");
	sc_parse("state held\ndev /etc/passwd\n", &s);
	CHECK(!sc_lun_file(&s, out, sizeof out), "a file outside /dev given to the computer");
	sc_parse("state held\ndev /dev/../etc/shadow\n", &s);
	CHECK(!sc_lun_file(&s, out, sizeof out), "a path out of /dev given to the computer");
	sc_parse("state held\ndisk ../sda\n", &s);
	CHECK(!sc_lun_file(&s, out, sizeof out), "a disk name with a path taken");
	{
		const char *m = "/dev/root / squashfs ro 0 0\n/dev/mmcblk0p3 /mnt/SDCARD exfat rw 0 0\n"
		                "/dev/mmcblk1p1 /mnt/SDCARD2 exfat rw,noatime 0 0\n/dev/sda1 /mnt/usb vfat rw 0 0\n";

		CHECK(sc_mounted(m, "/dev/mmcblk1p1"), "the mounted partition read as free");
		CHECK(sc_mounted(m, "/dev/mmcblk1"), "a disk with a partition mounted read as free");
		CHECK(sc_mounted(m, "/dev/sda"), "sda with sda1 mounted read as free");
		CHECK(!sc_mounted(m, "/dev/mmcblk1p2"), "another partition read as mounted");
		CHECK(!sc_mounted("/dev/mmcblk1p10 /x exfat rw 0 0\n", "/dev/mmcblk1p1"), "p10 read as p1");
		CHECK(!sc_mounted("/dev/mmcblk10p1 /x exfat rw 0 0\n", "/dev/mmcblk1"), "mmcblk10 read as mmcblk1's");
		CHECK(!sc_mounted(m, "/dev/mmcblk2"), "a disk with nothing mounted read as mounted");
	}

	printf("the words on a stand-in FIFO\n");
	snprintf(dir, sizeof dir, "%s", argv[1]);
	snprintf(path, sizeof path, "rm -rf '%s'", dir);
	if (system(path)) { /* made below either way */ }
	mkdir(dir, 0700);
	snprintf(state, sizeof state, "%s/state", dir);
	snprintf(ctl, sizeof ctl, "%s/ctl", dir);
	CHECK(!sc_request(ctl, CS_REQ_HOLD), "a word written with no FIFO");
	fd = open(ctl, O_WRONLY | O_CREAT, 0600);
	close(fd);
	CHECK(!sc_request(ctl, CS_REQ_HOLD), "a word written into a plain file");
	{
		struct stat st;

		CHECK(!stat(ctl, &st) && st.st_size == 0, "the plain file written");
	}
	unlink(ctl);
	CHECK(!mkfifo(ctl, 0600), "no FIFO made: %s", strerror(errno));
	CHECK(!sc_request(ctl, CS_REQ_HOLD), "a word written with nobody reading (no cardslot)");
	/* Read and write, as cardslot opens its FIFO: read only, the end reads
	 * as hung up whenever no writer has it open after one did, so the
	 * stand-in below could wake before the hold was asked and write its
	 * answer first, and the hold then waited for one that had already come */
	rd = open(ctl, O_RDWR | O_NONBLOCK);
	CHECK(sc_request(ctl, CS_REQ_RELEASE), "release not written");
	drain(rd, word, sizeof word);
	CHECK(!strcmp(word, CS_REQ_RELEASE "\n"), "the FIFO got \"%s\", not release", word);
	CHECK(!sc_request(ctl, "a-word-too-long-to-be-one") && !sc_request(ctl, ""), "a word that is none written");

	printf("a hold followed to cardslot's answer\n");
	write_state("seq 4\nstate mounted\ndisk mmcblk1\ndev /dev/mmcblk1p1\nlabel GAMES\nmount /mnt/SDCARD2\n");
	pid = cardslot(rd, "seq 5\nstate held\ndisk mmcblk1\ndev /dev/mmcblk1p1\nlabel GAMES\n");
	CHECK(sc_hold(ctl, state, &held), "held, not taken");
	CHECK(ended(pid) == 1, "cardslot did not get hold");
	CHECK(!strcmp(held.state, CS_STATE_HELD) && !strcmp(held.dev, "/dev/mmcblk1p1") && held.seq == 5,
	      "held as %s %s %lu", held.state, held.dev, held.seq);

	write_state("seq 9\nstate ejected\ndisk mmcblk1\ndev /dev/mmcblk1p1\n");
	pid = cardslot(rd, "seq 10\nstate held\ndisk mmcblk1\ndev /dev/mmcblk1p1\n");
	CHECK(sc_hold(ctl, state, &held) && ended(pid) == 1, "an ejected card not lent");

	write_state("seq 2\nstate unreadable\ndisk mmcblk1\ndev \n");
	pid = cardslot(rd, "seq 3\nstate held\ndisk mmcblk1\ndev \n");
	CHECK(sc_hold(ctl, state, &held) && ended(pid) == 1, "a card the handheld cannot read not lent");
	CHECK(sc_lun_file(&held, out, sizeof out) && !strcmp(out, "/dev/mmcblk1"), "an unreadable card lent as \"%s\"", out);

	write_state("seq 4\nstate mounted\ndisk mmcblk1\ndev /dev/mmcblk1p1\n");
	pid = cardslot(rd, "seq 5\nstate mounted\ndisk mmcblk1\ndev /dev/mmcblk1p1\nrefused hold busy\n");
	CHECK(!sc_hold(ctl, state, &held), "a refused hold taken as held");
	CHECK(ended(pid) == 1, "cardslot did not get hold (refused)");

	write_state("seq 4\nstate mounted\ndisk mmcblk1\ndev /dev/mmcblk1p1\n");
	pid = cardslot(rd, "seq 5\nstate absent\nslot TF2\ndisk mmcblk1\n");
	CHECK(!sc_hold(ctl, state, &held), "a card pulled out during the hold taken as held");
	CHECK(ended(pid) == 1, "cardslot did not get hold (pulled out)");

	/* Not to be lent: nothing asked, nothing waited for */
	write_state("seq 4\nstate checking\ndisk mmcblk1\ndev /dev/mmcblk1p1\n");
	CHECK(!sc_hold(ctl, state, &held), "a card being checked held");
	drain(rd, word, sizeof word);
	CHECK(!word[0], "\"%s\" asked of a card being checked", word);
	write_state("seq 4\nstate absent\nslot TF2\ndisk mmcblk1\n");
	CHECK(!sc_hold(ctl, state, &held), "an empty slot held");
	drain(rd, word, sizeof word);
	CHECK(!word[0], "\"%s\" asked of an empty slot", word);
	/* No cardslot on the FIFO: false at once, not a wait */
	close(rd);
	write_state("seq 4\nstate mounted\ndisk mmcblk1\ndev /dev/mmcblk1p1\n");
	CHECK(!sc_hold(ctl, state, &held), "held with no cardslot");
	/* One slot: no folder, no file */
	snprintf(path, sizeof path, "%s/none/state", dir);
	CHECK(!sc_hold(ctl, path, &held), "held with no state file");

	if (fails) {
		printf("second-check: %d failed\n", fails);
		return 1;
	}
	printf("second-check: all passed\n");
	return 0;
}
