/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_K36_MEASURES_H
#define ZYPEROS_K36_MEASURES_H

/* The K36's measures, in millimetres from the body's middle (x right, z up;
 * a depth from its face, back positive): the one place its 3D model
 * (tools/build-k36-model.py) reads them from. Each block says where it comes
 * from; a volunteer with calipers replaces a number and says so beside it.
 * No K36 was measured with a tape or calipers yet.
 *
 * Front: the maker's straight view, 8.68 px a mm by the lit screen, a 3.5 in
 * 4:3 panel. The body is then 81.0 x 129.7 mm; the shops say 82 x 130.
 * Depth: the maker's view of its right side, 2.2 px a mm by the front keys'
 * places. Belly and sticks are then 38 mm together, as one shop says.
 * Back: a photo of a white one and the maker's turned view, by its edges,
 * within about 1.5 mm. Nobody's picture shows the bottom edge. */

/* ---- Front ------------------------------------------------------------ */
#define K36_BODY_W     81.0f
#define K36_BODY_H    129.7f
/* The body's corners */
#define K36_CORNER_TOP  1.8f
#define K36_CORNER_BOT  8.7f
#define K36_GLASS_W    78.6f
#define K36_GLASS_H    61.6f
#define K36_GLASS_Z    32.8f
#define K36_GLASS_R     1.0f
/* The lit screen, 3.5 in, 4:3 */
#define K36_SCREEN_W   71.12f
#define K36_SCREEN_H   53.34f
#define K36_SCREEN_Z   33.4f
/* The d-pad: its span and its arms' width */
#define K36_DPAD_X    -25.7f
#define K36_DPAD_Z    -16.4f
#define K36_DPAD_SPAN  22.7f
#define K36_DPAD_ARM    6.3f
/* X top, A right, B bottom, Y left, each this far from their middle */
#define K36_FACE_X     25.5f
#define K36_FACE_Z    -16.4f
#define K36_FACE_D      8.1f
#define K36_FACE_R      3.45f
/* FN, SELECT and START, pills with their words on them, the last two in one
 * hollow; the microphone's hole */
#define K36_FN_Z       -8.2f
#define K36_SELSTART_X  6.9f
#define K36_SELSTART_Z -29.8f
#define K36_PILL_W     10.4f
#define K36_PILL_H      4.1f
#define K36_HOLLOW_W   25.6f
#define K36_HOLLOW_H    5.5f
#define K36_MIC_Z     -18.5f
/* The sticks: the well, the cap, its dished top */
#define K36_STICK_X    23.4f
#define K36_STICK_Z   -45.7f
#define K36_STICK_WELL 11.3f
#define K36_STICK_CAP   7.0f
#define K36_STICK_DISH  5.5f

/* ---- Depth ------------------------------------------------------------ */
/* Behind the screen; where the shell's halves meet; under the shoulders;
 * the waist below them; the belly */
#define K36_THIN_D     15.3f
#define K36_SEAM_D     11.8f
#define K36_CREST_D    28.3f
#define K36_CREST_Z     1.6f
#define K36_WAIST_D    25.7f
#define K36_WAIST_Z   -13.3f
#define K36_BELLY_D    34.3f
#define K36_BELLY_Z   -46.5f
/* The right side: POWER, reset (RST) and the card with the system */
#define K36_SIDE_D      9.4f
#define K36_POWER_Z    48.5f
#define K36_POWER_L     7.5f
#define K36_RESET_Z    39.2f
#define K36_RESET_L     3.6f
#define K36_TF_Z        8.3f
#define K36_TF_L       11.8f
#define K36_TF_D        6.6f
/* The left side: one long black key */
#define K36_VOL_Z      40.0f
#define K36_VOL_L      19.0f
/* The top edge: the headphones, DC and OTG */
#define K36_JACK_X     21.0f
#define K36_DC_X       11.0f
#define K36_OTG_X     -19.0f
#define K36_PORT_D      8.5f

/* ---- Back ------------------------------------------------------------- */
#define K36_SCREW_X    35.5f
#define K36_SCREW_Z1   59.5f
#define K36_SCREW_Z2   27.0f
/* The two screws in the belly's foot, in deep holes */
#define K36_FOOT_X     31.0f
#define K36_FOOT_Z    -58.5f
/* The shoulders, L1 and R1 outside, L2 and R2 inside: their middles, and how
 * much lower a millimetre further out is */
#define K36_L1_X       28.4f
#define K36_L1_W       16.0f
#define K36_L1_TOP     22.4f
#define K36_L1_FOOT     3.6f
#define K36_L1_LEAN     0.07f
#define K36_L2_X       11.0f
#define K36_L2_W       16.0f
#define K36_L2_TOP     24.4f
#define K36_L2_FOOT     6.0f
#define K36_L2_LEAN     0.05f

/* ---- GUESSED ---------------------------------------------------------- */
/* Not measured: how far the keys and the side keys stand out, the hollow
 * between the belly's two halves, and the shoulders' lips */
#define K36_KEY_OUT     2.0f
#define K36_STICK_OUT   4.0f
#define K36_TRIG_D     29.2f
#define K36_SIDE_W      3.2f
#define K36_VALLEY      0.55f

#endif
