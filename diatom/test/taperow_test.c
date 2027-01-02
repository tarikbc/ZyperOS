/* A tape's picture (src/tapelook.c) is drawn in whole numbers, several dots at
 * a time (src/taperow.h). This has the rule for one dot of each part of it, in
 * fractions, and holds the picture to it: the words, the time bar, the page a
 * game's picture is put in. With a place to write, it writes the sum of every
 * picture of the look, each with the time on the recorder's clock: the build
 * with the vector code and the one without give the same.
 *
 * And what a picture costs, counted in dots and not timed: a clip with VHS
 * Effect on stuttered on a slow core, where each picture took longer than a turn
 * of the game. */
#define TAPEROW_COUNT
static unsigned long taperow_dots, taperow_drawn;

#include "../src/tapelook.c"

static int g_fail, g_pass;
static void ck(bool ok, const char *what)
{
	if (ok) { g_pass++; return; }
	g_fail++;
	printf("  FAIL %s\n", what);
}

static uint32_t g_was[DECK_W * DECK_H], g_game[256 * 224];

/* A bright game and a dark one, with edges in both */
static uint32_t dot(int x, int y)
{
	const uint32_t v = (uint32_t)(x * 2654435761u ^ (uint32_t)y * 40503u) >> 9 & 0xffffff;

	return (x / 40 + y / 30) & 1 ? v | 0xc0c0c0 : (x ^ y) % 7 ? v & 0x3f3f3f : 0xffffff;
}

/* ---- the words ---- */

static float text_at(const uint8_t *row, int x) { return (float)row[x] / 255.f; }
static float soft_at(const uint8_t *row, int x)
{
	const size_t across = (size_t)(T.wide + 2 * PAD);

	return text_at(row, x - 2) * .1f + text_at(row, x - 1) * .18f + text_at(row, x) * .22f + text_at(row, x + 1) * .18f + text_at(row, x + 2) * .1f +
	       (text_at(row - across, x) + text_at(row + across, x)) * .11f;
}

/* One dot of a line that stands from X0 to X1 and Y0 to Y1 */
static uint32_t word_dot(uint32_t c, int x, int y, int X0, int X1, int Y0, int Y1, uint64_t ms, float gone)
{
	const int tick = (int)(ms / 50), g = T.noise[(y * 31 + tick * 197) & (NOISE - 1)];
	const float a = .9f * (1 - gone);
	const size_t across = (size_t)(T.wide + 2 * PAD);
	const uint8_t *row = text_row(y - Y0 + 2), *up2 = row - 2 * across, *dn2 = row + 2 * across;
	const int X = x + (g < 26 ? -1 : g > 229 ? 1 : 0);
	const float edge = soft_at(row, X - 3) + soft_at(row, X - 1) + soft_at(row, X + 1) + soft_at(row, X + 3) +
	                   (text_at(up2, X) + text_at(dn2, X) + text_at(up2, X - 2) + text_at(dn2, X + 2)) * .3f;
	const float one = soft_at(row, X) * .95f + soft_at(row, X - 6) * .2f, dark = 1 - fminf(.85f, edge * .9f) * a;
	const float grain = (.76f + .24f * (float)T.noise[((x >> 1) + y * 131 + tick * 613) & (NOISE - 1)] / 255.f) * a;
	const float lum = (float)((c >> 16 & 255) + 2 * (c >> 8 & 255) + (c & 255)) / 1020.f;
	const float in = (float)(x - X0 < X1 - 1 - x ? x - X0 : X1 - 1 - x), down = (float)(y - Y0 < Y1 - 1 - y ? y - Y0 : Y1 - 1 - y);
	const float shade = 1 - .72f * lum * lum * fminf(1, (in + 1) / 7) * fminf(1, (down + 1) / 4) * a;
	uint32_t o = 0;

	for (int i = 0; i < 3; i++) {
		const float k = fminf(.96f, soft_at(row, X + (i - 1) * 2) * .7f + one) * grain;

		o |= (uint32_t)((float)(c >> (i * 8) & 255) * dark * shade * (1 - k) + (i ? 238.f : 250.f) * k) << (i * 8);
	}
	return o;
}

/* The most a color of `a` and `b` is apart */
static int apart(uint32_t a, uint32_t b)
{
	int most = 0;

	for (int i = 0; i < 24; i += 8) {
		const int d = abs((int)(a >> i & 255) - (int)(b >> i & 255));

		if (d > most) most = d;
	}
	return most;
}

static void words_rule(void)
{
	int most[2] = { 0, 0 };
	long off = 0, n = 0;
	bool beside = true, lit = false;

	for (int z = 1; z <= 2; z++)
		for (int t = 0; t < 40; t++)
			for (int times = 1; times <= 2; times++) {
				static const char SAID[] = "REW << 0:17";
				const sheet S = { g_page, DECK_W / z, DECK_H / z, z };
				const int len = (int)sizeof SAID - 1, left = t & 1 ? S.w - 14 - len * LETTER + 2 : 14, X0 = left - 8 < 8 ? 8 : left - 8;
				const int X1 = left + len * LETTER + 10 > S.w - 8 ? S.w - 8 : left + len * LETTER + 10, Y0 = 27, Y1 = 47;
				const double gone = t % 5 / 5.;
				const uint64_t ms = 9000 + (uint64_t)t * 57;
				run r = { SAID, len, NULL };

				for (int i = 0; i < DECK_W * DECK_H; i++) g_was[i] = g_page[i] = dot(i % DECK_W, i / DECK_W);
				words(&S, &r, 1, t & 1, 30, 1, ms, gone, false, times);
				for (int i = 0; i < DECK_W * DECK_H; i++) {
					const int x = i % DECK_W / z, y = i / DECK_W / z;
					uint32_t c = g_was[i];
					int d;

					if (x < X0 || x >= X1 || y < Y0 || y >= Y1) {
						beside = beside && g_page[i] == c;
						continue;
					}
					for (int j = 0; j < times; j++) c = word_dot(c, x, y, X0, X1, Y0, Y1, ms, (float)gone);
					d = apart(c, g_page[i]);
					if (d > most[times - 1]) most[times - 1] = d;
					off += d > 0;
					n++;
					lit = lit || (g_page[i] & 255) > 200;
				}
			}
	printf("  the words: %d and %d apart at most, %.1f %% of their dots at all\n", most[0], most[1], 100. * (double)off / (double)n);
	ck(lit && most[0] <= 1 && most[1] <= 2, "the words are the rule's, to the last step of a color");
	ck(off * 4 < n, "and three of four dots of them to the bit");
	ck(beside, "nothing beside them is touched");
}

/* ---- the time bar ---- */

static float g_bar[BAR_H][DECK_W];
static float bar_at(int y, int x) { return x < 0 || x >= DECK_W || y < 0 || y >= BAR_H ? 0 : g_bar[y][x]; }
static float bar_soft(int y, int x)
{
	return bar_at(y, x - 4) * .1f + bar_at(y, x - 2) * .18f + bar_at(y, x) * .26f + bar_at(y, x + 2) * .18f + bar_at(y, x + 4) * .1f +
	       (bar_at(y - 2, x) + bar_at(y + 2, x)) * .12f;
}

static void bar_rule(void)
{
	const int x0 = 28, x1 = DECK_W - 28, len = x1 - x0, Y = 450;
	int most = 0;
	bool beside = true;

	for (int t = 0; t < 30; t++) {
		const double a0 = t / 29., a1 = t % 3 ? 0 : .2, a2 = t % 3 ? 0 : .6, on = t % 4 ? 1 : .4;
		const uint64_t ms = 4000 + (uint64_t)t * 61;
		const int tick = (int)(ms / 50);
		const float a = .91f * (float)on;
		const int at = x0 + (int)(a0 * len), from = x0 + (int)(a1 * len), to = x0 + (int)(a2 * len);
		const sheet S = { g_page, DECK_W, DECK_H, 1 };

		for (int y = 0; y < BAR_H; y++)
			for (int x = 0; x < DECK_W; x++) {
				float one = 0;

				if (y >= 9 && y < 15 && x >= x0 && x < x1) one = x < at ? .9f : a2 > 0 && x >= from && x <= to ? .58f : .27f;
				if (a2 > 0 && ((x >= from && x < from + 2) || (x >= to && x < to + 2)) && y >= 5 && y < 19) one = .95f;
				if (x >= at - 3 && x <= at + 3 && y >= 3 && y < 21) one = 1.15f;
				g_bar[y][x] = one;
			}
		for (int i = 0; i < DECK_W * DECK_H; i++) g_was[i] = g_page[i] = dot(i % DECK_W, i / DECK_W);
		lit_bar(&S, Y, x0, x1, a0, a1, a2, on, ms);
		for (int i = 0; i < DECK_W * DECK_H; i++) {
			const int x = i % DECK_W, y = i / DECK_W - Y;
			uint32_t c = g_was[i], o = 0;
			float in, e, dark, grain;
			int d;

			if (y < 0 || y >= BAR_H || x < x0 - 16 || x >= x1 + 16) { beside = beside && g_page[i] == c; continue; }
			in = fminf(1, fminf((float)(y + 1), (float)(BAR_H - y)) / 7.f) * fminf(1, fminf((float)(x - x0 + 17), (float)(x1 + 16 - x)) / 14.f);
			e = fminf(1, bar_soft(y, x - 6) + bar_soft(y, x) + bar_soft(y, x + 6) + bar_at(y - 4, x) * .3f + bar_at(y + 4, x) * .3f);
			dark = 1 - .78f * in * (float)on;
			grain = (.74f + .26f * (float)T.noise[((x >> 2) + (y >> 1) * 131 + tick * 613) & (NOISE - 1)] / 255.f) * a * ((y >> 1) & 1 ? .84f : 1.f);
			for (int j = 0; j < 3; j++) {
				float v = (float)(c >> (j * 8) & 255) * dark;

				if (e >= .01f || bar_at(y, x - 12) > 0) {
					const float k = fminf(.96f, (bar_soft(y, x + (j - 1) * 4) * .75f + bar_soft(y, x) * .4f + bar_soft(y, x - 12) * .18f) * grain);

					v = floorf(v) * (1 - fminf(.8f, e * .85f) * a) * (1 - k) + (j ? 238.f : 250.f) * k;
				}
				o |= (uint32_t)v << (j * 8);
			}
			d = apart(o, g_page[i]);
			if (d > most) most = d;
		}
	}
	ck(most <= 2, "the time bar is the rule's");
	ck(beside, "nothing beside it is touched");
}

/* ---- a game's picture on the page ---- */

static void page_rule(void)
{
	static const struct { int w, h; double x, y, across, down; } at[] = {
		{ 256, 224, 0, 0, 640, 480 }, { 256, 224, 45.5, 16, 548.6, 448 }, { 160, 144, 80, 24, 480, 432 }, { 640, 240, 0, 0, 640, 480 }, { 230, 210, -20, -9, 690, 500 }
	};
	static uint32_t big[640 * 240];
	static uint16_t five[640 * 240];
	bool same = true;

	for (unsigned t = 0; t < 2 * sizeof at / sizeof at[0]; t++) {
		const int w = at[t / 2].w, h = at[t / 2].h, bpp = t & 1 ? 2 : 4;
		const double x0 = at[t / 2].x, y0 = at[t / 2].y, across = at[t / 2].across, down = at[t / 2].down;

		for (int i = 0; i < w * h; i++) { five[i] = (uint16_t)(dot(i % w, i / w) >> 3); big[i] = bpp == 2 ? rgb565(five[i]) : dot(i % w, i / w); }
		deck_put(bpp == 2 ? (const void *)five : big, w, h, bpp, x0, y0, across, down);
		for (int y = 0; y < DECK_H; y++)
			for (int x = 0; x < DECK_W; x++) {
				const double l = fmax(0, (x - x0) * w / across), r = fmin(w, (x + 1 - x0) * w / across);
				const double u = fmax(0, (y - y0) * h / down), d = fmin(h, (y + 1 - y0) * h / down);
				const bool in = x >= (int)lrint(fmax(0, x0)) && x < (int)lrint(fmin(DECK_W, x0 + across)) && y >= (int)lrint(fmax(0, y0)) && y < (int)lrint(fmin(DECK_H, y0 + down));
				const int a = (int)l < w ? (int)l : w - 1, b = (int)u < h ? (int)u : h - 1;
				const int kx = r > a + 1 && a + 1 < w ? (int)lrint(256 * (r - a - 1) / (r - l)) : 0, ky = d > b + 1 && b + 1 < h ? (int)lrint(256 * (d - b - 1) / (d - u)) : 0;
				uint32_t o = 0;

				for (int i = 0; in && i < 24; i += 8) {
					int v[2];

					for (int j = 0; j < 2; j++) {
						const uint32_t *row = big + (ky && j ? b + 1 : b) * w;

						v[j] = ((int)(row[a] >> i & 255) * (256 - kx) + (int)(row[kx ? a + 1 : a] >> i & 255) * kx) >> 8;
					}
					o |= (uint32_t)((v[0] * (256 - ky) + v[1] * ky) >> 8) << i;
				}
				same = same && o == (g_page[y * DECK_W + x] & 0xffffff);
			}
	}
	ck(same, "a game's picture is on the page where the panel has it, to the bit");
}

/* ---- every picture, its sum and its work ---- */

static const tape_word *in_a_face(const char *s)
{
	static uint8_t px[120 * 40];
	static tape_word w;

	w = (tape_word){ 30 + (int)strlen(s) * 10 % 90, 40, 9, 23, px };
	for (int i = 0; i < w.w * w.h; i++) px[i] = (uint8_t)((i % w.w / 5 + (int)s[0]) % 3 ? 0 : 200 + i % 50);
	return &w;
}

static void sum(FILE *f, const char *what, int i, const uint32_t *px, int n)
{
	uint32_t h = 2166136261u;

	for (int j = 0; j < n; j++) h = (h ^ px[j]) * 16777619u;
	if (f) fprintf(f, "%s %d %08x\n", what, i, h);
}

static void pictures(FILE *f)
{
	static const char *const NAME[] = { "plays", "stands", "a picture on", "rewinds", "winds on", "is slow", "sets a start", "sets an end" };
	static const int SIZE[][2] = { { 256, 224 }, { 160, 144 }, { 230, 210 } };
	unsigned long most = 0, again = 0;
	int ow, oh;

	/* What a core leaves in the byte beside a dot's colors is not in the picture */
	for (int i = 0; i < 256 * 224; i++) g_game[i] = dot(i % 256, i / 256) | (uint32_t)i * 77 << 24;
	for (int k = 0; k < 16; k++) {
		const bool en = k < 8;

		deck_reset(false, 0);
		for (int i = 0; i < 40; i++) {
			const deck_view v = { .kind = (deck_kind)(k % 8), .ctl = i < 34 ? 1 : (40 - i) / 7., .at = i / 2., .len = 30, .rate = k % 8 == DECK_SLOW ? .5 : 1, .to = i % 8 ? 0 : 12,
			                      .time = "0:17", .title = "Rewind", .say = { "Back", "Pause", "Slow", "Details", "Seek", "Clip", "Rewind" }, .en = en, .word = en ? NULL : in_a_face };
			const uint32_t *o;

			taperow_dots = taperow_drawn = 0;
			deck_put(g_game, 256, 224, 4, 0, 0, DECK_W, DECK_H);
			o = deck_draw(&v, 1000 + (uint64_t)i * 47);
			if (taperow_dots > most) most = taperow_dots;
			if (i > 2) again += taperow_drawn;
			sum(f, NAME[k % 8], i, o, DECK_W * DECK_H);
		}
	}
	/* A game's picture made wider and then higher, a half each; the page in
	 * colors apart and together again; the colors of a picture that stands as
	 * they come back; and the lines over it */
	printf("  a picture with the effect on goes over %.2f pages of dots at most\n", (double)most / (DECK_W * DECK_H));
	ck(most > DECK_W * DECK_H && most < DECK_W * DECK_H * 9 / 2, "a picture of the player's goes over the page less than four and a half times");
	ck(!again, "a drawn word is made at its size once, not for each picture");
	for (int k = 0; k < 3; k++) {
		tape_begin();
		for (int i = 0; i < 80; i++) {
			const tape_look l = { .k = i % 4 == 3 ? 1 : .7, .worn = i % 30 / 29., .forward = i % 5 == 4, .slow = i % 4 == 3, .still = i % 8 == 7 ? 1000 : 0, .still_y = .5,
			                      .slow_ms = (uint64_t)i * 25, .top = "REW <<", .under = "-0:17", .foot = "A GAME", .recap = i % 6 == 5, .bar = .5, .at = i / 90.,
			                      .key = i % 2 ? "X SAVE A CLIP" : NULL, .key_gone = i % 5 / 5. };
			const uint32_t *o = tape_draw(g_game, SIZE[k][0], SIZE[k][1], (size_t)SIZE[k][0] * 4, 4, &l, 7000 + (uint64_t)i * 37, &ow, &oh);

			sum(f, "in a game", k * 100 + i, o, ow * oh);
		}
	}
}

int main(int argc, char **argv)
{
	FILE *f = argc > 1 ? fopen(argv[1], "w") : NULL;

	if (!deck_page()) return 1;
	noise_made();
	words_rule();
	bar_rule();
	page_rule();
	pictures(f);
	if (f) fclose(f);
	tape_free();
	printf("taperow: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail != 0;
}
