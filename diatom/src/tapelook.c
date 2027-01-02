/* A rewind's picture; see tapelook.h. The numbers are for a picture of 320 x
 * 240, the size its look was settled at. */
#include "tapelook.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tapefont.h"
#include "taperow.h"
#include "tapewords.h"

/* Rows of the dark gap between two pictures, 45 of 525 lines */
#define GAP 21
#define NOISE 8192
/* A letter is 5 x 7 dots of 2 x 2, 12 to the next */
#define LETTER 12

/* A line's own page: beside it room for what its smear reads, and as many rows
 * as the tallest line has with that */
#define PAD  32
#define ROWS 112

static struct {
	uint32_t *raw, *out;
	size_t    cap;
	/* Rows in the making, for a picture `wide` dots across (rows_for) */
	int       wide;
	uint8_t  *text;                    /* ROWS of a line's letters, 255 where there is one */
	uint8_t  *color[3], *slid[2];      /* a row's red, green and blue with as much again on each side */
	int16_t  *part[7];
	uint32_t *line[3];
	uint8_t   noise[NOISE];            /* 0 to 255 */
	bool      noisy;
	uint32_t  rnd;
	/* The vertical hold as it slips */
	bool   slip, roll;
	double from, lasts, by, at[10], next;
	unsigned slips;
} T;

/* A picture in the look's own dots, `w` x `h`; each is `z` x `z` of the
 * picture's, which keep their colors: 2 on the player's page, 1 in a game */
typedef struct { uint32_t *px; int w, h, z; } sheet;

static double unit(void)
{
	T.rnd = T.rnd * 1664525u + 1013904223u;
	return (double)(T.rnd >> 8) / 16777216.0;
}

static double hash(int a, int b)
{
	uint32_t h = ((uint32_t)a * 374761393u + (uint32_t)b * 668265263u) * 1274126177u;

	return (double)(h ^ (h >> 13)) / 4294967296.0;
}

static double mod(double a, double n)
{
	a = fmod(a, n);
	return a < 0.0 ? a + n : a;
}

static double clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static double ease(double x) { x = clamp(x, 0.0, 1.0); return x * x * (3.0 - 2.0 * x); }

double tape_speed(uint64_t ms)
{
	const double t = (double)ms;

	return 1.5 + 2.5 * ease((t - 1000.0) / 2000.0) + 2.0 * ease((t - 3000.0) / 2500.0);
}

double tape_worn(double speed) { return clamp((speed - 2.5) / 3.5, 0.0, 1.0); }

void tape_begin(void)
{
	T.slip = false;
	T.next = 0.0;
	if (!T.rnd) T.rnd = 1;
}

unsigned tape_slips(void) { return T.slips; }

static void rows_free(void)
{
	free(T.text);
	T.text = NULL;
	T.wide = 0;
}

/* The rows for a picture `w` dots across, in one piece */
static bool rows_for(int w)
{
	const size_t n = ((size_t)w + 7) & ~(size_t)7, text = (n + 2 * PAD) * ROWS, color = 3 * n, part = (n + 2 * PAD) * sizeof(int16_t);
	uint8_t *p;
	int i;

	if (w <= T.wide) return true;
	rows_free();
	/* All of it is a whole number of eights, so each part lies as it must */
	if (!(p = malloc(text + 5 * color + 7 * part + 3 * n * sizeof(uint32_t)))) return false;
	T.text = p;
	p += text;
	for (i = 0; i < 3; i++, p += color) T.color[i] = p + n;
	for (i = 0; i < 2; i++, p += color) T.slid[i] = p + n;
	for (i = 0; i < 7; i++, p += part) T.part[i] = (int16_t *)(void *)p;
	for (i = 0; i < 3; i++, p += n * sizeof(uint32_t)) T.line[i] = (uint32_t *)(void *)p;
	T.wide = (int)n;
	return true;
}

static void noise_made(void)
{
	int i;

	if (T.noisy) return;
	if (!T.rnd) T.rnd = 1;
	for (i = 0; i < NOISE; i++) T.noise[i] = (uint8_t)(unit() * 256.0);
	T.noisy = true;
}

/* Row `y` of a line's page */
static uint8_t *text_row(int y) { return T.text + (size_t)y * (size_t)(T.wide + 2 * PAD) + PAD; }
static void text_clear(int rows) { memset(T.text, 0, (size_t)rows * (size_t)(T.wide + 2 * PAD)); }

/* How far down the picture has slipped at `t` seconds, in rows. A roll is not
 * even: it catches, slips on by uneven steps, and now and then falls back. */
static double hold_at(double t, double worn, int h)
{
	double u, f;
	int i;

	if (worn < 0.12) { T.slip = false; T.next = t + 0.35; return 0.0; }
	if (T.next == 0.0) T.next = t;
	if (!T.slip && t >= T.next) {
		const double dir = unit() < 0.5 ? -1.0 : 1.0;

		T.slip = true;
		T.slips++;
		T.from = t;
		T.roll = unit() >= 0.5;
		if (T.roll) {
			T.lasts = 0.95 - 0.2 * worn;
			T.by = dir;
			T.at[0] = 0.0;
			for (i = 1; i < 10; i++)
				T.at[i] = T.at[i - 1] + (i > 1 && unit() < 0.2 ? -0.35 : 0.35 + unit() * 1.5);
			for (i = 0; i < 10; i++) T.at[i] /= T.at[9] > 0.0 && i < 9 ? T.at[9] : 1.0;
			T.at[9] = 1.0;
		} else {
			T.lasts = 0.1 + unit() * 0.12;
			T.by = dir * (50.0 + unit() * 110.0) * h / 240.0;
		}
	}
	if (!T.slip) return 0.0;
	u = (t - T.from) / T.lasts;
	if (u >= 1.0 || u < 0.0) {
		T.slip = false;
		T.next = t + (1.5 - 0.8 * worn) * (0.6 + unit() * 0.8);
		return 0.0;
	}
	if (!T.roll) return T.by;
	i = (int)(u * 9.0);
	if (i > 8) i = 8;
	f = fmin(1.0, (u * 9.0 - i) * 1.7);
	return T.by * (h + GAP) * (T.at[i] + (T.at[i + 1] - T.at[i]) * f);
}

/* A line is letters of tapefont.h, a drawn one (tapewords.h), or both */
typedef struct {
	const char *s;
	int n;
	const tape_word *m;
} run;
#define RUNS 3

/* The drawn line for `t`, the same words in English: all of it, but for a
 * number at its end ("TRY 3") or the keys at its start ("SELECT+L2 TO GO
 * BACK", "X SAVE A CLIP"). `with` is the other line of the two, whose words go
 * with it. */
static int runs_of(const char *t, const char *with, int line, bool plain, run *r)
{
	const size_t n = strlen(t);
	const char *sp;
	const tape_word *m;
	char both[64];

	r[0] = (run){ t, (int)n, NULL };
	if (!n || !tapewords_on()) return 1;
	if (with && *with && (size_t)snprintf(both, sizeof both, "%s\n%s", line ? with : t, line ? t : with) < sizeof both &&
	    (m = tapewords_find(both, strlen(both), line, plain))) {
		r[0].m = m;
		return 1;
	}
	if ((m = tapewords_find(t, n, 0, plain))) {
		r[0].m = m;
		return 1;
	}
	if ((sp = strrchr(t, ' ')) && isdigit((unsigned char)sp[1]) && (m = tapewords_find(t, (size_t)(sp - t), 0, plain))) {
		r[0].m = m;
		r[1] = (run){ sp, (int)strlen(sp), NULL };
		return 2;
	}
	if ((!strncmp(t, "SELECT+", 7) || t[1] == ' ') && (sp = strchr(t, ' ')) && (m = tapewords_find(sp + 1, strlen(sp + 1), 0, plain))) {
		r[0].n = (int)(sp + 1 - t);
		r[1] = (run){ sp + 1, (int)strlen(sp + 1), m };
		return 2;
	}
	return 1;
}

/* How wide a drawn line is with its capitals `cap` high */
static int drawn_w(const tape_word *m, double cap) { return (int)ceil(m->w * cap / m->cap_h); }

static int runs_w(const run *r, int n, int s, double cap)
{
	int i, w = 0;

	for (i = 0; i < n; i++) w += r[i].m ? drawn_w(r[i].m, cap) : r[i].n * LETTER * s;
	return w;
}

/* A drawn line at a size of its own, `w` x `h`, each dot the mean of what it
 * covers */
static bool drawn_at(uint8_t *to, int w, int h, const tape_word *m, double z)
{
	float *row = malloc((size_t)w * 2 * sizeof *row), *sum = row + w;
	int i, j, u, v, had = -1;

	if (!row) return false;
#ifdef TAPEROW_COUNT
	taperow_drawn++;
#endif

	for (j = 0; j < h; j++, to += w) {
		const double b0 = j * z, b1 = fmin(m->h, (j + 1) * z);

		for (i = 0; i < w; i++) sum[i] = .5f;
		for (v = (int)b0; v < m->h && v < b1; v++) {
			const float much = (float)((fmin(b1, v + 1) - fmax(b0, v)) / (b1 - b0));

			/* The row two of them share is read once */
			for (i = 0; had != v && i < w; i++) {
				const uint8_t *s = m->px + (size_t)v * (size_t)m->w;
				const float a0 = (float)(i * z), a1 = fminf((float)m->w, (float)((i + 1) * z));
				const int first = (int)a0, last = (int)ceilf(a1) - 1;
				int whole = 0;

				if (a1 <= a0) { row[i] = 0; continue; }
				if (last <= first) { row[i] = s[first]; continue; }
				for (u = first + 1; u < last; u++) whole += s[u];
				row[i] = (s[first] * ((float)(first + 1) - a0) + (float)whole + s[last] * (a1 - (float)last)) / (a1 - a0);
			}
			had = v;
			for (i = 0; i < w; i++) sum[i] += row[i] * much;
		}
		for (i = 0; i < w; i++) to[i] = (uint8_t)sum[i];
	}
	free(row);
	return true;
}

/* What a space as wide as it is asked for has (space_of) */
static const uint8_t NOTHING[DECK_W];

/* Those drawn last, kept: a line is the same from one picture to the next. One
 * is known by all of its dots and its size, as whoever draws them can have
 * another word at the same place in memory by then. */
#define KEPT 48
static struct { uint64_t of; unsigned used; size_t cap; uint8_t *px; } g_kept[KEPT];
static unsigned g_kept_use;

static const uint8_t *drawn_kept(const tape_word *m, int w, int h, double z)
{
	const size_t n = (size_t)m->w * (size_t)m->h, need = (size_t)w * (size_t)h;
	uint64_t of = 0xcbf29ce484222325u, v;
	size_t i;
	int old = 0;

#define MIX(V) (of = (of ^ (V)) * 0x9e3779b97f4a7c15u, of ^= of >> 29)
	memcpy(&v, &z, sizeof v);
	MIX(v);
	MIX((uint64_t)(unsigned)m->w << 32 | (unsigned)m->h);
	for (i = 0; i + 8 <= n; i += 8) { memcpy(&v, m->px + i, 8); MIX(v); }
	for (; i < n; i++) MIX(m->px[i]);
#undef MIX
	for (i = 0; i < KEPT; i++) {
		if (g_kept[i].used && g_kept[i].of == of) { g_kept[i].used = ++g_kept_use; return g_kept[i].px; }
		if (g_kept[i].used < g_kept[old].used) old = (int)i;
	}
	if (need > g_kept[old].cap) {
		free(g_kept[old].px);
		g_kept[old].cap = (g_kept[old].px = malloc(need)) ? need : 0;
	}
	g_kept[old].used = 0;
	if (!g_kept[old].px || !drawn_at(g_kept[old].px, w, h, m, z)) return NULL;
	g_kept[old].of = of;
	g_kept[old].used = ++g_kept_use;
	return g_kept[old].px;
}

/* One put on the line's page, `W` across and `H` down, its capitals' top at
 * `y` and `cap` high */
static void put_drawn(int W, int H, const tape_word *m, int left, int y, double cap)
{
	const double z = (double)m->cap_h / cap;
	const int w = drawn_w(m, cap), top = y - (int)lround(m->cap_y / z), h = (int)ceil(m->h / z);
	const uint8_t *s;
	int i, j;

	if (m->px == NOTHING || w < 1 || h < 1 || !(s = drawn_kept(m, w, h, z))) return;
	for (j = top < 0 ? -top : 0; j < h && top + j < H; j++) {
		uint8_t *o = text_row(top + j);

		for (i = left < 0 ? -left : 0; i < w && left + i < W; i++)
			if (s[j * w + i] > o[left + i]) o[left + i] = s[j * w + i];
	}
}

/* A recap has at most 24 letters on a line (last_time, tape_name).
 * A six-dot advance and seven rows match the native 12 x 14 cell.
 * Only a bitmap line that would run off the picture needs a mask.
 * put_drawn then averages its dots exactly as for a translation. */
#define RECAP_CHARS 24
#define DOTS_PER_LETTER (6 * 7)
static void recap_mask(run *r, tape_word *m, uint8_t *alpha)
{
	const int width = r->n * 6;

	for (int y = 0; y < 7; y++)
		for (int i = 0; i < r->n; i++) {
			const unsigned bits = FONT[r->s[i] & 127][y];

			for (int x = 0; x < 6; x++)
				alpha[y * width + 6 * i + x] = x < 5 && (bits & (16u >> x)) ? 255 : 0;
		}
	*m = (tape_word){ width, 7, 0, 7, alpha };
	r->m = m;
}

/* All of a line that are the recorder's letters, so that they can be smaller;
 * false where there are more of them than `alpha` has room for */
static bool recap_masks(run *r, int n, tape_word masks[RUNS], uint8_t alpha[RECAP_CHARS * DOTS_PER_LETTER])
{
	int used = 0;

	for (int i = 0; i < n; i++) {
		if (r[i].m || !r[i].n) continue;
		if (r[i].n > RECAP_CHARS - used) return false;
		recap_mask(&r[i], &masks[i], alpha + used * DOTS_PER_LETTER);
		used += r[i].n;
	}
	return true;
}

/* The grain of a row of `n` dots from `x` on: the noise from `at`, `each` dots
 * to one of it */
static const uint8_t *grain_row(int at, int x, int n, int each)
{
	uint8_t *o = T.slid[0];

	for (int i = x / each, left = n + x % each; left > 0; i++, left -= each, o += each) memset(o, T.noise[(i + at) & (NOISE - 1)], (size_t)each);
	return T.slid[0] + x % each;
}

/* ---- the recorder's words ----
 *
 * Never crisp: a tape holds little detail across, so each line of them is
 * smeared sideways, its red and blue lie a little to each side, a faint ghost
 * follows and there is grain. Their light is even: they never dim and come
 * back. A dark edge around them, and the bright
 * parts of the picture behind them dimmed, keep them readable on a white
 * game (a Game Boy's); a dark picture is left as it is. Put in the picture before the lines, which
 * bend them with it. */
static void words(const sheet *S, run *r, int n, bool right, int y, int s, uint64_t ms, double gone, bool recap, int times)
{
	const int w = S->w, h = S->h;
	const int tick = (int)(ms / 50);
	const float a = 0.9f * (float)(1.0 - clamp(gone, 0.0, 1.0));
	int i, j, q, u, v, x, yy, ch, drawn = 0, wide, left, at;
	double cap = 14.0 * s;
	static const int SMEAR[4] = { TR_QB(.22), TR_QB(.36), TR_QB(.2), TR_QB(.22) };

	/* In Last Time On the search bar can pull a row 20 pixels to the
	 * left (k=.7, worn=0). Leave room for the color split, outline,
	 * shake and trailing ghost too. Use the picture after its own upscale. */
	const int start = recap ? 28 : 14, end = recap ? 18 : 14;
	const int room = w - start - end;
	uint8_t alpha[RECAP_CHARS * DOTS_PER_LETTER];
	tape_word masks[RUNS];

	if (recap && runs_w(r, n, s, cap) > room && !recap_masks(r, n, masks, alpha)) return;
	for (i = 0; i < n; i++) drawn += r[i].m != NULL;
	while (drawn && cap > (recap ? .5 : 7.0) && runs_w(r, n, s, cap) > room) cap -= .5;
	wide = runs_w(r, n, s, cap);
	if (recap && wide > room) return;
	left = right ? w - end - wide + (drawn || recap ? 0 : 2 * s) : start;

	/* Below the native cell height the normal five-pixel blur spans
	 * adjacent letters. Keep a sharper center while retaining tape grain,
	 * the dark outline and the moving color fringe. */
	const bool narrow = recap && cap < 12;
	const int over = drawn ? 7 * s : 0;
	const int x1 = left + wide, X0 = left - 8 < 8 ? 8 : left - 8;
	const int X1 = x1 + 10 > w - 8 ? w - 8 : x1 + 10, Y0 = y - 3 - over, Y1 = y + 14 * s + 3 + over;

	if (a < .01f || Y0 < 1 || Y1 >= h - 1 || X1 <= X0) return;
	/* The line's page begins two rows over it */
	const int up = Y0 - 2, n8 = (X1 - X0 + 7) & ~7;
	int16_t *soft = T.part[0], *ramp = T.part[1];
	const taperow_mask m = { T.part[2], T.part[3], { T.part[4], T.part[5], T.part[6] } };
	const size_t across = (size_t)(T.wide + 2 * PAD);
	const q8 much = q8_all(TR_Q(a)), fade = q8_all(TR_QB(.24)), least = q8_all(TR_Q(.76)), most = q8_all(TR_Q(.96));

	text_clear(Y1 - Y0 + 4);
	for (at = left; n > 0; n--, r++) {
		if (r->m) {
			put_drawn(w, Y1 - Y0 + 4, r->m, at, y - up, cap);
			at += drawn_w(r->m, cap);
			continue;
		}
		for (i = 0; i < r->n; i++)
			for (j = 0; j < 7; j++)
				for (q = 0; q < 5; q++) {
					if (!((FONT[r->s[i] & 127][j] >> (4 - q)) & 1)) continue;
					for (v = 0; v < 2 * s; v++)
						for (u = 0; u < 2 * s; u++) {
							x = at + (i * LETTER + q * 2) * s + u;
							if (x >= 0 && x < w) text_row(y - up + j * 2 * s + v)[x] = 255;
						}
				}
		at += r->n * LETTER * s;
	}
	/* How much of what is behind them is dimmed, across: less at the ends */
	for (x = 0; x < n8; x++) {
		const int in = x < X1 - X0 - 1 - x ? x : X1 - X0 - 1 - x;

		ramp[x] = in < 0 ? 0 : (int16_t)TR_Q(fmin(1.0, (in + 1) / 7.0));
	}
	for (yy = Y0; yy < Y1; yy++) {
		const int g = T.noise[(yy * 31 + tick * 197) & (NOISE - 1)], sh = g < 26 ? -1 : g > 229 ? 1 : 0;
		const int down = yy - Y0 < Y1 - 1 - yy ? yy - Y0 : Y1 - 1 - yy;
		const q8 dim = q8_all(TR_QB(.72 * fmin(1.0, (down + 1) / 4.0) * a * 32767 / 32768));
		/* The row, its dot `x` the one that stands at `x` + sh, and its smear */
		const uint8_t *c = text_row(yy - up) + X0 + sh, *over2 = c - 2 * across, *under2 = c + 2 * across;
		const uint8_t *still = c - sh;
		const int16_t *o = soft + 8 + sh;

		const uint8_t *grain = grain_row(yy * 131 + tick * 613, X0, n8, 2);

		taperow_soft(soft, still - 8, still - 8 - across, still - 8 + across, n8 + 16, 1, SMEAR);
		for (x = 0; x < n8; x += 8) {
			const q8 around = q8_mul(q8_four(over2 + x, under2 + x, over2 + x - 2, under2 + x + 2), q8_all(TR_QB(.6)));
			const q8 edge = q8_add(q8_add(q8_add(q8_at(o + x - 3), q8_at(o + x - 1)), q8_add(q8_at(o + x + 1), q8_at(o + x + 3))), q8_add(around, around));
			const q8 one = narrow ? q8_add(q8_add(q8_byte(still + x), q8_mul(q8_byte(still + x), q8_all(TR_QB(.1)))), q8_mul(q8_at(o + x), q8_all(TR_Q(.12))))
			                      : q8_add(q8_mul(q8_at(o + x), q8_all(TR_Q(.95))), q8_mul(q8_at(o + x - 6), q8_all(TR_Q(.2))));
			const q8 lit = q8_mul(q8_add(least, q8_mul(q8_byte(grain + x), fade)), much);

			q8_to(m.cut + x, q8_mul(q8_min(q8_mul(edge, q8_all(TR_Q(.9))), q8_all(TR_Q(.85))), much));
			q8_to(m.dim + x, q8_mul(q8_at(ramp + x), dim));
			for (ch = 0; ch < 3; ch++)
				q8_to(m.lit[ch] + x, q8_mul(q8_min(q8_add(q8_mul(q8_at(o + x + (ch - 1) * 2), q8_all(narrow ? TR_Q(.25) : TR_Q(.7))), one), most), lit));
		}
		/* The last eight can go on past its end: nothing there is touched */
		for (x = X1 - X0; x < n8; x++) m.cut[x] = m.lit[0][x] = m.lit[1][x] = m.lit[2][x] = 0;
		for (i = 0; S->z > 1 && i < 5; i++) {
			int16_t *p = T.part[2 + i];

			for (x = n8 - 1; x >= 0; x--) p[2 * x] = p[2 * x + 1] = p[x];
		}
		for (j = 0; j < S->z; j++)
			taperow_put(S->px + ((size_t)(yy * S->z + j) * (size_t)w + (size_t)X0) * (size_t)S->z, &m, n8 * S->z, times);
	}
}

static int plain_width(const tape_word *const *m, int n, double cap, int space)
{
	int wide = 0;

	for (int i = 0; i < n; i++) wide += m[i] ? drawn_w(m[i], cap) : space;
	return wide;
}

/* A recap that does not fit on one line can break before the footer.
 * Keep the title and the skip instruction whole, with the same edge. */
static void recap_row(const tape_word *const *m, int n, int s, int w, int y)
{
	double cap = 10.0 * s;
	int wide, space, x;

	for (;;) {
		space = (int)ceil(cap * .4);
		wide = plain_width(m, n, cap, space);
		if (wide <= w - 20) break;
		if (cap <= .5) return;
		cap -= .5;
	}
	x = w - 10 - wide;
	for (int i = 0; i < n; i++) {
		if (m[i]) put_drawn(w, 52 * s, m[i], x, y, cap);
		x += m[i] ? drawn_w(m[i], cap) : space;
	}
}

/* The same words with VHS Effect off, white with a dark edge. */
static void plainly(const sheet *S, const tape_look *l, int s)
{
	const int w = S->w, h = S->h;
	const char *part[3] = { l->gone < .5 ? l->top : NULL, l->gone < .5 ? l->under : NULL, l->foot_gone < .5 ? l->foot : NULL };
	const tape_word *m[48];
	int n = 0, i, k, x, y, wide = 0, separator = -1, bottom = 32 * s;
	double cap = 10.0 * s;
	const int space = 4 * s;

	for (i = 0; i < 3; i++) {
		run r[RUNS];
		int got, had = n;

		if (!part[i] || !*part[i]) continue;
		/* The second line of two that are one */
		got = runs_of(part[i], i == 0 ? l->under : i == 1 ? l->top : NULL, i == 1, true, r);
		if (i == 2 && n && n < 48) separator = n;
		if (n && n < 48) m[n++] = i == 2 ? tapewords_find("|", 1, 0, true) : NULL;
		for (k = 0; k < got; k++) {
			int c;

			if (r[k].m) {
				if (n < 48) m[n++] = r[k].m;
				continue;
			}
			/* What has no drawing (an arrow) is left out */
			for (c = 0; c < r[k].n && n < 48; c++) {
				const tape_word *one = tapewords_find(r[k].s + c, 1, 0, true);

				if (one || r[k].s[c] == ' ') m[n++] = one;
			}
		}
		if (n == had + 1 && had) n = had;
	}
	if (!n || h < 40 * s) return;
	if (l->recap) {
		bottom = 52 * s;
		if (h <= bottom) return;
		text_clear(bottom + 1);
		if (separator > 0 && separator + 1 < n && plain_width(m, n, 7.0 * s, 3 * s) > w - 20) {
			recap_row(m, separator, s, w, 12 * s);
			recap_row(m + separator + 1, n - separator - 1, s, w, 32 * s);
		} else {
			recap_row(m, n, s, w, 12 * s);
		}
	} else {
		for (;; cap -= .5) {
			wide = plain_width(m, n, cap, space);
			if (wide <= w - 20 || cap <= 6.0) break;
		}
		text_clear(34 * s);
		for (x = w - 10 - wide, i = 0; i < n; i++) {
			if (m[i]) put_drawn(w, bottom, m[i], x, 12 * s, cap);
			x += m[i] ? drawn_w(m[i], cap) : space;
		}
	}
	for (y = 1; y < bottom; y++) {
		const uint8_t *t = text_row(y), *up = text_row(y - 1), *dn = text_row(y + 1);
		uint32_t *px = S->px + (size_t)y * (size_t)w;

		for (x = 1; x < w - 1; x++) {
			const int all = t[x - 1] + t[x + 1] + up[x] + dn[x] + up[x - 1] + dn[x + 1] + up[x + 1] + dn[x - 1] + t[x];
			const float one = (float)t[x] / 255.0f, edge = fminf(1.0f, (float)all / 255.0f);
			uint32_t c, o = 0;

			if (!all) continue;
			c = px[x];
			for (i = 0; i < 24; i += 8)
				o |= (uint32_t)((float)((c >> i) & 255) * (1.0f - .8f * edge) * (1.0f - one) + 240.0f * one) << i;
			px[x] = o;
		}
	}
}

/* ---- the tape ---- */

/* A row of `from` in the color planes, and beside it as much of its first and
 * its last dot as `least` and `most`, the farthest a color is taken from */
static void row_of(const sheet *S, int y, int least, int most)
{
	const int z = S->z, n = S->w * z;
	int i, x;

	taperow_split(T.color[0], T.color[1], T.color[2], S->px + (size_t)y * (size_t)n, n);
	for (i = 0; i < 3; i++) {
		uint8_t *c = T.color[i];

		for (x = -1; x >= least * z; x--) c[x] = c[x + z];
		for (x = n; x < n + most * z; x++) c[x] = c[x - z];
	}
}

/* The noise's own row for `y`: where it starts */
static int noise_at(int y, int tick) { return y * 83 + tick * 977; }

/* Four dots of a row, and their own of the picture, in one color */
static void four(const sheet *S, uint32_t *to, int i, uint32_t c)
{
	const int n = S->w * S->z;

	for (int x = i * 4 * S->z; x < (i + 1) * 4 * S->z && x < n; x++) to[x] = c;
}

/* White where the noise of a row is under `much` */
static void specks(const sheet *S, uint32_t *to, int at, int much, int light, uint32_t top)
{
	const uint32_t v = (uint32_t)((225 * light) >> 8);

	for (int i = 0; much > 0 && i * 4 < S->w; i++)
		if (T.noise[(i + at) & (NOISE - 1)] < much) four(S, to, i, top << 24 | v << 16 | v << 8 | v);
}

/* The dark gap between two pictures, four dots of it at `i` */
static void gap_at(const sheet *S, uint32_t *to, int i, int at, int light, uint32_t top)
{
	const int nz = T.noise[(i + at) & (NOISE - 1)], v = nz < 5 ? 110 : 8 + (nz * 26 >> 8), b = nz < 5 ? 110 : v + 4;

	four(S, to, i, top << 24 | (uint32_t)((v * light) >> 8) << 16 | (uint32_t)((v * light) >> 8) << 8 | (uint32_t)((b * light) >> 8));
}

static int within(int v, int most) { return v < -most ? -most : v > most ? most : v; }

/* `S` as the tape shows it, in `out`, its top byte `top` */
static void lines(const sheet *S, uint32_t *out, const tape_look *l, double sec, uint32_t top)
{
	const int w = S->w, h = S->h, z = S->z;
	const double k = l->k, worn = l->worn, wk = worn * k, t = l->forward ? -sec : sec;
	const int tick = (int)floor(sec * 30.0), H2 = h + GAP, foot = 9 + (int)lrint(13.0 * worn);
	const double bend = 56.0 * worn, dim = 1.0 - .14 * wk;
	const int split = (int)lrint((2.0 + 3.0 * worn) * k), drain = (int)(256.0 * fmin(1.0, .3 * k + .6 * wk));
	const double bar[4][3] = {
		{ mod(-t * 150.0, h + 60) - 30.0, 13.0, 1.0 },
		{ mod(-t * 95.0 + 140.0, h + 60) - 30.0, 8.0, .8 },
		{ mod(-t * 210.0 + 70.0, h + 60) - 30.0, 6.0 + 9.0 * worn, worn },
		{ mod(-t * 125.0 + 215.0, h + 60) - 30.0, 5.0 + 8.0 * worn, worn * .9 },
	};
	const double slipped = hold_at(sec, worn, h);
	const int vy = (int)lrint(slipped + (hash(tick, 9) - .5) * 3.0 * wk);
	const int tears = (int)lrint(5.0 * worn), drops = (int)lrint(7.0 * wk);
	int x, y, i;

	for (y = 0; y < h; y++) {
		const int sy = (int)mod(y + vy, H2);
		const bool gap = sy >= h;
		const int at = noise_at(y, tick);
		double m = 0.0, d, near = 0.0, speck = 0.0;
		int dx, light, sp, j;

		for (i = 0; i < 4; i++) m = fmax(m, bar[i][2] - (bar[i][2] > 0.0 ? fabs(y - bar[i][0]) / bar[i][1] * bar[i][2] : 0.0));
		d = sin(y * .045 + t * 7.0) * (1.6 + 4.5 * worn) + sin(y * .11 - t * 11.0) * 3.0 * worn + sin(y * .4 + t * 31.0) * .5 +
		    m * (10.0 + hash(y >> 1, tick) * (16.0 + 14.0 * worn));
		if (!gap && sy > h - foot) d += (sy - h + foot) * 3.2;
		if (sy < bend) { const double q = 1.0 - sy / bend; d += q * q * 34.0 * worn * sin(sy * .13 + t * 9.0); }
		/* Beside the gap the lines have not settled: thrown about, more the
		 * nearer they are, and the gap's edges are ragged */
		if (T.slip) near = fmax(0.0, 1.0 - (gap ? 0.0 : fmin(sy, h - 1 - sy)) / 16.0);
		if (near > 0.0) d += near * near * (hash(y, tick) - .35) * 70.0;
		for (i = 0; i < tears; i++) {
			const double a = hash(i + 120, tick >> 1) * h;

			if (y >= a && y < a + 2.0 + hash(i + 160, tick >> 1) * 7.0) d += (hash(i + 200, tick >> 1) - .5) * 50.0 * worn;
		}
		dx = (int)lrint(d * k);
		if (near > .2 || gap) speck = gap ? fmax(0.0, 1.0 - fmin(sy - h, H2 - 1 - sy) / 5.0) * .3 : near * near * .3;
		if (m > .25) speck = fmax(speck, m * .3 * k);
		if (worn > 0.0 && !gap && sy > h - foot * .55) speck = fmax(speck, .35 * wk);
		sp = (int)(speck * 256.0);
		light = (int)(256.0 * ((y & 1) ? 1.0 - .2 * k : 1.0) * dim);

		for (j = 0; j < z; j++) {
			uint32_t *dst = out + (size_t)(y * z + j) * (size_t)(w * z);

			if (!gap) {
				const int r = within(dx + split, w), g = within(dx, w), b = within(dx - split, w);

				row_of(S, sy * z + j, b < 0 ? b : 0, r > 0 ? r : 0);
				taperow_join(dst, T.color[0] + r * z, T.color[1] + g * z, T.color[2] + b * z, w * z, drain, light, top);
			}
			for (x = 0; (gap || near > 0.0) && x < w; x += 16) {
				const int ragged = near > 0.0 ? (int)(hash(x >> 4, tick + 7) * 6.0 * near) : 0;

				if (!gap && sy >= ragged && sy < h - ragged) continue;
				for (i = x / 4; i < x / 4 + 4; i++) gap_at(S, dst, i, at, light, top);
			}
			specks(S, dst, at, sp, light, top);
		}
	}
	/* White dropouts: the tape's signal lost for a moment, fading along it */
	for (i = 0; i < drops; i++) {
		const int at = (int)(hash(i, tick) * h), from = (int)(hash(i + 40, tick) * w), n = 14 + (int)(hash(i + 80, tick) * 60.0);

		for (x = from * z; x < (from + n) * z && x < w * z; x++) {
			const int f = 256 - (x / z - from) * 256 / n;
			int ch, j;

			for (j = 0; j < z; j++) {
				uint32_t *p = &out[(size_t)(at * z + j) * (size_t)(w * z) + (size_t)x], c = *p, o = top << 24;

				for (ch = 0; ch < 24; ch += 8) {
					const int v = (int)(c >> ch) & 255;

					o |= (uint32_t)(v + (((240 - v) * f) >> 8)) << ch;
				}
				*p = o;
			}
		}
	}
}

/* Slow motion, as the recorders' own manuals tell of it: a noise bar until the
 * tracking settles (Hitachi), and a picture that shakes up and down (Sharp).
 * The bar drifts off the bottom within two seconds. False where nothing of it is
 * left and `S` is the picture. */
static bool slowed(const sheet *S, uint32_t *out, const tape_look *l, uint64_t ms, uint32_t top)
{
	const int w = S->w, h = S->h, z = S->z;
	static const int shakes[8] = { 0, 1, 0, -1, 0, 1, 1, 0 };
	const double t = (double)l->slow_ms, past = l->still ? clamp((t - l->still) / 400.0, 0.0, 1.0) : 0.0;
	const double k = l->k * (1.0 - clamp(l->still ? past : l->gone, 0.0, 1.0));
	const int tick = (int)(ms % 3600000u / 33), vy = k < .05 ? 0 : shakes[(tick >> 1) & 7];
	const double by = l->still ? h * l->still_y + pow(fmin(1.0, t / l->still), 1.6) * h * (1.15 - l->still_y)
	                           : h * .45 + pow(fmin(1.0, t / 1700.0), 1.6) * h * .75;
	/* A still picture's colors come back together as its noise goes */
	const int slip = l->still ? (int)(256.0 * (1.0 - past)) : 256;
	int x, y, j;

	if (k <= 0.0 && !slip) return false;
	for (y = 0; y < h; y++) {
		const int sy = y + vy < 0 ? 0 : y + vy >= h ? h - 1 : y + vy;
		const double m = fmax(0.0, 1.0 - fabs(y - by) / 11.0) * k, foot = y > h - 4 ? .5 * k : 0.0;
		const int dx = (int)lrint(m * (6.0 + hash(y >> 1, tick) * 22.0) + foot * 8.0);
		const int light = (int)(256.0 * ((y & 1) ? 1.0 - .14 * k : 1.0)), drain = (int)(256.0 * (.16 * k + .5 * m));
		const int sp = (int)((m * .45 + foot * .4) * 256.0);

		for (j = 0; j < z; j++) {
			uint32_t *dst = out + (size_t)(y * z + j) * (size_t)(w * z);
			const int bent = within(dx, w);
			const uint8_t *r = T.color[0] + bent * z, *g = T.color[1] + bent * z, *b = T.color[2] + bent * z;

			/* Red from the dot after, blue from the one before */
			row_of(S, sy * z + j, -1, bent + 1);
			if (slip >= 256) {
				r += z;
			} else if (slip > 0) {
				taperow_near(T.slid[0], r, r + z, w * z, slip);
				r = T.slid[0];
			}
			if (bent > 0 || (slip > 0 && slip < 256)) {
				taperow_near(T.slid[1], b, b - z, w * z, slip);
				/* Past its end a row is its last dot, and that one's blue */
				for (x = (w - bent) * z; x < w * z; x++) {
					const int was = T.color[2][(w - 1) * z + x % z], before = T.color[2][(w - 2) * z + x % z];

					T.slid[1][x] = (uint8_t)(was + (before - was) * slip / 256);
				}
				b = T.slid[1];
			} else if (slip) {
				b -= z;
			}
			taperow_join(dst, r, g, b, w * z, drain, light, top);
			specks(S, dst, noise_at(y, tick), sp, light, top);
		}
	}
	return true;
}

/* The time bar: straight whatever the tape does, and lit as the words are
 * (words): smeared sideways, red and blue to each side, a ghost and
 * grain */
#define BAR_H 24
#define BAR_V(V) ((int)((V) * 200.0 + .5))      /* of a byte: its brightest is over 1 */
#define BAR_Q(V) TR_Q((V) * .64)                 /* and back, to half of Q15's, for a sum over 1 */
static void lit_bar(const sheet *S, int Y, int x0, int x1, double a0, double a1, double a2, double on, uint64_t ms)
{
	static const int SMEAR[4] = { BAR_Q(.26), BAR_Q(.36), BAR_Q(.2), BAR_Q(.24) };
	const int w = S->w, tick = (int)(ms / 50), len = x1 - x0;
	const double a = .91 * on;
	const int at = x0 + (int)(clamp(a0, 0, 1) * len);
	const int from = x0 + (int)(clamp(a1, 0, 1) * len), to = x0 + (int)(clamp(a2, 0, 1) * len);
	const size_t across = (size_t)(T.wide + 2 * PAD);
	const q8 fade = q8_all(TR_QB(.26)), least = q8_all(TR_Q(.74));
	const taperow_mask m = { T.part[2], T.part[3], { T.part[4], T.part[5], T.part[6] } };
	int16_t *soft = T.part[0], *ramp = T.part[1];
	int x, y, c;

	if (on < .01) return;
	/* On the line's page, with four rows over it and four under */
	text_clear(BAR_H + 8);
	for (y = 0; y < BAR_H; y++) {
		uint8_t *o = text_row(y + 4);

		for (x = x0; y >= 9 && y < 15 && x < x1; x++)
			o[x] = x < at ? BAR_V(.9) : a2 > 0 && x >= from && x <= to ? BAR_V(.58) : BAR_V(.27);
		if (a2 > 0 && y >= 5 && y < 19) o[from] = o[from + 1] = o[to] = o[to + 1] = BAR_V(.95);
		if (y >= 3 && y < 21) memset(o + at - 3, BAR_V(1.15), 7);
	}
	/* A soft dark bed, so what is not played yet shows on a bright picture */
	for (x = 0; x < w; x++) {
		const int in = x - x0 + 17 < x1 + 16 - x ? x - x0 + 17 : x1 + 16 - x;

		ramp[x] = in <= 0 ? 0 : (int16_t)TR_Q(fmin(1, in / 14.));
	}
	memset(m.dim, 0, (size_t)w * sizeof *m.dim);
	for (y = 0; y < BAR_H; y++) {
		const uint8_t *row = text_row(y + 4);
		const q8 bed = q8_all(TR_Q(.78 * fmin(1, fmin(y + 1, BAR_H - y) / 7.) * on));
		const q8 much = q8_all(TR_Q(a * ((y >> 1) & 1 ? .84 : 1)));
		const uint8_t *grain = grain_row((y >> 1) * 131 + tick * 613, 0, w, 4);

		taperow_soft(soft, row - 16, row - 16 - 2 * across, row - 16 + 2 * across, w + 24, 2, SMEAR);
		for (x = 0; x + 8 <= w; x += 8) {
			const int16_t *o = soft + 16 + x;
			const q8 half = q8_add(q8_add(q8_add(q8_at(o - 6), q8_at(o)), q8_at(o + 6)), q8_mul(q8_two(row + x - 4 * across, row + x + 4 * across), q8_all(BAR_Q(.6))));
			const q8 edge = q8_add(half, half), before = q8_byte(row + x - 12), dark = q8_mul(q8_at(ramp + x), bed);
			const q8 one = q8_add(q8_mul(q8_at(o), q8_all(TR_Q(.4))), q8_mul(q8_at(o - 12), q8_all(TR_Q(.18))));
			const q8 cut = q8_where(q8_mul(q8_min(q8_mul(edge, q8_all(TR_Q(.85))), q8_all(TR_Q(.8))), q8_all(TR_Q(a))), edge, TR_Q(.01), before);
			const q8 lit = q8_mul(q8_add(least, q8_mul(q8_byte(grain + x), fade)), much);

			q8_to(m.cut + x, q8_add(dark, q8_sub(cut, q8_mul(dark, cut))));
			for (c = 0; c < 3; c++) {
				const q8 k = q8_mul(q8_add(q8_mul(q8_at(o + (c - 1) * 4), q8_all(TR_Q(.75))), one), lit);

				q8_to(m.lit[c] + x, q8_where(q8_min(q8_add(k, k), q8_all(TR_Q(.96))), edge, TR_Q(.01), before));
			}
		}
		taperow_put(S->px + (size_t)(Y + y) * (size_t)w, &m, w & ~7, 1);
	}
}

/* A time bar: dark, what is played lighter, and a mark where it is */
static void timebar(uint32_t *px, int w, int h, int s, const tape_look *l)
{
	const int x0 = 14 * s, x1 = w - 14 * s, tall = 3 * s, y0 = h - 10 * s, len = x1 - x0;
	const double on = clamp(l->bar, 0.0, 1.0);
	const int at = x0 + (int)lrint(clamp(l->at, 0.0, 1.0) * len);
	int x, y;

	if (on <= 0.0 || len < 20 || y0 < tall + 3 * s) return;
	for (y = y0 - 3 * s; y < y0 + tall + 3 * s; y++)
		for (x = x0 - 2 * s; x < x1 + 2 * s; x++) {
			const bool mark = x >= at - s && x <= at + s, track = y >= y0 && y < y0 + tall && x >= x0 && x < x1;
			const bool rim = y >= y0 - s && y < y0 + tall + s && x >= x0 - s && x < x1 + s;
			double to_v, much;
			uint32_t c, o = 0;
			int ch;

			if (mark) { to_v = 255.0; much = 1.0; }
			else if (track) { to_v = x < at ? 225.0 : 90.0; much = .85; }
			else if (rim) { to_v = 0.0; much = .55; }
			else continue;
			c = px[y * w + x];
			for (ch = 0; ch < 24; ch += 8)
				o |= (uint32_t)((double)((c >> ch) & 255) * (1.0 - much * on) + to_v * much * on) << ch;
			px[y * w + x] = o;
		}
}

static inline uint32_t rgb565(uint32_t v)
{
	const uint32_t r = v >> 11, g = v >> 5 & 63, b = v & 31;

	return (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
}

/* The look's three lines; the foot's is a row higher where a key has the last */
#define FOOT_UP 34
#define ROW_UP  22
static void said(const sheet *S, const tape_look *l, int s, uint64_t ms)
{
	const int foot = S->h - (l->key ? FOOT_UP + ROW_UP : FOOT_UP) * s;
	run r[RUNS];

	if (l->top && *l->top) words(S, r, runs_of(l->top, l->under, 0, false, r), true, 14 * s, s, ms, l->gone, l->recap, 1);
	if (l->under && *l->under) words(S, r, runs_of(l->under, l->top, 1, false, r), true, 36 * s, s, ms, l->gone, l->recap, 1);
	if (l->foot && *l->foot) words(S, r, runs_of(l->foot, NULL, 0, false, r), false, foot, s, ms, l->foot_gone, l->recap, 1);
}

/* The key at the foot, in the letters of the player's keys (small): put on the
 * picture once the tape has bent it, as the time bar is. On a picture too
 * narrow for it, it is smaller. */
static void keyed(const sheet *S, const tape_look *l, int s, uint64_t ms)
{
	uint8_t alpha[RECAP_CHARS * DOTS_PER_LETTER];
	tape_word masks[RUNS];
	run r[RUNS];
	int n;

	if (!l->key || l->key_gone >= 1.0) return;
	n = runs_of(l->key, NULL, 0, false, r);
	if (runs_w(r, n, s, 14.0 * s) > S->w - 28) (void)recap_masks(r, n, masks, alpha);
	words(S, r, n, false, S->h - FOOT_UP * s, s, ms, l->key_gone, false, 2);
}

/* `S` as the tape shows it, in `out`; false where `S` is that already */
static bool taped(const sheet *S, uint32_t *out, const tape_look *l, uint64_t ms, uint32_t top)
{
	if (l->k < .01) return false;
	if (l->slow) return slowed(S, out, l, ms, top);
	/* Within the hour, so the waves' sines keep their precision */
	lines(S, out, l, (double)(ms % 3600000u) / 1000.0, top);
	return true;
}

const uint32_t *tape_draw(const void *px, int w, int h, size_t pitch, int bpp, const tape_look *l,
                          uint64_t ms, int *ow, int *oh)
{
	const int up = h >= 200 ? 1 : (200 + h - 1) / h, W = w * up, H = h * up;
	const size_t need = (size_t)W * (size_t)H;
	const int s = H >= 400 ? 2 : 1;
	uint32_t *done;
	sheet S;
	int x, y, i;

	if (need > T.cap) {
		uint32_t *a = realloc(T.raw, need * sizeof *a), *b;

		if (a) T.raw = a;
		b = realloc(T.out, need * sizeof *b);
		if (b) T.out = b;
		if (!a || !b) return NULL;
		T.cap = need;
	}
	if (!rows_for(W)) return NULL;
	noise_made();
	for (y = 0; y < h; y++) {
		uint32_t *d = T.raw + (size_t)(y * up) * (size_t)W;
		const uint8_t *row = (const uint8_t *)px + (size_t)y * pitch;

		if (bpp == 2) {
			for (x = 0; x < w; x++) d[x] = rgb565(((const uint16_t *)(const void *)row)[x]);
		} else {
			for (x = 0; x < w; x++) d[x] = ((const uint32_t *)(const void *)row)[x] & 0xffffffu;
		}
		for (x = w - 1; up > 1 && x >= 0; x--)
			for (i = up - 1; i >= 0; i--) d[x * up + i] = d[x];
		for (i = 1; i < up; i++) memcpy(d + (size_t)i * (size_t)W, d, (size_t)W * 4);
	}
	S = (sheet){ T.raw, W, H, 1 };
	if (l->plain) plainly(&S, l, s);
	else said(&S, l, s, ms);
	*ow = W;
	*oh = H;
	done = taped(&S, T.out, l, ms, 0) ? T.out : T.raw;
	keyed(&(sheet){ done, W, H, 1 }, l, s, ms);
	timebar(done, W, H, s, l);
	return done;
}

/* ---- the video player's controls ---- */

/* The look is settled for 320 x 240. A dot of it is two by two of the page's,
 * each with its own color, so it is itself with twice the detail: a video is
 * seen on a whole screen, not in a game's picture. */
#define HALF_W      (DECK_W / 2)
#define HALF_H      (DECK_H / 2)
#define DECK_STOOD  1000         /* how long a still picture's noise goes on */
#define DECK_FADE   400
#define DECK_WORD   96
#define DECK_COL    (14 * LETTER)
#define DECK_ROW    28           /* dots of the page, no place on the screen */

const char *const DECK_KEY[DECK_KEYS] = { "B", "A", "Y", "X", "< / >", "L1/R1", "L2/R2", NULL };

static uint32_t *g_page, *g_done;  /* the picture with its words, and as the tape shows it */

static struct {
	deck_kind   kind;
	bool        begun, still;
	uint64_t    since, at;           /* the kind began; the last picture */
	double      worn, show;          /* eased */
	const char *cut;
	bool        en;                  /* the view's */
	const tape_word *(*word)(const char *s);
} D;

/* `s` in the interface's own face, for what the recorder's letters have not */
static const tape_word *deck_drawn(const char *s) { return D.word ? D.word(s) : NULL; }

/* The first of `s` that the recorder's letters have not. The middle dot is one */
#define MID_DOT "\xc2\xb7"
static const char *foreign(const char *s)
{
	for (; *s; s++)
		if (!strncmp(s, MID_DOT, 2)) s++;
		else if ((unsigned char)*s >= 128) return s;
	return NULL;
}

/* `s` as a run: the recorder's capitals, kept in `up`, or drawn. A letter
 * that differs only by its case is the same recorder's letter. */
static run line_of(const char *s, char up[DECK_WORD], int most)
{
	run r = { up, 0, NULL };
	char *dot;

	snprintf(up, DECK_WORD, "%s", s ? s : "");
	if (foreign(up) && (r.m = deck_drawn(up))) { r.n = (int)strlen(up); return r; }
	while ((dot = strstr(up, MID_DOT))) { *dot = 1; memmove(dot + 1, dot + 2, strlen(dot + 1)); }
	for (r.n = 0; up[r.n]; r.n++) up[r.n] = (unsigned char)up[r.n] < 128 ? (char)toupper((unsigned char)up[r.n]) : ' ';
	if (most > 3 && r.n > most) { memcpy(up + most - 3, "...", 4); r.n = most; }
	return r;
}

/* In the interface's face where the recorder's letters have not all of it: a
 * language's whole page, so that its lines are alike */
static bool recorders(const char *s) { return D.en && !foreign(s); }

/* The same for a line with a word in it: a number alone is the recorder's */
static run words_of(const char *s, char up[DECK_WORD], int most)
{
	const char *p = s ? s : "";

	while (*p && !isalpha((unsigned char)*p)) p++;
	if (*p && !recorders(s)) {
		const tape_word *m = deck_drawn(s);

		if (m) return (run){ s, (int)strlen(s), m };
	}
	return line_of(s, up, most);
}

/* Small letters lose most of their light in the smear: put twice */
static void small(run *r, int n, bool right, int y, uint64_t ms, double gone)
{
	if (n < 1 || (n == 1 && !r[0].n)) return;
	words(&(sheet){ g_page, DECK_W, DECK_H, 1 }, r, n, right, y, 1, ms, gone, false, 2);
}
static void small_line(const char *s, bool right, int y, int most, uint64_t ms, double gone)
{
	char up[DECK_WORD];
	run r = words_of(s, up, most);

	small(&r, 1, right, y, ms, gone);
}

/* `px` of nothing in a line */
static run space_of(int px, tape_word *w)
{
	static const char SPACE[] = "                                                    ";

	if (px % LETTER == 0) return (run){ SPACE, px / LETTER, NULL };
	*w = (tape_word){ px, 1, 0, 14, NOTHING };
	return (run){ SPACE, 0, w };
}

/* Four keys and their words in a row, and in a second one under it in the
 * same four places: a fourth of the line each, moved only as far as a longer
 * word needs. Where a language's words are too long for that too, all of them
 * are smaller, as little as it takes. */
static void small_keys(const char *const *key, const char *const *say, int rows, int y, uint64_t ms, double gone)
{
	const int room = DECK_W - 28, gap = 8;
	const tape_word *m[8] = { NULL };
	int x[4], wide[4], i, k;
	double cap = 14.5;

	for (i = 0; i < 4 * rows; i++)
		if (key[i] && say[i] && say[i][0] && !recorders(say[i])) m[i] = deck_drawn(say[i]);
	do {
		cap -= .5;
		for (k = 0; k < 4; k++) {
			for (wide[k] = 0, i = k; i < 4 * rows; i += 4) {
				int w;

				if (!key[i] || !say[i] || !say[i][0]) continue;
				w = (int)strlen(key[i]) * LETTER + (m[i] ? gap + drawn_w(m[i], cap) : (int)(1 + strlen(say[i])) * LETTER);
				if (w > wide[k]) wide[k] = w;
			}
			x[k] = k * DECK_COL;
			if (k && wide[k] && x[k] < x[k - 1] + wide[k - 1] + gap) x[k] = x[k - 1] + wide[k - 1] + gap;
		}
		for (k = 3, i = room; k >= 0; k--) {
			if (!wide[k]) continue;
			if (x[k] > i - wide[k]) x[k] = i - wide[k];
			i = x[k] - gap;
		}
	} while (x[0] < 0 && cap > 9);
	if (x[0] < 0) {
		D.cut = say[0];
		x[0] = 0;
	}

	for (int row = 0; row < rows; row++) {
		char up[8][DECK_WORD];
		tape_word w[4], pad[8];
		run r[16];
		int n = 0, at = 0;

		for (k = 0; k < 4; k++) {
			i = 4 * row + k;
			if (!key[i] || !say[i] || !say[i][0]) continue;
			if (x[k] > at) { r[n++] = space_of(x[k] - at, &pad[2 * k]); at = x[k]; }
			r[n] = line_of(key[i], up[2 * k], 0);
			at += r[n++].n * LETTER;
			if (m[i]) {
				/* words() puts every drawn one at capitals of 14 */
				w[k] = *m[i];
				w[k].cap_h = (int)lround(m[i]->cap_h * 14.0 / cap);
				w[k].cap_y = m[i]->cap_y - (w[k].cap_h - m[i]->cap_h) / 2;
				r[n++] = space_of(gap, &pad[2 * k + 1]);
				r[n] = (run){ say[i], 0, &w[k] };
				at += gap + drawn_w(r[n++].m, 14.0);
			} else {
				r[n++] = space_of(LETTER, &pad[2 * k + 1]);
				r[n] = line_of(say[i], up[2 * k + 1], 0);
				at += (1 + r[n].n) * LETTER;
				n++;
			}
		}
		small(r, n, false, y + row * DECK_ROW, ms, gone);
	}
}

static void box(int x0, int x1, int y0, int y1, int r, int g, int b, double a)
{
	const int k = (int)(a * 256.0);
	int x, y;

	for (y = y0 < 0 ? 0 : y0; y < y1 && y < DECK_H; y++)
		for (x = x0; x < x1; x++) {
			uint32_t *p = g_page + (size_t)y * DECK_W + x, c = *p;

			*p = 0xff000000u | ((c >> 16 & 255) * (uint32_t)(256 - k) + (uint32_t)(r * k)) >> 8 << 16 |
			     ((c >> 8 & 255) * (uint32_t)(256 - k) + (uint32_t)(g * k)) >> 8 << 8 |
			     ((c & 255) * (uint32_t)(256 - k) + (uint32_t)(b * k)) >> 8;
		}
}

uint32_t *deck_page(void)
{
	if (!g_page) g_page = calloc(DECK_W * DECK_H, sizeof *g_page);
	if (!g_done) g_done = malloc(DECK_W * DECK_H * sizeof *g_done);
	return g_done && rows_for(DECK_W) ? g_page : NULL;
}

void deck_put(const void *px, int pw, int ph, int bpp, double x0, double y0, double w, double h)
{
	static uint32_t line[2][DECK_W];
	static taperow_from across[DECK_W / 4];
	int had[2] = { -1, -1 }, x, y, i, from = (int)lrint(fmax(0, x0)), to = (int)lrint(fmin(DECK_W, x0 + w));
	const int top = (int)lrint(fmax(0, y0)), foot = (int)lrint(fmin(DECK_H, y0 + h));
	uint32_t *page = deck_page();

	if (!page) return;
	if (w < 1 || h < 1 || pw < 1 || ph < 1 || top >= foot || from >= to || !rows_for(pw + 8)) {
		memset(page, 0, DECK_W * DECK_H * sizeof *page);
		return;
	}
	memset(page, 0, (size_t)top * DECK_W * sizeof *page);
	memset(page + (size_t)foot * DECK_W, 0, (size_t)(DECK_H - foot) * DECK_W * sizeof *page);
	memset(line, 0, sizeof line);
	for (x = from; x < to; x++) {
		const double l = fmax(0, (x - x0) * pw / w), r = fmin(pw, (x + 1 - x0) * pw / w);
		const int a = (int)l, b = r > a + 1 && a + 1 < pw ? a + 1 : a;

		const int k = b > a && r > l ? (int)lrint(256 * (r - b) / (r - l)) : 0;

		/* All of the next one is that one */
		across[x / 4].a[x % 4] = k > 255 ? b : a < pw ? a : pw - 1;
		across[x / 4].k[x % 4] = k > 255 ? 0 : k;
	}
	/* Beside the picture, its edges again, black below */
	for (x = 0; x < from; x++) across[x / 4].a[x % 4] = across[from / 4].a[from % 4], across[x / 4].k[x % 4] = 0;
	for (x = to; x < DECK_W; x++) across[x / 4].a[x % 4] = across[(to - 1) / 4].a[(to - 1) % 4], across[x / 4].k[x % 4] = 0;
	for (x = 0; x < DECK_W / 4; x++) taperow_from_done(&across[x]);
	for (y = top; y < foot; y++) {
		const double u = fmax(0, (y - y0) * ph / h), d = fmin(ph, (y + 1 - y0) * ph / h);
		const int a = (int)u < ph ? (int)u : ph - 1, b = d > a + 1 && a + 1 < ph ? a + 1 : a;
		const int k = b > a && d > u ? (int)lrint(256 * (d - b) / (d - u)) : 0;
		const int need[2] = { a, b };

		for (i = 0; i < (k ? 2 : 1); i++) {
			const uint8_t *row = (const uint8_t *)px + (size_t)need[i] * (size_t)pw * (size_t)bpp;
			uint32_t *out = line[need[i] & 1], *s = T.line[2];

			if (had[need[i] & 1] == need[i]) continue;
			had[need[i] & 1] = need[i];
			if (bpp == 2) for (x = 0; x < pw; x++) s[x] = rgb565(((const uint16_t *)(const void *)row)[x]);
			else memcpy(s, row, (size_t)pw * 4);
			taperow_span(out + from / 4 * 4, s, across + from / 4, (to + 3) / 4 - from / 4);
			for (x = from / 4 * 4; x < from; x++) out[x] = 0;
			for (x = to; x < DECK_W && x % 4; x++) out[x] = 0;
		}
		if (k > 0 && k < 256) taperow_between(page + (size_t)y * DECK_W, line[a & 1], line[b & 1], DECK_W, k);
		else memcpy(page + (size_t)y * DECK_W, line[(k ? b : a) & 1], sizeof line[0]);
	}
}

void deck_reset(bool still, uint64_t now)
{
	const bool begun = D.begun;

	memset(&D, 0, sizeof D);
	D.begun = begun;
	D.still = still;
	D.since = D.at = now;
	tape_begin();
}

const char *deck_cut(void)
{
	const char *cut = D.cut;

	D.cut = NULL;
	return cut;
}

double deck_shown(void) { return D.show; }

double deck_ctl(double ctl, bool up, double dt)
{
	return up ? fmin(1, ctl + dt / DECK_IN_MS) : fmax(0, ctl - dt / DECK_OUT_MS);
}

/* Towards `to` over about `ms`, whatever the frame rate */
static double nearer(double v, double to, double dt, double ms)
{
	v += (to - v) * (1.0 - exp(-dt * 3.0 / ms));
	return fabs(v - to) < .004 ? to : v;
}

const uint32_t *deck_draw(const deck_view *v, uint64_t now)
{
	static const char *const TOP[] = { "PLAY >", "STILL", "JOG", "REW <<", "FF >>", "SLOW >", "SET START", "SET END" };
	const uint64_t ms = now % 3600000u;
	const double dt = now - D.at < 100 ? (double)(now - D.at) : 100;
	const bool winds = v->kind == DECK_REW || v->kind == DECK_FF, sets = v->kind >= DECK_SET_START;
	const bool stands = v->kind == DECK_STILL || v->kind == DECK_JOG || sets, other = v->top && !sets;
	double gone, ui_gone, k, passed;
	char under[16], top[DECK_WORD], name[40];
	const sheet page = { deck_page(), DECK_W, DECK_H, 1 }, look = { page.px, HALF_W, HALF_H, 2 };
	tape_look l;
	sheet done;
	int i, y;

	if (!page.px) return NULL;
	noise_made();
	D.en = v->en;
	D.word = v->word;
	if (v->kind != D.kind || !D.begun) {
		if (winds && D.kind != DECK_REW && D.kind != DECK_FF) tape_begin();
		D.kind = v->kind;
		D.since = D.still ? now - DECK_STOOD - DECK_FADE : now;
	}
	D.at = now;
	passed = (double)(now - D.since);
	if (D.still) {
		D.worn = v->kind == DECK_REW ? .6 : 0;
		D.show = 1;
	} else {
		D.worn = nearer(D.worn, v->kind == DECK_REW ? tape_worn(tape_speed((uint64_t)passed)) : 0, dt, 600);
		D.show = nearer(D.show, winds || v->kind == DECK_SLOW ? 1 : v->ctl, dt, DECK_IN_MS);
	}

	/* Every other line a little darker, and every dot's top byte set: a winding
	 * sets it as it draws them all anew */
	if (!winds)
		for (y = 0; y < DECK_H; y += 4) {
			uint32_t *p = &g_page[y * DECK_W];

			for (i = 0; i < DECK_W * 2; i++) p[i] |= 0xff000000u;
			for (i = DECK_W * 2; i < DECK_W * 4; i++) p[i] = (p[i] | 0xff000000u) - (p[i] >> 3 & 0x1f1f1f);
		}
	D.begun = true;

	gone = winds || v->kind == DECK_SLOW || sets ? 0 : v->kind == DECK_JOG ? clamp((passed - DECK_STOOD) / DECK_FADE, 0, 1) : 1 - D.show;
	if (other) gone = v->top_gone;
	ui_gone = winds || (v->kind == DECK_JOG && v->ctl <= 0) ? 1 : fmax(1 - D.show, v->rise);
	small_line(v->title, false, 30, 36, ms, ui_gone);
	if (ui_gone < 1 && v->say[DECK_B]) {
		for (y = 0; y < 74; y++)
			box(0, DECK_W, 380 + y, 381 + y, 0, 0, 0, .72 * (1 - ui_gone) * (y < 10 ? y / 10. : y > 64 ? (74 - y) / 10. : 1));
		small_keys(DECK_KEY, v->say, DECK_KEYS / 4, 394, ms, ui_gone);
	}
	if (v->over) v->over(ms);

	if (other) snprintf(under, sizeof under, "%s", v->under ? v->under : "");
	else if (v->kind != DECK_SLOW && (v->kind != DECK_PLAY || fabs(v->rate - 1) <= .01)) snprintf(under, sizeof under, "%s", v->time ? v->time : "");
	else if (fabs(v->rate - .5) < .01) snprintf(under, sizeof under, "1/2X");
	else snprintf(under, sizeof under, "%gX", v->rate);
	k = winds ? .7 : v->kind == DECK_STILL || v->kind == DECK_JOG || v->kind == DECK_SLOW ? 1 : 0;
	tape_name(v->title ? v->title : "", name, sizeof name, 24);
	{
		char up[DECK_WORD];
		run line = line_of(v->top ? v->top : TOP[v->kind], up, 0);

		snprintf(top, sizeof top, "%s", up);
		if (line.m) {
			/* Drawn words, larger, in the page's own dots */
			words(&page, &line, 1, true, 28, 2, ms, gone, false, 1);
			top[0] = 0;
		}
	}
	l = (tape_look){ .k = k, .worn = D.worn, .forward = v->kind != DECK_REW, .top = top, .under = under,
	                 .foot = winds ? name : v->foot, .slow = !winds, .slow_ms = (uint64_t)passed, .gone = gone,
	                 .foot_gone = winds || v->foot ? 0 : 1, .still = stands ? DECK_STOOD : 0, .still_y = .5 };
	said(&look, &l, 1, ms);
	done = page;
	if (taped(&look, g_done, &l, ms, 255)) done.px = g_done;
	lit_bar(&done, 450, 28, DECK_W - 28, v->len > 0 ? v->at / v->len : 0, v->len > 0 ? v->from / v->len : 0,
	        v->len > 0 ? v->to / v->len : 0, v->len > 0 ? fmax(0, 1 - v->rise * 3) * (winds || stands ? 1 : D.show) : 0, ms);
	return done.px;
}

void tape_free(void)
{
	free(T.raw);
	free(T.out);
	T.raw = T.out = NULL;
	T.cap = 0;
	rows_free();
	for (int i = 0; i < KEPT; i++) free(g_kept[i].px);
	memset(g_kept, 0, sizeof g_kept);
	free(g_page);
	free(g_done);
	g_page = g_done = NULL;
}

void tape_name(const char *path, char *out, size_t cap, int most)
{
	const char *b = strrchr(path, '/'), *dot;
	size_t n = 0;
	int deep = 0;

	b = b ? b + 1 : path;
	dot = strrchr(b, '.');
	if (!cap) return;
	for (; *b && b != dot && n + 1 < cap; b++) {
		const unsigned char c = (unsigned char)*b;

		if (c == '(' || c == '[') deep++;
		else if ((c == ')' || c == ']') && deep) deep--;
		else if (!deep && c < 128 && !(c == ' ' && (!n || out[n - 1] == ' '))) out[n++] = (char)toupper(c);
	}
	while (n && out[n - 1] == ' ') n--;
	out[n] = '\0';
	/* A longer one is its main title, or as much of it as there is room for */
	if ((int)n > most) {
		char *cut = strstr(out, " - ");

		if (cut) *cut = '\0';
		n = strlen(out);
	}
	if ((int)n > most && most > 3) {
		n = (size_t)most - 3;
		while (n && out[n - 1] == ' ') n--;
		memcpy(out + n, "...", 4);
	}
}
