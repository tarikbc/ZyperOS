/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_TOURDRAW_H
#define ZYPEROS_TOURDRAW_H

/* The tutorial on the screen (DESIGN.md 11.10): a pure function of
 * src/tour.h's state and the clock, drawn again every frame, as the tutorial
 * lab draws it. Every size is in the launcher's 1024x768 units and every
 * color is a role of the theme that is on.
 *
 * Zyper is main.c's, handed in, so there is one of him: his moves and his
 * shadow on Light are draw_zyper's. The volume and brightness bar is the
 * launcher's real one (plat_draw_osd), which the caller draws over this. */

#include <SDL.h>
#include <stdbool.h>
#include <stdint.h>

#include "tour.h"

/* Zyper as the tutorial draws him: posed by the rig (src/zyperrig.h's
 * zr_pose: tilt, tongue, ears, blink, the hop and breath as `dy`, which
 * leaves his shadow on Light where it was, and a hop's squash), toward the
 * ground by `dim`; `alpha` is his opacity, and `shadow` how strong that
 * shadow is, 0 for none: his shadow is baked for the height he stands at,
 * so none while he pops in by `scale` of his size, which takes his cells a
 * few at a time (draw_zyper_scaled). */
typedef struct {
	zr_pose pose;
	float   dim, shadow, scale;
	Uint8   alpha;
} tour_zyper;

/* How far a step's glyph (a 96-unit face, on the stage's foot) reaches up
 * into the stage */
#define TOUR_GLYPH_IN 48.0f

typedef struct {
	/* Zyper `h` tall about (cx, cy), the middle of his box where he
	 * stands. */
	void (*zyper)(void *ctx, float cx, float cy, float h, const tour_zyper *z);
	/* The power-off's Zyper, `t` ms into it, `h` tall, standing at (cx, cy)
	 * once in, in from `from_x` (the launcher's own frames, poweroff_frame's
	 * without the ground), at `alpha`: the power step's stage plays it. */
	void (*poweroff)(void *ctx, unsigned t, float cx, float cy, float h, float from_x,
	                 Uint8 alpha);
	void *ctx;
	/* Where ZyperOS is (P_ROOT): the choices' home screen previews are its
	 * res/tour/home-LAYOUT-THEME.png. NULL draws them as empty frames. */
	const char *root;
	/* The sticks step's stage: the measure's gauge (src/stickcal_screen.h),
	 * the caller's, which runs it, in the stage's box (x, y, w, h on the
	 * screen) at `op`, clear of the TOUR_GLYPH_IN at its foot the step's
	 * glyph stands in. NULL draws the stage empty. */
	void (*sticks)(void *ctx, SDL_Renderer *r, float x, float y, float w, float h, float op, uint32_t now);
	/* Record a Game's pill, the recording's own (src/recpill.h), `ms` into
	 * it, its top right corner at (right, y) on the screen, `k` of its size,
	 * at `op`. NULL draws none. */
	void (*record)(void *ctx, SDL_Renderer *r, float right, float y, float k, unsigned ms, float op);
	/* The screensaver step's picture of choice `i` (src/saver_pick.h) on the
	 * small screen `screen`. NULL draws them as empty frames. */
	void (*saver)(SDL_Renderer *r, int i, const SDL_Rect *screen);
	/* The Quick Settings step's sheet in `stage`, `down` of the way
	 * (quick_scene). NULL draws none. */
	void (*sheet)(void *ctx, SDL_Rect stage, float down);
	/* That step's demo (src/tour.h): the screensaver as it runs, the whole
	 * screen in a texture, drawn before this is called. NULL, or none yet,
	 * draws the dark it starts from. */
	SDL_Texture *(*demo)(void);
} tour_hooks;

/* The whole screen for `t` at `now`: the welcome, a step, or the finish.
 * It clears to the ground itself. Nothing for a tour that is over. */
void tour_draw(SDL_Renderer *r, const tour *t, uint32_t now, const tour_hooks *h);

/* A choice shown because the focus rests on it (src/restdemo.h), in the
 * tutorial's screensaver step and in Screensaver Shows' list in MENU
 * (src/saver_choice.c), on the screen's canvas. The ring round the small
 * picture `b`, `o` outside it, and the line filling it (0 to 1); `rest` is
 * the ring's opacity with no line, 1 where it is the focus's own: */
void tour_demo_ring(SDL_Renderer *r, const SDL_FRect *b, float rad, float o, float rest, float line);
/* and the picture `tex` grown out of `b` by `k` (0 to 1) over everything
 * drawn before it, which goes under the scrim or, `bare`, to the ground, its
 * keys under it with `keys` once it is there: */
void tour_demo_draw(SDL_Renderer *r, const SDL_FRect *b, float b_rad, float k, SDL_Texture *tex, bool bare,
                    bool keys);

/* What the drawing made for itself - the details panel and the stand-in bar
 * - goes, before its renderer does. Made again the next time it is drawn. */
void tour_draw_free(void);

/* How the foot's hints ("(A) Choose", "(START) Skip") are drawn: the
 * launcher's button hints (keyhints.h), a hint's width and a draw from x with
 * the row's middle at cy, at `alpha` of 255 */
void tour_hint_draw_set(int (*width)(const char *key, const char *label),
                        void (*draw)(SDL_Renderer *r, const char *key, const char *label, int x, int cy, int alpha));

#endif
