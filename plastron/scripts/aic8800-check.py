#!/usr/bin/env python3
"""An image's root has what an AIC8800D80 USB Wi-Fi adapter needs.

package/aic8800 builds AIC's out-of-tree USB driver against the image's
kernel and installs the chip's USB firmware and a usb_modeswitch config for
the USB drive these adapters show first. This holds what a build put in the
root (TARGET_DIR), so an image without them is not made
(board/px2/post-image.sh, board/r36s/post-image.sh):

- modules.alias sends the chip as it starts (a69c:8d80) to aic_load_fw, which
  uploads the firmware, and the chip with its firmware running (a69c:8d81,
  vendor interface) to aic8800_fdrv: usbrole loads a module by the device's
  alias, as udev would;
- every firmware file aic8800.mk lists is in /lib/firmware/aic8800D80 with
  its SHA-256 (the folder the driver asks the kernel's loader in);
- /etc/usb_modeswitch.d has an eject config for each id aic8800.mk names.

The expected lists are read from aic8800.mk, the one place they are written.

  aic8800-check.py --target DIR
"""
import argparse
import glob
import hashlib
import os
import re
import sys

PLASTRON = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
MK = os.path.join(PLASTRON, "buildroot", "package", "aic8800", "aic8800.mk")

# (alias as modules.alias writes it, module), from the driver's id tables:
# aic_load_fw/aicwf_usb.c (USB_DEVICE(USB_VENDOR_ID_AIC, 0x8D80)) and
# aic8800_fdrv/aicwf_usb.c (USB_DEVICE_AND_INTERFACE_INFO(.., 0x8d81,
# 0xff, 0xff, 0xff))
ALIASES = (
    ("usb:vA69Cp8D80d*dc*dsc*dp*ic*isc*ip*in*", "aic_load_fw"),
    ("usb:vA69Cp8D81d*dc*dsc*dp*icFFiscFFipFFin*", "aic8800_fdrv"),
)

fails = 0


def ok(msg):
    print(f"  ok   {msg}")


def bad(msg):
    global fails
    fails += 1
    print(f"  FAIL {msg}")


def mk_lists():
    text = open(MK).read().replace("\\\n", " ")
    fw = re.search(r"^AIC8800_FIRMWARE = (.*)$", text, re.M)
    ids = re.search(r"^AIC8800_STORAGE_IDS = (.*)$", text, re.M)
    if not fw or not ids:
        sys.exit(f"aic8800-check: {MK} has no AIC8800_FIRMWARE or AIC8800_STORAGE_IDS")
    firmware = [entry.split(":") for entry in fw.group(1).split()]
    return firmware, ids.group(1).split()


def check_target(root):
    firmware, ids = mk_lists()
    aliases = glob.glob(os.path.join(root, "lib", "modules", "*", "modules.alias"))
    if len(aliases) != 1:
        bad(f"{root}: not one lib/modules/*/modules.alias ({len(aliases)})")
        lines = []
    else:
        lines = open(aliases[0]).read().splitlines()
    for alias, module in ALIASES:
        if f"alias {alias} {module}" in lines:
            ok(f"modules.alias sends {alias.split('d*')[0]} to {module}")
        else:
            bad(f"modules.alias has no '{alias} {module}': usbrole loads nothing for that adapter")
    for name, want in firmware:
        path = os.path.join(root, "lib", "firmware", "aic8800D80", name)
        if not os.path.isfile(path):
            bad(f"no /lib/firmware/aic8800D80/{name}: the AIC8800D80 does not start")
            continue
        got = hashlib.sha256(open(path, "rb").read()).hexdigest()
        if got == want:
            ok(f"/lib/firmware/aic8800D80/{name}, its SHA-256 as aic8800.mk says")
        else:
            bad(f"/lib/firmware/aic8800D80/{name} is {got}, not {want}")
    for i in ids:
        path = os.path.join(root, "etc", "usb_modeswitch.d", f"a69c:{i}")
        if os.path.isfile(path) and "StandardEject=1" in open(path).read().split("\n"):
            ok(f"/etc/usb_modeswitch.d/a69c:{i} ejects that USB drive")
        else:
            bad(f"no eject config /etc/usb_modeswitch.d/a69c:{i}: that adapter stays a USB drive")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--target", required=True, help="the image's root (TARGET_DIR)")
    args = ap.parse_args()
    check_target(args.target)
    print(f"aic8800: {fails} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
