/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "db.h"
#include "design.h"   /* rest-read, hold-steady */

/* Each stick direction's calibration (#597): a stick's two halves reach
 * different lengths on each unit (an R36S-V21, 2026-12-01: X -1304..1800,
 * RX -1800..1230 of -1800..1800 at the board's gain), so a game read the
 * short side as a part push. The joypad driver scales each direction by a
 * gain of its own (plastron's kernel patch 8-px2-joypad-stick-tuning, the
 * files abs_{x,y,rx,ry}_{neg,pos}_tuning), so every program reading the
 * pad gets what the driver gives: the calibration measures how far each
 * direction reaches at gain 100 and keeps that reach in the handheld's
 * database ("stick.x.neg"...), and the launcher writes the gains at each
 * start. Nothing stored, nothing written: the device tree's gains, as
 * before.
 *
 * The screen that measures is src/stickcal_screen.h (DESIGN.md 11.74); the
 * measure itself, below, is plain C with no SDL, so tools/stickcal-check.c
 * drives it. */

#define STICKCAL_DIRS 8
#define STICKCAL_FULL 1800   /* the driver's full scale each way */
/* Of a direction's furthest point, the share that meets full scale: a push
 * to the edge seldom comes back to the very furthest point measured, so
 * 2% of travel is kept spare, as muOS's joycal keeps (its 0.02 margin) */
#define STICKCAL_KEEP 98
/* The gain the driver takes when its device tree names none for a
 * direction (5-rocknix-joypad.patch, ADC_TUNING_DEFAULT) */
#define STICKCAL_TREE_DEFAULT 180

/* Direction i (0..7): x neg, x pos, y neg, y pos, rx neg, rx pos, ry neg,
 * ry pos, as the input device reports them */
const char *stickcal_name(int i);   /* "abs_x_neg" */
const char *stickcal_key(int i);    /* "stick.x.neg" */

/* The driver's gain, in percent, for a reach measured at gain 100: 0 when
 * it would fall outside the 1..1000 the driver takes */
int stickcal_gain(int reach);

/* The folder holding the driver's files ("" when no joypad has them: no
 * sticks), found once */
const char *stickcal_dir(void);

/* The gains of the reaches d keeps, written into dir's files (NULL:
 * stickcal_dir()); how many were written */
int stickcal_apply(db *d, const char *dir);

/* Every direction at gain 100, for the calibration to measure; how many
 * written */
int stickcal_measure(const char *dir);

/* The eight gains in dir's files now (NULL: stickcal_dir()), into g; true
 * when all eight were read. Taken before a measure, so a cancel puts back
 * exactly what was there. */
bool stickcal_read(const char *dir, int g[STICKCAL_DIRS]);

/* g written into dir's files (NULL: stickcal_dir()); how many */
int stickcal_write(const char *dir, const int g[STICKCAL_DIRS]);

/* The gains the device tree gives, by reported direction, into g: the
 * joypad's of_node (dir/of_node, the driver's own link), its
 * abs_{x,y,rx,ry}-{p,n}-tuning each a big-endian u32, one it lacks the
 * driver's STICKCAL_TREE_DEFAULT. The driver reports an axis negated where
 * its invert-abs{x,y,rx,ry} is there, after the gain, so a reported
 * direction's gain is the tree's of the same side (n for negative) unless
 * that axis is inverted, then the other side's. False when dir has no
 * of_node. */
bool stickcal_tree(const char *dir, int g[STICKCAL_DIRS]);

/* Whether d keeps a calibration: any of the eight reaches */
bool stickcal_kept(db *d);

/* Stick `stick`'s four reaches (0 the left: x neg, x pos, y neg, y pos; 1
 * the right: rx..., ry...) kept in d */
void stickcal_keep(db *d, int stick, const int reach[4]);

/* Reset: the kept reaches deleted from d and the device tree's gains
 * written into dir's files (NULL: stickcal_dir()); how many written */
int stickcal_reset(db *d, const char *dir);

/* ---- the measure (my picks in the stick calibration lab, 2026-12-01) ------
 *
 * Both sticks let go first: every read within STICKCAL_REST_SPREAD of the
 * others for STICKCAL_REST_MS and within STICKCAL_REST_FAR of the middle (a
 * stick held pushed is no rest). Then one stick at a time, the left and then
 * the right, spun round its edge: each of the eight ways (45 degrees each)
 * counts once the stick has been out that way twice past half the range,
 * the second time adding under 2% to the first, and its furthest past 60%
 * (the shortest side measured, 68%, passes; a gentle spin does not). Once
 * every way counts, a ring fills for STICKCAL_HOLD_MS; a reach 2% further
 * starts it again, a way that stops counting stops it; full, the stick is
 * done, and after the right one the measure is.
 *
 * The reads are at gain 100 (stickcal_measure), where the driver's clamp at
 * full scale hides no end; the rules above and the outline are on the
 * scale a game gets with the gains that were in force before (`scale`), so
 * the shape is what a game reads today. What is kept is each axis's
 * furthest each way at gain 100, from the driver's own middle. */

#define STICKCAL_BINS        64     /* the outline: one furthest point a bin of angle */
#define STICKCAL_WAYS        8
#define STICKCAL_REST_MS     DS_MS_REST_READ
#define STICKCAL_HOLD_MS     DS_MS_HOLD_STEADY
#define STICKCAL_REST_SPREAD 160    /* units on today's scale */
#define STICKCAL_REST_FAR    600
#define STICKCAL_WAY_IN      0.5f   /* out that way: past half the range */
#define STICKCAL_WAY_MIN     0.6f   /* a way counts only past 60% */
#define STICKCAL_WAY_GREW    0.02f  /* the second visit adds under 2% */
#define STICKCAL_OUTLINE_MIN 0.2f   /* the outline starts past a fifth */
#define STICKCAL_OUTLINE_CAP 1.25f

typedef enum { SC_REST, SC_GO, SC_HOLD, SC_DONE } sc_stage;

/* One of the eight ways: its furthest, and before this visit; how many
 * visits; out that way now; counted */
typedef struct {
	float max, before;
	int   visits;
	bool  inside, steady;
} stickcal_way;

/* One stick's record */
typedef struct {
	int          lo[2], hi[2];          /* x and y's furthest each way, at gain 100 */
	float        bins[STICKCAL_BINS];   /* the outline: of full scale, today's */
	stickcal_way way[STICKCAL_WAYS];    /* 0 right, then clockwise (y down) */
	/* The last read past the outline's floor, for the bins a spin passes
	 * between two reads: its bin and its reach (last_on: there is one) */
	int          last_bin;
	float        last_rr;
	bool         last_on;
} stickcal_rec;

typedef struct {
	sc_stage     stage;
	int          stick;                 /* the one measured: 0 left, 1 right */
	stickcal_rec rec[2];
	int          scale[STICKCAL_DIRS];  /* the gains a game had before, percent */
	/* The rest: since when the reads have held still, and their spread */
	uint32_t     rest_t0;
	bool         rest_on;
	int          rest_lo[4], rest_hi[4];
	long         rest_sum[4];
	int          rest_n;
	/* The hold: since when, and each way's furthest when it began */
	uint32_t     hold_t0;
	float        hold_base[STICKCAL_WAYS];
	uint32_t     go_t0;                 /* when this stick's spin began */
} stickcal_run;

/* What a frame of the measure did, for its sound */
typedef enum {
	SC_EV_NONE,
	SC_EV_RESTED,   /* the rest is read: the spin begins (move) */
	SC_EV_WAY,      /* a way began to count (move, soft) */
	SC_EV_NEXT,     /* the left stick is done: the right one's turn (accept) */
	SC_EV_DONE      /* both done (reward): the caller keeps and applies */
} sc_event;

/* A new measure at `now`, with the gains a game had (scale, percent; NULL
 * or a gain of 0: the device tree's default) */
void stickcal_begin(stickcal_run *r, const int scale[STICKCAL_DIRS], uint32_t now);

/* One read of both sticks at gain 100 (x then y, each -1800..1800) at
 * `now`: the measure's step, and what it did */
sc_event stickcal_step(stickcal_run *r, const int left[2], const int right[2], uint32_t now);

/* A read of stick `stick` on today's scale, of full scale (1 the end) */
void stickcal_today(const stickcal_run *r, int stick, const int raw[2], float *x, float *y);

/* The rest's ring, 0 to 1; the hold's, 0 to 1 (0 outside them) */
float stickcal_rest_fill(const stickcal_run *r, uint32_t now);
float stickcal_hold_fill(const stickcal_run *r, uint32_t now);

/* Whether way `w` (0 right, clockwise) of stick `stick` counts */
bool stickcal_way_steady(const stickcal_run *r, int stick, int w);

/* Stick `stick`'s four reaches measured (x neg, x pos, y neg, y pos), as
 * stickcal_keep takes them */
void stickcal_reaches(const stickcal_run *r, int stick, int reach[4]);
