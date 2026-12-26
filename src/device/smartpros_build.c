/* SPDX-License-Identifier: GPL-3.0-only */
/* The TrimUI Smart Pro S's build and card (src/device/build.h). Its A523's
 * cores are Cortex-A55, built for the shared aarch64 baseline. Its platform
 * layer is src/device/smartpros.c (the GKD Pixel 2's KMS, GBM, EGL and
 * evdev path with this board's parts) and its Diatom port
 * diatom/port/smartpros.c. Its card is the Brick's layout (plastron's
 * board/smartpros/genimage.cfg): GPT, SMARTSBOOT at 1, root A at 2,
 * plastron's state at 3, root B at 4, the games partition at 5. Every button
 * and both sticks come from two serial halves, which sppad (tools/sppad.c,
 * its board tools/sppad_smartpros.c) turns into one gamepad from the
 * system's start script. Its payload carries System Update, Home (HOME,
 * or MENU+START held, tools/zyhome.c), the Brick's Bluetooth parts (a
 * headset's keys and volume for MP4, tools/btplayer.c, and the headsets'
 * sound, sd/zyperos/bt-alsa.sh), NES Player 2's helper (p2d), on its own
 * radio's hotspot and the USB cable, as the Smart Pro's, and what ports
 * need: PortMaster's files and OpenBOR (plastron's board/zyperos/
 * ports.config is the system's part), portkeys on its DRM display, the
 * Pixel 2's (tools/pkdev_smartpros.c), and your PICO-8's Shader and
 * Border's library (p8fx.so), which draws with GL ES through SDL as on the
 * Pixel 2, whose KMS, GBM and GLES path this one shares. */
#include "build.h"

const dev_build device_build_smartpros = {
	.id = "smartpros",
	.arch = "aarch64",
	.mcpu = "cortex-a53",
	.cpu = "cortex-a55",
	.backend = "smartpros",
	.diatom_port = "smartpros",
	.table = "gpt",
	.part_boot = 1,
	.part_root_a = 2,
	.part_root_b = 4,
	.part_games = 5,
	.helpers = DEV_HELPER_PORTKEYS | DEV_HELPER_ZYHOME | DEV_HELPER_UPDATE | DEV_HELPER_TESTS |
	           DEV_HELPER_P2D | DEV_HELPER_PORTS | DEV_HELPER_BTPLAYER | DEV_HELPER_BTALSA | DEV_HELPER_SPPAD | DEV_HELPER_P8FX,
	/* sppad's gain for each direction, on its socket (tools/sppad.h) */
	.sticks = "sppad",
	/* Its 720x1280 panel, turned: Diatom's surface is 1280x720, as the
	 * Smart Pro's */
	.shaderdemo = "1280x720",
};
