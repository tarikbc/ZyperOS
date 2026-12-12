#!/usr/bin/env python3
"""Built-in Wi-Fi on the R36S clones with Rockchip's RK915 (make check-r36s-rk915).

The RK915 is an SDIO Wi-Fi chip soldered on the RK3326's sdio slot of some
R36S-family clone boards (R36 Ultra, K36S, R36T, XF35H, XF40H and others).
What it takes, all of which this holds:

- the driver and its firmware: package/rk915, Rockchip's driver as
  github.com/ImanolBarba/rk915 has it at one commit, with plastron's patches,
  built as a module against the image's kernel, and the chip's two firmware
  files from the same commit, each checked by its SHA-256 before it is
  installed in /lib/firmware; turned on in the R36S's image alone;
- the kernel's side: the two 9-r36s-rk915 patches (dw_mmc's slot property,
  the core's quirk for the chip's function tuple), and a config with the
  wireless stack, the slot's controller, mmc-pwrseq-simple, the firmware
  loader and the OTP the MAC comes from, and without the WILC1000's SDIO
  driver, whose ids the RK915 answers with;
- the device tree the boards include, board/r36s/dts/rk3326-rk915.dtsi:
  the chip's enable line on GPIO0_A2 as the slot's mmc-pwrseq-simple, the
  slot non-removable and SDIO-only at 50 MHz, supports-rk915, and the chip's
  node wifi@1;
- its loading: usbrole loads the driver by the card's SDIO alias.

Host Python, no device. And three more, on what a build made:

  --dtb FILE [--dtc DTC]     a built tree has the chip as above, with its
                             interrupt (a board's tree gives it)
  --kernel SRC --dtc DTC     the dtsi laid on ZyperOS's R36S tree in a
                             probe tree, built with the kernel's dtc, then
                             --dtb on it (scripts/build-r36s-kernel.sh)
  --target DIR               an image's root has rk915.ko for the chip's
                             alias, and both firmware files with their sums
                             (board/r36s/post-image.sh)
"""
import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile

PLASTRON = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
BR = os.path.join(PLASTRON, "buildroot")
BOARD = os.path.join(BR, "board")
PKG = os.path.join(BR, "package", "rk915")
DTSI = os.path.join(BOARD, "r36s", "dts", "rk3326-rk915.dtsi")
R36S_DTS = "rk3326-gameconsole-r36s-zyperos.dts"
PATCHES = os.path.join(BOARD, "px2", "patches", "linux")
CONFIG = os.path.join(BOARD, "px2", "linux.config")
FRAGMENT = os.path.join(BOARD, "r36s", "linux-r36s.fragment")
USBROLE = os.path.join(BR, "package", "usbrole", "src")

COMMIT = "bf237144d8fde7dffaef1777350b23d5d40d0920"
FIRMWARE = {
    "rk915_fw.bin": "f2d3a67176eaf06bce02a50ffc292c89c5f02fe33ba66daf18dec3389377e9e4",
    "rk915_patch.bin": "d63f8d62e0ae0d7b21fd7b031a6e8360bcf90b722516c7e1278ed72c2e62c275",
}
# The ids the RK915 answers with (the driver's sdio_device_id table),
# Microchip's WILC1000's
ALIAS = "sdio:c*v0296d5347*"

failed = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what)
    if not ok:
        failed.append(what)


def read(path):
    with open(path, errors="replace") as f:
        return f.read()


def block(text, head):
    """The body of the first node that starts with head, to its closing brace."""
    i = text.find(head)
    if i < 0:
        return ""
    i = text.find("{", i)
    depth, j = 0, i
    while j < len(text):
        if text[j] == "{":
            depth += 1
        elif text[j] == "}":
            depth -= 1
            if not depth:
                return text[i + 1:j]
        j += 1
    return ""


def config_values(*paths):
    """CONFIG_X -> its value, the last word on each across the files in order
    ("n" for "# CONFIG_X is not set")."""
    out = {}
    for path in paths:
        for line in read(path).splitlines():
            m = re.match(r"^(CONFIG_\w+)=(.*)$", line)
            if m:
                out[m.group(1)] = m.group(2)
                continue
            m = re.match(r"^# (CONFIG_\w+) is not set$", line)
            if m:
                out[m.group(1)] = "n"
    return out


def static():
    # The package, on the R36S's image alone
    defconfigs = os.path.join(BR, "configs")
    for name in sorted(os.listdir(defconfigs)):
        on = re.search(r"^BR2_PACKAGE_RK915=y$", read(os.path.join(defconfigs, name)), re.M) is not None
        if name == "r36s_defconfig":
            check(on, "r36s_defconfig turns the rk915 package on")
        else:
            check(not on, "%s leaves the rk915 package off" % name)
    check('source "$BR2_EXTERNAL_PX2_PATH/package/rk915/Config.in"' in read(os.path.join(BR, "Config.in")),
          "plastron's Config.in has the rk915 package")

    mk = read(os.path.join(PKG, "rk915.mk"))
    check(re.search(r"^RK915_VERSION = %s$" % COMMIT, mk, re.M) is not None,
          "rk915.mk pins the driver's commit, %s" % COMMIT[:12])
    check("RK915_SITE = $(call github,ImanolBarba,rk915,$(RK915_VERSION))" in mk,
          "rk915.mk fetches it from github.com/ImanolBarba/rk915")
    check(re.search(r"^RK915_LICENSE = GPL-2\.0-only \(driver\), PROPRIETARY \(rk915_fw\.bin, rk915_patch\.bin\)$",
                    mk, re.M) is not None,
          "rk915.mk says the driver is GPL-2.0-only and the firmware proprietary")
    check("$(eval $(kernel-module))" in mk, "rk915.mk builds the driver as a module of the image's kernel")
    for name, sha in FIRMWARE.items():
        check("%s:%s" % (name, sha) in mk, "rk915.mk names %s with its SHA-256 %s..." % (name, sha[:12]))
    check("RK915_POST_EXTRACT_HOOKS += RK915_CHECK_FIRMWARE" in mk and "sha256sum -c" in mk and "exit 1" in mk,
          "rk915.mk stops the build when a firmware file is not those bytes")
    check("$(TARGET_DIR)/lib/firmware/" in mk and "RK915_POST_INSTALL_TARGET_HOOKS += RK915_INSTALL_FIRMWARE" in mk,
          "rk915.mk installs the firmware in /lib/firmware")
    hashes = read(os.path.join(PKG, "rk915.hash"))
    check(re.search(r"^sha256\s+[0-9a-f]{64}\s+rk915-%s\.tar\.gz$" % COMMIT, hashes, re.M) is not None,
          "rk915.hash has the tarball of that commit")
    check(re.search(r"^sha256\s+[0-9a-f]{64}\s+LICENSE$", hashes, re.M) is not None,
          "rk915.hash has its LICENSE")
    pkg_patches = sorted(f for f in os.listdir(PKG) if f.endswith(".patch"))
    series = "".join(read(os.path.join(PKG, f)) for f in pkg_patches)
    check("-MODULE_IMPORT_NS" in series and "+\t\tret = request_firmware(&fw, name, dev);" in series,
          "the driver's patches load the firmware through the kernel's loader, opening no file")
    check("-\tfp = filp_open(path, O_RDWR | O_CREAT, 0644);" in series,
          "the driver's patches take out the kernel's own write of a file")

    # The kernel's side
    p1 = read(os.path.join(PATCHES, "9-r36s-rk915-1-dw-mmc-slot.patch"))
    check('+\tif (device_property_read_bool(dev, "supports-rk915"))' in p1
          and "+#define MMC_CAP2_WIFI_RK915\t(1 << 29)" in p1,
          "9-r36s-rk915-1: the slot's supports-rk915 sets MMC_CAP2_WIFI_RK915")
    check(p1.count("MMC_CAP2_WIFI_RK915") >= 4 and "SDMMC_CMD_PRV_DAT_WAIT" in p1 and "SDMMC_CLKEN_LOW_PWR" in p1,
          "9-r36s-rk915-1: dw_mmc waits for data before an RK915's CMD52 and never stops its clock")
    p2 = read(os.path.join(PATCHES, "9-r36s-rk915-2-sdio-funce-quirk.patch"))
    check('+\tSDIO_FIXUP_COMPATIBLE("rockchip,rk915", add_quirk,' in p2
          and "+\t\t\t      MMC_QUIRK_BROKEN_FUNCE)," in p2,
          "9-r36s-rk915-2: the FUNCE quirk goes by the chip's compatible, not its (WILC1000's) ids")
    check("+\tif (mmc_card_broken_funce(card)) {" in p2 and "+\t\tfunc->max_blksize = 512;" in p2,
          "9-r36s-rk915-2: with it, 512-byte blocks and the tuple's bytes not read")

    cfg = config_values(CONFIG, FRAGMENT)
    for opt, want in (("CONFIG_MODULES", ("y",)), ("CONFIG_CFG80211", ("y", "m")),
                      ("CONFIG_MAC80211", ("y", "m")), ("CONFIG_MMC", ("y",)),
                      ("CONFIG_MMC_DW_ROCKCHIP", ("y",)), ("CONFIG_PWRSEQ_SIMPLE", ("y",)),
                      ("CONFIG_FW_LOADER", ("y",)), ("CONFIG_OF", ("y",)),
                      ("CONFIG_NVMEM_ROCKCHIP_OTP", ("y",))):
        got = cfg.get(opt, "n")
        check(got in want, "the R36S's kernel config has %s=%s (%s)" % (opt, got, "/".join(want)))
    check(cfg.get("CONFIG_WILC1000_SDIO", "n") == "n",
          "the R36S's kernel builds no WILC1000 SDIO driver, which would take the RK915's ids")

    # The device tree the boards include
    dtsi = read(DTSI)
    pwrseq = block(dtsi, "rk915_pwrseq: rk915-pwrseq {")
    check('compatible = "mmc-pwrseq-simple";' in pwrseq
          and "reset-gpios = <&gpio0 RK_PA2 GPIO_ACTIVE_LOW>;" in pwrseq
          and "post-power-on-delay-ms = <200>;" in pwrseq,
          "rk3326-rk915.dtsi: the chip's enable, GPIO0_A2, is an mmc-pwrseq-simple held 200 ms")
    sdio = block(dtsi, "&sdio {")
    for line in ("mmc-pwrseq = <&rk915_pwrseq>;", "non-removable;", "no-sd;", "no-mmc;",
                 "supports-rk915;", "max-frequency = <50000000>;", "bus-width = <4>;",
                 "/delete-property/ cd-gpios;", 'status = "okay";'):
        check(line in sdio, "rk3326-rk915.dtsi's sdio slot: %s" % line)
    wifi = block(dtsi, "rk915: wifi@1 {")
    check('compatible = "rockchip,rk915";' in wifi and "reg = <1>;" in wifi,
          "rk3326-rk915.dtsi: the chip's node, wifi@1, compatible rockchip,rk915")
    check('nvmem-cell-names = "soc-id";' in wifi and "nvmem-cells = <&cpu_id>;" in wifi,
          "rk3326-rk915.dtsi: its MAC from the SoC's id (cpu_id)")

    # Its loading: by the card's alias, at boot and when it comes
    rule = read(os.path.join(USBROLE, "rule.c"))
    check('!strncmp(alias, "sdio:", 5)' in rule, "usbrole loads a driver for an SDIO card's alias")
    role = read(os.path.join(USBROLE, "usbrole.c"))
    check('opendir("/sys/bus/sdio/devices")' in role and "load_present_sdio();" in role,
          "usbrole loads the driver of an SDIO card the kernel found at boot")


def dtc_text(dtb, dtc):
    out = subprocess.run([dtc, "-q", "-I", "dtb", "-O", "dts", dtb], capture_output=True, text=True)
    if out.returncode:
        check(False, "dtc reads %s: %s" % (dtb, out.stderr.strip()))
        return ""
    return out.stdout


def check_dtb(dtb, dtc):
    text = dtc_text(dtb, dtc)
    if not text:
        return
    name = os.path.basename(dtb)
    # The power sequence's node, its properties in any order (an overlay laid
    # by fdtoverlay or U-Boot writes them in another than dtc's)
    seq = next((m for m in re.finditer(r"(\w[\w-]*) \{([^{}]*)\};", text)
                if 'compatible = "mmc-pwrseq-simple";' in m.group(2)), None)
    body = seq.group(2) if seq else ""
    ph = re.search(r"phandle = <(0x[0-9a-f]+)>;", body)
    check(seq is not None and re.search(r"reset-gpios = <0x[0-9a-f]+ 0x02 0x01>;", body) is not None
          and "post-power-on-delay-ms = <0xc8>;" in body,
          "%s: an mmc-pwrseq-simple on GPIO0_A2, active low, 200 ms" % name)
    sdio = block(text, "mmc@ff380000 {")
    check(ph is not None and ("mmc-pwrseq = <%s>;" % ph.group(1)) in sdio,
          "%s: the sdio slot's mmc-pwrseq is it" % name)
    for line in ("non-removable;", "no-sd;", "no-mmc;", "supports-rk915;", 'status = "okay";'):
        check(line in sdio, "%s: the sdio slot has %s" % (name, line))
    # A card detect is read only on a removable slot (mmc_of_parse,
    # drivers/mmc/core/host.c): a clone board's overlay cannot delete the
    # clone tree's, and non-removable leaves it unread
    check("cd-gpios" not in sdio or "non-removable;" in sdio,
          "%s: the sdio slot reads no card detect (none, or the slot non-removable)" % name)
    wifi = block(sdio, "wifi@1 {")
    check('compatible = "rockchip,rk915";' in wifi and "reg = <0x01>;" in wifi,
          "%s: the slot's wifi@1 is the RK915" % name)
    check("interrupts-extended = " in wifi or "interrupts = " in wifi,
          "%s: the RK915's interrupt is given" % name)
    check('nvmem-cell-names = "soc-id";' in wifi, "%s: the RK915's MAC from the SoC's id" % name)


PROBE = """// The R36S's tree with the RK915's, as an RK915 board's tree would lay it
#include "%s"
#include "rk3326-rk915.dtsi"

&rk915 {
\tinterrupts-extended = <&gpio0 RK_PA1 IRQ_TYPE_EDGE_RISING>;
};
"""


def check_kernel(src, dtc):
    """The dtsi on ZyperOS's R36S tree, built as the kernel builds its trees."""
    work = tempfile.mkdtemp(prefix="rk915-probe-")
    try:
        dts_dir = os.path.join(src, "arch", "arm64", "boot", "dts", "rockchip")
        with open(os.path.join(work, "rk915-probe.dts"), "w") as f:
            f.write(PROBE % R36S_DTS)
        pre = os.path.join(work, "rk915-probe.pre")
        cmd = ["cpp", "-nostdinc", "-I", dts_dir, "-I", os.path.join(src, "include"),
               "-I", os.path.join(src, "arch", "arm64", "boot", "dts"),
               "-I", os.path.join(src, "scripts", "dtc", "include-prefixes"),
               "-undef", "-D__DTS__", "-x", "assembler-with-cpp", "-o", pre,
               os.path.join(work, "rk915-probe.dts")]
        r = subprocess.run(cmd, capture_output=True, text=True)
        check(r.returncode == 0, "the probe tree preprocesses%s" % (": " + r.stderr.strip() if r.returncode else ""))
        if r.returncode:
            return
        dtb = os.path.join(work, "rk915-probe.dtb")
        r = subprocess.run([dtc, "-q", "-@", "-I", "dts", "-O", "dtb", "-o", dtb, pre],
                           capture_output=True, text=True)
        check(r.returncode == 0, "rk3326-rk915.dtsi builds on %s%s" % (R36S_DTS, ": " + r.stderr.strip() if r.returncode else ""))
        if r.returncode == 0:
            check_dtb(dtb, dtc)
    finally:
        shutil.rmtree(work, ignore_errors=True)


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 16), b""):
            h.update(chunk)
    return h.hexdigest()


def check_target(root):
    for name, sha in FIRMWARE.items():
        path = os.path.join(root, "lib", "firmware", name)
        ok = os.path.isfile(path) and not os.path.islink(path)
        check(ok, "the root has /lib/firmware/%s" % name)
        if ok:
            got = sha256(path)
            check(got == sha, "its /lib/firmware/%s is the expected file (SHA-256 %s...)" % (name, got[:12]))
    mods = os.path.join(root, "lib", "modules")
    kos = []
    for dirpath, _, files in os.walk(mods):
        kos += [os.path.join(dirpath, f) for f in files if f == "rk915.ko"]
    check(len(kos) == 1, "the root has one rk915.ko: %s" % ", ".join(os.path.relpath(k, root) for k in kos))
    for ko in kos:
        with open(ko, "rb") as f:
            data = f.read()
        check(("alias=" + ALIAS).encode() + b"\0" in data, "rk915.ko is for the chip's alias, %s" % ALIAS)
        for name in FIRMWARE:
            check(("firmware=" + name).encode() + b"\0" in data, "rk915.ko asks for %s" % name)
        aliases = os.path.join(os.path.dirname(os.path.dirname(ko)), "modules.alias")
        if not os.path.isfile(aliases):
            aliases = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(ko))), "modules.alias")
        check(os.path.isfile(aliases) and ("alias %s rk915" % ALIAS) in read(aliases),
              "modules.alias sends the alias to rk915, so modprobe finds it")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--dtb", help="a built device tree to hold to the chip's lines")
    ap.add_argument("--kernel", help="a patched kernel tree with the R36S's trees in it")
    ap.add_argument("--dtc", default="dtc", help="the dtc to use")
    ap.add_argument("--target", help="an image's root to look for the driver and firmware in")
    a = ap.parse_args()
    if a.dtb:
        check_dtb(a.dtb, a.dtc)
    elif a.kernel:
        check_kernel(a.kernel, a.dtc)
    elif a.target:
        check_target(a.target)
    else:
        static()
    if failed:
        print("r36s-rk915-check: %d failed" % len(failed))
        return 1
    print("r36s-rk915-check: all held")
    return 0


if __name__ == "__main__":
    sys.exit(main())
