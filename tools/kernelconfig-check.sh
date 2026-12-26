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
for d in px2 r36s g350; do
	grep -qx 'BR2_PACKAGE_LINUX_FIRMWARE_RTL_81XX=y' plastron/buildroot/configs/${d}_defconfig &&
		ok "${d}_defconfig turns on LINUX_FIRMWARE_RTL_81XX, which external.mk's two files hang on" ||
		bad "${d}_defconfig lacks BR2_PACKAGE_LINUX_FIRMWARE_RTL_81XX=y: no RTL8188GU / RTL8188CUS firmware"
done

# 4. The AIC8800D80 USB adapters (a69c:8d80, a69c:8d81), which no driver in
#    the kernel takes: AIC's out-of-tree driver, built against this config by
#    plastron's package/aic8800 with the kernel's firmware loader, its USB
#    firmware held to its sums there, and a usb_modeswitch config for the USB
#    drive these adapters show first (a69c:5723 and the rest the driver's own
#    rules eject), on in the images whose USB port takes an adapter and in no
#    other. Its one need of this config is cfg80211
A=plastron/buildroot/package/aic8800/aic8800.mk
case "$(sed -n 's/^CONFIG_CFG80211=//p' "$C")" in
	m|y) ok "linux.config builds cfg80211, which aic8800_fdrv registers with" ;;
	*) bad "$C lacks CONFIG_CFG80211: aic8800_fdrv cannot load" ;;
esac
for d in px2 r36s g350; do
	grep -qx 'BR2_PACKAGE_AIC8800=y' plastron/buildroot/configs/${d}_defconfig &&
		ok "${d}_defconfig builds the AIC8800D80's driver and firmware (package/aic8800)" ||
		bad "${d}_defconfig lacks BR2_PACKAGE_AIC8800=y: an AIC8800D80 adapter (a69c:8d80) gets no driver"
done
for d in brick smartpro qemu; do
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

# 5. Every USB Wi-Fi driver Linux 7.1.2 has, built or left out with its
#    reason. A built one is a module in linux.config (a bool part of one,
#    =y), and each firmware file it loads goes into the root: by a
#    linux-firmware option both defconfigs turn on (an upper-case word,
#    BR2_PACKAGE_LINUX_FIRMWARE_<word>) or by external.mk (a path). "-" is a
#    driver that loads none. A left-out one stays out of linux.config, so
#    this list and the kernel's agree. The list is 7.1.2's: a newer kernel
#    may have new USB drivers (drivers/net/wireless, `depends on USB`), so
#    this fails until the list is read again against it.
X=plastron/buildroot/external.mk
version=$(sed -n 's|^# Linux/arm64 \([0-9.]*\) Kernel Configuration$|\1|p' "$C")
[ "$version" = 7.1.2 ] &&
	ok "linux.config is Linux 7.1.2's, the kernel this list of USB Wi-Fi drivers was made from" ||
	bad "linux.config is Linux ${version:-?}'s: read its drivers/net/wireless for new USB Wi-Fi drivers and update this list (tools/kernelconfig-check.sh, part 5)"
xfiles=$(grep -v '^[[:space:]]*#' "$X" | grep -v '^[[:space:]]*LINUX_FIRMWARE_ALL_LICENSE_FILES' | tr ' \t\\' '\n\n\n')
while read -r option firmware; do
	case "$option" in ''|\#*) continue ;; esac
	before=$fails
	case "$(sed -n "s/^CONFIG_$option=//p" "$C")" in
		m|y) ;;
		*) bad "$C does not build CONFIG_$option (a USB Wi-Fi driver): set it in linux-px2.config and run make kernel-config in plastron/" ;;
	esac
	for fw in $firmware; do
		case "$fw" in
		-) ;;
		*/*|*.*)
			printf '%s\n' "$xfiles" | grep -qxF "$fw" ||
				bad "external.mk does not install $fw: $option finds no firmware" ;;
		*)
			for d in px2 r36s g350; do
				grep -qx "BR2_PACKAGE_LINUX_FIRMWARE_$fw=y" plastron/buildroot/configs/${d}_defconfig ||
					bad "${d}_defconfig lacks BR2_PACKAGE_LINUX_FIRMWARE_$fw=y: $option finds no firmware"
			done ;;
		esac
	done
	[ "$fails" = "$before" ] && ok "$option built, its firmware: $firmware"
done <<'EOF'
# Realtek
RTL8XXXU		RTL_81XX RTL_87XX rtlwifi/rtl8710bufw_SMIC.bin rtlwifi/rtl8710bufw_UMC.bin
RTW88_8822BU	RTL_RTW88
RTW88_8821CU	RTL_RTW88
RTW88_8821AU	RTL_RTW88
RTW88_8812AU	RTL_RTW88
RTW88_8814AU	RTL_RTW88
RTW88_8822CU	RTL_RTW88
RTW88_8723DU	RTL_RTW88
RTW89_8851BU	rtw89/rtw8851b_fw.bin
RTW89_8852AU	rtw89/rtw8852a_fw.bin
RTW89_8852BU	rtw89/rtw8852b_fw-1.bin
RTW89_8852CU	rtw89/rtw8852c_fw-2.bin
RTL8187		-
RTL8192DU	rtlwifi/rtl8192dufw.bin
# MediaTek
MT7601U		MEDIATEK_MT7601U
MT76x0U		MEDIATEK_MT7610E
MT76x2U		MEDIATEK_MT76X2E
MT7663U		mediatek/mt7663pr2h.bin mediatek/mt7663_n9_v3.bin
MT7921U		MEDIATEK_MT7921
MT7925U		MEDIATEK_MT7925
# Ralink
RT2800USB	RALINK_RT2XX
RT2800USB_RT3573	RALINK_RT2XX
RT2800USB_UNKNOWN	RALINK_RT2XX
RT73USB		RALINK_RT73
RT2500USB	-
# Atheros
ATH9K_HTC	ATHEROS_9271 ATHEROS_7010
CARL9170	ATHEROS_9170
AR5523		ar5523.bin
ATH6KL_USB	ATHEROS_6004
# Marvell
MWIFIEX_USB	MWIFIEX_USB8797 MWIFIEX_USB8801 mrvl/usb8766_uapsta.bin mrvl/usbusb8997_combo_v4.bin
LIBERTAS_USB	LIBERTAS_USB8388_V9
# Redpine
RSI_USB		REDPINE_RS9113 REDPINE_RS9116
# Broadcom
BRCMFMAC_USB	brcm/brcmfmac43143.bin brcm/brcmfmac43236b.bin brcm/brcmfmac43242a.bin brcm/brcmfmac43569.bin brcm/brcmfmac4373.bin
EOF
while read -r option reason; do
	case "$option" in ''|\#*) continue ;; esac
	case "$(sed -n "s/^CONFIG_$option=//p" "$C")" in
		m|y) bad "linux.config builds CONFIG_$option, which this check lists as left out ($reason): move it to the built list with its firmware" ;;
		*) ok "linux.config leaves out $option: $reason" ;;
	esac
done <<'EOF'
RTL8192CU	rtl8xxxu (RTL8XXXU_UNTESTED) claims its chips' ids, and two drivers on one id leave the choice to load order
LIBERTAS_THINFIRM_USB	it claims the same two 88W8388 ids as libertas's usb8xxx (LIBERTAS_USB), for another firmware
ATH10K_USB	upstream calls it unfinished work that will not fully work
P54_USB	linux-firmware has no firmware for it (isl3886usb, isl3887usb)
AT76C50X_USB	linux-firmware has no firmware for it (atmel_at76c50x-*.bin)
ZD1211RW	linux-firmware has no firmware for it (zd1211/, a separate project's)
PLFXLC	a LiFi (light) adapter, not a Wi-Fi radio
EOF

# 4. The chip's own id: each handheld's place on its USB cable (ZyperOS's
#    src/cableid.h) comes from the RK3326's OTP, read through the kernel's
#    nvmem driver in /sys/bus/nvmem, since U-Boot's serial-number is one
#    value on every unit. So the RK3326 kernel (the Pixel 2's config, the
#    R36S's and the G350's with their fragments) builds the OTP's driver and
#    nvmem's sysfs, keeps the PX30S read protocol for the RK3326S (the Pixel
#    2's chip), and no board's device tree or overlay turns the OTP off.
for symbol in NVMEM NVMEM_SYSFS NVMEM_ROCKCHIP_OTP; do
	if [ "$(sed -n "s/^CONFIG_$symbol=//p" "$C")" != y ]; then
		bad "linux.config does not build CONFIG_$symbol in: the cable's address needs the RK3326's OTP id (src/cableid.h)"
		continue
	fi
	off=$(grep -l -E "^# CONFIG_$symbol is not set|^CONFIG_$symbol=[nm]" \
		plastron/buildroot/board/r36s/linux-r36s.fragment plastron/buildroot/board/g350/linux-g350.fragment)
	[ -z "$off" ] && ok "CONFIG_$symbol=y for the Pixel 2, the R36S and the G350 (the chip's id for the cable)" ||
		bad "$off turns CONFIG_$symbol off: the cable's address needs the RK3326's OTP id (src/cableid.h)"
done
ls $P/patches/linux/*-px30s-otp-read-protocol.patch > /dev/null 2>&1 &&
	ok "the kernel reads the RK3326S's OTP with its own protocol (px30s-otp-read-protocol.patch)" ||
	bad "no px30s-otp-read-protocol.patch in $P/patches/linux: the Pixel 2's RK3326S OTP reads wrong without it"
otpoff=
for f in $P/dts/*.dts* plastron/buildroot/board/r36s/dts/*.dts* plastron/buildroot/board/g350/dts/*.dts* \
	plastron/buildroot/board/r36s/overlays/*.dts plastron/buildroot/board/g350/overlays/*.dts; do
	[ -f "$f" ] || continue
	# The node's block on one line: &otp { ... status = "disabled"; ... }
	tr '\n' ' ' < "$f" | grep -q -E '(&otp|otp: nvmem@[0-9a-f]+)[[:space:]]*\{[^}]*status[[:space:]]*=[[:space:]]*"disabled"' &&
		otpoff="${otpoff:+$otpoff }$f"
done
[ -z "$otpoff" ] && ok "no RK3326 board's device tree or overlay turns the OTP off" ||
	bad "$otpoff turns the OTP off: the cable's address needs the chip's id (src/cableid.h)"

# Both functions on a USB combo adapter bind independently. The 8723DU
# needs the 88xx set too, for the target of its configuration symlink.
for option in BT=m BT_HCIBTUSB=m BT_HCIBTUSB_RTL=y BT_RTL=m BT_BREDR=y BT_LE=y BT_RFCOMM=m UHID=y HID_GENERIC=y; do
	grep -qx "CONFIG_$option" "$C" || bad "USB Bluetooth needs CONFIG_$option"
done
for flavor in px2/zyperos g350/g350 r36s/r36s; do
	grep -q '^FRAGMENTS=.*zyperos/usb-radio.config' "plastron/buildroot/board/$flavor.flavor" ||
		bad "$flavor does not include the USB radio stack"
done
for option in LINUX_FIRMWARE_RTL_87XX_BT LINUX_FIRMWARE_RTL_88XX_BT BLUEZ5_UTILS_CLIENT BLUEZ5_UTILS_PLUGINS_HID BLUEZ5_UTILS_PLUGINS_HOG BLUEZ_ALSA USBROLE_BLUETOOTH IW; do
	grep -qx "BR2_PACKAGE_$option=y" plastron/buildroot/board/zyperos/usb-radio.config ||
		bad "USB radio images need BR2_PACKAGE_$option"
done

echo "kernel-config: $fails failed"
[ "$fails" = 0 ]
