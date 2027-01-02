#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The RK817 charger driver's own text where it uses the battery's marks, for
start-soc-check, which compiles it as it stands.

  rk817-text.py PATCH ... > driver.c      (in the order they apply)

A function that one patch adds and a later one changes is whole in neither,
and the kernel's source is not in this repository. So each hunk is put on the
text that the hunks before it left; one on lines no patch had before starts a
new piece, its context with it. Out come:

- the flags (RK817_NV_), rk817_nv_learns and rk817_empty_cal, whole;
- rk817_full_charges: what each place that sets RK817_NV_FULL, a full charge,
  does to the flags;
- rk817_start_flags: what a start makes of the flags;
- rk817_start_at_end: what a start on an empty battery sets;
- rk817_probe_marks: whether the board's device tree asks for a level the
  voltage rules out;
- rk817_log_charge_end, whole, and rk817_charge_end: its call with the level's
  set to 100% that comes right after it.

A line that is not found is a failure, never an empty function.
"""

import re
import sys


def hunks(patch):
    """(old lines, new lines) of each hunk"""
    old = new = None
    left = [0, 0]
    with open(patch, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            m = re.match(r"@@ -\d+(?:,(\d+))? \+\d+(?:,(\d+))? @@", line)
            if m:
                left = [int(n) if n else 1 for n in m.groups()]
                old, new = [], []
            elif left[0] or left[1]:
                if line[:1] != "+":
                    old.append(line[1:])
                    left[0] -= 1
                if line[:1] != "-":
                    new.append(line[1:])
                    left[1] -= 1
                if not left[0] and not left[1]:
                    yield old, new


def patched(patches):
    """The pieces of the driver that the patches name, as the last one leaves them"""
    pieces = []
    for patch in patches:
        for old, new in hunks(patch):
            found = [(p, i) for p in pieces for i in range(len(p) - len(old) + 1) if p[i:i + len(old)] == old]
            if len(found) == 1:
                piece, at = found[0]
                piece[at:at + len(old)] = new
            else:
                pieces.append(list(new))
    return pieces


def fail(what):
    sys.exit(f"rk817-text: {what} is not in the driver's patches")


def last(pieces, first, end, what):
    """From the last line that matches `first` to the next that matches `end`"""
    for piece in reversed(pieces):
        for i in reversed(range(len(piece))):
            if re.match(first, piece[i]):
                for j in range(i, len(piece)):
                    if re.search(end, piece[j]):
                        return piece[i:j + 1]
    fail(what)


def function(head, body):
    return [head, "{"] + body + ["}", ""]


def main():
    pieces = patched(sys.argv[1:])
    out = []

    learns = last(pieces, r"static int rk817_nv_learns\(", r"^}", "rk817_nv_learns")
    piece = next(p for p in reversed(pieces) if learns[0] in p)
    out += [line for line in piece if line.startswith("#define RK817_NV_")] + [""]
    out += learns + [""]
    out += last(pieces, r"static void rk817_empty_cal\(", r"^}", "rk817_empty_cal") + [""]

    full = []
    for piece in pieces:
        for i, line in enumerate(piece):
            if line.strip() == "charger->nv_flags |= RK817_NV_FULL;":
                j = i + 1
                while j < len(piece) and piece[j].strip().startswith("charger->nv_flags"):
                    j += 1
                full.append(piece[i:j])
    if not full:
        fail("a full charge (RK817_NV_FULL)")
    for n, body in enumerate(full):
        out += function(f"static void rk817_full_charge_{n}(struct rk817_charger *charger)", body)
    out += ["static void (*const rk817_full_charges[])(struct rk817_charger *) = {"]
    out += [f"\trk817_full_charge_{n}," for n in range(len(full))] + ["};", ""]

    out += function("static void rk817_start_flags(struct rk817_charger *charger, "
                    "enum rk817_start_from from, bool keeps_full)",
                    ["\tint learns;", ""] +
                    last(pieces, r"\tlearns = .*charger->nv_flags.*;", r";", "a start's measures")[:1] +
                    last(pieces, r"\tif \(\(from == RK817_START_VOLTAGE && !keeps_full\)",
                         r"learns << RK817_NV_LEARNS_SHIFT\);", "a start's flags"))

    end = last(pieces, r"\t\t/\* The voltage's level, not one counted from a full charge \*/", r"^\t}",
               "a start on an empty battery")
    out += function("static void rk817_start_at_end(struct rk817_charger *charger)", end[:-1])

    # The statement that sets it with what it hangs on: all since the comment
    for piece in reversed(pieces):
        at = [i for i, line in enumerate(piece) if line.strip() == "charger->nv_ruled_out = RK817_NV_RULED_OUT;"]
        if at:
            i = at[-1]
            while i and not piece[i - 1].strip().endswith("*/") and piece[i - 1].strip():
                i -= 1
            out += function("static void rk817_probe_marks(struct rk817_charger *charger, "
                            "const struct device_node *node)", piece[i:at[-1] + 1])
            break
    else:
        fail("the board that asks for it (charger->nv_ruled_out)")

    out += last(pieces, r"static void rk817_log_charge_end\(", r"^}", "rk817_log_charge_end") + [""]
    end = last(pieces, r"\t\trk817_log_charge_end\(charger\);", r"^\t\tcharger->soc = ", "the charge's end in the log")
    if [line.strip() for line in end if line.strip()] != ["rk817_log_charge_end(charger);", "charger->soc = 100000;"]:
        fail("the charge's end in the log right before its 100%")
    out += function("static void rk817_charge_end(struct rk817_charger *charger)", end)

    print("\n".join(out), end="")


if __name__ == "__main__":
    main()
