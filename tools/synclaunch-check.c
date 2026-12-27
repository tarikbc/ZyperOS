/* SPDX-License-Identifier: GPL-3.0-only */
/* A game's start with Sync on (src/syncd.h's syncd_fetching), on this
 * computer, with tools/sync-fake.py standing in for Syncthing and every
 * REST answer of it ZYPEROS_SYNC_FAKE_REST_MS late, as a handheld's
 * Syncthing is slower than this computer's loopback:
 *
 *   - nothing on its way (the game's folders need nothing, every index
 *     counted, the confirmed device connected and its word in): the start
 *     answered at its first call, no request of its own to Syncthing, no
 *     wait at all; the same right after a game ends (its folders' scans
 *     put);
 *   - a connected device the folders are not shared with (a computer
 *     picked, not confirmed: Syncthing says "unknown" of each folder for
 *     it, for good) holds nothing;
 *   - a newer save of the game on the confirmed device: the start holds,
 *     saying from where; an index of it come in that the folder's summary
 *     has not counted yet holds too, and so does one whose first summary
 *     was begun before it (counting it, needing nothing yet); the device
 *     just connected, its word on the folders not in yet: the start asks it
 *     (Checking);
 *   - the save come: at once again;
 *   - the newer save waited for, then this one's own kept, made apart from
 *     it (neither version has the other's change): its conflict copy is on
 *     its way, so the start holds until it is on the card, then goes on;
 *     the Brick gone first, nothing holds; the save come with the Brick's
 *     change in it, nothing holds.
 *
 *   - a start asked while the folders of the game before are scanned, each
 *     scan slow: answered before they are all done, and the others asked
 *     after.
 *
 *   - a start that went on without the network (sync_before_game stops
 *     waiting for a Wi-Fi that does not join), a newer save on the Brick
 *     that this one had not heard of: the game's own save is untouched
 *     while it runs, its folder is scanned as the game ends, the next start
 *     holds for the Brick's, and both are there for Two Saves, each whole.
 *
 * Each start's wait and its requests are printed, for the numbers.
 *
 *   build-native/synclaunch-check tools/sync-fake.py */
#include "../src/atomic.h"
#include "../src/db.h"
#include "../src/spawn.h"
#include "../src/syncd.h"
#include "../src/wifi.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

const char *P_CARD, *P_SHARED, *P_USERDATA;
extern char **environ;

#define REST_MS "20"
#define PEER    "AIR6LPZ-7K4PTTV-UXQSMUU-CPQ5YWH-OEDFIIQ-JUG777G-2YQXXR5-YD6AWQR"
#define GAME    "Sonic the Hedgehog (USA, Europe)"
#define SAVE    GAME ".srm"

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

static char logpath[512], worldpath[512];
static syncd_facts facts = { .radio = true, .network = true, .battery = 80 };

/* The stand-in's requests so far, the events' own long waits left out;
 * with `own`, only the questions a start asks of a game's files (a file's
 * versions, a device's word on a folder), not Sync's other work */
static int requests(bool own)
{
	static char line[1 << 16];
	FILE *f = fopen(logpath, "r");
	int n = 0;

	if (!f) return 0;
	while (fgets(line, sizeof line, f))
		n += own ? !strncmp(line, "GET /rest/db/file?", 18) || !strncmp(line, "GET /rest/db/completion?folder=", 31)
		         : strncmp(line, "GET /rest/events", 16) && strncmp(line, "STARTED", 7);
	fclose(f);
	return n;
}

static bool log_has(const char *needle)
{
	static char line[1 << 16];
	FILE *f = fopen(logpath, "r");
	bool found = false;

	if (!f) return false;
	while (!found && fgets(line, sizeof line, f)) found = strstr(line, needle) != NULL;
	fclose(f);
	return found;
}

/* How many lines of the stand-in's log begin with `what` */
static int log_count(const char *what)
{
	static char line[1 << 16];
	FILE *f = fopen(logpath, "r");
	int n = 0;

	if (!f) return 0;
	while (fgets(line, sizeof line, f)) n += !strncmp(line, what, strlen(what));
	fclose(f);
	return n;
}

static void put_file(const char *path, const char *text)
{
	FILE *o = fopen(path, "w");

	if (o) { fputs(text, o); fclose(o); }
}

/* A process's state letter, as ps has it: 'T' stopped, '?' gone */
static char state_of(long pid)
{
	char cmd[64], out[16] = "?";
	FILE *f;

	snprintf(cmd, sizeof cmd, "ps -o state= -p %ld", pid);
	if ((f = popen(cmd, "r"))) {
		if (!fgets(out, sizeof out, f)) out[0] = '?';
		pclose(f);
	}
	return out[0];
}

/* The event that Sync's last question for events begins after: a greater
 * number says that it took the ones before */
static long told_at;

static long events_since(void)
{
	static char line[1 << 16];
	static const char ASK[] = "GET /rest/events?since=";
	FILE *f = fopen(logpath, "r");
	long n = 0;

	if (!f) return 0;
	while (fgets(line, sizeof line, f))
		if (!strncmp(line, ASK, sizeof ASK - 1)) n = atol(line + sizeof ASK - 1);
	fclose(f);
	return n;
}

/* The stand-in's world, replaced whole: it reads the file at every request
 * and every 20 ms while an events request waits, and a file truncated and
 * not written yet reads as no world at all (every device gone, then back) */
static void world(const char *json)
{
	FILE *o = atomic_open(worldpath, 0644);

	told_at = events_since();
	if (o) {
		fputs(json, o);
		atomic_commit(o, worldpath);
	}
}

/* The launcher's passes for `ms`, a frame apart */
static void pass(int ms)
{
	unsigned t0 = plat_now_ms();

	do {
		syncd_tick(&facts, plat_now_ms());
		usleep(16000);
	} while ((int)(plat_now_ms() - t0) < ms);
}

/* The same until Sync was told of the last change of the world: `ms` at
 * least, 10 s at the most */
static void told(int ms)
{
	unsigned t0 = plat_now_ms();

	pass(ms);
	while (events_since() <= told_at && plat_now_ms() - t0 < 10000) pass(30);
}

/* The launcher's passes until Sync has nothing more to ask: `ms` at least,
 * then on until no request went for 500 ms, 10 s at the most. A slow
 * computer has read what a start needs then, however long it took. */
static void quiet(int ms)
{
	unsigned t0 = plat_now_ms();
	int k = 0, had, now;

	pass(ms);
	for (had = requests(false); k < 5 && plat_now_ms() - t0 < 10000; had = now) {
		pass(100);
		now = requests(false);
		k = now == had ? k + 1 : 0;
	}
}

/* A start as src/sync_screen.c's sync_before_game makes it: asked, and
 * asked again a frame later while not answered (-1), the launcher's pass
 * between. Its answer, how long the start waited, how many times it was
 * not answered, and the requests Syncthing was given meanwhile. A start
 * that holds (an answer of 1 to 3) ends there: the loading picture would
 * show. */
typedef struct {
	int answer, unanswered, requests, asks;
	unsigned ms;
	char from[SYNCD_NAME];
} start;

static start start_game(const char *what)
{
	start s;
	unsigned t0;
	int r0, a0, pct;

	memset(&s, 0, sizeof s);
	r0 = requests(false);
	a0 = requests(true);
	t0 = plat_now_ms();
	while ((s.answer = syncd_fetching("Genesis", GAME, GAME ".zip", "", s.from, sizeof s.from, &pct)) < 0 &&
	       plat_now_ms() - t0 < 10000) {
		s.unanswered++;
		syncd_tick(&facts, plat_now_ms());
		usleep(16000);
	}
	s.ms = plat_now_ms() - t0;
	s.requests = requests(false) - r0;
	s.asks = requests(true) - a0;
	syncd_fetch_done();
	printf("synclaunch-check: %-38s answer %d after %4u ms, %2d frames unanswered, %2d requests (%2d of a game's files)\n",
	       what, s.answer, s.ms, s.unanswered, s.requests, s.asks);
	return s;
}

/* One start kept going (no syncd_fetch_done between), asked every frame with
 * the launcher's pass between, as sync_before_game asks: for `ms` at least,
 * and on until Sync has read the game's save again since (three questions of
 * it: a read already begun has one left at the most) and the answer is
 * `want`. The launcher sets no time for an answer, so neither does this: a
 * computer that stands still for a moment is no wrong answer. One that never
 * comes ends after 10 s, as in start_game, and the last answer is given. */
static int keep_asking(int ms, int want, char *from, size_t fn)
{
	static const char OF_SAVE[] = "GET /rest/db/file?folder=zyperos-saves-genesis";
	unsigned t0 = plat_now_ms(), t;
	int answer, pct, had = log_count(OF_SAVE);

	do {
		answer = syncd_fetching("Genesis", GAME, GAME ".zip", "", from, fn, &pct);
		syncd_tick(&facts, plat_now_ms());
		usleep(16000);
		t = plat_now_ms() - t0;
	} while ((int)t < ms || (t < 10000 && (answer != want || log_count(OF_SAVE) < had + 3)));
	return answer;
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

#define PEER_WORLD "\"share_states\": true, \"devices\": [{\"deviceID\": \"" PEER "\", \"name\": \"Brick 0C11\"}]"

int main(int argc, char **argv)
{
	char scratch[256], card[300], shared[300], user[300], p[2048], port[16], fake[4096];
	const char *systems[] = { "Genesis" }, *cores[] = { "genesis_plus_gx" };
	start s;
	int i;

	snprintf(scratch, sizeof scratch, "/tmp/zyperos-synclaunch-check-XXXXXX");
	if (!mkdtemp(scratch)) return 2;
	snprintf(card, sizeof card, "%s/card", scratch);
	snprintf(shared, sizeof shared, "%s/card/.userdata/shared", scratch);
	snprintf(user, sizeof user, "%s/card/.userdata/pixel2", scratch);
	snprintf(p, sizeof p, "mkdir -p '%s' '%s' '%s/Saves/Genesis' '%s/Roms/Genesis' '%s/.zyperos/Genesis'", shared,
	         user, card, card, shared);
	if (system(p)) return 2;
	snprintf(p, sizeof p, "%s/Saves/Genesis/%s", card, SAVE);
	{
		FILE *o = fopen(p, "w");

		if (o) { fputs("the save here", o); fclose(o); }
	}
	P_CARD = card;
	P_SHARED = shared;
	P_USERDATA = user;
	{
		char dev[400], lib[400];

		snprintf(dev, sizeof dev, "%s/zyperos.db", user);
		snprintf(lib, sizeof lib, "%s/library.db", scratch);
		if (!db_init(dev, lib, NULL)) return 2;
	}
	/* Sync on, a Brick confirmed */
	db_set_int(db_dev(), "sync.on", 1);
	db_set_str(db_dev(), "sync.trusted", PEER);
	snprintf(logpath, sizeof logpath, "%s/fake.log", scratch);
	snprintf(worldpath, sizeof worldpath, "%s/world.json", scratch);
	snprintf(port, sizeof port, "%d", free_port());
	if (!realpath(argc > 1 ? argv[1] : "tools/sync-fake.py", fake)) return 2;
	setenv("ZYPEROS_SYNCTHING", fake, 1);
	setenv("ZYPEROS_SYNC_PORT", port, 1);
	setenv("ZYPEROS_SYNC_FAKE_LOG", logpath, 1);
	setenv("ZYPEROS_SYNC_FAKE_WORLD", worldpath, 1);
	setenv("ZYPEROS_SYNC_FAKE_REST_MS", REST_MS, 1);
	/* The Brick connected; the stand-in's other device (a computer picked
	 * and never confirmed) connected too, nothing shared with it */
	world("{" PEER_WORLD ", \"connected\": [\"" PEER "\"]}");
	syncd_init("Pixel 2 7F2A", false, systems, cores, 1);
	for (i = 0; i < 300 && !(syncd_ready() && log_has("PUT /rest/config/folders")); i++) pass(20);
	CHECK(syncd_ready(), "Syncthing up and its folders sent");
	/* Sync's thread reads what a start needs once, then follows the events */
	quiet(1500);

	s = start_game("nothing on its way");
	CHECK(s.answer == 0, "nothing on its way: the game starts (answer %d, from \"%s\"): a connected device the folders "
	      "are not shared with holds nothing", s.answer, s.from);
	CHECK(!s.unanswered && !s.asks && s.ms < 16,
	      "and at once: answered at the first ask, no request of its own (%d), no wait (%u ms)", s.asks, s.ms);

	/* Right after a game: its folders' scans are put as it ends */
	syncd_game_begin();
	pass(100);
	syncd_game_end("Genesis");
	s = start_game("nothing on its way, right after a game");
	CHECK(s.answer == 0 && !s.unanswered && s.ms < 16,
	      "right after a game too: at once (answer %d, %u ms, %d frames unanswered)", s.answer, s.ms, s.unanswered);
	pass(500);

	/* A newer save of the game on the Brick */
	world("{" PEER_WORLD ", \"connected\": [\"" PEER "\"], \"incoming\": {\"folder\": \"zyperos-saves-genesis\","
	      " \"file\": \"" SAVE "\", \"from\": \"" PEER "\", \"seq\": 7}}");
	told(300);
	s = start_game("a newer save on the Brick");
	CHECK(s.answer == 1 && !strcmp(s.from, "Brick 0C11"), "a newer save on its way: the start holds for it, from the "
	      "Brick (answer %d, from \"%s\")", s.answer, s.from);

	/* Its index in, the folder's summary not counting it yet */
	world("{" PEER_WORLD ", \"connected\": [\"" PEER "\"], \"incoming\": {\"folder\": \"zyperos-saves-genesis\","
	      " \"file\": \"" SAVE "\", \"from\": \"" PEER "\", \"seq\": 9, \"counted\": 8}}");
	told(300);
	s = start_game("an index in, not counted yet");
	CHECK(s.answer == 1, "an index come in that the summary has not counted: the start asks, and holds (answer %d)",
	      s.answer);

	/* A summary begun before the index came and said after it: it counts
	 * the index and needs nothing yet. Only a summary begun after it is
	 * believed (the next one, or Syncthing asked) */
	world("{" PEER_WORLD ", \"connected\": [\"" PEER "\"], \"incoming\": {\"folder\": \"zyperos-saves-genesis\","
	      " \"file\": \"" SAVE "\", \"from\": \"" PEER "\", \"seq\": 11, \"racy\": true}}");
	told(300);
	s = start_game("a summary begun before the index");
	CHECK(s.answer == 1, "a summary begun before the index came, needing nothing: not believed, the start holds "
	      "(answer %d)", s.answer);

	/* The save came */
	world("{" PEER_WORLD ", \"connected\": [\"" PEER "\"]}");
	told(300);
	quiet(0);
	s = start_game("the save came");
	CHECK(s.answer == 0 && !s.unanswered && !s.asks, "the save came: at once again (answer %d, %u ms, %d requests)",
	      s.answer, s.ms, s.asks);

	/* The Brick goes, and connects again: its word on the folders not in */
	world("{" PEER_WORLD "}");
	told(300);
	world("{" PEER_WORLD ", \"connected\": [\"" PEER "\"], \"cc_pending\": [\"" PEER "\"]}");
	told(300);
	s = start_game("the Brick just connected");
	CHECK(s.answer == 2 && !strcmp(s.from, "Brick 0C11"),
	      "just connected, its word not in: the start asks it (Checking Brick 0C11), answer %d from \"%s\"", s.answer,
	      s.from);
	world("{" PEER_WORLD ", \"connected\": [\"" PEER "\"]}");
	told(300);
	quiet(0);
	s = start_game("its word in");
	CHECK(s.answer == 0 && !s.unanswered, "its word in: at once (answer %d, %u ms)", s.answer, s.ms);

	/* A game ended and each of its folders' scans is slow (a card with many
	 * files): a start asked in the middle of the first one is answered from
	 * the game's own files, with the other scans still to come; none of them
	 * is left out for it */
	{
		int scans = log_count("POST /rest/db/scan?folder="), k;

		syncd_game_begin();
		world("{" PEER_WORLD ", \"scan_ms\": 2500, \"connected\": [\"" PEER "\"], \"incoming\": {\"folder\":"
		      " \"zyperos-saves-genesis\", \"file\": \"" SAVE "\", \"from\": \"" PEER "\", \"seq\": 12}}");
		syncd_game_end("Genesis");
		for (k = 0; k < 300 && log_count("POST /rest/db/scan?folder=") <= scans; k++) pass(30);
		told(0);
		s = start_game("asked in the middle of a slow scan");
		CHECK(s.answer == 1 && !strcmp(s.from, "Brick 0C11"), "in the middle of a slow scan: the start holds for the "
		      "Brick's save (answer %d)", s.answer);
		CHECK(log_count("POST /rest/db/scan?folder=") < scans + 4, "answered while folders are scanned, not after "
		      "all of them (%d of 4 begun)", log_count("POST /rest/db/scan?folder=") - scans);
		for (k = 0; k < 300 && log_count("POST /rest/db/scan?folder=") < scans + 4; k++) pass(30);
		CHECK(log_count("POST /rest/db/scan?folder=") >= scans + 4, "the scans left are asked after it (%d of 4)",
		      log_count("POST /rest/db/scan?folder=") - scans);
		world("{" PEER_WORLD ", \"connected\": [\"" PEER "\"]}");
		told(300);
		quiet(0);
	}

	/* The newer save waited for, then this one's own changed apart from it
	 * (Syncthing kept this one's under the game's name): its conflict copy
	 * is on its way from the Brick, and the start holds until it is on the
	 * card, then goes on (Two Saves asks there) */
	{
		char from[SYNCD_NAME] = "", copy[1200];
		int answer;

		world("{" PEER_WORLD ", \"connected\": [\"" PEER "\"], \"incoming\": {\"folder\": \"zyperos-saves-genesis\","
		      " \"file\": \"" SAVE "\", \"from\": \"" PEER "\", \"seq\": 13}}");
		told(300);
		answer = keep_asking(400, 1, from, sizeof from);
		CHECK(answer == 1, "a newer save on the Brick: the start holds (answer %d)", answer);
		world("{" PEER_WORLD ", \"connected\": [\"" PEER "\"], \"kept\": {\"folder\": \"zyperos-saves-genesis\","
		      " \"file\": \"" SAVE "\", \"version\": [{\"id\": \"A\", \"value\": 2}]}}");
		answer = keep_asking(800, 1, from, sizeof from);
		printf("synclaunch-check: %-38s answer %d from \"%s\"\n", "this one's own kept, made apart", answer, from);
		CHECK(answer == 1 && !strcmp(from, "Brick 0C11"), "this one's own save kept, made apart from the Brick's: "
		      "its conflict copy is on its way, the start holds for it (answer %d, from \"%s\")", answer, from);
		snprintf(copy, sizeof copy, "%s/Saves/Genesis/%s.sync-conflict-20261218-101857-BBBBBBB.srm", card, GAME);
		{
			FILE *o = fopen(copy, "w");

			if (o) { fputs("the Brick's save", o); fclose(o); }
		}
		answer = keep_asking(800, 0, from, sizeof from);
		printf("synclaunch-check: %-38s answer %d\n", "its conflict copy on the card", answer);
		CHECK(answer == 0, "its conflict copy on the card: the start goes on, Two Saves asks (answer %d)", answer);
		syncd_fetch_done();
		remove(copy);

		/* The same, the Brick gone before its copy came: nothing more can
		 * come, so the start does not hold */
		world("{" PEER_WORLD ", \"connected\": [\"" PEER "\"], \"incoming\": {\"folder\": \"zyperos-saves-genesis\","
		      " \"file\": \"" SAVE "\", \"from\": \"" PEER "\", \"seq\": 15}}");
		told(300);
		answer = keep_asking(400, 1, from, sizeof from);
		CHECK(answer == 1, "a newer save on the Brick again: the start holds (answer %d)", answer);
		world("{" PEER_WORLD ", \"kept\": {\"folder\": \"zyperos-saves-genesis\", \"file\": \"" SAVE "\","
		      " \"version\": [{\"id\": \"A\", \"value\": 3}]}}");
		told(300);
		answer = keep_asking(800, 0, from, sizeof from);
		printf("synclaunch-check: %-38s answer %d\n", "made apart, the Brick gone", answer);
		CHECK(answer == 0, "made apart, the Brick gone: nothing can come, the start goes on (answer %d)", answer);
		syncd_fetch_done();

		/* The newer save came (this one's version has the Brick's): no
		 * conflict, at once */
		world("{" PEER_WORLD ", \"connected\": [\"" PEER "\"], \"incoming\": {\"folder\": \"zyperos-saves-genesis\","
		      " \"file\": \"" SAVE "\", \"from\": \"" PEER "\", \"seq\": 17}}");
		told(300);
		answer = keep_asking(400, 1, from, sizeof from);
		CHECK(answer == 1, "a newer save on the Brick, a third time: the start holds (answer %d)", answer);
		world("{" PEER_WORLD ", \"connected\": [\"" PEER "\"], \"kept\": {\"folder\": \"zyperos-saves-genesis\","
		      " \"file\": \"" SAVE "\", \"version\": [{\"id\": \"A\", \"value\": 1}, {\"id\": \"B\", \"value\": 2}]}}");
		answer = keep_asking(800, 0, from, sizeof from);
		printf("synclaunch-check: %-38s answer %d\n", "the newer save came", answer);
		CHECK(answer == 0, "the Brick's save came (this one's version has its change): the start goes on (answer %d)",
		      answer);
		syncd_fetch_done();
	}

	/* The start went on without the network, and the game saved. The
	 * Brick's newer save comes after it: two saves, never one over the
	 * other. Syncthing itself puts a file it did not scan yet aside as a
	 * conflict, or waits for its scan (folder_sendrecv.go, performFinish) */
	{
		char from[SYNCD_NAME] = "", save[1200], copy[1200], got[2][64] = { "", "" };
		syncd_conflict two[2];
		int answer, scans, k;

		snprintf(save, sizeof save, "%s/Saves/Genesis/%s", card, SAVE);
		snprintf(copy, sizeof copy, "%s/Saves/Genesis/%s.sync-conflict-20261218-111857-BBBBBBB.srm", card, GAME);
		world("{" PEER_WORLD "}");
		told(300);
		s = start_game("the network away");
		CHECK(s.answer == 0, "the network away: the game starts with the save here (answer %d)", s.answer);
		scans = log_count("POST /rest/db/scan?folder=zyperos-saves-genesis");
		syncd_game_begin();
		put_file(save, "played without the network");
		/* The network back in the middle of the game, the Brick's save with it */
		world("{" PEER_WORLD ", \"connected\": [\"" PEER "\"], \"incoming\": {\"folder\": \"zyperos-saves-genesis\","
		      " \"file\": \"" SAVE "\", \"from\": \"" PEER "\", \"seq\": 19}}");
		pass(500);
		CHECK(state_of(syncd_engine_pid()) == 'T', "the network back in the game: Syncthing stays stopped, the save its own");
		syncd_game_end("Genesis");
		pass(700);
		for (k = 0; k < 300 && log_count("POST /rest/db/scan?folder=zyperos-saves-genesis") <= scans; k++) pass(30);
		CHECK(log_count("POST /rest/db/scan?folder=zyperos-saves-genesis") > scans,
		      "the game ended: its save's folder scanned, so Syncthing knows that this one changed it");
		answer = keep_asking(400, 1, from, sizeof from);
		CHECK(answer == 1 && !strcmp(from, "Brick 0C11"), "the next start holds for the Brick's save (answer %d)", answer);
		world("{" PEER_WORLD ", \"connected\": [\"" PEER "\"], \"kept\": {\"folder\": \"zyperos-saves-genesis\","
		      " \"file\": \"" SAVE "\", \"version\": [{\"id\": \"A\", \"value\": 4}]}}");
		answer = keep_asking(800, 1, from, sizeof from);
		CHECK(answer == 1, "made apart: it holds until the other is on the card (answer %d)", answer);
		put_file(copy, "the Brick's newer save");
		answer = keep_asking(800, 0, from, sizeof from);
		CHECK(answer == 0, "both on the card: the start goes on to Two Saves (answer %d)", answer);
		syncd_fetch_done();
		CHECK(syncd_conflict_find("Genesis", GAME, GAME ".zip", "MD", GAME ".zip", two),
		      "Two Saves: the start asks which one");
		for (k = 0; k < 2; k++) {
			char at[1200];
			FILE *o;

			snprintf(at, sizeof at, "%s/Saves/Genesis/%s", card, two[k].save);
			if ((o = fopen(at, "r"))) {
				if (!fgets(got[k], sizeof got[k], o)) got[k][0] = '\0';
				fclose(o);
			}
		}
		CHECK((!strcmp(got[0], "played without the network") && !strcmp(got[1], "the Brick's newer save")) ||
		      (!strcmp(got[1], "played without the network") && !strcmp(got[0], "the Brick's newer save")),
		      "both saves whole: \"%s\" and \"%s\"", got[0], got[1]);
		remove(copy);
	}

	syncd_quit();
	snprintf(p, sizeof p, "rm -rf '%s'", scratch);
	if (system(p)) { }
	db_shutdown();
	if (failures) {
		fprintf(stderr, "synclaunch-check: %d of %d failed\n", failures, checks);
		return 1;
	}
	printf("synclaunch-check: %d checks passed\n", checks);
	return 0;
}
