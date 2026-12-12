#!/bin/sh
# The Pixel 2's kernel config, plastron/buildroot/board/px2/linux.config
# (the R36S's too, with its fragment), is what plastron's
# scripts/kernel-config.sh makes from linux.config.rocknix and
# linux-px2.config, and never a hand edit: an option put in linux.config
# alone is gone the next time the script runs. Without a kernel or Docker:
#
# 1. linux.config's first lines are the script's, and name the sha256 of its
#    two sources and of the config below them; both must match, so a source
#    changed without `make kernel-config` in plastron/ fails, and so does an
#    edit of linux.config itself.
# 2. Every option linux-px2.config sets (its last word on each, as the
#    kernel's merge_config.sh takes it) holds in linux.config: one whose
#    dependencies are not met is dropped by olddefconfig, and the script only
#    says so in a note.
#
# `make -C plastron kernel-config-check` makes the file again in Docker and
# compares it whole (a kernel patch that changes a Kconfig default shows only
# there).
set -u
cd "$(dirname "$0")/.."
P=plastron/buildroot/board/px2
C=$P/linux.config
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
sha() { if command -v sha256sum > /dev/null; then sha256sum; else shasum -a 256; fi | cut -c1-64; }

# 1. The script's header, and the two sums in it
stamp=$(sed -n '3s/^# sources \([0-9a-f]\{64\}\) config \([0-9a-f]\{64\}\)$/\1 \2/p' "$C")
if ! sed -n 1p "$C" | grep -q "^# Made by plastron's scripts/kernel-config.sh " || [ -z "$stamp" ]; then
	bad "$C does not start with kernel-config.sh's header and sums: it was not made by the script (make kernel-config in plastron/)"
else
	want_src=${stamp% *}
	want_cfg=${stamp#* }
	[ "$(cat $P/linux.config.rocknix $P/linux-px2.config | sha)" = "$want_src" ] &&
		ok "linux.config was made from linux.config.rocknix and linux-px2.config as they are" ||
		bad "linux.config.rocknix or linux-px2.config changed after linux.config was made: run make kernel-config in plastron/"
	[ "$(tail -n +4 "$C" | sha)" = "$want_cfg" ] &&
		ok "linux.config is the script's output, not edited by hand" ||
		bad "linux.config was edited after kernel-config.sh made it: change linux-px2.config and run make kernel-config in plastron/"
fi

# 2. Each of linux-px2.config's options, its last word, as linux.config has it
held=0
for symbol in $(sed -n -E 's/^(# )?(CONFIG_[A-Za-z0-9_]+)( is not set|=).*/\2/p' $P/linux-px2.config | sort -u); do
	want=$(sed -n -E "s/^# $symbol is not set\$/n/p; s/^$symbol=(.*)\$/\\1/p" $P/linux-px2.config | tail -n 1)
	got=$(sed -n "s/^$symbol=//p" "$C")
	[ -n "$got" ] || got=n
	if [ "$got" = "$want" ]; then
		held=$((held + 1))
	else
		bad "linux-px2.config asks $symbol=$want and linux.config has $symbol=$got (its dependencies, or a later line)"
	fi
done
[ "$held" -gt 0 ] && ok "$held options of linux-px2.config hold in linux.config"

# 3. The USB Wi-Fi adapters that rtl8xxxu drives only with an option or a
#    firmware file the stock setup leaves out: the RTL8188CUS's ids (0bda:8176
#    and the rest) are in rtl8xxxu's table only under RTL8XXXU_UNTESTED, and
#    the RTL8188GU (0bda:b711) loads rtlwifi/rtl8710bufw_*.bin, which
#    Buildroot's RTL_81XX option does not install: external.mk adds them, and
#    both defconfigs must turn that option on
[ "$(sed -n 's/^CONFIG_RTL8XXXU_UNTESTED=//p' "$C")" = y ] &&
	ok "linux.config builds rtl8xxxu's RTL8188CUS ids (RTL8XXXU_UNTESTED)" ||
	bad "$C lacks CONFIG_RTL8XXXU_UNTESTED=y: no driver claims 0bda:8176 (RTL8188CUS)"
for f in rtl8710bufw_SMIC rtl8710bufw_UMC; do
	grep -q "^LINUX_FIRMWARE_FILES += .*rtlwifi/$f\.bin" plastron/buildroot/external.mk &&
		ok "external.mk installs rtlwifi/$f.bin (RTL8188GU)" ||
		bad "external.mk does not add rtlwifi/$f.bin: an RTL8188GU (0bda:b711) finds no firmware"
done
for d in px2 r36s; do
	grep -qx 'BR2_PACKAGE_LINUX_FIRMWARE_RTL_81XX=y' plastron/buildroot/configs/${d}_defconfig &&
		ok "${d}_defconfig turns on LINUX_FIRMWARE_RTL_81XX, which external.mk's two files hang on" ||
		bad "${d}_defconfig lacks BR2_PACKAGE_LINUX_FIRMWARE_RTL_81XX=y: no RTL8188GU / RTL8188CUS firmware"
done

# 4. The AIC8800D80 USB adapters (a69c:8d80, a69c:8d81), which no driver in
#    the kernel takes: AIC's out-of-tree driver, built against this config by
#    plastron's package/aic8800 with the kernel's firmware loader, its USB
#    firmware held to its sums there, and a usb_modeswitch config for the USB
#    drive these adapters show first (a69c:5723 and the rest the driver's own
#    rules eject), on in the two images whose USB port takes an adapter and
#    in no other. Its one need of this config is cfg80211
A=plastron/buildroot/package/aic8800/aic8800.mk
case "$(sed -n 's/^CONFIG_CFG80211=//p' "$C")" in
	m|y) ok "linux.config builds cfg80211, which aic8800_fdrv registers with" ;;
	*) bad "$C lacks CONFIG_CFG80211: aic8800_fdrv cannot load" ;;
esac
for d in px2 r36s; do
	grep -qx 'BR2_PACKAGE_AIC8800=y' plastron/buildroot/configs/${d}_defconfig &&
		ok "${d}_defconfig builds the AIC8800D80's driver and firmware (package/aic8800)" ||
		bad "${d}_defconfig lacks BR2_PACKAGE_AIC8800=y: an AIC8800D80 adapter (a69c:8d80) gets no driver"
done
for d in brick smartpro g350 qemu; do
	grep -q '^BR2_PACKAGE_AIC8800=y' plastron/buildroot/configs/${d}_defconfig &&
		bad "${d}_defconfig turns on package/aic8800, for a board whose USB port takes no adapter" ||
		ok "${d}_defconfig leaves package/aic8800 off"
done
if [ -f "$A" ]; then
	grep -q '^AIC8800_MODULE_MAKE_OPTS = .*CONFIG_USE_FW_REQUEST=y' "$A" &&
		ok "aic8800.mk builds the driver with the kernel's firmware loader (CONFIG_USE_FW_REQUEST=y)" ||
		bad "aic8800.mk does not build with CONFIG_USE_FW_REQUEST=y: the driver would open firmware paths itself"
	for f in fw_adid_8800d80_u02.bin fw_patch_8800d80_u02.bin fw_patch_8800d80_u02_ext0.bin \
		fw_patch_table_8800d80_u02.bin fmacfw_8800d80_u02.bin fmacfw_8800d80_h_u02.bin \
		aic_userconfig_8800d80.txt aic_powerlimit_8800d80.txt; do
		grep -q "^	$f:[0-9a-f]\{64\}" "$A" &&
			ok "aic8800.mk installs aic8800D80/$f, held to its SHA-256" ||
			bad "aic8800.mk lacks aic8800D80/$f with its SHA-256: the AIC8800D80 does not start"
	done
	grep -q '^AIC8800_STORAGE_IDS = .*5723' "$A" &&
		ok "aic8800.mk gives usb_modeswitch a config for a69c:5723, the adapter's USB drive" ||
		bad "aic8800.mk has no usb_modeswitch config for a69c:5723: that adapter stays a USB drive"
else
	bad "no plastron/buildroot/package/aic8800: the AIC8800D80 USB adapters get no driver"
fi

echo "kernel-config: $fails failed"
[ "$fails" = 0 ]
