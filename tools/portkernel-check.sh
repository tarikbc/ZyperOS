#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-portkernel: the kernel of every handheld whose ZyperOS runs
# ports (HAS_PORTS=1 in its sd/<device>/device.sh) mounts PortMaster's
# runtimes.
#
# A port that needs a runtime (Mono, Godot, Solarus, Westonpack...) mounts
# PortMaster/libs/<runtime>.squashfs, a file on the card, so through a loop
# device, which BusyBox's mount sets up by itself. A kernel without the loop
# driver fails that mount, "mount: can't setup loop device: No such device
# or address", and the port stops where it runs the runtime: Ocean's Heart
# said "solarus-1.6.5: command not found" on a Smart Pro with 1.1.1-rc.11,
# whose kernel is the Brick's, which lost the driver in its trim (patch
# 0019) while the Brick ran no ports. And the kernel must read the file:
# squashfs, with gzip, mksquashfs's default and Westonpack's runtime's
# (weston_pkg_0.2), where the Brick's had LZ4 alone, for its root (0033).
#
# Each option must be set in so many words, "=y" as the last word on it in
# the config the device's kernel is built from (a defconfig line left to the
# kernel's default does not count). That config is found from the device's
# flavor (plastron's board/<board>/*.flavor with its DEVICE), as plastron's
# scripts find it:
# - SOC=a133: <board>_defconfig as the Brick's kernel patches, then the
#   board's own, leave it (scripts/build-brick-kernel.sh applies them in this
#   order);
# - else Buildroot's kernel: the custom config file its defconfig and
#   fragments name, with the kernel fragments they name merged over it.
# A device with ports whose kernel config is not found that way fails. Then
# the Brick's patches as 1.1.1-rc.11 built its kernel (all before 0051) fail
# on the loop driver and gzip, and on nothing else.
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot
PLASTRON_BOARDS=$B/board
. plastron/scripts/flavor.sh
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# What a runtime's mount needs of the kernel
NEEDS="BLK_DEV_LOOP SQUASHFS SQUASHFS_ZLIB"

# missing CONFIGS...: each option of NEEDS whose last word in the configs,
# in their order, is not "=y"
missing() {
	for o in $NEEDS; do
		last=$(cat "$@" | grep -E "^(CONFIG_$o=|# CONFIG_$o is not set)" | tail -n 1)
		[ "$last" = "CONFIG_$o=y" ] || printf ' %s' "$o"
	done
	return 0
}

# a133 BOARD DIR [LEAVE]: <BOARD>_defconfig as the A133's kernel patches
# leave it, made in DIR: the Brick's, then the board's own, less those whose
# file name starts with LEAVE. Prints its path.
a133() {
	dirs=$B/board/brick/linux/patches
	[ "$1" = brick ] || dirs="$dirs $B/board/$1/linux/patches"
	mkdir -p "$2"
	for d in $dirs; do
		for p in "$PWD/$d/"*.patch; do
			[ -f "$p" ] || continue
			case ${p##*/} in "${3:-/}"*) continue ;; esac
			(cd "$2" && git apply --include='arch/arm64/configs/*' "$p") || return 1
		done
	done
	[ -f "$2/arch/arm64/configs/$1_defconfig" ] || return 1
	echo "$2/arch/arm64/configs/$1_defconfig"
}

# buildroot DEFCONFIG [FRAGMENT...]: the kernel config files the system's
# Buildroot config names, its custom config file and then its kernel
# fragments, as paths here, one a line
buildroot() {
	files=$B/configs/$1
	shift
	for f in "$@"; do files="$files $B/board/$f"; done
	for f in $files; do [ -f "$f" ] || return 1; done
	# shellcheck disable=SC2086
	[ "$(cat $files | grep -E '^(BR2_LINUX_KERNEL_USE_CUSTOM_CONFIG=|# BR2_LINUX_KERNEL_USE_CUSTOM_CONFIG is not set)' |
		tail -n 1)" = BR2_LINUX_KERNEL_USE_CUSTOM_CONFIG=y ] || return 1
	# shellcheck disable=SC2086
	cfg=$(cat $files | sed -n 's/^BR2_LINUX_KERNEL_CUSTOM_CONFIG_FILE="\(.*\)"$/\1/p' | tail -n 1)
	# shellcheck disable=SC2086
	frags=$(cat $files | sed -n 's/^BR2_LINUX_KERNEL_CONFIG_FRAGMENT_FILES="\(.*\)"$/\1/p' | tail -n 1)
	[ -n "$cfg" ] || return 1
	for f in $cfg $frags; do
		# shellcheck disable=SC2016 # Buildroot's own $(...), written as it is
		f=$(printf '%s\n' "$f" | sed 's#^$(BR2_EXTERNAL_PX2_PATH)#'"$B"'#')
		[ -f "$f" ] || return 1
		echo "$f"
	done
}

echo "the kernel of each device that runs ports mounts PortMaster's runtimes ($NEEDS)"
seen=0
for dev in sd/*/device.sh; do
	name=${dev#sd/}
	name=${name%/device.sh}
	grep -Eq '^HAS_PORTS=1([[:space:]]|$)' "$dev" || continue
	seen=$((seen + 1))
	fl=$(flavor_of_device "$name")
	n=$(printf '%s\n' "$fl" | grep -c .)
	if [ "$n" != 1 ]; then
		bad "$name runs ports, and $n of plastron's flavors say DEVICE=$name: no one kernel to read"
		continue
	fi
	board=${fl%/*}
	board=${board##*/}
	if [ "$(flavor_get "$fl" SOC)" = a133 ]; then
		if ! cfgs=$(a133 "$board" "$T/$board"); then
			bad "$name: ${board}_defconfig does not come out of the A133's kernel patches"
			continue
		fi
		what="${board}_defconfig after its patches"
	else
		# shellcheck disable=SC2046 # the fragments, one a word
		if ! cfgs=$(buildroot "$(flavor_get "$fl" DEFCONFIG)" $(flavor_get "$fl" FRAGMENTS)); then
			bad "$name: no kernel config file in its Buildroot config ($fl) that this check reads"
			continue
		fi
		what=$(printf '%s\n' "$cfgs" | sed "s#^$B/##" | tr '\n' ' ' | sed 's/ $//')
	fi
	# shellcheck disable=SC2086 # paths of plastron's, no spaces
	miss=$(missing $cfgs)
	if [ -z "$miss" ]; then
		ok "$name's kernel ($what) has loop devices, squashfs and its gzip"
	else
		bad "$name runs ports, and its kernel ($what) lacks:$miss"
	fi
done
[ "$seen" -gt 0 ] || bad "no sd/*/device.sh says HAS_PORTS=1: this check read no kernel"

# The Brick's kernel as 1.1.1-rc.11 built it: fails on those two alone
if f=$(a133 brick "$T/rc11" 0051-); then
	miss=$(missing "$f")
	if [ "$miss" = " BLK_DEV_LOOP SQUASHFS_ZLIB" ]; then
		ok "the Brick's kernel as 1.1.1-rc.11 built it (its patches before 0051): fails on the loop driver and gzip"
	else
		bad "the Brick's kernel as 1.1.1-rc.11 built it lacks '$miss', not ' BLK_DEV_LOOP SQUASHFS_ZLIB'"
	fi
else
	bad "the Brick's kernel patches before 0051 do not apply"
fi

echo "portkernel: $fails failed"
[ "$fails" = 0 ]
