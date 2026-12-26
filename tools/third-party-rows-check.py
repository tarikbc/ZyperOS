#!/usr/bin/env python3
"""Each handheld's package list (plastron/buildroot/board/<board>/
third-party-packages.md) has a row for every package its defconfig turns on
that any board's list names:

    make check-third-party-rows

The list is made from a release build's manifest (plastron's
scripts/third-party.py), and release.sh refuses a list that no longer
matches - at the very end of a release (the Smart Pro's lacked dav1d,
usbdrive and zyperos-eq on 2026-11-24). This finds that gap offline: a
package another board's list credits and this board's defconfig enables is
one this board's list must credit too. A package no list names yet is the
release build's to find.

And each image carries its own board's list, as Licenses/plastron-packages.md
on the card: the part of its post-build script that fills that folder is run
as Buildroot runs it, with the defconfig's BR2_ROOTFS_POST_SCRIPT_ARGS, over
an empty system, and the file it leaves is compared. A finished image's
folder is looked at the same way:

    python3 tools/third-party-rows-check.py BOARD LICENSES_FOLDER"""
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BR = os.path.join(ROOT, "plastron", "buildroot")
sys.path.insert(0, os.path.join(ROOT, "tools"))
from plastron_flavors import released_boards  # noqa: E402

# Each board a release builds, with its defconfig: the flavors with
# RELEASE=1 (tools/plastron_flavors.py)
BOARDS = released_boards()


def norm(name):
    return name.strip().lower().replace("_", "-")


def rows(board):
    with open(os.path.join(BR, "board", board, "third-party-packages.md"), encoding="utf-8") as f:
        return {norm(m.group(1)) for m in re.finditer(r"^\| ([^|]+?) \|", f.read(), re.M)} - {"package", "---"}


def enabled(board):
    with open(os.path.join(BR, "configs", board + "_defconfig"), encoding="utf-8") as f:
        return {norm(m.group(1)) for m in re.finditer(r"^BR2_PACKAGE_([A-Z0-9_]+)=y", f.read(), re.M)}


def setting(text, name):
    found = re.findall(rf'^{name}="([^"]*)"$', text, re.M)
    return found[-1] if found else ""


def own_list(board, folder):
    """'' where the Licenses folder has the board's list, else what it has"""
    try:
        with open(os.path.join(folder, "plastron-packages.md"), encoding="utf-8") as f:
            got = f.read()
    except OSError as e:
        return f"no plastron-packages.md ({e.strerror})"
    with open(os.path.join(BR, "board", board, "third-party-packages.md"), encoding="utf-8") as f:
        want = f.read()
    return "" if got == want else f'another list: "{got.splitlines()[0] if got else "an empty one"}"'


def licenses(board, tmp):
    """The Licenses folder the board's post-build script makes, run on its own:
    '' where it carries the board's list, else what is wrong"""
    with open(os.path.join(BR, "configs", BOARDS[board] + "_defconfig"), encoding="utf-8") as f:
        config = f.read()
    script = setting(config, "BR2_ROOTFS_POST_BUILD_SCRIPT").split(" ")[0].replace("$(BR2_EXTERNAL_PX2_PATH)", BR)
    with open(script, encoding="utf-8") as f:
        part = re.search(r'^SEED_CARD=.*?^fi$', f.read(), re.M | re.S)
    if not part or "Licenses" not in part.group(0):
        return f"{os.path.relpath(script, ROOT)} has no part that fills Licenses, from SEED_CARD= to its fi"
    target = os.path.join(tmp, board)
    card = os.path.join(target, "usr/share/zyperos/card")
    os.makedirs(card)
    r = subprocess.run(["sh", "-euc", part.group(0), script, target,
                        *setting(config, "BR2_ROOTFS_POST_SCRIPT_ARGS").split()],
                       env={**os.environ, "BR2_EXTERNAL_PX2_PATH": BR, "TARGET_DIR": target},
                       capture_output=True, text=True)
    if r.returncode:
        return f"{os.path.relpath(script, ROOT)} stopped: {r.stderr.strip()}"
    return own_list(board, os.path.join(card, "Licenses"))


def main():
    if len(sys.argv) == 3:
        wrong = own_list(*sys.argv[1:])
        print(f"  FAIL: {sys.argv[2]} has {wrong}" if wrong else f"ok: {sys.argv[2]} has board/{sys.argv[1]}'s list")
        return 1 if wrong else 0
    lists = {b: rows(b) for b in BOARDS}
    known = set().union(*lists.values())
    bad = 0
    for b in BOARDS:
        missing = sorted((enabled(BOARDS[b]) & known) - lists[b])
        for name in missing:
            bad += 1
            print(f"  FAIL: board/{b}/third-party-packages.md has no row for {name}, "
                  f"which configs/{b}_defconfig turns on")
    with tempfile.TemporaryDirectory() as tmp:
        carried = {b: licenses(b, tmp) for b in BOARDS}
    for b, wrong in carried.items():
        if wrong:
            print(f"  FAIL: the {b} image's Licenses folder has not board/{b}/third-party-packages.md: {wrong}")
    if any(carried.values()):
        print("name the board in its defconfig's BR2_ROOTFS_POST_SCRIPT_ARGS")
        return 1
    if bad:
        print("run plastron's make third-party after a release build, or add the row as the other boards have it")
        return 1
    print(f"ok: each board's package list credits every listed package its defconfig turns on ({len(known)} names)")
    print(f"ok: each image's Licenses folder has its own board's list ({', '.join(BOARDS)})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
