/* Work that can wait (src/latework.h): not before the home's first frame,
 * not in the ten seconds after it, not while a game runs nor in the ten
 * seconds after one. The rule alone, against a clock of its own. */
#include "../src/latework.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>

static int fails;

static void ck(int cond, const char *what)
{
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

int main(void)
{
	latework l = { 0 };
	unsigned t = 5000;

	ck(!latework_may(&l, 0) && !latework_may(&l, t) && !latework_may(&l, 4000000000u),
	   "nothing runs before the first frame, however long the start takes");
	latework_game(&l, t);
	ck(!l.drawn && !latework_may(&l, t + 60000), "a game's pass before the first frame starts nothing");

	latework_first_frame(&l, t);
	ck(!latework_may(&l, t) && !latework_may(&l, t + 9999), "nor in the ten seconds after the first frame");
	ck(latework_may(&l, t + 10000) && latework_may(&l, t + 3600000), "it runs from ten seconds after it");
	latework_first_frame(&l, t + 8000);
	ck(latework_may(&l, t + 10000), "a later frame does not begin the ten seconds again");

	/* A game from the home at 60 s, its loop's passes until 90 s */
	ck(latework_may(&l, t + 59999), "it runs until a game starts");
	latework_game(&l, t + 60000);
	ck(!latework_may(&l, t + 60000), "a game's first pass stops it at once");
	latework_game(&l, t + 75000);
	ck(!latework_may(&l, t + 75001) && !latework_may(&l, t + 84999), "nothing runs while the game's passes go on");
	latework_game(&l, t + 90000);
	ck(!latework_may(&l, t + 99999) && latework_may(&l, t + 100000),
	   "and it runs again ten seconds after the game's last pass");

	/* The start being over: once, and then for good */
	{
		latework o = { 0 };

		ck(!latework_start_over(&o, 0) && !latework_start_over(&o, 999999), "the start is not over before the first frame");
		latework_first_frame(&o, 1000);
		ck(!latework_start_over(&o, 10999), "nor in the ten seconds after it");
		ck(latework_start_over(&o, 11000), "it is over ten seconds after the first frame");
		latework_game(&o, 20000);
		ck(!latework_may(&o, 20001) && latework_start_over(&o, 20001), "a game holds work back and does not take the start's end back");
		latework_game(&o, 0xfffffff0u);
		ck(latework_start_over(&o, 5), "nor does the clock's wrap");
	}
	{
		latework g = { 0 };

		latework_first_frame(&g, 1000);
		latework_game(&g, 3000);            /* a game opened three seconds after the home */
		latework_game(&g, 60000);
		ck(!latework_start_over(&g, 69999) && latework_start_over(&g, 70000),
		   "a game opened in the first ten seconds: the start is over ten seconds after the game");
	}

	/* The clock wraps after 49 days: the first frame just before the wrap */
	{
		latework w = { 0 };
		unsigned near = 0xffffff00u;

		latework_first_frame(&w, near);
		ck(!latework_may(&w, near + 9999u) && latework_may(&w, near + 10000u) && latework_may(&w, 20000u),
		   "the clock's wrap changes nothing");
	}

	/* A game is its whole span, not the passes of its loop */
	{
		latework m = { 0 };

		latework_first_frame(&m, 1000);
		ck(latework_may(&m, 20000), "the home has stood: work may run");
		latework_game_open(&m);
		ck(!latework_may(&m, 20000), "a game opened: none, before its first pass");
		latework_game(&m, 21000);
		latework_game(&m, 25000);
		/* The in-game menu over the paused game: no pass for a minute */
		ck(!latework_may(&m, 85000), "the in-game menu open for a minute over a game: none");
		latework_game(&m, 86000);
		latework_game_close(&m, 90000);
		ck(!latework_may(&m, 99999), "nor in the ten seconds after the game is closed");
		ck(latework_may(&m, 100000), "ten seconds after it is closed, work may run");
	}
	{
		latework s = { 0 };

		latework_first_frame(&s, 1000);
		latework_game_open(&s);
		/* A game whose loop makes no pass here at all (run the slow way) */
		ck(!latework_may(&s, 3600000), "a game with no pass of this loop, an hour long: none");
		latework_game_close(&s, 3600000);
		ck(!latework_may(&s, 3609999) && latework_may(&s, 3610000), "and ten seconds after its end");
	}
	{
		latework e = { 0 };

		latework_game_open(&e);
		latework_game_close(&e, 500);
		ck(!latework_may(&e, 999999), "a game opened and closed before the first frame starts nothing");
		latework_first_frame(&e, 1000);
		ck(!latework_may(&e, 10999) && latework_may(&e, 11000), "and the ten seconds are the first frame's");
	}
	{
		latework o = { 0 };

		latework_first_frame(&o, 1000);
		latework_game_open(&o);
		ck(!latework_start_over(&o, 60000), "a game opened in the first ten seconds, its menu up: the start is not over yet");
		latework_game_close(&o, 60000);
		ck(latework_start_over(&o, 70000), "it is over ten seconds after that game");
		latework_game_open(&o);
		ck(latework_start_over(&o, 70001), "and a later game does not take it back");
	}

	/* A check's shorter wait: only shorter, only on purpose, and the rest of
	 * the rule holds */
	{
		latework c = { 0 };

		ck(latework_after_env(NULL) == LATEWORK_AFTER_MS && latework_after_env("") == LATEWORK_AFTER_MS,
		   "nothing said: the launcher's ten seconds");
		ck(latework_after_env("0") == 0 && latework_after_env("250") == 250, "a check's wait in ms");
		ck(latework_after_env("60000") == LATEWORK_AFTER_MS && latework_after_env("99999999999999999999") == LATEWORK_AFTER_MS,
		   "never longer than the launcher's own");
		ck(latework_after_env("-5") == LATEWORK_AFTER_MS && latework_after_env("2s") == LATEWORK_AFTER_MS &&
		   latework_after_env(" 5") == LATEWORK_AFTER_MS, "not a number: the launcher's own");
		ck(!latework_may_after(&c, 999999, 0), "with no wait at all: still none before the first frame");
		latework_first_frame(&c, 1000);
		ck(latework_may_after(&c, 1000, 0) && !latework_may_after(&c, 1249, 250) && latework_may_after(&c, 1250, 250),
		   "after the first frame: the check's wait counts");
		latework_game_open(&c);
		ck(!latework_may_after(&c, 99999, 0), "and a game holds it back as ever");
		latework_game_close(&c, 100000);
		ck(latework_may_after(&c, 100000, 0) && !latework_may(&c, 100000), "the launcher's own question is not changed by it");
		{
			latework o = { 0 };

			latework_first_frame(&o, 1000);
			ck(latework_start_over_after(&o, 1000, 0) && latework_start_over(&o, 1001), "the start's end with a check's wait, and for good");
		}
	}

	/* The home's mark for launch.sh: made at the first frame, nothing where
	 * its folder is not there */
	{
		char dir[] = "/tmp/latework-mark.XXXXXX", mark[64], none[80];

		ck(mkdtemp(dir) != NULL, "a folder for the home's mark");
		snprintf(mark, sizeof mark, "%s/late.home", dir);
		snprintf(none, sizeof none, "%s/no-such-folder/late.home", dir);
		latework_home_mark(mark);
		ck(access(mark, F_OK) == 0, "the home's mark is made");
		latework_home_mark(mark);
		ck(access(mark, F_OK) == 0, "and made again over itself");
		latework_home_mark(none);
		ck(access(none, F_OK) != 0, "nothing where its folder is not there");
		unlink(mark); rmdir(dir);
	}

	/* A job that dies between the launcher's open and its write: a failed
	 * write, and no SIGPIPE that ends the launcher */
	{
		char dir[] = "/tmp/latework-pipe.XXXXXX", fifo[64];
		pid_t pid;
		int st = -1;

		ck(mkdtemp(dir) != NULL, "a folder for the FIFO");
		snprintf(fifo, sizeof fifo, "%s/late", dir);
		ck(mkfifo(fifo, 0600) == 0, "the FIFO made");
		pid = fork();
		if (pid == 0) {
			/* The launcher's half, in a process of its own: the reader opens
			 * and closes, then the write goes to nobody */
			int rd = open(fifo, O_RDONLY | O_NONBLOCK), wr = open(fifo, O_WRONLY | O_NONBLOCK), r;
			struct sigaction ign, old;

			if (rd < 0 || wr < 0) _exit(2);
			close(rd);
			sigemptyset(&ign.sa_mask); ign.sa_flags = 0; ign.sa_handler = SIG_IGN;
			sigaction(SIGPIPE, &ign, &old);
			r = (int)write(wr, "1\n", 2);
			sigaction(SIGPIPE, &old, NULL);
			_exit(r == 2 ? 3 : 0);
		}
		ck(pid > 0 && waitpid(pid, &st, 0) == pid && WIFEXITED(st) && WEXITSTATUS(st) == 0,
		   "a write to a reader that went: an error, and the process lives");
		unlink(fifo); rmdir(dir);
	}

	/* The device's hook: a job that waits on a FIFO takes the launcher's word;
	 * with no FIFO or nobody reading it the launcher does not wait */
	{
		char dir[] = "/tmp/latework-check.XXXXXX", fifo[64], got[64];
		pid_t pid;
		int st = -1;

		ck(mkdtemp(dir) != NULL, "a folder for the hook's FIFO");
		snprintf(fifo, sizeof fifo, "%s/late", dir);
		snprintf(got, sizeof got, "%s/got", dir);
		ck(latework_hook_start(fifo) == 0, "no FIFO: nothing to start, and no wait");
		ck(mkfifo(fifo, 0600) == 0, "the FIFO made");
		ck(latework_hook_start(fifo) == 0, "a FIFO nobody reads: nothing to start, and no wait");
		pid = fork();
		if (pid == 0) {
			/* The card's job, as launch.sh has it: one line read, then its work */
			char line[8] = "";
			int fd = open(fifo, O_RDONLY);

			if (fd < 0 || read(fd, line, sizeof line - 1) != 2 || strcmp(line, "1\n")) _exit(1);
			fd = open(got, O_WRONLY | O_CREAT, 0600);
			_exit(fd < 0);
		}
		{
			int r = 0, i;

			/* The job is in its open by now, or a moment later */
			for (i = 0; i < 200 && (r = latework_hook_start(fifo)) == 0; i++) usleep(5000);
			ck(r == 1, "a job that waits takes the launcher's word");
		}
		ck(pid > 0 && waitpid(pid, &st, 0) == pid && WIFEXITED(st) && WEXITSTATUS(st) == 0 && access(got, F_OK) == 0,
		   "and the job ran, once it had the line");
		ck(latework_hook_start(fifo) == 0, "a second word finds nobody: the job runs once");
		unlink(got); unlink(fifo); rmdir(dir);
	}

	if (fails) { printf("FAIL: %d of work that can wait\n", fails); return 1; }
	printf("ok: work that can wait keeps to its rule\n");
	return 0;
}
