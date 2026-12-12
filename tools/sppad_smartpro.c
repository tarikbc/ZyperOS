/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Smart Pro's two halves (tools/sppad.h): the left on /dev/ttyS4,
 * powered by GPIO 110, the right on /dev/ttyS3 by GPIO 114. Each sends 8-byte
 * frames: 0xFF, a byte not read, the buttons (one byte, a bit a button), the
 * stick's X and Y (each high byte first), 0xFE. The format and the bits are
 * from Jpe230's Trimui_Inputd (GPL-3.0, as ZyperOS). */
#include "sppad.h"

/* The bits as Trimui_Inputd reads them, the right half's face buttons as a
 * real Smart Pro sends them (moroboshi69's, 2026-11-30: read the other way
 * round, A and B and X and Y came out swapped); the keys the GKD Pixel 2's
 * pad sends, as the Brick's brick-pad does (plastron's patch 0039) */
static const sp_button smartpro_buttons[] = {
	{ SP_LEFT,  0x01, BTN_TL,         "L1" },
	{ SP_LEFT,  0x02, BTN_TL2,        "L2" },
	{ SP_LEFT,  0x04, BTN_DPAD_UP,    "Up" },
	{ SP_LEFT,  0x08, BTN_DPAD_LEFT,  "Left" },
	{ SP_LEFT,  0x10, BTN_DPAD_RIGHT, "Right" },
	{ SP_LEFT,  0x20, BTN_DPAD_DOWN,  "Down" },
	{ SP_LEFT,  0x80, BTN_MODE,       "Menu" },
	{ SP_RIGHT, 0x01, BTN_TR,         "R1" },
	{ SP_RIGHT, 0x02, BTN_TR2,        "R2" },
	{ SP_RIGHT, 0x04, BTN_NORTH,      "X" },
	{ SP_RIGHT, 0x08, BTN_WEST,       "Y" },
	{ SP_RIGHT, 0x10, BTN_SOUTH,      "A" },
	{ SP_RIGHT, 0x20, BTN_EAST,       "B" },
	{ SP_RIGHT, 0x40, BTN_SELECT,     "Select" },
	{ SP_RIGHT, 0x80, BTN_START,      "Start" },
};

const sp_board sp_board_smartpro = {
	.pad_name = "Smart Pro Gamepad",
	.halves = {
		[SP_LEFT]  = { "/dev/ttyS4", 110, "left" },
		[SP_RIGHT] = { "/dev/ttyS3", 114, "right" },
	},
	.frame_len = 8,
	.mask_len = 1,
	.sticks_le = false,
	.stick_at = { 3, 3 },
	.x_ahead = false,
	.buttons = smartpro_buttons,
	.n_buttons = (int)(sizeof smartpro_buttons / sizeof smartpro_buttons[0]),
};
