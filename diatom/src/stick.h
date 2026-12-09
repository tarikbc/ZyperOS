/* The d-pad as the left analog stick, for a system its games play with a
 * stick (RUN stick=dpad): the Nintendo 64's.
 *
 * Mupen64Plus-Next reads the N64's stick from libretro's left analog stick
 * and its D-pad from the joypad's, and a game like Super Mario 64 or Mario
 * Kart 64 moves only with the stick: on a handheld with no sticks (the GKD
 * Pixel 2) the d-pad reached the N64's D-pad and the game ignored it. So, in
 * this mode, the d-pad is the stick, at full deflection, and the core sees no
 * D-pad. RetroArch's "analog_dpad_mode = left analog" does the same, which is
 * what ROCKNIX and Knulli set for the N64.
 *
 * The N64's own D-pad stays in reach, for the few games that use it:
 *
 *   SELECT held, then the d-pad: the N64's D-pad, until SELECT is let go.
 *   A d-pad direction already held when SELECT goes down stays the stick,
 *   and so does the d-pad after a face button under the same SELECT: SELECT
 *   and a face button are the C buttons (map|N64), and turning the camera
 *   while running must not stop the run.
 *
 * Pure: no clock and no port, so test/stick_test.c drives it poll by poll,
 * as chord.h is driven. */
#ifndef DIATOM_STICK_H
#define DIATOM_STICK_H

#include <stdbool.h>
#include <stdint.h>

#include "diatom_port.h"

#define STICK_DPAD (DIATOM_BIT(DIATOM_BTN_UP) | DIATOM_BIT(DIATOM_BTN_DOWN) | \
                    DIATOM_BIT(DIATOM_BTN_LEFT) | DIATOM_BIT(DIATOM_BTN_RIGHT))

/* Full deflection, libretro's range (-0x8000..0x7fff), and a diagonal's share
 * of it on each axis: 0x7fff / sqrt(2), so a diagonal is as far from the
 * middle as a straight push, as on a round gate. Mupen64Plus-Next turns the
 * stick into polar form and scales the radius (its astick-deadzone and
 * -sensitivity), so a diagonal at 0x7fff on both axes would be 41% longer
 * than a straight push, past the N64's own range. */
#define STICK_FULL 0x7fff
#define STICK_DIAG 23170

typedef struct {
	bool armed;     /* SELECT is down, and nothing but SELECT has gone down */
	bool dpad;      /* the d-pad is the N64's D-pad until SELECT is let go */
} stick;

void stick_reset(stick *s);

/* One poll: `held` is the pad now, `was` at the last poll. True while the
 * d-pad is the game's D-pad (the SELECT rule above), false while it is the
 * stick. MENU is Diatom's and counts as no button. */
bool stick_turn(stick *s, uint32_t held, uint32_t was);

/* The stick for the d-pad in `held`: x right, y down, as libretro has them.
 * Opposite directions held together cancel. */
void stick_axes(uint32_t held, int16_t *x, int16_t *y);

/* The other way round: the handheld's left stick as the d-pad (RUN
 * lstick=dpad), for a system whose controllers had a d-pad and no stick (the
 * NES's, the Game Boy's, PICO-8's: config/systems.cfg's pad| lines say
 * which). The d-pad itself still works, and the core still sees the stick as
 * its left analog stick, which such a core reads for nothing or for a
 * pointer of its own (fake08's mouse).
 *
 * As the launcher reads the stick on its own screens (ZyperOS's
 * src/stickpad.h, whose numbers these are; tools/stickpad-check.c holds the
 * two the same): the port takes the stick's dead middle out first, the
 * launcher's own (diatom_port_input_lstick), then a direction is held from
 * half the way to the edge and let go under a third, so a stick resting near
 * the line does not flutter. In eight ways, where the launcher's lists take
 * one axis at a time: a game's d-pad has diagonals. So the way out is the
 * stick's distance from the middle, which for a straight push is the
 * launcher's own measure, and a diagonal is as far out as a straight push. Each axis is held while
 * it is at least tan(22.5 degrees) of the other, so each of the eight takes
 * an equal eighth of the circle; one already held stays held down to 80% of
 * that line, as the launcher keeps its axis, so a stick pushed exactly
 * between a straight way and a diagonal does not flip between them. */
#define STICKPAD_ON_PCT        50
#define STICKPAD_OFF_PCT       33
#define STICKPAD_KEEP_PCT      80
#define STICKPAD_DIAG_PERMILLE 414   /* tan(22.5 degrees), in thousandths */

/* The d-pad the stick at (x, y) holds, of -max..max with + right and down;
 * `was` is what it held at the last poll (only its d-pad counts). A d-pad
 * mask of STICK_DPAD's bits: never two opposite ways. */
uint32_t stick_dpad_of(uint32_t was, int x, int y, int max);

#endif
