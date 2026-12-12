/* SPDX-License-Identifier: GPL-3.0-only */
/* The two serial halves' controls with no device in them (tools/sppad.h):
 * frames as each board lays them out, buttons as keys, sticks as axes.
 * tools/sppad.c reads the ports with them, tools/sppad-check.c holds them on
 * a computer. */
#include <stdbool.h>
#include "sppad.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void sp_reader_init(sp_reader *r)
{
	memset(r, 0, sizeof *r);
}

/* What was held is no frame: its head goes, and what follows is kept from
 * the next head in it, if there is one */
static void resync(sp_reader *r)
{
	int i;

	for (i = 1; i < r->n && r->buf[i] != SP_HEAD; i++) ;
	r->skipped += (unsigned long)i;
	memmove(r->buf, r->buf + i, (size_t)(r->n - i));
	r->n -= i;
}

/* A word of the frame, as the board orders its bytes */
static uint16_t word(const sp_board *b, const uint8_t *at)
{
	return b->sticks_le ? (uint16_t)(at[0] | at[1] << 8) : (uint16_t)(at[0] << 8 | at[1]);
}

int sp_feed(sp_reader *r, const sp_board *b, sp_half half, const uint8_t *p, size_t n, sp_frame *out,
            int max)
{
	const int len = b->frame_len;
	int got = 0, k;
	size_t i;

	for (i = 0; i < n; i++) {
		if (r->n == 0 && p[i] != SP_HEAD) {
			r->skipped++;
			continue;
		}
		r->buf[r->n++] = p[i];
		if (r->n < len) continue;
		if (r->buf[len - 1] != SP_TAIL) {
			resync(r);
			continue;
		}
		r->frames++;
		if (got < max) {
			sp_mask m = 0;

			for (k = 0; k < b->mask_len; k++) m |= (sp_mask)r->buf[2 + k] << (8 * k);
			out[got].buttons = m;
			out[got].x = word(b, r->buf + b->stick_at[half]);
			out[got].y = word(b, r->buf + b->stick_at[half] + 2);
			got++;
		} else {
			r->lost++;
		}
		r->n = 0;
	}
	return got;
}

/* One frame carries every key of a half at once, so a chord pressed together
 * (MENU+L2, the lock) arrives in one frame. Said in the table's order, L2
 * came before MENU, and the launcher saw a lone L2 and then MENU. So, in one
 * frame: the other keys' releases, MENU going down, the other keys' presses,
 * MENU coming up. MENU is held under whatever goes down with it, and still
 * held under whatever comes up with it. */
int sp_key_changes(const sp_board *bd, sp_half half, sp_mask was, sp_mask now, int *codes, int *values, int max)
{
	sp_mask changed = was ^ now;
	int pass, i, n = 0;

	for (pass = 0; pass < 4; pass++)
		for (i = 0; i < bd->n_buttons && n < max; i++) {
			const sp_button *b = &bd->buttons[i];
			int down = (now & b->bit) ? 1 : 0;
			bool menu = b->code == BTN_MODE;

			if (b->half != half || !(changed & b->bit)) continue;
			if (pass == 0 && (menu || down)) continue;    /* the others' releases */
			if (pass == 1 && (!menu || !down)) continue;  /* MENU down */
			if (pass == 2 && (menu || !down)) continue;   /* the others' presses */
			if (pass == 3 && (!menu || down)) continue;   /* MENU up */
			codes[n] = b->code;
			values[n] = down;
			n++;
		}
	return n;
}

void sp_axis_init(sp_axis *a)
{
	memset(a, 0, sizeof *a);
}

/* A reading while the centre is learned: true once it is */
static bool learn_centre(sp_axis *a, int raw)
{
	const int lo = raw < a->rest_lo ? raw : a->rest_lo, hi = raw > a->rest_hi ? raw : a->rest_hi;

	if (a->reads && hi - lo > SP_STILL_SPREAD) {
		/* Moved: the count starts again from this reading */
		a->moves++;
		a->reads = 0;
	}
	if (!a->reads) {
		a->sum = 0;
		a->rest_lo = a->rest_hi = raw;
	} else {
		a->rest_lo = lo;
		a->rest_hi = hi;
	}
	a->sum += raw;
	if (++a->reads < SP_CENTRE_READS) return false;
	a->centre = a->sum / a->reads;
	a->still = a->rest_hi - a->rest_lo;
	a->lo = a->centre - SP_FIRST_REACH(a->centre);
	a->hi = a->centre + SP_FIRST_REACH(a->centre);
	a->learned = true;
	return true;
}

int sp_axis_value(sp_axis *a, int raw)
{
	int r, g, v;
	long full;
	const long dead = (long)SP_AXIS_MAX * SP_DEAD_PCT / 100;

	if (!a->learned && !learn_centre(a, raw)) return 0;
	if (raw < a->lo) a->lo = raw;
	if (raw > a->hi) a->hi = raw;
	/* As reported: turned, the controller's axis running the other way,
	 * or as read (sp_board's x_ahead) */
	r = a->ahead ? raw - a->centre : a->centre - raw;
	if (a->measure) return r > SP_AXIS_MAX ? SP_AXIS_MAX : r < -SP_AXIS_MAX ? -SP_AXIS_MAX : r;
	if ((g = a->gain[r < 0 ? 0 : 1]) > 0) {
		full = (long)(r < 0 ? -r : r) * g / 100;
	} else {
		/* Learned as it goes: the furthest seen that way is the end */
		const int span = (r < 0) != a->ahead ? a->hi - a->centre : a->centre - a->lo;

		if (span < 1) return 0;
		full = (long)(r < 0 ? -r : r) * SP_AXIS_MAX / span;
	}
	/* The dead zone taken off the start, the rest stretched to the end */
	if (full <= dead) return 0;
	full = (full - dead) * SP_AXIS_MAX / (SP_AXIS_MAX - dead);
	v = full > SP_AXIS_MAX ? SP_AXIS_MAX : (int)full;
	return r < 0 ? -v : v;
}

int sp_axis_gain(const sp_axis *a, int way)
{
	int span;

	if (!a->learned) return 0;
	if (a->gain[way ? 1 : 0] > 0) return a->gain[way ? 1 : 0];
	span = (way != 0) != a->ahead ? a->centre - a->lo : a->hi - a->centre;
	if (span < 1) return 0;
	return -(int)(((long)SP_AXIS_MAX * 100 + span / 2) / span);
}

bool sp_command(sp_axis *const axes[SP_AXES], const char *cmd, char *reply, size_t cap)
{
	size_t k = 0;
	int i;
	bool known = true;

	if (!strncmp(cmd, "gains ", 6)) {
		long g[SP_WAYS];
		const char *p = cmd + 6;

		for (i = 0; i < SP_WAYS; i++) {
			char *end;

			g[i] = strtol(p, &end, 10);
			if (end == p) break;
			p = end;
		}
		while (*p == ' ' || *p == '\n') p++;
		if (i < SP_WAYS || *p) {
			known = false;
		} else {
			for (i = 0; i < SP_WAYS; i++) {
				int *way = &axes[i / 2]->gain[i % 2];

				if (g[i] >= 1 && g[i] <= SP_GAIN_MAX) *way = (int)g[i];
				else if (g[i] < 0) *way = 0;
			}
			for (i = 0; i < SP_AXES; i++) axes[i]->measure = false;
		}
	} else if (!strcmp(cmd, "measure") || !strcmp(cmd, "measure\n")) {
		for (i = 0; i < SP_AXES; i++) axes[i]->measure = true;
	} else if (strcmp(cmd, "state") && strcmp(cmd, "state\n")) {
		known = false;
	}
	if (!known) {
		snprintf(reply, cap, "?");
		return false;
	}
	k = (size_t)snprintf(reply, cap, "gains");
	for (i = 0; i < SP_WAYS && k < cap; i++)
		k += (size_t)snprintf(reply + k, cap - k, " %d", sp_axis_gain(axes[i / 2], i % 2));
	if (axes[0]->measure && k < cap) snprintf(reply + k, cap - k, " measure");
	return true;
}

bool sp_silent(unsigned long last_frame_ms, unsigned long now_ms, unsigned long quiet_ms)
{
	return now_ms >= last_frame_ms && now_ms - last_frame_ms >= quiet_ms;
}
