/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/canvasfit.h, which is where it is changed: the
 * launcher, this port and portkeys get the same canvas from a panel, and
 * draw the launcher's pictures at the same scale on it. Copy it back here
 * whole, below this note, when it changes there: make check fails while the
 * two differ (tools/check-copies.py). */
#ifndef ZYPEROS_CANVASFIT_H
#define ZYPEROS_CANVASFIT_H

/* The canvas a panel gets, and how it goes on that panel, for every program
 * that draws in the launcher's units: the launcher (src/canvas.h), its copy
 * of the canvas onto a panel (src/device/pixel2.c), Diatom's ports (the
 * level bar, On-Screen Stats and the notices over a game) and portkeys (the
 * same over a port). Plain C and nothing else, so Diatom carries a copy
 * (diatom/port/canvasfit.h) and the checks compile it alone.
 *
 * The canvas is at least 1024 units wide and at least 768 high, and has
 * the panel's shape on the 8-unit grid (DESIGN.md 2): 1024 x 768 on 4:3,
 * 1368 x 768 on 16:9, 1024 x 1024 on 1:1. A panel wider than 4:3 gives the
 * canvas more width, a narrower one more height; the 4:3 block, 1024 x 768,
 * fits in every canvas. It fills the panel, which shows a unit at the
 * panel's height over the canvas's: 0.625 pixels on the 640x480 panels (the
 * GKD Pixel 2, the R36S), 1 on the Brick's 1024x768, 0.9375 on the Smart
 * Pro's 1280x720, 0.703 on the R36S Plus's 720x720. A program that knows
 * only its surface (Diatom, portkeys) gets the canvas the launcher has from
 * the surface's shape, as the launcher gets it from its profile's: the
 * panels have square pixels. */

/* The 4:3 block: the least a canvas is each way */
#define CANVAS_W     1024
#define CANVAS_H     768
/* The most it is each way: from a 1:1 panel to a 2:1 one */
#define CANVAS_W_MAX 1536
#define CANVAS_H_MAX 1024

typedef struct { int w, h; } canvasfit_size;
typedef struct { int x, y, w, h; } canvasfit_box;

/* The canvas for a panel of this shape: CANVAS_H times the shape wide and
 * CANVAS_W over the shape high, each to the nearest 8 units, at least the
 * 4:3 block and at most CANVAS_W_MAX x CANVAS_H_MAX. One of the two is the
 * block's own: a shape wider than 4:3 is CANVAS_H high, a narrower one
 * CANVAS_W wide. A shape it cannot read (a zero) is 4:3's. */
static inline canvasfit_size canvasfit_for(int shape_w, int shape_h)
{
	canvasfit_size c = { CANVAS_W, CANVAS_H };
	long w, h;

	if (shape_w <= 0 || shape_h <= 0) return c;
	/* (CANVAS_H * sw / sh) / 8 and (CANVAS_W * sh / sw) / 8, rounded,
	 * times 8 */
	w = ((long)CANVAS_H * shape_w * 2 + (long)shape_h * 8) / ((long)shape_h * 16) * 8;
	h = ((long)CANVAS_W * shape_h * 2 + (long)shape_w * 8) / ((long)shape_w * 16) * 8;
	c.w = (int)(w < CANVAS_W ? CANVAS_W : w > CANVAS_W_MAX ? CANVAS_W_MAX : w);
	c.h = (int)(h < CANVAS_H ? CANVAS_H : h > CANVAS_H_MAX ? CANVAS_H_MAX : h);
	return c;
}

/* Where canvas `c` goes on a panel W x H pixels as it is seen (landscape):
 * the whole panel when `c` is the canvas the panel's shape makes, which is
 * a unit at H / c.h both ways but for the 8-unit grid's part of a pixel
 * across (the Smart Pro's 1368 units on 1280 pixels); any other canvas (a
 * profile that is not this panel's) as large as it goes at its own shape,
 * in the middle. Nothing for a panel that cannot be read. */
static inline canvasfit_box canvasfit_place(canvasfit_size c, int panel_w, int panel_h)
{
	canvasfit_box b = { 0, 0, panel_w, panel_h };
	canvasfit_size own;
	float k;

	if (panel_w <= 0 || panel_h <= 0 || c.w <= 0 || c.h <= 0) {
		b.w = b.h = 0;
		return b;
	}
	own = canvasfit_for(panel_w, panel_h);
	if (own.w == c.w && own.h == c.h) return b;
	k = (float)panel_w / (float)c.w;
	if ((float)panel_h / (float)c.h < k) k = (float)panel_h / (float)c.h;
	b.w = (int)((float)c.w * k + 0.5f);
	b.h = (int)((float)c.h * k + 0.5f);
	b.x = (panel_w - b.w) / 2;
	b.y = (panel_h - b.h) / 2;
	return b;
}

/* A panel's pixels to one unit of canvas `c` on it (canvasfit_place): what
 * the launcher's sizes are multiplied by to be drawn there. 0 for a panel
 * that cannot be read. */
static inline float canvasfit_scale(canvasfit_size c, int panel_w, int panel_h)
{
	const canvasfit_box b = canvasfit_place(c, panel_w, panel_h);

	return b.h > 0 ? (float)b.h / (float)c.h : 0.0f;
}

/* The same on a surface that is the whole panel, in the canvas its own shape
 * makes: what Diatom and portkeys draw the launcher's pictures at */
static inline float canvasfit_surface_scale(int panel_w, int panel_h)
{
	return canvasfit_scale(canvasfit_for(panel_w, panel_h), panel_w, panel_h);
}

#endif
