/* The d-pad as the left analog stick: the rule is in stick.h. */
#include "stick.h"

#include <stdlib.h>
#include <string.h>

#define SEL  DIATOM_BIT(DIATOM_BTN_SELECT)
#define MENU DIATOM_BIT(DIATOM_BTN_MENU)

void stick_reset(stick *s)
{
	memset(s, 0, sizeof *s);
}

bool stick_turn(stick *s, uint32_t held, uint32_t was)
{
	const uint32_t pressed = held & ~was;
	/* What else went down: a face button (a C button under SELECT), a
	 * shoulder (a hotkey under SELECT), START */
	const uint32_t others = pressed & ~(SEL | MENU | STICK_DPAD);

	if (!(held & SEL)) {
		s->armed = s->dpad = false;
		return false;
	}
	if (pressed & SEL) {
		/* A direction held from before SELECT is a run, not a D-pad press */
		s->armed = !(was & STICK_DPAD);
		s->dpad = false;
	}
	if (s->armed) {
		if (others) s->armed = false;
		else if (pressed & STICK_DPAD) {
			s->dpad = true;
			s->armed = false;
		}
	}
	return s->dpad;
}

void stick_axes(uint32_t held, int16_t *x, int16_t *y)
{
	int dx = ((held & DIATOM_BIT(DIATOM_BTN_RIGHT)) ? 1 : 0) -
	         ((held & DIATOM_BIT(DIATOM_BTN_LEFT))  ? 1 : 0);
	int dy = ((held & DIATOM_BIT(DIATOM_BTN_DOWN))  ? 1 : 0) -
	         ((held & DIATOM_BIT(DIATOM_BTN_UP))    ? 1 : 0);
	int16_t m = (dx && dy) ? STICK_DIAG : STICK_FULL;

	*x = (int16_t)(dx * m);
	*y = (int16_t)(dy * m);
}

/* One axis's way, `a` along it and `other` across: -1, 0 or 1. `neg` and `pos`
 * are its two bits, to know which one was held */
static int stick_way(int a, int other, uint32_t was, uint32_t neg, uint32_t pos)
{
	const uint32_t bit = a < 0 ? neg : pos;
	long line = (long)abs(other) * STICKPAD_DIAG_PERMILLE;

	if (a == 0) return 0;
	if (was & bit) line = line * STICKPAD_KEEP_PCT / 100;
	return (long)abs(a) * 1000 >= line ? (a < 0 ? -1 : 1) : 0;
}

/* How far (x, y) is from the middle against `pct` of `max`, by the distance,
 * so a diagonal is as far out as a straight push, as on a round gate:
 * below 0 inside the line, 0 on it, above 0 past it */
static int stick_vs(int x, int y, int max, int pct)
{
	const long long line = (long long)(max * pct / 100), d = (long long)x * x + (long long)y * y;

	return d < line * line ? -1 : d > line * line;
}

uint32_t stick_dpad_of(uint32_t was, int x, int y, int max)
{
	uint32_t held = 0;
	int wx, wy;

	if (max <= 0) return 0;
	/* Held past half the way; and what was held, down to a third */
	if (stick_vs(x, y, max, STICKPAD_ON_PCT) <= 0 &&
	    !((was & STICK_DPAD) && stick_vs(x, y, max, STICKPAD_OFF_PCT) >= 0))
		return 0;
	wx = stick_way(x, y, was, DIATOM_BIT(DIATOM_BTN_LEFT), DIATOM_BIT(DIATOM_BTN_RIGHT));
	wy = stick_way(y, x, was, DIATOM_BIT(DIATOM_BTN_UP), DIATOM_BIT(DIATOM_BTN_DOWN));
	if (wx < 0) held |= DIATOM_BIT(DIATOM_BTN_LEFT);
	if (wx > 0) held |= DIATOM_BIT(DIATOM_BTN_RIGHT);
	if (wy < 0) held |= DIATOM_BIT(DIATOM_BTN_UP);
	if (wy > 0) held |= DIATOM_BIT(DIATOM_BTN_DOWN);
	return held;
}
