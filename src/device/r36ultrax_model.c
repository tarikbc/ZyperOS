/* SPDX-License-Identifier: GPL-3.0-only */
/* The R36 Ultra X's 3D drawing as data (src/device/td_model.h), in
 * millimetres, from its measures (r36ultrax_measures.h says where each
 * comes from: photos of one, scaled by its 4.5 in screen; no unit has been
 * measured with calipers yet).
 *
 * The R36S's layout on a wider body: the glass from the top edge down, the
 * d-pad on the left and A B X Y on the right under it (A right, B bottom, X
 * top, Y left), SELECT and START pills between them, FN a pill under those,
 * and the two sticks at the bottom, pressed as L3 and R3. The left side: the
 * volume, a small ridged dial pushed up or down; the right side: POWER, a
 * pill, and the reset key under it (art only). Behind the keys two grips
 * stand out of the back, and the four shoulders lie in one row where those
 * begin (the back ledge), L1 and R1 outside. Drawn by src/tourdevice.c's
 * slab art (SLAB_R36ULTRAX), its two grips as one. No SDL. */
#include "td_model.h"
#include "r36ultrax_measures.h"

/* The front at half the drawing's depth before the middle; POWER and the
 * volume each their own way behind it */
#define FRONT    (-R36ULTRAX_DEPTH / 2.0f)
#define POWER_X  (FRONT + R36ULTRAX_SIDE_IN)
#define VOL_X    (FRONT + R36ULTRAX_VOL_IN)

static const td_part r36ultrax_parts[] = {
	{ TD_DPAD,   TD_FACE_FRONT, -R36ULTRAX_KEYS_X, R36ULTRAX_KEYS_Z, R36ULTRAX_DPAD_R },
	{ TD_A,      TD_FACE_FRONT,  R36ULTRAX_KEYS_X + R36ULTRAX_FACE_D, R36ULTRAX_KEYS_Z, R36ULTRAX_FACE_R },
	{ TD_B,      TD_FACE_FRONT,  R36ULTRAX_KEYS_X, R36ULTRAX_KEYS_Z - R36ULTRAX_FACE_D, R36ULTRAX_FACE_R },
	{ TD_X,      TD_FACE_FRONT,  R36ULTRAX_KEYS_X, R36ULTRAX_KEYS_Z + R36ULTRAX_FACE_D, R36ULTRAX_FACE_R },
	{ TD_Y,      TD_FACE_FRONT,  R36ULTRAX_KEYS_X - R36ULTRAX_FACE_D, R36ULTRAX_KEYS_Z, R36ULTRAX_FACE_R },
	{ TD_SELECT, TD_FACE_FRONT, -R36ULTRAX_SELSTART_X, R36ULTRAX_SELSTART_Z, R36ULTRAX_PILL_R },
	{ TD_START,  TD_FACE_FRONT,  R36ULTRAX_SELSTART_X, R36ULTRAX_SELSTART_Z, R36ULTRAX_PILL_R },
	{ TD_MENU,   TD_FACE_FRONT,  0.0f, R36ULTRAX_FN_Z, R36ULTRAX_PILL_R },
	/* Pressed as L3 and R3 (and the left one moving as the d-pad) */
	{ TD_L3,     TD_FACE_FRONT, -R36ULTRAX_STICK_X, R36ULTRAX_STICK_Z, R36ULTRAX_STICK_CAP },
	{ TD_R3,     TD_FACE_FRONT,  R36ULTRAX_STICK_X, R36ULTRAX_STICK_Z, R36ULTRAX_STICK_CAP },
	/* The volume on the left side, its two halves meeting at its middle;
	 * POWER on the right */
	{ TD_VOLUP,  TD_FACE_LEFT,  VOL_X, R36ULTRAX_VOL_Z + R36ULTRAX_VOL_R, R36ULTRAX_VOL_R },
	{ TD_VOLDN,  TD_FACE_LEFT,  VOL_X, R36ULTRAX_VOL_Z - R36ULTRAX_VOL_R, R36ULTRAX_VOL_R },
	{ TD_POWER,  TD_FACE_RIGHT, POWER_X, R36ULTRAX_POWER_Z, R36ULTRAX_POWER_R },
	/* The paddles on the back ledge, up to their tops: their half widths */
	{ TD_L1,     TD_FACE_LEDGE, -R36ULTRAX_L1_X, R36ULTRAX_SHOULDER_Z, R36ULTRAX_L1_R },
	{ TD_L2,     TD_FACE_LEDGE, -R36ULTRAX_L2_X, R36ULTRAX_SHOULDER_Z, R36ULTRAX_L2_R },
	{ TD_R2,     TD_FACE_LEDGE,  R36ULTRAX_L2_X, R36ULTRAX_SHOULDER_Z, R36ULTRAX_L2_R },
	{ TD_R1,     TD_FACE_LEDGE,  R36ULTRAX_L1_X, R36ULTRAX_SHOULDER_Z, R36ULTRAX_L1_R },
};

/* Drawn flat (td_model.h): desk mode's window and the Simulator's, in the
 * photos' colors, a clear green body with white keys: A B X Y's letters on
 * their caps, SELECT, START and FN moulded under their pills */
static const td_flat_key r36ultrax_flat_keys[] = {
	{ .key = TD_X, .label = "X", .hint = TD_HINT_ABOVE },
	{ .key = TD_Y, .label = "Y", .hint = TD_HINT_LEFT },
	{ .key = TD_A, .label = "A", .hint = TD_HINT_RIGHT },
	{ .key = TD_B, .label = "B", .hint = TD_HINT_BELOW },
	{ .key = TD_SELECT, .under = "SELECT", .hint = TD_HINT_LEFT, .thick = R36ULTRAX_PILL_H },
	{ .key = TD_START, .under = "START", .hint = TD_HINT_RIGHT, .thick = R36ULTRAX_PILL_H },
	{ .key = TD_MENU, .under = "FN", .hint = TD_HINT_RIGHT, .thick = R36ULTRAX_PILL_H },
	{ .key = TD_L1, .label = "L1", .hint = TD_HINT_ON },
	{ .key = TD_L2, .label = "L2", .hint = TD_HINT_ON },
	{ .key = TD_R2, .label = "R2", .hint = TD_HINT_ON },
	{ .key = TD_R1, .label = "R1", .hint = TD_HINT_ON },
	{ .key = TD_VOLUP, .label = "+", .hint = TD_HINT_RIGHT },
	{ .key = TD_VOLDN, .label = "-", .hint = TD_HINT_RIGHT },
	{ .key = TD_POWER, .hint = TD_HINT_LEFT },
};
/* POWER's and VOL's words beside the body, turned */
static const td_flat_label r36ultrax_flat_labels[] = {
	{ "VOL", -(R36ULTRAX_BODY_W / 2.0f + 3.6f), R36ULTRAX_VOL_Z, true },
	{ "POWER", R36ULTRAX_BODY_W / 2.0f + 3.6f, R36ULTRAX_POWER_Z, true },
};
static const td_flat_stick r36ultrax_flat_sticks[] = {
	{ -R36ULTRAX_STICK_X, R36ULTRAX_STICK_Z, R36ULTRAX_STICK_WELL, R36ULTRAX_STICK_CAP },
	{ R36ULTRAX_STICK_X, R36ULTRAX_STICK_Z, R36ULTRAX_STICK_WELL, R36ULTRAX_STICK_CAP },
};
static const td_flat r36ultrax_flat = {
	.corner = 6.0f,
	.margin_x = 6.0f, .margin_top = 4.0f, .margin_bottom = 2.5f,
	.glass = { 0, R36ULTRAX_GLASS_Z, R36ULTRAX_GLASS_W, R36ULTRAX_GLASS_H }, .glass_r = 1.5f,
	.screen = { 0, R36ULTRAX_GLASS_Z, R36ULTRAX_SCREEN_W, R36ULTRAX_SCREEN_H },
	.dpad_arm = R36ULTRAX_DPAD_ARM,
	.side_out = 0.8f, .side_w = R36ULTRAX_POWER_W, .shoulder_rise = 0.65f, .shoulder_h = 3.6f,
	.body_hi = 0x0B8E72, .body = 0x00785F, .body_lo = 0x005F4B, .recess_c = 0x004F3E,
	.cap = 0xECECE9, .cap_down = 0xC9C9C4, .marking = 0x8D8F8C, .glass_c = 0x0A0B0D, .light_off = 0x004F3E,
	.keys = r36ultrax_flat_keys, .n_keys = (int)(sizeof r36ultrax_flat_keys / sizeof r36ultrax_flat_keys[0]),
	.labels = r36ultrax_flat_labels, .n_labels = (int)(sizeof r36ultrax_flat_labels / sizeof r36ultrax_flat_labels[0]),
	.sticks = r36ultrax_flat_sticks, .n_sticks = (int)(sizeof r36ultrax_flat_sticks / sizeof r36ultrax_flat_sticks[0]),
};

const td_model td_model_r36ultrax = {
	.name = "R36 Ultra X",
	.art = TD_ART_R36ULTRAX,
	.body_w = R36ULTRAX_BODY_W,
	.body_h = R36ULTRAX_BODY_H,
	/* SELECT, START and FN are the middle, out to 15.8; Y starts at 19.7 */
	.lean_centre = 17.0f,
	.parts = r36ultrax_parts,
	.n_parts = (int)(sizeof r36ultrax_parts / sizeof r36ultrax_parts[0]),
	/* The R36S Plus's views, smaller for its 145.7 mm against 137, so it is
	 * as tall in the tutorial's column */
	.front = { 10.0f, 1.97f, 0.0f },
	.right = { 52.0f, 2.15f, 0.0f },
	.left = { -52.0f, 2.15f, 0.0f },
	.both = { 10.0f, 1.97f, 0.0f },
	.top = { 10.0f, 1.97f, 0.0f },
	.back = { 160.0f, 1.83f, 20.0f },
	.tab = { 10.0f, 1.74f, 0.0f },
	/* NOT MEASURED YET: the R36S Plus's boxes. --handheld-box says this
	 * model's own (src/tourdevice.c, td_box_holds) once a handheld wears it */
	.keep_tour = { 10, 88, 256, 348 },
	.keep_tab = { 111, 148, 224, 299 },
	.flat = &r36ultrax_flat,
};
