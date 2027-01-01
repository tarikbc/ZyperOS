/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_BTCONTROL_H
#define ZYPEROS_BTCONTROL_H

#include "boost.h"
#include "btvol.h"
#include <stdio.h>

/* One control per active link. The display is a projection of value.
 * Only an actual press on the handheld quantizes it to the local ladder. */
typedef struct {
	char key[40];
	int value, kept, rejected, last_report;
	long stamp;
	unsigned looked;
	bool reported;
} bt_control;

/* A headset, regardless of which adapter connected it. A software mixer
 * level has a different meaning and must never set the headset's gain. */
static inline void bt_control_key(bt_control *c, const char *sink, btvol_mode mode)
{
	*c = (bt_control){ .value = -1, .kept = -1, .rejected = -1, .last_report = -1 };
	if (strncmp(sink, "bt_", 3) || strlen(sink) != 20) return;
	char address[13];
	for (int i = 0, j = 0; i < 17; i++) {
		char ch = sink[3 + i];
		if (i % 3 == 2) {
			if (ch != '_') return;
			continue;
		}
		if (ch >= 'a' && ch <= 'f') ch -= 'a' - 'A';
		if (!(ch >= '0' && ch <= '9') && !(ch >= 'A' && ch <= 'F')) return;
		address[j++] = ch;
	}
	address[12] = 0;
	snprintf(c->key, sizeof c->key, "btvolume.%s%s", mode == BTV_SOFTWARE ? "soft." : "", address);
}

static inline int bt_display(int value, int top)
{
	return btvol_rung(value, top, BOOST_BT_STEPS, BOOST_BT_STEPS);
}

static inline int bt_restore(bt_control *c, int saved, int level, int top)
{
	if (saved >= 0 && saved <= BTV_NORMAL) c->kept = saved;
	c->value = c->kept >= 0 ? c->kept : btvol_position(level, top, 0, BOOST_BT_STEPS);
	return bt_display(c->value, top);
}

/* Consume the old snapshot on entry. On subsequent polls a local key
 * takes precedence over a report already waiting. No time window discards
 * a new value just because it arrived close to a button press. */
static inline int bt_report(bt_control *c, const char *sink, const char *path, unsigned now, bool discard)
{
	if (!discard && now - c->looked < 100) return -1;
	c->looked = now;
	FILE *f = fopen(path, "r");
	if (!f) return -1;
	char who[64];
	int value;
	long stamp;
	int fields = fscanf(f, "%63s %d %ld", who, &value, &stamp);
	fclose(f);
	if (fields != 3 || value < 0 || value > BTV_MAX || strcmp(who, sink)) return -1;
	/* Several positions of a headset's ramp can arrive in the same ms. */
	if (stamp == c->stamp && value == c->last_report) return -1;
	c->stamp = stamp;
	c->last_report = value;
	return discard ? -1 : value;
}

/* Return true only if an out-of-range report needs a corrective write.
 * A remote control can lower the override but cannot unlock another step. */
static inline bool bt_adjust(bt_control *c, int level, int top, int red, int report)
{
	if (level != top || red < 0 || red > BOOST_BT_STEPS) red = 0;
	if (bt_display(c->value, top) != level + red) {
		c->value = btvol_position(level, top, red, BOOST_BT_STEPS);
		c->reported = false;
		c->rejected = -1;
	} else if (report >= 0 && report <= BTV_MAX) {
		if (report > btvol_position(top, top, red, BOOST_BT_STEPS)) {
			bool correct = report != c->rejected;
			c->reported = false;
			c->rejected = report;
			return correct;
		}
		c->reported = true;
		c->value = report;
		c->rejected = -1;
	}
	return false;
}

#endif
