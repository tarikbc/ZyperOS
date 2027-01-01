/* A Java game's save or load that fails, at every place it can (src/procstate.c):
 * CRIU says no, dies, hangs, or is not there, and the records cannot be put
 * back. After each the game that ran runs on, and its records are byte for
 * byte its own. CRIU is a script here, the game a child that answers on a
 * socket; the real two are tried in a machine of their own. Linux alone:
 * /proc names the game's pipes. */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef __linux__
int main(void)
{
	puts("  skipped: a game's process is saved on Linux alone");
	return 0;
}
#else
#include "../src/procstates.h"
#define procstates_here() (true)
#include "../src/procstate.c"

static int  fails;
static char dir[] = "/tmp/procstate-XXXXXX", rms[256], work[256], script[256];
#define CASE_MS 3000
static int game_fd;
static pid_t game;
static bool  let_go_ok = true, taken;

static void ck(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

void diatom_port_log(diatom_log_level lvl, const char *s) { (void)lvl; (void)s; }

static bool c_let_go(int ms, int *pid, char *records, size_t n)
{
	(void)ms;
	*pid = game;
	snprintf(records, n, "%s", rms);
	return let_go_ok;
}
static void c_go_on(void) { }
static void c_take_up(int pid, int to, int from)
{
	(void)pid;
	taken = true;
	close(to);
	close(from);
}

static void put(const char *folder, const char *name, const char *text, mode_t mode)
{
	char p[512];
	FILE *f;

	snprintf(p, sizeof p, "%s/%s", folder, name);
	f = fopen(p, "w");
	fputs(text, f);
	fclose(f);
	chmod(p, mode);
}

static bool is(const char *name, const char *text)
{
	char p[512], got[64] = "";
	FILE *f;

	snprintf(p, sizeof p, "%s/%s", rms, name);
	if (!(f = fopen(p, "r"))) return false;
	got[fread(got, 1, sizeof got - 1, f)] = '\0';
	fclose(f);
	return !strcmp(got, text);
}

/* A fresh answer after the operation proves the game runs again. Sampling
 * its counter 100 ms apart could miss a process still waiting for CPU. */
static bool runs(int64_t until)
{
	struct pollfd p = { .fd = game_fd, .events = POLLIN };
	static unsigned char request;
	unsigned char answer;
	const int64_t left = until - now_ms();

	request++;
	return left > 0 && send(game_fd, &request, 1, MSG_NOSIGNAL) == 1 &&
	       poll(&p, 1, (int)left) == 1 && recv(game_fd, &answer, 1, MSG_DONTWAIT) == 1 &&
	       answer == request && waitpid(game, NULL, WNOHANG) == 0;
}

/* What is in the work folder when a load begins: as ps_take leaves it */
static void state(void)
{
	pf_folder_new(work);
	put(work, LINKS, "pipe:[1]\npipe:[2]\n/log\n", 0644);
	put(work, PF_RECORD_PREFIX "index", "of the state", 0644);
}

static void one(diatom_core *c, bool load, const char *criu, const char *what)
{
	char said[256];
	int64_t until;
	bool did;

	put(dir, "criu", criu, 0755);
	if (load) state();
	taken = false;
	until = now_ms() + CASE_MS;
	did = load ? ps_put(c, work) : ps_take(c, work);
	snprintf(said, sizeof said, "a %s: %s", load ? "load" : "save", what);
	ck(!did && !taken && runs(until) && is("index", "of the card") && is("one", "1") && now_ms() < until, said);
}

int main(void)
{
	diatom_core c;
	char p[512], victim[512];
	int pair[2];
	pid_t half;

	if (!mkdtemp(dir)) return 1;
	snprintf(p, sizeof p, "%s/rms", dir);
	mkdir(p, 0755);
	snprintf(rms, sizeof rms, "%s/rms/A Game", dir);
	mkdir(rms, 0755);
	snprintf(work, sizeof work, "%s/key.work", dir);
	snprintf(script, sizeof script, "%s/criu", dir);
	snprintf(p, sizeof p, "%s/key", dir);
	setenv("DIATOM_STATE_KEY", p, 1);
	setenv("DIATOM_CRIU", script, 1);
	setenv("DIATOM_CRIU_MS", "500", 1);
	snprintf(p, sizeof p, "%s/clock", dir);
	setenv("DIATOM_CLOCK_FILE", p, 1);
	put(rms, "index", "of the card", 0644);
	put(rms, "one", "1", 0644);

	if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, pair) || (game = fork()) < 0) return 1;
	if (!game) {
		unsigned char request;

		close(pair[0]);
		while (read(pair[1], &request, 1) == 1)
			if (write(pair[1], &request, 1) != 1) _exit(1);
		_exit(0);
	}
	close(pair[1]);
	game_fd = pair[0];

	memset(&c, 0, sizeof c);
	c.proc_let_go = c_let_go;
	c.proc_go_on = c_go_on;
	c.proc_take_up = c_take_up;

	/* $3 is the game's number: CRIU leaves it stopped */
	one(&c, false, "#!/bin/sh\nexit 1\n", "CRIU says no");
	one(&c, false, "#!/bin/sh\nkill -STOP $3\nexit 1\n", "CRIU says no with the game stopped");
	one(&c, false, "#!/bin/sh\nkill -STOP $3\nkill -KILL $$\n", "CRIU dies with the game stopped");
	one(&c, false, "#!/bin/sh\nkill -STOP $3\nexec sleep 30\n", "CRIU hangs with the game stopped");
	ck(access(work, F_OK) != 0, "and no half of a save is left");
	unlink(script);
	ck(!ps_take(&c, work) && runs(now_ms() + CASE_MS), "a save: there is no CRIU");
	let_go_ok = false;
	one(&c, false, "#!/bin/sh\nexit 0\n", "the game does not let go");
	one(&c, true, "#!/bin/sh\nexit 0\n", "the game does not let go");
	let_go_ok = true;

	one(&c, true, "#!/bin/sh\nexit 1\n", "CRIU says no");
	one(&c, true, "#!/bin/sh\nkill -KILL $$\n", "CRIU dies");
	one(&c, true, "#!/bin/sh\nexec sleep 30\n", "CRIU hangs");
	one(&c, true, "#!/bin/sh\nexit 0\n", "CRIU names no process");

	/* One half made: this process's child, as CRIU makes it */
	if (!(half = fork())) for (;;) pause();
	snprintf(victim, sizeof victim, "#!/bin/sh\necho %d > '%s/pid'\nexec sleep 30\n", (int)half, work);
	one(&c, true, victim, "CRIU hangs with a process half made");
	ck(waitpid(half, NULL, WNOHANG) < 0, "and that process is gone");
	snprintf(victim, sizeof victim, "#!/bin/sh\necho %d > '%s/pid'\nexit 1\n", (int)getppid(), work);
	one(&c, true, victim, "a number that is no child's");
	ck(kill(getppid(), 0) == 0, "and nothing else is ended");

	/* The process is made, and its records cannot be put back: no key, so no
	 * place for the note */
	if (!(half = fork())) for (;;) pause();
	snprintf(victim, sizeof victim, "#!/bin/sh\necho %d > '%s/pid'\nexit 0\n", (int)half, work);
	unsetenv("DIATOM_STATE_KEY");
	one(&c, true, victim, "the records cannot be put back");
	ck(waitpid(half, NULL, WNOHANG) < 0, "and the new process is gone");

	/* And one that goes well, so the ones above failed for their reason */
	snprintf(p, sizeof p, "%s/key", dir);
	setenv("DIATOM_STATE_KEY", p, 1);
	if (!(half = fork())) for (;;) pause();
	snprintf(victim, sizeof victim, "#!/bin/sh\necho %d > '%s/pid'\nexit 0\n", (int)half, work);
	put(dir, "criu", victim, 0755);
	state();
	ck(ps_put(&c, work) && taken && is("index", "of the state") && !is("one", "1"),
	   "a load that goes well has the state's records and no other");

	kill(half, SIGKILL);
	kill(game, SIGKILL);
	close(game_fd);
	while (wait(NULL) > 0) ;
	snprintf(p, sizeof p, "rm -r '%s'", dir);
	if (system(p)) fails++;
	return fails != 0;
}
#endif
