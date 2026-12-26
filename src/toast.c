/* SPDX-License-Identifier: GPL-3.0-only */
/* See toast.h. */
#include "toast.h"

#include <string.h>

/* In cells */
#define SLAB_H   30
#define SHADOW    2
#define ART_BOX  26   /* the tile and the edge before it */
#define PIC_PAD   2
#define GAP       4   /* the tile to the text, the rule to the key */
#define END       7   /* the text to the right edge */
#define BARE      7   /* the left edge to the text with no tile */
#define KEY_GAP   3
#define STRIP_H   2
#define LINE_H   13   /* a line past the second */

/* In units: the baselines about the slab's middle, for a face of meta */
#define HEAD_UP   6
#define BODY_DOWN 32
#define ONE_DOWN  13
#define HANG       8   /* under a baseline: a g's tail */

/* The cells a corner's rows are cut by, outside in: the edge's, and what is
 * inside it */
static const int OUTER[] = { 4, 2, 1, 1 }, INNER[] = { 3, 1, 1 };

static int units(float s, int u) { return (int)(u * s + 0.5f); }

int toast_cell(float scale)
{
	int c = (int)(DS_FRAME * scale + 0.5f);

	/* Rounded down (the Smart Pro's 0.79 pixels a unit), a slab may be too
	 * low for its second line and what hangs under it */
	if (SLAB_H * c / 2 < units(scale, BODY_DOWN + HANG)) c++;
	return c;
}

int toast_pic_h(float scale) { return (SLAB_H - 2 - 2 * PIC_PAD) * toast_cell(scale); }

static int up_to(int v, int c) { return (v + c - 1) / c * c; }

static int left_of(const toast_want *q, int c)
{
	if (q->pic_w > 0) return up_to(q->pic_w, c) + (1 + 2 * PIC_PAD) * c + GAP * c;
	return (q->art ? ART_BOX + GAP : BARE) * c;
}

static int right_of(const toast_want *q, int c)
{
	if (q->end_w > 0) return up_to(q->end_w, c) + (GAP + GAP) * c;
	return q->key_w > 0 ? up_to(q->key_w + q->word_w, c) + (GAP + 1 + GAP + KEY_GAP + END) * c : END * c;
}

int toast_text_room(const toast_want *q, float scale, int max_w)
{
	const int c = toast_cell(scale), room = max_w / c * c - left_of(q, c) - right_of(q, c);

	return room > 0 ? room : 0;
}

void toast_layout(const toast_want *q, float scale, toast_box *b)
{
	const int c = toast_cell(scale), left = left_of(q, c), right = right_of(q, c);
	const int text = up_to(q->head_w > q->body_w ? q->head_w : q->body_w, c);
	const int heads = q->heads > 1 ? q->heads : 1;
	const int bodies = q->body_w <= 0 ? 0 : q->bodies > 1 ? q->bodies : 1;
	const int lines = heads + bodies > TOAST_LINES ? TOAST_LINES : heads + bodies;
	const int cells = SLAB_H + (lines > 2 ? lines - 2 : 0) * LINE_H;
	int mid, i;

	memset(b, 0, sizeof *b);
	b->cell = c;
	b->w = left + text + right;
	b->slab_h = cells * c;
	b->h = b->slab_h + SHADOW * c;
	b->text_x = left;
	mid = b->slab_h / 2;
	if (q->pic_w > 0 || q->art)
		b->tile = (toast_rect){ c, c, left - GAP * c - c, b->slab_h - 2 * c };
	if (q->pic_w > 0) {
		b->pic = (toast_rect){ b->tile.x + (b->tile.w - q->pic_w) / 2, (b->slab_h - q->pic_h) / 2,
		                       q->pic_w, q->pic_h };
	} else if (q->art) {
		b->art = (toast_rect){ b->tile.x + (b->tile.w / c - q->art->w) / 2 * c,
		                       (cells - q->art->h) / 2 * c, q->art->w * c, q->art->h * c };
	}
	/* At the drawing's corner, the slab as tall as it may be */
	if (q->sign && b->tile.w)
		b->sign = (toast_rect){ b->tile.x + b->tile.w - (q->sign->w + 1) * c,
		                        ((cells + SLAB_H) / 2 - q->sign->h - 3) * c, q->sign->w * c, q->sign->h * c };
	b->lines = lines;
	b->base[0] = lines > 1 ? SLAB_H * c / 2 - units(scale, HEAD_UP) : mid + units(scale, ONE_DOWN);
	for (i = 1; i < lines; i++) b->base[i] = SLAB_H * c / 2 + units(scale, BODY_DOWN) + (i - 1) * LINE_H * c;
	b->head_base = b->base[0];
	if (bodies && heads < lines) b->body_base = b->base[heads];
	if (q->key_w > 0) {
		b->rule_x = left + text + GAP * c;
		b->key_x = b->rule_x + (1 + GAP) * c;
		b->key_cy = mid;
		b->word_x = b->key_x + q->key_w + KEY_GAP * c;
		b->word_base = mid + units(scale, ONE_DOWN);
	}
	if (q->end_w > 0) b->end_x = left + text + GAP * c;
	/* On the slab's last cells, under the words, as long as the words */
	if (q->target > 0) b->strip = (toast_rect){ left, b->slab_h - (STRIP_H + 1) * c, text, STRIP_H * c };
}

static uint32_t argb(ds_rgb c, unsigned a)
{
	return (uint32_t)a << 24 | (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | (uint32_t)c.b;
}

static void fill(uint32_t *px, int stride, const toast_box *b, int x, int y, int w, int h, uint32_t v)
{
	int i, j;

	if (x < 0) { w += x; x = 0; }
	if (y < 0) { h += y; y = 0; }
	if (x + w > b->w) w = b->w - x;
	if (y + h > b->h) h = b->h - y;
	for (j = 0; j < h; j++)
		for (i = 0; i < w; i++) px[(size_t)(y + j) * stride + x + i] = v;
}

/* A slab on cells with stepped corners; `square` leaves the right side
 * straight, as the tile's is where the text begins */
static void slab(uint32_t *px, int stride, const toast_box *b, toast_rect r, const int *cut, int ncut,
                 bool square, uint32_t v)
{
	const int c = b->cell, n = r.h / c;
	int j;

	for (j = 0; j < n; j++) {
		const int k = j < n - 1 - j ? j : n - 1 - j, in = k < ncut ? cut[k] * c : 0;

		fill(px, stride, b, r.x + in, r.y + j * c, r.w - in * (square ? 1 : 2), c, v);
	}
}

static void sprite(uint32_t *px, int stride, const toast_box *b, toast_rect r, const toast_art *a)
{
	int i, j, k;

	for (j = 0; j < a->h; j++)
		for (i = 0; i < a->w && a->rows[j][i]; i++) {
			if (a->rows[j][i] == '.') continue;
			for (k = 0; k < a->ninks; k++)
				if (a->ink[k].letter == a->rows[j][i]) {
					fill(px, stride, b, r.x + i * b->cell, r.y + j * b->cell, b->cell, b->cell,
					     argb(a->ink[k].c, 255));
					break;
				}
		}
}

void toast_paint(uint32_t *px, int stride, const toast_box *b, const toast_want *q,
                 const ds_theme *t, bool dark)
{
	const int c = b->cell, no = sizeof OUTER / sizeof *OUTER, ni = sizeof INNER / sizeof *INNER;
	const toast_rect all = { 0, 0, b->w, b->slab_h };
	const toast_rect in = { c, c, b->w - 2 * c, b->slab_h - 2 * c };
	/* The drawings are made for a light ground, so the tile is one in the
	 * dark theme too: Beard's edge */
	ds_rgb tile = dark ? DS_THEME[DS_LIGHT].edge : t->raised, edge = t->edge;
	int j;

	for (j = 0; j < b->h; j++) memset(px + (size_t)j * stride, 0, (size_t)b->w * 4);
	/* The dark theme's warning and light are the pair that reads with ink on
	 * it, in both themes */
	if (q->tone == TOAST_FAILED) { edge = t->warning; tile = DS_THEME[DS_DARK].warning; }
	if (q->tone == TOAST_WARNING) { edge = t->light; tile = DS_THEME[DS_DARK].light; }

	slab(px, stride, b, (toast_rect){ 0, SHADOW * c, b->w, b->slab_h }, OUTER, no, false,
	     argb(t->ink, dark ? 150 : 70));
	slab(px, stride, b, all, OUTER, no, false, argb(edge, 255));
	slab(px, stride, b, in, INNER, ni, false, argb(t->surface, 255));
	if (b->tile.w) slab(px, stride, b, b->tile, INNER, ni, true, argb(tile, 255));
	if (q->pic_w <= 0 && q->art) sprite(px, stride, b, b->art, q->art);
	if (b->rule_x)
		for (j = 4; j < b->slab_h / c - 4; j += 2) fill(px, stride, b, b->rule_x, j * c, c, c, argb(t->edge, 255));
	if (q->target > 0) {
		const int v = q->value < 0 ? 0 : q->value > q->target ? q->target : q->value;
		const int lit = (int)((long long)(b->strip.w / c) * v / q->target) * c;

		fill(px, stride, b, b->strip.x, b->strip.y, b->strip.w, b->strip.h, argb(t->track, 255));
		fill(px, stride, b, b->strip.x, b->strip.y, lit, b->strip.h, argb(t->accent_ink, 255));
	}
}

void toast_paint_sign(uint32_t *px, int stride, const toast_box *b, const toast_want *q)
{
	if (q->sign && b->sign.w) sprite(px, stride, b, b->sign, q->sign);
}

float toast_aside(int x0, int x1, int at0, int at1, float k)
{
	if (x1 <= x0 || k <= 0.0f || x1 + TOAST_BESIDE <= at0 || x0 - TOAST_BESIDE >= at1) return 1.0f;
	return k >= 1.0f ? 0.0f : 1.0f - k;
}
