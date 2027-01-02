/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_QUICK_LAYOUT_H
#define ZYPEROS_QUICK_LAYOUT_H

/* Quick Settings, where each tile stands: pure numbers, in the canvas's
 * units, with no SDL and no app, so a check walks every handheld's set of
 * tiles in every language in a second (tools/quick-check.c).
 *
 * A page is, from the top: a row of wide tiles (the song is the first of
 * the first page), the level pills, each a row of the whole width, and the
 * small tiles in a grid. What a tile is, is its place in the order, not a
 * property of the tile: the first of a page are its wide ones. Four rules
 * hold for every page, on every canvas:
 *
 * - No hole: the tiles of a row fill it from margin to margin. A row with
 *   fewer tiles than its columns shares the width among those it has. The
 *   pages are as few as hold the tiles, split so that as few rows as can be
 *   are such rows, and a page that has room for one more row takes it from
 *   the next page.
 * - No tile left out: every tile that is given has its place, in the order
 *   it was given. A part put in or taken out moves the tiles after it and
 *   makes a row's tiles wider or narrower; it takes no other tile away.
 * - No cut word: a small tile's name is one line at QUICK_TEXT, and a
 *   value's word stands beside its mark. A tile whose name or whose longest
 *   word does not fit so takes a wide place at the page's end: there the
 *   name stands beside the mark, on two lines if one is too short, with
 *   the state's word under it; and where even that is too narrow it is
 *   drawn as the small tile is, on the place's whole width. A name (a
 *   network, a song) and a line of two things have no such place: they
 *   slide while the cursor is on their tile (src/quick_draw.c). Nothing a
 *   player reads is under QUICK_TEXT.
 * - A level can stand beside the level before it: the two have one row and
 *   a half of it each, so the row is as high and the pages are as many as
 *   with the first alone (Game Volume, beside Volume while a song plays over
 *   a game).
 * - Nothing appears for a part the handheld lacks: the caller gives only
 *   the tiles that exist now, and the others close up. */

#include <stdbool.h>

#include "ds/layout.h"

/* Every tile there is, in the order of a new card. The order and what is
 * hidden are the player's after Edit (kept by name: quick_id_word). */
typedef enum {
	QUICK_SONG,          /* MP4's song: A opens MP4, Y is Play and Pause */
	QUICK_BRIGHTNESS,    /* a level */
	QUICK_VOLUME,        /* a level */
	QUICK_GAMEVOL,       /* Game Volume, beside it: how loud a game is while MP4 plays over it */
	QUICK_CABLE,         /* USB Cable, while a computer is on it: File Transfer's is away then */
	QUICK_WIFI,
	QUICK_BLUETOOTH,
	QUICK_MULTIPLAYER,
	QUICK_NIGHT,         /* Night Mode */
	QUICK_RUMBLE,
	QUICK_LIGHTS,        /* LED Lights: all dark, or as MENU has them */
	QUICK_RECORD,        /* Record Screen */
	QUICK_NETWORK,       /* Private Network */
	QUICK_TRANSFER,      /* Wi-Fi File Transfer; File Transfer by cable alone */
	QUICK_SHARE_GAMES,   /* beside it: games to another handheld */
	QUICK_SHARE_SCREEN,
	QUICK_LOCK,          /* Lock Screen */
	QUICK_POWER,         /* Power Off */
	QUICK_APPEARANCE,
	QUICK_AUTO_OFF,
	QUICK_SSH,           /* with Developer Mode */
	QUICK_COLORS,        /* Screen Colors */
	QUICK_SAVER,         /* Screensaver */
	QUICK_TILES
} quick_id;

/* The word the card keeps for a tile ("wifi", "night"), and back; QUICK_TILES
 * for a word this release does not know */
const char *quick_id_word(quick_id id);
quick_id quick_id_parse(const char *word);

/* The canvas is 768 high and 1024 or more wide (src/canvas.h). The sizes
 * are the design's (design/tools/designdef.py's LAYOUT, DESIGN.md 11.99). */
#define QUICK_MARGIN     DS_QUICK_MARGIN
#define QUICK_GAP        DS_QUICK_GAP
#define QUICK_PEEK       DS_QUICK_PEEK       /* the screen under the sheet shows this much below it */
#define QUICK_TOP_H      DS_QUICK_TOP_H      /* the top line: time, date, battery */
#define QUICK_DOTS_H     DS_QUICK_DOTS_H     /* the foot: the page dots with L1 and R1 at their ends */
#define QUICK_PILL_H     DS_QUICK_PILL_H     /* a level pill (src/osdbar.h: the same pill) */
#define QUICK_TILE_W     DS_QUICK_TILE_W     /* a small tile's least width; the columns share the row */
#define QUICK_WIDE_W     DS_QUICK_WIDE_W     /* a wide tile's least width */
#define QUICK_TILE_H     DS_QUICK_TILE_H     /* a tile, and the tall form where every page has room */
#define QUICK_TILE_TALL  DS_QUICK_TILE_TALL
#define QUICK_TEXT        37   /* a tile's name: meta, the least a player reads (DESIGN.md 4) */
#define QUICK_SMALL_PAD  (2 * DS_QUICK_SMALL_PAD)                   /* a small tile's two sides around its name */
#define QUICK_WIDE_PAD   (DS_QUICK_WIDE_TEXT + DS_QUICK_WIDE_PAD)   /* a wide tile's mark and its sides, beside the name */
#define QUICK_GAUGE_W    (DS_QUICK_SWITCH_W + DS_QUICK_SMALL_PAD)   /* a switch or a meter beside a wide tile's name */
#define QUICK_PILL_SAY   (DS_QUICK_PILL_MARK + 64 + DS_QUICK_MARK_GAP + DS_QUICK_PILL_END)   /* a level's mark and its ends, beside a word in its steps' place */
#define QUICK_SMALL_SAY  (3 * DS_QUICK_SMALL_PAD + DS_QUICK_ART_MID + DS_QUICK_ART / 2)   /* a small tile's drawing and sides, beside its value's word */
#define QUICK_PAGES_MAX    4

typedef enum {
	QUICK_FORM_SONG,     /* a wide place: cover, title, artist, play mark */
	QUICK_FORM_WIDE,     /* mark, name and the state's line beside it */
	QUICK_FORM_SMALL,    /* mark above, name under it; in a small or a wide place */
	QUICK_FORM_PILL      /* a level: mark and segments, no word */
} quick_form;

/* One tile to place: what the caller knows of it */
typedef struct {
	quick_id id;
	bool level;        /* a pill */
	bool beside;       /* ...in the row of the level before it, each a half */
	bool song;         /* the song */
	bool gauge;        /* a switch or a meter stands at its top right, where a small tile has its value's word */
	int name_w;        /* its name on one line at QUICK_TEXT, in units */
	int two_w;         /* its name on two lines, the longer of them; name_w for one word */
	int say_w;         /* the longest word its state's line can be; 0 with none */
} quick_item;

typedef struct {
	quick_id id;
	quick_form form;
	int page;
	int x, y, w, h;    /* in units, of the sheet at rest */
	int row;           /* its row on the page, from 0: for the cursor's steps */
} quick_place;

typedef struct {
	int pages;
	int n;
	quick_place at[QUICK_TILES];
	int wide_h, small_h;   /* QUICK_TILE_H or QUICK_TILE_TALL, one pair for all pages */
	int uneven;            /* the pages with a row of fewer tiles than its columns */
} quick_plan;

/* Place `n` tiles, in their order, on a canvas of `canvas_w` x `canvas_h`
 * units: every one of them, so out->n is `n`. False if it cannot be done within
 * the rules (a tile that fits no page, a name too long for any place: the
 * check's red row); the plan is then the nearest there is. */
bool quick_layout(int canvas_w, int canvas_h, const quick_item *items, int n, quick_plan *out);

/* The room a state's line has at the least in a wide place, on a canvas
 * `canvas_w` wide */
int quick_wide_say(int canvas_w);

/* The cursor's next tile from `from` (an index of plan->at) on a d-pad step
 * (dx, dy of -1, 0, 1), within its page; -1 at an edge (left and right at
 * the page's side turn the page: the caller's). Two levels in one row take
 * Left and Right themselves, so up and down go through both: down to the
 * left one, then the right one, then the next row, and up the same way back. */
int quick_step(const quick_plan *plan, int from, int dx, int dy);

/* What breaks a rule in `plan`, as a line for the check's row; NULL if
 * nothing does */
const char *quick_plan_fault(int canvas_w, int canvas_h, const quick_item *items, int n, const quick_plan *plan);

/* The foot. What is in its middle, the dots between L1 and R1 or on a sheet
 * of one page the handle, `middle_w` wide, stands on the sheet's own middle
 * line, whatever is beside it. Over a menu the two ways back stand at the two
 * ends, `margin` in: a hint, `left_w` or `right_w` wide, that would come nearer
 * than `gap` to the middle leaves the foot whole, as on every foot (DESIGN.md
 * 11.4). `x0` is the middle's left end. */
typedef struct {
	int x0;
	bool left, right;
} quick_foot;

static inline quick_foot quick_foot_of(int canvas_w, int middle_w, int left_w, int right_w, int margin, int gap)
{
	const int x0 = (canvas_w - middle_w) / 2, x1 = x0 + middle_w;

	return (quick_foot){ .x0 = x0, .left = margin + left_w + gap <= x0, .right = canvas_w - margin - right_w - gap >= x1 };
}

/* The height a page's tiles stand in, under the top line: down to the foot.
 * A sheet of one page draws no dots in its foot, only the handle in the
 * foot's lower half, so there the upper half is the tiles' too. */
static inline int quick_page_room(int canvas_h, int pages)
{
	const int to_foot = canvas_h - QUICK_PEEK - QUICK_DOTS_H - QUICK_TOP_H;

	return pages == 1 ? to_foot + QUICK_DOTS_H / 2 : to_foot;
}

#endif
