/* SPDX-License-Identifier: GPL-3.0-only */
/* See bt_run.h. */
#include "bt_run.h"

#include "aout_route.h"
#include "bt_menu.h"
#include "btcontrol.h"
#include "btlook.h"
#include "db.h"
#include "i18n.h"
#include "mp4c.h"
#include "panel.h"
#include "platform.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

static long     g_handled;               /* the last job whose end was looked at */
static char     g_chosen[BT_MAC_MAX];    /* connected here, the others not let go yet */
static unsigned g_until;

/* The setting, which launch.sh reads at boot and starts the stack or not */
static void pref_save(bool on)
{
	db_set_int(db_dev(), "bluetooth", on ? 1 : 0);
	db_write_boot_env();
}

void bt_turn(bool on)
{
	const bt_turn_state now = bt_turn_now(NULL);

	if (btjob_look().running || now == BT_TURN_UP || now == BT_TURN_DOWN) return;
	/* Built in, first; a USB adapter's once it has switched (bt_follow) */
	if (bt_pref_now(bt_usb_enabled(), false, false)) pref_save(on);
	btjob_start(on ? BTJOB_ON : BTJOB_OFF, NULL, P_ROOT, P_USERDATA);
}

static void headset_name(const char *mac, char name[32])
{
	snprintf(name, 32, "bt_%s", mac);
	for (int i = 3; name[i]; i++) if (name[i] == ':') name[i] = '_';
}

/* launch.sh has published `mac` and MP4's sound, if it plays, is on it */
static bool routed_to(const char *mac)
{
	char want[32];
	headset_name(mac, want);
	return !strcasecmp(aout_bt_sink(), want) &&
	       (!mp4c_heard() || !strcasecmp(mp4c_sink_now(), want));
}

/* Connecting a headset here is choosing it, so any other goes back to paired:
 * "connected" on the Bluetooth screen then means "where the sound is", and
 * switching back is one press rather than a disconnect and a connect. Only
 * from here: a headset that connects by itself does not bump another, or two
 * that both do could knock each other off forever.
 *
 * The others go once the sound has reached the new one, or five seconds on.
 * Letting them go first sent every switch through the speaker: the old headset
 * went, MP4's write failed, it fell back, and only then was it moved (seen
 * 2026-09-26). */
void bt_follow(void)
{
	static bool first = true;
	static long kept;
	const btjob j = btjob_look();

	btlook_tend();
	/* One that ended before this launcher is an old choice: the headsets may
	 * have come and gone since */
	if (first && !j.running) g_handled = j.id;
	first = false;
	if (j.running) return;
	/* By the launcher that asked or by the next one: a port can start while
	 * the adapter switches */
	if (j.id != kept && (j.kind == BTJOB_ON || j.kind == BTJOB_OFF) &&
	    bt_pref_now(bt_usb_enabled(), true, j.err == BT_OK) &&
	    db_get_int(db_dev(), "bluetooth", 0) != (j.kind == BTJOB_ON)) pref_save(j.kind == BTJOB_ON);
	kept = j.id;
	if (j.id != g_handled) {
		g_handled = j.id;
		btlook_again(j.kind == BTJOB_ON || j.kind == BTJOB_OFF);
		if (j.kind == BTJOB_FORGET && j.err == BT_OK) {
			char sink[32];
			headset_name(j.mac, sink);
			const btvol_mode modes[] = { BTV_NATIVE, BTV_SOFTWARE };
			for (int i = 0; i < 2; i++) {
				bt_control c;
				bt_control_key(&c, sink, modes[i]);
				if (c.key[0] && !db_del(db_dev(), c.key))
					fprintf(stderr, "bt: cannot forget headset volume\n");
			}
		}
		g_chosen[0] = '\0';
		/* A USB adapter's sound goes to the one that plays (BlueALSA), and
		 * a second link can be a pad, not another headset: none let go */
		if ((j.kind == BTJOB_PAIR || j.kind == BTJOB_CONNECT) && j.err == BT_OK && !bt_usb_enabled()) {
			snprintf(g_chosen, sizeof g_chosen, "%s", j.mac);
			g_until = plat_now_ms() + 5000;
		}
	}
	if (g_chosen[0] && (routed_to(g_chosen) || (int)(plat_now_ms() - g_until) >= 0)) {
		btjob_start(BTJOB_OTHERS, g_chosen, P_ROOT, P_USERDATA);
		g_chosen[0] = '\0';
	}
}

const char *bt_doing(void)
{
	btjob j;

	bt_follow();
	j = btjob_look();
	if (g_chosen[0]) return T(S_BT_CONNECTING);
	if (!j.running) {
		/* The start at boot, which is no job of ours */
		switch (bt_turn_now(NULL)) {
		case BT_TURN_UP:     return T(S_BT_TURNING_ON);
		case BT_TURN_DOWN:   return T(S_BT_TURNING_OFF);
		case BT_TURN_OFF:
		case BT_TURN_ON:
		case BT_TURN_FAILED: break;
		}
		return NULL;
	}
	switch (j.kind) {
	case BTJOB_ON:         return T(S_BT_TURNING_ON);
	case BTJOB_OFF:        return T(S_BT_TURNING_OFF);
	case BTJOB_PAIR:       return j.connecting ? T(S_BT_CONNECTING) : T(S_BT_PAIRING);
	case BTJOB_DISCONNECT: return T(S_BT_DISCONNECTING);
	case BTJOB_FORGET:     return T(S_BT_FORGETTING);
	case BTJOB_CONNECT:
	case BTJOB_OTHERS:
	case BTJOB_NONE:       break;
	}
	return T(S_BT_CONNECTING);
}

long bt_seen_now(void)
{
	const btjob j = btjob_look();

	/* Still to be told: the one that goes on, and a failure nobody saw */
	return j.running || g_chosen[0] || (j.err != BT_OK && !j.told) ? 0 : j.id;
}

const char *bt_ended(long *seen)
{
	btjob j;

	if (bt_doing()) return NULL;
	j = btjob_look();
	if (!j.id || j.id == *seen) return NULL;
	*seen = j.id;
	btjob_told();
	switch (j.kind) {
	case BTJOB_ON:         if (j.err == BT_OK) return T(S_BT_ON); break;
	case BTJOB_OFF:        if (j.err == BT_OK) return T(S_BT_OFF); break;
	case BTJOB_DISCONNECT: if (j.err == BT_OK) return T(S_BT_DISCONNECTED); break;
	case BTJOB_FORGET:     if (j.err == BT_OK) return T(S_BT_FORGOTTEN); break;
	/* The connect before it went well, and the headset is still there */
	case BTJOB_OTHERS:     if (j.err != BT_OK) break;
	                       return j.count ? T(S_BT_CONNECTED_OTHER_PAIRED) : T(S_BT_CONNECTED);
	case BTJOB_PAIR:
	case BTJOB_CONNECT:    if (j.err == BT_OK) return T(S_BT_CONNECTED); break;
	case BTJOB_NONE:       break;
	}
	return btjob_why(&j);
}
