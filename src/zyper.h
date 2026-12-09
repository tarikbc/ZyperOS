/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ZYPER_H
#define ZYPEROS_ZYPER_H

/* Zyper, the mark of ZyperOS, as pixel art (DESIGN.md 10): the one module
 * every place he is drawn uses. His head from the front, in any pose the
 * rig gives him and at any size (src/zyperhead.c), and his whole body from
 * the side, Try It's hero (src/zyperbody.c). Both make cells of a few colors
 * and nothing else: plain C with no SDL, so the tools hold them to their
 * rules and to tools/zyperdef.py, the definition, cell for cell.
 * src/zyperdraw.c draws the cells. */

#include <stdbool.h>
#include <stdint.h>

#include "zyperrig.h"
#include "zypermark.h"   /* ZYPER_TILT_DEG, ZYPER_H, ZYPER_W, ZYPER_CX, ZYPER_CY */

/* The cells' colors; ZY_NONE is no cell. ZY_OUT is the cell round him,
 * ZY_SHINE the light in a big eye. */
enum { ZY_NONE, ZY_COAT, ZY_CAP, ZY_PINK, ZY_BEARD, ZY_INK, ZY_TONGUE, ZY_OUT, ZY_SHINE,
       ZY_COLORS };
/* Each as 0xRRGGBB (ZY_NONE's is not drawn) */
extern const uint32_t zy_rgb[ZY_COLORS];

/* ---- his head -----------------------------------------------------------------
 *
 * The R36S video's method, which I picked for every place he is (the pixel
 * Zyper lab, 2026-12-05): tools/zyperdef.py's shapes put on a grid of square
 * cells, n across the video's frame, his resting extent and 6 units round it
 * (ZS_VW, 248.9 units). The rest is told at tools/zyperdef.py's cells(),
 * which this is, in C.
 *
 * A pose as the cells show it. The rig's poses move by small steps (a tilt
 * every 2 degrees, the tongue in eighths) and the rest by whole frames, so a
 * head is a handful of frames that src/zyperdraw.c keeps. */
typedef struct {
	int  tilt;      /* degrees, clockwise: ZYPER_TILT_DEG at rest; the high brow
	                 * follows it */
	int  tongue;    /* eighths out: 8 out, 0 in, and the mouth shuts as it goes */
	int  tdx;       /* the tongue moved sideways, units */
	int  ears;      /* degrees each ear tip swings out about its fold */
	bool asleep;    /* the mouth shut, whatever the tongue (the charging screen) */
	bool squash;    /* a hop's landing: ZS_SQUASH of his height about his chin */
	bool shut;      /* the eyes */
	bool pant;      /* the tongue a cell lower */
	bool outline;   /* a cell of ZY_OUT round him */
} zy_look;

/* At rest, as every still place shows him */
static inline zy_look zy_rest(void)
{
	return (zy_look){ .tilt = (int)ZYPER_TILT_DEG, .tongue = 8, .outline = true };
}

/* The most cells a side a head is made on: n up to about 88 */
#define ZY_MAX 96

typedef struct {
	int     n;          /* cells across the frame's width */
	int     i0, j0;     /* the box's top left, in cells from the frame's */
	int     w, h;       /* the box, in cells */
	uint8_t c[ZY_MAX][ZY_MAX];   /* [row][column], ZY_ colors */
} zy_frame;

/* The rig's pose on the cells, with the cell round him: the tilt to 2
 * degrees, the tongue to an eighth, a pant past half a beat with the
 * tongue more out than in, the eyes shut past half a blink, the mouth past
 * half asleep, one squashed frame for a landing. The hop and the breath
 * (`dy`) are the caller's: a move of whole cells. */
zy_look zy_look_at(const zr_pose *p);

/* The grid for a head `h` units tall on a panel of `sc` pixels a unit: n,
 * and a cell's pixels. A cell is 2, 3 or 4 of the GKD Pixel 2's pixels (0.625
 * a unit) by size, up to 80 units, up to 160, past that, and on another
 * panel as many of its own pixels as are nearest that size. */
void zy_grid(float h, float sc, int *n, int *cpx);

/* Where he goes, in panel pixels: his middle at (cx, cy) units on a panel
 * of `sc` pixels a unit, `cpx` pixels a cell of a frame of `n`. The frame's
 * box is drawn at (*x + f.i0 * cpx, *y + f.j0 * cpx). Whole pixels, so
 * every cell is whole. */
void zy_origin(int n, int cpx, float sc, float cx, float cy, int *x, int *y);
/* Design units (about the head's origin) to the launcher's units, for a
 * frame of `n` at `cpx` pixels a cell on a panel of `sc` */
static inline float zy_unit(int n, int cpx, float sc)
{
	return (float)cpx * (float)n / (sc * ZYPER_VW);
}

/* His head, on `n` cells across; false when it would not fit ZY_MAX */
bool zy_head(int n, const zy_look *o, zy_frame *f);

/* A cell of ZY_OUT round what is drawn on a grid `w` x `h`, `stride` cells a
 * row: on the four sides of every cell, in what was empty */
void zy_outline(uint8_t *c, int w, int h, int stride);

/* ---- his whole body, from the side: Try It's hero ------------------------------
 *
 * My picks in the stick calibration Zyper lab (2026-12-03), and in the pixel
 * Zyper lab (2026-12-05) the cell round him and lying down with his back
 * legs back. The side view in the mark's flat shapes and colors, put on
 * ZY_BODY_COLS x ZY_BODY_ROWS cells: a cell takes a shape's color when two
 * of its four quarter points are in it. He faces right, his middle between
 * columns ZY_BODY_COLS/2 - 1 and ZY_BODY_COLS/2, the ground under row
 * ZY_BODY_ROWS - 2; a cell is ZY_BODY_CELL units of his 76, which is 2
 * pixels of a 640 x 480 panel. Room for a whole jump and for the cell round
 * him. */
#define ZY_BODY_COLS 48
#define ZY_BODY_ROWS 42
#define ZY_BODY_CELL 3.2f

enum { ZY_BODY_STAND, ZY_BODY_WALK, ZY_BODY_RUN };

typedef struct {
	float    phase;      /* his legs' beat */
	int      gait;       /* ZY_BODY_STAND, _WALK, _RUN */
	bool     air;        /* in a jump or a hop */
	float    jy;         /* ...this many units up */
	float    jump_t;     /* how far through it, 0 to 1 */
	float    squash;     /* his height about the ground, 1 at rest */
	float    duck;       /* 0 standing, 1 lying */
	float    pitch;      /* his head: 1 up, -1 down */
	float    ear, wag, pant;   /* his ear back, his tail's wag, his tongue: 0 to 1 */
} zy_body_pose;

/* His body at `now` (any clock that only goes forward: his breath and his
 * wag), without the cell round him; zy_outline adds it */
void zy_body(const zy_body_pose *p, uint32_t now, uint8_t cells[ZY_BODY_ROWS][ZY_BODY_COLS]);

#endif
