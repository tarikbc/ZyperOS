/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36ULTRA_MEASURES_H
#define ZYPEROS_R36ULTRA_MEASURES_H

/* The R36 Ultra's measures, in millimetres from the body's middle (x right,
 * z up; a depth from its face, back positive): the one place its 3D model
 * (tools/build-r36ultra-model.py) reads them from. Each block says where it
 * comes from; a volunteer with calipers replaces a number and says so beside
 * it. No R36 Ultra was measured with a tape or calipers yet.
 *
 * Front: the maker's straight view, 5.88 px a mm by the 145 mm the shops give
 * its height. A photo of one, laid flat by its lit square screen, gives the
 * same body within 1 mm. (The shops' 85 mm of width includes the side keys.)
 * Depth: the maker's turned view. The speaker's 34 holes and the glass's
 * corners give its camera (within 1 and 2 px), the side's outline the depths,
 * within half a millimetre.
 * Back: a straight photo of a white one, by its four screws, whose places
 * come from a second photo with the camera solved from the side's parts. */

/* ---- Front ------------------------------------------------------------ */
#define R36ULTRA_BODY_W     81.3f
#define R36ULTRA_BODY_H    145.0f
/* The body's corners */
#define R36ULTRA_CORNER_TOP  3.0f
#define R36ULTRA_CORNER_BOT  9.5f
#define R36ULTRA_GLASS_W    77.9f
#define R36ULTRA_GLASS_H    78.6f
#define R36ULTRA_GLASS_Z    31.8f
#define R36ULTRA_GLASS_R     1.6f
/* The lit screen, 4.0 in and square */
#define R36ULTRA_SCREEN_W   71.85f
#define R36ULTRA_SCREEN_H   71.85f
#define R36ULTRA_SCREEN_Z   31.3f
/* The d-pad: its span and its arms' width */
#define R36ULTRA_DPAD_X    -25.7f
#define R36ULTRA_DPAD_Z    -26.6f
#define R36ULTRA_DPAD_SPAN  22.2f
#define R36ULTRA_DPAD_ARM    6.7f
/* X top, A right, B bottom, Y left, each this far from their middle */
#define R36ULTRA_FACE_X     26.0f
#define R36ULTRA_FACE_Z    -26.7f
#define R36ULTRA_FACE_D      8.1f
#define R36ULTRA_FACE_R      3.55f
/* The groove moulded round each key */
#define R36ULTRA_FACE_RING   5.3f
/* SELECT, START and FN, pills, their words under them */
#define R36ULTRA_SELSTART_X  7.35f
#define R36ULTRA_SELSTART_Z -17.1f
#define R36ULTRA_FN_Z      -27.0f
#define R36ULTRA_PILL_W      8.4f
#define R36ULTRA_PILL_H      3.1f
#define R36ULTRA_SEL_WORD_Z -20.5f
#define R36ULTRA_FN_WORD_Z  -30.3f
#define R36ULTRA_MIC_Z     -44.1f
/* The sticks: the well, the ring of light in it, the cap, its dished top,
 * and the groove round the well */
#define R36ULTRA_STICK_X    26.3f
#define R36ULTRA_STICK_Z   -53.1f
#define R36ULTRA_STICK_WELL 11.3f
#define R36ULTRA_LIGHT_R     9.3f
#define R36ULTRA_STICK_CAP   7.5f
#define R36ULTRA_STICK_DISH  5.7f
#define R36ULTRA_STICK_RING 13.1f
/* The speaker: rows of 5, 7, 9, 7 and 5 holes, each row in a slot */
#define R36ULTRA_HOLES_Z   -59.7f
#define R36ULTRA_HOLES_DX    1.6f
#define R36ULTRA_HOLES_DZ    2.02f

/* ---- Depth ------------------------------------------------------------ */
/* Behind the screen, below the shoulders, and the shoulders' crest at the
 * side's edge */
#define R36ULTRA_THIN_D     18.4f
#define R36ULTRA_LOW_D      19.7f
#define R36ULTRA_CREST_D    25.5f
#define R36ULTRA_CREST_Z    -6.6f
/* DC, headphones, OTG in the bottom edge */
#define R36ULTRA_PORT_D      7.5f
#define R36ULTRA_USB_X      10.9f
/* The side keys and the card's slit */
#define R36ULTRA_SIDE_D     11.0f
#define R36ULTRA_POWER_Z    35.2f
#define R36ULTRA_POWER_L     8.2f
#define R36ULTRA_RESET_Z    24.0f
#define R36ULTRA_RESET_L     3.8f
#define R36ULTRA_VOL_Z      29.7f
#define R36ULTRA_VOL_L      14.9f
#define R36ULTRA_TF_Z        1.2f
#define R36ULTRA_TF_L       11.3f

/* ---- Back ------------------------------------------------------------- */
#define R36ULTRA_SCREW_X    35.4f
#define R36ULTRA_SCREW_Z1   68.2f
#define R36ULTRA_SCREW_Z2   16.6f
/* The second speaker's slots: two and a dot, one and two dots, two and a dot */
#define R36ULTRA_SLOTS_Z    60.4f
#define R36ULTRA_SLOTS_DZ    3.05f
#define R36ULTRA_SLOT_W      7.1f
#define R36ULTRA_SLOT_X      6.5f
#define R36ULTRA_LABEL_W    49.8f
#define R36ULTRA_LABEL_H    25.2f
#define R36ULTRA_LABEL_Z    36.0f
/* The shoulders, L1 and R1 outside, L2 and R2 inside */
#define R36ULTRA_L1_X       30.8f
#define R36ULTRA_L1_W       15.0f
#define R36ULTRA_L2_X       13.4f
#define R36ULTRA_L2_W       13.8f
#define R36ULTRA_TRIG_TOP   13.8f
#define R36ULTRA_TRIG_FOOT  -4.2f
/* The battery's door, and the rows of raised bricks over it */
#define R36ULTRA_DOOR_X     35.6f
#define R36ULTRA_DOOR_TOP  -20.4f
#define R36ULTRA_BRICK_Z   -40.9f
#define R36ULTRA_BRICK_DZ    3.8f
#define R36ULTRA_BRICK_DX    9.97f
#define R36ULTRA_BRICK_W     8.5f
#define R36ULTRA_BRICK_H     2.5f

/* ---- GUESSED ---------------------------------------------------------- */
/* Not measured: how far the keys, the sticks and the shoulders stand out,
 * the side keys' width across the side, and where the shell's halves meet */
#define R36ULTRA_KEY_OUT     2.2f
#define R36ULTRA_STICK_OUT   5.0f
#define R36ULTRA_TRIG_D     28.0f
#define R36ULTRA_SIDE_W      3.6f
#define R36ULTRA_SEAM_D     16.4f

#endif
