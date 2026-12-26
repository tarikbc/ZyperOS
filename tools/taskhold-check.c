/* SPDX-License-Identifier: GPL-3.0-only */
/* Do long tasks hold Auto Off, and only while they work?
 *
 *     make check-taskhold
 *
 * src/taskhold.h's half: what a loop says (task_note) and how long it
 * holds, and which job holds (task_holding) from what the asked ones say.
 * Gathering what they say is long_task_busy in src/zyperdraw.c, and
 * `grep -n long_task_busy src/` lists where the rule is read. What is held HERE is the thing that cannot be
 * allowed to go wrong, which is a hold that never lets go: a loop that ends
 * by any road out must stop holding by itself, because a handheld kept on
 * until the battery is flat is worse than the powered-off one this prevents.
 *
 * It also runs the real clock (src/idle.c) with the hold wired as idle_due
 * wires it, so "Auto Off does not fire during a task and comes back fresh
 * after it" is held end to end, not only in pieces.
 *
 * No SDL, no device. Time is a number this file chooses.
 */
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../src/card2.h"
#include "../src/idle.h"
#include "../src/taskhold.h"

static int failures;

#define CHECK(cond, ...)                                                      \
	do {                                                                      \
		if (!(cond)) {                                                        \
			printf("  FAIL: ");                                               \
			printf(__VA_ARGS__);                                              \
			printf("\n        at %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
			failures++;                                                       \
		}                                                                     \
	} while (0)

/* A screen's loop run forward at 8 ms a pass, as the launcher's are. While
 * `working_ms` of it a task says it works; true if Auto Off fired, and when. */
static bool run(idle_clock *c, unsigned from, unsigned ms, unsigned working_ms,
                task_id task, unsigned *at)
{
	unsigned t = from, elapsed;

	for (elapsed = 0; elapsed < ms; elapsed += 8, t += 8) {
		if (elapsed < working_ms) task_note(task, t);
		if (idle_check(c, t, false, task_noted(t, NULL))) {
			if (at) *at = t;
			return true;
		}
	}
	return false;
}

/* The same loop with an asked job instead of a note: `job` says it works
 * while `working_ms` of it, as long_task_busy gathers it, and the hold is
 * whatever task_holding answers. */
static bool run_asked(idle_clock *c, unsigned from, unsigned ms, unsigned working_ms,
                      task_asked job, unsigned *at)
{
	const task_asked none = { .in_game = job.in_game };
	unsigned t = from, elapsed;

	for (elapsed = 0; elapsed < ms; elapsed += 8, t += 8) {
		const task_asked *now = elapsed < working_ms ? &job : &none;

		if (idle_check(c, t, false, task_holding(now, t) != NULL)) {
			if (at) *at = t;
			return true;
		}
	}
	return false;
}

/* The shelf's loop with the second card: each pass says TASK_CARD2 while
 * cardslot works on `st` and is there to finish it (card2_working, a real
 * look at its FIFO each pass), as card2_shelf_step does. */
static bool run_card2(idle_clock *c, unsigned from, unsigned ms, const card2_state *st, unsigned *at)
{
	unsigned t = from, elapsed;

	for (elapsed = 0; elapsed < ms; elapsed += 8, t += 8) {
		if (card2_working(st)) task_note(TASK_CARD2, t);
		if (idle_check(c, t, false, task_holding(NULL, t) != NULL)) {
			if (at) *at = t;
			return true;
		}
	}
	return false;
}

int main(void)
{
	idle_clock c;
	unsigned t0 = 1000, at = 0;
	task_id which = TASK_COUNT;

	printf("taskhold: long tasks and Auto Off\n");

	/* Nothing noted: nothing held */
	task_reset();
	CHECK(!task_noted(5000, &which), "nothing is held before anything is said");

	/* A note holds, for a while, and lets go */
	task_note(TASK_STORAGE, 10000);
	CHECK(task_noted(10000, &which) && which == TASK_STORAGE, "a note holds at once");
	CHECK(task_noted(10000 + TASK_HOLD_MS, NULL), "and for its whole time");
	CHECK(!task_noted(10000 + TASK_HOLD_MS + 1, NULL), "then lets go by itself");

	/* A loop that stops saying it stops holding, whatever way it left */
	task_reset();
	task_note(TASK_TRANSFER, 20000);
	CHECK(!task_noted(20000 + 60000, NULL), "a loop that ended holds nothing a minute on");

	/* Two tasks: the one said last is named */
	task_reset();
	task_note(TASK_COVERS, 30000);
	task_note(TASK_STORAGE, 30500);
	CHECK(task_noted(30600, &which) && which == TASK_STORAGE, "the latest is named");
	CHECK(task_noted(30000 + TASK_HOLD_MS, NULL), "one of them still holds after the first lets go");
	CHECK(!task_noted(30500 + TASK_HOLD_MS + 1, NULL), "and none after the last does");

	/* The clock wrapping, and a note a tick ahead of the reader */
	task_reset();
	task_note(TASK_COVERS, 0xfffffff0u);
	CHECK(task_noted(0x10u, NULL), "a note holds across the wrap");
	CHECK(!task_noted(0x10u + TASK_HOLD_MS + 1, NULL), "and lets go after it");
	task_reset();
	task_note(TASK_COVERS, 5010);
	CHECK(task_noted(5000, NULL), "a note a tick ahead of the reader is now, not ancient");

	/* The names are for the log */
	CHECK(task_name(TASK_TRANSFER)[0] && task_name(TASK_COVERS)[0] && task_name(TASK_STORAGE)[0] &&
	      task_name(TASK_SSH)[0] && task_name(TASK_CARD2)[0],
	      "every task has a name");
	CHECK(task_name(TASK_COUNT)[0] == '?', "a task that is not one is a question mark");

	/* End to end: the real clock, 30 s of Auto Off, a task working for 40 s.
	 * Without the hold it would have fired at 30 s; with it, never while the
	 * task works, and a whole fresh 30 s once it stops. */
	task_reset();
	c = (idle_clock){ .seconds = 30 };
	CHECK(!run(&c, t0, 40000, 40000, TASK_STORAGE, &at),
	      "Auto Off does not fire while the task works, 40 s into a 30 s setting");
	CHECK(!run(&c, t0 + 40000, 29000, 0, TASK_STORAGE, &at),
	      "and not for 29 s after it, because the countdown started fresh");
	task_reset();
	c = (idle_clock){ .seconds = 30 };
	CHECK(!run(&c, t0, 40000, 40000, TASK_STORAGE, &at), "again, a task for 40 s");
	CHECK(run(&c, t0 + 40000, 35000, 0, TASK_STORAGE, &at),
	      "Auto Off comes back when the task ends");
	CHECK(at - (t0 + 40000) > 30000u - 3000u, "a whole countdown after it (fired %u ms on)",
	      at - (t0 + 40000));

	/* Which job holds: every asked one, by its name; nothing asked and
	 * nothing noted, none */
	{
		static const struct { task_asked a; const char *name; } JOB[] = {
			{ { .update = true },       "System Update" },
			{ { .scraper = true },      "Scraper" },
			{ { .achievements = true }, "Achievements download" },
			{ { .cheats = true },       "Cheats download" },
			{ { .portmaster = true },   "PortMaster install" },
			{ { .library = true },      "Library update" },
			{ { .board_test = true },   "Board test" },
		};
		const task_asked none = { 0 };
		const char *got;
		unsigned k;

		task_reset();
		CHECK(task_holding(&none, 5000) == NULL, "nothing asked, nothing noted: nothing holds");
		CHECK(task_holding(NULL, 5000) == NULL, "and with nothing to ask either");
		for (k = 0; k < sizeof JOB / sizeof JOB[0]; k++) {
			got = task_holding(&JOB[k].a, 5000);
			CHECK(got && !strcmp(got, JOB[k].name), "%s holds, by its name (got %s)",
			      JOB[k].name, got ? got : "nothing");
		}
		/* A note holds with nothing asked, and is named; an asked job
		 * holding too is named first */
		task_note(TASK_CARD2, 5000);
		got = task_holding(&none, 5100);
		CHECK(got && !strcmp(got, task_name(TASK_CARD2)), "a note holds, by its task's name");
		got = task_holding(&JOB[5].a, 5100);
		CHECK(got && !strcmp(got, "Library update"), "an asked job is named before a note");
		CHECK(task_holding(&none, 5000 + TASK_HOLD_MS + 1) == NULL, "and the note lets go by itself");
	}

	/* A game running: the Downloads lanes wait in it (src/dlq.h), so they
	 * hold nothing there, and Auto Off counts as in any game. What goes on
	 * in a game still holds: the update program, PortMaster's installer,
	 * the library read's thread */
	{
		const task_asked lanes = { .scraper = true, .achievements = true, .cheats = true, .in_game = true };
		const task_asked update = { .update = true, .in_game = true };
		const task_asked pm = { .portmaster = true, .in_game = true };
		const task_asked lib = { .library = true, .in_game = true };

		task_reset();
		CHECK(task_holding(&lanes, 5000) == NULL, "the Downloads lanes hold nothing in a game");
		CHECK(task_holding(&update, 5000) != NULL, "System Update holds in a game");
		CHECK(task_holding(&pm, 5000) != NULL, "PortMaster's install holds in a game");
		CHECK(task_holding(&lib, 5000) != NULL, "the library read holds in a game");
	}

	/* End to end with an asked job, as long_task_busy wires it: the library
	 * read for 40 s, then nothing. No power-off while it works, a whole
	 * fresh 30 s after it, and then Auto Off */
	task_reset();
	c = (idle_clock){ .seconds = 30 };
	CHECK(!run_asked(&c, t0, 40000, 40000, (task_asked){ .library = true }, &at),
	      "Auto Off does not fire while the library is read, 40 s into a 30 s setting");
	CHECK(!run_asked(&c, t0 + 40000, 29000, 0, (task_asked){ .library = true }, &at),
	      "and not for 29 s after it: the countdown started fresh");
	CHECK(run_asked(&c, t0 + 69000, 6000, 0, (task_asked){ .library = true }, &at),
	      "then it fires");
	CHECK(at - (t0 + 40000) > 29900u && at - (t0 + 40000) < 31000u,
	      "a whole countdown after the job (fired %u ms on)", at - (t0 + 40000));

	/* An hour of a second card's repair, said by the shelf's loop: held the
	 * whole hour, and a whole countdown after it */
	task_reset();
	c = (idle_clock){ .seconds = 30 };
	CHECK(!run(&c, t0, 3600000, 3600000, TASK_CARD2, &at), "an hour's repair never powers it off");
	CHECK(run(&c, t0 + 3600000, 40000, 0, TASK_CARD2, &at), "Auto Off comes back after it");
	CHECK(at - (t0 + 3600000) > 30000u && at - (t0 + 3600000) < 30000u + TASK_HOLD_MS + 1000u,
	      "a whole countdown after it, the note's last 2 s with it (fired %u ms on)",
	      at - (t0 + 3600000));

	/* cardslot dies in the middle of a check. Its state file still says
	 * "checking" and will never say anything else; the hold must end with
	 * cardslot, at once, and Auto Off count from then. A stand-in cardslot
	 * holds a FIFO open to read, as cardslot does, and is killed. */
	{
		char dir[512], fifo[600];
		card2_state st = { .state = CARD2_CHECKING };
		unsigned died;
		pid_t pid;
		int k;

		snprintf(dir, sizeof dir, "%s/taskhold-XXXXXX", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
		if (!mkdtemp(dir)) { perror("mkdtemp"); return 2; }
		snprintf(fifo, sizeof fifo, "%s/ctl", dir);
		if (mkfifo(fifo, 0600) != 0) { perror("mkfifo"); return 2; }
		setenv("ZYPEROS_CARDSLOT_CTL", fifo, 1);
		CHECK(!card2_alive() && !card2_working(&st),
		      "no cardslot: a state file that says checking holds nothing");
		fflush(stdout);
		pid = fork();
		if (pid < 0) { perror("fork"); return 2; }
		if (pid == 0) {
			if (open(fifo, O_RDONLY | O_NONBLOCK) < 0) _exit(1);
			for (;;) pause();
		}
		/* the stand-in's open, a real moment away */
		for (k = 0; k < 500 && !card2_alive(); k++) usleep(10000);
		CHECK(card2_working(&st), "cardslot there and checking: it holds");
		st.state = CARD2_MOUNTED;
		CHECK(!card2_working(&st), "cardslot there, the card mounted: nothing to finish");
		st.state = CARD2_CHECKING;

		task_reset();
		c = (idle_clock){ .seconds = 30 };
		CHECK(!run_card2(&c, t0, 40000, &st, &at), "no power-off while cardslot checks, 40 s into 30 s");
		kill(pid, SIGKILL);
		waitpid(pid, NULL, 0);
		died = t0 + 40000;
		CHECK(!card2_alive(), "cardslot killed: nothing reads its FIFO");
		CHECK(run_card2(&c, died, 40000, &st, &at),
		      "cardslot dead, its state still checking: Auto Off fires");
		CHECK(at - died > 30000u && at - died < 30000u + TASK_HOLD_MS + 1000u,
		      "a whole countdown from cardslot's end, the last note's 2 s with it (fired %u ms on)",
		      at - died);
		unlink(fifo);
		rmdir(dir);
		unsetenv("ZYPEROS_CARDSLOT_CTL");
	}

	/* A download left behind a game: in the game the lanes hold nothing, so
	 * a game left alone powers off at its time, not when the battery is flat */
	task_reset();
	c = (idle_clock){ .seconds = 30 };
	CHECK(run_asked(&c, t0, 40000, 40000, (task_asked){ .scraper = true, .in_game = true }, &at),
	      "a game with a download waiting behind it still powers off");
	CHECK(at - t0 > 29000u && at - t0 < 32000u, "at its 30 s (fired %u ms in)", at - t0);

	/* Control: no task, the clock fires at its time */
	task_reset();
	c = (idle_clock){ .seconds = 30 };
	CHECK(run(&c, t0, 40000, 0, TASK_STORAGE, &at), "with no task Auto Off fires");
	CHECK(at - t0 > 29000u && at - t0 < 32000u, "at 30 s (fired %u ms in)", at - t0);

	if (failures) {
		printf("taskhold: %d failure(s)\n", failures);
		return 1;
	}
	printf("taskhold: ok\n");
	return 0;
}
