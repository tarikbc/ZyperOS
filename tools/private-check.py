#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Every screen with a secret says so (src/private.h).

    make check-private

A recording or a stream of the whole system must never hold a password, a PIN,
a code that lets somebody in, typed text, or a name that tells who and where
the player is. The part that draws a secret marks its frame
(private_mark, menu_style's `secret`), and a name goes through private_name,
whose tag marks the frame that draws it.

This reads the launcher's source, builds nothing, and fails on:

  - a function that fetches a secret or a name (SECRETS, NAMES), or writes a
    word that announces one (WORDS: Password, PIN), and is not in KNOWN: a new
    screen, whose place in KNOWN says how it is hidden or why it need not be
  - a function of KNOWN that tags its names, or shows nothing, and fetches one
    more than it did (FETCHES): the new one may have no tag. One that marks its
    whole frame needs no count
  - a mark or a tag of KNOWN that is gone
  - a QR code made anywhere but src/hotpanel.c, or drawn as anybody's
    (hotpanel_code_in_open) by a function not in OPEN
  - a keyboard of a file's own, past src/keyboard.c's, and one opened by a
    function not in KNOWN, which says where its words are shown again
  - a frame that goes on a panel past plat_present's gate
  - a second overlay in the menu over a port, which has one that hides the port
  - src/private.h taken only where it is found (__has_include)

Then it proves itself: each mark is taken out in turn, in memory, and the same
reading has to fail each time, and so with one name more in each counted one.
What a file or a function says is kept by its text (functools.cache), so of
those four hundred readings each reads anew only what was changed for it: they
were 36 minutes of one processor on GitHub's runner, the whole of a part's time
(2026-12-31).
"""
import functools
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SKIP = ("i18n_tables.c", "shots.c", "third_party/", "mp4d/", "p8fx/", "zyhome/")

# What gives a secret: the call, and the file it lives in (which may use it)
SECRETS = {
    r"hotspot_password\(": "hotspot.c",
    r"hotspot_qr_text\(": "hotspot.c",
    r"captive_wifi_qr\(": "captive.c",
    r"\bmp_address\(": "zypernet/launcher/session.c",
    r"\bzn_browser_session\(": "zypernet/launcher/browser.c",
    r"hare_pin\(": "hare.c",
    r"g_xs\.pin\b": None,
    r"g_dv\.pw\b": None,
    r"devmode_password\(": "devmode.c",
    # Send To's own network, whose password is made from its code
    r"ownnet_code\(": None,
    r"syncd_self_id\(": "syncd.c",
    r"syncd_pair_now\(": "syncd.c",
    r"syncd_incoming\((?!NULL)": "syncd.c",
    r"reportsend_ticket\(": "reportsend.c",
    r"sgdb_secret\(": "sgdb.c",
    # Private Network's sign-in (src/mesh_screen.c): its code, link and PIN
    r"\bv->url\b": None,
    r"\bv->pin\b": None,
    # Share Screen's code: the key in it, and the address (its PIN is hare_pin's word)
    r"\bscreenshare_code\(": "screenshare.c",
    r"\bscreenshare_address\(": "screenshare.c",
}
# What gives a name
NAMES = {
    r"wifi_status\((?!NULL)": "wifi.c",
    # What Wi-Fi's look holds (src/wifinow.h)
    r"(?<!sizeof )\bw->(?:ssid|ip)\b(?!, sizeof)|\bnow->ssid\b|wifi_look\(\)->(?:ssid|ip)": "wifinow.c",
    r"menu_wifi\((?!NULL)": None,
    r"wifi_known\(": "wifi.c",
    r"wifi_scan_take\(": "wifi.c",
    r"nets\[[a-z]+\]\.ssid": "wifi.c",
    r"bt_bonded\(": "bt.c",
    r"\b(?:pg|u)->dev\[[^\]]+\]\.name|\bd\[\d\]\.name": None,
    # A handheld of Sync copied out of its list (devices_key)
    r"\bd\.name\b": "syncd.c",
    r"\bra_user\(\)": "rafetch.c",
    r"\bss_user\(\)": "ss.c",
    r"syncd_devices\(": "syncd.c",
    r"sync_state_from\(": "sync_screen.c",
    r"syncd_found_list\(": "syncd.c",
    r"syncd_near\(": "syncd.c",
    r"syncd_hub_state\((?!NULL)": "syncd.c",
    r"syncd_away_pending\(": "syncd.c",
    # Sync's words with a device in them: one away, who has a newer save or
    # state, whose save each of two is, who introduced a device
    r"syncd_value\(": "syncd.c",
    r"syncd_fetching\(": "syncd.c",
    r"syncd_state_by\(": "syncd.c",
    r"\bc\[\w+\]\.where\b": "syncd.c",
    r"\bd->via\b": "syncd.c",
    r"sgdb_key_masked\(": "sgdb.c",
    r"sgdb_key_tail\(": "sgdb.c",
    # and its devices, this one too: a service can name it by the account
    r"\bown_name\(": None,
    r"\bwhose\(": None,
    r"\bst\.(?:dev\[[^\]]+\]\.)?(?:name|addr)\b": None,
    # Immich: the account, its server, the network it is kept to, its albums
    r"immichd_(?:name|key_name|url|home|signed|albums|found)\(": "immichd.c",
    r"imm_url_short\(": "immich.c",
    r"imp_albums\(": "immichpics.c",
    # and its photos: what asks for one, or for what it is called
    r"album_imm_(?:words|albums|tile|large|show)\(": "album_immich.c",
    r"\balb_from_immich\(": "album.c",
    r"\bd->addr\b": None,
    # a TV's name, its owner's word: the one that shows the handheld, and those found
    r"\bsharetv_name\(": "sharetv.c",
    r"\bl->tv\[[^\]]+\]\.name\b": "tvfind.c",
    r"\bl->tv\[[^\]]+\]\.model\b": "tvfind.c",
    # an address of this handheld's: the cable's is no secret, the Wi-Fi's is
    r"\bplat_cable_addr\(": None,
    r"\bdev_ssh_cable_host\(": "devmode_screen.c",
    r"\bsshlink_if_addr\(": "sshlink.c",
    r"\bwebway_net_addr\(": "webway.c",
}
# What is typed: each keyboard, and what becomes of its words
TYPED = {
    r"\bkeyboard_(?:prompt\w*|search)\(": "menu_runner.c",
    r"\bg_query\b": "search_screen.c",
    r"\bp->query\b": None,
}
# The words over a secret
WORDS = r'S_[A-Z0-9_]*(?:PASSWORD|_PIN\b|_PIN_)[A-Z0-9_]*|"PIN\b|PIN %s'

# Where they are, "file:function". What comes after is the line that hides it
# there, which has to be in that function; or, for one that draws nothing
# itself, "see" and where it is hidden; or "no:" and why nothing is shown.
KNOWN = {
    # the drawing parts
    "keyboard.c:kb_draw": "private_mark();",
    "codepage.c:codepage_draw": "if (!p->open) private_mark();",
    "linkpanel.c:linkpanel_draw": "if (p->secret || (p->code && *p->code)) private_mark();",
    "codepage.c:codepage_tile": "if (!p->open) private_mark();",
    # the text: a tagged name marks the frame that draws it
    "ui.c:text_get": "s = private_drawn(s);",
    "ui.c:ui_text_surface": "s = private_drawn(s);",
    "ui.c:ui_text_tabular": "s = private_drawn(s);",
    "private.c:private_drawn": "private_mark();",
    "main.c:panel_show": "if (g_menu_secret) private_mark();",
    "main.c:snap_draw": "if (s->secret) private_mark();",
    "main.c:snap_record": "s->secret = g_menu_secret;",
    "store_run.c:start": "no: a package's digest, given to the store's own program, no PIN; nothing of it is drawn",
    "immichvid.c:where": "no: the request a video is fetched with, on its own thread; nothing of it is drawn",
    "main.c:menu_wifi": "no: it hands the name on, and its callers are looked at themselves",
    "main.c:menu_draw_styled": "g_menu_secret = st->secret;",
    "devtools_screen.c:dt_page_draw": "g_menu_secret = ops()->secret;",
    "linkpanel.c:linkpanel_rows": "p.secret = rows[2 + LINKPANEL_LINES].live;",
    # Share Games
    "share_screen.c:recv_draw": ("private_name(rv->ssid)", "private_mark();"),
    "share_screen.c:on_network": "see share_screen.c:recv_draw",
    "share_screen.c:recv_page": "see share_screen.c:recv_draw",
    "share_screen.c:own_join": "see keyboard.c:kb_draw",
    "report_screen.c:report_page": ".open = !g_rl.f.ticket[0] }",
    "testbuild_screen.c:tb_page": ".open = !g_tb.ticket[0],",
    "codepage.c:codepage_show": "p->qr : \"\", p->open }",
    "codepage.c:codepage_panel": ".open = rows[CP_TOP].live,",
    "sync_screen.c:away_draw": "see codepage.c:codepage_draw",
    # File Transfer
    "xfer_screen.c:xs_page_show": "g_menu_secret = true;",
    "xfer_screen.c:xs_way_draw": "g_menu_secret = true;",
    "xfer_screen.c:xs_view_draw": "g_menu_secret = true;",
    "xfer_screen.c:hare_head": "see xfer_screen.c:xs_page_show",
    "xfer_screen.c:hot_head": "see xfer_screen.c:xs_page_show",
    "xfer_screen.c:xs_way_header": "see xfer_screen.c:xs_way_draw",
    "xfer_screen.c:xs_way_rows": "see xfer_screen.c:xs_way_draw",
    "xfer_screen.c:hot_rows": "see codepage.c:codepage_draw",
    "xfer_screen.c:hot_preview": "see codepage.c:codepage_draw",
    "xfer_screen.c:hot_show": "see codepage.c:codepage_draw",
    "xfer_screen.c:net_page": "see codepage.c:codepage_draw",
    # Developer Mode
    "devmode_screen.c:dev_screen_at": ".secret = true",
    "devmode_screen.c:dev_rows": "see devmode_screen.c:dev_screen_at",
    "devmode_screen.c:dev_build": "see devmode_screen.c:dev_screen_at",
    "devtools_network.c:read_all": "see devtools_screen.c:dt_page_draw",
    # ZyperNet
    "zypernet/launcher/device.c:zn_way_net": "private_name(net.name)",
    "zypernet/launcher/device.c:net_read": "see zypernet/launcher/device.c:zn_way_net",
    "zypernet/launcher/device.c:zn_way_look": "no: whether there is an address, and whether it is another one",
    # Multiplayer. Addresses bind the broker. The phone page shows them
    # under codepage_draw's closed-page mark. The keyboard hides relay input.
    "multiplayer_screen.c:link_error": "no: checks for Wi-Fi without showing the address",
    "multiplayer_screen.c:handhelds": "see keyboard.c:kb_draw",
    "multiplayer_screen.c:phone_code": "see codepage.c:codepage_draw",
    "multiplayer_screen.c:hot_network": "see codepage.c:codepage_draw",
    "multiplayer_screen.c:hot_code": "see codepage.c:codepage_draw",
    "multiplayer_screen.c:stream": "see codepage.c:codepage_draw",
    "multiplayer_screen.c:multiplayer_shot": "no: the cable's own address, in a shot",
    "multiplayer_screen.c:status": "see multiplayer_panel.c:multiplayer_panel",
    "multiplayer_panel.c:detail": "see multiplayer_panel.c:multiplayer_panel",
    "multiplayer_panel.c:rooms": "see multiplayer_panel.c:multiplayer_panel",
    "multiplayer_panel.c:multiplayer_panel": (
        "const char *code = rows[MP_ART].value;",
        "if ((look & (MP_PAGE_PRIVATE | MP_PAGE_ROOMS)) || (code && *code)) private_mark();"),
    # Sync
    "sync_screen.c:page_draw_at": "pv->code, NULL, pv->secret }",
    "sync_screen.c:handheld_page": ("pv.code = code;", 2, "private_name(near[i].name)", "who = private_name(name);"),
    "sync_screen.c:incoming_page": ("pv.code = code;", "who = private_name(name);"),
    "sync_screen.c:hub_wait_page": ("who = private_name(who);", "pv.secret = true;", 2),
    "sync_screen.c:away_page": ("private_name(name)", 3, "pv.secret = true;"),
    "sync_screen.c:found_build": "private_name(label)",
    "sync_screen.c:devices_build": "private_name(pg->dev[i].name)",
    "sync_screen.c:devices_key": "private_name(d.name)",
    "sync_screen.c:page_build": "private_name(d[0].name)",
    # its words can name a computer that is away: MENU's row and the page's
    "sync_screen.c:value_words": "? private_name(g_value) :",
    "sync_screen.c:device_value": "private_name(d->via)",
    "sync_screen.c:conflict_build": "private_name(pg->c[i].where)",
    "syncstart.c:sync_start_wait": ("private_name(from)", 3),
    "sync_screen.c:sync_state_from": "no: it hands the name on, to a pop-up with none in a recording",
    # what was typed to search, on the page of what it found
    "search_page.c:head_draw": "private_name(p->query)",
    "search_page.c:none_draw": "private_name(p->query)",
    "search_page.c:page_draw": "no: how long it is",
    "search_page.c:search_page_show": "no: it keeps it for the page",
    "search_screen.c:search_run": "see search_page.c:head_draw",
    "cheats_screen.c:heading_now": "private_name(g_query)",
    "cheats_screen.c:matches": "no: which cheats have it",
    "cheats_screen.c:build": "no: whether there is one",
    "cheats_screen.c:search": "see cheats_screen.c:heading_now",
    "cheats_screen.c:cheats_page": "no: it wipes it",
    "cheats_screen.c:cheats_page_shot": "see cheats_screen.c:heading_now",
    "music_screen.c:music_search": ("private_name(query)", 2),
    "video_screen.c:front_search": "private_name(query)",
    "video_screen.c:list_page": "p.title = private_name(query);",
    # typed, and then the player's own titles, shown as a game's name is
    "gamern_screen.c:rename_shown": "no: a game's name",
    "gamern_screen.c:game_rename": "no: a game's name",
    "clip_screen.c:rename_clip": "no: a clip's name",
    "clip_screen.c:video_of": "see nowplaying_screen.c:np_draw_video",
    "collect_screen.c:ask_name": "no: a collection's name",
    "music_screen.c:new_playlist": "no: a playlist's name",
    "music_screen.c:lists_x": "no: a playlist's name",
    # typed, and never shown again
    "mesh_screen.c:type_it": "see keyboard.c:kb_draw",
    "mesh_screen.c:server_typed": "see keyboard.c:kb_draw",
    "signin_screen.c:sgdb_enter": "see keyboard.c:kb_draw",
    # names in the menus
    "wifi_menu.c:wifi_build": "private_name(w->nets[i].ssid)",
    "menu_runner.c:wifi_key": ("private_name(w->nets[k].ssid)", 3),
    "menu_runner.c:wifi_wait": ("private_name(ssid)", "private_name(g_wifi_wait.net.ssid)"),
    "bt_menu.c:bt_menu_build": "private_name(u->dev[i].name)",
    "sysmenu_screen.c:menu_build": ("private_name(ss)", "private_name(ss_user())",
                                    "private_name(ra_user())", "private_name(l->dev[i].name)"),
    "signin_screen.c:ra_build": "private_name(ra_user())",
    "signin_screen.c:sgdb_build": "private_name(masked)",
    "signin_screen.c:ra_signin_screen": "see keyboard.c:kb_draw",
    "signin_screen.c:ss_signin_screen": "see keyboard.c:kb_draw",
    "dl_screen.c:set_build": "private_name(tail)",
    "scraper_screen.c:scp_settings": ("private_name(ss_user())", "private_name(tail)"),
    "scraper_screen.c:ss_page_build": "private_name(ss_user())",
    "scraper_screen.c:ss_page_key": "private_name(ss_user())",
    "about_screen.c:about_refresh": "private_name(w->ip)",
    # a pop-up over a game: Diatom draws it, so a name cannot be in one
    "launch_screen.c:launch_on_run": "memcpy(it.bare, it.head, sizeof it.bare);",
    "main.c:notice_pump": "if (it.bare[0] && private_on()) memcpy(it.head, it.bare, sizeof it.head);",
    "notice.c:notice_render": "if (private_plain(n->head) != n->head || private_plain(n->body) != n->body) {",
    # a screenshot of a private frame: its picture is in the notice
    "menukeys_screen.c:grabbed": ("g_shot_secret = private_marked();", "frame_grab_share(frame, shot, false, sheet)",
                                  "sheet_framed();"),
    # and the frame under Quick Settings, kept as a texture or read back
    "menukeys_screen.c:sheet_framed": "g_sheet_secret = private_marked();",
    "menukeys_screen.c:kept": "sheet_framed();",
    "menukeys_screen.c:note_saved": "g_saved_path, MK_NOTICE_MS, true, g_shot_secret);",
    # a toast's words are drawn once and shown for seconds: marked each frame
    "hometoast.c:px_make": "g_first.secret = it->secret || names(it->head) || names(it->body);",
    "hometoast.c:put": "if (m->secret) private_mark();",
    # The lock never captures the previous page. Clear it even on a failed texture upload.
    # A video of Immich's by its name, in the player and under its Details
    "nowplaying_screen.c:np_draw_video": "if (vplay_side_secret()) private_mark();",
    "nowplaying_screen.c:lock_panel": "lock_clock(a, l, mn, seconds, power ? &off : NULL);",
    "nowplaying_screen.c:lock_clock": "clock_lock_draw(a, l->now, !off && (!kind || kind == OSDBAR_UNLOCK), &ink);",
    "clock_saver.c:clock_lock_draw": "clock_draw(a, now, true, date);",
    "clock_saver.c:clock_draw": ("SDL_SetRenderDrawColor(r, 8, 10, 22, 255);", "SDL_RenderClear(r);"),
    # Quick Settings: its tiles that name a network or an address, each page
    # and tile it keeps as a picture, and the screen under it. SELECT opens it
    # on every screen, so none of these may go
    "sheetdoor.c:sheet_under": "if (g_sheet.secret) private_mark();",
    "quick_draw.c:quick_draw_open": "D.still_private = private_marked();",
    "quick_draw.c:frame_private": "private_mark();",
    "quick_draw.c:tile_paint": "if (st->line_private && all.at[k].s == line_of(st)) D.painted_private = true;",
    "quick_draw.c:page_make": "D.page_private[page] = D.painted_private;",
    "quick_draw.c:lit_make": "D.lit_private[i] = D.painted_private;",
    "quick_draw.c:quick_draw_frame": ("if (D.still && D.still_private) frame_private();",
                                      "if (D.page[p] && D.page_private[p]) frame_private();",
                                      "if (D.lit_private[at]) frame_private();"),
    "quick.h:quick_line_who": "st->line_private = true;",
    "quick_radio.c:wifi_tile_state": "quick_line_who(out, w->ssid);",
    "quick_radio.c:bt_tile_state": "quick_line_who(out, g_bt.headset);",
    "quick_radio.c:ssh_state": "quick_line_who(out, way);",
    "quick_radio.c:share_state": "quick_line_who(out, tv);",
    "btlook.c:btlook_now": "no: it hands the names on, and MENU's row, the Bluetooth page and the tile hide them",
    # the game has the panel again, whatever the last frames here did
    "capjoin.c:capjoin_behind": "if (plat_resident_shown()) private_covered();",
    # the cable's own address, which only the computer on it reaches
    "usbdrive_screen.c:usb_computer_say": "no: SSH's address on the cable",
    "usbcable_screen.c:usb_cable_ask": "no: SSH's address on the cable",
    "usbcable_screen.c:usb_cable_face_now": "no: tests whether a host exists, never draws its name",
    "usbcable_screen.c:ssh_may_end": "no: whether SSH runs on the cable",
    "shelf_draw.c:eh_poll": "no: File Transfer's address on the cable",
    "zypernet/launcher/device.c:zn_setup": "no: the cable's, and its page is private with its code",
    "zypernet/launcher/device.c:cable_ready": "no: whether the link is up",
    "zypernet/launcher/device.c:net_addr": "no: the program of the match listens on it",
    "zypernet/launcher/device.c:scan_take": "no: handhelds' own networks alone, whose names are no secret",
    "zypernet/broker.c:greet": "no: it tells the other handheld",
    "devtools_network.c:line": "no: the cable's",
    # Private Network
    "mesh_screen.c:own_name": "private_name(v->st.name[0]",
    "mesh_screen.c:dev_name": "private_name(d->name)",
    "mesh_screen.c:code_draw": "private_mark();",
    "mesh_screen.c:names_face": "dev_name(&v->st.dev[i])",
    "mesh_screen.c:devices_draw": ("dev_name(&v->st.dev[d - 1])", "private_name(v->sel ?"),
    "mesh_screen.c:view_draw": "own_name(v)",
    "mesh_screen.c:whose": "private_name(host + 3)",
    "mesh_screen.c:failed_words": "no: whose tags a server's address",
    "mesh_screen.c:phone_stop": "no: it wipes it",
    "mesh_screen.c:sign_in_start": "no: it wipes the last one",
    "mesh_screen.c:card_build": ("dev_name(d)", "private_name(d ? d->addr : v->st.addr)"),
    "mesh_screen.c:code_start": "see mesh_screen.c:code_draw",
    "mesh_screen.c:code_name": "see mesh_screen.c:code_draw",
    "mesh_screen.c:follow": "see mesh_screen.c:code_draw",
    "mesh_screen.c:shot_network": "no: a shot's, with names of its own",
    "mesh_screen.c:mesh_shot": "no: a shot's, with names of its own",
    "meshd.c:meshd_address": "no: File Transfer's page shows it, private whole",
    # Immich: its pages, its rows, and its photos in Album, one saved from it too
    "immich_screen.c:page_draw": "if (p->page != P_INTRO && p->page != P_NEED) private_mark();",
    "immich_screen.c:immich_net_question": "private_name(at)",
    "immich_screen.c:disconnect": "private_name(key)",
    "immich_screen.c:account_line": "see immich_screen.c:page_draw",
    "immich_screen.c:page_news": "see immich_screen.c:page_draw",
    "immich_screen.c:pages_run": "see immich_screen.c:page_draw",
    "immich_screen.c:albums_take": "see immich_screen.c:page_draw",
    "immich_screen.c:devices_take": "see immich_screen.c:page_draw",
    "immich_screen.c:type_account": "see keyboard.c:kb_draw",
    "immich_screen.c:type_address": "see keyboard.c:kb_draw",
    "immich_screen.c:set_build": "private_name(s->name)",
    "immich_screen.c:home_message": "private_name(home)",
    "immich_screen.c:status_open": "private_name(name)",
    "album_screen.c:album_draw": "if (st->tab == ALBUM_TAB_IMMICH) private_mark();",
    "album_screen.c:draw_cells": "if (of && alb_from_immich(of)) private_mark();",
    "album_screen.c:album_tile_draw": "if (alb_from_immich(album_at(st, i))) private_mark();",
    "album_screen.c:albums_build": "see album_screen.c:album_draw",
    "album_screen.c:textures": "see album_screen.c:album_draw",
    "album_screen.c:album_words": "see album_view.c:view_draw",
    "album_immich.c:album_imm_albums": "see album_screen.c:album_draw",
    "album_view.c:view_draw": "if (alb_from_immich(album_at(st, v->i))) private_mark();",
    "album_view.c:want": "see album_view.c:view_draw",
    "album_show.c:draw_slide": "if (alb_from_immich(it)) private_mark();",
    "album_show.c:draw_words": "if (alb_from_immich(w->it[d->i])) private_mark();",
    "album_show.c:slide_want": "see album_show.c:draw_slide",
    "album_show.c:draw_keys": "if (d->i >= 0 && alb_from_immich(w->it[d->i])) private_mark();",
    # Share Screen: its code, and the names of TVs
    "sharepanel.c:code_draw": "private_mark();",
    "shareview_screen.c:screenshare_show": "see sharepanel.c:code_draw",
    "shareview_screen.c:code_show": "see sharepanel.c:code_draw",
    "shareview_screen.c:screenshare_row_tv": "see quick_radio.c:share_state",
    "shareview_screen.c:screenshare_row_value": "private_name(g_shot_screenshare ? SHOT_TV : sharetv_name())",
    "shareview_screen.c:tv_page": "private_name(sharetv_name())",
    "shareview_screen.c:where_show": ("private_name(l->tv[i].name)", "private_name(l->tv[i].model)"),
    "shareview_screen.c:network_show": "see codepage.c:codepage_draw",
    "shareview_screen.c:op_browser_addr": "no: compares the selected interface with the handheld address",
    "shareusb.h:shareusb_address": "no: checks usb0 before the browser sender binds",
    "webway.c:webway_net_addr": "no: the address for who asks, each of whom has a place here",
    "shareview_screen.c:op_net_addr": "no: the share's own address, which only the code's page shows",
    "shareview_screen.c:op_notice": "no: that a PIN is off, with no PIN in it",
    "zystream/main.c:offer": "no: the page's own answer, in the browser",
    # nothing on the screen
    "share_screen.c:to_list": "no: a handheld's own name, a model and four hex digits, which is no secret",
    "diatompid.c:is_by_name": "no: the name of a program that runs, compared and never drawn",
    "clients.c:clients_count": "no: how many browsers",
    "syncd.c:syncd_hub_pick": "no: it goes to Syncthing",
    "syncpsp.c:back": "no: a save's own file name, put back on the card",
    "devmode_screen.c:dev_ssh_forget": "no: it wipes it",
    "devmode_screen.c:dev_cable_has_addr": "no: it compares it, and nothing shows it",
    "devmode_screen.c:dev_ssh_tick": "no: it starts SSH with it",
    "hare.c:on_request": "no: the page's own answer, in the browser",
    "hotspot.c:start": "no: it makes the network",
    "hotspot.c:ap_begin": "no: it makes the network",
    "btlook.c:btlook_now": "no: it hands the names on, to the menus' rows",
    "sync_screen.c:sync_before_game": "no: a line of the log",
    "wifi.c:wifi_join_temp_poll": "no: the address, handed on to who asked",
    "sync_screen.c:sync_before_game": "no: a line of the log",
    "main.c:main": "no: --wifi-check's lines on a terminal, and a shot's own words",
    "menu_runner.c:wifi_join_any": "no: whether there is a network",
    "report_screen.c:logs_step": "see report_screen.c:report_page",
    "testbuild_screen.c:tb_step_logs": "see testbuild_screen.c:tb_page",
    "syncgroups.c:syncgroups_merge": "no: the saved networks, merged on the card",
    "sync_screen.c:sync_shot": "no: a shot's, with names of its own",
    "album_immich.c:album_imm_waits": "no: whether they are on their way",
    "album_immich.c:album_imm_pass": "no: whether there are others",
    "immich_screen.c:immich_shot": "no: a shot's, with names of its own",
    "immich_screen.c:page_note": "no: what a check on a computer reads",
    "immich_screen.c:wifi_name": "no: it hands the name on, and nothing shows it",
    "wifi_menu.c:wifi_label": "see wifi_menu.c:wifi_build",
    "wifi_menu.c:wifi_begin_scan": "see wifi_menu.c:wifi_build",
    "wifi_menu.c:wifi_frame": "see wifi_menu.c:wifi_build",
    "xfer_screen.c:xfer_logs_gather": "no: what the log pack masks",
    "xfer_screen.c:xfer_sgdb": "no: the page's, in the browser",
    "xfer_screen.c:xs_cable_services": "no: it starts SSH with it",
    "xfer_screen.c:xs_open": "no: it keeps it for the screen",
    "xfer_screen.c:xs_tick": "no: whether the link is up, and its address for the screen",
    "xfer_screen.c:xfer_screen_way": "see xfer_screen.c:xs_page_show",
}

# How many secrets and names each function fetches that hides them one by one
# (private_name) or shows none ("no:"), where it is not one: look at what a new
# one draws before its number goes up
FETCHES = {
    "diatompid.c:is_by_name": 2,
    "immichvid.c:where": 3,                    # the request itself, not drawn
    "share_screen.c:to_list": 3,               # only a name with Share Games' prefix
    "zypernet/launcher/device.c:zn_way_net": 0,
    "zypernet/launcher/device.c:scan_take": 2,    # only a name with a match's prefix
    "multiplayer_screen.c:hot_network": 2,
    "sync_screen.c:devices_build": 2,
    "sync_screen.c:page_build": 2,
    "sync_screen.c:device_value": 2,
    "sync_screen.c:conflict_build": 2,
    "sync_screen.c:sync_before_game": 2,        # the same name twice, in the log
    "btlook.c:btlook_now": 2,
    "about_screen.c:about_refresh": 2,          # whether there is one, and the row
    "shelf_draw.c:eh_poll": 2,
    "wifi.c:wifi_join_temp_poll": 3,
    "search_page.c:search_page_show": 2,
    "video_screen.c:list_page": 0,
    "cheats_screen.c:heading_now": 2,
    "cheats_screen.c:matches": 2,
    "wifi_menu.c:wifi_build": 1,
    "menu_runner.c:wifi_key": 7,
    "sysmenu_screen.c:menu_build": 3,
    "scraper_screen.c:scp_settings": 2,
    "mesh_screen.c:own_name": 2,
    "mesh_screen.c:whose": 0,
    "mesh_screen.c:view_draw": 5,
    "mesh_screen.c:failed_words": 2,
    "mesh_screen.c:phone_stop": 2,
    "mesh_screen.c:sign_in_start": 2,
    "immich_screen.c:immich_net_question": 2,
    "immich_screen.c:immich_shot": 5,
    "mesh_screen.c:dev_name": 0,
    "mesh_screen.c:devices_draw": 3,
    "mesh_screen.c:card_build": 3,
    "mesh_screen.c:shot_network": 6,
    "mesh_screen.c:mesh_shot": 4,
    "meshd.c:meshd_address": 2,
    "zypernet/launcher/device.c:cable_ready": 1,
    "shareview_screen.c:op_browser_addr": 2,
    "shareview_screen.c:op_notice": 0,
    "shareview_screen.c:where_show": 3,         # a TV's name, and its model, looked at and shown
    "zystream/main.c:offer": 0,
    "clients.c:clients_count": 2,
    "devmode_screen.c:dev_ssh_forget": 2,
    "devmode_screen.c:dev_cable_has_addr": 2,
    "devmode_screen.c:dev_ssh_tick": 10,
    "hare.c:on_request": 0,
    "store_run.c:start": 0,
    "main.c:main": 2,
    "syncgroups.c:syncgroups_merge": 2,
    "sync_screen.c:sync_shot": 13,
    "xfer_screen.c:xfer_logs_gather": 12,
    "xfer_screen.c:xs_cable_services": 2,
    "xfer_screen.c:xs_open": 3,
    "xfer_screen.c:xs_tick": 3,
}

# A code anybody may scan: a page of the website, no way in
OPEN = {
    "about_screen.c:support_page": "the Discord's and the tip's pages",
    "codepage.c:codepage_tile": "marked by itself but for a page that says it is open, each of them here",
    "codepage.c:codepage_panel": "a page as codepage_show was given it",
    "report_screen.c:report_page": "a report's link before the logs' ticket is in it",
    "testbuild_screen.c:tb_page": "a build's tests before the logs' ticket is in the link",
    "sharepanel.c:code_draw": "Share Screen's, which has marks of its own",
    "mesh_screen.c:need_draw": "the guide's page",
    "immich_screen.c:need_draw": "the guide's page",
}
# A present: plat_present's own, after plat_overlay_present, and these
PRESENTS = {
    "device/pixel2.c:show_screen": "plat_present's",
    "device/rg35xxsp.c:show_screen": "plat_present's",
    "device/brick.c:show_scaled": "plat_present's",
    "device/brick.c:plat_present": "itself",
    "device/desk.c:compose": "plat_present's, in the host's window",
    "device/pixel2.c:plat_save_screen": "a port's loading picture",
    "device/rg35xxsp.c:plat_save_screen": "a port's loading picture",
    "device/pixel2.c:show_black": "black",
    "device/pixel2.c:soft_present": "the first home, drawn before the graphics are there: no name and no code is on it",
    "device/rg35xxsp.c:show_black": "black",
}
# An include of the header that says nothing where the header is not found
MAYBE = re.compile(r'__has_include\s*\(\s*["<][^">]*private\.h')
GATED = ("device/pixel2.c", "device/rg35xxsp.c", "device/brick.c")


def bare(text):
    """The text with its comments blank, its lines kept"""
    def blank(m):
        return re.sub(r"[^\n]", " ", m.group(0)) if m.group(0).startswith("/") else m.group(0)
    return re.sub(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|/\*.*?\*/|//[^\n]*', blank, text, flags=re.S)


def functions(text):
    """{name: (first line, body)} of a file in the launcher's style: a brace
    at a line's start opens a function and another ends it. The caller's own"""
    return dict(functions_of(text))


@functools.cache
def functions_of(text):
    out, lines, i = {}, text.split("\n"), 0
    while i < len(lines):
        if lines[i].rstrip() == "{":
            head, k = [], i - 1
            while k >= 0 and lines[k].strip() and not lines[k].startswith(("}", "#")) and not lines[k].rstrip().endswith(";"):
                head.insert(0, lines[k])
                k -= 1
            m = re.search(r"([A-Za-z_]\w*)\s*\(", " ".join(head))
            end = next((e for e in range(i, len(lines)) if lines[e].startswith("}")), len(lines) - 1)
            if m:
                name = m.group(1)
                while name in out:
                    name += "'"         # a second one, for another build
                out[name] = (i + 1, "\n".join(lines[i:end + 1]))
            i = end
        i += 1
    return out


def marks(what):
    """KNOWN's entry as [(text, times)]; [] for a see or a no"""
    if isinstance(what, str):
        return [] if what.startswith(("see ", "no: ")) else [(what, 1)]
    out = []
    for w in what:
        if isinstance(w, int):
            out[-1] = (out[-1][0], w)
        else:
            out.append((w, 1))
    return out


def counted(key):
    """A function of KNOWN whose fetches are counted: no mark hides its frame"""
    what = KNOWN.get(key, "")
    if isinstance(what, str) and what.startswith("see "):
        return False
    return all("_name(" in t for t, _ in marks(what))


@functools.cache
def fetches(f, body):
    """How many times a function of `f` fetches a secret or a name"""
    return sum(len(re.findall(r, body)) for r, home in [*SECRETS.items(), *NAMES.items(), *TYPED.items()] if f != home)


def read():
    src = {}
    for p in sorted([*(ROOT / "src").rglob("*.c"), *(ROOT / "src").rglob("*.h")]):
        name = str(p.relative_to(ROOT / "src"))
        if not name.startswith(SKIP) and name not in SKIP:
            src[name] = bare(p.read_text(encoding="utf-8", errors="replace"))
    return src


WATCH = [*((r, home, "a secret") for r, home in SECRETS.items()),
         *((r, home, "a name") for r, home in NAMES.items()),
         *((r, home, "typed text") for r, home in TYPED.items()),
         (WORDS, None, "the word over a secret"), (r"\bkb_state\s+\w+;", "keyboard.c", "a keyboard of its own")]


@functools.cache
def look_at(f, fn, line, body):
    """What is wrong in one function, as lines"""
    bad = []
    key = f"{f}:{fn.rstrip(chr(39))}"
    for rx, home, what in WATCH:
        m = re.search(rx, body)
        if m and f != home and key not in KNOWN:
            at = line + body[:m.start()].count("\n")
            bad.append(f"src/{f}:{at}: {fn} has {what} ({m.group(0)}) and no place in KNOWN")
    if re.search(r"\bqr_encode\(", body) and f not in ("hotpanel.c", "qr.c"):
        bad.append(f"src/{f}:{line}: {fn} makes a QR code past src/hotpanel.c")
    if re.search(r"\bhotpanel_code_in_open\(", body) and key not in OPEN:
        bad.append(f"src/{f}:{line}: {fn} draws a code as anybody's and is not in OPEN")
    if re.search(r"\bcodepage\b", body) and re.search(r"\.open = ", body) and key not in OPEN:
        bad.append(f"src/{f}:{line}: {fn} has a page whose code is anybody's and is not in OPEN")
    if "SDL_RenderPresent(" in body and key not in PRESENTS:
        bad.append(f"src/{f}:{line}: {fn} puts a frame on the panel past plat_present")
    return tuple(bad)


@functools.cache
def maybe(text):
    return bool(MAYBE.search(text))


def look(src, cut=None):
    """What is wrong, as lines"""
    fns = {f: cut[f] if cut and f in cut else functions_of(t) for f, t in src.items()}
    bad = [b for f, table in fns.items() for fn, (line, body) in table.items() for b in look_at(f, fn, line, body)]
    for key, what in KNOWN.items():
        f, fn = key.split(":")
        if fn not in fns.get(f, {}):
            bad.append(f"src/{f}: no {fn}, which KNOWN has")
            continue
        if isinstance(what, str) and what.startswith("see ") and not marks(KNOWN.get(what[4:], "no: ")):
            bad.append(f"KNOWN: {key} is hidden by {what[4:]}, which hides nothing")
        if counted(key) and fetches(f, fns[f][fn][1]) != FETCHES.get(key, 1):
            bad.append(f"src/{f}: {fn} fetches {fetches(f, fns[f][fn][1])} secrets or names, not "
                       f"{FETCHES.get(key, 1)} (FETCHES): is each one it shows hidden?")
        for text, times in marks(what):
            have = fns[f][fn][1].count(text)
            if have < times:
                bad.append(f"src/{f}: {fn} hides it {have} of {times} times: {text}")
    for f, text in src.items():
        if maybe(text):
            bad.append(f"src/{f}: takes private.h only where it is there: under another name every mark is off, "
                       "with no error")
    for f in ("devtools_network.c", "devtools_logs.c"):
        if not re.search(r"\.secret = true", src[f]):
            bad.append(f"src/{f}: its page is not private")
    if "private_may_show()" not in fns["platform.c"].get("plat_overlay_present", (0, ""))[1]:
        bad.append("src/platform.c: plat_overlay_present asks private_may_show no more")
    if "private_wants_frame()" not in fns["ingame_screen.c"].get("gm_resume", (0, ""))[1]:
        bad.append("src/ingame_screen.c: gm_resume goes back to the game while the capture may still be hidden")
    if "private_wants_frame()" not in fns["platform.c"].get("plat_osd_until", (0, ""))[1]:
        bad.append("src/platform.c: plat_osd_until asks private_wants_frame no more: a still screen stays hidden for seconds")
    # The menu over a port has one overlay, and it hides a port that may not be
    # seen before it draws: a second plat_set_overlay takes the first one's place
    menu = fns["main.c"].get("port_menu_main", (0, ""))[1]
    if re.findall(r"\bplat_set_overlay\((\w*)", menu) != ["port_overlay"] or "g_port_unseen = !port_seen(tag);" not in menu:
        bad.append("src/main.c: port_menu_main sets one overlay, port_overlay, and says whether the port may be seen")
    if not re.search(r"if \(g_port_unseen\) private_block\(\);\s*mk_overlay\(r\);", fns["main.c"].get("port_overlay", (0, ""))[1]):
        bad.append("src/main.c: port_overlay hides a port that may not be seen, and draws the notice")
    for f in GATED:
        body = "".join(b for _, b in fns[f].values())
        for call in ("plat_overlay_present(ren);", "plat_frame_shown();"):
            if call not in body:
                bad.append(f"src/{f}: its present does not call {call}")
    return bad


# ---- the poses ---------------------------------------------------------------
# A pose's names and codes come from src/posename.h, so that the one word that
# check-private-pictures looks for is in every one. So each text that a pose
# writes itself is in here, and is nobody's: a new one is an error until it
# goes through pose_name() or pose_code(), or is said here to be no name.
POSE = re.compile(r"(?:^|_)(?:shot|pose|fixture)s?(?:_|$)|_preview$")
# What is given to these is read or said, and not drawn
NOT_DRAWN = re.compile(r"\b(?:str(?:n?case)?n?cmp|strstr|strchr|getenv|f?printf|sscanf|fopen|_Static_assert|pose_name|pose_code|pose_ticket|shot_is)\s*\(")
# These draw nothing: they make a real screenshot's file, or say what a check found
NOT_POSES = {"window_shot", "shot_to_desktop", "mk_merge_shot", "controls_fit_ports", "controls_fit_report", "shot_corner_clear",
             "take_shot"}
NOBODYS = {    "a game, a song, a film, or one's file": """
The Path to Disaster | Hold On To Your Potatoes, We're In For A Bumpy Ride | Violated Heavens | Koma Faction's Fall
I Am Not Left Handed Either, But I Can Still Beat You | Not So Disaster | Storming The Fortress | Blazing through the Skies
Clear the second stage without losing a life. | Reach the fortress above the clouds. | Unlocked · 5 points | 74/100
Beat the Koma Faction's general in the arena on Hard, with no  | continues, no items and no help from a second player, and do it
before the timer reaches thirty seconds.\\n\\nYour score must be  | higher than the arena's own for the stage, or it does not count.
firmware.bin | Celeste | my-game.zip | Retro Racer X | Fixture (Japan) | Midgarsormr | Castlevania - Symphony of the Night | Tobu Tobu Girl | Tobu Tobu Girl.gb
Rainy Night.mp3 | Stardew Valley | Super Metroid | Super Metroid (USA) | /SNES/Super Metroid (USA) 2026-11-20 21.39.02.mp4 | Hagane: The Final Conflict
Contra (USA).zip | receiving Contra (USA).zip | PICO-8 | pico-8_0.2.7_windows.zip | pico-8_0.2.7_raspi.zip | DTOV
Mega Man 3 | Mega Man 2 | Tetris | Metal Gear | Castlevania | Tekken | Crash | Tony Hawk | Spyro
Neon Harbor | The Lowlights | Paper Satellites | Mira Vale | Slow Static | Coastline Radio | Juno Park | Afterglow Sessions
Quiet Machines | Oslo Drive | Small Hours | Singles | Live at the Pier | Sintel | Nature Walks | Tears of Steel | Big Buck Bunny
Elephants Dream | Pride and Prejudice | Jane Austen | The Time Machine | H. G. Wells
Castlevania - Symphony of the Night: Definitive Edition
Paper Boats | The Lighthouse Keeper's Daughter and the Paper Boats of the Northern Harbor
The tide is out. | - Did you hear the bell?\\n- Not from here. | The tide is out.\\nWe walk from here. | night | the
Whoever rang it wanted us to come down to the harbor before the ferry left without us.
\\xe2\\x99\\xaa Low tide, slow tide \\xe2\\x99\\xaa""",
    "a library a port asks for": "libSDL2_mixer-2.0.so.0",
    "what kind of file a browser is given": "video/mp4 | video/webm | video/quicktime",
    "a playlist or a collection, by a name the player gave it, which is shown": "Road Trip | Lo-fi Beats | Couch Co-op",
    "a system": """
SNES | NES | Game Boy | Game Boy Advance | Nintendo 64 | PlayStation | Genesis | neogeo | gba | megadrive | gbc | snes | psx | gb
genesis | gx4000 | mastersystem | nes | pcengine | amiga | arcade | atari2600 | atari7800 | atarilynx | c64 | colecovision
fbneo | gamegear | intellivision | msx | ngp | ngpc | odyssey2 | pokemini | scummvm | sega32x | segacd | sg1000
supervision | vectrex | virtualboy | wonderswan | SFC | GB | Game Boy Color | GBC | GBA | NDS | MD | PS1 | N64 | PC Engine | PCE | GENESIS
Neo Geo Pocket Color | NGPC | Arcade | ARCADE | PSP | Nintendo DS | Super Nintendo | Sega CD | TurboGrafx-16 | Dreamcast""",
    "a service or a catalog everybody has": "Open Road - Demo Library | ScreenScraper | SteamGridDB | Meshnet",
    "the two handhelds of a Link Cable, by the names it gives them, which are shown": "7F2A | 0C11 | B3E4 | 91D0 | R36H Pro Max | Pixel\\xc2\\xa0 | 2 0C11",
    "what Share Games sends, by its name on the card, which is shown": """
Lumen Drift | Moss Knight | Moss Knight.gba | Ember Vale | Sky Tide | Harbor Lights | Cave Runner | Pocket Comet | Tin Rocket
Trip | notes.txt | Manuals | Albums | old.sh | scph5501.bin | pico8_64 | received | roms/Game Boy Advance""",
    "an app of the store": "Files",
    "why a port kept no save, by its code": "full | no %.32s",
    "every handheld's own address": "zyperos.local | ssh root@zyperos.local | zyperos.local/play | /play | %s.local",
    "an address the launcher reads, found by its form, or the front of one": """
http://192.168.1.20:2283 | http://100.101.102.103:2283 | https://%s""",
    "what a server gives its things for the launcher alone": """
00000000-0000-4000-8000-00000000000%d | 10000000-0000-4000-8000-00000000000%d | /nonexistent | new here""",
    "a Board Test's: its name, what it says and asks, the answers it gives, its keys and its script": """
Which Light Is Which | K36 Sticks | Rumble Motor | Panel Timing | Headphone Switch | speaker.test
fits | other | old | new | ended | damaged | light-1 | light-2 | light-3 | light-4 | light-5 | light-%d
Red | Blue | Green | Another Color | Nothing | Blinking | Not Sure
It turns 5 lights on, one at a time, and asks what you see. | Look at the light under the screen. | Which color is lit?
Look at the front of the handheld, under the screen and beside the buttons. Which color is lit now?
test() {\\n | \\tfor n in 1 2 3 4 5; do\\n | \\t\\tstep $n 5 \\"Look at the light under the screen.\\"\\n
\\t\\tline_on LED$n || continue\\n
\\t\\tuntil ask light-$n \\"Which color is lit?\\" Red Blue Green \\"Another Color\\" Nothing; do\\n
\\t\\t\\tline_off LED$n; sleep 1; line_on LED$n\\n | \\t\\tdone\\n | \\t\\tline_off LED$n\\n | \\tdone\\n
undo() { lines_release; }\\n""",
    "an address that nobody has, which an empty field shows as an example": "photos.example.com",
    "a time that a shot's clock shows": """
10:08""",
    "a count or a size": """
883 MB | 19796 left today | 1 joined | 1 connected | 1 signed in | found:%d | result:%d,%d,%d | 1.1.2-rc.3 | 1.144.1
85 -5 4100 wall 1 1 | 100 -5 4290 wall 1 1 | 92 1480 4150 wall 1 | 62 1480 4120 wall 1""",
    "a button, a page or a state, by the word the code has for it": """
MP4 | SELECT | SELECT+%s | SELECT+R2 | SELECT+L1 | PIN | Wi-Fi password | Storage | Controls | Ports | (none) | selected | eject-first | works | refused | port
MENU | installing | no-room | not-port | there | need-pm | idle | in | out | both | closing | finish | gone | paused | shot | design | light | all | page | library | main | card2 | hotkeys
sending | sending-items | receiving | offer-more | offer-port-long | no %.32s | full
screenshot | launcher_shader | dpad | select | start | menu | volup | voldn | power | l1 | r1 | l2 | r2 | f1 | f2 | l3 | r3
home | rest | menu-dot-low | menu-dot-middle | menu-dot-high | us | jp | eu | kr | au | wor | br | av1 | prores
windows | android | linux | macos | ios | America/New_York | America/Sao_Paulo | America/Bahia_Banderas | Pacific/Honolulu
Africa/Johannesburg""",
    "an app that nobody made, and what it says it asks for": """
Dice Tray | Page Turner | Books | Block Drop | Lap Timer | Moss Quest
So the falling blocks shake the handheld when a line clears.
To copy, move and rename the files in every folder you have.
They show how far a long copy has come, from red up to green | When a line clears | They count your lines
To post your best score | To copy your files | To fetch a cover for a book you name""",
    "why a picture of the store is not read, in the log": """
no plain file | over a picture's size | no PNG | no memory | it does not read | IHDR | a size no picture of an app has
not the size its header says""",
    "an order of Album's Library, and a song its slideshow plays, by the word the code has for it": "newest | oldest | game | system | largest | fav",
    "where a video of a server's is while it plays, which no screen shows": ".far/1",
    "a tab of the store and what it stands at, by the word the code has for it": """
games | apps | tools | installed | loading | offline | nostore | needs-system | failed | none-yet | closed""",
    "a file, a folder or a card of the launcher's own": """
%s/coreopts-show.cfg | design-%s | shots\\t%s\\n | c0.png | now.png | c%d.png | snap.png | %s.part | %s.jpg | %s.png | %s.dtov | shader.%s
tools/fixtures/screenshot.png | SCREENSHOTS.png | Screenshots/Nintendo 64 | Screenshots/SNES | Screenshots/PlayStation
%s/badges | %s/fixture.set | /nonexistent/fixture.set | none%d | %s.mp4 | roms/psx | roms/psp | roms/dreamcast | roms/nds | roms/n64
roms/snes | roms/gba
%s %04d-%02d-%02d %02d.%02d.%02d.png | /mnt/SDCARD2/roms | roms | TF2 | exFAT | exfat | 1A2B-3C4D
zyperos-states | folder path missing | insufficient space in folder | current 12.3 MB < required 64 MB
insufficient space on disk for database (/mnt/SDCARD/.userdata/pixel2/sync/index-v2): """,
}
# Shown on purpose in one file alone: everywhere else the same words are a person's handheld
SHOWN_IN = {
    "share_screen.c": {"Brick 0C11", "Pixel 2 7F2A", "R36S 1A2B"},  # the handhelds of Share Games
    # Fictional game titles. Room numbers and connection details use posename.h.
    "multiplayer_screen.c": {"Sky Racers", "River Run", "Pocket Rally", "Star Quest", "River Run and the Lost Lighthouse: Special Edition"},
}
NOBODYS = {w.strip(): why for why, lines in NOBODYS.items() for line in lines.strip("\n").split("\n") for w in line.split(" | ")}


def said(body):
    """[(offset, text)] of the texts in a pose's code that it may draw"""
    text = re.compile(r'"(?:[^"\\]|\\.)*"')
    keep, i = body, 0
    # The kinds a pose is asked for by, in a table: { "wait", MP_WAIT }
    keep = re.sub(r'\{\s*"[\w-]+",(?=\s*[A-Z]\w+)', lambda m: " " * len(m[0]), keep)
    while m := NOT_DRAWN.search(keep, i):
        depth, i = 1, m.end()
        while depth and i < len(keep):
            q = text.match(keep, i)
            c = keep[i]
            depth += (c == "(") - (c == ")") if not q else 0
            i = q.end() if q else i + 1
        keep = keep[:m.start()] + " " * (i - m.start()) + keep[i:]
    for m in text.finditer(keep):
        s = m[0][1:-1]
        if re.search(r"\w{2}", re.sub(r"%[-+0-9.*lz]*[a-zA-Z%]|\\x[0-9a-f]{2}|\\.", "", s)):
            yield m.start(), s


def pose_bodies():
    """{file: {function: (line, its code)}} of what draws poses, with what a
    file sets for them before anything runs"""
    out = {}
    for p in sorted((ROOT / "src").rglob("*.c")):
        f = str(p.relative_to(ROOT / "src"))
        if f.startswith(("i18n_", "third_party/")):
            continue
        t = bare(p.read_text(encoding="utf-8", errors="replace"))
        fns = {n: v for n, v in functions(t).items() if n not in NOT_POSES and (f == "shots.c" or POSE.search(n.rstrip("'")))}
        for m in re.finditer(r"^(?:static )?(?:const )*char [^\n(]*shot[^\n(]*=[^\n]*", t, flags=re.M):
            fns[f"line {t[:m.start()].count(chr(10)) + 1}"] = (t[:m.start()].count("\n") + 1, m[0])
        if f == "main.c":
            # what the flags of a pose set: v->url = "...", shot_x = "...", g_shot_x = "..."
            for m in re.finditer(r'^[^\n]*(?:\bv->\w+|\b(?:g_)?shot_\w+)\s*=[^=\n][^\n]*"[^\n]*', t, flags=re.M):
                fns[f"line {t[:m.start()].count(chr(10)) + 1}"] = (t[:m.start()].count("\n") + 1, m[0])
        if fns:
            out[f] = fns
    return out


def own_names(poses):
    """The texts a pose writes past src/posename.h that NOBODYS does not have, as lines"""
    ids = set(re.findall(r'#define SHOT_\w+\s+"([A-Z0-9-]+)"', (ROOT / "src/syncd.c").read_text()))    # looked for by their first seven
    return [f"src/{f}:{line + body[:at].count(chr(10))}: {fn} writes \"{s}\" itself: a name or a code of a person's "
            f"comes from src/posename.h, and anything else is in NOBODYS"
            for f, fns in poses.items() for fn, (line, body) in fns.items() for at, s in said(body)
            if s.strip() not in NOBODYS and s not in ids and s not in SHOWN_IN.get(f, ())]


def main():
    src = read()
    poses = pose_bodies()
    bad = look(src) + own_names(poses)
    if bad:
        print("\n".join("  " + b for b in bad))
        print(f"  FAIL check-private: {len(bad)} (src/private.h says how a screen hides what it has)")
        return 1
    tried = missed = 0
    for key, what in KNOWN.items():
        f, fn = key.split(":")
        for text, _ in marks(what):
            table = functions(src[f])
            line, body = table[fn]
            table[fn] = (line, body.replace(text, "", 1))
            tried += 1
            if not look(src, {f: table}):
                missed += 1
                print(f"  {key}: without its mark ({text}) nothing fails")
    where = '#if __has_include("../private.h")\n#include "../private.h"\n#endif\n'
    if not look(dict(src, **{"zz.h": where})):
        missed += 1
        print("  a header that takes private.h only where it is there: nothing fails")
    more = 0
    for key in filter(counted, KNOWN):
        f, fn = key.split(":")
        table = functions(src[f])
        line, body = table[fn]
        table[fn] = (line, body + "\nwhose(v);")
        more += 1
        if not look(src, {f: table}):
            missed += 1
            print(f"  {key}: with one name more nothing fails")
    for f in ("devtools_network.c", "devtools_logs.c"):
        tried += 1
        if not look({**src, f: src[f].replace(".secret = true", "")}):
            missed += 1
            print(f"  {f}: without its mark nothing fails")
    # The menu over a port, with a second overlay after the one that hides, and with that one's mark gone
    table = functions(src["main.c"])
    for fn, was, now in (("port_menu_main", "plat_set_overlay(port_overlay);", "plat_set_overlay(port_overlay);\n\tplat_set_overlay(mk_overlay);"),
                         ("port_overlay", "if (g_port_unseen) private_block();", "")):
        line, body = table[fn]
        tried += 1
        if was not in body or not look(src, {"main.c": {**table, fn: (line, body.replace(was, now))}}):
            missed += 1
            print(f"  main.c:{fn}: with {now or 'no mark'!r} nothing fails")
    given = 0
    for f, fns in poses.items():
        for fn, (line, body) in fns.items():
            for m in re.finditer(r'pose_(?:name|code|ticket)\((?=(?:[^()";]|\([^()]*\))*")', body):
                past = body[:m.start()] + "(" + body[m.end():]
                given += 1
                if len(own_names({f: {fn: (line, past)}})) <= len(own_names({f: {fn: (line, body)}})):
                    missed += 1
                    print(f"  src/{f}: {fn}: a name past src/posename.h and nothing fails: {body[m.start():m.end() + 30]}")
    if missed:
        print(f"  FAIL check-private: {missed} of {tried + more + given} changes can go unseen")
        return 1
    print(f"  ok check-private: {len(KNOWN)} places known, each of {tried} marks missed when it is taken out, "
          f"one name more seen in each of {more}, and each of the {given} names and codes that poses show "
          f"missed when it is written past src/posename.h")
    return 0


if __name__ == "__main__":
    sys.exit(main())
