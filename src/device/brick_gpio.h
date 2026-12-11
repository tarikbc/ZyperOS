/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_BRICK_GPIO_H
#define ZYPEROS_BRICK_GPIO_H

/* The TrimUI Brick's and Smart Pro's GPIO lines (src/device/devgpio.h), as
 * plastron's board/brick/dts/sun50iw10p1-trimui-brick.dts and board/
 * smartpro/dts/sun50iw10p1-trimui-smartpro.dts name them (the same lines in
 * both; Allwinner's six cells: port, pin, function, pull, drive, data): the
 * AXP2202's VBUS and DC detect lines and its USB ID line, the speaker's
 * amplifier, the LEDs' 5 V (led_power_gpio, PD11), the panel's line and the
 * card's detect. Their buttons are no GPIO. Two more the tree does not
 * name: the motor, PH3, which TrimUI's kernel drives on the BLDO3 rail and
 * Diatom's port runs as a duty cycle (diatom/port/brick_motor.h), and the
 * Brick's side switch, PH19, exported and read by src/device/brick.c. */
#include "devgpio.h"

#define BRICK_GPIO_COMMON \
	{ 237, "PH13", "pmu_vbus_det",  DEV_GPIO_POWER, false, false, DEV_PULL_NONE, "axp2202", IN_NONE }, \
	{ 238, "PH14", "pmu_acin_det",  DEV_GPIO_POWER, false, false, DEV_PULL_NONE, "axp2202", IN_NONE }, \
	{ 236, "PH12", "pmu_acin_usbid_drv", DEV_GPIO_POWER, false, false, DEV_PULL_NONE, "axp2202", IN_NONE }, \
	{ 232, "PH8",  "usb_id_gpio",   DEV_GPIO_POWER, false, false, DEV_PULL_NONE, "sunxi usbc", IN_NONE }, \
	{ 227, "PH3",  "motor",         DEV_GPIO_POWER, true, false, DEV_PULL_NONE, "none: no node names it", IN_NONE }, \
	{ 107, "PD11", "led_power_gpio (5 V)", DEV_GPIO_LIGHTS, true, false, DEV_PULL_NONE, "sunxi-leds", IN_NONE }, \
	{ 230, "PH6",  "gpio-spk",      DEV_GPIO_OTHER, true, false, DEV_PULL_UP, "sunxi codec", IN_NONE }, \
	{ 166, "PF6",  "sdc0 cd",       DEV_GPIO_OTHER, false, true, DEV_PULL_UP, "sunxi-mmc", IN_NONE }, \
	{ 118, "PD22", "lcd_gpio_0",    DEV_GPIO_OTHER, true, false, DEV_PULL_NONE, "sunxi lcd", IN_NONE }

static const dev_gpio BRICK_GPIO[] = {
	BRICK_GPIO_COMMON,
	{ 243, "PH19", "mute switch",   DEV_GPIO_OTHER, false, false, DEV_PULL_NONE, "sysfs, exported", IN_NONE },
};

static const dev_gpio SMARTPRO_GPIO[] = {
	BRICK_GPIO_COMMON,
};

#endif
