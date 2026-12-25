/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * What the launcher tells the side lights' gauge (src/sidelights.h): the
 * lines, word for word as plastron's gauge reads them (package/gauge/src/
 * lights.h, lights_line), the FIFO writer that must never make the launcher
 * wait or die, and when a File Transfer batch counts as finished.
 *
 * The FIFO is a real one, in a folder of this run's own, so two runs at once
 * do not meet. plastron's gauge rules are linked in (package/gauge/src/
 * lights.c), so the setting's line is held to the gauge's own reading.
 */
#include "../src/sidelights.h"
#include "../src/design.h"
#include "../plastron/buildroot/package/gauge/src/lights.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int fails, checks;

#define CHECK(cond, ...) do { \
	checks++; \
	if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
} while (0)

/* fn(arg) in a child process given 30 s, and what it returned, or -1 if it did not come back.
 * What the FIFO's calls must not do is wait - for a reader that never comes, on a pipe that
 * never empties - and that wait is for ever: so a call that comes back at all did not wait, on
 * any computer, and the child's alarm ends one that does. They were timed (under 100 ms, under
 * 5 s for 20000) until make check four at a time on a loaded Mac took longer for calls that
 * never waited (2026-11-24). */
static int in_child(int (*fn)(void *), void *arg)
{
	int p[2], r = -1, st;
	pid_t pid;

	fflush(stdout);
	if (pipe(p) < 0) return -1;
	if ((pid = fork()) == 0) {
		int v;

		close(p[0]);
		alarm(30);
		v = fn(arg);
		_exit(write(p[1], &v, sizeof v) == (ssize_t)sizeof v ? 0 : 2);
	}
	close(p[1]);
	if (pid < 0 || read(p[0], &r, sizeof r) != (ssize_t)sizeof r) r = -1;
	close(p[0]);
	if (pid > 0) waitpid(pid, &st, 0);
	return r;
}

static int say_done(void *path)
{
	return side_lights_say_to(path, "done");
}

/* 20000 lines to a gauge that stopped reading: how many went */
static int say_20000(void *path)
{
	int n, sent = 0;

	for (n = 0; n < 20000; n++)
		if (side_lights_say_to(path, "level volume 10 20")) sent++;
	return sent;
}

#define ON(p) (1u << (p))

/* The setting's line, read as plastron's gauge reads it (lights_parse) */
static void setting(void)
{
	char l[96];
	side_lights on;

	CHECK(side_lights_parse(NULL) == LIGHTS_DEFAULT && side_lights_parse("") == LIGHTS_DEFAULT,
	      "no file, or an empty one: every part but Battery Level (My pick: everything on)");
	CHECK(LIGHTS_DEFAULT == (LIGHTS_ALL & ~ON(LP_BATTERY)) && LP_BATTERY == LP_COUNT - 1,
	      "Battery Level: the last bit, and the one part a new card has off");
	CHECK(side_lights_parse("auto\n") == LIGHTS_DEFAULT, "today's Auto: every part but Battery Level");
	CHECK(side_lights_parse("auto level done cheer\n") == LIGHTS_DEFAULT,
	      "a line from before Battery Level: it stays off");
	CHECK(side_lights_parse("charging\n") == ON(LP_BAR), "today's Charging: the bar, and no newer part");
	CHECK(side_lights_parse("low") == ON(LP_LOW), "today's Low Battery: the red flash");
	CHECK(side_lights_parse("off") == 0, "today's Off: nothing");
	CHECK(side_lights_parse("auto -level -cheer") == (ON(LP_BAR) | ON(LP_LOW) | ON(LP_DONE)),
	      "auto with two parts off");
	CHECK(side_lights_parse("off level done") == (ON(LP_LEVEL) | ON(LP_DONE)), "off with two parts on");
	CHECK(side_lights_parse("charging low -bar") == ON(LP_LOW), "a later bar or low word wins");
	CHECK(side_lights_parse("auto shiny -done game") == (LIGHTS_DEFAULT & ~ON(LP_DONE)), "unknown words are left alone");
	CHECK(side_lights_parse("rainbow") == LIGHTS_DEFAULT, "an unknown first word reads as auto");
	CHECK(side_lights_parse("  auto\t-level  \n") == (LIGHTS_DEFAULT & ~ON(LP_LEVEL)), "spaces and tabs");
	CHECK(side_lights_parse("lowish") == LIGHTS_DEFAULT && side_lights_parse("of") == LIGHTS_DEFAULT &&
	      side_lights_parse("auto batteryy") == LIGHTS_DEFAULT, "a word is whole, not its start");
	CHECK(side_lights_parse("auto level done cheer battery") == LIGHTS_ALL, "every part, Battery Level too");
	CHECK(side_lights_parse("off -level -done -cheer battery") == ON(LP_BATTERY), "Battery Level alone");
	CHECK(side_lights_parse("charging battery") == (ON(LP_BAR) | ON(LP_BATTERY)), "Charging with Battery Level");
	CHECK(side_lights_parse("battery") == LIGHTS_ALL, "battery as the first word: auto, and the part on");
	CHECK(side_lights_parse("auto battery -battery") == LIGHTS_DEFAULT, "a later -battery wins");

	side_lights_line(LIGHTS_ALL, l, sizeof l);
	CHECK(!strcmp(l, "auto level done cheer battery"), "every part: \"%s\"", l);
	side_lights_line(LIGHTS_DEFAULT, l, sizeof l);
	CHECK(!strcmp(l, "auto level done cheer -battery"), "a new card's: \"%s\"", l);
	side_lights_line(0, l, sizeof l);
	CHECK(!strcmp(l, "off -level -done -cheer -battery"), "none: \"%s\"", l);
	side_lights_line(ON(LP_BAR) | ON(LP_CHEER), l, sizeof l);
	CHECK(!strcmp(l, "charging -level -done cheer -battery"), "the bar and achievements: \"%s\"", l);
	side_lights_line(ON(LP_BATTERY), l, sizeof l);
	CHECK(!strcmp(l, "off -level -done -cheer battery"), "Battery Level alone: \"%s\"", l);
	side_lights_line(ON(LP_LOW), l, sizeof l);
	CHECK(!strncmp(l, "low ", 4), "the red flash alone starts with low, as older gauges read it");
	for (on = 0; on <= LIGHTS_ALL; on++) {
		side_lights_line(on, l, sizeof l);
		CHECK(side_lights_parse(l) == on, "every setting reads back as itself (%u: \"%s\")", on, l);
	}
	CHECK(side_lights_flip(LIGHTS_ALL, LP_DONE) == (LIGHTS_ALL & ~ON(LP_DONE)) &&
	      side_lights_has(ON(LP_LEVEL), LP_LEVEL) && !side_lights_has(ON(LP_LEVEL), LP_BAR), "flip and has");
}

/* Every setting's line as plastron's gauge reads it (lights_parse), each
 * part where the launcher meant it; and the gauge's reading of no file and
 * of the old words, the launcher's too */
static void gauge_reads(void)
{
	static const char *const OLD[] = { "", "auto", "charging", "low", "off", "auto -level", "rainbow" };
	struct lights_cfg c;
	char l[96];
	side_lights on;
	size_t i;

	for (on = 0; on <= LIGHTS_ALL; on++) {
		side_lights_line(on, l, sizeof l);
		memset(&c, 0x55, sizeof c);
		lights_parse(&c, l);
		CHECK(c.bar == side_lights_has(on, LP_BAR) && c.low == side_lights_has(on, LP_LOW) &&
		      c.level == side_lights_has(on, LP_LEVEL) && c.done == side_lights_has(on, LP_DONE) &&
		      c.cheer == side_lights_has(on, LP_CHEER) && c.battery == side_lights_has(on, LP_BATTERY),
		      "the gauge reads \"%s\" as the launcher wrote it", l);
	}
	for (i = 0; i < sizeof OLD / sizeof OLD[0]; i++) {
		on = side_lights_parse(OLD[i]);
		memset(&c, 0x55, sizeof c);
		lights_parse(&c, OLD[i]);
		CHECK(c.bar == side_lights_has(on, LP_BAR) && c.low == side_lights_has(on, LP_LOW) &&
		      c.level == side_lights_has(on, LP_LEVEL) && c.done == side_lights_has(on, LP_DONE) &&
		      c.cheer == side_lights_has(on, LP_CHEER) && !c.battery && !side_lights_has(on, LP_BATTERY),
		      "\"%s\": the gauge and the launcher agree, Battery Level off", OLD[i]);
	}
}

/* RGB lights at rest (side_rest): kept above the parts' bits, written as
 * words only away from their defaults, read back as themselves and as the
 * gauge reads them, in the line's room with every word said */
static void rest(void)
{
	static const char *const zones[] = { "center", "left", "right", NULL };
	struct lights_cfg c;
	char l[SIDE_LIGHTS_LINE_MAX], line[48];
	side_rest r, back;
	side_lights on;
	side_lights_preview pv;
	int e, col, g;
	unsigned u;

	side_lights_env(0xbef23c, zones);
	r = side_rest_of(LIGHTS_DEFAULT);
	CHECK(r.effect == SL_REST_OFF && r.color == SIDE_COLOR_ACCENT && r.glow == SL_GLOW_MEDIUM && !r.unlit,
	      "a setting with no rest bits: Off, Theme Accent, Medium, every zone on");
	CHECK(side_lights_parts(side_rest_put(LIGHTS_DEFAULT, (side_rest){ SL_REST_BREATHE, 4, SL_GLOW_HIGH, 5 })) ==
	      LIGHTS_DEFAULT, "the rest settings change no part");
	side_lights_line(side_rest_put(LIGHTS_DEFAULT, SIDE_REST_DEFAULT), l, sizeof l);
	CHECK(!strcmp(l, "auto level done cheer -battery"), "at their defaults, the line it always was: \"%s\"", l);

	/* Every look, round the line and back, and as the gauge reads it */
	for (e = 0; e < SL_REST_EFFECTS; e++)
		for (col = 0; col <= DS_ACCENTS; col++)
			for (g = 0; g < SL_GLOW_LEVELS; g++)
				for (u = 0; u < 8; u++) {
					r = (side_rest){ (side_rest_effect)e, col, (side_glow)g, u };
					on = side_rest_put(ON(LP_BAR) | ON(LP_CHEER), r);
					side_lights_line(on, l, sizeof l);
					back = side_rest_of(side_lights_parse(l));
					CHECK(side_lights_parse(l) == on && back.effect == r.effect && back.color == r.color &&
					      back.glow == r.glow && back.unlit == r.unlit, "\"%s\" reads back as itself", l);
					memset(&c, 0x55, sizeof c);
					lights_parse(&c, l);
					CHECK(c.rest == (e == SL_REST_STEADY ? REST_STEADY : e == SL_REST_BREATHE ? REST_BREATHE : REST_OFF) &&
					      (e == SL_REST_OFF || c.rgb == side_rest_rgb(col)) &&
					      c.glow == (g == SL_GLOW_LOW ? GLOW_LOW : g == SL_GLOW_HIGH ? GLOW_HIGH : GLOW_MEDIUM) &&
					      c.bar && !c.low && !c.level && !c.done && c.cheer && !c.battery,
					      "the gauge reads \"%s\" as the launcher meant it", l);
					CHECK(!strstr(l, "unlit=") == !u, "unlit= only with a zone off: \"%s\"", l);
				}
	/* The longest line there is: every part's word, every rest word, every
	 * zone off, the longest accent's id */
	r = (side_rest){ SL_REST_BREATHE, 5, SL_GLOW_HIGH, 7 };
	side_lights_line(side_rest_put(0, r), l, sizeof l);
	CHECK(strlen(l) < 120 && side_rest_of(side_lights_parse(l)).unlit == 7,
	      "the longest line, %zu bytes, in the room (%d): \"%s\"", strlen(l), SIDE_LIGHTS_LINE_MAX, l);
	memset(&c, 0x55, sizeof c);
	lights_parse(&c, l);
	CHECK(!strcmp(c.unlit, "center,left,right") && c.rest == REST_BREATHE && c.glow == GLOW_HIGH,
	      "and the gauge reads its zones by their words: %s", c.unlit);

	/* Theme Accent's colour is the theme's, said by the launcher; a named
	 * one is its accent's */
	side_lights_env(0x74b0ff, zones);
	side_lights_line(side_rest_put(LIGHTS_DEFAULT, (side_rest){ SL_REST_STEADY, SIDE_COLOR_ACCENT, SL_GLOW_MEDIUM, 0 }),
	                 l, sizeof l);
	CHECK(strstr(l, " rest=steady rgb=74B0FF") && !strstr(l, "color="), "Theme Accent: the theme's colour: \"%s\"", l);
	CHECK(side_rest_rgb(1) == 0xbef23c && side_rest_rgb(DS_ACCENTS) == 0xd3d5cf && !strcmp(side_rest_color_id(4), "blue"),
	      "the accents' colours and ids, as Theme has them");
	side_lights_line(side_rest_put(LIGHTS_DEFAULT, (side_rest){ SL_REST_OFF, 6, SL_GLOW_MEDIUM, 0 }), l, sizeof l);
	CHECK(strstr(l, " color=pink") && !strstr(l, "rgb=") && !strstr(l, "rest="),
	      "a colour chosen with Effect Off: kept, and nothing for the gauge to show: \"%s\"", l);
	/* Words from another release, and a zone this handheld has not */
	r = side_rest_of(side_lights_parse("auto rest=sparkle color=gold glow=max unlit=top,left"));
	CHECK(r.effect == SL_REST_OFF && r.color == SIDE_COLOR_ACCENT && r.glow == SL_GLOW_MEDIUM && r.unlit == 2,
	      "words it does not know: the defaults; a zone it has not: left alone");
	side_lights_env(0xbef23c, NULL);
	CHECK(!side_rest_of(side_lights_parse("auto unlit=left")).unlit, "no zones: none off");
	CHECK(side_lights_parse("auto rest=steady") == side_rest_put(LIGHTS_ALL & ~ON(LP_BATTERY),
	                                                             (side_rest){ SL_REST_STEADY, 0, SL_GLOW_MEDIUM, 0 }) &&
	      side_lights_parts(side_lights_parse("off rest=steady")) == 0,
	      "the rest words are no part, and leave the parts to the others");

	/* The look's preview, said again each second and at once when it changes */
	memset(&pv, 0, sizeof pv);
	r = (side_rest){ SL_REST_BREATHE, 4, SL_GLOW_LOW, 0 };
	CHECK(side_lights_preview_rest(&pv, r, 1000, line, sizeof line) && !strcmp(line, "preview rest 74B0FF breathe low"),
	      "the look as a preview line: %s", line);
	CHECK(!side_lights_preview_rest(&pv, r, 1500, line, sizeof line), "the same look within a second: nothing");
	CHECK(side_lights_preview_rest(&pv, r, 2000, line, sizeof line), "again after a second");
	r.glow = SL_GLOW_HIGH;
	CHECK(side_lights_preview_rest(&pv, r, 2100, line, sizeof line) && !strcmp(line, "preview rest 74B0FF breathe high"),
	      "another look at once: %s", line);
	CHECK(side_lights_preview_step(&pv, LP_BAR, 2200, line, sizeof line) && !strcmp(line, "preview bar"),
	      "a part's row after it at once: %s", line);
	{
		struct lights_state st;

		lights_init(&st);
		lights_line(&st, &c, "preview rest 74B0FF breathe high", 0);
		CHECK(st.pv_part == PV_REST && st.pv_rgb == 0x74b0ff && st.pv_rest == REST_BREATHE && st.pv_glow == GLOW_HIGH,
		      "the gauge reads the launcher's preview line");
	}
}

static void lines(void)
{
	char l[64];

	side_lights_level_line(l, sizeof l, true, 12, 20);
	CHECK(!strcmp(l, "level volume 12 20"), "volume: \"%s\"", l);
	side_lights_level_line(l, sizeof l, false, 0, 11);
	CHECK(!strcmp(l, "level brightness 0 11"), "brightness: \"%s\"", l);
	CHECK(!strcmp(SIDE_LIGHTS_DONE, "done") && !strcmp(SIDE_LIGHTS_CHEER, "cheer"), "done and cheer");
	CHECK(!strcmp(SIDE_LIGHTS_FIFO, "/run/gauge"), "the FIFO the gauge makes");
}

static void fifo(void)
{
	char dir[] = "/tmp/sidelights-check.XXXXXX", path[64], buf[256];
	int rd, wr, said, sent;
	ssize_t got;

	if (!mkdtemp(dir)) { CHECK(0, "mkdtemp: %s", strerror(errno)); return; }
	snprintf(path, sizeof path, "%s/gauge", dir);

	CHECK(!side_lights_say_to(path, "done"), "no FIFO at all: false");
	CHECK(access(path, F_OK) != 0, "and nothing made in its place");

	if (mkfifo(path, 0600) < 0) { CHECK(0, "mkfifo: %s", strerror(errno)); return; }
	said = in_child(say_done, path);
	CHECK(said == 0, "a FIFO nobody reads: false");
	CHECK(said >= 0, "and at once, not waiting for a reader");

	/* The gauge holds it open for reading and writing both */
	rd = open(path, O_RDWR | O_NONBLOCK);
	CHECK(rd >= 0, "open as the gauge does");
	CHECK(side_lights_say_to(path, "level volume 3 20"), "with a reader: sent");
	CHECK(side_lights_say_to(path, SIDE_LIGHTS_DONE), "and another");
	got = read(rd, buf, sizeof buf - 1);
	buf[got > 0 ? got : 0] = '\0';
	CHECK(!strcmp(buf, "level volume 3 20\ndone\n"), "the lines, whole, a newline each: \"%s\"", buf);

	/* A Board Test holds the lights: a glance is lost, a state is kept and
	 * said at the end, as it is by then */
	side_lights_hold(true);
	CHECK(!side_lights_say_to(path, "level volume 4 20") && !side_lights_say_to(path, SIDE_LIGHTS_DONE) &&
	      !side_lights_say_to(path, SIDE_LIGHTS_CHEER) && !side_lights_say_to(path, SIDE_LIGHTS_DARK_ON) &&
	      !side_lights_say_to(path, "move 100 0") && !side_lights_say_to(path, "move 0 0"),
	      "held: nothing is sent");
	got = read(rd, buf, sizeof buf - 1);
	CHECK(got < 0 && errno == EAGAIN, "and nothing reached the reader");
	side_lights_hold(false);
	got = read(rd, buf, sizeof buf - 1);
	buf[got > 0 ? got : 0] = '\0';
	CHECK(!strcmp(buf, "dark on\nmove 0 0\n"), "let go: the states' last lines, no glance: \"%s\"", buf);
	side_lights_hold(true);
	side_lights_hold(false);
	CHECK(side_lights_say_to(path, SIDE_LIGHTS_DONE), "and lines go again");
	got = read(rd, buf, sizeof buf - 1);
	buf[got > 0 ? got : 0] = '\0';
	CHECK(!strcmp(buf, "done\n"), "with nothing said twice: \"%s\"", buf);

	CHECK(!side_lights_say_to(path, ""), "an empty line is not sent");
	memset(buf, 'x', 100);
	buf[100] = '\0';
	CHECK(!side_lights_say_to(path, buf), "a line too long for one write is not sent");
	got = read(rd, buf, sizeof buf - 1);
	CHECK(got < 0 && errno == EAGAIN, "and nothing reached the reader");

	/* A gauge that stopped reading: the pipe fills, and the launcher goes on */
	sent = in_child(say_20000, path);
	CHECK(sent >= 0, "without waiting on it");
	CHECK(sent >= 0 && sent < 20000, "a full pipe refuses lines (%d of 20000 went)", sent);
	/* What went in went whole: every line complete */
	{
		long total = 0, newlines = 0;

		while ((got = read(rd, buf, sizeof buf)) > 0) {
			total += got;
			for (ssize_t i = 0; i < got; i++) newlines += buf[i] == '\n';
		}
		CHECK(total == (long)sent * 19 && newlines == sent, "only whole lines (%ld bytes, %ld lines, %d sent)",
		      total, newlines, sent);
	}

	/* A writer opened while the gauge reads, which then goes: the write
	 * raises SIGPIPE, which must not end this process */
	wr = open(path, O_WRONLY | O_NONBLOCK);
	close(rd);
	CHECK(!side_lights_say_to(path, "done"), "the gauge gone: false");
	if (wr >= 0) close(wr);
	{
		sigset_t pend;

		sigpending(&pend);
		CHECK(!sigismember(&pend, SIGPIPE), "and no SIGPIPE left waiting");
	}

	unlink(path);
	rmdir(dir);
}

/* The SIGPIPE path proper: a write with no reader left. Opened while one
 * reads, then the reader closes before the write; done by hand, as the
 * writer cannot be paused between its open and its write. */
static void sigpipe(void)
{
	char dir[] = "/tmp/sidelights-check.XXXXXX", path[64];
	int rd, wr;

	if (!mkdtemp(dir)) return;
	snprintf(path, sizeof path, "%s/gauge", dir);
	if (mkfifo(path, 0600) < 0) return;
	rd = open(path, O_RDONLY | O_NONBLOCK);
	wr = open(path, O_WRONLY | O_NONBLOCK);
	close(rd);
	/* The same steps side_lights_say_to takes after its open */
	{
		sigset_t p, old, pend;
		int sig;
		ssize_t w;

		sigemptyset(&p);
		sigaddset(&p, SIGPIPE);
		sigprocmask(SIG_BLOCK, &p, &old);
		w = write(wr, "done\n", 5);
		CHECK(w < 0 && errno == EPIPE, "no reader: EPIPE");
		if (!sigpending(&pend) && sigismember(&pend, SIGPIPE)) sigwait(&p, &sig);
		sigprocmask(SIG_SETMASK, &old, NULL);
		sigpending(&pend);
		CHECK(!sigismember(&pend, SIGPIPE), "the signal taken off, and this process alive");
	}
	close(wr);
	unlink(path);
	rmdir(dir);
}

static void batches(void)
{
	side_lights_batch b = { 0 };
	unsigned t = 1000;

	CHECK(!side_lights_batch_done(&b, false, t), "nothing arrived: no done");
	CHECK(!side_lights_batch_done(&b, false, t + 60000), "not even later");
	CHECK(!side_lights_batch_done(&b, true, t), "a file arriving: not yet");
	CHECK(!side_lights_batch_done(&b, false, t + 500), "half a second after: not yet");
	CHECK(!side_lights_batch_done(&b, true, t + 900), "the next file of the batch");
	CHECK(!side_lights_batch_done(&b, false, t + 900 + SIDE_LIGHTS_BATCH_MS - 1), "still under the wait");
	CHECK(side_lights_batch_done(&b, false, t + 900 + SIDE_LIGHTS_BATCH_MS), "the wait after the last file: done");
	CHECK(!side_lights_batch_done(&b, false, t + 9000), "once");
	CHECK(!side_lights_batch_done(&b, true, 0xFFFFFF00u), "a batch across the clock's wrap");
	CHECK(side_lights_batch_done(&b, false, 0xFFFFFF00u + SIDE_LIGHTS_BATCH_MS), "done after the wrap too");
}

/* Files moving on File Transfer's page: a line at most every
 * SIDE_LIGHTS_MOVE_MS while bytes move, the speed over that time, and
 * "move 0 0" once SIDE_LIGHTS_MOVE_IDLE_MS after the last of them */
static void moves(void)
{
	side_lights_move m = { 0 };
	char l[64] = "";
	unsigned t;

	side_lights_move_line(l, sizeof l, 18000000, 0);
	CHECK(!strcmp(l, "move 18000000 0"), "the line, as the gauge reads it: \"%s\"", l);
	side_lights_move_line(l, sizeof l, 0, 600000);
	CHECK(!strcmp(l, "move 0 600000"), "files going out: \"%s\"", l);

	CHECK(!side_lights_move_step(&m, 0, 0, 1000, l, sizeof l), "nothing moves: a line");
	CHECK(!side_lights_move_step(&m, 0, 0, 1600, l, sizeof l), "nothing moves, later: a line");
	CHECK(!side_lights_move_step(&m, 0, 0, 61000, l, sizeof l), "nothing moves, a minute on: a line");
	/* A file arrives at 600 KB/s, a frame every 50 ms */
	CHECK(!side_lights_move_step(&m, 30000, 0, 62000, l, sizeof l), "the first bytes: a line at once");
	for (t = 62050; t < 62500; t += 50)
		CHECK(!side_lights_move_step(&m, 30000, 0, t, l, sizeof l), "a line before the window at %u", t);
	CHECK(side_lights_move_step(&m, 30000, 0, 62500, l, sizeof l) && !strcmp(l, "move 660000 0"),
	      "the window: \"%s\"", l);
	for (t = 62550; t < 63000; t += 50)
		CHECK(!side_lights_move_step(&m, 30000, 0, t, l, sizeof l), "two lines in a window at %u", t);
	CHECK(side_lights_move_step(&m, 30000, 0, 63000, l, sizeof l) && !strcmp(l, "move 600000 0"),
	      "the next window: \"%s\"", l);
	/* A pause of 700 ms between two files: the wave goes on */
	for (t = 63050; t <= 63700; t += 50)
		CHECK(!side_lights_move_step(&m, 0, 0, t, l, sizeof l), "a pause said \"%s\" at %u", l, t);
	CHECK(side_lights_move_step(&m, 0, 2100000, 64000, l, sizeof l) && !strcmp(l, "move 0 4200000"),
	      "a download after the pause: \"%s\"", l);
	/* The last bytes at 64000: "move 0 0" a second on, once */
	for (t = 64050; t < 65000; t += 50)
		CHECK(!side_lights_move_step(&m, 0, 0, t, l, sizeof l), "stopped early at %u: \"%s\"", t, l);
	CHECK(side_lights_move_step(&m, 0, 0, 65000, l, sizeof l) && !strcmp(l, "move 0 0"), "the stop: \"%s\"", l);
	CHECK(!side_lights_move_step(&m, 0, 0, 65500, l, sizeof l) && !side_lights_move_step(&m, 0, 0, 70000, l, sizeof l),
	      "move 0 0 twice");
	CHECK(!side_lights_move_end(&m, l, sizeof l), "an end with nothing moving said \"%s\"", l);
	/* The screen closes while a file arrives: "move 0 0" at once */
	side_lights_move_step(&m, 50000, 0, 71000, l, sizeof l);
	side_lights_move_step(&m, 50000, 0, 71500, l, sizeof l);
	CHECK(side_lights_move_end(&m, l, sizeof l) && !strcmp(l, "move 0 0"), "the end while moving: \"%s\"", l);
	CHECK(!side_lights_move_end(&m, l, sizeof l), "the end said twice");
	/* From the server's counts: a page and its covers are not a transfer;
	 * an upload's last bytes, in the poll that ends it, are */
	memset(&m, 0, sizeof m);
	for (t = 80000; t <= 82000; t += 50)
		CHECK(!side_lights_move_files(&m, 0, 0, 2000, 400000, t, l, sizeof l), "the page lit the lights: \"%s\"", l);
	side_lights_move_files(&m, 1, 0, 100000, 9000, 82050, l, sizeof l);
	CHECK(!side_lights_move_files(&m, 0, 0, 100000, 9000, 82100, l, sizeof l), "a line before the window");
	CHECK(side_lights_move_files(&m, 0, 0, 0, 0, 82550, l, sizeof l) && !strcmp(l, "move 400000 0"),
	      "the upload's last bytes counted, the page's not: \"%s\"", l);
	CHECK(side_lights_move_files(&m, 0, 2, 0, 300000, 83050, l, sizeof l) && !strcmp(l, "move 0 600000"),
	      "a download's bytes out: \"%s\"", l);
	/* Across the clock's wrap */
	memset(&m, 0, sizeof m);
	side_lights_move_step(&m, 0, 0, 0xFFFFFE00u, l, sizeof l);
	side_lights_move_step(&m, 100000, 0, 0xFFFFFF00u, l, sizeof l);
	CHECK(side_lights_move_step(&m, 100000, 0, 0xFFFFFF00u + SIDE_LIGHTS_MOVE_MS, l, sizeof l) &&
	      !strcmp(l, "move 400000 0"), "across the wrap: \"%s\"", l);
}

/* MENU > LED Lights: the row under the cursor on the lights, said again
 * every SIDE_LIGHTS_PREVIEW_MS, another row at once, "preview off" as the
 * page closes */
static void previews(void)
{
	side_lights_preview p = { 0 };
	char l[48] = "";

	CHECK(side_lights_preview_step(&p, LP_BAR, 1000, l, sizeof l) && !strcmp(l, "preview bar"),
	      "the first row: \"%s\"", l);
	CHECK(!side_lights_preview_step(&p, LP_BAR, 1500, l, sizeof l), "said again too soon");
	CHECK(side_lights_preview_step(&p, LP_BAR, 1000 + SIDE_LIGHTS_PREVIEW_MS, l, sizeof l) && !strcmp(l, "preview bar"),
	      "said again a second on: \"%s\"", l);
	CHECK(side_lights_preview_step(&p, LP_LOW, 2050, l, sizeof l) && !strcmp(l, "preview low"), "the next row: \"%s\"", l);
	CHECK(side_lights_preview_step(&p, LP_LEVEL, 2060, l, sizeof l) && !strcmp(l, "preview level"), "\"%s\"", l);
	CHECK(side_lights_preview_step(&p, LP_DONE, 2070, l, sizeof l) && !strcmp(l, "preview done"), "\"%s\"", l);
	CHECK(side_lights_preview_step(&p, LP_CHEER, 2080, l, sizeof l) && !strcmp(l, "preview cheer"), "\"%s\"", l);
	CHECK(side_lights_preview_step(&p, LP_BATTERY, 2090, l, sizeof l) && !strcmp(l, "preview battery"), "\"%s\"", l);
	CHECK(side_lights_preview_end(&p, l, sizeof l) && !strcmp(l, "preview off"), "the page closing: \"%s\"", l);
	CHECK(!side_lights_preview_end(&p, l, sizeof l), "preview off twice");
	/* Not a part: nothing, or the preview off */
	CHECK(!side_lights_preview_step(&p, LP_COUNT, 3000, l, sizeof l), "no part, no preview: a line");
	side_lights_preview_step(&p, LP_BAR, 3100, l, sizeof l);
	CHECK(side_lights_preview_step(&p, (side_light_part)-1, 3200, l, sizeof l) && !strcmp(l, "preview off"),
	      "no part while one showed: \"%s\"", l);
	/* Across the clock's wrap */
	memset(&p, 0, sizeof p);
	side_lights_preview_step(&p, LP_CHEER, 0xFFFFFF00u, l, sizeof l);
	CHECK(!side_lights_preview_step(&p, LP_CHEER, 0xFFFFFF00u + 500, l, sizeof l) &&
	      side_lights_preview_step(&p, LP_CHEER, 0xFFFFFF00u + SIDE_LIGHTS_PREVIEW_MS, l, sizeof l),
	      "a second across the wrap");
}

/* One light, two colours (side_one): the Color bit and its word, as
 * plastron's gauge reads it, and the two colours read from a stand-in of
 * each board's tree under /sys/class/leds, as the kernel shows it */
static void one_light(void)
{
	char l[SIDE_LIGHTS_LINE_MAX], root[] = "/tmp/sidelights-one.XXXXXX", sh[512];
	struct lights_cfg c;
	side_lights on;
	side_one o;

	on = side_one_put(LIGHTS_DEFAULT, SL_ONE_HIGH);
	CHECK(side_one_of(on) == SL_ONE_HIGH && side_one_of(LIGHTS_DEFAULT) == SL_ONE_LOW &&
	      side_one_put(on, SL_ONE_LOW) == LIGHTS_DEFAULT,
	      "the bit: on, and off again");
	CHECK(side_lights_parts(on) == LIGHTS_DEFAULT && side_rest_of(on).effect == SL_REST_OFF &&
	      side_one_put(side_rest_put(LIGHTS_DEFAULT, (side_rest){ SL_REST_BREATHE, 4, SL_GLOW_HIGH, 3 }), SL_ONE_HIGH) ==
	      side_rest_put(on, (side_rest){ SL_REST_BREATHE, 4, SL_GLOW_HIGH, 3 }),
	      "it changes no part and no rest setting, nor they it");
	side_lights_line(on, l, sizeof l);
	CHECK(!strcmp(l, "auto level done cheer -battery one=red"), "Red: the line says one=red: \"%s\"", l);
	lights_parse(&c, l);
	CHECK(c.one_red && c.bar && c.low && c.level && c.done && c.cheer && !c.battery,
	      "and the gauge reads it so, every part as it was");
	CHECK(side_lights_parse(l) == on, "read back the same");
	side_lights_line(LIGHTS_DEFAULT, l, sizeof l);
	lights_parse(&c, l);
	CHECK(!strstr(l, "one=") && !c.one_red, "Green, as it ships: no word, the line it always was: \"%s\"", l);
	CHECK(side_one_of(side_lights_parse("auto one=green")) == SL_ONE_LOW &&
	      side_one_of(side_lights_parse("auto one=")) == SL_ONE_LOW &&
	      side_one_of(side_lights_parse("off -done one=red")) == SL_ONE_HIGH &&
	      side_lights_parts(side_lights_parse("off -done one=red")) == side_lights_parts(side_lights_parse("off -done")),
	      "another word: green; the word changes no part");
	side_lights_line(side_lights_flip(on, LP_CHEER), l, sizeof l);
	CHECK(side_one_of(side_lights_parse(l)) == SL_ONE_HIGH && !side_lights_has(side_lights_parse(l), LP_CHEER),
	      "a part turned off keeps Red: \"%s\"", l);

	/* Off, where the light can go dark */
	on = side_one_put(on, SL_ONE_DARK);
	side_lights_line(on, l, sizeof l);
	CHECK(!strcmp(l, "auto level done cheer -battery one=off"), "Off: the line says one=off: \"%s\"", l);
	lights_parse(&c, l);
	CHECK(c.one_off && !c.one_red && c.bar && c.low && c.done && c.cheer, "the gauge reads it so, every part as it was");
	CHECK(side_lights_parse(l) == on && side_lights_parts(on) == LIGHTS_DEFAULT, "read back the same");

	/* Each board's tree, as /sys/class/leds/<led>/device/of_node shows it:
	 * the gpio-leds node, each LED a child, a string property a word and a
	 * NUL. The R36S's tree (rk3326-gameconsole-r36s-zyperos.dts): red:status
	 * on led-1, which names red and green, beside led-0, the heartbeat that
	 * names none. A clone's (the clone and Y3506 trees): red:status on led-2,
	 * no colours. The Pixel 2's: battery0 to battery4, no colours. */
	if (!mkdtemp(root)) { CHECK(0, "no folder for the stand-in trees"); return; }
#define SH(...) do { snprintf(sh, sizeof sh, __VA_ARGS__); CHECK(system(sh) == 0, "%s", sh); } while (0)
#define LED(name) "%s/sys/class/leds/" name "/device/of_node"
	SH("mkdir -p " LED("red:status") "/led-0 " LED("red:status") "/led-1 " LED("blue:heartbeat"), root, root, root);
	SH("printf 'red\\0' > " LED("red:status") "/led-1/led-high-color", root);
	SH("printf 'green\\0' > " LED("red:status") "/led-1/led-low-color", root);
	SH("printf 'status\\0' > " LED("red:status") "/led-1/function", root);
	memset(&o, 0, sizeof o);
	CHECK(side_one_read(root, &o) && !strcmp(side_rest_color_id(o.high), "red") &&
	      !strcmp(side_rest_color_id(o.low), "green") && !strcmp(side_rest_color_name(o.low), "Green") &&
	      !strcmp(side_rest_color_name(o.high), "Red"),
	      "the R36S's tree: red high, green low (%d, %d)", o.high, o.low);
	CHECK(!o.low_or, "one colour low: no other");
	SH("printf 'blue\\0' > " LED("red:status") "/led-1/led-low-color", root);
	CHECK(side_one_read(root, &o) && !strcmp(side_rest_color_name(o.low), "Blue") && !o.low_or,
	      "a board whose tree says blue low, as two stock trees do: Blue");
	{
		/* The R36S tree as built (rk3326-gameconsole-r36s-zyperos.dts): the
		 * board's colour low not known, both named */
		SH("printf 'green\\0blue\\0' > " LED("red:status") "/led-1/led-low-color", root);
		CHECK(side_one_read(root, &o) && !strcmp(side_rest_color_id(o.low), "green") &&
		      !strcmp(side_rest_color_id(o.low_or), "blue") &&
		      !strcmp(side_one_name(o, SL_ONE_LOW), "Green or Blue") &&
		      !strcmp(side_one_name(o, SL_ONE_HIGH), "Red"),
		      "the R36S tree with no board's line: Green or Blue, and Red (%d, %d)", o.low, o.low_or);
		SH("printf 'blue\\0green\\0' > " LED("red:status") "/led-1/led-low-color", root);
		CHECK(side_one_read(root, &o) && !strcmp(side_one_name(o, SL_ONE_LOW), "Green or Blue"),
		      "blue or green: the same, Green or Blue");
		SH("printf 'green\\0teal\\0' > " LED("red:status") "/led-1/led-low-color", root);
		CHECK(!side_one_read(root, &o), "two low that are not green and blue: no Color row (no name for them)");
		SH("printf 'green\\0blue\\0white\\0' > " LED("red:status") "/led-1/led-low-color", root);
		CHECK(!side_one_read(root, &o), "three colours low: no Color row");
		SH("printf 'green\\0red\\0' > " LED("red:status") "/led-1/led-low-color", root);
		CHECK(!side_one_read(root, &o), "the high colour among the low ones: no Color row");
		SH("printf 'green\\0green\\0' > " LED("red:status") "/led-1/led-low-color", root);
		CHECK(!side_one_read(root, &o), "one colour twice: no Color row");
		SH("printf 'red\\0blue\\0' > " LED("red:status") "/led-1/led-high-color", root);
		SH("printf 'green\\0' > " LED("red:status") "/led-1/led-low-color", root);
		CHECK(!side_one_read(root, &o), "two colours high: no Color row");
		SH("printf 'red\\0' > " LED("red:status") "/led-1/led-high-color", root);
		CHECK(side_one_read(root, &o) && !strcmp(side_one_name(o, SL_ONE_LOW), "Green"),
		      "a board's overlay, green: Green");
	}
	SH("printf 'amber\\0' > " LED("red:status") "/led-1/led-low-color", root);
	CHECK(!side_one_read(root, &o), "a colour that is no accent's: no Color row");
	SH("printf 'red\\0' > " LED("red:status") "/led-1/led-low-color", root);
	CHECK(!side_one_read(root, &o), "the same colour twice: no Color row");
	SH("rm %s/sys/class/leds/red:status/device/of_node/led-1/led-low-color", root);
	CHECK(!side_one_read(root, &o), "one colour named: no Color row");
	{
		/* What each kind of board offers, in the order Right goes */
		side_one_rest r[SL_ONE_RESTS];

		SH("printf 'blue\\0' > " LED("red:status") "/led-1/led-low-color", root);
		CHECK(side_one_read(root, &o) && !o.dark && side_one_choices(o, r) == 2 && r[0] == SL_ONE_LOW && r[1] == SL_ONE_HIGH,
		      "one line, two colours (the genuine R36S): no Off");
		CHECK(side_one_now(o, side_one_put(LIGHTS_DEFAULT, SL_ONE_DARK)) == SL_ONE_LOW,
		      "a card set to Off elsewhere: Blue there, as the gauge shows it");
		SH(": > " LED("red:status") "/led-1/led-goes-dark", root);
		CHECK(side_one_read(root, &o) && o.dark && side_one_choices(o, r) == 3 && r[2] == SL_ONE_DARK &&
		      side_one_now(o, LIGHTS_DEFAULT) == SL_ONE_LOW && !strcmp(side_one_name(o, r[0]), "Blue") &&
		      !strcmp(side_one_name(o, r[1]), "Red") && !strcmp(side_one_name(o, r[2]), "Off"),
		      "a line each (the R36 Ultra): Blue as it ships, Red, Off");
		{
			side_lights s = side_lights_flip(LIGHTS_DEFAULT, LP_CHEER);
			const side_lights was = s;
			const side_one two = { o.high, o.low, 0, false }, none = { 0, 0, 0, false };

			s = side_one_step(o, s, 1); CHECK(side_one_of(s) == SL_ONE_HIGH, "Right from Blue: Red");
			s = side_one_step(o, s, 1); CHECK(side_one_of(s) == SL_ONE_DARK, "Right again: Off");
			s = side_one_step(o, s, 1); CHECK(s == was, "and round to Blue, no part changed");
			s = side_one_step(o, s, -1); CHECK(side_one_of(s) == SL_ONE_DARK, "Left from Blue: Off");
			CHECK(side_one_of(side_one_step(two, s, 1)) == SL_ONE_HIGH &&
			      side_one_of(side_one_step(two, side_one_step(two, s, 1), 1)) == SL_ONE_LOW,
			      "that card in an R36S: from its colour to Red and back, never Off");
			CHECK(side_one_step(none, s, 1) == s, "a light that names nothing: no change");
		}
		SH("rm " LED("red:status") "/led-1/led-high-color", root);
		CHECK(side_one_read(root, &o) && !o.high && side_one_choices(o, r) == 2 && r[0] == SL_ONE_LOW && r[1] == SL_ONE_DARK &&
		      side_one_now(o, side_one_put(LIGHTS_DEFAULT, SL_ONE_HIGH)) == SL_ONE_LOW,
		      "the blue alone sure (the Y3506): Blue as it ships, Off; Red from another board is Blue");
		SH("rm " LED("red:status") "/led-1/led-low-color", root);
		CHECK(!side_one_read(root, &o), "no colour named: no Color row, dark or not");
		SH("printf 'red\\0' > " LED("red:status") "/led-1/led-high-color", root);
		CHECK(side_one_read(root, &o) && !o.low && side_one_choices(o, r) == 2 && r[0] == SL_ONE_HIGH && r[1] == SL_ONE_DARK &&
		      side_one_now(o, LIGHTS_DEFAULT) == SL_ONE_DARK &&
		      side_one_now(o, side_one_put(LIGHTS_DEFAULT, SL_ONE_HIGH)) == SL_ONE_HIGH,
		      "the red alone (a clone): Off as it ships, and Red");
	}
	SH("rm -r %s/sys && mkdir -p " LED("red:status") "/led-0 " LED("red:status") "/led-2", root, root, root);
	SH("printf 'status\\0' > " LED("red:status") "/led-2/function", root);
	CHECK(!side_one_read(root, &o), "a tree that names no colour: no Color row");
	SH("rm -r %s/sys && mkdir -p " LED("battery0") "/battery0 " LED("battery4") "/battery4", root, root, root);
	CHECK(!side_one_read(root, &o), "the Pixel 2's four lights: no Color row");
	SH("rm -r %s/sys", root);
	CHECK(!side_one_read(root, &o) && !side_one_read("/nonexistent-root", &o), "no lights at all: none");
	SH("rmdir %s", root);
#undef LED
#undef SH
}

int main(void)
{
	setting();
	gauge_reads();
	lines();
	fifo();
	sigpipe();
	batches();
	moves();
	previews();
	rest();
	one_light();
	printf("sidelights-check: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
