/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Smart Pro's 3D drawing as data (src/device/td_model.h), in the
 * millimetres of its published outline (188 x 80 x 17) and the key places
 * measured on the line drawing in TrimUI's user manual (smartpro_measures.h
 * holds them, with where each comes from): the d-pad, A B X Y, MENU, SELECT
 * and START on the front; and on the top edge L and R toward the front, L2
 * and R2 behind them, POWER and the volume keys, minus left of plus. The two
 * sticks are drawn, but are no keys of the launcher's (the left one is the
 * d-pad's, src/stickpad.h). Drawn by src/tourdevice.c's Smart Pro art. No
 * SDL. */
#include "td_model.h"
#include "smartpro_measures.h"

#include <stddef.h>

static const td_part smartpro_parts[] = {
	{ TD_DPAD,   TD_FACE_FRONT, SMARTPRO_DPAD_X,   SMARTPRO_DPAD_Z,     SMARTPRO_DPAD_R },
	{ TD_A,      TD_FACE_FRONT, SMARTPRO_A_X,      SMARTPRO_AY_Z,       SMARTPRO_ABXY_R },
	{ TD_B,      TD_FACE_FRONT, SMARTPRO_BX_X,     SMARTPRO_B_Z,        SMARTPRO_ABXY_R },
	{ TD_X,      TD_FACE_FRONT, SMARTPRO_BX_X,     SMARTPRO_X_Z,        SMARTPRO_ABXY_R },
	{ TD_Y,      TD_FACE_FRONT, SMARTPRO_Y_X,      SMARTPRO_AY_Z,       SMARTPRO_ABXY_R },
	{ TD_MENU,   TD_FACE_FRONT, SMARTPRO_MENU_X,   SMARTPRO_MENU_Z,     SMARTPRO_ROUND_R },
	{ TD_SELECT, TD_FACE_FRONT, SMARTPRO_SELECT_X, SMARTPRO_SELSTART_Z, SMARTPRO_ROUND_R },
	{ TD_START,  TD_FACE_FRONT, SMARTPRO_START_X,  SMARTPRO_SELSTART_Z, SMARTPRO_ROUND_R },
	/* On the top edge (z 40), up to their tops: their half widths */
	{ TD_L1,     TD_FACE_TOP,   -SMARTPRO_L1_X,    SMARTPRO_SHOULDER_Z, SMARTPRO_L1_R },
	{ TD_R1,     TD_FACE_TOP,   SMARTPRO_L1_X,     SMARTPRO_SHOULDER_Z, SMARTPRO_L1_R },
	{ TD_L2,     TD_FACE_TOP,   -SMARTPRO_L2_X,    SMARTPRO_SHOULDER_Z, SMARTPRO_L2_R },
	{ TD_R2,     TD_FACE_TOP,   SMARTPRO_L2_X,     SMARTPRO_SHOULDER_Z, SMARTPRO_L2_R },
	{ TD_POWER,  TD_FACE_TOP,   SMARTPRO_POWER_X,  SMARTPRO_PILL_Z,     SMARTPRO_POWER_R },
	{ TD_VOLDN,  TD_FACE_TOP,   SMARTPRO_VOLDN_X,  SMARTPRO_PILL_Z,     SMARTPRO_VOL_R },
	{ TD_VOLUP,  TD_FACE_TOP,   SMARTPRO_VOLUP_X,  SMARTPRO_PILL_Z,     SMARTPRO_VOL_R },
};

const td_model td_model_smartpro = {
	.name = "TrimUI Smart Pro",
	.art = TD_ART_SMARTPRO,
	.body_w = SMARTPRO_BODY_W,
	.body_h = SMARTPRO_BODY_H,
	/* Every key is far out at one side or the other: none in the middle */
	.lean_centre = 20.0f,
	.parts = smartpro_parts,
	.n_parts = (int)(sizeof smartpro_parts / sizeof smartpro_parts[0]),
	/* Wide and low: in the tutorial's column, which a 16:9 canvas widens
	 * (src/tourdraw.c), turned a little so its depth shows */
	.front = { 8.0f, 2.85f, 0.0f },
	/* No keys on its sides: a side's view is its front, but for how far it
	 * may turn (facing_of reads the right's) */
	.right = { 52.0f, 2.85f, 0.0f },
	.left = { -52.0f, 2.85f, 0.0f },
	.both = { 8.0f, 2.85f, 0.0f },
	/* Tilted back, so the top edge and its keys show */
	.top = { 0.0f, 2.85f, TD_PITCH_DEG },
	/* No back ledge: the front */
	.back = { 8.0f, 2.85f, 0.0f },
	/* The Controls tab's front pose, as wide as its column (280) */
	.tab = { 8.0f, 1.3f, 0.0f },
	/* Every vertex of every pose and turn, a halo's faint edge too, as
	 * --handheld-box measures it under --device smartpro (td_box_holds),
	 * with two units to spare: the tutorial's reaches x 3.1 to 564.6 and y
	 * 7.0 to 273.9 of its box (from the column's corner, the 4:3 canvas's
	 * 0 at x; src/tourdevice.c adds a wider canvas's half difference), the
	 * Controls tab's x 2.8 to 283.2 and y 7.2 to 183.5 of its. L2's and
	 * R2's triggers past the back reach out in the turns */
	.keep_tour = { -151, 109, 578, 277 },
	.keep_tab = { 145, 101, 290, 191 },
	.flat = NULL,
};
