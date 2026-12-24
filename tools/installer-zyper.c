/* SPDX-License-Identifier: GPL-3.0-only */
/* Zyper's whole body for the installer's pictures, drawn by the launcher's
 * own code (src/zyperbody.c) in Try It's poses (src/stickhero.c), frame by
 * frame. tools/installer-zyper.py runs it, adds what he carries, and writes
 * each frame as an SVG into installer/ui/zyper/ (his head it draws from
 * tools/zyperdef.py, as tools/genzyper.py does).
 *
 * Printed as text, one frame after another: "frame <name> <w> <h>", then h
 * rows of w characters, a cell's ZY_ color as a hex digit or "." for none.
 * First a "color <i> <rrggbb>" line for each color, the cape's as Try It
 * makes them from the accent (src/devtools_design.c): the accent, and the
 * accent 11 parts to the outline's 9. */
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "zyper.h"

/* ZyperOS's accent, DESIGN.md's lime */
#define ACCENT 0xbef23cu

static void grid(const char *name, int w, int h, const uint8_t *c, int stride)
{
	int x, y;
	printf("frame %s %d %d\n", name, w, h);
	for (y = 0; y < h; y++) {
		for (x = 0; x < w; x++) {
			uint8_t v = c[y * stride + x];
			putchar(v == ZY_NONE ? '.' : "0123456789abcdef"[v]);
		}
		putchar('\n');
	}
}

static void body(const char *name, int i, const zy_body_pose *p, uint32_t now)
{
	uint8_t c[ZY_BODY_ROWS][ZY_BODY_COLS];
	char n[64];
	zy_body(p, now, c);
	zy_outline(&c[0][0], ZY_BODY_COLS, ZY_BODY_ROWS, ZY_BODY_COLS);
	snprintf(n, sizeof n, "%s-%d", name, i);
	grid(n, ZY_BODY_COLS, ZY_BODY_ROWS, &c[0][0], ZY_BODY_COLS);
}

static zy_body_pose rest(void)
{
	zy_body_pose p;
	memset(&p, 0, sizeof p);
	p.squash = 1;
	return p;
}

int main(void)
{
	zy_body_pose p;
	int i, k;
	uint32_t out = zy_rgb[ZY_OUT];

	for (k = 1; k < ZY_COLORS; k++) {
		uint32_t v = zy_rgb[k];
		if (k == ZY_CAPE) v = ACCENT;
		if (k == ZY_CAPE_IN)
			v = ((ACCENT >> 16 & 255u) * 11 + (out >> 16 & 255u) * 9) / 20 << 16 |
			    ((ACCENT >> 8 & 255u) * 11 + (out >> 8 & 255u) * 9) / 20 << 8 |
			    ((ACCENT & 255u) * 11 + (out & 255u) * 9) / 20;
		printf("color %d %06x\n", k, v);
	}

	/* Walking, his tongue out and his tail going */
	for (i = 0; i < 12; i++) {
		p = rest(); p.gait = ZY_BODY_WALK; p.phase = i / 6.0f; p.wag = 1; p.pant = 1;
		body("walk", i, &p, i * 90);
	}
	/* Walking with something in his mouth: the tongue in */
	for (i = 0; i < 12; i++) {
		p = rest(); p.gait = ZY_BODY_WALK; p.phase = i / 6.0f; p.wag = 1;
		body("carry", i, &p, i * 90);
	}
	for (i = 0; i < 8; i++) {
		p = rest(); p.gait = ZY_BODY_RUN; p.phase = i / 4.0f; p.pant = 1; p.ear = 0.6f;
		body("run", i, &p, i * 70);
	}
	/* Standing, wagging */
	for (i = 0; i < 6; i++) {
		p = rest(); p.wag = 1; p.pant = 1;
		body("wag", i, &p, i * 48);
	}
	/* Asleep, curled up, breathing */
	for (i = 0; i < 6; i++) {
		p = rest(); p.curled = 1; p.shut = 1; p.breath = (i < 3 ? i : 6 - i) / 3.0f;
		body("sleep", i, &p, 0);
	}
	/* Flying in his cape */
	for (i = 0; i < 6; i++) {
		p = rest(); p.fly = 1; p.air = 1; p.jump_t = 0.5f; p.cape = 1; p.cape_fly = 1;
		p.pant = 1; p.ear = 1;
		body("fly", i, &p, i * 28);
	}
	/* A jump on the spot: crouch, up, down, land */
	for (i = 0; i < 8; i++) {
		float t = i / 7.0f;
		p = rest(); p.wag = 1; p.pant = 1;
		if (i == 0 || i == 7) p.squash = 0.86f;
		else { p.air = 1; p.jump_t = t; p.jy = 34 * sinf((float)M_PI * t); p.ear = 0.8f; }
		body("jump", i, &p, i * 48);
	}
	/* Digging: nose down, front low, his fore legs going */
	for (i = 0; i < 6; i++) {
		p = rest(); p.gait = ZY_BODY_RUN; p.phase = i / 3.0f; p.pitch = -1; p.rock = 0.42f;
		p.wag = 1; p.ear = 0.3f;
		body("dig", i, &p, i * 60);
	}
	/* The working screen's scenes (installer/ui/scenes.js), from the same
	 * pose's other fields. Sniffing along: walking slowly, nose down */
	for (i = 0; i < 12; i++) {
		p = rest(); p.gait = ZY_BODY_WALK; p.phase = i / 6.0f; p.pitch = -1; p.wag = 0.6f; p.ear = 0.2f;
		body("sniff", i, &p, i * 90);
	}
	/* The play bow, wagging */
	for (i = 0; i < 6; i++) {
		p = rest(); p.bow = 1; p.wag = 1; p.pant = 1;
		body("bow", i, &p, i * 48);
	}
	/* Kicking dirt back: his hind legs thrown out behind and in again */
	for (i = 0; i < 6; i++) {
		p = rest(); p.reach = (i % 2) ? 1.0f : 0.25f; p.pitch = 0.4f; p.wag = 1;
		body("kick", i, &p, i * 60);
	}
	/* A shake: all of him turned one way and the other, his ears flying */
	for (i = 0; i < 6; i++) {
		p = rest(); p.rock = (i % 2) ? 0.18f : -0.18f; p.ear = 1; p.wag = 1;
		body("shake", i, &p, i * 40);
	}
	/* A yawn into a bow and out of it */
	for (i = 0; i < 6; i++) {
		float t = (i < 3 ? i : 6 - i) / 3.0f;
		p = rest(); p.bow = t; p.yawn = t;
		body("yawn", i, &p, 0);
	}
	/* Creeping up on his belly */
	for (i = 0; i < 8; i++) {
		p = rest(); p.gait = ZY_BODY_CRAWL; p.duck = 1; p.phase = i / 4.0f; p.ear = 0.7f;
		body("crawl", i, &p, i * 90);
	}
	/* Standing, his head up, pleased with himself */
	for (i = 0; i < 6; i++) {
		p = rest(); p.pitch = 1; p.wag = 1; p.pant = 1;
		body("look", i, &p, i * 48);
	}
	/* Prancing, his head high, his mouth shut on what he carries */
	for (i = 0; i < 12; i++) {
		p = rest(); p.gait = ZY_BODY_WALK; p.phase = i / 6.0f; p.wag = 1; p.pitch = 0.5f;
		body("prance", i, &p, i * 80);
	}
	/* Tired: lying down, eyes shut, his head going down */
	for (i = 0; i < 6; i++) {
		p = rest(); p.duck = 1; p.sleep = 0.4f + 0.1f * (i < 3 ? i : 6 - i); p.shut = 1;
		body("tired", i, &p, i * 120);
	}
	return 0;
}
