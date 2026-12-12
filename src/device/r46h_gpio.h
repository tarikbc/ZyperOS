/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R46H_GPIO_H
#define ZYPEROS_R46H_GPIO_H

/* The R46H's GPIO lines (src/device/devgpio.h): the R36S's tree's, which it
 * boots (r36s_gpio.h), with no key on FN's pin, as the R36H's, and its
 * motor's line, which its board's overlay gives the joypad (rumble-gpios,
 * plastron's board/r36s/overlays/board-r46h.dts and board-r46hv22.dts): on
 * board HL-R46H-V20 GPIO2_C5, on HL-R46H-V22 GPIO0_A0, each as its stock
 * tree has it, active high. */
#include "r36s_gpio.h"

#define R46H_FN_LINE \
	{  68, "gpio2 PA4", "BTN_FN (no key)", DEV_GPIO_OTHER, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_NONE }

static const dev_gpio R46H_GPIO[] = {
	R36S_GPIO_BEFORE_FN,
	R46H_FN_LINE,
	R36S_GPIO_AFTER_FN,
	{  85, "gpio2 PC5", "motor (rumble-gpios)", DEV_GPIO_POWER, true, false, DEV_PULL_NONE, "rocknix-singleadc-joypad", IN_NONE },
};

/* Board HL-R46H-V22's: its motor on GPIO0_A0 */
static const dev_gpio R46H_V22_GPIO[] = {
	R36S_GPIO_BEFORE_FN,
	R46H_FN_LINE,
	R36S_GPIO_AFTER_FN,
	{   0, "gpio0 PA0", "motor (rumble-gpios)", DEV_GPIO_POWER, true, false, DEV_PULL_NONE, "rocknix-singleadc-joypad", IN_NONE },
};

#endif
