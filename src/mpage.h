/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MPAGE_H
#define ZYPEROS_MPAGE_H

/* A page of MP4's: a list on the ground (src/ds/rows.h) with what stands
 * beside it, its heading and its place on the shelf's line, its keys on the
 * foot, run by a loop of its own. The music pages (src/music_screen.c,
 * DESIGN.md 11.92) and the video pages (src/video_screen.c) are each one of
 * these with their own rows; what is the same on every one is here.
 *
 * A page is pushed by a call and popped by a return, and says how it was left
 * to the page under it (mp4_exit).
 *
 * The keys, on every page: A opens or plays, B goes back, L1 and R1 jump a
 * letter in a list by name and a page elsewhere, SELECT is Quick Settings,
 * whose song is Now Playing, MENU is MP4's menu, SELECT with START locks; X
 * and Y are the page's. Over your PICO-8 SELECT is Now Playing itself, while
 * something plays or is paused. */
#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>

#include "app.h"
#include "ds/bottom_menu.h"
#include "ds/glyph.h"
#include "ds/rows.h"
#include "ds/tabs.h"
#include "games.h"          /* games_frame: the shelf's line and keys */
#include "keyhints.h"
#include "listbox.h"        /* gl_boxes_for: the List view's column and its media's box */

/* A cover's pixels: a row's (DS_ROWS_THUMB units, on any panel), a quarter
 * of a first page's picture, and a page's whole cover */
#define MPAGE_THUMB_PX  96
#define MPAGE_QUAD_PX   256
#define MPAGE_COVER_PX  512

extern app *g_mpage_app;    /* the page that is drawing, for a row's cover */
extern int  g_mpage_shot;   /* a shot's page: one frame, the cursor here; -1 */

typedef struct mpage mpage;
struct mpage {
	unsigned gen;            /* the library it lists (g_mp4_gen), for a draw under a panel */
	void *ctx;
	char  heading[300];
	/* The list: how many rows there are, built again each pass (a library
	 * read again, Now Playing's row coming and going) */
	int  (*count)(mpage *p);
	const char *(*name_of)(void *ctx, int i);
	const char *(*end_of)(void *ctx, int i);
	void (*lead)(void *ctx, SDL_Renderer *r, int i, SDL_Rect box, bool focus, SDL_Color ink);
	int  (*mark_of)(void *ctx, int i);
	int  (*tone_of)(void *ctx, int i);      /* ds_rows' */
	bool (*done_of)(void *ctx, int i);
	/* A front page can draw and navigate its own tiles. MENU, Quick Settings,
	 * power, redraws, the top bar and the foot stay with this runner. */
	void (*body)(app *a, mpage *p, const shelf_frame *sf, uint32_t *wait);
	bool (*navigate)(app *a, mpage *p);
	bool (*down_open)(app *a, mpage *p, mp4_exit *how);
	bool (*y_open)(app *a, mpage *p, mp4_exit *how);
	/* Where the list stands on this canvas, and what stands beside it */
	void (*layout)(mpage *p, const shelf_frame *sf, const gl_boxes *b);
	void (*side)(app *a, mpage *p, const shelf_frame *sf, const gl_boxes *b, uint32_t *wait);
	/* The foot's keys, without SELECT's, which the runner adds */
	int  (*hints)(mpage *p, key_hint *h);
	/* A pressed on the focused row. True to leave the page, `how` said. */
	bool (*accept)(app *a, mpage *p, mp4_exit *how);
	/* The name row i is filed under, for L1 and R1; NULL: they page */
	const char *(*letter_of)(void *ctx, int i);
	/* X on the focused row (a song's details, Up Next's Remove). True to
	 * leave the page, `how` said. NULL: X does nothing here. */
	bool (*x_key)(app *a, mpage *p, mp4_exit *how);
	/* Y on the focused row (a video watched, or not), heard by itself. NULL: Y
	 * does nothing here. */
	void (*y_key)(app *a, mpage *p);
	/* Whether X and Y have something to do on the focused row, on a page whose
	 * rows are not all of a kind; where they have not they are denied. NULL:
	 * on every row. */
	bool (*keys_on)(const mpage *p);
	/* What a list with no rows says in their place; NULL nothing */
	const char *empty;
	const char *empty_why;   /* a second line under it, or NULL */
	bool up_back;            /* Up on the first row goes back */
	bool in_now;             /* Now Playing is the page directly below */
	/* One of the Videos pages: MP4's menu over it has Repeat, and not the
	 * songs' rows (sys_menu_mp4_rows) */
	bool videos;
	/* Tabs in the heading's place (a show's seasons), which L1 and R1 turn:
	 * `turn` with -1 or +1, false at an end. `title` then stands in the top
	 * bar's middle: whose tabs they are. */
	const ds_tabs *tabs;
	bool (*turn)(mpage *p, int dir);
	const char *title;
	/* Set by `turn` where the tab turned to is another page (what Search
	 * found of songs, and of videos): this one is left for it */
	bool turned;
	SDL_Rect col;
	int rows, row_h, lead_w;
	int n, cursor;
	app *a;
	ds_rows_motion m;
};


mp4_exit mpage_run(app *a, mpage *p);

/* Audio and video queues use the same rows and keep their own playback order. */
void mpage_queue_body(app *a, mpage *p, const shelf_frame *sf, uint32_t *wait, int (*track_of)(void *, int));

/* Whether something plays or is paused */
bool mpage_loaded(void);
/* After a screen over the page: whether the page is done too, `how` said */
bool mpage_after(app *a, mp4_exit got, mp4_exit *how);
/* The page drawn as what is under a panel of its own */
void mpage_behind(app *a, mpage *p);
void mpage_under(app *a, void *page);
/* What a press did, in the pill */
void mpage_say(const char *text);

/* How long something plays, as words: "36 min", "6 h 12 min"; "" for 0 */
void mpage_length(long long ms, char *out, size_t n);
/* A row's picture: a cover DS_ROWS_THUMB square, in the row's middle; and a
 * mark in the same place, on a tile of **raised** */
SDL_Rect mpage_thumb_box(SDL_Rect box);
void mpage_thumb_mark(SDL_Renderer *r, SDL_Rect box, ui_glyph g, bool focus);
/* A full-width list's layout: from the page's margins, as many rows as the
 * List view's rows take */
void mpage_wide(mpage *p, const shelf_frame *sf, const gl_boxes *b);

/* ---- the bottom menu over a page (src/ds/bottom_menu.h, DESIGN.md 11.3) ----------
 *
 * X's Details in MP4 are the design system's bottom menu, the part the
 * Album's Details are (my pick in the MP4 Menu lab, 2026-12-23; a panel in
 * the middle until then): a song's, Add to Playlist's list, a playlist's
 * own and a video's. The part lays out and draws; this is its keys over a page of MP4.
 * Up and Down go round and stop held at an end, A takes the row, Left and
 * Right turn a row whose value turns (A too) and the menu stays, and X, B
 * or MENU close it: X closes what X opened. */
typedef struct bottom_run {
	void (*under)(app *a, void *ctx);    /* the page it is over, drawn under it each time */
	void  *under_ctx;
	bool   live;                         /* and that page moves by itself (Now Playing's tape) */
	ds_bottom_menu m;
	/* The rows as they read now, asked before each draw: a value that
	 * turned, the minutes a timer has left */
	void (*rows)(struct bottom_run *b);
	/* A row whose value turns where it is read: true when this is one,
	 * turned a step `d` */
	bool (*turn)(struct bottom_run *b, int row, int d);
	void  *ctx;
} bottom_run;

#define BOTTOM_CLOSED (-1)       /* B, X or MENU */
#define BOTTOM_GONE   (-2)       /* MP4 is to close: POWER, Auto Off, a quit */

/* The row A took, or one of the two above. `rise`: it comes up from the
 * foot (not when it is back from a list opened over it). */
int bottom_menu_run(app *a, bottom_run *b, bool rise);

#endif
