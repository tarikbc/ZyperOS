#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""No sign on the screen, no share: every way out of the launcher ends it.

The launcher is what shows on the handheld that its screen is shared, so a
share ends wherever the launcher leaves the screen or the screen goes dark,
all of them by screenshare_leave (src/shareview_screen.h). The places are
found here by what each has to do to be one:

  - a restart or a power-off asked of launch.sh
  - the panel's light turned off (plat_backlight(false, "why"))
  - a port named to launch.sh
  - a program that has the display while the launcher waits (plat_run)
  - the card handed to a computer (usbdrive)
  - a lid that shuts, where src/lidrun.c is there
  - a capture that hangs and is given up, where a recording ends as well

Each is in WAYS, with the function it is in and the way it says, or in
ELSEWHERE, with why no share can be on there. One that is in neither fails, as
does one in WAYS that does not call screenshare_leave where it should, a file
that starts programs and is not in FORKS, and a share ended past
screenshare_leave.

And a game's sign, which the launcher does not draw: Diatom's pill, up while
somebody watches (src/sharesign.h), and the launcher's own over its screens
(src/recsign.c). A pill that the display refuses ends the share in both places,
and each says of its pill that it is a share's, which is what the capture lets
pictures out by (src/zycap/sign.h). It fails when one of them no longer asks or draws, and when a
handheld that has the senders has no capture, or a Diatom port with no layer
beside the frame for the pill: a port that only takes the word
(diatom_port_rec_share) shows nothing.

And a recording that makes way for a share, with A pressed again, is stopped
as a hold stops it and kept: no step to its end throws it away (KEEPS).

And Immich's backup, which waits while somebody watches: asked after at each
pass of the launcher's screens and of a game, once the share was looked at
(BACKUP), or it would not wait, or not go on when the last one leaves.

Usage: screenshare-ways-check.py [ROOT]
       screenshare-ways-check.py --prove     each form it must catch, planted
                                              in a copy of the source: each red
"""
import os
import re
import sys

# What makes a place a way out: a name for it, and its line
MARKS = {
    "a restart": r"\bplat_request_reboot\(",
    "a power-off": r"\bplat_request_poweroff\(",
    "a port": r"\brename\(.*plat_flag\(PORT_REQUEST\)",
    "a program that has the display": r"\bplat_run\s*\(",
    "the card to a computer": r"\bfopen\(USB_DRIVE_ASK, \"w\"\)",
    "a capture given up": r"\bif \(sysrec_heard\(\)\)",
    # Every call that does not say `true` outright: a light turned off by a
    # variable, or with a word that is no plain text, is a way out too, and
    # has no word to be listed under until somebody looks at it ("?")
    "dark": r"\bplat_backlight\(\s*(?!true\s*,)[^,()]*,\s*(?:\"([^\"]*)\"\s*\))?",
}
# (file, function, mark, the light's word): the way it says, and where the call
# is: "before" the line in its function, "just before" it, or "after" it (a panel that goes dark first, a place
# that can still say no)
WAYS = {
    ("shelf_draw.c", "power_off_with", "a power-off", ""): ("OFF", "before"),
    ("shelf_draw.c", "power_off_with", "dark", "power off"): ("OFF", "before"),
    ("main.c", "pick_folder_main", "a power-off", ""): ("OFF", "before"),
    ("update_screen.c", "update_screen_body", "a restart", ""): ("RESTART", "just before"),
    ("update_screen.c", "update_screen_body", "dark", "update restart"): ("RESTART", "just before"),
    ("xfer_screen.c", "xs_tick", "a restart", ""): ("RESTART", "just before"),
    ("xfer_screen.c", "xs_tick", "dark", "file transfer restart"): ("RESTART", "just before"),
    ("putdown_home.c", "putdown_home", "dark", "home dark"): ("DARK", "after"),
    ("menukeys_screen.c", "lock_run", "dark", "lock dark"): ("DARK", "after"),
    ("xfer_screen.c", "xfer_screen_way", "dark", "file transfer dark"): ("DARK", "after"),
    ("lidrun.c", "lid_shut", "dark", "lid shut"): ("LID", "after"),
    ("usbdrive_screen.c", "usb_drive", "the card to a computer", ""): ("DRIVE", "after"),
    ("launch_screen.c", "launch_port_core", "a port", ""): ("PORT", "after"),
    ("capjoin.c", "look", "a capture given up", ""): ("NO_ANSWER", "after"),
}
ELSEWHERE = {
    ("powerscreens.c", "charge_instead", "a power-off", ""): "power_off alone calls it, and ends the share first",
    ("powerscreens.c", "charge_instead", "a restart", ""): "the same: power_off ended the share before the charging screen",
    ("powerscreens.c", "charge_instead", "dark", "restart after a test"): "the same",
    ("powerscreens.c", "charging_run", "dark", "charging screen dark"): "the handheld is off: power_off ended it, or none was started yet",
    ("powerscreens.c", "chg_send_off", "dark", "charging power off"): "the handheld is off already, as above",
    ("lidrun.c", "lid_run", "dark", "lid shut"): "dark again after POWER's light: lid_shut ended it as the lid shut",
}
# Files that become or start a program: each forks first, and the launcher stays
FORKS = {"bt.c", "crashcode.c", "hotspot.c", "logpack.c", "net.c", "platform.c", "spawn.c", "spawnread.c", "sshlink.c",
         "device/rg35xxsp.c", "device/usbhost.c", "mp4d/mp4d.c",
         "phoneclient.c"}             # the DHCP client of a phone on the cable, with no screen
PROGRAM = re.compile(r"\b(exec[vl]p?e?|system|popen|posix_spawnp?)\s*\(")
# Files that start a program through spawn.c's helpers, and why none of those
# programs is a way out: the launcher stays on the screen beside each
STARTS = {
    "albummend.c": "the encoder that makes a cut recording whole, with no screen",
    "boardtest_screen.c": "a Board Test's helper, which asks through the launcher's own page and draws nothing",
    "bt.c": "bluetoothctl's connect to the last USB audio device, with no screen",
    "btjob.c": "bluetoothctl, asked and told, with no screen",
    "cliptrim.c": "the encoder that copies a part of a recording into a new file, with no screen",
    "crashcode.c": "a crash's code held beside the card's, once the crashed program is gone, with no screen",
    "device/brick.c": "the Wi-Fi radio's script",
    "device/pixel2.c": "the Wi-Fi radio's script",
    "launch_screen.c": "PortMaster's installer, which writes a status file for the launcher's own page",
    "main.c": "the updater and the crash's record, both with no screen",
    "mp4c.c": "MP4's player, which has sound and no screen",
    "platform.c": "plat_spawn_detached itself, for the others here",
    "zypernet/launcher/session.c": "ZyperNet's program, which has no screen: nothing else, checked below",
    "shelf_draw.c": "the quick loader's first use of its file (the R36S), with no screen",
    "shareview_screen.c": "the share's own senders",
    "sysrec.c": "the capture and a recording's encoder, both with no screen",
    "wifi.c": "the Wi-Fi's service",
    "wifinow.c": "the Wi-Fi's own programs, turned on and off beside the launcher, with no screen",
    "xfer_screen.c": "the updater, with the files from the cable",
}
# What draws the sign, by file and function: each has to be there
SIGN = [
    ("diatom/src/main.c", "rec_tick", "rec_share_pill();", "Diatom looks at a share at every turn"),
    ("diatom/src/main.c", "rec_share_pill", "sharesign_look(&s,", "and asks who watches"),
    ("diatom/src/main.c", "rec_share_pill", "rec_share_set(g_rec_pill ? 0 : n ? n : tv ? RECPILL_TV : motion < 0 ? RECPILL_EXIT : 0, motion);", "how many, or the TV, on its pill"),
    ("diatom/src/main.c", "rec_share_set", "diatom_port_rec_share(share, motion);", "which the port is told"),
    ("diatom/port/rec_host.h", "rec_paint", "l.share = g_rec_share;", "and paints"),
    ("src/recsign.c", "tick_share", "sharesign_look(&s, now, &tv);", "the launcher asks who watches"),
    ("src/recsign.c", "tick_share", "G.up = put(&l, sw, scale);", "and puts its pill up"),
    ("src/recsign.c", "recsign_tick", "if (tick_share(now)) return;", "with no recording"),
    ("src/sysrec_screen.c", "sysrec_poll", "\n\trecsign_tick(&g_now);", "whether a recording is offered or not"),
    ("src/sysrec_screen.c", "sysrec_poll_port", "\n\trecsign_tick(&g_now);", "and in the menu over a port"),
    ("src/main.c", "port_menu_poll", "\n\tsysrec_poll_port();", "that menu's poll looks after it"),
    ("src/main.c", "port_menu_main", "\n\tplat_each_poll(port_menu_poll);", "and is asked at every pass of that menu"),
    ("src/shareview_screen.c", "code_show", "if (tv_now() != TV_OFF) p.look |= SHAREPANEL_HIDE;", "the code's page is hidden while a TV has the picture"),
    ("src/sharepanel.c", "code_draw", "private_mark();", "in every frame of it, those of a page that closes too"),
    ("src/putdown_home.c", "putdown_home", "in.hold = screenshare_watched() ||", "the home stays lit while somebody watches"),
    ("src/quick_radio.c", "wifi_used", "if (screenshare_uses_network()) users |= WU_WATCH;", "Quick Settings' Wi-Fi off asks while somebody watches over Wi-Fi"),
    ("src/main.c", "port_menu_main", "\n\tscreenshare_beside();", "the menu over a port ends no share that portkeys holds"),
    ("src/shareview_screen.c", "screenshare_leave_finish", "if (screenshare_hand()) left_keep(\"into\");", "a share goes into a port only in portkeys's hands"),
    ("src/shareview_screen.c", "screenshare_leave_finish", "else screenshare_stop_now();", "or ends"),
    ("src/shareview_screen.c", "screenshare_leave_finish", "sharefront_end();", "its name and its door on port 80 go as the launcher leaves"),
    ("src/shareview_screen.c", "screenshare_setup", "hare_before_start(sharefront_let_go);", "port 80 is File Transfer's as soon as it asks for it"),
    ("src/zypernet/launcher/device.c", "zn_setup", "mp_sys.free_port = sharefront_let_go;", "and ZyperNet's"),
    ("src/zypernet/launcher/session.c", "start", "if (s->phone && mp_sys.free_port) mp_sys.free_port();", "before its program starts for a browser"),
    ("src/ownnet.c", "scan_begin", "if (hotspot_in_use()) return false;", "a scan for a game cannot take over a browser hotspot"),
    ("src/share_screen.c", "share_private_network", "return G.hot || G.joined;", "a Share Games scan leaves the joined network available"),
    ("src/shareview_screen.c", "op_net_addr", "if (zn_own_network() || share_private_network()) return false;", "private game networks cannot serve a Wi-Fi share"),
    ("src/hotspot.c", "ap_begin", "if (!write_file(UDHCPD_CONF,", "a missing DHCP configuration stops startup"),
    ("src/menu_runner.c", "wifi_key", "if (hotspot_in_use()) return MENU_DONE;", "a Wi-Fi page left under Quick Settings closes before changing the hotspot"),
    ("src/hotspot.c", "hotspot_poll", "case HOTSPOT_UP:\n\t\tif (!still_up()) break;", "the hotspot's two programs are looked at while it is up"),
    ("src/hotspot.c", "still_up", 'else if (dhcp) fail("udhcpd stopped");', "a failed DHCP child ends the hotspot"),
    ("src/menu_runner.c", "wifi_screen", "if (hotspot_in_use())", "MENU and Wi-Fi Details leave the hotspot alone"),
    ("src/menu_runner.c", "wifi_join_saved", "if (hotspot_in_use()) return false;", "a saved connection cannot take over the hotspot"),
    ("src/zypernet/launcher/device.c", "zn_way_first", "hotspot_available() && !screenshare_uses_network()", "Multiplayer cannot offer to replace a Wi-Fi share"),
    ("src/zypernet/launcher/device.c", "hot_start", "!screenshare_uses_network() && webway_open(&p->web, HOT_ZYPERNET, WEBWAY_HOTSPOT)", "Multiplayer checks again at startup"),
    ("src/shareview_screen.c", "where_page", "if (reopened && !screenshare_on()) break;", "an ended share cannot start again from the TV list"),
    ("src/shareview_screen.c", "poll_at", "address_look(now);", "and the address follows at every look"),
    ("src/shareview_screen.c", "poll_at", "webway_poll(&g_via);", "after the hotspot, whose DNS a phone asks as it joins"),
    ("src/shareview_screen.c", "network_show", 'if (pin[0]) p.part[p.n++] = (codepage_part){ CODEPAGE_CELLS, "PIN", pin, NULL };', "the page in the phone's sign-in sheet asks for the PIN that stands beside the network"),
    ("tools/portkeys.c", "pill_touch", "recplane_mark_put(P.map, P.size, n * 4, recpill_live(P.share), P.at.bw, P.at.bh);", "the pill over a port says that it is a share's"),
    ("tools/portkeys.c", "end_port", "\n\tsharesign_stop();", "a port that ends for good takes the share with it"),
    ("src/recsign.c", "tick_share", "if (plat_sign_shown() && !memcmp(", "again where the platform took it down"),
    ("diatom/src/main.c", "rec_tick", "rec_share_refused();", "a pill that Diatom's display refuses is looked for at every turn"),
    ("diatom/src/main.c", "rec_share_refused", "sharesign_refused(&no, recpill_live(g_rec_share) && diatom_port_rec_refused(),", "by the one rule for it"),
    ("diatom/src/main.c", "rec_share_refused", "\n\tsharesign_stop();", "and ends the share"),
    ("diatom/port/pixel2.c", "rec_beside", "__atomic_store_n(&g_rec_refused, recpill_live(d.look.share) && !g_beside_up, __ATOMIC_RELAXED);", "as the display itself said"),
    ("src/recsign.c", "tick_share", "if (sharesign_refused(&G.no, recpill_live(l.share) && !G.up, now)) G.refused = true;", "the launcher's pill refused, by the same rule"),
    ("src/shareview_screen.c", "poll_at", "if (recsign_refused()) screenshare_leave(SCREENSHARE_WAY_NO_SIGN);", "ends it too"),
    ("src/shareview_screen.c", "screenshare_leave", "\n\t\tsharesign_stop();", "and a share found where Share Screen was never set up ends by its own file"),
    ("src/recsign.c", "put", "return plat_sign_show(G.px, w, h, x, y, recpill_live(l->share));", "the launcher's pill says that it is a share's"),
    ("diatom/port/pixel2.c", "rec_beside", "recplane_show(&p, d.px, d.w, d.h, x, y, recpill_live(d.look.share));", "and so does Diatom's"),
    ("src/device/pixel2.c", "plat_sign_show", "sign_on = px && recplane_show(&p, px, w, h, x, y, share);", "which it knows from what it put there last"),
    ("src/device/pixel2.c", "plat_sign_shown", "return sign_on && plat_sign_room(&w, &scale);", "and only while the display is the launcher's"),
    ("src/device/pixel2.c", "device_display_release", "plat_sign_show(NULL, 0, 0, 0, 0, false);", "taken down as a game gets the display"),
    ("src/device/pixel2.c", "take_back", "plat_sign_show(NULL, 0, 0, 0, 0, false);", "and as it comes back"),
    ("src/device/pixel2.c", "plat_video_quit", "plat_sign_show(NULL, 0, 0, 0, 0, false);", "and as it closes"),
    ("diatom/port/brick.c", "rec_beside", "__atomic_store_n(&g_rec_refused, recpill_live(d.look.share) && !up, __ATOMIC_RELAXED);", "the A133's engine: as the display itself said"),
    ("diatom/port/brick.c", "rec_beside", "sunxisign_show(&g_beside_panel, d.px, d.w, d.h, x, y, recpill_live(d.look.share));", "Diatom's pill says that it is a share's"),
    ("diatom/port/brick.c", "give_display", "rec_beside_off();", "off as the GPU's path gives the display"),
    ("diatom/port/brick.c", "cpu_present_stop", "rec_beside_off();", "and as the CPU's does"),
    ("src/device/brick.c", "plat_sign_show", "sunxisign_show(&sign_panel, px, w, h, x, y, share);", "and so does the launcher's"),
    ("src/device/brick.c", "device_display_release", "if (sign_on) plat_sign_show(NULL, 0, 0, 0, 0, false);", "taken down as a game gets the display"),
    ("src/device/brick.c", "device_display_take", "plat_sign_show(NULL, 0, 0, 0, 0, false);", "and as it comes back"),
    ("src/device/brick.c", "plat_video_quit", "plat_sign_show(NULL, 0, 0, 0, 0, false);", "and as it closes"),
    ("tools/portkeys.c", "layer_put", "sc.layer[PK_LAYER_REC].px && recpill_live(P.share));", "the pill over a port on the A133's layer says that it is a share's"),
]
# Where the launcher's pill is looked after at every pass, by file and function: nothing returns before the line, which SIGN has too.
# A handheld that offers no recording (src/recsys.h, a release where none was measured) shares its screen all the same
EVERY = [("src/sysrec_screen.c", "sysrec_poll", "\n\trecsign_tick(&g_now);"), ("src/sysrec_screen.c", "sysrec_poll_port", "\n\trecsign_tick(&g_now);")]
# Where src/main.c asks whether Immich's backup waits: the function, the look it
# comes after, and why there. A line of the function's own, in no `if`
LOOK = "\tlate_work_look();"
BACKUP = [
    ("every_poll", "\tsysrec_poll();", "each pass of the launcher's screens"),
    ("on_game_tick", "\tscreenshare_poll_game();", "each pass of a game"),
]
# What a Diatom port needs for a pill beside the frame, in its own file or one
# of the ports it includes
SHOWS = "recplane_show( or sunxisign_show("      # the layer: a DRM display's cursor window, or the A133 engine's own
LAYER = ("diatom_port_rec_share", SHOWS, "\n\trec_beside(")
# And what the launcher's own platform layer (dev_build's backend) needs for the
# pill over its screens: without these it has src/platform_default.c's, which
# have no room for a sign and so refuse none: a viewer would have the card for
# good, and the player no word of it
PANEL = ("bool plat_sign_room(", "bool plat_sign_show(", "bool plat_sign_shown(", SHOWS)
# How near a dark panel's call is after it, and "just before": the same few
# statements, with nothing drawn between
NEAR = 4
JUST = 8


def prove(real):
    """The check against itself: a copy of the source with one fault planted, for
    each form it must catch, and each must come out red. A check that cannot
    fail says nothing."""
    import concurrent.futures, queue, shutil, subprocess, tempfile
    # Only --prove starts children. Its isolated readers need no keeper.
    me = os.path.abspath(__file__)
    sys.path.insert(0, os.path.dirname(me))
    import scratch
    scratch.programs()
    plants = [(k[0], "screenshare_leave(SCREENSHARE_WAY_%s)" % w, "(void)0", "%s in %s: its call taken out" % (w, k[0]))
              for k, (w, _) in sorted(WAYS.items())]
    plants = list({(f, a, b): (f, a, b, t) for f, a, b, t in plants}.values())
    adds = [
        ("clock_screen.c", "\nstatic void planted(bool why_dark) { plat_backlight(why_dark, \"a new word\"); }\n", "a light turned off by a variable"),
        ("clock_screen.c", "\nstatic void planted(const char *why) { plat_backlight(false, why); }\n", "a light turned off with a word that is no plain text"),
        ("clock_screen.c", "\nstatic void planted(void) { plat_backlight(false, \"a new dark\"); }\n", "a new place that turns the light off"),
        ("clock_screen.c", "\nstatic void planted(void) { plat_request_reboot(); }\n", "a new restart"),
        ("clock_screen.c", "\nstatic void planted(void) { system(\"x\"); }\n", "a program started by system()"),
        ("clock_screen.c", "\nstatic void planted(void) { popen(\"x\", \"r\"); }\n", "a program started by popen()"),
        ("clock_screen.c", "\nstatic void planted(char **argv) { spawn_child(argv); }\n", "a program started by spawn.c's helper from a new file"),
        ("resident.c", "\nstatic void planted(char **argv) { diatom_spawn(argv); }\n", "a new caller of diatom_spawn"),
        ("zypernet/launcher/session.c", "\nstatic void planted(void) { system(\"x\"); }\n", "a second program in the file that starts ZyperNet's"),
        ("clock_screen.c", "\nstatic void planted(void) { screenshare_stop(); }\n", "a share ended past screenshare_leave"),
        ("clock.h", "\nstatic inline void planted(void) { plat_backlight(false, \"in a header\"); }\n", "a way out in a header"),
    ]
    # Each fault: the file, what it is with the fault in it (None: nothing to plant it in), and what it is
    jobs = []

    def text_of(f):
        p = os.path.join(real, f)
        return open(p, encoding="utf-8").read() if os.path.exists(p) else None

    def swap(f, a, b, text):
        t = text_of(f)
        jobs.append((f, t.replace(a, b) if t and a in t else None, text))

    def rows_of(f, fn):
        rows = text_of(f).split("\n")
        return rows, *next(((a, b) for n, a, b in functions(rows) if n == fn), (0, 0))

    # A game's sign, each part of it gone from its function
    for f, fn, line, text in SIGN:
        rows, a, b = rows_of(f, fn)
        was = "\n".join(rows[a:b + 1])
        now = was.replace(line, "\n\t(void)0;" if line[0] == "\n" else "(void)0;")
        jobs.append((f, "\n".join(rows[:a] + [now] + rows[b + 1:]) if line in was else None, "%s, %s gone: %s" % (f, fn, text)))
    # Immich's backup, each place that asks after it gone, and each ahead of its look
    for fn, first, text in BACKUP:
        for how in ("gone", "ahead of the look it goes by"):
            rows, a, b = rows_of("src/main.c", fn)
            part = rows[a:b + 1]
            whole = LOOK in part and first in part
            if whole:
                part.remove(LOOK)
                if how != "gone":
                    part.insert(part.index(first), LOOK)
            jobs.append(("src/main.c", "\n".join(rows[:a] + part + rows[b + 1:]) if whole else None,
                         "src/main.c, %s, the look at Immich's backup %s: %s" % (fn, how, text)))
    for f, a, b, text in [
            ("src/multiplayer_local.c", "\taout_before_launch();", "\tscreenshare_leave(SCREENSHARE_WAY_NO_SIGN);\n\taout_before_launch();", "a match that ends a share"),
            ("src/multiplayer_screen.c", "mp_end(&room->session);", "screenshare_leave(SCREENSHARE_WAY_NO_SIGN);\n\tmp_end(&room->session);", "a cancelled room ending a share"),
            ("src/resident.c", "return plat_spawn_detached_pid(argv, NULL, P_ROOT);", "return plat_run(argv, NULL, P_ROOT);", "a foreground restart without the mixer"),
            ("src/resident.c", "return plat_spawn_detached_pid(argv, extra, P_ROOT);", "return plat_run(argv, extra, P_ROOT);", "a foreground restart with the mixer"),
            ("src/zypernet/launcher/session.c", "mp_sys.spawn(args, &s->fd)", "execv(exe, args)", "the launcher itself replaced by ZyperNet's program"),
            ("src/spawn.c", "\tif (pid > 0) return (long)pid;\n", "", "a program of spawn.c started outside the child"),
            ("src/zypernet/launcher/session.c", '!path(exe, sizeof exe, root, "zypernet")', '!path(exe, sizeof exe, root, "diatom")', "ZyperNet's program replaced by one with a display"),
            ("src/zypernet/launcher/device.c", '"%s/zypernet", P_ROOT', '"%s/diatom", P_ROOT', "and for a browser"),
            ("diatom/port/pixel2.c", "recplane_show(", "recplane_none(", "a Diatom port that puts no pill beside the frame"),
            ("diatom/port/pixel2.c", "\n\trec_beside();", "\n", "a Diatom port that never turns to it"),
            ("diatom/port/rec_host.h", "diatom_port_rec_share", "diatom_port_rec_other", "a Diatom port that does not take a share's word"),
            ("src/device/r36s_build.c", "DEV_HELPER_ZYCAP", "0", "a handheld with the senders and no capture"),
            ("diatom/port/brick.c", "sunxisign_show(", "sunxisign_none(", "a handheld that has the senders with a port that has no layer"),
            ("src/device/brick.c", "sunxisign_show(", "sunxisign_none(", "a handheld with the senders whose launcher has no layer for the sign"),
            ("src/device/pixel2.c", "bool plat_sign_room(", "bool plat_sign_other(", "a launcher's layer that never says there is room"),
            ("src/shareview_screen.c", "recording_first()", "false", "a share that does not ask after a recording"),
            ("src/shareview_screen.c", "\t\trecord_stop();", "\t\trecord_drop();", "a recording that makes way for a share and is thrown away"),
            ("src/sysrec_screen.c", "\tif (sysrec_can() && (!g_due", "\tif (!sysrec_can()) return;\n\tif (sysrec_can() && (!g_due", "no sign over a port's menu where no recording is offered"),
            ("src/main.c", "\tsysrec_poll_port();\n", "", "a port's menu whose poll leaves the sign out"),
            ("src/main.c", "\tplat_each_poll(port_menu_poll);\n", "", "a port's menu with no poll of its own"),
            ("src/sysrec_screen.c", "if (sysrec_runs()) sysrec_stop();", "if (sysrec_runs()) { sysrec_stop(); unlink(g_now.path); }", "and one that is deleted as it stops")]:
        swap(f, a, b, text)
    for f, a, b, text in plants:
        swap("src/" + f, a, b, text)
    for f, add, text in adds:
        t = text_of("src/" + f)
        jobs.append(("src/" + f, t and t + add, text))

    with tempfile.TemporaryDirectory() as tmp:
        # The launcher's source, and what of Diatom's a game's sign is in: a copy for each worker
        workers = min(4, os.cpu_count() or 1)
        copies = queue.Queue()
        for k in range(workers):
            for d in ("src", "diatom/src", "diatom/port"):
                shutil.copytree(os.path.join(real, d), os.path.join(tmp, str(k), d), ignore=shutil.ignore_patterns("*.o"))
            for f in {f for f, _, _, _ in SIGN if not f.startswith(("src/", "diatom/"))}:
                os.makedirs(os.path.join(tmp, str(k), os.path.dirname(f)), exist_ok=True)
                shutil.copyfile(os.path.join(real, f), os.path.join(tmp, str(k), f))
            copies.put(os.path.join(tmp, str(k)))

        def run(job):
            """Its line, and whether it is wrong. The file is as it was after"""
            f, planted, text = job
            if planted is None:
                return "  FAIL nothing to plant it in: " + text, True
            at = copies.get()
            p = os.path.join(at, f) if f else None
            try:
                if p:
                    open(p, "w", encoding="utf-8").write(planted)
                r = subprocess.run([sys.executable, "-I", me, at], capture_output=True, text=True)
            finally:
                if p:
                    shutil.copyfile(os.path.join(real, f), p)
                copies.put(at)
            # As it is, it passes: a copy that is red by itself would prove nothing
            if not f:
                return ("  ok   green for: " if r.returncode == 0 else "  FAIL red for: ") + text + ("" if r.returncode == 0 else "\n" + r.stdout[-600:]), r.returncode != 0
            # A checker crash must not pass for detecting a planted fault.
            caught = r.returncode == 1 and "  FAIL " in r.stdout and not r.stderr
            return ("  ok   " if caught else "  FAIL ") + "red for: " + text, not caught

        bad = 0
        with concurrent.futures.ThreadPoolExecutor(workers) as pool:
            for line, wrong in pool.map(run, [("", "", "the source as it is")] + jobs):
                print(line, flush=True)
                bad += wrong
    print("screenshare-ways-check --prove: " + ("%d not caught" % bad if bad else "ok"))
    return bad


root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
src = os.path.join(root, "src")
failed = 0


def check(ok, text):
    global failed
    print(("  ok   " if ok else "  FAIL ") + text)
    failed += not ok


def bare(text):
    """The source with its comments gone and its lines where they were"""
    return re.sub(r"/\*.*?\*/|//[^\n]*", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)


def functions(lines):
    """(name, first line, last line) of each function, by the repo's own braces"""
    start = None
    for i, line in enumerate(lines):
        if line.rstrip() == "{" and start is None:
            k = i - 1
            while k > 0 and lines[k][:1].isspace():
                k -= 1
            name = re.findall(r"(\w+)\s*\(", lines[k])
            start = (name[0] if name else "?", i)
        elif line.startswith("}") and start:
            yield start[0], start[1], i
            start = None


if len(sys.argv) > 1 and sys.argv[1] == "--prove":
    sys.exit(prove(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")) != 0)

files = {}
for folder, _, names in os.walk(src):
    for n in names:
        if n.endswith((".c", ".h")):
            p = os.path.join(folder, n)
            with open(p, encoding="utf-8") as f:
                files[os.path.relpath(p, src).replace(os.sep, "/")] = bare(f.read()).split("\n")


# Every mark at once: most lines have none, and are asked no more
ANY = re.compile("|".join("(?:%s)" % line for line in MARKS.values()))
seen = {}
for name, lines in sorted(files.items()):
    for fn, a, b in functions(lines):
        for i in range(a, b + 1):
            if not ANY.search(lines[i]):
                continue
            for mark, line in MARKS.items():
                m = re.search(line, lines[i])
                if m and fn not in ("plat_run", "plat_request_reboot", "plat_request_poweroff"):
                    word = (m.group(1) if m.group(1) is not None else "?") if m.groups() else ""
                    seen.setdefault((name, fn, mark, word), []).append((i, a, b))
    # And every line that is in no function this reader knows (one written on a
    # single line, a macro, a table): a way out there has no place to be
    # listed under, and is asked about
    inside = set()
    for fn, a, b in functions(lines):
        inside.update(range(a, b + 1))
    for i, x in enumerate(lines):
        if i in inside or not ANY.search(x):
            continue
        for mark, line in MARKS.items():
            # A declaration says no more than a name: `void plat_run(...);`, and
            # so does the first line of the function itself
            if re.search(line, x) and not re.match(r"\s*(?:[\w*]+\s+)+\**\w+\s*\([^;{]*\)\s*;", x) and not x.lstrip().startswith(("PLAT_DEFAULT", "#")) \
                    and not re.match(r"(?:[\w*]+\s+)+\**(plat_backlight|plat_run|plat_request_reboot|plat_request_poweroff)\s*\(", x):
                seen.setdefault((name, "(no function)", mark, "?"), []).append((i, i, i))


def said(key):
    return "%s, %s: %s%s" % (key[0], key[1], key[2], " (\"%s\")" % key[3] if key[3] else "")


def body(name, fn):
    lines = files.get(name, [])
    return next((lines[a:b + 1] for f, a, b in functions(lines) if f == fn), [])


def at(lines, what):
    return next((i for i, x in enumerate(lines) if what in x), -1)


# Diatom is spawned beside the launcher, with or without the mixer, and only
# as the resident: a match of two handhelds plays in it as any game does, its
# own sign on the frame, so nothing of Multiplayer ends a share.
spawn = body("resident.c", "diatom_spawn")
restart = body("resident.c", "plat_resident_restart")
check([x.strip() for x in spawn if re.search(r"\bplat_(run|spawn)\w*\s*\(", x)] == [
    "if (!mix_pcm_enabled()) return plat_spawn_detached_pid(argv, NULL, P_ROOT);",
    "return plat_spawn_detached_pid(argv, extra, P_ROOT);"] and
      len(re.findall(r"\bdiatom_spawn\s*\(", "\n".join(files["resident.c"]))) == 2 and
      at(restart, "started = diatom_spawn(argv);") >= 0,
      "resident.c starts Diatom only as the resident, beside the launcher")
check(not re.findall(r"\bscreenshare_leave\s*\(", "\n".join(files["multiplayer_screen.c"] + files["multiplayer_local.c"])),
      "a match of two handhelds keeps a share, as any game does")

# ZyperNet's program serves the connection. spawn_talk gives it a process of
# its own (spawn.c's child, whose parent returns before the exec), so the
# launcher keeps the display, including while the players may still cancel.
SESSION = "zypernet/launcher/session.c"
pair = body(SESSION, "mp_begin_indexed")
beside = body("spawn.c", "child")
check(not [x for x in files[SESSION] if PROGRAM.search(x)] and
      re.findall(r"\bspawn_talk\b|\bspawn\w*\s*\(", "\n".join(files[SESSION])) == ["spawn_talk", "spawn("] and
      at(body(SESSION, "start"), "mp_sys.spawn(args, &s->fd)") >= 0 and
      len(re.findall(r"\bstart\(s, args, n\)", "\n".join(files[SESSION]))) == 2,
      "session.c starts its program in one place, by spawn_talk")
check(-1 < at(pair, '!path(exe, sizeof exe, root, "zypernet")') < at(pair, "args[n++] = exe;") and
      at(body(SESSION, "mp_begin_stream"), "args[n++] = (char *)to->exe;") >= 0 and
      at(body("zypernet/launcher/browser.c", "serve"), ".exe = zn_calls->zypernet,") >= 0 and
      -1 < at(body("zypernet/launcher/device.c", "zn_setup"), 'snprintf(g_program, sizeof g_program, "%s/zypernet", P_ROOT);') <
      at(body("zypernet/launcher/device.c", "zn_setup"), "g_seats.zypernet = g_program;"),
      "and that program is ZyperNet's, for two handhelds and for a browser")
check(-1 < at(beside, "pid = fork();") < at(beside, "if (pid > 0) return (long)pid;") < at(beside, "execv(argv[0], argv);") and
      "_exit(127);" in beside[at(beside, "execv(argv[0], argv);") + 1] and at(body("spawn.c", "spawn_talk"), "pid = child(argv, -1, pair[1]);") >= 0,
      "spawn_talk's program runs in a child, and the launcher stays on the screen")


for key, places in sorted(seen.items()):
    if key in ELSEWHERE:
        check(len(places) == 1, "%s: %s" % (said(key), ELSEWHERE[key]))
        continue
    if key not in WAYS:
        check(False, "%s, line %d: a way out that this check does not know. No sign on the screen, no share: "
              "end it there with screenshare_leave, and list it here" % (said(key), places[0][0] + 1))
        continue
    way, where = WAYS[key]
    call = "screenshare_leave(SCREENSHARE_WAY_%s)" % way
    lines = files[key[0]]
    for i, a, b in places:
        if where == "before":
            ok = any(call in x for x in lines[a:i])
        elif where == "just before":
            ok = any(call in x for x in lines[max(a, i - JUST):i])
        elif key[2] == "dark":
            ok = any(call in x for x in lines[i:i + NEAR])
        else:
            # Not inside an `if` of its own: no deeper in than the way out's line
            depth = len(lines[i]) - len(lines[i].lstrip("\t"))
            ok = any(call in x and len(x) - len(x.lstrip("\t")) <= depth for x in lines[i:b])
        check(ok, "%s: ends the share (%s)" % (said(key), way))
for key in sorted((set(WAYS) | set(ELSEWHERE)) - set(seen)):
    check(False, "%s: listed here and no longer in the source" % said(key))


# The two that power_off does before it: the charging screen's way too
off = body("shelf_draw.c", "power_off")
check(0 <= at(off, "screenshare_leave(SCREENSHARE_WAY_OFF)") < at(off, "charge_instead(a)"), "power_off ends the share before the charging screen")
callers = [n for n, l in files.items() for x in l if re.search(r"(?<!bool )\bcharge_instead\(", x)]
check(callers == ["shelf_draw.c"], "power_off alone goes to the charging screen (%s)" % ", ".join(callers))
# The one that does not wait: what hangs is ended before the launcher lets go of the screen
port = body("launch_screen.c", "launch_port_core")
check(at(port, "screenshare_leave(SCREENSHARE_WAY_PORT)") < at(port, "port_loading_screen(a, s)") < at(port, "screenshare_leave_finish()"),
      "a port: the share told to end, the loading page, and one that hangs ended for good")

for name, lines in sorted(files.items()):
    if name.endswith(".c") and any(PROGRAM.search(x) for x in lines):
        check(name in FORKS, "%s starts programs beside the launcher" % name if name in FORKS else
              "%s becomes or starts a program, and is not in this check's FORKS: does the launcher stay on the screen?" % name)
    # A program started through spawn.c's helpers is started by its caller: each
    # file that calls one is looked at once by a person, and listed.
    # (spawn_capture is not among them: it runs a tool and waits for what it
    # says, with the launcher on the screen all the while.)
    if name.endswith(".c") and name != "spawn.c" and any(re.search(r"\b(plat_spawn_detached|spawn_child|spawn_detached(_with)?)\(|\bspawn_talk\b", x) for x in lines):
        check(name in STARTS, "%s starts a program by spawn.c: %s" % (name, STARTS[name]) if name in STARTS else
              "%s starts a program by spawn.c, and is not in this check's STARTS: does that program take the screen?" % name)
    if name not in ("screenshare.c", "sharetv.c", "shareview_screen.c", "screenshare.h", "sharetv.h", "shareview_screen.h"):
        for i, x in enumerate(lines):
            if re.search(r"\b(screenshare|sharetv)_stop(_now)?\(", x):
                check(False, "%s, line %d: a share ended past screenshare_leave" % (name, i + 1))
    if name != "launch_screen.c" and any('"/tmp/zyperos_port"' in x for x in lines):
        check(False, "%s names a port to launch.sh past launch_port_core" % name)

# One at a time with a recording: what starts a share asks first
starts = sorted((n, fn) for n, lines in files.items() for fn, a, b in functions(lines) if n != "screenshare.c" or fn != "screenshare_start"
                for x in lines[a:b + 1] if re.search(r"\b(screenshare_start(?:_choice)?|sharetv_start)\(", x))
check(starts == [("shareview_screen.c", "browsers_start"), ("shareview_screen.c", "tv_start")],
      "a share is started by browsers_start and tv_start alone (%s)" % ", ".join("%s, %s" % x for x in starts))
choice = body("shareview_screen.c", "choose_way")
check(-1 < at(choice, "*show = false;") < at(choice, "while (!want_quit") < at(choice, "*show = confirm_ask_over(a, CQ_SHARE_SHOW_ALL"),
      "a new choice hides until the warning gets an explicit answer")
check(at(body("shareview_screen.c", "browsers_start"), "screenshare_start_choice(false, show)") >= 0,
      "only the current answer goes to the browser sender")
where = body("shareview_screen.c", "where_page")
check(-1 < at(where, "recording_first()") < at(where, "tv_start(a,"), "a place in the list asks after a recording before it starts a share")
row = body("shareview_screen.c", "row_open")
check(-1 < at(row, "recording_first()") < at(row, "return screenshare_screen(a, &o, way, show)"), "and so does the row")
for fn in ("screenshare_row_open_over", "screenshare_open_sheet"):
    check(at(body("shareview_screen.c", fn), "return row_open(a, ") > -1, "which %s opens by the same way" % fn)
page = body("shareview_screen.c", "screenshare_screen")
check(-1 < at(page, "|| !recording_first())) {") < at(page, "at = CODE_STARTS;"), "and the page's own Share")

# The recording that makes way for the share is stopped as a hold stops it, and
# kept: each step to its program, and nothing on the way that throws it away
KEEPS = (("shareview_screen.c", "recording_first", "record_stop();"), ("record.c", "record_stop", "stop_paused();"),
         ("record.c", "record_stop", "sysrec_off();"), ("record.c", "stop_paused", 'plat_resident_line("SETREC\\tend=1");'),
         ("sysrec_screen.c", "sysrec_off", "sysrec_stop();"), ("sysrec.c", "sysrec_stop", '"STOP\\n"'))
for name, fn, step in KEEPS:
    text = "\n".join(body(name, fn))
    loses = re.findall(r"\b(\w*(?:cancel|discard|drop|abort|delete|unlink|remove|kill)\w*)\s*\(", text)
    check(step in text and not loses, "A again keeps the recording: %s, %s says %s%s" % (name, fn, step, " and calls " + ", ".join(loses) if loses else ""))

# Immich's backup waits while somebody watches, and goes on after
for fn, first, what in BACKUP:
    lines = [x.rstrip() for x in body("main.c", fn)]
    check(first in lines and LOOK in lines[lines.index(first):], "Immich's backup is asked after at %s: main.c, %s, after %s" % (what, fn, first.strip()))

# ---- the sign over a game ----------------------------------------------------

def source(path):
    with open(os.path.join(root, path), encoding="utf-8") as f:
        return "\n".join(bare(f.read()).split("\n"))


def port_source(name, folder="diatom/port"):
    """A port, or a platform layer, with the files it includes, as the compiler has it"""
    text, seen_, todo = "", set(), [name]
    while todo:
        n = todo.pop()
        p = os.path.join(folder, n)
        if n in seen_ or not os.path.exists(os.path.join(root, p)):
            continue
        seen_.add(n)
        one = source(p)
        text += one
        todo += [i for i in re.findall(r'#include "([^"/]+)"', one) if i.endswith(".c") or i == "rec_host.h"]
    return text


def signs():
    """What a game's sign lacks, as lines"""
    bad = []
    for path, fn, line, what in SIGN:
        lines = source(path).split("\n")
        text = next(("\n".join(lines[a:b + 1]) for f, a, b in functions(lines) if f == fn), "")
        if line not in text:
            bad.append("%s, %s: no %s (%s)" % (path, fn, line.strip(), what))
    for path, fn, line in EVERY:
        lines = source(path).split("\n")
        text = next(("\n".join(lines[a:b + 1]) for f, a, b in functions(lines) if f == fn), "")
        if re.search(r"\breturn\b", text.split(line)[0]):
            bad.append("%s, %s: it can return before %s" % (path, fn, line.strip()))
    return bad


def handhelds():
    """What the handhelds with the senders lack; and which they are"""
    bad, have = [], []
    folder = os.path.join(src, "device")
    for n in sorted(os.listdir(folder)):
        if not n.endswith("_build.c"):
            continue
        text = source(os.path.join("src/device", n))
        if not re.search(r"\bDEV_HELPER_(ZYSTREAM|ZYCAST)\b", text):
            continue
        have.append(n[:-len("_build.c")])
        if not re.search(r"\bDEV_HELPER_ZYCAP\b", text):
            bad.append("src/device/%s: Share Screen's senders and no DEV_HELPER_ZYCAP: nothing to send" % n)
        port = re.search(r"\.diatom_port\s*=\s*\"(\w+)\"", text)
        port = port.group(1) if port else "?"
        body_ = port_source(port + ".c")
        for need in LAYER:
            if not any(x in body_ for x in need.split(" or ")):
                bad.append("src/device/%s: Share Screen's senders, and diatom/port/%s.c has no layer for the sign (no %s)" % (n, port, need.strip()))
        backend = re.search(r"\.backend\s*=\s*\"(\w+)\"", text)
        backend = backend.group(1) if backend else "?"
        body_ = port_source(backend + ".c", "src/device")
        for need in PANEL:
            if not any(x in body_ for x in need.split(" or ")):
                bad.append("src/device/%s: Share Screen's senders, and src/device/%s.c has no layer for the sign (no %s)" % (n, backend, need.strip()))
    return bad, have


lacks = signs()
for x in lacks:
    check(False, x)
if not lacks:
    check(True, "over a game and over the launcher's screens somebody who watches is shown by the pill (%d places)" % len(SIGN))
lacks, have = handhelds()
for x in lacks:
    check(False, x)
check(bool(have), "the handhelds with the senders are found")
if not lacks:
    check(True, "%s: a capture, and a layer for the sign over a game and over the launcher's screens" % ", ".join(have))

if "lidrun.c" in files:
    check(at(body("lidrun.c", "lid_shut"), "screenshare_leave(SCREENSHARE_WAY_LID)") >= 0, "a lid that shuts ends the share, in lid_shut (LID)")
else:
    print("  --   no handheld here has a lid that is watched (src/lidrun.c)")
print("screenshare-ways-check: " + ("%d failed" % failed if failed else "ok"))
sys.exit(failed != 0)
