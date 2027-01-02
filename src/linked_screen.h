/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LINKED_SCREEN_H
#define ZYPEROS_LINKED_SCREEN_H

/* Two Game Boys between two handhelds (MP_CABLED): each plays a game of its own
 * with its own save, on the core that has the cable, and no save goes from one
 * to the other. A guest without the game has a copy of the host's for the match
 * instead (multiplayer_local.c).
 *
 * The games run in step, so a menu on one holds the other one. A link that breaks
 * holds both until it is back, and a game whose other end is gone for good is
 * held until the player has said what is next. */

#include "app.h"
#include "zypernet/launcher/ways.h"

/* The player's own game at `rom`, started for the cable of `room` (MP_READY),
 * which this takes over. Back once that game is over, and the room with it. */
void linked_start(app *a, mp_room *room, const char *rom);
/* Whether `rom`, or with NULL any game, is to start for a cable */
bool linked_starts(const char *rom);
/* That game, held before its first frame: the cable comes and it goes on */
void linked_open(app *a);

/* The game that runs, held under the page that made `room` (MP_CABLED), which
 * this takes over: the cable is in it */
void linked_join(app *a, mp_room *room);

/* A copy of the host's game, held before its first frame, whose `room` stays
 * the caller's. Its file moves to `dir`, the match's own. False when it is not
 * to be played. */
bool linked_copy(app *a, SDL_Texture *bg, mp_room *room, const char *dir);

/* Whether a pause, by what Diatom says it is for, is the cable's: the other one's
 * menu is open (PAUSED for=link); this game is at a transfer and the other one's is
 * not in its two-player mode yet (for=linkwait); the cable's end in this game is
 * gone (for=linklost); or linked_tick asked for it */
bool linked_holds(const char *why);
/* This game is held until that is over. With the other one gone: again, alone, or
 * over */
void linked_hold(app *a, const char *why);
/* In the game and in each screen over it: a cable's new end goes to the game, and
 * a game that plays on by itself is held while the link is broken */
void linked_tick(void);

/* For a shot: "held", "wait", "lost", or "lost-copy", with the other one's name */
void linked_shot(app *a, const char *kind, const char *other);

/* A copy's match is over, as the other player left it: until linked_end */
bool linked_left(void);
/* The game is over, however it ended */
void linked_end(app *a);

/* A cable is in the game: the other one still plays with it */
bool linked_on(void);

#endif
