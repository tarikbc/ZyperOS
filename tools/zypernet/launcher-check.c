/* SPDX-License-Identifier: GPL-3.0-only */
/* Two real launcher sessions and brokers, using loopback and a scratch
 * library. Verify the handoff to Diatom without opening a display. */
#include "zypernet/launcher/session.h"
#include "multiplayer_flow.h"
#include "zypernet/hint.h"
#include "design.h"

#include <arpa/inet.h>
#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "launcher:%d: %s\n", __LINE__, #c); exit(1); } } while (0)
#define LOOP "127.0.0.1"
#define HOST "Pixel 2 7F2A"
#define GUEST "Brick 0C11"
#define PRINT "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f"
#define KEY "1234567890abcdef1234567890abcdef"

static char root[] = "/tmp/zn-launch.XXXXXX";
static char helper[128], cores[128], core[256], first[256], second[256];
static mp_session host = { .fd = -1 }, guest = { .fd = -1 };
static const struct {
	const char *tag, *name, *ext, *core;
} systems[] = {
	{ "NES", "nes", "nes", "fceumm" }, { "SFC", "snes", "sfc", "snes9x2010" },
	{ "GBA", "gba", "gba", "mgba_zypernet" }, { "GB", "gb", "gb", "gambatte" },
	{ "GBC", "gbc", "gbc", "gambatte" },
#ifdef __linux__
	{ "NDS", "nds", "nds", "dsperate_zypernet" },
	{ "N64", "n64", "z64", "parallel_n64" }
#endif
};
static const char *titles[] = { "First choice 星", "Second choice" };
enum pick { SAME, DIFFERENT, MISSING, WRONG_SYSTEM };
enum abort_at { PLAY, DISCOVERY, JOINED };

/* Stand in only for the installed executable location and port. The real
 * launcher chooses every other argument, including both selected paths. */
static int broker(int argc, char **argv)
{
	char *args[40];
	CHECK(argc + 3 <= (int)(sizeof args / sizeof args[0]));
	args[0] = getenv("ZN_TEST_EXECUTABLE");
	CHECK(args[0]);
	for (int i = 1; i < argc; i++) args[i] = argv[i];
	args[argc] = "--port";
	args[argc + 1] = getenv("ZN_TEST_PORT");
	args[argc + 2] = NULL;
	CHECK(args[argc + 1]);
	execv(args[0], args);
	return 127;
}

static void choose_port(void)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
	/* Discovery binds UDP on all interfaces. Check that same address,
	 * and keep the chosen port outside the ephemeral client range. */
	static unsigned offset;
	struct sockaddr_in all = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_ANY) };
	for (int i = 0; i < 64; i++) {
		unsigned number = 20000 + ((unsigned)getpid() * 73 + offset++) % 12000;
		a.sin_port = all.sin_port = htons((uint16_t)number);
		int tcp = socket(AF_INET, SOCK_STREAM, 0), udp = socket(AF_INET, SOCK_DGRAM, 0);
		CHECK(tcp >= 0 && udp >= 0);
		bool ok = !bind(tcp, (struct sockaddr *)&a, sizeof a) && !bind(udp, (struct sockaddr *)&all, sizeof all);
		close(udp);
		close(tcp);
		if (!ok) continue;
		char port[8];
		snprintf(port, sizeof port, "%u", number);
		CHECK(!setenv("ZN_TEST_PORT", port, 1));
		return;
	}
	CHECK(false);
}

static void cleanup(void)
{
	mp_end(&host);
	mp_end(&guest);
	if (*first) unlink(first);
	if (*second) unlink(second);
	if (*core) unlink(core);
	if (*helper) unlink(helper);
	if (*cores) rmdir(cores);
	rmdir(root);
}

static void stop(mp_session *s)
{
	char dir[sizeof s->dir];

	strcpy(dir, s->dir);
	CHECK(*dir);
	mp_end(s);
	CHECK(!s->pid && s->fd < 0 && !*s->dir);
	CHECK(access(dir, F_OK) == -1 && errno == ENOENT);
}

static void expect(mp_session *s, mp_stage target)
{
	/* Poll the launcher's socket, including EOF. A stage that one reading
	 * goes through is not seen: PEER, COPY and READY can come together. */
	for (int i = 0; s->stage != target && i < 512; i++) {
		struct pollfd p = { s->fd, POLLIN, 0 };
		if (s->stage == MP_ERROR || s->stage == MP_READY ||
		    (target != MP_ERROR && s->stage == MP_SEND)) break;
		CHECK(poll(&p, 1, 5000) == 1);
		mp_poll(s);
	}
	if (s->stage != target)
		fprintf(stderr, "launcher: %s at stage %d, expected %d (error %d)\n",
		        s->host ? "host" : "guest", s->stage, target, s->error);
	CHECK(s->stage == target);
}

static void expect_line(mp_session *s)
{
	struct pollfd p = { s->fd, POLLIN, 0 };
	CHECK(poll(&p, 1, 10000) == 1);
	mp_poll(s);
}

/* Same length, different final byte: the name and size cannot decide. */
static void fixture(const char *path, unsigned char last, bool create)
{
	static unsigned char bytes[32768] = { 'N', 'E', 'S', 0x1a }, got[sizeof bytes];
	FILE *f = fopen(path, create ? "wb" : "rb");
	CHECK(f);
	memcpy(bytes, strstr(path, ".z64") ? "\x80\x37\x12\x40" : "NES\x1a", 4);
	bytes[sizeof bytes - 1] = last;
	if (create) CHECK(fwrite(bytes, 1, sizeof bytes, f) == sizeof bytes);
	else {
		CHECK(fread(got, 1, sizeof got, f) == sizeof got && fgetc(f) == EOF && !ferror(f));
		CHECK(!memcmp(got, bytes, sizeof bytes));
	}
	CHECK(!fclose(f));
}

static void launch(mp_session *s, unsigned i, unsigned char last)
{
	mp_launch run;
	char game[160], sock[160];
	snprintf(game, sizeof game, "%s/game.%s", s->dir, systems[i].ext);
	snprintf(sock, sizeof sock, "%s/play.sock", s->dir);
	CHECK(mp_command(s, root, &run));
	CHECK(!strcmp(s->profile->tag, systems[i].tag) && !strcmp(s->profile->system, systems[i].name));
	CHECK(!strcmp(run.socket, sock) && !strcmp(run.game, game) && !strcmp(run.core, core));
	if (s->profile->transport == MP_RADIO) {
		fixture(game, last, false);
		return;
	}
	CHECK(!mp_accept(s));
	struct stat st;
	CHECK(!stat(sock, &st) && S_ISSOCK(st.st_mode));
	CHECK(!stat(game, &st) && S_ISREG(st.st_mode) && !(st.st_mode & 077));
	fixture(game, last, false);
}

/* A DS for a browser closes the game that runs, which is asked on a page of
 * its own once the phone is there. Another handheld asks nothing. */
static void restart_question(mp_session *s)
{
	mp_consent c = { .needed = true }, shelf = {0};
	CHECK(s->stage == MP_SEND);
	CHECK(!mp_ask_restart(&shelf, MP_SEND, true, true));
	for (int i = MP_WAIT; i <= MP_ERROR; i++)
		if (i != MP_SEND) CHECK(!mp_ask_restart(&c, (mp_stage)i, true, true));
	CHECK(c.needed && !c.drawn);
	/* The transition press and a press during opening do not count. */
	CHECK(mp_ask_restart(&c, MP_SEND, true, true) && c.needed);
	CHECK(mp_ask_restart(&c, MP_SEND, false, true) && c.needed);
	CHECK(mp_ask_restart(&c, MP_SEND, true, false) && c.needed);
	CHECK(mp_ask_restart(&c, MP_SEND, true, true) && !c.needed);
	CHECK(!mp_ask_restart(&c, MP_SEND, true, true));
	CHECK(s->stage == MP_SEND && !s->counting);
}

static const mp_route hosts = { .name = HOST }, joins = { .name = GUEST };

/* From both programs' start to both games' with no press: who is there, what
 * the game is, how far its copy is, and the launch. */
static void session(unsigned i, enum pick pick, enum abort_at leave)
{
	/* Alternate the ROM under the host cursor. Two different filenames
	 * with the same bytes need no copy. */
	const bool reverse = pick == DIFFERENT;
	const char *local = reverse ? second : first, *other = reverse ? first : second;
	const char *tag = systems[i].tag;
	const char *own = pick == MISSING ? NULL : other;
	mp_launch run;

	fixture(second, pick == SAME ? 1 : 2, true);
	choose_port();
	CHECK(mp_begin_indexed(&host, root, true, tag, local, LOOP, NULL, NULL, NULL, &hosts));
	if (leave == DISCOVERY) { stop(&host); return; }
	CHECK(mp_begin_indexed(&guest, root, false, own ? pick == WRONG_SYSTEM ? "SFC" : tag : NULL, own, LOOP, LOOP,
	                       NULL, NULL, &joins));
	CHECK(!mp_command(&guest, root, &run) && !mp_command(&host, root, &run));
	CHECK(!mp_accept(&guest) && !mp_accept(&host));
	if (leave == JOINED) {
		/* B on one of them, wherever the other one is by then */
		while (!*guest.other) expect_line(&guest);
		stop(&host);
		expect(&guest, MP_ERROR);
		CHECK(guest.error == MP_NETWORK);
		stop(&guest);
		return;
	}
	mp_session *both[] = { &host, &guest };
	for (int k = 0; k < 2; k++) {
		mp_session *s = both[k];
		unsigned at = 0;
		bool game = false;
		while (s->stage != MP_READY) {
			expect_line(s);
			CHECK(s->stage != MP_ERROR && !mp_accept(s));
			/* The host's game with its system, before the first byte of it */
			if (*s->other && !s->host && !game) {
				game = true;
				CHECK(!strcmp(s->title, titles[reverse]) && s->profile == mp_system(tag));
			}
			if (s->stage == MP_TRANSFER) {
				CHECK(s->bytes == 32768 && s->copied >= at && s->copied <= s->bytes);
				at = s->copied;
			}
		}
		CHECK(s->copied == (pick == SAME ? 0 : 32768u) && s->copied == s->bytes);
		CHECK(!strcmp(s->other, k ? HOST : GUEST) && !s->version && !*s->code);
	}
	CHECK(!strcmp(guest.title, titles[reverse]) && guest.profile == mp_system(tag));
	/* A DS guest with the same game plays its own, from its own save. Every
	 * other match is a temporary one, whoever has the game. */
	CHECK(host.own == MP_OWN && guest.own == (pick == SAME && guest.profile->transport == MP_RADIO ? MP_OWN : MP_COPY));
	CHECK(strcmp(guest.dir, host.dir));
	launch(&host, i, reverse ? 2 : 1);
	launch(&guest, i, reverse ? 2 : 1);
	stop(&guest);
	stop(&host);
	fixture(first, 1, false);
	fixture(second, pick == SAME ? 1 : 2, false);
}

/* The launcher's own list. The program takes no path with a link in it, and a
 * computer's /tmp can be one. */
static char listed[PATH_MAX];
static bool list(void *ctx, int fd)
{
	char rows[PATH_MAX + 256];
	CHECK(realpath(second, listed));
	const int n = snprintf(rows, sizeof rows, "%s\t%s/none\n%s\t%s\n", (const char *)ctx, root, (const char *)ctx, listed);
	return write(fd, rows, (size_t)n) == n;
}

static void up_to(mp_session *s, mp_stage target)
{
	while (s->stage != target) {
		expect_line(s);
		CHECK(s->stage != MP_ERROR);
	}
}

/* The link goes and is there again, as each launcher sees of its own way. On the cable
 * the two games have a new end of a connection after it. In the program it is the one from before. */
static void breaks(bool direct)
{
	mp_session *both[] = { &host, &guest };
	char word[8];

	for (int i = 0; i < 2; i++) CHECK(mp_linked(both[i]) && !mp_linked(both[i]));
	while (mp_away(&host) || mp_away(&guest)) usleep(1000);
	for (int i = 0; i < 2; i++) mp_tell_way(both[i], NULL, "");
	for (int i = 0; i < 2; i++) {
		while (!mp_away(both[i])) expect_line(both[i]);
		CHECK(!mp_linked(both[i]) && mp_away_left(both[i]) > 110);
	}
	for (int i = 0; i < 2; i++) mp_tell_way(both[i], LOOP, LOOP);
	for (int i = 0; i < 2; i++) {
		while (mp_away(both[i])) expect_line(both[i]);
		CHECK(both[i]->stage == MP_CABLED && mp_linked(both[i]) == direct && !mp_linked(both[i]));
	}
	CHECK(write(host.link, "\3\x81", 2) == 2 && recv(guest.link, word, sizeof word, 0) == 2 && !memcmp(word, "\3\x81", 2));
}

/* Two linked Game Boys: whose game the guest goes on with (one of its own, the
 * same one as the host's, a copy of it), and no cable before both are up. Its
 * end of it is the session's: over with it for both. */
static void linked(unsigned i, int whose, bool direct)
{
	const char *tag = systems[i].tag;
	mp_route here = hosts, there = joins;
	char word[8], found[256];
	mp_launch run;

	fixture(second, whose == MP_OWN ? 2 : 1, true);
	choose_port();
	here.direct = direct;
	here.label = "First choice";
	there.label = whose == MP_OWN ? "My own" : NULL;
	CHECK(mp_begin_indexed(&host, root, true, tag, first, LOOP, NULL, NULL, NULL, &here));
	CHECK(mp_begin_indexed(&guest, root, false, whose == MP_OWN ? tag : NULL, whose == MP_OWN ? second : NULL, LOOP, LOOP,
	                       whose == MP_COPY ? NULL : list, (void *)tag, &there));
	CHECK(!mp_up(&host) && !mp_up(&guest));
	up_to(&host, MP_READY);
	up_to(&guest, MP_READY);
	CHECK(host.own == MP_OWN && guest.own == (whose > 0 ? 2 : whose) && !strcmp(guest.title, "First choice"));
	CHECK(mp_found(&guest, found, sizeof found) == (whose > 0) && !mp_found(&host, found, sizeof found));
	CHECK(whose <= 0 || !strcmp(found, listed));
	CHECK(!mp_found(&guest, found, 4));
	CHECK(host.bytes == (whose == MP_COPY ? 32768u : 0) && host.copied == host.bytes && guest.copied == host.bytes);
	CHECK(!mp_command(&host, root, &run) && mp_command(&guest, root, &run) == (whose == MP_COPY));
	if (whose == MP_COPY) {
		CHECK(!*run.socket && !strcmp(run.core, core));
		fixture(run.game, 1, false);
	}
	CHECK(mp_up(&host) && !mp_up(&host));
	struct pollfd quiet = { host.fd, POLLIN, 0 };
	CHECK(!poll(&quiet, 1, 100) && host.link < 0);
	CHECK(mp_up(&guest));
	up_to(&host, MP_CABLED);
	up_to(&guest, MP_CABLED);
	CHECK(host.link >= 0 && guest.link >= 0);
	CHECK(write(host.link, "\1\x81", 2) == 2 && recv(guest.link, word, sizeof word, 0) == 2 && !memcmp(word, "\1\x81", 2));
	CHECK(write(guest.link, "\2\x80", 2) == 2 && recv(host.link, word, sizeof word, 0) == 2 && !memcmp(word, "\2\x80", 2));
	CHECK(!mp_command(&guest, root, &run) && !mp_command(&host, root, &run));
	breaks(direct);
	/* The game's copy, as Diatom has it */
	const int game = dup(guest.link);
	stop(&guest);
	CHECK(guest.link < 0 && !recv(game, word, sizeof word, 0));
	close(game);
	expect(&host, MP_ERROR);
	CHECK(host.link >= 0 && !recv(host.link, word, sizeof word, 0));
	stop(&host);
	fixture(first, 1, false);
	fixture(second, whose == MP_OWN ? 2 : 1, false);
}

/* What the program says out of turn, or of somebody who is not there, is the
 * end and no launch. */
static void wrong_words(void)
{
	static const struct { bool host; const char *says; } bad[] = {
		{ true, "READY NES\n" }, { true, "COPY 9\n" }, { true, "PAIR 12345678\n" }, { true, "SEND 9\n" }, { true, "LOBBY NES\n" },
		{ true, "PEER a\t\t\nREADY SFC\n" }, { true, "PEER a\t\t\nPEER b\t\t\n" }, { true, "PEER \t\t\n" }, { true, "PEER a\t\n" },
		{ true, "PEER a\t\t\nCOPY 9\nREADY NES\n" }, { true, "PEER a\t\t\nCOPY 9\nCOPIED 10\n" }, { true, "PEER a\t\t\nCOPY 0\n" },
		{ true, "PEER a\t\t\nCOPY 9\nCOPIED x\n" }, { true, "PEER a\t\t\nCOPIED 1\n" }, { true, "PEER a\t\t\nLOBBY NES\n" },
		{ false, "PEER a\t\tgame\n" }, { false, "PEER a\tPSP\tgame\n" }, { false, "PEER a\tNES\t\n" },
		{ false, "PEER a\tNES\tgame\nOWN 0\n" }, { false, "PEER a\tNDS\tgame\nOWN x\n" }, { false, "PEER a\tNDS\tgame\nOWN 1\nOWN 2\n" },
		{ false, "PEER a\tNDS\tgame\nCOPY 9\nOWN 0\n" }, { true, "PEER a\t\t\nOWN 0\n" }, { false, "PEER a\tGB\tgame\nOWN x\n" }, { false, "PEER a\tGB\tgame\nOWN 1\nOWN 2\n" },
		{ false, "PEER a\tGB\tgame\nOWN 0\nREADY GB\nLINKED\n" }, { true, "PEER a\t\t\nREADY NES\nLINKED\n" },
		{ false, "PEER a\tNES\tgame\nREADY SFC\n" }, { false, "FOUND 001 NES\ta\n" }, { false, "VERSION 2\n" },
	};
	for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
		int pair[2];
		CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, pair));
		mp_session s = { .host = bad[i].host, .fd = pair[0], .profile = mp_system("NES") };
		CHECK(write(pair[1], bad[i].says, strlen(bad[i].says)) == (ssize_t)strlen(bad[i].says));
		mp_poll(&s);
		if (s.stage != MP_ERROR) fprintf(stderr, "launcher: taken: %s", bad[i].says);
		CHECK(s.stage == MP_ERROR);
		close(pair[1]);
		mp_end(&s);
	}
	/* Whose game a DS plays, which the match is started from */
	for (int own = 0; own < 3; own += 2) {
		int near[2];
		CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, near));
		mp_session ds = { .fd = near[0], .own = MP_COPY };
		CHECK(dprintf(near[1], "PEER a\tNDS\tgame\nOWN %d\n", own) > 0);
		mp_poll(&ds);
		CHECK(ds.stage == MP_CHECK && ds.own == own);
		CHECK(dprintf(near[1], "READY NDS\n") > 0);
		mp_poll(&ds);
		CHECK(ds.stage == MP_READY && ds.own == own);
		close(near[1]);
		mp_end(&ds);
	}
	/* Another version near, until the right one is in */
	int pair[2];
	CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, pair));
	mp_session s = { .host = true, .fd = pair[0], .profile = mp_system("NES") };
	CHECK(write(pair[1], "WAIT\nVERSION 1\n", 15) == 15);
	mp_poll(&s);
	CHECK(s.version && s.stage == MP_WAIT);
	CHECK(write(pair[1], "PEER a\t\t\n", 9) == 9);
	mp_poll(&s);
	CHECK(!s.version && s.stage == MP_CHECK && !strcmp(s.other, "a"));
	CHECK(write(pair[1], "ERROR version\n", 14) == 14);
	mp_poll(&s);
	CHECK(s.stage == MP_ERROR && s.error == MP_VERSION);
	close(pair[1]);
	mp_end(&s);
}

/* A guest that is there first waits for its host, and one with no address to
 * go to is no session. */
static void guest_first(void)
{
	static const mp_route named = { .label = "Room label", .name = HOST };
	choose_port();
	CHECK(!mp_begin_indexed(&guest, root, false, "NES", first, LOOP, NULL, NULL, NULL, &joins) && guest.stage == MP_ERROR);
	CHECK(mp_begin_indexed(&guest, root, false, "NES", first, LOOP, LOOP, NULL, NULL, &joins));
	/* It has said that it waits, and it asks twice more while nobody is there */
	while (guest.stage == MP_WAIT && poll(&(struct pollfd){ guest.fd, POLLIN, 0 }, 1, 1500)) mp_poll(&guest);
	CHECK(guest.stage == MP_WAIT && !*guest.other && !*guest.title && !mp_accept(&guest));
	CHECK(mp_begin_indexed(&host, root, true, "NES", first, LOOP, NULL, NULL, NULL, &named));
	expect(&host, MP_READY);
	expect(&guest, MP_READY);
	CHECK(!strcmp(host.other, GUEST) && !strcmp(guest.other, HOST) && !strcmp(guest.title, "Room label"));
	launch(&host, 0, 1);
	launch(&guest, 0, 1);
	stop(&guest);
	stop(&host);
}

/* Through a relay, which others run, the two codes are compared. */
static void relayed(void)
{
	mp_route route = { .label = "Room label", .name = HOST, .relay = getenv("ZN_TEST_RELAY") };
	char code[9] = {0};
	CHECK(route.relay);
	choose_port();
	CHECK(mp_begin_indexed(&host, root, true, "NES", first, LOOP, NULL, NULL, NULL, &route));
	while (!host.code[0]) expect_line(&host);
	CHECK(host.stage == MP_WAIT && !mp_accept(&host) && strlen(host.code) == 9);
	memcpy(code, host.code, 4);
	memcpy(code + 4, host.code + 5, 4);
	route.invite = code;
	route.name = GUEST;
	CHECK(mp_begin_indexed(&guest, root, false, "NES", first, LOOP, NULL, NULL, NULL, &route));
	expect(&host, MP_PAIR);
	expect(&guest, MP_PAIR);
	CHECK(!strcmp(host.code, guest.code));
	CHECK(mp_accept(&host) && mp_accept(&guest));
	expect(&host, MP_READY);
	expect(&guest, MP_READY);
	CHECK(!strcmp(host.other, GUEST) && !strcmp(guest.other, HOST) && !strcmp(guest.title, "Room label"));
	launch(&host, 0, 1);
	launch(&guest, 0, 1);
	stop(&guest);
	stop(&host);
}

/* The launcher starts the real server of a browser's DS, without a core on
 * the guest or an input slot on the host. No DS or browser runs here. On the
 * network that the handheld has joined it asks who comes. On the handheld's
 * own hotspot and on the cable nobody is asked. */
static void phone_server(void)
{
	mp_route route = { .web = root, .label = "Sky Racers", .lang = "en" };
	snprintf(first, sizeof first, "%s/test.nds", root);
	fixture(first, 1, true);
	choose_port();
	CHECK(!mp_begin_indexed(&host, root, false, "NDS", first, LOOP, NULL, NULL, NULL, &route));
	CHECK(mp_begin_indexed(&host, root, true, "NDS", first, LOOP, NULL, NULL, NULL, &route));
	expect(&host, MP_SCAN);
	CHECK(host.port == (unsigned)atoi(getenv("ZN_TEST_PORT")));
	char target[96];
	snprintf(target, sizeof target, "http://127.0.0.1:%u/play/#", host.port);
	CHECK(!strncmp(host.url, target, strlen(target)) && strlen(host.url) == strlen(target) + 32);
	CHECK(strlen(host.pin) == 4 && strspn(host.pin, "0123456789") == 4 && !mp_accept(&host));
	stop(&host);
	CHECK(!host.url[0] && !host.pin[0]);
	route.way = ZN_WAY_HOTSPOT;
	choose_port();
	CHECK(mp_begin_indexed(&host, root, true, "NDS", first, LOOP, NULL, NULL, NULL, &route));
	expect(&host, MP_SCAN);
	snprintf(target, sizeof target, "http://127.0.0.1:%u/play/", host.port);
	CHECK(!strcmp(host.url, target) && !host.pin[0]);
	stop(&host);
	fixture(first, 1, false);
	CHECK(!unlink(first));
}

/* Check the ordered launch events and the UI clock without sleeping.
 * A large elapsed time cannot authorize the copy or pair a session. */
static void phone_lobby(void)
{
	int pair[2];
	CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, pair));
	mp_session s = { .phone = true, .host = true, .fd = pair[0], .ip = LOOP, .profile = mp_system("NDS") };
	const char *web = "PORT 80\nDOOR 1234567890abcdef1234567890abcdef 1234 0\n";
	CHECK(write(pair[1], web, strlen(web)) == (ssize_t)strlen(web));
	mp_poll(&s);
	CHECK(s.stage == MP_SCAN && !strcmp(s.pin, "1234"));
	CHECK(!strcmp(s.url, "http://127.0.0.1/play/#1234567890abcdef1234567890abcdef"));
	CHECK(!*s.secure); /* a broker without the data channel */
	char address[64];
	mp_address(&s, "zyperos.local", address, sizeof address);
	CHECK(!strcmp(address, "http://zyperos.local"));
	mp_address(&s, NULL, address, sizeof address);
	CHECK(!strcmp(address, "http://" LOOP));
	s.port = 56396;
	mp_address(&s, "zyperos-2.local", address, sizeof address);
	CHECK(!strcmp(address, "http://zyperos-2.local:56396"));
	CHECK(write(pair[1], "WRONG 4\n", 8) == 8);
	mp_poll(&s);
	CHECK(s.stage == MP_SCAN && !strcmp(s.pin, "1234") && *s.url);
	/* A browser that goes before the host has answered: the next one may come
	 * by the same code, and the host's answer to the first is not for it */
	CHECK(write(pair[1], "JOINED\nSEND 1024\n", 17) == 17);
	mp_poll(&s);
	CHECK(s.stage == MP_SEND && s.bytes == 1024);
	CHECK(write(pair[1], "LEFT\n", 5) == 5);
	mp_poll(&s);
	char replies[16];
	CHECK(s.stage == MP_SCAN && !s.bytes && !strcmp(s.pin, "1234") && *s.url);
	CHECK(read(pair[1], replies, sizeof replies) == 6 && !memcmp(replies, "AGAIN\n", 6));
	CHECK(write(pair[1], "WRONG 5\n", 8) == 8);
	mp_poll(&s);
	CHECK(s.stage == MP_SCAN && !*s.pin && *s.url);
	CHECK(write(pair[1], "JOINED\nSEND 1024\n", 17) == 17);
	mp_poll(&s);
	CHECK(s.stage == MP_SEND);
	restart_question(&s);
	CHECK(!mp_countdown(&s, 90000, true, true) && !s.counting);
	CHECK(mp_accept(&s) && s.stage == MP_TRANSFER);
	CHECK(write(pair[1], "LOBBY NDS\n", 10) == 10);
	mp_poll(&s);
	CHECK(!*s.url && !*s.pin);
	uint32_t at = UINT32_MAX - 500;
	CHECK(s.stage == MP_LOBBY && !mp_countdown(&s, at - 4000, false, true));
	CHECK(!mp_countdown(&s, at, true, false) && !mp_countdown(&s, at + DS_MS_HOLD_DEMO - 1, true, false));
	CHECK(mp_countdown(&s, at + DS_MS_HOLD_DEMO, true, false));
	CHECK(s.stage == MP_START && !mp_countdown(&s, 8000, true, false));
	CHECK(read(pair[1], replies, sizeof replies) == 8 && !memcmp(replies, "YES\nYES\n", 8));
	CHECK(write(pair[1], "READY NDS\n", 10) == 10);
	mp_poll(&s);
	CHECK(s.stage == MP_READY);
	close(pair[1]);
	mp_poll(&s); /* the browser broker died while the solo game saved */
	CHECK(s.stage == MP_ERROR && s.error == MP_NETWORK);
	mp_end(&s);
	const mp_stage stages[] = { MP_SEND, MP_LOBBY };
	for (int i = 0; i < 2; i++) {
		CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, pair));
		s = (mp_session){ .phone = true, .fd = pair[0], .stage = stages[i] };
		mp_end(&s);
		CHECK(read(pair[1], replies, sizeof replies) == 3 && !memcmp(replies, "NO\n", 3));
		close(pair[1]);
	}
}

/* The program says its session first. A line of another one's, or any line
 * ahead of it, is the end: what an old program still says starts nothing. */
static void session_id(void)
{
	static const struct { const char *says; mp_stage stage; } first_line[] = {
		{ "SESSION 0123456789abcdef\nPORT 80\nOPEN\n", MP_SCAN }, { "SESSION 0123456789abcdef\nERROR declined\n", MP_ERROR },
		{ "SESSION fedcba9876543210\nPORT 80\nOPEN\n", MP_ERROR }, { "PORT 80\nOPEN\n", MP_ERROR },
		{ "SESSION 0123456789abcdef0\n", MP_ERROR }, { "SESSION 0123456789abcdef\nSESSION 0123456789abcdef\n", MP_ERROR },
	};
	char a[MP_ID + 1], b[MP_ID + 1];

	for (size_t i = 0; i < sizeof first_line / sizeof *first_line; i++) {
		int pair[2];
		CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, pair));
		mp_session s = { .phone = true, .host = true, .fd = pair[0], .ip = LOOP, .profile = mp_system("NDS"), .id = "0123456789abcdef" };
		CHECK(write(pair[1], first_line[i].says, strlen(first_line[i].says)) == (ssize_t)strlen(first_line[i].says));
		mp_poll(&s);
		CHECK(s.stage == first_line[i].stage && (s.stage == MP_SCAN) == (*s.url != 0));
		CHECK(s.stage != MP_ERROR || s.error == (i == 1 ? MP_DECLINED : MP_FAILED));
		close(pair[1]);
		mp_end(&s);
	}
	CHECK(mp_new_id(a) && mp_new_id(b) && strcmp(a, b) && strspn(a, "0123456789abcdef") == MP_ID && strlen(b) == MP_ID);
}

/* The code for zyperos.com/play. site/play/start.js reads this same one in
 * tools/site-guest-check.py. */
static void secure_code(void)
{
	static const char *const bad[] = {
		"PORT 80\nDIRECT 0 " PRINT " " KEY "\n", "PORT 80\nDIRECT 65536 " PRINT " " KEY "\n",
		"PORT 80\nDIRECT 9 " PRINT "0 " KEY "\n", "PORT 80\nDIRECT 9 " PRINT " " KEY "0\n",
		"PORT 80\nDIRECT 9 0123 " KEY "\n", "PORT 80\nDIRECT 9 x" PRINT " " KEY "\n", "PORT 80\nDIRECT 9 " PRINT "\n",
		"PORT 80\nDIRECT 9 " PRINT " " KEY "\nDOOR " KEY " 1234 0\nKEPT 10.42.1.23 x\n",
	};
	int pair[2];
	CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, pair));
	mp_session s = { .phone = true, .host = true, .fd = pair[0], .ip = "192.168.1.42", .way = ZN_WAY_HOTSPOT, .profile = mp_system("NDS") };
	const char *web = "PORT 80\nDIRECT 56396 " PRINT " " KEY "\nDOOR " KEY " 1234 0\n";
	CHECK(write(pair[1], web, strlen(web)) == (ssize_t)strlen(web));
	mp_poll(&s);
	CHECK(s.stage == MP_SCAN && !s.asked);
	CHECK(!strcmp(s.secure, "https://zyperos.com/play/#"
	              "AgYBwKgBKgBQ3EwSNFZ4kKvN7xI0VniQq83vAAECAwQFBgcICQoLDA0ODxAREhMUFRYXGBkaGxwdHh8"));
	/* The other page is the code where the network leads to it. On our own
	 * and on the cable, and on one without the internet, it is ours. */
	CHECK(mp_code(&s) == s.url);
	s.way = ZN_WAY_CABLE;
	CHECK(mp_code(&s) == s.url);
	s.way = ZN_WAY_NETWORK;
	CHECK(mp_code(&s) == s.url);
	s.there = true;
	CHECK(mp_code(&s) == s.secure && *s.pin && *s.url);
	s.there = false;
	CHECK(write(pair[1], "SECURE\n", 7) == 7);
	mp_poll(&s);
	CHECK(mp_code(&s) == s.secure);
	CHECK(s.stage == MP_SCAN && s.asked && *s.pin && *s.url && !*s.again);
	CHECK(write(pair[1], "KEPT 10.42.1.23\n", 16) == 16);
	mp_poll(&s);
	CHECK(s.stage == MP_SCAN && !strcmp(s.again, "10.42.1.23"));
	/* A guest is here: nobody takes its network away, and a phone that was
	 * late to join again is no broken broker. */
	CHECK(write(pair[1], "JOINED\nSEND 1024\nKEPT 10.42.1.24\n", 33) == 33);
	mp_poll(&s);
	CHECK(s.stage == MP_SEND && !*s.again && *s.secure && mp_accept(&s)); /* it can still leave, and the next one come by this code */
	CHECK(write(pair[1], "LEFT\nKEPT 10.42.1.24\n", 21) == 21);
	mp_poll(&s);
	CHECK(s.stage == MP_SCAN && !strcmp(s.again, "10.42.1.24") && mp_code(&s) == s.secure);
	CHECK(write(pair[1], "JOINED\nSEND 1024\n", 17) == 17);
	mp_poll(&s);
	CHECK(s.stage == MP_SEND && !*s.again && mp_accept(&s));
	CHECK(write(pair[1], "LOBBY NDS\n", 10) == 10);
	mp_poll(&s);
	CHECK(s.stage == MP_LOBBY && !*s.secure && !*s.url && !*s.pin);
	close(pair[1]);
	mp_end(&s);
	for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
		CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, pair));
		s = (mp_session){ .phone = true, .host = true, .fd = pair[0], .ip = LOOP, .profile = mp_system("NDS") };
		CHECK(write(pair[1], bad[i], strlen(bad[i])) == (ssize_t)strlen(bad[i]));
		mp_poll(&s);
		CHECK(s.stage == MP_ERROR);
		close(pair[1]);
		mp_end(&s);
	}
}

static void hints(void)
{
	const char *yes[] = { "2", "4", "16", "1-2", "1 – 4", "2+", "2-4", " 2 " };
	const char *no[] = { NULL, "", "0", "1", "1+", "1-1", "4-2", "3-4", "1-17", "02", "2p", "12xyz", "-", "2 online" };
	for (size_t i = 0; i < sizeof yes / sizeof *yes; i++) CHECK(mp_two_players(yes[i]));
	for (size_t i = 0; i < sizeof no / sizeof *no; i++) CHECK(!mp_two_players(no[i]));
	mp_hint h = { .armed = true };
	CHECK(!mp_hint_due(&h, false, true, false, false)); /* a refused load */
	CHECK(!mp_hint_due(&h, true, false, false, false)); /* core capacity alone */
	CHECK(!mp_hint_due(&h, true, true, false, true));   /* a late event during an alert */
	CHECK(!mp_hint_due(&h, true, true, false, false)); /* no late interruption */
	h = (mp_hint){ .armed = true };
	CHECK(!mp_hint_due(&h, true, true, false, true)); /* present at launch, behind an alert */
	CHECK(mp_hint_due(&h, true, false, false, false));  /* event kept */
	CHECK(!mp_hint_due(&h, true, true, false, false));  /* only once */
	CHECK(!mp_hint_take_focus(&h, 100));                /* not yet on screen */
	mp_hint_submit(&h, true);
	CHECK(!mp_hint_ack(&h, false, 100)); /* rejected image */
	CHECK(!mp_hint_take_focus(&h, 200));
	mp_hint_submit(&h, true);
	mp_hint_submit(&h, false); /* a hotkey overtook the hint */
	CHECK(!mp_hint_ack(&h, true, 200) && !mp_hint_ack(&h, true, 300));
	CHECK(!mp_hint_take_focus(&h, 300));
	mp_hint_submit(&h, true);
	CHECK(mp_hint_ack(&h, true, 400));
	mp_hint_submit(&h, false); /* a clear replaces the visible hint */
	CHECK(!mp_hint_take_focus(&h, 450));
	mp_hint_submit(&h, true);
	CHECK(!mp_hint_ack(&h, true, 500)); /* clear arrived first */
	CHECK(mp_hint_ack(&h, true, UINT32_MAX - 400));
	CHECK(!mp_hint_ack(&h, true, 600));
	CHECK(mp_hint_take_focus(&h, h.shown + MP_HINT_MS - 1));
	CHECK(!mp_hint_take_focus(&h, h.shown + MP_HINT_MS - 1));
	h.visible = true;
	CHECK(!mp_hint_take_focus(&h, h.shown + MP_HINT_MS));
	h = (mp_hint){ .armed = true, .known = true };
	CHECK(!mp_hint_due(&h, true, false, true, false)); /* already playing */
	CHECK(!mp_hint_due(&h, true, false, false, false));
	h = (mp_hint){ .armed = true, .known = true };
	CHECK(mp_hint_due(&h, true, false, false, false)); /* library only */
}

int main(int argc, char **argv)
{
	if (argc > 1 && (!strcmp(argv[1], "--host") || !strcmp(argv[1], "--join") || !strcmp(argv[1], "--browser"))) return broker(argc, argv);
	char self[PATH_MAX], path[PATH_MAX];
	CHECK(argc == 2 && realpath(argv[0], self) && realpath(argv[1], path));
	CHECK(!setenv("ZN_TEST_EXECUTABLE", path, 1) && mkdtemp(root));
	CHECK(!atexit(cleanup));
	CHECK(mp_supported("N64", "game.Z64") && mp_supported("N64", "game.V64") &&
	      mp_supported("N64", "game.n64") && mp_supported("N64", "game.zip") &&
	      !mp_supported("N64", "game.nds") && !mp_supported("NDS", "game.z64"));
	hints();
	phone_lobby();
	session_id();
	secure_code();
	wrong_words();
	snprintf(cores, sizeof cores, "%s/cores", root);
	snprintf(helper, sizeof helper, "%s/zypernet", root);
	CHECK(!mkdir(cores, 0700) && !symlink(self, helper));
	phone_server();
#ifndef __linux__
	puts("skipped: DS and N64 launcher sessions, Linux-only fixtures");
#endif
	for (unsigned i = 0; i < sizeof systems / sizeof *systems; i++) {
		snprintf(core, sizeof core, "%s/%s_libretro.so", cores, systems[i].core);
		snprintf(first, sizeof first, "%s/%s.%s", root, titles[0], systems[i].ext);
		snprintf(second, sizeof second, "%s/%s.%s", root, titles[1],
		         !strcmp(systems[i].tag, "GBA") ? "sfc" : systems[i].ext);
		fixture(core, 3, true);
		fixture(first, 1, true);
		if (mp_system(systems[i].tag)->cable) {
			for (int whose = MP_COPY; whose <= MP_OWN + 1; whose++) linked(i, whose, whose == MP_OWN);
			CHECK(!unlink(first) && !unlink(second) && !unlink(core));
			continue;
		}
		if (!strcmp(systems[i].tag, "GBA")) {
			session(i, WRONG_SYSTEM, PLAY);
			CHECK(!unlink(second));
			snprintf(second, sizeof second, "%s/%s.gba", root, titles[1]);
		}
		session(i, SAME, PLAY);
		session(i, DIFFERENT, PLAY);
		session(i, MISSING, PLAY);
		if (!i) { guest_first(); relayed(); }
		if (!i) for (int step = DISCOVERY; step <= JOINED; step++) session(i, DIFFERENT, (enum abort_at)step);
		CHECK(!unlink(first) && !unlink(second) && !unlink(core));
	}
	puts("zypernet launcher: ok");
	return 0;
}
