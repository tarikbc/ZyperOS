/* SPDX-License-Identifier: GPL-3.0-only */
/* A capture at the other end of a socket pair, and a panel that is a queue of
 * flips, for the checks of what goes up while one looks (src/private.c over
 * src/capsay.c): tools/private-gate-check.c and tools/capjoin-check.c. Each
 * says its name first (GATE_CHECK). Plain C. */
#ifndef PRIVATE_CAPTURE_H
#define PRIVATE_CAPTURE_H

#include "capsay.h"
#include "capshare.h"
#include "private.h"

#include <pthread.h>
#include <stdio.h>
#include <sys/socket.h>
#include <time.h>

static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("  FAIL " GATE_CHECK ": " __VA_ARGS__); putchar('\n'); } } while (0)

/* ---- the capture ---------------------------------------------------------- */

static int g_end = -1;                  /* its end of the pair */
static int g_front = -1;                /* borrowed from capsay while joined */
static _Atomic int g_answers;           /* false: it reads and says nothing */
static _Atomic int g_met;               /* false: it has not looked at its door yet */
static _Atomic int g_blocked;
static _Atomic int g_hidden;            /* what it does with the panel now */
static _Atomic int g_live;              /* ...and it is only for who watches now */
static _Atomic int g_hides, g_clears, g_lives;
static pthread_t g_th;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_done = PTHREAD_COND_INITIALIZER;
static bool g_drained;

static inline void *capture(void *arg)
{
	cap_hello h;
	cap_welcome w = { .magic = CAP_MAGIC, .version = CAP_VERSION, .ok = 1 };
	uint32_t owed[64];
	int n = 0, i;

	(void)arg;
	while (!g_met) nanosleep(&(struct timespec){ 0, 1000000L }, NULL);
	if (recv(g_end, &h, sizeof h, 0) != (ssize_t)sizeof h || h.magic != CAP_MAGIC || h.role != CAP_SCREEN) return NULL;
	if (send(g_end, &w, sizeof w, 0) < 0) return NULL;
	for (;;) {
		cap_say m;
		const ssize_t got = recv(g_end, &m, sizeof m, 0);
		const bool drain = got == (ssize_t)sizeof m && m.say == 0;

		if (got != (ssize_t)sizeof m || m.say > CAP_SENSITIVE) break;
		if (!drain && n < 64) owed[n++] = m.say;
		if (!g_answers) continue;
		for (i = 0; i < n; i++) {
			m.say = owed[i];
			g_blocked = m.say == CAP_HIDE;
			g_hidden = m.say == CAP_HIDE || m.say == CAP_SENSITIVE;
			g_live = m.say == CAP_LIVE;
			if (g_hidden) g_hides++; else if (g_live) g_lives++; else g_clears++;
			if (send(g_end, &m, sizeof m, 0) != (ssize_t)sizeof m) return NULL;
		}
		n = 0;
		if (drain) {
			pthread_mutex_lock(&g_lock);
			g_drained = true;
			pthread_cond_signal(&g_done);
			pthread_mutex_unlock(&g_lock);
		}
	}
	return NULL;
}

static inline bool start_as(bool busy)
{
	int p[2];

	if (socketpair(AF_UNIX, CAP_SOCK_KIND, 0, p) != 0) { perror("socketpair"); return false; }
	g_front = p[0];
	g_end = p[1];
	g_answers = 1;
	g_met = !busy;
	/* Another program's word has it look, where it was there before */
	g_blocked = 0;
	g_hidden = !busy;
	g_live = 0;
	g_hides = g_clears = g_lives = 0;
	pthread_create(&g_th, NULL, capture, NULL);
	return private_begin_on(p[0], "check");
}

static inline bool start(void) { return start_as(false); }

/* A check-only word after the real ones. The capture signals once it has
 * sent all their answers. Leave the answers for the launcher to read. */
static inline void settle(void)
{
	const cap_say drain = { 0 };
	struct timespec end;

	clock_gettime(CLOCK_REALTIME, &end);
	end.tv_sec += PRIVATE_WAIT_MS / 1000;
	end.tv_nsec += (PRIVATE_WAIT_MS % 1000) * 1000000L;
	if (end.tv_nsec >= 1000000000L) { end.tv_sec++; end.tv_nsec -= 1000000000L; }
	pthread_mutex_lock(&g_lock);
	g_drained = false;
	if (capsay_on() && send(g_front, &drain, sizeof drain, 0) == (ssize_t)sizeof drain) {
		while (!g_drained && pthread_cond_timedwait(&g_done, &g_lock, &end) == 0) { }
	}
	CHECK(g_drained, "the capture did not finish answering");
	pthread_mutex_unlock(&g_lock);
}

/* ---- the panel ------------------------------------------------------------- */

/* What is on it, what a flip is under way for, and the newest waiting behind
 * that one: a swap never waits (SDL's turned swap) */
static bool g_glass, g_queued, g_ready, g_has_queued, g_has_ready;
static bool g_lands = true;
static int  g_landings;

static inline void vblank(void)
{
	if (g_has_queued) { g_glass = g_queued; g_has_queued = false; }
}

static inline void swap(bool secret)
{
	g_ready = secret;
	g_has_ready = true;
	if (!g_has_queued) { g_queued = g_ready; g_has_queued = true; g_has_ready = false; }
}

/* On the panel, by the display's word: a refresh goes by */
static inline bool landed(int ms)
{
	(void)ms;
	g_landings++;
	if (!g_lands) return false;
	vblank();
	return true;
}

/* One frame as src/platform.c takes it: what went up is what was drawn, or
 * black; the capture never sees a secret */
static inline bool frame(bool secret, const char *when)
{
	bool up;

	if (secret) private_mark();
	up = private_may_show();
	CHECK(!(secret && up && private_on() && !g_hidden), "%s: a secret goes up and the capture looks", when);
	swap(secret && up);
	private_shown(landed);
	return up;
}

static inline long ms_now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

#endif
