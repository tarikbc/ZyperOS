#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""The second card slot, the profile's word and the image's the same.

A handheld's profile says how many card slots it has (card_slots, and the
second one's printed name, slot2_name: src/device/<id>_profile.c). Its image
(plastron/buildroot/configs/<image>_defconfig, the handheld by
BR2_PLASTRON_DEVICE) must then carry plastron's cardslot, with the checks it
runs (fsck.fat from dosfstools, e2fsck from e2fsprogs; exfatprogs is there
already), and its board's etc/default/cardslot must name a disk and the same
slot. An image of a one-slot handheld carries none of it. Fails naming the
image and what is missing.

    python3 tools/cardslot-image-check.py"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BR = ROOT / "plastron" / "buildroot"


def profile(dev):
    """(card_slots, slot2_name) of src/device/<dev>_profile.c"""
    text = (ROOT / "src" / "device" / f"{dev}_profile.c").read_text()
    slots = re.search(r"\.card_slots\s*=\s*(\d+)", text)
    name = re.search(r'\.slot2_name\s*=\s*"([^"]*)"', text)
    return (int(slots.group(1)) if slots else 0, name.group(1) if name else "")


def options(text):
    on = set(re.findall(r"^(BR2_[A-Z0-9_]+)=y$", text, re.M))
    off = set(re.findall(r"^# (BR2_[A-Z0-9_]+) is not set$", text, re.M))
    return on, off


def facts(path):
    out = {}
    for line in path.read_text().splitlines():
        line = line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        k, v = line.split("=", 1)
        out[k.strip()] = v.strip().strip("\"'")
    return out


def main():
    fails, seen = [], 0
    for cfg in sorted((BR / "configs").glob("*_defconfig")):
        image = cfg.name[: -len("_defconfig")]
        text = cfg.read_text()
        m = re.search(r'^BR2_PLASTRON_DEVICE="([a-z0-9]+)"$', text, re.M)
        dev = m.group(1) if m else "pixel2"   # the package's default (Config.in)
        if not (ROOT / "src" / "device" / f"{dev}_profile.c").exists():
            continue
        seen += 1
        slots, name = profile(dev)
        on, off = options(text)
        has = "BR2_PACKAGE_CARDSLOT" in on
        default = BR / "board" / image / "rootfs-overlay" / "etc" / "default" / "cardslot"
        if slots not in (1, 2):
            fails.append(f"{dev}: its profile states no card_slots (1 or 2)")
            continue
        if slots == 2:
            for opt in ("BR2_PACKAGE_CARDSLOT", "BR2_PACKAGE_EXFATPROGS", "BR2_PACKAGE_DOSFSTOOLS",
                        "BR2_PACKAGE_DOSFSTOOLS_FSCK_FAT", "BR2_PACKAGE_E2FSPROGS"):
                if opt not in on:
                    fails.append(f"{cfg.name}: {dev} has a second card slot, so the image needs {opt}=y")
            if not default.exists():
                fails.append(f"{cfg.name}: no board/{image}/rootfs-overlay/etc/default/cardslot (DISK=, SLOT=)")
            else:
                f = facts(default)
                if not re.fullmatch(r"[a-z0-9]+", f.get("DISK", "")):
                    fails.append(f"{default.relative_to(ROOT)}: DISK= is not a disk's name")
                if f.get("SLOT") != name:
                    fails.append(f"{default.relative_to(ROOT)}: SLOT={f.get('SLOT')!r}, but {dev}'s profile "
                                 f"names its second slot {name!r}")
                if not f.get("CHECK_LOG", "").startswith("/mnt/SDCARD/"):
                    fails.append(f"{default.relative_to(ROOT)}: CHECK_LOG= is not on the system card")
        else:
            if has:
                fails.append(f"{cfg.name}: {dev} has one card slot, but the image carries cardslot")
            if default.exists():
                fails.append(f"board/{image}: an etc/default/cardslot for a handheld with one card slot")
    if not seen:
        fails.append("no image's defconfig names a handheld with a profile")
    for f in fails:
        print("FAIL", f)
    print(f"cardslot-image: {seen} images, {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
