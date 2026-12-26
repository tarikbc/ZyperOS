#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-image-modules: plastron/scripts/image-modules-check.py's look at
# the sources, then that script itself, on made-up roots with one thing taken
# away each: a check that lets a missing driver through is worse than none.
#
# The roots are small: a kernel build's folder (its settings, modules.order
# and Image), the root it made, an adapter's driver from a package, and for a
# TrimUI its folder of modules with a start script that loads them.
set -u
cd "$(dirname "$0")/.." || exit 1
C=plastron/scripts/image-modules-check.py
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

python3 -I $C || fails=$((fails + 1))

# whole: the R36S's root as its build leaves it. The settings are the
# repository's own; each =m of them is a module here, named after its option
whole() {
	rm -rf "${T:?}/w"
	mkdir -p "$T/w/images" "$T/w/build/linux-headers-9" "$T/w/build/linux-9/arch/arm64/boot" "$T/w/build/linux-9/include/config" \
		"$T/w/build/rk915-0a1b" "$T/w/root/lib/modules/9/kernel" "$T/w/root/lib/modules/9/updates"
	B=$T/w/build/linux-9 M=$T/w/root/lib/modules/9
	cat plastron/buildroot/configs/r36s_defconfig > "$T/w/br"
	# The packages whose drivers these roots leave out
	printf '# BR2_PACKAGE_AIC8800 is not set\n# BR2_PACKAGE_RTL8188EU is not set\n' >> "$T/w/br"
	cat plastron/buildroot/board/px2/linux.config plastron/buildroot/board/r36s/linux-r36s.fragment > "$B/.config"
	# As the smaller kernel has them, whatever linux.config says today
	printf 'CONFIG_%s=m\n' TUN EXT4_FS OVERLAY_FS SND_USB_AUDIO >> "$B/.config"
	sed -n 's/^CONFIG_\(.*\)=m$/drivers\/\1.o/p' "$B/.config" | sort -u |
		grep -vE '/(TUN|EXT4_FS|OVERLAY_FS|SND_USB_AUDIO)\.o' > "$B/modules.order"
	printf 'drivers/net/tun.o\nfs/ext4/ext4.o\nfs/overlayfs/overlay.o\nsound/usb/snd-usb-audio.o\n' >> "$B/modules.order"
	sed 's/\.o$/.ko/' "$B/modules.order" | while read -r f; do
		: > "$M/kernel/${f##*/}"
		echo "kernel/${f##*/}:"
	done > "$M/modules.dep"
	: > "$T/w/build/rk915-0a1b/rk915.ko"
	: > "$M/updates/rk915.ko"
	echo 'updates/rk915.ko: kernel/CFG80211.ko' >> "$M/modules.dep"
	printf 'kernel/fs/exfat/exfat.ko\nkernel/fs/fat/vfat.ko\nkernel/drivers/block/zram/zram.ko\n' > "$M/modules.builtin"
	echo 9 > "$B/include/config/kernel.release"
	echo "this build's kernel" > "$B/arch/arm64/boot/Image"
	cp "$B/arch/arm64/boot/Image" "$T/w/images/Image"
}
# trimui: the Brick's
trimui() {
	rm -rf "${T:?}/w"
	mkdir -p "$T/w/images" "$T/w/build/brick-kmods-local" "$T/w/root/usr/lib/brick" "$T/w/root/etc/init.d"
	cp plastron/buildroot/configs/brick_defconfig "$T/w/br"
	cp plastron/buildroot/board/brick/rootfs-overlay/etc/inittab "$T/w/root/etc/"
	cp plastron/buildroot/board/brick/rootfs-overlay/etc/init.d/* "$T/w/root/etc/init.d/"
	for m in brick-pad pvrsrvkm dc_sunxi cfg80211 xr829_mac xr829_core xr829_wlan \
		bluetooth rfcomm hci_uart xradio_btlpm xradio_btfdi; do
		: > "$T/w/build/brick-kmods-local/$m.ko"
		: > "$T/w/root/usr/lib/brick/$m.ko"
	done
}
# From a copy of plastron with nothing around it, as an image's build has it
mkdir -p "$T/src/buildroot"
cp -R plastron/scripts "$T/src/"
cp -R plastron/buildroot/package plastron/buildroot/configs plastron/buildroot/board "$T/src/buildroot/"
look() {
	python3 -I "$T/src/scripts/image-modules-check.py" --target "$T/w/root" --build "$T/w/build" --images "$T/w/images" --br-config "$T/w/br" > "$T/out" 2>&1
}
passes() {
	if look; then ok "$1: passes"; else bad "$1 fails: $(grep FAIL "$T/out" | head -n 3)"; fi
}
# red WHAT WORDS: it fails, saying WORDS, and says so of nothing else but
# what follows from it
red() {
	if look; then
		bad "$1: passes"
	elif grep FAIL "$T/out" | grep -qF -- "$2"; then
		ok "$1: fails"
	else
		bad "$1: fails without saying '$2': $(cat "$T/out")"
	fi
}

echo "made-up roots, whole and with one thing taken away"
whole
passes "the R36S's root, whole"
rm "$M/kernel/RTL8XXXU.ko"
red "one of the kernel's modules taken out" "RTL8XXXU"
whole
rm "$M/kernel/tun.ko"
red "tun taken out" "Private Network"
whole
grep -v snd-usb-audio "$M/modules.dep" > "$T/dep"
cp "$T/dep" "$M/modules.dep"
red "a module without its line in modules.dep" "snd_usb_audio"
whole
rm "$M/updates/rk915.ko"
red "a package's driver taken out" "rk915"
whole
rm "$T/w/build/rk915-0a1b/rk915.ko"
red "a package that built no driver" "left no driver"
whole
echo "another build's kernel" > "$T/w/images/Image"
red "the kernel of another build" "of another kernel"
whole
grep -v '^CONFIG_RTL8XXXU=' "$B/.config" > "$T/cfg"
cp "$T/cfg" "$B/.config"
red "a module the kernel's configure step dropped" "RTL8XXXU"
whole
: > "$B/modules.order"
red "an empty modules.order" "names none"
whole
rm -r "$B"
red "no kernel build beside the root" "0 kernel builds"
whole
mv "$M" "$T/w/root/lib/modules/8"
red "another version's modules" "no /lib/modules/9"
whole
mkdir -p "$T/w/root/lib/modules/8" "$T/w/build/linux-8/arch/arm64/boot"
cp "$B/.config" "$T/w/build/linux-8/"
echo "the last version's kernel" > "$T/w/build/linux-8/arch/arm64/boot/Image"
passes "a kept output with the last version's kernel beside it"

# The root alone, with the settings of the kernel it will run with: its
# modules are of a kernel that had tun and the others built in
whole
rm "$M/kernel/tun.ko"
sed '/tun\.ko/d' "$M/modules.dep" > "$T/dep"
cp "$T/dep" "$M/modules.dep"
echo kernel/drivers/net/tun.ko >> "$M/modules.builtin"
if python3 -I $C --target "$T/w/root" > "$T/out"; then ok "a root alone, tun in its own kernel: passes"
else bad "a root alone, tun in its own kernel, fails: $(grep FAIL "$T/out")"; fi
if python3 -I $C --target "$T/w/root" --kernel-config "$B/.config" > "$T/out"; then
	bad "the same root under a kernel with tun as a module: passes"
else ok "the same root under a kernel with tun as a module: fails"; fi

trimui
passes "the Brick's root, whole"
rm "$T/w/root/usr/lib/brick/xr829_core.ko"
red "the Brick's Wi-Fi driver taken out" "wpa_supplicant loads xr829_core.ko"
trimui
# shellcheck disable=SC2016 # the script's own $L
sed 's#insmod \$L/dc_sunxi.ko#insmod $L/$gpu.ko#' "$T/w/root/etc/init.d/brick" > "$T/brick"
cp "$T/brick" "$T/w/root/etc/init.d/brick"
red "an insmod nobody can read" "cannot read"

# The sources, from a copy with one word changed: a =m that a TrimUI's package
# does not take, and a module that a Buildroot kernel no longer makes
echo "copies of the sources, whole and with one thing changed"
mkdir "$T/repo"
for d in config src sd tools; do ln -s "$PWD/$d" "$T/repo/$d"; done
ln -s "$T/src" "$T/repo/plastron"
S=$T/src/buildroot
# sources WHAT FILE SED WORDS...: red, with each of WORDS; WHAT alone passes
sources() {
	what=$1 file=${2:-}
	if [ -z "$file" ]; then
		if python3 -I "$T/repo/plastron/scripts/image-modules-check.py" > "$T/out" 2>&1; then ok "$what: passes"
		else bad "$what: $(grep FAIL "$T/out")"; fi
		return
	fi
	cp "$S/$file" "$T/kept"
	sed "$3" "$T/kept" > "$S/$file"
	shift 3
	if python3 -I "$T/repo/plastron/scripts/image-modules-check.py" > "$T/out" 2>&1; then
		bad "$what: passes"
	else
		for w in "$@"; do
			if grep FAIL "$T/out" | grep -qF -- "$w"; then ok "$what: fails (${w%%:*})"
			else bad "$what: fails without saying '$w': $(grep FAIL "$T/out")"; fi
		done
	fi
	cp "$T/kept" "$S/$file"
}
sources "the sources, whole"
sources "a driver of the Smart Pro S's kernel made a module" board/smartpros/linux/smartpros_defconfig \
	's/^CONFIG_AIC8800_SDIO=y$/CONFIG_AIC8800_SDIO=m/' \
	"smartpros: CONFIG_AIC8800_SDIO=m makes a module this check does not know"
sources "a module of its kernel that the Smart Pro S's package does not take" package/smartpros-kmods/smartpros-kmods.mk \
	's/ aic8800_btlpm\.ko//' "smartpros: CONFIG_AIC8800_BTLPM_SUPPORT=m makes aic8800_btlpm.ko"
sources "a module of their kernel that the A133s' package does not take" package/brick-kmods/brick-kmods.mk \
	's/ xradio_btfdi\.ko//' "brick: CONFIG_XR_BT_FDI=m makes xradio_btfdi.ko" "smartpro: CONFIG_XR_BT_FDI=m makes xradio_btfdi.ko"
sources "the RK3326's kernel without tun" board/px2/linux.config 's/^CONFIG_TUN=.*/# CONFIG_TUN is not set/' \
	"pixel2: CONFIG_TUN=n" "r36s: CONFIG_TUN=n" "g350: CONFIG_TUN=n"
sources "the RG35XX SP's kernel without tun" board/rg35xxsp/linux-rg35xxsp.config 's/^CONFIG_TUN=.*/# CONFIG_TUN is not set/' \
	"rg35xxsp: CONFIG_TUN=n"

echo "image-modules (roots): $fails failed"
[ "$fails" = 0 ]
