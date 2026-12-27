/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RX6H_MEASURES_H
#define ZYPEROS_RX6H_MEASURES_H

/* The RX6H's measures, in millimetres from the body's middle (x right, z up;
 * a depth from its face, back positive): the one place its 3D model
 * (tools/build-rx6h-model.py) reads them from. Each block says where it comes
 * from; a volunteer with calipers replaces a number and says so beside it.
 * No RX6H was measured with a tape or calipers yet.
 *
 * Front: the maker's straight view of its front, 4.69 px a mm by its lit
 * screen, 3.5 in at 4:3. A frame of an owner's video, laid flat by the lit
 * screen's four corners, puts each key within 2 mm of it. (The shops' 170 x
 * 80 mm fits neither.)
 * Back: the maker's straight view of its back, at the same scale.
 * Depth: the maker's picture of the bottom edge of the Abxylute E1, which has
 * this shell. Its lit screen's corners give the camera, which then puts the
 * glass's edges within a pixel; the depths follow from it. With the sticks
 * they make the 30 mm the shops give. */

/* ---- Front ------------------------------------------------------------ */
#define RX6H_BODY_W    163.6f
#define RX6H_BODY_H     84.0f
/* Between the grips the bottom edge is higher */
#define RX6H_LOW_Z     -33.9f
#define RX6H_GLASS_W    79.0f
#define RX6H_GLASS_H    61.3f
#define RX6H_GLASS_Z     4.3f
#define RX6H_GLASS_R     3.2f
#define RX6H_SCREEN_W   71.1f
#define RX6H_SCREEN_H   53.3f
#define RX6H_SCREEN_Z    4.6f
#define RX6H_LSTICK_X  -58.7f
#define RX6H_LSTICK_Z   17.1f
#define RX6H_RSTICK_X   55.3f
#define RX6H_RSTICK_Z  -12.0f
#define RX6H_STICK_WELL 10.3f
#define RX6H_STICK_CAP   7.5f
/* The d-pad: a disc in a wider well with a pale floor, and a cross standing
 * on the disc */
#define RX6H_DPAD_X    -56.2f
#define RX6H_DPAD_Z    -10.9f
#define RX6H_DPAD_R     11.4f
#define RX6H_DPAD_WELL  13.0f
#define RX6H_DPAD_ARM    4.1f
/* X top, A right, B bottom, Y left, each this far from their middle */
#define RX6H_FACE_X     58.6f
#define RX6H_FACE_Z     17.1f
#define RX6H_FACE_D      8.3f
#define RX6H_FACE_R      3.6f
#define RX6H_FACE_WELL   4.3f
/* SELECT and START, upright pills, and their words over them */
#define RX6H_SELSTART_X 46.7f
#define RX6H_SELSTART_Z 32.0f
#define RX6H_SELSTART_W  4.4f
#define RX6H_SELSTART_H  7.3f
#define RX6H_WORD_Z     36.9f
/* The top edge's keys, seen from the front */
#define RX6H_VOLUP_X   -32.4f
#define RX6H_VOLDN_X   -21.7f
#define RX6H_POWER_X    31.8f
#define RX6H_TOPKEY_W    7.7f
/* The bottom edge, seen from the front */
#define RX6H_RESET_X   -36.2f
#define RX6H_TF_X      -18.5f
#define RX6H_DC_X       -0.4f
#define RX6H_JACK_X     17.0f
#define RX6H_OTG_X      29.6f
/* L1 and R1 round the corners, from here to there */
#define RX6H_L1_X0      50.4f
#define RX6H_L1_Z1      35.4f
#define RX6H_L2_X0      55.5f
#define RX6H_L2_Z1      34.0f

/* ---- Back ------------------------------------------------------------- */
/* The back's slits and the label's field, read off two photos of a real back
 * set straight by the four screws of the flat part. The speakers: four slits
 * and a short one at either end, their middles, their step and their lean */
#define RX6H_GRILLE_X   20.1f
#define RX6H_GRILLE_Z   30.2f
#define RX6H_GRILLE_H   10.3f
#define RX6H_GRILLE_DX   3.0f
#define RX6H_GRILLE_LEAN 5.8f
/* Beside each grip ten slanted grooves: four outside, two long, four inside.
 * The top one's upper edge at the inner end, the step down, the slant */
#define RX6H_VENT_IN    41.1f
#define RX6H_VENT_MID1  46.7f
#define RX6H_VENT_MID2  48.0f
#define RX6H_VENT_OUT   53.6f
#define RX6H_VENT_Z     24.5f
#define RX6H_VENT_DZ     4.1f
#define RX6H_VENT_T      1.6f
#define RX6H_VENT_SLANT  0.57f
/* The label's field, one corner cut */
#define RX6H_LABEL_W    49.6f
#define RX6H_LABEL_H    24.9f
#define RX6H_LABEL_X    -0.6f
#define RX6H_LABEL_Z     3.7f

/* ---- Depth ------------------------------------------------------------ */
/* The body's back between the grips and at them, where the edges' slope
 * ends in the middle and at the grips, the seam, the ports' middles, and
 * how far the sticks and the d-pad's cross stand out */
#define RX6H_MID_D      20.0f
#define RX6H_GRIP_D     25.5f
#define RX6H_SLOPE_MID   4.0f
#define RX6H_SLOPE_GRIP  8.0f
#define RX6H_SEAM_D     12.5f
#define RX6H_PORT_D      6.9f
#define RX6H_STICK_OUT   4.8f
#define RX6H_DPAD_OUT    3.0f

#endif
