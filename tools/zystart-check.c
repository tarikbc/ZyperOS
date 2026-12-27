/* SPDX-License-Identifier: GPL-3.0-only
 * The questions of the start's first program (plastron's package/zystart,
 * src/gate.h), each red alone and all of them green together, on a folder
 * that stands for the card; then the launcher's side of the word that lets
 * the next start be a fast one (src/startword.h). tools/zystart-check.sh */
#include <stdarg.h>
#include <stdlib.h>
#include "gate.h"

static int asked, red;
static char dir[200];

static void ask(const char *what, const char *got, const char *want)
{
	asked++;
	if (want ? got && !strcmp(got, want) : !got) return;
	red++;
	printf("RED %s: \"%s\", not \"%s\"\n", what, got ? got : "yes", want ? want : "yes");
}

static void ok(const char *what, int yes)
{
	asked++;
	if (yes) return;
	red++;
	printf("RED %s\n", what);
}

static void sh(const char *f, ...)
{
	char c[900], x[1200];
	va_list a;

	va_start(a, f);
	vsnprintf(c, sizeof c, f, a);
	va_end(a);
	snprintf(x, sizeof x, "cd '%s' && %s", dir, c);
	if (!system(x)) return;
	printf("the check itself: %s\n", c);
	exit(2);
}

static int file(const char *name)
{
	char p[300];
	int fd;

	snprintf(p, sizeof p, "%s/%s", dir, name);
	if ((fd = open(p, O_RDWR | O_CREAT, 0600)) < 0) exit(2);
	return fd;
}

static void to(int fd, const void *b, size_t n, off_t at)
{
	if (pwrite(fd, b, n, at) != (ssize_t)n) exit(2);
}

static uint8_t super[96] = "hsqs", boot[512];
static struct word w;
static int root, data;

static void end_at(uint64_t end)
{
	memcpy(super + 40, &end, 8);
	to(root, super, sizeof super, 0);
}

static void word_to(struct word v)
{
	v.sum = word_sum(&v);
	to(root, &v, sizeof v, (off_t)WORD_AT);
}

static void before(void)
{
	static const int ends[][2] = { { 0x02, 0x08 }, { 0x04, 0x08 }, { 0x14, 0x08 }, { 0x40, 0x08 },
	                               { 0x80, 0x10 }, { 0x80, 0x00 }, { 0x80, 0x80 }, { -1, -1 } };
	const char *line = "root=/dev/mmcblk0p4 zyperos.slot=b zyperos.trial=0";
	static const char *const plain[] = { "zyperos.start=plain zyperos.slot=b", "ro zyperos.start=plain zyperos.slot=b",
		"ro zyperos.start=plain", "ro zyperos.start=plain\n", "ro zyperos.start=plain2 zyperos.start=plain" };
	static const char *const other[] = { "ro zyperos.start=", "ro zyperos.start=fast", "ro zyperos.start=plain2 zyperos.slot=b",
		"ro zyperos.start=Plain", "ro xzyperos.start=plain", "ro zyperos.start= plain", "" };
	struct before q;
	struct word v;
	uint64_t end;

	root = file("root");
	data = file("data");
	q = (struct before){ root, 4, line, data, 0x80, 0x08 };
	for (int i = 48; i < 96; i++) super[i] = (uint8_t)(i * 7);
	end_at(5000);
	memcpy(boot + 3, "EXFAT   ", 8);
	to(data, boot, sizeof boot, 0);
	w = (struct word){ WORD_MAGIC, 0, image_id(super, &end), 4, 1, 0, 0 };
	word_to(w);
	ask("all well", gate_before(&q), NULL);
	v = w; v.good = 0; word_to(v);
	ask("a failed one", gate_before(&q), "the last fast start failed");
	v.fails = WORD_FAILS; word_to(v);
	ask("the last that may fail", gate_before(&q), "three fast starts failed: this image starts plain from now on");
	v.late = WORD_CAME; word_to(v);
	ask("a home that came late, not proved yet", gate_before(&q), "the last home came late");
	v = w; v.good = 0; v.late = WORD_LATE; word_to(v);
	ask("the last late one", gate_before(&q), "three homes in a row came late: this image starts plain from now on");
	v = w; v.part = 2; word_to(v);
	ask("the other slot's word", gate_before(&q), "the word is the other slot's");
	v = w; v.image++; word_to(v);
	ask("another image's word", gate_before(&q), "the word is another image's");
	word_to(w);
	super[8] ^= 1; end_at(5000);
	ask("a new image under the old word", gate_before(&q), "the word is another image's");
	super[8] ^= 1; end_at(WORD_AT + 1);
	ask("an image over the word's place", gate_before(&q), "the image covers the word's place");
	end_at(5000);
	to(root, "good\n", 5, (off_t)WORD_AT);
	ask("something else in the word's place", gate_before(&q), "no word");
	v = w; v.sum = word_sum(&v) ^ 1; to(root, &v, sizeof v, (off_t)WORD_AT);
	ask("half a word", gate_before(&q), "no word");
	word_to(w);
	q.line = "zyperos.trial=1";
	ask("on trial", gate_before(&q), "this slot is on trial");
	q.line = NULL;
	ask("no kernel line", gate_before(&q), "this slot is on trial");
	q.line = "zyperos.trial=0 zyperos.once=1";
	ask("for one time", gate_before(&q), "this slot starts for one time");
	q.line = "zyperos.trial=0 zycharge=1";
	ask("a charger", gate_before(&q), "a charger's start");
	/* The player's own switch: that word, whole, and no other */
	for (size_t i = 0; i < sizeof plain / sizeof *plain; i++) {
		q.line = plain[i];
		ask("the card asks for plain starts", gate_before(&q), "the card asks for plain starts");
	}
	for (size_t i = 0; i < sizeof other / sizeof *other; i++) {
		q.line = other[i];
		ask("the card asks for something else", gate_before(&q), NULL);
	}
	q.line = line;
	for (size_t i = 0; i < sizeof ends / sizeof *ends; i++) {
		q.on = ends[i][0];
		q.off = ends[i][1];
		ask("another end", gate_before(&q), "the last start did not end with a power-off");
	}
	q.on = 0x80;
	q.off = 0x08;
	boot[106] = 2; to(data, boot, sizeof boot, 0);
	ask("a card not closed", gate_before(&q), "the card was not closed cleanly");
	boot[106] = 0; boot[3] = 0; to(data, boot, sizeof boot, 0);
	ask("no exFAT", gate_before(&q), "no games partition");
	boot[3] = 'E'; to(data, boot, sizeof boot, 0);
	ask("all well again", gate_before(&q), NULL);
}

static char card[300], seed[300];
static void on_card(const char *what, const char *want) { ask(what, gate_card(card, seed, "r36s"), want); }

static void after(void)
{
	static const char *const waits[][2] = {
		{ "ZyperOS.next/.ready", "an update waits" },
		{ "ZyperOS/.trial", "a version on trial" },
		{ "ZyperOS.swap/x", "an update was cut short" },
		{ "ZyperOS.bad/x", "an update was cut short" },
		{ ".userdata/r36s/update/rollback", "Roll Back was asked for" },
		{ ".userdata/other/update/rollback", "Roll Back was asked for" },
	}, *const gone[][2] = {
		{ "ZyperOS/launch.sh", "ZyperOS's files are missing" },
		{ "ZyperOS/systems.cfg", "ZyperOS's files are missing" },
		{ "ZyperOS/VERSION", "the card has another version" },
		{ "ZyperOS/zyperos.elf", "the card has another launcher" },
		{ ".userdata/r36s/zyperos.db", "no settings yet" },
		{ ".userdata", "no settings folder" },
		{ "ZyperOS", "no ZyperOS folder" },
	};
	static const char no[] = "the last start did not end with the system's own stop";

	snprintf(card, sizeof card, "%s/card", dir);
	snprintf(seed, sizeof seed, "%s/seed", dir);
	sh("mkdir -p card/.plastron card/ZyperOS card/.userdata/r36s/update card/.userdata/shared seed");
	sh("echo 'stop at 2026-12-26 07:00:00, uptime 61.20 s: the marker of the start is gone' > card/.plastron/shutdown.txt");
	sh("echo 1.1.3 > seed/VERSION");
	sh("{ head -c 700 /dev/zero; printf '\\004\\000\\000\\000\\024\\000\\000\\000\\003\\000\\000\\000GNU\\000abcdefghijklmnopqrst'; "
	   "head -c 8264 /dev/zero; } > seed/zyperos.elf");
	sh("cp seed/* card/ZyperOS/ && touch card/ZyperOS/launch.sh card/ZyperOS/systems.cfg card/.userdata/r36s/zyperos.db");
	on_card("a whole card", NULL);
	for (size_t i = 0; i < sizeof waits / sizeof *waits; i++) {
		sh("mkdir -p \"$(dirname card/%s)\" && touch card/%s", waits[i][0], waits[i][0]);
		on_card(waits[i][0], waits[i][1]);
		sh("rm -rf card/ZyperOS.next card/ZyperOS.swap card/ZyperOS.bad card/%s", waits[i][0]);
	}
	on_card("whole again", NULL);
	for (size_t i = 0; i < sizeof gone / sizeof *gone; i++) {
		sh("mv card/%s away", gone[i][0]);
		on_card(gone[i][0], gone[i][1]);
		sh("mv away card/%s", gone[i][0]);
	}
	sh("echo 1.1.2 > card/ZyperOS/VERSION");
	on_card("an older card", "the card has another version");
	sh("echo 1.1.4 > card/ZyperOS/VERSION");
	on_card("a newer card", "the card has another version");
	sh("cp seed/VERSION card/ZyperOS/");
	sh("printf x | dd of=card/ZyperOS/zyperos.elf bs=1 seek=600 conv=notrunc 2>/dev/null");
	on_card("another build of the same size", "the card has another launcher");
	sh("cp seed/zyperos.elf card/ZyperOS/ && printf y | dd of=card/ZyperOS/zyperos.elf bs=1 seek=720 conv=notrunc 2>/dev/null");
	on_card("only the build's number is another", "the card has another launcher");
	sh("head -c 8000 seed/zyperos.elf > card/ZyperOS/zyperos.elf");
	on_card("a short launcher", "the card has another launcher");
	sh("cp seed/zyperos.elf card/ZyperOS/");
	sh("mkdir -p card/ZyperOS.next && touch card/ZyperOS.next/VERSION");
	on_card("half an update, not ready", NULL);
	sh("cp card/.plastron/shutdown.txt line && rm card/.plastron/shutdown.txt");
	on_card("POWER held through a freeze: no stop's line", no);
	sh(": > card/.plastron/shutdown.txt");
	on_card("the line's file, empty", no);
	for (int i = 1; i < 68; i += 11) {
		sh("head -c %d line > card/.plastron/shutdown.txt", i);
		on_card("the line cut short", no);
	}
	sh("head -c 70 /dev/zero > card/.plastron/shutdown.txt");
	on_card("the file's size there, its bytes not", no);
	sh("(head -c 30 line; head -c 39 /dev/zero; echo) > card/.plastron/shutdown.txt");
	on_card("half its bytes, then zeros", no);
	sh("cp line card/.plastron/shutdown.txt");
	sh("cp seed/zyperos.elf keep; head -c 9000 /dev/zero > seed/zyperos.elf; cp seed/zyperos.elf card/ZyperOS/");
	on_card("the same launcher, with no number", "the image's launcher has no number of its build");
	sh("cp keep seed/zyperos.elf; cp keep card/ZyperOS/zyperos.elf");
	on_card("whole at the end", NULL);
}

static void given(void)
{
	const uint64_t image = 77;
	struct word n;

	memset(&w, 0, sizeof w);
	ok("a death with no word there writes nothing", !word_give(&w, image, 2, 1, 0, &n));
	ok("a good start gives it", word_give(&w, image, 2, 0, 0, &n) && n.good && !n.fails);
	w = n;
	ok("and writes nothing the next time", !word_give(&w, image, 2, 0, 0, &n));
	ok("another slot's death does not take it", !word_give(&w, image, 3, 1, 0, &n));
	ok("another image's death does not take it", !word_give(&w, image + 1, 2, 1, 0, &n));
	for (uint32_t i = 1; i <= WORD_FAILS; i++) {
		ok("a panic before the home takes it back, counted",
		   word_give(&w, image, 2, 1, 0, &n) && !n.good && n.fails == i && n.sum == word_sum(&n));
		w = n;
		ok("the same report again writes nothing", !word_give(&w, image, 2, 1, 0, &n));
		if (i == WORD_FAILS) break;
		ok("the next good start gives it, the count kept", word_give(&w, image, 2, 0, 0, &n) && n.good && n.fails == i);
		w = n;
	}
	ok("after the third it stays away for this image", !word_give(&w, image, 2, 0, 0, &n));
	ok("a new image begins anew", word_give(&w, image + 1, 2, 0, 0, &n) && n.good && !n.fails);
	w = n;
	word_taken(&w);         /* as zystart's word_watch: no home came */
	ok("taken by the first program, it is given again", word_give(&w, image + 1, 2, 0, 0, &n) && n.good && n.fails == 1);
	ok("no image, nothing", !word_give(&w, 0, 2, 0, 0, &n));
}

/* One start: 'g' a home in time, 'l' a late one, 'q' a late one and the end
 * before the launcher proved itself (a game, a power-off), 'n' none ever,
 * 'k' the kernel went down before the home, 'x' a late home and then the
 * kernel, 'e' the launcher ended by itself after a late home, 'p' a plain
 * start though the word is good (a restart). It is a fast
 * one only when the word says so. Returns how often the card was written */
static int one(char how)
{
	const uint64_t image = 78;
	static int died;
	struct word n;
	int fast, wrote = 0;

	if (!how) return died = 0;
	/* A start that went down in the kernel did not end with a power-off */
	fast = !died && how != 'p' && w.magic == WORD_MAGIC && w.sum == word_sum(&w) && w.good;
	if (fast && how != 'g') {
		if (how != 'k') word_taken(&w), wrote++;
		if (strchr("lqxe", how)) wrote += word_came(&w);
		if (how == 'e') word_taken(&w), wrote++;
	}
	if (!(fast && strchr("qnkxe", how)) && word_give(&w, image, 2, died, fast, &n)) w = n, wrote++;
	died = fast && strchr("kx", how);
	return wrote;
}

/* The word after these starts of a new image, the first a plain one */
static const char *row(const char *starts)
{
	static char s[40];

	memset(&w, 0, sizeof w);
	one(0);
	one('g');
	for (; *starts; starts++) one(*starts);
	snprintf(s, sizeof s, "%s fails %u late %u", w.good ? "fast" : "plain", w.fails, w.late & ~WORD_CAME);
	return s;
}

static void late(void)
{
	static const char *const rows[][2] = {
		{ "", "fast fails 0 late 0" },
		{ "ll", "fast fails 0 late 2" },
		{ "llg", "fast fails 0 late 0" },
		{ "llgll", "fast fails 0 late 2" },
		{ "llgllgllgll", "fast fails 0 late 2" },
		{ "lll", "plain fails 0 late 3" },
		{ "lllgggg", "plain fails 0 late 3" },
		/* A plain start between says nothing of how fast a home comes */
		{ "lp", "fast fails 0 late 1" },
		{ "lplpl", "plain fails 0 late 3" },
		{ "qg", "fast fails 0 late 1" },
		{ "qgqg", "fast fails 0 late 2" },
		{ "qgqgqg", "plain fails 0 late 3" },
		{ "qgqggqgqg", "fast fails 0 late 2" },
		/* No home at all: as strict as before, good ones between or not */
		{ "n", "plain fails 1 late 0" },
		{ "ng", "fast fails 1 late 0" },
		{ "ngggngggn", "plain fails 3 late 0" },
		{ "ngggngggngggg", "plain fails 3 late 0" },
		{ "kgggkgggkggg", "plain fails 3 late 0" },
		/* A late home, and then a real end: that counts, not the lateness */
		{ "xg", "plain fails 1 late 0" },
		{ "xgg", "fast fails 1 late 0" },
		{ "xggxggxgg", "plain fails 3 late 0" },
		{ "eg", "fast fails 1 late 0" },
		{ "egegeg", "plain fails 3 late 0" },
		{ "eggeggegg", "plain fails 3 late 0" },
		/* Both kinds, each with its own count */
		{ "ngngll", "fast fails 2 late 2" },
		{ "ngngqg", "fast fails 2 late 1" },
		{ "ngngllgn", "plain fails 3 late 0" },
	};
	struct word was, now;
	int whole = 1, writes = 0;

	for (size_t i = 0; i < sizeof rows / sizeof *rows; i++) ask(rows[i][0], row(rows[i][0]), rows[i][1]);
	row("");
	for (int i = 0; i < 50; i++) writes += one('g');
	ok("a start in time writes nothing", !writes);
	row("ll");
	was = w;
	ok("the first one in time writes the 0, once", one('g') == 1 && one('g') == 0);
	now = w;
	/* The power goes at each byte of that write: the count of before, the 0,
	 * or no word at all, which is a plain start and a new word */
	for (size_t i = 0; i <= sizeof w; i++) {
		w = was;
		memcpy(&w, &now, i);
		if (w.sum != word_sum(&w)) { one(0); one('g'); whole &= w.good && !w.fails && !w.late; }
		else whole &= !memcmp(&w, &was, sizeof w) || !memcmp(&w, &now, sizeof w);
	}
	ok("a power cut in that write leaves a count that can be read", whole);
	ok("late and gone: the word is not due before its launcher asks", !word_came(&w));
}

int main(int argc, char **argv)
{
	if (argc < 2) return 2;
	snprintf(dir, sizeof dir, "%s", argv[1]);
	before();
	after();
	given();
	late();
	printf("zystart: %d asked, %d red\n", asked, red);
	return red != 0;
}
