/* SPDX-License-Identifier: GPL-3.0-only */
/* A row of tabs in a heading's band (DESIGN.md 11.3): the tab that is on in
 * label text with the accent-ink bar under its name, the others in meta
 * text-dim beside it, the L1 and R1 glyphs at the band's ends, and the move
 * between two tabs. One part for MENU's six tabs, the in-game menu's and
 * MENU > Storage's two cards (11.32), so they are drawn alike. Part of the
 * design system (src/ds/, DESIGN.md "Where each part lives"). */
#ifndef ZYPEROS_DS_TABS_H
#define ZYPEROS_DS_TABS_H

#include <SDL.h>
#include <stdbool.h>

/* The tab on, the one it came from and which way (+1 for R1, -1 for L1),
 * and when on the animation clock, for the move between them; t0 0 is at
 * rest. How many tabs there are and the name of each. `ends`: the row ends
 * at its first and last tab, so L1 on the first and R1 on the last go
 * nowhere, and its tabs stand as one group centered on the row (Storage's
 * cards); false, it goes on round (MENU's). */
struct ds_tabs {
	int at, from, dir;
	unsigned t0;
	int count;
	const char *(*name)(int i);
	bool ends;
};
typedef struct ds_tabs ds_tabs;

/* How far a move is at `now`, 0 to 1 on **out** in **move**; 1 at rest */
float ds_tabs_p(const ds_tabs *t, unsigned now);

/* Turn the tabs one way, +1 for R1 and -1 for L1, at `now`: round the end,
 * or, for a row that ends, false at its end and nothing moves */
bool ds_tabs_turn(ds_tabs *t, int dir, unsigned now);

/* The row, its capitals centered on `cy`: the L1 glyph with its left end
 * at `zone_l`, R1 with its right end at `zone_r`, and the names between
 * them, as far as `names_r` at the right when something of the caller's
 * stands there before R1 (0: R1's own room). A row that goes round has the
 * tab on centered on `cx`; a row that ends has its group there. `p` is
 * the move's (ds_tabs_p). Returns the width of the bar under the name on,
 * and its center in *bar_cx (NULL for none), which go from the old name's
 * to the new one's as it moves. */
int ds_tabs_draw(SDL_Renderer *r, const ds_tabs *t, float p, int cx, int cy,
                 int zone_l, int zone_r, int names_r, int *bar_cx);

/* The bar under the name on: the home's underline, **accent-ink**, DS_BAR
 * high, centered on the heading's rule at `rule_y` */
void ds_tabs_bar(SDL_Renderer *r, int cx, int rule_y, int w);

#endif
