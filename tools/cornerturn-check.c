/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-cornerturn
 *
 * MENU > Battery Icon > Both's turns (src/cornerturn.h) on a clock this
 * steps, with a screen that draws as the top bar's screens do: a frame when
 * the turns ask for one, and at least once a second (src/pace.h's
 * heartbeat). What it holds:
 *   - each face shows for hold-corner (5 s) from the start of its turn, the
 *     charge first, then the time, round and round, on the frames the turns
 *     ask for and no others;
 *   - a turn is a fade: the one there out over fade-out, linear, and then
 *     the other in over as long, and every frame of it is asked for;
 *   - the room glides from the one's width to the other's in move, on the
 *     out curve, both ways, and never past either;
 *   - one face never turns and asks for no frame;
 *   - the same face with new words (3 h 20 min to 3 h 15 min) keeps its turn
 *     and its room follows at once;
 *   - what can be shown changing (the cable, the time arriving or going)
 *     keeps the face there if it can, the first if not, whole, its 5 s from
 *     the change, and ends a turn that was moving;
 *   - a corner off the screen for longer than a hold (a game) starts its
 *     face over when it comes back, and a shorter gap does not;
 *   - the clock's wrap changes nothing;
 *   - a shot's moment (cturn_at) is the frame the screen would draw then.
 * No device, no SDL, no real-time sleeps. */
#include "../src/cornerturn.h"
#include "../src/design.h"

#include <math.h>
#include <stdio.h>

static int failures;

#define CHECK(cond, what) do { \
	if (!(cond)) { printf("  FAIL: %s (line %d)\n", what, __LINE__); failures++; } \
} while (0)

/* src/pace.h's PACE_HEARTBEAT_MS: a screen with the top bar draws at least
 * this often; and one frame of the panel's 60 Hz */
#define HEARTBEAT 1000u
#define FRAME     16u

/* The charge and the time, as the corner keys them (src/battery_eta.h's
 * corner_kind: CORNER_PCT, CORNER_TIME, CORNER_HELD); and their widths in
 * units, "82%" and "3 h 20 min" */
enum { PCT = 0, TIME = 2, HELD = 3 };
#define W_PCT  48
#define W_TIME 120

/* When the screen draws next: at once while a turn moves, else when the
 * turns ask, but at least at the heartbeat */
static uint32_t next_frame(uint32_t now, uint32_t wait)
{
	uint32_t d = wait == 0 ? FRAME : wait;

	return now + (d < HEARTBEAT ? d : HEARTBEAT);
}

/* The room in a turn from `a` to `b`, `in` ms after it started: move, out */
static int glide(int a, int b, uint32_t in)
{
	double x = in >= DS_MS_MOVE ? 1.0 : (double)in / DS_MS_MOVE;
	double g = 1.0 - pow(1.0 - x, 5);

	return a + (int)lround((b - a) * g);
}

/* A face's opacity `in` ms after a turn started: out, then in */
static int fade_out(uint32_t in) { return in >= DS_MS_FADE_OUT ? 0 : (int)lround(255.0 * (1.0 - (double)in / DS_MS_FADE_OUT)); }
static int fade_in(uint32_t in)
{
	if (in < DS_MS_FADE_OUT) return 0;
	if (in >= 2u * DS_MS_FADE_OUT) return 255;
	return (int)lround(255.0 * (double)(in - DS_MS_FADE_OUT) / DS_MS_FADE_OUT);
}

/* 30 s of a screen that draws as asked, from `t0`: the turns start at 5 s,
 * 10 s and on, the faces round in order, each turn's every frame asked
 * for and fading and gliding as it should, and nothing else drawn */
static void timing(uint32_t t0)
{
	cturn t;
	cturn_frame fr;
	const cturn_face f[2] = { { PCT, W_PCT }, { TIME, W_TIME } };
	uint32_t now = t0, start = 0, frames = 0;
	int turns = 0, shown = 0, last_room = W_PCT, bad_fade = 0, bad_room = 0, overshoot = 0;
	bool turning = false;

	cturn_reset(&t);
	while (now - t0 < 30000u) {
		cturn_step(&t, now, f, 2, &fr);
		frames++;
		if (fr.face_out >= 0 && !turning) {
			/* a turn starts: on the moment, from the face that showed */
			turning = true;
			start = now;
			turns++;
			CHECK(now - t0 == 5000u * (uint32_t)turns, "a turn starts each hold-corner, on its moment");
			CHECK(fr.face_out == shown && fr.face_in == (shown + 1) % 2, "the face that showed goes out, the other comes in");
		}
		if (turning) {
			uint32_t in = now - start;
			int a = f[(fr.face_in + 1) % 2].w, b = f[fr.face_in].w;

			if (in < 2u * DS_MS_FADE_OUT) {
				CHECK(fr.wait == 0, "every frame of a turn is asked for");
				if ((in < DS_MS_FADE_OUT ? fr.alpha_out != fade_out(in) || fr.face_out < 0 : fr.face_out >= 0) ||
				    fr.alpha_in != fade_in(in))
					bad_fade++;
				if (fr.room != glide(a, b, in)) bad_room++;
				if (fr.room < (a < b ? a : b) || fr.room > (a > b ? a : b)) overshoot++;
				if ((b > a && fr.room < last_room) || (b < a && fr.room > last_room)) overshoot++;
			} else {
				turning = false;
				shown = fr.face_in;
				CHECK(in == 2u * DS_MS_FADE_OUT, "the turn's last frame comes as it ends");
				CHECK(fr.face_out < 0 && fr.alpha_in == 255 && fr.room == f[shown].w,
				      "after the turn, the other face alone and whole, in its own room");
				CHECK(fr.wait == DS_MS_HOLD_CORNER - in, "...and the next turn asked for at its moment");
			}
		} else {
			CHECK(fr.face_out < 0 && fr.face_in == shown && fr.alpha_in == 255 && fr.room == f[shown].w,
			      "at rest, one face, whole, in its own room");
			CHECK(fr.wait == DS_MS_HOLD_CORNER - (now - t0) % DS_MS_HOLD_CORNER, "at rest, the next turn's moment");
		}
		last_room = fr.room;
		now = next_frame(now, fr.wait);
	}
	CHECK(turns == 5, "five turns in 30 s");
	CHECK(bad_fade == 0, "the fade: out over fade-out, linear, then the other in over as long");
	CHECK(bad_room == 0, "the room glides in move, out");
	CHECK(overshoot == 0, "the room never goes past either width, and moves one way");
	/* Each turn: the 25 frames of its 400 ms; at rest, the heartbeat and
	 * the next turn's moment: 5 frames in each of the six holds */
	CHECK(frames == 5 * 25 + 6 * 5, "no frame drawn that the turns or the heartbeat did not ask for");
}

/* A face alone never turns and asks for no frame */
static void alone(void)
{
	cturn t;
	cturn_frame fr;
	const cturn_face f[1] = { { PCT, W_PCT } };
	uint32_t now;
	int moved = 0;

	cturn_reset(&t);
	for (now = 0; now <= 60000u; now += FRAME) {
		cturn_step(&t, now, f, 1, &fr);
		if (fr.face_out >= 0 || fr.face_in != 0 || fr.alpha_in != 255 || fr.room != W_PCT || fr.wait != CTURN_NEVER)
			moved++;
	}
	CHECK(moved == 0, "one face is still for a minute and asks for no frame");
	cturn_step(&t, now, f, 0, &fr);
	CHECK(fr.face_in < 0 && fr.face_out < 0 && fr.wait == CTURN_NEVER && !t.on, "no faces: nothing to draw, and forgotten");
}

/* The same face with new words keeps its turn; its room follows at once */
static void same_face(void)
{
	cturn t;
	cturn_frame fr;
	cturn_face f[2] = { { PCT, W_PCT }, { TIME, W_TIME } };

	cturn_reset(&t);
	cturn_step(&t, 0, f, 2, &fr);
	f[0].w = W_PCT + 14;   /* 9% to 100%: wider */
	cturn_step(&t, 1000, f, 2, &fr);
	CHECK(fr.room == W_PCT + 14 && fr.face_out < 0 && fr.wait == 4000, "a wider charge: its room at once, the turn where it was");
	f[1].w = W_TIME - 10;  /* 3 h 25 min to 3 h 5 min */
	cturn_step(&t, 5000, f, 2, &fr);
	CHECK(fr.face_out == 0 && fr.room == W_PCT + 14, "the turn on its moment, from the new width");
	cturn_step(&t, 5400, f, 2, &fr);
	CHECK(fr.room == W_TIME - 10, "to the time's new width");
}

/* What can be shown changes: the face there kept if it can be, the first
 * if not, whole, its 5 s from the change; a turn moving ends */
static void faces_change(void)
{
	cturn t;
	cturn_frame fr;
	const cturn_face both[2] = { { PCT, W_PCT }, { TIME, W_TIME } };
	const cturn_face held[2] = { { PCT, W_PCT }, { HELD, 104 } };
	const cturn_face pct[1] = { { PCT, W_PCT } };
	uint32_t now;

	/* The time shows (since 5 s); the cable goes in at the Charge Limit: On
	 * hold where the time was. The time is gone, so the charge, whole */
	cturn_reset(&t);
	for (now = 0; now <= 6000; now += FRAME) cturn_step(&t, now, both, 2, &fr);
	CHECK(fr.face_in == 1 && fr.face_out < 0, "the time shows after the first turn");
	cturn_step(&t, 7000, held, 2, &fr);
	CHECK(fr.face_in == 0 && fr.face_out < 0 && fr.alpha_in == 255 && fr.room == W_PCT && fr.wait == 5000,
	      "the time gone: the charge, whole, 5 s from the change");
	cturn_step(&t, 12000, held, 2, &fr);
	CHECK(fr.face_out == 0 && fr.face_in == 1, "then On hold takes its turn");

	/* The charge shows; the time goes (the cable out, no time yet): the
	 * charge stays, still, and no turn comes */
	cturn_reset(&t);
	cturn_step(&t, 0, both, 2, &fr);
	cturn_step(&t, 3000, pct, 1, &fr);
	CHECK(fr.face_in == 0 && fr.alpha_in == 255 && fr.wait == CTURN_NEVER, "the time gone while the charge shows: the charge, still");
	/* ...and the time arriving: the charge kept, its 5 s from then */
	cturn_step(&t, 4000, both, 2, &fr);
	CHECK(fr.face_in == 0 && fr.face_out < 0 && fr.wait == 5000, "the time arriving: the charge kept, its 5 s from then");
	cturn_step(&t, 8999, both, 2, &fr);
	CHECK(fr.face_out < 0, "no turn before its 5 s");
	cturn_step(&t, 9000, both, 2, &fr);
	CHECK(fr.face_out == 0 && fr.face_in == 1, "the turn at its 5 s");

	/* The face there kept wherever it is in the new order: the second
	 * here, with the first changed under it */
	{
		const cturn_face other[2] = { { HELD, 104 }, { TIME, W_TIME } };

		cturn_reset(&t);
		for (now = 0; now <= 6000; now += FRAME) cturn_step(&t, now, both, 2, &fr);
		cturn_step(&t, 6500, other, 2, &fr);
		CHECK(fr.face_in == 1 && fr.face_out < 0 && fr.room == W_TIME && fr.wait == 5000,
		      "the time still there: kept, at its place in the new order, 5 s from the change");
	}

	/* A change in the middle of a turn: no motion left, the face kept or
	 * the first, whole, in its own room */
	cturn_reset(&t);
	for (now = 0; now <= 5100; now += 4) cturn_step(&t, now, both, 2, &fr);
	CHECK(fr.face_out == 0 && fr.wait == 0, "a turn moving at 5.1 s");
	cturn_step(&t, 5104, pct, 1, &fr);
	CHECK(fr.face_out < 0 && fr.face_in == 0 && fr.alpha_in == 255 && fr.room == W_PCT && fr.wait == CTURN_NEVER,
	      "the time gone mid-turn: the charge, whole, at once");
}

/* Off the screen longer than a hold: the face there starts over */
static void away(void)
{
	cturn t;
	cturn_frame fr;
	const cturn_face f[2] = { { PCT, W_PCT }, { TIME, W_TIME } };

	/* A game from 3 s to 20 s: back at 20 s, the charge for 5 s more */
	cturn_reset(&t);
	cturn_step(&t, 0, f, 2, &fr);
	cturn_step(&t, 3000, f, 2, &fr);
	cturn_step(&t, 20000, f, 2, &fr);
	CHECK(fr.face_out < 0 && fr.face_in == 0 && fr.alpha_in == 255 && fr.wait == 5000,
	      "back from a game: the face there, whole, its 5 s from now, no turn in the first frame");
	cturn_step(&t, 25000, f, 2, &fr);
	CHECK(fr.face_out == 0 && fr.face_in == 1, "then the turn, 5 s on");

	/* A gap of a hold or less is the screen drawing as asked: no restart */
	cturn_reset(&t);
	cturn_step(&t, 0, f, 2, &fr);
	cturn_step(&t, 5000, f, 2, &fr);
	CHECK(fr.face_out == 0, "a frame only at the turn's moment still turns");

	/* Away in the middle of a turn: back to the face that was coming in,
	 * whole */
	cturn_reset(&t);
	cturn_step(&t, 0, f, 2, &fr);
	cturn_step(&t, 5000, f, 2, &fr);
	cturn_step(&t, 5100, f, 2, &fr);
	cturn_step(&t, 30000, f, 2, &fr);
	CHECK(fr.face_out < 0 && fr.face_in == 1 && fr.alpha_in == 255 && fr.room == W_TIME && fr.wait == 5000,
	      "away mid-turn: the face coming in, whole, its 5 s from now");
}

/* A shot's moment is the frame a screen would draw then: cturn_at against
 * a walk in steps that land on every turn's moment */
static void shot_moment(void)
{
	cturn walk, at;
	cturn_frame fw, fa;
	const cturn_face f[2] = { { PCT, W_PCT }, { TIME, W_TIME } };
	uint32_t now;
	int differ = 0;

	cturn_reset(&walk);
	for (now = 0; now <= 21000u; now += 4) {
		cturn_step(&walk, now, f, 2, &fw);
		cturn_at(&at, now, f, 2, &fa);
		if (fw.face_out != fa.face_out || fw.face_in != fa.face_in || fw.alpha_out != fa.alpha_out ||
		    fw.alpha_in != fa.alpha_in || fw.room != fa.room || fw.wait != fa.wait)
			differ++;
	}
	CHECK(differ == 0, "cturn_at(ms) is the frame a screen draws ms after the faces came");
	cturn_at(&at, 0, f, 2, &fa);
	CHECK(fa.face_in == 0 && fa.alpha_in == 255 && fa.room == W_PCT, "turn=0: the charge");
	cturn_at(&at, 6000, f, 2, &fa);
	CHECK(fa.face_in == 1 && fa.face_out < 0 && fa.alpha_in == 255 && fa.room == W_TIME, "turn=6000: the time");
}

int main(void)
{
	printf("the turns on a screen that draws as asked:\n");
	timing(0);
	timing(123456789u);
	printf("across the clock's wrap:\n");
	timing(0xFFFFFFFFu - 7000u);
	printf("one face, new words, a change of faces, away, a shot:\n");
	alone();
	same_face();
	faces_change();
	away();
	shot_moment();

	if (failures) {
		printf("check-cornerturn: %d failure(s)\n", failures);
		return 1;
	}
	printf("check-cornerturn: ok: each face %d ms from its turn's start, the fade %d ms out and %d in, "
	       "the room gliding in %d ms, a corner back from away starting over\n",
	       DS_MS_HOLD_CORNER, DS_MS_FADE_OUT, DS_MS_FADE_OUT, DS_MS_MOVE);
	return 0;
}
