#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Every image a release builds carries Private Network's Meshnet program,
and its kernel the tunnel it needs.

The row is there only where a program is (src/mesh_screen.c's mesh_row_here),
so an image without BR2_PACKAGE_ZYPER_MESHNET has no Private Network, and
nothing else says so; with the program and no CONFIG_TUN it says Could Not
Connect for ever. The kernel's own config says the second: the file the
defconfig names with its fragments, or, for a kernel built outside
Buildroot, the board's defconfig or the last of its patches to name it. A
module will do only where Buildroot builds the kernel and installs its
modules: the launcher loads it (src/meshd.c).

The program's files are this repository's, copied into a downloaded source,
so its package names them as <PKG>_PLASTRON_INPUTS: plastron/scripts/build.sh
builds it again when one changed, and an image never carries the old program.

And each program's source has its sum in the package's .hash file, which
Buildroot only warns about when there is none; the file the package takes
from llt-proto is of the commit meshnet/program/Cargo.lock builds with.

The program leaves the handheld's name server as it is: libtelio has one of
its own, which only enable_magic_dns() starts, and no line of meshnet/ calls
it.

    python3 tools/mesh-image-check.py       (make check-mesh)"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from plastron_flavors import BR, has_network, released_images  # noqa: E402

BR = Path(BR)


def last_word(texts):
    """y, m or n: what the last line on CONFIG_TUN says, in configs or in
    patches (a line a patch takes away says nothing)"""
    word = "n"
    for text in texts:
        for m in re.finditer(r"^[+ ]?(?:CONFIG_TUN=([ym])|# CONFIG_TUN is not set)$", text, re.M):
            word = m.group(1) or "n"
    return word


def tun(image, text):
    """(y, m or n, the file that says it)"""
    named = [BR / m for m in re.findall(
        r"^BR2_LINUX_KERNEL_(?:CUSTOM_CONFIG_FILE|CONFIG_FRAGMENT_FILES)=\"\$\(BR2_EXTERNAL_PX2_PATH\)/([^\" ]+)\"$",
        text, re.M)]
    if named:
        return last_word(f.read_text(encoding="utf-8") for f in named), named[0]
    linux = BR / "board" / image / "linux"
    own = sorted(linux.glob("*_defconfig"))
    files = own or sorted((linux / "patches").glob("*.patch"))
    word = last_word(f.read_text(encoding="utf-8", errors="replace") for f in files)
    return ("n" if word == "m" else word), own[0] if own else linux / "patches"


def sums():
    """What is wrong with the programs' own sources"""
    bad = []
    for mk in sorted(BR.glob("package/zyper-*/zyper-*.mk")):
        text = mk.read_text(encoding="utf-8")
        version = re.search(r"^ZYPER_\w+_VERSION = (\S+)$", text, re.M).group(1)
        hashes = mk.with_suffix(".hash")
        have = hashes.read_text(encoding="utf-8") if hashes.is_file() else ""
        for name in [rf"{mk.stem}-{re.escape(version)}-\w+\.tar\.gz"] + \
                [re.escape(u.rsplit("/", 1)[1]) for u in re.findall(r"_EXTRA_DOWNLOADS = (\S+)$", text, re.M)]:
            if not re.search(rf"^sha256  [0-9a-f]{{64}}  {name}$", have, re.M):
                bad.append(f"{hashes.relative_to(BR)} has no sum for {name}: the source is taken as it comes")
        own = re.search(r"^ZYPER_\w+_SRC = (/zyperos/\S+)$", text, re.M)
        if own and not re.search(r"^ZYPER_\w+_PLASTRON_INPUTS = ", text, re.M):
            bad.append(f"{mk.relative_to(BR)} does not name what it takes from {own.group(1)} in _PLASTRON_INPUTS: "
                       f"an output that is kept keeps the old program")
        pin = re.search(r"^ZYPER_MESHNET_LLT_PROTO = (\S+)$", text, re.M)
        lock = BR.parent.parent / "meshnet/program/Cargo.lock"
        if pin and f"llt-proto.git?tag=v1.0.0#{pin.group(1)}\"" not in lock.read_text(encoding="utf-8"):
            bad.append(f"{mk.relative_to(BR)} takes ens.proto of another llt-proto than {lock.name} names")
    return bad


def name_server():
    """Where the Meshnet program starts libtelio's own name server"""
    top = BR.parent.parent
    files = sorted((top / "meshnet").glob("*.rs"))
    if not files:
        return ["meshnet/ has no program to read"]
    return [f"{f.relative_to(top)}:{n} starts libtelio's own name server: the handheld keeps its own"
            for f in files for n, line in enumerate(f.read_text(encoding="utf-8").splitlines(), 1)
            if "enable_magic_dns" in line.split("//")[0]]


def main():
    bad, held = sums(), []
    bad += name_server()
    for image, dev, files in released_images():
        if not has_network(dev):
            continue
        held.append(image)
        text = "\n".join(Path(f).read_text(encoding="utf-8") for f in files)
        if not re.search(r"^BR2_PACKAGE_ZYPER_MESHNET=y$", text, re.M):
            bad.append(f"configs/{image}_defconfig ({dev}) has no BR2_PACKAGE_ZYPER_MESHNET=y: "
                       f"Private Network's row never shows on it")
        word, where = tun(image, text)
        if word == "n":
            bad.append(f"{where.relative_to(BR)} ({dev}) leaves the kernel without CONFIG_TUN: "
                       f"Private Network never connects on it")
    if not held:
        bad.append("no released image found (tools/plastron_flavors.py)")
    for line in bad:
        print("  FAIL: " + line)
    if bad:
        return 1
    print(f"ok: the Meshnet program and the kernel's tunnel in every released image with a network ({', '.join(held)})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
