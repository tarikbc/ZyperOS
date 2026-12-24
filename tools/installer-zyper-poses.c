/* SPDX-License-Identifier: GPL-3.0-only */
/* Zyper's extra poses for the installer's tile scenes, drawn by the
 * launcher's own model (src/zyperbody.c), printed as tools/installer-zyper.c
 * prints its frames. tools/installer-zyper-scenes.py builds and runs it. */
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "zyper.h"

#define ACCENT 0xbef23cu

static void body(const char *name, int i, const zy_body_pose *p, uint32_t now)
{
	uint8_t c[ZY_BODY_ROWS][ZY_BODY_COLS];
	int x, y;
	zy_body(p, now, c);
	zy_outline(&c[0][0], ZY_BODY_COLS, ZY_BODY_ROWS, ZY_BODY_COLS);
	printf("frame %s-%d %d %d\n", name, i, ZY_BODY_COLS, ZY_BODY_ROWS);
	for (y = 0; y < ZY_BODY_ROWS; y++) {
		for (x = 0; x < ZY_BODY_COLS; x++)
			putchar(c[y][x] == ZY_NONE ? '.' : "0123456789abcdef"[c[y][x]]);
		putchar('\n');
	}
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
	/* Nodding, his mouth open on what he holds: the head from up (pitch 1)
	 * to down (-1) in nine steps, about his neck; braced, his tail going */
	for (i = 0; i < 9; i++) {
		p = rest(); p.pitch = 1.0f - i * 0.25f; p.pant = 1; p.wag = 1; p.ear = 0.2f + 0.1f * i;
		p.squash = 1.0f - 0.01f * i;
		body("nod", i, &p, i * 40);
	}
	/* The same, wagging hard (his tail's time moved on) for the frames between */
	for (i = 0; i < 9; i++) {
		p = rest(); p.pitch = 1.0f - i * 0.25f; p.pant = 1; p.wag = 1; p.ear = 0.2f + 0.1f * i;
		p.squash = 1.0f - 0.01f * i;
		body("nodw", i, &p, 200 + i * 40);
	}
	/* A happy hop on the spot */
	for (i = 0; i < 6; i++) {
		float t = i / 5.0f;
		p = rest(); p.wag = 1; p.pant = 1; p.pitch = 0.6f;
		if (i == 0 || i == 5) p.squash = 0.9f;
		else { p.air = 1; p.jump_t = t; p.jy = 14 * sinf((float)M_PI * t); p.ear = 0.7f; }
		body("hop", i, &p, i * 30);
	}
	/* Running with something in his mouth: the tongue in, his head high */
	for (i = 0; i < 8; i++) {
		p = rest(); p.gait = ZY_BODY_RUN; p.phase = i / 4.0f; p.wag = 1; p.pitch = 0.5f; p.ear = 0.6f;
		body("runcarry", i, &p, i * 70);
	}
	/* Flopped down beside what he made, tongue out, tail thumping */
	for (i = 0; i < 6; i++) {
		p = rest(); p.duck = 1; p.pant = 1; p.wag = 1; p.pitch = 0.3f;
		body("flop", i, &p, i * 60);
	}
	/* Thrilled: wagging hard, his ears flying, his head bobbing */
	for (i = 0; i < 6; i++) {
		p = rest(); p.wag = 1; p.pant = 1; p.ear = (i % 2) ? 1.0f : 0.3f; p.pitch = (i % 2) ? 0.7f : 0.3f;
		body("thrill", i, &p, i * 25);
	}
	/* His cape unfurling, standing proud */
	for (i = 0; i < 6; i++) {
		p = rest(); p.cape = i / 5.0f; p.pitch = 0.4f + 0.1f * i; p.wag = 1; p.ear = 0.3f;
		body("caping", i, &p, i * 60);
	}
	/* Taking off: crouched, then up, the cape streaming */
	for (i = 0; i < 4; i++) {
		float t = i / 3.0f;
		p = rest(); p.cape = 1; p.cape_fly = t; p.air = i > 0; p.jump_t = 0.3f * t; p.jy = 20 * t;
		p.squash = i == 0 ? 0.84f : 1; p.fly = t; p.ear = t; p.pitch = 0.6f;
		body("takeoff", i, &p, i * 40);
	}
	/* Landed, a hero: standing tall, the cape streaming in the wind */
	for (i = 0; i < 6; i++) {
		p = rest(); p.cape = 1; p.cape_fly = 0.45f + 0.25f * ((i % 3) / 2.0f); p.pitch = 1; p.pant = 1; p.wag = 1;
		body("hero", i, &p, i * 60);
	}
	/* Skidding to a stop: braced, leaning back, his ears flying forward */
	for (i = 0; i < 4; i++) {
		p = rest(); p.duck = 0.42f - 0.07f * i; p.rock = -0.2f + 0.05f * i; p.pitch = 0.8f;
		p.pant = 1; p.ear = 1;
		body("skid", i, &p, i * 40);
	}
	/* At a dog show: stacked, legs square, chin up, still; his chest
	 * swelling a little on the middle frames */
	for (i = 0; i < 6; i++) {
		p = rest(); p.pitch = 1; p.ear = 0.1f; p.wag = 0.2f; p.squash = (i % 3 == 1) ? 1.03f : 1;
		body("show", i, &p, i * 80);
	}
	/* Grinning for the judge: his mouth open, his head a little down */
	for (i = 0; i < 4; i++) {
		p = rest(); p.pitch = 0.2f; p.pant = 1; p.ear = 0.5f; p.wag = 0.4f;
		body("grin", i, &p, i * 60);
	}
	/* Proud on the podium: chin up, tongue out, his chest puffing */
	for (i = 0; i < 6; i++) {
		p = rest(); p.pitch = 1; p.pant = 1; p.wag = 1; p.ear = 0.2f; p.squash = (i % 3 == 1) ? 1.06f : 1;
		body("proud", i, &p, i * 70);
	}
	/* Tilting his head, puzzled: up, down, up */
	for (i = 0; i < 6; i++) {
		p = rest(); p.pitch = 0.8f - 0.9f * sinf((float)M_PI * i / 5.0f); p.ear = 0.2f + 0.15f * i; p.wag = 0.5f;
		body("tilt", i, &p, i * 60);
	}
	/* Boing: squashed flat as the copy snaps back in, then wobbling still */
	{
		static const float sq[6] = { 0.8f, 1.12f, 0.9f, 1.06f, 0.97f, 1 };
		for (i = 0; i < 6; i++) {
			p = rest(); p.squash = sq[i]; p.ear = i < 3 ? 1 : 0.4f; p.pitch = 0.5f; p.pant = i > 2;
			body("boing", i, &p, i * 40);
		}
	}
	return 0;
}
