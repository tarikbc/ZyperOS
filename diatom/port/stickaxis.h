/* One stick axis in libretro's range, from the evdev numbers the pad reports.
 *
 * The rule the launcher measures a stick by (its src/stickpad.c,
 * stickpad_centred): the middle is halfway between min and max, `dead` of it
 * each side reads 0, and the rest is stretched to the ends. A port reads its
 * sticks for the core and for the left stick as the d-pad here, and asks the
 * same function whether a hand is on one (Auto Off): an axis that reads 0 is
 * inside the dead middle, any other is a push. tools/lstick-check.c holds the
 * two the same.
 *
 * No SDL and no device, so that check can include it. */
#ifndef DIATOM_STICKAXIS_H
#define DIATOM_STICKAXIS_H

#include <stdint.h>

static inline int16_t stick_axis_of(int value, int min, int max, int dead)
{
	const long mid = ((long)min + max) / 2;
	const long half = ((long)max - min) / 2;
	long v = (long)value - mid, room;

	if (dead < 0) dead = 0;
	room = half - dead;
	if (v > -dead && v < dead) return 0;
	if (room <= 0) return 0;
	v = v > 0 ? v - dead : v + dead;
	v = v * 0x7fff / room;
	return (int16_t)(v > 0x7fff ? 0x7fff : v < -0x7fff ? -0x7fff : v);
}

#endif
