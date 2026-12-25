#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""A shelf's games are read with sv_game, never from its list.items.

All Games has no list of its own (src/app.h): its list.items is NULL and its
games are the systems' own. A screen that reads list.items[v->cursor] works on
every shelf but that one, and ends the launcher there. Nothing says so when it
is compiled, and a branch written before All Games brings the old form in with
no conflict.

So list.items[...] is read only in the files of OWN: the ones that make a
shelf's list, and the two shelves that always have their own. A new file that
does either goes there, with its reason.

And a loop over the systems that reads sys_games(&a->view[i])->items meets All
Games too, where that is the same NULL: it skips a view with an `owner`,
goes on only for the system of one folder or tag, which All Games is not, or
reads with sys_game.

Usage: shelf-game-check.py [ROOT]
"""
import os
import re
import sys

OWN = {
    "app.h": "sv_game itself",
    "shelfbuild.c": "makes the shelves' lists",
    "savedlib.c": "reads the systems' lists back from the card",
    "card2lib.c": "puts the second card's games into the systems' lists",
    "card2_shelf.c": "takes a game out of a system's list, and gives it a name",
    "folderpick.c": "a list of folders of its own",
    "storage.c": "walks the systems' lists",
    "shots_screen.c": "the Screenshots shelf, a list of its own",
    "mp4_screen.c": "the MP4 shelf, a list of its own",
}

HEAD = re.compile(r"\bfor \((?:int )?(\w+) = 0;[^;]*\1 < (?:sys_kept\(a\)|a->sys\.count)[^;]*;[^)]*\) \{")


def loops(text):
    """The loops over the systems that read a view's games and never ask whose they are"""
    for m in HEAD.finditer(text):
        end, deep = m.end(), 1
        while deep and end < len(text):
            deep += {"{": 1, "}": -1}.get(text[end], 0)
            end += 1
        body, i = text[m.end():end], m.group(1)
        view = r"&a->view\[%s\]" % i
        alias = re.search(r"(\w+) = %s[,;]" % view, body)
        which = "(?:%s%s)" % (view, r"|\b%s\b" % alias.group(1) if alias else "")
        if re.search(r"\bsys_games(?:_c)?\(%s\)" % which, body) and "->items[" in body and not re.search(
                r"\bowner\b|\bsys_game\(|\bif \(strcmp\(a->sys\.systems\[%s\]\.(?:tag|folder), " % i, body):
            yield m.start(), m.group(0) + " ... sys_games(...)->items, no view with an owner skipped"


root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
bad, files = [], 0
for d, _, names in os.walk(os.path.join(root, "src")):
    for name in sorted(names):
        if not name.endswith((".c", ".h")):
            continue
        files += 1
        path = os.path.join(d, name)
        with open(path, encoding="utf-8") as f:
            text = re.sub(r"/\*.*?\*/", lambda m: re.sub(r"[^\n]", " ", m.group(0)), f.read(), flags=re.S)
        for at, what in loops(text):
            bad.append("%s:%d: %s" % (os.path.relpath(path, root), text.count("\n", 0, at) + 1, what))
        for m in re.finditer(r"\blist\.items\s*\[", text):
            if name in OWN:
                break
            line = text.count("\n", 0, m.start()) + 1
            bad.append("%s:%d: %s" % (os.path.relpath(path, root), line, text.splitlines()[line - 1].strip()))
if files < 50:
    sys.exit("shelf-game-check: only %d files read under %s/src" % (files, root))
for b in bad:
    print("  FAIL " + b)
if bad:
    sys.exit("shelf-game-check: %d failed; All Games has no list.items: sv_game(v, i), and a loop over the "
             "systems skips a view with an owner" % len(bad))
print("shelf-game-check: ok, %d files, %d of them with a list of their own" % (files, len(OWN)))
