/* SPDX-License-Identifier: GPL-3.0-only */
/* The R36H's 3D drawing as data (src/device/td_model.h), in millimetres,
 * from its measures (r36h_measures.h says where each comes from; a tester's
 * unit with an inch tape, and straight photos of it).
 *
 * A landscape body, 144.9 x 71.8 and 16.7 deep, its four corners rounded. On
 * its front the glass in the middle; left of it SELECT in the top corner,
 * the left stick, the d-pad under it; right of it START in the top corner,
 * A B X Y (A right, B bottom, X top, Y left), the right stick under them.
 * No FN key: its MENU is another key (src/device/r36h_buttons.h). On the
 * top edge, as the front faces you: L1 round the left corner, L2, POWER,
 * the reset key (art only), VOL- and VOL+, R2, R1 round the right corner.
 * Nothing on its sides or its back, so every view but the top's is its
 * front. The sticks are keys: pressed, they are L3 and R3. Drawn by
 * src/tourdevice.c's landscape art, LAND_R36H. No SDL. */
#include "td_model.h"
#include "r36h_measures.h"

/* The top keys' tops: the edge and how far each stands out of it */
#define TOP_EDGE   (R36H_BODY_H / 2.0f)
#define SHOULDER_Z (TOP_EDGE + R36H_SHOULDER_RISE)
#define PILL_Z     (TOP_EDGE + R36H_PILL_RISE)

static const td_part r36h_parts[] = {
	{ TD_DPAD,   TD_FACE_FRONT, -R36H_KEYS_X, R36H_ROW_LO_Z, R36H_DPAD_R },
	{ TD_A,      TD_FACE_FRONT,  R36H_KEYS_X + R36H_FACE_D, R36H_ROW_HI_Z, R36H_FACE_R },
	{ TD_B,      TD_FACE_FRONT,  R36H_KEYS_X, R36H_ROW_HI_Z - R36H_FACE_D, R36H_FACE_R },
	{ TD_X,      TD_FACE_FRONT,  R36H_KEYS_X, R36H_ROW_HI_Z + R36H_FACE_D, R36H_FACE_R },
	{ TD_Y,      TD_FACE_FRONT,  R36H_KEYS_X - R36H_FACE_D, R36H_ROW_HI_Z, R36H_FACE_R },
	/* Near-square: their half widths */
	{ TD_SELECT, TD_FACE_FRONT, -R36H_SELSTART_X, R36H_SELSTART_Z, R36H_SELSTART_W / 2.0f },
	{ TD_START,  TD_FACE_FRONT,  R36H_SELSTART_X, R36H_SELSTART_Z, R36H_SELSTART_W / 2.0f },
	/* The sticks' caps, pressed as L3 and R3 (and the left one moving as
	 * the d-pad, src/device/pixel2.c) */
	{ TD_L3,     TD_FACE_FRONT, -R36H_KEYS_X, R36H_ROW_HI_Z, R36H_STICK_CAP },
	{ TD_R3,     TD_FACE_FRONT,  R36H_KEYS_X, R36H_ROW_LO_Z, R36H_STICK_CAP },
	/* On the top edge, up to their tops: their half widths */
	{ TD_L1,     TD_FACE_TOP,   -R36H_L1_X, SHOULDER_Z, R36H_L1_R },
	{ TD_L2,     TD_FACE_TOP,   -R36H_L2_X, SHOULDER_Z, R36H_L2_R },
	{ TD_POWER,  TD_FACE_TOP,    R36H_POWER_X, PILL_Z, R36H_POWER_R },
	{ TD_VOLDN,  TD_FACE_TOP,    R36H_VOLDN_X, PILL_Z, R36H_VOL_R },
	{ TD_VOLUP,  TD_FACE_TOP,    R36H_VOLUP_X, PILL_Z, R36H_VOL_R },
	{ TD_R2,     TD_FACE_TOP,    R36H_L2_X, SHOULDER_Z, R36H_L2_R },
	{ TD_R1,     TD_FACE_TOP,    R36H_L1_X, SHOULDER_Z, R36H_L1_R },
};

/* Drawn flat (td_model.h): desk mode's window and the Simulator's. A white
 * body as the R36S's, black keys, A B X Y's letters on their caps, SELECT
 * and START printed on the body beside their keys, the shoulders, POWER and
 * the volume pills over the top edge, the two sticks, their caps keys. */
static const td_flat_key r36h_flat_keys[] = {
	{ .key = TD_L3, .hint = TD_HINT_ON },
	{ .key = TD_R3, .hint = TD_HINT_ON },
	{ .key = TD_X, .label = "X", .hint = TD_HINT_ABOVE },
	{ .key = TD_Y, .label = "Y", .hint = TD_HINT_LEFT },
	{ .key = TD_A, .label = "A", .hint = TD_HINT_RIGHT },
	{ .key = TD_B, .label = "B", .hint = TD_HINT_BELOW },
	{ .key = TD_SELECT, .hint = TD_HINT_BELOW, .thick = R36H_SELSTART_H },
	{ .key = TD_START, .hint = TD_HINT_BELOW, .thick = R36H_SELSTART_H },
	{ .key = TD_L1, .label = "L1", .hint = TD_HINT_ON },
	{ .key = TD_L2, .label = "L2", .hint = TD_HINT_ON },
	{ .key = TD_R2, .label = "R2", .hint = TD_HINT_ON },
	{ .key = TD_R1, .label = "R1", .hint = TD_HINT_ON },
	{ .key = TD_VOLUP, .label = "+", .hint = TD_HINT_ON },
	{ .key = TD_VOLDN, .label = "-", .hint = TD_HINT_ON },
	{ .key = TD_POWER, .hint = TD_HINT_ON },
};
/* The words beside SELECT and START, as the case prints them */
static const td_flat_label r36h_flat_labels[] = {
	{ "SELECT", -58.1f, R36H_SELSTART_Z, false }, { "START", 57.4f, R36H_SELSTART_Z, false },
};
/* The sticks in their wells, their caps L3 and R3 (stick_keys) */
static const td_flat_stick r36h_flat_sticks[] = {
	{ -R36H_KEYS_X, R36H_ROW_HI_Z, R36H_STICK_WELL, R36H_STICK_CAP },
	{ R36H_KEYS_X, R36H_ROW_LO_Z, R36H_STICK_WELL, R36H_STICK_CAP },
};
static const td_flat r36h_flat = {
	.corner = R36H_CORNER,
	.margin_x = 6.0f, .margin_top = 4.5f, .margin_bottom = 2.5f,
	.glass = { 0, R36H_GLASS_Z, R36H_GLASS_W, R36H_GLASS_H }, .glass_r = 2.0f,
	.screen = { 0, R36H_GLASS_Z, R36H_SCREEN_W, R36H_SCREEN_H },
	.dpad_arm = R36H_DPAD_ARM,
	.side_out = 0.8f, .side_w = 3.0f, .shoulder_rise = 0.65f, .shoulder_h = 3.6f,
	.body_hi = 0xF4F4F1, .body = 0xE5E5E1, .body_lo = 0xD0D0CB, .recess_c = 0xC6C6C1,
	.cap = 0x2A2B2E, .cap_down = 0x141517, .marking = 0x6A6D72, .glass_c = 0x0A0B0D, .light_off = 0xC6C6C1,
	.keys = r36h_flat_keys, .n_keys = (int)(sizeof r36h_flat_keys / sizeof r36h_flat_keys[0]),
	.labels = r36h_flat_labels, .n_labels = (int)(sizeof r36h_flat_labels / sizeof r36h_flat_labels[0]),
	.sticks = r36h_flat_sticks, .n_sticks = (int)(sizeof r36h_flat_sticks / sizeof r36h_flat_sticks[0]),
	/* Its MENU may be a stick's press (MENU > System > Hotkeys), so the caps
	 * press and light as keys */
	.stick_keys = true,
};

const td_model td_model_r36h = {
	.name = "R36H",
	.art = TD_ART_R36H,
	.body_w = R36H_BODY_W,
	.body_h = R36H_BODY_H,
	/* Every key is far out at one side or the other: none in the middle */
	.lean_centre = 20.0f,
	.parts = r36h_parts,
	.n_parts = (int)(sizeof r36h_parts / sizeof r36h_parts[0]),
	/* Wide and low, as the Smart Pro, in the tutorial's column of a 4:3
	 * canvas (the Smart Pro's is a 16:9 one's, wider): 1.5 units a
	 * millimetre, 217 across, so its lit keys' halos end before the
	 * lesson's stage starts (x 276), turned a little so its depth shows */
	.front = { 8.0f, 1.5f, 0.0f },
	/* No keys on its sides: a side's view is its front, but for how far
	 * it may turn (facing_of reads the right's) */
	.right = { 52.0f, 1.5f, 0.0f },
	.left = { -52.0f, 1.5f, 0.0f },
	.both = { 8.0f, 1.5f, 0.0f },
	/* Tilted back, so the top edge and its keys show */
	.top = { 0.0f, 1.5f, TD_PITCH_DEG },
	/* No back ledge: the front */
	.back = { 8.0f, 1.5f, 0.0f },
	/* The Controls tab's front pose, as wide as its column, as the Smart
	 * Pro's */
	.tab = { 8.0f, 1.5f, 0.0f },
	/* Every vertex of every pose and turn, a halo's faint edge too, as
	 * --handheld-box measures it under --device r36h (src/tourdevice.c,
	 * td_box_holds), in the perspective every 3D handheld is drawn in,
	 * with two units or more to spare: the tutorial's reaches x 2.4 to
	 * 273.6 and y 183.2 to 325.7 on the screen, the Controls tab's x -135.8
	 * to 135.8 and y -92.1 to 92.9 about its middle */
	.keep_tour = { 0, 181, 276, 147 },
	.keep_tab = { 138, 96, 276, 191 },
	.flat = &r36h_flat,
};
