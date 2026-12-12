/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R46H_INPUT_H
#define ZYPEROS_R46H_INPUT_H

/* The R46H's controls as its board sends them: the R36H's, which are the
 * R36S's (r36s_input.h, the same tree on the same pins) but FN's code,
 * BTN_MODE, which no key on either case sends. Both of its boards' stock
 * trees (HL-R46H-V20 2025-09-09, HL-R46H-V22 2026-03-12) have the R36S's
 * keys on the R36S's pins, code for code, FN's pin (gpio2 PA4, F5 there)
 * with no key on it. Its sticks are the R36S's, on the same ADC.
 * tools/devices-check.c holds this to the R36H's table. */
#include "r36h_input.h"

#define R46H_KEYS       R36H_KEYS
#define R46H_STICK_DEAD R36H_STICK_DEAD
#define R46H_INPUT      R36H_INPUT
/* r36s_Gamepad as SDL knows it, the R36S's and the R36H's: the same tree */
#define R46H_SDL_PAD    R36H_SDL_PAD

#endif
