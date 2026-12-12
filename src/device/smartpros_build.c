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
 * system's start script. Its payload carries System Update and Home (HOME,
 * or MENU+START held, tools/zyhome.c); ports, Player 2 and the rest come
 * when each is tried on a Smart Pro S. */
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
	.helpers = DEV_HELPER_ZYHOME | DEV_HELPER_UPDATE | DEV_HELPER_SPPAD,
	/* sppad's gain for each direction, on its socket (tools/sppad.h) */
	.sticks = "sppad",
	/* Its 720x1280 panel, turned: Diatom's surface is 1280x720, as the
	 * Smart Pro's */
	.shaderdemo = "1280x720",
};
