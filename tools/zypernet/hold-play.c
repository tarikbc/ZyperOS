/* SPDX-License-Identifier: GPL-3.0-only */
/* A player with no emulator, for tools/zypernet/hold-check.py: the handheld's
 * end of a match at its broker's socket, as Diatom has it, over a console that
 * is a sum of every pad it ever saw. Two that end with the same sum saw the
 * same pads on the same frames, each once.
 *
 *   hold-play SOCKET SYSTEM SEAT GAME      a match in step (zypernet.h)
 *   hold-play SOCKET NDS SEAT              a DS's radio (radio.h)
 *   hold-play - GB SEAT                    a Game Boy on a Link Cable
 *
 * It plays as fast as the other one lets it, and says "AT n" each 60 frames.
 * From its stdin: "STOP n", it ends at frame n and says "SUM n sum"; "QUIT", it
 * goes as a player who quits does. "GONE" when its broker closed the socket. A
 * Game Boy's cable comes with "END", each new end of it too, and "OVER" says that
 * no more of them comes. */
#include "zypernet.h"
#include "radio.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <unistd.h>

static int fd = -1, fresh = -1;     /* and the cable's next end */
static long stop_at = -1;
static struct { uint64_t sum[4]; unsigned frames; } console;
static uint64_t dice;

static void end(const char *word)
{
	puts(word);
	exit(0);
}

static bool put(const void *p, size_t n)
{
	const char *b = p;
	while (n) {
		ssize_t k = send(fd, b, n, 0);
		if (k < 0 && errno == EINTR) continue;
		if (k <= 0) return false;
		b += k;
		n -= (size_t)k;
	}
	return true;
}

static bool get(void *p, size_t n)
{
	char *b = p;
	while (n) {
		ssize_t k = recv(fd, b, n, 0);
		if (k < 0 && errno == EINTR) continue;
		if (k <= 0) return false;
		b += k;
		n -= (size_t)k;
	}
	return true;
}

static bool there(size_t n)
{
	int bytes;
	return !ioctl(fd, FIONREAD, &bytes) && bytes >= 0 && (size_t)bytes >= n;
}

static uint64_t roll(void)
{
	dice ^= dice << 13;
	dice ^= dice >> 7;
	return dice ^= dice << 17;
}

static void mix(uint64_t with)
{
	for (int i = 0; i < 4; i++) {
		console.sum[i] = (console.sum[i] ^ with) * 0x100000001b3u + (uint64_t)i;
		with = console.sum[i] >> 7;
	}
}

static bool run(const zn_pad pads[ZN_PORTS], bool replay)
{
	(void)replay;
	for (int i = 0; i < ZN_PORTS; i++) mix(pads[i].buttons);
	console.frames++;
	return true;
}

static bool digest(uint8_t out[32])
{
	memcpy(out, console.sum, 32);
	return true;
}

static void sum(void)
{
	printf("SUM %u %016llx\n", console.frames, (unsigned long long)console.sum[3]);
	exit(0);
}

/* The next byte of what the check says, and the cable's end with it */
static bool hear(char *to)
{
	union { struct cmsghdr head; char room[CMSG_SPACE(sizeof(int))]; } ctl;
	struct iovec v = { to, 1 };
	struct msghdr m = { .msg_iov = &v, .msg_iovlen = 1, .msg_control = ctl.room, .msg_controllen = sizeof ctl.room };
	if (recvmsg(STDIN_FILENO, &m, 0) <= 0) return false;
	struct cmsghdr *c = CMSG_FIRSTHDR(&m);
	if (c && c->cmsg_type == SCM_RIGHTS) {
		if (fresh >= 0) close(fresh);
		memcpy(&fresh, CMSG_DATA(c), sizeof fresh);
	}
	return true;
}

/* What the check says, read only where no frame is half done */
static void told(void)
{
	static char line[64];
	static size_t used;
	struct pollfd p = { STDIN_FILENO, POLLIN, 0 };
	while (poll(&p, 1, 0) > 0) {
		if (!hear(line + used)) exit(0);
		if (line[used] != '\n') { used = (used + 1) % (sizeof line - 1); continue; }
		line[used] = 0;
		used = 0;
		if (!strcmp(line, "QUIT")) {
			/* The cable's end has more than one copy */
			if (fd >= 0) shutdown(fd, SHUT_RDWR);
			end("QUIT");
		}
		if (!strcmp(line, "OVER")) end("GONE");
		if (!strncmp(line, "STOP ", 5)) stop_at = atol(line + 5);
	}
}

static void wait_here(void)
{
	struct pollfd p[] = { { fd, POLLIN, 0 }, { STDIN_FILENO, POLLIN, 0 } };
	char c;
	poll(p, 2, 1000);
	if ((p[0].revents & POLLIN) && recv(fd, &c, 1, MSG_PEEK | MSG_DONTWAIT) == 0) end("GONE");
	if (!(p[0].revents & POLLIN) && (p[0].revents & (POLLHUP | POLLERR))) end("GONE");
}

static void *file(const char *path, size_t *n)
{
	FILE *f = fopen(path, "rb");
	if (!f || fseek(f, 0, SEEK_END)) return NULL;
	*n = (size_t)ftell(f);
	rewind(f);
	void *b = malloc(*n);
	return b && fread(b, 1, *n, f) == *n ? b : NULL;
}

static void say_at(void)
{
	if (console.frames % 60 == 0) printf("AT %u\n", console.frames);
}

static void match(const char *system, int seat, const char *game)
{
	static const struct { const char *name; enum zn_system system; } all[] = {
		{ "NES", ZN_NES }, { "SFC", ZN_SNES }, { "GBA", ZN_GBA }, { "N64", ZN_N64 } };
	zn_config c = { .host = !seat, .mode = ZN_DELAY };
	const zn_link link = { put, get, there, NULL };
	const zn_core core = { .run = run, .digest = digest };
	zn_session *s = NULL;
	zn_rom rom = {0}, agreed;
	for (size_t i = 0; i < sizeof all / sizeof *all; i++)
		if (!strcmp(system, all[i].name)) c.system = all[i].system;
	rom.data = file(game, &rom.size);
	if (!rom.data || !c.system || zn_open(&s, &link, &c, rom, &agreed) != ZN_OK ||
	    zn_ready(s, &core, 60000000) != ZN_OK) end("BAD START");
	for (;;) {
		told();
		if (stop_at >= 0 && console.frames >= (unsigned long)stop_at) {
			if (zn_finish(s) != ZN_OK) end("BAD FINISH");
			sum();
		}
		enum zn_result r = zn_offer(s, (zn_pad){ .buttons = (uint16_t)roll() & zn_buttons(c.system) });
		if (r != ZN_OK) end(r == ZN_IO ? "GONE" : "BAD OFFER");
		while ((r = zn_turn(s)) == ZN_WAITING || r == ZN_AWAY) {
			wait_here();
			told();
		}
		if (r != ZN_OK || (r = zn_frame(s)) != ZN_OK) {
			fprintf(stderr, "seat %d, frame %u: %s\n", seat, console.frames, zn_message(r));
			end(r == ZN_IO ? "GONE" : "APART");
		}
		say_at();
	}
}

/* Each one's command and the other one's answer to it, as two DSs play: no
 * packet may be lost, come twice or come before the one before it. */
static void radio(int seat)
{
	uint8_t out[ZN_DS_MAX], in[ZN_DS_MAX + 1];
	uint32_t mine = 0, theirs = 0;
	for (;;) {
		told();
		const bool last = stop_at >= 0 && mine >= (unsigned long)stop_at;
		const size_t body = last ? 0 : 4 + roll() % 700;
		memset(out, 0, sizeof out);
		out[0] = 'D'; out[1] = 'S'; out[2] = ZN_DS_VERSION;
		out[3] = last ? 5 : 1;
		out[4] = (uint8_t)seat;
		out[5] = 255;
		out[6] = last ? 0 : 1;
		if (!last) {
			memcpy(out + 16, &mine, 4);
			for (size_t i = 4; i < body; i++) out[16 + i] = (uint8_t)(mine + i);
		}
		if (send(fd, out, 16 + body, 0) != (ssize_t)(16 + body)) end("GONE");
		for (;;) {
			const ssize_t n = recv(fd, in, sizeof in, MSG_DONTWAIT);
			if (n < 0 && errno == EAGAIN) { wait_here(); told(); continue; }
			if (n <= 0) end("GONE");
			if (in[3] == 5) { if (!last) end("APART"); sum(); }
			uint32_t at;
			memcpy(&at, in + 16, 4);
			if (at != theirs) { fprintf(stderr, "seat %d: packet %u and not %u\n", seat, at, theirs); end("APART"); }
			for (ssize_t i = 20; i < n; i++) if (in[i] != (uint8_t)(at + i - 16)) end("APART");
			theirs++;
			break;
		}
		if (last) continue;
		mine++;
		mix(mine);
		console.frames++;
		say_at();
	}
}

/* The cable's next two bytes, as the core reads them (mk/patches/gambatte-link.patch).
 * False when there is another end: nothing more comes on the one before. */
static bool unit(uint8_t b[2])
{
	size_t n = 0;
	while (n < 2) {
		told();
		if (fresh >= 0) {
			if (fd >= 0) { shutdown(fd, SHUT_RDWR); close(fd); }
			fd = fresh;
			fresh = -1;
			fcntl(fd, F_SETFL, O_NONBLOCK);
			return false;
		}
		struct pollfd p[] = { { fd, POLLIN, 0 }, { STDIN_FILENO, POLLIN, 0 } };
		poll(p, 2, 1000);
		if (!p[0].revents) continue;
		const ssize_t k = recv(fd, b + n, 2 - n, 0);
		if (k > 0) n += (size_t)k;
		else if (!k || (errno != EAGAIN && errno != EINTR)) { close(fd); fd = -1; }
	}
	return true;
}

/* One asks with a byte and the other one answers with its own, and each counts
 * the two once. What had no answer when the cable's end went is asked again with
 * its number, and answered again when it had been. */
static void cable(int seat)
{
	enum { NUMBER = 2, AGAIN = 4, ANSWER = 128 };
	uint8_t ask[2] = { 0, 0 }, answer[2] = { 0, ANSWER }, b[2];
	bool here = false, begun = false;
	for (;; here = false) {
		if (stop_at >= 0 && console.frames >= (unsigned long)stop_at) sum();
		if (!seat) {
			ask[0] = (uint8_t)roll();
			ask[1] = (ask[1] ^ NUMBER) & NUMBER;
			do {
				if (fd >= 0 && send(fd, ask, 2, 0) == 2) ask[1] |= AGAIN;
				here = unit(b);
			} while (!here);
			answer[0] = b[0];
			if (b[1] != ANSWER) end("APART");
		} else {
			if (!unit(b)) continue;
			if ((b[1] & AGAIN) && begun && ((b[1] ^ ask[1]) & NUMBER) == 0) {
				if (b[0] != ask[0]) end("APART");
				(void)send(fd, answer, 2, 0);
				continue;
			}
			memcpy(ask, b, 2);
			answer[0] = (uint8_t)roll();
			begun = true;
			(void)send(fd, answer, 2, 0);
		}
		mix((uint64_t)ask[0] << 8 | answer[0]);
		console.frames++;
		say_at();
	}
}

int main(int argc, char **argv)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	const bool ds = argc == 4 && !strcmp(argv[2], "NDS");
	const bool gb = argc == 4 && !strcmp(argv[2], "GB");
	if (!ds && !gb && argc != 5) return 2;
	setvbuf(stdout, NULL, _IOLBF, 0);
	signal(SIGPIPE, SIG_IGN);
	const int seat = atoi(argv[3]);
	dice = 0x9e3779b97f4a7c15u ^ (uint64_t)getpid() << 20 ^ (uint64_t)seat;
	if (gb) cable(seat);
	snprintf(a.sun_path, sizeof a.sun_path, "%s", argv[1]);
	fd = socket(AF_UNIX, ds ? SOCK_SEQPACKET : SOCK_STREAM, 0);
	if (fd < 0 || connect(fd, (struct sockaddr *)&a, sizeof a)) return 2;
	if (ds) radio(seat);
	match(argv[2], seat, argv[4]);
}
