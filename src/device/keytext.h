/* SPDX-License-Identifier: GPL-3.0-only */
/* src/device/keytext.h: a keyboard's keys while the on-screen keyboard takes
 * its text (src/device/brick.c, on SDL's events: a keyboard on the Brick's
 * port, the Simulator's, the computer's in desk mode), beside
 * src/device/keymap.h's one map for its buttons. A file of its own, as
 * tools/keymap-check.py holds every key of keymap.h's to the Simulator's and
 * Diatom's window. */
#ifndef ZYPEROS_KEYTEXT_H
#define ZYPEROS_KEYTEXT_H

#include <SDL.h>

#include "../inbutton.h"

/* A keyboard's key while the on-screen keyboard takes its text (platform.h's
 * plat_text): its letters, digits and symbols are text then and no button,
 * or typing "x" would press A. Left and Right move the cursor in the field,
 * as L1 and R1 do there; Enter is START (done), Backspace B (delete), Escape
 * MENU (cancel). */
static inline in_button keymap_text_button(SDL_Scancode sc)
{
	switch (sc) {
	case SDL_SCANCODE_LEFT:         return IN_L1;
	case SDL_SCANCODE_RIGHT:        return IN_R1;
	case SDL_SCANCODE_RETURN:
	case SDL_SCANCODE_KP_ENTER:     return IN_START;
	case SDL_SCANCODE_BACKSPACE:    return IN_BACK;
	case SDL_SCANCODE_ESCAPE:       return IN_MENU;
	default:                        return IN_NONE;
	}
}

#endif
