/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36PRO_MEASURES_H
#define ZYPEROS_R36PRO_MEASURES_H

/* The R36 Pro's measures, in millimetres from the body's middle (x right,
 * z up; a depth from its face, back positive): the one place its 3D model
 * (tools/build-r36pro-model.py) reads them from. Each block says where it
 * comes from; the GUESSED block at the end is what no picture of one showed
 * well enough, and a volunteer with calipers replaces a number there and
 * says so beside it. No R36 Pro was measured with a tape or calipers yet.
 *
 * Front: the maker's straight view of its front with each key named, 4.49 px
 * a mm by the 83 mm its size sheet gives the body's width. The height comes
 * out as 131.5 (the sheet says 131), so the view is straight.
 * Back, Bottom: the maker's straight views of them, scaled by the same width.
 * The depth with the sticks comes out as 35.2 (the sheet says 35).
 * Sides: the maker's turned views, scaled along each side's own edge. */

/* ---- Front ------------------------------------------------------------ */
#define R36PRO_BODY_W     83.0f
#define R36PRO_BODY_H    131.6f
/* The body's corners */
#define R36PRO_CORNER_TOP  1.5f
#define R36PRO_CORNER_BOT  9.0f
#define R36PRO_GLASS_W    80.3f
#define R36PRO_GLASS_H    63.1f
#define R36PRO_GLASS_Z    32.2f
/* The d-pad: its span and its arms' width */
#define R36PRO_DPAD_X    -26.8f
#define R36PRO_DPAD_Z    -19.0f
#define R36PRO_DPAD_SPAN  22.2f
#define R36PRO_DPAD_ARM    7.6f
/* A B X Y, square caps with round corners */
#define R36PRO_A_X        34.8f
#define R36PRO_A_Z       -19.1f
#define R36PRO_B_X        26.7f
#define R36PRO_B_Z       -27.2f
#define R36PRO_X_X        26.7f
#define R36PRO_X_Z       -11.0f
#define R36PRO_Y_X        18.7f
#define R36PRO_Y_Z       -19.1f
#define R36PRO_KEY         7.8f
#define R36PRO_KEY_R       2.3f
/* FN, a football that turns under the finger */
#define R36PRO_FN_Z      -27.7f
#define R36PRO_FN_D        9.6f
/* SELECT and START, hearts, either side of the middle */
#define R36PRO_SELSTART_X  7.6f
#define R36PRO_SELSTART_Z -36.2f
#define R36PRO_HEART_W     7.7f
#define R36PRO_HEART_H     6.9f
#define R36PRO_MIC_Z     -35.7f
/* The sticks: the dish in the face and the cap */
#define R36PRO_STICK_X    26.7f
#define R36PRO_STICK_Z   -45.2f
#define R36PRO_STICK_WELL 22.1f
#define R36PRO_STICK_CAP  15.7f
/* The speaker's grille, a football pitch: its lines, the middle circle and
 * the two goals */
#define R36PRO_PITCH_Z   -13.4f
#define R36PRO_PITCH_W    20.4f
#define R36PRO_PITCH_H    12.3f
#define R36PRO_CIRCLE_D    8.0f
#define R36PRO_CIRCLE_T    1.6f
#define R36PRO_GOAL_X      8.1f
#define R36PRO_GOAL_W      4.2f
#define R36PRO_GOAL_H      9.8f
#define R36PRO_GOAL_T      2.1f
/* The words moulded in the face */
#define R36PRO_FN_WORD_Z -20.9f
#define R36PRO_SEL_WORD_Z -42.0f

/* ---- Bottom ----------------------------------------------------------- */
/* Its depths from the face: the seam between the two shells, where the
 * sides turn into the grips, the flat between the grips, the grips' backs,
 * and how far from the middle each grip is deepest */
#define R36PRO_SEAM_D     11.6f
#define R36PRO_THIN_D     14.0f
#define R36PRO_VALLEY_D   19.4f
#define R36PRO_GRIP_D     31.0f
#define R36PRO_GRIP_X     23.7f
/* How far the sticks and the football stand out of the face, and the keys */
#define R36PRO_STICK_OUT   4.1f
#define R36PRO_FN_OUT      3.3f
#define R36PRO_KEY_OUT     2.0f
/* DC and OTG either side of the headphones' jack, and their depth */
#define R36PRO_USB_X      11.2f
#define R36PRO_PORT_D      5.5f
/* The sound slits: two and a dot either side */
#define R36PRO_SLIT_X1    18.8f
#define R36PRO_SLIT_X2    22.7f
#define R36PRO_SLIT_X3    27.9f
#define R36PRO_SLIT_W      4.0f
#define R36PRO_SLIT_D      6.2f

/* ---- Back ------------------------------------------------------------- */
/* The screws, and the raised field for the label */
#define R36PRO_SCREW_X    35.1f
#define R36PRO_SCREW_Z1   57.5f
#define R36PRO_SCREW_Z2   24.2f
#define R36PRO_SCREW_Z3  -59.2f
#define R36PRO_LABEL_W    50.0f
#define R36PRO_LABEL_H    25.6f
#define R36PRO_LABEL_Z    46.0f
/* The shoulders, L1 and R1 outside, L2 and R2 inside: their middles and
 * widths; their tops at the outer and the inner side, their crests, their
 * feet */
#define R36PRO_L1_X       32.1f
#define R36PRO_L1_W       13.6f
#define R36PRO_L1_TOP_OUT 19.6f
#define R36PRO_L1_TOP_IN  22.2f
#define R36PRO_L1_CREST    7.6f
#define R36PRO_L1_FOOT     1.2f
#define R36PRO_L2_X       13.8f
#define R36PRO_L2_W       13.2f
#define R36PRO_L2_TOP_OUT 22.9f
#define R36PRO_L2_TOP_IN  24.1f
#define R36PRO_L2_CREST   11.4f
#define R36PRO_L2_FOOT     4.4f

/* ---- Sides ------------------------------------------------------------ */
/* Left: POWER, reset, the games' card. Right: the volume rocker, the
 * system's card. Middles and lengths along the side */
#define R36PRO_POWER_Z    42.8f
#define R36PRO_POWER_L     8.7f
#define R36PRO_RESET_Z    31.5f
#define R36PRO_RESET_L     6.6f
#define R36PRO_TF2_Z       7.4f
#define R36PRO_VOL_Z      37.2f
#define R36PRO_VOL_L      19.1f
#define R36PRO_TF1_Z       6.3f
#define R36PRO_TF_L       13.0f
/* How far behind the face: the keys and the cards' slits */
#define R36PRO_SIDE_D      8.0f
#define R36PRO_TF_D        6.2f

/* ---- GUESSED ---------------------------------------------------------- */
/* Not measured: the lit screen, 3.5 in at 4:3 in the middle of the glass;
 * the side keys' width across the side; how deep the grips' sides are at
 * the shoulders, how flat they are at the waist, and how deep the
 * shoulders' crests stand (seen in the turned views only) */
#define R36PRO_SCREEN_W   71.1f
#define R36PRO_SCREEN_H   53.3f
#define R36PRO_SIDE_W      3.4f
#define R36PRO_HUMP_D     18.5f
#define R36PRO_WAIST_D    29.0f
#define R36PRO_L1_D       28.2f
#define R36PRO_L2_D       29.6f

#endif
