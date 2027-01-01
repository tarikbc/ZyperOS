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
 * toast: up, it is held on from now. And one that answers a press (`quiet`)
 * takes the place of another that did, where it is: "Plays next" pressed on
 * three songs is not three toasts to sit through.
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
 * hint only: the screen under it reads the press. `hold_ms` 0 holds it for as
 * long as there is to read: **hold-short** for one line, **hold-long** for
 * two and **hold-line** more for each after. */
void hometoast_show(const notice *n, const char *key, const char *word, unsigned hold_ms);

/* The UI's own words, whole: the news, then after a '\n' each further fact on
 * a line of its own. `quiet` for one that answers a press. */
void hometoast_say(toastart_id art, toast_tone tone, const char *text, bool quiet);

/* A toast's sound, as it comes up: on the launcher's own screens played here,
 * for one over a game asked for as Diatom is handed it, beside the game's own
 * sound as the shutter is. src/uisound.h's uisound_toast says when there is
 * none. */
void toast_sound(const notice *n, bool in_game);

/* Whether one is up, or waits to be */
bool hometoast_on(void);

/* The first one is up and has come to rest, in the frame last drawn: a wait
 * that stops the drawing leaves it standing whole */
bool hometoast_stands(void);

/* Is this button actually offered on the visible toast? Waiting notices
 * and notices whose time has ended have no shortcut. */
bool hometoast_offers(toastart_id art, const char *key);

/* The one with these words gone, up or waiting; false with none */
bool hometoast_drop(const char *head, const char *body);

/* All of them gone at once */
void hometoast_clear(void);

/* Every frame, over the screen and under the level bar (plat_set_overlay's);
 * asks for the frames it needs itself */
void hometoast_draw(SDL_Renderer *r);

/* `n` at rest at `alpha` of its opacity, its foot at `foot`, for a message
 * that stands with something of its screen's and not on a clock of its own:
 * MP4's word on a video it cannot carry. One at a time. */
void hometoast_lay(SDL_Renderer *r, const notice *n, float alpha, int foot);

/* The toast something lives on: the song pop-up's and the library's, whose
 * Zyper hops, whose names slide and whose count runs, which a picture made
 * once cannot do. Draws the slab where a toast stands, `rise` above it, and
 * the news on it; the rest is the caller's, at the places `at` names.
 *
 * A news longer than the room slides, `phase` ms into its way. `stand_w` is
 * the empty tile's width in units, 0 for none, `detail_w` the line under the
 * news's. */
typedef struct {
	int x, top;              /* the detail's left and its line's top (ui_text) */
	int w;                   /* the room it has */
	float cx, cy;            /* the tile's middle */
} toast_live;
bool hometoast_live(SDL_Renderer *r, const char *news, int stand_w, int detail_w, unsigned phase,
                    float alpha, float rise, toast_live *at);

/* The toast over the top bar in this frame, for the clock and the battery to
 * go as it comes (src/topbar.c): from where to where in units, and how much of
 * it there is, 0 for none. The bar is drawn before it. */
float hometoast_over_bar(int *x0, int *x1);

/* How far past the room `news` or `detail` runs, for how long a sliding name
 * is held (ui_pingpong_reach) */
int hometoast_over(const char *news, const char *detail, int stand_w);

/* For the host's pictures: the first one waiting, at rest or as it is
 * --toast-ms after it came, and it is gone */
extern int hometoast_shot_ms;    /* -1 at rest */
void hometoast_shot(SDL_Renderer *r);

/* The newest one, whole, into the frame being made, and all of them gone: for
 * a page that stays on the panel when the launcher is not there to take it
 * down (a port's loading page). False for none, for one whose time is over,
 * and for a picture's, which is no news of what goes on. */
bool hometoast_into(SDL_Renderer *r);

#endif
