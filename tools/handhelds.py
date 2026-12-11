#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The handhelds in the tree (config/handhelds), for the tools that name
every one, and the check that every list of them agrees.

    from handhelds import ids          every handheld's id, in config/handhelds' order
    from handhelds import images       the ones with an image of their own
    from handhelds import panel        a handheld's panel as the launcher reads it
    python3 tools/handhelds.py list    every handheld's id, one a line
    python3 tools/handhelds.py images  the ones with an image of their own
    python3 tools/handhelds.py carried IMAGE  the ones IMAGE's image carries
    python3 tools/handhelds.py image ID  the image that runs handheld ID: its
                                       own, or the one that carries it (its
                                       kernel, its device tree, its charger)
    python3 tools/handhelds.py header  src/device/handhelds.h as it should be
    python3 tools/handhelds.py check   make check-devicegen runs it

A line "id image" is a handheld that another's image carries (the R36S
Plus, the R36S's board with a 1:1 panel): it is in ids(), with its own
profile, and not in images(), as it has no build of its own.

check fails, saying what to do, when:
  - config/handhelds has a line that is not one id or "id image", an id
    twice, or an image that is not a handheld with an image of its own
    listed above it;
  - a handheld has no src/device/<id>_profile.c, or one with an image of
    its own no <id>_build.c, sd/<id>/ or config/device/<id>.mk and .system;
  - a src/device/*_profile.c or *_build.c, or a config/device file, is a
    handheld's that config/handhelds does not list (desktop_profile.c is
    the host's, not a handheld's);
  - config/devices (the released ones) names one that is not listed;
  - src/device/handhelds.h is not what config/handhelds says (make
    device-files writes it)."""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LIST = ROOT / "config" / "handhelds"
HEADER = ROOT / "src" / "device" / "handhelds.h"
ID = re.compile(r"^[a-z][a-z0-9]*$")
HOST = "desktop"


def read_carried(path=LIST):
    """(rows, errors): (id, image) in order, the image the id's own where it
    has one, and what is wrong with the file"""
    out, errors, seen = [], [], set()
    for n, line in enumerate(path.read_text().splitlines(), 1):
        words = line.split("#", 1)[0].split()
        if not words:
            continue
        where = f"{path.relative_to(ROOT)}:{n}"
        if len(words) > 2 or not all(ID.match(w) for w in words):
            errors.append(f"{where}: '{' '.join(words)}' is not one id, or an id and the handheld whose image "
                          "carries it (lower case letters and digits)")
            continue
        word, image = words[0], words[-1]
        if word in seen:
            errors.append(f"{where}: {word} twice")
        elif image != word and (image, image) not in out:
            errors.append(f"{where}: {word}'s image is {image}'s, which is not a handheld with an image of its "
                          "own listed above it")
        else:
            seen.add(word)
            out.append((word, image))
    if not out:
        errors.append(f"{path.relative_to(ROOT)}: no handheld")
    return out, errors


def read(path=LIST):
    """(ids, errors): every id in order, and what is wrong with the file"""
    rows, errors = read_carried(path)
    return [d for d, _ in rows], errors


def rows():
    """(id, image) for every handheld, in config/handhelds' order"""
    out, errors = read_carried()
    if errors:
        raise SystemExit("\n".join(errors))
    return out


def ids():
    """Every handheld in the tree, in config/handhelds' order: what the
    shots and the checks wear"""
    return [d for d, _ in rows()]


def images():
    """The handhelds with an image of their own: a build, a card folder and
    config/device files"""
    return [d for d, image in rows() if d == image]


PANEL = re.compile(r"\.panel_w\s*=\s*(\d+),\s*\.panel_h\s*=\s*(\d+),\s*\.turn\s*=\s*(\d+)")


def panel(dev):
    """(w, h): a handheld's panel as the launcher reads it, its profile's
    .panel_w and .panel_h turned by its .turn (dmode_surface, Diatom's
    surface and desk mode's window too); None when its profile does not say
    them in that order"""
    path = ROOT / "src" / "device" / f"{dev}_profile.c"
    m = PANEL.search(path.read_text(encoding="utf-8")) if path.exists() else None
    if not m:
        return None
    w, h, turn = (int(g) for g in m.groups())
    return (h, w) if turn % 180 else (w, h)


def header(names, own, carried=()):
    by = {d: [c for c, image in carried if image == d and c != d] for d in own}
    return (
        "/* SPDX-License-Identifier: GPL-3.0-only */\n"
        "/* The handhelds in the tree, in config/handhelds' order: written from it\n"
        " * by tools/handhelds.py (make device-files). Do not edit; change\n"
        " * config/handhelds and write it again (make check-devicegen holds it).\n"
        " *\n"
        " * ZY_HANDHELDS(X) calls X(id) once a handheld, so a list of every one is\n"
        " * made from the one list: src/profile.c's linked profiles, profile.h's\n"
        " * externs. ZY_IMAGES(X) calls it once a handheld with an image of its\n"
        " * own: build.h's externs, tools/devicegen.c's builds.\n"
        " *\n"
        " * ZY_CARRIED_BY_<image>(X) calls it once a handheld that image carries\n"
        " * (a line \"id image\"), and is empty for an image that carries none: a\n"
        " * device build links its own profile and these (mk/cross.mk names the\n"
        " * macro), and wears the one the boot names (src/profile.c). */\n"
        "#ifndef ZYPEROS_DEVICE_HANDHELDS_H\n"
        "#define ZYPEROS_DEVICE_HANDHELDS_H\n"
        "\n"
        "#define ZY_HANDHELDS(X) " + " ".join(f"X({d})" for d in names) + "\n"
        "#define ZY_IMAGES(X) " + " ".join(f"X({d})" for d in own) + "\n"
        + "".join(f"#define ZY_CARRIED_BY_{d}(X)" + "".join(f" X({c})" for c in by[d]) + "\n" for d in own)
        + "\n"
        "#endif\n"
    )


def check():
    bad = []
    carried, errors = read_carried()
    bad += errors
    names = [d for d, _ in carried]
    own = [d for d, image in carried if d == image]
    dev = ROOT / "src" / "device"
    for d, image in carried:
        need = [dev / f"{d}_profile.c"]
        if d == image:
            need += [dev / f"{d}_build.c", ROOT / "sd" / d,
                     ROOT / "config" / "device" / f"{d}.mk", ROOT / "config" / "device" / f"{d}.system"]
        for p in need:
            if not p.exists():
                bad.append(f"{d}: no {p.relative_to(ROOT)} (docs/porting.md says what each one is)")
    for pattern, suffix, listed in (("*_profile.c", "_profile.c", names), ("*_build.c", "_build.c", own)):
        for p in sorted(dev.glob(pattern)):
            d = p.name[: -len(suffix)]
            if d != HOST and d not in listed:
                bad.append(f"{p.relative_to(ROOT)}: {d} is not in config/handhelds"
                           + (" with an image of its own" if d in names else ""))
    for p in sorted((ROOT / "config" / "device").glob("*")):
        if p.stem not in own:
            bad.append(f"{p.relative_to(ROOT)}: {p.stem} is not in config/handhelds with an image of its own")
    released, errors = read(ROOT / "config" / "devices")
    bad += errors
    for d in released:
        if d not in own:
            bad.append(f"config/devices: {d} is released but not in config/handhelds with an image of its own")
    if not HEADER.exists() or HEADER.read_text() != header(names, own, carried):
        bad.append(f"{HEADER.relative_to(ROOT)} is not what config/handhelds says (make device-files)")
    for line in bad:
        print(f"  FAIL {line}")
    if bad:
        return 1
    others = [f"{d} on {image}'s" for d, image in carried if d != image]
    print(f"ok: config/handhelds lists {len(names)} handhelds ({', '.join(names)}), each with its profile, "
          f"and {len(own)} images, each with its build, card folder and config/device files"
          + (f" ({', '.join(others)})" if others else "") + ", and src/device/handhelds.h is what it says")
    return 0


def main(argv):
    what = argv[1] if len(argv) > 1 else "list"
    if what == "list":
        print("\n".join(ids()))
        return 0
    if what == "images":
        print("\n".join(images()))
        return 0
    if what == "carried" and len(argv) > 2:
        print("\n".join(d for d, image in rows() if image == argv[2] and d != image))
        return 0
    if what == "image" and len(argv) == 3:
        for d, image in rows():
            if d == argv[2]:
                print(image)
                return 0
        print(f"handhelds.py: {argv[2]} is not in config/handhelds", file=sys.stderr)
        return 1
    if what == "header":
        sys.stdout.write(header(ids(), images(), rows()))
        return 0
    if what == "check":
        return check()
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
