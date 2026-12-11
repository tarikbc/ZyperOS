/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SMARTPRO_INPUT_H
#define ZYPEROS_SMARTPRO_INPUT_H

/* The TrimUI Smart Pro's controls (src/device/devinput.h), by the name every
 * handheld's has, src/device/<id>_input.h, which zyhome's build reads
 * (mk/cross.mk) and its profile includes. Its table is the Brick family's
 * (src/device/brick_input.h, SMARTPRO_INPUT, which Diatom's Brick port reads
 * too): sppad (tools/sppad.c) sends the Brick's codes. */
#include "brick_input.h"

/* sppad's gamepad as SDL knows it (devinput.h's dev_sdl_pad), for your
 * PICO-8's mapping line (src/p8pad.h): "Smart Pro Gamepad" on BUS_VIRTUAL
 * with no vendor, product or version (tools/sppad.c's open_pad; a Smart Pro's
 * /proc/bus/input/devices says Bus=0006 Vendor=0000 Product=0000, Ben-Igel's
 * dram.2 card), so SDL makes the GUID of the name, "Smart Pro G" (its first
 * eleven letters), after the CRC-16 of all of it, d72f, as it makes the
 * Brick's. SDL numbers the buttons in the order of their codes: BTN_SOUTH (the
 * A cap) b0, EAST, NORTH, WEST, the four shoulders, SELECT and START to b9,
 * MODE (MENU) b10, so the d-pad from b11 (the same card's KEY bits), and the
 * A cap b0, as on the Brick. No front keys, as the Brick has.
 * sd/brick/device.sh, the Smart Pro's too, exports the same for your
 * PICO-8's script. */
/* What Home reads on its image (tools/zyhome.c): sppad's */
#define SMARTPRO_IMAGE_INPUT SMARTPRO_INPUT

#define SMARTPRO_SDL_PAD { "06002fd7536d6172742050726f204700", "Smart Pro Gamepad", "d72f", 11, 0 }

#endif
