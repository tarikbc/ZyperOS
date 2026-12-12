/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_G350_GPIO_H
#define ZYPEROS_G350_GPIO_H

/* The BatleXP G350's GPIO lines (src/device/devgpio.h), as plastron's
 * board/g350/dts names them: rk3326-batlexp-g350.dts's joypad keys
 * (btn-pins, each pulled up, active low; their labels are
 * retrogame_joypad_s2_f1.dtsi's, which begin "GPIO ", left out here) and
 * the sticks' ADC mux, the r36s board's rk3326-gameconsole-r3xs.dtsi's
 * volume keys, jack line (pulled down, active high) and panel reset, and
 * rk3326-batlexp-g350-zyperos.dts's own: the green light, the DC port's
 * charger line and the motor's hog before PWM0 takes the pin. */
#include "devgpio.h"

static const dev_gpio G350_GPIO[] = {
	{  44, "gpio1 PB4", "DPAD-UP",     DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_UP },
	{  45, "gpio1 PB5", "DPAD-DOWN",   DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_DOWN },
	{  46, "gpio1 PB6", "DPAD-LEFT",   DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_LEFT },
	{  47, "gpio1 PB7", "DPAD-RIGHT",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_RIGHT },
	{  34, "gpio1 PA2", "BTN-A",       DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_ACCEPT },
	{  37, "gpio1 PA5", "BTN-B",       DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_BACK },
	{  39, "gpio1 PA7", "BTN-X",       DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_X },
	{  38, "gpio1 PA6", "BTN-Y",       DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_Y },
	{  70, "gpio2 PA6", "BTN_TL",      DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_L1 },
	{  71, "gpio2 PA7", "BTN_TR",      DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_R1 },
	{ 106, "gpio3 PB2", "BTN_TL2",     DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_L2 },
	{ 111, "gpio3 PB7", "BTN_TR2",     DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_R2 },
	{ 105, "gpio3 PB1", "BTN_SELECT",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_SELECT },
	{ 108, "gpio3 PB4", "BTN_START",   DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_START },
	{ 117, "gpio3 PC5", "BTN_F",       DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_MENU },
	{  66, "gpio2 PA2", "BTN_THUMBL",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_L3 },
	{  67, "gpio2 PA3", "BTN_THUMBR",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_R3 },
	{  64, "gpio2 PA0", "VOLUMEUP",    DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "gpio-keys", IN_VOLUP },
	{  65, "gpio2 PA1", "VOLUMEDOWN",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "gpio-keys", IN_VOLDN },
	{  11, "gpio0 PB3", "dc-charger",  DEV_GPIO_POWER, false, false, DEV_PULL_NONE, "gpio-charger", IN_NONE },
	{  15, "gpio0 PB7", "rumble-off",  DEV_GPIO_POWER, true, false, DEV_PULL_NONE, "a hog, then PWM0", IN_NONE },
	{  77, "gpio2 PB5", "power (green)", DEV_GPIO_LIGHTS, true, true, DEV_PULL_NONE, "gpio-leds", IN_NONE },
	{  86, "gpio2 PC6", "hp-det",      DEV_GPIO_OTHER, false, false, DEV_PULL_DOWN, "simple-audio-card", IN_NONE },
	{   3, "gpio0 PA3", "sdmmc cd",    DEV_GPIO_OTHER, false, true, DEV_PULL_NONE, "sdmmc", IN_NONE },
	{ 104, "gpio3 PB0", "amux-a",      DEV_GPIO_OTHER, true, true, DEV_PULL_NONE, "rocknix-singleadc-joypad", IN_NONE },
	{ 107, "gpio3 PB3", "amux-b",      DEV_GPIO_OTHER, true, true, DEV_PULL_NONE, "rocknix-singleadc-joypad", IN_NONE },
	{ 109, "gpio3 PB5", "amux-en",     DEV_GPIO_OTHER, true, true, DEV_PULL_NONE, "rocknix-singleadc-joypad", IN_NONE },
	{ 112, "gpio3 PC0", "panel reset", DEV_GPIO_OTHER, true, true, DEV_PULL_NONE, "panel", IN_NONE },
};

#endif
