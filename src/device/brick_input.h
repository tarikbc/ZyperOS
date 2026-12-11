/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_BRICK_INPUT_H
#define ZYPEROS_BRICK_INPUT_H

/* The TrimUI Brick's, the Brick Pro's and the Smart Pro's controls as their
 * pads send them (src/device/devinput.h). brick-pad sends the Pixel 2's
 * codes: A, B, X and Y as SOUTH, EAST, NORTH and WEST, named for their
 * labels, and the d-pad as BTN_DPAD_*; MENU BTN_MODE; L2 and R2 plain keys.
 * The Brick's two front keys, its brightness (F1 and F2), are BTN_THUMBL and
 * BTN_THUMBR, and it has no stick. The Smart Pro's reader (tools/sppad.c,
 * tools/sppad_frame.c) sends the same codes but no front keys, and its two
 * sticks: the left (ABS_X, ABS_Y) the d-pad on the launcher's screens, the
 * right (ABS_RX, ABS_RY) its own four; sppad already takes their dead
 * middle out, so none more here.
 *
 * The Brick Pro's brick-pad (its device tree, plastron's board/brick/dts/
 * sun50iw10p1-trimui-brickpro.dts, from TrimUI's input daemon) sends the
 * Brick's codes on its own pins, and its three keys more on codes the
 * Brick's never sends: the sticks' clicks, L3 and R3, BTN_TRIGGER_HAPPY2
 * and 3 (the Brick's F1 and F2 have the THUMB codes, and BTN_TRIGGER_HAPPY1
 * is the Pixel 2's MENU), and HOME, KEY_HOMEPAGE, the code TrimUI's pad
 * sends for it. Its sticks are the Smart Pro's axes, and brick-pad takes
 * their dead middle out, as TrimUI's daemon does (0.1 of full scale), so
 * none more here either.
 *
 * So BRICKPRO_KEYS is every code a pad on the Brick's system sends, the
 * table Diatom's Brick port and the image's Home (tools/zyhome.c) read on
 * all three; each profile reads its own, which tools/inmodel-check.c holds
 * to what it prints. */
#include "devinput.h"
#include "evcode.h"

#define BRICK_FAMILY_KEYS \
	{ EVC_BTN_DPAD_UP,   IN_UP },     { EVC_BTN_DPAD_DOWN,  IN_DOWN }, \
	{ EVC_BTN_DPAD_LEFT, IN_LEFT },   { EVC_BTN_DPAD_RIGHT, IN_RIGHT }, \
	{ EVC_BTN_SOUTH,     IN_ACCEPT }, { EVC_BTN_EAST,       IN_BACK }, \
	{ EVC_BTN_NORTH,     IN_X },      { EVC_BTN_WEST,       IN_Y }, \
	{ EVC_BTN_TL,        IN_L1 },     { EVC_BTN_TR,         IN_R1 }, \
	{ EVC_BTN_TL2,       IN_L2 },     { EVC_BTN_TR2,        IN_R2 }, \
	{ EVC_BTN_SELECT,    IN_SELECT }, { EVC_BTN_START,      IN_START }, \
	{ EVC_BTN_MODE,      IN_MENU }, \
	{ EVC_KEY_VOLUMEUP,  IN_VOLUP },  { EVC_KEY_VOLUMEDOWN, IN_VOLDN }, \
	{ EVC_KEY_POWER,     IN_POWER }

/* The Brick's two front keys, F1 and F2: brightness */
#define BRICK_FRONT_KEYS \
	{ EVC_BTN_THUMBL, IN_BRIGHTDN }, { EVC_BTN_THUMBR, IN_BRIGHTUP }

static const dev_code BRICK_KEYS[] = { BRICK_FAMILY_KEYS, BRICK_FRONT_KEYS };

static const dev_code SMARTPRO_KEYS[] = { BRICK_FAMILY_KEYS };

static const dev_code BRICKPRO_KEYS[] = {
	BRICK_FAMILY_KEYS, BRICK_FRONT_KEYS,
	{ EVC_BTN_TRIGGER_HAPPY2, IN_L3 }, { EVC_BTN_TRIGGER_HAPPY3, IN_R3 },
	{ EVC_KEY_HOMEPAGE, IN_HOME },
};

#define BRICK_INPUT { DEV_KEYS(BRICK_KEYS), { DEV_NO_STICK, DEV_NO_STICK } }

/* brick-pad as SDL knows it (devinput.h's dev_sdl_pad): BUS_HOST with no
 * vendor or product, so SDL makes the GUID of the name, "Brick Gamep" (its
 * first eleven letters), after the CRC-16 of all of it, ec1e; its d-pad
 * after A to START, MENU (BTN_MODE) and F1 and F2 (BTN_THUMBL, BTN_THUMBR);
 * its A cap BTN_SOUTH, b0. sd/brick/device.sh exports the same for your
 * PICO-8's script. */
#define BRICK_SDL_PAD { "19001eec427269636b2047616d657000", "Brick Gamepad", "ec1e", 13, 0 }
#define SMARTPRO_INPUT { DEV_KEYS(SMARTPRO_KEYS), { \
	{ true, EVC_ABS_X,  EVC_ABS_Y,  IN_LEFT,    0 }, \
	{ true, EVC_ABS_RX, EVC_ABS_RY, IN_RS_LEFT, 0 } } }
#define BRICKPRO_INPUT { DEV_KEYS(BRICKPRO_KEYS), { \
	{ true, EVC_ABS_X,  EVC_ABS_Y,  IN_LEFT,    0 }, \
	{ true, EVC_ABS_RX, EVC_ABS_RY, IN_RS_LEFT, 0 } } }
/* What Home reads on the Brick's image (tools/zyhome.c, mk/cross.mk's
 * <ID>_IMAGE_INPUT): every code its pads send, the Brick Pro's HOME too */
#define BRICK_IMAGE_INPUT BRICKPRO_INPUT

#endif
