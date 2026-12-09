/* SPDX-License-Identifier: GPL-3.0-only */
/* Zyper's whole body, from the side: Try It's hero (src/stickhero.h moves
 * him). See zyper.h. His shapes are the stick calibration Zyper lab's. */
#include "zyper.h"

#include <math.h>
#include <string.h>

#include "design.h"   /* zyper-breathe */

#define PI_F 3.14159265f

/* ---- his shapes -------------------------------------------------------------
 *
 * In units of which he stands 100 high (drawn at BODY_SCALE), y down, his
 * hips' line the origin, facing right. */

#define BODY_SCALE 0.76f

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

typedef uint8_t grid[ZY_BODY_ROWS][ZY_BODY_COLS];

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
	if (c1 > ZY_BODY_COLS - 1) c1 = ZY_BODY_COLS - 1;
	if (r1 > ZY_BODY_ROWS - 1) r1 = ZY_BODY_ROWS - 1;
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
	shape(g, m, LEG_UP, N(LEG_UP), far ? ZY_CAP : ZY_COAT);
	shape(g, m, LEG_LO, N(LEG_LO), far ? ZY_COAT : ZY_BEARD);
}

void zy_body(const zy_body_pose *h, uint32_t now, uint8_t cells[ZY_BODY_ROWS][ZY_BODY_COLS])
{
	/* Lying down: his hips come down, his front legs reach out before him
	 * and his back legs go back behind him, as a dog lies */
	const float lie = h->duck * 1.45f;
	const float beat = h->phase * PI_F;
	const float swing = h->air ? 0.0f : h->gait == ZY_BODY_RUN ? 0.8f : h->gait == ZY_BODY_WALK ? 0.45f : 0.0f;
	const float a = sinf(beat) * swing;
	/* a trot: opposite corners together; a run: the fronts against the backs */
	float fn = a, ff = -a, bn = -a, bf = a, bob, rock, hip_h;
	pt eye[EYE_SIDES], tongue[N(TONGUE)];
	mat m = { 1, 0, 0, 1, 0, 0 }, part;
	int i;

	if (h->gait == ZY_BODY_RUN) { ff = a * 0.8f; bf = -a * 0.8f; }
	if (h->air) { fn = ff = -0.95f; bn = bf = 0.85f; }
	fn -= lie; ff -= lie; bn += lie * 0.92f; bf += lie * 0.92f;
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
	      : h->gait != ZY_BODY_STAND ? -2.0f * fabsf(cosf(beat)) * (h->gait == ZY_BODY_RUN ? 1.6f : 1.0f)
	      : sinf((float)(now % DS_MS_ZYPER_BREATHE) / (float)DS_MS_ZYPER_BREATHE * 2.0f * PI_F) * 0.8f * (1.0f - h->duck);
	rock = h->air ? (h->jump_t - 0.5f) * 0.24f
	       : h->gait == ZY_BODY_RUN ? sinf(beat) * 0.05f : 0.0f;

	memset(cells, ZY_NONE, ZY_BODY_ROWS * ZY_BODY_COLS);
	m = moved(m, ZY_BODY_COLS / 2.0f, ZY_BODY_ROWS - 1.0f);
	m = sized(m, 1.0f / ZY_BODY_CELL, 1.0f / ZY_BODY_CELL);
	m = moved(m, 0, -h->jy);
	m = sized(m, BODY_SCALE, BODY_SCALE * h->squash);
	m = turned(moved(m, 0, -hip_h + bob), rock);

	leg(cells, m, 30, ff, true);
	leg(cells, m, -30, bf, true);
	part = turned(moved(m, -44, -24), -0.15f + sinf((float)(now % 100000u) * 0.022f) * 0.5f * h->wag);
	shape(cells, part, TAIL, N(TAIL), ZY_COAT);
	shape(cells, m, BODY, N(BODY), ZY_COAT);
	shape(cells, m, NECK, N(NECK), ZY_COAT);
	leg(cells, m, 24, fn, false);
	leg(cells, m, -36, bn, false);

	part = turned(moved(m, 33, -43), -h->pitch * 0.55f - (h->gait == ZY_BODY_RUN ? 0.06f : 0.0f) + h->duck * 0.12f);
	part = sized(part, 1.14f, 1.14f);
	shape(cells, part, SKULL, N(SKULL), ZY_COAT);
	shape(cells, part, CAP, N(CAP), ZY_CAP);
	shape(cells, part, MUZZLE, N(MUZZLE), ZY_BEARD);
	shape(cells, part, BEARD, N(BEARD), ZY_BEARD);
	if (h->pant > 0.05f) {
		shape(cells, part, MOUTH, N(MOUTH), ZY_INK);
		for (i = 0; i < N(TONGUE); i++) tongue[i] = (pt){ TONGUE[i].x, 5.0f + (TONGUE[i].y - 5.0f) * h->pant };
		shape(cells, part, tongue, N(TONGUE), ZY_TONGUE);
	}
	shape(cells, part, BROW, N(BROW), ZY_BEARD);
	for (i = 0; i < EYE_SIDES; i++) {
		const float t = 2.0f * PI_F * (float)i / EYE_SIDES;

		eye[i] = (pt){ EYE_X + cosf(t) * EYE_R, EYE_Y + sinf(t) * EYE_R };
	}
	shape(cells, part, eye, EYE_SIDES, ZY_INK);
	shape(cells, part, NOSE, N(NOSE), ZY_INK);
	part = turned(moved(part, 2, -24), h->ear * 1.2f);
	shape(cells, part, EAR, N(EAR), ZY_CAP);
	shape(cells, part, EAR_PINK, N(EAR_PINK), ZY_PINK);
}
