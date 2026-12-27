#!/usr/bin/env python3
"""Each handheld's package list (plastron/buildroot/board/<board>/
third-party-packages.md) has a row for every package its config turns on
that any board's list names, or that is plastron's own (its package/
folder):

    make check-third-party-rows

The list is made from a release build's manifest (plastron's
scripts/third-party.py), and release.sh refuses a list that no longer
matches - at the very end of a release (the Smart Pro's lacked dav1d,
usbdrive and zyperos-eq on 2026-11-24). This finds that gap offline: a
package another board's list credits and this board's defconfig enables is
one this board's list must credit too. A board's config is its defconfig and
the changes to it for ZyperOS's image (board/<board>/<board>.config, which
build.sh merges after it), where the R36S's first program is turned on. A
package from elsewhere that no list names yet is the release build's to find.

The rows stand in the order of their names, each name once, as third-party.py
writes them: release.sh compares the list whole, so a row in another place
stops the release too (the Pixel 2's crusty-mesa, before cairo).

And no defconfig turns on a package of plastron's own whose "depends on"
names another of them that this defconfig has not: the ports' part and
ZyperOS's part come over a defconfig after it was read, so the line was
dropped by then, with nothing said, and the package was in no image."""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BR = os.path.join(ROOT, "plastron", "buildroot")
sys.path.insert(0, os.path.join(ROOT, "tools"))
from plastron_flavors import released_boards  # noqa: E402

# Each board a release builds, with its defconfig: the flavors with
# RELEASE=1 (tools/plastron_flavors.py)
BOARDS = released_boards()


def norm(name):
    return name.strip().lower().replace("_", "-")


def written(board):
    """The names of a board's list as they stand in it, its heading left out"""
    with open(os.path.join(BR, "board", board, "third-party-packages.md"), encoding="utf-8") as f:
        return [n for n in re.findall(r"^\| ([^|]+?) \|", f.read(), re.M) if n != "Package"]


def rows(board):
    return {norm(n) for n in written(board)}


def misplaced(names):
    """The first two neighbours third-party.py's sorted() would not write so"""
    return next(((a, b) for a, b in zip(names, names[1:]) if a >= b), None)


def configs(board):
    """The defconfig, then the board's own changes to it, where it has some"""
    own = os.path.join("board", board, board + ".config")
    return [os.path.join("configs", BOARDS[board] + "_defconfig")] + [own] * os.path.exists(os.path.join(BR, own))


def turned_on(text, on):
    """What is on after these lines: a later one counts over an earlier"""
    for m in re.finditer(r"^(# )?BR2_PACKAGE_([A-Z0-9_]+)(=y| is not set|=n)$", text, re.M):
        (on.add if m.group(3) == "=y" else on.discard)(norm(m.group(2)))
    return on


def enabled(board):
    on = set()
    for c in configs(board):
        with open(os.path.join(BR, c), encoding="utf-8") as f:
            turned_on(f.read(), on)
    return on


def own():
    """plastron's own packages: no list has to name one first"""
    p = os.path.join(BR, "package")
    return {norm(d) for d in os.listdir(p) if os.path.exists(os.path.join(p, d, d + ".mk"))}


def gaps(on, known, credited):
    return sorted((on & known) - credited)


def self_test():
    """A package only the board's own config turns on, with no row, is found;
    with its row, or turned off there, it is not"""
    on = turned_on("# a comment\nBR2_PACKAGE_ZYSTART=y\nBR2_PACKAGE_ZYSTART_DEVICE=\"r36s\"\n", {"splash"})
    off = turned_on("# BR2_PACKAGE_SPLASH is not set\n", {"splash"})
    return (gaps(on, {"splash", "zystart"}, {"splash"}) == ["zystart"] and
            gaps(on, {"splash", "zystart"}, {"splash", "zystart"}) == [] and off == set())


def own_packages():
    """plastron's own packages: what each depends on and what it selects,
    those of its own among them alone"""
    needs, brings = {}, {}
    folder = os.path.join(BR, "package")
    for d in sorted(os.listdir(folder)):
        path = os.path.join(folder, d, "Config.in")
        if not os.path.exists(path):
            continue
        name = None
        with open(path, encoding="utf-8") as f:
            for line in f:
                word = line.split()
                if not word:
                    continue
                if word[0] in ("config", "menuconfig"):
                    name = word[1]
                    needs[name], brings[name] = [], []
                elif word[0] == "help" or not line[0].isspace():
                    name = None
                elif name and word[:2] == ["depends", "on"]:
                    needs[name].append(line.split("#")[0].split(None, 2)[2].strip())
                elif name and word[0] == "select":
                    brings[name].append(word[1])
    return needs, brings


def dropped(text, needs, brings):
    """The packages of its own a defconfig turns on and loses again, each
    with what it waits for"""
    on = set(re.findall(r"^(BR2_PACKAGE_[A-Z0-9_]+)=y", text, re.M))
    more = set(on)
    while more:
        more = {b for p in more for b in brings.get(p, [])} - on
        on |= more
    out = []
    for p in sorted(on & needs.keys()):
        for want in needs[p]:
            # "A || B" wants one of them; what is not plastron's own is
            # Buildroot's to know
            names = [n.strip() for n in want.split("||")]
            if all(n in needs and n not in on for n in names):
                out.append((p, want))
    return out


def main():
    lists = {b: rows(b) for b in BOARDS}
    known = set().union(*lists.values()) | own()
    if not self_test():
        print("  FAIL: the check no longer finds a package that only a board's own config turns on")
        return 1
    bad = 0
    for b in BOARDS:
        for name in gaps(enabled(b), known, lists[b]):
            bad += 1
            print(f"  FAIL: board/{b}/third-party-packages.md has no row for {name}, "
                  f"which {' or '.join(configs(b))} turns on")
    needs, brings = own_packages()
    lost = 0
    for name in sorted(os.listdir(os.path.join(BR, "configs"))):
        with open(os.path.join(BR, "configs", name), encoding="utf-8") as f:
            for package, want in dropped(f.read(), needs, brings):
                lost += 1
                print(f"  FAIL: configs/{name} turns on {package}, which depends on {want}: the "
                      f"defconfig has not that one, so the package is in no image (select it in Config.in)")
    if bad:
        print("run plastron's make third-party after a release build, or add the row as the other boards have it")
    moved = 0
    for b in BOARDS:
        pair = misplaced(written(b))
        if pair:
            moved += 1
            print(f"  FAIL: board/{b}/third-party-packages.md has {pair[1]} after {pair[0]}: the rows stand in "
                  f"the order of their names, each once, or release.sh refuses the list")
    if bad or lost or moved:
        return 1
    print(f"ok: each board's package list credits every listed package its defconfig turns on ({len(known)} names), "
          f"in the order a release writes them")
    return 0


if __name__ == "__main__":
    sys.exit(main())
