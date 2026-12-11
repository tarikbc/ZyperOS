/* SPDX-License-Identifier: GPL-3.0-only */
/* See cornerturn.h. */
#include "cornerturn.h"

#include <string.h>

#include "design.h"

void cturn_reset(cturn *t)
{
	memset(t, 0, sizeof *t);
	t->out = -1;
}

static bool same_faces(const cturn *t, const cturn_face *f, int n)
{
	int k;

	if (t->n != n) return false;
	for (k = 0; k < n; k++)
		if (t->key[k] != f[k].key) return false;
	return true;
}

/* 0 to 255 for a fraction, rounded */
static int alpha_of(float k)
{
	if (k <= 0.0f) return 0;
	if (k >= 1.0f) return 255;
	return (int)(k * 255.0f + 0.5f);
}

void cturn_step(cturn *t, uint32_t now, const cturn_face *f, int n, cturn_frame *out)
{
	uint32_t in;
	int k;

	*out = (cturn_frame){ .face_out = -1, .face_in = -1, .wait = CTURN_NEVER };
	if (n > CTURN_FACES) n = CTURN_FACES;
	if (n <= 0) {
		cturn_reset(t);
		return;
	}
	if (!t->on) {
		/* The first frame: the first face, whole, its hold from now */
		t->on = true;
		t->i = 0;
		t->out = -1;
		t->at = now;
	} else if (!same_faces(t, f, n)) {
		/* What can be shown changed: the face that was there if it still
		 * can be, the first if not, whole, its hold from now */
		int was = t->key[t->i], j = 0;

		for (k = n - 1; k >= 0; k--)
			if (f[k].key == was) j = k;
		t->i = j;
		t->out = -1;
		t->at = now;
	} else if (now - t->seen > DS_MS_HOLD_CORNER) {
		/* Off the screen for longer than a hold (a frame comes at least
		 * once a second while the top bar is up, and at each turn's
		 * moment): the face there starts its hold over, and a turn that
		 * was moving is over */
		t->out = -1;
		t->at = now;
	}
	t->seen = now;
	t->n = n;
	for (k = 0; k < n; k++) t->key[k] = f[k].key;

	if (n > 1 && now - t->at >= DS_MS_HOLD_CORNER) {
		/* A turn: the one there goes out, the next comes in, and the
		 * room glides from the one's width */
		t->out = t->i;
		t->w_from = f[t->i].w;
		t->i = (t->i + 1) % n;
		t->at = now;
	}
	in = now - t->at;
	if (t->out >= 0 && t->out < n && in < 2u * DS_MS_FADE_OUT) {
		/* Out over fade-out, linear, then in over as long; the room in
		 * move, out, from the turn's start */
		float g = ds_out((float)in / DS_MS_MOVE);

		if (in < DS_MS_FADE_OUT) {
			out->face_out = t->out;
			out->alpha_out = alpha_of(1.0f - (float)in / DS_MS_FADE_OUT);
		}
		out->face_in = t->i;
		out->alpha_in = in < DS_MS_FADE_OUT ? 0 : alpha_of((float)(in - DS_MS_FADE_OUT) / DS_MS_FADE_OUT);
		out->room = t->w_from + (int)((float)(f[t->i].w - t->w_from) * g + (f[t->i].w >= t->w_from ? 0.5f : -0.5f));
		out->wait = 0;
		return;
	}
	t->out = -1;
	out->face_in = t->i;
	out->alpha_in = 255;
	out->room = f[t->i].w;
	out->wait = n > 1 ? DS_MS_HOLD_CORNER - in : CTURN_NEVER;
}

void cturn_at(cturn *t, uint32_t ms, const cturn_face *f, int n, cturn_frame *out)
{
	uint32_t at;

	cturn_reset(t);
	/* A frame at each turn's moment, as the turns ask for, then the one
	 * asked: no gap is longer than a hold, so none reads as away */
	for (at = 0; at < ms; at += DS_MS_HOLD_CORNER) cturn_step(t, at, f, n, out);
	cturn_step(t, ms, f, n, out);
}
