/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CARD2GREY_H
#define ZYPEROS_CARD2GREY_H

#include <SDL.h>

/* A grey game's picture, its cover or its card, made grey in place (the
 * lab's grayscale at 75% of its light: DESIGN.md "A second card"), before
 * it is a texture: every view draws a grey game's from it. Pixels alone, nothing of the
 * launcher's, so an art worker makes one too (src/texload.c) */
void card2_grey_surface(SDL_Surface *s);
#define CARD2_GREY_LIGHT 75

#endif
