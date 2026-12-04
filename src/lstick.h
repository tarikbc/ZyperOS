/* SPDX-License-Identifier: GPL-3.0-only */
/* Left Stick as D-pad (MENU > System): in a game of a system whose own
 * controllers had a d-pad and no stick, the handheld's left stick moves as
 * the d-pad too, and the d-pad still works.
 *
 * My ask on my R36S, 2026-12-03: PICO-8 worked there, but nothing let the
 * left stick act as the d-pad, on PICO-8 or on the other systems made for
 * a d-pad alone, and it should be on by default. So it is On from the
 * start, my call over DESIGN.md's rule that a new setting starts as things
 * were.
 *
 * Which systems: config/systems.cfg's `lstick|tag|dpad` lines, which say why
 * each is there and why the others (the N64's, the PlayStation's, the
 * PSP's...) are not: their games read the stick as a stick, and keep it.
 * How the stick moves: Diatom's src/stick.h (stick_dpad_of), with the
 * launcher's own lines (src/stickpad.h), sent with RUN as lstick=dpad. Your
 * own PICO-8 (Lexaloffle's, run:ZyperOS/pico8/PICO-8.sh) is no Diatom
 * game: the same setting gives the stick to its SDL mapping line as the
 * left stick, which PICO-8 reads as its directions (src/p8pad.h).
 *
 * Only on a handheld with a left stick (the R36S, the Smart Pro): on the
 * Pixel 2 and the Brick there is no row, and nothing is sent.
 *
 * One setting for the handheld, in its database (LSTICK_KEY, "off" for Off,
 * anything else or nothing On), read once as the launcher starts
 * (lstick_load, src/sysmenu_screen.c) and set by the row. Plain C, no SDL and
 * no database here, so tools/lstick-check.c links it. */
#ifndef ZYPEROS_LSTICK_H
#define ZYPEROS_LSTICK_H

#include <stdbool.h>

#include "config.h"
#include "device/profile.h"

#define LSTICK_KEY "lstick.dpad"

/* The setting as the launcher holds it: On until set otherwise */
bool lstick_on(void);
void lstick_set(bool on);

/* The handheld has a left stick for the setting to move: no row, and
 * nothing sent, where it has none */
bool lstick_here(const device_profile *p);

/* The RUN key for a game of `s` (config.h's lstick_dpad): "lstick=dpad"
 * when its controllers had no stick, the handheld has a left stick (`here`)
 * and the setting is `on`; "" otherwise, so a system with a stick keeps it
 * and Diatom hears nothing new. */
const char *lstick_run_key(const system_cfg *s, bool here, bool on);

#endif
