/* SPDX-License-Identifier: GPL-3.0-only */
/* The pop-up pill at the top (DESIGN.md "A second card"): a mark and one
 * line, said and gone by itself, over whatever screen draws it: "Second card
 * out", "9 games joined from the second card". One at a time: a new one
 * replaces the words where the pill is, with no second slide. It takes no
 * press. Part of the design system (src/ds/, DESIGN.md "Where each part
 * lives").
 *
 * A further fact, after a '\n', is a line of its own under the first (at
 * most three facts). As wide as its longest line and at most the standard
 * panel; a fact longer than that is two lines, balanced. In over **quick**
 * on **out**, sliding down 24 as it fades up; held **hold-short** for one
 * line, **hold-long** for two and **hold-line** more for each line after;
 * out over **fade-out**. Its clock is the caller's `now` (plat_now_ms), so a
 * host shot can stand it at any moment. */
#ifndef ZYPEROS_DS_POP_H
#define ZYPEROS_DS_POP_H

#include <SDL.h>
#include <stdbool.h>

/* Say `text` with mark `mark` (a ui_glyph, or -1 for none) at `now` */
void ds_pop_say(int mark, const char *text, unsigned now);
/* Whether it is up at `now`: the loop keeps drawing while it is */
bool ds_pop_up(unsigned now);
/* Drawn at `now`, last, over the screen: nothing when it is not up */
void ds_pop_draw(SDL_Renderer *r, unsigned now);
/* Gone at once: a screen that takes the whole display (a game) */
void ds_pop_clear(void);
/* What it says, "" when nothing: for the desk's state and the checks */
const char *ds_pop_text(void);

#endif
