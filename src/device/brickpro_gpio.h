/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_BRICKPRO_GPIO_H
#define ZYPEROS_BRICKPRO_GPIO_H

/* The TrimUI Brick Pro's GPIO lines (src/device/devgpio.h), as plastron's
 * board/brick/dts/sun50iw10p1-trimui-brickpro.dts names them over the
 * Brick's tree, which it includes (Allwinner's six cells: port, pin,
 * function, pull, drive, data):
 *   - its keys, &brick_pad's key-gpios with key-names and linux,codes at the
 *     same places: each pin an input pulled up, which its button pulls low
 *     (kernel patch 0057); L1 and L2 trade the Brick's pins, SELECT, START,
 *     MENU, F1 and F2 are on PH13, PH14, PH12, PH15 and PH16, and L3, R3
 *     and HOME are its own (PE7, PE8, PH18). PH12 to PH14 are also the
 *     AXP2202's detect lines in the Brick's tree it includes; here, as on
 *     the Brick, the buttons are what is wired there;
 *   - PD11, the sticks' 5 V (vcc-5v-sticks, a fixed regulator always on:
 *     TrimUI's start script drives GPIO 107 high before its pad reads
 *     them); its LED controller has no led_power_gpio here, so the lights
 *     need nothing from it (plat_lights_power leaves it alone);
 *   - PH11, the panel's backlight enable (lcd_bl_en; the Brick's PH18 is
 *     HOME here);
 * and the Brick's own on the same pins: its USB ID line, motor, speaker's
 * amplifier, card detect, panel line and side switch. */
#include "brick_gpio.h"

#define BRICKPRO_KEY(n, pin, name, b) { n, pin, name, DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "brick-pad", b }

static const dev_gpio BRICKPRO_GPIO[] = {
	BRICKPRO_KEY(108, "PD12", "A",           IN_ACCEPT),
	BRICKPRO_KEY(109, "PD13", "B",           IN_BACK),
	BRICKPRO_KEY(114, "PD18", "X",           IN_X),
	BRICKPRO_KEY(115, "PD19", "Y",           IN_Y),
	BRICKPRO_KEY( 34, "PB2",  "L1",          IN_L1),
	BRICKPRO_KEY(241, "PH17", "R1",          IN_R1),
	BRICKPRO_KEY( 36, "PB4",  "L2",          IN_L2),
	BRICKPRO_KEY( 37, "PB5",  "R2",          IN_R2),
	BRICKPRO_KEY(237, "PH13", "Select",      IN_SELECT),
	BRICKPRO_KEY(238, "PH14", "Start",       IN_START),
	BRICKPRO_KEY(236, "PH12", "Menu",        IN_MENU),
	BRICKPRO_KEY(239, "PH15", "F1",          IN_BRIGHTDN),
	BRICKPRO_KEY(240, "PH16", "F2",          IN_BRIGHTUP),
	BRICKPRO_KEY(113, "PD17", "Up",          IN_UP),
	BRICKPRO_KEY(110, "PD14", "Down",        IN_DOWN),
	BRICKPRO_KEY(111, "PD15", "Left",        IN_LEFT),
	BRICKPRO_KEY(112, "PD16", "Right",       IN_RIGHT),
	BRICKPRO_KEY(116, "PD20", "Volume down", IN_VOLDN),
	BRICKPRO_KEY(117, "PD21", "Volume up",   IN_VOLUP),
	BRICKPRO_KEY(135, "PE7",  "L3",          IN_L3),
	BRICKPRO_KEY(136, "PE8",  "R3",          IN_R3),
	BRICKPRO_KEY(242, "PH18", "Home",        IN_HOME),
	{ 107, "PD11", "vcc-5v-sticks", DEV_GPIO_POWER, true, false, DEV_PULL_NONE, "reg-fixed-voltage", IN_NONE },
	{ 235, "PH11", "lcd_bl_en",     DEV_GPIO_OTHER, true, false, DEV_PULL_NONE, "sunxi lcd", IN_NONE },
	BRICK_GPIO_COMMON,
	{ 243, "PH19", "mute switch",   DEV_GPIO_OTHER, false, false, DEV_PULL_NONE, "sysfs, exported", IN_NONE },
};

#endif
