/* SPDX-License-Identifier: GPL-3.0-only */
/* The top bar, DESIGN.md 11.12: the one header every screen that has one
 * draws, in one layout. The clock at the left end, from x 64, in **action**
 * **text** with tabular digits (2026-11-05: the time in the top left, where
 * the ZyperOS wordmark was); at the right end, ending at x 960, the
 * marks (src/status.h) and the battery's words left of the battery - its
 * percentage, or its time left - in **chrome** with tabular digits. One row 24
 * units tall, centered on y 64.
 *
 * Who draws it: the home and the games shelves, and the menus over them; every
 * screen over a paused game (#40); and every MP4 screen - its shelf, an
 * album's tracks, Now Playing, a video with its controls, and the lock screen
 * over them (2026-11-09: the same top bar component as the home screen and
 * the in-game menu). Each in its own theme and with its own colour for the
 * battery's words: the theme's text-soft, or text over a paused game, where a
 * white frame under scrim.game leaves text-soft at 4.4:1.
 *
 * There was a second layout until 2026-11-09, the clock beside the marks at
 * the right, which Now Playing, a video's controls and MP4's shelf used: two
 * top bars a screen apart. It is gone, and this file holds the one there is.
 *
 * What it shows is gathered by the caller (src/main.c's draw_topbar: the
 * radios, the battery, the clock's setting, a shot's fixed values); this file
 * places and draws it, and says where it drew. */
#ifndef ZYPEROS_TOPBAR_H
#define ZYPEROS_TOPBAR_H

#include <SDL.h>
#include <stdbool.h>

#include "cornerturn.h"
#include "status.h"

#define TOPBAR_CLOCK_X 64                       /* the clock's left edge */
#define TOPBAR_RIGHT   (canvas_w - TOPBAR_CLOCK_X) /* the battery's right edge, as far in as the clock */
#define TOPBAR_DY      28                       /* the row under status.h's */
#define TOPBAR_TOP     (STATUS_TOP + TOPBAR_DY) /* 52 */
#define TOPBAR_MID     (STATUS_MID + TOPBAR_DY) /* 64: the capitals' middle */

typedef struct {
	int          theme;     /* an index into DS_THEME, DS_LIGHT or DS_DARK */
	SDL_Color    soft;      /* the battery's words, when it is not low */
	status_marks marks;     /* what the marks show; pct_w is set here */
	const char  *clock;     /* "10:08", or NULL for none (a clock nobody set) */
	/* The battery's words, "82%" or "3 h 20 min", or NULL for none: MENU >
	 * Battery Icon on Bars, no reading, or marks.calc's dots in their place */
	const char  *batt;
	/* MENU > Battery Icon > Both (src/cornerturn.h): the words that take
	 * turns with `batt`, the time left or "On hold", or NULL for `batt`
	 * alone; `keys` what the two are (corner_kind), `turn` the turns' state
	 * and `now` its clock. `turn` NULL: the words do not turn. `posed`: `now`
	 * is a shot's moment in the turns (cturn_at), not the clock. */
	const char  *batt2;
	int          keys[2];
	cturn       *turn;
	uint32_t     now;
	bool         posed;
} topbar;

/* Where it drew, for the screens that place a line in its row
 * (topbar_half) and for a shot's checks */
typedef struct {
	SDL_Rect clock;         /* the clock's text; zero width for none */
	SDL_Rect marks;         /* the marks and the battery's words */
	int      marks_w;       /* status_marks_width's */
	int      batt_natural;  /* the battery's words as wide as they are, before
	                         * STATUS_PCT_MAX held them to their room; the
	                         * wider of the two that take turns */
	/* When the turns change by themselves, in ms (cturn_frame's wait): 0
	 * every frame while one moves, CTURN_NEVER with no turns */
	uint32_t turn_wait;
} topbar_drawn;

void topbar_draw(SDL_Renderer *r, topbar *t, topbar_drawn *out);

/* The clock alone, where and as the bar draws it (at the left end, from
 * x 64, in **action** **text**), faded to `k`: for a screen with no marks in
 * its row, the charging screen's (11.25), whose clock is in the same corner
 * as every other screen's. Its width, 0 for none. */
int topbar_clock(SDL_Renderer *r, const char *clock, int theme, float k);

/* How far either side of the screen's middle a line in the bar's row can
 * reach, clear of the clock and the marks by DS_GRID * 3 as they were drawn:
 * MP4's album title on its shelf and a video's title over its frame. The
 * screen's half where neither was drawn. */
int topbar_half(const topbar_drawn *d);

/* The song's mark (status_note_render), STATUS_NOTE wide from x, in the
 * bar's row: two eighth notes while the song plays, a pause's two bars
 * while it is paused. Before the song's name on the home (home_header). */
void topbar_song_mark(SDL_Renderer *r, int x, int theme, bool paused);

#endif
