/* SPDX-License-Identifier: GPL-3.0-only */
/* The R36S's hardware as portkeys drives it (tools/pkdev.h): the GKD Pixel
 * 2's (tools/pkdev_pixel2.c), whose RK817, backlight and gauge it shares, as
 * the launcher drives it (src/device/r36s.c, pixel2.c with these said
 * first):
 *
 * - its levels, src/device/r36s_levels.h's: the speaker's window topped where
 *   my V21 began to distort, the jack's at the stock kernel's ceiling,
 *   and the Pixel 2's backlight rungs;
 * - no jack read (RK_JACK 0 there): its line reads the same with headphones
 *   in and with none, so the volume stays on the speaker's window, as on the
 *   home and in a Diatom game;
 * - its charger, the DC port, on a GPIO of its own that plastron's tree
 *   makes a gpio-charger, dc-charger (RK_DC_ONLINE there): the RK817's own
 *   input never sees it, so charging is either input's. */
#define PKDEV_LEVELS_H   "device/r36s_levels.h"
#define PKDEV_JACK       0
#define PKDEV_DC_ONLINE  "/sys/class/power_supply/dc-charger/online"

#include "pkdev_pixel2.c"
