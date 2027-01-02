/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_TOAST_H
#define ZYPEROS_TOAST_H

/* The toast: the short message that comes by itself, says one thing and goes
 * (DESIGN.md 11.7). One drawing for every place it shows. The launcher draws
 * all of them, its own and the ones Diatom and portkeys lay over a game or a
 * port, so this is the one painter, where each caller had a slab of its own.
 *
 * A slab on cells, as the level bar's marks are: stepped corners, one cell
 * of edge, a flat shadow two cells down. At its left a tile with a drawing,
 * or with the picture the toast is about (the screenshot, the badge). Then
 * one or two lines, the news and its detail. At its right, past a line of
 * cells, a key and what it is for.
 *
 * Saved, failed and a warning differ three ways, so none is told by color
 * alone: the sign over the drawing's corner (a check, a cross, a triangle),
 * the edge, and the tile.
 *
 * In PANEL PIXELS, not units. A cell is a whole number of them, or pixel art
 * is not pixel art: three units are three pixels at scale 1 and 1.875 on a
 * 640x480 panel, which is drawn as two. Plain C with no SDL: the caller
 * measures its text, asks for the box, has the slab painted and lays its
 * text on the baselines the box names. */

#include <stdbool.h>
#include <stdint.h>

#include "design.h"

/* A sprite: rows of palette letters, '.' for nothing */
typedef struct { char letter; ds_rgb c; } toast_ink;
typedef struct {
	int w, h;
	const char *const *rows;
	const toast_ink *ink;
	int ninks;
} toast_art;

typedef enum { TOAST_PLAIN, TOAST_DONE, TOAST_FAILED, TOAST_WARNING, TOAST_TONES } toast_tone;

typedef struct {
	toast_tone tone;
	const toast_art *art;    /* the drawing, NULL for none */
	const toast_art *sign;   /* laid over its corner, NULL for none */
	int pic_w, pic_h;        /* a picture in place of the drawing, in pixels; 0 none */
	int head_w, body_w;      /* the lines' widths in pixels; body_w 0 is one line */
	int heads, bodies;       /* lines each has, 0 as 1: words of the UI's own that
	                          * one line does not hold, and further facts */
	int key_w, word_w;       /* the key's glyph and its word, in pixels; key_w 0 none */
	int end_w;               /* a picture at the right end, in pixels; 0 none */
	int value, target;       /* progress, a strip at the foot; target 0 none */
} toast_want;

/* Lines at most, both kinds together: the slab is a line taller for each past
 * the second. English's own words keep to TOAST_LINES_EN, so that the longer
 * languages fit (DESIGN.md 11.8). */
#define TOAST_LINES 4
#define TOAST_LINES_EN 3

typedef struct { int x, y, w, h; } toast_rect;

typedef struct {
	int cell;                /* pixels a cell */
	int w, h;                /* the buffer, the shadow included */
	int slab_h;
	toast_rect tile;         /* 0 wide with neither a drawing nor a picture */
	toast_rect art, sign, pic, strip;
	int text_x, head_base, body_base;
	int lines, base[TOAST_LINES];   /* every line's baseline, the head's first */
	int rule_x;              /* the line of cells before the key; 0 none */
	int key_x, key_cy, word_x, word_base;
	int end_x;               /* where the picture at the right end goes */
} toast_box;

/* Pixels a cell at `scale` pixels a unit: whole, and never none */
int toast_cell(float scale);

/* The height a picture has on the tile, in pixels: inside the slab's edge
 * with a cell of tile round it */
int toast_pic_h(float scale);

/* The room the lines have in a toast at most `max_w` pixels wide, with what
 * `want` has beside them. Its head_w and body_w are not read. */
int toast_text_room(const toast_want *want, float scale, int max_w);

void toast_layout(const toast_want *want, float scale, toast_box *box);

/* The slab, its tile, drawing, rule and strip into `px`, ARGB8888 with
 * straight alpha, `stride` pixels a row, which it clears first. The picture,
 * the lines, the key and its word are the caller's to lay on it. */
void toast_paint(uint32_t *px, int stride, const toast_box *box,
                 const toast_want *want, const ds_theme *t, bool dark);

/* The sign, last: over the drawing, and over the picture the caller laid */
void toast_paint_sign(uint32_t *px, int stride, const toast_box *box, const toast_want *want);

/* How much of a mark of the top bar from `x0` to `x1` is drawn while a toast
 * stands from `at0` to `at1` at `k` of its opacity: 1 beside it, and where the
 * toast reaches it, or would stand closer than TOAST_BESIDE units, what the
 * toast leaves. So the clock goes as the toast comes, and half a clock is
 * never seen. */
#define TOAST_BESIDE 8
float toast_aside(int x0, int x1, int at0, int at1, float k);

#endif
