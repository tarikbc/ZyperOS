#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Run the actual Quick Settings Wi-Fi handlers with controllable radio owners."""
import os
import shlex
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
radio = (root / 'src/quick_radio.c').read_text()
has = radio[radio.index('static bool wifi_has('):radio.index('static struct {', radio.index('static bool wifi_has('))]
info = radio[radio.index('static bool wifi_info_has('):radio.index('static void wifi_info_state(')]
start = '/* Capture all affected owners' if '/* Capture all affected owners' in radio else 'static cq_id wifi_used('
handlers = radio[radio.index(start):radio.index('const quick_tile quick_tile_wifi')]
test = r"""
#include <assert.h>
#include "device/profile.h"
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
typedef int app, quick_where, quick_result, wifi_turn_state, hotspot_state, p2_link, cq_id, str_id;
enum { QUICK_AT_HOME, QUICK_OVER_GAME, QUICK_OVER_PORT, QUICK_DONE, QUICK_DENIED, QUICK_ASK, QUICK_PAGE,
       WIFI_TURN_ON, WIFI_TURN_OFF, WIFI_TURN_UP, WIFI_TURN_DOWN, WIFI_TURN_FAILED, SSHLINK_NET,
       P2_HOTSPOT, P2_NETWORK, P2_CABLE, LINK_WIFI, LINK_CABLE, LINK_ROLE_SERVER, LINK_ROLE_CLIENT,
       HOTSPOT_UP, HOTSPOT_STARTING, HOTSPOT_FAILED, DEV_ROW_USB, S_PANEL_JOIN,
       CQ_WIFI_OFF_PLAYER, CQ_HOT_OFF_PLAYER, CQ_WIFI_OFF_LINK, CQ_HOT_OFF_LINK, CQ_WIFI_OFF_XFER,
       CQ_HOT_OFF_XFER, CQ_WIFI_OFF_SHARE, CQ_HOT_OFF_SHARE, CQ_WIFI_OFF_SSH, CQ_WIFI_STOP_USERS, S_PLAYER2_ROW, S_LINK_ROW, S_QUICKRADIO_TRANSFER, S_QUICKRADIO_SSH, S_SCREENSHARE_ROW, CQ_COUNT };
enum { HOT_FILES=1, HOT_PLAYER=2, HOT_WATCH=4 };
typedef struct { int id; char text[768]; } quick_question;
static struct { bool on, cable, phone; int way; } g_xs;
static struct { int at, failed, mine; } g_wifi;
static int ap, holds, player, medium, role, radio_turn = WIFI_TURN_ON, stops, watch, page, busy, transfer;
static bool radio = true, switches = true, scanning, sharing, wifi_scan_active;
#define wifi_scanning() wifi_scan_active
static unsigned session = 1, adapter = 1, ssh, pref_writes;
#define wifi_adapter_id() adapter
#define p2_radio_session() session
#define link_radio_session() session
#define xs_radio_session() session
#define screenshare_radio_session() session
#define sshlink_radio_session() session
#define screenshare_uses_hotspot() (watch && !!(holds & HOT_WATCH))
#define p2_starting() false
#define p2_joining() false
#define p2_guests() 0
#define link_state_now() LINK_LINKED
#define LINK_LINKED 42
#define radio_here() radio
#define plat_has_wifi() radio
#define ssh_first() false
#define dev_usb_keeps_wifi_off() false
static bool mock_switches(void) { return switches; }
#define plat_tile_switches_wifi() mock_switches()
static const device_profile *profile;
static bool bt_available;
#define plat_usb_port() (&profile->usb_port)
#define bt_has(a, where) bt_available
#define p2_link_on() player
#define p2_stop() (stops |= 1)
#define link_private_network() (medium == LINK_WIFI && role)
#define link_medium_now() medium
#define link_role_now() role
#define link_holds_radio() (scanning || link_private_network())
#define link_stop() (stops |= 2)
#define wifi_scan_cancel() ((void)0)
#define wifi_turn_now(x) radio_turn
#define wifi_turn(x) (stops |= (x) ? 32 : 16)
#define wifi_pref_save(x) ((void)(x), pref_writes++)
#define hotspot_now() ap
#define hotspot_held(x) (holds & (x))
#define hotspot_in_use() (holds != 0)
#define screenshare_on() watch
#define screenshare_uses_network() (watch && !(holds & HOT_WATCH))
#define screenshare_wifi_watched() watch
#define screenshare_stop_wifi() (stops |= 4)
#define share_holds_radio() sharing
#define sshlink_running() (ssh ? SSHLINK_NET : 0)
#define sshlink_sessions() ssh
#define sshlink_stop() (stops |= 64)
#define webway_hot(x) (*(x) != 0)
#define xs_moving() busy
#define xs_make_way(x) ((void)(x), transfer++, true)
#define dev_screen_at(a,x) ((void)(a), page++)
#define wifi_screen(a) ((void)(a), page++)
#define T(x) ((x) == S_PANEL_JOIN ? "%s %s" : "share")
static const struct {int text2;} share = { CQ_HOT_OFF_SHARE };
#define cq_of(id) (&share)
#define cq_text(id,out,n,...) snprintf(out,n,"question-%d",id)
""" + has + info + handlers + r"""
static quick_question ask(void)
{
	quick_question q = {0};
	quick_result result = wifi_press(NULL, QUICK_OVER_GAME);
	if (result != QUICK_ASK) fprintf(stderr,"ask: owners=%u ap=%d role=%d player=%d holds=%d busy=%d\n",wifi_used(),ap,role,player,holds,busy);
	assert(result == QUICK_ASK);
	wifi_ask(NULL, QUICK_OVER_GAME, &q);
	assert(q.text[0] && !stops && !transfer);
	return q;
}
static void profiles(void)
{
	const device_profile *const devices[] = {
		&device_profile_r36s, &device_profile_brick, &device_profile_g350, &device_profile_pixel2
	};
	int errors = 0;
	for (size_t d = 0; d < sizeof devices / sizeof devices[0]; d++) {
		profile = devices[d];
		switches = profile->tile_switches.wifi;
		assert(switches == (profile != &device_profile_brick));
		bt_available = false;
		assert(wifi_info_has(NULL, QUICK_AT_HOME) == (profile != &device_profile_brick));
		assert(!wifi_info_has(NULL, QUICK_OVER_GAME));
		assert(!wifi_info_has(NULL, QUICK_OVER_PORT));
		bt_available = true;
		assert(!wifi_info_has(NULL, QUICK_AT_HOME));
		for (int owner = 0; owner < 5; owner++) for (int game = 0; game < 2; game++) {
			quick_question q = { 0 };
			quick_where where = game ? QUICK_OVER_GAME : QUICK_AT_HOME;
			player = owner == 0 ? P2_NETWORK : 0;
			medium = owner == 1 ? LINK_WIFI : 0;
			role = owner == 1 ? LINK_ROLE_CLIENT : 0;
			ssh = owner == 2;
			watch = owner == 3;
			g_xs.on = owner == 4;
			page = stops = transfer = pref_writes = 0;
			int result = wifi_press(NULL, where);
			if (!switches && !game) {
				if (result != QUICK_PAGE || page != 1 || stops || transfer || pref_writes) {
					fprintf(stderr, "FAIL %s Home owner %d bypassed Details\n", devices[d]->id, owner);
					errors++;
				}
				continue;
			}
			assert(result == QUICK_ASK && !page);
			wifi_ask(NULL, where, &q);
			assert(q.text[0] && !stops && !transfer && !pref_writes);
			assert(wifi_confirmed(NULL, where) == QUICK_DONE);
			const int stop[] = {1,2,64,4,0};
			if (stops != (stop[owner] | (switches ? 16 : 0)) || transfer != (owner==4) ||
			    pref_writes != (unsigned)switches || (q.id == CQ_WIFI_STOP_USERS) == switches) {
				fprintf(stderr,"FAIL %s game=%d owner=%d stop=%d preference writes=%u\n",devices[d]->id,game,owner,stops,pref_writes);
				errors++;
			}
		}
		g_xs.on = false;
		for (int game=0;game<2;game++) {
			quick_question q = { 0 };
			quick_where where = game ? QUICK_OVER_GAME : QUICK_AT_HOME;
			page = stops = transfer = pref_writes = 0;
			ap = HOTSPOT_UP; holds = HOT_PLAYER; player = P2_HOTSPOT;
			assert(wifi_press(NULL,where) == QUICK_ASK);
			wifi_ask(NULL,where,&q);
			assert(q.id == CQ_HOT_OFF_PLAYER && !page && !stops);
			assert(wifi_confirmed(NULL,where) == QUICK_DONE && stops == 1 && !pref_writes);
		}
		ap = holds = player = page = stops = transfer = 0;
	}
	assert(!errors);
	puts("radio profiles: R36S, Brick, G350, Pixel 2, five joined owners and hotspot, Home and paused: ok");
}
int main(void)
{
	profiles();
	assert(wifi_has(NULL, QUICK_OVER_GAME));
	wifi_scan_active = true;
	assert(wifi_press(NULL, QUICK_OVER_GAME) == QUICK_DENIED && !stops);
	wifi_scan_active = false;
	assert(!wifi_has(NULL, QUICK_OVER_PORT));
	switches = false;
	assert(wifi_press(NULL, QUICK_OVER_GAME) == QUICK_DENIED && !page);
	switches = true;
	holds = HOT_PLAYER | HOT_WATCH;
	ap = HOTSPOT_UP;
	player = P2_HOTSPOT;
	watch = 1;
	quick_question q = ask();
	assert(q.id == CQ_HOT_OFF_PLAYER && strstr(q.text, "share"));
	session++;
	assert(wifi_confirmed(NULL, QUICK_OVER_GAME) == QUICK_ASK && !stops);
	ask();
	adapter++;
	assert(wifi_confirmed(NULL, QUICK_OVER_GAME) == QUICK_DENIED && !stops);
	ask();
	sharing = true;
	assert(wifi_confirmed(NULL, QUICK_OVER_GAME) == QUICK_DENIED && !stops);
	sharing = false;
	/* Cancel calls no confirmed handler. A fresh press must ask again. */
	ask();
	watch = 0;
	holds = HOT_PLAYER;
	assert(wifi_confirmed(NULL, QUICK_OVER_GAME) == QUICK_ASK && !stops);
	ask();
	radio = false;
	assert(wifi_confirmed(NULL, QUICK_OVER_GAME) == QUICK_DENIED && !stops);
	radio = true;
	watch = 1;
	holds |= HOT_WATCH;
	ask();
	assert(wifi_confirmed(NULL, QUICK_OVER_GAME) == QUICK_DONE && stops == 5);
	stops = player = 0;
	g_xs.on = g_xs.way = 1;
	holds = HOT_FILES | HOT_WATCH;
	q = ask();
	assert(q.id == CQ_HOT_OFF_XFER && strstr(q.text, "share"));
	busy = 1;
	assert(wifi_confirmed(NULL, QUICK_OVER_GAME) == QUICK_DENIED && !stops && !transfer);
	busy = 0;
	ask();
	assert(wifi_confirmed(NULL, QUICK_OVER_GAME) == QUICK_DONE && stops == 4 && transfer == 1);
	transfer = g_xs.on = g_xs.way = holds = watch = stops = 0;
	medium = LINK_WIFI;
	role = LINK_ROLE_SERVER;
	assert(ask().id == CQ_HOT_OFF_LINK);
	assert(wifi_confirmed(NULL, QUICK_OVER_GAME) == QUICK_DONE && stops == 2);
	stops = ap = 0;
	role = LINK_ROLE_CLIENT;
	assert(ask().id == CQ_WIFI_OFF_LINK);
	assert(wifi_confirmed(NULL, QUICK_OVER_GAME) == QUICK_DONE && stops == 18);
	stops = role = 0;
	scanning = true;
	assert(wifi_press(NULL, QUICK_OVER_GAME) == QUICK_DENIED && !stops);
	scanning = false;
	player = P2_NETWORK;
	assert(ask().id == CQ_WIFI_OFF_PLAYER);
	session++;
	assert(wifi_confirmed(NULL, QUICK_OVER_GAME) == QUICK_ASK && !stops);
	ask();
	radio_turn = WIFI_TURN_DOWN;
	assert(wifi_confirmed(NULL, QUICK_OVER_GAME) == QUICK_DENIED && !stops);
	radio_turn = WIFI_TURN_ON;
	medium = LINK_CABLE;
	player = P2_CABLE;
	g_xs.on = g_xs.cable = true;
	assert(wifi_press(NULL, QUICK_OVER_GAME) == QUICK_DONE && stops == 16 && !transfer);
	stops = 0;
	ssh = 1;
	assert(ask().id == CQ_WIFI_OFF_SSH);
	session++;
	assert(wifi_confirmed(NULL, QUICK_OVER_GAME) == QUICK_ASK && !stops);
	ssh = 0;
	assert(wifi_confirmed(NULL, QUICK_OVER_GAME) == QUICK_DENIED && !stops);
	return 0;
}
"""
with tempfile.TemporaryDirectory(prefix='radio-owners-') as tmp:
    src, out = Path(tmp) / 'owners.c', Path(tmp) / 'owners'
    src.write_text(test)
    subprocess.run([*shlex.split(os.environ.get('CC', 'cc')),  '-std=gnu11', '-I'+str(root/'src'), str(src),
                    *(str(p) for pattern in ('*_profile.c', '*_coreopts.c', '*_model.c')
                      for p in sorted((root/'src/device').glob(pattern))), '-lm', '-o', str(out)], check=True)
    raise SystemExit(subprocess.run([str(out)]).returncode)
