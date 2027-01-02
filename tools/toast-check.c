/* SPDX-License-Identifier: GPL-3.0-only */
/* The toast's painter (src/toast.c) and its place (src/toastplace.h), at the
 * scale of every panel, in both themes. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/toast.h"
#include "../src/toastplace.h"

static int bad, ran;
#define CK(ok, ...) do { ran++; if (!(ok)) { bad++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); putchar('\n'); } } while (0)

static const char *const ART[] = { "aaaaaaaaaaaaaaaaaaaa", "a..................a", "a..................a", "a..................a",
	"a..................a", "a..................a", "a..................a", "a..................a", "a..................a",
	"a..................a", "a..................a", "a..................a", "a..................a", "a..................a",
	"a..................a", "a..................a", "a..................a", "a..................a", "a..................a",
	"aaaaaaaaaaaaaaaaaaaa" };
static const char *const SIGN[] = { "bbb", "bbb", "bbb" };
static const toast_ink INK[] = { { 'a', { 1, 2, 3 } }, { 'b', { 4, 5, 6 } } };
static const toast_art A = { 20, 20, ART, INK, 2 }, S = { 3, 3, SIGN, INK, 2 };

static bool inside(toast_rect r, const toast_box *b)
{
	return r.x >= 0 && r.y >= 0 && r.x + r.w <= b->w && r.y + r.h <= b->slab_h;
}

int main(void)
{
	/* 1024x768, 1280x720, 720x720, 640x480, the taller glasses' (the Smart
	 * Pro's 1280x720 and the Brick Pro's 1024x768), and a scale past 1 */
	static const float SCALE[] = { 1.0f, 0.9375f, 720 / 1056.0f, 0.625f, 720 / 912.0f, 768 / 888.0f, 1.25f };
	static const int SURFACE[] = { 1024, 1280, 720, 640, 1280, 1024, 1280 };
	size_t k;
	int th, tone, form;

	for (k = 0; k < sizeof SCALE / sizeof *SCALE; k++)
		for (th = 0; th < DS_THEMES; th++)
			for (tone = 0; tone < TOAST_TONES; tone++)
				for (form = 0; form < 9; form++) {
					const float s = SCALE[k];
					const int room = SURFACE[k] * 7 / 8;
					toast_want q = { .tone = (toast_tone)tone };
					toast_box b;
					uint32_t *px;
					int x, y, c, stride, odd = 0, half = 0;

					if (form != 1) { q.art = &A; q.sign = &S; }
					if (form == 2) { q.pic_h = toast_pic_h(s); q.pic_w = q.pic_h * 4 / 3; }
					if (form == 3) { q.key_w = (int)(36 * s); q.word_w = (int)(90 * s); }
					if (form == 4) { q.value = 3; q.target = 4; }
					q.head_w = toast_text_room(&q, s, room);
					q.body_w = form == 5 || form == 8 ? 0 : 10;
					if (form == 6) q.bodies = 2;
					if (form == 7) { q.heads = 2; q.bodies = TOAST_LINES - 2; }
					if (form == 8) q.heads = 2;
					toast_layout(&q, s, &b);
					c = b.cell;
					CK(q.head_w > 0, "no room for words, scale %g form %d", s, form);
					CK(b.w <= room, "wider than its limit: %d of %d", b.w, room);
					CK(b.w % c == 0 && b.h % c == 0, "not whole cells: %d x %d of %d", b.w, b.h, c);
					CK(b.text_x + q.head_w <= b.w, "the words leave the slab");
					CK(b.head_base > 0 && b.head_base < b.slab_h && b.body_base < b.slab_h, "a baseline outside");
					CK(inside(b.tile, &b) && inside(b.art, &b) && inside(b.sign, &b) && inside(b.pic, &b) && inside(b.strip, &b),
					   "a part outside the slab, scale %g form %d", s, form);
					CK(b.lines == (form == 5 ? 1 : form == 6 ? 3 : form == 7 ? TOAST_LINES : 2), "%d lines, form %d", b.lines, form);
					for (x = 1; x < b.lines; x++)
						CK(b.base[x] - b.base[x - 1] >= (int)(37 * s) && b.base[x] + 8 * s <= b.slab_h,
						   "line %d on the one before it or off the slab, scale %g form %d", x, s, form);
					CK(form != 2 || (b.pic.x >= b.tile.x && b.pic.x + b.pic.w <= b.tile.x + b.tile.w), "the picture leaves its tile");
					if (form == 3) CK(b.rule_x >= b.text_x + q.head_w && b.word_x + q.word_w <= b.w, "the key's place");

					/* Painted with a guard past each row's end */
					stride = b.w + 5;
					px = malloc((size_t)stride * b.h * 4);
					memset(px, 0xAB, (size_t)stride * b.h * 4);
					toast_paint(px, stride, &b, &q, &DS_THEME[th], th == DS_DARK);
					toast_paint_sign(px, stride, &b, &q);
					for (y = 0; y < b.h; y++) {
						for (x = 0; x < b.w; x++)
							/* A cell is one color; a picture's place is empty tile */
							if (px[y * stride + x] != px[y / c * c * stride + x / c * c]) odd++;
						for (; x < stride; x++) if (px[y * stride + x] != 0xABABABABu) half++;
					}
					CK(!odd, "%d pixels off the cells, scale %g form %d", odd, s, form);
					CK(!half, "%d pixels written past the row", half);
					CK(px[0] >> 24 == 0, "the corner is not empty");
					CK(px[(b.slab_h / 2) * stride + b.w - 2 * c - 1] >> 24 == 255, "the slab is not solid");
					if (form == 0) {
						const uint32_t edge = px[(b.slab_h / 2) * stride], tile = px[2 * c * stride + 6 * c];
						static uint32_t was_edge, was_tile;

						if (tone >= TOAST_FAILED) CK(edge != was_edge && tile != was_tile, "a tone looks as the one before it");
						was_edge = edge;
						was_tile = tile;
						CK((px[(b.sign.y + 1) * stride + b.sign.x + 1] & 0xffffff) == 0x040506, "no sign over the drawing");
					}
					free(px);
				}

	/* The place: at the top, clear of the bar's pill while it is up */
	for (k = 0; k < sizeof SCALE / sizeof *SCALE; k++) {
		const float s = SCALE[k];

		CK(toast_place_y(s, false) > 0, "off the top");
		CK(toast_place_y(s, true) >= (int)((OSDBAR_Y + 12 + 64) * s + 1), "over the bar at %g", s);
		CK(toast_place_x(SURFACE[k], 100) == (SURFACE[k] - 100) / 2, "not in the middle");
	}
	/* The clock from 64 to 162 and a toast from 200, 169 and 115: beside it,
	 * too close, over it; and the battery's side the same */
	CK(toast_aside(64, 162, 200, 800, 1.0f) == 1.0f, "a clock beside a toast goes");
	CK(toast_aside(64, 162, 170, 800, 1.0f) == 1.0f, "a clock TOAST_BESIDE from a toast goes");
	CK(toast_aside(64, 162, 169, 800, 1.0f) == 0.0f, "a clock too close to a toast stays");
	CK(toast_aside(64, 162, 115, 908, 1.0f) == 0.0f, "a clock under a toast stays");
	CK(toast_aside(900, 960, 115, 893, 1.0f) == 0.0f, "a battery too close to a toast stays");
	CK(toast_aside(900, 960, 115, 892, 1.0f) == 1.0f, "a battery beside a toast goes");
	CK(toast_aside(64, 162, 115, 908, 0.25f) == 0.75f, "a clock does not go as the toast comes");
	CK(toast_aside(64, 162, 115, 908, 0.0f) == 1.0f, "a clock goes for no toast");
	CK(toast_aside(64, 64, 0, 908, 1.0f) == 1.0f, "no clock");
	printf("toast-check: %d checks, %d failed\n", ran, bad);
	return bad != 0;
}
