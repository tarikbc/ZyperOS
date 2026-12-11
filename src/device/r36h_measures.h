/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36H_MEASURES_H
#define ZYPEROS_R36H_MEASURES_H

/* The R36H's measures, in millimetres from the body's middle (x right, z
 * up; a depth from the middle of its thickness, the front negative): the
 * one place its drawing (r36h_model.c) and its art (src/tourdevice.c,
 * LAND_R36H) read them from. Each says where it comes from; the GUESSED
 * block at the end is what no picture showed well enough, and a volunteer
 * with calipers replaces a number there and says so beside it.
 *
 * Tape: an inch tape on a tester's unit (board HL-R36H-V21), read at its
 * inch lines on both sides of each edge: along the back, 5.698 in and
 * 5.714 in on two photos; across it, 2.825 in; and its thickness, the hook
 * on the front's edge, 0.659 in (the body, not the sticks' caps or the
 * shoulders). A maker's listing says 145 x 69 x 16.
 * Front: two straight-down photos of the front from well above it (9.7
 * and 6.9 px a mm), each scaled along its length and its height by the
 * tape's, so a camera tipped a little does not stretch one way: a place
 * here is the two photos' mean, and they agree within 1 mm.
 * Top: one photo of its top edge straight on, scaled to the tape's length
 * (15.5 px a mm), and its thickness for the depths across the edge. The top
 * keys' places are from that one photo alone; the tape in the photo of the
 * edge was off the table, so it only sets the scale's check. */

/* ---- Tape ------------------------------------------------------------- */
#define R36H_BODY_W     144.9f
#define R36H_BODY_H      71.8f
#define R36H_DEPTH       16.7f

/* ---- Front ------------------------------------------------------------ */
/* The glass, the black of it: 74.5 and 74.6 long, 58.9 and 58.7 high, its
 * middle on the body's */
#define R36H_GLASS_W     74.5f
#define R36H_GLASS_H     58.8f
#define R36H_GLASS_Z      0.0f
/* The keys' rows either side of the glass: the left stick level with
 * A B X Y's middle (10.3, 10.6; 10.2, 9.5), the d-pad level with the right
 * stick (-16.8, -16.1; -16.2, -15.1), both columns 56.0 out (55.3 to 56.6) */
#define R36H_KEYS_X      56.0f
#define R36H_ROW_HI_Z    10.2f
#define R36H_ROW_LO_Z   -16.1f
/* The d-pad, 21.8 across (22.1 and 21.5), its arms 7.0 wide */
#define R36H_DPAD_R      10.9f
#define R36H_DPAD_ARM     3.5f
/* A B X Y about their middle, each 7.9 from it (7.95 and 7.9; 8.0 and
 * 7.75); their caps 7.0 across (6.8, 7.3) */
#define R36H_FACE_D       7.9f
#define R36H_FACE_R       3.5f
/* SELECT and START, near-square keys in the top corners: 6.0 along the
 * body (6.4 on a nearer photo, 5.6) and 4.7 across it (4.6, 4.9), at
 * -46.8 and +47.4 (-46.8, +48.0), 26.6 up (26.1 to 27.2) */
#define R36H_SELSTART_X  47.3f
#define R36H_SELSTART_Z  26.6f
#define R36H_SELSTART_W   6.0f
#define R36H_SELSTART_H   4.7f
/* The sticks' wells, the light rings of the case round them, 21.6 to 22.6
 * across; their caps 13.6 (14.1 and 14.4 with the edge the photo shows) */
#define R36H_STICK_WELL  11.0f
#define R36H_STICK_CAP    6.8f
/* The body's corners, 8.0 round on the nearer front photo, the outline's
 * curve from where each edge stops being straight */
#define R36H_CORNER       8.0f

/* ---- Top, from one photo (as the front faces you, left to right) ------- */
/* L1 and R1 outside, round the corners, 12.0 and 11.3 wide at -66.5 and
 * +67.4; L2 and R2 inside them, 9.1 and 9.4 wide at -53.0 and +53.9: each
 * pair's mean either side */
#define R36H_L1_X        67.0f
#define R36H_L1_R         5.8f
#define R36H_L2_X        53.5f
#define R36H_L2_R         4.6f
/* POWER and RESET left of the middle, VOL- and VOL+ right of it, pills:
 * POWER 8.1 long, RESET 7.8, the volume keys 5.6 */
#define R36H_POWER_X    -30.2f
#define R36H_POWER_R      4.05f
#define R36H_RESET_X    -18.8f
#define R36H_RESET_R      3.9f
#define R36H_VOLDN_X     22.0f
#define R36H_VOLUP_X     32.9f
#define R36H_VOL_R        2.8f
/* The shoulders 9.4 deep across the edge, the pills 3.8, each about its
 * middle */
#define R36H_SHOULDER_D   9.4f
#define R36H_PILL_D       3.8f

/* ---- Back, from photos 02 and 13 ---------------------------------------- */
/* Read as the back is seen with the top edge up (photo 02) and with the tape
 * along it (photo 13, 16.9 px a mm at its inch lines), in the front's x: a
 * pad photo 02 shows on its left is at the front's right. The two grip pads,
 * light rubber, 20.4 wide and 44.0 tall, about the middle's height, 54.0
 * and 55.1 out from the middle on the two photos; their corners 3.0 */
#define R36H_PAD_X       54.6f
#define R36H_PAD_Z        0.0f
#define R36H_PAD_W       20.4f
#define R36H_PAD_H       44.0f
#define R36H_PAD_R        3.0f
/* The label plate on the battery cover (MODEL No.R36H), 39.3 x 22.2, its
 * middle 1.1 right of the body's and 0.6 under it (photo 02); the tape in
 * photo 13 gives the same width */
#define R36H_PLATE_X      1.1f
#define R36H_PLATE_Z     -0.6f
#define R36H_PLATE_W     39.3f
#define R36H_PLATE_H     22.2f

/* ---- Bottom edge, from photos 04 and 15 ---------------------------------- */
/* Its edge straight on (photo 04), scaled to the tape's length (14.2 px a mm),
 * as the front faces you, left to right; each opening about the middle of
 * the edge's depth (photo 15, the tape across it). A speaker grille at each
 * end, slots in rows of 2, 3 and 2; the OTG USB-C; the TF1-OS slot; the
 * headphone jack; the TF2-GAME slot; the DC USB-C */
#define R36H_GRILLE_X    53.4f
#define R36H_GRILLE_W    16.8f
#define R36H_OTG_X      -33.5f
#define R36H_DC_X        32.0f
#define R36H_USBC_W       9.7f
#define R36H_USBC_H       3.0f
#define R36H_TF1_X      -17.2f
#define R36H_TF2_X       15.7f
#define R36H_TF_W        12.4f
#define R36H_TF_H         1.6f
#define R36H_JACK_X      -0.8f
#define R36H_JACK_D       5.6f

/* ---- GUESSED ------------------------------------------------------------ */
/* Not measured: the lit screen (the R36S's panels, so its 70 x 52.5,
 * centred in the glass), and how far the top keys stand out of the edge
 * (the Smart Pro's: 1.0 for the shoulders, 0.8 for the pills) */
#define R36H_SCREEN_W    70.0f
#define R36H_SCREEN_H    52.5f
#define R36H_SHOULDER_RISE 1.0f
#define R36H_PILL_RISE    0.8f

#endif
