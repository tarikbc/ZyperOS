#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Every image a release builds carries Sync's engine, Syncthing.

Sync's row is there only where the engine is (src/sync_screen.c's
sync_row_here asks syncd_engine), so an image without
BR2_PACKAGE_SYNCTHING has no Sync at all, and nothing else says so: the
Smart Pro S's image came without it. Each board a release builds
(tools/plastron_flavors.py: the flavors with RELEASE=1, the list
plastron's build and tools/release.sh read) is held here, so a new
handheld's image cannot miss it either.

The one image left out is one whose handheld has no way to a network for
Sync to use, as its profile says: no Wi-Fi of its own or from an adapter
(wifi, DEV_WIFI_NONE) and no port that can be a host, for an adapter or a
phone's tethering (link_cable false).

    python3 tools/sync-image-check.py       (make check-sync)"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from plastron_flavors import has_network, released_images  # noqa: E402


def main():
    bad, held, left = [], [], []
    for image, dev, files in released_images():
        text = "\n".join(Path(f).read_text(encoding="utf-8") for f in files)
        if not has_network(dev):
            left.append(f"{image} ({dev}: no Wi-Fi and no host port)")
            continue
        held.append(image)
        if not re.search(r"^BR2_PACKAGE_SYNCTHING=y$", text, re.M):
            bad.append(f"  FAIL: configs/{image}_defconfig ({dev}) has no BR2_PACKAGE_SYNCTHING=y: "
                       f"Sync's row never shows on it")
    if not held:
        print("  FAIL: no released image found (tools/plastron_flavors.py)")
        return 1
    for line in bad:
        print(line)
    if bad:
        print("add Syncthing to it as the other images have it (configs/px2_defconfig) and its row to "
              "its board's third-party-packages.md")
        return 1
    print(f"ok: Syncthing in every released image with a network for Sync ({', '.join(held)})"
          + (f"; none for {', '.join(left)}" if left else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
