/* SPDX-License-Identifier: GPL-3.0-only */
/* Try It's hero: see stickhero.h. His moves are the stick calibration Zyper
 * lab's; his drawing is the Zyper module's (src/zyperbody.c). */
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

/* ---- his drawing ----------------------------------------------------------- */

zy_body_pose sh_body(const sh_hero *h)
{
	zy_body_pose p;

	memset(&p, 0, sizeof p);
	p.phase = h->phase;
	p.gait = h->gait == SH_RUNS ? ZY_BODY_RUN : h->gait == SH_WALK ? ZY_BODY_WALK : ZY_BODY_STAND;
	p.air = h->air;
	p.jy = h->jy;
	p.jump_t = (float)h->jump_ms / (float)(h->jump_len ? h->jump_len : 1);
	p.squash = h->squash;
	p.duck = h->duck;
	p.pitch = h->pitch;
	p.ear = h->ear;
	p.wag = h->wag;
	p.pant = h->pant;
	return p;
}

void sh_cells(const sh_hero *h, uint32_t now, uint8_t cells[ZY_BODY_ROWS][ZY_BODY_COLS])
{
	const zy_body_pose p = sh_body(h);

	zy_body(&p, now, cells);
}
