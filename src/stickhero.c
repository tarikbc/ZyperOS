/* SPDX-License-Identifier: GPL-3.0-only */
/* Try It's hero: see stickhero.h. His moves and his shapes are the stick
 * calibration Zyper lab's. */
#include "stickhero.h"

#include <string.h>

#define PI_F 3.14159265f

/* ---- his moves ------------------------------------------------------------- */

void sh_recount(sh_hero *h)
{
	memset(h->got, 0, sizeof h->got);
	memset(h->glad_done, 0, sizeof h->glad_done);
}

void sh_begin(sh_hero *h)
{
	memset(h, 0, sizeof *h);
	h->face = 1;
	h->squash = 1.0f;
}

static void jump(sh_hero *h, float height)
{
	h->air = true;
	h->jump_h = height;
	h->jump_ms = 0;
	h->jump_len = DS_MS_ZYPER_HOP;
}

static float toward(float v, float to, float k)
{
	return v + (to - v) * k;
}

unsigned sh_step(sh_hero *h, int stick, float x, float y, unsigned dt, uint32_t now)
{
	const float len = sqrtf(x * x + y * y), m = len < 1.0f ? len : 1.0f;
	const float k = 1.0f - expf(-(float)dt / (float)DS_MS_ZYPER_FOLLOW);
	const int push = m < SH_STILL ? SH_STAND : m < SH_RUN ? SH_WALK : SH_RUNS;
	const float up = fabsf(y) < SH_STILL ? 0.0f : -y;
	const bool reach[SH_WAYS] = { y <= -SH_RUN, y >= SH_RUN, x <= -SH_RUN, x >= SH_RUN };
	bool *got = h->got[stick ? 1 : 0], glad;
	float speed, lie = 0.0f;
	unsigned ev = 0;
	int w, n = 0;

	/* Along the ground: the push's length is his gait, its left or right
	 * share his way; a push with no such share moves no leg */
	h->gait = fabsf(x) >= SH_STILL ? push : SH_STAND;
	speed = h->gait == SH_STAND ? 0.0f : h->gait == SH_WALK ? 60.0f + 260.0f * m : 600.0f;
	if (len > 0.0f) h->off += x / len * speed * (float)dt / 1000.0f;
	h->phase += (float)dt * (h->gait == SH_RUNS ? 0.012f : h->gait == SH_WALK ? 0.0045f : 0.0f);
	if (x < -SH_STILL) h->face = -1;
	else if (x > SH_STILL) h->face = 1;

	/* Up and down: past the line a jump or lying down, under it his head */
	h->doing = up >= SH_RUN ? SH_DO_JUMP : up <= -SH_RUN ? SH_DO_LIE
	           : h->gait == SH_RUNS ? SH_DO_RUN : h->gait == SH_WALK ? SH_DO_WALK
	           : up > 0.0f ? SH_DO_LOOK_UP : up < 0.0f ? SH_DO_LOOK_DOWN : SH_DO_STILL;
	if (up >= SH_RUN && !h->air && (!h->landed || now - h->land_at >= DS_MS_QUICK)) jump(h, SH_JUMP);
	else if (up <= -SH_RUN) lie = 1.0f;
	if (h->air) {
		h->jump_ms += dt;
		if (h->jump_ms >= h->jump_len) {
			h->air = false;
			h->jy = 0.0f;
			h->landed = true;
			h->land_at = now;
		} else {
			const float t = (float)h->jump_ms / (float)h->jump_len;

			h->jy = h->jump_h * 4.0f * t * (1.0f - t);
		}
	}
	h->squash = h->landed && !h->air && now - h->land_at < DS_MS_PRESS
	            ? 0.94f + 0.06f * (float)(now - h->land_at) / (float)DS_MS_PRESS : 1.0f;
	h->duck = toward(h->duck, h->air ? 0.0f : lie, k);
	h->pitch = toward(h->pitch, fabsf(up) >= SH_RUN ? up * 0.3f : up, k);

	/* The ways: each counts once, by its own share */
	for (w = 0; w < SH_WAYS; w++) {
		if (reach[w] && !got[w]) {
			got[w] = true;
			ev |= SH_EV_WAY;
		}
		n += got[w];
	}
	if (n == SH_WAYS && !h->glad_done[stick ? 1 : 0]) {
		h->glad_done[stick ? 1 : 0] = true;
		h->glad = true;
		h->glad_at = now;
		if (!h->air) jump(h, SH_GLAD_HOP);
		ev |= SH_EV_GLAD;
	}
	if (h->glad && now - h->glad_at >= DS_MS_ZYPER_HOP + DS_MS_ZYPER_PANT) h->glad = false;
	glad = h->glad;

	h->ear = toward(h->ear, h->air ? 1.0f : h->gait == SH_RUNS ? 0.4f : up > 0.5f && up < SH_RUN ? 0.25f : 0.0f, k);
	h->wag = toward(h->wag, glad || h->duck > 0.85f ? 1.0f : 0.0f, k);
	/* The pant: the tongue in and out three times a second */
	h->pant = toward(h->pant, glad || h->gait == SH_RUNS
	                 ? 0.75f + 0.25f * sinf((float)(now % 1000u) / 1000.0f * 3.0f * 2.0f * PI_F) : 0.0f, k);
	return ev;
}

/* ---- his shapes -------------------------------------------------------------
 *
 * In units of which he stands 100 high (drawn at SH_SCALE), y down, his
 * hips' line the origin, facing right. */

#define SH_SCALE 0.76f

typedef struct { float x, y; } pt;

static const pt BODY[] = { { -50, -14 }, { -46, -27 }, { 22, -30 }, { 36, -18 }, { 32, 2 }, { -34, 4 }, { -46, -2 } };
static const pt TAIL[] = { { -4, 2 }, { -9, -20 }, { -2, -23 }, { 5, -1 } };
static const pt NECK[] = { { 12, -28 }, { 30, -50 }, { 46, -42 }, { 36, -14 } };
static const pt LEG_UP[] = { { -6, -3 }, { 6, -3 }, { 5, 18 }, { -5, 18 } };
static const pt LEG_LO[] = { { -5, 15 }, { 5, 15 }, { 6, 29 }, { 9, 34 }, { -6, 34 } };
static const pt SKULL[] = { { -8, -10 }, { -4, -24 }, { 20, -26 }, { 28, -16 }, { 28, 2 }, { -6, 4 } };
static const pt CAP[] = { { -4, -24 }, { 20, -26 }, { 28, -16 }, { 26, -11 }, { 12, -9 }, { -8, -10 } };
static const pt MUZZLE[] = { { 22, -10 }, { 46, -9 }, { 50, -2 }, { 48, 3 }, { 22, 4 } };
static const pt BEARD[] = { { 16, 2 }, { 48, 2 }, { 46, 14 }, { 40, 24 }, { 33, 18 }, { 27, 27 }, { 19, 16 } };
static const pt BROW[] = { { 8, -13 }, { 20, -18 }, { 33, -13 }, { 36, -6 }, { 30, -7 }, { 22, -11 }, { 10, -9 } };
static const pt NOSE[] = { { 45, -11 }, { 51, -9 }, { 52, -3 }, { 46, -3 } };
static const pt MOUTH[] = { { 28, 4 }, { 44, 4 }, { 37, 10 } };
static const pt TONGUE[] = { { 33, 5 }, { 41, 5 }, { 40.5f, 15 }, { 37, 17 }, { 33.5f, 15 } };
static const pt EAR[] = { { -8, 2 }, { 4, -2 }, { 8, 4 }, { 4, 20 }, { -4, 22 }, { -9, 14 } };
static const pt EAR_PINK[] = { { -1, 4 }, { 4, 4 }, { 3, 15 }, { -1, 17 } };
/* The eye, on the grid: a disc that is a cell and a little more */
#define EYE_X    17.0f
#define EYE_Y    -4.0f
#define EYE_R    4.4f
#define EYE_SIDES 12

#define N(a) ((int)(sizeof(a) / sizeof((a)[0])))

const unsigned sh_rgb[SH_COLORS] = {
	[SH_CAP] = 0x525658, [SH_COAT] = 0x969998, [SH_BEARD] = 0xE4E2D8,
	[SH_PINK] = 0xDE929E, [SH_INK] = 0x111310, [SH_TONGUE] = 0xD67692,
};

/* A place and a turn: x' = a x + c y + e, y' = b x + d y + f */
typedef struct { float a, b, c, d, e, f; } mat;

static mat moved(mat m, float x, float y)
{
	m.e += m.a * x + m.c * y;
	m.f += m.b * x + m.d * y;
	return m;
}

static mat sized(mat m, float sx, float sy)
{
	m.a *= sx; m.b *= sx;
	m.c *= sy; m.d *= sy;
	return m;
}

static mat turned(mat m, float rad)
{
	const float co = cosf(rad), si = sinf(rad);
	const mat r = { m.a * co + m.c * si, m.b * co + m.d * si, m.c * co - m.a * si, m.d * co - m.b * si, m.e, m.f };

	return r;
}

typedef uint8_t grid[SH_CH][SH_CW];

/* One shape onto the grid, through `m`: a cell is its color when two of the
 * cell's four quarter points are inside (even-odd, so a shape may be dented) */
static void shape(grid g, mat m, const pt *p, int n, uint8_t color)
{
	enum { MOST = 16 };
	static const float Q[4][2] = { { 0.25f, 0.25f }, { 0.75f, 0.25f }, { 0.25f, 0.75f }, { 0.75f, 0.75f } };
	float x[MOST], y[MOST], x0, x1, y0, y1;
	int i, j, cx, cy, q, c0, c1, r0, r1;

	if (n > MOST) n = MOST;
	for (i = 0; i < n; i++) {
		x[i] = m.a * p[i].x + m.c * p[i].y + m.e;
		y[i] = m.b * p[i].x + m.d * p[i].y + m.f;
	}
	x0 = x1 = x[0];
	y0 = y1 = y[0];
	for (i = 1; i < n; i++) {
		if (x[i] < x0) x0 = x[i];
		if (x[i] > x1) x1 = x[i];
		if (y[i] < y0) y0 = y[i];
		if (y[i] > y1) y1 = y[i];
	}
	c0 = (int)floorf(x0); c1 = (int)floorf(x1);
	r0 = (int)floorf(y0); r1 = (int)floorf(y1);
	if (c0 < 0) c0 = 0;
	if (r0 < 0) r0 = 0;
	if (c1 > SH_CW - 1) c1 = SH_CW - 1;
	if (r1 > SH_CH - 1) r1 = SH_CH - 1;
	for (cy = r0; cy <= r1; cy++)
		for (cx = c0; cx <= c1; cx++) {
			int in = 0;

			for (q = 0; q < 4; q++) {
				const float px = (float)cx + Q[q][0], py = (float)cy + Q[q][1];
				bool odd = false;

				for (i = 0, j = n - 1; i < n; j = i++)
					if ((y[i] > py) != (y[j] > py) && px < (x[j] - x[i]) * (py - y[i]) / (y[j] - y[i]) + x[i])
						odd = !odd;
				in += odd;
			}
			if (in >= 2) g[cy][cx] = color;
		}
}

static void leg(grid g, mat m, float hip, float rad, bool far)
{
	m = turned(moved(m, hip, -2), rad);
	shape(g, m, LEG_UP, N(LEG_UP), far ? SH_CAP : SH_COAT);
	shape(g, m, LEG_LO, N(LEG_LO), far ? SH_COAT : SH_BEARD);
}

void sh_cells(const sh_hero *h, uint32_t now, uint8_t cells[SH_CH][SH_CW])
{
	/* Lying down: his legs slide out before him and his hips come down */
	const float lie = h->duck * 1.45f;
	const float beat = h->phase * PI_F;
	const float swing = h->air ? 0.0f : h->gait == SH_RUNS ? 0.8f : h->gait == SH_WALK ? 0.45f : 0.0f;
	const float a = sinf(beat) * swing;
	/* a trot: opposite corners together; a run: the fronts against the backs */
	float fn = a, ff = -a, bn = -a, bf = a, bob, rock, hip_h;
	pt eye[EYE_SIDES], tongue[N(TONGUE)];
	mat m = { 1, 0, 0, 1, 0, 0 }, part;
	int i;

	if (h->gait == SH_RUNS) { ff = a * 0.8f; bf = -a * 0.8f; }
	if (h->air) { fn = ff = -0.95f; bn = bf = 0.85f; }
	fn -= lie; ff -= lie; bn -= lie * 0.92f; bf -= lie * 0.92f;
	/* ...as far as the lowest of his legs lets them: no paw under the ground */
	hip_h = 34.0f * cosf(lie);
	if (h->duck > 0.0f) {
		const float turn[4] = { fn, ff, bn, bf };
		int k;

		for (k = 0; k < 4; k++)
			for (i = 0; i < N(LEG_LO); i++) {
				const float low = LEG_LO[i].x * sinf(turn[k]) + LEG_LO[i].y * cosf(turn[k]) - 2.0f;

				if (low > hip_h) hip_h = low;
			}
	}
	/* his breath at rest (zyper-breathe), a bob in step, nothing in the air */
	bob = h->air ? 0.0f
	      : h->gait != SH_STAND ? -2.0f * fabsf(cosf(beat)) * (h->gait == SH_RUNS ? 1.6f : 1.0f)
	      : sinf((float)(now % DS_MS_ZYPER_BREATHE) / (float)DS_MS_ZYPER_BREATHE * 2.0f * PI_F) * 0.8f * (1.0f - h->duck);
	rock = h->air ? ((float)h->jump_ms / (float)(h->jump_len ? h->jump_len : 1) - 0.5f) * 0.24f
	       : h->gait == SH_RUNS ? sinf(beat) * 0.05f : 0.0f;

	memset(cells, SH_NONE, SH_CH * SH_CW);
	m = moved(m, SH_CW / 2.0f, SH_CH - 1.0f);
	m = sized(m, 1.0f / SH_CELL, 1.0f / SH_CELL);
	m = moved(m, 0, -h->jy);
	m = sized(m, SH_SCALE, SH_SCALE * h->squash);
	m = turned(moved(m, 0, -hip_h + bob), rock);

	leg(cells, m, 30, ff, true);
	leg(cells, m, -30, bf, true);
	part = turned(moved(m, -44, -24), -0.15f + sinf((float)(now % 100000u) * 0.022f) * 0.5f * h->wag);
	shape(cells, part, TAIL, N(TAIL), SH_COAT);
	shape(cells, m, BODY, N(BODY), SH_COAT);
	shape(cells, m, NECK, N(NECK), SH_COAT);
	leg(cells, m, 24, fn, false);
	leg(cells, m, -36, bn, false);

	part = turned(moved(m, 33, -43), -h->pitch * 0.55f - (h->gait == SH_RUNS ? 0.06f : 0.0f) + h->duck * 0.12f);
	part = sized(part, 1.14f, 1.14f);
	shape(cells, part, SKULL, N(SKULL), SH_COAT);
	shape(cells, part, CAP, N(CAP), SH_CAP);
	shape(cells, part, MUZZLE, N(MUZZLE), SH_BEARD);
	shape(cells, part, BEARD, N(BEARD), SH_BEARD);
	if (h->pant > 0.05f) {
		shape(cells, part, MOUTH, N(MOUTH), SH_INK);
		for (i = 0; i < N(TONGUE); i++) tongue[i] = (pt){ TONGUE[i].x, 5.0f + (TONGUE[i].y - 5.0f) * h->pant };
		shape(cells, part, tongue, N(TONGUE), SH_TONGUE);
	}
	shape(cells, part, BROW, N(BROW), SH_BEARD);
	for (i = 0; i < EYE_SIDES; i++) {
		const float t = 2.0f * PI_F * (float)i / EYE_SIDES;

		eye[i] = (pt){ EYE_X + cosf(t) * EYE_R, EYE_Y + sinf(t) * EYE_R };
	}
	shape(cells, part, eye, EYE_SIDES, SH_INK);
	shape(cells, part, NOSE, N(NOSE), SH_INK);
	part = turned(moved(part, 2, -24), h->ear * 1.2f);
	shape(cells, part, EAR, N(EAR), SH_CAP);
	shape(cells, part, EAR_PINK, N(EAR_PINK), SH_PINK);
}
