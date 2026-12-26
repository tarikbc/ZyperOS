/* SPDX-License-Identifier: GPL-3.0-only */
/* Sync after a game that did not end as usual (src/synchold.h, src/syncd.c),
 * on this computer, with tools/sync-fake.py as Syncthing: what its first look at the
 * folders finds, and what becomes of the save on both devices.
 *
 *   build-native/synchold-check tools/sync-fake.py */
#include "../src/db.h"
#include "../src/i18n.h"
#include "../src/spawn.h"
#include "../src/syncd.h"
#include "../src/synccase.h"
#include "../src/synchold.h"
#include "../src/syncpsp.h"
#include "../src/wifi.h"
#include "syncthin.h"

#include <arpa/inet.h>
#include <dirent.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <utime.h>

const char *P_CARD, *P_SHARED, *P_USERDATA;
extern char **environ;

unsigned plat_now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (unsigned)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
}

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

#define GBC    "Game Boy Color"
#define FID    "zyperos-saves-game-boy-color"
#define THIRD  "ZM4SRVR-7PQ2LNA-KD5WXHC-3MJTRVE-BQ2ZFYU-4NCXGAP-W2HKDLT-ERS6QMB"
#define OTHER  "P56IOI7-MZJNU2Y-IQGDREY-DM2MGTI-MGL3BXN-PQ6W5BM-TBBZ4TJ-XZWICQ2"

static char scratch[256], card[300], shared[400], user[400], logpath[512], worldpath[512], saves[500], states[500];
static const syncd_facts F = { .radio = true, .network = true, .battery = 80 };

static const char *in(const char *dir, const char *name)
{
	static char p[4][900];
	static int k;

	k = (k + 1) % 4;
	snprintf(p[k], sizeof p[k], "%s/%s", dir, name);
	return p[k];
}

/* A shell's line, all of it: one that does not fit ends the check */
__attribute__((format(printf, 3, 4))) static void cmdf(char *cmd, size_t n, const char *fmt, ...)
{
	va_list ap;
	int l;

	va_start(ap, fmt);
	l = vsnprintf(cmd, n, fmt, ap);
	va_end(ap);
	if (l >= 0 && (size_t)l < n) return;
	fprintf(stderr, "synchold-check: a command does not fit\n");
	exit(2);
}

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");

	if (!f) return;
	fputs(text, f);
	fclose(f);
}

static char *text_of(const char *path)
{
	static char b[1 << 16];
	FILE *f = fopen(path, "r");
	size_t n = 0;

	if (f) {
		n = fread(b, 1, sizeof b - 1, f);
		fclose(f);
	}
	b[n] = '\0';
	return b;
}

static bool looked(const char *what) { return strstr(text_of(logpath), what) != NULL; }

static bool there(const char *path) { return !access(path, F_OK); }

/* A conflict copy in the saves' folder with this text */
static bool copy_with(const char *text)
{
	DIR *d = opendir(saves);
	struct dirent *e;
	bool found = false;

	while (d && !found && (e = readdir(d)))
		found = strstr(e->d_name, ".sync-conflict-") && !strcmp(text_of(in(saves, e->d_name)), text);
	if (d) closedir(d);
	return found;
}

/* What Syncthing knew: Gold and Blue, each on both devices with `peer`'s
 * bytes there; Blue's auto state */
static bool chk;                         /* a file the card check named is in the saves */
static bool cores;                       /* fbneo's folder is shared too */
static int psp;                         /* a PSP's saves too: 1 on both, 2 here alone */
static const char *gold = "Gold [!]";   /* its name as the devices share it */
static int third;                        /* a second device paired: 1 off, 2 on */
static int slow;                         /* seconds an answer on a file takes */

static long long third_seen = 3600;     /* how long ago the third was seen, seconds; NEVER */
#define NEVER (-(1ll << 40))
/* A PARAM.SFO with nothing in it, as the world has it and as bytes */
#define SFO_JSON "\\u0000PSF\\u0001\\u0001\\u0000\\u0000\\u0014\\u0000\\u0000\\u0000\\u0014\\u0000\\u0000\\u0000\\u0000\\u0000\\u0000\\u0000"

static void world(const char *peer, bool away)
{
	char w[9000], t[600], c[900] = "", seen[160] = "", u[2400] = "";

	if (third_seen != NEVER) snprintf(seen, sizeof seen, "\"seen\": {\"" THIRD "\": %lld}, ", third_seen);

	if (cores)
		snprintf(c, sizeof c, "\"zyperos-saves-core-fbneo\": {\"root\": \"%s/Saves/fbneo\", \"files\": {"
		         "\"sf.fs\": {\"peer\": \"scores\"}, \"none.hi\": {\"peer\": \"\"}}}, ", card);

	if (psp) {
		static const char *const F_[] = { "PARAM.SFO", "DATA.BIN", "ICON0.PNG" };
		static const char *const PEER[] = { SFO_JSON, "peer data", "peer icon" };
		size_t k = (size_t)snprintf(u, sizeof u, "\"zyperos-saves-psp\": {\"root\": \"%s/Saves/PSP\", \"files\": {", card);
		int i;

		for (i = 0; i < 6; i++)
			k += (size_t)snprintf(u + k, sizeof u - k, "%s\"SAVEDATA/%s/%s\": {\"peer\": \"%s\", \"mod\": \"2026-12-01T10:00:00Z\"}",
			                      i ? ", " : "", i < 3 ? "PART[1]" : "WHOLE", F_[i % 3], psp == 1 ? PEER[i % 3] : "");
		snprintf(u + k, sizeof u - k, "}}, ");
	}
	snprintf(w, sizeof w,
	         "{%s%s\"slow\": %d, \"away\": %s, \"index\": {%s%s\"" FID "\": {\"root\": \"%s\", \"files\": {"
	         "\"%s.srm\": {\"peer\": \"%s\"}, \"Blue.srm\": {\"peer\": \"blue\"}%s}},"
	         "\"zyperos-states\": {\"root\": \"%s\", \"files\": {"
	         "\"" GBC "/%s.gbc.auto.state\": {\"peer\": \"%s\"}}}}}",
	         !third ? "" : third == 1 ? "\"devices\": [{\"deviceID\": \"" THIRD "\", \"name\": \"Third\"}], "
	         : "\"connected\": [\"" THIRD "\"], \"devices\": [{\"deviceID\": \"" THIRD "\", \"name\": \"Third\"}], ",
	         seen, slow, away ? "true" : "false", c, u, saves, gold, peer,
	         chk ? ", \"FILE0000000.CHK\": {\"peer\": \"\"}, \"Blue.srm.unread\": {\"peer\": \"\"}" : "", states, gold, *peer ? "gold state" : "");
	snprintf(t, sizeof t, "%s.new", worldpath);
	put(t, w);
	rename(t, worldpath);
}

/* Its process is there and gets no CPU */
static bool stopped(long pid)
{
	char c[64], out[16] = "";
	FILE *f;

	snprintf(c, sizeof c, "ps -o stat= -p %ld", pid);
	if (pid <= 0 || !(f = popen(c, "r"))) return false;
	if (!fgets(out, sizeof out, f)) out[0] = '\0';
	pclose(f);
	return out[0] == 'T';
}

static void ticks(int ms)
{
	unsigned t0 = plat_now_ms();

	do {
		syncd_tick(&F, plat_now_ms());
		usleep(20000);
	} while ((int)(plat_now_ms() - t0) < ms);
}

/* Passes until the log says it, 8 s at most */
static bool until(const char *what)
{
	unsigned t0 = plat_now_ms();

	while (!looked(what) && plat_now_ms() - t0 < 8000) ticks(40);
	return looked(what);
}

/* The handheld starts: its first pass starts Syncthing, whose first look is
 * noted before it answers anything */
static void boot(void)
{
	static const char *systems[] = { GBC, "PSP" }, *cores[] = { "gambatte", "ppsspp" };

	unlink(logpath);
	syncd_init("Pixel 2 7F2A", false, systems, cores, psp ? 2 : 1);
	CHECK(until("LOOKED zyperos-states"), "Syncthing started, and looked");
}

/* The handheld starts with no network: Sync does not */
static void boot_off(void)
{
	static const char *systems[] = { GBC }, *cores[] = { "gambatte" };
	syncd_facts f = F;

	f.network = false;
	unlink(logpath);
	syncd_init("Pixel 2 7F2A", false, systems, cores, 1);
	syncd_tick(&f, plat_now_ms());
	CHECK(!syncd_engine_pid(), "no network: not started");
}

/* The handheld goes off: Syncthing with it, and nothing tidied */
static void stop(void)
{
	long pid = syncd_engine_pid();

	if (pid > 0) kill((pid_t)pid, SIGKILL);
	syncd_quit();
}

/* The card as it is with both games on both devices */
static void fresh(void)
{
	char cmd[1200];

	cmdf(cmd, sizeof cmd, "rm -rf '%s' '%s' '%s/sync' '%s/Saves/fbneo'; mkdir -p '%s' '%s/" GBC "'", saves, states, user, card, saves, states);
	if (system(cmd)) { }
	put(in(saves, "Gold [!].srm"), "gold");
	put(in(saves, "Blue.srm"), "blue");
	put(in(states, GBC "/Gold [!].gbc.auto.state"), "gold state");
	world("gold", false);
}

static void play(void)
{
	syncd_game_note(GBC, "Gold [!]", GBC "/Gold [!].gbc");
	syncd_game_begin();
}

/* A saves' folder's ignore lines after the first of them */
#define MORE "*.srm.unread*\n*.srm.tmp\n*.rtc.tmp\n.*.zyperos-kept*\n.files-part-*\nFILE*.CHK\n"

#define GOLD_DELETE "LOOK DELETE Gold [!].srm"

/* A folder that Syncthing has already, its lines from before: the file that
 * the card check named stays here, whole */
static void check_chk(void)
{
	chk = true;
	fresh();
	put(in(saves, "FILE0000000.CHK"), "which one is this");
	put(in(saves, "Blue.srm.unread"), "what Blue had");
	put(in(saves, ".stignore"), "*.zyperos-new\n/mine");
	put(in(states, ".stignore"), "/library.db\n*.zyperos-new\n");
	boot();
	CHECK(looked("LOOK HELD Blue.srm.unread") && !strcmp(text_of(in(saves, "Blue.srm.unread")), "what Blue had"),
	      "nor is a file beside a save, by a line the folder had not");
	CHECK(strstr(text_of(in(states, ".stignore")), "/library.db\n*.zyperos-new\n/library.db-*\n") &&
	      strstr(text_of(in(states, ".stignore")), "\n*.state.tmp\n"), "the states' folder has its own lines");
	CHECK(looked("LOOK HELD FILE0000000.CHK"), "the card check's file is not sent, from the first look");
	CHECK(!strcmp(text_of(in(saves, "FILE0000000.CHK")), "which one is this"), "and stays as it is");
	CHECK(!strncmp(text_of(in(saves, ".stignore")), "*.zyperos-new\n/mine\n", 20), "the lines there before it too");
	stop();
	boot();
	CHECK(!strcmp(text_of(in(saves, ".stignore")), "*.zyperos-new\n/mine\n" MORE), "each line once");
	stop();
	chk = false;
}

static void check_cut(void)
{
	/* The save still to get its name, whole beside it */
	fresh();
	boot();
	CHECK(!looked("LOOK DELETE"), "everything is there: nothing to hold");
	play();
	unlink(in(saves, "Gold [!].srm"));
	put(in(saves, "Gold [!].srm.tmp"), "newer");
	stop();
	boot();
	CHECK(!looked(GOLD_DELETE), "the open game's save waits here");
	ticks(1500);
	CHECK(!looked(GOLD_DELETE), "nor is it later");
	CHECK(!strcmp(text_of(in(saves, "Gold [!].srm.tmp")), "newer"), "the newer one is left as it is");
	stop();
	/* It gets its name back (the game's start, or the save writer's own
	 * function before Sync's look): the hold goes */
	CHECK(!there(in(saves, "Gold [!].srm")), "held as long as the write is not ended: the older one does not come over it");
}

static void not_written(void)
{
	play();
	unlink(in(saves, "Gold [!].srm"));
	unlink(in(states, GBC "/Gold [!].gbc.auto.state"));
	stop();
}

static void check_back(void)
{
	/* Nothing left of it here: the other device's comes back, its state too;
	 * and the game the player deleted meanwhile is still a delete */
	fresh();
	boot();
	unlink(in(saves, "Blue.srm"));
	not_written();
	boot();
	CHECK(looked("LOOK DELETE Blue.srm"), "a save the player deleted is a delete, right after such a game too");
	CHECK(looked("LOOK HELD Gold [!].srm") && !looked(GOLD_DELETE), "the open game's is held");
	CHECK(until("LOOK BACK Gold [!].srm"), "let go of once the other's list is in");
	CHECK(until("LOOK BACK " GBC "/Gold [!].gbc.auto.state"), "its auto state too");
	ticks(1500);
	CHECK(!strcmp(text_of(in(saves, "Gold [!].srm")), "gold"), "the other's save is back");
	CHECK(!strstr(text_of(in(saves, ".stignore")), "Gold"), "and nothing of the hold is left");
	CHECK(!looked(GOLD_DELETE) && !looked("LOOK DELETE " GBC), "and nothing is said of it");
	stop();

	/* A game played to its end leaves no hold: its save deleted after is a
	 * delete */
	fresh();
	boot();
	play();
	put(in(saves, "Gold [!].srm"), "gold 2");
	syncd_game_end(GBC);
	ticks(200);
	unlink(in(saves, "Gold [!].srm"));
	stop();
	boot();
	CHECK(looked(GOLD_DELETE), "deleted after the game ended: a delete");
	stop();
}

/* A device here that a save waits for (the Devices page says it) */
static bool waited_for(void)
{
	syncd_device d[SYNCD_DEVICES];
	int i, n = syncd_devices(d, SYNCD_DEVICES);

	for (i = 0; i < n; i++)
		if (d[i].save_waits) return true;
	return false;
}

static void check_away(void)
{
	/* The other device is off: held, and nothing said of it. A second end
	 * meanwhile changes nothing */
	fresh();
	boot();
	world("gold", true);
	not_written();
	boot();
	ticks(1500);
	CHECK(looked("LOOK HELD Gold [!].srm") && !looked("LOOK BACK") && !looked(GOLD_DELETE), "the other one off: held");
	CHECK(waited_for(), "and its row says that a save waits for it");
	stop();
	boot();
	ticks(500);
	CHECK(looked("LOOK HELD Gold [!].srm") && !looked(GOLD_DELETE), "and at the start after it");
	/* The game played with no save here: what it writes is held, and
	 * both are there when that one is back */
	play();
	put(in(saves, "Gold [!].srm"), "from the start");
	syncd_game_end(GBC);
	ticks(1500);
	CHECK(looked("LOOK HELD Gold [!].srm") && !strcmp(text_of(in(saves, "Gold [!].srm")), "from the start"),
	      "a new save made meanwhile is played on, and held");
	stop();
	world("gold", false);
	boot();
	CHECK(until("LOOK BACK Gold [!].srm"), "the other one on again: its save comes");
	ticks(1000);
	CHECK(!strcmp(text_of(in(saves, "Gold [!].srm")), "gold"), "under the game's name");
	CHECK(copy_with("from the start"), "and the one made here is kept beside it, for the question at the start");
	CHECK(!waited_for(), "and no save waits for it any more");
	stop();

	/* Let go of, and the other one gone before it came: a game started now
	 * is held again */
	fresh();
	boot();
	not_written();
	world("gold", false);
	boot();
	until("LOOK BACK Gold [!].srm");
	unlink(in(saves, "Gold [!].srm"));
	put(in(saves, ".stignore"), "// held: waits here for the other devices\n// waited for: (?i)/Gold \\[!\\].srm\n"
	                            "// held: end\n*.zyperos-new\n");
	play();
	CHECK(strstr(text_of(in(saves, ".stignore")), "\n(?i)/Gold \\[!\\].srm\n"), "still to come as the game starts: held again");
	syncd_game_end(GBC);
	stop();
}

static void check_nowhere(void)
{
	/* No other copy anywhere: nothing comes, nothing is asked, and the new
	 * save the game makes is this game's */
	fresh();
	boot();
	world("", false);
	not_written();
	boot();
	ticks(1500);
	CHECK(!strstr(text_of(in(saves, ".stignore")), "Gold"), "nobody has it: let go of");
	play();
	put(in(saves, "Gold [!].srm"), "new");
	syncd_game_end(GBC);
	ticks(500);
	CHECK(!strcmp(text_of(in(saves, "Gold [!].srm")), "new") && !copy_with("new"), "a new save is the game's own");
	stop();

	/* An empty save */
	fresh();
	boot();
	world("", false);
	play();
	put(in(saves, "Gold [!].srm"), "");
	stop();
	boot();
	ticks(1500);
	CHECK(looked("LOOK HELD Gold [!].srm") && !looked("LOOK EMPTY"), "an empty save waits");
	stop();
	fresh();
	boot();
	play();
	put(in(saves, "Gold [!].srm"), "");
	stop();
	boot();
	CHECK(until("LOOK BACK Gold [!].srm"), "and the other's comes for it");
	ticks(500);
	CHECK(!looked("LOOK EMPTY") && !strcmp(text_of(in(saves, "Gold [!].srm")), "gold"), "under its name");
	stop();
}

/* The first save of a hold armed for takes a second between its read of the
 * .stignore and its write (src/synchold.c, SYNCHOLD_CHECK_SLOW) */
static volatile int slow_on, slow_in;

void synchold_check_slow(void);
void synchold_check_slow(void)
{
	if (!slow_on) return;
	slow_on = 0;
	slow_in = 1;
	usleep(1000000);
}

long long synchold_check_clock;
int synchold_check_flushed;
/* The next note takes this long to be on the card, ms */
static volatile int slow_note;

void synchold_check_open(void)
{
	int ms = slow_note;

	slow_note = 0;
	usleep((useconds_t)ms * 1000);
}

/* A card that takes its time as a game starts: the note alone is waited for
 * half a second and is there later, what must be held first is waited for */
static void check_start(void)
{
	long pid;
	unsigned t0, t;
	synchold_names n;
	char note[700];

	fresh();
	boot();
	pid = syncd_engine_pid();
	slow_note = 2500;
	t0 = plat_now_ms();
	syncd_game_note(GBC, "Gold [!]", GBC "/Gold [!].gbc");
	/* as the launcher asks, a while at a time */
	while (!syncd_game_begin_in(100)) { }
	t = plat_now_ms() - t0;
	CHECK(t >= 400 && t < 900, "a note that takes 2.5 s: the game starts after %u ms", t);
	CHECK(stopped(pid), "with Syncthing stopped");
	put(in(saves, "Gold [!].srm"), "gold 2");
	usleep(2600000);
	snprintf(note, sizeof note, "%s/sync/open-game", user);
	CHECK(synchold_read(note, &n) == SYNCHOLD_OPEN && !strcmp(n.b, "Gold [!]"), "and its note is on the card in the game");
	not_written();
	boot();
	CHECK(looked("LOOK HELD Gold [!].srm") && !looked(GOLD_DELETE), "so its save is held at the next start");
	CHECK(until("LOOK BACK Gold [!].srm"), "and the save comes");
	stop();
	/* A game that ends before its note is there: shut all the same */
	fresh();
	boot();
	slow_note = 2000;
	play();
	put(in(saves, "Gold [!].srm"), "gold 2");
	syncd_game_end(GBC);
	CHECK(synchold_read(note, &n) == SYNCHOLD_SHUT, "a game over before its note was there: shut");
	stop();
	/* What is still to come, held before the game has it, however long */
	fresh();
	boot();
	world("gold", true);
	unlink(in(saves, "Gold [!].srm"));
	put(in(saves, ".stignore"), "// held: waits here for the other devices\n// waited for: (?i)/Gold \\[!\\].srm\n"
	                            "// held: end\n*.zyperos-new\n" MORE);
	slow_on = 1;
	slow_note = 200;
	t0 = plat_now_ms();
	syncd_game_note(GBC, "Gold [!]", GBC "/Gold [!].gbc");
	CHECK(!syncd_game_begin_in(700), "what must be held first takes long: the start is told so");
	syncd_game_begin();
	t = plat_now_ms() - t0;
	CHECK(t >= 900 && strstr(text_of(in(saves, ".stignore")), "\n(?i)/Gold \\[!\\].srm\n"),
	      "a hold that takes a second: there as the game starts, after %u ms", t);
	CHECK(synchold_read(note, &n) == SYNCHOLD_OPEN && !strcmp(n.b, "Gold [!]"), "and the note after it, which has its own time");
	syncd_game_end(GBC);
	stop();
}

/* The card made ready takes a second (each folder's lines written, once): no
 * pass waits for it, Syncthing does, and a game started meanwhile is no such end */
static void check_ready(void)
{
	static const char *systems[] = { GBC }, *scores[] = { "gambatte" };
	unsigned t0, t, worst = 0;
	char scoredir[600], cmd[700];
	syncd_facts off = F;
	syncd_job job;
	int k;

	off.network = false;
	snprintf(scoredir, sizeof scoredir, "%s/Saves/fbneo", card);
	cmdf(cmd, sizeof cmd, "mkdir -p '%s'", scoredir);
	for (k = 0; k < 2; k++) {
		fresh();
		put(in(saves, ".stignore"), "*.zyperos-new\n");
		unlink(logpath);
		slow_in = 0;
		slow_on = 1;
		syncd_init("Pixel 2 7F2A", false, systems, scores, 1);
		for (t0 = plat_now_ms(); plat_now_ms() - t0 < 700;) {
			t = plat_now_ms();
			ticks(0);
			if ((t = plat_now_ms() - t) > worst) worst = t;
			usleep(5000);
		}
		CHECK(slow_in && worst < 300, "the longest pass while the card is made ready: %u ms", worst);
		CHECK(!looked("LOOK"), "Syncthing is not started before it is");
		if (k) {
			play();
			put(in(saves, "Gold [!].srm"), "gold 2");
			usleep(800000);
			syncd_game_end(GBC);
		}
		CHECK(until("LOOKED zyperos-states"), "then it is (%d)", k);
		CHECK(!looked("LOOK HELD") && !looked("LOOK DELETE"), "with nothing held (%d)", k);
		CHECK(strstr(text_of(in(saves, ".stignore")), "FILE*.CHK\n") != NULL, "and the line there (%d)", k);
		stop();
	}
	/* Turned off in that second: that folder waited for, no other, and
	 * nothing starts after it */
	fresh();
	if (system(cmd)) { }
	put(in(saves, ".stignore"), "*.zyperos-new\n");
	put(in(scoredir, ".stignore"), "*.zyperos-new\n");
	unlink(logpath);
	slow_in = 0;
	slow_on = 1;
	syncd_init("Pixel 2 7F2A", false, systems, scores, 1);
	for (t0 = plat_now_ms(); !slow_in && plat_now_ms() - t0 < 5000;) ticks(0);
	CHECK(slow_in, "a power-off as the card is made ready");
	t0 = plat_now_ms();
	syncd_quit();
	t = plat_now_ms() - t0;
	CHECK(t < 1500, "is over in %u ms", t);
	CHECK(!strcmp(text_of(in(saves, ".stignore")), "*.zyperos-new\n" MORE), "with the folder's lines whole");
	CHECK(access(in(saves, ".stignore.zyperos-new"), F_OK), "and nothing partly written beside them");
	CHECK(!strcmp(text_of(in(scoredir, ".stignore")), "*.zyperos-new\n"), "and the folders after it not waited for");
	usleep(500000);
	CHECK(!syncd_engine_pid() && !looked("LOOK"), "and Syncthing not started");
	stop();
	/* The network gone in that second: a device to be removed is told so, as
	 * whenever Sync does not run */
	fresh();
	put(in(saves, ".stignore"), "*.zyperos-new\n");
	unlink(logpath);
	slow_in = 0;
	slow_on = 1;
	syncd_init("Pixel 2 7F2A", false, systems, scores, 1);
	for (t0 = plat_now_ms(); !slow_in && plat_now_ms() - t0 < 5000;) ticks(0);
	job = syncd_device_remove(THIRD);
	for (t0 = plat_now_ms(); syncd_job_now(job) == SYNCD_JOB_RUNNING && plat_now_ms() - t0 < 6000; usleep(20000))
		syncd_tick(&off, plat_now_ms());
	CHECK(slow_in && syncd_job_now(job) == SYNCD_JOB_FAILED, "a change asked for with the network gone as the card is made ready");
	CHECK(!syncd_engine_pid(), "and Syncthing not started");
	stop();
	slow_on = 0;
}

/* The clock set in a game, forward or back: only what the game wrote is
 * flushed as it ends, not every game's in the cores' folders */
static void check_clock(void)
{
	static const long long MOVED[] = { 0, 3 * 3600, -3 * 3600 };
	struct utimbuf old = { 1700000000, 1700000000 };
	char dir[600], cmd[700], name[40];
	int k, i;

	cores = true;
	snprintf(dir, sizeof dir, "%s/Saves/fbneo", card);
	cmdf(cmd, sizeof cmd, "mkdir -p '%s'", dir);
	for (k = 0; k < 3; k++) {
		fresh();
		if (system(cmd)) { }
		for (i = 0; i < 40; i++) {
			snprintf(name, sizeof name, "game%d.fs", i);
			put(in(dir, name), "scores");
			utime(in(dir, name), &old);
		}
		boot();
		play();
		put(in(dir, "sf.fs"), "scores 2");
		if (MOVED[k] < 0) {
			struct utimbuf then = { time(NULL) + MOVED[k], time(NULL) + MOVED[k] };

			utime(in(dir, "sf.fs"), &then);
		}
		synchold_check_clock = MOVED[k];
		synchold_check_flushed = 0;
		syncd_game_end(GBC);
		CHECK(synchold_check_flushed >= 2 && synchold_check_flushed < 12, "the clock moved %lld s: %d flushed", MOVED[k],
		      synchold_check_flushed);
		synchold_check_clock = 0;
		stop();
	}
	cores = false;
}

static void check_writers(void)
{
	/* A hold let go of just as a game starts whose own save is still to
	 * come: the game's line, written meanwhile, stays under it */
	unsigned t0 = plat_now_ms();

	fresh();
	unlink(in(saves, "Gold [!].srm"));
	put(in(saves, ".stignore"), "// held: waits here for the other devices\n(?i)/Blue.srm\n"
	                            "// waited for: (?i)/Gold \\[!\\].srm\n// held: end\n*.zyperos-new\n"
	                            /* its lines as they are now, so the first write is the hold's */
	                            MORE);
	slow_in = 0;
	slow_on = 1;
	boot();
	while (!slow_in && plat_now_ms() - t0 < 15000) ticks(20);
	CHECK(slow_in, "the hold is being let go of");
	play();
	usleep(1500000);
	CHECK(strstr(text_of(in(saves, ".stignore")), "\n(?i)/Gold \\[!\\].srm\n"), "the starting game's line is there after it");
	CHECK(!strstr(text_of(in(saves, ".stignore")), "Blue"), "and the other one is let go of");
	slow_on = 0;
	syncd_game_end(GBC);
	stop();
}

static void check_off(void)
{
	/* Such a game, Sync turned off, and the game played from the start then */
	fresh();
	boot();
	not_written();
	db_set_int(db_dev(), "sync.on", 0);
	syncd_init("Pixel 2 7F2A", false, NULL, NULL, 0);
	play();
	put(in(saves, "Gold [!].srm"), "from the start");
	syncd_game_end(GBC);
	syncd_quit();
	db_set_int(db_dev(), "sync.on", 1);
	boot();
	CHECK(looked("LOOK HELD Gold [!].srm"), "played with Sync off after that: held once it is on");
	CHECK(until("LOOK BACK Gold [!].srm"), "the other's comes");
	ticks(1000);
	CHECK(!strcmp(text_of(in(saves, "Gold [!].srm")), "gold") && copy_with("from the start"), "both kept");
	stop();
}

static void put_bytes(const char *p, const char *b, size_t n)
{
	FILE *f = fopen(p, "wb");

	if (!f) return;
	fwrite(b, 1, n, f);
	fclose(f);
}

/* A file of `dir` from `head` to `tail` with those bytes and no more */
static bool kept_beside(const char *dir, const char *head, const char *tail, const char *b, size_t n)
{
	static char have[16384];
	struct dirent *e;
	bool found = false;
	DIR *d = opendir(dir);

	while (d && !found && (e = readdir(d))) {
		size_t l = strlen(e->d_name);
		FILE *f;

		if (strncmp(e->d_name, head, strlen(head)) || l < strlen(tail) || strcmp(e->d_name + l - strlen(tail), tail) ||
		    !(f = fopen(in(dir, e->d_name), "rb")))
			continue;
		found = fread(have, 1, sizeof have, f) == n && !memcmp(have, b, n);
		fclose(f);
	}
	if (d) closedir(d);
	return found;
}

static void check_cores(void)
{
	/* A core's own folder: a file empty since the game is held; one that
	 * always was is as it should be */
	static char weeks[8192];
	char dir[600], cmd[700];
	struct utimbuf old = { 1700000000, 1700000000 };
	size_t n;
	int k;

	cores = true;
	snprintf(dir, sizeof dir, "%s/Saves/fbneo", card);
	cmdf(cmd, sizeof cmd, "mkdir -p '%s'", dir);
	fresh();
	if (system(cmd)) { }
	put(in(dir, "sf.fs"), "scores");
	put(in(dir, "none.hi"), "");
	utime(in(dir, "none.hi"), &old);
	boot();
	play();
	put(in(dir, "sf.fs"), "");
	stop();
	world("gold", true);
	boot();
	CHECK(looked("LOOK HELD sf.fs") && !looked("LOOK EMPTY sf.fs"), "empty since the game: held");
	CHECK(looked("LOOK EMPTY none.hi") && !looked("LOOK HELD none.hi"), "always empty: goes as before");
	ticks(1500);
	CHECK(!looked("LOOK EMPTY sf.fs"), "held with the other one off");
	play();
	put(in(dir, "sf.fs"), "scores 2");
	syncd_game_end(GBC);
	ticks(2500);
	CHECK(strstr(text_of(in(dir, ".stignore")), "/sf.fs\n") && !strcmp(text_of(in(dir, "sf.fs")), "scores 2"),
	      "written again by the game, the other one still off: held, and played on");
	/* Weeks of play on it, over starts, before the other one is on */
	for (k = 0; k < 6; k++) {
		stop();
		boot();
		play();
		for (n = 0; n < sizeof weeks; n++) weeks[n] = (char)((n * 7 + (size_t)k) & 0xff);
		put_bytes(in(dir, "sf.fs"), weeks, sizeof weeks);
		syncd_game_end(GBC);
		ticks(300);
	}
	CHECK(looked("LOOK HELD sf.fs"), "held all that time");
	stop();
	world("gold", false);
	boot();
	CHECK(until("LOOK BACK sf.fs"), "then the other one's list: its file comes");
	ticks(1000);
	CHECK(!strcmp(text_of(in(dir, "sf.fs")), "scores"), "under the name");
	CHECK(kept_beside(dir, "sf.sync-conflict-", ".fs", weeks, sizeof weeks), "and the played one beside it, each byte");
	CHECK(!strstr(text_of(in(dir, ".stignore")), "sync-conflict"), "which goes to the other one as any file");
	stop();
	boot();
	ticks(500);
	CHECK(kept_beside(dir, "sf.sync-conflict-", ".fs", weeks, sizeof weeks), "and is there at the next start too");
	stop();
	world("gold", false);
	boot();
	play();
	put(in(dir, "sf.fs"), "");
	stop();
	boot();
	CHECK(until("LOOK BACK sf.fs"), "the other one on: its copy comes");
	ticks(1000);
	CHECK(!strcmp(text_of(in(dir, "sf.fs")), "scores") && !looked("LOOK EMPTY sf.fs"), "in its place");
	/* Let go of, and the other one gone before it came: the core starts a
	 * new file, which is kept beside the shared one */
	unlink(in(dir, "sf.fs"));
	put(in(dir, ".stignore"), "// held: waits here for the other devices\n// waited for: (?i)/sf.fs\n"
	                          "// held: end\n*.zyperos-new\n" MORE);
	world("gold", true);
	play();
	CHECK(strstr(text_of(in(dir, ".stignore")), "\n(?i)/sf.fs\n"), "a core's, still to come as a game starts: held again");
	put(in(dir, "sf.fs"), "scores 0");
	syncd_game_end(GBC);
	ticks(1500);
	CHECK(!strcmp(text_of(in(dir, "sf.fs")), "scores 0"), "and what the game wrote is played on");
	stop();
	world("gold", false);
	boot();
	CHECK(looked("LOOK HELD sf.fs"), "held at the next start");
	CHECK(until("LOOK BACK sf.fs"), "until the shared one comes");
	ticks(1000);
	CHECK(!strcmp(text_of(in(dir, "sf.fs")), "scores"), "which has the name");
	CHECK(kept_beside(dir, "sf.sync-conflict-", ".fs", "scores 0", 8), "and this one is beside it");
	stop();
	cores = false;
}

/* A PSP's save as its game writes it, one file after another; `data` NULL:
 * it ended there. Its times are the ones of the writes, `ago` seconds
 * back; `last`: PARAM.SFO is written again after the rest */
static void psp_write(const char *name, const char *data, int ago, bool last)
{
	static const char SFO[20] = { 0, 'P', 'S', 'F', 1, 1, 0, 0, 20, 0, 0, 0, 20, 0, 0, 0, 0, 0, 0, 0 };
	struct utimbuf t;
	char dir[700];

	snprintf(dir, sizeof dir, "%s/Saves/PSP/SAVEDATA/%s", card, name);
	put_bytes(in(dir, "PARAM.SFO"), SFO, sizeof SFO);
	put(in(dir, "DATA.BIN"), data ? data : "");
	if (data) put(in(dir, "ICON0.PNG"), "icon");
	t.actime = t.modtime = time(NULL) - ago;
	utime(in(dir, "DATA.BIN"), &t);
	if (data) utime(in(dir, "ICON0.PNG"), &t);
	if (last) t.actime = ++t.modtime;
	utime(in(dir, "PARAM.SFO"), &t);
}

static void psp_play(void)
{
	syncd_game_note("PSP", "Game", "PSP/Game.iso");
	syncd_game_begin();
}

/* How many files of `dir` begin with `head` */
static int psp_count(const char *dir, const char *head)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	int n = 0;

	while (d && (e = readdir(d))) n += !strncmp(e->d_name, head, strlen(head));
	if (d) closedir(d);
	return n;
}

static int psp_folders(void)
{
	char dir[700];

	snprintf(dir, sizeof dir, "%s/Saves/PSP/.stversions", card);
	return psp_count(dir, "PART[1] ");
}
/* The files of PART[1] in the older copies, whose names begin with `head`: in
 * a folder of its own, each by the time it went there, or it is not counted */
static int psp_older(const char *head)
{
	char dir[700], p[1800];
	DIR *d;
	struct dirent *e, *f;
	int n = 0;

	snprintf(dir, sizeof dir, "%s/Saves/PSP/.stversions", card);
	d = opendir(dir);
	while (d && (e = readdir(d))) {
		DIR *in;

		if (strncmp(e->d_name, "PART[1] ", 8) || strlen(e->d_name) != 23) continue;
		snprintf(p, sizeof p, "%s/%s/SAVEDATA/PART[1]", dir, e->d_name);
		if (!(in = opendir(p))) continue;
		while ((f = readdir(in))) {
			const char *at = strrchr(f->d_name, '~');
			struct tm tm = { .tm_isdst = -1 };

			if (strncmp(f->d_name, head, strlen(head)) || !at) continue;
			if (sscanf(at + 1, "%4d%2d%2d-%2d%2d%2d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min,
			           &tm.tm_sec) != 6)
				continue;
			tm.tm_year -= 1900;
			tm.tm_mon--;
			n += llabs((long long)mktime(&tm) - (long long)time(NULL)) < 300;
		}
		closedir(in);
	}
	if (d) closedir(d);
	return n;
}
#define PSP_LINE "\n(?i)/SAVEDATA/PART\\[1\\]/*\n"
#define PSP_WAIT "// waited for: (?i)/SAVEDATA/PART\\[1\\]/*\n"

/* Both saves there and known, then the game writes them; the handheld goes off in
 * the second one */
static void psp_half(int who, bool away, bool last)
{
	char cmd[1500];

	psp = who;
	fresh();
	cmdf(cmd, sizeof cmd, "cd '%s/Saves' && rm -rf PSP && mkdir -p 'PSP/SAVEDATA/PART[1]' PSP/SAVEDATA/WHOLE", card);
	if (system(cmd)) { }
	psp_write("PART[1]", "old data", 7200, false);
	psp_write("WHOLE", "old data", 7200, false);
	boot();
	psp_play();
	psp_write("WHOLE", "new data", 0, false);
	psp_write("PART[1]", last ? "short" : NULL, 0, last);
	stop();
	world("gold", away);
	boot();
}

static void check_psp(void)
{
	/* A PSP save is a folder of files, each written in place: one not whole is
	 * held as a whole (src/syncpsp.h) */
	char dir[600], part[700];
	static const char *const F_[] = { "PARAM.SFO", "DATA.BIN", "ICON0.PNG" };
	char l[100];
	int k;

	snprintf(dir, sizeof dir, "%s/Saves/PSP", card);
	snprintf(part, sizeof part, "%s/SAVEDATA/PART[1]", dir);
	for (k = 0; k < 2; k++) {
		int i;

		/* a file that is empty; then none is, and PARAM.SFO alone says it */
		psp_half(1, true, k);
		for (i = 0; i < 3; i++) {
			snprintf(l, sizeof l, "LOOK HELD SAVEDATA/PART[1]/%s", F_[i]);
			CHECK(looked(l), "a PSP save that is no whole one (%d): %s is held too", k, F_[i]);
		}
		CHECK(!looked("LOOK HELD SAVEDATA/WHOLE") && !looked("LOOK EMPTY SAVEDATA"), "the whole one goes (%d)", k);
		ticks(1500);
		CHECK(strstr(text_of(in(dir, ".stignore")), PSP_LINE) && psp_count(part, "") == 5 && !psp_older("DATA"),
		      "the other one off: held, and nothing of it moved (%d)", k);
		/* Another PSP game, which leaves it alone */
		psp_play();
		syncd_game_end("PSP");
		stop();
		boot();
		CHECK(looked("LOOK HELD SAVEDATA/PART[1]/DATA.BIN"), "a game that did not write it: held on (%d)", k);
		stop();
		world("gold", false);
		boot();
		CHECK(until("LOOK BACK SAVEDATA/PART[1]/DATA.BIN"), "the other one's list in: its whole one comes (%d)", k);
		ticks(1500);
		CHECK(!strcmp(text_of(in(part, "DATA.BIN")), "peer data") && !strcmp(text_of(in(part, "ICON0.PNG")), "peer icon"),
		      "all of it (%d)", k);
		CHECK(psp_older("PARAM") == 1 && psp_older("DATA") == 1 && psp_older("ICON0") == 1 &&
		      !psp_count(part, "DATA.sync"), "and each file of this one is in the older copies (%d)", k);
		CHECK(!looked("LOOK DELETE SAVEDATA") && !looked("LOOK EMPTY SAVEDATA"), "and nothing is said of it (%d)", k);
		CHECK(!strcmp(text_of(in(part, "../WHOLE/DATA.BIN")), "new data"), "the whole one is as its game wrote it (%d)", k);
		stop();
		boot();
		ticks(1500);
		CHECK(!strstr(text_of(in(dir, ".stignore")), "SAVEDATA") && psp_older("DATA") == 1,
		      "come: nothing of the hold is left (%d)", k);
		stop();
	}
	/* The game writes it again: its own from then on, even where PARAM.SFO is
	 * the last file it writes */
	for (k = 0; k < 2; k++) {
		psp_half(1, true, false);
		psp_play();
		synchold_check_flushed = 0;
		psp_write("PART[1]", "again", 0, k);
		syncd_game_end("PSP");
		CHECK(synchold_check_flushed >= 4, "what it wrote is out on the card: %d", synchold_check_flushed);
		CHECK(!strstr(text_of(in(dir, ".stignore")), "SAVEDATA"), "written again: let go of (%d)", k);
		stop();
		world("gold", false);
		boot();
		ticks(1500);
		CHECK(!looked("LOOK HELD SAVEDATA") && !strcmp(text_of(in(part, "DATA.BIN")), "again") && !psp_older("DATA"),
		      "and goes as any save (%d)", k);
		stop();
	}
	/* Nobody else has it: it stays, over starts */
	psp_half(2, false, false);
	ticks(2000);
	stop();
	boot();
	ticks(1500);
	CHECK(looked("LOOK HELD SAVEDATA/PART[1]/PARAM.SFO") && psp_count(part, "") == 5 && !psp_older("DATA"),
	      "no other one anywhere: held on, and left as it is");
	stop();
	/* Let go of, and the other one gone with only a part of it come */
	psp_half(1, true, false);
	unlink(in(part, "DATA.BIN"));
	put(in(dir, ".stignore"), "// held: waits here for the other devices\n" PSP_WAIT "// held: end\n*.zyperos-new\n" MORE);
	psp_play();
	CHECK(strstr(text_of(in(dir, ".stignore")), PSP_LINE), "a part of it here as a game starts: held again, as a whole");
	syncd_game_end("PSP");
	stop();
	/* The same with nothing of the other one come: this one's back, from the
	 * newest of its older copies, by one rename; the second time the end
	 * went while its files got their names there */
	for (k = 0; k < 2; k++) {
		char cmd[3000];

		psp_half(1, true, true);
		cmdf(cmd, sizeof cmd, "cd '%s' && for t in 20250101-000000 20260101-000000; do "
		         "mkdir -p \".stversions/PART[1] $t/SAVEDATA/PART[1]\"; done && "
		         "printf old > '.stversions/PART[1] 20250101-000000/SAVEDATA/PART[1]/DATA~20250101-000000.BIN' && "
		         "cd 'SAVEDATA/PART[1]' && for f in PARAM.SFO DATA.BIN ICON0.PNG; do mv $f "
		         "\"../../.stversions/PART[1] 20260101-000000/SAVEDATA/PART[1]/$([ $f = '%s' ] && echo $f || "
		         "echo ${f%%.*}~20260101-000000.${f#*.})\"; done && rm -f *",
		         dir, k ? "DATA.BIN" : "");
		CHECK(!system(cmd), "set up (%d)", k);
		put(in(dir, ".stignore"), "// held: waits here for the other devices\n" PSP_WAIT "// held: end\n*.zyperos-new\n" MORE);
		psp_play();
		CHECK(strstr(text_of(in(dir, ".stignore")), PSP_LINE) && !strcmp(text_of(in(part, "DATA.BIN")), "short") &&
		      psp_count(part, "") == 5, "none of it here as a game starts: this one's back, and held (%d)", k);
		syncd_game_end("PSP");
		stop();
	}
	/* What the devices share: a save not whole there is not taken for a whole
	 * one, and this one's goes only for a whole one */
	{
		syncpsp_file f[2] = { { "PARAM.SFO", 20, 1000 }, { "DATA.BIN", 9, 999 } };
		char cmd[1500];

		psp_half(1, true, false);
		stop();
		CHECK(syncpsp_let(dir, "SAVEDATA/PART[1]/", false, f, 2, true, false) == SYNCPSP_STAYS && psp_count(part, "") == 5,
		      "the shared data older than its PARAM.SFO: held on, nothing moved");
		/* it ended while this one's files moved */
		cmdf(cmd, sizeof cmd, "cd '%s' && mkdir -p '.stversions/PART[1] part/SAVEDATA/PART[1]' && mv 'SAVEDATA/PART[1]/ICON0.PNG' "
		         "\".stversions/PART[1] part/SAVEDATA/PART[1]/ICON0~$(date +%%Y%%m%%d-%%H%%M%%S).PNG\"", dir);
		CHECK(!system(cmd), "set up");
		f[1].mtime = 1000;
		CHECK(syncpsp_let(dir, "SAVEDATA/PART[1]/", false, f, 2, true, false) == SYNCPSP_COMES && psp_older("") == 3 &&
		      psp_count(part, "") == 2, "a whole one there: this one's, all three files, in one older copy");
		/* nothing here any more, and no older copy to end: one that is empty would hide it */
		CHECK(syncpsp_let(dir, "SAVEDATA/PART[1]/", false, f, 2, true, false) == SYNCPSP_COMES && psp_older("") == 3 &&
		      psp_folders() == 1, "nothing of it left here: no second folder: %d", psp_folders());
		/* Beside a version of each that Syncthing made ten minutes before */
		cmdf(cmd, sizeof cmd, "cd '%s/.stversions' && mkdir -p 'SAVEDATA/PART[1]' && t=$(date -r $(($(date +%%s) - 600)) "
		         "+%%Y%%m%%d-%%H%%M%%S 2>/dev/null || date -d @$(($(date +%%s) - 600)) +%%Y%%m%%d-%%H%%M%%S) && "
		         "for f in PARAM~$t.SFO DATA~$t.BIN ICON0~$t.PNG; do echo x > \"SAVEDATA/PART[1]/$f\"; done", dir);
		CHECK(!system(cmd), "set up");
		for (k = 0; k < SYNCTHIN_TIMES; k++) {
			syncthin(dir, SYNCTHIN_AT[k]);
			CHECK(psp_older("") == 3, "all three there %ld seconds later: %d", SYNCTHIN_AT[k], psp_older(""));
		}
		syncthin(dir, SYNCFOLDERS_KEEP_S + 60);
		CHECK(!psp_older(""), "and none past the 30 days");
	}
	/* A note that says a game was open and not which */
	psp_half(1, true, false);
	stop();
	put(in(dir, ".stignore"), "*.zyperos-new\n" MORE);
	put(in(user, "sync/open-game"), "");
	boot();
	CHECK(looked("LOOK HELD SAVEDATA/PART[1]/DATA.BIN") && !looked("LOOK HELD SAVEDATA/WHOLE"),
	      "a note that says no game: a save not whole is held, a whole one not");
	stop();
	psp = 0;
}

static void check_three(void)
{
	/* A second device paired, off since: what no list has stays held, a name
	 * and a whole folder's lines, and what the first one has comes */
	int k;

	third = 1;
	db_set_str(db_dev(), "sync.trusted", OTHER "," THIRD);
	for (k = 0; k < 2; k++) {
		fresh();
		boot();
		world("", false);
		not_written();
		if (k) put(in(user, "sync/open-game"), "");
		boot();
		ticks(2000);
		CHECK(looked("LOOK HELD Gold [!].srm") && !looked(GOLD_DELETE) && !looked("LOOK BACK"), "one is off: held (%d)", k);
		play();
		put(in(saves, "Gold [!].srm"), "from the start");
		syncd_game_end(GBC);
		ticks(1500);
		stop();
		boot();
		CHECK(looked("LOOK HELD Gold [!].srm"), "and what is made meanwhile too (%d)", k);
		stop();
		fresh();
		boot();
		not_written();
		if (k) put(in(user, "sync/open-game"), "");
		boot();
		CHECK(until("LOOK BACK Gold [!].srm"), "the one that is on has it: it comes (%d)", k);
		ticks(1000);
		CHECK(!strcmp(text_of(in(saves, "Gold [!].srm")), "gold") && !looked("LOOK DELETE"), "under its name (%d)", k);
		stop();
	}
	/* How long the one that is off counts: nobody else has the save */
	{
		static const struct { long long ago; bool away, held; const char *what; } SEEN[] = {
			{ 29 * 86400, false, true, "seen 29 days ago: held" },
			{ 31 * 86400, false, false, "seen 31 days ago: waited for no more" },
			{ 31 * 86400, true, true, "31 days, and nothing connected: the clock may be wrong, held" },
			{ -40 * 86400, false, true, "seen after now: as seen now, held" },
			{ NEVER, false, true, "never seen: held" },
		};

		for (k = 0; k < (int)(sizeof SEEN / sizeof *SEEN); k++) {
			third_seen = SEEN[k].ago;
			fresh();
			boot();
			world("", SEEN[k].away);
			not_written();
			boot();
			ticks(1500);
			CHECK(!strstr(text_of(in(saves, ".stignore")), "Gold") == !SEEN[k].held, "%s", SEEN[k].what);
			CHECK(waited_for() == SEEN[k].held, "its row says so (%s)", SEEN[k].what);
			CHECK(!looked(GOLD_DELETE), "and nothing is said of it (%s)", SEEN[k].what);
			stop();
		}
		third_seen = 3600;
	}
	/* That one on too: known now that nobody has it */
	third = 2;
	fresh();
	boot();
	world("", false);
	not_written();
	boot();
	ticks(1500);
	CHECK(!strstr(text_of(in(saves, ".stignore")), "Gold"), "every one's list in, and nobody has it: let go of");
	stop();
	/* Taken out by the player, with no start and no game after it: the one of
	 * two that was off, then the only one */
	for (k = 0; k < 2; k++) {
		third = k ? 0 : 1;
		db_set_str(db_dev(), "sync.trusted", k ? OTHER : OTHER "," THIRD);
		fresh();
		boot();
		world("", k == 1);
		not_written();
		boot();
		ticks(1500);
		CHECK(strstr(text_of(in(saves, ".stignore")), "Gold"), "one is off: held (%d)", k);
		syncd_device_remove(k ? OTHER : THIRD);
		ticks(2500);
		CHECK(!strstr(text_of(in(saves, ".stignore")), "Gold"), "that one taken out: let go of (%d)", k);
		stop();
	}
	third = 0;
	db_set_str(db_dev(), "sync.trusted", OTHER);
}

static void check_offline(void)
{
	synchold_names n;

	/* Such a game of Gold, then games with no network: another one, its note after
	 * Gold's; what Gold waits for is still held once Sync starts */
	fresh();
	boot();
	not_written();
	boot_off();
	syncd_game_note(GBC, "Blue", GBC "/Blue.gbc");
	syncd_game_begin();
	put(in(saves, "Blue.srm"), "blue 2");
	syncd_game_end(GBC);
	until("LOOKED zyperos-states");
	CHECK(looked("LOOK HELD Gold [!].srm") && !looked("LOOK DELETE"), "another game played before Sync started: held");
	CHECK(until("LOOK BACK Gold [!].srm"), "and it comes back");
	ticks(1000);
	CHECK(!strcmp(text_of(in(saves, "Gold [!].srm")), "gold"), "the other's save");
	CHECK(!strcmp(text_of(in(saves, "Blue.srm")), "blue 2"), "and the game played keeps its own");
	stop();

	/* Gold itself, from the start: held, then kept beside the other's */
	fresh();
	boot();
	not_written();
	boot_off();
	play();
	put(in(saves, "Gold [!].srm"), "from the start");
	syncd_game_end(GBC);
	until("LOOKED zyperos-states");
	CHECK(looked("LOOK HELD Gold [!].srm"), "the game itself played before Sync started: held");
	CHECK(until("LOOK BACK Gold [!].srm"), "until the other's list is in");
	ticks(1000);
	CHECK(!strcmp(text_of(in(saves, "Gold [!].srm")), "gold") && copy_with("from the start"), "then both kept");
	stop();

	/* Gold's could not be held: its note is not written over */
	fresh();
	boot();
	not_written();
	mkdir(in(saves, ".stignore.zyperos-new"), 0755);
	boot_off();
	syncd_game_note(GBC, "Blue", GBC "/Blue.gbc");
	syncd_game_begin();
	rmdir(in(saves, ".stignore.zyperos-new"));
	CHECK(synchold_read(in(user, "sync/open-game"), &n) == SYNCHOLD_OPEN && !strcmp(n.b, "Gold [!]"), "still Gold's note");
	syncd_game_end(GBC);
	until("LOOKED zyperos-states");
	CHECK(looked("LOOK HELD Gold [!].srm") && !looked("LOOK DELETE"), "held once it can be");
	stop();

	/* A start that ended before Diatom had the game: shut again */
	fresh();
	boot();
	syncd_game_note(GBC, "Gold [!]", GBC "/Gold [!].gbc");
	syncd_game_end(GBC);
	CHECK(synchold_read(in(user, "sync/open-game"), &n) == SYNCHOLD_SHUT, "no Diatom: the note shut");
	stop();

	/* Sync comes to start between a game's note and its start */
	fresh();
	boot_off();
	syncd_game_note(GBC, "Gold [!]", GBC "/Gold [!].gbc");
	ticks(200);
	syncd_game_begin();
	CHECK(synchold_read(in(user, "sync/open-game"), &n) == SYNCHOLD_OPEN, "the note of the game that starts stays open");
	syncd_game_end(GBC);
	stop();
}

static void check_playing(void)
{
	/* The hold being let go of as the game starts: the game has its save as
	 * it was, and what was made apart is asked of after */
	fresh();
	boot();
	world("gold", true);
	not_written();
	boot();
	play();
	put(in(saves, "Gold [!].srm"), "from the start");
	syncd_game_end(GBC);
	stop();
	slow = 1;
	world("gold", false);
	boot();
	CHECK(until("FILE Gold [!].srm"), "being compared");
	play();
	/* past the two seconds an answer is waited for (STAPI_WAIT_MS) */
	usleep(3000000);
	CHECK(!strcmp(text_of(in(saves, "Gold [!].srm")), "from the start") && !copy_with("from the start"),
	      "a game's save is not moved under it");
	CHECK(strstr(text_of(in(saves, ".stignore")), "Gold \\[!\\].srm\n"), "and is still held");
	put(in(saves, "Gold [!].srm"), "played on");
	syncd_game_end(GBC);
	slow = 0;
	world("gold", false);
	CHECK(until("LOOK BACK Gold [!].srm"), "let go of after it");
	ticks(1000);
	CHECK(!strcmp(text_of(in(saves, "Gold [!].srm")), "gold") && copy_with("played on"), "both kept");
	stop();
}

static void check_spelling(void)
{
	/* Shared in another device's spelling (src/synccase.h) */
	fresh();
	gold = "GOLD [!]";
	world("gold", false);
	unlink(in(saves, "Gold [!].srm"));
	unlink(in(states, GBC "/Gold [!].gbc.auto.state"));
	put(in(saves, "GOLD [!].srm"), "gold");
	put(in(states, GBC "/GOLD [!].gbc.auto.state"), "gold state");
	boot();
	play();
	unlink(in(saves, "GOLD [!].srm"));
	unlink(in(states, GBC "/GOLD [!].gbc.auto.state"));
	stop();
	boot();
	CHECK(looked("LOOK HELD GOLD [!].srm") && !looked("LOOK DELETE"), "another device's spelling of it is held too");
	CHECK(until("LOOK BACK GOLD [!].srm") && until("LOOK BACK " GBC "/GOLD [!].gbc.auto.state"), "and comes back");
	ticks(1000);
	CHECK(!strcmp(text_of(in(saves, "GOLD [!].srm")), "gold"), "under the shared name");
	stop();
	gold = "Gold [!]";
}

static void check_note(void)
{
	/* A note that says no game: every save not there is held, the ones
	 * there are not */
	fresh();
	boot();
	not_written();
	put(in(user, "sync/open-game"), "");
	boot();
	CHECK(looked("LOOK HELD Gold [!].srm") && !looked("LOOK DELETE") && !looked("LOOK HELD Blue.srm"),
	      "a note of 0 bytes: what is not there is held");
	CHECK(until("LOOK BACK Gold [!].srm"), "and comes back");
	ticks(500);
	unlink(in(saves, "Blue.srm"));
	stop();
	boot();
	CHECK(looked("LOOK DELETE Blue.srm"), "a delete at the start after is one");
	stop();

	/* The same with the open game's save empty and no copy of it anywhere */
	fresh();
	world("", false);
	boot();
	play();
	put(in(saves, "Gold [!].srm"), "");
	stop();
	put(in(user, "sync/open-game"), "");
	boot();
	ticks(1500);
	CHECK(looked("LOOK HELD Gold [!].srm") && !looked("LOOK EMPTY"), "a note of 0 bytes: an empty save waits");
	stop();

	/* Off between the two renames of a name in another case: ended before
	 * the look, the file under its new name; and with the file under
	 * neither, both names held */
	{
		synchold_names n = { "", "Gold [!].srm", "GOLD [!].srm", 0 };

		snprintf(n.a, sizeof n.a, "%s", saves);
		fresh();
		boot();
		rename(in(saves, "Gold [!].srm"), in(saves, "GOLD [!].srm.zyperos-new"));
		CHECK(synchold_open(in(user, "sync/open-rename"), &n), "the rename's note");
		stop();
		boot();
		CHECK(!strcmp(text_of(in(saves, "GOLD [!].srm")), "gold") && !there(in(saves, "GOLD [!].srm.zyperos-new")),
		      "a rename that was begun is ended");
		stop();
		fresh();
		boot();
		unlink(in(saves, "Gold [!].srm"));
		synchold_open(in(user, "sync/open-rename"), &n);
		stop();
		boot();
		CHECK(looked("LOOK HELD Gold [!].srm") && !looked(GOLD_DELETE), "neither name there: held");
		stop();
	}

	/* A hold that cannot be written: Syncthing is not started at all, and the
	 * note is still open for the start after */
	fresh();
	boot();
	not_written();
	mkdir(in(saves, ".stignore.zyperos-new"), 0755);
	unlink(logpath);
	syncd_init("Pixel 2 7F2A", false, (const char *[]){ GBC }, NULL, 1);
	ticks(500);
	CHECK(!syncd_engine_pid() && syncd_failed() && !looked("LOOK"), "no hold, no look");
	{
		char v[96];

		syncd_value(v, sizeof v);
		CHECK(!strcmp(v, T(S_SYNC_VALUE_FOLDER_ERROR)) && syncd_trouble(NULL, NULL) == SYNCD_TROUBLE_FOLDER,
		      "and Sync's row says it: %s", v);
	}
	syncd_quit();
	rmdir(in(saves, ".stignore.zyperos-new"));
	boot();
	CHECK(looked("LOOK HELD Gold [!].srm") && !looked(GOLD_DELETE), "held at the next start");
	stop();

	/* Sync off: a game's start writes nothing */
	fresh();
	db_set_int(db_dev(), "sync.on", 0);
	syncd_init("Pixel 2 7F2A", false, NULL, NULL, 0);
	play();
	CHECK(!there(in(user, "sync/open-game")), "Sync off: no note");
	syncd_game_end(GBC);
	syncd_quit();
	db_set_int(db_dev(), "sync.on", 1);
}

/* The note's file after a write not brought to its end: each sector of it the old one
 * or the new one, by the bits of `mask` (16 sectors) */
static synchold_state torn(const char *path, const char *was, const char *is, unsigned mask, synchold_names *n)
{
	FILE *f = fopen(path, "wb");
	int i;

	for (i = 0; f && i < 16; i++) fwrite((mask >> i & 1 ? is : was) + i * 512, 1, 512, f);
	if (f) fclose(f);
	return synchold_read(path, n);
}

static void take(const char *path, char *b)
{
	FILE *f = fopen(path, "rb");

	memset(b, 0, SYNCHOLD_SLOT * 2);
	if (f && fread(b, 1, SYNCHOLD_SLOT * 2, f)) { }
	if (f) fclose(f);
}

static void check_torn(void)
{
	static char a[SYNCHOLD_SLOT * 2], b[SYNCHOLD_SLOT * 2], c[SYNCHOLD_SLOT * 2];
	static synchold_names n, long_name, got;
	const char *p = in(scratch, "note");
	unsigned m;
	int round, open_bad = 0, shut_bad = 0, k;
	char *held;

	/* A name over three sectors, so a write can end inside it */
	for (k = 0; k < 1000; k++) long_name.b[k] = (char)('a' + k % 26);
	snprintf(long_name.a, sizeof long_name.a, "%s", GBC);
	snprintf(n.a, sizeof n.a, "%s", GBC);
	snprintf(n.b, sizeof n.b, "Gold [!]");
	CHECK(synchold_read(p, &got) == SYNCHOLD_SHUT, "no note: nothing open");
	CHECK(synchold_make(p) && synchold_read(p, &got) == SYNCHOLD_SHUT, "a new one: nothing open");
	for (round = 0; round < 3; round++) {
		const synchold_names *w = round % 2 ? &n : &long_name;

		take(p, a);
		synchold_open(p, w);
		CHECK(synchold_read(p, &got) == SYNCHOLD_OPEN && !strcmp(got.b, w->b), "open, with its names");
		take(p, b);
		synchold_shut(p);
		CHECK(synchold_read(p, &got) == SYNCHOLD_SHUT, "and shut");
		take(p, c);
		for (m = 0; m < 1u << 16; m += 1) {
			synchold_state s;

			/* Only sectors that differ make another file */
			if (m % 257 && (m & (m + 1)) && ((~m & 0xffff) & ((~m & 0xffff) + 1))) continue;
			/* The write that opens: not said open under another name */
			s = torn(p, a, b, m, &got);
			open_bad += s == SYNCHOLD_OPEN && strcmp(got.b, w->b);
			/* The one that shuts: open as it was, shut, or no note; and never
			 * open under another name */
			s = torn(p, b, c, m, &got);
			shut_bad += s == SYNCHOLD_OPEN && strcmp(got.b, w->b);
			/* ended before its first sector: still open */
			if (!m) shut_bad += s != SYNCHOLD_OPEN;
		}
		torn(p, c, c, 0, &got);
	}
	CHECK(!open_bad && !shut_bad, "a write ended at any sector: %d and %d wrong", open_bad, shut_bad);
	/* No note, then shut: read as shut from then on */
	put(p, "part of a note");
	CHECK(synchold_read(p, &got) == SYNCHOLD_UNKNOWN, "a short one is no note");
	CHECK(synchold_shut(p) && synchold_read(p, &got) == SYNCHOLD_SHUT, "and whole again once shut");
	unlink(p);

	/* A name with a line break, another device's: never a line of its own */
	{
		static const char *const BAD[] = { "a\n!(?i)/Blue.srm", "a\r.srm", "a\n" };
		char *h;

		for (k = 0; k < 3; k++) {
			h = synchold_add(strdup("(?i)/*.srm\n"), BAD[k], k == 1);
			CHECK(!strcmp(h, "(?i)/*.srm\n"), "not added (%d)", k);
			h = synchold_keep(h, "(?i)/*.srm\n", &BAD[k], 1);
			CHECK(!strcmp(h, "(?i)/*.srm\n"), "nor let through (%d)", k);
			free(h);
		}
	}

	/* Lines of every length up to past the longest name's: each stays one,
	 * whole, and the one after it too */
	{
		static char was[2600], rel[2400], line[2600];
		int bad = 0;
		char *h;

		for (k = 2150; k < 2400; k++) {
			memset(was, 'a', (size_t)k);
			memcpy(was + k, "\n(?i)/Blue.srm\n", 16);
			h = synchold_keep(strdup("(?i)/Gold.srm\n"), was, NULL, 0);
			bad += strncmp(h, "(?i)/Gold.srm\n", 14) || strcmp(h + 14, was) || !synchold_holds(h, "Blue.srm");
			free(h);
		}
		CHECK(!bad, "a long line stays whole, and the next one its own: %d wrong", bad);
		/* The last line with no line break */
		h = synchold_keep(strdup(""), "(?i)/Blue.srm", NULL, 0);
		CHECK(!strcmp(h, "(?i)/Blue.srm\n"), "ended with one");
		free(h);
		/* A name is a line as a whole, or it is none */
		memset(rel, '[', sizeof rel - 1);
		CHECK(!synchold_line(rel, line, sizeof line) && !line[0], "a name that does not fit has no line");
		rel[SYNCHOLD_NAME - 1] = '\0';
		CHECK(synchold_line(rel, line, SYNCHOLD_NAME * 2 + 4) && strlen(line) == 5 + 2 * (SYNCHOLD_NAME - 1), "the longest name has one");
	}

	/* The hold's lines, the folder's own after them */
	held = synchold_add(strdup(""), "Gold [!].srm", false);
	{
		char *all = synchold_put("*.zyperos-new\n", held), *back = synchold_take(all), *none = synchold_put(all, "");

		CHECK(synchold_holds(held, "Gold [!].srm") && !synchold_holds(held, "Gold !.srm"), "its name alone");
		CHECK(!strcmp(back, held) && !strcmp(none, "*.zyperos-new\n"), "in and out again, the rest as it was");
		CHECK(synchold_holds(held, "GOLD [!].srm"), "in any case, as another device may spell it");
		held = synchold_add(held, "Gold [!].srm", true);
		CHECK(!synchold_holds(held, "Gold [!].srm") && synchold_waits(held, "Gold [!].srm"), "waited for: no longer held");
		free(all); free(back); free(none);
	}
	free(held);
}

int main(int argc, char **argv)
{
	char dev[500], lib[400], port[16], fake[4096];
	struct sockaddr_in a = { .sin_family = AF_INET };
	socklen_t al = sizeof a;
	int s;

	snprintf(scratch, sizeof scratch, "/tmp/zyperos-synchold-check-XXXXXX");
	if (!mkdtemp(scratch) || !realpath(argc > 1 ? argv[1] : "tools/sync-fake.py", fake)) return 2;
	snprintf(card, sizeof card, "%s/card", scratch);
	snprintf(shared, sizeof shared, "%s/.userdata/shared", card);
	snprintf(user, sizeof user, "%s/.userdata/pixel2", card);
	snprintf(saves, sizeof saves, "%s/Saves/" GBC, card);
	snprintf(states, sizeof states, "%s/.zyperos", shared);
	P_CARD = card;
	P_SHARED = shared;
	P_USERDATA = user;
	{
		char cmd[1000];

		cmdf(cmd, sizeof cmd, "mkdir -p '%s' '%s'", user, shared);
		if (system(cmd)) return 2;
	}
	snprintf(dev, sizeof dev, "%s/zyperos.db", user);
	snprintf(lib, sizeof lib, "%s/library.db", scratch);
	if (!db_init(dev, lib, NULL)) return 2;
	snprintf(logpath, sizeof logpath, "%s/fake.log", scratch);
	snprintf(worldpath, sizeof worldpath, "%s/world.json", scratch);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	s = socket(AF_INET, SOCK_STREAM, 0);
	if (bind(s, (struct sockaddr *)&a, sizeof a) || getsockname(s, (struct sockaddr *)&a, &al)) return 2;
	close(s);
	snprintf(port, sizeof port, "%d", ntohs(a.sin_port));
	setenv("ZYPEROS_SYNCTHING", fake, 1);
	setenv("ZYPEROS_SYNC_PORT", port, 1);
	setenv("ZYPEROS_SYNC_FAKE_LOG", logpath, 1);
	setenv("ZYPEROS_SYNC_FAKE_WORLD", worldpath, 1);
	db_set_int(db_dev(), "sync.on", 1);
	db_set_str(db_dev(), "sync.trusted", OTHER);

	/* `writers` after the fake, or `time`: those alone */
	if (argc > 2) {
		if (!strcmp(argv[2], "writers")) check_writers();
		else if (!strcmp(argv[2], "start")) check_start();
		else if (!strcmp(argv[2], "psp")) check_psp();
		else {
			check_ready();
			check_clock();
		}
		goto done;
	}
	check_torn();
	check_chk();
	check_cut();
	check_back();
	check_away();
	check_nowhere();
	check_writers();
	check_ready();
	check_clock();
	check_start();
	check_off();
	check_cores();
	check_psp();
	check_three();
	check_offline();
	check_playing();
	check_spelling();
	check_note();
done:
	{
		char cmd[300];

		cmdf(cmd, sizeof cmd, "rm -rf '%s'", scratch);
		if (!getenv("KEEP") && system(cmd)) { }
	}
	db_shutdown();
	if (failures) {
		fprintf(stderr, "synchold-check: %d of %d failed\n", failures, checks);
		return 1;
	}
	printf("synchold-check: %d checks passed\n", checks);
	return 0;
}
