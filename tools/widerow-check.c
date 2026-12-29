/* SPDX-License-Identifier: GPL-3.0-only */
/* The rows about the canvas's middle (src/canvas.h's canvas_row_half): the
 * home's Spotlight and Gallery, the covers and the Video view's band. How
 * many items each shows is the canvas's width: what it always was on 4:3 and
 * 1:1, more on a wider one, up to its edges. Then the rows as they are
 * drawn, on shelves of 1 to 30: none in the row twice, at rest or on any
 * frame of a step, the focused one in the middle, and no picture asked for
 * past those a shelf keeps; and L1 and R1's jump, the same on every canvas.
 * Each canvas in a process of its own, as in the
 * launcher (games_frame is laid out once). */
#include "canvas.h"
#include "games.h"
#include "home.h"
#include "panel.h"
#include "platform.h"
#include "rowmotion.h"
#include "theme.h"
#include "ui.h"
#include "videoview.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The canvas, then what shows on it: the row's sprites and the gallery's,
 * the covers and the band's */
static const struct { int w, h, row, gallery, covers, band; const char *what; } C[] = {
	{ 1024,  768,  7, 3, 5,  7, "4:3" },
	{ 1368,  768,  9, 5, 7, 13, "16:9" },
	{ 1624,  912, 11, 5, 9, 15, "16:9, the Smart Pro's glass" },
	{ 1184,  888,  7, 5, 5,  7, "4:3, the Brick Pro's glass" },
	{ 1344, 1008,  7, 5, 5,  7, "4:3, the largest glass" },
	{ 1024, 1024,  7, 3, 5,  7, "1:1" },
	{ 1056, 1056,  7, 3, 5,  7, "1:1, the R36S Plus's glass" },
	{ 2048, 1024, 15, 7, 11, 15, "2:1, the widest there is" },
};
#define NC (int)(sizeof C / sizeof *C)
#define MOST 30

static SDL_Texture *g_tex;
static int g_asked[MOST];

static SDL_Texture *cover(void *ctx, int i, int *w, int *h, float *cb)
{
	(void)ctx;
	assert(i >= 0 && i < MOST);
	g_asked[i]++;
	*w = 280;
	*h = 400;
	if (cb) *cb = 1;
	return g_tex;
}

/* Covers asked for, the cursor's among them; its own is asked for again by
 * the ring and by the card over the band, any other once */
static int asked(int cursor, int count)
{
	int n = 0;

	for (int i = 0; i < count; i++) {
		int far = abs(i - cursor);

		if (!g_asked[i]) continue;
		if (far > count - far) far = count - far;
		n++;
		assert(i == cursor || g_asked[i] == 1);
		assert(far <= TEX_KEEP_NEAR);
	}
	memset(g_asked, 0, sizeof g_asked);
	return n;
}

/* The seats the covers show, by their corners */
static int covers_seen(void)
{
	int n = 0;

	for (int d = -12; d <= 12; d++) {
		SDL_FPoint q[4];
		float al, x0 = 1e9f, x1 = -1e9f;

		games_cover_corners(280, 400, (float)d, q, &al);
		for (int k = 0; k < 4; k++) { x0 = fminf(x0, q[k].x); x1 = fmaxf(x1, q[k].x); }
		if (al > 0 && x1 > 0 && x0 < ZYPEROS_SCREEN_W) n++;
	}
	return n;
}

/* The home's row as it was drawn: how many sprites, none twice */
static int row_seen(const home *h)
{
	for (int i = 0; i < h->row_was_n; i++)
		for (int j = 0; j < i; j++) assert(strcmp(h->row_was[i].key, h->row_was[j].key));
	return h->row_was_n;
}

static int least(int a, int b) { return a < b ? a : b; }

static int want(const char *what, int got, int due, int count)
{
	if (got == due) return 0;
	fprintf(stderr, "FAIL %s of %d on %d x %d: %d in it, %d due\n", what, count,
	        ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H, got, due);
	return 1;
}

/* L1 and R1 on the covers and the band: seven on, whatever the canvas, six
 * on a shelf of seven, where seven would come back to the same game */
static int jumps(void)
{
	int bad = 0;

	for (int n = 1; n <= MOST; n++)
		for (int at = 0; at < n; at++)
			for (int dir = -1; dir <= 1; dir += 2) {
				const int by = n == 7 ? 6 : 7, due = ((at + dir * by) % n + n) % n;
				const int got = games_jump(at, n, dir);

				if (got == due && (n == 1 || got != at)) continue;
				bad++;
				if (at || dir < 0) continue;     /* one line a shelf */
				fprintf(stderr, "FAIL R1 on a shelf of %d on %d x %d: from 0 to %d, %d due\n",
				        n, canvas_w, canvas_h, got, due);
			}
	return bad;
}

static int one(int c)
{
	static char key[MOST][8];
	home_item items[MOST];
	SDL_Surface *s;
	SDL_Renderer *r;
	int bad = 0;

	canvas_w = C[c].w;
	canvas_h = C[c].h;
	s = SDL_CreateRGBSurfaceWithFormat(0, canvas_w, canvas_h, 32, SDL_PIXELFORMAT_ARGB8888);
	r = SDL_CreateSoftwareRenderer(s);
	assert(r);
	theme_set_file(NULL);
	theme_init(APPEAR_LIGHT);
	assert(ui_init(r, "design/fonts/menu.ttf") && page_fonts_init("design/fonts/menu.ttf"));
	g_tex = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, 28, 40);
	for (int i = 0; i < MOST; i++) {
		snprintf(key[i], sizeof key[i], "S%d", i);
		items[i] = (home_item){ .key = key[i], .name = key[i] };
	}
	for (int count = 1; count <= MOST; count++) {
		home h = { 0 };
		games_row row = { 0 };
		snaprest rest = { 0 };
		uint32_t now = 1000;

		for (int l = HOME_SPOTLIGHT; l <= HOME_GALLERY; l++) {
			const int due = l == HOME_GALLERY ? C[c].gallery : C[c].row;

			home_reset(&h, 0, count, now);
			for (int step = 0, cur = 0; step < 4; step++) {
				home_draw(&h, r, l, items, count, cur, "", "", now + DS_MS_MOVE, false);
				/* a ring shorter than the row: every one of it once */
				if (count >= due || l == HOME_SPOTLIGHT)
					bad += want(l == HOME_GALLERY ? "Gallery" : "Spotlight", row_seen(&h), least(count, due), count);
				now += DS_MS_MOVE;
				/* the next step comes with the last still under way */
				for (int t = 0; count > 1 && t < 3; t++) {
					cur = (cur + 1) % count;
					for (int f = 0; f < 60; f += 12) {
						home_draw(&h, r, l, items, count, cur, "", "", now + f, false);
						row_seen(&h);
					}
					now += 60;
				}
			}
		}
		games_reset(&row, 0, count, now);
		for (int step = 0, cur = 0; step < 4; step++) {
			const games_info in = { .system = "", .title = "", .count = count, .cursor = cur };
			vv_info vi = { .heading = "", .title = "", .count = count, .cursor = cur, .band = 0 };

			now += DS_MS_MOVE;
			games_draw(&row, r, &in, cover, NULL, now, 0);
			/* and one more each side, unseen, in hand for the next step */
			bad += want("Covers", asked(cur, count), least(count, C[c].covers + 2), count);
			vv_draw(&rest, &row, r, &vi, cover, NULL, now, 0);
			bad += want("Video", asked(cur, count), least(count, C[c].band), count);
			for (int t = 0; count > 1 && t < 3; t++) {
				cur = (cur + 1) % count;
				games_select(&row, cur, count, 1, now);
				for (int f = 0; f < 90; f += 10) {
					games_info i2 = in;

					i2.cursor = vi.cursor = cur;
					games_draw(&row, r, &i2, cover, NULL, now + f, 0);
					asked(cur, count);
					vv_draw(&rest, &row, r, &vi, cover, NULL, now + f, 0);
					asked(cur, count);
				}
				now += 90;
			}
		}
		if (bad) break;
		/* A line on the way: the drawing of one canvas is a minute and
		 * more on a slow computer, and a check that says nothing past
		 * its limit is stopped as one that hangs (tools/check-run.py) */
		if (count % 10 == 0) printf("  %d x %d: right on shelves of 1 to %d\n", canvas_w, canvas_h, count);
	}
	bad += jumps();
	bad += want("Covers in sight", covers_seen(), C[c].covers, MOST);
	/* The far pair still where it is on 4:3, from the middle */
	{
		SDL_FRect a = games_cover_rect(280, 400, 1), b = games_cover_rect(280, 400, 2);

		assert(fabsf(a.x + a.w / 2 - canvas_w / 2.0f - 290) < .1f);
		assert(fabsf(b.x + b.w / 2 - canvas_w / 2.0f - 458) < .1f);
	}
	SDL_DestroyRenderer(r);
	SDL_FreeSurface(s);
	return bad;
}

int main(int argc, char **argv)
{
	int bad = 0;

	setvbuf(stdout, NULL, _IOLBF, 0);      /* each line as it is known */
	if (argc > 1) return one(atoi(argv[1])) ? 1 : 0;
#ifndef WIDEROW_DRAWN_ALONE
	for (int c = 0; c < NC; c++) {
		canvas_w = C[c].w;
		canvas_h = C[c].h;
		assert(1 + 2 * canvas_row_half(152, 152, 112, 3) == C[c].row);
		assert(canvas_row_half(5000, 10, 10, 3) == 3);     /* no room: never fewer than it was made with */
	}
	/* the last one cut by the edge, and one just past it */
	canvas_w = 1368;
	canvas_h = 768;
	assert(canvas_row_half(100, 100, 32, 3) == 6);
	assert(canvas_row_half(100, 100, 34, 3) == 7);
#endif
	for (int c = 0; c < NC; c++) {
		char cmd[1100];

		snprintf(cmd, sizeof cmd, "'%s' %d", argv[0], c);
		if (system(cmd)) { fprintf(stderr, "FAIL %s (%d x %d)\n", C[c].what, C[c].w, C[c].h); bad = 1; continue; }
		printf("ok: %d x %d (%s): %d sprites in Spotlight, %d in Gallery, %d covers, %d in the Video view's band\n",
		       C[c].w, C[c].h, C[c].what, C[c].row, C[c].gallery, C[c].covers, C[c].band);
	}
	return bad;
}
