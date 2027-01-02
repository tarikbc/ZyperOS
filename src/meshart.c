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
	[MA_KEY]      = { PIXEL_THINGS_KEY, PIXEL_THINGS_KEY_W, PIXEL_THINGS_KEY_H },
	[MA_TV]       = { PIXEL_THINGS_TV, PIXEL_THINGS_TV_W, PIXEL_THINGS_TV_H },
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

/* Cell (0, 0) of a thing at (x0, y0), each cell `c` units */
static void cells(SDL_Renderer *r, const sprite *s, float x0, float y0, float c, Uint8 alpha)
{
	int x, y, to;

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

/* `w` cells by `h` in the middle of `box`: where the first one is, and how
 * large each is, the same whole number of the screen's pixels */
static float stand(SDL_Renderer *r, const SDL_Rect *box, int w, int h, int cell, float *x0, float *y0)
{
	float sx = 1.0f, sy = 1.0f, c;

	SDL_RenderGetScale(r, &sx, &sy);
	if (sx <= 0.0f) sx = 1.0f;
	c = fmaxf(1.0f, roundf((float)cell * sx)) / sx;
	*x0 = roundf(((float)box->x + ((float)box->w - (float)w * c) / 2) * sx) / sx;
	*y0 = roundf(((float)box->y + ((float)box->h - (float)h * c) / 2) * sx) / sx;
	return c;
}

void meshart_draw(SDL_Renderer *r, meshart_thing t, const SDL_Rect *box, int cell, Uint8 alpha)
{
	const sprite *s = &THINGS[t];
	float x0, y0;
	const float c = stand(r, box, s->w, s->h, cell, &x0, &y0);

	cells(r, s, x0, y0, c, alpha);
}

/* ---- the other handheld, lost ---- */

#define PART(id) { PIXEL_THINGS_##id, PIXEL_THINGS_##id##_W, PIXEL_THINGS_##id##_H }
/* The plug comes out with a spark and falls back: once, at the page's start */
static const sprite PLUG[] = { PART(UNPLUGGED), PART(UNPLUGGED_2), PART(UNPLUGGED_3), PART(UNPLUGGED_4), PART(UNPLUGGED_5) };
enum { PLUG_IN = 200, PLUG_SPARK = 320, PLUG_FALLS = 520, PLUG_REST = 1800, PLUG_TICK = 120 };
/* The waves that go out of this one, one more each step */
static const sprite WAVES[] = { PART(UNHEARD), PART(UNHEARD_2), PART(UNHEARD_3) };
#define WAVE_MS 360
/* What the other one's screen has now */
static const sprite NOISE[] = { PART(HANDHELD_LOST), PART(HANDHELD_LOST_2), PART(HANDHELD_LOST_3) };
#define NOISE_MS 160

static const sprite *plug_at(unsigned ms)
{
	if (ms < PLUG_IN) return &PLUG[0];
	if (ms < PLUG_SPARK) return &PLUG[1];
	if (ms < PLUG_FALLS) return &PLUG[2];
	/* and then a small spark at the open port, now and again */
	return &PLUG[(ms - PLUG_FALLS) % PLUG_REST >= PLUG_REST - PLUG_TICK ? 4 : 3];
}

void meshart_lost(SDL_Renderer *r, const SDL_Rect *box, int cell, bool cable, unsigned since)
{
	const sprite *own = &THINGS[MA_HANDHELD], *way = cable ? plug_at(since) : &WAVES[since / WAVE_MS % 3];
	const sprite *other = &NOISE[since / NOISE_MS % 3];
	float x0, y0;
	/* The way goes from one's outline to the other's */
	const int from = own->w + 1, to = from + way->w;
	const float c = stand(r, box, to + other->w, own->h, cell, &x0, &y0);

	cells(r, way, x0 + (float)from * c, y0, c, 255);
	cells(r, own, x0, y0, c, 255);
	cells(r, other, x0 + (float)to * c, y0, c, 255);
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
