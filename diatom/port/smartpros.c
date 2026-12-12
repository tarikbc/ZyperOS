/* SPDX-License-Identifier: GPL-3.0-only */
/* Diatom's TrimUI Smart Pro S port: the GKD Pixel 2's (port/pixel2.c), whose
 * KMS, GBM, EGL and GLES path it shares on the A523's sunxi-drm and ARM's
 * Mali-G57 driver, with its own keys and sticks (the launcher's table,
 * ZyperOS's src/device/smartpros_input.h), its jack, no DMC ceiling (its DDR
 * has no devfreq in its kernel), and its levels: the launcher's own
 * (src/device/smartpros_levels.h), the same numbers on both sides, as the
 * Pixel 2's file says. Not yet run on a Smart Pro S. */
#define RK_PORT          "smartpros"
#include "../../src/device/smartpros_input.h"
#define RK_KEYS          SMARTPROS_KEYS
#define RK_STICKS        1
#define RK_DMC           0
#define RK_JACK          1

#define RK_LEVELS        1
#define SPK_ATT_TOP      0
#define SPK_ATT_BOTTOM   31
#define HP_ATT_TOP       4
#define HP_ATT_BOTTOM    61
#define RK_GAIN_CTL      "DAC Volume"
#define RK_GAIN_RAW_MAX  63
#define RK_BACKLIGHT     "/sys/class/backlight/backlight0/brightness"
#define RK_BRIGHT_LADDER { 17, 22, 28, 36, 46, 58, 74, 95, 122, 156, 199, 255 }

#include "pixel2.c"
