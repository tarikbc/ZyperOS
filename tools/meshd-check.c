/* SPDX-License-Identifier: GPL-3.0-only */
/* Private Network's engine (src/meshd.h) on this computer, with
 * tools/mesh-fake.py standing in for the network's program:
 *
 *   - a card never signed in: no process, no folder;
 *   - a token: started, joining, up; the token on no command line and in
 *     nothing it prints; refused: said, and nothing left on the card;
 *   - a game while it joins: its process stopped at every pass, and it goes
 *     on to up after the game;
 *   - 4% off the charger, Getting hot and no network stop it, and it goes
 *     on; a Wi-Fi with its own addresses ends it (stopped, it would keep
 *     its route), and it starts again on another;
 *   - another Wi-Fi: told once;
 *   - it ends by itself: Could not connect, and it is started again at the
 *     next game's end, network or press, never pass after pass;
 *   - turned off and on; signed out while it runs, while it is stopped,
 *     while it is off, and while it answers nothing: gone, its folder too;
 *   - taken off the network elsewhere: signed out here, and why;
 *   - the word that names the network: the same after a lost Wi-Fi, off and
 *     on and a restart; another after each sign-in, off the card from its
 *     first moment; none while nothing is carried;
 *   - the launcher ends: so does it; one an older launcher left is ended;
 *   - a sign-out cut at any step, by a crash or with the power, is signed out
 *     at the next start, with nothing on the card; a sign-in cut before it
 *     was one leaves nothing either;
 *   - no pass waits for a program that does not answer;
 *   - what a log pack masks: every name and address of the network.
 *
 *   build-native/meshd-check tools/mesh-fake.py */
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "../src/db.h"
#include "../src/meshd.h"
#include "../src/spawn.h"

const char *P_CARD, *P_SHARED, *P_USERDATA;
extern char **environ;
static unsigned skip;
static int fails;
/* Of the passes since both were cleared: the processor time of the longest,
 * and the first call that could wait (tools/meshd-waits.h) */
static unsigned worst;
static const char *waited;
static bool passing;

#define OK(c, ...) do { if (!(c)) { fails++; printf("  FAIL %s:%d: ", __func__, __LINE__); printf(__VA_ARGS__); putchar('\n'); } } while (0)

unsigned plat_now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (unsigned)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u) + skip;
}

/* As src/platform.c's */
long plat_spawn_detached_pid(char *const argv[], const char *const envkv[], const char *workdir)
{
	(void)envkv;
	return spawn_detached(argv, environ, workdir);
}

#define IP(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))

static mesh_facts facts;
static char dir[256], state_dir[512], log_path[512];

static void good(void)
{
	facts = (mesh_facts){ .network = true, .battery = 80, .lan_ip = IP(192, 168, 1, 42) };
}

void wait_call(const char *what)
{
	if (passing && !waited) waited = what;
}

bool wait_none(int fd, const char *what)
{
	struct stat st;

	if (!passing || (!fstat(fd, &st) && S_ISREG(st.st_mode)) || fcntl(fd, F_GETFL) & O_NONBLOCK) return true;
	wait_call(what);
	return false;
}

/* This thread's own, which stands still while another program has its place */
static unsigned busy_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
	return (unsigned)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
}

static void no_wait(void)
{
	OK(!waited, "a pass waits: %s", waited);
	OK(worst < 50, "a pass took %u ms of the processor", worst);
}

static void pass(void)
{
	unsigned t = busy_ms(), took;

	passing = true;
	meshd_tick(&facts, plat_now_ms());
	passing = false;
	took = busy_ms() - t;
	if (took > worst) worst = took;
}

static char state_of(long pid)
{
	char cmd[64], out[16] = "?";
	FILE *f;

	if (pid <= 0 || kill((pid_t)pid, 0)) return '?';
	snprintf(cmd, sizeof cmd, "ps -o stat= -p %ld", pid);
	if (!(f = popen(cmd, "r"))) return '?';
	if (!fgets(out, sizeof out, f)) out[0] = '?';
	pclose(f);
	return out[0];
}

/* The system stops a program when that next has the processor, which on a
 * busy computer is after kill() is back: looked at until then */
static bool stopped(long pid)
{
	for (int i = 0; i < 200 && state_of(pid) != 'T'; i++) usleep(10000);
	return state_of(pid) == 'T';
}

/* Never to 0, which is this check and everything that runs beside it */
static void signal_it(long pid, int sig)
{
	OK(pid > 1, "no process to signal");
	if (pid > 1) kill((pid_t)pid, sig);
}

static mesh_status now_status(void)
{
	mesh_status s;

	meshd_status(&s);
	return s;
}

#define UNTIL(c) do { for (int i_ = 0; i_ < 500 && !(c); i_++) { usleep(10000); pass(); } OK(c, "never: %s", #c); } while (0)
#define PASSES(n) do { for (int i_ = 0; i_ < (n); i_++) { usleep(5000); pass(); } } while (0)

static void put(const char *name, const char *text);

static bool on_card(void) { return access(state_dir, F_OK) == 0; }

/* How many lines of the stand-in's log begin so */
static int logged(const char *what)
{
	char line[1024];
	int n = 0;
	FILE *f = fopen(log_path, "r");

	while (f && fgets(line, sizeof line, f)) n += !strncmp(line, what, strlen(what));
	if (f) fclose(f);
	return n;
}

static char *token(char c)
{
	static char t[MESH_TOKEN_LEN + 1];

	memset(t, c, MESH_TOKEN_LEN);
	return t;
}

static void join(char c)
{
	good();
	meshd_sign_in(NULL, token(c));
	UNTIL(now_status().state == MS_UP && meshd_run() == MR_RUN);
}

static void leave(void)
{
	meshd_sign_out();
	OK(!meshd_signed_in() && meshd_run() == MR_SIGNED_OUT && !now_status().ndev, "signed out at once");
	UNTIL(!meshd_pid());
	OK(!on_card(), "its folder is left");
}

static void never(void)
{
	good();
	PASSES(20);
	OK(!meshd_pid() && !on_card() && meshd_run() == MR_SIGNED_OUT, "a card never signed in");
	OK(!logged("args"), "started");
}

static void joins(void)
{
	char value[64];
	mesh_status s;

	good();
	meshd_sign_in(NULL, token('a'));
	OK(meshd_signed_in() && now_status().state == MS_JOINING, "joining at once");
	meshd_value(value, sizeof value);
	OK(!strcmp(value, "Connecting..."), "\"%s\"", value);
	UNTIL(now_status().state == MS_UP);
	s = now_status();
	OK(s.ndev == 1 && !strcmp(s.dev[0].name, "den-pc") && !strcmp(s.addr, "100.101.7.42"), "its devices");
	OK(on_card(), "nothing on the card");
	OK(logged("args") == 1 && logged("token a") == 1, "started once, one token");
	OK(mesh_carries("100.88.14.3") && !mesh_carries("192.168.1.4"), "what it carries");
	facts.network = false;
	pass();
	OK(!mesh_carries("100.88.14.3"), "carried with no network");
	leave();
	OK(logged("left") == 1, "Nord was not told");
}

static void refused(void)
{
	good();
	meshd_sign_in(NULL, token('b'));
	UNTIL(now_status().state == MS_NEED_TOKEN);
	OK(now_status().why == MW_TOKEN && !meshd_signed_in(), "why %d", now_status().why);
	UNTIL(!meshd_pid());
	OK(!on_card(), "a refused token is left on the card");
	PASSES(20);
	OK(!meshd_pid() && now_status().why == MW_TOKEN, "started again, or the reason lost");
	/* and one right after, while the first still ends */
	meshd_sign_in(NULL, token('b'));
	UNTIL(now_status().state == MS_NEED_TOKEN);
	meshd_sign_in(NULL, token('a'));
	UNTIL(now_status().state == MS_UP);
	leave();
}

static void game(void)
{
	long pid;

	good();
	meshd_sign_in(NULL, token('e'));
	UNTIL(logged("token e") == 1);
	pid = meshd_pid();
	OK(now_status().state == MS_JOINING, "joining");
	meshd_game_begin();
	OK(stopped(pid), "goes on in a game");
	for (int i = 0; i < 20; i++) {
		OK(state_of(pid) == 'T', "runs in a game");
		pass();
		usleep(20000);
	}
	OK(meshd_run() == MR_GAME, "run %d", meshd_run());
	meshd_game_end();
	pass();
	OK(state_of(pid) != 'T', "stopped after the game");
	UNTIL(logged("refresh") >= 1);
	UNTIL(now_status().state == MS_UP);
	OK(meshd_pid() == pid, "another process");
	leave();
}

static void waits(void)
{
	char at[48];
	long pid;
	int starts;

	join('a');
	pid = meshd_pid();
	OK(meshd_address(at, sizeof at) && !strcmp(at, "100.101.7.42"), "its address from away: %s", at);
	facts.battery = 4;       pass(); OK(stopped(pid) && meshd_run() == MR_WAIT_BATTERY, "4%%");
	OK(!meshd_address(at, sizeof at) && !at[0], "an address nobody can reach now: %s", at);
	facts.charging = true;   pass(); OK(state_of(pid) != 'T', "4%% on the charger");
	good(); facts.hot = true; pass(); OK(stopped(pid) && meshd_run() == MR_WAIT_HEAT, "hot");
	good();                  pass(); OK(state_of(pid) != 'T', "cool again");
	PASSES(20);
	starts = logged("network");
	facts.network = false; facts.lan_ip = 0; pass(); OK(stopped(pid), "no network");
	good();                  pass(); OK(state_of(pid) != 'T', "the network back");
	UNTIL(logged("network") == starts + 1);
	facts.lan_ip = IP(10, 0, 0, 9);
	UNTIL(logged("network") == starts + 2);
	PASSES(20);
	OK(logged("network") == starts + 2, "told again and again");

	facts.lan_ip = IP(100, 64, 3, 9);
	pass();
	OK(meshd_run() == MR_CLASH, "clash");
	UNTIL(!meshd_pid());
	PASSES(20);
	OK(!meshd_pid() && on_card() && meshd_signed_in(), "started on a clash, or signed out");
	good();
	UNTIL(meshd_pid() && now_status().state == MS_UP);
	leave();
}

static void ends_by_itself(void)
{
	char value[64];
	int starts;

	join('x');
	starts = logged("args");
	meshd_refresh();
	UNTIL(now_status().state == MS_FAILED);
	meshd_value(value, sizeof value);
	OK(!strcmp(value, "Could not connect"), "\"%s\"", value);
	PASSES(50);
	OK(!meshd_pid() && logged("args") == starts, "started again by itself");
	meshd_game_begin();
	meshd_game_end();
	UNTIL(now_status().state == MS_UP);
	OK(logged("args") == starts + 1, "after a game");
	meshd_refresh();
	UNTIL(now_status().state == MS_FAILED);
	facts.lan_ip = IP(10, 0, 0, 9);
	UNTIL(now_status().state == MS_UP);
	meshd_refresh();
	UNTIL(now_status().state == MS_FAILED);
	meshd_retry();
	UNTIL(now_status().state == MS_UP);
	leave();
}

static void off(void)
{
	long pid;

	join('a');
	meshd_set_on(false);
	OK(meshd_run() == MR_OFF && !meshd_on(), "off at once");
	UNTIL(!meshd_pid());
	PASSES(20);
	OK(!meshd_pid() && on_card() && meshd_signed_in(), "off is not signed out");
	meshd_init("Pixel 2", NULL);
	OK(!meshd_on() && meshd_signed_in(), "off at the next start");
	{
		int asked = logged("refresh");

		meshd_set_on(true);
		UNTIL(meshd_pid() && now_status().state == MS_UP);
		UNTIL(logged("refresh") == asked + 1);
		PASSES(20);
		OK(logged("refresh") == asked + 1, "a new list asked %d times at one press", logged("refresh") - asked);
	}

	/* off, then signed out while it ends: Nord is told all the same */
	pid = logged("left");
	meshd_set_on(false);
	pass();
	leave();
	OK(logged("left") == pid + 1, "signed out while off");

	/* stopped for the battery, then signed out */
	join('a');
	facts.battery = 2;
	pass();
	leave();
	OK(logged("left") == pid + 2, "signed out while it waits");

	/* and a sign-in while the sign-out runs */
	join('a');
	meshd_sign_out();
	meshd_sign_in(NULL, token('a'));
	pass();
	OK(meshd_signed_in() && now_status().state == MS_JOINING, "joining again");
	UNTIL(now_status().state == MS_UP);
	OK(on_card() && logged("left") == pid + 3, "the new sign-in is on the card");
	leave();

	/* the same with the network off: started for the sign-out alone, then again */
	join('a');
	meshd_set_on(false);
	UNTIL(!meshd_pid());
	meshd_sign_out();
	meshd_sign_in(NULL, token('a'));
	UNTIL(now_status().state == MS_UP);
	leave();
}

static void deaf(void)
{
	long pid;

	join('d');
	pid = meshd_pid();
	worst = 0;
	waited = NULL;
	meshd_refresh();
	PASSES(20);
	signal_it(pid, SIGSTOP);
	for (int i = 0; i < 200; i++) { meshd_refresh(); pass(); }
	signal_it(pid, SIGCONT);
	no_wait();
	meshd_sign_out();
	PASSES(20);
	OK(meshd_pid() == pid, "not given its time to tell Nord");
	/* a game in that time stops it too, and its time goes on after it */
	meshd_game_begin();
	OK(stopped(pid), "runs in a game");
	skip += 60000;
	meshd_game_end();
	PASSES(5);
	OK(meshd_pid() == pid, "the game took its time");
	no_wait();
	skip += 31000;
	UNTIL(!meshd_pid());
	OK(state_of(pid) == '?' && !on_card(), "a deaf one is not ended");
}

static void removed(void)
{
	join('r');
	meshd_refresh();
	UNTIL(now_status().state == MS_NEED_TOKEN);
	OK(now_status().why == MW_REMOVED && !meshd_signed_in() && meshd_run() == MR_SIGNED_OUT, "why %d", now_status().why);
	UNTIL(!meshd_pid());
	OK(!on_card(), "its folder is left");
}

static void launcher_ends(void)
{
	long pid;
	const char *names[2 + 2 * MESH_DEVICES];
	mesh_status s;
	int n;

	join('a');
	s = now_status();
	n = meshd_private(&s, names, 2 + 2 * MESH_DEVICES);
	OK(n == 4, "%d names", n);
	for (int i = 0; i < 4 && n == 4; i++)
		OK(!strcmp(names[i], ((const char *[]){ "pixel-2", "100.101.7.42", "den-pc", "100.88.14.3" })[i]), "%s", names[i]);

	pid = meshd_pid();
	facts.battery = 1;
	pass();
	OK(stopped(pid), "waits");
	meshd_quit();
	OK(state_of(pid) == '?', "goes on without the launcher");
	OK(on_card(), "signed out by the launcher's end");

	/* a launcher that crashed in a game leaves it stopped */
	meshd_init("Pixel 2", NULL);
	good();
	UNTIL(now_status().state == MS_UP);
	pid = meshd_pid();
	signal_it(pid, SIGSTOP);
	meshd_init("Pixel 2", NULL);
	for (int i = 0; i < 100 && state_of(pid) != '?'; i++) usleep(10000);
	OK(state_of(pid) == '?', "one an older launcher left goes on");
	UNTIL(now_status().state == MS_UP && meshd_pid() != pid);
	leave();
	meshd_quit();
}

/* The launcher starts: the program, which reads the card, waits until that is
 * over, unless the player wants the network now */
static void held_back(void)
{
	char value[96];
	int starts;

	join('a');
	meshd_quit();
	for (int by = 0; by < 4; by++) {
		meshd_init("Pixel 2", NULL);
		good();
		facts.starting = true;
		starts = logged("args");
		PASSES(20);
		OK(!meshd_pid() && logged("args") == starts, "%d: started before the start was over", by);
		meshd_value(value, sizeof value);
		OK(meshd_run() == MR_RUN && !strcmp(value, "Connecting..."), "%d: \"%s\"", by, value);
		switch (by) {
		case 0: facts.starting = false; break;
		case 1: meshd_refresh(); break;
		case 2: meshd_set_on(false); pass(); meshd_set_on(true); break;
		case 3: meshd_sign_in(NULL, token('a')); break;
		}
		UNTIL(now_status().state == MS_UP);
		OK(logged("args") == starts + 1, "%d: started %d times", by, logged("args") - starts);
		/* one that runs is not ended by it */
		facts.starting = true;
		PASSES(20);
		OK(now_status().state == MS_UP, "%d: ended by a start", by);
		meshd_quit();
	}

	/* a sign-out that was cut goes first, and is not held back */
	put("meshnet.signed-out", "");
	meshd_init("Pixel 2", NULL);
	OK(!meshd_signed_in() && !on_card(), "a cut sign-out waits for the start");
	good();
	PASSES(20);
	OK(!meshd_pid(), "started after a cut sign-out");
	meshd_quit();
}

/* The word that says which network this is (mesh_network) */
static void which(void)
{
	char a[MESH_WORD], b[MESH_WORD], path[600], half[17];
	struct stat st;
	FILE *f;
	int given;

	good();
	OK(!mesh_network(a, sizeof a) && !a[0], "one with no network");
	join('a');
	OK(mesh_network(a, sizeof a) && strlen(a) == 32 && strspn(a, "0123456789abcdef") == 32, "\"%s\"", a);
	OK(!mesh_network(b, 32) && !b[0], "cut to fit");
	snprintf(path, sizeof path, "%s/meshnet/which", state_dir);
	OK(!stat(path, &st) && (st.st_mode & 0777) == 0600, "not on the card, or others may read it");

	facts.network = false;
	pass();
	OK(!mesh_network(b, sizeof b) && !b[0], "one while nothing is carried");
	good();
	UNTIL(mesh_network(b, sizeof b));
	OK(!strcmp(a, b), "another after the Wi-Fi came back");
	meshd_set_on(false);
	UNTIL(!meshd_pid());
	OK(!mesh_network(b, sizeof b), "one while it is off");
	meshd_set_on(true);
	UNTIL(mesh_network(b, sizeof b));
	OK(!strcmp(a, b), "another after off and on");
	meshd_quit();
	meshd_init("Pixel 2", NULL);
	OK(!mesh_network(b, sizeof b), "one before it is up");
	UNTIL(mesh_network(b, sizeof b));
	OK(!strcmp(a, b), "another after a restart");

	/* a new sign-in over the one that is there: it can be another account's */
	given = logged("token a");
	meshd_sign_in(NULL, token('a'));
	OK(access(path, F_OK), "the word before is on the card in the middle of a new sign-in");
	UNTIL(logged("token a") == given + 1 && now_status().state == MS_UP && mesh_network(b, sizeof b) && strcmp(a, b));
	OK(!access(path, F_OK), "the new one is not on the card");

	/* the power went in the middle of the write */
	meshd_quit();
	snprintf(half, sizeof half, "%.16s", b);
	if ((f = fopen(path, "w"))) { fputs(half, f); fclose(f); }
	meshd_init("Pixel 2", NULL);
	UNTIL(mesh_network(a, sizeof a));
	OK(strlen(a) == 32 && strcmp(a, b), "half a word taken: %s", a);

	/* signed out, and in to the same service again */
	meshd_sign_out();
	OK(!mesh_network(b, sizeof b) && !b[0], "one after the sign-out");
	UNTIL(!meshd_pid());
	OK(!on_card(), "its folder is left");
	join('a');
	OK(mesh_network(b, sizeof b) && strcmp(a, b), "the same one after a sign-out");
	leave();
}

/* The launcher is gone in the middle: crashed, with the program left as it is,
 * or with the power, which takes both. Then the next start. */
static void cut(bool power)
{
	char path[600];
	long pid = meshd_pid();

	if (power && pid) {
		signal_it(pid, SIGKILL);
		for (int i = 0; i < 200 && state_of(pid) != '?'; i++) usleep(10000);
		snprintf(path, sizeof path, "%s/sock.pid", dir);
		unlink(path);
	}
	meshd_init("Pixel 2", NULL);
	good();
}

/* Signed out, with nothing on the card, and nothing that signs in again */
static void stays_out(const char *when, int step)
{
	int starts = logged("args");

	OK(!meshd_signed_in() && meshd_run() == MR_SIGNED_OUT, "%s, step %d: signed in again", when, step);
	OK(!on_card(), "%s, step %d: something is left on the card", when, step);
	PASSES(20);
	OK(!meshd_pid() && logged("args") == starts, "%s, step %d: started again", when, step);
}

static void put(const char *name, const char *text)
{
	char path[700];
	FILE *f;

	mkdir(state_dir, 0700);
	snprintf(path, sizeof path, "%s/meshnet", state_dir);
	mkdir(path, 0700);
	snprintf(path, sizeof path, "%s/%s", state_dir, name);
	if ((f = fopen(path, "w"))) { fputs(text, f); fclose(f); }
	OK(f != NULL, "%s not written", path);
}

/* A sign-out counts from the press: cut at any step of it, the next start is
 * signed out and the card has nothing */
static void out_and_cut(void)
{
	char path[700];
	int step;

	/* 'd' never answers, so its sign-out is still open at each of these;
	 * 'a' is told, then its file goes, then it does */
	for (int power = 0; power < 2; power++) {
		for (step = 0; step < 4; step++) {
			join('d');
			meshd_sign_out();
			PASSES(step);
			cut(power);
			stays_out(power ? "power, deaf" : "crash, deaf", step);
		}
		for (step = 0; step < 8; step++) {
			join('a');
			meshd_sign_out();
			PASSES(step);
			cut(power);
			stays_out(power ? "power" : "crash", step);
		}
		/* its program not there, or stopped by a game */
		join('a');
		meshd_set_on(false);
		UNTIL(!meshd_pid());
		meshd_sign_out();
		cut(power);
		stays_out("while it was off", power);
		join('a');
		meshd_sign_out();
		meshd_game_begin();
		cut(power);
		stays_out("then a game", power);
		/* the service's no, not the player's */
		good();
		meshd_sign_in(NULL, token('b'));
		UNTIL(now_status().state == MS_NEED_TOKEN);
		cut(power);
		stays_out("a refused token", power);
	}

	/* the files were going: some, all, and the mark alone */
	put("meshnet/state.json", token('a'));
	put("meshnet/which", "0");
	put("meshnet.signed-out", "");
	cut(false);
	stays_out("before the first file went", 0);
	put("meshnet/which", "0");
	put("meshnet.signed-out", "");
	cut(false);
	stays_out("between two files", 0);
	put("meshnet.signed-out", "");
	snprintf(path, sizeof path, "%s/meshnet", state_dir);
	rmdir(path);
	cut(false);
	stays_out("the mark alone", 0);

	/* files that do not go: signed out all the same */
	put("meshnet/state.json", token('a'));
	put("meshnet.signed-out", "");
	chmod(path, 0500);
	cut(false);
	OK(!meshd_signed_in() && meshd_run() == MR_SIGNED_OUT, "signed in with files that cannot go");
	PASSES(20);
	OK(!meshd_pid(), "started with files that cannot go");
	chmod(path, 0700);

	/* and the next sign-in is one, and stays. The program says it is up from
	 * the old files first, so wait for the new one to be given */
	step = logged("token a");
	join('a');
	UNTIL(logged("token a") > step);
	cut(false);
	OK(meshd_signed_in(), "a sign-in after it is not kept");
	UNTIL(now_status().state == MS_UP);
	leave();
}

/* A sign-in that was cut leaves no token behind a page that says signed out */
static void in_and_cut(void)
{
	char path[700];

	put("meshnet/state.json.tmp", token('a'));
	cut(true);
	stays_out("a first sign-in, half written", 0);

	join('a');
	put("meshnet/state.json.tmp", token('b'));
	snprintf(path, sizeof path, "%s/meshnet/state.json.tmp", state_dir);
	cut(true);
	OK(meshd_signed_in() && access(path, F_OK), "a half written one beside it: signed in %d", meshd_signed_in());
	UNTIL(now_status().state == MS_UP);
	leave();
}

/* Everything it was given and everything printed, with no token in it */
static void secrets(const char *said)
{
	char cmd[1200];

	snprintf(cmd, sizeof cmd, "grep -Eq 'aaaaaaaa|bbbbbbbb|dddddddd|eeeeeeee|rrrrrrrr|xxxxxxxx|den-pc|100[.](88|101)' '%s' '%s'", log_path, said);
	OK(system(cmd) != 0, "a token, a name or an address in a log");
	OK(!logged("heard"), "what the program prints goes to the log");
}

int main(int argc, char **argv)
{
	char path[600], said[512], fake[PATH_MAX];   /* realpath fills up to PATH_MAX */

	if (argc < 2 || !realpath(argv[1], fake)) return 2;
	setvbuf(stdout, NULL, _IONBF, 0);
	snprintf(dir, sizeof dir, "/tmp/zyper-meshd-check.%d", (int)getpid());
	mkdir(dir, 0755);
	P_CARD = P_SHARED = P_USERDATA = dir;
	snprintf(state_dir, sizeof state_dir, "%s/mesh", dir);
	snprintf(log_path, sizeof log_path, "%s/given", dir);
	snprintf(said, sizeof said, "%s/said", dir);
	setenv("MESH_FAKE_LOG", log_path, 1);
	setenv("ZYPEROS_MESHNET", fake, 1);
	snprintf(path, sizeof path, "%s/sock", dir);
	setenv("ZYPEROS_MESH_SOCKET", path, 1);
	snprintf(path, sizeof path, "%s/dev.db", dir);
	snprintf(fake, sizeof fake, "%s/lib.db", dir);
	if (!db_init(path, fake, NULL)) { puts("no database"); return 2; }
	if (!freopen(said, "w", stderr)) return 2;
	setvbuf(stderr, NULL, _IONBF, 0);

	meshd_init("Pixel 2", NULL);
	never();
	joins();
	refused();
	game();
	waits();
	ends_by_itself();
	off();
	deaf();
	removed();
	which();
	launcher_ends();
	held_back();
	out_and_cut();
	in_and_cut();
	secrets(said);
	db_shutdown();
	if (fails) {
		printf("meshd-check: %d failed; see %s\n", fails, dir);
		return 1;
	}
	snprintf(path, sizeof path, "rm -rf '%s'", dir);
	if (system(path)) { }
	puts("ok: Private Network's program started, stopped for a game, and ended as it should be");
	return 0;
}
