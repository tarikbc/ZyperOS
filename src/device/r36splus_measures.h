/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36SPLUS_MEASURES_H
#define ZYPEROS_R36SPLUS_MEASURES_H

/* The R36S Plus's measures, in millimetres from the body's middle (x right,
 * z up; a depth from the middle of its thickness, the front negative): the
 * one place its drawing (r36splus_model.c) and its art (src/tourdevice.c,
 * SLAB_R36SPLUS) read them from. Each says where it comes from; the GUESSED
 * block at the end is what no picture of a Plus showed well enough, and a
 * volunteer with calipers replaces a number there and says so beside it.
 *
 * Photo A: an R36S and a Plus side by side, straight down from above, every
 * key and stick round in it. Its scale is the R36S's: 80 mm across its body
 * (r36s_model.c), 10.49 px a mm. The R36S's own keys measured the same way,
 * from its bottom edge, land within 0.45 mm of r36s_model.c's.
 * Photo B: the same two, front, side by side, hand-held (B's R36S scale
 * gives the Plus 85.0 x 138.9, within 1.4% of A's).
 * Tape: an inch tape across the Plus's front under its glass, 3.37 in
 * (85.6 mm, within 1.7% of A's width), and on its side, 0.55 in at the thin
 * part and 0.80 in at the grip.
 * Sides: straight photos of the Plus's left and right sides, scaled by its
 * length from A.
 * Back: the maker's straight picture of its back, scaled by its width from
 * A, its heights by the side photos' (it draws the body 4.5% longer). */

/* ---- Photo A ---------------------------------------------------------- */
#define R36SP_BODY_W     84.1f
#define R36SP_BODY_H    137.0f
/* The glass, from the top edge down to under the d-pad's top */
#define R36SP_GLASS_W    78.3f
#define R36SP_GLASS_H    80.5f
#define R36SP_GLASS_Z    25.8f
/* Where the face's two mouldings meet, 1 mm under the glass */
#define R36SP_SEAM_Z    -15.4f
/* The keys: the same caps as the R36S's in A, so its sizes (r36s_model.c) */
#define R36SP_DPAD_X    -26.1f
#define R36SP_DPAD_Z    -27.8f
#define R36SP_A_X        34.2f
#define R36SP_A_Z       -28.2f
#define R36SP_B_X        26.0f
#define R36SP_B_Z       -36.0f
#define R36SP_X_X        26.2f
#define R36SP_X_Z       -20.4f
#define R36SP_Y_X        18.3f
#define R36SP_Y_Z       -28.2f
#define R36SP_FN_Z      -40.1f
/* SELECT and START, and the sticks: each pair's mean, either side */
#define R36SP_SELSTART_X  7.3f
#define R36SP_SELSTART_Z -47.9f
#define R36SP_STICK_X    26.4f
#define R36SP_STICK_Z   -52.4f
/* The charge light's hole between SELECT and START */
#define R36SP_MIC_Z     -47.9f
/* The speaker's grille, the R36S's pattern (long, short, long; short,
 * long, short; long, short, long), its rows and columns as A has them */
#define R36SP_GRILLE_Z  -26.4f
#define R36SP_GRILLE_DZ   3.4f
#define R36SP_GRILLE_DX   5.6f
#define R36SP_SLOT_LONG   5.9f
#define R36SP_SLOT_SHORT  2.4f
#define R36SP_SLOT_H      1.4f

/* ---- Tape ------------------------------------------------------------- */
#define R36SP_THIN       13.9f       /* the thin part, 0.55 in */
#define R36SP_DEPTH      20.2f       /* to the grip's back, 0.80 in */

/* ---- Sides (the top edge at 68.5) -------------------------------------- */
/* Left: POWER a pill 6.8 long, 16.0 under the top edge, the reset hole
 * 3.2 across 27.1 under it */
#define R36SP_POWER_Z    52.5f
#define R36SP_POWER_R     3.4f
#define R36SP_RESET_Z    41.4f
#define R36SP_RESET_R     1.6f
/* Right: the volume rocker, 18.0 long, its middle 25.3 under the top edge */
#define R36SP_VOL_Z      43.2f
#define R36SP_VOL_R       4.5f
/* Each side key 3.3 wide across the side, its middle 7.3 behind the front */
#define R36SP_SIDE_W      3.3f
#define R36SP_SIDE_IN     7.3f
/* The grip's top (the ledge on the back) 70 under the top edge, and the
 * shoulders' tops 52 under it (the left side's 49.8, the right's 54.2, the
 * back picture's 51.3) */
#define R36SP_LEDGE_Z    -1.5f
#define R36SP_SHOULDER_Z 16.5f

/* ---- Back ------------------------------------------------------------- */
/* The shoulders' middles and half widths: L1 and R1 16.3 wide outside, L2
 * and R2 15.2 */
#define R36SP_L1_X       32.8f
#define R36SP_L1_R        8.1f
#define R36SP_L2_X       14.8f
#define R36SP_L2_R        7.6f
/* The label on the thin part's back, 50.9 x 26.7, its middle 21.2 under
 * the top edge; the grip's ribs from 84.3 under it, 2.5 apart, 70.7 wide */
#define R36SP_PANEL_W    50.9f
#define R36SP_PANEL_H    26.7f
#define R36SP_PANEL_Z    47.3f
#define R36SP_RIB_Z     -15.8f
#define R36SP_RIB_GAP     2.5f
#define R36SP_RIB_W      70.7f
#define R36SP_RIB_N      13

/* ---- GUESSED: the R36S's (r36s_model.c, SLAB_R36S) -------------------- */
/* Not measured on a Plus: the body's corners, how far the shoulders stand
 * past the back and how far under the ledge they start, and the lit
 * screen's size (the profile's 71.8 mm a side, from the 4.0 in diagonal on
 * the maker's sheet), centred in the glass, and the sticks' sizes */
#define R36SP_CORNER_TOP  3.0f
#define R36SP_CORNER_BOT  6.0f
#define R36SP_KEY_OUT     3.0f
#define R36SP_KEY_LOW     5.4f
#define R36SP_SCREEN     71.8f
/* The sticks' wells, caps and light rings (their places are A's) */
#define R36SP_STICK_WELL 11.0f
#define R36SP_STICK_CAP   7.5f
#define R36SP_STICK_RING  2.4f

#endif
