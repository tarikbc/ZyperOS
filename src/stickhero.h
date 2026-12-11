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
 * lands), past it down he lies down. Past it down with a left or right
 * share he crawls: one pose, on his belly, his legs paddling, never lying
 * and running at once. Each of a stick's four ways counts once its own
 * share passes the line, and when the fourth does he is glad: a hop of
 * SH_GLAD_HOP and a pant (**zyper-pant**), once a stick and a set of
 * gains. */
#define SH_STILL    0.12f
#define SH_RUN      0.9f
#define SH_JUMP     42.0f   /* units, a whole jump */
#define SH_GLAD_HOP 24.0f   /* DESIGN.md 8.3's hop */

enum { SH_UP, SH_DOWN, SH_LEFT, SH_RIGHT, SH_WAYS };
enum { SH_STAND, SH_WALK, SH_RUNS, SH_CRAWL };
/* What he does at a push, one word each (Try It says it beside the circle):
 * a jump, lying down or a crawl, past the line, before his gait, his gait
 * before his head */
typedef enum { SH_DO_STILL, SH_DO_WALK, SH_DO_RUN, SH_DO_LOOK_UP, SH_DO_LOOK_DOWN, SH_DO_JUMP, SH_DO_LIE,
               SH_DO_CRAWL, SH_DOS } sh_do;
/* What a step answers, any of these together */
#define SH_EV_WAY  1u   /* a way counted for the first time */
#define SH_EV_GLAD 2u   /* the fourth of a stick's ways: he is glad */
#define SH_EV_SNORE 4u  /* asleep, a breath in: his snore */
#define SH_EV_OFF  8u   /* he takes off in his cape: the whoosh */
#define SH_EV_BACK 16u  /* ...and comes back: the whoosh, softer */

/* ---- his secret ---------------------------------------------------------------
 *
 * Nothing on the screen says it is there. A stick held past the run line down
 * for **hold-egg** without a break (a dip under the line starts the count
 * again; it counts the push, not the pose, so a crawl counts) and he falls
 * asleep where he is: his head goes down onto his paws over **zyper-doze**
 * (out), his eyes shut at 60% of it, and at its end he curls up, breathing
 * slowly (**zyper-sleep**), his pixel z's going up (zy_zee) and a snore once
 * a breath in. Let go, he sleeps on; the push that put him to sleep never
 * wakes him, but any other push does, a new one any way or that one turning
 * another way: his z's go in **exit** and he stretches over **zyper-stretch**
 * (a play bow with a yawn, then his hind legs back, then up), then does what
 * the push says.
 *
 * Held past the line up for **hold-egg** (jumping all the while), once he
 * lands his cape unfurls from his shoulders in the accent (**move**, out), he
 * stands in it for **hold-cape**, crouches for **press**, and flies up and
 * away toward the way he faces over **zyper-fly** (in), with a whoosh. Away
 * at least **hold-away**, he comes back once the stick is let go: in from the
 * other side over **zyper-return** (out), with a softer whoosh, landing with
 * the **press** squash, his cape folding away in **exit**, and he pants once,
 * proud.
 *
 * The four ways go on counting throughout, and his word beside the circle is
 * always the push's: only Zyper changes. Nothing here reaches the gains: the
 * calibration is what it was. */
typedef enum { SH_PLAY, SH_SLEEP, SH_WAKE, SH_CAPE, SH_FLY, SH_AWAY, SH_BACK } sh_mode;
/* Where a flight goes, in units: off toward the way he faces and up, and in
 * from behind him and a little up */
#define SH_FLY_ALONG   300.0f
#define SH_FLY_UP   340.0f
#define SH_BACK_ALONG  560.0f
#define SH_BACK_UP  140.0f
/* Asleep, he snores this long into each breath: as he breathes in */
#define SH_SNORE_AT 600u

typedef struct {
	float    off, phase;      /* along the ground, units; his legs' beat */
	int      face;            /* 1 right, -1 left */
	int      gait;            /* SH_STAND, SH_WALK, SH_RUNS, SH_CRAWL: his legs' */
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
	/* His secret (see above) */
	sh_mode  mode;
	unsigned mode_ms;         /* in this mode so far */
	unsigned down_ms, up_ms;  /* the push past the line down, or up, unbroken */
	float    sleep;           /* dozing off, 0 to 1 */
	bool     curled, shut;    /* asleep, curled up; his eyes */
	bool     held;            /* the push that put him to sleep is still on */
	float    breath;          /* 0 to 1 and back over zyper-sleep */
	unsigned snores;          /* this sleep's, so far */
	unsigned zees_ms;         /* since his z's began */
	bool     zees_going;      /* ...and they fade from zees_off, as he wakes */
	uint32_t zees_off;
	float    bow, yawn, reach;/* the stretch */
	float    fly, rock;       /* flying: his pose, and all of him turned */
	float    sx, fy;          /* units along (+ the way he faces) and up from where
	                           * he took off */
	int      side;            /* the way he flew off */
	float    cape, cape_fly;  /* unfurled; hanging 0 to streaming 1 */
	bool     folding;         /* the cape folding away since fold_at */
	uint32_t fold_at;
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
/* How much his z's show at `now`, 0 to 1: asleep with his eyes shut, and
 * going in exit as he wakes */
float sh_zees(const sh_hero *h, uint32_t now);
/* Whether he is on the strip: not while he is away */
static inline bool sh_seen(const sh_hero *h)
{
	return h->mode != SH_AWAY;
}

#endif
