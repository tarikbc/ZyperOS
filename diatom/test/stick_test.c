/* The d-pad as the left analog stick (src/stick.h): the axes for each
 * direction, and the SELECT rule that keeps the N64's own D-pad in reach,
 * poll by poll. And the other way round, the left stick as the d-pad
 * (stick_dpad_of): its lines, its eight ways, and no flutter at a line.
 *
 * Offline and instant, like check-chord: it links src/stick.c and nothing
 * else. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "stick.h"

static int g_fail, g_pass;

static void ck(int cond, const char *what)
{
	if (cond) { g_pass++; return; }
	g_fail++;
	printf("  FAIL %s\n", what);
}

#define UP    DIATOM_BIT(DIATOM_BTN_UP)
#define DOWN  DIATOM_BIT(DIATOM_BTN_DOWN)
#define LEFT  DIATOM_BIT(DIATOM_BTN_LEFT)
#define RIGHT DIATOM_BIT(DIATOM_BTN_RIGHT)
#define SEL   DIATOM_BIT(DIATOM_BTN_SELECT)
#define A     DIATOM_BIT(DIATOM_BTN_A)
#define B     DIATOM_BIT(DIATOM_BTN_B)
#define R1    DIATOM_BIT(DIATOM_BTN_R1)
#define MENU  DIATOM_BIT(DIATOM_BTN_MENU)

#define MAXT 64
static bool dpad[MAXT];

/* `n` polls of the pad as `held` gives them, from a fresh stick */
static void run(const uint32_t *held, int n)
{
	stick s;
	uint32_t was = 0;
	int t;

	stick_reset(&s);
	for (t = 0; t < n; t++) {
		dpad[t] = stick_turn(&s, held[t], was);
		was = held[t];
	}
}

static void fill(uint32_t *h, int at, int n, uint32_t m)
{
	int i;

	for (i = 0; i < n; i++) h[at + i] |= m;
}

static void axes(void)
{
	int16_t x, y;
	double r;

	stick_axes(0, &x, &y);
	ck(x == 0 && y == 0, "nothing held: the stick in the middle");
	stick_axes(UP, &x, &y);
	ck(x == 0 && y == -STICK_FULL, "up: y full up");
	stick_axes(DOWN, &x, &y);
	ck(x == 0 && y == STICK_FULL, "down: y full down");
	stick_axes(LEFT, &x, &y);
	ck(x == -STICK_FULL && y == 0, "left: x full left");
	stick_axes(RIGHT, &x, &y);
	ck(x == STICK_FULL && y == 0, "right: x full right");
	stick_axes(UP | RIGHT, &x, &y);
	ck(x == STICK_DIAG && y == -STICK_DIAG, "up-right: both axes at the diagonal's share");
	r = sqrt((double)x * x + (double)y * y);
	ck(fabs(r - STICK_FULL) < 2.0, "a diagonal as far out as a straight push");
	stick_axes(DOWN | LEFT, &x, &y);
	ck(x == -STICK_DIAG && y == STICK_DIAG, "down-left");
	stick_axes(UP | DOWN, &x, &y);
	ck(x == 0 && y == 0, "up and down together cancel");
	stick_axes(LEFT | RIGHT | UP, &x, &y);
	ck(x == 0 && y == -STICK_FULL, "left and right cancel, up stays a straight push");
	stick_axes(A | B | SEL, &x, &y);
	ck(x == 0 && y == 0, "buttons that are not the d-pad move nothing");
}

static void select_rule(void)
{
	uint32_t h[MAXT];
	int t, k;

	/* The d-pad alone: the stick, always */
	memset(h, 0, sizeof h);
	fill(h, 2, 10, RIGHT);
	run(h, 14);
	for (t = 0, k = 0; t < 14; t++) k += dpad[t];
	ck(k == 0, "the d-pad alone is the stick");

	/* SELECT, then the d-pad: the D-pad until SELECT is let go */
	memset(h, 0, sizeof h);
	fill(h, 2, 10, SEL);
	fill(h, 4, 2, UP);
	fill(h, 8, 6, LEFT);            /* held past SELECT */
	run(h, 16);
	ck(!dpad[3], "SELECT alone: the d-pad is still the stick");
	ck(dpad[4] && dpad[5], "SELECT then up: the D-pad");
	ck(dpad[6] && dpad[7], "and still the D-pad between presses, SELECT held");
	ck(dpad[8] && dpad[11], "a second direction under the same SELECT: the D-pad");
	ck(!dpad[12] && !dpad[13], "SELECT let go: the stick again, the direction still held");

	/* SELECT and a direction in the same poll: the D-pad */
	memset(h, 0, sizeof h);
	fill(h, 2, 4, SEL | DOWN);
	run(h, 8);
	ck(dpad[2], "SELECT and down in one poll: the D-pad");

	/* Running, then SELECT and a face button: a C button, the run goes on */
	memset(h, 0, sizeof h);
	fill(h, 1, 20, RIGHT);
	fill(h, 5, 6, SEL);
	fill(h, 6, 2, B);
	run(h, 22);
	for (t = 0, k = 0; t < 22; t++) k += dpad[t];
	ck(k == 0, "a direction held before SELECT stays the stick");

	/* SELECT and a face button, then the d-pad: still the stick */
	memset(h, 0, sizeof h);
	fill(h, 2, 12, SEL);
	fill(h, 3, 8, A);
	fill(h, 5, 4, UP);
	run(h, 16);
	for (t = 0, k = 0; t < 16; t++) k += dpad[t];
	ck(k == 0, "the d-pad after a C button under the same SELECT is the stick");

	/* A hotkey first (SELECT+R1), then the d-pad: the stick */
	memset(h, 0, sizeof h);
	fill(h, 2, 10, SEL);
	fill(h, 3, 2, R1);
	fill(h, 6, 2, LEFT);
	run(h, 14);
	ck(!dpad[6], "the d-pad after a hotkey under the same SELECT is the stick");

	/* MENU is no button */
	memset(h, 0, sizeof h);
	fill(h, 2, 10, SEL);
	fill(h, 3, 2, MENU);
	fill(h, 6, 2, LEFT);
	run(h, 14);
	ck(dpad[6], "MENU under SELECT does not take the D-pad away");

	/* A new SELECT starts over */
	memset(h, 0, sizeof h);
	fill(h, 2, 4, SEL);
	fill(h, 3, 2, A);
	fill(h, 8, 4, SEL);
	fill(h, 9, 2, RIGHT);
	run(h, 14);
	ck(dpad[9], "a C button under one SELECT leaves the next one free");
}

/* The stick at `deg` degrees (0 right, 90 down, as libretro's y), `pct` of
 * the way out, after the stick held `was` */
#define LMAX 0x7fff
static uint32_t lstick_at(uint32_t was, double deg, int pct)
{
	const double r = LMAX * pct / 100.0, a = deg * M_PI / 180.0;

	return stick_dpad_of(was, (int)lround(r * cos(a)), (int)lround(r * sin(a)), LMAX);
}

static void lstick(void)
{
	static const struct { double deg; uint32_t way; const char *name; } eight[] = {
		{   0, RIGHT, "right" },        {  45, RIGHT | DOWN, "down-right" },
		{  90, DOWN, "down" },          { 135, DOWN | LEFT, "down-left" },
		{ 180, LEFT, "left" },          { 225, LEFT | UP, "up-left" },
		{ 270, UP, "up" },              { 315, UP | RIGHT, "up-right" },
	};
	char what[96];
	uint32_t w, was;
	int i, deg, n[16] = { 0 }, bad = 0, flips;

	ck(stick_dpad_of(0, 0, 0, LMAX) == 0, "the stick at rest holds nothing");
	ck(stick_dpad_of(0, LMAX, 0, 0) == 0, "no range: nothing");
	for (i = 0; i < 8; i++) {
		snprintf(what, sizeof what, "pushed %s all the way: %s", eight[i].name, eight[i].name);
		ck(lstick_at(0, eight[i].deg, 100) == eight[i].way, what);
	}

	/* The lines: held past half the way, let go under a third */
	ck(lstick_at(0, 0, 49) == 0, "under half the way, from rest: nothing");
	ck(lstick_at(0, 0, 52) == RIGHT, "past half the way: right");
	ck(lstick_at(RIGHT, 0, 40) == RIGHT, "held, back to 40%: still right");
	ck(lstick_at(RIGHT, 0, 34) == RIGHT, "held, back to 34%: still right");
	ck(lstick_at(RIGHT, 0, 30) == 0, "held, under a third: let go");
	ck(lstick_at(0, 0, 40) == 0, "40% from rest: nothing, the let-go line holds only what was held");
	ck(lstick_at(0, 45, 52) == (RIGHT | DOWN), "a diagonal past half the way, by its further axis");

	/* The sweep: every degree all the way out is one of the eight, never
	 * two opposite ways, each of the eight an equal eighth */
	for (deg = 0; deg < 360; deg++) {
		w = lstick_at(0, deg, 100);
		if (!w || ((w & LEFT) && (w & RIGHT)) || ((w & UP) && (w & DOWN))) bad++;
		n[(w & RIGHT ? 1 : 0) | (w & LEFT ? 2 : 0) | (w & DOWN ? 4 : 0) | (w & UP ? 8 : 0)]++;
	}
	ck(bad == 0, "every way out is a way, never two opposite ones");
	for (i = 0, bad = 0; i < 16; i++)
		if (n[i] && (n[i] < 44 || n[i] > 46)) bad++;
	ck(bad == 0, "each of the eight takes an eighth of the circle");

	/* No flutter: a stick wobbling a degree each side of the line between
	 * right and down-right holds one of them, not first one and then the
	 * other */
	was = lstick_at(0, 20, 90);
	ck(was == RIGHT, "20 degrees: right");
	for (i = 0, flips = 0; i < 20; i++) {
		w = lstick_at(was, i & 1 ? 23.5 : 21.5, 90);
		if (i && w != was) flips++;
		was = w;
	}
	ck(flips <= 1, "wobbling across the right/down-right line: no flutter");
	ck(lstick_at(RIGHT | DOWN, 20, 90) == (RIGHT | DOWN), "down-right held: still down-right at 20 degrees");
	ck(lstick_at(RIGHT | DOWN, 15, 90) == RIGHT, "and right again at 15");
	ck(lstick_at(RIGHT, 21, 90) == RIGHT, "right held: still right at 21 degrees");
	ck(lstick_at(RIGHT, 24, 90) == (RIGHT | DOWN), "and down-right from 24");

	/* Only the d-pad's bits count as what was held */
	ck(lstick_at(A | B | SEL, 0, 40) == 0, "buttons are not a held d-pad");
}

int main(void)
{
	axes();
	select_rule();
	lstick();
	printf("stick: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
