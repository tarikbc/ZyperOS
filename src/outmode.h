/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_OUTMODE_H
#define ZYPEROS_OUTMODE_H

/* The mode a display is driven at (where the canvas goes on it is
 * src/canvasfit.h's). Pure: no SDL, no DRM, so the launcher and Diatom
 * (the connector's DRM modes) and tools/outmode-check.c run the same code.
 *
 * A panel lists one mode, and that one is taken, so nothing changes on one.
 * A TV on the HDMI port lists many, its EDID's preferred first: a 4K set
 * prefers 3840x2160, which the H700's Mali-G31 would have to fill on every
 * frame for a picture that is 1024x768 (the launcher) or a console's own
 * 320x240 (a game). So the mode is capped at 1920x1080 and 60 Hz, never
 * interlaced: the preferred one when it is inside that, the biggest inside it
 * otherwise, the rate nearest 60 Hz between equal sizes.
 *
 * The launcher and Diatom have to land on the SAME mode, or each handover
 * between them is a full modeset, which a TV answers with a second or more
 * of black while it locks on again. Both call this on the same connector's
 * list, so they do. */

#include <stdbool.h>
#include <stdlib.h>

#define OUTMODE_MAX_WIDTH  1920  /* a display mode cap, not a place on a screen */
#define OUTMODE_MAX_HEIGHT 1080
#define OUTMODE_MAX_HZ     60    /* DRM's vrefresh, rounded: 59.94 Hz is 60 */

typedef struct {
	int  w, h, hz;
	bool preferred;
	bool interlaced;
} outmode;

static inline bool outmode_inside(const outmode *m)
{
	return !m->interlaced && m->w > 0 && m->h > 0 &&
	       m->w <= OUTMODE_MAX_WIDTH && m->h <= OUTMODE_MAX_HEIGHT && m->hz <= OUTMODE_MAX_HZ;
}

/* The index of the mode to drive, or -1 for an empty list. A list with
 * nothing inside the cap (a set that offers 4K alone) gets its preferred
 * mode, or its first: a picture at a mode too big beats none. */
static inline int outmode_pick(const outmode *m, int n)
{
	int i, best = -1, pref = -1;

	if (!m || n <= 0) return -1;
	for (i = 0; i < n; i++)
		if (m[i].preferred) { pref = i; break; }
	if (pref >= 0 && outmode_inside(&m[pref])) return pref;
	for (i = 0; i < n; i++) {
		long area, best_area;

		if (!outmode_inside(&m[i])) continue;
		if (best < 0) { best = i; continue; }
		area = (long)m[i].w * m[i].h;
		best_area = (long)m[best].w * m[best].h;
		if (area > best_area ||
		    (area == best_area && abs(m[i].hz - 60) < abs(m[best].hz - 60)))
			best = i;
	}
	if (best >= 0) return best;
	return pref >= 0 ? pref : 0;
}

#endif
