/* SPDX-License-Identifier: GPL-3.0-only */
/* The launcher's canvas on a panel (src/canvasfit.h), as the four programs
 * that draw in its units take it: the launcher from its profile, and its
 * copy onto the panel (src/device/pixel2.c), Diatom (the level bar,
 * On-Screen Stats and the notices over a game) and portkeys (the same over
 * a port) from the panel's mode.
 *
 * - each handheld's profile: the canvas the launcher makes from its shape
 *   is the one a program over a game makes from its panel, and a unit is
 *   the pixels it always was (0.625 on the Pixel 2 and the R36S, 1 on the
 *   Brick, 0.9375 on the Smart Pro), and the R36S Plus's 720x720 shows
 *   its 1024x1024 canvas at 0.703;
 * - the rule: at least 1024 x 768, the panel's shape on the 8-unit grid,
 *   wider for a wide panel and taller for a narrow one, the 4:3 block's
 *   own canvas on a 4:3 panel; a canvas that is not the panel's shape (a
 *   profile on the wrong panel) goes on it at its own shape, in the middle;
 * - those programs take their place and scale from it and write no panel's
 *   size or scale of their own (the 640x480 box, 0.625, a width over 1024),
 *   which is what drew the canvas on a 720x720 panel as a 640x480 picture
 *   and every notice over a game at 0.70 of a unit.
 *
 *     make check-canvasfit */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/canvas.h"
#include "../src/canvasfit.h"
#include "../src/device/profile.h"

static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { printf("  FAIL "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static bool near(float a, float b) { return fabsf(a - b) < 1e-6f; }

/* The pixels a unit has always been on each handheld */
static const struct { const char *id; float unit; } WAS[] = {
	{ "pixel2", 0.625f }, { "brick", 1.0f }, { "smartpro", 0.9375f }, { "r36s", 0.625f },
	{ "r36splus", 0.703125f }, { "desktop", 1.0f },
};

static void panel(int pw, int ph, int cw, int ch, canvasfit_box want, float unit)
{
	const canvasfit_size c = canvasfit_for(pw, ph);
	const canvasfit_size own = { cw, ch };
	const canvasfit_box b = canvasfit_place(own, pw, ph);
	const float k = canvasfit_scale(own, pw, ph);

	printf("  %dx%d: the %dx%d canvas at %d,%d %dx%d, %.6f px a unit\n", pw, ph, cw, ch, b.x, b.y, b.w,
	       b.h, k);
	if (c.w == cw && c.h == ch)
		CHECK(near(canvasfit_surface_scale(pw, ph), unit), "%dx%d: the surface's own scale is %.6f, not %.6f",
		      pw, ph, canvasfit_surface_scale(pw, ph), unit);
	CHECK(b.x == want.x && b.y == want.y && b.w == want.w && b.h == want.h,
	      "%dx%d: the %dx%d canvas at %d,%d %dx%d, not %d,%d %dx%d", pw, ph, cw, ch, b.x, b.y, b.w, b.h,
	      want.x, want.y, want.w, want.h);
	CHECK(near(k, unit), "%dx%d: %.6f px a unit, not %.6f", pw, ph, k, unit);
}

/* What a file must not hold: a panel's size or scale written in, where it
 * is to come from src/canvasfit.h */
static void none_in(const char *path, const char *const *bad, int n)
{
	FILE *f = fopen(path, "rb");
	char *buf;
	long len;
	int i;

	if (!f) {
		CHECK(0, "%s: cannot be read", path);
		return;
	}
	fseek(f, 0, SEEK_END);
	len = ftell(f);
	rewind(f);
	buf = malloc((size_t)len + 1);
	if (!buf || fread(buf, 1, (size_t)len, f) != (size_t)len) {
		CHECK(0, "%s: cannot be read", path);
		fclose(f);
		free(buf);
		return;
	}
	buf[len] = 0;
	fclose(f);
	for (i = 0; i < n; i++)
		CHECK(!strstr(buf, bad[i]), "%s: \"%s\": a panel's size or scale of its own, not src/canvasfit.h's",
		      path, bad[i]);
	free(buf);
}

int main(void)
{
	int i;

	printf("each handheld's canvas, from its profile and from its panel:\n");
	for (i = 0; plat_profile_at(i); i++) {
		const device_profile *p = plat_profile_at(i);
		const int sw = p->screen.turn % 180 ? p->screen.panel_h : p->screen.panel_w;
		const int sh = p->screen.turn % 180 ? p->screen.panel_w : p->screen.panel_h;
		const canvasfit_size seen = canvasfit_for(sw, sh);
		float k;
		size_t j;

		canvas_init(p);
		k = canvasfit_scale((canvasfit_size){ canvas_w, canvas_h }, sw, sh);

		printf("  %s: %dx%d seen, the launcher's %dx%d, the panel's %dx%d, %.6f px a unit\n", p->id, sw, sh,
		       canvas_w, canvas_h, seen.w, seen.h, k);
		CHECK(seen.w == canvas_w && seen.h == canvas_h,
		      "%s: its profile's %d:%d makes a %dx%d canvas, its %dx%d panel a %dx%d one: the programs "
		      "over a game would draw in other units than the launcher",
		      p->id, p->screen.aspect_w, p->screen.aspect_h, canvas_w, canvas_h, sw, sh, seen.w, seen.h);
		CHECK(canvas_w >= CANVAS_W && canvas_h >= CANVAS_H && canvas_col_x() >= 0 && canvas_row_y() >= 0,
		      "%s: a %dx%d canvas: the 4:3 block does not fit in it", p->id, canvas_w, canvas_h);
		for (j = 0; j < sizeof WAS / sizeof WAS[0]; j++)
			if (!strcmp(WAS[j].id, p->id))
				CHECK(near(k, WAS[j].unit), "%s: %.6f px a unit, not the %.6f it always was", p->id, k,
				      WAS[j].unit);
	}

	printf("shapes:\n");
	{
		static const struct { int sw, sh, w, h; } shapes[] = {
			{ 4, 3, 1024, 768 }, { 16, 9, 1368, 768 }, { 3, 2, 1152, 768 }, { 2, 1, 1536, 768 },
			{ 21, 9, 1536, 768 }, { 5, 4, 1024, 816 }, { 1, 1, 1024, 1024 }, { 3, 4, 1024, 1024 },
			{ 0, 0, 1024, 768 }, { 4, 0, 1024, 768 },
		};
		size_t j;

		for (j = 0; j < sizeof shapes / sizeof shapes[0]; j++) {
			const canvasfit_size c = canvasfit_for(shapes[j].sw, shapes[j].sh);

			printf("  %d:%d: %dx%d\n", shapes[j].sw, shapes[j].sh, c.w, c.h);
			CHECK(c.w == shapes[j].w && c.h == shapes[j].h && c.w % 8 == 0 && c.h % 8 == 0,
			      "%d:%d: a %dx%d canvas, not %dx%d", shapes[j].sw, shapes[j].sh, c.w, c.h, shapes[j].w,
			      shapes[j].h);
		}
	}

	printf("panels:\n");
	panel(640, 480, 1024, 768, (canvasfit_box){ 0, 0, 640, 480 }, 0.625f);
	panel(1024, 768, 1024, 768, (canvasfit_box){ 0, 0, 1024, 768 }, 1.0f);
	panel(1280, 720, 1368, 768, (canvasfit_box){ 0, 0, 1280, 720 }, 0.9375f);
	panel(720, 720, 1024, 1024, (canvasfit_box){ 0, 0, 720, 720 }, 0.703125f);
	/* A 4:3 profile on the 720x720 panel, and a 1:1 one on a 640x480 */
	panel(720, 720, 1024, 768, (canvasfit_box){ 0, 90, 720, 540 }, 0.703125f);
	panel(640, 480, 1024, 1024, (canvasfit_box){ 80, 0, 480, 480 }, 0.46875f);
	{
		const canvasfit_box b = canvasfit_place((canvasfit_size){ 1024, 768 }, 0, 480);

		CHECK(!b.w && !b.h && canvasfit_scale((canvasfit_size){ 1024, 768 }, 0, 480) == 0.0f,
		      "a panel that cannot be read: nothing");
	}

	printf("the programs take it from src/canvasfit.h:\n");
	{
		static const char *const present[] = { "640.0f", "- 320.0f", "- 240.0f", "(panel_w - 640)",
		                                        "(panel_h - 480)" };
		static const char *const diatom[] = { "/ 1024.0f", "/ 768.0f", "< 768 ?", "ov_scale" };
		static const char *const pk[] = { "0.625f", "PANEL_S", "lw = 640", "lh = 480" };

		none_in("src/device/pixel2.c", present, 5);
		none_in("diatom/port/gles_draw.h", diatom, 4);
		none_in("diatom/port/gles_present.h", diatom, 4);
		none_in("diatom/port/brick.c", diatom, 4);
		none_in("diatom/port/pixel2.c", diatom, 4);
		none_in("tools/portkeys.c", pk, 4);
	}

	if (fails) {
		printf("canvasfit: %d failed\n", fails);
		return 1;
	}
	printf("canvasfit: ok\n");
	return 0;
}
