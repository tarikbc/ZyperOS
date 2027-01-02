/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CLIPCONTROLS_H
#define ZYPEROS_CLIPCONTROLS_H

/* A clip's controls, which are a film's: Diatom plays it, and has no font, no
 * marks and no theme, so each part of a film's controls is drawn here with the
 * code that draws it over a film, off the panel, into the file that
 * diatom/src/clipfoot.h reads. It is drawn for each clip as it starts, so it is
 * in the theme, the language and the size of the screen that are on.
 *
 * A game has one of these keys: X, which saves a clip, at the foot of its
 * rewind, in the same row and drawn by the same code. */

#include <SDL.h>
#include <stdbool.h>
#include <stddef.h>

/* RUN's clipfoot=, added to `keys`, its file written first: `name` is the
 * clip's. Without the file a clip has no controls over it, and plays. */
void clipcontrols_run_key(SDL_Renderer *r, const char *name, char *keys, size_t n);
/* The same key with a game's RUN: its rewind's X alone, its file written where
 * the theme or the language has changed since the last game */
void clipcontrols_rewind_key(SDL_Renderer *r, char *keys, size_t n);
/* The file, for those and for their check; `name` NULL: a game's */
bool clipcontrols_write(SDL_Renderer *r, const char *name, const char *path);

#endif
