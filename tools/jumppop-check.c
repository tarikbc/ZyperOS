/* SPDX-License-Identifier: GPL-3.0-only */
/* A jump's letter over a shelf (src/jumppop.c) on a clock this check gives it:
 * drawn by SDL's software renderer over a busy picture, at the times named
 * here and no other, so a computer that stands still for a second changes
 * nothing. The colors of a band of the slab above its letter say how strong it
 * is: one color for a whole slab, the picture's stripes through one that comes
 * or goes.
 *
 * - it comes in quick, stands whole for letter-hold, goes in fade-out;
 * - held, a letter every REPEAT_RATE_MS: whole at every ms from the first
 *   letter's coming in to the last one's hold, whatever letter it is;
 * - a letter that comes while one goes starts as strong as that one is and is
 *   whole again in quick, never weaker on the way;
 * - hidden, nothing is drawn. */
#include "../src/jumppop.h"
#include "../src/keyrepeat.h"
#include "../src/platform.h"
#include "../src/theme.h"
#include "../src/ui.h"

#include <stdio.h>
#include <string.h>

#define SIDE 240                 /* the picture, the slab in its middle */

static int fails;
static TTF_Font *face;
static ds_theme colors;
static SDL_Surface *px;
static SDL_Renderer *r;

static void ck(bool ok, const char *what)
{
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

/* What the slab is drawn with: one plain ground, the menus' own face */
const ds_theme *theme(void) { return &colors; }
int theme_index(void) { return 0; }
TTF_Font *ui_face_at(int pt, bool semibold) { (void)pt; (void)semibold; return face; }
int ui_cap_y(TTF_Font *f, int mid) { return mid - TTF_FontHeight(f) / 2; }
void ui_lift_k(SDL_Renderer *to, const SDL_Rect *q, unsigned rgb, int kind, float k)
{
	(void)to; (void)q; (void)rgb; (void)kind; (void)k;
}
void ui_panel(SDL_Renderer *to, const SDL_Rect *q, int radius)
{
	(void)radius;
	SDL_SetRenderDrawColor(to, 240, 240, 235, 255);
	SDL_RenderFillRect(to, q);
}

/* Drawn at `now` over stripes: the first stripe's red in a band above the
 * letter, and whether the next stripe has another (`through`) */
static int drawn(uint32_t now, bool *through)
{
	const uint8_t *row;
	int x, first;

	for (x = 0; x < SIDE; x++) {
		SDL_SetRenderDrawColor(r, x & 1 ? 200 : 20, 40, 90, 255);
		SDL_RenderDrawLine(r, x, 0, x, SIDE - 1);
	}
	jumppop_draw(r, SIDE / 2, SIDE / 2, now);
	SDL_RenderFlush(r);
	row = (const uint8_t *)px->pixels + (SIDE / 2 - 76) * px->pitch;
	first = row[(SIDE / 2) * 4];
	*through = false;
	for (x = SIDE / 2 - 60; x < SIDE / 2 + 60; x++)
		if (row[x * 4] != first) *through = true;
	return first;
}

static bool whole(uint32_t now) { bool t; return drawn(now, &t) == 240 && !t; }
static bool none(uint32_t now) { bool t; drawn(now, &t); return t && !jumppop_on(now); }

int main(void)
{
	const uint32_t in = DS_MS_QUICK, hold = DS_MS_LETTER_HOLD, gone = hold + DS_MS_FADE_OUT;
	uint32_t t, last = 0;
	bool ok, t1, t2;
	int k, was, now;

	if (SDL_Init(0) || TTF_Init() || !(face = TTF_OpenFont("design/fonts/menu.ttf", 80)) ||
	    !(px = SDL_CreateRGBSurfaceWithFormat(0, SIDE, SIDE, 32, SDL_PIXELFORMAT_RGBA32)) ||
	    !(r = SDL_CreateSoftwareRenderer(px))) {
		printf("FAIL no renderer or face: %s\n", SDL_GetError());
		return 1;
	}

	/* One jump */
	jumppop_show("M", false, 1000);
	drawn(1000 + in / 2, &t1);
	ck(t1, "it comes in: the picture still through it halfway");
	for (ok = true, t = in; t < hold; t++) ok = ok && whole(1000 + t);
	ck(ok, "whole for all of letter-hold");
	drawn(1000 + hold + DS_MS_FADE_OUT / 2, &t1);
	ck(t1 && jumppop_on(1000 + hold + DS_MS_FADE_OUT / 2), "then it goes, the picture through it again");
	ck(none(1000 + gone), "and has gone after fade-out");

	/* Held: a letter a repeat, for two seconds */
	for (ok = true, k = 0; k * REPEAT_RATE_MS < 2000; k++) {
		char one[2] = { (char)('A' + k % 26), 0 };

		last = 5000 + k * REPEAT_RATE_MS;
		jumppop_show(one, false, last);
		for (t = last; t < last + REPEAT_RATE_MS; t++)
			if (t >= 5000 + in) ok = ok && whole(t);
	}
	ck(ok, "held, it stays whole at every ms as its letter changes");
	for (ok = true, t = last; t < last + hold; t++) ok = ok && whole(t);
	ck(ok, "and for all of letter-hold after the last one");

	/* The next letter while one goes, as after a pass of the launcher that
	 * took longer than letter-hold */
	t = last + hold + DS_MS_FADE_OUT / 2;
	was = drawn(t, &t1);
	jumppop_show("S", false, t);
	now = drawn(t, &t2);
	ck(t1 && t2 && now == was, "a letter that comes as one goes is as strong as that one was");
	for (ok = true, k = 0; k <= (int)in; k++) {
		now = drawn(t + k, &t2);
		ok = ok && now >= was;
		was = now;
	}
	ck(ok && whole(t + in), "...never weaker on its way, and whole in quick");

	jumppop_hide();
	ck(none(t + in), "hidden: nothing drawn");
	printf("jumppop: %s\n", fails ? "FAILED" : "all passed");
	return fails != 0;
}
