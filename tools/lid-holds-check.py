#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Whatever holds Auto Off holds a shut lid too, over a game as well.

A shut handheld sleeps, and five minutes later it is off, unless
long_task_busy (src/zyperdraw.c) names a job. A job that is a loop of the
launcher says so with task_note (src/taskhold.h), for two seconds; so its loop
has to turn while the lid is shut over a paused game, in game_lid, or the
handheld sleeps in the middle of it. The loops that go on over a game are
tick_theme's.

So every task_id is in one of two lists here: TICKED, with the function
tick_theme calls that notes it, or ELSEWHERE, with why a game never runs beside
it. A new one in neither fails, which is the reminder.

Usage: lid-holds-check.py [ROOT]
"""
import os
import re
import sys

TICKED = {
    "TASK_TRANSFER": "xs_tick_behind",
    "TASK_SSH": "dev_ssh_tick",
    "TASK_SYNC": "sync_tick",
}
ELSEWHERE = {
    "TASK_COVERS": "MP4's own screen looks for them, and stops as it closes",
    "TASK_LYRICS": "MP4's Get Lyrics asks for them in a panel of its own, and stops as it closes",
    "TASK_STORAGE": "Storage's own screen walks the card, and stops as it closes",
    "TASK_CARD2": "the shelf steps it, and nothing of it runs in a game",
}

root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
failed = 0


def check(ok, text):
    global failed
    print(("  ok   " if ok else "  FAIL ") + text)
    failed += not ok


def source(name):
    with open(os.path.join(root, "src", name), encoding="utf-8") as f:
        return re.sub(r"/\*.*?\*/", "", f.read(), flags=re.S)


def body(name, head):
    """The function whose first line is `head`, to its closing brace"""
    m = re.search(r"^" + re.escape(head) + r"\n\{\n(.*?)^\}", source(name), re.S | re.M)
    return m.group(1) if m else ""


ids = re.search(r"typedef enum \{(.*?)TASK_COUNT", source("taskhold.h"), re.S)
ids = re.findall(r"\bTASK_[A-Z0-9_]+", ids.group(1)) if ids else []
check(len(ids) >= 6, "src/taskhold.h names its tasks (%d)" % len(ids))
tick = body("shelf_draw.c", "bool tick_theme(app *a)")
for t in ids:
    if t in TICKED:
        check(TICKED[t] + "(" in tick, "%s: tick_theme calls %s, which notes it" % (t, TICKED[t]))
    else:
        check(t in ELSEWHERE, "%s: %s" % (t, ELSEWHERE.get(
            t, "in neither list of this check: does it go on over a paused game, the lid shut?")))
check("link_tick(" in tick, "tick_theme keeps the Link Cable's beat")

lid = body("ingame_screen.c", "void game_lid(app *a)")
at, poll = lid.find("tick_theme(a)"), lid.find("plat_input_poll(")
check(0 <= at < poll, "game_lid calls tick_theme, before the poll whose lid frame asks")
stay = body("lidrun.c", "static bool lid_stay(void)")
for what in ("plat_music_plays()", "long_task_busy()", "link_state_now() == LINK_LINKED"):
    check(what in stay, "lid_stay asks " + what)
print("lid-holds-check: " + ("%d failed" % failed if failed else "ok"))
sys.exit(failed != 0)
