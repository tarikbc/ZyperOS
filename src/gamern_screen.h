/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_GAMERN_SCREEN_H
#define ZYPEROS_GAMERN_SCREEN_H

/* Rename (DESIGN.md 11.41, src/gamern.h has the plan): the details page's
 * row above Delete Game. The screen is src/gamern_screen.c. */
#include "app.h"

#include <stdbool.h>
#include <stddef.h>

/* The keyboard on the game's name, then the rename: true when it was
 * renamed, its file's new name in `now`. A toast says what went wrong */
bool game_rename(app *a, int owner, const game_entry *g, char *now, size_t nown);

/* A rename the File Transfer page asked for, when one waits (hare.h): done
 * here by the rules of Rename, or refused with a sentence. Called where no
 * screen holds a game's entry: the main loop, the charging screen's and File
 * Transfer's own */
void game_rename_asked(app *a);

/* A game, or a folder of games, the page moves or renames (hare_set_move):
 * the sentence that refuses it, or NULL; and after, what was noted followed */
const char *game_moving(const char *from, const char *to);
void game_moved(void);
/* The moves noted and not finished (gr_moves_finish), with the second card as
 * it is now; `start_card` at a start, NULL later */
int games_moved_finish(const char *start_card);

#endif
