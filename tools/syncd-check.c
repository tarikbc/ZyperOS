/* SPDX-License-Identifier: GPL-3.0-only */
/* Sync's engine around a game (src/syncd.h), on this computer, with
 * tools/sync-fake.py standing in for Syncthing and scratch databases:
 *
 *   - Sync on: the card's saves in Saves/ copied into their system's folder,
 *     the ones in Saves/ left as they were;
 *   - Sync on and a network: the engine started, answering, running;
 *   - a game starts: its process stopped (SIGSTOP), no CPU at all while it
 *     is (Linux: its utime and stime unchanged over the stop), and still
 *     stopped at every pass of the game;
 *   - the game ends: it goes on, and the game's folders and the states'
 *     are scanned at once (the REST calls the stand-in was given);
 *   - off the charger under 20% it waits, stopped, and goes on on the
 *     charger; while Getting hot shows it waits; with no network it waits;
 *   - the folders are shared with no device the player did not confirm
 *     (the stand-in's other device is connected, and never in a folder);
 *   - Sync off: Syncthing told to stop, and gone.
 *
 *   build-native/syncd-check */
#include "../src/db.h"
#include "../src/spawn.h"
#include "../src/syncd.h"
#include "../src/wifi.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

const char *P_CARD, *P_SHARED, *P_USERDATA;
extern char **environ;

unsigned plat_now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (unsigned)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
}

/* As src/platform.c's: the environment and these, the program detached */
long plat_spawn_detached_pid(char *const argv[], const char *const envkv[], const char *workdir)
{
	char *env[256];
	int n = 0, k;

	for (k = 0; envkv && envkv[k] && n < 200; k++) env[n++] = (char *)envkv[k];
	for (k = 0; environ[k] && n < 255; k++) env[n++] = environ[k];
	env[n] = NULL;
	return spawn_detached(argv, env, workdir);
}

bool wifi_remember(const char *ssid, const char *key_mgmt, const char *psk)
{
	(void)ssid; (void)key_mgmt; (void)psk;
	return false;
}

static int failures, checks;

#define CHECK(c, ...) do { \
	checks++; \
	if (!(c)) { \
		failures++; \
		fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
		fprintf(stderr, __VA_ARGS__); \
		fputc('\n', stderr); \
	} \
} while (0)

static char scratch[256], logpath[512];

/* The process's state letter, R/S running, T stopped, ? gone */
static char state_of(long pid)
{
	char cmd[64], out[16] = "";
	FILE *f;

	if (pid <= 0 || kill((pid_t)pid, 0)) return '?';
	snprintf(cmd, sizeof cmd, "ps -o stat= -p %ld", pid);
	if (!(f = popen(cmd, "r"))) return '?';
	if (!fgets(out, sizeof out, f)) out[0] = '?';
	pclose(f);
	return out[0];
}

/* Linux: its CPU time so far, in clock ticks; -1 elsewhere */
static long ticks_of(long pid)
{
	char path[64], buf[1024], *p;
	long ut, st;
	FILE *f;

	snprintf(path, sizeof path, "/proc/%ld/stat", pid);
	if (!(f = fopen(path, "r"))) return -1;
	p = fgets(buf, sizeof buf, f);
	fclose(f);
	if (!p || !(p = strrchr(buf, ')'))) return -1;
	/* after ") S ": ppid pgrp session tty tpgid flags minflt cminflt
	 * majflt cmajflt utime stime */
	if (sscanf(p + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %ld %ld", &ut, &st) != 2) return -1;
	return ut + st;
}

static bool log_has(const char *needle)
{
	FILE *f = fopen(logpath, "r");
	char line[8192];
	bool found = false;

	if (!f) return false;
	while (!found && fgets(line, sizeof line, f)) found = strstr(line, needle) != NULL;
	fclose(f);
	return found;
}

static int free_port(void)
{
	struct sockaddr_in a;
	socklen_t al = sizeof a;
	int s = socket(AF_INET, SOCK_STREAM, 0), port;

	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (bind(s, (struct sockaddr *)&a, sizeof a) || getsockname(s, (struct sockaddr *)&a, &al)) return 0;
	port = ntohs(a.sin_port);
	close(s);
	return port;
}

static void pass(const syncd_facts *f, int ms)
{
	unsigned t0 = plat_now_ms();

	do {
		syncd_tick(f, plat_now_ms());
		usleep(20000);
	} while ((int)(plat_now_ms() - t0) < ms);
}

int main(int argc, char **argv)
{
	char card[300], shared[300], user[300], dev[400], lib[400], port[16], fake[4096];
	const char *systems[] = { "Game Boy Advance" }, *cores[] = { "mgba, gpsp" };
	syncd_facts f = { .radio = true, .network = true, .battery = 80 };
	long pid, t;
	int i;

	snprintf(scratch, sizeof scratch, "/tmp/zyperos-syncd-check-XXXXXX");
	if (!mkdtemp(scratch)) return 2;
	snprintf(card, sizeof card, "%s/card", scratch);
	snprintf(shared, sizeof shared, "%s/card/.userdata/shared", scratch);
	snprintf(user, sizeof user, "%s/card/.userdata/pixel2", scratch);
	mkdir(card, 0755);
	snprintf(dev, sizeof dev, "%s/card/.userdata", scratch);
	mkdir(dev, 0755);
	mkdir(shared, 0755);
	mkdir(user, 0755);
	P_CARD = card;
	P_SHARED = shared;
	P_USERDATA = user;
	snprintf(dev, sizeof dev, "%s/zyperos.db", user);
	snprintf(lib, sizeof lib, "%s/library.db", scratch);
	if (!db_init(dev, lib, NULL)) { fprintf(stderr, "syncd-check: no databases\n"); return 2; }
	snprintf(logpath, sizeof logpath, "%s/fake.log", scratch);
	snprintf(port, sizeof port, "%d", free_port());
	if (!realpath(argc > 1 ? argv[1] : "tools/sync-fake.py", fake)) return 2;
	setenv("ZYPEROS_SYNCTHING", fake, 1);
	setenv("ZYPEROS_SYNC_PORT", port, 1);
	setenv("ZYPEROS_SYNC_FAKE_LOG", logpath, 1);

	syncd_init("Pixel 2 7F2A", false, systems, cores, 1);
	CHECK(!syncd_on() && syncd_run() == SR_OFF, "off as a card ships: nothing runs");
	pass(&f, 200);
	CHECK(!syncd_engine_pid(), "Sync off: no process");

	/* A save the card had, flat in Saves/, for a game of the system */
	{
		char p[700];
		FILE *o;

		snprintf(p, sizeof p, "%s/Roms", card);
		mkdir(p, 0755);
		snprintf(p, sizeof p, "%s/Roms/Game Boy Advance", card);
		mkdir(p, 0755);
		snprintf(p, sizeof p, "%s/Roms/Game Boy Advance/Moss Knight.gba", card);
		if ((o = fopen(p, "w"))) fclose(o);
		snprintf(p, sizeof p, "%s/Saves", card);
		mkdir(p, 0755);
		snprintf(p, sizeof p, "%s/Saves/Moss Knight.srm", card);
		if ((o = fopen(p, "w"))) { fputs("the save", o); fclose(o); }
	}
	syncd_set_on(true);
	{
		char p[700];
		struct stat st;

		snprintf(p, sizeof p, "%s/Saves/Game Boy Advance/Moss Knight.srm", card);
		CHECK(!stat(p, &st) && st.st_size == 8, "Sync on: the save copied into its system's folder");
		snprintf(p, sizeof p, "%s/Saves/Moss Knight.srm", card);
		CHECK(!stat(p, &st) && st.st_size == 8, "and the one in Saves/ left as it was");
	}
	for (i = 0; i < 100 && !syncd_ready(); i++) pass(&f, 50);
	pid = syncd_engine_pid();
	CHECK(syncd_ready() && pid > 0 && state_of(pid) != 'T', "on with a network: started and answering (pid %ld)", pid);
	pass(&f, 1200);
	CHECK(log_has("PATCH /rest/config/options") && log_has("PUT /rest/config/folders/zyperos-states"),
	      "configured, and its folders sent");
	CHECK(!log_has("P56IOI7-MZJNU2Y"), "no folder shared with the device nobody confirmed");

	/* A game */
	syncd_game_begin();
	CHECK(state_of(pid) == 'T', "a game starts: the process stopped, got %c", state_of(pid));
	t = ticks_of(pid);
	pass(&f, 1500);
	CHECK(state_of(pid) == 'T', "and stopped at every pass of the game");
	if (t >= 0) CHECK(ticks_of(pid) == t, "no CPU at all while stopped: %ld ticks, then %ld", t, ticks_of(pid));
	syncd_game_end("Game Boy Advance");
	CHECK(state_of(pid) != 'T', "the game ends: it goes on");
	CHECK(log_has("POST /rest/db/scan?folder=zyperos-saves-game-boy-advance") &&
	      log_has("POST /rest/db/scan?folder=zyperos-states"), "the game's folders scanned at once");

	/* The battery, the heat, the network */
	f.battery = 15;
	pass(&f, 100);
	CHECK(state_of(pid) == 'T' && syncd_run() == SR_WAIT_BATTERY, "off the charger under 20%%: waits, stopped");
	f.charging = true;
	pass(&f, 100);
	CHECK(state_of(pid) != 'T' && syncd_run() == SR_RUN, "on the charger: goes on");
	f.hot = true;
	pass(&f, 100);
	CHECK(state_of(pid) == 'T' && syncd_run() == SR_WAIT_HEAT, "Getting hot: waits");
	f.hot = false;
	f.network = false;
	pass(&f, 100);
	CHECK(state_of(pid) == 'T' && syncd_run() == SR_NO_NETWORK, "no network: waits");
	f.network = true;
	pass(&f, 100);
	CHECK(state_of(pid) != 'T', "the network back: goes on");

	/* One that ends by itself while it runs is not started again at every
	 * pass: at the next edge (here, a game's end) */
	kill((pid_t)pid, SIGKILL);
	usleep(200000);
	pass(&f, 300);
	CHECK(!syncd_engine_pid(), "ended by itself: not started again pass after pass");
	syncd_game_begin();
	syncd_game_end("Game Boy Advance");
	for (i = 0; i < 100 && !syncd_ready(); i++) pass(&f, 50);
	pid = syncd_engine_pid();
	CHECK(pid > 0 && state_of(pid) != 'T', "started again as the next game ended");

	/* Off */
	syncd_set_on(false);
	CHECK(!syncd_engine_pid() && state_of(pid) == '?' && log_has("POST /rest/system/shutdown"),
	      "Sync off: told to stop, and gone");
	if (state_of(pid) != '?') kill((pid_t)pid, SIGKILL);

	{
		char cmd[300];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", scratch);
		if (system(cmd)) { }
	}
	db_shutdown();
	if (failures) {
		fprintf(stderr, "syncd-check: %d of %d failed\n", failures, checks);
		return 1;
	}
	printf("syncd-check: %d checks passed\n", checks);
	return 0;
}
