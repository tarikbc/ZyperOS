/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R46H_MEASURES_H
#define ZYPEROS_R46H_MEASURES_H

/* The R46H's measures, in millimetres from the body's middle (x right, z
 * up; a depth from the middle of its thickness, the front negative): the
 * one place its drawing (r46h_model.c) and its art (src/tourdevice.c,
 * LAND_R46H) read them from. No R46H has been measured with calipers or a
 * tape yet: every number here is an ESTIMATE from published photos, each
 * says which, and a volunteer with calipers replaces one and says so
 * beside it.
 *
 * The scale: two straight-down photos of an R46H beside an R36H, whose
 * measures are a tester's tape's (r36h_measures.h): their backs side by
 * side, and their fronts. The R36H's glass (74.5 x 58.8) maps the photo of
 * the fronts onto millimetres (a plane's perspective from its four
 * corners), and the R36H's body, 144.9 x 71.8, mapped the same way, says
 * how far that map is off (3 % narrow, 2 % tall), which every place below
 * is corrected by. The photo of the backs gives the R46H's width again
 * (161.5) and its grips against its middle; a photo of its bottom edge
 * straight on gives its depth and its ports, scaled to its width; one of its
 * top edge its keys there. The maker's listings give no measures: a 4.0 in
 * 4:3 panel, 1024x768 (board HL-R46H-V20), and a 3000 mAh battery on the
 * label on its back. */

/* ---- The body ------------------------------------------------------------ */
/* 162 across (161.5 from the backs, 162.4 from the fronts, 165 from its
 * ports' spacing if they are the R36H's), 78.5 tall at the grips, 76 between
 * them, 21 deep (the bottom edge's photo, 20.4 at its middle, 22 at the
 * grips: one depth here) */
#define R46H_BODY_W     162.0f
#define R46H_BODY_H      78.5f
#define R46H_DEPTH       21.0f
/* Its corners: the top ones 12 round; the grips' at the bottom rounder,
 * not one circle (12 to 26 along the curve in the photo of the fronts): 18,
 * so the speaker's slots under the grips stay on the flat of the bottom
 * edge. Between the grips the bottom edge stands 2.5 higher than under them
 * (45 each side of the middle): not drawn, the body's outline stays one
 * convex shape */
#define R46H_CORNER      12.0f
#define R46H_GRIP_CORNER 18.0f

/* ---- Front, from the photo of the fronts --------------------------------- */
/* The glass, the black of it: 87.8 x 70.5, close under the top edge (0.7
 * below it), its middle 3.3 over the body's */
#define R46H_GLASS_W     87.8f
#define R46H_GLASS_H     70.5f
#define R46H_GLASS_Z      3.3f
/* The keys' columns 63.5 out from the middle (the d-pad -63.8, A B X Y's
 * middle 64.6, the sticks -62.5 and 63.8); the d-pad level with A B X Y
 * (12.2, 13.0), the sticks under them, -15.4 */
#define R46H_KEYS_X      63.5f
#define R46H_ROW_HI_Z    12.6f
#define R46H_ROW_LO_Z   -15.4f
/* The d-pad, 23 across (22.6 and 23.6), its arms 7.0 wide as the R36H's */
#define R46H_DPAD_R      11.5f
#define R46H_DPAD_ARM     3.5f
/* A B X Y about their middle, each 8.2 from it (8.7 up and down, 7.7 to
 * the sides); their caps 6.6 across */
#define R46H_FACE_D       8.2f
#define R46H_FACE_R       3.3f
/* SELECT and START, round keys 6.0 across beside the glass's top corners,
 * at -55.1 and +55.3, 30.6 up (30.3, 30.9); the words printed outside
 * them */
#define R46H_SELSTART_X  55.2f
#define R46H_SELSTART_Z  30.6f
#define R46H_SELSTART_R   3.0f
/* The sticks' wells, 24 across; their caps 15 */
#define R46H_STICK_WELL  12.0f
#define R46H_STICK_CAP    7.5f

/* ---- Top, from one photo of its edge (as the front faces you, left to
 * right), scaled to the body's width ------------------------------------ */
/* L1 and R1 outside, round the corners, 14.7 wide at -72.8 and +72.8; L2
 * and R2 inside them, 9.4 wide at -59.1 and +59.1 */
#define R46H_L1_X        72.8f
#define R46H_L1_R         7.35f
#define R46H_L2_X        59.1f
#define R46H_L2_R         4.7f
/* POWER and RESET left of the middle, pills 8.9 long; the volume a rocker
 * right of it, 18.3 long about 25.3: VOL- its left half, VOL+ its right,
 * each 9.2 long (to 0.1, so they meet) */
#define R46H_POWER_X    -30.7f
#define R46H_POWER_R      4.45f
#define R46H_RESET_X    -19.2f
#define R46H_RESET_R      4.45f
#define R46H_VOLDN_X     20.7f
#define R46H_VOLUP_X     29.9f
#define R46H_VOL_R        4.6f
/* The shoulders 9.1 deep across the edge, the pills 4.8, each about its
 * middle */
#define R46H_SHOULDER_D   9.1f
#define R46H_PILL_D       4.8f

/* ---- Bottom edge, from one photo of it straight on -------------------- */
/* As the front faces you, left to right: a speaker's slots at each end,
 * 13.6 long at -60 and +60, under the grips; the OTG USB-C; the TF1-OS
 * slot; the headphone jack; the TF2-GAME slot; the DC USB-C. The ports
 * stand where the R36H's do, within 1 (the same board's) */
#define R46H_GRILLE_X    60.0f
#define R46H_GRILLE_W    13.6f
#define R46H_OTG_X      -32.5f
#define R46H_DC_X        31.8f
#define R46H_USBC_W       8.3f
#define R46H_USBC_H       3.2f
#define R46H_TF1_X      -15.8f
#define R46H_TF2_X       15.7f
#define R46H_TF_W        12.0f
#define R46H_TF_H         1.6f
#define R46H_JACK_X      -0.4f
#define R46H_JACK_D       5.0f

/* ---- GUESSED -------------------------------------------------------------- */
/* Not in any photo well enough: the lit screen (the 4.0 in 4:3 panel's
 * 81.3 x 61.0, centred in the glass), and how far the top keys stand out
 * of the edge (the R36H's guesses) */
#define R46H_SCREEN_W    81.3f
#define R46H_SCREEN_H    61.0f
#define R46H_SHOULDER_RISE 1.0f
#define R46H_PILL_RISE    0.8f

#endif
