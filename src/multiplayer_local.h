/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MULTIPLAYER_LOCAL_H
#define ZYPEROS_MULTIPLAYER_LOCAL_H

#include "app.h"
#include "game_menu.h"
#include "zypernet/launcher/ways.h"

typedef enum mp_local_mode { MP_PHONE, MP_USB, MP_TURNS, MP_WIRELESS } mp_local_mode;

/* A fresh match on this handheld. True once the game went into play.
 * No existing save, state or persistent game option is selected here. */
bool multiplayer_local(app *a, const system_cfg *s, const game_entry *g, mp_local_mode mode, zn_path *ready);

/* The same with the other handheld of a session that is ready (MP_READY):
 * the DS's over its own radio, a copy of the host's game for a Game Boy
 * without one, every other one the same game on both. One menu, one way out.
 * It says by itself what went wrong. The room stays the caller's to close, and
 * its way is moved along until the match is over; `game` is this handheld's
 * own: the one that it hosts, and a DS guest's, which each play from their
 * own save. NULL for a guest's copy. */
bool multiplayer_wireless(app *a, mp_room *room, const game_entry *game);

/* The match this handheld is in, from its start to its end, NULL for none:
 * what the in-game menu and Quick Settings are about then (under_sys,
 * under_game), and what rests in them (gm_row_rests). */
typedef struct {
	int sys;                 /* its system's place in sys.systems[] */
	const game_entry *game;  /* NULL: the other handheld's, a file of this match alone */
	gm_match match;
	/* A Game Boy's own game with the cable in it (linked_screen.h), started as
	 * any other and the shelf's as ever: no `sys` and `game` here, and its
	 * saves, its states and its achievements are the player's own */
	bool own_saves;
	/* A DS's own game: its in-game save is the player's, and all else is of
	 * this match alone, as a state or a cheat would part it from the radio */
	bool own_battery;
} match_play;
const match_play *match_playing(void);
/* One whose states, achievements and settings are of this match alone, and its
 * in-game save too without own_battery */
bool match_temporary(void);
/* The cable came into the game that runs, or is out of it */
void match_linked(bool on, bool own);

/* Two linked Game Boy games have begun: what both players do next is said
 * once, as it is for a DS match's */
void multiplayer_link_tip(void);

/* From the game tick while the resident owns the screen. */
void multiplayer_local_tick(void);
/* From every screen's (tick_theme): a match that the other handheld ended
 * closes the menus and the pages over it. */
void multiplayer_match_tick(void);
/* When a page over a match that stands says something. A break shows nothing for
 * its first two seconds: ZyperNet says it once it has heard nothing for 750 ms
 * (carry.c). And a game that stands on a good link for a second, which is longer
 * than any answer takes (Diatom's RADIO_AWAY_US), stands for the other player. */
enum { HELD_SHOWS_MS = 1250, HELD_STANDS_MS = 1000 };

#ifdef ZYPEROS_DESK
void multiplayer_held_shot(app *a);
void multiplayer_away_shot(app *a, bool cable);
/* The match that the shot of a menu is over */
void multiplayer_match_shot(int sys, const game_entry *game, gm_match match);
#endif

#endif
