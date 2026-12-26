/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/toastplace.h, which is where it is changed. Copy
 * it back here whole, below this note, when it changes there: make check fails
 * while the two differ (tools/check-copies.py). */
#ifndef ZYPEROS_TOASTPLACE_H
#define ZYPEROS_TOASTPLACE_H

/* Where a toast stands: one rule for the three programs that show one, the
 * launcher on its own screens, Diatom over a game and portkeys over a port.
 *
 * At the top, in the middle, where the level bar is (src/osdbar.h). The bar
 * never moves: it answers a press, now. So while it is up the toast stands
 * under it, and neither takes the other's place or time.
 *
 * `s` is panel pixels a unit, as osdbar_size takes it. */

#include <stdbool.h>

#include "osdbar.h"

/* From the top edge, in units: alone, and under the bar, whose pill ends
 * OSDBAR_Y + 12 + 64 down, with a grid step between the two */
#define TOAST_TOP       15
#define TOAST_UNDER_BAR (OSDBAR_Y + 12 + 64 + 2 * DS_GRID)

static inline int toast_place_y(float s, bool bar_up)
{
	return (int)((bar_up ? TOAST_UNDER_BAR : TOAST_TOP) * s + 0.5f);
}

static inline int toast_place_x(int surface_w, int toast_w)
{
	return (surface_w - toast_w) / 2;
}

#endif
