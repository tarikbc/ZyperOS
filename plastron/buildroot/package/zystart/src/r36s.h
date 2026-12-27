/* SPDX-License-Identifier: GPL-3.0-only
 * The R36S's facts for zystart.c: the same words that launch.sh and the
 * R36S's device.sh (sd/r36s/device.sh) give the launcher; zystart-check
 * compares them. */
#define DEV "r36s"
#define CARD_DISK "mmcblk0"
#define CARD_PART CARD_DISK "p"
#define CARD_MAJOR 179
#define GAMES_PART 3
/* The RK817, on the first I2C bus: why it went on, and why off before that */
#define CHIP_BUS "/dev/i2c-0"
#define CHIP_ADDR 0x20
#define CHIP_ON 0xf5
#define CHIP_OFF 0xf6
#define SATURATION "/sys/devices/platform/ff460000.vop/saturation"
#define FIRST_LIGHT "160"
static const char *const dev_words[][2] = {
	{ "ZYPEROS_SDL_PAD", "19003982010000008811000088010000,r36s_Gamepad," },
	{ "ZYPEROS_SDL_PAD_CRC", "8239" },
	{ "ZYPEROS_SDL_PAD_DPAD", "13" },
	{ "ZYPEROS_SDL_PAD_A", "1" },
};
