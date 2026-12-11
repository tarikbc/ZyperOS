/* SPDX-License-Identifier: GPL-3.0-only */
/* The R36S Plus's 3D drawing as data (src/device/td_model.h), in
 * millimetres: its measures are r36splus_measures.h's, each with where it
 * comes from, and the few that no picture showed in its GUESSED block.
 *
 * The R36S's layout, longer: the glass from the top edge down, the d-pad
 * on the left and A B X Y on the right under it (A right, B bottom, X top,
 * Y left), the speaker's grille between them, FN, then SELECT and START,
 * and the two sticks at the bottom, which are no keys of the launcher's
 * (art only). The left side: POWER, a pill, and the reset hole under it
 * (art only); the right side: the volume rocker, VOL+ towards the top. The
 * body is a thin part and, below the middle, a grip behind it, as the
 * R36S's is: the four tall shoulders stand on that step (the back ledge),
 * L1 and R1 outside. A side key's x is its depth across the face, 7.3 mm
 * behind the front, about the thin part's middle (the side photos). Drawn
 * by src/tourdevice.c's slab art (SLAB_R36SPLUS). No SDL. */
#include "td_model.h"
#include "r36splus_measures.h"

/* The front at half the grip's depth before the middle; a side key
 * R36SP_SIDE_IN behind it */
#define SIDE_X  (-R36SP_DEPTH / 2.0f + R36SP_SIDE_IN)

static const td_part r36splus_parts[] = {
	/* The R36S's keys (the same caps in photo A): the d-pad's half span
	 * 10.75, A B X Y and FN, SELECT and START 7.2 across; the sticks' caps
	 * the GUESSED block's */
	{ TD_DPAD,   TD_FACE_FRONT, R36SP_DPAD_X, R36SP_DPAD_Z, 10.75f },
	{ TD_A,      TD_FACE_FRONT, R36SP_A_X, R36SP_A_Z, 3.6f },
	{ TD_B,      TD_FACE_FRONT, R36SP_B_X, R36SP_B_Z, 3.6f },
	{ TD_X,      TD_FACE_FRONT, R36SP_X_X, R36SP_X_Z, 3.6f },
	{ TD_Y,      TD_FACE_FRONT, R36SP_Y_X, R36SP_Y_Z, 3.6f },
	{ TD_MENU,   TD_FACE_FRONT, 0.0f, R36SP_FN_Z, 3.6f },
	{ TD_SELECT, TD_FACE_FRONT, -R36SP_SELSTART_X, R36SP_SELSTART_Z, 3.6f },
	{ TD_START,  TD_FACE_FRONT, R36SP_SELSTART_X, R36SP_SELSTART_Z, 3.6f },
	/* Pressed as L3 and R3 (and the left one moving as the d-pad) */
	{ TD_L3,     TD_FACE_FRONT, -R36SP_STICK_X, R36SP_STICK_Z, R36SP_STICK_CAP },
	{ TD_R3,     TD_FACE_FRONT, R36SP_STICK_X, R36SP_STICK_Z, R36SP_STICK_CAP },
	/* POWER on the left side; the volume rocker on the right, its two
	 * halves meeting at its middle */
	{ TD_POWER,  TD_FACE_LEFT,  SIDE_X, R36SP_POWER_Z, R36SP_POWER_R },
	{ TD_VOLUP,  TD_FACE_RIGHT, SIDE_X, R36SP_VOL_Z + R36SP_VOL_R, R36SP_VOL_R },
	{ TD_VOLDN,  TD_FACE_RIGHT, SIDE_X, R36SP_VOL_Z - R36SP_VOL_R, R36SP_VOL_R },
	/* Tall paddles on the back ledge, standing up to their tops: their
	 * half widths, L1 and R1 near the body's edges */
	{ TD_L1,     TD_FACE_LEDGE, -R36SP_L1_X, R36SP_SHOULDER_Z, R36SP_L1_R },
	{ TD_L2,     TD_FACE_LEDGE, -R36SP_L2_X, R36SP_SHOULDER_Z, R36SP_L2_R },
	{ TD_R2,     TD_FACE_LEDGE, R36SP_L2_X, R36SP_SHOULDER_Z, R36SP_L2_R },
	{ TD_R1,     TD_FACE_LEDGE, R36SP_L1_X, R36SP_SHOULDER_Z, R36SP_L1_R },
};

/* Drawn flat (td_model.h): desk mode's window and the Simulator's, in the
 * R36S's colors (a light body, black keys) and with its marks: A B X Y's
 * letters on their caps, FN printed over its key, SELECT and START under
 * theirs, the two sticks, no side lights */
static const td_flat_key r36splus_flat_keys[] = {
	{ .key = TD_X, .label = "X", .hint = TD_HINT_ABOVE },
	{ .key = TD_Y, .label = "Y", .hint = TD_HINT_LEFT },
	{ .key = TD_A, .label = "A", .hint = TD_HINT_RIGHT },
	{ .key = TD_B, .label = "B", .hint = TD_HINT_BELOW },
	{ .key = TD_MENU, .hint = TD_HINT_RIGHT },
	{ .key = TD_SELECT, .under = "SELECT", .hint = TD_HINT_LEFT },
	{ .key = TD_START, .under = "START", .hint = TD_HINT_RIGHT },
	{ .key = TD_L1, .label = "L1", .hint = TD_HINT_ON },
	{ .key = TD_L2, .label = "L2", .hint = TD_HINT_ON },
	{ .key = TD_R2, .label = "R2", .hint = TD_HINT_ON },
	{ .key = TD_R1, .label = "R1", .hint = TD_HINT_ON },
	{ .key = TD_VOLUP, .label = "+", .hint = TD_HINT_LEFT },
	{ .key = TD_VOLDN, .label = "-", .hint = TD_HINT_LEFT },
	{ .key = TD_POWER, .hint = TD_HINT_RIGHT },
};
/* FN's word 5.6 over its key, as the R36S's; POWER's and VOL's beside the
 * body, turned */
static const td_flat_label r36splus_flat_labels[] = {
	{ "FN", 0.0f, R36SP_FN_Z + 5.6f, false },
	{ "POWER", -(R36SP_BODY_W / 2.0f + 3.6f), R36SP_POWER_Z, true },
	{ "VOL", R36SP_BODY_W / 2.0f + 3.6f, R36SP_VOL_Z, true },
};
static const td_flat_stick r36splus_flat_sticks[] = {
	{ -R36SP_STICK_X, R36SP_STICK_Z, R36SP_STICK_WELL, R36SP_STICK_CAP },
	{ R36SP_STICK_X, R36SP_STICK_Z, R36SP_STICK_WELL, R36SP_STICK_CAP },
};
static const td_flat r36splus_flat = {
	.corner = 4.5f,
	.margin_x = 6.0f, .margin_top = 4.0f, .margin_bottom = 2.5f,
	.glass = { 0, R36SP_GLASS_Z, R36SP_GLASS_W, R36SP_GLASS_H }, .glass_r = 2.0f,
	.screen = { 0, R36SP_GLASS_Z, R36SP_SCREEN, R36SP_SCREEN },
	.dpad_arm = 3.75f,
	.side_out = 0.8f, .side_w = R36SP_SIDE_W, .shoulder_rise = 0.65f, .shoulder_h = 3.6f,
	.body_hi = 0xF4F4F1, .body = 0xE5E5E1, .body_lo = 0xD0D0CB, .recess_c = 0xC6C6C1,
	.cap = 0x2A2B2E, .cap_down = 0x141517, .marking = 0x6A6D72, .glass_c = 0x0A0B0D, .light_off = 0xC6C6C1,
	.keys = r36splus_flat_keys, .n_keys = (int)(sizeof r36splus_flat_keys / sizeof r36splus_flat_keys[0]),
	.labels = r36splus_flat_labels, .n_labels = (int)(sizeof r36splus_flat_labels / sizeof r36splus_flat_labels[0]),
	.sticks = r36splus_flat_sticks, .n_sticks = (int)(sizeof r36splus_flat_sticks / sizeof r36splus_flat_sticks[0]),
};

const td_model td_model_r36splus = {
	.name = "R36S Plus",
	.art = TD_ART_R36SPLUS,
	.body_w = R36SP_BODY_W,
	.body_h = R36SP_BODY_H,
	/* FN, SELECT and START are the middle; Y, at 18.3, is the right's */
	.lean_centre = 11.0f,
	.parts = r36splus_parts,
	.n_parts = (int)(sizeof r36splus_parts / sizeof r36splus_parts[0]),
	/* The R36S's views, smaller for its 137 mm against the R36S's 119, so
	 * it is as tall in the tutorial's column as the Pixel 2 */
	.front = { 10.0f, 2.1f, 0.0f },
	.right = { 52.0f, 2.3f, 0.0f },
	.left = { -52.0f, 2.3f, 0.0f },
	.both = { 10.0f, 2.1f, 0.0f },
	.top = { 10.0f, 2.1f, 0.0f },
	.back = { 160.0f, 1.95f, 20.0f },
	.tab = { 10.0f, 1.85f, 0.0f },
	/* Every vertex of every pose and turn, a halo's faint edge too, as
	 * --handheld-box measures it under --device r36splus (src/tourdevice.c,
	 * td_box_holds), in the perspective every 3D handheld is drawn in, with
	 * two units or more to spare: the tutorial's reaches x 9.4 to 238.2 and
	 * y 2.5 to 345.3 of its box, the Controls tab's x 8.7 to 213.8 and y 9.8
	 * to 296.6 */
	.keep_tour = { 10, 88, 256, 348 },
	.keep_tab = { 111, 148, 224, 299 },
	.flat = &r36splus_flat,
};
