#!/usr/bin/env python3
"""Each image a release builds carries its own board's package list
(plastron/buildroot/board/<board>/third-party-packages.md), as
Licenses/plastron-packages.md on the card:

    make check-licenses-list

Boards share a post-build script, so the list is the one its defconfig's
BR2_ROOTFS_POST_SCRIPT_ARGS names: the part of the script that fills the
folder is run as Buildroot runs it, with those, over an empty system, and
the file it leaves is compared. A finished image's folder is looked at the
same way:

    python3 tools/licenses-list-check.py BOARD LICENSES_FOLDER"""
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
    if not BOARDS:
        print("  FAIL: no released board found (tools/plastron_flavors.py)")
        return 1
    with tempfile.TemporaryDirectory() as tmp:
        carried = {b: licenses(b, tmp) for b in BOARDS}
    for b, wrong in carried.items():
        if wrong:
            print(f"  FAIL: the {b} image's Licenses folder has not board/{b}/third-party-packages.md: {wrong}")
    if any(carried.values()):
        print("name the board in its defconfig's BR2_ROOTFS_POST_SCRIPT_ARGS")
        return 1
    print(f"ok: each image's Licenses folder has its own board's list ({', '.join(BOARDS)})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
