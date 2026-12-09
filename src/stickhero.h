/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_STICKHERO_H
#define ZYPEROS_STICKHERO_H

/* Try It's stand-in game (src/stickcal_screen.h, DESIGN.md 11.74), the part
 * of it that is plain C with no SDL, so tools/stickhero-check.c holds it to
 * its rules: its hills, and its hero, Zyper, who moves by what a game gets
 * from a stick and is drawn by the Zyper module, on a grid of cells. */

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "design.h"   /* zyper-hop, zyper-pant, zyper-follow, quick, press */
#include "zyper.h"

/* ---- the hills ------------------------------------------------------------
 *
 * The strip's hills stand a pair every SH_HILL_EVERY units of their own
 * ground, which goes by at SH_HILL_SLOW of the hero's. A pair's two greens
 * swap with the next pair's, so a pair's greens are its own number's, the
 * number it keeps for as long as it is on the strip. (They were the number
 * of its place across the strip, which a pair leaves each time the strip
 * has gone one gap along: every pair then swapped its greens at once, each
 * 1029 units walked.) */
#define SH_HILL_EVERY  360.0f
#define SH_HILL_SLOW 0.35f

/* The pair `i` places from the strip's left edge (-1: the one that may
 * still reach in from before it) with the hero `off` units along: where it
 * begins, from the strip's left edge, and whether its greens are the
 * swapped ones */
static inline float sh_hill_x(float off, int i, bool *swapped)
{
	const float along = off * SH_HILL_SLOW;
	const float first = floorf(along / SH_HILL_EVERY);
	const long  n = (long)first + i;

	*swapped = (n & 1) != 0;
	return (float)n * SH_HILL_EVERY - along;
}

/* ---- the hero (my picks in the stick calibration Zyper lab, 2026-12-03) ----
 *
 * Zyper, whole, from his side. Left and right he walks under SH_RUN of a
 * push and runs past it, standing under SH_STILL, as before; his legs go
 * only for a left or right share (a push straight up ran on the spot). Up
 * and down use the same line: under it his head follows the stick
 * (**zyper-follow**), past it up he jumps SH_JUMP units (**zyper-hop**,
 * **quick** on the ground before the next, a 6% squash for **press** as he
 * lands), past it down he lies down. Each of a stick's four ways counts
 * once its own share passes the line, and when the fourth does he is glad:
 * a hop of SH_GLAD_HOP and a pant (**zyper-pant**), once a stick and a set
 * of gains. */
#define SH_STILL    0.12f
#define SH_RUN      0.9f
#define SH_JUMP     42.0f   /* units, a whole jump */
#define SH_GLAD_HOP 24.0f   /* DESIGN.md 8.3's hop */

enum { SH_UP, SH_DOWN, SH_LEFT, SH_RIGHT, SH_WAYS };
enum { SH_STAND, SH_WALK, SH_RUNS };
/* What he does at a push, one word each (Try It says it beside the circle):
 * a jump or lying down, past the line, before his gait, his gait before
 * his head */
typedef enum { SH_DO_STILL, SH_DO_WALK, SH_DO_RUN, SH_DO_LOOK_UP, SH_DO_LOOK_DOWN, SH_DO_JUMP, SH_DO_LIE, SH_DOS } sh_do;
/* What a step answers, any of these together */
#define SH_EV_WAY  1u   /* a way counted for the first time */
#define SH_EV_GLAD 2u   /* the fourth of a stick's ways: he is glad */

typedef struct {
	float    off, phase;      /* along the ground, units; his legs' beat */
	int      face;            /* 1 right, -1 left */
	int      gait;            /* SH_STAND, SH_WALK, SH_RUNS: his legs' */
	sh_do    doing;           /* the last push's word */
	bool     air;             /* in a jump or a hop */
	float    jy;              /* ...this many units up */
	float    jump_h;          /* its height, and how far through it he is */
	unsigned jump_ms, jump_len;
	bool     landed;          /* he has come down once: land_at is when */
	uint32_t land_at;
	float    squash;          /* his height about the ground, 1 at rest */
	float    duck;            /* 0 standing, 1 lying */
	float    pitch;           /* his head: 1 up, -1 down */
	float    ear, wag, pant;  /* his ear back, his tail's wag, his tongue: 0 to 1 */
	bool     got[2][SH_WAYS]; /* each stick's ways counted */
	bool     glad_done[2];
	bool     glad;            /* glad_at is when */
	uint32_t glad_at;
} sh_hero;

/* At rest, facing right, nothing counted */
void sh_begin(sh_hero *h);
/* The other gains are on (Y): the ways are counted again, on them */
void sh_recount(sh_hero *h);
/* `dt` ms of what a game gets from stick `stick` (0 left, 1 right): x and y
 * of full scale, y down. `now` is any clock that only goes forward; it may
 * wrap. */
unsigned sh_step(sh_hero *h, int stick, float x, float y, unsigned dt, uint32_t now);

/* ---- his drawing ------------------------------------------------------------
 *
 * Zyper's whole body from the side, the Zyper module's (src/zyper.h): the
 * pose he is in, and its cells, ZY_BODY_COLS x ZY_BODY_ROWS of them, without the
 * cell round him. */
zy_body_pose sh_body(const sh_hero *h);
void sh_cells(const sh_hero *h, uint32_t now, uint8_t cells[ZY_BODY_ROWS][ZY_BODY_COLS]);

#endif
