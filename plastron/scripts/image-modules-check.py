#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Every kernel module a handheld's system needs is in its image.

A driver built as a module is a file of its own in the root. When it is not
there nothing says so: the USB headphones stay silent, the Wi-Fi adapter is
not seen, a port has no room under /. A root whose modules came from another
kernel build than its Image has exactly that.

Two halves:

  image-modules-check.py                      the sources (make check-image-modules)
  image-modules-check.py --target ROOT ...    an image's root (post-image-slots.sh)

The sources, for every handheld in config/handhelds with an image of its own,
and QEMU's: each module that a program or a start script loads by its name
(NAMES below, and each insmod in the board's start scripts) is built into the
handheld's kernel, or is a module that gets into its root. A modprobe or an
insmod in the tree that this check cannot place fails. A TrimUI's kernel is
built outside Buildroot and its root gets only the modules a package names, so
there each =m of the kernel's settings must be one of those too; the others'
=m all go in, which the second half proves.

An image's root:

- each module that the kernel's build made (its modules.order: every =m of
  its settings) is in /lib/modules, with its line in modules.dep, which
  modprobe reads;
- each =m of the handheld's settings in this repository is in the settings
  that kernel was built with (one that the kernel's own configure step
  dropped would otherwise go without a word);
- each .ko of a package that builds or carries drivers is in the root;
- each name the programs and the root's own start scripts load is there, as
  a file or built in;
- the kernel on the card is that build's, not another one's.

  --build DIR     Buildroot's build folder (BUILD_DIR)
  --images DIR    its images folder (BINARIES_DIR)
  --br-config F   its .config (BR2_CONFIG)
  --kernel-config F   with --target alone, for a root with no build folder
                      beside it: the settings of the kernel it will run with
"""
import argparse
import filecmp
import glob
import os
import re
import subprocess
import sys
import tempfile

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
BR = "plastron/buildroot"
# An image is made with plastron alone at hand (its folder is /src there), so
# the root's half reads nothing outside it
BUILDROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "buildroot")

# Loaded by name from a program, or by the kernel for one: (module, its
# option, the Buildroot package that brings what loads it (!X: every system
# without X; QEMU's runs no port on its own root), or None for every handheld,
# the file and the words in it that load it, what a player loses).
NAMES = (
    ("tun", "TUN", "ZYPER_MESHNET", "src/meshd.c", "modprobe tun", "Private Network"),
    ("ext4", "EXT4_FS", "CARDSLOT", BR + "/package/cardslot/src/card.c", '"ext4"', "a second card in ext4"),
    ("exfat", "EXFAT_FS", None, BR + "/package/cardslot/src/card.c", '"exfat"', "the games"),
    ("vfat", "VFAT_FS", None, BR + "/package/cardslot/src/card.c", '"vfat"', "the boot partition"),
    ("overlay", "OVERLAY_FS", "!PX2SIM", "tools/portroot.c", "overlay", "a port's own root"),
    ("zram", "ZRAM", None, BR + "/package/zyperos/zyperos-zram", "zram", "the swap in memory, a port's modprobe zram"),
    ("px2sim_hw", None, "PX2SIM", BR + "/package/px2sim/src/px2sim.c", '"px2sim_hw"', "the simulated buttons"),
    ("virtio_input", "VIRTIO_INPUT", "PX2SIM", BR + "/package/px2sim/src/px2sim.c", '"virtio_input"',
     "the simulator's keys"),
)
# Loaded by the device's alias (usbrole), where the system has modprobe's
# files: the kernels that Buildroot builds
BY_ALIAS = (("snd-usb-audio", "SND_USB_AUDIO", "USB headphones and DACs"),)

# The TrimUIs' kernels are built by scripts/build-*-kernel.sh, and their roots
# get the modules their package names, no others. What each option of their
# settings makes, so that a new =m there is not left behind without a word.
# None: a module that is built and not wanted.
TRIMUI_OPTIONS = {
    "BT": ("bluetooth",),
    "BT_RFCOMM": ("rfcomm",),
    "BT_HCIUART": ("hci_uart",),
    "CFG80211": ("cfg80211",),
    "JOYSTICK_BRICK_PAD": ("brick-pad",),
    "XR829_WLAN": ("xr829_mac", "xr829_core", "xr829_wlan"),
    "XR_BT_LPM": ("xradio_btlpm",),
    "XR_BT_FDI": ("xradio_btfdi",),
    "MAC80211": None,   # the XR829's driver has its own, xr829_mac
    "AIC8800_WLAN_SUPPORT": ("aic8800_bsp", "aic8800_fdrv"),
    "AIC8800_BTLPM_SUPPORT": ("aic8800_btlpm",),
}
# The three that the kernel's own options make in both kernels
INSMOD_OPTIONS = {"bluetooth": "BT", "rfcomm": "BT_RFCOMM", "hci_uart": "BT_HCIUART"}

fails = 0


def ok(text):
    print(f"  ok   {text}")


def bad(text):
    global fails
    fails += 1
    print(f"  FAIL {text}")


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def norm(name):
    """A module's name as the kernel compares it: a path's last part, with no
    .ko (or .o, as modules.order says it) and - and _ the same."""
    return re.sub(r"\.k?o(\.\w+)?$", "", os.path.basename(name.strip())).replace("-", "_")


def options(texts):
    """{option: value}, the last word on each across the files, 'n' for
    "is not set"."""
    got = {}
    for text in texts:
        for m in re.finditer(r"^(?:CONFIG_(\w+)=(.*)|# CONFIG_(\w+) is not set)$", text, re.M):
            got[m[1] or m[3]] = m[2] if m[1] else "n"
    return got


def packages(texts):
    got = {}
    for text in texts:
        for m in re.finditer(r"^(?:BR2_PACKAGE_(\w+)=(.*)|# BR2_PACKAGE_(\w+) is not set)$", text, re.M):
            got[m[1] or m[3]] = m[2] if m[1] else "n"
    return {k for k, v in got.items() if v == "y"}


def needed(package, pkgs):
    """A line of NAMES against a system's packages; None, a root alone, whose
    packages nobody said: a handheld's, so all but the simulator's."""
    if package is None:
        return True
    if pkgs is None:
        return package != "PX2SIM"
    return package[1:] not in pkgs if package[0] == "!" else package in pkgs


def runs(name, inittab):
    """Whether a start script runs on this system. The Smart Pro S's root has
    the Brick's own (init.d/brick) for its functions alone: its inittab
    starts init.d/smartpros."""
    return name != "brick" or "/etc/init.d/brick" in inittab


def insmods(text):
    """(names, lines not understood) of a start script's insmods: by name
    ($L/dc_sunxi.ko), or in a loop (for m in A B; do ... insmod $M/$m.ko)."""
    names, odd, loop = [], [], {}
    for line in text.splitlines():
        code = line.split("#", 1)[0] if line.lstrip().startswith("#") else line
        m = re.match(r"\s*for (\w+) in ([\w -]+);", code)
        if m:
            loop[m[1]] = m[2].split()
        if not re.search(r"(^|[;&|({]|\|\||&&)\s*insmod\s", code):
            continue
        m = re.search(r"insmod\s+\S*/(\$?)([\w-]+)\.ko\b", code)
        if m and not m[1]:
            names.append(m[2])
        elif m and m[2] in loop:
            names += loop[m[2]]
        else:
            odd.append(line.strip())
    return names, odd


# ---------------------------------------------------------------- the sources

def sh_kernel_configs(device, scratch):
    """The settings files of a handheld's kernel, as every kernel check finds
    them (tools/kernelcfg.sh)."""
    script = ("PLASTRON_BOARDS=plastron/buildroot/board; . plastron/scripts/flavor.sh; . tools/kernelcfg.sh; "
              'if kernel_configs "$1" "$2"; then printf "%s\\n" "$KCFG"; else echo "$KWHY" >&2; exit 1; fi')
    r = subprocess.run(["sh", "-c", script, "sh", device, scratch], cwd=REPO, capture_output=True, text=True)
    return (r.stdout.split(), None) if r.returncode == 0 else (None, r.stderr.strip())


def flavors():
    """{device: flavor's lines as a dict}, QEMU's among them."""
    got = {}
    for path in sorted(glob.glob(os.path.join(REPO, BR, "board/*/*.flavor"))):
        fl = dict(re.findall(r"^(\w+)=(.*)$", read(path), re.M))
        device = fl.get("DEVICE") or ("qemu" if path.endswith("/qemu.flavor") else None)
        if device:
            got[device] = fl
    return got


def kmods(pkgs):
    """The modules a TrimUI's package puts in its root, (package, names)."""
    for path in sorted(glob.glob(os.path.join(BUILDROOT, "package/*-kmods/*.mk"))):
        name = os.path.basename(path)[:-3].upper().replace("-", "_")
        if name in pkgs:
            m = re.search(r"^%s_FILES = ((?:.*\\\n)*.*)$" % name, read(path), re.M)
            return name, [norm(f) for f in m[1].replace("\\\n", " ").split()] if m else []
    return None, []


def tracked(*paths):
    r = subprocess.run(["git", "ls-files", "-z", "--", *paths], cwd=REPO, capture_output=True, text=True)
    if r.returncode == 0 and r.stdout:
        return [p for p in r.stdout.split("\0") if p]
    return [os.path.relpath(os.path.join(d, f), REPO) for p in paths
            for d, _, fs in os.walk(os.path.join(REPO, p)) for f in fs]


def static_names():
    """The names in NAMES are still loaded where it says, and no modprobe of
    another name is in the tree."""
    for name, _, _, path, words, _ in NAMES:
        full = os.path.join(REPO, path)
        if not os.path.isfile(full) or words not in read(full):
            bad(f"{path} no longer has {words}, which loads {name}: put NAMES right in this script")
    known = {norm(n[0]) for n in NAMES}
    seen = 0
    for path in tracked("src", "sd", BR + "/board", BR + "/package"):
        full = os.path.join(REPO, path)
        if path.endswith((".patch", ".md", ".txt", ".png", ".dts", ".dtsi")) or not os.path.isfile(full):
            continue
        for line in read(full).splitlines():
            if line.lstrip().startswith(("#", "*", "/*", "//")):
                continue
            for m in re.finditer(r"\bmodprobe(?:\"\s*,)?\s+(?:-\w+\s+)*\"?([A-Za-z]\w[\w-]*)", line):
                if m[1] == "modprobe":   # execl's own argv[0]; the alias follows
                    continue
                seen += 1
                if norm(m[1]) not in known:
                    bad(f"{path} loads {m[1]} with modprobe, which this script's NAMES does not have")
    ok(f"{seen} modprobes by name in the tree are all known here") if seen else \
        bad("no modprobe found in the tree: this check reads nothing")


def static_device(device, flavor, scratch):
    br_files = [os.path.join(REPO, BR, "configs", flavor["DEFCONFIG"])]
    br_files += [os.path.join(REPO, BR, "board", f) for f in flavor.get("FRAGMENTS", "").split()]
    texts = [read(f) for f in br_files]
    pkgs = packages(texts)
    if device == "qemu":
        files, why = [BR + "/board/qemu/linux.config"], None
    else:
        files, why = sh_kernel_configs(device, scratch)
    if files is None:
        return bad(f"{device}: {why}")
    opts = options([read(os.path.join(REPO, f)) for f in files])
    own = any(re.search(r"^BR2_LINUX_KERNEL=y$", t, re.M) for t in texts)
    before = fails

    carried_by, carried = kmods(pkgs)
    wants = [(n, o, why) for n, o, p, _, _, why in NAMES if o and needed(p, pkgs)]
    if own and "USBROLE" in pkgs:
        wants += list(BY_ALIAS)
    for name, option, what in wants:
        value = opts.get(option, "n")
        if value == "y" or (value == "m" and (own or norm(name) in carried)):
            continue
        bad(f"{device}: CONFIG_{option}={value}" +
            (", and nothing puts its module in the root" if value == "m" else "") + f" (what is lost without {name}: {what})")

    modules = [o for o, v in sorted(opts.items()) if v == "m"]
    if not own:
        if not modules:
            bad(f"{device}: its kernel's settings have no =m: this check read none")
        for option in modules:
            if option not in TRIMUI_OPTIONS:
                bad(f"{device}: CONFIG_{option}=m makes a module this check does not know, and {carried_by or 'no package'} "
                    "takes only those it names: add it there and to TRIMUI_OPTIONS in this script")
            for name in TRIMUI_OPTIONS.get(option) or ():
                if norm(name) not in carried:
                    bad(f"{device}: CONFIG_{option}=m makes {name}.ko, which {carried_by or 'no package'} does not put in the root")

    # The start scripts' insmods: the board's overlays, in their order
    overlay = [m for t in texts for m in re.findall(r'^BR2_ROOTFS_OVERLAY="(.*)"$', t, re.M)]
    scripts, inittab = {}, ""
    for d in (overlay[-1].replace("$(BR2_EXTERNAL_PX2_PATH)", BR).split() if overlay else []):
        for path in glob.glob(os.path.join(REPO, d, "etc/init.d/*")):
            scripts[os.path.basename(path)] = path
        if os.path.isfile(os.path.join(REPO, d, "etc/inittab")):
            inittab = read(os.path.join(REPO, d, "etc/inittab"))
    loaded = 0
    for base, path in sorted(scripts.items()):
        if not runs(base, inittab):
            continue
        names, odd = insmods(read(path))
        rel = os.path.relpath(path, REPO)
        for line in odd:
            bad(f"{rel} has an insmod this check cannot read: {line}")
        for name in names:
            loaded += 1
            if norm(name) not in carried:
                bad(f"{device}: {rel} loads {name}.ko, which {carried_by or 'no package'} does not put in the root")
            option = INSMOD_OPTIONS.get(name)
            if option and opts.get(option) != "m":
                bad(f"{device}: {rel} loads {name}.ko, and its kernel has CONFIG_{option}={opts.get(option, 'n')}")
    if carried and not loaded:
        bad(f"{device}: {carried_by} puts modules in the root and no start script loads one: this check read none")
    # and what the package takes, the kernel's build script leaves for it
    if carried:
        built = {norm(m) for m in re.findall(r"([\w-]+\.ko)\b", "\n".join(
            line for line in read(os.path.join(REPO, "plastron/scripts", {
                "BRICK_KMODS": "build-brick-kernel.sh"}.get(carried_by, "build-smartpros-kernel.sh"))).splitlines()
            if not line.lstrip().startswith("#")))}
        for name in carried:
            if name not in built:
                bad(f"{device}: {carried_by} takes {name}.ko, which the kernel's build script does not leave")
    if fails == before:
        ok(f"{device}: {len(wants)} modules loaded by name are in its kernel or its root" +
           (f", and {loaded} of its start scripts" if loaded else "") +
           ("" if own else f"; each of its kernel's {len(modules)} =m is placed"))


def static():
    static_names()
    images = [w[0] for w in (line.split("#")[0].split() for line in
                             read(os.path.join(REPO, "config/handhelds")).splitlines()) if len(w) == 1]
    fl = flavors()
    if len(images) < 2:
        bad("config/handhelds names no handhelds: this check read none")
    with tempfile.TemporaryDirectory() as scratch:
        for device in images + ["qemu"]:
            if device in fl:
                static_device(device, fl[device], scratch)
            else:
                bad(f"{device}: no flavor in {BR}/board says DEVICE={device}")


# ------------------------------------------------------------- an image's root

def root_modules(root, release=None):
    """Of the kernel RELEASE's folder in /lib/modules, or of all: (names of every module file, names with a line in modules.dep, names
    built in, the /lib/modules folders)"""
    files, dep, builtin = set(), set(), set()
    dirs = [d for d in glob.glob(os.path.join(root, "lib/modules", release or "*")) if os.path.isdir(d)]
    for d in dirs:
        for top, _, names in os.walk(d):
            files |= {norm(n) for n in names if re.search(r"\.ko(\.\w+)?$", n)}
        for name, into in (("modules.dep", dep), ("modules.builtin", builtin)):
            path = os.path.join(d, name)
            if os.path.isfile(path):
                into |= {norm(line.split(":")[0]) for line in read(path).splitlines() if line.strip()}
    return files, dep, builtin, dirs


def kernel_trees(build):
    """Buildroot's kernel's own folder: linux-*, less linux-headers-* and
    linux-firmware-*, which are no kernel build."""
    return [d for d in sorted(glob.glob(os.path.join(build, "linux-*")))
            if os.path.isfile(os.path.join(d, ".config")) and os.path.isdir(os.path.join(d, "arch"))]


def lack(names, have, what):
    gone = sorted(set(names) - set(have))
    if gone:
        bad(f"{len(gone)} of {what}: {' '.join(gone)}")
    return not gone


def check_target(root, build=None, images=None, br_config=None, kernel_config=None):
    own = bool(br_config) and bool(re.search(r"^BR2_LINUX_KERNEL=y$", read(br_config), re.M))
    # The kernel's own build. A kept output may still have the folder of the
    # version before: the one whose Image is on the card
    trees = kernel_trees(build) if own else []
    image = os.path.join(images or "", "Image")
    if images and os.path.isfile(image):
        trees = [t for t in trees if os.path.isfile(os.path.join(t, "arch/arm64/boot/Image")) and
                 filecmp.cmp(image, os.path.join(t, "arch/arm64/boot/Image"), False)]
    release = None
    if own and len(trees) != 1:
        bad(f"{len(trees)} kernel builds in {build} made {image}, not one: the root's modules are of another kernel")
    elif own:
        ok(f"the kernel on the card is {os.path.basename(trees[0])}'s")
        path = os.path.join(trees[0], "include/config/kernel.release")
        release = read(path).strip() if os.path.isfile(path) else None
        if not release:
            bad(f"{path} does not say the kernel's release")
    files, dep, builtin, dirs = root_modules(root, release)
    if release and not dirs:
        bad(f"the root has no /lib/modules/{release}, the kernel's own")
    pkgs = packages([read(br_config)]) if br_config else None
    # A module of no use: modprobe looks in modules.dep alone
    if len(dirs) > 1:
        bad(f"the root has {len(dirs)} folders in /lib/modules ({' '.join(map(os.path.basename, dirs))}): "
            "the kernel reads its own alone")
    if dirs:
        lack(files, dep, "the root's modules have no line in modules.dep, so modprobe does not find them") and \
            ok(f"each of the {len(files)} modules in /lib/modules has its line in modules.dep")
    opts = {}
    if kernel_config:
        opts = options([read(kernel_config)])
    if own and len(trees) == 1:
        tree = trees[0]
        opts = options([read(os.path.join(tree, ".config"))])
        order = os.path.join(tree, "modules.order")
        made = [line for line in read(order).splitlines() if line.strip()] if os.path.isfile(order) else []
        asked = sum(v == "m" for v in opts.values())
        if asked and not made:
            bad(f"the kernel's settings have {asked} modules and its modules.order names none")
        elif lack(map(norm, made), files, "the modules this kernel's build made are not in the root"):
            ok(f"the {len(made)} modules this kernel's build made are in the root")
        # The settings of this repository, which the kernel's configure step
        # may have changed
        br = read(br_config)
        named = []
        for key in ("CUSTOM_CONFIG_FILE", "CONFIG_FRAGMENT_FILES"):
            m = re.search(r'^BR2_LINUX_KERNEL_%s="(.*)"$' % key, br, re.M)
            named += m[1].split() if m else []
        named = [os.path.join(BUILDROOT, f.replace("$(BR2_EXTERNAL_PX2_PATH)/", "")) for f in named]
        said = options([read(f) for f in named if os.path.isfile(f)])
        dropped = [o for o, v in said.items() if v == "m" and opts.get(o, "n") == "n"]
        if not said:
            bad("the kernel's settings files are not where the Buildroot config says")
        elif lack(dropped, (), "the settings' modules are not in the kernel that was built"):
            ok(f"each of the {sum(v == 'm' for v in said.values())} modules the settings ask is in that kernel")

    # Drivers of packages: every .ko one leaves in its build folder
    if build and pkgs is not None:
        for mk in sorted(glob.glob(os.path.join(BUILDROOT, "package/*/*.mk"))) + ["rtl8188eu.mk"]:
            name = os.path.basename(mk)[:-3]
            drivers = name.endswith("-kmods") or name == "rtl8188eu" or "$(eval $(kernel-module))" in read(mk)
            if not drivers or name.upper().replace("-", "_") not in pkgs:
                continue
            dirs_ = [d for d in glob.glob(os.path.join(build, name + "-*"))
                     if re.match(re.escape(name) + r"-[0-9a-f.]*[0-9a-f]|" + re.escape(name) + "-local",
                                 os.path.basename(d))]
            made = {norm(f) for d in dirs_ for top, _, fs in os.walk(d) for f in fs if f.endswith(".ko")}
            if name.endswith("-kmods"):    # its folder is a copy of the kernel's images; what it takes, its .mk says
                made = set(kmods(pkgs)[1])
            have = files | {norm(f) for f in glob.glob(os.path.join(root, "usr/lib/*/*.ko"))}
            if not made:
                bad(f"the package {name} is in the image and left no driver in {build}")
            elif lack(made, have, f"{name}'s drivers are not in the root"):
                ok(f"{name}: its {len(made)} drivers are in the root")

    # What the programs load, and the root's own start scripts
    wants = [(n, o, why) for n, o, p, _, _, why in NAMES if needed(p, pkgs)]
    if dirs and (pkgs is None or "USBROLE" in pkgs):
        wants += list(BY_ALIAS)
    if dirs:
        before = fails
        for name, option, what in wants:
            value = opts.get(option) if opts else None
            if norm(name) in files and value != "n":
                continue
            if norm(name) in builtin and value in (None, "y"):
                continue
            bad(f"no {name} in the root" + (f", and its kernel has CONFIG_{option}={value or 'n'}" if opts else "") +
                f" (what is lost: {what})")
        if fails == before:
            ok(f"the {len(wants)} modules that programs load by name are in the root or its kernel")
    loaded, before = [], fails
    inittab = os.path.join(root, "etc/inittab")
    inittab = read(inittab) if os.path.isfile(inittab) else ""
    for path in sorted(glob.glob(os.path.join(root, "etc/init.d/*"))):
        if not os.path.isfile(path) or not runs(os.path.basename(path), inittab):
            continue
        text = read(path)
        names, odd = insmods(text)
        for line in odd:
            bad(f"/etc/init.d/{os.path.basename(path)} has an insmod this check cannot read: {line}")
        folders = set(re.findall(r"^[ML]=(/usr/lib/[\w-]+)$", text, re.M))
        for name in names:
            loaded.append(name)
            if not any(os.path.isfile(root + d + "/" + name + ".ko") for d in folders):
                bad(f"/etc/init.d/{os.path.basename(path)} loads {name}.ko, which is not in {' '.join(folders)}")
    if loaded and fails == before:
        ok(f"the {len(loaded)} modules the start scripts load are in the root")
    if not dirs and not loaded:
        bad(f"{root} has no /lib/modules and no start script that loads a module: is it an image's root?")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--target", help="an image's root (TARGET_DIR)")
    ap.add_argument("--build", help="Buildroot's build folder (BUILD_DIR)")
    ap.add_argument("--images", help="Buildroot's images folder (BINARIES_DIR)")
    ap.add_argument("--br-config", help="Buildroot's .config (BR2_CONFIG)")
    ap.add_argument("--kernel-config", help="the settings of the kernel a root with no build folder will run with")
    a = ap.parse_args()
    if a.target:
        if bool(a.build) != bool(a.br_config):
            ap.error("--build and --br-config go together")
        check_target(a.target.rstrip("/"), a.build, a.images, a.br_config, a.kernel_config)
    else:
        static()
    print(f"image-modules: {fails} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
