#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""config/handheld-names, read for the site's Devices page and checked.

    python3 mk/handheld_names.py --check     make check-handheld-names"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FILE = ROOT / "config" / "handheld-names"
PAGES = ROOT / "site" / "handhelds"
FEATURES = ROOT / "site" / "features.json"
INSTALLER = ROOT / "android" / "app" / "src" / "main" / "assets" / "installer-data.json"
# A cell's states: Works, Not tested (the image has it, and nobody has said it works there), Not yet, This hardware can't
STATES = ("works", "untried", "not", "cant")
KINDS = ("runs", "work", "ask", "no", "same")
SHAPES = {"runs": (3, 5), "work": (3, 3), "ask": (3, 3), "no": (4, 4), "same": (4, 4)}


class Bad(Exception):
    pass


def key(name):
    """A name as the search compares it: its letters and digits"""
    return re.sub(r"[^a-z0-9]", "", name.lower())


def read(path=FILE):
    """[{kind, of, names, ...}] in the file's order"""
    out = []
    for n, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if not line.strip() or line.startswith("#"):
            continue
        parts = [p.strip() for p in line.split("|")]
        lo, hi = SHAPES.get(parts[0], (0, 0))
        if not lo <= len(parts) <= hi or not parts[2]:
            raise Bad("%s:%d is no line the file's head describes" % (path.name, n))
        if parts[0] in ("work", "ask") and not parts[1].isdigit():
            raise Bad("%s:%d: %s takes its item's number on the Board" % (path.name, n, parts[0]))
        e = {"kind": parts[0], "of": parts[1], "names": [x.strip() for x in parts[2].split(",")], "line": n}
        if e["kind"] == "runs":
            e["boards"] = parts[3].split() if len(parts) > 3 else []
            # A board's own word for a feature, `board.feature=words`, beside the line's
            e["differs"], e["board_differs"], e["untried"] = {}, {}, {}
            for x in (parts[4].split(";") if len(parts) > 4 else []):
                k, v = x.strip().split("=", 1)
                board, _, row = k.rpartition(".")
                if v.startswith("untried"):  # and why it may work there
                    v, _, e["untried"][k] = v.partition(":")
                if board:
                    e["board_differs"].setdefault(board, {})[row] = v
                else:
                    e["differs"][row] = v
        elif len(parts) > 3:
            e["why"] = parts[3]
        out.append(e)
    return out


def table_problems(feats):
    """site/features.json's cells: each in a state the page knows, and Not tested never without its reason"""
    bad = []
    for r in feats["rows"]:
        why = r.get("untried", {})
        for h, c in r["cells"].items():
            # A fact (the chip, the memory) that no log pack was read for is Not known yet, in the rows of facts alone
            if c[0] not in STATES + (("unread",) if r.get("facts") else ()):
                bad.append("site/features.json: %s on %s is %s, and the page knows %s" % (r["id"], h, c[0], ", ".join(STATES)))
            if c[0] == "untried" and not why.get(h, "").strip():
                bad.append("site/features.json: %s on %s is Not tested with no reason beside it (the row's `untried`): the file "
                           "or driver in its image that makes it possible, or it is Not yet" % (r["id"], h))
        bad += ["site/features.json: %s has a reason why %s is Not tested, and its cell does not say so" % (r["id"], h)
                for h in why if r["cells"].get(h, [""])[0] != "untried"]
    return bad


def problems():
    try:
        lines = read()
    except Bad as e:
        return [str(e)]
    bad = []
    pages = {p.stem for p in PAGES.glob("*.html") if not p.name.startswith("_")}
    runs = [e for e in lines if e["kind"] == "runs"]
    named = [e["of"] for e in runs]
    bad += ["site/handhelds/%s.html is in no runs line of config/handheld-names: add one, with the names people "
            "know it by" % p for p in sorted(pages - set(named))]
    bad += ["config/handheld-names names %s, which is no page of site/handhelds" % p for p in named if p not in pages]
    boards = {b["id"] for b in json.loads(INSTALLER.read_text())["r36s"]["boards"] if b["group"] != "panel"} - {"not-sure"}
    said = [b for e in runs for b in e["boards"]]
    bad += ["the installer's board %s is in no runs line of config/handheld-names: add it to its page's" % b
            for b in sorted(boards - set(said))]
    bad += ["config/handheld-names names the board %s, which the installer does not have" % b for b in said if b not in boards]
    bad += ["config/handheld-names has the board %s twice" % b for b in sorted({b for b in said if said.count(b) > 1})]
    bad += ["config/handheld-names:%d says what differs on the board %s, which is not on that line" % (e["line"], b)
            for e in runs for b in e["board_differs"] if b not in e["boards"]]
    bad += ["config/handheld-names:%d says untried of %s and not why: `%s=untried: ` and the file or driver in the image "
            "that makes it possible" % (e["line"], k, k) for e in runs for k, why in e["untried"].items() if not why.strip()]
    bad += table_problems(json.loads(FEATURES.read_text(encoding="utf-8")))
    same = {key(n) for e in lines if e["kind"] == "same" for n in e["names"]}
    seen = {}
    for e in lines:
        if e["kind"] == "same":
            continue
        for n in e["names"]:
            other = seen.setdefault((e["kind"] == "runs", key(n)), e)
            if other is not e and not any(key(n).startswith(s) for s in same):
                bad.append("config/handheld-names:%d and :%d both have %s, and no same line tells the two apart"
                           % (other["line"], e["line"], n))
    return bad


if __name__ == "__main__":
    if sys.argv[1:] != ["--check"]:
        sys.exit(__doc__)
    found = problems()
    for f in found:
        print("FAIL", f)
    if not found:
        print("ok: every handheld page and every board of the installer has its names in config/handheld-names, and every "
              "Not tested of the table its reason")
    sys.exit(1 if found else 0)
