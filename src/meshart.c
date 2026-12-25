/* SPDX-License-Identifier: GPL-3.0-only */
/* Private Network's pictures (src/meshart.h) */
#include "meshart.h"

#include <math.h>
#include <string.h>

#include "design.h"
#include "pixelart.h"
#include "theme.h"
#include "ui.h"

typedef struct { const char *const *rows; int w, h; } sprite;

static const sprite THINGS[] = {
	[MA_HANDHELD] = { PIXEL_THINGS_HANDHELD, PIXEL_THINGS_HANDHELD_W, PIXEL_THINGS_HANDHELD_H },
	[MA_LAPTOP]   = { PIXEL_THINGS_LAPTOP, PIXEL_THINGS_LAPTOP_W, PIXEL_THINGS_LAPTOP_H },
	[MA_PHONE]    = { PIXEL_THINGS_PHONE, PIXEL_THINGS_PHONE_W, PIXEL_THINGS_PHONE_H },
	[MA_SERVER]   = { PIXEL_THINGS_SERVER, PIXEL_THINGS_SERVER_W, PIXEL_THINGS_SERVER_H },
};

meshart_thing meshart_of(const char *os)
{
	if (!strcmp(os, "ios") || !strcmp(os, "android")) return MA_PHONE;
	if (!strcmp(os, "linux")) return MA_SERVER;
	return MA_LAPTOP;
}

static bool filled(const sprite *s, int x, int y)
{
	return x >= 0 && y >= 0 && x < s->w && y < s->h && s->rows[y][x] != '.';
}

/* The letter at a cell: the thing's own, the outline's beside one, or none */
static char letter(const sprite *s, int x, int y)
{
	if (filled(s, x, y)) return s->rows[y][x];
	return filled(s, x - 1, y) || filled(s, x + 1, y) || filled(s, x, y - 1) || filled(s, x, y + 1) ? 'k' : '.';
}

static SDL_Color color_of(char l, Uint8 alpha)
{
	size_t i;

	for (i = 0; i < sizeof PIXEL_PALETTE / sizeof *PIXEL_PALETTE; i++)
		if (PIXEL_PALETTE[i].letter == l && PIXEL_PALETTE[i].rgb >= 0) {
			long c = PIXEL_PALETTE[i].rgb;

			return (SDL_Color){ (Uint8)(c >> 16), (Uint8)(c >> 8), (Uint8)c, alpha };
		}
	return ui_col(theme()->text, alpha);
}

void meshart_draw(SDL_Renderer *r, meshart_thing t, const SDL_Rect *box, int cell, Uint8 alpha)
{
	const sprite *s = &THINGS[t];
	float sx = 1.0f, sy = 1.0f, c, x0, y0;
	int x, y, to;

	/* Every cell the same whole number of the screen's pixels */
	SDL_RenderGetScale(r, &sx, &sy);
	if (sx <= 0.0f) sx = 1.0f;
	c = fmaxf(1.0f, roundf((float)cell * sx)) / sx;
	x0 = roundf(((float)box->x + ((float)box->w - (float)s->w * c) / 2) * sx) / sx;
	y0 = roundf(((float)box->y + ((float)box->h - (float)s->h * c) / 2) * sx) / sx;
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	for (y = -1; y <= s->h; y++)
		for (x = -1; x <= s->w; x = to) {
			const char l = letter(s, x, y);

			/* one rectangle for a run of one color */
			for (to = x + 1; to <= s->w && letter(s, to, y) == l; to++) ;
			if (l != '.') {
				SDL_Color k = color_of(l, alpha);

				SDL_SetRenderDrawColor(r, k.r, k.g, k.b, k.a);
				SDL_RenderFillRectF(r, &(SDL_FRect){ x0 + (float)x * c, y0 + (float)y * c, (float)(to - x) * c, c });
			}
		}
}

/* The picture on a page 902 wide, from its left edge to its right one: where
 * each thing's middle is, and a way's ends, each 20 off the thing beside it.
 * The picture keeps its size on a wider page, in the middle. */
#define ART_ACROSS 902
static const struct { meshart_thing t; int cx, cy, cell; } PLACE[] = {
	{ MA_LAPTOP, 96, 150, 6 }, { MA_HANDHELD, 451, 150, 9 }, { MA_PHONE, 692, 150, 9 }, { MA_SERVER, 836, 150, 6 },
};
static const struct { int from, to, cy; } WAY[] = { { 212, 350, 150 }, { 552, 618, 150 } };
#define DASH_LEN   12
#define DASH_EVERY 22
#define DASH_THICK 6
#define DASH_MS    1100

void meshart_network(SDL_Renderer *r, const SDL_Rect *box, bool live, unsigned now)
{
	const int x0 = box->x + (box->w - ART_ACROSS) / 2;
	const int off = live ? (int)(now % DASH_MS) * DASH_EVERY / DASH_MS : 0;
	const SDL_Color c = live ? ui_col(theme()->accent_ink, 255) : ui_col(theme()->track, 255);
	size_t i;
	int x;

	for (i = 0; i < sizeof WAY / sizeof *WAY; i++)
		for (x = WAY[i].from - DASH_EVERY + off; x < WAY[i].to; x += DASH_EVERY) {
			int a = x < WAY[i].from ? WAY[i].from : x, b = x + DASH_LEN > WAY[i].to ? WAY[i].to : x + DASH_LEN;
			SDL_Rect d = { x0 + a, box->y + WAY[i].cy - DASH_THICK / 2, b - a, DASH_THICK };

			if (d.w >= DASH_THICK) ui_round_rect(r, &d, DASH_THICK / 2, c);
		}
	for (i = 0; i < sizeof PLACE / sizeof *PLACE; i++) {
		SDL_Rect at = { x0 + PLACE[i].cx, box->y + PLACE[i].cy, 0, 0 };

		meshart_draw(r, PLACE[i].t, &at, PLACE[i].cell, 255);
	}
}
