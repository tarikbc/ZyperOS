/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36ULTRAX_INPUT_H
#define ZYPEROS_R36ULTRAX_INPUT_H

/* The R36 Ultra X's controls as its tree sends them: the R36S's
 * (r36s_input.h). It boots the clone boards' tree, whose joypad has the
 * R36S's name, numbers and codes on its own board's pins (r36ultrax_gpio.h),
 * its FN BTN_MODE among them; its volume keys are the tree's adc-keys, with
 * the R36S's two codes. */
#include "r36s_input.h"

#define R36ULTRAX_INPUT   R36S_INPUT
/* r36s_Gamepad as SDL knows it, the R36S's: the same driver and numbers */
#define R36ULTRAX_SDL_PAD R36S_SDL_PAD

#endif
