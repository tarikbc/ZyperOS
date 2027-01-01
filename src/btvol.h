/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_BTVOL_H
#define ZYPEROS_BTVOL_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

typedef enum { BTV_KEEP, BTV_SOFTWARE, BTV_NATIVE } btvol_mode;

/* AVRCP 1.6.3 section 6.13: a control position, not a sound pressure
 * level. Round the normal ceiling down so no ordinary step exceeds half.
 * Only unlocked red steps at the top can use the rest of the range. */
enum { BTV_MAX = 127, BTV_NORMAL = BTV_MAX / 2 };

static inline int btvol_position(int level, int top, int red, int steps)
{
	if (level < 0 || top <= 0) return -1;
	if (level < top) return (level * BTV_NORMAL + top / 2) / top;
	if (level != top || red <= 0 || steps <= 0 || red > steps) return BTV_NORMAL;
	return BTV_NORMAL + (red * (BTV_MAX - BTV_NORMAL) + steps / 2) / steps;
}

/* The displayed rung includes only the red steps already unlocked. */
static inline int btvol_rung(int value, int top, int red, int steps)
{
	if (value <= 0) return 0;
	if (value <= BTV_NORMAL) {
		int level = (value * top + BTV_NORMAL / 2) / BTV_NORMAL;
		return level ? level : 1;  /* only silence displays as mute */
	}
	if (red <= 0 || red > steps) return top;
	const int span = BTV_MAX - BTV_NORMAL;
	/* The smallest unlocked step that contains this exact position. */
	int n = ((value - BTV_NORMAL) * steps + span - 1 - steps / 2) / span;
	return top + (n < red ? n : red);
}

/* Both controls belong to one BlueALSA Volume property. One owner writes
 * them together. A negative level leaves the current gain alone. */
typedef struct {
	int        level;
	btvol_mode mode;
	/* Keep the control word and the mix_request ABI the same size. */
	uint16_t   mute;
	uint16_t   reported;   /* already applied by the headset */
} btvol_target;

/* The optional third line of usb-bt's sink record. Older USB images
 * supply only a PCM name and a sequence, so use BlueALSA's own gain. */
static inline btvol_mode btvol_route(bool usb, const char *capability)
{
	if (!usb) return BTV_KEEP;
	return capability && !strcmp(capability, "native\n") ? BTV_NATIVE : BTV_SOFTWARE;
}

/* Set the selected A2DP stream's master level, 0..127. USB BlueALSA
 * exposes a per-stream selector. Leave older UART stacks and ports on
 * the mode already configured for their device. The sink is the PCM name
 * launch.sh publishes, bt_AA_BB_CC_DD_EE_FF
 * (bt_pcm_name in bt-alsa.sh), from which the address is read back. False
 * when there is no such control: not connected, or not a headset name.
 *
 * One mixer open per call, so it is for changes, not for every frame. */
bool btvol_apply(const char *sink, btvol_target target);
bool btvol_set(const char *sink, int level, bool mute);

#endif
