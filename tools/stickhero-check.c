/* SPDX-License-Identifier: GPL-3.0-only */
/* Try It's stand-in game (src/stickhero.h), the stick calibration's
 * (DESIGN.md 11.74):
 *
 *   - the hills: a pair keeps its two greens for as long as it is on the
 *     strip, walked either way, and the pairs stand a gap apart from before
 *     the strip's left edge on. The rule before (a pair's greens from its
 *     place across the strip) is run beside it and must be caught: every
 *     pair swapped each time the strip had gone one gap along.
 *   - the hero: a push up or down under the run line turns his head by
 *     the push (zyper-follow) and moves no leg; past the line up he jumps a
 *     whole jump in zyper-hop and waits quick on the ground before the next;
 *     past it down he lies down, and stands again as the stick comes back.
 *     Left and right he walks and runs as before. The rule before (his
 *     legs' beat from the push's length, whatever its way) is run beside it
 *     and must be caught: a push straight up ran on the spot.
 *   - the ways: each of a stick's four counts once, when its own share
 *     passes the line (a full push between two counts neither); the fourth
 *     makes him glad, once a stick, with a hop and a pant that end; the
 *     other stick has its own count, and the other gains start it again.
 *   - his word: at every push on a grid of them, the word for what he
 *     does and what he does agree (Jump: he left the ground; Lie Down: he
 *     lies; Walk and Run: his legs at that gait, on the ground, standing
 *     up; Look Up and Look Down: his head that way and no leg; Still:
 *     nothing), and nothing he does goes by another word.
 *   - his drawing: he stands on the ground row whole, within the grid, in
 *     his six colors; a jump lifts all of him clear and still within it;
 *     lying he is low and long; his tongue shows only as he pants.
 *
 *   make check-stickhero
 */
#include "../src/stickhero.h"

#include <stdio.h>

static int fails;

#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); fails++; } } while (0)

/* ---- the hills ----------------------------------------------------------- */

/* The rule before: where a pair is, and its greens by its place */
static float hill_before(float off, int i, bool *swapped)
{
	const float hill = fmodf(fmodf(off * 0.35f, 360.0f) + 360.0f, 360.0f);

	*swapped = i % 2 != 0;
	return (float)i * 360.0f - hill;
}

/* A pair's own number, from where it stands and how far the hero is */
static long pair_of(float x, float off)
{
	return lroundf((x + off * SH_HILL_SLOW) / SH_HILL_EVERY);
}

#define SEEN 64

/* The hero walked from `from` to `to` in steps of `by`: how many times a
 * pair on the strip changed its greens from one frame to the next */
static int swaps(float (*hill)(float, int, bool *), float from, float to, float by)
{
	const long base = pair_of(0, from < to ? from : to) - 4;
	int was[SEEN], now[SEEN], n = 0, k, i;
	float off;

	for (k = 0; k < SEEN; k++) was[k] = -1;
	for (off = from; by > 0 ? off <= to : off >= to; off += by) {
		for (k = 0; k < SEEN; k++) now[k] = -1;
		for (i = -1; i < 4; i++) {
			bool sw;
			const float x = hill(off, i, &sw);
			const long p = pair_of(x, off) - base;

			if (p < 0 || p >= SEEN) continue;
			now[p] = sw;
			if (was[p] >= 0 && was[p] != (int)sw) n++;
		}
		for (k = 0; k < SEEN; k++) was[k] = now[k];
	}
	return n;
}

static void hills(void)
{
	float off;

	/* 4000 units each way is 1400 of the hills' own: three gaps and more */
	CHECK(swaps(sh_hill_x, 0, 4000, 3.7f) == 0, "a pair changed its greens, walking right");
	CHECK(swaps(sh_hill_x, 0, -4000, -3.7f) == 0, "a pair changed its greens, walking left");
	CHECK(swaps(sh_hill_x, -900, 900, 10.0f) == 0, "a pair changed its greens across the start");
	CHECK(swaps(hill_before, 0, 4000, 3.7f) > 0, "the rule before is not caught: this check proves nothing");
	/* A gap apart, the first one before the left edge, and next pairs swapped */
	for (off = -3000; off <= 3000; off += 61.3f) {
		bool a, b;
		const float x0 = sh_hill_x(off, -1, &a), x1 = sh_hill_x(off, 0, &b);

		CHECK(fabsf(x1 - x0 - SH_HILL_EVERY) < 0.01f, "pairs %.1f apart at %.1f", x1 - x0, off);
		CHECK(x1 <= 0.01f && x1 > -SH_HILL_EVERY - 0.01f, "the first pair on the strip at %.1f (hero at %.1f)", x1, off);
		CHECK(a != b, "two pairs side by side with the same greens at %.1f", off);
	}
}

/* ---- the hero ------------------------------------------------------------ */

#define DT 16u

static uint32_t now_ms;

/* `ms` of a push held; the events of it, how many steps answered each, and
 * the highest he was */
typedef struct { unsigned ways, glads, airs; float top; } held;

static held hold(sh_hero *h, int stick, float x, float y, unsigned ms)
{
	held r = { 0, 0, 0, 0.0f };
	unsigned t;

	for (t = 0; t < ms; t += DT) {
		const bool was = h->air;
		const unsigned ev = sh_step(h, stick, x, y, DT, now_ms += DT);

		r.ways += (ev & SH_EV_WAY) != 0;
		r.glads += (ev & SH_EV_GLAD) != 0;
		r.airs += h->air && !was;
		if (h->jy > r.top) r.top = h->jy;
	}
	return r;
}

/* The rule before: his legs' beat, from the push's length alone */
static float beat_before(float x, float y, unsigned ms)
{
	float m = sqrtf(x * x + y * y), phase = 0.0f;
	unsigned t;

	if (m > 1.0f) m = 1.0f;
	for (t = 0; t < ms; t += DT)
		phase += (float)DT * (m < SH_STILL ? 0.0f : m < SH_RUN ? 0.0045f : 0.012f);
	return phase;
}

static void up_and_down(void)
{
	sh_hero h;
	held r;
	float y;

	/* Under the line: his head by the push, no leg, no jump, not lying */
	for (y = -0.85f; y <= 0.86f; y += 0.17f) {
		const float want = fabsf(y) < SH_STILL ? 0.0f : -y;

		sh_begin(&h);
		r = hold(&h, 0, 0.0f, y, 600);
		CHECK(fabsf(h.pitch - want) < 0.01f, "a push of %.2f: his head at %.3f, not %.3f", y, h.pitch, want);
		CHECK(r.airs == 0 && r.top == 0.0f, "a push of %.2f made him jump", y);
		CHECK(h.duck < 0.01f, "a push of %.2f laid him down (%.2f)", y, h.duck);
		CHECK(h.phase == 0.0f && h.off == 0.0f && h.gait == SH_STAND, "a push of %.2f moved his legs", y);
		CHECK(r.ways == 0 && r.glads == 0, "a push of %.2f counted a way", y);
	}
	CHECK(beat_before(0.0f, -0.5f, 600) > 0.0f && beat_before(0.0f, 1.0f, 600) > 0.0f,
	      "the rule before is not caught: this check proves nothing");
	/* zyper-follow: after one tau, 1 - 1/e of the way */
	sh_begin(&h);
	sh_step(&h, 0, 0.0f, -0.5f, DS_MS_ZYPER_FOLLOW, now_ms += DS_MS_ZYPER_FOLLOW);
	CHECK(fabsf(h.pitch - 0.5f * 0.6321f) < 0.002f, "his head after zyper-follow at %.3f", h.pitch);

	/* Past it, up: a whole jump, zyper-hop long, quick before the next */
	sh_begin(&h);
	{
		uint32_t left = 0, landed = 0, again = 0;
		unsigned t;
		float top = 0.0f;

		for (t = DT; t <= 1200; t += DT) {
			const bool was = h.air;

			sh_step(&h, 0, 0.0f, -1.0f, DT, now_ms += DT);
			if (h.air && !was) { if (!left) left = t; else if (!again) again = t; }
			if (!h.air && was && !landed) landed = t;
			if (!landed && h.jy > top) top = h.jy;
			CHECK(h.phase == 0.0f && h.off == 0.0f, "a jump moved his legs along");
			CHECK(h.duck < 0.01f, "a jump laid him down");
		}
		CHECK(left == DT, "the jump began at %u ms", left);
		CHECK(top > SH_JUMP - 1.0f && top <= SH_JUMP, "the jump's top at %.1f, not %.0f", top, SH_JUMP);
		CHECK(landed >= DS_MS_ZYPER_HOP && landed < DS_MS_ZYPER_HOP + 2 * DT, "he landed at %u ms, not zyper-hop", landed);
		CHECK(again >= landed + DS_MS_QUICK && again < landed + DS_MS_QUICK + 2 * DT,
		      "the next jump %u ms after the landing, not quick", again - landed);
	}
	/* ...and from 90% on, not under it */
	sh_begin(&h);
	CHECK(hold(&h, 0, 0.0f, -0.89f, 400).airs == 0, "a jump under the line");
	sh_begin(&h);
	CHECK(hold(&h, 0, 0.0f, -0.9f, 100).airs == 1, "no jump at the line");
	/* the landing: squashed, then whole again within press */
	sh_begin(&h);
	hold(&h, 0, 0.0f, -1.0f, 2 * DT);
	r = hold(&h, 0, 0.0f, 0.0f, DS_MS_ZYPER_HOP);
	CHECK(!h.air && h.squash < 1.0f && h.squash >= 0.94f, "no squash as he lands (%.3f)", h.squash);
	hold(&h, 0, 0.0f, 0.0f, DS_MS_PRESS + DT);
	CHECK(h.squash == 1.0f, "he stays squashed (%.3f)", h.squash);

	/* Past it, down: he lies down, no jump, no leg; and stands again */
	sh_begin(&h);
	r = hold(&h, 0, 0.0f, 1.0f, 600);
	CHECK(h.duck > 0.99f, "a full push down: lying %.2f", h.duck);
	CHECK(r.airs == 0 && h.phase == 0.0f && h.off == 0.0f, "lying down moved him");
	CHECK(h.wag > 0.9f, "lying, his tail still (%.2f)", h.wag);
	hold(&h, 0, 0.0f, 0.0f, 600);
	CHECK(h.duck < 0.01f, "the stick back: still lying %.2f", h.duck);
	sh_begin(&h);
	hold(&h, 0, 0.0f, 0.89f, 600);
	CHECK(h.duck < 0.01f, "lying under the line");
}

static void along(void)
{
	sh_hero h;

	sh_begin(&h);
	hold(&h, 0, 0.5f, 0.0f, 1000);
	CHECK(h.gait == SH_WALK && h.face == 1, "half a push right: gait %d face %d", h.gait, h.face);
	CHECK(fabsf(h.off - 190.0f) < 4.0f, "a second's walk at half a push: %.1f units", h.off);
	CHECK(h.phase > 0.0f, "walking, his legs still");
	sh_begin(&h);
	hold(&h, 0, -1.0f, 0.0f, 1000);
	CHECK(h.gait == SH_RUNS && h.face == -1, "a full push left: gait %d face %d", h.gait, h.face);
	CHECK(fabsf(h.off + 600.0f) < 12.0f, "a second's run: %.1f units", h.off);
	CHECK(h.pant > 0.4f, "running, no pant (%.2f)", h.pant);
	hold(&h, 0, 0.05f, 0.05f, 600);
	CHECK(h.gait == SH_STAND && h.face == -1 && h.pant < 0.05f, "at rest: gait %d face %d pant %.2f", h.gait, h.face, h.pant);
	/* a jump on the run: both at once */
	sh_begin(&h);
	{
		const held r = hold(&h, 0, 0.6f, -0.95f, 200);

		CHECK(r.airs == 1 && h.off > 0.0f, "up and right: %u jumps, %.1f along", r.airs, h.off);
	}
}

static void ways(void)
{
	sh_hero h;
	held r;

	sh_begin(&h);
	r = hold(&h, 0, 0.0f, -1.0f, 500);
	CHECK(r.ways == 1 && h.got[0][SH_UP], "up held: %u ways counted", r.ways);
	/* between two ways, full: neither's share passes the line */
	r = hold(&h, 0, 0.7f, 0.7f, 300);
	CHECK(r.ways == 0 && !h.got[0][SH_DOWN] && !h.got[0][SH_RIGHT], "a push between two ways counted");
	r = hold(&h, 0, 0.0f, 0.95f, 300);
	CHECK(r.ways == 1 && h.got[0][SH_DOWN], "down: %u", r.ways);
	r = hold(&h, 0, -0.95f, 0.0f, 300);
	CHECK(r.ways == 1 && h.got[0][SH_LEFT] && r.glads == 0, "left: %u ways, %u glad", r.ways, r.glads);
	/* the other stick's push counts for it alone */
	r = hold(&h, 1, 1.0f, 0.0f, 300);
	CHECK(r.ways == 1 && r.glads == 0 && h.got[1][SH_RIGHT] && !h.got[0][SH_RIGHT], "the other stick's way");
	hold(&h, 0, 0.0f, 0.0f, 600);
	/* the fourth: glad, with the hop */
	r = hold(&h, 0, 1.0f, 0.0f, 16);
	CHECK(r.ways == 1 && r.glads == 1, "the fourth way: %u ways, %u glad", r.ways, r.glads);
	CHECK(h.air && h.jump_h == SH_GLAD_HOP, "glad with no hop");
	r = hold(&h, 0, 1.0f, 0.0f, 400);
	CHECK(h.pant > 0.4f && h.wag > 0.9f, "glad: pant %.2f wag %.2f", h.pant, h.wag);
	hold(&h, 0, 0.0f, 0.0f, DS_MS_ZYPER_HOP + DS_MS_ZYPER_PANT + 600);
	CHECK(!h.glad && h.pant < 0.05f && h.wag < 0.05f && !h.air, "glad with no end: pant %.2f wag %.2f", h.pant, h.wag);
	/* once: all four again are nothing new */
	r = hold(&h, 0, 0.0f, -1.0f, 200);
	r.ways += hold(&h, 0, 1.0f, 0.0f, 200).ways + hold(&h, 0, 0.0f, 1.0f, 200).ways + hold(&h, 0, -1.0f, 0.0f, 200).ways;
	CHECK(r.ways == 0 && r.glads == 0, "counted twice: %u", r.ways);
	/* the other gains: counted again, glad again */
	sh_recount(&h);
	CHECK(!h.got[0][SH_UP] && !h.got[1][SH_RIGHT], "the other gains kept the count");
	hold(&h, 0, 0.0f, 0.0f, 600);
	r = hold(&h, 0, 0.0f, 1.0f, 200);
	r.ways += hold(&h, 0, -1.0f, 0.0f, 200).ways + hold(&h, 0, 1.0f, 0.0f, 200).ways;
	CHECK(r.ways == 3 && r.glads == 0, "after the other gains: %u ways", r.ways);
	hold(&h, 0, 0.0f, 0.0f, 600);
	r = hold(&h, 0, 0.0f, -1.0f, 100);
	/* the fourth is up: the jump is his hop */
	CHECK(r.ways == 1 && r.glads == 1 && r.airs == 1 && h.jump_h == SH_JUMP, "glad on a jump: %u ways %u glad %u jumps", r.ways, r.glads, r.airs);
}

/* ---- his word ------------------------------------------------------------ */

static void word(void)
{
	static const char *const NAME[SH_DOS] = { "Still", "Walk", "Run", "Look Up", "Look Down", "Jump", "Lie Down" };
	int seen[SH_DOS] = { 0 }, ix, iy, d;

	for (ix = -10; ix <= 10; ix++)
		for (iy = -10; iy <= 10; iy++) {
			const float x = (float)ix / 10.0f, y = (float)iy / 10.0f;
			sh_hero h;
			held r;
			bool jumps, lies, up, down;

			sh_begin(&h);
			r = hold(&h, 0, x, y, 600);
			jumps = r.airs > 0;
			lies = h.duck > 0.5f;
			up = h.pitch > 0.05f;
			down = h.pitch < -0.05f;
			CHECK(h.doing < SH_DOS, "no word at %.1f, %.1f", x, y);
			if (h.doing >= SH_DOS) continue;
			seen[h.doing]++;
#define SAYS(w, c, what) CHECK((h.doing == (w)) == (c), "at %.1f, %.1f the word is %s and he %s " what, x, y, \
			               NAME[h.doing], (c) ? "does" : "does not")
			SAYS(SH_DO_JUMP, jumps, "jump");
			SAYS(SH_DO_LIE, lies, "lie down");
			SAYS(SH_DO_RUN, h.gait == SH_RUNS && !jumps && !lies, "only run");
			SAYS(SH_DO_WALK, h.gait == SH_WALK && !jumps && !lies, "only walk");
			SAYS(SH_DO_LOOK_UP, up && h.gait == SH_STAND && !jumps, "only look up");
			SAYS(SH_DO_LOOK_DOWN, down && h.gait == SH_STAND && !lies, "only look down");
			SAYS(SH_DO_STILL, !up && !down && h.gait == SH_STAND && !jumps && !lies, "nothing");
#undef SAYS
			if (h.doing == SH_DO_LOOK_UP || h.doing == SH_DO_LOOK_DOWN || h.doing == SH_DO_STILL)
				CHECK(h.phase == 0.0f, "at %.1f, %.1f the word is %s and his legs go", x, y, NAME[h.doing]);
		}
	for (d = 0; d < SH_DOS; d++) CHECK(seen[d] > 0, "no push has him %s", NAME[d]);
	/* the rule before: a word from the push's length alone, "Run" for a jump */
	{
		sh_hero h;

		sh_begin(&h);
		hold(&h, 0, 0.0f, -1.0f, 100);
		CHECK(h.doing != SH_DO_RUN && h.gait != SH_RUNS, "a full push up is still a run");
	}
}

/* ---- his drawing --------------------------------------------------------- */

typedef struct { int top, bottom, left, right, foot, n[ZY_COLORS]; } box;

static box drawn(const sh_hero *h, uint32_t now)
{
	uint8_t c[ZY_BODY_ROWS][ZY_BODY_COLS];
	box b = { ZY_BODY_ROWS, -1, ZY_BODY_COLS, -1, ZY_BODY_COLS, { 0 } };
	int x, y;

	sh_cells(h, now, c);
	for (y = 0; y < ZY_BODY_ROWS; y++)
		for (x = 0; x < ZY_BODY_COLS; x++) {
			CHECK(c[y][x] < ZY_COLORS, "a cell of no color");
			b.n[c[y][x] < ZY_COLORS ? c[y][x] : 0]++;
			if (!c[y][x]) continue;
			if (y < b.top) b.top = y;
			if (y > b.bottom) b.bottom = y;
			if (x < b.left) b.left = x;
			if (x > b.right) b.right = x;
		}
	/* the back of his lowest row: where his hind paws are */
	for (x = 0; b.bottom >= 0 && x < ZY_BODY_COLS; x++)
		if (c[b.bottom][x]) { b.foot = x; break; }
	return b;
}

static void whole(const char *what, const box *b)
{
	CHECK(b->top > 0 && b->left > 0 && b->right < ZY_BODY_COLS - 1, "%s: cut by the grid (top %d, %d to %d)", what, b->top, b->left, b->right);
	CHECK(b->bottom <= ZY_BODY_ROWS - 2, "%s: under the ground (row %d)", what, b->bottom);
}

static void drawing(void)
{
	sh_hero h;
	box stand, b;
	float y;
	int c;

	sh_begin(&h);
	stand = drawn(&h, 0);
	whole("standing", &stand);
	CHECK(stand.bottom == ZY_BODY_ROWS - 2, "standing: his feet on row %d, not the ground's", stand.bottom);
	/* 76 units of him, a cell 3.2 */
	CHECK(stand.bottom - stand.top + 1 >= 22 && stand.bottom - stand.top + 1 <= 25, "standing: %d cells tall", stand.bottom - stand.top + 1);
	for (c = ZY_COAT; c <= ZY_INK; c++) CHECK(stand.n[c] > 0, "standing: color %d not drawn", c);
	CHECK(stand.n[ZY_TONGUE] == 0, "his tongue out at rest");
	CHECK(stand.n[ZY_INK] >= 4, "standing: his eye and nose are %d cells", stand.n[ZY_INK]);
	/* his head each way, whole */
	for (y = -0.85f; y <= 0.86f; y += 0.17f) {
		sh_begin(&h);
		hold(&h, 0, 0.0f, y, 600);
		b = drawn(&h, now_ms);
		whole("his head turned", &b);
		CHECK(b.bottom == ZY_BODY_ROWS - 2, "his head turned: feet on row %d", b.bottom);
	}
	sh_begin(&h);
	hold(&h, 0, 0.0f, -0.85f, 600);
	b = drawn(&h, 0);
	CHECK(b.top < stand.top, "his head up no higher (%d, standing %d)", b.top, stand.top);
	/* the jump's top: all of him 13 cells up, and within the grid */
	sh_begin(&h);
	hold(&h, 0, 0.0f, -1.0f, DS_MS_ZYPER_HOP / 2);
	CHECK(h.air && h.jy > SH_JUMP - 2.0f, "not at the jump's top (%.1f)", h.jy);
	b = drawn(&h, 0);
	whole("jumping", &b);
	CHECK(b.bottom <= ZY_BODY_ROWS - 2 - 8, "jumping: his feet on row %d", b.bottom);
	/* lying: low and long */
	sh_begin(&h);
	hold(&h, 0, 0.0f, 1.0f, 600);
	b = drawn(&h, 0);
	whole("lying", &b);
	CHECK(b.top >= stand.top + 5, "lying: his top on row %d, standing %d", b.top, stand.top);
	/* ...with his back legs back, behind him, as a dog lies: the hind paws
	 * past where they stand, not tucked forward under him */
	CHECK(b.foot <= stand.foot - 4, "lying: his hind paws at column %d, standing at %d: not back",
	      b.foot, stand.foot);
	/* glad: his tongue */
	sh_begin(&h);
	hold(&h, 0, 0.0f, -1.0f, 32); hold(&h, 0, 0.0f, 1.0f, 32); hold(&h, 0, -1.0f, 0.0f, 32);
	CHECK(hold(&h, 0, 1.0f, 0.0f, 600).glads == 1, "not glad");
	b = drawn(&h, now_ms);
	whole("glad", &b);
	CHECK(b.n[ZY_TONGUE] > 0, "glad: no tongue");
	/* running, each beat of his legs */
	sh_begin(&h);
	for (c = 0; c < 40; c++) {
		hold(&h, 0, 1.0f, 0.0f, 32);
		b = drawn(&h, now_ms);
		whole("running", &b);
	}
}

int main(void)
{
	hills();
	up_and_down();
	along();
	ways();
	word();
	drawing();
	if (fails) {
		fprintf(stderr, "check-stickhero: %d failed\n", fails);
		return 1;
	}
	printf("check-stickhero: Try It's hills keep their greens; Zyper looks, jumps, lies down, his word says so, he counts a stick's four ways and is glad once\n");
	return 0;
}
