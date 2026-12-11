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

/* A stick's ways counted, each once by its own share; the fourth makes him
 * glad (with his hop, where `hop`: on the strip, on his feet) */
static unsigned count(sh_hero *h, int stick, const bool reach[SH_WAYS], uint32_t now, bool hop)
{
	bool *got = h->got[stick ? 1 : 0];
	unsigned ev = 0;
	int w, n = 0;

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
		if (hop && !h->air) jump(h, SH_GLAD_HOP);
		ev |= SH_EV_GLAD;
	}
	if (h->glad && now - h->glad_at >= DS_MS_ZYPER_HOP + DS_MS_ZYPER_PANT) h->glad = false;
	return ev;
}

/* A jump under way goes on to its landing, and a landing squashes him */
static void air_step(sh_hero *h, unsigned dt, uint32_t now)
{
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
}

static float part(unsigned ms, unsigned of)
{
	return of ? (ms >= of ? 1.0f : (float)ms / (float)of) : 1.0f;
}

static void to_mode(sh_hero *h, sh_mode m)
{
	h->mode = m;
	h->mode_ms = 0;
}

/* His stretch at `s` of zyper-stretch: into a play bow, yawning in it; then
 * forward onto his front legs with his hind legs stretched back; then up.
 * Each part on the turn curve. */
static void stretch(sh_hero *h, float s)
{
	h->bow = s < 0.3f ? ds_turn(s / 0.3f) : s < 0.48f ? 1.0f : s < 0.62f ? 1.0f - ds_turn((s - 0.48f) / 0.14f) : 0.0f;
	h->reach = s < 0.48f ? 0.0f : s < 0.62f ? ds_turn((s - 0.48f) / 0.14f) : s < 0.8f ? 1.0f
	           : 1.0f - ds_turn((s - 0.8f) / 0.2f);
	h->yawn = s > 0.1f && s < 0.44f ? sinf(PI_F * (s - 0.1f) / 0.34f) : 0.0f;
	h->duck = s < 0.3f ? 1.0f - ds_turn(s / 0.3f) : 0.0f;
}

unsigned sh_step(sh_hero *h, int stick, float x, float y, unsigned dt, uint32_t now)
{
	const float len = sqrtf(x * x + y * y), m = len < 1.0f ? len : 1.0f;
	const float k = 1.0f - expf(-(float)dt / (float)DS_MS_ZYPER_FOLLOW);
	const int push = m < SH_STILL ? SH_STAND : m < SH_RUN ? SH_WALK : SH_RUNS;
	const float up = fabsf(y) < SH_STILL ? 0.0f : -y;
	const bool side = fabsf(x) >= SH_STILL, down = up <= -SH_RUN;
	const bool reach[SH_WAYS] = { y <= -SH_RUN, y >= SH_RUN, x <= -SH_RUN, x >= SH_RUN };
	/* Along the ground: the push's length is his gait, its left or right
	 * share his way; a push with no such share moves no leg. Past the line
	 * down he lies, so a left or right share there is a crawl, not his
	 * gait: the push's length is past the run line, and it ran his legs
	 * while he lay */
	const int gait = !side ? SH_STAND : down ? SH_CRAWL : push;
	bool glad;
	float speed, lie = 0.0f;
	unsigned ev = 0;

	/* Up and down: past the line a jump, lying down or a crawl, under it
	 * his head. The word is the push's, whatever his secret has him do */
	h->doing = up >= SH_RUN ? SH_DO_JUMP : down ? (gait == SH_CRAWL ? SH_DO_CRAWL : SH_DO_LIE)
	           : gait == SH_RUNS ? SH_DO_RUN : gait == SH_WALK ? SH_DO_WALK
	           : up > 0.0f ? SH_DO_LOOK_UP : up < 0.0f ? SH_DO_LOOK_DOWN : SH_DO_STILL;
	/* His secret's count: the push past the line, down or up, unbroken */
	h->down_ms = down ? h->down_ms + dt : 0;
	h->up_ms = up >= SH_RUN ? h->up_ms + dt : 0;
	h->mode_ms += dt;

	switch (h->mode) {
	case SH_PLAY:
		break;
	case SH_SLEEP: {
		/* The push that put him to sleep: let go (under the still line), it
		 * is over; turned another way, it is a new push */
		const bool downward = y > 0.0f && fabsf(y) >= fabsf(x);
		unsigned breath;

		ev |= count(h, stick, reach, now, false);
		h->gait = SH_STAND;
		h->duck = toward(h->duck, 1.0f, k);
		h->sleep = ds_out(part(h->mode_ms, DS_MS_ZYPER_DOZE));
		h->shut = h->shut || h->mode_ms >= DS_MS_ZYPER_DOZE * 6u / 10u;
		h->curled = h->mode_ms >= DS_MS_ZYPER_DOZE;
		h->pitch = toward(h->pitch, 0.0f, k);
		h->ear = toward(h->ear, 0.0f, k);
		h->wag = toward(h->wag, 0.0f, k);
		h->pant = toward(h->pant, 0.0f, k);
		breath = h->curled ? h->mode_ms - DS_MS_ZYPER_DOZE : 0u;
		h->breath = 0.5f - 0.5f * cosf(2.0f * PI_F * (float)(breath % DS_MS_ZYPER_SLEEP) / (float)DS_MS_ZYPER_SLEEP);
		h->zees_ms = breath;
		if (h->curled && breath >= SH_SNORE_AT) {
			const unsigned n = (breath - SH_SNORE_AT) / DS_MS_ZYPER_SLEEP + 1u;

			if (n > h->snores) {
				h->snores = n;
				ev |= SH_EV_SNORE;
			}
		}
		if (h->held && m < SH_STILL) h->held = false;
		if (m >= SH_STILL && (!h->held || !downward)) {
			/* Awake: his z's go as he opens his eyes, and he stretches */
			h->zees_going = h->curled;
			h->zees_off = now;
			h->curled = h->shut = false;
			h->sleep = h->breath = 0.0f;
			to_mode(h, SH_WAKE);
		}
		return ev;
	}
	case SH_WAKE: {
		const float s = part(h->mode_ms, DS_MS_ZYPER_STRETCH);

		ev |= count(h, stick, reach, now, false);
		h->gait = SH_STAND;
		stretch(h, s);
		h->shut = h->yawn > 0.35f;
		h->ear = 0.5f * h->yawn;
		h->wag = toward(h->wag, s < 0.62f ? 1.0f : 0.4f, k);
		h->pitch = toward(h->pitch, 0.0f, k);
		h->pant = 0.0f;
		if (s < 1.0f) return ev;
		/* ...and does what the push says */
		h->bow = h->reach = h->yawn = 0.0f;
		h->shut = false;
		to_mode(h, SH_PLAY);
		break;
	}
	case SH_CAPE:
		/* His cape unfurls from his shoulders, he stands in it, crouches */
		ev |= count(h, stick, reach, now, false);
		h->gait = SH_STAND;
		h->duck = toward(h->duck, 0.0f, k);
		h->pitch = toward(h->pitch, 0.35f, k);
		h->ear = toward(h->ear, 0.3f, k);
		h->wag = toward(h->wag, 1.0f, k);
		h->pant = toward(h->pant, 0.0f, k);
		h->cape = ds_out(part(h->mode_ms, DS_MS_MOVE));
		h->cape_fly = 0.0f;
		h->squash = h->mode_ms >= DS_MS_MOVE + DS_MS_HOLD_CAPE ? 0.94f : 1.0f;
		if (h->mode_ms >= DS_MS_MOVE + DS_MS_HOLD_CAPE + DS_MS_PRESS) {
			h->squash = 1.0f;
			h->side = h->face;
			h->sx = h->fy = 0.0f;
			to_mode(h, SH_FLY);
			ev |= SH_EV_OFF;
		}
		return ev;
	case SH_FLY: {
		/* Up and away toward the way he faces, leaving on the in curve */
		const float t = part(h->mode_ms, DS_MS_ZYPER_FLY), u = ds_in(t);

		ev |= count(h, stick, reach, now, false);
		h->cape = 1.0f;
		h->duck = 0.0f;
		h->ear = 1.0f;
		h->pant = 0.8f;
		h->wag = 0.0f;
		h->pitch = 0.3f;
		h->fly = toward(h->fly, 1.0f, 1.0f - expf(-(float)dt / 40.0f));
		h->cape_fly = toward(h->cape_fly, 1.0f, 1.0f - expf(-(float)dt / 60.0f));
		h->sx = SH_FLY_ALONG * u;
		h->fy = SH_FLY_UP * (0.12f * t + 0.88f * u);
		h->rock = -0.35f * (t < 0.15f ? t / 0.15f : 1.0f);
		if (t >= 1.0f) to_mode(h, SH_AWAY);
		return ev;
	}
	case SH_AWAY:
		/* Away; back once the stick is let go */
		ev |= count(h, stick, reach, now, false);
		if (h->mode_ms >= DS_MS_HOLD_AWAY && m < SH_STILL) {
			h->face = h->side;
			to_mode(h, SH_BACK);
			ev |= SH_EV_BACK;
		}
		return ev;
	case SH_BACK: {
		/* In from behind him, round the world, landing where he took off */
		const float t = part(h->mode_ms, DS_MS_ZYPER_RETURN), p = ds_out(t);

		ev |= count(h, stick, reach, now, false);
		h->cape = 1.0f;
		h->cape_fly = 1.0f - (t < 0.7f ? 0.0f : (t - 0.7f) / 0.3f);
		h->ear = 1.0f;
		h->pant = 0.8f;
		h->pitch = 0.3f;
		h->fly = t < 0.75f ? 1.0f : 1.0f - (t - 0.75f) / 0.25f;
		h->sx = -SH_BACK_ALONG * (1.0f - p);
		h->fy = SH_BACK_UP * powf(1.0f - p, 1.5f);
		h->rock = -0.2f * (1.0f - t);
		if (t < 1.0f) return ev;
		/* Down: the landing's squash, his cape folding away, a proud pant */
		h->sx = h->fy = h->fly = h->rock = 0.0f;
		h->landed = true;
		h->land_at = now;
		h->squash = 0.94f;
		h->folding = true;
		h->fold_at = now;
		h->glad = true;
		h->glad_at = now - DS_MS_ZYPER_HOP;
		to_mode(h, SH_PLAY);
		return ev;
	}
	}

	h->gait = gait;
	speed = h->gait == SH_STAND ? 0.0f : h->gait == SH_WALK ? 60.0f + 260.0f * m
	        : h->gait == SH_CRAWL ? 50.0f + 110.0f * fabsf(x) : 600.0f;
	if (h->gait == SH_CRAWL) h->off += (x < 0.0f ? -speed : speed) * (float)dt / 1000.0f;
	else if (len > 0.0f) h->off += x / len * speed * (float)dt / 1000.0f;
	h->phase += (float)dt * (h->gait == SH_RUNS ? 0.012f : h->gait == SH_WALK ? 0.0045f
	                         : h->gait == SH_CRAWL ? 0.006f : 0.0f);
	if (x < -SH_STILL) h->face = -1;
	else if (x > SH_STILL) h->face = 1;

	if (up >= SH_RUN && !h->air && (!h->landed || now - h->land_at >= DS_MS_QUICK)) jump(h, SH_JUMP);
	else if (down) lie = 1.0f;
	air_step(h, dt, now);
	h->duck = toward(h->duck, h->air ? 0.0f : lie, k);
	h->pitch = toward(h->pitch, fabsf(up) >= SH_RUN ? up * 0.3f : up, k);

	ev |= count(h, stick, reach, now, true);
	glad = h->glad;

	h->ear = toward(h->ear, h->air ? 1.0f : h->gait == SH_RUNS ? 0.4f : up > 0.5f && up < SH_RUN ? 0.25f : 0.0f, k);
	h->wag = toward(h->wag, glad || h->duck > 0.85f ? 1.0f : 0.0f, k);
	/* The pant: the tongue in and out three times a second */
	h->pant = toward(h->pant, glad || h->gait == SH_RUNS
	                 ? 0.75f + 0.25f * sinf((float)(now % 1000u) / 1000.0f * 3.0f * 2.0f * PI_F) : 0.0f, k);

	/* Back from a flight, his cape folds away */
	if (h->folding) {
		const float t = (float)(now - h->fold_at) / (float)DS_MS_EXIT;

		h->cape = t >= 1.0f ? 0.0f : 1.0f - ds_in(t);
		if (t >= 1.0f) {
			h->cape_fly = 0.0f;
			h->folding = false;
		}
	}
	/* His secret: held long enough past the line, he sleeps or flies */
	if (h->down_ms >= DS_MS_HOLD_EGG) {
		h->gait = SH_STAND;
		h->air = false;
		h->jy = 0.0f;
		h->squash = 1.0f;
		h->held = true;
		h->snores = 0;
		h->shut = h->curled = false;
		h->zees_going = false;
		to_mode(h, SH_SLEEP);
	} else if (h->up_ms >= DS_MS_HOLD_EGG && !h->air) {
		h->cape = 0.0f;
		h->folding = false;
		to_mode(h, SH_CAPE);
	}
	return ev;
}

/* ---- his drawing ----------------------------------------------------------- */

zy_body_pose sh_body(const sh_hero *h)
{
	zy_body_pose p;

	memset(&p, 0, sizeof p);
	p.phase = h->phase;
	p.gait = h->gait == SH_RUNS ? ZY_BODY_RUN : h->gait == SH_WALK ? ZY_BODY_WALK
	         : h->gait == SH_CRAWL ? ZY_BODY_CRAWL : ZY_BODY_STAND;
	p.air = h->air;
	p.jy = h->jy;
	p.jump_t = (float)h->jump_ms / (float)(h->jump_len ? h->jump_len : 1);
	p.squash = h->squash;
	p.duck = h->duck;
	p.pitch = h->pitch;
	p.ear = h->ear;
	p.wag = h->wag;
	p.pant = h->pant;
	p.sleep = h->sleep;
	p.curled = h->curled;
	p.shut = h->shut;
	p.breath = h->breath;
	p.bow = h->bow;
	p.yawn = h->yawn;
	p.reach = h->reach;
	p.fly = h->fly;
	p.rock = h->rock;
	p.cape = h->cape;
	p.cape_fly = h->cape_fly;
	return p;
}

void sh_cells(const sh_hero *h, uint32_t now, uint8_t cells[ZY_BODY_ROWS][ZY_BODY_COLS])
{
	const zy_body_pose p = sh_body(h);

	zy_body(&p, now, cells);
}

float sh_zees(const sh_hero *h, uint32_t now)
{
	if (h->mode == SH_SLEEP && h->curled) return 1.0f;
	if (h->zees_going && now - h->zees_off < DS_MS_EXIT)
		return 1.0f - (float)(now - h->zees_off) / (float)DS_MS_EXIT;
	return 0.0f;
}
