/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Smart Pro S's two halves (tools/sppad.h), as TrimUI's own
 * reader, trimui_inputd of its firmware 1.0.1 (20251218), reads them: the
 * left on /dev/ttyAS5 (uart5, PK17), the right on /dev/ttyAS7 (uart7, PK13),
 * 19200 baud, 8N1. Their power, PK12 and PK16 high, is the device tree's
 * (plastron's board/smartpros dts), so sppad drives no GPIO here.
 *
 * Each half sends 19-byte frames: 0xFF, a byte not read, the buttons as a
 * 32-bit word low byte first (bytes 2 to 5), then low-byte-first words: the
 * left stick's X and Y at bytes 6 and 8 in the left half's frame, the right
 * stick's at 10 and 12 in the right half's, the triggers' analog words (never
 * sent), and 0xFE. TrimUI's reader takes a frame only if its first byte is
 * 0xFF and its last 0xFE (its parsers at 0x3110 and 0x3454).
 *
 * The bits from its tables (the left's keys at 0x16080, the right's at
 * 0x160a8, the right's labels from its turbo table at 0x16180). Its sticks:
 * 12-bit readings, X as read and Y turned (it reports ABS_Y as the reading's
 * negative). The keys are the ones every Brick-family pad sends
 * (src/device/brick_input.h): A on BTN_SOUTH, B on BTN_EAST, X on BTN_NORTH,
 * Y on BTN_WEST by their labels, L2 and R2 as keys (TrimUI sends them as
 * axes, 0 or 255, never between), L3 and R3 as the Brick Pro's. Not yet
 * tried on a Smart Pro S. */
#include "sppad.h"

static const sp_button smartpros_buttons[] = {
	{ SP_LEFT,  1u << 4,  BTN_DPAD_UP,        "Up" },
	{ SP_LEFT,  1u << 5,  BTN_DPAD_DOWN,      "Down" },
	{ SP_LEFT,  1u << 6,  BTN_DPAD_LEFT,      "Left" },
	{ SP_LEFT,  1u << 7,  BTN_DPAD_RIGHT,     "Right" },
	{ SP_LEFT,  1u << 10, BTN_TL,             "L1" },
	{ SP_LEFT,  1u << 12, BTN_TL2,            "L2" },
	{ SP_LEFT,  1u << 14, BTN_TRIGGER_HAPPY2, "L3" },
	{ SP_LEFT,  1u << 16, BTN_MODE,           "Menu" },
	{ SP_RIGHT, 1u << 0,  BTN_EAST,           "B" },
	{ SP_RIGHT, 1u << 1,  BTN_WEST,           "Y" },
	{ SP_RIGHT, 1u << 2,  BTN_SELECT,         "Select" },
	{ SP_RIGHT, 1u << 3,  BTN_START,          "Start" },
	{ SP_RIGHT, 1u << 8,  BTN_SOUTH,          "A" },
	{ SP_RIGHT, 1u << 9,  BTN_NORTH,          "X" },
	{ SP_RIGHT, 1u << 11, BTN_TR,             "R1" },
	{ SP_RIGHT, 1u << 13, BTN_TR2,            "R2" },
	{ SP_RIGHT, 1u << 15, BTN_TRIGGER_HAPPY3, "R3" },
};

const sp_board sp_board_smartpros = {
	.pad_name = "Smart Pro S Gamepad",
	.halves = {
		[SP_LEFT]  = { "/dev/ttyAS5", -1, "left" },
		[SP_RIGHT] = { "/dev/ttyAS7", -1, "right" },
	},
	.frame_len = 19,
	.mask_len = 4,
	.sticks_le = true,
	.stick_at = { 6, 10 },
	.x_ahead = true,
	.buttons = smartpros_buttons,
	.n_buttons = (int)(sizeof smartpros_buttons / sizeof smartpros_buttons[0]),
};
