/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36XX_MEASURES_H
#define ZYPEROS_R36XX_MEASURES_H

/* The R36XX's measures, in millimetres from the body's middle (x right, z up;
 * a depth from its face, back positive): the one place its 3D model
 * (tools/build-r36xx-model.py) reads them from. Each block says where it
 * comes from; a volunteer with calipers replaces a number and says so beside
 * it. No R36XX was measured with a tape or calipers yet, and every picture
 * used is the maker's drawing, not a photo of one.
 *
 * Front: the maker's straight view, 7.13 px a mm by the lit screen, a 3.5 in
 * 4:3 panel. Its height then gives 53.1 mm for the panel's 53.3.
 * Depth: the maker's turned view, its camera from eight points of the front
 * (within 2 px); the side's outline gives the depths, within a millimetre.
 * Back: a slanted view, its camera from the side's key and slit, the corners
 * and the edges (within 1 mm); left and right then mirror within 0.7 mm. */

/* ---- Front ------------------------------------------------------------ */
#define R36XX_BODY_W     79.5f
#define R36XX_BODY_H    125.3f
/* The body's corners */
#define R36XX_CORNER_TOP  2.6f
#define R36XX_CORNER_BOT 12.0f
#define R36XX_GLASS_W    76.1f
#define R36XX_GLASS_H    58.9f
#define R36XX_GLASS_Z    31.7f
#define R36XX_GLASS_R     1.0f
/* The lit screen, 3.5 in, 4:3 */
#define R36XX_SCREEN_W   71.12f
#define R36XX_SCREEN_H   53.34f
#define R36XX_SCREEN_Z   31.3f
/* The d-pad: its span and its arms' width */
#define R36XX_DPAD_X    -25.1f
#define R36XX_DPAD_Z    -16.4f
#define R36XX_DPAD_SPAN  21.3f
#define R36XX_DPAD_ARM    6.4f
/* X top, A right, B bottom, Y left, each this far from their middle */
#define R36XX_FACE_X     25.3f
#define R36XX_FACE_Z    -16.4f
#define R36XX_FACE_D      7.85f
#define R36XX_FACE_R      3.45f
/* FN, round; SELECT and START, pills on a slant, their words under them */
#define R36XX_FN_Z      -25.3f
#define R36XX_FN_R        2.15f
#define R36XX_FN_WORD_Z  -21.0f
#define R36XX_PILL_X      7.3f
#define R36XX_PILL_Z    -33.0f
#define R36XX_PILL_L      7.6f
#define R36XX_PILL_W      3.6f
#define R36XX_PILL_TURN  30.0f
#define R36XX_LED_X       0.4f
#define R36XX_LED_Z     -32.8f
/* The speaker's pad between the d-pad and the keys, and the step round it */
#define R36XX_PAD_Z     -10.8f
#define R36XX_PAD_W      21.0f
#define R36XX_PAD_H      12.2f
#define R36XX_STEP_W     24.0f
#define R36XX_STEP_H     15.4f
/* The sticks: the well, the cap, its dished top */
#define R36XX_STICK_X    26.3f
#define R36XX_STICK_Z   -41.9f
#define R36XX_STICK_WELL 10.7f
#define R36XX_STICK_CAP   7.35f
#define R36XX_STICK_DISH  5.9f

/* ---- Depth ------------------------------------------------------------ */
/* At the side's edge: behind the screen, the crest under the shoulders, and
 * below it; the battery's door stands out further */
#define R36XX_THIN_D     14.1f
#define R36XX_CREST_D    18.7f
#define R36XX_CREST_Z     1.5f
#define R36XX_LOW_D      17.5f
#define R36XX_DOOR_D     21.5f
/* DC, headphones, OTG and four holes on each side in the bottom edge */
#define R36XX_PORT_D      3.8f
#define R36XX_DC_X      -10.5f
#define R36XX_OTG_X      10.9f
#define R36XX_WORD_D      7.9f
#define R36XX_VENT_X     19.4f
#define R36XX_VENT_DX     2.75f
/* The side keys: the volume and the lanyard's loop at the right, POWER and
 * reset at the left; a card's slit on each side (the left one: the maker's
 * list of parts names it, its place is the right one's) */
#define R36XX_SIDE_D      6.0f
#define R36XX_VOL_Z      37.7f
#define R36XX_VOL_L      15.0f
#define R36XX_POWER_Z    42.1f
#define R36XX_POWER_L     6.6f
#define R36XX_RESET_Z    31.5f
#define R36XX_RESET_L     3.2f
#define R36XX_TF_Z       10.4f
#define R36XX_TF_L       12.5f
#define R36XX_TF_D        4.7f
#define R36XX_LOOP_Z     52.3f
#define R36XX_LOOP_L      9.4f
#define R36XX_LOOP_OUT    2.1f

/* ---- Back ------------------------------------------------------------- */
#define R36XX_SCREW_X    33.8f
#define R36XX_SCREW_Z1   55.5f
#define R36XX_SCREW_Z2   24.2f
/* The shoulders, L1 and R1 outside, L2 and R2 inside: their middles, and how
 * much lower a millimetre further out is */
#define R36XX_L1_X       31.1f
#define R36XX_L1_W       15.2f
#define R36XX_L1_TOP     22.2f
#define R36XX_L1_FOOT     6.8f
#define R36XX_L1_LEAN     0.26f
#define R36XX_L2_X       13.3f
#define R36XX_L2_W       16.6f
#define R36XX_L2_TOP     25.6f
#define R36XX_L2_FOOT     9.4f
#define R36XX_L2_LEAN     0.12f
/* The battery's door, its top stepped up round its screw, and five bars */
#define R36XX_DOOR_X     34.2f
#define R36XX_DOOR_TOP  -11.7f
#define R36XX_DOOR_STEP  -7.0f
#define R36XX_DOOR_FOOT -57.5f
#define R36XX_DOOR_SCREW_Z -10.2f
#define R36XX_BAR_Z     -20.4f
#define R36XX_BAR_DZ      7.45f
#define R36XX_BAR_W      64.0f
#define R36XX_BAR_H       3.6f

/* ---- GUESSED ---------------------------------------------------------- */
/* Not measured: how far the keys, the sticks and the shoulders stand out,
 * the side keys' width across the side, and where the shell's halves meet */
#define R36XX_KEY_OUT     1.9f
#define R36XX_STICK_OUT   4.0f
#define R36XX_TRIG_D     21.3f
#define R36XX_SIDE_W      2.6f
#define R36XX_SEAM_D      9.8f

#endif
