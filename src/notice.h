/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_NOTICE_H
#define ZYPEROS_NOTICE_H

#include <stdbool.h>

#include <SDL.h>

#include "toastart.h"

/* A line of text, rendered to the file Diatom composites over a running game.
 *
 * This exists because the display has exactly one owner at a time. While a
 * game runs, that is Diatom, and this process must not present - so it cannot
 * put anything on screen itself. Diatom can, and already does for the volume
 * bar, but it has no font and is not getting one. So the text is rendered
 * here, to pixels, and carried over.
 *
 * Safe to call mid-game: rendering to a surface touches no display. Only
 * SDL_RenderPresent would, and nothing here presents.
 *
 * Its own file rather than part of cheevos.c because that one is deliberately
 * SDL-free - `make check-cheevos` links it with no SDL at all, and the parsing
 * and filtering it checks should not need a window to be tested.
 */

/* What a toast over a game or a port says. All but `head` may be left 0. */
typedef struct {
	const char *head;        /* the news: "Saved" */
	const char *body;        /* its detail: "Slot 2"; NULL or "" for one line */
	toastart_id art;         /* the drawing on its tile */
	toast_tone tone;         /* its sign, edge and tile (src/toast.h) */
	bool gray;               /* the drawing without its colors: not won yet */
	const char *picture;     /* a PNG in the drawing's place, `art` where it
	                          * will not load */
	bool square;             /* the picture cut square: an achievement's badge */
	bool slot;               /* the picture's place left empty for another
	                          * program: portkeys puts a port's screenshot
	                          * there, where this process cannot draw
	                          * (src/portmenu.h, PORT_SHOT_LIGHT) */
	bool zyper;              /* Zyper at the right end */
	bool won;                /* an achievement earned: its own sound */
	bool quiet;              /* no sound: it answers a press that had one */
	bool whole;              /* words of the UI's own, never cut: a line too
	                          * long is two, balanced, and a '\n' in `body` is
	                          * a further fact on a line of its own. The
	                          * launcher's own screens alone. */
	int value, target;       /* progress, a strip at the foot; target 0 none */
} notice;

/* Writes `path` in Diatom's overlay format: "DTOV", uint16 w, uint16 h, then
 * w*h BGRA rows, and with `slot` the square's place after them: "SLOT", then
 * x, y, the side and 0 as uint16. All little-endian, and in the PANEL'S
 * pixels: whoever shows it lays it one to one, or its cells blur. Where it
 * goes is src/toastplace.h's. False if there is no font or the file cannot
 * be written.
 *
 * Drawn in theme `theme_ix`, DS_LIGHT or DS_DARK, which the caller reads as
 * it asks: a notice is rendered while a game runs, and Auto can have turned
 * the theme at the Night Hours since the game started, so the theme is the
 * one on at this moment and never one this file kept. */
bool notice_render(const notice *n, const char *path, int theme_ix);

/* The same for Diatom, which scales what it is handed from the launcher's
 * units to the panel and lays it at the foot of the game */
bool notice_render_game(const notice *n, const char *path, int theme_ix);

/* Panel pixels a unit on this handheld */
float notice_scale(void);

/* The same pixels in memory, ARGB8888 with straight alpha, for the launcher's
 * own screens (src/hometoast.h): `key_w` units left empty at the right for a
 * key's glyph, where `box` says, with `word` drawn beside it; 0 for neither.
 * NULL when it cannot be made; the caller frees it. */
uint8_t *notice_pixels(const notice *n, int theme_ix, int key_w, const char *word, toast_box *box);

/* The slab alone, for a toast something lives on (Zyper, src/shelf_draw.c's
 * song pop-up): a tile `stand_w` units wide with nothing on it, 0 for none,
 * and the news on it, in one line; NULL for one the caller draws. `head_w`
 * and `body_w` are the lines' widths in units. */
uint8_t *notice_slab(const char *head, int stand_w, int head_w, int body_w, int theme_ix, toast_box *box);

/* A toast's news, the title's face at the small one's size: how much smaller
 * than its own, the width of `s` in units, and the room a slab's lines have */
float notice_head_k(void);
int notice_head_w(const char *s);
int notice_room(int stand_w);

/* The file `path` as a texture for the launcher's own screens, and where it
 * goes there in the canvas's units (src/toastplace.h): under the level bar
 * while `bar_up`. NULL when it cannot be read; the caller destroys it. */
SDL_Texture *notice_texture(SDL_Renderer *r, const char *path, SDL_FRect *at);
void notice_place(SDL_FRect *at, bool bar_up);

/* The thermometer alone, `size` pixels tall and half as wide: its outline in
 * `ink` and its mercury in `fill`, ARGB8888 with straight alpha, for a
 * texture (Zyper's bubble on the home, DESIGN.md 11.23). The caller frees
 * it; NULL when it cannot be made. */
SDL_Surface *notice_heat_mark(int size, ds_rgb ink, ds_rgb fill);

#endif
