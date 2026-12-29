/* SPDX-License-Identifier: GPL-3.0-only */
#include "raplaying.h"

#include "db.h"
#include "net.h"
#include "rafetch.h"
#include "wipe.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>

/* rcheevos' own times: the first ping 30 seconds in, then one every two
 * minutes. A check builds with short ones. */
#ifndef PLAYING_FIRST_MS
#define PLAYING_FIRST_MS 30000
#endif
#ifndef PLAYING_EVERY_MS
#define PLAYING_EVERY_MS 120000
#endif
#define PLAYING_TIMEOUT_S 15

typedef struct {
	int  game;                       /* 0: none */
	char hash[33];
	char title[128];
	char user[RA_USER_MAX], token[RA_TOKEN_MAX];
} playing;

/* Main thread only */
static bool        g_shown;          /* Show Game on Profile */
static playing     g_known;          /* a game not told yet, its account not in it */
static SDL_Thread *g_thread;
static SDL_mutex  *g_lock;
static SDL_cond   *g_wake;

/* Under g_lock */
static playing  g_now;
static unsigned g_run;               /* one more for each start and stop */
static bool     g_paused, g_quit;

typedef enum { SAID, NOT_SAID, REFUSED } answer;

/* One request. `start`: the session's first, else a ping. */
static answer say(const playing *p, bool start)
{
	char id[16], msg[160];
	/* startsession's answer lists the unlocks the account holds, which
	 * nothing here reads: room for a big set's, so it counts as answered */
	static char body[65536];
	net_field f[7];
	int n = 0, http = 0;

	if (!net_online()) return NOT_SAID;
	snprintf(id, sizeof id, "%d", p->game);
	snprintf(msg, sizeof msg, "Playing %s", p->title);

	f[n].k = "r"; f[n++].v = start ? "startsession" : "ping";
	f[n].k = "u"; f[n++].v = p->user;
	f[n].k = "t"; f[n++].v = p->token;
	f[n].k = "g"; f[n++].v = id;
	f[n].k = "h"; f[n++].v = "0";        /* softcore, the only mode here */
	/* The hash is `m` to startsession and `x` to ping, whose `m` is the text */
	if (p->hash[0]) { f[n].k = start ? "m" : "x"; f[n++].v = p->hash; }
	if (!start && p->title[0]) { f[n].k = "m"; f[n++].v = msg; }

	if (net_post_answer(f, n, body, sizeof body, PLAYING_TIMEOUT_S, &http) >= 0 ||
	    (http >= 200 && http < 300))
		return SAID;
	/* The account's or the game's own refusal: asked again it is the same.
	 * 429 is "later", and the next look is that. */
	if (http >= 400 && http < 500 && http != 429 && http != 408) return REFUSED;
	return NOT_SAID;
}

static int worker(void *unused)
{
	(void)unused;
	SDL_LockMutex(g_lock);
	while (!g_quit) {
		playing p;
		unsigned run;
		Uint32 due;
		bool started = false, first = true;

		if (!g_now.game) { SDL_CondWait(g_wake, g_lock); continue; }
		p = g_now;
		run = g_run;
		due = SDL_GetTicks();            /* the session's start, at once */

		while (!g_quit && run == g_run) {
			Sint32 left = (Sint32)(due - SDL_GetTicks());
			answer a;

			/* Held: however long it lasts, the first thing after it is
			 * the ping that came due meanwhile */
			if (g_paused) { SDL_CondWait(g_wake, g_lock); continue; }
			if (left > 0) { SDL_CondWaitTimeout(g_wake, g_lock, (Uint32)left); continue; }

			SDL_UnlockMutex(g_lock);
			a = say(&p, !started);
			SDL_LockMutex(g_lock);

			if (a == REFUSED) {
				fprintf(stderr, "ra: \"playing\" refused for game %d; not said again\n", p.game);
				if (run == g_run) g_now.game = 0;
				break;
			}
			if (a == SAID && !started) {
				started = true;
				fprintf(stderr, "ra: playing %d, %s\n", p.game, p.title);
			} else if (a == SAID) {
				first = false;
			}
			/* Nothing said yet looks again as soon as a first ping would */
			due = SDL_GetTicks() + (first ? PLAYING_FIRST_MS : PLAYING_EVERY_MS);
		}
		wipe(&p, sizeof p);
	}
	SDL_UnlockMutex(g_lock);
	return 0;
}

static bool running(void)
{
	if (g_thread) return true;
	if (!g_lock && !(g_lock = SDL_CreateMutex())) return false;
	if (!g_wake && !(g_wake = SDL_CreateCond())) return false;
	g_thread = SDL_CreateThread(worker, "zyperos-playing", NULL);
	return g_thread != NULL;
}

bool ra_playing_shown(void) { return g_shown; }

static void show(bool on)
{
	g_shown = on;
	if (!on) ra_playing_stop();
}

void ra_playing_load(void)
{
	char v[8];

	db_get_str(db_dev(), RA_PLAYING_KEY, v, sizeof v, "");
	show(v[0] ? !strcmp(v, "on") : !ra_signed_in());
}

bool ra_playing_set(bool on)
{
	if (!db_set_str(db_dev(), RA_PLAYING_KEY, on ? "on" : "off")) {
		fprintf(stderr, "ra: Show Game on Profile was not saved, and stays %s\n", g_shown ? "on" : "off");
		return false;
	}
	show(on);
	return true;
}

void ra_playing_signed_in(void)
{
	/* What was chosen before stands. Not written down, it is Off, as the
	 * next start would find it */
	if (!db_has(db_dev(), RA_PLAYING_KEY) && !ra_playing_set(true)) show(false);
}

static void start(void)
{
	if (!g_shown || !ra_signed_in() || !running()) { ra_playing_stop(); return; }
	SDL_LockMutex(g_lock);
	g_now = g_known;
	ra_creds_copy(g_now.user, sizeof g_now.user, g_now.token, sizeof g_now.token);
	g_paused = false;
	g_run++;
	SDL_CondSignal(g_wake);
	SDL_UnlockMutex(g_lock);
	g_known.game = 0;
}

void ra_playing_game(int game, const char *hash, const char *title)
{
	ra_playing_stop();
	if (game <= 0) return;
	g_known.game = game;
	snprintf(g_known.hash, sizeof g_known.hash, "%s", hash ? hash : "");
	snprintf(g_known.title, sizeof g_known.title, "%s", title ? title : "");
}

void ra_playing_look(bool runs)
{
	if (runs && g_known.game) start();
}

void ra_playing_pause(bool paused)
{
	if (!g_thread) return;
	SDL_LockMutex(g_lock);
	g_paused = paused;
	SDL_CondSignal(g_wake);
	SDL_UnlockMutex(g_lock);
}

void ra_playing_stop(void)
{
	g_known.game = 0;
	if (!g_thread) return;
	SDL_LockMutex(g_lock);
	memset(&g_now, 0, sizeof g_now);
	g_paused = false;
	g_run++;
	SDL_CondSignal(g_wake);
	SDL_UnlockMutex(g_lock);
}

void ra_playing_quit(void)
{
	if (!g_thread) return;
	SDL_LockMutex(g_lock);
	g_quit = true;
	SDL_CondSignal(g_wake);
	SDL_UnlockMutex(g_lock);
	SDL_DetachThread(g_thread);
	g_thread = NULL;
}
