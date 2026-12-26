/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYNC_SCREEN_H
#define ZYPEROS_SYNC_SCREEN_H

/* Sync's screens (DESIGN.md 11.83; src/syncd.h is the engine): MENU >
 * Connections > Sync, its page (Sync On or Off, Status, Sync Now, Devices,
 * What Syncs), the Devices page (each device, Add a Handheld, Add a
 * Phone or Computer), What Syncs' switches, the pairing pages (the Link
 * Cable's panel: a large line, the six digits, what to do, three dots while
 * it waits), the question another handheld's ask brings up on the home, and
 * what a game's start shows: the loading picture while a newer save comes,
 * and the question when two saves of the game met. */

#include <stdbool.h>
#include <stddef.h>

#include "app.h"

/* Once at the start, after the library and the profile: the engine told
 * this handheld's name and the card's systems */
void sync_start(app *a);
/* Every pass out of a game (tick_theme): the engine's tick; what another
 * device's lists or settings brought, shown; another handheld's ask, opened
 * over the home (only on the home itself: `home`) */
void sync_tick(app *a, bool home);

/* MENU's row: whether it is there, its value, whether it is live, and A */
bool sync_row_here(void);
const char *sync_row_value(void);
bool sync_row_live(void);
void sync_row_open(app *a);

/* A game's start (src/launch_screen.c), before anything of its own: a newer
 * save first (B plays without it), then two saves of it asked about. False
 * when the player left the question with B: the game does not start. */
bool sync_before_game(app *a, int sys, int cursor);
/* The device that made the game's auto state, when another one did, as
 * Sync knows it (syncd_state_by), for the start's word on a resume that
 * cannot load (src/dsbios.h); false when none is known */
bool sync_state_from(app *a, int sys, int cursor, char *name, size_t n);
/* The folder its battery save is in (syncd_save_dir) for RUN's saves= */
void sync_save_dir(app *a, int sys, int cursor, char *out, size_t n);
/* The game about to start, noted by Sync (syncd_game_note) */
void sync_game_note(app *a, int sys, int cursor);
/* Syncthing stopped for it, and what had to be done first is (syncd_game_begin):
 * over a second of it the loading picture says that Sync is checking */
void sync_game_begin(app *a);

/* Shots (--sync KIND): a made-up engine (syncd_shot), set before the start,
 * and the page KIND names drawn over the shelf, for tools/i18n-shots.py:
 * page, off, page-up-to-date, page-now (Sync Now running), page-away,
 * devices, devices-away and devices-seen-now (when each was last seen),
 * devices-save-waits (a save here waits for the ones away), what,
 * handheld-looking, -list, -code, -waiting,
 * -paired, -no, incoming, incoming-waiting, computer-looking, -list, -on,
 * -linked, away-qr, away-text, away-asks, conflict, loading-getting,
 * loading-begin, loading-wifi, loading-bios, what-bios, needs-net, turn-on; value-* only the state, for MENU's row
 * (--menu Sync) */
void sync_shot_set(const char *kind);
bool sync_shot(app *a, const char *kind);

#endif
