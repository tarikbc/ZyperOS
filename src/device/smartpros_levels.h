/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SMARTPROS_LEVELS_H
#define ZYPEROS_SMARTPROS_LEVELS_H

/* The TrimUI Smart Pro S's levels (src/device/pixel2.c's RK_LEVELS_H), for
 * its A523's own codec (Allwinner's sun55iw3 codec in its 5.15 BSP,
 * snd_sun55iw3_codec.c) and its pwm-backlight. Nothing here is set by ear on
 * a unit yet: the windows are the Pixel 2's, in dB, on this codec's steps.
 *
 * The level is "DAC Volume", the codec's digital gain for both channels:
 * 0 to 63, 1.16 dB a step, 63 at -1.16 dB and 0 at -74.24 dB (its TLV:
 * -7424, 116). Level 0 writes 0, the cut, as on the Pixel 2. The speaker is
 * the codec's line out into the amplifier (PH6), the headphones its HPOUT;
 * their analog gains are set once by the system at each start (plastron's
 * board/smartpros init, LINEOUT Gain and HPOUT Gain as TrimUI's start script
 * sets them), never by a level. */
#include "../audioout.h"

#define SPK_ATT_TOP    0      /* 0 dB at level 20 */
#define SPK_ATT_BOTTOM 31     /* 36 dB under it at level 0, the Pixel 2's 97 x 0.375 dB */
#define HP_ATT_TOP     4      /* 4.6 dB, the Pixel 2's 11 x 0.375 dB */
#define HP_ATT_BOTTOM  61     /* 70.8 dB, the Pixel 2's 188 x 0.375 dB */

#define GAIN_CTL      "DAC Volume"
#define GAIN_RAW_MAX  63
#define VOL_MAX       20     /* PLAT_VOL_MAX: 21 positions, 0..20 */

/* A USB-C DAC's software volume, as on the Pixel 2 (src/device/rk817_levels.h
 * says how it is made and why its window): alsa-lib's, not the codec's */
#define USB_CTL        "USB Playback Volume"
#define USB_RAW_MAX    255
#define USB_DB_MIN     (-9562)   /* hundredths of a dB, as alsa-lib rounds -95.625 */
#define USB_DB_STEP    37        /* and 0.375 */
#define USB_ATT_TOP    11
#define USB_ATT_BOTTOM 188

/* Its pwm-backlight, backlight0 in its device tree (TrimUI's name), 0 to 255
 * with 256 levels one to one */
#define BACKLIGHT       "/sys/class/backlight/backlight0/brightness"
#define BACKLIGHT_POWER "/sys/class/backlight/backlight0/bl_power"

static inline long px2_gain_raw(int v, int headphones)
{
	return v == 0 ? 0
	     : GAIN_RAW_MAX - aout_level_to_raw(v, VOL_MAX,
	                                        headphones ? HP_ATT_TOP : SPK_ATT_TOP,
	                                        headphones ? HP_ATT_BOTTOM : SPK_ATT_BOTTOM);
}

static inline long px2_usb_raw(int v)
{
	return v == 0 ? 0
	     : USB_RAW_MAX - aout_level_to_raw(v, VOL_MAX, USB_ATT_TOP, USB_ATT_BOTTOM);
}

/* The backlight's rungs: equal ratios from 17 to 255, as brightness is seen
 * in ratios, with no rung under 17, as the display's gamma table is not used
 * to dim further here (its DRM driver's gamma is not tried). 17 to 255 are
 * the Pixel 2's rungs of 1.0.5. Where the panel goes black is not measured on
 * a Smart Pro S. */
static const unsigned char bright_ladder[] __attribute__((unused)) = {
	17, 22, 28, 36, 46, 58, 74, 95, 122, 156, 199, 255
};
#define BRIGHT_MAX ((int)(sizeof bright_ladder / sizeof bright_ladder[0]) - 1)

#endif
