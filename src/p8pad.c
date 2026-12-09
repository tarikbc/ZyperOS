/* SPDX-License-Identifier: GPL-3.0-only */
/* Your PICO-8's buttons as SDL's mapping line: see p8pad.h. */
#include "p8pad.h"

#include <stdio.h>
#include <string.h>

/* Each of the handheld's buttons (RM_*) as SDL numbers it on its pad: the
 * order of the joypad's key codes, BTN_SOUTH first (the A cap on the Pixel 2
 * and the Brick, the B cap on the R36S: the pad's `a` says which, and
 * swaps the two), SELECT before START; the d-pad's four after them, from
 * where the pad says (its dev_sdl_pad's dpad: b10 on the Pixel 2, b13 on the
 * Brick and the R36S) */
static const int SDL_BUTTON[RM_BUTTONS] = {
	[RM_A] = 0, [RM_B] = 1, [RM_X] = 2, [RM_Y] = 3, [RM_L1] = 4, [RM_R1] = 5,
	[RM_L2] = 6, [RM_R2] = 7, [RM_START] = 9, [RM_SELECT] = 8,
};

/* RM button `b`'s SDL number on a pad whose A cap is SDL's `a` */
static int sdl_button(int b, int a)
{
	if (a == 1 && (b == RM_A || b == RM_B)) return b == RM_A ? 1 : 0;
	return SDL_BUTTON[b];
}

/* SDL's buttons, in the order the line names them, each with the target
 * (RT_*) that is on it and, for the d-pad's, the pad's own button, from its
 * up's */
static const struct { const char *name; int target, own; } OUT[] = {
	{ "a", RT_B, -1 },            { "b", RT_A, -1 },
	{ "x", RT_X, -1 },            { "y", RT_Y, -1 },
	{ "back", RT_SELECT, -1 },    { "start", RT_START, -1 },
	{ "leftshoulder", RT_L1, -1 }, { "rightshoulder", RT_R1, -1 },
	{ "dpup", RT_UP, 0 },         { "dpdown", RT_DOWN, 1 },
	{ "dpleft", RT_LEFT, 2 },     { "dpright", RT_RIGHT, 3 },
	{ "lefttrigger", RT_L2, -1 }, { "righttrigger", RT_R2, -1 },
};

/* The body for `t` after `guid` and `name`, its d-pad from SDL's button
 * `dpad` and its A cap SDL's `a`, then `tail`: SDL's own fields */
static bool line(const rm_table *t, const char *guid, const char *name, int dpad, int a, const char *tail,
                 char *out, size_t n)
{
	size_t at, i;
	int b;

	if (!n) return false;
	at = (size_t)snprintf(out, n, "%s,%s,", guid, name);
	for (i = 0; i < sizeof OUT / sizeof OUT[0] && at < n; i++) {
		if (OUT[i].own >= 0)
			at += (size_t)snprintf(out + at, n - at, "%s:b%d,", OUT[i].name, dpad + OUT[i].own);
		for (b = 0; b < RM_BUTTONS && at < n; b++)
			if (t->b[b].to == OUT[i].target)
				at += (size_t)snprintf(out + at, n - at, "%s:b%d,", OUT[i].name, sdl_button(b, a));
	}
	if (at < n) at += (size_t)snprintf(out + at, n - at, "%s", tail);
	if (at >= n) {
		out[0] = '\0';
		return false;
	}
	return true;
}

bool p8_pad_line(const rm_table *t, const dev_sdl_pad *pad, char *out, size_t n)
{
	char tail[48];

	if (n) out[0] = '\0';
	if (!pad || !pad->guid || !pad->name || !pad->crc) return false;
	/* SDL's own fields for the joypad: its name's checksum, and the system */
	snprintf(tail, sizeof tail, "crc:%s,platform:Linux,", pad->crc);
	return line(t, pad->guid, pad->name, pad->dpad, pad->a, tail, out, n);
}

bool p8_vpad_line(const rm_table *t, int a, char *out, size_t n)
{
	/* portkeys's pad: no checksum, which SDL matches with any (P8_VPAD_GUID),
	 * its d-pad from b10 as the Pixel 2's joypad's (tools/pkvpad.c), and the
	 * joypad's own codes for A and B, which it passes on as they come */
	return line(t, P8_VPAD_GUID, P8_VPAD_NAME, 10, a, "platform:Linux,", out, n);
}

bool p8_pad_stick(const dev_stick *ls)
{
	return ls && ls->present && ls->axis_x == EVC_ABS_X && ls->axis_y == EVC_ABS_Y;
}

bool p8_line_stick(char *line, size_t n)
{
	const size_t at = strlen(line), add = sizeof P8_STICK_FIELDS - 1;

	if (!at || at + add >= n) return false;
	memcpy(line + at, P8_STICK_FIELDS, add + 1);
	return true;
}
