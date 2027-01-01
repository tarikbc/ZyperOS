/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LEVELS_H
#define ZYPEROS_LEVELS_H

/* The launcher's volume and brightness keys, and the boost past the top of
 * each (src/boost.h, DESIGN.md 11.6): every screen's loop calls levels_keys
 * where it called the four nudges, saying where it is (BOOST_OPEN on MP4's
 * screens, BOOST_FILL on MP4's lock screen, BOOST_HIDE in the menus, which
 * is BOOST_OPEN here on Bluetooth, while MP4 is heard behind them or a
 * game is paused under them). The level stays the device's (its nudge applies
 * it, keeps it, shows the bar and says it on the side lights, as before);
 * Bluetooth's red cells live only on the current link and extend the
 * headset's range. Other cells stay in the database beside the level and
 * become MP4's gain (MP4), a port's (the shared file portkeys and the
 * plugin read) and the gamma table's lift. Diatom keeps its own while a game
 * runs and hands it back (src/resident.c); MP4 behind the game hears each of
 * its volume cells at once (levels_game_boost). */

#include <stdbool.h>

#include "boost.h"
#include "osdbar.h"
#include "platform.h"

/* After plat_settings_init: the boosts kept from before, applied */
void levels_init(void);

/* The level keys this frame: presses and held keys as in_repeat sees them,
 * let-goes and the clock. `where` is BOOST_OPEN, BOOST_FILL or BOOST_HIDE
 * for the volume, a HIDE taken as OPEN on Bluetooth, while MP4 is heard
 * (mp4c_heard) or a game is paused (levels_game_paused). The boost on the
 * sound that plays works the same on every screen, the home and the in-game
 * menu included. Brightness opens anywhere, and on MP4's lock screen (FILL),
 * where only the volume keys get through, is left alone. True when a level
 * key did something this frame. */
bool levels_keys(in_state *in, int where);

/* One step of `kind` (OSDBAR_VOLUME, OSDBAR_BRIGHT) with no key: `dir` +1
 * or -1, `held` for a repeat, where the last levels_keys said the keys are.
 * What a key's press does, all of it (the device's level, the boost, the
 * motor's tap, the pop): Left and Right on a level's tile of the Quick
 * Settings sheet. False where nothing moved: the level at its end. A press
 * on the top that charges the boost is no end. */
bool levels_step(int kind, int dir, bool held);

/* Right is held on the tile of `kind`: in the next levels_keys, and in that
 * one alone, it is that level's own key going up held down, so a hold on the
 * tile charges the boost and opens it as the key's does. Said before each
 * pass's levels_keys for as long as it is so; the first one it is not said
 * for is the let-go, whichever screen's it is. */
void levels_hold(int kind);

/* The bar's look for `kind` (OSDBAR_VOLUME, OSDBAR_BRIGHT) now, for
 * plat_draw_osd: false for any other kind */
bool levels_look(int kind, osdbar_look *out);

/* Whether the boost's bar still moves on its own (a charge, an opening, a
 * fold): the bar is drawn every frame until it stops */
bool levels_moving(void);

/* The bar went away: an empty boost closes, a filled one stays */
void levels_bar_gone(void);

/* The output changed (a plug in or out): the volume boost closes, so the
 * new output starts at the top without it (my pick) */
void levels_output_changed(void);

/* Follow the resolved output, including replacement of a headset with the
 * same name. A change closes the old red bar before the first volume write. */
bool levels_bluetooth(bool active, bool fresh);
bool levels_on_bluetooth(void);

/* Diatom's level and boost for `kind` (OSDBAR_VOLUME, OSDBAR_BRIGHT) at
 * the end of a game or a pause: kept and applied here; the level itself is
 * the caller's to apply (plat_volume_set_pct) */
void levels_from_game(int kind, int level, int boost);

/* Steps for Diatom. Bluetooth uses 20 steps in six cells. */
int levels_boost(int kind);

/* A game paused under the screens from now (true) until it goes on or ends
 * (false): the in-game menu and what it opens, the Reset Game question, a
 * port's menu. Their volume keys are the game's (BOOST_OPEN), so a press
 * down empties one cell as in the game, and RESUME hands the cells back. */
void levels_game_paused(bool on);

/* Diatom's volume boost as a running game moves it (its LEVEL line), `kind`
 * OSDBAR_VOLUME: MP4 heard behind the game gets its gain at once, the same
 * cells and gain as on the home. The level, the cells kept and the ports'
 * file wait for the pause or the end (levels_from_game), as the level does.
 * Any other kind does nothing: the brightness's lift is Diatom's own. */
void levels_game_boost(int kind, int boost);

/* A shot of the bar at `level`, with `cells` boost cells open when it is
 * the top (--osd): the device's level is not looked at again */
void levels_shot(int kind, int level, int cells);

#endif
