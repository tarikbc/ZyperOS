#!/usr/bin/env python3
"""What src/main.c's main() calls before the home's first frame, against the kept list.

The start is the card's, and every call before the first frame is on its path. A new
call there must be a decision and not an accident: this check reads main() from its
first line to the line of t_mark("first frame"), takes each name that is called, and
compares the set with tools/firstframe-calls.txt.

  firstframe-calls-check.py            the check
  firstframe-calls-check.py --write    the list written again, after the decision

A name the list lacks fails the check: move the work behind late_work_may()
(src/latework.h) if it can wait, or add the name to the list with a word on why it
must run before the first frame. A name the list has and main() no longer calls
fails too, so the list stays what the code does. One level only, and
the parts of main() that have a name (PARTS): what the other functions call themselves
is theirs to answer for.
"""
import re, sys, os

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
SRC = os.path.join(ROOT, "src", "main.c")
LIST = os.path.join(ROOT, "tools", "firstframe-calls.txt")
# Parts of main() with a name of their own: what they call is on its path as well
PARTS = ("screen_start", "after_picture")
NOT_CALLS = {"if", "for", "while", "switch", "return", "sizeof", "defined", "main"}


def code_only(text):
    """The C text with its comments, strings and character constants blanked, one pass."""
    out = []; i = 0; n = len(text)
    while i < n:
        c = text[i]; d = text[i + 1] if i + 1 < n else ""
        if c == "/" and d == "*":
            j = text.find("*/", i + 2); j = n if j < 0 else j + 2
            out.append(" " + "\n" * text.count("\n", i, j)); i = j
        elif c == "/" and d == "/":
            j = text.find("\n", i); i = n if j < 0 else j
        elif c in "\"'":
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            out.append(c + c); i = j + 1
        else:
            out.append(c); i += 1
    return "".join(out)


def calls():
    text = open(SRC, encoding="utf-8").read()
    lines = text.split("\n")
    first = next(i for i, l in enumerate(lines) if re.match(r"int main\(int argc, char \*argv\[\]\)", l))
    last = next(i for i, l in enumerate(lines) if 't_mark("first frame")' in l and i > first)
    body = "\n".join(lines[first:last + 1])
    for part in PARTS:
        at = next(i for i, l in enumerate(lines) if re.match(r"static \w+ %s\(" % part, l))
        body += "\n" + "\n".join(lines[at + 1:lines.index("}", at)])
    body = code_only(body)
    names = set(re.findall(r"(?<![\w.>])([A-Za-z_]\w*)\s*\(", body))
    return sorted(n for n in names if n not in NOT_CALLS), last - first + 1


def kept():
    out = {}
    if not os.path.exists(LIST):
        return out
    for l in open(LIST, encoding="utf-8"):
        l = l.rstrip("\n")
        if not l or l.startswith("#"):
            continue
        name, _, why = l.partition(" ")
        out[name] = why.strip()
    return out


def main():
    now, n = calls()
    old = kept()
    if "--write" in sys.argv:
        with open(LIST, "w", encoding="utf-8") as f:
            f.write("# What src/main.c's main() calls before the home's first frame (tools/firstframe-calls-check.py).\n"
                    "# One name a line, then a word on why it runs there when the name does not say.\n"
                    "# A new name is a decision: can it wait for late_work_may() (src/latework.h)?\n")
            for name in now:
                f.write(name + (" " + old[name] if old.get(name) else "") + "\n")
        print("firstframe-calls: %d names written" % len(now))
        return 0
    new = [x for x in now if x not in old]
    gone = [x for x in old if x not in now]
    for x in new:
        print("  FAIL main() calls %s before the first frame, and tools/firstframe-calls.txt does not have it. Do one: "
              "move the call behind late_work_may() (src/panel.h), or add the line \"%s <why it must run there>\" to the list"
              % (x, x))
    for x in gone:
        print("  FAIL tools/firstframe-calls.txt has %s, and main() does not call it before the first frame any more. "
              "Take its line out of the list" % x)
    if new or gone:
        print("FAIL: %d new and %d gone in what main() calls before the first frame; each line above says what to do"
              % (len(new), len(gone)))
        return 1
    print("ok: the %d names main() calls before the first frame (%d lines) are the kept list" % (len(now), n))
    return 0


sys.exit(main())
