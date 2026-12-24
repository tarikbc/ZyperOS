/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36ULTRAX_GPIO_H
#define ZYPEROS_R36ULTRAX_GPIO_H

/* The R36 Ultra X's GPIO lines (src/device/devgpio.h), as the tree it boots
 * names them: ROCKNIX's EE clone (rk3326-gameconsole-eeclone.dts), ZyperOS's
 * clone tree on it (rk3326-gameconsole-r36s-clone-zyperos.dts: the red light,
 * the DC port's charger line, the jack active high) and its board's overlay
 * (plastron's board/r36s/overlays/clone-ultrax.dts): FN, L2 and R2, the
 * sticks' ADC mux, the panel's reset and power, the speakers' amplifier and
 * its Wi-Fi chip's two lines. None is where the R36S has it but the jack's.
 * Its volume keys are on the ADC, and POWER is the RK817's own key, so
 * neither has a line; it has no second card slot. */
#include "devgpio.h"

static const dev_gpio R36ULTRAX_GPIO[] = {
	{ 118, "gpio3 PC6", "DPAD-UP",     DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_UP },
	{ 119, "gpio3 PC7", "DPAD-DOWN",   DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_DOWN },
	{ 116, "gpio3 PC4", "DPAD-LEFT",   DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_LEFT },
	{ 117, "gpio3 PC5", "DPAD-RIGHT",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_RIGHT },
	{ 112, "gpio3 PC0", "KEY BTN-A",   DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_ACCEPT },
	{ 113, "gpio3 PC1", "BTN-B",       DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_BACK },
	{ 114, "gpio3 PC2", "BTN-X",       DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_X },
	{ 115, "gpio3 PC3", "BTN-Y",       DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_Y },
	{ 109, "gpio3 PB5", "TOP-LEFT",    DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_L1 },
	{ 107, "gpio3 PB3", "TOP-RIGHT",   DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_R1 },
	{ 102, "gpio3 PA6", "TOP-LEFT2",   DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_L2 },
	{  96, "gpio3 PA0", "TOP-RIGHT2",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_R2 },
	{ 120, "gpio3 PD0", "BTN_SELECT",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_SELECT },
	{ 121, "gpio3 PD1", "BTN_START",   DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_START },
	{ 122, "gpio3 PD2", "BTN_FN",      DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_MENU },
	{  77, "gpio2 PB5", "BTN_THUMBL",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_L3 },
	{  78, "gpio2 PB6", "BTN_THUMBR",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_R3 },
	{ 101, "gpio3 PA5", "dc-charger",  DEV_GPIO_POWER, false, false, DEV_PULL_NONE, "gpio-charger", IN_NONE },
	{ 100, "gpio3 PA4", "vcc_host",    DEV_GPIO_POWER, true, false, DEV_PULL_NONE, "regulator-fixed", IN_NONE },
	{  17, "gpio0 PC1", "red:status",  DEV_GPIO_LIGHTS, true, false, DEV_PULL_NONE, "gpio-leds", IN_NONE },
	{  86, "gpio2 PC6", "hp-det",      DEV_GPIO_OTHER, false, false, DEV_PULL_UP, "simple-audio-card", IN_NONE },
	{ 103, "gpio3 PA7", "speaker amp", DEV_GPIO_OTHER, true, false, DEV_PULL_NONE, "simple-audio-amplifier", IN_NONE },
	{  80, "gpio2 PC0", "amux-a",      DEV_GPIO_OTHER, true, true, DEV_PULL_NONE, "rocknix-singleadc-joypad", IN_NONE },
	{  79, "gpio2 PB7", "amux-b",      DEV_GPIO_OTHER, true, true, DEV_PULL_NONE, "rocknix-singleadc-joypad", IN_NONE },
	{  75, "gpio2 PB3", "amux-en",     DEV_GPIO_OTHER, true, true, DEV_PULL_NONE, "rocknix-singleadc-joypad", IN_NONE },
	{ 123, "gpio3 PD3", "panel reset", DEV_GPIO_OTHER, true, true, DEV_PULL_NONE, "panel", IN_NONE },
	{  68, "gpio2 PA4", "vcc18_lcd0 (panel power)", DEV_GPIO_OTHER, true, false, DEV_PULL_NONE, "regulator-fixed", IN_NONE },
	{   2, "gpio0 PA2", "rk915 reset", DEV_GPIO_OTHER, true, true, DEV_PULL_NONE, "mmc-pwrseq-simple", IN_NONE },
	{   1, "gpio0 PA1", "rk915 host-wake", DEV_GPIO_OTHER, false, false, DEV_PULL_NONE, "rk915", IN_NONE },
	{   3, "gpio0 PA3", "sdmmc cd",    DEV_GPIO_OTHER, false, true, DEV_PULL_NONE, "sdmmc", IN_NONE },
};

#endif
