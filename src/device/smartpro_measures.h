/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SMARTPRO_MEASURES_H
#define ZYPEROS_SMARTPRO_MEASURES_H

/* The TrimUI Smart Pro's measures, in millimetres from the body's middle (x
 * right, z up): the one place its drawing (smartpro_model.c), the Smart Pro
 * S's (smartpros_model.c: TrimUI keeps the body and its layout) and their
 * art (src/tourdevice.c, LAND_SMARTPRO) read them from.
 *
 * The outline is the published one, 188 x 80 x 17 (the Smart Pro S's,
 * 187.4 x 79.8 x 17.2, is the same within the drawing's precision). The key
 * places are measured on the line drawing in TrimUI's user manual, at 7.8 of
 * its pixels a millimetre; the shoulders' heights on TrimUI's six-view
 * product image of the white Smart Pro, at 5.54 of its pixels a millimetre.
 * TrimUI's own key test picture in its firmware (the Smart Pro's 1.1.1 and
 * the Smart Pro S's 1.0.1, the same drawing but HOME), at 4.24 of its pixels
 * a millimetre, puts every key within 0.6 of these. */

#define SMARTPRO_BODY_W     188.0f
#define SMARTPRO_BODY_H      80.0f

/* ---- the front -------------------------------------------------------- */
/* The d-pad: its half span; the arms 7.0 wide */
#define SMARTPRO_DPAD_X     -76.7f
#define SMARTPRO_DPAD_Z      13.65f
#define SMARTPRO_DPAD_R       9.6f
/* A B X Y: the diamond about (75.8, 13.6), each key 7.4 from it, 7.5
 * across, A on the right */
#define SMARTPRO_A_X         83.2f
#define SMARTPRO_Y_X         68.4f
#define SMARTPRO_AY_Z        13.6f
#define SMARTPRO_BX_X        75.8f
#define SMARTPRO_B_Z          6.2f
#define SMARTPRO_X_Z         21.0f
#define SMARTPRO_ABXY_R       3.75f
/* The round keys under the sticks, 6.6 across: MENU at the left, SELECT and
 * START at the right */
#define SMARTPRO_MENU_X     -67.6f
#define SMARTPRO_MENU_Z     -28.1f
#define SMARTPRO_SELECT_X    66.9f
#define SMARTPRO_START_X     76.5f
#define SMARTPRO_SELSTART_Z -28.2f
#define SMARTPRO_ROUND_R      3.3f
/* The sticks' middles and their caps: the art's sticks on the Smart Pro,
 * no keys of the launcher's; the Smart Pro S's L3 and R3, pressed */
#define SMARTPRO_STICK_LX   -73.0f
#define SMARTPRO_STICK_RX    72.9f
#define SMARTPRO_STICK_Z    -12.2f
#define SMARTPRO_STICK_CAP    4.8f

/* ---- the top edge (z 40), up to the keys' tops ------------------------ */
/* L and R toward the front, L2 and R2 behind them, their half widths. L2
 * and R2 stand no higher than L and R, 1 proud: so the six-view shows them
 * (they reach back past the back instead, src/tourdevice.c's SP_REAR_Y1) */
#define SMARTPRO_L1_X        76.3f
#define SMARTPRO_L1_R        13.6f
#define SMARTPRO_L2_X        74.7f
#define SMARTPRO_L2_R        11.2f
#define SMARTPRO_SHOULDER_Z  41.0f
/* POWER and the volume keys, minus left of plus, 0.8 proud */
#define SMARTPRO_POWER_X    -35.4f
#define SMARTPRO_POWER_R      5.0f
#define SMARTPRO_VOLDN_X     25.2f
#define SMARTPRO_VOLUP_X     36.5f
#define SMARTPRO_VOL_R        5.6f
#define SMARTPRO_PILL_Z      40.8f

#endif
