/* SPDX-License-Identifier: GPL-3.0-only */
/* What is being played, told to RetroAchievements (src/raplaying.c), with a
 * stand-in for curl that writes down what it is asked, and one for the device
 * database, which can lose the key or refuse a write. Makes no request. */
#include "../src/raplaying.h"
#include "../src/db.h"
#include "../src/net.h"
#include "../src/rafetch.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool g_in = true, g_up = true;
static int  g_http = 200, g_slow;
static char g_log[64][256];
static SDL_atomic_t g_n;
static int  g_bad;

/* The device database's one key here: "" is none */
static char g_saved[8];
static bool g_full;

bool ra_signed_in(void) { return g_in; }
void ra_creds_copy(char *u, size_t un, char *t, size_t tn) { snprintf(u, un, "me"); snprintf(t, tn, "tok"); }
bool net_online(void) { return g_up; }
db *db_dev(void) { return NULL; }
bool db_has(db *d, const char *key) { (void)d; return !strcmp(key, "cheevos.playing") && g_saved[0]; }
bool db_get_str(db *d, const char *key, char *out, size_t n, const char *fallback)
{
	bool has = db_has(d, key);

	snprintf(out, n, "%s", has ? g_saved : fallback);
	return has;
}
bool db_set_str(db *d, const char *key, const char *val)
{
	(void)d;
	if (g_full || strcmp(key, "cheevos.playing")) return false;
	snprintf(g_saved, sizeof g_saved, "%s", val);
	return true;
}
long net_post_answer(const net_field *f, int n, char *out, size_t outn, int t, int *http)
{
	int at = SDL_AtomicGet(&g_n), i;
	(void)out; (void)outn; (void)t;
	g_log[at][0] = 0;
	for (i = 0; i < n; i++) {
		strcat(g_log[at], f[i].k); strcat(g_log[at], "="); strcat(g_log[at], f[i].v); strcat(g_log[at], "&");
	}
	SDL_AtomicAdd(&g_n, 1);
	if (g_slow) SDL_Delay(g_slow);
	*http = g_http;
	return g_http == 200 ? 2 : -1;
}
#define N SDL_AtomicGet(&g_n)
static void ok(bool c, const char *what)
{
	printf("%s: %s\n", c ? "ok" : "FAIL", what);
	if (!c) { g_bad++; for (int i = 0; i < N; i++) printf("   %d %s\n", i, g_log[i]); }
}
static void reset(void) { ra_playing_stop(); SDL_Delay(30); SDL_AtomicSet(&g_n, 0); }
/* A game with its set here, running */
static void start(int game, const char *hash, const char *title)
{
	ra_playing_game(game, hash, title);
	ra_playing_look(true);
}

static void telling(void)
{
	Uint32 t;
	/* first ping 100 ms, then every 200 */
	t = SDL_GetTicks(); g_slow = 60;
	start(14402, "abc", "Dragster & \"Co\"");
	ok(SDL_GetTicks() - t < 30, "a start waits for no request");
	SDL_Delay(30);
	ok(N == 1 && !strcmp(g_log[0], "r=startsession&u=me&t=tok&g=14402&h=0&m=abc&"), "the session, with the game and its hash");
	g_slow = 0; SDL_Delay(170);
	ok(N == 2 && !strcmp(g_log[1], "r=ping&u=me&t=tok&g=14402&h=0&x=abc&m=Playing Dragster & \"Co\"&"), "the first ping, with the title");
	SDL_Delay(200); ok(N == 3, "then one an interval");
	ra_playing_pause(true); SDL_Delay(450); ok(N == 3, "none while the game is held");
	ra_playing_pause(false); SDL_Delay(40); ok(N == 4, "the one that came due, as it goes on");
	reset(); SDL_Delay(300); ok(N == 0, "none once the game is over");
	start(1, "", "A"); SDL_Delay(30); start(2, NULL, "B"); SDL_Delay(30);
	ok(N == 2 && strstr(g_log[1], "r=startsession&u=me&t=tok&g=2&h=0&") , "another game takes its place, with no hash");
	reset(); g_up = false; start(3, "h", "C"); SDL_Delay(250); ok(N == 0, "offline says nothing");
	g_up = true; SDL_Delay(130); ok(N == 1 && strstr(g_log[0], "startsession"), "a network that comes up is found");
	reset(); g_http = 401; start(4, "h", "D"); SDL_Delay(400); ok(N == 1, "a refusal is not asked again");
	reset(); g_http = 0; start(5, "h", "E"); SDL_Delay(250); ok(N >= 2 && N <= 4 && strstr(g_log[1], "startsession"), "no answer is asked again, the session first");
	g_http = 200; reset(); g_in = false; start(6, "h", "F"); SDL_Delay(200); ok(N == 0, "signed out says nothing");
	g_in = true; start(0, "h", "G"); SDL_Delay(100); ok(N == 0, "no id, nothing said");
	reset();
}

/* RUNNING and the set, in either order */
static void both(void)
{
	int i;

	ra_playing_game(20, "h", "J");
	for (i = 0; i < 5; i++) { ra_playing_look(false); SDL_Delay(30); }
	ok(N == 0, "sent and not running yet: nothing said");
	ra_playing_look(true); SDL_Delay(30);
	ok(N == 1 && strstr(g_log[0], "g=20&"), "a RUNNING that takes its time: said then");
	ra_playing_look(true); ra_playing_look(true); SDL_Delay(30);
	ok(N == 1, "and once, however often it is looked at");
	reset();

	ra_playing_game(21, "h", "K"); ra_playing_look(false); ra_playing_stop();
	ra_playing_look(true); SDL_Delay(150);
	ok(N == 0, "a load the emulator refused: nothing said, nor by the next game's RUNNING");
	ra_playing_game(21, "h", "K"); ra_playing_look(false); ra_playing_look(true); SDL_Delay(30);
	ok(N == 1 && strstr(g_log[0], "g=21&"), "its second try, which ran: said once");
	reset();

	ra_playing_look(false); ra_playing_look(true); SDL_Delay(60);
	ok(N == 0, "a first play with no set yet: nothing said");
	ra_playing_game(22, "h", "L"); ra_playing_look(true); SDL_Delay(30);
	ok(N == 1 && strstr(g_log[0], "g=22&"), "its set, landed behind the game: said");
	reset();
	ra_playing_game(23, "h", "M"); ra_playing_look(false); SDL_Delay(60);
	ok(N == 0, "a set that lands before RUNNING waits for it");
	ra_playing_pause(true); ra_playing_pause(false); ra_playing_look(true); SDL_Delay(30);
	ok(N == 1, "through a menu opened over the load too");
	reset();
}

/* Show Game on Profile */
static void row(void)
{
	ra_playing_set(false);
	start(8, "h", "I"); SDL_Delay(250);
	ok(N == 0 && !ra_playing_shown(), "off: nothing said");
	ok(ra_playing_set(true) && ra_playing_shown() && !strcmp(g_saved, "on"), "on, saved");
	start(8, "h", "I"); SDL_Delay(30); ok(N == 1, "on: said");
	ok(ra_playing_set(false) && !strcmp(g_saved, "off"), "off, saved");
	SDL_Delay(300); ok(N == 1, "turned off in a game: no ping after");
	ra_playing_load(); ok(!ra_playing_shown(), "off after a restart");
	reset();

	/* A write the card refuses: the switch is what the next start finds */
	ra_playing_set(true); g_full = true;
	ok(!ra_playing_set(false), "a switch that was not saved says so");
	ok(ra_playing_shown(), "and has not moved to an Off that would be On again");
	ra_playing_load(); ok(ra_playing_shown(), "the next start finds the same");
	g_full = false; ra_playing_set(false); g_full = true;
	ok(!ra_playing_set(true) && !ra_playing_shown(), "nor to an On that was not saved");
	g_full = false;

	/* Nothing chosen yet */
	g_saved[0] = 0; g_in = true; ra_playing_load();
	ok(!ra_playing_shown(), "an account signed in before the update: Off");
	start(9, "h", "N"); SDL_Delay(150); ok(N == 0, "and nothing said for it");
	reset();
	g_in = false; ra_playing_load();
	ok(ra_playing_shown(), "no account: On, as a sign-in makes it");
	g_in = true; ra_playing_signed_in();
	ok(ra_playing_shown() && !strcmp(g_saved, "on"), "a new sign-in: On, and written down");
	ra_playing_load(); ok(ra_playing_shown(), "On after a restart");
	ra_playing_set(false); g_in = false; ra_playing_load(); g_in = true; ra_playing_signed_in();
	ok(!ra_playing_shown() && !strcmp(g_saved, "off"), "an Off that was chosen stands through a sign-out and a sign-in");
	g_saved[0] = 0; g_in = false; ra_playing_load(); g_in = g_full = true; ra_playing_signed_in();
	ok(!ra_playing_shown(), "a new sign-in the card would not take: Off, as the next start finds it");
	g_full = false; strcpy(g_saved, "o?"); ra_playing_load();
	ok(!ra_playing_shown(), "a word that is neither: Off");
}

int main(void)
{
	ok(ra_playing_set(true), "a card that takes the setting");
	telling();
	both();
	row();
	ra_playing_set(true);
	start(7, "h", "H"); ra_playing_quit();
	SDL_Delay(100);
	printf(g_bad ? "%d failed\n" : "all passed\n", g_bad);
	return g_bad != 0;
}
