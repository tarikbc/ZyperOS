/* SPDX-License-Identifier: GPL-3.0-only */
/* The BatleXP G350's 3D drawing as data (src/device/td_model.h), in
 * millimetres. Its published outline is 81 x 128 x 22 mm (maker's spec sheet);
 * key places and depths are measured on orthographic six-view product images
 * (4.0 px/mm front, 1.61 px/mm sides and back; docs/devices/g350.md).
 *
 * The front: the glass over the 3.5 in 4:3 screen in a recessed bezel frame
 * from near the top edge, the d-pad on the left and A B X Y on the right
 * under it, the small round M button centred between them level with X,
 * angled SELECT and START pills below the middle with their words printed
 * under them, the two analog sticks in concave dish wells below, and six
 * diagonal speaker slots inside the curved Game Boy-style bottom-right corner.
 * The left side: the volume rocker (VOL+ top); the right side: POWER near the
 * top and the round reset button under it. The body is a thin upper part
 * (14.5 mm deep) and a thicker grip (22.0 mm deep) below the middle, carrying
 * the four shoulder paddles on the back ledge (L1 and R1 outside, L2 and R2
 * inside). A side key's x is its depth across the thin part's middle
 * (-11.0 + 14.5 / 2 = -3.75). Drawn by src/tourdevice.c's G350 slab art.
 * No SDL. */
#include "td_model.h"

static const td_part g350_parts[] = {
	/* D-pad on the left under the glass: 22.8 across, arms 7.5 wide */
	{ TD_DPAD,   TD_FACE_FRONT, -22.7f, -16.9f,  11.4f },
	/* A B X Y diamond about (23.0, -17.0), each key 8.2 from centre, 8.0 across */
	{ TD_A,      TD_FACE_FRONT,  31.2f, -17.0f,  4.0f },
	{ TD_B,      TD_FACE_FRONT,  23.0f, -25.2f,  4.0f },
	{ TD_X,      TD_FACE_FRONT,  23.0f,  -8.8f,  4.0f },
	{ TD_Y,      TD_FACE_FRONT,  14.8f, -17.0f,  4.0f },
	/* Round M (MENU) button level with X (5.5 across); angled SELECT and START
	 * pills (8.2 x 3.6, 30 deg) between the face controls and the sticks */
	{ TD_MENU,   TD_FACE_FRONT,   0.0f,  -8.8f,  2.75f },
	{ TD_SELECT, TD_FACE_FRONT,  -6.8f, -29.9f,  4.1f },
	{ TD_START,  TD_FACE_FRONT,   6.8f, -29.9f,  4.1f },
	/* The sticks' caps, 15.4 across in 23.0 mm dish wells, pressed as L3 and R3 */
	{ TD_L3,     TD_FACE_FRONT, -21.6f, -44.8f,  7.7f },
	{ TD_R3,     TD_FACE_FRONT,  21.6f, -44.8f,  7.7f },
	/* Volume rocker on the left (17.2 long, meeting at z 45.7), POWER pill on
	 * the right (7.5 long at z 51.3), across the 14.5 mm thin part's middle */
	{ TD_VOLUP,  TD_FACE_LEFT,   -3.75f, 50.0f,  4.3f },
	{ TD_VOLDN,  TD_FACE_LEFT,   -3.75f, 41.4f,  4.3f },
	{ TD_POWER,  TD_FACE_RIGHT,  -3.75f, 51.3f,  3.75f },
	/* Four shoulder paddles on the back ledge, standing up to z 28.3: L1/R1
	 * 14.0 wide outside, L2/R2 12.0 wide inside */
	{ TD_L1,     TD_FACE_LEDGE, -30.5f,  28.3f,  7.0f },
	{ TD_L2,     TD_FACE_LEDGE, -16.9f,  28.3f,  6.0f },
	{ TD_R2,     TD_FACE_LEDGE,  16.9f,  28.3f,  6.0f },
	{ TD_R1,     TD_FACE_LEDGE,  30.5f,  28.3f,  7.0f },
};

/* Drawn flat (td_model.h): desk mode's window and the Simulator's. */
static const td_flat_key g350_flat_keys[] = {
	{ .key = TD_X, .label = "X", .hint = TD_HINT_ABOVE },
	{ .key = TD_Y, .label = "Y", .hint = TD_HINT_LEFT },
	{ .key = TD_A, .label = "A", .hint = TD_HINT_RIGHT },
	{ .key = TD_B, .label = "B", .hint = TD_HINT_BELOW },
	{ .key = TD_MENU, .label = "M", .hint = TD_HINT_ABOVE },
	{ .key = TD_SELECT, .under = "SELECT", .hint = TD_HINT_LEFT, .thick = 3.6f },
	{ .key = TD_START, .under = "START", .hint = TD_HINT_RIGHT, .thick = 3.6f },
	{ .key = TD_L1, .label = "L1", .hint = TD_HINT_ON },
	{ .key = TD_L2, .label = "L2", .hint = TD_HINT_ON },
	{ .key = TD_R2, .label = "R2", .hint = TD_HINT_ON },
	{ .key = TD_R1, .label = "R1", .hint = TD_HINT_ON },
	{ .key = TD_VOLUP, .label = "+", .hint = TD_HINT_RIGHT },
	{ .key = TD_VOLDN, .label = "-", .hint = TD_HINT_RIGHT },
	{ .key = TD_POWER, .hint = TD_HINT_LEFT },
};
static const td_flat_label g350_flat_labels[] = {
	{ "VOL", -44.1f, 45.7f, true }, { "POWER", 44.1f, 51.3f, true },
};
static const td_flat_stick g350_flat_sticks[] = {
	{ -21.6f, -44.8f, 11.5f, 7.7f }, { 21.6f, -44.8f, 11.5f, 7.7f },
};
static const td_flat g350_flat = {
	.corner = 4.0f,
	.margin_x = 6.0f, .margin_top = 4.0f, .margin_bottom = 2.5f,
	.glass = { 0, 32.0f, 73.2f, 55.0f }, .glass_r = 1.5f,
	/* 3.5 in at 4:3 */
	.screen = { 0, 32.0f, 70.0f, 52.5f },
	.dpad_arm = 3.75f,
	.side_out = 0.8f, .side_w = 3.0f, .shoulder_rise = 0.65f, .shoulder_h = 3.6f,
	.body_hi = 0xD5CEC5, .body = 0xC5BDB3, .body_lo = 0xAEA69C, .recess_c = 0xA69E94,
	.cap = 0x2D2F33, .cap_down = 0x17181B, .marking = 0x76787D, .glass_c = 0x0A0B0D, .light_off = 0xA69E94,
	.keys = g350_flat_keys, .n_keys = (int)(sizeof g350_flat_keys / sizeof g350_flat_keys[0]),
	.labels = g350_flat_labels, .n_labels = (int)(sizeof g350_flat_labels / sizeof g350_flat_labels[0]),
	.sticks = g350_flat_sticks, .n_sticks = (int)(sizeof g350_flat_sticks / sizeof g350_flat_sticks[0]),
};

const td_model td_model_g350 = {
	.name = "BatleXP G350",
	.art = TD_ART_G350,
	.body_w = 81.0f,
	.body_h = 128.0f,
	/* M, SELECT and START are the middle (reach 10.9); Y, at 14.8, is the right's */
	.lean_centre = 12.5f,
	.parts = g350_parts,
	.n_parts = (int)(sizeof g350_parts / sizeof g350_parts[0]),
	/* Scaled for 128 mm height so it stands as tall as the Pixel 2 and R36S */
	.front = { 10.0f, 2.25f, 0.0f },
	.right = { 52.0f, 2.48f, 0.0f },
	.left = { -52.0f, 2.48f, 0.0f },
	.both = { 10.0f, 2.25f, 0.0f },
	.top = { 10.0f, 2.25f, 0.0f },
	.back = { 160.0f, 2.1f, 20.0f },
	.tab = { 10.0f, 1.96f, 0.0f },
	/* Every vertex of every pose and turn, a halo's faint edge too, as
	 * --handheld-box measures it under --device g350 (src/tourdevice.c,
	 * td_box_holds), in the perspective every 3D handheld is drawn in, with
	 * two units or more to spare: the tutorial's reaches x 19.1 to 260.1 and
	 * y 88.5 to 435.5 on the screen */
	.keep_tour = { 10, 86, 260, 352 },
	.keep_tab = { 114, 152, 228, 304 },
	.flat = &g350_flat,
};
