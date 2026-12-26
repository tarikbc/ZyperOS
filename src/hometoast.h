/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_HOMETOAST_H
#define ZYPEROS_HOMETOAST_H

/* The toast on the launcher's own screens (DESIGN.md 11.7): over whatever is
 * up, under the level bar while that shows, in and out as the bar comes and
 * goes. src/notice.h says what is on it; over a game and a port the same
 * toast is Diatom's and portkeys' to show.
 *
 * They take turns. One that comes while another is up waits for its end and
 * HOMETOAST_GAP_MS more, HOMETOAST_WAIT of them at most, the oldest waiting
 * dropped for a newer one. The same words again, up or waiting, are one
 * toast: up, it is held on from now.
 *
 * The main thread's, all of it. */

#include <SDL.h>
#include <stdbool.h>

#include "notice.h"

#define HOMETOAST_GAP_MS 300
#define HOMETOAST_WAIT   4

/* Says `n` for `hold_ms`. Its strings are copied. `key` is a button by its
 * name, as ui_button takes it ("SELECT"), drawn at the right with `word`,
 * what it is for, beside it; NULL for a toast with neither. The key is a
 * hint only: the screen under it reads the press. */
void hometoast_show(const notice *n, const char *key, const char *word, unsigned hold_ms);

/* A toast's sound, as it comes up: on the launcher's own screens played here,
 * for one over a game asked for as Diatom is handed it, beside the game's own
 * sound as the shutter is. src/uisound.h's uisound_toast says when there is
 * none. */
void toast_sound(const notice *n, bool in_game);

/* Whether one is up, or waits to be */
bool hometoast_on(void);

/* All of them gone at once */
void hometoast_clear(void);

/* Every frame, over the screen and under the level bar (plat_set_overlay's);
 * asks for the frames it needs itself */
void hometoast_draw(SDL_Renderer *r);

/* For the host's pictures: the first one waiting, at rest, and it is gone */
void hometoast_shot(SDL_Renderer *r);

#endif
