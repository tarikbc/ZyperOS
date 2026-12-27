/* SPDX-License-Identifier: GPL-3.0-only */
/* See card2grey.h. */
#include "card2grey.h"

void card2_grey_surface(SDL_Surface *s)
{
	if (!s || SDL_LockSurface(s) != 0) return;
	for (int y = 0; y < s->h; y++) {
		Uint8 *row = (Uint8 *)s->pixels + (size_t)y * s->pitch;

		for (int x = 0; x < s->w; x++) {
			Uint32 *px = (Uint32 *)(row + (size_t)x * s->format->BytesPerPixel), c;
			Uint8 r, g, b, al, l;

			if (s->format->BytesPerPixel != 4) break;
			c = *px;
			SDL_GetRGBA(c, s->format, &r, &g, &b, &al);
			/* Rec. 601's weights, then at CARD2_GREY_LIGHT of its light */
			l = (Uint8)((r * 77u + g * 150u + b * 29u) / 256u * CARD2_GREY_LIGHT / 100u);
			*px = SDL_MapRGBA(s->format, l, l, l, al);
		}
	}
	SDL_UnlockSurface(s);
}
