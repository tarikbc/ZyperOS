/* SPDX-License-Identifier: GPL-3.0-only */
/* A question in tiles, or a list (DESIGN.md 11.18, 11.23, 11.36): a panel
 * (11.3) holding a heading, its rule, a tile per choice and the button hints
 * under them. Part of the design system (src/ds/, DESIGN.md "Where each part
 * lives"): it draws, the caller decides. The style is the caller's word, and
 * so is each tile's mark; nothing here reads a name to decide either. */
#ifndef ZYPEROS_DS_TILES_H
#define ZYPEROS_DS_TILES_H

#include <SDL.h>
#include <stdbool.h>

#include "menu.h"        /* menu_row, MENU_NOTE */
#include "menumotion.h"  /* mm_pose */
#include "ds/panel.h"     /* ds_pass: the caller's panel pass */

/* These bits travel with the mark in a list panel's closing snapshot. */
enum {
	DS_LIST_DISABLED = 1 << 14, DS_LIST_OFF = 1 << 15, DS_LIST_ON = 1 << 16,
	DS_LIST_CHEVRON = 1 << 17,
	DS_LIST_SWITCH = DS_LIST_ON | DS_LIST_OFF,
	DS_LIST_FLAGS = DS_LIST_SWITCH | DS_LIST_DISABLED | DS_LIST_CHEVRON,
	DS_LIST_SWITCH_ROOM = 96
};

typedef enum {
	DS_TILES_ROW,    /* tiles side by side: a mark and a name on two lines */
	DS_TILES_GRID,   /* two to a row, a name on one line (Computer Connected) */
	DS_TILES_LIST,   /* rows the panel's width, a line under each name (What did you plug in?) */
} ds_tiles_style;

typedef struct {
	ds_tiles_style style;
	const char *heading;
	/* The tiles, a row each - its name the label ("\n" between its two
	 * lines), its small line the value or NULL - up to the first note
	 * (MENU_NOTE). Then one note, the legend; or three: a line under the
	 * rule, a line under the tiles (MENU_NOTE(NULL) for none), the legend.
	 * A legend is packed button hints (keyhints.h) or a line of text. */
	const menu_row *rows;
	int n;
	/* A mark a tile, a ui_glyph (src/ds/glyph.h) in the tiles' order, or
	 * pixel art (src/ds/pixelmark.h, DS_PIXELMARK_*), larger, over a name on one
	 * line; UI_GLYPH_COUNT, or `marks` NULL, for none */
	const int *marks;
	/* A mark past the glyphs, for a panel that has drawings of its own (the
	 * DS_TILES_LIST style alone); NULL: glyphs only */
	void (*art_draw)(SDL_Renderer *r, int mark, int cx, int cy, bool lit);
	int sel;
	const char *legend;   /* when no note gives one */
	bool hints;           /* the hints shown: false while a question that came by itself waits */
} ds_tiles;

void ds_tiles_draw(SDL_Renderer *r, const ds_tiles *t, mm_pose pose, const ds_pass *pass);

#endif
