/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Brick Pro's 3D drawing as data (src/device/td_model.h), in
 * millimetres: its measures are brickpro_measures.h's, each with where it
 * comes from (TrimUI's dimension sheet and its six straight views), and the
 * few no picture showed in its GUESSED block.
 *
 * The Brick's layout, larger, with two sticks: the glass from just under
 * the top edge; the d-pad on the left and A B X Y on the right under it (A
 * right, B bottom, X top, Y left), F1 and F2 between them; the two sticks
 * under those, pressed as L3 and R3; MENU, SELECT and START along the
 * bottom between the speakers' grilles. The left side: VOL+, VOL- and HOME,
 * pills; the right: the slide switch (art only) and POWER, round, under it.
 * The body is a thin part and, below the ledge on its back, a grip behind
 * it, as the Brick's is: the four shoulders stand on the ledge, L1 and R1
 * outside, the USB-C housing between L2 and R2. A side key's x is its depth
 * across the face, BRICKPRO_SIDE_IN behind the front, the thin part's
 * middle. Drawn by src/tourdevice.c's slab art (SLAB_BRICKPRO). No SDL. */
#include "td_model.h"
#include "brickpro_measures.h"

/* The front at half the grip's depth before the middle; a side key
 * BRICKPRO_SIDE_IN behind it */
#define SIDE_X  (-BRICKPRO_DEPTH / 2.0f + BRICKPRO_SIDE_IN)

static const td_part brickpro_parts[] = {
	{ TD_DPAD,   TD_FACE_FRONT, BRICKPRO_DPAD_X, BRICKPRO_DPAD_Z, BRICKPRO_DPAD_R },
	{ TD_A,      TD_FACE_FRONT, BRICKPRO_ABXY_X + BRICKPRO_ABXY_D, BRICKPRO_ABXY_Z, BRICKPRO_ABXY_R },
	{ TD_B,      TD_FACE_FRONT, BRICKPRO_ABXY_X, BRICKPRO_ABXY_Z - BRICKPRO_ABXY_D, BRICKPRO_ABXY_R },
	{ TD_X,      TD_FACE_FRONT, BRICKPRO_ABXY_X, BRICKPRO_ABXY_Z + BRICKPRO_ABXY_D, BRICKPRO_ABXY_R },
	{ TD_Y,      TD_FACE_FRONT, BRICKPRO_ABXY_X - BRICKPRO_ABXY_D, BRICKPRO_ABXY_Z, BRICKPRO_ABXY_R },
	/* The brightness keys, pills: their half lengths */
	{ TD_F1,     TD_FACE_FRONT, -BRICKPRO_PILL_X, BRICKPRO_PILL_Z, BRICKPRO_PILL_R },
	{ TD_F2,     TD_FACE_FRONT, BRICKPRO_PILL_X, BRICKPRO_PILL_Z, BRICKPRO_PILL_R },
	/* The round keys along the bottom */
	{ TD_MENU,   TD_FACE_FRONT, -BRICKPRO_BOTTOM_DX, BRICKPRO_BOTTOM_Z, BRICKPRO_BOTTOM_R },
	{ TD_SELECT, TD_FACE_FRONT, 0.0f, BRICKPRO_BOTTOM_Z, BRICKPRO_BOTTOM_R },
	{ TD_START,  TD_FACE_FRONT, BRICKPRO_BOTTOM_DX, BRICKPRO_BOTTOM_Z, BRICKPRO_BOTTOM_R },
	/* The sticks, pressed as L3 and R3 (and the left one moving as the
	 * d-pad): their caps */
	{ TD_L3,     TD_FACE_FRONT, -BRICKPRO_STICK_X, BRICKPRO_STICK_Z, BRICKPRO_STICK_CAP },
	{ TD_R3,     TD_FACE_FRONT, BRICKPRO_STICK_X, BRICKPRO_STICK_Z, BRICKPRO_STICK_CAP },
	/* On the thin part's sides: VOL+, VOL- and HOME on the left, POWER on
	 * the right (the slide switch above it is no key of the launcher's: art
	 * only) */
	{ TD_VOLUP,  TD_FACE_LEFT,  SIDE_X, BRICKPRO_VOLUP_Z, BRICKPRO_VOL_R },
	{ TD_VOLDN,  TD_FACE_LEFT,  SIDE_X, BRICKPRO_VOLDN_Z, BRICKPRO_VOL_R },
	{ TD_HOME,   TD_FACE_LEFT,  SIDE_X, BRICKPRO_HOME_Z, BRICKPRO_HOME_R },
	{ TD_POWER,  TD_FACE_RIGHT, SIDE_X, BRICKPRO_POWER_Z, BRICKPRO_POWER_R },
	/* On the back ledge, standing up to their tops: their half widths, L1
	 * and R1 from the body's edges, L2 and R2 beside the USB-C housing */
	{ TD_L1,     TD_FACE_LEDGE, -BRICKPRO_L1_X, BRICKPRO_SHOULDER_Z, BRICKPRO_L1_R },
	{ TD_L2,     TD_FACE_LEDGE, -BRICKPRO_L2_X, BRICKPRO_SHOULDER_Z, BRICKPRO_L2_R },
	{ TD_R2,     TD_FACE_LEDGE, BRICKPRO_L2_X, BRICKPRO_SHOULDER_Z, BRICKPRO_L2_R },
	{ TD_R1,     TD_FACE_LEDGE, BRICKPRO_L1_X, BRICKPRO_SHOULDER_Z, BRICKPRO_L1_R },
};

/* Drawn flat (td_model.h): desk mode's window and the Simulator's, in the
 * light grey of TrimUI's views, its keys a darker grey: A B X Y's letters
 * on their caps, MENU's word and SELECT's and START's marks, F1 and F2
 * printed under their pills, the two sticks, HOME's word beside its key
 * (a key no keyboard key presses: it goes Home through zyhome, which desk
 * mode does not run), no side lights */
static const td_flat_key brickpro_flat_keys[] = {
	{ .key = TD_X, .label = "X", .hint = TD_HINT_ABOVE },
	{ .key = TD_Y, .label = "Y", .hint = TD_HINT_LEFT },
	{ .key = TD_A, .label = "A", .hint = TD_HINT_RIGHT },
	{ .key = TD_B, .label = "B", .hint = TD_HINT_BELOW },
	{ .key = TD_F1, .under = "F1", .hint = TD_HINT_ABOVE, .thick = 2.6f },
	{ .key = TD_F2, .under = "F2", .hint = TD_HINT_ABOVE, .thick = 2.6f },
	{ .key = TD_MENU, .label = "MENU", .hint = TD_HINT_ABOVE },
	{ .key = TD_SELECT, .label = "\xE2\x96\xA0", .under = "SELECT", .hint = TD_HINT_ABOVE },
	{ .key = TD_START, .label = "\xE2\x96\xB6", .under = "START", .hint = TD_HINT_ABOVE },
	{ .key = TD_L1, .label = "L1", .hint = TD_HINT_ON },
	{ .key = TD_L2, .label = "L2", .hint = TD_HINT_ON },
	{ .key = TD_R2, .label = "R2", .hint = TD_HINT_ON },
	{ .key = TD_R1, .label = "R1", .hint = TD_HINT_ON },
	{ .key = TD_VOLUP, .label = "+", .hint = TD_HINT_RIGHT },
	{ .key = TD_VOLDN, .label = "-", .hint = TD_HINT_RIGHT },
	{ .key = TD_POWER, .hint = TD_HINT_LEFT },
};
static const td_flat_label brickpro_flat_labels[] = {
	{ "VOL", -(BRICKPRO_BODY_W / 2.0f + 3.6f), (BRICKPRO_VOLUP_Z + BRICKPRO_VOLDN_Z) / 2.0f, true },
	{ "HOME", -(BRICKPRO_BODY_W / 2.0f + 3.6f), BRICKPRO_HOME_Z, true },
	{ "POWER", BRICKPRO_BODY_W / 2.0f + 3.6f, BRICKPRO_POWER_Z, true },
};
static const td_flat_stick brickpro_flat_sticks[] = {
	{ -BRICKPRO_STICK_X, BRICKPRO_STICK_Z, BRICKPRO_STICK_WELL, BRICKPRO_STICK_CAP },
	{ BRICKPRO_STICK_X, BRICKPRO_STICK_Z, BRICKPRO_STICK_WELL, BRICKPRO_STICK_CAP },
};
static const td_flat brickpro_flat = {
	.corner = BRICKPRO_CORNER_BOT,
	.margin_x = 6.0f, .margin_top = 4.0f, .margin_bottom = 2.5f,
	.glass = { 0, BRICKPRO_GLASS_Z, BRICKPRO_GLASS_W, BRICKPRO_GLASS_H }, .glass_r = 1.0f,
	.screen = { 0, BRICKPRO_GLASS_Z, BRICKPRO_SCREEN_W, BRICKPRO_SCREEN_H },
	.dpad_arm = BRICKPRO_DPAD_ARM,
	.side_out = 0.8f, .side_w = 3.0f, .shoulder_rise = 0.65f, .shoulder_h = 3.6f,
	.body_hi = 0xDEDDD9, .body = 0xD5D4D0, .body_lo = 0xC7C6C2, .recess_c = 0xC2C1BD,
	.cap = 0x8E8C8D, .cap_down = 0x6E6C6D, .marking = 0x6B6B69, .glass_c = 0x141414, .light_off = 0xC7C6C2,
	.keys = brickpro_flat_keys, .n_keys = (int)(sizeof brickpro_flat_keys / sizeof brickpro_flat_keys[0]),
	.labels = brickpro_flat_labels, .n_labels = (int)(sizeof brickpro_flat_labels / sizeof brickpro_flat_labels[0]),
	.sticks = brickpro_flat_sticks, .n_sticks = (int)(sizeof brickpro_flat_sticks / sizeof brickpro_flat_sticks[0]),
};

const td_model td_model_brickpro = {
	.name = "TrimUI Brick Pro",
	.art = TD_ART_BRICKPRO,
	.body_w = BRICKPRO_BODY_W,
	.body_h = BRICKPRO_BODY_H,
	/* SELECT, START (to 12.5), MENU, F1 and F2 are the middle; Y, from
	 * 14.4, is the right's */
	.lean_centre = 13.0f,
	.parts = brickpro_parts,
	.n_parts = (int)(sizeof brickpro_parts / sizeof brickpro_parts[0]),
	/* The Brick's views, smaller for its 130 mm against the Brick's 109.9,
	 * so it is as tall in the tutorial's column */
	.front = { 10.0f, 2.2f, 0.0f },
	.right = { 52.0f, 2.42f, 0.0f },
	.left = { -52.0f, 2.42f, 0.0f },
	/* No keys on both sides at once and none on the top edge: the front */
	.both = { 10.0f, 2.2f, 0.0f },
	.top = { 10.0f, 2.2f, 0.0f },
	.back = { 160.0f, 2.05f, 20.0f },
	.tab = { 10.0f, 1.95f, 0.0f },
	/* Every vertex of every pose and turn, a halo's faint edge too, as
	 * --handheld-box measures it under --device brickpro
	 * (src/tourdevice.c, td_box_holds), in the perspective every 3D
	 * handheld is drawn in, with two units or more to spare: the tutorial's
	 * reaches x 15.5 to 263.9 and y 88.9 to 433.2 on the screen, the
	 * Controls tab's x -109.7 to 110.6 and y -139.8 to 150.1 about its
	 * middle */
	.keep_tour = { 12, 86, 256, 350 },
	.keep_tab = { 112, 148, 225, 301 },
	.flat = &brickpro_flat,
};
