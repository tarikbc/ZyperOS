/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RAPLAYING_H
#define ZYPEROS_RAPLAYING_H
#include <stdbool.h>

/* What is being played, told to RetroAchievements while it is played: the
 * profile's "currently playing", and what reads it (a Discord status made
 * from the account, for one).
 *
 * Two requests, the ones every RetroAchievements client makes: `startsession`
 * once the game runs, then a `ping` with "Playing <title>" at 30 seconds and
 * every two minutes after. All of it on a thread of its own, after the game
 * is on screen, so a start waits for none of it. Nothing is kept for later:
 * with no network, or signed out, nothing is said, and a network that comes
 * up in the middle of a game is found at the next look.
 *
 * Two things have to be so before anything is said, in either order: the
 * emulator has said RUNNING, so a game it refused was never played; and the
 * game's achievement set is here, since the set is where its RetroAchievements
 * id comes from, and a first play's lands behind the game. Main thread only,
 * all of these, and none of them waits. */

/* MENU > Connections > RetroAchievements > Show Game on Profile, in the
 * device database as "on" or "off". Off, neither request is made, and a game
 * running then is not told again.
 *
 * Never chosen, it is On for a sign-in made here, as in other clients, which
 * writes it down, and the row under the account says so. An account that was
 * here with no choice written signed in before there was one to make, or came
 * by Sync: that one is Off until the player turns it on. */
#define RA_PLAYING_KEY "cheevos.playing"
bool ra_playing_shown(void);
/* As saved, by the account as it is now: after ra_creds_load, and again when
 * an account comes or goes */
void ra_playing_load(void);
/* The player's switch. False when it could not be saved, and it is then as it
 * was: a switch that read Off would be On again at the next start */
bool ra_playing_set(bool on);
/* A sign-in that worked, on a handheld that had no account */
void ra_playing_signed_in(void);

/* The game sent to the emulator, once its set is here: its RetroAchievements
 * id, its ROM's hash ("" or NULL where unknown) and its title. Replaces the
 * one before, and is told once ra_playing_look finds it running */
void ra_playing_game(int game, const char *hash, const char *title);
/* From the game's tick: `runs` whether the emulator has said RUNNING */
void ra_playing_look(bool runs);
/* A menu, the lock or a shut lid holds the game: no pings until it goes on */
void ra_playing_pause(bool paused);
/* The game is over, or never started */
void ra_playing_stop(void);
/* The launcher is on its way out: told, not waited for */
void ra_playing_quit(void);

#endif
