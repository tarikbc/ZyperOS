#!/usr/bin/env python3
"""A button is one thing on every screen (DESIGN.md 11.4, "What each button
is, on every screen"): X is Details, Y the screen's one second action, and
Favorite, Forget, Remove, Delete and Sign Out are rows and never a button, but
for Y on a game's details and an app's, which is Favorite too and is named at
their foot.

READS lists every function of the launcher that reads X or Y, with what the
button does there; HINT_X every word a hint by X says. A function that is not
in it, or a word that is not, fails: a new screen says here which of the
rule's things its X and Y are. An entry whose code is gone fails too, so the
table stays the launcher's. OWED may only get shorter.

SELECT is one function's, page_select (src/mp4_screen.c): every function that
takes the pad's input asks it, or is in STAYS with why SELECT waits there.
What it opens is the door's (src/sheetdoor.h), and DESIGN.md's table and the
guide's say the form main.c gives that door (FORMS).
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# What X and Y may be. The rule's own, then each exception of DESIGN.md's
# second table with the functions it holds for, by name: a new one is a change
# to the rule, made here and in that table together.
RULE = {
    "X": {"details", "close", "nothing"},
    "Y": {"second", "nothing"},
}
EXCEPT = {
    # The pad types, and a digit pad has no layers to turn
    "types": {"src/keyboard.c:kb_prompt_digits", "src/keyboard.c:kb_prompt_fields"},
    # A lesson takes the button it teaches
    "lesson": {"src/tour.c:tour_key_of", "src/tour.c:tour_part_of", "src/tour_screen.c:sticks_frame"},
    # Quit, from any row and page of the menu over a game, and MP4's MENU
    "quit": {
        "src/ingame_screen.c:gm_key",           # the in-game menu, every tab
        "src/ingame_screen.c:gm_multiplayer_take",  # a join leaves X its Quit
        "src/cheats_screen.c:on_key",           # its Cheats
        "src/coreopts_page.c:cop_key",          # its Core Settings
        "src/multiplayer_screen.c:hub",         # its Multiplayer
        "src/multiplayer_local.c:held_match",   # the match held for the other handheld
        "src/linked_screen.c:held",             # a Game Boy's, the same
        "src/linked_screen.c:lost_ask",         # the other one gone
        "src/shareview_screen.c:pass_begin",    # its Share Screen
        "src/sysmenu_screen.c:sysmenu_key",     # MP4's MENU
    },
    # A player's transport: the play mode, the speed, a video's Fit and Fill
    "player": {"src/nowplaying_screen.c:mp4_now_screen_run"},
    # No key of a screen's: the pad's own table, a walk's or a shot's key by name
    "names": {"src/ctltab_screen.c:a table", "src/outpad.c:a table", "src/dl_screen.c:dl_test", "src/main.c:main",
              "src/scraper_screen.c:scp_test"},
    # Zyper's bubble after a restart waits over the home for one key, the report
    "report": {"src/main.c:restart_said_keys"},
    # A game's details, on every shelf, Search and Storage, and an app's, on its
    # shelf, Favorites and its store page: Y is their Favorite row
    "favorite": {"src/gameinfo_screen.c:info_key", "src/apps_screen.c:details_key"},
    # The second answer of a question: both buttons give it
    "both": {"src/ctltab_screen.c:pick_key"},
}

READS = {
    "src/apps_screen.c:apps_keys": {"X": "details", "Y": "nothing"},          # an app has nothing to start over from
    "src/apps_screen.c:details_key": {"X": "close", "Y": "favorite"},
    "src/album_screen.c:album_keys": {"X": "nothing", "Y": "second"},         # X: with no picture under it; Sort
    "src/album_screen.c:several_keys": {"X": "details", "Y": "nothing"},      # what can be done to them all
    "src/album_show.c:album_show": {"X": "details"},                          # its music, its time, its order
    "src/album_screen.c:picture_keys": {"X": "details"},
    "src/album_view.c:view_keys": {"X": "details", "Y": "nothing"},
    "src/lidrun.c:lid_covered_key": {"X": "nothing", "Y": "nothing"},         # any press under a shut lid
    "src/immich_screen.c:page_keys": {"X": "nothing", "Y": "second"},         # What You Need
    "src/boardtest_screen.c:read_page": {"X": "nothing", "Y": "nothing"},     # both deny
    "src/boardtest_screen.c:run_keys": {"Y": "second"},                       # Again
    "src/bt_screen.c:bt_screen": {"X": "details", "Y": "second"},             # Search
    "src/cheats_screen.c:on_key": {"X": "quit", "Y": "second"},               # Search
    "src/clip_screen.c:menu_over": {"X": "close"},                            # what X on the clip opened
    "src/coreopts_page.c:cop_key": {"X": "quit"},
    "src/ctltab_screen.c:a table": {"X": "names", "Y": "names"},
    "src/outpad.c:a table": {"X": "names", "Y": "names"},    # a USB pad's buttons, by the launcher's own
    "src/ctltab_screen.c:page_key": {"X": "nothing"},
    "src/ctltab_screen.c:pick_key": {"Y": "both"},
    "src/devtools_screen.c:pages_run": {"Y": "second"},                       # Snapshot
    "src/dl_screen.c:dl_page": {"Y": "second"},                               # Stop
    "src/dl_screen.c:dl_test": {"X": "names", "Y": "names"},
    "src/dl_screen.c:hub_keys": {"Y": "second"},                              # Systems
    "src/dl_screen.c:kind_keys": {"Y": "second"},                             # Systems
    "src/dl_screen.c:systems_keys": {"X": "details", "Y": "second"},          # the system's games
    "src/gameinfo_screen.c:info_key": {"X": "close", "Y": "favorite"},
    "src/ingame_screen.c:gm_key": {"X": "quit"},
    "src/ingame_screen.c:gm_multiplayer_take": {"X": "quit"},   # a join leaves X its Quit
    "src/ingame_screen.c:synopsis_screen": {"X": "close"},
    "src/keyboard.c:kb_prompt_digits": {"X": "types", "Y": "types"},
    "src/keyboard.c:kb_prompt_fields": {"X": "types", "Y": "types"},
    "src/linked_screen.c:held": {"X": "quit"},
    "src/linked_screen.c:lost_ask": {"X": "quit"},
    "src/main.c:main": {"X": "names", "Y": "names"},
    "src/main.c:restart_said_keys": {"X": "report"},
    "src/menu_runner.c:wifi_key": {"X": "details", "Y": "second"},            # Rescan
    "src/mesh_screen.c:card_key": {"X": "close"},
    "src/mesh_screen.c:pressed": {"X": "details", "Y": "second"},             # Type the Code
    "src/morelist.c:more_key": {"X": "close"},
    "src/mpage.c:bottom_menu_run": {"X": "close"},
    "src/mpage.c:mpage_run": {"X": "details", "Y": "second"},                 # the page's own, or deny
    "src/multiplayer_local.c:held_match": {"X": "quit"},                      # ends the match
    "src/multiplayer_screen.c:hub": {"X": "quit"},                            # over a game only
    "src/multiplayer_screen.c:code_keys": {"Y": "second"},                    # the address by name or by number
    "src/nowplaying_screen.c:keys_more": {"X": "details"},                    # Lock Screen
    "src/nowplaying_screen.c:lockmore_key": {"X": "details"},                 # closes it
    "src/nowplaying_screen.c:mp4_now_screen_run": {"X": "details", "Y": "player"},
    "src/quick.c:keys": {"X": "details", "Y": "second"},                      # Play and Pause
    "src/powerscreens.c:charging_run": {"Y": "second"},                       # Charge to 100%
    "src/radl_screen.c:rdl_page": {"Y": "second"},                            # Account, Stop
    "src/report_screen.c:code_screen": {"X": "details", "Y": "second"},       # What It Sends; Wi-Fi
    "src/report_screen.c:sends_screen": {"X": "close"},
    "src/scraper_screen.c:scp_page": {"X": "owed", "Y": "second"},            # Systems, Stop
    "src/scraper_screen.c:scp_test": {"X": "names", "Y": "names"},
    "src/share_screen.c:details_key": {"X": "close"},
    "src/share_screen.c:page_input_guarded": {"X": "details", "Y": "nothing"},
    "src/share_screen.c:share_pick_keys": {"Y": "second"},    # picks the game
    "src/shelf_draw.c:add_page": {"X": "nothing", "Y": "second"},            # the same, X only sounds its no
    "src/shelf_draw.c:empty_keys": {"Y": "second"},                           # Wi-Fi File Transfer
    "src/search_page.c:search_page_run": {"X": "details", "Y": "second"},        # From the Start
    "src/shelf_keys.c:shelf_move": {"X": "nothing", "Y": "nothing"},          # the jump's letter goes
    "src/shelf_keys.c:update_games": {"X": "details", "Y": "second"},         # From the Start
    "src/stats_screen.c:stats_screen": {"Y": "second"},                       # By Game, By System
    "src/store_page.c:store_page_run": {"X": "details", "Y": "nothing"},      # an app on the card
    "src/store_screen.c:front_run": {"X": "details", "Y": "nothing"},         # the same, on the list
    "src/store_screen.c:store_closed_run": {"X": "nothing", "Y": "nothing"},  # deny
    "src/shareview_screen.c:pass_begin": {"X": "quit", "Y": "nothing"},
    "src/shareview_screen.c:screenshare_screen": {"Y": "second"},             # Hotspot and viewer codes
    "src/stickcal_screen.c:measure": {"Y": "second"},                         # Skip Stick
    "src/stickcal_screen.c:try_it": {"Y": "second"},                          # the gains before
    "src/storage_screen.c:storage_screen": {"X": "details", "Y": "second"},      # the list's order
    "src/sync_screen.c:page_input": {"Y": "second"},                          # Show Code
    "src/sysmenu_screen.c:sysmenu_key": {"X": "quit"},
    "src/tour.c:tour_key_of": {"X": "lesson", "Y": "lesson"},
    "src/tour.c:tour_part_of": {"X": "lesson", "Y": "lesson"},
    "src/tour_screen.c:sticks_frame": {"Y": "lesson"},
    "src/update_screen.c:update_screen_body": {"Y": "second"},                # Roll Back, Cancel
    "src/video_player.c:vsubs_key": {"X": "close"},                           # what X or Up opened
}

# Where SELECT opens nothing, each kind a row of DESIGN.md's second table: a
# new one is a change to the rule, made here and in that table together.
STAYS = {
    # Waits for its answer, and SELECT is none
    "question": {
        "src/ingame_screen.c:slot_strip", "src/linked_screen.c:lost_ask", "src/main.c:confirm_ask_ex",
        "src/main.c:pick_launch", "src/scraper_screen.c:scp_ask", "src/usbcable_screen.c:usb_cable_ask",
        "src/usbdrive_screen.c:usb_power_ask", "src/xfer_screen.c:xs_ask",
        "src/xfer_screen.c:xs_before_game",
    },
    # The keyboard: the pad types
    "types": {"src/keyboard.c:kb_prompt_digits", "src/keyboard.c:kb_prompt_fields"},
    # A Board Test is on: it has the lights and the sound the sheet changes
    "test": {"src/boardtest_screen.c:run_screen"},
    # A short wait, which goes by itself or by B
    "wait": {
        "src/immich_screen.c:disconnect", "src/main.c:panel_leave_run", "src/menu_runner.c:wifi_join_saved",
        "src/menu_runner.c:wifi_fresh", "src/ingame_screen.c:port_work_draw", "src/ingame_screen.c:port_why",
        "src/store_screen.c:store_list_reload", "src/store_screen.c:store_stopped_ask",
        "src/mp4_screen.c:album_art", "src/music_screen.c:lyrics_get", "src/shelf_draw.c:empty_cheer",
        "src/signin_screen.c:sgdb_wait", "src/syncstart.c:sync_start_wait", "src/sync_screen.c:sync_state_from",
    },
    # Two handhelds wait for each other
    "pair": {
        "src/multiplayer_local.c:held_match", "src/linked_screen.c:held",
        "src/multiplayer_screen.c:input",
        "src/sync_screen.c:away_page",
        "src/sync_screen.c:handheld_page", "src/sync_screen.c:hub_wait_page", "src/sync_screen.c:incoming_page",
        "src/sync_screen.c:page_end", "src/sync_screen.c:page_input",
        "src/share_screen.c:asking_page", "src/share_screen.c:own_join", "src/share_screen.c:page_input_guarded",
        "src/share_screen.c:progress_page", "src/share_screen.c:recv_page", "src/share_screen.c:recv_wait",
        "src/share_screen.c:share_before_game", "src/share_screen.c:share_row_open", "src/share_screen.c:still_ask",
    },
    # Share Screen: its list looks for TVs only while it is up, and its pages say
    # themselves how a share starts and ends
    "share": {"src/shareview_screen.c:pass_begin"},
    # Cover and Video: MP4 would take the network from its search
    "network": {"src/media_screen.c:media_run", "src/media_screen.c:media_watch"},
    # The pad, the sticks or the display is what the screen is about
    "pad": {
        "src/albumkeys_screen.c:wait_key",
        "src/devtools_buttons.c:run", "src/devtools_display.c:run", "src/devtools_screen.c:pages_run",
        "src/hotkeys_screen.c:capture", "src/hotkeys_screen.c:capture_menu", "src/stickcal_screen.c:measure",
        "src/stickcal_screen.c:try_it",
    },
    # A clip that Diatom holds paused: no game of the sheet's, and not the home
    "clip": {"src/clip_screen.c:menu_over", "src/clip_screen.c:played_over"},
    # A lesson takes the button it teaches
    "lesson": {"src/tour_screen.c:tour_run"},
    # Quick Settings itself: SELECT closes it
    "sheet": {"src/quick.c:quick_open"},
    # Locked, the lid shut, charging or the battery empty
    "dark": {
        "src/ingame_screen.c:game_lid", "src/menukeys_screen.c:lock_run", "src/powerscreens.c:charging_run",
        "src/powerscreens.c:chg_send_off_check", "src/powerscreens.c:lowbatt_gate",
    },
    # A page of the menu over a game that ends the game itself at POWER
    "game": {"src/ingame_screen.c:controls_pages"},
    # What takes the input for MP4's screens: each of them asks (mp4_quick)
    "mp4": {"src/nowplaying_screen.c:mp4_input"},
}
# The input taken, and SELECT asked: page_select, or search_page's or MP4's own
# around it
POLLS = re.compile(r"\b(plat_input_poll|page_input|mp4_input)\s*\(")
SELECTS = re.compile(r"\b(page_select|select_over|mp4_quick)\s*\(")
SELECT_STAYS = re.compile(r"\.stay\s*=\s*true\b")
# ...and who reads its press: the one function, what its page is held for
# first, MP4's input, where it is pressed as it is let go, a press of any
# button that wakes the Video view's band, a password's own (the keyboard's
# dots shown), and Share Screen's deny
SELECT_READ = re.compile(r"\bpressed\[IN_SELECT\]")
SELECT_READERS = {"src/sheetdoor.c:select_now", "src/quick.c:keys", "src/search_page.c:search_page_run", "src/shelf_keys.c:shelf_move",
                  "src/nowplaying_screen.c:mp4_input", "src/keyboard.c:kb_prompt_fields", "src/shareview_screen.c:pass_begin"}

# A press read where a button is only a name: main() is long, and a key of its
# own would hide behind the walk's table
PRESSED = {k: re.compile(r"\bpressed\[IN_%s\]" % k) for k in "XY"}

# Not the rule yet, each with why. No new ones.
OWED = {
    "src/scraper_screen.c:scp_page X": "Videos For on a page nothing opens",
}

# Files that name X and Y as the pad's and not as a screen's keys: the input
# itself, what each handheld has, what a game's buttons give, hotkeys, desk mode
PAD = re.compile(r"^src/(inmodel|inengine|inbutton|platform\w*|profile|controls|ctltab|remap\w*|hotkeys\w*|hkstore|"
                 r"menubutton|menukeys\w*|devtools_buttons|lstick|pico8|p8pad|portdoc|device/.*|ds/button)\.c$")

# What a hint by X says
HINT_X = {
    "S_GAMES_DETAILS", "S_REPORT_WHAT",
    "S_GAMEMENU_QUIT",      # over a game
    "S_MP4_HINT_LOCK",      # a player's
    "S_CONTROLS_DETAILS", "S_CONTROLS_LOCK",   # the Controls pages' rows for the two
    "S_CONTROLS_PM_FILTERS",                   # PortMaster's own keys, as its program has them
}
# DESIGN.md 11.4: these MP4 shortcuts name the page X opens. No other
# screen inherits their labels.
MP4_X_PAGES = {
    "src/mp4home_screen.c": {"S_MP4_EPISODES", "S_MP4_CHAPTERS", "S_MP4_UP_NEXT", "S_MP4_VID_CONTINUE"},
    "src/video_screen.c": {"S_MP4_FOLDER_TYPE"},
    "src/mp4browse.c": {"S_MP4_HINT_PLAY", "S_MP4_UP_NEXT"},
}
# A game that rewinds has no Details: its X saves a clip, and the foot says so
# (DESIGN.md, "X is at the foot of a rewind"). No other screen has this label.
REWIND_X = {"src/clipcontrols.c": {"S_SPEED_G_CLIP"}}
# ...and what no hint but A's does: these are rows
ROWS_ONLY = re.compile(r"S_\w*(FAVORITE|FORGET|UNPAIR|DELETE|REMOVE|SIGN_OUT)\w*")
# ...but Y's at the foot of a game's details and an app's (gi_foot), which has to be there
FOOT_Y = ("src/game_menu.c", "Y", "S_CONTROLS_FAVORITE")

HINT = re.compile(r'(?:\{\s*|legend2\(|,\s*|\.key\s*=\s*)"(X|Y|START|SELECT)"\s*[,;]([^{}]*)')


def bare(text, strings=False):
    """`text` with its comments blank (and its strings), its lines kept."""
    def blank(m):
        s = m.group(0)
        if s[0] == "/" or strings:
            return re.sub(r"[^\n]", " ", s)
        return s
    return re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', blank, text, flags=re.S)


def reads(text):
    """{function: the buttons of X and Y it names}"""
    out, depth, name, inside = {}, 0, None, None
    for line in bare(text, True).split("\n"):
        if line.startswith("#"):
            continue
        if depth == 0:
            m = re.match(r"[A-Za-z_][\w\s\*]*?\b([A-Za-z_]\w*)\s*\(", line)
            if m:
                name = m.group(1)
        for t in re.finditer(r"[{}]|\bIN_([XY])\b", line):
            if t.group(0) == "{":
                if depth == 0:
                    inside = name
                depth += 1
            elif t.group(0) == "}":
                depth -= 1
                if depth == 0:
                    name = None
            elif depth:
                out.setdefault(inside or "a table", set()).add(t.group(1))
    return out


def bodies(text):
    """{function: its body}, comments and strings blank"""
    out = {}
    for m in re.finditer(r"^[A-Za-z_][^\n;#]*?\b([A-Za-z_]\w*)\s*\([^;{}]*\)\s*\n\{\n(.*?)^\}", bare(text, True), re.S | re.M):
        out[m.group(1)] = m.group(2)
    return out


# X is Details, and the question comes after a row of it: a function whose X is
# Details and that asks opens Details too (sends_screen is Report a Bug's: what
# the report holds)
ASKS = re.compile(r"\b(confirm_ask|\w+_asked)\s*\(")
OPENS = re.compile(r"\b(\w*more\w*|sends_screen)\s*\(")


def hold(files, table=READS, owed=OWED):
    """What breaks the rule in `files` ({path: text}), a line each."""
    bad, seen, named = [], set(), False
    for path, text in sorted(files.items()):
        if not PAD.match(path):
            body = bodies(text)
            for fn, keys in sorted(reads(text).items()):
                at = "%s:%s" % (path, fn)
                for k in sorted(keys):
                    what = table.get(at, {}).get(k)
                    seen.add((at, k))
                    if what is None:
                        bad.append("%s reads %s and is not in READS: %s" % (at, k, (
                            "X is Details, the details of what is under the cursor" if k == "X" else
                            "Y is the screen's one second action")))
                    elif what == "owed":
                        if "%s %s" % (at, k) not in owed:
                            bad.append("%s: %s is owed with no reason in OWED" % (at, k))
                    elif what in EXCEPT:
                        if at not in EXCEPT[what]:
                            bad.append('%s: %s is "%s", which is only for %s'
                                       % (at, k, what, ", ".join(sorted(EXCEPT[what]))))
                        elif what == "names" and PRESSED[k].search(body.get(fn, "")):
                            bad.append("%s names %s and reads its press: a function of its own, in READS" % (at, k))
                    elif what == "details" and ASKS.search(body.get(fn, "")) and not OPENS.search(body[fn]):
                        bad.append("%s: X asks its question with no Details before it" % at)
                    elif what not in RULE[k]:
                        bad.append('%s: %s cannot be "%s"' % (at, k, what))
        for m in HINT.finditer(bare(text)):
            ids = re.findall(r"\bS_[A-Z0-9_]+\b", m.group(2))
            for i in ids:
                if m.group(1) == "X" and i not in HINT_X and i not in MP4_X_PAGES.get(path, ()) \
                        and i not in REWIND_X.get(path, ()):
                    bad.append("%s: X says %s: X is Details (HINT_X)" % (path, i))
                if (path, m.group(1), i) == FOOT_Y:
                    named = True
                elif ROWS_ONLY.fullmatch(i):
                    bad.append("%s: %s says %s, which is a row of Details" % (path, m.group(1), i))
    if not named:
        bad.append("%s: no hint says %s is %s on a game's details" % FOOT_Y)
    for at in sorted(EXCEPT["favorite"]):
        if "gi_foot(" not in files[at.split(":")[0]]:
            bad.append("%s: Y is Favorite and no foot says so (gi_foot)" % at)
    for at, keys in sorted(table.items()):
        for k in sorted(keys):
            if (at, k) not in seen:
                bad.append("%s no longer reads %s: take it out of READS" % (at, k))
    for what, places in sorted(EXCEPT.items()):
        for at in sorted(places):
            if what not in table.get(at, {}).values():
                bad.append('%s is not "%s" any more: take it out of EXCEPT' % (at, what))
    for o in sorted(owed):
        at, k = o.rsplit(" ", 1)
        if table.get(at, {}).get(k) != "owed":
            bad.append("%s is not owed any more: take it out of OWED" % o)
    return bad


# What SELECT is, by the door main.c gives the sheet: none, over the home and
# the pages alone, or over a paused game too. A row's beginning in DESIGN.md
# 11.4's table, and in the guide's.
FORMS = {
    None: ("| SELECT | MP4 |", "| **SELECT** | MP4,"),
    "false": ("| SELECT | **Quick Settings** (11.99); in a game's menu MP4",
              "| **SELECT** | [Quick Settings](#quick-settings), and MP4 in the in-game menu"),
    "true": ("| SELECT | **Quick Settings** (11.99), in a game's menu too",
             "| **SELECT** | [Quick Settings](#quick-settings), from anywhere but a running game - the in-game menu included"),
}
DOOR = re.compile(r"^\tsheet_door\(\w+, (true|false)\);", re.M)


def hold_form(main_c, design, guide):
    """Where the two tables do not say the door's form, a line each."""
    m = DOOR.search(main_c)
    rows = FORMS[m.group(1) if m else None]
    return ["%s: SELECT's row is not the door's form (%s)" % (at, row)
            for at, text, row in (("design/DESIGN.md", design, rows[0]), ("docs/guide.md", guide, rows[1]))
            if not any(line.startswith(row) for line in text.splitlines())]


def hold_sheet(files):
    """X on Quick Settings: a tile's page comes from quick_page_of alone,
    which says whether it may open over a game (src/quick.h)."""
    return ["%s reads a tile's details past quick_page_of" % p for p, text in sorted(files.items())
            if p.startswith("src/quick") and re.search(r"(?:->|\w\.)details\b(?!\s*=)", text)]


def hold_select(files, stays=STAYS):
    """Where SELECT is not page_select's in `files`, a line each."""
    bad, polls, readers = [], set(), set()
    kind = {at: what for what, places in stays.items() for at in places}
    for path, text in sorted(files.items()):
        if PAD.match(path) and "devtools" not in path and "_screen" not in path:
            continue
        for fn, body in sorted(bodies(text).items()):
            at = "%s:%s" % (path, fn)
            if SELECT_READ.search(body):
                readers.add(at)
                if at not in SELECT_READERS:
                    bad.append("%s reads SELECT's press: page_select says what it opens" % at)
            if not POLLS.search(body):
                continue
            polls.add(at)
            opens = SELECTS.search(body) and not SELECT_STAYS.search(body)
            if opens and at in kind:
                bad.append('%s asks page_select: take it out of STAYS ("%s")' % (at, kind[at]))
            elif not opens and at not in kind:
                bad.append("%s: SELECT does nothing: page_select, or STAYS with why" % at)
    for at in sorted(set(kind) - polls):
        bad.append("%s takes no input any more: take it out of STAYS" % at)
    for at in sorted(SELECT_READERS - readers):
        bad.append("%s no longer reads SELECT: take it out of SELECT_READERS" % at)
    return bad


def self_test(files, design, guide):
    """The check sees what it is for."""
    def broken(path, old, new):
        assert old in files[path], (path, old)
        return hold(dict(files, **{path: files[path].replace(old, new, 1)}))

    new = dict(files, **{"src/zz_screen.c": "static void zz_keys(app *a)\n{\n\tif (a->in.pressed[IN_X]) fav();\n}\n"})
    second = dict(READS, **{"src/zz_screen.c:zz_keys": {"X": "quit"}})
    said = dict(files, **{"src/zz_screen.c": 'static void f(void)\n{\n\th[0] = (key_hint){ "Y", T(S_CONTROLS_FAVORITE) };\n}\n'})
    return [
        ("a new screen that reads X", any("zz_keys reads X" in b for b in hold(new))),
        ("a new screen that reads Y", any("zz_keys reads Y" in b for b in hold(dict(new, **{
            "src/zz_screen.c": new["src/zz_screen.c"].replace("IN_X", "IN_Y")})))),
        ("a second screen where X quits", any('zz_keys: X is "quit"' in b for b in hold(new, second))),
        ("an MP4 shortcut on an unrelated page", any("X says S_MP4_EPISODES" in b for b in hold(dict(files, **{
            "src/zz_screen.c": 'static void f(void)\n{\n h[0] = (key_hint){ "X", T(S_MP4_EPISODES) };\n}\n'})))),
        ("a hint that makes Favorite a button", any("S_CONTROLS_FAVORITE" in b for b in hold(said))),
        ("no Y on a game's details", any("info_key no longer reads Y" in b for b in hold(dict(files, **{
            "src/gameinfo_screen.c": files["src/gameinfo_screen.c"].replace("key == IN_Y", "key == IN_ACCEPT")})))),
        ("Y on a game's details with no hint", any("no hint says Y" in b for b in broken(
            "src/game_menu.c", '"Y", T(S_CONTROLS_FAVORITE)', '"Y", T(S_KEYHINT_CHANGE)'))),
        ("X that says Favorite there", any("X says S_CONTROLS_FAVORITE" in b for b in broken(
            "src/game_menu.c", '"Y", T(S_CONTROLS_FAVORITE)', '"X", T(S_CONTROLS_FAVORITE)'))),
        ("no Y on an app's details", any("details_key no longer reads Y" in b for b in hold(dict(files, **{
            "src/apps_screen.c": files["src/apps_screen.c"].replace("key == IN_Y", "key == IN_ACCEPT")})))),
        ("Y on an app's details with no foot", any("details_key: Y is Favorite and no foot" in b for b in broken(
            "src/apps_screen.c", "gi_foot(", "menu_foot("))),
        ("Y on a page that has none", any("details_key reads Y" in b for b in broken(
            "src/share_screen.c", "if (key != IN_X) return MENU_STAY;", "if (key != IN_Y) return MENU_STAY;"))),
        ("X on a page without Details", any("rdl_page reads X" in b for b in broken(
            "src/radl_screen.c", "a->in.pressed[IN_Y]", "a->in.pressed[IN_X]"))),
        ("X that asks at once", any("systems_keys: X asks" in b for b in hold(dict(files, **{
            "src/dl_screen.c": re.sub(r"sys_more_delete\([^)]*\) && ", "", files["src/dl_screen.c"])})))),
        ("X that says Forget", any("S_WIFI_FORGET" in b for b in broken(
            "src/wifi_menu.c", '"X", T(S_GAMES_DETAILS)', '"X", T(S_WIFI_FORGET)'))),
        ("a key of main's own", any("main names X and reads its press" in b for b in broken(
            "src/main.c", "if (restart_said_keys(&a)) continue;", "if (a.in.pressed[IN_X]) continue;"))),
        ("a comment that names X is no key", hold(dict(files, **{
            "src/zz.c": "static void f(void)\n{\n\t/* IN_X */\n}\n"})) == hold(files)),
        ("a page SELECT does nothing on", any("dl_page: SELECT does nothing" in b for b in hold_select(dict(files, **{
            "src/dl_screen.c": files["src/dl_screen.c"].replace("page_select(", "page_nothing(")})))),
        ("a screen of MP4's SELECT does nothing on", all(
            any("%s: SELECT does nothing" % at in b for b in hold_select(dict(files, **{
                path: files[path].replace("mp4_quick(a, ", "mp4_nothing(a, ")})))
            for path, at in (("src/mpage.c", "mpage_run"), ("src/music_screen.c", "music_lyrics"),
                             ("src/nowplaying_screen.c", "mp4_now_screen_run")))),
        ("a question SELECT leaves", any("xs_ask asks page_select" in b for b in hold_select(dict(files, **{
            "src/xfer_screen.c": re.sub(r"(\bxs_ask\([^;{}]*\)\s*\n\{\n)", r"\1\tpage_select(a, NULL);\n",
                                        files["src/xfer_screen.c"])})))),
        ("a page that opens MP4 by itself, past the one door", any("rdl_page reads SELECT" in b for b in hold_select(dict(files, **{
            "src/radl_screen.c": files["src/radl_screen.c"].replace(
                "if (page_select(a, NULL))", "if (a->in.pressed[IN_SELECT] && mp4_open(a, NULL, NULL))")})))),
        ("a tile's page opened past the rule for a game", hold_sheet(dict(files, **{
            "src/quick.c": files["src/quick.c"].replace("page(a, V.where)", "t->details(a, V.where)")})) != []),
        ("a door of another form", all(len(hold_form(DOOR.sub(to, files["src/main.c"]), design, guide)) == 2
                                       for to in ("\tsheet_door(quick_run, false);", ""))),
        ("the guide's row alone left behind", hold_form(files["src/main.c"], design, "") != []),
    ]


def main():
    files = {}
    for p in glob.glob(os.path.join(ROOT, "src", "**", "*.c"), recursive=True):
        with open(p, encoding="utf-8") as f:
            files[os.path.relpath(p, ROOT)] = f.read()
    with open(os.path.join(ROOT, "design/DESIGN.md"), encoding="utf-8") as f:
        design = f.read()
    with open(os.path.join(ROOT, "docs/guide.md"), encoding="utf-8") as f:
        guide = f.read()
    bad = hold(files) + hold_select(files) + hold_sheet(files) + hold_form(files["src/main.c"], design, guide)
    for b in bad:
        print("  FAIL %s" % b)
    if bad:
        print("buttonrule: %d places differ (DESIGN.md 11.4, What each button is)" % len(bad))
        return 1
    missed = [n for n, ok in self_test(files, design, guide) if not ok]
    for n in missed:
        print("  FAIL the check does not see: %s" % n)
    if missed:
        return 1
    print("ok: X and Y are one thing in %d places, %d still owed; SELECT is page_select's, and waits in %d"
          % (len(READS), len(OWED), sum(map(len, STAYS.values()))))
    return 0


if __name__ == "__main__":
    sys.exit(main())
