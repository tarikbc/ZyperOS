/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_NOWPLAYING_SCREEN_H
#define ZYPEROS_NOWPLAYING_SCREEN_H

/* MP4's Now Playing (DESIGN.md 11.21): the cover and the words, the
 * lock screen, and the video view. The screens are src/nowplaying_screen.c;
 * the player is src/mp4c.c, the lock's rule src/mp4lock.c. */
#include "app.h"
#include "menukeys_screen.h"
#include "mp4lock.h"
#include "mp4c.h"
#include "panel.h"
#include "platform.h"
#include "sys_menu.h"

#include <stdbool.h>
#include <stddef.h>

/* How far one step of left or right seeks, for the press `b` held in `in` */
double seek_step(const in_state *in, in_button b);
/* `sec` as minutes and seconds */
/* Y has something to do to the picture: it is not the screen's own shape */
bool np_video_fills(void);
void mmss(char *out, size_t n, double sec);
/* A chapter as Now Playing names it */
void chapter_label(int i, char *out, size_t n);
/* Now Playing drawn in Cover, the look it always had; when it next wants a
 * frame */
unsigned np_draw(app *a, const mu_now *mn, const char *next);
/* Now Playing drawn in the look that is on (src/nowplaying_looks.h) */
unsigned np_draw_now(app *a, const mu_now *mn, const char *next);

/* MENU's Lock Screen, asked from MP4's menu; whether a lock can happen
 * here */
void mp4_ask_lock(void);
/* Every song on the card, shuffled, playing; false with none */
int mp4_shuffle_start(int count);
bool mp4_shuffle_all(void);
/* With shuffle false, begin at the first song and keep the current play mode. */
bool mp4_play_all(bool shuffle);
/* MENU's Quit (or X there): MP4 closes after its menu */
void mp4_ask_quit(void);
bool lock_allowed(void);
/* An MP4 screen's presses: read, SELECT alone let go where Quick Settings does
 * not open (over your PICO-8: Now Playing, and closes it), a screen coming up,
 * and the volume, brightness, X and SELECT with START keys (true: lock) */
void mp4_input(app *a);
bool mp4_select(void);
bool mp4_start(void);    /* START alone, let go: the screen turns (11.67) */
void mp4_input_reset(void);
/* Quick Settings from a screen of MP4's own, asked each pass after its input:
 * SELECT alone, let go, through page_select, and what the sheet left to do,
 * one opened in MP4's menu or a panel of its too */
typedef enum {
	MP4Q_NOT,     /* nothing: go on. While select_waits() it draws this pass */
	MP4Q_DRAW,    /* back on the screen: it draws again */
	MP4Q_NOW,     /* the sheet's song: Now Playing, with something in it */
	MP4Q_LEAVE    /* the screen ends with *how, MP4_CLOSE or MP4_REBUILT */
} mp4_quicked;
mp4_quicked mp4_quick(app *a, mp4_exit *how);
bool mp4_keys(app *a);
/* The lock screen: its panel, and MP4's own keys' lock until it is let go
 * (src/menukeys_screen.h's one lock, over MP4's live picture) */
void lock_panel(app *a, const mp4lock *l, const mu_now *mn, bool video, bool show);
bool lock_panel_moving(void);
void lock_panel_end(void);
void mp4_locked(app *a);
bool mp4_keys_chord(app *a);
/* Whether MP4's screens are up (src/mp4_screen.c's mp4_front and
 * everything over it); and MP4's picture for the lock while they are and
 * something is loaded, playing or paused (what SELECT opens Now Playing
 * on), else NULL: MENU+L2 there locks over it, live */
bool mp4_up(void);
const mk_live *mp4_live(void);
/* MP4's menu over a library page or Now Playing, and
 * where it is open while it is (SMP_SHELF with none) */
mp4_exit mp4_menu(app *a, sm_mp4_place place);
sm_mp4_place mp4_menu_place(void);
/* A panel of MP4's own over one of its screens (a video's Subtitles and
 * Episodes, the Lock panel): menu_run, and MENU inside it closes it alone,
 * as it closes MP4's menu. Every panel that MP4 opens over its own screens
 * goes through this. True when MENU closed it. */
bool mp4_panel_run(app *a, const menu_style *st, menu_build_fn build, menu_key_fn key, void *ctx);

/* A frame of the video player, its controls and the header at k (0 hidden,
 * 1 shown) and the picture `grow` of the way to the whole screen (with the
 * header gone); when it next wants a frame by itself (0 while the title
 * slides). Whether the picture playing grows at all: a 16:9 one does not. */
/* What MP4 says of a video this handheld cannot play well, or has no picture
 * of, over `band`'s top; nothing with nothing against it. Album says it of
 * Immich's. */
void np_video_notice(SDL_Renderer *r, const SDL_Rect *band, const mu_now *mn, Uint8 al);
unsigned np_draw_video(app *a, const mu_now *mn, float k, float grow);
bool np_video_grows(void);

/* The controls' parts, for a clip's (src/clipcontrols.h), which Diatom puts
 * together from them: what the keys say, where `n` of them go with the times
 * and the bar, and the header over a picture that fills the screen, on a band
 * of its own, `y` its top. Of the hints `way` is the word of L2 and R2, and
 * `y` Y's, NULL for none; `choosing` 1 as a part's start is being set and 2 as its end is. */
typedef struct {
	SDL_Rect band, row;     /* the controls' surface; the times and the bar between them */
	int      keys_cy, head, gap;  /* the keys' middle, the header's height, and between a time and the bar */
} np_foot;
#define NP_VIDEO_DISC   120     /* the play disc of one that stands */
#define NP_VIDEO_BAND   0.92f   /* how much of the controls' surface there is */
#define NP_VIDEO_STANDS 0.45f   /* of the bar's fill in one that stands */
int np_video_hints(key_hint *h, bool playing, const char *way, const char *y, int choosing);
void np_video_foot(np_foot *f, const key_hint *h, int n);
unsigned np_video_head(SDL_Renderer *r, const char *title, int index, float fill, int y);
/* Now Playing, opened from the shelf or a list */
mp4_exit mp4_now_screen(app *a);

#endif
