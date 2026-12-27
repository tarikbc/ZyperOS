#!/usr/bin/env python3
"""The start's order in main(): the language, the look and the theme are set
before the thread that builds the shelves starts, and none of them again until
it has been waited for. The shelves copy the groups' names (T) and ZyperOS's
accent (theme) as they are built (src/shelfbuild.c, group_fill), so a scan
started first could name a shelf "Recents" in every language."""
import re
import sys

# Its thread is one of an early start's, made before (src/startearly.h)
START = "start_early_thread(scan_thread"
JOIN = "SDL_WaitThread(scanner"
SETS = ("i18n_set", "look_load", "look_set", "theme_init", "theme_show")
NEEDED = ("i18n_set", "look_load", "theme_init")

path = sys.argv[1] if len(sys.argv) > 1 else "src/main.c"
text = open(path, encoding="utf-8").read()
# Comments out, their lines kept, so a line said is the file's
text = re.sub(r"/\*.*?\*/|//[^\n]*", lambda m: "\n" * m[0].count("\n"), text, flags=re.S)
start = text.find(START)
begin = text.rfind("\nint main(", 0, start)
last = text.rfind(JOIN)
if start < 0 or begin < 0 or last < start:
    sys.exit("FAIL: the scan's thread is not started and waited for in main() as this check knows it")


def line(at):
    return text.count("\n", 0, at) + 1


bad = []
# The last databases' opening is the start's own: an early command line
# (--coreopts) sets a language of its own and ends there
opened = text.rfind("db_init(", begin, start)
for name in NEEDED:
    if not re.search(r"\b%s\s*\(" % name, text[opened:start]):
        bad.append("%s is not called before the scan's thread starts (line %d)" % (name, line(start)))
for m in re.finditer(r"\b(%s)\s*\(" % "|".join(SETS), text[start:last]):
    bad.append("%s at line %d, while the scan's thread runs" % (m[1], line(start + m.start())))
# The parts of main() with a name of their own that it calls meanwhile
for part in ("screen_start", "after_picture"):
    at = re.search(r"\nstatic \w+ %s\([^;{]*\{" % part, text)
    if not at:
        sys.exit("FAIL: %s is not in %s as this check knows it" % (part, path))
    for m in re.finditer(r"\b(%s)\s*\(" % "|".join(SETS), text[at.end():text.index("\n}", at.end())]):
        bad.append("%s in %s, line %d, while the scan's thread runs" % (m[1], part, line(at.end() + m.start())))
for b in bad:
    print("FAIL: " + b)
if bad:
    sys.exit(1)
print("ok: the language, the look and the theme are set before the scan's thread starts")
