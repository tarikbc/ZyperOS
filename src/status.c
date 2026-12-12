/* SPDX-License-Identifier: GPL-3.0-only */
/* The status corner's rules and marks. See src/status.h. */
#include "status.h"

#include "clamp.h"
#include "ds/sdf.h"   /* the distances, shared with the other distance-field marks */
#include "theme.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---- the rules ------------------------------------------------------------ */

int status_batt_level(int pct, bool charging)
{
	if (charging || pct > STATUS_BATT_LOW) return 0;
	return pct <= STATUS_BATT_CRITICAL ? 2 : 1;
}

int status_batt_fill(int pct)
{
	int w;

	if (pct <= 0) return 0;
	if (pct > 100) pct = 100;
	w = (28 * pct + 50) / 100;
	return w < 4 ? 4 : w;
}

int status_cell_fill(int pct, int body)
{
	int w;

	if (pct <= 0) return 0;
	if (pct > 100) pct = 100;
	w = ((body - 8) * pct + 50) / 100;
	return w < 4 ? 4 : w;
}

/* The cell's body with the charge in it: the digits' advance and the air,
 * never under the 40 of the mark without them */
static int cell_body(const status_marks *m)
{
	int b = m->num.adv + STATUS_NUM_AIR;

	return b < STATUS_BATT_W - 4 ? STATUS_BATT_W - 4 : b;
}

int status_batt_width(const status_marks *m)
{
	if (!m->num.a) return STATUS_BATT_W;
	return cell_body(m) + 4 + (m->charging ? STATUS_BESIDE : 0);
}

int status_wifi_steps(int dbm)
{
	return dbm >= -60 ? 3 : dbm >= -70 ? 2 : 1;
}

/* "RSSI=-56" at the start of a line, so AVG_RSSI is not it. -9999 is what a
 * driver answers for a level it has not heard. */
bool status_rssi_dbm(const char *text, int *dbm)
{
	const char *p;

	for (p = text; p && *p; p = strchr(p, '\n'), p = p ? p + 1 : NULL) {
		char *e;
		long v;

		if (strncmp(p, "RSSI=", 5)) continue;
		v = strtol(p + 5, &e, 10);
		if (e == p + 5 || v > -1 || v < -110) return false;
		*dbm = (int)v;
		return true;
	}
	return false;
}

/* ---- distances --------------------------------------------------------------
 *
 * Every shape a signed distance, negative inside, in units; a pixel's coverage
 * is how far past the edge it is, over a pixel's width, which is the whole of
 * the antialiasing and the same at every scale. src/osdbar.c's way, with the
 * shapes these marks need: a ring for the battery's outline, a polyline for
 * the rune, a sector and arcs opening upward for the fan, a polygon for
 * the bolt, which is not convex, and a hook for each link of the phone's
 * chain. */

typedef struct {
	enum { SH_BOX, SH_RING, SH_LINES, SH_SECTOR, SH_ARC, SH_POLY, SH_SWEEP, SH_HOOK } kind;
	float a, b, c, d, r;   /* box, ring: x0 y0 x1 y1 and the corner radius;
	                          sector, arc: center a b, radius c, half-angle d
	                          about straight up; sweep: center a b, radius c,
	                          from straight up clockwise through angle d;
	                          hook: half a circle about a b of radius c and
	                          two straight arms d long from its ends, toward
	                          the right for d > 0 (the circle's half on the
	                          left), toward the left for d < 0 */
	float w;               /* half the width of a ring, a line or an arc */
	int   n;               /* SH_LINES, SH_POLY: points in p */
	float p[18];
} shape;

/* The distances themselves are src/ds/sdf.h's, which the cover badges
 * share */
static float sd_box(const shape *s, float x, float y)
{
	return ds_sd_rbox(x, y, s->a, s->b, s->c, s->d, s->r);
}

static float sd_poly(const shape *s, float x, float y)
{
	return ds_sd_poly(s->p, s->n, x, y);
}

static float sd(const shape *s, float x, float y)
{
	switch (s->kind) {
	case SH_BOX:
		return sd_box(s, x, y);
	case SH_RING:
		return fabsf(sd_box(s, x, y)) - s->w;
	case SH_LINES: {
		float m = 1e9f;
		int i;

		/* Round where the lines meet, as a stroke's round join is. */
		for (i = 0; i + 1 < s->n; i++) {
			float e = ds_sd_segment(x, y, s->p[i * 2], s->p[i * 2 + 1],
			                     s->p[i * 2 + 2], s->p[i * 2 + 3]);
			if (e < m) m = e;
		}
		return m - s->w;
	}
	case SH_SECTOR: {
		float h = x - s->a, u = s->b - y;   /* across, and up */
		float edge = fabsf(h) * cosf(s->d) - u * sinf(s->d);
		float circle = sqrtf(h * h + u * u) - s->c;

		return edge > circle ? edge : circle;
	}
	case SH_ARC: {
		float h = x - s->a, u = s->b - y;
		float ex = s->c * sinf(s->d), ey = s->c * cosf(s->d);
		float d0, d1;

		if (fabsf(atan2f(h, u)) <= s->d)
			return fabsf(sqrtf(h * h + u * u) - s->c) - s->w;
		/* round caps past the ends */
		d0 = sqrtf((h - ex) * (h - ex) + (u - ey) * (u - ey));
		d1 = sqrtf((h + ex) * (h + ex) + (u - ey) * (u - ey));
		return (d0 < d1 ? d0 : d1) - s->w;
	}
	case SH_POLY:
		return sd_poly(s, x, y);
	case SH_SWEEP: {
		float h = x - s->a, u = s->b - y;
		float th = atan2f(h, u), ex, ey, d0, d1;

		if (th < 0) th += 2 * (float)M_PI;
		if (th <= s->d) return fabsf(sqrtf(h * h + u * u) - s->c) - s->w;
		/* round caps at its two ends: straight up, and at d */
		ex = s->c * sinf(s->d);
		ey = s->c * cosf(s->d);
		d0 = sqrtf(h * h + (u - s->c) * (u - s->c));
		d1 = sqrtf((h - ex) * (h - ex) + (u - ey) * (u - ey));
		return (d0 < d1 ? d0 : d1) - s->w;
	}
	case SH_HOOK: {
		/* along the arms (h) and across them (v), the arms' side first */
		float len = fabsf(s->d), h = (x - s->a) * (s->d < 0 ? -1.0f : 1.0f);
		float v = fabsf(y - s->b);

		if (h <= 0) return fabsf(sqrtf(h * h + v * v) - s->c) - s->w;
		if (h <= len) return fabsf(v - s->c) - s->w;
		/* round caps past the arms' ends */
		return sqrtf((h - len) * (h - len) + (v - s->c) * (v - s->c)) - s->w;
	}
	}
	return 1e9f;
}

static shape box(float x0, float y0, float x1, float y1, float r)
{
	float m = (x1 - x0 < y1 - y0 ? x1 - x0 : y1 - y0) / 2;

	return (shape){ .kind = SH_BOX, .a = x0, .b = y0, .c = x1, .d = y1,
	                .r = r < m ? r : m };
}

/* ---- painting -----------------------------------------------------------------
 *
 * Into floats, premultiplied RGBA, one shape at a time over the mark it is in,
 * with "over". A cut is the other operation: what is under a shape grown by
 * `grow` units is taken away, so a slash or a bolt stands apart from what it
 * crosses on whatever ground the corner is on, not on a color painted to look
 * like the ground. */

typedef struct {
	float *f;            /* w * h * 4 */
	int w, h;
	float scale;
	float ox;            /* the mark's left in the row, in units */
	float mw;            /* and its width */
} canvas;

static void apply(canvas *cv, const shape *s, const ds_rgb *col, float grow, float k)
{
	float soft = 1.0f / cv->scale;   /* a pixel, in units */
	int x0 = (int)floorf((cv->ox - 1 + STATUS_PAD) * cv->scale);
	int x1 = (int)ceilf((cv->ox + cv->mw + 1 + STATUS_PAD) * cv->scale);
	int x, y;

	if (x0 < 0) x0 = 0;
	if (x1 > cv->w) x1 = cv->w;
	for (y = 0; y < cv->h; y++)
		for (x = x0; x < x1; x++) {
			float ux = (x + 0.5f) / cv->scale - STATUS_PAD - cv->ox;
			float uy = (y + 0.5f) / cv->scale - STATUS_PAD;
			float cov = clampf(0.5f - (sd(s, ux, uy) - grow) / soft, 0, 1) * k;
			float *o = cv->f + ((size_t)y * cv->w + x) * 4;
			int k;

			if (cov <= 0) continue;
			if (!col) {
				for (k = 0; k < 4; k++) o[k] *= 1 - cov;
				continue;
			}
			o[0] = col->r / 255.0f * cov + o[0] * (1 - cov);
			o[1] = col->g / 255.0f * cov + o[1] * (1 - cov);
			o[2] = col->b / 255.0f * cov + o[2] * (1 - cov);
			o[3] = cov + o[3] * (1 - cov);
		}
}

static void paint(canvas *cv, const shape *s, ds_rgb col) { apply(cv, s, &col, 0, 1.0f); }
static void cut(canvas *cv, const shape *s, float grow) { apply(cv, s, NULL, grow, 1.0f); }

/* `col` over the pixel at `o` with coverage `cov` */
static void over(float *o, ds_rgb col, float cov)
{
	if (cov <= 0) return;
	o[0] = col.r / 255.0f * cov + o[0] * (1 - cov);
	o[1] = col.g / 255.0f * cov + o[1] * (1 - cov);
	o[2] = col.b / 255.0f * cov + o[2] * (1 - cov);
	o[3] = cov + o[3] * (1 - cov);
}

/* `s` drawn `k` times its size from its own (0, 0), then moved by (dx, dy):
 * a box, a ring, lines or a polygon */
static shape scaled(shape s, float k, float dx, float dy)
{
	int i;

	if (s.kind == SH_LINES || s.kind == SH_POLY) {
		for (i = 0; i < s.n; i++) {
			s.p[i * 2] = s.p[i * 2] * k + dx;
			s.p[i * 2 + 1] = s.p[i * 2 + 1] * k + dy;
		}
	} else {
		s.a = s.a * k + dx;
		s.b = s.b * k + dy;
		s.c = s.c * k + dx;
		s.d = s.d * k + dy;
		s.r *= k;
	}
	s.w *= k;
	return s;
}

/* The fan: a wedge and two arcs about (18, 24), the bottom middle of its 36. */
static void wifi_mark(canvas *cv, int steps, const ds_theme *th)
{
	const float q = (float)M_PI / 4;
	bool idle = steps == STATUS_WIFI_IDLE;
	shape part[3] = {
		{ .kind = SH_SECTOR, .a = 18, .b = 24, .c = 8,  .d = q },
		{ .kind = SH_ARC,    .a = 18, .b = 24, .c = 14, .d = q, .w = 2 },
		{ .kind = SH_ARC,    .a = 18, .b = 24, .c = 22, .d = q, .w = 2 },
	};
	int i;

	for (i = 0; i < 3; i++)
		paint(cv, &part[i], idle ? th->text_dim : i < steps ? th->text_soft : th->track);
	if (idle) {
		/* The slash, 4 wide, cut 3 units out of the fan on either side */
		shape slash = { .kind = SH_LINES, .n = 2, .p = { 6, 1.5f, 30, 22.5f }, .w = 2 };

		cut(cv, &slash, 3);
		paint(cv, &slash, th->text_dim);
	}
}

/* The rune, one 3-unit stroke, in its 16. */
static void bt_mark(canvas *cv, const ds_theme *th)
{
	shape rune = { .kind = SH_LINES, .n = 6,
	               .p = { 3, 7, 13, 17, 8, 22, 8, 2, 13, 7, 3, 17 }, .w = 1.5f };

	paint(cv, &rune, th->text_soft);
}

/* The bolt and the plug at the battery's own size, in the 44's units: the
 * bolt a polygon, the plug two prongs, its body and its cord */
static const shape BOLT = { .kind = SH_POLY, .n = 6,
                            .p = { 23, 0.5f, 12, 14, 19, 14, 16, 23.5f, 28.5f, 9.5f, 21.5f, 9.5f } };
#define PLUG_PARTS 4
static const shape PLUG[PLUG_PARTS] = {
	{ .kind = SH_LINES, .n = 2, .p = { 16.5f, 2.5f, 16.5f, 9 }, .w = 1.25f },
	{ .kind = SH_LINES, .n = 2, .p = { 22.5f, 2.5f, 22.5f, 9 }, .w = 1.25f },
	{ .kind = SH_BOX, .a = 13, .b = 8, .c = 26, .d = 15.5f, .r = 2.5f },
	{ .kind = SH_LINES, .n = 2, .p = { 19.5f, 15, 19.5f, 21.5f }, .w = 1.25f },
};

/* The digits' coverage at (x, y) units in the cell, their mask's left at
 * `left`: the mask read between its texels, none outside it */
static float digits_at(const status_digits *d, int left, float x, float y)
{
	float u = x - (float)left - 0.5f, v = y - (float)d->y - 0.5f, fu, fv, c = 0;
	int i, j, di, dj;

	if (u <= -1 || v <= -1 || u >= d->w || v >= d->h) return 0;
	i = (int)floorf(u);
	j = (int)floorf(v);
	fu = u - (float)i;
	fv = v - (float)j;
	for (dj = 0; dj < 2; dj++)
		for (di = 0; di < 2; di++) {
			int x0 = i + di, y0 = j + dj;
			float k = (di ? fu : 1 - fu) * (dj ? fv : 1 - fv);

			if (k > 0 && x0 >= 0 && y0 >= 0 && x0 < d->w && y0 < d->h)
				c += k * (float)d->a[(size_t)y0 * d->w + x0] / 255.0f;
		}
	return c;
}

/* The bolt beside the cell, its room STATUS_BESIDE wide from `x0`: 0.8 of
 * the mark's bolt, 13.2 by 18.4, on the row's middle, at the right end of
 * its room, in **accent-ink**; held at the charge limit, the plug as tall,
 * from the same left, in **text** */
static void beside_mark(canvas *cv, float x0, bool held, const ds_theme *th)
{
	const float bx = x0 + (float)STATUS_BESIDE - 16.5f * 0.8f;
	int i;

	if (held) {
		const float k = 18.4f / 19;

		for (i = 0; i < PLUG_PARTS; i++) {
			shape s = scaled(PLUG[i], k, bx - 13 * k, 12 - 9.2f - 2.5f * k);

			paint(cv, &s, th->text);
		}
	} else {
		shape s = scaled(BOLT, 0.8f, bx - 12 * 0.8f, 12 - 9.2f - 0.5f * 0.8f);

		paint(cv, &s, th->accent_ink);
	}
}

/* The battery with its charge in it (MENU > Battery Icon > Percentage or
 * Both, 2026-12-11): the outline and the tip round a body as wide as the
 * digits and STATUS_NUM_AIR, at least 40; the fill 1 unit inside the outline,
 * up to the body less 8 by 16, with the digits cut out of it, and past its
 * end the digits in the outline's ink. On the cable the fill is in
 * **accent-ink** and the bolt stands beside the body, 0.8 of the mark's own,
 * in its room right of the tip; held at the charge limit, the plug there in
 * **text**. Low, the outline, the fill and the digits in **warning**; at
 * critical the fill blinks and the digits stay. */
static void batt_cell(canvas *cv, const status_marks *m, const ds_theme *th)
{
	ds_rgb col = status_batt_level(m->batt, m->charging) ? th->warning : th->text_soft;
	ds_rgb fcol = m->charging ? th->accent_ink : col;
	const int body = cell_body(m), left = (body - m->num.adv) / 2;
	shape ring = { .kind = SH_RING, .a = 1.5f, .b = 1.5f, .c = (float)body - 1.5f, .d = 22.5f,
	               .r = 6.5f, .w = 1.5f };
	shape tip = box((float)body + 1, 8, (float)body + 4, 16, 1.5f);
	int fw = m->blink_off ? 0 : status_cell_fill(m->batt, body);
	shape fill = box(4, 4, 4 + (float)fw, 20, 4);
	float soft = 1.0f / cv->scale;
	int x0 = (int)floorf((cv->ox - 1 + STATUS_PAD) * cv->scale);
	int x1 = (int)ceilf((cv->ox + body + 1 + STATUS_PAD) * cv->scale);
	int x, y;

	paint(cv, &ring, col);
	paint(cv, &tip, col);
	if (x0 < 0) x0 = 0;
	if (x1 > cv->w) x1 = cv->w;
	/* The fill less the digits, and the digits less the fill: each pixel's
	 * share of the one is what the other leaves it */
	for (y = 0; y < cv->h; y++)
		for (x = x0; x < x1; x++) {
			float ux = (x + 0.5f) / cv->scale - STATUS_PAD - cv->ox;
			float uy = (y + 0.5f) / cv->scale - STATUS_PAD;
			float f = fw ? clampf(0.5f - sd(&fill, ux, uy) / soft, 0, 1) : 0;
			float a = clampf(digits_at(&m->num, left, ux, uy), 0, 1);
			float *o = cv->f + ((size_t)y * cv->w + x) * 4;

			over(o, fcol, f * (1 - a));
			over(o, col, a * (1 - f));
		}
	if (m->charging && !m->beside_apart) beside_mark(cv, (float)(body + 4), m->held, th);
}

/* The battery in its 44: the body's outline on a 40 x 24, the tip, the fill,
 * and the bolt while it charges, or a plug while the charge limit holds it
 * (My pick in the charge limit lab, 2026-11-06): on the cable, not
 * charging. With its charge in it, batt_cell. */
static void batt_mark(canvas *cv, const status_marks *m, const ds_theme *th)
{
	ds_rgb col = status_batt_level(m->batt, m->charging) ? th->warning : th->text_soft;
	shape body = { .kind = SH_RING, .a = 1.5f, .b = 1.5f, .c = 38.5f, .d = 22.5f,
	               .r = 6.5f, .w = 1.5f };
	shape tip = box(41, 8, 44, 16, 1.5f);
	int fw = status_batt_fill(m->batt);

	if (m->num.a) {
		batt_cell(cv, m, th);
		return;
	}
	paint(cv, &body, col);
	paint(cv, &tip, col);
	if (fw && !m->blink_off) {
		shape fill = box(6, 6, 6 + (float)fw, 18, 3);

		/* lime is success, DESIGN.md 1.3: charging */
		paint(cv, &fill, m->charging ? th->accent_ink : col);
	}
	if (m->charging && m->held) {
		/* Two prongs, the body, the cord, in the outline's ink */
		int i;

		for (i = 0; i < PLUG_PARTS; i++) cut(cv, &PLUG[i], 1.5f);
		for (i = 0; i < PLUG_PARTS; i++) paint(cv, &PLUG[i], th->text);
	} else if (m->charging) {
		cut(cv, &BOLT, 1.5f);
		paint(cv, &BOLT, th->accent_ink);
	}
}

/* File Transfer behind the shelf in its 24: an arrow up and one down, a
 * 2.5-unit stroke, in **text-dim** with nothing moving and **text-soft**
 * while files do, and then a 2-unit ring round them of radius 11 in
 * **track**, filled in **accent-ink** clockwise from the top. */
static void xfer_mark(canvas *cv, const status_marks *m, const ds_theme *th)
{
	ds_rgb ink = m->xfer_moving ? th->text_soft : th->text_dim;
	shape up  = { .kind = SH_LINES, .n = 2, .p = { 9, 18, 9, 9 }, .w = 1.25f };
	shape uph = { .kind = SH_POLY,  .n = 3, .p = { 9, 5, 5, 10, 13, 10 } };
	shape dn  = { .kind = SH_LINES, .n = 2, .p = { 15, 6, 15, 15 }, .w = 1.25f };
	shape dnh = { .kind = SH_POLY,  .n = 3, .p = { 15, 19, 11, 14, 19, 14 } };

	if (m->xfer_moving) {
		shape track = { .kind = SH_ARC, .a = 12, .b = 12, .c = 11, .d = (float)M_PI, .w = 1 };
		int pct = m->xfer_pct < 0 ? 0 : m->xfer_pct > 100 ? 100 : m->xfer_pct;

		paint(cv, &track, th->track);
		if (pct > 0) {
			shape sweep = { .kind = SH_SWEEP, .a = 12, .b = 12, .c = 11,
			                .d = 2 * (float)M_PI * (float)pct / 100.0f, .w = 1 };

			paint(cv, &sweep, th->accent_ink);
		}
	}
	paint(cv, &up, ink);
	paint(cv, &uph, ink);
	paint(cv, &dn, ink);
	paint(cv, &dnh, ink);
}

/* Sync in its 24: two arrows round a circle, each an arc of radius 6.5 a
 * little short of a half, a 2.5-unit stroke as File Transfer's arrows, its
 * head at its clockwise end. While files move, in **text-soft** in File
 * Transfer's ring (radius 11, **track**, swept in **accent-ink** clockwise
 * from the top as far as they have); after a sync cut short, in
 * **warning** with no ring. */
static void sync_mark(canvas *cv, const status_marks *m, const ds_theme *th)
{
	const float r = 6.5f, cx = 12, cy = 12;
	ds_rgb ink = m->sync == STATUS_SYNC_WARN ? th->warning : th->text_soft;
	int k, i;

	if (m->sync == STATUS_SYNC_RING) {
		shape track = { .kind = SH_ARC, .a = 12, .b = 12, .c = 11, .d = (float)M_PI, .w = 1 };
		int pct = m->sync_pct < 0 ? 0 : m->sync_pct > 100 ? 100 : m->sync_pct;

		paint(cv, &track, th->track);
		if (pct > 0) {
			shape sweep = { .kind = SH_SWEEP, .a = 12, .b = 12, .c = 11,
			                .d = 2 * (float)M_PI * (float)pct / 100.0f, .w = 1 };

			paint(cv, &sweep, th->accent_ink);
		}
	}
	for (k = 0; k < 2; k++) {
		/* The top arc from the left, the bottom one from the right (angles
		 * clockwise from three o'clock, the screen's y down) */
		const float a0 = (float)M_PI * (k ? 0.12f : 1.12f), a1 = a0 + (float)M_PI * 0.70f;
		shape arc = { .kind = SH_LINES, .n = 9, .w = 1.25f };
		float ex = cx + r * cosf(a1), ey = cy + r * sinf(a1), tx = -sinf(a1), ty = cosf(a1);
		float nx = cosf(a1), ny = sinf(a1);
		shape head = { .kind = SH_POLY, .n = 3, .p = {
			ex + tx * 3.5f, ey + ty * 3.5f,
			ex - nx * 3.0f - tx * 0.5f, ey - ny * 3.0f - ty * 0.5f,
			ex + nx * 3.0f - tx * 0.5f, ey + ny * 3.0f - ty * 0.5f } };

		for (i = 0; i < 9; i++) {
			float t = a0 + (a1 - a0) * (float)i / 8.0f;

			arc.p[2 * i] = cx + r * cosf(t);
			arc.p[2 * i + 1] = cy + r * sinf(t);
		}
		paint(cv, &arc, ink);
		paint(cv, &head, ink);
	}
}

/* System Update and the downloads at work, in the row's whole 24: an arrow
 * down into a tray, in **text-soft**, in a ring of **text-dim** swept
 * clockwise from the top in **accent-ink** as far as the download. The ring
 * and the arrow take the battery outline's 3-unit stroke and fill the row,
 * so the mark stands as tall and as heavy as the fan and the battery beside
 * it (1.1.0: the download mark in the top bar now matches the other marks'
 * size - its 2-unit ring and small arrow read a size smaller). */
static void update_mark(canvas *cv, const status_marks *m, const ds_theme *th)
{
	shape shaft = { .kind = SH_LINES, .n = 2, .p = { 12, 5, 12, 12.5f }, .w = 1.5f };
	shape head  = { .kind = SH_POLY,  .n = 3, .p = { 12, 16.5f, 7, 11, 17, 11 } };
	shape tray  = { .kind = SH_LINES, .n = 4, .p = { 6.5f, 14.5f, 6.5f, 17.5f, 17.5f, 17.5f, 17.5f, 14.5f }, .w = 1.25f };
	shape track = { .kind = SH_ARC, .a = 12, .b = 12, .c = 10.5f, .d = (float)M_PI, .w = 1.5f };
	int pct = m->update_pct < 0 ? 0 : m->update_pct > 100 ? 100 : m->update_pct;

	/* the ring whole in **text-dim**, so it reads as one round mark the
	 * row's height, as the battery's outline reads as its body */
	paint(cv, &track, th->text_dim);
	if (pct > 0) {
		shape sweep = { .kind = SH_SWEEP, .a = 12, .b = 12, .c = 10.5f,
		                .d = 2 * (float)M_PI * (float)pct / 100.0f, .w = 1.5f };

		paint(cv, &sweep, th->accent_ink);
	}
	paint(cv, &shaft, th->text_soft);
	paint(cv, &head, th->text_soft);
	paint(cv, &tray, th->text_soft);
}

/* Headphones in their 24: a headband over the top, a 3-unit stroke as the
 * rune's, its ends down inside two cups 6 by 10 with the battery's tip's
 * corners. */
static void phones_mark(canvas *cv, const ds_theme *th)
{
	shape band = { .kind = SH_ARC, .a = 12, .b = 14, .c = 9, .d = 1.75f, .w = 1.5f };
	shape left = box(1.5f, 13, 7.5f, 23, 2.5f), right = box(16.5f, 13, 22.5f, 23, 2.5f);

	paint(cv, &band, th->text_soft);
	paint(cv, &left, th->text_soft);
	paint(cv, &right, th->text_soft);
}

/* The mute switch down in its 26: the volume bar's speaker, a body and a
 * cone opening right, and a cross where its waves would be, a 3-unit stroke
 * as the headphones', all in **text-soft** */
static void muted_mark(canvas *cv, const ds_theme *th)
{
	shape body = box(1.5f, 8, 7.5f, 16, 1.5f);
	shape cone = { .kind = SH_POLY, .n = 4, .p = { 6, 8.5f, 13.5f, 2.5f, 13.5f, 21.5f, 6, 15.5f } };
	shape a = { .kind = SH_LINES, .n = 2, .p = { 17.5f, 8, 24.5f, 16 }, .w = 1.5f };
	shape b = { .kind = SH_LINES, .n = 2, .p = { 17.5f, 16, 24.5f, 8 }, .w = 1.5f };

	paint(cv, &body, th->text_soft);
	paint(cv, &cone, th->text_soft);
	paint(cv, &a, th->text_soft);
	paint(cv, &b, th->text_soft);
}

/* The second card being read, in its 20: a microSD card, filled, its top
 * right corner cut and a notch in its right side (src/ds/glyph.c's CARD,
 * the lab's shape), in **text-soft** at its pulse's strength */
float status_card2_alpha(int step)
{
	static const float K[STATUS_CARD2_STEPS] = { 1.0f, 0.68f, 0.35f, 0.68f };

	return K[((step % STATUS_CARD2_STEPS) + STATUS_CARD2_STEPS) % STATUS_CARD2_STEPS];
}

static void card2_mark(canvas *cv, int step, const ds_theme *th)
{
	shape card = { .kind = SH_POLY, .n = 9, .p = {
		3, 1.5f, 13.5f, 1.5f, 17.5f, 5.5f, 17.5f, 9.5f, 16, 11,
		16, 13, 17.5f, 14.5f, 17.5f, 22.5f, 3, 22.5f } };

	apply(cv, &card, &th->text_soft, 0, status_card2_alpha(step));
}

/* Online through a phone's USB tethering, in its 30 (My pick in the phone
 * tethering lab, 2026-11-30): two links of a chain, each half a circle of
 * radius 4.5 with arms 4 long toward the other, and a bar 10 long through
 * both, a 3-unit stroke as the rune's, in **text-soft** */
static void tether_mark(canvas *cv, const ds_theme *th)
{
	shape left = { .kind = SH_HOOK, .a = 8.5f, .b = 12, .c = 4.5f, .d = 4, .w = 1.5f };
	shape right = { .kind = SH_HOOK, .a = 21.5f, .b = 12, .c = 4.5f, .d = -4, .w = 1.5f };
	shape bar = { .kind = SH_LINES, .n = 2, .p = { 10, 12, 20, 12 }, .w = 1.5f };

	paint(cv, &left, th->text_soft);
	paint(cv, &right, th->text_soft);
	paint(cv, &bar, th->text_soft);
}

/* A plug waiting in its 24: a USB plug pointing up, its metal end two
 * prongs over a body, and the cable under it, a 2.5-unit stroke, in
 * **accent-ink**: something waits for an answer */
static void usb_mark(canvas *cv, const ds_theme *th)
{
	shape shell = box(7, 2, 17, 9, 1.0f);
	shape body = box(5, 9, 19, 18, 2.5f);
	shape cable = { .kind = SH_LINES, .n = 2, .p = { 12, 18, 12, 23 }, .w = 1.25f };
	shape slot1 = box(9, 4, 11, 7, 0.5f), slot2 = box(13, 4, 15, 7, 0.5f);

	paint(cv, &shell, th->accent_ink);
	cut(cv, &slot1, 0.0f);
	cut(cv, &slot2, 0.0f);
	paint(cv, &body, th->accent_ink);
	paint(cv, &cable, th->accent_ink);
}

/* ---- the row ------------------------------------------------------------------- */

#define W_XFER   24
#define W_SYNC   24
#define W_UPDATE 24
#define W_USB    24
#define W_BT     16
#define W_PHONES 24
#define W_MUTED  26
#define W_WIFI 36
#define W_TETHER 30
#define W_CARD2 20

static int wifi_of(const status_marks *m)
{
	if (m->wifi < STATUS_WIFI_IDLE) return STATUS_WIFI_NONE;
	return m->wifi > STATUS_WIFI_FULL ? STATUS_WIFI_FULL : m->wifi;
}

int status_marks_width(const status_marks *m)
{
	int w = 0, n = 0;

	if (m->usb) { w += W_USB; n++; }
	if (m->update) { w += W_UPDATE; n++; }
	if (m->xfer) { w += W_XFER; n++; }
	if (m->sync) { w += W_SYNC; n++; }
	if (m->bt) { w += W_BT; n++; }
	if (m->phones) { w += W_PHONES; n++; }
	if (wifi_of(m) != STATUS_WIFI_NONE) { w += W_WIFI; n++; }
	if (m->tether) { w += W_TETHER; n++; }
	if (m->muted) { w += W_MUTED; n++; }
	if (m->card2) { w += W_CARD2; n++; }
	if (m->batt >= 0) { w += status_batt_width(m); n++; }
	if (m->batt >= 0 && m->pct_w > 0) w += m->pct_w + STATUS_PCT_GAP;
	return n ? w + (n - 1) * STATUS_GAP : 0;
}

void status_marks_size(const status_marks *m, float scale, int *w, int *h)
{
	*w = (int)ceilf((status_marks_width(m) + STATUS_PAD * 2) * scale);
	*h = (int)ceilf((STATUS_ROW + STATUS_PAD * 2) * scale);
}

void status_marks_render(uint32_t *px, int w, int h, int stride, float scale,
                         int theme, const status_marks *m)
{
	canvas cv = { NULL, w, h, scale, 0, 0 };
	const ds_theme *th;
	int x, y, wifi = wifi_of(m);

	if (w <= 0 || h <= 0) return;
	for (y = 0; y < h; y++) memset(px + (size_t)y * stride, 0, (size_t)w * sizeof *px);
	if (!(cv.f = calloc((size_t)w * h * 4, sizeof *cv.f))) return;
	if (theme < 0 || theme >= DS_THEMES) theme = DS_LIGHT;
	th = theme_at(theme);

	/* Left to right: a plug waiting, File Transfer, the rune, headphones,
	 * the fan, the phone's link, the mute switch down, the second card being
	 * read, the battery, at the row's right end */
	if (m->usb) {
		cv.mw = W_USB;
		usb_mark(&cv, th);
		cv.ox += W_USB + STATUS_GAP;
	}
	if (m->update) {
		cv.mw = W_UPDATE;
		update_mark(&cv, m, th);
		cv.ox += W_UPDATE + STATUS_GAP;
	}
	if (m->xfer) {
		cv.mw = W_XFER;
		xfer_mark(&cv, m, th);
		cv.ox += W_XFER + STATUS_GAP;
	}
	if (m->sync) {
		cv.mw = W_SYNC;
		sync_mark(&cv, m, th);
		cv.ox += W_SYNC + STATUS_GAP;
	}
	if (m->bt) {
		cv.mw = W_BT;
		bt_mark(&cv, th);
		cv.ox += W_BT + STATUS_GAP;
	}
	if (m->phones) {
		cv.mw = W_PHONES;
		phones_mark(&cv, th);
		cv.ox += W_PHONES + STATUS_GAP;
	}
	if (wifi != STATUS_WIFI_NONE) {
		cv.mw = W_WIFI;
		wifi_mark(&cv, wifi, th);
		cv.ox += W_WIFI + STATUS_GAP;
	}
	if (m->tether) {
		cv.mw = W_TETHER;
		tether_mark(&cv, th);
		cv.ox += W_TETHER + STATUS_GAP;
	}
	if (m->muted) {
		cv.mw = W_MUTED;
		muted_mark(&cv, th);
		cv.ox += W_MUTED + STATUS_GAP;
	}
	if (m->card2) {
		cv.mw = W_CARD2;
		card2_mark(&cv, m->card2_step, th);
		cv.ox += W_CARD2 + STATUS_GAP;
	}
	if (m->batt >= 0) {
		if (m->pct_w > 0) cv.ox += m->pct_w + STATUS_PCT_GAP;   /* the time's room */
		cv.mw = status_batt_width(m);
		batt_mark(&cv, m, th);
	}

	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++) {
			const float *o = cv.f + ((size_t)y * w + x) * 4;
			float k = o[3] > 0 ? 1 / o[3] : 0;
			uint32_t r = (uint32_t)(clampf(o[0] * k, 0, 1) * 255 + 0.5f);
			uint32_t g = (uint32_t)(clampf(o[1] * k, 0, 1) * 255 + 0.5f);
			uint32_t b = (uint32_t)(clampf(o[2] * k, 0, 1) * 255 + 0.5f);
			uint32_t a = (uint32_t)(clampf(o[3], 0, 1) * 255 + 0.5f);

			px[(size_t)y * stride + x] = a << 24 | r << 16 | g << 8 | b;
		}
	free(cv.f);
}

/* ---- the bolt beside the cell, apart ------------------------------------------- */

void status_beside_size(float scale, int *w, int *h)
{
	*w = (int)ceilf((STATUS_BESIDE + STATUS_PAD * 2) * scale);
	*h = (int)ceilf((STATUS_ROW + STATUS_PAD * 2) * scale);
}

void status_beside_render(uint32_t *px, int w, int h, int stride, float scale,
                          int theme, bool held)
{
	canvas cv = { NULL, w, h, scale, 0, STATUS_BESIDE };
	const ds_theme *th;
	int x, y;

	if (w <= 0 || h <= 0) return;
	for (y = 0; y < h; y++) memset(px + (size_t)y * stride, 0, (size_t)w * sizeof *px);
	if (!(cv.f = calloc((size_t)w * h * 4, sizeof *cv.f))) return;
	if (theme < 0 || theme >= DS_THEMES) theme = DS_LIGHT;
	th = theme_at(theme);
	beside_mark(&cv, 0, held, th);
	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++) {
			const float *o = cv.f + ((size_t)y * w + x) * 4;
			float k = o[3] > 0 ? 1 / o[3] : 0;
			uint32_t r = (uint32_t)(clampf(o[0] * k, 0, 1) * 255 + 0.5f);
			uint32_t g = (uint32_t)(clampf(o[1] * k, 0, 1) * 255 + 0.5f);
			uint32_t b = (uint32_t)(clampf(o[2] * k, 0, 1) * 255 + 0.5f);
			uint32_t a = (uint32_t)(clampf(o[3], 0, 1) * 255 + 0.5f);

			px[(size_t)y * stride + x] = a << 24 | r << 16 | g << 8 | b;
		}
	free(cv.f);
}

/* ---- the song's mark ------------------------------------------------------------ */

void status_note_size(float scale, int *w, int *h)
{
	*w = (int)ceilf((STATUS_NOTE + STATUS_PAD * 2) * scale);
	*h = (int)ceilf((STATUS_ROW + STATUS_PAD * 2) * scale);
}

void status_note_render(uint32_t *px, int w, int h, int stride, float scale,
                        int theme, bool paused)
{
	canvas cv = { NULL, w, h, scale, 0, STATUS_NOTE };
	const ds_theme *th;
	int x, y;

	if (w <= 0 || h <= 0) return;
	for (y = 0; y < h; y++) memset(px + (size_t)y * stride, 0, (size_t)w * sizeof *px);
	if (!(cv.f = calloc((size_t)w * h * 4, sizeof *cv.f))) return;
	if (theme < 0 || theme >= DS_THEMES) theme = DS_LIGHT;
	th = theme_at(theme);
	if (paused) {
		shape a = box(6, 3, 10.5f, 21, 1.5f), b = box(13.5f, 3, 18, 21, 1.5f);

		paint(&cv, &a, th->accent_ink);
		paint(&cv, &b, th->accent_ink);
	} else {
		/* Two heads low left and higher right, their stems up from their
		 * right sides, and one beam across the tops, falling to the left */
		shape h1 = { .kind = SH_LINES, .n = 2, .p = { 6.5f, 19.5f, 6.5f, 19.5f }, .w = 3.5f };
		shape h2 = { .kind = SH_LINES, .n = 2, .p = { 17.5f, 17, 17.5f, 17 }, .w = 3.5f };
		shape s1 = { .kind = SH_LINES, .n = 2, .p = { 8.75f, 19, 8.75f, 6 }, .w = 1.25f };
		shape s2 = { .kind = SH_LINES, .n = 2, .p = { 19.75f, 16.5f, 19.75f, 3 }, .w = 1.25f };
		shape beam = { .kind = SH_POLY, .n = 4,
		               .p = { 7.5f, 4.5f, 21, 1, 21, 5, 7.5f, 8.5f } };

		paint(&cv, &s1, th->accent_ink);
		paint(&cv, &s2, th->accent_ink);
		paint(&cv, &beam, th->accent_ink);
		paint(&cv, &h1, th->accent_ink);
		paint(&cv, &h2, th->accent_ink);
	}
	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++) {
			const float *o = cv.f + ((size_t)y * w + x) * 4;
			float k = o[3] > 0 ? 1 / o[3] : 0;
			uint32_t r = (uint32_t)(clampf(o[0] * k, 0, 1) * 255 + 0.5f);
			uint32_t g = (uint32_t)(clampf(o[1] * k, 0, 1) * 255 + 0.5f);
			uint32_t b = (uint32_t)(clampf(o[2] * k, 0, 1) * 255 + 0.5f);
			uint32_t a = (uint32_t)(clampf(o[3], 0, 1) * 255 + 0.5f);

			px[(size_t)y * stride + x] = a << 24 | r << 16 | g << 8 | b;
		}
	free(cv.f);
}
