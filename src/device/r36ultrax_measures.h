/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36ULTRAX_MEASURES_H
#define ZYPEROS_R36ULTRAX_MEASURES_H

/* The R36 Ultra X's measures, in millimetres from the body's middle (x
 * right, z up; a depth from the front, back positive): the one place its
 * drawing (r36ultrax_model.c), its art (src/tourdevice.c, SLAB_R36ULTRAX)
 * and its 3D model (tools/build-r36ultrax-model.py) take them from. No unit
 * has been measured with calipers yet: every number is an ESTIMATE from six
 * photos of a clear green one, front, back, both sides, top and bottom, and
 * a volunteer with calipers replaces one and says so beside it.
 *
 * The scale is the lit screen's, 4.5 in at 4:3, 91.4 x 68.6: a photo of the
 * same unit switched on gives the keys' places from the screen's corners,
 * the keys give the bare front's camera, and the outline and the grooves
 * round the case give the sides' and the back's. The front lands within 1.4
 * pixels of its photo and each side within 1.5, and the two sides, which are
 * photos of their own, agree on every depth to a millimetre and a half. The
 * bottom's scale is its USB-C ports', 8.94 across. The owner's own "10 x 15
 * cm" is these, rounded. */

/* ---- The body ------------------------------------------------------------ */
#define R36ULTRAX_BODY_W      101.0f
#define R36ULTRAX_BODY_H      145.7f
/* Behind the screen it is 15.6 deep. Behind the keys two grips stand out of
 * the back: 28.8 deep at their tops, 25.0 at the waist, 30.9 at their
 * fullest. DEPTH is their mean, the drawing's one grip */
#define R36ULTRAX_THIN         15.6f
#define R36ULTRAX_DEPTH        28.0f
#define R36ULTRAX_LEDGE_Z      -3.0f
/* Its corners: near square at the top, round at the bottom */
#define R36ULTRAX_CORNER_TOP    3.0f
#define R36ULTRAX_CORNER_BOT   11.0f
/* The seam round its sides, from the front */
#define R36ULTRAX_PARTING      13.0f

/* ---- Front --------------------------------------------------------------- */
/* The glass, 95.6 x 73.8, the lit screen in its middle */
#define R36ULTRAX_GLASS_W      95.6f
#define R36ULTRAX_GLASS_H      73.8f
#define R36ULTRAX_GLASS_Z      33.9f
#define R36ULTRAX_SCREEN_W     91.4f
#define R36ULTRAX_SCREEN_H     68.6f
/* It stands a little out of the face */
#define R36ULTRAX_GLASS_OUT     0.6f
/* The groove between the screen's part and the keys', round the sides too,
 * and the two under it on the sides alone */
#define R36ULTRAX_SEAM_Z       -8.3f
#define R36ULTRAX_GROOVE2_Z   -18.4f
#define R36ULTRAX_GROOVE3_Z   -57.3f
/* The d-pad and A B X Y's middle, level, 31.8 out; the d-pad 23.2 across,
 * its arms 7.9 wide; A B X Y 8.4 from their middle, their caps 7.5 across */
#define R36ULTRAX_KEYS_X       31.8f
#define R36ULTRAX_KEYS_Z      -24.9f
#define R36ULTRAX_DPAD_R       11.6f
#define R36ULTRAX_DPAD_ARM      3.95f
#define R36ULTRAX_FACE_D        8.4f
#define R36ULTRAX_FACE_R        3.75f
/* SELECT and START, and FN under and between them: pills 8.8 x 4.3 */
#define R36ULTRAX_SELSTART_X   11.4f
#define R36ULTRAX_SELSTART_Z  -15.9f
#define R36ULTRAX_FN_Z        -25.1f
#define R36ULTRAX_PILL_R        4.4f
#define R36ULTRAX_PILL_H        4.3f
/* The hole under FN, in a football 12.8 across moulded in the face */
#define R36ULTRAX_MIC_Z       -39.0f
#define R36ULTRAX_BALL_R        6.4f
/* The sticks: bowls 26.6 across, a white ring 19.8 across in each, caps
 * 15.6 across that stand 5.3 out of the face */
#define R36ULTRAX_STICK_X      27.1f
#define R36ULTRAX_STICK_Z     -52.6f
#define R36ULTRAX_STICK_WELL   13.3f
#define R36ULTRAX_STICK_RING    9.9f
#define R36ULTRAX_STICK_CAP     7.8f
#define R36ULTRAX_STICK_OUT     5.3f
/* How far the keys stand out of the face */
#define R36ULTRAX_FACE_OUT      2.9f
#define R36ULTRAX_DPAD_OUT      3.2f
#define R36ULTRAX_PILL_OUT      1.2f

/* ---- Sides ---------------------------------------------------------------- */
/* Left, as the front faces you: the volume, a ridged black dial with a nub
 * in its middle, in a slot 11.2 long and 2.2 wide, + over it and - under it */
#define R36ULTRAX_VOL_Z        33.3f
#define R36ULTRAX_VOL_R         2.8f
#define R36ULTRAX_VOL_W         2.2f
#define R36ULTRAX_VOL_IN        9.3f
/* Right: POWER, a pill 8.2 x 3.9, the round reset key under it, and the
 * card's slot, the only one, 12.3 long, 5.7 behind the front */
#define R36ULTRAX_POWER_Z      40.1f
#define R36ULTRAX_POWER_R       4.1f
#define R36ULTRAX_POWER_W       3.9f
#define R36ULTRAX_RESET_Z      28.0f
#define R36ULTRAX_RESET_R       1.75f
#define R36ULTRAX_SIDE_IN       8.1f
#define R36ULTRAX_TF_Z          4.4f
#define R36ULTRAX_TF_L         12.3f
#define R36ULTRAX_TF_IN         5.7f

/* ---- Bottom edge (as the front faces you: DC, the jack, OTG) --------------- */
#define R36ULTRAX_USB_X        11.3f
#define R36ULTRAX_USB_IN        5.7f
#define R36ULTRAX_JACK_IN       6.2f

/* ---- Back ------------------------------------------------------------------ */
/* L1, L2, R2 and R1 in one row where the grips begin, their tops 18.0 up: L1
 * and R1 15.9 wide outside, L2 and R2 14.7. Their lips are 28.0 behind the
 * front */
#define R36ULTRAX_SHOULDER_Z   18.0f
#define R36ULTRAX_L1_X         38.1f
#define R36ULTRAX_L1_R          7.95f
#define R36ULTRAX_L2_X         20.0f
#define R36ULTRAX_L2_R          7.35f
/* The two speakers, 23.0 x 14.6, and the label between the screws */
#define R36ULTRAX_SPEAKER_X    26.9f
#define R36ULTRAX_SPEAKER_Z    58.5f
#define R36ULTRAX_PANEL_W      50.8f
#define R36ULTRAX_PANEL_H      25.4f
#define R36ULTRAX_PANEL_Z      34.6f

/* ---- GUESSED: the R36S's (r36s_model.c, SLAB_R36S) ------------------------ */
/* What the drawing alone needs of its shoulders */
#define R36ULTRAX_KEY_OUT       3.0f
#define R36ULTRAX_KEY_LOW       5.4f

#endif
