/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_GAMEDEL_SCREEN_H
#define ZYPEROS_GAMEDEL_SCREEN_H

/* Delete Game (DESIGN.md 11.31, src/gamedel.h has the plan): the details
 * page's last row, its question and the yes. The screen is
 * src/gamedel_screen.c; the Storage page and the Cover and Video page ask
 * the same question. */
#include "app.h"
#include "menu.h"
#include "panel.h"

#include <stdbool.h>
#include <stddef.h>

/* One frame of the question over the shelf, Cancel focused, for a shot */
void delete_ask_preview(app *a);
/* Whether a game deleted now leaves its saves and states, here and on the
 * other devices: Sync is on (DESIGN.md 11.83) */
bool game_delete_keeps_saves(void);
/* The yes: true when the game went; with `say` a toast says that it is
 * happening, then what came of it */
bool game_delete_now(app *a, int owner, const game_entry *g, bool say);
/* A on Delete Game, said the same: true when the game went */
bool game_delete(app *a, int owner, const game_entry *g);
/* "Deleted", and what the card has back */
void deleted_say(unsigned long long bytes);

#endif
