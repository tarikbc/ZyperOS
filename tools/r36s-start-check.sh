#!/bin/sh
# The R36S's start, from POWER to the home (docs/devices/r36s.md, "What it
# does differently from a release"): what makes its panel light early, its
# boot card's tuning short, and its log say where the time went. Each part
# below is read from the files as they are, and the log's two functions run
# on this computer against a stand-in kernel log and device tree.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot/board
F=$B/r36s/linux-r36s.fragment
C=$B/px2/linux.config
Z=$B/r36s/dts/rk3326-gameconsole-r36s-zyperos.dts
P=$B/px2/dts/rk3326s-gkd-pixel2.dts
D=sd/r36s/device.sh
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=${TMPDIR:-/tmp}/r36s-start-check.$$
trap 'rm -rf "$T"' EXIT
mkdir -p "$T"

# Lines that are not comments: no // lines, no /* */ blocks
code() { sed -e 's#//.*##' "$1" | awk '/\/\*/ { c = 1 } !c { print } /\*\// { c = 0 }'; }
# A node's body in a tree: the lines from "NAME {" to its "};"
node() { code "$1" | awk -v n="$2" 'index($0, n " {") == 1 { on = 1; next } on && /^};/ { exit } on'; }
# A shell function of device.sh, alone
fn() { awk -v f="$1() {" 'index($0, f) == 1 { on = 1 } on { print } on && /^}/ { exit }' "$D"; }

# 1. The panel lights from the DRM bind, as on the Pixel 2: the R36S's
# kernel takes the Pixel 2's config, whose default DRM client is fbdev, and
# its fragment names no client of its own. The kernel's patch 6 runs the
# first client's setup from a work item and then sets fbdev's mode, which
# powers the panel (0.66 s on panel 4v22) while the start carries on. The
# fragment had DRM's log client, which never set a mode: the splash's own
# mode-set powered the panel, after init, and the panel lit at 1.43 to
# 1.77 s, not the Pixel 2's 0.89 to 0.95 (2026-12-03).
grep -q '^BR2_LINUX_KERNEL_CUSTOM_CONFIG_FILE="$(BR2_EXTERNAL_PX2_PATH)/board/px2/linux.config"$' \
	plastron/buildroot/configs/r36s_defconfig &&
	grep -q '^BR2_LINUX_KERNEL_CONFIG_FRAGMENT_FILES="$(BR2_EXTERNAL_PX2_PATH)/board/r36s/linux-r36s.fragment"$' \
		plastron/buildroot/configs/r36s_defconfig &&
	grep -q '^BR2_LINUX_KERNEL_PATCH="$(BR2_EXTERNAL_PX2_PATH)/board/px2/patches/linux"$' \
		plastron/buildroot/configs/r36s_defconfig &&
	ok "the R36S's kernel: the Pixel 2's config and patches, its fragment over them" ||
	bad "r36s_defconfig no longer builds the Pixel 2's config and patches with board/r36s/linux-r36s.fragment"
grep -qx 'CONFIG_DRM_FBDEV_EMULATION=y' "$C" &&
	grep -qx 'CONFIG_DRM_CLIENT_DEFAULT_FBDEV=y' "$C" &&
	grep -qx 'CONFIG_DRM_CLIENT_DEFAULT="fbdev"' "$C" &&
	ok "the Pixel 2's config: fbdev, the default DRM client" ||
	bad "board/px2/linux.config's default DRM client is not fbdev (CONFIG_DRM_CLIENT_DEFAULT_FBDEV, DRM_FBDEV_EMULATION)"
if grep -E '^CONFIG_DRM_CLIENT|^CONFIG_DRM_FBDEV_EMULATION|^# CONFIG_DRM_FBDEV_EMULATION' "$F" > "$T/clients"; then
	bad "the R36S's fragment picks its own DRM client, so the splash powers the panel after init: $(tr '\n' ' ' < "$T/clients")"
else
	ok "the R36S's fragment names no DRM client of its own (no log client)"
fi
grep -q 'drm_fb_helper_restore_fbdev_mode_unlocked(drm_dev->fb_helper, false);' \
	$B/px2/patches/linux/6-px2-drm-rockchip-async-client-setup.patch &&
	grep -q 'schedule_work(&private->client_setup_work);' \
		$B/px2/patches/linux/6-px2-drm-rockchip-async-client-setup.patch &&
	ok "kernel patch 6 sets fbdev's mode from a work item at the DRM bind" ||
	bad "board/px2/patches/linux/6 no longer sets fbdev's mode from its work item"

# The start's files are unpacked by several readers at once: more than one
# squashfs decompressor, straight into the page cache. What counts is the
# config the kernel is built with, not the fragment: olddefconfig drops a line
# of it without a word. So the build holds the two together itself
# (external.mk, kernel-fragment-check.sh), and this holds that it does, on a
# made config with the fragment's lines and on one that kept one decompressor.
V=plastron/scripts/kernel-fragment-check.sh
grep -E '^CONFIG_|^# CONFIG_[A-Za-z0-9_]+ is not set$' "$F" > "$T/made"
sed -e 's/^CONFIG_SQUASHFS_COMPILE_DECOMP_MULTI=y$/# CONFIG_SQUASHFS_COMPILE_DECOMP_MULTI is not set/' \
	-e 's/^# CONFIG_SQUASHFS_COMPILE_DECOMP_SINGLE is not set$/CONFIG_SQUASHFS_COMPILE_DECOMP_SINGLE=y/' "$T/made" > "$T/single"
grep -qx 'CONFIG_SQUASHFS_FILE_DIRECT=y' "$T/made" && grep -qx 'CONFIG_SQUASHFS_COMPILE_DECOMP_MULTI=y' "$T/made" &&
	sh $V "$T/made" "$F" 2> /dev/null && ! sh $V "$T/single" "$F" 2> /dev/null &&
	grep -q '^LINUX_PRE_BUILD_HOOKS += R36S_LINUX_CHECK_FRAGMENT ' plastron/buildroot/external.mk &&
	ok "the R36S's kernel unpacks its root on more than one core, and the build stops when its config does not hold that" ||
	bad "the R36S's kernel has one squashfs decompressor again, or the build no longer holds its config to the fragment ($V)"

# The RK817's 3 A limit on the battery's current, on after every power-up,
# is off from the kernel's first settings of the chip, as Rockchip's own
# loader has it (docs/devices/r36s.md, "The battery's current limit"), on
# every handheld with these patches: over it the supply gives way and the
# RK817 restarts the handheld. Bit 3 alone, never the whole register.
L=$B/px2/patches/linux/9-px2-rk817-discharge-limit.patch
grep -q '^+	{ RK817_PMIC_BAT_DISCHRG, RK817_BAT_DIS_ILIM_EN, 0 },$' $L &&
	grep -q '^+#define RK817_PMIC_BAT_DISCHRG		0xec$' $L &&
	grep -q '^+#define RK817_BAT_DIS_ILIM_EN		BIT(3)$' $L &&
	ok "the RK817's limit on the battery's current is off from the kernel's first settings" ||
	bad "$L no longer clears bit 3 of the RK817's 0xEC: a load over 3 A restarts the handheld"
for d in px2 g350; do
	grep -q '^BR2_LINUX_KERNEL_PATCH="$(BR2_EXTERNAL_PX2_PATH)/board/px2/patches/linux"$' \
		plastron/buildroot/configs/${d}_defconfig &&
		ok "the $d kernel has it too" || bad "${d}_defconfig no longer builds with board/px2/patches/linux"
done

# 2. The boot card's SDR104 tuning in fewer steps than the driver's 360, in
# the tree each device boots, as the Pixel 2's has had since 2026-10-23
# (282 ms down to 136-141): with 360 the R36S-V21's took 144 to 273 ms of
# every start, which the root mount waits for. Never 0: the driver divides
# by it, unchecked.
phases() { node "$1" '&sdmmc' | sed -n 's/^[[:space:]]*rockchip,desired-num-phases = <\([0-9]*\)>;$/\1/p'; }
for t in "R36S:$Z" "Pixel 2:$P"; do
	name=${t%%:*}
	n=$(phases "${t#*:}")
	if [ -z "$n" ]; then
		bad "the $name's tree sets no rockchip,desired-num-phases on &sdmmc: the tuning tries all 360 degrees"
	elif [ "$n" -lt 2 ] || [ "$n" -ge 360 ]; then
		bad "the $name's &sdmmc asks for $n tuning phases: not 2 to 359 (0 divides by zero, 360 is the driver's own)"
	else
		ok "the $name's boot card tunes in $n phases, not 360"
	fi
done
grep -q '^setenv zy_dtb rk3326-gameconsole-r36s-zyperos.dtb$' $B/r36s/boot-prelude.cmd &&
	ok "the R36S boots ZyperOS's tree, which sets them" ||
	bad "board/r36s/boot-prelude.cmd does not boot rk3326-gameconsole-r36s-zyperos.dtb"

# 3. U-Boot's own times reach Linux: the R36S boots the Pixel 2's U-Boot,
# whose config keeps its record in the device tree it hands Linux, with room
# for it (patches/0003: the tree was shrunk to its minimum before the record
# was written, which then stopped after four entries), and the binary in the
# tree has that code
grep -q 'cp "$BOARD_DIR/../px2/bootloader/u-boot-px2.bin"' $B/r36s/post-image.sh &&
	grep -qx 'CONFIG_BOOTSTAGE=y' $B/px2/u-boot/px2.config &&
	grep -qx 'CONFIG_BOOTSTAGE_FDT=y' $B/px2/u-boot/px2.config &&
	grep -q '^+	ret = fdt_shrink_to_minimum(blob, 4096);$' $B/px2/u-boot/patches/0003-px2-bootstage-marks.patch &&
	LC_ALL=C grep -a -q 'bootstage: Failed to add to device tree' $B/px2/bootloader/u-boot-px2.bin &&
	ok "the R36S's U-Boot (the Pixel 2's) leaves its times in /proc/device-tree/bootstage" ||
	bad "the R36S's U-Boot does not leave its bootstage record in the device tree (px2.config, patches/0003, u-boot-px2.bin)"

# 4. The R36S's log has them: device_log runs device_bootstage, which reads
# each record's name and its big-endian microseconds, marks in order, then
# the accumulated ones. Run here on a stand-in tree, out of order as U-Boot
# numbers its nodes.
fn device_log | grep -q '^		device_bootstage$' &&
	ok "device_log writes U-Boot's times (device_bootstage)" ||
	bad "sd/r36s/device.sh's device_log does not run device_bootstage"
rec() {
	mkdir -p "$T/bootstage/$1"
	printf '%s\000' "$2" > "$T/bootstage/$1/name"
	printf "\\$(printf %03o $(($4 >> 24 & 255)))\\$(printf %03o $(($4 >> 16 & 255)))\\$(printf %03o $(($4 >> 8 & 255)))\\$(printf %03o $(($4 & 255)))" \
		> "$T/bootstage/$1/$3"
}
rec 0 start_kernel mark 1612345
rec 1 bootm_start mark 1001234
rec 2 board_init_f mark 672001
rec 3 reset mark 0
rec 4 dm_r accum 12345
{ fn device_bootstage | sed "s#/proc/device-tree/bootstage#$T/bootstage#g"; echo device_bootstage; } > "$T/bs.sh"
printf '%s\n' 'r36s: u-boot mark 0.000000 s reset' 'r36s: u-boot mark 0.672001 s board_init_f' \
	'r36s: u-boot mark 1.001234 s bootm_start' 'r36s: u-boot mark 1.612345 s start_kernel' \
	'r36s: u-boot accum 0.012345 s dm_r' > "$T/bs.want"
grep -q /proc/device-tree/bootstage "$T/bs.sh" 2> /dev/null && bad "device_bootstage still reads the device's tree here"
if [ -s "$T/bs.sh" ] && sh "$T/bs.sh" > "$T/bs.out" 2>&1 && cmp -s "$T/bs.out" "$T/bs.want"; then
	ok "device_bootstage: each stage in seconds, in order, the accumulated ones after"
else
	bad "device_bootstage on a stand-in record said: $(tr '\n' '|' < "$T/bs.out" 2> /dev/null)"
fi
rm -rf "$T/bootstage"
sh "$T/bs.sh" > "$T/bs.out" 2>&1 && [ ! -s "$T/bs.out" ] &&
	ok "device_bootstage with no record says nothing" ||
	bad "device_bootstage with no record said: $(tr '\n' '|' < "$T/bs.out")"

# 5. And the start's own lines, which come after device_log's one look at
# the kernel's log (the root's mount, the splash's start and "panel lit",
# the launcher's first frame, the start's steps, with their times): every
# handheld's follow of the kernel's log has them now, launch.sh's
# (src/kfollow.h, check-kfollow); fbdev's fb0 in that one look
fn device_log | grep "dmesg" | grep -q "frame buffer device" &&
	ok "device_log keeps fbdev's fb0 line, the sign the kernel powered the panel" ||
	bad "device_log's look at the kernel's log leaves out fbdev's \"frame buffer device\" line"

if [ "$fails" -gt 0 ]; then
	echo "r36s-start-check: $fails failed"
	exit 1
fi
echo "r36s-start-check: all passed"
