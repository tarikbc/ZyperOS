/* SPDX-License-Identifier: GPL-3.0-only */
/* Native TLS pairing and two packet sockets on loopback, without a game
 * or a device. No addresses or secrets in the reported measurements. */
#include "carry.h"
#include "peer.h"
#include "radio.h"

#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "radio:%d: %s (%s)\n", __LINE__, #c, strerror(errno)); exit(1); } } while (0)
#ifdef __APPLE__
/* Darwin has no AF_UNIX SOCK_SEQPACKET. Keep packet boundaries here too. */
#define PACKET_KIND SOCK_DGRAM
#else
#define PACKET_KIND SOCK_SEQPACKET
#endif

enum { TRIALS = 1000, BATCH = 8 };
enum scenario { NORMAL, SPLIT, MALFORMED, BAD_LENGTH, PARTIAL, SILENT };
enum { HEAD = 10 };     /* of a message in TLS (carry.c) */

static int64_t ns(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static size_t packet(uint8_t *p, unsigned seat, int kind, size_t body, uint64_t at)
{
	p[0] = 'D'; p[1] = 'S'; p[2] = ZN_DS_VERSION; p[3] = kind;
	p[4] = seat;
	p[5] = kind == 2 ? 1 - seat : 255;
	p[6] = kind >= 1 && kind <= 3 ? 37 : 0;
	p[7] = kind == 2 && body ? 15 : 0;
	for (int i = 15; i >= 8; i--, at >>= 8) p[i] = (uint8_t)at;
	for (size_t i = 0; i < body; i++) p[16 + i] = (uint8_t)(p[15] + i);
	return ZN_DS_HEADER + body;
}

static void validation(void)
{
	uint8_t p[ZN_DS_MAX + 1];
	for (unsigned from = 0; from < 2; from++) {
		for (unsigned type = 0; type <= 7; type++) {
			for (size_t body = 0; body <= 2049; body++) {
				size_t n = packet(p, from, type, body, 0);
				bool ok = type == 2 ? body <= 1024 : type < 4 ? body && body <= 2048 : type < 7 && body == 0;
				CHECK(zn_ds_radio.valid(p, n, from, 1 - from) == ok);
				uint8_t id = p[6];
				p[6] = id ? 0 : 7;
				CHECK(!zn_ds_radio.valid(p, n, from, 1 - from));
				p[6] = id;
				CHECK(!zn_ds_radio.valid(p, n, 1 - from, from));
				p[5] = from;
				CHECK(!zn_ds_radio.valid(p, n, from, 1 - from));
			}
		}
	}
	size_t n = packet(p, 0, 2, 1, UINT64_MAX);
	for (unsigned i = 0; i < 65536; i++) {
		p[6] = i >> 8; p[7] = i;
		CHECK(zn_ds_radio.valid(p, n, 0, 1) == (p[6] && p[7] >= 1 && p[7] <= 15));
		CHECK(zn_ds_radio.valid(p, n - 1, 0, 1) == (p[6] && !p[7]));
	}
	n = packet(p, 0, 0, 30, 0);
	for (size_t i = 0; i < 16; i++) CHECK(!zn_ds_radio.valid(p, i, 0, 1));
	for (size_t i = 0; i < 8; i++) {
		uint8_t old = p[i];
		p[i] = 42;
		CHECK(!zn_ds_radio.valid(p, n, 0, 1));
		p[i] = old;
	}
	CHECK(!zn_ds_radio.valid(p, n, 0, 0) && !zn_ds_radio.valid(p, n, 0, 2));
}

typedef struct {
	int data[2], control[2];
	pid_t worker[2];
} room;

static bool approve(unsigned code)
{
	char answer;
	return write(0, &code, sizeof code) == sizeof code && peer_wait_answer(ns()/1000000 + 5000) &&
	       read(0, &answer, 1) == 1 && answer == 'Y';
}

/* One message of a match, as carry.c has it. This end heard none of the other's. */
static size_t framed(uint8_t *b, char kind, size_t n)
{
	memset(b, 0, HEAD);
	b[0] = (uint8_t)kind;
	b[2] = (uint8_t)(n >> 8);
	b[3] = (uint8_t)n;
	b[9] = 1;
	return HEAD + n;
}

/* One paired peer writes deliberately split, coalesced or invalid wire
 * records. No local endpoint is allowed to see the framing itself. */
static void emit(enum scenario mode)
{
	uint8_t b[128];
	size_t n = framed(b, 'D', packet(b + HEAD, 0, 1, 10, 123));
	/* For longer than an end may say nothing: one that comes back is heard again */
	if (mode == SILENT) poll(NULL, 0, 1500);
	if (mode == MALFORMED) b[HEAD + 4] = 1;       /* forged source */
	if (mode == BAD_LENGTH) b[2] = 0xff;
	if (mode == PARTIAL) {
		CHECK(peer_send(b, HEAD + 4));
		peer_close();
		return;
	}
	/* A word with nothing for the game, coalesced with the next packet, must not escape */
	if (mode == SPLIT) {
		n += framed(b + n, 'A', 0);
		n += framed(b + n, 'D', packet(b + n + HEAD, 0, 3, 8, 124));
	}
	CHECK(peer_send(b, 1));
	CHECK(peer_send(b + 1, n - 1));
	char done;
	CHECK(read(0, &done, 1) == 0);
}

static room pair(enum scenario mode)
{
	room r;
	int network[2], control[2][2], data[2][2];
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
	socklen_t len = sizeof a;
	int server = socket(AF_INET, SOCK_STREAM, 0);
	CHECK(server >= 0 && !bind(server, (struct sockaddr *)&a, len) && !listen(server, 1));
	CHECK(!getsockname(server, (struct sockaddr *)&a, &len));
	network[1] = socket(AF_INET, SOCK_STREAM, 0);
	CHECK(network[1] >= 0 && !connect(network[1], (struct sockaddr *)&a, len));
	network[0] = accept(server, NULL, NULL);
	CHECK(network[0] >= 0);
	close(server);
	for (int i = 0; i < 2; i++) {
		CHECK(!socketpair(AF_UNIX, SOCK_STREAM, 0, control[i]));
		CHECK(!socketpair(AF_UNIX, PACKET_KIND, 0, data[i]));
		for (int k = 0; k < 2; k++) {
			int size = 262144;
			CHECK(!setsockopt(data[i][k], SOL_SOCKET, SO_RCVBUF, &size, sizeof size));
			CHECK(!setsockopt(data[i][k], SOL_SOCKET, SO_SNDBUF, &size, sizeof size));
		}
	}
	for (int i = 0; i < 2; i++) {
		r.worker[i] = fork();
		CHECK(r.worker[i] >= 0);
		if (!r.worker[i]) {
			alarm(30);
			CHECK(dup2(control[i][1], 0) == 0);
			for (int k = 0; k < 2; k++) {
				close(control[k][0]); close(control[k][1]); close(data[k][0]);
			}
			close(data[1-i][1]); close(network[1-i]);
			CHECK(peer_pair(!i, network[i], approve));
			char go;
			CHECK(write(0, "R", 1) == 1 && read(0, &go, 1) == 1 && go == 'G');
			if (!i && mode != NORMAL) emit(mode);
			else {
				CHECK(peer_match());
				const carry_end end = carry(&(carry_match){ .host = !i, .local = data[i][1], .radio = &zn_ds_radio, .seat = (unsigned)i });
				char result = end == CARRY_BROKE ? 'F' : 'E';
				if (write(0, &result, 1) < 0) CHECK(errno == EPIPE || errno == ECONNRESET);
			}
			peer_close();
			_exit(0);
		}
	}
	unsigned code[2];
	for (int i = 0; i < 2; i++) {
		close(control[i][1]); close(data[i][1]); close(network[i]);
		r.control[i] = control[i][0]; r.data[i] = data[i][0];
		CHECK(recv(r.control[i], &code[i], sizeof code[i], MSG_WAITALL) == sizeof code[i]);
	}
	CHECK(code[0] == code[1] && code[0] < 100000000u);
	for (int i = 0; i < 2; i++) CHECK(write(r.control[i], "Y", 1) == 1);
	for (int i = 0; i < 2; i++) {
		char ready;
		CHECK(read(r.control[i], &ready, 1) == 1 && ready == 'R');
	}
	for (int i = 0; i < 2; i++) CHECK(write(r.control[i], "G", 1) == 1);
	return r;
}

static void finish(room r)
{
	for (int i = 0; i < 2; i++) close(r.control[i]);
	for (int i = 0; i < 2; i++) {
		int status;
		CHECK(waitpid(r.worker[i], &status, 0) == r.worker[i]);
		CHECK(WIFEXITED(status) && !WEXITSTATUS(status));
		close(r.data[i]);
	}
}

static void expect_closed(room r, int seat)
{
	char result;
	CHECK(read(r.control[seat], &result, 1) == 1 && result == 'F');
	uint8_t first[ZN_DS_MAX];
	CHECK(recv(r.data[seat], first, sizeof first, MSG_DONTWAIT) <= 0);
	finish(r);
}

static void put(room r, int from, int kind, size_t size, uint64_t at)
{
	uint8_t b[ZN_DS_MAX + 1];
	size_t n = packet(b, from, kind, size, at);
	CHECK(send(r.data[from], b, n, 0) == (ssize_t)n);
}

static void check_packet(room r, int from, int kind, size_t size, uint64_t at)
{
	uint8_t b[ZN_DS_MAX + 1], want[ZN_DS_MAX + 1];
	size_t n = packet(want, from, kind, size, at);
	CHECK(recv(r.data[1-from], b, sizeof b, 0) == (ssize_t)n);
	CHECK(!memcmp(b, want, n));
}

static int order(const void *a, const void *b)
{
	int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
	return (x > y) - (x < y);
}

static void exercise(void)
{
	room r = pair(NORMAL);
	int64_t times[TRIALS];
	for (int i = 0; i < 2; i++) {
		put(r, i, 4, 0, 0);
		check_packet(r, i, 4, 0, 0);
		put(r, i, 2, 0, 12);
		check_packet(r, i, 2, 0, 12);
	}
	struct pollfd idle = { r.data[1], POLLIN, 0 };
	CHECK(poll(&idle, 1, 100) == 0);           /* no clock or heartbeat traffic */
	for (int i = 0; i < TRIALS; i++) {
		int from = i & 1;
		int64_t start = ns();
		put(r, from, 1, 40, i);
		check_packet(r, from, 1, 40, i);
		put(r, 1-from, 2, 40, i);
		check_packet(r, 1-from, 2, 40, i);
		times[i] = ns() - start;
	}
	qsort(times, TRIALS, sizeof times[0], order);
	int64_t start = ns();
	for (int i = 0; i < TRIALS; i += BATCH) {
		for (int j = 0; j < BATCH; j++) put(r, 0, 0, 2048, i+j);
		for (int j = 0; j < BATCH; j++) check_packet(r, 0, 0, 2048, i+j);
	}
	double seconds = (ns() - start) / 1e9;
	for (int i = 0; i < 2; i++) {
		put(r, i, 5, 0, 0);
		check_packet(r, i, 5, 0, 0);
	}
	finish(r);
	printf("radio loopback: %d command/reply round trips, p50 %.1f us p95 %.1f us p99 %.1f us; "
	       "%.0f packets/s at 2048 payload bytes\n", TRIALS, times[499]/1e3, times[949]/1e3,
	       times[989]/1e3, TRIALS/seconds);
}

#ifdef __linux__
/* Stop consuming at one adapter until the other sees backpressure. The
 * reverse direction still works. Every accepted datagram must drain. */
static void backpressure(void)
{
	room r = pair(NORMAL);
	unsigned accepted = 0;
	uint8_t b[ZN_DS_MAX];
	for (; accepted < 16384; accepted++) {
		size_t n = packet(b, 0, 0, 2048, accepted);
		ssize_t sent = send(r.data[0], b, n, MSG_DONTWAIT);
		if (sent < 0 && errno == EAGAIN) break;
		CHECK(sent == (ssize_t)n);
	}
	CHECK(accepted && accepted < 16384);
	put(r, 1, 1, 4, 200);
	check_packet(r, 1, 1, 4, 200);
	for (unsigned i = 0; i < accepted; i++) check_packet(r, 0, 0, 2048, i);
	finish(r);
}
#endif

static void idle(void)
{
	/* A live pair with nothing to say stays one, and so does one whose other
	 * end says nothing for a while, as through a relay that stands still */
	room active = pair(NORMAL);
	room late = pair(SILENT);
	check_packet(late, 0, 1, 10, 123);
	finish(late);
	for (int i = 0; i < 2; i++) {
		uint8_t b[ZN_DS_MAX];
		CHECK(recv(active.data[i], b, sizeof b, MSG_DONTWAIT) == -1 && errno == EAGAIN);
		put(active, i, 1, 16, 101);
		check_packet(active, i, 1, 16, 101);
	}
	finish(active);
}

int main(void)
{
	alarm(60);
	idle();
#ifdef __linux__
	backpressure();
#else
	puts("skipped: DS radio backpressure, needs Linux packet sockets");
#endif
	validation();
	exercise();
	room r = pair(SPLIT);
	check_packet(r, 0, 1, 10, 123);
	check_packet(r, 0, 3, 8, 124);
	finish(r);
	expect_closed(pair(BAD_LENGTH), 1);
	expect_closed(pair(MALFORMED), 1);
	expect_closed(pair(PARTIAL), 1);
	r = pair(NORMAL);
	put(r, 1, 0, 2049, 111);
	expect_closed(r, 1);
	r = pair(NORMAL);
	put(r, 0, 1, 12, 991);
	check_packet(r, 0, 1, 12, 991);
	finish(r);
	puts("zypernet radio: ok");
	return 0;
}
