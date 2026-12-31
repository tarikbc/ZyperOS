/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/locallevel.h, the codec's reference gain.
 * Regenerate with make diatom-copies. */
#ifndef ZYPEROS_LOCALLEVEL_H
#define ZYPEROS_LOCALLEVEL_H

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* device.sh opts the whole session in. The hardware's ordinary volume
 * window is unchanged. Red restores the signal up to unity in equal dB
 * steps. A step count must never reach the legacy dB compressor. */
enum { LOCAL_STEPS = 20 };
#define LOCAL_HEADROOM 0.79432823f

static inline bool local_levels(void)
{
	const char *s = getenv("ZYPEROS_LOCAL_LEVELS");
	return s && !strcmp(s, "1");
}

static inline bool local_codec(const char *name)
{
	return (!name[0] || !strcmp(name, "default")) && local_levels();
}

static inline int local_step(int step)
{
	return step >= 0 && step <= LOCAL_STEPS ? step : 0;
}

/* Keep a red position distinct from a dB value while a producer and the
 * output worker change routes. A stale position cannot boost a USB DAC. */
enum { LOCAL_TAG = 32 };
static inline int local_value(int step) { return local_step(step) ? LOCAL_TAG + step : 0; }
static inline int local_red(int value) { return value > LOCAL_TAG ? local_step(value - LOCAL_TAG) : 0; }
static inline int legacy_db(int value) { return value >= 0 && value < LOCAL_TAG ? value : 0; }

static inline float local_gain(int step)
{
	return powf(0.4f, 1.f - (float)local_step(step) / LOCAL_STEPS);
}

/* The slider stays independent of the game and player. Its halfway
 * point is 0.4 (exponent log2(2.5)), with Off and 100% at 0 and 1. */
static inline int local_menu_gain(float slider, int step, int fade, int length)
{
	float a = powf(slider, 1.321928095f) * (local_gain(step) / 0.4f);
	if (a > 1.f) a = 1.f;
	if (length > 0 && fade < length) a *= (float)fade / length;
	return (int)lrintf(a * LOCAL_HEADROOM * 65536.f);
}

/* The direct writers own their ramps. Start a new route at its actual
 * setting and interpolate a change over 20 ms, even across short writes. */
typedef struct { float now, target, delta; int left; } local_ramp;

static inline void local_target(local_ramp *r, float gain, int rate)
{
	if (r->target == gain) return;
	if (!r->target) r->now = gain;
	r->target = gain;
	r->left = r->now == gain ? 0 : rate / 50;
	if (r->left) r->delta = (gain - r->now) / r->left;
	else r->now = gain;
}

static inline float local_next(local_ramp *r)
{
	if (r->left) {
		r->left--;
		r->now = r->left ? r->now + r->delta : r->target;
	}
	return r->now;
}

static inline void local_scale(local_ramp *r, float gain, const int16_t *in,
                               int16_t *out, int frames)
{
	local_target(r, gain, 48000);
	for (int i = 0; i < frames; i++) {
		float a = local_next(r);
		out[2*i] = (int16_t)(in[2*i] * a);
		out[2*i+1] = (int16_t)(in[2*i+1] * a);
	}
}
#endif
