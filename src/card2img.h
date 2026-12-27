/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CARD2IMG_H
#define ZYPEROS_CARD2IMG_H

/* A picture read or written on either card: the second card's opened
 * through src/card2io.h (no link followed, only a plain file, never a wait
 * on a FIFO), any other with IMG_Load. One is written on either into a file
 * made new. */

#include <SDL.h>
#include <SDL_image.h>
#include <stdio.h>
#include <string.h>

#include "card2io.h"

static inline SDL_Surface *card2_img_load(const char *path)
{
	const char *dot = strrchr(path, '.');
	SDL_RWops *rw;
	FILE *f;

	if (!card2io_rel(path)) return IMG_Load(path);
	if (!(f = card2io_fopen(path, "rb"))) return NULL;
	if (!(rw = SDL_RWFromFP(f, SDL_TRUE))) {
		fclose(f);
		return NULL;
	}
	/* typed by its name, as IMG_Load is */
	return IMG_LoadTyped_RW(rw, 1, dot && !strchr(dot, '/') ? dot + 1 : NULL);
}

/* 0 when written, as IMG_SavePNG, into a new file: `path` must be free */
static inline int card2_img_save_png(SDL_Surface *s, const char *path)
{
	SDL_RWops *rw;
	FILE *f;

	if (!(f = card2io_fopen_new(path))) return -1;
	if (!(rw = SDL_RWFromFP(f, SDL_TRUE))) {
		fclose(f);
		return -1;
	}
	return IMG_SavePNG_RW(s, rw, 1);
}

#endif
