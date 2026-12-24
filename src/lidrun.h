/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_LIDRUN_H
#define ZYPEROS_LIDRUN_H

/* The lid (src/lid.h), the launcher's half: its frame at the end of every
 * screen's plat_input_poll, what it darkens, saves and waits for, and the same
 * over a running game. Nothing of it runs on a handheld whose profile has no
 * lid. */
#include "app.h"

#include <stdbool.h>

/* After the input and the profile. A profile whose lid is only watched can be
 * told to sleep, or one that sleeps only to watch, by ZYPEROS_LID=sleep or
 * watch in the environment (a test card's device.sh). ZYPEROS_LID_FAKE=DIR
 * gives any build a lid of files: DIR/lid holds 1 while it is shut, and
 * DIR/power is its /sys/power; with it, ZYPEROS_LID_OFF_S is the profile's
 * lid_off_s. */
void lid_init(app *a);

/* The game that runs, made safe as the lid shuts: called with the game paused,
 * and again before the handheld turns off if it answered false, that not all
 * of it is on the card. NULL when none runs. */
void lid_on_save(bool (*save)(void *ctx), void *ctx);

/* The launcher's slice of a running game (on_game_tick): the lid shut over it
 * asks it to pause ("lid"), and the wait's caller holds it (game_lid) */
void lid_game_tick(void);
/* The game is held for the lid, in game_lid's own loop: true from its start to
 * its end, and no lock is put over it */
void lid_game_held(bool on);

/* The charging screen is up: the handheld is off to its player, and a charger
 * taken out turns it off. It waits awake for that, the lid shut or not. */
void lid_stay_up(bool on);

#endif
