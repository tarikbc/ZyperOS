#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The rows of What's New on each handheld, from the feature table, so that no
handheld's page names what only another one has.

    python3 tools/whatsnew-check.py          make check-whatsnew: silent, or what is wrong
    python3 tools/whatsnew-check.py --list   ...and each handheld's rows, in their order

Two sources say whether a handheld has a thing, and they must agree:
  - the feature table: docs/feature-matrix.json (made from the profiles, the
    images and the kernels, tools/feature-matrix.py) and config/feature-coming
    (what is in work). "none", "choice" and "unbuilt" are no row;
  - what the row's own `has` in src/whatsnew.c reads on the handheld: a
    field of its profile, or a part of its image. FACTS reads the same here.
It fails when a row has no line in ROWS, its `has` is another one than ROWS
says, the table has no such feature, a row with no `has` is for a thing that
some handheld lacks, or the two sources differ on a handheld.
And when A leads nowhere: what a row opens is not in this tree, or it goes to a
row of MENU that is not there or has another name in English. A row that opens
nothing is one that lives in a game or in a list (INSIDE); there is no third kind.
And when the words promise more than there is: SAYS has, for each row, what its
English line says and the code that makes it true ("Tailscale": a service of
that name in src/meshsvc.c). A row whose line says nothing that SAYS knows, or
names a thing (a word with a capital) that SAYS has no proof for, fails too, so
a new word needs its proof.
"--table DIR" reads the table's files in another tree, "--coming FILE" more
blocks as config/feature-coming's, "--facts KEY=DIR" a row's facts in
another tree: for a feature that is not in this one yet."""
import argparse
import json
import re
import sys
from pathlib import Path

import i18n

ROOT = Path(__file__).resolve().parents[1]
NO = ("none", "choice", "unbuilt")


def text(path):
    return path.read_text() if path.is_file() else ""


def profile(root, hid):
    return text(root / f"src/device/{hid}_profile.c")


def field(name, want):
    """A field of the handheld's own profile"""
    def fact(root, hid, image):
        m = re.search(rf"\.{name}\s*=\s*([^,\\\n]+)", profile(root, hid))
        return bool(m and re.search(want, m[1]))
    return fact


def package(sym):
    """A package of the image's Buildroot config"""
    def fact(root, hid, image):
        br = root / "plastron/buildroot"
        for f in br.glob("board/*/*.flavor"):
            said = dict(re.findall(r'^(\w+)="?([^"\n]*)', text(f), re.M))
            if said.get("DEVICE") == image:
                files = [br / "configs" / said["DEFCONFIG"]] + \
                    [br / "board" / x for x in said.get("FRAGMENTS", "").split()]
                last = [m for p in files for m in
                        re.findall(rf"^(?:# )?{sym}(=y| is not set)$", text(p), re.M)]
                return bool(last) and last[-1] == "=y"
        return False
    return fact


def helper(name):
    """A helper the image's payload carries"""
    def fact(root, hid, image):
        m = re.search(r"^ZYDEV_HELPERS\s*=(.*)$", text(root / f"config/device/{image}.mk"), re.M)
        return bool(m) and name in m[1].split()
    return fact


def script(name):
    """A HAS_ line of the card's start script"""
    def fact(root, hid, image):
        m = re.search(rf"^\s*(?:export )?{name}=(\d)", text(root / f"sd/{image}/device.sh"), re.M)
        return bool(m) and m[1] != "0"
    return fact


def coreopt(option, value):
    """A core option in the handheld's own set"""
    def fact(root, hid, image):
        m = re.search(r"\.coreopts\s*=\s*(\w+)", profile(root, hid)) or \
            re.search(r"\.coreopts\s*=\s*(\w+)", profile(root, image))
        for f in (root / "src/device").glob("*_coreopts.c") if m else ():
            if re.search(rf"\b{m[1]}\[\]\s*=", text(f)):
                return bool(re.search(rf'"{re.escape(option)}",\s*"{value}"', text(f)))
        return False
    return fact


APPS = script("HAS_APPS")
# A row: its `has`, the table's names for its feature (the first one there
# counts for each handheld; None: shared code, on all of them), and its fact
ROWS = {
    "record": ("sysrec_can", ["Recording the whole screen"], helper("zycap")),
    "allgames": (None, ["Search page and All Games"], None),
    "saver": (None, ["Clock screensaver"], None),
    "search": (None, ["Search page and All Games"], None),
    "share": (None, ["Share Games"], None),
    "quick": (None, ["Quick Settings (SELECT)"], None),
    "mp4": (None, ["Music player"], None),
    "shows": (None, ["Shows and films in MP4"], None),
    "album": (None, ["Album"], None),
    "psp": ("psp_has", ["PSP on Vulkan"], coreopt("coreopt.PSP.ppsspp_backend", "vulkan")),
    "cover": (None, ["A screenshot as a game's cover"], None),
    "pads": ("usb_has", ["USB pads and keyboards"], field("pads", "true")),
    "phonenet": ("usb_has", ["A phone's internet over USB"], field("pads", "true")),
    "network": ("mesh_row_here", ["Private Network with Meshnet", "Private Network with Tailscale"], None),
    "player2": ("plat_player2", ["NES Player 2"], field("player2", "true")),
    "immich": (None, ["Album backup to Immich"], None),
    "help": (None, None, None),
    "power": ("power_has", ["How long POWER is held to turn it on"], field("pwron", "PWRON_")),
}


def table(root, more):
    """{feature: {handheld: state}}, "" for one in work with no line; the ids"""
    matrix = json.loads((root / "docs/feature-matrix.json").read_text())
    ids = [h["id"] for h in matrix["handhelds"]]
    out = {r["name"]: {h: c["state"] for c in r["cells"] for h in c["on"]} for r in matrix["rows"]}
    now = None
    for path in [root / "config/feature-coming"] + more:
        for line in path.read_text().splitlines():
            if line.startswith("+ "):
                now = out[line[2:].split(" | ")[0].strip()] = dict.fromkeys(ids, "coming")
            elif line.strip() and line[0] != "#" and now is not None:
                who, state = [x.strip() for x in line.split("|")[:2]]
                now.update(dict.fromkeys(who.split(), state))
    return out, ids


# What lives in a game or in a list, so that A has nowhere to go; and what has
# no row of MENU by its own name: the rows that A goes to
INSIDE = ("psp", "player2", "cover", "pads")
UNDER = {"phonenet": ("PM_USB", "PM_WIFI")}


# What a row's words say, and the code that makes it true: (the words in the
# English line, the files, what one of them has outside its comments; the page
# itself is no proof). A line is asked only for what it says, so shorter words
# need no change here.
SAYS = {
    "share": [("Send games", "src/sys_menu.c", r"full\[PM_SHARE\]")],
    "immich": [("Immich server", "src/immich*.c", r"\bimmich_row_open\(")],
    "player2": [("on a phone", "src/p2.c", r'\{ "fceumm",'),
                ("SNES", "src/p2.c", r'\{ "snes9x2010",')],
    "saver": [("clock", "src/panel.h", r"\bSAVER_SHOWS_CLOCK\b"),
              ("game videos", "src/panel.h", r"\bSAVER_SHOWS_GAMES\b"),
              ("or your %s", "src/panel.h", r"\bSAVER_SHOWS_ALBUM\b")],
    "psp": [("PSP games run faster", "src/device/*_coreopts.c", r'"coreopt\.PSP\.ppsspp_backend",\s*"vulkan"')],
    "album": [("screenshots by day", "src/album_screen.c", r"\bvoid album_screen\(")],
    "record": [("in a game too", "src/sysrec*.c", r"\bbool sysrec_can\(")],
    "allgames": [("Every game on one shelf", "src/*.c", r"\bS_HOME_ALL_GAMES\b")],
    "search": [("covers", "src/search_page.c", r"\btile_take\("),
               ("details", "src/search_page.c", r"\bdetails_open\(")],
    "quick": [("Press SELECT on the home", "src/quick.c", r"\bbool quick_open\(")],
    "mp4": [("artists", "src/mp4browse.c", r"\bmusic->artists\["),
            ("playlists", "src/music_screen.c", r"\bnew_playlist\("),
            ("lyrics", "src/music_screen.c", r"\blyrics_draw\(")],
    "network": [("Tailscale", "src/meshsvc.c", r"&meshsvc_tailscale\b"),
                ("Meshnet", "src/meshsvc.c", r"&meshsvc_meshnet\b")],
    "shows": [("Series by season", "src/*.c", r"\bS_MP4_VID_SHOWS\b"),
              ("Open MP4 on the home", "src/panel.h", r"\bmp4_open\(")],
    "cover": [("screenshots as a game's cover", "src/*.c", r"\bS_MEDIA_SHOTS_ROW\b")],
    "pads": [("controller or a keyboard", "src/usbport.c", r"\busb_port\.pads\b")],
    "phonenet": [("Android", "src/phonelink.c", r'"rndis_host"')],
    "help": [("The controls, the tutorial and %s", "src/sys_menu.c", r"\bcase PT_HELP:")],
    "power": [("to turn on", "src/sysmenu_screen.c", r"\bplat_pwron_count\(")],
}
# Names that promise no feature: ours, the buttons', the plug's
PLAIN = {"ZyperOS", "MENU", "SELECT", "START", "POWER", "USB", "Wi-Fi"}


def bare(path):
    """A file without its C comments"""
    s = text(path)
    return re.sub(r"/\*.*?\*/", " ", s, flags=re.S) if path.suffix in (".c", ".h") else s


def promises(keys, other):
    """What the words say and this tree does not have"""
    english = {s.id: i18n.get(s, "en") for s in i18n.parse([])}
    for key in keys:
        lines = [v for k, v in english.items() if re.fullmatch(rf"whatsnew\.{key}(_\w+)?_line", k)]
        said, root = [], other.get(key, ROOT)
        for words, files, proof in SAYS.get(key, []):
            if any(words in x for x in lines):
                said.append(words)
                if not any(re.search(proof, bare(f)) for f in sorted(root.glob(files)) if f.name != "whatsnew.c"):
                    yield f"{key}: the words say \"{words}\", and this tree does not have it ({files})"
        if not said:
            yield f"{key}: SAYS of tools/whatsnew-check.py knows nothing that its words say"
        for x in lines:
            for words in said:
                x = x.replace(words, " ")
            for m in re.finditer(r"[A-Za-z][\w-]*", x):
                w = m[0]
                # a sentence's first word has a capital and is no name for it
                first = re.fullmatch(r"[A-Z][a-z]+", w) and re.search(r"(^|[.!?] )\s*$", x[:m.start()])
                if re.search(r"[A-Z]", w) and len(w) > 1 and w not in PLAIN and not first:
                    yield f"{key}: the words name \"{w}\", and SAYS has no proof for it"


def leads(source, rows):
    """What is wrong with where A goes on each row: (key, title, open)"""
    english = {i18n.cname(s.id): i18n.get(s, "en") for s in i18n.parse([])}
    heads = "\n".join(text(p) for p in sorted((ROOT / "src").rglob("*.h")))
    menu = re.search(r"\bPM_SEARCH\b.*?\bPM_ROWS\b", text(ROOT / "src/sys_menu.h"), re.S)
    menu = set(re.findall(r"\bPM_\w+", menu[0])) if menu else set()
    label = dict(re.findall(r"full\[(PM_\w+)\]\s*=\s*\(menu_row\)\{\s*T\((S_\w+)\)", text(ROOT / "src/sys_menu.c")))
    for key, title, opens in rows:
        if (opens == "NULL") != (key in INSIDE):
            yield f"{key}: " + ("it opens nothing, and INSIDE does not have it" if opens == "NULL" else
                                "INSIDE says it lives in a game or a list, and A opens something")
        if opens == "NULL":
            continue
        own = re.search(rf"^static void {opens}\(app \*a\)\s*\{{(.*?)\}}$", source, re.S | re.M)
        for f in sorted(set(re.findall(r"\b([a-z]\w+)\(", own[1]))) if own else [opens]:
            if not re.search(rf"\b{f}\(", heads) and not re.search(rf"^static [\w *]*\b{f}\(", source, re.M):
                yield f"{key}: A opens {f}(), which no header of this tree has"
        to = re.findall(r"\bPM_\w+", own[1]) if own else []
        for row in to:
            if row not in menu:
                yield f"{key}: A goes to {row}, and MENU has no such row in this tree"
        # a tab's name stands for its first row
        names = {english.get(label.get(row)) for row in to if row in menu}
        if key in UNDER:
            if tuple(to) != UNDER[key]:
                yield f"{key}: A goes to {to}, and UNDER says {UNDER[key]}"
        elif to and menu.issuperset(to) and not title.startswith("S_SYSMENU_TAB_") and english.get(title) not in names:
            yield f"{key}: it is named \"{english.get(title)}\", and A goes to {names}"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--table", type=Path, default=ROOT)
    ap.add_argument("--coming", type=Path, action="append", default=[])
    ap.add_argument("--facts", action="append", default=[], metavar="KEY=DIR")
    o = ap.parse_args()
    other = {k: Path(d) for k, d in (f.split("=", 1) for f in o.facts)}
    features, ids = table(o.table, o.coming)
    images = {}
    for line in text(o.table / "config/handhelds").splitlines():
        if line.strip() and line[0] != "#":
            images[line.split()[0]] = line.split()[-1]
    source = text(ROOT / "src/whatsnew.c")
    page = re.search(r"static const news NEWS\[\] = \{(.*?)\n\};", source, re.S)[1]
    rows = re.findall(r'\{ "(\w+)", (\w+), .*?, (\w+), (\w+), (?:MENU_SND_\w+|0) \},', page)
    bad, shows, unproved = [], {h: [] for h in ids}, []
    if not rows or len(rows) != len(re.findall(r'\{ "', page)):
        bad.append("a row of NEWS in src/whatsnew.c reads another way than this check knows")
    bad += leads(source, [(key, title, opens) for key, title, _, opens in rows])
    bad += promises([key for key, *_ in rows], other)
    for key, _, has, _ in rows:
        if key not in ROWS:
            bad.append(f"{key}: no line in ROWS of tools/whatsnew-check.py")
            continue
        want, names, fact = ROWS[key]
        if (None if has == "NULL" else has) != want:
            bad.append(f"{key}: its `has` is {has}, and ROWS says {want or 'NULL'}")
        cells = [features[n] for n in names or () if n in features]
        if names and not cells:
            bad.append(f"{key}: the feature table has no \"{names[0]}\"")
            continue
        on = {h: next((c[h] for c in cells if c.get(h, "none") not in NO), None) if names else "shared"
              for h in ids}
        lack = [h for h in ids if on[h] is None]
        if want is None and lack:
            bad.append(f"{key}: it has no `has`, and the table says {', '.join(lack)} lack it")
        if fact:
            root = other.get(key, ROOT)
            real = {h: fact(root, h, images.get(h, h)) for h in ids}
            if not any(real.values()):
                unproved.append(key)
            else:
                for h in ids:
                    if real[h] != (on[h] is not None):
                        bad.append(f"{key}: {h} {'has' if real[h] else 'lacks'} what `{want}` reads, and the "
                                   f"table says it {'has it' if on[h] else 'does not have it'}")
        for h in ids:
            if on[h] is not None:
                shows[h].append(key)
    if o.list:
        for h in ids:
            print(f"{h:11} {len(shows[h]):2}  {' '.join(shows[h])}")
    for key in unproved:
        bad.append(f"{key}: no handheld of this tree has what `{ROWS[key][0]}` reads")
    for b in bad:
        print(f"check-whatsnew: {b}", file=sys.stderr)
    return 1 if bad else 0


sys.exit(main())
